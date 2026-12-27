# -*- coding: utf-8 -*-
"""
Skill package contract definitions and acceptance gate.

A "skill" is an extension manifest with enough metadata to:
  - be found by intent search before the LLM reaches for the API docs;
  - guard preconditions before execution;
  - run read-back checks (postconditions) automatically after execution;
  - hold golden cases whose results are pinned and replayed on every regression;
  - track status (draft → verified → deprecated) with version + hash;
  - declare its NX-version / licence / material applicability.

The acceptance gate turns a "draft" skill into "verified" by running:
  1. All golden_cases in a temporary NX session (or mock bridge for offline).
  2. Idempotency: each case repeated 3 times; model hash must be stable after 1st run.
  3. Rollback: each case's UndoMark must restore the part to the pre-run hash.
  4. Postconditions: every declared check must pass (body_check, feature presence, counts, dims).
  5. Negative cases: at least 1 expected-rejection case must be rejected.
  Only when all conditions pass does the status flip to "verified" and
  the hash is pinned. A single failure resets the case to "failed".
"""

import hashlib
import json
import re
from typing import Any

# ---------------------------------------------------------------------------
# Contract schema (what every skill manifest MUST / MAY contain)
# ---------------------------------------------------------------------------

MANIFEST_SCHEMA = {
    "type": "object",
    "required": ["name", "description", "file", "intent", "status"],
    "additionalProperties": True,
    "properties": {
        # --- identity ---
        "name":        {"type": "string", "pattern": r"^nx_(user|skill)_[a-z0-9_]+$"},
        "description": {"type": "string", "minLength": 10},
        "version":     {"type": "string"},
        "hash":        {"type": "string", "description": "SHA-256 of the .py file at last verification"},
        "status":      {"type": "string", "enum": ["draft", "verified", "deprecated", "failed"]},

        # --- intent (used for pre-search before API docs) ---
        "intent":      {"type": "string", "description": "中文意图关键词，逗号分隔，供检索"},
        "keywords":    {"type": "array", "items": {"type": "string"}},

        # --- execution contract ---
        "file":        {"type": "string"},
        "entry_point": {"type": "string", "default": "main"},
        "permission":  {"type": "string", "enum": ["readonly", "write", "save"], "default": "write"},
        "timeout":     {"type": "number", "default": 30},
        "inputSchema": {"type": "object"},

        # --- pre/post conditions ---
        "preconditions": {
            "type": "array",
            "items": {"type": "object", "required": ["description"],
                      "properties": {
                          "description": {"type": "string"},
                          "nx_query": {"type": "string", "description": "nx_query kind to run before execution"},
                          "assert":   {"type": "string", "description": "Python expression on query result dict"}
                      }},
        },
        "postconditions": {
            "type": "array",
            "items": {"type": "object", "required": ["description", "check"],
                      "properties": {
                          "description": {"type": "string"},
                          "check": {"type": "string",
                                    "enum": ["body_check", "feature_exists", "body_count", "face_count",
                                             "edge_count", "finish_check", "draft_check", "dim_range",
                                             "nx_query_field"]},
                          "feature_name": {"type": "string"},
                          "min": {}, "max": {}, "field": {"type": "string"},
                          "query_kind": {"type": "string"}, "query_field": {"type": "string"},
                      }},
        },

        # --- golden cases ---
        "golden_cases": {
            "type": "array",
            "items": {"type": "object",
                      "required": ["id", "args"],
                      "properties": {
                          "id":          {"type": "string"},
                          "description": {"type": "string"},
                          "args":        {"type": "object"},
                          "expect_ok":   {"type": "boolean", "default": True},
                          "expect_error_code": {"type": "string"},
                          "pinned_result": {},  # stored after first verified run
                      }},
        },

        # --- applicability ---
        "applies_to": {
            "type": "object",
            "properties": {
                "nx_versions":  {"type": "array", "items": {"type": "string"},
                                 "description": "e.g. ['NX2512', 'NX2612']"},
                "licenses":     {"type": "array", "items": {"type": "string"},
                                 "description": "Required NX license feature tokens"},
                "materials":    {"type": "array", "items": {"type": "string"}},
                "topology":     {"type": "string",
                                 "description": "Assumed part topology, e.g. 'single solid body'"},
            }
        },

        # --- fallback ---
        "fallback": {"type": "string",
                     "description": "Tool or strategy to use when this skill fails (e.g. 'nx_run_journal')"},

        # --- template skeleton ---
        "template": {
            "type": "string",
            "description": "Path to a .py template skeleton; LLM fills only the diff, not the boilerplate"
        },
    }
}

# ---------------------------------------------------------------------------
# Validation helpers
# ---------------------------------------------------------------------------

_NUMERIC = re.compile(r"^-?(?:0|[1-9]\d*)(?:\.\d+)?(?:[eE][+-]\d+)?$")


def validate_manifest(manifest: dict) -> list[str]:
    """Return a list of error strings; empty list means the manifest is valid."""
    errors = []
    if not isinstance(manifest, dict):
        return ["Manifest must be a JSON object"]
    for field in MANIFEST_SCHEMA["required"]:
        if field not in manifest:
            errors.append(f"Missing required field: {field!r}")
    name = manifest.get("name", "")
    if name and not re.fullmatch(r"^nx_(user|skill)_[a-z0-9_]+$", name):
        errors.append(f"name {name!r} must match nx_user_* or nx_skill_*")
    status = manifest.get("status")
    if status and status not in {"draft", "verified", "deprecated", "failed"}:
        errors.append(f"Unknown status: {status!r}")
    perm = manifest.get("permission", "write")
    if perm not in {"readonly", "write", "save"}:
        errors.append(f"Invalid permission: {perm!r}")
    for idx, case in enumerate(manifest.get("golden_cases", [])):
        if not isinstance(case, dict) or not case.get("id") or "args" not in case:
            errors.append(f"golden_cases[{idx}] missing id or args")
    return errors


def compute_script_hash(script_path: str) -> str:
    with open(script_path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


# ---------------------------------------------------------------------------
# Intent / keyword search helper
# ---------------------------------------------------------------------------

def skill_matches_intent(manifest: dict, query: str) -> bool:
    """Return True if any intent keyword appears in the query string."""
    query_lower = query.lower()
    intent_tokens = []
    for field in ("intent", "description"):
        raw = manifest.get(field, "")
        intent_tokens += [t.strip().lower() for t in re.split(r"[,，；;/\s]+", raw) if t.strip()]
    for kw in manifest.get("keywords", []):
        intent_tokens.append(kw.lower())
    return any(token and token in query_lower for token in intent_tokens)


# ---------------------------------------------------------------------------
# Post-condition checker (runs on the read-back result dict)
# ---------------------------------------------------------------------------

def evaluate_postcondition(condition: dict, read_back: dict) -> tuple[bool, str]:
    """
    Evaluate one postcondition against *read_back* (the dict returned by nx_body_check,
    nx_features, nx_query, etc.).  Returns (passed, reason).
    """
    check = condition.get("check")
    name = condition.get("description", check)

    if check == "body_check":
        errors = read_back.get("errors", read_back.get("data", {}).get("errors", 0))
        passed = (isinstance(errors, int) and errors == 0) or errors is True or errors == []
        return passed, ("no geometry errors" if passed else f"body_check: {errors}")

    if check == "feature_exists":
        fname = condition.get("feature_name", "")
        items = read_back.get("items", read_back.get("data", {}).get("items", []))
        names = {i.get("name", "") for i in items if isinstance(i, dict)}
        passed = fname in names
        return passed, (f"feature {fname!r} exists" if passed else f"feature {fname!r} not found in {sorted(names)}")

    if check in ("body_count", "face_count", "edge_count"):
        key_map = {"body_count": "count", "face_count": "faces", "edge_count": "edges"}
        key = key_map[check]
        value = read_back.get(key, read_back.get("data", {}).get(key))
        lo, hi = condition.get("min"), condition.get("max")
        if value is None:
            return False, f"{check}: field {key!r} not found in read_back"
        if lo is not None and value < lo:
            return False, f"{check}: {value} < min {lo}"
        if hi is not None and value > hi:
            return False, f"{check}: {value} > max {hi}"
        return True, f"{check}: {value} in [{lo}, {hi}]"

    if check == "dim_range":
        field = condition.get("field", "")
        value = read_back.get(field, read_back.get("data", {}).get(field))
        lo, hi = condition.get("min"), condition.get("max")
        if value is None:
            return False, f"dim_range: field {field!r} not found"
        try:
            v = float(value)
        except (TypeError, ValueError):
            return False, f"dim_range: {value!r} is not numeric"
        if lo is not None and v < lo:
            return False, f"dim_range {field}: {v} < {lo}"
        if hi is not None and v > hi:
            return False, f"dim_range {field}: {v} > {hi}"
        return True, f"dim_range {field}: {v}"

    if check in ("finish_check", "draft_check"):
        passed_val = read_back.get("passed", read_back.get("data", {}).get("passed"))
        passed = bool(passed_val)
        return passed, (f"{check}: passed" if passed else f"{check}: {read_back.get('error') or read_back}")

    if check == "nx_query_field":
        qfield = condition.get("query_field", "")
        value = read_back.get("data", {}).get(qfield)
        lo, hi = condition.get("min"), condition.get("max")
        if value is None:
            return False, f"nx_query_field {qfield!r} not found"
        if lo is not None and value < lo:
            return False, f"nx_query_field {qfield}: {value} < {lo}"
        if hi is not None and value > hi:
            return False, f"nx_query_field {qfield}: {value} > {hi}"
        return True, f"nx_query_field {qfield}: {value}"

    return False, f"Unknown postcondition check: {check!r}"


# ---------------------------------------------------------------------------
# Acceptance gate result
# ---------------------------------------------------------------------------

class AcceptanceResult:
    def __init__(self, skill_name: str):
        self.skill_name = skill_name
        self.cases: list[dict[str, Any]] = []
        self.passed = False
        self.errors: list[str] = []

    def add_case(self, case_id: str, ok: bool, detail: str, run_data: dict | None = None):
        self.cases.append({"case_id": case_id, "passed": ok, "detail": detail, "run": run_data})

    def finalise(self):
        self.passed = all(c["passed"] for c in self.cases) and len(self.cases) > 0 and not self.errors
        return self

    @property
    def failed_count(self) -> int:
        return sum(1 for c in self.cases if not c['passed'])

    def to_dict(self) -> dict:
        return {
            "skill": self.skill_name, "passed": self.passed,
            "total": len(self.cases),
            "passed_count": sum(1 for c in self.cases if c["passed"]),
            "failed_count": sum(1 for c in self.cases if not c["passed"]),
            "errors": self.errors,
            "cases": self.cases,
        }

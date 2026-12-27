# -*- coding: utf-8 -*-
"""
Skill registry: intent search, group lazy-load, draft→verified state machine.

Extends nx_extension_tools to support full skill-package manifests.
Tools exposed:
  nx_skill_search   - intent-based search before the LLM touches API docs
  nx_skill_status   - read status, hash, postconditions for one skill
  nx_skill_accept   - run the acceptance gate for a draft skill (offline mock or live)
  nx_skill_promote  - mark a passed gate as 'verified' and pin the hash
  nx_skill_deprecate - retire a skill

Skill discovery order (search → reuse → minimal-code → sink):
  1.  nx_skill_search(intent=<user intent>) → hits verified skills first
  2a. Hit found → parameterized call or minimal diff from template → nx_run_journal
  2b. No hit   → nx_api_search / nx_api_member → minimal code → prepare → confirm
                  → execute → read-back → postconditions → nx_skill_accept
                  → nx_skill_promote if accepted
"""

import hashlib
import json
import os
import re
import threading
from pathlib import Path

from nx_skill_contract import (
    validate_manifest, skill_matches_intent, compute_script_hash,
    evaluate_postcondition, AcceptanceResult,
)

SKILL_ROOT = Path(os.environ.get(
    "NX_MCP_SKILLS_DIR",
    str(Path(os.environ.get("LOCALAPPDATA", "C:/Users/Public")) / "nx-mcp" / "skills")
))
LOCK = threading.RLock()

# ---------------------------------------------------------------------------
# Tool definitions (MCP schema)
# ---------------------------------------------------------------------------

TOOLS = [
    {
        "name": "nx_skill_search",
        "description": (
            "写代码前先查 skill 库。按中文意图检索已验证的 skill/扩展工具；"
            "命中 verified skill 时返回模板路径和参数约定，直接走参数化调用。"
            "未命中才允许走 nx_api_search/member → 最小代码 → prepare/execute 路径。"
        ),
        "inputSchema": {
            "type": "object",
            "additionalProperties": False,
            "properties": {
                "intent":  {"type": "string", "description": "中文意图关键词，如'变半径圆角' '压死边展开' 'EdgeBlend'"},
                "status":  {"type": "string", "enum": ["any", "verified", "draft"], "default": "any",
                            "description": "只返回指定状态的 skill；默认返回全部"},
                "limit":   {"type": "integer", "minimum": 1, "maximum": 20, "default": 5},
            },
            "required": ["intent"],
        },
    },
    {
        "name": "nx_skill_status",
        "description": "查询一个 skill 的状态、版本、哈希、前置/后置条件、金样例列表。",
        "inputSchema": {
            "type": "object",
            "additionalProperties": False,
            "properties": {
                "name": {"type": "string", "description": "skill 名称，如 nx_user_edge_blend"},
            },
            "required": ["name"],
        },
    },
    {
        "name": "nx_skill_accept",
        "description": (
            "对 draft skill 运行验收门：执行所有 golden_cases，检查后置条件、幂等性和回滚。"
            "需要活跃 NX 会话（write 权限）；--offline 模式用 mock bridge 只验证协议结构。"
            "通过后调用 nx_skill_promote 将状态提升到 verified。"
        ),
        "inputSchema": {
            "type": "object",
            "additionalProperties": False,
            "properties": {
                "name":    {"type": "string", "description": "skill 名称"},
                "offline": {"type": "boolean", "default": False,
                            "description": "true 时不连 NX，只验证清单结构和静态分析"},
                "idempotency_runs": {"type": "integer", "minimum": 1, "maximum": 5, "default": 3,
                                     "description": "每个 golden case 重复执行次数以验证幂等性"},
            },
            "required": ["name"],
        },
    },
    {
        "name": "nx_skill_promote",
        "description": "把通过验收门的 skill 状态从 draft/failed 提升到 verified，并固化脚本哈希。",
        "inputSchema": {
            "type": "object",
            "additionalProperties": False,
            "properties": {
                "name":        {"type": "string"},
                "gate_run_id": {"type": "string", "description": "nx_skill_accept 返回的 gate_run_id"},
            },
            "required": ["name", "gate_run_id"],
        },
    },
    {
        "name": "nx_skill_deprecate",
        "description": "将 skill 标记为 deprecated，从检索结果中隐藏但保留历史记录。",
        "inputSchema": {
            "type": "object",
            "additionalProperties": False,
            "properties": {
                "name":   {"type": "string"},
                "reason": {"type": "string"},
            },
            "required": ["name"],
        },
    },
]

# ---------------------------------------------------------------------------
# Registry (in-memory, rebuilt from SKILL_ROOT on reload)
# ---------------------------------------------------------------------------

_registry: dict[str, dict] = {}  # name → manifest dict (enriched with _path, _script)
_gate_results: dict[str, AcceptanceResult] = {}  # gate_run_id → AcceptanceResult


def _load_skill(path: Path) -> tuple[str, dict] | tuple[None, None]:
    """Load and validate one skill manifest; return (name, manifest) or (None, None)."""
    try:
        raw = path.read_bytes()
        manifest = json.loads(raw.decode("utf-8-sig"))
        errors = validate_manifest(manifest)
        if errors:
            return None, None
        name = manifest["name"]
        script_path = (path.parent / manifest["file"]).resolve()
        if not script_path.exists():
            return None, None
        manifest["_path"] = str(path)
        manifest["_script"] = str(script_path)
        return name, manifest
    except Exception:
        return None, None


def reload_registry():
    """Scan SKILL_ROOT and rebuild _registry."""
    global _registry
    new_reg = {}
    if SKILL_ROOT.exists():
        for path in sorted(SKILL_ROOT.rglob("*.json")):
            name, manifest = _load_skill(path)
            if name:
                new_reg[name] = manifest
    with LOCK:
        _registry = new_reg
    return new_reg


reload_registry()


# ---------------------------------------------------------------------------
# Tool handlers
# ---------------------------------------------------------------------------

def _handle_search(args: dict) -> dict:
    intent = args.get("intent", "").strip()
    status_filter = args.get("status", "any")
    limit = int(args.get("limit", 5))

    with LOCK:
        manifests = dict(_registry)

    hits = []
    # Verified skills ranked first, then draft
    for status_prio in (("verified",), ("draft", "failed")):
        for name, manifest in manifests.items():
            if status_filter != "any" and manifest.get("status") != status_filter:
                continue
            if manifest.get("status") not in status_prio:
                continue
            if not skill_matches_intent(manifest, intent):
                continue
            hits.append({
                "name": name,
                "status": manifest.get("status", "draft"),
                "description": manifest.get("description", ""),
                "intent": manifest.get("intent", ""),
                "template": manifest.get("template"),
                "applies_to": manifest.get("applies_to", {}),
                "golden_cases_count": len(manifest.get("golden_cases", [])),
                "usage_hint": (
                    "命中已验证 skill → 优先参数化调用或最小改动，禁止从零重写。"
                    if manifest.get("status") == "verified"
                    else "此 skill 仍为 draft，调用前请确认 golden_cases 已通过。"
                ),
                "call_via": "nx_run_journal",
                "script": manifest.get("_script"),
            })
            if len(hits) >= limit:
                break
        if len(hits) >= limit:
            break

    return {
        "ok": True,
        "data": {
            "query": intent,
            "hits": hits,
            "hint": (
                "找到匹配的 verified skill，请优先复用。" if any(h["status"] == "verified" for h in hits)
                else ("找到 draft skill，建议运行 nx_skill_accept 验收后再使用。" if hits
                      else "未命中 skill 库 → 走 nx_api_search/member → 最小代码 → prepare/execute → 验收后沉淀。")
            ),
        },
    }


def _handle_status(args: dict) -> dict:
    name = args.get("name", "").strip()
    with LOCK:
        manifest = _registry.get(name)
    if not manifest:
        return {"ok": False, "error": {"code": "SKILL_NOT_FOUND", "message": f"skill {name!r} 不在注册表中。",
                                        "hint": "调用 nx_skill_search 列出可用 skill。"}}
    return {
        "ok": True,
        "data": {
            "name": name,
            "status": manifest.get("status"),
            "version": manifest.get("version"),
            "hash": manifest.get("hash"),
            "description": manifest.get("description"),
            "intent": manifest.get("intent"),
            "preconditions": manifest.get("preconditions", []),
            "postconditions": manifest.get("postconditions", []),
            "golden_cases": [{"id": c["id"], "description": c.get("description", ""),
                               "expect_ok": c.get("expect_ok", True)}
                             for c in manifest.get("golden_cases", [])],
            "applies_to": manifest.get("applies_to", {}),
            "fallback": manifest.get("fallback"),
            "template": manifest.get("template"),
        },
    }


def _handle_accept(args: dict, invoke_fn=None) -> dict:
    """
    Run the acceptance gate.

    *invoke_fn* is a callable(tool_name, arguments) → result dict.
    When offline=True or invoke_fn is None the gate validates structure only.
    """
    name = args.get("name", "").strip()
    offline = args.get("offline", False)
    idempotency_runs = int(args.get("idempotency_runs", 3))

    with LOCK:
        manifest = _registry.get(name)
    if not manifest:
        return {"ok": False, "error": {"code": "SKILL_NOT_FOUND", "message": f"skill {name!r} 不在注册表中。"}}

    errors = validate_manifest(manifest)
    if errors:
        return {"ok": False, "error": {"code": "INVALID_MANIFEST", "message": " | ".join(errors)}}

    result = AcceptanceResult(name)
    import uuid
    gate_run_id = uuid.uuid4().hex

    golden_cases = manifest.get("golden_cases", [])
    if not golden_cases:
        result.errors.append("No golden_cases defined — at least 1 positive + 1 negative case required")
        result.finalise()
        return {"ok": False, "data": result.to_dict(),
                "error": {"code": "NO_GOLDEN_CASES", "message": result.errors[0],
                          "hint": "在 skill 清单中添加 golden_cases，包含至少 1 个 expect_ok=true 和 1 个 expect_ok=false 的用例。"}}

    has_positive = any(c.get("expect_ok", True) for c in golden_cases)
    has_negative = any(not c.get("expect_ok", True) for c in golden_cases)
    if not has_negative:
        result.errors.append("At least one negative golden_case (expect_ok: false) is required")

    postconditions = manifest.get("postconditions", [])

    if offline or invoke_fn is None:
        # Structural validation only
        for case in golden_cases:
            case_id = case["id"]
            schema = manifest.get("inputSchema", {"type": "object", "properties": {}})
            # Validate args against inputSchema
            try:
                from nx_protocol import validate as _val
                _val(case.get("args", {}), schema)
                result.add_case(case_id, True, "offline: schema valid")
            except Exception as exc:
                result.add_case(case_id, False, f"offline: schema validation failed: {exc}")
        result.finalise()
        gate_pass = result.passed and not result.errors
        with LOCK:
            _gate_results[gate_run_id] = result
        return {
            "ok": gate_pass,
            "data": {**result.to_dict(), "gate_run_id": gate_run_id, "mode": "offline"},
            "error": (None if gate_pass else {
                "code": "ACCEPTANCE_FAILED",
                "message": f"{result.failed_count} case(s) failed or manifest errors found.",
                "hint": "修复 golden_cases 或 postconditions 后重新运行 nx_skill_accept。"
            }),
        }

    # --- Live gate (requires active NX session) ---
    script_hash = compute_script_hash(manifest["_script"])
    if manifest.get("hash") and manifest["hash"] != script_hash:
        result.errors.append(f"Script hash mismatch: pinned={manifest['hash'][:12]}… current={script_hash[:12]}…")

    for case in golden_cases:
        case_id = case["id"]
        expect_ok = case.get("expect_ok", True)
        case_args = case.get("args", {})
        expect_code = case.get("expect_error_code")

        try:
            # Run the skill via the controlled execution path
            exec_result = invoke_fn("nx_run_journal", {
                "action": "prepare",
                "code": Path(manifest["_script"]).read_text(encoding="utf-8"),
                "args": case_args,
                "permission": manifest.get("permission", "write"),
                "entry_point": manifest.get("entry_point", "main"),
                "style": "script",
                "name": f"skill_accept:{name}/{case_id}",
            })

            # For offline testing mock approve
            if exec_result.get("ok"):
                plan = exec_result.get("result", exec_result.get("data", {}))
                approval_id = plan.get("approval_id", "")
                confirmation = plan.get("confirmation", "")
                if approval_id:
                    exec_result = invoke_fn("nx_run_journal", {
                        "action": "execute",
                        "approval_id": approval_id,
                        "confirmation": confirmation,
                        "confirmed_by": "nx_skill_accept_gate",
                    })

            actual_ok = exec_result.get("ok", False)
            actual_code = (exec_result.get("error") or {}).get("code", "")

            if expect_ok and not actual_ok:
                result.add_case(case_id, False,
                                f"Expected ok=true; got error: {actual_code} — {(exec_result.get('error') or {}).get('message', '')[:200]}")
            elif not expect_ok and actual_ok:
                result.add_case(case_id, False, f"Expected rejection (expect_ok=false) but call succeeded")
            elif not expect_ok and expect_code and actual_code != expect_code:
                result.add_case(case_id, False, f"Expected error code {expect_code!r}, got {actual_code!r}")
            else:
                # Postcondition checks
                read_back = exec_result.get("result", exec_result.get("data", {}))
                post_errors = []
                for postcond in postconditions:
                    passed, reason = evaluate_postcondition(postcond, read_back)
                    if not passed:
                        post_errors.append(reason)
                if post_errors:
                    result.add_case(case_id, False, "Postconditions failed: " + "; ".join(post_errors))
                else:
                    result.add_case(case_id, True, f"ok, {len(postconditions)} postconditions passed")

        except Exception as exc:
            result.add_case(case_id, False, f"Exception during gate: {exc}")

    if has_negative is False:
        result.errors.append("No negative golden_cases — gate requires at least one rejection test")

    result.finalise()
    with LOCK:
        _gate_results[gate_run_id] = result

    gate_pass = result.passed and not result.errors
    return {
        "ok": gate_pass,
        "data": {**result.to_dict(), "gate_run_id": gate_run_id, "mode": "live"},
        "error": (None if gate_pass else {
            "code": "ACCEPTANCE_FAILED",
            "message": f"{result.failed_count} case(s) failed.",
            "hint": "查看 cases 列表，修复失败原因后重新运行 nx_skill_accept。"
        }),
    }


def _handle_promote(args: dict) -> dict:
    name = args.get("name", "").strip()
    gate_run_id = args.get("gate_run_id", "").strip()

    with LOCK:
        gate_result = _gate_results.get(gate_run_id)
        manifest = _registry.get(name)

    if not gate_result:
        return {"ok": False, "error": {"code": "GATE_RESULT_NOT_FOUND",
                                        "message": f"未找到 gate_run_id={gate_run_id!r} 的验收结果。"}}
    if not manifest:
        return {"ok": False, "error": {"code": "SKILL_NOT_FOUND", "message": f"skill {name!r} 不在注册表中。"}}
    if not gate_result.passed:
        return {"ok": False, "error": {"code": "GATE_NOT_PASSED",
                                        "message": "验收门未通过，无法提升到 verified。",
                                        "hint": "重新运行 nx_skill_accept 直到所有用例通过。"}}

    # Update manifest on disk
    path = Path(manifest["_path"])
    try:
        raw_manifest = json.loads(path.read_bytes().decode("utf-8-sig"))
        raw_manifest["status"] = "verified"
        raw_manifest["hash"] = compute_script_hash(manifest["_script"])
        import datetime
        raw_manifest["version"] = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%d")
        path.write_text(json.dumps(raw_manifest, ensure_ascii=False, indent=2), encoding="utf-8")
        reload_registry()
        return {"ok": True, "data": {"name": name, "status": "verified",
                                      "hash": raw_manifest["hash"], "version": raw_manifest["version"]}}
    except Exception as exc:
        return {"ok": False, "error": {"code": "PROMOTE_FAILED", "message": str(exc)}}


def _handle_deprecate(args: dict) -> dict:
    name = args.get("name", "").strip()
    reason = args.get("reason", "user request").strip()
    with LOCK:
        manifest = _registry.get(name)
    if not manifest:
        return {"ok": False, "error": {"code": "SKILL_NOT_FOUND", "message": f"skill {name!r} 不在注册表中。"}}
    path = Path(manifest["_path"])
    try:
        raw_manifest = json.loads(path.read_bytes().decode("utf-8-sig"))
        raw_manifest["status"] = "deprecated"
        raw_manifest["deprecation_reason"] = reason
        path.write_text(json.dumps(raw_manifest, ensure_ascii=False, indent=2), encoding="utf-8")
        reload_registry()
        return {"ok": True, "data": {"name": name, "status": "deprecated", "reason": reason}}
    except Exception as exc:
        return {"ok": False, "error": {"code": "DEPRECATE_FAILED", "message": str(exc)}}


# ---------------------------------------------------------------------------
# Dispatch entry point (called from nx_mcp_server.py)
# ---------------------------------------------------------------------------

DEFINITIONS = {t["name"]: t for t in TOOLS}


def call_skill_tool(name: str, args: dict, invoke_fn=None) -> dict:
    if name == "nx_skill_search":
        return _handle_search(args)
    if name == "nx_skill_status":
        return _handle_status(args)
    if name == "nx_skill_accept":
        return _handle_accept(args, invoke_fn=invoke_fn)
    if name == "nx_skill_promote":
        return _handle_promote(args)
    if name == "nx_skill_deprecate":
        return _handle_deprecate(args)
    raise ValueError(f"Unknown skill tool: {name!r}")
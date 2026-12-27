"""Offline regression for the skill-package contract and acceptance gate."""
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "02_MCP_Server"))
import nx_skill_contract as contract
import nx_skill_tools as skills


# ---------------------------------------------------------------------------
# helpers
# ---------------------------------------------------------------------------

def _build_manifest(**overrides):
    base = {
        "name": "nx_skill_test_blend",
        "description": "Test skill for acceptance gate unit tests.",
        "file": "test_blend.py",
        "intent": "blend, fillet, 圆角",
        "status": "draft",
        "permission": "write",
        "golden_cases": [
            {"id": "pos_1", "args": {"body_tag": "123", "edge_tags": ["456"], "radii": [2.0]}, "expect_ok": True},
            {"id": "neg_bad_radius", "args": {"body_tag": "123", "edge_tags": ["456"], "radii": [0.0]}, "expect_ok": False, "expect_error_code": "INVALID_RADIUS"},
        ],
        "postconditions": [
            {"description": "body check ok", "check": "body_check"},
        ],
        "applies_to": {"nx_versions": ["NX2512"], "licenses": ["NXOpen"]},
    }
    base.update(overrides)
    return base


def _make_skill_on_disk(directory: Path, manifest: dict, script_content: str = "def main(args): return {'ok': True}") -> Path:
    script_path = directory / (manifest["name"] + ".py")
    manifest_path = directory / (manifest["name"] + ".json")
    script_path.write_text(script_content, encoding="utf-8")
    full = dict(manifest)
    full["file"] = script_path.name
    full["_script"] = str(script_path)
    full["_path"] = str(manifest_path)
    manifest_path.write_text(json.dumps(full, ensure_ascii=False, indent=2), encoding="utf-8")
    return manifest_path


# ---------------------------------------------------------------------------
# Contract / schema validation tests
# ---------------------------------------------------------------------------

class ManifestValidationTests(unittest.TestCase):

    def test_valid_manifest_has_no_errors(self):
        errors = contract.validate_manifest(_build_manifest())
        self.assertEqual(errors, [], errors)

    def test_missing_required_fields_are_reported(self):
        for field in ("name", "description", "file", "intent", "status"):
            m = {k: v for k, v in _build_manifest().items() if k != field}
            errors = contract.validate_manifest(m)
            self.assertTrue(any(field in e for e in errors), f"Missing error for required field {field!r}")

    def test_invalid_name_pattern_is_rejected(self):
        errors = contract.validate_manifest(_build_manifest(name="bad_name"))
        self.assertTrue(any("name" in e.lower() for e in errors))

    def test_invalid_permission_is_rejected(self):
        errors = contract.validate_manifest(_build_manifest(permission="admin"))
        self.assertTrue(any("permission" in e for e in errors))

    def test_golden_case_without_id_or_args_is_reported(self):
        m = _build_manifest(golden_cases=[{"description": "oops"}])
        errors = contract.validate_manifest(m)
        self.assertTrue(any("golden_cases" in e for e in errors))

    def test_unknown_status_is_reported(self):
        errors = contract.validate_manifest(_build_manifest(status="unknown"))
        self.assertTrue(any("status" in e for e in errors))


# ---------------------------------------------------------------------------
# Intent search tests
# ---------------------------------------------------------------------------

class IntentSearchTests(unittest.TestCase):

    def _manifests(self):
        return [
            _build_manifest(name="nx_skill_edge_blend", intent="外观圆角, blend", status="verified"),
            _build_manifest(name="nx_skill_flat_pattern", intent="展开, 钣金, unfold", status="draft"),
            _build_manifest(name="nx_skill_boss", intent="凸台, boss", status="draft"),
        ]

    def test_intent_matches_chinese_keyword(self):
        m = self._manifests()[0]
        self.assertTrue(contract.skill_matches_intent(m, "我需要做外观圆角"))

    def test_intent_does_not_match_unrelated_query(self):
        m = self._manifests()[0]
        self.assertFalse(contract.skill_matches_intent(m, "钣金展开操作"))

    def test_intent_matches_english_keyword(self):
        m = self._manifests()[0]
        self.assertTrue(contract.skill_matches_intent(m, "EdgeBlendBuilder blend radius"))


# ---------------------------------------------------------------------------
# Postcondition evaluator tests
# ---------------------------------------------------------------------------

class PostconditionTests(unittest.TestCase):

    def test_body_check_passes_on_zero_errors(self):
        passed, reason = contract.evaluate_postcondition(
            {"check": "body_check"}, {"errors": 0, "data": {}})
        self.assertTrue(passed)

    def test_body_check_fails_on_nonzero_errors(self):
        passed, _ = contract.evaluate_postcondition(
            {"check": "body_check"}, {"errors": 3})
        self.assertFalse(passed)

    def test_feature_exists_passes_when_name_present(self):
        passed, _ = contract.evaluate_postcondition(
            {"check": "feature_exists", "feature_name": "圆角1"},
            {"items": [{"name": "圆角1"}, {"name": "块1"}]})
        self.assertTrue(passed)

    def test_feature_exists_fails_when_name_absent(self):
        passed, _ = contract.evaluate_postcondition(
            {"check": "feature_exists", "feature_name": "missing"},
            {"items": [{"name": "块1"}]})
        self.assertFalse(passed)

    def test_dim_range_passes_within_bounds(self):
        passed, _ = contract.evaluate_postcondition(
            {"check": "dim_range", "field": "volume", "min": 10, "max": 1000},
            {"volume": 500})
        self.assertTrue(passed)

    def test_dim_range_fails_below_min(self):
        passed, _ = contract.evaluate_postcondition(
            {"check": "dim_range", "field": "volume", "min": 100, "max": 1000},
            {"volume": 5})
        self.assertFalse(passed)

    def test_body_count_range_check(self):
        passed, _ = contract.evaluate_postcondition(
            {"check": "body_count", "min": 1, "max": 2},
            {"count": 1})
        self.assertTrue(passed)

    def test_finish_check_passes(self):
        passed, _ = contract.evaluate_postcondition(
            {"check": "finish_check"}, {"passed": True})
        self.assertTrue(passed)


# ---------------------------------------------------------------------------
# Offline acceptance gate tests
# ---------------------------------------------------------------------------

class AcceptanceGateTests(unittest.TestCase):

    def setUp(self):
        self._tmpdir = tempfile.TemporaryDirectory()
        self.tmp = Path(self._tmpdir.name)

    def tearDown(self):
        self._tmpdir.cleanup()
        # Reset skill registry to empty state
        skills.reload_registry()

    def _register(self, manifest, script_content="def main(args): return {'ok': True}"):
        _make_skill_on_disk(self.tmp, manifest, script_content)
        import os
        old_root = str(skills.SKILL_ROOT)
        skills.SKILL_ROOT.__class__ = type(self.tmp)
        # Monkey-patch the registry for the test
        with skills.LOCK:
            full = dict(manifest)
            full["_path"] = str(self.tmp / (manifest["name"] + ".json"))
            full["_script"] = str(self.tmp / (manifest["name"] + ".py"))
            skills._registry[manifest["name"]] = full
        return manifest["name"]

    def test_offline_valid_manifest_passes_structural_gate(self):
        name = self._register(_build_manifest())
        result = skills._handle_accept({"name": name, "offline": True})
        self.assertTrue(result["ok"], result)
        self.assertEqual(result["data"]["passed_count"], 2)

    def test_offline_missing_golden_case_id_fails_gate(self):
        m = _build_manifest(golden_cases=[{"description": "broken", "args": {}}])
        name = self._register(m)
        result = skills._handle_accept({"name": name, "offline": True})
        # validate_manifest should catch this
        self.assertFalse(result["ok"])

    def test_nonexistent_skill_returns_not_found(self):
        result = skills._handle_accept({"name": "nx_skill_does_not_exist", "offline": True})
        self.assertFalse(result["ok"])
        self.assertEqual(result["error"]["code"], "SKILL_NOT_FOUND")

    def test_search_returns_verified_skills_first(self):
        verified = _build_manifest(name="nx_skill_a", status="verified", intent="圆角 blend")
        draft = _build_manifest(name="nx_skill_b", status="draft", intent="圆角 blend")
        with skills.LOCK:
            for m in (verified, draft):
                full = dict(m)
                full["_path"] = str(self.tmp / (m["name"] + ".json"))
                full["_script"] = str(self.tmp / (m["name"] + ".py"))
                skills._registry[m["name"]] = full
        result = skills._handle_search({"intent": "圆角"})
        self.assertTrue(result["ok"])
        hits = result["data"]["hits"]
        self.assertGreater(len(hits), 0)
        # First hit should be verified
        self.assertEqual(hits[0]["status"], "verified")

    def test_search_no_hit_gives_fallback_hint(self):
        result = skills._handle_search({"intent": "不可能命中的关键词xyz"})
        self.assertTrue(result["ok"])
        self.assertEqual(result["data"]["hits"], [])
        self.assertIn("nx_api_search", result["data"]["hint"])

    def test_promote_requires_passed_gate(self):
        # Try promoting without a valid gate_run_id
        result = skills._handle_promote({"name": "nx_skill_test_blend", "gate_run_id": "nonexistent-id"})
        self.assertFalse(result["ok"])
        self.assertEqual(result["error"]["code"], "GATE_RESULT_NOT_FOUND")

    def test_offline_gate_cannot_promote_a_skill(self):
        name = self._register(_build_manifest())
        gate = skills._handle_accept({"name": name, "offline": True})
        result = skills._handle_promote({"name": name, "gate_run_id": gate["data"]["gate_run_id"]})
        self.assertFalse(result["ok"])
        self.assertEqual(result["error"]["code"], "LIVE_EVIDENCE_REQUIRED")

    def test_live_gate_never_confirms_and_executes_its_own_code(self):
        name = self._register(_build_manifest())
        calls = []
        result = skills._handle_accept({"name": name, "offline": False}, invoke_fn=lambda *a: calls.append(a))
        self.assertFalse(result["ok"])
        self.assertEqual(result["error"]["code"], "SKILL_ACCEPT_REQUIRES_STEP_REVIEW")
        self.assertEqual(calls, [])

    def test_deprecate_marks_manifest_as_deprecated(self):
        name = self._register(_build_manifest())
        result = skills._handle_deprecate({"name": name, "reason": "superseded"})
        self.assertTrue(result["ok"])
        self.assertEqual(result["data"]["status"], "deprecated")

    def test_negative_case_required_check(self):
        # Manifest with no negative cases should warn
        m = _build_manifest(golden_cases=[
            {"id": "pos", "args": {}, "expect_ok": True}
        ])
        name = self._register(m)
        result = skills._handle_accept({"name": name, "offline": True})
        self.assertFalse(result["ok"])
        self.assertTrue(any("negative" in e.lower() for e in result["data"]["errors"]))


if __name__ == "__main__":
    unittest.main()

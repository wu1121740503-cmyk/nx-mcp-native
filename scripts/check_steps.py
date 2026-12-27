"""Regression checks for focus-free writes and cross-client step acknowledgement."""
import copy
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "02_MCP_Server"))
import nx_runtime_tools as runtime
import nx_step_tools as steps


class StepTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        state_patch = patch.object(runtime, "STATE", Path(folder.name))
        state_patch.start()
        self.addCleanup(state_patch.stop)
        self.binding = {"pid": 100, "ui_thread_id": 200, "foreground": False}
        self.state = {"pid": 100, "part_tag": 5, "display_part_tag": 5,
                      "native_thread_id": 200, "counts": {"bodies": 1, "faces": 6, "edges": 12, "features": 1},
                      "feature_tags": [7], "created_features": [], "state_revision": "one",
                      "view_refreshed": True}
        observe_patch = patch.object(steps, "observe", side_effect=lambda *a, **k: copy.deepcopy(self.state))
        self.observe = observe_patch.start()
        self.addCleanup(observe_patch.stop)

    def execute(self, response=None):
        return steps.execute("nx_block", {}, self.binding, lambda: response or {"ok": True, "data": {}})

    def test_write_completes_with_another_app_foreground(self):
        card = self.execute()["meta"]["step"]
        self.assertEqual(card["status"], "awaiting_ack")
        self.assertTrue(card["view_refreshed"])
        self.assertEqual(card["native_thread_id"], 200)

    def test_second_write_rejected_before_operation_runs(self):
        self.execute()
        with patch("builtins.print") as operation:
            with self.assertRaises(steps.StepError) as failure:
                steps.execute("nx_cyl", {}, self.binding, operation)
            self.assertEqual(failure.exception.code, "STEP_ACK_REQUIRED")
            operation.assert_not_called()

    def test_receipt_survives_module_state_reset(self):
        card = self.execute()["meta"]["step"]
        self.assertEqual(steps.latest(100)["step_id"], card["step_id"])

    def test_ack_allows_exactly_next_step(self):
        card = self.execute()["meta"]["step"]
        steps.call({"action": "ack", "step_id": card["step_id"]}, self.binding)
        other = self.execute()["meta"]["step"]
        self.assertNotEqual(other["step_id"], card["step_id"])

    def test_wrong_receipt_rejected(self):
        self.execute()
        with self.assertRaises(steps.StepError):
            steps.call({"action": "ack", "step_id": "wrong"}, self.binding)

    def test_manual_change_rejected_on_ack(self):
        card = self.execute()["meta"]["step"]
        self.state["state_revision"] = "changed"
        with self.assertRaises(steps.StepError) as failure:
            steps.call({"action": "ack", "step_id": card["step_id"]}, self.binding)
        self.assertEqual(failure.exception.code, "STEP_STATE_CHANGED")

    def test_timeout_retains_closed_gate(self):
        with self.assertRaises(steps.StepError):
            self.execute({"ok": False, "error": {"code": "NX_TIMEOUT"}})
        self.assertEqual(steps.latest(100)["status"], "unresolved")
        with self.assertRaises(steps.StepError):
            self.execute()

    def test_recover_requires_exact_fresh_revision_and_still_requires_ack(self):
        with self.assertRaises(steps.StepError):
            self.execute({"ok": False, "error": {"code": "NX_TIMEOUT"}})
        card = steps.latest(100)
        with self.assertRaises(steps.StepError):
            steps.call({"action": "recover", "step_id": card["step_id"]}, self.binding)
        result = steps.call({"action": "recover", "step_id": card["step_id"], "state_revision": "one"}, self.binding)
        self.assertEqual(result["data"]["step"]["status"], "awaiting_ack")

    def test_manual_change_can_be_explicitly_reviewed(self):
        card = self.execute()["meta"]["step"]
        self.state["state_revision"] = "changed"
        result = steps.call({"action": "ack", "step_id": card["step_id"], "state_revision": "changed"}, self.binding)
        self.assertTrue(result["data"]["step"]["reviewed_external_change"])

    def test_failed_native_call_has_post_failure_readback(self):
        result = self.execute({"ok": False, "error": {"code": "NX_OP_FAILED", "message": "native rc=1"}})
        self.assertFalse(result["ok"])
        self.assertEqual(result["error"]["message"], "native rc=1")
        self.assertIn("counts_after", result["meta"]["step"])

    def test_postcondition_failure_uses_undo(self):
        with patch.object(runtime, "control", return_value={}) as undo:
            result = self.execute({"ok": True, "data": {"write_summary": {
                "undo_mark": 8, "body_check": {"passed": False}}}})
        self.assertFalse(result["ok"])
        undo.assert_called_once_with("rollback", mark_id=8, part_tag=5)


if __name__ == "__main__":
    unittest.main()

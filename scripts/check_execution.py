"""Offline regressions for confirmation, tier review, snapshots and audit."""
import concurrent.futures
import json
from pathlib import Path
import sqlite3
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "02_MCP_Server"))
import nx_execution_tools as execution


class ExecutionTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.store = Path(temporary.name)
        for replacement in (patch.object(execution, "STORE", self.store),
                            patch.object(execution, "_context", return_value={"pid": 1, "part_tag": 2, "path": "test.prt", "revision": "one"})):
            replacement.start()
            self.addCleanup(replacement.stop)

    def prepare(self, **arguments):
        response = execution.call_execution_tool({"code": "return args", "args": {"中文": [1, 2]}, **arguments}, {})
        self.assertTrue(response["ok"], response)
        return response["result"]

    def execute(self, plan, **arguments):
        return execution.call_execution_tool({"action": "execute", "approval_id": plan["approval_id"],
                                              "confirmation": plan["confirmation"], "confirmed_by": "unit_test", **arguments}, {})

    def dispatch(self, arguments, wait=180):
        folder = Path(arguments["wrapper"]).parent
        request = json.loads((folder / "execution.json").read_text(encoding="utf-8"))
        (folder / "result.json").write_text(json.dumps({"run_id": request["run_id"], "status": "succeeded", "ok": True,
                                                       "return": request["args"]}), encoding="utf-8")
        return {"ok": True, "result": {}}

    def test_multiline_snapshot_and_top_level_return(self):
        plan = self.prepare(code="value = args['中文']\nreturn {'value': value}")
        source = self.store / plan["approval_id"] / "source.py"
        self.assertNotIn(b"\r\n", source.read_bytes())
        self.assertEqual(plan["plan"]["style"], "body")
        with patch.object(execution.journals, "_dispatch", self.dispatch):
            response = self.execute(plan)
        self.assertTrue(response["ok"], response)
        self.assertEqual(response["result"]["return"], {"中文": [1, 2]})

    def test_dry_run_is_rejected_before_a_plan_is_created(self):
        response = execution.call_execution_tool({"code": "return args", "dry_run": True}, {})
        self.assertFalse(response["ok"])
        self.assertIn("dry_run", response["error"]["message"])
        self.assertFalse(any(path.is_dir() for path in self.store.iterdir()))

    def test_rejects_background_import_and_multiple_builder_commits(self):
        for code in ("import threading", "a.CommitFeature()\nb.CommitFeature()",
                     "for i in range(3):\n    builder.CommitFeature()"):
            with self.subTest(code=code):
                response = execution.call_execution_tool({"code": code, "permission": "save"}, {})
                self.assertFalse(response["ok"])
                self.assertIn("SINGLE_STEP_REQUIRED", response["error"]["message"])

    def test_permission_review(self):
        for code, level in (("workPart.Points.CreatePoint(None)", "readonly"),
                            ("workPart.SaveAs('x.prt')", "write"), ("import os", "readonly")):
            with self.subTest(code=code):
                response = execution.call_execution_tool({"code": code, "permission": level}, {})
                self.assertFalse(response["ok"])

    def test_confirmation_and_actor_required(self):
        plan = self.prepare()
        for arguments in ({"confirmation": "wrong"}, {"confirmed_by": ""}):
            self.assertFalse(self.execute(plan, **arguments)["ok"])

    def test_source_tampering_is_rejected(self):
        plan = self.prepare()
        (self.store / plan["approval_id"] / "source.py").write_text("return 99", encoding="utf-8")
        self.assertFalse(self.execute(plan)["ok"])

    def test_execute_cannot_replace_approved_arguments(self):
        plan = self.prepare()
        self.assertFalse(self.execute(plan, args={"changed": True})["ok"])

    def test_one_shot_approval_concurrently(self):
        plan = self.prepare()
        with patch.object(execution.journals, "_dispatch", self.dispatch):
            with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
                responses = list(pool.map(lambda unused: self.execute(plan), range(2)))
        self.assertEqual(sum(response["ok"] for response in responses), 1)

    def test_audit_records_rejection_confirmation_and_completion(self):
        plan = self.prepare()
        self.execute(plan, confirmation="wrong")
        with patch.object(execution.journals, "_dispatch", self.dispatch):
            self.execute(plan)
        response = execution.call_execution_tool({"action": "audit", "run_id": plan["approval_id"]}, {})
        events = {item["event"] for item in response["result"]["events"]}
        self.assertTrue({"prepared", "rejected", "confirmed", "succeeded"}.issubset(events))

    def test_non_json_arguments_and_path_traversal_are_rejected(self):
        self.assertFalse(execution.call_execution_tool({"code": "return args", "args": {"x": float("nan")}}, {})["ok"])
        self.assertFalse(execution.call_execution_tool({"action": "result", "run_id": "../escape"}, {})["ok"])


if __name__ == "__main__":
    unittest.main()

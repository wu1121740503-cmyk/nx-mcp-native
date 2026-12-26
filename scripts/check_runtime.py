"""Offline behavior regressions for contracts, transaction recovery and extensions."""
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import sys
import tempfile
import threading
import time
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "02_MCP_Server"))
import nx_protocol as protocol
import nx_runtime_tools as runtime
import nx_extension_tools as extension


class ProtocolTests(unittest.TestCase):
    def test_controlled_return_strings_are_not_guessed_as_numbers(self):
        value = {"return": {"count": "4", "pin": "001", "connected": "0", "value": 3.5}}
        result = protocol.envelope({"ok": True, "result": value}, "nx_run_journal")
        self.assertEqual(result["data"], value)
        self.assertIs(result["data"]["return"]["connected"], value["return"]["connected"])

    def test_legacy_body_keys_become_typed_rows(self):
        result = protocol.envelope({"ok": True, "_legacy": True,
            "result": {"count": "2", "65576|solid|faces": "39", "65570|sheet|faces": "4"}}, "nx_bodies")
        self.assertEqual(result["data"], {"count": 2, "items": [
            {"tag": 65576, "type": "solid", "faces": 39}, {"tag": 65570, "type": "sheet", "faces": 4}]})
        self.assertIsNone(result["error"])

    def test_legacy_edge_and_face_results_expose_native_geometry_rows(self):
        edges = protocol.envelope({"ok": True, "_legacy": True, "result": {
            "info": "edges=2 total=9 body=65576 list=e0:tag=41,len=12.500,f=51|52 e1:tag=42,len=3.000,f=53 "}}, "nx_edges")
        self.assertEqual(edges["data"]["items"][0]["tag"], 41)
        self.assertEqual(edges["data"]["items"][0]["length"], 12.5)
        self.assertEqual(edges["data"]["items"][0]["face_tags"], [51, 52])
        faces = protocol.envelope({"ok": True, "_legacy": True, "result": {
            "info": "faces=1 body=65576 list=f0:tag=51,type=22,area=40.50 "}}, "nx_faces")
        self.assertEqual(faces["data"]["items"][0]["tag"], 51)
        self.assertEqual(faces["data"]["items"][0]["area"], 40.5)

    def test_failures_have_actionable_hint_and_native_meta(self):
        result = protocol.envelope({"ok": False, "error": "bad tag"}, "nx_blend", 12.3456, 7)
        self.assertEqual(result["meta"]["elapsed_ms"], 12.346)
        self.assertEqual(result["meta"]["request_id"], 7)
        self.assertTrue(result["error"]["hint"])
        self.assertIs(result["ok"], False)

    def test_schema_boolean_is_not_a_count_and_free_objects_are_valid(self):
        with self.assertRaises(ValueError):
            protocol.validate(True, {"type": "integer"})
        protocol.validate({"nested": {"arbitrary": [1, 2]}}, {"type": "object", "additionalProperties": True})
        with self.assertRaises(ValueError):
            protocol.validate("not_ok", {"type": "string", "pattern": "^ok$"})

    def test_body_vectors_are_numeric_and_feature_names_are_identifiers(self):
        body = protocol.envelope({"ok": True, "_legacy": True, "result": {
            "tag": "25", "bbox": "-1.25,0,2,8,9,10", "size": "9.25 x 9 x 8"}}, "nx_bodyinfo")["data"]
        self.assertEqual(body["bbox"], [-1.25, 0, 2, 8, 9, 10])
        self.assertEqual(body["size"], [9.25, 9, 8])
        features = protocol.envelope({"ok": True, "_legacy": True,
            "result": {"count": "1", "f12": "001"}}, "nx_features")["data"]
        self.assertEqual(features["items"], [{"index": 12, "name": "001"}])


class RuntimeTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.state = Path(temp.name)
        self.pool = ThreadPoolExecutor(max_workers=1)
        self.addCleanup(lambda: self.pool.shutdown(wait=True))
        for replacement in (patch.object(runtime, "STATE", self.state), patch.object(runtime, "JOBS", {}),
                            patch.object(runtime, "POOL", self.pool)):
            replacement.start()
            self.addCleanup(replacement.stop)
        self.model, self.controls = [], []

    def control(self, action, **arguments):
        self.controls.append((action, arguments))
        if action == "begin":
            self.snapshot = list(self.model)
            return {"mark_id": 90, "part_tag": 1}
        if action == "rollback":
            self.model[:] = self.snapshot
        return {"mark_id": 90, "part_tag": 1}

    def invoke(self, name, arguments, **extra):
        if name == "nx_fail":
            return protocol.envelope({"ok": False, "error": {"message": "feature failed"}}, name)
        self.model.append((name, arguments))
        return protocol.envelope({"ok": True, "data": {"tag": 100 + len(self.model)}}, name)

    def wait_job(self, job_id):
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline:
            record = runtime.job({"action": "result", "job_id": job_id}, self.invoke, {})["data"]
            if record["status"] not in {"queued", "running"}:
                return record
            time.sleep(0.01)
        self.fail("job did not finish in five seconds")

    def test_batch_refs_pass_real_tag_and_failure_rolls_back_all_steps(self):
        registry = {name: {} for name in ("nx_block", "nx_blend", "nx_fail")}
        steps = [{"tool": "nx_block"}, {"tool": "nx_blend", "arguments": {"body": {"$ref": "0.data.tag", "as": "string"}}}]
        with patch.object(runtime, "control", self.control):
            result = runtime.batch({"steps": steps}, self.invoke, registry)
            self.assertTrue(result["ok"], result)
            self.assertEqual(self.model[1][1]["body"], "101")
            self.model.clear()
            result = runtime.batch({"steps": steps + [{"tool": "nx_fail"}]}, self.invoke, registry)
        self.assertFalse(result["ok"])
        self.assertTrue(result["data"]["rolled_back"])
        self.assertEqual(self.model, [])
        self.assertEqual([a for a, _ in self.controls], ["begin", "commit", "begin", "rollback"])

    def test_batch_forbids_disk_side_effects_before_creating_undo_mark(self):
        for name in ("nx_save", "nx_export_dwg", "nx_open", "nx_import_step", "nx_run_journal"):
            with patch.object(runtime, "control") as control:
                with self.assertRaises(ValueError):
                    runtime.batch({"steps": [{"tool": name}]}, self.invoke, {name: {}})
                control.assert_not_called()

    def test_invalid_batch_reference_triggers_model_rollback(self):
        steps = [{"tool": "nx_block"}, {"tool": "nx_block", "arguments": {"body": {"$ref": "8.data.tag"}}}]
        with patch.object(runtime, "control", self.control):
            result = runtime.batch({"steps": steps}, self.invoke, {"nx_block": {}})
        self.assertFalse(result["ok"])
        self.assertTrue(result["data"]["rolled_back"])
        self.assertEqual(self.model, [])

    def test_submitted_job_persists_result_and_sends_progress_token(self):
        notifications = []
        response = runtime.job({"action": "submit", "tool": "nx_block", "arguments": {}},
            self.invoke, {"nx_block": {}}, notifications.append, token="client-token")
        record = self.wait_job(response["data"]["job_id"])
        self.assertEqual(record["status"], "succeeded")
        saved = json.loads((self.state / "jobs" / (record["job_id"] + ".json")).read_text(encoding="utf8"))
        self.assertEqual(saved["result"]["data"]["tag"], 101)
        self.assertTrue(notifications)
        self.assertEqual(notifications[-1]["params"]["progressToken"], "client-token")

    def test_queued_job_cancellation_never_calls_tool(self):
        release = threading.Event()
        self.addCleanup(release.set)
        blocker = self.pool.submit(release.wait)
        calls = []
        response = runtime.job({"action": "submit", "tool": "nx_block"},
            lambda *args, **kwargs: calls.append(args), {"nx_block": {}})
        job_id = response["data"]["job_id"]
        runtime.job({"action": "cancel", "job_id": job_id}, self.invoke, {})
        release.set()
        blocker.result(timeout=2)
        record = self.wait_job(job_id)
        self.assertEqual(record["status"], "cancelled")
        self.assertEqual(calls, [])

    def test_running_cooperative_cancel_is_reported_as_cancelled(self):
        entered, release = threading.Event(), threading.Event()
        self.addCleanup(release.set)
        def invocation(name, values, **kwargs):
            entered.set()
            release.wait(3)
            self.assertTrue(kwargs["cancel"]())
            return protocol.envelope({"ok": False, "error": {"code": "CANCELLED", "message": "cancelled before NX write"}}, name)
        response = runtime.job({"action": "submit", "tool": "nx_block"}, invocation, {"nx_block": {}})
        self.assertTrue(entered.wait(2))
        runtime.job({"action": "cancel", "job_id": response["data"]["job_id"]}, self.invoke, {})
        release.set()
        self.assertEqual(self.wait_job(response["data"]["job_id"])["status"], "cancelled")

    def test_stored_completed_job_survives_in_memory_registry_reset(self):
        job_id = "b" * 32
        runtime._save_job({"job_id": job_id, "status": "succeeded", "result": {"ok": True, "data": {"tag": 9}}})
        record = runtime.job({"action": "result", "job_id": job_id}, self.invoke, {})["data"]
        self.assertEqual(record["result"]["data"]["tag"], 9)
        with self.assertRaises(ValueError):
            runtime.job({"action": "result", "job_id": "../escape"}, self.invoke, {})

    def test_other_live_owner_is_not_misreported_as_interrupted(self):
        job_id = "c" * 32
        runtime._save_job({"job_id": job_id, "status": "running", "owner_pid": 2222, "progress": 2})
        with patch.object(runtime, "_owner_alive", return_value=True):
            record = runtime._load_job(job_id)
            self.assertEqual(record["status"], "running")
            runtime.job({"action": "cancel", "job_id": job_id}, self.invoke, {})
        saved = json.loads((self.state / "jobs" / (job_id + ".json")).read_text(encoding="utf8"))
        self.assertNotIn("cancel_requested", saved)
        self.assertTrue((self.state / "jobs" / (job_id + ".cancel")).exists())

    def test_dead_owner_is_persistently_marked_interrupted(self):
        job_id = "d" * 32
        runtime._save_job({"job_id": job_id, "status": "running", "owner_pid": 2222})
        with patch.object(runtime, "_owner_alive", return_value=False):
            self.assertEqual(runtime._load_job(job_id)["status"], "interrupted")
        saved = json.loads((self.state / "jobs" / (job_id + ".json")).read_text(encoding="utf8"))
        self.assertEqual(saved["status"], "interrupted")

    def test_owner_process_detection_is_non_destructive(self):
        self.assertTrue(runtime._owner_alive(os.getpid()))
        self.assertFalse(runtime._owner_alive(-1))
        self.assertFalse(runtime._owner_alive(None))

    def test_batch_cancel_after_final_step_still_rolls_back(self):
        cancelled = [False]
        def invocation(name, values):
            self.model.append((name, values))
            cancelled[0] = True
            return {"ok": True, "data": {"tag": 7}}
        with patch.object(runtime, "control", self.control):
            response = runtime.batch({"steps": [{"tool": "nx_block"}]}, invocation,
                {"nx_block": {}}, cancel=lambda: cancelled[0])
        self.assertEqual(response["error"]["code"], "CANCELLED")
        self.assertTrue(response["data"]["rolled_back"])
        self.assertEqual(self.model, [])

    def test_control_timeout_keeps_payload_until_nx_consumes_it(self):
        with patch.object(runtime.bridge, "send", return_value={"ok": False, "error": {"code": "NX_TIMEOUT", "message": "pending"}}):
            with self.assertRaises(RuntimeError):
                runtime.control("begin", name="pending")
        self.assertEqual(len(list((self.state / "requests").glob("*.txt"))), 1)

    def test_concurrent_job_saves_leave_one_complete_json_record(self):
        job_id = "f" * 32
        values = [{"job_id": job_id, "status": "interrupted", "writer": number} for number in range(20)]
        with ThreadPoolExecutor(max_workers=4) as pool:
            list(pool.map(runtime._save_job, values))
        saved = json.loads((self.state / "jobs" / (job_id + ".json")).read_text(encoding="utf8"))
        self.assertIn(saved["writer"], range(20))
        self.assertEqual(list((self.state / "jobs").glob("*.tmp")), [])

    def test_shutdown_cancels_queued_job_without_running_it(self):
        release = threading.Event()
        self.addCleanup(release.set)
        self.pool.submit(release.wait)
        calls = []
        response = runtime.job({"action": "submit", "tool": "nx_block"},
            lambda *a, **kw: calls.append(a), {"nx_block": {}})
        result = runtime.shutdown_jobs(wait=False)
        release.set()
        self.assertEqual(result["queued_cancelled"], 1)
        record = runtime._load_job(response["data"]["job_id"])
        self.assertEqual(record["status"], "cancelled")
        self.assertEqual(calls, [])


class ExtensionTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name) / "extensions"
        self.root.mkdir()
        for replacement in (patch.object(extension, "ROOT", self.root), patch.object(extension, "DEFINITIONS", {}),
                            patch.object(extension, "ERRORS", []), patch.object(extension, "SIGNATURE", "")):
            replacement.start()
            self.addCleanup(replacement.stop)

    def manifest(self, name="nx_user_test", **values):
        script = self.root / (name + ".py")
        script.write_text("def main(args):\n    return args\n", encoding="utf8")
        record = {"name": name, "file": script.name, "permission": "readonly",
                  "inputSchema": {"type": "object", "properties": {}, "additionalProperties": True}, **values}
        path = self.root / (name + ".json")
        path.write_text(json.dumps(record), encoding="utf8")
        return path, script

    def test_more_than_ten_extensions_and_script_hot_reload(self):
        for number in range(15):
            self.manifest("nx_user_test%d" % number)
        self.assertTrue(extension.reload_tools())
        self.assertEqual(len(extension.public_tools()), 15)
        self.assertFalse(extension.reload_tools())
        (self.root / "nx_user_test0.py").write_text("def main(args):\n    return 2\n", encoding="utf8")
        self.assertTrue(extension.reload_tools())
        self.assertEqual(extension.ERRORS, [])

    def test_duplicate_names_and_path_escape_are_reported(self):
        path, script = self.manifest()
        (self.root / "duplicate.json").write_bytes(path.read_bytes())
        extension.reload_tools()
        self.assertEqual(len(extension.DEFINITIONS), 1)
        self.assertTrue(any("冲突" in row["message"] for row in extension.ERRORS))
        outside = self.root.parent / "outside.py"
        outside.write_text("pass", encoding="utf8")
        (self.root / "escape.json").write_text(json.dumps({"name": "nx_user_escape", "file": "../outside.py"}), encoding="utf8")
        extension.reload_tools()
        self.assertNotIn("nx_user_escape", extension.DEFINITIONS)
        self.assertTrue(any("目录内" in row["message"] for row in extension.ERRORS))

    def test_free_json_arguments_reach_controlled_prepare(self):
        self.manifest()
        extension.reload_tools()
        with patch.object(extension, "call_execution_tool", return_value={"ok": True}) as execute:
            response = extension.call_extension("nx_user_test", {"中文": {"values": [1, 2]}}, {})
        self.assertTrue(response["ok"])
        self.assertEqual(execute.call_args.args[0]["args"], {"中文": {"values": [1, 2]}})
        self.assertNotIn("confirmation", execute.call_args.args[0])

    def test_extension_schema_pattern_is_enforced_before_preparing(self):
        self.manifest(inputSchema={"type": "object", "properties": {"choice": {"type": "string", "pattern": "^ok$"}}, "additionalProperties": False})
        extension.reload_tools()
        with patch.object(extension, "call_execution_tool") as execute:
            with self.assertRaises(ValueError):
                extension.call_extension("nx_user_test", {"choice": "invalid"}, {})
            execute.assert_not_called()


if __name__ == "__main__":
    unittest.main()

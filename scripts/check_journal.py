"""Offline regressions for multiline payloads, Unicode paths and run records."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "02_MCP_Server"))
import nx_journal_tools as journal


class JournalTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.folder = Path(self.temporary.name)
        replacement = patch.object(journal, "RUNS", self.folder / "journals")
        replacement.start()
        self.addCleanup(replacement.stop)
        history = patch("nx_execution_tools.execution_history", return_value=[])
        history.start()
        self.addCleanup(history.stop)

    def dispatch_success(self, arguments, wait=180):
        folder = Path(arguments["wrapper"]).parent
        self.request = json.loads((folder / "request.json").read_text(encoding="utf-8"))
        self.source = (folder / "source.py").read_text(encoding="utf-8")
        (folder / "result.json").write_text(json.dumps({"ok": True, "status": "succeeded"}), encoding="utf-8")
        (folder / "stdout.txt").write_text("第一行\nsecond\n", encoding="utf-8")
        return {"ok": True, "result": {}}

    def test_multiline_code_parameters_and_arguments(self):
        arguments = {"code": 'print("中文")\nprint(2)', "parameters": {"中文": "值\n第二行"},
                     "args": ["a b", "中文\n参数"]}
        with patch.object(journal, "_dispatch", self.dispatch_success):
            response = journal.call_journal_tool("nx_journal_execute", arguments)
        self.assertTrue(response["ok"])
        self.assertEqual(self.source, arguments["code"])
        self.assertEqual(self.request["parameters"], arguments["parameters"])
        self.assertEqual(self.request["args"], arguments["args"])
        self.assertEqual(response["result"]["stdout"], "第一行\nsecond\n")

    def test_unicode_file_and_history_pagination(self):
        source = self.folder / "中文脚本.py"
        source.write_text("print(123)", encoding="utf-8")
        with patch.object(journal, "_dispatch", self.dispatch_success):
            response = journal.call_journal_tool("nx_journal_execute", {"file": str(source)})
        self.assertTrue(response["ok"])
        run_id = response["result"]["run_id"]
        response = journal.call_journal_tool("nx_journal_result", {"run_id": run_id, "offset": 1, "output_limit": 3})
        self.assertEqual(response["result"]["stdout"], "一行\n")
        self.assertTrue(response["result"]["stdout_truncated"])
        response = journal.call_journal_tool("nx_journal_history", {})
        self.assertEqual(response["result"]["total"], 1)

    def test_recording_extension_is_added_once(self):
        source = self.folder / "中文录制.py"
        with patch.object(journal, "_dispatch", return_value={"ok": True, "result": {}}) as dispatch:
            response = journal.call_journal_tool("nx_journal_record", {"file": str(source)})
        self.assertEqual(dispatch.call_args.args[0]["file"], str(source.with_suffix("")))
        self.assertEqual(response["result"]["file"], str(source))

    def test_recording_overwrite_is_rejected(self):
        source = self.folder / "existing.py"
        source.write_text("pass", encoding="utf-8")
        with patch.object(journal, "_dispatch") as dispatch:
            response = journal.call_journal_tool("nx_journal_record", {"file": str(source)})
        self.assertFalse(response["ok"])
        dispatch.assert_not_called()

    def test_invalid_arguments_are_rejected(self):
        invalid = [{}, {"code": "pass", "file": "x.py"}, {"code": "if :"},
                   {"code": "pass", "unknown": 1}, {"code": "pass", "wait": True},
                   {"code": "pass", "parameters": []}, {"code": "pass", "undo_mark": False},
                   {"code": "pass", "entry_point": "a.b"}]
        with patch.object(journal, "_dispatch") as dispatch:
            for arguments in invalid:
                with self.subTest(arguments=arguments):
                    self.assertFalse(journal.call_journal_tool("nx_journal_execute", arguments)["ok"])
        dispatch.assert_not_called()

    def test_result_path_traversal_is_rejected(self):
        self.assertFalse(journal.call_journal_tool("nx_journal_result", {"run_id": "../escape"})["ok"])

    def test_missing_insert_text_is_rejected(self):
        self.assertFalse(journal.call_journal_tool("nx_journal_insert", {})["ok"])

    def test_timeout_preserves_request_and_prevents_automatic_retry(self):
        with patch.object(journal.bridge, "send", return_value={
                "ok": False, "error": {"code": "NX_TIMEOUT", "message": "timeout", "retryable": True}}):
            response = journal._dispatch({"action": "status"}, wait=1)
        self.assertFalse(response["error"]["retryable"])
        self.assertEqual(len(list(journal.RUNS.glob("command-*.txt"))), 1)


if __name__ == "__main__":
    unittest.main()

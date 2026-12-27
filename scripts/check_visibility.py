"""Offline checks for foreground NX gating and prohibited write channels."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "02_MCP_Server"))

import nx_mcp_server as server
import nx_visibility as visibility


def snapshot(**overrides):
    state = {
        "pid": 4242,
        "image_path": r"C:\Program Files\Siemens\NX\NXBIN\ugraf.exe",
        "foreground_pid": 4242,
        "main_window": {"hwnd": 100, "visible": True, "minimized": False,
                        "hung": False, "enabled": True},
        "last_active_popup": {"hwnd": 100, "visible": True},
        "windows": [],
    }
    state.update(overrides)
    return state


class ForegroundChecks(unittest.TestCase):
    def test_accepts_bound_foreground_nx(self):
        result = visibility.require_foreground(4242, r"C:\Program Files\Siemens\NX\NXBIN\ugraf.exe", snapshot=snapshot())
        self.assertTrue(result["foreground"])

    def test_allows_other_foreground_process_without_activating_nx(self):
        result = visibility.require_interactive(4242, snapshot=snapshot(foreground_pid=7))
        self.assertFalse(result["foreground"])

    def test_explicit_focus_is_requested_once_and_uses_notopmost(self):
        state = {"pid": 4242, "main_hwnd": 100, "foreground": False}
        visibility._FOCUSED_WINDOWS.clear()
        self.addCleanup(visibility._FOCUSED_WINDOWS.clear)
        with patch.object(visibility, "require_interactive", return_value=state), \
             patch.object(visibility.ctypes, "WinDLL") as dll:
            dll.return_value.SetWindowPos.return_value = True
            dll.return_value.SetForegroundWindow.return_value = True
            first = visibility.focus_once(4242)
            second = visibility.focus_once(4242)
            self.assertTrue(first["focus_requested"])
            self.assertFalse(second["focus_requested"])
            dll.return_value.SetForegroundWindow.assert_called_once_with(100)
            self.assertEqual(dll.return_value.SetWindowPos.call_args.args[1].value, visibility.wintypes.HWND(-2).value)

    def test_rejects_minimized_or_hung_nx(self):
        for main in ({"hwnd": 100, "minimized": True, "hung": False, "enabled": True},
                     {"hwnd": 100, "minimized": False, "hung": True, "enabled": True}):
            with self.subTest(main=main), self.assertRaises(visibility.VisibilityError):
                visibility.require_foreground(4242, snapshot=snapshot(main_window=main))

    def test_rejects_modal_popup_and_wrong_executable(self):
        cases = (
            snapshot(last_active_popup={"hwnd": 101, "visible": True}),
            snapshot(windows=[{"hwnd": 101, "owner": 100, "visible": True}]),
        )
        for state in cases:
            with self.assertRaises(visibility.VisibilityError):
                visibility.require_foreground(4242, snapshot=state)
        with self.assertRaises(visibility.VisibilityError):
            visibility.require_foreground(4242, expected_path=r"C:\Other\ugraf.exe", snapshot=snapshot())

    def test_server_uses_bridge_bound_pid_and_configured_nx_path(self):
        with tempfile.TemporaryDirectory() as directory:
            descriptor = Path(directory) / "bridge-v2.json"
            descriptor.write_text(json.dumps({"impl": "cpp_native", "pid": 4242}), encoding="utf-8")
            target = r"C:\Program Files\Siemens\NX\NXBIN\ugraf.exe"
            with patch.object(server.bridge, "DESC_TCP", str(descriptor)), \
                 patch.object(server, "LOCATIONS", {"nx_exe": target}), \
                 patch.object(server.visibility, "require_interactive", return_value={"foreground": True}) as gate:
                server._require_visible_nx()
            gate.assert_called_once_with(4242, expected_path=target)

    def test_server_rejects_missing_pid(self):
        with tempfile.TemporaryDirectory() as directory:
            descriptor = Path(directory) / "bridge-v2.json"
            descriptor.write_text(json.dumps({"impl": "cpp_native"}), encoding="utf-8")
            with patch.object(server.bridge, "DESC_TCP", str(descriptor)), \
                 patch.object(server, "LOCATIONS", {"nx_exe": r"C:\NX\NXBIN\ugraf.exe"}):
                with self.assertRaises(visibility.VisibilityError):
                    server._require_visible_nx()

    def test_batch_write_and_async_write_are_rejected_before_runtime(self):
        with patch.object(server.runtime, "batch") as batch:
            with self.assertRaises(visibility.VisibilityError):
                server.dispatch("nx_batch", {"steps": []})
            batch.assert_not_called()
        with patch.object(server.runtime, "job") as job:
            with self.assertRaises(visibility.VisibilityError):
                server.dispatch("nx_job", {"action": "submit", "tool": "nx_block", "arguments": {}})
            job.assert_not_called()
        with patch.object(server, "call_execution_tool") as execute:
            with self.assertRaises(visibility.VisibilityError):
                server.dispatch("nx_run_journal", {"action": "prepare", "code": "return 1", "dry_run": True})
            execute.assert_not_called()

    def test_async_read_only_tools_remain_available_and_writes_need_guard(self):
        server._check_job_submission({"action": "submit", "tool": "nx_query", "arguments": {}})
        with self.assertRaises(visibility.VisibilityError):
            server._check_job_submission({"action": "submit", "tool": "nx_run_journal", "arguments": {"action": "prepare"}})
        self.assertTrue(server._requires_visible_nx("nx_block", {}))
        self.assertTrue(server._requires_visible_nx("nx_undo", {}))
        for name in ("nx_save", "nx_delbody", "nx_user_custom", "nx_journal_record"):
            with self.subTest(name=name):
                self.assertTrue(server._requires_visible_nx(name, {}))
        self.assertFalse(server._requires_visible_nx("nx_query", {}))
        self.assertFalse(server._requires_visible_nx("nx_run_journal", {"action": "prepare"}))
        self.assertTrue(server._requires_visible_nx("nx_run_journal", {"action": "execute"}))


if __name__ == "__main__":
    unittest.main()

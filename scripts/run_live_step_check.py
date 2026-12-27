"""Exercise desktop focus and step boundaries in an already running NX UI session."""
import argparse
import ctypes
import datetime
import json
from pathlib import Path
import queue
import sys
import threading
import time
import tkinter as tk

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "02_MCP_Server"))
import nx_mcp_server as server
import nx_step_tools as steps


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--run", action="store_true", help="Run the disposable-part write test")
    options = parser.parse_args()
    if not options.run:
        parser.print_help()
        return 0
    binding = server._require_visible_nx()
    original = steps.observe(binding)
    focused = server.invoke("nx_status", {"focus_once": True})
    if not focused["ok"]:
        raise RuntimeError(focused["error"])
    stamp = datetime.datetime.now().strftime("%Y%m%d_%H%M%S")
    report = {"version": server.VERSION, "pid": binding["pid"], "nx_base": server.LOCATIONS["nx_base"],
              "window_thread_id": binding["ui_thread_id"], "started_at": stamp,
              "focus_once": focused["meta"].get("window"), "events": [], "checks": {}}
    test_part = str(Path(server.LOCATIONS["workspace"]) / ("step_focus_" + stamp + ".prt"))
    user32 = ctypes.WinDLL("user32")
    user32.GetForegroundWindow.restype = ctypes.c_void_p
    user32.GetWindowLongPtrW.argtypes = [ctypes.c_void_p, ctypes.c_int]
    user32.GetWindowLongPtrW.restype = ctypes.c_ssize_t
    user32.GetAncestor.argtypes = [ctypes.c_void_p, ctypes.c_uint]
    user32.GetAncestor.restype = ctypes.c_void_p
    user32.GetWindowThreadProcessId.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
    user32.GetWindowThreadProcessId.restype = ctypes.c_ulong
    user32.SetForegroundWindow.argtypes = [ctypes.c_void_p]
    user32.SetForegroundWindow.restype = ctypes.c_bool
    user32.AttachThreadInput.argtypes = [ctypes.c_ulong, ctypes.c_ulong, ctypes.c_bool]
    user32.AttachThreadInput.restype = ctypes.c_bool

    def foreground():
        return int(user32.GetForegroundWindow() or 0)

    window = tk.Tk()
    window.title("NX step and desktop focus test")
    window.geometry("520x150")
    label = tk.Label(window, text="Testing NX in its existing UI session.\nThis window represents another foreground app.", padx=12, pady=16)
    label.pack()
    messages = queue.Queue()
    switched = threading.Event()
    window.update()
    window.focus_force()
    window.update()

    def record(tool, arguments):
        before_hwnd = foreground()
        result = server.invoke(tool, arguments)
        entry = {"tool": tool, "foreground_before": before_hwnd, "foreground_after": foreground(), "result": result}
        report["events"].append(entry)
        print(json.dumps(entry, ensure_ascii=False), flush=True)
        return result

    def acknowledge(result):
        card = result["meta"]["step"]
        assert card["status"] == "awaiting_ack", card
        assert card["native_thread_id"] == binding["ui_thread_id"], card
        assert card["part_tag"] == card["display_part_tag"], card
        assert card["view_refreshed"], card
        # Leave a distinct UI/message-loop boundary for every feature.
        messages.put("Step %s\n%s\nRead-back complete" % (card["step_id"][:8], card["tool"]))
        time.sleep(1)
        acknowledgement = record("nx_step", {"action": "ack", "step_id": card["step_id"]})
        assert acknowledgement["ok"], acknowledgement

    def run():
        try:
            result = record("nx_new_part", {"path": test_part})
            assert result["ok"], result
            acknowledge(result)
            # Explicitly simulate switching to a second app once after NX opens the part.
            messages.put("activate_test_window")
            assert switched.wait(10), "Test window activation did not complete"
            operations = [
                ("nx_block", {"x": 0, "y": 0, "z": 0, "l": 40, "w": 30, "h": 10, "name": "STEP_BLOCK"}),
                ("nx_cyl", {"x": 60, "y": 0, "z": 0, "dia": 20, "len": 15, "name": "STEP_CYLINDER"}),
                ("nx_ring", {"x": 100, "y": 0, "z": 0, "dia": 30, "inner": 20, "w": 10, "name": "STEP_RING"}),
            ]
            for number, (tool, arguments) in enumerate(operations, 1):
                result = record(tool, arguments)
                assert result["ok"], result
                card = result["meta"]["step"]
                assert card["counts_after"]["bodies"] == number, card
                blocked = record("nx_cyl", {"x": 0, "y": 0, "z": 0, "dia": 5, "len": 5})
                assert not blocked["ok"] and blocked["error"]["code"] == "STEP_ACK_REQUIRED", blocked
                current = record("nx_bodies", {})
                assert current["ok"] and current["data"]["count"] == number, current
                acknowledge(result)
            bad = record("nx_cyl", {"x": 0, "y": 0, "z": 0, "dia": -5, "len": 10})
            assert not bad["ok"] and bad["error"].get("rolled_back"), bad
            assert bad["meta"]["step"]["delta"]["bodies"] == 0, bad
            acknowledge(bad)
            write_events = [e for e in report["events"] if e["tool"] in {"nx_block", "nx_ring", "nx_cyl"}
                            and e["result"].get("meta", {}).get("step")]
            report["checks"] = {
                "three_features_created_separately": True,
                "unacknowledged_writes_rejected": True,
                "negative_native_call_rolled_back": True,
                "nx_ui_thread_and_display_part_verified": True,
                "desktop_focus_unchanged_on_model_writes": all(e["foreground_before"] == e["foreground_after"] for e in write_events),
                "nx_was_covered_during_model_writes": all(e["foreground_before"] != binding["main_hwnd"] for e in write_events),
                "nx_always_on_top_flag_clear": not bool(user32.GetWindowLongPtrW(binding["main_hwnd"], -20) & 0x8),
            }
            assert all(report["checks"].values()), report["checks"]
            report["passed"] = True
        except Exception as error:
            report.update(passed=False, failure=str(error))
        finally:
            if original["path"]:
                restored = record("nx_open", {"path": original["path"]})
                report["original_part_restored"] = bool(restored["ok"])
                if restored["ok"]:
                    acknowledge(restored)
            report["finished_at"] = datetime.datetime.now(datetime.timezone.utc).isoformat()
            folder = ROOT / "docs" / "evidence"
            folder.mkdir(parents=True, exist_ok=True)
            path = folder / ("step_focus_" + stamp + ".json")
            path.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
            print(str(path), flush=True)
            messages.put(None)

    worker = threading.Thread(target=run, name="nx-step-test")
    worker.start()

    def update():
        while not messages.empty():
            message = messages.get_nowait()
            if message is None:
                window.destroy()
                return
            if message == "activate_test_window":
                target = user32.GetAncestor(window.winfo_id(), 2)
                caller = ctypes.windll.kernel32.GetCurrentThreadId()
                owner = user32.GetWindowThreadProcessId(foreground(), None)
                attached = bool(owner != caller and user32.AttachThreadInput(caller, owner, True))
                try:
                    user32.SetForegroundWindow(target)
                    window.focus_force()
                finally:
                    if attached:
                        user32.AttachThreadInput(caller, owner, False)
                report["test_window"] = {"hwnd": int(target), "foreground": foreground()}
                switched.set()
                continue
            label.configure(text=message)
        window.after(100, update)

    window.after(100, update)
    window.mainloop()
    worker.join()
    return 0 if report.get("passed") else 1


if __name__ == "__main__":
    raise SystemExit(main())

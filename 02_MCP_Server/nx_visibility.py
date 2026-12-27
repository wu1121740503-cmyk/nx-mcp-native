"""Check an interactive NX instance without changing desktop focus on writes."""
import ctypes
import os
from ctypes import wintypes
import threading

_FOCUS_LOCK = threading.Lock()
_FOCUSED_WINDOWS = set()


class VisibilityError(RuntimeError):
    """A write was rejected because the bound NX window cannot be verified."""


def _windows_snapshot(pid):
    if os.name != "nt":
        raise VisibilityError("前台 NX 检查仅支持 Windows；已拒绝模型写入")
    user32 = ctypes.WinDLL("user32", use_last_error=True)
    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    EnumWindowsProc = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    windows = []

    user32.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
    user32.GetWindowThreadProcessId.restype = wintypes.DWORD
    user32.IsWindowVisible.argtypes = [wintypes.HWND]
    user32.IsWindowVisible.restype = wintypes.BOOL
    user32.IsIconic.argtypes = [wintypes.HWND]
    user32.IsIconic.restype = wintypes.BOOL
    user32.IsWindowEnabled.argtypes = [wintypes.HWND]
    user32.IsWindowEnabled.restype = wintypes.BOOL
    user32.IsHungAppWindow.argtypes = [wintypes.HWND]
    user32.IsHungAppWindow.restype = wintypes.BOOL
    user32.GetWindow.argtypes = [wintypes.HWND, wintypes.UINT]
    user32.GetWindow.restype = wintypes.HWND
    user32.GetWindowRect.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.RECT)]
    user32.GetWindowRect.restype = wintypes.BOOL
    user32.GetForegroundWindow.restype = wintypes.HWND
    user32.GetLastActivePopup.argtypes = [wintypes.HWND]
    user32.GetLastActivePopup.restype = wintypes.HWND
    user32.GetClassNameW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
    user32.GetClassNameW.restype = ctypes.c_int
    kernel32.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    kernel32.OpenProcess.restype = wintypes.HANDLE
    kernel32.QueryFullProcessImageNameW.argtypes = [wintypes.HANDLE, wintypes.DWORD, wintypes.LPWSTR, ctypes.POINTER(wintypes.DWORD)]
    kernel32.QueryFullProcessImageNameW.restype = wintypes.BOOL
    kernel32.CloseHandle.argtypes = [wintypes.HANDLE]
    kernel32.CloseHandle.restype = wintypes.BOOL

    def visit(hwnd, unused):
        owner_pid = wintypes.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner_pid))
        if owner_pid.value != pid:
            return True
        rectangle = wintypes.RECT()
        if not user32.GetWindowRect(hwnd, ctypes.byref(rectangle)):
            width = height = 0
        else:
            width = max(0, rectangle.right - rectangle.left)
            height = max(0, rectangle.bottom - rectangle.top)
        title = ctypes.create_unicode_buffer(512)
        class_name = ctypes.create_unicode_buffer(128)
        user32.GetWindowTextW(hwnd, title, len(title))
        user32.GetClassNameW(hwnd, class_name, len(class_name))
        windows.append({
            "hwnd": int(hwnd),
            "owner": int(user32.GetWindow(hwnd, 4) or 0),  # GW_OWNER
            "visible": bool(user32.IsWindowVisible(hwnd)),
            "minimized": bool(user32.IsIconic(hwnd)),
            "hung": bool(user32.IsHungAppWindow(hwnd)),
            "enabled": bool(user32.IsWindowEnabled(hwnd)),
            "area": width * height,
            "title": title.value,
            "class": class_name.value,
            "thread_id": int(user32.GetWindowThreadProcessId(hwnd, None)),
        })
        return True

    user32.EnumWindows.argtypes = [EnumWindowsProc, wintypes.LPARAM]
    user32.EnumWindows.restype = wintypes.BOOL
    if not user32.EnumWindows(EnumWindowsProc(visit), 0):
        raise VisibilityError("无法枚举 NX 顶层窗口；已拒绝模型写入")

    foreground = int(user32.GetForegroundWindow() or 0)
    foreground_pid = wintypes.DWORD()
    if foreground:
        user32.GetWindowThreadProcessId(wintypes.HWND(foreground), ctypes.byref(foreground_pid))
    roots = [w for w in windows if w["visible"] and not w["owner"]]
    main = max(roots, key=lambda w: w["area"], default=None)
    popup = int(user32.GetLastActivePopup(wintypes.HWND(main["hwnd"])) or 0) if main else 0
    popup_info = next((w for w in windows if w["hwnd"] == popup), None)

    access = 0x1000  # PROCESS_QUERY_LIMITED_INFORMATION
    process = kernel32.OpenProcess(access, False, pid)
    if not process:
        raise VisibilityError("无法核验桥所属 NX 进程；已拒绝模型写入")
    try:
        path_buffer = ctypes.create_unicode_buffer(32768)
        path_length = wintypes.DWORD(len(path_buffer))
        if not kernel32.QueryFullProcessImageNameW(process, 0, path_buffer, ctypes.byref(path_length)):
            raise VisibilityError("无法核验 NX 实例可执行文件路径；已拒绝模型写入")
        image_path = path_buffer.value
    finally:
        kernel32.CloseHandle(process)
    return {
        "pid": pid,
        "image_path": image_path,
        "foreground_pid": int(foreground_pid.value),
        "foreground_hwnd": foreground,
        "main_window": main,
        "last_active_popup": popup_info,
        "window_count": len(windows),
        "windows": windows,
    }


def require_interactive(pid, expected_path=None, snapshot=None):
    """Allow another app in front while requiring a usable bound NX window."""
    state = snapshot if snapshot is not None else _windows_snapshot(int(pid))
    main = state.get("main_window")
    if expected_path and os.path.normcase(os.path.abspath(state.get("image_path", ""))) != os.path.normcase(os.path.abspath(expected_path)):
        raise VisibilityError("NX 桥 PID 与配置目标版本的 ugraf.exe 路径不一致；已拒绝模型写入")
    if not main:
        raise VisibilityError("桥所属 NX 没有可见主窗口；请打开 NX 主界面后重试")
    if main.get("minimized"):
        raise VisibilityError("NX 窗口已最小化；请恢复并置于前台后重试")
    if main.get("hung"):
        raise VisibilityError("NX 主窗口无响应；已拒绝模型写入")
    popup = state.get("last_active_popup")
    if popup and popup.get("hwnd") != main.get("hwnd") and popup.get("visible"):
        raise VisibilityError("NX 存在可见对话框/弹窗；请先处理并关闭后重试")
    owned = [w for w in state.get("windows", []) if w.get("visible") and w.get("owner") == main.get("hwnd")]
    if not main.get("enabled") or owned:
        raise VisibilityError("NX 主窗口被对话框阻挡；请先处理模态窗口后重试")
    return {"pid": int(pid), "foreground": state.get("foreground_pid") == int(pid),
            "main_hwnd": main["hwnd"], "ui_thread_id": main.get("thread_id"), "modal": False}


def require_foreground(pid, expected_path=None, snapshot=None):
    """Compatibility entry point for older callers using the interactive check."""
    return require_interactive(pid, expected_path, snapshot)


def focus_once(pid, expected_path=None):
    """Explicit test aid. Activate a window at most once per server/window pair."""
    state = require_interactive(pid, expected_path)
    key = (int(pid), state["main_hwnd"])
    with _FOCUS_LOCK:
        if key in _FOCUSED_WINDOWS:
            return dict(state, focus_requested=False, already_requested=True)
        user32 = ctypes.WinDLL("user32", use_last_error=True)
        user32.SetWindowPos.argtypes = [wintypes.HWND, wintypes.HWND, ctypes.c_int,
                                       ctypes.c_int, ctypes.c_int, ctypes.c_int, wintypes.UINT]
        user32.SetWindowPos.restype = wintypes.BOOL
        user32.SetForegroundWindow.argtypes = [wintypes.HWND]
        user32.SetForegroundWindow.restype = wintypes.BOOL
        # Clear a leftover always-on-top flag without moving or activating NX.
        if not user32.SetWindowPos(state["main_hwnd"], wintypes.HWND(-2), 0, 0, 0, 0, 0x0013):
            raise VisibilityError("无法解除 NX 窗口置顶状态；请检查窗口权限")
        activated = bool(user32.SetForegroundWindow(state["main_hwnd"]))
        _FOCUSED_WINDOWS.add(key)
    return dict(state, focus_requested=True, activated=activated, always_on_top=False)

"""Transactions, asynchronous jobs, diagnostics and bounded JSONL telemetry."""
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
import datetime
import json
import os
from pathlib import Path
import sqlite3
import threading
import time
import uuid

import nx_bridge_client as bridge
from nx_protocol import VERSION, envelope, readonly

ROOT = Path(bridge.BASE)
STATE = Path(os.environ.get("NX_MCP_STATE_DIR", str(ROOT / "state")))
MODEL_LOCK = threading.RLock()
JOBS_LOCK = threading.RLock()
LOG_LOCK = threading.Lock()
POOL = ThreadPoolExecutor(max_workers=1, thread_name_prefix="nx-job")
JOBS = {}
TOOLS = [
 {"name": "nx_batch", "description": "同一工作部件上的批量事务，执行前建立 UndoMark，任一步失败则整体回滚。steps 按顺序执行，支持 {$ref:'0.data.tag',as:'string'} 引用前序结果。拒绝开关件、保存、导出、外部脚本、递归批处理。只回滚 NX 模型；不是磁盘文件事务。长批次用 nx_job 提交。", "inputSchema": {"type": "object", "required": ["steps"], "properties": {
     "steps": {"type": "array", "minItems": 1, "maxItems": 500, "items": {"type": "object", "required": ["tool"], "properties": {"tool": {"type": "string"}, "arguments": {"type": "object", "additionalProperties": True}}}},
     "name": {"type": "string", "default": "NX MCP batch"}}}},
 {"name": "nx_undo", "description": "撤销当前 NX 会话的可见操作；默认撤销最近 1 个 UndoMark。mark_id 可精确撤销 nx_batch 返回的事务。该动作修改模型，先确认撤销范围；无法撤销磁盘保存或导出。", "inputSchema": {"type": "object", "properties": {
     "steps": {"type": "integer", "minimum": 1, "maximum": 100, "default": 1}, "mark_id": {"type": "integer"}}}},
 {"name": "nx_job", "description": "长任务异步执行。submit 提交一个工具调用并立即返回 job_id；status/result/list 查询持久化状态与进度；cancel 取消排队任务或在下一个工步停止。NX 原生调用期间不可强制终止。所有 NX 写操作串行化。支持 MCP notifications/progress，客户端提交 _meta.progressToken。", "inputSchema": {"type": "object", "properties": {
     "action": {"type": "string", "enum": ["submit", "status", "result", "list", "cancel"], "default": "status"},
     "tool": {"type": "string"}, "arguments": {"type": "object", "additionalProperties": True}, "job_id": {"type": "string"},
     "limit": {"type": "integer", "minimum": 1, "maximum": 100, "default": 20}}}},
 {"name": "nx_doctor", "description": "只读自检：NX 桥响应、安装路径、DLL/查询索引/用户扩展、工具注解与参数说明覆盖率，以及 JSONL 日志目录。返回分项状态和修复提示；不修改模型。deep=true 运行 SQLite quick_check。", "inputSchema": {"type": "object", "properties": {
     "deep": {"type": "boolean", "default": False}}}},
]
DEFINITIONS = {t["name"]: t for t in TOOLS}
FORBIDDEN = {"nx_batch", "nx_job", "nx_undo", "nx_open", "nx_new_part", "nx_close_part", "nx_save", "nx_export_dwg", "nx_import_step", "nx_run_journal", "nx_journal_execute", "nx_extension", "nx_rediscover", "nx_journal_record", "nx_journal_stop", "nx_journal_pause", "nx_journal_insert"}

def now(): return datetime.datetime.now(datetime.timezone.utc).isoformat()

def log_event(event, **values):
    """Never record code or arbitrary arguments (may contain proprietary designs)."""
    try:
        folder = STATE / "logs"
        folder.mkdir(parents=True, exist_ok=True)
        path = folder / (datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%d") + ".jsonl")
        record = json.dumps(dict(time=now(), event=event, **values), ensure_ascii=False, allow_nan=False)
        with LOG_LOCK, path.open("a", encoding="utf8") as stream: stream.write(record + "\n")
    except OSError: pass

@contextmanager
def model_lock():
    # RLock handles nested calls in a transaction; file lock also protects other MCP clients.
    with MODEL_LOCK:
        depth = getattr(model_lock.local, "depth", 0)
        model_lock.local.depth = depth + 1
        stream = None
        try:
            if depth == 0:
                STATE.mkdir(parents=True, exist_ok=True)
                stream = (STATE / "model.lock").open("a+b")
                stream.seek(0, 2)
                if not stream.tell(): stream.write(b"0"); stream.flush()
                if os.name == "nt":
                    import msvcrt
                    while True:
                        try:
                            stream.seek(0); msvcrt.locking(stream.fileno(), msvcrt.LK_NBLCK, 1); break
                        except OSError: time.sleep(0.05)
            yield
        finally:
            model_lock.local.depth = depth
            if stream:
                if os.name == "nt":
                    import msvcrt
                    stream.seek(0); msvcrt.locking(stream.fileno(), msvcrt.LK_UNLCK, 1)
                stream.close()
model_lock.local = threading.local()

def control(action, **args):
    folder = STATE / "requests"
    folder.mkdir(parents=True, exist_ok=True)
    path = folder / (uuid.uuid4().hex + ".txt")
    result = None
    try:
        path.write_text("\n".join("%s=%s" % (k, v) for k, v in dict(action=action, **args).items()) + "\n", encoding="utf8")
        result = bridge.send("analyze", {"fn": "ProcessTools", "handler": "ProcessControl", "payload": str(path)})
        if not result.get("ok"):
            log_event("control_failed", action=action, error_code=(result.get("error") or {}).get("code"), request=str(path))
            if (result.get("error") or {}).get("code") == "NX_TIMEOUT":
                raise RuntimeError("NX_TIMEOUT: 事务控制仍可能在 NX 中执行，已保留请求 " + str(path) + "；先检查 NX 状态与撤销标记，禁止立即重试。")
            raise RuntimeError(str(result.get("error")))
        return json.loads(result["result"]["info"])
    finally:
        if result is not None and (result.get("error") or {}).get("code") != "NX_TIMEOUT":
            path.unlink(missing_ok=True)

def _refs(value, results):
    if isinstance(value, dict):
        if "$ref" in value:
            parts = value["$ref"].split(".")
            current = results[int(parts.pop(0))]
            for key in parts: current = current[int(key)] if isinstance(current, list) else current[key]
            cast = value.get("as")
            if cast == "string": current = str(current)
            elif cast == "number": current = float(current)
            elif cast == "integer": current = int(current)
            return current
        return {k: _refs(v, results) for k,v in value.items()}
    if isinstance(value, list): return [_refs(v, results) for v in value]
    return value

def batch(args, invoke, registry, progress=None, cancel=None):
    steps = args.get("steps", [])
    if not isinstance(steps, list) or not 1 <= len(steps) <= 500: raise ValueError("steps 必须为 1..500 项数组")
    for step in steps:
        name = step["tool"]
        if name not in registry: raise ValueError("未知工具 " + str(name))
        if name in FORBIDDEN or name.startswith("nx_user_"): raise ValueError("该工具不能纳入可回滚事务: " + name)
    results, mark, committed, cancelled = [], None, False, False
    with model_lock():
        try:
            mark = control("begin", name=args.get("name", "NX MCP batch"))
            for index, step in enumerate(steps):
                if cancel and cancel():
                    cancelled = True
                    raise RuntimeError("任务已取消，回滚整个事务")
                if progress: progress(index, len(steps), "执行 " + step["tool"])
                values = _refs(step.get("arguments", {}), results)
                response = invoke(step["tool"], values)
                results.append(response)
                if not response["ok"]:
                    cancelled = response.get("error", {}).get("code") == "CANCELLED"
                    raise RuntimeError(response["error"]["message"])
            if cancel and cancel():
                cancelled = True
                raise RuntimeError("任务已取消，回滚整个事务")
            end = control("commit", mark_id=mark["mark_id"], part_tag=mark["part_tag"], since_timestamp=mark.get("last_feature_timestamp", 2147483647),
                          consolidate="true", visible_marks_before=",".join(map(str, mark.get("visible_marks_before", []))))
            committed = True
            if progress: progress(len(steps), len(steps), "批量事务完成")
            return {"ok": True, "data": {"results": results, "count": len(results), "transaction": {"mark_id": mark["mark_id"], "part_tag": mark["part_tag"], "rolled_back": False}, "before": mark, "after": end}}
        except Exception as error:
            rollback_error = None
            if mark and not committed:
                try: control("rollback", mark_id=mark["mark_id"], part_tag=mark["part_tag"])
                except Exception as failure: rollback_error = str(failure)
            return {"ok": False, "data": {"results": results, "completed": len(results), "rolled_back": bool(mark) and rollback_error is None, "rollback_error": rollback_error},
                    "error": {"code": "CANCELLED" if cancelled and rollback_error is None else "BATCH_FAILED", "message": str(error), "hint": "事务已回滚。修正失败工步后整体重试。" if not rollback_error else "自动回滚失败，立即检查工作部件与撤销标记: " + rollback_error}}

def _owner_alive(pid):
    """Query process existence without signaling or terminating the owner."""
    if not isinstance(pid, int) or isinstance(pid, bool) or pid <= 0: return False
    if pid == os.getpid(): return True
    if os.name == "nt":
        import ctypes
        from ctypes import wintypes
        kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
        kernel.OpenProcess.restype = wintypes.HANDLE
        kernel.GetExitCodeProcess.argtypes = [wintypes.HANDLE, ctypes.POINTER(wintypes.DWORD)]
        kernel.GetExitCodeProcess.restype = wintypes.BOOL
        kernel.CloseHandle.argtypes = [wintypes.HANDLE]
        handle = kernel.OpenProcess(0x1000, False, pid)  # PROCESS_QUERY_LIMITED_INFORMATION
        if not handle:
            # Access denied is evidence that a process exists, not of its exit.
            return ctypes.get_last_error() == 5
        try:
            code = wintypes.DWORD()
            return not kernel.GetExitCodeProcess(handle, ctypes.byref(code)) or code.value == 259
        finally:
            kernel.CloseHandle(handle)
    try:
        Path("/proc/%d" % pid).stat()
        return True
    except FileNotFoundError: return False
    except OSError: return True

def _cancel_path(job_id):
    return STATE / "jobs" / (job_id + ".cancel")

def _cancel_requested(record):
    return record.get("cancel_requested", False) or _cancel_path(record["job_id"]).exists()

def shutdown_jobs(wait=True):
    """Stop accepting work at MCP EOF; ask owned jobs to stop cooperatively.

    Never kill NX or replay a request. A native call already running must return
    before the worker can observe cancellation and, for batches, roll back.
    """
    counts = {"queued_cancelled": 0, "running_cancel_requested": 0}
    with JOBS_LOCK:
        for record in JOBS.values():
            if record.get("owner_pid") != os.getpid() or record.get("status") not in {"queued", "running"}:
                continue
            _cancel_path(record["job_id"]).touch()
            record["cancel_requested"] = True
            if record["status"] == "queued":
                record.update(status="cancelled", finished_at=now(), message="MCP 服务结束，尚未执行的任务已取消")
                counts["queued_cancelled"] += 1
            else:
                record["message"] = "MCP 服务结束，等待当前 NX 原生调用返回后停止；不会强杀 NX"
                counts["running_cancel_requested"] += 1
            _save_job(record)
    POOL.shutdown(wait=wait, cancel_futures=True)
    with JOBS_LOCK:
        for record in JOBS.values():
            if record.get("owner_pid") == os.getpid() and record.get("status") not in {"queued", "running"}:
                _cancel_path(record["job_id"]).unlink(missing_ok=True)
    log_event("jobs_shutdown", wait=wait, **counts)
    return counts

def _save_job(record):
    folder = STATE / "jobs"; folder.mkdir(parents=True, exist_ok=True)
    path = folder / (record["job_id"] + ".json")
    # Two independent clients may concurrently persist a dead owner's interrupted
    # state; each atomic replacement must use its own temporary file.
    temp = path.with_name(path.name + "." + uuid.uuid4().hex + ".tmp")
    try:
        temp.write_text(json.dumps(record, ensure_ascii=False, allow_nan=False), encoding="utf8")
        for attempt in range(20):
            try:
                os.replace(temp, path)
                break
            except PermissionError:
                # Windows can briefly deny replacement while another client
                # opens/replaces this record. Keep the retry small and bounded.
                if attempt == 19: raise
                time.sleep(0.01)
    finally:
        temp.unlink(missing_ok=True)

def _load_job(job_id):
    if not isinstance(job_id, str) or len(job_id) != 32 or any(c not in "0123456789abcdef" for c in job_id): raise ValueError("无效 job_id")
    if job_id in JOBS: return JOBS[job_id]
    record = json.loads((STATE / "jobs" / (job_id + ".json")).read_text(encoding="utf8"))
    if record["status"] in {"queued", "running"} and not _owner_alive(record.get("owner_pid")):
        record["status"] = "interrupted"
        record["hint"] = "原服务进程已退出；检查 NX 模型和执行审计，禁止自动重复写入。"
        _save_job(record)
    if _cancel_path(job_id).exists(): record["cancel_requested"] = True
    return record

def job(args, invoke, registry, notify=None, token=None):
    action = args.get("action", "status")
    if action == "submit":
        tool = args.get("tool")
        if tool not in registry or tool in {"nx_job", "nx_undo", "nx_extension"}: raise ValueError("无法提交该工具")
        values = args.get("arguments", {})
        # Confirmed executor write still validates its one-use approval in the worker.
        record = {"job_id": uuid.uuid4().hex, "tool": tool, "status": "queued", "created_at": now(), "progress": 0, "total": None, "cancel_requested": False, "owner_pid": os.getpid()}
        with JOBS_LOCK: JOBS[record["job_id"]] = record; _save_job(record)
        def progress(done, total, message):
            with JOBS_LOCK:
                record.update(progress=done, total=total, message=message); _save_job(record)
            if notify and token is not None: notify({"jsonrpc": "2.0", "method": "notifications/progress", "params": {"progressToken": token, "progress": done, "total": total, "message": message}})
        def worker():
            try:
                with JOBS_LOCK:
                    if _cancel_requested(record): record.update(status="cancelled", cancel_requested=True, finished_at=now()); _save_job(record); return
                    record.update(status="running", started_at=now()); _save_job(record)
                progress(0, len(values.get("steps", [])) if tool == "nx_batch" else 1, "开始 " + tool)
                response = invoke(tool, values, progress=progress, cancel=lambda: _cancel_requested(record))
                with JOBS_LOCK:
                    cancelled = not response["ok"] and response.get("error", {}).get("code") == "CANCELLED"
                    record.update(status="succeeded" if response["ok"] else "cancelled" if cancelled else "failed", result=response, cancel_requested=_cancel_requested(record), finished_at=now()); _save_job(record)
                if response["ok"]: progress(record.get("total") or 1, record.get("total") or 1, "任务完成")
            except Exception as error:
                with JOBS_LOCK:
                    record.update(status="failed", result=envelope({"ok": False, "error": {"message": str(error)}}, tool), finished_at=now()); _save_job(record)
            finally:
                _cancel_path(record["job_id"]).unlink(missing_ok=True)
                log_event("job_finished", job_id=record["job_id"], tool=tool, status=record["status"])
        POOL.submit(worker)
        return {"ok": True, "data": dict(record)}
    with JOBS_LOCK:
        if action == "list":
            files = sorted((STATE / "jobs").glob("*.json"), key=lambda p: p.stat().st_mtime, reverse=True)[:args.get("limit", 20)]
            return {"ok": True, "data": {"items": [{k:v for k,v in _load_job(p.stem).items() if k != "result"} for p in files]}}
        record = _load_job(args.get("job_id"))
        if action == "cancel":
            if record["status"] in {"queued", "running"}:
                _cancel_path(record["job_id"]).touch()
                record["cancel_requested"] = True
                # A remote owner remains the sole writer of progress/result JSON.
                if record.get("owner_pid") == os.getpid(): _save_job(record)
            return {"ok": True, "data": {k:v for k,v in record.items() if k != "result"}}
        return {"ok": True, "data": dict(record) if action == "result" else {k:v for k,v in record.items() if k != "result"}}

def doctor(args, locations, registry, extensions):
    checks = []
    def add(name, ok, details, hint=""):
        checks.append({"name": name, "ok": bool(ok), "details": details, "hint": hint if not ok else ""})
    status = bridge.send("status", {}, timeout=5)
    from nx_protocol import decode_legacy
    add("bridge", status.get("ok"), decode_legacy("nx_status", status.get("result", status.get("error"))), "检查 NX 是否启动、startup 桥与当前版本是否匹配。")
    base = Path(locations.get("nx_base") or ".")
    add("installation", (base / "NXBIN" / "ugraf.exe").is_file(), str(base), "设置 NX_MCP_NX_BASE 为当前运行 NX 的安装目录。")
    try:
        descriptor = json.loads(Path(bridge.DESC_TCP).read_text(encoding="utf8"))
        import ctypes
        from ctypes import wintypes
        kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
        kernel.OpenProcess.restype = wintypes.HANDLE
        kernel.CloseHandle.argtypes = [wintypes.HANDLE]
        kernel.QueryFullProcessImageNameW.argtypes = [wintypes.HANDLE, wintypes.DWORD, wintypes.LPWSTR, ctypes.POINTER(wintypes.DWORD)]
        handle = kernel.OpenProcess(0x1000, False, int(descriptor["pid"]))
        if not handle: raise OSError("不能查询桥所属 NX 进程")
        try:
            length = wintypes.DWORD(32768)
            buffer = ctypes.create_unicode_buffer(length.value)
            if not kernel.QueryFullProcessImageNameW(handle, 0, buffer, ctypes.byref(length)): raise OSError("不能读取 NX 进程路径")
            observed = Path(buffer.value)
        finally: kernel.CloseHandle(handle)
        expected = base / "NXBIN" / "ugraf.exe"
        add("bridge_version_target", os.path.normcase(str(observed)) == os.path.normcase(str(expected)),
            {"pid": int(descriptor["pid"]), "running_executable": str(observed), "configured_executable": str(expected)},
            "NX_MCP_NX_BASE 必须匹配桥实际所属 NX；不要向另一版本会话部署 DLL。")
        version_path = ROOT / "nx-version.txt"
        if version_path.exists():
            version_api = ctypes.WinDLL("version", use_last_error=True)
            version_api.GetFileVersionInfoSizeW.argtypes = [wintypes.LPCWSTR, ctypes.POINTER(wintypes.DWORD)]
            version_api.GetFileVersionInfoW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, ctypes.c_void_p]
            version_api.VerQueryValueW.argtypes = [ctypes.c_void_p, wintypes.LPCWSTR, ctypes.POINTER(ctypes.c_void_p), ctypes.POINTER(wintypes.UINT)]
            ignored = wintypes.DWORD()
            size = version_api.GetFileVersionInfoSizeW(str(observed), ctypes.byref(ignored))
            if not size: raise OSError("NX 可执行文件没有版本信息")
            info = ctypes.create_string_buffer(size)
            if not version_api.GetFileVersionInfoW(str(observed), 0, size, info): raise OSError("无法读取 NX 版本")
            address, length = ctypes.c_void_p(), wintypes.UINT()
            if not version_api.VerQueryValueW(info, "\\", ctypes.byref(address), ctypes.byref(length)): raise OSError("无法查询 NX 固定版本")
            words = ctypes.cast(address, ctypes.POINTER(wintypes.DWORD))
            running = str(words[2] >> 16) + "." + str(words[2] & 65535)
            built = version_path.read_text(encoding="ascii").strip()
            add("runtime_sdk", built.split(".")[:2] == running.split(".")[:2],
                {"built_for": built, "running": running}, "复制对应版本发布包的整套 DLL，禁止混用 NX2512/NX2612。")
        else: add("runtime_sdk", False, "nx-version.txt missing", "使用完整发布包，保留其 nx-version.txt。")
    except Exception as error: add("bridge_version_target", False, str(error), "运行 NX 后检查 bridge-v2.json 与 NX_MCP_NX_BASE。")
    for name in ("NxStep.dll", "NxAnalyze.dll", "NxProcessTools.dll", "NxUnfoldBtn.dll"):
        path = ROOT / name
        add(name, path.is_file(), {"path": str(path), "bytes": path.stat().st_size if path.exists() else 0}, "从匹配 NX 版本的发布包复制此模块。")
    path = Path(__file__).parent / "data" / "nx_api.sqlite"
    try:
        with sqlite3.connect(path.as_uri() + "?mode=ro", uri=True) as connection:
            tables = connection.execute("SELECT name FROM sqlite_master WHERE type='table'").fetchall()
            result = connection.execute("PRAGMA quick_check").fetchone()[0] if args.get("deep") else "not requested"
        add("api_index", bool(tables) and result in {"ok", "not requested"}, {"path": str(path), "bytes": path.stat().st_size, "quick_check": result})
    except Exception as error: add("api_index", False, str(error), "运行 scripts/build_api_index.py 后重新发布。")
    missing = [name for name, tool in registry.items() if not tool.get("annotations")]
    params = [name + "." + key for name, tool in registry.items() for key, prop in tool.get("inputSchema", {}).get("properties", {}).items() if not prop.get("description")]
    add("tool_contract", not missing and not params, {"tools": len(registry), "missing_annotations": missing, "missing_parameter_descriptions": params})
    add("extensions", not extensions.ERRORS, {"directory": str(extensions.ROOT), "count": len(extensions.DEFINITIONS), "errors": extensions.ERRORS}, "修复无效扩展 JSON/脚本路径，运行 nx_extension reload。")
    log_event("doctor", ok=all(c["ok"] for c in checks), checks=len(checks))
    return {"ok": True, "data": {"healthy": all(c["ok"] for c in checks), "checks": checks, "version": VERSION, "logs": str(STATE / "logs"), "jobs": str(STATE / "jobs"), "execution_audit": str(ROOT / "executions" / "audit.sqlite")}}

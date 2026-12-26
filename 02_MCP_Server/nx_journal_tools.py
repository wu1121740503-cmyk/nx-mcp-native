"""Live JournalManager tools and durable per-execution records."""
import datetime
import json
import os
from pathlib import Path
import re
import shutil
import uuid

import nx_bridge_client as bridge
from nx_process_tools import _validate

BASE = Path(__file__).resolve().parent
RUNS = Path(bridge.BASE) / "journals"


def _tool(name, description, properties=None, required=None):
    return {"name": "nx_journal_" + name, "description": description,
            "inputSchema": {"type": "object", "properties": properties or {},
                            "required": required or [], "additionalProperties": False}}


STRING = {"type": "string", "minLength": 1}
BOOLEAN = {"type": "boolean"}
TOOLS = [
    _tool("status", "读取当前 NX 操作记录管理器状态，包括录制、回放、暂停及语言。running 由 NX IsJournalRunning 定义，仅指界面 Play Journal 回放。"),
    _tool("record", "在当前 NX 开始录制操作记录，NX 按语言补扩展名。需要 NX API Author 许可。language 会设为会话录制语言。文件须不存在。",
          {"file": STRING, "language": {"type": "string", "enum": ["python", "csharp", "vb", "java", "cpp"], "default": "python"}}, ["file"]),
    _tool("stop", "停止当前 NX 的操作记录录制并完成记录文件。"),
    _tool("pause", "暂停或恢复录制，可同时设置 Block Styler 调用录制暂停状态。",
          {"paused": BOOLEAN, "block_styler": BOOLEAN}, ["paused"]),
    _tool("insert", "向正在录制的操作记录插入多行注释或代码，kind=code 的内容在以后回放时执行。",
          {"text": STRING, "kind": {"type": "string", "enum": ["comment", "code"], "default": "comment"}}, ["text"]),
    _tool("execute", "在当前 NX 会话主线程运行现写的 NXOpen Python。code/file 二选一。支持标准 __main__ 日志和多行代码，保留真实换行。args 写入 sys.argv[1:]。指定 entry_point 时以字符串位置参数调用该全局函数。parameters 注入同名字典。预置 NXOpen/theSession/workPart/displayPart。返回 stdout/stderr、状态与 run_id。wait 只限制等待，超时后用 result 查询，重复 execute 会再次执行。执行历史保留在本地。",
          {"code": STRING, "file": STRING, "args": {"type": "array", "items": {"type": "string"}, "maxItems": 256},
           "parameters": {"type": "object", "additionalProperties": True}, "entry_point": STRING,
           "name": {"type": "string", "default": "MCP Python journal"},
           "undo_mark": {**BOOLEAN, "default": True}, "rollback_on_error": {**BOOLEAN, "default": True},
           "update": {**BOOLEAN, "default": True},
           "wait": {"type": "integer", "minimum": 1, "maximum": 3600, "default": 180},
           "output_limit": {"type": "integer", "minimum": 0, "maximum": 100000, "default": 12000}}),
    _tool("history", "分页列出本地代码执行记录。详细结果和输出通过 nx_journal_result 查询。",
          {"limit": {"type": "integer", "minimum": 1, "maximum": 100, "default": 20},
           "offset": {"type": "integer", "minimum": 0, "default": 0}}),
    _tool("result", "按 run_id 查询代码执行状态、异常、回滚结果及 stdout/stderr。支持等待超时后的查询，输出 offset/limit 按字符分页。",
          {"run_id": STRING, "offset": {"type": "integer", "minimum": 0, "default": 0},
           "output_limit": {"type": "integer", "minimum": 0, "maximum": 100000, "default": 12000}}, ["run_id"]),
]
DEFINITIONS = {tool["name"]: tool for tool in TOOLS}


def _write_json(path, value):
    temporary = path.with_suffix(path.suffix + ".tmp")
    temporary.write_text(json.dumps(value, ensure_ascii=False, indent=2, allow_nan=False), encoding="utf-8")
    os.replace(temporary, path)


def _dispatch(arguments, wait=180):
    RUNS.mkdir(parents=True, exist_ok=True)
    # Payloads remain available after a timeout because NX may still consume them.
    path = RUNS / ("command-" + uuid.uuid4().hex + ".txt")
    path.write_text("".join("%s=%s\n" % (key, str(value).lower() if isinstance(value, bool) else value)
                            for key, value in arguments.items()), encoding="utf-8")
    response = bridge.send("analyze", {"fn": "ProcessTools", "handler": "ProcessJournal", "payload": str(path)}, timeout=wait)
    if response.get("ok"):
        path.unlink(missing_ok=True)
        response["result"] = json.loads(response["result"]["info"])
        languages = {0: "vb", 1: "cpp", 2: "java", 3: "csharp", 4: "python"}
        response["result"]["language"] = languages.get(response["result"].get("language_id"), "unknown")
    elif response.get("error", {}).get("code") != "NX_TIMEOUT":
        path.unlink(missing_ok=True)
    else:
        response["error"]["retryable"] = False
        response["error"]["message"] += "; NX may still execute this command. Check status/result before another call."
    return response


def _summary(folder):
    request = json.loads((folder / "request.json").read_text(encoding="utf-8"))
    result = {key: request[key] for key in ("run_id", "name", "created_at", "source_name")}
    path = folder / "result.json"
    result.update(json.loads(path.read_text(encoding="utf-8")) if path.exists() else {"status": "queued", "ok": False})
    result["folder"] = str(folder)
    return result


def _result(run_id, offset=0, limit=12000):
    if not re.fullmatch(r"[a-f0-9]{32}", run_id):
        raise ValueError("Invalid run_id")
    folder = RUNS / run_id
    result = _summary(folder)
    for name in ("stdout", "stderr"):
        path = folder / (name + ".txt")
        value = path.read_text(encoding="utf-8") if path.exists() else ""
        result[name] = value[offset:offset + limit]
        result[name + "_length"] = len(value)
        result[name + "_truncated"] = len(value) > offset + limit
    result["output_offset"] = offset
    return result


def _execute(arguments):
    if ("code" in arguments) == ("file" in arguments):
        raise ValueError("Provide exactly one of code or file")
    if arguments.get("rollback_on_error", True) and not arguments.get("undo_mark", True):
        raise ValueError("rollback_on_error requires undo_mark=true")
    source_path = None
    if "file" in arguments:
        source_path = Path(arguments["file"])
        if not source_path.is_absolute() or source_path.suffix.lower() != ".py":
            raise ValueError("file must be an absolute .py path")
        source = source_path.read_bytes()
    else:
        source = arguments["code"].encode("utf-8")
    if len(source) > 1024 * 1024:
        raise ValueError("Journal source exceeds 1 MiB")
    compile(source, str(source_path or "<nx-mcp-journal>"), "exec")
    if arguments.get("entry_point") and not arguments["entry_point"].isidentifier():
        raise ValueError("entry_point must be a global Python function name")
    run_id = uuid.uuid4().hex
    folder = RUNS / run_id
    folder.mkdir(parents=True)
    request = dict(arguments, run_id=run_id, name=arguments.get("name", "MCP Python journal"),
                   created_at=datetime.datetime.now(datetime.timezone.utc).isoformat(),
                   source_name=str(source_path or folder / "source.py"))
    request.pop("code", None)
    (folder / "source.py").write_bytes(source)
    _write_json(folder / "request.json", request)
    shutil.copyfile(BASE / "nx_journal_runtime.py", folder / "wrapper.py")
    response = _dispatch({"action": "execute", "wrapper": str(folder / "wrapper.py")}, arguments.get("wait", 180))
    result = _result(run_id, limit=arguments.get("output_limit", 12000))
    if not response.get("ok"):
        error = response.get("error", {})
        result["bridge_error"] = error
        if error.get("code") == "NX_TIMEOUT":
            result["wait_timed_out"] = True
        elif result["status"] in ("queued", "running"):
            result.update(status="failed", ok=False, error=error.get("message", "Bridge execution failed"))
            _write_json(folder / "result.json", result)
    return {"ok": True, "result": result} if result.get("ok") else {"ok": False, "error": result}


def call_journal_tool(name, arguments):
    try:
        schema = DEFINITIONS[name]["inputSchema"]
        # These fields intentionally accept multiline text and free-form JSON.
        basic = dict(arguments)
        for key in ("code", "text", "parameters", "args"):
            if key in basic and key in schema["properties"]:
                value = basic.pop(key)
                if key == "parameters":
                    if not isinstance(value, dict):
                        raise ValueError("parameters must be an object")
                    json.dumps(value, allow_nan=False)
                elif key == "args":
                    if not isinstance(value, list) or len(value) > 256 or any(not isinstance(v, str) or "\x00" in v for v in value):
                        raise ValueError("args must be an array of up to 256 strings without NUL")
                elif not isinstance(value, str) or not value or "\x00" in value or len(value.encode("utf-8")) > 1024 * 1024:
                    raise ValueError(key + " must be nonempty text up to 1 MiB without NUL")
        basic_schema = dict(schema, required=[key for key in schema["required"] if key not in ("text",)])
        _validate(basic, basic_schema)
        if name == "nx_journal_insert" and "text" not in arguments:
            raise ValueError("Missing text")
        if name == "nx_journal_execute":
            return _execute(arguments)
        if name == "nx_journal_result":
            import nx_execution_tools as execution
            run_id = arguments["run_id"]
            if re.fullmatch(r"[a-f0-9]{32}", run_id) and (execution.STORE / run_id).is_dir():
                result = execution.call_execution_tool({"action": "result", "run_id": run_id, "output_limit": 0}, {})
                if result.get("ok"):
                    offset, limit = arguments.get("offset", 0), arguments.get("output_limit", 12000)
                    for stream in ("stdout", "stderr"):
                        path = execution.STORE / run_id / (stream + ".txt")
                        value = path.read_text(encoding="utf-8") if path.exists() else ""
                        result["result"][stream] = value[offset:offset + limit]
                        result["result"][stream + "_truncated"] = len(value) > offset + limit
                return result
            result = _result(arguments["run_id"], arguments.get("offset", 0), arguments.get("output_limit", 12000))
            return {"ok": True, "result": result}
        if name == "nx_journal_history":
            folders = sorted((p for p in RUNS.glob("*") if p.is_dir() and (p / "request.json").exists()),
                             key=lambda p: p.stat().st_mtime_ns, reverse=True)
            offset, limit = arguments.get("offset", 0), arguments.get("limit", 20)
            import nx_execution_tools as execution
            runs = [_summary(p) for p in folders] + execution.execution_history()
            total = len(runs)
            runs.sort(key=lambda run: run.get("created_at", ""), reverse=True)
            runs = runs[offset:offset + limit]
            for run in runs:
                for key in ("error", "rollback_error", "stdout", "stderr", "return_value"):
                    run.pop(key, None)
            return {"ok": True, "result": {"runs": runs, "total": total, "offset": offset}}
        action = name.removeprefix("nx_journal_")
        payload = dict(arguments, action=action)
        if action == "record":
            path = Path(arguments["file"])
            if not path.is_absolute() or not path.parent.is_dir():
                raise ValueError("file must have an existing absolute parent directory")
            extension = {"python": ".py", "csharp": ".cs", "vb": ".vb", "java": ".java", "cpp": ".cpp"}[arguments.get("language", "python")]
            if path.exists() or path.with_suffix(extension).exists() or Path(str(path) + extension).exists():
                raise ValueError("Recording file already exists")
            # NX appends the language extension even when it was supplied.
            payload["file"] = str(path.with_suffix("")) if path.suffix.lower() == extension else str(path)
        if action == "insert":
            RUNS.mkdir(parents=True, exist_ok=True)
            path = RUNS / ("insert-" + uuid.uuid4().hex + ".txt")
            path.write_text(payload.pop("text"), encoding="utf-8")
            payload["text_file"] = str(path)
        response = _dispatch(payload)
        if action == "record" and response.get("ok"):
            response["result"]["file"] = payload["file"] + extension
        return response
    except (OSError, ValueError, TypeError, KeyError, SyntaxError) as error:
        return {"ok": False, "error": {"code": "JOURNAL_TOOL_ERROR", "message": str(error), "retryable": False}}

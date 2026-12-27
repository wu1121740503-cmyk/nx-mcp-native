"""Review, confirmation, audit and execution of user-authored NX Python."""
import ast
import datetime
import hashlib
import json
import os
from pathlib import Path
import shutil
import sqlite3
import subprocess
import time
import uuid

import nx_bridge_client as bridge
import nx_journal_tools as journals

BASE = Path(__file__).resolve().parent
STORE = Path(os.environ.get("NX_MCP_EXECUTION_DIR", str(Path(bridge.BASE) / "executions")))
LEVELS = {"readonly": 0, "write": 1, "save": 2}
TOOL = {
    "name": "nx_run_journal",
    "description": "受控通用 NXOpen Python 执行入口。先 action=prepare 提交代码、args、permission，展示绑定代码与目标的计划。必须取得用户对计划的确认，再 action=execute 提交 approval_id、confirmation、confirmed_by，禁止助手自行确认。支持顶层 return 返回 JSON、脚本 result 和 entry_point(args)。readonly 成功后撤销，write 保留成功建模，save 可保存。所有执行前创建 UndoMark，异常回滚。timeout 为 Python 截止时间，原生调用返回后生效。dry_run 当前禁用，写操作只在交互 NX 主线程中执行。action=result/audit 查询结果与审计。",
    "inputSchema": {"type": "object", "additionalProperties": False, "properties": {
        "action": {"type": "string", "enum": ["prepare", "execute", "result", "audit"], "default": "prepare"},
        "code": {"type": "string"}, "file": {"type": "string"},
        "args": {"oneOf": [{"type": "object"}, {"type": "array"}], "description": "JSON 对象或数组，注入 args，函数入口接收单个 args 参数"},
        "permission": {"type": "string", "enum": ["readonly", "write", "save"], "default": "readonly"},
        "style": {"type": "string", "enum": ["auto", "body", "script"], "default": "auto"},
        "entry_point": {"type": "string"}, "name": {"type": "string"}, "part": {"type": "string"},
        "save_path": {"type": "string", "description": "save 等级下执行成功后的 SaveAs 目标，须为新 .prt 文件"},
        "timeout": {"type": "number", "exclusiveMinimum": 0, "maximum": 3600, "default": 30},
        "wait": {"type": "integer", "minimum": 1, "maximum": 3700, "description": "调用等待上限，兼容原 wait 字段"},
        "dry_run": {"type": "boolean", "default": False, "description": "必须为 false；独立 NX/副本试跑被实时可见执行规则禁用。"},
        "approval_id": {"type": "string"}, "confirmation": {"type": "string"},
        "confirmed_by": {"type": "string", "description": "确认者标识，由调用方如实提供并写审计"},
        "run_id": {"type": "string"},
        "output_limit": {"type": "integer", "minimum": 0, "maximum": 100000, "default": 12000},
        "limit": {"type": "integer", "minimum": 1, "maximum": 100, "default": 20}}}}


def _now():
    return datetime.datetime.now(datetime.timezone.utc).isoformat()


def _database():
    STORE.mkdir(parents=True, exist_ok=True)
    connection = sqlite3.connect(STORE / "audit.sqlite", timeout=10)
    connection.execute("PRAGMA journal_mode=WAL")
    connection.executescript("""
        CREATE TABLE IF NOT EXISTS approvals(id TEXT PRIMARY KEY, state TEXT NOT NULL, plan TEXT NOT NULL);
        CREATE TABLE IF NOT EXISTS events(id INTEGER PRIMARY KEY,created_at TEXT,run_id TEXT,event TEXT,details TEXT);
    """)
    return connection


def _event(connection, run_id, event, details):
    connection.execute("INSERT INTO events(created_at,run_id,event,details) VALUES(?,?,?,?)",
                       (_now(), run_id, event, json.dumps(details, ensure_ascii=False, allow_nan=False)))


def _fingerprint(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True, ensure_ascii=False, allow_nan=False).encode("utf-8")).hexdigest()


def _context():
    runtime = (BASE / "nx_execution_runtime.py").read_text(encoding="utf-8")
    code = runtime.split("\ndef nx_mcp_main():", 1)[0] + "\nimport json\nprint(json.dumps(context(theSession)))\n"
    response = journals._execute({"code": code, "undo_mark": False, "rollback_on_error": False, "update": False, "wait": 15})
    if not response.get("ok"):
        raise RuntimeError(str(response.get("error")))
    return json.loads(response["result"]["stdout"])


def _review(source, style, entry_point, permission):
    if style == "auto":
        try:
            compile(source, "<journal>", "exec")
            style = "script"
        except SyntaxError:
            style = "body"
    wrapped = source if style == "script" else "def __nx_run__(args, parameters):\n" + "\n".join("    " + line for line in source.splitlines()) + "\n"
    tree = ast.parse(wrapped)
    for node in ast.walk(tree):
        if isinstance(node, (ast.Import, ast.ImportFrom)):
            modules = [item.name for item in node.names] if isinstance(node, ast.Import) else [node.module or ""]
            if any(module.split(".")[0] in {"threading", "_thread", "multiprocessing", "subprocess", "concurrent", "asyncio"} for module in modules):
                raise ValueError("SINGLE_STEP_REQUIRED: background threads and child processes are disabled for modeling journals")
        if isinstance(node, (ast.For, ast.While, ast.AsyncFor, ast.ListComp, ast.SetComp, ast.DictComp, ast.GeneratorExp)):
            if any(isinstance(child, ast.Call) and isinstance(child.func, ast.Attribute)
                   and child.func.attr.lower().startswith("commit") for child in ast.walk(node)):
                raise ValueError("SINGLE_STEP_REQUIRED: split repeated Builder commits into individual approved steps")
    if entry_point and (style != "script" or not entry_point.isidentifier()):
        raise ValueError("entry_point requires script style and a global function name")
    findings, required = [], 0
    save_words = ("save", "export", "write", "unlink", "remove", "rename", "replace", "mkdir", "rmdir", "system", "popen", "startfile")
    mutating = ("create", "set", "delete", "commit", "add", "remove", "update", "move", "transform", "open", "close", "undo", "load", "execute", "record", "insert", "destroy")
    dynamic = {"eval", "exec", "compile", "getattr", "setattr", "delattr", "__import__"}
    for node in ast.walk(tree):
        if isinstance(node, ast.Call):
            name = node.func.attr if isinstance(node.func, ast.Attribute) else node.func.id if isinstance(node.func, ast.Name) else "dynamic_call"
            lower = name.lower()
            rank = 2 if lower.startswith(save_words) or name in dynamic or name in ("open", "dynamic_call") else 1 if lower.startswith(mutating) else 0
            if rank:
                required = max(required, rank)
                findings.append({"line": node.lineno - (style == "body"), "call": name, "required": "save" if rank == 2 else "write"})
        if isinstance(node, (ast.Assign, ast.AugAssign, ast.AnnAssign)):
            targets = node.targets if isinstance(node, ast.Assign) else [node.target]
            if any(isinstance(target, ast.Attribute) for target in targets):
                required = max(required, 1)
        if isinstance(node, (ast.Import, ast.ImportFrom)):
            modules = [alias.name for alias in node.names] if isinstance(node, ast.Import) else [node.module or ""]
            for module in modules:
                if module.split(".")[0] not in ("NXOpen", "math", "json", "time", "sys", "statistics", "collections", "itertools", "functools", "decimal", "fractions"):
                    required = 2
                    findings.append({"line": node.lineno, "import": module, "required": "save"})
    commit_calls = [node for node in ast.walk(tree) if isinstance(node, ast.Call)
                    and isinstance(node.func, ast.Attribute) and node.func.attr.lower().startswith("commit")]
    if len(commit_calls) > 1:
        raise ValueError("SINGLE_STEP_REQUIRED: use one Builder commit per approved journal")
    if LEVELS[permission] < required:
        raise ValueError("Static review requires %s permission for %s" % ("save" if required == 2 else "write", findings[:10]))
    return style, findings


def _prepare(arguments, locations):
    if ("code" in arguments) == ("file" in arguments):
        raise ValueError("Provide exactly one of code or file")
    source_name = "<nx_run_journal>"
    if "file" in arguments:
        path = Path(arguments["file"])
        if not path.is_absolute() or path.suffix.lower() != ".py":
            raise ValueError("file must be an absolute .py path")
        source_name = str(path)
        source = path.read_text(encoding="utf-8-sig")
    else:
        source = arguments["code"]
    if not source.strip() or len(source.encode("utf-8")) > 1024 * 1024:
        raise ValueError("Source must contain 1..1048576 UTF-8 bytes")
    permission = arguments.get("permission", "readonly")
    style, findings = _review(source, arguments.get("style", "auto"), arguments.get("entry_point"), permission)
    if arguments.get("save_path"):
        target = Path(arguments["save_path"])
        if permission != "save" or not target.is_absolute() or target.suffix.lower() != ".prt" or target.exists() or not target.parent.is_dir():
            raise ValueError("save_path requires save permission and a new absolute .prt path with an existing parent")
    target = _context()
    dry_run = arguments.get("dry_run", False)
    if dry_run:
        raise ValueError("dry_run 已按实时可见建模规则禁用；请在交互 NX 会话中逐步执行")
    part = arguments.get("part") or target.get("path")
    if arguments.get("part") and not dry_run and os.path.normcase(os.path.abspath(part)) != os.path.normcase(target.get("path") or ""):
        raise ValueError("Live execution part must match the NX work part")
    if dry_run and (not part or not Path(part).is_absolute() or not Path(part).is_file()):
        raise ValueError("dry_run requires an existing saved part path")
    if dry_run and part == target.get("path") and target.get("assembly_children", 0):
        raise ValueError("Assembly dry-run requires cloning the component dependency tree first")
    run_id = uuid.uuid4().hex
    folder = STORE / run_id
    folder.mkdir(parents=True)
    (folder / "source.py").write_bytes(source.encode("utf-8"))
    timeout = arguments.get("timeout", arguments.get("wait", 30))
    plan = {"run_id": run_id, "name": arguments.get("name", "Controlled NX Python"), "created_at": _now(),
            "expires_at": time.time() + 600, "permission": permission, "style": style,
            "args": arguments.get("args", {}), "entry_point": arguments.get("entry_point"),
            "target": target, "source_name": source_name, "code_sha256": hashlib.sha256(source.encode()).hexdigest(),
            "dry_run": dry_run, "timeout": timeout, "wait": arguments.get("wait", int(timeout) + 5),
            "save_path": arguments.get("save_path"), "findings": findings,
            "nx_base": locations.get("nx_base"), "part": part,
            "limitations": ["AST review and declared permission provide workflow controls for trusted local code.",
                            "Native NX calls reach timeout handling after returning.",
                            "Undo covers NX undoable operations. Saved files and external I/O require their own recovery."]}
    if dry_run:
        plan["disk_sha256"] = hashlib.sha256(Path(part).read_bytes()).hexdigest()
        plan["snapshot"] = "saved_disk_file"
        plan["live_unsaved_changes_included"] = False
    if dry_run and plan.get("save_path"):
        raise ValueError("dry_run save targets are assigned inside the copy directory")
    plan["plan_sha256"] = _fingerprint(plan)
    plan["confirmation"] = "CONFIRM " + permission + " " + run_id + " " + plan["plan_sha256"][:12]
    connection = _database()
    try:
        with connection:
            connection.execute("INSERT INTO approvals VALUES(?,?,?)", (run_id, "prepared", json.dumps(plan, ensure_ascii=False)))
            _event(connection, run_id, "prepared", plan)
    finally:
        connection.close()
    return {"approval_id": run_id, "status": "confirmation_required", "plan": plan,
            "confirmation": plan["confirmation"], "audit_database": str(STORE / "audit.sqlite")}


def _run_result(run_id, limit=12000):
    if len(run_id) != 32 or any(char not in "0123456789abcdef" for char in run_id):
        raise ValueError("Invalid run_id")
    folder = STORE / run_id
    path = folder / "result.json"
    if path.exists():
        result = json.loads(path.read_text(encoding="utf-8"))
    else:
        connection = _database()
        try:
            row = connection.execute("SELECT state FROM approvals WHERE id=?", (run_id,)).fetchone()
        finally:
            connection.close()
        if row is None:
            raise ValueError("Unknown run_id")
        result = {"run_id": run_id, "status": row[0], "ok": False}
    for stream in ("stdout", "stderr"):
        path = folder / (stream + ".txt")
        value = path.read_text(encoding="utf-8") if path.exists() else ""
        result[stream], result[stream + "_truncated"] = value[:limit], len(value) > limit
    return result


def _execute(arguments):
    run_id = arguments.get("approval_id", "")
    connection = _database()
    try:
        with connection:
            connection.execute("BEGIN IMMEDIATE")
            row = connection.execute("SELECT state,plan FROM approvals WHERE id=?", (run_id,)).fetchone()
            if row is None or row[0] != "prepared":
                raise ValueError("Approval is missing or already consumed. Query result before preparing a new run.")
            plan = json.loads(row[1])
            if plan.get("dry_run"):
                raise ValueError("dry_run 已按实时可见建模规则禁用；请在交互 NX 会话中逐步执行")
            if arguments.get("confirmation") != plan["confirmation"] or not arguments.get("confirmed_by", "").strip():
                raise ValueError("Provide the exact plan confirmation and confirmed_by")
            if time.time() > plan["expires_at"]:
                raise ValueError("Approval expired. Prepare a fresh plan.")
            folder = STORE / run_id
            source = (folder / "source.py").read_bytes()
            if hashlib.sha256(source).hexdigest() != plan["code_sha256"]:
                raise ValueError("Approved source snapshot changed")
            connection.execute("UPDATE approvals SET state='claimed' WHERE id=?", (run_id,))
            _event(connection, run_id, "confirmed", {"confirmed_by": arguments["confirmed_by"], "plan_sha256": plan["plan_sha256"]})
    finally:
        connection.close()
    started = time.perf_counter()
    response = None
    try:
        shutil.copyfile(BASE / "nx_execution_runtime.py", folder / "wrapper.py")
        if plan["dry_run"]:
            original = Path(plan["part"])
            if hashlib.sha256(original.read_bytes()).hexdigest() != plan["disk_sha256"]:
                raise ValueError("Source part changed after the dry-run plan was prepared")
            copy_folder = folder / "copy"
            copy_folder.mkdir()
            copy_part = copy_folder / original.name
            shutil.copyfile(original, copy_part)
            plan["copy_part"] = str(copy_part)
            (folder / "execution.json").write_text(json.dumps(plan, ensure_ascii=False), encoding="utf-8")
            bootstrap = folder / "batch.py"
            bootstrap.write_text("import runpy\nns = runpy.run_path(" + repr(str(folder / "wrapper.py")) + ")\nns['nx_mcp_main']()\n", encoding="utf-8")
            executable = Path(plan["nx_base"] or "") / "NXBIN" / "run_journal.exe"
            process = subprocess.Popen([str(executable), str(bootstrap)], stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                       creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
            try:
                output, errors = process.communicate(timeout=plan["timeout"])
            except subprocess.TimeoutExpired:
                if os.name == "nt":
                    subprocess.run(["taskkill", "/PID", str(process.pid), "/T", "/F"], capture_output=True,
                                   creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0), timeout=10)
                if process.poll() is None:
                    process.kill()
                output, errors = process.communicate(timeout=10)
                (folder / "batch_stdout.txt").write_bytes(output)
                (folder / "batch_stderr.txt").write_bytes(errors)
                raise
            (folder / "batch_stdout.txt").write_bytes(output)
            (folder / "batch_stderr.txt").write_bytes(errors)
            if not (folder / "result.json").exists():
                raise RuntimeError("NX batch returned %d without a result. See batch_stdout.txt and batch_stderr.txt" % process.returncode)
        else:
            (folder / "execution.json").write_text(json.dumps(plan, ensure_ascii=False), encoding="utf-8")
            response = journals._dispatch({"action": "execute", "wrapper": str(folder / "wrapper.py")}, plan["wait"])
        result = _run_result(run_id, arguments.get("output_limit", 12000))
        if response and not response.get("ok"):
            result["bridge_error"] = response.get("error")
            if response.get("error", {}).get("code") == "NX_TIMEOUT":
                result["wait_timed_out"] = True
            elif result["status"] in ("running", "claimed"):
                result.update(status="failed", ok=False)
    except (OSError, ValueError, RuntimeError, subprocess.TimeoutExpired) as error:
        result = {"run_id": run_id, "ok": False, "status": "timed_out" if isinstance(error, subprocess.TimeoutExpired) else "failed",
                  "error": str(error), "dry_run": plan["dry_run"]}
        (folder / "result.json").write_text(json.dumps(result, ensure_ascii=False), encoding="utf-8")
    result["round_trip_ms"] = round((time.perf_counter() - started) * 1000, 3)
    if result["status"] in ("succeeded", "failed", "timed_out"):
        temporary = folder / "result.json.tmp"
        temporary.write_text(json.dumps(result, ensure_ascii=False), encoding="utf-8")
        os.replace(temporary, folder / "result.json")
    _sync_result(run_id, result)
    return result


def _sync_result(run_id, result):
    connection = _database()
    try:
        with connection:
            previous = connection.execute("SELECT state FROM approvals WHERE id=?", (run_id,)).fetchone()
            state = result["status"]
            connection.execute("UPDATE approvals SET state=? WHERE id=?", (state, run_id))
            if previous and previous[0] != state:
                _event(connection, run_id, state, result)
    finally:
        connection.close()


def execution_history():
    if not (STORE / "audit.sqlite").exists():
        return []
    connection = _database()
    try:
        records = []
        for run_id, state, encoded in connection.execute("SELECT id,state,plan FROM approvals"):
            plan = json.loads(encoded)
            result_path = STORE / run_id / "result.json"
            status = json.loads(result_path.read_text(encoding="utf-8"))["status"] if result_path.exists() else state
            records.append({"run_id": run_id, "status": status,
                            **{key: plan[key] for key in ("name", "created_at", "source_name", "permission", "dry_run")}})
        return records
    finally:
        connection.close()


def call_execution_tool(arguments, locations):
    try:
        if not isinstance(arguments, dict) or arguments.keys() - TOOL["inputSchema"]["properties"].keys():
            raise ValueError("Unknown execution argument")
        basic = {key: value for key, value in arguments.items() if key not in ("code", "args")}
        from nx_process_tools import _validate
        _validate(basic, TOOL["inputSchema"])
        if "code" in arguments and not isinstance(arguments["code"], str):
            raise ValueError("code must be text")
        if "args" in arguments and not isinstance(arguments["args"], (dict, list)):
            raise ValueError("args must be a JSON object or array")
        json.dumps(arguments.get("args", {}), allow_nan=False)
        action = arguments.get("action", "prepare")
        if arguments.get("dry_run", False):
            raise ValueError("dry_run 已按实时可见建模规则禁用；请在交互 NX 会话中逐步执行")
        if action == "prepare":
            result = _prepare(arguments, locations)
        elif action == "execute":
            allowed = {"action", "approval_id", "confirmation", "confirmed_by", "output_limit"}
            if arguments.keys() - allowed:
                raise ValueError("Execution uses the approved snapshot. Submit only approval_id, confirmation, confirmed_by and output_limit.")
            result = _execute(arguments)
            return {"ok": True, "result": result} if result.get("ok") else {"ok": False, "error": result}
        elif action == "result":
            result = _run_result(arguments.get("run_id", ""), arguments.get("output_limit", 12000))
            _sync_result(result["run_id"], result)
        else:
            connection = _database()
            try:
                rows = connection.execute("SELECT id,created_at,run_id,event,details FROM events WHERE (? IS NULL OR run_id=?) ORDER BY id DESC LIMIT ?",
                                          (arguments.get("run_id"), arguments.get("run_id"), arguments.get("limit", 20))).fetchall()
                result = {"events": [{"id": row[0], "created_at": row[1], "run_id": row[2], "event": row[3], "details": json.loads(row[4])} for row in rows],
                          "audit_database": str(STORE / "audit.sqlite")}
            finally:
                connection.close()
        return {"ok": True, "result": result}
    except (OSError, ValueError, TypeError, KeyError, RuntimeError, SyntaxError, sqlite3.Error) as error:
        failure = {"code": "NX_EXECUTION_ERROR", "message": str(error), "retryable": False}
        try:
            connection = _database()
            try:
                with connection:
                    _event(connection, arguments.get("approval_id") if isinstance(arguments, dict) else None, "rejected", {"error": str(error)})
            finally:
                connection.close()
        except (OSError, sqlite3.Error) as audit_error:
            failure["audit_error"] = str(audit_error)
        return {"ok": False, "error": failure}

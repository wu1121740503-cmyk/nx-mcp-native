"""User-owned, hot-reloaded manifests; code always uses controlled execution."""
import hashlib
import json
import os
from pathlib import Path
import threading

from nx_execution_tools import call_execution_tool
from nx_protocol import validate as _validate

ROOT = Path(os.environ.get("NX_MCP_EXTENSIONS_DIR", str(Path(os.environ["LOCALAPPDATA"]) / "nx-mcp" / "extensions")))
LOCK = threading.RLock()
TOOLS = [{"name": "nx_extension", "description": "用户工具热插拔管理。list 查看加载情况，reload 重新扫描任意数量 JSON 清单，template 生成中文只读模板。清单仅声明工具，不在加载时执行 Python；调用工具进入受控 prepare，仍需用户确认后 execute。", "inputSchema": {"type": "object", "properties": {
    "action": {"type": "string", "enum": ["list", "reload", "template"], "default": "list"},
    "name": {"type": "string", "pattern": "^nx_user_[a-z0-9_]+$", "default": "nx_user_model_stats"}}} }]
DEFINITIONS = {}
ERRORS = []
SIGNATURE = ""

def reload_tools(reserved=()):
    global DEFINITIONS, ERRORS, SIGNATURE
    definitions, errors = {}, []
    digest = hashlib.sha256()
    if ROOT.exists():
        for path in sorted(ROOT.rglob("*.json")):
            try:
                raw = path.read_bytes()
                digest.update(str(path).encode("utf8") + raw)
                manifest = json.loads(raw.decode("utf-8-sig"))
                records = manifest if isinstance(manifest, list) else [manifest]
                for record in records:
                    import re
                    name = record["name"]
                    if not re.fullmatch(r"nx_user_[a-z0-9_]+", name): raise ValueError("工具名必须使用 nx_user_ 加小写字母/数字/下划线")
                    if name in definitions or name in reserved: raise ValueError("工具名冲突: " + name)
                    script = (path.parent / record["file"]).resolve(strict=True)
                    if not script.is_relative_to(ROOT.resolve()): raise ValueError("脚本必须位于用户扩展目录内")
                    if script.suffix.lower() != ".py": raise ValueError("只支持 Python .py 脚本")
                    digest.update(script.read_bytes())
                    if record.get("permission", "readonly") not in {"readonly", "write", "save"}: raise ValueError("无效 permission")
                    schema = record.get("inputSchema", {"type": "object", "properties": {}})
                    if schema.get("type") != "object": raise ValueError("inputSchema 必须为 object")
                    definitions[name] = dict(record, _script=str(script), _manifest=str(path))
            except Exception as error:
                errors.append({"file": str(path), "message": str(error)})
    signature = digest.hexdigest() + json.dumps(errors, ensure_ascii=False)
    with LOCK:
        changed = signature != SIGNATURE
        DEFINITIONS, ERRORS, SIGNATURE = definitions, errors, signature
    return changed

def public_tools():
    with LOCK:
        return [{"name": d["name"], "description": d.get("description", "用户 NXOpen 脚本") + " 调用生成受控执行计划，随后由用户确认；不是直接执行。",
                 "inputSchema": d.get("inputSchema", {"type": "object", "properties": {}})} for d in DEFINITIONS.values()]

def call_extension(name, args, locations):
    if name != "nx_extension":
        with LOCK: record = dict(DEFINITIONS[name])
        _validate(args, record.get("inputSchema", {"type": "object", "properties": {}}))
        code = Path(record["_script"]).read_text(encoding="utf-8-sig")
        return call_execution_tool({"code": code, "args": args, "permission": record.get("permission", "readonly"),
                                    "entry_point": record.get("entry_point", "main"), "style": "script", "name": name,
                                    "timeout": record.get("timeout", 30)}, locations)
    action = args.get("action", "list")
    if action == "template":
        import re
        name = args.get("name", "nx_user_model_stats")
        if not re.fullmatch(r"nx_user_[a-z0-9_]+", name): raise ValueError("name 必须是 nx_user_ 加小写字母/数字/下划线")
        ROOT.mkdir(parents=True, exist_ok=True)
        path, script = ROOT / (name + ".json"), ROOT / (name + ".py")
        if path.exists() or script.exists(): raise ValueError("模板已存在，拒绝覆盖")
        record = {"name": name, "description": "中文示例：读取当前工作部件体数量，支持附加中文备注。", "file": script.name,
                  "permission": "readonly", "entry_point": "main", "inputSchema": {"type": "object", "properties": {
                      "备注": {"type": "string", "description": "可选中文备注", "default": ""}}, "additionalProperties": False}}
        script.write_text('# -*- coding: utf-8 -*-\n# 此脚本在 NX 进程中运行；先查 nx_api_member，再修改建模 API。\nimport NXOpen\n\ndef main(args):\n    work = NXOpen.Session.GetSession().Parts.Work\n    return {"体数量": len(list(work.Bodies)), "备注": args.get("备注", "")}\n', encoding="utf8")
        path.write_text(json.dumps(record, ensure_ascii=False, indent=2), encoding="utf8")
    reload_tools()
    return {"ok": True, "data": {"directory": str(ROOT), "count": len(DEFINITIONS), "tools": sorted(DEFINITIONS), "errors": list(ERRORS), "reload": "automatic on tools/list and tools/call; list_changed notification"}}

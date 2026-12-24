"""Process-surface modeling tools, schemas and live native dispatch."""
import json
import math
import os
import uuid

import nx_bridge_client as bridge

BASE = os.path.dirname(os.path.abspath(__file__))
SOURCE = os.path.join(BASE, "src", "native")


def _load_tools():
    definitions = []
    for family in ("sketch", "surface", "inspect", "feature", "pattern"):
        path = os.path.join(SOURCE, "process_%s_tools.json" % family)
        with open(path, encoding="utf-8-sig") as stream:
            definitions.extend(json.load(stream))
    names = [tool["name"] for tool in definitions]
    if len(names) != len(set(names)):
        raise ValueError("Duplicate process-tool names")
    return {tool["name"]: tool for tool in definitions}


DEFINITIONS = _load_tools()
PROCESS_TOOLS = [{key: value for key, value in tool.items() if key != "handler"}
                 for tool in DEFINITIONS.values()]


def _validate(value, schema, path="arguments"):
    kind = schema.get("type")
    valid = {
        "object": lambda: isinstance(value, dict),
        "array": lambda: isinstance(value, list),
        "string": lambda: isinstance(value, str),
        "boolean": lambda: isinstance(value, bool),
        "integer": lambda: isinstance(value, int) and not isinstance(value, bool),
        "number": lambda: isinstance(value, (int, float)) and not isinstance(value, bool) and math.isfinite(value),
    }
    if kind in valid and not valid[kind]():
        raise ValueError("%s must be %s" % (path, kind))
    if "enum" in schema and value not in schema["enum"]:
        raise ValueError("%s must be one of %s" % (path, schema["enum"]))
    if isinstance(value, dict):
        properties = schema.get("properties", {})
        missing = set(schema.get("required", [])) - value.keys()
        if missing:
            raise ValueError("%s missing %s" % (path, ", ".join(sorted(missing))))
        unknown = value.keys() - properties.keys()
        if unknown:
            raise ValueError("Unknown %s fields: %s" % (path, ", ".join(sorted(unknown))))
        for key, child in value.items():
            _validate(child, properties[key], path + "." + key)
    elif isinstance(value, list):
        if len(value) < schema.get("minItems", 0) or len(value) > schema.get("maxItems", 100000):
            raise ValueError("%s has invalid item count" % path)
        for index, child in enumerate(value):
            _validate(child, schema.get("items", {}), "%s[%d]" % (path, index))
    elif isinstance(value, str):
        if any(character in value for character in "\r\n\x00"):
            raise ValueError("%s must fit on one line" % path)
        if len(value) < schema.get("minLength", 0) or len(value) > schema.get("maxLength", 500000):
            raise ValueError("%s has invalid length" % path)
    elif isinstance(value, (int, float)) and not isinstance(value, bool):
        if value < schema.get("minimum", -math.inf) or value > schema.get("maximum", math.inf):
            raise ValueError("%s is outside the allowed range" % path)
        if "exclusiveMinimum" in schema and value <= schema["exclusiveMinimum"]:
            raise ValueError("%s is below its exclusive minimum" % path)
        if "exclusiveMaximum" in schema and value >= schema["exclusiveMaximum"]:
            raise ValueError("%s is above its exclusive maximum" % path)


def call_process_tool(name, arguments):
    payload_path = None
    try:
        tool = DEFINITIONS[name]
        _validate(arguments, tool["inputSchema"])
        lines = []
        for key, value in arguments.items():
            if isinstance(value, bool):
                value = "true" if value else "false"
            elif isinstance(value, (dict, list)):
                value = json.dumps(value, ensure_ascii=False, separators=(",", ":"))
            lines.append("%s=%s" % (key, value))
        payload = ("\n".join(lines) + "\n").encode("utf-8")
        if len(payload) > 1024 * 1024:
            raise ValueError("Process-tool arguments exceed 1 MiB")
        request_dir = os.path.join(BASE, "process-requests")
        os.makedirs(request_dir, exist_ok=True)
        payload_path = os.path.join(request_dir, uuid.uuid4().hex + ".txt")
        with open(payload_path, "xb") as stream:
            stream.write(payload)
        response = bridge.send("analyze", {"fn": "ProcessTools", "handler": tool["handler"], "payload": payload_path})
        if response.get("ok"):
            response["result"] = json.loads(response["result"]["info"])
        return response
    except (ValueError, KeyError, TypeError) as error:
        return {"ok": False, "error": {"code": "PROCESS_TOOL_ERROR", "message": str(error), "retryable": False}}
    finally:
        if payload_path and os.path.exists(payload_path):
            os.remove(payload_path)

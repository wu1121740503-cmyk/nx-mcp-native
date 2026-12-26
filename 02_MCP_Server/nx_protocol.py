"""Public MCP contract. Legacy bridge decoding lives only at this boundary."""

import copy

import json

import math

import re

import time



VERSION = "2.3.0"

INSTRUCTIONS = """你正在使用 NX MCP。长度和半径默认使用工作部件单位，角度默认度，先 nx_status 核对。

建模 SOP：读 nx_bodies/nx_faces/nx_edges 的真实 tag → 创建约束草图并核对自由度 → 主特征 → 细节 → nx_body_check + nx_draft_analysis → nx_finish_check → 用户要求时保存。

粗坯使用固定工具；细节一律先 nx_api_search/nx_api_member 查本机 SDK 签名，再用 nx_run_journal 的 NXOpen 原生 Builder。

受控执行：prepare 提交代码/args/permission → 向用户展示计划取得明确确认 → execute，禁止助手冒充用户 confirmed_by。失败回滚，保存单独分级。dry_run 只使用已保存磁盘副本。

禁止使用 nx_blend 的全边同半径给外观倒圆；外观圆角、倒角、沉头孔用受控代码选择真实边/面并使用 EdgeBlendBuilder/ChamferBuilder/HolePackageBuilder。

nx_blend 的 all_edges=true 必须显式指定，仅用于已确认的简单粗坯。不要把体 tag 当边 tag。不要猜测 tag、坐标、API 签名或授权。

只读数据优先 nx_query，精确几何优先 nx_geometry_properties/nx_face_evaluate/nx_minimum_distance。查询支持 offset/limit/fields。

nx_batch 在同一 NX 工作部件上执行可回滚事务；不得包含保存/导出/开关件。长任务用 nx_job，轮询状态或接收 progress。别名仅兼容旧调用，以 tools/list 的规范名为准。

全部工具返回 {ok,data,meta,error}，检查 ok 和 error.hint；遇失败先 nx_doctor 或 nx_query diagnostics，修复后再试，不要继续堆叠失败特征。"""



# Exact semantic duplicates only. Different tolerances/behaviour remain distinct.

ALIASES = {

    "nx_iset": "nx_iset_linear",

    "nx_boolean_unite": "nx_unite",

    "nx_boolean_subtract": "nx_subtract",

    "nx_mirror_body": "nx_process_mirror_body",

}

READONLY = set("""status locations bodies bodyinfo features featdetail edges faces

curvature_comb zebra continuity_check deviation compare curvelength face_min_radius section_deviation

measure_thick maxface geometry_properties minimum_distance face_evaluate draft_analysis

sheet_boundaries body_check process_sketch_inspect journal_status journal_history journal_result

api_search api_member api_pattern uf_doc query doctor finish_check""".split())

LOCAL = {"nx_locations", "nx_rediscover", "nx_doctor", "nx_extension"}

DESTRUCTIVE = set("""nx_del nx_delbody nx_close_part nx_subtract nx_trimbody nx_shell nx_unite

nx_boolean_intersect nx_split_body nx_trim_body_ex nx_trim_sheet_ex nx_trimcurve nx_undo""".split())

PARAMETERS = {

    "body": "目标体名称或真实 tag；从 nx_bodies 读取。", "bodies": "目标体 tag/名称集合。",

    "tag": "NX 当前会话中的真实对象 tag；重新打开部件后应重新读取。",

    "name": "对象或新特征名称；留空时采用工具默认名称。", "target": "目标对象真实 tag 或名称。",

    "tools": "参与运算的工具体 tag/名称，不能包含目标体自身。",

    "x": "X 坐标，工作部件单位。", "y": "Y 坐标，工作部件单位。", "z": "Z 坐标，工作部件单位。",

    "dx": "X 方向分量或 X 尺寸/步距，按本工具说明解释。", "dy": "Y 方向分量或 Y 尺寸/步距，按本工具说明解释。", "dz": "Z 方向分量或 Z 尺寸/步距，按本工具说明解释。",

    "r": "半径，工作部件单位，必须大于零。", "radius": "半径，工作部件单位。", "angle": "角度，单位度。",

    "length": "长度，工作部件单位。", "height": "高度，工作部件单位。", "thickness": "厚度，工作部件单位。",

    "path": "本机绝对路径；保存/导出前确认目标。", "file": "本机文件路径。", "max": "最多返回条数，减少返回体积。",

    "src": "源特征/对象名称或 tag。", "names": "逗号分隔的源特征名称。", "edges": "真实边 tag 列表，先 nx_edges 读取；不能传体 tag。",

    "faces": "真实面 tag 列表，先 nx_faces 读取；不能传体 tag。", "tol": "几何容差，工作部件单位。",

    "code": "NXOpen Python 源码；先查 API 签名；prepare 后需要用户确认。",

    "confirmation": "REDACTED_CONSUMED_TEST_TOKEN", "approval_id": "REDACTED_CONSUMED_TEST_TOKEN",

    "offset": "分页起始位置，从 0 开始；几何工具中则为偏置距离，见工具说明。",

    "limit": "本页最大记录数。", "fields": "仅返回指定字段；留空返回默认字段。",

}



EXAMPLES = {

 "nx_block": ({"name":"粗坯","x":0,"y":0,"z":0,"l":40,"w":30,"h":10}, "l/w/h 不能为零或负数"),

 "nx_cyl": ({"name":"圆柱粗坯","x":0,"y":0,"z":0,"dia":20,"len":30}, "不能把半径填入 dia"),

 "nx_query": ({"kind":"expressions","fields":["tag","name","value"],"limit":20}, "fields 不是可执行表达式"),

 "nx_blend": ({"edges":["<真实边tag>"],"radius":1}, "禁止省略选边来隐式全边圆角；禁止用其给复杂外观统一倒圆"),

 "nx_chamfer": ({"edges":["<真实边tag>"],"offset1":1,"offset2":2}, "体tag/面tag不能替代边tag；外观细节优先受控Builder"),

 "nx_hole": ({"body":"<真实体tag>","type":"countersink","x":20,"y":15,"z":20,"dz":-1,"diameter":4,"depth":10,"counter_diameter":8}, "不能省略目标体或把direction当坐标；复杂细节优先受控Builder"),

 "nx_api_search": ({"query":"EdgeBlendBuilder","limit":5}, "不要在未查签名前直接猜 API 重载"),

 "nx_api_member": ({"name":"NXOpen.Features.EdgeBlendBuilder","language":"python","limit":10}, "检索结果的NX2512来源不等于其他版本保证"),

 "nx_body_check": ({"body":"<真实体tag>"}, "检查通过不能替代间隙、干涉和设计意图检查"),

 "nx_draft_analysis": ({"body":"<真实体tag>","dx":0,"dy":0,"dz":1}, "脱模向量不能全零；采样不是曲面全域数学证明"),

 "nx_batch": ({"steps":[{"tool":"nx_block","arguments":{"x":0,"y":0,"z":0,"l":10,"w":20,"h":30}}]}, "不能纳入保存、导出、开关件或任意脚本"),

 "nx_undo": ({"steps":1}, "不能用模型Undo恢复磁盘覆盖"),

 "nx_job": ({"action":"submit","tool":"nx_query","arguments":{"kind":"diagnostics"}}, "cancel不是强杀原生NX调用"),

 "nx_doctor": ({"deep":False}, "healthy不代表用户模型已完成质量验收"),

 "nx_extension": ({"action":"template","name":"nx_user_model_stats"}, "不能覆盖内置规范工具名；加载清单不会直接执行代码"),

 "nx_run_journal": ({"action":"prepare","code":"return {\"value\":args[\"value\"]}","args":{"value":1},"permission":"readonly"}, "禁止助手自行确认代码计划；write等级不能保存文件"),

}



def readonly(name):

    return name.removeprefix("nx_") in READONLY or name.startswith("nx_api_")



def decorate(tool):

    tool = copy.deepcopy(tool)

    name = tool["name"]

    ro = readonly(name)

    tool["annotations"] = {"title": name, "readOnlyHint": ro, "destructiveHint": name in DESTRUCTIVE or not ro,

                           "idempotentHint": ro, "openWorldHint": name in {"nx_run_journal", "nx_journal_execute", "nx_job", "nx_extension"} or name.startswith("nx_user_")}

    tool["outputSchema"] = {"type": "object", "required": ["ok", "data", "meta", "error"], "properties": {

        "ok": {"type": "boolean"}, "data": {}, "meta": {"type": "object"},

        "error": {"type": ["object", "null"], "properties": {"code": {"type": "string"}, "message": {"type": "string"}, "hint": {"type": "string"}}}}}

    schema = tool.setdefault("inputSchema", {"type": "object", "properties": {}})

    schema.setdefault("additionalProperties", False)

    def describe(s, prefix=""):

        for key, child in s.get("properties", {}).items():

            if not child.get("description"):

                desc = PARAMETERS.get(key, "%s 参数；类型 %s%s。" % (key, child.get("type", "JSON"), "；必填" if key in s.get("required", []) else "；可选，省略时使用工具默认行为"))

                if "enum" in child: desc += " 可选值：" + ", ".join(map(str, child["enum"])) + "。"

                if "default" in child: desc += " 默认：" + json.dumps(child["default"], ensure_ascii=False) + "。"

                child["description"] = desc

            describe(child, prefix + key + ".")

            if isinstance(child.get("items"), dict): describe(child["items"], prefix + key + "[].")

    describe(schema)

    desc = tool.get("description", "").strip()

    if len(desc) < 18:

        desc += "。在当前 NX 工作部件执行；先查询相关对象 tag。"

    if not ro and name not in LOCAL and "单位" not in desc:

        desc += " 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。"

    example = EXAMPLES.get(name)

    if example:

        desc += " 示例（占位 tag 必须替换）：" + json.dumps(example[0], ensure_ascii=False, separators=(",", ":")) + "。反例：" + example[1] + "。"

    tool["description"] = desc

    return tool



_NUMBER = re.compile(r"^-?(?:0|[1-9]\d*)(?:\.\d+)?(?:[eE][+-]?\d+)?$")

_BOOL_KEYS = {"connected", "recording", "running", "paused", "modified", "closed", "saved", "solid", "sheet", "valid", "success"}



def legacy_value(value, key=""):

    if isinstance(value, dict): return {k: legacy_value(v, k) for k, v in value.items()}

    if isinstance(value, list): return [legacy_value(v) for v in value]

    if not isinstance(value, str): return value

    if key in _BOOL_KEYS and value.lower() in ("0", "1", "true", "false"):

        return value.lower() in ("1", "true")

    # Names/paths/expressions are identifiers, never infer their types.

    if key in {"name", "part", "path", "file", "expression", "formula", "rhs", "message", "info"}: return value

    if _NUMBER.fullmatch(value):

        num = float(value) if any(c in value.lower() for c in ".e") else int(value)

        return num if not isinstance(num, float) or math.isfinite(num) else value

    return value



def decode_legacy(name, data):

    if not isinstance(data, dict): return data

    data = dict(data)

    if name == "nx_bodies":

        items = []

        for key in list(data):

            m = re.fullmatch(r"(\d+)\|(solid|sheet)\|faces", key)

            if m: items.append({"tag": int(m[1]), "type": m[2], "faces": int(data.pop(key))})

        data["items"] = items

    if name == "nx_features":

        # Feature names are identifiers, including names such as "001".

        data["items"] = [{"index": int(key[1:]), "name": data.pop(key)}

                         for key in list(data) if re.fullmatch(r"f\d+", key)]

    if name in {"nx_bodyinfo", "nx_maxface", "nx_measure_thick"}:

        for key, count in (("bbox", 6), ("size", 3), ("normal", 3), ("center", 3)):

            value = data.get(key)

            if isinstance(value, str):

                values = [part.strip() for part in re.split(r"\s*[xX,]\s*", value)]

                if len(values) == count and all(_NUMBER.fullmatch(part) for part in values):

                    numbers = [float(part) for part in values]

                    if all(math.isfinite(number) for number in numbers): data[key] = numbers

    if "info" in data:

        info = data["info"]

        if isinstance(info, str):

            try:

                parsed = json.loads(info)

                if len(data) == 1: return parsed

                data["info"] = parsed

            except ValueError: pass

            # Decode only explicitly known bridge wire formats. User-authored

            # journal return values never enter this _legacy-only function.

            if name in {"nx_edges", "nx_faces"}:

                number = r"-?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?"

                if name == "nx_edges":

                    header = re.fullmatch(r"edges=(\d+) total=(\d+) body=(\d+) list=(.*)", info.strip())

                    pattern = re.compile(r"e(\d+):tag=(\d+),len=(" + number + r"),f=([\d|]*)")

                else:

                    header = re.fullmatch(r"faces=(\d+) body=(\d+) list=(.*)", info.strip())

                    pattern = re.compile(r"f(\d+):tag=(\d+),type=(\d+),area=(" + number + r")")

                if header:

                    listing = header.groups()[-1]

                    matches = list(pattern.finditer(listing))

                    residue = pattern.sub("", listing).strip()

                    if not residue and len(matches) == int(header[1]):

                        items = []

                        for match in matches:

                            if name == "nx_edges":

                                items.append({"index": int(match[1]), "tag": int(match[2]), "length": float(match[3]),

                                              "face_tags": [int(tag) for tag in match[4].split("|") if tag]})

                            else:

                                items.append({"index": int(match[1]), "tag": int(match[2]), "type": int(match[3]), "area": float(match[4])})

                        if all(math.isfinite(item.get("length", item.get("area"))) for item in items):

                            data.pop("info")

                            data.update(items=items, count=int(header[1]), body_tag=int(header[3] if name == "nx_edges" else header[2]))

                            if name == "nx_edges": data["total"] = int(header[2])

    return legacy_value(data)



def envelope(result, name="", elapsed_ms=None, request_id=None):

    if not isinstance(result, dict) or "ok" not in result:

        result = {"ok": True, "result": result}

    ok = bool(result["ok"])

    native = "data" in result

    data = result.get("data") if native else result.get("result")

    if not native and result.get("_legacy"): data = decode_legacy(name, data)

    meta = dict(result.get("meta") or {})

    meta.setdefault("tool", name)

    meta.setdefault("version", VERSION)

    if elapsed_ms is not None: meta["elapsed_ms"] = round(elapsed_ms, 3)

    if request_id is not None: meta["request_id"] = request_id

    error = None

    if not ok:

        error = result.get("error") or {}

        if not isinstance(error, dict): error = {"message": str(error)}

        error = dict(error)

        error.setdefault("code", "NX_TOOL_ERROR")

        error.setdefault("message", error.get("error") if isinstance(error.get("error"), str) else "NX tool failed")

        error.setdefault("hint", "核对参数与真实 tag；运行 nx_doctor 或 nx_query(kind=diagnostics) 定位原因。")

    return {"ok": ok, "data": data, "meta": meta, "error": error}



def validate(value, schema, path="arguments"):

    """Small dependency-free validator for the schema constructs used here."""

    for union in ("oneOf", "anyOf"):

        if union in schema:

            matches = 0

            for option in schema[union]:

                try: validate(value, option, path); matches += 1

                except (ValueError, TypeError): pass

            if (union == "oneOf" and matches != 1) or not matches: raise ValueError(path + " 不符合 " + union)

    kind = schema.get("type")

    types = kind if isinstance(kind, list) else [kind]

    check = {"object": isinstance(value, dict), "array": isinstance(value, list), "string": isinstance(value, str),

             "integer": isinstance(value, int) and not isinstance(value, bool),

             "number": isinstance(value, (int, float)) and not isinstance(value, bool) and math.isfinite(value),

             "boolean": isinstance(value, bool), "null": value is None, None: True}

    if not any(check.get(t, True) for t in types): raise ValueError(path + " 类型应为 " + str(kind))

    if "enum" in schema and value not in schema["enum"]: raise ValueError(path + " 不在允许范围")

    if isinstance(value, dict):

        props = schema.get("properties", {})

        missing = set(schema.get("required", [])) - value.keys()

        if missing: raise ValueError(path + " 缺少参数 " + ",".join(sorted(missing)))

        for key, child in value.items():

            if key in props: validate(child, props[key], path + "." + key)

            elif schema.get("additionalProperties") is False: raise ValueError(path + " 未知参数 " + key)

            elif isinstance(schema.get("additionalProperties"), dict): validate(child, schema["additionalProperties"], path + "." + key)

    elif isinstance(value, list):

        if not schema.get("minItems", 0) <= len(value) <= schema.get("maxItems", math.inf): raise ValueError(path + " 数组长度越界")

        for i, child in enumerate(value): validate(child, schema.get("items", {}), path + "[%d]" % i)

    elif isinstance(value, str):

        if not schema.get("minLength", 0) <= len(value) <= schema.get("maxLength", math.inf): raise ValueError(path + " 文本长度越界")

        if "pattern" in schema and not re.search(schema["pattern"], value): raise ValueError(path + " 文本格式不正确")

        if "\x00" in value: raise ValueError(path + " 包含 NUL")

    elif isinstance(value, (int, float)) and not isinstance(value, bool):

        if not schema.get("minimum", -math.inf) <= value <= schema.get("maximum", math.inf): raise ValueError(path + " 数值越界")

        if "exclusiveMinimum" in schema and value <= schema["exclusiveMinimum"]: raise ValueError(path + " 数值过小")

        if "exclusiveMaximum" in schema and value >= schema["exclusiveMaximum"]: raise ValueError(path + " 数值过大")



def tool_text(result, name="", elapsed_ms=None, request_id=None):

    body = envelope(result, name, elapsed_ms, request_id)

    return {"content": [{"type": "text", "text": json.dumps(body, ensure_ascii=False, allow_nan=False)}],

            "structuredContent": body, "isError": not body["ok"]}


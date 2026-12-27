"""Public MCP contract. Legacy bridge decoding lives only at this boundary."""
INSTRUCTIONS = """你正在使用 NX MCP（渐进披露模式）。长度和半径默认使用工作部件单位，角度默认度，先 nx_status 核对。
工具层级：当前只显示 L0 常驻工具（≤12个）。需要更多工具时先调 nx_tools_load（不带参数）查看可用域组，再按域组名加载。任意时刻内置可见工具 ≤ 20 个。
域组选路：毛坯/布尔→毛坯组；草图→草图组；拉伸旋转扫掠→扫掠组；孔凸台筋壳→细节组；阵列镜像→阵列组；直线样条投影→曲线组；建点/曲线长度/桥接曲线/修剪曲线→点与曲线组；片体缝合加厚修剪→片体组；有界平面/桥接/工作室/网格/拟合曲面→曲面建立组；片体延伸/分割/面连结/偏置面→曲面编辑组；外观圆角倒角→精修组；展开→工艺组；查询面边tag→枚举组；曲率梳/偏差/比较/测厚/轮廓显示→几何检查组；体检查/拔模分析/连续性→分析组；Journal 录制回放→Journal组；抽取/缩放/去参数→提取变换组；部件打开保存导入导出→部件组；出图→出图组；视图/坐标系定位→定位组；任务/扩展/删除/密度→会话管理组；skill 与 UF 文档检索→skill组。
建模 SOP：nx_tools_load 加载组 → 读 nx_bodies/nx_faces/nx_edges 真实 tag → 约束草图 → 主特征 → 细节 → nx_body_check + nx_draft_analysis → nx_finish_check → 用户确认后保存。
参数路（M）：毛坯/标准孔/凸台/筋/壳/拔模/阵列/镜像/展开/布尔；结果粗糙不可用时才升级代码路。
代码精修路（C）：外观轮廓/变半径圆角/G1G2曲面/非标细节。先 nx_api_search/nx_api_member 查签名，再 nx_run_journal prepare→用户确认→execute（五拍：查→写→审→跑→读回）。
受控执行：prepare 提交代码/args/permission → 向用户展示计划取得明确确认 → execute，禁止助手冒充用户 confirmed_by。失败回滚，保存单独分级。dry_run、nx_batch 写入和 nx_job 写入均被服务端拒绝。
禁止：nx_blend 外观圆角全边同半径；外观圆角/倒角/沉头孔用受控代码+EdgeBlendBuilder/ChamferBuilder/HolePackageBuilder。nx_blend all_edges=true 仅限简单粗坯显式指定。
NX 窗口可被其他应用遮挡。连接测试可显式 nx_status(focus_once=true) 唤起一次。每次写入在同一 NX 主线程同步执行、刷新、读回，返回 meta.step；汇报后 nx_step(action=ack,step_id=...) 才能继续下一步。nx_batch 已禁用，nx_job 仅只读。
全部工具返回 {ok,data,meta,error}，检查 ok 和 error.hint；遇失败先 nx_doctor 或 nx_query diagnostics，不要继续堆叠失败特征。"""
import copy
import json
import math
import re
import time

VERSION = "3.0.2"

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
api_search api_member api_pattern uf_doc query doctor finish_check tools_load tools_unload skill_search skill_status skill_accept step""".split())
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
    "confirmation": "用户确认后原样提交 prepare 返回的确认文本。", "approval_id": "prepare 返回且尚未消费的计划编号。",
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
 "nx_batch": ({"steps":[{"tool":"nx_block","arguments":{"x":0,"y":0,"z":0,"l":10,"w":20,"h":30}}]}, "服务端已禁用批量模型写入，改为前台逐步执行并读回"),
 "nx_undo": ({"steps":1}, "不能用模型Undo恢复磁盘覆盖"),
 "nx_job": ({"action":"submit","tool":"nx_query","arguments":{"kind":"diagnostics"}}, "后台仅允许只读查询，模型写入会被服务端拒绝"),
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

# ---------------------------------------------------------------------------
# 渐进披露：工具层分组定义
# ---------------------------------------------------------------------------
# L0：会话启动时默认暴露的最小工具面（≤12个）
#   只读状态、工具组管理、受控执行入口和异常诊断。
#   不放任何建模写入工具。
L0_TOOLS = {
    "nx_status",           # 连接/桥/部件状态（只读）
    "nx_doctor",           # 自检诊断（只读）
    "nx_query",            # 通用只读查询（表达式/属性/装配/特征）
    "nx_bodies",           # 枚举实体/片体（只读）
    "nx_features",         # 枚举特征（只读）
    "nx_step",             # 步骤回执与确认
    "nx_run_journal",      # 受控代码执行（prepare+确认模式）
    "nx_api_search",       # 本机 SDK FTS 检索（只读）
    "nx_api_member",       # API 成员签名（只读）
    "nx_tools_load",       # 加载工具域组（L0 管理工具）
    "nx_tools_unload",     # 卸载工具域组（L0 管理工具）
    "nx_undo",             # 撤销最后一步（恢复用）
}

# L1 域组：按意图按需加载，每组 ≤8 个工具
# 任意时刻 L0 + 加载的 L1 组合 ≤ 20 个内置工具（nx_mcp_server._tools_load 强制）
# 每个注册工具必须属于 L0 或某个域组，否则客户端永远看不到它（check_progressive_disclosure 守护）
TOOL_GROUPS = {
    "毛坯": {
        "description": "建基础实体（长方体/圆柱/环/球）及布尔操作",
        "tools": {"nx_block", "nx_cyl", "nx_ring", "nx_torus",
                  "nx_unite", "nx_subtract", "nx_boolean_intersect", "nx_move"},
    },
    "草图": {
        "description": "参数化草图建立、几何约束、尺寸驱动",
        "tools": {"nx_process_sketch_create", "nx_process_sketch_geometry",
                  "nx_process_sketch_constraint", "nx_process_sketch_dimension",
                  "nx_process_sketch_inspect", "nx_process_sketch_solve", "nx_sketch"},
    },
    "扫掠": {
        "description": "拉伸、旋转、扫掠、放样（通过曲线网格）生成实体或片体",
        "tools": {"nx_extrude", "nx_revolve", "nx_sweep", "nx_grid",
                  "nx_process_extrude_direction", "nx_process_revolve"},
    },
    "细节": {
        "description": "孔、凸台、加强筋、抽壳、拔模、螺纹等标准特征",
        "tools": {"nx_hole", "nx_boss", "nx_rib", "nx_shell",
                  "nx_shell_groups", "nx_draft", "nx_draft_groups", "nx_thread"},
    },
    "阵列": {
        "description": "线性阵列、圆周阵列、镜像、参考点阵列、变换复制阵列",
        "tools": {"nx_iset_linear", "nx_iset_circular", "nx_mirror",
                  "nx_mirrorfeat", "nx_process_pattern_feature",
                  "nx_process_mirror_body", "nx_pattern_points", "nx_array"},
    },
    "曲线": {
        "description": "直线、样条、圆弧轮廓、桥接、偏置、投影曲线",
        "tools": {"nx_line", "nx_spline", "nx_profile",
                  "nx_bridge", "nx_join", "nx_offcurve", "nx_project"},
    },
    "片体": {
        "description": "片体建立、缝合、加厚、偏置、修剪、延伸",
        "tools": {"nx_thicken", "nx_sew", "nx_sew_ex", "nx_offsetsheet",
                  "nx_patch", "nx_trim_body_ex", "nx_trim_extend_ex", "nx_trim_sheet_ex"},
    },
    "工艺": {
        "description": "钣金展开、一步成形、压死边、压筋",
        "tools": {"nx_flatpattern", "nx_onestep", "nx_unfold", "nx_hem", "nx_bead"},
    },
    "分析": {
        "description": "曲率梳、偏差、连续性、拔模分析、体检查",
        "tools": {"nx_body_check", "nx_finish_check", "nx_draft_analysis",
                  "nx_geometry_properties", "nx_minimum_distance",
                  "nx_deviation", "nx_zebra", "nx_continuity_check"},
    },
    "枚举": {
        "description": "枚举边/面/草图几何，获取真实 tag，驱动精修工具",
        "tools": {"nx_edges", "nx_faces", "nx_bodyinfo", "nx_featdetail",
                  "nx_face_evaluate", "nx_process_feature_expressions"},
    },
    "精修": {
        "description": "EdgeBlend/Chamfer/倒角/变半径圆角/匹配边等外观精修",
        "tools": {"nx_blend", "nx_chamfer", "nx_dressup",
                  "nx_blend_variable", "nx_match_edge", "nx_smooth_pole",
                  "nx_api_pattern", "nx_journal_execute"},
    },
    "部件": {
        "description": "打开/新建/保存/关闭部件、导入 STEP、导出 DWG",
        "tools": {"nx_open", "nx_new_part", "nx_save",
                  "nx_close_part", "nx_import_step", "nx_export_dwg"},
    },
    "出图": {
        "description": "建图纸、放视图、投影视图、居中",
        "tools": {"nx_drawing", "nx_baseview", "nx_viewproj", "nx_centerview"},
    },
    "点与曲线": {
        "description": "建点、曲线总长、G2 桥接曲线、可变偏置曲线、修剪曲线",
        "tools": {"nx_point", "nx_curvelength", "nx_bridge_curve_g2",
                  "nx_offset_curve_variable", "nx_trimcurve"},
    },
    "曲面建立": {
        "description": "有界平面、桥接面、工作室曲面、样式扫掠、四点面、拟合面、曲线网格、愈合面",
        "tools": {"nx_bplane", "nx_bridgesurf", "nx_studio_surface", "nx_styled_sweep",
                  "nx_four_point_surface", "nx_fit_surface", "nx_curve_mesh", "nx_healsurf"},
    },
    "曲面编辑": {
        "description": "片体延伸、片体边界、面连结、分割体、修剪体/片体、修剪延伸、偏置面",
        "tools": {"nx_extend_sheet_ex", "nx_sheet_boundaries", "nx_facejoin", "nx_split_body",
                  "nx_trimbody", "nx_trimextend", "nx_trimsheet", "nx_offsetface"},
    },
    "几何检查": {
        "description": "几何比较、曲率梳、截面偏差、最小半径、测厚、轮廓/剖面显示、最大面",
        "tools": {"nx_compare", "nx_curvature_comb", "nx_section_deviation", "nx_face_min_radius",
                  "nx_measure_thick", "nx_showoutline", "nx_showprofile", "nx_maxface"},
    },
    "Journal": {
        "description": "NX Journal 录制、暂停、停止、插入、历史与结果查询",
        "tools": {"nx_journal_record", "nx_journal_pause", "nx_journal_stop", "nx_journal_insert",
                  "nx_journal_history", "nx_journal_status", "nx_journal_result"},
    },
    "提取变换": {
        "description": "抽取曲线/片体/全部几何、缩放体、镜像特征、阵列体、移除参数",
        "tools": {"nx_extract_all", "nx_extract_chain", "nx_extract_sheet",
                  "nx_process_scale_body", "nx_process_mirror_feature",
                  "nx_process_pattern_body", "nx_process_remove_parameters"},
    },
    "定位": {
        "description": "自动定向、最大面朝向、部件定向、WCS 定向、视图适应窗口",
        "tools": {"nx_autoorient", "nx_orient_max", "nx_orient_part", "nx_wcsorient", "nx_fit"},
    },
    "会话管理": {
        "description": "批量（已禁用写入）、后台任务（仅只读）、用户扩展、重发现桥、删除特征/体、设密度",
        "tools": {"nx_batch", "nx_job", "nx_extension", "nx_rediscover",
                  "nx_del", "nx_delbody", "nx_density", "nx_locations"},
    },
    "skill": {
        "description": "Skill 库检索与验收门（draft→verified）、UF 函数文档检索",
        "tools": {"nx_skill_search", "nx_skill_status", "nx_skill_accept",
                  "nx_skill_promote", "nx_skill_deprecate", "nx_uf_doc"},
    },
}

def group_for_tool(tool_name: str) -> str | None:
    """Return the first L1 group containing *tool_name*, or None."""
    for group, info in TOOL_GROUPS.items():
        if tool_name in info["tools"]:
            return group
    return None

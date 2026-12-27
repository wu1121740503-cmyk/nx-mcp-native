# -*- coding: utf-8 -*-
"""Local NX MCP server. Resolve the active installation before using the file queue."""
import json
import os
import sys
import threading
import time

if hasattr(sys.stdin, "reconfigure"):
    sys.stdin.reconfigure(encoding="utf-8")
if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8")

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import nx_bridge_client as bridge  # noqa: E402
from nx_process_tools import PROCESS_TOOLS, DEFINITIONS as PROCESS_DEFINITIONS, call_process_tool

from nx_journal_tools import TOOLS as JOURNAL_TOOLS, DEFINITIONS as JOURNAL_DEFINITIONS, call_journal_tool
from nx_execution_tools import TOOL as EXECUTION_TOOL, call_execution_tool
from nx_api_tools import TOOLS as API_TOOLS, DEFINITIONS as API_DEFINITIONS, call_api_tool

from nx_protocol import VERSION, INSTRUCTIONS, ALIASES, L0_TOOLS, TOOL_GROUPS, decorate, envelope, tool_text, validate, readonly
import nx_runtime_tools as runtime
import nx_visibility as visibility
import nx_step_tools as steps
import nx_extension_tools as extensions
from nx_query_tools import TOOLS as QUERY_TOOLS, call_query_tool
from nx_skill_tools import TOOLS as SKILL_TOOLS, DEFINITIONS as SKILL_DEFINITIONS, call_skill_tool
from nx_parameter_help import apply_parameter_help

BASE = os.path.dirname(os.path.abspath(__file__))
LOC_CACHE = os.path.join(BASE, "nx_locations.json")


def load_locations(force_rediscover=False):
    """Prefer an explicit target when several NX releases are installed."""
    requested = os.getenv("NX_MCP_NX_BASE") or os.getenv("UGII_BASE_DIR")
    if requested:
        requested = os.path.normpath(requested.strip('"'))
    if not force_rediscover:
        try:
            with open(LOC_CACHE, encoding="utf-8") as f:
                cached = json.load(f)
            same_target = not requested or os.path.normcase(cached.get("nx_base", "")) == os.path.normcase(requested)
            workspace = os.environ.get("NX_MCP_WORKSPACE", r"C:\NX_MCP_WORKSPACE")
            if (same_target and cached.get("workspace") == workspace
                    and cached.get("server") == os.path.abspath(__file__)
                    and os.path.isfile(cached.get("nx_exe", ""))):
                return cached
        except (OSError, ValueError, TypeError, AttributeError):
            pass
    loc = {
        "nx_exe": "", "nx_base": "", "startup_dll": "", "template": "",
        "bridge_dll": os.path.join(BASE, "NxStep.dll"),
        "queue": os.path.join(bridge.BASE, "queue"),
        "server": os.path.join(BASE, "nx_mcp_server.py"),
        "workspace": os.environ.get("NX_MCP_WORKSPACE", r"C:\NX_MCP_WORKSPACE"),
        "source": "unknown",
    }
    base = ""
    if requested and os.path.isfile(os.path.join(requested, "NXBIN", "ugraf.exe")):
        base = requested
        loc["source"] = "env:NX_MCP_NX_BASE" if os.getenv("NX_MCP_NX_BASE") else "env:UGII_BASE_DIR"
    # ② 注册表
    if not base and not requested:
        try:
            import winreg
            root = winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,
                                  r"SOFTWARE\Unigraphics Solutions\Installed Applications")
            i, best = 0, None
            while True:
                try:
                    name, value, _ = winreg.EnumValue(root, i)
                    exe = value if isinstance(value, str) else ""
                    if "ugraf" in exe.lower():
                        ver = "".join(ch for ch in name if ch.isdigit()) or "0"
                        cand = (int(ver[:4] or 0), exe)
                        if best is None or cand[0] > best[0]:
                            best = cand
                    i += 1
                except OSError:
                    break
            if best and os.path.exists(best[1]):
                base = os.path.dirname(os.path.dirname(best[1]))
                loc["nx_exe"] = best[1]
                loc["source"] = "registry"
        except Exception:
            pass
    # ③ 常见目录扫描
    if not base and not requested:
        for cand in (r"D:\Program Files\Siemens", r"C:\Program Files\Siemens"):
            if not os.path.isdir(cand):
                continue
            best = ""
            for d in os.listdir(cand):
                full = os.path.join(cand, d)
                if os.path.exists(os.path.join(full, "NXBIN", "ugraf.exe")) and d > best:
                    best = full
            if best:
                base = best
                loc["source"] = "dir-scan"
                break
    if base:
        loc["nx_base"] = base
        exe = os.path.join(base, "NXBIN", "ugraf.exe")
        loc["nx_exe"] = exe
        dll = os.path.join(base, "UGII", "startup", "NxMcpBridge.dll")
        loc["startup_dll"] = dll
        tpl = os.path.join(base, "UGII", "templates", "model-plain-1-mm-template.prt")
        loc["template"] = tpl
    import time
    loc["saved_at"] = time.strftime("%Y-%m-%d %H:%M:%S")
    try:
        import tempfile
        with tempfile.NamedTemporaryFile(dir=BASE, delete=False, encoding="utf-8", mode="w") as f:
            json.dump(loc, f, ensure_ascii=False, indent=1)
        os.replace(f.name, LOC_CACHE)
    except Exception:
        pass
    return loc


# 启动即固化位置：有缓存读缓存，没缓存探测一次写缓存
LOCATIONS = load_locations()


def log(*a):
    try:
        sys.stderr.write("[nx-mcp] " + " ".join(str(x) for x in a) + "\n")
        sys.stderr.flush()
    except Exception:
        pass


TOOLS = [
    {
        "name": "nx_status",
        "description": "检查 NX 的连接、桥类型和工作部件，同时显示 Python 服务的安装路径缓存。Check connection, bridge, work part and cached locations.",
        "inputSchema": {"type": "object", "properties": {
            "focus_once": {"type": "boolean", "default": False,
                           "description": "显式连接测试时唤起 NX 一次并解除遗留置顶；日常写调用保持桌面焦点。"}}},
    },
    {
        "name": "nx_locations",
        "description": "查看固化的位置缓存（首次探测后固定）：NX exe/安装目录/startup 桥 DLL/模板/桥队列/工作区路径。日常直接用，不重新探测。",
        "inputSchema": {"type": "object", "properties": {}},
    },
    {
        "name": "nx_rediscover",
        "description": "【仅用户明确要求重新找位置时调用】丢弃位置缓存，按 环境变量→注册表→目录扫描 四层重新探测 NX 安装路径并写回 nx_locations.json。",
        "inputSchema": {"type": "object", "properties": {}},
    },
    {
        "name": "nx_block",
        "description": "在 NX 里建一个长方体（mm）：origin=(x,y,z) 为最小角点，l/w/h 为长宽高。每建一块视图会自动适应，界面可见。",
        "inputSchema": {
            "type": "object",
            "properties": {
                "x": {"type": "number"}, "y": {"type": "number"}, "z": {"type": "number"},
                "l": {"type": "number"}, "w": {"type": "number"}, "h": {"type": "number"},
                "name": {"type": "string"},
            },
            "required": ["x", "y", "z", "l", "w", "h"],
        },
    },
    {
        "name": "nx_cyl",
        "description": "建圆柱（mm）：起点 x/y/z、方向 dx/dy/dz、直径 dia、长度 len。车架管、轮轴、车把握把都用它。",
        "inputSchema": {"type": "object", "properties": {"x": {"type": "number"}, "y": {"type": "number"}, "z": {"type": "number"}, "dx": {"type": "number"}, "dy": {"type": "number"}, "dz": {"type": "number"}, "dia": {"type": "number"}, "len": {"type": "number"}, "name": {"type": "string"}}, "required": ["x", "y", "z", "dia", "len"]},
    },
    {
        "name": "nx_ring",
        "description": "建空心圆环（外盘减内盘）：起点、方向、外径 dia、内径 inner、厚度 w。轮胎、牙盘用它。",
        "inputSchema": {"type": "object", "properties": {"x": {"type": "number"}, "y": {"type": "number"}, "z": {"type": "number"}, "dx": {"type": "number"}, "dy": {"type": "number"}, "dz": {"type": "number"}, "dia": {"type": "number"}, "inner": {"type": "number"}, "w": {"type": "number"}, "name": {"type": "string"}}, "required": ["x", "y", "z", "dia", "inner", "w"]},
    },
    {
        "name": "nx_del",
        "description": "按特征名删除（在原模型上改的时候用）。",
        "inputSchema": {"type": "object", "properties": {"name": {"type": "string"}}, "required": ["name"]},
    },
    {
        "name": "nx_open",
        "description": "打开已有部件（不重启 NX）。path 绝对路径。",
        "inputSchema": {"type": "object", "properties": {"path": {"type": "string"}}, "required": ["path"]},
    },
    {
        "name": "nx_new_part",
        "description": "新建部件（拷 mm 模板）并打开，不重启 NX。",
        "inputSchema": {"type": "object", "properties": {"path": {"type": "string"}}, "required": ["path"]},
    },
    {
        "name": "nx_features",
        "description": "列出当前部件的建模特征（确认上一步生效）。",
        "inputSchema": {"type": "object", "properties": {}},
    },
    {
        "name": "nx_fit",
        "description": "视图适应窗口。",
        "inputSchema": {"type": "object", "properties": {}},
    },
    {
        "name": "nx_save",
        "description": "保存当前部件。",
        "inputSchema": {"type": "object", "properties": {}},
    },
    # ---- 基础曲线/草图 ----
    {
        "name": "nx_line",
        "description": "画独立直线（可作拉伸/扫掠截面）：两端点 x1,y1,z1 → x2,y2,z2。",
        "inputSchema": {"type": "object", "properties": {"x1": {"type": "number"}, "y1": {"type": "number"}, "z1": {"type": "number"}, "x2": {"type": "number"}, "y2": {"type": "number"}, "z2": {"type": "number"}, "name": {"type": "string"}}, "required": ["x1", "y1", "z1", "x2", "y2", "z2"]},
    },
    {
        "name": "nx_spline",
        "description": "艺术样条（过点）：pts=\"x,y,z;x,y,z;...\"，deg 阶数默认 3。",
        "inputSchema": {"type": "object", "properties": {"pts": {"type": "string"}, "deg": {"type": "number"}, "name": {"type": "string"}}, "required": ["pts"]},
    },
    {
        "name": "nx_point",
        "description": "创建点对象：x/y/z 坐标。",
        "inputSchema": {"type": "object", "properties": {"x": {"type": "number"}, "y": {"type": "number"}, "z": {"type": "number"}, "name": {"type": "string"}}, "required": ["x", "y", "z"]},
    },
    {
        "name": "nx_sketch",
        "description": "新建草图（默认 XY 平面，指定原点 x/y/z 与可选 X 轴方向 xx/xy/xz）。建空草图，配合 line 加几何。",
        "inputSchema": {"type": "object", "properties": {"x": {"type": "number"}, "y": {"type": "number"}, "z": {"type": "number"}, "xx": {"type": "number"}, "xy": {"type": "number"}, "xz": {"type": "number"}, "name": {"type": "string"}}, "required": []},
    },
    {
        "name": "nx_offcurve",
        "description": "偏置曲线：src 源曲线特征名，dist 偏置距离。",
        "inputSchema": {"type": "object", "properties": {"src": {"type": "string"}, "dist": {"type": "number"}, "name": {"type": "string"}}, "required": ["src"]},
    },
    {
        "name": "nx_bridge",
        "description": "桥接曲线：c1/c2 两条曲线特征名。",
        "inputSchema": {"type": "object", "properties": {"c1": {"type": "string"}, "c2": {"type": "string"}, "name": {"type": "string"}}, "required": ["c1", "c2"]},
    },
    {
        "name": "nx_join",
        "description": "连结曲线：curves=逗号分隔曲线名，连成一条样条。",
        "inputSchema": {"type": "object", "properties": {"curves": {"type": "string"}, "name": {"type": "string"}}, "required": ["curves"]},
    },
    {
        "name": "nx_project",
        "description": "投影曲线：curves=曲线名列表，face=目标面所在特征名，dx/dy/dz 投影方向。",
        "inputSchema": {"type": "object", "properties": {"curves": {"type": "string"}, "face": {"type": "string"}, "dx": {"type": "number"}, "dy": {"type": "number"}, "dz": {"type": "number"}, "name": {"type": "string"}}, "required": ["curves", "face"]},
    },
    {
        "name": "nx_trimcurve",
        "description": "修剪曲线：curve 被修剪曲线，bound 边界对象名，x/y/z 参考点，ext 1=延伸 0=修剪。",
        "inputSchema": {"type": "object", "properties": {"curve": {"type": "string"}, "bound": {"type": "string"}, "x": {"type": "number"}, "y": {"type": "number"}, "z": {"type": "number"}, "ext": {"type": "number"}}, "required": ["curve", "bound"]},
    },
    {
        "name": "nx_curvelength",
        "description": "曲线长度（编辑弧长）：curve 曲线名，len 目标长度，method 1=增量 2=总长，loc 1=起点端 2=终点端，shape 0=自然 1=线性 2=圆。",
        "inputSchema": {"type": "object", "properties": {"curve": {"type": "string"}, "len": {"type": "number"}, "method": {"type": "number"}, "loc": {"type": "number"}, "shape": {"type": "number"}}, "required": ["curve", "len"]},
    },
    # ---- 成型特征 ----
    {
        "name": "nx_profile",
        "description": "轮廓拉伸：在 y=y0 的 XZ 平面给点串 pts=\"x,z;x,z;...\" 闭合，沿 +Y 拉厚 t。",
        "inputSchema": {"type": "object", "properties": {"y0": {"type": "number"}, "t": {"type": "number"}, "pts": {"type": "string"}, "name": {"type": "string"}}, "required": ["pts", "t"]},
    },
    {
        "name": "nx_revolve",
        "description": "回转 360°：绕 +Y 轴，轴心 cx/cz，profile=\"r,y;r,y;...\"（半径,轴向位置）闭合轮廓。",
        "inputSchema": {"type": "object", "properties": {"cx": {"type": "number"}, "cz": {"type": "number"}, "profile": {"type": "string"}, "name": {"type": "string"}}, "required": ["profile"]},
    },
    {
        "name": "nx_hole",
        "description": "简单孔：位置 x/y/z，方向 dx/dy/dz（默认 -Y），直径 dia，深度 depth，刀尖角 angle。",
        "inputSchema": {"type": "object", "properties": {"x": {"type": "number"}, "y": {"type": "number"}, "z": {"type": "number"}, "dx": {"type": "number"}, "dy": {"type": "number"}, "dz": {"type": "number"}, "dia": {"type": "number"}, "depth": {"type": "number"}, "angle": {"type": "number"}, "name": {"type": "string"}}, "required": ["x", "y", "z", "dia", "depth"]},
    },
    {
        "name": "nx_sweep",
        "description": "扫掠：guide=引导线特征名，section=截面特征名，solid 1=实体 0=片体。",
        "inputSchema": {"type": "object", "properties": {"guide": {"type": "string"}, "section": {"type": "string"}, "solid": {"type": "number"}, "name": {"type": "string"}}, "required": ["guide", "section"]},
    },
    {
        "name": "nx_torus",
        "description": "圆环管（轮胎）：轮心 cx/cz 绕 +Y，路径半径 R，管径 dia。",
        "inputSchema": {"type": "object", "properties": {"cx": {"type": "number"}, "cz": {"type": "number"}, "R": {"type": "number"}, "dia": {"type": "number"}, "y": {"type": "number"}, "name": {"type": "string"}}, "required": ["R", "dia"]},
    },
    # ---- 特征操作 ----
    {
        "name": "nx_blend",
        "description": "边倒圆：对 name 特征的实体所有边倒圆，r 半径。",
        "inputSchema": {"type": "object", "properties": {"name": {"type": "string"}, "r": {"type": "number"}}, "required": ["name", "r"]},
    },
    {
        "name": "nx_chamfer",
        "description": "倒斜角：edges=特征名列表（取其体全部边），o1 偏置，o2 第二偏置（sub=2 双偏置时用），sub 1=单偏置 2=双偏置。",
        "inputSchema": {"type": "object", "properties": {"edges": {"type": "string"}, "o1": {"type": "number"}, "o2": {"type": "number"}, "sub": {"type": "number"}}, "required": ["edges"]},
    },
    {
        "name": "nx_unite",
        "description": "合并（布尔加）：names=逗号分隔特征名列表，全部并成一个体。",
        "inputSchema": {"type": "object", "properties": {"names": {"type": "string"}}, "required": ["names"]},
    },
    {
        "name": "nx_trimbody",
        "description": "修剪体：target 目标特征名，tool 工具体特征名（取其中间面），keep 1/0 保留方向。",
        "inputSchema": {"type": "object", "properties": {"target": {"type": "string"}, "tool": {"type": "string"}, "keep": {"type": "number"}, "name": {"type": "string"}}, "required": ["target", "tool"]},
    },
    {
        "name": "nx_shell",
        "description": "抽壳：face=特征名（取其第一个面开口），t 壁厚。",
        "inputSchema": {"type": "object", "properties": {"face": {"type": "string"}, "t": {"type": "number"}, "name": {"type": "string"}}, "required": ["face", "t"]},
    },
    {
        "name": "nx_offsetface",
        "description": "偏置（面）：face 特征名，faceidx 面序号，offset 距离（正=外侧）。",
        "inputSchema": {"type": "object", "properties": {"face": {"type": "string"}, "faceidx": {"type": "number"}, "offset": {"type": "number"}, "name": {"type": "string"}}, "required": ["face", "offset"]},
    },
    {
        "name": "nx_draft",
        "description": "拔模：face 特征名 + faceidx 面序号，拔模参考点 x/y/z，方向 dx/dy/dz，angle 角度。",
        "inputSchema": {"type": "object", "properties": {"face": {"type": "string"}, "ref": {"type": "string"}, "faceidx": {"type": "number"}, "x": {"type": "number"}, "y": {"type": "number"}, "z": {"type": "number"}, "dx": {"type": "number"}, "dy": {"type": "number"}, "dz": {"type": "number"}, "angle": {"type": "number"}, "name": {"type": "string"}}, "required": ["face", "ref", "angle"]},
    },
    {
        "name": "nx_mirror",
        "description": "镜像体：src 特征名，镜像平面过点 px/py/pz、法向 dx/dy/dz。",
        "inputSchema": {"type": "object", "properties": {"src": {"type": "string"}, "px": {"type": "number"}, "py": {"type": "number"}, "pz": {"type": "number"}, "dx": {"type": "number"}, "dy": {"type": "number"}, "dz": {"type": "number"}, "name": {"type": "string"}}, "required": ["src"]},
    },
    {
        "name": "nx_mirrorfeat",
        "description": "镜像特征：srcs=逗号分隔特征名，镜像平面过点 px/py/pz、法向 dx/dy/dz。",
        "inputSchema": {"type": "object", "properties": {"srcs": {"type": "string"}, "px": {"type": "number"}, "py": {"type": "number"}, "pz": {"type": "number"}, "dx": {"type": "number"}, "dy": {"type": "number"}, "dz": {"type": "number"}, "name": {"type": "string"}}, "required": ["srcs"]},
    },
    {
        "name": "nx_iset",
        "description": "阵列特征（线性实例化）：src 源特征名，nx/ny X/Y 向数量，dx/dy X/Y 向间距。",
        "inputSchema": {"type": "object", "properties": {"src": {"type": "string"}, "nx": {"type": "number"}, "ny": {"type": "number"}, "dx": {"type": "number"}, "dy": {"type": "number"}, "name": {"type": "string"}}, "required": ["src"]},
    },
    {
        "name": "nx_array",
        "description": "阵列（变换复制体）：src 特征名，n 数量，dx/dy/dz 方向，offset 步距。",
        "inputSchema": {"type": "object", "properties": {"src": {"type": "string"}, "n": {"type": "number"}, "dx": {"type": "number"}, "dy": {"type": "number"}, "dz": {"type": "number"}, "offset": {"type": "number"}, "name": {"type": "string"}}, "required": ["src", "n"]},
    },
    {
        "name": "nx_compare",
        "description": "比较体：a/b 两个特征名，返回 equivalent 1/0。",
        "inputSchema": {"type": "object", "properties": {"a": {"type": "string"}, "b": {"type": "string"}}, "required": ["a", "b"]},
    },
    # ---- 曲面 ----
    {
        "name": "nx_bplane",
        "description": "有界平面：curves=逗号分隔闭合共面曲线名 → 平面片体。",
        "inputSchema": {"type": "object", "properties": {"curves": {"type": "string"}, "name": {"type": "string"}}, "required": ["curves"]},
    },
    {
        "name": "nx_grid",
        "description": "通过曲线网格：sections=逗号分隔截面线名（≥2），spine 脊线可空，solid 1=实体 0=片体。",
        "inputSchema": {"type": "object", "properties": {"sections": {"type": "string"}, "spine": {"type": "string"}, "deg": {"type": "number"}, "solid": {"type": "number"}, "name": {"type": "string"}}, "required": ["sections"]},
    },
    {
        "name": "nx_bridgesurf",
        "description": "桥接曲面：f1/f2 两个特征名（各取第一个面），cont 1=相切 2=曲率。",
        "inputSchema": {"type": "object", "properties": {"f1": {"type": "string"}, "f2": {"type": "string"}, "cont": {"type": "number"}, "name": {"type": "string"}}, "required": ["f1", "f2"]},
    },
    {
        "name": "nx_trimsheet",
        "description": "修剪片体：sheet 片体特征名，curves=逗号分隔边界曲线名，dx/dy/dz 投影方向。",
        "inputSchema": {"type": "object", "properties": {"sheet": {"type": "string"}, "curves": {"type": "string"}, "dx": {"type": "number"}, "dy": {"type": "number"}, "dz": {"type": "number"}, "name": {"type": "string"}}, "required": ["sheet", "curves"]},
    },
    {
        "name": "nx_patch",
        "description": "修补开口/补片体：target 实体特征名，tool 片体特征名，reverse 0/1。",
        "inputSchema": {"type": "object", "properties": {"target": {"type": "string"}, "tool": {"type": "string"}, "reverse": {"type": "number"}, "name": {"type": "string"}}, "required": ["target", "tool"]},
    },
    {
        "name": "nx_sew",
        "description": "缝合：a/b 两个片体特征名。",
        "inputSchema": {"type": "object", "properties": {"a": {"type": "string"}, "b": {"type": "string"}}, "required": ["a", "b"]},
    },
    {
        "name": "nx_thicken",
        "description": "加厚：sheet 片体特征名，t1/t2 双向厚度。",
        "inputSchema": {"type": "object", "properties": {"sheet": {"type": "string"}, "t1": {"type": "number"}, "t2": {"type": "number"}, "name": {"type": "string"}}, "required": ["sheet"]},
    },
    {
        "name": "nx_healsurf",
        "description": "修复曲面：body 片体特征名。",
        "inputSchema": {"type": "object", "properties": {"body": {"type": "string"}}, "required": ["body"]},
    },
    {
        "name": "nx_facejoin",
        "description": "连结面（原有）：body 特征名，faceidx/faceidx2 两个面序号，opt 1=片体 2=实体。",
        "inputSchema": {"type": "object", "properties": {"body": {"type": "string"}, "faceidx": {"type": "number"}, "faceidx2": {"type": "number"}, "opt": {"type": "number"}}, "required": ["body"]},
    },
    {
        "name": "nx_trimextend",
        "description": "修剪和延伸：target/tool 特征名+faceidx/toolidx 取面，extend 延伸距离，keep 1=保留 0=移除。",
        "inputSchema": {"type": "object", "properties": {"target": {"type": "string"}, "faceidx": {"type": "number"}, "tool": {"type": "string"}, "toolidx": {"type": "number"}, "extend": {"type": "number"}, "keep": {"type": "number"}, "name": {"type": "string"}}, "required": ["target", "tool"]},
    },
    {
        "name": "nx_flatpattern",
        "description": "预留钣金展开入口，当前返回 NOT_SUPPORTED。片体一步式成型分析可用 nx_onestep。",
        "inputSchema": {"type": "object", "properties": {"body": {"type": "string"}, "faceidx": {"type": "number"}}, "required": ["body"]},
    },
    {
        "name": "nx_onestep",
        "description": "分析可成型性-一步式（NXOpen BodyDes::OnestepUnform）：body 实体/片体名，thick 料厚(mm)，process 0=整体展开 1=中间展开，surface middle/outer/inner=输入面类型，fixbase 必传 1（约束基准面全部边线+孔线，默认 0 展开会整体漂移）。产出物只有展开轮廓线，片体最终清场删除。求解耗时可能超过 1 分钟，超时后特征仍会在后台完成。",
        "inputSchema": {"type": "object", "properties": {"body": {"type": "string"}, "thick": {"type": "number"}, "process": {"type": "number"}, "surface": {"type": "string"}, "object": {"type": "number"}, "fixbase": {"type": "number"}}, "required": ["body"]},
    },
    {
        "name": "nx_featdetail",
        "description": "列当前部件所有特征的：tag、NX 特征类型字符串（如 EXTRACT / OFFSET_SURF / ONESTEP_UNFORM）、名字。用于看清楚别人做了哪些特征。",
        "inputSchema": {"type": "object", "properties": {}},
    },
    {
        "name": "nx_extract_all",
        "description": "抽取几何特征-面（自动挑外表面，法向朝外）：body 实体名，all 1=抽全部面（默认只抽外表面），会缝合为一张片体并用 name 命名。",
        "inputSchema": {"type": "object", "properties": {"body": {"type": "string"}, "all": {"type": "number"}, "name": {"type": "string"}}, "required": ["body"]},
    },
    {
        "name": "nx_extract_chain",
        "description": "抽取面（一次成片）：body 实体名，自动识别外表面后交给 NXOpen ExtractFaceBuilder，生成【一个】抽取面特征（而不是每个面一个）。mode 0=按面列表，1=第一个面作种子相切扩展；angle 相切角容差(度)。",
        "inputSchema": {"type": "object", "properties": {"body": {"type": "string"}, "mode": {"type": "number"}, "angle": {"type": "number"}}, "required": ["body"]},
    },
    {
        "name": "nx_showoutline",
        "description": "单独显示轮廓：把部件内所有曲线/样条移到指定图层并强制显示（默认 200 层），同时设颜色（默认 186=青色，-1=不改）和线宽（默认 1=One 细线，-1=不改）。手册要求展开轮廓必须 186 色+One 宽，导 DWG 前必备。",
        "inputSchema": {"type": "object", "properties": {"layer": {"type": "number"}, "color": {"type": "number"}, "width": {"type": "number"}}, "required": []},
    },
    {
        "name": "nx_showprofile",
        "description": "显示一步式的展开轮廓（NXOpen DisplayProfile，等价界面“显示模型边界”）：feature 为一步式特征 tag，不传则取最后一个。",
        "inputSchema": {"type": "object", "properties": {"feature": {"type": "number"}}, "required": []},
    },
    {
        "name": "nx_wcsorient",
        "description": "WCS 定位（原生，不依赖外挂）：x/y/z 为原点，m0..m8 为 3x3 姿态矩阵（行优先，默认单位矩阵=绝对坐标系）。抽取面之前调用，保证脱模方向 Z+ 正确。",
        "inputSchema": {"type": "object", "properties": {"x": {"type": "number"}, "y": {"type": "number"}, "z": {"type": "number"}, "m0": {"type": "number"}, "m1": {"type": "number"}, "m2": {"type": "number"}, "m3": {"type": "number"}, "m4": {"type": "number"}, "m5": {"type": "number"}, "m6": {"type": "number"}, "m7": {"type": "number"}, "m8": {"type": "number"}}, "required": []},
    },
    {
        "name": "nx_autoorient",
        "description": "只读判向（不旋转实体！）：顶点 PCA 求顶点云最薄方向并摆正 WCS。仅用于诊断对照；摆正零件用 nx_orient_max（最大平面法向→Z）。",
        "inputSchema": {"type": "object", "properties": {"body": {"type": "string"}}, "required": ["body"]},
    },
    {
        "name": "nx_import_step",
        "description": "导入 STEP 文件（newpart=1 导到新部件，0 导到当前工作部件）。路径支持中文。",
        "inputSchema": {"type": "object", "properties": {"path": {"type": "string"}, "newpart": {"type": "number"}}, "required": ["path"]},
    },
    {
        "name": "nx_measure_thick",
        "description": "测零件厚度（薄板近似 t=2V/A，质量属性法），返回 volume/area/thickness_est。",
        "inputSchema": {"type": "object", "properties": {"body": {"type": "string"}}, "required": ["body"]},
    },
    {
        "name": "nx_orient_part",
        "description": "PCA 诊断对照（不用于摆正！）：顶点 PCA 求「最薄方向」并旋转实体对齐。斜弯件该方向≠最大平面法向（实测差 5°），摆正一律用 nx_orient_max。",
        "inputSchema": {"type": "object", "properties": {"body": {"type": "string"}}, "required": ["body"]},
    },
    {
        "name": "nx_orient_max",
        "description": "摆正零件（开局首选，唯一方法）：找面积最大的面（不限平面）→ 取该面 UV 最中心处法向 → 绕面中心旋转实体使其 = +Z → WCS 归绝对。body 为实体名或 tag。做完全用 nx_maxface 复测验证（应返回 nx=(0,0,1) 且 center 不变）。",
        "inputSchema": {"type": "object", "properties": {"body": {"type": "string"}}, "required": ["body"]},
    },
    {
        "name": "nx_maxface",
        "description": "只读查询：返回实体中面积最大面（不限平面）的 UV 中心法向 nx、面中心 center、面积 area、面类型 ftype（22=平面）、平面数/总面数。用于摆正前判向和摆正后复测验证。",
        "inputSchema": {"type": "object", "properties": {"body": {"type": "string"}}, "required": ["body"]},
    },
    {
        "name": "nx_close_part",
        "description": "保存并关闭当前部件（不退出 NX），用于连续处理多个件。",
        "inputSchema": {"type": "object", "properties": {}, "required": []},
    },
    {
        "name": "nx_subtract",
        "description": "布尔减：target 实体减去 tools（逗号分隔多个）。用于刀口孔、让位孔、安装孔、卸料腔。",
        "inputSchema": {"type": "object", "properties": {"target": {"type": "string"}, "tools": {"type": "string"}}, "required": ["target", "tools"]},
    },
    {
        "name": "nx_bodies",
        "description": "列出部件内全部实体/片体：返回 tag|solid/sheet|faces。",
        "inputSchema": {"type": "object", "properties": {}, "required": []},
    },
    {
        "name": "nx_bodyinfo",
        "description": "单个实体信息：包络六值、尺寸、体积、面积、面数、钢重估算。body 传 tag 或名字。",
        "inputSchema": {"type": "object", "properties": {"body": {"type": "string"}}, "required": ["body"]},
    },
    {
        "name": "nx_delbody",
        "description": "删除实体（清占位体）。body 传 tag 或名字。",
        "inputSchema": {"type": "object", "properties": {"body": {"type": "string"}}, "required": ["body"]},
    },
    {
        "name": "nx_density",
        "description": "净重：体积×密度。rho 默认 7.85（钢），铝 2.7。返回体积、克重、千克。",
        "inputSchema": {"type": "object", "properties": {"body": {"type": "string"}, "rho": {"type": "number"}}, "required": ["body"]},
    },
    {
        "name": "nx_move",
        "description": "移动/复制实体：names 逗号分隔；mode=move|copy；平移给 dx/dy/dz，旋转给 axis=x|y|z + angle(度)。",
        "inputSchema": {"type": "object", "properties": {"names": {"type": "string"}, "mode": {"type": "string"}, "dx": {"type": "number"}, "dy": {"type": "number"}, "dz": {"type": "number"}, "axis": {"type": "string"}, "angle": {"type": "number"}}, "required": ["names"]},
    },
    {
        "name": "nx_extrude",
        "description": "拉伸成体：names=片体/特征(tag)，dir=x/y/z，start+length，taper=拔模角(度)，sign=0新建/1加/2减/3交。自动只取片体的外轮廓闭环并排好序；平面闭合轮廓出实体，曲面（穹面）闭合轮廓只能出片体带（几何限制）。做凸模、镶块、刀口毛坯。",
        "inputSchema": {"type": "object", "properties": {"names": {"type": "string"}, "dir": {"type": "string"}, "start": {"type": "number"}, "length": {"type": "number"}, "taper": {"type": "number"}, "sign": {"type": "number"}}, "required": ["names"]},
    },
    {
        "name": "nx_mirror_body",
        "description": "镜像体：过点(px,py,pz)+法向(nx,ny,nz)建固定基准面并镜像。对称件做半边再镜像。",
        "inputSchema": {"type": "object", "properties": {"body": {"type": "string"}, "px": {"type": "number"}, "py": {"type": "number"}, "pz": {"type": "number"}, "nx": {"type": "number"}, "ny": {"type": "number"}, "nz": {"type": "number"}}, "required": ["body"]},
    },
    {
        "name": "nx_iset_linear",
        "description": "线性阵列：nx×dx + ny×dy 阵列一组特征（names=特征名/多个）。孔阵列/镶块排布。",
        "inputSchema": {"type": "object", "properties": {"names": {"type": "string"}, "nx": {"type": "number"}, "dx": {"type": "number"}, "ny": {"type": "number"}, "dy": {"type": "number"}}, "required": ["names"]},
    },
    {
        "name": "nx_iset_circular",
        "description": "圆周阵列：绕 point(px,py,pz)+axis(x/y/z)，num 个、angle 度间隔。法兰孔/散热孔。",
        "inputSchema": {"type": "object", "properties": {"names": {"type": "string"}, "num": {"type": "number"}, "angle": {"type": "number"}, "px": {"type": "number"}, "py": {"type": "number"}, "pz": {"type": "number"}, "axis": {"type": "string"}}, "required": ["names"]},
    },
    {
        "name": "nx_offsetsheet",
        "description": "偏置曲面（整个片体的体的面）：sheet 片体名/tag，dist 偏置距离(mm，取料厚一半)，reverse 1=反向（抽外表面时往内偏，默认1）。",
        "inputSchema": {"type": "object", "properties": {"sheet": {"type": "string"}, "dist": {"type": "number"}, "reverse": {"type": "number"}, "name": {"type": "string"}}, "required": ["sheet", "dist"]},
    },
    {
        "name": "nx_drawing",
        "description": "建图纸页：name 图纸名，width/height 尺寸mm（默认 A3 420×297），scnum/scden 比例（1/1），first 1=第一角投影 0=第三角。",
        "inputSchema": {"type": "object", "properties": {"name": {"type": "string"}, "width": {"type": "number"}, "height": {"type": "number"}, "scnum": {"type": "number"}, "scden": {"type": "number"}, "first": {"type": "number"}}, "required": []},
    },
    {
        "name": "nx_baseview",
        "description": "放基本视图（俯视图）：sheet 图纸tag（nx_drawing 返回的 sheet tag），x/y 图纸放置坐标mm，scale 视图比例（默认1）。基本视图是其它视图的父视图。",
        "inputSchema": {"type": "object", "properties": {"sheet": {"type": "number"}, "x": {"type": "number"}, "y": {"type": "number"}, "scale": {"type": "number"}}, "required": ["sheet"]},
    },
    {
        "name": "nx_viewproj",
        "description": "投影视图：base 父视图tag（nx_baseview 返回），x/y 放置坐标，dir 0=仰 1=右视 2=俯 3=左视（相对父视图方位）。默认1=右视图。样式继承用户默认设置（与基本视图一致）。",
        "inputSchema": {"type": "object", "properties": {"base": {"type": "number"}, "x": {"type": "number"}, "y": {"type": "number"}, "dir": {"type": "number"}}, "required": ["base"]},
    },
    {
        "name": "nx_centerview",
        "description": "视图居中：把图纸上的视图移到图纸正中央（自动算视图边界与图纸尺寸的偏移）。view 传视图 tag，传 0 = 取当前图纸第一个视图。放完基本视图/投影视图后调它一次即居中。",
        "inputSchema": {"type": "object", "properties": {"view": {"type": "number"}}, "required": []},
    },
    {
        "name": "nx_export_dwg",
        "description": "导出 DWG/DXF：input 源 prt 文件全路径，output 输出全路径（后缀决定也无妨，fmt 才是准），names 图纸名列表（如 \"Sheet 1\"，空=当前图纸），fmt 0=DXF 1=DWG。导图纸的曲线/标注/结构。",
        "inputSchema": {"type": "object", "properties": {"input": {"type": "string"}, "output": {"type": "string"}, "names": {"type": "string"}, "fmt": {"type": "number"}}, "required": ["input", "output"]},
    },
    # ================= A 级曲面检测闭环（P0） =================
    {
        "name": "nx_curvature_comb",
        "description": "【P0 曲线曲率梳】沿曲线采样算曲率并在 210 层画出梳形线，同时回传数值：minRadius(mm)、maxCurv(1/mm)、peaks 波峰数、inflections 低曲率点（拐点候选）数、length、firstLow 坐标。骨架线光顺的唯一量化依据。curve 传曲线名或 tag；samples 采样数（默认64）；comb=0 只算不画；scale 梳齿缩放（0=自动）。",
        "inputSchema": {"type": "object", "properties": {"curve": {"type": "string"}, "samples": {"type": "number"}, "comb": {"type": "number"}, "scale": {"type": "number"}}, "required": ["curve"]},
    },
    {
        "name": "nx_zebra",
        "description": "【P0 斑马线/反射分析】在面上生成反射条纹（NXOpen ReflectionAnalysisBuilder1），肉眼判 G2 有无断点、G3 过渡是否柔和。body 传实体/片体名（取全部面）或 faces 传逗号分隔面 tag。lines 0-4 条纹密度，thickness 0-2 线宽，orientation 0-2 方向。只出显示对象，不改几何。",
        "inputSchema": {"type": "object", "properties": {"body": {"type": "string"}, "faces": {"type": "string"}, "lines": {"type": "number"}, "thickness": {"type": "number"}, "orientation": {"type": "number"}}, "required": []},
    },
    {
        "name": "nx_continuity_check",
        "description": "【P0 边缘连续性检查】沿公共边采样，实测 G0(mm 位置差) / G1(deg 法向夹角) / G2(1/mm 跨边法曲率差)，回传 max 与 avg、超差最差点坐标，并建 SurfaceContinuityAnalysis 显示对象。edge 传边 tag；face1/face2 可省略（自动取该边两个邻面）；samples 采样数（默认32）。G2 为底线时看 G2max 是否 <0.002 量级。",
        "inputSchema": {"type": "object", "properties": {"edge": {"type": "string"}, "face1": {"type": "string"}, "face2": {"type": "string"}, "samples": {"type": "number"}}, "required": ["edge"]},
    },
    {
        "name": "nx_deviation",
        "description": "【P0 偏差分析】目标面网格采样后逐点算到参照对象的最小距离，回传 max/avg/rms/min(mm)、超差点数 over、是否 pass、最差点坐标，并建 DeviationGauge 显示对象。target 传实体/片体名（取全部面）或 tfaces 传面 tag 列表；ref 传参照实体/片体/面。samples 总采样点数（默认200），tol 公差（默认0.05mm，A级常用0.02-0.05）。",
        "inputSchema": {"type": "object", "properties": {"target": {"type": "string"}, "tfaces": {"type": "string"}, "ref": {"type": "string"}, "samples": {"type": "number"}, "tol": {"type": "number"}}, "required": ["ref"]},
    },
    # ================= A 级曲面（P1） =================
    {
        "name": "nx_smooth_pole",
        "description": "【P1 光顺极点】对单张 B 曲面做极点光顺（NXOpen PoleSmoothingBuilder），只动指定极点行，主型区曲率不被扰动。face 传面 tag；factor 光顺因子 0-100（A级常用30-60）；percent 修改百分比 0-100（默认100）；poles 可选极点索引，逗号分隔（如 \"1,2,3\"），不传=按因子全选。",
        "inputSchema": {"type": "object", "properties": {"face": {"type": "string"}, "factor": {"type": "number"}, "percent": {"type": "number"}, "poles": {"type": "string"}}, "required": ["face"]},
    },
    {
        "name": "nx_fit_surface",
        "description": "【P1 拟合曲面/重拟合】取体内面积最大的面，按等参方向抽 ncurves 条截面样条（每条 samples 点），通过曲线重新建一张片体——用于降阶光顺、去掉原始面的碎面/多余节点。回传新片体 tag 与原面到新面的偏差 devMax/devAvg(mm)。body 传实体/片体名；ncurves 截面数（默认6）；samples 每条点数（默认25）；deg 阶数（默认3）；dir=u|v 抽取方向。",
        "inputSchema": {"type": "object", "properties": {"body": {"type": "string"}, "ncurves": {"type": "number"}, "samples": {"type": "number"}, "deg": {"type": "number"}, "dir": {"type": "string"}}, "required": ["body"]},
    },
    {
        "name": "nx_bridge_curve_g2",
        "description": "【P1 桥接曲线 G2】用 BridgeCurveBuilderEx 建桥接曲线，两端可显式指定 G1/G2/G3 连续性（原 nx_bridge 只能 G1）。c1/c2 两条曲线名或 tag；cont 1=G1 2=G2 3=G3（默认2）。替代「修剪后直接拼接」，端点曲率无跳变。",
        "inputSchema": {"type": "object", "properties": {"c1": {"type": "string"}, "c2": {"type": "string"}, "cont": {"type": "number"}}, "required": ["c1", "c2"]},
    },
    {
        "name": "nx_match_edge",
        "description": "【P1 匹配边】把一条边匹配到目标面并指定 G0/G1/G2/G3 连续性（NXOpen MatchEdgeBuilder）——只改边界窄条，不扰动中间主型。edge 传要改的边 tag；target 传目标面 tag；cont 1=G1 2=G2 3=G3（默认2）。",
        "inputSchema": {"type": "object", "properties": {"edge": {"type": "string"}, "target": {"type": "string"}, "cont": {"type": "number"}}, "required": ["edge", "target"]},
    },
    # ================= A 级曲面（P2） =================
    {
        "name": "nx_blend_variable",
        "description": "【P2 可变半径倒圆】沿一条边按控制点设不同半径（EdgeBlendBuilder + 变半径点）。翼子板棱线、轮拱外扩过渡必需。edge 传边 tag；pts=\"p1,r1;p2,r2;...\"，p 为沿边弧长百分比 0-100，r 为半径 mm，至少 2 组。",
        "inputSchema": {"type": "object", "properties": {"edge": {"type": "string"}, "pts": {"type": "string"}}, "required": ["edge", "pts"]},
    },
    {
        "name": "nx_offset_curve_variable",
        "description": "【P2 变距偏置曲线】沿曲线按控制点变距离偏置，再连成样条（UF 原生 offset 只支持等距）。内凹腰线、轮拱过渡用它。curve 传曲线名/tag；pts=\"p1,d1;p2,d2;...\"，p 为 0-100 百分比、d 为偏置距离 mm（负值反向）；samples 采样数（默认40）；name 结果曲线名。",
        "inputSchema": {"type": "object", "properties": {"curve": {"type": "string"}, "pts": {"type": "string"}, "samples": {"type": "number"}, "name": {"type": "string"}}, "required": ["curve", "pts"]},
    },
    {
        "name": "nx_face_min_radius",
        "description": "【P2 最小曲率半径】遍历体内每个面做 UV 网格采样，取主曲率半径最小值，回传 minRadius(mm)、所在 faceIdx、坐标 at，以及小于 limit 的面清单。用于冲压可行性：最小半径太小会开裂或无法脱模。body 传实体/片体名；samples 每面网格边数（默认18）；limit 报告阈值 mm（0=只报全局最小）。",
        "inputSchema": {"type": "object", "properties": {"body": {"type": "string"}, "samples": {"type": "number"}, "limit": {"type": "number"}}, "required": ["body"]},
    },
    {
        "name": "nx_section_deviation",
        "description": "【P2 截面偏差】沿曲线/边采样，逐点算到参照对象的最小距离，回传 max/avg/rms/min(mm)、超差点数、最差点坐标。正向设计时用「截面线↔理论线」做偏差，替代点云偏差。curve 传曲线/边 tag；ref 传参照曲线/边/面/体；samples 采样数（默认100）；tol 公差 mm（默认0.05）。",
        "inputSchema": {"type": "object", "properties": {"curve": {"type": "string"}, "ref": {"type": "string"}, "samples": {"type": "number"}, "tol": {"type": "number"}}, "required": ["curve", "ref"]},
    },
    {
        "name": "nx_extract_sheet",
        "description": "【抽取面为片体】把实体的面抽取成独立片体。nx_match_edge / nx_smooth_pole 这类曲面编辑工具只接受片体，直接传实体边会报 'edge ... suppressed or modeled away'，所以先用本命令抽成片体再编辑。face 传面 tag；或 body 传体 tag（all=1 抽全部面，默认只抽第一个面）。",
        "inputSchema": {"type": "object", "properties": {"face": {"type": "string"}, "body": {"type": "string"}, "all": {"type": "number"}}, "required": []},
    },
    # ================= 兜底 =================
    {
        "name": "nx_run_journal",
        "description": "【独立批处理执行器】运行 NXOpen Python 并回传 stdout。当前 NX 窗口执行代码可调用 nx_journal_execute。走 NX 自带 run_journal.exe，在【独立批处理会话】里执行，不影响也不会带崩当前 NX 窗口；但等待期间 NX 界面会卡住。脚本自己拿 Session：s=NXOpen.Session.GetSession()。file 传 .py 全路径，或 code 直接传代码（用 \\n 换行）；part 可选，传了会先 OpenBaseDisplay 该部件；wait 超时秒数（默认180）。",
        "inputSchema": {"type": "object", "properties": {"file": {"type": "string"}, "code": {"type": "string"}, "part": {"type": "string"}, "wait": {"type": "number"}}, "required": []},
    },
    # ================= 枚举器（驱动上面要 tag 的命令） =================
    {
        "name": "nx_edges",
        "description": "【边枚举】列出实体/片体的全部边：tag、长度、相邻面 tag。nx_continuity_check / nx_blend_variable / nx_match_edge 都要传边 tag，先调它拿。body 传实体/片体名或 tag；max 最多返回条数（默认200）。",
        "inputSchema": {"type": "object", "properties": {"body": {"type": "string"}, "max": {"type": "number"}}, "required": ["body"]},
    },
    {
        "name": "nx_faces",
        "description": "【面枚举】列出实体/片体的全部面：tag、面类型（22=平面）、面积。nx_zebra 的 faces / nx_deviation 的 tfaces / nx_match_edge 的 target 都要传面 tag。body 传实体/片体名或 tag；max 最多返回条数（默认200）。",
        "inputSchema": {"type": "object", "properties": {"body": {"type": "string"}, "max": {"type": "number"}}, "required": ["body"]},
    },
]

# 分析类命令 → NxAnalyze.dll 导出函数（走桥的 analyze 通用转发）
TOOLS.extend(PROCESS_TOOLS)
TOOLS.extend(JOURNAL_TOOLS)
TOOLS = [EXECUTION_TOOL if tool['name'] == 'nx_run_journal' else
         dict(EXECUTION_TOOL, name='nx_journal_execute', description='nx_run_journal 的受控执行别名，使用相同的 prepare/execute 确认流程和参数。')
         if tool['name'] == 'nx_journal_execute' else tool for tool in TOOLS]
TOOLS.extend(API_TOOLS)

ANALYZE_MAP = {
    "nx_curvature_comb": "CurvatureComb",
    "nx_zebra": "Zebra",
    "nx_continuity_check": "ContinuityCheck",
    "nx_deviation": "Deviation",
    "nx_smooth_pole": "SmoothPole",
    "nx_fit_surface": "FitIsoCurves",
    "nx_bridge_curve_g2": "BridgeCurveG2",
    "nx_match_edge": "MatchEdge",
    "nx_blend_variable": "BlendVariable",
    "nx_offset_curve_variable": "OffsetCurveVariable",
    "nx_face_min_radius": "FaceMinRadius",
    "nx_section_deviation": "SectionDeviation",
    "nx_edges": "ListEdges",
    "nx_faces": "ListFaces",
    "nx_extract_sheet": "ExtractSheet",
    "nx_point": "Point",
    "nx_sketch": "Sketch",
    "nx_curvelength": "CurveLength",
    "nx_compare": "Compare",
    "nx_join": "JoinCurves",
    "nx_project": "ProjectCurves",
    "nx_bplane": "BPlane",
    "nx_trimsheet": "TrimSheet",
    "nx_offsetface": "OffsetFace",
    "nx_mirrorfeat": "MirrorFeature",
    "nx_bridgesurf": "BridgeSurface",
    "nx_healsurf": "HealSurface",
    "nx_trimcurve": "TrimCurve",
    "nx_draft": "Draft",
    "nx_patch": "Patch",
    "nx_facejoin": "FaceJoin",
    "nx_trimextend": "TrimExtend",
}

OP_MAP = {'nx_status': 'status', 'nx_block': 'block', 'nx_del': 'del', 'nx_blend': 'blend', 'nx_open': 'open', 'nx_new_part': 'newpart', 'nx_cyl': 'cyl', 'nx_ring': 'ring', 'nx_features': 'features', 'nx_bodies': 'bodies', 'nx_fit': 'fit', 'nx_save': 'save', 'nx_line': 'line', 'nx_spline': 'spline', 'nx_offcurve': 'offcurve', 'nx_bridge': 'bridge', 'nx_extrude': 'extrude', 'nx_profile': 'profile', 'nx_revolve': 'revolve', 'nx_hole': 'hole', 'nx_sweep': 'sweep', 'nx_torus': 'torus', 'nx_chamfer': 'chamfer', 'nx_unite': 'unite', 'nx_subtract': 'subtract', 'nx_trimbody': 'trimbody', 'nx_shell': 'shell', 'nx_mirror': 'mirror', 'nx_array': 'array', 'nx_move': 'move', 'nx_mirror_body': 'mirrorbody', 'nx_iset': 'isetlinear', 'nx_iset_linear': 'isetlinear', 'nx_iset_circular': 'isetcircular', 'nx_density': 'density', 'nx_delbody': 'delbody', 'nx_grid': 'grid', 'nx_sew': 'sew', 'nx_thicken': 'thicken', 'nx_flatpattern': 'flatpattern', 'nx_onestep': 'onestep', 'nx_featdetail': 'featdetail', 'nx_showoutline': 'showoutline', 'nx_showprofile': 'showprofile', 'nx_wcsorient': 'wcsorient', 'nx_autoorient': 'autoorient', 'nx_import_step': 'importstep', 'nx_measure_thick': 'measurethick', 'nx_orient_part': 'orientpart', 'nx_orient_max': 'orientmax', 'nx_maxface': 'maxface', 'nx_close_part': 'closepart', 'nx_bodyinfo': 'bodyinfo', 'nx_extract_all': 'extract_all', 'nx_extract_chain': 'extract_chain', 'nx_offsetsheet': 'offsetsheet', 'nx_drawing': 'drawing', 'nx_baseview': 'baseview', 'nx_viewproj': 'viewproj', 'nx_centerview': 'centerview', 'nx_export_dwg': 'exportdwg'}



# Process definitions override legacy implementations with the same canonical name.
_PROCESS_ROUTES = {ALIASES.get(name, name): name for name in PROCESS_DEFINITIONS}
_registry = {}
for _tool in TOOLS + QUERY_TOOLS + runtime.TOOLS + extensions.TOOLS + SKILL_TOOLS + [steps.TOOL]:
    _name = ALIASES.get(_tool['name'], _tool['name'])
    _registry[_name] = decorate(dict(_tool, name=_name))
    _registry[_name] = decorate(dict(_tool, name=_name))
TOOLS = [t for t in apply_parameter_help(list(_registry.values())) if t['name'] in L0_TOOLS]  # Initial L0 set
BUILTINS = dict(_registry)
# Register progressive disclosure tools in the base builtin registry.
OUTPUT_LOCK = threading.Lock()
REGISTRY_LOCK = threading.RLock()
INITIALIZED = False

# ---------------------------------------------------------------------------
# 渐进披露状态：会话级活跃工具组
# ---------------------------------------------------------------------------
_active_groups: set = set()  # 当前已加载的 L1/L2 工具组名称

_NX_TOOLS_LOAD_DEF = {
    'name': 'nx_tools_load',
    'description': '按需加载工具域组（L0 管理工具）。group=域组名，列出可用组；任意时刻可见工具 ≤ L0+所有加载组合计 20 个。可用组：毛坯/草图/扫掠/细节/阵列/曲线/片体/工艺/分析/枚举/精修/部件/出图。',
    'inputSchema': {'type': 'object', 'properties': {
        'group': {'type': 'string', 'description': '要加载的域组名称，或留空列出所有可用组及已加载状态。'},
    }},
}

_NX_TOOLS_UNLOAD_DEF = {
    'name': 'nx_tools_unload',
    'description': '卸载已加载的工具域组以释放 schema 空间。group=域组名；不填列出已加载组；all=true 清空所有已加载组。',
    'inputSchema': {'type': 'object', 'properties': {
        'group': {'type': 'string', 'description': '要卸载的域组名称，留空表示列出已加载组。'},
        'all': {'type': 'boolean', 'description': '为 true 时一次卸载全部已加载域组。'},
    }},
}


def _tools_load(args: dict) -> dict:
    '''Load a named tool group into the active set and trigger list_changed.'''
    group = (args.get('group') or '').strip()
    if not group:
        summary = {name: {'loaded': name in _active_groups, 'description': info['description'],
                          'tool_count': len(info['tools'])}
                   for name, info in TOOL_GROUPS.items()}
        return {'ok': True, 'data': {'available_groups': summary, 'loaded': sorted(_active_groups)}}
    if group not in TOOL_GROUPS:
        return {'ok': False, 'error': {'code': 'UNKNOWN_GROUP',
                'message': f'域组 {group!r} 不存在。可用组：' + '/'.join(TOOL_GROUPS),
                'hint': '先调用 nx_tools_load（不带 group）查看所有可用组。'}}
    candidate_names = set(L0_TOOLS)
    for loaded in _active_groups | {group}:
        candidate_names.update(TOOL_GROUPS[loaded]['tools'])
    new_count = len(candidate_names)
    if new_count > 20:
        return {'ok': False, 'error': {'code': 'TOO_MANY_TOOLS',
                'message': f'加载 {group!r} 后可见工具将达 {new_count} 个，超出上限 20 个。',
                'hint': '先调用 nx_tools_unload 卸载已不需要的域组，再加载新域组。'}}
    _active_groups.add(group)
    refresh_tools(notify=True)
    loaded_tools = sorted(TOOL_GROUPS[group]['tools'])
    return {'ok': True, 'data': {'loaded_group': group, 'tools': loaded_tools, 'active_groups': sorted(_active_groups)}}


def _tools_unload(args: dict) -> dict:
    '''Unload a tool group and trigger list_changed.'''
    if args.get('all'):
        _active_groups.clear()
        refresh_tools(notify=True)
        return {'ok': True, 'data': {'active_groups': []}}
    group = (args.get('group') or '').strip()
    if not group:
        return {'ok': True, 'data': {'loaded': sorted(_active_groups)}}
    if group not in _active_groups:
        return {'ok': False, 'error': {'code': 'GROUP_NOT_LOADED',
                'message': f'域组 {group!r} 当前未加载。',
                'hint': '先调用 nx_tools_load 查看已加载组。'}}
    _active_groups.discard(group)
    refresh_tools(notify=True)
    return {'ok': True, 'data': {'unloaded_group': group, 'active_groups': sorted(_active_groups)}}


# Register progressive disclosure tools in the base builtin registry.
BUILTINS['nx_tools_load'] = decorate(dict(_NX_TOOLS_LOAD_DEF))
BUILTINS['nx_tools_unload'] = decorate(dict(_NX_TOOLS_UNLOAD_DEF))
_registry['nx_tools_load'] = BUILTINS['nx_tools_load']
_registry['nx_tools_unload'] = BUILTINS['nx_tools_unload']

def send(obj):
    with OUTPUT_LOCK:
        sys.stdout.write(json.dumps(obj, ensure_ascii=False, allow_nan=False) + "\n")
        sys.stdout.flush()

def refresh_tools(notify=False):
    global TOOLS, _registry
    with REGISTRY_LOCK:
        changed = extensions.reload_tools(BUILTINS)
        registry = dict(BUILTINS)
        # Register tool-group management tools in every session.
        for _mgmt_def in (_NX_TOOLS_LOAD_DEF, _NX_TOOLS_UNLOAD_DEF):
            registry[_mgmt_def['name']] = decorate(dict(_mgmt_def))
        for tool in apply_parameter_help([decorate(t) for t in extensions.public_tools()]): registry[tool['name']] = tool
        _registry = registry
        # Build visible set: L0 + all tools in loaded groups.
        active_names = set(L0_TOOLS)
        for grp in _active_groups:
            info = TOOL_GROUPS.get(grp)
            if info:
                active_names.update(info['tools'])
        TOOLS = [t for t in apply_parameter_help(list(_registry.values()))
                 if t['name'] in active_names or t['name'].startswith('nx_user_')]
    if changed and notify and INITIALIZED:
        send({'jsonrpc':'2.0', 'method':'notifications/tools/list_changed'})
    return registry

def _legacy(name, args):
    global LOCATIONS
    if name == 'nx_open':
        return steps.open_part(args['path'])
    if name == 'nx_status' and args.get('focus_once'):
        binding = _require_visible_nx()
        focused = visibility.focus_once(binding['pid'], LOCATIONS['nx_exe'])
        result = bridge.send('status', {})
        result.setdefault('meta', {})['window'] = focused
        if result.get('ok'):
            result.setdefault('result', {})['locations'] = LOCATIONS
        return result
    if name == 'nx_locations': return {'ok': True, 'data': LOCATIONS}
    if name == 'nx_rediscover':
        LOCATIONS = load_locations(force_rediscover=True)
        return {'ok':True, 'data':LOCATIONS}
    if name == 'nx_iset_linear':
        a = dict(args)
        src = a.get('src') or a.get('names')
        if not src: raise ValueError('缺少 names/src')
        dy = a.get('dy',0)
        step = a.get('dx') or dy or 50
        return bridge.send('array', {'src':src,'n':a.get('nx') or a.get('n') or 2,
            'dx':0 if dy else 1,'dy':1 if dy else 0,'dz':0,'offset':step,
            'rows':a.get('ny') or 1,'stepy':dy or step,'name':a.get('name','iset')})
    if name == 'nx_iset_circular':
        src = args.get('src') or args.get('names')
        if not src: raise ValueError('缺少 names/src')
        vec={'x':[1,0,0],'y':[0,1,0],'z':[0,0,1]}[args.get('axis','z').lower()]
        return bridge.send('carray', {'src':src,'n':args.get('num',4),'angle':args.get('angle',90),
            'px':args.get('px',0),'py':args.get('py',0),'pz':args.get('pz',0),
            'ax':vec[0],'ay':vec[1],'az':vec[2],'name':args.get('name','carray')})
    if any(isinstance(v,str) and any(c in v for c in '\r\n\x00') for v in args.values()):
        raise ValueError('旧桥参数不能包含换行或 NUL')
    op=OP_MAP.get(name)
    if op:
        result=bridge.send(op,args)
        if name == 'nx_status' and result.get('ok'): result['result']['locations']=LOCATIONS
        return result
    if name in ANALYZE_MAP: return bridge.send('analyze',dict(args,fn=ANALYZE_MAP[name]))
    raise ValueError('未知工具 '+str(name))


_NON_MODEL_WRITES = {'nx_extension', 'nx_rediscover', 'nx_locations', 'nx_fit'}


def _require_visible_nx():
    """Check the bridge-bound interactive NX without activating its window."""
    try:
        with open(bridge.DESC_TCP, encoding='utf-8') as stream:
            descriptor = json.load(stream)
    except (OSError, ValueError, TypeError) as error:
        raise visibility.VisibilityError('无法读取桥绑定的 NX 实例；已拒绝模型写入') from error
    pid = descriptor.get('pid') if isinstance(descriptor, dict) else None
    if not isinstance(pid, int) or isinstance(pid, bool) or pid <= 0:
        raise visibility.VisibilityError('桥描述缺少可核验的 NX 进程 PID；已拒绝模型写入')
    expected_path = LOCATIONS.get('nx_exe')
    if not expected_path:
        raise visibility.VisibilityError('未配置目标 NX 可执行文件路径；已拒绝模型写入')
    return visibility.require_interactive(pid, expected_path=expected_path)


def _requires_visible_nx(name, args):
    if name in extensions.DEFINITIONS:
        return False  # Extension calls prepare a plan. Execution has its own step gate.
    if name == 'nx_step' or name in {'nx_skill_search', 'nx_skill_status', 'nx_skill_promote', 'nx_skill_deprecate'}:
        return False
    if name in ('nx_run_journal', 'nx_journal_execute'):
        return args.get('action', 'prepare') == 'execute'
    if name in _NON_MODEL_WRITES:
        return False
    return not readonly(name)


def _check_job_submission(args):
    if args.get('action', 'status') != 'submit':
        return
    tool_name = ALIASES.get(args.get('tool'), args.get('tool'))
    if not isinstance(tool_name, str) or tool_name not in _registry:
        raise visibility.VisibilityError('异步任务只能提交当前已加载的只读工具；已拒绝任务')
    if tool_name in {'nx_batch', 'nx_job', 'nx_run_journal', 'nx_journal_execute', 'nx_step'} or not readonly(tool_name):
        raise visibility.VisibilityError('nx_job 只允许只读任务；模型写入必须在交互 NX 主线程中同步逐步执行')

# Operations with filesystem/session effects cannot promise model rollback.
_CONTEXT_OPS = {'nx_open','nx_new_part','nx_save','nx_close_part','nx_import_step','nx_export_dwg',
                'nx_journal_record','nx_journal_stop','nx_journal_pause','nx_journal_insert'}

def dispatch(name, args, progress=None, cancel=None, token=None):
    if name == 'nx_tools_load': return _tools_load(args)
    if name == 'nx_tools_unload': return _tools_unload(args)
    if name == 'nx_batch':
        raise visibility.VisibilityError('nx_batch 多步建模事务已禁用；请在交互 NX 主线程中逐个执行并读回每一步')
    if name == 'nx_job':
        _check_job_submission(args)
        return runtime.job(args, invoke, _registry, send, token)
    if name in ('nx_run_journal', 'nx_journal_execute') and args.get('action', 'prepare') == 'prepare' and args.get('dry_run', False):
        raise visibility.VisibilityError('独立 NX 副本 dry_run 已禁用；请在交互 NX 主线程中按单步流程执行')
    if name == 'nx_step':
        return steps.call(args, _require_visible_nx())
    if _requires_visible_nx(name, args):
        binding = _require_visible_nx()
        return steps.execute(name, args, binding,
                             lambda: _dispatch_operation(name, args, progress, cancel, token))
    return _dispatch_operation(name, args, progress, cancel, token)


def _dispatch_operation(name, args, progress=None, cancel=None, token=None):
    if name == 'nx_doctor': return runtime.doctor(args, LOCATIONS, _registry, extensions)
    if name in API_DEFINITIONS: return call_api_tool(name,args)
    if name == 'nx_extension' or name in extensions.DEFINITIONS:
        return extensions.call_extension(name,args,LOCATIONS)
    with runtime.model_lock():
        if cancel and cancel(): return {'ok':False,'error':{'code':'CANCELLED','message':'任务在执行前取消'}}
        if name == 'nx_undo': return {'ok':True,'data':runtime.control('undo',**args)}
        if name in ('nx_run_journal','nx_journal_execute'): return call_execution_tool(args,LOCATIONS)
        if name in SKILL_DEFINITIONS: return call_skill_tool(name, args, invoke_fn=invoke)
        if name == 'nx_query': return call_query_tool(name,args)
        if name in JOURNAL_DEFINITIONS: return call_journal_tool(name,args)
        if name in _PROCESS_ROUTES: return call_process_tool(_PROCESS_ROUTES[name],args)
        # Legacy operations gain the same transaction guard as native process tools.
        mark = None
        if not readonly(name) and name not in _CONTEXT_OPS and name not in {'nx_locations','nx_rediscover','nx_fit'}:
            mark = runtime.control('begin',name='MCP '+name)
        try:
            result = _legacy(name,args)
        except Exception:
            if mark:
                runtime.control('rollback', mark_id=mark['mark_id'], part_tag=mark['part_tag'])
            raise
        result['_legacy'] = True
        if mark:
            if result.get('ok'):
                try:
                    after=runtime.control('commit',mark_id=mark['mark_id'],part_tag=mark['part_tag'],since_timestamp=mark['last_feature_timestamp'])
                    result.setdefault('result',{})['write_summary']={'before':mark,'after':after,
                        'delta':{key:after[key]-mark[key] for key in ('bodies','faces','edges','features')},
                        'undo_mark':mark['mark_id'],'created_features':after.get('created_features',[]),'body_check':after.get('body_check')}
                except Exception:
                    runtime.control('rollback',mark_id=mark['mark_id'],part_tag=mark['part_tag'])
                    raise
            else:
                runtime.control('rollback',mark_id=mark['mark_id'],part_tag=mark['part_tag'])
                result.setdefault('error',{})['rolled_back']=True
        return result

def invoke(name, arguments=None, progress=None, cancel=None, token=None, request_id=None):
    start=time.perf_counter()
    original=name
    name=ALIASES.get(name,name)
    try:
        tool=_registry.get(name)
        if not tool: raise ValueError('未知工具 '+str(original))
        args=arguments if arguments is not None else {}
        validate(args,tool['inputSchema'])
        result=dispatch(name,args,progress,cancel,token)
    except Exception as error:
        result={'ok':False,'error':{'code':getattr(error, 'code', 'NX_TOOL_ERROR'),'message':str(error),'hint':'读取 nx_step status 检查待确认步骤；用 nx_doctor 或 nx_query diagnostics 检查实例与模型。'}}
    response=envelope(result,name,(time.perf_counter()-start)*1000,request_id)
    if original!=name: response['meta']['alias_of']=name
    runtime.log_event('tool_call',tool=name,requested_tool=original,request_id=request_id,
        elapsed_ms=response['meta']['elapsed_ms'],ok=response['ok'],error_code=response['error']['code'] if response['error'] else None)
    return response

refresh_tools()

def main():
    global INITIALIZED
    log('start',VERSION)
    stop = threading.Event()
    def watch_extensions():
        while not stop.wait(2):
            try: refresh_tools(notify=True)
            except Exception as error: runtime.log_event('extension_watch_error',message=str(error))
    watcher = threading.Thread(target=watch_extensions,daemon=True,name='nx-extensions')
    watcher.start()
    for line in sys.stdin:
        try:
            msg=json.loads(line)
            if not isinstance(msg,dict): raise ValueError('Expected object')
        except Exception:
            send({'jsonrpc':'2.0','id':None,'error':{'code':-32700,'message':'Parse error'}})
            continue
        mid=msg.get('id'); method=msg.get('method'); params=msg.get('params') or {}
        try:
            if method=='initialize':
                INITIALIZED=True
                send({'jsonrpc':'2.0','id':mid,'result':{'protocolVersion':params.get('protocolVersion','2024-11-05'),
                    'capabilities':{'tools':{'listChanged':True}},'serverInfo':{'name':'nx-mcp','version':VERSION},'instructions':INSTRUCTIONS}})
            elif method=='tools/list':
                refresh_tools(notify=True)
                send({'jsonrpc':'2.0','id':mid,'result':{'tools':TOOLS}})
            elif method=='tools/call':
                refresh_tools(notify=True)
                result=invoke(params.get('name'),params.get('arguments'),token=(params.get('_meta') or {}).get('progressToken'),request_id=mid)
                send({'jsonrpc':'2.0','id':mid,'result':tool_text(result)})
            elif method=='ping': send({'jsonrpc':'2.0','id':mid,'result':{}})
            elif method in ('notifications/initialized','initialized','notifications/cancelled'): pass
            elif mid is not None: send({'jsonrpc':'2.0','id':mid,'error':{'code':-32601,'message':'Method not found: '+str(method)}})
        except Exception as error:
            if mid is not None: send({'jsonrpc':'2.0','id':mid,'error':{'code':-32603,'message':str(error)}})
    stop.set()
    watcher.join(timeout=3)
    runtime.shutdown_jobs()

if __name__ == '__main__': main()

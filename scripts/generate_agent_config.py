"""从当前注册表生成中文客户端规则、原生 MCP 配置和全量工具用法。

运行示例：python scripts/generate_agent_config.py --server <已部署服务器绝对路径>
此脚本只生成文件，不修改任何客户端的现有配置。
"""
from __future__ import annotations

import argparse
import datetime as dt
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]

SOP = """# NX MCP 中文建模规则

所有尺寸先确认零件单位；固定工具中声明 mm 的参数按 mm 输入，角度按度输入。NXOpen Builder 表达式使用当前零件单位，不得假定英制零件也是 mm。tag 来自当前会话；关闭、重开、替换或回滚后重新读取，禁止虚构 tag。

## 必须遵守的工序

1. 调用 nx_status（可先调用 nx_doctor）确认桥、工作部件、版本和单位；读取 bodies、features、faces、edges 取得当前对象 tag、几何及坐标。定位使用几何查询、面求值、包围盒和最小距离，不依赖截图估算坐标。
2. 核对设计基准、装配定位、材料、壁厚、间隙和脱模方向。复杂轮廓建立参数化草图，补齐几何约束与驱动尺寸，检查求解状态及剩余自由度；预期完全约束的草图不得带自由度继续建模。
3. 粗坯采用固定工具建立主特征，例如 block、cyl、profile、extrude、revolve、布尔；每次只提交一个逻辑特征，检查 meta.step 的刷新与读回证据并向用户汇报，调用 nx_step(action=ack,step_id=...) 后再写下一步。
4. 写代码前先加载 skill 组并 nx_skill_search 查可复用模板；精细特征查不到适用模板时先 nx_api_search → nx_api_member 核对当前版本的类、方法、参数、枚举和返回值，再 nx_api_pattern / nx_uf_doc 查已知问题，然后通过受控 nx_run_journal 编写 NXOpen 原生 Builder。不要凭记忆猜测重载或枚举。查到的资料可能属于另一 NX 版本，必须再核对本机版本及 SDK。
5. 代码先 action=prepare，明确 args、permission、timeout，dry_run=false；向用户展示计划中的代码摘要、目标部件、等级和保存目标。只有用户确认该具体计划后，才带原始 approval_id、confirmation、真实 confirmed_by 调用 execute。禁止模型给自己确认。prepare、execute、result、audit 组成闭环；超时先查 result，避免重复提交写操作。
6. 细节完成后对每个输出体调用 nx_body_check，再按实际脱模方向调用 nx_draft_analysis。检查非流形、面面自交、异常小面、间隙/干涉、体数及质量属性；需要时调用 nx_finish_check 汇总。拔模分析是采样结果，不能当作整个曲面的数学证明。
7. 重新读取新特征名与 tag、体/面/边数量变化及体检查摘要，核对成功条件。仅在用户授权保存且质量检查通过后保存。失败时先读 error.hint 和失败诊断，检查事务是否回滚，不得盲目重试。

## 工具选择表

| 目的 | 优先工具与约束 |
| --- | --- |
| 精确定位 | nx_bodies / nx_faces / nx_edges / nx_geometry_properties / nx_face_evaluate / nx_minimum_distance；使用查询返回的坐标、法向、tag |
| 参数与模型结构 | nx_query 的 expressions、attributes、assembly、bom、diagnostics、layers、dependencies；用 offset/limit 分页与 fields 限定响应 |
| 粗坯与主特征 | 固定基础建模工具、参数化草图、profile / extrude / revolve 和布尔 |
| 外观圆角、倒角、沉头/埋头孔 | nx_run_journal 中的 EdgeBlendBuilder、ChamferBuilder、HolePackageBuilder；先查签名 |
| 重复工序 | 同步提交一个步骤，刷新与读回后汇报，再 nx_step ack；nx_job 只读 |
| 失败恢复 | nx_undo / 事务回滚；已保存文件与外部 I/O 不属于 NX Undo 的恢复范围 |
| 钣金展开/压死边/压筋 | 查询 nx_flatpattern / nx_unfold / nx_hem / nx_bead 实时 schema，确认许可、材料、厚度、固定面、弯曲半径及展开系数 |
| 精修复合工步 | nx_dressup 逐组试半径，检查失败分组；nx_finish_check 汇总后仍要审核设计意图 |
| 自定义重复工艺 | 用户工具 JSON + Python handler，使用热重载；仍须保留声明的权限、审计和代码确认边界 |

## 圆角、倒角和孔的硬性约束

- 禁止用旧版 nx_blend 的全边同半径行为制作外观圆角。即便新版支持边 tag，外观细节默认仍走受控 Builder 代码，以便可审查选择意图和半径分组。
- 不得以“省略边列表”表示全边；全边操作必须由用户明确要求，并显式 all_edges=true。没有真实边 tag、相切链判断或分组设计时，先查询再执行。
- 圆角分组记录真实边 tag、半径及相切传播意图；变半径需明确沿边位置和单位。每组验证，不把所有边盲目送入同一个半径。
- 倒角需记录两侧面与偏置方向；非对称倒角的两距离或角度应先说明。孔需区分简单、沉头、埋头、通孔、螺纹及方向，不用多个未约束布尔块代替设计孔特征。

## 工艺知识与质量要求

- 先确认零件类别与制造工艺：机加工、注塑、铸造、冲压、钣金的圆角、拔模、壁厚、螺纹及展开要求不同；未知要求先保留参数，不擅自采用“标准值”。
- 钣金展开须有厚度、内弯半径及所用 K 因子/折弯表来源。不要把中性层默认放在厚度一半；压死边需要核对工艺间隙、接触状态和后续展开规则。
- 注塑/铸造需先确定脱模方向、分型意图和内外壁偏置规则；加强筋厚度及根部圆角按材料/工艺约束，不套用无来源比例。
- 螺纹需明确标准、公称直径、螺距、旋向、有效长度与底孔；建模螺纹和符号螺纹用途不同，应按交付要求选择。
- 装配先读组件坐标变换，区分 prototype 与 occurrence 坐标。nx_query(kind=assembly) 的 position/orientation 已包含祖先变换，meta.coordinate_system=work_part_absolute，坐标采用工作部件单位；不要重复叠加父级变换。无旋转的嵌套位移 [10,20,30] 与 [5,6,7] 应读为 [15,26,37]。BOM occurrences 是结构出现次数，抑制件、参考集与未加载件要报告覆盖范围。
- 不以“命令返回成功”代替模型验收；要记录预期体数、关键尺寸、最小间隙和完整性结果。任何布尔、倒角、抽壳、拔模或展开失败，优先定位输入对象、容差、方向、厚度和最小曲率。

## 返回、分页和兼容

以实际 tools/list 为准，读取每个工具的 inputSchema、annotations 和中文说明；工具清单不是固定 130 个。统一响应使用 {ok,data,meta,error}；ok=false 时读取 error.code、message、hint。JSON 数字/布尔保持原生类型，不解析拼接字段猜测结构。分页优先 limit/offset/fields，未返回的字段不代表空值。别名可能兼容旧参数，但新代码使用目录里的规范名称。

桌面焦点由用户控制。nx_status(focus_once=true) 仅用于显式测试时唤起一次并解除遗留置顶；写操作允许其他应用在前台。NX 窗口须正常打开、未最小化、可响应且无阻挡模态框。每次写入核对目标实例、NX 窗口线程、Work/Display 部件，完成刷新和统计读回。收到 STEP_ACK_REQUIRED 时先读取 nx_step status 并汇报，禁止连续提交写请求或自动连发多个代码块。每个通用代码块只做一个逻辑特征，禁止循环 Commit、后台线程和子进程建模。nx_batch 写与 dry_run 建模返回拒绝。

受控执行沿用 prepare/execute 审批和 readonly/write/save 权限。Python 截止时间在原生 NX 调用返回后生效，超时后先查询结果和步骤状态。skill 离线检查只验证结构，保持 draft；verified 需要独立样例、参数范围、重复运行和回滚的实机证据。
"""

SKILL = """---
name: nx-native-modeling
description: 在 Siemens NX 中使用本地 MCP 建模、精确几何查询、受控 NXOpen Builder 代码和质量验收；处理圆角、孔、钣金及精修工序时使用。
---

# NX 原生建模技能

执行前阅读同目录或配置包 common 下的 建模SOP.md 与 工具正确用法.md。按实际 tools/list 校验工具名称、参数及当前 NX 版本。

工序：读 tag → 约束草图 → 主特征 → 细节 → nx_body_check + nx_draft_analysis → 验收保存。

粗坯使用固定工具。精细特征先 nx_api_search、nx_api_member 查签名，结合 nx_api_pattern、nx_uf_doc 后写 NXOpen Builder；通过 nx_run_journal prepare 形成计划，用户确认后 execute。禁止助手自行确认计划；未知状态先查 result。

禁止使用旧版 nx_blend 全边同半径制作外观圆角。圆角、倒角、沉头孔默认走受控代码入口；边 tag 来自当前模型，全边必须明确 all_edges=true。检查体、面、边数量变化和体检查摘要，失败时确认回滚与新 tag。

几何定位使用数值与拓扑查询，不通过截图猜测坐标。所有工艺参数按设计和制造要求确定，不擅自猜半径、壁厚、间隙、K 因子或螺纹规格。
"""

SOURCES = [
    ("Claude Code MCP", "https://code.claude.com/docs/en/mcp"),
    ("Copilot VS Code MCP", "https://docs.github.com/en/copilot/how-tos/copilot-in-your-ide/customize-copilot/extend-copilot-with-tools-and-context/extend-copilot-chat-with-mcp"),
    ("Copilot 项目指令", "https://docs.github.com/en/copilot/how-tos/copilot-on-github/customize-copilot/add-custom-instructions/add-repository-instructions"),
    ("Copilot CLI MCP", "https://docs.github.com/en/copilot/how-tos/copilot-cli/customize-copilot/add-mcp-servers"),
    ("OpenCode MCP", "https://opencode.ai/docs/mcp-servers/"),
    ("OpenCode V1 迁移", "https://opencode.ai/docs/migrate-v1/"),
    ("Codex MCP", "https://developers.openai.com/codex/mcp/"),
    ("Codex 项目指令", "https://developers.openai.com/codex/guides/agents-md/"),
    ("Codex 技能", "https://developers.openai.com/codex/skills/"),
]


def load_tools():
    sys.path.insert(0, str(ROOT / "02_MCP_Server"))
    import nx_mcp_server
    import nx_parameter_help
    tools = nx_parameter_help.apply_parameter_help(list(nx_mcp_server._registry.values()))
    names = [tool["name"] for tool in tools]
    if len(names) != len(set(names)):
        raise ValueError("注册表包含重名工具，先修复再生成用法")
    return tools


def dump(value):
    return json.dumps(value, ensure_ascii=False, indent=2, allow_nan=False) + "\n"


def write(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(value, encoding="utf-8")


def sample_value(schema, key):
    if "examples" in schema and schema["examples"]:
        return schema["examples"][0]
    if "default" in schema:
        return schema["default"]
    if "enum" in schema:
        return schema["enum"][0]
    if "const" in schema:
        return schema["const"]
    if "oneOf" in schema or "anyOf" in schema:
        return sample_value((schema.get("oneOf") or schema["anyOf"])[0], key)
    kind = schema.get("type", "string")
    if kind == "object":
        props = schema.get("properties", {})
        return {name: sample_value(props.get(name, {}), name) for name in schema.get("required", [])}
    if kind == "array":
        count = max(1, schema.get("minItems", 1))
        return [sample_value(schema.get("items", {}), key) for _ in range(count)]
    if kind == "boolean":
        return False
    if kind in ("integer", "number"):
        minimum = schema.get("minimum", 1)
        if "exclusiveMinimum" in schema:
            minimum = max(minimum, schema["exclusiveMinimum"] + 1)
        return min(schema.get("maximum", minimum), minimum)
    if any(word in key.lower() for word in ("tag", "body", "object", "face", "edge", "src", "curve", "sketch", "feature")):
        return "<先查询当前模型的真实名称或tag>"
    if key in ("file", "path", "save_path"):
        return "C:/NX_MCP_WORKSPACE/<替换为实际路径>"
    return "<按参数说明填写>"


def render_catalog(tools):
    digest = hashlib.sha256(dump(tools).encode()).hexdigest()
    lines = ["# NX MCP 工具正确用法", "", f"由当前实际注册表生成，共 {len(tools)} 个规范工具。schema SHA-256：{digest}。", "", "先阅读 建模SOP.md。下列最小输入是参数形状示意；尖括号必须换成当前模型真实值，数字示意不能当作工艺推荐。未知参数须先读取实时 tools/list，不向工具传递未声明字段。参数的嵌套结构、条件和联合约束以每项附带的完整 JSON schema 为准。", ""]
    for tool in tools:
        schema = tool.get("inputSchema", {})
        properties = schema.get("properties", {})
        required = set(schema.get("required", []))
        lines += ["## " + tool["name"], "", tool.get("description", "以实时工具说明为准。"), "", "权限提示：" + json.dumps(tool.get("annotations", {}), ensure_ascii=False), ""]
        if properties:
            lines += ["| 参数 | 类型 | 必填 | 默认 / 范围 | 说明 |", "| --- | --- | --- | --- | --- |"]
            for name, item in properties.items():
                constraints = {key: item[key] for key in ("default", "enum", "minimum", "maximum", "exclusiveMinimum", "exclusiveMaximum", "minItems", "maxItems") if key in item}
                desc = item.get("description", "见下方完整 schema；执行前核对实时说明。")
                type_name = str(item.get("type", "oneOf" if "oneOf" in item else "anyOf" if "anyOf" in item else "见schema"))
                vals = [name, type_name, "是" if name in required else "否", json.dumps(constraints, ensure_ascii=False), desc]
                lines.append("| " + " | ".join(str(value).replace("|", "\\|").replace("\n", " ") for value in vals) + " |")
            lines.append("")
        else:
            lines += ["参数：空对象 {}。", ""]
        sample = {name: sample_value(properties.get(name, {}), name) for name in required}
        if tool["name"] in ("nx_run_journal", "nx_journal_execute"):
            sample = {"action": "prepare", "code": "return {\"part\": workPart.FullPath, \"args\": args}", "args": {"purpose": "检查返回结构"}, "permission": "readonly", "timeout": 30}
        lines += ["最小输入形状（按需替换）：", "", "~~~json", dump(sample).rstrip(), "~~~", "", "完整 inputSchema：", "", "~~~json", dump(schema).rstrip(), "~~~", "", "反例：使用失效 tag、把数值写成字符串、遗漏必填参数、传入未声明参数，或未确认执行计划就 execute。", ""]
    return "\n".join(lines), digest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", type=Path, default=Path(os.environ.get("LOCALAPPDATA", ".")) / "nx-mcp/nx_mcp_server.py")
    parser.add_argument("--python", default=sys.executable)
    parser.add_argument("--nx-base", default=r"D:\Program Files\Siemens\DesigncenterNX2512")
    parser.add_argument("--output", type=Path, default=ROOT / "mcp_agent_config")
    args = parser.parse_args()
    if not args.server.is_absolute():
        parser.error("--server 必须是已部署服务器的绝对路径")
    target = args.output.resolve()
    tools = load_tools()
    catalog, digest = render_catalog(tools)
    stdio = {"command": args.python, "args": ["-B", str(args.server)], "env": {"NX_MCP_NX_BASE": args.nx_base}}
    write(target / "common/建模SOP.md", SOP)
    write(target / "common/工具正确用法.md", catalog)
    write(target / "common/tools.json", dump(tools))
    write(target / "common/mcp.json", dump({"mcpServers": {"nx": stdio}}))
    write(ROOT / "docs/建模SOP.md", SOP)
    for client, instructions, skill_path in (
        ("ClaudeCode", "CLAUDE.md", ".claude/skills/nx-native-modeling/SKILL.md"),
        ("Copilot", ".github/copilot-instructions.md", ".github/skills/nx-native-modeling/SKILL.md"),
        ("OpenCode", "AGENTS.md", ".opencode/skills/nx-native-modeling/SKILL.md"),
        ("Codex", "AGENTS.md", ".agents/skills/nx-native-modeling/SKILL.md"),
    ):
        write(target / client / instructions, SOP)
        write(target / client / "CLAUDE.md", SOP)
        write(target / client / "SKILL.md", SKILL)
        write(target / client / skill_path, SKILL)
        # A skill must be self-contained when copied out of this package.
        write(target / client / Path(skill_path).parent / "建模SOP.md", SOP)
        write(target / client / Path(skill_path).parent / "工具正确用法.md", catalog)
    write(target / "ClaudeCode/.mcp.json", dump({"mcpServers": {"nx": stdio}}))
    write(target / "ClaudeCode/mcp.json", dump({"mcpServers": {"nx": stdio}}))
    write(target / "Copilot/.vscode/mcp.json", dump({"servers": {"nx": {"type": "stdio", **stdio}}}))
    write(target / "Copilot/mcp.json", dump({"servers": {"nx": {"type": "stdio", **stdio}}}))
    write(target / "Copilot/mcp-config.cli.json", dump({"mcpServers": {"nx": {"type": "local", **stdio, "tools": ["*"]}}}))
    oc = {"type": "local", "command": [args.python, "-B", str(args.server)], "environment": stdio["env"]}
    write(target / "OpenCode/opencode.json", dump({"$schema": "https://opencode.ai/config.json", "mcp": {"servers": {"nx": {**oc, "disabled": False}}}}))
    write(target / "OpenCode/opencode.v1.json", dump({"$schema": "https://opencode.ai/config.json", "mcp": {"nx": {**oc, "enabled": True}}}))
    write(target / "OpenCode/mcp.json", dump({"mcp": {"servers": {"nx": {**oc, "disabled": False}}}}))
    # JSON string quoting is compatible with TOML basic strings for Windows paths.
    toml = "[mcp_servers.nx]\ncommand = " + json.dumps(args.python) + "\nargs = " + json.dumps(["-B", str(args.server)]) + "\nstartup_timeout_sec = 20\ntool_timeout_sec = 180\n\n[mcp_servers.nx.env]\nNX_MCP_NX_BASE = " + json.dumps(args.nx_base) + "\n"
    write(target / "Codex/.codex/config.toml", toml)
    write(target / "Codex/mcp.json", dump({"mcpServers": {"nx": stdio}}))
    readme = """# 中文 MCP 客户端配置包

本包只提供配置和项目规则，不自动改写客户端现有配置。先部署与 NX 版本匹配的服务器和 DLL，再合并需要的配置；不要整文件覆盖已有服务器设置。所有配置中的 Python、服务器、NX 目录已按本次生成参数展开为绝对路径；换机器或版本请重新运行 scripts/generate_agent_config.py。

| 客户端 | 合并的实际配置 | 自动读取的项目规则 | 技能目录 |
| --- | --- | --- | --- |
| Claude Code | ClaudeCode/.mcp.json → 项目根 .mcp.json | CLAUDE.md | .claude/skills/nx-native-modeling/ |
| Copilot in VS Code | Copilot/.vscode/mcp.json → 项目 .vscode/mcp.json | .github/copilot-instructions.md | .github/skills/nx-native-modeling/ |
| Copilot CLI | Copilot/mcp-config.cli.json → 用户 ~/.copilot/mcp-config.json | 项目指令按所用 CLI 版本配置 | 同上，按客户端技能支持情况启用 |
| OpenCode V2 | OpenCode/opencode.json → 项目 opencode.json | AGENTS.md | .opencode/skills/nx-native-modeling/ |
| OpenCode V1 | OpenCode/opencode.v1.json → 项目 opencode.json | AGENTS.md | .opencode/skills/nx-native-modeling/ |
| Codex | Codex/.codex/config.toml → 受信任项目 .codex/config.toml，或用户 ~/.codex/config.toml | AGENTS.md | .agents/skills/nx-native-modeling/ |

每套目录同时附 CLAUDE.md、SKILL.md、mcp.json 便于审阅和转换。Codex 实际读取 TOML；OpenCode 实际读取 opencode.json；Claude 实际读取带点的 .mcp.json；这些客户端不会因为放了通用 mcp.json 就自动生效。Copilot VS Code 的顶层 servers 与 Claude/CLI 的 mcpServers 不可混用。OpenCode V2 的 mcp.servers/disabled 与 V1 的 mcp.<name>/enabled 不可混用；请只合并对应版本模板。

技能子目录已包含建模 SOP 和完整工具参数说明，可整体复制；common/tools.json 是本次注册表快照。客户端可能要求首次启用本地 MCP 的信任确认，这是客户端行为。更新工具后重新生成文档；热重载需客户端支持 tools/list_changed，必要时刷新工具列表。

金样例回归：先阅读 scripts/benchmark_golden.py --help。它仅在当前已连接 NX 的临时零件运行嵌入样例，核对进程路径与指定版本，最后恢复原部件。每个版本分别运行，不得通过改环境变量把同一桥伪装成双版本。报告记录耗时口径、成功数和失败原始错误，不会填造“内置基准”。

官方格式来源（2026-12-26 查阅）：
"""
    readme += "\n".join("- [" + label + "](" + url + ")" for label, url in SOURCES) + "\n"
    write(target / "README_中文.md", readme)
    manifest = {"generated_at": dt.datetime.now(dt.timezone.utc).isoformat(), "tools": len(tools), "schema_sha256": digest, "server": str(args.server), "python": args.python, "nx_base": args.nx_base, "sources": [{"title": name, "url": url, "checked_on": "2026-12-26"} for name, url in SOURCES]}
    write(target / "manifest.json", dump(manifest))
    print(dump({"ok": True, "output": str(target), "tools": len(tools), "schema_sha256": digest}))


if __name__ == "__main__":
    main()

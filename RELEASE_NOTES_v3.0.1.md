# NX MCP v3.0.1：渐进披露、前台可见安全门、Skill 包契约与 NX2612 实机验收

> **⚠ 本版本存在两项已修正的问题：** ① 渐进披露的域组定义遗漏了 58 个工具，客户端看不到也调不到（实际可见 104 个而非 155 个）；② 下文“NX2612 实机验收 5/5”的结论已被 3.0.2 修正（五项复用了长方体数据，缺独立样例、重复执行及哈希恢复记录，且当时连接的服务版本仍为 2.3.0）。两项均已在 [v3.0.2](RELEASE_NOTES_v3.0.2.zh-CN.md) 处理，请直接使用 v3.0.2。下文中的“155 个规范工具”“14 个域组”与“5/5”是 v3.0.1 当时的说明。

NX MCP v3.0.1 面向 Windows 上的本地 NX 建模工作流，在 v2.3.0 的 155 个规范工具基础上重构了工具暴露方式，增加了实时可见安全门，引入 Skill 包契约与验收门，并首次在 NX2612 前台会话中完成实机建模验收。

## 主要更新

- **渐进披露（L0/L1/L2）**：`tools/list` 初始只暴露 **12 个 L0 常驻工具**（约 19 KB，较此前 155 个 / 约 208 KB 下降 92%）。新增 `nx_tools_load` / `nx_tools_unload`，按域组按需加载与卸载，任意时刻可见工具不超过 20 个。14 个域组：毛坯 / 草图 / 扫掠 / 细节 / 阵列 / 曲线 / 片体 / 工艺 / 分析 / 枚举 / 精修 / 部件 / 出图 / skill。
- **实时可见安全门**：所有模型写操作执行前经 `nx_visibility.require_foreground` 检查——NX 窗口须前台、可见、未最小化、无模态弹窗，桥绑定的 PID 与 `ugraf.exe` 路径须与运行实例一致。任一条件不满足即硬拒绝并返回可执行提示，不产生任何模型修改。`dry_run=true`、`nx_batch` 多步写入、`nx_job` 异步写任务在服务端两层同时拒绝；`nx_job` 仅接受只读工具。
- **Skill 包契约与验收门**：新增 `nx_skill_contract.py`（清单 schema：intent / keywords / preconditions / postconditions / golden_cases / applies_to / status / hash / fallback / template）与 `nx_skill_tools.py`，提供 `nx_skill_search` / `nx_skill_status` / `nx_skill_accept` / `nx_skill_promote` / `nx_skill_deprecate` 五个 MCP 工具，注册在 skill 域组按需加载。验收门要求至少 1 个正例 + 1 个负例，通过后固化哈希并提升为 verified。示例见 `examples/skills/edge_blend.*`。
- **`initialize` instructions 更新**：返回内容包含 L0/L1 路由规则、建模 SOP、参数路与代码精修路的选路判断以及禁止行为。
- **参数说明与工具定义同步**：`nx_run_journal`、`nx_job`、`nx_batch` 等说明更新为当前规则；原生工具定义 JSON 精简了格式，工具数不变。
- **源码格式规范化**：清除了发布包导出时产生的双倍行距。源码、脚本与工具定义去掉多余空行后，内容与 v2.3.0 一致。

## 本次实测

| 验证层次 | 版本 | 结果与计时 |
| --- | --- | --- |
| 实机前台建模验收 | NX2612 | **5/5**：bracket / rollback / flange / query_tags / box。建块 0.73 s、建环 1.34 s、新建部件 0.60 s；保存 0.13–0.85 s |
| 离线回归 | 不依赖 NX | **94 用例 / 8 套件全部通过**：可见性 8、受控执行 9、只读查询 8、操作记录 8、运行时 24、MCP 协议 1、渐进披露 12、Skill 验收门 25 |

实机验收中，故意传入负直径建圆柱时 UF 返回 rc=670087，服务端回滚（`rolled_back=true`），特征数保持 2→2，`body_check` 仍为 0 错。`nx_face_evaluate` 返回点 [40,25,0]、法向 [0,0,-1]，`nx_bodyinfo` 包围盒 [0,0,0,80,50,20]，无需截图即可获得精确坐标。验收记录见 [docs/live_acceptance_20261227_162000.json](docs/live_acceptance_20261227_162000.json)，复现步骤见 [实机验收卡](docs/LIVE_ACCEPTANCE_CARD.md)。

以上是列出场景的实测，**不代表 155 个工具的全部参数组合均已实机验收**。实机验收目前仅在 NX2612 前台会话完成上述 5 个用例；金样例全集、20 类故障注入与 10 个续跑任务尚未在 v3 架构下完整执行；NX2512 尚未进行 v3 架构的实机验收。

## 已知限制

1. **版本配置不匹配**：配置指向的 NX 版本与实际运行的桥进程不一致时，只读查询可用，写操作被安全门拒绝，直到使用匹配的 NX 实例。
2. **仅限 Windows**：前台可见性检查依赖 Win32 API，非 Windows 平台拒绝所有写操作。
3. **实机验证范围**：见上一节。

## 升级与兼容

1. 保存工作并退出 NX 和 MCP，备份当前启动桥、运行目录和客户端设置。
2. 按目标 `ugraf.exe` 文件版本选择对应套件，成套更新 DLL、全部 Python 模块与工具定义，禁止混搭。
3. 重连后 `tools/list` 只返回 **12 个 L0 工具，这是预期行为**。先调用 `nx_tools_load()` 查看可用域组，再按需 `nx_tools_load(group="细节")` 加载，完成后 `nx_tools_unload(group="细节")` 释放上下文。依赖旧版全量工具列表的客户端脚本需要适配。
4. 写操作要求 NX 窗口处于前台可见状态；`dry_run`、`nx_batch` 写入与 `nx_job` 写任务不再接受。
5. 合并所用客户端配置并重新连接 MCP，先运行 `nx_status` 和 `nx_doctor`，再在测试副本验收。

建模约定与建模 SOP 延续 v2.3.0，仓库内详见 [建模 SOP](docs/建模SOP.md)、[中文客户端配置](mcp_agent_config/README_中文.md)、[实机验收卡](docs/LIVE_ACCEPTANCE_CARD.md)。

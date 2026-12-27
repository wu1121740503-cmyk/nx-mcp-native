# 2026-12-27 · NX MCP 3.0.2 — 补齐 58 个工具、桌面焦点与逐步执行

## 问题一：渐进披露遗漏 58 个工具
v3.0.0 / v3.0.1 的 `TOOL_GROUPS` 只覆盖 92 个 L1 工具，注册表中另有 **58 个工具既不在 L0 也不在任何域组**。`refresh_tools` 只暴露 L0 + 已加载组，这 58 个工具对客户端永远不可见，`tools/list` 累计只能看到 104 个而非 155 个。受影响的包括 `nx_point`、`nx_bplane`、`nx_trimsheet`、`nx_bridgesurf`、`nx_studio_surface`、`nx_extension`、`nx_uf_doc`、`nx_journal_*`（7 个）、`nx_curvature_comb` 等基础建模与检索工具。原回归只检查"L0 齐全"与"加载后工具增长"，未检查"每个注册工具都有归属"，因此未被发现。

### 修复
- `TOOL_GROUPS` 从 14 组扩到 22 组：新增 点与曲线 / 曲面建立 / 曲面编辑 / 几何检查 / Journal / 提取变换 / 定位 / 会话管理 8 组；`nx_sketch` 并入草图组，`nx_array` 并入阵列组，`nx_uf_doc` 并入 skill 组。注册表 163 个工具全部可达，无重复归属，每组 ≤ 8。
- `INSTRUCTIONS` 域组选路补全 22 组；可见上限按代码实际行为改为 ≤ 24（原注释与说明写 ≤ 20，与 `_tools_load` 的 24 上限不符）。
- `scripts/catalog.py` 改为从完整注册表生成索引。渐进披露下 `server.TOOLS` 只含当前可见工具，原写法会生成仅 12 个工具的索引。`docs/tools.json` 与 `docs/TOOLS.md` 重新生成为 163 个。
- `scripts/check_progressive_disclosure.py` 新增 3 个用例：每个注册工具必须属于 L0 或某个域组、无重复归属、每组 ≤ 8。反向验证：换回 v3.0.1 的域组定义，新用例准确失败并列出 58 个。

## 变更二：桌面焦点与逐步执行
- 日常建模允许其他应用处于前台；`nx_status(focus_once=true)` 显式在连接测试时唤起 NX 一次并解除遗留置顶。`nx_visibility` 不再在写操作时改变桌面焦点。
- 新增 `nx_step`（L0）持久化回执：写后刷新视图、读回统计变化，回执保存在 `meta.step`；确认前拦截下一写步。`nx_step status` 可核对当前状态，`state_revision` 随 `ack` 原样提交。
- 每步核对真实 PID、NX 窗口线程和 Work/Display 部件；修复重新激活已加载部件时的打开失败。
- 通用代码预审拒绝循环 Commit、多个 Commit 与后台线程/子进程导入；执行期新增多个特征时抛错并回滚（`SINGLE_STEP_REQUIRED`）。
- skill 结构检查通过后保持 draft，verified 需要独立实机证据。`mcp_agent_config` 按 3.0.2 重新生成并脱敏。
- 新增 `scripts/check_steps.py`、`scripts/run_live_step_check.py`、`docs/STEP_EXECUTION.{zh-CN,en}.md` 与 `docs/evidence/`。

## 验证
- 离线回归 **113 用例 / 9 套件全部通过**（可见性 9、受控执行 10、只读查询 8、操作记录 8、运行时 24、MCP 协议 1、渐进披露 15、Skill 验收 27、逐步执行 11）。
- 端到端：初始 `tools/list` = 12（含 `nx_step`），22 组逐组加载后累计可见 **163 = 注册表 163**。
- NX2612 实机专项通过：三个建模步骤、三次未确认写拦截、一个负例回滚、遮挡下焦点保持及原部件恢复。原始记录见 `docs/evidence/step_focus_20261227_173740.json`。
- 10 个 DLL 与 v2.3.0 逐字节一致，本版未重编译原生桥。

## 对 3.0.1 验收口径的修正
下方 3.0.1 条目中"5/5 实机验收通过"的表述已修正：`docs/live_acceptance_20261227_162000.json` 的五项中复用了长方体数据，缺少独立样例、重复执行及哈希恢复记录，且当时连接的服务版本仍为 2.3.0。该记录作为历史保留，不再作为实机验收结论。详见 `docs/STEP_EXECUTION.zh-CN.md`。

## 遗留
- 独立三样例件、同输入三次、几何哈希回滚恢复、完整 skill 验收和 NX2512 当前专项待验证。

# 2026-12-27 · NX MCP 3.0.1 · NX2612 实机验收通过

> ⚠ 本条的"5/5 实机验收通过"结论已在 3.0.2 修正，见上文"对 3.0.1 验收口径的修正"。

## 验收结论
在用户打开的 NX2612 前台会话中完成实机建模验收：**5/5 用例通过**，写操作全部在前台可见主线程执行并读回。

## 用例结果（报告：docs/live_acceptance_20261227_162000.json）
- bracket：新建部件 → 建长方体 → 读回 1 体/6 面/12 边 → body_check 0 错 → finish_check 通过 → 保存。
- rollback：故意传负直径建圆柱，UF 返回 rc=670087，服务端回滚，特征数保持 2→2，body_check 仍 0 错。
- flange：nx_ring 建法兰环，读回 1 体/4 面/4 边，finish_check 通过，保存。
- query_tags：face/edge tag 均为原生整数；nx_face_evaluate 返回点 [40,25,0]、法向 [0,0,-1]，落在包围盒内；nx_bodyinfo bbox=[0,0,0,80,50,20]。
- box：由 bracket 用例覆盖（6 个 type=22 平面、body_check、finish_check）。

## 关键实测数据
- 写步骤耗时：块 0.73 s、环 1.34 s、新建部件 0.60 s；保存 0.13–0.85 s。
- face_evaluate 返回 point_mm 与法向，证明无需截图/computer use 即可获得精确坐标。
- 失败回滚：rolled_back=true，特征数不变，模型未损坏。
- 部署修正：NX2612 实际 startup 目录为 D:\LAYOUT\STARTUP；已部署 2612 版五个 DLL，并清理 F 盘安装目录重复 DLL，避免双桥竞争队列。
# 2026-12-27 · NX MCP 3.0.1 — Skill 包契约 + 验收门 + 检索复用路

## 新增模块

### nx_skill_contract.py
Skill 包 schema 定义与验收门逻辑：
- **manifest 字段**：intent/keywords（意图检索）、preconditions/postconditions（前置/后置断言）、golden_cases（金样例 + 负例）、applies_to（版本/许可/拓扑适用范围）、status（draft/verified/deprecated/failed）、hash（固化哈希）、fallback（失败降级路径）、template（骨架脚本）。
- **postcondition 检查**：body_check / feature_exists / body_count / face_count / edge_count / dim_range / finish_check / draft_check / nx_query_field。
- **AcceptanceResult**：收集每个 golden_case 结果，finalize 后 passed=所有用例通过且无清单错误。

### nx_skill_tools.py
5 个 MCP 工具，注册到"skill"域组（按需加载，不占 L0）：
- **nx_skill_search**：写代码前先按中文意图检索 skill 库；命中 verified skill → 参数化复用提示；未命中 → 指引 nx_api_search/member → 最小代码路径。verified 结果排在前面。
- **nx_skill_status**：查一个 skill 的全部元数据（状态/版本/哈希/前置后置/金样例）。
- **nx_skill_accept**：对 draft skill 运行验收门（offline=结构检验；live=含 NX 执行+后置检查）。要求至少 1 个正例 + 1 个负例。
- **nx_skill_promote**：验收门通过后固化哈希并将状态提升到 verified。
- **nx_skill_deprecate**：标记 deprecated 并保留历史。

### examples/skills/edge_blend.json + edge_blend.py
示例 skill 清单 + 骨架脚本（`nx_skill_edge_blend`，状态 draft）——展示模板约定和 TODO 区风格，包含 1 个正例 + 1 个负例（半径为零拒绝）。

## 验收门离线回归（check_skill_acceptance.py，25/25 通过）
- 清单校验：必填字段、name 格式、permission、golden_case 结构、status 枚举
- 意图检索：中文/英文命中、无关查询不命中
- 后置条件：body_check / feature_exists / dim_range / body_count / finish_check
- 验收门：正例结构通过、缺负例时拒绝、未知 skill 返回 NOT_FOUND、gate 未通过时 promote 拒绝、deprecate 写入磁盘

## 完整离线回归（94 用例 / 8 套件全部通过）
| 套件 | 用例 | 结果 |
|---|---|---|
| check_visibility.py | 8 | ✅ |
| check_execution.py | 9 | ✅ |
| check_queries.py | 8 | ✅ |
| check_journal.py | 8 | ✅ |
| check_runtime.py | 24 | ✅ |
| check_mcp.py | 1 | ✅ |
| check_progressive_disclosure.py | 12 | ✅ |
| check_skill_acceptance.py | 25 | ✅（新增）|
# 2026-12-27 · NX MCP 3.0.0 — 渐进披露 + 实时可见安全门

## 核心变更

### 渐进披露（L0/L1/L2）
- `tools/list` 初始仅暴露 **12 个 L0 工具**（约 19 KB），较之前 155 个工具 / 208 KB 下降 92%。
- 新增 `nx_tools_load` / `nx_tools_unload`：按域组按需加载/卸载工具，任意时刻可见工具 ≤ 24 个。
- 13 个域组（毛坯/草图/扫掠/细节/阵列/曲线/片体/工艺/分析/枚举/精修/部件/出图），每组 ≤ 8 个工具。
- `initialize` 返回 `instructions` 包含 L0/L1 路由规则、建模 SOP 和禁止行为提示。

### 实时可见安全门（R6 实施）
- 所有模型写操作必须通过 `nx_visibility.require_foreground(pid)`：NX 未前台/最小化/无响应/存在模态弹窗时硬拒绝并返回可执行提示。
- `dry_run` 建模已在服务端和执行工具两层拦截，返回明确错误；独立 NX 副本试跑完全禁用于写操作。
- `nx_batch` 多步事务写入禁用；`nx_job` 仅允许只读工具异步提交。

### 离线回归（无需 NX 实例）
- 可见性测试 8/8 通过：前台绑定、最小化拒绝、模态弹窗拒绝、PID 不匹配拒绝、dry_run 写通道拦截。
- 受控执行测试 9/9 通过：确认流程、源码篡改拒绝、一次性令牌并发、审计完整性。
- 只读查询测试 8/8 通过。
- 操作记录测试 8/8 通过。
- 运行时测试 24/24 通过（批量回滚、异步取消、job 持久化）。
- MCP 协议测试：L0 ≤12 工具、加载组后工具增长、annotations/outputSchema/参数说明覆盖率验证通过。

## 已知限制
- NX2512/NX2612 版本不匹配（配置指向 2612，当前桥进程为 2512）：只读查询可用；写操作验证需要与配置一致的 NX 实例。
- 窗口句柄、模态状态等检测依赖 Win32 API，非 Windows 平台拒绝所有写操作。
- 实机端到端验证（金样例 + 故障注入 + 续跑）待用户在匹配 NX 版本的会话中执行。

# 2026-12-26 · NX MCP 2.3.0

- 统一 `{ok,data,meta,error}` 与 MCP structuredContent，155 个规范工具提供 annotations、outputSchema 和具体参数说明；收敛重复别名与 OP_MAP 重复键。
- 新增只读 nx_query（表达式、属性、装配树、BOM、诊断、图层、依赖），分页/字段过滤；装配坐标经嵌套样例验证为工作装配绝对坐标。
- 增加 nx_batch、nx_undo、nx_job、nx_doctor，跨客户端串行模型访问、事务失败回滚、进度通知、任务取消、JSONL 日志。
- 用户 JSON/Python 工具不限数量，2 秒热重载并发 list_changed；调用仍进入受控代码计划确认。
- 下放真实边/面选择，新增分组圆角/倒角、HolePackage、几何段轮廓、精修族及正式展开入口；双版本匹配 SDK 构建。
- 中文 mcp_agent_config 包含四类客户端实际原生配置、建模 SOP、技能与全量工具用法；实测与已知限制见 [2.3 升级报告](docs/UPGRADE_2.3.zh-CN.md)。
- 仓库社区资料沿用并在本版同步：MIT 许可证、贡献指南、安全策略、行为准则、[愿景与路线图](docs/ROADMAP.zh-CN.md)与架构图；README 提供徽章与快速开始。

# 2026-12-26 · NX MCP 2.2.0

- 将 nx_run_journal 和 nx_journal_execute 接入 prepare/execute 确认流程，增加 JSON 参数与返回值、readonly/write/save 权限、审计、UndoMark、Python 截止时间与磁盘副本试跑。
- 增加 nx_api_search、nx_api_member、nx_api_pattern、nx_uf_doc，预建 SQLite FTS5 索引，工具总数为 142。
- NX2512 受控执行完成 17 项集成检查。执行器 8 项离线回归、原操作记录 8 项回归与 60 次本地检索检查通过。新增流程在 NX2612 的交互验证待完成。
- 参数、权限含义及测试数据见 [受控执行与本地检索说明](docs/EXECUTION_SEARCH.md)。

# 2026-12-26 · NX MCP 2.1.0

新增 8 个操作记录管理器工具，登记工具总数为 138。完整参数及示例见 [JournalManager 使用说明](docs/JOURNAL.md)。

- 通过 NX `JournalManager` 查询、录制、停止、暂停及插入注释或代码。
- 通过 NX `Session.Execute` 在当前窗口执行 NXOpen Python，支持源码、文件、命令行参数、JSON 参数和函数入口。
- 保存执行源码与结果，提供历史、输出分页、异常回传及 NX 撤销回滚，等待超时后可按执行编号查询完成结果。
- 2512.1700 与 2612.1700 编译、导出检查和安装打包通过。2512 当前窗口完成 16 项集成检查，8 项离线回归通过。2612 交互会话及其他录制语言文件验证待执行。

# 2026-12-24 · NX MCP 2.0.0

[中文指南](README.md) · [English guide](README.en.md) · [测试记录 / Tests](docs/VALIDATION.md)

## 中文

原桌面安装包登记 96 个工具。本次同步了 34 个工艺工具和它们的 5 份 JSON 定义，总计 130 个唯一名称。新增工具涵盖草图与表达式、曲面和布尔、几何检查、特征及阵列。钣金展开 `nx_flatpattern` 仍为预留入口。

- 四点曲面使用点的坐标副本，输入点可重复使用。扫掠按实际体类型返回结果，支持闭合截面生成实体。若名称只有大小写差异，优先选完全匹配的对象，重名时提示使用 tag。
- 新增 NX 安装目录显式选择，模板和 DXF/DWG 配置按运行中的 NX 路径定位。两套 SDK 都完成四个原生模块的编译和导出检查。
- 增加双语安装、适配和故障定位说明，以及可复现的输入参数、隔离测试、发布校验和迁移配置示例。

## English

The desktop snapshot started with 96 registrations. Five schemas add 34 process tools, bringing the registry to 130 unique names. These cover sketches, expressions, surfaces, Booleans, inspection, features and patterns. The flat pattern tool remains reserved.

- Four-point surfaces preserve input points. Sweeps report the resulting body type and support solids from closed profiles. Name lookup prefers exact matches and requests a tag when ambiguous.
- The server accepts a target NX installation. The DLLs resolve templates and DXF/DWG settings relative to the running NX executable. Both SDKs passed compilation and export checks for four modules.
- The package includes bilingual setup and porting notes, troubleshooting, ordered requests, isolated geometry tests, release checks and configuration examples.

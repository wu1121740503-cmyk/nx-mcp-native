# NX MCP 2.3 升级、迁移与实测

> 本页记录完整本地环境的升级与实测。GitHub 公开附件使用项目模式库，且现场展开需要额外测厚模块；请同时阅读[公开发行差异与依赖](PUBLIC_DISTRIBUTION.zh-CN.md)。

本版面向本地 Windows NX 建模工作流。实际 `tools/list` 登记 **155 个规范工具**，旧重复名称保留为兼容别名；用户扩展不计入该数字。155 个规范工具的 `annotations`、顶层参数说明及 `outputSchema` 覆盖率均为 100%。这表示接口契约齐备，不表示所有工具及所有参数组合均已通过实机验收。

粗坯走固定工具，细节先查 API 签名，再走受控 NXOpen Builder。精确定位使用几何与拓扑查询，按“读 tag → 约束草图 → 主特征 → 细节 → `nx_body_check` + `nx_draft_analysis` → 验收保存”形成闭环。[完整建模 SOP](建模SOP.md)与[中文客户端配置包](../mcp_agent_config/README_中文.md)随发布包提供。

## 12 项升级映射

| 用户要求 | 2.3 实现与入口 | 使用边界 |
| --- | --- | --- |
| 1. 通用只读查询 | `nx_query` 支持 `expressions`、`attributes`、`assembly`、`bom`、`diagnostics`、`layers`、`dependencies`；`offset/limit/fields` 分页与字段投影，按真实 tag 限定对象 | 不执行调用者代码，不自动加载组件、更新或保存。诊断枚举是 `diagnostics`，不是 `failures` |
| 2. 原生 JSON 与工具契约 | 所有公开调用统一 `{ok,data,meta,error}`；历史数字/布尔及体、面、边的拼接记录在协议边界转为结构化字段；155 项均提供注解、参数说明与返回 schema | 名称、路径、表达式和受控代码主动返回的字符串保持字符串；不要全局把数字形状的字符串强转为数字 |
| 3. 去重、事务、撤销与长任务 | 规范工具名去重，`nx_batch` 建立单部件 UndoMark 事务，`nx_undo` 支持按事务标记撤销，`nx_job` 支持提交/状态/结果/列表/取消及 MCP `notifications/progress` | 事务不包含保存、导出、开关件或任意脚本；取消在工步边界生效，不能强杀交互 NX 原生调用 |
| 4. 用户级热插拔 | `nx_extension` 提供中文模板、列表与重载；用户 JSON 清单 + Python handler；扫描目录不设置旧版 10 个工具名额；自动发现文件变化并发 `tools/list_changed` | 名称使用 `nx_user_` 前缀；脚本必须位于扩展目录；调用先产生受控计划，仍需确认，不在加载清单时执行代码 |
| 5. 正式钣金/现场展开入口 | `nx_flatpattern` 接入 `FlatPatternBuilder`；`nx_unfold` 调用随包分发的现场 `NxUnfoldBtn` 模块；`nx_hem` 封装现场压死边展开算法 | 需要正确面/边与工艺输入；`nx_hem` 展开既有压死边，不是新建压死边。钣金许可及现场金样适用性须单独核验 |
| 6. 中文客户端配置 | `mcp_agent_config` 提供 Claude Code、Copilot、OpenCode、Codex 的中文规则、技能、实际客户端格式和完整 155 工具参数用法；由当前注册表生成 | 通用 `mcp.json` 便于审阅，实际读取文件因客户端而异；合并对应模板，不覆盖其他服务配置 |
| 7. 自检、日志与可复现基准 | `nx_doctor` 检查桥、版本、DLL、索引、扩展及契约覆盖；按日 JSON 行日志；离线、公开 MCP 与独立原生回归脚本分层记录 | 自检健康不等于模型工艺合格；不把编译通过计为建模成功，不虚构内置工具对照基准 |
| 8. 受控代码与本地 API 检索 | `nx_run_journal` 与 `nx_journal_execute` 共用 `prepare/execute/result/audit`、`args`、JSON 返回、权限等级、UndoMark、回滚、超时及副本试跑；`nx_api_search/member/pattern`、`nx_uf_doc` 使用 SQLite FTS5 本地检索 | 执行的是受信任本地脚本，不是安全沙箱。确认绑定具体计划；源码/目标/模型状态变化会使计划失效；本机 SDK 签名仍需核对 |
| 9. 客户端建模规则 | 禁止把旧版全边同半径 `nx_blend` 用于外观圆角；外观圆角、倒角、沉头/埋头孔默认使用受控原生 Builder；强制工序与验收检查写入中文 SOP/技能 | 规则指导模型选择工具，不能替代操作者对造型和制造意图的验收 |
| 10. 下放选择粒度与参数化轮廓 | `nx_blend` 使用 `EdgeBlendBuilder`，支持真实边、相切链、分组及变半径点；`nx_chamfer` 支持真实边及非对称组；`nx_hole` 使用 `HolePackageBuilder`；`nx_profile/extrude/revolve` 接受几何段、曲线或草图 tag；草图支持几何、约束、尺寸 | 全边必须显式 `all_edges=true`；tag 必须重新查询。新版变半径 `t` 为 0..1，旧 `nx_blend_variable` 位置仍为 0..100 百分比 |
| 11. 精修特征族与复合工步 | 新增/强化 `nx_rib`、`nx_boss`、`nx_draft_groups`、`nx_shell_groups`、`nx_pattern_points`、`nx_thread`、`nx_bead`；`nx_dressup` 逐组试半径；`nx_finish_check` 汇总；写操作返回特征及数量变化和体检查摘要 | `nx_dressup` 候选失败后回滚再试，任一组完全失败则整体回滚；自动选到可构建半径不等于设计半径正确 |
| 12. 初始化指令与正确用法 | MCP `initialize` 返回中文 `instructions`，包含 SOP、工具选择、确认边界、真实 tag 和失败处理；工具描述增加单位、默认值、示例/反例 | 客户端应使用当前 `tools/list`；旧缓存需要刷新。新增扩展数量及本机版本会影响实际工具列表 |

## 迁移旧客户端和脚本

### 统一返回值

调用方先判断 `ok`，在 `data` 取数据，在 `meta` 取分页、请求、耗时及版本信息。失败时读取 `error.code/message/hint`；成功时 `error=null`。MCP 响应同时提供结构化内容与 JSON 文本，业务层不再解析竖线拼接字段。

```json
{
  "ok": true,
  "data": {"count": 4, "items": []},
  "meta": {},
  "error": null
}
```

上例只演示封装形状，具体 `data` 字段以工具返回为准。将旧的 `result`/顶层数据读取改为对应 `data` 路径；将 `"count":"4"` 的字符串比较改为数值比较。不要把 tag 拼入字段名，也不要按显示顺序猜边号。名称为 `"001"`、表达式文本或代码主动返回的 `"4"` 仍须按字符串处理。

### 规范工具名和参数

| 旧兼容名 | 新代码使用的规范名 |
| --- | --- |
| `nx_iset` | `nx_iset_linear` |
| `nx_boolean_unite` | `nx_unite` |
| `nx_boolean_subtract` | `nx_subtract` |
| `nx_mirror_body` | `nx_process_mirror_body` |

兼容别名仍可路由，但不会在 `tools/list` 重复占位。不同容差或行为的工具不强行合并。重新获取真实 tag 后按实时 schema 组装输入，尤其不要将体 tag 传给边、面或曲线参数。`nx_blend` 不再以省略选边暗示全边圆角；确需全边时明确用户意图并传 `all_edges=true`。

`nx_query` 的七个 `kind` 为 `expressions/attributes/assembly/bom/diagnostics/layers/dependencies`。字段投影只接受该类查询白名单，不能传 Python 表达式。`assembly` 返回带 `parent_tag/depth/path` 的平面树；`position/orientation` 已包含祖先变换，`meta.coordinate_system="work_part_absolute"`，长度采用工作部件单位。无旋转的父位移 `[10,20,30]` 与子相对位移 `[5,6,7]` 已实测得到 `[15,26,37]`，调用方不得再次叠加父变换。`bom.occurrences` 是按原型与引用集统计的结构出现次数，不代表 Teamcenter 物料数量；未加载件及被抑制件的覆盖范围要查看元数据。

### 代码入口和用户扩展

旧脚本直跑流程改为：先 `action=prepare` 提交 `code` 或 `file`、`args`、`permission`、超时和目标；展示返回的具体计划，取得用户确认；再原样提交 `approval_id/confirmation` 并记录真实 `confirmed_by`。确认有效期和一次性消费由执行器检查，禁止助手冒充用户确认。`readonly` 成功后撤销 NX 可撤销改动，`write` 成功保留模型，`save` 才允许声明的保存。失败与未知状态先查 `result/audit`，不要直接重发写操作。[完整参数与权限说明](EXECUTION_SEARCH.md)。

用户扩展默认目录为 `%LOCALAPPDATA%\nx-mcp\extensions`，可用 `NX_MCP_EXTENSIONS_DIR` 指定。先调用 `nx_extension {"action":"template","name":"nx_user_model_stats"}` 生成中文示例，修改 JSON 输入 schema 和同目录 Python `main(args)`，再重载或刷新列表。用户工具调用生成受控执行计划；后续使用同一确认执行流程。不要将用户文件写入包内 `src/native` 代替扩展目录。

## 安装、切换版本和回退

1. 保存工作，退出 NX 和 MCP 服务，备份当前启动桥、整个 `%LOCALAPPDATA%\nx-mcp` 运行目录及客户端配置。保留用户 `extensions`、执行审计和日志；不要通过覆盖运行目录丢失这些数据。
2. 读取目标 `NXBIN\ugraf.exe` 的文件版本，以同版本 SDK 编译/选用 DLL。`build/<版本>` 优先，找不到才使用 `bin/<版本>`；不同版本不得混搭。详见[版本适配说明](VERSIONS.zh-CN.md)。
3. 在包根目录执行 `scripts/stage.ps1`，使用一个尚不存在的目标目录。它只生成待安装文件并检查契约，不会自动替换正在运行的 NX。展开模块、Python 文件、API 索引和所有 `process_*_tools.json` 应随同一版本部署。

```powershell
$nx = 'D:\Program Files\Siemens\DesigncenterNX2512'
.\scripts\stage.ps1 -NxBase $nx -Destination 'C:\NX-MCP-stage-2.3-2512'
```

4. 将生成目录的 `startup/NxMcpBridge.dll` 安装到目标 NX 的 `UGII/startup`，将 `nx-mcp` 内文件部署到当前用户运行目录，保留用户状态。正式展开入口还需同版 `NxUnfoldBtn.dll` 及 `unfold.ini`。按照[主安装说明](../README.md)处理现场加载策略。
5. 仅合并所用客户端的 nx 服务段，更新 `NX_MCP_NX_BASE` 和服务器绝对路径。客户端规则和技能也随本版更新；配置包区分 Claude、Copilot VS Code/CLI、OpenCode V1/V2、Codex 的实际格式。
6. 从目标版本启动 NX，同一用户桥队列保持一个目标实例；重新连接 MCP。先 `nx_locations`、`nx_status`、`nx_doctor`，确认实际运行 `ugraf.exe` 路径、工作部件和版本，再在测试副本运行金样。只有 `tools/list` 通过不足以证明在线桥已升级。

回退时同样先退出 NX/MCP，成套恢复备份的启动桥、运行文件和客户端配置，再核对 `nx_status`。切换 2512/2612 时重新生成并部署相应套件，不能只改环境变量声称完成双版本验证。模型 Undo 不能恢复已覆盖的磁盘文件；用户保存与导出应有独立备份。

## 验证范围与耗时口径

以下是本次已执行的验证分组；分组有覆盖重叠，不能相加冒充“全部工具验收率”。公开 MCP 回归实际跨越 stdio、Python 服务、队列和 NX 主线程。独立原生回归绕开 MCP 传输，只测 DLL 导出调用；编译记录、原生记录和公开接口记录分别报告。

| 分组 | 已通过 | 范围 |
| --- | ---: | --- |
| 运行时离线回归 | 24/24 | JSON 兼容转换、事务引用/回滚、job 持久化/取消/进度、扩展数量与热重载 |
| 只读查询离线回归 | 8/8 | 类型、字段投影、分页、查询固定源码及参数边界 |
| 受控执行离线回归 | 8/8 | 确认、权限、快照、令牌并发、JSON 参数与审计 |
| 操作记录离线回归 | 8/8 | 源码/文件/参数、输出分页、记录与超时路径 |
| 本地 API 检索检查 | 60/60 | 签名/成员/模式/UF 结果与本机检索耗时 |
| NX2512 公开 MCP 主回归 | 26 项检查通过 | 自检、七类查询、事务、撤销、job/进度/取消、15 个扩展及热重载 |
| NX2512 装配公开 MCP 回归 | 8 项检查通过 | 嵌套绝对坐标、BOM 出现次数、引用集及抑制覆盖 |
| NX2512 最新补充回归 | 4 项检查通过 | 单个可见事务撤销及受控写入摘要 |
| NX2512 stdio 金样例 | 39/39（100%） | 3 次重复的固定粗坯、受控执行、精确几何、体检查、拔模及预期失败回滚，另含初始化与准备项 |

上述在线回归结束后，原工作部件恢复为原 tag `82314`，修改标志 `modified=false`。基准只在临时测试件中建模，不以成功打开文件代替质量检查。

### NX2512 公开 stdio 金样例耗时

测量为请求发出至响应收到的墙钟毫秒数，含 Python、队列及 NX 处理；每项重复 3 次，初始化/开件项目除外。`prepare` 和 `execute` 分开记录；人工确认耗时不在机器计时中。API 查询预热不计入。

| 样例 | 成功/总数 | 中位 ms | P95 ms | 最大 ms |
| --- | ---: | ---: | ---: | ---: |
| `nx_api_search` | 3/3 | 1.606 | 2.308 | 2.308 |
| `nx_api_member` | 3/3 | 2.522 | 2.604 | 2.604 |
| `nx_api_pattern` | 3/3 | 2.425 | 2.615 | 2.615 |
| `nx_uf_doc` | 3/3 | 1.803 | 1.822 | 1.822 |
| 固定粗坯 | 3/3 | 730.616 | 733.592 | 733.592 |
| 代码 `prepare` | 3/3 | 627.338 | 628.441 | 628.441 |
| 确认后代码 `execute` | 3/3 | 630.317 | 748.486 | 748.486 |
| 精确几何 | 3/3 | 245.179 | 245.179 | 245.179 |
| 体检查 | 3/3 | 243.893 | 244.788 | 244.788 |
| 拔模采样分析 | 3/3 | 245.743 | 246.022 | 246.022 |
| 预期失败并回滚 | 3/3 | 745.671 | 752.791 | 752.791 |
| 回滚后几何核验 | 3/3 | 1253.344 | 1375.200 | 1375.200 |

简单脚本的本次确认后执行往返小于 1 秒；这不承诺任意 Builder 的运行时间。没有在相同环境、相同输入和相同计时口径下测量“内置 38.7 秒”对照，不能据此发布加速倍数。上述 API 样例低于 100 ms 也不是所有全文查询或冷盘读的上界。

### 双版本原生 Builder 金样例

<!-- NATIVE_GOLDEN_RESULTS_START -->
| SDK 文件版本 | 建模场景 | 全部场景 | 建模原生调用中位 ms | 建模原生调用最大 ms | 完整独立进程 s |
| --- | ---: | ---: | ---: | ---: | ---: |
| 2512.1700 | 29/29（100%） | 34/34 | 19.075 | 1778.792 | 37.494 |
| 2612.1700 | 29/29（100%） | 34/34 | 38.346 | 1738.493 | 36.501 |

每版另含只读检查 1 项、失败回滚 1 项、预期参数拒绝 3 项；这些项目不混入建模成功率。原生调用计时仅包围 C 导出，不含 NX 启动、夹具构造、MCP 往返及清理。最长用例均为现场轮廓展开，因此没有“所有操作小于 1 秒”的结论。当前五 DLL 的 SHA-256 与原始结果逐个匹配；逐项数据见[原生金样例表](NATIVE_GOLDEN_2.3.md)。NX2612 尚未执行与上表同等范围的交互 MCP stdio 回归。

测试覆盖轮廓线/弧/样条/圆角、拉伸/旋转、真实边与分组/相切链/变半径圆角、非对称倒角、简单/沉孔/埋头/通孔/表驱动螺纹孔、逐组半径试跑、局部抽壳、多面拔模、符号外螺纹、凸台、点位阵列、精修检查、显式薄板钣金转换、现场展开、180°压死边展开、压筋和加强筋。加强筋额外核对唯一目标体、新特征体归属、最终 12 面/30 边以及体检查。

覆盖界限：FlatPattern 为普通薄板显式转换；unfold 为平面板轮廓；hem 为构造 0.8 厚的 180°闭合返边；thread 为符号外螺纹及表驱动直螺纹孔；bead 为圆截面与 formed 端部。详细/内/锥螺纹、其他压筋截面/端部及企业实际材料工艺未测。符号螺纹及独立曲线可能不新增实体，未执行的实体检查返回 `passed=null/status=not_checked`。
<!-- NATIVE_GOLDEN_RESULTS_END -->

### 副本试跑与本地状态

已保存独立测试件的 `dry_run` 写入通过：副本生成 1 个体，真实体检查通过，交互测试件仍为 0 个体，原用户工作部件及修改标志恢复。完整往返 **33438.392 ms**，其中副本内执行 **448.049 ms**；前者包含独立 NX 启动，须与进程内执行分别报告。

本机活动目标为 NX2512。已同步 Python 服务、六份定义、同版 `NxProcessTools/NxUnfoldBtn` 及索引，并保留现场已有 `NxAnalyze/NxStep`、启动桥与 `unfold.ini`；它们的实际状态由最终 `nx_doctor` 记录，不把文件同步称为冷启动全套验收。两版完整安装包均包含同版五 DLL，正式整套替换须在退出 NX/MCP 后执行。旧长驻 MCP 客户端需要重新连接才加载新注册表。

## 复现方法

从包根目录运行离线检查，不要求 NX 在线。检索索引须已生成；重新建库使用自己的授权本地 API/UF 资料。

```powershell
python -B .\scripts\check_runtime.py
python -B .\scripts\check_queries.py
python -B .\scripts\check_execution.py
python -B .\scripts\check_journal.py
python -B .\scripts\check_api_search.py
```

在线回归会创建临时测试件；先保存用户工作，确认桥进程路径和目标版本。以下两个允许参数只授权脚本内置的金样例代码，不构成对任意后续脚本的确认。输出目录必须是新目录。

```powershell
python -B .\scripts\benchmark_golden.py --nx-base 'D:\Program Files\Siemens\DesigncenterNX2512' --allow-live-write --confirm-test-code --repeat 3 --output '.\reports\stdio-2512-new'
python -B .\scripts\check_upgrade23_live.py --nx-base 'D:\Program Files\Siemens\DesigncenterNX2512' --allow-live-write --output '.\reports\public-2512-new'
python -B .\scripts\check_upgrade23_assembly.py --nx-base 'D:\Program Files\Siemens\DesigncenterNX2512' --allow-live-write --output '.\reports\assembly-2512-new'
```

`benchmark_golden.py` 保存 `result.json`、`records.jsonl`、`stdio.jsonl`、`tools.json`、`server-stderr.log` 与中文实测表，并核对原件恢复。另有完全独立的原生 Builder 回归，不接管交互 NX：

```powershell
python -B .\scripts\benchmark_native_golden.py --version 2512 --output '.\reports\native-2512-new'
python -B .\scripts\benchmark_native_golden.py --version 2612 --output '.\reports\native-2612-new'
```

原生脚本内的安装目录与本机布局对应，换机器需先适配 `VERSIONS`；DLL 必须来自该 SDK 的同版本构建。该计时排除 NX 启动、fixture 建立与清理，不能与 stdio 表直接比较。

## 已知限制和交付验收

- 查询覆盖当前工作部件及已加载信息；装配不自动加载未加载组件。`max_depth` 截断、不可读属性及抑制状态须查看元数据和 `read_errors`。依赖为特征/表达式直接依赖，不是跨全部外部文件的传递闭包。
- 几何查询提供模型坐标、拓扑、面求值和距离，无需截图猜测，但标签随会话和模型修改变化。拔模为采样，BOM 为结构统计，`nx_finish_check` 为完整性检查，均不能替代设计/制造验收。
- 受控执行面向受信任本地脚本；静态审查和 UndoMark 不构成 Python 沙箱。原生 NX 调用未返回时无法由 Python 强制中断；等待超时后先查终态。模型 Undo 不恢复文件保存、网络和其他外部 I/O。
- API 索引取自包内的 NX2512 文档快照和项目知识库，检索返回来源；它不会实时解析目标 SDK。NX2612 新增或变更的签名须以本机对应版本 SDK 为准。
- `dry_run` 在独立 NX 运行已保存磁盘副本，不含当前未保存修改。装配需先克隆完整依赖；不把复制单个 `.prt` 当成完整装配沙箱。独立 NX 启动耗时和许可占用应单独计入。
- `nx_flatpattern`、`nx_bead` 等要求相应 Sheet Metal 功能许可与适用输入。`nx_unfold/nx_hem` 现场模块已包装，但企业材料、厚度、K 因子、回弹和工装等仍需现场金样；`nx_hem` 不创建新压死边。
- NX2512/2612 的编译、独立原生与公开 MCP 验证范围必须分别阅读。未执行的版本/参数组合明确列为未验证，不能由 SDK 编译成功推断全部运行行为。
- 发布时验收同版本 DLL 套件、全部 Python 模块、`src/native` 定义、API 索引、现场展开模块/配置、中文规则和回归原始记录；保留旧套件以便完整回退。

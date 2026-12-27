# NX MCP | 用自然语言操作 Siemens NX
[![Release](https://img.shields.io/github/v/release/wu1121740503-cmyk/nx-mcp-native)](https://github.com/wu1121740503-cmyk/nx-mcp-native/releases)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/platform-Windows%20x64-0078D6)](#安装与升级)
[![Siemens NX](https://img.shields.io/badge/Siemens%20NX-2512%20%C2%B7%202612-009999)](docs/VERSIONS.zh-CN.md)
[![MCP tools](https://img.shields.io/badge/MCP%20tools-163-8A2BE2)](docs/TOOLS.md)

> **GitHub 公开版说明：** 随包检索库仅含项目文档与 FAQ。NXOpen/UF 签名须在本机导入参考资料；现场 `nx_unfold` 另需测厚模块。先阅读[公开发行与依赖说明](docs/PUBLIC_DISTRIBUTION.zh-CN.md)。[中文发布说明](RELEASE_NOTES_v3.0.2.zh-CN.md) · [English release notes](RELEASE_NOTES_v3.0.2.en.md)。

从源码构建时，先运行 `python -B scripts/build_api_index.py --patterns-only` 生成项目模式库，再运行下文的 build/stage。若需完整 API 签名，按导入说明先使用自己的参考资料建库。预构建公开安装包已附项目模式库。

[English](README.en.md) · [跨版本适配](docs/VERSIONS.zh-CN.md) · [工具索引](docs/TOOLS.md) · [本次更新](RELEASE_NOTES_v3.0.2.zh-CN.md) · [实机记录](docs/STEP_EXECUTION.zh-CN.md) · [验证记录](docs/VALIDATION.md) · [愿景与路线图](docs/ROADMAP.zh-CN.md)

Windows x64 · MCP stdio · 163 canonical tools · [English installation and NX version guide](README.en.md)

将支持 MCP 的客户端连接到本机 NX，通过 NXOpen 和原生桥读取几何、建立特征与检查模型。请求在已运行的 NX 界面线程执行。面、边、体的 tag、包围盒、法向和曲面求值可直接用于精确定位。

## 3.0.2 更新

- 修复 v3.0.0 / v3.0.1 渐进披露的遗漏：58 个已注册工具未分配到任何域组，客户端看不到也调不到。域组从 14 个扩到 22 个，注册表 163 个工具全部可达，并新增回归用例防止再犯。
- 日常建模允许其他应用处于前台。连接测试可显式调用 `nx_status(focus_once=true)` 唤起 NX 一次并解除遗留置顶。
- 新增 `nx_step` 持久化回执。每个写调用同步完成一个逻辑步骤，刷新模型视图、读取变化并返回 `meta.step`；客户端汇报该步后用 `nx_step` 确认，随后才能提交下一写步。
- 步骤回执关联真实 NX PID、窗口线程和工作部件。工作部件与显示部件不一致时返回错误；修复了重新激活已加载部件时的打开失败。
- 通用代码执行保留 prepare/execute 审批。循环 Builder Commit、多个 Commit、后台线程及子进程建模在预审时拒绝，执行期检查新增特征数量。
- 默认工具面为 12 个 L0 工具。通过 `nx_tools_load` 加载所需域组，用 `nx_tools_unload` 释放工具清单。
- 提供 skill 意图检索、清单与输入结构检查。结构检查通过后仍保持 draft，verified 需要对应的实机证据。

[中文发布说明](RELEASE_NOTES_v3.0.2.zh-CN.md) · [English release notes](RELEASE_NOTES_v3.0.2.en.md) · [专项测试与证据](docs/STEP_EXECUTION.zh-CN.md) · [更新日志](CHANGELOG.md)

3.0.1 引入渐进披露（`tools/list` 初始只暴露 12 个 L0 工具，其余按域组用 `nx_tools_load` 按需加载）、写操作前台可见安全门和 Skill 包契约。[3.0.1 发布说明](RELEASE_NOTES_v3.0.1.md) · [实机验收卡](docs/LIVE_ACCEPTANCE_CARD.md)

2.3.0 增加统一 JSON 返回、规范工具的注解和参数说明、7 类只读查询、事务/撤销/异步进度、无限用户扩展热加载、细选边与 Builder 特征族、正式展开/压死边入口和中文客户端配置。[2.3 升级与实测](docs/UPGRADE_2.3.zh-CN.md) · [中文配置包](mcp_agent_config/README_中文.md) · [受控执行与本地检索](docs/EXECUTION_SEARCH.md)

## 第一次连接

> 调用 nx_status，汇报实际连接的 NX 实例与工作部件。再调用 nx_bodies、nx_features 读取摘要，查询过程中保持只读。

需要测试桌面激活行为时，额外调用一次：

```json
{"name":"nx_status","arguments":{"focus_once":true}}
```

NX 窗口应已打开、可响应、未最小化，且无阻挡的模态对话框。使用者可以切到浏览器、编辑器或其他应用，NX 的每步刷新与读回仍继续完成。

[客户端配置指南](docs/CLIENTS.md)提供 Codex、通用 JSON 和 mcporter 的接入方法。常见客户端的现成配置与技能包见[中文配置包](mcp_agent_config/README_中文.md)，曲面示例见[示例](docs/EXAMPLES.zh-CN.md)。

## 快速开始

1. 从 [Releases](https://github.com/wu1121740503-cmyk/nx-mcp-native/releases) 下载与本机 NX 文件版本一致的 `nx-mcp-v3.0.2-nx<版本>-win-x64.zip`，用附件中的 SHA-256 校验和核对后解压到可写目录（如 `C:\NX-MCP`）
2. 在包含 README 的目录打开 PowerShell，执行 `.\scripts\stage.ps1 -NxBase "<NX 安装根目录>"`，把 `stage\<版本>` 生成的五个 DLL、Python 模块与配置按[安装表格](#安装与升级)复制到位
3. 把生成的 `mcp.local.json` 中 `mcpServers.nx` 合并进客户端配置；启动 NX 后先用上方只读请求验证连接，再调用 `nx_doctor` 自检。重连后 `initialize.serverInfo.version` 应为 `3.0.2`

## 逐步建模

1. `nx_status` 核对当前实例，读取真实 tag，加载所需工具组。
2. 提交一个特征或一个同质工步。圆环等固定工具可在一次逻辑操作内使用多个原生特征。
3. 检查 `ok`、`meta.step.view_refreshed`、`created_features`、`delta` 和 `body_check`，向用户展示该步结果。
4. 原样提交当前步骤编号，确认回执。

```json
{"name":"nx_step","arguments":{"action":"ack","step_id":"<上一写调用 meta.step.step_id>"}}
```

5. 再查询目标对象并提交下一写步。`STEP_ACK_REQUIRED` 表示仍有待确认步骤，`STEP_STATE_CHANGED` 表示读回后模型发生了变化。

代码精修遵循 skill 检索 → API 签名查询 → 最小代码 → prepare 展示 → 用户审批 execute → 读回与步骤确认。固定工具用于标准毛坯与工艺步骤，外观圆角、复杂倒角和非标几何通过 NXOpen 原生 Builder 细化。

`nx_batch` 写入和正式建模的 `dry_run` 被拒绝。`nx_job` 用于只读查询。通用代码超时后应先查询结果与步骤状态，Python 无法在任意原生几何运算内部立即中断。

## 选择版本

| NX 的 ugraf.exe 文件版本 | 编译与测试记录 | 安装选择 |
|---|---|---|
| 2512.1700 | 五个 DLL 编译通过。2.3 公开 MCP 接口与临时模型回归已验证，具体覆盖见实测表；3.0.2 的交互专项测试待执行 | 使用同版本构建，按下面步骤连接 |
| 2612.1700 | 五个 DLL 编译通过。独立 NX 进程的原生金样例与桌面 MCP 验证分列记录；3.0.2 的桌面焦点与逐步执行专项在此版本完成 | 在 2612 单独启动后执行在线检查 |
| 其他更新包、版本或旧版 NX | 待适配 | 准备对应 SDK，按版本指南编译和验收 |

服务登记 **163 个规范工具**，默认展示 12 个 L0 工具，其余按 22 个域组用 `nx_tools_load` 按需加载；旧重复名称以兼容别名保留。数量表示接口注册范围，具体成功范围以测试记录为准。旧版历史记录见[验证记录](docs/VALIDATION.md)。

## 安装与升级

准备 Windows x64、可正常启动的 NX、Python 3.10 或更高版本，以及支持本地 stdio 的 MCP 客户端。Python 服务只使用标准库。安装与升级前，保存工作并退出 MCP 服务，备份原运行目录；替换已加载 DLL 时退出 NX。

1. 解压到可写目录，例如 `C:\NX-MCP`。在项目根目录打开 PowerShell，把下面路径换成包含 `NXBIN` 的 NX 安装根目录。命令会读取本机的文件版本。

```powershell
$nx = 'D:\Program Files\Siemens\DesigncenterNX2512'
(Get-Item "$nx\NXBIN\ugraf.exe").VersionInfo.FileVersion
python --version
```

2. 若包内有与文件版本一致的 `bin\<版本号>`，可直接执行下行。源码克隆或版本不匹配时，先按[编译与适配指南](docs/VERSIONS.zh-CN.md)生成 `build\<版本号>`。脚本优先采用本地构建。

```powershell
python -B .\scripts\build_api_index.py --patterns-only
.\scripts\stage.ps1 -NxBase $nx
```

3. 脚本在 `stage\<版本号>` 下生成安装文件，检查当前注册表、工具注解、参数说明和统一协议。按下表复制，保留相对目录结构。

| 安装内容 | 目标 |
|---|---|
| `startup\NxMcpBridge.dll` | 目标 NX 实际扫描的 startup 目录（安装目录，或由用户目录、定制目录配置指定的位置）。按现场 NX 加载策略部署，目录写入可能需要管理员权限 |
| `nx-mcp\` 内的全部文件 | 当前用户的 `%LOCALAPPDATA%\nx-mcp\`，保持 Python、四个动态库、`src\native` 和索引的相对路径 |
| `mcp.local.json` | 把其中的 `mcpServers.nx` 合并到客户端的同名配置段，保留其他服务。需要手写时参考[通用示例](config/mcp.example.json) |

同一个 NX 实例只配置一套桥接入口。部署时检查实际加载路径，重复加载多个桥可能造成共享队列竞争。DLL 的 NX 文件版本应与运行实例匹配。

4. 从目标版本启动 NX，等待主界面就绪。用同一 Windows 用户连接，确保只有一个 NX 实例在读取当前用户的队列。先在 PowerShell 做一次连接检查。

```powershell
python -B .\scripts\check_mcp.py --server "$env:LOCALAPPDATA\nx-mcp\nx_mcp_server.py" --nx-base $nx --live
```

5. 出现 `Connected to cpp_native` 后，重新加载客户端中的 nx 服务。更新 Python 后旧服务进程会继续保留启动时加载的代码，必须重新连接，`initialize.serverInfo.version` 应为 `3.0.2`。打开一个测试件副本，读取 `nx_bodies`，按[逐步建模](#逐步建模)创建第一个特征。

## 实测范围

NX2612 的交互会话已完成本版本的桌面焦点与逐步执行专项测试。

| 项目 | 结果 |
| --- | --- |
| 长方体、圆柱、圆环分别执行 | 体数量依次为 1、2、3，每步有独立回执 |
| 待确认时连续写入 | 三次请求均返回 `STEP_ACK_REQUIRED`，体数量保持原值 |
| 负直径圆柱 | NX 原始错误返回，回滚后体、面、边、特征数量保持原值 |
| NX 被其他窗口遮挡 | 各写步前后前台窗口句柄相同，NX 置顶标志关闭 |
| 执行位置与刷新 | 回读线程与 NX 主窗口线程一致，Work/Display 部件一致，视图刷新成功 |
| 原工作部件恢复 | 已恢复 |

离线回归 113 用例 / 9 套件全部通过，其中包含"每个注册工具必须可达"的守护用例。实机专项使用三个建模步骤和一个负例；独立三样例件、同输入三次、几何哈希回滚恢复和完整 skill 验收仍属于待验证范围。NX2512 本次改动的交互专项测试待执行。**数量与通过项不代表全部工具的参数组合均已实机验收。**历史记录按其版本与执行通道读取。[专项测试与证据](docs/STEP_EXECUTION.zh-CN.md) · [2.3 实测范围](docs/UPGRADE_2.3.zh-CN.md)

## 工具与 skill

- `nx_query` 查询表达式、属性、装配树、BOM、失败诊断、图层和依赖，支持分页与字段过滤。
- `nx_faces`、`nx_edges`、`nx_face_evaluate`、`nx_geometry_properties` 和 `nx_minimum_distance` 提供几何定位数据。tag 重新打开部件后需现场重查。
- `nx_run_journal` 支持 JSON args 与结构化返回、分级权限、审核、UndoMark、审计及错误回滚。
- `nx_extension` 支持 JSON/Python 用户扩展热加载。`nx_skill_search` 按意图查模板，离线结构检查通过后仍保持 draft，verified 需要对应实机证据。
- 钣金与工艺工具需核对许可、材料、厚度和现场依赖，见[公开发行与依赖说明](docs/PUBLIC_DISTRIBUTION.zh-CN.md)。

完整索引见[工具索引](docs/TOOLS.md)；`nx_tools_load()` 不带参数时返回全部 22 个域组的说明。

## 目录与调用路径

| 路径 | 内容 |
|---|---|
| `01_Bridge_CppNative_ACTIVE/` | 原生桥、分析、制图与工艺建模的 C++ 源码 |
| `02_MCP_Server/` | Python 服务、执行器、步骤回执、skill 与 `src/native` 下的六份工具定义 |
| `scripts/` | 编译、导出检查、生成安装文件、MCP 自检、回归与索引生成 |
| `config/` | stdio 和 mcporter 配置示例，使用者需要填写本机路径 |
| `mcp_agent_config/` | Claude Code、Copilot、OpenCode、Codex 的配置与中文规则 |
| `examples/` | 可以按顺序复现的 MCP 请求，以及 `skills/` 下标注 draft 的清单与脚本骨架 |
| `docs/` | 中英文适配教程、示例、工具索引、专项记录、验证结果与发布说明 |

```mermaid
flowchart LR
    subgraph OUT["进程外 · Python stdio"]
        C["MCP 客户端<br>JSON-RPC 2.0"] --> S["nx_mcp_server.py<br>163 个工具注册表<br>默认披露 12 个 L0 · 可见 ≤ 20"]
        S -->|"API 检索"| A["本地 SQLite 索引<br>不进 NX"]
        S -->|"用户扩展 · 2 秒热重载"| X["JSON + Python handler<br>执行走受控 execute"]
        S -->|"写操作 · 受控 execute"| G{"写前闸门<br>桥绑定的 NX 窗口可用<br>且上一步已 ack"}
        G --> T["逐步执行<br>读回前态 → 执行 → 体检查 → 读回后态<br>返回 meta.step · 等待 nx_step ack"]
        S -->|"nx_skill_*"| K["技能契约<br>search → accept → promote<br>示例 skill 仍为 draft"]
        K -.->|"实机验收逐步进行<br>每步走同一闸门与 ack"| G
    end
    subgraph IN["NX 主进程"]
        B["NxMcpBridge.dll<br>startup 随 NX 启动 · UI 线程 50ms 定时扫描"] --> H{"解析命令<br>SEH 保护壳：崩溃只失败本条"}
        H -->|"基础建模 · 47 个 Do*"| U1["桥内直接调 UF"]
        H -->|"成形 / 抽面 / 制图 / 导入导出"| N1["NxStep.dll"]
        H -->|"分析 / 曲面 / 精修 / Journal / 事务"| N2["NxAnalyze.dll"]
        N2 -->|"ProcessTools → handler"| N3["NxProcessTools.dll"]
        N2 -->|"UnfoldFaces"| N4["NxUnfoldBtn.dll"]
    end
    S -->|"只读查询 · 不经闸门<br>命令文件 · 每用户文件队列"| B
    T -->|"命令文件 · 每用户文件队列"| B
    U1 --> W["进程内 NXOpen / UFUN<br>写回结果"]
    N1 --> W
    N2 --> W
    N3 --> W
    N4 --> W
    W --> F["FreeLibrary · DLL 可覆盖免重启"]
    F -.->|"下次调用重新加载"| H
    W ==>|"执行结果 {ok,data,meta,error}"| S
```

图中「写操作」指所有非只读工具；「受控 execute」指 `nx_run_journal` 的 prepare → 用户确认 → execute，它与普通写工具走同一闸门，并在当前 NX 主线程内执行。完整版逻辑图与分层说明见[架构逻辑图](docs/ARCHITECTURE.zh-CN.md)。

`tools/list` 可在 NX 关闭时运行，初始只返回 12 个 L0 工具。`nx_locations` 读取 Python 端的路径缓存。所有工具使用 `{ok,data,meta,error}` 返回；`nx_status` 会实际往返 NX，成功时 `ok=true`，且 `data.connected=true`、`data.bridge="cpp_native"`。建模命令以当前 NX 工作部件为目标，每个写调用返回 `meta.step` 回执。参数里的 tag 随会话变化，重新打开部件后请重新查询。

## 使用边界与回退

- 先在副本中测试。`nx_save` 写入当前部件，`nx_close_part` 会先保存再关闭。`nx_onestep` 有清理输入片体的步骤。`nx_run_journal` 会执行本地代码，只授权可信脚本和客户端。
- 常见的 `NX_BRIDGE_NOT_RUNNING` 可从 `%LOCALAPPDATA%\nx-mcp\bridge-native.log` 检查启动记录。若只有新工具失败，检查 `NxAnalyze.dll`、`NxProcessTools.dll` 和 `src\native` 下六份 JSON 是否来自同一构建；现场展开还需同版 `NxUnfoldBtn.dll`。
- 升级时先对旧目录做完整备份。回退时退出 NX 和 MCP，成套恢复原启动桥、运行目录与客户端设置，再用 `nx_status` 验证。多版 NX 共用同一用户目录，切换时需要成套切换动态库。
- 这是独立集成项目。目标机须具备相应 NX 安装与功能许可。仓库提供项目代码和分享说明，Siemens SDK、模板和参考手册由使用者从自己的安装环境获取。[发布与权限说明](docs/SHARING.md)

## 愿景

我们判断：AI Agent 控制 CAD 软件时，效率提升的关键仍是外挂工具——但外挂工具将由 AI 在提示词指导下自行开发、部署与测试，成为 Agent 的 skill。本项目的动态加载架构（业务 DLL 热替换、免重启）、SEH 故障隔离、可扩展工具注册表，以及 2.3.0 起不限数量的用户 JSON/Python 扩展热加载，正是为这个方向准备的；`mcp_agent_config/` 已为四类客户端提供技能包样例。见[愿景与路线图](docs/ROADMAP.zh-CN.md)。

## 许可证

项目代码以 [MIT License](LICENSE) 发布。这是独立的社区集成项目，与 Siemens 无关联；使用者需自行具备 NX 安装与相应功能许可。欢迎通过 [Issue](https://github.com/wu1121740503-cmyk/nx-mcp-native/issues) 和 [PR](https://github.com/wu1121740503-cmyk/nx-mcp-native/pulls) 参与，流程见[贡献指南](CONTRIBUTING.md)。

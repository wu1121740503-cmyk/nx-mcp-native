# NX MCP | 用自然语言操作 Siemens NX
[![Release](https://img.shields.io/github/v/release/wu1121740503-cmyk/nx-mcp-native)](https://github.com/wu1121740503-cmyk/nx-mcp-native/releases)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/platform-Windows%20x64-0078D6)](#安装与升级)
[![Siemens NX](https://img.shields.io/badge/Siemens%20NX-2512%20%C2%B7%202612-009999)](docs/VERSIONS.zh-CN.md)
[![MCP tools](https://img.shields.io/badge/MCP%20tools-155-8A2BE2)](docs/TOOLS.md)

> **GitHub 公开版说明：** 随包检索库仅含项目文档与 FAQ。NXOpen/UF 签名须在本机导入参考资料；现场 `nx_unfold` 另需测厚模块。先阅读[公开发行与依赖说明](docs/PUBLIC_DISTRIBUTION.zh-CN.md)。[中文发布说明](RELEASE_NOTES_v3.0.1.md) · [English release notes](RELEASE_NOTES_v3.0.1.en.md)。

从源码构建时，先运行 `python -B scripts/build_api_index.py --patterns-only` 生成项目模式库，再运行下文的 build/stage。若需完整 API 签名，按导入说明先使用自己的参考资料建库。预构建公开安装包已附项目模式库。

[English](README.en.md) · [跨版本适配](docs/VERSIONS.zh-CN.md) · [工具索引](docs/TOOLS.md) · [示例](docs/EXAMPLES.zh-CN.md) · [验证记录](docs/VALIDATION.md) · [愿景与路线图](docs/ROADMAP.zh-CN.md)

Windows x64 · MCP stdio · 155 canonical tools · [English installation and NX version guide](README.en.md)

在 Windows 上，把支持 MCP 的桌面客户端接到本机 NX。你可以让助手读取当前部件，按给定尺寸建立草图、实体和曲面，随后用 NX 的几何检查工具核对结果。Python 服务通过标准输入输出与客户端通信，C++ 桥在 NX 主线程处理建模请求。

**第一次连接，先试这句话。**

> 调用 nx_status，告诉我桥类型和当前工作部件。连接成功后，用 nx_bodies 列出实体和片体，再用 nx_features 列出特征。只读取模型，最后汇报体的数量和类型。

[客户端配置指南](docs/CLIENTS.md)提供 Codex、通用 JSON 和 mcporter 的接入方法。第一次使用可以按[请求样例](examples/surface.json)依次创建四个点并检查生成的曲面。

3.0.1 引入渐进披露（`tools/list` 初始只暴露 12 个 L0 工具，其余按 14 个域组用 `nx_tools_load` 按需加载）、前台可见安全门（写操作要求 NX 窗口前台可见，`dry_run`、`nx_batch` 写入与 `nx_job` 写任务被拒绝）和 Skill 包契约与验收门，并在 NX2612 前台会话完成 5/5 实机建模验收。[3.0.1 发布说明](RELEASE_NOTES_v3.0.1.md) · [实机验收卡](docs/LIVE_ACCEPTANCE_CARD.md) · [更新日志](CHANGELOG.md)

2.3.0 增加统一 JSON 返回、155 个规范工具的注解和参数说明、7 类只读查询、事务/撤销/异步进度、无限用户扩展热加载、细选边与 Builder 特征族、正式展开/压死边入口和中文客户端配置。[2.3 升级与实测](docs/UPGRADE_2.3.zh-CN.md) · [中文配置包](mcp_agent_config/README_中文.md) · [受控执行与本地检索](docs/EXECUTION_SEARCH.md)

## 快速开始

1. 从 [Releases](https://github.com/wu1121740503-cmyk/nx-mcp-native/releases) 下载与本机 NX 文件版本一致的 `nx-mcp-v3.0.1-nx<版本>-win-x64.zip`，用附件中的 SHA-256 校验和核对后解压到可写目录（如 `C:\NX-MCP`）
2. 在包含 README 的目录打开 PowerShell，执行 `.\scripts\stage.ps1 -NxBase "<NX 安装根目录>"`，把 `stage\<版本>` 生成的五个 DLL、Python 模块与配置按[安装表格](#安装与升级)复制到位
3. 把生成的 `mcp.local.json` 中 `mcpServers.nx` 合并进客户端配置；启动 NX 后先用上方只读请求验证连接，再调用 `nx_doctor` 自检。常见客户端的现成配置与技能包见[中文配置包](mcp_agent_config/README_中文.md)，曲面示例见[示例](docs/EXAMPLES.zh-CN.md)

## 选择版本

| NX 的 ugraf.exe 文件版本 | 编译与测试记录 | 安装选择 |
|---|---|---|
| 2512.1700 | 五个 DLL 编译通过。2.3 公开 MCP 接口与临时模型回归已验证，具体覆盖见实测表 | 使用同版本构建，按下面步骤连接 |
| 2612.1700 | 五个 DLL 编译通过。独立 NX 进程的原生金样例与桌面 MCP 验证分列记录 | 在 2612 单独启动后执行在线检查 |
| 其他更新包、版本或旧版 NX | 待适配 | 准备对应 SDK，按版本指南编译和验收 |

服务登记 **155 个规范工具**，旧重复名称以兼容别名保留；`nx_flatpattern` 已接入 SheetMetal Builder，现场展开/压死边模块随包发布。测试不等于每个工具的所有参数均已覆盖，请以 [2.3 实测范围](docs/UPGRADE_2.3.zh-CN.md) 为准。旧版历史记录见[验证记录](docs/VALIDATION.md)。

## 安装与升级

准备 Windows x64、可正常启动的 NX、Python 3.10 或更高版本，以及支持本地 stdio 的 MCP 客户端。Python 服务只使用标准库。本机使用 Python 3.14。安装与升级前，保存工作并退出 NX 和该 MCP 服务，备份已有的五个 DLL、服务目录和客户端配置。

1. 解压到可写目录，例如 `C:\NX-MCP`。在项目根目录打开 PowerShell，把下面路径换成包含 `NXBIN` 的 NX 安装根目录。命令会读取本机的文件版本。

```powershell
$nx = 'D:\Program Files\Siemens\DesigncenterNX2512'
(Get-Item "$nx\NXBIN\ugraf.exe").VersionInfo.FileVersion
python --version
```

2. 若包内有与文件版本一致的 `bin\<版本号>`，可直接执行下行。源码克隆或版本不匹配时，先按[编译与适配指南](docs/VERSIONS.zh-CN.md)生成 `build\<版本号>`。脚本优先采用本地构建。

```powershell
.\scripts\stage.ps1 -NxBase $nx
```

3. 脚本在 `stage\<版本号>` 下生成安装文件，检查当前注册表、工具注解、参数说明和统一协议。重复打包可指定新的 `-Destination`。按下表复制，保留相对目录结构。

| 安装文件 | 放置位置 |
|---|---|
| `startup\NxMcpBridge.dll` | `<NX根目录>\UGII\startup\NxMcpBridge.dll`。按现场 NX 加载策略部署，目录写入可能需要管理员权限 |
| `nx-mcp\` 内的全部文件 | 当前用户的 `%LOCALAPPDATA%\nx-mcp\`，让 `nx_mcp_server.py` 与四个动态库及 nx-version.txt 处于同一级 |
| `mcp.local.json` | 把其中的 `mcpServers.nx` 合并到客户端的同名配置段，保留其他服务。需要手写时参考[通用示例](config/mcp.example.json) |

4. 从目标版本启动 NX，等待主界面就绪。用同一 Windows 用户连接，确保只有一个 NX 实例在读取当前用户的队列。先在 PowerShell 做一次连接检查。

```powershell
python -B .\scripts\check_mcp.py --server "$env:LOCALAPPDATA\nx-mcp\nx_mcp_server.py" --nx-base $nx --live
```

5. 出现 `Connected to cpp_native` 后，重新加载客户端中的 nx 服务。先调用 `nx_locations` 核对目录，再调用 `nx_status` 核对当前部件。打开一个测试件副本，读取 `nx_bodies`。按[示例](docs/EXAMPLES.zh-CN.md)创建第一张曲面。

## 目录与调用路径

| 目录 | 用途 |
|---|---|
| `01_Bridge_CppNative_ACTIVE/` | 主桥、分析、制图与工艺建模的 C++ 源码 |
| `02_MCP_Server/` | Python 入口、队列客户端、工艺工具分发代码和 `src/native` 下的六份定义 |
| `scripts/` | 编译、导出检查、生成安装文件、MCP 自检、曲面回归与索引生成 |
| `config/` | stdio 和 mcporter 配置示例，使用者需要填写本机路径 |
| `examples/` | 可以按顺序复现的 MCP 请求 |
| `docs/` | 中英文适配教程、示例、工具索引、验证结果与发布说明 |

```mermaid
flowchart LR
    subgraph OUT["进程外 · Python stdio"]
        C["MCP 客户端<br>JSON-RPC 2.0"] --> S["nx_mcp_server.py<br>155 个工具注册表"]
        S --> D{"调度"}
        D -->|"API 检索"| A["本地 SQLite 索引<br>不进 NX"]
        D -->|"用户扩展 · 2 秒热重载"| X["JSON + Python handler"]
        D -->|"建模 / 查询"| LK["模型锁 + UndoMark 事务<br>失败回滚"]
        D -->|"受控执行"| E["prepare → 确认 → execute<br>权限分级 · 审计"]
    end
    subgraph IN["NX 主进程"]
        B["NxMcpBridge.dll<br>startup 随 NX 启动 · UI 线程 50ms 定时扫描"] --> P{"解析命令"}
        P -->|"基础建模 · 60 个 Do* 命令"| U1["桥内直接调 UF"]
        P -->|"工艺 / 分析 / 精修"| L["LoadLibrary + SEH 保护壳<br>拦截 0xC0000005"] --> Z["NxAnalyze → ProcessTools → 业务 handler<br>NxStep · NxProcessTools · NxUnfoldBtn"]
        Z --> U2["进程内 NXOpen / UFUN"]
    end
    LK -->|"命令文件 · 每用户文件队列"| B
    E -.->|"独立 NX batch 进程<br>不在 NX 主进程内跑"| X2["run_journal 子进程"]
    X -.-> E
    U1 --> W["写回结果"]
    U2 --> W
    W --> F["FreeLibrary · DLL 可覆盖免重启"]
    F -.->|"下次调用重载新版"| L
    W ==>|"执行结果 · {ok,data,meta,error}"| S
```

完整版逻辑图与分层说明见[架构逻辑图](docs/ARCHITECTURE.zh-CN.md)。

`tools/list` 可在 NX 关闭时运行。`nx_locations` 读取 Python 端的路径缓存。所有工具使用 `{ok,data,meta,error}` 返回；`nx_status` 会实际往返 NX，成功时 `ok=true`，且 `data.connected=true`、`data.bridge="cpp_native"`。建模命令以当前 NX 工作部件为目标。参数里的 tag 随会话变化，重新打开部件后请重新查询。

## 使用边界与回退

- 先在副本中测试。`nx_save` 写入当前部件，`nx_close_part` 会先保存再关闭。`nx_onestep` 有清理输入片体的步骤。`nx_run_journal` 会执行本地代码，只授权可信脚本和客户端。
- 常见的 `NX_BRIDGE_NOT_RUNNING` 可从 `%LOCALAPPDATA%\nx-mcp\bridge-native.log` 检查启动记录。若只有新工具失败，检查 `NxAnalyze.dll`、`NxProcessTools.dll` 和 `src\native` 下六份 JSON 是否来自同一构建；现场展开还需同版 `NxUnfoldBtn.dll`。
- 升级时先对旧目录做完整备份。回退时退出 NX 和 MCP，成套恢复原启动桥、运行目录与客户端设置，再用 `nx_status` 验证。多版 NX 共用同一用户目录，切换时需要成套切换动态库。
- 这是独立集成项目。目标机须具备相应 NX 安装与功能许可。仓库提供项目代码和分享说明，Siemens SDK、模板和参考手册由使用者从自己的安装环境获取。[发布与权限说明](docs/SHARING.md)

## 愿景

我们判断：AI Agent 控制 CAD 软件时，效率提升的关键仍是外挂工具——但外挂工具将由 AI 在提示词指导下自行开发、部署与测试，成为 Agent 的 skill。本项目的动态加载架构（业务 DLL 热替换、免重启）、SEH 故障隔离、可扩展工具注册表，以及 2.3.0 起不限数量的用户 JSON/Python 扩展热加载，正是为这个方向准备的；`mcp_agent_config/` 已为四类客户端提供技能包样例。见[愿景与路线图](docs/ROADMAP.zh-CN.md)。

## 许可证

项目代码以 [MIT License](LICENSE) 发布。这是独立的社区集成项目，与 Siemens 无关联；使用者需自行具备 NX 安装与相应功能许可。欢迎通过 [Issue](https://github.com/wu1121740503-cmyk/nx-mcp-native/issues) 和 [PR](https://github.com/wu1121740503-cmyk/nx-mcp-native/pulls) 参与，流程见[贡献指南](CONTRIBUTING.md)。

# 给另一套 NX 适配 MCP

[返回首页](../README.md) · [English](VERSIONS.en.md) · [测试记录](VALIDATION.md)

## 如何判断要改哪些文件

| 你的情况 | 操作 | 验收点 |
|---|---|---|
| 同一 NX 文件版本，换电脑、盘符或 Windows 用户 | 重新生成安装目录与客户端配置。每个用户有自己的 `%LOCALAPPDATA%` | `nx_locations`、`nx_status`、模板和一个小零件 |
| NX 2512.1700 切换至 2612.1700 | 选 `2612.1700` 整套 DLL，将主桥放入对应 startup，切换用户目录的四个动态 DLL（含现场展开模块），更新客户端 env | 关闭其他版本，单独验证 2612 的桌面桥 |
| 同一系列更换维护包，例如 2512 的另一文件版本 | 读取完整文件版本，用对应维护包的 UGOPEN 重编译 | 导出、依赖、启动、建模、保存及重开 |
| NX 2406、2412、2506 等连续版本 | 核对 SDK 中的 Builder、枚举和导入库。按下文处理编译差异 | 按目标功能逐项确认授权与实际输出 |
| NX 12 或更早的目录布局 | 先找实际的 ugraf.exe、SDK 和启动目录。调整脚本、Python 探测和模板定位 | 先连通主桥，再逐个恢复扩展 |
| Teamcenter 管理模式、定制模板或集中式部署 | 与 NX 管理员确认加载目录、模板、保存策略及签名流程 | 在指定测试环境验证创建、保存和重开 |

`NX_MCP_NX_BASE` 只决定 Python 选择的安装目录。实际收发命令依靠当前 Windows 账号的队列。两套 NX 同时运行时，改路径仍可能让另一实例取走请求。先保存并退出其他 NX，再启动目标版本。

## 1. 确认目标机

在 PowerShell 中执行以下只读检查。若已启动 NX，首行会列出实际进程路径。将 `$nx` 设为该路径上两级的目录，示例中的盘符可替换。

```powershell
Get-Process ugraf -ErrorAction SilentlyContinue | Select-Object Id, Path
$nx = 'F:\Program Files\Siemens\Designcenter2612'
(Get-Item "$nx\NXBIN\ugraf.exe").VersionInfo.FileVersion
'NXBIN\ugraf.exe','UGOPEN\uf.h','UGOPEN\NXOpen\Session.hxx','UGOPEN\libufun.lib',
'UGII\templates\model-plain-1-mm-template.prt','DXFDWG\dxfdwg.def','NXBIN\run_journal.exe' |
    ForEach-Object { [pscustomobject]@{ File = $_ ; Found = Test-Path (Join-Path $nx $_) } }
```

记录文件版本、补丁级别、目标 SDK 目录、MSVC 版本和测试用零件单位。`UGOPEN` 只用于编译。模板用于 `nx_new_part`，转换定义文件用于 `nx_export_dwg`，`run_journal.exe` 用于 NXOpen 批处理。

## 2. 先检查客户端，再改原生模块

| 层 | 改动位置 | 在其他版本上要核对的内容 |
|---|---|---|
| MCP 客户端 | `mcpServers.nx.command`、`args`、`env` | Python 解释器和服务脚本的绝对路径、`NX_MCP_NX_BASE` |
| Python 路径探测 | `02_MCP_Server/nx_mcp_server.py` 的 `load_locations` | 按显式变量、`UGII_BASE_DIR`、注册表、常见目录查找。显式目录错误时先修正该值，然后重启服务 |
| 主桥 | `NxMcpBridge.cpp` 的 `ufsta`、`StartBridge` 和 `DoNewPart` | 插件入口、启动目录、UF API、毫米模板、用户队列 |
| 工程图与成形 | `NxStep.cpp` | 制图、BodyDes、DXF/DWG 设置文件和许可 |
| 分析与分发 | `NxAnalyze.cpp` | NXOpen 头文件、Builder 方法、批处理路径、`ProcessTools` 导出 |
| 草图、曲面与特征 | `Process*.cpp`、`ProcessCommon.h`、六份 JSON | 参数定义和 handler 对应、对象生命周期、更新失败撤销、版本特有枚举 |

分享版从运行中的 `ugraf.exe` 向上两级查找模板和 DXFDWG 配置，相对路径见 `NxPaths.h` 的调用处。若目标版本将可执行文件放在 `UGII`，请同时调整 `build.ps1` 和 `stage.ps1` 查找文件版本的路径、`load_locations` 的探测以及 C++ 相对路径。自定义模板时先用目标 NX 手动打开模板，确认单位和权限，再修改 `DoNewPart` 和 Python 显示的模板路径。

## 3. 用对应 SDK 编译

使用目标 SDK 对应的 MSVC x64 工具链与 Windows SDK。此次环境使用 Visual Studio 18 Community、MSVC 14.50.35717 和 Windows SDK 10.0.26100.0。打开 **x64 Native Tools Command Prompt for VS**，运行 `powershell -NoProfile`，切到仓库根目录。下面示例可对每个安装版本分别执行。

```powershell
$nx = 'F:\Program Files\Siemens\Designcenter2612'
$ver = (Get-Item "$nx\NXBIN\ugraf.exe").VersionInfo.FileVersion
Get-Command cl.exe, link.exe, dumpbin.exe
.\scripts\build.ps1 -NxBase $nx
.\scripts\check_exports.ps1 -Bin ".\build\$ver"
.\scripts\stage.ps1 -NxBase $nx -Destination ".\stage\$ver-trial"
```

编译脚本分别生成五个 x64 DLL，包含 `NxUnfoldBtn.dll` 现场展开模块。主桥以 UF 接口启动，其他模块按需加载。本机 2612.1700 的 `NXString` 与 `NXException` 符号需要 `libnxopencppcore.lib`。脚本检测到该库时加入链接。新旧 SDK 的头文件、LIB 和运行时保持同一版本。若编译出现缺失头文件，先查目标 SDK 的实际文件名和包含链。只有自行维护且有权使用的适配头才传 `-ExtraInclude`。

```powershell
Get-ChildItem "$nx\UGOPEN" -Filter 'libnxopencpp*.lib' | Select-Object Name
dumpbin /exports ".\build\$ver\NxMcpBridge.dll" | Select-String ufsta
dumpbin /dependents ".\build\$ver\NxAnalyze.dll"
```

- **C1083** 通常指向头文件或包含目录。检查 `UGOPEN\NXOpen`，确认使用目标 SDK 的实际文件名。
- **C2039、C2664** 指向成员或签名变化。从报错的 Builder 查起，核对工厂入口、参数类型、枚举、提交和销毁顺序。若版本缺少功能，应同步调整工具定义和验证。
- **LNK1104、LNK2019** 先检查 x64 库目录，再用 `dumpbin /exports` 查看对应 NX 库。对照导入库及 SDK 组件补齐链接项。
- **加载错误 126 或 193** 检查依赖库、x64 架构及目标 NX 进程路径。按现场要求完成插件签名和启动目录审批。

## 4. 验证与发布

1. 运行 `python -B .\scripts\check_mcp.py --nx-base $nx`。此项验证启动、握手、工具列表和路径解析。用 `python -B .\scripts\catalog.py` 刷新索引。
2. 在单独 PowerShell 窗口执行下列命令。它们只对该窗口和子进程指定 NX 安装。每次以新的模板副本做测试。各版本的许可、模板和自由曲面支持会影响结果。

```powershell
$env:UGII_BASE_DIR = $nx
$env:SURF_TEST_DLL = (Resolve-Path ".\build\$ver\NxProcessTools.dll").Path
& "$nx\NXBIN\run_journal.exe" (Resolve-Path '.\scripts\surface_test.py').Path
Get-ChildItem "$env:TEMP\NX-MCP-test\*.log" | Sort-Object LastWriteTime -Descending |
    Select-Object -First 1 | Get-Content -Tail 6
```

3. 查看日志中的 `finished` 和重开后的 1 实体、5 片体，同时核对 3 组无效输入均被拒绝。`run_journal.exe` 有时会在脚本报错后返回退出码 0，应以本次日志为准。
4. 按[安装说明](../README.md)部署到测试机。检查 `bridge-native.log` 中的 `ufsta entered` 和 `bridge started`，运行 `check_mcp.py --live`。按绝对路径核对工作部件，在副本执行[曲面示例](EXAMPLES.zh-CN.md)，保存、重开后重新查询 tag 并做 `nx_body_check`。
5. 记录目标版本、模块许可、构建哈希、工具数、成功和失败的具体命令。将五个 DLL、所有 Python 模块、六份 JSON、API 索引和展开配置作为同一套发布。2.3 的分层验收脚本与边界见[升级报告](UPGRADE_2.3.zh-CN.md)。回退时恢复原套件。

## 常见现象

| 现象 | 排查步骤 |
|---|---|
| 客户端启动后一直等待 | stdio 等待 JSON-RPC 输入属于正常状态。用检查脚本启动子进程，确保通知 `notifications/initialized` 跳过读响应 |
| 工具数少于 155 个规范工具 | 核对客户端实际启动脚本，更新完整 Python 模块和六份定义，重启 MCP 进程并刷新工具列表；用户扩展另计 |
| `nx_locations` 成功，`nx_status` 超时 | 查看目标进程是否空闲、启动桥是否装对、当前账号是否相同。超时后先查特征再决定是否重试写操作 |
| `Cannot load NxProcessTools.dll` | 核对用户目录根级 DLL、架构、文件版本和依赖。`Unknown process-tool handler` 则重点核对定义与导出 |
| 新建失败或 DWG 导出失败 | 检查实际模板与 `DXFDWG\dxfdwg.def`。确认工作目录可写、路径能被当前系统编码表示 |
| 连接到了别的版本 | 退出多余会话，显式配置 `NX_MCP_NX_BASE`，重启服务并运行 `nx_rediscover`。用进程路径和当前部件核对结果 |
| 有命令但建模失败 | 查看 NX 返回的许可证、输入类型和相交条件。在副本上缩小到一组曲线，记录可复现参数和错误码 |


# 贡献指南 · Contributing

## 中文

### 准备环境

- Windows x64，可正常启动且具备相关模块许可的 Siemens NX 安装
- Visual Studio（x64 MSVC 工具链与 Windows SDK）、Python 3.10+
- SDK、模板和参考手册从自己的 NX 安装获取；这些文件不进入仓库

### 开发流程

1. Fork 并克隆仓库，按[版本适配指南](docs/VERSIONS.zh-CN.md)用目标 SDK 编译 DLL：`.\scripts\build.ps1 -NxBase $nx`；从源码跑检索类工具前先执行 `python -B .\scripts\build_api_index.py --patterns-only` 生成项目模式库
2. 变更某个工具时，同步更新多处：C++ 处理函数（`Process*.cpp`）、`02_MCP_Server/src/native` 下对应的 JSON 定义（现为六份）、Python 服务分发、双语工具索引与 `mcp_agent_config` 配置包。新增的工具必须归入 `nx_protocol.py` 的 `L0_TOOLS` 或某个域组（每组 ≤ 8 个），否则客户端看不到它；改完用 `python -B .\scripts\catalog.py` 重新生成 `docs/TOOLS.md` 与 `docs/tools.json`，再用 `python -B .\scripts\generate_agent_config.py --server <已部署服务器路径>` 重新生成 `mcp_agent_config`
3. 本地自检（离线运行，不需要 NX 实例）：

   ```powershell
   python -B .\scripts\catalog.py
   python -B .\scripts\check_runtime.py
   python -B .\scripts\check_queries.py
   python -B .\scripts\check_execution.py
   python -B .\scripts\check_journal.py
   python -B .\scripts\check_mcp.py
   python -B .\scripts\check_visibility.py
   python -B .\scripts\check_progressive_disclosure.py
   python -B .\scripts\check_skill_acceptance.py
   python -B .\scripts\check_steps.py
   ```

4. 用合成测试件做独立几何回归（`scripts/surface_test.py`）和桌面 MCP 会话冒烟测试；不要使用真实生产模型。实机验证在已打开的 NX 窗口里进行：写操作要求窗口可用，一步一读回，每步用 `nx_step` 确认后才提交下一步；约定与范围见[逐步执行记录](docs/STEP_EXECUTION.zh-CN.md)，实机专项按[实机验收操作卡](docs/LIVE_ACCEPTANCE_CARD.md)执行
5. 不要为写操作另开通道：独立副本试跑（`dry_run`）和 `nx_batch` 多步事务自 3.0.0 起停用，由 `check_visibility.py` 与 `check_execution.py` 守护；受控代码每次 execute 只提交一个 Builder，不得启动线程或子进程
6. 提交前检查暂存清单：不含个人路径、令牌、日志、`.prt` 测试件和 Siemens SDK 文件

### 问题与兼容性反馈

使用仓库的 nx-compatibility Issue 模板，注明 NX 文件版本（ugraf.exe 文件版本）、客户端与复现步骤。参与讨论请遵守[行为准则](CODE_OF_CONDUCT.md)。

## English

### Prerequisites

- Windows x64 with a working, licensed Siemens NX installation and the module entitlements you target
- Visual Studio (x64 MSVC toolchain and Windows SDK), Python 3.10+
- Obtain SDKs, templates and vendor documentation from your own installation; they never enter this repository

### Workflow

1. Fork and clone, then build the DLLs against your target SDK as described in the [version guide](docs/VERSIONS.en.md): `.\scripts\build.ps1 -NxBase $nx`; run `python -B .\scripts\build_api_index.py --patterns-only` first when running search tools from source
2. When changing a tool, update every related place: the C++ handler (`Process*.cpp`), the matching JSON definition under `02_MCP_Server/src/native` (six files), the Python server dispatch, the bilingual tool catalog and the `mcp_agent_config` packages. A new tool must belong to `L0_TOOLS` or a domain group in `nx_protocol.py` (at most 8 tools per group), otherwise clients never see it; afterwards regenerate `docs/TOOLS.md` and `docs/tools.json` with `python -B .\scripts\catalog.py`, then `mcp_agent_config` with `python -B .\scripts\generate_agent_config.py --server <path to the deployed server>`
3. Run the local checks (offline, no NX session needed):

   ```powershell
   python -B .\scripts\catalog.py
   python -B .\scripts\check_runtime.py
   python -B .\scripts\check_queries.py
   python -B .\scripts\check_execution.py
   python -B .\scripts\check_journal.py
   python -B .\scripts\check_mcp.py
   python -B .\scripts\check_visibility.py
   python -B .\scripts\check_progressive_disclosure.py
   python -B .\scripts\check_skill_acceptance.py
   python -B .\scripts\check_steps.py
   ```

4. Exercise the isolated geometry regression (`scripts/surface_test.py`) and a desktop MCP smoke session with synthetic test parts; never use production models. Live verification runs in an open NX window: writes require a usable window, each step is read back, and the next write is submitted only after the step is acknowledged with `nx_step`; see the [step execution record](docs/STEP_EXECUTION.en.md) for the rules and the [live acceptance card](docs/LIVE_ACCEPTANCE_CARD.md) for the live check
5. Do not open another channel for writes: dry runs on a separate part copy (`dry_run`) and `nx_batch` multi-step transactions have been disabled since 3.0.0 and are guarded by `check_visibility.py` and `check_execution.py`; a controlled journal commits one Builder per execute and must not start threads or child processes
6. Before committing, review the staged list: no personal paths, tokens, logs, `.prt` test parts or Siemens SDK files

### Issues and compatibility reports

Use the nx-compatibility issue template and include the NX file version (ugraf.exe file version), the client and the reproduction steps. Please follow the [code of conduct](CODE_OF_CONDUCT.md).

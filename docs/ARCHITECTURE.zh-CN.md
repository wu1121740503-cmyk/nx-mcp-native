# 架构：横向逻辑图

[English](ARCHITECTURE.en.md) · [中文指南](../README.md) · [愿景与路线图](ROADMAP.zh-CN.md)

本文用代码绘制的横向逻辑图说明 NX MCP 3.0.2 的实际调用路径，内容逐节点对照源码核实。每张图都控制在 GitHub 正文列宽内可读的长度，细节较多的路径拆成独立的横条。蓝色节点在进程外（Python 服务）运行，黄色节点在 NX 主进程内运行。

## 总体逻辑

```mermaid
flowchart LR
    S["nx_mcp_server.py<br>163 个工具注册表<br>默认披露 12 个"]:::out --> L["不经闸门<br>API 检索 · 用户扩展<br>技能契约（draft）"]:::out
    S --> ST["写操作 / execute<br>写前闸门：窗口可用<br>且上一步已 ack<br>逐步执行并读回"]:::out
    ST --> B["NxMcpBridge.dll<br>50ms 扫描文件队列<br>SEH 保护壳"]:::in
    B --> U1["基础建模<br>桥内直接调 UF"]:::in
    B --> N1["NxStep.dll"]:::in
    B --> N2["NxAnalyze.dll<br>NxProcessTools<br>NxUnfoldBtn"]:::in
    U1 --> W["写回结果"]:::in
    N1 --> W
    N2 --> W
    classDef out fill:#ddebf7,stroke:#0969da,color:#1f2328
    classDef in fill:#fff1b8,stroke:#9a6700,color:#1f2328
```

## 进程外：调度

```mermaid
flowchart LR
    S["nx_mcp_server.py<br>163 个工具注册表<br>默认披露 12 个 L0"]:::out --> RO["只读查询<br>不经闸门"]:::out
    S --> A["API 检索<br>本地索引 · 不进 NX"]:::out
    S --> X["用户扩展<br>调用即 prepare"]:::out
    S --> PL["受控执行 prepare<br>计划 · 哈希 · 权限分级"]:::out
    S --> G["写操作<br>写前闸门：窗口可用<br>上一步已 ack"]:::out
    X -.-> ST
    PL -.->|"用户确认"| ST["逐步执行<br>读回 → 执行 → 读回<br>等待 nx_step ack"]:::out
    RO --> Q[("文件队列<br>cmd-id → res-id")]:::in
    G --> ST
    ST --> Q
    classDef out fill:#ddebf7,stroke:#0969da,color:#1f2328
    classDef in fill:#fff1b8,stroke:#9a6700,color:#1f2328
```

注册表共 163 个工具：12 个 L0 常驻，其余分在 22 个域组，用 `nx_tools_load` / `nx_tools_unload` 按需加载，L0 加已加载域组不超过 20 个，变化时发 `tools/list_changed`。

`nx_batch` 在调度入口直接拒绝（多步建模事务已禁用）；`nx_job` 只接受已加载的只读工具，模型写入必须在交互 NX 主线程中同步逐步执行。用户扩展是 JSON 清单加 Python handler，由后台线程每 2 秒重扫；调用即 prepare 计划，执行走受控 execute。技能契约见下文单独一节。

| 层 | 职责 |
|---|---|
| MCP 接口 | stdio 上的 JSON-RPC 2.0；`tools/list` 在 NX 关闭时也可运行，初始只返回 12 个 L0 工具 |
| 注册表与渐进披露 | 163 个工具，统一返回 `{ok,data,meta,error}`，带 annotations 与 outputSchema；旧名称保留为兼容别名 |
| 调度 | 只读工具直接执行；非只读工具与受控 `execute` 先过写前闸门，再逐步执行 |
| 传输 | `nx_bridge_client.py` 把请求写成队列目录下的 `cmd-<id>.txt`，轮询 `res-<id>.txt` |

## 一次写操作的流程

写前闸门自 3.0.1 引入，3.0.2 放宽为“NX 窗口可用即可”并加入逐步回执。所有非只读工具与受控 `execute` 都按下面的顺序执行。只读工具、API 检索、`nx_step`、`nx_skill_*`、用户扩展以及受控执行的 prepare 不经过闸门。

```mermaid
flowchart LR
    A["写操作<br>或受控 execute"]:::out --> G["写前闸门 + 回执检查<br>窗口不可用<br>或上一步未 ack<br>则拒绝"]:::out
    G --> D["读回前态<br>执行 · UndoMark<br>体检查失败则回滚"]:::out
    D --> F["读回后态<br>计数差 · 新建特征<br>返回 meta.step"]:::out
    D -.-> U["unresolved<br>超时或异常<br>查终态后 recover"]:::out
    F --> H["acknowledged<br>nx_step ack 后<br>放行下一写步"]:::out
    classDef out fill:#ddebf7,stroke:#0969da,color:#1f2328
```

写前闸门 `require_interactive` 检查的内容：

1. 能读到桥描述文件 `bridge-v2.json`，其中有桥所绑定的 NX 进程 PID。
2. 该进程的可执行文件路径等于配置的目标 `ugraf.exe`，防止连到另一个 NX 版本。
3. NX 主窗口存在且可见、未最小化、未挂起。
4. 没有可见的弹窗或模态窗口挡住主窗口。

其他应用可以位于前台，NX 不必是当前活动窗口。`nx_status(focus_once=true)` 是测试辅助，只把 NX 唤到前台一次并解除遗留的置顶状态。

回执保存在 `steps.sqlite`。体检查失败的步骤会回滚到 UndoMark，但仍进入 `awaiting_ack`，由使用者读回后确认。超时或抛出异常的步骤标记为 `unresolved`，先查询终态，再用 `nx_step recover` 恢复回执。读回后发现模型在步骤之后被改动时，ack 需要原样提交 `status` 返回的当前 `state_revision`。

## NX 主进程：启动桥与业务层

```mermaid
flowchart LR
    Q[("文件队列")]:::in --> B["NxMcpBridge.dll<br>50ms 定时器扫描<br>解析 · SEH 保护壳"]:::in
    B --> U1["桥内直接调 UF<br>47 个 Do*"]:::in
    B --> N1["NxStep.dll<br>成形 · 制图<br>导入导出"]:::in
    B --> N2["NxAnalyze.dll<br>分析 · 曲线曲面"]:::in
    N2 --> N3["ProcessTools →<br>NxProcessTools.dll<br>精修 · Journal"]:::in
    N2 --> N4["UnfoldFaces →<br>NxUnfoldBtn.dll"]:::in
    U1 --> W["NXOpen / UFUN<br>写回 · FreeLibrary"]:::in
    N1 --> W
    N3 --> W
    N4 --> W
    classDef in fill:#fff1b8,stroke:#9a6700,color:#1f2328
```

| 层 | 职责 |
|---|---|
| 主桥 `NxMcpBridge.dll` | 导出 `ufsta`，被 NX 在 UI 线程调用；建隐藏窗口 + 50ms `SetTimer`，不开后台线程（NXOpen/UF 不能跨线程） |
| SEH 保护 | `ProcessOne` 用 `__try/__except` 包住每条命令，只拦截访问违例、栈溢出、除零等硬件级异常并放行 C++ 异常；一条命令崩溃只失败该条，不拖死桥接。调用 NxAnalyze 导出时另有 `CallAnalyzeGuarded` |
| 桥内直接执行 | 60 个 `Do*` 命令处理函数中，47 个直接调用 UF 完成基础建模，不经过业务 DLL |
| 按导出名加载 | 其余 13 个 `Do*` 由桥 `LoadLibrary` 业务 DLL 并按导出名取函数：11 个转 `NxStep.dll`，`DoAnalyze` 通用转发与 `DoThruCurves` 转 `NxAnalyze.dll` |
| 二级加载 | `NxAnalyze.dll` 的 `ProcessTools` 按 handler 名再 `LoadLibrary` `NxProcessTools.dll`（草图、曲面、特征、精修、阵列、检查，以及 `ProcessJournal` 与 `ProcessControl`）；`UnfoldFaces` 转发到 `NxUnfoldBtn.dll`（现场展开，依赖测厚模块） |
| 热替换 | 每次调用后 `FreeLibrary`，重编译的 DLL 直接覆盖，下次调用自动加载新版 |

## 技能契约

```mermaid
flowchart LR
    D["draft<br>manifest + 脚本<br>金样例"]:::out --> A["nx_skill_accept<br>offline 结构校验<br>实机逐步验收"]:::out
    A --> P["nx_skill_promote<br>需实机证据<br>3.0.2 无写入入口"]:::out
    P --> V["verified<br>search 优先返回"]:::out
    V --> X["deprecated<br>不再检索"]:::out
    classDef out fill:#ddebf7,stroke:#0969da,color:#1f2328
```

skill 由一份 JSON manifest 和一个 Python 脚本组成，带前置条件、后置条件和金样例，通过 `nx_run_journal` 调用。`nx_skill_search` 按中文意图检索，verified 排在 draft 之前，deprecated 不再返回；未命中时提示走 API 签名查询 → 最小代码 → prepare / execute，验收后沉淀为 skill。

当前状态：`nx_skill_accept` 的离线模式只做结构校验。实机验收按[实机验收操作卡](LIVE_ACCEPTANCE_CARD.md)逐步进行，每个步骤沿用 prepare、用户审批、execute、读回与 `nx_step ack`。`nx_skill_promote` 要求一份带实机证据的验收结果；3.0.2 的代码中还没有写入实机证据的入口，所以 promote 暂时只会返回 `LIVE_EVIDENCE_REQUIRED`，随包示例 `examples/skills/edge_blend` 仍为 draft。

## 受控执行：当前 NX 主线程

受控执行的 `execute` 经文件队列进入桥，由 `NxAnalyze.dll` 的 `ProcessTools` 分发到 `NxProcessTools.dll` 的 `ProcessJournal`，在**当前交互 NX 会话的主线程**上运行。prepare 生成的计划包含代码与参数哈希、readonly / write / save 分级和审计；每次 execute 只允许一个 Builder commit，禁止线程与子进程。步骤回执的读回（前态、后态）和 UndoMark 事务（`ProcessControl`）走同一条路径。

早期版本提供过 `dry_run`：把已保存的部件复制一份，用 `run_journal.exe` 在独立批处理进程里试跑。3.0.1 起按“实时可见建模”规则禁用，写操作只在交互 NX 主线程中逐步执行。`NxAnalyze.dll` 仍保留更早的 `RunJournal` 兜底导出，当前 Python 服务已不调用。

2.3.0 版本的本文曾把受控执行画成独立进程，实际只有 `dry_run` 使用独立进程，特此更正。

## 设计约束

```mermaid
flowchart LR
    A["startup 目录写入权限<br>可能需要管理员"] ~~~ B["Windows Defender 白名单<br>避免拦截新编译的 DLL"] ~~~ C["不用网络服务<br>避免阻塞导致 GUI 冻结"]
    D["UI 线程定时器逐条执行<br>不开后台线程调用 NXOpen/UF"] ~~~ E["写操作一步一确认<br>未 ack 不放行下一步"] ~~~ F["同一用户同一时间只跑一个 NX<br>多个实例会争用同一队列"]
```

## 与早期设计图的差异

- **2.0 手绘图（96 工具）**：单链路，所有命令经 LoadLibrary 进入业务 DLL。
- **实际加载结构**：基础建模在桥内直接执行；业务 DLL 由桥按导出名加载；`ProcessTools` 再做二级分发；`NxUnfoldBtn` 由 `NxAnalyze` 转发。
- **2.3.0**：新增进程外调度层、受控执行、UndoMark 事务和用户扩展热重载。
- **3.0.1**：渐进披露、写前闸门、技能契约；`nx_batch` 与 `dry_run` 停用。
- **3.0.2**：逐步回执与 `nx_step` 确认、每次 execute 一个 Builder commit；闸门放宽为 NX 窗口可用即可，其他应用可以位于前台。

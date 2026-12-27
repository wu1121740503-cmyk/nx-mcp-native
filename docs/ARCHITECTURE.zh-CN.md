# 架构：横向逻辑图

[English](ARCHITECTURE.en.md) · [中文指南](../README.md) · [愿景与路线图](ROADMAP.zh-CN.md)

本文用代码绘制的逻辑图说明 NX MCP 3.0.2 的实际调用路径，内容逐节点对照源码核实。README 中是精简版，这里是完整版。

## 总体逻辑

```mermaid
flowchart LR
    subgraph OUT["进程外 · Python stdio"]
        C["MCP 客户端<br>支持 MCP 的 AI 客户端 · JSON-RPC 2.0"] -->|"工具调用 / tools/list"| S["nx_mcp_server.py<br>163 个工具注册表 · 统一 {ok,data,meta,error}<br>L0 12 个常驻 · 22 个域组按需加载 · 可见 ≤ 20"]
        S -->|"nx_api_*"| A["本地 SQLite FTS5 索引<br>不进入 NX"]
        S -->|"只读工具"| RO["不经闸门"]
        S -->|"nx_extension / 用户工具"| X["用户扩展<br>JSON 清单 + Python handler · 2 秒热重载<br>调用即 prepare 计划"]
        S -->|"nx_skill_*"| K["技能契约<br>search · status · accept · promote · deprecate"]
        S -->|"nx_run_journal prepare"| PL["执行计划<br>代码与参数哈希 · readonly / write / save<br>审计 · 每次 execute 一个 Builder commit"]
        S -->|"非只读工具"| G{"写前闸门<br>require_interactive"}
        PL -.->|"用户确认 → execute"| G
        X -.->|"execute"| G
        K -.->|"实机验收逐步进行"| G
        G -->|"NX 窗口不可用<br>或上一步未 ack"| REJ["拒绝执行<br>VisibilityError<br>STEP_ACK_REQUIRED"]
        G -->|"通过"| ST["逐步执行 steps.execute<br>读回前态 → 执行 → 体检查 → 读回后态<br>返回 meta.step · 等待 nx_step ack"]
    end

    subgraph IN["NX 主进程 · ugraf.exe"]
        B["NxMcpBridge.dll · ufsta<br>UGII/startup 随 NX 启动<br>隐藏窗口 + 50ms 定时器<br>UI 线程空闲时逐条取命令"] --> H{"解析命令<br>SEH 保护壳<br>硬件级崩溃只失败本条命令"}
        U1["桥内直接调用 UF<br>47 个 Do* 基础建模命令"]
        N1["NxStep.dll<br>一步式成形 · 抽面 · 制图视图<br>导入 STEP · 导出 DWG"]
        N2["NxAnalyze.dll<br>分析 · 曲线曲面 · 展开辅助"]
        N3["NxProcessTools.dll<br>草图 · 曲面 · 特征 · 精修 · 阵列 · 检查<br>ProcessJournal · ProcessControl"]
        N4["NxUnfoldBtn.dll<br>现场展开（依赖测厚模块）"]
        W["进程内 NXOpen / UFUN<br>写回结果文件 res-id.txt"]
        F["FreeLibrary 释放句柄<br>DLL 可直接覆盖 · 无需重启 NX"]
    end

    Q[("每用户文件队列<br>LOCALAPPDATA 下 nx-mcp/queue<br>cmd-id.txt → res-id.txt")]

    RO --> Q
    ST -->|"命令文件<br>含读回前态 / 后态的 ProcessJournal"| Q
    Q -->|"主线程定时扫描"| B
    B --> H
    H -->|"基础建模"| U1
    H -->|"按导出名 LoadLibrary"| N1
    H -->|"按导出名 LoadLibrary"| N2
    N2 -->|"ProcessTools<br>按 handler 名再 LoadLibrary"| N3
    N2 -->|"UnfoldFaces"| N4
    U1 --> W
    N1 --> W
    N2 --> W
    N3 --> W
    N4 --> W
    W --> F
    F -.->|"更新后下次调用重新加载"| N2
    W ==>|"按命令 ID 读取执行结果"| S
    ST -.->|"nx_step ack 后放行下一写步"| G
```

`nx_batch` 在调度入口直接拒绝（多步建模事务已禁用）；`nx_job` 只接受已加载的只读工具，模型写入必须在交互 NX 主线程中同步逐步执行。

## 一次写操作的流程

写前闸门自 3.0.1 引入，3.0.2 放宽为“NX 窗口可用即可”并加入逐步回执。所有非只读工具与受控 `execute` 都按下面的顺序执行。只读工具、API 检索、`nx_step`、`nx_skill_*`、用户扩展以及受控执行的 prepare 不经过闸门。

```mermaid
flowchart LR
    A["工具调用<br>非只读，或受控 execute"] --> B{"写前闸门<br>require_interactive"}
    B -->|"NX 窗口不可用"| X1["拒绝 · VisibilityError"]
    B -->|"通过"| C{"上一步回执<br>是否已 ack"}
    C -->|"未 ack"| X2["拒绝 · STEP_ACK_REQUIRED"]
    C -->|"已 ack"| D["读回前态<br>回执记为 running"]
    D --> E["执行工具<br>模型锁 + UndoMark"]
    E -->|"体检查失败"| R["回滚到 UndoMark"]
    E -->|"成功"| F["读回后态<br>刷新视图 · 计数差 · 新建特征 · state_revision"]
    R --> G
    F --> G["awaiting_ack<br>返回 meta.step"]
    E -.->|"超时或其他异常"| U["unresolved<br>先查终态，再 nx_step recover"]
    G -->|"nx_step ack"| H["acknowledged<br>放行下一写步"]
```

写前闸门 `require_interactive` 检查的内容：

1. 能读到桥描述文件 `bridge-v2.json`，其中有桥所绑定的 NX 进程 PID。
2. 该进程的可执行文件路径等于配置的目标 `ugraf.exe`，防止连到另一个 NX 版本。
3. NX 主窗口存在且可见、未最小化、未挂起。
4. 没有可见的弹窗或模态窗口挡住主窗口。

其他应用可以位于前台，NX 不必是当前活动窗口。`nx_status(focus_once=true)` 是测试辅助，只把 NX 唤到前台一次并解除遗留的置顶状态。

回执保存在 `steps.sqlite`。体检查失败的步骤会回滚到 UndoMark，但仍进入 `awaiting_ack`，由使用者读回后确认。超时或抛出异常的步骤标记为 `unresolved`，先查询终态，再用 `nx_step recover` 恢复回执。读回后发现模型在步骤之后被改动时，ack 需要原样提交 `status` 返回的当前 `state_revision`。

## 技能契约

```mermaid
flowchart LR
    N["nx_skill_search 未命中"] -->|"API 签名查询 → 最小代码<br>→ prepare / execute"| D
    D["draft<br>manifest + Python 脚本<br>前置 / 后置条件 · 金样例"] -->|"nx_skill_accept offline"| O["离线结构校验<br>清单 · 输入 schema · 正反用例"]
    D -->|"实机验收"| M["按操作卡逐步进行<br>prepare → 用户审批 → execute<br>→ 读回 → nx_step ack"]
    O --> P["nx_skill_promote<br>需要 gate_run_id 与实机证据"]
    M -.->|"3.0.2 尚无写入实机证据的入口"| P
    P -->|"证据齐全"| V["verified<br>search 优先返回"]
    V -->|"nx_skill_deprecate"| X["deprecated<br>保留历史 · 不再检索"]
```

skill 由一份 JSON manifest 和一个 Python 脚本组成，带前置条件、后置条件和金样例，通过 `nx_run_journal` 调用。`nx_skill_search` 按中文意图检索，verified 排在 draft 之前，deprecated 不再返回。

当前状态：`nx_skill_accept` 的离线模式只做结构校验。实机验收按[实机验收操作卡](LIVE_ACCEPTANCE_CARD.md)逐步进行，每个步骤沿用 prepare、用户审批、execute、读回与 `nx_step ack`。`nx_skill_promote` 要求一份带实机证据的验收结果；3.0.2 的代码中还没有写入实机证据的入口，所以 promote 暂时只会返回 `LIVE_EVIDENCE_REQUIRED`，随包示例 `examples/skills/edge_blend` 仍为 draft。

## 分层说明

### 进程外：Python 服务

| 层 | 职责 |
|---|---|
| MCP 接口 | stdio 上的 JSON-RPC 2.0；`tools/list` 在 NX 关闭时也可运行，初始只返回 12 个 L0 工具 |
| 注册表与渐进披露 | 163 个工具：12 个 L0 常驻，其余分在 22 个域组，用 `nx_tools_load` / `nx_tools_unload` 按需加载；L0 加已加载域组不超过 20 个，变化时发 `tools/list_changed` |
| 调度 | 只读工具直接执行；非只读工具与受控 `execute` 先过写前闸门，再逐步执行 |
| 受控执行 | `nx_run_journal` 的 prepare 生成计划（代码与参数哈希、readonly / write / save 分级、审计），用户确认后 execute；每次 execute 只允许一个 Builder commit，禁止线程与子进程；`dry_run` 已禁用 |
| 技能契约 | `nx_skill_search` / `status` / `accept` / `promote` / `deprecate` 管理 AI 编写的 skill |
| 用户扩展 | JSON 清单 + Python handler，2 秒热重载；调用即 prepare 计划，执行走受控 execute |
| 传输 | `nx_bridge_client.py` 把请求写成 `cmd-<id>.txt`，轮询 `res-<id>.txt` |

### NX 主进程：启动桥与业务层

| 层 | 职责 |
|---|---|
| 主桥 `NxMcpBridge.dll` | 导出 `ufsta`，被 NX 在 UI 线程调用；建隐藏窗口 + 50ms `SetTimer`，不开后台线程（NXOpen/UF 不能跨线程） |
| SEH 保护 | `ProcessOne` 用 `__try/__except` 包住每条命令，只拦截访问违例、栈溢出、除零等硬件级异常并放行 C++ 异常；一条命令崩溃只失败该条，不拖死桥接。调用 NxAnalyze 导出时另有 `CallAnalyzeGuarded` |
| 桥内直接执行 | 60 个 `Do*` 命令处理函数中，47 个直接调用 UF 完成基础建模，不经过业务 DLL |
| 按导出名加载 | 其余 13 个 `Do*` 由桥 `LoadLibrary` 业务 DLL 并按导出名取函数：11 个转 `NxStep.dll`，`DoAnalyze` 通用转发与 `DoThruCurves` 转 `NxAnalyze.dll` |
| 二级加载 | `NxAnalyze.dll` 的 `ProcessTools` 按 handler 名再 `LoadLibrary` `NxProcessTools.dll`；`UnfoldFaces` 转发到 `NxUnfoldBtn.dll` |
| 热替换 | 每次调用后 `FreeLibrary`，重编译的 DLL 直接覆盖，下次调用自动加载新版 |

### 受控执行：当前 NX 主线程

受控执行的 `execute` 经文件队列进入桥，由 `NxAnalyze.dll` 的 `ProcessTools` 分发到 `NxProcessTools.dll` 的 `ProcessJournal`，在**当前交互 NX 会话的主线程**上运行。步骤回执的读回（前态、后态）和 UndoMark 事务（`ProcessControl`）走同一条路径。

早期版本提供过 `dry_run`：把已保存的部件复制一份，用 `run_journal.exe` 在独立批处理进程里试跑。3.0.1 起按“实时可见建模”规则禁用，写操作只在交互 NX 主线程中逐步执行。`NxAnalyze.dll` 仍保留更早的 `RunJournal` 兜底导出，当前 Python 服务已不调用。

2.3.0 版本的本文曾把受控执行画成独立进程，实际只有 `dry_run` 使用独立进程，特此更正。

## 设计约束

```mermaid
flowchart LR
    A["startup 目录写入权限<br>可能需要管理员"] ~~~ B["Windows Defender 白名单<br>避免拦截新编译的 DLL"]
    B ~~~ C["不用网络服务<br>避免阻塞导致 GUI 冻结"]
    C ~~~ D["UI 线程定时器逐条执行<br>不开后台线程调用 NXOpen/UF"]
    D ~~~ E["写操作一步一确认<br>未 ack 不放行下一步"]
    E ~~~ F["同一用户同一时间只跑一个 NX<br>多个实例会争用同一队列"]
```

## 与早期设计图的差异

- **2.0 手绘图（96 工具）**：单链路，所有命令经 LoadLibrary 进入业务 DLL。
- **实际加载结构**：基础建模在桥内直接执行；业务 DLL 由桥按导出名加载；`ProcessTools` 再做二级分发；`NxUnfoldBtn` 由 `NxAnalyze` 转发。
- **2.3.0**：新增进程外调度层、受控执行、UndoMark 事务和用户扩展热重载。
- **3.0.1**：渐进披露、写前闸门、技能契约；`nx_batch` 与 `dry_run` 停用。
- **3.0.2**：逐步回执与 `nx_step` 确认、每次 execute 一个 Builder commit；闸门放宽为 NX 窗口可用即可，其他应用可以位于前台。

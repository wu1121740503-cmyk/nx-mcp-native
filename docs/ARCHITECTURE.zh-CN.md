# 架构：横向逻辑图

[English](ARCHITECTURE.en.md) · [中文指南](../README.md) · [愿景与路线图](ROADMAP.zh-CN.md)

本文用代码绘制的逻辑图说明 NX MCP 2.3.0 的实际调用路径，内容逐节点对照源码核实。README 中的是精简版，这里是完整版。

## 总体逻辑

```mermaid
flowchart LR
    subgraph OUT["进程外 · Python stdio"]
        direction TB
        C["MCP 客户端<br>支持 MCP 的 AI 客户端 · JSON-RPC 2.0"] -->|"工具调用请求"| S["nx_mcp_server.py<br>155 个规范工具注册表 · 统一 {ok,data,meta,error}"]
        S --> D{"调度 dispatch"}
        D -->|"nx_api_*"| A["本地 SQLite FTS5 索引<br>不进入 NX"]
        D -->|"nx_extension / 用户工具"| X["用户扩展<br>JSON 清单 + Python handler · 2 秒热重载"]
        D -->|"nx_query · nx_batch · nx_undo · nx_job · nx_doctor"| LK["模型锁 + UndoMark 事务<br>写操作失败回滚 · 进度 · 取消"]
        D -->|"nx_run_journal / nx_journal_execute"| E["受控执行<br>prepare → 用户确认 → execute<br>readonly / write / save 分级 · 审计"]
    end

    subgraph IN["NX 主进程 · ugraf.exe"]
        direction TB
        B["NxMcpBridge.dll · ufsta<br>UGII/startup 随 NX 启动 · 隐藏窗口 + 50ms 定时器<br>UI 线程空闲时逐条取命令"]
        P{"解析命令"}
        U1["桥内直接调用 UF<br>60 个 Do* 基础建模命令<br>block · cyl · blend · sweep · hole …"]
        L["LoadLibrary 动态加载业务 DLL<br>+ SEH 保护壳 __try/__except 拦截 0xC0000005"]
        Z1["NxAnalyze.dll · ProcessTools<br>按 handler 名再 LoadLibrary"]
        Z2["NxProcessTools.dll · 业务 handler<br>草图 · 曲面 · 特征 · 精修 · 阵列 · 检查"]
        Z3["NxStep.dll<br>制图 · 一步式成形"]
        Z4["NxUnfoldBtn.dll<br>现场展开（依赖测厚模块）"]
        U2["进程内 NXOpen / UFUN<br>部件与几何数据"]
        W["写回结果文件 res-id.txt"]
        F["FreeLibrary 释放句柄<br>DLL 可直接覆盖 · 无需重启 NX"]
    end

    subgraph BATCH["独立 NX batch 进程 · run_journal.exe"]
        direction TB
        RJ["执行用户 Python 代码<br>sys.settrace 截止时间 · 权限校验<br>快照对比 · audit.sqlite"]
    end

    Q[("每用户文件队列<br>%LOCALAPPDATA%\\nx-mcp\\queue<br>cmd-id.txt → res-id.txt")]

    LK -->|"请求序列化为命令文件"| Q
    X -->|"调用仍进入受控执行确认"| E
    E -->|"独立进程执行 · 不在 NX 主进程内加载 Python"| RJ
    Q -->|"主线程定时扫描"| B
    B --> P
    P -->|"基础建模"| U1
    P -->|"工艺 / 分析 / 精修 / 展开"| L
    L --> Z1
    Z1 --> Z2
    L --> Z3
    L --> Z4
    U1 --> U2
    Z2 --> U2
    Z3 --> U2
    Z4 --> U2
    U2 --> W
    W --> F
    F -.->|"更新后下次调用重新加载"| L
    W ==>|"按命令 ID 读取执行结果"| S
    RJ -.->|"终态回传"| E
```

## 分层说明

### 进程外：Python 服务

| 层 | 职责 |
|---|---|
| MCP 接口 | stdio 上的 JSON-RPC 2.0，`tools/list` 在 NX 关闭时也可运行 |
| 注册表 | 155 个规范工具，含 annotations、outputSchema 与参数说明；旧名称保留为兼容别名 |
| 调度 | 按工具名分流到检索、扩展、事务、受控执行四条路径 |
| 传输 | `nx_bridge_client.py` 把请求写成 `cmd-<id>.txt`，轮询 `res-<id>.txt` |

### NX 主进程：启动桥与业务层

| 层 | 职责 |
|---|---|
| 主桥 `NxMcpBridge.dll` | 导出 `ufsta`，被 NX 在 UI 线程调用；建隐藏窗口 + `SetTimer`，不开后台线程（NXOpen/UF 不能跨线程） |
| 桥内直接执行 | 主桥自身链接 UF，60 个 `Do*` 命令直接建模，不经过业务 DLL |
| 两级动态加载 | 桥 → `NxAnalyze.dll::ProcessTools` → `NxProcessTools.dll` 按 handler 名分发 |
| SEH 保护 | `__try/__except` 拦截结构化异常，命令返回错误码而不是拖死 NX |
| 热替换 | 每次调用后 `FreeLibrary`，重编译的 DLL 直接覆盖，下次调用自动加载新版 |

### 受控执行：独立进程

主桥源码注释记录了实测结论：在 NX 进程内 `LoadLibrary(python)` + `Py_InitializeEx` 会直接带崩 NX。因此受控执行改走 `run_journal.exe` 子进程，Python 代码、截止时间与审计都在主会话之外完成。

## 设计约束

```mermaid
flowchart LR
    A["startup 目录写入权限<br>可能需要管理员"] ~~~ B["Windows Defender 白名单<br>避免拦截新编译的 DLL"]
    B ~~~ C["不用网络服务<br>避免阻塞导致 GUI 冻结"]
    C ~~~ D["UI 线程定时器逐条执行<br>不开后台线程调用 NXOpen/UF"]
    D ~~~ E["同一用户同一时间只跑一个 NX<br>多个实例会争用同一队列"]
```

## 与早期设计图的差异

早期手绘图（96 工具时代）画的是单链路：所有命令都经 LoadLibrary 进入业务 DLL。2.3.0 的实际结构是上面这张：基础建模在桥内直接执行，工艺类命令走两级加载，并新增了进程外的调度层与独立进程的受控执行。

# Architecture: horizontal logic diagrams

[简体中文](ARCHITECTURE.zh-CN.md) · [English guide](../README.en.md) · [Vision and roadmap](ROADMAP.en.md)

Code-drawn logic diagrams of the actual NX MCP 2.3.0 call paths, verified node by node against the sources. The README carries the compact version; this page is the full one.

## Overall logic

```mermaid
flowchart LR
    subgraph OUT["Out of process · Python stdio"]
        direction TB
        C["MCP client<br>AI clients speaking MCP · JSON-RPC 2.0"] -->|"tool call request"| S["nx_mcp_server.py<br>155 canonical tools · uniform {ok,data,meta,error}"]
        S --> D{"dispatch"}
        D -->|"nx_api_*"| A["Local SQLite FTS5 index<br>never enters NX"]
        D -->|"nx_extension / user tools"| X["User extensions<br>JSON manifest + Python handler · 2s hot reload"]
        D -->|"nx_query · nx_batch · nx_undo · nx_job · nx_doctor"| LK["Model lock + UndoMark transaction<br>rollback on failure · progress · cancel"]
        D -->|"nx_run_journal / nx_journal_execute"| E["Controlled execution<br>prepare → user confirm → execute<br>readonly / write / save tiers · audit"]
    end

    subgraph IN["NX main process · ugraf.exe"]
        direction TB
        B["NxMcpBridge.dll · ufsta<br>loaded from UGII/startup · hidden window + 50ms timer<br>drains commands when the UI thread is idle"]
        P{"parse command"}
        U1["UF called inside the bridge<br>60 Do* basic-modeling commands<br>block · cyl · blend · sweep · hole …"]
        L["LoadLibrary business DLL<br>+ SEH guard __try/__except intercepts 0xC0000005"]
        Z1["NxAnalyze.dll · ProcessTools<br>LoadLibrary again by handler name"]
        Z2["NxProcessTools.dll · handlers<br>sketch · surface · feature · dress-up · pattern · inspection"]
        Z3["NxStep.dll<br>drafting · one-step forming"]
        Z4["NxUnfoldBtn.dll<br>field unfold (needs thickness module)"]
        U2["In-process NXOpen / UFUN<br>parts and geometry"]
        W["Write result file res-id.txt"]
        F["FreeLibrary release<br>DLL replaceable · no NX restart"]
    end

    subgraph BATCH["Separate NX batch process · run_journal.exe"]
        direction TB
        RJ["Run user Python code<br>sys.settrace deadline · permission check<br>snapshot diff · audit.sqlite"]
    end

    Q[("Per-user file queue<br>%LOCALAPPDATA%\\nx-mcp\\queue<br>cmd-id.txt → res-id.txt")]

    LK -->|"request serialized to command file"| Q
    X -->|"calls still pass controlled-execution confirmation"| E
    E -->|"runs in a separate process · no Python inside NX main process"| RJ
    Q -->|"periodic UI-thread scan"| B
    B --> P
    P -->|"basic modeling"| U1
    P -->|"process / analysis / dress-up / unfold"| L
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
    F -.->|"reload on next call after update"| L
    W ==>|"read result by command ID"| S
    RJ -.->|"final state"| E
```

## Layer notes

### Out of process: the Python server

| Layer | Responsibility |
|---|---|
| MCP interface | JSON-RPC 2.0 over stdio; `tools/list` works with NX closed |
| Registry | 155 canonical tools with annotations, outputSchema and parameter help; legacy names kept as aliases |
| Dispatch | Routes each tool name to search, extensions, transactions or controlled execution |
| Transport | `nx_bridge_client.py` writes `cmd-<id>.txt` and polls `res-<id>.txt` |

### NX main process: startup bridge and business layer

| Layer | Responsibility |
|---|---|
| Bridge `NxMcpBridge.dll` | Exports `ufsta`, called by NX on the UI thread; hidden window + `SetTimer`, no background thread (NXOpen/UF cannot cross threads) |
| In-bridge execution | The bridge links UF itself; 60 `Do*` commands model directly without a business DLL |
| Two-stage dynamic loading | bridge → `NxAnalyze.dll::ProcessTools` → `NxProcessTools.dll` by handler name |
| SEH guard | `__try/__except` catches structured exceptions so a command returns an error instead of hanging NX |
| Hot swap | `FreeLibrary` after every call; a rebuilt DLL is simply overwritten and loaded on the next call |

### Controlled execution: separate process

A source comment in the bridge records the measured result: `LoadLibrary(python)` + `Py_InitializeEx` inside the NX process crashes NX outright. Controlled execution therefore runs through a `run_journal.exe` child process, keeping user Python, the deadline and the audit outside the main session.

## Design constraints

```mermaid
flowchart LR
    A["startup folder write access<br>may need administrator"] ~~~ B["Windows Defender allow-list<br>so freshly built DLLs are not blocked"]
    B ~~~ C["No network service<br>avoids GUI freeze from blocking"]
    C ~~~ D["UI-thread timer drains commands one by one<br>no background NXOpen/UF calls"]
    D ~~~ E["One NX per Windows user at a time<br>instances share the same queue"]
```

## Differences from the early design sketch

The early hand-drawn sketch (96-tool era) showed a single chain: every command went through LoadLibrary into a business DLL. The real 2.3.0 structure is the one above: basic modeling executes inside the bridge, process commands use two-stage loading, and the dispatch layer and separate-process controlled execution are new.

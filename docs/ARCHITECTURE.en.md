# Architecture: horizontal logic diagrams

[简体中文](ARCHITECTURE.zh-CN.md) · [English guide](../README.en.md) · [Vision and roadmap](ROADMAP.en.md)

Code-drawn logic diagrams of the actual NX MCP 3.0.2 call paths, verified node by node against the sources. The README carries the compact version; this page is the full one.

## Overall logic

```mermaid
flowchart LR
    subgraph OUT["Out of process · Python stdio"]
        C["MCP client<br>AI clients speaking MCP · JSON-RPC 2.0"] -->|"tool call / tools/list"| S["nx_mcp_server.py<br>163-tool registry · uniform {ok,data,meta,error}<br>12 L0 always-on · 22 groups on demand · ≤ 20 visible"]
        S -->|"nx_api_*"| A["Local SQLite FTS5 index<br>never enters NX"]
        S -->|"read-only tools"| RO["no gate"]
        S -->|"nx_extension / user tools"| X["User extensions<br>JSON manifest + Python handler · 2s hot reload<br>a call prepares a plan"]
        S -->|"nx_skill_*"| K["Skill contract<br>search · status · accept · promote · deprecate"]
        S -->|"nx_run_journal prepare"| PL["Execution plan<br>code and argument hashes · readonly / write / save<br>audit · one Builder commit per execute"]
        S -->|"non-read-only tools"| G{"Pre-write gate<br>require_interactive"}
        PL -.->|"user confirms → execute"| G
        X -.->|"execute"| G
        K -.->|"live acceptance runs step by step"| G
        G -->|"NX window unusable<br>or previous step not acked"| REJ["Refused<br>VisibilityError<br>STEP_ACK_REQUIRED"]
        G -->|"passes"| ST["One step at a time · steps.execute<br>read back → execute → body check → read back<br>returns meta.step · waits for nx_step ack"]
    end

    subgraph IN["NX main process · ugraf.exe"]
        B["NxMcpBridge.dll · ufsta<br>loaded from UGII/startup<br>hidden window + 50ms timer<br>drains commands when the UI thread is idle"] --> H{"Parse command<br>SEH guard<br>a hardware-level crash fails only this command"}
        U1["UF called inside the bridge<br>47 Do* basic-modeling handlers"]
        N1["NxStep.dll<br>one-step forming · extract faces · drawing views<br>STEP import · DWG export"]
        N2["NxAnalyze.dll<br>analysis · curves and surfaces · unfold helpers"]
        N3["NxProcessTools.dll<br>sketch · surface · feature · dress-up · pattern · inspection<br>ProcessJournal · ProcessControl"]
        N4["NxUnfoldBtn.dll<br>field unfold (needs thickness module)"]
        W["In-process NXOpen / UFUN<br>write result file res-id.txt"]
        F["FreeLibrary release<br>DLL replaceable · no NX restart"]
    end

    Q[("Per-user file queue<br>nx-mcp/queue under LOCALAPPDATA<br>cmd-id.txt → res-id.txt")]

    RO --> Q
    ST -->|"command file<br>including ProcessJournal read-backs"| Q
    Q -->|"periodic UI-thread scan"| B
    B --> H
    H -->|"basic modeling"| U1
    H -->|"LoadLibrary by export name"| N1
    H -->|"LoadLibrary by export name"| N2
    N2 -->|"ProcessTools<br>LoadLibrary again by handler name"| N3
    N2 -->|"UnfoldFaces"| N4
    U1 --> W
    N1 --> W
    N2 --> W
    N3 --> W
    N4 --> W
    W --> F
    F -.->|"reloaded on the next call after an update"| N2
    W ==>|"read result by command ID"| S
    ST -.->|"next write released after nx_step ack"| G
```

`nx_batch` is refused at the dispatch entry (multi-step modeling transactions are disabled). `nx_job` accepts loaded read-only tools only; model writes run synchronously, one step at a time, on the interactive NX main thread.

## One write operation

The pre-write gate arrived in 3.0.1. 3.0.2 relaxed it to "a usable NX window is enough" and added durable step receipts. Every non-read-only tool and every controlled `execute` follows the sequence below. Read-only tools, API search, `nx_step`, `nx_skill_*`, user extensions and the prepare step of controlled execution skip the gate.

```mermaid
flowchart LR
    A["Tool call<br>non-read-only, or controlled execute"] --> B{"Pre-write gate<br>require_interactive"}
    B -->|"NX window unusable"| X1["Refused · VisibilityError"]
    B -->|"passes"| C{"Previous step receipt<br>acked?"}
    C -->|"not acked"| X2["Refused · STEP_ACK_REQUIRED"]
    C -->|"acked"| D["Read back the state before<br>receipt marked running"]
    D --> E["Run the tool<br>model lock + UndoMark"]
    E -->|"body check failed"| R["Roll back to the UndoMark"]
    E -->|"succeeded"| F["Read back the state after<br>view refresh · count delta · created features · state_revision"]
    R --> G
    F --> G["awaiting_ack<br>returns meta.step"]
    E -.->|"timeout or other exception"| U["unresolved<br>query the outcome, then nx_step recover"]
    G -->|"nx_step ack"| H["acknowledged<br>next write released"]
```

What the gate `require_interactive` checks:

1. The bridge descriptor `bridge-v2.json` is readable and carries the PID of the NX process the bridge is bound to.
2. That process's executable path equals the configured target `ugraf.exe`, so the call cannot land on another NX release.
3. The NX main window exists and is visible, not minimized and not hung.
4. No visible pop-up or modal dialog is blocking the main window.

Another application may stay in front; NX does not have to be the active window. `nx_status(focus_once=true)` is a test aid that brings NX forward once and clears a leftover always-on-top flag.

Receipts live in `steps.sqlite`. A step whose body check fails is rolled back to its UndoMark but still ends as `awaiting_ack`, to be read back and acknowledged by the user. A step that times out or raises is marked `unresolved`: query the outcome first, then run `nx_step recover`. If the model changed after the step, the ack must submit the current `state_revision` returned by `status`.

## Skill contract

```mermaid
flowchart LR
    N["nx_skill_search finds nothing"] -->|"API signature lookup → minimal code<br>→ prepare / execute"| D
    D["draft<br>manifest + Python script<br>pre/postconditions · golden cases"] -->|"nx_skill_accept offline"| O["Offline structural check<br>manifest · input schema · positive and negative cases"]
    D -->|"live acceptance"| M["Step by step per the acceptance card<br>prepare → user approval → execute<br>→ read back → nx_step ack"]
    O --> P["nx_skill_promote<br>needs a gate_run_id and live evidence"]
    M -.->|"3.0.2 has no entry point that records live evidence"| P
    P -->|"evidence complete"| V["verified<br>ranked first by search"]
    V -->|"nx_skill_deprecate"| X["deprecated<br>history kept · no longer returned"]
```

A skill is a JSON manifest plus a Python script with preconditions, postconditions and golden cases, called through `nx_run_journal`. `nx_skill_search` matches Chinese intent strings, ranks verified skills before drafts and no longer returns deprecated ones.

Current state: the offline mode of `nx_skill_accept` only validates structure. Live acceptance follows the [live acceptance card](LIVE_ACCEPTANCE_CARD.md) step by step, each step using prepare, user approval, execute, read-back and `nx_step ack`. `nx_skill_promote` requires an acceptance result that carries live evidence; 3.0.2 has no code path that records that evidence, so promote currently always returns `LIVE_EVIDENCE_REQUIRED` and the bundled example `examples/skills/edge_blend` remains a draft.

## Layer notes

### Out of process: the Python server

| Layer | Responsibility |
|---|---|
| MCP interface | JSON-RPC 2.0 over stdio; `tools/list` works with NX closed and initially returns only the 12 L0 tools |
| Registry and progressive disclosure | 163 tools: 12 always-on L0 tools, the rest in 22 domain groups loaded on demand with `nx_tools_load` / `nx_tools_unload`; L0 plus loaded groups never exceeds 20, and `tools/list_changed` is sent on change |
| Dispatch | Read-only tools run directly; non-read-only tools and controlled `execute` pass the pre-write gate and then run one step at a time |
| Controlled execution | `prepare` on `nx_run_journal` builds a plan (code and argument hashes, readonly / write / save tiers, audit); the user confirms and `execute` runs. One Builder commit per execute, no threads or child processes; `dry_run` is disabled |
| Skill contract | `nx_skill_search` / `status` / `accept` / `promote` / `deprecate` manage AI-authored skills |
| User extensions | JSON manifest + Python handler, 2s hot reload; a call prepares a plan and execution goes through controlled execute |
| Transport | `nx_bridge_client.py` writes `cmd-<id>.txt` and polls `res-<id>.txt` |

### NX main process: startup bridge and business layer

| Layer | Responsibility |
|---|---|
| Bridge `NxMcpBridge.dll` | Exports `ufsta`, called by NX on the UI thread; hidden window + 50ms `SetTimer`, no background thread (NXOpen/UF cannot cross threads) |
| SEH guard | `ProcessOne` wraps every command in `__try/__except`, catching only hardware-level faults such as access violations, stack overflow and division by zero while letting C++ exceptions through; a crashing command fails alone. Calls into NxAnalyze exports are additionally wrapped by `CallAnalyzeGuarded` |
| In-bridge execution | Of the 60 `Do*` handlers, 47 call UF directly for basic modeling without touching a business DLL |
| Load by export name | The other 13 `Do*` handlers `LoadLibrary` a business DLL and fetch a function by export name: 11 go to `NxStep.dll`, while the generic `DoAnalyze` forwarder and `DoThruCurves` go to `NxAnalyze.dll` |
| Two-stage loading | `ProcessTools` in `NxAnalyze.dll` `LoadLibrary`s `NxProcessTools.dll` again by handler name; `UnfoldFaces` forwards to `NxUnfoldBtn.dll` |
| Hot swap | `FreeLibrary` after every call; a rebuilt DLL is simply overwritten and loaded on the next call |

### Controlled execution: the current NX main thread

The `execute` of controlled execution enters the bridge through the file queue, is dispatched by `ProcessTools` in `NxAnalyze.dll` to `ProcessJournal` in `NxProcessTools.dll`, and runs on the **main thread of the current interactive NX session**. The read-backs for step receipts (state before and after) and the UndoMark transactions (`ProcessControl`) take the same path.

Earlier releases offered `dry_run`: it copied the saved part and tried the code in a separate batch process with `run_journal.exe`. 3.0.1 disabled it under the real-time visible modeling rule, so model writes run only step by step on the interactive NX main thread. `NxAnalyze.dll` still exports the older `RunJournal` fallback, which the Python server no longer calls.

The 2.3.0 version of this page drew controlled execution as a separate process; in fact only `dry_run` ever used one. That is corrected here.

## Design constraints

```mermaid
flowchart LR
    A["startup folder write access<br>may need administrator"] ~~~ B["Windows Defender allow-list<br>so freshly built DLLs are not blocked"]
    B ~~~ C["No network service<br>avoids GUI freeze from blocking"]
    C ~~~ D["UI-thread timer drains commands one by one<br>no background NXOpen/UF calls"]
    D ~~~ E["One acknowledged step per write<br>no next write before the ack"]
    E ~~~ F["One NX per Windows user at a time<br>instances share the same queue"]
```

## Differences from the early design sketch

- **2.0 hand-drawn sketch (96 tools)**: a single chain, every command through LoadLibrary into a business DLL.
- **Actual loading structure**: basic modeling runs inside the bridge; the bridge loads business DLLs by export name; `ProcessTools` adds a second-stage dispatch; `NxUnfoldBtn` is reached through `NxAnalyze`.
- **2.3.0**: added the out-of-process dispatch layer, controlled execution, UndoMark transactions and hot-reloaded user extensions.
- **3.0.1**: progressive disclosure, the pre-write gate and the skill contract; `nx_batch` and `dry_run` disabled.
- **3.0.2**: step receipts with `nx_step` acknowledgement and one Builder commit per execute; the gate relaxed to a usable NX window, with other applications allowed in front.

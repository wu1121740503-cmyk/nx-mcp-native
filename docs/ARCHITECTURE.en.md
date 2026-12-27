# Architecture: horizontal logic diagrams

[简体中文](ARCHITECTURE.zh-CN.md) · [English guide](../README.en.md) · [Vision and roadmap](ROADMAP.en.md)

Code-drawn horizontal logic diagrams of the actual NX MCP 3.0.2 call paths, verified node by node against the sources. Each diagram is kept short enough to stay readable inside the GitHub article column, so the denser paths are split into separate strips. Blue nodes run out of process (the Python server), yellow nodes inside the NX main process.

Maintenance rule: keep every line of a node label under 120 px (about 7 CJK characters or 13 Latin characters), every diagram within four columns, and the bottom-right corner free of nodes. GitHub renders Mermaid with a 120 px label width and a fixed minimum node width, so wider lines are wrapped again and wider diagrams are shrunk; a permanent zoom control (about 105 by 100 px) sits in the bottom-right corner of the frame and covers any node placed there.

## Overall logic

```mermaid
flowchart LR
    S["nx_mcp_server.py<br>163 tools<br>12 by default"]:::out --> ST["writes and<br>execute<br>pre-write gate<br>window usable<br>step acked<br>one step,<br>read back"]:::out
    S --> L["no gate<br>API search<br>user extensions<br>skills (draft)"]:::out
    ST --> B["NxMcpBridge.dll<br>50ms scan of<br>file queue<br>SEH guard<br>UF in bridge"]:::in
    B --> N1["NxStep.dll"]:::in
    B --> N2["NxAnalyze.dll<br>NxProcessTools<br>NxUnfoldBtn"]:::in
    classDef out fill:#ddebf7,stroke:#0969da,color:#1f2328
    classDef in fill:#fff1b8,stroke:#9a6700,color:#1f2328
```

## Out of process: dispatch

```mermaid
flowchart LR
    S["nx_mcp_server.py<br>163 tools<br>12 L0 shown"]:::out --> RO["read-only<br>queries<br>no gate"]:::out
    S --> A["API search<br>local index<br>only"]:::out
    S --> XP["extensions /<br>controlled:<br>call = prepare"]:::out
    S --> G["writes<br>gate: window<br>usable, step<br>acked"]:::out
    XP -.-> ST["after user<br>confirmation<br>one step<br>at a time<br>read back<br>→ execute<br>→ read back<br>awaits<br>nx_step ack"]:::out
    RO --> Q[("file queue<br>cmd-id → res-id")]:::in
    G --> ST
    ST --> Q
    classDef out fill:#ddebf7,stroke:#0969da,color:#1f2328
    classDef in fill:#fff1b8,stroke:#9a6700,color:#1f2328
```

The registry holds 163 tools: 12 always-on L0 tools, the rest in 22 domain groups loaded on demand with `nx_tools_load` / `nx_tools_unload`. L0 plus loaded groups never exceeds 20, and `tools/list_changed` is sent on change.

`nx_batch` is refused at the dispatch entry (multi-step modeling transactions are disabled). `nx_job` accepts loaded read-only tools only; model writes run synchronously, one step at a time, on the interactive NX main thread. A user extension is a JSON manifest plus a Python handler, rescanned every 2 seconds by a watcher thread; a call prepares a plan and execution goes through controlled execute. The skill contract has its own section below.

| Layer | Responsibility |
|---|---|
| MCP interface | JSON-RPC 2.0 over stdio; `tools/list` works with NX closed and initially returns only the 12 L0 tools |
| Registry and progressive disclosure | 163 tools with a uniform `{ok,data,meta,error}` envelope, annotations and an output schema; legacy names kept as aliases |
| Dispatch | Read-only tools run directly; non-read-only tools and controlled `execute` pass the pre-write gate and then run one step at a time |
| Transport | `nx_bridge_client.py` writes `cmd-<id>.txt` into the queue directory and polls `res-<id>.txt` |

## One write operation

The pre-write gate arrived in 3.0.0. 3.0.2 relaxed it to "a usable NX window is enough" and added durable step receipts. Every non-read-only tool and every controlled `execute` follows the sequence below. Read-only tools, API search, `nx_step`, `nx_skill_*`, user extensions and the prepare step of controlled execution skip the gate.

```mermaid
flowchart LR
    G["any write or<br>execute<br>pre-write gate<br>and receipt<br>check<br>NX window<br>unusable, or<br>no step ack<br>→ refused"]:::out --> D["read back<br>state before<br>execute<br>UndoMark<br>roll back on<br>failed check"]:::out
    D --> F["read back<br>state after<br>count delta<br>new features<br>returns<br>meta.step"]:::out
    D -.-> U["unresolved<br>timeout or<br>exception<br>query, then<br>recover"]:::out
    F --> H["acknowledged<br>nx_step ack<br>then the next<br>write released"]:::out
    classDef out fill:#ddebf7,stroke:#0969da,color:#1f2328
```

What the gate `require_interactive` checks:

1. The bridge descriptor `bridge-v2.json` is readable and carries the PID of the NX process the bridge is bound to.
2. That process's executable path equals the configured target `ugraf.exe`, so the call cannot land on another NX release.
3. The NX main window exists and is visible, not minimized and not hung.
4. No visible pop-up or modal dialog is blocking the main window.

Another application may stay in front; NX does not have to be the active window. `nx_status(focus_once=true)` is a test aid that brings NX forward once and clears a leftover always-on-top flag.

Receipts live in `steps.sqlite`. A step whose body check fails is rolled back to its UndoMark but still ends as `awaiting_ack`, to be read back and acknowledged by the user. A step that times out or raises is marked `unresolved`: query the outcome first, then run `nx_step recover`. If the model changed after the step, the ack must submit the current `state_revision` returned by `status`.

## NX main process: startup bridge and business layer

```mermaid
flowchart LR
    B["NxMcpBridge.dll<br>50ms timer<br>scans the<br>file queue<br>SEH guard"]:::in --> U1["basic modeling<br>UF in bridge<br>47 Do*"]:::in
    B --> N1["NxStep.dll<br>forming<br>drafting<br>import<br>export"]:::in
    B --> N2["NxAnalyze.dll<br>analysis<br>surfaces"]:::in
    N2 --> N3["ProcessTools<br>loads<br>NxProcessTools.dll<br>dress-up<br>Journal"]:::in
    N2 --> N4["UnfoldFaces<br>forwards to<br>NxUnfoldBtn.dll"]:::in
    U1 --> W["write result<br>FreeLibrary"]:::in
    N1 --> W
    N3 --> W
    N4 --> W
    classDef in fill:#fff1b8,stroke:#9a6700,color:#1f2328
```

| Layer | Responsibility |
|---|---|
| Bridge `NxMcpBridge.dll` | Exports `ufsta`, called by NX on the UI thread; hidden window + 50ms `SetTimer`, no background thread (NXOpen/UF cannot cross threads) |
| SEH guard | `ProcessOne` wraps every command in `__try/__except`, catching only hardware-level faults such as access violations, stack overflow and division by zero while letting C++ exceptions through; a crashing command fails alone. Calls into NxAnalyze exports are additionally wrapped by `CallAnalyzeGuarded` |
| In-bridge execution | Of the 60 `Do*` handlers, 47 call UF directly for basic modeling without touching a business DLL |
| Load by export name | The other 13 `Do*` handlers `LoadLibrary` a business DLL and fetch a function by export name: 11 go to `NxStep.dll`, while the generic `DoAnalyze` forwarder and `DoThruCurves` go to `NxAnalyze.dll` |
| Two-stage loading | `ProcessTools` in `NxAnalyze.dll` `LoadLibrary`s `NxProcessTools.dll` again by handler name (sketch, surface, feature, dress-up, pattern and inspection tools, plus `ProcessJournal` and `ProcessControl`); `UnfoldFaces` forwards to `NxUnfoldBtn.dll` (field unfold, which needs the site thickness module) |
| Hot swap | `FreeLibrary` after every call; a rebuilt DLL is simply overwritten and loaded on the next call |

## Skill contract

```mermaid
flowchart LR
    D["draft<br>manifest<br>+ script<br>golden cases"]:::out --> A["nx_skill_accept<br>offline mode:<br>structure only<br>live mode:<br>step by step"]:::out
    A --> P["nx_skill_promote<br>needs live<br>evidence<br>not available<br>in 3.0.2<br>→ verified"]:::out
    classDef out fill:#ddebf7,stroke:#0969da,color:#1f2328
```

A skill is a JSON manifest plus a Python script with preconditions, postconditions and golden cases, called through `nx_run_journal`. `nx_skill_search` matches Chinese intent strings, ranks verified skills before drafts and no longer returns deprecated ones. When nothing matches, it points to API signature lookup → minimal code → prepare / execute, to be settled as a skill after acceptance.

Current state: the offline mode of `nx_skill_accept` only validates structure. Live acceptance follows the [live acceptance card](LIVE_ACCEPTANCE_CARD.md) step by step, each step using prepare, user approval, execute, read-back and `nx_step ack`. `nx_skill_promote` requires an acceptance result that carries live evidence; 3.0.2 has no code path that records that evidence, so promote currently always returns `LIVE_EVIDENCE_REQUIRED` and the bundled example `examples/skills/edge_blend` remains a draft.

## Controlled execution: the current NX main thread

The `execute` of controlled execution enters the bridge through the file queue, is dispatched by `ProcessTools` in `NxAnalyze.dll` to `ProcessJournal` in `NxProcessTools.dll`, and runs on the **main thread of the current interactive NX session**. The plan built by prepare carries code and argument hashes, readonly / write / save tiers and auditing; each execute allows one Builder commit and no threads or child processes. The read-backs for step receipts (state before and after) and the UndoMark transactions (`ProcessControl`) take the same path.

Earlier releases offered `dry_run`: it copied the saved part and tried the code in a separate batch process with `run_journal.exe`. 3.0.0 disabled it under the real-time visible modeling rule, so model writes run only step by step on the interactive NX main thread. `NxAnalyze.dll` still exports the older `RunJournal` fallback, which the Python server no longer calls.

The 2.3.0 version of this page drew controlled execution as a separate process; in fact only `dry_run` ever used one. That is corrected here.

## Design constraints

```mermaid
flowchart LR
    A["startup folder<br>write access<br>may need<br>admin rights"] ~~~ B["Defender<br>allow-list<br>fresh DLLs<br>not blocked"] ~~~ C["no network<br>service<br>no GUI freeze"]
    D["timer on the<br>UI thread:<br>one command<br>at a time<br>no background<br>NXOpen / UF<br>calls"] ~~~ E["one acked<br>step per write<br>no next write<br>before the ack"] ~~~ F["one NX per<br>Windows user<br>instances share<br>the queue"]
```

## Differences from the early design sketch

- **2.0 hand-drawn sketch (96 tools)**: a single chain, every command through LoadLibrary into a business DLL.
- **Actual loading structure**: basic modeling runs inside the bridge; the bridge loads business DLLs by export name; `ProcessTools` adds a second-stage dispatch; `NxUnfoldBtn` is reached through `NxAnalyze`.
- **2.3.0**: added the out-of-process dispatch layer, controlled execution, UndoMark transactions and hot-reloaded user extensions.
- **3.0.0**: progressive disclosure and the real-time visible safety gate (the pre-write gate); `nx_batch` and `dry_run` disabled.
- **3.0.1**: the skill contract and its acceptance gate.
- **3.0.2**: step receipts with `nx_step` acknowledgement and one Builder commit per execute; the gate relaxed to a usable NX window, with other applications allowed in front.

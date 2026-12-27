# NX MCP | Model in Siemens NX from an MCP client
[![Release](https://img.shields.io/github/v/release/wu1121740503-cmyk/nx-mcp-native)](https://github.com/wu1121740503-cmyk/nx-mcp-native/releases)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/platform-Windows%20x64-0078D6)](#install-or-upgrade)
[![Siemens NX](https://img.shields.io/badge/Siemens%20NX-2512%20%C2%B7%202612-009999)](docs/VERSIONS.en.md)
[![MCP tools](https://img.shields.io/badge/MCP%20tools-163-8A2BE2)](docs/TOOLS.md)

> **Public distribution:** the bundled search index contains project patterns only. Import local references for NXOpen/UF signatures. The field `nx_unfold` tool also needs a site thickness-measurement module. Read [distribution and dependency notes](docs/PUBLIC_DISTRIBUTION.en.md). [Release notes](RELEASE_NOTES_v3.0.2.en.md) · [中文发布说明](RELEASE_NOTES_v3.0.2.zh-CN.md).

For a source checkout, run `python -B scripts/build_api_index.py --patterns-only` before build/stage to create the project index. Import your local references first if complete API signatures are needed. Public prebuilt packages already include the project-only index.

[简体中文](README.md) · [Port to another NX release](docs/VERSIONS.en.md) · [Tool index](docs/TOOLS.md) · [Release notes](RELEASE_NOTES_v3.0.2.en.md) · [Live test record](docs/STEP_EXECUTION.en.md) · [Test results](docs/VALIDATION.md) · [Vision and roadmap](docs/ROADMAP.en.md)

Connect a local MCP client to an existing NX UI session. Query exact geometry, create native features and read back modeling results through NXOpen and the C++ bridge. Requests run on the UI thread of the running NX instance; face, edge and body tags, bounding boxes, normals and surface evaluation are available for exact positioning.

## Changes in 3.0.2

- Fixes an omission in the v3.0.0 / v3.0.1 progressive-disclosure implementation: 58 registered tools were assigned to no domain group, so clients could neither see nor call them. Domain groups grow from 14 to 22 so that all 163 registered tools are reachable, and new regression cases guard against a repeat.
- Other applications can stay in the foreground during modeling. An explicit `nx_status(focus_once=true)` activates NX once for a connection test and clears a leftover always-on-top flag.
- New persistent `nx_step` receipt. Each synchronous write completes one logical step, regenerates the view, reads back the change and returns `meta.step`; the client presents the result and acknowledges the receipt before submitting the next write.
- Receipts are bound to the actual NX PID, window thread and work part. A Work/Display part mismatch returns an error; reopening an already loaded part no longer fails.
- Controlled journals retain prepare/execute approval. Review rejects repeated Builder commits, background threads and child processes, with an additional created-feature check during execution.
- Discovery starts with 12 L0 tools. Load a domain with `nx_tools_load` and release it with `nx_tools_unload`.
- Skill intent search and structural validation support template reuse. Structural validation retains draft status until the required live evidence is available.

[Release notes](RELEASE_NOTES_v3.0.2.en.md) · [中文发布说明](RELEASE_NOTES_v3.0.2.zh-CN.md) · [Live evidence and scope](docs/STEP_EXECUTION.en.md) · [Changelog](CHANGELOG.md)

Version 3.0.1 added progressive disclosure (`tools/list` initially exposes only 12 L0 tools; the rest load on demand by domain group through `nx_tools_load`), a foreground write gate for model writes and a skill package contract. See the [3.0.1 release notes](RELEASE_NOTES_v3.0.1.en.md) and the [live acceptance card](docs/LIVE_ACCEPTANCE_CARD.md).

Version 2.3 added the uniform JSON envelope, annotations and parameter help for every canonical tool, read-only model queries, transactions, undo, asynchronous progress, user extensions, selected-edge Builder features and Chinese client configurations. See [2.3 scope and measured results](docs/UPGRADE_2.3.zh-CN.md), [Chinese client configurations](mcp_agent_config/README_中文.md) and the [controlled execution contract](docs/EXECUTION_SEARCH.md).

## Connect

Ask the client to call `nx_status`, then `nx_bodies` and `nx_features`, and report the actual session and part using read-only calls. For an explicit activation test, add one request.

```json
{"name":"nx_status","arguments":{"focus_once":true}}
```

Keep NX open, responsive and restored, with blocking modal dialogs closed. Another application may cover NX while its UI thread executes and refreshes each step.

The [client guide](docs/CLIENTS.md) covers Codex, generic JSON and mcporter. Ready-made client configurations and skill packages live in [mcp_agent_config](mcp_agent_config/README_中文.md); see the [first surface example](docs/EXAMPLES.en.md).

## Quick start

1. Download the `nx-mcp-v3.0.2-nx<version>-win-x64.zip` matching your NX file version from [Releases](https://github.com/wu1121740503-cmyk/nx-mcp-native/releases), verify it against the attached SHA-256 sums, and extract it to a writable folder such as `C:\NX-MCP`.
2. Open PowerShell in the folder containing README.md and run `.\scripts\stage.ps1 -NxBase "<NX root>"`. Copy the five DLLs, Python modules and configuration generated under `stage\<version>` following the [installation table](#install-or-upgrade).
3. Merge the `mcpServers.nx` entry from the generated `mcp.local.json` into your client configuration. Start NX, verify the connection with the read-only prompt above, then run `nx_doctor` for a self-check. After reconnecting, `initialize.serverInfo.version` should report `3.0.2`.

## Model one step at a time

1. Inspect the instance, part and current object tags, then load the relevant domain.
2. Submit one logical feature or homogeneous operation. Fixed compound tools such as a ring may contain several native features within a single logical operation.
3. Check `ok` and `meta.step`, including `view_refreshed`, counts, deltas, created features and the body-check summary. Present the result to the user.
4. Acknowledge that exact receipt.

```json
{"name":"nx_step","arguments":{"action":"ack","step_id":"<meta.step.step_id from the previous write>"}}
```

5. Resolve current tags before the next write. `STEP_ACK_REQUIRED` pauses further writes. `STEP_STATE_CHANGED` indicates that the model changed after the receipt was captured.

For detailed features, search the skill library first, query local API signatures, prepare minimal code, obtain user approval, execute it and inspect the step receipt. Fixed tools cover standard stock and process steps; appearance blends, complex chamfers and non-standard geometry are refined through native NXOpen Builders.

Modeling writes through `nx_batch` and `dry_run` are rejected. Asynchronous `nx_job` calls are limited to read-only queries. A Python deadline takes effect after an active native NX call returns, so query the execution result before retrying a timed-out operation.

## Choose a build

| ugraf.exe file version | Evidence | Deployment |
|---|---|---|
| 2512.1700 | All five DLLs built. 2.3 public MCP interface and throwaway-model regression verified; see the measured table for scope. The 3.0.2 interactive regression is pending. | Use a matching build and run the live check. |
| 2612.1700 | All five DLLs built. Native golden samples and desktop MCP verification recorded separately; the 3.0.2 desktop-focus and step-execution regression was completed on this version. | Start this version alone and verify the live bridge. |
| Other releases and updates | Port and test on the target installation. | Follow the [version guide](docs/VERSIONS.en.md). |

The registry contains **163 canonical tools**, 12 of them exposed at startup and the rest loaded on demand across 22 domain groups through `nx_tools_load`; compatibility aliases remain on the server. The count describes interface coverage — test records describe exercised behavior. See the [validation record](docs/VALIDATION.md) for older releases.

## Install or upgrade

Use Windows x64, a working NX installation, Python 3.10+ and an MCP client supporting local stdio. The server uses the Python standard library. Save work, exit the nx MCP server and back up the runtime before upgrading; exit NX when replacing loaded DLLs.

1. Extract the package to a writable folder such as `C:\NX-MCP`. Open PowerShell in its root. Replace the example with the actual folder containing `NXBIN`.

```powershell
$nx = 'D:\Program Files\Siemens\DesigncenterNX2512'
(Get-Item "$nx\NXBIN\ugraf.exe").VersionInfo.FileVersion
python --version
```

2. For a release archive with matching `bin\<version>`, stage the files below. For a source checkout or another target, first [build from the target SDK](docs/VERSIONS.en.md). The script prefers a local build under `build\<version>`.

```powershell
python -B .\scripts\build_api_index.py --patterns-only
.\scripts\stage.ps1 -NxBase $nx
```

3. Open `stage\<version>`. The script verifies tool discovery, annotations, parameter help and the uniform envelope, and generates a configuration for this computer. Use a fresh `-Destination` to stage another copy.

| Staged files | Destination |
|---|---|
| `startup\NxMcpBridge.dll` | The startup directory actually scanned by the selected NX instance (installation folder, or a location set through user or custom-directory configuration). Follow your site's loading policy; installation folders may require elevated write access. |
| Contents of `nx-mcp\` | `%LOCALAPPDATA%\nx-mcp\` under the account running NX, preserving the relative paths of the Python modules, the four extension DLLs, `src\native` and the index. |
| `mcp.local.json` | Merge the `mcpServers.nx` entry into the client configuration. A [generic example](config/mcp.example.json) is included. |

Configure one bridge startup entry per NX instance. Check the actual loaded DLL paths, because duplicate bridges compete for the shared queue. Keep the full DLL set aligned with the NX file version.

4. Start the selected NX release. Use the same Windows account for NX and Python. Run one NX instance at a time because each instance polls the same user queue. Wait for the application to become idle, then run this read-only check.

```powershell
python -B .\scripts\check_mcp.py --server "$env:LOCALAPPDATA\nx-mcp\nx_mcp_server.py" --nx-base $nx --live
```

5. Look for `Connected to cpp_native`. Reload the nx service in your client. A server that was already running keeps the code it imported at startup, so reconnect after updating Python and confirm that `initialize.serverInfo.version` reports `3.0.2`. On a copy of a test part, read `nx_bodies` and create the first feature following [model one step at a time](#model-one-step-at-a-time).

## Verification scope

The NX2612 UI-session regression for this version recorded the following results.

| Check | Result |
| --- | --- |
| Separate block, cylinder and ring steps | Body count progressed through 1, 2 and 3 with individual receipts |
| Writes before acknowledgement | Three requests rejected with `STEP_ACK_REQUIRED` |
| Negative cylinder diameter | Native NX error retained and topology counts restored after rollback |
| Another window in front of NX | Foreground HWND unchanged across each modeling write, NX topmost flag clear |
| Thread, display and refresh | Native thread matched the NX window thread, Work/Display part matched, refresh completed |
| Restore original work part | Passed |

The offline regression suite passes 113 cases across 9 suites, including the guard that every registered tool is reachable. The live regression covers three modeling steps and one negative case; independent sample parts, three identical-input repetitions, rollback geometry hashes and complete skill verification remain pending. The NX2512 interactive regression for this release is also pending. **Counts and passing checks do not mean every parameter combination of every tool has been validated live.** Read historical results with their recorded version and execution channel. [Live evidence and scope](docs/STEP_EXECUTION.en.md) · [2.3 measured scope](docs/UPGRADE_2.3.zh-CN.md)

## Tools and skills

- Read expressions, attributes, assembly structure, BOM, diagnostics, layers and dependencies with `nx_query`, using pagination and field projection.
- Use face and edge tags, geometry properties, face evaluation and minimum distance for exact positioning. Resolve tags again after reopening a part.
- Run reviewed NXOpen code with JSON arguments and structured returns through `nx_run_journal`, with permission levels, UndoMarks, audit and rollback.
- Hot-load JSON/Python extensions and search skill templates by intent. Structural validation retains draft status until the required live evidence is available.
- Sheet-metal and process tools depend on licenses, materials, thickness and site-specific modules; see the [distribution and dependency notes](docs/PUBLIC_DISTRIBUTION.en.md).

The full index is in [docs/TOOLS.md](docs/TOOLS.md); calling `nx_tools_load()` with no arguments returns the description of all 22 domain groups.

## Repository map

| Location | Contents |
|---|---|
| `01_Bridge_CppNative_ACTIVE/` | Bridge, drafting, analysis and process-tool C++ sources |
| `02_MCP_Server/` | Python server, execution runtime, step receipts, skill contract and six JSON definitions under `src/native` |
| `scripts/` | Build, export checks, staging, MCP verification, regression suites and catalog generation |
| `config/` | Client and mcporter examples with placeholder paths |
| `mcp_agent_config/` | Configurations and Chinese modeling rules for Claude Code, Copilot, OpenCode and Codex |
| `examples/` | Ordered MCP requests, plus draft manifests and code scaffolds under `skills/` |
| `docs/` | Version guides, examples, tool index, live evidence, validation and sharing notes |

```mermaid
flowchart LR
    subgraph OUT["Out of process · Python stdio"]
        C["MCP client<br>JSON-RPC 2.0"] --> S["nx_mcp_server.py<br>163-tool registry<br>12 L0 tools disclosed by default · ≤ 20 visible"]
        S -->|"API search"| A["Local SQLite index<br>never enters NX"]
        S -->|"user extensions · 2s hot reload"| X["JSON + Python handler<br>runs as a controlled execute"]
        S -->|"modeling writes · controlled execute"| G{"pre-write gate<br>bridge-bound NX window usable<br>and previous step acked"}
        G --> T["one step at a time<br>read back → execute → body check → read back<br>returns meta.step · waits for nx_step ack"]
        S -->|"nx_skill_*"| K["skill contract<br>search → accept → promote<br>example skill still draft"]
        K -.->|"live acceptance runs step by step<br>each step passes the same gate and ack"| G
    end
    subgraph IN["NX main process"]
        B["NxMcpBridge.dll<br>loaded from startup · 50ms UI-thread timer"] --> H{"parse command<br>SEH guard: a crash fails only this command"}
        H -->|"basic modeling · 47 Do* handlers"| U1["UF calls inside the bridge"]
        H -->|"forming / extract / drafting / import-export"| N1["NxStep.dll"]
        H -->|"analysis / surfaces / dress-up / journal / transactions"| N2["NxAnalyze.dll"]
        N2 -->|"ProcessTools → handler"| N3["NxProcessTools.dll"]
        N2 -->|"UnfoldFaces"| N4["NxUnfoldBtn.dll"]
    end
    S -->|"read-only queries · no gate<br>command file · per-user file queue"| B
    T -->|"command file · per-user file queue"| B
    U1 --> W["In-process NXOpen / UFUN<br>write result"]
    N1 --> W
    N2 --> W
    N3 --> W
    N4 --> W
    W --> F["FreeLibrary · DLL replaceable, no restart"]
    F -.->|"reloaded on the next command"| H
    W ==>|"result {ok,data,meta,error}"| S
```

"Modeling writes" in the diagram means every non-read-only tool. "Controlled execute" is the prepare → user confirmation → execute flow of `nx_run_journal`; it passes through the same gate as ordinary write tools and runs on the current NX main thread. See [architecture diagrams](docs/ARCHITECTURE.en.md) for the full logic and layer notes.

`tools/list` works offline and initially returns only the 12 L0 tools. `nx_locations` exposes the server's path cache. All tools return `{ok,data,meta,error}`. A successful `nx_status` round trip has `ok=true`, `data.connected=true` and `data.bridge="cpp_native"`. Modeling commands target the current work part and every write returns a `meta.step` receipt. Resolve tags again after reopening a part.

## Operating notes

- Use a disposable part first. `nx_save` writes the active part. `nx_close_part` saves before closing. `nx_onestep` can remove input sheets. `nx_run_journal` executes local code. Restrict it to reviewed scripts and trusted clients.
- For `NX_BRIDGE_NOT_RUNNING`, check `%LOCALAPPDATA%\nx-mcp\bridge-native.log` and the startup DLL. When process tools fail, verify the NxAnalyze and NxProcessTools pair and all six JSON definitions. Field unfolding also requires the matching `NxUnfoldBtn.dll`.
- To roll back, exit both processes and restore the previous startup DLL, runtime and client configuration together. Confirm `nx_status`. When switching versions, switch the full DLL set because the user directory is shared.
- This independent integration requires an installed, licensed copy of NX and suitable module entitlements. Obtain SDKs, templates and vendor documentation through your own installation. [Distribution and rights](docs/SHARING.md)

## Vision

Our thesis: when AI agents drive CAD software, the efficiency gains still come from plugin tools — but those plugins will be developed, deployed and tested by the AI itself under our prompts, becoming the agent's skills. The hot-swappable business-DLL architecture, SEH fault isolation and extensible tool registry exist for that direction, and since 2.3.0 unlimited user JSON/Python extensions hot-reload; `mcp_agent_config/` ships skill-package samples for four client families. See the [vision and roadmap](docs/ROADMAP.en.md).

## License

Project code is released under the [MIT License](LICENSE). This is an independent community integration, not affiliated with Siemens; users must provide their own licensed NX installation. Contributions via [issues](https://github.com/wu1121740503-cmyk/nx-mcp-native/issues) and [pull requests](https://github.com/wu1121740503-cmyk/nx-mcp-native/pulls) are welcome — see the [contributing guide](CONTRIBUTING.md).

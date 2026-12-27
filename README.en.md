# NX MCP | Model in Siemens NX from an MCP client
[![Release](https://img.shields.io/github/v/release/wu1121740503-cmyk/nx-mcp-native)](https://github.com/wu1121740503-cmyk/nx-mcp-native/releases)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/platform-Windows%20x64-0078D6)](#install-or-upgrade)
[![Siemens NX](https://img.shields.io/badge/Siemens%20NX-2512%20%C2%B7%202612-009999)](docs/VERSIONS.en.md)
[![MCP tools](https://img.shields.io/badge/MCP%20tools-155-8A2BE2)](docs/TOOLS.md)

> **Public distribution:** the bundled search index contains project patterns only. Import local references for NXOpen/UF signatures. The field `nx_unfold` tool also needs a site thickness-measurement module. Read [distribution and dependency notes](docs/PUBLIC_DISTRIBUTION.en.md). [Release notes](RELEASE_NOTES_v3.0.1.en.md) · [中文发布说明](RELEASE_NOTES_v3.0.1.md).

For a source checkout, run `python -B scripts/build_api_index.py --patterns-only` before build/stage to create the project index. Import your local references first if complete API signatures are needed. Public prebuilt packages already include the project-only index.

[简体中文](README.md) · [Port to another NX release](docs/VERSIONS.en.md) · [Tool index](docs/TOOLS.md) · [Examples](docs/EXAMPLES.en.md) · [Test results](docs/VALIDATION.md) · [Vision and roadmap](docs/ROADMAP.en.md)

Connect a desktop MCP client to a local Windows NX session. Inspect the work part, create geometry from dimensions, and use NX to check the result. A Python server speaks JSON-RPC over stdio. A native startup DLL processes requests on the NX UI thread through a per-user file queue.

**Try this first**

> Call nx_status and report the bridge type and work part. If connected, call nx_bodies and nx_features. Summarize the body types, counts, and features. Use read-only calls throughout.

The [client guide](docs/CLIENTS.md) covers Codex, generic JSON and mcporter. The [sample sequence](examples/surface.json) creates four points and checks the resulting surface.

Version 3.0.1 adds progressive disclosure (`tools/list` initially exposes only 12 L0 tools; the rest load on demand by 14 domain groups through `nx_tools_load`), a foreground write gate (writes require the NX window to be visible in the foreground; `dry_run`, `nx_batch` writes and `nx_job` write jobs are rejected) and a skill package contract with an acceptance gate, and completes a 5/5 live modeling acceptance in an NX2612 foreground session. See the [3.0.1 release notes](RELEASE_NOTES_v3.0.1.en.md), the [live acceptance card](docs/LIVE_ACCEPTANCE_CARD.md) and the [changelog](CHANGELOG.md).

Version 2.3 adds the uniform JSON envelope, read-only model queries, transactions, undo, asynchronous progress, user extensions and selected-edge Builder features. See [2.3 scope and measured results](docs/UPGRADE_2.3.zh-CN.md), [Chinese client configurations](mcp_agent_config/README_中文.md) and the [controlled execution contract](docs/EXECUTION_SEARCH.md).

## Quick start

1. Download the `nx-mcp-v3.0.1-nx<version>-win-x64.zip` matching your NX file version from [Releases](https://github.com/wu1121740503-cmyk/nx-mcp-native/releases), verify it against the attached SHA-256 sums, and extract it to a writable folder such as `C:\NX-MCP`.
2. Open PowerShell in the folder containing README.md and run `.\scripts\stage.ps1 -NxBase "<NX root>"`. Copy the five DLLs, Python modules and configuration generated under `stage\<version>` following the [installation table](#install-or-upgrade).
3. Merge the `mcpServers.nx` entry from the generated `mcp.local.json` into your client configuration. Start NX, verify the connection with the read-only prompt above, then run `nx_doctor` for a self-check. Ready-made client configurations and skill packages live in [mcp_agent_config](mcp_agent_config/README_中文.md); see the [first surface example](docs/EXAMPLES.en.md).

## Choose a build

| ugraf.exe file version | Evidence | Deployment |
|---|---|---|
| 2512.1700 | All five DLLs built. Batch modeling and reopen passed. Desktop MCP communication checked. | Use a matching build and run the live check. |
| 2612.1700 | All five DLLs built. Batch modeling and reopen passed. Desktop startup still needs verification. | Start this version alone and verify the live bridge. |
| Other releases and updates | Port and test on the target installation. | Follow the [version guide](docs/VERSIONS.en.md). |

Both batch sessions reopened **one solid and five sheets**. MCP 2.3 advertises **155 canonical tools** with compatibility aliases. `nx_flatpattern` now uses the native SheetMetal Builder; field unfold and closed-hem modules are packaged. See the [validation record](docs/VALIDATION.md) for license requirements, sweep behavior and the exact test scope.

## Install or upgrade

Use Windows x64, a working NX installation, Python 3.10+ and an MCP client supporting local stdio. The server uses the Python standard library. Python 3.14 was used for verification. Save work, exit NX and the nx MCP server, and back up any previous runtime, startup DLL and client configuration.

1. Extract the package to a writable folder such as `C:\NX-MCP`. Open PowerShell in its root. Replace the example with the actual folder containing `NXBIN`.

```powershell
$nx = 'D:\Program Files\Siemens\DesigncenterNX2512'
(Get-Item "$nx\NXBIN\ugraf.exe").VersionInfo.FileVersion
python --version
```

2. For a release archive with matching `bin\<version>`, stage the files below. For a source checkout or another target, first [build from the target SDK](docs/VERSIONS.en.md). The script prefers a local build under `build\<version>`.

```powershell
.\scripts\stage.ps1 -NxBase $nx
```

3. Open `stage\<version>`. The script verifies tool discovery and generates a configuration for this computer. Use a fresh `-Destination` to stage another copy.

| Staged files | Destination |
|---|---|
| `startup\NxMcpBridge.dll` | `<NX root>\UGII\startup\NxMcpBridge.dll` or the startup location approved by your NX administrator. Installation folders may require elevated write access. |
| Contents of `nx-mcp\` | `%LOCALAPPDATA%\nx-mcp\` under the account running NX. Put the four extension DLLs, including `NxUnfoldBtn.dll`, next to `nx_mcp_server.py`. Preserve `src\native` and `unfold.ini`. |
| `mcp.local.json` | Merge the `mcpServers.nx` entry into the client configuration. A [generic example](config/mcp.example.json) is included. |

4. Start the selected NX release. Use the same Windows account for NX and Python. Run one NX instance at a time because each instance polls the same user queue. Wait for the application to become idle, then run this read-only check.

```powershell
python -B .\scripts\check_mcp.py --server "$env:LOCALAPPDATA\nx-mcp\nx_mcp_server.py" --nx-base $nx --live
```

5. Look for `Connected to cpp_native`. Reload the nx service in your client. Call `nx_locations` to confirm the configured paths, then `nx_status` to confirm the active work part. On a copy of a test part, start with `nx_bodies` and follow the [first surface example](docs/EXAMPLES.en.md).

## Repository map

| Location | Contents |
|---|---|
| `01_Bridge_CppNative_ACTIVE/` | Bridge, drafting, analysis and process-tool C++ sources |
| `02_MCP_Server/` | Python entry point, client, dispatcher and six JSON definitions under `src/native` |
| `scripts/` | Build, export checks, staging, MCP verification, geometry tests and catalog generation |
| `config/` | Client and mcporter examples with placeholder paths |
| `examples/` | Ordered MCP requests |
| `docs/` | Version guides, examples, parameter index, validation and sharing notes |

```mermaid
flowchart LR
    subgraph OUT["Out of process · Python stdio"]
        C["MCP client<br>JSON-RPC 2.0"] --> S["nx_mcp_server.py<br>155-tool registry"]
        S --> D{"dispatch"}
        D -->|"API search"| A["Local SQLite index<br>never enters NX"]
        D -->|"user extensions · 2s hot reload"| X["JSON + Python handler"]
        D -->|"modeling / query"| LK["Model lock + UndoMark transaction<br>rollback on failure"]
        D -->|"controlled execution"| E["prepare → confirm → execute<br>permission tiers · audit"]
    end
    subgraph IN["NX main process"]
        B["NxMcpBridge.dll<br>loaded from startup · 50ms UI-thread timer"] --> P{"parse command"}
        P -->|"basic modeling · 60 Do* commands"| U1["UF calls inside the bridge"]
        P -->|"process / analysis / dress-up"| L["LoadLibrary + SEH guard<br>intercepts 0xC0000005"] --> Z["NxAnalyze → ProcessTools → handler<br>NxStep · NxProcessTools · NxUnfoldBtn"]
        Z --> U2["In-process NXOpen / UFUN"]
    end
    LK -->|"command file · per-user file queue"| B
    E -.->|"separate NX batch process<br>not inside the NX main process"| X2["run_journal subprocess"]
    X -.-> E
    U1 --> W["Write result"]
    U2 --> W
    W --> F["FreeLibrary · DLL replaceable, no restart"]
    F -.->|"reload new build on next call"| L
    W ==>|"result · {ok,data,meta,error}"| S
```

See [architecture diagrams](docs/ARCHITECTURE.en.md) for the full logic and layer notes.

`tools/list` works offline. `nx_locations` exposes the server's path cache. All tools return `{ok,data,meta,error}`. A successful `nx_status` round trip has `ok=true`, `data.connected=true` and `data.bridge="cpp_native"`. Resolve tags again after reopening a part.

## Operating notes

- Use a disposable part first. `nx_save` writes the active part. `nx_close_part` saves before closing. `nx_onestep` can remove input sheets. `nx_run_journal` executes local code. Restrict it to reviewed scripts and trusted clients.
- For `NX_BRIDGE_NOT_RUNNING`, check `%LOCALAPPDATA%\nx-mcp\bridge-native.log` and the startup DLL. When process tools fail, verify the NxAnalyze and NxProcessTools pair and all six JSON definitions. Field unfolding also requires the matching `NxUnfoldBtn.dll`.
- To roll back, exit both processes and restore the previous startup DLL, runtime and client configuration together. Confirm `nx_status`. When switching versions, switch the full DLL set because the user directory is shared.
- This independent integration requires an installed, licensed copy of NX and suitable module entitlements. Obtain SDKs, templates and vendor documentation through your own installation. [Distribution and rights](docs/SHARING.md)

## Vision

Our thesis: when AI agents drive CAD software, the efficiency gains still come from plugin tools — but those plugins will be developed, deployed and tested by the AI itself under our prompts, becoming the agent's skills. The hot-swappable business-DLL architecture, SEH fault isolation and extensible tool registry exist for that direction, and since 2.3.0 unlimited user JSON/Python extensions hot-reload; `mcp_agent_config/` ships skill-package samples for four client families. See the [vision and roadmap](docs/ROADMAP.en.md).

## License

Project code is released under the [MIT License](LICENSE). This is an independent community integration, not affiliated with Siemens; users must provide their own licensed NX installation. Contributions via [issues](https://github.com/wu1121740503-cmyk/nx-mcp-native/issues) and [pull requests](https://github.com/wu1121740503-cmyk/nx-mcp-native/pulls) are welcome — see the [contributing guide](CONTRIBUTING.md).

# NX MCP | Model in Siemens NX from an MCP client
[![Release](https://img.shields.io/github/v/release/wu1121740503-cmyk/nx-mcp-native)](https://github.com/wu1121740503-cmyk/nx-mcp-native/releases)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)
![Platform](https://img.shields.io/badge/platform-Windows%20x64-0078D6)
![Siemens NX](https://img.shields.io/badge/Siemens%20NX-2512%20%C2%B7%202612-009999)
![MCP tools](https://img.shields.io/badge/MCP%20tools-155-8A2BE2)

> **Public distribution:** the bundled search index contains project patterns only. Import local references for NXOpen/UF signatures. The field `nx_unfold` tool also needs a site thickness-measurement module. Read [distribution and dependency notes](docs/PUBLIC_DISTRIBUTION.en.md). [Release notes](RELEASE_NOTES_v2.3.0.en.md) · [中文发布说明](RELEASE_NOTES_v2.3.0.md).

For a source checkout, run `python -B scripts/build_api_index.py --patterns-only` before build/stage to create the project index. Import your local references first if complete API signatures are needed. Public prebuilt packages already include the project-only index.

[简体中文](README.md) · [Port to another NX release](docs/VERSIONS.en.md) · [Tool index](docs/TOOLS.md) · [Examples](docs/EXAMPLES.en.md) · [Test results](docs/VALIDATION.md) · [Vision and roadmap](docs/ROADMAP.en.md)

Connect a desktop MCP client to a local Windows NX session. Inspect the work part, create geometry from dimensions, and use NX to check the result. A Python server speaks JSON-RPC over stdio. A native startup DLL processes requests on the NX UI thread through a per-user file queue.

**Try this first**

> Call nx_status and report the bridge type and work part. If connected, call nx_bodies and nx_features. Summarize the body types, counts, and features. Use read-only calls throughout.

The [client guide](docs/CLIENTS.md) covers Codex, generic JSON and mcporter. The [sample sequence](examples/surface.json) creates four points and checks the resulting surface.

Version 2.3 adds the uniform JSON envelope, read-only model queries, transactions, undo, asynchronous progress, user extensions and selected-edge Builder features. See [2.3 scope and measured results](docs/UPGRADE_2.3.zh-CN.md), [Chinese client configurations](mcp_agent_config/README_中文.md) and the [controlled execution contract](docs/EXECUTION_SEARCH.md).

## Quick start

1. Download the `nx-mcp-v2.3.0-nx<version>-win-x64.zip` matching your NX file version from [Releases](https://github.com/wu1121740503-cmyk/nx-mcp-native/releases), verify it against the attached SHA-256 sums, and extract it to a writable folder such as `C:\NX-MCP`.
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
flowchart TB
    subgraph OUT["Out of process"]
        C["MCP client<br>AI clients speaking MCP · JSON-RPC 2.0"]
        S["nx_mcp_server.py<br>155-tool registry · path cache"]
        Q[("Per-user file queue<br>LOCALAPPDATA nx-mcp/queue<br>command and result paired by ID")]
        C -->|"tool call request"| S
        S -->|"serialize request to command file"| Q
        Q -->|"standardized result"| S
    end
    subgraph IN["NX main process · NX session"]
        B["NxMcpBridge.dll<br>loaded from UGII startup with NX, polled on the UI thread"]
        P["Parse command<br>resolve target DLL and export"]
        L["LoadLibrary<br>dynamically load business DLL"]
        H["SEH guard<br>__try / __except intercepts 0xC0000005"]
        Z["Business layer<br>NxStep.dll · NxAnalyze.dll<br>NxProcessTools.dll · NxUnfoldBtn.dll"]
        U["In-process UFUN / NXOpen calls<br>parts and geometry"]
        W["Write result file"]
        F["FreeLibrary release<br>DLL can be replaced, no NX restart"]
        B --> P --> L --> H --> Z --> U
        Z --> W --> F
        F -.->|"reload on next call after update"| L
    end
    Q -->|"periodic scan on UI thread"| B
    W ==>|"read execution result"| Q
```

<p align="center">
  <img src="https://raw.githubusercontent.com/wu1121740503-cmyk/nx-mcp-native/main/docs/images/nx-mcp-architecture.jpg" width="520" alt="NX MCP architecture: an out-of-process MCP client and Python server connect through a per-user file queue to the startup bridge inside the NX process, with dynamically loaded business DLLs, SEH protection and FreeLibrary hot release.">
</p>

Original hand-drawn architecture: the out-of-process MCP client and Python server reach the in-process startup bridge through a per-user file queue; business DLLs load dynamically (LoadLibrary) and release after the call (FreeLibrary), so a rebuilt DLL replaces the old one without restarting NX. The tool count shown is the earlier 96-tool snapshot; the registry now lists 155 canonical tools.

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

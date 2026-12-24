# NX MCP | Model in Siemens NX from an MCP client

[简体中文](README.md) · [Port to another NX release](docs/VERSIONS.en.md) · [Tool index](docs/TOOLS.md) · [Examples](docs/EXAMPLES.en.md) · [Test results](docs/VALIDATION.md)

Connect a desktop MCP client to a local Windows NX session. Inspect the work part, create geometry from dimensions, and use NX to check the result. A Python server speaks JSON-RPC over stdio. A native startup DLL processes requests on the NX UI thread through a per-user file queue.

**Try this first**

> Call nx_status and report the bridge type and work part. If connected, call nx_bodies and nx_features. Summarize the body types, counts, and features. Use read-only calls throughout.

The [client guide](docs/CLIENTS.md) covers Codex, generic JSON and mcporter. The [sample sequence](examples/surface.json) creates four points and checks the resulting surface.

## Choose a build

| ugraf.exe file version | Evidence | Deployment |
|---|---|---|
| 2512.1700 | All four DLLs built. Batch modeling and reopen passed. Desktop MCP communication checked. | Use a matching build and run the live check. |
| 2612.1700 | All four DLLs built. Batch modeling and reopen passed. Desktop startup still needs verification. | Start this version alone and verify the live bridge. |
| Other releases and updates | Port and test on the target installation. | Follow the [version guide](docs/VERSIONS.en.md). |

Both batch sessions reopened **one solid and five sheets**. MCP advertises **130 unique tool names**, including the reserved `nx_flatpattern` entry. See the [validation record](docs/VALIDATION.md) for license requirements, sweep behavior and the exact test scope.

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
| Contents of `nx-mcp\` | `%LOCALAPPDATA%\nx-mcp\` under the account running NX. Put the three extension DLLs next to `nx_mcp_server.py`. Preserve `src\native`. |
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
| `02_MCP_Server/` | Python entry point, client, dispatcher and five JSON definitions under `src/native` |
| `scripts/` | Build, export checks, staging, MCP verification, geometry tests and catalog generation |
| `config/` | Client and mcporter examples with placeholder paths |
| `examples/` | Ordered MCP requests |
| `docs/` | Version guides, examples, parameter index, validation and sharing notes |

```text
MCP client → nx_mcp_server.py → nx_bridge_client.py → %LOCALAPPDATA%\nx-mcp\queue
                                                       ↓
                                              NxMcpBridge.dll  (ufsta)
                                                ├─ NxStep.dll
                                                └─ NxAnalyze.dll → NxProcessTools.dll
```

`tools/list` works offline. `nx_locations` exposes the server's path cache. A successful `nx_status` round trip returns `connected=1` and `bridge=cpp_native`. Resolve tags again after reopening a part.

## Operating notes

- Use a disposable part first. `nx_save` writes the active part. `nx_close_part` saves before closing. `nx_onestep` can remove input sheets. `nx_run_journal` executes local code. Restrict it to reviewed scripts and trusted clients.
- For `NX_BRIDGE_NOT_RUNNING`, check `%LOCALAPPDATA%\nx-mcp\bridge-native.log` and the startup DLL. When process tools fail, verify the NxAnalyze and NxProcessTools pair and all five JSON definitions.
- To roll back, exit both processes and restore the previous startup DLL, runtime and client configuration together. Confirm `nx_status`. When switching versions, switch the full DLL set because the user directory is shared.
- This independent integration requires an installed, licensed copy of NX and suitable module entitlements. Obtain SDKs, templates and vendor documentation through your own installation. [Distribution and rights](docs/SHARING.md)


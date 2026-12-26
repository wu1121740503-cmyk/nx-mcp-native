# Port the bridge to another NX installation

[Home](../README.en.md) · [中文版](VERSIONS.zh-CN.md) · [Test results](VALIDATION.md)

## Decide what to change

| Situation | Action | Acceptance test |
|---|---|---|
| Same NX file version on another drive, PC or user account | Regenerate the local MCP configuration and stage the runtime for that user. | Verify the template, paths, bridge and a scratch part. |
| Switching between 2512.1700 and 2612.1700 | Install the matching startup DLL, replace the four user DLLs, including field unfolding, as a set and switch the client environment. | Start only the target NX version. Verify desktop communication. |
| Another maintenance build of the same series | Read the exact file version. Build against that maintenance release's SDK. | Check dependencies, startup, geometry, save and reopen. |
| Another continuous release such as 2406, 2412 or 2506 | Compare builders, methods, enums and import libraries in the target SDK. | Verify every workflow you intend to use, with the applicable licenses. |
| NX 12 or earlier installation layouts | Locate ugraf.exe, SDK, templates and startup folder. Update detection and the relative paths in the source. | Start with the bridge and add each extension in turn. |
| Managed NX, site templates or centralized startup | Confirm the approved startup location, template, signing and save policies with the local NX administrator. | Create and reopen a disposable test part under the site configuration. |

`NX_MCP_NX_BASE` selects the installation used for path reporting in Python. Commands go to a per-user queue. Two NX processes running under the same account can consume each other's requests. Save and exit other instances before starting the target version.

## 1. Identify the installation

Run in PowerShell. The first command lists paths of active NX processes. Set `$nx` to the directory two levels above the executable. Change the drive and folder to match the machine.

```powershell
Get-Process ugraf -ErrorAction SilentlyContinue | Select-Object Id, Path
$nx = 'F:\Program Files\Siemens\Designcenter2612'
(Get-Item "$nx\NXBIN\ugraf.exe").VersionInfo.FileVersion
'NXBIN\ugraf.exe','UGOPEN\uf.h','UGOPEN\NXOpen\Session.hxx','UGII\templates\model-plain-1-mm-template.prt',
'DXFDWG\dxfdwg.def','NXBIN\run_journal.exe' |
    ForEach-Object { [pscustomobject]@{ File = $_ ; Found = Test-Path (Join-Path $nx $_) } }
```

Record the file version, maintenance level, SDK, MSVC toolset and part units. UGOPEN supplies the build files. `nx_new_part` copies the millimeter template. `nx_export_dwg` uses the DXFDWG settings file. The batch test uses `run_journal.exe`.

## 2. Locate the changes

| Layer | Files and entry points | Check for each release |
|---|---|---|
| MCP client | `mcpServers.nx.command`, `args` and `env` | Absolute Python and server paths, `NX_MCP_NX_BASE` |
| Python | `load_locations` in `02_MCP_Server/nx_mcp_server.py` | Explicit override, `UGII_BASE_DIR`, registry and directory scan. Correct a stale explicit path and restart the server. |
| Startup bridge | `ufsta`, `StartBridge` and `DoNewPart` in `NxMcpBridge.cpp` | Startup loading, UF functions, millimeter template and local queue |
| Drawing and forming | `NxStep.cpp` | Drawing and BodyDes APIs, translator settings and module licenses |
| Analysis and dispatch | `NxAnalyze.cpp` | NXOpen builders, batch path and `ProcessTools` export |
| Sketch, surfaces and features | `Process*.cpp`, `ProcessCommon.h`, six JSON schemas | Handler names, builder lifetimes, undo on failure and version-specific enums |

The sharing build resolves the template and DXFDWG definition relative to the running executable. Check the callers of `NxInstallFile` in the bridge and NxStep. If a release uses `UGII\ugraf.exe`, update the executable checks in `build.ps1` and `stage.ps1`, the Python search and relative C++ paths together. For custom templates, open the template in the target NX first, verify the units and access, and change both `DoNewPart` and the template shown by Python.

## 3. Rebuild and inspect

Use an x64 MSVC toolchain and Windows SDK supported by the target installation. The test system used Visual Studio 18 Community, MSVC 14.50.35717 and Windows SDK 10.0.26100.0. In the **x64 Native Tools Command Prompt for VS**, run `powershell -NoProfile`, then change to the repository root.

```powershell
$nx = 'F:\Program Files\Siemens\Designcenter2612'
$ver = (Get-Item "$nx\NXBIN\ugraf.exe").VersionInfo.FileVersion
Get-Command cl.exe, link.exe, dumpbin.exe
.\scripts\build.ps1 -NxBase $nx
.\scripts\check_exports.ps1 -Bin ".\build\$ver"
.\scripts\stage.ps1 -NxBase $nx -Destination ".\stage\$ver-trial"
```

The build produces five x64 DLLs, including the field `NxUnfoldBtn.dll` module. The startup module uses UF, while NXOpen extensions load on demand. On the 2612.1700 installation, resolving NXString and NXException required `libnxopencppcore.lib`. The build adds it when present. Keep headers, import libraries and the NX process on the same release. Use `-ExtraInclude` for your own authorized compatibility headers if needed.

```powershell
Get-ChildItem "$nx\UGOPEN" -Filter 'libnxopencpp*.lib' | Select-Object Name
dumpbin /exports ".\build\$ver\NxMcpBridge.dll" | Select-String ufsta
dumpbin /dependents ".\build\$ver\NxAnalyze.dll"
```

- **C1083** points to missing headers or include paths. Check the target UGOPEN tree and the exact header name.
- **C2039 or C2664** can indicate an API change. Inspect the factory, enum types, arguments, commit operation and ownership rules. Update the advertised schema and tests if a capability changes.
- **LNK1104 or LNK2019** calls for checking the x64 library directory, imported symbols and SDK components. Use `dumpbin /exports` against the matching NX library.
- **Loader errors 126 or 193** warrant checking dependencies, architecture, target process and site deployment rules.

## 4. Acceptance and rollback

1. Run `python -B .\scripts\check_mcp.py --nx-base $nx` for handshake, tool discovery and path resolution. Regenerate the index with `python -B .\scripts\catalog.py` after changing schemas.
2. In a dedicated PowerShell window, use the batch runner from the target installation. The commands below scope the NX environment to that shell and its children. The journal creates a new template copy. Available licenses and templates affect the result.

```powershell
$env:UGII_BASE_DIR = $nx
$env:SURF_TEST_DLL = (Resolve-Path ".\build\$ver\NxProcessTools.dll").Path
& "$nx\NXBIN\run_journal.exe" (Resolve-Path '.\scripts\surface_test.py').Path
Get-ChildItem "$env:TEMP\NX-MCP-test\*.log" | Sort-Object LastWriteTime -Descending |
    Select-Object -First 1 | Get-Content -Tail 6
```

3. Inspect the new log for `finished`, one solid, five sheets and three rejected invalid requests. The batch runner can return 0 after an exception. Check the log as well as the exit code.
4. Follow the [desktop installation steps](../README.en.md). Check `bridge-native.log` for `ufsta entered` and `bridge started`, then run the live test. Confirm the work part, execute the [surface example](EXAMPLES.en.md), save and reopen the copy, resolve fresh tags, and call `nx_body_check`.
5. Record version, licenses, hashes, tool count, successful operations and failures. Deploy all five DLLs, all Python modules, six JSON definitions, the API index and unfold configuration together. See the [2.3 report](UPGRADE_2.3.zh-CN.md) for layered validation. Restore the previous set together if the acceptance test fails.

## Troubleshooting

| Symptom | Diagnostic |
|---|---|
| Console waits on startup | A stdio server waits for input. Use the checker. A client should send notifications without waiting for a response. |
| Fewer than 155 canonical tools appear | Check the Python script path. Update all Python modules and six schemas, restart the server and refresh the client. User extensions are counted separately. |
| `nx_locations` succeeds and `nx_status` times out | Confirm startup loading, account and idle UI. Inspect the part for changes before retrying a timed-out modeling operation. |
| `Cannot load NxProcessTools.dll` | Check dependent DLLs, architecture and the per-user runtime. For an unknown handler, compare exports with the JSON definitions. |
| Part creation or DXF export fails | Check the template and `DXFDWG\dxfdwg.def`. Use a writable folder and a path representable by the Windows code page. |
| Another version responds | Close extra sessions, set `NX_MCP_NX_BASE`, restart the server and refresh paths with `nx_rediscover`. Confirm the process and work part. |
| A listed operation fails | Check module licenses, object types and intersections. Reproduce on a small isolated model, recording the exact arguments and error code. |


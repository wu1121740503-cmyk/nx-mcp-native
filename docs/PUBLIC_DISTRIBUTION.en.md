# GitHub distribution and local reference import

This release registers 155 canonical tools and includes project sources, Chinese client rules, and matching project-built DLLs. Its bundled SQLite database contains project documentation and FAQ patterns only (`metadata.coverage=project-only`). The existing full local workspace and reference index remain unchanged.

## Reference coverage

`nx_api_pattern` can search the bundled project knowledge. NXOpen Python/C++ signatures, UF function references, and the UF manual are not redistributed. `nx_api_search`, `nx_api_member`, and `nx_uf_doc` return those entries only after the corresponding references have been imported locally. Tool registration and a healthy `nx_doctor` result do not establish complete API coverage.

Keep your local references outside the repository. Run from the source root and replace the example paths:

```powershell
python -B .\scripts\build_api_index.py --api-data 'C:\NX-Private-References\api_data.js' --uf-doc 'C:\NX-Private-References\UF_API_Reference.md' --source-version 'NX2512 local reference' --output "$env:LOCALAPPDATA\nx-mcp\data\nx_api.sqlite"
```

The supported `api_data.js` format is an assignment containing a JSON object with C, PY, and CPP lists. The builder does not download or extract vendor documentation; its field accesses describe the expected local format. The UF input is UTF-8 Markdown. Either input can be omitted. Missing material is not reconstructed. Label the imported version accurately; renaming an NX2512 source label does not produce NX2612 signatures.

To rebuild project patterns only:

```powershell
python -B .\scripts\build_api_index.py --patterns-only
```

The default output is `02_MCP_Server/data/nx_api.sqlite`. `scripts/stage.ps1` copies that index into an installation set. Import references before staging if a complete local index is needed, or use `--output` to target a deployed runtime. Stop the MCP service before replacing its index, then reconnect. If `NX_MCP_API_DB` is set, use that database location.

Local reference sources and generated SQLite databases are ignored by Git. The project's `03_Reference/api_patterns.json` and import notes remain tracked. The public project index differs from the full local 241859-entry index used for the recorded 60-query timing test; those historical timings are not a new benchmark of the public index.

## Additional dependency of the field unfold module

The five-DLL set includes `NxUnfoldBtn.dll`. Its `nx_unfold` field implementation calls a thickness-measurement entry on every run. Set `NX_UNFOLD_MEASUREMENT_DLL` to a compatible site module; otherwise it uses the historical default `D:\LAYOUT\STARTUP\NXStripLayout.dll` and invokes `UnfoldThickness.Measure`. That site module is not included in this public release.

Configure its absolute path before starting NX if the module is available. The supplied `unfold.ini` defaults to `allow_default_thick=0`; missing thickness measurement stops the operation with error 8. An assumed thickness must not be reported as a measurement. `NX_MCP_UNFOLD_CONFIG` can select another configuration file. `nx_flatpattern` and `nx_hem` use different entry points; this dependency statement applies to the field `nx_unfold` implementation.

The recorded dual-version `unfold_planar_plate` cases used the test machine's site measurement module. A clean-machine, all-feature validation with only the five bundled DLLs has not been performed. Read this environment condition together with the native results and DLL hashes.

## Installation, migration, and evidence

Replace `YOUR_USER`, Python, and NX paths in configuration templates before merging them. Deploy all five DLLs for the same SDK and preserve user extensions, state, executions, and an existing `unfold.ini`. Exit NX and MCP before replacing the full set, follow the main README, and reconnect.

Public evidence redacts personal paths, the original work-part name, and consumed confirmation values. Test numbers, statuses, timings, geometry counts, and DLL hashes are retained. Public evidence files therefore have different file hashes from the private originals. The 155-tool count describes registration and schema coverage, not exhaustive live coverage of every parameter. The NX2612 native tests do not replace a complete public stdio regression.

Keep the existing repository license; this update does not choose or replace it. Siemens SDK files, runtime libraries, real parts, and complete third-party references are not included.

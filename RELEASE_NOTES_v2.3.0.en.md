# NX MCP v2.3.0: controlled code execution, precise queries and native refinement tools

NX MCP v2.3.0 supports local NX modeling workflows on Windows with **155 canonical tools**. This release adds general queries, controlled NXOpen execution, transactions and asynchronous jobs, with explicit edge, face, curve and sketch selection. All 155 tools provide `annotations`, `outputSchema` and descriptions for top-level parameters. Duplicate names remain available as compatibility aliases.

## Main changes

- **Controlled code execution:** `nx_run_journal` / `nx_journal_execute` use `prepare → user confirmation → execute`, accept `args` and return JSON. Read, write and save permissions, UndoMark creation, failure rollback, audit records, timeout status queries and saved-part copy trials are included.
- **Precise queries:** `nx_query` covers expressions, attributes, assembly trees, BOM, diagnostics, layers and dependencies, with pagination, filtering and field projection. Geometry is located through real tags, geometric evaluation and distances. Assembly positions use absolute transforms in the work assembly, without estimating coordinates from screenshots.
- **Consistent protocol and task management:** responses use `{ok,data,meta,error}` and MCP `structuredContent`. New `nx_batch`, `nx_undo`, `nx_job` and `nx_doctor` tools provide transactions, rollback of a failed batch, progress notifications, cancellation and JSON Lines logs.
- **User extensions:** JSON manifests and Python handlers are no longer limited by the former ten-tool quota. Hot reload and Chinese templates are included. Extension calls still enter the controlled execution confirmation flow.
- **Native refinement Builders:** blends accept real edges, tangent chains, radius groups and variable-radius points; chamfers support asymmetric groups; holes use HolePackageBuilder. Profiles, extrusions and revolutions accept geometric segments or existing sketch/curve tags. Sketch operations, ribs, bosses, face-group drafts, local shell thicknesses, point-based patterns, threads, radius trials and finishing checks are extended.
- **Sheet metal tools:** `nx_flatpattern`, `nx_unfold`, `nx_hem` and `nx_bead` are integrated. The project unfold module and configuration template are included. `nx_hem` unfolds an existing closed hem. The field `nx_unfold` workflow additionally requires an existing thickness measurement module, as explained below.
- **Client guidance:** initialization returns the modeling SOP and tool selection instructions. Chinese configurations for Claude Code, Copilot, OpenCode and Codex include complete tool usage, units, defaults, examples and counterexamples.
- **Local API retrieval:** `nx_api_search`, `nx_api_member`, `nx_api_pattern` and `nx_uf_doc` use SQLite FTS5. Public packages include a project-only index built from project documents and FAQs, so `nx_api_pattern` is ready to use. They exclude the local `api_data.js`, UF manual and complete database derived from those references. Signature, member and UF documentation retrieval require the user's own authorized local references.

## Measured results

| Validation layer | Version | Result and timing |
| --- | --- | --- |
| Public MCP stdio golden cases | NX2512 | **39/39**; confirmed simple code execution round trip: median **630.317 ms**, maximum **748.486 ms** |
| Isolated native NX golden cases | NX2512 | **34/34**, including **29/29** modeling cases; median modeling C export call **19.075 ms** |
| Isolated native NX golden cases | NX2612 | **34/34**, including **29/29** modeling cases; median modeling C export call **38.346 ms** |
| Local API retrieval | Complete local index, 241,859 records | **60/60**; median **1.307 ms**, P95 **60.821 ms**, maximum **64.894 ms** |

For each native version, the remaining five cases comprise one read-only check, one expected-failure rollback and three parameter rejections. The longest native modeling call was approximately **1.78 seconds**, for field unfolding. Native timings exclude NX startup, fixture construction, MCP transport and cleanup; they are not directly comparable to stdio round trips. A copy trial includes a separate NX startup and took approximately **33.44 seconds** end to end.

These are results for the listed scenarios, not validation of every parameter combination across 155 tools. NX2612 has not completed the same public stdio coverage as NX2512. The 60 retrieval timings concern the complete local API index, not a new benchmark of the public project-only index. No identical-input, identical-environment comparison with another built-in tool was performed, and no speedup factor is claimed. Sanitized evidence, measured DLL hashes and reproduction scripts accompany the release.

## Upgrade and compatibility

1. Save work and exit NX and MCP. Back up the startup bridge, runtime directory and client settings. Preserve user extensions, execution audits, logs and any existing `unfold.ini`.
2. Select the **2512.1700** or **2612.1700** package matching the target `ugraf.exe` file version. Update the five DLLs, all Python modules and six tool definitions as a matching set.
3. Read business results from `data`, check `ok` first and use `error.hint` on failure. Stop parsing pipe-delimited field names. Strings deliberately returned by user code remain strings.
4. Use canonical names in new code: `nx_iset_linear`, `nx_unite`, `nx_subtract` and `nx_process_mirror_body`. Old aliases remain routable.
5. Prepare a concrete code execution plan, obtain actual user confirmation, then submit the confirmation token. Query the terminal state after a timeout instead of blindly repeating a write.
6. `nx_api_pattern` can search project documents and FAQs in the public package. Import authorized local API/UF references before using signature, member and UF documentation retrieval. These tools do not fetch documentation from the network, and a project-only index does not replace a signature library.
7. Merge the appropriate client configuration and reconnect MCP. Run `nx_status` and `nx_doctor`, then validate with a disposable test part.

The modeling convention remains: use fixed tools for rough geometry; look up signatures before refining with controlled native Builder code. Avoid the former all-edge, single-radius workflow for appearance fillets, chamfers and counterbore/countersink details. Follow “read tags → constrained sketch → primary features → details → `nx_body_check` + `nx_draft_analysis` → finishing check.” Repository documents: [modeling SOP](docs/建模SOP.md), [Chinese client configuration](mcp_agent_config/README_中文.md) and [upgrade and layered validation](docs/UPGRADE_2.3.zh-CN.md).

## Limits

- Controlled execution is intended for trusted local code. UndoMark cannot restore files already saved or other external I/O. Python cannot forcibly interrupt an outstanding native NX call; job cancellation takes effect at operation boundaries.
- `dry_run` uses the saved disk state, excludes unsaved edits and does not automatically clone assembly dependencies.
- Queries cover the work part and loaded information. BOM values count structural occurrences, and draft analysis uses sampling.
- The unfold golden case is a planar plate; flatpattern uses explicit thin-plate sheet metal conversion; hem uses a constructed closed return; bead uses a round section with formed ends; thread covers a symbolic external thread and a table-driven straight threaded hole. Actual materials, manufacturing rules, complex freeform geometry and other parameter combinations require field validation.
- The field unfolding workflow in `NxUnfoldBtn` calls `UnfoldThickness.Measure` in the separate `NXStripLayout.dll` thickness module. `NX_UNFOLD_MEASUREMENT_DLL` can point to an existing field module; the legacy default is `D:\LAYOUT\STARTUP\NXStripLayout.dll`. This module is **not** included in the five-DLL public package. With the default `allow_default_thick=0`, a missing module causes error 8. The local unfolding golden case used this field dependency and was not validated on a clean machine. The five-DLL package must not be described as a fully standalone unfolding suite. Do not substitute a default thickness for actual measurement.

## Release assets

- `nx-mcp-v2.3.0-nx2512.1700-win-x64.zip`: public prebuilt package for NX2512.
- `nx-mcp-v2.3.0-nx2612.1700-win-x64.zip`: public prebuilt package for NX2612.
- `nx-mcp-v2.3.0-source.zip`: repository source, Chinese client rules and reproduction scripts; excludes third-party references, local state and the complete derived API database.
- `nx-mcp-v2.3.0-evidence.zip`: sanitized measurements and coverage details.
- `SHA256SUMS.txt`: release asset checksums.


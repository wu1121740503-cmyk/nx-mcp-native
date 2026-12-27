# NX MCP 3.0.2 release notes

This update fixes desktop focus and observable-step execution, restores the 58 tools that progressive disclosure had left unreachable, and updates the bilingual README and client rules.

## Progressive disclosure: 58 tools restored

The v3.0.0 / v3.0.1 group definitions covered only 92 L1 tools. Another **58 registered tools belonged to neither L0 nor any domain group**, so `tools/list` could expose at most 104 tools. Affected tools include `nx_point`, `nx_bplane`, `nx_trimsheet`, `nx_bridgesurf`, `nx_studio_surface`, `nx_extension`, `nx_uf_doc`, all seven `nx_journal_*` tools, `nx_curvature_comb` and others that are core to modeling and reference lookup.

- Domain groups grow from 14 to **22**: Points & curves, Surface creation, Surface editing, Geometry inspection, Journal, Extract & transform, Orientation and Session management are added; `nx_sketch` joins sketch, `nx_array` joins pattern and `nx_uf_doc` joins skill. All 163 registered tools are reachable, none belongs to two groups, and every group has at most 8 tools.
- The routing text in `initialize` covers all 22 groups; the visible-tool cap is corrected to ≤ 24 to match what `_tools_load` enforces.
- `scripts/catalog.py` builds the index from the full registry; `docs/tools.json` and `docs/TOOLS.md` are regenerated with 163 tools.
- Three regression cases were added: every registered tool must belong to L0 or a group, no duplicate membership, and each group has at most 8 tools. Against v3.0.1's group definitions the new case fails and lists the 58 tools.

## Desktop focus and step execution

- Allow another app in the foreground. Explicit `nx_status(focus_once=true)` requests one activation during testing and clears a leftover topmost flag.
- Add persistent `nx_step` receipts. Refresh and read back each write, then require acknowledgement before the next write. Interrupted receipts support explicit state inspection and recovery.
- Verify the actual PID, NX window thread and matching Work/Display parts. Support reactivating an already loaded part.
- Reject repeated Builder commits and background execution during review. Roll back a controlled journal that creates multiple features.
- Retain draft status after skill structural validation. Live verification uses reviewed individual steps and recorded evidence.

## Validation

| Layer | Result |
| --- | --- |
| End-to-end visibility | initial `tools/list` = 12 (including `nx_step`); after loading each of the 22 groups in turn, **163 distinct tools visible = 163 registered** |
| Offline regression | **113 cases / 9 suites, all passing** (visibility 9, controlled execution 10, read-only queries 8, journal 8, runtime 24, MCP protocol 1, progressive disclosure 15, skill acceptance 27, step execution 11) |
| NX2612 live regression | Passed: three modeling writes, three unacknowledged-write rejections, one negative rollback, unchanged foreground focus while NX is covered, and restoration of the original work part |
| Native binaries | 10 DLLs identical to v2.3.0 by hash; not rebuilt |

The live regression covers three modeling steps and one negative case. Independent sample parts, three identical-input repetitions, rollback geometry hashes, complete skill verification and the current NX2512 regression remain pending. **Counts and passing checks do not mean every parameter combination of every tool has been validated live.** Per-check evidence and the scope statement are in [docs/STEP_EXECUTION.en.md](docs/STEP_EXECUTION.en.md).

## Correction to the 3.0.1 acceptance claim

The 3.0.1 release notes described a "5/5 live acceptance in an NX2612 foreground session". That wording has been corrected: the five checks reused block data and lacked independent samples, repeated runs and hash-restoration records, and the server connected at the time still reported version 2.3.0. The record is kept as history and is no longer presented as the 3.0.1 live acceptance conclusion.

## Upgrade

Reconnect MCP after the Python update and confirm that `initialize.serverInfo.version` reports `3.0.2`; a server that was already running keeps the code it imported at startup. This release changes Python behaviour only and reuses the existing native DLL builds, so an upgrade from v3.0.x only needs the `*.py` files under `nx-mcp\` overwritten. For an upgrade from v2.x follow the [3.0.1 release notes](RELEASE_NOTES_v3.0.1.md).

After reconnecting, `nx_tools_load()` should list 22 groups. To verify: `python -B scripts/check_progressive_disclosure.py` should report 15 passing cases.

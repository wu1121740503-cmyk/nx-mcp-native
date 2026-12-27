# NX MCP v3.0.1: progressive disclosure, foreground write gate, skill contract and NX2612 live acceptance

> **⚠ Two issues in this release have since been corrected:** ① the progressive-disclosure group definitions left 58 tools unassigned, so clients could not see or call them (104 visible instead of 155); ② the “5/5 live acceptance on NX2612” claim below was corrected in 3.0.2 — the five checks reused block data, lacked independent samples, repeated runs and hash-restoration records, and the server connected at the time still reported version 2.3.0. Both are addressed in [v3.0.2](RELEASE_NOTES_v3.0.2.en.md); use v3.0.2 instead. References below to “155 canonical tools”, “14 domain groups” and “5/5” describe v3.0.1 as shipped.

NX MCP v3.0.1 supports local NX modeling workflows on Windows. Building on the **155 canonical tools** of v2.3.0, this release restructures how tools are exposed, adds a foreground-visibility write gate, introduces a skill package contract with an acceptance gate, and completes the first live modeling acceptance in an NX2612 foreground session.

## What's new

- **Progressive disclosure (L0/L1/L2)**: `tools/list` initially exposes only **12 always-on L0 tools** (about 19 KB, down 92% from 155 tools / about 208 KB). The new `nx_tools_load` / `nx_tools_unload` tools load and unload tool groups on demand; at most 20 tools are visible at any moment. 14 domain groups: blank / sketch / sweep / detail / pattern / curve / surface / process / analysis / enumerate / finish / part / drawing / skill.
- **Foreground write gate**: every model write passes through `nx_visibility.require_foreground` before execution. The NX window must be foreground, visible, not minimized and free of modal dialogs, and the bridge-bound PID and `ugraf.exe` path must match the running instance. Any failing condition is hard-rejected with an actionable message and no model change occurs. `dry_run=true`, `nx_batch` multi-step writes and `nx_job` asynchronous write jobs are rejected at two server layers; `nx_job` accepts read-only tools only.
- **Skill package contract and acceptance gate**: `nx_skill_contract.py` defines the manifest schema (intent / keywords / preconditions / postconditions / golden_cases / applies_to / status / hash / fallback / template) and `nx_skill_tools.py` provides `nx_skill_search` / `nx_skill_status` / `nx_skill_accept` / `nx_skill_promote` / `nx_skill_deprecate`, registered under the skill group for on-demand loading. The acceptance gate requires at least one positive and one negative case; passing fixes the hash and promotes the skill to verified. See `examples/skills/edge_blend.*`.
- **Updated `initialize` instructions**: now include the L0/L1 routing rules, the modeling SOP, the parameter-route versus code-refinement-route criteria and prohibited behaviors.
- **Parameter help and tool definitions synced**: descriptions for `nx_run_journal`, `nx_job`, `nx_batch` and others now state the current rules; the native tool definition JSON files use a compact format with the tool count unchanged.
- **Source formatting normalized**: removed the doubled line spacing introduced by the package export. With blank lines ignored, sources, scripts and tool definitions are identical to v2.3.0.

## Validation

| Layer | Version | Result and timing |
| --- | --- | --- |
| Live foreground modeling acceptance | NX2612 | **5/5**: bracket / rollback / flange / query_tags / box. Block 0.73 s, ring 1.34 s, new part 0.60 s; save 0.13–0.85 s |
| Offline regression | NX not required | **94 cases / 8 suites, all passing**: visibility 8, controlled execution 9, read-only queries 8, journal 8, runtime 24, MCP protocol 1, progressive disclosure 12, skill acceptance 25 |

During live acceptance, deliberately creating a cylinder with a negative diameter returned UF rc=670087; the server rolled back (`rolled_back=true`), the feature count stayed at 2→2 and `body_check` still reported zero errors. `nx_face_evaluate` returned point [40,25,0] and normal [0,0,-1], and `nx_bodyinfo` returned bounding box [0,0,0,80,50,20], confirming that exact coordinates are available without screenshots. See [docs/live_acceptance_20261227_162000.json](docs/live_acceptance_20261227_162000.json) for the record and [docs/LIVE_ACCEPTANCE_CARD.md](docs/LIVE_ACCEPTANCE_CARD.md) for reproduction steps.

These are measurements of the listed scenarios and **do not mean that every parameter combination of all 155 tools has been validated live**. Live acceptance so far covers only the five cases above in an NX2612 foreground session. The full golden-sample set, the 20 fault-injection classes and the 10 resume tasks have not yet been run end to end on the v3 architecture, and NX2512 has not yet had a live acceptance on v3.

## Known limitations

1. **NX version mismatch**: when the configured NX version differs from the running bridge process, read-only queries work and writes are rejected by the gate until a matching NX instance is used.
2. **Windows only**: the foreground visibility check relies on Win32 APIs; all writes are rejected on other platforms.
3. **Live validation scope**: see the previous section.

## Upgrade and compatibility

1. Save work and exit NX and MCP. Back up the startup bridge, runtime directory and client settings.
2. Pick the set matching the target `ugraf.exe` file version and update the DLLs, all Python modules and tool definitions together; do not mix sets.
3. After reconnecting, `tools/list` returns only **12 L0 tools — this is expected**. Call `nx_tools_load()` to see the available groups, load what you need with `nx_tools_load(group="细节")`, and release it with `nx_tools_unload(group="细节")` when done. Client scripts that depend on the old full tool list need to be adapted.
4. Writes require the NX window to be in the foreground; `dry_run`, `nx_batch` writes and `nx_job` write jobs are no longer accepted.
5. Merge your client configuration, reconnect MCP, run `nx_status` and `nx_doctor` first, then validate on a test copy.

Modeling conventions and the modeling SOP are unchanged from v2.3.0. See [modeling SOP](docs/建模SOP.md), [Chinese client configuration](mcp_agent_config/README_中文.md) and [live acceptance card](docs/LIVE_ACCEPTANCE_CARD.md) in the repository.

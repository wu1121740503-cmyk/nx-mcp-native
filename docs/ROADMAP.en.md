# Vision and roadmap

[简体中文](ROADMAP.zh-CN.md) · [English guide](../README.en.md) · [Architecture diagrams](ARCHITECTURE.en.md)

## Core thesis

Engineering efficiency in CAD still comes from plugin tools. The difference is that the next generation of plugins will be developed, deployed and tested by AI agents themselves, guided by our prompts. To an AI agent, a plugin tool is simply a skill: an agent calling a plugin it built itself is far more flexible than calling a fixed, traditional add-on. For CAD software, skills are plugin tools.

The NX MCP architecture is designed for exactly this direction.

## Why the current architecture supports it

| Architectural element | What it means for AI-authored plugins |
|---|---|
| Six JSON tool definitions + ProcessTools dispatch | The tool registry is an extensible skill list: a new handler plus a JSON definition is a new skill |
| LoadLibrary / FreeLibrary dynamic business DLLs | An AI can compile a new DLL over the old one without restarting NX; the next call loads the new version |
| SEH guard (`__try`/`__except` intercepting 0xC0000005) | Crashes in AI-generated code cannot take down the NX process, allowing fast iterate-and-retry loops |
| User JSON/Python extensions with 2-second hot reload (since 2.3.0) | Lightweight AI-generated tools go live without compilation, still gated by controlled-execution confirmation and auditing |
| Skill-package contract: manifest + script + golden cases (since 3.0.1) | A new AI-authored skill starts as a draft; search matches Chinese intents and ranks verified skills before drafts; nothing is promoted without passing the acceptance gate |
| Pre-write gate + step receipts (3.0.x) | Whether a tool was written by a person or by AI, every write requires a usable NX window and runs one step at a time on the main thread with read-back; an unacknowledged receipt blocks the next write |
| `scripts/surface_test.py` plus nine offline regression suites (`check_*.py`) | Regression and acceptance tests the AI can run itself, closing the develop → deploy → self-test loop |
| Per-user file-queue IPC | No network service, no GUI freeze risk, minimal deployment surface — well suited to automation |

## Roadmap

### Done

- **v2.0.0**: 130 registered tools, 34 process tools with JSON definitions; compilation, export checks and isolated geometry regression on both the 2512.1700 and 2612.1700 SDKs; bilingual install / porting / validation docs, staging scripts and client configuration examples
- **v2.1.0–v2.2.0**: journal-manager tools, controlled code execution (prepare/execute confirmation, permissions, auditing, UndoMark), API search tools with a SQLite FTS5 index
- **v2.3.0**: 155 canonical tools (annotations, outputSchema, parameter help); seven read-only nx_query families; nx_batch/nx_undo/nx_job/nx_doctor transactions and job management; unlimited user JSON/Python extensions with 2-second hot reload; selected-edge Builder feature families; the official unfold entry point; Chinese skill configuration packages for four client families under `mcp_agent_config/`
- **v3.0.0**: progressive disclosure, where `tools/list` starts with 12 L0 tools and the rest load by domain group through `nx_tools_load` / `nx_tools_unload`; real-time visible safety gate, where writes require a usable NX window and the `dry_run` and `nx_batch` write channels are disabled
- **v3.0.1**: skill-package contract (manifest, preconditions/postconditions, golden cases) with five `nx_skill_*` tools and the `nx_skill_accept` acceptance gate plus its offline regression; the NX2612 desktop bridge deployed to the real startup directory, with a live record from a foreground session (its acceptance wording was corrected in 3.0.2)
- **v3.0.2**: domain groups grown from 14 to 22 so all 163 registered tools are reachable; persistent `nx_step` receipts with one acknowledgement per write; other applications may stay in the foreground during modeling; general code review rejects repeated Builder commits, background threads and child processes; 113 offline cases across 9 suites pass, and the NX2612 live check (three modeling steps, three blocked unacknowledged writes, one negative-case rollback) passes

### Near term

- Complete the outstanding 3.0.2 verification: three independent sample parts, three identical runs, geometric-hash rollback recovery, full skill acceptance and the current NX2512 check (see the [changelog](../CHANGELOG.md))
- Connect live evidence for skills: let `nx_skill_promote` read the live results written on the [live acceptance card](LIVE_ACCEPTANCE_CARD.md); today it only returns `LIVE_EVIDENCE_REQUIRED`
- Further decouple tool definitions from handlers to reduce the boilerplate for adding a tool
- Chain "compile → deploy → regress" into a single script usable by both humans and AI

### Exploration

- User JSON/Python hot-reload extensions (2.3.0) and the skill-package contract (3.0.1) have landed; the next step is AI generating new native `Process*` business modules and JSON definitions under prompt guidance, hot-loading and self-testing them, then registering them as new skills through the skill acceptance gate
- Automated acceptance with synthetic test parts, where the AI records failures and iterates on its own
- Grouped skills for product and process design: modeling → inspection → forming → drafting

Exploration items are subject to actual validation. Discussion is welcome via [issues](https://github.com/wu1121740503-cmyk/nx-mcp-native/issues).

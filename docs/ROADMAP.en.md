# Vision and roadmap

[简体中文](ROADMAP.zh-CN.md) · [English guide](../README.en.md) · [Architecture diagram](images/nx-mcp-architecture.jpg)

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
| `scripts/surface_test.py`, `scripts/check_mcp.py` and friends | Regression and acceptance tests the AI can run itself, closing the develop → deploy → self-test loop |
| Per-user file-queue IPC | No network service, no GUI freeze risk, minimal deployment surface — well suited to automation |

## Roadmap

### Done

- **v2.0.0**: 130 registered tools, 34 process tools with JSON definitions; compilation, export checks and isolated geometry regression on both the 2512.1700 and 2612.1700 SDKs; bilingual install / porting / validation docs, staging scripts and client configuration examples
- **v2.1.0–v2.2.0**: journal-manager tools, controlled code execution (prepare/execute confirmation, permissions, auditing, UndoMark), API search tools with a SQLite FTS5 index
- **v2.3.0**: 155 canonical tools (annotations, outputSchema, parameter help); seven read-only nx_query families; nx_batch/nx_undo/nx_job/nx_doctor transactions and job management; unlimited user JSON/Python extensions with 2-second hot reload; selected-edge Builder feature families; the official unfold entry point; Chinese skill configuration packages for four client families under `mcp_agent_config/`

### Near term

- Complete the online verification record for the 2612 desktop startup bridge
- Further decouple tool definitions from handlers to reduce the boilerplate for adding a tool
- Chain "compile → deploy → regress" into a single script usable by both humans and AI

### Exploration

- User JSON/Python hot-reload extensions have landed; the next step is AI generating new native `Process*` business modules and JSON definitions under prompt guidance, hot-loading them, self-testing and registering them as new skills
- Automated acceptance with synthetic test parts, where the AI records failures and iterates on its own
- Grouped skills for product and process design: modeling → inspection → forming → drafting

Exploration items are subject to actual validation. Discussion is welcome via [issues](https://github.com/wu1121740503-cmyk/nx-mcp-native/issues).

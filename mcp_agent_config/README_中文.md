> 本公开包为可移植模板。将 YOUR_USER、Python 与 NX 安装路径替换为本机实际值后再合并；完整 API 签名须按 docs/PUBLIC_DISTRIBUTION.zh-CN.md 导入。

# 中文 MCP 客户端配置包



本包只提供配置和项目规则，不自动改写客户端现有配置。先部署与 NX 版本匹配的服务器和 DLL，再合并需要的配置；不要整文件覆盖已有服务器设置。所有配置中的 Python、服务器、NX 目录已按本次生成参数展开为绝对路径；换机器或版本请重新运行 scripts/generate_agent_config.py。



| 客户端 | 合并的实际配置 | 自动读取的项目规则 | 技能目录 |

| --- | --- | --- | --- |

| Claude Code | ClaudeCode/.mcp.json → 项目根 .mcp.json | CLAUDE.md | .claude/skills/nx-native-modeling/ |

| Copilot in VS Code | Copilot/.vscode/mcp.json → 项目 .vscode/mcp.json | .github/copilot-instructions.md | .github/skills/nx-native-modeling/ |

| Copilot CLI | Copilot/mcp-config.cli.json → 用户 ~/.copilot/mcp-config.json | 项目指令按所用 CLI 版本配置 | 同上，按客户端技能支持情况启用 |

| OpenCode V2 | OpenCode/opencode.json → 项目 opencode.json | AGENTS.md | .opencode/skills/nx-native-modeling/ |

| OpenCode V1 | OpenCode/opencode.v1.json → 项目 opencode.json | AGENTS.md | .opencode/skills/nx-native-modeling/ |

| Codex | Codex/.codex/config.toml → 受信任项目 .codex/config.toml，或用户 ~/.codex/config.toml | AGENTS.md | .agents/skills/nx-native-modeling/ |



每套目录同时附 CLAUDE.md、SKILL.md、mcp.json 便于审阅和转换。Codex 实际读取 TOML；OpenCode 实际读取 opencode.json；Claude 实际读取带点的 .mcp.json；这些客户端不会因为放了通用 mcp.json 就自动生效。Copilot VS Code 的顶层 servers 与 Claude/CLI 的 mcpServers 不可混用。OpenCode V2 的 mcp.servers/disabled 与 V1 的 mcp.<name>/enabled 不可混用；请只合并对应版本模板。



技能子目录已包含建模 SOP 和完整工具参数说明，可整体复制；common/tools.json 是本次注册表快照。客户端可能要求首次启用本地 MCP 的信任确认，这是客户端行为。更新工具后重新生成文档；热重载需客户端支持 tools/list_changed，必要时刷新工具列表。



金样例回归：先阅读 scripts/benchmark_golden.py --help。它仅在当前已连接 NX 的临时零件运行嵌入样例，核对进程路径与指定版本，最后恢复原部件。每个版本分别运行，不得通过改环境变量把同一桥伪装成双版本。报告记录耗时口径、成功数和失败原始错误，不会填造“内置基准”。



官方格式来源（2026-12-26 查阅）：

- [Claude Code MCP](https://code.claude.com/docs/en/mcp)

- [Copilot VS Code MCP](https://docs.github.com/en/copilot/how-tos/copilot-in-your-ide/customize-copilot/extend-copilot-with-tools-and-context/extend-copilot-chat-with-mcp)

- [Copilot 项目指令](https://docs.github.com/en/copilot/how-tos/copilot-on-github/customize-copilot/add-custom-instructions/add-repository-instructions)

- [Copilot CLI MCP](https://docs.github.com/en/copilot/how-tos/copilot-cli/customize-copilot/add-mcp-servers)

- [OpenCode MCP](https://opencode.ai/docs/mcp-servers/)

- [OpenCode V1 迁移](https://opencode.ai/docs/migrate-v1/)

- [Codex MCP](https://developers.openai.com/codex/mcp/)

- [Codex 项目指令](https://developers.openai.com/codex/guides/agents-md/)

- [Codex 技能](https://developers.openai.com/codex/skills/)


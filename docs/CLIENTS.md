# 接入 MCP 客户端 · Connect an MCP client

[中文首页](../README.md) · [English](../README.en.md) · [配置目录 · Templates](../config)

## 中文

`stage.ps1` 生成的 `mcp.local.json` 已填入当前 Python、当前用户目录和 NX 根目录。确认 `command` 指向实际解释器，`args` 的最后一个值指向安装后的 `nx_mcp_server.py`。带空格的路径放在一个完整的 JSON 字符串中。

| 客户端 | 配置方法 | 验证 |
|---|---|---|
| 支持 `mcpServers` 的桌面客户端 | 从本地配置复制 `nx` 节点到原有 `mcpServers` 下，保存后重载工具 | 先读取 `nx_locations`，再读 `nx_status` |
| Codex | 对照 [TOML 示例](../config/codex.example.toml)，在用户的 `.codex/config.toml` 中合并 `[mcp_servers.nx]` 和 `[mcp_servers.nx.env]`，填写本机绝对路径 | 重新加载该服务，核对工作件 |
| mcporter | 将生成的配置另存为 `config/mcporter.local.json`，在项目根目录运行下方命令 | 查看 nx 工具定义和连接结果 |
| 自研客户端 | stdio 一行一个 UTF-8 JSON，按 id 匹配请求。`notifications/initialized` 发出后直接发 `tools/list` | 参考 [check_mcp.py](../scripts/check_mcp.py) |

```powershell
mcporter --config .\config\mcporter.local.json list nx --schema
mcporter --config .\config\mcporter.local.json call nx.nx_status --output json
```

`nx_locations` 读取配置缓存。`nx_rediscover` 重新写入本机缓存。多版本机器请用客户端环境变量 `NX_MCP_NX_BASE` 指定安装根目录。运行目录保留六份 `process_*_tools.json`、所有随包 Python 模块与 API 索引，然后重启服务刷新工具列表。完整客户端格式与中文规则见 [mcp_agent_config](../mcp_agent_config/README_中文.md)。

`initialize` 返回中文建模 `instructions`。工具调用在 MCP `structuredContent` 和 JSON 文本中提供同一 `{ok,data,meta,error}` 封装；检查 `ok` 后读取 `data`，失败时读取 `error.hint`，不要再解析旧拼接键或顶层 `connected`。

## English

The staged `mcp.local.json` contains the resolved interpreter, user runtime and NX base directory. Verify that `command` runs Python and the last value in `args` identifies the installed server. Keep paths containing spaces in a single JSON argument.

| Client | Configuration | Verification |
|---|---|---|
| Desktop client accepting `mcpServers` | Merge the generated nx entry under the existing mcpServers object. Reload the tools. | Check `nx_locations`, followed by `nx_status`. |
| Codex | Adapt the [TOML example](../config/codex.example.toml). Merge `[mcp_servers.nx]` and `[mcp_servers.nx.env]` into the user's `.codex/config.toml` using local absolute paths. | Reload the server and verify the work part. |
| mcporter | Save the generated JSON as `config/mcporter.local.json` and run the two commands above from the repository root. | Inspect tool schemas and bridge status. |
| Custom client | Exchange one UTF-8 JSON message per line over stdio. Match replies by ID. Send `tools/list` after the initialized notification. | See [check_mcp.py](../scripts/check_mcp.py). |

`nx_locations` reads the path cache. `nx_rediscover` regenerates it. Set the server environment variable `NX_MCP_NX_BASE` to select an installation explicitly. Keep all six `process_*_tools.json` files, all shipped Python modules and the API index. Restart the server to refresh discovery. The [client configuration package](../mcp_agent_config/README_中文.md) contains client-specific formats and Chinese modeling rules.

`initialize` returns modeling `instructions`. Tool calls provide the same `{ok,data,meta,error}` envelope in MCP `structuredContent` and JSON text. Check `ok`, read results under `data`, and use `error.hint` on failure. Do not parse the legacy joined keys or a top-level `connected` field.

## 示例与边界 · Examples and scope

`config/mcp.example.json` 和 `config/mcporter.json` 使用示例路径。`YOUR_USER` 需替换为实际用户名。配置示例按常用的本地 stdio 方式提供。此次使用 Python 客户端验证了协议，客户端应用的界面设置由使用者在自己环境验证。

`config/mcp.example.json` and `config/mcporter.json` use sample paths. Replace `YOUR_USER` with the actual account. The package was checked through a Python stdio client. Client-specific UI configuration needs confirmation in the target application.


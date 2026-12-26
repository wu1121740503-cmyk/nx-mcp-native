# GitHub 分享与维护 · GitHub publishing and maintenance

> 当前公开源包和安装附件的内容、API 本地导入及现场展开依赖，以[公开发行说明](PUBLIC_DISTRIBUTION.zh-CN.md)为准。不要直接上传原本地工作包。

[中文说明](../README.md) · [English guide](../README.en.md) · [验证记录 · Evidence](VALIDATION.md)

## 仓库资料 · Repository metadata

- 建议仓库名 · Suggested name　`nx-mcp-native`
- 中文简介　通过本地 MCP 客户端连接 Siemens NX，提供 155 个规范工具、受控代码执行、本地 API 检索、造面示例和不同 NX 版本的编译、部署、验收指南。
- English description　Local stdio MCP integration for Siemens NX on Windows with 155 canonical tools, controlled code execution, local API search, surface examples and per-release build instructions.
- Topics　`siemens-nx` `nxopen` `mcp` `cad` `cad-automation` `surface-modeling` `python` `cpp` `windows`

## 分享包和仓库 · Release archive and source tree

压缩包采用单层项目根目录。进入包含 README 的目录再执行命令。`bin/` 下是两套独立的项目编译产物，适合单独作为 GitHub Release 附件。`.gitignore` 将二进制和本地状态排除在常规源码提交之外。仓库克隆用户可按版本指南构建，或从项目发布页下载经核验的同版本包。

The archive extracts into one project folder. Run commands from the folder containing README.md. The two project-built sets under `bin/` can be distributed as release assets. The ignore rules exclude builds and local state from ordinary source commits. A source checkout supports rebuilding with the target SDK.

1. **选择公开内容 · Choose the material**  
   仅以分享包为发布来源。本地桌面目录还含离线 API 检索、旧版参考资料及测试件。源码仅引用目标机的 Siemens 头文件和库。  
   Use the sharing archive as the publication source. The desktop package also contains private reference material and a local test part. Project sources reference the user's installed headers and libraries.

2. **核对权限 · Review rights**  
   发布者确认原创代码、贡献和自编译 DLL 的分享权限，按项目所有者决定补充许可证。仓库当前保留授权选择。项目不代表 Siemens。  
   The owner decides the project license and verifies the right to distribute contributed code and compiled plug-ins. Licensing is pending the owner's decision. This is an independent community integration.

3. **检查提交内容 · Inspect the staging area**  
   使用以下命令在新仓库中预览文件。检查仓库根目录、当前分支和暂存清单。重点排查个人目录、令牌、公司图纸、真实模型、日志和 Siemens SDK 文件。  
   In a new repository, inspect the root, branch and file list. Review personal paths, tokens, proprietary drawings, production models, logs and vendor SDK files.

```powershell
git init -b main
git add --dry-run .
git status --short --untracked-files=all
```

4. **更新工具与验证 · Refresh and verify**  
   工具变更后同时更新处理函数、JSON、服务分发与双语索引。对每套受支持的 NX 运行编译与测试并记录失败项。  
   When a tool changes, update the handler, schema, server dispatch and bilingual catalog. Build and test against each target and document failures.

```powershell
python -B .\scripts\catalog.py
python -B .\scripts\check_mcp.py
Get-FileHash .\bin\*\*.dll -Algorithm SHA256
```

5. **发布与复现 · Release and reproduce**  
   将 [发布说明](../CHANGELOG.md) 放入 Release 正文，附版本号、构建环境、覆盖范围和 SHA-256。可通过 [问题模板](../.github/ISSUE_TEMPLATE/nx-compatibility.md) 收集兼容性反馈。  
   Use the [release notes](../CHANGELOG.md) as the release body. Include versions, build environment, test scope and checksums. Collect compatibility reports through the [issue template](../.github/ISSUE_TEMPLATE/nx-compatibility.md).

## 权限与数据 · Access and data

客户端通过本地 Python 进程发出工具调用。NX 桥在同一用户环境中接收建模操作，能修改、保存和关闭零件。`nx_run_journal` 可运行本地脚本。首次连接时可仅启用状态、枚举和检查类调用。若客户端接入外部模型服务，工具返回的路径、名称和几何信息可能进入聊天上下文。使用合成样件复现问题，并在分享之前检查输出。

The client launches a local Python process. The bridge can modify, save and close parts, and `nx_run_journal` can execute code. Start with read-only status, listing and inspection calls. A client connected to an external model provider may include tool results such as paths, names and geometry in the conversation. Reproduce issues with synthetic geometry and inspect any shared output.

## 配置 · Client settings

`stage.ps1` 生成当前用户的 `mcp.local.json`。手动配置可用 [JSON](../config/mcp.example.json)、[TOML](../config/codex.example.toml) 或 [mcporter](../config/mcporter.json)。把示例里的解释器路径、用户名和 NX 根目录全部改为自己的值。mcporter 示例沿用项目的 mcpServers 结构。各客户端的配置文件位置和启动超时由客户端决定。

`stage.ps1` writes `mcp.local.json` with paths for the local account. For manual setup, adapt the [JSON](../config/mcp.example.json), [TOML](../config/codex.example.toml) or [mcporter](../config/mcporter.json) example. Replace the Python executable, user profile and NX installation root. The client controls the configuration location and timeout.


# 安全策略 · Security policy

## 中文

### 范围

NX MCP 在本机运行：Python stdio 服务通过每用户文件队列与 NX 启动桥通信。桥可以修改、保存和关闭零件；`nx_run_journal`、`nx_journal_execute` 与用户 JSON/Python 扩展会执行本地代码，2.3.0 起均进入受控执行计划确认（readonly/write/save 权限、审计与 UndoMark）。请只接入可信的 MCP 客户端，只运行经过审查的脚本，首次连接可仅启用状态与检查类调用。

### 报告漏洞

请不要用公开 Issue 报告安全漏洞。使用 GitHub 的私有漏洞报告（仓库 Security 页 → Report a vulnerability）；没有条件时联系仓库所有者。报告内容建议包含复现步骤、涉及的客户端与 NX 版本。收到报告后会尽快确认、评估并修复。

## English

### Scope

NX MCP runs locally: a Python stdio server talks to an NX startup bridge through a per-user file queue. The bridge can modify, save and close parts; `nx_run_journal`, `nx_journal_execute` and user JSON/Python extensions execute local code, and since 2.3.0 all of them pass through the controlled execution confirmation (readonly/write/save permissions, auditing and UndoMark). Connect only trusted MCP clients, run reviewed scripts only, and keep first sessions to status and inspection calls.

### Reporting a vulnerability

Do not open public issues for security problems. Use GitHub private vulnerability reporting (repository Security tab → Report a vulnerability), or contact the repository owner otherwise. Include reproduction steps and the client and NX versions involved. Reports will be acknowledged and triaged as soon as possible.

# 愿景与路线图

[English](ROADMAP.en.md) · [中文指南](../README.md) · [架构逻辑图](ARCHITECTURE.zh-CN.md)

## 核心判断

提高 CAD 工程效率的依然是"外挂工具"，但下一代外挂工具将由 AI Agent 在我们的提示词指导下自行开发、部署和测试。对 AI Agent 而言，外挂工具就是它的 skill（技能）：AI 调用自己开发的外挂工具做产品和工艺设计，比调用功能固定的传统外挂更灵活。CAD 工程类软件的 skill，就是外挂工具。

NX MCP 的架构正是按这个方向设计的。

## 为什么当前架构支持这个方向

| 架构要素 | 对 AI 自开发外挂的意义 |
|---|---|
| 六份 JSON 工具定义 + ProcessTools 分发 | 工具注册表天然是可扩展的 skill 清单：新增 handler 与 JSON 定义即新增技能 |
| LoadLibrary / FreeLibrary 动态加载业务 DLL | AI 编译出新 DLL 覆盖旧版后无需重启 NX，下次调用自动加载新版 |
| SEH 保护壳（`__try`/`__except` 拦截 0xC0000005） | AI 生成的代码崩溃不会拖垮 NX 主进程，允许快速迭代试错 |
| 用户 JSON/Python 扩展 + 2 秒热重载（2.3.0 起） | AI 生成的轻量工具无需编译即可上线试用，调用仍经受控执行确认与审计 |
| 技能包契约：manifest + 脚本 + 金样例（3.0.1 起） | AI 新增的 skill 先以 draft 登记；按中文意图检索，verified 排在 draft 之前；提升为 verified 之前要过验收门 |
| 写前闸门 + 逐步回执（3.0.x） | 不论工具由人还是 AI 编写，每次写操作都要求 NX 窗口可用，在主线程里一步一执行并读回；未确认的回执拦住下一次写入 |
| `scripts/surface_test.py` + 九套离线回归（`check_*.py`）等自检 | AI 可自行运行的回归与验收测试，形成"开发 → 部署 → 自测"闭环 |
| 每用户文件队列 IPC | 无网络服务、无 GUI 冻结风险，部署面小，适合自动化环境 |

## 路线图

### 已完成

- **v2.0.0**：130 个工具注册，其中 34 个工艺工具带 JSON 定义；NX 2512.1700 与 2612.1700 双 SDK 编译、导出检查与独立几何回归；双语安装 / 适配 / 验证文档、staging 脚本与客户端配置样例
- **v2.1.0–v2.2.0**：操作记录管理器工具、受控代码执行（prepare/execute 确认、权限、审计、UndoMark）、API 检索工具与 SQLite FTS5 索引
- **v2.3.0**：155 个规范工具（annotations、outputSchema、参数说明）；只读 nx_query 七类查询；nx_batch/nx_undo/nx_job/nx_doctor 事务与任务管理；不限数量的用户 JSON/Python 扩展 2 秒热重载；细选边与 Builder 特征族；正式展开入口；四类客户端的中文技能配置包 `mcp_agent_config/`
- **v3.0.0**：渐进披露，`tools/list` 初始只给 12 个 L0 工具，其余按域组用 `nx_tools_load` / `nx_tools_unload` 加载；实时可见安全门，写操作要求 NX 窗口可用，`dry_run` 与 `nx_batch` 的写通道停用
- **v3.0.1**：技能包契约（manifest、前置/后置条件、金样例）与五个 `nx_skill_*` 工具，`nx_skill_accept` 验收门及离线回归；NX2612 桌面桥部署到实际的 startup 目录，并留下前台会话的实机记录（其验收口径已在 3.0.2 修正）
- **v3.0.2**：域组从 14 个补到 22 个，163 个注册工具全部可达；`nx_step` 持久化回执，写操作一步一确认，建模时允许其他应用在前台；通用代码预审拒绝多次 Commit、后台线程与子进程；离线回归 113 用例 / 9 套件通过，NX2612 实机专项（三个建模步骤、三次未确认写拦截、一个负例回滚）通过

### 近期

- 补齐 3.0.2 的遗留验证：独立三样例件、同输入三次、几何哈希回滚恢复、完整 skill 验收、NX2512 当前专项（见 [CHANGELOG](../CHANGELOG.md)）
- 打通 skill 的实机证据：让[实机验收操作卡](LIVE_ACCEPTANCE_CARD.md)填写的实机结果能被 `nx_skill_promote` 读取，现在它只会返回 `LIVE_EVIDENCE_REQUIRED`
- 工具定义与 handler 进一步解耦，降低"新增一个工具"的样板代码
- 把"编译 → 部署 → 回归"串成一键脚本，供人和 AI 共用

### 探索方向

- 用户 JSON/Python 扩展热加载（2.3.0）与技能包契约（3.0.1）已落地；下一步是 AI 在提示词指导下生成新的原生 `Process*` 业务模块与 JSON 定义，热加载、自测，再经 skill 验收门登记为新 skill
- 用合成测试件做自动验收，AI 记录失败项并自行迭代修复
- 面向产品与工艺设计的成组 skill：建模 → 检查 → 成形 → 出图

探索方向以实际验证结果为准，欢迎通过 [Issue](https://github.com/wu1121740503-cmyk/nx-mcp-native/issues) 讨论。

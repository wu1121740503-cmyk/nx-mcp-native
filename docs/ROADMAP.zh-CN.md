# 愿景与路线图

[English](ROADMAP.en.md) · [中文指南](../README.md) · [架构图](images/nx-mcp-architecture.jpg)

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
| `scripts/surface_test.py` + `scripts/check_mcp.py` 等自检 | AI 可自行运行的回归与验收测试，形成"开发 → 部署 → 自测"闭环 |
| 每用户文件队列 IPC | 无网络服务、无 GUI 冻结风险，部署面小，适合自动化环境 |

## 路线图

### 已完成

- **v2.0.0**：130 个工具注册，其中 34 个工艺工具带 JSON 定义；NX 2512.1700 与 2612.1700 双 SDK 编译、导出检查与独立几何回归；双语安装 / 适配 / 验证文档、staging 脚本与客户端配置样例
- **v2.1.0–v2.2.0**：操作记录管理器工具、受控代码执行（prepare/execute 确认、权限、审计、UndoMark）、API 检索工具与 SQLite FTS5 索引
- **v2.3.0**：155 个规范工具（annotations、outputSchema、参数说明）；只读 nx_query 七类查询；nx_batch/nx_undo/nx_job/nx_doctor 事务与任务管理；不限数量的用户 JSON/Python 扩展 2 秒热重载；细选边与 Builder 特征族；正式展开入口；四类客户端的中文技能配置包 `mcp_agent_config/`

### 近期

- 补全 2612 桌面启动桥的在线验证记录
- 工具定义与 handler 进一步解耦，降低"新增一个工具"的样板代码
- 把"编译 → 部署 → 回归"串成一键脚本，供人和 AI 共用

### 探索方向

- 用户 JSON/Python 扩展热加载已落地；下一步是 AI 在提示词指导下生成新的原生 `Process*` 业务模块与 JSON 定义，热加载后自测并注册为新 skill
- 用合成测试件做自动验收，AI 记录失败项并自行迭代修复
- 面向产品与工艺设计的成组 skill：建模 → 检查 → 成形 → 出图

探索方向以实际验证结果为准，欢迎通过 [Issue](https://github.com/wu1121740503-cmyk/nx-mcp-native/issues) 讨论。

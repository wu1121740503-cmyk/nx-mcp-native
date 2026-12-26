# 2026-12-26 · NX MCP 2.3.0



- 统一 `{ok,data,meta,error}` 与 MCP structuredContent，155 个规范工具提供 annotations、outputSchema 和具体参数说明；收敛重复别名与 OP_MAP 重复键。

- 新增只读 nx_query（表达式、属性、装配树、BOM、诊断、图层、依赖），分页/字段过滤；装配坐标经嵌套样例验证为工作装配绝对坐标。

- 增加 nx_batch、nx_undo、nx_job、nx_doctor，跨客户端串行模型访问、事务失败回滚、进度通知、任务取消、JSONL 日志。

- 用户 JSON/Python 工具不限数量，2 秒热重载并发 list_changed；调用仍进入受控代码计划确认。

- 下放真实边/面选择，新增分组圆角/倒角、HolePackage、几何段轮廓、精修族及正式展开入口；双版本匹配 SDK 构建。

- 中文 mcp_agent_config 包含四类客户端实际原生配置、建模 SOP、技能与全量工具用法；实测与已知限制见 [2.3 升级报告](docs/UPGRADE_2.3.zh-CN.md)。

- 仓库社区资料沿用并在本版同步：MIT 许可证、贡献指南、安全策略、行为准则、[愿景与路线图](docs/ROADMAP.zh-CN.md)与架构图；README 提供徽章与快速开始。



# 2026-12-26 · NX MCP 2.2.0



- 将 nx_run_journal 和 nx_journal_execute 接入 prepare/execute 确认流程，增加 JSON 参数与返回值、readonly/write/save 权限、审计、UndoMark、Python 截止时间与磁盘副本试跑。

- 增加 nx_api_search、nx_api_member、nx_api_pattern、nx_uf_doc，预建 SQLite FTS5 索引，工具总数为 142。

- NX2512 受控执行完成 17 项集成检查。执行器 8 项离线回归、原操作记录 8 项回归与 60 次本地检索检查通过。新增流程在 NX2612 的交互验证待完成。

- 参数、权限含义及测试数据见 [受控执行与本地检索说明](docs/EXECUTION_SEARCH.md)。



# 2026-12-26 · NX MCP 2.1.0



新增 8 个操作记录管理器工具，登记工具总数为 138。完整参数及示例见 [JournalManager 使用说明](docs/JOURNAL.md)。



- 通过 NX `JournalManager` 查询、录制、停止、暂停及插入注释或代码。

- 通过 NX `Session.Execute` 在当前窗口执行 NXOpen Python，支持源码、文件、命令行参数、JSON 参数和函数入口。

- 保存执行源码与结果，提供历史、输出分页、异常回传及 NX 撤销回滚，等待超时后可按执行编号查询完成结果。

- 2512.1700 与 2612.1700 编译、导出检查和安装打包通过。2512 当前窗口完成 16 项集成检查，8 项离线回归通过。2612 交互会话及其他录制语言文件验证待执行。



# 2026-12-24 · NX MCP 2.0.0



[中文指南](README.md) · [English guide](README.en.md) · [测试记录 / Tests](docs/VALIDATION.md)



## 中文



原桌面安装包登记 96 个工具。本次同步了 34 个工艺工具和它们的 5 份 JSON 定义，总计 130 个唯一名称。新增工具涵盖草图与表达式、曲面和布尔、几何检查、特征及阵列。钣金展开 `nx_flatpattern` 仍为预留入口。



- 四点曲面使用点的坐标副本，输入点可重复使用。扫掠按实际体类型返回结果，支持闭合截面生成实体。若名称只有大小写差异，优先选完全匹配的对象，重名时提示使用 tag。

- 新增 NX 安装目录显式选择，模板和 DXF/DWG 配置按运行中的 NX 路径定位。两套 SDK 都完成四个原生模块的编译和导出检查。

- 增加双语安装、适配和故障定位说明，以及可复现的输入参数、隔离测试、发布校验和迁移配置示例。



## English



The desktop snapshot started with 96 registrations. Five schemas add 34 process tools, bringing the registry to 130 unique names. These cover sketches, expressions, surfaces, Booleans, inspection, features and patterns. The flat pattern tool remains reserved.



- Four-point surfaces preserve input points. Sweeps report the resulting body type and support solids from closed profiles. Name lookup prefers exact matches and requests a tag when ambiguous.

- The server accepts a target NX installation. The DLLs resolve templates and DXF/DWG settings relative to the running NX executable. Both SDKs passed compilation and export checks for four modules.

- The package includes bilingual setup and porting notes, troubleshooting, ordered requests, isolated geometry tests, release checks and configuration examples.




# 受控代码执行与本地 API 检索

> GitHub 公开版只附项目文档/FAQ索引；API 签名和 UF 正文须本地导入。本文完整索引实测来自本机参考资料。见[导入说明](PUBLIC_DISTRIBUTION.zh-CN.md)。

NX MCP 2.3.0 登记 155 个规范工具。`nx_run_journal` 提供受控的当前会话 Python 执行入口，配合四个本地检索工具。2.2 起引入的执行与检索流程在本版继续使用，最新升级范围与分层实测见 [2.3 升级说明](UPGRADE_2.3.zh-CN.md)。



## 确认与权限等级



执行采用两次调用。第一次使用 `action=prepare` 生成计划，确认后第二次使用 `action=execute`。计划包含代码摘要、参数、目标部件、会话进程、模型状态摘要、权限等级、超时和副本选项。



确认令牌绑定该计划，有效期 10 分钟，仅可执行一次。代码快照、目标工作部件或记录到的模型状态发生变化时，执行返回错误。确认者通过 `confirmed_by` 写入审计。调用客户端应展示计划并取得用户确认，再提交返回的确认串。



| 权限 | 成功后的处理 | 审核行为 |

|---|---|---|

| `readonly` | 撤销到执行前的 UndoMark，返回 JSON 结果 | 静态检查拒绝识别到的建模修改、保存和外部 I/O 调用 |

| `write` | 保留成功的建模修改及可见撤销标记 | 静态检查拒绝识别到的保存、外部 I/O 及动态执行调用 |

| `save` | 允许保存与声明的外部副作用 | 可指定新的 `save_path`，成功后由执行器调用 SaveAs |



所有等级执行前建立 UndoMark。Python 异常、返回值无法转换为 JSON、模型更新失败和 Python 超时都会触发 NX 撤销。脚本执行成功后写入 `return` 字段，支持对象、数组、字符串、数值、布尔值和 null。



权限控制基于静态检查、调用方声明、用户确认及 NX 撤销机制，面向受信任的本地脚本。Python 动态行为、反射和原生扩展具有额外副作用能力。确认者身份按客户端提交值记录。保存文件和外部 I/O 的恢复由相应操作负责。



`nx_journal_execute` 已接入相同的受控流程和参数。历史执行可继续通过 `nx_journal_history`、`nx_journal_result` 查询。



## 参数



| 参数 | 含义 |

|---|---|

| `action` | `prepare`、`execute`、`result`、`audit`，默认 `prepare` |

| `code` / `file` | 准备计划时二选一，支持多行源码或 UTF-8 `.py` 文件绝对路径，源码最大 1 MiB |

| `args` | JSON 对象或数组，通过脚本中的 `args` 读取。对象同时注入 `parameters` |

| `permission` | `readonly`、`write`、`save`，默认 `readonly` |

| `style` | `auto`、`body`、`script`。自动识别包含顶层 return 的函数体 |

| `entry_point` | 脚本中的全局函数名，以 `函数名(args)` 调用 |

| `name` | 执行记录及撤销标记名称 |

| `timeout` | Python 截止时间，单位秒，默认 30，最大 3600，可用小数 |

| `wait` | MCP 等待 NX 回应的上限。默认比 timeout 多 5 秒，保留旧字段兼容入口 |

| `dry_run` | 默认 false。true 时启动独立 NX，试跑已保存单部件的磁盘副本 |

| `part` | 副本试跑的已保存部件路径。当前会话执行时须与工作部件一致 |

| `save_path` | save 等级下成功后的新 `.prt` 路径，目标须尚未创建，父目录须已存在 |

| `approval_id` / `confirmation` / `confirmed_by` | 确认后执行时必填，执行采用已审核的代码与参数快照 |

| `run_id` | 查询结果或指定执行审计记录的编号 |

| `output_limit` | 返回的 stdout、stderr 字符上限，默认各 12000，最大 100000 |

| `limit` | 审计查询条数，默认 20，最大 100 |



准备计划的调用参数示例如下。



```json

{

  "action": "prepare",

  "permission": "readonly",

  "code": "return {'part': workPart.FullPath, 'bodies': len(list(workPart.Bodies)), 'input': args}",

  "args": {"requested_by": "工程师", "value": 12},

  "timeout": 5

}

```



取得用户确认后，执行调用使用返回的编号和确认串。



```json

{

  "action": "execute",

  "approval_id": "REDACTED_CONSUMED_TEST_TOKEN",

  "confirmation": "REDACTED_CONSUMED_TEST_TOKEN",

  "confirmed_by": "实际确认者标识"

}

```



脚本模式可通过全局 `result` 变量返回 JSON。指定 `entry_point` 后使用该函数返回值。预置 `NXOpen`、`theSession`、`workPart`、`displayPart`、`args` 和 `parameters`。字符串数组也可通过 `sys.argv[1:]` 读取。



## 超时、副本与审计



Python 截止时间通过执行跟踪检查。耗时的原生 NX API 调用返回后会检查截止时间并进行回滚。`wait` 到期时，NX 内部仍可能继续执行，通过 `action=result` 和 `run_id` 获取最终状态。已消费的确认令牌会拒绝重复执行。



`dry_run` 使用磁盘已保存版本，当前会话尚未保存的修改可在计划中的 `live_unsaved_changes_included` 字段核对。副本保存于该次执行的 `copy/` 目录。当前实现验证独立单部件，装配组件树及目录外依赖需要先完成依赖克隆。独立 NX 进程使用进程级超时终止。



审计数据库位于 `%LOCALAPPDATA%\nx-mcp\executions\audit.sqlite`。SQLite WAL 和事务记录计划、确认、拒绝、完成、失败和超时，确认消费具有并发一致性。每次执行的源码、参数、输出及结果位于同目录的 `<run_id>/`。NX 包装脚本在运行结束时更新审计，支持 MCP 已结束等待后的完成记录。



## 四个本地检索工具



| 工具 | 参数及用途 |

|---|---|

| `nx_api_search` | 必填 `query`。可选 `language=all/python/cpp/uf`、`limit`。按名称前缀或 FTS5 搜索签名和说明 |

| `nx_api_member` | 必填 `name`，可选 `owner`、`language`、`limit`。类查询返回成员总数及分页列表，可用 `member_offset`、`member_limit` 翻页 |

| `nx_api_pattern` | 必填 `query`，可选 `limit`。搜索项目实测问题、使用方法及 API 陷阱 |

| `nx_uf_doc` | 必填 `query`，可选 `limit`。搜索 UF C 接口和参考手册，返回签名、参数资料及来源 |



返回结果带 `source`、`line`、`signature`、`description`、`language` 和耗时。成员及 UF 查询返回保留的原始参数资料。示例查询包括 `NXOpen.Session.Execute`、`CreateBlock`、`UF_MODL_ask_face_props`、`回滚` 和 `孔中心`。



索引使用本地 SQLite FTS5，查询过程读取预建数据库。宽泛全文查询对最多 4000 个候选排序，名称精确和前缀查询优先使用 B-tree 索引。英文支持 CamelCase 与下划线分词，中文使用单字和二元词，并为常用建模词提供词表映射。项目问题库来源包括 `03_Reference/api_patterns.json`、UF 手册及 `docs/` 下的说明。可以追加本地模式文件后重建索引。



原始 API 数据按包内 NX2512 资料标记版本。历史文档保留实测时间及适用背景，查询结果提供出处供核对。数据库包含 API 类、成员、重载、UF 函数和项目文档分段，索引构建时保留原始 `api_data.js` 的 SHA-256。



## 构建与验证



```powershell

python -B .\scripts\build_api_index.py

python -B .\scripts\check_execution.py

python -B .\scripts\check_api_search.py

python -B .\scripts\check_journal.py

python -B .\scripts\check_mcp.py --nx-base 'D:\Program Files\Siemens\DesigncenterNX2512' --live

```



本次沿用已部署的 `ProcessJournal` 原生导出，更新 Python 执行管理、包装脚本、MCP 注册、索引构建和安装打包脚本。客户端重新连接 nx 服务后可获得当前 155 个规范工具及新的执行参数；用户扩展会增加实际列表数量。



### 2.2 阶段执行与检索实测记录



2026-12-26 在 NX2512 完成 17 项受控执行集成检查，包括权限、确认、一次性令牌、JSON、建模回滚、Python 超时、源码校验、模型变化、保存、副本试跑、审计与原工作部件恢复。另有 8 项执行器离线回归、8 项已有操作记录回归及 60 次检索检查。补充验证了函数入口、脚本结果、等待超时后的完成审计、非 JSON 结果回滚，以及副本进程树超时终止。NX2612 的新增执行流程交互验证待完成。



简单代码确认后的五次进程内执行往返耗时约 605–728 ms。两次副本试跑含独立 NX 启动耗时约 27.8–31.5 s。60 次本地检索的中位耗时约 1.349 ms，P95 约 52.053 ms，最大约 60.593 ms。数值反映本机与本次输入，准备计划和人工确认耗时单独计入工作流程。



本机升级前的 Python 服务备份位于 `%LOCALAPPDATA%\nx-mcp\backups\controlled-api-20261226-163234\`。


# 操作记录管理器与当前会话代码执行



2.2.0 已将执行入口升级为 prepare/execute 确认流程，当前参数与示例见 [受控执行与本地检索说明](EXECUTION_SEARCH.md)。本页记录 2.1.0 的工具设计和验证背景。



本次将工具总数从 130 增至 138，服务版本为 2.1.0。



## 工具和参数



| 工具 | 用途 | 参数 |

|---|---|---|

| `nx_journal_status` | 查询 NX JournalManager | 无。返回 `recording`、`running`、`paused`、`block_styler_paused`、`language`、`language_id` |

| `nx_journal_record` | 开始录制操作记录 | 必填 `file` 绝对路径。可选 `language`，取 `python`、`csharp`、`vb`、`java`、`cpp`，默认 `python`。返回实际记录文件路径 |

| `nx_journal_stop` | 停止并完成录制文件 | 无 |

| `nx_journal_pause` | 暂停或恢复录制 | 必填 `paused` 布尔值。可选 `block_styler` 布尔值 |

| `nx_journal_insert` | 向录制文件插入内容 | 必填 `text`，支持多行。可选 `kind`，取 `comment` 或 `code`，默认 `comment`。插入的代码在回放记录时执行 |

| `nx_journal_execute` | 在当前 NX 会话执行 Python | `code`、`file` 二选一，其他参数见下表 |

| `nx_journal_history` | 查询代码执行历史 | `limit` 默认 20，范围 1–100。`offset` 默认 0 |

| `nx_journal_result` | 查询指定执行及其输出 | 必填 `run_id`。`offset` 为输出字符偏移，默认 0。`output_limit` 默认 12000，范围 0–100000 |



### 执行参数



| 参数 | 类型 | 默认值及含义 |

|---|---|---|

| `code` | string | 完整 Python 源码，支持真实换行，最大 1 MiB |

| `file` | string | 已有 `.py` 文件的绝对路径，支持中文。执行时保存源码快照，脚本同目录可用于导入模块 |

| `args` | string[] | 默认空数组，最多 256 项，通过 `sys.argv[1:]` 读取 |

| `parameters` | object | 默认空字典，通过脚本中的 `parameters` 读取，支持嵌套 JSON |

| `entry_point` | string | 可选全局函数名。指定后执行函数 `函数名(*args)`，返回值的 `repr` 写入 `return_value` |

| `name` | string | 默认 `MCP Python journal`，用作 NX 撤销标记名称和执行记录名称 |

| `undo_mark` | boolean | 默认 `true`，为已有工作部件建立可见撤销标记 |

| `rollback_on_error` | boolean | 默认 `true`，异常时调用 NX 撤销至执行前标记，需同时启用 `undo_mark` |

| `update` | boolean | 默认 `true`，成功后通过撤销标记请求 NX 模型更新 |

| `wait` | integer | 默认 180 秒，范围 1–3600，控制等待 NX 回应的时间 |

| `output_limit` | integer | 默认 12000，范围 0–100000，限制本次返回的 stdout 和 stderr 字符数 |



脚本预置 `NXOpen`、`theSession`、`workPart`、`displayPart` 和 `parameters`。直接执行模式使用 `__name__ == '__main__'`，可运行带标准入口的 NX Python 操作记录。指定 `entry_point` 后以模块方式加载源码，再调用该函数。



录制工具使用 NX 的 `JournalManager`。开始录制会设置会话录制语言，并需要 NX SDK 标明的 API Author 许可。记录文件的父目录须已存在，目标文件须尚未创建。扩展名由工具统一处理，例如传入 `C:\NX_MCP_WORKSPACE\record.py` 会生成该文件。



`running` 的含义遵循 NX `IsJournalRunning`，表示从界面 Play Journal 回放操作记录时的状态。每次 MCP 代码执行的状态通过 `run_id` 查询。



## 执行现写代码



将以下对象作为 `nx_journal_execute` 的参数。



```json

{

  "name": "创建参数化位置点",

  "code": "point = workPart.Points.CreatePoint(NXOpen.Point3d(float(parameters['x']), float(parameters['y']), float(parameters['z'])))\npoint.SetName('MCP_POINT')\nprint('创建成功', point.Tag)",

  "parameters": {"x": 10, "y": 20, "z": 30},

  "wait": 180

}

```



运行已有 Python 操作记录可使用以下参数。



```json

{

  "file": "C:/NX_MCP_WORKSPACE/我的操作记录.py",

  "args": ["12", "带空格的参数"],

  "parameters": {"thickness": 1.2}

}

```



响应包括 `run_id`、`status`、`ok`、`stdout`、`stderr` 和 `work_part`。Python 异常返回 `isError=true`，详细结果包括 traceback 和 `rolled_back`。NX 的撤销机制覆盖可撤销的建模操作。脚本写文件、保存文件等外部副作用按脚本自身逻辑处理。



等待超时后，响应包含 `wait_timed_out=true` 和 `run_id`。NX 中的执行仍可能继续。后续调用 `nx_journal_result` 查询该 `run_id`，完成状态为 `succeeded` 或 `failed`。新的 `nx_journal_execute` 调用会创建一次新的执行。



## 实现与记录位置



```text

nx_mcp_server.py

  → nx_journal_tools.py

  → nx_bridge_client.py 文件队列

  → NxMcpBridge.dll 主线程

  → NxAnalyze.dll 的 ProcessTools

  → NxProcessTools.dll 的 ProcessJournal

  → JournalManager / Session.Execute

  → nx_journal_runtime.py 包装脚本

```



本地执行记录保存在 `%LOCALAPPDATA%\nx-mcp\journals\<run_id>\`。每次执行保留 `request.json`、`source.py`、`wrapper.py`、`result.json`、`stdout.txt` 和 `stderr.txt`。这些文件包含提交的代码、参数和输出，供历史查询与排错使用。



已有 `nx_run_journal` 继续提供独立 NX 批处理执行能力。新增 `nx_journal_execute` 以当前窗口中的工作部件为执行上下文。



## 部署与验证



源码包的构建与安装脚本已包含新模块。`NxProcessTools.dll` 增加 `ProcessJournal` 导出，并链接 `libnxopencpp_preferences.lib`。Python 运行目录需同时包含新增的 `nx_journal_tools.py` 和 `nx_journal_runtime.py`。



本机已备份并部署 NX 2512 的动态库和 Python 服务文件。备份目录为 `%LOCALAPPDATA%\nx-mcp\backups\journal-20261226-160501\`。客户端重新连接 `nx` MCP 服务后可读取新增工具。新启动的 stdio 服务已验证返回 138 个工具并能连接当前 NX。



2026-12-26 的验证结果如下。



- NX 2512.1700 和 NX 2612.1700 均编译通过。

- NX 2512 当前窗口完成 16 项集成检查，包括多行代码、中文参数、中文脚本路径、同目录模块导入、函数入口、stderr、建模异常回滚、录制、暂停、恢复、插入、停止、超时后查询、输出分页及历史查询。

- 临时测试件执行完成后，已重新激活原工作部件。读取到的原部件修改标志为 `false`，录制语言恢复为原有的 C#。

- 8 项离线回归测试通过，覆盖参数校验、路径校验、录制扩展名、文件覆盖检查和超时请求保留。

- NX 2612 新增工具的交互会话验证待执行，其他录制语言的输出文件尚待验证。



运行离线回归和在线连接检查可使用以下命令。



```powershell

python -B .\scripts\check_journal.py

python -B .\scripts\check_mcp.py --nx-base 'D:\Program Files\Siemens\DesigncenterNX2512' --live

```


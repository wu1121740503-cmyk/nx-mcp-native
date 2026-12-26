# 历史验证记录 · Historical validation record



2.3 当前版本的测试与限制请见 [升级实测报告](UPGRADE_2.3.zh-CN.md)。下文保留早期基线，不代表新增特征全部已验证。



[中文首页](../README.md) · [English](../README.en.md) · [2512 log](test-2512.1700.txt) · [2612 log](test-2612.1700.txt)



测试基于 Windows x64 和两套本机 NX SDK。两次批处理都使用对应安装目录的毫米模板、`run_journal.exe` 和新编译的 `NxProcessTools.dll`。日志第一行标明目标版本。模型标识仅用于对应这次测试。



Both Windows x64 batch runs used the target installation's millimeter template, journal runner and freshly compiled NxProcessTools DLL. The logs identify the target SDK. Tags in the logs belong to their individual sessions.



| 项目 · Check | 2512.1700 | 2612.1700 |

|---|---|---|

| 4 个 DLL 编译与链接 · Four modules built and linked | Pass | Pass |

| 主桥 ufsta、分析分发、4 个 NxStep 入口 · Startup and selected exports | Pass | Pass |

| JSON 处理函数与 DLL 导出 · JSON handler exports | 34/34 | 34/34 |

| MCP stdio 初始化、列举、位置 · Initialization, discovery, paths | 130 unique | 130 unique |

| 闭合圆截面扫掠 · Sweep of closed circle | 1 solid, 3 faces | 1 solid, 3 faces |

| 开放直线截面扫掠 · Sweep of open line | 1 sheet | 1 sheet |

| 四点曲面 · Four-point surface | 1 sheet, 4 inputs retained | 1 sheet, 4 inputs retained |

| 艺术曲面 · Studio surface | 2 sheets, with and without guides | 2 sheets, with and without guides |

| 双向曲线网格 · Through-curve mesh | 1 sheet | 1 sheet |

| 输入错误 · Invalid inputs | 3 rejected | 3 rejected |

| 保存、关闭和重开 · Save, close and reopen | 1 solid + 5 sheets | 1 solid + 5 sheets |

| 桌面会话 · Live desktop | `nx_status` with installed 2512 bridge | Pending |



## 复现与判读 · Reproduce and interpret



两版批处理都加载了四个模块，逐项确认了主桥、分析与制图入口的地址。2612 退出时向 stderr 写入了 `UF_is_initialized` 初始化提示。测试日志记录了重开结果和完成标记。



Both batch sessions loaded all four modules and resolved the startup, analysis and drafting entry points. The 2612 runner also printed a UF_is_initialized initialization diagnostic to stderr. Its test log records the reopened bodies and the completion marker.



中文可按[验证步骤](VERSIONS.zh-CN.md)执行。每次批处理都建立新的测试件。开放截面要求实体、截面与引导线重复、名称存在歧义都会返回错误。三次失败后体数都为 2。其后仍能创建四张曲面，重开成功。日志保留返回码、面数与特征类型，去除了本机目录。



Follow the [validation steps](VERSIONS.en.md). Each run creates a separate test part. An open profile requested as a solid, identical guide and section, and ambiguous names each returned an error with two bodies still present. Four subsequent surface operations succeeded. Logs retain result codes, face counts and feature types. Local directory names were removed.



桌面验证使用本机已安装的 2512 主桥。分享版 Python 发出了只读 `nx_status`。此前已通过同一会话的 MCP 入口，对六个测试体分别做了保存前和重开后的结构、一致性及面相交检查。两次检查均为零故障。分享版重新编译的主桥、分析和制图模块需要在目标机完成启动验证。两版回归均直接调用造面 DLL，测试覆盖四种造面入口和六种成功建模情形。其他工具的运行结果取决于输入几何、模块和许可。



The desktop check used the existing 2512 installation and a read-only `nx_status` request from the sharing server. The earlier desktop exercise checked six bodies for structural faults, consistency and face intersections before saving and after reopening. Both passes reported zero faults. The rebuilt startup bridge, analysis and drafting modules still require desktop acceptance on the target installation. Both batch tests called the modeling DLL directly and exercised four surface tools in six successful cases. Other workflows depend on model inputs, modules and licenses.



## 已知行为 · Known behavior



将分享包解压到新目录后，分别用两套 NX 目录运行 stage.ps1，离线检查均识别出 130 个唯一工具。2512 安装目录副本中的 Python 客户端调用了 nx_status、nx_bodies 和 nx_body_check，当前片体通过三项检查。



The extracted release staged successfully for both target directories. Both offline checks returned 130 unique tools. The staged 2512 Python client called nx_status, nx_bodies and nx_body_check against the installed desktop bridge. The current sheet passed the three integrity checks.



- `nx_styled_sweep` 使用 UF 单截面单引导线扫掠。生成实体需要闭合截面。兼容参数的效果见[造面示例](EXAMPLES.zh-CN.md)。  

  The sweep accepts one section and one guide. Solids require a closed section. See [orientation and transition behavior](EXAMPLES.en.md).

- 部分曲面需要 Studio Freeform 许可。`nx_flatpattern` 在此版本返回 `NOT_SUPPORTED`。分析模块中的可选独立按钮扩展需要另外部署。  

  Some operations require Studio Freeform. `nx_flatpattern` returns `NOT_SUPPORTED`. Optional standalone button extensions use a separate deployment.

- `nx_status` 的连接值来自运行中的 NX，`locations` 来自 Python 的路径缓存。核对进程路径和工作件即可确认目标。  

  The running NX process supplies connection state. Python supplies cached locations. Check the executable and work part together.




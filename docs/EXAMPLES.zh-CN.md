# 用 NX 验证一次完整调用

[中文首页](../README.md) · [English](EXAMPLES.en.md) · [输入参数](TOOLS.md) · [JSON 请求](../examples/surface.json)

## 第一次建面

在 NX 里用毫米模板新建一个可丢弃的测试件，命名为 `surface_demo.prt`。让 MCP 客户端执行以下提示词。操作只涉及这份测试件。

> 用 nx_status 确认当前件是 surface_demo.prt。若部件不匹配，停止操作。先用 nx_bodies 记录体数。按边界次序创建四个点 A(0,0,0)、B(40,0,0)、C(40,30,6)、D(0,30,0)，使用 nx_point，把各次返回的 tag 记下来。用 nx_four_point_surface 创建名为 TEST_PATCH 的片体曲面。用 nx_fit 调整视图，再对新片体调用 nx_body_check 和 nx_geometry_properties。返回新片体的 tag、面积和故障数，等我检查后再保存。

点 C 高出 XY 平面 6 mm。成功时片体数量增加 1，输入点仍可用于后续工作。tag 按每次会话的实际返回值填写。下表用名字传参，重名时改用字符串形式的 tag。

| 顺序 | 工具 | arguments |
|---|---|---|
| 1 | `nx_status` | `{}` |
| 2 | `nx_bodies` | `{}` |
| 3 | `nx_point` | `{"x":0,"y":0,"z":0,"name":"A"}` |
| 4 | `nx_point` | `{"x":40,"y":0,"z":0,"name":"B"}` |
| 5 | `nx_point` | `{"x":40,"y":30,"z":6,"name":"C"}` |
| 6 | `nx_point` | `{"x":0,"y":30,"z":0,"name":"D"}` |
| 7 | `nx_four_point_surface` | `{"points":"A,B,C,D","name":"TEST_PATCH"}` |
| 8 | `nx_body_check` | `{"body":"TEST_PATCH","check_intersections":true}` |
| 9 | `nx_geometry_properties` | `{"object":"TEST_PATCH"}` |

## 造面工具选择

| 设计输入 | 工具和参数示例 | 检查什么 |
|---|---|---|
| 四个角点 | `nx_four_point_surface` · `{"points":"A,B,C,D"}` | 点按边界顺序排列，避免对角跳跃 |
| 一条截面和一条引导线 | `nx_styled_sweep` · `{"section":"SEC","guide":"PATH","body_preference":"sheet"}` | 开放截面出片体。闭合圆截面可试 `solid` |
| 两条以上截面 | `nx_studio_surface` · `{"sections":"S1,S2","guides":"G1,G2"}` | 引导线可省略，有引导线时应与各截面相交 |
| 两组相交的曲线 | `nx_curve_mesh` · `{"primary":"U1,U2,U3","cross":"V1,V2,V3"}` | 每组至少两条，组间曲线交点在容差内，方向和排序一致 |

`nx_styled_sweep` 调用 UF 固定方向单截面扫掠。`orientation=arc_length` 切换到弧长对齐，其余兼容值使用参数对齐。单截面下 `transition` 仅用于参数兼容。要查找可用选项和参数类型，请在 [tools.json](tools.json) 中搜索完整工具名。

## 再试一个可量化的例子

> 在另一个新建的毫米测试件中，用 nx_line 创建截面 SEC，从 (0,0,0) 到 (10,0,0)。创建引导线 PATH，从 (0,0,0) 到 (0,0,20)。用 nx_styled_sweep 创建名为 PLANE_A 的片体。调用 nx_geometry_properties 和 nx_body_check，检查面积是否接近 200 mm²，确认片体有一个面。若任何一步出错，返回工具名、输入和 NX 错误信息。

将开放截面改为 `body_preference=solid`，应收到需要闭合截面的提示。用 `nx_bodies` 核对体数。若换成半径 5 mm 的闭合圆截面，沿法向走 20 mm，圆柱体积应接近 1,570.8 mm³。

## 客户端消息与自动化

[示例 JSON](../examples/surface.json) 保存按顺序调用的参数。使用前对照 `nx_status` 确认测试件。逐条调用并检查 MCP `isError` 和结构化封装的 `ok`；从 `data` 读取模型结果，失败先读 `error.hint`。自写 stdio 客户端应先发送 `initialize`，读取建模 `instructions`，再发送 `notifications/initialized`，然后请求 `tools/list` 和 `tools/call`。每个请求用单行 JSON，通知只发送一次。消息样例见 [stdio 检查程序](../scripts/check_mcp.py)。

## 工艺件检查提示词

> 先读取工作部件名称和单位，列出所有实体与片体。对我指定的体测量厚度，并用几何属性和最小距离解释测量位置。列出下一步需要的曲面、方向、厚度和许可证，等我确认后再进行偏置或展开。

执行一步式分析时，先确认输入片体的来源、料厚、内外表面和约束范围。`nx_onestep` 会清理输入片体，建议从测试副本开始。客户端超时后，查看 NX 的状态和特征树再判断是否需要重新调用。

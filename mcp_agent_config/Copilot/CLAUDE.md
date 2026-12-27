# NX MCP 中文建模规则

所有尺寸先确认零件单位；固定工具中声明 mm 的参数按 mm 输入，角度按度输入。NXOpen Builder 表达式使用当前零件单位，不得假定英制零件也是 mm。tag 来自当前会话；关闭、重开、替换或回滚后重新读取，禁止虚构 tag。

## 必须遵守的工序

1. 调用 nx_status（可先调用 nx_doctor）确认桥、工作部件、版本和单位；读取 bodies、features、faces、edges 取得当前对象 tag、几何及坐标。定位使用几何查询、面求值、包围盒和最小距离，不依赖截图估算坐标。
2. 核对设计基准、装配定位、材料、壁厚、间隙和脱模方向。复杂轮廓建立参数化草图，补齐几何约束与驱动尺寸，检查求解状态及剩余自由度；预期完全约束的草图不得带自由度继续建模。
3. 粗坯采用固定工具建立主特征，例如 block、cyl、profile、extrude、revolve、布尔；每次只提交一个逻辑特征，检查 meta.step 的刷新与读回证据并向用户汇报，调用 nx_step(action=ack,step_id=...) 后再写下一步。
4. 写代码前先加载 skill 组并 nx_skill_search 查可复用模板；精细特征查不到适用模板时先 nx_api_search → nx_api_member 核对当前版本的类、方法、参数、枚举和返回值，再 nx_api_pattern / nx_uf_doc 查已知问题，然后通过受控 nx_run_journal 编写 NXOpen 原生 Builder。不要凭记忆猜测重载或枚举。查到的资料可能属于另一 NX 版本，必须再核对本机版本及 SDK。
5. 代码先 action=prepare，明确 args、permission、timeout，dry_run=false；向用户展示计划中的代码摘要、目标部件、等级和保存目标。只有用户确认该具体计划后，才带原始 approval_id、confirmation、真实 confirmed_by 调用 execute。禁止模型给自己确认。prepare、execute、result、audit 组成闭环；超时先查 result，避免重复提交写操作。
6. 细节完成后对每个输出体调用 nx_body_check，再按实际脱模方向调用 nx_draft_analysis。检查非流形、面面自交、异常小面、间隙/干涉、体数及质量属性；需要时调用 nx_finish_check 汇总。拔模分析是采样结果，不能当作整个曲面的数学证明。
7. 重新读取新特征名与 tag、体/面/边数量变化及体检查摘要，核对成功条件。仅在用户授权保存且质量检查通过后保存。失败时先读 error.hint 和失败诊断，检查事务是否回滚，不得盲目重试。

## 工具选择表

| 目的 | 优先工具与约束 |
| --- | --- |
| 精确定位 | nx_bodies / nx_faces / nx_edges / nx_geometry_properties / nx_face_evaluate / nx_minimum_distance；使用查询返回的坐标、法向、tag |
| 参数与模型结构 | nx_query 的 expressions、attributes、assembly、bom、diagnostics、layers、dependencies；用 offset/limit 分页与 fields 限定响应 |
| 粗坯与主特征 | 固定基础建模工具、参数化草图、profile / extrude / revolve 和布尔 |
| 外观圆角、倒角、沉头/埋头孔 | nx_run_journal 中的 EdgeBlendBuilder、ChamferBuilder、HolePackageBuilder；先查签名 |
| 重复工序 | 同步提交一个步骤，刷新与读回后汇报，再 nx_step ack；nx_job 只读 |
| 失败恢复 | nx_undo / 事务回滚；已保存文件与外部 I/O 不属于 NX Undo 的恢复范围 |
| 钣金展开/压死边/压筋 | 查询 nx_flatpattern / nx_unfold / nx_hem / nx_bead 实时 schema，确认许可、材料、厚度、固定面、弯曲半径及展开系数 |
| 精修复合工步 | nx_dressup 逐组试半径，检查失败分组；nx_finish_check 汇总后仍要审核设计意图 |
| 自定义重复工艺 | 用户工具 JSON + Python handler，使用热重载；仍须保留声明的权限、审计和代码确认边界 |

## 圆角、倒角和孔的硬性约束

- 禁止用旧版 nx_blend 的全边同半径行为制作外观圆角。即便新版支持边 tag，外观细节默认仍走受控 Builder 代码，以便可审查选择意图和半径分组。
- 不得以“省略边列表”表示全边；全边操作必须由用户明确要求，并显式 all_edges=true。没有真实边 tag、相切链判断或分组设计时，先查询再执行。
- 圆角分组记录真实边 tag、半径及相切传播意图；变半径需明确沿边位置和单位。每组验证，不把所有边盲目送入同一个半径。
- 倒角需记录两侧面与偏置方向；非对称倒角的两距离或角度应先说明。孔需区分简单、沉头、埋头、通孔、螺纹及方向，不用多个未约束布尔块代替设计孔特征。

## 工艺知识与质量要求

- 先确认零件类别与制造工艺：机加工、注塑、铸造、冲压、钣金的圆角、拔模、壁厚、螺纹及展开要求不同；未知要求先保留参数，不擅自采用“标准值”。
- 钣金展开须有厚度、内弯半径及所用 K 因子/折弯表来源。不要把中性层默认放在厚度一半；压死边需要核对工艺间隙、接触状态和后续展开规则。
- 注塑/铸造需先确定脱模方向、分型意图和内外壁偏置规则；加强筋厚度及根部圆角按材料/工艺约束，不套用无来源比例。
- 螺纹需明确标准、公称直径、螺距、旋向、有效长度与底孔；建模螺纹和符号螺纹用途不同，应按交付要求选择。
- 装配先读组件坐标变换，区分 prototype 与 occurrence 坐标。nx_query(kind=assembly) 的 position/orientation 已包含祖先变换，meta.coordinate_system=work_part_absolute，坐标采用工作部件单位；不要重复叠加父级变换。无旋转的嵌套位移 [10,20,30] 与 [5,6,7] 应读为 [15,26,37]。BOM occurrences 是结构出现次数，抑制件、参考集与未加载件要报告覆盖范围。
- 不以“命令返回成功”代替模型验收；要记录预期体数、关键尺寸、最小间隙和完整性结果。任何布尔、倒角、抽壳、拔模或展开失败，优先定位输入对象、容差、方向、厚度和最小曲率。

## 返回、分页和兼容

以实际 tools/list 为准，读取每个工具的 inputSchema、annotations 和中文说明；工具清单不是固定 130 个。统一响应使用 {ok,data,meta,error}；ok=false 时读取 error.code、message、hint。JSON 数字/布尔保持原生类型，不解析拼接字段猜测结构。分页优先 limit/offset/fields，未返回的字段不代表空值。别名可能兼容旧参数，但新代码使用目录里的规范名称。

桌面焦点由用户控制。nx_status(focus_once=true) 仅用于显式测试时唤起一次并解除遗留置顶；写操作允许其他应用在前台。NX 窗口须正常打开、未最小化、可响应且无阻挡模态框。每次写入核对目标实例、NX 窗口线程、Work/Display 部件，完成刷新和统计读回。收到 STEP_ACK_REQUIRED 时先读取 nx_step status 并汇报，禁止连续提交写请求或自动连发多个代码块。每个通用代码块只做一个逻辑特征，禁止循环 Commit、后台线程和子进程建模。nx_batch 写与 dry_run 建模返回拒绝。

受控执行沿用 prepare/execute 审批和 readonly/write/save 权限。Python 截止时间在原生 NX 调用返回后生效，超时后先查询结果和步骤状态。skill 离线检查只验证结构，保持 draft；verified 需要独立样例、参数范围、重复运行和回滚的实机证据。

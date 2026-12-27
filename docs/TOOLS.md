# NX MCP 3.0.2 · 163 个规范工具

工具数量由注册表生成。全部工具提供 annotations、outputSchema 和参数说明。调用统一返回 `{ok,data,meta,error}`；`error.hint` 给出恢复建议。

长度/角度单位以每个工具 schema 为准。真实 tag 从当前会话读取；细节先查签名，再走受控代码确认执行。

| 工具 | 用途 | 参数（*必填） | 只读 |
|---|---|---|---|
| `nx_status` | 检查 NX 的连接、桥类型和工作部件，同时显示 Python 服务的安装路径缓存。Check connection, bridge, work part and cached locations. | `focus_once` | 是 |
| `nx_locations` | 查看固化的位置缓存（首次探测后固定）：NX exe/安装目录/startup 桥 DLL/模板/桥队列/工作区路径。日常直接用，不重新探测。 | — | 是 |
| `nx_rediscover` | 【仅用户明确要求重新找位置时调用】丢弃位置缓存，按 环境变量→注册表→目录扫描 四层重新探测 NX 安装路径并写回 nx_locations.json。 | — | 否 |
| `nx_block` | 在 NX 里建一个长方体（mm）：origin=(x,y,z) 为最小角点，l/w/h 为长宽高。每建一块视图会自动适应，界面可见。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 示例（占位 tag 必须替换）：{"name":"粗坯","x":0,"y":0,"z":0,"l":40,"w":30,"h":10}。反例：l/w/h 不能为零或负数。 | `x`*, `y`*, `z`*, `l`*, `w`*, `h`*, `name` | 否 |
| `nx_cyl` | 建圆柱（mm）：起点 x/y/z、方向 dx/dy/dz、直径 dia、长度 len。车架管、轮轴、车把握把都用它。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 示例（占位 tag 必须替换）：{"name":"圆柱粗坯","x":0,"y":0,"z":0,"dia":20,"len":30}。反例：不能把半径填入 dia。 | `x`*, `y`*, `z`*, `dx`, `dy`, `dz`, `dia`*, `len`*, `name` | 否 |
| `nx_ring` | 建空心圆环（外盘减内盘）：起点、方向、外径 dia、内径 inner、厚度 w。轮胎、牙盘用它。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `x`*, `y`*, `z`*, `dx`, `dy`, `dz`, `dia`*, `inner`*, `w`*, `name` | 否 |
| `nx_del` | 按特征名删除（在原模型上改的时候用）。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `name`* | 否 |
| `nx_open` | 打开已有部件（不重启 NX）。path 绝对路径。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `path`* | 否 |
| `nx_new_part` | 新建部件（拷 mm 模板）并打开，不重启 NX。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `path`* | 否 |
| `nx_features` | 列出当前部件的建模特征（确认上一步生效）。 | — | 是 |
| `nx_fit` | 视图适应窗口。。在当前 NX 工作部件执行；先查询相关对象 tag。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | — | 否 |
| `nx_save` | 保存当前部件。。在当前 NX 工作部件执行；先查询相关对象 tag。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | — | 否 |
| `nx_line` | 画独立直线（可作拉伸/扫掠截面）：两端点 x1,y1,z1 → x2,y2,z2。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `x1`*, `y1`*, `z1`*, `x2`*, `y2`*, `z2`*, `name` | 否 |
| `nx_spline` | 艺术样条（过点）：pts="x,y,z;x,y,z;..."，deg 阶数默认 3。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `pts`*, `deg`, `name` | 否 |
| `nx_point` | 创建点对象：x/y/z 坐标。。在当前 NX 工作部件执行；先查询相关对象 tag。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `x`*, `y`*, `z`*, `name` | 否 |
| `nx_sketch` | 新建草图（默认 XY 平面，指定原点 x/y/z 与可选 X 轴方向 xx/xy/xz）。建空草图，配合 line 加几何。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `x`, `y`, `z`, `xx`, `xy`, `xz`, `name` | 否 |
| `nx_offcurve` | 偏置曲线：src 源曲线特征名，dist 偏置距离。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `src`*, `dist`, `name` | 否 |
| `nx_bridge` | 桥接曲线：c1/c2 两条曲线特征名。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `c1`*, `c2`*, `name` | 否 |
| `nx_join` | 连结曲线：curves=逗号分隔曲线名，连成一条样条。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `curves`*, `name` | 否 |
| `nx_project` | 投影曲线：curves=曲线名列表，face=目标面所在特征名，dx/dy/dz 投影方向。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `curves`*, `face`*, `dx`, `dy`, `dz`, `name` | 否 |
| `nx_trimcurve` | 修剪曲线：curve 被修剪曲线，bound 边界对象名，x/y/z 参考点，ext 1=延伸 0=修剪。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `curve`*, `bound`*, `x`, `y`, `z`, `ext` | 否 |
| `nx_curvelength` | 查询一条现有曲线的当前弧长，返回部件长度单位；旧版 len/method/loc/shape 参数为兼容保留，不编辑曲线。需要编辑长度时先查 NXOpen API，再走受控 nx_run_journal。 | `curve`*, `len`*, `method`, `loc`, `shape` | 是 |
| `nx_profile` | 建立可组合的线/三点弧/圆/样条/曲线圆角轮廓，或读取给定曲线/草图的截面曲线 tag。例：segments=[{"type":"line","start":[0,0,0],"end":[10,0,0]}]。指定 sketch 时将几何加入该草图，并需随后加约束尺寸及求解。反例：fillet 的索引只可引用前面已创建段；不得将圆角弧当作修剪后轮廓之外的独立闭环。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `segments`, `curves`, `sketch` | 否 |
| `nx_revolve` | 旋转几何段、草图或曲线 tag；保留原生 NX 参数特征。长度用部件单位，start/end 为度。例：sketch="123",dirz=1,end=360。反例：轮廓跨轴或自交会失败并回滚。 | `segments`, `curves`, `sketch`, `operation`, `target`, `name`, `px`, `py`, `pz`, `dirx`, `diry`, `dirz`, `start`, `end` | 否 |
| `nx_hole` | 用 HolePackageBuilder 创建简单孔、沉孔(counterbore)、埋头孔(countersink)、通孔或螺纹孔。使用真实目标体，坐标为模型绝对坐标；默认沿 +Z 钻孔，请明确向实体内部的方向。例：body="123",x=5,y=5,z=10,dz=-1,diameter=4,through=true；反例：默认方向朝体外导致无交集。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 示例（占位 tag 必须替换）：{"body":"<真实体tag>","type":"countersink","x":20,"y":15,"z":20,"dz":-1,"diameter":4,"depth":10,"counter_diameter":8}。反例：不能省略目标体或把direction当坐标；复杂细节优先受控Builder。 | `body`*, `type`, `diameter`, `depth`, `through`, `counter_diameter`, `counter_depth`, `counter_angle`, `thread_standard`, `thread_size`, `radial_engage`, `thread_depth`, `points`, `tolerance`, `name`, `x`, `y`, `z`, `dx`, `dy`, `dz` | 否 |
| `nx_sweep` | 扫掠：guide=引导线特征名，section=截面特征名，solid 1=实体 0=片体。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `guide`*, `section`*, `solid`, `name` | 否 |
| `nx_torus` | 圆环管（轮胎）：轮心 cx/cz 绕 +Y，路径半径 R，管径 dia。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `cx`, `cz`, `R`*, `dia`*, `y`, `name` | 否 |
| `nx_blend` | 用 NXOpen EdgeBlendBuilder 对真实边分组圆角，支持相切链和变半径点。单位为工作部件长度单位，默认半径 1。例：edges=["123"],radius=0.8；反例：仅 body="123" 会被拒绝，全部边须显式 all_edges=true。外观精修优先查 API 后用受控 nx_run_journal。 示例（占位 tag 必须替换）：{"edges":["<真实边tag>"],"radius":1}。反例：禁止省略选边来隐式全边圆角；禁止用其给复杂外观统一倒圆。 | `body`, `edges`, `all_edges`, `tangent_chain`, `angle_tolerance`, `name`, `radius`, `groups`, `variable_points`, `tolerance` | 否 |
| `nx_chamfer` | 用 NXOpen ChamferBuilder 对真实边倒角，支持非对称分组。长度用部件单位，角度用度。例：edges=["123"],offset1=1,offset2=2；反例：edges=["1"] 不能表示第一条边。外观精修优先受控代码。 示例（占位 tag 必须替换）：{"edges":["<真实边tag>"],"offset1":1,"offset2":2}。反例：体tag/面tag不能替代边tag；外观细节优先受控Builder。 | `body`, `edges`, `all_edges`, `tangent_chain`, `angle_tolerance`, `name`, `offset1`, `offset2`, `mode`, `angle`, `reverse`, `groups` | 否 |
| `nx_unite` | Unite one solid target with one or more solid tools. Inputs are retained only when requested. 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `target`*, `tools`*, `retain_target`, `retain_tools`, `tolerance`, `name` | 否 |
| `nx_trimbody` | 修剪体：target 目标特征名，tool 工具体特征名（取其中间面），keep 1/0 保留方向。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `target`*, `tool`*, `keep`, `name` | 否 |
| `nx_shell` | 抽壳：face=特征名（取其第一个面开口），t 壁厚。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `face`*, `t`*, `name` | 否 |
| `nx_offsetface` | 偏置（面）：face 特征名，faceidx 面序号，offset 距离（正=外侧）。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `face`*, `faceidx`, `offset`*, `name` | 否 |
| `nx_draft` | 拔模：face 特征名 + faceidx 面序号，拔模参考点 x/y/z，方向 dx/dy/dz，angle 角度。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `face`*, `ref`*, `faceidx`, `x`, `y`, `z`, `dx`, `dy`, `dz`, `angle`*, `name` | 否 |
| `nx_mirror` | 镜像体：src 特征名，镜像平面过点 px/py/pz、法向 dx/dy/dz。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `src`*, `px`, `py`, `pz`, `dx`, `dy`, `dz`, `name` | 否 |
| `nx_mirrorfeat` | 镜像特征：srcs=逗号分隔特征名，镜像平面过点 px/py/pz、法向 dx/dy/dz。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `srcs`*, `px`, `py`, `pz`, `dx`, `dy`, `dz`, `name` | 否 |
| `nx_iset_linear` | 线性阵列：nx×dx + ny×dy 阵列一组特征（names=特征名/多个）。孔阵列/镶块排布。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `names`*, `nx`, `dx`, `ny`, `dy` | 否 |
| `nx_array` | 阵列（变换复制体）：src 特征名，n 数量，dx/dy/dz 方向，offset 步距。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `src`*, `n`*, `dx`, `dy`, `dz`, `offset`, `name` | 否 |
| `nx_compare` | 比较两个体的包围盒尺寸、中心偏差与包围盒体积比例。此旧工具不判定真实实体几何等价；精确体积、面积与质心优先 nx_geometry_properties。 | `a`*, `b`* | 是 |
| `nx_bplane` | 依据首条输入曲线的起点/中点/终点确定基准平面。三点不能共线；此旧工具创建基准平面，不是由闭合边界创建有界片体。 | `curves`*, `name` | 否 |
| `nx_grid` | 通过曲线网格：sections=逗号分隔截面线名（≥2），spine 脊线可空，solid 1=实体 0=片体。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `sections`*, `spine`, `deg`, `solid`, `name` | 否 |
| `nx_bridgesurf` | 桥接曲面：f1/f2 两个特征名（各取第一个面），cont 1=相切 2=曲率。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `f1`*, `f2`*, `cont`, `name` | 否 |
| `nx_trimsheet` | 修剪片体：sheet 片体特征名，curves=逗号分隔边界曲线名，dx/dy/dz 投影方向。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `sheet`*, `curves`*, `dx`, `dy`, `dz`, `name` | 否 |
| `nx_patch` | 修补开口/补片体：target 实体特征名，tool 片体特征名，reverse 0/1。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `target`*, `tool`*, `reverse`, `name` | 否 |
| `nx_sew` | 缝合：a/b 两个片体特征名。。在当前 NX 工作部件执行；先查询相关对象 tag。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `a`*, `b`* | 否 |
| `nx_thicken` | 加厚：sheet 片体特征名，t1/t2 双向厚度。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `sheet`*, `t1`, `t2`, `name` | 否 |
| `nx_healsurf` | 修复曲面：body 片体特征名。。在当前 NX 工作部件执行；先查询相关对象 tag。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `body`* | 否 |
| `nx_facejoin` | 连结面（原有）：body 特征名，faceidx/faceidx2 两个面序号，opt 1=片体 2=实体。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `body`*, `faceidx`, `faceidx2`, `opt` | 否 |
| `nx_trimextend` | 修剪和延伸：target/tool 特征名+faceidx/toolidx 取面，extend 延伸距离，keep 1=保留 0=移除。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `target`*, `faceidx`, `tool`*, `toolidx`, `extend`, `keep`, `name` | 否 |
| `nx_flatpattern` | 用 NX 原生 FlatPatternBuilder 创建关联钣金平面展开。非钣金体须显式 convert=true；复杂自由曲面请用 nx_unfold。例：body="123",base_face="456"。反例：不自动对普通实体隐式钣金转换；需要 NX Sheet Metal 许可证。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `body`*, `base_face`, `x_edge`, `convert`, `associative`, `name` | 否 |
| `nx_onestep` | 分析可成型性-一步式（NXOpen BodyDes::OnestepUnform）：body 实体/片体名，thick 料厚(mm)，process 0=整体展开 1=中间展开，surface middle/outer/inner=输入面类型，fixbase 必传 1（约束基准面全部边线+孔线，默认 0 展开会整体漂移）。产出物只有展开轮廓线，片体最终清场删除。求解耗时可能超过 1 分钟，超时后特征仍会在后台完成。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `body`*, `thick`, `process`, `surface`, `object`, `fixbase` | 否 |
| `nx_featdetail` | 列当前部件所有特征的：tag、NX 特征类型字符串（如 EXTRACT / OFFSET_SURF / ONESTEP_UNFORM）、名字。用于看清楚别人做了哪些特征。 | — | 是 |
| `nx_extract_all` | 抽取几何特征-面（自动挑外表面，法向朝外）：body 实体名，all 1=抽全部面（默认只抽外表面），会缝合为一张片体并用 name 命名。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `body`*, `all`, `name` | 否 |
| `nx_extract_chain` | 抽取面（一次成片）：body 实体名，自动识别外表面后交给 NXOpen ExtractFaceBuilder，生成【一个】抽取面特征（而不是每个面一个）。mode 0=按面列表，1=第一个面作种子相切扩展；angle 相切角容差(度)。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `body`*, `mode`, `angle` | 否 |
| `nx_showoutline` | 单独显示轮廓：把部件内所有曲线/样条移到指定图层并强制显示（默认 200 层），同时设颜色（默认 186=青色，-1=不改）和线宽（默认 1=One 细线，-1=不改）。手册要求展开轮廓必须 186 色+One 宽，导 DWG 前必备。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `layer`, `color`, `width` | 否 |
| `nx_showprofile` | 显示一步式的展开轮廓（NXOpen DisplayProfile，等价界面“显示模型边界”）：feature 为一步式特征 tag，不传则取最后一个。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `feature` | 否 |
| `nx_wcsorient` | WCS 定位（原生，不依赖外挂）：x/y/z 为原点，m0..m8 为 3x3 姿态矩阵（行优先，默认单位矩阵=绝对坐标系）。抽取面之前调用，保证脱模方向 Z+ 正确。 | `x`, `y`, `z`, `m0`, `m1`, `m2`, `m3`, `m4`, `m5`, `m6`, `m7`, `m8` | 否 |
| `nx_autoorient` | 只读判向（不旋转实体！）：顶点 PCA 求顶点云最薄方向并摆正 WCS。仅用于诊断对照；摆正零件用 nx_orient_max（最大平面法向→Z）。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `body`* | 否 |
| `nx_import_step` | 导入 STEP 文件（newpart=1 导到新部件，0 导到当前工作部件）。路径支持中文。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `path`*, `newpart` | 否 |
| `nx_measure_thick` | 测零件厚度（薄板近似 t=2V/A，质量属性法），返回 volume/area/thickness_est。 | `body`* | 是 |
| `nx_orient_part` | PCA 诊断对照（不用于摆正！）：顶点 PCA 求「最薄方向」并旋转实体对齐。斜弯件该方向≠最大平面法向（实测差 5°），摆正一律用 nx_orient_max。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `body`* | 否 |
| `nx_orient_max` | 摆正零件（开局首选，唯一方法）：找面积最大的面（不限平面）→ 取该面 UV 最中心处法向 → 绕面中心旋转实体使其 = +Z → WCS 归绝对。body 为实体名或 tag。做完全用 nx_maxface 复测验证（应返回 nx=(0,0,1) 且 center 不变）。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `body`* | 否 |
| `nx_maxface` | 只读查询：返回实体中面积最大面（不限平面）的 UV 中心法向 nx、面中心 center、面积 area、面类型 ftype（22=平面）、平面数/总面数。用于摆正前判向和摆正后复测验证。 | `body`* | 是 |
| `nx_close_part` | 保存并关闭当前部件（不退出 NX），用于连续处理多个件。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | — | 否 |
| `nx_subtract` | Subtract one or more solid tools from one solid target. 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `target`*, `tools`*, `retain_target`, `retain_tools`, `tolerance`, `name` | 否 |
| `nx_bodies` | 列出部件内全部实体/片体：返回 tag/solid/sheet/faces。 | — | 是 |
| `nx_bodyinfo` | 单个实体信息：包络六值、尺寸、体积、面积、面数、钢重估算。body 传 tag 或名字。 | `body`* | 是 |
| `nx_delbody` | 删除实体（清占位体）。body 传 tag 或名字。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `body`* | 否 |
| `nx_density` | 净重：体积×密度。rho 默认 7.85（钢），铝 2.7。返回体积、克重、千克。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `body`*, `rho` | 否 |
| `nx_move` | 移动/复制实体：names 逗号分隔；mode=move/copy；平移给 dx/dy/dz，旋转给 axis=x/y/z + angle(度)。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `names`*, `mode`, `dx`, `dy`, `dz`, `axis`, `angle` | 否 |
| `nx_extrude` | 用原生 ExtrudeBuilder 拉伸几何段、草图或曲线 tag，支持模型任意方向及起止限值。长度为部件单位，角度为度。例：sketch="123",dirz=1,start=0,end=10。反例：实体截面必须闭合、不能用空草图或自交轮廓；复杂细节先查 API 再走 nx_run_journal。 | `segments`, `curves`, `sketch`, `operation`, `target`, `name`, `dirx`, `diry`, `dirz`, `start`, `end`, `taper`, `tol`, `angle_tol`, `allow_self_intersection` | 否 |
| `nx_process_mirror_body` | 按已有基准面镜像实体或片体，默认保留源体并保持关联。plane 必须为基准平面 tag。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `body`*, `plane`, `plane_x`, `plane_y`, `plane_z`, `normal_x`, `normal_y`, `normal_z`, `associative`, `delete_source`, `name` | 否 |
| `nx_iset_circular` | 圆周阵列：绕 point(px,py,pz)+axis(x/y/z)，num 个、angle 度间隔。法兰孔/散热孔。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `names`*, `num`, `angle`, `px`, `py`, `pz`, `axis` | 否 |
| `nx_offsetsheet` | 偏置曲面（整个片体的体的面）：sheet 片体名/tag，dist 偏置距离(mm，取料厚一半)，reverse 1=反向（抽外表面时往内偏，默认1）。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `sheet`*, `dist`*, `reverse`, `name` | 否 |
| `nx_drawing` | 建图纸页：name 图纸名，width/height 尺寸mm（默认 A3 420×297），scnum/scden 比例（1/1），first 1=第一角投影 0=第三角。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `name`, `width`, `height`, `scnum`, `scden`, `first` | 否 |
| `nx_baseview` | 放基本视图（俯视图）：sheet 图纸tag（nx_drawing 返回的 sheet tag），x/y 图纸放置坐标mm，scale 视图比例（默认1）。基本视图是其它视图的父视图。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `sheet`*, `x`, `y`, `scale` | 否 |
| `nx_viewproj` | 投影视图：base 父视图tag（nx_baseview 返回），x/y 放置坐标，dir 0=仰 1=右视 2=俯 3=左视（相对父视图方位）。默认1=右视图。样式继承用户默认设置（与基本视图一致）。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `base`*, `x`, `y`, `dir` | 否 |
| `nx_centerview` | 视图居中：把图纸上的视图移到图纸正中央（自动算视图边界与图纸尺寸的偏移）。view 传视图 tag，传 0 = 取当前图纸第一个视图。放完基本视图/投影视图后调它一次即居中。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `view` | 否 |
| `nx_export_dwg` | 导出 DWG/DXF：input 源 prt 文件全路径，output 输出全路径（后缀决定也无妨，fmt 才是准），names 图纸名列表（如 "Sheet 1"，空=当前图纸），fmt 0=DXF 1=DWG。导图纸的曲线/标注/结构。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `input`*, `output`*, `names`, `fmt` | 否 |
| `nx_curvature_comb` | 【P0 曲线曲率梳】沿曲线采样算曲率并在 210 层画出梳形线，同时回传数值：minRadius(mm)、maxCurv(1/mm)、peaks 波峰数、inflections 低曲率点（拐点候选）数、length、firstLow 坐标。骨架线光顺的唯一量化依据。curve 传曲线名或 tag；samples 采样数（默认64）；comb=0 只算不画；scale 梳齿缩放（0=自动）。 | `curve`*, `samples`, `comb`, `scale` | 是 |
| `nx_zebra` | 【P0 斑马线/反射分析】在面上生成反射条纹（NXOpen ReflectionAnalysisBuilder1），肉眼判 G2 有无断点、G3 过渡是否柔和。body 传实体/片体名（取全部面）或 faces 传逗号分隔面 tag。lines 0-4 条纹密度，thickness 0-2 线宽，orientation 0-2 方向。只出显示对象，不改几何。 | `body`, `faces`, `lines`, `thickness`, `orientation` | 是 |
| `nx_continuity_check` | 【P0 边缘连续性检查】沿公共边采样，实测 G0(mm 位置差) / G1(deg 法向夹角) / G2(1/mm 跨边法曲率差)，回传 max 与 avg、超差最差点坐标，并建 SurfaceContinuityAnalysis 显示对象。edge 传边 tag；face1/face2 可省略（自动取该边两个邻面）；samples 采样数（默认32）。G2 为底线时看 G2max 是否 <0.002 量级。 | `edge`*, `face1`, `face2`, `samples` | 是 |
| `nx_deviation` | 【P0 偏差分析】目标面网格采样后逐点算到参照对象的最小距离，回传 max/avg/rms/min(mm)、超差点数 over、是否 pass、最差点坐标，并建 DeviationGauge 显示对象。target 传实体/片体名（取全部面）或 tfaces 传面 tag 列表；ref 传参照实体/片体/面。samples 总采样点数（默认200），tol 公差（默认0.05mm，A级常用0.02-0.05）。 | `target`, `tfaces`, `ref`*, `samples`, `tol` | 是 |
| `nx_smooth_pole` | 【P1 光顺极点】对单张 B 曲面做极点光顺（NXOpen PoleSmoothingBuilder），只动指定极点行，主型区曲率不被扰动。face 传面 tag；factor 光顺因子 0-100（A级常用30-60）；percent 修改百分比 0-100（默认100）；poles 可选极点索引，逗号分隔（如 "1,2,3"），不传=按因子全选。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `face`*, `factor`, `percent`, `poles` | 否 |
| `nx_fit_surface` | 从输入体/面提取等参线并拟合样条曲线，供后续建面使用；不是直接创建拟合曲面。ncurves、samples、deg 控制曲线拟合。 | `body`*, `ncurves`, `samples`, `deg`, `dir` | 否 |
| `nx_bridge_curve_g2` | 【P1 桥接曲线 G2】用 BridgeCurveBuilderEx 建桥接曲线，两端可显式指定 G1/G2/G3 连续性（原 nx_bridge 只能 G1）。c1/c2 两条曲线名或 tag；cont 1=G1 2=G2 3=G3（默认2）。替代「修剪后直接拼接」，端点曲率无跳变。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `c1`*, `c2`*, `cont` | 否 |
| `nx_match_edge` | 【P1 匹配边】把一条边匹配到目标面并指定 G0/G1/G2/G3 连续性（NXOpen MatchEdgeBuilder）——只改边界窄条，不扰动中间主型。edge 传要改的边 tag；target 传目标面 tag；cont 1=G1 2=G2 3=G3（默认2）。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `edge`*, `target`*, `cont` | 否 |
| `nx_blend_variable` | 【P2 可变半径倒圆】沿一条边按控制点设不同半径（EdgeBlendBuilder + 变半径点）。翼子板棱线、轮拱外扩过渡必需。edge 传边 tag；pts="p1,r1;p2,r2;..."，p 为沿边弧长百分比 0-100，r 为半径 mm，至少 2 组。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `edge`*, `pts`* | 否 |
| `nx_offset_curve_variable` | 【P2 变距偏置曲线】沿曲线按控制点变距离偏置，再连成样条（UF 原生 offset 只支持等距）。内凹腰线、轮拱过渡用它。curve 传曲线名/tag；pts="p1,d1;p2,d2;..."，p 为 0-100 百分比、d 为偏置距离 mm（负值反向）；samples 采样数（默认40）；name 结果曲线名。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `curve`*, `pts`*, `samples`, `name` | 否 |
| `nx_face_min_radius` | 【P2 最小曲率半径】遍历体内每个面做 UV 网格采样，取主曲率半径最小值，回传 minRadius(mm)、所在 faceIdx、坐标 at，以及小于 limit 的面清单。用于冲压可行性：最小半径太小会开裂或无法脱模。body 传实体/片体名；samples 每面网格边数（默认18）；limit 报告阈值 mm（0=只报全局最小）。 | `body`*, `samples`, `limit` | 是 |
| `nx_section_deviation` | 【P2 截面偏差】沿曲线/边采样，逐点算到参照对象的最小距离，回传 max/avg/rms/min(mm)、超差点数、最差点坐标。正向设计时用「截面线↔理论线」做偏差，替代点云偏差。curve 传曲线/边 tag；ref 传参照曲线/边/面/体；samples 采样数（默认100）；tol 公差 mm（默认0.05）。 | `curve`*, `ref`*, `samples`, `tol` | 是 |
| `nx_extract_sheet` | 【抽取面为片体】把实体的面抽取成独立片体。nx_match_edge / nx_smooth_pole 这类曲面编辑工具只接受片体，直接传实体边会报 'edge ... suppressed or modeled away'，所以先用本命令抽成片体再编辑。face 传面 tag；或 body 传体 tag（all=1 抽全部面，默认只抽第一个面）。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `face`, `body`, `all` | 否 |
| `nx_run_journal` | 受控通用 NXOpen Python 执行入口。先 action=prepare 提交代码、args、permission，展示绑定代码与目标的计划。必须取得用户对计划的确认，再 action=execute 提交 approval_id、confirmation、confirmed_by，禁止助手自行确认。支持顶层 return 返回 JSON、脚本 result 和 entry_point(args)。readonly 成功后撤销，write 保留成功建模，save 可保存。所有执行前创建 UndoMark，异常回滚。timeout 为 Python 截止时间，原生调用返回后生效。dry_run 当前禁用，写操作只在交互 NX 主线程中执行。action=result/audit 查询结果与审计。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 示例（占位 tag 必须替换）：{"action":"prepare","code":"return {\"value\":args[\"value\"]}","args":{"value":1},"permission":"readonly"}。反例：禁止助手自行确认代码计划；write等级不能保存文件。 | `action`, `code`, `file`, `args`, `permission`, `style`, `entry_point`, `name`, `part`, `save_path`, `timeout`, `wait`, `dry_run`, `approval_id`, `confirmation`, `confirmed_by`, `run_id`, `output_limit`, `limit` | 否 |
| `nx_edges` | 【边枚举】列出实体/片体的全部边：tag、长度、相邻面 tag。nx_continuity_check / nx_blend_variable / nx_match_edge 都要传边 tag，先调它拿。body 传实体/片体名或 tag；max 最多返回条数（默认200）。 | `body`*, `max` | 是 |
| `nx_faces` | 【面枚举】列出实体/片体的全部面：tag、面类型（22=平面）、面积。nx_zebra 的 faces / nx_deviation 的 tfaces / nx_match_edge 的 target 都要传面 tag。body 传实体/片体名或 tag；max 最多返回条数（默认200）。 | `body`*, `max` | 是 |
| `nx_dressup` | 自动逐组试圆角半径。每个候选有独立 UndoMark，失败即回滚后试下一个；任一组全失败则整次事务回滚。返回每次尝试和最终半径。例：groups=[{"edges":["123"],"radii":[2,1,0.5]}]；反例：不得混入未经查询的边序号。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `groups`*, `tolerance`, `angle_tolerance` | 否 |
| `nx_shell_groups` | 用 ShellBuilder 抽壳并按面组设局部壁厚。默认向内，原始几何无效或组不相容时回滚。例：body="123",thickness=1,remove_faces=["456"]。反例：面 tag 必须属于目标体。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `body`*, `thickness`, `outward`, `remove_faces`, `groups`, `name`, `tolerance` | 否 |
| `nx_draft_groups` | 用 DraftBuilder 对多个面组施加不同拔模角，使用 stationary_faces 为固定参考。方向用模型向量，角度为度。例：stationary_faces=["123"],groups=[{"faces":["456"],"angle":2}]。反例：固定面和目标面不可盲猜。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `stationary_faces`*, `groups`*, `name`, `x`, `y`, `z`, `dx`, `dy`, `dz`, `tolerance`, `angle_tolerance` | 否 |
| `nx_thread` | 用 ThreadBuilder 在真实圆柱面上创建符号或详细螺纹。默认符号螺纹、右旋、手动规格；详细螺纹耗时更长。例：face="123",major_diameter=6,minor_diameter=5,pitch=1,length=10；反例：不得传体或平面 tag。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `face`*, `detailed`, `left_hand`, `reverse`, `full_length`, `length`, `standard`, `size`, `major_diameter`, `minor_diameter`, `pitch`, `angle`, `name`, `start_face` | 否 |
| `nx_boss` | 用原生 CylinderBuilder 创建并合并圆柱凸台。目标体必须与凸台相交。长度用部件单位。例：body="123",x=10,y=10,z=5,diameter=8,height=4。反例：与目标体分离会由 NX 拒绝并回滚。 | `body`*, `diameter`, `height`, `name`, `x`, `y`, `z`, `dx`, `dy`, `dz` | 否 |
| `nx_rib` | 用原生 RibBuilder 由共面开口曲线生成加强筋并合并目标体，目标面须能封盖开口体积。长度用部件单位。例：在有底板和竖壁的 L 形体上，以连接壁与底的两段草图线作 curves，type=parallel,thickness=2。反例：普通底板上任意悬空曲线可能无法封盖；闭合轮廓应走拉伸。 | `body`*, `curves`*, `thickness`, `type`, `reverse`, `name` | 否 |
| `nx_unfold` | 调用已纳入发布包的现场 NxUnfoldBtn 模块，无窗口执行“抽面→可选半厚偏置→一步展开→轮廓收尾”。例：faces=["123"],fixed_edges=["456"],offset=true。反例：先查询真实面/边，不使用截图估算选择；工艺结果应与金样对比。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `faces`*, `fixed_edges`, `offset` | 否 |
| `nx_hem` | 封装现场 HemUnfold 压死边展开算法，用返边面和圆柱半径面定义压死边。此工具用于展开既有压死边，并非新建折弯。例：body="123",return_faces=["456"],radius_faces=["789"]；反例：K 系数须按本企业料厚/材料标定，不是通用制造保证。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `body`*, `return_faces`*, `radius_faces`*, `thickness`, `k_factor` | 否 |
| `nx_bead` | 用 NX SheetMetal BeadBuilder 在钣金上沿开口截面创建加强压筋。长度用部件单位。例：curves=["123"],height=2,width=6；反例：曲线必须位于适用钣金面上，需要 NX Sheet Metal 许可证。 | `curves`*, `height`, `width`, `radius`, `type`, `reverse`, `end_type`, `punched_width`, `name` | 否 |
| `nx_finish_check` | 精修收工检查：返回每体一致性错误、体面边数量和是否通过。无 bodies 时检查所有工作体，上限 64；不修改模型。例：bodies=["123"]。反例：passed 不代表工艺合格，仍必须执行 nx_draft_analysis 检查拔模方向并核对设计意图。 | `bodies` | 是 |
| `nx_pattern_points` | 以模型参考原点和目标点列创建原生 GeneralPattern 特征阵列。坐标为模型绝对坐标，长度用部件单位。例：features=["123"],points=[[20,0,0],[40,0,0]]。反例：不能给体 tag 冒充特征 tag；原点须与种子定位一致。 | `features`*, `points`*, `origin_x`, `origin_y`, `origin_z`, `name` | 否 |
| `nx_process_revolve` | 沿指定轴旋转草图或闭合曲线。start/end 为角度，默认 0 到 360 度。operation 可选 create、unite、subtract、intersect。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `sketch`, `curves`, `px`, `py`, `pz`, `dirx`, `diry`, `dirz`, `start`, `end`, `operation`, `target`, `tol`, `name`, `segments` | 否 |
| `nx_process_mirror_feature` | 按平面镜像一个或多个特征。平面由点 px/py/pz 和法向 nx/ny/nz 定义。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `features`*, `px`, `py`, `pz`, `nx`, `ny`, `nz`, `name` | 否 |
| `nx_process_remove_parameters` | 移除线、点、面所属特征或实体的参数，使几何成为可直接修改的结果。objects 接受逗号分隔的对象tag。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `objects`*, `name` | 否 |
| `nx_process_scale_body` | 按均匀、轴对称或三轴方式缩放实体或片体，body可填体或单体特征tag。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `body`*, `type`, `factor`, `axis_factor`, `other_factor`, `x_factor`, `y_factor`, `z_factor`, `axis_x`, `axis_y`, `axis_z`, `point_x`, `point_y`, `point_z`, `name` | 否 |
| `nx_geometry_properties` | 返回实体或片体的面积、体积、质心、精确包围盒、面数、边数和误差估计。object 可填体名、单体特征名或 tag。单位统一为 mm、mm2、mm3。 | `object`*, `accuracy` | 是 |
| `nx_minimum_distance` | 计算两个体、面、边、曲线或点对象之间的最小距离及两侧最近点。optimization=2 使用 NX 精确算法。 | `first`*, `second`*, `optimization` | 是 |
| `nx_face_evaluate` | 按面参数 UV 计算点、单位法向、主曲率半径和主曲率。默认 u/v 是归一化 0..1 参数。normalized=false 时使用 uv_bounds 内的原始参数。平面主曲率为0，对应无限曲率半径以null返回。 | `face`*, `u`, `v`, `normalized`, `require_inside` | 是 |
| `nx_draft_analysis` | 沿指定脱模方向对实体或片体面做 UV 网格采样，汇总正拔模、负拔模和临界角，并可分页返回面级结果。 示例（占位 tag 必须替换）：{"body":"<真实体tag>","dx":0,"dy":0,"dz":1}。反例：脱模向量不能全零；采样不是曲面全域数学证明。 | `body`*, `dx`, `dy`, `dz`, `threshold`, `samples_u`, `samples_v`, `reverse_normals`, `face_offset`, `face_limit` | 是 |
| `nx_sheet_boundaries` | 列出片体的自由边界环、边数量、环周长、边长和端点坐标，可分页限制返回数量。boundary_limit与edge_limit的乘积须不超过64。 | `body`*, `boundary_offset`, `boundary_limit`, `edge_offset`, `edge_limit` | 是 |
| `nx_body_check` | 检查体的数据结构、几何一致性和面面相交。可选 other 对第二个体做 NX 干涉检查。只读检查，不修改模型。 示例（占位 tag 必须替换）：{"body":"<真实体tag>"}。反例：检查通过不能替代间隙、干涉和设计意图检查。 | `body`*, `other`, `check_intersections`, `max_faults` | 是 |
| `nx_process_pattern_feature` | 对一个或多个 NX 特征创建关联阵列。type=rectangular 或 circular。矩形 count_x/count_y 表示各方向实例数，pitch_x/pitch_y 表示相邻间距，默认沿模型 X/Y。圆形 count 表示总实例数（包含种子体），angle 为完整阵列角度，默认绕中心 Z 轴。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `features`*, `type`, `count_x`, `count_y`, `pitch_x`, `pitch_y`, `x_dir_x`, `x_dir_y`, `x_dir_z`, `y_dir_x`, `y_dir_y`, `y_dir_z`, `count`, `angle`, `center_x`, `center_y`, `center_z`, `axis_x`, `axis_y`, `axis_z`, `name` | 否 |
| `nx_process_pattern_body` | 对一个实体或片体创建关联阵列。type=rectangular 或 circular。矩形 count_x/count_y 表示各方向实例数，pitch_x/pitch_y 为相邻间距。圆形 count 表示总实例数（包含种子体），angle 为完整阵列角度。距离使用当前部件单位，默认方向为模型 X/Y，旋转轴默认模型 Z 轴。 | `bodies`*, `type`, `count_x`, `count_y`, `pitch_x`, `pitch_y`, `x_dir_x`, `x_dir_y`, `x_dir_z`, `y_dir_x`, `y_dir_y`, `y_dir_z`, `count`, `angle`, `center_x`, `center_y`, `center_z`, `axis_x`, `axis_y`, `axis_z`, `name` | 否 |
| `nx_process_sketch_create` | 在工作部件中新建参数化草图。原点x/y/z、草图X轴xx/xy/xz和可选平面法向nx/ny/nz均用工作部件模型坐标。若省略nx/ny/nz，继续使用原有平面构造。指定法向时，非零法向必须与非零X轴正交。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `x`, `y`, `z`, `xx`, `xy`, `xz`, `nx`, `ny`, `nz`, `name` | 否 |
| `nx_process_sketch_geometry` | 向草图添加直线、圆、圆弧或闭合矩形。坐标为草图局部XY坐标，圆弧角度为弧度。返回创建的几何tag。 kind=segments 时可一次加入线、三点弧、圆、样条及曲线圆角，坐标为草图局部坐标；仍需后续约束和尺寸。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `sketch`*, `kind`*, `x1`, `y1`, `x2`, `y2`, `cx`, `cy`, `radius`, `start`, `end`, `x`, `y`, `width`, `height`, `infer`, `segments` | 否 |
| `nx_process_sketch_constraint` | 为草图几何创建固定、水平、垂直、重合、平行、垂直于或相切几何约束。coincident/parallel/perpendicular/tangent需要第二对象b，a_point/b_point可取whole、start、end或center。 另支持共线、等长、等半径、同心和中点约束。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `sketch`*, `type`*, `a`*, `b`, `a_point`, `b_point` | 否 |
| `nx_process_sketch_dimension` | 向草图添加半径/直径尺寸，或两个几何之间的水平/垂直距离尺寸。尺寸标注位置at_x/at_y/at_z为模型坐标。 另支持 aligned 对齐距离和 angular 夹角尺寸；角度用度。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `sketch`*, `type`*, `a`*, `b`, `a_point`, `b_point`, `value`, `at_x`, `at_y`, `at_z` | 否 |
| `nx_process_sketch_inspect` | 读取草图的求解状态/自由度、原点、几何tag和约束tag。 | `sketch`*, `limit` | 是 |
| `nx_process_sketch_solve` | 重新计算草图约束状态和剩余自由度，并通过事务框架请求NX更新工作部件和依赖模型。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `sketch`* | 否 |
| `nx_process_feature_expressions` | 列出指定特征或草图拥有的表达式，或将其中一条表达式的右侧设为新公式。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `feature`*, `action`, `limit`, `expression`, `value` | 否 |
| `nx_process_extrude_direction` | 沿任意三维方向、按start和end两端限值拉伸草图tag或封闭曲线tag列表。operation支持create/unite/subtract/intersect，布尔操作需要target实体tag。taper以度计。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `sketch`, `curves`, `dirx`, `diry`, `dirz`, `start`, `end`, `taper`, `operation`, `target`, `tol`, `angle_tol`, `allow_self_intersection`, `segments` | 否 |
| `nx_boolean_intersect` | Create the intersection of one solid target and one or more solid tools. 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `target`*, `tools`*, `retain_target`, `retain_tools`, `tolerance`, `name` | 否 |
| `nx_split_body` | Split one or more solid bodies with a sheet body or a constructed plane and return all resulting bodies. 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `targets`*, `tools`, `plane_origin`, `plane_normal`, `retain_tool`, `name` | 否 |
| `nx_trim_body_ex` | Trim solid or sheet targets using selected faces/datums or a constructed plane. 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `targets`*, `tools`, `plane_origin`, `plane_normal`, `reverse`, `tolerance`, `name` | 否 |
| `nx_trim_sheet_ex` | Project boundary objects onto one sheet body and keep or discard a region. 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `sheet`*, `boundaries`*, `region_point`*, `projection`, `direction`, `keep_region`, `copy_original`, `extend_boundary`, `allow_target_edges`, `imprint_both_sides`, `exact_geometry`, `tolerance`, `name` | 否 |
| `nx_trim_extend_ex` | Trim or extend selected sheet edges/faces to selected tools or make a corner. 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `targets`*, `tools`*, `operation`, `retain_arrow_side`, `reverse_target`, `reverse_tool`, `surface_shape`, `output`, `copy_original`, `combine`, `tolerance`, `name` | 否 |
| `nx_extend_sheet_ex` | Extend sheet boundary edges by distance or to selected limiting faces/planes. 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `edges`*, `limit`, `distance`, `limit_tools`, `surface_shape`, `side_shape`, `output`, `copy_original`, `reverse`, `tolerance`, `name` | 否 |
| `nx_sew_ex` | Sew sheet bodies with tolerance, solid or sheet preference and optional retention. 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `targets`*, `tools`*, `preference`, `retain_targets`, `retain_tools`, `multiple_sheets`, `optimize_faces`, `check_tangency`, `tolerance`, `name` | 否 |
| `nx_four_point_surface` | 按四个点创建四点片体曲面。points 按边界顺序传四个点对象名或 tag，需持有 Studio Freeform 许可。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `points`*, `name` | 否 |
| `nx_styled_sweep` | 样式扫掠兼容工具。NX UF 沿一条引导曲线以固定方向扫掠一条截面曲线，生成片体或实体。实体要求闭合截面，输出为 NX 扫掠特征。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `section`*, `guide`*, `orientation`, `transition`, `body_preference`, `tolerance`, `name` | 否 |
| `nx_studio_surface` | 艺术曲面，通过两条或更多截面曲线创建曲面，可选引导曲线和端部过渡控制。需持有 Studio Freeform 许可。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `sections`*, `guides`, `transition`, `position_tolerance`, `name` | 否 |
| `nx_curve_mesh` | 通过两组相交曲线创建网格曲面。primary 和 cross 各传至少两条曲线名或 tag。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `primary`*, `cross`*, `construction`, `body_preference`, `intersection_tolerance`, `name` | 否 |
| `nx_journal_status` | 读取当前 NX 操作记录管理器状态，包括录制、回放、暂停及语言。running 由 NX IsJournalRunning 定义，仅指界面 Play Journal 回放。 | — | 是 |
| `nx_journal_record` | 在当前 NX 开始录制操作记录，NX 按语言补扩展名。需要 NX API Author 许可。language 会设为会话录制语言。文件须不存在。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `file`*, `language` | 否 |
| `nx_journal_stop` | 停止当前 NX 的操作记录录制并完成记录文件。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | — | 否 |
| `nx_journal_pause` | 暂停或恢复录制，可同时设置 Block Styler 调用录制暂停状态。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `paused`*, `block_styler` | 否 |
| `nx_journal_insert` | 向正在录制的操作记录插入多行注释或代码，kind=code 的内容在以后回放时执行。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `text`*, `kind` | 否 |
| `nx_journal_execute` | nx_run_journal 的受控执行别名，使用相同的 prepare/execute 确认流程和参数。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `action`, `code`, `file`, `args`, `permission`, `style`, `entry_point`, `name`, `part`, `save_path`, `timeout`, `wait`, `dry_run`, `approval_id`, `confirmation`, `confirmed_by`, `run_id`, `output_limit`, `limit` | 否 |
| `nx_journal_history` | 分页列出本地代码执行记录。详细结果和输出通过 nx_journal_result 查询。 | `limit`, `offset` | 是 |
| `nx_journal_result` | 按 run_id 查询代码执行状态、异常、回滚结果及 stdout/stderr。支持等待超时后的查询，输出 offset/limit 按字符分页。 | `run_id`*, `offset`, `output_limit` | 是 |
| `nx_api_search` | 通过本地 SQLite FTS5 搜索 NXOpen Python/C++ 与 UF API，返回签名摘要和来源。支持英文标识符、中文关键词及前缀。 示例（占位 tag 必须替换）：{"query":"EdgeBlendBuilder","limit":5}。反例：不要在未查签名前直接猜 API 重载。 | `query`*, `limit`, `language` | 是 |
| `nx_api_member` | 读取本地 API 类或成员的完整签名、参数和文档。name 可用完整限定名或短名称，owner 可限定所属类，重载逐条返回。 示例（占位 tag 必须替换）：{"name":"NXOpen.Features.EdgeBlendBuilder","language":"python","limit":10}。反例：检索结果的NX2512来源不等于其他版本保证。 | `name`*, `owner`, `language`, `limit`, `member_offset`, `member_limit` | 是 |
| `nx_api_pattern` | 检索项目常见问题、实测 API 陷阱与使用模式，返回本地文档来源和行号。资料保留原有版本与历史验证背景。 | `query`*, `limit` | 是 |
| `nx_uf_doc` | 检索 UF C API 完整签名、参数方向与说明，同时搜索 UF 参考手册。可传函数名或关键词。 | `query`*, `limit` | 是 |
| `nx_query` | 通用只读精确查询：expressions 表达式、attributes 属性、assembly 装配树、bom 按原型和引用集汇总的出现次数、diagnostics 特征失败诊断、layers 图层、dependencies 特征与表达式直接依赖。全部返回 JSON 原生类型；offset/limit 分页，fields 白名单字段投影，name_contains 不区分大小写过滤。坐标采用工作部件单位；装配 position/orientation 为工作装配绝对变换，嵌套组件已包含祖先变换。不会自动加载组件、更新或保存模型。示例 {kind:'expressions',fields:['tag','name','value'],limit:50}；反例：不能把 fields 当代码执行。BOM occurrences 是结构出现次数，不冒充 Teamcenter/物料实数数量。 示例（占位 tag 必须替换）：{"kind":"expressions","fields":["tag","name","value"],"limit":20}。反例：fields 不是可执行表达式。 | `kind`*, `offset`, `limit`, `fields`, `name_contains`, `object_tags`, `root_tag`, `max_depth`, `include_suppressed`, `leaf_only`, `only_failed`, `include_empty`, `direction`, `wait` | 是 |
| `nx_batch` | 兼容名保留但服务端已禁用批量模型写入。请在交互 NX 主线程中一次执行一个可观察步骤，读回结果后再继续。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 示例（占位 tag 必须替换）：{"steps":[{"tool":"nx_block","arguments":{"x":0,"y":0,"z":0,"l":10,"w":20,"h":30}}]}。反例：服务端已禁用批量模型写入，改为前台逐步执行并读回。 | `steps`*, `name` | 否 |
| `nx_undo` | 撤销当前 NX 会话中最近的可见模型操作；默认撤销最近 1 个 UndoMark，可用 mark_id 指定工具返回的撤销点。先核对撤销范围；无法撤销磁盘保存或导出。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 示例（占位 tag 必须替换）：{"steps":1}。反例：不能用模型Undo恢复磁盘覆盖。 | `steps`, `mark_id` | 否 |
| `nx_job` | 后台任务仅允许只读工具。submit 提交只读调用并返回 job_id；status/result/list 查询持久化状态与进度；cancel 取消排队任务或请求停止。模型写入由服务端拒绝。支持 MCP notifications/progress，客户端提交 _meta.progressToken。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 示例（占位 tag 必须替换）：{"action":"submit","tool":"nx_query","arguments":{"kind":"diagnostics"}}。反例：后台仅允许只读查询，模型写入会被服务端拒绝。 | `action`, `tool`, `arguments`, `job_id`, `limit` | 否 |
| `nx_doctor` | 只读自检：NX 桥响应、安装路径、DLL/查询索引/用户扩展、工具注解与参数说明覆盖率，以及 JSONL 日志目录。返回分项状态和修复提示；不修改模型。deep=true 运行 SQLite quick_check。 示例（占位 tag 必须替换）：{"deep":false}。反例：healthy不代表用户模型已完成质量验收。 | `deep` | 是 |
| `nx_extension` | 用户工具热插拔管理。list 查看加载情况，reload 重新扫描任意数量 JSON 清单，template 生成中文只读模板。清单仅声明工具，不在加载时执行 Python；调用工具进入受控 prepare，仍需用户确认后 execute。 示例（占位 tag 必须替换）：{"action":"template","name":"nx_user_model_stats"}。反例：不能覆盖内置规范工具名；加载清单不会直接执行代码。 | `action`, `name` | 否 |
| `nx_skill_search` | 写代码前先查 skill 库。按中文意图检索已验证的 skill/扩展工具；命中 verified skill 时返回模板路径和参数约定，直接走参数化调用。未命中才允许走 nx_api_search/member → 最小代码 → prepare/execute 路径。 | `intent`*, `status`, `limit` | 是 |
| `nx_skill_status` | 查询一个 skill 的状态、版本、哈希、前置/后置条件、金样例列表。 | `name`* | 是 |
| `nx_skill_accept` | 对 draft skill 运行离线结构检查。实机验收遵循逐步审批、执行和读回流程。offline=true 校验清单和输入结构，验证状态保持 draft。verified 需要独立的实机验收证据。 | `name`*, `offline`, `idempotency_runs` | 是 |
| `nx_skill_promote` | 把通过验收门的 skill 状态从 draft/failed 提升到 verified，并固化脚本哈希。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `name`*, `gate_run_id`* | 否 |
| `nx_skill_deprecate` | 将 skill 标记为 deprecated，从检索结果中隐藏但保留历史记录。 长度默认工作部件单位，角度为度；先核对输入和 tag，失败查看 error.hint。 | `name`*, `reason` | 否 |
| `nx_step` | 逐步建模回执。status 查看最近步骤；读回并向用户汇报后，用 ack 和 step_id 确认该步。下一写步在确认前被拒绝。窗口可被其他应用遮挡。 | `action`, `step_id`, `state_revision` | 是 |
| `nx_tools_load` | 按需加载工具域组（L0 管理工具）。group=域组名，列出可用组；任意时刻可见工具 ≤ L0+所有加载组合计 20 个。可用组：毛坯/草图/扫掠/细节/阵列/曲线/片体/工艺/分析/枚举/精修/部件/出图。 | `group` | 是 |
| `nx_tools_unload` | 卸载已加载的工具域组以释放 schema 空间。group=域组名；不填列出已加载组；all=true 清空所有已加载组。 | `group`, `all` | 是 |

## 兼容别名

别名仍可调用，tools/list 只暴露规范名，减少重复选择。

| 旧名 | 规范名 |
|---|---|
| `nx_iset` | `nx_iset_linear` |
| `nx_boolean_unite` | `nx_unite` |
| `nx_boolean_subtract` | `nx_subtract` |
| `nx_mirror_body` | `nx_process_mirror_body` |

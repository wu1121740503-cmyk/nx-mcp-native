"""工具级中文参数语义，避免同名 limit/name/dx 在不同操作中被误释。

仅修改公开说明，不改变参数的类型、必填性、默认值或执行逻辑。
旧接口的已知兼容忽略字段明确标注；精细入口升级后可覆盖其对应说明。
"""
from __future__ import annotations

import copy
import json


COMMON = {
    "body": "当前工作部件中的实体/片体 tag 或唯一名称；先调用 nx_bodies 获取，不能填面/边 tag。",
    "bodies": "参与操作的体 tag/唯一名称集合；各体须属于当前工作部件。",
    "curve": "当前工作部件中曲线对象的真实 tag 或唯一名称；先读取对象再引用。",
    "curves": "输入曲线 tag/名称，按顺序以逗号分隔；必须满足工具要求的相连、闭合及共面条件。",
    "sketch": "已有参数化草图对象的真实 tag 或唯一名称；不得填草图内单条几何的 tag。",
    "face": "输入面的真实 tag 或唯一名称；从 nx_faces 读取，不得把体 tag 当面 tag。",
    "edge": "输入边的真实 tag 或唯一名称；从 nx_edges 读取，不得把体/面 tag 当边 tag。",
    "edges": "真实边 tag 集合；先 nx_edges 读取。传入格式遵从本参数 schema 的 string/array 类型。",
    "faces": "真实面 tag 集合；先 nx_faces 读取。传入格式遵从本参数 schema 的 string/array 类型。",
    "target": "被修改的目标体或目标几何 tag/唯一名称，须与该工具要求的对象类型一致。",
    "targets": "被修改的目标体 tag/名称，逗号分隔；工具面与目标体分开传入。",
    "section": "截面曲线的真实 tag 或唯一名称；生成实体时截面应为闭合轮廓。",
    "guide": "引导曲线的真实 tag 或唯一名称；检查其与截面的起点及相交关系。",
    "tolerance": "建模距离容差，当前工作部件长度单位；应与零件精度一致，不能随意放大以掩盖间隙。",
    "tol": "建模/偏差判定容差，当前工作部件长度单位；具体用途见工具说明。",
    "radius": "几何半径，当前工作部件长度单位；必须为正并满足相邻几何空间。",
    "retain_target": "是否保留运算前的目标体副本；false 时允许运算消耗目标。",
    "retain_targets": "是否保留运算前的目标片体/实体副本。",
    "retain_tools": "是否保留参与布尔/缝合的工具体副本。",
    "retain_tool": "是否保留用于分割的工具片体或平面对象。",
    "copy_original": "是否先复制原始片体并在副本上创建结果。",
    "surface_shape": "延伸曲面形状：curvature 保持曲率趋势，tangent 按切向延伸，mirror 使用镜像形状。",
    "body_preference": "输出体类型偏好：sheet 为片体，solid 为实体；实体需要闭合且有效的输入。",
    "position_tolerance": "截面/引导曲线的位置连接容差，当前工作部件长度单位。",
    "intersection_tolerance": "主曲线和交叉曲线交点的允许距离，当前工作部件长度单位。",
    "run_id": "先前受控代码/操作记录执行返回的 run_id；用于查询原执行，不能自行生成。",
    "output_limit": "最多返回的 stdout/stderr 字符数；超过部分通过结果分页查询。",
    "member_offset": "类成员列表从第几条开始，零起始；不是文档搜索结果页号。",
    "member_limit": "本次类查询最多附带的成员签名条数，与匹配类数量 limit 分开控制。",
    "owner": "限定成员所属类/命名空间，如 NXOpen.Features.EdgeBlendBuilder；与 name 联合检索。",
    "query": "本地检索词，可用精确 API 名、类名、函数名或中文工艺问题；先精确再扩展。",
    "samples": "几何数值采样数量；更多样本增加耗时，采样结果不等于对连续几何的严格证明。",
    "samples_u": "每个面 U 方向的采样数；与 samples_v 共同决定拔模检查网格密度。",
    "samples_v": "每个面 V 方向的采样数；与 samples_u 共同决定拔模检查网格密度。",
    "face_offset": "面结果分页起始索引，零起始；不是几何偏置距离。",
    "face_limit": "本页最多返回的面级分析记录数。",
    "boundary_offset": "自由边界环分页起始索引，零起始。",
    "boundary_limit": "最多返回的自由边界环数量；与 edge_limit 的乘积不得超过工具说明限制。",
    "edge_offset": "每条边界环内的边分页起始索引，零起始。",
    "edge_limit": "每条边界环最多返回的边记录数。",
    "check_intersections": "是否检查体内的面面相交；结构/一致性检查失败时不会继续该步骤。",
    "max_faults": "每类几何错误最多返回多少条明细；总错误计数仍单独返回。",
    "reverse_normals": "反转分析时采用的面法向，仅影响拔模判定符号，不改变模型几何。",
    "x_factor": "沿全局 X 轴的缩放系数，无量纲；仅 general 缩放模式使用。",
    "y_factor": "沿全局 Y 轴的缩放系数，无量纲；仅 general 缩放模式使用。",
    "z_factor": "沿全局 Z 轴的缩放系数，无量纲；仅 general 缩放模式使用。",
    "axis_factor": "沿指定缩放轴方向的缩放系数，无量纲；仅 axisymmetric 模式使用。",
    "other_factor": "垂直指定缩放轴方向的缩放系数，无量纲；仅 axisymmetric 模式使用。",
    "associative": "是否创建与原体关联的镜像特征；false 时生成非关联结果。",
    "delete_source": "是否删除/替换源体；该选项影响源体保留，执行前确认。",
    "check_tangency": "是否对缝合边界检查相切条件；不能替代最终体完整性检查。",
    "multiple_sheets": "是否允许生成多个彼此不连通的片体；false 时要求符合单一结果的连接条件。",
    "optimize_faces": "缝合后是否尝试优化/合并兼容面；可能改变结果面的数量和 tag。",
    "allow_target_edges": "是否允许将目标片体自身的边选作修剪边界。",
    "extend_boundary": "是否在修剪计算中延伸边界曲线以获得交线。",
    "imprint_both_sides": "是否将修剪边界压印到两侧区域；影响结果面的分割。",
    "exact_geometry": "修剪投影是否优先采用精确几何。",
    "keep_region": "true 保留 region_point 指定区域；false 保留该区域之外。",
    "allow_self_intersection": "是否允许截面/输出的自相交选项；默认禁止，开启后仍须进行体检查。",
    "angle_tol": "截面连接/方向判断的角度容差，单位度。",
    "combine": "是否将延伸结果与原有片体组合。",
    "reverse_target": "反转目标片体的修剪/延伸方向。",
    "reverse_tool": "反转工具片体参与限界的方向。",
    "retain_arrow_side": "是否保留 NX 箭头所指一侧的修剪区域。",
}

BY_TOOL = {}


def add(names, values):
    for name in names.split():
        BY_TOOL.setdefault(name, {}).update(values)


add("nx_block", {"l": "沿 X 方向的长度，当前工作部件长度单位，必须为正。", "w": "沿 Y 方向的宽度，当前工作部件长度单位，必须为正。", "h": "沿 Z 方向的高度，当前工作部件长度单位，必须为正。"})
add("nx_cyl", {"dia": "圆柱外直径，当前工作部件长度单位，必须为正。", "len": "从轴线起点沿 dx/dy/dz 的圆柱长度，当前工作部件长度单位，必须为正。"})
add("nx_ring", {"dia": "圆环柱体外直径，当前工作部件长度单位。", "inner": "圆环柱体内直径，必须大于零且小于外直径 dia。", "w": "沿圆环轴线的厚度，当前工作部件长度单位。"})
add("nx_torus", {"cx": "圆环体绕 +Y 轴旋转时的轴心 X 坐标，当前工作部件长度单位。", "cz": "圆环体旋转轴的 Z 坐标，当前工作部件长度单位。", "R": "圆环中心线到旋转轴的主半径，当前工作部件长度单位；应大于管半径。", "dia": "圆管截面直径，当前工作部件长度单位；不是圆环整体外直径。", "y": "圆管截面中心的 Y 坐标，当前工作部件长度单位。"})
add("nx_del", {"name": "要删除的已有特征名；不是新建结果名。先 nx_features 核实依赖。"})
add("nx_open", {"path": "要打开的现有 .prt 文件绝对路径；会切换当前工作/显示部件。"})
add("nx_new_part", {"path": "新 .prt 文件的绝对路径；从已配置 mm 模板复制，不得覆盖已有文件。"})
add("nx_spline", {"pts": "按顺序给出通过点，格式 x,y,z;x,y,z;...；坐标为当前工作部件长度单位。", "deg": "拟合样条的次数（degree，非角度），通常为 3；点数须满足次数要求。"})
add("nx_sketch nx_process_sketch_create", {"xx": "草图局部 X 轴在绝对坐标系中的 X 分量，无量纲。", "xy": "草图局部 X 轴的 Y 分量，无量纲。", "xz": "草图局部 X 轴的 Z 分量，无量纲；须与法向不平行。"})
add("nx_offcurve nx_offsetsheet", {"dist": "沿曲线/片体法向的偏置距离，当前工作部件长度单位；符号影响偏置侧。"})
add("nx_bridge nx_bridge_curve_g2", {"c1": "第一条输入曲线真实 tag/名称；先检查其端点与延伸方向。", "c2": "第二条输入曲线真实 tag/名称；先检查其与第一曲线的间隙。"})
add("nx_trimcurve", {"bound": "作为修剪边界的曲线真实 tag/名称。", "x": "提示保留区域的空间点 X 坐标，当前工作部件长度单位。", "y": "提示点 Y 坐标，当前工作部件长度单位。", "z": "提示点 Z 坐标，当前工作部件长度单位。", "ext": "修剪时是否允许延伸输入曲线；0 禁止，非零允许。"})
add("nx_curvelength", {"len": "旧版兼容字段；当前 CurveLength 只查询现有曲线长度，此值不用于编辑。", "method": "旧版兼容字段；当前只读长度查询不使用此字段。", "loc": "旧版兼容字段；当前只读长度查询不使用此字段。", "shape": "旧版兼容字段；当前只读长度查询不使用此字段。"})
add("nx_profile", {"y0": "轮廓所在 XZ 平面的 Y 坐标，当前工作部件长度单位。", "t": "沿 +Y 方向拉伸的长度，当前工作部件长度单位。", "pts": "XZ 截面顶点串，格式 x,z;x,z;...；输入轮廓应闭合且不自交。"})
add("nx_revolve", {"cx": "旋转轴（沿 +Y）的 X 坐标，当前工作部件长度单位。", "cz": "旋转轴的 Z 坐标，当前工作部件长度单位。", "profile": "绕 +Y 轴的半径/轴向截面，格式 r,y;r,y;...；r 为到轴的半径，不是绝对 X。"})
add("nx_hole", {"dia": "孔直径，当前工作部件长度单位。", "depth": "从孔定位点沿孔轴的深度，当前工作部件长度单位。", "angle": "孔底尖角，单位度；不能用此参数冒充埋头孔锥角。"})
add("nx_sweep nx_grid", {"solid": "0 创建片体，非零尝试创建实体；实体需要闭合截面。"})
add("nx_chamfer", {"o1": "倒角第一侧偏置距离，当前工作部件长度单位。", "o2": "倒角第二侧偏置距离，当前工作部件长度单位；非对称倒角须核对两侧方向。", "sub": "旧 UF 倒角类型编号；调用前 nx_uf_doc 查询当前 UF_MODL_create_chamfer 的定义，勿凭数字猜类型。"})
add("nx_trimbody", {"tool": "限界用工具片体/平面的真实 tag 或名称。", "keep": "旧 UF 修剪保留侧选择值；执行前核对限界方向，复杂侧向选择优先用 nx_trim_body_ex。"})
add("nx_shell", {"t": "抽壳壁厚，当前工作部件长度单位；正负方向按面法向定义。", "face": "要移除的开口面 tag/名称；不是抽壳体 tag。"})
add("nx_offsetface", {"offset": "面沿法向偏置的有符号距离，当前工作部件长度单位；不是分页偏移。", "faceidx": "兼容旧体选面方式的索引；直接传真实面 tag 时不用依赖不稳定索引。"})
add("nx_draft", {"ref": "固定参考平面/参考面 tag 或名称。", "faceidx": "兼容旧体选面方式的索引；优先使用真实面 tag。", "x": "拔模参考原点 X 坐标，当前工作部件长度单位。", "y": "拔模参考原点 Y 坐标，当前工作部件长度单位。", "z": "拔模参考原点 Z 坐标，当前工作部件长度单位。", "angle": "拔模角，单位度；正负值需结合脱模方向和面法向核对。"})
add("nx_mirrorfeat", {"srcs": "要镜像的已有特征 tag/唯一名称，逗号分隔；不能填新结果名称。"})
add("nx_iset_linear", {"names": "参与复制的源体/单体特征名称，逗号分隔；先确认当前实现对多输入的支持。", "nx": "X 方向总实例数，包含原始实例。", "ny": "Y 方向总行数，包含原始行。", "dx": "X 方向复制步距，当前工作部件长度单位；不是方向分量。", "dy": "Y 方向复制步距，当前工作部件长度单位；不是方向分量。"})
add("nx_array", {"n": "总实例数，包含原始体；实际新增 n-1 个副本。", "offset": "沿 dx/dy/dz 方向的相邻实例距离，当前工作部件长度单位；不是分页索引。"})
add("nx_compare", {"a": "用于比较包围盒尺寸的第一个体 tag/名称。", "b": "用于比较包围盒尺寸的第二个体 tag/名称；比较结果不是严格实体几何等价。"})
add("nx_grid", {"sections": "按放样顺序给出至少两组截面曲线 tag/名称；多曲线截面按工具说明分组。", "spine": "兼容保留的脊线字段；当前 ThruCurves 处理器未读取，不能依赖其约束放样。", "deg": "兼容保留的次数字段；当前 ThruCurves 处理器未读取，不保证按此次数建面。"})
add("nx_bridgesurf", {"f1": "第一侧输入边或面 tag/名称；优先传边以明确连接边界。", "f2": "第二侧输入边或面 tag/名称；核对两侧走向。", "cont": "连续性兼容字段；先查当前处理器实际支持，复杂 G1/G2 条件优先用受控 Builder。"})
add("nx_patch", {"target": "待补片的目标体或目标片体 tag/名称。", "tool": "用于替换/补片的工具片体 tag/名称。", "reverse": "0 使用默认补片方向，非零反转工具方向。"})
add("nx_sew", {"a": "参与缝合的第一个片体 tag/名称。", "b": "参与缝合的第二个片体 tag/名称；精确多片体缝合优先 nx_sew_ex。"})
add("nx_thicken", {"sheet": "要加厚的片体 tag/名称，不是图纸名称。", "t1": "沿第一法向侧的偏置距离，当前工作部件长度单位。", "t2": "沿第二侧的偏置距离，当前工作部件长度单位；核对两侧符号。"})
add("nx_facejoin", {"faceidx": "兼容旧面索引；当前 FaceJoin 以删除/修补选中面实现，不是任意两面直接合并。", "faceidx2": "旧版兼容字段；当前处理器未读取第二面索引。", "opt": "旧版兼容字段；当前处理器未读取此选项。"})
add("nx_trimextend", {"faceidx": "旧版兼容字段；优先直接传目标片体/面 tag。", "toolidx": "旧版兼容字段；优先直接传限界工具 tag。", "tool": "延伸/修剪的限界面或片体 tag/名称。", "extend": "非零允许延伸至工具，0 按已有范围执行修剪。", "keep": "旧版兼容保留侧字段；当前处理器未读取，复杂选侧请用 nx_trim_extend_ex。"})
add("nx_flatpattern", {"faceidx": "旧版兼容固定面索引；正式展开入口优先真实固定面 tag，不应猜索引。"})
add("nx_onestep", {"thick": "一步式成形使用的板厚，当前工作部件长度单位；按实际材料厚度填写。", "process": "成形工艺类型的 NX 枚举编号；先 nx_api_member / nx_uf_doc 核对对应版本枚举。", "surface": "成形参考面类别，按工具支持的 middle/inner/outer 等值选择并核对厚度方向。", "object": "分析对象类别的 NX 枚举编号，执行前查签名与枚举。", "fixbase": "是否自动以基面作为固定区域；0/非零按当前工具处理，复杂固定区域应选真实面/边。"})
add("nx_extract_all", {"all": "0 通过法向与点包含测试筛选外表面，非零抽取全部面；筛选结果须检查。"})
add("nx_extract_chain", {"mode": "NX 抽面模式编号，传入 ExtractFaces；按当前 NX API 定义选择。", "angle": "相切链选择的角度容差，单位度。"})
add("nx_showoutline", {"layer": "轮廓移动到的 NX 图层编号，1..256；会修改对象图层。", "color": "轮廓显示使用的 NX 调色板索引；不是 RGB 或十六进制颜色。", "width": "NX 线宽枚举编号；不是实际模型长度。"})
add("nx_showprofile", {"feature": "一步式成形特征的真实 tag；省略时查找最后一个一步式特征。"})
add("nx_import_step", {"path": "现有 STEP 文件绝对路径。", "newpart": "是否将 STEP 导入到新部件；按工具支持的 0/1 值填写。"})
add("nx_density", {"rho": "材料密度，g/cm3；例如钢材常见约 7.85，但实际取值须由材料规格确认。"})
add("nx_move", {"names": "待移动/复制的体或单体特征名，逗号分隔。", "mode": "move 移动原体，copy 保留原体并创建变换副本。", "axis": "旋转轴全局轴名 x/y/z；angle 非零时采用旋转并忽略平移分量。", "angle": "绕全局指定轴的旋转角，单位度；非零时该旧工具仅执行旋转。"})
add("nx_extrude", {"names": "旧入口使用首个片体/特征/曲线 tag 或名称；复杂多段截面优先参数化拉伸或受控 Builder。", "dir": "拉伸全局轴名 x/y/z；任意向量方向请用 nx_process_extrude_direction。", "start": "沿拉伸方向的起始距离，当前工作部件长度单位。", "length": "拉伸终止长度参数，当前工作部件长度单位；核对其与 start 的组合。", "taper": "拉伸拔模角，单位度。", "sign": "旧 UF 布尔符号编号；先查 UF 定义，新流程优先 operation 字符串枚举。"})
add("nx_iset_circular", {"names": "环形复制的源体或单体特征名称，逗号分隔。", "num": "环形总实例数，包含源体。", "angle": "相邻实例的旋转步进角，单位度；不是总包角。", "axis": "旋转轴方向 x/y/z；轴经过 px/py/pz。"})
add("nx_offsetsheet", {"sheet": "要偏置的片体真实 tag/名称。", "reverse": "0 按原片体法向偏置，非零反转方向。"})
add("nx_drawing", {"width": "图纸宽度，图纸采用的长度单位。", "height": "图纸高度，图纸采用的长度单位。", "scnum": "图纸比例分子，与 scden 共同表示比例。", "scden": "图纸比例分母，必须非零。", "first": "第一角法/第三角法投影选择标志，执行前核对本工具使用的 0/1 约定。"})
add("nx_baseview", {"sheet": "已存在的图纸 sheet 名称，不是三维片体。", "x": "视图中心在图纸上的 X 坐标，图纸长度单位。", "y": "视图中心在图纸上的 Y 坐标，图纸长度单位。", "scale": "基础视图显示比例，无量纲。"})
add("nx_viewproj", {"base": "已存在的基础视图名称/tag；不是模型体。", "x": "投影视图中心在图纸上的 X 坐标。", "y": "投影视图中心在图纸上的 Y 坐标。", "dir": "相对基础视图的投影方向，按本工具支持的方向字符串填写。"})
add("nx_centerview", {"view": "要居中的制图视图名称/tag。"})
add("nx_export_dwg", {"input": "输入 NX .prt 的绝对路径。", "output": "DWG/DXF 导出文件绝对路径；先确认保存目标。", "names": "要导出的图纸名称列表，按工具说明分隔。", "fmt": "输出格式 dwg 或 dxf。"})
add("nx_curvature_comb", {"comb": "非零创建曲率梳显示几何，0 仅做数值采样；开启显示会改变模型对象。", "scale": "曲率梳显示长度放大比例；0 时由工具自动确定。"})
add("nx_zebra", {"lines": "斑马线显示线数/模式参数；按 NX 当前接口允许值设置。", "thickness": "斑马线显示条纹粗细枚举，非模型壁厚。", "orientation": "斑马线方向枚举编号，非模型旋转角。"})
add("nx_continuity_check", {"face1": "共享边第一侧面 tag；省略时由边的相邻面推断。", "face2": "共享边第二侧面 tag；用于与第一侧比较 G0/G1/G2 连续性。"})
add("nx_deviation", {"tfaces": "目标面 tag 列表，逗号分隔；与 target 目标体共同限定采样范围。", "ref": "参考体/片体 tag，用于计算目标采样点到参考对象的距离。"})
add("nx_smooth_pole", {"factor": "光顺强度参数，按 NX 光顺 Builder 的百分等级使用；不是缩放比例。", "percent": "光顺影响百分比，按本工具约束范围填写。", "poles": "待编辑极点索引集合；省略时按当前处理器默认范围光顺。"})
add("nx_fit_surface", {"ncurves": "从输入面提取并拟合的等参线数量。", "deg": "拟合曲线次数，不是角度；生成曲线并不等于已构造新曲面。", "dir": "等参线方向 u 或 v。"})
add("nx_bridge_curve_g2 nx_match_edge", {"cont": "连续性阶次：0 为位置 G0，1 为切向 G1，2 为曲率 G2；以当前 Builder 支持范围为准。"})
add("nx_blend_variable", {"pts": "旧变半径入口的控制点列，格式 沿边百分比,半径;...；位置0..100，半径用当前部件长度单位。新版 nx_blend.variable_points 的 t 则是0..1，不可混用。"})
add("nx_offset_curve_variable", {"pts": "沿曲线的变距控制点列，格式 沿曲线百分比,偏置距离;...；位置0..100，偏距为当前部件长度单位。"})
add("nx_face_min_radius", {"limit": "筛选小于该曲率半径的面，当前工作部件长度单位；0 表示不按半径阈值过滤，不是分页条数。"})
add("nx_section_deviation", {"ref": "用于对比的参考曲线或参考体 tag/名称；按当前处理器支持类型选择。"})
add("nx_extract_sheet", {"all": "非零抽取指定体的全部面；0 使用 face 指定的单面。"})
add("nx_process_revolve", {"start": "旋转起始角，单位度。", "end": "旋转终止角，单位度；与 start 的差决定旋转包角。", "operation": "create 新建实体，unite 求和，subtract 求差，intersect 相交；布尔操作需 target。"})
add("nx_process_extrude_direction", {"start": "沿拉伸向量的起始距离，当前工作部件长度单位。", "end": "沿拉伸向量的终止距离，当前工作部件长度单位；不是额外增量。", "taper": "拉伸拔模角，单位度。", "operation": "create 新建体，unite 求和，subtract 求差，intersect 相交；后三者需 target。"})
add("nx_process_mirror_feature", {"nx": "镜像平面法向 X 分量，无量纲。", "ny": "镜像平面法向 Y 分量，无量纲。", "nz": "镜像平面法向 Z 分量，向量不得为零。"})
add("nx_process_remove_parameters", {"objects": "要移除参数的体/特征/曲线真实 tag，逗号分隔；将丢失相关特征参数关联。"})
add("nx_process_scale_body", {"type": "缩放模式：uniform 等比，axisymmetric 轴对称，general 三轴独立。", "factor": "uniform 模式的整体缩放比例，无量纲，必须大于零。"})
add("nx_process_pattern_feature nx_process_pattern_body", {"type": "阵列类型：linear 线性/矩形阵列，circular 环形阵列。", "count_x": "线性阵列 X 方向总实例数，包含源实例。", "count_y": "线性阵列 Y 方向总行数，包含源行。", "pitch_x": "线性阵列 X 方向相邻实例步距，当前工作部件长度单位。", "pitch_y": "线性阵列 Y 方向相邻行步距，当前工作部件长度单位。", "count": "环形阵列总实例数，包含源实例。", "angle": "环形阵列总分布角，单位度；当前处理器以 angle/count 作为相邻实例步进。"})
add("nx_process_sketch_geometry", {"kind": "草图局部几何种类：line、circle、arc、rectangle，按 schema 的实际枚举选择。", "cx": "圆/圆弧中心的草图局部 X 坐标，当前工作部件长度单位。", "cy": "圆/圆弧中心的草图局部 Y 坐标，当前工作部件长度单位。", "start": "圆弧局部起始角，单位弧度；该参数直接传 NX Curves.CreateArc，不是度。", "end": "圆弧局部终止角，单位弧度；整圆为2π，此参数例外于大多数特征的角度单位度。", "width": "矩形沿草图局部 X 方向的宽度，当前工作部件长度单位。", "height": "矩形沿草图局部 Y 方向的高度，当前工作部件长度单位。", "infer": "是否根据几何位置推断自动约束；仍须检查约束和剩余自由度。"})
add("nx_process_sketch_constraint nx_process_sketch_dimension", {"a": "第一草图几何对象的真实 tag；必须属于 sketch 指定的草图。", "b": "第二草图几何对象的真实 tag；单对象约束/尺寸可省略。", "a_point": "第一几何上参与约束的点位枚举，如 start/end/center/none，按 schema 选择。", "b_point": "第二几何上参与约束的点位枚举，与几何类型兼容。"})
add("nx_process_sketch_constraint", {"type": "几何约束类型，按枚举选择重合、水平、垂直、平行、相切、同心、固定等；输入对象数量须匹配。"})
add("nx_process_sketch_dimension", {"type": "草图驱动尺寸类型：长度/水平/竖直/半径/直径/角度，按 schema 枚举选择。", "value": "驱动尺寸数值；线性尺寸为当前部件长度单位，角度尺寸为度。", "at_x": "尺寸标注摆放点的绝对 X 坐标，当前工作部件长度单位。", "at_y": "尺寸标注摆放点的绝对 Y 坐标。", "at_z": "尺寸标注摆放点的绝对 Z 坐标。"})
add("nx_process_feature_expressions", {"action": "list 读取与特征相关表达式；set 修改 expression 指定表达式的右侧公式。"})
add("nx_trim_sheet_ex", {"sheet": "被修剪片体的真实 tag 或唯一名称。", "boundaries": "修剪边界曲线/边的真实 tag，逗号分隔。", "projection": "边界投影方式：face_normal 沿面法向，curve_normal 沿曲线法向，vector 沿 direction。"})
add("nx_trimsheet", {"sheet": "被修剪的三维片体 tag/名称，不是制图 sheet。"})
add("nx_trim_body_ex", {"reverse": "反转限界工具的保留侧；执行前核对工具平面法向与预期保留体积。"})
add("nx_trim_extend_ex", {"operation": "until 延伸/修剪到限界对象，corner 生成角部连接。", "output": "结果输出到 original 原片体、new_face 新面或 new_sheet 新片体。"})
add("nx_extend_sheet_ex", {"limit": "延伸终止模式：distance 按距离延伸，selected 延伸到 limit_tools；不是分页条数。", "distance": "distance 模式的延伸距离，当前工作部件长度单位。", "limit_tools": "selected 模式的限界工具面/片体 tag，逗号分隔。", "side_shape": "侧边形状：automatic 自动、tangent 相切、orthogonal 正交。", "output": "original 修改原片体，new_face 创建新面，new_sheet 创建独立片体。", "reverse": "是否反转所选边的延伸方向。"})
add("nx_sew_ex", {"preference": "solid 优先形成封闭实体，sheet 保持片体；最终能否成实体由边界闭合决定。"})
add("nx_studio_surface", {"transition": "截面之间的过渡约束：末端/全部截面法向、三次、线性与混合或无端约束，按枚举选择。"})
add("nx_curve_mesh", {"construction": "网格构建方法：normal 标准，simple 简单，spline_points 依据样条点；按输入曲线条件选择。"})
add("nx_journal_record", {"file": "新操作记录文件的绝对路径，文件必须不存在；NX 按语言补扩展名。", "language": "操作记录录制语言；会设置当前会话录制语言，不改变通用执行仅支持 Python 的约束。"})
add("nx_journal_pause", {"paused": "true 暂停录制，false 恢复录制。", "block_styler": "是否同时切换 Block Styler 调用的录制暂停状态。"})
add("nx_journal_insert", {"text": "要插入正在录制记录的多行文本，保留真实换行。", "kind": "comment 插入注释；code 插入在未来回放时执行的代码，不是立即执行。"})
add("nx_run_journal nx_journal_execute", {"action": "prepare 固化代码与目标计划，execute 消费用户确认执行，result 查执行终态，audit 查审计事件。", "permission": "readonly 成功后撤销，write 成功保留建模，save 允许经批准的保存；静态审查可能要求提高等级。", "style": "auto 自动判断，body 以函数体运行并支持顶层 return，script 按完整脚本运行。", "entry_point": "script 模式的全局函数名；该函数接收一个 JSON args 参数。", "part": "目标已保存 .prt 绝对路径；会话内执行须匹配当前工作部件，dry_run 用于复制源。", "timeout": "执行截止时间，单位秒；Python 可中断，原生 NX 调用需返回后才处理超时。", "dry_run": "是否在独立 NX 进程的已保存磁盘副本试跑；不包含未保存改动，不直接修改现场部件。", "name": "本次执行计划的可读名称，写入审计；不是 NX 特征名称。"})
add("nx_journal_result", {"offset": "stdout/stderr 输出的字符起始偏移，零起始；不是执行历史记录索引。"})
add("nx_api_search nx_api_member", {"language": "检索语言过滤：python、cpp、uf 或 all；返回索引中的已知签名，不保证跨版本相同。"})
add("nx_api_member", {"name": "要查的类或成员名，如 NXOpen.Features.EdgeBlendBuilder；不是要创建的特征名称。", "limit": "最多匹配的类/成员文档数量；类内成员分页另用 member_offset/member_limit。"})
add("nx_batch", {"steps": "有序事务步骤数组，每步包含 tool 与 arguments；只允许同一部件的可撤销写操作，禁止保存、导出、开关件和嵌套批次。", "name": "事务 UndoMark 与审计记录使用的名称。"})
add("nx_undo", {"steps": "向后撤销的可见操作步数；与 mark_id 二选一，撤销后重新读取 tag。", "mark_id": "之前工具返回的 NX UndoMark ID；不要猜测或跨会话使用。"})
add("nx_job", {"action": "submit 提交后台任务，status 查状态，result 查终态，list 列任务，cancel 请求取消；运行中的原生调用不能强制中断。", "tool": "submit 时运行的规范工具名；权限与确认规则与同步调用相同。", "arguments": "传给该工具的 JSON 对象，必须符合目标工具实时 inputSchema。", "job_id": "submit 返回的持久任务 ID，status/result/cancel 使用。"})
add("nx_doctor", {"deep": "false 检查配置、桥、DLL、数据库和扩展目录及注册表覆盖率；true 额外执行 SQLite quick_check，耗时随索引大小增长。"})
add("nx_extension", {"action": "list 查看用户工具与加载错误，reload 重新扫描定义并通知客户端，template 创建中文示例文件。", "name": "template 操作生成的用户工具名称，需符合 nx_user_ 命名规则且不与现有工具冲突。"})

for axis in "xyz":
    COMMON[axis + "1"] = "第一端点的 " + axis.upper() + " 坐标，当前工作部件长度单位。"
    COMMON[axis + "2"] = "第二端点的 " + axis.upper() + " 坐标，当前工作部件长度单位。"
    COMMON["dir" + axis] = "操作方向向量的 " + axis.upper() + " 分量，无量纲；三分量不得同时为零。"
    COMMON["axis_" + axis] = "旋转/缩放轴方向向量的 " + axis.upper() + " 分量，无量纲。"
    COMMON["center_" + axis] = "环形阵列轴心点的 " + axis.upper() + " 坐标，当前工作部件长度单位。"
    COMMON["point_" + axis] = "缩放固定中心的 " + axis.upper() + " 坐标，当前工作部件长度单位。"
    COMMON["plane_" + axis] = "镜像平面上基准点的 " + axis.upper() + " 坐标，当前工作部件长度单位。"
    COMMON["normal_" + axis] = "自定义镜像平面的法向 " + axis.upper() + " 分量，无量纲。"
    for direction in "xy":
        COMMON[direction + "_dir_" + axis] = "线性阵列 " + direction.upper() + " 方向向量的 " + axis.upper() + " 分量，无量纲。"
    for name in ("nx_mirror", "nx_mirrorfeat", "nx_iset_circular", "nx_process_revolve", "nx_process_mirror_feature"):
        add(name, {"p" + axis: "镜像平面/旋转轴基准点的 " + axis.upper() + " 坐标，当前工作部件长度单位。"})
    for name in ("nx_cyl", "nx_ring", "nx_project", "nx_hole", "nx_draft", "nx_mirror", "nx_mirrorfeat", "nx_array", "nx_trimsheet"):
        add(name, {"d" + axis: "方向向量的 " + axis.upper() + " 分量，无量纲；与另两分量组成非零向量。"})
    add("nx_move", {"d" + axis: "平移位移的 " + axis.upper() + " 分量，当前工作部件长度单位；angle 非零时旧工具忽略平移。"})
    for name in ("nx_process_sketch_create",):
        add(name, {"n" + axis: "草图平面法向的 " + axis.upper() + " 分量，无量纲；不得与草图 X 轴平行。"})
    for endpoint in (1, 2):
        if axis != "z":
            add("nx_process_sketch_geometry", {axis + str(endpoint): "第" + str(endpoint) + "个点的草图局部 " + axis.upper() + " 坐标，当前工作部件长度单位。"})

for index in range(9):
    vector, component = divmod(index, 3)
    add("nx_wcsorient", {"m" + str(index): "WCS 姿态行优先 3×3 矩阵的第" + str(vector + 1) + "行第" + str(component + 1) + "列；三行为 X/Y/Z 轴单位方向，需正交右手。"})

TOOL_HELP = {
    "nx_curvelength": "查询一条现有曲线的当前弧长，返回部件长度单位；旧版 len/method/loc/shape 参数为兼容保留，不编辑曲线。需要编辑长度时先查 NXOpen API，再走受控 nx_run_journal。",
    "nx_compare": "比较两个体的包围盒尺寸、中心偏差与包围盒体积比例。此旧工具不判定真实实体几何等价；精确体积、面积与质心优先 nx_geometry_properties。",
    "nx_fit_surface": "从输入体/面提取等参线并拟合样条曲线，供后续建面使用；不是直接创建拟合曲面。ncurves、samples、deg 控制曲线拟合。",
    "nx_bplane": "依据首条输入曲线的起点/中点/终点确定基准平面。三点不能共线；此旧工具创建基准平面，不是由闭合边界创建有界片体。",
}


def apply_parameter_help(tools):
    """就地完善工具列表并返回它；工具级覆盖优先，已有明确原始说明保留。"""
    for tool in tools:
        name = tool["name"]
        if name in TOOL_HELP:
            tool["description"] = TOOL_HELP[name]
        properties = tool.get("inputSchema", {}).get("properties", {})
        # Each child is copied individually because old schemas reuse STRING/BOOLEAN dicts.
        for key in list(properties):
            child = copy.deepcopy(properties[key])
            properties[key] = child
            text = BY_TOOL.get(name, {}).get(key)
            generic = not child.get("description") or "参数；类型" in child["description"]
            if not text and generic:
                text = COMMON.get(key)
            if text:
                if "default" in child and "默认" not in text:
                    text += " 默认：" + json.dumps(child["default"], ensure_ascii=False) + "。"
                child["description"] = text
    return tools

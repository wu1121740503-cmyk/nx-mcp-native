"""Generate the bilingual index and exact schema snapshot from the server."""
from pathlib import Path
import sys
import json

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / '02_MCP_Server'))
import nx_mcp_server as server

# Follow the order of the 2.0.0 registry. Verify names before assigning translations.
groups = [
('会话和基础建模','Session and basic modeling', """
status|桥与当前零件|Bridge and work part
locations|本地路径缓存|Cached installation paths
rediscover|重新探测安装路径|Refresh cached paths
block|长方体|Block
cyl|圆柱体|Cylinder
ring|圆环柱体|Annular cylinder
del|删除特征|Delete a feature
open|打开零件|Open a part
new_part|复制模板建新件|Create a part from a template
features|列出特征|List features
fit|适合窗口|Fit view
save|保存工作部件|Save the work part
"""),
('曲线与轮廓','Curves and profiles',"""
line|独立直线|Independent line
spline|过点样条|Through-point spline
point|创建点|Create a point
sketch|基础草图|Basic sketch
offcurve|偏置曲线|Offset curve
bridge|桥接曲线|Bridge two curves
join|连接曲线|Join curves
project|投影曲线|Project curves
trimcurve|修剪曲线|Trim a curve
curvelength|编辑曲线长度|Edit curve length
profile|轮廓拉伸|Extrude a profile
"""),
('特征与变换','Features and transforms',"""
revolve|旋转特征|Revolve
hole|孔|Hole
sweep|扫掠|Sweep
torus|圆环体|Torus
blend|圆角|Edge blend
chamfer|倒角|Chamfer
unite|求和|Unite
trimbody|修剪体|Trim body
shell|抽壳|Shell
offsetface|偏置面|Offset a face
draft|拔模|Draft
mirror|镜像|Mirror
mirrorfeat|镜像特征|Mirror features
iset|平移复制|Linear copies
array|阵列|Array
compare|比较体|Compare bodies
"""),
('曲面与成形','Surfaces and forming',"""
bplane|有界平面|Bounded plane
grid|通过曲线组|Through curves
bridgesurf|桥接曲面|Bridge surface
trimsheet|修剪片体|Trim a sheet
patch|补面|Patch
sew|缝合|Sew
thicken|加厚|Thicken
healsurf|修复曲面|Heal a surface
facejoin|合并面，使用修复接口|Join faces via healing
trimextend|修剪与延伸|Trim and extend
flatpattern|钣金展开，预留入口|Flat pattern, returns NOT_SUPPORTED
onestep|一步式成形分析|One-step forming analysis
featdetail|特征明细|Feature details
extract_all|批量抽面|Extract faces
extract_chain|相切链抽面|Extract a tangent chain
showoutline|显示轮廓|Display outline
showprofile|显示展开轮廓|Show unformed profile
"""),
('定位与体操作','Orientation and body operations',"""
wcsorient|工作坐标系定向|Orient the work coordinate system
autoorient|主成分定向|Orient WCS by principal components
import_step|导入 STEP|Import STEP
measure_thick|测厚|Measure thickness
orient_part|按主成分旋转零件|Rotate a part by principal components
orient_max|按最大面定向|Orient by largest face
maxface|查找最大面|Find largest face
close_part|保存并关闭当前件|Save and close the current part
subtract|求差|Subtract
bodies|列出片体与实体|List sheet and solid bodies
bodyinfo|体信息|Inspect a body
delbody|删除体|Delete a body
density|密度与质量|Density and mass
move|移动|Move
extrude|拉伸|Extrude
mirror_body|镜像体|Mirror a body
iset_linear|线性复制|Linear copies
iset_circular|环形复制|Circular copies
offsetsheet|偏置片体|Offset a sheet
"""),
('制图与输出','Drafting and export',"""
drawing|创建图纸|Create drawing sheet
baseview|基本视图|Base view
viewproj|投影视图|Projected view
centerview|居中视图|Center a view
export_dwg|导出 DWG 或 DXF|Export DWG or DXF
"""),
('曲面分析与辅助工具','Surface analysis and utilities',"""
curvature_comb|曲率梳|Curvature comb
zebra|斑马线|Zebra analysis
continuity_check|连续性检查|Check continuity
deviation|偏差分析|Deviation analysis
smooth_pole|光顺极点|Smooth poles
fit_surface|拟合曲面|Fit surface
bridge_curve_g2|二阶连续桥接曲线|G2 bridge curve
match_edge|匹配边|Match edge
blend_variable|变半径圆角|Variable radius blend
offset_curve_variable|变距偏置曲线|Variable curve offset
face_min_radius|最小面半径|Minimum face radius
section_deviation|截面偏差|Section deviation
extract_sheet|抽取片体|Extract sheet
run_journal|执行本地 NXOpen Python 代码|Execute a local NXOpen Python journal
edges|列边|List edges
faces|列面|List faces
"""),
('参数化草图与表达式','Parametric sketches and expressions',"""
process_sketch_create|创建参数化草图|Create parametric sketch
process_sketch_geometry|添加草图几何|Add sketch geometry
process_sketch_constraint|添加几何约束|Add geometric constraints
process_sketch_dimension|添加尺寸|Add dimensions
process_sketch_inspect|检查草图|Inspect sketch
process_sketch_solve|求解草图|Solve sketch
process_feature_expressions|查询或编辑表达式|Inspect or edit expressions
process_extrude_direction|定向拉伸|Directional extrude
"""),
('布尔与曲面建模','Booleans and surface creation',"""
boolean_unite|布尔求和|Boolean union
boolean_subtract|布尔求差|Boolean subtraction
boolean_intersect|布尔相交|Boolean intersection
split_body|拆分体|Split body
trim_body_ex|限界修剪体|Trim a body with limits
trim_sheet_ex|边界修剪片体|Trim a sheet using boundaries
trim_extend_ex|修剪与延伸|Trim and extend
extend_sheet_ex|延伸片体|Extend a sheet
sew_ex|缝合并检查未缝合项|Sew and report unsewn inputs
four_point_surface|四点曲面|Four-point surface
styled_sweep|单截面单引导线扫掠|Single-section, single-guide sweep
studio_surface|艺术曲面|Studio surface
curve_mesh|曲线网格|Through-curve mesh
"""),
('几何检查','Geometry inspection',"""
geometry_properties|几何属性|Geometry properties
minimum_distance|最小距离|Minimum distance
face_evaluate|面上求值|Evaluate a face
draft_analysis|拔模分析|Draft analysis
sheet_boundaries|片体边界|Sheet boundaries
body_check|体检查|Body integrity check
"""),
('参数化特征与阵列','Parametric features and patterns',"""
process_revolve|参数化旋转|Parametric revolve
process_mirror_feature|镜像特征|Mirror a feature
process_remove_parameters|移除参数|Remove parameters
process_scale_body|缩放体|Scale a body
process_pattern_feature|特征阵列|Feature pattern
process_pattern_body|体阵列|Body pattern
process_mirror_body|镜像体|Mirror a body
""")]
tools = {tool["name"]:tool for tool in server.TOOLS}
rows = ["# 130 个工具 · 130 tools", "",
        "[中文](../README.md) · [English](../README.en.md) · [JSON schemas](tools.json)", "",
        "参数后面的 * 表示必填。完整类型、默认值和取值范围见 JSON。nx_flatpattern 为预留入口。", "",
        "An asterisk marks a required input. The JSON snapshot contains types, defaults and accepted values. nx_flatpattern is reserved.", ""]
seen = set()
for zh,en,group in groups:
    rows += [f"## {zh} · {en}", "", "| MCP | 用途 | Purpose | 参数 · Arguments |","|---|---|---|---|"]
    for line in group.strip().splitlines():
        key,cn,english = line.split('|')
        name = 'nx_'+key
        if name in seen:
            raise ValueError(name)
        seen.add(name)
        schema = tools[name]["inputSchema"]
        args = [f"`{k}`" + ("⋆" if k in schema.get("required",[]) else "") for k in schema.get("properties",{})]
        rows.append(f"| `{name}` | {cn} | {english} | {', '.join(args) or '—'} |")
    rows.append('')
if seen != set(tools) or len(server.TOOLS) != len(seen):
    raise RuntimeError(f"Update the index for {set(tools)-seen}")
(root/'docs/TOOLS.md').write_text('\n'.join(rows),encoding='utf-8')
(root/'docs/tools.json').write_text(json.dumps(server.TOOLS,indent=2,ensure_ascii=False)+'\n',encoding='utf-8')


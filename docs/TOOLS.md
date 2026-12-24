# 130 个工具 · 130 tools

[中文](../README.md) · [English](../README.en.md) · [JSON schemas](tools.json)

参数后面的 * 表示必填。完整类型、默认值和取值范围见 JSON。nx_flatpattern 为预留入口。

An asterisk marks a required input. The JSON snapshot contains types, defaults and accepted values. nx_flatpattern is reserved.

## 会话和基础建模 · Session and basic modeling

| MCP | 用途 | Purpose | 参数 · Arguments |
|---|---|---|---|
| `nx_status` | 桥与当前零件 | Bridge and work part | — |
| `nx_locations` | 本地路径缓存 | Cached installation paths | — |
| `nx_rediscover` | 重新探测安装路径 | Refresh cached paths | — |
| `nx_block` | 长方体 | Block | `x`⋆, `y`⋆, `z`⋆, `l`⋆, `w`⋆, `h`⋆, `name` |
| `nx_cyl` | 圆柱体 | Cylinder | `x`⋆, `y`⋆, `z`⋆, `dx`, `dy`, `dz`, `dia`⋆, `len`⋆, `name` |
| `nx_ring` | 圆环柱体 | Annular cylinder | `x`⋆, `y`⋆, `z`⋆, `dx`, `dy`, `dz`, `dia`⋆, `inner`⋆, `w`⋆, `name` |
| `nx_del` | 删除特征 | Delete a feature | `name`⋆ |
| `nx_open` | 打开零件 | Open a part | `path`⋆ |
| `nx_new_part` | 复制模板建新件 | Create a part from a template | `path`⋆ |
| `nx_features` | 列出特征 | List features | — |
| `nx_fit` | 适合窗口 | Fit view | — |
| `nx_save` | 保存工作部件 | Save the work part | — |

## 曲线与轮廓 · Curves and profiles

| MCP | 用途 | Purpose | 参数 · Arguments |
|---|---|---|---|
| `nx_line` | 独立直线 | Independent line | `x1`⋆, `y1`⋆, `z1`⋆, `x2`⋆, `y2`⋆, `z2`⋆, `name` |
| `nx_spline` | 过点样条 | Through-point spline | `pts`⋆, `deg`, `name` |
| `nx_point` | 创建点 | Create a point | `x`⋆, `y`⋆, `z`⋆, `name` |
| `nx_sketch` | 基础草图 | Basic sketch | `x`, `y`, `z`, `xx`, `xy`, `xz`, `name` |
| `nx_offcurve` | 偏置曲线 | Offset curve | `src`⋆, `dist`, `name` |
| `nx_bridge` | 桥接曲线 | Bridge two curves | `c1`⋆, `c2`⋆, `name` |
| `nx_join` | 连接曲线 | Join curves | `curves`⋆, `name` |
| `nx_project` | 投影曲线 | Project curves | `curves`⋆, `face`⋆, `dx`, `dy`, `dz`, `name` |
| `nx_trimcurve` | 修剪曲线 | Trim a curve | `curve`⋆, `bound`⋆, `x`, `y`, `z`, `ext` |
| `nx_curvelength` | 编辑曲线长度 | Edit curve length | `curve`⋆, `len`⋆, `method`, `loc`, `shape` |
| `nx_profile` | 轮廓拉伸 | Extrude a profile | `y0`, `t`⋆, `pts`⋆, `name` |

## 特征与变换 · Features and transforms

| MCP | 用途 | Purpose | 参数 · Arguments |
|---|---|---|---|
| `nx_revolve` | 旋转特征 | Revolve | `cx`, `cz`, `profile`⋆, `name` |
| `nx_hole` | 孔 | Hole | `x`⋆, `y`⋆, `z`⋆, `dx`, `dy`, `dz`, `dia`⋆, `depth`⋆, `angle`, `name` |
| `nx_sweep` | 扫掠 | Sweep | `guide`⋆, `section`⋆, `solid`, `name` |
| `nx_torus` | 圆环体 | Torus | `cx`, `cz`, `R`⋆, `dia`⋆, `y`, `name` |
| `nx_blend` | 圆角 | Edge blend | `name`⋆, `r`⋆ |
| `nx_chamfer` | 倒角 | Chamfer | `edges`⋆, `o1`, `o2`, `sub` |
| `nx_unite` | 求和 | Unite | `names`⋆ |
| `nx_trimbody` | 修剪体 | Trim body | `target`⋆, `tool`⋆, `keep`, `name` |
| `nx_shell` | 抽壳 | Shell | `face`⋆, `t`⋆, `name` |
| `nx_offsetface` | 偏置面 | Offset a face | `face`⋆, `faceidx`, `offset`⋆, `name` |
| `nx_draft` | 拔模 | Draft | `face`⋆, `ref`⋆, `faceidx`, `x`, `y`, `z`, `dx`, `dy`, `dz`, `angle`⋆, `name` |
| `nx_mirror` | 镜像 | Mirror | `src`⋆, `px`, `py`, `pz`, `dx`, `dy`, `dz`, `name` |
| `nx_mirrorfeat` | 镜像特征 | Mirror features | `srcs`⋆, `px`, `py`, `pz`, `dx`, `dy`, `dz`, `name` |
| `nx_iset` | 平移复制 | Linear copies | `src`⋆, `nx`, `ny`, `dx`, `dy`, `name` |
| `nx_array` | 阵列 | Array | `src`⋆, `n`⋆, `dx`, `dy`, `dz`, `offset`, `name` |
| `nx_compare` | 比较体 | Compare bodies | `a`⋆, `b`⋆ |

## 曲面与成形 · Surfaces and forming

| MCP | 用途 | Purpose | 参数 · Arguments |
|---|---|---|---|
| `nx_bplane` | 有界平面 | Bounded plane | `curves`⋆, `name` |
| `nx_grid` | 通过曲线组 | Through curves | `sections`⋆, `spine`, `deg`, `solid`, `name` |
| `nx_bridgesurf` | 桥接曲面 | Bridge surface | `f1`⋆, `f2`⋆, `cont`, `name` |
| `nx_trimsheet` | 修剪片体 | Trim a sheet | `sheet`⋆, `curves`⋆, `dx`, `dy`, `dz`, `name` |
| `nx_patch` | 补面 | Patch | `target`⋆, `tool`⋆, `reverse`, `name` |
| `nx_sew` | 缝合 | Sew | `a`⋆, `b`⋆ |
| `nx_thicken` | 加厚 | Thicken | `sheet`⋆, `t1`, `t2`, `name` |
| `nx_healsurf` | 修复曲面 | Heal a surface | `body`⋆ |
| `nx_facejoin` | 合并面，使用修复接口 | Join faces via healing | `body`⋆, `faceidx`, `faceidx2`, `opt` |
| `nx_trimextend` | 修剪与延伸 | Trim and extend | `target`⋆, `faceidx`, `tool`⋆, `toolidx`, `extend`, `keep`, `name` |
| `nx_flatpattern` | 钣金展开，预留入口 | Flat pattern, returns NOT_SUPPORTED | `body`⋆, `faceidx` |
| `nx_onestep` | 一步式成形分析 | One-step forming analysis | `body`⋆, `thick`, `process`, `surface`, `object`, `fixbase` |
| `nx_featdetail` | 特征明细 | Feature details | — |
| `nx_extract_all` | 批量抽面 | Extract faces | `body`⋆, `all`, `name` |
| `nx_extract_chain` | 相切链抽面 | Extract a tangent chain | `body`⋆, `mode`, `angle` |
| `nx_showoutline` | 显示轮廓 | Display outline | `layer`, `color`, `width` |
| `nx_showprofile` | 显示展开轮廓 | Show unformed profile | `feature` |

## 定位与体操作 · Orientation and body operations

| MCP | 用途 | Purpose | 参数 · Arguments |
|---|---|---|---|
| `nx_wcsorient` | 工作坐标系定向 | Orient the work coordinate system | `x`, `y`, `z`, `m0`, `m1`, `m2`, `m3`, `m4`, `m5`, `m6`, `m7`, `m8` |
| `nx_autoorient` | 主成分定向 | Orient WCS by principal components | `body`⋆ |
| `nx_import_step` | 导入 STEP | Import STEP | `path`⋆, `newpart` |
| `nx_measure_thick` | 测厚 | Measure thickness | `body`⋆ |
| `nx_orient_part` | 按主成分旋转零件 | Rotate a part by principal components | `body`⋆ |
| `nx_orient_max` | 按最大面定向 | Orient by largest face | `body`⋆ |
| `nx_maxface` | 查找最大面 | Find largest face | `body`⋆ |
| `nx_close_part` | 保存并关闭当前件 | Save and close the current part | — |
| `nx_subtract` | 求差 | Subtract | `target`⋆, `tools`⋆ |
| `nx_bodies` | 列出片体与实体 | List sheet and solid bodies | — |
| `nx_bodyinfo` | 体信息 | Inspect a body | `body`⋆ |
| `nx_delbody` | 删除体 | Delete a body | `body`⋆ |
| `nx_density` | 密度与质量 | Density and mass | `body`⋆, `rho` |
| `nx_move` | 移动 | Move | `names`⋆, `mode`, `dx`, `dy`, `dz`, `axis`, `angle` |
| `nx_extrude` | 拉伸 | Extrude | `names`⋆, `dir`, `start`, `length`, `taper`, `sign` |
| `nx_mirror_body` | 镜像体 | Mirror a body | `body`⋆, `px`, `py`, `pz`, `nx`, `ny`, `nz` |
| `nx_iset_linear` | 线性复制 | Linear copies | `names`⋆, `nx`, `dx`, `ny`, `dy` |
| `nx_iset_circular` | 环形复制 | Circular copies | `names`⋆, `num`, `angle`, `px`, `py`, `pz`, `axis` |
| `nx_offsetsheet` | 偏置片体 | Offset a sheet | `sheet`⋆, `dist`⋆, `reverse`, `name` |

## 制图与输出 · Drafting and export

| MCP | 用途 | Purpose | 参数 · Arguments |
|---|---|---|---|
| `nx_drawing` | 创建图纸 | Create drawing sheet | `name`, `width`, `height`, `scnum`, `scden`, `first` |
| `nx_baseview` | 基本视图 | Base view | `sheet`⋆, `x`, `y`, `scale` |
| `nx_viewproj` | 投影视图 | Projected view | `base`⋆, `x`, `y`, `dir` |
| `nx_centerview` | 居中视图 | Center a view | `view` |
| `nx_export_dwg` | 导出 DWG 或 DXF | Export DWG or DXF | `input`⋆, `output`⋆, `names`, `fmt` |

## 曲面分析与辅助工具 · Surface analysis and utilities

| MCP | 用途 | Purpose | 参数 · Arguments |
|---|---|---|---|
| `nx_curvature_comb` | 曲率梳 | Curvature comb | `curve`⋆, `samples`, `comb`, `scale` |
| `nx_zebra` | 斑马线 | Zebra analysis | `body`, `faces`, `lines`, `thickness`, `orientation` |
| `nx_continuity_check` | 连续性检查 | Check continuity | `edge`⋆, `face1`, `face2`, `samples` |
| `nx_deviation` | 偏差分析 | Deviation analysis | `target`, `tfaces`, `ref`⋆, `samples`, `tol` |
| `nx_smooth_pole` | 光顺极点 | Smooth poles | `face`⋆, `factor`, `percent`, `poles` |
| `nx_fit_surface` | 拟合曲面 | Fit surface | `body`⋆, `ncurves`, `samples`, `deg`, `dir` |
| `nx_bridge_curve_g2` | 二阶连续桥接曲线 | G2 bridge curve | `c1`⋆, `c2`⋆, `cont` |
| `nx_match_edge` | 匹配边 | Match edge | `edge`⋆, `target`⋆, `cont` |
| `nx_blend_variable` | 变半径圆角 | Variable radius blend | `edge`⋆, `pts`⋆ |
| `nx_offset_curve_variable` | 变距偏置曲线 | Variable curve offset | `curve`⋆, `pts`⋆, `samples`, `name` |
| `nx_face_min_radius` | 最小面半径 | Minimum face radius | `body`⋆, `samples`, `limit` |
| `nx_section_deviation` | 截面偏差 | Section deviation | `curve`⋆, `ref`⋆, `samples`, `tol` |
| `nx_extract_sheet` | 抽取片体 | Extract sheet | `face`, `body`, `all` |
| `nx_run_journal` | 执行本地 NXOpen Python 代码 | Execute a local NXOpen Python journal | `file`, `code`, `part`, `wait` |
| `nx_edges` | 列边 | List edges | `body`⋆, `max` |
| `nx_faces` | 列面 | List faces | `body`⋆, `max` |

## 参数化草图与表达式 · Parametric sketches and expressions

| MCP | 用途 | Purpose | 参数 · Arguments |
|---|---|---|---|
| `nx_process_sketch_create` | 创建参数化草图 | Create parametric sketch | `x`, `y`, `z`, `xx`, `xy`, `xz`, `nx`, `ny`, `nz`, `name` |
| `nx_process_sketch_geometry` | 添加草图几何 | Add sketch geometry | `sketch`⋆, `kind`⋆, `x1`, `y1`, `x2`, `y2`, `cx`, `cy`, `radius`, `start`, `end`, `x`, `y`, `width`, `height`, `infer` |
| `nx_process_sketch_constraint` | 添加几何约束 | Add geometric constraints | `sketch`⋆, `type`⋆, `a`⋆, `b`, `a_point`, `b_point` |
| `nx_process_sketch_dimension` | 添加尺寸 | Add dimensions | `sketch`⋆, `type`⋆, `a`⋆, `b`, `a_point`, `b_point`, `value`, `at_x`, `at_y`, `at_z` |
| `nx_process_sketch_inspect` | 检查草图 | Inspect sketch | `sketch`⋆, `limit` |
| `nx_process_sketch_solve` | 求解草图 | Solve sketch | `sketch`⋆ |
| `nx_process_feature_expressions` | 查询或编辑表达式 | Inspect or edit expressions | `feature`⋆, `action`, `limit`, `expression`, `value` |
| `nx_process_extrude_direction` | 定向拉伸 | Directional extrude | `sketch`, `curves`, `dirx`, `diry`, `dirz`, `start`, `end`, `taper`, `operation`, `target`, `tol`, `angle_tol`, `allow_self_intersection` |

## 布尔与曲面建模 · Booleans and surface creation

| MCP | 用途 | Purpose | 参数 · Arguments |
|---|---|---|---|
| `nx_boolean_unite` | 布尔求和 | Boolean union | `target`⋆, `tools`⋆, `retain_target`, `retain_tools`, `tolerance`, `name` |
| `nx_boolean_subtract` | 布尔求差 | Boolean subtraction | `target`⋆, `tools`⋆, `retain_target`, `retain_tools`, `tolerance`, `name` |
| `nx_boolean_intersect` | 布尔相交 | Boolean intersection | `target`⋆, `tools`⋆, `retain_target`, `retain_tools`, `tolerance`, `name` |
| `nx_split_body` | 拆分体 | Split body | `targets`⋆, `tools`, `plane_origin`, `plane_normal`, `retain_tool`, `name` |
| `nx_trim_body_ex` | 限界修剪体 | Trim a body with limits | `targets`⋆, `tools`, `plane_origin`, `plane_normal`, `reverse`, `tolerance`, `name` |
| `nx_trim_sheet_ex` | 边界修剪片体 | Trim a sheet using boundaries | `sheet`⋆, `boundaries`⋆, `region_point`⋆, `projection`, `direction`, `keep_region`, `copy_original`, `extend_boundary`, `allow_target_edges`, `imprint_both_sides`, `exact_geometry`, `tolerance`, `name` |
| `nx_trim_extend_ex` | 修剪与延伸 | Trim and extend | `targets`⋆, `tools`⋆, `operation`, `retain_arrow_side`, `reverse_target`, `reverse_tool`, `surface_shape`, `output`, `copy_original`, `combine`, `tolerance`, `name` |
| `nx_extend_sheet_ex` | 延伸片体 | Extend a sheet | `edges`⋆, `limit`, `distance`, `limit_tools`, `surface_shape`, `side_shape`, `output`, `copy_original`, `reverse`, `tolerance`, `name` |
| `nx_sew_ex` | 缝合并检查未缝合项 | Sew and report unsewn inputs | `targets`⋆, `tools`⋆, `preference`, `retain_targets`, `retain_tools`, `multiple_sheets`, `optimize_faces`, `check_tangency`, `tolerance`, `name` |
| `nx_four_point_surface` | 四点曲面 | Four-point surface | `points`⋆, `name` |
| `nx_styled_sweep` | 单截面单引导线扫掠 | Single-section, single-guide sweep | `section`⋆, `guide`⋆, `orientation`, `transition`, `body_preference`, `tolerance`, `name` |
| `nx_studio_surface` | 艺术曲面 | Studio surface | `sections`⋆, `guides`, `transition`, `position_tolerance`, `name` |
| `nx_curve_mesh` | 曲线网格 | Through-curve mesh | `primary`⋆, `cross`⋆, `construction`, `body_preference`, `intersection_tolerance`, `name` |

## 几何检查 · Geometry inspection

| MCP | 用途 | Purpose | 参数 · Arguments |
|---|---|---|---|
| `nx_geometry_properties` | 几何属性 | Geometry properties | `object`⋆, `accuracy` |
| `nx_minimum_distance` | 最小距离 | Minimum distance | `first`⋆, `second`⋆, `optimization` |
| `nx_face_evaluate` | 面上求值 | Evaluate a face | `face`⋆, `u`, `v`, `normalized`, `require_inside` |
| `nx_draft_analysis` | 拔模分析 | Draft analysis | `body`⋆, `dx`, `dy`, `dz`, `threshold`, `samples_u`, `samples_v`, `reverse_normals`, `face_offset`, `face_limit` |
| `nx_sheet_boundaries` | 片体边界 | Sheet boundaries | `body`⋆, `boundary_offset`, `boundary_limit`, `edge_offset`, `edge_limit` |
| `nx_body_check` | 体检查 | Body integrity check | `body`⋆, `other`, `check_intersections`, `max_faults` |

## 参数化特征与阵列 · Parametric features and patterns

| MCP | 用途 | Purpose | 参数 · Arguments |
|---|---|---|---|
| `nx_process_revolve` | 参数化旋转 | Parametric revolve | `sketch`, `curves`, `px`, `py`, `pz`, `dirx`, `diry`, `dirz`, `start`, `end`, `operation`, `target`, `tol`, `name` |
| `nx_process_mirror_feature` | 镜像特征 | Mirror a feature | `features`⋆, `px`, `py`, `pz`, `nx`, `ny`, `nz`, `name` |
| `nx_process_remove_parameters` | 移除参数 | Remove parameters | `objects`⋆, `name` |
| `nx_process_scale_body` | 缩放体 | Scale a body | `body`⋆, `type`, `factor`, `axis_factor`, `other_factor`, `x_factor`, `y_factor`, `z_factor`, `axis_x`, `axis_y`, `axis_z`, `point_x`, `point_y`, `point_z`, `name` |
| `nx_process_pattern_feature` | 特征阵列 | Feature pattern | `features`⋆, `type`, `count_x`, `count_y`, `pitch_x`, `pitch_y`, `x_dir_x`, `x_dir_y`, `x_dir_z`, `y_dir_x`, `y_dir_y`, `y_dir_z`, `count`, `angle`, `center_x`, `center_y`, `center_z`, `axis_x`, `axis_y`, `axis_z`, `name` |
| `nx_process_pattern_body` | 体阵列 | Body pattern | `bodies`⋆, `type`, `count_x`, `count_y`, `pitch_x`, `pitch_y`, `x_dir_x`, `x_dir_y`, `x_dir_z`, `y_dir_x`, `y_dir_y`, `y_dir_z`, `count`, `angle`, `center_x`, `center_y`, `center_z`, `axis_x`, `axis_y`, `axis_z`, `name` |
| `nx_process_mirror_body` | 镜像体 | Mirror a body | `body`⋆, `plane`, `plane_x`, `plane_y`, `plane_z`, `normal_x`, `normal_y`, `normal_z`, `associative`, `delete_source`, `name` |

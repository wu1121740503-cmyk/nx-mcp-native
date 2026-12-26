# NX 原生工具金样例实测

> 环境补充：unfold 样例使用了测试机已有的现场测厚模块，并非仅五 DLL 的干净机验收。具体依赖见 [公开发行说明](PUBLIC_DISTRIBUTION.zh-CN.md)。

数据由 scripts/benchmark_native_golden.py 在独立 NX batch 进程生成。现有交互 NX 会话不参与测试。



native_ms 只计 C 导出调用，不含 NX 启动、夹具构造和 Undo 清理；batch_wall_seconds 包含完整进程。建模成功率与预期拒绝/回滚测试分开统计。



| NX 版本 | 建模通过/总数 | 建模成功率 | 完整进程耗时(s) |

|---|---:|---:|---:|

| 2512 | 29/29 | 100.0% | 37.494 |

| 2612 | 29/29 | 100.0% | 36.501 |



| 版本 | 用例 | 类别 | 结果 | 原生调用(ms) |

|---|---|---|---|---:|

| 2512 | profile_lines | modeling | passed | 19.075 |

| 2512 | profile_arc_spline | modeling | passed | 1.158 |

| 2512 | profile_curve_fillet | modeling | passed | 1.601 |

| 2512 | extrude_segments | modeling | passed | 214.131 |

| 2512 | revolve_segments | modeling | passed | 122.437 |

| 2512 | blend_selected_edge | modeling | passed | 11.192 |

| 2512 | blend_group_radii | modeling | passed | 9.648 |

| 2512 | blend_tangent_chain | modeling | passed | 7.784 |

| 2512 | blend_variable_points | modeling | passed | 14.755 |

| 2512 | blend_all_edges_explicit | modeling | passed | 15.562 |

| 2512 | blend_reject_implicit_all | validation | passed | 0.633 |

| 2512 | blend_failure_rolls_back | rollback | passed | 532.211 |

| 2512 | chamfer_asymmetric | modeling | passed | 19.033 |

| 2512 | chamfer_groups | modeling | passed | 17.776 |

| 2512 | hole_simple | modeling | passed | 91.836 |

| 2512 | hole_counterbore | modeling | passed | 79.187 |

| 2512 | hole_countersink | modeling | passed | 76.752 |

| 2512 | hole_through | modeling | passed | 72.89 |

| 2512 | hole_threaded_table | modeling | passed | 237.987 |

| 2512 | dressup_radius_trials | modeling | passed | 573.253 |

| 2512 | shell_open_top | modeling | passed | 10.329 |

| 2512 | shell_local_thickness | modeling | passed | 8.545 |

| 2512 | draft_face_groups | modeling | passed | 18.056 |

| 2512 | thread_manual | modeling | passed | 13.462 |

| 2512 | boss_unite | modeling | passed | 7.95 |

| 2512 | pattern_reference_points | modeling | passed | 65.178 |

| 2512 | finish_check | readonly | passed | 0.525 |

| 2512 | flatpattern_convert_plate | modeling | passed | 109.876 |

| 2512 | flatpattern_reject_implicit_convert | validation | passed | 0.255 |

| 2512 | hem_constructed_closed_return | modeling | passed | 76.469 |

| 2512 | hem_reject_missing_faces | validation | passed | 0.163 |

| 2512 | unfold_planar_plate | modeling | passed | 1778.792 |

| 2512 | bead_on_plate | modeling | passed | 46.679 |

| 2512 | rib_on_base | modeling | passed | 33.489 |

| 2612 | profile_lines | modeling | passed | 20.358 |

| 2612 | profile_arc_spline | modeling | passed | 1.52 |

| 2612 | profile_curve_fillet | modeling | passed | 2.72 |

| 2612 | extrude_segments | modeling | passed | 233.046 |

| 2612 | revolve_segments | modeling | passed | 141.198 |

| 2612 | blend_selected_edge | modeling | passed | 10.726 |

| 2612 | blend_group_radii | modeling | passed | 13.53 |

| 2612 | blend_tangent_chain | modeling | passed | 9.598 |

| 2612 | blend_variable_points | modeling | passed | 38.346 |

| 2612 | blend_all_edges_explicit | modeling | passed | 15.876 |

| 2612 | blend_reject_implicit_all | validation | passed | 0.632 |

| 2612 | blend_failure_rolls_back | rollback | passed | 547.04 |

| 2612 | chamfer_asymmetric | modeling | passed | 19.395 |

| 2612 | chamfer_groups | modeling | passed | 31.333 |

| 2612 | hole_simple | modeling | passed | 74.9 |

| 2612 | hole_counterbore | modeling | passed | 73.37 |

| 2612 | hole_countersink | modeling | passed | 72.622 |

| 2612 | hole_through | modeling | passed | 73.168 |

| 2612 | hole_threaded_table | modeling | passed | 191.773 |

| 2612 | dressup_radius_trials | modeling | passed | 557.506 |

| 2612 | shell_open_top | modeling | passed | 7.658 |

| 2612 | shell_local_thickness | modeling | passed | 8.915 |

| 2612 | draft_face_groups | modeling | passed | 17.682 |

| 2612 | thread_manual | modeling | passed | 15.462 |

| 2612 | boss_unite | modeling | passed | 7.244 |

| 2612 | pattern_reference_points | modeling | passed | 60.345 |

| 2612 | finish_check | readonly | passed | 0.621 |

| 2612 | flatpattern_convert_plate | modeling | passed | 124.531 |

| 2612 | flatpattern_reject_implicit_convert | validation | passed | 0.267 |

| 2612 | hem_constructed_closed_return | modeling | passed | 76.241 |

| 2612 | hem_reject_missing_faces | validation | passed | 0.268 |

| 2612 | unfold_planar_plate | modeling | passed | 1738.493 |

| 2612 | bead_on_plate | modeling | passed | 52.275 |

| 2612 | rib_on_base | modeling | passed | 151.045 |



每版 34/34 场景通过，其中建模 29/29，另有只读检查 1 项、失败回滚 1 项、参数拒绝 3 项。此数字只表示列出的构造场景，不代表全部 MCP 工具、所有参数组合或制造场景的成功率。



建模原生调用中位数：NX2512 为 19.075 ms，NX2612 为 38.346 ms；最长分别为 1778.792 ms 和 1738.493 ms，均为现场轮廓展开。因此不能声称所有建模操作都小于 1 秒。原生调用计时不包含 NX 启动、夹具构造、MCP 传输和清理。



覆盖界限：FlatPattern 测试为薄板显式钣金转换；现场 unfold 测试为平面板轮廓；hem 测试为构造的 0.8 厚 180 度闭边；thread 测试为符号外螺纹和表驱动直螺纹孔；bead 测试为圆截面及 formed 端。详细/内/锥螺纹、其他压筋截面和端部、复杂自由曲面与企业实际材料工艺未由本表覆盖。



符号螺纹、草图轮廓和独立展开曲线可能不产生新实体；此时 write_summary.body_check.passed 为 null、status 为 not_checked，未将未执行的实体检查标作通过。Rib 用例核对唯一目标体、新特征的体归属、最终 12 面/30 边和实际体检查通过。



构造零件回归不能替代企业指定材料、料厚和工艺规则的制造验收。同目录提供逐版夹具脚本；JSON 记录执行命令、DLL SHA256、逐项结果与错误信息。


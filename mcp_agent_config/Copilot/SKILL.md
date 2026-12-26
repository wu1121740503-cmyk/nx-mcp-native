---

name: nx-native-modeling

description: 在 Siemens NX 中使用本地 MCP 建模、精确几何查询、受控 NXOpen Builder 代码和质量验收；处理圆角、孔、钣金及精修工序时使用。

---



# NX 原生建模技能



执行前阅读同目录或配置包 common 下的 建模SOP.md 与 工具正确用法.md。按实际 tools/list 校验工具名称、参数及当前 NX 版本。



工序：读 tag → 约束草图 → 主特征 → 细节 → nx_body_check + nx_draft_analysis → 验收保存。



粗坯使用固定工具。精细特征先 nx_api_search、nx_api_member 查签名，结合 nx_api_pattern、nx_uf_doc 后写 NXOpen Builder；通过 nx_run_journal prepare 形成计划，用户确认后 execute。禁止助手自行确认计划；未知状态先查 result。



禁止使用旧版 nx_blend 全边同半径制作外观圆角。圆角、倒角、沉头孔默认走受控代码入口；边 tag 来自当前模型，全边必须明确 all_edges=true。检查体、面、边数量变化和体检查摘要，失败时确认回滚与新 tag。



几何定位使用数值与拓扑查询，不通过截图猜测坐标。所有工艺参数按设计和制造要求确定，不擅自猜半径、壁厚、间隙、K 因子或螺纹规格。


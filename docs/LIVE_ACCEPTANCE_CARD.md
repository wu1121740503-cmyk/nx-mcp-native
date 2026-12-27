# 实机验收操作卡 v3.0.0

> **前提**：NX 实例版本必须与 `nx_locations.json` 配置一致（`nx_base` 路径），桥接 DLL 已加载，`nx_mcp_server.py` 正在运行。
> **约束**：所有测试零件建在独立临时路径（不动任何现有模型）。每步执行完立即读回，不允许连续执行不读回。

---

## 一、自动运行（推荐）

```bash
# 全部 5 个用例，每用例幂等测试 3 次
python scripts/run_live_acceptance.py --case all --idempotency 3

# 单跑失败回滚用例
python scripts/run_live_acceptance.py --case rollback

# 指定 NX 安装路径
python scripts/run_live_acceptance.py --nx-base "F:\Program Files\Siemens\Designcenter2612"
```

报告自动写入 `docs/live_acceptance_<时间戳>.json`。

---

## 二、用例说明

### 2.1 bracket — 支架毛坯

**目的**：验证最基础的参数路：新建部件 → 长方体 → 读回 tag → 体检查。

**步骤**：

| 步骤 | 工具 | 关键参数 |
|---|---|---|
| 1 | `nx_new_part` | path=`<临时路径>/accept_bracket_*.prt` |
| 2 | `nx_block` | name=bracket_base, l=80, w=50, h=20 |
| 3 | `nx_bodies` | ——（现场查返回 tag，**不硬编码**）|
| 4 | `nx_features` | ——（验证特征数 ≥1）|
| 5 | `nx_body_check` | body=\<step3 返回 tag\> |
| 6 | `nx_finish_check` | —— |
| 7 | `nx_save` | —— |

**验收通过线**：
- `nx_body_check` errors = 0
- 特征数 ≥ 1
- `nx_finish_check` passed = true
- 幂等：3 次重开零件读 `nx_bodies`，body tag 和数量不变

---

### 2.2 box — 盒体抽壳

**目的**：验证实体面枚举精确 tag，面类型字段为原生整数（平面=22）。

**步骤**：

| 步骤 | 工具 | 关键参数 |
|---|---|---|
| 1 | `nx_new_part` | 临时路径 |
| 2 | `nx_block` | name=box_body, l=60, w=40, h=30 |
| 3 | `nx_faces` | body=box_body, max=50 |
| 4 | `nx_body_check` | body=box_body |
| 5 | `nx_finish_check` | —— |
| 6 | `nx_save` | —— |

**验收通过线**：
- `nx_faces` 返回 ≥ 6 个面，每个 `tag` 为整数（非字符串拼接）
- 至少 6 个平面（type=22）
- `nx_body_check` errors = 0

---

### 2.3 flange — 带孔法兰

**目的**：验证旋转体（环）建模与体检查。

**步骤**：

| 步骤 | 工具 | 关键参数 |
|---|---|---|
| 1 | `nx_new_part` | 临时路径 |
| 2 | `nx_ring` | name=flange_ring, dia=100, inner=60, w=15, dz=1 |
| 3 | `nx_features` | ——（验证特征数 ≥1）|
| 4 | `nx_body_check` | body=flange_ring |
| 5 | `nx_finish_check` | —— |
| 6 | `nx_save` | —— |

**验收通过线**：
- `nx_body_check` errors = 0
- 特征数 ≥ 1
- `nx_finish_check` passed = true

---

### 2.4 rollback — 失败回滚

**目的**：验证错误参数被拒绝后模型状态不变（UndoMark 回滚）。

**步骤**：

| 步骤 | 工具 | 关键参数 | 期望 |
|---|---|---|---|
| 1 | `nx_new_part` | 临时路径 | ok |
| 2 | `nx_block` | name=rb_base, l=40, w=40, h=10 | ok |
| 3 | `nx_features` | —— | 记录特征数 N |
| 4 | `nx_cyl` | dia=-5（**故意错误**）| **ok=false** |
| 5 | `nx_features` | —— | 特征数仍为 N |
| 6 | `nx_body_check` | body=rb_base | errors=0 |
| 7 | `nx_save` | —— | ok |

**验收通过线**：
- 步骤 4 返回 ok=false（错误被捕获）
- 步骤 5 特征数 = 步骤 3 特征数（回滚有效）
- 步骤 6 body_check errors = 0（模型未损坏）

---

### 2.5 query_tags — 坐标感知

**目的**：验证 `nx_faces`/`nx_edges` 返回原生整数 tag，`nx_face_evaluate` 返回真实 3D 坐标。这是"不需要截图/computer use 来确定坐标"的核心能力。

**步骤**：

| 步骤 | 工具 | 关键参数 | 验收项 |
|---|---|---|---|
| 1 | `nx_new_part` | 临时路径 | ok |
| 2 | `nx_block` | name=qt_block, l=60, w=40, h=25 | ok |
| 3 | `nx_bodies` | —— | 返回 body tag（整数）|
| 4 | `nx_faces` | body=qt_block, max=50 | ≥6 面，tag 为整数，type=22 有平面 |
| 5 | `nx_edges` | body=qt_block, max=50 | ≥12 边，tag 为整数 |
| 6 | `nx_face_evaluate` | face=\<step4 第一个 tag\>, u=0.5, v=0.5 | 返回点在 bbox [0..60, 0..40, 0..25] 内 |
| 7 | `nx_bodyinfo` | body=qt_block | volume ≈ 60×40×25=60000 mm³ |
| 8 | `nx_save` | —— | ok |

**验收通过线**：
- face_evaluate 返回 `[x, y, z]`，三个值均为浮点数
- 坐标在包围盒内（误差 ≤1mm）
- volume 误差 ≤1 mm³
- 所有 tag 均为整数（非 `"65576|solid|faces"` 拼接格式）

---

## 三、幂等性验证规则

每个用例执行完毕后，自动运行器（`run_live_acceptance.py`）会重复开-读-关 N 次（默认 3），核对：

1. `nx_bodies` 返回体数量不变
2. `.prt` 文件 SHA-256 前 16 位与首次保存后一致（读-only 重开不改文件）

---

## 四、已验证范围声明（填写后有效）

| 项目 | 值 |
|---|---|
| NX 版本 | _待填写（需与 nx_locations.json 一致）_ |
| 操作系统 | Windows 10/11 x64 |
| 许可 | NXOpen（无需额外模块许可）|
| 参数范围 | 长方体尺寸 1~1000 mm，圆柱直径 1~500 mm，环内外径差 ≥1 mm |
| 拓扑假设 | 单一实体；tag 在当前会话内有效，重开部件需重新查询 |
| 验证日期 | _待填写_ |
| 执行人 | _待填写_ |
| 报告路径 | `docs/live_acceptance_<时间戳>.json` |

> 超出以上范围的参数组合自动降级为"待验证"。只有本表格填写完整且 `run_live_acceptance.py --case all` 全部通过，对应 skill 才可由 `nx_skill_accept` → `nx_skill_promote` 标记为 **verified**。

---

## 五、待验证项（本版本未实机跑通）

以下功能存在但尚未通过实机验收，状态为 draft：

| 功能 | 原因 | 解封条件 |
|---|---|---|
| EdgeBlend 外观圆角（skill `nx_skill_edge_blend`）| 需要 NX 写权限和真实边 tag | 在匹配版本 NX 会话中运行 `nx_skill_accept --live` |
| 壳体（Shell）抽壳 | 同上 | 同上 |
| 折弯件（钣金展开）| 需要 NX Sheet Metal 许可 | 确认许可后运行 |
| 断面故障注入 20 类 | 需要活跃 NX 会话注入异常 | 配合 `--case rollback` 扩展 |
| 续跑 10 个任务 | 需要中断-恢复场景 | 手动中断后运行 `run_live_acceptance.py --case bracket` 验证续跑 |

---

## 六、执行前检查清单

```
□ NX 已启动，版本与 nx_locations.json → nx_base 一致
□ NX 窗口前台、未最小化、无模态弹窗
□ nx_mcp_server.py 已运行（或将由脚本自动启动）
□ 临时工作目录可写（默认 examples/_live_acceptance_parts/）
□ NX_MCP_NX_BASE 或 --nx-base 指向正确安装路径
□ python scripts/check_mcp.py 通过（离线预检）
```
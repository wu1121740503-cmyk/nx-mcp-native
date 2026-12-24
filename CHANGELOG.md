# 未发布 · Unreleased

- 新增愿景与路线图（`docs/ROADMAP.zh-CN.md` / `docs/ROADMAP.en.md`），双语 README 嵌入架构图（`docs/images/nx-mcp-architecture.jpg`）· Added the bilingual vision and roadmap docs; embedded the architecture diagram in both READMEs
- 补充 MIT LICENSE、贡献指南、安全策略与行为准则，README 增加徽章与快速开始 · Added the MIT license, contributing guide, security policy, code of conduct, plus README badges and quick start

# 2026-12-24 · NX MCP 2.0.0

[中文指南](README.md) · [English guide](README.en.md) · [测试记录 / Tests](docs/VALIDATION.md)

## 中文

原桌面安装包登记 96 个工具。本次同步了 34 个工艺工具和它们的 5 份 JSON 定义，总计 130 个唯一名称。新增工具涵盖草图与表达式、曲面和布尔、几何检查、特征及阵列。钣金展开 `nx_flatpattern` 仍为预留入口。

- 四点曲面使用点的坐标副本，输入点可重复使用。扫掠按实际体类型返回结果，支持闭合截面生成实体。若名称只有大小写差异，优先选完全匹配的对象，重名时提示使用 tag。
- 新增 NX 安装目录显式选择，模板和 DXF/DWG 配置按运行中的 NX 路径定位。两套 SDK 都完成四个原生模块的编译和导出检查。
- 增加双语安装、适配和故障定位说明，以及可复现的输入参数、隔离测试、发布校验和迁移配置示例。

## English

The desktop snapshot started with 96 registrations. Five schemas add 34 process tools, bringing the registry to 130 unique names. These cover sketches, expressions, surfaces, Booleans, inspection, features and patterns. The flat pattern tool remains reserved.

- Four-point surfaces preserve input points. Sweeps report the resulting body type and support solids from closed profiles. Name lookup prefers exact matches and requests a tag when ambiguous.
- The server accepts a target NX installation. The DLLs resolve templates and DXF/DWG settings relative to the running NX executable. Both SDKs passed compilation and export checks for four modules.
- The package includes bilingual setup and porting notes, troubleshooting, ordered requests, isolated geometry tests, release checks and configuration examples.


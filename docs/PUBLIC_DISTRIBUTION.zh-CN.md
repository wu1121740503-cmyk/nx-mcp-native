# GitHub 公开发行版与本地资料导入

3.0.2 发行版登记 163 个规范工具，包含项目源码、中文客户端规则及同版自编译 DLL。公开包的 SQLite 只索引项目文档和 FAQ，metadata.coverage 为 `project-only`。本机完整工作包继续保留原有 API 资料，公开源码与安装附件采用项目索引。

## 检索资料

`nx_api_pattern` 可检索随包的项目知识。NXOpen Python/C++、UF 函数签名和 UF 手册正文不随公开版分发；`nx_api_search`、`nx_api_member`、`nx_uf_doc` 只有在本机导入相应资料后才会返回这些内容。工具注册成功或 `nx_doctor` 健康不表示已经收录完整 API。

将自己的本地资料保留在仓库外。在源码根目录执行，修改所有示例路径：

```powershell
python -B .\scripts\build_api_index.py --api-data 'C:\NX-Private-References\api_data.js' --uf-doc 'C:\NX-Private-References\UF_API_参考手册.md' --source-version 'NX2512 local reference' --output "$env:LOCALAPPDATA\nx-mcp\data\nx_api.sqlite"
```

`api_data.js` 使用现有本地数据结构：一个赋值语句，其 JSON 对象含 C、PY、CPP 三个列表；脚本不负责下载或提取供应商文档。完整结构参照构建脚本的字段读取。UF 输入是 UTF-8 Markdown。也可只指定其中一项；没有指定的资料不会被补全或猜测。来源版本标签应如实反映导入资料，不要把 NX2512 文档改名为 NX2612 以冒充新版签名。

仅重建项目模式库：

```powershell
python -B .\scripts\build_api_index.py --patterns-only
```

默认输出 `02_MCP_Server/data/nx_api.sqlite`。`scripts/stage.ps1` 会把它复制到安装目录；需要完整本地索引时先在源码目录导入，再 stage。对已部署运行目录导入可使用上面的 `--output`。关闭 MCP 服务后替换数据库，再重新连接；若设置了 `NX_MCP_API_DB`，输出目标应与该环境变量一致。

仓库忽略本地 `api_data.js`、UF 正文和生成的 SQLite；项目自有 `03_Reference/api_patterns.json` 与导入说明可以提交。发布附件内的项目模式库与本地 241859 条完整索引不是同一数据库。既有 60 次检索耗时测量来自本地完整索引，不能冒充公开模式库的新测试结果。

## 现场展开的额外依赖

五 DLL 安装包包含 `NxUnfoldBtn.dll`，但其 `nx_unfold` 现场算法每次均调用测厚入口。该入口由环境变量 `NX_UNFOLD_MEASUREMENT_DLL` 指定；未设置时使用历史默认 `D:\LAYOUT\STARTUP\NXStripLayout.dll`，执行 `UnfoldThickness.Measure`。此现场测厚模块不在本公开包内。

若已有兼容现场模块，在启动 NX 前设置 `NX_UNFOLD_MEASUREMENT_DLL` 为它的绝对路径。默认 `unfold.ini` 的 `allow_default_thick=0`，测厚不可用会停止并返回错误 8；不要把默认料厚当作已测厚度来验收零件。`NX_MCP_UNFOLD_CONFIG` 可指定配置位置。`nx_flatpattern` 与 `nx_hem` 为不同入口，不应把这一依赖推广为所有钣金工具的共同依赖。

现有双版本金样的 `unfold_planar_plate` 使用了测试机现场测厚模块；没有完成只有五 DLL 的干净机器全功能验收。原生回归结果、DLL 哈希和这一环境条件应一起阅读。

## 安装、迁移及证据

配置中的 `YOUR_USER`、Python 和 NX 路径是模板，合并前必须替换。同版本五 DLL 成套部署，保留用户 `extensions`、`state`、`executions` 和已有 `unfold.ini`。完整替换先退出 NX 与 MCP，再按主 README 安装并重新连接。

公开证据去除了个人目录、原工作模型名称和已经消费的确认值；数值、测试状态、耗时、几何统计和 DLL 哈希保持不变。因此公开文件本身的哈希不同于原始私有文件。163 是接口注册与契约覆盖数，不是 163 个工具所有参数的实机成功率；NX2612 的独立原生回归不能替代完整公开 stdio 回归。

项目许可证沿用原 GitHub 仓库，不替换或另行选择。当前资料包不包含 Siemens SDK、运行库、真实零件或第三方完整文档。

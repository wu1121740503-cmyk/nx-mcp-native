# GitHub v2.3.0 更新指南

本资料用于更新已有 GitHub 仓库和准备 Release。现有远端仓库不会由本包自动推送或修改。建议版本标签为 `v2.3.0`，Release 标题为 **NX MCP v2.3.0：受控代码执行、精确查询与双版本精修工具**。

## 资料分工

| 内容 | 放置方式 |
| --- | --- |
| 仓库覆盖文件 | 将整理后的源码目录内容合并到已有仓库工作副本；保留原 `.git`、`LICENSE`、贡献记录及其他项目专属文件 |
| 发布说明 | 使用 `RELEASE_NOTES_v2.3.0.md` 作为 Release 正文；其中的仓库文档链接可在 GitHub 编辑器中改为当前仓库 `v2.3.0` 标签下的链接 |
| 双版本安装包 | 作为 Release 附件上传，各自仅用于匹配的 NX 文件版本 |
| 源码压缩包 | 可作为 Release 附件；GitHub 自动生成的 Source code 只对应该标签已提交内容 |
| 脱敏实测包 | 作为 Release 附件，用于查看具体场景、计时口径与复现结果 |
| SHA-256 清单 | 与上述附件一起上传，便于下载者核验完整性 |

## 更新已有仓库

1. 打开之前发布的仓库工作副本，确认仓库根目录和当前分支。将当前工作保存或提交，再创建本次更新分支，例如 `release/v2.3.0`。
2. 将整理好的“仓库覆盖文件”内容合并到根目录。不要删除或覆盖 `.git`；不要使用一份新建空仓库替换已有仓库历史。已有许可证和作者/贡献声明继续保留。
3. 检查变更，确认源码、六份 JSON 定义、工具索引、当前指南和中文客户端规则来自同一版本。删除旧文件应逐项依据实际变更完成，不要对原仓库执行整目录清空。
4. 按目标 SDK 执行离线检查和需要的构建/回归。`tools/list` 和编译通过不能替代 NX 模型实测；公开回归与原生金样的结果分别记录。
5. 提交前查看 `git diff`、`git diff --check` 和 `git status --short`。发布包已排除本机参考资料、完整派生 API 数据库与运行状态；合并后也不要将这些本地内容重新暂存。包内项目模式索引仅来自项目文档与 FAQ。
6. 创建提交，按原仓库的维护流程合并或推送分支。推送和发布属于仓库维护者执行的下一步，本包不包含自动推送命令或凭据。

可在自己的工作副本按顺序执行以下本地检查：

```powershell
git status --short
git switch -c release/v2.3.0
# 合并仓库覆盖文件后：
git diff --stat
git diff --check
git status --short
python -B .\scripts\check_runtime.py
python -B .\scripts\check_queries.py
python -B .\scripts\check_execution.py
python -B .\scripts\check_journal.py
python -B .\scripts\check_mcp.py
```

如更新分支已经存在，直接切换到它，不要重复创建。以上脚本用当前 Python 标准库运行；完整 API 检索检查需要先完成下一节的参考资料导入。

## 本地 API/UF 资料与索引

公开包不携带本机 `api_data.js`、UF 参考手册以及由这些资料生成的完整 API 数据库。公开安装包附带仅包含项目文档/FAQ 的项目模式索引，`nx_api_pattern` 可直接检索工艺模式。`nx_api_search`、`nx_api_member` 和 `nx_uf_doc` 的签名/成员/UF 文档内容需要使用者自行导入有权使用的本地资料。

在项目根目录执行下面的命令；示例为用户自有资料路径，需要替换：

```powershell
python -B .\scripts\build_api_index.py --api-data 'X:\private\api_data.js' --uf-doc 'X:\private\UF.md' --source-version 'NX2512 local authorized references'
python -B .\scripts\check_api_search.py
```

生成结果默认为 `02_MCP_Server/data/nx_api.sqlite`。将它部署到实际运行目录的 `data/nx_api.sqlite`，调用 `nx_doctor` 核对索引状态。只想重建公开项目模式库时运行：

```powershell
python -B .\scripts\build_api_index.py --patterns-only
```

建库脚本面向支持的 API 快照结构，不会自动解析任意 HTML、PDF 或目标 SDK。不同 NX 版本的签名仍以目标机 SDK 为准。项目模式库不能替代 API 签名库；不要将本机完整数据库误作公开项目库重新上传。本次 60 次检索耗时来自本机完整 241859 条索引，不代表公开项目模式索引的新测量。

## 现场展开测厚依赖

`NxUnfoldBtn` 每次现场展开均调用 `MeasureSharedThickness`，通过独立 `NXStripLayout.dll` 的 `UnfoldThickness.Measure` 取得料厚。该现场模块不在五 DLL 公开安装包内。已有模块可通过 `NX_UNFOLD_MEASUREMENT_DLL` 指定；旧默认位置是 `D:\LAYOUT\STARTUP\NXStripLayout.dll`。默认 `allow_default_thick=0` 时，缺少模块会报错误 8。

本次原生展开金样通过使用了该现场依赖，未执行干净机器验收。说明中应保留该前置条件，不能将“五 DLL 已打包”写成“展开完全独立运行”。保持真实测厚，不推荐用默认料厚绕过缺失模块。详见[公开发行与依赖说明](docs/PUBLIC_DISTRIBUTION.zh-CN.md)。

## 创建 GitHub Release

1. 在已合并 v2.3.0 变更的目标提交上创建 `v2.3.0` 标签；已有同名标签时先核对所指提交，不要覆盖历史版本。
2. 在 GitHub 的 Releases 页面创建新版本，选择该标签，填写标题，粘贴 `RELEASE_NOTES_v2.3.0.md` 正文。
3. 上传 `nx-mcp-v2.3.0-nx2512.1700-win-x64.zip`、`nx-mcp-v2.3.0-nx2612.1700-win-x64.zip`、`nx-mcp-v2.3.0-source.zip`、`nx-mcp-v2.3.0-evidence.zip` 和 `SHA256SUMS.txt`。
4. 在网页预览检查附件名、版本号和文档链接。版本说明应保留 **NX2512 公开 stdio 39/39**、**双版本原生各 34/34，其中建模各 29/29** 的分层口径，不能写成“155 个工具全部实机通过”。
5. 发布后下载一份附件，依据 SHA-256 清单核对，按一版安装说明在测试环境复现连接、查询与临时模型验收。

## 对下载者的安装说明

先保存工作并退出 NX/MCP，备份现有运行目录和启动桥，选择与 `ugraf.exe` 文件版本一致的套件。成套部署五个 DLL、Python 模块与六份定义，保留用户扩展、执行审计、日志和已有 `unfold.ini`。合并所用客户端配置，按本机路径填写解释器、服务器和 NX 根目录；重新连接后执行 `nx_status`、`nx_doctor`，最后在测试件中验收。详见仓库内 [建模 SOP](docs/建模SOP.md)、[中文客户端规则](mcp_agent_config/README_中文.md) 与 [完整升级报告](docs/UPGRADE_2.3.zh-CN.md)。


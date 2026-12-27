"""Generate the canonical public tool catalog; aliases are listed separately."""
from pathlib import Path
import sys
import json
root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'02_MCP_Server'))
import nx_mcp_server as server
from nx_protocol import ALIASES

tools=server.apply_parameter_help(list(server.refresh_tools(notify=False).values()))
tools=[t for t in tools if not t['name'].startswith('nx_user_')]
rows=[f"# NX MCP {server.VERSION} · {len(tools)} 个规范工具", "", "工具数量由注册表生成。全部工具提供 annotations、outputSchema 和参数说明。调用统一返回 `{ok,data,meta,error}`；`error.hint` 给出恢复建议。", "", "长度/角度单位以每个工具 schema 为准。真实 tag 从当前会话读取；细节先查签名，再走受控代码确认执行。", "", "| 工具 | 用途 | 参数（*必填） | 只读 |", "|---|---|---|---|"]
for tool in tools:
 schema=tool['inputSchema']; required=set(schema.get('required',[]))
 args=', '.join('`'+k+'`'+('*' if k in required else '') for k in schema.get('properties',{})) or '—'
 description=tool['description'].replace('|','/').replace('\n',' ')
 rows.append('| `'+tool['name']+'` | '+description+' | '+args+' | '+('是' if tool['annotations']['readOnlyHint'] else '否')+' |')
rows += ['', '## 兼容别名', '', '别名仍可调用，tools/list 只暴露规范名，减少重复选择。', '', '| 旧名 | 规范名 |', '|---|---|']
for alias,name in ALIASES.items(): rows.append('| `'+alias+'` | `'+name+'` |')
(root/'docs/TOOLS.md').write_text('\n'.join(rows)+'\n',encoding='utf8')
(root/'docs/tools.json').write_text(json.dumps(tools,ensure_ascii=False,indent=2)+'\n',encoding='utf8')
print(f'{len(tools)} canonical tools generated')

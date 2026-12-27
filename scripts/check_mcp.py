"""Verify the package over stdio. --live adds read-only calls to one running NX session."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
SURFACES = {'nx_four_point_surface', 'nx_styled_sweep', 'nx_studio_surface', 'nx_curve_mesh'}
# These tools exist in the registry but are only visible after loading groups.
REGISTRY_REQUIRED = SURFACES | {'nx_batch','nx_undo','nx_job','nx_doctor','nx_query','nx_extension','nx_run_journal','nx_api_search'}
# These tools must be visible in the initial L0 tools/list response.
L0_REQUIRED = {'nx_status','nx_doctor','nx_query','nx_bodies','nx_features',
               'nx_locations','nx_run_journal','nx_api_search','nx_api_member',
               'nx_tools_load','nx_tools_unload','nx_undo'}


def verify(server, live=False, nx_base=None):
    messages = [
        {"id": 1, "method": "initialize",
         "params": {"protocolVersion": "2024-11-05", "capabilities": {},
                    "clientInfo": {"name": "nx-check", "version": "1"}}},
        {"method": "notifications/initialized"},
        # First tools/list: should return only L0 tools
        {"id": 2, "method": "tools/list"},
        # Load the 毛坯 group to test progressive disclosure
        {"id": 3, "method": "tools/call", "params": {"name": "nx_tools_load", "arguments": {"group": "毛坯"}}},
        # Second tools/list: should include L0 + 毛坯 tools
        {"id": 4, "method": "tools/list"},
        # Unload all groups
        {"id": 5, "method": "tools/call", "params": {"name": "nx_tools_unload", "arguments": {"all": True}}},
        {"id": 6, "method": "tools/call", "params": {"name": "nx_locations", "arguments": {}}},
    ]
    if live:
        messages.append({"id": 7, "method": "tools/call", "params": {"name": "nx_status", "arguments": {}}})
    lines = [json.dumps({"jsonrpc": "2.0", **msg}) for msg in messages]
    env = os.environ.copy()
    if nx_base:
        env["NX_MCP_NX_BASE"] = str(Path(nx_base).resolve())
    result = subprocess.run([sys.executable, "-B", str(server)], input="\n".join(lines)+"\n",
                            text=True, encoding="utf-8", capture_output=True, env=env, timeout=200)
    if result.returncode:
        raise RuntimeError(result.stderr)
    replies = [json.loads(line) for line in result.stdout.splitlines() if line.strip()]
    replies = [item for item in replies if 'id' in item]
    expected_ids = [m['id'] for m in messages if 'id' in m]
    if [item.get('id') for item in replies] != expected_ids:
        raise RuntimeError('Unexpected JSON-RPC response sequence')

    info = replies[0]['result']['serverInfo']
    l0_tools = replies[1]['result']['tools']
    l0_names = {t['name'] for t in l0_tools}
    # Verify L0 tools only
    if not L0_REQUIRED.issubset(l0_names):
        missing = L0_REQUIRED - l0_names
        raise RuntimeError(f'Missing required L0 tools: {missing}')
    if len(l0_tools) > 12:
        raise RuntimeError(f'L0 should have ≤12 tools, found {len(l0_tools)}')
    # Verify annotations and descriptions on L0 tools
    for tool in l0_tools:
        if not tool.get('annotations') or not tool.get('outputSchema'):
            raise RuntimeError('Missing tool contract: ' + tool['name'])
        for key, prop in tool['inputSchema'].get('properties', {}).items():
            if not prop.get('description'):
                raise RuntimeError('Missing parameter description: ' + tool['name'] + '.' + key)

    # Verify group load increases visible count
    load_result = json.loads(replies[2]['result']['content'][0]['text'])
    if not load_result['ok']:
        raise RuntimeError('nx_tools_load failed: ' + str(load_result.get('error')))
    extended_tools = replies[3]['result']['tools']
    if len(extended_tools) <= len(l0_tools):
        raise RuntimeError(f'Tools/list after group load should grow; got {len(extended_tools)}')
    if 'nx_block' not in {t['name'] for t in extended_tools}:
        raise RuntimeError('nx_block not visible after loading 毛坯 group')

    if not replies[0]['result'].get('instructions'):
        raise RuntimeError('Missing initialize instructions')
    print(f"{info['name']} {info['version']} | L0: {len(l0_tools)} | +毛坯: {len(extended_tools)} | annotations/params verified")
    locations = json.loads(replies[5]['result']['content'][0]['text'])['data']
    print("NX target:", locations['nx_base'] or 'unresolved')
    if nx_base and os.path.normcase(locations['nx_base']) != os.path.normcase(env['NX_MCP_NX_BASE']):
        raise RuntimeError("Target path mismatch. Check NXBIN/ugraf.exe")
    if live:
        status = replies[6]['result']
        state = json.loads(status['content'][0]['text'])['data']
        if status.get('isError') or state.get('connected') is not True or state.get('bridge') != 'cpp_native':
            raise RuntimeError(state)
        print("Connected to cpp_native. Work part:", state.get('part', ''))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument('--server', type=Path, default=ROOT / '02_MCP_Server' / 'nx_mcp_server.py')
    parser.add_argument('--nx-base', help='NX root containing NXBIN and UGII')
    parser.add_argument('--live', action='store_true', help='Also call nx_status')
    options = parser.parse_args()
    verify(options.server.resolve(strict=True), options.live, options.nx_base)
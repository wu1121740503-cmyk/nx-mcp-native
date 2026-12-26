"""Verify the package over stdio. --live adds read-only calls to one running NX session."""

import argparse

import json

import os

from pathlib import Path

import subprocess

import sys



ROOT = Path(__file__).resolve().parents[1]

SURFACES = {'nx_four_point_surface', 'nx_styled_sweep', 'nx_studio_surface', 'nx_curve_mesh'}





def verify(server, live=False, nx_base=None):

    messages = [

        {"id": 1, "method": "initialize",

         "params": {"protocolVersion": "2024-11-05", "capabilities": {},

                    "clientInfo": {"name": "nx-check", "version": "1"}}},

        {"method": "notifications/initialized"},

        {"id": 2, "method": "tools/list"},

        {"id": 3, "method": "tools/call", "params": {"name": "nx_locations", "arguments": {}}},

    ]

    if live:

        messages.append({"id": 4, "method": "tools/call", "params": {"name": "nx_status", "arguments": {}}})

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

    if [item.get('id') for item in replies] != [m['id'] for m in messages if 'id' in m]:

        raise RuntimeError('Unexpected JSON-RPC response sequence')

    info = replies[0]['result']['serverInfo']

    tools = replies[1]['result']['tools']

    names = {t['name'] for t in tools}

    required = SURFACES | {'nx_batch','nx_undo','nx_job','nx_doctor','nx_query','nx_extension','nx_run_journal','nx_api_search'}

    if len(tools) != len(names) or not required.issubset(names):

        raise RuntimeError(f'Expected unique tools including {required}, found {len(names)}')

    for tool in tools:

        if not tool.get('annotations') or not tool.get('outputSchema'): raise RuntimeError('Missing tool contract: '+tool['name'])

        for key, prop in tool['inputSchema'].get('properties',{}).items():

            if not prop.get('description'): raise RuntimeError('Missing parameter description: '+tool['name']+'.'+key)

    if not replies[0]['result'].get('instructions'): raise RuntimeError('Missing initialize instructions')

    print(f"{info['name']} {info['version']} | {len(tools)} unique tools | annotations and parameter descriptions verified")

    locations = json.loads(replies[2]['result']['content'][0]['text'])['data']

    print("NX target:", locations['nx_base'] or 'unresolved')

    if nx_base and os.path.normcase(locations['nx_base']) != os.path.normcase(env['NX_MCP_NX_BASE']):

        raise RuntimeError("Target path mismatch. Check NXBIN/ugraf.exe")

    if live:

        status = replies[3]['result']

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




"""NX MCP 可复现金样例基准：实际 stdio 调用、临时零件、版本核对和原件恢复。

每次只测当前拥有文件队列的一个 NX 会话，绝不启动、切换或终止用户 NX。
NX2512、NX2612 分别连接匹配桥后运行；不能仅更改 --nx-base 冒充另一个版本。

例：
python scripts/benchmark_golden.py --nx-base "D:\\Program Files\\Siemens\\DesigncenterNX2512" \
  --server "%LOCALAPPDATA%\\nx-mcp\\nx_mcp_server.py" --allow-live-write \
  --confirm-test-code --output <报告目录> --repeat 3

只读离线预检：python scripts/benchmark_golden.py --offline --output <报告目录>
--allow-live-write 仅授权本脚本创建/修改临时测试零件。
--confirm-test-code 仅确认脚本内置金样例，不授权执行额外文件、网络或用户代码。
耗时含 MCP 传输与 NX 处理；受控代码 prepare 与 execute 分项计时，不混报。
"""
from __future__ import annotations

import argparse
import ctypes
from ctypes import wintypes
import datetime as dt
import hashlib
import json
import math
import os
from pathlib import Path
import queue
import shutil
import statistics
import subprocess
import sys
import threading
import time
import traceback
import uuid

ROOT = Path(__file__).resolve().parents[1]
READ_CODE = 'return {"args": args, "body_count": len(list(workPart.Bodies)), "body_tags": [int(body.Tag) for body in workPart.Bodies]}'
FAIL_CODE = '''builder = workPart.Features.CreateBlockFeatureBuilder(None)
try:
    builder.SetOriginAndLengths(NXOpen.Point3d(1000., 0., 0.), "5", "5", "5")
    builder.CommitFeature()
finally:
    builder.Destroy()
raise RuntimeError("NX_MCP_GOLDEN_EXPECTED_ROLLBACK")
'''


def dump(value):
    return json.dumps(value, ensure_ascii=False, indent=2, allow_nan=False) + "\n"


def process_image(pid):
    if os.name != "nt":
        raise RuntimeError("现场进程核对仅支持 Windows")
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    kernel.OpenProcess.restype = wintypes.HANDLE
    kernel.QueryFullProcessImageNameW.argtypes = [wintypes.HANDLE, wintypes.DWORD, wintypes.LPWSTR, ctypes.POINTER(wintypes.DWORD)]
    kernel.QueryFullProcessImageNameW.restype = wintypes.BOOL
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    handle = kernel.OpenProcess(0x1000, False, int(pid))
    if not handle:
        raise OSError(ctypes.get_last_error(), "不能查询桥拥有者进程")
    try:
        length = wintypes.DWORD(32768)
        buffer = ctypes.create_unicode_buffer(length.value)
        if not kernel.QueryFullProcessImageNameW(handle, 0, buffer, ctypes.byref(length)):
            raise OSError(ctypes.get_last_error(), "QueryFullProcessImageNameW")
        return Path(buffer.value).resolve()
    finally:
        kernel.CloseHandle(handle)


class Stdio:
    def __init__(self, server, nx_base, output):
        self.counter = 0
        self.lines = queue.Queue()
        self.notifications = []
        self.stderr = (output / "server-stderr.log").open("w", encoding="utf-8")
        self.trace = (output / "stdio.jsonl").open("w", encoding="utf-8")
        env = dict(os.environ, NX_MCP_NX_BASE=str(nx_base))
        self.process = subprocess.Popen([sys.executable, "-B", str(server)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=self.stderr, text=True, encoding="utf-8", env=env)
        self.reader = threading.Thread(target=self._read, daemon=True)
        self.reader.start()

    def _read(self):
        for line in self.process.stdout:
            self.lines.put(line)
        self.lines.put(None)

    def request(self, method, params=None, timeout=240):
        self.counter += 1
        number = self.counter
        request = {"jsonrpc": "2.0", "id": number, "method": method, "params": params or {}}
        self.trace.write(json.dumps({"direction": "request", "value": request}, ensure_ascii=False) + "\n")
        self.trace.flush()
        self.process.stdin.write(json.dumps(request, ensure_ascii=False) + "\n")
        self.process.stdin.flush()
        deadline = time.monotonic() + timeout
        while True:
            try:
                line = self.lines.get(timeout=max(0.001, deadline - time.monotonic()))
            except queue.Empty:
                raise TimeoutError("MCP 响应超时；不得直接重试可能仍在运行的写操作")
            if line is None:
                raise RuntimeError("MCP 服务提前退出；查看 server-stderr.log")
            reply = json.loads(line)
            self.trace.write(json.dumps({"direction": "response", "value": reply}, ensure_ascii=False) + "\n")
            self.trace.flush()
            if "id" not in reply:
                self.notifications.append(reply)
                continue
            if reply["id"] != number:
                raise RuntimeError("响应 id 不匹配：" + str(reply))
            if "error" in reply:
                raise RuntimeError(str(reply["error"]))
            return reply["result"]

    def call(self, tool, arguments=None, expect_error=False):
        reply = self.request("tools/call", {"name": tool, "arguments": arguments or {}})
        if "structuredContent" in reply:
            value = reply["structuredContent"]
        else:
            content = [item["text"] for item in reply.get("content", []) if item.get("type") == "text"]
            value = json.loads("\n".join(content))
        failed = bool(reply.get("isError")) or (isinstance(value, dict) and value.get("ok") is False)
        if expect_error:
            if not failed:
                raise AssertionError("预期失败但成功：" + tool)
            return value
        if failed:
            raise RuntimeError(tool + ": " + json.dumps(value, ensure_ascii=False))
        if isinstance(value, dict) and "data" in value and "ok" in value:
            return value["data"]
        if isinstance(value, dict) and "result" in value and "ok" in value:
            return value["result"]
        return value

    def close(self):
        self.process.stdin.close()
        try:
            self.process.wait(timeout=10)
        except subprocess.TimeoutExpired:
            # This is only the Python stdio client, never the user's NX process.
            self.process.terminate()
            self.process.wait(timeout=5)
        self.stderr.close()
        self.trace.close()


def percentile(values, fraction):
    ordered = sorted(values)
    return ordered[max(0, math.ceil(len(ordered) * fraction) - 1)]


def summarize(records):
    groups = {}
    for item in records:
        groups.setdefault(item["case"], []).append(item)
    rows = []
    for name, items in groups.items():
        values = [item["elapsed_ms"] for item in items]
        passed = sum(item["ok"] for item in items)
        rows.append({"case": name, "passed": passed, "total": len(items), "success_rate": passed / len(items), "median_ms": statistics.median(values), "p95_ms": percentile(values, .95), "max_ms": max(values)})
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--server", type=Path, default=ROOT / "02_MCP_Server/nx_mcp_server.py")
    parser.add_argument("--nx-base", type=Path, default=Path(r"D:\Program Files\Siemens\DesigncenterNX2512"))
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--repeat", type=int, default=3)
    parser.add_argument("--allow-live-write", action="store_true")
    parser.add_argument("--confirm-test-code", action="store_true")
    parser.add_argument("--offline", action="store_true")
    args = parser.parse_args()
    if not 1 <= args.repeat <= 50:
        parser.error("--repeat 须在 1..50")
    if not args.offline and not (args.allow_live_write and args.confirm_test_code):
        parser.error("现场金样例必须显式给 --allow-live-write --confirm-test-code；仅授权嵌入式临时零件测试")
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    server = args.server.resolve(strict=True)
    nx_base = args.nx_base.resolve()
    records = []
    evidence = {"started_at": dt.datetime.now(dt.timezone.utc).isoformat(), "mode": "offline" if args.offline else "live_temporary_part", "server": str(server), "server_sha256": hashlib.sha256(server.read_bytes()).hexdigest(), "nx_base_requested": str(nx_base), "repeat": args.repeat, "timing_scope": "End-to-end stdio round trip including local transport and NX processing; prepare and execute measured separately; API search warmup excluded.", "records": records}

    def case(name, function):
        begin = time.perf_counter()
        row = {"case": name}
        try:
            row["result"] = function()
            row["ok"] = True
        except Exception as error:
            row.update(ok=False, error=str(error), traceback=traceback.format_exc())
        row["elapsed_ms"] = round((time.perf_counter() - begin) * 1000, 3)
        records.append(row)
        with (output / "records.jsonl").open("a", encoding="utf-8") as log:
            log.write(json.dumps(row, ensure_ascii=False) + "\n")
        print(json.dumps({key: row[key] for key in ("case", "ok", "elapsed_ms")}, ensure_ascii=False), flush=True)
        if not row["ok"]:
            raise RuntimeError(row["error"])
        return row["result"]

    client = None
    bridge = None
    original = None
    fixture = None
    opened_fixture = False
    try:
        if not args.offline:
            sys.path.insert(0, str(server.parent))
            import nx_bridge_client as bridge
            descriptor = json.loads(Path(bridge.DESC_TCP).read_text(encoding="utf-8"))
            image = process_image(descriptor["pid"])
            expected = nx_base / "NXBIN/ugraf.exe"
            if os.path.normcase(str(image)) != os.path.normcase(str(expected.resolve())):
                raise RuntimeError("当前桥拥有者 " + str(image) + " 与指定 NX 不一致；请连接匹配版本后分别运行")
            evidence["bridge_owner"] = {"pid": descriptor["pid"], "image": str(image), "descriptor": descriptor}
        client = Stdio(server, nx_base, output)
        evidence["initialize"] = case("initialize", lambda: client.request("initialize", {"protocolVersion": "2024-11-05", "clientInfo": {"name": "nx-golden-benchmark", "version": "1"}, "capabilities": {}}))
        tools = case("tools_list", lambda: client.request("tools/list"))["tools"]
        names = {tool["name"] for tool in tools}
        if len(names) != len(tools):
            raise AssertionError("工具重名")
        evidence["tools"] = len(tools)
        evidence["tool_schema_sha256"] = hashlib.sha256(dump(tools).encode()).hexdigest()
        (output / "tools.json").write_text(dump(tools), encoding="utf-8")
        queries = [("nx_api_search", {"query": "EdgeBlendBuilder", "limit": 6}), ("nx_api_member", {"name": "NXOpen.Features.EdgeBlendBuilder", "language": "python", "limit": 8}), ("nx_api_pattern", {"query": "回滚"}), ("nx_uf_doc", {"query": "UF_MODL_ask_face_props"})]
        for tool, query in queries:
            client.call(tool, query)  # warmup, not included in timing rows
        for _ in range(args.repeat):
            for tool, query in queries:
                def lookup(tool=tool, query=query):
                    result = client.call(tool, query)
                    if result.get("count", len(result.get("items", result.get("results", [])))) <= 0:
                        raise AssertionError("本地 API 查询无结果")
                    return result
                case(tool, lookup)
        if not args.offline:
            def context(**values):
                payload = output / ("context-" + uuid.uuid4().hex + ".txt")
                payload.write_text("".join(str(key) + "=" + str(value) + "\n" for key, value in values.items()) or "\n", encoding="utf-8")
                reply = bridge.send("analyze", {"fn": "ProcessTools", "handler": "ProcessContext", "payload": str(payload)})
                if not reply.get("ok"):
                    raise RuntimeError("内部上下文恢复接口不可用：" + str(reply))
                return json.loads(reply["result"]["info"])

            original = context()
            evidence["original"] = original
            template = nx_base / "UGII/templates/model-plain-1-mm-template.prt"
            part_path = output / ("golden-" + uuid.uuid4().hex[:8] + ".prt")
            shutil.copyfile(template, part_path)
            case("temporary_part_open", lambda: client.call("nx_open", {"path": str(part_path)}))
            opened_fixture = True
            fixture = context()
            evidence["fixture"] = fixture

            def prepare(code=READ_CODE, permission="readonly", args_value=None):
                return client.call("nx_run_journal", {"action": "prepare", "code": code, "args": args_value or {"整数": 7, "布尔": True}, "permission": permission, "timeout": 30})

            def execute(plan, expect_error=False):
                return client.call("nx_run_journal", {"action": "execute", "approval_id": plan["approval_id"], "confirmation": plan["confirmation"], "confirmed_by": "explicit_cli_golden_fixture_authorization"}, expect_error=expect_error)

            def read_state():
                return execute(prepare())["return"]

            for iteration in range(args.repeat):
                case("fixed_block", lambda iteration=iteration: client.call("nx_block", {"x": iteration * 30, "y": 0, "z": 0, "l": 10, "w": 20, "h": 30, "name": "GOLDEN_BLOCK_" + str(iteration)}))
                plan = case("journal_prepare", prepare)
                journal = case("journal_execute", lambda: execute(plan))
                state = journal["return"]
                if state["args"] != {"整数": 7, "布尔": True} or state["body_count"] != iteration + 1:
                    raise AssertionError("args / return / 实体数量不符")
                tag = str(state["body_tags"][-1])

                def geometry():
                    value = client.call("nx_geometry_properties", {"object": tag})
                    if abs(value["volume_mm3"] - 6000) > .01 or value["face_count"] != 6 or value["edge_count"] != 12:
                        raise AssertionError("金样例长方体应为 6000 mm3、6 面、12 边：" + str(value))
                    return value
                case("exact_geometry", geometry)

                def integrity():
                    value = client.call("nx_body_check", {"body": tag})
                    if value.get("valid") is not True:
                        raise AssertionError("体检查失败：" + str(value))
                    return value
                case("body_check", integrity)
                case("draft_analysis", lambda: client.call("nx_draft_analysis", {"body": tag, "dx": 0, "dy": 0, "dz": 1, "samples_u": 3, "samples_v": 3, "face_limit": 10}))
                failure_plan = prepare(FAIL_CODE, "write")
                def expected_rollback():
                    failure = execute(failure_plan, expect_error=True)
                    details = failure.get("error", failure)
                    if details.get("rolled_back") is not True or "NX_MCP_GOLDEN_EXPECTED_ROLLBACK" not in json.dumps(details):
                        raise AssertionError("没有验证到内置故障代码的明确回滚：" + str(failure))
                    return failure
                case("expected_failure_rollback", expected_rollback)
                def verify_rollback():
                    after = read_state()
                    if after["body_count"] != state["body_count"]:
                        raise AssertionError("异常后实体数量没有回滚")
                    return after
                case("rollback_geometry_verified", verify_rollback)
    except Exception as error:
        evidence["fatal_error"] = str(error)
        evidence["fatal_traceback"] = traceback.format_exc()
    finally:
        if original and fixture:
            try:
                restored = context(activate=original["part"], close=fixture["part"])
                evidence["restored"] = restored
                evidence["original_restored"] = restored["part"] == original["part"] and restored["path"] == original["path"] and restored["modified"] == original["modified"]
                if not evidence["original_restored"]:
                    evidence["restore_error"] = "原部件路径、tag 或修改标志未恢复"
            except Exception as error:
                evidence["restore_error"] = str(error)
                evidence["original_restored"] = False
        elif not args.offline:
            evidence["original_restored"] = not opened_fixture
            if opened_fixture:
                try:
                    restored = context(activate=original["part"])
                    evidence["restored"] = restored
                    evidence["original_restored"] = restored["part"] == original["part"] and restored["path"] == original["path"] and restored["modified"] == original["modified"]
                except Exception as error:
                    evidence["restore_error"] = str(error)
        if client:
            evidence["notifications"] = client.notifications
            client.close()
        evidence["summary"] = summarize(records)
        evidence["finished_at"] = dt.datetime.now(dt.timezone.utc).isoformat()
        evidence["ok"] = not evidence.get("fatal_error") and not evidence.get("restore_error") and all(row["ok"] for row in records)
        (output / "result.json").write_text(dump(evidence), encoding="utf-8")
        lines = ["# NX MCP 金样例实测", "", "模式：" + evidence["mode"], "", "NX 路径：" + str(nx_base), "", "耗时为实际 stdio 请求到响应的毫秒数，包含传输与 NX 处理；prepare 与 execute 分开计时。API 查询预热不计入。无内置工具对照基准，未进行虚构对比。", "", "| 样例 | 成功/总数 | 成功率 | 中位 ms | P95 ms | 最大 ms |", "| --- | ---: | ---: | ---: | ---: | ---: |"]
        for row in evidence["summary"]:
            lines.append("| {case} | {passed}/{total} | {rate:.1f}% | {median_ms:.3f} | {p95_ms:.3f} | {max_ms:.3f} |".format(**row, rate=row["success_rate"] * 100))
        lines += ["", "原部件恢复：" + str(evidence.get("original_restored", "离线未修改")), "", "完整输入输出见 stdio.jsonl，原始结果见 result.json，失败诊断见 server-stderr.log。"]
        if evidence.get("fatal_error"):
            lines += ["", "本次未通过：" + evidence["fatal_error"]]
        (output / "实测表.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
        print(dump({"ok": evidence["ok"], "output": str(output), "passed": sum(row["ok"] for row in records), "total": len(records), "original_restored": evidence.get("original_restored")}))
    return 0 if evidence["ok"] else 1


if __name__ == "__main__":
    raise SystemExit(main())

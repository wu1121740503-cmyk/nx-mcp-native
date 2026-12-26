"""NX 2.3 public-stdio integration; explicitly isolated disposable-part fixture.



Run only after the shared NX session is released by other test workers. Never

changes the user's part; ProcessContext is used solely to restore/close fixture.

"""

from pathlib import Path

import argparse

import json

import os

import queue

import shutil

import subprocess

import sys

import threading

import time

import traceback

import uuid



PACKAGE = Path(__file__).resolve().parents[1]

WORK = PACKAGE / 'build' / 'validation'

sys.path.insert(0, str(PACKAGE / "02_MCP_Server"))

import nx_bridge_client as bridge





class Stdio:

    def __init__(self, directory, nx_base, server=None):

        self.directory = Path(directory)

        self.directory.mkdir(parents=True, exist_ok=True)

        self.extensions = self.directory / ("extensions-" + uuid.uuid4().hex[:8])

        self.extensions.mkdir(exist_ok=True)

        self.received, self.errors = [], []

        self.responses = {}

        self.condition = threading.Condition()

        self.write_lock = threading.Lock()

        self.number = 0

        env = dict(os.environ, NX_MCP_NX_BASE=str(nx_base), NX_MCP_STATE_DIR=str(self.directory / "state"),

                   NX_MCP_EXTENSIONS_DIR=str(self.extensions), NX_MCP_EXECUTION_DIR=str(self.directory / "executions"))

        self.process = subprocess.Popen([sys.executable, "-B", str(server or PACKAGE / "02_MCP_Server" / "nx_mcp_server.py")],

            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, encoding="utf8", text=True, env=env)

        threading.Thread(target=self._reader, daemon=True).start()

        threading.Thread(target=self._stderr, daemon=True).start()



    def _reader(self):

        for line in self.process.stdout:

            try:

                message = json.loads(line)

            except Exception:

                self.errors.append(line)

                continue

            with self.condition:

                self.received.append(message)

                if "id" in message:

                    self.responses[message["id"]] = message

                self.condition.notify_all()



    def _stderr(self):

        self.errors.extend(self.process.stderr)



    def request(self, method, params=None, timeout=90):

        with self.write_lock:

            self.number += 1

            number = self.number

            self.process.stdin.write(json.dumps({"jsonrpc": "2.0", "id": number, "method": method, "params": params or {}}, ensure_ascii=False) + "\n")

            self.process.stdin.flush()

        deadline = time.monotonic() + timeout

        with self.condition:

            while number not in self.responses:

                remaining = deadline - time.monotonic()

                if remaining <= 0:

                    raise TimeoutError("stdio request timed out: " + method)

                self.condition.wait(min(remaining, 1))

                if self.process.poll() is not None and number not in self.responses:

                    raise RuntimeError("stdio process exited: " + "".join(self.errors[-5:]))

            response = self.responses.pop(number)

        if "error" in response:

            raise RuntimeError(response["error"])

        return response["result"]



    def call(self, name, arguments=None, expect=True, token=None, timeout=90):

        params = {"name": name, "arguments": arguments or {}}

        if token is not None:

            params["_meta"] = {"progressToken": token}

        response = self.request("tools/call", params, timeout)

        body = response.get("structuredContent") or json.loads(response["content"][0]["text"])

        assert set(body) == {"ok", "data", "meta", "error"}, body

        assert body["ok"] is expect, (name, body)

        assert response["isError"] is not expect, response

        return body



    def wait_notification(self, predicate, since=0, timeout=10):

        deadline = time.monotonic() + timeout

        with self.condition:

            while True:

                for message in self.received[since:]:

                    if "method" in message and predicate(message):

                        return message

                remaining = deadline - time.monotonic()

                if remaining <= 0:

                    raise TimeoutError("expected MCP notification did not arrive")

                self.condition.wait(min(remaining, 1))



    def wait_job(self, job_id, timeout=120):

        deadline = time.monotonic() + timeout

        while time.monotonic() < deadline:

            record = self.call("nx_job", {"action": "result", "job_id": job_id})["data"]

            if record["status"] not in {"queued", "running"}:

                return record

            time.sleep(0.05)

        raise TimeoutError("job did not terminate: " + job_id)



    def close(self):

        self.process.stdin.close()

        self.process.wait(timeout=90)

        (self.directory / "stdio-messages.json").write_text(json.dumps(self.received, ensure_ascii=False, indent=2), encoding="utf8")

        (self.directory / "stdio-stderr.txt").write_text("".join(self.errors), encoding="utf8")





def raw_context(directory, **arguments):

    path = Path(directory) / ("context-" + uuid.uuid4().hex + ".txt")

    path.write_text("".join("%s=%s\n" % (key, value) for key, value in arguments.items()) or "\n", encoding="utf8")

    response = bridge.send("analyze", {"fn": "ProcessTools", "handler": "ProcessContext", "payload": str(path)})

    assert response["ok"], response

    return json.loads(response["result"]["info"])





def block(name, x=0):

    return {"tool": "nx_block", "arguments": {"x": x, "y": 0, "z": 0, "l": 10, "w": 20, "h": 30, "name": name}}





def run(directory, nx_base):

    directory = Path(directory).resolve()

    directory.mkdir(parents=True, exist_ok=True)

    checks, evidence = [], {}

    client, fixture, original, restored = None, None, None, None



    def check(value, name):

        assert value, name

        checks.append(name)

        print(json.dumps({"passed": len(checks), "check": name}, ensure_ascii=False), flush=True)



    def bodies():

        return client.call("nx_bodies")["data"]



    try:

        original = raw_context(directory)

        client = Stdio(directory, nx_base)

        initialized = client.request("initialize", {"protocolVersion": "2025-06-18", "clientInfo": {"name": "upgrade23_live", "version": "1"}})

        check("instructions" in initialized and initialized["serverInfo"]["version"] == "2.3.0", "initialize SOP and version")

        listing = client.request("tools/list")["tools"]

        names = {tool["name"] for tool in listing}

        check(len(names) == len(listing) and all(tool.get("annotations") for tool in listing), "unique canonical tools and annotations")

        check(all(tool.get("outputSchema") for tool in listing), "structured output schema")

        check(all(prop.get("description") for tool in listing for prop in tool["inputSchema"].get("properties", {}).values()), "parameter description coverage")

        evidence["tool_count"] = len(listing)

        evidence["doctor"] = client.call("nx_doctor", {"deep": False})

        check(bool(evidence["doctor"]["data"]["checks"]), "doctor returns component checks")



        # Watcher must notice manifests/scripts while the MCP connection is idle.

        since = len(client.received)

        for index in range(15):

            name = "nx_user_fixture_%02d" % index

            (client.extensions / (name + ".py")).write_text("def main(args):\n    return args\n", encoding="utf8")

            (client.extensions / (name + ".json")).write_text(json.dumps({"name": name, "description": "临时中文扩展，不执行模型写操作。", "file": name + ".py", "permission": "readonly", "inputSchema": {"type": "object", "properties": {"备注": {"type": "string", "description": "中文备注"}}, "additionalProperties": False}}, ensure_ascii=False), encoding="utf8")

        notification = client.wait_notification(lambda m: m["method"] == "notifications/tools/list_changed", since, 10)

        listing2 = client.request("tools/list")["tools"]

        check(len(listing2) == len(listing) + 15, "more than ten user tools hot loaded")

        check(notification["method"] == "notifications/tools/list_changed", "idle manifest change notification")

        since = len(client.received)

        path = client.extensions / "nx_user_fixture_00.py"

        path.write_text("def main(args):\n    return {'备注':args.get('备注',''), 'version':2}\n", encoding="utf8")

        client.wait_notification(lambda m: m["method"] == "notifications/tools/list_changed", since, 10)

        check(True, "idle script edit notification")

        plan = client.call("nx_user_fixture_00", {"备注": "临时测试"})["data"]

        check(plan["status"] == "confirmation_required", "user extension enters controlled prepare")



        testpart = directory / ("fixture_" + uuid.uuid4().hex[:8] + ".prt")

        shutil.copyfile(Path(nx_base) / "UGII" / "templates" / "model-plain-1-mm-template.prt", testpart)

        client.call("nx_open", {"path": str(testpart)})

        fixture = raw_context(directory)

        baseline = bodies()["count"]

        evidence["fixture"] = fixture



        steps = [block("REF_SOURCE"), {"tool": "nx_bodyinfo", "arguments": {"body": {"$ref": "0.data.tag", "as": "string"}}}]

        batch = client.call("nx_batch", {"name": "public batch reference", "steps": steps})["data"]

        evidence["batch"] = batch

        check(batch["count"] == 2 and batch["results"][1]["data"]["faces"] == 6, "batch references feature tag to body query")

        check(bodies()["count"] == baseline + 1, "batch commit retained body")

        client.call("nx_undo", {"mark_id": batch["transaction"]["mark_id"]})

        check(bodies()["count"] == baseline, "undo exact transaction mark")



        failed = client.call("nx_batch", {"steps": [block("ROLLBACK_BODY"), {"tool": "nx_bodyinfo", "arguments": {"body": "2147483647"}}]}, expect=False)

        evidence["failed_batch"] = failed

        check(failed["data"]["rolled_back"] and bodies()["count"] == baseline, "failed batch fully rolls back prior write")

        forbidden = client.call("nx_batch", {"steps": [{"tool": "nx_save"}]}, expect=False)

        check(bool(forbidden["error"]["hint"]), "batch rejects disk saves")



        # Generate content for read-only paging without leaving it in user parts.

        content = client.call("nx_batch", {"steps": [block("QUERY_A"), block("QUERY_B", 30)]})["data"]

        typed = bodies()

        check(type(typed["count"]) is int and all(type(row["tag"]) is int for row in typed["items"]), "body numeric types and row structure")

        queries = {}

        for kind in ("expressions", "attributes", "assembly", "bom", "diagnostics", "layers", "dependencies"):

            queries[kind] = client.call("nx_query", {"kind": kind, "limit": 2})

        evidence["queries"] = queries

        check(all(response["meta"]["read_only"] for response in queries.values()), "seven read-only query families")

        page = client.call("nx_query", {"kind": "expressions", "limit": 1, "offset": 1, "fields": ["tag", "name", "value"]})

        check(page["meta"]["offset"] == 1 and all(set(row) <= {"tag", "name", "value"} for row in page["data"]["items"]), "query paging and field projection")

        invalid = client.call("nx_query", {"kind": "expressions", "fields": ["__class__"]}, expect=False)

        check(bool(invalid["error"]["hint"]), "query rejects non-whitelisted fields")

        client.call("nx_undo", {"mark_id": content["transaction"]["mark_id"]})



        # Long enough to observe actual notifications; the second job stays queued.

        token = "public-success-" + uuid.uuid4().hex

        start = len(client.received)

        running = client.call("nx_job", {"action": "submit", "tool": "nx_batch", "arguments": {"steps": [block("JOB_%d" % i, i * 30) for i in range(4)]}}, token=token)["data"]

        queued = client.call("nx_job", {"action": "submit", "tool": "nx_block", "arguments": block("MUST_NOT_RUN", 300)["arguments"]})["data"]

        client.call("nx_job", {"action": "cancel", "job_id": queued["job_id"]})

        result = client.wait_job(running["job_id"])

        queued_result = client.wait_job(queued["job_id"])

        client.wait_notification(lambda m: m["method"] == "notifications/progress" and m["params"]["progressToken"] == token and m["params"]["progress"] == 4, start, 10)

        check(result["status"] == "succeeded", "asynchronous batch succeeds")

        check(queued_result["status"] == "cancelled", "queued job cancellation prevents execution")

        progress = [m["params"] for m in client.received[start:] if m.get("method") == "notifications/progress" and m["params"]["progressToken"] == token]

        check(progress and max(p["progress"] for p in progress) == 4, "asynchronous progress reaches total")

        evidence["job_success"] = result

        evidence["progress"] = progress

        mark = result["result"]["data"]["transaction"]["mark_id"]

        client.call("nx_undo", {"mark_id": mark})

        check(bodies()["count"] == baseline, "job batch remains undoable")



        token = "public-cancel-" + uuid.uuid4().hex

        start = len(client.received)

        running = client.call("nx_job", {"action": "submit", "tool": "nx_batch", "arguments": {"steps": [block("CANCEL_%d" % i, i * 30) for i in range(12)]}}, token=token)["data"]

        client.wait_notification(lambda m: m["method"] == "notifications/progress" and m["params"]["progressToken"] == token and m["params"]["progress"] >= 1, start, 30)

        client.call("nx_job", {"action": "cancel", "job_id": running["job_id"]})

        cancelled = client.wait_job(running["job_id"])

        evidence["job_cancelled"] = cancelled

        check(cancelled["status"] == "cancelled" and cancelled["result"]["data"]["rolled_back"], "running batch cancellation reports rollback")

        check(bodies()["count"] == baseline, "running cancelled batch leaves baseline geometry")

        saved = json.loads((directory / "state" / "jobs" / (running["job_id"] + ".json")).read_text(encoding="utf8"))

        check(saved["status"] == "cancelled", "job terminal state persisted")

        evidence["baseline_body_count"] = baseline

    except BaseException:

        evidence["failure"] = traceback.format_exc()

        raise

    finally:

        # This API path never saves the user's original part or the fixture.

        if client and client.process.poll() is None:

            active = client.call("nx_job", {"action": "list", "limit": 100})["data"]["items"]

            for record in active:

                if record["status"] in {"queued", "running"}:

                    client.call("nx_job", {"action": "cancel", "job_id": record["job_id"]})

                    client.wait_job(record["job_id"])

        if original:

            restored = raw_context(directory, activate=original["part"], **({"close": fixture["part"]} if fixture else {}))

            assert restored["path"] == original["path"] and restored["modified"] == original["modified"], (original, restored)

            checks.append("original part restored with original modified state")

        if client:

            client.close()

        evidence.update(passed=len(checks), checks=checks, original=original, restored=restored)

        (directory / "validation.json").write_text(json.dumps(evidence, ensure_ascii=False, indent=2), encoding="utf8")

    return evidence





if __name__ == "__main__":

    parser = argparse.ArgumentParser()

    parser.add_argument("--nx-base", default=r"D:\Program Files\Siemens\DesigncenterNX2512")

    parser.add_argument("--output", default=str(WORK / "upgrade23-live"))

    parser.add_argument("--allow-live-write", action="store_true", help="确认只在临时零件运行内置回归，最后恢复原件")

    options = parser.parse_args()

    if not options.allow_live_write: parser.error("必须显式传 --allow-live-write 才能打开和修改临时测试零件")

    result = run(options.output, options.nx_base)

    print(json.dumps({"passed": result["passed"], "checks": result["checks"]}, ensure_ascii=False, indent=2))


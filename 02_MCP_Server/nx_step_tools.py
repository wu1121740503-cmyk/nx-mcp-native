"""Durable step receipts and acknowledgement between synchronous NX writes."""
import json
from pathlib import Path
import sqlite3
import time
import uuid

import nx_journal_tools as journals
import nx_runtime_tools as runtime

TOOL = {
    "name": "nx_step",
    "description": "逐步建模回执。status 查看最近步骤；读回并向用户汇报后，用 ack 和 step_id 确认该步。下一写步在确认前被拒绝。窗口可被其他应用遮挡。",
    "inputSchema": {"type": "object", "additionalProperties": False, "properties": {
        "action": {"type": "string", "enum": ["status", "ack", "recover"], "default": "status", "description": "status 读回状态；ack 确认该步；recover 在检查异常后的当前模型后恢复回执。"},
        "step_id": {"type": "string", "description": "写调用 meta.step 返回的步骤编号，ack/recover 时必填。"},
        "state_revision": {"type": "string", "description": "显式接受手动变化或恢复异常回执时，原样提交 status 最新读回的 current.state_revision。"}}},
}


class StepError(RuntimeError):
    def __init__(self, code, message):
        super().__init__(message)
        self.code = code


def _database():
    runtime.STATE.mkdir(parents=True, exist_ok=True)
    connection = sqlite3.connect(runtime.STATE / "steps.sqlite", timeout=10)
    connection.execute("CREATE TABLE IF NOT EXISTS steps (pid INTEGER PRIMARY KEY, card TEXT NOT NULL)")
    return connection


def _store(pid, card):
    with _database() as connection:
        connection.execute("INSERT OR REPLACE INTO steps VALUES (?,?)", (pid, json.dumps(card, ensure_ascii=False)))
    connection.close()
    runtime.log_event("model_step", **card)


def latest(pid):
    connection = _database()
    try:
        row = connection.execute("SELECT card FROM steps WHERE pid=?", (pid,)).fetchone()
        return json.loads(row[0]) if row else None
    finally:
        connection.close()


def observe(binding, refresh=False, previous_features=()):
    source = Path(__file__).with_name("nx_step_runtime.py").read_text(encoding="utf-8")
    source += "\nimport json\nprint(json.dumps(capture(theSession, %r, %r, %r)))\n" % (
        binding["ui_thread_id"], refresh, list(previous_features))
    response = journals._execute({"code": source, "undo_mark": False,
                                  "rollback_on_error": False, "update": False, "wait": 20})
    if not response.get("ok"):
        raise StepError("STEP_READBACK_FAILED", str(response.get("error")))
    state = json.loads(response["result"]["stdout"])
    if state["pid"] != binding["pid"]:
        raise StepError("NX_INSTANCE_MISMATCH", "NX 返回 PID 与绑定实例不一致；请检查是否有多个桥共用队列")
    return state


def open_part(path):
    source = Path(__file__).with_name("nx_step_runtime.py").read_text(encoding="utf-8")
    source += "\nimport json\nprint(json.dumps(activate_part(theSession, %r)))\n" % path
    response = journals._execute({"code": source, "undo_mark": False,
                                  "rollback_on_error": False, "update": False, "wait": 30})
    if not response.get("ok"):
        return response
    return {"ok": True, "data": json.loads(response["result"]["stdout"])}


def call(args, binding):
    with runtime.model_lock():
        card = latest(binding["pid"])
        if args.get("action", "status") == "status":
            state = observe(binding) if card and card["status"] != "acknowledged" else None
            current = {k: state[k] for k in ("part_tag", "counts", "state_revision")} if state else None
            return {"ok": True, "data": {"step": card, "current": current}}
        if not card or args.get("step_id") != card["step_id"]:
            raise StepError("STEP_ID_MISMATCH", "请读取 nx_step status 并确认对应的 step_id")
        if card["status"] == "acknowledged":
            return {"ok": True, "data": {"step": card}}
        if args.get("action") == "recover":
            state = observe(binding, refresh=True)
            if args.get("state_revision") != state["state_revision"]:
                raise StepError("STEP_STATE_CHANGED", "恢复前先读取 nx_step status 并核对当前模型，再提交其 state_revision")
            card.update(status="awaiting_ack", state_revision=state["state_revision"],
                        counts_after=state["counts"], part_tag=state["part_tag"],
                        recovered_after_inspection=True)
            _store(binding["pid"], card)
            return {"ok": True, "data": {"step": card}}
        if card["status"] != "awaiting_ack":
            raise StepError("STEP_UNRESOLVED", "该步骤终态尚不明确；请先检查 NX 与执行结果，保留回执供恢复")
        state = observe(binding)
        if state["state_revision"] != card["state_revision"]:
            if args.get("state_revision") != state["state_revision"]:
                raise StepError("STEP_STATE_CHANGED", "部件已在步骤后变化；先 status 读回，再提交当前 state_revision 显式确认变化")
            card.update(state_revision=state["state_revision"], counts_after=state["counts"],
                        part_tag=state["part_tag"], reviewed_external_change=True)
        card.update(status="acknowledged", acknowledged_at=time.time())
        _store(binding["pid"], card)
        return {"ok": True, "data": {"step": card}}


def execute(name, args, binding, operation):
    """Hold the cross-client model lock through execution, refresh and read-back."""
    with runtime.model_lock():
        pending = latest(binding["pid"])
        if pending and pending["status"] != "acknowledged":
            raise StepError("STEP_ACK_REQUIRED", "先读回并汇报步骤 %s，再调用 nx_step ack；下一写步已暂停" % pending["step_id"])
        before = observe(binding)
        card = {"step_id": uuid.uuid4().hex, "tool": name, "pid": binding["pid"],
                "status": "running", "started_at": time.time(),
                "counts_before": before["counts"], "part_before": before["part_tag"]}
        _store(binding["pid"], card)
        started = time.perf_counter()
        try:
            response = operation()
            # A timed-out request can still be executing. Keep the gate closed.
            error = response.get("error") or {}
            if "TIMEOUT" in str(error.get("code", "")) or error.get("wait_timed_out"):
                raise StepError("STEP_UNRESOLVED", "NX 写请求等待超时；先查询其终态，避免重复建模")
            payload = response.get("data", response.get("result")) or {}
            summary = payload.get("write_summary", {}) if isinstance(payload, dict) else {}
            if (summary.get("body_check") or {}).get("passed") is False:
                mark = summary.get("undo_mark")
                if mark is None:
                    raise StepError("STEP_CHECK_FAILED", "几何检查失败且缺少撤销点；请检查 NX 当前状态")
                runtime.control("rollback", mark_id=mark, part_tag=before["part_tag"])
                response = {"ok": False, "error": {"code": "STEP_CHECK_FAILED",
                            "message": "NX body consistency check failed", "rolled_back": True,
                            "hint": "当前步已回滚；调整输入几何后重新审批该步"}}
            after = observe(binding, refresh=True, previous_features=before["feature_tags"])
            card.update(status="awaiting_ack", ok=bool(response.get("ok")),
                        elapsed_ms=round((time.perf_counter() - started) * 1000, 3),
                        counts_after=after["counts"],
                        delta={k: after["counts"][k] - before["counts"][k] for k in before["counts"]},
                        created_features=after["created_features"],
                        part_tag=after["part_tag"], display_part_tag=after["display_part_tag"],
                        native_thread_id=after["native_thread_id"], view_refreshed=after["view_refreshed"],
                        body_check=summary.get("body_check"),
                        undo_mark=summary.get("undo_mark"), state_revision=after["state_revision"])
            _store(binding["pid"], card)
            response.setdefault("meta", {})["step"] = card
            return response
        except Exception as error:
            card.update(status="unresolved", error=str(error))
            _store(binding["pid"], card)
            raise

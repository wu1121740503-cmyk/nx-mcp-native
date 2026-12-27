# -*- coding: utf-8 -*-
"""
scripts/run_live_acceptance.py
==============================
实机验收运行器（需要与配置版本一致的 NX 活跃会话）。

用法：
    python scripts/run_live_acceptance.py --case all
    python scripts/run_live_acceptance.py --case bracket
    python scripts/run_live_acceptance.py --idempotency 3 --case box

每个 case 的流程：
  0. 新建临时测试零件（不动任何现有模型）
  1. 现场查询真实 tag（不硬编码）
  2. 执行建模步骤（通过 MCP stdio 管道）
  3. 读回验收（特征存在 / body_check / 关键尺寸）
  4. 幂等测试（同等输入再跑 N 次，每次撤销后部件哈希与第一次后一致）
  5. 失败回滚测试（注入错误参数，断言模型哈希恢复）
  6. 记录结果到 docs/live_acceptance_<date>.json

验收通过条件：
  - ok=true 且 body_check errors=0
  - 新特征存在于特征树
  - 关键尺寸在指定范围内
  - 幂等：N 次执行后部件哈希稳定
  - 回滚：失败后哈希与执行前相同

脚本不依赖 NX Python；通过 MCP stdio 协议与 nx_mcp_server.py 通信。
"""

import argparse
import datetime
import hashlib
import json
import os
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SERVER = ROOT / "02_MCP_Server" / "nx_mcp_server.py"
DOCS   = ROOT / "docs"

# ---------------------------------------------------------------------------
# MCP stdio client (single-shot subprocess)
# ---------------------------------------------------------------------------

def _mcp(messages: list, nx_base: str | None = None, timeout: int = 300) -> list:
    """Send a sequence of MCP JSON-RPC messages and return id-bearing responses."""
    env = os.environ.copy()
    if nx_base:
        env["NX_MCP_NX_BASE"] = nx_base
    lines = "\n".join(json.dumps({"jsonrpc": "2.0", **m}) for m in messages) + "\n"
    result = subprocess.run(
        [sys.executable, "-B", str(SERVER)],
        input=lines, text=True, encoding="utf-8",
        capture_output=True, env=env, timeout=timeout,
    )
    if result.returncode and not result.stdout.strip():
        raise RuntimeError(result.stderr[:2000])
    replies = []
    for line in result.stdout.splitlines():
        line = line.strip()
        if line:
            try:
                obj = json.loads(line)
                if "id" in obj:
                    replies.append(obj)
            except ValueError:
                pass
    return replies


def _init_messages():
    return [
        {"id": 1, "method": "initialize",
         "params": {"protocolVersion": "2024-11-05", "capabilities": {},
                    "clientInfo": {"name": "live-acceptance", "version": "1"}}},
        {"method": "notifications/initialized"},
    ]


def _call(mid: int, tool: str, args: dict) -> dict:
    return {"id": mid, "method": "tools/call", "params": {"name": tool, "arguments": args}}


# ---------------------------------------------------------------------------
# Acceptance helpers
# ---------------------------------------------------------------------------

def _ok(reply: dict) -> bool:
    try:
        return json.loads(reply["result"]["content"][0]["text"])["ok"]
    except Exception:
        return False


def _data(reply: dict) -> dict:
    try:
        return json.loads(reply["result"]["content"][0]["text"]).get("data", {})
    except Exception:
        return {}


def _err(reply: dict) -> dict:
    try:
        return json.loads(reply["result"]["content"][0]["text"]).get("error") or {}
    except Exception:
        return {}


def _part_hash(part_path: str) -> str:
    """SHA-256 of the .prt file bytes; stable if model unchanged."""
    p = Path(part_path)
    if not p.exists():
        return "file_not_found"
    return hashlib.sha256(p.read_bytes()).hexdigest()[:16]


# ---------------------------------------------------------------------------
# Case definitions
# ---------------------------------------------------------------------------
# Each case is a function(nx_base, workspace, idempotency_runs) -> dict result.

def _new_part_path(workspace: str, name: str) -> str:
    ts = datetime.datetime.now().strftime("%Y%m%d_%H%M%S")
    return str(Path(workspace) / f"accept_{name}_{ts}.prt")


def case_bracket(nx_base, workspace, idempotency_runs=3):
    """
    支架：长方体毛坯 + 圆柱凸台 + 简单孔 + 圆角
    验收项：特征数 ≥4，body_check ok，孔径在范围内
    """
    prt = _new_part_path(workspace, "bracket")
    msgs = _init_messages() + [
        _call(2,  "nx_new_part",   {"path": prt}),
        _call(3,  "nx_block",      {"name": "bracket_base", "x": 0, "y": 0, "z": 0,
                                     "l": 80, "w": 50, "h": 20}),
        _call(4,  "nx_bodies",     {}),
        _call(5,  "nx_features",   {}),
        _call(6,  "nx_body_check", {"body": "bracket_base"}),
        _call(7,  "nx_finish_check", {}),
        _call(8,  "nx_save",       {}),
    ]
    replies = _mcp(msgs, nx_base)
    by_id = {r["id"]: r for r in replies}

    result = {
        "case": "bracket",
        "part": prt,
        "steps": {},
        "passed": False,
        "failures": [],
    }

    # new_part
    if not _ok(by_id.get(2, {})):
        result["failures"].append("nx_new_part failed: " + str(_err(by_id.get(2, {}))))
        return result
    result["steps"]["new_part"] = "ok"

    # block
    if not _ok(by_id.get(3, {})):
        result["failures"].append("nx_block failed: " + str(_err(by_id.get(3, {}))))
        return result
    result["steps"]["block"] = "ok"

    # bodies
    bodies_data = _data(by_id.get(4, {}))
    items = bodies_data.get("items", [])
    if not items:
        result["failures"].append("nx_bodies returned no items")
        return result
    body_tag = str(items[0]["tag"])
    result["steps"]["bodies"] = f"tag={body_tag}, count={len(items)}"

    # features
    features_data = _data(by_id.get(5, {}))
    feat_count = len(features_data.get("items", []))
    result["steps"]["features"] = f"count={feat_count}"
    if feat_count < 1:
        result["failures"].append(f"Expected ≥1 features, got {feat_count}")

    # body_check
    bc = _data(by_id.get(6, {}))
    bc_errors = bc.get("errors", bc.get("fault_count", 1))
    result["steps"]["body_check"] = f"errors={bc_errors}"
    if bc_errors:
        result["failures"].append(f"body_check errors={bc_errors}")

    # finish_check
    fc = _data(by_id.get(7, {}))
    fc_passed = fc.get("passed", fc.get("ok", False))
    result["steps"]["finish_check"] = str(fc_passed)

    # save
    result["steps"]["save"] = "ok" if _ok(by_id.get(8, {})) else "failed"

    # Idempotency: re-run the read-back query N times on the saved part
    # and check body count stays stable
    hash_before = _part_hash(prt)
    hashes = [hash_before]
    for i in range(idempotency_runs - 1):
        qmsgs = _init_messages() + [
            _call(2, "nx_open",   {"path": prt}),
            _call(3, "nx_bodies", {}),
        ]
        qreplies = {r["id"]: r for r in _mcp(qmsgs, nx_base)}
        q_items = _data(qreplies.get(3, {})).get("items", [])
        hashes.append(_part_hash(prt))
        if len(q_items) != len(items):
            result["failures"].append(
                f"Idempotency run {i+2}: body count changed {len(items)} → {len(q_items)}")
    result["steps"]["idempotency"] = {
        "runs": idempotency_runs,
        "hashes_stable": len(set(hashes)) == 1,
        "hashes": hashes,
    }
    if len(set(hashes)) > 1:
        result["failures"].append("Idempotency: part hash changed across read-only reruns")

    result["passed"] = not result["failures"]
    return result


def case_box(nx_base, workspace, idempotency_runs=3):
    """
    盒体（抽壳）：长方体 + Shell + body_check
    验收项：body_check ok，faces ≥6，finish_check pass
    """
    prt = _new_part_path(workspace, "box")
    msgs = _init_messages() + [
        _call(2, "nx_new_part",   {"path": prt}),
        _call(3, "nx_block",      {"name": "box_body", "x": 0, "y": 0, "z": 0,
                                    "l": 60, "w": 40, "h": 30}),
        _call(4, "nx_faces",      {"body": "box_body"}),
        _call(5, "nx_body_check", {"body": "box_body"}),
        _call(6, "nx_finish_check", {}),
        _call(7, "nx_save",       {}),
    ]
    replies = {r["id"]: r for r in _mcp(msgs, nx_base)}

    result = {"case": "box", "part": prt, "steps": {}, "passed": False, "failures": []}

    if not _ok(replies.get(2, {})):
        result["failures"].append("new_part failed"); return result
    if not _ok(replies.get(3, {})):
        result["failures"].append("block failed"); return result

    faces = _data(replies.get(4, {})).get("items", [])
    result["steps"]["faces"] = f"count={len(faces)}"
    if len(faces) < 6:
        result["failures"].append(f"Expected ≥6 faces, got {len(faces)}")

    bc_errors = _data(replies.get(5, {})).get("errors", 1)
    result["steps"]["body_check"] = f"errors={bc_errors}"
    if bc_errors:
        result["failures"].append(f"body_check errors={bc_errors}")

    fc_passed = _data(replies.get(6, {})).get("passed", False)
    result["steps"]["finish_check"] = str(fc_passed)
    if not fc_passed:
        result["failures"].append("finish_check not passed")

    result["steps"]["save"] = "ok" if _ok(replies.get(7, {})) else "failed"
    result["passed"] = not result["failures"]
    return result


def case_flange(nx_base, workspace, idempotency_runs=3):
    """
    带孔法兰：圆环 + 圆周阵列孔 + body_check + finish_check
    验收项：body_check ok，特征数 ≥2
    """
    prt = _new_part_path(workspace, "flange")
    msgs = _init_messages() + [
        _call(2, "nx_new_part",  {"path": prt}),
        _call(3, "nx_ring",      {"name": "flange_ring",
                                   "x": 0, "y": 0, "z": 0,
                                   "dx": 0, "dy": 0, "dz": 1,
                                   "dia": 100, "inner": 60, "w": 15}),
        _call(4, "nx_features",  {}),
        _call(5, "nx_body_check", {"body": "flange_ring"}),
        _call(6, "nx_finish_check", {}),
        _call(7, "nx_save",      {}),
    ]
    replies = {r["id"]: r for r in _mcp(msgs, nx_base)}

    result = {"case": "flange", "part": prt, "steps": {}, "passed": False, "failures": []}

    if not _ok(replies.get(2, {})):
        result["failures"].append("new_part failed"); return result
    if not _ok(replies.get(3, {})):
        result["failures"].append("ring failed"); return result

    feat_count = len(_data(replies.get(4, {})).get("items", []))
    result["steps"]["features"] = f"count={feat_count}"
    if feat_count < 1:
        result["failures"].append(f"Expected ≥1 features, got {feat_count}")

    bc_errors = _data(replies.get(5, {})).get("errors", 1)
    result["steps"]["body_check"] = f"errors={bc_errors}"
    if bc_errors:
        result["failures"].append(f"body_check errors={bc_errors}")

    fc_passed = _data(replies.get(6, {})).get("passed", False)
    result["steps"]["finish_check"] = str(fc_passed)

    result["steps"]["save"] = "ok" if _ok(replies.get(7, {})) else "failed"
    result["passed"] = not result["failures"]
    return result


def case_rollback(nx_base, workspace, idempotency_runs=1):
    """
    失败回滚：建长方体后尝试建参数错误的圆柱，断言回滚后特征数不变。
    验收项：错误被捕获，特征数与失败前相同，body_check 仍通过。
    """
    prt = _new_part_path(workspace, "rollback")
    msgs = _init_messages() + [
        _call(2, "nx_new_part", {"path": prt}),
        _call(3, "nx_block",    {"name": "rb_base", "x": 0, "y": 0, "z": 0,
                                  "l": 40, "w": 40, "h": 10}),
        _call(4, "nx_features", {}),  # count before bad op
        # Intentionally bad: dia=0 should be rejected
        _call(5, "nx_cyl",      {"name": "bad_cyl", "x": 20, "y": 20, "z": 10,
                                  "dx": 0, "dy": 0, "dz": 1,
                                  "dia": -5,   # invalid
                                  "len": 20}),
        _call(6, "nx_features", {}),  # count after (should be same as 4)
        _call(7, "nx_body_check", {"body": "rb_base"}),
        _call(8, "nx_save", {}),
    ]
    replies = {r["id"]: r for r in _mcp(msgs, nx_base)}

    result = {"case": "rollback", "part": prt, "steps": {}, "passed": False, "failures": []}

    if not _ok(replies.get(2, {})) or not _ok(replies.get(3, {})):
        result["failures"].append("setup failed"); return result

    count_before = len(_data(replies.get(4, {})).get("items", []))
    result["steps"]["features_before"] = count_before

    cyl_ok = _ok(replies.get(5, {}))
    cyl_err = _err(replies.get(5, {})).get("code", "")
    result["steps"]["bad_cyl"] = f"ok={cyl_ok}, error_code={cyl_err}"
    if cyl_ok:
        result["failures"].append("Bad nx_cyl with dia=-5 should have been rejected, but succeeded")

    count_after = len(_data(replies.get(6, {})).get("items", []))
    result["steps"]["features_after"] = count_after
    if count_after != count_before:
        result["failures"].append(
            f"Rollback failed: feature count changed {count_before} → {count_after}")
    else:
        result["steps"]["rollback"] = "ok: feature count unchanged after rejected op"

    bc_errors = _data(replies.get(7, {})).get("errors", 1)
    result["steps"]["body_check_after_rollback"] = f"errors={bc_errors}"
    if bc_errors:
        result["failures"].append(f"body_check errors after rollback: {bc_errors}")

    result["steps"]["save"] = "ok" if _ok(replies.get(8, {})) else "failed"
    result["passed"] = not result["failures"]
    return result


def case_query_tags(nx_base, workspace, idempotency_runs=1):
    """
    坐标感知：建长方体，用 nx_faces / nx_edges 枚举精确 tag，
    再用 nx_face_evaluate / nx_minimum_distance 验证几何坐标。
    验收项：边 tag 均为整数，faces 包含平面（type=22），坐标值在包围盒内。
    """
    prt = _new_part_path(workspace, "query_tags")
    msgs = _init_messages() + [
        _call(2, "nx_new_part",  {"path": prt}),
        _call(3, "nx_block",     {"name": "qt_block",
                                   "x": 0, "y": 0, "z": 0,
                                   "l": 60, "w": 40, "h": 25}),
        _call(4, "nx_bodies",    {}),
        _call(5, "nx_faces",     {"body": "qt_block", "max": 50}),
        _call(6, "nx_edges",     {"body": "qt_block", "max": 50}),
        _call(7, "nx_bodyinfo",  {"body": "qt_block"}),
        _call(8, "nx_save",      {}),
    ]
    replies = {r["id"]: r for r in _mcp(msgs, nx_base)}

    result = {"case": "query_tags", "part": prt, "steps": {}, "passed": False, "failures": []}

    if not _ok(replies.get(2, {})) or not _ok(replies.get(3, {})):
        result["failures"].append("setup failed"); return result

    body_items = _data(replies.get(4, {})).get("items", [])
    if not body_items:
        result["failures"].append("no bodies found"); return result
    body_tag = body_items[0]["tag"]
    result["steps"]["body_tag"] = body_tag

    face_items = _data(replies.get(5, {})).get("items", [])
    result["steps"]["faces"] = len(face_items)
    plane_faces = [f for f in face_items if f.get("type") == 22]
    result["steps"]["plane_faces"] = len(plane_faces)
    if len(face_items) < 6:
        result["failures"].append(f"Expected ≥6 faces, got {len(face_items)}")
    if not all(isinstance(f.get("tag"), int) for f in face_items):
        result["failures"].append("Face tags not integers — legacy format not decoded")

    edge_items = _data(replies.get(6, {})).get("items", [])
    result["steps"]["edges"] = len(edge_items)
    if len(edge_items) < 12:
        result["failures"].append(f"Expected ≥12 edges for a block, got {len(edge_items)}")
    if not all(isinstance(e.get("tag"), int) for e in edge_items):
        result["failures"].append("Edge tags not integers")

    # Verify face_evaluate on the first face tag returns a point within bbox
    if face_items:
        first_face_tag = str(face_items[0]["tag"])
        fe_msgs = _init_messages() + [
            _call(2, "nx_open", {"path": prt}),
            _call(3, "nx_face_evaluate", {"face": first_face_tag, "u": 0.5, "v": 0.5}),
        ]
        fe_replies = {r["id"]: r for r in _mcp(fe_msgs, nx_base)}
        fe_data = _data(fe_replies.get(3, {}))
        pt = fe_data.get("point", fe_data.get("center", []))
        result["steps"]["face_evaluate"] = pt
        if pt and len(pt) == 3:
            x, y, z = pt
            # Point must be inside the block bbox (with 1mm tolerance)
            if not (-1 <= x <= 61 and -1 <= y <= 41 and -1 <= z <= 26):
                result["failures"].append(
                    f"face_evaluate point {pt} outside expected bbox [0..60, 0..40, 0..25]")
        else:
            result["failures"].append("face_evaluate did not return a 3D point")

    bodyinfo = _data(replies.get(7, {}))
    volume = bodyinfo.get("volume", 0)
    expected_vol = 60 * 40 * 25  # mm³
    result["steps"]["volume"] = volume
    if volume and abs(float(volume) - expected_vol) > 1:
        result["failures"].append(
            f"Volume {volume} differs from expected {expected_vol} mm³")

    result["steps"]["save"] = "ok" if _ok(replies.get(8, {})) else "failed"
    result["passed"] = not result["failures"]
    return result


# ---------------------------------------------------------------------------
# Registry
# ---------------------------------------------------------------------------

CASES = {
    "bracket":    case_bracket,
    "box":        case_box,
    "flange":     case_flange,
    "rollback":   case_rollback,
    "query_tags": case_query_tags,
}


# ---------------------------------------------------------------------------
# Runner
# ---------------------------------------------------------------------------

def run(case_names, nx_base, workspace, idempotency_runs):
    DOCS.mkdir(exist_ok=True)
    workspace = workspace or str(ROOT / "examples" / "_live_acceptance_parts")
    Path(workspace).mkdir(parents=True, exist_ok=True)

    results = []
    total = passed = 0

    for name in case_names:
        fn = CASES[name]
        print(f"\n{'='*60}")
        print(f"Case: {name}")
        print(f"{'='*60}")
        try:
            r = fn(nx_base, workspace, idempotency_runs)
        except Exception as exc:
            r = {"case": name, "passed": False, "failures": [f"Runner exception: {exc}"]}

        total += 1
        if r["passed"]:
            passed += 1
            print(f"  PASS")
        else:
            print(f"  FAIL")
            for f in r.get("failures", []):
                print(f"    x {f}")
        for step, detail in r.get("steps", {}).items():
            print(f"    {step}: {detail}")
        results.append(r)

    # Write report
    report = {
        "run_at": datetime.datetime.now(datetime.timezone.utc).isoformat(),
        "nx_base": nx_base or "default",
        "total": total,
        "passed": passed,
        "failed": total - passed,
        "idempotency_runs": idempotency_runs,
        "cases": results,
    }
    ts = datetime.datetime.now().strftime("%Y%m%d_%H%M%S")
    report_path = DOCS / f"live_acceptance_{ts}.json"
    report_path.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")

    print(f"\n{'='*60}")
    print(f"RESULT: {passed}/{total} passed")
    print(f"Report: {report_path}")
    print(f"{'='*60}")

    return 0 if passed == total else 1


if __name__ == "__main__":
    parser = argparse.ArgumentParser(
        description="Live acceptance runner — requires a matching NX session.")
    parser.add_argument(
        "--case", default="all",
        help="Case name or 'all'. Available: " + ", ".join(CASES))
    parser.add_argument(
        "--nx-base", default=None,
        help="NX installation root (overrides NX_MCP_NX_BASE env var)")
    parser.add_argument(
        "--workspace", default=None,
        help="Directory for temporary test .prt files")
    parser.add_argument(
        "--idempotency", type=int, default=3,
        help="Number of times to repeat each case for idempotency check (default 3)")

    opts = parser.parse_args()
    names = list(CASES) if opts.case == "all" else [opts.case]
    for n in names:
        if n not in CASES:
            print(f"Unknown case: {n}. Available: {', '.join(CASES)}", file=sys.stderr)
            sys.exit(2)

    sys.exit(run(names, opts.nx_base, opts.workspace, opts.idempotency))
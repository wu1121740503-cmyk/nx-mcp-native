# -*- coding: utf-8 -*-
"""NX client. Prefer the native file queue, with legacy TCP and journal fallback."""
import json
import os
import socket
import time
import uuid

BASE = os.path.join(os.environ["LOCALAPPDATA"], "nx-mcp")
DESC_TCP = os.path.join(BASE, "bridge-v2.json")   # C# 桥
QUEUE = os.path.join(BASE, "queue")               # Python 队列桥
STATE = os.path.join(BASE, "bridge2.json")        # 队列桥状态


def _tcp_desc():
    try:
        with open(DESC_TCP, encoding="utf-8") as f:
            d = json.load(f)
        if d.get("port") and d.get("token") and d.get("impl") != "cpp_native":
            return d
    except Exception:
        pass
    return None


def native_alive():
    try:
        with open(DESC_TCP, encoding='utf-8') as f:
            d = json.load(f)
        return d.get('impl') == 'cpp_native'
    except Exception:
        return False


def _send_native(op, args, timeout):
    cid = uuid.uuid4().hex[:10]
    os.makedirs(QUEUE, exist_ok=True)
    lines = ['op=%s' % (op[3:] if op.startswith('nx_') else op)]
    for k, v in (args or {}).items():
        lines.append('%s=%s' % (k, v))
    cmd = os.path.join(QUEUE, 'cmd-%s.txt' % cid)
    tmp = cmd + '.tmp'
    payload = "\n".join(lines) + "\n"
    with open(tmp, 'w', encoding='utf-8') as f:
        f.write(payload)
    os.replace(tmp, cmd)
    res = os.path.join(QUEUE, 'res-%s.txt' % cid)
    t0 = time.time()
    while time.time() - t0 < timeout:
        if os.path.exists(res):
            try:
                with open(res, 'rb') as f:
                    raw = f.read()
                # 桥在中文路径部件下会写入 GBK 字节；UTF-8 优先，失败回退 GBK，再兜底 replace
                try:
                    txt = raw.decode('utf-8')
                except UnicodeDecodeError:
                    try:
                        txt = raw.decode('gbk')
                    except UnicodeDecodeError:
                        txt = raw.decode('utf-8', 'replace')
                os.remove(res)
                kv = {}
                for ln in txt.splitlines():
                    if '=' in ln:
                        k, v = ln.split('=', 1)
                        kv[k.strip()] = v.strip()
                ok = kv.get('ok') == '1'
                if ok:
                    kv.pop('ok', None)
                    return {'ok': True, 'result': kv}
                return {'ok': False, 'error': {'code': 'NX_OP_FAILED', 'message': kv.get('err', txt[:200]), 'retryable': False}}
            except Exception:
                pass
        time.sleep(0.12)
    return {'ok': False, 'error': {'code': 'NX_TIMEOUT', 'message': '等了 %ds 没回应' % timeout, 'retryable': True}}


def tcp_alive():
    d = _tcp_desc()
    if not d:
        return False
    try:
        s = socket.create_connection((d["host"], d["port"]), timeout=1.5)
        s.close()
        return True
    except Exception:
        return False


def queue_alive(max_age=300):
    try:
        with open(STATE, encoding="utf-8") as f:
            d = json.load(f)
        return bool(d.get("pid")) and (time.time() - os.path.getmtime(STATE) < max_age)
    except Exception:
        return False


def mode():
    if native_alive():
        return "cpp_native"
    if tcp_alive():
        return "csharp_gui"
    return "queue" if queue_alive() else "none"


def _send_tcp(op, args, timeout):
    d = _tcp_desc()
    # 队列桥用 status/block，C# 桥用 nx_status/nx_block —— 在这里统一
    method = op if op.startswith("nx_") else "nx_" + op
    try:
        s = socket.create_connection((d["host"], d["port"]), timeout=timeout)
    except Exception as e:
        return {"ok": False, "error": {"code": "NX_BRIDGE_UNREACHABLE", "message": "连不上 C# 桥：%s" % e, "retryable": True}}
    try:
        payload = {
            "jsonrpc": "2.0",
            "id": int(time.time() * 1000) % 1000000,
            "method": method,
            "params": args or {},
            "token": d["token"],
            "protocol_version": int(d.get("protocol_version") or 1),
        }
        s.sendall((json.dumps(payload, ensure_ascii=False) + "\n").encode("utf-8"))
        s.settimeout(timeout)
        buf = b""
        while not buf.endswith(b"\n"):
            chunk = s.recv(65536)
            if not chunk:
                break
            buf += chunk
        return json.loads(buf.decode("utf-8", "replace").strip() or "{}")
    except Exception as e:
        return {"ok": False, "error": {"code": "NX_BRIDGE_ERROR", "message": str(e), "retryable": True}}
    finally:
        try:
            s.close()
        except Exception:
            pass


def _send_queue(op, args, timeout):
    op = op[3:] if op.startswith("nx_") else op
    if not queue_alive():
        return {"ok": False, "error": {"code": "NX_BRIDGE_NOT_RUNNING", "message": "NX 桥没在跑", "retryable": True}}
    cid = uuid.uuid4().hex[:12]
    os.makedirs(QUEUE, exist_ok=True)
    cmd = {"id": cid, "op": op, "args": args or {}}
    tmp = os.path.join(QUEUE, "cmd-%s.json.tmp" % cid)
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(cmd, f, ensure_ascii=False)
    os.replace(tmp, os.path.join(QUEUE, "cmd-%s.json" % cid))
    res_path = os.path.join(QUEUE, "res-%s.json" % cid)
    t0 = time.time()
    while time.time() - t0 < timeout:
        if os.path.exists(res_path):
            try:
                with open(res_path, 'rb') as f:
                    _raw = f.read()
                try:
                    r = json.loads(_raw.decode('utf-8'))
                except (UnicodeDecodeError, json.JSONDecodeError):
                    r = json.loads(_raw.decode('gbk', 'replace'))
                os.remove(res_path)
                return r
            except Exception:
                pass
        time.sleep(0.15)
    return {"ok": False, "error": {"code": "NX_TIMEOUT", "message": "等了 %ds 没回应" % timeout, "retryable": True}}


DANGEROUS_OPS = {}   # 2026-12-04 清空：shell/grid 已在 cpp_native 桥重实现（grid 加了去重），不再拦截

def send(op, args=None, timeout=180):
    # 危险命令拦截（保留机制，当前无禁用项）
    if (op or "").lower() in DANGEROUS_OPS:
        return {"ok": False, "error": {"code": "BLOCKED",
                                       "message": DANGEROUS_OPS[(op or "").lower()],
                                       "retryable": False}}
    if native_alive():
        return _send_native(op, args, timeout)
    if tcp_alive():
        return _send_tcp(op, args, timeout)
    if queue_alive():
        return _send_queue(op, args, timeout)
    return {
        "ok": False,
        "error": {
            "code": "NX_BRIDGE_NOT_RUNNING",
            "message": "请核对 NX 的 UGII/startup/NxMcpBridge.dll 和当前用户的 nx-mcp 目录，启动 NX 后重试 nx_status。",
            "retryable": True,
        },
    }


if __name__ == "__main__":
    import sys

    if len(sys.argv) > 1 and sys.argv[1] == "--mode":
        print(mode())
    else:
        op = sys.argv[1] if len(sys.argv) > 1 else "status"
        args = json.loads(sys.argv[2]) if len(sys.argv) > 2 else {}
        print(json.dumps(send(op, args), ensure_ascii=False, indent=2))

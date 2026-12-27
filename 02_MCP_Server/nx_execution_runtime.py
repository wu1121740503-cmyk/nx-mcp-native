"""NX-side controlled execution wrapper, copied into each approved run."""


def context(session):
    import hashlib
    import json
    import os
    import NXOpen
    part = session.Parts.Work
    if part is None:
        return {"pid": os.getpid(), "part_tag": None, "path": None, "revision": None}
    state = {
        "undo_mark": int(session.GetNewestUndoMark(NXOpen.Session.MarkVisibility.AnyVisibility)),
        "features": [item.Tag for item in part.Features],
        "bodies": [item.Tag for item in part.Bodies],
        "points": [item.Tag for item in part.Points],
        "expressions": [(item.Tag, item.RightHandSide) for item in part.Expressions],
    }
    root = part.ComponentAssembly.RootComponent
    return {"pid": os.getpid(), "part_tag": part.Tag, "path": part.FullPath,
            "assembly_children": len(root.GetChildren()) if root else 0,
            "modified": bool(part.IsModified),
            "revision": hashlib.sha256(json.dumps(state, sort_keys=True).encode()).hexdigest()}


def nx_mcp_main():
    import builtins
    import contextlib
    import datetime
    import io
    import json
    import os
    from pathlib import Path
    import sys
    import time
    import traceback
    import NXOpen

    folder = Path(__file__).resolve().parent
    request = json.loads((folder / "execution.json").read_text(encoding="utf-8"))
    started = time.perf_counter()
    result = {"run_id": request["run_id"], "status": "running", "ok": False,
              "permission": request["permission"], "dry_run": request["dry_run"]}

    def save():
        temporary = folder / "result.json.tmp"
        temporary.write_text(json.dumps(result, ensure_ascii=False, allow_nan=False), encoding="utf-8")
        os.replace(temporary, folder / "result.json")

    save()
    session = NXOpen.Session.GetSession()
    stdout, stderr = io.StringIO(), io.StringIO()
    previous_print, previous_argv, previous_path, previous_trace = builtins.print, sys.argv, sys.path[:], sys.gettrace()
    mark = None

    class ExecutionTimeout(BaseException):
        pass

    def deadline(frame, event, argument):
        if time.perf_counter() > expires:
            raise ExecutionTimeout("Python execution deadline exceeded")
        return deadline

    def captured_print(*values, sep=" ", end="\n", file=None, flush=False):
        separator, ending = " " if sep is None else sep, "\n" if end is None else end
        if not isinstance(separator, str) or not isinstance(ending, str):
            raise TypeError("sep and end must be strings or None")
        stream = sys.stdout if file is None else file
        stream.write(separator.join(str(value) for value in values) + ending)
        if flush:
            stream.flush()

    def snapshot(part):
        bodies = list(part.Bodies)
        return {"bodies": len(bodies), "faces": sum(len(b.GetFaces()) for b in bodies),
                "edges": sum(len(b.GetEdges()) for b in bodies), "feature_tags": [int(f.Tag) for f in part.Features]}

    try:
        if request["dry_run"]:
            part, status = session.Parts.OpenBaseDisplay(request["copy_part"])
            status.Dispose()
            root = part.ComponentAssembly.RootComponent
            if root and root.GetChildren():
                raise RuntimeError("Assembly dry-run requires cloning the component dependency tree first")
            copy_root = (folder / "copy").resolve()
            if any(loaded.FullPath and not Path(loaded.FullPath).resolve().is_relative_to(copy_root) for loaded in session.Parts):
                raise RuntimeError("Dry-run loaded dependencies outside the copied part directory")
            result["copy_part"] = request["copy_part"]
        else:
            observed = context(session)
            if observed != request["target"]:
                raise RuntimeError("NX target or model revision changed after approval preparation")
        before = snapshot(session.Parts.Work) if request["permission"] != "readonly" else None
        mark = session.SetUndoMark(NXOpen.Session.MarkVisibility.Visible, request["name"])
        arguments = request.get("args", {})
        builtins.print = captured_print
        sys.argv = [request["source_name"]] + (arguments if isinstance(arguments, list) and all(isinstance(v, str) for v in arguments) else [])
        sys.path.insert(0, str(Path(request["source_name"]).parent))
        namespace = {"__name__": "__main__" if request["style"] == "script" else "nx_mcp_execution",
                     "__file__": request["source_name"], "NXOpen": NXOpen, "theSession": session,
                     "workPart": session.Parts.Work, "displayPart": session.Parts.Display,
                     "args": arguments, "parameters": arguments if isinstance(arguments, dict) else {}}
        source = (folder / "source.py").read_text(encoding="utf-8")
        expires = time.perf_counter() + request["timeout"]
        with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
            sys.settrace(deadline)
            try:
                if request["style"] == "body":
                    body = "def __nx_run__(args, parameters):\n" + "\n".join("    " + line for line in source.splitlines()) + "\n"
                    exec(compile(body, request["source_name"], "exec"), namespace)
                    value = namespace["__nx_run__"](arguments, namespace["parameters"])
                else:
                    exec(compile(source, request["source_name"], "exec"), namespace)
                    value = namespace[request["entry_point"]](arguments) if request.get("entry_point") else namespace.get("result")
                if time.perf_counter() > expires:
                    raise ExecutionTimeout("NX call returned after the execution deadline")
            finally:
                sys.settrace(previous_trace)
            # Validate before committing or saving model changes.
            result["return"] = json.loads(json.dumps(value, ensure_ascii=False, allow_nan=False))
            errors = session.UpdateManager.DoUpdate(mark)
            if errors:
                raise RuntimeError("NX model update returned %d errors" % errors)
            if before is not None:
                part = session.Parts.Work
                after = snapshot(part)
                created = [f for f in part.Features if int(f.Tag) not in before["feature_tags"]]
                if request["permission"] != "readonly" and len(created) > 1:
                    raise RuntimeError("SINGLE_STEP_REQUIRED: journal created multiple features; split it into one feature per approved execution")
                checks, errors = [], []
                # This is a summary; nx_body_check remains the detailed final gate.
                import ctypes
                uf = ctypes.CDLL("libufun.dll")
                uf.UF_MODL_ask_body_consistency.argtypes = [ctypes.c_uint, ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_void_p), ctypes.POINTER(ctypes.c_void_p)]
                uf.UF_MODL_ask_body_consistency.restype = ctypes.c_int
                uf.UF_free.argtypes = [ctypes.c_void_p]
                uf.UF_free.restype = None
                for body in part.Bodies:
                    if not any(int(f.Tag) not in before["feature_tags"] for f in body.GetFeatures()): continue
                    try:
                        count, tokens, tags = ctypes.c_int(), ctypes.c_void_p(), ctypes.c_void_p()
                        rc = uf.UF_MODL_ask_body_consistency(int(body.Tag), ctypes.byref(count), ctypes.byref(tokens), ctypes.byref(tags))
                        if tokens: uf.UF_free(tokens)
                        if tags: uf.UF_free(tags)
                        if rc: raise RuntimeError("UF_MODL_ask_body_consistency returned %d" % rc)
                        checks.append({"body_tag": int(body.Tag), "fault_count": int(count.value)})
                    except Exception as check_error:
                        errors.append({"body_tag": int(body.Tag), "message": str(check_error)})
                result["write_summary"] = {"created_features": [{"tag": int(f.Tag), "name": f.GetFeatureName()} for f in created],
                    "counts_before": {k:before[k] for k in ("bodies","faces","edges")},
                    "counts_after": {k:after[k] for k in ("bodies","faces","edges")},
                    "counts_delta": {k:after[k]-before[k] for k in ("bodies","faces","edges")},
                    "body_check": {"checked": len(checks), "items": checks, "errors": errors,
                                   "status": "checked" if checks or errors else "not_checked",
                                   "passed": (not errors and all(c["fault_count"] == 0 for c in checks)) if checks or errors else None}, "undo_mark": int(mark)}
            if request["permission"] == "readonly":
                session.UndoToMark(mark, None)
                session.DeleteUndoMark(mark, None)
                mark = None
                result["rolled_back"] = True
            if request.get("save_path"):
                if Path(request["save_path"]).exists():
                    raise RuntimeError("Approved SaveAs destination was created by another operation")
                session.Parts.Work.SaveAs(request["save_path"]).Dispose()
                result["saved_path"] = session.Parts.Work.FullPath
            result.update(status="succeeded", ok=True)
    except BaseException as error:
        sys.settrace(previous_trace)
        result.update(status="timed_out" if isinstance(error, ExecutionTimeout) else "failed",
                      error=traceback.format_exc(), rolled_back=False)
        if mark is not None:
            try:
                session.UndoToMark(mark, None)
                session.DeleteUndoMark(mark, None)
                result["rolled_back"] = True
            except BaseException:
                result["rollback_error"] = traceback.format_exc()
    finally:
        sys.settrace(previous_trace)
        builtins.print, sys.argv, sys.path[:] = previous_print, previous_argv, previous_path
        (folder / "stdout.txt").write_text(stdout.getvalue(), encoding="utf-8")
        (folder / "stderr.txt").write_text(stderr.getvalue(), encoding="utf-8")
        result["execution_ms"] = round((time.perf_counter() - started) * 1000, 3)
        result["finished_at"] = datetime.datetime.now(datetime.timezone.utc).isoformat()
        save()
        # Complete the audit even when the MCP caller stopped waiting.
        import sqlite3
        audit = sqlite3.connect(folder.parent / "audit.sqlite", timeout=10)
        try:
            with audit:
                audit.execute("UPDATE approvals SET state=? WHERE id=?", (result["status"], request["run_id"]))
                audit.execute("INSERT INTO events(created_at,run_id,event,details) VALUES(?,?,?,?)",
                              (result["finished_at"], request["run_id"], result["status"], json.dumps(result, ensure_ascii=False)))
        finally:
            audit.close()

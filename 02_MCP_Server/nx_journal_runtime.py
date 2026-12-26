"""Copied into each run folder and invoked by NX Session.Execute."""


def nx_mcp_main():
    import builtins
    import contextlib
    import datetime
    import io
    import json
    import os
    from pathlib import Path
    import sys
    import traceback
    import NXOpen

    folder = Path(__file__).resolve().parent
    request = json.loads((folder / "request.json").read_text(encoding="utf-8"))
    result = {"run_id": request["run_id"], "status": "running", "ok": False}

    def save():
        temporary = folder / "result.json.tmp"
        temporary.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding="utf-8")
        os.replace(temporary, folder / "result.json")

    save()
    session = NXOpen.Session.GetSession()
    stdout, stderr = io.StringIO(), io.StringIO()
    previous_print, previous_argv, previous_path = builtins.print, sys.argv, sys.path[:]
    mark = None

    def captured_print(*values, sep=" ", end="\n", file=None, flush=False):
        # NX replaces builtins.print with a locale-dependent ListingWindow writer.
        # Write Unicode directly to the redirected stream instead.
        separator, ending = " " if sep is None else sep, "\n" if end is None else end
        if not isinstance(separator, str) or not isinstance(ending, str):
            raise TypeError("sep and end must be strings or None")
        stream = sys.stdout if file is None else file
        stream.write(separator.join(str(value) for value in values) + ending)
        if flush:
            stream.flush()

    try:
        builtins.print = captured_print
        sys.argv = [request["source_name"]] + request.get("args", [])
        sys.path.insert(0, str(Path(request["source_name"]).parent))
        with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
            if request.get("undo_mark", True) and session.Parts.Work is not None:
                mark = session.SetUndoMark(NXOpen.Session.MarkVisibility.Visible, request["name"])
            namespace = {
                "__name__": "__main__" if not request.get("entry_point") else "nx_mcp_journal",
                "__file__": request["source_name"],
                "NXOpen": NXOpen, "theSession": session, "workPart": session.Parts.Work,
                "displayPart": session.Parts.Display, "parameters": request.get("parameters", {}),
            }
            source = (folder / "source.py").read_bytes()
            exec(compile(source, request["source_name"], "exec"), namespace)
            if request.get("entry_point"):
                value = namespace[request["entry_point"]](*request.get("args", []))
                result["return_value"] = repr(value)
            if request.get("update", True) and mark is not None:
                errors = session.UpdateManager.DoUpdate(mark)
                if errors:
                    raise RuntimeError("NX update returned %d errors" % errors)
            result.update(ok=True, status="succeeded")
    except BaseException:
        result.update(status="failed", error=traceback.format_exc(), rolled_back=False)
        if request.get("rollback_on_error", True) and mark is not None:
            try:
                session.UndoToMark(mark, None)
                session.DeleteUndoMark(mark, None)
                result["rolled_back"] = True
            except BaseException:
                result["rollback_error"] = traceback.format_exc()
    finally:
        builtins.print, sys.argv, sys.path[:] = previous_print, previous_argv, previous_path
        (folder / "stdout.txt").write_text(stdout.getvalue(), encoding="utf-8")
        (folder / "stderr.txt").write_text(stderr.getvalue(), encoding="utf-8")
        result["finished_at"] = datetime.datetime.now(datetime.timezone.utc).isoformat()
        part = session.Parts.Work
        result["work_part"] = part.FullPath if part is not None else None
        save()

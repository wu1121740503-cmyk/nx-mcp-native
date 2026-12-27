"""Trusted NX UI-thread read-back used before and after an observable step."""


def activate_part(session, path):
    import os
    wanted = os.path.normcase(os.path.abspath(path))
    part = next((item for item in session.Parts
                 if item.FullPath and os.path.normcase(os.path.abspath(item.FullPath)) == wanted), None)
    if part is None:
        part, load_status = session.Parts.OpenBaseDisplay(path)
    else:
        status, load_status = session.Parts.SetDisplay(part, False, False)
    if load_status is not None:
        load_status.Dispose()
    if session.Parts.Work is None or session.Parts.Work.Tag != part.Tag:
        raise RuntimeError("NX failed to activate the requested work part")
    return {"opened": part.FullPath, "part_tag": int(part.Tag)}


def capture(session, expected_thread, refresh=False, previous_features=()):
    import ctypes
    import hashlib
    import json
    import os

    thread_id = int(ctypes.windll.kernel32.GetCurrentThreadId())
    if thread_id != expected_thread:
        raise RuntimeError("NX_UI_THREAD_MISMATCH: request is outside the NX window thread")
    part, display = session.Parts.Work, session.Parts.Display
    if part is not None and (display is None or part.Tag != display.Tag):
        raise RuntimeError("NX_DISPLAY_PART_MISMATCH: work part must be the displayed part")
    features = list(part.Features) if part is not None else []
    bodies = list(part.Bodies) if part is not None else []
    created = [f for f in features if int(f.Tag) not in previous_features]
    highlighted = []
    if refresh and part is not None:
        for body in bodies:
            body.RedisplayObject()
            if any(int(f.Tag) in {int(item.Tag) for item in created} for f in body.GetFeatures()):
                body.Highlight()
                highlighted.append(int(body.Tag))
        part.ModelingViews.WorkView.Fit()
        part.ModelingViews.WorkView.Regenerate()
        part.ModelingViews.WorkView.UpdateDisplay()
    state = {
        "pid": os.getpid(), "native_thread_id": thread_id,
        "part_tag": int(part.Tag) if part is not None else None,
        "display_part_tag": int(display.Tag) if display is not None else None,
        "path": part.FullPath if part is not None else None,
        "counts": {"bodies": len(bodies), "faces": sum(len(b.GetFaces()) for b in bodies),
                   "edges": sum(len(b.GetEdges()) for b in bodies), "features": len(features)},
        "feature_tags": [int(f.Tag) for f in features],
        "created_features": [{"tag": int(f.Tag), "name": f.GetFeatureName()} for f in created][:12],
        "view_refreshed": bool(refresh and part is not None),
        "highlighted_bodies": highlighted,
    }
    revision = {"part_tag": state["part_tag"], "counts": state["counts"],
                "features": [(int(f.Tag), f.GetFeatureName(), f.Timestamp) for f in features],
                "expressions": [(int(e.Tag), e.RightHandSide) for e in part.Expressions] if part else []}
    state["state_revision"] = hashlib.sha256(json.dumps(revision, sort_keys=True).encode()).hexdigest()
    return state

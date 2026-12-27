# -*- coding: utf-8 -*-
"""
Skill 模板骨架：nx_skill_edge_blend

LLM 只需在 TODO 区填入差异部分；权限、UndoMark、读回和 body_check
由 skill 契约与验收门统一处理。
"""
import NXOpen


def main(args):
    work_part = NXOpen.Session.GetSession().Parts.Work
    body_tag = args["body_tag"]
    edge_tags = args["edge_tags"]
    radii = args["radii"]
    if any(float(radius) <= 0 for radius in radii):
        raise ValueError("INVALID_RADIUS: radii must be > 0")

    # TODO: resolve body/edge objects by tag and create EdgeBlendBuilder here.
    # Keep this block minimal; do not rebuild unrelated geometry.
    raise NotImplementedError("Skill scaffold: implement EdgeBlendBuilder code before verification")
"""Authorized disposable nested-assembly fixture via public controlled execution."""

from pathlib import Path

import json

import shutil

import traceback

import uuid



from check_upgrade23_live import Stdio, raw_context, WORK



NX_BASE = Path(r"D:\Program Files\Siemens\DesigncenterNX2512")

DIRECTORY = WORK / "upgrade23-live" / "assembly"

ACTOR = "authorized_upgrade23_temporary_assembly_integration_test"





def run():

    DIRECTORY.mkdir(parents=True, exist_ok=True)

    evidence, checks, opened = {}, [], []

    client = Stdio(DIRECTORY, NX_BASE)

    original = raw_context(DIRECTORY)

    def check(value, name):

        assert value, name

        checks.append(name)

        print(json.dumps({"passed": len(checks), "check": name}), flush=True)

    def controlled(code, args):

        plan = client.call("nx_run_journal", {"code": code, "args": args, "permission": "save"})["data"]

        return client.call("nx_run_journal", {"action": "execute", "approval_id": plan["approval_id"],

            "confirmation": plan["confirmation"], "confirmed_by": ACTOR})["data"]

    def open_part(path):

        client.call("nx_open", {"path": str(path)})

        state = raw_context(DIRECTORY)

        opened.append(state["part"])

        return state

    try:

        client.request("initialize", {"protocolVersion": "2025-06-18"})

        files = {}

        for name in ("leaf", "subassembly", "root_assembly"):

            files[name] = DIRECTORY / (name + "_" + uuid.uuid4().hex[:8] + ".prt")

            shutil.copyfile(NX_BASE / "UGII" / "templates" / "model-plain-1-mm-template.prt", files[name])

        code = '''

import NXOpen.Assemblies

identity=NXOpen.Matrix3x3()

identity.Xx=identity.Yy=identity.Zz=1.0

components=[]

for item in args['items']:

    component,status=workPart.ComponentAssembly.AddComponent(item['file'], 'Entire Part', item['name'], NXOpen.Point3d(*item['position']), identity, -1)

    status.Dispose()

    components.append(int(component.Tag))

status=workPart.Save(NXOpen.BasePart.SaveComponents.TrueValue, NXOpen.BasePart.CloseAfterSave.FalseValue)

status.Dispose()

return {'components':components, 'path':workPart.FullPath}

'''

        open_part(files["subassembly"])

        evidence["subassembly_setup"] = controlled(code, {"items": [{"file": str(files["leaf"]), "name": "nested_leaf", "position": [5.0, 6.0, 7.0]}]})

        open_part(files["root_assembly"])

        evidence["root_setup"] = controlled(code, {"items": [

            {"file": str(files["subassembly"]), "name": "sub_at_10_20_30", "position": [10.0, 20.0, 30.0]},

            {"file": str(files["leaf"]), "name": "direct_leaf", "position": [100.0, 200.0, 300.0]}]})

        assembly = client.call("nx_query", {"kind": "assembly", "limit": 50})

        bom = client.call("nx_query", {"kind": "bom", "limit": 50})

        evidence.update(assembly=assembly, bom=bom)

        check(assembly["meta"]["total"] == 4, "root plus nested assembly and two leaf occurrences")

        rows = assembly["data"]["items"]

        nested = next(row for row in rows if row["name"].casefold() == "nested_leaf")

        sub = next(row for row in rows if row["name"].casefold() == "sub_at_10_20_30")

        check(nested["parent_tag"] == sub["tag"] and nested["depth"] == 2, "nested parent tags and depth")

        check(nested["position"] == [15.0, 26.0, 37.0] and assembly['meta']['coordinate_system'] == 'work_part_absolute', "nested GetPosition includes ancestor translation in work assembly")

        leaf_bom = next(row for row in bom["data"]["items"] if row["prototype_path"] == str(files["leaf"]))

        check(leaf_bom["occurrences"] == 2 and len(leaf_bom["component_tags"]) == 2, "BOM groups two occurrences of same prototype")

        leaf_only = client.call("nx_query", {"kind": "assembly", "leaf_only": True})

        check(leaf_only["meta"]["total"] == 2, "assembly leaf-only traversal")

        truncated = client.call("nx_query", {"kind": "assembly", "max_depth": 1})

        check(truncated["meta"]["truncated"] is True, "depth truncation explicitly reported")

        check(not assembly["meta"]["warnings"] and not bom["meta"]["warnings"], "loaded assembly query without warnings")

    except BaseException:

        evidence["failure"] = traceback.format_exc()

        raise

    finally:

        restored = raw_context(DIRECTORY, activate=original["part"])

        # Closing top-level test assemblies can also unload their temporary children.

        for number in reversed(opened):

            try:

                raw_context(DIRECTORY, close=number)

            except Exception as error:

                evidence.setdefault("cleanup_notes", []).append(str(error))

        check(restored == original, "original work part and modified flag restored")

        client.close()

        evidence.update(passed=len(checks), checks=checks, original=original, restored=restored)

        (DIRECTORY / "validation.json").write_text(json.dumps(evidence, ensure_ascii=False, indent=2), encoding="utf8")

    return evidence





if __name__ == "__main__":

    import argparse

    parser=argparse.ArgumentParser()

    parser.add_argument("--nx-base",default=str(NX_BASE))

    parser.add_argument("--output",type=Path,default=DIRECTORY)

    parser.add_argument("--allow-live-write",action="store_true",help="确认在临时装配文件执行内置样例，不修改原件")

    options=parser.parse_args()

    if not options.allow_live_write: parser.error("必须显式传 --allow-live-write")

    NX_BASE=Path(options.nx_base)

    DIRECTORY=options.output.resolve()

    print(json.dumps(run(), ensure_ascii=False, indent=2))


"""Reproducible native feature regressions; starts isolated NX batch processes only.



python scripts/benchmark_native_golden.py --output <new-directory>

The native timings exclude fixture construction, NX startup, and Undo cleanup.

Existing interactive NX sessions and user parts are never attached or modified.

"""

from __future__ import annotations

import argparse,hashlib,json,os,platform,subprocess,sys,time

from pathlib import Path



ROOT=Path(__file__).resolve().parents[1]

VERSIONS={"2512":Path(r"D:\Program Files\Siemens\DesigncenterNX2512"),"2612":Path(r"F:\Program Files\Siemens\Designcenter2612")}



JOURNAL=r'''# coding: utf-8

import NXOpen,NXOpen.Features,NXOpen.UF

import ctypes,json,os,time,traceback

from pathlib import Path

CONFIG=__CONFIG__

report={"version":CONFIG["version"],"sdk":CONFIG["nx_base"],"timing_scope":"native C export call only; excludes NX batch startup, fixture, cleanup", "cases":[]}

path=Path(CONFIG["report"])

def flush():path.write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding="utf-8")

flush()

s=NXOpen.Session.GetSession()

p=s.Parts.NewDisplay(str(Path(CONFIG["report"]).with_suffix(".prt")),NXOpen.Part.Units.Millimeters)

lib=ctypes.CDLL(str(Path(CONFIG["bin"])/"NxProcessTools.dll"))

uf=NXOpen.UF.UFSession.GetUFSession()

uflib=ctypes.CDLL(str(Path(CONFIG["nx_base"])/"NXBIN/libufun.dll"))

def face_data(tag):

    kind=ctypes.c_int();point=(ctypes.c_double*3)();direction=(ctypes.c_double*3)();box=(ctypes.c_double*6)();radius=ctypes.c_double();data=ctypes.c_double();sense=ctypes.c_int()

    rc=uflib.UF_MODL_ask_face_data(ctypes.c_uint(tag),ctypes.byref(kind),point,direction,box,ctypes.byref(radius),ctypes.byref(data),ctypes.byref(sense));assert rc==0,rc

    return kind.value,list(point),list(direction),list(box),radius.value,data.value,sense.value

def counts():

    bodies=list(p.Bodies)

    return {"bodies":len(bodies),"faces":sum(len(b.GetFaces()) for b in bodies),"edges":sum(len(b.GetEdges()) for b in bodies),"features":len(list(p.Features)),"curves":len(list(p.Curves))}

def native(handler,args):

    fn=getattr(lib,handler);fn.argtypes=[ctypes.c_char_p,ctypes.c_void_p,ctypes.c_int];fn.restype=ctypes.c_int

    payload="\n".join(k+"="+(json.dumps(v,ensure_ascii=False,separators=(",",":")) if isinstance(v,(dict,list,bool)) else str(v)) for k,v in args.items())+"\n"

    buf=ctypes.create_string_buffer(1024*1024);started=time.perf_counter();rc=fn(payload.encode("utf-8"),buf,len(buf));ms=(time.perf_counter()-started)*1000

    raw=buf.value.decode("utf-8",errors="replace")

    data=json.loads(raw) if rc==0 else raw

    return rc,data,ms



def block(l=40,w=30,h=20):

    b=p.Features.CreateBlockFeatureBuilder(None);b.SetOriginAndLengths(NXOpen.Point3d(0.,0.,0.),str(l),str(w),str(h));f=b.CommitFeature();b.Destroy();return f,f.GetBodies()[0]

def cylinder():

    b=p.Features.CreateCylinderBuilder(None);b.Origin=NXOpen.Point3d(0.,0.,0.);b.Direction=NXOpen.Vector3d(0.,0.,1.);b.Diameter.RightHandSide="12";b.Height.RightHandSide="20";f=b.CommitFeature();b.Destroy();return f,f.GetBodies()[0]

def tag(o):return str(o.Tag)

def top(body,z=20):

    for f in body.GetFaces():

        data=face_data(f.Tag)

        if data[0]==22 and abs(data[1][2]-z)<1.e-6:return f

    raise RuntimeError("fixture top plane missing")

def case(name,handler,fixture,args,expected_error=None,check=None,category="modeling"):

    mark=s.SetUndoMark(NXOpen.Session.MarkVisibility.Invisible,"Golden "+name)

    row={"name":name,"handler":handler,"category":category,"status":"failed"}

    try:

        item=fixture() if fixture else None;values=args(item) if callable(args) else args;before=counts();rc,data,ms=native(handler,values);after=counts();row.update(native_ms=round(ms,3),rc=rc,before=before,after=after)

        if rc:row["error"]=data

        else:row["data"]=data

        if expected_error:

            assert rc!=0 and expected_error.lower() in str(data).lower(),(rc,data)

            assert after==before,(before,after)

            row["status"]="passed"

        else:

            assert rc==0,data

            if category=="modeling":

                assert "write_summary" in data,data

                assert data["write_summary"]["body_check"]["error_count"]==0,data

                assert data["write_summary"]["body_check"]["fault_count"]==0,data

                assert after["features"]>before["features"] or after["curves"]>before["curves"],"Modeling operation must create a feature or output curve"

            if name=="unfold_planar_plate":assert after["curves"]>before["curves"],"Unfold must produce contour curves"

            if check:check(item,data)

            row["status"]="passed"

    except Exception as e:row["exception"]=str(e);row["traceback"]=traceback.format_exc()

    finally:

        try:s.UndoToMark(mark,None);s.DeleteUndoMark(mark,None)

        except Exception as e:row["cleanup_error"]=str(e);row["status"]="failed"

        report["cases"].append(row);flush()



def bodyargs(i,**kw):return dict(body=tag(i[1]),**kw)

def edged(i,n=0):return tag(i[1].GetEdges()[n])

def feature_exists(i,data):assert len(list(p.Features))>1

def require(value):assert value

rectangle=[dict(type="line",start=a,end=b) for a,b in [([0,0],[20,0]),([20,0],[20,10]),([20,10],[0,10]),([0,10],[0,0])]]

case("profile_lines","ProcessProfile",None,{"segments":rectangle},check=lambda i,d:require(len(d["curves"])==4))

case("profile_arc_spline","ProcessProfile",None,{"segments":[{"type":"arc","start":[0,0],"mid":[5,5],"end":[10,0]},{"type":"spline","points":[[20,0],[25,4],[30,2],[35,0]],"degree":3}]})

case("profile_curve_fillet","ProcessProfile",None,{"segments":[{"type":"line","start":[0,0],"end":[10,0]},{"type":"line","start":[10,0],"end":[10,10]},{"type":"fillet","a_index":0,"b_index":1,"radius":1,"center_hint":[9,1],"trim":True}]})

case("extrude_segments","ProcessExtrudeDirection",None,{"segments":rectangle,"start":0,"end":10})

revolve=[dict(type="line",start=a,end=b) for a,b in [([5,0,0],[10,0,0]),([10,0,0],[10,0,15]),([10,0,15],[5,0,15]),([5,0,15],[5,0,0])]]

case("revolve_segments","ProcessRevolve",None,{"segments":revolve,"start":0,"end":360,"dirz":1})

case("blend_selected_edge","ProcessBlend",block,lambda i:{"edges":[edged(i)],"radius":1})

case("blend_group_radii","ProcessBlend",block,lambda i:{"groups":[{"edges":[edged(i,0)],"radius":0.5},{"edges":[edged(i,6)],"radius":0.8}]})

case("blend_tangent_chain","ProcessBlend",block,lambda i:{"edges":[edged(i)],"radius":0.5,"tangent_chain":True})

case("blend_variable_points","ProcessBlend",block,lambda i:{"edges":[edged(i)],"radius":0.5,"variable_points":[{"edge":edged(i),"t":0,"radius":0.5},{"edge":edged(i),"t":1,"radius":1}]})

case("blend_all_edges_explicit","ProcessBlend",block,lambda i:bodyargs(i,all_edges=True,radius=0.5))

case("blend_reject_implicit_all","ProcessBlend",block,lambda i:bodyargs(i,radius=1),expected_error="all_edges",category="validation")

case("blend_failure_rolls_back","ProcessBlend",block,lambda i:{"edges":[edged(i)],"radius":100000},expected_error="NX error",category="rollback")

case("chamfer_asymmetric","ProcessChamfer",block,lambda i:{"edges":[edged(i)],"offset1":1,"offset2":2})

case("chamfer_groups","ProcessChamfer",block,lambda i:{"groups":[{"edges":[edged(i,0)],"offset1":0.5,"offset2":0.8},{"edges":[edged(i,6)],"offset1":0.4,"offset2":0.6}]})

for kind in ["simple","counterbore","countersink"]:

    case("hole_"+kind,"ProcessHole",block,lambda i,k=kind:bodyargs(i,type=k,x=20,y=15,z=20,dx=0,dy=0,dz=-1,diameter=4,depth=10,counter_diameter=8,counter_depth=2))

case("hole_through","ProcessHole",block,lambda i:bodyargs(i,x=20,y=15,z=20,dz=-1,diameter=4,through=True))

case("hole_threaded_table","ProcessHole",block,lambda i:bodyargs(i,type="threaded",x=20,y=15,z=20,dz=-1,diameter=5,depth=10,thread_standard="Metric Coarse",thread_size="M6 x 1.0"))

case("dressup_radius_trials","ProcessDressup",block,lambda i:{"groups":[{"edges":[edged(i)],"radii":[100000,0.5]}]})

case("shell_open_top","ProcessShellGroups",block,lambda i:bodyargs(i,thickness=1,remove_faces=[tag(top(i[1]))]))

def shellgroup(i):

    t=top(i[1]);others=[f for f in i[1].GetFaces() if f.Tag!=t.Tag]

    return bodyargs(i,thickness=1,remove_faces=[tag(t)],groups=[{"faces":[tag(others[0])],"thickness":1.5}])

case("shell_local_thickness","ProcessShellGroups",block,shellgroup)

def draftargs(i):

    faces=i[1].GetFaces();stationary=top(i[1],0);side=[f for f in faces if abs(face_data(f.Tag)[2][2])<0.5]

    return {"stationary_faces":[tag(stationary)],"groups":[{"faces":[tag(side[0])],"angle":2},{"faces":[tag(side[1])],"angle":3}],"dz":1}

case("draft_face_groups","ProcessDraftGroups",block,draftargs)

def threadargs(i):

    face=next(f for f in i[1].GetFaces() if face_data(f.Tag)[0]==16)

    return {"face":tag(face),"major_diameter":12,"minor_diameter":10.5,"pitch":1.75,"length":10}

case("thread_manual","ProcessThread",cylinder,threadargs)

case("boss_unite","ProcessBoss",block,lambda i:bodyargs(i,x=20,y=15,z=19,diameter=8,height=6))

case("pattern_reference_points","ProcessPatternPoints",lambda:block(5,5,5),lambda i:{"features":[tag(i[0])],"points":[[15,0,0],[30,0,0]]})

case("finish_check","ProcessFinishCheck",block,lambda i:{"bodies":[tag(i[1])]},check=lambda i,d:require(d["passed"]),category="readonly")

case("flatpattern_convert_plate","ProcessFlatpattern",lambda:block(40,30,1),lambda i:bodyargs(i,base_face=tag(top(i[1],1)),convert=True))

case("flatpattern_reject_implicit_convert","ProcessFlatpattern",lambda:block(40,30,1),lambda i:bodyargs(i),expected_error="convert=true",category="validation")

def hemfixture():

    seg=[

        {"type":"line","start":[-20,0,0],"end":[0,0,0]},

        {"type":"arc","start":[0,0,0],"mid":[0.83,0,0.83],"end":[0,0,1.66]},

        {"type":"line","start":[0,0,1.66],"end":[-5,0,1.66]},

        {"type":"line","start":[-5,0,1.66],"end":[-5,0,0.86]},

        {"type":"line","start":[-5,0,0.86],"end":[0,0,0.86]},

        {"type":"arc","start":[0,0,0.86],"mid":[0.03,0,0.83],"end":[0,0,0.8]},

        {"type":"line","start":[0,0,0.8],"end":[-20,0,0.8]},

        {"type":"line","start":[-20,0,0.8],"end":[-20,0,0]}

    ]

    rc,data,ms=native("ProcessExtrudeDirection",{"segments":seg,"start":0,"end":30,"dirx":0,"diry":1,"dirz":0,"tol":0.001});assert rc==0,data

    body=list(p.Bodies)[-1];faces=body.GetFaces()

    fold=next(f for f in faces if face_data(f.Tag)[0]==22 and abs(face_data(f.Tag)[1][2]-0.86)<1.e-5)

    roll=next(f for f in faces if face_data(f.Tag)[0]==16 and abs(face_data(f.Tag)[4]-0.83)<1.e-5)

    return body,fold,roll

case("hem_constructed_closed_return","ProcessHem",hemfixture,lambda i:{"body":tag(i[0]),"return_faces":[tag(i[1])],"radius_faces":[tag(i[2])],"thickness":0.8})

case("hem_reject_missing_faces","ProcessHem",block,lambda i:bodyargs(i,return_faces=[],radius_faces=[]),expected_error="required",category="validation")

case("unfold_planar_plate","ProcessUnfold",lambda:block(40,30,1),lambda i:{"faces":[tag(top(i[1],1))],"offset":False})

def beadfixture():

    i=block(40,30,1)

    convert=p.Features.SheetmetalManager.CreateConvertToSheetmetalFeatureBuilder(None);convert.BaseFace=top(i[1],1);convert.CommitFeature();convert.Destroy()

    rc,data,ms=native("ProcessSketchCreate",{"name":"bead_path","x":0,"y":0,"z":1,"xx":1,"xy":0,"xz":0,"nx":0,"ny":0,"nz":1});assert rc==0,data

    sketch=data["tag"];rc,data,ms=native("ProcessSketchGeometry",{"sketch":str(sketch),"kind":"line","x1":8,"y1":15,"x2":32,"y2":15});assert rc==0,data

    line=next(c for c in p.Curves if c.Tag==data["geometry"]["tag"]);return i,line

case("bead_on_plate","ProcessBead",beadfixture,lambda i:{"curves":[tag(i[1])],"height":1,"width":5,"radius":1})

def ribfixture():

    # A valid rib support has a base and an orthogonal wall to cap the open volume.

    v=[(0.,0.,0.),(40.,0.,0.),(40.,0.,3.),(3.,0.,3.),(3.,0.,25.),(0.,0.,25.),(0.,0.,0.)]

    seg=[dict(type="line",start=a,end=b) for a,b in zip(v,v[1:])]

    rc,data,_=native("ProcessExtrudeDirection",dict(segments=seg,start=0,end=30,dirx=0,diry=1,dirz=0));assert rc==0,data

    i=(list(p.Features)[-1],list(p.Bodies)[-1])

    rc,data,_=native("ProcessSketchCreate",dict(name="rib_path",x=0,y=15,z=0,xx=1,xy=0,xz=0,nx=0,ny=-1,nz=0));assert rc==0,data

    sk=data["tag"];lines=[]

    for a,b in [((3.,10.),(20.,15.)),((20.,15.),(35.,3.))]:

        rc,data,_=native("ProcessSketchGeometry",dict(sketch=sk,kind="line",x1=a[0],y1=a[1],x2=b[0],y2=b[1]));assert rc==0,data

        lines.append(next(c for c in p.Curves if c.Tag==data["geometry"]["tag"]))

    return i,lines

def ribcheck(i,data):

    target=i[0][1];feature=next(f for f in p.Features if f.Tag==data["feature"]["tag"])

    assert len(list(p.Bodies))==1,"Rib must remain united with the sole target body"

    assert any(b.Tag==target.Tag for b in feature.GetBodies()),"Rib feature must belong to selected target"

    assert len(target.GetFaces())==12 and len(target.GetEdges())==30,"Unexpected L bracket rib topology"

    assert data["write_summary"]["body_check"]["checked"]==1 and data["write_summary"]["body_check"]["passed"] is True

case("rib_on_base","ProcessRib",ribfixture,lambda i:{"body":tag(i[0][1]),"curves":[tag(c) for c in i[1]],"thickness":2,"type":"parallel"},check=ribcheck)

report["summary"]={}

for cat in sorted(set(r["category"] for r in report["cases"])):

    rows=[r for r in report["cases"] if r["category"]==cat];report["summary"][cat]={"passed":sum(r["status"]=="passed" for r in rows),"total":len(rows)}

report["unverified"]=["Generic constructed fixtures do not replace enterprise material and thickness manufacturing golden parts."]

report["completed"]=True

flush()

'''



def main():

    ap=argparse.ArgumentParser();ap.add_argument('--output',type=Path,required=True);ap.add_argument('--version',choices=list(VERSIONS));ap.add_argument('--timeout',type=int,default=300);args=ap.parse_args();out=args.output.resolve();out.mkdir(parents=True,exist_ok=True)

    versions=[args.version] if args.version else list(VERSIONS)

    rows=[]

    for version in versions:

        nxbase=VERSIONS[version];bindir=next((ROOT/'build').glob(version+'.*'));result=out/(version+'.json');journal=out/(version+'_golden.py')

        config=dict(version=version,nx_base=str(nxbase),bin=str(bindir),report=str(result));journal.write_text(JOURNAL.replace('__CONFIG__',repr(config)),encoding='utf-8')

        started=time.perf_counter();process=subprocess.Popen([str(nxbase/'NXBIN/run_journal.exe'),str(journal)],stdout=subprocess.PIPE,stderr=subprocess.PIPE,creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))

        try:stdout,stderr=process.communicate(timeout=args.timeout)

        except subprocess.TimeoutExpired:

            subprocess.run(['taskkill','/PID',str(process.pid),'/T','/F'],capture_output=True);stdout,stderr=process.communicate();raise

        wall=time.perf_counter()-started;(out/(version+'.stdout.log')).write_bytes(stdout);(out/(version+'.stderr.log')).write_bytes(stderr)

        data=json.loads(result.read_text(encoding='utf-8')) if result.exists() else dict(cases=[],error='No journal result')

        data.update(batch_wall_seconds=round(wall,3),batch_exit_code=process.returncode,host=platform.platform(),processor=os.environ.get("PROCESSOR_IDENTIFIER"),binary_sha256={f.name:hashlib.sha256(f.read_bytes()).hexdigest() for f in bindir.glob("*.dll")},command=[str(nxbase/"NXBIN/run_journal.exe"),str(journal)]);result.write_text(json.dumps(data,ensure_ascii=False,indent=2),encoding='utf-8');rows.append(data)

        print(json.dumps({'version':version,'wall_seconds':wall,'completed':data.get('completed',False),'summary':data.get('summary'),'failures':[r['name'] for r in data['cases'] if r['status']!='passed']},ensure_ascii=False),flush=True)

    lines=["# NX 原生工具金样例实测", "", "数据由 scripts/benchmark_native_golden.py 在独立 NX batch 进程生成。现有交互 NX 会话不参与测试。", "", "native_ms 只计 C 导出调用，不含 NX 启动、夹具构造和 Undo 清理；batch_wall_seconds 包含完整进程。建模成功率与预期拒绝/回滚测试分开统计。", "", "| NX 版本 | 建模通过/总数 | 建模成功率 | 完整进程耗时(s) |", "|---|---:|---:|---:|"]

    for d in rows:

        r=d.get("summary",{}).get("modeling",{});passed=r.get("passed",0);total=r.get("total",0)

        lines.append("| %s | %d/%d | %.1f%% | %.3f |"%(d.get("version"),passed,total,100*passed/total if total else 0,d.get("batch_wall_seconds",0)))

    lines += ["", "| 版本 | 用例 | 类别 | 结果 | 原生调用(ms) |", "|---|---|---|---|---:|"]

    for d in rows:

        for r in d["cases"]:lines.append("| %s | %s | %s | %s | %s |"%(d.get("version"),r["name"],r["category"],r["status"],r.get("native_ms","—")))

    for d in rows:

        failures=[r for r in d["cases"] if r["status"]!="passed"]

        if failures:

            lines += ["", "## %s 失败及限制"%d.get("version"), ""]

            lines += ["- %s: %s"%(r["name"],str(r.get("error",r.get("exception",""))).replace("\n"," ")) for r in failures]

    lines += ["", "构造零件回归用于验证接口与几何操作；不能替代企业指定材料、料厚和工艺规则的制造验收。完整 JSON 包含输入夹具脚本、DLL SHA256 和错误信息。", ""]

    (out/"native_golden_report.md").write_text("\n".join(lines),encoding="utf-8")

    (out/'combined.json').write_text(json.dumps(rows,ensure_ascii=False,indent=2),encoding='utf-8')

    return 0 if all(d.get('completed') and all(r['status']=='passed' for r in d['cases']) for d in rows) else 1

if __name__=='__main__':sys.exit(main())


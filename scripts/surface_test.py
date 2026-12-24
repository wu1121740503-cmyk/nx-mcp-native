"""Run in a separate NX run_journal process against a matching DLL set."""
import ctypes
import json
import math
import os
from pathlib import Path
import shutil
import traceback
import uuid
import NXOpen
import NXOpen.Features
import NXOpen.UF

work = Path(os.environ.get('SURF_TEST_DIR', os.environ['TEMP'])) / 'NX-MCP-test'
work.mkdir(parents=True, exist_ok=True)
test_id = 'all_' + uuid.uuid4().hex[:10]
dll = Path(os.environ['SURF_TEST_DLL'])
result_path = work / (test_id + '.log')
prt = work / (test_id + '.prt')
template = Path(os.environ['UGII_BASE_DIR']) / 'UGII/templates/model-plain-1-mm-template.prt'

def log(*fields):
    with result_path.open('a', encoding='utf8') as out:
        print(*fields, file=out)

def run():
    assert not prt.exists()
    shutil.copyfile(str(template), str(prt))
    session = NXOpen.Session.GetSession()
    part, status = session.Parts.OpenBaseDisplay(str(prt))
    status.Dispose()
    log('part',part.FullPath,'dll',dll)
    for module, entry in [('NxMcpBridge.dll', 'ufsta'), ('NxAnalyze.dll', 'ProcessTools'),
                          ('NxStep.dll', 'ExtrudeSheet')]:
        loaded = ctypes.WinDLL(str(dll.parent / module))
        getattr(loaded,entry)
        log('loaded',module,entry)
    lib = ctypes.WinDLL(str(dll))
    def call(tool, **kwargs):
        fn = getattr(lib, 'Process' + tool)
        fn.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_int]
        fn.restype = ctypes.c_int
        args = ''.join('%s=%s\n' % (k, v) for k, v in kwargs.items()).encode('utf8')
        buf = ctypes.create_string_buffer(16384)
        before = len(list(part.Bodies))
        log('start',tool,kwargs)
        rc = fn(args,buf,len(buf))
        message = buf.value.decode('utf8','replace')
        after = len(list(part.Bodies))
        log('result',rc,message,'bodies',after)
        if kwargs['name'] in ('bad_solid','bad_dup','ambiguous'):
            if rc == 0 or before != after:
                raise RuntimeError('Failed rollback for ' + kwargs['name'])
        elif rc != 0 or after != before + 1:
            raise RuntimeError(tool + ': ' + message)
        elif tool == 'StyledSweep' and json.loads(message)['solid'] != (kwargs['body_preference']=='solid'):
            raise RuntimeError('Unexpected sweep result type')
    def line(a,b,name):
        obj = part.Curves.CreateLine(NXOpen.Point3d(*map(float,a)), NXOpen.Point3d(*map(float,b)))
        obj.SetName(name)
        return obj
    def circle(x):
        obj = part.Curves.CreateArc(NXOpen.Point3d(x,0.,0.),NXOpen.Vector3d(1.,0.,0.),NXOpen.Vector3d(0.,1.,0.),5.,0.,2*math.pi)
        obj.SetName('circular')
        return obj
    if 'solid' in test_id or 'all' in test_id:
        profile = circle(0.)
        path = line((5,0,0),(5,0,20),'path1')
        log('stored names', profile.Name,path.Name)
        call('StyledSweep', section='circular', guide='path1', body_preference='solid', name='closed_solid')
    if 'all' in test_id or 'sheet' in test_id:
        section = line((20,0,0),(30,0,0),'profile2')
        guide = line((20,0,0),(20,0,20),'path2')
        call('StyledSweep', section=section.Tag, guide=guide.Tag, body_preference='sheet', name='open_sheet')
        call('StyledSweep', section=section.Tag, guide=guide.Tag, body_preference='solid', name='bad_solid')
        call('StyledSweep', section=section.Tag, guide=section.Tag, name='bad_dup')
        line((24,8,0),(34,8,0),'profile2')
        call('StyledSweep', section='profile2', guide=guide.Tag, name='ambiguous')
    if 'all' in test_id or 'surfaces' in test_id:
        for i, kind in enumerate(['FourPointSurface','StudioSurface','CurveMesh','StudioNoGuide']):
            x = 45 + i*25
            coords = [(x,0,0),(x+15,0,0),(x+15,20,4),(x,20,0)]
            if kind=='FourPointSurface':
                points = [NXOpen.UF.UFSession.GetUFSession().Curve.CreatePoint(list(map(float,pos))) for pos in coords]
                for tag, label in zip(points,'ABCD'):
                    NXOpen.UF.UFSession.GetUFSession().Obj.SetName(tag,label)
                call(kind,points='A,B,C,D',name='TEST_PATCH')
                if not set(points).issubset({pt.Tag for pt in part.Points}):
                    raise RuntimeError('Source points were lost')
                log('input points retained',len(points))
            else:
                curves = [line(coords[a],coords[b],kind+str(k)) for k,(a,b) in enumerate([(0,1),(3,2),(0,3),(1,2)])]
                u = ','.join(str(c.Tag) for c in curves[:2])
                v = ','.join(str(c.Tag) for c in curves[2:])
                if kind=='StudioSurface':
                    call(kind,sections=u,guides=v,name=kind+'_test')
                elif kind=='StudioNoGuide':
                    call('StudioSurface',sections=u,name=kind+'_test')
                else:
                    call(kind,primary=u,cross=v,name=kind+'_test')
    log('saving')
    part.Save(NXOpen.BasePart.SaveComponents.TrueValue,NXOpen.BasePart.CloseAfterSave.FalseValue).Dispose()
    part.Close(NXOpen.BasePart.CloseWholeTree.FalseValue,NXOpen.BasePart.CloseModified.UseResponses,None)
    part,status=session.Parts.OpenBaseDisplay(str(prt))
    status.Dispose()
    log('reopened',[(b.Name,b.IsSolidBody,len(b.GetFaces())) for b in part.Bodies])
    if sorted(b.IsSolidBody for b in part.Bodies) != [False]*5 + [True]:
        raise RuntimeError('Expected five sheets and a solid after reopening')
    log('point count',len(list(part.Points)))
    log('features',[(f.FeatureType,f.Name) for f in part.Features])
    part.Close(NXOpen.BasePart.CloseWholeTree.FalseValue,NXOpen.BasePart.CloseModified.UseResponses,None)
    log('finished')
try:
    run()
except Exception:
    log(traceback.format_exc())
    raise


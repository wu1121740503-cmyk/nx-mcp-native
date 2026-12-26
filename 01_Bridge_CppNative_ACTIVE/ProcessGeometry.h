#pragma once
#include "ProcessJson.h"
#include <NXOpen/Curve.hxx>
#include <NXOpen/CurveCollection.hxx>
#include <NXOpen/Line.hxx>
#include <NXOpen/Arc.hxx>
#include <NXOpen/Sketch.hxx>
#include <NXOpen/InfiniteLine.hxx>
#include <NXOpen/NXMatrix.hxx>
#include <uf_curve.h>
namespace proc {
inline NXOpen::Point3d JsonPoint(const Json &j) {
    Require(j.type == Json::Array && (j.array.size() == 2 || j.array.size() == 3), "Point must contain two or three numbers");
    return NXOpen::Point3d(j.array[0].d(), j.array[1].d(), j.array.size() == 3 ? j.array[2].d() : 0);
}
inline NXOpen::Point3d SketchPoint(NXOpen::Sketch *sketch, const NXOpen::Point3d &p) {
    if (!sketch) return p;
    const auto m=sketch->Orientation()->Element();const auto o=sketch->Origin();
    return NXOpen::Point3d(o.X+p.X*m.Xx+p.Y*m.Yx+p.Z*m.Zx,o.Y+p.X*m.Xy+p.Y*m.Yy+p.Z*m.Zy,o.Z+p.X*m.Xz+p.Y*m.Yz+p.Z*m.Zz);
}
inline std::vector<NXOpen::Curve *> SegmentCurves(const std::string &text, NXOpen::Sketch *sketch = nullptr) {
    using namespace NXOpen;
    const auto segments=ParseJson(text);Require(segments.type==Json::Array&&!segments.array.empty(),"segments must be nonempty array");std::vector<Curve*> out;auto *p=WorkPart();
    auto point=[&](const Json &j){return SketchPoint(sketch,JsonPoint(j));};
    for(const auto &s:segments.array){Curve *curve=nullptr;auto type=s.at("type").s();
        if(type=="line")curve=p->Curves()->CreateLine(point(s.at("start")),point(s.at("end")));
        else if(type=="arc"){bool flipped=false;curve=p->Curves()->CreateArc(point(s.at("start")),point(s.at("mid")),point(s.at("end")),s.at("alternate").b(),&flipped);}
        else if(type=="circle"){
            auto o=point(s.at("center"));Vector3d x(1,0,0),y(0,1,0);if(sketch){auto m=sketch->Orientation()->Element();x=Vector3d(m.Xx,m.Xy,m.Xz);y=Vector3d(m.Yx,m.Yy,m.Yz);}else if(s.has("x_axis")&&s.has("y_axis")){auto a=JsonPoint(s.at("x_axis")),b=JsonPoint(s.at("y_axis"));x=Vector3d(a.X,a.Y,a.Z);y=Vector3d(b.X,b.Y,b.Z);}double r=s.at("radius").d();Require(r>0,"Circle radius must be positive");curve=p->Curves()->CreateArc(o,x,y,r,0,2*acos(-1.0));
        } else if(type=="spline"){
            const auto &points=s.at("points").array;Require(points.size()>=2&&points.size()<=1000,"Spline needs 2..1000 fit points");int degree=static_cast<int>(s.at("degree").d(std::min<size_t>(3,points.size()-1)));Require(degree>=1&&degree<=7&&degree<static_cast<int>(points.size()),"Invalid spline degree");std::vector<UF_CURVE_pt_slope_crvatr_t> data(points.size());
            for(size_t i=0;i<points.size();++i){auto q=point(points[i]);data[i].point[0]=q.X;data[i].point[1]=q.Y;data[i].point[2]=q.Z;data[i].slope_type=degree>=2&&(i==0||i+1==points.size())?UF_CURVE_SLOPE_AUTO:UF_CURVE_SLOPE_NONE;data[i].crvatr_type=UF_CURVE_CRVATR_NONE;}
            tag_t tag=NULL_TAG;Check(UF_CURVE_create_spline_thru_pts(degree,s.at("periodic").b()?1:0,static_cast<int>(data.size()),data.data(),nullptr,1,&tag));curve=dynamic_cast<Curve*>(NXObjectManager::Get(tag));
        } else if(type=="fillet"){
            tag_t objects[3]={};for(int i=0;i<2;++i){const auto &v=s.at(i==0?"curve_a":"curve_b");if(v.type!=Json::Null)objects[i]=Resolve(v.s());else{double raw=s.at(i==0?"a_index":"b_index").d(-1);Require(raw>=0&&raw<out.size()&&floor(raw)==raw,"Fillet requires curve tags or earlier segment indices");objects[i]=out[static_cast<size_t>(raw)]->Tag();}}auto c=point(s.at("center_hint"));double center[3]={c.X,c.Y,c.Z};double r=s.at("radius").d();Require(r>0,"Fillet radius must be positive");int trim[3]={s.at("trim").b(true)?1:0,s.at("trim").b(true)?1:0,0},arc[3]={};tag_t tag=NULL_TAG;Check(UF_CURVE_create_fillet(UF_CURVE_2_CURVE,objects,center,r,trim,arc,&tag));Require(tag!=NULL_TAG,"Curve fillet failed");curve=dynamic_cast<Curve*>(NXObjectManager::Get(tag));
        } else throw std::runtime_error("Segment type must be line, arc, circle, spline, or fillet");
        Require(curve!=nullptr,"NX did not create segment curve");if(sketch)sketch->AddGeometry(curve,Sketch::InferConstraintsOptionInferNoConstraints,Sketch::AddEllipseOptionTreatAsEllipse);out.push_back(curve);
    }return out;
}
inline std::vector<NXOpen::Curve *> GeometryCurves(const Args &a) {
    using namespace NXOpen;
    if(!a.s("segments").empty())return SegmentCurves(a.s("segments"));
    const auto text=a.s("curves");auto tags=text.empty()?std::vector<tag_t>():text[0]=='['?JsonTags(ParseJson(text)):Tags(text);
    if(tags.empty()&&!a.s("sketch").empty())tags.push_back(a.tag("sketch"));Require(!tags.empty(),"Supply segments, curves, or sketch");std::vector<Curve*> out;
    for(auto tag:tags){auto *object=NXObjectManager::Get(tag);if(auto *sketch=dynamic_cast<Sketch*>(object)){for(auto *geometry:sketch->GetAllGeometry())if(auto *curve=dynamic_cast<Curve*>(geometry))if(sketch->IsSketchGeometry(curve)&&!dynamic_cast<InfiniteLine*>(curve))out.push_back(curve);}else{auto *curve=dynamic_cast<Curve*>(object);Require(curve!=nullptr,"Expected curve or sketch tag");out.push_back(curve);}}
    Require(!out.empty(),"No usable profile curves");return out;
}
}

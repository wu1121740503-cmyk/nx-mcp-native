#include "ProcessJson.h"

#include <NXOpen/Axis.hxx>

#include <NXOpen/AxisCollection.hxx>

#include <NXOpen/Curve.hxx>

#include <NXOpen/CurveDumbRule.hxx>

#include <NXOpen/EdgeDumbRule.hxx>

#include <NXOpen/EdgeTangentRule.hxx>

#include <NXOpen/FaceDumbRule.hxx>

#include <NXOpen/BodyDumbRule.hxx>

#include <NXOpen/Direction.hxx>

#include <NXOpen/DirectionCollection.hxx>

#include <NXOpen/Expression.hxx>

#include <NXOpen/ExpressionCollectorSet.hxx>

#include <NXOpen/ExpressionCollectorSetList.hxx>

#include <NXOpen/Features_ChamferBuilder.hxx>

#include <NXOpen/Features_CylinderBuilder.hxx>

#include <NXOpen/Features_DesignFeatureCollection.hxx>

#include <NXOpen/Features_DraftBuilder.hxx>

#include <NXOpen/Features_EdgeBlendBuilder.hxx>

#include <NXOpen/Features_HolePackageBuilder.hxx>

#include <NXOpen/Features_RibBuilder.hxx>

#include <NXOpen/Features_ShellBuilder.hxx>

#include <NXOpen/Features_ThreadBuilder.hxx>

#include <NXOpen/Features_SheetMetal_BeadBuilder.hxx>

#include <NXOpen/Features_SheetMetal_ConvertToSheetmetalBuilder.hxx>

#include <NXOpen/Features_SheetMetal_FlatPatternBuilder.hxx>

#include <NXOpen/Features_SheetMetal_SheetmetalManager.hxx>

#include <NXOpen/GeometricUtilities_BooleanOperation.hxx>

#include <NXOpen/GeometricUtilities_ProjectionOptions.hxx>

#include <NXOpen/Point.hxx>

#include <NXOpen/PointCollection.hxx>

#include <NXOpen/ScCollector.hxx>

#include <NXOpen/ScCollectorCollection.hxx>

#include <NXOpen/ScRuleFactory.hxx>

#include <NXOpen/Section.hxx>

#include <NXOpen/SectionCollection.hxx>

#include <NXOpen/SelectDisplayableObject.hxx>

#include <NXOpen/SelectEdge.hxx>

#include <NXOpen/SelectFace.hxx>

#include <fstream>



namespace {

using namespace NXOpen;

using namespace NXOpen::Features;

template<class T> struct Destroy { void operator()(T *b) const { if (b) b->Destroy(); } };

template<class T> std::unique_ptr<T, Destroy<T>> Own(T *p) { proc::Require(p != nullptr, "NX builder unavailable"); return std::unique_ptr<T, Destroy<T>>(p); }

std::vector<tag_t> Tags(const std::string &text) { if (text.empty()) return {}; return text[0] == '[' ? proc::JsonTags(proc::ParseJson(text)) : proc::Tags(text); }

template<class T> T *Object(tag_t tag, const char *label) { auto *value = dynamic_cast<T *>(NXObjectManager::Get(tag)); proc::Require(value != nullptr, label); return value; }

std::vector<Edge *> Edges(const std::vector<tag_t> &tags) { std::vector<Edge *> out; for (auto t : tags) out.push_back(Object<Edge>(t, "Expected a real edge tag, not an ordinal index")); return out; }

std::vector<Face *> Faces(const std::vector<tag_t> &tags) { std::vector<Face *> out; for (auto t : tags) out.push_back(Object<Face>(t, "Expected a real face tag")); return out; }

ScCollector *EdgeCollector(const std::vector<Edge *> &edges, bool tangent, double angle) {

    proc::Require(!edges.empty(), "At least one real edge tag is required");

    auto *p = proc::WorkPart(); auto *collector = p->ScCollectors()->CreateCollector();

    std::vector<SelectionIntentRule *> rules;

    if (tangent) for (auto *edge : edges) rules.push_back(p->ScRuleFactory()->CreateRuleEdgeTangent(edge, nullptr, true, angle, false));

    else rules.push_back(p->ScRuleFactory()->CreateRuleEdgeDumb(edges));

    collector->ReplaceRules(rules, false); return collector;

}

ScCollector *FaceCollector(const std::vector<Face *> &faces) {

    proc::Require(!faces.empty(), "At least one real face tag is required"); auto *p = proc::WorkPart();

    auto *collector = p->ScCollectors()->CreateCollector(); collector->ReplaceRules({p->ScRuleFactory()->CreateRuleFaceDumb(faces)}, false); return collector;

}

Point3d Origin(const proc::Args &a) { return Point3d(a.d("x", 0), a.d("y", 0), a.d("z", 0)); }

Vector3d VectorDirection(const proc::Args &a) { Vector3d d(a.d("dx", 0), a.d("dy", 0), a.d("dz", 1)); const double n = std::hypot(d.X, std::hypot(d.Y,d.Z)); proc::Require(n > 1e-12, "Direction cannot be zero"); return Vector3d(d.X/n,d.Y/n,d.Z/n); }

std::string FeatureResult(Feature *f, const proc::Args &a) { proc::Require(f != nullptr, "NX returned no feature"); proc::Name(f->Tag(), a.s("name")); return "{\"feature\":{\"tag\":" + std::to_string(f->Tag()) + ",\"name\":" + proc::Quote(f->GetFeatureName().GetText()) + "}}"; }

std::vector<Edge *> SelectedEdges(const proc::Args &a) {

    auto tags = Tags(a.s("edges"));

    if (!tags.empty()) { proc::Require(!a.b("all_edges", false), "Use either edges or all_edges, not both"); return Edges(tags); }

    proc::Require(a.b("all_edges", false), "Explicit edges are required; full-body selection requires all_edges=true");

    auto *body = Object<Body>(proc::Body(a.tag("body")), "Expected body"); return body->GetEdges();

}

void AddBlendGroup(EdgeBlendBuilder *b, const std::vector<Edge *> &edges, double radius, bool tangent, double angle) {

    proc::Require(radius > 0, "Blend radius must be positive"); b->AddChainset(EdgeCollector(edges,tangent,angle), std::to_string(radius).c_str());

}

Feature *Blend(const proc::Args &a, const proc::Json *one = nullptr, double trialRadius = -1) {

    auto b = Own(proc::WorkPart()->Features()->CreateEdgeBlendBuilder(nullptr)); b->SetTolerance(a.d("tolerance",0.01));

    const auto groups = one ? proc::Json() : (a.s("groups").empty() ? proc::Json() : proc::ParseJson(a.s("groups")));

    if (one) AddBlendGroup(b.get(), Edges(proc::JsonTags(one->at("edges"))), trialRadius > 0 ? trialRadius : one->at("radius").d(), one->at("tangent_chain").b(),a.d("angle_tolerance",0.5));

    else if (groups.type != proc::Json::Null) { proc::Require(groups.type == proc::Json::Array && !groups.array.empty(), "groups must be a nonempty array"); for (const auto &g : groups.array) AddBlendGroup(b.get(),Edges(proc::JsonTags(g.at("edges"))),g.at("radius").d(),g.at("tangent_chain").b(a.b("tangent_chain",false)),a.d("angle_tolerance",0.5)); }

    else AddBlendGroup(b.get(),SelectedEdges(a),a.d("radius",a.d("r",1)),a.b("tangent_chain",false),a.d("angle_tolerance",0.5));

    if (!a.s("variable_points").empty()) for (const auto &v : proc::ParseJson(a.s("variable_points")).array) {

        auto *edge=Object<Edge>(proc::Resolve(v.at("edge").s()),"variable_points.edge must be a real edge tag");

        double t=v.at("t").d(), r=v.at("radius").d(); proc::Require(t>=0 && t<=1 && r>0,"Variable radius requires t=0..1 and radius>0");

        b->AddVariableRadiusDataNew(edge,std::to_string(t).c_str(),std::to_string(r).c_str(),nullptr,false,false);

    }

    return b->CommitFeature();

}

void AddPointSection(Section *section, const std::vector<Point *> &points) {

    proc::Require(!points.empty(), "Point list cannot be empty"); auto *p=proc::WorkPart();

    section->SetDistanceTolerance(0.01);section->SetChainingTolerance(0.0095);section->SetAngleTolerance(0.5);

    section->SetAllowedEntityTypes(Section::AllowTypesOnlyPoints);

    section->AddToSection({p->ScRuleFactory()->CreateRuleCurveDumbFromPoints(points)},points.front(),nullptr,nullptr,points.front()->Coordinates(),Section::ModeCreate,false);

}

std::vector<Curve *> Curves(const proc::Args &a) {

    std::vector<Curve *> out; for (auto t : Tags(a.s("curves"))) out.push_back(Object<Curve>(t,"Expected curve tag"));

    proc::Require(!out.empty(), "curves must contain real curve tags"); return out;

}

void AddCurves(Section *section, const std::vector<Curve *> &curves) {

    section->SetDistanceTolerance(0.01);section->SetChainingTolerance(0.0095);section->SetAngleTolerance(0.5);

    section->SetAllowedEntityTypes(Section::AllowTypesOnlyCurves);

    section->AddToSection({proc::WorkPart()->ScRuleFactory()->CreateRuleCurveDumb(curves)},curves.front(),nullptr,nullptr,Point3d(0,0,0),Section::ModeCreate,false);

}

std::wstring ModulePath(const wchar_t *name) {

    HMODULE self=nullptr; proc::Require(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&ModulePath),&self)!=0,"Cannot locate native module");

    wchar_t path[32768]={}; proc::Require(GetModuleFileNameW(self,path,32768)!=0,"Cannot locate native directory"); std::wstring out(path); return out.substr(0,out.find_last_of(L"\\/")+1)+name;

}

struct Library { HMODULE value; explicit Library(const wchar_t *name):value(LoadLibraryW(ModulePath(name).c_str())) { proc::Require(value!=nullptr,"Required field module missing; run nx_doctor and install complete matching-version release"); } ~Library(){if(value)FreeLibrary(value);} };

}



extern "C" __declspec(dllexport) int ProcessBlend(const char *text,char *msg,int len) {

    return proc::Run(text,msg,len,"MCP selected edge blend",true,[&](){proc::Args a(text); return FeatureResult(Blend(a),a);});

}

extern "C" __declspec(dllexport) int ProcessChamfer(const char *text,char *msg,int len) {

    return proc::Run(text,msg,len,"MCP selected edge chamfer",true,[&](){

        proc::Args a(text); auto groups=a.s("groups").empty()?proc::Json():proc::ParseJson(a.s("groups"));

        std::vector<proc::Json> entries=groups.array; if(entries.empty()) entries.push_back(proc::Json());

        std::ostringstream out; out<<"{\"features\":["; size_t n=0;

        for(const auto &g:entries) {

            auto b=Own(proc::WorkPart()->Features()->CreateChamferBuilder(nullptr));

            auto edges=g.type==proc::Json::Null?SelectedEdges(a):Edges(proc::JsonTags(g.at("edges")));

            b->SetSmartCollector(EdgeCollector(edges,g.at("tangent_chain").b(a.b("tangent_chain",false)),a.d("angle_tolerance",0.5)));

            const double d1=g.at("offset1").d(a.d("offset1",a.d("d",1))), d2=g.at("offset2").d(a.d("offset2",d1));

            proc::Require(d1>0&&d2>0,"Chamfer offsets must be positive");

            std::string mode=g.at("mode").s(a.s("mode","two_offsets"));

            b->SetOption(mode=="offset_angle"?ChamferBuilder::ChamferOptionOffsetAndAngle:mode=="symmetric"?ChamferBuilder::ChamferOptionSymmetricOffsets:ChamferBuilder::ChamferOptionTwoOffsets);

            b->SetFirstOffset(std::to_string(d1).c_str()); b->SetSecondOffset(std::to_string(d2).c_str());

            b->SetAngle(std::to_string(g.at("angle").d(a.d("angle",45))).c_str()); b->SetReverseOffsets(g.at("reverse").b(a.b("reverse",false)));

            auto *f=b->CommitFeature(); proc::Require(f!=nullptr,"Chamfer failed"); proc::Name(f->Tag(),a.s("name")); if(n++)out<<',';out<<"{\"tag\":"<<f->Tag()<<",\"name\":"<<proc::Quote(f->GetFeatureName().GetText())<<'}';

        } out<<"]}";return out.str();

    });

}

extern "C" __declspec(dllexport) int ProcessHole(const char *text,char *msg,int len) {

    return proc::Run(text,msg,len,"MCP HolePackage",true,[&](){

        proc::Args a(text); auto *p=proc::WorkPart(); auto *body=Object<Body>(proc::Body(a.tag("body")),"Expected target body");

        auto b=Own(p->Features()->CreateHolePackageBuilder(nullptr)); const std::string type=a.s("type","simple");

        auto kind=HolePackageBuilder::TypesOfHoleSimple;

        if(type=="counterbore")kind=HolePackageBuilder::TypesOfHoleCounterbored;else if(type=="countersink")kind=HolePackageBuilder::TypesOfHoleCountersink;else if(type=="threaded")kind=HolePackageBuilder::TypesOfHoleThreadedHole;else proc::Require(type=="simple","type must be simple/counterbore/countersink/threaded");

        b->SetTypeOfHole(kind);b->SetSizeOfHole(HolePackageBuilder::SizesOfHoleCustom);b->SetTolerance(a.d("tolerance",0.01));

        const double dia=a.d("diameter",a.d("dia",5)), depth=a.d("depth",10);proc::Require(dia>0&&depth>0,"diameter and depth must be positive");

        if(type=="simple"){b->GeneralSimpleHoleDiameter()->SetRightHandSide(std::to_string(dia));b->GeneralSimpleHoleDepth()->SetRightHandSide(std::to_string(depth));}

        if(type=="counterbore"){b->GeneralCounterboreHoleDiameter()->SetRightHandSide(std::to_string(dia));b->GeneralCounterboreHoleDepth()->SetRightHandSide(std::to_string(depth));}

        if(type=="countersink"){b->GeneralCountersinkHoleDiameter()->SetRightHandSide(std::to_string(dia));b->GeneralCountersinkHoleDepth()->SetRightHandSide(std::to_string(depth));}

        if(type=="counterbore"){b->GeneralCounterboreDiameter()->SetRightHandSide(std::to_string(a.d("counter_diameter",dia*1.6)));b->GeneralCounterboreDepth()->SetRightHandSide(std::to_string(a.d("counter_depth",2)));}

        if(type=="countersink"){b->GeneralCountersinkDiameter()->SetRightHandSide(std::to_string(a.d("counter_diameter",dia*1.8)));b->GeneralCountersinkAngle()->SetRightHandSide(std::to_string(a.d("counter_angle",90)));}

        if(type=="threaded"){proc::Require(!a.s("thread_standard").empty()&&!a.s("thread_size").empty(),"Threaded holes require NX thread_standard and thread_size from installed table");b->SetThreadStandard(a.s("thread_standard").c_str());b->SetThreadSize(a.s("thread_size").c_str());b->SetRadialEngageOption(a.s("radial_engage","0.75").c_str());b->SetRelateHoleDepthToThreadDepth(false);b->TapDrillDiameter()->SetRightHandSide(std::to_string(dia));b->SetThreadedReliefEnabled(false);b->ThreadedHoleDepth()->SetRightHandSide(std::to_string(depth));b->SetThreadedStartChamferEnabled(false);b->SetThreadedEndChamferEnabled(false);b->SetThreadLengthOption(HolePackageBuilder::ThreadLengthOptionsCustom);b->ThreadDepth()->SetRightHandSide(std::to_string(a.d("thread_depth",depth*0.75)));}

        b->SetHoleDepthLimitOption(a.b("through",false)?HolePackageBuilder::HoleDepthLimitOptionsThroughBody:HolePackageBuilder::HoleDepthLimitOptionsValue);

        b->BooleanOperation()->SetType(GeometricUtilities::BooleanOperation::BooleanTypeSubtract);b->BooleanOperation()->SetTargetBodies({body});

        b->ProjectionDirection()->SetProjectDirectionMethod(GeometricUtilities::ProjectionOptions::DirectionTypeVector);

        b->ProjectionDirection()->SetProjectVector(p->Directions()->CreateDirection(Origin(a),VectorDirection(a),SmartObject::UpdateOptionWithinModeling));

        std::vector<Point *> points;

        if(!a.s("points").empty())for(auto t:Tags(a.s("points")))points.push_back(Object<Point>(t,"points must be NX point tags"));

        else points.push_back(p->Points()->CreatePoint(Origin(a)));

        AddPointSection(b->HolePosition(),points);return FeatureResult(b->CommitFeature(),a);

    });

}

extern "C" __declspec(dllexport) int ProcessDressup(const char *text,char *msg,int len) {

    return proc::Run(text,msg,len,"MCP radius trial groups",true,[&](){

        proc::Args a(text);auto groups=proc::ParseJson(a.s("groups"));proc::Require(!groups.array.empty(),"groups required");std::ostringstream out;out<<"{\"groups\":[";size_t index=0;

        auto *s=Session::GetSession();

        for(const auto &g:groups.array){proc::Require(!g.at("radii").array.empty(),"Every group needs candidate radii");bool done=false;std::ostringstream attempts;attempts<<'[';size_t n=0;Feature *f=nullptr;double chosen=0;

            for(const auto &r:g.at("radii").array){double radius=r.d();proc::Require(radius>0,"Trial radius must be positive");auto mark=s->SetUndoMark(Session::MarkVisibilityInvisible,"Trial radius");

                try{f=Blend(a,&g,radius);proc::Require(s->UpdateManager()->DoUpdate(mark)==0,"Update failed");chosen=radius;done=true;s->DeleteUndoMark(mark,nullptr);if(n++)attempts<<',';attempts<<"{\"radius\":"<<radius<<",\"ok\":true}";break;}

                catch(const NXException &e){s->UndoToMark(mark,nullptr);s->DeleteUndoMark(mark,nullptr);if(n++)attempts<<',';attempts<<"{\"radius\":"<<radius<<",\"ok\":false,\"message\":"<<proc::Quote(e.Message())<<'}';}

                catch(const std::exception &e){s->UndoToMark(mark,nullptr);s->DeleteUndoMark(mark,nullptr);if(n++)attempts<<',';attempts<<"{\"radius\":"<<radius<<",\"ok\":false,\"message\":"<<proc::Quote(e.what())<<'}';}

            }attempts<<']';proc::Require(done,"All candidate radii failed; entire dressup rolled back");if(index++)out<<',';out<<"{\"feature\":"<<f->Tag()<<",\"radius\":"<<chosen<<",\"attempts\":"<<attempts.str()<<'}';

        }out<<"]}";return out.str();

    });

}

extern "C" __declspec(dllexport) int ProcessShellGroups(const char *text,char *msg,int len) {

    return proc::Run(text,msg,len,"MCP grouped shell",true,[&](){proc::Args a(text);auto *p=proc::WorkPart();auto b=Own(p->Features()->CreateShellBuilder(nullptr));b->SetTolerance(a.d("tolerance",0.01));b->SetBody(Object<Body>(proc::Body(a.tag("body")),"Expected body"));const double th=a.d("thickness",1);proc::Require(th>0,"thickness must be positive");b->SetDefaultThickness(std::to_string(th).c_str());b->SetDefaultThicknessFlip(a.b("outward",false));

        auto removed=Faces(Tags(a.s("remove_faces")));if(!removed.empty())b->SetRemovedFacesCollector(FaceCollector(removed));

        if(!a.s("groups").empty())for(const auto &g:proc::ParseJson(a.s("groups")).array){double t=g.at("thickness").d();proc::Require(t>0,"Group thickness must be positive");auto *set=p->CreateExpressionCollectorSet(FaceCollector(Faces(proc::JsonTags(g.at("faces")))),std::to_string(t).c_str(),"Length",0);set->SetItemFlipFlag(g.at("outward").b(a.b("outward",false)));b->FaceThicknesses()->Append(set);}

        return FeatureResult(b->CommitFeature(),a);});

}

extern "C" __declspec(dllexport) int ProcessDraftGroups(const char *text,char *msg,int len) {

    return proc::Run(text,msg,len,"MCP multi face draft",true,[&](){proc::Args a(text);auto *p=proc::WorkPart();auto b=Own(p->Features()->CreateDraftBuilder(nullptr));b->SetDistanceTolerance(a.d("tolerance",0.01));b->SetAngleTolerance(a.d("angle_tolerance",0.5));b->SetTypeOfDraft(DraftBuilder::TypeFace);b->SetDirection(p->Directions()->CreateDirection(Origin(a),VectorDirection(a),SmartObject::UpdateOptionWithinModeling));b->StationaryReference()->ReplaceRules({p->ScRuleFactory()->CreateRuleFaceDumb(Faces(Tags(a.s("stationary_faces"))))},false);b->SetDraftReferencesMethod(DraftBuilder::DraftReferencesMethodsStationaryFace);

        const auto groups=proc::ParseJson(a.s("groups"));proc::Require(!groups.array.empty(),"groups required");for(const auto &g:groups.array){double angle=g.at("angle").d();proc::Require(angle>-89&&angle<89,"draft angle must be between -89 and 89 degrees");auto *set=p->CreateExpressionCollectorSet(FaceCollector(Faces(proc::JsonTags(g.at("faces")))),std::to_string(angle).c_str(),"Angle",0);b->FaceSetAngleExpressionList()->Append(set);}return FeatureResult(b->CommitFeature(),a);});

}

extern "C" __declspec(dllexport) int ProcessThread(const char *text,char *msg,int len) {

    return proc::Run(text,msg,len,"MCP thread",true,[&](){proc::Args a(text);auto b=Own(proc::WorkPart()->Features()->CreateThreadBuilder(nullptr));auto *face=Object<Face>(a.tag("face"),"Expected cylindrical face tag");int type=0;double center[3]={},axis[3]={},box[6]={},radius=0,rd=0;int sense=0;proc::Check(UF_MODL_ask_face_data(face->Tag(),&type,center,axis,box,&radius,&rd,&sense));proc::Require(type==16,"Thread requires a cylindrical face");

        b->SetThreadType(a.b("detailed",false)?ThreadBuilder::TypeDetailed:ThreadBuilder::TypeSymbolic);b->SetMatchThreadSizeToCylinder(false);b->SetThreadInput(a.s("standard").empty()?ThreadBuilder::InputManual:ThreadBuilder::InputThreadTable);b->SetThreadLimit(a.b("full_length",false)?ThreadBuilder::LimitOptionFull:ThreadBuilder::LimitOptionValue);b->CylindricalFace()->SetValue(face);

        Face *start=nullptr;const bool reverse=a.b("reverse",false);if(!a.s("start_face").empty())start=Object<Face>(a.tag("start_face"),"Expected thread start face");else {double best=reverse?-1e300:1e300;for(auto *f:face->GetBody()->GetFaces()){int kind=0,orientation=0;double pt[3]={},normal[3]={},bounds[6]={},r=0,r2=0;proc::Check(UF_MODL_ask_face_data(f->Tag(),&kind,pt,normal,bounds,&r,&r2,&orientation));if(kind!=22||fabs(normal[0]*axis[0]+normal[1]*axis[1]+normal[2]*axis[2])<0.99)continue;double at=pt[0]*axis[0]+pt[1]*axis[1]+pt[2]*axis[2];if((reverse&&at>best)||(!reverse&&at<best)){best=at;start=f;}}}proc::Require(start&&start->GetBody()==face->GetBody(),"Thread requires a planar start_face on cylindrical face body");b->StartObject()->SetValue(start);b->SetThreadHandedness(a.b("left_hand",false)?ThreadBuilder::HandednessLeftHand:ThreadBuilder::HandednessRightHand);b->SetReverseThreadDirection(reverse);b->ThreadLength()->SetRightHandSide(std::to_string(a.d("length",10)));

        if(a.s("standard").empty()){b->SetThreadInput(ThreadBuilder::InputManual);double pt[3]={},dir[3]={},box[6]={},radius=0,rd=0;int kind=0,sense=0;proc::Check(UF_MODL_ask_face_data(face->Tag(),&kind,pt,dir,box,&radius,&rd,&sense));b->ShaftDiameterExp()->SetRightHandSide(std::to_string(2*radius));b->TapDrillDiameterExp()->SetRightHandSide(std::to_string(2*radius));b->MajorDiameterExp()->SetRightHandSide(std::to_string(a.d("major_diameter",6)));b->MinorDiameterExp()->SetRightHandSide(std::to_string(a.d("minor_diameter",5)));b->PitchExp()->SetRightHandSide(std::to_string(a.d("pitch",1)));b->AngleExp()->SetRightHandSide(std::to_string(a.d("angle",60)));}

        else{b->SetThreadInput(ThreadBuilder::InputThreadTable);b->SetThreadStandard(a.s("standard").c_str());b->SetThreadSize(a.s("size").c_str());}return FeatureResult(b->CommitFeature(),a);});

}

extern "C" __declspec(dllexport) int ProcessBoss(const char *text,char *msg,int len) {

    return proc::Run(text,msg,len,"MCP boss",true,[&](){proc::Args a(text);auto b=Own(proc::WorkPart()->Features()->CreateCylinderBuilder(nullptr));b->SetOrigin(Origin(a));b->SetDirection(VectorDirection(a));const double dia=a.d("diameter",10),height=a.d("height",5);proc::Require(dia>0&&height>0,"diameter and height must be positive");b->Diameter()->SetRightHandSide(std::to_string(dia));b->Height()->SetRightHandSide(std::to_string(height));b->BooleanOption()->SetType(GeometricUtilities::BooleanOperation::BooleanTypeUnite);b->BooleanOption()->SetTargetBodies({Object<Body>(proc::Body(a.tag("body")),"Expected target body")});return FeatureResult(b->CommitFeature(),a);});

}

extern "C" __declspec(dllexport) int ProcessRib(const char *text,char *msg,int len) {

    return proc::Run(text,msg,len,"MCP rib",true,[&](){proc::Args a(text);auto *p=proc::WorkPart();auto b=Own(p->Features()->DesignFeatureCollection()->CreateRibBuilder(nullptr));auto *body=Object<Body>(proc::Body(a.tag("body")),"Expected target body");b->TargetBody()->ReplaceRules({p->ScRuleFactory()->CreateRuleBodyDumb({body})},false);AddCurves(b->Section(),Curves(a));double th=a.d("thickness",2);proc::Require(th>0,"thickness must be positive");b->RibThickness()->SetRightHandSide(std::to_string(th));b->SetRibType(a.s("type","perpendicular")=="parallel"?RibBuilder::RibTypesParalleltoSectionPlane:RibBuilder::RibTypesPerpendiculartoSectionPlane);b->SetReverseRibDirection(a.b("reverse",false));b->SetCombineRibWithTarget(true);return FeatureResult(b->CommitFeature(),a);});

}

extern "C" __declspec(dllexport) int ProcessFlatpattern(const char *text,char *msg,int len) {

    return proc::Run(text,msg,len,"MCP flat pattern",true,[&](){proc::Args a(text);auto *p=proc::WorkPart();auto *body=Object<Body>(proc::Body(a.tag("body")),"Expected body");auto *sm=p->Features()->SheetmetalManager();Face *base=nullptr;

        if(!a.s("base_face").empty())base=Object<Face>(a.tag("base_face"),"Expected base face");else{double largest=-1;for(auto *f:body->GetFaces()){int type=0;proc::Check(UF_MODL_ask_face_type(f->Tag(),&type));if(type!=22)continue;double box[6]={};proc::Check(UF_MODL_ask_bounding_box(f->Tag(),box));double x=box[3]-box[0],y=box[4]-box[1],z=box[5]-box[2],score=x*y+y*z+z*x;if(score>largest){largest=score;base=f;}}}

        proc::Require(base&&base->GetBody()==body,"A planar base face on body is required");

        if(!sm->IsSheetmetalBody(body)){proc::Require(a.b("convert",false),"Body is not sheet metal; explicitly request convert=true or use nx_unfold for freeform surfaces");auto c=Own(sm->CreateConvertToSheetmetalFeatureBuilder(nullptr));c->SetBaseFace(base);c->Commit();}

        auto b=Own(sm->CreateFlatPatternBuilder(nullptr));b->UpwardFace()->SetValue(base);auto edges=base->GetEdges();proc::Require(!edges.empty(),"Base face has no edge");auto *x=a.s("x_edge").empty()?edges.front():Object<Edge>(a.tag("x_edge"),"Expected X edge tag");b->XAxisEdge()->SetValue(x);b->SetAssociative(a.b("associative",true));b->SetKeepFlatSolidExternal(true);return FeatureResult(b->CommitFeature(),a);});

}

extern "C" __declspec(dllexport) int ProcessUnfold(const char *text,char *msg,int len) {

    return proc::Run(text,msg,len,"MCP field unfold",true,[&](){proc::Args a(text);auto faces=Faces(Tags(a.s("faces")));proc::Require(!faces.empty(),"faces required");auto edges=Edges(Tags(a.s("fixed_edges")));std::vector<int> ft,et;for(auto *f:faces)ft.push_back(static_cast<int>(f->Tag()));for(auto *e:edges)et.push_back(static_cast<int>(e->Tag()));Library lib(L"NxUnfoldBtn.dll");using Fn=int(*)(const int*,int,const int*,int,int);auto fn=reinterpret_cast<Fn>(GetProcAddress(lib.value,"RunUnfoldFacesWithEdges"));proc::Require(fn!=nullptr,"NxUnfoldBtn module lacks RunUnfoldFacesWithEdges; install complete matching-version release");const int rc=fn(ft.data(),static_cast<int>(ft.size()),et.data(),static_cast<int>(et.size()),a.b("offset",true)?1:0);proc::Require(rc==0,"Field unfolding failed, code="+std::to_string(rc)+"; see nx_unfold_btn.log");return std::string("{\"module\":\"NxUnfoldBtn\",\"face_count\":")+std::to_string(faces.size())+",\"fixed_edge_count\":"+std::to_string(edges.size())+"}";});

}

extern "C" __declspec(dllexport) int ProcessHem(const char *text,char *msg,int len) {

    return proc::Run(text,msg,len,"MCP field closed hem unfold",true,[&](){proc::Args a(text);const auto folds=Faces(Tags(a.s("return_faces"))),rolls=Faces(Tags(a.s("radius_faces")));proc::Require(!folds.empty()&&!rolls.empty(),"return_faces and radius_faces required");auto *body=Object<Body>(proc::Body(a.tag("body")),"Expected body");std::ostringstream payload;payload<<"body="<<body->Tag()<<"\ncyl="<<rolls.front()->Tag()<<"\nhemonly=1\nselected=1\nprofile=1\nkeep=1\nhemk="<<a.d("k_factor",0.5224261007);if(a.d("thickness",0)>0)payload<<"\nth="<<a.d("thickness",0);payload<<"\nhemfaces=";for(size_t i=0;i<folds.size();++i){proc::Require(folds[i]->GetBody()==body,"return face belongs to another body");if(i)payload<<',';payload<<folds[i]->Tag();}payload<<"\ncyls=";for(size_t i=0;i<rolls.size();++i){proc::Require(rolls[i]->GetBody()==body,"radius face belongs to another body");if(i)payload<<',';payload<<rolls[i]->Tag();}Library lib(L"NxAnalyze.dll");using Fn=int(*)(const char*,char*,int);auto fn=reinterpret_cast<Fn>(GetProcAddress(lib.value,"HemUnfold"));proc::Require(fn!=nullptr,"NxAnalyze lacks field HemUnfold");char report[8192]={};const int rc=fn(payload.str().c_str(),report,sizeof(report));proc::Require(rc==0,std::string("Closed hem unfold failed: ")+report);return std::string("{\"operation\":\"unfold_closed_hem\",\"report\":")+proc::Quote(report)+"}";});

}

extern "C" __declspec(dllexport) int ProcessBead(const char *text,char *msg,int len) {

    return proc::Run(text,msg,len,"MCP sheet metal bead",true,[&](){proc::Args a(text);auto *p=proc::WorkPart();auto b=Own(p->Features()->SheetmetalManager()->CreateBeadFeatureBuilder(nullptr));auto *section=p->Sections()->CreateSection(0.01,0.01,0.5);AddCurves(section,Curves(a));b->SetSection(section);double h=a.d("height",2),w=a.d("width",6);proc::Require(h>0&&w>0,"height/width must be positive");b->Height()->SetRightHandSide(std::to_string(h));b->Width()->SetRightHandSide(std::to_string(w));b->PunchedWidth()->SetRightHandSide(std::to_string(a.d("punched_width",w)));b->Radius()->SetRightHandSide(std::to_string(a.d("radius",1)));const auto end=a.s("end_type","formed");b->SetEndType(end=="punched"?SheetMetal::BeadBuilder::EndTypeOptionsPunched:end=="lanced"?SheetMetal::BeadBuilder::EndTypeOptionsLanced:end=="tapered"?SheetMetal::BeadBuilder::EndTypeOptionsTapered:SheetMetal::BeadBuilder::EndTypeOptionsFormed);b->SetHeightSide(a.b("reverse",false)?SheetMetal::BeadBuilder::HeightSideOptionsSectionReverseNormalSide:SheetMetal::BeadBuilder::HeightSideOptionsSectionNormalSide);const auto type=a.s("type","circular");b->SetCrossSectionType(type=="u"?SheetMetal::BeadBuilder::CrossSectionTypeOptionsUshaped:type=="v"?SheetMetal::BeadBuilder::CrossSectionTypeOptionsVshaped:SheetMetal::BeadBuilder::CrossSectionTypeOptionsCircular);return FeatureResult(b->CommitFeature(),a);});

}

extern "C" __declspec(dllexport) int ProcessFinishCheck(const char *text,char *msg,int len) {

    return proc::Run(text,msg,len,"MCP finish checks",false,[&](){proc::Args a(text);std::vector<Body*> bodies;for(auto t:Tags(a.s("bodies")))bodies.push_back(Object<Body>(proc::Body(t),"Expected body"));if(bodies.empty())for(auto *b:*proc::WorkPart()->Bodies())bodies.push_back(b);proc::Require(bodies.size()<=64,"Use at most 64 bodies per finish check");std::ostringstream out;out<<"{\"bodies\":[";bool passed=true;size_t index=0;for(auto *body:bodies){int count=0,*tokens=nullptr;tag_t *faultTags=nullptr;const int rc=UF_MODL_ask_body_consistency(body->Tag(),&count,&tokens,&faultTags);if(index++)out<<',';out<<"{\"tag\":"<<body->Tag()<<",\"solid\":"<<(body->IsSolidBody()?"true":"false")<<",\"faces\":"<<body->GetFaces().size()<<",\"edges\":"<<body->GetEdges().size()<<",\"error_code\":"<<rc<<",\"fault_count\":"<<count<<",\"faults\":[";for(int i=0;i<count&&i<16;++i){if(i)out<<',';char error[1024]={};UF_get_fail_message(tokens[i],error);out<<"{\"tag\":"<<faultTags[i]<<",\"code\":"<<tokens[i]<<",\"message\":"<<proc::Quote(error)<<'}';}out<<"]}";if(tokens)UF_free(tokens);if(faultTags)UF_free(faultTags);if(rc||count)passed=false;}out<<"],\"passed\":"<<(passed?"true":"false")<<",\"required_next\":[\"nx_draft_analysis\"],\"scope\":\"NX body consistency; draft and process intent require separate analysis\"}";return out.str();});

}


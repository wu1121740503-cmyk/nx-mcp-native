#include "ProcessCommon.h"

#include <NXOpen/BodyDumbRule.hxx>
#include <NXOpen/BodyCollection.hxx>
#include <NXOpen/Curve.hxx>
#include <NXOpen/CurveDumbRule.hxx>
#include <NXOpen/DatumPlane.hxx>
#include <NXOpen/Direction.hxx>
#include <NXOpen/DirectionCollection.hxx>
#include <NXOpen/Edge.hxx>
#include <NXOpen/EdgeDumbRule.hxx>
#include <NXOpen/Expression.hxx>
#include <NXOpen/Face.hxx>
#include <NXOpen/FaceDumbRule.hxx>
#include <NXOpen/Features_BooleanBuilder.hxx>
#include <NXOpen/Features_ExtendSheetBuilder.hxx>
#include <NXOpen/Features_FeatureCollection.hxx>
#include <NXOpen/Features_SewBuilder.hxx>
#include <NXOpen/Features_TrimAndExtendBuilder.hxx>
#include <NXOpen/Features_TrimBody2Builder.hxx>
#include <NXOpen/Features_TrimFeatureCollection.hxx>
#include <NXOpen/Features_TrimSheetBuilder.hxx>
#include <NXOpen/GeometricUtilities_BooleanToolBuilder.hxx>
#include <NXOpen/GeometricUtilities_FacePlaneToolBuilder.hxx>
#include <NXOpen/GeometricUtilities_FaceSetData.hxx>
#include <NXOpen/GeometricUtilities_ProjectionOptions.hxx>
#include <NXOpen/Plane.hxx>
#include <NXOpen/PlaneCollection.hxx>
#include <NXOpen/Point.hxx>
#include <NXOpen/FourPointSurfaceBuilder.hxx>
#include <NXOpen/Features_StudioSurfaceBuilder1.hxx>
#include <NXOpen/Features_ThroughCurveMeshBuilder.hxx>
#include <NXOpen/Features_FreeformSurfaceCollection.hxx>
#include <NXOpen/PointCollection.hxx>
#include <NXOpen/RegionPoint.hxx>
#include <NXOpen/RegionPointList.hxx>
#include <NXOpen/ScCollector.hxx>
#include <NXOpen/ScCollectorCollection.hxx>
#include <NXOpen/ScRuleFactory.hxx>
#include <NXOpen/Section.hxx>
#include <NXOpen/SectionList.hxx>
#include <NXOpen/SectionCollection.hxx>
#include <NXOpen/SelectBodyList.hxx>
#include <NXOpen/SelectObjectList.hxx>
#include <NXOpen/SelectionIntentRule.hxx>
#include <uf_modl_freeform.h>

namespace {
using namespace NXOpen;
using namespace NXOpen::Features;

struct DestroyBuilder {
    template <typename BuilderType> void operator()(BuilderType *builder) const {
        if (builder) builder->Destroy();
    }
};

template <typename BuilderType>
using BuilderPtr = std::unique_ptr<BuilderType, DestroyBuilder>;

std::vector<double> Triplet(const std::string &text, const char *label) {
    std::vector<double> result;
    std::istringstream input(text);
    std::string item;
    while (std::getline(input, item, ',')) {
        item = proc::Trim(item);
        char *end = nullptr;
        errno = 0;
        double value = strtod(item.c_str(), &end);
        proc::Require(!errno && end != item.c_str() && !*end && std::isfinite(value),
                      std::string(label) + " must contain three finite comma-separated numbers");
        result.push_back(value);
    }
    proc::Require(result.size() == 3 && !text.empty() && text.back() != ',',
                  std::string(label) + " must contain exactly three numbers");
    return result;
}

Point3d PointValue(const std::string &text, const char *label) {
    const auto xyz = Triplet(text, label);
    return Point3d(xyz[0], xyz[1], xyz[2]);
}

Vector3d Vector(const std::string &text, const char *label) {
    auto xyz = Triplet(text, label);
    const double length = std::hypot(xyz[0], std::hypot(xyz[1], xyz[2]));
    proc::Require(length > 1e-12 && std::isfinite(length), std::string(label) + " must be a nonzero vector");
    return Vector3d(xyz[0] / length, xyz[1] / length, xyz[2] / length);
}

double Tolerance(const proc::Args &args) {
    const double tolerance = args.d("tolerance", .01);
    proc::Require(tolerance > 0, "tolerance must be positive in part length units");
    return tolerance;
}

std::vector<Body *> Bodies(const std::string &text, bool requireSheet = false) {
    std::vector<Body *> bodies;
    for (tag_t object : proc::Tags(text)) {
        auto *body = dynamic_cast<Body *>(NXObjectManager::Get(proc::Body(object)));
        proc::Require(body != nullptr, "A body input could not be resolved");
        proc::Require(!requireSheet || body->IsSheetBody(), "Input must be a sheet body");
        proc::Require(std::find(bodies.begin(), bodies.end(), body) == bodies.end(), "The same body was specified twice");
        bodies.push_back(body);
    }
    proc::Require(!bodies.empty(), "At least one body is required");
    return bodies;
}

template <typename T>
void Disjoint(const std::vector<T *> &targets, const std::vector<T *> &tools,
              const char *message = "Target and tool bodies must be different") {
    for (auto *tool : tools)
        proc::Require(std::find(targets.begin(), targets.end(), tool) == targets.end(),
                      message);
}

void BodyRules(ScCollector *collector, const std::vector<Body *> &bodies) {
    auto *rule = proc::WorkPart()->ScRuleFactory()->CreateRuleBodyDumb(bodies, true);
    collector->ReplaceRules({rule}, false);
}

std::vector<Curve *> Curves(const std::string &text, size_t minimum, const char *label) {
    const auto tags = proc::Tags(text);
    proc::Require(tags.size() >= minimum,
                  std::string(label) + " requires at least " + std::to_string(minimum) + " curves");
    std::vector<Curve *> curves;
    curves.reserve(tags.size());
    for (tag_t tag : tags) {
        auto *curve = dynamic_cast<Curve *>(NXObjectManager::Get(tag));
        proc::Require(curve != nullptr, std::string(label) + " inputs must be curves");
        curves.push_back(curve);
    }
    return curves;
}

Section *CurveSection(Part *part, Curve *curve) {
    std::vector<Curve *> oneCurve{curve};
    std::vector<SelectionIntentRule *> rules{
        part->ScRuleFactory()->CreateRuleCurveDumb(oneCurve)};
    auto *section = part->Sections()->CreateSection(0.0095, 0.01, 0.5);
    proc::Require(section != nullptr, "Cannot create curve section");
    section->SetAllowedEntityTypes(Section::AllowTypesOnlyCurves);
    section->AllowSelfIntersection(false);
    section->AddToSection(rules, curve, nullptr, nullptr, Point3d(0.0, 0.0, 0.0),
                          Section::ModeCreate, true);
    return section;
}

std::vector<Section *> CurveSections(Part *part, const std::vector<Curve *> &curves) {
    std::vector<Section *> sections;
    sections.reserve(curves.size());
    for (auto *curve : curves) sections.push_back(CurveSection(part, curve));
    return sections;
}

std::string BodyObjectResult(NXObject *object, const proc::Args &args, bool expectSolid = false) {
    proc::Require(object != nullptr, "NX did not return the created surface body");
    Body *body = dynamic_cast<Body *>(object);
    if (auto *feature = dynamic_cast<Feature *>(object)) {
        const auto bodies = feature->GetBodies();
        proc::Require(bodies.size() == 1, "The created feature must contain one body");
        body = bodies.front();
    }
    proc::Require(body != nullptr, "NX did not return a body for the created surface");
    const bool solid = body->IsSolidBody();
    proc::Require(expectSolid ? solid : body->IsSheetBody(),
                  expectSolid ? "NX did not create a solid body" : "NX did not create a sheet body");
    proc::Name(object->Tag(), args.s("name"));
    std::ostringstream result;
    result << "{\"object\":" << object->Tag()
           << ",\"body\":" << body->Tag()
           << ",\"solid\":" << (solid ? "true" : "false")
           << ",\"faces\":" << body->GetFaces().size() << '}';
    return result.str();
}

// Selection stays explicit. Body inputs are expanded to their own faces only.
void FaceEdgeRules(ScCollector *collector, const std::string &text,
                   bool allowFaces, bool allowEdges, bool allowPlanes = false) {
    std::vector<Face *> faces;
    std::vector<Edge *> edges;
    std::vector<DatumPlane *> planes;
    const auto tags = proc::Tags(text);
    proc::Require(!tags.empty(), "A face, edge or plane selection is required");
    for (tag_t tag : tags) {
        auto *object = NXObjectManager::Get(tag);
        if (auto *face = dynamic_cast<Face *>(object)) {
            proc::Require(allowFaces, "This selection requires edges");
            faces.push_back(face);
        } else if (auto *edge = dynamic_cast<Edge *>(object)) {
            proc::Require(allowEdges, "This selection requires faces or planes");
            edges.push_back(edge);
        } else if (auto *plane = dynamic_cast<DatumPlane *>(object)) {
            proc::Require(allowPlanes, "Datum planes are unsupported for this selection");
            planes.push_back(plane);
        } else {
            proc::Require(allowFaces, "This selection requires edge tags");
            auto *body = dynamic_cast<Body *>(NXObjectManager::Get(proc::Body(tag)));
            proc::Require(body && body->IsSheetBody(), "Only a sheet body can be expanded to tool faces");
            auto bodyFaces = body->GetFaces();
            faces.insert(faces.end(), bodyFaces.begin(), bodyFaces.end());
        }
    }
    std::vector<SelectionIntentRule *> rules;
    auto *factory = proc::WorkPart()->ScRuleFactory();
    if (!faces.empty()) rules.push_back(factory->CreateRuleFaceDumb(faces));
    if (!edges.empty()) rules.push_back(factory->CreateRuleEdgeDumb(edges));
    if (!planes.empty()) rules.push_back(factory->CreateRuleFaceDatum(planes));
    collector->ReplaceRules(rules, false);
}

std::string FeatureResult(Feature *feature, const proc::Args &args) {
    proc::Require(feature != nullptr, "NX did not create a feature");
    proc::Name(feature->Tag(), args.s("name"));
    const auto bodies = feature->GetBodies();
    std::ostringstream result;
    result << "{\"feature\":" << feature->Tag() << ",\"bodies\":[";
    for (size_t i = 0; i < bodies.size(); ++i) {
        if (i) result << ',';
        result << "{\"tag\":" << bodies[i]->Tag()
               << ",\"solid\":" << (bodies[i]->IsSolidBody() ? "true" : "false") << '}';
    }
    result << "]}";
    return result.str();
}

int BooleanOperation(const char *text, char *msg, int len, Feature::BooleanType operation, const char *label) {
    return proc::Run(text, msg, len, label, true, [&]() {
        proc::Args args(text);
        const auto targets = Bodies(args.s("target"));
        proc::Require(targets.size() == 1, "Specify exactly one target body");
        const auto tools = Bodies(args.s("tools"));
        Disjoint(targets, tools);
        for (auto *body : targets) proc::Require(body->IsSolidBody(), "Boolean target must be a solid body");
        for (auto *body : tools) proc::Require(body->IsSolidBody(), "Boolean tools must be solid bodies");
        const double tolerance = Tolerance(args);
        proc::Require(tolerance <= 0.0100001,
                      "The UF boolean kernel uses a fixed 0.01mm tolerance. Set tolerance to 0.01.");
        const logical retainTarget = args.b("retain_target", false) ? TRUE : FALSE;
        const logical retainTool = args.b("retain_tools", false) ? TRUE : FALSE;
        tag_t current = targets.front()->Tag();
        tag_t lastFeature = NULL_TAG;
        tag_t resultBody = current;
        for (Body *toolBody : tools) {
            tag_t feature = NULL_TAG;
            int status = 0;
            if (operation == Feature::BooleanTypeUnite)
                status = UF_MODL_unite_bodies_with_retained_options(current, toolBody->Tag(), retainTarget, retainTool, &feature);
            else if (operation == Feature::BooleanTypeSubtract)
                status = UF_MODL_subtract_bodies_with_retained_options(current, toolBody->Tag(), retainTarget, retainTool, &feature);
            else
                status = UF_MODL_intersect_bodies_with_retained_options(current, toolBody->Tag(), retainTarget, retainTool, &feature);
            proc::Check(status);
            lastFeature = feature;
            resultBody = current;
            if (feature != NULL_TAG) {
                tag_t featureBody = NULL_TAG;
                if (UF_MODL_ask_feat_body(feature, &featureBody) == 0 && featureBody != NULL_TAG)
                    resultBody = featureBody;
            }
            current = resultBody;
        }
        proc::Require(lastFeature != NULL_TAG && resultBody != NULL_TAG, "NX boolean created no resultant body");
        proc::Name(lastFeature, args.s("name"));
        std::ostringstream result;
        result << "{\"feature\":" << lastFeature << ",\"bodies\":[{\"tag\":" << resultBody
               << ",\"solid\":true}],\"tolerance_mm\":0.01}";
        return result.str();
    });
}

ExtendSheetBuilder::SurfaceShape SurfaceShape(const proc::Args &args) {
    const auto value = args.s("surface_shape", "curvature");
    if (value == "curvature") return ExtendSheetBuilder::SurfaceShapeNaturalCurvature;
    if (value == "tangent") return ExtendSheetBuilder::SurfaceShapeNaturalTangent;
    proc::Require(value == "mirror", "surface_shape must be curvature, tangent or mirror");
    return ExtendSheetBuilder::SurfaceShapeMirrored;
}

ExtendSheetBuilder::BodyOutput OutputType(const proc::Args &args) {
    const auto value = args.s("output", "original");
    if (value == "original") return ExtendSheetBuilder::BodyOutputExtendOriginalSheet;
    if (value == "new_face") return ExtendSheetBuilder::BodyOutputExtendasNewFace;
    proc::Require(value == "new_sheet", "output must be original, new_face or new_sheet");
    return ExtendSheetBuilder::BodyOutputExtendasNewSheet;
}
}

extern "C" __declspec(dllexport) int ProcessBooleanUnite(const char *args, char *msg, int len) {
    return BooleanOperation(args, msg, len, NXOpen::Features::Feature::BooleanTypeUnite, "Process Boolean Unite");
}

extern "C" __declspec(dllexport) int ProcessBooleanSubtract(const char *args, char *msg, int len) {
    return BooleanOperation(args, msg, len, NXOpen::Features::Feature::BooleanTypeSubtract, "Process Boolean Subtract");
}

extern "C" __declspec(dllexport) int ProcessBooleanIntersect(const char *args, char *msg, int len) {
    return BooleanOperation(args, msg, len, NXOpen::Features::Feature::BooleanTypeIntersect, "Process Boolean Intersect");
}

extern "C" __declspec(dllexport) int ProcessSplitBody(const char *text, char *msg, int len) {
    return proc::Run(text, msg, len, "Process Split Body", true, [&]() {
        proc::Args args(text);
        const auto targets = Bodies(args.s("targets"));
        proc::Require(!targets.empty(), "targets requires at least one body");
        const bool hasTools = !args.s("tools").empty();
        const bool hasPlane = !args.s("plane_origin").empty() || !args.s("plane_normal").empty();
        proc::Require(hasTools != hasPlane,
                      "Supply tools or plane_origin with plane_normal");
        tag_t cuttingBody = NULL_TAG;
        if (!args.s("tools").empty()) {
            const auto toolTags = proc::Tags(args.s("tools"));
            proc::Require(toolTags.size() == 1, "Specify exactly one sheet or plane tool");
            auto *toolObject = NXOpen::NXObjectManager::Get(toolTags.front());
            if (dynamic_cast<NXOpen::Body *>(toolObject) || dynamic_cast<NXOpen::Features::Feature *>(toolObject)) {
                const auto tools = Bodies(args.s("tools"), true);
                cuttingBody = tools.front()->Tag();
            } else {
                cuttingBody = toolTags.front();
            }
        } else {
            const auto origin = Triplet(args.s("plane_origin"), "plane_origin");
            const auto normal = Triplet(args.s("plane_normal"), "plane_normal");
            const double length = std::hypot(normal[0], std::hypot(normal[1], normal[2]));
            proc::Require(length > 1e-12, "plane_normal must be a nonzero vector");
            double xyz[3] = {origin[0], origin[1], origin[2]};
            double unit[3] = {normal[0] / length, normal[1] / length, normal[2] / length};
            proc::Check(UF_MODL_create_plane(xyz, unit, &cuttingBody));
        }
        std::vector<tag_t> bodyTags;
        bodyTags.reserve(targets.size());
        for (auto *body : targets) bodyTags.push_back(body->Tag());
        int count = 0;
        tag_t *splitBodies = nullptr;
        struct SplitBodiesOwner {
            tag_t *value;
            ~SplitBodiesOwner() { if (value) UF_free(value); }
        } splitBodiesOwner{nullptr};
        const bool retainTool = args.b("retain_tool", false);
        const int status = retainTool
            ? UF_MODL_split_body_retain_tool(static_cast<int>(bodyTags.size()), bodyTags.data(), cuttingBody, &count, &splitBodiesOwner.value)
            : UF_MODL_split_body(static_cast<int>(bodyTags.size()), bodyTags.data(), cuttingBody, &count, &splitBodiesOwner.value);
        proc::Check(status);
        proc::Require(count > 0 && splitBodiesOwner.value != nullptr, "NX did not create split bodies");
        std::ostringstream result;
        result << "{\"bodies\":[";
        for (int index = 0; index < count; ++index) {
            if (index) result << ',';
            const tag_t bodyTag = splitBodiesOwner.value[index];
            auto *body = dynamic_cast<NXOpen::Body *>(NXOpen::NXObjectManager::Get(bodyTag));
            proc::Require(body != nullptr, "NX returned a non-body split result");
            result << "{\"tag\":" << bodyTag << ",\"solid\":" << (body->IsSolidBody() ? "true" : "false") << '}';
            if (!args.s("name").empty()) proc::Name(bodyTag, args.s("name") + "_" + std::to_string(index + 1));
        }
        result << "],\"count\":" << count << ",\"tool\":" << cuttingBody << '}';
        return result.str();
    });
}

extern "C" __declspec(dllexport) int ProcessTrimBody(const char *text, char *msg, int len) {
    return proc::Run(text, msg, len, "Process Trim Body", true, [&]() {
        proc::Args args(text);
        auto *part = proc::WorkPart();
        const auto targets = Bodies(args.s("targets"));
        const bool explicitPlane = !args.s("plane_origin").empty() || !args.s("plane_normal").empty();
        proc::Require(explicitPlane != !args.s("tools").empty(), "Supply tools or plane_origin with plane_normal");
        BuilderPtr<TrimBody2Builder> builder(part->Features()->CreateTrimBody2Builder(nullptr));
        auto *targetCollector = part->ScCollectors()->CreateCollector();
        BodyRules(targetCollector, targets);
        builder->SetTargetBodyCollector(targetCollector);
        builder->SetTolerance(Tolerance(args));
        auto *tool = builder->BooleanTool();
        tool->SetReverseDirection(args.b("reverse", false));
        if (explicitPlane) {
            const auto origin = PointValue(args.s("plane_origin"), "plane_origin");
            const auto normal = Vector(args.s("plane_normal"), "plane_normal");
            tool->SetToolOption(GeometricUtilities::BooleanToolBuilder::BooleanToolTypeNewPlane);
            tool->FacePlaneTool()->SetToolPlane(part->Planes()->CreatePlane(origin, normal, SmartObject::UpdateOptionWithinModeling));
        } else {
            tool->SetToolOption(GeometricUtilities::BooleanToolBuilder::BooleanToolTypeFaceOrPlane);
            FaceEdgeRules(tool->FacePlaneTool()->ToolFaces()->FaceCollector(), args.s("tools"), true, false, true);
        }
        return FeatureResult(builder->CommitFeature(), args);
    });
}

extern "C" __declspec(dllexport) int ProcessTrimSheet(const char *text, char *msg, int len) {
    return proc::Run(text, msg, len, "Process Trim Sheet", true, [&]() {
        proc::Args args(text);
        auto *part = proc::WorkPart();
        const auto targets = Bodies(args.s("sheet"), true);
        proc::Require(targets.size() == 1, "Specify one sheet and one region point");
        const auto boundaries = proc::Tags(args.s("boundaries"));
        proc::Require(!boundaries.empty(), "boundaries requires curves, edges, faces or planes");
        const auto point = PointValue(args.s("region_point"), "region_point");
        BuilderPtr<TrimSheetBuilder> builder(part->Features()->CreateTrimsheetBuilder(nullptr));
        builder->TargetBodies()->Add(targets.front());
        const double tolerance = Tolerance(args);
        std::vector<Curve *> curves;
        std::vector<Edge *> edges;
        NXObject *sectionSeed = nullptr;
        for (auto boundary : boundaries) {
            auto *object = NXObjectManager::Get(boundary);
            if (auto *curve = dynamic_cast<Curve *>(object)) {
                curves.push_back(curve);
                if (!sectionSeed) sectionSeed = curve;
            } else if (auto *edge = dynamic_cast<Edge *>(object)) {
                edges.push_back(edge);
                if (!sectionSeed) sectionSeed = edge;
            } else {
                proc::Require(dynamic_cast<Face *>(object) || dynamic_cast<DatumPlane *>(object) ||
                              dynamic_cast<Plane *>(object),
                              "Trim boundaries must be curves, edges, faces or planes");
                builder->BoundaryObjects()->Add(object);
            }
        }
        if (sectionSeed) {
            auto *section = part->Sections()->CreateSection(tolerance, tolerance, 0.5);
            section->SetAllowedEntityTypes(Section::AllowTypesOnlyCurves);
            section->AllowSelfIntersection(false);
            std::vector<SelectionIntentRule *> rules;
            if (!curves.empty()) rules.push_back(part->ScRuleFactory()->CreateRuleCurveDumb(curves));
            if (!edges.empty()) rules.push_back(part->ScRuleFactory()->CreateRuleEdgeDumb(edges));
            section->AddToSection(rules, sectionSeed, nullptr, nullptr, point, Section::ModeCreate, false);
            builder->BoundaryObjects()->Add(section);
        }
        builder->SetTolerance(tolerance);
        builder->SetKeepDiscardMethod(args.b("keep_region", true) ? TrimSheetBuilder::KeepDiscardOptionKeep : TrimSheetBuilder::KeepDiscardOptionDiscard);
        builder->SetApplyToCopyOfSheets(args.b("copy_original", false));
        builder->SetExtendBoundaryObject(args.b("extend_boundary", true));
        builder->SetAllowTargetEdgesAsToolObjects(args.b("allow_target_edges", false));
        builder->SetImprintBothSide(args.b("imprint_both_sides", true));
        builder->SetOutputExactGeometry(args.b("exact_geometry", true));
        auto *projection = builder->ProjectionDirection();
        const auto method = args.s("projection", "face_normal");
        if (method == "vector") {
            auto *direction = part->Directions()->CreateDirection(Point3d(0, 0, 0), Vector(args.s("direction"), "direction"), SmartObject::UpdateOptionWithinModeling);
            projection->SetProjectDirectionMethod(GeometricUtilities::ProjectionOptions::DirectionTypeVector);
            projection->SetProjectVector(direction);
        } else {
            proc::Require(method == "face_normal" || method == "curve_normal", "projection must be face_normal, curve_normal or vector");
            projection->SetProjectDirectionMethod(method == "face_normal" ? GeometricUtilities::ProjectionOptions::DirectionTypeFaceNormal : GeometricUtilities::ProjectionOptions::DirectionTypeCrvPlaneNormal);
        }
        auto *regionPoint = part->Points()->CreatePoint(point);
        builder->Regions()->Append(part->CreateRegionPoint(regionPoint, targets.front()));
        return FeatureResult(builder->CommitFeature(), args);
    });
}

extern "C" __declspec(dllexport) int ProcessTrimExtend(const char *text, char *msg, int len) {
    return proc::Run(text, msg, len, "Process Trim and Extend", true, [&]() {
        proc::Args args(text);
        auto *collection = proc::WorkPart()->Features()->TrimFeatureCollection();
        const auto operation = args.s("operation", "until");
        proc::Require(operation == "until" || operation == "corner", "operation must be until or corner");
        BuilderPtr<TrimAndExtendBuilder> builder(collection->CreateTrimAndExtendBuilder(nullptr));
        builder->SetOperation(operation == "corner" ? TrimAndExtendBuilder::OperationTypeMakeCorner : TrimAndExtendBuilder::OperationTypeUntilSelected);
        FaceEdgeRules(builder->TargetSelection(), args.s("targets"), true, true);
        FaceEdgeRules(builder->ToolSelection(), args.s("tools"), true, true);
        builder->SetReverseTarget(args.b("reverse_target", false));
        builder->SetReverseTool(args.b("reverse_tool", false));
        builder->SetArrowSideOption(args.b("retain_arrow_side", true) ? TrimAndExtendBuilder::ArrowSideTypeRetain : TrimAndExtendBuilder::ArrowSideTypeDelete);
        builder->SetCopyOriginalOption(args.b("copy_original", false));
        builder->SetCombineOption(args.b("combine", true));
        builder->SetSurfaceShapeOption(SurfaceShape(args));
        builder->SetBodyOutputOption(OutputType(args));
        builder->SetDistanceTolerance(Tolerance(args));
        return FeatureResult(builder->CommitFeature(), args);
    });
}

extern "C" __declspec(dllexport) int ProcessExtendSheet(const char *text, char *msg, int len) {
    return proc::Run(text, msg, len, "Process Extend Sheet", true, [&]() {
        proc::Args args(text);
        auto *collection = proc::WorkPart()->Features()->TrimFeatureCollection();
        const auto limit = args.s("limit", "distance");
        proc::Require(limit == "distance" || limit == "selected", "limit must be distance or selected");
        const auto sideShape = args.s("side_shape", "automatic");
        proc::Require(sideShape == "automatic" || sideShape == "tangent" || sideShape == "orthogonal", "side_shape must be automatic, tangent or orthogonal");
        BuilderPtr<ExtendSheetBuilder> builder(collection->CreateExtendSheetBuilder(nullptr));
        FaceEdgeRules(builder->TargetBoundaryEdges(), args.s("edges"), false, true);
        if (limit == "selected") {
            builder->SetLimitMethod(ExtendSheetBuilder::LimitUntilSelected);
            FaceEdgeRules(builder->LimitTools(), args.s("limit_tools"), true, false, true);
        } else {
            const double distance = args.d("distance", 5);
            proc::Require(distance > 0, "distance must be positive");
            builder->SetLimitMethod(ExtendSheetBuilder::LimitOffset);
            builder->Offset()->SetRightHandSide(std::to_string(distance));
        }
        builder->SetSurfaceShapeOption(SurfaceShape(args));
        builder->SetSideEdgeShapeOption(sideShape == "automatic" ? ExtendSheetBuilder::SideEdgeShapeAutomatic : sideShape == "tangent" ? ExtendSheetBuilder::SideEdgeShapeTangent : ExtendSheetBuilder::SideEdgeShapeOrthogonal);
        builder->SetBodyOutputOption(OutputType(args));
        builder->SetCopyOriginal(args.b("copy_original", false));
        builder->SetDistanceTolerance(Tolerance(args));
        if (args.b("reverse", false)) builder->ReverseExtensionSide();
        return FeatureResult(builder->CommitFeature(), args);
    });
}

extern "C" __declspec(dllexport) int ProcessSew(const char *text, char *msg, int len) {
    return proc::Run(text, msg, len, "Process Sew Sheets", true, [&]() {
        proc::Args args(text);
        const auto targets = Bodies(args.s("targets"), true);
        const auto tools = Bodies(args.s("tools"), true);
        Disjoint(targets, tools);
        const auto preference = args.s("preference", "solid");
        proc::Require(preference == "solid" || preference == "sheet", "preference must be solid or sheet");
        BuilderPtr<SewBuilder> builder(proc::WorkPart()->Features()->CreateSewBuilder(nullptr));
        builder->SetType(SewBuilder::TypesSheet);
        BodyRules(builder->TargetBodiesCollector(), targets);
        BodyRules(builder->ToolBodiesCollector(), tools);
        builder->SetKeepTarget(args.b("retain_targets", false));
        builder->SetKeepTool(args.b("retain_tools", false));
        builder->SetTolerance(Tolerance(args));
        builder->SetBodyPreference(preference == "solid" ? SewBuilder::BodyPreferenceTypesSolid : SewBuilder::BodyPreferenceTypesSheet);
        builder->SetOutputMultipleSheets(args.b("multiple_sheets", false));
        builder->SetOptimizeFaces(args.b("optimize_faces", false));
        builder->SetCheckTangency(args.b("check_tangency", false));
        auto *feature = builder->CommitFeature();
        std::string result = FeatureResult(feature, args);
        const auto unsewn = builder->GetUnsewnBodies();
        result.pop_back();
        result += ",\"unsewn\":[";
        for (size_t i = 0; i < unsewn.size(); ++i) {
            if (i) result += ',';
            result += std::to_string(unsewn[i]->Tag());
        }
        return result + "]}";
    });
}

extern "C" __declspec(dllexport) int ProcessFourPointSurface(const char *text, char *msg, int len) {
    return proc::Run(text, msg, len, "Process Four Point Surface", true, [&]() {
        proc::Args args(text);
        const auto pointTags = proc::Tags(args.s("points"));
        proc::Require(pointTags.size() == 4, "points must contain exactly four point tags or names");
        std::vector<Point3d> coordinates;
        for (tag_t tag : pointTags) {
            auto *point = dynamic_cast<Point *>(NXObjectManager::Get(tag));
            proc::Require(point != nullptr, "Four-point surface inputs must be point objects");
            coordinates.push_back(point->Coordinates());
        }
        auto *part = proc::WorkPart();
        BuilderPtr<FourPointSurfaceBuilder> builder(part->Bodies()->CreateFourPointSurfaceBuilder());
        proc::Require(builder != nullptr, "Cannot create four-point surface builder");
        // NX consumes the builder's points on commit. Keep the caller's points reusable.
        builder->SetPoint1(part->Points()->CreatePoint(coordinates[0]));
        builder->SetPoint2(part->Points()->CreatePoint(coordinates[1]));
        builder->SetPoint3(part->Points()->CreatePoint(coordinates[2]));
        builder->SetPoint4(part->Points()->CreatePoint(coordinates[3]));
        auto *object = builder->Commit();
        if (!object) {
            const auto committed = builder->GetCommittedObjects();
            if (!committed.empty()) object = committed.front();
        }
        return BodyObjectResult(object, args);
    });
}

extern "C" __declspec(dllexport) int ProcessStyledSweep(const char *text, char *msg, int len) {
    return proc::Run(text, msg, len, "Process Styled Sweep", true, [&]() {
        proc::Args args(text);
        const auto sectionCurves = Curves(args.s("section"), 1, "section");
        const auto guideCurves = Curves(args.s("guide"), 1, "guide");
        proc::Require(sectionCurves.size() == 1 && guideCurves.size() == 1,
                      "styled sweep accepts one section curve and one guide curve");
        proc::Require(sectionCurves.front()->Tag() != guideCurves.front()->Tag(),
                      "section and guide must be different curves");
        const auto orientation = args.s("orientation", "keep_angle");
        const auto transition = args.s("transition", "blend");
        proc::Require(orientation == "translate" || orientation == "keep_angle" ||
                      orientation == "make_normal" || orientation == "user_defined" ||
                      orientation == "arc_length", "invalid section orientation");
        proc::Require(transition == "linear" || transition == "cubic" || transition == "blend",
                      "transition must be linear, cubic or blend");

        const auto preference = args.s("body_preference", "sheet");
        proc::Require(preference == "sheet" || preference == "solid",
                      "body_preference must be sheet or solid");
        const bool solid = preference == "solid";
        const double tolerance = Tolerance(args);
        if (solid) {
            int periodicity = UF_MODL_OPEN_CURVE;
            proc::Check(UF_MODL_ask_curve_periodicity(sectionCurves.front()->Tag(), &periodicity));
            proc::Require(periodicity != UF_MODL_OPEN_CURVE, "A solid sweep needs a closed section curve");
        }
        // NX 2512 requires an initialized empty spine even for a one-guide sweep.
        UF_STRING_t guide{};
        UF_STRING_t section{};
        UF_STRING_t spine{};
        UF_MODL_init_string_list(&guide);
        UF_MODL_init_string_list(&section);
        UF_MODL_init_string_list(&spine);
        UF_MODL_create_string_list(1, 1, &guide);
        UF_MODL_create_string_list(1, 1, &section);
        guide.string[0] = section.string[0] = 1;
        guide.dir[0] = section.dir[0] = UF_MODL_CURVE_START_FROM_BEGIN;
        guide.id[0] = guideCurves.front()->Tag();
        section.id[0] = sectionCurves.front()->Tag();
        UF_METHOD_t orient{};
        UF_METHOD_t scaling{};
        // With a single section UF uses fixed orientation. Interpolation is
        // only active for multi-section sweeps, which this entry does not take.
        orient.method = 4;
        scaling.method = 1;
        scaling.value[0] = 1.0;
        int alignment = orientation == "arc_length" ? 2 : 1;
        int interpolation = transition == "linear" ? 1 : 2;
        int bodyType = solid ? 1 : 0;
        double tol[3] = {tolerance, 0.001, tolerance};
        tag_t sweepTag = NULL_TAG;
        const int status = UF_MODL_create_sweep(&guide, &section, &spine, &orient, &scaling,
                                                &alignment, &interpolation, &bodyType,
                                                UF_NULLSIGN, tol, &sweepTag);
        UF_MODL_free_string_list(&guide);
        UF_MODL_free_string_list(&section);
        UF_MODL_free_string_list(&spine);
        proc::Check(status);
        proc::Require(sweepTag != NULL_TAG, "NX did not create the sweep body");
        proc::Check(UF_MODL_update());
        auto *object = dynamic_cast<NXObject *>(NXObjectManager::Get(sweepTag));
        return BodyObjectResult(object, args, solid);
    });
}

extern "C" __declspec(dllexport) int ProcessStudioSurface(const char *text, char *msg, int len) {
    return proc::Run(text, msg, len, "Process Studio Surface", true, [&]() {
        proc::Args args(text);
        auto *part = proc::WorkPart();
        const auto sectionCurves = Curves(args.s("sections"), 2, "sections");
        const auto guideCurves = args.s("guides").empty()
            ? std::vector<Curve *>{} : Curves(args.s("guides"), 1, "guides");
        Disjoint(sectionCurves, guideCurves, "Sections and guides must be different curves");
        BuilderPtr<StudioSurfaceBuilder1> builder(
            part->Features()->FreeformSurfaceCollection()->CreateStudioSurfaceBuilder1(nullptr));
        proc::Require(builder != nullptr, "Cannot create studio surface builder");
        builder->SectionList()->Append(CurveSections(part, sectionCurves));
        if (!guideCurves.empty()) builder->GuideList()->Append(CurveSections(part, guideCurves));
        const auto transition = args.s("transition", "normal_to_end_sections");
        proc::Require(transition == "normal_to_end_sections" || transition == "normal_to_all_sections" ||
                      transition == "cubic" || transition == "linear_and_blend" ||
                      transition == "no_end_constraint", "invalid studio surface transition");
        builder->SetTransition(
            transition == "normal_to_end_sections" ? StudioSurfaceBuilder1::TransitionOptionsNormalToEndSections :
            transition == "normal_to_all_sections" ? StudioSurfaceBuilder1::TransitionOptionsNormalToAllSections :
            transition == "cubic" ? StudioSurfaceBuilder1::TransitionOptionsCubic :
            transition == "linear_and_blend" ? StudioSurfaceBuilder1::TransitionOptionsLinearAndBlend :
            StudioSurfaceBuilder1::TransitionOptionsNoEndConstraint);
        const double positionTolerance = args.d("position_tolerance", 0.01);
        proc::Require(positionTolerance > 0, "position_tolerance must be positive");
        builder->SetPositionTolerance(positionTolerance);
        return FeatureResult(builder->CommitFeature(), args);
    });
}

extern "C" __declspec(dllexport) int ProcessCurveMesh(const char *text, char *msg, int len) {
    return proc::Run(text, msg, len, "Process Curve Mesh Surface", true, [&]() {
        proc::Args args(text);
        auto *part = proc::WorkPart();
        const auto primaryCurves = Curves(args.s("primary"), 2, "primary");
        const auto crossCurves = Curves(args.s("cross"), 2, "cross");
        Disjoint(primaryCurves, crossCurves, "Primary and cross curves must be different");
        BuilderPtr<ThroughCurveMeshBuilder> builder(
            part->Features()->CreateThroughCurveMeshBuilder(nullptr));
        proc::Require(builder != nullptr, "Cannot create curve mesh builder");
        builder->PrimaryCurvesList()->Append(CurveSections(part, primaryCurves));
        builder->CrossCurvesList()->Append(CurveSections(part, crossCurves));
        const auto construction = args.s("construction", "normal");
        proc::Require(construction == "normal" || construction == "simple" || construction == "spline_points",
                      "construction must be normal, simple or spline_points");
        builder->SetConstruction(
            construction == "simple" ? ThroughCurveMeshBuilder::ConstructionMethodSimple :
            construction == "spline_points" ? ThroughCurveMeshBuilder::ConstructionMethodSplinePoints :
            ThroughCurveMeshBuilder::ConstructionMethodNormal);
        const auto bodyPreference = args.s("body_preference", "sheet");
        proc::Require(bodyPreference == "sheet" || bodyPreference == "solid",
                      "body_preference must be sheet or solid");
        builder->SetBodyPreference(bodyPreference == "solid"
            ? ThroughCurveMeshBuilder::BodyPreferenceTypesSolid
            : ThroughCurveMeshBuilder::BodyPreferenceTypesSheet);
        const double tolerance = args.d("intersection_tolerance", 0.01);
        proc::Require(tolerance > 0, "intersection_tolerance must be positive");
        builder->SetIntersectionTolerance(tolerance);
        return FeatureResult(builder->CommitFeature(), args);
    });
}

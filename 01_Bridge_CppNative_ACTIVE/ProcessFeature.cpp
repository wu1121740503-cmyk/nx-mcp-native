#include "ProcessCommon.h"
#include <NXOpen/Axis.hxx>
#include <NXOpen/AxisCollection.hxx>
#include <NXOpen/CartesianCoordinateSystem.hxx>
#include <NXOpen/Curve.hxx>
#include <NXOpen/CurveDumbRule.hxx>
#include <NXOpen/Face.hxx>
#include <NXOpen/InfiniteLine.hxx>
#include <NXOpen/IBaseCurve.hxx>
#include <NXOpen/Sketch.hxx>
#include <NXOpen/Direction.hxx>
#include <NXOpen/DirectionCollection.hxx>
#include <NXOpen/Features_FeatureCollection.hxx>
#include <NXOpen/Features_Feature.hxx>
#include <NXOpen/Features_MirrorFeatureBuilder.hxx>
#include <NXOpen/Plane.hxx>
#include <NXOpen/PlaneCollection.hxx>
#include <NXOpen/SelectISurface.hxx>
#include <NXOpen/Features_SelectFeatureList.hxx>
#include <NXOpen/Features_RemoveParametersBuilder.hxx>
#include <NXOpen/Features_ScaleBuilder.hxx>
#include <NXOpen/Point.hxx>
#include <NXOpen/PointCollection.hxx>
#include <NXOpen/WCS.hxx>
#include <NXOpen/SelectBodyList.hxx>
#include <NXOpen/Features_RevolveBuilder.hxx>
#include <NXOpen/GeometricUtilities_BooleanOperation.hxx>
#include <NXOpen/GeometricUtilities_Limits.hxx>
#include <NXOpen/GeometricUtilities_Extend.hxx>
#include <NXOpen/ScRuleFactory.hxx>
#include <NXOpen/SelectNXObjectList.hxx>
#include <NXOpen/Section.hxx>
#include <NXOpen/SectionCollection.hxx>
#include <uf_modl.h>
#include <uf_modl_sweep.h>

namespace {
using namespace NXOpen;
using namespace NXOpen::Features;

std::vector<Curve *> Curves(const proc::Args &args) {
    std::vector<tag_t> tags = proc::Tags(args.s("curves"));
    if (tags.empty() && !args.s("sketch").empty()) tags.push_back(proc::Resolve(args.s("sketch")));
    proc::Require(!tags.empty(), "curves or sketch is required");
    std::vector<Curve *> curves;
    for (tag_t tag : tags) {
        auto *object = NXObjectManager::Get(tag);
        if (auto *sketch = dynamic_cast<Sketch *>(object)) {
            for (NXObject *geometry : sketch->GetAllGeometry()) {
                auto *curve = dynamic_cast<Curve *>(geometry);
                if (curve && sketch->IsSketchGeometry(curve) && dynamic_cast<InfiniteLine *>(curve) == nullptr)
                    curves.push_back(curve);
            }
        } else {
            auto *curve = dynamic_cast<Curve *>(object);
            proc::Require(curve != nullptr, "curves must be NX curves or one sketch tag");
            curves.push_back(curve);
        }
    }
    proc::Require(!curves.empty(), "No curves were supplied");
    return curves;
}

Section *CurveSection(Part *part, const std::vector<Curve *> &curves, double tol) {
    auto *section = part->Sections()->CreateSection(tol, tol, 0.5);
    proc::Require(section != nullptr, "Cannot create section");
    auto *rule = part->ScRuleFactory()->CreateRuleCurveDumb(curves);
    proc::Require(rule != nullptr, "Cannot create curve rule");
    std::vector<SelectionIntentRule *> rules(1, rule);
    section->AllowSelfIntersection(false);
    section->AddToSection(rules, curves.front(), nullptr, nullptr, Point3d(0, 0, 0), Section::ModeCreate, true);
    return section;
}

std::string Result(Feature *feature, const proc::Args &args) {
    proc::Require(feature != nullptr, "NX did not create a feature");
    proc::Name(feature->Tag(), args.s("name"));
    std::ostringstream out;
    out << "{\"feature\":" << feature->Tag() << ",\"bodies\":[";
    const auto bodies = feature->GetBodies();
    for (size_t i = 0; i < bodies.size(); ++i) {
        if (i) out << ',';
        out << "{\"tag\":" << bodies[i]->Tag() << ",\"solid\":" << (bodies[i]->IsSolidBody() ? "true" : "false") << '}';
    }
    out << "]}";
    return out.str();
}

struct DestroyBuilder {
    template <typename BuilderType> void operator()(BuilderType *builder) const {
        if (builder) builder->Destroy();
    }
};

template <typename BuilderType>
using BuilderPtr = std::unique_ptr<BuilderType, DestroyBuilder>;

Vector3d VectorDirection(const proc::Args &args, const char *prefix) {
    Vector3d value(args.d((std::string(prefix) + "x").c_str(), 0),
                   args.d((std::string(prefix) + "y").c_str(), 0),
                   args.d((std::string(prefix) + "z").c_str(), 1));
    proc::Require(value.X * value.X + value.Y * value.Y + value.Z * value.Z > 1e-18,
                  std::string(prefix) + " cannot be zero");
    return value;
}
}

extern "C" __declspec(dllexport) int ProcessRevolve(const char *text, char *msg, int len) {
    return proc::Run(text, msg, len, "Process revolve", true, [&]() {
        proc::Args args(text);
        const auto curves = Curves(args);
        std::vector<tag_t> objects;
        objects.reserve(curves.size());
        for (Curve *curve : curves) objects.push_back(curve->Tag());
        const double start = args.d("start", 0), end = args.d("end", 360);
        proc::Require(end > start, "end must be greater than start");
        std::string startText = std::to_string(start), endText = std::to_string(end);
        char *limits[2] = {startText.data(), endText.data()};
        char offsetStart[] = "0", offsetEnd[] = "0";
        char *offsets[2] = {offsetStart, offsetEnd};
        double region[3] = {0, 0, 0};
        const Point3d origin(args.d("px", 0), args.d("py", 0), args.d("pz", 0));
        const Vector3d direction = VectorDirection(args, "dir");
        double axisPoint[3] = {origin.X, origin.Y, origin.Z};
        double axisDirection[3] = {direction.X, direction.Y, direction.Z};
        tag_t *features = nullptr;
        int featureCount = 0;
        const std::string operation = args.s("operation", "create");
        UF_FEATURE_SIGN sign = UF_NULLSIGN;
        tag_t target = NULL_TAG;
        if (operation == "unite") sign = UF_POSITIVE;
        else if (operation == "subtract") sign = UF_NEGATIVE;
        else if (operation == "intersect") sign = UF_UNSIGNED;
        else proc::Require(operation == "create", "operation must be create, unite, subtract, or intersect");
        if (sign != UF_NULLSIGN) target = proc::Body(args.tag("target"));
        int status = sign == UF_NULLSIGN
            ? UF_MODL_create_revolution(objects.data(), static_cast<int>(objects.size()), nullptr, limits, offsets,
                                        region, false, true, axisPoint, axisDirection, sign, &features, &featureCount)
            : UF_MODL_create_revolution1(objects.data(), static_cast<int>(objects.size()), nullptr, limits, offsets,
                                         region, false, true, axisPoint, axisDirection, sign, target, &features, &featureCount);
        proc::Check(status);
        proc::Require(features != nullptr && featureCount > 0, "NX did not create a revolve feature");
        tag_t featureTag = features[0];
        UF_free(features);
        auto *feature = dynamic_cast<Feature *>(NXObjectManager::Get(featureTag));
        proc::Require(feature != nullptr, "NX revolve output is not a feature");
        return Result(feature, args);
    }, false);
}

extern "C" __declspec(dllexport) int ProcessMirrorFeature(const char *text, char *msg, int len) {
    return proc::Run(text, msg, len, "Process mirror feature", true, [&]() {
        proc::Args args(text);
        const auto features = proc::Tags(args.s("features"));
        proc::Require(!features.empty(), "features is required");
        std::vector<Feature *> source;
        for (tag_t tag : features) {
            auto *feature = dynamic_cast<Feature *>(NXObjectManager::Get(tag));
            proc::Require(feature != nullptr, "features must identify NX features");
            source.push_back(feature);
        }
        auto *part = proc::WorkPart();
        const Point3d origin(args.d("px", 0), args.d("py", 0), args.d("pz", 0));
        const Vector3d normal = VectorDirection(args, "n");
        auto *plane = part->Planes()->CreatePlane(origin, normal, SmartObject::UpdateOptionWithinModeling);
        proc::Require(plane != nullptr, "Cannot create mirror plane");
        BuilderPtr<MirrorFeatureBuilder> builder(part->Features()->CreateMirrorFeatureBuilder(nullptr));
        proc::Require(builder != nullptr, "Cannot create MirrorFeatureBuilder");
        builder->SetPlaneOption(MirrorFeatureBuilder::PlaneOptionsNew);
        builder->SetPlaneConstructor(plane);
        proc::Require(builder->FeatureSet()->Add(source), "Cannot add features to mirror set");
        Feature *mirror = builder->CommitFeature();
        proc::Require(mirror != nullptr, "NX did not create mirror feature");
        proc::Name(mirror->Tag(), args.s("name"));
        return std::string("{\"feature\":") + std::to_string(mirror->Tag()) + ",\"plane\":" +
               std::to_string(plane->Tag()) + "}";
    });
}

extern "C" __declspec(dllexport) int ProcessRemoveParameters(const char *text, char *msg, int len) {
    return proc::Run(text, msg, len, "Process remove parameters", true, [&]() {
        proc::Args args(text);
        const auto tags = proc::Tags(args.s("objects"));
        proc::Require(!tags.empty(), "objects is required");
        std::vector<NXObject *> objects;
        for (tag_t tag : tags) {
            NXObject *object = dynamic_cast<NXObject *>(NXObjectManager::Get(tag));
            proc::Require(object != nullptr, "objects must resolve to NX objects");
            if (dynamic_cast<Feature *>(object))
                object = dynamic_cast<NXObject *>(NXObjectManager::Get(proc::Body(tag)));
            else if (auto *face = dynamic_cast<Face *>(object))
                object = face->GetBody();
            proc::Require(dynamic_cast<Body *>(object) || dynamic_cast<Curve *>(object) || dynamic_cast<Point *>(object),
                          "objects must be bodies/features, faces, curves or points");
            if (std::find(objects.begin(), objects.end(), object) == objects.end()) objects.push_back(object);
        }
        BuilderPtr<RemoveParametersBuilder> builder(proc::WorkPart()->Features()->CreateRemoveParametersBuilder());
        proc::Require(builder != nullptr, "Cannot create RemoveParametersBuilder");
        builder->Objects()->Add(objects);
        NXObject *feature = builder->Commit();
        std::ostringstream out;
        out << "{\"removed\":" << objects.size() << ",\"objects\":[";
        for (size_t index = 0; index < objects.size(); ++index) {
            if (index) out << ',';
            out << objects[index]->Tag();
        }
        out << ']';
        if (feature) out << ",\"feature\":" << feature->Tag();
        out << '}';
        return out.str();
    });
}

extern "C" __declspec(dllexport) int ProcessScaleBody(const char *text, char *msg, int len) {
    return proc::Run(text, msg, len, "Process scale body", true, [&]() {
        proc::Args args(text);
        auto *part = proc::WorkPart();
        auto *body = dynamic_cast<Body *>(NXObjectManager::Get(proc::Body(args.tag("body"))));
        proc::Require(body != nullptr, "body must resolve to a body");
        const auto type = args.s("type", "uniform");
        proc::Require(type == "uniform" || type == "axisymmetric" || type == "general",
                      "type must be uniform, axisymmetric or general");
        const double factor = args.d("factor", 1.0);
        proc::Require(factor > 0 && std::isfinite(factor), "factor must be positive");
        const Point3d origin(args.d("point_x", 0), args.d("point_y", 0), args.d("point_z", 0));
        BuilderPtr<ScaleBuilder> builder(part->Features()->CreateScaleBuilder(nullptr));
        proc::Require(builder != nullptr, "cannot create ScaleBuilder");
        builder->BodyToScale()->Add(body);
        builder->SetPoint(part->Points()->CreatePoint(origin));
        if (type == "uniform") {
            builder->SetType(ScaleBuilder::TypesUniform);
            builder->UniformFactor()->SetRightHandSide(std::to_string(factor));
        } else if (type == "axisymmetric") {
            builder->SetType(ScaleBuilder::TypesAxisymmetric);
            Vector3d axis(args.d("axis_x", 0), args.d("axis_y", 0), args.d("axis_z", 1));
            double axisLength = std::hypot(axis.X, std::hypot(axis.Y, axis.Z));
            proc::Require(axisLength > 1e-12 && std::isfinite(axisLength),
                          "axis direction cannot be zero");
            axis = Vector3d(axis.X / axisLength, axis.Y / axisLength, axis.Z / axisLength);
            builder->SetVector(part->Directions()->CreateDirection(origin, axis, SmartObject::UpdateOptionWithinModeling));
            builder->ScaleAlongAxis()->SetRightHandSide(std::to_string(args.d("axis_factor", factor)));
            builder->ScaleOtherDirection()->SetRightHandSide(std::to_string(args.d("other_factor", factor)));
        } else {
            builder->SetType(ScaleBuilder::TypesGeneral);
            builder->SetCsys(static_cast<CoordinateSystem *>(part->WCS()->CoordinateSystem()));
            for (const char *key : {"x_factor", "y_factor", "z_factor"})
                proc::Require(args.d(key, factor) > 0 && std::isfinite(args.d(key, factor)),
                              std::string(key) + " must be positive");
            builder->ScaleXdirection()->SetRightHandSide(std::to_string(args.d("x_factor", factor)));
            builder->ScaleYdirection()->SetRightHandSide(std::to_string(args.d("y_factor", factor)));
            builder->ScaleZdirection()->SetRightHandSide(std::to_string(args.d("z_factor", factor)));
        }
        return Result(builder->CommitFeature(), args);
    });
}

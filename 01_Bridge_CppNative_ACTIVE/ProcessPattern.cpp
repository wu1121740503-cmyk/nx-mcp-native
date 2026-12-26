#include "ProcessCommon.h"

#include "ProcessGeometry.h"

#include <NXOpen/CurveDumbRule.hxx>

#include <NXOpen/GeometricUtilities_GeneralPattern.hxx>

#include <NXOpen/Section.hxx>

#include <NXOpen/Axis.hxx>

#include <NXOpen/AxisCollection.hxx>

#include <NXOpen/DatumPlane.hxx>

#include <NXOpen/Features_DatumPlaneBuilder.hxx>

#include <NXOpen/Features_DatumPlaneFeature.hxx>

#include <NXOpen/Direction.hxx>

#include <NXOpen/DirectionCollection.hxx>

#include <NXOpen/Expression.hxx>

#include <NXOpen/Features_FeatureCollection.hxx>

#include <NXOpen/Features_Feature.hxx>

#include <NXOpen/Features_PatternFeature.hxx>

#include <NXOpen/Features_MirrorBodyBuilder.hxx>

#include <NXOpen/Features_PatternBodyBuilder.hxx>

#include <NXOpen/Features_PatternFeatureBuilder.hxx>

#include <NXOpen/Features_SelectFeatureList.hxx>

#include <NXOpen/GeometricUtilities_AngularPatternSpacing.hxx>

#include <NXOpen/GeometricUtilities_CircularPattern.hxx>

#include <NXOpen/GeometricUtilities_DistancePatternSpacing.hxx>

#include <NXOpen/GeometricUtilities_PatternDefinition.hxx>

#include <NXOpen/GeometricUtilities_PatternSpacing.hxx>

#include <NXOpen/GeometricUtilities_RectangularPattern.hxx>

#include <NXOpen/Point.hxx>

#include <NXOpen/PointCollection.hxx>

#include <NXOpen/SelectBody.hxx>

#include <NXOpen/SelectBodyList.hxx>

#include <NXOpen/SelectDatumPlane.hxx>

#include <uf_modl.h>

#include <NXOpen/ScCollector.hxx>

#include <NXOpen/ScRuleFactory.hxx>

#include <NXOpen/SelectionIntentRule.hxx>

#include <NXOpen/BodyDumbRule.hxx>



namespace {

using namespace NXOpen;

using namespace NXOpen::Features;

using namespace NXOpen::GeometricUtilities;



template <typename Builder>

struct DestroyBuilder {

    void operator()(Builder *builder) const {

        if (builder) builder->Destroy();

    }

};



template <typename Builder>

std::unique_ptr<Builder, DestroyBuilder<Builder>> OwnBuilder(Builder *builder) {

    proc::Require(builder != nullptr, "NX could not create the requested builder");

    return std::unique_ptr<Builder, DestroyBuilder<Builder>>(builder);

}





Vector3d Direction(const proc::Args &args, const char *xKey, const char *yKey, const char *zKey,

                   double defaultX, double defaultY, double defaultZ, const char *label) {

    Vector3d direction(args.d(xKey, defaultX), args.d(yKey, defaultY), args.d(zKey, defaultZ));

    const double length = std::hypot(direction.X, std::hypot(direction.Y, direction.Z));

    proc::Require(length > 1e-12, std::string(label) + " direction cannot be zero");

    return Vector3d(direction.X / length, direction.Y / length, direction.Z / length);

}



int CopyCount(const proc::Args &args, const char *key, int fallback) {

    const int count = args.i(key, fallback);

    proc::Require(count >= 1 && count <= 1000, std::string(key) + " must be between 1 and 1000");

    return count;

}



void SetRectangularDefinition(PatternDefinition *definition, Part *part, const proc::Args &args) {

    const int countX = CopyCount(args, "count_x", 2);

    const int countY = CopyCount(args, "count_y", 1);

    proc::Require(countX * countY <= 10000, "A pattern cannot contain more than 10000 instances");

    const double pitchX = args.d("pitch_x", 10);

    const double pitchY = args.d("pitch_y", 10);

    proc::Require(pitchX > 0 && pitchY > 0, "Pattern pitch must be positive");



    const Point3d origin(args.d("origin_x", 0), args.d("origin_y", 0), args.d("origin_z", 0));

    Vector3d xDirection = Direction(args, "x_dir_x", "x_dir_y", "x_dir_z", 1, 0, 0, "X");

    Vector3d yDirection = Direction(args, "y_dir_x", "y_dir_y", "y_dir_z", 0, 1, 0, "Y");

    const double dot = xDirection.X * yDirection.X + xDirection.Y * yDirection.Y + xDirection.Z * yDirection.Z;

    proc::Require(std::abs(std::abs(dot) - 1.0) > 1e-8, "Pattern X and Y directions must not be parallel");



    definition->SetPatternType(PatternDefinition::PatternEnumLinear);

    auto *rectangular = definition->RectangularDefinition();

    proc::Require(rectangular != nullptr, "NX rectangular pattern definition is unavailable");

    rectangular->SetXDirection(part->Directions()->CreateDirection(origin, xDirection, SmartObject::UpdateOptionWithinModeling));

    rectangular->SetYDirection(part->Directions()->CreateDirection(origin, yDirection, SmartObject::UpdateOptionWithinModeling));



    auto *xSpacing = rectangular->XSpacing();

    auto *ySpacing = rectangular->YSpacing();

    proc::Require(xSpacing && ySpacing && xSpacing->NCopies() && ySpacing->NCopies() &&

                  xSpacing->PitchDistance() && ySpacing->PitchDistance(),

                  "NX rectangular spacing properties are unavailable");

    xSpacing->SetSpaceType(PatternSpacing::SpacingTypeOffset);

    ySpacing->SetSpaceType(PatternSpacing::SpacingTypeOffset);

    xSpacing->NCopies()->SetRightHandSide(std::to_string(countX));

    ySpacing->NCopies()->SetRightHandSide(std::to_string(countY));

    xSpacing->PitchDistance()->SetRightHandSide(std::to_string(pitchX));

    ySpacing->PitchDistance()->SetRightHandSide(std::to_string(pitchY));

}



void SetCircularDefinition(PatternDefinition *definition, Part *part, const proc::Args &args) {

    const int count = CopyCount(args, "count", 6);

    const double angle = args.d("angle", 360);

    proc::Require(angle > 0 && angle <= 360, "angle must be greater than 0 and at most 360 degrees");

    const Point3d center(args.d("center_x", 0), args.d("center_y", 0), args.d("center_z", 0));

    Vector3d axisDirection = Direction(args, "axis_x", "axis_y", "axis_z", 0, 0, 1, "Rotation axis");



    definition->SetPatternType(PatternDefinition::PatternEnumCircular);

    auto *circular = definition->CircularDefinition();

    proc::Require(circular != nullptr, "NX circular pattern definition is unavailable");

    auto *axis = part->Axes()->CreateAxis(center, axisDirection, SmartObject::UpdateOptionWithinModeling);

    circular->SetRotationAxis(axis);

    circular->SetRotationCenter(part->Points()->CreatePoint(center));



    auto *spacing = circular->AngularSpacing();

    proc::Require(spacing && spacing->NCopies() && spacing->PitchAngle(),

                  "NX circular spacing properties are unavailable");

    spacing->SetSpaceType(PatternSpacing::SpacingTypeOffset);

    spacing->SetUsePitchOption(AngularPatternSpacing::UsePitchOptionsAngle);

    spacing->NCopies()->SetRightHandSide(std::to_string(count));

    spacing->PitchAngle()->SetRightHandSide(std::to_string(angle / count));

    circular->SetIncludeSeedToggle(true);

}



void SetPatternDefinition(PatternDefinition *definition, Part *part, const proc::Args &args) {

    const std::string type = args.s("type", "rectangular");

    if (type == "rectangular") {

        SetRectangularDefinition(definition, part, args);

    } else if (type == "circular") {

        SetCircularDefinition(definition, part, args);

    } else {

        throw std::runtime_error("type must be rectangular or circular");

    }

}



Feature *CreatePatternFeature(Part *part, const proc::Args &args) {

    const auto tags = proc::Tags(args.s("features"));

    proc::Require(!tags.empty(), "features is required");

    std::vector<Feature *> features;

    features.reserve(tags.size());

    for (tag_t tag : tags) {

        auto *feature = dynamic_cast<Feature *>(NXObjectManager::Get(tag));

        proc::Require(feature != nullptr, "Every features entry must be an NX feature tag");

        features.push_back(feature);

    }



    auto builder = OwnBuilder(part->Features()->CreatePatternFeatureBuilder(nullptr));

    builder->SetPatternMethod(PatternFeatureBuilder::PatternMethodOptionsSimple);

    proc::Require(builder->FeatureList()->Add(features), "NX rejected one or more source features");

    SetPatternDefinition(builder->PatternService(), part, args);

    return builder->CommitFeature();

}



Feature *CreatePatternBody(Part *part, const proc::Args &args) {

    const auto tags = proc::Tags(args.s("bodies"));

    proc::Require(tags.size() == 1, "bodies must contain exactly one body tag");

    auto *body = dynamic_cast<Body *>(NXObjectManager::Get(proc::Body(tags.front())));

    proc::Require(body != nullptr, "bodies must resolve to a body");



    // Standard solid bodies are patterned through their owning feature in NX 2512.

    // PatternBodyBuilder is reserved for body objects that support the newer body

    // pattern workflow and returns 650004 for ordinary parametric solids.

    uf_list_p_t featureList = nullptr;

    int featureCount = 0;

    if (UF_MODL_ask_body_feats(body->Tag(), &featureList) == 0 && featureList != nullptr &&

        UF_MODL_ask_list_count(featureList, &featureCount) == 0 && featureCount > 0) {

        tag_t featureTag = NULL_TAG;

        if (UF_MODL_ask_list_item(featureList, featureCount - 1, &featureTag) == 0) {

            auto *sourceFeature = dynamic_cast<Feature *>(NXObjectManager::Get(featureTag));

            if (sourceFeature != nullptr) {

                auto patternBuilder = OwnBuilder(part->Features()->CreatePatternFeatureBuilder(nullptr));

                patternBuilder->SetPatternMethod(PatternFeatureBuilder::PatternMethodOptionsSimple);

                if (patternBuilder->FeatureList()->Add(sourceFeature)) {

                    SetPatternDefinition(patternBuilder->PatternService(), part, args);

                    auto *result = patternBuilder->CommitFeature();

                    UF_MODL_delete_list(&featureList);

                    return result;

                }

            }

        }

    }

    if (featureList) UF_MODL_delete_list(&featureList);



    auto builder = OwnBuilder(part->Features()->CreatePatternBodyBuilder(nullptr));

    builder->SelectBody()->SetValue(body);

    SetPatternDefinition(builder->PatternDefinition(), part, args);

    return builder->CommitFeature();

}



Feature *CreateMirrorBody(Part *part, const proc::Args &args) {

    auto *body = dynamic_cast<Body *>(NXObjectManager::Get(proc::Body(args.tag("body"))));

    proc::Require(body != nullptr, "body must resolve to a body");

    DatumPlane *plane = nullptr;

    if (!args.s("plane").empty()) {

        plane = dynamic_cast<DatumPlane *>(NXObjectManager::Get(args.tag("plane")));

        proc::Require(plane != nullptr, "plane must be a datum plane tag");

    } else {

        const Point3d origin(args.d("plane_x", 0), args.d("plane_y", 0), args.d("plane_z", 0));

        Vector3d normal(args.d("normal_x", 1), args.d("normal_y", 0), args.d("normal_z", 0));

        const double length = std::hypot(normal.X, std::hypot(normal.Y, normal.Z));

        proc::Require(length > 1e-12, "mirror plane normal cannot be zero");

        normal = Vector3d(normal.X / length, normal.Y / length, normal.Z / length);

        auto datumBuilder = OwnBuilder(part->Features()->CreateDatumPlaneBuilder(nullptr));

        auto *point = part->Points()->CreatePoint(origin);

        auto *direction = part->Directions()->CreateDirection(origin, normal, SmartObject::UpdateOptionWithinModeling);

        datumBuilder->SetPointAndDirection(point, direction);

        auto *datumFeature = dynamic_cast<DatumPlaneFeature *>(datumBuilder->Commit());

        proc::Require(datumFeature != nullptr && datumFeature->DatumPlane() != nullptr,

                      "NX did not create mirror datum plane");

        plane = datumFeature->DatumPlane();

    }



    auto builder = OwnBuilder(part->Features()->CreateMirrorBodyBuilder(nullptr));

    auto *bodyRule = part->ScRuleFactory()->CreateRuleBodyDumb({body}, true);

    proc::Require(bodyRule != nullptr, "NX could not create a source body selection rule");

    std::vector<SelectionIntentRule *> rules{bodyRule};

    builder->MirrorBodyCollector()->ReplaceRules(rules, false);

    builder->Plane()->SetValue(plane);

    builder->SetAssociative(args.b("associative", true));

    builder->SetDeleteSourceBody(args.b("delete_source", false));

    return builder->CommitFeature();

}



std::string FeatureResult(Feature *feature, const proc::Args &args) {

    proc::Require(feature != nullptr, "NX did not create a feature");

    proc::Name(feature->Tag(), args.s("name"));

    if (auto *pattern = dynamic_cast<PatternFeature *>(feature)) {

        const auto contained = pattern->GetAllContainedFeatures();

        std::ostringstream output;

        output << "{\"feature\":" << feature->Tag() << ",\"instance_count\":" << contained.size()

               << ",\"bodies\":[";

        bool first = true;

        for (Feature *instance : contained) {

            const auto instanceBodies = instance->GetBodies();

            for (Body *body : instanceBodies) {

                if (!first) output << ',';

                first = false;

                output << "{\"tag\":" << body->Tag() << ",\"solid\":"

                       << (body->IsSolidBody() ? "true" : "false") << '}';

            }

        }

        output << "]}";

        return output.str();

    }

    std::ostringstream output;

    output << "{\"feature\":" << feature->Tag() << ",\"bodies\":[";

    const auto bodies = feature->GetBodies();

    for (size_t index = 0; index < bodies.size(); ++index) {

        if (index) output << ',';

        output << "{\"tag\":" << bodies[index]->Tag()

               << ",\"solid\":" << (bodies[index]->IsSolidBody() ? "true" : "false") << '}';

    }

    if (bodies.empty()) {

        tag_t bodyTag = NULL_TAG;

        if (UF_MODL_ask_feat_body(feature->Tag(), &bodyTag) == 0 && bodyTag != NULL_TAG) {

            auto *body = dynamic_cast<Body *>(NXObjectManager::Get(bodyTag));

            if (body) output << "{\"tag\":" << bodyTag << ",\"solid\":"

                             << (body->IsSolidBody() ? "true" : "false") << '}';

        }

    }

    output << "]}";

    return output.str();

}

}



extern "C" __declspec(dllexport) int ProcessPatternFeature(const char *text, char *message, int capacity) {

    return proc::Run(text, message, capacity, "Process feature pattern", true, [&]() {

        proc::Args args(text);

        auto *part = proc::WorkPart();

        return FeatureResult(CreatePatternFeature(part, args), args);

    });

}



extern "C" __declspec(dllexport) int ProcessPatternBody(const char *text, char *message, int capacity) {

    return proc::Run(text, message, capacity, "Process body pattern", true, [&]() {

        proc::Args args(text);

        auto *part = proc::WorkPart();

        return FeatureResult(CreatePatternBody(part, args), args);

    });

}



extern "C" __declspec(dllexport) int ProcessMirrorBody(const char *text, char *message, int capacity) {

    return proc::Run(text, message, capacity, "Process mirror body", true, [&]() {

        proc::Args args(text);

        auto *part = proc::WorkPart();

        return FeatureResult(CreateMirrorBody(part, args), args);

    });

}



extern "C" __declspec(dllexport) int ProcessPatternPoints(const char *text,char *message,int capacity) {

    return proc::Run(text,message,capacity,"MCP reference point pattern",true,[&](){

        proc::Args a(text);auto *p=proc::WorkPart();const auto textTags=a.s("features");auto tags=textTags.empty()?std::vector<tag_t>():textTags[0]=='['?proc::JsonTags(proc::ParseJson(textTags)):proc::Tags(textTags);

        proc::Require(!tags.empty(),"features required");std::vector<Feature*> features;for(auto t:tags){auto *f=dynamic_cast<Feature*>(NXObjectManager::Get(t));proc::Require(f!=nullptr,"Expected feature tag");features.push_back(f);}

        auto builder=OwnBuilder(p->Features()->CreatePatternFeatureBuilder(nullptr));builder->SetPatternMethod(PatternFeatureBuilder::PatternMethodOptionsSimple);builder->FeatureList()->Add(features);auto *def=builder->PatternService();def->SetPatternType(PatternDefinition::PatternEnumGeneral);auto *general=def->GeneralDefinition();general->SetFromLocationType(GeometricUtilities::GeneralPattern::FromLocationOptionsPoint);

        Point3d origin(a.d("origin_x",0),a.d("origin_y",0),a.d("origin_z",0));general->SetFromLocationPoint(p->Points()->CreatePoint(origin));std::vector<Point*> points;

        for(const auto &j:proc::ParseJson(a.s("points")).array)points.push_back(p->Points()->CreatePoint(proc::JsonPoint(j)));proc::Require(!points.empty()&&points.size()<=1000,"points requires 1..1000 coordinates");auto *section=general->ToPoints();section->SetAllowedEntityTypes(Section::AllowTypesOnlyPoints);section->AddToSection({p->ScRuleFactory()->CreateRuleCurveDumbFromPoints(points)},points.front(),nullptr,nullptr,points.front()->Coordinates(),Section::ModeCreate,false);return FeatureResult(builder->CommitFeature(),a);

    });

}


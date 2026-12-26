#include "ProcessCommon.h"

#include "ProcessGeometry.h"

#include <uf_sket.h>

#include <NXOpen/Sketch.hxx>

#include <NXOpen/SketchConstraint.hxx>

#include <NXOpen/SketchGeometricConstraint.hxx>

#include <NXOpen/SketchDimensionalConstraint.hxx>

#include <NXOpen/SketchTangentConstraint.hxx>

#include <NXOpen/SketchHelpedGeometricConstraint.hxx>

#include <NXOpen/Curve.hxx>

#include <NXOpen/Expression.hxx>

#include <NXOpen/Line.hxx>

#include <NXOpen/Arc.hxx>

#include <NXOpen/InfiniteLine.hxx>

#include <NXOpen/CurveDumbRule.hxx>

#include <NXOpen/CurveCollection.hxx>

#include <NXOpen/NXMatrix.hxx>

#include <NXOpen/Features_ExtrudeBuilder.hxx>

#include <NXOpen/Features_FeatureCollection.hxx>

#include <NXOpen/DirectionCollection.hxx>

#include <NXOpen/SectionCollection.hxx>

#include <NXOpen/Section.hxx>

#include <NXOpen/ScRuleFactory.hxx>

#include <NXOpen/SelectionIntentRule.hxx>

#include <NXOpen/GeometricUtilities_Limits.hxx>

#include <NXOpen/GeometricUtilities_Extend.hxx>

#include <NXOpen/GeometricUtilities_BooleanOperation.hxx>

#include <NXOpen/GeometricUtilities_SmartVolumeProfileBuilder.hxx>

#include <NXOpen/GeometricUtilities_MultiDraft.hxx>

#include <NXOpen/Features_Feature.hxx>

#include <sstream>

#include <iomanip>



namespace {

using namespace NXOpen;



Sketch *GetSketch(tag_t tag) {

    auto object = NXObjectManager::Get(tag);

    auto sketch = dynamic_cast<Sketch *>(object);

    proc::Require(sketch != nullptr, "Object is not an NX sketch");

    return sketch;

}



NXObject *GetObject(tag_t tag) {

    proc::Require(tag != NULL_TAG, "Object tag is required");

    auto object = dynamic_cast<NXObject *>(NXObjectManager::Get(tag));

    proc::Require(object != nullptr, "Object tag is invalid");

    return object;

}



Point3d P(const proc::Args &args, const char *prefix, double zDefault = 0.0) {

    return Point3d(args.d((std::string(prefix) + "x").c_str(), 0.0),

                   args.d((std::string(prefix) + "y").c_str(), 0.0),

                   args.d((std::string(prefix) + "z").c_str(), zDefault));

}



Vector3d V(const proc::Args &args, const char *prefix) {

    Vector3d value(args.d((std::string(prefix) + "x").c_str(), 0.0),

                   args.d((std::string(prefix) + "y").c_str(), 0.0),

                   args.d((std::string(prefix) + "z").c_str(), 1.0));

    proc::Require(value.X * value.X + value.Y * value.Y + value.Z * value.Z > 1e-18,

                  "Direction cannot be zero");

    return value;

}



std::string VecJson(const Point3d &p) {

    std::ostringstream out;

    out << std::setprecision(15) << "[" << p.X << "," << p.Y << "," << p.Z << "]";

    return out.str();

}



std::string VecJson(const Vector3d &p) {

    std::ostringstream out;

    out << std::setprecision(15) << "[" << p.X << "," << p.Y << "," << p.Z << "]";

    return out.str();

}



Sketch::ConstraintPointType PointType(const std::string &value) {

    if (value == "whole" || value == "geometry") return Sketch::ConstraintPointTypeNone;

    if (value == "end" || value == "end_vertex") return Sketch::ConstraintPointTypeEndVertex;

    if (value == "center" || value == "arc_center") return Sketch::ConstraintPointTypeArcCenter;

    return Sketch::ConstraintPointTypeStartVertex;

}



Sketch::ConstraintGeometry CG(NXObject *object, const std::string &point) {

    return Sketch::ConstraintGeometry(object, PointType(point), 0);

}



Sketch::AssocType AssocType(const std::string &point) {

    if (point == "start") return Sketch::AssocTypeStartPoint;

    if (point == "end") return Sketch::AssocTypeEndPoint;

    if (point == "center") return Sketch::AssocTypeArcCenter;

    return Sketch::AssocTypeNone;

}



void RequireSketchGeometry(Sketch *sketch, NXObject *object, const char *label) {

    SmartObject *geometry = dynamic_cast<SmartObject *>(object);

    proc::Require(geometry && sketch->IsSketchGeometry(geometry),

                  std::string(label) + " must belong to the specified sketch");

}



std::string GeometryJson(NXObject *object) {

    std::ostringstream out;

    out << "{\"tag\":" << static_cast<unsigned long>(object->Tag())

        << ",\"type\":";

    if (dynamic_cast<Line *>(object)) out << proc::Quote("line");

    else if (dynamic_cast<NXOpen::Arc *>(object)) out << proc::Quote("arc");

    else if (dynamic_cast<Curve *>(object)) out << proc::Quote("curve");

    else out << proc::Quote("object");

    out << "}";

    return out.str();

}



std::string ConstraintJson(SketchConstraint *constraint) {

    std::ostringstream out;

    out << "{\"tag\":" << static_cast<unsigned long>(constraint->Tag())

        << ",\"type\":" << static_cast<int>(constraint->ConstraintType()) << "}";

    return out.str();

}



int CreateSketchImpl(const char *argsText, char *msg, int len) {

    proc::Args args(argsText);

    const double origin[3] = {args.d("x", 0), args.d("y", 0), args.d("z", 0)};

    double xaxis[3] = {args.d("xx", 1), args.d("xy", 0), args.d("xz", 0)};

    double norm = sqrt(xaxis[0] * xaxis[0] + xaxis[1] * xaxis[1] + xaxis[2] * xaxis[2]);

    proc::Require(norm > 1e-12, "X axis cannot be zero");

    for (int i = 0; i < 3; ++i) xaxis[i] /= norm;

    const bool normalSpecified = !args.s("nx").empty() || !args.s("ny").empty() || !args.s("nz").empty();

    double normal[3] = {args.d("nx", 0), args.d("ny", 0), args.d("nz", 0)};

    if (!normalSpecified) {

        // Keep the original plane orientation for callers that omit nx/ny/nz.

        double reference[3] = {0, 0, 1};

        if (fabs(xaxis[2]) > 0.99) { reference[0] = 0; reference[1] = 1; reference[2] = 0; }

        normal[0] = xaxis[1] * reference[2] - xaxis[2] * reference[1];

        normal[1] = xaxis[2] * reference[0] - xaxis[0] * reference[2];

        normal[2] = xaxis[0] * reference[1] - xaxis[1] * reference[0];

    }

    norm = sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);

    proc::Require(norm > 1e-12, "Plane normal cannot be zero");

    for (int i = 0; i < 3; ++i) normal[i] /= norm;

    const double orthogonality = xaxis[0] * normal[0] + xaxis[1] * normal[1] + xaxis[2] * normal[2];

    proc::Require(fabs(orthogonality) <= 1e-6,

                  "X axis and plane normal must be perpendicular");

    double yaxis[3] = {normal[1] * xaxis[2] - normal[2] * xaxis[1],

                      normal[2] * xaxis[0] - normal[0] * xaxis[2],

                      normal[0] * xaxis[1] - normal[1] * xaxis[0]};

    norm = sqrt(yaxis[0] * yaxis[0] + yaxis[1] * yaxis[1] + yaxis[2] * yaxis[2]);

    proc::Require(norm > 1e-12, "X axis and plane normal cannot define a sketch plane");

    for (int i = 0; i < 3; ++i) yaxis[i] /= norm;

    double matrix[9] = {xaxis[0], xaxis[1], xaxis[2], yaxis[0], yaxis[1], yaxis[2],

                        origin[0], origin[1], origin[2]};

    std::string name = args.s("name", "process_sketch");

    char sketchName[UF_OBJ_NAME_BUFSIZE] = {};

    strncpy_s(sketchName, sizeof(sketchName), name.c_str(), _TRUNCATE);

    tag_t initialized = NULL_TAG;

    proc::Check(UF_SKET_initialize_sketch(sketchName, &initialized));

    tag_t objects[2] = {NULL_TAG, NULL_TAG};

    int references[2] = {1, 1};

    tag_t sketchTag = NULL_TAG;

    proc::Check(UF_SKET_create_sketch(sketchName, 2, matrix, objects, references, 1, &sketchTag));

    proc::Name(sketchTag, name);

    std::ostringstream out;

    out << "{\"tag\":" << static_cast<unsigned long>(sketchTag)

        << ",\"name\":" << proc::Quote(name) << ",\"origin\":["

        << origin[0] << "," << origin[1] << "," << origin[2] << "],\"normal\":["

        << normal[0] << "," << normal[1] << "," << normal[2] << "]}";

    strcpy_s(msg, len, out.str().c_str());

    return 0;

}



int AddGeometryImpl(const char *argsText, char *msg, int len) {

    proc::Args args(argsText);

    Sketch *sketch = GetSketch(args.tag("sketch"));

    Curve *curve = nullptr;

    std::string kind = args.s("kind", "line");

    auto orientation = sketch->Orientation()->Element();

    Point3d origin = sketch->Origin();

    const auto localPoint = [&](double x, double y, double z) {

        return Point3d(origin.X + x * orientation.Xx + y * orientation.Yx + z * orientation.Zx,

                       origin.Y + x * orientation.Xy + y * orientation.Yy + z * orientation.Zy,

                       origin.Z + x * orientation.Xz + y * orientation.Yz + z * orientation.Zz);

    };

    const auto localX = Vector3d(orientation.Xx, orientation.Xy, orientation.Xz);

    const auto localY = Vector3d(orientation.Yx, orientation.Yy, orientation.Yz);

    if (kind == "segments" || kind == "spline") {

        auto curves = proc::SegmentCurves(args.s("segments"), sketch);

        std::ostringstream out;out << "{\"sketch\":" << sketch->Tag() << ",\"geometry\":[";

        for(size_t i=0;i<curves.size();++i){if(i)out<<',';out<<GeometryJson(curves[i]);}out<<"]}";

        strcpy_s(msg,len,out.str().c_str());return 0;

    } else if (kind == "line") {

        curve = proc::WorkPart()->Curves()->CreateLine(localPoint(args.d("x1", 0), args.d("y1", 0), args.d("z1", 0)),

                                                 localPoint(args.d("x2", 1), args.d("y2", 0), args.d("z2", 0)));

    } else if (kind == "rectangle") {

        double x = args.d("x", 0), y = args.d("y", 0), w = args.d("width", 1), h = args.d("height", 1);

        proc::Require(w != 0 && h != 0, "width and height must be nonzero");

        Point3d points[4] = {localPoint(x, y, 0), localPoint(x + w, y, 0),

                             localPoint(x + w, y + h, 0), localPoint(x, y + h, 0)};

        std::vector<tag_t> tags;

        for (int i = 0; i < 4; ++i) {

            Line *line = proc::WorkPart()->Curves()->CreateLine(points[i], points[(i + 1) % 4]);

            sketch->AddGeometry(line, Sketch::InferConstraintsOptionInferCoincidentConstraints,

                                Sketch::AddEllipseOptionTreatAsEllipse);

            tags.push_back(line->Tag());

        }

        std::ostringstream out;

        out << "{\"sketch\":" << static_cast<unsigned long>(sketch->Tag()) << ",\"geometry\":[";

        for (size_t i = 0; i < tags.size(); ++i) { if (i) out << ","; out << tags[i]; }

        out << "]}";

        strcpy_s(msg, len, out.str().c_str());

        return 0;

    } else if (kind == "circle" || kind == "arc") {

        double radius = args.d("radius", 1.0);

        proc::Require(radius > 0, "radius must be positive");

        double pi = acos(-1.0);

        double start = kind == "circle" ? 0.0 : args.d("start", 0.0);

        double end = kind == "circle" ? 2.0 * pi : args.d("end", 2.0 * pi);

        curve = proc::WorkPart()->Curves()->CreateArc(localPoint(args.d("cx", 0), args.d("cy", 0), 0),

                                                 localX, localY, radius, start, end);

    } else {

        throw std::runtime_error("kind must be line, circle, or arc");

    }

    proc::Require(curve != nullptr, "curve creation failed");

    sketch->AddGeometry(curve, args.b("infer", false) ? Sketch::InferConstraintsOptionInferCoincidentConstraints

                                                        : Sketch::InferConstraintsOptionInferNoConstraints,

                        Sketch::AddEllipseOptionTreatAsEllipse);

    std::ostringstream out;

    out << "{\"sketch\":" << static_cast<unsigned long>(sketch->Tag())

        << ",\"geometry\":" << GeometryJson(curve) << "}";

    strcpy_s(msg, len, out.str().c_str());

    return 0;

}



int ConstraintImpl(const char *argsText, char *msg, int len) {

    proc::Args args(argsText);

    Sketch *sketch = GetSketch(args.tag("sketch"));

    NXObject *a = GetObject(args.tag("a"));

    NXObject *b = args.s("b").empty() ? nullptr : GetObject(args.tag("b"));

    RequireSketchGeometry(sketch, a, "a");

    if (b) RequireSketchGeometry(sketch, b, "b");

    std::string type = args.s("type", "fixed");

    SketchConstraint *constraint = nullptr;

    if (type == "fixed") constraint = sketch->CreateFixedConstraint(CG(a, args.s("a_point", "whole")));

    else if (type == "horizontal") constraint = sketch->CreateHorizontalConstraint(CG(a, "whole"));

    else if (type == "vertical") constraint = sketch->CreateVerticalConstraint(CG(a, "whole"));

    else {

        proc::Require(b != nullptr, "constraint type requires b");

        Sketch::ConstraintGeometry ga = CG(a, args.s("a_point", "start"));

        Sketch::ConstraintGeometry gb = CG(b, args.s("b_point", "start"));

        if (type == "coincident") constraint = sketch->CreateCoincidentConstraint(ga, gb);

        else if (type == "parallel") constraint = sketch->CreateParallelConstraint(ga, gb);

        else if (type == "perpendicular") constraint = sketch->CreatePerpendicularConstraint(ga, gb);

        else if (type == "collinear") constraint = sketch->CreateCollinearConstraint(ga, gb);

        else if (type == "equal_length") constraint = sketch->CreateEqualLengthConstraint(ga, gb);

        else if (type == "equal_radius") constraint = sketch->CreateEqualRadiusConstraint(ga, gb);

        else if (type == "concentric") constraint = sketch->CreateConcentricConstraint(ga, gb);

        else if (type == "midpoint") constraint = sketch->CreateMidpointConstraint(ga, gb);

        else if (type == "tangent") {

            Sketch::ConstraintGeometryHelp help(Sketch::ConstraintGeometryHelpTypeParameter, Point3d(0, 0, 0), 0.5);

            constraint = sketch->CreateTangentConstraint(ga, help, gb, help);

        } else throw std::runtime_error("type must be fixed, horizontal, vertical, coincident, parallel, perpendicular, or tangent");

    }

    proc::Require(constraint != nullptr, "constraint creation failed");

    std::string result = ConstraintJson(constraint);

    strcpy_s(msg, len, result.c_str());

    return 0;

}



int DimensionImpl(const char *argsText, char *msg, int len) {

    proc::Args args(argsText);

    Sketch *sketch = GetSketch(args.tag("sketch"));

    std::string type = args.s("type", "radius");

    SketchDimensionalConstraint *dimension = nullptr;

    Point3d location(args.d("at_x", 0), args.d("at_y", 0), args.d("at_z", 0));

    NXObject *first = GetObject(args.tag("a"));

    RequireSketchGeometry(sketch, first, "a");

    Sketch::DimensionGeometry geometry(first, Sketch::AssocTypeNone, 0, Point3d(0, 0, 0), nullptr);

    if (type == "radius") dimension = sketch->CreateRadialDimension(geometry, location, nullptr,

                                                                     Sketch::DimensionOptionCreateAsDriving);

    else if (type == "diameter") dimension = sketch->CreateDiameterDimension(geometry, location, nullptr,

                                                                               Sketch::DimensionOptionCreateAsDriving);

    else {

        NXObject *second = GetObject(args.tag("b"));

        RequireSketchGeometry(sketch, second, "b");

        Sketch::DimensionGeometry geometry2(second, AssocType(args.s("b_point", "whole")), 0,

                                            Point3d(0, 0, 0), nullptr);

        geometry = Sketch::DimensionGeometry(first, AssocType(args.s("a_point", "whole")), 0,

                                             Point3d(0, 0, 0), nullptr);

        Sketch::ConstraintType dimensionType;

        if (type == "horizontal") dimensionType = Sketch::ConstraintTypeHorizontalDim;

        else if (type == "vertical") dimensionType = Sketch::ConstraintTypeVerticalDim;

        else if (type == "aligned") dimensionType = Sketch::ConstraintTypeParallelDim;

        else if (type == "angular") dimensionType = Sketch::ConstraintTypeAngularDim;

        else throw std::runtime_error("type must be radius, diameter, horizontal, vertical, aligned, or angular");

        dimension = sketch->CreateDimension(dimensionType, geometry, geometry2, location, nullptr,

                                            Sketch::DimensionOptionCreateAsDriving);

    }

    proc::Require(dimension != nullptr, "dimension creation failed");

    Expression *expression = dimension->AssociatedExpression();

    proc::Require(expression != nullptr, "created dimension has no driving expression");

    const std::string value = args.s("value");

    if (!value.empty()) expression->SetRightHandSide(value.c_str());

    std::ostringstream out;

    out << "{\"tag\":" << static_cast<unsigned long>(dimension->Tag())

        << ",\"type\":" << static_cast<int>(dimension->ConstraintType());

    if (expression) out << ",\"expression\":" << proc::Quote(expression->Name().GetText())

                       << ",\"formula\":" << proc::Quote(expression->RightHandSide().GetText());

    out << "}";

    strcpy_s(msg, len, out.str().c_str());

    return 0;

}



int FeatureExpressionsImpl(const char *argsText, char *msg, int len) {

    proc::Args args(argsText);

    NXObject *object = GetObject(args.tag("feature"));

    auto feature = dynamic_cast<Features::Feature *>(object);

    if (!feature) {

        Sketch *sketch = dynamic_cast<Sketch *>(object);

        if (sketch) feature = sketch->Feature();

    }

    proc::Require(feature != nullptr, "Object is not a feature");

    std::string action = args.s("action", "list");

    auto expressions = feature->GetExpressions();

    if (action == "set") {

        const std::string expressionText = args.s("expression");

        proc::Require(!expressionText.empty(), "expression is required for action=set");

        Expression *target = nullptr;

        char *end = nullptr;

        errno = 0;

        const unsigned long expressionNumber = strtoul(expressionText.c_str(), &end, 10);

        if (!errno && end != expressionText.c_str() && *end == 0 && expressionNumber > 0) {

            // NX expressions have a valid NXOpen tag but are not UF objects, so

            // they cannot be validated through UF_OBJ_ask_status in proc::Resolve.

            target = dynamic_cast<Expression *>(NXObjectManager::Get(static_cast<tag_t>(expressionNumber)));

        } else {

            for (Expression *candidate : expressions) {

                if (candidate->Name().GetText() == expressionText) { target = candidate; break; }

            }

        }

        proc::Require(target != nullptr, "expression is not an NX expression");

        proc::Require(std::find(expressions.begin(), expressions.end(), target) != expressions.end(),

                      "Expression is not owned by the specified feature");

        target->SetRightHandSide(args.s("value").c_str());

    } else proc::Require(action == "list", "action must be list or set");

    int limit = args.i("limit", 48);

    proc::Require(limit > 0 && limit <= 96, "limit must be 1..96");

    std::ostringstream out;

    out << "{\"feature\":" << static_cast<unsigned long>(feature->Tag()) << ",\"expressions\":[";

    for (size_t i = 0; i < expressions.size() && static_cast<int>(i) < limit; ++i) {

        if (i) out << ",";

        Expression *expression = expressions[i];

        out << "{\"tag\":" << static_cast<unsigned long>(expression->Tag())

            << ",\"name\":" << proc::Quote(expression->Name().GetText())

            << ",\"formula\":" << proc::Quote(expression->RightHandSide().GetText())

            << ",\"value\":" << expression->Value() << "}";

    }

    out << "],\"total\":" << expressions.size() << ",\"truncated\":"

        << (expressions.size() > static_cast<size_t>(limit) ? "true" : "false") << "}";

    strcpy_s(msg, len, out.str().c_str());

    return 0;

}



int InspectImpl(const char *argsText, char *msg, int len) {

    proc::Args args(argsText);

    Sketch *sketch = GetSketch(args.tag("sketch"));

    int dof = -1;

    Sketch::Status status = sketch->GetStatus(&dof);

    auto geometry = sketch->GetAllGeometry();

    auto constraints = sketch->GetAllConstraintsOfType(Sketch::ConstraintClassAny, Sketch::ConstraintTypeNoCon);

    std::ostringstream out;

    out << "{\"tag\":" << static_cast<unsigned long>(sketch->Tag())

        << ",\"status\":" << static_cast<int>(status) << ",\"dof\":" << dof

        << ",\"origin\":" << VecJson(sketch->Origin()) << ",\"geometry\":[";

    int limit = args.i("limit", 48);

    proc::Require(limit > 0 && limit <= 96, "limit must be 1..96");

    for (size_t i = 0; i < geometry.size() && static_cast<int>(i) < limit; ++i) {

        if (i) out << ",";

        out << GeometryJson(geometry[i]);

    }

    out << "],\"constraints\":[";

    for (size_t i = 0; i < constraints.size() && static_cast<int>(i) < limit; ++i) {

        if (i) out << ",";

        out << ConstraintJson(constraints[i]);

    }

    out << "],\"geometry_total\":" << geometry.size()

        << ",\"constraint_total\":" << constraints.size()

        << ",\"truncated\":" << ((geometry.size() > static_cast<size_t>(limit) ||

                                       constraints.size() > static_cast<size_t>(limit)) ? "true" : "false") << "}";

    strcpy_s(msg, len, out.str().c_str());

    return 0;

}



int SolveImpl(const char *argsText, char *msg, int len) {

    proc::Args args(argsText);

    Sketch *sketch = GetSketch(args.tag("sketch"));

    sketch->CalculateStatus();

    int dof = -1;

    Sketch::Status status = sketch->GetStatus(&dof);

    std::ostringstream out;

    out << "{\"tag\":" << static_cast<unsigned long>(sketch->Tag())

        << ",\"status\":" << static_cast<int>(status) << ",\"dof\":" << dof

        << ",\"update_requested\":true}";

    strcpy_s(msg, len, out.str().c_str());

    return 0;

}



int ExtrudeImpl(const char *argsText, char *msg, int len) {

    proc::Args args(argsText);

    Part *part = proc::WorkPart();

    const auto curves = proc::GeometryCurves(args);

    Features::ExtrudeBuilder *builder = part->Features()->CreateExtrudeBuilder(nullptr);

    proc::Require(builder != nullptr, "cannot create ExtrudeBuilder");

    struct BuilderOwner {

        Features::ExtrudeBuilder *value;

        explicit BuilderOwner(Features::ExtrudeBuilder *builderValue) : value(builderValue) {}

        ~BuilderOwner() { if (value) { try { value->Destroy(); } catch (...) {} } }

        void Destroy() { if (value) { value->Destroy(); value = nullptr; } }

    } owner(builder);

    Direction *direction = part->Directions()->CreateDirection(Point3d(0, 0, 0), V(args, "dir"),

                                                                SmartObject::UpdateOptionWithinModeling);

    builder->SetDirection(direction);

    Section *section = part->Sections()->CreateSection(args.d("tol", 0.01), args.d("tol", 0.01), args.d("angle_tol", 0.5));

    proc::Require(section != nullptr, "cannot create extrusion section");

    CurveDumbRule *rule = part->ScRuleFactory()->CreateRuleCurveDumb(curves);

    proc::Require(rule != nullptr, "cannot create curve rule");

    std::vector<SelectionIntentRule *> rules(1, rule);

    section->AllowSelfIntersection(args.b("allow_self_intersection", false));

    section->AddToSection(rules, curves[0], nullptr, nullptr, Point3d(0, 0, 0), Section::ModeCreate, true);

    builder->SetSection(section);

    GeometricUtilities::Limits *limits = builder->Limits();

    proc::Require(limits != nullptr && limits->StartExtend() != nullptr && limits->EndExtend() != nullptr,

                  "extrusion limits unavailable");

    std::ostringstream startValue, endValue;

    double start = args.d("start", 0), end = args.d("end", 1);

    proc::Require(end > start, "end must be greater than start");

    startValue << std::setprecision(15) << start;

    endValue << std::setprecision(15) << end;

    limits->StartExtend()->Value()->SetRightHandSide(startValue.str().c_str());

    limits->EndExtend()->Value()->SetRightHandSide(endValue.str().c_str());

    double taper = args.d("taper", 0);

    if (fabs(taper) > 1e-12) {

        proc::Require(fabs(taper) < 89, "taper must be between -89 and 89 degrees");

        builder->Draft()->SetDraftOption(GeometricUtilities::SimpleDraft::SimpleDraftTypeSimpleFromProfile);

        std::ostringstream taperValue;

        taperValue << std::setprecision(15) << taper;

        builder->Draft()->FrontDraftAngle()->SetRightHandSide(taperValue.str().c_str());

    }

    if (args.s("operation", "create") != "create") {

        GeometricUtilities::BooleanOperation *operation = builder->BooleanOperation();

        proc::Require(operation != nullptr, "boolean operation unavailable");

        std::string mode = args.s("operation");

        if (mode == "unite") operation->SetType(GeometricUtilities::BooleanOperation::BooleanTypeUnite);

        else if (mode == "subtract") operation->SetType(GeometricUtilities::BooleanOperation::BooleanTypeSubtract);

        else if (mode == "intersect") operation->SetType(GeometricUtilities::BooleanOperation::BooleanTypeIntersect);

        else throw std::runtime_error("operation must be create, unite, subtract, or intersect");

        auto target = dynamic_cast<Body *>(GetObject(proc::Body(args.tag("target"))));

        proc::Require(target != nullptr, "Boolean target is not a body");

        operation->SetTargetBodies(std::vector<Body *>(1, target));

    }

    NXObject *feature = builder->CommitFeature();

    proc::Require(feature != nullptr, "extrude failed to create a feature");

    std::vector<Body *> resultBodies = dynamic_cast<Features::Feature *>(feature)->GetBodies();

    owner.Destroy();

    std::ostringstream out;

    out << "{\"feature\":" << static_cast<unsigned long>(feature->Tag()) << ",\"bodies\":[";

    for (size_t i = 0; i < resultBodies.size(); ++i) {

        if (i) out << ",";

        double box[6] = {};

        proc::Check(UF_MODL_ask_bounding_box(resultBodies[i]->Tag(), box));

        out << "{\"tag\":" << static_cast<unsigned long>(resultBodies[i]->Tag()) << ",\"bbox\":[";

        for (int j = 0; j < 6; ++j) { if (j) out << ","; out << std::setprecision(15) << box[j]; }

        out << "]}";

    }

    out << "]}";

    strcpy_s(msg, len, out.str().c_str());

    return 0;

}

}



extern "C" __declspec(dllexport) int ProcessSketchCreate(const char *args, char *msg, int len) {

    return proc::Run(args, msg, len, "Process sketch create", true, [=]() { CreateSketchImpl(args, msg, len); return std::string(msg); });

}

extern "C" __declspec(dllexport) int ProcessSketchGeometry(const char *args, char *msg, int len) {

    return proc::Run(args, msg, len, "Process sketch geometry", true, [=]() { AddGeometryImpl(args, msg, len); return std::string(msg); });

}

extern "C" __declspec(dllexport) int ProcessSketchConstraint(const char *args, char *msg, int len) {

    return proc::Run(args, msg, len, "Process sketch constraint", true, [=]() { ConstraintImpl(args, msg, len); return std::string(msg); });

}

extern "C" __declspec(dllexport) int ProcessSketchDimension(const char *args, char *msg, int len) {

    return proc::Run(args, msg, len, "Process sketch dimension", true, [=]() { DimensionImpl(args, msg, len); return std::string(msg); });

}

extern "C" __declspec(dllexport) int ProcessSketchInspect(const char *args, char *msg, int len) {

    return proc::Run(args, msg, len, "Process sketch inspect", false, [=]() { InspectImpl(args, msg, len); return std::string(msg); });

}

extern "C" __declspec(dllexport) int ProcessSketchSolve(const char *args, char *msg, int len) {

    return proc::Run(args, msg, len, "Process sketch solve", true, [=]() { SolveImpl(args, msg, len); return std::string(msg); });

}

extern "C" __declspec(dllexport) int ProcessFeatureExpressions(const char *args, char *msg, int len) {

    proc::Args values(args);

    bool mutating = values.s("action", "list") == "set";

    return proc::Run(args, msg, len, "Process feature expressions", mutating,

                     [=]() { FeatureExpressionsImpl(args, msg, len); return std::string(msg); });

}

extern "C" __declspec(dllexport) int ProcessExtrudeDirection(const char *args, char *msg, int len) {

    return proc::Run(args, msg, len, "Process directional extrusion", true, [=]() { ExtrudeImpl(args, msg, len); return std::string(msg); });

}



extern "C" __declspec(dllexport) int ProcessProfile(const char *text,char *msg,int len) {

    return proc::Run(text,msg,len,"MCP geometric profile",true,[&](){proc::Args a(text);NXOpen::Sketch *sketch=nullptr;if(!a.s("sketch").empty()){sketch=dynamic_cast<NXOpen::Sketch*>(NXOpen::NXObjectManager::Get(a.tag("sketch")));proc::Require(sketch!=nullptr,"Expected sketch tag");}auto curves=!a.s("segments").empty()?proc::SegmentCurves(a.s("segments"),sketch):proc::GeometryCurves(a);std::ostringstream out;out<<"{\"curves\":[";for(size_t i=0;i<curves.size();++i){if(i)out<<',';out<<curves[i]->Tag();}out<<"],\"count\":"<<curves.size();if(sketch)out<<",\"sketch\":"<<sketch->Tag();out<<'}';return out.str();});

}


#include "ProcessCommon.h"
#include <uf_curve.h>
#include <uf_modl_types.h>
#include <uf_modl_utilities.h>
#include <uf_part_types.h>
#include <iomanip>

namespace {
using proc::Check;
using proc::Require;

template <typename T> struct UfArray {
    T *data = nullptr;
    ~UfArray() { if (data) UF_free(data); }
};

struct UfList {
    uf_list_p_t value = nullptr;
    ~UfList() { if (value) UF_MODL_delete_list(&value); }
};

double MillimetersPerPartUnit() {
    int units = 0;
    Check(UF_PART_ask_units(proc::WorkPart()->Tag(), &units));
    switch (units) {
    case UF_PART_METRIC: return 1.0;
    case UF_PART_ENGLISH: return 25.4;
    case UF_PART_MICRO: return 0.001;
    case UF_PART_SI: return 1000.0;
    default: throw std::runtime_error("Unsupported part unit system");
    }
}

void Vector(std::ostringstream &out, const double values[3], double scale = 1.0) {
    out << '[' << values[0] * scale << ',' << values[1] * scale << ',' << values[2] * scale << ']';
}

std::vector<tag_t> ListItems(uf_list_p_t list) {
    int count = 0;
    Check(UF_MODL_ask_list_count(list, &count));
    std::vector<tag_t> result(count);
    for (int index = 0; index < count; ++index)
        Check(UF_MODL_ask_list_item(list, index, &result[index]));
    return result;
}

std::vector<tag_t> Faces(tag_t body) {
    UfList list;
    Check(UF_MODL_ask_body_faces(body, &list.value));
    return ListItems(list.value);
}

tag_t Face(const proc::Args &args) {
    auto face = args.tag("face");
    int type = 0, subtype = 0;
    Check(UF_OBJ_ask_type_and_subtype(face, &type, &subtype));
    Require(type == UF_solid_type && subtype == UF_solid_face_subtype, "face must identify a face");
    return face;
}

tag_t DistanceObject(const std::string &value) {
    auto object = proc::Resolve(value);
    Require(object != NULL_TAG, "Both distance objects are required");
    auto nxobject = NXOpen::NXObjectManager::Get(object);
    if (dynamic_cast<NXOpen::Features::Feature *>(nxobject)) return proc::Body(object);
    int type = 0, subtype = 0;
    Check(UF_OBJ_ask_type_and_subtype(object, &type, &subtype));
    Require(type == UF_solid_type || type == UF_line_type || type == UF_circle_type ||
            type == UF_conic_type || type == UF_spline_type || type == UF_point_type,
            "Distance object must be a body, face, edge, curve, point or single-body feature");
    return object;
}

void NumberOrNull(std::ostringstream &out, double value, bool valid) {
    if (valid && std::isfinite(value)) out << value;
    else out << "null";
}

double PrincipalCurvature(double radius) {
    return std::isfinite(radius) && std::abs(radius) > 1e-12 && std::abs(radius) < 1e100 ? 1.0 / radius : 0.0;
}
}

extern "C" __declspec(dllexport) int GeometryProperties(const char *args, char *message, int capacity) {
    return proc::Run(args, message, capacity, "MCP geometry properties", false, [&]() {
        proc::Args input(args);
        auto body = proc::Body(input.tag("object"));
        double accuracy = input.d("accuracy", 0.999);
        Require(accuracy > 0 && accuracy <= 1, "accuracy must be greater than zero and at most one");
        int type = 0;
        Check(UF_MODL_ask_body_type(body, &type));
        Require(type == UF_MODL_SOLID_BODY || type == UF_MODL_SHEET_BODY, "A solid or sheet body is required");
        double mass[47] = {}, statistics[13] = {}, control[11] = {};
        control[0] = accuracy;
        Check(UF_MODL_ask_mass_props_3d(&body, 1, type == UF_MODL_SOLID_BODY ? 1 : 2,
                                      3, 1.0, 1, control, mass, statistics));
        double corner[3] = {}, directions[3][3] = {}, lengths[3] = {};
        Check(UF_MODL_ask_bounding_box_exact(body, NULL_TAG, corner, directions, lengths));
        UfList edges;
        Check(UF_MODL_ask_body_edges(body, &edges.value));
        int edge_count = 0;
        Check(UF_MODL_ask_list_count(edges.value, &edge_count));
        auto faces = Faces(body);
        const double scale = MillimetersPerPartUnit();
        std::ostringstream out;
        out << std::setprecision(12) << "{\"body\":" << body
            << ",\"body_type\":\"" << (type == UF_MODL_SOLID_BODY ? "solid" : "sheet")
            << "\",\"area_mm2\":" << mass[0] * 100.0
            << ",\"volume_mm3\":" << mass[1] * 1000.0 << ",\"centroid_wcs_mm\":";
        Vector(out, mass + 3, 10.0);
        out << ",\"bbox_min_wcs_mm\":";
        Vector(out, corner, scale);
        out << ",\"bbox_axis_directions_wcs\":[";
        for (int axis = 0; axis < 3; ++axis) {
            if (axis) out << ',';
            Vector(out, directions[axis]);
        }
        out << "],\"bbox_lengths_mm\":";
        Vector(out, lengths, scale);
        out << ",\"face_count\":" << faces.size() << ",\"edge_count\":" << edge_count
            << ",\"area_error_mm2\":" << statistics[0] * 100.0
            << ",\"volume_error_mm3\":" << statistics[1] * 1000.0 << '}';
        return out.str();
    });
}

extern "C" __declspec(dllexport) int MinimumDistance(const char *args, char *message, int capacity) {
    return proc::Run(args, message, capacity, "MCP minimum distance", false, [&]() {
        proc::Args input(args);
        auto first = DistanceObject(input.s("first"));
        auto second = DistanceObject(input.s("second"));
        int optimization = input.i("optimization", 2);
        Require(optimization >= 0 && optimization <= 2, "optimization must be 0, 1 or 2");
        double first_guess[3] = {}, second_guess[3] = {}, first_point[3] = {}, second_point[3] = {};
        double distance = 0, error = 0;
        Check(UF_MODL_ask_minimum_dist_3(optimization, first, second, 0, first_guess, 0, second_guess,
                                       &distance, first_point, second_point, &error));
        double scale = MillimetersPerPartUnit();
        std::ostringstream out;
        out << std::setprecision(12) << "{\"first\":" << first << ",\"second\":" << second
            << ",\"distance_mm\":" << distance * scale << ",\"first_point_mm\":";
        Vector(out, first_point, scale);
        out << ",\"second_point_mm\":";
        Vector(out, second_point, scale);
        out << ",\"accuracy_mm\":" << error * scale << '}';
        return out.str();
    });
}

extern "C" __declspec(dllexport) int FaceEvaluate(const char *args, char *message, int capacity) {
    return proc::Run(args, message, capacity, "MCP face evaluation", false, [&]() {
        proc::Args input(args);
        auto face = Face(input);
        int surface_type = 0;
        Check(UF_MODL_ask_face_type(face, &surface_type));
        double limits[4] = {}, uv[2] = {input.d("u", 0.5), input.d("v", 0.5)};
        Check(UF_MODL_ask_face_uv_minmax(face, limits));
        if (input.b("normalized", true)) {
            Require(uv[0] >= 0 && uv[0] <= 1 && uv[1] >= 0 && uv[1] <= 1,
                    "Normalized u and v must be between zero and one");
            uv[0] = limits[0] + uv[0] * (limits[1] - limits[0]);
            uv[1] = limits[2] + uv[1] * (limits[3] - limits[2]);
        } else {
            Require(uv[0] >= limits[0] && uv[0] <= limits[1] &&
                    uv[1] >= limits[2] && uv[1] <= limits[3], "UV is outside the underlying face parameter range");
        }
        double point[3] = {}, du[3] = {}, dv[3] = {}, duu[3] = {}, dvv[3] = {}, normal[3] = {}, radii[2] = {};
        Check(UF_MODL_ask_face_props(face, uv, point, du, dv, duu, dvv, normal, radii));
        const double curvatures[2] = {
            surface_type == UF_MODL_PLANAR_FACE ? 0.0 : PrincipalCurvature(radii[0]),
            surface_type == UF_MODL_PLANAR_FACE ? 0.0 : PrincipalCurvature(radii[1])
        };
        int containment = 0;
        Check(UF_MODL_ask_point_containment(point, face, &containment));
        Require(!input.b("require_inside", true) || containment != 2,
                "UV is outside the trimmed face; choose another UV or set require_inside=false");
        double scale = MillimetersPerPartUnit();
        std::ostringstream out;
        out << std::setprecision(12) << "{\"face\":" << face << ",\"surface_type\":" << surface_type
            << ",\"uv\":[" << uv[0] << ',' << uv[1]
            << "],\"uv_bounds\":[" << limits[0] << ',' << limits[1] << ',' << limits[2] << ',' << limits[3]
            << "],\"point_mm\":";
        Vector(out, point, scale);
        out << ",\"normal\":";
        Vector(out, normal);
        out << ",\"principal_radii_mm\":[";
        for (int index = 0; index < 2; ++index) {
            if (index) out << ',';
            NumberOrNull(out, radii[index] * scale, curvatures[index] != 0);
        }
        out << "],\"principal_curvatures_per_mm\":[" << curvatures[0] / scale << ','
            << curvatures[1] / scale << "],\"containment\":" << containment << '}';
        return out.str();
    });
}

extern "C" __declspec(dllexport) int DraftAnalysis(const char *args, char *message, int capacity) {
    return proc::Run(args, message, capacity, "MCP draft analysis", false, [&]() {
        proc::Args input(args);
        auto body = proc::Body(input.tag("body"));
        auto faces = Faces(body);
        double direction[3] = {input.d("dx", 0), input.d("dy", 0), input.d("dz", 1)};
        double norm = std::hypot(direction[0], std::hypot(direction[1], direction[2]));
        Require(norm > 1e-12 && std::isfinite(norm), "Pull direction must have finite nonzero length");
        for (double &value : direction) value /= norm;
        double threshold = input.d("threshold", 3);
        int nu = input.i("samples_u", 5), nv = input.i("samples_v", 5);
        int offset = input.i("face_offset", 0), limit = input.i("face_limit", 40);
        Require(threshold >= 0 && threshold <= 90, "threshold must be between 0 and 90 degrees");
        Require(nu >= 1 && nu <= 30 && nv >= 1 && nv <= 30, "Sample counts must be between 1 and 30");
        Require(offset >= 0 && limit >= 1 && limit <= 60, "face_offset must be nonnegative and face_limit must be 1..60");
        const double sign = input.b("reverse_normals", false) ? -1.0 : 1.0;
        size_t positive = 0, negative = 0, critical = 0, skipped = 0, failures = 0, valid = 0;
        std::ostringstream records;
        records << std::setprecision(10);
        int reported = 0;
        for (size_t face_index = 0; face_index < faces.size(); ++face_index) {
            double limits[4] = {};
            double minimum = 90, maximum = -90;
            size_t face_positive = 0, face_negative = 0, face_critical = 0, face_valid = 0, face_failures = 0;
            int status = UF_MODL_ask_face_uv_minmax(faces[face_index], limits);
            if (status) ++face_failures;
            for (int u_index = 0; !status && u_index < nu; ++u_index) {
                for (int v_index = 0; v_index < nv; ++v_index) {
                    double uv[2] = {limits[0] + (u_index + 0.5) / nu * (limits[1] - limits[0]),
                                    limits[2] + (v_index + 0.5) / nv * (limits[3] - limits[2])};
                    double point[3] = {}, du[3] = {}, dv[3] = {}, duu[3] = {}, dvv[3] = {}, normal[3] = {}, radii[2] = {};
                    if (UF_MODL_ask_face_props(faces[face_index], uv, point, du, dv, duu, dvv, normal, radii)) {
                        ++face_failures;
                        continue;
                    }
                    int containment = 0;
                    if (UF_MODL_ask_point_containment(point, faces[face_index], &containment)) {
                        ++face_failures;
                        continue;
                    }
                    if (containment == 2) { ++skipped; continue; }
                    double dot = sign * (normal[0] * direction[0] + normal[1] * direction[1] + normal[2] * direction[2]);
                    double angle = std::asin(std::max(-1.0, std::min(1.0, dot))) * 180.0 / 3.14159265358979323846;
                    minimum = std::min(minimum, angle);
                    maximum = std::max(maximum, angle);
                    ++face_valid;
                    if (angle > threshold + 1e-9) ++face_positive;
                    else if (angle < -threshold - 1e-9) ++face_negative;
                    else ++face_critical;
                }
            }
            positive += face_positive;
            negative += face_negative;
            critical += face_critical;
            valid += face_valid;
            failures += face_failures;
            if (face_index >= static_cast<size_t>(offset) && reported < limit) {
                if (reported++) records << ',';
                records << "{\"face\":" << faces[face_index] << ",\"min_angle_deg\":";
                NumberOrNull(records, minimum, face_valid > 0);
                records << ",\"max_angle_deg\":";
                NumberOrNull(records, maximum, face_valid > 0);
                records << ",\"positive\":" << face_positive << ",\"negative\":" << face_negative
                        << ",\"critical\":" << face_critical << ",\"valid_samples\":" << face_valid
                        << ",\"evaluation_errors\":" << face_failures << '}';
            }
        }
        Require(valid > 0, "No valid face samples were evaluated");
        std::ostringstream out;
        out << std::setprecision(12) << "{\"body\":" << body << ",\"direction\":";
        Vector(out, direction);
        out << ",\"threshold_deg\":" << threshold << ",\"face_count\":" << faces.size()
            << ",\"valid_samples\":" << valid << ",\"positive\":" << positive << ",\"negative\":" << negative
            << ",\"critical\":" << critical << ",\"outside_trim_samples\":" << skipped
            << ",\"evaluation_errors\":" << failures << ",\"complete\":" << (failures ? "false" : "true")
            << ",\"face_offset\":" << offset << ",\"reported_faces\":" << reported
            << ",\"has_more_faces\":" << (static_cast<size_t>(offset) + reported < faces.size() ? "true" : "false")
            << ",\"faces\":[" << records.str() << "],\"method\":\"sampled_signed_asin_normal_dot_pull\"}";
        return out.str();
    });
}

extern "C" __declspec(dllexport) int SheetBoundaries(const char *args, char *message, int capacity) {
    return proc::Run(args, message, capacity, "MCP sheet boundaries", false, [&]() {
        proc::Args input(args);
        auto body = proc::Body(input.tag("body"));
        int type = 0;
        Check(UF_MODL_ask_body_type(body, &type));
        Require(type == UF_MODL_SHEET_BODY, "A sheet body is required");
        int boundary_offset = input.i("boundary_offset", 0), boundary_limit = input.i("boundary_limit", 4);
        int edge_offset = input.i("edge_offset", 0), edge_limit = input.i("edge_limit", 16);
        Require(boundary_offset >= 0 && edge_offset >= 0, "Offsets must be nonnegative");
        Require(boundary_limit >= 1 && boundary_limit <= 32 && edge_limit >= 1 && edge_limit <= 64 &&
                boundary_limit * edge_limit <= 64, "Limits must be positive, boundary_limit <=32, edge_limit <=64, product <=64");
        int count = 0;
        UfArray<int> sizes;
        UfArray<tag_t> edges;
        Check(UF_MODL_ask_body_boundaries(body, &count, &sizes.data, &edges.data));
        double scale = MillimetersPerPartUnit(), total_length = 0;
        int total_edges = 0, cursor = 0, reported = 0;
        std::ostringstream records;
        records << std::setprecision(11);
        for (int boundary = 0; boundary < count; ++boundary) {
            const bool report = boundary >= boundary_offset && reported < boundary_limit;
            double length = 0;
            std::ostringstream details;
            details << std::setprecision(11);
            int reported_edges = 0;
            for (int index = 0; index < sizes.data[boundary]; ++index) {
                auto edge = edges.data[cursor++];
                double edge_length = 0;
                Check(UF_CURVE_ask_arc_length(edge, 0, 1, UF_MODL_MMETER, &edge_length));
                length += edge_length;
                if (report && index >= edge_offset && reported_edges < edge_limit) {
                    double first[3] = {}, second[3] = {};
                    int vertices = 0;
                    Check(UF_MODL_ask_edge_verts(edge, first, second, &vertices));
                    if (reported_edges++) details << ',';
                    details << "{\"edge\":" << edge << ",\"length_mm\":" << edge_length
                            << ",\"vertex_count\":" << vertices << ",\"first_point_mm\":";
                    if (vertices > 0) Vector(details, first, scale); else details << "null";
                    details << ",\"second_point_mm\":";
                    if (vertices > 1) Vector(details, second, scale); else details << "null";
                    details << '}';
                }
            }
            total_edges += sizes.data[boundary];
            total_length += length;
            if (report) {
                if (reported++) records << ',';
                records << "{\"index\":" << boundary << ",\"edge_count\":" << sizes.data[boundary]
                        << ",\"length_mm\":" << length << ",\"edge_offset\":" << edge_offset
                        << ",\"has_more_edges\":" << (edge_offset + reported_edges < sizes.data[boundary] ? "true" : "false")
                        << ",\"edges\":[" << details.str() << "]}";
            }
        }
        std::ostringstream out;
        out << std::setprecision(12) << "{\"body\":" << body << ",\"boundary_count\":" << count
            << ",\"free_edge_count\":" << total_edges << ",\"total_length_mm\":" << total_length
            << ",\"boundary_offset\":" << boundary_offset << ",\"has_more_boundaries\":"
            << (boundary_offset + reported < count ? "true" : "false")
            << ",\"boundaries\":[" << records.str() << "]}";
        return out.str();
    });
}

extern "C" __declspec(dllexport) int BodyCheck(const char *args, char *message, int capacity) {
    return proc::Run(args, message, capacity, "MCP body validation", false, [&]() {
        proc::Args input(args);
        auto body = proc::Body(input.tag("body"));
        int limit = input.i("max_faults", 40);
        Require(limit >= 1 && limit <= 100, "max_faults must be between 1 and 100");
        int structure_count = 0, consistency_count = 0, intersection_count = 0;
        UfArray<tag_t> structure_tags, consistency_tags, intersection_tags;
        UfArray<int> consistency_codes;
        Check(UF_MODL_ask_body_structures(body, &structure_count, &structure_tags.data));
        if (!structure_count)
            Check(UF_MODL_ask_body_consistency(body, &consistency_count, &consistency_codes.data, &consistency_tags.data));
        const bool check_intersections = input.b("check_intersections", true) && !structure_count && !consistency_count;
        if (check_intersections)
            Check(UF_MODL_ask_face_face_intersect(body, &intersection_count, &intersection_tags.data));
        int interference = 0;
        tag_t other = NULL_TAG;
        if (!input.s("other").empty()) {
            Require(!structure_count && !consistency_count, "Interference requires a structurally valid target body");
            other = proc::Body(input.tag("other"));
            Require(body != other, "other must be a different body");
            Check(UF_MODL_check_interference(body, 1, &other, &interference));
            Check(UF_MODL_update());
        }
        std::ostringstream out;
        out << "{\"body\":" << body << ",\"valid\":"
            << (structure_count || consistency_count || intersection_count ? "false" : "true")
            << ",\"structure_fault_count\":" << structure_count
            << ",\"consistency_fault_count\":" << consistency_count
            << ",\"face_intersection_count\":" << intersection_count
            << ",\"consistency_checked\":" << (structure_count ? "false" : "true")
            << ",\"face_intersections_checked\":" << (check_intersections ? "true" : "false")
            << ",\"structure_faults\":[";
        for (int index = 0; index < std::min(limit, structure_count); ++index) {
            if (index) out << ',';
            out << structure_tags.data[index];
        }
        out << "],\"consistency_faults\":[";
        for (int index = 0; index < std::min(limit, consistency_count); ++index) {
            if (index) out << ',';
            out << "{\"object\":" << consistency_tags.data[index] << ",\"code\":" << consistency_codes.data[index] << '}';
        }
        out << "],\"intersecting_faces\":[";
        for (int index = 0; index < std::min(limit, intersection_count); ++index) {
            if (index) out << ',';
            out << intersection_tags.data[index];
        }
        out << "],\"fault_details_truncated\":"
            << (structure_count > limit || consistency_count > limit || intersection_count > limit ? "true" : "false");
        if (other != NULL_TAG)
            out << ",\"other\":" << other << ",\"interference_code\":" << interference
                << ",\"interference\":\"" << (interference == 1 ? "overlapping" : interference == 2 ? "separate" : "touching") << '"';
        out << '}';
        return out.str();
    });
}

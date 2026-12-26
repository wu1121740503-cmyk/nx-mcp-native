// NxAnalyze.dll —— NX 超跑 A 级曲面「检测闭环」命令集
// 由 NxMcpBridge.dll 运行时 LoadLibrary 调用（与 NxStep.dll 同机制，可热替换，不必重启 NX）。
//
// 统一签名：int Fn(const char* args, char* msg, int msgLen)
//   args = 多行 "key=value"（与桥的 cmd-*.txt 同格式）
//   返回 0 成功（结果文本写 msg），负数为错误码
//
// 覆盖清单 04-缺失与补齐 的 13 项：
//   P0  CurvatureComb / Zebra / ContinuityCheck / Deviation
//   P1  SmoothPole / FitSurface / BridgeCurveG2 / MatchEdge
//   P2  BlendVariable / OffsetCurveVariable / FaceMinRadius / SectionDeviation
//   兜底 RunJournal
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include <vector>
#include <string>
#include <chrono>
#include <unordered_set>
#include <uf_csys.h>
#include <NXOpen/Features_BlockFeatureBuilder.hxx>
#include <uf_modl_datum_features.h>
#include <uf_modl_simplify.h>
#include <algorithm>
#include <array>

#include <uf.h>
#include <uf_modl.h>
#include <uf_modl_curves.h>
#include <uf_modl_sweep.h>
#include <uf_modl_bsurf.h>
#include <uf_curve.h>
#include <uf_eval.h>
#include <uf_obj.h>
#include <uf_part.h>
#include <uf_disp.h>
#include <uf_sket.h>
#include <uf_layer.h>
#include <uf_view.h>
#include <NXOpen/ModelingView.hxx>
#include <NXOpen/ModelingViewCollection.hxx>
#include <uf_trns.h>
#include <NXOpen/Features_ThickenBuilder.hxx>
#include <uf_modl_utilities.h>

#include <NXOpen/NXException.hxx>
#include <NXOpen/Session.hxx>
#include <NXOpen/Features_CustomAttributeCollection.hxx>
#include <NXOpen/Features_CustomDoubleAttribute.hxx>
#include <NXOpen/Features_CustomFeature.hxx>
#include <NXOpen/Features_CustomFeatureBuilder.hxx>
#include <NXOpen/Features_CustomFeatureClass.hxx>
#include <NXOpen/Features_CustomFeatureClassManager.hxx>
#include <NXOpen/Features_CustomFeatureDataCollection.hxx>
#include <NXOpen/Features_CustomTagArrayAttribute.hxx>
#include <NXOpen/Features_CustomStringAttribute.hxx>
#include <NXOpen/Features_FeatureGroup.hxx>
#include <NXOpen/Update.hxx>
#include <memory>
#include <NXOpen/Part.hxx>
#include <NXOpen/BasePart.hxx>
#include <NXOpen/PartCollection.hxx>
#include <NXOpen/NXObjectManager.hxx>
#include <NXOpen/TaggedObject.hxx>
#include <NXOpen/DisplayableObject.hxx>
#include <NXOpen/Body.hxx>
#include <NXOpen/Face.hxx>
#include <NXOpen/Edge.hxx>
#include <NXOpen/Curve.hxx>
#include <NXOpen/ScCollector.hxx>
#include <NXOpen/ScCollectorCollection.hxx>
#include <NXOpen/ScRuleFactory.hxx>
#include <NXOpen/Section.hxx>
#include <NXOpen/ugmath.hxx>
#include <NXOpen/SelectionIntentRule.hxx>
#include <NXOpen/FaceDumbRule.hxx>
#include <NXOpen/EdgeDumbRule.hxx>
#include <NXOpen/CurveDumbRule.hxx>
#include <NXOpen/BodyDumbRule.hxx>
#include <NXOpen/SelectNXObject.hxx>
#include <NXOpen/SelectNXObjectList.hxx>
#include <NXOpen/SelectFace.hxx>
#include <NXOpen/SelectDisplayableObjectList.hxx>
#include <NXOpen/Expression.hxx>
#include <NXOpen/NXString.hxx>
#include <NXOpen/Preferences_PartPreferences.hxx>
#include <NXOpen/Preferences_SheetMetalPreferencesManager.hxx>
#include <NXOpen/Preferences_SheetMetalPreferencesBuilder.hxx>
#include <NXOpen/Features_SheetMetal_ResizeNeutralFactorBuilder.hxx>
#include <NXOpen/GeometricAnalysis_AnalysisManager.hxx>
#include <NXOpen/GeometricAnalysis_AnalysisObjectCollection.hxx>
#include <NXOpen/GeometricAnalysis_AnalysisObjectCollectionEx.hxx>
#include <NXOpen/GeometricAnalysis_CurveCurvatureAnalysisBuilder.hxx>
#include <NXOpen/GeometricAnalysis_ReflectionAnalysisBuilder1.hxx>
#include <NXOpen/GeometricAnalysis_SurfaceContinuityAnalysisBuilder.hxx>
#include <NXOpen/GeometricAnalysis_DeviationGaugeBuilder.hxx>
#include <NXOpen/GeometricUtilities_CombOptionsBuilder.hxx>
#include <NXOpen/GeometricUtilities_CurveRangeBuilder.hxx>
#include <NXOpen/GeometricUtilities_Continuity.hxx>
#include <NXOpen/GeometricUtilities_ControlPoleManagerData.hxx>
#include <NXOpen/GeometricUtilities_BridgeCurveConnectivity.hxx>
#include <NXOpen/GeometricUtilities_DegreesAndSegmentsOrPatchesBuilder.hxx>
#include <NXOpen/Features_FeatureCollection.hxx>
#include <NXOpen/Features_Feature.hxx>
#include <NXOpen/Features_BridgeCurveBuilderEx.hxx>
#include <NXOpen/Features_MatchEdgeBuilder.hxx>
#include <NXOpen/Features_PoleSmoothingBuilder.hxx>
#include <NXOpen/Features_EdgeBlendBuilder.hxx>
#include <NXOpen/Features_ExtractFaceBuilder.hxx>
#include <NXOpen/BodyCollection.hxx>
#include <NXOpen/SectionCollection.hxx>
#include <NXOpen/SectionList.hxx>
#include <NXOpen/Features_ThroughCurvesBuilder1.hxx>
#include <NXOpen/Features_FreeformSurfaceCollection.hxx>
#include <NXOpen/Features_OffsetFaceBuilder.hxx>
#include <NXOpen/Features_TrimExtendBuilder.hxx>
#include <NXOpen/ExpressionCollectorSetList.hxx>
#include <NXOpen/Features_MirrorFeatureBuilder.hxx>
#include <NXOpen/Features_SelectFeatureList.hxx>
#include <NXOpen/PlaneCollection.hxx>
#include <NXOpen/Plane.hxx>
#include <NXOpen/Features_BridgeSurfaceBuilder.hxx>
#include <NXOpen/Features_HealSurfaceBuilder.hxx>
#include <NXOpen/Features_SynchronousEdgeCollection.hxx>
#include <NXOpen/Features_TrimCurveBuilder.hxx>
#include <NXOpen/Features_DraftBuilder.hxx>
#include <NXOpen/ExpressionCollectorSet.hxx>
#include <NXOpen/ScCollectorCollection.hxx>
#include <NXOpen/DirectionCollection.hxx>
#include <NXOpen/Direction.hxx>
#include <NXOpen/Features_PatchBuilder.hxx>
#include <NXOpen/SelectBody.hxx>
#include <NXOpen/SelectDisplayableObject.hxx>
#include <NXOpen/Features_OptimizeFaceBuilder.hxx>
#include <NXOpen/Features_BooleanBuilder.hxx>
#include <NXOpen/GeometricUtilities_BooleanOperation.hxx>

#define OK 0
#define EARG -1
#define ENOTFOUND -2
#define EBUILD -3
#define ENXEXC -4
#define EUNKNOWN -5

// The startup bridge stays loaded. Process tools and their long argument payloads
// are loaded per call so a tested extension can be deployed into a live session.
extern "C" __declspec(dllexport) int ProcessTools(const char *args, char *msg, int msgLen)
{
    auto field = [&](const char *key) {
        std::string source = args ? args : "";
        std::string prefix = std::string(key) + "=";
        size_t start = 0;
        while (start < source.size()) {
            size_t end = source.find_first_of("\r\n", start);
            std::string line = source.substr(start, end == std::string::npos ? end : end - start);
            if (line.compare(0, prefix.size(), prefix) == 0) return line.substr(prefix.size());
            if (end == std::string::npos) break;
            start = end + 1;
        }
        return std::string();
    };
    const auto handler = field("handler");
    const auto payload = field("payload");
    const bool validHandler = !handler.empty() &&
        std::all_of(handler.begin(), handler.end(), [](unsigned char ch) {
            return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
                   (ch >= '0' && ch <= '9') || ch == '_';
        });
    if (!validHandler || payload.empty()) {
        _snprintf_s(msg, msgLen, _TRUNCATE, "Invalid process-tool dispatch");
        return EARG;
    }
    FILE *input = nullptr;
    const int wideCount = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, payload.c_str(), -1, nullptr, 0);
    std::wstring widePayload(wideCount > 0 ? wideCount : 0, L'\0');
    if (wideCount > 0) {
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, payload.c_str(), -1, &widePayload[0], wideCount);
        _wfopen_s(&input, widePayload.c_str(), L"rb");
    }
    if (!input) { _snprintf_s(msg, msgLen, _TRUNCATE, "Cannot read process-tool arguments"); return EARG; }
    fseek(input, 0, SEEK_END);
    const long length = ftell(input);
    rewind(input);
    if (length < 0 || length > 1024 * 1024) {
        fclose(input);
        _snprintf_s(msg, msgLen, _TRUNCATE, "Process-tool arguments exceed 1 MiB");
        return EARG;
    }
    std::string content(static_cast<size_t>(length), '\0');
    const size_t read = fread(&content[0], 1, content.size(), input);
    fclose(input);
    if (read != content.size()) { _snprintf_s(msg, msgLen, _TRUNCATE, "Incomplete process-tool arguments"); return EARG; }
    char root[MAX_PATH] = {};
    if (!GetEnvironmentVariableA("LOCALAPPDATA", root, MAX_PATH)) {
        _snprintf_s(msg, msgLen, _TRUNCATE, "LOCALAPPDATA is unavailable"); return EARG;
    }
    std::string dll = std::string(root) + "\\nx-mcp\\NxProcessTools.dll";
    HMODULE module = LoadLibraryA(dll.c_str());
    if (!module) { _snprintf_s(msg, msgLen, _TRUNCATE, "Cannot load NxProcessTools.dll (%lu)", GetLastError()); return EBUILD; }
    typedef int (*ProcessFunction)(const char *, char *, int);
    auto function = reinterpret_cast<ProcessFunction>(GetProcAddress(module, handler.c_str()));
    int result = ENOTFOUND;
    if (function) result = function(content.c_str(), msg, msgLen);
    else _snprintf_s(msg, msgLen, _TRUNCATE, "Unknown process-tool handler: %s", handler.c_str());
    FreeLibrary(module);
    return result;
}

// ---------------------------------------------------------------- 参数解析
static std::string ArgS(const char *a, const char *key, const char *def)
{
    std::string k = std::string(key) + "=";
    std::string s = a ? a : "";
    size_t p = 0;
    while (p <= s.size())
    {
        size_t e = s.find_first_of("\r\n", p);
        std::string ln = s.substr(p, e == std::string::npos ? std::string::npos : e - p);
        if (ln.size() >= k.size() && ln.compare(0, k.size(), k) == 0)
            return ln.substr(k.size());
        if (e == std::string::npos) break;
        p = e + 1;
    }
    return def ? std::string(def) : std::string();
}

static double ArgD(const char *a, const char *key, double def)
{
    std::string v = ArgS(a, key, "");
    if (v.empty()) return def;
    return atof(v.c_str());
}

static int ArgI(const char *a, const char *key, int def)
{
    std::string v = ArgS(a, key, "");
    if (v.empty()) return def;
    return atoi(v.c_str());
}

// ---------------------------------------------------------------- 对象解析
static tag_t ResolveObj(const char *s)
{
    if (!s || !*s) return NULL_TAG;
    char *endp = NULL;
    long v = strtol(s, &endp, 10);
    if (endp && *endp == 0 && v > 0)
    {
        tag_t t = (tag_t)v;
        int ot = 0, os = 0;
        if (UF_OBJ_ask_type_and_subtype(t, &ot, &os) == 0 && ot != 0) return t;
    }
    tag_t part = UF_PART_ask_display_part();
    if (part == NULL_TAG) return NULL_TAG;
    char nm[256];
    int types[] = { UF_feature_type, UF_line_type, UF_circle_type, UF_conic_type,
                    UF_spline_type, UF_solid_type };
    for (int ti = 0; ti < 6; ti++)
    {
        tag_t obj = NULL_TAG;
        while (UF_OBJ_cycle_objs_in_part(part, types[ti], &obj) == 0 && obj != NULL_TAG)
        {
            nm[0] = 0;
            UF_OBJ_ask_name(obj, nm);
            if (nm[0] && _stricmp(nm, s) == 0) return obj;
        }
    }
    return NULL_TAG;
}

static tag_t ArgTag(const char *a, const char *key)
{
    std::string v = ArgS(a, key, "");
    if (v.empty()) return NULL_TAG;
    return ResolveObj(v.c_str());
}

static void SplitTags(const std::string &s, std::vector<tag_t> &out)
{
    std::string cur;
    for (size_t i = 0; i <= s.size(); i++)
    {
        char c = (i < s.size()) ? s[i] : ',';
        if (c == ',' || c == ';' || c == ' ')
        {
            if (!cur.empty()) { tag_t t = ResolveObj(cur.c_str()); if (t != NULL_TAG) out.push_back(t); cur.clear(); }
        }
        else cur.push_back(c);
    }
}

static void BodyFaces(tag_t body, std::vector<tag_t> &out)
{
    uf_list_p_t fl = NULL;
    if (UF_MODL_ask_body_faces(body, &fl) != 0 || !fl) return;
    int n = 0;
    UF_MODL_ask_list_count(fl, &n);
    for (int i = 0; i < n; i++)
    {
        tag_t f = NULL_TAG;
        if (UF_MODL_ask_list_item(fl, i, &f) == 0 && f != NULL_TAG) out.push_back(f);
    }
    UF_MODL_delete_list(&fl);
}

static int BodyEdgeCount(tag_t body)
{
    uf_list_p_t el = NULL;
    if (UF_MODL_ask_body_edges(body, &el) != 0 || !el) return 0;
    int n = 0;
    UF_MODL_ask_list_count(el, &n);
    UF_MODL_delete_list(&el);
    return n;
}

// 面积最大的面（不限平面），与 nx_orient_max 的判据一致
static tag_t LargestFace(tag_t body, double *areaOut)
{
    std::vector<tag_t> fs;
    BodyFaces(body, fs);
    double best = -1.0;
    tag_t bestF = NULL_TAG;
    for (size_t i = 0; i < fs.size(); i++)
    {
        double umm[4] = {0, 0, 0, 0};
        if (UF_MODL_ask_face_uv_minmax(fs[i], umm) != 0) continue;
        double du = umm[1] - umm[0], dv = umm[3] - umm[2];
        if (du <= 0 || dv <= 0) continue;
        double area = 0.0;
        const int N = 5;
        for (int a = 0; a < N; a++)
            for (int b = 0; b < N; b++)
            {
                double u = umm[0] + du * (a + 0.5) / N;
                double v = umm[2] + dv * (b + 0.5) / N;
                double pt[3] = {0}, d1[3] = {0}, d2[3] = {0};
                double uu[3] = {0}, vv[3] = {0}, nrm[3] = {0}, rad[2] = {0};
                double par[2] = { u, v };
                if (UF_MODL_ask_face_props(fs[i], par, pt, d1, d2, uu, vv, nrm, rad) != 0) continue;
                double cx = d1[1]*d2[2] - d1[2]*d2[1];
                double cy = d1[2]*d2[0] - d1[0]*d2[2];
                double cz = d1[0]*d2[1] - d1[1]*d2[0];
                area += sqrt(cx*cx + cy*cy + cz*cz) * (du/N) * (dv/N);
            }
        if (area > best) { best = area; bestF = fs[i]; }
    }
    if (areaOut) *areaOut = best;
    return bestF;
}

static int FaceCount(tag_t body)
{
    std::vector<tag_t> fs;
    BodyFaces(body, fs);
    return (int)fs.size();
}

// 在面上取一个 UV 网格点阵
static void SampleFaceGrid(tag_t face, int nu, int nv, std::vector<double> &pts)
{
    double umm[4] = {0, 0, 0, 0};
    if (UF_MODL_ask_face_uv_minmax(face, umm) != 0) return;
    double du = umm[1] - umm[0], dv = umm[3] - umm[2];
    if (du <= 0 || dv <= 0) return;
    for (int a = 0; a < nu; a++)
        for (int b = 0; b < nv; b++)
        {
            double u = umm[0] + du * (a + 0.5) / nu;
            double v = umm[2] + dv * (b + 0.5) / nv;
            double pt[3] = {0}, d1[3] = {0}, d2[3] = {0};
            double uu[3] = {0}, vv[3] = {0}, nrm[3] = {0}, rad[2] = {0};
            double par[2] = { u, v };
            if (UF_MODL_ask_face_props(face, par, pt, d1, d2, uu, vv, nrm, rad) != 0) continue;
            pts.push_back(pt[0]); pts.push_back(pt[1]); pts.push_back(pt[2]);
        }
}

// 点到对象的最小距离（object1 传 NULL_TAG 时用 guess1 作为点坐标）
static double PointToObjDist(const double p[3], tag_t obj)
{
    double g1[3] = { p[0], p[1], p[2] };
    double g2[3] = { 0, 0, 0 };
    double d = -1.0;
    double p1[3] = {0}, p2[3] = {0};
    if (UF_MODL_ask_minimum_dist(NULL_TAG, obj, 1, g1, 0, g2, &d, p1, p2) != 0) return -1.0;
    return d;
}

static void SetMsg(char *msg, int msgLen, const char *fmt, ...)
{
    if (!msg || msgLen <= 0) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf_s(msg, (size_t)msgLen, _TRUNCATE, fmt, ap);
    va_end(ap);
}

// 曲线参数范围
static int CurveLimits(tag_t curve, double lim[2])
{
    UF_EVAL_p_t ev = NULL;
    if (UF_EVAL_initialize(curve, &ev) != 0 || !ev) return -1;
    int rc = UF_EVAL_ask_limits(ev, lim);
    UF_EVAL_free(ev);
    return rc;
}

// ---------------------------------------------------------------- 曲线求值
// 关键：UF_EVAL_ask_limits 给的是【归一化】参数，UF_MODL_ask_curve_props 要的是
// 曲线自身参数（圆是 0..2pi）。两者混用会让圆/弧/边的长度和曲率全算错。
// 这里统一用 UF_EVAL_evaluate（自身参数空间）取 r' 和 r''，自己算曲率：
//   k = |r' x r''| / |r'|^3
struct CurveEv
{
    UF_EVAL_p_t ev;
    double lo, hi;
};

static int CurveOpen(tag_t cv, CurveEv &ce)
{
    ce.ev = NULL; ce.lo = 0; ce.hi = 0;
    if (UF_EVAL_initialize(cv, &ce.ev) != 0 || !ce.ev) return -1;
    double lim[2] = {0, 0};
    if (UF_EVAL_ask_limits(ce.ev, lim) != 0) { UF_EVAL_free(ce.ev); ce.ev = NULL; return -1; }
    ce.lo = lim[0]; ce.hi = lim[1];
    return (ce.hi > ce.lo) ? 0 : -1;
}

static void CurveClose(CurveEv &ce)
{
    if (ce.ev) { UF_EVAL_free(ce.ev); ce.ev = NULL; }
}

// 返回点、单位切向、主法向、曲率
static int CurveAt(CurveEv &ce, double t, double p[3], double tanU[3], double pnU[3], double *curv)
{
    double d[6] = {0, 0, 0, 0, 0, 0};
    if (UF_EVAL_evaluate(ce.ev, 2, t, p, d) != 0) return -1;
    double r1[3] = { d[0], d[1], d[2] };
    double r2[3] = { d[3], d[4], d[5] };
    double sp = sqrt(r1[0]*r1[0] + r1[1]*r1[1] + r1[2]*r1[2]);
    if (sp < 1e-12) return -1;
    tanU[0] = r1[0]/sp; tanU[1] = r1[1]/sp; tanU[2] = r1[2]/sp;
    double cr[3] = { r1[1]*r2[2] - r1[2]*r2[1],
                     r1[2]*r2[0] - r1[0]*r2[2],
                     r1[0]*r2[1] - r1[1]*r2[0] };
    double cn = sqrt(cr[0]*cr[0] + cr[1]*cr[1] + cr[2]*cr[2]);
    *curv = cn / (sp * sp * sp);
    double dn = r2[0]*tanU[0] + r2[1]*tanU[1] + r2[2]*tanU[2];
    double pv[3] = { r2[0] - dn*tanU[0], r2[1] - dn*tanU[1], r2[2] - dn*tanU[2] };
    double pn = sqrt(pv[0]*pv[0] + pv[1]*pv[1] + pv[2]*pv[2]);
    if (pn < 1e-12) { pnU[0] = 0; pnU[1] = 0; pnU[2] = 0; }
    else { pnU[0] = pv[0]/pn; pnU[1] = pv[1]/pn; pnU[2] = pv[2]/pn; }
    return 0;
}

// 曲线/边长（按参数均匀采样折线累加，足够算 h 和显示用）
static double CurveLen(tag_t cv)
{
    CurveEv ce;
    if (CurveOpen(cv, ce) != 0) return -1.0;
    double len = 0.0, prev[3] = {0, 0, 0};
    const int N = 48;
    for (int i = 0; i <= N; i++)
    {
        double t = ce.lo + (ce.hi - ce.lo) * (double)i / N;
        double p[3] = {0}, tan[3] = {0}, pn[3] = {0};
        double k = 0.0;
        if (CurveAt(ce, t, p, tan, pn, &k) != 0) continue;
        if (i > 0)
        {
            double dx = p[0]-prev[0], dy = p[1]-prev[1], dz = p[2]-prev[2];
            len += sqrt(dx*dx + dy*dy + dz*dz);
        }
        prev[0]=p[0]; prev[1]=p[1]; prev[2]=p[2];
    }
    CurveClose(ce);
    return len;
}

// =================================================================
// 1. 曲线曲率梳  nx_curvature_comb
//    args: curve=<tag|name> samples=64 comb=1 scale=0
// =================================================================
extern "C" __declspec(dllexport) int CurvatureComb(const char *args, char *msg, int msgLen)
{
    tag_t cv = ArgTag(args, "curve");
    if (cv == NULL_TAG) { SetMsg(msg, msgLen, "找不到曲线（curve=）"); return ENOTFOUND; }
    int n = ArgI(args, "samples", 64);
    if (n < 8) n = 8;
    if (n > 400) n = 400;
    int wantComb = ArgI(args, "comb", 1);
    double scale = ArgD(args, "scale", 0.0);

    CurveEv ce;
    if (CurveOpen(cv, ce) != 0) { SetMsg(msg, msgLen, "取曲线参数范围失败"); return EARG; }

    std::vector<double> curv, sval, pts;
    double maxC = 0.0, sumLen = 0.0;
    double prevP[3] = {0, 0, 0};
    for (int i = 0; i <= n; i++)
    {
        double t = ce.lo + (ce.hi - ce.lo) * (double)i / n;
        double p[3] = {0}, tan[3] = {0}, pn[3] = {0};
        double k = 0.0;
        if (CurveAt(ce, t, p, tan, pn, &k) != 0) continue;
        if (k > maxC) maxC = k;
        if (i > 0)
        {
            double dx = p[0]-prevP[0], dy = p[1]-prevP[1], dz = p[2]-prevP[2];
            sumLen += sqrt(dx*dx + dy*dy + dz*dz);
        }
        prevP[0]=p[0]; prevP[1]=p[1]; prevP[2]=p[2];
        curv.push_back(k);
        pts.push_back(p[0]); pts.push_back(p[1]); pts.push_back(p[2]);
        pts.push_back(pn[0]); pts.push_back(pn[1]); pts.push_back(pn[2]);
        (void)sval;
    }
    CurveClose(ce);
    int m = (int)curv.size();
    if (m < 4) { SetMsg(msg, msgLen, "曲线采样点不足（%d）", m); return EARG; }

    // 波峰 / 低曲率点（拐点候选：按连续低曲率段计数，一段算一个拐点）
    int peaks = 0, lows = 0;
    double lowTol = maxC * 0.05;
    double peakTol = maxC * 0.5;
    double firstLow[3] = {0, 0, 0};
    for (int i = 2; i < m - 2; i++)
    {
        if (!(curv[i] > curv[i-1] && curv[i] > curv[i+1])) continue;
        if (curv[i] <= peakTol) continue;
        // 必须比邻域基线高 10% 才算真波峰（等曲率的圆/弧不应报波峰）
        double nb = 0.0;
        int nn = 0;
        for (int k = i - 2; k <= i + 2; k++)
            if (k != i) { nb += curv[k]; nn++; }
        nb = (nn > 0) ? nb / nn : 0.0;
        if (curv[i] > nb * 1.10) peaks++;
    }
    {
        bool inLow = false;
        for (int i = 0; i < m; i++)
        {
            if (curv[i] < lowTol)
            {
                if (!inLow)
                {
                    lows++;
                    if (lows == 1)
                    { firstLow[0]=pts[i*6]; firstLow[1]=pts[i*6+1]; firstLow[2]=pts[i*6+2]; }
                    inLow = true;
                }
            }
            else inLow = false;
        }
    }

    double minR = (maxC > 1e-12) ? 1.0 / maxC : 0.0;
    if (scale <= 0.0)
        scale = (maxC > 1e-12) ? (0.12 * (sumLen > 1e-6 ? sumLen : 1.0) / maxC) : 1.0;

    // 画梳（线）：沿主法向，长度 ∝ 曲率
    int drew = 0;
    if (wantComb)
    {
        for (int i = 0; i < m; i++)
        {
            double p[3] = { pts[i*6], pts[i*6+1], pts[i*6+2] };
            double nn[3] = { pts[i*6+3], pts[i*6+4], pts[i*6+5] };
            double L = curv[i] * scale;
            if (L < 1e-9) continue;
            UF_CURVE_line_t ln;
            ln.start_point[0] = p[0]; ln.start_point[1] = p[1]; ln.start_point[2] = p[2];
            ln.end_point[0] = p[0] + nn[0]*L;
            ln.end_point[1] = p[1] + nn[1]*L;
            ln.end_point[2] = p[2] + nn[2]*L;
            tag_t line = NULL_TAG;
            if (UF_CURVE_create_line(&ln, &line) == 0 && line != NULL_TAG)
            {
                UF_OBJ_set_layer(line, 210);
                drew++;
            }
        }
        UF_DISP_regenerate_display();
    }

    // 采样表（前 8 个，便于核对）
    char tbl[512] = {0};
    size_t off = 0;
    int show = (m < 8) ? m : 8;
    for (int i = 0; i < show; i++)
    {
        int k = i * (m - 1) / (show - 1 ? show - 1 : 1);
        off += sprintf_s(tbl + off, sizeof(tbl) - off, "%d:%.5f ", k, curv[k]);
        if (off > sizeof(tbl) - 64) break;
    }

    SetMsg(msg, msgLen,
           "curve=%d samples=%d minRadius=%.4f maxCurv=%.6f peaks=%d inflections=%d "
           "length=%.3f scale=%.4f combLines=%d firstLow=(%.3f,%.3f,%.3f) table=%s",
           (int)cv, m, minR, maxC, peaks, lows, sumLen, scale, drew,
           firstLow[0], firstLow[1], firstLow[2], tbl);
    return OK;
}

// =================================================================
// 2. 斑马线/反射分析  nx_zebra
//    args: body=<tag> | faces=a,b,c   lines=0..3 thickness=0..2 orientation=0..2
// =================================================================
extern "C" __declspec(dllexport) int Zebra(const char *args, char *msg, int msgLen)
{
    std::vector<tag_t> faces;
    tag_t body = ArgTag(args, "body");
    if (body != NULL_TAG) BodyFaces(body, faces);
    std::string fl = ArgS(args, "faces", "");
    if (!fl.empty()) SplitTags(fl, faces);
    if (faces.empty()) { SetMsg(msg, msgLen, "没有面（body= 或 faces=）"); return EARG; }

    int nLines = ArgI(args, "lines", 1);
    int thick = ArgI(args, "thickness", 1);
    int orient = ArgI(args, "orientation", 0);

    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        NXOpen::GeometricAnalysis::ReflectionAnalysisBuilder1 *b =
            work->AnalysisManager()->AnalysisObjects()->AnalysisObjectsEx()->CreateReflectionAnalysisBuilder1(NULL);
        if (!b) { SetMsg(msg, msgLen, "创建 ReflectionAnalysisBuilder1 失败"); return EBUILD; }

        b->SetType(NXOpen::GeometricAnalysis::ReflectionAnalysisBuilder1::TypesLineImages);
        if (nLines >= 0 && nLines <= 4)
            b->SetLineNumber((NXOpen::GeometricAnalysis::ReflectionAnalysisBuilder1::NumberOfLinesOptions)nLines);
        if (thick >= 0 && thick <= 2)
            b->SetLineThickness((NXOpen::GeometricAnalysis::ReflectionAnalysisBuilder1::LineThicknessType)thick);
        if (orient >= 0 && orient <= 2)
            b->SetLineOrientation((NXOpen::GeometricAnalysis::ReflectionAnalysisBuilder1::LineOrientationType)orient);

        int added = 0;
        for (size_t i = 0; i < faces.size(); i++)
        {
            NXOpen::TaggedObject *o = NXOpen::NXObjectManager::Get(faces[i]);
            NXOpen::Face *f = dynamic_cast<NXOpen::Face *>(o);
            if (!f) continue;
            b->Faces()->Add(f);
            added++;
        }
        if (added == 0) { b->Destroy(); SetMsg(msg, msgLen, "没有有效的面"); return EARG; }

        b->Commit();
        b->Destroy();
        SetMsg(msg, msgLen, "zebra ok faces=%d lines=%d thickness=%d orientation=%d", added, nLines, thick, orient);
        return OK;
    }
    catch (NXOpen::NXException &e)
    {
        SetMsg(msg, msgLen, "NXOpen 异常: %s", e.Message());
        return ENXEXC;
    }
    catch (...) { SetMsg(msg, msgLen, "未知异常"); return EUNKNOWN; }
}

// =================================================================
// 3. 边缘连续性检查  nx_continuity_check
//    args: edge=<tag> [face1=] [face2=] samples=32
//    自算 G0(mm) / G1(deg) / G2(1/mm)，并建 SurfaceContinuityAnalysis 显示对象
// =================================================================
static void FacePropsAt(tag_t face, const double p[3], double outP[3], double outN[3], int *ok)
{
    *ok = 0;
    double par[2] = {0, 0}, fp[3] = {0, 0, 0};
    if (UF_MODL_ask_face_parm_2(face, (double *)p, par, fp) != 0) return;
    double pt[3] = {0}, d1[3] = {0}, d2[3] = {0};
    double uu[3] = {0}, vv[3] = {0}, nrm[3] = {0}, rad[2] = {0};
    if (UF_MODL_ask_face_props(face, par, pt, d1, d2, uu, vv, nrm, rad) != 0) return;
    outP[0]=pt[0]; outP[1]=pt[1]; outP[2]=pt[2];
    double ln = sqrt(nrm[0]*nrm[0] + nrm[1]*nrm[1] + nrm[2]*nrm[2]);
    if (ln < 1e-12) { outN[0]=0; outN[1]=0; outN[2]=1; }
    else { outN[0]=nrm[0]/ln; outN[1]=nrm[1]/ln; outN[2]=nrm[2]/ln; }
    *ok = 1;
}

// 沿面内 d 方向的法曲率（二阶差分）
static double NormalCurvature(tag_t face, const double P[3], const double d[3], const double n[3], double h)
{
    double q1[3] = { P[0]+d[0]*h, P[1]+d[1]*h, P[2]+d[2]*h };
    double q2[3] = { P[0]-d[0]*h, P[1]-d[1]*h, P[2]-d[2]*h };
    double pp[3], nn[3]; int ok = 0;
    FacePropsAt(face, q1, pp, nn, &ok);
    if (!ok) return 0.0;
    double a[3] = { pp[0], pp[1], pp[2] };
    FacePropsAt(face, q2, pp, nn, &ok);
    if (!ok) return 0.0;
    double b[3] = { pp[0], pp[1], pp[2] };
    double w[3] = { a[0]+b[0]-2*P[0], a[1]+b[1]-2*P[1], a[2]+b[2]-2*P[2] };
    double dn = w[0]*n[0] + w[1]*n[1] + w[2]*n[2];
    return 2.0 * dn / (h * h);
}

extern "C" __declspec(dllexport) int ContinuityCheck(const char *args, char *msg, int msgLen)
{
    tag_t edge = ArgTag(args, "edge");
    if (edge == NULL_TAG) { SetMsg(msg, msgLen, "找不到边（edge=）"); return ENOTFOUND; }
    int ns = ArgI(args, "samples", 32);
    if (ns < 5) ns = 5;
    if (ns > 200) ns = 200;

    std::vector<tag_t> faces;
    tag_t f1 = ArgTag(args, "face1");
    tag_t f2 = ArgTag(args, "face2");
    if (f1 != NULL_TAG && f2 != NULL_TAG) { faces.push_back(f1); faces.push_back(f2); }
    else
    {
        uf_list_p_t fl = NULL;
        if (UF_MODL_ask_edge_faces(edge, &fl) != 0 || !fl)
        { SetMsg(msg, msgLen, "取边的邻面失败"); return EARG; }
        int n = 0;
        UF_MODL_ask_list_count(fl, &n);
        for (int i = 0; i < n; i++)
        {
            tag_t f = NULL_TAG;
            if (UF_MODL_ask_list_item(fl, i, &f) == 0 && f != NULL_TAG) faces.push_back(f);
        }
        UF_MODL_delete_list(&fl);
    }
    if (faces.size() < 2) { SetMsg(msg, msgLen, "这条边只有 %d 个邻面，无法做连续性检查", (int)faces.size()); return EARG; }

    CurveEv ce;
    if (CurveOpen(edge, ce) != 0) { SetMsg(msg, msgLen, "取边参数范围失败"); return EARG; }
    double edgeLen = CurveLen(edge);
    if (edgeLen <= 1e-6) edgeLen = 10.0;

    double maxG0 = 0.0, maxG1 = 0.0, maxG2 = 0.0, sumG1 = 0.0, sumG2 = 0.0;
    int cnt = 0;
    double worstG1P[3] = {0, 0, 0}, worstG2P[3] = {0, 0, 0};

    for (int i = 0; i <= ns; i++)
    {
        double t = ce.lo + (ce.hi - ce.lo) * (double)i / ns;
        double P[3] = {0}, tv[3] = {0}, pnv[3] = {0};
        double ck = 0.0;
        if (CurveAt(ce, t, P, tv, pnv, &ck) != 0) continue;

        double p1[3], n1[3], p2[3], n2[3];
        int o1 = 0, o2 = 0;
        FacePropsAt(faces[0], P, p1, n1, &o1);
        FacePropsAt(faces[1], P, p2, n2, &o2);
        if (!o1 || !o2) continue;

        double g0 = sqrt((p1[0]-p2[0])*(p1[0]-p2[0]) + (p1[1]-p2[1])*(p1[1]-p2[1]) + (p1[2]-p2[2])*(p1[2]-p2[2]));
        if (g0 > maxG0) maxG0 = g0;

        double dot = n1[0]*n2[0] + n1[1]*n2[1] + n1[2]*n2[2];
        if (dot > 1.0) dot = 1.0;
        if (dot < -1.0) dot = -1.0;
        double ang = acos(dot) * 180.0 / 3.14159265358979323846;
        // 法向可能整体反向（片体），按锐角比较
        if (ang > 90.0) ang = 180.0 - ang;
        sumG1 += ang;
        if (ang > maxG1) { maxG1 = ang; worstG1P[0]=P[0]; worstG1P[1]=P[1]; worstG1P[2]=P[2]; }

        // 跨边方向的法曲率差（h 按边长自适应，太小会吃到数值噪声）
        double h = edgeLen / 500.0;
        if (h < 0.02) h = 0.02;
        if (h > 1.0) h = 1.0;
        double d1[3] = { n1[1]*tv[2]-n1[2]*tv[1], n1[2]*tv[0]-n1[0]*tv[2], n1[0]*tv[1]-n1[1]*tv[0] };
        double dl = sqrt(d1[0]*d1[0]+d1[1]*d1[1]+d1[2]*d1[2]);
        if (dl < 1e-12) continue;
        d1[0]/=dl; d1[1]/=dl; d1[2]/=dl;
        double d2[3] = { n2[1]*tv[2]-n2[2]*tv[1], n2[2]*tv[0]-n2[0]*tv[2], n2[0]*tv[1]-n2[1]*tv[0] };
        double dl2 = sqrt(d2[0]*d2[0]+d2[1]*d2[1]+d2[2]*d2[2]);
        if (dl2 < 1e-12) continue;
        d2[0]/=dl2; d2[1]/=dl2; d2[2]/=dl2;

        double k1 = NormalCurvature(faces[0], p1, d1, n1, h);
        double k2 = NormalCurvature(faces[1], p2, d2, n2, h);
        double g2 = fabs(k1 - k2);
        sumG2 += g2;
        if (g2 > maxG2) { maxG2 = g2; worstG2P[0]=P[0]; worstG2P[1]=P[1]; worstG2P[2]=P[2]; }
        cnt++;
    }
    CurveClose(ce);
    if (cnt == 0) { SetMsg(msg, msgLen, "采样失败，没有有效点"); return EARG; }

    // 显示对象（失败不影响数值结论）
    int disp = 0;
    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        NXOpen::GeometricAnalysis::SurfaceContinuityAnalysisBuilder *b =
            work->AnalysisManager()->AnalysisObjects()->CreateSurfaceContinuityAnalysisBuilder(NULL);
        if (b)
        {
            NXOpen::TaggedObject *o1 = NXOpen::NXObjectManager::Get(faces[0]);
            NXOpen::TaggedObject *o2 = NXOpen::NXObjectManager::Get(faces[1]);
            NXOpen::NXObject *n1 = dynamic_cast<NXOpen::NXObject *>(o1);
            NXOpen::NXObject *n2 = dynamic_cast<NXOpen::NXObject *>(o2);
            if (n1) b->FirstEdge()->Add(n1);
            if (n2) b->SecondEdge()->Add(n2);
            b->SetCurvatureCheck(NXOpen::GeometricAnalysis::SurfaceContinuityAnalysisBuilder::CurvatureTypeSectional);
            b->Commit();
            b->Destroy();
            disp = 1;
        }
    }
    catch (...) { disp = 0; }

    SetMsg(msg, msgLen,
           "edge=%d faces=%d,%d samples=%d G0max=%.6fmm G1max=%.4fdeg G1avg=%.4fdeg "
           "G2max=%.6f1/mm G2avg=%.6f1/mm display=%d worstG1=(%.3f,%.3f,%.3f) worstG2=(%.3f,%.3f,%.3f)",
           (int)edge, (int)faces[0], (int)faces[1], cnt,
           maxG0, maxG1, sumG1/cnt, maxG2, sumG2/cnt, disp,
           worstG1P[0], worstG1P[1], worstG1P[2], worstG2P[0], worstG2P[1], worstG2P[2]);
    return OK;
}

// =================================================================
// 4. 偏差分析  nx_deviation
//    args: target=<body|faces> ref=<body|faces> samples=200 tol=0.05
// =================================================================
static int DeviationCore(std::vector<tag_t> &targetFaces, tag_t ref, int samples, double tol,
                         double *maxD, double *avgD, double *rmsD, double *minD,
                         int *overCnt, double worst[3], int *ptCnt)
{
    if (targetFaces.empty()) return -1;
    // 关键：ref 必须是几何对象。传特征 tag 进去会让 NX 解引用非法指针直接内存违例。
    {
        int ot = 0, os = 0;
        if (UF_OBJ_ask_type_and_subtype(ref, &ot, &os) != 0 || ot == 0) return -3;
        bool okType = (ot == UF_solid_type) || (ot == UF_line_type) || (ot == UF_circle_type)
                      || (ot == UF_conic_type) || (ot == UF_spline_type);
        if (!okType) return -3;
    }
    int perFace = samples / (int)targetFaces.size();
    if (perFace < 9) perFace = 9;
    int g = (int)sqrt((double)perFace);
    if (g < 3) g = 3;
    std::vector<double> ds;
    double worstV = -1.0;
    for (size_t fi = 0; fi < targetFaces.size(); fi++)
    {
        std::vector<double> pts;
        SampleFaceGrid(targetFaces[fi], g, g, pts);
        for (size_t k = 0; k + 2 < pts.size(); k += 3)
        {
            double p[3] = { pts[k], pts[k+1], pts[k+2] };
            double d = PointToObjDist(p, ref);
            if (d < 0) continue;
            ds.push_back(d);
            if (d > worstV) { worstV = d; worst[0]=p[0]; worst[1]=p[1]; worst[2]=p[2]; }
        }
    }
    if (ds.empty()) return -2;
    double mx = 0, mn = 1e30, sum = 0, sq = 0;
    int over = 0;
    for (size_t i = 0; i < ds.size(); i++)
    {
        if (ds[i] > mx) mx = ds[i];
        if (ds[i] < mn) mn = ds[i];
        sum += ds[i];
        sq += ds[i]*ds[i];
        if (ds[i] > tol) over++;
    }
    *maxD = mx; *minD = mn; *avgD = sum / ds.size();
    *rmsD = sqrt(sq / ds.size());
    *overCnt = over;
    *ptCnt = (int)ds.size();
    return 0;
}

extern "C" __declspec(dllexport) int Deviation(const char *args, char *msg, int msgLen)
{
    std::vector<tag_t> tf;
    tag_t tb = ArgTag(args, "target");
    if (tb != NULL_TAG) BodyFaces(tb, tf);
    std::string tfs = ArgS(args, "tfaces", "");
    if (!tfs.empty()) SplitTags(tfs, tf);

    tag_t ref = ArgTag(args, "ref");
    if (ref == NULL_TAG) { SetMsg(msg, msgLen, "找不到参照对象（ref=）"); return ENOTFOUND; }
    if (tf.empty()) { SetMsg(msg, msgLen, "没有目标面（target= 或 tfaces=）"); return EARG; }

    int samples = ArgI(args, "samples", 200);
    double tol = ArgD(args, "tol", 0.05);
    double mx = 0, av = 0, rms = 0, mn = 0;
    int over = 0, cnt = 0;
    double worst[3] = {0, 0, 0};
    int rc = DeviationCore(tf, ref, samples, tol, &mx, &av, &rms, &mn, &over, worst, &cnt);
    if (rc == -1) { SetMsg(msg, msgLen, "目标面为空"); return EARG; }
    if (rc == -2) { SetMsg(msg, msgLen, "距离计算全部失败"); return EARG; }
    if (rc == -3) { SetMsg(msg, msgLen, "ref 不是几何对象（需要实体/片体/面/边/曲线，不能传特征 tag）"); return EARG; }

    // 显示对象
    int disp = 0;
    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        NXOpen::GeometricAnalysis::DeviationGaugeBuilder *b =
            work->AnalysisManager()->AnalysisObjects()->CreateDeviationGaugeBuilder(NULL);
        if (b)
        {
            for (size_t i = 0; i < tf.size() && i < 20; i++)
            {
                NXOpen::TaggedObject *o = NXOpen::NXObjectManager::Get(tf[i]);
                NXOpen::NXObject *no = dynamic_cast<NXOpen::NXObject *>(o);
                if (no) b->TargetObjects()->Add(no);
            }
            NXOpen::TaggedObject *ro = NXOpen::NXObjectManager::Get(ref);
            NXOpen::NXObject *nr = dynamic_cast<NXOpen::NXObject *>(ro);
            if (nr) b->ReferenceObjects()->Add(nr);
            b->SetOuterTolerance(tol);
            b->SetInnerTolerance(tol * 0.5);
            b->Commit();
            b->Destroy();
            disp = 1;
        }
    }
    catch (...) { disp = 0; }

    SetMsg(msg, msgLen,
           "target=%d faces=%d ref=%d points=%d max=%.5fmm avg=%.5fmm rms=%.5fmm min=%.5fmm "
           "tol=%.4f over=%d pass=%d display=%d worst=(%.3f,%.3f,%.3f)",
           (int)tb, (int)tf.size(), (int)ref, cnt, mx, av, rms, mn, tol, over,
           (over == 0) ? 1 : 0, disp, worst[0], worst[1], worst[2]);
    return OK;
}

// =================================================================
// 5. 光顺极点  nx_smooth_pole
//    args: face=<tag> factor=50 percent=100 poles="1,2,3"
// =================================================================
extern "C" __declspec(dllexport) int SmoothPole(const char *args, char *msg, int msgLen)
{
    tag_t face = ArgTag(args, "face");
    if (face == NULL_TAG) { SetMsg(msg, msgLen, "找不到面（face=）"); return ENOTFOUND; }
    int factor = ArgI(args, "factor", 50);
    int percent = ArgI(args, "percent", 100);
    std::string ps = ArgS(args, "poles", "");

    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        NXOpen::TaggedObject *o = NXOpen::NXObjectManager::Get(face);
        NXOpen::Face *nf = dynamic_cast<NXOpen::Face *>(o);
        if (!nf) { SetMsg(msg, msgLen, "tag=%d 不是面", (int)face); return EARG; }

        // 极点光顺只对 B 曲面（type=43 参数化面）有意义。
        // 圆柱/圆锥/球/环/平面/过渡面都是解析面，没有控制极点；
        // 直接丢给 PoleSmoothingBuilder 会让 NX 内部访问违例（实测崩过）。
        int ftype = 0;
        if (UF_MODL_ask_face_type(face, &ftype) != 0)
        { SetMsg(msg, msgLen, "取面类型失败（face=%d）", (int)face); return EARG; }
        if (ftype != 43)   // 43 = UF_MODL_PARAMETRIC_FACE（B 曲面）
        {
            SetMsg(msg, msgLen,
                   "面 %d 是解析面（type=%d：16圆柱/17圆锥/18球/19环/20扫掠/22平面/23过渡），"
                   "没有控制极点，无法光顺极点。请先用 nx_extract_sheet 抽成 B 曲面片体再试。",
                   (int)face, ftype);
            return EARG;
        }

        NXOpen::Features::PoleSmoothingBuilder *b = work->Features()->CreatePoleSmoothingBuilder(NULL);
        if (!b) { SetMsg(msg, msgLen, "创建 PoleSmoothingBuilder 失败"); return EBUILD; }

        b->TargetFace()->SetValue(nf);
        b->SetSmoothingFactor(factor);
        b->SetModificationPercentage(percent);
        b->SetMoveOnlySelectedPoles(false);   // 全极点光顺（SelectedPoles 无对应 setter，别硬调）

        int npole = 0;
        if (!ps.empty())
        {
            // poles 参数保留兼容：当前 NXOpen 版本没有 SetSelectedPolesIndex，
            // 只统计个数并在返回里注明未生效，避免误以为只动了指定排。
            std::string cur;
            for (size_t i = 0; i <= ps.size(); i++)
            {
                char c = (i < ps.size()) ? ps[i] : ',';
                if (c == ',' || c == ' ' || c == ';')
                { if (!cur.empty()) { npole++; cur.clear(); } }
                else cur.push_back(c);
            }
        }

        NXOpen::Features::Feature *feat = b->CommitFeature();
        b->Destroy();
        SetMsg(msg, msgLen, "smoothPole ok face=%d factor=%d percent=%d poles=%d feature=%d",
               (int)face, factor, percent, npole, feat ? (int)feat->Tag() : 0);
        return OK;
    }
    catch (NXOpen::NXException &e) { SetMsg(msg, msgLen, "NXOpen 异常: %s", e.Message()); return ENXEXC; }
    catch (...) { SetMsg(msg, msgLen, "未知异常"); return EUNKNOWN; }
}

// =================================================================
// 6. 拟合曲面第一步：抽等参截面线  nx_fit_surface
//    args: body=<tag> ncurves=6 samples=25 deg=3 dir=u
//    只抽线并命名 fit_iso_0..N，建面由 MCP 层接着调 nx_grid 完成
// =================================================================
extern "C" __declspec(dllexport) int FitIsoCurves(const char *args, char *msg, int msgLen)
{
    tag_t body = ArgTag(args, "body");
    if (body == NULL_TAG) { SetMsg(msg, msgLen, "找不到体（body=）"); return ENOTFOUND; }
    int ncurves = ArgI(args, "ncurves", 6);
    int samples = ArgI(args, "samples", 25);
    int deg = ArgI(args, "deg", 3);
    std::string dir = ArgS(args, "dir", "u");
    if (ncurves < 2) ncurves = 2;
    if (ncurves > 40) ncurves = 40;
    if (samples < 4) samples = 4;
    if (samples > 200) samples = 200;
    if (deg < 1) deg = 1;
    if (deg > 5) deg = 5;

    double area = 0.0;
    tag_t face = LargestFace(body, &area);
    if (face == NULL_TAG) { SetMsg(msg, msgLen, "体内没有可用面"); return EARG; }

    double umm[4] = {0, 0, 0, 0};
    if (UF_MODL_ask_face_uv_minmax(face, umm) != 0) { SetMsg(msg, msgLen, "取面 UV 范围失败"); return EARG; }
    double du = umm[1] - umm[0], dv = umm[3] - umm[2];
    if (du <= 0 || dv <= 0) { SetMsg(msg, msgLen, "面 UV 范围异常"); return EARG; }

    bool alongU = (dir.empty() || dir[0] == 'u' || dir[0] == 'U');
    std::vector<tag_t> curves;
    for (int c = 0; c < ncurves; c++)
    {
        double f = (ncurves == 1) ? 0.5 : (double)c / (ncurves - 1);
        std::vector<UF_CURVE_pt_slope_crvatr_t> pd(samples);
        memset(&pd[0], 0, sizeof(UF_CURVE_pt_slope_crvatr_t) * samples);
        int got = 0;
        for (int i = 0; i < samples; i++)
        {
            double t = (double)i / (samples - 1);
            double u = alongU ? (umm[0] + du * t) : (umm[0] + du * f);
            double v = alongU ? (umm[2] + dv * f) : (umm[2] + dv * t);
            double pt[3] = {0}, d1[3] = {0}, d2[3] = {0};
            double uu[3] = {0}, vv[3] = {0}, nrm[3] = {0}, rad[2] = {0};
            double par[2] = { u, v };
            if (UF_MODL_ask_face_props(face, par, pt, d1, d2, uu, vv, nrm, rad) != 0) continue;
            pd[got].point[0] = pt[0]; pd[got].point[1] = pt[1]; pd[got].point[2] = pt[2];
            pd[got].slope_type = UF_CURVE_SLOPE_AUTO;
            got++;
        }
        if (got < 2) continue;
        tag_t sp = NULL_TAG;
        int d = deg;
        if (d >= got) d = got - 1;
        std::vector<double> prm(got);
        for (int q = 0; q < got; q++) prm[q] = (double)q;
        for (int q = 0; q < got; q++)
        { pd[q].slope_type = UF_CURVE_SLOPE_AUTO; pd[q].crvatr_type = UF_CURVE_CRVATR_NONE; }
        if (UF_CURVE_create_spline_thru_pts(d, 0, got, &pd[0], &prm[0], 0, &sp) == 0 && sp != NULL_TAG)
        {
            char nm[64];
            sprintf_s(nm, sizeof(nm), "fit_iso_%d", c);
            UF_OBJ_set_name(sp, nm);
            curves.push_back(sp);
        }
    }
    if (curves.size() < 2)
    { SetMsg(msg, msgLen, "截面样条生成不足（%d）", (int)curves.size()); return EARG; }

    // 只负责“抽等参截面线”，建面交给 MCP 层调 nx_grid（UF 的 thru_curves 在
    // 截面方向不一致时会直接内存违例，不是返回错误码，故这里不再碰它）。
    std::string names;
    for (size_t i = 0; i < curves.size(); i++)
    {
        char nm[64];
        sprintf_s(nm, sizeof(nm), "fit_iso_%d", (int)i);
        UF_OBJ_set_name(curves[i], nm);
        if (!names.empty()) names += ",";
        names += nm;
    }

    UF_MODL_update();
    SetMsg(msg, msgLen,
           "fitIsoCurves ok face=%d area=%.2f iso=%d deg=%d dir=%s curves=%s",
           (int)face, area, (int)curves.size(), deg, alongU ? "u" : "v", names.c_str());
    return OK;
}

// =================================================================
// 7. 桥接曲线 G2  nx_bridge_curve_g2
//    args: c1=<tag> c2=<tag> cont=1|2|3 (G1/G2/G3) shape=0..2
// =================================================================
extern "C" __declspec(dllexport) int BridgeCurveG2(const char *args, char *msg, int msgLen)
{
    tag_t c1 = ArgTag(args, "c1");
    tag_t c2 = ArgTag(args, "c2");
    if (c1 == NULL_TAG || c2 == NULL_TAG) { SetMsg(msg, msgLen, "找不到曲线 c1/c2"); return ENOTFOUND; }
    int cont = ArgI(args, "cont", 2);
    if (cont < 1) cont = 1;
    if (cont > 3) cont = 3;

    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        NXOpen::TaggedObject *o1 = NXOpen::NXObjectManager::Get(c1);
        NXOpen::TaggedObject *o2 = NXOpen::NXObjectManager::Get(c2);
        NXOpen::NXObject *n1 = dynamic_cast<NXOpen::NXObject *>(o1);
        NXOpen::NXObject *n2 = dynamic_cast<NXOpen::NXObject *>(o2);
        if (!n1 || !n2) { SetMsg(msg, msgLen, "曲线对象无效"); return EARG; }

        NXOpen::Features::BridgeCurveBuilderEx *b = work->Features()->CreateBridgeCurveBuilderEx(NULL);
        if (!b) { SetMsg(msg, msgLen, "创建 BridgeCurveBuilderEx 失败"); return EBUILD; }

        NXOpen::Curve *nc1 = dynamic_cast<NXOpen::Curve *>(n1);
        NXOpen::Curve *nc2 = dynamic_cast<NXOpen::Curve *>(n2);
        if (!nc1 || !nc2) { b->Destroy(); SetMsg(msg, msgLen, "c1/c2 不是曲线（需 spline/line/arc）"); return EARG; }

        std::vector<NXOpen::Curve *> v1, v2;
        v1.push_back(nc1);
        v2.push_back(nc2);
        std::vector<NXOpen::SelectionIntentRule *> r1, r2;
        r1.push_back(work->ScRuleFactory()->CreateRuleCurveDumb(v1));
        r2.push_back(work->ScRuleFactory()->CreateRuleCurveDumb(v2));

        b->SetStartObjectType(NXOpen::Features::BridgeCurveBuilderEx::StartObjectTypesSection);
        b->StartSection()->AddToSection(r1, n1, NULL, NULL, NXOpen::Point3d(0, 0, 0),
                                        NXOpen::Section::ModeCreate);
        b->SetEndObjectType(NXOpen::Features::BridgeCurveBuilderEx::EndObjectTypesSection);
        b->EndSection()->AddToSection(r2, n2, NULL, NULL, NXOpen::Point3d(0, 0, 0),
                                      NXOpen::Section::ModeCreate);

        NXOpen::GeometricUtilities::Continuity::ContinuityTypes ct =
            NXOpen::GeometricUtilities::Continuity::ContinuityTypesG2;
        if (cont == 1) ct = NXOpen::GeometricUtilities::Continuity::ContinuityTypesG1;
        if (cont == 3) ct = NXOpen::GeometricUtilities::Continuity::ContinuityTypesG3;
        b->StartConnectivity()->Continuity()->SetContinuityType(ct);
        b->EndConnectivity()->Continuity()->SetContinuityType(ct);
        b->SetShapeControlMethod(NXOpen::Features::BridgeCurveBuilderEx::ShapeControlMethodsDepthSkew);

        NXOpen::Features::Feature *feat = b->CommitFeature();
        b->Destroy();
        SetMsg(msg, msgLen, "bridgeCurve ok c1=%d c2=%d continuity=G%d feature=%d",
               (int)c1, (int)c2, cont + 0, feat ? (int)feat->Tag() : 0);
        return OK;
    }
    catch (NXOpen::NXException &e) { SetMsg(msg, msgLen, "NXOpen 异常: %s", e.Message()); return ENXEXC; }
    catch (...) { SetMsg(msg, msgLen, "未知异常"); return EUNKNOWN; }
}

// =================================================================
// 8. 匹配边  nx_match_edge
//    args: edge=<tag> target=<face tag> cont=1|2|3 keep=1
// =================================================================
extern "C" __declspec(dllexport) int MatchEdge(const char *args, char *msg, int msgLen)
{
    tag_t edge = ArgTag(args, "edge");
    tag_t target = ArgTag(args, "target");
    if (edge == NULL_TAG) { SetMsg(msg, msgLen, "找不到边（edge=）"); return ENOTFOUND; }
    if (target == NULL_TAG) { SetMsg(msg, msgLen, "找不到目标面（target=）"); return ENOTFOUND; }
    int cont = ArgI(args, "cont", 2);
    if (cont < 1) cont = 1;
    if (cont > 3) cont = 3;
    std::string ty = ArgS(args, "type", "edge");   // edge|face|curve

    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        NXOpen::TaggedObject *eo = NXOpen::NXObjectManager::Get(edge);
        NXOpen::TaggedObject *to = NXOpen::NXObjectManager::Get(target);
        NXOpen::NXObject *ne = dynamic_cast<NXOpen::NXObject *>(eo);
        NXOpen::DisplayableObject *nt = dynamic_cast<NXOpen::DisplayableObject *>(to);
        if (!ne || !nt) { SetMsg(msg, msgLen, "边或目标面对象无效"); return EARG; }

        NXOpen::Features::MatchEdgeBuilder *b = work->Features()->CreateMatchEdgeBuilder(NULL);
        if (!b) { SetMsg(msg, msgLen, "创建 MatchEdgeBuilder 失败"); return EBUILD; }

        b->ObjectToEdit()->SetValue(ne);
        b->TargetObjects()->Add(nt);
        b->SetType(ty.empty() || ty[0] == 'e' ? NXOpen::Features::MatchEdgeBuilder::TypesMatchEdgeToEdge
                 : ty[0] == 'f'              ? NXOpen::Features::MatchEdgeBuilder::TypesMatchEdgeToFace
                                             : NXOpen::Features::MatchEdgeBuilder::TypesMatchEdgeToCurve);
        // copy=1：生成新面而不是替换原始面（原始面被下游特征占用时会报
        // "Original face can not be replaced"）
        b->SetCreateCopy(ArgI(args, "copy", 0) != 0);
        b->SetG0Continuity(cont >= 0);
        b->SetG1Continuity(cont >= 1);
        b->SetG2Continuity(cont >= 2);
        b->SetG3Continuity(cont >= 3);

        NXOpen::Features::Feature *feat = b->CommitFeature();
        b->Destroy();
        SetMsg(msg, msgLen, "matchEdge ok edge=%d target=%d continuity=G%d feature=%d",
               (int)edge, (int)target, cont, feat ? (int)feat->Tag() : 0);
        return OK;
    }
    catch (NXOpen::NXException &e) { SetMsg(msg, msgLen, "NXOpen 异常: %s", e.Message()); return ENXEXC; }
    catch (...) { SetMsg(msg, msgLen, "未知异常"); return EUNKNOWN; }
}

// =================================================================
// 9. 可变半径倒圆  nx_blend_variable
//    args: edge=<tag> pts="p1,r1;p2,r2;..."  (p 为沿边弧长百分比 0-100)
// =================================================================
extern "C" __declspec(dllexport) int BlendVariable(const char *args, char *msg, int msgLen)
{
    tag_t edge = ArgTag(args, "edge");
    if (edge == NULL_TAG) { SetMsg(msg, msgLen, "找不到边（edge=）"); return ENOTFOUND; }
    std::string pts = ArgS(args, "pts", "");
    if (pts.empty()) { SetMsg(msg, msgLen, "需要 pts=\"p1,r1;p2,r2\""); return EARG; }

    std::vector<double> pv, rv;
    {
        std::string cur;
        std::vector<std::string> items;
        for (size_t i = 0; i <= pts.size(); i++)
        {
            char c = (i < pts.size()) ? pts[i] : ';';
            if (c == ';') { if (!cur.empty()) { items.push_back(cur); cur.clear(); } }
            else cur.push_back(c);
        }
        for (size_t i = 0; i < items.size(); i++)
        {
            size_t cm = items[i].find(',');
            if (cm == std::string::npos) continue;
            pv.push_back(atof(items[i].substr(0, cm).c_str()));
            rv.push_back(atof(items[i].substr(cm + 1).c_str()));
        }
    }
    if (pv.size() < 2) { SetMsg(msg, msgLen, "至少需要 2 个半径控制点"); return EARG; }

    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        NXOpen::TaggedObject *eo = NXOpen::NXObjectManager::Get(edge);
        NXOpen::Edge *ne = dynamic_cast<NXOpen::Edge *>(eo);
        if (!ne) { SetMsg(msg, msgLen, "tag=%d 不是边", (int)edge); return EARG; }

        NXOpen::Features::EdgeBlendBuilder *b = work->Features()->CreateEdgeBlendBuilder(NULL);
        if (!b) { SetMsg(msg, msgLen, "创建 EdgeBlendBuilder 失败"); return EBUILD; }

        std::vector<NXOpen::Edge *> ev;
        ev.push_back(ne);
        NXOpen::EdgeDumbRule *rule = work->ScRuleFactory()->CreateRuleEdgeDumb(ev);
        NXOpen::ScCollector *coll = work->ScCollectors()->CreateCollector();
        std::vector<NXOpen::SelectionIntentRule *> rules;
        rules.push_back(rule);
        coll->ReplaceRules(rules, false);
        b->AddChainset(coll, "1.0");

        for (size_t i = 0; i < pv.size(); i++)
        {
            char sp[32], sr[32];
            sprintf_s(sp, sizeof(sp), "%.4f", pv[i]);
            sprintf_s(sr, sizeof(sr), "%.4f", rv[i]);
            b->AddVariableRadiusDataNew(ne, sp, sr, NULL, false);
        }

        NXOpen::Features::Feature *feat = b->CommitFeature();
        b->Destroy();
        SetMsg(msg, msgLen, "blendVariable ok edge=%d points=%d feature=%d",
               (int)edge, (int)pv.size(), feat ? (int)feat->Tag() : 0);
        return OK;
    }
    catch (NXOpen::NXException &e) { SetMsg(msg, msgLen, "NXOpen 异常: %s", e.Message()); return ENXEXC; }
    catch (...) { SetMsg(msg, msgLen, "未知异常"); return EUNKNOWN; }
}

// =================================================================
// 10. 变距偏置曲线  nx_offset_curve_variable
//     args: curve=<tag> pts="p1,d1;p2,d2;..."  samples=40
//     按点逐段偏置后连成样条（UF 的 offset 只支持等距）
// =================================================================
extern "C" __declspec(dllexport) int OffsetCurveVariable(const char *args, char *msg, int msgLen)
{
    tag_t cv = ArgTag(args, "curve");
    if (cv == NULL_TAG) { SetMsg(msg, msgLen, "找不到曲线（curve=）"); return ENOTFOUND; }
    std::string pts = ArgS(args, "pts", "");
    if (pts.empty()) { SetMsg(msg, msgLen, "需要 pts=\"p1,d1;p2,d2\""); return EARG; }
    int samples = ArgI(args, "samples", 40);
    if (samples < 5) samples = 5;
    if (samples > 400) samples = 400;

    std::vector<double> pv, dv;
    {
        std::string cur;
        std::vector<std::string> items;
        for (size_t i = 0; i <= pts.size(); i++)
        {
            char c = (i < pts.size()) ? pts[i] : ';';
            if (c == ';') { if (!cur.empty()) { items.push_back(cur); cur.clear(); } }
            else cur.push_back(c);
        }
        for (size_t i = 0; i < items.size(); i++)
        {
            size_t cm = items[i].find(',');
            if (cm == std::string::npos) continue;
            pv.push_back(atof(items[i].substr(0, cm).c_str()));
            dv.push_back(atof(items[i].substr(cm + 1).c_str()));
        }
    }
    if (pv.size() < 2) { SetMsg(msg, msgLen, "至少需要 2 个偏置控制点"); return EARG; }

    CurveEv ce;
    if (CurveOpen(cv, ce) != 0) { SetMsg(msg, msgLen, "取曲线参数范围失败"); return EARG; }

    std::vector<UF_CURVE_pt_slope_crvatr_t> pd(samples);
    memset(&pd[0], 0, sizeof(UF_CURVE_pt_slope_crvatr_t) * samples);
    int got = 0;
    double dmin = 1e30, dmax = -1e30;
    for (int i = 0; i < samples; i++)
    {
        double f = (double)i / (samples - 1);          // 0..1
        double t = ce.lo + (ce.hi - ce.lo) * f;
        double p[3] = {0}, tv[3] = {0}, pn[3] = {0};
        double ck = 0.0;
        if (CurveAt(ce, t, p, tv, pn, &ck) != 0) continue;

        // 偏置方向：主法向在垂直于切向平面内的分量（无曲率时退回 XZ 内法向）
        double nv[3] = { pn[0], pn[1], pn[2] };
        double nl = sqrt(nv[0]*nv[0]+nv[1]*nv[1]+nv[2]*nv[2]);
        if (nl < 1e-9) { nv[0] = -tv[1]; nv[1] = tv[0]; nv[2] = 0; nl = sqrt(nv[0]*nv[0]+nv[1]*nv[1]+nv[2]*nv[2]); }
        if (nl < 1e-9) continue;
        nv[0]/=nl; nv[1]/=nl; nv[2]/=nl;

        // 变距：按控制点线性插值
        double d = dv[0];
        for (size_t k = 0; k + 1 < pv.size(); k++)
        {
            double a = pv[k] / 100.0, b = pv[k+1] / 100.0;
            if (f >= a && f <= b && b > a)
            {
                double w = (f - a) / (b - a);
                d = dv[k] * (1 - w) + dv[k+1] * w;
                break;
            }
            if (f > b) d = dv[k+1];
        }
        if (d < dmin) dmin = d;
        if (d > dmax) dmax = d;

        pd[got].point[0] = p[0] + nv[0]*d;
        pd[got].point[1] = p[1] + nv[1]*d;
        pd[got].point[2] = p[2] + nv[2]*d;
        pd[got].slope_type = UF_CURVE_SLOPE_AUTO;
        got++;
    }
    CurveClose(ce);
    if (got < 3) { SetMsg(msg, msgLen, "采样点不足（%d）", got); return EARG; }

    tag_t sp = NULL_TAG;
    int deg = 3;
    if (deg >= got) deg = got - 1;
    std::vector<double> prm(got);
    for (int q = 0; q < got; q++) prm[q] = (double)q;
    for (int q = 0; q < got; q++)
    { pd[q].slope_type = UF_CURVE_SLOPE_AUTO; pd[q].crvatr_type = UF_CURVE_CRVATR_NONE; }
    int rc = UF_CURVE_create_spline_thru_pts(deg, 0, got, &pd[0], &prm[0], 0, &sp);
    if (rc != 0 || sp == NULL_TAG)
    { SetMsg(msg, msgLen, "生成偏置样条失败 rc=%d", rc); return EARG; }

    std::string nm = ArgS(args, "name", "offvar");
    UF_OBJ_set_name(sp, nm.c_str());
    UF_MODL_update();
    SetMsg(msg, msgLen, "offsetCurveVariable ok src=%d points=%d dmin=%.4f dmax=%.4f spline=%d name=%s",
           (int)cv, got, dmin, dmax, (int)sp, nm.c_str());
    return OK;
}

// =================================================================
// 11. 面最小曲率半径  nx_face_min_radius
//     args: body=<tag> samples=18 limit=0 (只报小于 limit 的面，0=全部)
// =================================================================
extern "C" __declspec(dllexport) int FaceMinRadius(const char *args, char *msg, int msgLen)
{
    tag_t body = ArgTag(args, "body");
    if (body == NULL_TAG) { SetMsg(msg, msgLen, "找不到体（body=）"); return ENOTFOUND; }
    int n = ArgI(args, "samples", 18);
    if (n < 4) n = 4;
    if (n > 80) n = 80;
    double limit = ArgD(args, "limit", 0.0);

    std::vector<tag_t> fs;
    BodyFaces(body, fs);
    if (fs.empty()) { SetMsg(msg, msgLen, "体内没有面"); return EARG; }

    double gMin = 1e30;
    int gFaceIdx = -1;
    double gAt[3] = {0, 0, 0};
    int nSmall = 0;
    std::string smallList;
    char tmp[128];

    for (size_t i = 0; i < fs.size(); i++)
    {
        int ftype = 0;
        if (UF_MODL_ask_face_type(fs[i], &ftype) == 0 && ftype == UF_MODL_PLANAR_FACE) continue;
        double umm[4] = {0, 0, 0, 0};
        if (UF_MODL_ask_face_uv_minmax(fs[i], umm) != 0) continue;
        double du = umm[1] - umm[0], dv = umm[3] - umm[2];
        if (du <= 0 || dv <= 0) continue;
        double fmin = 1e30;
        double fAt[3] = {0, 0, 0};
        for (int a = 0; a < n; a++)
            for (int b = 0; b < n; b++)
            {
                double u = umm[0] + du * (a + 0.5) / n;
                double v = umm[2] + dv * (b + 0.5) / n;
                double pt[3] = {0}, d1[3] = {0}, d2[3] = {0};
                double uu[3] = {0}, vv[3] = {0}, nrm[3] = {0}, rad[2] = {0};
                double par[2] = { u, v };
                if (UF_MODL_ask_face_props(fs[i], par, pt, d1, d2, uu, vv, nrm, rad) != 0) continue;
                for (int k = 0; k < 2; k++)
                {
                    double r = fabs(rad[k]);
                    if (r < 1e-6 || r > 1e6) continue;   // 平面 / 无效（半径无穷大）
                    if (r < fmin) { fmin = r; fAt[0]=pt[0]; fAt[1]=pt[1]; fAt[2]=pt[2]; }
                }
            }
        if (fmin > 1e29) continue;
        if (fmin < gMin) { gMin = fmin; gFaceIdx = (int)i; gAt[0]=fAt[0]; gAt[1]=fAt[1]; gAt[2]=fAt[2]; }
        if (limit > 0 && fmin < limit)
        {
            nSmall++;
            sprintf_s(tmp, sizeof(tmp), "f%d=%.3f ", (int)i, fmin);
            smallList += tmp;
        }
    }

    if (gFaceIdx < 0) { SetMsg(msg, msgLen, "体内没有曲面（全平面）faces=%d", (int)fs.size()); return OK; }

    SetMsg(msg, msgLen,
           "faceMinRadius ok body=%d faces=%d minRadius=%.4fmm faceIdx=%d at=(%.3f,%.3f,%.3f) "
           "belowLimit=%d limit=%.3f list=%s",
           (int)body, (int)fs.size(), gMin, gFaceIdx, gAt[0], gAt[1], gAt[2],
           nSmall, limit, smallList.c_str());
    return OK;
}

// =================================================================
// 12. 截面/曲线偏差  nx_section_deviation
//     args: curve=<tag> ref=<tag> samples=100 tol=0.05
// =================================================================
extern "C" __declspec(dllexport) int SectionDeviation(const char *args, char *msg, int msgLen)
{
    tag_t cv = ArgTag(args, "curve");
    if (cv == NULL_TAG) { SetMsg(msg, msgLen, "找不到曲线/边（curve=）"); return ENOTFOUND; }
    tag_t ref = ArgTag(args, "ref");
    if (ref == NULL_TAG) { SetMsg(msg, msgLen, "找不到参照对象（ref=）"); return ENOTFOUND; }
    int samples = ArgI(args, "samples", 100);
    if (samples < 5) samples = 5;
    if (samples > 500) samples = 500;
    double tol = ArgD(args, "tol", 0.05);

    CurveEv ce;
    if (CurveOpen(cv, ce) != 0) { SetMsg(msg, msgLen, "取曲线参数范围失败"); return EARG; }

    double mx = 0, mn = 1e30, sum = 0, sq = 0;
    int cnt = 0, over = 0;
    double worst[3] = {0, 0, 0};
    for (int i = 0; i <= samples; i++)
    {
        double t = ce.lo + (ce.hi - ce.lo) * (double)i / samples;
        double p[3] = {0}, tan[3] = {0}, pn[3] = {0};
        double ck = 0.0;
        if (CurveAt(ce, t, p, tan, pn, &ck) != 0) continue;
        double d = PointToObjDist(p, ref);
        if (d < 0) continue;
        if (d > mx) { mx = d; worst[0]=p[0]; worst[1]=p[1]; worst[2]=p[2]; }
        if (d < mn) mn = d;
        sum += d; sq += d*d;
        if (d > tol) over++;
        cnt++;
    }
    CurveClose(ce);
    if (cnt == 0) { SetMsg(msg, msgLen, "采样失败"); return EARG; }

    SetMsg(msg, msgLen,
           "sectionDeviation ok curve=%d ref=%d points=%d max=%.5fmm avg=%.5fmm rms=%.5fmm "
           "min=%.5fmm tol=%.4f over=%d pass=%d worst=(%.3f,%.3f,%.3f)",
           (int)cv, (int)ref, cnt, mx, sum/cnt, sqrt(sq/cnt), mn, tol, over,
           (over == 0) ? 1 : 0, worst[0], worst[1], worst[2]);
    return OK;
}

// =================================================================
// 13. 兜底：跑一段 NXOpen Python，回传 stdout
//     args: file=<py 路径> | code=<代码>   part=<可选：先打开该部件>
//     走 NX 自带 run_journal.exe（独立批处理会话）。为什么不在当前进程内嵌 Python：
//     实测 LoadLibrary(python312)+Py_InitializeEx 会把 NX 直接带崩，故改子进程。
//     注意：等待期间 NX 界面会卡住（和 nx_onestep 一样在 UI 线程执行）。
// =================================================================
extern "C" __declspec(dllexport) int RunJournal(const char *args, char *msg, int msgLen)
{
    std::string file = ArgS(args, "file", "");
    std::string code = ArgS(args, "code", "");
    std::string part = ArgS(args, "part", "");
    int waitSec = ArgI(args, "wait", 180);
    if (file.empty() && code.empty())
    { SetMsg(msg, msgLen, "需要 file= 或 code="); return EARG; }

    std::string src;
    if (!file.empty())
    {
        FILE *f = NULL;
        if (fopen_s(&f, file.c_str(), "rb") != 0 || !f)
        { SetMsg(msg, msgLen, "打不开脚本 %s", file.c_str()); return EARG; }
        char buf[8192];
        size_t rd;
        while ((rd = fread(buf, 1, sizeof(buf), f)) > 0) src.append(buf, rd);
        fclose(f);
    }
    else src = code;

    char tmpDir[MAX_PATH] = {0};
    GetTempPathA(MAX_PATH, tmpDir);
    char base[MAX_PATH];
    sprintf_s(base, MAX_PATH, "%snxmcp_journal_%lu", tmpDir, (unsigned long)GetCurrentThreadId());
    std::string outPy = std::string(base) + ".out";
    std::string srcPy = std::string(base) + ".src.py";
    std::string wrapPy = std::string(base) + ".py";
    DeleteFileA(outPy.c_str());

    FILE *sf = NULL;
    if (fopen_s(&sf, srcPy.c_str(), "wb") != 0 || !sf)
    { SetMsg(msg, msgLen, "写临时脚本失败"); return EARG; }
    fwrite(src.data(), 1, src.size(), sf);
    fclose(sf);

    std::string wrap;
    // 注意：NX 的 run_journal 环境里 builtins.print 被 NX 劫持到"信息"窗口，
    // 单靠 sys.stdout 重定向抓不到 print 的输出（会得到 0 字节）。所以这里
    // 同时替换 builtins.print 与 sys.stdout/sys.stderr，双保险。
    wrap += "import sys, io, traceback, builtins\n";
    wrap += "_b = io.StringIO()\n";
    wrap += "_o = sys.stdout\n";
    wrap += "class _Cap:\n";
    wrap += "    def write(self, s):\n";
    wrap += "        _b.write(s)\n";
    wrap += "        return len(s)\n";
    wrap += "    def flush(self):\n";
    wrap += "        pass\n";
    wrap += "_cap = _Cap()\n";
    wrap += "sys.stdout = _cap\n";
    wrap += "sys.stderr = _cap\n";
    wrap += "def _p(*a, **k):\n";
    wrap += "    sep = k.get('sep', ' ')\n";
    wrap += "    end = k.get('end', '\\n')\n";
    wrap += "    _b.write(sep.join(str(x) for x in a) + end)\n";
    wrap += "builtins.print = _p\n";
    wrap += "try:\n";
    wrap += "    import NXOpen\n";
    wrap += "    _s = NXOpen.Session.GetSession()\n";
    if (!part.empty())
        wrap += "    _s.Parts.OpenBaseDisplay(r'" + part + "')\n";
    wrap += "    exec(compile(open(r'" + srcPy + "', 'r', encoding='utf-8').read(), '<nxjournal>', 'exec'), {'__name__': '__main__'})\n";
    wrap += "except Exception:\n";
    wrap += "    traceback.print_exc(file=_cap)\n";
    wrap += "finally:\n";
    wrap += "    sys.stdout = _o\n";
    wrap += "open(r'" + outPy + "', 'w', encoding='utf-8').write(_b.getvalue())\n";

    FILE *wf = NULL;
    if (fopen_s(&wf, wrapPy.c_str(), "wb") != 0 || !wf)
    { SetMsg(msg, msgLen, "写包装脚本失败"); return EARG; }
    fwrite(wrap.data(), 1, wrap.size(), wf);
    fclose(wf);

    // run_journal.exe 与 ugraf.exe 同目录（NXBIN）
    char exePath[MAX_PATH] = {0};
    GetModuleFileNameA(NULL, exePath, MAX_PATH);
    std::string exeStr(exePath);
    size_t sl = exeStr.find_last_of("\\/");
    std::string exeDir = (sl == std::string::npos) ? std::string(".") : exeStr.substr(0, sl);
    std::string rj = exeDir + "\\run_journal.exe";

    if (GetFileAttributesA(rj.c_str()) == INVALID_FILE_ATTRIBUTES)
    { SetMsg(msg, msgLen, "找不到 run_journal.exe: %s", rj.c_str()); return EARG; }

    std::string cmd = "\"" + rj + "\" \"" + wrapPy + "\"";
    STARTUPINFOA si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));

    if (!CreateProcessA(NULL, (LPSTR)cmd.c_str(), NULL, NULL, FALSE,
                        CREATE_NO_WINDOW, NULL, exeDir.c_str(), &si, &pi))
    {
        SetMsg(msg, msgLen, "启动 run_journal.exe 失败 err=%lu", GetLastError());
        return EARG;
    }

    DWORD wr = WaitForSingleObject(pi.hProcess, (DWORD)(waitSec > 0 ? waitSec : 180) * 1000);
    DWORD ec = 0;
    GetExitCodeProcess(pi.hProcess, &ec);
    if (wr != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 1);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    std::string out;
    FILE *of = NULL;
    if (fopen_s(&of, outPy.c_str(), "rb") == 0 && of)
    {
        char buf[4096];
        size_t rd;
        while ((rd = fread(buf, 1, sizeof(buf), of)) > 0) out.append(buf, rd);
        fclose(of);
    }

    if (wr != WAIT_OBJECT_0)
    {
        SetMsg(msg, msgLen, "run_journal 超时（%ds）已终止，已捕获输出=%s", waitSec, out.c_str());
        return EARG;
    }
    if (out.size() > 3500) out = out.substr(0, 3500) + " ...(截断)";
    SetMsg(msg, msgLen, "runJournal ok exit=%lu bytes=%d out=%s",
           (unsigned long)ec, (int)out.size(), out.c_str());
    return OK;
}

// =================================================================
// 14/15. 枚举器：没有它们，连续性/倒圆/匹配边这些要传 tag 的命令没法驱动
//     nx_edges：body=<tag|name> max=200
//     nx_faces：body=<tag|name>
// =================================================================
static double CurveLen(tag_t cv);

extern "C" __declspec(dllexport) int ListEdges(const char *args, char *msg, int msgLen)
{
    tag_t body = ArgTag(args, "body");
    int maxn = ArgI(args, "max", 200);
    if (body == NULL_TAG) { SetMsg(msg, msgLen, "找不到体（body=）"); return ENOTFOUND; }

    uf_list_p_t el = NULL;
    if (UF_MODL_ask_body_edges(body, &el) != 0 || !el)
    { SetMsg(msg, msgLen, "取边列表失败（body=%d）", (int)body); return EARG; }
    int n = 0;
    UF_MODL_ask_list_count(el, &n);

    std::string out;
    int cnt = 0;
    for (int i = 0; i < n && i < maxn; i++)
    {
        tag_t e = NULL_TAG;
        if (UF_MODL_ask_list_item(el, i, &e) != 0 || e == NULL_TAG) continue;
        double L = CurveLen(e);
        uf_list_p_t fl = NULL;
        std::string fs;
        if (UF_MODL_ask_edge_faces(e, &fl) == 0 && fl)
        {
            int nf = 0;
            UF_MODL_ask_list_count(fl, &nf);
            for (int k = 0; k < nf; k++)
            {
                tag_t f = NULL_TAG;
                if (UF_MODL_ask_list_item(fl, k, &f) == 0 && f != NULL_TAG)
                { fs += (fs.empty() ? "" : "|"); fs += std::to_string((long long)f); }
            }
            UF_MODL_delete_list(&fl);
        }
        char tmp[256];
        sprintf_s(tmp, sizeof(tmp), "e%d:tag=%d,len=%.3f,f=%s ",
                  i, (int)e, L < 0 ? 0.0 : L, fs.c_str());
        out += tmp;
        cnt++;
    }
    UF_MODL_delete_list(&el);
    SetMsg(msg, msgLen, "edges=%d total=%d body=%d list=%s", cnt, n, (int)body, out.c_str());
    return OK;
}

extern "C" __declspec(dllexport) int ListFaces(const char *args, char *msg, int msgLen)
{
    tag_t body = ArgTag(args, "body");
    if (body == NULL_TAG) { SetMsg(msg, msgLen, "找不到体（body=）"); return ENOTFOUND; }
    int maxn = ArgI(args, "max", 200);

    std::vector<tag_t> fs;
    BodyFaces(body, fs);
    std::string out;
    int cnt = 0;
    for (size_t i = 0; i < fs.size() && (int)i < maxn; i++)
    {
        int ftype = 0;
        UF_MODL_ask_face_type(fs[i], &ftype);
        double area = 0.0;
        double umm[4] = {0, 0, 0, 0};
        if (UF_MODL_ask_face_uv_minmax(fs[i], umm) == 0)
        {
            double du = umm[1] - umm[0], dv = umm[3] - umm[2];
            if (du > 0 && dv > 0)
            {
                const int N = 4;
                for (int a = 0; a < N; a++)
                    for (int b = 0; b < N; b++)
                    {
                        double u = umm[0] + du * (a + 0.5) / N;
                        double v = umm[2] + dv * (b + 0.5) / N;
                        double pt[3] = {0}, d1[3] = {0}, d2[3] = {0};
                        double uu[3] = {0}, vv[3] = {0}, nrm[3] = {0}, rad[2] = {0};
                        double par[2] = { u, v };
                        if (UF_MODL_ask_face_props(fs[i], par, pt, d1, d2, uu, vv, nrm, rad) != 0) continue;
                        double cx = d1[1]*d2[2] - d1[2]*d2[1];
                        double cy = d1[2]*d2[0] - d1[0]*d2[2];
                        double cz = d1[0]*d2[1] - d1[1]*d2[0];
                        area += sqrt(cx*cx + cy*cy + cz*cz) * (du/N) * (dv/N);
                    }
            }
        }
        char tmp[256];
        sprintf_s(tmp, sizeof(tmp), "f%d:tag=%d,type=%d,area=%.2f ",
                  (int)i, (int)fs[i], ftype, area);
        out += tmp;
        cnt++;
    }
    SetMsg(msg, msgLen, "faces=%d body=%d list=%s", cnt, (int)body, out.c_str());
    return OK;
}

// =================================================================
// 16. 抽取面为片体  nx_extract_sheet
//     args: face=<tag> | body=<tag>  all=1
//     用途：MatchEdge / SmoothPole 这些曲面编辑工具只接受"片体"，
//           实体边会报 "edge ... suppressed or modeled away"。先抽成片体再编辑。
// =================================================================
extern "C" __declspec(dllexport) int ExtractSheet(const char *args, char *msg, int msgLen)
{
    tag_t body = ArgTag(args, "body");
    tag_t face = ArgTag(args, "face");
    int all = ArgI(args, "all", 0);

    std::vector<tag_t> faces;
    if (face != NULL_TAG) faces.push_back(face);
    else if (body != NULL_TAG)
    {
        NXOpen::Body *bd = dynamic_cast<NXOpen::Body *>(NXOpen::NXObjectManager::Get(body));
        if (!bd) { SetMsg(msg, msgLen, "tag=%d 不是体", (int)body); return EARG; }
        std::vector<NXOpen::Face *> fl = bd->GetFaces();
        if (fl.empty()) { SetMsg(msg, msgLen, "体内没有面"); return EARG; }
        if (all) { for (size_t i = 0; i < fl.size(); i++) faces.push_back(fl[i]->Tag()); }
        else faces.push_back(fl[0]->Tag());
    }
    else { SetMsg(msg, msgLen, "需要 face= 或 body="); return ENOTFOUND; }
    if (faces.empty()) { SetMsg(msg, msgLen, "没有可抽取的面"); return EARG; }

    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        if (!work) { SetMsg(msg, msgLen, "没有工作部件"); return EARG; }

        std::string made;
        int okCnt = 0;
        for (size_t i = 0; i < faces.size(); i++)
        {
            NXOpen::TaggedObject *to = NXOpen::NXObjectManager::Get(faces[i]);
            NXOpen::Face *nf = dynamic_cast<NXOpen::Face *>(to);
            if (!nf) continue;

            NXOpen::Features::ExtractFaceBuilder *b =
                work->Features()->CreateExtractFaceBuilder(NULL);
            if (!b) continue;
            std::vector<NXOpen::DisplayableObject *> sel(1, nf);
            b->ObjectToExtract()->SetArray(sel);
            NXOpen::Features::Feature *feat = b->CommitFeature();
            b->Destroy();
            if (!feat) continue;

            // 取该特征生成的新体
            int bt = 0;
            try
            {
                std::vector<NXOpen::NXObject *> ents = feat->GetEntities();
                for (size_t k = 0; k < ents.size(); k++)
                {
                    NXOpen::Body *bd = dynamic_cast<NXOpen::Body *>(ents[k]);
                    if (bd) { bt = (int)bd->Tag(); break; }
                }
            }
            catch (...) {}
            char tmp[64];
            sprintf_s(tmp, sizeof(tmp), "%d,", bt);
            made += tmp;
            okCnt++;
        }
        UF_MODL_update();
        if (okCnt == 0) { SetMsg(msg, msgLen, "抽取面失败（未生成片体）"); return EBUILD; }
        SetMsg(msg, msgLen, "extractSheet ok faces=%d sheets=%d tags=%s",
               (int)faces.size(), okCnt, made.c_str());
        return OK;
    }
    catch (NXOpen::NXException &e) { SetMsg(msg, msgLen, "NXOpen 异常: %s", e.Message()); return ENXEXC; }
    catch (...) { SetMsg(msg, msgLen, "未知异常"); return EUNKNOWN; }
}

// =================================================================
// 17. 通过曲线网格/通过曲线组  nx_grid
//     args: sections="c1;c2;c3" solid=0|1 name=xxx
//     为什么放这里：UF_MODL_create_thru_curves 在截面方向不一致时不是返回错误码，
//     而是直接在 NX 内部弹"内存访问违例"并卡死桥接。NXOpen Builder 只抛 C++ 异常。
//     而主桥 NxMcpBridge 为了保住 ufsta 后的定时器不能静态链接 NXOpen，
//     所以这个实现放在动态加载的 NxAnalyze.dll 里。
// =================================================================
static tag_t ResolveBody(tag_t t);   // 定义在文件末尾，先声明
extern "C" __declspec(dllexport) int ThruCurves(const char *args, char *msg, int msgLen)
{
    std::string ss = ArgS(args, "sections", "");
    if (ss.empty()) ss = ArgS(args, "curves", "");
    if (ss.empty()) { SetMsg(msg, msgLen, "需要 sections=\"c1;c2\""); return EARG; }
    std::string nm = ArgS(args, "name", "thru_curves");
    int solid = ArgI(args, "solid", 1);

    std::vector<tag_t> sec;
    SplitTags(ss, sec);
    if (sec.size() < 2) { SetMsg(msg, msgLen, "截面曲线不足 2 条（去重后 %d）", (int)sec.size()); return EARG; }

    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        if (!work) { SetMsg(msg, msgLen, "没有工作部件"); return EARG; }

        std::vector<NXOpen::Section *> sections;
        for (size_t i = 0; i < sec.size(); i++)
        {
            NXOpen::TaggedObject *to = NXOpen::NXObjectManager::Get(sec[i]);
            NXOpen::Curve *cv = dynamic_cast<NXOpen::Curve *>(to);
            if (!cv) continue;
            std::vector<NXOpen::Curve *> one(1, cv);
            std::vector<NXOpen::SelectionIntentRule *> rules;
            rules.push_back(work->ScRuleFactory()->CreateRuleCurveDumb(one));
            NXOpen::Section *s = work->Sections()->CreateSection(0.0095, 0.01, 0.5);
            NXOpen::Point3d hp(0.0, 0.0, 0.0);
            s->AddToSection(rules, cv, NULL, NULL, hp, NXOpen::Section::ModeCreate, false);
            sections.push_back(s);
        }
        if (sections.size() < 2)
        { SetMsg(msg, msgLen, "可用 Curve 对象不足 2 条"); return EARG; }

        NXOpen::Features::ThroughCurvesBuilder1 *b =
            work->Features()->FreeformSurfaceCollection()->CreateThroughCurvesBuilder1(NULL);
        if (!b) { SetMsg(msg, msgLen, "创建 ThroughCurvesBuilder1 失败"); return EBUILD; }
        b->SectionsList()->Append(sections);
        b->SetPatchType(NXOpen::Features::ThroughCurvesBuilder1::PatchTypesMultiple);
        b->SetBodyPreference(solid == 0
            ? NXOpen::Features::ThroughCurvesBuilder1::BodyPreferenceTypesSheet
            : NXOpen::Features::ThroughCurvesBuilder1::BodyPreferenceTypesSolid);
        NXOpen::Features::Feature *feat = b->CommitFeature();
        b->Destroy();
        if (!feat) { SetMsg(msg, msgLen, "提交失败（截面可能不自洽）"); return EBUILD; }

        UF_MODL_update();
        tag_t bodyTag = ResolveBody(feat->Tag());
        std::vector<NXOpen::NXObject *> ents;
        for (size_t k = 0; k < ents.size(); k++)
        {
            NXOpen::Body *bd = dynamic_cast<NXOpen::Body *>(ents[k]);
            if (bd) { bodyTag = bd->Tag(); break; }
        }
        UF_OBJ_set_name(feat->Tag(), nm.c_str());
        UF_MODL_update();
        SetMsg(msg, msgLen, "thruCurves ok sections=%d solid=%d feature=%d body=%d name=%s",
               (int)sections.size(), solid, (int)feat->Tag(), (int)bodyTag, nm.c_str());
        return OK;
    }
    catch (NXOpen::NXException &e) { SetMsg(msg, msgLen, "NXOpen 异常: %s", e.Message()); return ENXEXC; }
    catch (...) { SetMsg(msg, msgLen, "未知异常"); return EUNKNOWN; }
}

// =================================================================
// 18~21. 补历史缺口：nx_point / nx_sketch / nx_curvelength / nx_compare
//         这 4 个工具在 MCP 工具表里注册过，但桥里一直没有实现，
//         调用会返回 "unknown op"。这里补上，改走 analyze 动态库。
// =================================================================

// 建点  nx_point  args: x= y= z= name=
extern "C" __declspec(dllexport) int Point(const char *args, char *msg, int msgLen)
{
    double p[3] = { ArgD(args, "x", 0), ArgD(args, "y", 0), ArgD(args, "z", 0) };
    std::string nm = ArgS(args, "name", "point");
    tag_t t = NULL_TAG;
    int rc = UF_CURVE_create_point(p, &t);
    if (rc != 0 || t == NULL_TAG) { SetMsg(msg, msgLen, "create_point rc=%d", rc); return EARG; }
    UF_OBJ_set_name(t, nm.c_str());
    SetMsg(msg, msgLen, "point ok tag=%d at=(%.3f,%.3f,%.3f) name=%s",
           (int)t, p[0], p[1], p[2], nm.c_str());
    return OK;
}

// 建草图  nx_sketch  args: x= y= z= xx= xy= xz= name=
//   以 (x,y,z) 为原点、以 (xx,xy,xz) 为 X 轴方向建草图坐标系
extern "C" __declspec(dllexport) int Sketch(const char *args, char *msg, int msgLen)
{
    double o[3] = { ArgD(args, "x", 0), ArgD(args, "y", 0), ArgD(args, "z", 0) };
    double xa[3] = { ArgD(args, "xx", 1), ArgD(args, "xy", 0), ArgD(args, "xz", 0) };
    std::string nm = ArgS(args, "name", "sketch");

    double ln = sqrt(xa[0]*xa[0] + xa[1]*xa[1] + xa[2]*xa[2]);
    if (ln < 1e-9) { xa[0] = 1; xa[1] = 0; xa[2] = 0; ln = 1; }
    for (int i = 0; i < 3; i++) xa[i] /= ln;

    // 选一个不与 X 轴平行的参考向量，叉乘出 Z 轴，再叉乘出 Y 轴
    double ref[3] = { 0, 0, 1 };
    if (fabs(xa[2]) > 0.99) { ref[0] = 0; ref[1] = 1; ref[2] = 0; }
    double za[3] = {
        xa[1]*ref[2] - xa[2]*ref[1],
        xa[2]*ref[0] - xa[0]*ref[2],
        xa[0]*ref[1] - xa[1]*ref[0]
    };
    ln = sqrt(za[0]*za[0] + za[1]*za[1] + za[2]*za[2]);
    if (ln < 1e-9) { SetMsg(msg, msgLen, "X 轴方向非法"); return EARG; }
    for (int i = 0; i < 3; i++) za[i] /= ln;
    double ya[3] = {
        za[1]*xa[2] - za[2]*xa[1],
        za[2]*xa[0] - za[0]*xa[2],
        za[0]*xa[1] - za[1]*xa[0]
    };

    double matrix[9] = { xa[0], xa[1], xa[2], ya[0], ya[1], ya[2], o[0], o[1], o[2] };
    tag_t obj[2] = { NULL_TAG, NULL_TAG };
    int reference[2] = { 1, 1 };
    tag_t sk = NULL_TAG;
    char sname[UF_OBJ_NAME_BUFSIZE];
    memset(sname, 0, sizeof(sname));
    strncpy_s(sname, sizeof(sname), nm.c_str(), sizeof(sname) - 1);

    // 必须先初始化草图环境，否则 create_sketch 直接报 910013 "Sketch is not initialized."
    char iname[UF_OBJ_NAME_BUFSIZE];
    memset(iname, 0, sizeof(iname));
    strncpy_s(iname, sizeof(iname), nm.c_str(), sizeof(iname) - 1);
    tag_t initSk = NULL_TAG;
    int rc0 = UF_SKET_initialize_sketch(iname, &initSk);
    if (rc0 != 0)
    {
        char ebuf[256] = {0};
        UF_get_fail_message(rc0, ebuf);
        SetMsg(msg, msgLen, "initialize_sketch rc=%d (%s)", rc0, ebuf);
        return EARG;
    }

    int rc = UF_SKET_create_sketch(sname, 2, matrix, obj, reference, 1, &sk);
    if (rc != 0 || sk == NULL_TAG)
    {
        char ebuf[256] = {0};
        UF_get_fail_message(rc, ebuf);
        SetMsg(msg, msgLen, "create_sketch rc=%d (%s)", rc, ebuf);
        return EARG;
    }
    SetMsg(msg, msgLen, "sketch ok tag=%d origin=(%.2f,%.2f,%.2f) xaxis=(%.2f,%.2f,%.2f) name=%s",
           (int)sk, o[0], o[1], o[2], xa[0], xa[1], xa[2], nm.c_str());
    return OK;
}

// 曲线长度  nx_curvelength  args: curve=<tag|name>
extern "C" __declspec(dllexport) int CurveLength(const char *args, char *msg, int msgLen)
{
    tag_t cv = ArgTag(args, "curve");
    if (cv == NULL_TAG) { SetMsg(msg, msgLen, "找不到曲线（curve=）"); return ENOTFOUND; }
    double L = CurveLen(cv);
    if (L <= 0) { SetMsg(msg, msgLen, "长度计算失败（可能不是曲线）"); return EARG; }
    SetMsg(msg, msgLen, "curveLength ok curve=%d length=%.4f", (int)cv, L);
    return OK;
}

// 比较两个体  nx_compare  args: a= b=
extern "C" __declspec(dllexport) int Compare(const char *args, char *msg, int msgLen)
{
    tag_t a = ArgTag(args, "a");
    tag_t b = ArgTag(args, "b");
    if (a == NULL_TAG || b == NULL_TAG) { SetMsg(msg, msgLen, "需要 a= 和 b="); return ENOTFOUND; }

    double ba[6] = {0}, bb[6] = {0};
    if (UF_MODL_ask_bounding_box(a, ba) != 0) { SetMsg(msg, msgLen, "取 a 包围盒失败"); return EARG; }
    if (UF_MODL_ask_bounding_box(b, bb) != 0) { SetMsg(msg, msgLen, "取 b 包围盒失败"); return EARG; }
    double sa[3] = { ba[3]-ba[0], ba[4]-ba[1], ba[5]-ba[2] };
    double sb[3] = { bb[3]-bb[0], bb[4]-bb[1], bb[5]-bb[2] };
    double va = sa[0]*sa[1]*sa[2], vb = sb[0]*sb[1]*sb[2];
    double dcen[3] = {
        (bb[0]+bb[3])/2 - (ba[0]+ba[3])/2,
        (bb[1]+bb[4])/2 - (ba[1]+ba[4])/2,
        (bb[2]+bb[5])/2 - (ba[2]+ba[5])/2
    };
    SetMsg(msg, msgLen,
           "compare ok a=%d size=%.2fx%.2fx%.2f bboxVol=%.1f | b=%d size=%.2fx%.2fx%.2f bboxVol=%.1f | "
           "volRatio=%.4f centerDelta=(%.2f,%.2f,%.2f) same=%.2f%%",
           (int)a, sa[0], sa[1], sa[2], va,
           (int)b, sb[0], sb[1], sb[2], vb,
           va > 0 ? vb / va : 0.0, dcen[0], dcen[1], dcen[2],
           va > 0 && vb > 0 ? (va < vb ? va / vb : vb / va) * 100.0 : 0.0);
    return OK;
}

// =================================================================
// 22~25. 补齐历史缺口（UF 版）：bplane / join / project / trimsheet
// =================================================================

// 把 tag 归一化到"体"：传体 tag 直接用；传特征名/tag 就取该特征生成的体。
// 片体/实体类操作（trim_sheet、bounding_box 等）都只认体，不认特征。
static tag_t ResolveBody(tag_t t)
{
    if (t == NULL_TAG) return NULL_TAG;
    try
    {
        NXOpen::TaggedObject *o = NXOpen::NXObjectManager::Get(t);
        if (!o) return NULL_TAG;
        NXOpen::Body *bd = dynamic_cast<NXOpen::Body *>(o);
        if (bd) return bd->Tag();
    }
    catch (...) {}

    // 特征 → 体。刚 Commit 的特征用 GetEntities 常常返回空，先用 UF 接口。
    UF_MODL_update();
    tag_t body = NULL_TAG;
    if (UF_MODL_ask_feat_body(t, &body) == 0 && body != NULL_TAG) return body;

    try
    {
        NXOpen::TaggedObject *o = NXOpen::NXObjectManager::Get(t);
        NXOpen::Features::Feature *ft = dynamic_cast<NXOpen::Features::Feature *>(o);
        if (ft)
        {
            std::vector<NXOpen::NXObject *> ents = ft->GetEntities();
            for (size_t i = 0; i < ents.size(); i++)
            {
                NXOpen::Body *b2 = dynamic_cast<NXOpen::Body *>(ents[i]);
                if (b2) return b2->Tag();
            }
        }
    }
    catch (...) {}
    return NULL_TAG;
}

// 基准平面  nx_bplane  args: curves="c1;c2" name=
//   用首条曲线的首/中/尾三点定平面，过中点、法向由叉乘得出
extern "C" __declspec(dllexport) int BPlane(const char *args, char *msg, int msgLen)
{
    std::string cs = ArgS(args, "curves", "");
    if (cs.empty()) { SetMsg(msg, msgLen, "需要 curves="); return EARG; }
    std::vector<tag_t> cvs;
    SplitTags(cs, cvs);
    if (cvs.empty()) { SetMsg(msg, msgLen, "找不到曲线"); return ENOTFOUND; }
    std::string nm = ArgS(args, "name", "datum_plane");

    CurveEv ce;
    if (CurveOpen(cvs[0], ce) != 0) { SetMsg(msg, msgLen, "曲线打不开 tag=%d", (int)cvs[0]); return EARG; }
    double p0[3] = {0}, p1[3] = {0}, p2[3] = {0}, tn[3] = {0}, nn[3] = {0}, cv1 = 0;
    CurveAt(ce, ce.lo, p0, tn, nn, &cv1);
    CurveAt(ce, 0.5 * (ce.lo + ce.hi), p1, tn, nn, &cv1);
    CurveAt(ce, ce.hi, p2, tn, nn, &cv1);
    CurveClose(ce);

    double a[3] = { p1[0]-p0[0], p1[1]-p0[1], p1[2]-p0[2] };
    double b[3] = { p2[0]-p1[0], p2[1]-p1[1], p2[2]-p1[2] };
    double nv[3] = { a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0] };
    double ln = sqrt(nv[0]*nv[0] + nv[1]*nv[1] + nv[2]*nv[2]);
    if (ln < 1e-9) { nv[0] = 0; nv[1] = 0; nv[2] = 1; }
    else for (int i = 0; i < 3; i++) nv[i] /= ln;

    tag_t dp = NULL_TAG;
    int rc = UF_MODL_create_fixed_dplane(p1, nv, &dp);
    if (rc != 0 || dp == NULL_TAG) { SetMsg(msg, msgLen, "create_fixed_dplane rc=%d", rc); return EARG; }
    UF_OBJ_set_name(dp, nm.c_str());
    SetMsg(msg, msgLen, "bplane ok tag=%d origin=(%.2f,%.2f,%.2f) normal=(%.3f,%.3f,%.3f) curves=%d name=%s",
           (int)dp, p1[0], p1[1], p1[2], nv[0], nv[1], nv[2], (int)cvs.size(), nm.c_str());
    return OK;
}

// 连接曲线  nx_join  args: curves="c1;c2;..." name=
extern "C" __declspec(dllexport) int JoinCurves(const char *args, char *msg, int msgLen)
{
    std::string cs = ArgS(args, "curves", "");
    if (cs.empty()) { SetMsg(msg, msgLen, "需要 curves="); return EARG; }
    std::vector<tag_t> cvs;
    SplitTags(cs, cvs);
    if (cvs.size() < 2) { SetMsg(msg, msgLen, "至少需要 2 条曲线（去重后 %d）", (int)cvs.size()); return EARG; }
    std::string nm = ArgS(args, "name", "joined");

    uf_list_p_t list = NULL;
    if (UF_MODL_create_list(&list) != 0 || !list) { SetMsg(msg, msgLen, "建链表失败"); return EARG; }
    for (size_t i = 0; i < cvs.size(); i++) UF_MODL_put_list_item(list, cvs[i]);

    tag_t jc = NULL_TAG;
    int jstat = 0;
    int rc = UF_CURVE_create_joined_curve(list, 2, &jc, &jstat);   // 2 = general spline
    UF_MODL_delete_list(&list);
    if (rc != 0 || jc == NULL_TAG) { SetMsg(msg, msgLen, "create_joined_curve rc=%d", rc); return EARG; }
    UF_OBJ_set_name(jc, nm.c_str());
    SetMsg(msg, msgLen, "join ok tag=%d curves=%d corners=%d name=%s",
           (int)jc, (int)cvs.size(), jstat, nm.c_str());
    return OK;
}

// 投影曲线  nx_project  args: curves="c1;c2" face=<tag> dx= dy= dz= name=
extern "C" __declspec(dllexport) int ProjectCurves(const char *args, char *msg, int msgLen)
{
    std::string cs = ArgS(args, "curves", "");
    tag_t face = ArgTag(args, "face");
    if (cs.empty()) { SetMsg(msg, msgLen, "需要 curves="); return EARG; }
    if (face == NULL_TAG) { SetMsg(msg, msgLen, "需要 face="); return ENOTFOUND; }
    std::vector<tag_t> cvs;
    SplitTags(cs, cvs);
    if (cvs.empty()) { SetMsg(msg, msgLen, "找不到曲线"); return ENOTFOUND; }
    std::string nm = ArgS(args, "name", "proj");

    UF_CURVE_proj_t pd;
    memset(&pd, 0, sizeof(pd));
    pd.proj_type = 3;                     // 3 = along vector
    pd.proj_vec[0] = ArgD(args, "dx", 0);
    pd.proj_vec[1] = ArgD(args, "dy", 0);
    pd.proj_vec[2] = ArgD(args, "dz", 1);
    pd.multiplicity = 1;

    tag_t feat = NULL_TAG;
    int rc = UF_CURVE_create_proj_curves((int)cvs.size(), &cvs[0], 1, &face, 3, &pd, &feat);
    if (rc != 0 || feat == NULL_TAG) { SetMsg(msg, msgLen, "create_proj_curves rc=%d", rc); return EARG; }
    UF_OBJ_set_name(feat, nm.c_str());
    SetMsg(msg, msgLen, "project ok feature=%d curves=%d onto=%d vec=(%.2f,%.2f,%.2f) name=%s",
           (int)feat, (int)cvs.size(), (int)face, pd.proj_vec[0], pd.proj_vec[1], pd.proj_vec[2], nm.c_str());
    return OK;
}

// 修剪片体  nx_trimsheet  args: sheet=<tag> curves="c1;c2" dx= dy= dz= keep=0|1 name=
extern "C" __declspec(dllexport) int TrimSheet(const char *args, char *msg, int msgLen)
{
    tag_t sheet = ResolveBody(ArgTag(args, "sheet"));
    std::string cs = ArgS(args, "curves", "");
    if (sheet == NULL_TAG) { SetMsg(msg, msgLen, "需要 sheet=（片体 tag 或片体特征名）"); return ENOTFOUND; }
    if (cs.empty()) { SetMsg(msg, msgLen, "需要 curves="); return EARG; }
    std::vector<tag_t> cvs;
    SplitTags(cs, cvs);
    if (cvs.empty()) { SetMsg(msg, msgLen, "找不到修剪曲线"); return ENOTFOUND; }
    int keep = ArgI(args, "keep", 1);
    std::string nm = ArgS(args, "name", "trimsheet");

    std::vector<UF_MODL_trim_object_t> objs(cvs.size());
    std::vector<UF_MODL_trim_object_t *> ptrs(cvs.size());
    for (size_t i = 0; i < cvs.size(); i++)
    {
        objs[i].object_tag = cvs[i];
        objs[i].curve_project_method = 2;   // 2 = along a vector
        ptrs[i] = &objs[i];
    }
    double vec[3] = { ArgD(args, "dx", 0), ArgD(args, "dy", 0), ArgD(args, "dz", 1) };

    // 保留/丢弃区域用一个片体包围盒中心点表示
    double bb[6] = {0};
    if (UF_MODL_ask_bounding_box(sheet, bb) != 0) { SetMsg(msg, msgLen, "取片体包围盒失败"); return EARG; }
    double pt[3] = { (bb[0]+bb[3])/2, (bb[1]+bb[4])/2, (bb[2]+bb[5])/2 };

    int nGap = 0;
    double *gapPts = NULL;
    int rc = UF_MODL_trim_sheet(sheet, (int)ptrs.size(), &ptrs[0], vec,
                                keep ? 1 : 0, 1, pt, 0.01, &nGap, &gapPts);
    if (gapPts) UF_free(gapPts);
    if (rc != 0) { SetMsg(msg, msgLen, "trim_sheet rc=%d", rc); return EARG; }
    UF_OBJ_set_name(sheet, nm.c_str());
    SetMsg(msg, msgLen, "trimSheet ok sheet=%d curves=%d keep=%d gaps=%d name=%s",
           (int)sheet, (int)cvs.size(), keep, nGap, nm.c_str());
    return OK;
}

// =================================================================
// 26~27. 偏置面 / 修剪延伸
// =================================================================

// 把 tag 展开成面集合：面→自身；体/特征→其全部面
static void CollectFaces(tag_t t, std::vector<NXOpen::Face *> &out)
{
    if (t == NULL_TAG) return;
    try
    {
        NXOpen::TaggedObject *o = NXOpen::NXObjectManager::Get(t);
        if (!o) return;
        NXOpen::Face *f = dynamic_cast<NXOpen::Face *>(o);
        if (f) { out.push_back(f); return; }
        NXOpen::Body *bd = dynamic_cast<NXOpen::Body *>(o);
        if (bd) { std::vector<NXOpen::Face *> fl = bd->GetFaces(); out.insert(out.end(), fl.begin(), fl.end()); return; }
    }
    catch (...) {}
    tag_t b = ResolveBody(t);
    if (b != NULL_TAG && b != t)
    {
        try
        {
            NXOpen::Body *bd = dynamic_cast<NXOpen::Body *>(NXOpen::NXObjectManager::Get(b));
            if (bd) { std::vector<NXOpen::Face *> fl = bd->GetFaces(); out.insert(out.end(), fl.begin(), fl.end()); }
        }
        catch (...) {}
    }
}

// 偏置面  nx_offsetface  args: face=<tag|体> offset= name=
extern "C" __declspec(dllexport) int OffsetFace(const char *args, char *msg, int msgLen)
{
    tag_t face = ArgTag(args, "face");
    if (face == NULL_TAG) { SetMsg(msg, msgLen, "需要 face="); return ENOTFOUND; }
    double off = ArgD(args, "offset", 1.0);
    std::string nm = ArgS(args, "name", "offsetface");

    std::vector<NXOpen::Face *> fs;
    CollectFaces(face, fs);
    if (fs.empty()) { SetMsg(msg, msgLen, "tag=%d 上找不到面", (int)face); return EARG; }

    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        if (!work) { SetMsg(msg, msgLen, "没有工作部件"); return EARG; }

        NXOpen::Features::OffsetFaceBuilder *b = work->Features()->CreateOffsetFaceBuilder(NULL);
        if (!b) { SetMsg(msg, msgLen, "创建 OffsetFaceBuilder 失败"); return EBUILD; }
        std::vector<NXOpen::SelectionIntentRule *> rules;
        rules.push_back(work->ScRuleFactory()->CreateRuleFaceDumb(fs));
        b->FaceCollector()->ReplaceRules(rules, false);
        char v[64];
        sprintf_s(v, sizeof(v), "%.6f", fabs(off));
        b->Distance()->SetRightHandSide(v);
        b->SetDirection(off < 0);
        NXOpen::Features::Feature *feat = b->CommitFeature();
        b->Destroy();
        if (!feat) { SetMsg(msg, msgLen, "提交失败"); return EBUILD; }
        UF_MODL_update();
        UF_OBJ_set_name(feat->Tag(), nm.c_str());
        SetMsg(msg, msgLen, "offsetFace ok faces=%d offset=%.3f feature=%d name=%s",
               (int)fs.size(), off, (int)feat->Tag(), nm.c_str());
        return OK;
    }
    catch (NXOpen::NXException &e) { SetMsg(msg, msgLen, "NXOpen 异常: %s", e.Message()); return ENXEXC; }
    catch (...) { SetMsg(msg, msgLen, "未知异常"); return EUNKNOWN; }
}

// 修剪延伸  nx_trimextend  args: target= tool= extend=1 keep=0|1 name=
extern "C" __declspec(dllexport) int TrimExtend(const char *args, char *msg, int msgLen)
{
    tag_t target = ArgTag(args, "target");
    tag_t tool = ArgTag(args, "tool");
    if (target == NULL_TAG) { SetMsg(msg, msgLen, "需要 target="); return ENOTFOUND; }
    if (tool == NULL_TAG) { SetMsg(msg, msgLen, "需要 tool="); return ENOTFOUND; }
    int extend = ArgI(args, "extend", 1);
    std::string nm = ArgS(args, "name", "trimextend");

    std::vector<NXOpen::Face *> tf, uf;
    CollectFaces(target, tf);
    CollectFaces(tool, uf);
    if (tf.empty()) { SetMsg(msg, msgLen, "target 上没有面"); return EARG; }
    if (uf.empty()) { SetMsg(msg, msgLen, "tool 上没有面"); return EARG; }

    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        if (!work) { SetMsg(msg, msgLen, "没有工作部件"); return EARG; }

        NXOpen::Features::TrimExtendBuilder *b = work->Features()->CreateTrimExtendBuilder(NULL);
        if (!b) { SetMsg(msg, msgLen, "创建 TrimExtendBuilder 失败"); return EBUILD; }
        std::vector<NXOpen::SelectionIntentRule *> r1, r2;
        // TrimExtend 要求选择"完整体"（所有边连通），所以能拿到体就用体规则，
        // 只给面会被判 "Target / Tool must contain all edges."
        NXOpen::Body *tb = dynamic_cast<NXOpen::Body *>(NXOpen::NXObjectManager::Get(ResolveBody(target)));
        if (tb)
        {
            std::vector<NXOpen::Body *> bs(1, tb);
            r1.push_back(work->ScRuleFactory()->CreateRuleBodyDumb(bs, true));
        }
        else r1.push_back(work->ScRuleFactory()->CreateRuleFaceDumb(tf));

        NXOpen::Body *ub = dynamic_cast<NXOpen::Body *>(NXOpen::NXObjectManager::Get(ResolveBody(tool)));
        if (ub)
        {
            std::vector<NXOpen::Body *> bs(1, ub);
            r2.push_back(work->ScRuleFactory()->CreateRuleBodyDumb(bs, true));
        }
        else r2.push_back(work->ScRuleFactory()->CreateRuleFaceDumb(uf));

        b->TargetCollector()->ReplaceRules(r1, false);
        b->ToolCollector()->ReplaceRules(r2, false);
        b->SetExtensionMethod(NXOpen::Features::TrimExtendBuilder::ExtensionMethodsNaturalCurvature);
        b->SetArrowSideOption(NXOpen::Features::TrimExtendBuilder::ArrowSideOptionsRetain);
        if (extend != 0)
        {
            b->TargetExtendDistance()->SetRightHandSide("5.0");
            b->ToolExtendDistance()->SetRightHandSide("5.0");
        }
        NXOpen::Features::Feature *feat = b->CommitFeature();
        b->Destroy();
        if (!feat) { SetMsg(msg, msgLen, "提交失败"); return EBUILD; }
        UF_MODL_update();
        UF_OBJ_set_name(feat->Tag(), nm.c_str());
        SetMsg(msg, msgLen, "trimExtend ok targetFaces=%d toolFaces=%d extend=%d feature=%d name=%s",
               (int)tf.size(), (int)uf.size(), extend, (int)feat->Tag(), nm.c_str());
        return OK;
    }
    catch (NXOpen::NXException &e) { SetMsg(msg, msgLen, "NXOpen 异常: %s", e.Message()); return ENXEXC; }
    catch (...) { SetMsg(msg, msgLen, "未知异常"); return EUNKNOWN; }
}

// 镜像特征  nx_mirrorfeat  args: srcs="f1;f2" px= py= pz= dx= dy= dz= name=
//   与 nx_mirror（镜像曲线/体）不同，这个镜像的是"特征"本身，能保持参数化。
extern "C" __declspec(dllexport) int MirrorFeature(const char *args, char *msg, int msgLen)
{
    std::string srcs = ArgS(args, "srcs", "");
    if (srcs.empty()) srcs = ArgS(args, "src", "");
    if (srcs.empty()) { SetMsg(msg, msgLen, "需要 srcs="); return EARG; }
    double o[3] = { ArgD(args, "px", 0), ArgD(args, "py", 0), ArgD(args, "pz", 0) };
    double nv[3] = { ArgD(args, "dx", 0), ArgD(args, "dy", 1), ArgD(args, "dz", 0) };
    std::string nm = ArgS(args, "name", "mirrorfeat");

    std::vector<tag_t> ts;
    SplitTags(srcs, ts);
    if (ts.empty()) { SetMsg(msg, msgLen, "找不到源对象"); return ENOTFOUND; }

    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        if (!work) { SetMsg(msg, msgLen, "没有工作部件"); return EARG; }

        std::vector<NXOpen::Features::Feature *> fts;
        for (size_t i = 0; i < ts.size(); i++)
        {
            NXOpen::Features::Feature *ft =
                dynamic_cast<NXOpen::Features::Feature *>(NXOpen::NXObjectManager::Get(ts[i]));
            if (!ft)
            {
                // 传的是体/曲线时，回溯到它所属的特征
                tag_t ftag = NULL_TAG;
                if (UF_MODL_ask_object_feat(ts[i], &ftag) == 0 && ftag != NULL_TAG)
                    ft = dynamic_cast<NXOpen::Features::Feature *>(NXOpen::NXObjectManager::Get(ftag));
            }
            if (ft) fts.push_back(ft);
        }
        if (fts.empty()) { SetMsg(msg, msgLen, "源对象里没有可镜像的特征"); return EARG; }

        NXOpen::Features::MirrorFeatureBuilder *b = work->Features()->CreateMirrorFeatureBuilder(NULL);
        if (!b) { SetMsg(msg, msgLen, "创建 MirrorFeatureBuilder 失败"); return EBUILD; }
        b->FeatureSet()->SetArray(fts);
        NXOpen::Plane *pl = work->Planes()->CreatePlane(
            NXOpen::Point3d(o[0], o[1], o[2]),
            NXOpen::Vector3d(nv[0], nv[1], nv[2]),
            NXOpen::SmartObject::UpdateOptionWithinModeling);
        b->SetPlaneConstructor(pl);
        b->SetPlaneOption(NXOpen::Features::MirrorFeatureBuilder::PlaneOptionsNew);
        NXOpen::Features::Feature *feat = b->CommitFeature();
        b->Destroy();
        if (!feat) { SetMsg(msg, msgLen, "提交失败"); return EBUILD; }
        UF_MODL_update();
        UF_OBJ_set_name(feat->Tag(), nm.c_str());
        SetMsg(msg, msgLen, "mirrorFeature ok srcs=%d feature=%d plane=(%.1f,%.1f,%.1f)/(%.2f,%.2f,%.2f) name=%s",
               (int)fts.size(), (int)feat->Tag(), o[0], o[1], o[2], nv[0], nv[1], nv[2], nm.c_str());
        return OK;
    }
    catch (NXOpen::NXException &e) { SetMsg(msg, msgLen, "NXOpen 异常: %s", e.Message()); return ENXEXC; }
    catch (...) { SetMsg(msg, msgLen, "未知异常"); return EUNKNOWN; }
}

// 桥接曲面  nx_bridgesurf  args: f1=<边|面> f2=<边|面> cont=1|2 name=
extern "C" __declspec(dllexport) int BridgeSurface(const char *args, char *msg, int msgLen)
{
    tag_t t1 = ArgTag(args, "f1");
    tag_t t2 = ArgTag(args, "f2");
    if (t1 == NULL_TAG || t2 == NULL_TAG) { SetMsg(msg, msgLen, "需要 f1= 和 f2=（边或面）"); return ENOTFOUND; }
    std::string nm = ArgS(args, "name", "bridgesurf");

    // 传面时取该面的第一条边，方便"选面即桥接"
    auto asEdge = [](tag_t t) -> NXOpen::Edge *
    {
        NXOpen::TaggedObject *o = NXOpen::NXObjectManager::Get(t);
        if (!o) return NULL;
        NXOpen::Edge *e = dynamic_cast<NXOpen::Edge *>(o);
        if (e) return e;
        NXOpen::Face *f = dynamic_cast<NXOpen::Face *>(o);
        if (f) { std::vector<NXOpen::Edge *> es = f->GetEdges(); return es.empty() ? NULL : es[0]; }
        NXOpen::Body *b = dynamic_cast<NXOpen::Body *>(o);
        if (b)
        {
            std::vector<NXOpen::Face *> fs = b->GetFaces();
            if (!fs.empty()) { std::vector<NXOpen::Edge *> es = fs[0]->GetEdges(); return es.empty() ? NULL : es[0]; }
        }
        return NULL;
    };

    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        if (!work) { SetMsg(msg, msgLen, "没有工作部件"); return EARG; }
        NXOpen::Edge *e1 = asEdge(t1);
        NXOpen::Edge *e2 = asEdge(t2);
        if (!e1 || !e2) { SetMsg(msg, msgLen, "f1/f2 上找不到边"); return EARG; }

        NXOpen::Features::BridgeSurfaceBuilder *b = work->Features()->CreateBridgeSurfaceBuilder(NULL);
        if (!b) { SetMsg(msg, msgLen, "创建 BridgeSurfaceBuilder 失败"); return EBUILD; }
        b->SetFirstEndObjectType(NXOpen::Features::BridgeSurfaceBuilder::EndObjectTypeEdge);
        b->FirstEdgeSelection()->SetValue(e1);
        b->SetSecondEndObjectType(NXOpen::Features::BridgeSurfaceBuilder::EndObjectTypeEdge);
        b->SecondEdgeSelection()->SetValue(e2);
        NXOpen::Features::Feature *feat = b->CommitFeature();
        b->Destroy();
        if (!feat) { SetMsg(msg, msgLen, "提交失败（两条边可能不匹配）"); return EBUILD; }
        UF_MODL_update();
        UF_OBJ_set_name(feat->Tag(), nm.c_str());
        SetMsg(msg, msgLen, "bridgeSurface ok e1=%d e2=%d feature=%d name=%s",
               (int)e1->Tag(), (int)e2->Tag(), (int)feat->Tag(), nm.c_str());
        return OK;
    }
    catch (NXOpen::NXException &e) { SetMsg(msg, msgLen, "NXOpen 异常: %s", e.Message()); return ENXEXC; }
    catch (...) { SetMsg(msg, msgLen, "未知异常"); return EUNKNOWN; }
}

// 修复曲面  nx_healsurf  args: body=<片体|特征> name=
//   把片体上小于公差的缝隙/错位自动缝合掉，A 级面拼合后必备
extern "C" __declspec(dllexport) int HealSurface(const char *args, char *msg, int msgLen)
{
    tag_t body = ArgTag(args, "body");
    if (body == NULL_TAG) { SetMsg(msg, msgLen, "需要 body="); return ENOTFOUND; }
    std::string nm = ArgS(args, "name", "healsurf");

    tag_t btag = ResolveBody(body);
    if (btag == NULL_TAG) { SetMsg(msg, msgLen, "body=%d 不是体，也不是能产出体的特征", (int)body); return EARG; }

    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        if (!work) { SetMsg(msg, msgLen, "没有工作部件"); return EARG; }
        NXOpen::Body *bd = dynamic_cast<NXOpen::Body *>(NXOpen::NXObjectManager::Get(btag));
        if (!bd) { SetMsg(msg, msgLen, "取体失败 tag=%d", (int)btag); return EARG; }

        NXOpen::Features::HealSurfaceBuilder *b =
            work->Features()->SynchronousEdgeCollection()->CreateHealSurfaceBuilder(NULL);
        if (!b) { SetMsg(msg, msgLen, "创建 HealSurfaceBuilder 失败"); return EBUILD; }
        std::vector<NXOpen::DisplayableObject *> objs(1, bd);
        b->SheetBodies()->SetArray(objs);
        NXOpen::Features::Feature *feat = b->CommitFeature();
        b->Destroy();
        if (!feat) { SetMsg(msg, msgLen, "提交失败（片体可能无需修复）"); return EBUILD; }
        UF_MODL_update();
        UF_OBJ_set_name(feat->Tag(), nm.c_str());
        SetMsg(msg, msgLen, "healSurface ok body=%d feature=%d name=%s",
               (int)btag, (int)feat->Tag(), nm.c_str());
        return OK;
    }
    catch (NXOpen::NXException &e)
    {
        // 片体本来就完好时 NX 会抛"没有裂口"，这属于正常结果而不是失败
        std::string m = e.Message() ? e.Message() : "";
        if (m.find("裂口") != std::string::npos || m.find("gap") != std::string::npos ||
            m.find("Gap") != std::string::npos)
        {
            SetMsg(msg, msgLen, "healSurface 无需修复（片体没有超差裂口）body=%d", (int)btag);
            return OK;
        }
        SetMsg(msg, msgLen, "NXOpen 异常: %s", m.c_str());
        return ENXEXC;
    }
    catch (...) { SetMsg(msg, msgLen, "未知异常"); return EUNKNOWN; }
}

// 修剪曲线  nx_trimcurve  args: curve=<tag|名> bound=<tag|名> x= y= z= ext=0|1
extern "C" __declspec(dllexport) int TrimCurve(const char *args, char *msg, int msgLen)
{
    tag_t cv = ArgTag(args, "curve");
    tag_t bd = ArgTag(args, "bound");
    if (cv == NULL_TAG) { SetMsg(msg, msgLen, "需要 curve="); return ENOTFOUND; }
    if (bd == NULL_TAG) { SetMsg(msg, msgLen, "需要 bound="); return ENOTFOUND; }
    int ext = ArgI(args, "ext", 0);
    double hp[3] = { ArgD(args, "x", 0), ArgD(args, "y", 0), ArgD(args, "z", 0) };

    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        if (!work) { SetMsg(msg, msgLen, "没有工作部件"); return EARG; }
        NXOpen::Curve *nc = dynamic_cast<NXOpen::Curve *>(NXOpen::NXObjectManager::Get(cv));
        if (!nc) { SetMsg(msg, msgLen, "curve=%d 不是曲线", (int)cv); return EARG; }
        NXOpen::DisplayableObject *nb =
            dynamic_cast<NXOpen::DisplayableObject *>(NXOpen::NXObjectManager::Get(bd));
        if (!nb) { SetMsg(msg, msgLen, "bound=%d 不是可用边界对象", (int)bd); return EARG; }

        NXOpen::Features::TrimCurveBuilder *b = work->Features()->CreateTrimCurveBuilder((NXOpen::Features::TrimCurve *)NULL);
        if (!b) { SetMsg(msg, msgLen, "创建 TrimCurveBuilder 失败"); return EBUILD; }

        std::vector<NXOpen::Curve *> cvs(1, nc);
        std::vector<NXOpen::SelectionIntentRule *> rules;
        rules.push_back(work->ScRuleFactory()->CreateRuleCurveDumb(cvs));
        NXOpen::Point3d p(hp[0], hp[1], hp[2]);
        b->CurvesToTrim()->AddToSection(rules, nc, NULL, NULL, p,
                                        NXOpen::Section::ModeCreate, false);

        b->SetFirstBoundingObjectOption(
            NXOpen::Features::TrimCurveBuilder::FirstBoundingObjectOptionsSelectObject);
        std::vector<NXOpen::TaggedObject *> bds(1, nb);
        b->FirstBoundingObject()->SetArray(bds);
        b->SetCurveEndOption(ext ? NXOpen::Features::TrimCurveBuilder::CurveEndOptionsEnd
                                 : NXOpen::Features::TrimCurveBuilder::CurveEndOptionsStart);

        NXOpen::Features::Feature *feat = b->CommitFeature();
        b->Destroy();
        if (!feat) { SetMsg(msg, msgLen, "提交失败（边界可能与曲线不相交）"); return EBUILD; }
        UF_MODL_update();
        SetMsg(msg, msgLen, "trimCurve ok curve=%d bound=%d feature=%d",
               (int)cv, (int)bd, (int)feat->Tag());
        return OK;
    }
    catch (NXOpen::NXException &e) { SetMsg(msg, msgLen, "NXOpen 异常: %s", e.Message()); return ENXEXC; }
    catch (...) { SetMsg(msg, msgLen, "未知异常"); return EUNKNOWN; }
}

// 拔模  nx_draft  args: face=<面|体> angle=<度> x= y= z= dx= dy= dz= name=
//   以 (dx,dy,dz) 为拔模方向，对指定面加 angle 度拔模角
extern "C" __declspec(dllexport) int Draft(const char *args, char *msg, int msgLen)
{
    tag_t face = ArgTag(args, "face");
    if (face == NULL_TAG) { SetMsg(msg, msgLen, "需要 face="); return ENOTFOUND; }
    double ang = ArgD(args, "angle", 3.0);
    double o[3] = { ArgD(args, "x", 0), ArgD(args, "y", 0), ArgD(args, "z", 0) };
    double dv[3] = { ArgD(args, "dx", 0), ArgD(args, "dy", 0), ArgD(args, "dz", 1) };
    std::string nm = ArgS(args, "name", "draft");

    std::vector<NXOpen::Face *> fs;
    CollectFaces(face, fs);
    if (fs.empty()) { SetMsg(msg, msgLen, "tag=%d 上找不到面", (int)face); return EARG; }

    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        if (!work) { SetMsg(msg, msgLen, "没有工作部件"); return EARG; }

        NXOpen::Features::DraftBuilder *b = work->Features()->CreateDraftBuilder(NULL);
        if (!b) { SetMsg(msg, msgLen, "创建 DraftBuilder 失败"); return EBUILD; }
        b->SetDistanceTolerance(0.01);
        b->SetAngleTolerance(0.5);   // 不给会报 "Angle tolerance is too small."

        // 拔模方向
        NXOpen::Direction *dir = work->Directions()->CreateDirection(
            NXOpen::Point3d(o[0], o[1], o[2]),
            NXOpen::Vector3d(dv[0], dv[1], dv[2]),
            NXOpen::SmartObject::UpdateOptionWithinModeling);
        b->SetDirection(dir);

        // 固定参考面（拔模的"不动面"，一般选底面/顶面）。不给会报"拔模参考缺失"
        tag_t refTag = ArgTag(args, "ref");
        if (refTag == NULL_TAG)
        { SetMsg(msg, msgLen, "需要 ref=（固定参考面，通常选底面或顶面）"); return ENOTFOUND; }
        std::vector<NXOpen::Face *> rf;
        CollectFaces(refTag, rf);
        if (rf.empty()) { SetMsg(msg, msgLen, "ref 上找不到面"); return EARG; }
        std::vector<NXOpen::SelectionIntentRule *> rr;
        rr.push_back(work->ScRuleFactory()->CreateRuleFaceDumb(rf));
        b->StationaryReference()->ReplaceRules(rr, false);

        // 面集 + 角度
        NXOpen::ScCollector *col = work->ScCollectors()->CreateCollector();
        std::vector<NXOpen::SelectionIntentRule *> rules;
        rules.push_back(work->ScRuleFactory()->CreateRuleFaceDumb(fs));
        col->ReplaceRules(rules, false);
        char av[64];
        sprintf_s(av, sizeof(av), "%.4f", ang);
        NXOpen::ExpressionCollectorSet *es =
            work->CreateExpressionCollectorSet(col, av, "Angle", 0);
        b->FaceSetAngleExpressionList()->Append(es);

        NXOpen::Features::Feature *feat = b->CommitFeature();
        b->Destroy();
        if (!feat) { SetMsg(msg, msgLen, "提交失败（面可能不是可拔模的侧面）"); return EBUILD; }
        UF_MODL_update();
        UF_OBJ_set_name(feat->Tag(), nm.c_str());
        SetMsg(msg, msgLen, "draft ok faces=%d angle=%.2f dir=(%.2f,%.2f,%.2f) feature=%d name=%s",
               (int)fs.size(), ang, dv[0], dv[1], dv[2], (int)feat->Tag(), nm.c_str());
        return OK;
    }
    catch (NXOpen::NXException &e) { SetMsg(msg, msgLen, "NXOpen 异常: %s", e.Message()); return ENXEXC; }
    catch (...) { SetMsg(msg, msgLen, "未知异常"); return EUNKNOWN; }
}

// 补片  nx_patch  args: target=<目标体> tool=<补片/面> reverse=0|1 name=
extern "C" __declspec(dllexport) int Patch(const char *args, char *msg, int msgLen)
{
    tag_t target = ArgTag(args, "target");
    tag_t tool = ArgTag(args, "tool");
    if (target == NULL_TAG) { SetMsg(msg, msgLen, "需要 target="); return ENOTFOUND; }
    if (tool == NULL_TAG) { SetMsg(msg, msgLen, "需要 tool=（补片或面）"); return ENOTFOUND; }
    int rev = ArgI(args, "reverse", 0);
    std::string nm = ArgS(args, "name", "patch");

    tag_t tbody = ResolveBody(target);
    if (tbody == NULL_TAG) { SetMsg(msg, msgLen, "target 不是体"); return EARG; }

    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        if (!work) { SetMsg(msg, msgLen, "没有工作部件"); return EARG; }
        NXOpen::Body *bd = dynamic_cast<NXOpen::Body *>(NXOpen::NXObjectManager::Get(tbody));
        if (!bd) { SetMsg(msg, msgLen, "取目标体失败"); return EARG; }
        NXOpen::DisplayableObject *td =
            dynamic_cast<NXOpen::DisplayableObject *>(NXOpen::NXObjectManager::Get(tool));
        if (!td) { SetMsg(msg, msgLen, "tool=%d 不是可显示对象", (int)tool); return EARG; }

        NXOpen::Features::PatchBuilder *b = work->Features()->CreatePatchBuilder(NULL);
        if (!b) { SetMsg(msg, msgLen, "创建 PatchBuilder 失败"); return EBUILD; }
        b->Target()->SetValue(bd);
        b->Tool()->SetValue(td);
        b->SetReverseDirection(rev != 0);
        NXOpen::Features::Feature *feat = b->CommitFeature();
        b->Destroy();
        if (!feat) { SetMsg(msg, msgLen, "提交失败（补片与目标体可能不相交）"); return EBUILD; }
        UF_MODL_update();
        UF_OBJ_set_name(feat->Tag(), nm.c_str());
        SetMsg(msg, msgLen, "patch ok target=%d tool=%d reverse=%d feature=%d name=%s",
               (int)tbody, (int)tool, rev, (int)feat->Tag(), nm.c_str());
        return OK;
    }
    catch (NXOpen::NXException &e) { SetMsg(msg, msgLen, "NXOpen 异常: %s", e.Message()); return ENXEXC; }
    catch (...) { SetMsg(msg, msgLen, "未知异常"); return EUNKNOWN; }
}

// 面接合  nx_facejoin  args: body=<体> faceidx=<序号> name=
//   NX2512 没有独立的 FaceJoinBuilder，用"优化面"实现同样的效果：
//   把同一曲面上被分割的相邻面片合并回一整张面。
extern "C" __declspec(dllexport) int FaceJoin(const char *args, char *msg, int msgLen)
{
    tag_t body = ArgTag(args, "body");
    if (body == NULL_TAG) { SetMsg(msg, msgLen, "需要 body="); return ENOTFOUND; }
    int idx = ArgI(args, "faceidx", -1);
    std::string nm = ArgS(args, "name", "facejoin");

    std::vector<NXOpen::Face *> fs;
    CollectFaces(body, fs);
    if (fs.empty()) { SetMsg(msg, msgLen, "body 上找不到面"); return EARG; }
    if (idx >= 0 && idx < (int)fs.size())
    {
        NXOpen::Face *one = fs[idx];
        fs.clear();
        fs.push_back(one);
    }

    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        if (!work) { SetMsg(msg, msgLen, "没有工作部件"); return EARG; }

        NXOpen::Features::OptimizeFaceBuilder *b = work->Features()->CreateOptimizeFaceBuilder();
        if (!b) { SetMsg(msg, msgLen, "创建 OptimizeFaceBuilder 失败"); return EBUILD; }
        std::vector<NXOpen::SelectionIntentRule *> rules;
        rules.push_back(work->ScRuleFactory()->CreateRuleFaceDumb(fs));
        b->FacesToOptimize()->ReplaceRules(rules, false);
        b->SetDistanceTolerance(0.01);
        b->SetCleanBody(false);
        NXOpen::NXObject *res = b->Commit();   // OptimizeFaceBuilder 是 Builder 基类，用 Commit()
        b->Destroy();
        if (!res) { SetMsg(msg, msgLen, "提交失败"); return EBUILD; }
        UF_MODL_update();
        UF_OBJ_set_name(res->Tag(), nm.c_str());
        SetMsg(msg, msgLen, "faceJoin ok faces=%d result=%d name=%s",
               (int)fs.size(), (int)res->Tag(), nm.c_str());
        return OK;
    }
    catch (NXOpen::NXException &e) { SetMsg(msg, msgLen, "NXOpen 异常: %s", e.Message()); return ENXEXC; }
    catch (...) { SetMsg(msg, msgLen, "未知异常"); return EUNKNOWN; }
}

// 自检：确认 DLL 能被加载
extern "C" __declspec(dllexport) int AnalyzePing(char *msg, int msgLen){
    SetMsg(msg, msgLen, "NxAnalyze ready");
    return OK;
}

// ------------------------------------------------------------------
// 面法向清单（2026-12-07）：诊断「最大面法向」为什么选错，用于验证
// 「平行面族面积投票」判据。只列面积 >= minarea 的面。
//   args: body=<tag> [minarea=100]
//   输出：f<idx>:t=<tag>,a=<面积>,n=<法向>,c=<面心>
// ------------------------------------------------------------------
extern "C" __declspec(dllexport) int FaceNormals(const char *args, char *msg, int msgLen)
{
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;

    char sbody[64] = {0};
    double minArea = 100.0;
    const char *p = (args ? strstr(args, "body=") : NULL);
    if (p)
    {
        p += 5;
        int i = 0;
        while (*p && *p != '\n' && *p != '\r' && *p != ' ' && i < 63) sbody[i++] = *p++;
        sbody[i] = 0;
    }
    p = (args ? strstr(args, "minarea=") : NULL);
    if (p) minArea = atof(p + 8);

    tag_t bd = (tag_t)atoi(sbody);
    int t = 0, s = 0;
    if (UF_OBJ_ask_type_and_subtype(bd, &t, &s) != 0 || t != UF_solid_type)
    {
        SetMsg(msg, msgLen, "body 无效 tag=%s", sbody);
        return EARG;
    }
    uf_list_p_t faces = NULL;
    if (UF_MODL_ask_body_faces(bd, &faces) != 0 || faces == NULL)
    {
        SetMsg(msg, msgLen, "取面列表失败");
        return EARG;
    }
    int nf = 0;
    UF_MODL_ask_list_count(faces, &nf);

    static char buf[16000];
    int off = 0, cnt = 0;
    off += sprintf_s(buf + off, sizeof(buf) - off, "total=%d minarea=%.1f\n", nf, minArea);

    for (int i = 0; i < nf; i++)
    {
        tag_t f = NULL_TAG;
        if (UF_MODL_ask_list_item(faces, i, &f) != 0 || f == NULL_TAG) continue;
        int ftype = 0;
        UF_MODL_ask_face_type(f, &ftype);

        double umm[4] = {0, 0, 0, 0};
        if (UF_MODL_ask_face_uv_minmax(f, umm) != 0) continue;
        double du = umm[1] - umm[0], dv = umm[3] - umm[2];
        if (du <= 0 || dv <= 0) continue;

        double area = 0, cx = 0, cy = 0, cz = 0;
        const int N = 5;
        for (int a = 0; a < N; a++)
        {
            for (int b = 0; b < N; b++)
            {
                double u = umm[0] + du * (a + 0.5) / N;
                double v = umm[2] + dv * (b + 0.5) / N;
                double pt[3] = {0}, d1[3] = {0}, d2[3] = {0};
                double uu[3] = {0}, vv[3] = {0}, nrm[3] = {0}, rad[2] = {0};
                double par[2] = {u, v};
                if (UF_MODL_ask_face_props(f, par, pt, d1, d2, uu, vv, nrm, rad) != 0) continue;
                double ax = d1[1] * d2[2] - d1[2] * d2[1];
                double ay = d1[2] * d2[0] - d1[0] * d2[2];
                double az = d1[0] * d2[1] - d1[1] * d2[0];
                double dA = sqrt(ax * ax + ay * ay + az * az) * (du / N) * (dv / N);
                area += dA;
                cx += pt[0] * dA; cy += pt[1] * dA; cz += pt[2] * dA;
            }
        }
        if (area <= 1e-9 || area < minArea) continue;
        cx /= area; cy /= area; cz /= area;

        double pt[3] = {0}, d1[3] = {0}, d2[3] = {0};
        double uu[3] = {0}, vv[3] = {0}, nrm[3] = {0}, rad[2] = {0};
        double par[2] = {umm[0] + du * 0.5, umm[2] + dv * 0.5};
        double nx = 0, ny = 0, nz = 1;
        if (UF_MODL_ask_face_props(f, par, pt, d1, d2, uu, vv, nrm, rad) == 0)
        {
            double ln = sqrt(nrm[0] * nrm[0] + nrm[1] * nrm[1] + nrm[2] * nrm[2]);
            if (ln > 1e-12) { nx = nrm[0] / ln; ny = nrm[1] / ln; nz = nrm[2] / ln; }
        }

        if (off > (int)sizeof(buf) - 220) break;
        off += sprintf_s(buf + off, sizeof(buf) - off,
                         "f%d:t=%d,a=%.1f,n=%.4f,%.4f,%.4f,c=%.1f,%.1f,%.1f\n",
                         i, (int)f, area, nx, ny, nz, cx, cy, cz);
        cnt++;
    }
    UF_MODL_delete_list(&faces);

    char head[128];
    sprintf_s(head, sizeof(head), "listed=%d/%d\n", cnt, nf);
    strncpy_s(msg, (size_t)msgLen, head, _TRUNCATE);
    strncat_s(msg, (size_t)msgLen, buf, _TRUNCATE);
    return OK;
}
//   args: body=<tag>        调 OrientMaxBody 摆正
//         testufsta=1       只调 ufsta，验证 UF_MB_add_actions 是否成功
// ------------------------------------------------------------------
extern "C" __declspec(dllexport) int OrientBtn(const char *args, char *msg, int msgLen)
{
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;

    char sbody[64] = {0};
    const char *p = (args ? strstr(args, "body=") : NULL);
    if (p)
    {
        p += 5;
        int i = 0;
        while (*p && *p != '\n' && *p != '\r' && *p != ' ' && i < 63) sbody[i++] = *p++;
        sbody[i] = 0;
    }
    int testUfsta = (args && strstr(args, "testufsta=1")) ? 1 : 0;

    // 可选：face=<tag> 走 OrientByFace（以指定面为 Z）
    char sface[64] = {0};
    {
        const char *pf = (args ? strstr(args, "face=") : NULL);
        if (pf)
        {
            pf += 5;
            int i = 0;
            while (*pf && *pf != '\n' && *pf != '\r' && *pf != ' ' && i < 63) sface[i++] = *pf++;
            sface[i] = 0;
        }
    }

    // NxOrientBtn.dll 与本 DLL 同目录（nx-mcp 根）
    char dll[MAX_PATH] = {0};
    HMODULE self = NULL;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCSTR>(&OrientBtn), &self);
    if (!self || GetModuleFileNameA(self, dll, MAX_PATH) == 0)
    {
        SetMsg(msg, msgLen, "取自身路径失败 err=%lu", GetLastError());
        return -2;
    }
    char *slash = strrchr(dll, '\\');
    if (slash) *(slash + 1) = 0;
    strcat_s(dll, MAX_PATH, "NxOrientBtn.dll");

    HMODULE h = LoadLibraryA(dll);
    if (!h)
    {
        SetMsg(msg, msgLen, "加载 NxOrientBtn.dll 失败 err=%lu path=%s", GetLastError(), dll);
        return -3;
    }

    if (testUfsta)
    {
        typedef void (*PFN_UFSTA)(char *, int *, int);
        PFN_UFSTA uf = (PFN_UFSTA)GetProcAddress(h, "ufsta");
        if (!uf) { FreeLibrary(h); SetMsg(msg, msgLen, "NxOrientBtn.dll 缺导出 ufsta"); return -4; }
        int retcod = -1;
        uf(NULL, &retcod, 0);
        FreeLibrary(h);
        SetMsg(msg, msgLen, "ufsta 执行完成 retcod=%d（0=UF_MB_add_actions 注册成功）dll=%s", retcod, dll);
        return OK;
    }

    typedef int (*PFN_ORIENT)(int, char *, int);
    const char *fnName = sface[0] ? "OrientByFace" : "OrientMaxBody";
    PFN_ORIENT fn = (PFN_ORIENT)GetProcAddress(h, fnName);
    if (!fn) { FreeLibrary(h); SetMsg(msg, msgLen, "NxOrientBtn.dll 缺导出 %s", fnName); return -4; }

    char inner[1024] = {0};
    int rc = fn(sface[0] ? atoi(sface) : atoi(sbody), inner, (int)sizeof(inner));
    FreeLibrary(h);
    SetMsg(msg, msgLen, "[%s] rc=%d %s", fnName, rc, inner);
    return rc;
}

// 转发到 NxUnfoldBtn.dll 的 RunUnfoldFaces：抽面 → 偏置 → 一步式展开（不弹窗）
// 用法：analyze fn=UnfoldFaces faces=123,456 offset=1
extern "C" __declspec(dllexport) int UnfoldFaces(const char *args, char *msg, int msgLen)
{
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;

    int faces[512] = {0};
    int nf = 0;
    const char *pf = (args ? strstr(args, "faces=") : NULL);
    if (!pf)
    {
        SetMsg(msg, msgLen, "缺 faces=<tag,tag,...>");
        return -2;
    }
    pf += 6;
    while (*pf && *pf != ' ' && *pf != '\n' && *pf != '\r' && nf < 512)
    {
        int v = atoi(pf);
        if (v > 0) faces[nf++] = v;
        while (*pf && *pf != ',' && *pf != ' ' && *pf != '\n' && *pf != '\r') pf++;
        if (*pf == ',') pf++;
    }
    if (nf == 0)
    {
        SetMsg(msg, msgLen, "faces= 解析出 0 个面");
        return -3;
    }
    int doOffset = (args && strstr(args, "offset=0")) ? 0 : 1;

    // NxUnfoldBtn.dll 与 NxAnalyze.dll 同目录（nx-mcp 根）
    char dll[MAX_PATH] = {0};
    HMODULE self = NULL;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCSTR>(&UnfoldFaces), &self);
    if (!self || GetModuleFileNameA(self, dll, MAX_PATH) == 0)
    {
        SetMsg(msg, msgLen, "取自身路径失败 err=%lu", GetLastError());
        return -4;
    }
    char *slash = strrchr(dll, '\\');
    if (slash) *(slash + 1) = 0;
    strcat_s(dll, MAX_PATH, "NxUnfoldBtn.dll");

    HMODULE h = LoadLibraryA(dll);
    if (!h)
    {
        SetMsg(msg, msgLen, "加载 NxUnfoldBtn.dll 失败 err=%lu path=%s", GetLastError(), dll);
        return -5;
    }
    typedef int (*PFN_UNFOLD)(int *, int, int, char *, int);
    PFN_UNFOLD fn = (PFN_UNFOLD)GetProcAddress(h, "RunUnfoldFaces");
    if (!fn)
    {
        FreeLibrary(h);
        SetMsg(msg, msgLen, "NxUnfoldBtn.dll 缺导出 RunUnfoldFaces");
        return -6;
    }
    char inner[1024] = {0};
    int rc = fn(faces, nf, doOffset, inner, (int)sizeof(inner));
    FreeLibrary(h);
    SetMsg(msg, msgLen, "[UnfoldFaces] rc=%d faces=%d offset=%d %s", rc, nf, doOffset, inner);
    return rc;
}

// Native sheet-metal conversion and flattening, invoked through the live bridge.
#include <NXOpen/Features_SheetMetal_ConvertToSheetmetalBuilder.hxx>
#include <NXOpen/Features_SheetMetal_FlatSolidBuilder.hxx>
#include <NXOpen/SelectEdge.hxx>

// ---------------- FlatProbe：探测钣金 FlatPattern 是否可用（只读，不改模型） ----------------
#include <NXOpen/Features_SheetMetal_SheetmetalManager.hxx>
#include <NXOpen/Features_SheetMetal_FlatPatternBuilder.hxx>
extern "C" __declspec(dllexport) int NativeFlatten(const char *args, char *msg, int msgLen)
{
    NXOpen::Session *session = NXOpen::Session::GetSession();
    NXOpen::Session::UndoMarkId mark = session->SetUndoMark(NXOpen::Session::MarkVisibilityVisible, "MCP native flatten");
    NXOpen::Builder *active = NULL;
    try
    {
        NXOpen::Part *work = session->Parts()->Work();
        NXOpen::Body *body = dynamic_cast<NXOpen::Body *>(NXOpen::NXObjectManager::Get(ArgTag(args, "body")));
        if (!work || !body) { SetMsg(msg, msgLen, "Invalid work part or body"); return EARG; }
        NXOpen::Face *base = NULL;
        double largest = -1.0;
        for (NXOpen::Face *face : body->GetFaces())
        {
            int type = 0;
            UF_MODL_ask_face_type(face->Tag(), &type);
            if (type != 22) continue;
            double box[6] = {0};
            if (UF_MODL_ask_bounding_box(face->Tag(), box)) continue;
            double dx = box[3] - box[0], dy = box[4] - box[1], dz = box[5] - box[2];
            double score = dx * dy + dy * dz + dz * dx;
            if (score > largest) { largest = score; base = face; }
        }
        if (!base) { SetMsg(msg, msgLen, "No planar base face"); return EARG; }
        auto sm = work->Features()->SheetmetalManager();
        if (!sm->IsSheetmetalBody(body))
        {
            auto convert = sm->CreateConvertToSheetmetalFeatureBuilder(NULL);
            active = convert;
            convert->SetBaseFace(base);
            convert->Commit();
            convert->Destroy();
            active = NULL;
        }
        auto flat = sm->CreateFlatPatternBuilder(NULL);
        active = flat;
        flat->UpwardFace()->SetValue(base);
        std::vector<NXOpen::Edge *> edges = base->GetEdges();
        if (!edges.empty()) flat->XAxisEdge()->SetValue(edges[0]);
        flat->SetAssociative(true);
        flat->SetKeepFlatSolidExternal(true);
        NXOpen::NXObject *result = flat->Commit();
        unsigned int tag = result ? result->Tag() : 0;
        flat->Destroy();
        active = NULL;
        SetMsg(msg, msgLen, "feature=%u base=%u body=%u", tag, base->Tag(), body->Tag());
        return OK;
    }
    catch (const NXOpen::NXException &e)
    {
        if (active) { try { active->Destroy(); } catch (...) {} }
        session->UndoToMark(mark, NULL);
        SetMsg(msg, msgLen, "NativeFlatten code=%d %s (rolled back)", e.ErrorCode(), e.Message());
        return ENXEXC;
    }
    catch (...)
    {
        if (active) { try { active->Destroy(); } catch (...) {} }
        session->UndoToMark(mark, NULL);
        SetMsg(msg, msgLen, "NativeFlatten failed (rolled back)");
        return EUNKNOWN;
    }
}

extern "C" __declspec(dllexport) int FlatProbe(const char *args, char *msg, int msgLen)
{
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;
    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess ? sess->Parts()->Work() : NULL;
        if (!work) { SetMsg(msg, msgLen, "no work part"); return -2; }
        NXOpen::Features::FeatureCollection *fc = work->Features();
        if (!fc) { SetMsg(msg, msgLen, "no FeatureCollection"); return -3; }
        NXOpen::Features::SheetMetal::SheetmetalManager *sm = fc->SheetmetalManager();
        if (!sm) { SetMsg(msg, msgLen, "SheetmetalManager NULL"); return -4; }
        NXOpen::Features::SheetMetal::FlatPatternBuilder *b = NULL;
        try { b = sm->CreateFlatPatternBuilder(NULL); }
        catch (const NXOpen::NXException &e)
        {
            SetMsg(msg, msgLen, "CreateFlatPatternBuilder exception code=%d msg=%s", e.ErrorCode(), e.Message());
            return -5;
        }
        if (!b) { SetMsg(msg, msgLen, "builder NULL (license/module unavailable)"); return -6; }

        // 顺带检查指定 body 是否为钣金体
        char bodyInfo[512] = {0};
        const char *pa = (args ? strstr(args, "body=") : NULL);
        if (pa)
        {
            tag_t bt = (tag_t)atoi(pa + 5);
            NXOpen::TaggedObject *to = NXOpen::NXObjectManager::Get(bt);
            NXOpen::Body *body = dynamic_cast<NXOpen::Body *>(to);
            if (body)
            {
                bool isSM = sm->IsSheetmetalBody(body);
                double th = 0.0;
                try { th = sm->GetBodyThickness(body); } catch (...) {}
                _snprintf_s(bodyInfo, sizeof(bodyInfo), _TRUNCATE,
                            " | body %u isSheetmetal=%d thickness=%.4f",
                            (unsigned)bt, isSM ? 1 : 0, th);
            }
            else strncpy_s(bodyInfo, sizeof(bodyInfo), " | body not found", _TRUNCATE);
        }

        char info[512] = {0};
        try
        {
            _snprintf_s(info, sizeof(info), _TRUNCATE,
                        "builder OK; orientation=%d; associative=%d",
                        (int)b->Orientation(), b->Associative() ? 1 : 0);
        }
        catch (...) { strncpy_s(info, sizeof(info), "builder OK; read prop failed", _TRUNCATE); }
        b->Destroy();
        strcat_s(info, sizeof(info), bodyInfo);
        SetMsg(msg, msgLen, "%s", info);
        return 0;
    }
    catch (const NXOpen::NXException &e)
    {
        SetMsg(msg, msgLen, "NXException code=%d msg=%s", e.ErrorCode(), e.Message());
        return -7;
    }
    catch (...) { SetMsg(msg, msgLen, "unknown exception"); return -8; }
}

// ---------------- SetBodyColor: set display color of a body and all its faces (no geometry change) ----------------
// usage: analyze fn=SetBodyColor body=<tag> color=<NX color index 1..216>
#include <uf_disp.h>
extern "C" __declspec(dllexport) int SetBodyColor(const char *args, char *msg, int msgLen)
{
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;
    tag_t body = ArgTag(args, "body");
    const char *pc = (args ? strstr(args, "color=") : NULL);
    if (!body || !pc)
    {
        SetMsg(msg, msgLen, "need body=<tag> color=<index>");
        return EARG;
    }
    int color = atoi(pc + 6);
    if (color < 1 || color > 216)
    {
        SetMsg(msg, msgLen, "color out of range 1..216: %d", color);
        return EARG;
    }
    int rcBody = UF_OBJ_set_color(body, color);
    int nf = 0, nOk = 0;
    uf_list_p_t fl = NULL;
    if (UF_MODL_ask_body_faces(body, &fl) == 0 && fl != NULL)
    {
        UF_MODL_ask_list_count(fl, &nf);
        for (int i = 0; i < nf; i++)
        {
            tag_t f = NULL_TAG;
            UF_MODL_ask_list_item(fl, i, &f);
            if (f != NULL_TAG && UF_OBJ_set_color(f, color) == 0) nOk++;
        }
        UF_MODL_delete_list(&fl);
    }
    UF_DISP_regenerate_display();
    SetMsg(msg, msgLen, "[SetBodyColor] body=%u color=%d rcBody=%d faces=%d/%d", (unsigned)body, color, rcBody, nOk, nf);
    return (rcBody == 0) ? OK : rcBody;
}

// ---------------- BendProbe: convert to sheetmetal -> list bend faces -> ALWAYS roll back ----------------
// usage: analyze fn=BendProbe body=<tag> [zero=1]
extern "C" __declspec(dllexport) int BendProbe(const char *args, char *msg, int msgLen)
{
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;
    NXOpen::Session *session = NXOpen::Session::GetSession();
    NXOpen::Session::UndoMarkId mark = session->SetUndoMark(NXOpen::Session::MarkVisibilityVisible, "MCP bend probe");
    NXOpen::Builder *active = NULL;
    try
    {
        const char *pz = (args ? strstr(args, "zero=") : NULL);
        bool zero = pz ? (atoi(pz + 5) != 0) : true;
        NXOpen::Part *work = session->Parts()->Work();
        NXOpen::Body *body = dynamic_cast<NXOpen::Body *>(NXOpen::NXObjectManager::Get(ArgTag(args, "body")));
        if (!work || !body) { SetMsg(msg, msgLen, "Invalid work part or body"); return EARG; }
        NXOpen::Face *base = NULL;
        double largest = -1.0;
        for (NXOpen::Face *face : body->GetFaces())
        {
            int type = 0;
            UF_MODL_ask_face_type(face->Tag(), &type);
            if (type != 22) continue;
            double box[6] = {0};
            if (UF_MODL_ask_bounding_box(face->Tag(), box)) continue;
            double dx = box[3] - box[0], dy = box[4] - box[1], dz = box[5] - box[2];
            double score = dx * dy + dy * dz + dz * dx;
            if (score > largest) { largest = score; base = face; }
        }
        if (!base) { SetMsg(msg, msgLen, "No planar base face"); return EARG; }
        auto sm = work->Features()->SheetmetalManager();
        if (!sm->IsSheetmetalBody(body))
        {
            auto convert = sm->CreateConvertToSheetmetalFeatureBuilder(NULL);
            active = convert;
            convert->SetBaseFace(base);
            convert->SetMaintainZeroBendRadius(zero);
            convert->Commit();
            convert->Destroy();
            active = NULL;
        }
        char buf[3000];
        int off = 0;
        bool isSM = sm->IsSheetmetalBody(body);
        double th = 0.0;
        try { th = sm->GetBodyThickness(body); } catch (...) {}
        std::vector<NXOpen::Face *> faces;
        std::vector<NXOpen::Features::SheetMetal::SheetmetalBendState> states;
        if (isSM) { try { sm->GetInnerBendFaces(body, faces, states); } catch (...) {} }
        off += sprintf_s(buf + off, sizeof(buf) - off, "zero=%d isSM=%d th=%.3f bends=%d |", zero ? 1 : 0, isSM ? 1 : 0, th, (int)faces.size());
        for (size_t i = 0; i < faces.size() && i < 40 && off < (int)sizeof(buf) - 160; i++)
        {
            double box[6] = {0};
            UF_MODL_ask_bounding_box(faces[i]->Tag(), box);
            double r = -1.0, a = -1.0; int st = -1;
            try
            {
                auto bp = sm->GetBendParameters(faces[i]);
                r = bp.InnerRadius; a = bp.BendAngle; st = (int)bp.BendState;
            }
            catch (...) {}
            off += sprintf_s(buf + off, sizeof(buf) - off, " b%u:r=%.3f,ang=%.4f,st=%d,c=%.1f,%.1f,%.1f |", (unsigned)faces[i]->Tag(), r, a, st, (box[0] + box[3]) / 2, (box[1] + box[4]) / 2, (box[2] + box[5]) / 2);
        }
        const char *pf = (args ? strstr(args, "faces=") : NULL);
        if (pf)
        {
            pf += 6;
            while (*pf && *pf != ' ' && off < (int)sizeof(buf) - 140)
            {
                char *endp = NULL;
                unsigned long t = strtoul(pf, &endp, 10);
                if (!t || endp == pf) break;
                pf = endp;
                NXOpen::Face *ff = dynamic_cast<NXOpen::Face *>(NXOpen::NXObjectManager::Get((tag_t)t));
                if (!ff) off += sprintf_s(buf + off, sizeof(buf) - off, " face%lu:notfound |", t);
                else
                {
                    try
                    {
                        int ft = (int)sm->GetFaceType(ff);
                        int fl = (int)sm->GetFaceLayer(ff);
                        off += sprintf_s(buf + off, sizeof(buf) - off, " face%lu:type=%d,layer=%d |", t, ft, fl);
                    }
                    catch (...) { off += sprintf_s(buf + off, sizeof(buf) - off, " face%lu:err |", t); }
                }
                if (*pf == ',') pf++;
            }
        }
        if (args && strstr(args, "scan=1") && off < (int)sizeof(buf) - 600)
        {
            int cnt[5] = {0, 0, 0, 0, 0};
            int nd = 0;
            double ub[6] = {1e30, 1e30, 1e30, -1e30, -1e30, -1e30};
            char dl[1200] = {0};
            int dn = 0;
            for (NXOpen::Face *f : body->GetFaces())
            {
                int t = 0;
                try { t = (int)sm->GetFaceType(f); } catch (...) { continue; }
                if (t < 0 || t > 4) t = 0;
                cnt[t]++;
                if (t == 3)
                {
                    double b[6] = {0};
                    UF_MODL_ask_bounding_box(f->Tag(), b);
                    for (int k = 0; k < 3; k++)
                    {
                        if (b[k] < ub[k]) ub[k] = b[k];
                        if (b[k + 3] > ub[k + 3]) ub[k + 3] = b[k + 3];
                    }
                    if (nd < 12 && dn < (int)sizeof(dl) - 100)
                        dn += sprintf_s(dl + dn, sizeof(dl) - dn, " d%u(%.1f,%.1f,%.1f)", (unsigned)f->Tag(), (b[0] + b[3]) / 2, (b[1] + b[4]) / 2, (b[2] + b[5]) / 2);
                    nd++;
                }
            }
            off += sprintf_s(buf + off, sizeof(buf) - off, " scan: unk=%d web=%d bend=%d deform=%d thick=%d | deformBox=(%.1f,%.1f,%.1f)-(%.1f,%.1f,%.1f) |%s |",
                             cnt[0], cnt[1], cnt[2], cnt[3], cnt[4], ub[0], ub[1], ub[2], ub[3], ub[4], ub[5], dl);
        }
        if (args && strstr(args, "hem="))
        {
            int hn = 0, shown = 0;
            off += sprintf_s(buf + off, sizeof(buf) - off, " hem:");
            for (NXOpen::Face *f : body->GetFaces())
            {
                double b[6] = {0};
                if (UF_MODL_ask_bounding_box(f->Tag(), b)) continue;
                double cx = (b[0] + b[3]) / 2, cz = (b[2] + b[5]) / 2;
                if (cx < 76.0 || cx > 86.0 || cz < 107.5 || cz > 109.5) continue;
                hn++;
                int t = -1, l = -1;
                try { t = (int)sm->GetFaceType(f); l = (int)sm->GetFaceLayer(f); } catch (...) {}
                if (strstr(args, "hem=2") && t == 4) continue;
                if (shown >= 24 || off >= (int)sizeof(buf) - 160) continue;
                off += sprintf_s(buf + off, sizeof(buf) - off, " h%u:t%d,l%d,x%.1f,z%.1f |", (unsigned)f->Tag(), t, l, cx, cz);
                shown++;
            }
            off += sprintf_s(buf + off, sizeof(buf) - off, " total=%d |", hn);
        }
        session->UndoToMark(mark, NULL);
        SetMsg(msg, msgLen, "%s (rolled back)", buf);
        return OK;
    }
    catch (const NXOpen::NXException &e)
    {
        if (active) { try { active->Destroy(); } catch (...) {} }
        session->UndoToMark(mark, NULL);
        SetMsg(msg, msgLen, "BendProbe code=%d %s (rolled back)", e.ErrorCode(), e.Message());
        return ENXEXC;
    }
    catch (...)
    {
        if (active) { try { active->Destroy(); } catch (...) {} }
        session->UndoToMark(mark, NULL);
        SetMsg(msg, msgLen, "BendProbe failed (rolled back)");
        return EUNKNOWN;
    }
}

// ---------------- FaceBoxes: READ-ONLY. list faces whose bbox center is inside a region ----------------
// usage: analyze fn=FaceBoxes body=<tag> [x0= x1= z0= z1=] [max=30]
extern "C" __declspec(dllexport) int FaceBoxes(const char *args, char *msg, int msgLen)
{
    tag_t body = ArgTag(args, "body");
    if (body == NULL_TAG) { SetMsg(msg, msgLen, "FaceBoxes: body not found"); return ENOTFOUND; }
    double x0 = ArgD(args, "x0", 76.0), x1 = ArgD(args, "x1", 86.0);
    double z0 = ArgD(args, "z0", 107.0), z1 = ArgD(args, "z1", 110.0);
    int maxn = ArgI(args, "max", 30);
    std::vector<tag_t> fs;
    BodyFaces(body, fs);
    std::string out;
    int hit = 0, shown = 0;
    for (size_t i = 0; i < fs.size(); i++)
    {
        double b[6] = {0};
        if (UF_MODL_ask_bounding_box(fs[i], b) != 0) continue;
        double cx = (b[0] + b[3]) / 2, cz = (b[2] + b[5]) / 2;
        if (cx < x0 || cx > x1 || cz < z0 || cz > z1) continue;
        hit++;
        if (shown >= maxn) continue;
        int ft = 0;
        UF_MODL_ask_face_type(fs[i], &ft);
        char tmp[200];
        sprintf_s(tmp, sizeof(tmp), "f%u:t%d,x%.2f..%.2f,y%.1f..%.1f,z%.3f..%.3f | ",
                  (unsigned)fs[i], ft, b[0], b[3], b[1], b[4], b[2], b[5]);
        out += tmp;
        shown++;
    }
    SetMsg(msg, msgLen, "FaceBoxes body=%u faces=%d hit=%d shown=%d | %s",
           (unsigned)body, (int)fs.size(), hit, shown, out.c_str());
    return OK;
}

// ---------------- HemUnfold: replace a closed (zero-radius) hem by a flat strip ----------------
// usage: analyze fn=HemUnfold body=<tag> cyl=<hem arc face tag> [xend=84.99] [y0=-204.7 y1=204.7] [th=] [sm=1] [keep=1]
// default: ALWAYS rolled back unless keep=1
static tag_t HemMkBlock(double x, double y, double z, double l, double w, double h)
{
    char sl[64], sw[64], sh[64];
    sprintf_s(sl, sizeof(sl), "%.6f", l);
    sprintf_s(sw, sizeof(sw), "%.6f", w);
    sprintf_s(sh, sizeof(sh), "%.6f", h);
    double corner[3] = { x, y, z };
    char *edges[3] = { sl, sw, sh };
    tag_t feat = NULL_TAG, bd = NULL_TAG;
    if (UF_MODL_create_block1(UF_NULLSIGN, corner, edges, &feat) != 0 || feat == NULL_TAG) return NULL_TAG;
    UF_MODL_ask_feat_body(feat, &bd);
    return bd;
}

// Delete every solid body in the work part except the tags listed in keep= (comma separated).
// Used to purge half-finished debug bodies left by keepfail / dry runs.
extern "C" __declspec(dllexport) int HemCleanup(const char *args, char *msg, int msgLen)
{
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;
    try
    {
        std::vector<tag_t> keep;
        SplitTags(ArgS(args, "keep", ""), keep);
        tag_t part = UF_PART_ask_display_part();
        if (part == NULL_TAG) { SetMsg(msg, msgLen, "HemCleanup: no work part"); return ENOTFOUND; }
        std::vector<tag_t> bodies;
        tag_t o = NULL_TAG;
        while (UF_OBJ_cycle_objs_in_part(part, UF_solid_type, &o) == 0 && o != NULL_TAG)
        {
            int ty = 0, st = 0;
            if (UF_OBJ_ask_type_and_subtype(o, &ty, &st) != 0 || st != UF_solid_body_subtype) continue;
            bool keepIt = false;
            for (tag_t k : keep) if (k == o) keepIt = true;
            if (!keepIt) bodies.push_back(o);
        }
        int removed = 0;
        for (tag_t b : bodies)
            if (UF_OBJ_delete_object(b) == 0) ++removed;
        UF_DISP_regenerate_display();
        SetMsg(msg, msgLen, "HemCleanup: removed=%d kept=%d", removed, (int)keep.size());
        return OK;
    }
    catch (const NXOpen::NXException &e) { SetMsg(msg, msgLen, "HemCleanup: %s", e.Message()); return ENXEXC; }
    catch (...) { SetMsg(msg, msgLen, "HemCleanup: unknown failure"); return EUNKNOWN; }
}

static bool ShowHemFlatSolid(NXOpen::Part *part, tag_t flat)
{
    if (!part || part->Tag() != UF_PART_ask_display_part()) return false;
    auto *result = dynamic_cast<NXOpen::Body *>(NXOpen::NXObjectManager::Get(flat));
    int type = 0;
    double box[6] = {};
    if (!result || result->OwningPart() != part || UF_MODL_ask_body_type(flat, &type) != 0 ||
        type != UF_MODL_SOLID_BODY || UF_MODL_ask_bounding_box(flat, box) != 0) return false;
    auto *view = part->ModelingViews()->WorkView();
    if (!view) return false;
    result->Unblank();
    for (auto *other : *part->Bodies())
        if (other->Tag() != flat && !other->IsBlanked()) other->Blank();
    const bool xLong = box[3] - box[0] > box[4] - box[1];
    const NXOpen::Matrix3x3 portrait = xLong
        ? NXOpen::Matrix3x3(0, -1, 0, 1, 0, 0, 0, 0, 1)
        : NXOpen::Matrix3x3(1, 0, 0, 0, 1, 0, 0, 0, 1);
    view->Orient(portrait);
    UF_DISP_regenerate_display();
    view->FitToObjects({result});
    return !result->IsBlanked();
}

extern "C" __declspec(dllexport) int HemShowFlatSolid(const char *args, char *msg, int msgLen)
{
    auto *session = NXOpen::Session::GetSession();
    auto *part = session->Parts()->Work();
    const tag_t flat = ArgTag(args, "body");
    char name[UF_OBJ_NAME_LEN + 1] = {};
    if (!part || flat == NULL_TAG || UF_OBJ_ask_name(flat, name) != 0 || strcmp(name, "HEM_FLAT_SOLID") != 0)
    { SetMsg(msg, msgLen, "HemShowFlatSolid: expected a named hem result in the work part"); return EARG; }
    const auto mark = session->SetUndoMark(NXOpen::Session::MarkVisibilityVisible, "Show hem flat solid");
    try
    {
        if (ShowHemFlatSolid(part, flat))
        {
            int visible = 0;
            for (auto *body : *part->Bodies()) if (!body->IsBlanked()) ++visible;
            SetMsg(msg, msgLen, "HemShowFlatSolid: body=%u visible bodies=%d; portrait top view", (unsigned)flat, visible);
            return OK;
        }
    }
    catch (...) {}
    session->UndoToMark(mark, NULL);
    SetMsg(msg, msgLen, "HemShowFlatSolid: could not present the selected flat solid");
    return EBUILD;
}

static void ShowHemResult(tag_t body)
{
    UF_OBJ_disp_props_t properties{};
    int layerStatus = UF_LAYER_INACTIVE_LAYER;
    if (UF_OBJ_ask_display_properties(body, &properties) != 0)
        throw std::runtime_error("Could not read the unfolded body display properties");
    // Internal construction features can put the final solid on an NX reserved layer.
    if (properties.layer < UF_LAYER_MIN_LAYER || properties.layer > UF_LAYER_MAX_LAYER ||
        UF_LAYER_ask_status(properties.layer, &layerStatus) != 0 || layerStatus == UF_LAYER_INACTIVE_LAYER)
    {
        int workLayer = 0;
        if (UF_LAYER_ask_work_layer(&workLayer) != 0 ||
            UF_OBJ_set_layer_allow_hidden(body, workLayer) != 0 ||
            UF_OBJ_ask_display_properties(body, &properties) != 0 || properties.layer != workLayer)
            throw std::runtime_error("Could not move the unfolded body to the work layer");
    }
    if (UF_OBJ_set_blank_status(body, UF_OBJ_NOT_BLANKED) != 0)
        throw std::runtime_error("Could not show the unfolded body");
}

static bool HemBodyInWorkView(tag_t body, UF_VIEW_cycle_objects_t filter)
{
    tag_t object = NULL_TAG;
    while (UF_VIEW_cycle_objects(NULL_TAG, filter, &object) == 0 && object != NULL_TAG)
        if (object == body) return true;
    return false;
}

extern "C" __declspec(dllexport) int HemInspectDisplay(const char *args, char *msg, int msgLen)
{
    const tag_t body = ArgTag(args, "body");
    UF_OBJ_disp_props_t properties{};
    int layerStatus = -1;
    int display = -1;
    if (!body || UF_OBJ_ask_display_properties(body, &properties) != 0)
    {
        SetMsg(msg, msgLen, "HemInspectDisplay: invalid object");
        return EARG;
    }
    if (ArgI(args, "show", 0))
    {
        char name[UF_OBJ_NAME_BUFSIZE]{};
        if (UF_OBJ_ask_name(body, name) != 0 || strcmp(name, "HEM_OPENED_SOLID") != 0)
            return EARG;
        try { ShowHemResult(body); }
        catch (const std::exception &e) { SetMsg(msg, msgLen, "%s", e.what()); return EBUILD; }
        UF_DISP_regenerate_display();
        UF_OBJ_ask_display_properties(body, &properties);
    }
    UF_LAYER_ask_status(properties.layer, &layerStatus);
    UF_DISP_ask_display(&display);
    SetMsg(msg, msgLen, "body=%u blank=%d layer=%d layerStatus=%d display=%d visible=%d erased=%d",
           (unsigned)body, properties.blank_status, properties.layer, layerStatus, display,
           HemBodyInWorkView(body, UF_VIEW_VISIBLE_OBJECTS), HemBodyInWorkView(body, UF_VIEW_ERASED_OBJECTS));
    return OK;
}

extern "C" __declspec(dllexport) int InspectUnfoldComparison(const char *args, char *msg, int msgLen)
{
    tag_t body = ArgTag(args, "body");
    auto path = ArgS(args, "file", "");
    auto copy = ArgS(args, "copy", "");
    auto folded = ArgTag(args, "folded");
    if (!copy.empty() && folded)
    {
        int rc = UF_PART_export(copy.c_str(), 1, &folded);
        SetMsg(msg, msgLen, "Exported diagnostic copy, rc=%d", rc);
        return rc;
    }
    uf_list_p_t edges = nullptr;
    if (!body || path.empty() || UF_MODL_ask_body_edges(body, &edges) || !edges) return EARG;
    FILE *out = nullptr;
    if (fopen_s(&out, path.c_str(), "wx") || !out)
    {
        UF_MODL_delete_list(&edges);
        return EARG;
    }
    auto sample = [&](tag_t object, int kind)
    {
        UF_OBJ_disp_props_t props{};
        UF_OBJ_ask_display_properties(object, &props);
        int count = 0;
        double *points = nullptr;
        if (UF_MODL_ask_curve_points(object, .002, .05, .5, &count, &points) == 0 && points)
        {
            for (int i = 0; i < count; ++i)
                fprintf(out, "%d,%u,%d,%d,%d,%.9f,%.9f,%.9f\n", kind, (unsigned)object,
                        props.color, props.layer, props.blank_status, points[3*i], points[3*i+1], points[3*i+2]);
        }
        if (points) UF_free(points);
    };
    int count = 0;
    UF_MODL_ask_list_count(edges, &count);
    for (int i = 0; i < count; ++i)
    {
        tag_t edge = NULL_TAG;
        if (UF_MODL_ask_list_item(edges, i, &edge) == 0 && edge) sample(edge, 0);
    }
    UF_MODL_delete_list(&edges);
    tag_t spline = NULL_TAG;
    while (UF_OBJ_cycle_objs_in_part(UF_PART_ask_display_part(), UF_spline_type, &spline) == 0 && spline)
        if (HemBodyInWorkView(spline, UF_VIEW_VISIBLE_OBJECTS)) sample(spline, 1);
    fclose(out);
    size_t used = (size_t)snprintf(msg, msgLen, "Sampled %d body edges and visible splines", count);
    auto *work = NXOpen::Session::GetSession()->Parts()->Work();
    auto *sm = work->Features()->SheetmetalManager();
    for (auto *feature : work->Features()->GetFeatures())
    {
        if (strcmp(feature->FeatureType().GetText(), "Universal_Unform") != 0) continue;
        if (used >= (size_t)msgLen) break;
        used += snprintf(msg + used, msgLen - used, " | feat=%u", (unsigned)feature->Tag());
        for (auto *exp : feature->GetExpressions())
        {
            if (used >= (size_t)msgLen) break;
            used += snprintf(msg + used, msgLen - used, " %s", exp->Equation().GetText());
        }
    }
    for (const char *key : {"body", "folded"})
    {
        auto tag = ArgTag(args, key);
        if (!tag || used >= (size_t)msgLen) continue;
        auto *solid = dynamic_cast<NXOpen::Body *>(NXOpen::NXObjectManager::Get(tag));
        if (!solid) continue;
        bool isSheetmetal = sm->IsSheetmetalBody(solid);
        used += snprintf(msg + used, msgLen - used, " | %s=%u SM=%d", key, (unsigned)tag, isSheetmetal);
        if (!isSheetmetal) continue;
        std::vector<NXOpen::Face *> bends;
        std::vector<NXOpen::Features::SheetMetal::SheetmetalBendState> states;
        sm->GetInnerBendFaces(solid, bends, states);
        for (auto *bend : bends)
        {
            if (used >= (size_t)msgLen) break;
            const auto info = sm->GetBendParameters(bend);
            used += snprintf(msg + used, msgLen - used, " R%.6f K%.6f A%.6f", info.InnerRadius, info.NeutralFactor, info.BendAngle);
        }
    }
    return OK;
}

static constexpr char hemFeatureClass[] = "NXOpen::CustomFeature::LayoutHemUnfold";

static constexpr char hemGroupKey[] = "LAYOUT_HEM_MODEL_GROUP";

static NXOpen::Features::FeatureGroup *FindHemGroup(NXOpen::Part *part, const NXOpen::NXString &key)
{
    using namespace NXOpen;
    using namespace NXOpen::Features;
    if (strncmp(key.GetText(), "HEM-", 4) != 0)
        return dynamic_cast<FeatureGroup *>(part->Features()->FindObject(key));
    for (auto *feature : part->Features()->GetFeatures())
    {
        auto *group = dynamic_cast<FeatureGroup *>(feature);
        if (group && group->HasUserAttribute(hemGroupKey, NXObject::AttributeTypeString, -1) &&
            strcmp(group->GetStringUserAttribute(hemGroupKey, -1).GetText(), key.GetText()) == 0)
            return group;
    }
    return nullptr;
}

static void HideHemConstructionBodies(NXOpen::Part *part, const std::unordered_set<tag_t> &existing, tag_t result)
{
    for (auto *candidate : *part->Bodies())
        if (candidate->Tag() != result && !existing.count(candidate->Tag()) && !candidate->IsBlanked())
            candidate->Blank();
}

static tag_t FindOpenedHemBody(const std::vector<NXOpen::Features::Feature *> &members)
{
    for (auto *member : members)
        for (auto *body : member->GetBodies())
        {
            char name[UF_OBJ_NAME_BUFSIZE]{};
            if (UF_OBJ_ask_name(body->Tag(), name) == 0 && strcmp(name, "HEM_OPENED_SOLID") == 0)
                return body->Tag();
        }
    return NULL_TAG;
}

static NXOpen::Features::CustomFeature *SaveHemFeature(
    NXOpen::Part *part, NXOpen::Features::CustomFeature *edited,
    const std::vector<tag_t> &foldTags, const std::vector<tag_t> &rollTags,
    double k, NXOpen::Features::FeatureGroup *group, NXOpen::Features::FeatureGroup *previous,
    const std::vector<NXOpen::Features::Feature *> &previousMembers)
{
    using namespace NXOpen::Features;
    auto *type = NXOpen::Session::GetSession()->CustomFeatureClassManager()->GetClassFromName(hemFeatureClass);
    if (!type) throw std::runtime_error("The NX hem custom feature class is not registered");
    auto *features = part->Features();
    auto *attributes = features->CustomAttributeCollection();
    auto *data = edited ? edited->FeatureData() : nullptr;
    auto *folds = data ? data->CustomTagArrayAttributeByName("ReturnFaces") : attributes->CreateCustomTagArrayAttribute("ReturnFaces", {});
    auto *rolls = data ? data->CustomTagArrayAttributeByName("RadiusFaces") : attributes->CreateCustomTagArrayAttribute("RadiusFaces", {});
    auto *factor = data ? data->CustomDoubleAttributeByName("KFactor") : attributes->CreateCustomDoubleAttribute("KFactor", {});
    auto *result = data ? data->CustomStringAttributeByName("ModelGroupId") : attributes->CreateCustomStringAttribute("ModelGroupId", {});
    const auto objects = [](const std::vector<tag_t> &tags)
    {
        std::vector<NXOpen::TaggedObject *> values;
        for (tag_t tag : tags) values.push_back(NXOpen::NXObjectManager::Get(tag));
        return values;
    };
    folds->SetValues(objects(foldTags));
    rolls->SetValues(objects(rollTags));
    factor->SetValue(k);
    const auto ticks = std::chrono::system_clock::now().time_since_epoch().count();
    const auto key = "HEM-" + std::to_string(ticks) + "-" + std::to_string(group->Tag());
    group->SetUserAttribute(hemGroupKey, -1, key.c_str(), NXOpen::Update::OptionLater);
    result->SetValue(key.c_str());
    if (!data) data = features->CustomFeatureDataCollection()->CreateData(type, {folds, rolls, factor, result});
    const auto destroy = [](CustomFeatureBuilder *builder) { if (builder) builder->Destroy(); };
    std::unique_ptr<CustomFeatureBuilder, decltype(destroy)> builder(features->CreateCustomFeatureBuilder(edited), destroy);
    builder->SetFeatureData(data);
    if (previous)
    {
        for (auto *member : previousMembers)
            if (member->IsInternal()) builder->UnsetParentFeatureInternal(member);
        if (previous->IsInternal()) builder->UnsetParentFeatureInternal(previous);
    }
    std::vector<Feature *> construction;
    group->GetMembers(construction);
    for (auto *member : construction) builder->SetParentFeatureInternal(member);
    builder->SetParentFeatureInternal(group);
    auto *feature = dynamic_cast<CustomFeature *>(builder->CommitFeature());
    if (!feature) throw std::runtime_error("The editable hem feature could not be committed");
    if (!edited) feature->SetName(NXOpen::NXString("展开压死边", NXOpen::NXString::UTF8));
    return feature;
}

extern "C" __declspec(dllexport) void ufusr(char *, int *status, int)
{
    if (status) *status = 0;
}

extern "C" __declspec(dllexport) int ufusr_ask_unload()
{
    return NXOpen::Session::LibraryUnloadOptionAtTermination;
}

// Rebuild the two straight legs and their common quarter-circle in one operation.
static int HemUnfoldCorner(NXOpen::Session *session, tag_t source, const char *args,
                           char *msg, int msgLen)
{
    struct Leg { double p[3], box[6], radius, lip, endRound; int cross; };
    Leg x{}, y{};
    std::vector<tag_t> rolls, folds;
    SplitTags(ArgS(args, "cyls", ""), rolls);
    SplitTags(ArgS(args, "hemfaces", ""), folds);
    if (rolls.size() < 2 || folds.size() < 2) return ENOTFOUND;
    const auto closeEnough = [](double a, double b) { return fabs(a - b) < 0.03; };
    using Vector = std::array<double, 3>;
    const auto dot = [](const Vector &a, const Vector &b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; };
    const auto cross = [](const Vector &a, const Vector &b) -> Vector {
        return {a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]};
    };
    struct Surface { tag_t tag; int type, sense; Vector point, axis; double radius, minor; };
    const auto read = [&](tag_t tag, Surface &s) {
        tag_t owner = NULL_TAG;
        double box[6];
        s.tag = tag;
        return !UF_MODL_ask_face_body(tag, &owner) && owner == source &&
            !UF_MODL_ask_face_data(tag, &s.type, s.point.data(), s.axis.data(), box, &s.radius, &s.minor, &s.sense);
    };
    std::vector<Surface> cylinders;
    Surface corner{};
    for (tag_t face : rolls)
    {
        Surface surface{};
        if (!read(face, surface)) return EARG;
        if (surface.type == 16) cylinders.push_back(surface);
        else if (surface.type == 19 && !corner.tag) corner = surface;
    }
    if (cylinders.size() != 2 || fabs(dot(cylinders[0].axis, cylinders[1].axis)) > 0.001)
        return ENOTFOUND;
    if (!corner.tag)
    {
        auto *cylinder = dynamic_cast<NXOpen::Face *>(NXOpen::NXObjectManager::Get(cylinders[0].tag));
        if (cylinder)
            for (auto *edge : cylinder->GetEdges())
                for (auto *face : edge->GetFaces())
                {
                    Surface candidate{};
                    if (!read(face->Tag(), candidate) || candidate.type != 19) continue;
                    for (auto *otherEdge : face->GetEdges())
                        for (auto *other : otherEdge->GetFaces())
                            if (other->Tag() == cylinders[1].tag) corner = candidate;
                }
    }
    const auto invalidCorner = [&]() {
        SetMsg(msg, msgLen, "L hem: select both outer cylinders and the three coplanar return faces");
        return EARG;
    };
    if (!corner.tag || !(corner.radius > 0)) return invalidCorner();
    Vector axes[3]{};
    for (int i = 0; i < 2; ++i)
    {
        const auto &cylinder = cylinders[i];
        Vector delta{};
        for (int j = 0; j < 3; ++j) delta[j] = cylinder.point[j] - corner.point[j];
        const auto &axis = cylinders[1-i].axis;
        const double projection = dot(delta, axis);
        if (!closeEnough(fabs(projection), corner.radius) || fabs(dot(cylinder.axis, corner.axis)) > 0.001)
            return invalidCorner();
        for (int j = 0; j < 3; ++j) axes[i][j] = std::copysign(1.0, projection) * axis[j];
    }
    axes[2] = cross(axes[0], axes[1]);
    const auto coordinate = [&](const Vector &point, int axis) {
        return dot(point, axes[axis]) - dot(corner.point, axes[axis]);
    };
    Surface firstFold{};
    if (!read(folds.front(), firstFold) || firstFold.type != 22) return invalidCorner();
    if (coordinate(firstFold.point, 2) > 0)
        for (auto &value : axes[2]) value = -value;
    Vector basis[3]{axes[0], axes[1], cross(axes[0], axes[1])};
    const double zSign = dot(basis[2], axes[2]);
    struct LocalBox
    {
        tag_t matrix = NULL_TAG, csys = NULL_TAG;
        void Release()
        {
            if (csys && UF_OBJ_ask_status(csys) == UF_OBJ_ALIVE) UF_OBJ_delete_object(csys);
            if (matrix && UF_OBJ_ask_status(matrix) == UF_OBJ_ALIVE) UF_OBJ_delete_object(matrix);
            csys = matrix = NULL_TAG;
        }
        ~LocalBox() { Release(); }
    } frame;
    const double matrixValues[] = {basis[0][0], basis[0][1], basis[0][2],
                                   basis[1][0], basis[1][1], basis[1][2],
                                   basis[2][0], basis[2][1], basis[2][2]};
    if (UF_CSYS_create_matrix(matrixValues, &frame.matrix) ||
        UF_CSYS_create_temp_csys(corner.point.data(), frame.matrix, &frame.csys)) return invalidCorner();
    const auto localBox = [&](tag_t object, double *box) {
        Vector low{};
        double directions[3][3], spans[3];
        if (UF_MODL_ask_bounding_box_exact(object, frame.csys, low.data(), directions, spans)) return false;
        for (int i = 0; i < 3; ++i)
        {
            const double start = coordinate(low, i);
            box[i] = start - (i == 2 && zSign < 0 ? spans[i] : 0.0);
            box[i+3] = box[i] + spans[i];
        }
        return true;
    };
    x.cross = 0; y.cross = 1;
    for (auto *leg : {&x, &y})
    {
        const auto &s = cylinders[leg->cross];
        leg->radius = s.radius;
        for (int i = 0; i < 3; ++i) leg->p[i] = coordinate(s.point, i);
        if (!localBox(s.tag, leg->box)) return invalidCorner();
    }
    const double z = 0.0, th = x.radius;
    const double radius = corner.radius;
    bool cornerFold = false;
    const auto matchesCorner = [&](const double *b) { return closeEnough(b[0], 0) && closeEnough(b[1], 0); };
    for (tag_t face : folds)
    {
        tag_t owner = NULL_TAG;
        int type = 0;
        double b[6]{};
        if (UF_MODL_ask_face_body(face, &owner) || owner != source ||
            UF_MODL_ask_face_type(face, &type) || type != 22 || !localBox(face, b) ||
            !closeEnough(b[2], z - th) || !closeEnough(b[5], z - th)) return invalidCorner();
        if (matchesCorner(b)) { cornerFold = true; continue; }
        for (auto *leg : {&x, &y})
        {
            const int c = leg->cross, a = 1 - c;
            if (closeEnough(b[a], leg->box[a]) && closeEnough(b[a + 3], leg->box[a + 3]) &&
                closeEnough(b[c + 3], leg->p[c]))
                leg->lip = leg->p[c] - b[c];
        }
    }
    std::vector<tag_t> faces;
    BodyFaces(source, faces);
    bool cornerRoll = false;
    for (tag_t face : faces)
    {
        Surface surface{};
        double b[6];
        if (!read(face, surface) || (face != corner.tag &&
            (surface.type != 16 || fabs(dot(surface.axis, axes[2])) < 0.99999)) || !localBox(face, b)) continue;
        if (face == corner.tag && matchesCorner(b) && closeEnough(b[2], z - th) && closeEnough(b[5], z + th) &&
            closeEnough(b[3], radius + th) && closeEnough(b[4], radius + th)) cornerRoll = true;
        if (surface.type != 16 || !closeEnough(b[2], z - th) || !closeEnough(b[5], z)) continue;
        for (auto *leg : {&x, &y})
        {
            const int c = leg->cross, a = 1 - c;
            if (closeEnough(b[a], leg->box[a]) && closeEnough(b[c], leg->p[c] - leg->lip))
                leg->endRound = surface.radius;
        }
    }
    if (!cornerFold || !cornerRoll || !closeEnough(x.radius, y.radius) || !closeEnough(z, y.p[2]) ||
        !closeEnough(radius, y.p[1]) || !closeEnough(x.lip, y.lip) || x.lip <= 0 ||
        radius - x.lip <= 0.45 || x.endRound <= 0 || y.endRound <= 0)
    {
        SetMsg(msg, msgLen, "L hem: select both straight R faces and all three lower return faces (including the corner)");
        return EARG;
    }
    frame.Release();
    const double k = ArgD(args, "hemk", 1.313 / (3.141592653589793 * 0.8));
    if (!(k > 0 && k < 1)) return EARG;
    const bool keep = ArgI(args, "keep", 0) != 0;
    const bool editable = keep && ArgI(args, "editable", 0) != 0;
    const tag_t editTag = editable ? ArgTag(args, "editfeature") : NULL_TAG;
    const double ba = 3.141592653589793 * k * th;
    const double outer = radius + x.lip + ba;
    const bool preview = ArgI(args, "preview", 0) != 0;
    const auto mark = session->SetUndoMark(preview || !keep ? NXOpen::Session::MarkVisibilityInvisible : NXOpen::Session::MarkVisibilityVisible, "Unfold L hem");
    const char *stage = "copy";
    NXOpen::Builder *builder = nullptr;
    try
    {
        auto *work = session->Parts()->Work();
        auto *original = dynamic_cast<NXOpen::Body *>(NXOpen::NXObjectManager::Get(source));
        if (!work || !original || original->OwningPart() != work) throw 1;
        using namespace NXOpen::Features;
        auto *edited = editTag ? dynamic_cast<CustomFeature *>(NXOpen::NXObjectManager::Get(editTag)) : nullptr;
        FeatureGroup *previous = nullptr;
        std::vector<Feature *> previousMembers;
        if (editTag)
        {
            stage = "read existing feature";
            if (!edited || edited->OwningPart() != work ||
                strcmp(edited->FeatureData()->ClassName().GetText(), hemFeatureClass) != 0)
                throw std::runtime_error("Invalid hem feature to edit");
            auto *data = edited->FeatureData();
            previous = FindHemGroup(work, data->CustomStringAttributeByName("ModelGroupId")->Value());
            if (!previous) throw std::runtime_error("The original hem feature group is missing");
            previous->GetMembers(previousMembers);
            const auto oldFolds = data->CustomTagArrayAttributeByName("ReturnFaces")->GetValues();
            tag_t owner = NULL_TAG;
            if (oldFolds.empty() || !oldFolds.front() || UF_MODL_ask_face_body(oldFolds.front()->Tag(), &owner) || owner != source)
                throw std::runtime_error("Editing requires the original source solid");
            const auto matches = [](const auto &objects, const auto &tags) {
                if (objects.size() != tags.size()) return false;
                for (auto *object : objects)
                    if (!object || std::find(tags.begin(), tags.end(), object->Tag()) == tags.end()) return false;
                return true;
            };
            const tag_t previousResult = FindOpenedHemBody(previousMembers);
            if (previousResult && fabs(data->CustomDoubleAttributeByName("KFactor")->Value() - k) < 1e-12 &&
                matches(oldFolds, folds) && matches(data->CustomTagArrayAttributeByName("RadiusFaces")->GetValues(), rolls) &&
                !previous->IsBrowsableFeature() &&
                std::none_of(previousMembers.begin(), previousMembers.end(), [](auto *member) { return member->IsBrowsableFeature(); }))
            {
                ShowHemResult(previousResult);
                if (UF_OBJ_set_blank_status(source, UF_OBJ_BLANKED))
                    throw std::runtime_error("Could not hide the original L hem body");
                UF_DISP_regenerate_display();
                session->DeleteUndoMark(mark, nullptr);
                SetMsg(msg, msgLen, "L hem: unchanged parameters; kept existing solid and both creases");
                return OK;
            }
            std::unordered_set<tag_t> owned{previous->Tag(), edited->Tag()};
            for (auto *member : previousMembers) owned.insert(member->Tag());
            for (auto *member : previousMembers)
                for (auto *child : member->GetChildren())
                    if (!owned.count(child->Tag())) throw std::runtime_error("The unfolded geometry is used by a later feature");
        }
        std::unordered_set<tag_t> existingFeatures, existingBodies;
        if (keep)
        {
            for (auto *existing : *work->Features()) existingFeatures.insert(existing->Tag());
            for (auto *body : *work->Bodies()) existingBodies.insert(body->Tag());
        }
        stage = "copy";
        auto *copy = work->Features()->CreateExtractFaceBuilder(nullptr);
        builder = copy;
        copy->SetType(NXOpen::Features::ExtractFaceBuilder::ExtractTypeBody);
        copy->SetAssociative(false);
        copy->SetHideOriginal(false);
        copy->ExtractBodyCollector()->ReplaceRules({work->ScRuleFactory()->CreateRuleBodyDumb({original})}, false);
        auto *feature = copy->CommitFeature();
        copy->Destroy();
        builder = nullptr;
        tag_t target = NULL_TAG;
        if (!feature || UF_MODL_ask_feat_body(feature->Tag(), &target) || !target || target == source) throw 1;
        const auto point = [&](double u, double v, double w, double *p) {
            for (int i = 0; i < 3; ++i)
                p[i] = corner.point[i] + u * axes[0][i] + v * axes[1][i] + w * axes[2][i];
        };
        const auto extrude = [&](double inner, double outside, double bottom, double height, double roundX, double roundY, double marginX = 0.0, double marginY = 0.0) {
            const double lenX = -x.box[1] + marginX, lenY = -y.box[0] + marginY;
            uf_list_p_t profile = nullptr, features = nullptr;
            UF_MODL_create_list(&profile);
            const auto line = [&](double u, double v, double uu, double vv) {
                UF_CURVE_line_t l{};
                point(u, v, bottom, l.start_point); point(uu, vv, bottom, l.end_point);
                tag_t t = NULL_TAG;
                return UF_CURVE_create_line(&l, &t) || UF_MODL_put_list_item(profile, t);
            };
            const auto arc = [&](double u, double v, double um, double vm, double uu, double vv) {
                double a[3], m[3], b[3];
                point(u, v, bottom, a); point(um, vm, bottom, m); point(uu, vv, bottom, b);
                tag_t t = NULL_TAG;
                return UF_CURVE_create_arc_thru_3pts(1, a, m, b, &t) || UF_MODL_put_list_item(profile, t);
            };
            const double s = sqrt(0.5);
            int error = !profile || line(inner, -lenX, outside - roundX, -lenX) ||
                (roundX > 0 && arc(outside - roundX, -lenX, outside - roundX + s * roundX, -lenX + roundX - s * roundX, outside, -lenX + roundX)) ||
                line(outside, -lenX + roundX, outside, 0) || arc(outside, 0, s * outside, s * outside, 0, outside) ||
                line(0, outside, -lenY + roundY, outside) ||
                (roundY > 0 && arc(-lenY + roundY, outside, -lenY + roundY - s * roundY, outside - roundY + s * roundY, -lenY, outside - roundY)) ||
                line(-lenY, outside - roundY, -lenY, inner) || line(-lenY, inner, 0, inner) ||
                arc(0, inner, s * inner, s * inner, inner, 0) || line(inner, 0, inner, -lenX);
            char zero[] = "0", end[48];
            snprintf(end, sizeof(end), "%.9f", height);
            char *limits[] = {zero, end};
            double base[3]{};
            auto direction = axes[2];
            if (!error) error = UF_MODL_create_extruded(profile, zero, limits, base, direction.data(), UF_NULLSIGN, &features);
            tag_t solid = NULL_TAG, extruded = NULL_TAG;
            int featureCount = 0;
            if (!error && !UF_MODL_ask_list_count(features, &featureCount) && featureCount == 1 &&
                !UF_MODL_ask_list_item(features, 0, &extruded)) UF_MODL_ask_feat_body(extruded, &solid);
            int count = 0;
            if (profile && !UF_MODL_ask_list_count(profile, &count))
                for (int i = 0; i < count; ++i) { tag_t t; if (!UF_MODL_ask_list_item(profile, i, &t)) UF_OBJ_set_blank_status(t, UF_OBJ_BLANKED); }
            if (profile) UF_MODL_delete_list(&profile);
            if (features) UF_MODL_delete_list(&features);
            if (!solid) throw error ? error : 1;
            return solid;
        };
        stage = "cutting profile";
        const double inner = radius - x.lip - 0.15;
        const auto cutMark = session->SetUndoMark(NXOpen::Session::MarkVisibilityInvisible, "Cut closed hem");
        int cut = 0, count = 0;
        double marginX = 0.0, marginY = 0.0;
        const double retryMargin = th / 8;
        for (int attempt = 0; attempt < 4; ++attempt)
        {
            marginX = attempt & 1 ? retryMargin : 0.0;
            marginY = attempt & 2 ? retryMargin : 0.0;
            stage = "cutting profile";
            const tag_t cutter = extrude(inner, radius + th + 0.3, z - th - 0.5, th * 2 + 1.0, 0, 0, marginX, marginY);
            stage = "remove folded region";
            tag_t *result = nullptr;
            cut = UF_MODL_subtract_bodies(target, cutter, &count, &result);
            if (!cut && count == 1 && result) target = result[0];
            if (result) UF_free(result);
            if (!cut && count == 1) break;
            if (cut != 670362 && cut != 670028) break;
            if (attempt < 3) session->UndoToMark(cutMark, nullptr);
        }
        session->DeleteUndoMark(cutMark, nullptr);
        if (cut || count != 1) throw cut ? cut : 1;
        stage = "flat profile";
        const tag_t flat = extrude(inner - 0.25, outer, z, th, x.endRound, y.endRound);
        stage = "join flat profile";
        const int unite = UF_MODL_unite_bodies(target, flat);
        if (unite) throw unite;
        stage = "finish";
        if (keep)
        {
            const auto divideCrease = [&](double offset, const char *name) {
                const double r = radius + offset, s = sqrt(0.5);
                Vector probes[3];
                const double probe = r + fmin(0.05, ba / 4.0);
                point(probe, x.box[1] / 2, z, probes[0].data());
                point(s * probe, s * probe, z, probes[1].data());
                point(y.box[0] / 2, probe, z, probes[2].data());
                std::vector<tag_t> faces;
                BodyFaces(target, faces);
                std::vector<tag_t> skin;
                for (tag_t face : faces)
                {
                    int type = 0, sense = 0;
                    double box[6], faceRadius, data;
                    Vector p{}, normal{};
                    if (UF_MODL_ask_face_data(face, &type, p.data(), normal.data(), box, &faceRadius, &data, &sense) ||
                        type != 22 || fabs(dot(normal, axes[2])) < 0.99999 || fabs(coordinate(p, 2) - z) > 1e-5) continue;
                    for (auto &position : probes)
                    {
                        int status = 0;
                        if (!UF_MODL_ask_point_containment(position.data(), face, &status) && status != 2)
                        {
                            skin.push_back(face);
                            break;
                        }
                    }
                }
                if (skin.empty()) throw std::runtime_error("Could not locate the L hem crease surface");
                const double toolHeight = z;
                Vector a{}, b{}, m{};
                point(r, 0, toolHeight, a.data());
                point(0, r, toolHeight, b.data());
                point(r * s, r * s, toolHeight, m.data());
                UF_CURVE_line_t first{}, last{};
                point(r, x.box[1] - th, toolHeight, first.start_point);
                point(r, 0, toolHeight, first.end_point);
                point(0, r, toolHeight, last.start_point);
                point(y.box[0] - th, r, toolHeight, last.end_point);
                tag_t curves[3]{};
                int error = UF_CURVE_create_line(&first, &curves[0]);
                if (!error) error = UF_CURVE_create_arc_thru_3pts(1, a.data(), m.data(), b.data(), &curves[1]);
                if (!error) error = UF_CURVE_create_line(&last, &curves[2]);
                if (error) throw error;
                uf_list_p_t chain = nullptr;
                tag_t joined = NULL_TAG;
                int corners = 0;
                error = UF_MODL_create_list(&chain);
                for (tag_t curve : curves)
                    if (!error) error = UF_MODL_put_list_item(chain, curve);
                if (!error) error = UF_CURVE_create_joined_curve(chain, 2, &joined, &corners);
                if (chain) UF_MODL_delete_list(&chain);
                if (error || !joined) throw error ? error : 1;
                for (tag_t curve : curves) UF_OBJ_delete_object(curve);
                for (tag_t face : skin)
                {
                    tag_t creaseTag = NULL_TAG;
                    const double direction[3]{};
                    error = UF_MODL_create_subdiv_face(&joined, 1, face, 1, direction, &creaseTag);
                    if (error) throw error;
                    auto *crease = dynamic_cast<Feature *>(NXOpen::NXObjectManager::Get(creaseTag));
                    if (!crease || UF_MODL_ask_feat_body(creaseTag, &target) || !target)
                        throw std::runtime_error("Could not divide the unfolded L hem surface");
                    crease->SetName(NXOpen::NXString(name, NXOpen::NXString::UTF8));
                }
                UF_OBJ_set_blank_status(joined, UF_OBJ_BLANKED);
            };
            stage = "fold start crease";
            divideCrease(0, "折口起点压印");
            stage = "mid-allowance crease";
            divideCrease(ba / 2, "原折弯位置压印");
            stage = "group unfolded model";
            std::vector<tag_t> members;
            for (auto *member : *work->Features())
                if (!existingFeatures.count(member->Tag())) members.push_back(member->Tag());
            tag_t groupTag = NULL_TAG;
            char groupName[] = "Hem Unfold";
            if (members.empty() || UF_MODL_create_set_of_feature(groupName, members.data(), (int)members.size(), FALSE, &groupTag))
                throw std::runtime_error("Could not group the unfolded L hem features");
            auto *group = dynamic_cast<FeatureGroup *>(NXOpen::NXObjectManager::Get(groupTag));
            if (!group) throw std::runtime_error("L hem feature group was not created");
            group->SetName(NXOpen::NXString(editable ? "压死边建模步骤" : "展开压死边", NXOpen::NXString::UTF8));
            if (editable)
            {
                stage = "save editable feature";
                SaveHemFeature(work, edited, folds, rolls, k, group, previous, previousMembers);
                if (previous)
                {
                    previous->RemoveAllMembers();
                    std::vector<NXOpen::TaggedObject *> remove(previousMembers.begin(), previousMembers.end());
                    remove.push_back(previous);
                    auto *update = session->UpdateManager();
                    if (update->AddObjectsToDeleteList(remove) || update->DoUpdate(mark))
                        throw std::runtime_error("Could not replace the previous hem model features");
                }
            }
            stage = "display unfolded model";
            HideHemConstructionBodies(work, existingBodies, target);
            if (UF_OBJ_set_name(target, preview ? "HEM_PREVIEW_SOLID" : "HEM_OPENED_SOLID"))
                throw std::runtime_error("Could not name the unfolded L hem body");
            ShowHemResult(target);
            if (!preview && UF_OBJ_set_blank_status(source, UF_OBJ_BLANKED))
                throw std::runtime_error("Could not hide the original L hem body");
            if (preview) UF_OBJ_set_translucency(target, 45);
            UF_DISP_regenerate_display();
        }
        else
        {
            session->UndoToMark(mark, nullptr);
            session->DeleteUndoMark(mark, nullptr);
        }
        SetMsg(msg, msgLen, "L hem: body=%u, stock=%.4f, BA=%.4f, developed corner R=%.4f, end radii=%.4f/%.4f", (unsigned)target, th, ba, outer, x.endRound, y.endRound);
        return OK;
    }
    catch (int rc)
    {
        char error[256]{};
        UF_get_fail_message(rc, error);
        SetMsg(msg, msgLen, "L hem: %s failed (%d) %s", stage, rc, error);
    }
    catch (const NXOpen::NXException &e) { SetMsg(msg, msgLen, "L hem: %s: %s", stage, e.Message()); }
    catch (const std::exception &e) { SetMsg(msg, msgLen, "L hem: %s: %s", stage, e.what()); }
    catch (...) { SetMsg(msg, msgLen, "L hem: %s failed", stage); }
    if (builder) builder->Destroy();
    session->UndoToMark(mark, nullptr);
    session->DeleteUndoMark(mark, nullptr);
    return EBUILD;
}

struct HemDisplayPause
{
    bool paused = false;
    explicit HemDisplayPause(bool enabled)
    {
        int state = 0;
        if (enabled && UF_DISP_ask_display(&state) == 0 && state == UF_DISP_UNSUPPRESS_DISPLAY)
            paused = UF_DISP_set_display(UF_DISP_SUPPRESS_DISPLAY) == 0;
    }
    ~HemDisplayPause()
    {
        if (paused)
        {
            UF_DISP_set_display(UF_DISP_UNSUPPRESS_DISPLAY);
            UF_DISP_regenerate_display();
        }
    }
};

struct HemFrame
{
    double origin[3] = {}, axes[3][3] = {};
    tag_t matrix = NULL_TAG, csys = NULL_TAG;

    static double Dot(const double *a, const double *b)
    {
        return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
    }

    double Coordinate(const double *point, int axis) const
    {
        return Dot(point, axes[axis]) - Dot(origin, axes[axis]);
    }

    bool Create(const double *center, const double *axis, const double *normal, const double *facePoint, int sense)
    {
        const double alignment = Dot(axis, normal);
        if (fabs(alignment) > 0.001) return false;
        const double offset = Dot(facePoint, normal) - Dot(center, normal);
        const double sign = (fabs(offset) > 0.05 ? offset : sense) > 0 ? -1.0 : 1.0;
        const double scale = sign / sqrt(1.0 - alignment*alignment);
        for (int i = 0; i < 3; ++i)
        {
            origin[i] = center[i];
            axes[1][i] = axis[i];
            axes[2][i] = scale * (normal[i] - alignment * axis[i]);
        }
        for (int i = 0; i < 3; ++i)
        {
            const int j = (i+1)%3, k = (i+2)%3;
            axes[0][i] = axes[1][j]*axes[2][k] - axes[1][k]*axes[2][j];
        }
        return UF_CSYS_create_matrix(axes[0], &matrix) == 0 &&
            UF_CSYS_create_temp_csys(origin, matrix, &csys) == 0;
    }

    bool Box(tag_t object, double *box) const
    {
        if (!csys) return UF_MODL_ask_bounding_box(object, box) == 0;
        double corner[3], directions[3][3], spans[3];
        if (UF_MODL_ask_bounding_box_exact(object, csys, corner, directions, spans)) return false;
        for (int i = 0; i < 3; ++i)
        {
            box[i] = Coordinate(corner, i);
            box[i+3] = box[i] + spans[i];
        }
        return true;
    }

    ~HemFrame()
    {
        if (csys) UF_OBJ_delete_object(csys);
        if (matrix) UF_OBJ_delete_object(matrix);
    }
};

extern "C" __declspec(dllexport) int HemUnfold(const char *args, char *msg, int msgLen)
{
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;
    NXOpen::Session *session = NXOpen::Session::GetSession();
    NXOpen::Session::UndoMarkId mark{};
    bool marked = false;
    NXOpen::Builder *active = NULL;
    try
    {
        tag_t body = ArgTag(args, "body");
        const tag_t sourceBody = body;
        tag_t cyl = ArgTag(args, "cyl");
        if (body == NULL_TAG || cyl == NULL_TAG) { SetMsg(msg, msgLen, "HemUnfold: need body= and cyl="); return ENOTFOUND; }
        bool keep = ArgI(args, "keep", 0) != 0;
        const bool hemOnly = ArgI(args, "hemonly", 0) != 0;
        if (hemOnly)
        {
            const int corner = HemUnfoldCorner(session, body, args, msg, msgLen);
            if (corner != ENOTFOUND) return corner;
        }
        bool doSm = !hemOnly && ArgI(args, "sm", 0) != 0;

        int ftype = 0, nd = 0;
        double pt[3] = {0}, dir[3] = {0}, fbox[6] = {0}, rad = 0.0, rdata = 0.0;
        if (UF_MODL_ask_face_data(cyl, &ftype, pt, dir, fbox, &rad, &rdata, &nd) != 0 || ftype != 16)
        { SetMsg(msg, msgLen, "HemUnfold: cyl is not a cylinder face (type=%d)", ftype); return EARG; }
        if (!hemOnly && fabs(dir[1]) < 0.99)
        { SetMsg(msg, msgLen, "HemUnfold: this legacy path requires an axis parallel to model Y"); return EARG; }
        HemFrame frame;
        const int cross = 0, along = 1;
        double outward = 1.0, alongSign = 1.0;
        auto localMin = [](const double *box, int axis, double sign) { return sign * box[axis + (sign < 0 ? 3 : 0)]; };
        auto localMax = [](const double *box, int axis, double sign) { return sign * box[axis + (sign > 0 ? 3 : 0)]; };
        double xb = pt[cross], zs = pt[2];
        double th = ArgD(args, "th", rad);
        double xend = ArgD(args, "xend", 84.99);
        double ys0 = ArgD(args, "y0", -204.7), ys1 = ArgD(args, "y1", 204.7);
        double lip = 2.5;
        const bool fromSelection = hemOnly || ArgI(args, "selected", 0) != 0;
        const bool preserveProfile = hemOnly || (fromSelection && ArgI(args, "profile", 0) != 0);
        const double r2 = ArgD(args, "r2", preserveProfile ? 0.0 : 2.0);
        const double bendK = ArgD(args, "k", 0.48);
        const double hemK = ArgD(args, "hemk", 1.313 / (3.141592653589793 * 0.8));
        const int flatMode = hemOnly ? 0 : ArgI(args, "flat", 0);
        std::vector<tag_t> selectedReturnFaces;
        double hemNormalZ = 0.0, hemFaceZ = 0.0, allowance = 0.0;
        if (!(th > 0.0)) { SetMsg(msg, msgLen, "HemUnfold: invalid thickness"); return EARG; }
        if (fromSelection)
        {
            SplitTags(ArgS(args, "hemfaces", ""), selectedReturnFaces);
            if (selectedReturnFaces.empty()) selectedReturnFaces.push_back(ArgTag(args, "hemface"));
            tag_t owner = NULL_TAG, arcOwner = NULL_TAG;
            const tag_t face = selectedReturnFaces.front();
            int kind = 0, normalDirection = 0, bodyType = 0;
            double point[3] = {}, normal[3] = {}, box[6] = {}, faceRadius = 0, data = 0;
            if (face == NULL_TAG || UF_MODL_ask_face_body(face, &owner) || owner != body ||
                UF_MODL_ask_face_body(cyl, &arcOwner) || arcOwner != body ||
                UF_MODL_ask_body_type(body, &bodyType) || bodyType != UF_MODL_SOLID_BODY ||
                UF_MODL_ask_face_data(face, &kind, point, normal, box, &faceRadius, &data, &normalDirection) || kind != 22)
            {
                SetMsg(msg, msgLen, "HemUnfold: return=%u and R=%u must be a plane and a cylinder on solid %u",
                    (unsigned)face, (unsigned)cyl, (unsigned)body);
                return EARG;
            }
            if (hemOnly)
            {
                if (!frame.Create(pt, dir, normal, point, normalDirection) ||
                    !frame.Box(face, box) || !frame.Box(cyl, fbox))
                {
                    SetMsg(msg, msgLen, "HemUnfold: cannot align the selected return plane with the R axis");
                    return EARG;
                }
                const double signedHeight = frame.Coordinate(point, 2);
                normal[2] = HemFrame::Dot(normal, frame.axes[2]);
                point[2] = signedHeight;
                xb = zs = 0.0;
                outward = -fbox[0] > fbox[3] ? -1.0 : 1.0;
                alongSign = outward;
            }
            const double edgeOffset = localMax(box, cross, outward) - xb;
            const double heightOffset = fmin(fabs(point[2] - (zs - th)), fabs(point[2] - zs));
            const double radialOffset = localMax(fbox, cross, outward) - (xb + rad);
            const double spanOffset = fbox[5] - fbox[2] - 2.0 * rad;
            if (fabs(normal[2]) < 0.99 || fabs(edgeOffset) > 0.05 || heightOffset > 0.05 ||
                fabs(radialOffset) > 0.05 || fabs(spanOffset) > 0.05)
            {
                SetMsg(msg, msgLen,
                    "HemUnfold: return=%u R=%u | normal Z=%.4f; fold-line offset=%.4f; height offset=%.4f; R reach offset=%.4f; R height offset=%.4f mm",
                    (unsigned)face, (unsigned)cyl, normal[2], edgeOffset, heightOffset, radialOffset, spanOffset);
                return EARG;
            }
            // Every selected return face must lie on the same solid, at the same height, and share the
            // same outer boundary as the first one, so that the thicken step gets one continuous region.
            for (size_t si = 1; si < selectedReturnFaces.size(); si++)
            {
                tag_t sOwner = NULL_TAG;
                int sKind = 0, sDir = 0;
                double sPoint[3] = {}, sNormal[3] = {}, sBox[6] = {}, sRad = 0, sData = 0;
                if (UF_MODL_ask_face_body(selectedReturnFaces[si], &sOwner) || sOwner != body ||
                    UF_MODL_ask_face_data(selectedReturnFaces[si], &sKind, sPoint, sNormal, sBox, &sRad, &sData, &sDir) ||
                    sKind != 22 || (hemOnly && !frame.Box(selectedReturnFaces[si], sBox)) ||
                    fabs(hemOnly ? HemFrame::Dot(sNormal, frame.axes[2]) : sNormal[2]) < 0.99 ||
                    fabs((hemOnly ? frame.Coordinate(sPoint, 2) : sPoint[2]) - point[2]) > 0.05 ||
                    fabs(localMax(sBox, cross, outward) - localMax(box, cross, outward)) > 0.05)
                {
                    SetMsg(msg, msgLen, "HemUnfold: selected return face %u is not on the same hem (height/outer edge differ)", (unsigned)selectedReturnFaces[si]);
                    return EARG;
                }
            }
            lip = xb - localMin(box, cross, outward);
            ys0 = localMin(fbox, along, alongSign);
            ys1 = localMax(fbox, along, alongSign);
            // Debug only: shrink the strip along the axis to test whether the end-cap contact
            // with the neighbours is what triggers the zero-wall-thickness rejection.
            const double dbgInset = ArgD(args, "dbginset", 0.0);
            if (dbgInset > 0.0) { ys0 += dbgInset; ys1 -= dbgInset; }
            // Multiple return faces: the hem may span a wider range along the axis than the picked cylinder.
            for (const tag_t rf : selectedReturnFaces)
            {
                double rBox[6] = {};
                if (frame.Box(rf, rBox))
                {
                    ys0 = fmin(ys0, localMin(rBox, along, alongSign));
                    ys1 = fmax(ys1, localMax(rBox, along, alongSign));
                }
            }
            // Additional R faces must be cylinders of the same radius on the same axis.
            std::vector<tag_t> selectedCylFaces;
            SplitTags(ArgS(args, "cyls", ""), selectedCylFaces);
            for (const tag_t cf : selectedCylFaces)
            {
                int cType = 0, cNd = 0;
                double cPt[3] = {}, cDir[3] = {}, cBox[6] = {}, cRad = 0, cData = 0;
                tag_t cOwner = NULL_TAG;
                if (cf == cyl) continue;
                if (UF_MODL_ask_face_body(cf, &cOwner) || cOwner != body ||
                    UF_MODL_ask_face_data(cf, &cType, cPt, cDir, cBox, &cRad, &cData, &cNd) || cType != 16 ||
                    (hemOnly && (!frame.Box(cf, cBox) || fabs(HemFrame::Dot(cDir, frame.axes[1])) < 0.99999 ||
                        fabs(frame.Coordinate(cPt, 0)) > 0.05 || fabs(frame.Coordinate(cPt, 2)) > 0.05)) ||
                    fabs(cRad - rad) > 0.01 || fabs(localMax(cBox, cross, outward) - (xb + rad)) > 0.05)
                {
                    SetMsg(msg, msgLen, "HemUnfold: selected R face %u does not belong to the same hem", (unsigned)cf);
                    return EARG;
                }
            }
            // The closed hem uses its own developed allowance. K=0.48 below is for the other bends.
            // The 1.313 mm allowance was matched to the 0.8 mm reference hem.
            hemNormalZ = normal[2] * normalDirection;
            hemFaceZ = point[2];
            allowance = 3.141592653589793 * ((rad > th ? rad - th : 0.0) + hemK * th);
            xend = xb + lip + allowance;
            if (!(hemK > 0.0 && hemK < 1.0 && bendK > 0.0 && bendK < 1.0 && lip > 0.0 &&
                (preserveProfile || (r2 >= 0.0 && xend - xb > r2 && ys1 - ys0 > 2.0 * r2))))
            {
                SetMsg(msg, msgLen, "HemUnfold: the selected hem cannot fit both end radii");
                return EARG;
            }
        }

        double bb0[6] = {0};
        if ((!fromSelection && UF_MODL_ask_bounding_box(body, bb0) != 0) || !(ys1 > ys0 && xend > xb - lip - 0.35))
        { SetMsg(msg, msgLen, "HemUnfold: invalid body or strip dimensions"); return EARG; }
        auto *workPart = session->Parts()->Work();
        const bool editable = hemOnly && keep && ArgI(args, "editable", 0) != 0;
        const tag_t editTag = editable ? ArgTag(args, "editfeature") : NULL_TAG;
        using namespace NXOpen::Features;
        auto *edited = editTag ? dynamic_cast<CustomFeature *>(NXOpen::NXObjectManager::Get(editTag)) : nullptr;
        FeatureGroup *previous = nullptr;
        std::vector<Feature *> previousMembers;
        std::vector<tag_t> rollTags;
        if (editable)
        {
            SplitTags(ArgS(args, "cyls", ""), rollTags);
            if (rollTags.empty()) rollTags.push_back(cyl);
        }
        if (editTag)
        {
            if (!edited || edited->OwningPart() != workPart ||
                strcmp(edited->FeatureData()->ClassName().GetText(), hemFeatureClass) != 0)
                throw std::runtime_error("Invalid hem feature to edit");
            auto *data = edited->FeatureData();
            previous = FindHemGroup(workPart, data->CustomStringAttributeByName("ModelGroupId")->Value());
            if (!previous) throw std::runtime_error("The original hem feature group is missing");
            previous->GetMembers(previousMembers);
            const auto oldFaces = data->CustomTagArrayAttributeByName("ReturnFaces")->GetValues();
            tag_t original = NULL_TAG;
            if (oldFaces.empty() || !oldFaces.front() || UF_MODL_ask_face_body(oldFaces.front()->Tag(), &original) || original != sourceBody)
                throw std::runtime_error("Editing requires the original source solid");
            const auto sameSelection = [](const auto &objects, const auto &tags)
            {
                if (objects.size() != tags.size()) return false;
                for (size_t i = 0; i < tags.size(); ++i)
                    if (!objects[i] || objects[i]->Tag() != tags[i]) return false;
                return true;
            };
            if (fabs(data->CustomDoubleAttributeByName("KFactor")->Value() - hemK) < 1e-12 &&
                sameSelection(oldFaces, selectedReturnFaces) &&
                sameSelection(data->CustomTagArrayAttributeByName("RadiusFaces")->GetValues(), rollTags))
            {
                int imprintCount = 0;
                tag_t previousResult = NULL_TAG;
                for (auto *member : previousMembers)
                {
                    tag_t result = NULL_TAG;
                    char name[UF_OBJ_NAME_BUFSIZE]{};
                    if (strcmp(member->FeatureType().GetText(), "IMPRINT FACES") != 0 ||
                        UF_MODL_ask_feat_body(member->Tag(), &result) || !result ||
                        UF_OBJ_ask_name(result, name) || strcmp(name, "HEM_OPENED_SOLID") != 0)
                        continue;
                    if (!previousResult || result == previousResult)
                    {
                        previousResult = result;
                        ++imprintCount;
                    }
                }
                if (imprintCount == 2 && !previous->IsBrowsableFeature() &&
                    std::none_of(previousMembers.begin(), previousMembers.end(), [](auto *member) { return member->IsBrowsableFeature(); }))
                {
                    mark = session->SetUndoMark(NXOpen::Session::MarkVisibilityInvisible, "Show unfolded hem");
                    marked = true;
                    ShowHemResult(previousResult);
                    if (UF_OBJ_set_blank_status(sourceBody, UF_OBJ_BLANKED))
                        throw std::runtime_error("Could not hide the original hem body");
                    UF_DISP_regenerate_display();
                    session->DeleteUndoMark(mark, nullptr);
                    marked = false;
                    SetMsg(msg, msgLen, "HemUnfold: unchanged parameters; kept existing solid and both creases");
                    return OK;
                }
            }
            std::unordered_set<tag_t> owned{previous->Tag(), edited->Tag()};
            for (auto *member : previousMembers) owned.insert(member->Tag());
            for (auto *member : previousMembers)
                for (auto *child : member->GetChildren())
                    if (!owned.count(child->Tag())) throw std::runtime_error("The unfolded geometry is used by a later feature");
        }
        const bool preview = ArgI(args, "preview", 0) != 0;
        mark = session->SetUndoMark(preview ? NXOpen::Session::MarkVisibilityInvisible : NXOpen::Session::MarkVisibilityVisible, "Hem unfold");
        marked = true;
        HemDisplayPause display(hemOnly && keep);
        const bool debug = !hemOnly || ArgI(args, "trace", 0) != 0;
        const auto startTime = std::chrono::steady_clock::now();
        auto stageTime = startTime;
        std::string timing;
        auto recordTime = [&](const char *stage)
        {
            const auto now = std::chrono::steady_clock::now();
            const double ms = std::chrono::duration<double, std::milli>(now - stageTime).count();
            char entry[64];
            snprintf(entry, sizeof(entry), "%s=%.0fms ", stage, ms);
            timing += entry;
            stageTime = now;
        };
        std::unordered_set<tag_t> existingFeatures, existingBodies;
        if (hemOnly && keep && workPart)
        {
            for (auto *feature : *workPart->Features()) existingFeatures.insert(feature->Tag());
            for (auto *candidate : *workPart->Bodies()) existingBodies.insert(candidate->Tag());
        }
        // Retain the source during subtraction so NX creates the result in one operation.
        const bool retainSourceInCut = hemOnly && ArgI(args, "retaincut", 1) != 0 && ArgI(args, "nocut", 0) == 0;
        if (fromSelection)
        {
            auto *work = workPart;
            auto *original = dynamic_cast<NXOpen::Body *>(NXOpen::NXObjectManager::Get(body));
            if (!work || !original || original->OwningPart() != work)
            { session->UndoToMark(mark, NULL); SetMsg(msg, msgLen, "HemUnfold: select a solid in the work part"); return EARG; }
            if (!retainSourceInCut)
            {
                auto *copy = work->Features()->CreateExtractFaceBuilder(NULL);
                active = copy;
                copy->SetType(NXOpen::Features::ExtractFaceBuilder::ExtractTypeBody);
                copy->SetAssociative(false);
                copy->SetHideOriginal(false);
                copy->ExtractBodyCollector()->ReplaceRules({work->ScRuleFactory()->CreateRuleBodyDumb({original})}, false);
                auto *feature = copy->CommitFeature();
                copy->Destroy();
                active = nullptr;
                if (!feature || UF_MODL_ask_feat_body(feature->Tag(), &body) || !body || body == sourceBody)
                { session->UndoToMark(mark, NULL); SetMsg(msg, msgLen, "HemUnfold: could not copy the source solid"); return EBUILD; }
            }
        }
        recordTime("copy");
        const double cy0 = fromSelection ? ys0 : bb0[1] - 5.0;
        const double cw = fromSelection ? ys1 - ys0 : bb0[4] - bb0[1] + 10.0;
        const double cutWidth = lip + 0.30;
        // Along the hem, the strip must not end exactly on the neighbour's face. cutC shaves an
        // epsCut-deep notch out of both neighbours inside the strip footprint, and the strip is
        // extended epsExt (>= epsCut + 0.1) past ys0/ys1, so the strip end sits INSIDE the
        // neighbour material (true volume overlap) instead of touching it face-to-face.
        // In the standalone tool, the fold-back ends at the underside of the main sheet.
        // Remove material below that plane and keep the original full-thickness parent sheet.
        const double cutBTop = hemOnly ? zs : zs + ArgD(args, "eps", 0.3);
        const double epsCut = ArgD(args, "epscut", 0.2);
        const double epsExt = hemOnly ? 0.0 : epsCut + 0.1;
        int rcA = -1, rcB = -1, rcU = -1;
        bool rounded = r2 <= 0.0;
        bool flatReady = false;
        tag_t flatSolid = NULL_TAG;
        tag_t allowanceStrip = NULL_TAG;
        tag_t lipBodyKeep = NULL_TAG;
        std::string diag;
        auto makeBlock = [&](double x, double y, double z, double width, double length, double height)
        {
            if (!hemOnly) return HemMkBlock(x, y, z, width, length, height);
            double p[3];
            for (int i = 0; i < 3; ++i)
                p[i] = frame.origin[i] + outward*x*frame.axes[0][i] + alongSign*y*frame.axes[1][i] + z*frame.axes[2][i];
            char dx[64], dy[64], dz[64];
            snprintf(dx, sizeof(dx), "%.9f", width);
            snprintf(dy, sizeof(dy), "%.9f", length);
            snprintf(dz, sizeof(dz), "%.9f", height);
            auto *builder = session->Parts()->Work()->Features()->CreateBlockFeatureBuilder(nullptr);
            active = builder;
            builder->SetOriginAndLengths({p[0], p[1], p[2]}, dx, dy, dz);
            builder->SetOrientation(
                {outward*frame.axes[0][0], outward*frame.axes[0][1], outward*frame.axes[0][2]},
                {alongSign*frame.axes[1][0], alongSign*frame.axes[1][1], alongSign*frame.axes[1][2]});
            auto *feature = builder->CommitFeature();
            builder->Destroy();
            active = nullptr;
            tag_t block = NULL_TAG;
            if (feature) UF_MODL_ask_feat_body(feature->Tag(), &block);
            return block;
        };
        // ---- cutter / strip geometry (outward frame: xb = fold line, zs = plate bottom) ----
        // Actual x layout (xb=58.42 -> x=-58.42 is the fold line):
        //   plate x <= -58.42 (z 0..th) | R face x -58.42..-59.22 | return sheet x -58.42..-55.42 (z -th..0)
        //   cutA  outward [xb, xb+cutAWidth] -> removes the plate strip left of the fold line
        //   cutB  outward [xb-cutWidth, xb] -> removes the return sheet + plate bottom (ledge)
        //   strip outward [xb-biteX, xb+lip+BA] z [zs, zs+th] -> fills cutA's room, its right end
        //         reaches biteX into the plate that cutB left at z >= zs+eps (partial overlap).
        // Boolean rules learned the hard way (670028 zero wall thickness / 670362 gap):
        //   * never let two solids touch face-to-face without a partial volume overlap
        //   * never let a segment coincide completely in volume
        //   * any cutter block that sticks out of the merged cutter leaves a coplanar wall -> fail
        const double biteX = ArgD(args, "bitex", 0.3);
        const double cutAWidth = fmax(rad + 3.2, lip + allowance + 0.5);
        tag_t cutA = makeBlock(xb, cy0, zs - th - 1.0, cutAWidth, cw, 2.0 * th + 2.0);
        tag_t cutB = makeBlock(xb - cutWidth, cy0, zs - th - 1.0, cutWidth, cw, cutBTop - (zs - th - 1.0));
        // cutE shaves the plate top by 0.01 over the bite zone [xb-biteX, xb] so the strip's top
        // (z = zs+th) is NOT coplanar with the remaining plate top there. Without this the unite
        // is rejected as zero wall thickness: the two solids overlap in volume but their top
        // faces are flush over the whole bite, which NX treats as an ambiguous zero-thickness skin.
        // cutE extends into cutA's x range so the cutter merge is a real volume union (cutB and
        // cutE never overlap in z, so cutE must hang on cutA instead).
        tag_t cutE = hemOnly ? NULL_TAG : makeBlock(xb - biteX, cy0, zs + th - 0.05, biteX + 0.5, cw, th + 1.0);
        tag_t cutD = NULL_TAG;
        const double stripStart = xb + lip + allowance + 0.01; // outward max end of the allowance strip
        // Notches at both strip ends along the hem so the strip end-caps sit INSIDE the
        // neighbour material (corner scrap / R1 round end) instead of touching it face-to-face.
        std::vector<tag_t> notches;
        if (!hemOnly && ArgI(args, "notch", preserveProfile ? 1 : 0) != 0)
        {
            // x must overlap the cutter by volume, not by a face: cutB keeps z <= cutBTop, so the
            // notch tops out at cutBTop+0.1 (0.1 real overlap above the ledge) and spans outward
            // [xb-biteX+0.05, xb+cutAWidth-0.05] which is inside cutA (x >= xb) and cutB (x < xb).
            // The strip is extended epsExt=0.3 past ys0/ys1 while the notch is only 0.2 deep, so
            // the strip end lands 0.1 INSIDE the un-notched neighbour: volume overlap, no coplanar
            // contact. Verified: with the strip inset instead, the error flips from 670028 (zero
            // wall) to 670362 (gap) -- so the end-cap flushness was indeed the zero-wall cause.
            const double nx0 = xb - biteX + 0.05, nx1 = xb + cutAWidth - 0.05;
            // z starts 0.01 below the plate bottom: exactly 0 is coplanar with it (cut fails),
            // while -0.5 eats into the corner torus shell and leaves a sliver (cut fails too).
            tag_t c1 = makeBlock(nx0, ys0 - epsCut, zs - 0.01, nx1 - nx0, epsCut + 0.1, cutBTop - zs + 0.11);
            tag_t c2 = makeBlock(nx0, ys1 - 0.1, zs - 0.01, nx1 - nx0, epsCut + 0.1, cutBTop - zs + 0.11);
            for (tag_t c : {c1, c2}) if (c != NULL_TAG) notches.push_back(c);
            if (ArgI(args, "notch1", 0) != 0 && notches.size() == 2) notches.resize(1);
        }
        tag_t strip = NULL_TAG;
        if (preserveProfile)
        {
            auto *work = session->Parts()->Work();
            std::vector<NXOpen::Face *> returnFaces;
            for (const tag_t rf : selectedReturnFaces)
            {
                auto *rfObj = dynamic_cast<NXOpen::Face *>(NXOpen::NXObjectManager::Get(rf));
                if (rfObj) returnFaces.push_back(rfObj);
            }
            auto *face = returnFaces.empty() ? nullptr : returnFaces.front();
            if (!face || fabs(hemNormalZ) < 0.99)
            { session->UndoToMark(mark, NULL); SetMsg(msg, msgLen, "HemUnfold: invalid return face normal"); return EARG; }
            const bool lower = fabs(hemFaceZ - (zs - th)) < fabs(hemFaceZ - zs);
            bool reverse = (lower ? 1.0 : -1.0) * hemNormalZ < 0.0;
            NXOpen::Features::Feature *feature = NULL;
            for (int attempt = 0; attempt < 2 && !feature; attempt++)
            {
                auto *thicken = work->Features()->CreateThickenBuilder(NULL);
                active = thicken;
                std::vector<NXOpen::SelectionIntentRule *> rules{work->ScRuleFactory()->CreateRuleFaceDumb(returnFaces)};
                thicken->FaceCollector()->ReplaceRules(rules, false);
                thicken->BooleanOperation()->SetType(NXOpen::GeometricUtilities::BooleanOperation::BooleanTypeCreate);
                thicken->SetReverseDirection(reverse);
                thicken->FirstOffset()->SetValue(th);
                thicken->SecondOffset()->SetValue(0.0);
                thicken->SetTolerance(0.0254);
                try { feature = thicken->CommitFeature(); }
                catch (const NXOpen::NXException &e) { diag = e.Message(); }
                try { thicken->Destroy(); } catch (...) {}
                active = NULL;
                if (!feature) reverse = !reverse;
            }
            if (!feature)
            { session->UndoToMark(mark, NULL); SetMsg(msg, msgLen, "HemUnfold: could not thicken the fold-back face: %s", diag.c_str()); return EBUILD; }
            tag_t lipBody = NULL_TAG;
            if (feature) UF_MODL_ask_feat_body(feature->Tag(), &lipBody);
            lipBodyKeep = lipBody;
            double lipBox[6] = {};
            if (!lipBody || !frame.Box(lipBody, lipBox))
            { session->UndoToMark(mark, NULL); SetMsg(msg, msgLen, "HemUnfold: could not thicken the selected return face"); return EBUILD; }
            // Rigid half-turn preserves every boundary loop, with the new tangent at xb + allowance.
            const double pivotZ = 0.5 * (zs + th + lipBox[2]);
            double origin[3] = {xb + allowance / 2.0, 0.0, pivotZ};
            double axis[3] = {0.0, 1.0, 0.0}, angle = 180.0, matrix[12] = {};
            if (hemOnly)
            {
                for (int i = 0; i < 3; ++i)
                {
                    origin[i] = frame.origin[i] + outward*(xb + allowance/2.0)*frame.axes[0][i] + pivotZ*frame.axes[2][i];
                    axis[i] = frame.axes[1][i];
                }
            }
            int count = 1, copy = 2, layer = -1, trace = 2, status = 0;
            tag_t group = NULL_TAG;
            uf5945(origin, axis, &angle, matrix, &status);
            if (!status) uf5947(matrix, &lipBody, &count, &copy, &layer, &trace, &strip, &group, &status);
            if (status || !strip)
            { session->UndoToMark(mark, NULL); SetMsg(msg, msgLen, "HemUnfold: could not turn the selected return profile (%d)", status); return EBUILD; }
            UF_OBJ_set_blank_status(lipBody, UF_OBJ_BLANKED);
            // A body produced by a raw transform (uf5947) can carry parameterization that the boolean
            // engine rejects ("zero wall thickness" / "intersection gap"). Re-extract it so the
            // unfolded strip is a clean, freshly built solid before any unite.
            if (ArgI(args, "wash", hemOnly ? 0 : 1) != 0)
            {
                auto *washWork = session->Parts()->Work();
                auto *washSrc = dynamic_cast<NXOpen::Body *>(NXOpen::NXObjectManager::Get(strip));
                if (washWork && washSrc)
                {
                    auto *wash = washWork->Features()->CreateExtractFaceBuilder(NULL);
                    active = wash;
                    wash->SetType(NXOpen::Features::ExtractFaceBuilder::ExtractTypeBody);
                    wash->SetAssociative(false);
                    wash->SetHideOriginal(false);
                    std::vector<NXOpen::SelectionIntentRule *> washRules{washWork->ScRuleFactory()->CreateRuleBodyDumb({washSrc})};
                    wash->ExtractBodyCollector()->ReplaceRules(washRules, false);
                    NXOpen::Features::Feature *washFeat = NULL;
                    try { washFeat = wash->CommitFeature(); } catch (const NXOpen::NXException &we) { diag += std::string("washFail=") + we.Message() + " ; "; }
                    try { wash->Destroy(); } catch (...) {}
                    active = NULL;
                    tag_t washed = NULL_TAG;
                    if (washFeat && UF_MODL_ask_feat_body(washFeat->Tag(), &washed) == 0 && washed != NULL_TAG)
                    {
                        UF_OBJ_set_blank_status(strip, UF_OBJ_BLANKED);
                        strip = washed;
                        diag += "washed ; ";
                    }
                }
            }
            {
                double sb[6] = {};
                UF_MODL_ask_bounding_box(strip, sb);
                char t6[200];
                snprintf(t6, sizeof(t6), "turned strip=%u bbox=(%.3f,%.3f,%.3f)-(%.3f,%.3f,%.3f) lipBox=(%.3f,%.3f,%.3f)-(%.3f,%.3f,%.3f) lower=%d reverse=%d ; ",
                         (unsigned)strip, sb[0], sb[1], sb[2], sb[3], sb[4], sb[5],
                         lipBox[0], lipBox[1], lipBox[2], lipBox[3], lipBox[4], lipBox[5], lower ? 1 : 0, reverse ? 1 : 0);
                diag += t6;
            }
            const double overlap = 0.01;
            // Allowance strip covers ONLY the bend-allowance span (from biteX inside the plate
            // to BA+0.3 past the fold line) so it overlaps the turned return sheet (which lands
            // at outward [xb+BA, xb+BA+lip]) by 0.3 instead of swallowing it completely.
            // Both ends are extended epsExt into the neighbours and then chamfered to a wedge
            // (45 deg in the y-z plane), so the end surface is a slanted face that crosses the
            // neighbour material obliquely. A slanted end has no coplanar contact with the
            // corner scrap / R1 round end, which the boolean engine would otherwise reject.
            const double allowEnd = xb + allowance + 0.3;
            allowanceStrip = makeBlock(xb - biteX, ys0 - epsExt, zs, allowEnd - (xb - biteX), (ys1 + epsExt) - (ys0 - epsExt), th);
            char line[192];
            snprintf(line, sizeof(line), "profile=original; thickness=%.4f; bendK=%.4f; hemK=%.4f; BA=%.4f; ", th, bendK, hemK, allowance);
            diag += line;
        }
        else
            strip = makeBlock(xb - biteX, ys0, zs, stripStart - (xb - biteX), ys1 - ys0, th);
        if (cutA == NULL_TAG || cutB == NULL_TAG || strip == NULL_TAG || (preserveProfile && allowanceStrip == NULL_TAG))
        {
            session->UndoToMark(mark, NULL);
            SetMsg(msg, msgLen, "HemUnfold: block creation failed A=%u B=%u S=%u (rolled back)", (unsigned)cutA, (unsigned)cutB, (unsigned)strip);
            return EARG;
        }
        {
            double ba[6] = {}, bb[6] = {}, bs[6] = {};
            UF_MODL_ask_bounding_box(cutA, ba);
            UF_MODL_ask_bounding_box(cutB, bb);
            UF_MODL_ask_bounding_box(strip, bs);
            char t7[420];
            snprintf(t7, sizeof(t7), "cutA=(%.2f,%.2f,%.2f)-(%.2f,%.2f,%.2f) cutB=(%.2f,%.2f,%.2f)-(%.2f,%.2f,%.2f) strip=(%.2f,%.2f,%.2f)-(%.2f,%.2f,%.2f) xb=%.2f lip=%.2f BA=%.3f ys=%.2f..%.2f ; ",
                     ba[0], ba[1], ba[2], ba[3], ba[4], ba[5], bb[0], bb[1], bb[2], bb[3], bb[4], bb[5],
                     bs[0], bs[1], bs[2], bs[3], bs[4], bs[5], xb, lip, allowance, ys0, ys1);
            diag += t7;
        }
        int nr = 0; tag_t *res = NULL;
        char fm[256];
        if (preserveProfile)
        {
            const int merge = UF_MODL_unite_bodies(allowanceStrip, strip);
            if (merge)
            {
                session->UndoToMark(mark, NULL);
                fm[0] = 0; UF_get_fail_message(merge, fm);
                SetMsg(msg, msgLen, "HemUnfold: return profile and bend allowance could not join: %s", fm);
                return EBUILD;
            }
            strip = allowanceStrip;
        }
        {
            // R2 on the two end corners of the strip (vertical edges at x=xend, y=ys0/ys1)
            if (r2 > 0.0)
            {
                NXOpen::Features::EdgeBlendBuilder *eb = NULL;
                try
                {
                    NXOpen::Part *wk = session->Parts()->Work();
                    NXOpen::Body *sb = dynamic_cast<NXOpen::Body *>(NXOpen::NXObjectManager::Get(strip));
                    std::vector<NXOpen::Edge *> sel;
                    int nAll = 0;
                    std::vector<tag_t> sf0;
                    BodyFaces(strip, sf0);
                    if (wk && sb)
                    {
                        for (NXOpen::Edge *e : sb->GetEdges())
                        {
                            nAll++;
                            double p1[3] = {0}, p2[3] = {0};
                            int vc = 0;
                            if (UF_MODL_ask_edge_verts(e->Tag(), p1, p2, &vc) != 0) continue;
                            bool atEnd = fabs(p1[0] - xend) < 1e-3 && fabs(p2[0] - xend) < 1e-3;
                            bool atY = fabs(p1[1] - p2[1]) < 1e-3 && (fabs(p1[1] - ys0) < 1e-3 || fabs(p1[1] - ys1) < 1e-3);
                            bool alongZ = fabs(p1[2] - p2[2]) > 0.5 * th;
                            if (atEnd && atY && alongZ) sel.push_back(e);
                        }
                    }
                    char t3[160];
                    sprintf_s(t3, sizeof(t3), "R2 stripEdges=%d sel=%d facesBefore=%d ", nAll, (int)sel.size(), (int)sf0.size());
                    diag += t3;
                    if (!sel.empty())
                    {
                        eb = wk->Features()->CreateEdgeBlendBuilder(NULL);
                        active = eb;
                        NXOpen::EdgeDumbRule *rule = wk->ScRuleFactory()->CreateRuleEdgeDumb(sel);
                        NXOpen::ScCollector *coll = wk->ScCollectors()->CreateCollector();
                        std::vector<NXOpen::SelectionIntentRule *> rl;
                        rl.push_back(rule);
                        coll->ReplaceRules(rl, false);
                        char sr[32];
                        sprintf_s(sr, sizeof(sr), "%.4f", r2);
                        eb->AddChainset(coll, sr);
                        eb->CommitFeature();
                        eb->Destroy();
                        eb = NULL;
                        active = NULL;
                        std::vector<tag_t> sf1;
                        BodyFaces(strip, sf1);
                        rounded = sel.size() == 2 && sf1.size() >= sf0.size() + 2;
                        sprintf_s(t3, sizeof(t3), "R2 %s r=%.2f facesAfter=%d ; ", rounded ? "ok" : "incomplete", r2, (int)sf1.size());
                        diag += t3;
                    }
                    else diag += "R2 SKIPPED no end edges ; ";
                }
                catch (NXOpen::NXException &e)
                {
                    char t3[256];
                    sprintf_s(t3, sizeof(t3), "R2 FAILED code=%d %s ; ", e.ErrorCode(), e.Message());
                    diag += t3;
                    if (eb) { try { eb->Destroy(); } catch (...) {} }
                    active = NULL;
                }
                catch (...) { diag += "R2 FAILED unknown ; "; active = NULL; }
            }
        }
        if (fromSelection && !rounded)
        {
            session->UndoToMark(mark, NULL);
            SetMsg(msg, msgLen, "HemUnfold: both R2 corners are required: %s", diag.c_str());
            return EBUILD;
        }
        auto listBodies = [&](const char *label) -> std::string
        {
            std::string s = std::string(label) + ":";
            tag_t prt = UF_PART_ask_display_part();
            tag_t o = NULL_TAG;
            while (UF_OBJ_cycle_objs_in_part(prt, UF_solid_type, &o) == 0 && o != NULL_TAG)
            {
                int ty = 0, st = 0;
                UF_OBJ_ask_type_and_subtype(o, &ty, &st);
                if (st != UF_solid_body_subtype) continue;
                std::vector<tag_t> bf;
                BodyFaces(o, bf);
                char t2[64];
                sprintf_s(t2, sizeof(t2), " b%u=%d", (unsigned)o, (int)bf.size());
                s += t2;
            }
            return s + " ; ";
        };
        const bool noCut = ArgI(args, "nocut", 0) != 0;
        rcB = noCut ? 0 : UF_MODL_unite_bodies(cutA, cutB);
        if (rcB > 0) { fm[0] = 0; UF_get_fail_message(rcB, fm); diag += std::string("cutterMergeFail=") + fm + " ; "; }
        if (rcB == 0 && !noCut && cutD != NULL_TAG)
        {
            const int rcD = UF_MODL_unite_bodies(cutA, cutD);
            if (rcD > 0) { fm[0] = 0; UF_get_fail_message(rcD, fm); diag += std::string("ledgeMergeFail=") + fm + " ; "; }
            else cutD = NULL_TAG; // consumed by cutA
        }
        if (rcB == 0 && !noCut && cutE != NULL_TAG)
        {
            double eb[6] = {};
            std::vector<tag_t> ef;
            UF_MODL_ask_bounding_box(cutE, eb);
            BodyFaces(cutE, ef);
            char te[200];
            snprintf(te, sizeof(te), "cutE bbox=(%.2f,%.2f,%.2f)-(%.2f,%.2f,%.2f) faces=%d ; ",
                     eb[0], eb[1], eb[2], eb[3], eb[4], eb[5], (int)ef.size());
            diag += te;
            const int rcE = UF_MODL_unite_bodies(cutA, cutE);
            {
                std::vector<tag_t> af;
                BodyFaces(cutA, af);
                char ta[96];
                snprintf(ta, sizeof(ta), "cutterAfterE faces=%d rc=%d ; ", (int)af.size(), rcE);
                diag += ta;
            }
            if (rcE > 0) { fm[0] = 0; UF_get_fail_message(rcE, fm); diag += std::string("topShaveMergeFail=") + fm + " ; "; }
            else cutE = NULL_TAG; // consumed by cutA
        }        for (size_t ni = 0; rcB == 0 && !noCut && ni < notches.size(); ni++)
        {
            tag_t nt = notches[ni];
            if (nt == NULL_TAG) continue;
            double cb[6] = {};
            std::vector<tag_t> cf;
            UF_MODL_ask_bounding_box(nt, cb);
            BodyFaces(nt, cf);
            char tc[200];
            snprintf(tc, sizeof(tc), "notch%u bbox=(%.2f,%.2f,%.2f)-(%.2f,%.2f,%.2f) faces=%d ; ",
                     (unsigned)nt, cb[0], cb[1], cb[2], cb[3], cb[4], cb[5], (int)cf.size());
            diag += tc;
            const int rcC = UF_MODL_unite_bodies(cutA, nt);
            if (rcC > 0) { fm[0] = 0; UF_get_fail_message(rcC, fm); diag += std::string("notchMergeFail=") + fm + " ; "; }
            notches[ni] = NULL_TAG; // consumed by cutA (or orphaned on failure; undone with the mark)
        }
        if (rcB == 0 && !noCut)
        {
            if (debug)
            {
                std::vector<tag_t> pf;
                BodyFaces(cutA, pf);
                double pb[6] = {};
                UF_MODL_ask_bounding_box(cutA, pb);
                char tp[220];
                snprintf(tp, sizeof(tp), "cutterFinal tag=%u faces=%d bbox=(%.2f,%.2f,%.2f)-(%.2f,%.2f,%.2f) ; ",
                         (unsigned)cutA, (int)pf.size(), pb[0], pb[1], pb[2], pb[3], pb[4], pb[5]);
                diag += tp;
            }
            if (retainSourceInCut)
            {
                tag_t subtract = NULL_TAG, result = NULL_TAG;
                rcA = UF_MODL_subtract_bodies_with_retained_options(body, cutA, TRUE, FALSE, &subtract);
                if (!rcA) rcA = UF_MODL_ask_feat_body(subtract, &result);
                if (!rcA && (!result || result == sourceBody)) rcA = EBUILD;
                if (!rcA) body = result;
            }
            else
            {
                rcA = UF_MODL_subtract_bodies(body, cutA, &nr, &res);
                if (res) { UF_free(res); res = NULL; }
            }
            if (rcA > 0) { fm[0] = 0; UF_get_fail_message(rcA, fm); diag += std::string("cutFail=") + fm + " ; "; }
        }
        if (noCut) rcA = 0;
        recordTime("cut");
        if (debug) diag += listBodies("afterCut");
        if (rcA == 0)
        {
            if (debug)
            {
                double ub0[6] = {}, us0[6] = {};
                UF_MODL_ask_bounding_box(body, ub0);
                UF_MODL_ask_bounding_box(strip, us0);
                int bt = -1, st = -1, bvt = -1, svt = -1;
                UF_MODL_ask_body_type(body, &bt);
                UF_MODL_ask_body_type(strip, &st);
                UF_OBJ_ask_type_and_subtype(body, &bvt, &bvt);
                UF_OBJ_ask_type_and_subtype(strip, &svt, &svt);
                char t8[360];
                snprintf(t8, sizeof(t8), "preUnite body=%u type=%d bbox=(%.2f,%.2f,%.2f)-(%.2f,%.2f,%.2f) strip=%u type=%d bbox=(%.2f,%.2f,%.2f)-(%.2f,%.2f,%.2f) ; ",
                         (unsigned)body, bt, ub0[0], ub0[1], ub0[2], ub0[3], ub0[4], ub0[5],
                         (unsigned)strip, st, us0[0], us0[1], us0[2], us0[3], us0[4], us0[5]);
                diag += t8;
            }
            rcU = UF_MODL_unite_bodies(body, strip);
            if (rcU > 0)
            {
                fm[0] = 0; UF_get_fail_message(rcU, fm);
                diag += std::string("ufUniteFail=") + fm + " ; ";
                // Fallback: the NXOpen BooleanBuilder handles coplanar contact (strip end caps
                // flush with the corner scrap / R1 round end) better than the raw UFUN unite,
                // and exposes a tolerance. Try it before giving up.
                NXOpen::Part *wk = session->Parts()->Work();
                NXOpen::Body *target = dynamic_cast<NXOpen::Body *>(NXOpen::NXObjectManager::Get(body));
                NXOpen::Body *tool = dynamic_cast<NXOpen::Body *>(NXOpen::NXObjectManager::Get(strip));
                if (wk && target && tool)
                {
                    NXOpen::Features::BooleanBuilder *bb = NULL;
                    try
                    {
                        bb = wk->Features()->CreateBooleanBuilder(NULL);
                        active = bb;
                        bb->SetOperation(NXOpen::Features::Feature::BooleanTypeUnite);
                        bb->SetTarget(target);
                        std::vector<NXOpen::SelectionIntentRule *> trules{wk->ScRuleFactory()->CreateRuleBodyDumb({tool})};
                        bb->ToolBodyCollector()->ReplaceRules(trules, false);
                        NXOpen::Features::Feature *bf = bb->CommitFeature();
                        tag_t nb = NULL_TAG;
                        if (bf && UF_MODL_ask_feat_body(bf->Tag(), &nb) == 0 && nb != NULL_TAG) { body = nb; rcU = 0; diag += "nxUnite=ok ; "; }
                        else diag += "nxUnite=noBody ; ";
                    }
                    catch (const NXOpen::NXException &be) { diag += std::string("nxUniteFail=") + be.Message() + " ; "; }
                    catch (...) { diag += "nxUniteFail=unknown ; "; }
                    try { if (bb) bb->Destroy(); } catch (...) {}
                    active = NULL;
                }
            }
        }
        recordTime("unite");
        if (debug) diag += listBodies("afterUnite");
        UF_MODL_update();
        recordTime("update");
        diag += timing;

        std::vector<tag_t> fs;
        BodyFaces(body, fs);
        double bb[6] = {0};
        UF_MODL_ask_bounding_box(body, bb);

        char smInfo[400];
        smInfo[0] = 0;
        if (doSm && rcA == 0 && rcB == 0 && rcU == 0)
        {
            NXOpen::Part *work = session->Parts()->Work();
            NXOpen::Body *nb = dynamic_cast<NXOpen::Body *>(NXOpen::NXObjectManager::Get(body));
            if (work && nb)
            {
                NXOpen::Face *base = NULL;
                double largest = -1.0;
                for (NXOpen::Face *face : nb->GetFaces())
                {
                    int type = 0;
                    UF_MODL_ask_face_type(face->Tag(), &type);
                    if (type != 22) continue;
                    double box[6] = {0};
                    if (UF_MODL_ask_bounding_box(face->Tag(), box)) continue;
                    double dx = box[3] - box[0], dy = box[4] - box[1], dz = box[5] - box[2];
                    double score = dx * dy + dy * dz + dz * dx;
                    if (score > largest) { largest = score; base = face; }
                }
                auto sm = work->Features()->SheetmetalManager();
                if (base)
                {
                    if (!sm->IsSheetmetalBody(nb))
                    {
                        auto convert = sm->CreateConvertToSheetmetalFeatureBuilder(NULL);
                        active = convert;
                        convert->SetBaseFace(base);
                        convert->SetMaintainZeroBendRadius(true);
                        convert->Commit();
                        convert->Destroy();
                        active = NULL;
                    }
                    int cnt[5] = {0, 0, 0, 0, 0};
                    for (NXOpen::Face *f : nb->GetFaces())
                    {
                        int t = -1;
                        try { t = (int)sm->GetFaceType(f); } catch (...) {}
                        if (t >= 0 && t < 5) cnt[t]++;
                    }
                    sprintf_s(smInfo, sizeof(smInfo), " | sm: isSM=%d unk=%d web=%d bend=%d deform=%d thick=%d",
                              sm->IsSheetmetalBody(nb) ? 1 : 0, cnt[0], cnt[1], cnt[2], cnt[3], cnt[4]);
                }
            }
        }

        if (flatMode != 0 && rcA == 0 && rcB == 0 && rcU == 0)
        {
            auto collectBodies = [&]() -> std::vector<tag_t>
            {
                std::vector<tag_t> v;
                tag_t prt = UF_PART_ask_display_part();
                tag_t o = NULL_TAG;
                while (UF_OBJ_cycle_objs_in_part(prt, UF_solid_type, &o) == 0 && o != NULL_TAG)
                {
                    int ty = 0, st = 0;
                    UF_OBJ_ask_type_and_subtype(o, &ty, &st);
                    if (st == UF_solid_body_subtype) v.push_back(o);
                }
                return v;
            };
            std::vector<tag_t> before = collectBodies();
            NXOpen::Part *work2 = session->Parts()->Work();
            NXOpen::Body *nb2 = dynamic_cast<NXOpen::Body *>(NXOpen::NXObjectManager::Get(body));
            if (work2 && nb2)
            {
                NXOpen::Face *base2 = NULL;
                double largest2 = -1.0;
                for (NXOpen::Face *face : nb2->GetFaces())
                {
                    int type = 0;
                    UF_MODL_ask_face_type(face->Tag(), &type);
                    if (type != 22) continue;
                    double box[6] = {0};
                    if (UF_MODL_ask_bounding_box(face->Tag(), box)) continue;
                    double dx = box[3] - box[0], dy = box[4] - box[1], dz = box[5] - box[2];
                    double score = dx * dy + dy * dz + dz * dx;
                    if (score > largest2) { largest2 = score; base2 = face; }
                }
                double kval = ArgD(args, "k", 0.48);
                double kOld = -1.0;
                if (kval > 0.0)
                {
                    NXOpen::Preferences::SheetMetalPreferencesBuilder *pb = work2->Preferences()->SheetMetalPreferences()->CreateSheetMetalPreferencesBuilder();
                    active = pb;
                    NXOpen::Expression *ex = pb->NeutralFactor();
                    kOld = ex->Value();
                    ex->SetValue(kval);
                    pb->Commit();
                    pb->Destroy();
                    active = NULL;
                }
                auto sm2 = work2->Features()->SheetmetalManager();
                if (base2)
                {
                    if (!sm2->IsSheetmetalBody(nb2))
                    {
                        auto convert2 = sm2->CreateConvertToSheetmetalFeatureBuilder(NULL);
                        active = convert2;
                        convert2->SetBaseFace(base2);
                        convert2->SetMaintainZeroBendRadius(true);
                        convert2->Commit();
                        convert2->Destroy();
                        active = NULL;
                    }
                    if (kval > 0.0)
                    {
                        double rmin = ArgD(args, "rmin", 0.75), rmax = ArgD(args, "rmax", 1.65);
                        std::vector<NXOpen::Face *> bf;
                        int skipAxis = 0;
                        double bn[3] = {0, 0, 1};
                        {
                            int bt = 0, bnd = 0;
                            double bp[3] = {0}, bd[3] = {0}, bbx[6] = {0}, br = 0, brd = 0;
                            if (UF_MODL_ask_face_data(base2->Tag(), &bt, bp, bd, bbx, &br, &brd, &bnd) == 0)
                            {
                                double bl = sqrt(bd[0]*bd[0] + bd[1]*bd[1] + bd[2]*bd[2]);
                                if (bl > 1e-9) { bn[0] = bd[0]/bl; bn[1] = bd[1]/bl; bn[2] = bd[2]/bl; }
                            }
                        }
                        NXOpen::Body *nb3 = dynamic_cast<NXOpen::Body *>(NXOpen::NXObjectManager::Get(body));
                        if (nb3)
                        {
                            for (NXOpen::Face *fc : nb3->GetFaces())
                            {
                                int ft = 0, ndr = 0;
                                double p3[3] = {0}, d3[3] = {0}, bx3[6] = {0}, rr3 = 0, rd3 = 0;
                                if (UF_MODL_ask_face_data(fc->Tag(), &ft, p3, d3, bx3, &rr3, &rd3, &ndr) != 0 || ft != 16) continue;
                                if (rr3 < rmin || rr3 > rmax) continue;
                                double dl = sqrt(d3[0]*d3[0] + d3[1]*d3[1] + d3[2]*d3[2]);
                                double dot = (dl > 1e-9) ? fabs(d3[0]*bn[0] + d3[1]*bn[1] + d3[2]*bn[2]) / dl : 1.0;
                                if (dot > 0.3) { skipAxis++; continue; }
                                bf.push_back(fc);
                            }
                        }
                        char nb[160];
                        snprintf(nb, sizeof(nb), "RNF bendFaces=%d skipAxis=%d k=%.4f ; ", (int)bf.size(), skipAxis, kval);
                        diag += nb;
                        if (ArgI(args, "perface", 0) != 0)
                        {
                            int pfOk = 0, pfFail = 0;
                            for (size_t pi = 0; pi < bf.size(); pi++)
                            {
                                auto rn1 = sm2->CreateResizeNeutralFactorBuilder(NULL);
                                active = rn1;
                                bool good = false;
                                try
                                {
                                    std::vector<NXOpen::Face *> one(1, bf[pi]);
                                    std::vector<NXOpen::SelectionIntentRule *> rl1;
                                    rl1.push_back(work2->ScRuleFactory()->CreateRuleFaceDumb(one));
                                    rn1->BendFaces()->ReplaceRules(rl1, false);
                                    rn1->SetUseGlobal(false);
                                    rn1->NeutralFactor()->SetValue(kval);
                                    rn1->Commit();
                                    good = true;
                                }
                                catch (const NXOpen::NXException &) {}
                                try { rn1->Destroy(); } catch (...) {}
                                active = NULL;
                                if (good) pfOk++; else pfFail++;
                            }
                            char pb[96];
                            snprintf(pb, sizeof(pb), "RNF perface ok=%d fail=%d ; ", pfOk, pfFail);
                            diag += pb;
                        }
                        if (!bf.empty() && ArgI(args, "perface", 0) == 0)
                        {
                            auto rn = sm2->CreateResizeNeutralFactorBuilder(NULL);
                            active = rn;
                            std::vector<NXOpen::SelectionIntentRule *> rl;
                            rl.push_back(work2->ScRuleFactory()->CreateRuleFaceDumb(bf));
                            try
                            {
                                rn->BendFaces()->ReplaceRules(rl, false);
                                rn->SetUseGlobal(false);
                                rn->NeutralFactor()->SetValue(kval);
                                rn->Commit();
                                diag += "RNF commit ok ; ";
                            }
                            catch (const NXOpen::NXException &rex)
                            {
                                char eb[256];
                                snprintf(eb, sizeof(eb), "RNF FAILED code=%d ; ", (int)rex.ErrorCode());
                                diag += eb;
                            }
                            try { rn->Destroy(); } catch (...) {}
                            active = NULL;
                        }
                    }
                    // Check that several vertices on the fixed face remain at their original absolute coordinates.
                    std::vector<NXOpen::Point3d> fixedPoints;
                    if (fromSelection)
                    {
                        for (auto *edge : base2->GetEdges())
                        {
                            double p[3] = {}, q[3] = {};
                            int count = 0, status = 0;
                            if (UF_MODL_ask_edge_verts(edge->Tag(), p, q, &count) || count != 2 ||
                                UF_MODL_ask_point_containment(p, sourceBody, &status) || status != 3) continue;
                            fixedPoints.emplace_back(p[0], p[1], p[2]);
                        }
                    }
                    std::vector<NXOpen::Edge *> edges2 = base2->GetEdges();
                    NXOpen::Edge *axis = edges2.empty() ? nullptr : edges2[0];
                    if (fromSelection)
                    {
                        using FlatSolid = NXOpen::Features::SheetMetal::FlatSolidBuilder;
                        auto *flat = sm2->CreateFlatSolidFeatureBuilder(NULL);
                        active = flat;
                        flat->StationaryFace()->SetValue(base2);
                        flat->SetOrientation(FlatSolid::OrientationTypeDefault);
                        flat->SetTransformToAbsoluteCsys(false);
                        flat->SetAssociative(false);
                        int layer = 0;
                        if (UF_LAYER_ask_work_layer(&layer) == 0)
                        {
                            flat->SetLayerSetting(FlatSolid::LayerSettingOptionSpecify);
                            flat->SetFlatBodyLayer(layer);
                        }
                        flat->Commit();
                        flat->Destroy();
                    }
                    else
                    {
                        auto *flat = sm2->CreateFlatPatternBuilder(NULL);
                        active = flat;
                        flat->UpwardFace()->SetValue(base2);
                        if (axis) flat->XAxisEdge()->SetValue(axis);
                        flat->SetAssociative(true);
                        flat->SetKeepFlatSolidExternal(true);
                        flat->Commit();
                        flat->Destroy();
                    }
                    active = NULL;
                    if (kval > 0.0)
                    {
                        NXOpen::Preferences::SheetMetalPreferencesBuilder *pb2 = work2->Preferences()->SheetMetalPreferences()->CreateSheetMetalPreferencesBuilder();
                        active = pb2;
                        pb2->NeutralFactor()->SetValue(kOld);
                        pb2->Commit();
                        pb2->Destroy();
                        active = NULL;
                        char kb[128];
                        snprintf(kb, sizeof(kb), "K %.4f->%.4f->restored %.4f ; ", kOld, kval, kOld);
                        diag += kb;
                    }
                    UF_MODL_update();
                    std::vector<tag_t> after = collectBodies();
                    diag += "FLAT: ";
                    int nnew = 0;
                    for (size_t ai = 0; ai < after.size(); ai++)
                    {
                        bool existed = false;
                        for (size_t bi = 0; bi < before.size(); bi++) if (before[bi] == after[ai]) existed = true;
                        if (existed) continue;
                        int bodyType = 0;
                        if (UF_MODL_ask_body_type(after[ai], &bodyType) != 0 || bodyType != UF_MODL_SOLID_BODY) continue;
                        nnew++;
                        flatSolid = after[ai];
                        double fb[6] = {0};
                        UF_MODL_ask_bounding_box(after[ai], fb);
                        std::vector<tag_t> ff;
                        BodyFaces(after[ai], ff);
                        if (fromSelection)
                        {
                            int aligned = 0;
                            for (const auto &point : fixedPoints)
                            {
                                double p[3] = {point.X, point.Y, point.Z};
                                int status = 0;
                                if (!UF_MODL_ask_point_containment(p, flatSolid, &status) && status == 3) ++aligned;
                            }
                            char alignment[96];
                            snprintf(alignment, sizeof(alignment), "fixed-face vertices on source and flat=%d/%d ; ", aligned, (int)fixedPoints.size());
                            diag += alignment;
                        }
                        char t3[300];
                        sprintf_s(t3, sizeof(t3), "new b%u faces=%d size=%.2fx%.2fx%.2f bbox=(%.2f,%.2f,%.2f)-(%.2f,%.2f,%.2f) ; ",
                                  (unsigned)after[ai], (int)ff.size(), fb[3]-fb[0], fb[4]-fb[1], fb[5]-fb[2],
                                  fb[0], fb[1], fb[2], fb[3], fb[4], fb[5]);
                        diag += t3;
                        if (ArgI(args, "flat", 0) == 2 && nnew == 1)
                        {
                            int nodd = 0, shownOdd = 0;
                            std::string oddS;
                            for (size_t oi = 0; oi < ff.size(); oi++)
                            {
                                double q[6] = {0};
                                if (UF_MODL_ask_bounding_box(ff[oi], q) != 0) continue;
                                if (q[2] >= fb[5] - 0.85) continue;
                                nodd++;
                                if (shownOdd >= 14) continue;
                                int oty = 0;
                                UF_MODL_ask_face_type(ff[oi], &oty);
                                char t4[160];
                                sprintf_s(t4, sizeof(t4), "o%u:t%d,x%.1f..%.1f,y%.1f..%.1f,z%.2f..%.2f | ",
                                          (unsigned)ff[oi], oty, q[0], q[3], q[1], q[4], q[2], q[5]);
                                oddS += t4;
                                shownOdd++;
                            }
                            char t5[64];
                            sprintf_s(t5, sizeof(t5), "ODD(zmin<top-0.85) n=%d : ", nodd);
                            diag += std::string(t5) + oddS + " ; ";
                        }
                    }
                    if (nnew == 0) diag += "no new body ; ";
                    flatReady = fromSelection ? nnew == 1 : nnew > 0;
                }
            }
        }

        if (fromSelection && (rcA != 0 || rcB != 0 || rcU != 0 || (flatMode != 0 && !flatReady)))
        {
            // keepfail=1: leave the half-finished bodies in the part (no rollback) so the
            // face probe can inspect what the boolean actually produced.
            if (ArgI(args, "keepfail", 0) != 0)
            {
                for (tag_t t : {cutA, cutB, strip, allowanceStrip})
                    if (t) UF_OBJ_set_blank_status(t, UF_OBJ_NOT_BLANKED);
                if (lipBodyKeep) UF_OBJ_set_blank_status(lipBodyKeep, UF_OBJ_NOT_BLANKED);
                SetMsg(msg, msgLen, "HemUnfold(keepfail): bodies kept; cut=%d/%d unite=%d | %s", rcA, rcB, rcU, diag.c_str());
                return EBUILD;
            }
            session->UndoToMark(mark, NULL);
            const bool retryWashed = hemOnly && ArgI(args, "wash", -1) == -1;
            if (retainSourceInCut || retryWashed)
            {
                session->DeleteUndoMark(mark, nullptr);
                marked = false;
                std::string retry(args);
                if (retainSourceInCut) retry = "retaincut=0\n" + retry;
                else retry += "\nwash=1\n";
                return HemUnfold(retry.c_str(), msg, msgLen);
            }
            SetMsg(msg, msgLen, "HemUnfold: no single flat solid; cut=%d/%d unite=%d | %s", rcA, rcB, rcU, diag.c_str());
            return EBUILD;
        }
        if (keep && hemOnly)
        {
            // Imprint the fold start and the original bend-line position on the same skin.
            // Each split changes the topology, so locate its target on the current result.
            const auto imprintCrease = [&](double x, const char *name)
            {
                double center[3], planeNormal[3], faceProbe[3];
                const double probeOffset = fmin(0.05, allowance / 4.0);
                for (int i = 0; i < 3; ++i)
                {
                    planeNormal[i] = outward * frame.axes[0][i];
                    center[i] = frame.origin[i] + x * planeNormal[i] +
                        alongSign * (ys0 + ys1) / 2.0 * frame.axes[1][i] + zs * frame.axes[2][i];
                    faceProbe[i] = center[i] + probeOffset * planeNormal[i];
                }
                std::vector<tag_t> faces;
                BodyFaces(body, faces);
                tag_t targetFace = NULL_TAG;
                for (tag_t face : faces)
                {
                    int type = 0, sense = 0, status = 0;
                    double point[3], normal[3], box[6], radius, data;
                    if (!UF_MODL_ask_face_data(face, &type, point, normal, box, &radius, &data, &sense) &&
                        type == 22 && fabs(HemFrame::Dot(normal, frame.axes[2])) > 0.99999 &&
                        fabs(frame.Coordinate(point, 2) - zs) < 1e-5 &&
                        !UF_MODL_ask_point_containment(faceProbe, face, &status) && status != 2)
                    {
                        targetFace = face;
                        break;
                    }
                }
                if (!targetFace) throw std::runtime_error("Could not locate the unfolded surface for the crease");

                tag_t datum = NULL_TAG, imprint = NULL_TAG;
                int creaseError = UF_MODL_create_fixed_dplane(center, planeNormal, &datum);
                if (!creaseError)
                {
                    UF_MODL_imprint_faces_data_t input{1, &targetFace, datum};
                    creaseError = UF_MODL_create_impr_faces(&input, &imprint);
                }
                if (!creaseError) creaseError = UF_OBJ_set_blank_status(datum, UF_OBJ_BLANKED);
                if (creaseError)
                {
                    char error[256]{};
                    UF_get_fail_message(creaseError, error);
                    throw std::runtime_error("Could not imprint the hem crease (" + std::to_string(creaseError) + "): " + error);
                }
                auto *crease = dynamic_cast<NXOpen::Features::Feature *>(NXOpen::NXObjectManager::Get(imprint));
                if (!crease || UF_MODL_ask_feat_body(imprint, &body) || !body)
                    throw std::runtime_error("The hem crease did not return the unfolded solid");
                crease->SetName(NXOpen::NXString(name, NXOpen::NXString::UTF8));
            };
            imprintCrease(xb, "折口起点压印");
            imprintCrease(xb + allowance / 2.0, "原折弯位置压印");
            const size_t timingOffset = timing.size();
            recordTime("creases");
            diag += timing.substr(timingOffset) + "creases at fold start and allowance midpoint; ";
            std::vector<tag_t> members;
            for (auto *feature : *workPart->Features())
                if (!existingFeatures.count(feature->Tag())) members.push_back(feature->Tag());
            tag_t featureGroup = NULL_TAG;
            char groupName[] = "Hem Unfold";
            if (members.empty() || UF_MODL_create_set_of_feature(groupName, members.data(), (int)members.size(), FALSE, &featureGroup))
            {
                session->UndoToMark(mark, NULL);
                SetMsg(msg, msgLen, "HemUnfold: could not group the new features");
                return EBUILD;
            }
            auto *group = dynamic_cast<FeatureGroup *>(NXOpen::NXObjectManager::Get(featureGroup));
            if (!group) throw std::runtime_error("Hem feature group was not created");
            group->SetName(NXOpen::NXString(editable ? "压死边建模步骤" : "展开压死边", NXOpen::NXString::UTF8));
            if (editable)
            {
                SaveHemFeature(workPart, edited, selectedReturnFaces, rollTags, hemK, group, previous, previousMembers);
                if (previous)
                {
                    previous->RemoveAllMembers();
                    std::vector<NXOpen::TaggedObject *> remove(previousMembers.begin(), previousMembers.end());
                    remove.push_back(previous);
                    auto *update = session->UpdateManager();
                    if (update->AddObjectsToDeleteList(remove) || update->DoUpdate(mark))
                        throw std::runtime_error("Could not replace the previous hem model features");
                }
            }
            HideHemConstructionBodies(workPart, existingBodies, body);
            if (UF_OBJ_set_name(body, preview ? "HEM_PREVIEW_SOLID" : "HEM_OPENED_SOLID") != 0)
                throw std::runtime_error("Could not name the unfolded hem body");
            ShowHemResult(body);
            if (!preview && UF_OBJ_set_blank_status(sourceBody, UF_OBJ_BLANKED) != 0)
                throw std::runtime_error("Could not hide the original hem body");
            if (preview) UF_OBJ_set_translucency(body, 45);
        }
        if (hemOnly)
        {
            char line[96];
            snprintf(line, sizeof(line), "hem-only body=%u ; ", (unsigned)body);
            diag += line;
        }
        if (keep && fromSelection && flatSolid != NULL_TAG)
        {
            if (UF_OBJ_set_name(flatSolid, "HEM_FLAT_SOLID") != 0 ||
                UF_OBJ_set_blank_status(flatSolid, UF_OBJ_NOT_BLANKED) != 0 ||
                UF_OBJ_set_blank_status(sourceBody, UF_OBJ_NOT_BLANKED) != 0 ||
                UF_OBJ_set_blank_status(body, UF_OBJ_BLANKED) != 0)
            {
                session->UndoToMark(mark, NULL);
                SetMsg(msg, msgLen, "HemUnfold: could not present the flat solid");
                return EBUILD;
            }
        }
        if (!keep) session->UndoToMark(mark, NULL);
        SetMsg(msg, msgLen,
               "HemUnfold xb=%.4f zs=%.4f R=%.4f th=%.4f | rcCutA=%d rcCutB=%d rcUnite=%d | faces=%d bbox=(%.3f,%.3f,%.3f)-(%.3f,%.3f,%.3f)%s | %s",
               xb, zs, rad, th, rcA, rcB, rcU, (int)fs.size(),
               bb[0], bb[1], bb[2], bb[3], bb[4], bb[5], smInfo, (diag + (keep ? " KEPT" : " rolled back")).c_str());
        return OK;
    }
    catch (const NXOpen::NXException &e)
    {
        if (active) { try { active->Destroy(); } catch (...) {} }
        if (marked) session->UndoToMark(mark, NULL);
        SetMsg(msg, msgLen, "HemUnfold code=%d %s (rolled back)", e.ErrorCode(), e.Message());
        return ENXEXC;
    }
    catch (const std::exception &error)
    {
        if (active) { try { active->Destroy(); } catch (...) {} }
        if (marked) { try { session->UndoToMark(mark, nullptr); } catch (...) {} }
        SetMsg(msg, msgLen, "HemUnfold: %s (rolled back)", error.what());
        return EBUILD;
    }
    catch (...)
    {
        if (active) { try { active->Destroy(); } catch (...) {} }
        if (marked) session->UndoToMark(mark, NULL);
        SetMsg(msg, msgLen, "HemUnfold failed (rolled back)");
        return EUNKNOWN;
    }
}

// ---------------- SmPrefs: read-only dump of the work part's sheet metal preferences ----------------
// usage: analyze fn=SmPrefs
extern "C" __declspec(dllexport) int SmPrefs(const char *args, char *msg, int msgLen)
{
    (void)args;
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;
    try
    {
        NXOpen::Session *session = NXOpen::Session::GetSession();
        NXOpen::Part *work = session->Parts()->Work();
        if (!work) { SetMsg(msg, msgLen, "SmPrefs: no work part"); return EARG; }
        NXOpen::Preferences::SheetMetalPreferencesManager *pm = work->Preferences()->SheetMetalPreferences();
        if (!pm) { SetMsg(msg, msgLen, "SmPrefs: no sheet metal preferences manager"); return ENOTFOUND; }
        int method = (int)pm->GetBendDefinitionMethod();
        NXOpen::Expression *ek = pm->GetNeutralFactor();
        NXOpen::Expression *er = pm->GetBendRadius();
        NXOpen::Expression *et = pm->GetMaterialThickness();
        double kv = ek ? ek->Value() : -1.0;
        double rv = er ? er->Value() : -1.0;
        double tv = et ? et->Value() : -1.0;
        std::string table = pm->GetBendTable().GetText();
        SetMsg(msg, msgLen,
               "SmPrefs method=%d (0=NeutralFactor 1=BendTable 2=AllowanceFormula 3=MaterialTable 4=ToolTable 5=AllowanceTable 6=DeductionTable 7=DeductionFormula 8=Din6935) | K=%.4f R=%.4f th=%.4f | bendTable='%s'",
               method, kv, rv, tv, table.c_str());
        return OK;
    }
    catch (const NXOpen::NXException &e)
    {
        SetMsg(msg, msgLen, "SmPrefs code=%d %s", e.ErrorCode(), e.Message());
        return ENXEXC;
    }
    catch (...)
    {
        SetMsg(msg, msgLen, "SmPrefs failed");
        return EUNKNOWN;
    }
}

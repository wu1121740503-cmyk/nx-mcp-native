// NxUnfoldBtn.dll —— 「展开轮廓」外挂（抽取面 → 偏置面 → 一步式展开）

// ------------------------------------------------------------------

// 做什么：

//   点按钮 → 弹窗选面 → 抽成一个片体 → 按半料厚偏置到中位面

//   → 一步式展开（固定基准边）→ 显示展开轮廓 → 轮廓上线到 200 层/186 色/细线

//   → 中间片体自动消隐（可配置为不处理），只留展平片体 + 轮廓线。

//

// 为什么这么拆：

//   三个步骤在原 NxStep.dll 里都已跑通（ExtractFaces / OffsetSheet /

//   RunOnestep / ShowProfile），这里只是"编排 + 参数 + 收尾"，

//   不再重写几何算法，避免把踩平的坑再踩一遍。

//

// 硬约束（踩过的坑）：

//   ① startup 目录里的 DLL **只许链 UFUN**，不许静态链 NXOpen

//      —— 否则 ufsta 注册失效。所以对 NxStep.dll 用 LoadLibrary 动态加载，

//      调用完立即 FreeLibrary（与 NxMcpBridge 的做法一致）。

//   ② 面向 NX 的所有中文字符串必须转本地代码页（GBK），否则乱码。

//   ③ MenuScript .men 必须 GBK + CRLF；BITMAP 之后只能跟 ACTIONS。

// ------------------------------------------------------------------

#define WIN32_LEAN_AND_MEAN

#include <windows.h>

#include <stdio.h>

#include <stdlib.h>

#include <stdarg.h>

#include <cmath>

#include <string.h>



#include <uf.h>

#include <uf_mb.h>

#include <uf_ui.h>

#include <uf_modl.h>

#include <uf_obj.h>

#include <uf_part.h>

#include <uf_disp.h>

#include <uf_eval.h>

#include <uf_trns.h>

#include <uf_view_ugopenint.h>

#include <uf_attr.h>

#include <uf_defs.h>

#include <uf_curve.h>



// NXOpen 只用于「抑制/删除特征」这一件事（UFUN 没有跨版本的抑制接口）

#include <NXOpen/Session.hxx>

#include <NXOpen/Part.hxx>

#include <NXOpen/PartCollection.hxx>

#include <NXOpen/NXObjectManager.hxx>

#include <NXOpen/Features_Feature.hxx>

#include <NXOpen/Features_FeatureCollection.hxx>

#include <NXOpen/NXException.hxx>



#include <vector>

#include <string>

#include <algorithm>

#include <NXOpen/NXVariant.hxx>



// ---------------- 编码转换 ----------------

static void ToLocal(const char *u8, char *out, size_t outLen)

{

    if (!out || outLen == 0) return;

    out[0] = 0;

    if (!u8) return;

    int wl = MultiByteToWideChar(CP_UTF8, 0, u8, -1, NULL, 0);

    if (wl <= 0) { strncpy_s(out, outLen, u8, _TRUNCATE); return; }

    wchar_t *w = (wchar_t *)malloc((size_t)wl * sizeof(wchar_t));

    if (!w) { strncpy_s(out, outLen, u8, _TRUNCATE); return; }

    MultiByteToWideChar(CP_UTF8, 0, u8, -1, w, wl);

    WideCharToMultiByte(CP_ACP, 0, w, -1, out, (int)outLen, NULL, NULL);

    free(w);

}



// ---------------- 日志 ----------------

static void LogMsg(const char *fmt, ...)

{

    char path[MAX_PATH] = {0};

    char tmp[MAX_PATH] = {0};

    if (GetTempPathA(MAX_PATH, tmp) == 0) return;

    sprintf_s(path, MAX_PATH, "%snx_unfold_btn.log", tmp);



    char u8[2048] = {0};

    va_list ap;

    va_start(ap, fmt);

    vsnprintf_s(u8, sizeof(u8), _TRUNCATE, fmt, ap);

    va_end(ap);



    char loc[2048] = {0};

    ToLocal(u8, loc, sizeof(loc));



    FILE *f = NULL;

    if (fopen_s(&f, path, "a") != 0 || !f) return;

    SYSTEMTIME st;

    GetLocalTime(&st);

    fprintf(f, "[%02d:%02d:%02d] %s\n", st.wHour, st.wMinute, st.wSecond, loc);

    fclose(f);

}



static void SetStatus(const char *text)

{

    char loc[2048] = {0};

    ToLocal(text, loc, sizeof(loc));

    UF_UI_set_status(loc);

}



static char s_gbkMsg[1024];

static char s_gbkTitle[256];

static char *GbkMsg(const char *u8)

{

    ToLocal(u8, s_gbkMsg, sizeof(s_gbkMsg));

    return s_gbkMsg;

}

static char *GbkTitle(const char *u8)

{

    ToLocal(u8, s_gbkTitle, sizeof(s_gbkTitle));

    return s_gbkTitle;

}



// ---------------- 配置（模块旁 unfold.ini，缺省即用内置值） ----------------

struct Cfg

{

    double offsetRatio;   // 偏置距离 = 料厚 × 该系数；0 = 不偏置

    double defaultThick;  // 料厚测不出来时的兜底值（需 allow_default_thick=1 才生效）

    int    allowDefault;  // 1 = 允许用兜底料厚继续；0 = 直接报错停

    int    offsetReverse; // 1 = 反向（朝材料内部，默认）0 = 沿面法向 -1 = 按质心自动猜

    int    fixBase;       // 一步式是否固定基准边

    int    hideTemp;      // 1=中间片体消隐 0=保留可见

    int    extractNoHoles; // 1=抽取面时就删掉孔（ExtractFaceBuilder::DeleteHoles）

    int    noHoles;       // 1=轮廓去孔（只留外轮廓）

    int    createSheet;   // 0=一步式只出轮廓线、不生成展平片体（默认）

    int    dumbCurves;    // 1=轮廓复制成独立曲线（排样要动它，特征曲线会搞坏保存）

    int    hideFeatures;  // 1=抑制抽取/偏置/一步式三个特征 2=直接删除 0=保留

    int    holeMode;       // 1=删除孔轮廓 2=消隐

    int    layer;

    int    color;

    int    width;         // NX 线宽枚举：0=Normal(0.25) 1=Thick(0.50) 2=Thin(0.13)

};



static Cfg g_cfg = {0.5, 1.0, 0, 1, 1, 1, 1, 1, 0, 1, 1, 1, 200, 186, 2};



static std::wstring ModuleFile(const wchar_t *filename)

{

    HMODULE self = NULL;

    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,

        reinterpret_cast<LPCWSTR>(&ModuleFile), &self)) return filename;

    wchar_t path[32768] = {};

    if (!GetModuleFileNameW(self, path, 32768)) return filename;

    std::wstring value(path);

    return value.substr(0, value.find_last_of(L"\\/") + 1) + filename;

}



static void LoadCfg()

{

    g_cfg = Cfg{0.5, 1.0, 0, 1, 1, 1, 1, 1, 0, 1, 1, 1, 200, 186, 2}; // 每次点击重读，先复位

    wchar_t overridePath[32768] = {};

    const DWORD length = GetEnvironmentVariableW(L"NX_MCP_UNFOLD_CONFIG", overridePath, 32768);

    std::wstring path = length > 0 && length < 32768 ? std::wstring(overridePath) : ModuleFile(L"unfold.ini");

    FILE *f = NULL;

    if (_wfopen_s(&f, path.c_str(), L"r") != 0 || !f) return;

    char line[512];

    while (fgets(line, sizeof(line), f))

    {

        char *p = line;

        while (*p == ' ' || *p == '\t') p++;

        if (*p == '#' || *p == ';' || *p == '[' || *p == 0) continue;

        char *eq = strchr(p, '=');

        if (!eq) continue;

        *eq = 0;

        char key[128] = {0}, val[128] = {0};

        strncpy_s(key, sizeof(key), p, _TRUNCATE);

        strncpy_s(val, sizeof(val), eq + 1, _TRUNCATE);

        // 去掉尾部空白

        for (int i = (int)strlen(key) - 1; i >= 0 && (key[i] == ' ' || key[i] == '\t'); i--) key[i] = 0;

        for (int i = (int)strlen(val) - 1; i >= 0 && (val[i] == ' ' || val[i] == '\t' || val[i] == '\r' || val[i] == '\n'); i--) val[i] = 0;



        if (_stricmp(key, "offset_ratio") == 0)      g_cfg.offsetRatio = atof(val);

        else if (_stricmp(key, "default_thick") == 0) g_cfg.defaultThick = atof(val);

        else if (_stricmp(key, "allow_default_thick") == 0) g_cfg.allowDefault = atoi(val);

        else if (_stricmp(key, "offset_reverse") == 0) g_cfg.offsetReverse = atoi(val);

        else if (_stricmp(key, "fix_base") == 0)      g_cfg.fixBase = atoi(val);

        else if (_stricmp(key, "hide_temp") == 0)     g_cfg.hideTemp = atoi(val);

        else if (_stricmp(key, "outline_no_holes") == 0) g_cfg.noHoles = atoi(val);

        else if (_stricmp(key, "extract_no_holes") == 0) g_cfg.extractNoHoles = atoi(val);

        else if (_stricmp(key, "create_flat_sheet") == 0) g_cfg.createSheet = atoi(val);

        else if (_stricmp(key, "dumb_curves") == 0)   g_cfg.dumbCurves = atoi(val);

        else if (_stricmp(key, "hide_features") == 0) g_cfg.hideFeatures = atoi(val);

        else if (_stricmp(key, "hole_mode") == 0)     g_cfg.holeMode = atoi(val);

        else if (_stricmp(key, "outline_layer") == 0) g_cfg.layer = atoi(val);

        else if (_stricmp(key, "outline_color") == 0) g_cfg.color = atoi(val);

        else if (_stricmp(key, "outline_width") == 0)

        {

            // 既接受 NX 的线宽枚举，也接受毫米值：0.13 → Thin(2)

            double v = atof(val);

            if (v > 0 && v < 0.5)

            {

                if (v <= 0.20)      g_cfg.width = UF_OBJ_WIDTH_THIN;    // 0.13mm

                else if (v <= 0.35) g_cfg.width = UF_OBJ_WIDTH_NORMAL;  // 0.25mm

                else                g_cfg.width = UF_OBJ_WIDTH_THICK;   // 0.50mm

                LogMsg("cfg: outline_width=%.2fmm → 枚举 %d", v, g_cfg.width);

            }

            else g_cfg.width = atoi(val);

        }

    }

    fclose(f);

    LogMsg("cfg: ratio=%.3f thick0=%.3f allowDef=%d reverse=%d fixbase=%d hide=%d extractNoHole=%d outlineNoHole=%d sheet=%d layer=%d color=%d width=%d",

           g_cfg.offsetRatio, g_cfg.defaultThick, g_cfg.allowDefault, g_cfg.offsetReverse,

           g_cfg.fixBase, g_cfg.hideTemp, g_cfg.extractNoHoles, g_cfg.noHoles,

           g_cfg.createSheet, g_cfg.layer, g_cfg.color, g_cfg.width);

}



// ---------------- NxStep.dll 动态加载 ----------------

typedef int (*FnExtractFaces)(int bodyTag, int *faceTags, int faceCount, int mode,

                              double angleTol, char *msg, int msgLen);

typedef int (*FnExtractFacesEx)(int bodyTag, int *faceTags, int faceCount, int mode,

                                double angleTol, int deleteHoles, char *msg, int msgLen);

typedef int (*FnOffsetSheet)(int sheetTag, double dist, int reverse, char *msg, int msgLen);

typedef int (*FnRunOnestep)(int bodyTag, double thick, int process, int surface,

                            int objectType, int fixBase, char *msg, int msgLen);

typedef int (*FnRunOnestepEx)(int bodyTag, double thick, int process, int surface,

                              int objectType, int fixBase, int displayFlatten,

                              char *msg, int msgLen);

typedef int (*FnRunOnestepWithEdges)(int bodyTag, double thick, const int *edges, int count, char *msg, int msgLen);

typedef int (*FnShowProfile)(int featureTag, char *msg, int msgLen);

typedef int (*FnShowProfileEx)(int featureTag, int createSheet, char *msg, int msgLen);



struct StepApi

{

    HMODULE lib;

    FnExtractFacesEx extract;   // 优先用带 deleteHoles 的新接口

    FnOffsetSheet  offset;

    FnRunOnestep   onestep;

    FnRunOnestepEx onestepEx;  // 新接口：可关掉特征自绘的展平形状（否则轮廓叠两条）

    FnRunOnestepWithEdges onestepWithEdges;

    FnShowProfile  profile;    // 老接口（会生成片体）

    FnShowProfileEx profileEx; // 新接口：可选择不生成片体

};



static std::wstring StepDllPath()

{

    wchar_t path[32768] = {};

    const DWORD n = GetEnvironmentVariableW(L"NX_MCP_STEP_DLL", path, 32768);

    return n > 0 && n < 32768 ? std::wstring(path) : ModuleFile(L"NxStep.dll");

}



static bool OpenStepApi(StepApi &api, std::string &err)

{

    memset(&api, 0, sizeof(api));

    const std::wstring p = StepDllPath();

    api.lib = LoadLibraryW(p.c_str());

    if (!api.lib)

    {

        char buf[512];

        sprintf_s(buf, sizeof(buf), "Cannot load sibling NxStep.dll (%lu)", GetLastError());

        err = buf;

        return false;

    }

    api.extract  = (FnExtractFacesEx)GetProcAddress(api.lib, "ExtractFacesEx");

    if (!api.extract)

        LogMsg("unfold: NxStep.dll 无 ExtractFacesEx（旧版），抽面将不去孔");

    api.offset   = (FnOffsetSheet)GetProcAddress(api.lib, "OffsetSheet");

    api.onestep  = (FnRunOnestep)GetProcAddress(api.lib, "RunOnestep");

    api.onestepEx = (FnRunOnestepEx)GetProcAddress(api.lib, "RunOnestepEx");

    api.onestepWithEdges = (FnRunOnestepWithEdges)GetProcAddress(api.lib, "RunOnestepWithEdges");

    if (!api.onestepEx)

        LogMsg("unfold: NxStep.dll 无 RunOnestepEx，轮廓可能被特征自绘重复一遍");

    api.profile  = (FnShowProfile)GetProcAddress(api.lib, "ShowProfile");

    api.profileEx = (FnShowProfileEx)GetProcAddress(api.lib, "ShowProfileEx");

    if (!api.profileEx)

        LogMsg("unfold: NxStep.dll 无 ShowProfileEx，将无法关闭展平片体生成");

    if (!api.extract || !api.offset || !api.onestep || !(api.profileEx || api.profile))

    {

        FreeLibrary(api.lib);

        memset(&api, 0, sizeof(api));

        err = "NxStep.dll 缺少导出（ExtractFaces/OffsetSheet/RunOnestep/ShowProfile）";

        return false;

    }

    return true;

}



static void CloseStepApi(StepApi &api)

{

    if (api.lib) FreeLibrary(api.lib);

    memset(&api, 0, sizeof(api));

}



// ---------------- 快照 / 差异 ----------------

static void SnapshotBodies(std::vector<tag_t> &out)

{

    out.clear();

    tag_t part = UF_PART_ask_display_part();

    if (part == NULL_TAG) return;

    tag_t obj = NULL_TAG;

    while (UF_OBJ_cycle_objs_in_part(part, UF_solid_type, &obj) == 0 && obj != NULL_TAG)

    {

        int t = 0, s = 0;

        if (UF_OBJ_ask_type_and_subtype(obj, &t, &s) != 0) continue;

        if (t == UF_solid_type && s == UF_solid_body_subtype) out.push_back(obj);

    }

}



static void SnapshotCurves(std::vector<tag_t> &out)

{

    out.clear();

    tag_t part = UF_PART_ask_display_part();

    if (part == NULL_TAG) return;

    tag_t obj = NULL_TAG;

    while (UF_OBJ_cycle_objs_in_part(part, UF_line_type, &obj) == 0 && obj != NULL_TAG)

        out.push_back(obj);

    obj = NULL_TAG;

    while (UF_OBJ_cycle_objs_in_part(part, UF_spline_type, &obj) == 0 && obj != NULL_TAG)

        out.push_back(obj);

    obj = NULL_TAG;

    while (UF_OBJ_cycle_objs_in_part(part, UF_conic_type, &obj) == 0 && obj != NULL_TAG)

        out.push_back(obj);

}



static bool InVec(const std::vector<tag_t> &v, tag_t t)

{

    for (size_t i = 0; i < v.size(); i++) if (v[i] == t) return true;

    return false;

}



static void NewInSnapshot(const std::vector<tag_t> &before, const std::vector<tag_t> &after,

                          std::vector<tag_t> &out)

{

    out.clear();

    for (size_t i = 0; i < after.size(); i++)

        if (!InVec(before, after[i])) out.push_back(after[i]);

}



// ---------------- 料厚：t = 2V/A（板料体积/表面积反算，实测） ----------------

// 对等厚板件这是精确解：V = A_单面 × t，而 A = 2×A_单面，所以 t = 2V/A。

// 单次质量属性调用即可，比"找反向平行面对"稳得多。

// ⚠️ 单位坑：UF_MODL_ask_mass_props_3d 用 units=4（kg-米）时体积是 m³、面积 m²，

//    算出的 t 是**米**。模型是毫米时必须 ×1000，否则偏置量差三个数量级

//    （实测过一次：t=0.001"米" 被当成 0.001mm 用，偏置等于没偏）。

struct Plate

{

    double thick;      // 模型单位

    double volume;     // 原始（质量属性单位）

    double area;       // 原始

    double centroid[3];

    bool ok;

};



static double UnitScaleToModel(int partUnits)

{

    // units=4 → 长度单位是米

    // UF_PART_METRIC: 毫米 → 1000；UF_PART_ENGLISH: 英寸 → 39.3700787

    return (partUnits == UF_PART_ENGLISH) ? 39.3700787402 : 1000.0;

}



// 片体面积（质量属性 type=2 = Thin Shell，返回面积在 mp[0]，单位 m²）

static double SheetArea(tag_t sheetTag)

{

    double mp[47] = {0};

    double stat[13] = {0};

    double acc[11] = {0.999, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

    tag_t objs[1] = {sheetTag};

    if (UF_MODL_ask_mass_props_3d(objs, 1, 2, 4, 1.0, 1, acc, mp, stat) != 0) return 0.0;

    return mp[0];

}



static Plate MeasurePlate(tag_t bodyTag)

{

    Plate pl;

    memset(&pl, 0, sizeof(pl));



    double mp[47] = {0};

    double stat[13] = {0};

    double acc[11] = {0.999, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

    tag_t objs[1] = {bodyTag};

    if (UF_MODL_ask_mass_props_3d(objs, 1, 1, 4, 1.0, 1, acc, mp, stat) != 0) return pl;



    pl.area = mp[0];

    pl.volume = mp[1];

    pl.centroid[0] = mp[3];

    pl.centroid[1] = mp[4];

    pl.centroid[2] = mp[5];

    if (pl.area <= 1e-12 || pl.volume <= 1e-12) return pl;



    int units = UF_PART_METRIC;

    tag_t part = UF_PART_ask_display_part();

    if (part != NULL_TAG) UF_PART_ask_units(part, &units);

    double k = UnitScaleToModel(units);



    double t = 2.0 * pl.volume / pl.area * k;   // 米 → 模型单位

    if (t <= 1e-6 || t > 100.0) return pl;

    pl.thick = t;

    // 质心也换算到模型单位，否则和面心（模型单位）比较时差三个数量级，

    // 偏置方向会判反 —— 判反的代价是展开轮廓整体偏一个料厚。

    pl.centroid[0] *= k;

    pl.centroid[1] *= k;

    pl.centroid[2] *= k;

    pl.ok = true;

    return pl;

}



// 偏置方向自动判定：料在面法向的哪一侧。

// 板料质心必在实体内部，所以 (质心 - 面心)·法向 < 0 → 材料在 -法向 侧 → 反向后偏置。

static int AutoReverse(tag_t face, const Plate &pl)

{

    if (!pl.ok) return 1;

    double pt[3] = {0}, d1[3] = {0}, d2[3] = {0};

    double uu[3] = {0}, vv[3] = {0}, nrm[3] = {0}, rad[2] = {0};

    double uv[2] = {0.5, 0.5};

    double umm[4] = {0};

    if (UF_MODL_ask_face_uv_minmax(face, umm) == 0)

    {

        uv[0] = (umm[0] + umm[1]) * 0.5;

        uv[1] = (umm[2] + umm[3]) * 0.5;

    }

    if (UF_MODL_ask_face_props(face, uv, pt, d1, d2, uu, vv, nrm, rad) != 0) return 1;

    double ln = sqrt(nrm[0] * nrm[0] + nrm[1] * nrm[1] + nrm[2] * nrm[2]);

    if (ln < 1e-12) return 1;

    double n[3] = {nrm[0] / ln, nrm[1] / ln, nrm[2] / ln};

    double dot = (pl.centroid[0] - pt[0]) * n[0]

               + (pl.centroid[1] - pt[1]) * n[1]

               + (pl.centroid[2] - pt[2]) * n[2];

    return (dot < 0.0) ? 1 : 0;   // 1 = 沿 -法向 偏（朝材料内部）

}



// ---------------- 选面 ----------------

static std::vector<tag_t> FaceEdges(const std::vector<tag_t> &faces)

{

    std::vector<tag_t> edges;

    for (tag_t face : faces)

    {

        uf_list_p_t list = NULL;

        if (UF_MODL_ask_face_edges(face, &list) != 0 || !list) continue;

        int count = 0;

        UF_MODL_ask_list_count(list, &count);

        for (int i = 0; i < count; ++i)

        {

            tag_t edge = NULL_TAG;

            if (UF_MODL_ask_list_item(list, i, &edge) == 0 && edge != NULL_TAG && !InVec(edges, edge))

                edges.push_back(edge);

        }

        UF_MODL_delete_list(&list);

    }

    return edges;

}



static double MeasureSharedThickness(tag_t body)

{

    const std::vector<NXOpen::NXVariant> args { NXOpen::NXVariantEntry(static_cast<int>(body)) };

    char path[MAX_PATH];

    DWORD length = GetEnvironmentVariableA("NX_UNFOLD_MEASUREMENT_DLL", path, MAX_PATH);

    const char *library = length > 0 && length < MAX_PATH ? path : "D:\\LAYOUT\\STARTUP\\NXStripLayout.dll";

    auto result = NXOpen::Session::GetSession()->Execute(library,

        "UnfoldThickness", "Measure", args);

    auto value = std::get_if<NXOpen::NXVariantEntry>(&result);

    auto thickness = value ? std::get_if<double>(value) : nullptr;

    return thickness && std::isfinite(*thickness) ? *thickness : 0.0;

}



static int FaceSelInit(UF_UI_selection_p_t select, void *user_data)

{

    (void)user_data;

    UF_UI_mask_t mask[2];

    mask[0].object_type = UF_solid_type;

    mask[0].object_subtype = UF_all_subtype;

    mask[0].solid_type = UF_UI_SEL_FEATURE_ANY_FACE;

    mask[1].object_type = UF_solid_type;

    mask[1].object_subtype = UF_all_subtype;

    mask[1].solid_type = UF_UI_SEL_FEATURE_CONVERGENT_FACE;

    if (UF_UI_set_sel_mask(select, UF_UI_SEL_MASK_CLEAR_AND_ENABLE_SPECIFIC, 2, mask) != 0)

        return UF_UI_SEL_FAILURE;

    return UF_UI_SEL_SUCCESS;

}



static bool PickFaces(std::vector<tag_t> &out, std::string &err)

{

    out.clear();

    int response = 0, count = 0;

    tag_t *objs = NULL;

    int rc = UF_UI_select_with_class_dialog(

        GbkMsg("选择要展开的面（可多选），选好点【确定】"),

        GbkTitle("展开轮廓 — 选择面"),

        UF_UI_SEL_SCOPE_WORK_PART,

        FaceSelInit, NULL,

        &response, &count, &objs);



    if (rc != 0)

    {

        char buf[256];

        sprintf_s(buf, sizeof(buf), "选择对话框失败 rc=%d", rc);

        err = buf;

        return false;

    }

    if (response == UF_UI_CANCEL || response == UF_UI_BACK)

    {

        err = "已取消";

        return false;

    }

    for (int i = 0; i < count; i++)

    {

        if (!objs || objs[i] == NULL_TAG) continue;

        int ft = 0;

        if (UF_MODL_ask_face_type(objs[i], &ft) == 0) out.push_back(objs[i]);

    }

    if (objs) UF_free(objs);



    if (out.empty())

    {

        err = "没有选中任何面";

        return false;

    }

    return true;

}



// ---------------- 轮廓闭环分组 + 去孔 ----------------

// 抽取面/展开轮廓天生会带上孔的内边界环。排样要的是毛坯外轮廓（孔在落料后才冲），

// 所以这里把展开轮廓串成闭环，判掉"套在别的环里面"的内环。

struct CurveSeg

{

    tag_t tag;

    double p0[3], p1[3];

    std::vector<double> pts;   // 有序采样点 xyz（从 p0 走向 p1）

};



struct LoopRec

{

    std::vector<tag_t> curves;

    std::vector<double> poly2;   // 平面投影后的 x,y

    double area;

    bool closed;

    bool hole;

};



static bool SamePt(const double a[3], const double b[3], double eps)

{

    double d0 = a[0] - b[0], d1 = a[1] - b[1], d2 = a[2] - b[2];

    return (d0 * d0 + d1 * d1 + d2 * d2) <= eps * eps;

}



static bool SampleSeg(tag_t cv, CurveSeg &sg, int ns)

{

    sg.tag = cv;

    sg.pts.clear();

    UF_EVAL_p_t ev = NULL;

    if (UF_EVAL_initialize(cv, &ev) != 0 || !ev) return false;

    double lim[2] = {0, 0};

    if (UF_EVAL_ask_limits(ev, lim) != 0) { UF_EVAL_free(ev); return false; }



    for (int i = 0; i <= ns; i++)

    {

        double t = lim[0] + (lim[1] - lim[0]) * i / ns;

        double p[3] = {0}, d[3] = {0};

        if (UF_EVAL_evaluate(ev, 0, t, p, d) != 0) continue;

        sg.pts.push_back(p[0]); sg.pts.push_back(p[1]); sg.pts.push_back(p[2]);

    }

    UF_EVAL_free(ev);

    if (sg.pts.size() < 6) return false;

    sg.p0[0] = sg.pts[0];               sg.p0[1] = sg.pts[1];               sg.p0[2] = sg.pts[2];

    size_t n = sg.pts.size();

    sg.p1[0] = sg.pts[n - 3];           sg.p1[1] = sg.pts[n - 2];           sg.p1[2] = sg.pts[n - 1];

    return true;

}



// Newell 法向 + 平面内 2D 投影（平面轮廓用）

static void ProjectLoop(const std::vector<double> &xyz, std::vector<double> &out2, double &area)

{

    out2.clear();

    area = 0.0;

    size_t n = xyz.size() / 3;

    if (n < 3) return;



    double nx = 0, ny = 0, nz = 0;

    for (size_t i = 0; i < n; i++)

    {

        size_t j = (i + 1) % n;

        const double *a = &xyz[i * 3];

        const double *b = &xyz[j * 3];

        nx += (a[1] - b[1]) * (a[2] + b[2]);

        ny += (a[2] - b[2]) * (a[0] + b[0]);

        nz += (a[0] - b[0]) * (a[1] + b[1]);

    }

    double ln = sqrt(nx * nx + ny * ny + nz * nz);

    if (ln < 1e-12) return;

    nx /= ln; ny /= ln; nz /= ln;



    // 任意两个与法向不平行的基向量

    double ax = (fabs(nx) < 0.9) ? 1.0 : 0.0;

    double ay = (fabs(nx) < 0.9) ? 0.0 : 1.0;

    double az = 0.0;

    double ux = ay * nz - az * ny;

    double uy = az * nx - ax * nz;

    double uz = ax * ny - ay * nx;

    double ul = sqrt(ux * ux + uy * uy + uz * uz);

    if (ul < 1e-12) return;

    ux /= ul; uy /= ul; uz /= ul;

    double vx = ny * uz - nz * uy;

    double vy = nz * ux - nx * uz;

    double vz = nx * uy - ny * ux;



    double s2 = 0.0;

    for (size_t i = 0; i < n; i++)

    {

        const double *p = &xyz[i * 3];

        double u = p[0] * ux + p[1] * uy + p[2] * uz;

        double v = p[0] * vx + p[1] * vy + p[2] * vz;

        out2.push_back(u); out2.push_back(v);

    }

    for (size_t i = 0; i < n; i++)

    {

        size_t j = (i + 1) % n;

        s2 += out2[i * 2] * out2[j * 2 + 1] - out2[j * 2] * out2[i * 2 + 1];

    }

    area = fabs(s2) * 0.5;

}



static bool PointInPoly(double x, double y, const std::vector<double> &poly2)

{

    size_t n = poly2.size() / 2;

    if (n < 3) return false;

    bool in = false;

    for (size_t i = 0, j = n - 1; i < n; j = i++)

    {

        double xi = poly2[i * 2], yi = poly2[i * 2 + 1];

        double xj = poly2[j * 2], yj = poly2[j * 2 + 1];

        if (((yi > y) != (yj > y)) &&

            (x < (xj - xi) * (y - yi) / (yj - yi + 1e-30) + xi))

            in = !in;

    }

    return in;

}



// NX 可能把发生折叠的展开结果合为一条首尾相同的样条，闭合仍需检查自交。

static bool HasClosedCurveCrossing(tag_t curve)

{

    int count = 0;

    double *xyz = nullptr;

    int rc = UF_MODL_ask_curve_points(curve, 0.02, 0.17453292519943295, 0, &count, &xyz);

    std::vector<double> points;

    if (rc == 0 && count >= 4 && xyz && SamePt(xyz, xyz + 3 * (count - 1), 1e-7))

    {

        for (int i = 0; i < count - 1; ++i)

            if (points.empty() || !SamePt(points.data() + points.size() - 3, xyz + 3 * i, 1e-7))

                points.insert(points.end(), xyz + 3 * i, xyz + 3 * i + 3);

    }

    if (xyz) UF_free(xyz);

    if (points.empty()) return false;

    if (SamePt(points.data(), points.data() + points.size() - 3, 1e-7)) points.resize(points.size() - 3);



    const size_t n = points.size() / 3;

    const auto cross = [](const double *a, const double *b, const double *c)

    {

        return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);

    };

    const auto opposite = [](double a, double b) { return (a < 0 && b > 0) || (a > 0 && b < 0); };

    for (size_t i = 0; i < n; ++i)

    {

        const double *a = &points[3 * i], *b = &points[3 * ((i + 1) % n)];

        for (size_t j = i + 2; j < n; ++j)

        {

            if (i == 0 && j + 1 == n) continue;

            const double *c = &points[3 * j], *d = &points[3 * ((j + 1) % n)];

            if (opposite(cross(a, b, c), cross(a, b, d)) && opposite(cross(c, d, a), cross(c, d, b)))

                return true;

        }

    }

    return false;

}



// 以端点平面图的最外侧面确定轮廓，包括内部接缝接到外环的情况。

static std::vector<tag_t> OuterBoundary(const std::vector<tag_t> &curves)

{

    constexpr int samples = 24;

    constexpr double tolerance = 0.01;

    std::vector<CurveSeg> segments;

    for (tag_t curve : curves)

    {

        CurveSeg segment;

        if (!SampleSeg(curve, segment, samples) || segment.pts.size() != (samples + 1) * 3) continue;

        bool duplicate = false;

        for (const auto &other : segments)

        {

            bool forward = true, reverse = true;

            for (int i = 0; i <= samples && (forward || reverse); ++i)

            {

                forward = forward && SamePt(&segment.pts[3*i], &other.pts[3*i], tolerance);

                reverse = reverse && SamePt(&segment.pts[3*i], &other.pts[3*(samples-i)], tolerance);

            }

            if (forward || reverse) { duplicate = true; break; }

        }

        if (!duplicate) segments.push_back(std::move(segment));

    }

    if (segments.empty()) return {};



    // 用整个轮廓的跨度确定投影轴，所有曲线共享一个投影平面。

    const double *origin = segments.front().p0;

    double direction[3] = {}, normal[3] = {}, longest = 0, widest = 0;

    for (const auto &segment : segments)

        for (size_t i = 0; i < segment.pts.size(); i += 3)

        {

            double d[3] = {segment.pts[i]-origin[0], segment.pts[i+1]-origin[1], segment.pts[i+2]-origin[2]};

            double length = d[0]*d[0] + d[1]*d[1] + d[2]*d[2];

            if (length > longest) { longest = length; std::copy(d, d+3, direction); }

        }

    for (const auto &segment : segments)

        for (size_t i = 0; i < segment.pts.size(); i += 3)

        {

            double x = segment.pts[i]-origin[0], y = segment.pts[i+1]-origin[1], z = segment.pts[i+2]-origin[2];

            double cross[3] = {direction[1]*z-direction[2]*y, direction[2]*x-direction[0]*z, direction[0]*y-direction[1]*x};

            double length = cross[0]*cross[0] + cross[1]*cross[1] + cross[2]*cross[2];

            if (length > widest) { widest = length; std::copy(cross, cross+3, normal); }

        }

    if (widest <= 1e-16) return {};

    int drop = 0;

    for (int k = 1; k < 3; ++k) if (fabs(normal[k]) > fabs(normal[drop])) drop = k;

    const int x = (drop+1)%3, y = (drop+2)%3;



    struct Vertex { std::vector<double> point; std::vector<int> outgoing; };

    std::vector<Vertex> vertices;

    std::vector<int> starts;

    std::vector<double> angles;

    for (const auto &segment : segments)

        for (int reverse = 0; reverse < 2; ++reverse)

        {

            const double *p = reverse ? segment.p1 : segment.p0;

            auto found = std::find_if(vertices.begin(), vertices.end(), [&](const Vertex &v) { return SamePt(p, v.point.data(), tolerance); });

            int vertex = static_cast<int>(found - vertices.begin());

            if (found == vertices.end()) vertices.push_back({std::vector<double>(p, p+3), {}});

            vertices[vertex].outgoing.push_back(static_cast<int>(starts.size()));

            starts.push_back(vertex);

            int next = reverse ? samples-1 : 1;

            angles.push_back(atan2(segment.pts[3*next+y]-p[y], segment.pts[3*next+x]-p[x]));

        }

    for (auto &vertex : vertices)

        std::sort(vertex.outgoing.begin(), vertex.outgoing.end(), [&](int a, int b) { return angles[a] < angles[b]; });

    std::vector<char> visited(starts.size(), 0);

    double bestArea = 0;

    std::vector<tag_t> boundary;

    for (int seed = 0; seed < static_cast<int>(starts.size()); ++seed)

    {

        if (visited[seed]) continue;

        std::vector<int> walk;

        int edge = seed;

        do

        {

            visited[edge] = 1;

            walk.push_back(edge);

            const auto &fan = vertices[starts[edge^1]].outgoing;

            auto twin = std::find(fan.begin(), fan.end(), edge^1);

            edge = twin == fan.begin() ? fan.back() : *(twin-1);

        } while (edge != seed && !visited[edge]);

        if (edge != seed) continue;

        double area = 0;

        std::vector<tag_t> ring;

        for (int half : walk)

        {

            if (std::find(walk.begin(), walk.end(), half^1) != walk.end()) continue; // 开放支线往返抵消

            const auto &s = segments[half/2];

            ring.push_back(s.tag);

            for (int i = 0; i < samples; ++i)

            {

                const double *a = &s.pts[3*i], *b = &s.pts[3*(i+1)];

                area += (half%2 ? -1 : 1) * ((a[x]-origin[x])*(b[y]-origin[y])-(b[x]-origin[x])*(a[y]-origin[y]));

            }

        }

        if (-area > bestArea) { bestArea = -area; boundary.swap(ring); }

    }

    return boundary;

}



// 返回：删掉/消隐的孔轮廓条数；kept 输出保留的环数

static int RemoveHoleLoops(std::vector<tag_t> &curves, int mode, int *kept, char *rep, int repLen)

{

    *kept = 0;

    if (curves.empty()) return 0;



    std::vector<CurveSeg> segs;

    for (size_t i = 0; i < curves.size(); i++)

    {

        CurveSeg s;

        if (SampleSeg(curves[i], s, 8)) segs.push_back(s);

    }

    if (segs.empty()) return 0;



    // 端点容差：按轮廓整体尺寸给，取 1e-3 量级

    double eps = 1e-2;

    std::vector<char> used(segs.size(), 0);

    std::vector<LoopRec> loops;



    for (size_t i = 0; i < segs.size(); i++)

    {

        if (used[i]) continue;

        used[i] = 1;

        LoopRec lp;

        lp.closed = false;

        lp.hole = false;

        lp.area = 0;

        lp.curves.push_back(segs[i].tag);



        std::vector<double> xyz = segs[i].pts;

        double tail[3] = {segs[i].p1[0], segs[i].p1[1], segs[i].p1[2]};

        double head[3] = {segs[i].p0[0], segs[i].p0[1], segs[i].p0[2]};



        bool grown = true;

        while (grown)

        {

            grown = false;

            if (SamePt(tail, head, eps)) { lp.closed = true; break; }

            for (size_t j = 0; j < segs.size(); j++)

            {

                if (used[j]) continue;

                bool fwd = SamePt(tail, segs[j].p0, eps);

                bool rev = SamePt(tail, segs[j].p1, eps);

                if (!fwd && !rev) continue;

                used[j] = 1;

                lp.curves.push_back(segs[j].tag);

                if (fwd)

                {

                    for (size_t k = 1; k < segs[j].pts.size() / 3; k++)

                    {

                        xyz.push_back(segs[j].pts[k * 3]);

                        xyz.push_back(segs[j].pts[k * 3 + 1]);

                        xyz.push_back(segs[j].pts[k * 3 + 2]);

                    }

                    tail[0] = segs[j].p1[0]; tail[1] = segs[j].p1[1]; tail[2] = segs[j].p1[2];

                }

                else

                {

                    for (int k = (int)(segs[j].pts.size() / 3) - 2; k >= 0; k--)

                    {

                        xyz.push_back(segs[j].pts[k * 3]);

                        xyz.push_back(segs[j].pts[k * 3 + 1]);

                        xyz.push_back(segs[j].pts[k * 3 + 2]);

                    }

                    tail[0] = segs[j].p0[0]; tail[1] = segs[j].p0[1]; tail[2] = segs[j].p0[2];

                }

                grown = true;

                break;

            }

        }

        if (SamePt(tail, head, eps)) lp.closed = true;

        ProjectLoop(xyz, lp.poly2, lp.area);

        loops.push_back(lp);

    }



    // 判孔：闭环、且中心落在另一个更大的闭环里面

    int nHole = 0;

    for (size_t i = 0; i < loops.size(); i++)

    {

        if (!loops[i].closed || loops[i].area <= 0 || loops[i].poly2.size() < 6) continue;

        size_t n = loops[i].poly2.size() / 2;

        double cx = 0, cy = 0;

        for (size_t k = 0; k < n; k++) { cx += loops[i].poly2[k * 2]; cy += loops[i].poly2[k * 2 + 1]; }

        cx /= (double)n; cy /= (double)n;



        for (size_t j = 0; j < loops.size(); j++)

        {

            if (i == j || loops[j].poly2.size() < 6) continue;

            if (loops[j].area <= loops[i].area * 1.01) continue;

            if (PointInPoly(cx, cy, loops[j].poly2)) { loops[i].hole = true; break; }

        }

        if (loops[i].hole) nHole++;

    }



    // 执行：孔环按 mode 处理（1=删 2=消隐）

    int n = 0;

    std::vector<tag_t> keep;

    for (size_t i = 0; i < loops.size(); i++)

    {

        if (!loops[i].hole) { keep.insert(keep.end(), loops[i].curves.begin(), loops[i].curves.end()); continue; }

        for (size_t k = 0; k < loops[i].curves.size(); k++)

        {

            tag_t cv = loops[i].curves[k];

            if (mode == 1)

            {

                if (UF_OBJ_delete_object(cv) == 0) n++;

                else if (UF_OBJ_set_blank_status(cv, UF_OBJ_BLANKED) == 0) n++;

            }

            else

            {

                if (UF_OBJ_set_blank_status(cv, UF_OBJ_BLANKED) == 0) n++;

            }

        }

    }

    curves.swap(keep);

    *kept = (int)loops.size() - nHole;

    sprintf_s(rep, (size_t)repLen, "闭环 %d 个，判为孔 %d 个，处理曲线 %d 条，保留环 %d 个",

              (int)loops.size(), nHole, n, *kept);

    return n;

}



// ---------------- 轮廓去关联：复制成独立曲线 ----------------

// 为什么要这一步：

//   一步式展开产出的轮廓曲线是「特征的输出几何」，不是普通曲线。

//   排样外挂会对选中的曲线做 uf5947 平移/复制，动到特征输出对象会把部件内部

//   指针搞坏，之后 NX 保存直接报 580134「试图保存错误的指针，中止保存」。

//   所以这里把轮廓复制一份"哑曲线"来用，原曲线消隐（不删，避免断特征）。

static int MakeDumbCopies(std::vector<tag_t> &curves, int blankOriginals,

                          char *rep, int repLen)

{

    if (curves.empty()) return 0;



    std::vector<tag_t> copies;

    int failed = 0;

    for (size_t i = 0; i < curves.size(); i++)

    {

        double M[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};

        tag_t objs[1] = {curves[i]};

        int n = 1, moveCopy = 2 /*COPY*/, destLayer = 0, trace = 2 /*off*/, status = 0;

        tag_t cp[1] = {NULL_TAG};

        tag_t grp = NULL_TAG;

        uf5947(M, objs, &n, &moveCopy, &destLayer, &trace, cp, &grp, &status);

        if (status == 0 && cp[0] != NULL_TAG) copies.push_back(cp[0]);

        else failed++;

    }

    if (copies.empty())

    {

        sprintf_s(rep, (size_t)repLen, "复制独立曲线失败 %d 条", failed);

        return 0;

    }



    // 诊断：副本条数（UF_TRNS 的 trace=off 复制产生的是独立哑几何，不挂特征）

    LogMsg("unfold: 去关联 原曲线 %d 条 → 独立副本 %d 条（失败 %d）",

           (int)curves.size(), (int)copies.size(), failed);



    if (blankOriginals)

    {

        for (size_t i = 0; i < curves.size(); i++)

            UF_OBJ_set_blank_status(curves[i], UF_OBJ_BLANKED);

    }

    curves.swap(copies);

    sprintf_s(rep, (size_t)repLen, "独立曲线 %d 条（失败 %d）", (int)curves.size(), failed);

    return (int)curves.size();

}



// ---------------- 收掉中间特征：抽取面 / 偏置曲面 / 一步式展开 ----------------

// 为什么要在 NXOpen 里做：

//   UFUN 没有"抑制特征"的接口，只有 UF_MODL_delete_feature（删除不可逆，

//   但骨架片体已经消隐、轮廓已换成独立哑曲线，删除是安全的）。

//   mode=1 走抑制（可恢复，模型树里显示为打过叉的特征），mode=2 直接删除。

//   抑制必须在"所有下游都撤掉"之后 → 顺序：一步式 → 偏置 → 抽取面（从后往前）。

//   注：特征标签通过 UF_OBJ 转 NXOpen 对象，不用 FindObject（后者要按名字查，容易撞名）。

static int HidePipelineFeatures(int extractFeat, int offsetFeat, int onestepFeat,

                                int mode, char *rep, int repLen)

{

    int feats[3] = {onestepFeat, offsetFeat, extractFeat};

    const char *names[3] = {"一步式展开", "偏置曲面", "抽取面"};

    int done = 0;

    char buf[384] = {0};

    size_t used = 0;



    NXOpen::Session *theSession = NXOpen::Session::GetSession();

    NXOpen::Part *workPart = theSession ? theSession->Parts()->Work() : NULL;

    if (!workPart)

    {

        sprintf_s(rep, (size_t)repLen, "无工作部件");

        return 0;

    }

    NXOpen::Features::FeatureCollection *fc = workPart->Features();



    for (int i = 0; i < 3; i++)

    {

        if (feats[i] <= 0) continue;

        char one[128] = {0};

        try

        {

            tag_t t = (tag_t)feats[i];

            NXOpen::TaggedObject *to = NXOpen::NXObjectManager::Get(t);

            if (!to)

            {

                sprintf_s(one, sizeof(one), "%s(空)", names[i]);

            }

            else

            {

                NXOpen::Features::Feature *f = dynamic_cast<NXOpen::Features::Feature *>(to);

                if (!f)

                    sprintf_s(one, sizeof(one), "%s非特征", names[i]);

                else if (mode >= 2)

                {

                    // UFUN 删特征：签名是 (uf_list_p_t cmtags)，要把 tag 装进链表

                    uf_list_p_t lst = NULL;

                    UF_MODL_create_list(&lst);

                    UF_MODL_put_list_item(lst, t);

                    int rc = UF_MODL_delete_feature(lst);

                    UF_MODL_delete_list(&lst);

                    if (rc == 0) sprintf_s(one, sizeof(one), "%s删", names[i]);

                    else sprintf_s(one, sizeof(one), "%s失败(%d)", names[i], rc);

                }

                else

                {

                    f->Suppress();

                    sprintf_s(one, sizeof(one), "%s抑", names[i]);

                }

            }

        }

        catch (const NXOpen::NXException &ex)

        {

            sprintf_s(one, sizeof(one), "%s失败(%d)", names[i], ex.ErrorCode());

        }

        catch (...)

        {

            sprintf_s(one, sizeof(one), "%s异常", names[i]);

        }

        used += (size_t)snprintf(buf + used, sizeof(buf) - used, "%s%s",

                                 used ? " " : "", one);

        if (strstr(one, "抑") || strstr(one, "删")) done++;

    }

    sprintf_s(rep, (size_t)repLen, "%s", buf[0] ? buf : "无特征tag");

    return done;

}



// ---------------- 主流程 ----------------

// 核心：面已经选好了，直接跑 抽面 → 偏置 → 一步式 → 轮廓 → 去孔 → 收尾

// doOffset=false 时跳过偏置（直接抽面 → 一步式），用于已经是中位面/薄片的情况

static std::vector<int> MapConstraintEdges(const std::vector<tag_t> &faces,

    const std::vector<tag_t> &selected, tag_t sheet, double signedOffset)

{

    uf_list_p_t list = NULL;

    if (UF_MODL_ask_body_faces(sheet, &list) != 0 || !list) return {};

    int count = 0;

    UF_MODL_ask_list_count(list, &count);

    std::vector<tag_t> sheetFaces;

    for (int i = 0; i < count; ++i)

    {

        tag_t face = NULL_TAG;

        if (UF_MODL_ask_list_item(list, i, &face) == 0) sheetFaces.push_back(face);

    }

    UF_MODL_delete_list(&list);

    auto candidates = FaceEdges(sheetFaces);

    std::vector<int> mapped;

    const double fractions[] = {0.15, 0.32, 0.5, 0.68, 0.85};

    for (tag_t edge : selected)

    {

        std::vector<tag_t> owners;

        for (tag_t face : faces) if (InVec(FaceEdges({face}), edge)) owners.push_back(face);

        if (owners.empty()) return {};

        UF_EVAL_p_t source = NULL;

        if (UF_EVAL_initialize(edge, &source) != 0 || !source) return {};

        double limits[2] = {}, samples[5][3] = {};

        bool valid = UF_EVAL_ask_limits(source, limits) == 0;

        for (int i = 0; valid && i < 5; ++i)

        {

            double derivative[3] = {};

            valid = UF_EVAL_evaluate(source, 0, limits[0] + fractions[i] * (limits[1] - limits[0]), samples[i], derivative) == 0;

        }

        UF_EVAL_free(source);

        if (!valid) return {};

        std::vector<tag_t> matches;

        for (tag_t face : owners)

        {

            double expected[5][3] = {};

            for (int i = 0; valid && i < 5; ++i)

            {

                double uv[2] = {}, xyz[3] = {}, du[3] = {}, dv[3] = {}, duu[3] = {}, dvv[3] = {}, normal[3] = {}, radii[2] = {};

                if (signedOffset != 0)

                    valid = UF_MODL_ask_face_parm_2(face, samples[i], uv, xyz) == 0 &&

                        UF_MODL_ask_face_props(face, uv, xyz, du, dv, duu, dvv, normal, radii) == 0;

                for (int j = 0; j < 3; ++j) expected[i][j] = samples[i][j] + signedOffset * normal[j];

            }

            if (!valid) return {};

            for (tag_t candidate : candidates)

            {

                if (InVec(matches, candidate)) continue;

                UF_EVAL_p_t evaluator = NULL;

                if (UF_EVAL_initialize(candidate, &evaluator) != 0 || !evaluator) continue;

                // The closest-point evaluator can return a point on the underlying curve

                // outside this trimmed edge. Compare against the edge interval itself.

                double trim[2] = {};

                logical periodic = false;

                bool matchesAll = UF_EVAL_ask_limits(evaluator, trim) == 0;

                UF_EVAL_is_periodic(evaluator, &periodic);

                for (const auto &point : expected)

                {

                    double parameter = 0, closest[3] = {};

                    if (UF_EVAL_evaluate_closest_point(evaluator, point, &parameter, closest) != 0)

                    { matchesAll = false; break; }

                    if (!matchesAll) break;

                    if (periodic)

                    {

                        logical arc = false, ellipse = false;

                        UF_EVAL_is_arc(evaluator, &arc);

                        UF_EVAL_is_ellipse(evaluator, &ellipse);

                        if (arc || ellipse)

                        {

                            const double period = 2 * acos(-1.0);

                            parameter += period * std::round(((trim[0] + trim[1]) * 0.5 - parameter) / period);

                        }

                    }

                    if (parameter < trim[0] - 1e-8 || parameter > trim[1] + 1e-8)

                    { matchesAll = false; break; }

                    double squared = 0;

                    for (int j = 0; j < 3; ++j) squared += (closest[j] - point[j]) * (closest[j] - point[j]);

                    if (squared > 0.03 * 0.03) { matchesAll = false; break; }

                }

                UF_EVAL_free(evaluator);

                if (matchesAll) matches.push_back(candidate);

            }

        }

        if (matches.size() != 1 || std::find(mapped.begin(), mapped.end(), (int)matches[0]) != mapped.end())

        {

            LogMsg("unfold: constraint edge %u mapped to %d candidates", (unsigned)edge, (int)matches.size());

            return {};

        }

        mapped.push_back((int)matches[0]);

        LogMsg("unfold: selected constraint edge %u -> sheet edge %u", (unsigned)edge, (unsigned)matches[0]);

    }

    return mapped;

}



enum class BaseConstraints { SelectedEdges, Automatic, Free };



static int RunUnfoldCore(std::vector<tag_t> faces, bool doOffset,

    const std::vector<tag_t> *selectedEdges = nullptr, BaseConstraints base = BaseConstraints::SelectedEdges)

{

    LoadCfg();

    if (faces.empty())

    {

        LogMsg("unfold: 面列表为空");

        SetStatus("展开轮廓：没有选中面。");

        return 1;

    }

    LogMsg("unfold: faces=%d, offset=%d", (int)faces.size(), doOffset ? 1 : 0);



    StepApi api;

    std::string err;

    if (!OpenStepApi(api, err))

    {

        LogMsg("unfold: %s", err.c_str());

        SetStatus((std::string("展开轮廓：") + err).c_str());

        return 2;

    }



    // 偏置和一步式从自动排样共用同一次相对面测厚结果。

    tag_t parent = NULL_TAG;

    if (UF_MODL_ask_face_body(faces[0], &parent) != 0) parent = NULL_TAG;

    if (parent == NULL_TAG)

    {

        LogMsg("unfold: 选中面没有所属实体");

        SetStatus("展开轮廓：请选实体上的面（片体没有体积，算不出料厚）。");

        CloseStepApi(api);

        return 7;

    }



    for (tag_t face : faces)

    {

        tag_t owner = NULL_TAG;

        if (UF_MODL_ask_face_body(face, &owner) != 0 || owner != parent)

        {

            SetStatus("展开轮廓：请选择同一实体上的面。");

            CloseStepApi(api);

            return 7;

        }

    }

    int modelUnits = UF_PART_METRIC;

    if (UF_PART_ask_units(UF_PART_ask_display_part(), &modelUnits) != 0 || modelUnits != UF_PART_METRIC)

    {

        SetStatus("展开轮廓：请使用毫米单位的工作部件。");

        CloseStepApi(api);

        return 8;

    }

    Plate pl = g_cfg.offsetReverse < 0 ? MeasurePlate(parent) : Plate{};

    double thick = 0;

    try { thick = MeasureSharedThickness(parent); }

    catch (const NXOpen::NXException &ex) { LogMsg("unfold: shared thickness failed: %s", ex.Message()); }

    if (!(thick > 0))

    {

        if (g_cfg.allowDefault)

        {

            thick = g_cfg.defaultThick;

            LogMsg("unfold: 料厚实测失败，按配置兜底 %.3f", thick);

        }

        else

        {

            LogMsg("unfold: 共享相对面测厚未取得有效结果");

            SetStatus("展开轮廓：未测得可验证的内外相对面料厚，请确认所选板件。");

            CloseStepApi(api);

            return 8;

        }

    }

    LogMsg("unfold: 采用料厚 %.4f mm", thick);

    if (selectedEdges && base == BaseConstraints::SelectedEdges && !api.onestepWithEdges)

    {

        SetStatus("展开轮廓：一步式 DLL 缺少指定约束边接口，请更新插件。");

        CloseStepApi(api);

        return 9;

    }



    std::vector<tag_t> b0, b1, b2, d, originalCurves;

    SnapshotBodies(b0);

    SnapshotCurves(originalCurves);



    // ---- ① 抽取面 ----

    // 只选了一个面时按“相切面链”扩展（冲压外表面常是一条相切链）；

    // 选了多个面就严格按所选的那几张来。

    int mode = 1; // 相切区域用于连接各选中面，约束仍仅来自点选的面。

    std::vector<int> ftags;

    for (size_t i = 0; i < faces.size(); i++) ftags.push_back((int)faces[i]);



    char msg[1024] = {0};

    int rc = api.extract((int)parent, ftags.empty() ? NULL : &ftags[0], (int)ftags.size(),

                         mode, 0.5, selectedEdges ? 0 : g_cfg.extractNoHoles, msg, sizeof(msg));

    if (rc != 0)

    {

        LogMsg("unfold: extract rc=%d %s", rc, msg);

        SetStatus((std::string("展开轮廓：抽取面失败 ") + msg).c_str());

        CloseStepApi(api);

        return 3;

    }

    LogMsg("unfold: extract ok %s", msg);



    int extractFeat = 0;

    {

        const char *tk = strstr(msg, "feature tag=");

        if (tk) extractFeat = atoi(tk + 12);

    }



    SnapshotBodies(b1);

    NewInSnapshot(b0, b1, d);

    if (d.empty())

    {

        LogMsg("unfold: extract 没有产生新片体");

        SetStatus("展开轮廓：抽取面没有产生片体，已停止。");

        CloseStepApi(api);

        return 4;

    }

    tag_t sheetExtract = d.back();

    LogMsg("unfold: extract sheet=%d (new bodies=%d)", (int)sheetExtract, (int)d.size());



    // ---- ② 偏置面（半料厚 → 中位面）----

    tag_t sheetOnestep = sheetExtract;

    double dist = 0.0;

    int reverse = 0;

    int offsetFeat = 0;

    if (doOffset && g_cfg.offsetRatio > 1e-6)

    {

        dist = thick * g_cfg.offsetRatio;

        // 方向规则（大哥定的）：偏置方向必须与抽取面的"内外面"相反，即永远朝材料内部。

        // NX 实体面的法向永远指向材料之外 —— 抽外表面时 -法向 向内，

        // 抽内表面（凹腔内侧）时法向指向空腔、-法向 同样向内。

        // 所以一律 reverse=1；不再用质心去猜（深腔件会把方向猜反）。

        if (g_cfg.offsetReverse < 0)

        {

            reverse = AutoReverse(faces[0], pl);

            LogMsg("unfold: 偏置方向按质心猜测 reverse=%d（仅诊断用）", reverse);

        }

        else reverse = g_cfg.offsetReverse;

        LogMsg("unfold: 偏置方向 reverse=%d（%s）", reverse,

               reverse ? "沿面法向反向 = 朝材料内部" : "沿面法向 = 朝材料外部");



        char m2[1024] = {0};

        int rc2 = api.offset((int)sheetExtract, dist, reverse, m2, sizeof(m2));

        if (rc2 != 0)

        {

            LogMsg("unfold: offset rc=%d %s", rc2, m2);

            SetStatus((std::string("展开轮廓：偏置失败 ") + m2).c_str());

            CloseStepApi(api);

            return 5;

        }

        LogMsg("unfold: offset ok dist=%.4f reverse=%d %s", dist, reverse, m2);

        {

            const char *tk2 = strstr(m2, "feature tag=");

            if (tk2) offsetFeat = atoi(tk2 + 12);

        }



        SnapshotBodies(b2);

        NewInSnapshot(b1, b2, d);

        if (!d.empty())

        {

            sheetOnestep = d.back();

            LogMsg("unfold: offset sheet=%d", (int)sheetOnestep);

        }

        else

        {

            LogMsg("unfold: offset 没有产生新片体，退回用抽取片体");

        }

    }



    // ---- ③ 一步式展开 ----

    // objectType=1（面/片体）、surface=1（中位面）、process=0（整体展开）、fixBase 按配置

    // displayFlatten=0：关掉特征自绘的"展平形状"。它和④里我们建的轮廓曲线会叠成两条。

    char m3[1024] = {0};

    int rc3;

    bool fixedBase = false;

    if (selectedEdges && base == BaseConstraints::SelectedEdges)

    {

        auto mapped = MapConstraintEdges(faces, *selectedEdges, sheetOnestep,

            sheetOnestep == sheetExtract ? 0 : (reverse ? -dist : dist));

        if (faces.size() > 1 && sheetOnestep != sheetExtract && mapped.size() != selectedEdges->size())

        {

            // 部分复杂折边在偏置时会重新修剪，必要时用原抽取片体保全全部约束。

            mapped = MapConstraintEdges(faces, *selectedEdges, sheetExtract, 0);

            if (mapped.size() == selectedEdges->size())

            {

                sheetOnestep = sheetExtract;

                dist = 0;

                LogMsg("unfold: offset changed selected edges; using extracted sheet with all %d constraints", (int)mapped.size());

            }

        }

        if (mapped.size() != selectedEdges->size() || mapped.empty())

        {

            SetStatus("展开轮廓：所选面的边线无法完整对应到片体，已撤销本次展开。");

            CloseStepApi(api);

            return 9;

        }

        fixedBase = true;

        rc3 = api.onestepWithEdges((int)sheetOnestep, thick, mapped.data(), (int)mapped.size(), m3, sizeof(m3));

    }

    else

    {

        fixedBase = base != BaseConstraints::Free && g_cfg.fixBase != 0;

        rc3 = api.onestepEx

            ? api.onestepEx((int)sheetOnestep, thick, 0, 1, 1, fixedBase, 0, m3, sizeof(m3))

            : api.onestep((int)sheetOnestep, thick, 0, 1, 1, fixedBase, m3, sizeof(m3));

    }

    if (rc3 != 0)

    {

        LogMsg("unfold: onestep rc=%d %s", rc3, m3);

        SetStatus((std::string("展开轮廓：一步式失败 ") + m3).c_str());

        CloseStepApi(api);

        return 6;

    }

    LogMsg("unfold: onestep ok %s", m3);



    int featTag = 0;

    const char *tk = strstr(m3, "tag=");

    if (tk) featTag = atoi(tk + 4);



    // ---- ④ 显示展开轮廓 + 上线样式 ----

    std::vector<tag_t> c0 = originalCurves, c1, newCurves;

    std::vector<tag_t> bb0;

    SnapshotBodies(bb0);



    // 诊断：提交后已经出现的曲线数（joinOutputCurves 可能已经产出轮廓）

    {

        std::vector<tag_t> tmp;

        SnapshotCurves(tmp);

        NewInSnapshot(c0, tmp, newCurves);

        LogMsg("unfold: 一步式提交后新曲线=%d（profile 前）", (int)newCurves.size());

    }



    int blankNodes = 0;

    if (featTag > 0)

    {

        char m4[1024] = {0};

        int rc4 = api.profileEx ? api.profileEx(featTag, g_cfg.createSheet, m4, sizeof(m4))

                                : api.profile(featTag, m4, sizeof(m4));

        if (rc4 != 0)

            LogMsg("unfold: profile rc=%d %s", rc4, m4);

        else

        {

            LogMsg("unfold: profile ok %s", m4);

            const char *nb = strstr(m4, "blankNodes=");

            if (nb) blankNodes = atoi(nb + 11);

        }

    }



    SnapshotCurves(c1);

    NewInSnapshot(c0, c1, newCurves);

    int styled = 0;

    for (size_t i = 0; i < newCurves.size(); i++)

    {

        UF_OBJ_set_layer(newCurves[i], g_cfg.layer);

        UF_OBJ_set_blank_status(newCurves[i], UF_OBJ_NOT_BLANKED);

        if (g_cfg.color >= 0) UF_OBJ_set_color(newCurves[i], g_cfg.color);

        if (g_cfg.width >= 0) UF_OBJ_set_line_width(newCurves[i], g_cfg.width);

        styled++;

    }

    LogMsg("unfold: outline curves new=%d styled=%d (layer %d color %d width %d)",

           (int)newCurves.size(), styled, g_cfg.layer, g_cfg.color, g_cfg.width);



    // ---- ④b 去孔：只留外轮廓 ----

    // 抽取面/展开轮廓自带孔的内边界环，排样要的是毛坯外轮廓（孔在落料后冲）。

    char holeRep[512] = {0};

    int holeHandled = 0, ringsKept = 0;

    if (selectedEdges)

    {

        const auto outer = OuterBoundary(newCurves);

        if (outer.empty())

        {

            SetStatus("展开轮廓：无法识别闭合外圈，已撤销本次展开。");

            CloseStepApi(api);

            return 10;

        }

        if (std::any_of(outer.begin(), outer.end(), HasClosedCurveCrossing))

        {

            LogMsg("unfold: sampled outline crosses itself; reject and retry");

            SetStatus("展开轮廓：外圈自交，已撤销本次展开。");

            CloseStepApi(api);

            return 10;

        }

        holeHandled = static_cast<int>(newCurves.size() - outer.size());

        ringsKept = 1;

        newCurves = outer;

    }

    else if (g_cfg.noHoles && !newCurves.empty())

    {

        holeHandled = RemoveHoleLoops(newCurves, g_cfg.holeMode, &ringsKept, holeRep, sizeof(holeRep));

        LogMsg("unfold: 去孔 %s", holeRep);

    }



    // ---- ④c 轮廓去关联：换成独立哑曲线 ----

    // 排样外挂要平移/复制这些曲线；动特征输出对象会导致保存报 580134。

    char dumbRep[256] = {0};

    if ((selectedEdges || g_cfg.dumbCurves) && !newCurves.empty())

    {

        const size_t expected = newCurves.size();

        int copied = MakeDumbCopies(newCurves, selectedEdges ? 0 : 1, dumbRep, sizeof(dumbRep));

        if (selectedEdges && copied != expected)

        {

            SetStatus("展开轮廓：外圈复制不完整，已撤销本次展开。");

            CloseStepApi(api);

            return 10;

        }

        LogMsg("unfold: 去关联 %s", dumbRep);

    }



    // 副本重新套一遍样式（复制后属性可能没继承）

    for (size_t i = 0; i < newCurves.size(); i++)

    {

        UF_OBJ_set_layer(newCurves[i], g_cfg.layer);

        UF_OBJ_set_blank_status(newCurves[i], UF_OBJ_NOT_BLANKED);

        if (g_cfg.color >= 0) UF_OBJ_set_color(newCurves[i], g_cfg.color);

        if (g_cfg.width >= 0) UF_OBJ_set_line_width(newCurves[i], g_cfg.width);

    }



    // ---- ⑤ 中间片体收尾 ----

    // 展平片体 = ShowProfile 之后新出现的实体；其余（抽取片体、偏置片体）按配置消隐/删除

    std::vector<tag_t> bb1, newBodies;

    SnapshotBodies(bb1);

    NewInSnapshot(bb0, bb1, newBodies);

    tag_t flatBody = newBodies.empty() ? NULL_TAG : newBodies.back();



    int hidden = 0;

    char sheetState[64] = {0};

    tag_t temp[2] = {sheetExtract, sheetOnestep};

    for (int i = 0; i < 2; i++)

    {

        tag_t b = temp[i];

        if (b == NULL_TAG || b == flatBody) continue;

        if (i == 1 && temp[1] == temp[0]) continue;

        // 只消隐、不删除：抽取片体/偏置片体是后续特征的父级，

        // 删掉会把偏移和一步式特征一起打断。要清理请手动删特征树。

        if (g_cfg.hideTemp >= 1)

        {

            if (UF_OBJ_set_blank_status(b, UF_OBJ_BLANKED) == 0) hidden++;

        }

    }

    LogMsg("unfold: temp sheets handled=%d mode=%d flat=%d", hidden, g_cfg.hideTemp, (int)flatBody);



    snprintf(sheetState, sizeof(sheetState), "片体%s", g_cfg.hideTemp >= 2 ? "已删除" : (hidden > 0 ? "已消隐" : "保留"));



    // ---- ⑥ 收掉三个中间特征 ----

    // 大哥要的是"只留原始零件 + 轮廓线"：抽取面 / 偏置曲面 / 一步式展开 这三步

    // 做完就没用了，留着只会把模型树撑乱、还会拖慢后续装配。

    // 特征本身删掉后轮廓线还在（⑤ 已换成独立哑曲线），所以可以放心整个抑制掉。

    char featRep[384] = {0};

    if (selectedEdges || g_cfg.hideFeatures >= 1)

    {

        int nSuppressed = HidePipelineFeatures(extractFeat, offsetFeat, featTag,

                                               selectedEdges ? 2 : g_cfg.hideFeatures, featRep, sizeof(featRep));

        LogMsg("unfold: 特征处理 抑制/删除 %d 个 %s", nSuppressed, featRep);

    }

    else

    {

        snprintf(featRep, sizeof(featRep), "保留");

    }



    UF_MODL_update();

    if (selectedEdges)

    {

        std::vector<tag_t> current, generated;

        SnapshotCurves(current);

        NewInSnapshot(originalCurves, current, generated);

        for (tag_t curve : generated)

            if (!InVec(newCurves, curve)) UF_OBJ_delete_object(curve);

        UF_MODL_update();

        SnapshotCurves(current);

        NewInSnapshot(originalCurves, current, generated);

        std::vector<tag_t> bodies;

        SnapshotBodies(current);

        NewInSnapshot(b0, current, bodies);

        if (!bodies.empty() || generated.size() != newCurves.size() ||

            std::any_of(generated.begin(), generated.end(), [&](tag_t curve) { return !InVec(newCurves, curve); }))

        {

            LogMsg("unfold: cleanup check curves=%d expected=%d bodies=%d", (int)generated.size(), (int)newCurves.size(), (int)bodies.size());

            SetStatus("展开轮廓：清理中间对象失败，已撤销本次展开。");

            CloseStepApi(api);

            return 10;

        }

    }

    UF_DISP_regenerate_display();

    UF_VIEW_fit_view(NULL_TAG, 1.0);   // NULL_TAG = 工作视图，fraction 1.0 = 撑满



    char status[900];

    sprintf_s(status, sizeof(status),

              "展开轮廓完成 —— 实测料厚 %.3f，偏置 %.3f（%s，半料厚），轮廓 %d 段/%d 环，孔 %d 条已处理，基准边%s，中间%s，特征%s",

              thick, dist, reverse ? "朝材料内" : "朝材料外", (int)newCurves.size(), ringsKept,

              holeHandled,

              fixedBase ? "已固定" : "未固定",

              sheetState, featRep);

    LogMsg("unfold: done: %s", status);

    SetStatus(status);



    CloseStepApi(api);

    return 0;

}



static int RunWithConstraintEdges(const std::vector<tag_t> &faces, const std::vector<tag_t> &edges,

    bool doOffset, bool allowFallback)

{

    auto allowed = FaceEdges(faces);

    if (edges.empty() || std::any_of(edges.begin(), edges.end(), [&](tag_t edge) { return !InVec(allowed, edge); }))

    {

        SetStatus("展开轮廓：约束边必须在本次选中的面上。");

        return 9;

    }

    auto session = NXOpen::Session::GetSession();

    const char *name = "Unfold outline";

    auto mark = session->SetUndoMark(NXOpen::Session::MarkVisibilityVisible, name);

    auto attempt = [&](bool offset, BaseConstraints base)

    {

        int rc = 10;

        try { rc = RunUnfoldCore(faces, offset, &edges, base); }

        catch (const NXOpen::NXException &ex) { LogMsg("unfold: %s", ex.Message()); }

        if (rc != 0) session->UndoToMark(mark, name);

        return rc;

    };

    int rc = attempt(doOffset, BaseConstraints::SelectedEdges);

    if (allowFallback)

    {

        if (rc == 6 || rc == 9 || rc == 10)

        {

            LogMsg("unfold: all face edges failed (%d); retry with automatic base", rc);

            rc = attempt(doOffset, BaseConstraints::Automatic);

            if (g_cfg.fixBase && (rc == 6 || rc == 10))

            {

                LogMsg("unfold: automatic base failed (%d); retry without fixed edges", rc);

                rc = attempt(doOffset, BaseConstraints::Free);

            }

        }

        if (doOffset && (rc == 5 || rc == 6 || rc == 10))

        {

            LogMsg("unfold: offset workflow failed (%d); retry with extracted surface", rc);

            rc = attempt(false, BaseConstraints::Free);

        }

    }

    if (rc != 0) session->DeleteUndoMark(mark, name);

    return rc;

}



// 菜单入口仅选面。只用原始所选面上的边，自动扩展的相切面不增加约束。

static int RunPipeline(bool doOffset)

{

    std::vector<tag_t> faces;

    std::string err;

    if (!PickFaces(faces, err))

    {

        LogMsg("unfold: pick failed: %s", err.c_str());

        SetStatus((std::string("展开轮廓：") + err).c_str());

        return 1;

    }

    return RunWithConstraintEdges(faces, FaceEdges(faces), doOffset, true);

}



extern "C" __declspec(dllexport) int RunUnfoldFacesWithEdges(const int *faceTags, int faceCount,

    const int *edgeTags, int edgeCount, int doOffset)

{

    if (!faceTags || faceCount < 1 || edgeCount < 0 || (edgeCount > 0 && !edgeTags)) return 9;

    if (UF_initialize() != 0) return 10;

    std::vector<tag_t> faces(faceTags, faceTags + faceCount);

    auto edges = edgeCount == 0 ? FaceEdges(faces) : std::vector<tag_t>(edgeTags, edgeTags + edgeCount);

    int rc = RunWithConstraintEdges(faces, edges, doOffset != 0, edgeCount == 0);

    UF_terminate();

    return rc;

}



// 供桥/热验证调用的导出：直接给定面 tag 跑全流程（不弹窗）

// faceTags 用 int 数组传，避免外部进程拼 tag_t

extern "C" __declspec(dllexport) int RunUnfoldFaces(

    int *faceTags, int faceCount, int doOffset, char *msg, int msgLen)

{

    std::vector<tag_t> faces;

    for (int i = 0; i < faceCount; i++)

        if (faceTags && faceTags[i] != 0) faces.push_back((tag_t)faceTags[i]);



    int rc = RunUnfoldCore(faces, doOffset != 0);

    if (msg && msgLen > 0)

        sprintf_s(msg, (size_t)msgLen, "RunUnfoldFaces rc=%d faces=%d", rc, (int)faces.size());

    return rc;

}



// ---------------- 回调 ----------------

static UF_MB_cb_status_t UnfoldStdCb(UF_MB_widget_t widget, UF_MB_data_t data,

                                     UF_MB_activated_button_p_t callbacks)

{

    if (UF_initialize() != 0)

    {

        LogMsg("unfold: UF_initialize failed before selection");

        return UF_MB_CB_CONTINUE;

    }

    RunPipeline(true);

    UF_terminate();

    return UF_MB_CB_CONTINUE;

}



static UF_MB_cb_status_t UnfoldRawCb(UF_MB_widget_t widget, UF_MB_data_t data,

                                     UF_MB_activated_button_p_t callbacks)

{

    if (UF_initialize() != 0)

    {

        LogMsg("unfold: UF_initialize failed before selection");

        return UF_MB_CB_CONTINUE;

    }

    RunPipeline(false);

    UF_terminate();

    return UF_MB_CB_CONTINUE;

}



// ---------------- 注册 ----------------

static UF_MB_action_t g_actions[] = {

    {"NX_UNFOLD_STD", UnfoldStdCb, NULL},

    {"NX_UNFOLD_RAW", UnfoldRawCb, NULL},

    {NULL, NULL, NULL}};



extern "C" __declspec(dllexport) void ufsta(char *param, int *retcod, int param_len)

{

    *retcod = 0;

    int rc = UF_MB_add_actions(g_actions);

    LogMsg("ufsta: UF_MB_add_actions rc=%d (2 actions) BUILD=%s", rc, __DATE__ " " __TIME__);

}



BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID lpReserved)

{

    return TRUE;

}


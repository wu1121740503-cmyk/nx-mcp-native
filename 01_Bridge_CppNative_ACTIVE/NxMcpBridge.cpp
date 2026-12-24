// NX MCP Bridge · 原生 C++ 插件（NX 2512）
// 为什么是 C++：NX 的 startup 加载器只认原生导出 ufsta（托管 DLL 报 "Cannot find method ufsta in image"）。
// 设计：ufsta 在 NX 的 UI 线程被调用 → 建隐藏窗口 + SetTimer；
//       后台不建线程做 NXOpen 调用（NXOpen/UF 都不能跨线程），而是用定时器在 UI 线程空闲时逐条取命令执行，
//       所以界面不卡、模型一块块长出来看得见。
// 协议：文件队列（%LOCALAPPDATA%\nx-mcp\queue）。cmd-<id>.txt 每行 key=value；执行后写 res-<id>.txt。

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "NxPaths.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <algorithm>
#include <map>

#include <uf.h>
#include <uf_modl.h>
#include <uf_modl_sweep.h>
#include <uf_modl_isets.h>
#include <uf_modl_datum_features.h>
#include <uf_curve.h>
#include <uf_csys.h>
#include <uf_modl_sweep.h>
#include <uf_part.h>
#include <uf_obj.h>
#include <uf_modl_blends.h>
#include <uf_modl_freeform.h>
#include <uf_trns.h>
#include <uf_view.h>
#include <uf_disp.h>
#include <uf_trns.h>
#include <uf_view_ugopenint.h>
#include <uf_retiring.h>
#include <math.h>

// NXOpen（一步式可成型性分析）：静态链接到 startup DLL 会让 ufsta 后的定时器失效，
// 故默认关闭，改用 NxStep.dll 动态加载（见 DoOnestep）。
// #define USE_NXOPEN_DIRECT 1
#if defined(USE_NXOPEN_DIRECT)
#include <NXOpen/NXVariant.hxx>
#include <NXOpen/Features_Feature.hxx>
#include <NXOpen/Session.hxx>
#include <NXOpen/Part.hxx>
#include <NXOpen/PartCollection.hxx>
#include <NXOpen/Body.hxx>
#include <NXOpen/NXObjectManager.hxx>
#include <NXOpen/NXException.hxx>
#include <NXOpen/BodyDes_OnestepUnformBuilder.hxx>
#include <NXOpen/BodyDes_OnestepUnformCollection.hxx>
#endif


// 每次调用后自动 FreeLibrary，保证 NxStep.dll 可被覆盖（编译后无需重启 NX）
struct DllGuard
{
    HMODULE h;
    explicit DllGuard(HMODULE x) : h(x) {}
    ~DllGuard() { if (h) FreeLibrary(h); }
};

static char g_queue[MAX_PATH] = {0};
static char g_log[MAX_PATH] = {0};
static HWND g_wnd = NULL;
static volatile LONG g_busy = 0;
static void FitView();

static void LogMsg(const char *fmt, ...)
{
    if (!g_log[0]) return;
    char buf[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf_s(buf, sizeof(buf), _TRUNCATE, fmt, ap);
    va_end(ap);
    FILE *f = NULL;
    if (fopen_s(&f, g_log, "ab") == 0 && f)
    {
        fwrite(buf, 1, strlen(buf), f);
        fwrite("\n", 1, 1, f);
        fclose(f);
    }
}

static void EnsurePaths()
{
    if (g_queue[0]) return;
    char base[MAX_PATH] = {0};
    DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", base, MAX_PATH);
    if (n == 0) strcpy_s(base, MAX_PATH, "C:\\Users\\Public");
    sprintf_s(g_queue, MAX_PATH, "%s\\nx-mcp\\queue", base);
    sprintf_s(g_log, MAX_PATH, "%s\\nx-mcp\\bridge-native.log", base);
    CreateDirectoryA(g_queue, NULL);
}

static void GetKV(const std::string &body, const char *key, char *out, size_t outLen, const char *def)
{
    std::string k = std::string(key) + "=";
    size_t p = body.find(k);
    if (p == std::string::npos) { strcpy_s(out, outLen, def); return; }
    size_t s = p + k.size();
    size_t e = body.find_first_of("\r\n", s);
    std::string v = body.substr(s, e == std::string::npos ? std::string::npos : e - s);
    strcpy_s(out, outLen, v.c_str());
}

static void WriteRes(const char *id, bool ok, const char *payload)
{
    char path[MAX_PATH];
    sprintf_s(path, MAX_PATH, "%s\\res-%s.txt", g_queue, id);
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "ok=%d\n%s", ok ? 1 : 0, payload ? payload : "");
    fclose(f);
}

// ---------------- 操作 ----------------

static void DoBlock(const std::string &body, const char *id)
{
    char sx[64], sy[64], sz[64], sl[64], sw[64], sh[64], sname[128];
    GetKV(body, "x", sx, sizeof(sx), "0");
    GetKV(body, "y", sy, sizeof(sy), "0");
    GetKV(body, "z", sz, sizeof(sz), "0");
    GetKV(body, "l", sl, sizeof(sl), "100");
    GetKV(body, "w", sw, sizeof(sw), "100");
    GetKV(body, "h", sh, sizeof(sh), "100");
    GetKV(body, "name", sname, sizeof(sname), "");

    double corner[3] = { atof(sx), atof(sy), atof(sz) };
    tag_t feature = NULL_TAG;
    char *edges[3] = { sl, sw, sh };
    int rc = UF_MODL_create_block1(UF_NULLSIGN, corner, edges, &feature);
    if (rc != 0)
    {
        char err[256];
        sprintf_s(err, 256, "err=UF_MODL_create_block1 rc=%d\n", rc);
        WriteRes(id, false, err);
        return;
    }
    if (sname[0])
    {
        UF_OBJ_set_name(feature, sname);
    }
    UF_MODL_update();
    FitView();

    char payload[512];
    sprintf_s(payload, 512, "feature=%s\ntag=%d\n", sname[0] ? sname : "block", (int)feature);
    WriteRes(id, true, payload);
    LogMsg("block %s at %s,%s,%s size %sx%sx%s", sname, sx, sy, sz, sl, sw, sh);
}

static void DoCyl(const std::string &body, const char *id)
{
    char sx[64], sy[64], sz[64], sd[64], sl[64], sdia[64], sname[128];
    char dx[64], dy[64], dz[64];
    GetKV(body, "x", sx, sizeof(sx), "0");
    GetKV(body, "y", sy, sizeof(sy), "0");
    GetKV(body, "z", sz, sizeof(sz), "0");
    GetKV(body, "dx", dx, sizeof(dx), "0");
    GetKV(body, "dy", dy, sizeof(dy), "0");
    GetKV(body, "dz", dz, sizeof(dz), "1");
    GetKV(body, "dia", sdia, sizeof(sdia), "20");
    GetKV(body, "len", sl, sizeof(sl), "100");
    GetKV(body, "name", sname, sizeof(sname), "");

    double origin[3] = { atof(sx), atof(sy), atof(sz) };
    double dir[3] = { atof(dx), atof(dy), atof(dz) };
    double norm = sqrt(dir[0]*dir[0] + dir[1]*dir[1] + dir[2]*dir[2]);
    if (norm < 1e-9) { dir[0] = 0; dir[1] = 0; dir[2] = 1; }
    else { dir[0] /= norm; dir[1] /= norm; dir[2] /= norm; }

    tag_t feature = NULL_TAG;
    int rc = UF_MODL_create_cyl1(UF_NULLSIGN, origin, sl, sdia, dir, &feature);
    if (rc != 0)
    {
        char err[256];
        sprintf_s(err, 256, "err=UF_MODL_create_cyl1 rc=%d\n", rc);
        WriteRes(id, false, err);
        return;
    }
    if (sname[0]) UF_OBJ_set_name(feature, sname);
    UF_MODL_update();
    FitView();
    char payload[512];
    sprintf_s(payload, 512, "feature=%s\ntag=%d\n", sname[0] ? sname : "cyl", (int)feature);
    WriteRes(id, true, payload);
    LogMsg("cyl %s origin %s,%s,%s dia %s len %s", sname, sx, sy, sz, sdia, sl);
}

static void DoRing(const std::string &body, const char *id)
{
    char sx[64], sy[64], sz[64], sdia[64], sinner[64], sw[64], sname[128], sdx[64], sdy[64], sdz[64];
    GetKV(body, "x", sx, sizeof(sx), "0");
    GetKV(body, "y", sy, sizeof(sy), "0");
    GetKV(body, "z", sz, sizeof(sz), "0");
    GetKV(body, "dx", sdx, sizeof(sdx), "0");
    GetKV(body, "dy", sdy, sizeof(sdy), "0");
    GetKV(body, "dz", sdz, sizeof(sdz), "1");
    GetKV(body, "dia", sdia, sizeof(sdia), "100");
    GetKV(body, "inner", sinner, sizeof(sinner), "80");
    GetKV(body, "w", sw, sizeof(sw), "20");
    GetKV(body, "name", sname, sizeof(sname), "ring");

    double axis[3] = { atof(sdx), atof(sdy), atof(sdz) };
    double n = sqrt(axis[0]*axis[0] + axis[1]*axis[1] + axis[2]*axis[2]);
    if (n < 1e-9) { axis[0]=0; axis[1]=0; axis[2]=1; } else { axis[0]/=n; axis[1]/=n; axis[2]/=n; }
    double width = atof(sw);
    double o[3] = { atof(sx), atof(sy), atof(sz) };
    double i0[3] = { o[0] - axis[0]*width, o[1] - axis[1]*width, o[2] - axis[2]*width };

    tag_t outer = NULL_TAG, inner = NULL_TAG, feat = NULL_TAG;
    int nRes = 0;
    tag_t *resBodies = NULL;
    tag_t resBodiesTag = NULL_TAG;
    char swid[64]; sprintf_s(swid, 64, "%g", width);
    char swid3[64]; sprintf_s(swid3, 64, "%g", width * 3.0);
    int rc1 = UF_MODL_create_cyl1(UF_NULLSIGN, o, swid, sdia, axis, &outer);
    int rc2 = UF_MODL_create_cyl1(UF_NULLSIGN, i0, swid3, sinner, axis, &inner);
    if (rc1 != 0 || rc2 != 0) { char e[256]; sprintf_s(e, 256, "err=ring create rc=%d/%d\n", rc1, rc2); WriteRes(id, false, e); return; }
    // create_cyl1 返回的是特征，布尔减要实体
    tag_t outerBody = NULL_TAG, innerBody = NULL_TAG;
    UF_MODL_ask_feat_body(outer, &outerBody);
    UF_MODL_ask_feat_body(inner, &innerBody);
    if (outerBody == NULL_TAG || innerBody == NULL_TAG) { WriteRes(id, false, "err=ring: 取实体失败\n"); return; }
    int rc3 = UF_MODL_subtract_bodies(outerBody, innerBody, &nRes, &resBodies);
    if (resBodies && nRes > 0) resBodiesTag = resBodies[0];
    if (resBodies) UF_free(resBodies);
    if (rc3 != 0 || nRes < 1) { char e[256]; sprintf_s(e, 256, "err=subtract rc=%d n=%d\n", rc3, nRes); WriteRes(id, false, e); return; }
    feat = resBodiesTag;
    if (sname[0]) UF_OBJ_set_name(feat, sname);
    UF_MODL_update();
    FitView();
    char payload[256]; sprintf_s(payload, 256, "feature=%s\ntag=%d\n", sname, (int)feat);
    WriteRes(id, true, payload);
    LogMsg("ring %s dia %s inner %s w %s", sname, sdia, sinner, sw);
}
static void DoSave(const char *id)
{
    int rc = UF_PART_save();
    char payload[128];
    sprintf_s(payload, 128, "rc=%d\n", rc);
    WriteRes(id, rc == 0, payload);
}

static void FitView()
{
    // 等价于界面上的 Ctrl+F：让模型保持在适合窗口
    UF_VIEW_fit_view(NULL_TAG, 0.85);
    UF_DISP_regenerate_display();
}

static void DoFit(const char *id)
{
    FitView();
    WriteRes(id, true, "fitted=1\n");
}

static void DoStatus(const char *id)
{
    char partName[512] = {0};
    tag_t part = UF_PART_ask_display_part();
    if (part != NULL_TAG) UF_PART_ask_part_name(part, partName);
    char payload[700];
    sprintf_s(payload, 700, "connected=1\nbridge=cpp_native\ncomponents=%d\npart=%s\n",
              (int)(part != NULL_TAG), partName);
    WriteRes(id, true, payload);
}

// 按名字找特征（用于删除 / 倒圆）
static tag_t FindFeature(const char *name)
{
    tag_t part = UF_PART_ask_display_part();
    if (part == NULL_TAG || !name || !name[0]) return NULL_TAG;
    // 先找特征
    tag_t obj = NULL_TAG;
    char nm[256];
    while (UF_OBJ_cycle_objs_in_part(part, UF_feature_type, &obj) == 0 && obj != NULL_TAG)
    {
        nm[0] = 0;
        UF_OBJ_ask_name(obj, nm);
        if (nm[0] && _stricmp(nm, name) == 0) return obj;
    }
    // 再找命名对象（曲线/实体等，UF_OBJ_set_name 也能命名）
    obj = NULL_TAG;
    int types[] = { UF_line_type, UF_circle_type, UF_conic_type, UF_spline_type, UF_solid_type };
    for (int ti = 0; ti < 5; ti++)
    {
        obj = NULL_TAG;
        while (UF_OBJ_cycle_objs_in_part(part, types[ti], &obj) == 0 && obj != NULL_TAG)
        {
            nm[0] = 0;
            UF_OBJ_ask_name(obj, nm);
            if (nm[0] && _stricmp(nm, name) == 0) return obj;
        }
    }
    return NULL_TAG;
}

// 删除一个特征（按名字）—— 在原模型上改的时候用
static void DoDel(const std::string &body, const char *id)
{
    char sname[128];
    GetKV(body, "name", sname, sizeof(sname), "");
    tag_t feat = FindFeature(sname);
    if (feat == NULL_TAG) { char e[256]; sprintf_s(e, 256, "err=找不到特征: %s\n", sname); WriteRes(id, false, e); return; }
    int rc = UF_OBJ_delete_object(feat);
    if (rc != 0) { char e[256]; sprintf_s(e, 256, "err=delete rc=%d\n", rc); WriteRes(id, false, e); return; }
    UF_MODL_update();
    FitView();
    WriteRes(id, true, "deleted=1\n");
    LogMsg("del %s", sname);
}

// 对某个实体的所有边倒圆（等效界面「边倒圆」全选）
static void DoBlend(const std::string &body, const char *id)
{
    char sname[128], sr[64];
    GetKV(body, "name", sname, sizeof(sname), "");
    GetKV(body, "r", sr, sizeof(sr), "5");
    tag_t feat = FindFeature(sname);
    if (feat == NULL_TAG) { char e[256]; sprintf_s(e, 256, "err=找不到特征: %s\n", sname); WriteRes(id, false, e); return; }
    tag_t bd = NULL_TAG;
    UF_MODL_ask_feat_body(feat, &bd);
    if (bd == NULL_TAG) { WriteRes(id, false, "err=取实体失败\n"); return; }
    uf_list_p_t edges = NULL;
    if (UF_MODL_ask_body_edges(bd, &edges) != 0 || edges == NULL) { WriteRes(id, false, "err=取边失败\n"); return; }
    tag_t blendFeat = NULL_TAG;
    int rc = UF_MODL_create_blend(sr, edges, 0, 0, 0, 0.0, &blendFeat);
    UF_MODL_delete_list(&edges);
    if (rc != 0) { char e[256]; sprintf_s(e, 256, "err=blend rc=%d\n", rc); WriteRes(id, false, e); return; }
    UF_MODL_update();
    FitView();
    WriteRes(id, true, "blend=1\n");
    LogMsg("blend %s r=%s", sname, sr);
}

// 打开已有部件（不重启 NX）
static void DoOpen(const std::string &body, const char *id)
{
    char path[512];
    GetKV(body, "path", path, sizeof(path), "");
    tag_t part = NULL_TAG;
    UF_PART_load_status_t st;
    memset(&st, 0, sizeof(st));
    int rc = UF_PART_open(path, &part, &st);
    UF_PART_free_load_status(&st);
    if (rc != 0 || part == NULL_TAG) { char e[512]; sprintf_s(e, 512, "err=open rc=%d path=%s\n", rc, path); WriteRes(id, false, e); return; }
    FitView();
    char payload[600]; sprintf_s(payload, 600, "opened=%s\n", path);
    WriteRes(id, true, payload);
    LogMsg("open %s", path);
}

// 新建部件（拷模板 + 打开），同样不重启 NX
static void DoNewPart(const std::string &body, const char *id)
{
    char path[512];
    GetKV(body, "path", path, sizeof(path), "");
    const auto tpl = NxInstallFile("UGII\\templates\\model-plain-1-mm-template.prt");
    // 防事故：目标文件已存在时拒绝覆盖（否则会把 NX 里打开的部件从磁盘上抹掉）
    if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES)
    {
        char e[512];
        sprintf_s(e, 512, "err=file already exists, use open instead: %s\n", path);
        WriteRes(id, false, e);
        return;
    }
    if (!CopyFileA(tpl.c_str(), path, FALSE)) { char e[512]; sprintf_s(e, 512, "err=copy template failed %lu\n", GetLastError()); WriteRes(id, false, e); return; }
    SetFileAttributesA(path, FILE_ATTRIBUTE_NORMAL);
    DoOpen(body, id);
}

// 把多个实体合并成一个（焊缝倒圆前必须先合并）—— name 用逗号分隔的特征名列表
static void DoUnite(const std::string &body, const char *id)
{
    char snames[1024];
    GetKV(body, "names", snames, sizeof(snames), "");
    if (!snames[0]) { WriteRes(id, false, "err=names 为空\n"); return; }

    std::vector<tag_t> bodies;
    char buf[1024];
    strcpy_s(buf, sizeof(buf), snames);
    char *ctx = NULL;
    char *tok = strtok_s(buf, ",;", &ctx);
    int missing = 0;
    while (tok)
    {
        while (*tok == ' ') tok++;
        tag_t feat = FindFeature(tok);
        tag_t bd = NULL_TAG;
        if (feat != NULL_TAG) UF_MODL_ask_feat_body(feat, &bd);
        if (bd != NULL_TAG) bodies.push_back(bd); else missing++;
        tok = strtok_s(NULL, ",;", &ctx);
    }
    if (bodies.size() < 2) { char e[256]; sprintf_s(e, 256, "err=可合并实体不足（%d 个，缺失 %d）\n", (int)bodies.size(), missing); WriteRes(id, false, e); return; }

    tag_t target = bodies[0];
    int done = 0, failed = 0;
    for (size_t i = 1; i < bodies.size(); i++)
    {
        if (UF_MODL_unite_bodies(target, bodies[i]) == 0) done++;
        else failed++;
    }
    UF_MODL_update();
    FitView();
    char payload[256];
    sprintf_s(payload, 256, "united=%d\nfailed=%d\nmissing=%d\n", done, failed, missing);
    WriteRes(id, true, payload);
    LogMsg("unite done=%d failed=%d", done, failed);
}

static tag_t FindBodyByName(const char *name);

// 布尔减：target 减去 tools（刀口孔/让位孔/安装孔/卸料腔）
static void DoSubtract(const std::string &body, const char *id)
{
    char st[256], stools[1024];
    GetKV(body, "target", st, sizeof(st), "");
    GetKV(body, "tools", stools, sizeof(stools), "");
    if (!st[0] || !stools[0]) { WriteRes(id, false, "err=需要 target 和 tools\n"); return; }

    tag_t tgt = FindBodyByName(st);
    if (tgt == NULL_TAG) { char e[256]; sprintf_s(e, 256, "err=找不到 target: %s\n", st); WriteRes(id, false, e); return; }

    int done = 0, failed = 0, missing = 0;
    char buf[1024];
    strcpy_s(buf, sizeof(buf), stools);
    char *ctx = NULL;
    char *tok = strtok_s(buf, ",;", &ctx);
    while (tok)
    {
        while (*tok == ' ') tok++;
        tag_t tb = FindBodyByName(tok);
        if (tb == NULL_TAG) { missing++; }
        else
        {
            int nr = 0;
            tag_t *res = NULL;
            if (UF_MODL_subtract_bodies(tgt, tb, &nr, &res) == 0)
            {
                done++;
                if (res) UF_free(res);
            }
            else failed++;
        }
        tok = strtok_s(NULL, ",;", &ctx);
    }
    UF_MODL_update();
    FitView();
    char payload[256];
    sprintf_s(payload, 256, "subtracted=%d\nfailed=%d\nmissing=%d\ntarget=%d\n",
              done, failed, missing, (int)tgt);
    LogMsg("subtract target=%d done=%d failed=%d", (int)tgt, done, failed);
    WriteRes(id, true, payload);
}

// 列出部件内全部实体/片体（tag|类型|面数）
static void DoBodies(const std::string &body, const char *id)
{
    (void)body;
    tag_t part = UF_PART_ask_display_part();
    if (part == NULL_TAG) { WriteRes(id, false, "err=没有部件\n"); return; }

    std::string out;
    int n = 0;
    tag_t obj = NULL_TAG;
    while (UF_OBJ_cycle_objs_in_part(part, UF_solid_type, &obj) == 0 && obj != NULL_TAG)
    {
        int bt = 0;
        UF_MODL_ask_body_type(obj, &bt);
        int nf = 0;
        uf_list_p_t fl = NULL;
        if (UF_MODL_ask_body_faces(obj, &fl) == 0 && fl)
        {
            UF_MODL_ask_list_count(fl, &nf);
            UF_MODL_delete_list(&fl);
        }
        if (nf <= 0) continue;   // 跳过 NX 里大量残留的空片体
        char line[192];
        sprintf_s(line, 192, "%d|%s|faces=%d\n", (int)obj,
                  (bt == UF_MODL_SOLID_BODY ? "solid" : "sheet"), nf);
        out += line;
        n++;
    }
    size_t sz = 64 + out.size();
    char *payload = (char *)malloc(sz);
    if (!payload) { WriteRes(id, false, "err=内存不足\n"); return; }
    sprintf_s(payload, sz, "count=%d\n%s", n, out.c_str());
    WriteRes(id, true, payload);
    free(payload);
}

// 单个体信息：包络六值/尺寸/体积/面积/面数/钢重估算
static void DoBodyInfo(const std::string &body, const char *id)
{
    char sbody[256];
    GetKV(body, "body", sbody, sizeof(sbody), "");
    tag_t bd = FindBodyByName(sbody);
    if (bd == NULL_TAG) { WriteRes(id, false, "err=找不到实体\n"); return; }

    double bbox[6] = {0,0,0,0,0,0};
    UF_MODL_ask_bounding_box(bd, bbox);

    double mp[47] = {0}, stt[13] = {0}, acc[11] = {0};
    tag_t objs[1] = { bd };
    UF_MODL_ask_mass_props_3d(objs, 1, 1, 3, 0.0, 1, acc, mp, stt);
    double vol = mp[1], area = mp[2];

    int nf = 0;
    uf_list_p_t fl = NULL;
    if (UF_MODL_ask_body_faces(bd, &fl) == 0 && fl)
    {
        UF_MODL_ask_list_count(fl, &nf);
        UF_MODL_delete_list(&fl);
    }

    char payload[640];
    sprintf_s(payload, 640,
        "tag=%d\nbbox=%.2f,%.2f,%.2f,%.2f,%.2f,%.2f\n"
        "size=%.2f x %.2f x %.2f\nvolume=%.2f\narea=%.2f\nfaces=%d\nmass_steel_g=%.1f\n",
        (int)bd, bbox[0], bbox[1], bbox[2], bbox[3], bbox[4], bbox[5],
        bbox[3]-bbox[0], bbox[4]-bbox[1], bbox[5]-bbox[2],
        vol, area, nf, vol * 7.85);
    WriteRes(id, true, payload);
}

// 删除体
static void DoDelBody(const std::string &body, const char *id)
{
    char sbody[256];
    GetKV(body, "body", sbody, sizeof(sbody), "");
    tag_t bd = FindBodyByName(sbody);
    if (bd == NULL_TAG) { WriteRes(id, false, "err=找不到实体\n"); return; }
    int rc = UF_OBJ_delete_object(bd);
    UF_MODL_update();
    char payload[128];
    sprintf_s(payload, 128, "deleted_tag=%d\nrc=%d\n", (int)bd, rc);
    WriteRes(id, rc == 0, payload);
}

// 净重：体积 × 密度（默认钢 7.85 g/cm3）
static void DoDensity(const std::string &body, const char *id)
{
    char sbody[256], srho[32];
    GetKV(body, "body", sbody, sizeof(sbody), "");
    GetKV(body, "rho", srho, sizeof(srho), "7.85");
    tag_t bd = FindBodyByName(sbody);
    if (bd == NULL_TAG) { WriteRes(id, false, "err=找不到实体\n"); return; }

    double mp[47] = {0}, stt[13] = {0}, acc[11] = {0};
    tag_t objs[1] = { bd };
    if (UF_MODL_ask_mass_props_3d(objs, 1, 1, 3, 0.0, 1, acc, mp, stt) != 0)
    { WriteRes(id, false, "err=质量属性失败\n"); return; }

    double vol = mp[1];
    double rho = atof(srho);
    double mass_g = vol * rho;   // vol(cm3) * rho(g/cm3)
    char payload[384];
    sprintf_s(payload, 384,
        "volume_mm3=%.2f\nrho_g_cm3=%.2f\nmass_g=%.2f\nmass_kg=%.4f\n",
        vol, rho, mass_g, mass_g / 1000.0);
    WriteRes(id, true, payload);
}

// 移动/复制：names, mode=move|copy, dx/dy/dz 或 axis=x|y|z + angle(度)
static void DoMove(const std::string &body, const char *id)
{
    char snames[1024], smode[16], sx[32], sy[32], sz[32], saxis[8], sang[32];
    GetKV(body, "names", snames, sizeof(snames), "");
    GetKV(body, "mode", smode, sizeof(smode), "move");
    GetKV(body, "dx", sx, sizeof(sx), "0");
    GetKV(body, "dy", sy, sizeof(sy), "0");
    GetKV(body, "dz", sz, sizeof(sz), "0");
    GetKV(body, "axis", saxis, sizeof(saxis), "z");
    GetKV(body, "angle", sang, sizeof(sang), "0");
    if (!snames[0]) { WriteRes(id, false, "err=names 为空\n"); return; }

    // 12 元素变换矩阵：行优先 3x3 + 平移
    double M[12] = { 1,0,0,0, 0,1,0,0, 0,0,1,0 };
    double ang = atof(sang);
    if (fabs(ang) > 1e-9)
    {
        double a = ang * 3.14159265358979 / 180.0;
        double c = cos(a), s = sin(a);
        if (saxis[0] == 'x' || saxis[0] == 'X')
        { M[0]=1;M[1]=0;M[2]=0;M[3]=0; M[4]=0;M[5]=c;M[6]=-s;M[7]=0; M[8]=0;M[9]=s;M[10]=c;M[11]=0; }
        else if (saxis[0] == 'y' || saxis[0] == 'Y')
        { M[0]=c;M[1]=0;M[2]=s;M[3]=0; M[4]=0;M[5]=1;M[6]=0;M[7]=0; M[8]=-s;M[9]=0;M[10]=c;M[11]=0; }
        else
        { M[0]=c;M[1]=-s;M[2]=0;M[3]=0; M[4]=s;M[5]=c;M[6]=0;M[7]=0; M[8]=0;M[9]=0;M[10]=1;M[11]=0; }
    }
    else
    {
        M[3] = atof(sx); M[7] = atof(sy); M[11] = atof(sz);
    }

    std::vector<tag_t> objs;
    int missing = 0;
    char buf[1024];
    strcpy_s(buf, sizeof(buf), snames);
    char *ctx = NULL;
    char *tok = strtok_s(buf, ",;", &ctx);
    while (tok)
    {
        while (*tok == ' ') tok++;
        tag_t b = FindBodyByName(tok);
        if (b != NULL_TAG) objs.push_back(b); else missing++;
        tok = strtok_s(NULL, ",;", &ctx);
    }
    if (objs.empty()) { WriteRes(id, false, "err=没找到可移动的实体\n"); return; }

    int nObj = (int)objs.size();
    int moveCopy = (strcmp(smode, "copy") == 0) ? 2 : 1;
    int destLayer = -1, traceCurves = 2, status = 0;
    std::vector<tag_t> copies(objs.size(), NULL_TAG);
    tag_t traceGroup = NULL_TAG;
    uf5947(M, objs.data(), &nObj, &moveCopy, &destLayer, &traceCurves,
           copies.data(), &traceGroup, &status);

    UF_MODL_update();
    FitView();
    int done = (status == 0) ? nObj : 0;
    char payload[512];
    sprintf_s(payload, 512, "moved=%d\nmode=%s\nstatus=%d\nmissing=%d\n",
              done, smode, status, missing);
    WriteRes(id, status == 0, payload);
}

// 拉伸（调 NxStep.dll ExtrudeSheet）：names=片体/特征/曲线 tag，dir/length/taper/sign
static void DoExtrude(const std::string &body, const char *id)
{
    char snames[1024], sdir[8], sstart[32], slen[32], stap[32], ssign[8];
    GetKV(body, "names", snames, sizeof(snames), "");
    GetKV(body, "dir", sdir, sizeof(sdir), "z");
    GetKV(body, "start", sstart, sizeof(sstart), "0");
    GetKV(body, "length", slen, sizeof(slen), "10");
    GetKV(body, "taper", stap, sizeof(stap), "0");
    GetKV(body, "sign", ssign, sizeof(ssign), "0");
    if (!snames[0]) { WriteRes(id, false, "err=names 为空\n"); return; }

    // 取第一个 tag（特征名/tag/体名都行）
    tag_t target = NULL_TAG;
    char *ctx = NULL;
    char buf[1024];
    strcpy_s(buf, sizeof(buf), snames);
    char *tok = strtok_s(buf, ",;", &ctx);
    if (tok)
    {
        while (*tok == ' ') tok++;
        tag_t f = FindFeature(tok);
        if (f != NULL_TAG)
        {
            tag_t bd = NULL_TAG;
            UF_MODL_ask_feat_body(f, &bd);
            target = bd != NULL_TAG ? bd : f;
        }
        else if (atoi(tok) > 0) target = (tag_t)atoi(tok);
    }
    if (target == NULL_TAG) { WriteRes(id, false, "err=找不到拉伸对象\n"); return; }

    int dirAxis = 2;
    if (sdir[0]=='x' || sdir[0]=='X') dirAxis = 0;
    else if (sdir[0]=='y' || sdir[0]=='Y') dirAxis = 1;

    EnsurePaths();
    char dll[MAX_PATH];
    sprintf_s(dll, MAX_PATH, "%s", g_queue);
    char *slash = strrchr(dll, '\\');
    if (slash) *slash = 0;
    strcat_s(dll, MAX_PATH, "\\NxStep.dll");
    HMODULE h = LoadLibraryA(dll);
    DllGuard _dg(h);
    if (!h) { WriteRes(id, false, "err=加载 NxStep.dll 失败\n"); return; }
    typedef int (*PFN_ExtrudeSheet)(int, int, double, double, double, int, char *, int);
    PFN_ExtrudeSheet fn = (PFN_ExtrudeSheet)GetProcAddress(h, "ExtrudeSheet");
    if (!fn) { WriteRes(id, false, "err=NxStep.dll 缺 ExtrudeSheet\n"); return; }

    char msg[512] = {0};
    int rc = fn((int)target, dirAxis, atof(sstart), atof(slen), atof(stap),
                atoi(ssign), msg, sizeof(msg));
    if (rc == 0)
    {
        UF_MODL_update();
        FitView();
        char payload[640];
        sprintf_s(payload, 640, "target=%d\n%s\n", (int)target, msg);
        LogMsg("extrude: %s", msg);
        WriteRes(id, true, payload);
    }
    else
    {
        char payload[640];
        sprintf_s(payload, 640, "err=%s\n", msg);
        WriteRes(id, false, payload);
    }
}

// 通用 NxStep.dll 转发（制图四件套）：kind 0=sheet 1=baseview 2=projected 3=exportdwg 4=centerview
static void DoStepCall4(const std::string &body, const char *id,
                        const char *fnName, int kind)
{
    char s1[512], s2[512], s3[512], s4[512], s5[512], s6[512];
    EnsurePaths();
    char dll[MAX_PATH];
    sprintf_s(dll, MAX_PATH, "%s", g_queue);
    char *slash = strrchr(dll, '\\');
    if (slash) *slash = 0;
    strcat_s(dll, MAX_PATH, "\\NxStep.dll");
    HMODULE h = LoadLibraryA(dll);
    DllGuard _dg(h);
    if (!h) { WriteRes(id, false, "err=加载 NxStep.dll 失败\n"); return; }

    char msg[1024] = {0};
    int rc = -100;
    typedef int (*PFN_SHEET)(const char *, double, double, double, double, int, char *, int);
    typedef int (*PFN_BVIEW)(int, double, double, double, char *, int);
    typedef int (*PFN_PVIEW)(int, double, double, int, char *, int);
    typedef int (*PFN_DWG)(const char *, const char *, const char *, int, char *, int);
    typedef int (*PFN_CVIEW)(int, char *, int);

    if (kind == 0)      // drawing: name width height scaleNum scaleDen firstAngle
    {
        PFN_SHEET fn = (PFN_SHEET)GetProcAddress(h, fnName);
        if (!fn) { WriteRes(id, false, "err=NxStep.dll 缺 CreateDrawingSheet\n"); return; }
        GetKV(body, "name", s1, sizeof(s1), "Sheet 1");
        GetKV(body, "width", s2, sizeof(s2), "420");
        GetKV(body, "height", s3, sizeof(s3), "297");
        GetKV(body, "scnum", s4, sizeof(s4), "1");
        GetKV(body, "scden", s5, sizeof(s5), "1");
        GetKV(body, "first", s6, sizeof(s6), "1");
        rc = fn(s1, atof(s2), atof(s3), atof(s4), atof(s5), atoi(s6), msg, sizeof(msg));
    }
    else if (kind == 1) // baseview: sheet x y scale
    {
        PFN_BVIEW fn = (PFN_BVIEW)GetProcAddress(h, fnName);
        if (!fn) { WriteRes(id, false, "err=NxStep.dll 缺 CreateBaseView\n"); return; }
        GetKV(body, "sheet", s1, sizeof(s1), "");
        GetKV(body, "x", s2, sizeof(s2), "100");
        GetKV(body, "y", s3, sizeof(s3), "100");
        GetKV(body, "scale", s4, sizeof(s4), "1");
        rc = fn(atoi(s1), atof(s2), atof(s3), atof(s4), msg, sizeof(msg));
    }
    else if (kind == 2) // viewproj: base x y dir(0上1右2下3左)
    {
        PFN_PVIEW fn = (PFN_PVIEW)GetProcAddress(h, fnName);
        if (!fn) { WriteRes(id, false, "err=NxStep.dll 缺 CreateProjectedView\n"); return; }
        GetKV(body, "base", s1, sizeof(s1), "");
        GetKV(body, "x", s2, sizeof(s2), "200");
        GetKV(body, "y", s3, sizeof(s3), "100");
        GetKV(body, "dir", s4, sizeof(s4), "1");
        rc = fn(atoi(s1), atof(s2), atof(s3), atoi(s4), msg, sizeof(msg));
    }
    else if (kind == 4) // centerview: view(0=当前图纸第一个视图)
    {
        PFN_CVIEW fn = (PFN_CVIEW)GetProcAddress(h, fnName);
        if (!fn) { WriteRes(id, false, "err=NxStep.dll 缺 CenterView\n"); return; }
        GetKV(body, "view", s1, sizeof(s1), "0");
        rc = fn(atoi(s1), msg, sizeof(msg));
    }
    else                // exportdwg: names input output fmt(0=dxf 1=dwg)
    {
        PFN_DWG fn = (PFN_DWG)GetProcAddress(h, fnName);
        if (!fn) { WriteRes(id, false, "err=NxStep.dll 缺 ExportDwg\n"); return; }
        GetKV(body, "names", s1, sizeof(s1), "");
        GetKV(body, "input", s2, sizeof(s2), "");
        GetKV(body, "output", s3, sizeof(s3), "");
        GetKV(body, "fmt", s4, sizeof(s4), "1");
        if (!s2[0] || !s3[0]) { WriteRes(id, false, "err=input/output 为空\n"); return; }
        rc = fn(s1, s2, s3, atoi(s4), msg, sizeof(msg));
    }

    if (rc == 0)
    {
        char payload[1100];
        sprintf_s(payload, 1100, "%s\n", msg);
        LogMsg("%s: %s", fnName, msg);
        WriteRes(id, true, payload);
    }
    else
    {
        char payload[1100];
        sprintf_s(payload, 1100, "err=%s\n", msg);
        WriteRes(id, false, payload);
    }
}

// 镜像体（v2）：body 参数版，过点+法向建固定基准面
static void DoMirrorB2(const std::string &body, const char *id)
{
    char sbody[256], spx[32], spy[32], spz[32], snx[32], sny[32], snz[32];
    GetKV(body, "body", sbody, sizeof(sbody), "");
    GetKV(body, "px", spx, sizeof(spx), "0");
    GetKV(body, "py", spy, sizeof(spy), "0");
    GetKV(body, "pz", spz, sizeof(spz), "0");
    GetKV(body, "nx", snx, sizeof(snx), "0");
    GetKV(body, "ny", sny, sizeof(sny), "0");
    GetKV(body, "nz", snz, sizeof(snz), "1");
    tag_t bd = FindBodyByName(sbody);
    if (bd == NULL_TAG) { WriteRes(id, false, "err=找不到实体\n"); return; }

    double pt[3] = { atof(spx), atof(spy), atof(spz) };
    double nv[3] = { atof(snx), atof(sny), atof(snz) };
    double l = sqrt(nv[0]*nv[0] + nv[1]*nv[1] + nv[2]*nv[2]);
    if (l < 1e-9) { WriteRes(id, false, "err=法向为零\n"); return; }
    nv[0] /= l; nv[1] /= l; nv[2] /= l;

    tag_t dplane = NULL_TAG;
    if (UF_MODL_create_fixed_dplane(pt, nv, &dplane) != 0 || dplane == NULL_TAG)
    { WriteRes(id, false, "err=建基准面失败\n"); return; }

    tag_t mirrored = NULL_TAG;
    int rc = UF_MODL_create_mirror_body(bd, dplane, &mirrored);
    UF_MODL_update();
    FitView();
    char payload[256];
    sprintf_s(payload, 256, "mirrored_tag=%d\nrc=%d\ndatum_plane=%d\n",
              (int)mirrored, rc, (int)dplane);
    LogMsg("mirrorbody: bd=%d -> %d rc=%d", (int)bd, (int)mirrored, rc);
    WriteRes(id, rc == 0, payload);
}

// 线性阵列：nx/dx + ny/dy，对象=特征名列表
static void DoIsetLinear(const std::string &body, const char *id)
{
    char snames[1024], snx[16], sdx[32], sny[16], sdy[32];
    GetKV(body, "names", snames, sizeof(snames), "");
    GetKV(body, "nx", snx, sizeof(snx), "2");
    GetKV(body, "dx", sdx, sizeof(sdx), "10");
    GetKV(body, "ny", sny, sizeof(sny), "1");
    GetKV(body, "dy", sdy, sizeof(sdy), "10");
    if (!snames[0]) { WriteRes(id, false, "err=names 为空\n"); return; }

    uf_list_p_t fl = NULL;
    UF_MODL_create_list(&fl);          // 必须先建表，否则 put 全是空操作
    int missing = 0, added = 0;
    char buf[1024];
    strcpy_s(buf, sizeof(buf), snames);
    char *ctx = NULL;
    char *tok = strtok_s(buf, ",;", &ctx);
    while (tok)
    {
        while (*tok == ' ') tok++;
        tag_t f = FindFeature(tok);
        if (f == NULL_TAG && atoi(tok) > 0) f = (tag_t)atoi(tok);   // 也接受直接给特征 tag
        if (f != NULL_TAG) { UF_MODL_put_list_item(fl, f); added++; }
        else missing++;
        tok = strtok_s(NULL, ",;", &ctx);
    }
    if (added == 0) { UF_MODL_delete_list(&fl); WriteRes(id, false, "err=没找到特征\n"); return; }

    tag_t iset = NULL_TAG;
    char sm[16];
    GetKV(body, "method", sm, sizeof(sm), "0");     // 0=General 1=Simple 2=Identical
    int rc = UF_MODL_create_linear_iset(atoi(sm), _strdup(snx), _strdup(sdx),
                                        _strdup(sny), _strdup(sdy), fl, &iset);
    UF_MODL_delete_list(&fl);
    UF_MODL_update();
    FitView();
    char payload[512], em[133] = {0};
    if (rc != 0) UF_get_fail_message(rc, em);
    sprintf_s(payload, 512, "iset_tag=%d\nrc=%d\nmissing=%d\nerr_text=%s\n",
              (int)iset, rc, missing, em);
    LogMsg("iset: rc=%d tag=%d", rc, (int)iset);
    WriteRes(id, rc == 0, payload);
}

// 圆阵列：轴心 point + axis，数量+角间隔，对象=特征名列表
static void DoIsetCircular(const std::string &body, const char *id)
{
    char snames[1024], snum[16], sang[32], spx[32], spy[32], spz[32], sax[8];
    GetKV(body, "names", snames, sizeof(snames), "");
    GetKV(body, "num", snum, sizeof(snum), "6");
    GetKV(body, "angle", sang, sizeof(sang), "60");
    GetKV(body, "px", spx, sizeof(spx), "0");
    GetKV(body, "py", spy, sizeof(spy), "0");
    GetKV(body, "pz", spz, sizeof(spz), "0");
    GetKV(body, "axis", sax, sizeof(sax), "z");
    if (!snames[0]) { WriteRes(id, false, "err=names 为空\n"); return; }

    uf_list_p_t fl = NULL;
    UF_MODL_create_list(&fl);          // 必须先建表，否则 put 全是空操作
    int missing = 0, added = 0;
    char buf[1024];
    strcpy_s(buf, sizeof(buf), snames);
    char *ctx = NULL;
    char *tok = strtok_s(buf, ",;", &ctx);
    while (tok)
    {
        while (*tok == ' ') tok++;
        tag_t f = FindFeature(tok);
        if (f == NULL_TAG && atoi(tok) > 0) f = (tag_t)atoi(tok);   // 也接受直接给特征 tag
        if (f != NULL_TAG) { UF_MODL_put_list_item(fl, f); added++; }
        else missing++;
        tok = strtok_s(NULL, ",;", &ctx);
    }
    if (added == 0) { UF_MODL_delete_list(&fl); WriteRes(id, false, "err=没找到特征\n"); return; }

    double loc[3] = { atof(spx), atof(spy), atof(spz) };
    double ax[3] = { 0, 0, 1 };
    if (sax[0] == 'x' || sax[0] == 'X') { ax[0] = 1; ax[1] = 0; ax[2] = 0; }
    else if (sax[0] == 'y' || sax[0] == 'Y') { ax[0] = 0; ax[1] = 1; ax[2] = 0; }

    tag_t iset = NULL_TAG;
    int rc = UF_MODL_create_circular_iset(0, loc, ax, _strdup(snum), _strdup(sang), fl, &iset);
    UF_MODL_delete_list(&fl);
    UF_MODL_update();
    FitView();
    char payload[256];
    sprintf_s(payload, 256, "iset_tag=%d\nrc=%d\nmissing=%d\n", (int)iset, rc, missing);
    LogMsg("ciset: rc=%d tag=%d", rc, (int)iset);
    WriteRes(id, rc == 0, payload);
}

// 回转（Revolve）：把封闭截面轮廓绕轴转 360°，轮胎/轮圈/盘片都靠它
// args: cx, cz（轴心，轴沿 +Y）, profile="r,y;r,y;..."（r=半径, y=轴向偏置）
static void DoRevolve(const std::string &body, const char *id)
{
    char scx[64], scz[64], sprof[4096], sname[128];
    GetKV(body, "cx", scx, sizeof(scx), "0");
    GetKV(body, "cz", scz, sizeof(scz), "0");
    GetKV(body, "profile", sprof, sizeof(sprof), "");
    GetKV(body, "name", sname, sizeof(sname), "revolve");
    if (!sprof[0]) { WriteRes(id, false, "err=profile 为空\n"); return; }

    double cx = atof(scx), cz = atof(scz);
    // 解析轮廓点：每点 (cx, y, cz + r)
    std::vector<double> pr, py;
    char *ctx = NULL;
    char *tok = strtok_s(sprof, ";", &ctx);
    while (tok)
    {
        char *comma = strchr(tok, ',');
        if (comma) { *comma = 0; pr.push_back(atof(tok)); py.push_back(atof(comma + 1)); }
        tok = strtok_s(NULL, ";", &ctx);
    }
    if (pr.size() < 3) { WriteRes(id, false, "err=轮廓点不足\n"); return; }
    if (pr.size() != py.size()) { WriteRes(id, false, "err=轮廓点解析失败\n"); return; }

    int n = (int)pr.size();
    std::vector<tag_t> curves;
    for (int i = 0; i < n; i++)
    {
        int j = (i + 1) % n;   // 闭合
        UF_CURVE_line_t ln;
        ln.start_point[0] = cx; ln.start_point[1] = py[i]; ln.start_point[2] = cz + pr[i];
        ln.end_point[0] = cx;   ln.end_point[1] = py[j];   ln.end_point[2] = cz + pr[j];
        tag_t tag = NULL_TAG;
        int rc = UF_CURVE_create_line(&ln, &tag);
        if (rc != 0) { char e[256]; sprintf_s(e, 256, "err=create_line rc=%d\n", rc); WriteRes(id, false, e); return; }
        curves.push_back(tag);
    }

    char *limits[2] = { (char *)"0", (char *)"360" };
    double axis_pt[3] = { cx, 0.0, cz };
    double axis_dir[3] = { 0.0, 1.0, 0.0 };
    double region_pt[3] = { cx, 0.0, cz };
    tag_t *feats = NULL;
    int nfeat = 0;
    int rc = UF_MODL_create_revolution(&curves[0], (int)curves.size(), NULL, limits, NULL,
                                       region_pt, FALSE, TRUE, axis_pt, axis_dir, UF_NULLSIGN,
                                       &feats, &nfeat);
    if (rc != 0)
    {
        // 轮廓曲线留着会让图上很乱：失败就删掉
        for (size_t i = 0; i < curves.size(); i++) UF_OBJ_delete_object(curves[i]);
        char e[256]; sprintf_s(e, 256, "err=revolve rc=%d\n", rc); WriteRes(id, false, e); return;
    }
    tag_t feat = (feats && nfeat > 0) ? feats[0] : NULL_TAG;
    if (feats) UF_free(feats);
    if (sname[0] && feat != NULL_TAG) UF_OBJ_set_name(feat, sname);
    UF_MODL_update();
    FitView();
    char payload[256]; sprintf_s(payload, 256, "feature=%s\ntag=%d\n", sname, (int)feat);
    WriteRes(id, true, payload);
    LogMsg("revolve %s pts=%d", sname, n);
}

// 圆环（轮胎）：圆截面沿圆周扫掠 —— UF_MODL_create_tube
// args: cx, cz（轮心，绕 +Y 轴）, R（路径半径）, dia（管径/胎宽）, name
static void DoTorus(const std::string &body, const char *id)
{
    char scx[64], scz[64], sR[64], sdia[64], sname[128], sy[64];
    GetKV(body, "cx", scx, sizeof(scx), "0");
    GetKV(body, "cz", scz, sizeof(scz), "0");
    GetKV(body, "R", sR, sizeof(sR), "300");
    GetKV(body, "dia", sdia, sizeof(sdia), "50");
    GetKV(body, "y", sy, sizeof(sy), "0");
    GetKV(body, "name", sname, sizeof(sname), "torus");

    double cx = atof(scx), cz = atof(scz), R = atof(sR), yy = atof(sy);


    // 弧所在平面的矩阵：局部 X=(1,0,0) 局部 Y=(0,0,1) 局部 Z=(0,-1,0)
    double m[9] = { 1, 0, 0, 0, 0, 1, 0, -1, 0 };
    tag_t mtx = NULL_TAG;
    int rc = UF_CSYS_create_matrix(m, &mtx);
    if (rc != 0) { UF_terminate(); char e[128]; sprintf_s(e, 128, "err=matrix rc=%d\n", rc); WriteRes(id, false, e); return; }

    UF_CURVE_arc_t arc;
    memset(&arc, 0, sizeof(arc));
    arc.matrix_tag = mtx;
    arc.start_angle = 0.0;
    arc.end_angle = 2.0 * 3.14159265358979;
    // arc_center 是局部坐标：矩阵列 X=(1,0,0) Y=(0,0,1) Z=(0,-1,0) → 世界(cx,yy,cz) 对应局部(cx,cz,-yy)
    arc.arc_center[0] = cx; arc.arc_center[1] = cz; arc.arc_center[2] = -yy;
    arc.radius = R;
    tag_t arc_tag = NULL_TAG;
    rc = UF_CURVE_create_arc(&arc, &arc_tag);
    if (rc != 0) { UF_terminate(); char e[128]; sprintf_s(e, 128, "err=arc rc=%d\n", rc); WriteRes(id, false, e); return; }

    uf_list_p_t path = NULL;
    UF_MODL_create_list(&path);
    UF_MODL_put_list_item(path, arc_tag);

    char *limit[2] = { sdia, (char *)"0" };   // 外径 / 内径(0=实心)
    uf_list_p_t feats = NULL;
    rc = UF_MODL_create_tube(path, limit, UF_NULLSIGN, &feats);

    UF_MODL_delete_list(&path);
    if (rc != 0)
    {
        if (feats) UF_MODL_delete_list(&feats);
        UF_terminate();
        char e[128]; sprintf_s(e, 128, "err=tube rc=%d\n", rc); WriteRes(id, false, e);
        return;
    }
    tag_t feat = NULL_TAG;
    int cnt = 0;
    if (feats) { UF_MODL_ask_list_count(feats, &cnt); if (cnt > 0) UF_MODL_ask_list_item(feats, 0, &feat); UF_MODL_delete_list(&feats); }
    if (sname[0] && feat != NULL_TAG) UF_OBJ_set_name(feat, sname);
    UF_MODL_update();
    FitView();

    char payload[256]; sprintf_s(payload, 256, "feature=%s\ntag=%d\n", sname, (int)feat);
    WriteRes(id, true, payload);
    LogMsg("torus %s R=%.1f dia=%s", sname, R, sdia);
}

// 轮廓拉伸（草图→拉伸）：在 y=Y0 的 XZ 平面里给一串点，沿 +Y 拉伸厚度 T
// args: y0, t, pts="x,z;x,z;..."（按顺序闭合），name
static void DoProfileExtrude(const std::string &body, const char *id)
{
    char sy0[64], st[64], spts[8192], sname[128];
    GetKV(body, "y0", sy0, sizeof(sy0), "0");
    GetKV(body, "t", st, sizeof(st), "10");
    GetKV(body, "pts", spts, sizeof(spts), "");
    GetKV(body, "name", sname, sizeof(sname), "profile");
    if (!spts[0]) { WriteRes(id, false, "err=pts 为空\n"); return; }

    double y0 = atof(sy0);
    std::vector<double> px, pz;
    char *ctx = NULL;
    char *tok = strtok_s(spts, ";", &ctx);
    while (tok)
    {
        char *comma = strchr(tok, ',');
        if (comma) { *comma = 0; px.push_back(atof(tok)); pz.push_back(atof(comma + 1)); }
        tok = strtok_s(NULL, ";", &ctx);
    }
    if (px.size() < 3 || px.size() != pz.size()) { WriteRes(id, false, "err=轮廓点不足\n"); return; }

    int n = (int)px.size();
    uf_list_p_t objs = NULL;
    UF_MODL_create_list(&objs);
    for (int i = 0; i < n; i++)
    {
        int j = (i + 1) % n;
        UF_CURVE_line_t ln;
        ln.start_point[0] = px[i]; ln.start_point[1] = y0; ln.start_point[2] = pz[i];
        ln.end_point[0] = px[j];   ln.end_point[1] = y0; ln.end_point[2] = pz[j];
        tag_t lt = NULL_TAG;
        int rc = UF_CURVE_create_line(&ln, &lt);
        if (rc != 0) { char e[128]; sprintf_s(e, 128, "err=line rc=%d\n", rc); WriteRes(id, false, e); return; }
        UF_MODL_put_list_item(objs, lt);
    }

    char *limits[2] = { (char *)"0", st };
    double pt[3] = { 0, 0, 0 };
    double dir[3] = { 0, 1, 0 };
    uf_list_p_t feats = NULL;
    int rc = UF_MODL_create_extruded(objs, (char *)"0", limits, pt, dir, UF_NULLSIGN, &feats);
    UF_MODL_delete_list(&objs);
    if (rc != 0)
    {
        if (feats) UF_MODL_delete_list(&feats);
        char e[128]; sprintf_s(e, 128, "err=extrude rc=%d\n", rc); WriteRes(id, false, e);
        return;
    }
    tag_t feat = NULL_TAG;
    int cnt = 0;
    if (feats) { UF_MODL_ask_list_count(feats, &cnt); if (cnt > 0) UF_MODL_ask_list_item(feats, 0, &feat); UF_MODL_delete_list(&feats); }
    if (sname[0] && feat != NULL_TAG) UF_OBJ_set_name(feat, sname);
    UF_MODL_update();
    FitView();
    char payload[256]; sprintf_s(payload, 256, "feature=%s\ntag=%d\n", sname, (int)feat);
    WriteRes(id, true, payload);
    LogMsg("profile_extrude %s pts=%d t=%s", sname, n, st);
}

// 把逗号分隔的特征名解析成 tag 列表（供 list 类接口用）
static int ParseNamesToTags(const char *names, std::vector<tag_t> &out)
{
    char buf[1024];
    strcpy_s(buf, sizeof(buf), names ? names : "");
    char *ctx = NULL;
    char *tok = strtok_s(buf, ",;", &ctx);
    int missing = 0;
    while (tok)
    {
        while (*tok == ' ') tok++;
        tag_t feat = FindFeature(tok);
        tag_t bd = NULL_TAG;
        if (feat != NULL_TAG) UF_MODL_ask_feat_body(feat, &bd);
        if (bd != NULL_TAG) out.push_back(bd == NULL_TAG ? feat : feat); else missing++;
        tok = strtok_s(NULL, ",;", &ctx);
    }
    return missing;
}

// 简单孔：location, dir, dia, depth（到面用 NULL_TAG）
static void DoHole(const std::string &body, const char *id)
{
    char sx[64], sy[64], sz[64], sdx[64], sdy[64], sdz[64], sdia[64], sdep[64], sang[64], sname[128];
    GetKV(body, "x", sx, sizeof(sx), "0");
    GetKV(body, "y", sy, sizeof(sy), "0");
    GetKV(body, "z", sz, sizeof(sz), "0");
    GetKV(body, "dx", sdx, sizeof(sdx), "0");
    GetKV(body, "dy", sdy, sizeof(sdy), "-1");
    GetKV(body, "dz", sdz, sizeof(sdz), "0");
    GetKV(body, "dia", sdia, sizeof(sdia), "10");
    GetKV(body, "depth", sdep, sizeof(sdep), "20");
    GetKV(body, "angle", sang, sizeof(sang), "118");
    GetKV(body, "name", sname, sizeof(sname), "hole");

    double loc[3] = { atof(sx), atof(sy), atof(sz) };
    double dir[3] = { atof(sdx), atof(sdy), atof(sdz) };
    tag_t feat = NULL_TAG;
    int rc = UF_MODL_create_simple_hole(loc, dir, sdia, sdep, sang, NULL_TAG, NULL_TAG, &feat);
    if (rc != 0) { char e[128]; sprintf_s(e, 128, "err=hole rc=%d\n", rc); WriteRes(id, false, e); return; }
    if (sname[0]) UF_OBJ_set_name(feat, sname);
    UF_MODL_update();
    FitView();
    char payload[256]; sprintf_s(payload, 256, "feature=%s\ntag=%d\n", sname, (int)feat);
    WriteRes(id, true, payload);
}

// 倒斜角：edges=特征名列表（取其体上全部边），subtype 1=单偏置 2=双偏置 3=偏置+角度
static void DoChamfer(const std::string &body, const char *id)
{
    char sname[128], so1[64], so2[64], ssub[16];
    GetKV(body, "edges", sname, sizeof(sname), "");
    GetKV(body, "o1", so1, sizeof(so1), "2");
    GetKV(body, "o2", so2, sizeof(so2), "2");
    GetKV(body, "sub", ssub, sizeof(ssub), "1");
    if (!sname[0]) { WriteRes(id, false, "err=edges 为空\n"); return; }

    std::vector<tag_t> bodies;
    int missing = ParseNamesToTags(sname, bodies);
    if (bodies.empty()) { char e[128]; sprintf_s(e, 128, "err=找不到特征（缺%d）\n", missing); WriteRes(id, false, e); return; }

    uf_list_p_t edges = NULL;
    UF_MODL_create_list(&edges);
    for (size_t i = 0; i < bodies.size(); i++)
    {
        uf_list_p_t be = NULL;
        if (UF_MODL_ask_body_edges(bodies[i], &be) == 0 && be)
        {
            int n = 0;
            UF_MODL_ask_list_count(be, &n);
            for (int k = 0; k < n; k++)
            {
                tag_t e = NULL_TAG;
                UF_MODL_ask_list_item(be, k, &e);
                UF_MODL_put_list_item(edges, e);
            }
            UF_MODL_delete_list(&be);
        }
    }
    int sub = atoi(ssub);
    tag_t feat = NULL_TAG;
    int rc;
    if (sub == 2)
        rc = UF_MODL_create_chamfer(2, so1, so2, (char *)"45", edges, &feat);
    else
        rc = UF_MODL_create_chamfer(1, so1, (char *)"0", (char *)"0", edges, &feat);
    UF_MODL_delete_list(&edges);
    if (rc != 0) { char e[128]; sprintf_s(e, 128, "err=chamfer rc=%d\n", rc); WriteRes(id, false, e); return; }
    UF_MODL_update();
    FitView();
    char payload[256]; sprintf_s(payload, 256, "feature=chamfer\ntag=%d\n", (int)feat);
    WriteRes(id, true, payload);
}

// 通过曲线网格（真皮坐垫）：sections="feat,feat,..."; spine 可空；body_type 1=实体
static void DoThruCurves(const std::string &body, const char *id)
{
    char ssec[2048], sspine[512], sname[128], sdeg[16], sbt[16];
    GetKV(body, "sections", ssec, sizeof(ssec), "");
    GetKV(body, "spine", sspine, sizeof(sspine), "");
    GetKV(body, "name", sname, sizeof(sname), "thru_curves");
    GetKV(body, "deg", sdeg, sizeof(sdeg), "3");
    GetKV(body, "solid", sbt, sizeof(sbt), "1");
    if (!ssec[0]) { WriteRes(id, false, "err=sections 为空\n"); return; }

    std::vector<tag_t> sec;
    char buf[2048];
    strcpy_s(buf, sizeof(buf), ssec);
    char *ctx = NULL;
    char *tok = strtok_s(buf, ",;", &ctx);
    while (tok)
    {
        while (*tok == ' ') tok++;
        tag_t t = FindFeature(tok);
        if (t != NULL_TAG)
        {
            // 去重：重复 tag 会让 NX 内部崩溃（已实测）
            bool dup = false;
            for (size_t k = 0; k < sec.size(); k++)
                if (sec[k] == t) { dup = true; break; }
            if (!dup) sec.push_back(t);
        }
        tok = strtok_s(NULL, ";", &ctx);
    }
    if (sec.size() < 2) { WriteRes(id, false, "err=截面线不足 2 条（去重后）\n"); return; }

    // UF_MODL_create_thru_curves 在截面方向/参数不一致时不是返回错误码，而是
    // 直接在 NX 内部弹"内存访问违例"模态框并卡死整个桥接（SEH 也拦不住，因为
    // 对话框在 NX 自己的异常过滤器里就被处理掉了）。主桥为了保住 ufsta 之后的
    // 定时器又不能静态链接 NXOpen，所以这里动态加载 NxAnalyze.dll 转发过去：
    // 那边用 ThroughCurvesBuilder1，只抛 C++ 异常，且可热替换不用重启 NX。
    char dllPath[MAX_PATH];
    sprintf_s(dllPath, MAX_PATH, "%s", g_queue);
    char *sl2 = strrchr(dllPath, '\\');
    if (sl2) *sl2 = 0;
    strcat_s(dllPath, MAX_PATH, "\\NxAnalyze.dll");

    HMODULE hTc = LoadLibraryA(dllPath);
    DllGuard dgTc(hTc);
    if (!hTc)
    {
        WriteRes(id, false, "err=加载 NxAnalyze.dll 失败（grid 需要它）\n");
        return;
    }
    typedef int (*PFN_TC)(const char *, char *, int);
    PFN_TC fTc = (PFN_TC)GetProcAddress(hTc, "ThruCurves");
    if (!fTc)
    {
        WriteRes(id, false, "err=NxAnalyze.dll 缺导出 ThruCurves\n");
        return;
    }
    static char tcMsg[8192];
    tcMsg[0] = 0;
    int rc = fTc(body.c_str(), tcMsg, (int)sizeof(tcMsg));
    if (rc != 0)
    {
        char e[600];
        sprintf_s(e, 600, "err=%s\n", tcMsg);
        WriteRes(id, false, e);
        return;
    }
    UF_MODL_update();
    FitView();
    char payload[1024];
    sprintf_s(payload, sizeof(payload), "info=%s\n", tcMsg);
    WriteRes(id, true, payload);
}

// 扫掠：guide=引导线特征名, section=截面特征名（圆形截面可用 tube 代替）
static void DoSweep(const std::string &body, const char *id)
{
    char sguide[512], ssec[512], sname[128], sbt[16];
    GetKV(body, "guide", sguide, sizeof(sguide), "");
    GetKV(body, "section", ssec, sizeof(ssec), "");
    GetKV(body, "name", sname, sizeof(sname), "sweep");
    GetKV(body, "solid", sbt, sizeof(sbt), "1");
    if (!sguide[0] || !ssec[0]) { WriteRes(id, false, "err=guide/section 为空\n"); return; }

    tag_t g = FindFeature(sguide);
    tag_t s = FindFeature(ssec);
    if (g == NULL_TAG || s == NULL_TAG) { WriteRes(id, false, "err=找不到引导线或截面\n"); return; }
    if (g == s) { WriteRes(id, false, "err=引导线与截面不能是同一条\n"); return; }

    UF_STRING_t s_guide, s_sec;
    memset(&s_guide, 0, sizeof(s_guide));
    memset(&s_sec, 0, sizeof(s_sec));
    s_guide.num = 1; s_guide.string = (int *)UF_allocate_memory(sizeof(int), 0);
    s_guide.dir = (int *)UF_allocate_memory(sizeof(int), 0);
    s_guide.id = (tag_t *)UF_allocate_memory(sizeof(tag_t), 0);
    s_guide.string[0] = 1; s_guide.dir[0] = UF_MODL_CURVE_START_FROM_BEGIN; s_guide.id[0] = g;
    s_sec.num = 1; s_sec.string = (int *)UF_allocate_memory(sizeof(int), 0);
    s_sec.dir = (int *)UF_allocate_memory(sizeof(int), 0);
    s_sec.id = (tag_t *)UF_allocate_memory(sizeof(tag_t), 0);
    s_sec.string[0] = 1; s_sec.dir[0] = UF_MODL_CURVE_START_FROM_BEGIN; s_sec.id[0] = s;

    UF_METHOD_t orient, scaling;
    memset(&orient, 0, sizeof(orient));
    memset(&scaling, 0, sizeof(scaling));
    orient.method = 1; scaling.method = 1;   // 1 = 固定
    int alignment = 1, inter = 1, body_type = atoi(sbt);
    double tol[3] = { 0.001, 0.001, 0.001 };
    tag_t swept = NULL_TAG;
    int rc = UF_MODL_create_sweep(&s_guide, &s_sec, NULL, &orient, &scaling,
                                  &alignment, &inter, &body_type, UF_NULLSIGN, tol, &swept);
    if (rc != 0) { char e[128]; sprintf_s(e, 128, "err=sweep rc=%d\n", rc); WriteRes(id, false, e); return; }
    if (sname[0] && swept != NULL_TAG) UF_OBJ_set_name(swept, sname);
    UF_MODL_update();
    FitView();
    char payload[256]; sprintf_s(payload, 256, "feature=%s\ntag=%d\n", sname, (int)swept);
    WriteRes(id, true, payload);
}

// 画独立曲线（特征）：两点直线，可作 thru_curves/sweep 的截面/引导线
static void DoCurveLine(const std::string &body, const char *id)
{
    char sx1[64], sy1[64], sz1[64], sx2[64], sy2[64], sz2[64], sname[128];
    GetKV(body, "x1", sx1, sizeof(sx1), "0");
    GetKV(body, "y1", sy1, sizeof(sy1), "0");
    GetKV(body, "z1", sz1, sizeof(sz1), "0");
    GetKV(body, "x2", sx2, sizeof(sx2), "0");
    GetKV(body, "y2", sy2, sizeof(sy2), "0");
    GetKV(body, "z2", sz2, sizeof(sz2), "0");
    GetKV(body, "name", sname, sizeof(sname), "curve");

    UF_CURVE_line_t ln;
    ln.start_point[0] = atof(sx1); ln.start_point[1] = atof(sy1); ln.start_point[2] = atof(sz1);
    ln.end_point[0] = atof(sx2);   ln.end_point[1] = atof(sy2);   ln.end_point[2] = atof(sz2);
    tag_t tag = NULL_TAG;
    int rc = UF_CURVE_create_line(&ln, &tag);
    if (rc != 0) { char e[128]; sprintf_s(e, 128, "err=line rc=%d\n", rc); WriteRes(id, false, e); return; }
    if (sname[0] && tag != NULL_TAG) UF_OBJ_set_name(tag, sname);
    char payload[256]; sprintf_s(payload, 256, "feature=%s\ntag=%d\n", sname, (int)tag);
    WriteRes(id, true, payload);
}

// ============ 第二批：曲线族 ============

// 艺术样条（过点）：pts="x,y,z;x,y,z;..."
static void DoSpline(const std::string &body, const char *id)
{
    char spts[4096], sname[128], sdeg[16];
    GetKV(body, "pts", spts, sizeof(spts), "");
    GetKV(body, "name", sname, sizeof(sname), "spline");
    GetKV(body, "deg", sdeg, sizeof(sdeg), "3");
    if (!spts[0]) { WriteRes(id, false, "err=pts 为空\n"); return; }

    std::vector<double> px, py, pz;
    char *ctx = NULL;
    char *tok = strtok_s(spts, ";", &ctx);
    while (tok)
    {
        double x = 0, y = 0, z = 0;
        char *p = tok;
        for (int k = 0; k < 3 && p; k++)
        {
            char *comma = strchr(p, ',');
            double v = comma ? atof(std::string(p, comma - p).c_str()) : atof(p);
            if (k == 0) x = v; else if (k == 1) y = v; else z = v;
            p = comma ? comma + 1 : NULL;
            if (!comma && k < 2) break;
        }
        px.push_back(x); py.push_back(y); pz.push_back(z);
        tok = strtok_s(NULL, ";", &ctx);
    }
    int n = (int)px.size();
    if (n < 2) { WriteRes(id, false, "err=样条点不足\n"); return; }

    std::vector<UF_CURVE_pt_slope_crvatr_t> pd(n);
    std::vector<double> params(n);
    for (int i = 0; i < n; i++)
    {
        pd[i].point[0] = px[i]; pd[i].point[1] = py[i]; pd[i].point[2] = pz[i];
        pd[i].slope_type = UF_CURVE_SLOPE_AUTO;
        pd[i].slope[0] = 0; pd[i].slope[1] = 0; pd[i].slope[2] = 0;
        pd[i].crvatr_type = UF_CURVE_CRVATR_NONE;
        pd[i].crvatr[0] = 0; pd[i].crvatr[1] = 0; pd[i].crvatr[2] = 0;
        params[i] = (double)i;
    }
    tag_t tag = NULL_TAG;
    int num_states = 0;
    UF_CURVE_state_p_t states = NULL;
    int rc = UF_CURVE_create_spline_thru_pts(atoi(sdeg), 0, n, &pd[0], &params[0], 0, &tag);
    if (rc != 0) { char e[128]; sprintf_s(e, 128, "err=spline rc=%d\n", rc); WriteRes(id, false, e); return; }
    if (sname[0] && tag != NULL_TAG) UF_OBJ_set_name(tag, sname);
    char payload[256]; sprintf_s(payload, 256, "feature=%s\ntag=%d\n", sname, (int)tag);
    WriteRes(id, true, payload);
}

// 偏置曲线：src=曲线特征名, dist（走 UF_CURVE_offset_data 完整结构）
static void DoOffsetCurve(const std::string &body, const char *id)
{
    char ssrc[256], sd[64], sname[128];
    GetKV(body, "src", ssrc, sizeof(ssrc), "");
    GetKV(body, "dist", sd, sizeof(sd), "10");
    GetKV(body, "name", sname, sizeof(sname), "off_curve");
    tag_t src = FindFeature(ssrc);
    if (src == NULL_TAG) { WriteRes(id, false, "err=找不到源曲线\n"); return; }

    // 组 UF_STRING_t（输入曲线串）
    UF_STRING_t in;
    memset(&in, 0, sizeof(in));
    in.num = 1;
    in.string = (int *)UF_allocate_memory(sizeof(int), 0);
    in.dir = (int *)UF_allocate_memory(sizeof(int), 0);
    in.id = (tag_t *)UF_allocate_memory(sizeof(tag_t), 0);
    in.string[0] = 1;
    in.dir[0] = UF_MODL_CURVE_START_FROM_BEGIN;
    in.id[0] = src;

    UF_CURVE_offset_data_t data;
    memset(&data, 0, sizeof(data));
    data.input_curves = &in;
    data.approximation_tolerance = 0.001;
    data.string_tolerance = 0.001;
    data.offset_type = UF_CURVE_OFFSET_DISTANCE_NO_TRIM;
    // distance_type1: 距离偏置
    UF_CURVE_offset_distance_data_t dist_def;
    memset(&dist_def, 0, sizeof(dist_def));
    static char dist_buf[64];
    strcpy_s(dist_buf, sizeof(dist_buf), sd);
    dist_def.distance = dist_buf;
    dist_def.rough_type = 0;
    data.offset_def.distance_type1 = &dist_def;

    int num_out = 0;
    tag_t *outs = NULL;
    int rc = UF_CURVE_create_offset_curve(&data, &num_out, &outs);
    UF_MODL_free_string_list(&in);
    if (rc != 0 || num_out < 1) { if (outs) UF_free(outs); char e[128]; sprintf_s(e, 128, "err=offset rc=%d\n", rc); WriteRes(id, false, e); return; }
    if (sname[0] && outs[0]) UF_OBJ_set_name(outs[0], sname);
    if (outs) UF_free(outs);
    char payload[256]; sprintf_s(payload, 256, "feature=%s\nnum=%d\n", sname, num_out);
    WriteRes(id, true, payload);
}

// 投影曲线：curve=曲线名, face=目标面特征名, dir=投影方向
static void DoProject(const std::string &body, const char *id)
{
    // UF_MODL_create_projection 需要 UF_STRING_t；此处用简化版：对单条曲线投影到基准面
    WriteRes(id, false, "err=project 需要目标面，暂用 grid/line 组合替代\n");
}

// 桥接曲线：c1, c2 = 两条曲线特征名
static void DoBridge(const std::string &body, const char *id)
{
    char sc1[256], sc2[256], sname[128];
    GetKV(body, "c1", sc1, sizeof(sc1), "");
    GetKV(body, "c2", sc2, sizeof(sc2), "");
    GetKV(body, "name", sname, sizeof(sname), "bridge");
    tag_t c1 = FindFeature(sc1);
    tag_t c2 = FindFeature(sc2);
    if (c1 == NULL_TAG || c2 == NULL_TAG) { WriteRes(id, false, "err=找不到曲线\n"); return; }
    tag_t ids[2] = { c1, c2 };
    double parms[2] = { 50.0, 50.0 };
    int rev[2] = { 0, 0 };
    tag_t out = NULL_TAG;
    int rc = UF_CURVE_create_bridge_curve(1, ids, parms, rev, &out);
    if (rc != 0) { char e[128]; sprintf_s(e, 128, "err=bridge rc=%d\n", rc); WriteRes(id, false, e); return; }
    if (sname[0] && out) UF_OBJ_set_name(out, sname);
    char payload[256]; sprintf_s(payload, 256, "feature=%s\ntag=%d\n", sname, (int)out);
    WriteRes(id, true, payload);
}

// 连结曲线：把多条曲线连成一条样条（此处简化：桥接 + 保留原线，返回桥接结果）
static void DoJoin(const std::string &body, const char *id)
{
    WriteRes(id, false, "err=join 走 bridge 链式实现，直接用 bridge\n");
}

// ============ 第三批：曲面/体操作 ============

// 抽壳：face=开口面所在特征名, t=壁厚
static void DoShell(const std::string &body, const char *id)
{
    char sf[256], st[64], sname[128];
    GetKV(body, "face", sf, sizeof(sf), "");
    GetKV(body, "t", st, sizeof(st), "3");
    GetKV(body, "name", sname, sizeof(sname), "shell");
    tag_t feat = FindFeature(sf);
    if (feat == NULL_TAG) { WriteRes(id, false, "err=找不到特征\n"); return; }
    tag_t bd = NULL_TAG;
    UF_MODL_ask_feat_body(feat, &bd);
    // 取体的所有面
    uf_list_p_t faces = NULL;
    if (UF_MODL_ask_body_faces(bd, &faces) != 0 || !faces) { WriteRes(id, false, "err=取面失败\n"); return; }
    // 抽壳要"开口面"=移除的面。简化：全封闭抽壳（不穿 pierce 面），取第一个面为 pierce
    int n = 0;
    UF_MODL_ask_list_count(faces, &n);
    tag_t pierce = NULL_TAG;
    if (n > 0) UF_MODL_ask_list_item(faces, 0, &pierce);
    UF_MODL_delete_list(&faces);
    if (pierce == NULL_TAG) { WriteRes(id, false, "err=无面可开口\n"); return; }
    uf_list_p_t pierces = NULL;
    UF_MODL_create_list(&pierces);
    UF_MODL_put_list_item(pierces, pierce);
    tag_t out = NULL_TAG;
    int rc = UF_MODL_create_hollow(st, pierces, &out);
    UF_MODL_delete_list(&pierces);
    if (rc != 0) { char e[128]; sprintf_s(e, 128, "err=hollow rc=%d\n", rc); WriteRes(id, false, e); return; }
    if (sname[0] && out) UF_OBJ_set_name(out, sname);
    UF_MODL_update();
    FitView();
    char payload[256]; sprintf_s(payload, 256, "feature=%s\ntag=%d\n", sname, (int)out);
    WriteRes(id, true, payload);
}

// 镜像体：src=特征名, 用座管平面简化——此处要求用户给 3 点定义平面
static void DoMirrorBody(const std::string &body, const char *id)
{
    char ssrc[256], sx[64], sy[64], sz[64], sdx[64], sdy[64], sdz[64], sname[128];
    GetKV(body, "src", ssrc, sizeof(ssrc), "");
    GetKV(body, "px", sx, sizeof(sx), "0");
    GetKV(body, "py", sy, sizeof(sy), "0");
    GetKV(body, "pz", sz, sizeof(sz), "0");
    GetKV(body, "dx", sdx, sizeof(sdx), "0");
    GetKV(body, "dy", sdy, sizeof(sdy), "1");
    GetKV(body, "dz", sdz, sizeof(sdz), "0");
    GetKV(body, "name", sname, sizeof(sname), "mirror");
    tag_t feat = FindFeature(ssrc);
    if (feat == NULL_TAG) { WriteRes(id, false, "err=找不到特征\n"); return; }
    tag_t bd = NULL_TAG;
    UF_MODL_ask_feat_body(feat, &bd);

    // 建固定基准面
    double pt[3] = { atof(sx), atof(sy), atof(sz) };
    double dir[3] = { atof(sdx), atof(sdy), atof(sdz) };
    double norm = sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (norm < 1e-9) { WriteRes(id, false, "err=法向为零\n"); return; }
    dir[0] /= norm; dir[1] /= norm; dir[2] /= norm;
    tag_t dplane = NULL_TAG;
    int rc = UF_MODL_create_fixed_dplane(pt, dir, &dplane);
    if (rc != 0) { char e[128]; sprintf_s(e, 128, "err=dplane rc=%d\n", rc); WriteRes(id, false, e); return; }
    tag_t out = NULL_TAG;
    rc = UF_MODL_create_mirror_body(bd, dplane, &out);
    if (rc != 0) { char e[128]; sprintf_s(e, 128, "err=mirror rc=%d\n", rc); WriteRes(id, false, e); return; }
    if (sname[0] && out) UF_OBJ_set_name(out, sname);
    UF_MODL_update();
    FitView();
    char payload[256]; sprintf_s(payload, 256, "feature=%s\ntag=%d\n", sname, (int)out);
    WriteRes(id, true, payload);
}

// 修剪体：target=目标特征, tool=工具特征（体）
static void DoTrimBody(const std::string &body, const char *id)
{
    char stg[256], stl[256], sdir[16], sname[128];
    GetKV(body, "target", stg, sizeof(stg), "");
    GetKV(body, "tool", stl, sizeof(stl), "");
    GetKV(body, "keep", sdir, sizeof(sdir), "1");
    GetKV(body, "name", sname, sizeof(sname), "trim");
    tag_t tf = FindFeature(stg);
    tag_t lf = FindFeature(stl);
    if (tf == NULL_TAG || lf == NULL_TAG) { WriteRes(id, false, "err=找不到 target/tool\n"); return; }
    tag_t tb = NULL_TAG, lb = NULL_TAG;
    UF_MODL_ask_feat_body(tf, &tb);
    UF_MODL_ask_feat_body(lf, &lb);
    // 工具体的第一个面作修剪面
    uf_list_p_t faces = NULL;
    if (UF_MODL_ask_body_faces(lb, &faces) != 0 || !faces) { WriteRes(id, false, "err=取工具面失败\n"); return; }
    int n = 0;
    UF_MODL_ask_list_count(faces, &n);
    tag_t face = NULL_TAG;
    if (n > 0) UF_MODL_ask_list_item(faces, n / 2, &face);   // 取中间面
    UF_MODL_delete_list(&faces);
    if (face == NULL_TAG) { WriteRes(id, false, "err=工具体无面\n"); return; }
    tag_t trim_feat = NULL_TAG;
    int rc = UF_MODL_trim_body(tb, face, atoi(sdir), &trim_feat);
    if (rc != 0) { char e[128]; sprintf_s(e, 128, "err=trim rc=%d\n", rc); WriteRes(id, false, e); return; }
    UF_MODL_update();
    FitView();
    char payload[256]; sprintf_s(payload, 256, "trimmed=1\ntag=%d\n", (int)trim_feat);
    WriteRes(id, true, payload);
}

// 缝合：sheet1, sheet2 特征名
static void DoSew(const std::string &body, const char *id)
{
    char sa[256], sb[256];
    GetKV(body, "a", sa, sizeof(sa), "");
    GetKV(body, "b", sb, sizeof(sb), "");
    tag_t fa = FindFeature(sa);
    tag_t fb = FindFeature(sb);
    if (fa == NULL_TAG || fb == NULL_TAG) { WriteRes(id, false, "err=找不到片体\n"); return; }
    tag_t ta[1] = { fa };
    tag_t tb[1] = { fb };
    uf_list_p_t disjoint = NULL;
    tag_t sew_id = NULL_TAG;
    int rc = UF_MODL_create_sew(0, 1, ta, 1, tb, 0.001, 1, &disjoint, &sew_id);
    if (disjoint) UF_MODL_delete_list(&disjoint);
    if (rc != 0) { char e[128]; sprintf_s(e, 128, "err=sew rc=%d\n", rc); WriteRes(id, false, e); return; }
    UF_MODL_update();
    FitView();
    char payload[256]; sprintf_s(payload, 256, "sewed=1\ntag=%d\n", (int)sew_id);
    WriteRes(id, true, payload);
}

// 加厚：sheet 特征名, t1/t2 双向厚度
static void DoThicken(const std::string &body, const char *id)
{
    char sf[256], st1[64], st2[64], sname[128];
    GetKV(body, "sheet", sf, sizeof(sf), "");
    GetKV(body, "t1", st1, sizeof(st1), "0");
    GetKV(body, "t2", st2, sizeof(st2), "3");
    GetKV(body, "name", sname, sizeof(sname), "thicken");
    tag_t sheet = FindFeature(sf);
    if (sheet == NULL_TAG) { WriteRes(id, false, "err=找不到片体\n"); return; }
    tag_t out = NULL_TAG;
    int rc = UF_MODL_create_thicken_sheet(sheet, st1, st2, UF_NULLSIGN, &out);
    if (rc != 0) { char e[128]; sprintf_s(e, 128, "err=thicken rc=%d\n", rc); WriteRes(id, false, e); return; }
    if (sname[0] && out) UF_OBJ_set_name(out, sname);
    UF_MODL_update();
    FitView();
    char payload[256]; sprintf_s(payload, 256, "feature=%s\ntag=%d\n", sname, (int)out);
    WriteRes(id, true, payload);
}

// 阵列：src 特征, n 数量, axis dx/dy/dz, angle（环形）/offset（线性）
// rows/stepy 可选：>1 时做 n×rows 二维阵列（nx_iset_linear 的 nx×dx + ny×dy）
static void DoArray(const std::string &body, const char *id)
{
    char ssrc[256], sn[16], sdx[64], sdy[64], sdz[64], sang[64], soff[64], sname[128];
    char srows[16], sstepy[64];
    GetKV(body, "src", ssrc, sizeof(ssrc), "");
    GetKV(body, "n", sn, sizeof(sn), "4");
    GetKV(body, "dx", sdx, sizeof(sdx), "0");
    GetKV(body, "dy", sdy, sizeof(sdy), "0");
    GetKV(body, "dz", sdz, sizeof(sdz), "1");
    GetKV(body, "angle", sang, sizeof(sang), "90");
    GetKV(body, "offset", soff, sizeof(soff), "30");
    GetKV(body, "name", sname, sizeof(sname), "array");
    GetKV(body, "rows", srows, sizeof(srows), "1");
    GetKV(body, "stepy", sstepy, sizeof(sstepy), "0");
    tag_t feat = FindFeature(ssrc);
    if (feat == NULL_TAG) { WriteRes(id, false, "err=找不到源特征\n"); return; }
    tag_t bd = NULL_TAG;
    UF_MODL_ask_feat_body(feat, &bd);
    int n = atoi(sn);
    if (n < 2 || n > 64) { WriteRes(id, false, "err=n 限 2~64\n"); return; }
    int rows = atoi(srows);
    if (rows < 1 || rows > 64) rows = 1;

    double dir[3] = { atof(sdx), atof(sdy), atof(sdz) };
    double norm = sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (norm < 1e-9) dir[0] = 1.0;
    else { dir[0] /= norm; dir[1] /= norm; dir[2] /= norm; }

    double step = atof(soff);
    double stepy = atof(sstepy);
    if (rows > 1 && stepy <= 1e-9) stepy = step;
    int done = 0;
    for (int r = 0; r < rows; r++)
    for (int i = (r == 0 ? 1 : 0); i < n; i++)   // r=0 从第 1 份开始；r>0 含第 0 份平移行
    {
        double dist = step * i;
        double trans[3] = { dir[0] * dist, dir[1] * dist, dir[2] * dist };
        if (rows > 1) { trans[1] += stepy * r; }  // 第二维沿 Y 平铺
        double mtx[12];
        uf5943(trans, mtx);                       // 构造平移矩阵
        tag_t objs[1] = { bd };
        tag_t copies[1] = { NULL_TAG };
        tag_t trace_grp = NULL_TAG;
        int trace[1] = { 2 };                     // 关闭轨迹线
        int dest_layer = -1;                      // 工作层
        int move_or_copy = 2;                     // 复制
        int n1 = 1;                               // 对象个数
        int status = 0;
        uf5947(mtx, objs, &n1, &move_or_copy, &dest_layer, trace, copies, &trace_grp, &status);
        if (status == 0 && copies[0] != NULL_TAG) done++;
    }
    UF_MODL_update();
    FitView();
    char payload[256]; sprintf_s(payload, 256, "feature=%s\ncopies=%d\n", sname, done);
    WriteRes(id, true, payload);
}

// 环形阵列：src 特征, n 数量, angle 间隔(度), 绕 point(px,py,pz)+轴(ax,ay,az) 旋转复制
// 用 uf5945 构造旋转矩阵 + uf5947 变换复制（替代已废弃的 UF_MODL_create_circular_iset）
static void DoCArray(const std::string &body, const char *id)
{
    char ssrc[256], sn[16], sang[64], spx[64], spy[64], spz[64];
    char sax[64], say[64], saz[64], sname[128];
    GetKV(body, "src", ssrc, sizeof(ssrc), "");
    GetKV(body, "n", sn, sizeof(sn), "4");
    GetKV(body, "angle", sang, sizeof(sang), "90");
    GetKV(body, "px", spx, sizeof(spx), "0");
    GetKV(body, "py", spy, sizeof(spy), "0");
    GetKV(body, "pz", spz, sizeof(spz), "0");
    GetKV(body, "ax", sax, sizeof(sax), "0");
    GetKV(body, "ay", say, sizeof(say), "0");
    GetKV(body, "az", saz, sizeof(saz), "1");
    GetKV(body, "name", sname, sizeof(sname), "carray");
    tag_t feat = FindFeature(ssrc);
    if (feat == NULL_TAG) { WriteRes(id, false, "err=找不到源特征\n"); return; }
    tag_t bd = NULL_TAG;
    UF_MODL_ask_feat_body(feat, &bd);
    int n = atoi(sn);
    if (n < 2 || n > 64) { WriteRes(id, false, "err=n 限 2~64\n"); return; }

    double org[3] = { atof(spx), atof(spy), atof(spz) };
    double ax[3] = { atof(sax), atof(say), atof(saz) };
    double anorm = sqrt(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
    if (anorm < 1e-9) ax[2] = 1.0;
    else { ax[0] /= anorm; ax[1] /= anorm; ax[2] /= anorm; }
    double ang = atof(sang);
    if (fabs(ang) < 1e-9) { WriteRes(id, false, "err=angle 不能为 0\n"); return; }

    int done = 0;
    for (int i = 1; i < n; i++)                   // 原体保留，复制 n-1 份
    {
        double deg = ang * i;
        double mtx[12];
        int st = 0;
        uf5945(org, ax, &deg, mtx, &st);          // 旋转矩阵
        if (st != 0) { WriteRes(id, false, "err=旋转轴无效\n"); return; }
        tag_t objs[1] = { bd };
        tag_t copies[1] = { NULL_TAG };
        tag_t trace_grp = NULL_TAG;
        int trace[1] = { 2 };
        int dest_layer = -1;
        int move_or_copy = 2;
        int n1 = 1;
        int status = 0;
        uf5947(mtx, objs, &n1, &move_or_copy, &dest_layer, trace, copies, &trace_grp, &status);
        if (status == 0 && copies[0] != NULL_TAG) done++;
    }
    UF_MODL_update();
    FitView();
    char payload[256]; sprintf_s(payload, 256, "feature=%s\ncopies=%d\n", sname, done);
    WriteRes(id, true, payload);
}

// ================= 冲压件展开：抽取 / 偏置 / 一步式 =================

// 按特征名/体名/tag 查实体或片体
static tag_t FindBodyByName(const char *name)
{
    if (!name || !name[0]) return NULL_TAG;

    // 纯数字 → 当作 tag（特征 tag 或体 tag）
    bool allDigit = true;
    for (const char *p = name; *p; p++)
        if (*p < '0' || *p > '9') { allDigit = false; break; }
    if (allDigit)
    {
        tag_t t = (tag_t)atoi(name);
        int type = 0, subtype = 0;
        if (UF_OBJ_ask_type_and_subtype(t, &type, &subtype) == 0)
        {
            if (type == UF_solid_type) return t;   // 已经是体
            tag_t bd = NULL_TAG;
            if (UF_MODL_ask_feat_body(t, &bd) == 0 && bd != NULL_TAG) return bd; // 特征 → 体
        }
        return NULL_TAG;
    }

    tag_t feat = FindFeature(name);
    tag_t bd = NULL_TAG;
    if (feat != NULL_TAG)
    {
        UF_MODL_ask_feat_body(feat, &bd);
        if (bd != NULL_TAG) return bd;
    }
    tag_t part = UF_PART_ask_display_part();
    if (part == NULL_TAG) return NULL_TAG;
    tag_t obj = NULL_TAG;
    while (UF_OBJ_cycle_objs_in_part(part, UF_solid_type, &obj) == 0 && obj != NULL_TAG)
    {
        char nm[256] = {0};
        UF_OBJ_ask_name(obj, nm);
        if (_stricmp(nm, name) == 0) return obj;
    }
    return NULL_TAG;
}

// 抽取几何特征（面）：自动挑外表面（法向朝外），可缝合
static void DoExtractAll(const std::string &body, const char *id)
{
    char sbody[256], sname[128], sall[16];
    GetKV(body, "body", sbody, sizeof(sbody), "");
    GetKV(body, "name", sname, sizeof(sname), "extract_all");
    GetKV(body, "all", sall, sizeof(sall), "0");

    tag_t bd = FindBodyByName(sbody);
    if (bd == NULL_TAG) { WriteRes(id, false, "err=找不到实体/片体\n"); return; }

    uf_list_p_t faces = NULL;
    if (UF_MODL_ask_body_faces(bd, &faces) != 0 || faces == NULL)
    { WriteRes(id, false, "err=取面列表失败\n"); return; }

    int nf = 0;
    UF_MODL_ask_list_count(faces, &nf);
    int allFaces = (atoi(sall) != 0);
    std::vector<tag_t> pick;
    for (int i = 0; i < nf; i++)
    {
        tag_t f = NULL_TAG;
        UF_MODL_ask_list_item(faces, i, &f);
        if (allFaces) { pick.push_back(f); continue; }
        double uv[2] = { 0.5, 0.5 };
        double pt[3] = {0}, du[3] = {0}, dv[3] = {0}, duu[3] = {0}, dvv[3] = {0}, nrm[3] = {0}, radii[2] = {0};
        if (UF_MODL_ask_face_props(f, uv, pt, du, dv, duu, dvv, nrm, radii) != 0) continue;
        double eps = 0.08;
        double pIn[3] = { pt[0] - nrm[0]*eps, pt[1] - nrm[1]*eps, pt[2] - nrm[2]*eps };
        int st = 0;
        UF_MODL_ask_point_containment(pIn, bd, &st);
        if (st == 1) pick.push_back(f);   // 沿 -法向 落入体内 → 法向朝外 → 外表面
    }
    UF_MODL_delete_list(&faces);

    std::vector<tag_t> sheets;
    for (size_t i = 0; i < pick.size(); i++)
    {
        tag_t s = NULL_TAG;
        if (UF_MODL_extract_face(pick[i], 0, &s) == 0 && s != NULL_TAG)
            sheets.push_back(s);
    }

    int sewn = 0;
    if (sheets.size() > 1)
    {
        tag_t tgt = sheets[0];
        std::vector<tag_t> tools(sheets.begin() + 1, sheets.end());
        uf_list_p_t disjoint = NULL;
        tag_t sewId = NULL_TAG;
        int rc = UF_MODL_create_sew(0, 1, &tgt, (int)tools.size(), &tools[0], 0.05, 0, &disjoint, &sewId);
        if (rc == 0) sewn = 1;
        if (disjoint) UF_MODL_delete_list(&disjoint);
    }
    if (!sheets.empty()) UF_OBJ_set_name(sheets[0], sname);
    UF_MODL_update();
    FitView();

    char payload[512];
    sprintf_s(payload, 512, "faces=%d\npicked=%d\nsheets=%d\nsewn=%d\nname=%s\n",
              nf, (int)pick.size(), (int)sheets.size(), sewn, sname);
    LogMsg("extract_all: %d/%d faces -> %d sheets, sewn=%d", (int)pick.size(), nf, (int)sheets.size(), sewn);
    WriteRes(id, true, payload);
}

// 抽取面（一次成片）：UF 判别外表面 → NxStep.dll 的 ExtractFaces（NXOpen ExtractFaceBuilder）
static void DoExtractChain(const std::string &body, const char *id)
{
    char sbody[256], smode[16], sang[32];
    GetKV(body, "body", sbody, sizeof(sbody), "");
    GetKV(body, "mode", smode, sizeof(smode), "0");
    GetKV(body, "angle", sang, sizeof(sang), "0.5");

    tag_t bd = FindBodyByName(sbody);
    if (bd == NULL_TAG) { WriteRes(id, false, "err=找不到实体\n"); return; }

    uf_list_p_t faces = NULL;
    if (UF_MODL_ask_body_faces(bd, &faces) != 0 || faces == NULL)
    { WriteRes(id, false, "err=取面列表失败\n"); return; }

    int nf = 0;
    UF_MODL_ask_list_count(faces, &nf);
    std::vector<tag_t> pick;
    for (int i = 0; i < nf; i++)
    {
        tag_t f = NULL_TAG;
        UF_MODL_ask_list_item(faces, i, &f);
        double uv[2] = { 0.5, 0.5 };
        double pt[3] = {0}, du[3] = {0}, dv[3] = {0}, duu[3] = {0}, dvv[3] = {0}, nrm[3] = {0}, radii[2] = {0};
        if (UF_MODL_ask_face_props(f, uv, pt, du, dv, duu, dvv, nrm, radii) != 0) continue;
        double eps = 0.08;
        double pIn[3] = { pt[0] - nrm[0]*eps, pt[1] - nrm[1]*eps, pt[2] - nrm[2]*eps };
        int st = 0;
        UF_MODL_ask_point_containment(pIn, bd, &st);
        if (st == 1) pick.push_back(f);
    }
    UF_MODL_delete_list(&faces);
    if (pick.empty()) { WriteRes(id, false, "err=没有识别到外表面\n"); return; }

    EnsurePaths();
    char dll[MAX_PATH];
    sprintf_s(dll, MAX_PATH, "%s", g_queue);
    char *slash = strrchr(dll, '\\');
    if (slash) *slash = 0;
    strcat_s(dll, MAX_PATH, "\\NxStep.dll");
    HMODULE h = LoadLibraryA(dll);
    DllGuard _dg(h);
    if (!h) { char m[600]; sprintf_s(m, 600, "err=加载 NxStep.dll 失败: %s\n", dll); WriteRes(id, false, m); return; }
    typedef int (*PFN_Extract)(int, int *, int, int, double, char *, int);
    PFN_Extract fn = (PFN_Extract)GetProcAddress(h, "ExtractFaces");
    if (!fn) { WriteRes(id, false, "err=NxStep.dll 缺 ExtractFaces 导出\n"); return; }

    std::vector<int> tags(pick.begin(), pick.end());
    char msg[512] = {0};
    int rc = fn((int)bd, &tags[0], (int)tags.size(), atoi(smode), atof(sang), msg, sizeof(msg));
    if (rc == 0)
    {
        UF_MODL_update();
        FitView();
        char payload[768];
        sprintf_s(payload, 768, "picked=%d\n%s\n", (int)pick.size(), msg);
        LogMsg("extract_chain: picked=%d %s", (int)pick.size(), msg);
        WriteRes(id, true, payload);
    }
    else
    {
        char payload[768];
        sprintf_s(payload, 768, "err=%s\n", msg);
        LogMsg("extract_chain failed rc=%d msg=%s", rc, msg);
        WriteRes(id, false, payload);
    }
}

// 偏置曲面：优先 NXOpen OffsetSurfaceBuilder（整个片体的“体的面”），失败回退 UF 变距偏置
static void DoOffsetSheet(const std::string &body, const char *id)
{
    char ssheet[256], sdist[64], sname[128], srev[8];
    GetKV(body, "sheet", ssheet, sizeof(ssheet), "");
    GetKV(body, "dist", sdist, sizeof(sdist), "0.6");
    GetKV(body, "reverse", srev, sizeof(srev), "1");
    GetKV(body, "name", sname, sizeof(sname), "offset_sheet");

    tag_t bd = FindBodyByName(ssheet);
    if (bd == NULL_TAG) { WriteRes(id, false, "err=找不到片体\n"); return; }

    EnsurePaths();
    char dll[MAX_PATH];
    sprintf_s(dll, MAX_PATH, "%s", g_queue);
    char *slash = strrchr(dll, '\\');
    if (slash) *slash = 0;
    strcat_s(dll, MAX_PATH, "\\NxStep.dll");
    HMODULE h = LoadLibraryA(dll);
    DllGuard _dg(h);
    if (h)
    {
        typedef int (*PFN_OffsetSheet)(int, double, int, char *, int);
        PFN_OffsetSheet fn = (PFN_OffsetSheet)GetProcAddress(h, "OffsetSheet");
        if (fn)
        {
            char msg[512] = {0};
            int rc2 = fn((int)bd, atof(sdist), atoi(srev), msg, sizeof(msg));
            if (rc2 == 0)
            {
                UF_MODL_update();
                FitView();
                char payload[768];
                sprintf_s(payload, 768, "%s\n", msg);
                LogMsg("offsetsheet(nxopen): %s dist=%s rev=%s -> %s", ssheet, sdist, srev, msg);
                WriteRes(id, true, payload);
                return;
            }
            LogMsg("offsetsheet nxopen failed rc=%d msg=%s, fallback to UF", rc2, msg);
        }
    }

    // 回退：UF 变距偏置（仅适合单面/单张 B 面）
    char d0[32], d1[32], d2[32], d3[32];
    sprintf_s(d0, 32, "%s", sdist); sprintf_s(d1, 32, "%s", sdist);
    sprintf_s(d2, 32, "%s", sdist); sprintf_s(d3, 32, "%s", sdist);
    char *dist[4] = { d0, d1, d2, d3 };
    double uv[8] = { 0.0, 0.0, 1.0, 0.0, 0.0, 1.0, 1.0, 1.0 };
    tag_t out = NULL_TAG;
    int rc = UF_MODL_create_variable_offset(bd, dist, uv, &out);
    if (rc != 0 || out == NULL_TAG)
    {
        char m[160]; sprintf_s(m, 160, "err=偏置失败(NXOpen+UF 均失败) rc=%d\n", rc);
        WriteRes(id, false, m); return;
    }
    UF_OBJ_set_name(out, sname);
    UF_MODL_update();
    FitView();
    char payload[256]; sprintf_s(payload, 256, "feature=%s\ntag=%d\n", sname, (int)out);
    WriteRes(id, true, payload);
}

// 一步式可成型性分析（NXOpen BodyDes::OnestepUnformBuilder）
// 采用运行时动态加载 NxStep.dll，避免 startup 阶段静态初始化 NXOpen 导致定时器失效。
static void DoOnestep(const std::string &body, const char *id)
{
    char sbody[256], sthick[64], sproc[16], ssurf[32];
    GetKV(body, "body", sbody, sizeof(sbody), "");
    GetKV(body, "thick", sthick, sizeof(sthick), "1.2");
    GetKV(body, "process", sproc, sizeof(sproc), "0");
    GetKV(body, "surface", ssurf, sizeof(ssurf), "middle");

    tag_t bd = FindBodyByName(sbody);
    if (bd == NULL_TAG) { WriteRes(id, false, "err=找不到要展开的实体/片体\n"); return; }

#if defined(USE_NXOPEN_DIRECT)
    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        NXOpen::TaggedObject *to = NXOpen::NXObjectManager::Get(bd);
        NXOpen::Body *nb = dynamic_cast<NXOpen::Body *>(to);
        if (!nb) { WriteRes(id, false, "err=无法转换为 NXOpen Body\n"); return; }

        NXOpen::BodyDes::OnestepUnformBuilder *b = work->OnestepUnforms()->CreateOnestepBuilder(NULL);
        if (!b) { WriteRes(id, false, "err=创建 OnestepUnformBuilder 失败\n"); return; }
        b->SetObjectType(NXOpen::BodyDes::OnestepUnformBuilder::ObjectSolid);
        b->SetUnfoldSolid(nb);
        b->SetProcessType(atoi(sproc) == 1 ? NXOpen::BodyDes::OnestepUnformBuilder::ProcessIntermediateUnform
                                           : NXOpen::BodyDes::OnestepUnformBuilder::ProcessEntireUnform);
        b->SetSurfaceType(_stricmp(ssurf, "outer") == 0 ? NXOpen::BodyDes::OnestepUnformBuilder::SurfaceOuter
                        : _stricmp(ssurf, "inner") == 0 ? NXOpen::BodyDes::OnestepUnformBuilder::SurfaceInner
                                                        : NXOpen::BodyDes::OnestepUnformBuilder::SurfaceMiddle);
        b->SetThickness(atof(sthick));
        b->SetMeshElementType(NXOpen::BodyDes::OnestepUnformBuilder::MeshElementTriangle);
        b->SetInferElementSize(true);
        b->SetSolverConvergencyLevel(NXOpen::BodyDes::OnestepUnformBuilder::ConvergencyMedium);
        b->SetSolverSaveAnalysisResultsIntoFeature(true);
        NXOpen::Features::Feature *feat = b->CommitFeature();
        b->Destroy();
        UF_MODL_update();
        FitView();
        char payload[256];
        sprintf_s(payload, 256, "feature=onestep\ntag=%d\n", feat ? (int)feat->Tag() : 0);
        WriteRes(id, true, payload);
    }
    catch (NXOpen::NXException &e)
    {
        char m[512]; sprintf_s(m, 512, "err=NXOpen: %s\n", e.Message());
        WriteRes(id, false, m);
    }
    catch (...) { WriteRes(id, false, "err=一步式未知异常\n"); }
#else
    EnsurePaths();
    char dll[MAX_PATH];
    sprintf_s(dll, MAX_PATH, "%s", g_queue);
    char *slash = strrchr(dll, '\\');
    if (slash) *slash = 0;                      // %LOCALAPPDATA%\nx-mcp
    strcat_s(dll, MAX_PATH, "\\NxStep.dll");

    HMODULE hStep = LoadLibraryA(dll);
    DllGuard _dgStep(hStep);
    if (!hStep)
    {
        char m[600];
        sprintf_s(m, 600, "err=加载 NxStep.dll 失败(err=%lu): %s\n", GetLastError(), dll);
        WriteRes(id, false, m);
        return;
    }
    typedef int (*PFN_RunOnestep)(int, double, int, int, int, int, char *, int);
    PFN_RunOnestep fn = (PFN_RunOnestep)GetProcAddress(hStep, "RunOnestep");
    if (!fn) { WriteRes(id, false, "err=NxStep.dll 缺少 RunOnestep 导出\n"); return; }

    int surf = (_stricmp(ssurf, "outer") == 0) ? 2 : ((_stricmp(ssurf, "inner") == 0) ? 0 : 1);
    // object: 0=实体 1=面/片体；默认按体类型自动判断（片体=1）
    char sobj[8];
    GetKV(body, "object", sobj, sizeof(sobj), "-1");
    int objType = atoi(sobj);
    if (objType != 0 && objType != 1)
    {
        int btype = 0;
        UF_MODL_ask_body_type(bd, &btype);
        objType = (btype == UF_MODL_SHEET_BODY) ? 1 : 0;
    }
    char msg[512] = {0};
    char sfix[8];
    GetKV(body, "fixbase", sfix, sizeof(sfix), "0");
    int rc = fn((int)bd, atof(sthick), atoi(sproc), surf, objType, atoi(sfix), msg, sizeof(msg));
    if (rc == 0)
    {
        // 刷新模型与视图，否则展开轮廓生成但屏幕上看不到
        UF_MODL_update();
        FitView();
        char payload[768];
        sprintf_s(payload, 768, "feature=onestep\nmsg=%s\n", msg[0] ? msg : "ok");
        LogMsg("onestep ok body=%s thick=%s", sbody, sthick);
        WriteRes(id, true, payload);
    }
    else
    {
        char payload[768];
        sprintf_s(payload, 768, "err=%s\n", msg[0] ? msg : "一步式求解失败");
        LogMsg("onestep failed rc=%d msg=%s", rc, msg);
        WriteRes(id, false, payload);
    }
#endif
}

static void DoFeatures(const char *id)
{
    tag_t part = UF_PART_ask_display_part();
    int count = 0;
    tag_t obj = NULL_TAG;
    std::vector<std::string> names;
    if (part != NULL_TAG)
    {
        while (UF_OBJ_cycle_objs_in_part(part, UF_feature_type, &obj) == 0 && obj != NULL_TAG)
        {
            count++;
            char nm[256] = {0};
            UF_OBJ_ask_name(obj, nm);
            if (nm[0]) names.push_back(nm);
        }
    }
    std::string payload = "count=" + std::to_string(count) + "\n";
    // 只返回最近 120 个名字，防止超长
    size_t start = names.size() > 120 ? names.size() - 120 : 0;
    for (size_t i = start; i < names.size(); i++)
        payload += "f" + std::to_string(i) + "=" + names[i] + "\n";
    WriteRes(id, true, payload.c_str());
}

// 保存并关闭当前部件（不退出 NX，便于连续处理下一个件）
static void DoClosePart(const char *id)
{
    tag_t part = UF_PART_ask_display_part();
    if (part == NULL_TAG) { WriteRes(id, false, "err=没有打开的部件\n"); return; }
    int saved = UF_PART_save();
    int rc = UF_PART_close(part, 0, 1);
    char payload[256];
    sprintf_s(payload, 256, "saved=%d closed_rc=%d\n", saved, rc);
    LogMsg("closepart: saved=%d rc=%d", saved, rc);
    WriteRes(id, true, payload);
}

// 导入 STEP：UTF-8 路径转 ANSI(GBK) 后交给 NxStep.dll
static void DoImportStep(const std::string &body, const char *id)
{
    char spath[1024], snew[8];
    GetKV(body, "path", spath, sizeof(spath), "");
    GetKV(body, "newpart", snew, sizeof(snew), "1");
    if (!spath[0]) { WriteRes(id, false, "err=缺少 path\n"); return; }

    // NXOpen 的 const char* 接口按 UTF-8 处理，直接传（转 GBK 反而找不到文件）
    char ansi[2048] = {0};
    strcpy_s(ansi, sizeof(ansi), spath);

    EnsurePaths();
    char dll[MAX_PATH];
    sprintf_s(dll, MAX_PATH, "%s", g_queue);
    char *slash = strrchr(dll, '\\');
    if (slash) *slash = 0;
    strcat_s(dll, MAX_PATH, "\\NxStep.dll");
    HMODULE h = LoadLibraryA(dll);
    DllGuard _dg(h);
    if (!h) { WriteRes(id, false, "err=加载 NxStep.dll 失败\n"); return; }
    typedef int (*PFN_ImportStep)(const char *, int, char *, int);
    PFN_ImportStep fn = (PFN_ImportStep)GetProcAddress(h, "ImportStep");
    if (!fn) { WriteRes(id, false, "err=NxStep.dll 缺 ImportStep\n"); return; }

    char msg[512] = {0};
    int rc = fn(ansi, atoi(snew), msg, sizeof(msg));
    if (rc == 0)
    {
        UF_DISP_regenerate_display();
        char payload[768];
        sprintf_s(payload, 768, "%s\n", msg);
        LogMsg("importstep: %s -> %s", ansi, msg);
        WriteRes(id, true, payload);
    }
    else
    {
        char payload[768];
        sprintf_s(payload, 768, "err=%s\n", msg);
        LogMsg("importstep failed rc=%d msg=%s", rc, msg);
        WriteRes(id, false, payload);
    }
}

static void Jacobi3(double A[3][3], double V[3][3], double d[3]);

// 真正摆正零件：PCA 求冲压方向 → 绕质心旋转实体使冲压方向对齐 +Z → WCS 归绝对
static void DoOrientPart(const std::string &body, const char *id)
{
    char sbody[256];
    GetKV(body, "body", sbody, sizeof(sbody), "");
    tag_t bd = FindBodyByName(sbody);
    if (bd == NULL_TAG) { WriteRes(id, false, "err=找不到实体\n"); return; }

    uf_list_p_t edges = NULL;
    if (UF_MODL_ask_body_edges(bd, &edges) != 0 || edges == NULL)
    { WriteRes(id, false, "err=取边失败\n"); return; }
    int ne = 0;
    UF_MODL_ask_list_count(edges, &ne);
    std::vector<double> P;
    for (int i = 0; i < ne; i++)
    {
        tag_t e = NULL_TAG;
        UF_MODL_ask_list_item(edges, i, &e);
        double v1[3] = {0}, v2[3] = {0};
        int nv = 0;
        if (UF_MODL_ask_edge_verts(e, v1, v2, &nv) == 0)
        {
            if (nv >= 1) { P.push_back(v1[0]); P.push_back(v1[1]); P.push_back(v1[2]); }
            if (nv >= 2) { P.push_back(v2[0]); P.push_back(v2[1]); P.push_back(v2[2]); }
        }
    }
    UF_MODL_delete_list(&edges);
    int n = (int)(P.size() / 3);
    if (n < 8) { WriteRes(id, false, "err=顶点太少\n"); return; }

    double mx = 0, my = 0, mz = 0;
    for (int i = 0; i < n; i++) { mx += P[3*i]; my += P[3*i+1]; mz += P[3*i+2]; }
    mx /= n; my /= n; mz /= n;
    double C[3][3] = { {0,0,0},{0,0,0},{0,0,0} };
    for (int i = 0; i < n; i++)
    {
        double dx = P[3*i] - mx, dy = P[3*i+1] - my, dz = P[3*i+2] - mz;
        C[0][0] += dx*dx; C[0][1] += dx*dy; C[0][2] += dx*dz;
        C[1][0] += dy*dx; C[1][1] += dy*dy; C[1][2] += dy*dz;
        C[2][0] += dz*dx; C[2][1] += dz*dy; C[2][2] += dz*dz;
    }
    for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) C[a][b] /= n;

    double V[3][3] = { {1,0,0},{0,1,0},{0,0,1} };
    double dv[3] = {0,0,0};
    Jacobi3(C, V, dv);
    int imin = 0;
    if (dv[1] < dv[imin]) imin = 1;
    if (dv[2] < dv[imin]) imin = 2;
    double nv3[3] = { V[0][imin], V[1][imin], V[2][imin] };
    double nl = sqrt(nv3[0]*nv3[0] + nv3[1]*nv3[1] + nv3[2]*nv3[2]);
    if (nl < 1e-9) { WriteRes(id, false, "err=方向退化\n"); return; }
    nv3[0] /= nl; nv3[1] /= nl; nv3[2] /= nl;
    // 统一朝 +Z
    if (nv3[2] < 0) { nv3[0] = -nv3[0]; nv3[1] = -nv3[1]; nv3[2] = -nv3[2]; }

    // Rodrigues：把 nv3 旋到 +Z
    double za[3] = { 0, 0, 1 };
    double kx = nv3[1]*za[2] - nv3[2]*za[1];
    double ky = nv3[2]*za[0] - nv3[0]*za[2];
    double kz = nv3[0]*za[1] - nv3[1]*za[0];
    double kl = sqrt(kx*kx + ky*ky + kz*kz);
    double cosT = nv3[0]*za[0] + nv3[1]*za[1] + nv3[2]*za[2];
    if (cosT > 1.0) cosT = 1.0;
    if (cosT < -1.0) cosT = -1.0;

    double R[3][3] = { {1,0,0},{0,1,0},{0,0,1} };
    if (kl < 1e-9)
    {
        if (cosT < 0) { R[0][0] = -1; R[1][1] = -1; R[2][2] = -1; }  // 180°
    }
    else
    {
        double ux = kx/kl, uy = ky/kl, uz = kz/kl;
        double c = cosT, s = kl, t = 1.0 - c;
        R[0][0] = t*ux*ux + c;      R[0][1] = t*ux*uy - s*uz;  R[0][2] = t*ux*uz + s*uy;
        R[1][0] = t*ux*uy + s*uz;   R[1][1] = t*uy*uy + c;     R[1][2] = t*uy*uz - s*ux;
        R[2][0] = t*ux*uz - s*uy;   R[2][1] = t*uy*uz + s*ux;  R[2][2] = t*uz*uz + c;
    }

    // 绕质心旋转：T = T(-c) R T(c)
    double tx = mx - (R[0][0]*mx + R[0][1]*my + R[0][2]*mz);
    double ty = my - (R[1][0]*mx + R[1][1]*my + R[1][2]*mz);
    double tz = mz - (R[2][0]*mx + R[2][1]*my + R[2][2]*mz);
    // uf5947 的 12 元素矩阵 = 4x4 的前三行：[R00 R01 R02 tx; R10 R11 R12 ty; R20 R21 R22 tz]
    double M[12] = {
        R[0][0], R[0][1], R[0][2], tx,
        R[1][0], R[1][1], R[1][2], ty,
        R[2][0], R[2][1], R[2][2], tz
    };

    tag_t objs[1] = { bd };
    int nObj = 1, moveCopy = 1, destLayer = 0, traceCurves = 2, status = 0;
    tag_t copies[1] = { NULL_TAG };
    tag_t traceGroup = NULL_TAG;
    uf5947(M, objs, &nObj, &moveCopy, &destLayer, &traceCurves, copies, &traceGroup, &status);
    int rc = status;
    if (rc != 0)
    {
        char m[256];
        sprintf_s(m, 256, "err=变换失败 rc=%d status=%d\n", rc, status);
        WriteRes(id, false, m); return;
    }

    // WCS 归绝对
    double org[3] = {0,0,0};
    double ident[9] = {1,0,0, 0,1,0, 0,0,1};
    tag_t mat = NULL_TAG, csys = NULL_TAG;
    if (UF_CSYS_create_matrix(ident, &mat) == 0 && mat != NULL_TAG &&
        UF_CSYS_create_temp_csys(org, mat, &csys) == 0 && csys != NULL_TAG)
        UF_CSYS_set_wcs(csys);

    UF_MODL_update();
    UF_DISP_regenerate_display();

    char payload[512];
    sprintf_s(payload, 512,
        "rotated: stamp_dir_was=(%.4f,%.4f,%.4f)\neigenvalues=(%.2f,%.2f,%.2f)\ncentroid=(%.2f,%.2f,%.2f)\n",
        nv3[0], nv3[1], nv3[2], dv[0], dv[1], dv[2], mx, my, mz);
    LogMsg("orientpart: n=(%.3f,%.3f,%.3f) rc=%d status=%d", nv3[0], nv3[1], nv3[2], rc, status);
    WriteRes(id, true, payload);
}

// 摆正（方法② 最大平面法向版）：调 NxStep.dll LargestFaceNormal 拿最大平面的法向+面中心，
// 用 Rodrigues 绕面中心把实体旋到 法向 → +Z，最后 WCS 归绝对。
// 与 orientpart（PCA 最薄方向）的区别：斜弯件 PCA 判出的方向 ≠ 最大平面法向，
// 大哥明确要求"摆正 = 最大平面/面的法向为 Z"，用这条。
static void DoOrientMax(const std::string &body, const char *id)
{
    char sbody[256];
    GetKV(body, "body", sbody, sizeof(sbody), "");
    tag_t bd = FindBodyByName(sbody);
    if (bd == NULL_TAG) { WriteRes(id, false, "err=找不到实体\n"); return; }

    // 1) 调 NxStep.dll 拿最大平面法向（动态加载，改完不用重启 NX）
    EnsurePaths();
    char dll[MAX_PATH];
    sprintf_s(dll, MAX_PATH, "%s", g_queue);
    {
        char *slash = strrchr(dll, '\\');
        if (slash) *slash = 0;                      // 去掉 queue，得到 nx-mcp 目录
    }
    strcat_s(dll, MAX_PATH, "\\NxStep.dll");
    HMODULE h = LoadLibraryA(dll);
    DllGuard _dg(h);
    if (!h) { WriteRes(id, false, "err=加载 NxStep.dll 失败\n"); return; }
    typedef int (*PFN_LFN)(int, char *, int);
    PFN_LFN lfn = (PFN_LFN)GetProcAddress(h, "LargestFaceNormal");
    if (!lfn) { WriteRes(id, false, "err=NxStep.dll 缺 LargestFaceNormal（需重新编译 NxStep）\n"); return; }
    char msg[1024] = {0};
    if (lfn((int)bd, msg, sizeof(msg)) != 0)
    {
        char m[1200];
        sprintf_s(m, 1200, "err=%s\n", msg);
        WriteRes(id, false, m); return;
    }
    // 解析 "nx=(x,y,z) center=(x,y,z) area=.. ftype=.. planar=.. total=.. bestIdx=.."
    double nx = 0, ny = 0, nz = 1, cx = 0, cy = 0, cz = 0, area = 0;
    int ftype = 0, planar = 0, total = 0, bestIdx = -1;
    sscanf_s(msg,
        "nx=(%lf,%lf,%lf) center=(%lf,%lf,%lf) area=%lf ftype=%d planar=%d total=%d bestIdx=%d",
        &nx, &ny, &nz, &cx, &cy, &cz, &area, &ftype, &planar, &total, &bestIdx);
    double nl = sqrt(nx*nx + ny*ny + nz*nz);
    if (nl < 1e-9) { WriteRes(id, false, "err=法向退化\n"); return; }
    nx /= nl; ny /= nl; nz /= nl;
    // 统一朝 +Z（避免摆完后朝下）
    if (nz < 0) { nx = -nx; ny = -ny; nz = -nz; }

    // 2) Rodrigues：把 n 旋到 +Z
    double za[3] = { 0, 0, 1 };
    double kx = ny*za[2] - nz*za[1];
    double ky = nz*za[0] - nx*za[2];
    double kz = nx*za[1] - ny*za[0];
    double kl = sqrt(kx*kx + ky*ky + kz*kz);
    double cosT = nx*za[0] + ny*za[1] + nz*za[2];
    if (cosT > 1.0) cosT = 1.0;
    if (cosT < -1.0) cosT = -1.0;

    double R[3][3] = { {1,0,0},{0,1,0},{0,0,1} };
    if (kl < 1e-9)
    {
        if (cosT < 0) { R[0][0] = -1; R[1][1] = -1; R[2][2] = -1; }
    }
    else
    {
        double ux = kx/kl, uy = ky/kl, uz = kz/kl;
        double c = cosT, s = kl, t = 1.0 - c;
        R[0][0] = t*ux*ux + c;      R[0][1] = t*ux*uy - s*uz;  R[0][2] = t*ux*uz + s*uy;
        R[1][0] = t*ux*uy + s*uz;   R[1][1] = t*uy*uy + c;     R[1][2] = t*uy*uz - s*ux;
        R[2][0] = t*ux*uz - s*uy;   R[2][1] = t*uy*uz + s*ux;  R[2][2] = t*uz*uz + c;
    }

    // 3) 绕面中心旋转：T = T(-c) R T(c)
    double tx = cx - (R[0][0]*cx + R[0][1]*cy + R[0][2]*cz);
    double ty = cy - (R[1][0]*cx + R[1][1]*cy + R[1][2]*cz);
    double tz = cz - (R[2][0]*cx + R[2][1]*cy + R[2][2]*cz);
    double M[12] = {
        R[0][0], R[0][1], R[0][2], tx,
        R[1][0], R[1][1], R[1][2], ty,
        R[2][0], R[2][1], R[2][2], tz
    };

    tag_t objs[1] = { bd };
    int nObj = 1, moveCopy = 1, destLayer = 0, traceCurves = 2, status = 0;
    tag_t copies[1] = { NULL_TAG };
    tag_t traceGroup = NULL_TAG;
    uf5947(M, objs, &nObj, &moveCopy, &destLayer, &traceCurves, copies, &traceGroup, &status);
    if (status != 0)
    {
        char m[256];
        sprintf_s(m, 256, "err=变换失败 status=%d\n", status);
        WriteRes(id, false, m); return;
    }

    // 4) WCS 归绝对
    double org[3] = {0,0,0};
    double ident[9] = {1,0,0, 0,1,0, 0,0,1};
    tag_t mat = NULL_TAG, csys = NULL_TAG;
    if (UF_CSYS_create_matrix(ident, &mat) == 0 && mat != NULL_TAG &&
        UF_CSYS_create_temp_csys(org, mat, &csys) == 0 && csys != NULL_TAG)
        UF_CSYS_set_wcs(csys);

    UF_MODL_update();
    UF_DISP_regenerate_display();

    char payload[640];
    sprintf_s(payload, 640,
        "rotated: maxface_normal_was=(%.4f,%.4f,%.4f)\nmaxface_area=%.2f ftype=%d planar=%d total=%d\npivot=(%.2f,%.2f,%.2f)\n",
        nx, ny, nz, area, ftype, planar, total, cx, cy, cz);
    LogMsg("orientmax: n=(%.3f,%.3f,%.3f) area=%.1f ftype=%d status=%d", nx, ny, nz, area, ftype, status);
    WriteRes(id, true, payload);
}

// 最大面查询（只读，不转）：返回最大面的 UV 中心法向/面积/面心/面类型
static void DoMaxFace(const std::string &body, const char *id)
{
    char sbody[256];
    GetKV(body, "body", sbody, sizeof(sbody), "");
    tag_t bd = FindBodyByName(sbody);
    if (bd == NULL_TAG) { WriteRes(id, false, "err=找不到实体\n"); return; }

    EnsurePaths();
    char dll[MAX_PATH];
    sprintf_s(dll, MAX_PATH, "%s", g_queue);
    {
        char *slash = strrchr(dll, '\\');
        if (slash) *slash = 0;                      // 去掉 queue，得到 nx-mcp 目录
    }
    strcat_s(dll, MAX_PATH, "\\NxStep.dll");
    HMODULE h = LoadLibraryA(dll);
    DllGuard _dg(h);
    if (!h) { WriteRes(id, false, "err=加载 NxStep.dll 失败\n"); return; }
    typedef int (*PFN_LFN)(int, char *, int);
    PFN_LFN lfn = (PFN_LFN)GetProcAddress(h, "LargestFaceNormal");
    if (!lfn) { WriteRes(id, false, "err=NxStep.dll 缺 LargestFaceNormal（需重新编译 NxStep）\n"); return; }
    char msg[1024] = {0};
    if (lfn((int)bd, msg, sizeof(msg)) != 0)
    {
        char m[1200];
        sprintf_s(m, 1200, "err=%s\n", msg);
        WriteRes(id, false, m); return;
    }
    char payload[1200];
    sprintf_s(payload, 1200, "%s\n", msg);
    WriteRes(id, true, payload);
}

// 测厚：薄板件用 t ≈ 2V/A（体积/中面面积），并把体/面积一起返回便于核对
static void DoMeasureThick(const std::string &body, const char *id)
{
    char sbody[256];
    GetKV(body, "body", sbody, sizeof(sbody), "");
    tag_t bd = FindBodyByName(sbody);
    if (bd == NULL_TAG) { WriteRes(id, false, "err=找不到实体\n"); return; }

    // 自动配对测厚：找法向相反（近似平行）的两个面，取投影距离的中位数
    uf_list_p_t faces = NULL;
    if (UF_MODL_ask_body_faces(bd, &faces) != 0 || faces == NULL)
    { WriteRes(id, false, "err=取面失败\n"); return; }
    int nf = 0;
    UF_MODL_ask_list_count(faces, &nf);

    struct FI { tag_t t; double p[3]; double n[3]; };
    std::vector<FI> infos;
    infos.reserve((size_t)nf);
    for (int i = 0; i < nf; i++)
    {
        tag_t f = NULL_TAG;
        UF_MODL_ask_list_item(faces, i, &f);
        double uv[2] = { 0.5, 0.5 }, pt[3] = {0}, du[3] = {0}, dv[3] = {0};
        double duu[3] = {0}, dvv[3] = {0}, nrm[3] = {0}, radii[2] = {0};
        if (UF_MODL_ask_face_props(f, uv, pt, du, dv, duu, dvv, nrm, radii) != 0) continue;
        double ln = sqrt(nrm[0]*nrm[0] + nrm[1]*nrm[1] + nrm[2]*nrm[2]);
        if (ln < 1e-9) continue;
        FI fi;
        fi.t = f;
        fi.p[0] = pt[0]; fi.p[1] = pt[1]; fi.p[2] = pt[2];
        fi.n[0] = nrm[0]/ln; fi.n[1] = nrm[1]/ln; fi.n[2] = nrm[2]/ln;
        infos.push_back(fi);
    }
    UF_MODL_delete_list(&faces);

    std::vector<double> ds;
    int cnt = (int)infos.size();
    for (int i = 0; i < cnt; i++)
    {
        for (int j = i + 1; j < cnt; j++)
        {
            double dot = infos[i].n[0]*infos[j].n[0] + infos[i].n[1]*infos[j].n[1] + infos[i].n[2]*infos[j].n[2];
            if (dot > -0.95) continue;                       // 只要近似反向平行
            double dx = infos[j].p[0] - infos[i].p[0];
            double dy = infos[j].p[1] - infos[i].p[1];
            double dz = infos[j].p[2] - infos[i].p[2];
            double d = fabs(dx*infos[i].n[0] + dy*infos[i].n[1] + dz*infos[i].n[2]);
            if (d > 0.15 && d < 8.0) ds.push_back(d);        // 合理板厚区间
        }
    }

    double t = 0.0, tMin = 0.0, tMax = 0.0;
    int bestCount = 0;
    if (!ds.empty())
    {
        std::sort(ds.begin(), ds.end());
        tMin = ds.front();
        tMax = ds.back();
        // 众数：按 0.02mm 分箱，取出现最多的距离（板面占多数 → 真实料厚）
        std::map<int, int> hist;
        for (size_t k = 0; k < ds.size(); k++)
        {
            int bin = (int)(ds[k] / 0.02 + 0.5);
            hist[bin]++;
        }
        int bestBin = 0;
        for (std::map<int, int>::iterator it = hist.begin(); it != hist.end(); ++it)
        {
            if (it->second > bestCount) { bestCount = it->second; bestBin = it->first; }
        }
        t = bestBin * 0.02;
    }

    char payload[768];
    sprintf_s(payload, 768,
        "faces=%d\npairs=%d\nthickness=%.4f\nthickness_min=%.4f\nthickness_max=%.4f\n",
        cnt, (int)ds.size(), t, tMin, tMax);
    LogMsg("measurethick: faces=%d pairs=%d t=%.4f", cnt, (int)ds.size(), t);
    WriteRes(id, true, payload);
}

// 3x3 对称矩阵 Jacobi 特征分解：A 入参会被破坏，V 返回特征向量（列），d 返回特征值
static void Jacobi3(double A[3][3], double V[3][3], double d[3])
{
    for (int sweep = 0; sweep < 30; sweep++)
    {
        double off = fabs(A[0][1]) + fabs(A[0][2]) + fabs(A[1][2]);
        if (off < 1e-14) break;
        for (int p = 0; p < 2; p++)
        {
            for (int q = p + 1; q < 3; q++)
            {
                if (fabs(A[p][q]) < 1e-16) continue;
                double theta = (A[q][q] - A[p][p]) / (2.0 * A[p][q]);
                double t = (theta >= 0 ? 1.0 : -1.0) / (fabs(theta) + sqrt(theta * theta + 1.0));
                double c = 1.0 / sqrt(t * t + 1.0);
                double s = t * c;
                double app = A[p][p], aqq = A[q][q], apq = A[p][q];
                A[p][p] = app - t * apq;
                A[q][q] = aqq + t * apq;
                A[p][q] = A[q][p] = 0.0;
                for (int k = 0; k < 3; k++)
                {
                    if (k != p && k != q)
                    {
                        double akp = A[k][p], akq = A[k][q];
                        A[k][p] = A[p][k] = c * akp - s * akq;
                        A[k][q] = A[q][k] = s * akp + c * akq;
                    }
                    double vkp = V[k][p], vkq = V[k][q];
                    V[k][p] = c * vkp - s * vkq;
                    V[k][q] = s * vkp + c * vkq;
                }
            }
        }
    }
    d[0] = A[0][0]; d[1] = A[1][1]; d[2] = A[2][2];
}

// 自动判定冲压方向并摆正 WCS：顶点 PCA，最小方差方向 = 板厚方向 = 冲压方向 Z
static void DoAutoOrient(const std::string &body, const char *id)
{
    char sbody[256];
    GetKV(body, "body", sbody, sizeof(sbody), "");
    tag_t bd = FindBodyByName(sbody);
    if (bd == NULL_TAG) { WriteRes(id, false, "err=找不到实体\n"); return; }

    // 收集边端点作为点云
    uf_list_p_t edges = NULL;
    if (UF_MODL_ask_body_edges(bd, &edges) != 0 || edges == NULL)
    { WriteRes(id, false, "err=取边失败\n"); return; }
    int ne = 0;
    UF_MODL_ask_list_count(edges, &ne);
    std::vector<double> P;
    P.reserve((size_t)ne * 6);
    for (int i = 0; i < ne; i++)
    {
        tag_t e = NULL_TAG;
        UF_MODL_ask_list_item(edges, i, &e);
        double v1[3] = {0}, v2[3] = {0};
        int nv = 0;
        if (UF_MODL_ask_edge_verts(e, v1, v2, &nv) == 0)
        {
            if (nv >= 1) { P.push_back(v1[0]); P.push_back(v1[1]); P.push_back(v1[2]); }
            if (nv >= 2) { P.push_back(v2[0]); P.push_back(v2[1]); P.push_back(v2[2]); }
        }
    }
    UF_MODL_delete_list(&edges);
    int n = (int)(P.size() / 3);
    if (n < 8) { WriteRes(id, false, "err=顶点太少，无法判定方向\n"); return; }

    // 均值 + 协方差
    double mx = 0, my = 0, mz = 0;
    for (int i = 0; i < n; i++) { mx += P[3*i]; my += P[3*i+1]; mz += P[3*i+2]; }
    mx /= n; my /= n; mz /= n;
    double C[3][3] = { {0,0,0},{0,0,0},{0,0,0} };
    for (int i = 0; i < n; i++)
    {
        double dx = P[3*i] - mx, dy = P[3*i+1] - my, dz = P[3*i+2] - mz;
        C[0][0] += dx*dx; C[0][1] += dx*dy; C[0][2] += dx*dz;
        C[1][0] += dy*dx; C[1][1] += dy*dy; C[1][2] += dy*dz;
        C[2][0] += dz*dx; C[2][1] += dz*dy; C[2][2] += dz*dz;
    }
    for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) C[a][b] /= n;

    double V[3][3] = { {1,0,0},{0,1,0},{0,0,1} };
    double dv[3] = {0,0,0};
    Jacobi3(C, V, dv);

    // 最小特征值 → 板厚方向
    int imin = 0;
    if (dv[1] < dv[imin]) imin = 1;
    if (dv[2] < dv[imin]) imin = 2;
    double zv[3] = { V[0][imin], V[1][imin], V[2][imin] };
    double zl = sqrt(zv[0]*zv[0] + zv[1]*zv[1] + zv[2]*zv[2]);
    if (zl < 1e-9) { WriteRes(id, false, "err=方向退化\n"); return; }
    zv[0] /= zl; zv[1] /= zl; zv[2] /= zl;
    // 统一朝 +Z（避免朝下）
    if (zv[2] < 0) { zv[0] = -zv[0]; zv[1] = -zv[1]; zv[2] = -zv[2]; }

    // 构造正交基：Z=zv，X 取全局 X 在 Z 法平面上的投影（退化时用全局 Y）
    double gx[3] = { 1, 0, 0 };
    double dot = gx[0]*zv[0] + gx[1]*zv[1] + gx[2]*zv[2];
    double xv[3] = { gx[0] - dot*zv[0], gx[1] - dot*zv[1], gx[2] - dot*zv[2] };
    double xl = sqrt(xv[0]*xv[0] + xv[1]*xv[1] + xv[2]*xv[2]);
    if (xl < 1e-6)
    {
        double gy[3] = { 0, 1, 0 };
        dot = gy[0]*zv[0] + gy[1]*zv[1] + gy[2]*zv[2];
        xv[0] = gy[0] - dot*zv[0]; xv[1] = gy[1] - dot*zv[1]; xv[2] = gy[2] - dot*zv[2];
        xl = sqrt(xv[0]*xv[0] + xv[1]*xv[1] + xv[2]*xv[2]);
        if (xl < 1e-6) { WriteRes(id, false, "err=构造X失败\n"); return; }
    }
    xv[0] /= xl; xv[1] /= xl; xv[2] /= xl;
    // Y = Z × X
    double yv[3] = {
        zv[1]*xv[2] - zv[2]*xv[1],
        zv[2]*xv[0] - zv[0]*xv[2],
        zv[0]*xv[1] - zv[1]*xv[0]
    };

    // 矩阵行优先：X 行、Y 行、Z 行
    double m[9] = {
        xv[0], xv[1], xv[2],
        yv[0], yv[1], yv[2],
        zv[0], zv[1], zv[2]
    };
    // 原点：包围盒中心投影到 Z 方向？这里用点云质心，便于后续居中
    double origin[3] = { mx, my, mz };

    tag_t mat = NULL_TAG;
    if (UF_CSYS_create_matrix(m, &mat) != 0 || mat == NULL_TAG)
    { WriteRes(id, false, "err=创建矩阵失败\n"); return; }
    tag_t csys = NULL_TAG;
    if (UF_CSYS_create_temp_csys(origin, mat, &csys) != 0 || csys == NULL_TAG)
    { WriteRes(id, false, "err=创建坐标系失败\n"); return; }
    if (UF_CSYS_set_wcs(csys) != 0)
    { WriteRes(id, false, "err=设置WCS失败\n"); return; }

    UF_DISP_regenerate_display();
    UF_MODL_update();

    char payload[768];
    sprintf_s(payload, 768,
        "stamp_dir_Z=(%.6f,%.6f,%.6f)\n"
        "origin=(%.4f,%.4f,%.4f)\n"
        "eigenvalues=(%.4f,%.4f,%.4f)\n"
        "points=%d\n",
        zv[0], zv[1], zv[2], origin[0], origin[1], origin[2],
        dv[0], dv[1], dv[2], n);
    LogMsg("autoorient: Z=(%.4f,%.4f,%.4f) npts=%d", zv[0], zv[1], zv[2], n);
    WriteRes(id, true, payload);
}

// WCS 定位：原生实现（原点 + 3x3 姿态矩阵），不依赖任何外挂
static void DoWcsOrient(const std::string &body, const char *id)
{
    char sx[32], sy[32], sz[32];
    GetKV(body, "x", sx, sizeof(sx), "0");
    GetKV(body, "y", sy, sizeof(sy), "0");
    GetKV(body, "z", sz, sizeof(sz), "0");
    double origin[3] = { atof(sx), atof(sy), atof(sz) };

    double m[9] = { 1,0,0, 0,1,0, 0,0,1 };   // 默认绝对坐标系
    for (int i = 0; i < 9; i++)
    {
        char k[8], v[32];
        sprintf_s(k, sizeof(k), "m%d", i);
        GetKV(body, k, v, sizeof(v), "");
        if (v[0]) m[i] = atof(v);
    }

    tag_t mat = NULL_TAG;
    if (UF_CSYS_create_matrix(m, &mat) != 0 || mat == NULL_TAG)
    { WriteRes(id, false, "err=创建矩阵失败\n"); return; }

    tag_t csys = NULL_TAG;
    if (UF_CSYS_create_temp_csys(origin, mat, &csys) != 0 || csys == NULL_TAG)
    { WriteRes(id, false, "err=创建坐标系失败\n"); return; }

    if (UF_CSYS_set_wcs(csys) != 0)
    { WriteRes(id, false, "err=设置WCS失败\n"); return; }

    UF_DISP_regenerate_display();
    UF_MODL_update();
    char payload[512];
    sprintf_s(payload, 512,
        "wcs_origin=(%.4f,%.4f,%.4f)\nmatrix=[%.3f %.3f %.3f; %.3f %.3f %.3f; %.3f %.3f %.3f]\n",
        origin[0], origin[1], origin[2],
        m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8]);
    LogMsg("wcsorient: origin=(%.3f,%.3f,%.3f)", origin[0], origin[1], origin[2]);
    WriteRes(id, true, payload);
}

// 显示一步式展开轮廓（调 NxStep.dll 的 ShowProfile）
static void DoShowProfile(const std::string &body, const char *id)
{
    char sfeat[64];
    GetKV(body, "feature", sfeat, sizeof(sfeat), "");
    tag_t f = NULL_TAG;
    if (sfeat[0]) f = (tag_t)atoi(sfeat);

    if (f == NULL_TAG)
    {
        tag_t part = UF_PART_ask_display_part();
        tag_t obj = NULL_TAG;
        while (part != NULL_TAG &&
               UF_OBJ_cycle_objs_in_part(part, UF_feature_type, &obj) == 0 && obj != NULL_TAG)
        {
            char *ft = NULL;
            if (UF_MODL_ask_feat_type(obj, &ft) == 0 && ft)
            {
                if (_strnicmp(ft, "Onestep", 7) == 0) f = obj;   // 取最后一个
                UF_free(ft);
            }
        }
    }
    if (f == NULL_TAG) { WriteRes(id, false, "err=找不到一步式特征\n"); return; }

    EnsurePaths();
    char dll[MAX_PATH];
    sprintf_s(dll, MAX_PATH, "%s", g_queue);
    char *slash = strrchr(dll, '\\');
    if (slash) *slash = 0;
    strcat_s(dll, MAX_PATH, "\\NxStep.dll");
    HMODULE h = LoadLibraryA(dll);
    DllGuard _dg(h);
    if (!h) { WriteRes(id, false, "err=加载 NxStep.dll 失败\n"); return; }
    typedef int (*PFN_ShowProfile)(int, char *, int);
    PFN_ShowProfile fn = (PFN_ShowProfile)GetProcAddress(h, "ShowProfile");
    if (!fn) { WriteRes(id, false, "err=NxStep.dll 缺 ShowProfile\n"); return; }

    char msg[512] = {0};
    int rc = fn((int)f, msg, sizeof(msg));
    if (rc == 0)
    {
        UF_MODL_update();
        FitView();
        char payload[640];
        sprintf_s(payload, 640, "feature=%d\n%s\n", (int)f, msg);
        LogMsg("showprofile: feat=%d %s", (int)f, msg);
        WriteRes(id, true, payload);
    }
    else
    {
        char payload[640];
        sprintf_s(payload, 640, "err=%s\n", msg);
        WriteRes(id, false, payload);
    }
}

// 单独显示轮廓：把部件内所有曲线/样条集中到指定图层并强制显示

// 轮廓后处理（手册 4.6）：外轮廓移除参数 + 186色 + 线宽One；clean=1 删内部线与片体
static void DoOutlineFix(const std::string &body, const char *id)
{
    char sclean[16];
    GetKV(body, "clean", sclean, sizeof(sclean), "1");
    EnsurePaths();
    char dll[MAX_PATH];
    sprintf_s(dll, MAX_PATH, "%s", g_queue);
    char *slash = strrchr(dll, '\\');
    if (slash) *slash = 0;
    strcat_s(dll, MAX_PATH, "\\NxStep.dll");
    HMODULE h = LoadLibraryA(dll);
    DllGuard _dg(h);
    if (!h) { WriteRes(id, false, "err=加载 NxStep.dll 失败\n"); return; }
    typedef int (*PFN_OPP)(int, char *, int);
    PFN_OPP fn = (PFN_OPP)GetProcAddress(h, "OutlinePostProc");
    if (!fn) { WriteRes(id, false, "err=NxStep.dll 缺 OutlinePostProc\n"); return; }

    char msg[1024] = {0};
    int rc = fn(atoi(sclean), msg, sizeof(msg));
    if (rc == 0)
    {
        UF_MODL_update();
        FitView();
        char payload[1200];
        sprintf_s(payload, 1200, "ok=1;%s\n", msg);
        WriteRes(id, true, payload);
    }
    else
    {
        char payload[1200];
        sprintf_s(payload, 1200, "err=rc=%d;%s\n", rc, msg);
        WriteRes(id, false, payload);
    }
}

static void DoShowOutline(const std::string &body, const char *id)
{
    char slayer[16], scolor[16], swidth[16];
    GetKV(body, "layer", slayer, sizeof(slayer), "200");
    GetKV(body, "color", scolor, sizeof(scolor), "186");    // 手册 4.6：轮廓 186 色
    GetKV(body, "width", swidth, sizeof(swidth), "1");      // 手册 4.6：线宽 One（UF_OBJ_WIDTH_1）
    int layer = atoi(slayer);
    int color = atoi(scolor);
    int width = atoi(swidth);

    tag_t part = UF_PART_ask_display_part();
    if (part == NULL_TAG) { WriteRes(id, false, "err=没有部件\n"); return; }

    int nLine = 0, nSpline = 0;
    std::vector<tag_t> curves;
    tag_t obj = NULL_TAG;
    while (UF_OBJ_cycle_objs_in_part(part, UF_line_type, &obj) == 0 && obj != NULL_TAG)
    { curves.push_back(obj); nLine++; }
    obj = NULL_TAG;
    while (UF_OBJ_cycle_objs_in_part(part, UF_spline_type, &obj) == 0 && obj != NULL_TAG)
    { curves.push_back(obj); nSpline++; }

    int nStyled = 0;
    for (size_t i = 0; i < curves.size(); i++)
    {
        UF_OBJ_set_layer(curves[i], layer);
        UF_OBJ_set_blank_status(curves[i], UF_OBJ_NOT_BLANKED);
        // 颜色 + 线宽（手册 4.6：186 色 + One 线宽，DWG 继承显示属性）
        if (color >= 0) UF_OBJ_set_color(curves[i], color);
        if (width >= 0) UF_OBJ_set_line_width(curves[i], width);
        nStyled++;
    }
    UF_DISP_regenerate_display();
    UF_MODL_update();
    FitView();

    char payload[512];
    sprintf_s(payload, 512, "lines=%d\nsplines=%d\nmoved_to_layer=%d\ncolor=%d\nwidth=%d\nstyled=%d\n",
              nLine, nSpline, layer, color, width, nStyled);
    LogMsg("showoutline: lines=%d splines=%d -> layer %d color=%d width=%d",
           nLine, nSpline, layer, color, width);
    WriteRes(id, true, payload);
}

// 列特征类型/关联面数/参数/名字（用于看清别人做了什么特征）
static void DoFeatDetail(const char *id)
{
    tag_t part = UF_PART_ask_display_part();
    std::vector<std::string> lines;
    int count = 0;
    tag_t obj = NULL_TAG;

    // 需要读一步式参数时才加载 NxStep.dll
    HMODULE hStep = NULL;
    typedef int (*PFN_DumpOnestep)(int, char *, int);
    PFN_DumpOnestep dumpFn = NULL;

    if (part != NULL_TAG)
    {
        while (UF_OBJ_cycle_objs_in_part(part, UF_feature_type, &obj) == 0 && obj != NULL_TAG)
        {
            char nm[256] = {0};
            UF_OBJ_ask_name(obj, nm);
            char *ftype = NULL;
            if (UF_MODL_ask_feat_type(obj, &ftype) != 0) ftype = NULL;
            const char *ts = ftype ? ftype : "?";

            // 关联面数
            int nf = 0;
            uf_list_p_t fl = NULL;
            if (UF_MODL_ask_feat_faces(obj, &fl) == 0 && fl != NULL)
            {
                UF_MODL_ask_list_count(fl, &nf);
                UF_MODL_delete_list(&fl);
            }

            // 参数
            char extra[768] = {0};
            if (_strnicmp(ts, "OFFSET", 6) == 0)
            {
                char *val = NULL;
                if (UF_MODL_ask_offset_parms(obj, 0, &val) == 0 && val != NULL)
                {
                    sprintf_s(extra, 768, "offset=%s", val);
                    UF_free(val);
                }
            }
            else if (_stricmp(ts, "Onestep Unform") == 0)
            {
                if (!dumpFn)
                {
                    EnsurePaths();
                    char dll[MAX_PATH];
                    sprintf_s(dll, MAX_PATH, "%s", g_queue);
                    char *slash = strrchr(dll, '\\');
                    if (slash) *slash = 0;
                    strcat_s(dll, MAX_PATH, "\\NxStep.dll");
                    hStep = LoadLibraryA(dll);
                    if (hStep) dumpFn = (PFN_DumpOnestep)GetProcAddress(hStep, "DumpOnestep");
                }
                if (dumpFn)
                {
                    char buf[640] = {0};
                    if (dumpFn((int)obj, buf, 640) == 0) sprintf_s(extra, 768, "%s", buf);
                    else sprintf_s(extra, 768, "dump_failed");
                }
                else sprintf_s(extra, 768, "NxStep.dll unavailable");
            }

            char line[1400];
            sprintf_s(line, 1400, "f%d|tag=%d|type=%s|faces=%d|%s|name=%s\n",
                      count, (int)obj, ts, nf, extra, nm);
            lines.push_back(line);
            if (ftype) UF_free(ftype);
            count++;
        }
    }
    std::string payload = "count=" + std::to_string(count) + "\n";
    for (size_t i = 0; i < lines.size(); i++) payload += lines[i];
    WriteRes(id, true, payload.c_str());
}

// ================= 通用分析命令转发（NxAnalyze.dll） =================
// 用途：以后新增检测/分析类命令只改 NxAnalyze.cpp 重编译 NxAnalyze.dll 即可，
//       不用再动主桥、不用重启 NX。命令格式：
//         op=analyze
//         fn=<导出名>         例：CurvatureComb / Zebra / ContinuityCheck ...
//         其余 k=v 原样透传给该导出函数
// 导出函数统一签名：int fn(const char* args, char* msg, int msgLen)

// SEH 保护壳：NX 的 UF/NXOpen API 在参数非法时常常直接抛访问违例（AV），
// 而不是返回错误码。若不拦截，NX 会弹出"内部错误：内存访问违例"模态框并
// 卡死整个桥接（定时器不再触发），只能 taskkill 重启。
// 这里用 __try/__except 兜住结构化异常，让命令返回错误码而不是拖死 NX。
// 注意：__try 不能出现在需要对象展开的函数里(C2712)，所以单独放一个纯 POD 函数。
typedef int (*PFN_ANALYZE_G)(const char *, char *, int);
static int CallAnalyzeGuarded(PFN_ANALYZE_G fn, const char *args, char *msg,
                              int msgLen, unsigned long *pCode)
{
    __try
    {
        return fn(args, msg, msgLen);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        *pCode = GetExceptionCode();
        return -9999;
    }
}

static void DoAnalyze(const std::string &body, const char *id)
{
    char sfn[128];
    GetKV(body, "fn", sfn, sizeof(sfn), "");
    if (!sfn[0]) { WriteRes(id, false, "err=analyze 缺 fn=\n"); return; }

    EnsurePaths();
    char dll[MAX_PATH];
    sprintf_s(dll, MAX_PATH, "%s", g_queue);
    char *slash = strrchr(dll, '\\');
    if (slash) *slash = 0;
    strcat_s(dll, MAX_PATH, "\\NxAnalyze.dll");

    HMODULE h = LoadLibraryA(dll);
    DllGuard _dg(h);
    if (!h)
    {
        char e[600];
        sprintf_s(e, 600, "err=加载 NxAnalyze.dll 失败(err=%lu): %s\n", GetLastError(), dll);
        WriteRes(id, false, e);
        return;
    }
    typedef int (*PFN_ANALYZE)(const char *, char *, int);
    PFN_ANALYZE fn = (PFN_ANALYZE)GetProcAddress(h, sfn);
    if (!fn)
    {
        char e[300];
        sprintf_s(e, 300, "err=NxAnalyze.dll 缺导出 %s\n", sfn);
        WriteRes(id, false, e);
        return;
    }

    static char msg[16384];
    msg[0] = 0;
    unsigned long avCode = 0;
    int rc = CallAnalyzeGuarded((PFN_ANALYZE_G)fn, body.c_str(), msg, (int)sizeof(msg), &avCode);

    if (rc == -9999)
    {
        // 捕获到结构化异常：不是 NX 逻辑错误，而是访问违例/除零等硬崩溃
        LogMsg("analyze %s CRASH code=0x%08lX (已拦截，NX 未崩溃)", sfn, avCode);
        char e[400];
        sprintf_s(e, 400,
                  "err=命令 %s 触发结构化异常 code=0x%08lX（参数或对象类型不合法，已拦截，NX 未崩溃）\n",
                  sfn, avCode);
        WriteRes(id, false, e);
        return;
    }

    // 结果压成单行，避免客户端按行解析 key=value 时被打散
    std::string info(msg);
    for (size_t i = 0; i < info.size(); i++)
    {
        if (info[i] == '\r') { info.erase(i, 1); i--; }
        else if (info[i] == '\n') { info.replace(i, 1, " | "); i += 2; }
    }

    LogMsg("analyze %s rc=%d: %s", sfn, rc, info.c_str());
    if (rc == 0)
    {
        UF_MODL_update();
        FitView();
        std::string payload = "info=" + info + "\n";
        WriteRes(id, true, payload.c_str());
    }
    else
    {
        std::string payload = "err=" + info + "\n";
        WriteRes(id, false, payload.c_str());
    }
}

static void ProcessOneImpl(const char *fileName, const char *id)
{
    char path[MAX_PATH];
    sprintf_s(path, MAX_PATH, "%s\\%s", g_queue, fileName);
    FILE *f = fopen(path, "rb");
    if (!f) return;    char buf[4096] = {0};
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    std::string body(buf);

    char op[64];
    GetKV(body, "op", op, sizeof(op), "");

    if (_stricmp(op, "block") == 0) DoBlock(body, id);
    else if (_stricmp(op, "cyl") == 0) DoCyl(body, id);
    else if (_stricmp(op, "ring") == 0) DoRing(body, id);
    else if (_stricmp(op, "del") == 0) DoDel(body, id);
    else if (_stricmp(op, "blend") == 0) DoBlend(body, id);
    else if (_stricmp(op, "unite") == 0) DoUnite(body, id);
    else if (_stricmp(op, "revolve") == 0) DoRevolve(body, id);
    else if (_stricmp(op, "torus") == 0) DoTorus(body, id);
    else if (_stricmp(op, "profile") == 0) DoProfileExtrude(body, id);
    else if (_stricmp(op, "hole") == 0) DoHole(body, id);
    else if (_stricmp(op, "chamfer") == 0) DoChamfer(body, id);
    else if (_stricmp(op, "grid") == 0) DoThruCurves(body, id);
    else if (_stricmp(op, "line") == 0) DoCurveLine(body, id);
    else if (_stricmp(op, "spline") == 0) DoSpline(body, id);
    else if (_stricmp(op, "offcurve") == 0) DoOffsetCurve(body, id);
    else if (_stricmp(op, "bridge") == 0) DoBridge(body, id);
    else if (_stricmp(op, "shell") == 0) DoShell(body, id);
    else if (_stricmp(op, "mirror") == 0) DoMirrorBody(body, id);
    else if (_stricmp(op, "trimbody") == 0) DoTrimBody(body, id);
    else if (_stricmp(op, "sew") == 0) DoSew(body, id);
    else if (_stricmp(op, "thicken") == 0) DoThicken(body, id);
    else if (_stricmp(op, "array") == 0) DoArray(body, id);
    else if (_stricmp(op, "carray") == 0) DoCArray(body, id);
    else if (_stricmp(op, "sweep") == 0) DoSweep(body, id);
    else if (_stricmp(op, "open") == 0) DoOpen(body, id);
    else if (_stricmp(op, "newpart") == 0) DoNewPart(body, id);
    else if (_stricmp(op, "save") == 0) DoSave(id);
    else if (_stricmp(op, "fit") == 0) DoFit(id);
    else if (_stricmp(op, "status") == 0) DoStatus(id);
    else if (_stricmp(op, "features") == 0) DoFeatures(id);
    else if (_stricmp(op, "featdetail") == 0) DoFeatDetail(id);
    else if (_stricmp(op, "showoutline") == 0) DoShowOutline(body, id);
    else if (_stricmp(op, "showprofile") == 0) DoShowProfile(body, id);
    else if (_stricmp(op, "outlinefix") == 0) DoOutlineFix(body, id);
    else if (_stricmp(op, "wcsorient") == 0) DoWcsOrient(body, id);
    else if (_stricmp(op, "autoorient") == 0) DoAutoOrient(body, id);
    else if (_stricmp(op, "importstep") == 0) DoImportStep(body, id);
    else if (_stricmp(op, "measurethick") == 0) DoMeasureThick(body, id);
    else if (_stricmp(op, "orientpart") == 0) DoOrientPart(body, id);
    else if (_stricmp(op, "orientmax") == 0) DoOrientMax(body, id);
    else if (_stricmp(op, "maxface") == 0) DoMaxFace(body, id);
    else if (_stricmp(op, "closepart") == 0) DoClosePart(id);
    else if (_stricmp(op, "subtract") == 0) DoSubtract(body, id);
    else if (_stricmp(op, "bodies") == 0) DoBodies(body, id);
    else if (_stricmp(op, "bodyinfo") == 0) DoBodyInfo(body, id);
    else if (_stricmp(op, "delbody") == 0) DoDelBody(body, id);
    else if (_stricmp(op, "density") == 0) DoDensity(body, id);
    else if (_stricmp(op, "move") == 0) DoMove(body, id);
    else if (_stricmp(op, "extrude") == 0) DoExtrude(body, id);
    else if (_stricmp(op, "mirrorbody") == 0) DoMirrorB2(body, id);
    else if (_stricmp(op, "isetlinear") == 0) DoIsetLinear(body, id);
    else if (_stricmp(op, "isetcircular") == 0) DoIsetCircular(body, id);
    else if (_stricmp(op, "drawing") == 0) DoStepCall4(body, id, "CreateDrawingSheet", 0);
    else if (_stricmp(op, "baseview") == 0) DoStepCall4(body, id, "CreateBaseView", 1);
    else if (_stricmp(op, "viewproj") == 0) DoStepCall4(body, id, "CreateProjectedView", 2);
    else if (_stricmp(op, "centerview") == 0) DoStepCall4(body, id, "CenterView", 4);
    else if (_stricmp(op, "exportdwg") == 0) DoStepCall4(body, id, "ExportDwg", 3);
    else if (_stricmp(op, "extract_all") == 0) DoExtractAll(body, id);
    else if (_stricmp(op, "extract_chain") == 0) DoExtractChain(body, id);
    else if (_stricmp(op, "offsetsheet") == 0) DoOffsetSheet(body, id);
    else if (_stricmp(op, "onestep") == 0) DoOnestep(body, id);
    else if (_stricmp(op, "analyze") == 0) DoAnalyze(body, id);
    else WriteRes(id, false, "err=unknown op\n");
    DeleteFileA(path);
}

// 只接管硬件级崩溃（访问违例等），放过 C++ 异常（0xE06D7363）以免破坏 EH 语义
static int CrashFilter(unsigned long code)
{
    switch (code)
    {
    case EXCEPTION_ACCESS_VIOLATION:
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
    case EXCEPTION_DATATYPE_MISALIGNMENT:
    case EXCEPTION_ILLEGAL_INSTRUCTION:
    case EXCEPTION_IN_PAGE_ERROR:
    case EXCEPTION_INT_DIVIDE_BY_ZERO:
    case EXCEPTION_PRIV_INSTRUCTION:
    case EXCEPTION_STACK_OVERFLOW:
    case EXCEPTION_GUARD_PAGE:
    case EXCEPTION_FLT_DIVIDE_BY_ZERO:
        return EXCEPTION_EXECUTE_HANDLER;
    default:
        return EXCEPTION_CONTINUE_SEARCH;
    }
}

// 兜底：任何一条命令把 NX 干崩，都只让这条命令失败，不拖死整个桥接
static void ProcessOne(const char *fileName, const char *id)
{
    unsigned long code = 0;
    __try
    {
        ProcessOneImpl(fileName, id);
    }
    __except (code = GetExceptionCode(), CrashFilter(code))
    {
        char e[400];
        sprintf_s(e, 400,
                  "err=命令触发结构化异常 code=0x%08lX（已拦截，NX 未崩溃；多半是对象类型或参数不对）\n",
                  code);
        WriteRes(id, false, e);
        char p[MAX_PATH];
        sprintf_s(p, MAX_PATH, "%s\\%s", g_queue, fileName);
        DeleteFileA(p);
    }
}

static void PollQueue()
{
    if (InterlockedExchange(&g_busy, 1) != 0) return;
    WIN32_FIND_DATAA fd;
    char pattern[MAX_PATH];
    sprintf_s(pattern, MAX_PATH, "%s\\cmd-*.txt", g_queue);
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE)
    {
        do
        {
            // 文件名：cmd-<id>.txt
            char id[128] = {0};
            const char *p = fd.cFileName + 4;
            const char *dot = strrchr(p, '.');
            size_t len = dot ? (size_t)(dot - p) : strlen(p);
            if (len >= sizeof(id)) len = sizeof(id) - 1;
            memcpy(id, p, len);
            id[len] = 0;
            ProcessOne(fd.cFileName, id);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    InterlockedExchange(&g_busy, 0);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_TIMER)
    {
        PollQueue();
        return 0;
    }
    if (msg == WM_DESTROY) return 0;
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static void StartBridge()
{
    EnsurePaths();
    LogMsg("ufsta entered");

    WNDCLASSA wc = {0};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "NxMcpBridgeWnd";
    RegisterClassA(&wc);

    g_wnd = CreateWindowExA(0, "NxMcpBridgeWnd", "nx-mcp", 0, 0, 0, 0, 0,
                            HWND_MESSAGE, NULL, wc.hInstance, NULL);
    if (!g_wnd)
    {
        LogMsg("CreateWindowEx failed: %lu", GetLastError());
        return;
    }
    SetTimer(g_wnd, 1, 50, NULL);

    char p2[MAX_PATH];
    sprintf_s(p2, MAX_PATH, "%s\\..\\bridge-v2.json", g_queue);
    FILE *f = NULL;
    fopen_s(&f, p2, "w");
    if (f)
    {
        fprintf(f, "{\"impl\":\"cpp_native\",\"pid\":%lu,\"protocol_version\":1}\n", GetCurrentProcessId());
        fclose(f);
    }
    LogMsg("bridge started, queue=%s", g_queue);
}

extern "C" __declspec(dllexport) void ufsta(char *param, int *retcod, int param_len)
{
    *retcod = 0;
    StartBridge();
}

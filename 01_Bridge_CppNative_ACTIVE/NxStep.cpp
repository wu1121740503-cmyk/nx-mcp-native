// NxStep.dll —— 一步式可成型性分析（NXOpen BodyDes），由 NxMcpBridge 运行时 LoadLibrary 调用。
// 独立成 DLL 的原因：NXOpen 静态链接进 startup DLL 会让 ufsta 的定时器失效，NX 起来但桥不动。
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "NxPaths.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <uf.h>
#include <uf_eval.h>
#include <uf_modl.h>
#include <uf_modl_sweep.h>
#include <uf_part.h>
#include <uf_obj.h>
#include <uf_draw.h>
#include <vector>


#include <NXOpen/Features_RemoveParametersBuilder.hxx>
#include <NXOpen/DisplayManager.hxx>
#include <NXOpen/SelectNXObjectList.hxx>
#include <NXOpen/CurveCollection.hxx>
#include <NXOpen/Curve.hxx>
#include <NXOpen/BodyCollection.hxx>

#include <NXOpen/DisplayableObject.hxx>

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
#include <NXOpen/Features_FeatureCollection.hxx>
#include <NXOpen/Features_ExtractFaceBuilder.hxx>
#include <NXOpen/ScRuleFactory.hxx>
#include <NXOpen/Features_ExtrudeBuilder.hxx>
#include <NXOpen/GeometricUtilities_Limits.hxx>
#include <NXOpen/GeometricUtilities_Extend.hxx>
#include <NXOpen/GeometricUtilities_BooleanOperation.hxx>
#include <NXOpen/Expression.hxx>
#include <NXOpen/FaceDumbRule.hxx>
#include <NXOpen/CurveDumbRule.hxx>
#include <NXOpen/EdgeDumbRule.hxx>
#include <NXOpen/EdgeChainRule.hxx>
#include <NXOpen/FaceTangentRule.hxx>
#include <NXOpen/SelectionIntentRule.hxx>
#include <NXOpen/ScCollector.hxx>
#include <NXOpen/ScCollectorCollection.hxx>
#include <NXOpen/Face.hxx>
#include <NXOpen/Edge.hxx>
#include <NXOpen/Section.hxx>
#include <NXOpen/SectionCollection.hxx>
#include <NXOpen/GeometricUtilities_SimpleDraft.hxx>
#include <NXOpen/GeometricUtilities_MultiDraft.hxx>
#include <NXOpen/Direction.hxx>
#include <NXOpen/DirectionCollection.hxx>
#include <NXOpen/Features_OffsetSurfaceBuilder.hxx>
#include <NXOpen/NXString.hxx>
#include <NXOpen/DexManager.hxx>
#include <NXOpen/Step214Importer.hxx>
#include <NXOpen/GeometricUtilities_FaceSetOffset.hxx>
#include <NXOpen/GeometricUtilities_FaceSetOffsetList.hxx>
#include <NXOpen/GeometricUtilities_FaceSetOffsetCollection.hxx>
#include <NXOpen/FaceBodyRule.hxx>
#include <NXOpen/Direction.hxx>
#include <NXOpen/DirectionCollection.hxx>
#include <NXOpen/ugmath.hxx>
#include <NXOpen/SmartObject.hxx>
#include <NXOpen/Drawings_DraftingDrawingSheetCollection.hxx>
#include <NXOpen/Drawings_DraftingDrawingSheet.hxx>

// surface: 0=inner 1=middle 2=outer ; process: 0=整体展开 1=中间展开 ; objectType: 0=实体 1=面/片体
// displayFlatten: 1=特征自绘"展平形状"（界面默认勾选）0=关掉自绘，只由调用方建轮廓曲线
//   自绘 + 调用方曲线会叠成两条轮廓，所以工具里要传 0
static int RunOnestepCore(
    int bodyTag, double thick, int process, int surface, int objectType, int fixBase,
    int displayFlatten, const int *constraintEdges, int constraintCount, char *msg, int msgLen)
{
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;
    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        NXOpen::TaggedObject *to = NXOpen::NXObjectManager::Get((tag_t)bodyTag);
        NXOpen::Body *nb = dynamic_cast<NXOpen::Body *>(to);
        if (!nb) { sprintf_s(msg, (size_t)msgLen, "无法转换为 NXOpen Body"); return -2; }

        NXOpen::BodyDes::OnestepUnformBuilder *b =
            work->OnestepUnforms()->CreateOnestepBuilder(NULL);
        if (!b) { sprintf_s(msg, (size_t)msgLen, "创建 OnestepUnformBuilder 失败"); return -3; }

        b->SetObjectType(objectType == 1
            ? NXOpen::BodyDes::OnestepUnformBuilder::ObjectFace
            : NXOpen::BodyDes::OnestepUnformBuilder::ObjectSolid);
        if (objectType == 1 && constraintCount > 0)
        {
            NXOpen::ScCollector *region = b->UnformRegion();
            auto faces = nb->GetFaces();
            if (!region || faces.empty()) { b->Destroy(); return -13; }
            auto rule = work->ScRuleFactory()->CreateRuleFaceDumb(faces);
            region->ReplaceRules({rule}, false);
        }
        else if (objectType == 1)
        {
            // 对象类型=面：展开区域走 UnformRegion，且选择意图用“相切面”
            // （种子面取片体第一张面，相切规则自动扩展到整片）
            // 与 journal 一致：取一个种子面 + 相切规则 + ReplaceRules
            tag_t seedTag = NULL_TAG;
            uf_list_p_t fl = NULL;
            if (UF_MODL_ask_body_faces((tag_t)bodyTag, &fl) == 0 && fl != NULL)
            {
                int nf2 = 0;
                UF_MODL_ask_list_count(fl, &nf2);
                if (nf2 > 0) UF_MODL_ask_list_item(fl, 0, &seedTag);
                UF_MODL_delete_list(&fl);
            }
            if (seedTag == NULL_TAG) { b->Destroy(); sprintf_s(msg, (size_t)msgLen, "取种子面失败"); return -10; }
            NXOpen::Face *seed = dynamic_cast<NXOpen::Face *>(NXOpen::NXObjectManager::Get(seedTag));
            if (!seed) { b->Destroy(); sprintf_s(msg, (size_t)msgLen, "种子面转换失败"); return -11; }

            std::vector<NXOpen::Face *> bFaces;
            NXOpen::SelectionIntentRuleOptions *opt = work->ScRuleFactory()->CreateRuleOptions();
            if (opt) opt->SetSelectedFromInactive(false);
            NXOpen::FaceTangentRule *trule =
                work->ScRuleFactory()->CreateRuleFaceTangent(seed, bFaces, 0.5, opt);
            if (!trule) { b->Destroy(); sprintf_s(msg, (size_t)msgLen, "相切规则失败"); return -12; }

            std::vector<NXOpen::SelectionIntentRule *> rr;
            rr.push_back(trule);
            NXOpen::ScCollector *reg = b->UnformRegion();
            if (!reg) { b->Destroy(); sprintf_s(msg, (size_t)msgLen, "UnformRegion 为空"); return -13; }
            reg->ReplaceRules(rr, false);
        }
        else
        {
            b->SetUnfoldSolid(nb);
        }
        b->SetProcessType(process == 1
            ? NXOpen::BodyDes::OnestepUnformBuilder::ProcessIntermediateUnform
            : NXOpen::BodyDes::OnestepUnformBuilder::ProcessEntireUnform);
        b->SetSurfaceType(surface == 2
            ? NXOpen::BodyDes::OnestepUnformBuilder::SurfaceOuter
            : surface == 0
                ? NXOpen::BodyDes::OnestepUnformBuilder::SurfaceInner
                : NXOpen::BodyDes::OnestepUnformBuilder::SurfaceMiddle);
        if (constraintCount > 0) b->SetInferThickness(false);
        b->SetThickness(thick);
        // 材料参数（mm-N-MPa-吨制，普通钢）：不设会导致网格/求解失败
        b->SetMaterialPropertyE(210000.0);
        b->SetMaterialPropertyDensity(7.85e-9);
        b->SetMaterialPropertyPoisson(0.30);
        b->SetMaterialPropertyYieldStress(200.0);
        b->SetMaterialPropertyN(0.20);
        b->SetMaterialPropertyK(500.0);
        b->SetMaterialPropertyInitialStrain(0.0);
        b->SetMaterialPropertyF(0.0);
        b->SetMaterialPropertyR0(1.0);
        b->SetMaterialPropertyR45(1.0);
        b->SetMaterialPropertyR90(1.0);

        // 与界面一致：约束类型“点到点”
        b->SetConstraintType(NXOpen::BodyDes::OnestepUnformBuilder::ConstraintPointToPoint);

        // 固定基准面：找偏置片体上法向≈+Z 的最高平面，取其所有边做 CurveToCurve 约束
        int fixedEdges = 0;
        if (constraintCount > 0)
        {
            std::vector<int> rdu, rdt, idx, ctype, cnu, cnt;
            std::vector<NXOpen::TaggedObject *> cfu, cft;
            std::vector<NXOpen::Point *> pfu, pft;
            std::vector<double> spu, spt;
            for (int i = 0; i < constraintCount; ++i)
            {
                auto edge = dynamic_cast<NXOpen::Edge *>(NXOpen::NXObjectManager::Get((tag_t)constraintEdges[i]));
                double start[3] = {}, end[3] = {};
                int vertices = 0;
                bool valid = edge && UF_MODL_ask_edge_verts(edge->Tag(), start, end, &vertices) == 0;
                if (valid && vertices == 0)
                {
                    // An unseamed circular edge has no topological vertex but still has a valid start parameter.
                    UF_EVAL_p_t evaluator = NULL;
                    valid = UF_EVAL_initialize(edge->Tag(), &evaluator) == 0 && evaluator;
                    if (valid)
                    {
                        double limits[2] = {}, derivatives[3] = {};
                        valid = UF_EVAL_ask_limits(evaluator, limits) == 0 &&
                            UF_EVAL_evaluate(evaluator, 0, limits[0], start, derivatives) == 0;
                    }
                    if (evaluator) UF_EVAL_free(evaluator);
                }
                if (!valid)
                {
                    b->Destroy();
                    sprintf_s(msg, (size_t)msgLen, "无效的一步式约束边 Tag=%d", constraintEdges[i]);
                    return -14;
                }
                rdu.push_back(1); rdt.push_back(0); idx.push_back(i);
                ctype.push_back(0); cnu.push_back(1); cnt.push_back(0);
                cfu.push_back(edge); pfu.push_back(NULL); pft.push_back(NULL);
                spu.insert(spu.end(), start, start + 3);
                spt.insert(spt.end(), 3, 0.0);
            }
            b->SetConstraintType(NXOpen::BodyDes::OnestepUnformBuilder::ConstraintCurveToCurve);
            b->SetConstraintInformation(false, rdu, rdt, idx, ctype, cnu, cnt, cfu, cft, pfu, pft, spu, spt);
            fixedEdges = constraintCount;
        }
        else if (fixBase)
        {
            uf_list_p_t fcs = NULL;
            if (UF_MODL_ask_body_faces((tag_t)bodyTag, &fcs) == 0 && fcs != NULL)
            {
                int nfc = 0;
                UF_MODL_ask_list_count(fcs, &nfc);
                tag_t bestFace = NULL_TAG;
                double bestArea = -1.0e30;
                // 选“面积最大”的平面：用面边界的包围盒近似面积（不限朝向）
                for (int i = 0; i < nfc; i++)
                {
                    tag_t f = NULL_TAG;
                    UF_MODL_ask_list_item(fcs, i, &f);
                    uf_list_p_t fe0 = NULL;
                    if (UF_MODL_ask_face_edges(f, &fe0) != 0 || fe0 == NULL) continue;
                    int ne0 = 0;
                    UF_MODL_ask_list_count(fe0, &ne0);
                    double xmin = 1e30, ymin = 1e30, zmin = 1e30;
                    double xmax = -1e30, ymax = -1e30, zmax = -1e30;
                    for (int k = 0; k < ne0; k++)
                    {
                        tag_t e = NULL_TAG;
                        UF_MODL_ask_list_item(fe0, k, &e);
                        double p1[3] = {0}, p2[3] = {0};
                        int nv = 0;
                        if (UF_MODL_ask_edge_verts(e, p1, p2, &nv) != 0) continue;
                        for (int q = 0; q < nv && q < 2; q++)
                        {
                            const double *pp = (q == 0) ? p1 : p2;
                            if (pp[0] < xmin) xmin = pp[0];
                            if (pp[1] < ymin) ymin = pp[1];
                            if (pp[2] < zmin) zmin = pp[2];
                            if (pp[0] > xmax) xmax = pp[0];
                            if (pp[1] > ymax) ymax = pp[1];
                            if (pp[2] > zmax) zmax = pp[2];
                        }
                    }
                    UF_MODL_delete_list(&fe0);
                    double dx = xmax - xmin, dy = ymax - ymin, dz = zmax - zmin;
                    if (dx < 0 || dy < 0 || dz < 0) continue;
                    double area = dx*dy + dy*dz + dz*dx;   // 包围盒表面积/2 近似
                    if (area > bestArea) { bestArea = area; bestFace = f; }
                }
                UF_MODL_delete_list(&fcs);

                if (bestFace != NULL_TAG)
                {
                    uf_list_p_t fes = NULL;
                    if (UF_MODL_ask_face_edges(bestFace, &fes) == 0 && fes != NULL)
                    {
                        int nec = 0;
                        UF_MODL_ask_list_count(fes, &nec);
                        std::vector<int> rdu, rdt, idx, ctype, cnu, cnt;
                        std::vector<NXOpen::TaggedObject *> cfu, cft;
                        std::vector<NXOpen::Point *> pfu, pft;
                        std::vector<double> spu, spt;
                        for (int i = 0; i < nec; i++)
                        {
                            if ((int)cfu.size() >= 24) break;   // 上限：外环+孔线
                            tag_t e = NULL_TAG;
                            UF_MODL_ask_list_item(fes, i, &e);
                            NXOpen::Edge *edge = dynamic_cast<NXOpen::Edge *>(
                                NXOpen::NXObjectManager::Get(e));
                            if (!edge) continue;
                            double p1[3] = {0}, p2[3] = {0};
                            int nv = 0;
                            UF_MODL_ask_edge_verts(e, p1, p2, &nv);
                            rdu.push_back(1); rdt.push_back(0);
                            idx.push_back((int)idx.size());
                            ctype.push_back(0); cnu.push_back(1); cnt.push_back(0);
                            cfu.push_back(edge);
                            // 数组长度必须与约束条数对齐：point 数组 = 条数，startPt = 条数*3
                            pfu.push_back(NULL); pft.push_back(NULL);
                            spu.push_back(p1[0]); spu.push_back(p1[1]); spu.push_back(p1[2]);
                            spt.push_back(0.0); spt.push_back(0.0); spt.push_back(0.0);
                        }
                        UF_MODL_delete_list(&fes);
                        if (!cfu.empty())
                        {
                            b->SetConstraintType(
                                NXOpen::BodyDes::OnestepUnformBuilder::ConstraintCurveToCurve);
                            b->SetConstraintInformation(false, rdu, rdt, idx, ctype, cnu, cnt,
                                                        cfu, cft, pfu, pft, spu, spt);
                            fixedEdges = (int)cfu.size();
                        }
                    }
                }
            }
        }
        // 脱模方向：ZC+（0,0,1）
        NXOpen::Direction *dir = work->Directions()->CreateDirection(
            NXOpen::Point3d(0.0, 0.0, 0.0),
            NXOpen::Vector3d(0.0, 0.0, 1.0),
            NXOpen::SmartObject::UpdateOptionWithinModeling);
        if (dir) b->SetDrawDirection(dir);

        b->SetMeshElementType(NXOpen::BodyDes::OnestepUnformBuilder::MeshElementTriangle);
        // 关键：API 里 InferElementSize(true) 不会自动算出单元尺寸，界面上会显示 0，
        // 导致网格划分失败。这里按包围盒对角线估一个尺寸并显式设置。
        {
            double bbox[6] = {0,0,0,0,0,0};
            double diag = 0.0;
            if (UF_MODL_ask_bounding_box((tag_t)bodyTag, bbox) == 0)
            {
                double dx = bbox[3] - bbox[0];
                double dy = bbox[4] - bbox[1];
                double dz = bbox[5] - bbox[2];
                diag = sqrt(dx*dx + dy*dy + dz*dz);
            }
            double elem = (diag > 1.0) ? (diag / 40.0) : 5.0;   // 经验：对角线/40
            b->SetInferElementSize(false);
            b->SetMeshElementSize(elem);
        }
        b->SetSolverConvergencyLevel(NXOpen::BodyDes::OnestepUnformBuilder::ConvergencyMedium);
        b->SetSolverSaveAnalysisResultsIntoFeature(true);
        b->SetSolverJoinOutputCurves(true);   // 连结输出曲线（否则轮廓是断的）
        b->SetUnfoldModeType(NXOpen::BodyDes::OnestepUnformBuilder::UnfoldModeComplete); // 完整展开
        // 报告显示开关（不勾“显示展平形状”就看不到展开轮廓线）
        b->SetReportDisplayThickness(true);
        b->SetReportDisplayStress(true);
        b->SetReportDisplayStrain(true);
        b->SetReportDisplayFlattenShape(displayFlatten ? true : false);
        b->SetReportDisplayViewControl(true);

        // ===== 按 NX journal 录制的真实序列（与界面“网格→计算→创建轮廓”一致）=====
        bool meshOk = false;
        try
        {
            b->Mesh();
            meshOk = true;
        }
        catch (NXOpen::NXException &e)
        {
            b->Destroy();
            sprintf_s(msg, (size_t)msgLen, "网格失败: %s", e.Message());
            return -8;
        }

        try { b->UpdateInputMeshDataToSolver(); } catch (NXOpen::NXException &) {}
        try { b->DeleteOffsetSheetBody(); } catch (NXOpen::NXException &) {}
        try { b->Calculation(); } catch (NXOpen::NXException &) {}
        try { b->SetResultRefNodeId(0); } catch (NXOpen::NXException &) {}
        try { b->DisplayProfile(false); } catch (NXOpen::NXException &) {}
        try { b->DisplayProfile(true); } catch (NXOpen::NXException &) {}

        NXOpen::NXObject *nobj = NULL;
        try
        {
            nobj = b->Commit();
        }
        catch (NXOpen::NXException &e)
        {
            b->Destroy();
            sprintf_s(msg, (size_t)msgLen, "提交失败: %s", e.Message());
            return -9;
        }
        b->Destroy();
        sprintf_s(msg, (size_t)msgLen, "onestep tag=%d mesh=%s fixedEdges=%d",
                  nobj ? (int)nobj->Tag() : 0, meshOk ? "ok" : "skip", fixedEdges);
        return 0;
    }
    catch (NXOpen::NXException &e)
    {
        sprintf_s(msg, (size_t)msgLen, "NXOpen 异常: %s", e.Message());
        return -4;
    }
    catch (...)
    {
        sprintf_s(msg, (size_t)msgLen, "未知异常");
        return -5;
    }
}

// 旧接口（桥在用）：保持"特征自绘展平形状"的老行为
extern "C" __declspec(dllexport) int RunOnestepEx(
    int bodyTag, double thick, int process, int surface, int objectType, int fixBase,
    int displayFlatten, char *msg, int msgLen)
{
    return RunOnestepCore(bodyTag, thick, process, surface, objectType, fixBase, displayFlatten, NULL, 0, msg, msgLen);
}

extern "C" __declspec(dllexport) int RunOnestepWithEdges(
    int bodyTag, double thick, const int *edges, int count, char *msg, int msgLen)
{
    if (!edges || count <= 0) return -14;
    return RunOnestepCore(bodyTag, thick, 0, 1, 1, 0, 0, edges, count, msg, msgLen);
}

extern "C" __declspec(dllexport) int RunOnestep(
    int bodyTag, double thick, int process, int surface, int objectType, int fixBase,
    char *msg, int msgLen)
{
    return RunOnestepEx(bodyTag, thick, process, surface, objectType, fixBase, 1, msg, msgLen);
}

// 导入 STEP（路径需为 ANSI/GBK 编码）
extern "C" __declspec(dllexport) int ImportStep(
    const char *path, int newPart, char *msg, int msgLen)
{
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;
    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Step214Importer *imp = sess->DexManager()->CreateStep214Importer();
        if (!imp) { sprintf_s(msg, (size_t)msgLen, "创建 Step214Importer 失败"); return -2; }

        imp->SetImportTo(newPart
            ? NXOpen::Step214Importer::ImportToOptionNewPart
            : NXOpen::Step214Importer::ImportToOptionWorkPart);
        imp->SetFileOpenFlag(false);  // 必须用导入模式；true 会让 NX 内存访问违例
        imp->SetInputFile(path);
        NXOpen::NXObject *obj = imp->Commit();
        imp->Destroy();
        sprintf_s(msg, (size_t)msgLen, "import ok obj=%d", obj ? (int)obj->Tag() : 0);
        return 0;
    }
    catch (NXOpen::NXException &e)
    {
        sprintf_s(msg, (size_t)msgLen, "NXOpen 异常: %s", e.Message());
        return -3;
    }
    catch (...) { sprintf_s(msg, (size_t)msgLen, "未知异常"); return -4; }
}

static void LogStep(const char *s2)
{
    FILE *f = NULL;
    char local[MAX_PATH] = {};
    DWORD length = GetEnvironmentVariableA("LOCALAPPDATA", local, MAX_PATH);
    if (!length || length >= MAX_PATH) return;
    char logPath[MAX_PATH] = {};
    if (sprintf_s(logPath, "%s\\nx-mcp\\extrude_steps.log", local) < 0) return;
    fopen_s(&f, logPath, "a");
    if (f) { fprintf(f, "%s\n", s2); fclose(f); }
}

// NXOpen 兜底：曲线规则 + ExtrudeBuilder（与 UI 同引擎，自带按公差串联）
static int ExtrudeViaNXOpen(const std::vector<tag_t> &edges, const double dv[3],
                            double start, double length, char *msg, int msgLen)
{
    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        std::vector<NXOpen::Edge *> ev;
        for (size_t i = 0; i < edges.size(); i++)
        {
            NXOpen::Edge *c = dynamic_cast<NXOpen::Edge *>(
                NXOpen::NXObjectManager::Get(edges[i]));
            if (c) ev.push_back(c);
        }
        LogStep("  nx_cv");
        if (ev.empty()) { sprintf_s(msg, (size_t)msgLen, "NXOpen: 选中的边不是 Edge"); return -11; }

        NXOpen::Point3d o(0, 0, 0);
        NXOpen::Vector3d v(dv[0], dv[1], dv[2]);
        NXOpen::Direction *dir = work->Directions()->CreateDirection(
            o, v, NXOpen::SmartObject::UpdateOptionWithinModeling);
        LogStep("  nx_dir");
        NXOpen::Features::ExtrudeBuilder *b = work->Features()->CreateExtrudeBuilder(NULL);
        LogStep("  nx_builder");
        if (dir) b->SetDirection(dir);

        NXOpen::SelectionIntentRuleOptions *opt = work->ScRuleFactory()->CreateRuleOptions();
        LogStep("  nx_opt");
        // EdgeDumb：把这批边整段丢进截面（不用链规则，避免只串出一小段）
        NXOpen::SelectionIntentRule *rule = work->ScRuleFactory()->CreateRuleEdgeDumb(ev, opt);
        LogStep("  nx_rule");
        std::vector<NXOpen::SelectionIntentRule *> rules;
        rules.push_back(rule);

        NXOpen::Section *sec = b->Section();
        if (!sec)
        {
            // 这个版本的 ExtrudeBuilder 不自带 section，必须自己建再 SetSection，
            // 否则后面 AddToSection 就是对 NULL 调方法（就是那个 “unexpected NULL pointer”）
            sec = work->Sections()->CreateSection(0.2, 0.2, 0.5);
            LogStep(sec ? "  nx_sec created" : "  nx_sec create FAIL");
            if (sec) b->SetSection(sec);
        }
        else LogStep("  nx_sec ok");
        if (!opt) LogStep("  nx_opt NULL");
        if (!rule) LogStep("  nx_rule NULL");
        NXOpen::Point3d hp(0, 0, 0);
        if (sec)
        {
            sec->AllowSelfIntersection(true);
            sec->AddToSection(rules, ev[0], NULL, NULL, hp, NXOpen::Section::ModeCreate, true);
            b->SetSection(sec);
        }
        LogStep("  nx_add");

        NXOpen::GeometricUtilities::Limits *lim = b->Limits();
        char e0[32], e1[32];
        sprintf_s(e0, 32, "%.6f", start);
        sprintf_s(e1, 32, "%.6f", start + length);
        if (lim->StartExtend() && lim->StartExtend()->Value())
            lim->StartExtend()->Value()->SetRightHandSide(e0);
        if (lim->EndExtend() && lim->EndExtend()->Value())
            lim->EndExtend()->Value()->SetRightHandSide(e1);
        LogStep("  nx_limits");

        NXOpen::NXObject *f = b->CommitFeature();
        LogStep("  nx_commit");
        b->Destroy();
        delete opt;
        const char *kind = "";
        if (f)
        {
            tag_t bd = NULL_TAG;
            UF_MODL_ask_feat_body(f->Tag(), &bd);
            if (bd != NULL_TAG)
            {
                int bt = 0;
                UF_MODL_ask_body_type(bd, &bt);
                kind = (bt == UF_MODL_SOLID_BODY) ? "实体" : "片体";
            }
        }
        sprintf_s(msg, (size_t)msgLen, "NXOpen 拉伸成功 tag=%d 体=%s 边=%d",
                  f ? (int)f->Tag() : 0, kind, (int)ev.size());
        return 0;
    }
    catch (NXOpen::NXException &e)
    {
        sprintf_s(msg, (size_t)msgLen, "NXOpen 异常: %s", e.Message());
        LogStep(msg);
        return -12;
    }
    catch (...) { sprintf_s(msg, (size_t)msgLen, "NXOpen 未知异常"); LogStep("NXOpen 未知异常"); return -13; }
}

// 拉伸成体（NXOpen ExtrudeBuilder）：sheetTag 片体/封闭线串 → 沿 dir 拉 length
extern "C" __declspec(dllexport) int ExtrudeSheet(
    int sheetTag, int dirAxis, double start, double length, double taper,
    int sign, char *msg, int msgLen)
{
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;

    tag_t tb = (tag_t)sheetTag;
    int otype = 0, osub = 0;
    if (UF_OBJ_ask_type_and_subtype(tb, &otype, &osub) != 0)
    {
        sprintf_s(msg, (size_t)msgLen, "对象不存在 tag=%d", sheetTag);
        return -3;
    }
    if (otype != UF_solid_type)
    {
        sprintf_s(msg, (size_t)msgLen, "目标不是实体/片体 (type=%d)", otype);
        return -2;
    }

    // 1) 只取【边界边】：只挂在 1 个面上的边才是真实轮廓；挂 2 个面的是拼缝内部边，
    //    拉它会导致轮廓不闭合，NX 直接弹模态框把桥的定时器卡死。
    uf_list_p_t raw = NULL;
    if (UF_MODL_ask_body_edges(tb, &raw) != 0 || raw == NULL)
    {
        sprintf_s(msg, (size_t)msgLen, "取边失败");
        return -2;
    }
    int rn = 0;
    UF_MODL_ask_list_count(raw, &rn);
    LogStep("X1 edges");

    std::vector<tag_t> bedges;
    std::vector<double> bpt;      // 每条边 6 个坐标
    std::vector<int> bvc;
    for (int i = 0; i < rn; i++)
    {
        tag_t e = NULL_TAG;
        if (UF_MODL_ask_list_item(raw, i, &e) != 0 || e == NULL_TAG) continue;
        uf_list_p_t fl = NULL;
        int nf = 0;
        if (UF_MODL_ask_edge_faces(e, &fl) == 0 && fl != NULL)
        {
            UF_MODL_ask_list_count(fl, &nf);
            UF_MODL_delete_list(&fl);
        }
        if (nf > 1) continue;                       // 拼缝边，跳过
        double p1[3] = {0, 0, 0}, p2[3] = {0, 0, 0};
        int vc = 0;
        if (UF_MODL_ask_edge_verts(e, p1, p2, &vc) != 0) continue;
        if (vc < 1) continue;                       // 无端点（整圈无边点）先跳过
        bedges.push_back(e);
        for (int k = 0; k < 3; k++) bpt.push_back(p1[k]);   // 先存满 p1，再存 p2（不能交错！）
        for (int k = 0; k < 3; k++) bpt.push_back(p2[k]);
        bvc.push_back(vc);
    }
    UF_MODL_delete_list(&raw);
    LogStep("X2 boundary");
    int ne = (int)bedges.size();
    if (ne <= 0)
    {
        sprintf_s(msg, (size_t)msgLen, "片体没有边界边（总边=%d）", rn);
        return -2;
    }

    // 2) 按端点把边界边连成环（并查集），挑最大的闭合环 = 外轮廓
    //    端点用 0.15mm 近邻合并：一步式展开出来的片体常带建模公差级微差
    const double VTOL = 0.15;
    std::vector<double> nx, ny, nz;
    std::vector<int> na(ne, -1), nb(ne, -1);
    for (int i = 0; i < ne; i++)
    {
        for (int j = 0; j < 2; j++)
        {
            if (j == 1 && bvc[i] < 2) { nb[i] = na[i]; break; }
            const double *p = &bpt[i * 6 + j * 3];
            int found = -1;
            double bd = VTOL;
            for (size_t k = 0; k < nx.size(); k++)
            {
                double d = fabs(nx[k] - p[0]) + fabs(ny[k] - p[1]) + fabs(nz[k] - p[2]);
                if (d < bd) { bd = d; found = (int)k; }
            }
            if (found < 0)
            {
                nx.push_back(p[0]); ny.push_back(p[1]); nz.push_back(p[2]);
                found = (int)nx.size() - 1;
            }
            if (j == 0) na[i] = found; else nb[i] = found;
        }
    }
    int nn = (int)nx.size();
    std::vector<int> par(nn);
    for (int i = 0; i < nn; i++) par[i] = i;
    for (int i = 0; i < ne; i++)
    {
        int a = na[i], b = nb[i];
        while (par[a] != a) a = par[a] = par[par[a]];
        while (par[b] != b) b = par[b] = par[par[b]];
        if (a != b) par[b] = a;
    }
    auto rootOf = [&](int x) { while (par[x] != x) x = par[x] = par[par[x]]; return x; };

    // 每个连通块：边数、节点数、包围盒对角
    std::vector<int> gEdge, gNode, gClosed, gRoot;
    std::vector<double> gDiag;
    for (int i = 0; i < nn; i++)
    {
        int r = rootOf(i);
        int idx = -1;
        for (size_t k = 0; k < gRoot.size(); k++) if (gRoot[k] == r) { idx = (int)k; break; }
        if (idx < 0) { gRoot.push_back(r); gEdge.push_back(0); gNode.push_back(0); gDiag.push_back(0.0); gClosed.push_back(1); idx = (int)gRoot.size() - 1; }
        gNode[idx]++;
    }
    std::vector<double> gmin(gRoot.size() * 3, 1e30), gmax(gRoot.size() * 3, -1e30);
    for (int i = 0; i < ne; i++)
    {
        int r = rootOf(na[i]);
        int idx = -1;
        for (size_t k = 0; k < gRoot.size(); k++) if (gRoot[k] == r) { idx = (int)k; break; }
        if (idx < 0) continue;
        gEdge[idx]++;
        for (int j = 0; j < 2; j++)
        {
            int nd = j ? nb[i] : na[i];
            double c[3] = { nx[nd], ny[nd], nz[nd] };
            for (int d = 0; d < 3; d++)
            {
                if (c[d] < gmin[idx * 3 + d]) gmin[idx * 3 + d] = c[d];
                if (c[d] > gmax[idx * 3 + d]) gmax[idx * 3 + d] = c[d];
            }
        }
    }
    int best = -1;
    double bestDiag = -1;
    for (size_t k = 0; k < gRoot.size(); k++)
    {
        double dx = gmax[k * 3] - gmin[k * 3];
        double dy = gmax[k * 3 + 1] - gmin[k * 3 + 1];
        double dz = gmax[k * 3 + 2] - gmin[k * 3 + 2];
        double dg = sqrt(dx * dx + dy * dy + dz * dz);
        gDiag[k] = dg;
        gClosed[k] = (gEdge[k] == gNode[k]) ? 1 : 0;      // 闭环：边数 == 节点数
        if (gClosed[k] && dg > bestDiag) { bestDiag = dg; best = (int)k; }
    }
    LogStep("X3 loops");

    // 3) 优先取最大闭合环（外轮廓）：先按连通顺序把边排好（UFUN 要求轮廓首尾相连且有序）
    uf_list_p_t lst = NULL;
    UF_MODL_create_list(&lst);
    int used = 0;
    const char *how = "全边界边";
    double loopN[3] = {0, 0, 0};
    std::vector<tag_t> loopEdges;
    if (best >= 0)
    {
        int broot = gRoot[best];
        std::vector<int> ids;
        for (int i = 0; i < ne; i++) if (rootOf(na[i]) == broot) ids.push_back(i);
        std::vector<int> order;
        std::vector<char> done(ids.size(), 0);
        int curnode = -1;
        if (!ids.empty())
        {
            order.push_back(ids[0]);
            done[0] = 1;
            curnode = nb[ids[0]];
            size_t guard = 0;
            while (order.size() < ids.size() && guard++ < 20000)
            {
                int nxt = -1;
                size_t ni = 0;
                for (size_t k = 0; k < ids.size(); k++)
                {
                    if (done[k]) continue;
                    int e = ids[k];
                    if (na[e] == curnode) { nxt = e; ni = k; curnode = nb[e]; break; }
                    if (nb[e] == curnode) { nxt = e; ni = k; curnode = na[e]; break; }
                }
                if (nxt < 0) break;
                done[ni] = 1;
                order.push_back(nxt);
            }
        }
        if (!order.empty() && order.size() == ids.size())
        {
            for (size_t k = 0; k < order.size(); k++)
            {
                UF_MODL_put_list_item(lst, bedges[order[k]]);
                loopEdges.push_back(bedges[order[k]]);
                used++;
            }
            how = "最大闭合环(有序)";
            // 量一下串起来后相邻边端点的最大间隙（NX 自己对连通性有更严的公差）
            double maxgap = 0;
            for (size_t k = 0; k < order.size(); k++)
            {
                int a = order[k], b = order[(k + 1) % order.size()];
                double best2 = 1e30;
                for (int ia = 0; ia < 2; ia++)
                    for (int ib = 0; ib < 2; ib++)
                    {
                        const double *pa = &bpt[a * 6 + ia * 3];
                        const double *pb = &bpt[b * 6 + ib * 3];
                        double d = sqrt((pa[0] - pb[0]) * (pa[0] - pb[0]) +
                                        (pa[1] - pb[1]) * (pa[1] - pb[1]) +
                                        (pa[2] - pb[2]) * (pa[2] - pb[2]));
                        if (d < best2) best2 = d;
                    }
                if (best2 > maxgap) maxgap = best2;
            }
            char gb[128];
            sprintf_s(gb, 128, "  maxgap=%.4f", maxgap);
            LogStep(gb);

            // 用 Newell 法算轮廓的平均法向（后面判断拉伸方向会不会把投影压扁）
            std::vector<double> lp;
            int n0 = na[order[0]];
            lp.push_back(nx[n0]); lp.push_back(ny[n0]); lp.push_back(nz[n0]);
            int cur0 = n0;
            for (size_t k = 0; k < order.size(); k++)
            {
                int e = order[k];
                int other = (na[e] == cur0) ? nb[e] : na[e];
                lp.push_back(nx[other]); lp.push_back(ny[other]); lp.push_back(nz[other]);
                cur0 = other;
            }
            size_t np = lp.size() / 3;
            for (size_t k = 0; k < np; k++)
            {
                size_t k2 = (k + 1) % np;
                double x1 = lp[k * 3], y1 = lp[k * 3 + 1], z1 = lp[k * 3 + 2];
                double x2 = lp[k2 * 3], y2 = lp[k2 * 3 + 1], z2 = lp[k2 * 3 + 2];
                loopN[0] += (y1 - y2) * (z1 + z2);
                loopN[1] += (z1 - z2) * (x1 + x2);
                loopN[2] += (x1 - x2) * (y1 + y2);
            }
        }
        else
        {
            for (size_t k = 0; k < ids.size(); k++) { UF_MODL_put_list_item(lst, bedges[ids[k]]); used++; }
            how = "最大闭合环(未排通)";
        }
    }
    else
    {
        for (int i = 0; i < ne; i++) { UF_MODL_put_list_item(lst, bedges[i]); used++; }
    }
    LogStep("X4 list");

    // 4) 参数
    char s0[40], s1[40], ta[40];
    sprintf_s(s0, 40, "%.6f", start);
    sprintf_s(s1, 40, "%.6f", start + length);
    sprintf_s(ta, 40, "%.6f", taper);
    char *lim[2] = { s0, s1 };
    double dv[3] = { 0, 0, 1 };
    if (dirAxis == 0) { dv[0] = 1; dv[1] = 0; dv[2] = 0; }
    else if (dirAxis == 1) { dv[0] = 0; dv[1] = 1; dv[2] = 0; }
    double pnt[3] = { 0, 0, 0 };

    // 轮廓法向 vs 用户方向：夹角太大时沿用户方向投影会把边压成点，NX 直接报“不连通”
    const char *dnote = "";
    double nl = sqrt(loopN[0] * loopN[0] + loopN[1] * loopN[1] + loopN[2] * loopN[2]);
    if (nl > 1e-9)
    {
        double un[3] = { loopN[0] / nl, loopN[1] / nl, loopN[2] / nl };
        double dot = un[0] * dv[0] + un[1] * dv[1] + un[2] * dv[2];
        double ad = fabs(dot);
        if (ad < 0.7)
        {
            double sg2 = (dot < 0) ? -1.0 : 1.0;
            dv[0] = sg2 * un[0]; dv[1] = sg2 * un[1]; dv[2] = sg2 * un[2];
            dnote = " 方向已改为轮廓法向";
        }
    }
    {
        char db[160];
        sprintf_s(db, 160, "  dir=%.3f,%.3f,%.3f%s", dv[0], dv[1], dv[2], dnote);
        LogStep(db);
    }

    UF_FEATURE_SIGN sgn = UF_NULLSIGN;
    if (sign == 1) sgn = UF_POSITIVE;
    else if (sign == 2) sgn = UF_NEGATIVE;
    else if (sign == 3) sgn = UF_UNSIGNED;

    int lcount = 0;
    UF_MODL_ask_list_count(lst, &lcount);
    {
        char cb[64];
        sprintf_s(cb, 64, "  listcount=%d", lcount);
        LogStep(cb);
    }

    uf_list_p_t feats = NULL;
    int rc;
    if (sgn == UF_NULLSIGN)
    {
        rc = UF_MODL_create_extruded2(lst, ta, lim, pnt, dv, sgn, &feats);
        LogStep(rc == 0 ? "  try1 extruded2 OK" : "  try1 extruded2 fail");
        if (rc != 0)
        {
            // 反向再试一次（NX 对截面首尾方向敏感）
            uf_list_p_t rev = NULL;
            UF_MODL_create_list(&rev);
            for (int i = lcount - 1; i >= 0; i--)
            {
                tag_t e = NULL_TAG;
                if (UF_MODL_ask_list_item(lst, i, &e) == 0 && e != NULL_TAG)
                    UF_MODL_put_list_item(rev, e);
            }
            rc = UF_MODL_create_extruded2(rev, ta, lim, pnt, dv, sgn, &feats);
            UF_MODL_delete_list(&rev);
            LogStep(rc == 0 ? "  try2 reversed OK" : "  try2 reversed fail");
        }
    }
    else
    {
        // 布尔型需要目标体：取当前件里第一个实体（非本片体）
        tag_t target = NULL_TAG;
        std::vector<tag_t> solids;
        tag_t b = NULL_TAG;
        UF_OBJ_cycle_objs_in_part(UF_PART_ask_display_part(), UF_solid_type, &b);
        while (b != NULL_TAG)
        {
            int st = 0, ss = 0;
            UF_OBJ_ask_type_and_subtype(b, &st, &ss);
            if (ss == UF_solid_body_subtype && b != tb) { target = b; break; }
            UF_OBJ_cycle_objs_in_part(UF_PART_ask_display_part(), UF_solid_type, &b);
        }
        if (target == NULL_TAG)
        {
            UF_MODL_delete_list(&lst);
            sprintf_s(msg, (size_t)msgLen, "布尔拉伸需要目标实体，当前件没有其它实体");
            return -6;
        }
        rc = UF_MODL_create_extruded1(lst, ta, lim, pnt, dv, sgn, target, &feats);
    }
    LogStep("X5 extruded");

    UF_MODL_delete_list(&lst);
    if (rc != 0)
    {
        char em[133] = {0};
        UF_get_fail_message(rc, em);
        // UFUN 不认这种片体边（常见于一步式展开出来的穹面）→ 走 NXOpen 串联
        if (!loopEdges.empty())
        {
            LogStep("  -> fallback NXOpen");
            int r2 = ExtrudeViaNXOpen(loopEdges, dv, start, length, msg, msgLen);
            LogStep(r2 == 0 ? "  NXOpen OK" : "  NXOpen fail");
            if (r2 == 0) return 0;
        }
        sprintf_s(msg, (size_t)msgLen,
                  "拉伸失败 rc=%d [%s] 用边=%d/%d 环组=%d 轮廓=%s%s",
                  rc, em, used, ne, (int)gRoot.size(), how, dnote);
        return -7;
    }

    int fn = 0;
    if (feats) UF_MODL_ask_list_count(feats, &fn);
    tag_t last = NULL_TAG;
    if (fn > 0) UF_MODL_ask_list_item(feats, fn - 1, &last);
    if (feats) UF_MODL_delete_list(&feats);

    sprintf_s(msg, (size_t)msgLen,
              "extrude ok features=%d 用边=%d/%d 环组=%d 轮廓=%s last=%d 方向=%.3f,%.3f,%.3f 长度=%g 锥角=%g%s",
              fn, used, ne, (int)gRoot.size(), how,
              (int)last, dv[0], dv[1], dv[2], length, taper, dnote);
    return 0;
}

// 抽取面（NXOpen ExtractFaceBuilder）：一次把一批面抽成【一个】特征。
// mode 0 = 用给的面列表（FaceDumb）；mode 1 = 用第一个面当种子做相切扩展。
// deleteHoles 1 = 抽出来的片体自动去掉孔（NX5.0 起 ExtractFaceBuilder 自带 DeleteHoles 开关）。
extern "C" __declspec(dllexport) int ExtractFacesEx(
    int bodyTag, int *faceTags, int faceCount, int mode, double angleTol, int deleteHoles,
    char *msg, int msgLen)
{
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;
    (void)bodyTag;
    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        NXOpen::Features::ExtractFaceBuilder *b =
            work->Features()->CreateExtractFaceBuilder(NULL);
        if (!b) { sprintf_s(msg, (size_t)msgLen, "创建 ExtractFaceBuilder 失败"); return -3; }

        std::vector<NXOpen::Face *> faces;
        for (int i = 0; i < faceCount; i++)
        {
            NXOpen::TaggedObject *o = NXOpen::NXObjectManager::Get((tag_t)faceTags[i]);
            NXOpen::Face *f = dynamic_cast<NXOpen::Face *>(o);
            if (f) faces.push_back(f);
        }
        if (faces.empty()) { b->Destroy(); sprintf_s(msg, (size_t)msgLen, "面列表为空"); return -2; }

        b->SetAssociative(true);
        b->SetFaceOption(NXOpen::Features::ExtractFaceBuilder::FaceOptionTypeFaceChain);
        // 关键：孔边界不带走
        b->SetDeleteHoles(deleteHoles ? true : false);

        std::vector<NXOpen::SelectionIntentRule *> rules;
        if (mode == 1)
        {
            std::vector<NXOpen::Face *> boundaries;
            for (NXOpen::Face *face : faces)
            {
                auto *rule = work->ScRuleFactory()->CreateRuleFaceTangent(face, boundaries, angleTol);
                if (!rule) { b->Destroy(); sprintf_s(msg, (size_t)msgLen, "创建相切规则失败"); return -6; }
                rules.push_back(rule);
            }
        }
        else
        {
            NXOpen::FaceDumbRule *r =
                work->ScRuleFactory()->CreateRuleFaceDumb(faces);
            if (!r) { b->Destroy(); sprintf_s(msg, (size_t)msgLen, "创建面规则失败"); return -7; }
            rules.push_back(r);
        }
        b->FaceChain()->AddRules(rules);

        NXOpen::Features::Feature *feat = b->CommitFeature();
        b->Destroy();
        sprintf_s(msg, (size_t)msgLen, "extract feature tag=%d inputfaces=%d mode=%d deleteHoles=%d",
                  feat ? (int)feat->Tag() : 0, (int)faces.size(), mode, deleteHoles);
        return 0;
    }
    catch (NXOpen::NXException &e)
    {
        sprintf_s(msg, (size_t)msgLen, "NXOpen 异常: %s", e.Message());
        return -4;
    }
    catch (...) { sprintf_s(msg, (size_t)msgLen, "未知异常"); return -5; }
}

// 旧接口（保留，桥在用）：不带 deleteHoles，等价于 Ex(...,0)
extern "C" __declspec(dllexport) int ExtractFaces(
    int bodyTag, int *faceTags, int faceCount, int mode, double angleTol,
    char *msg, int msgLen)
{
    return ExtractFacesEx(bodyTag, faceTags, faceCount, mode, angleTol, 0, msg, msgLen);
}

// 偏置曲面（NXOpen OffsetSurfaceBuilder）：对整个片体的“体的面”偏置。
// dist>0 沿面法向；reverse=1 反向后相当于往材料内部偏（抽外表面时用）。
extern "C" __declspec(dllexport) int OffsetSheet(
    int sheetTag, double dist, int reverse, char *msg, int msgLen)
{
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;
    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        NXOpen::TaggedObject *o = NXOpen::NXObjectManager::Get((tag_t)sheetTag);
        NXOpen::Body *sheet = dynamic_cast<NXOpen::Body *>(o);
        if (!sheet) { sprintf_s(msg, (size_t)msgLen, "不是有效的片体"); return -2; }

        NXOpen::Features::OffsetSurfaceBuilder *b =
            work->Features()->CreateOffsetSurfaceBuilder(NULL);
        if (!b) { sprintf_s(msg, (size_t)msgLen, "创建 OffsetSurfaceBuilder 失败"); return -3; }

        NXOpen::GeometricUtilities::FaceSetOffset *fs =
            work->FaceSetOffsets()->CreateEmptyFaceSet();
        if (!fs) { b->Destroy(); sprintf_s(msg, (size_t)msgLen, "CreateEmptyFaceSet 失败"); return -4; }

        NXOpen::FaceBodyRule *rule = work->ScRuleFactory()->CreateRuleFaceBody(sheet);
        if (!rule) { b->Destroy(); sprintf_s(msg, (size_t)msgLen, "体的面规则失败"); return -5; }
        std::vector<NXOpen::SelectionIntentRule *> rules;
        rules.push_back(rule);
        // FaceCollector() 在空白 FaceSet 上是空指针，必须自己建 ScCollector 再 Set
        NXOpen::ScCollector *sc = work->ScCollectors()->CreateCollector();
        if (!sc) { b->Destroy(); sprintf_s(msg, (size_t)msgLen, "CreateCollector 失败"); return -5; }
        sc->AddRules(rules);
        fs->SetFaceCollector(sc);

        char dbuf[64];
        double d = reverse ? -dist : dist;
        sprintf_s(dbuf, 64, "%.6f", d);
        fs->SetOffset(NXOpen::NXString(dbuf));

        std::vector<NXOpen::GeometricUtilities::FaceSetOffset *> sets;
        sets.push_back(fs);
        b->FaceSets()->Append(sets);

        b->SetOrientationMethod(
            NXOpen::Features::OffsetSurfaceBuilder::OrientationMethodTypeUseExistingNormals);
        // 与界面一致：所有面输出一个特征、在相切边添加支撑面、公差 0.01
        b->SetOutputOption(NXOpen::Features::OffsetSurfaceBuilder::OutputOptionTypeOneFeatureForAllFaces);
        b->SetStepOption(true);
        b->SetTolerance(0.01);
        // 冲压件常有个别面无法偏置：启用“部分结果”，跳过问题面/顶点
        b->SetPartialOption(true);
        b->SetMaximumExcludedObjects(50);
        b->SetRemoveProblemVerticesOption(true);

        NXOpen::Features::Feature *feat = b->CommitFeature();
        b->Destroy();
        sprintf_s(msg, (size_t)msgLen, "offset feature tag=%d dist=%.4f reverse=%d",
                  feat ? (int)feat->Tag() : 0, d, reverse);
        return 0;
    }
    catch (NXOpen::NXException &e)
    {
        sprintf_s(msg, (size_t)msgLen, "NXOpen 异常: %s", e.Message());
        return -6;
    }
    catch (...) { sprintf_s(msg, (size_t)msgLen, "未知异常"); return -7; }
}

// 显示一步式的展开轮廓（DisplayProfile）+ 读取毛坯轮廓节点数
// createSheet 1 = 顺带生成展平片体（"创建轮廓"那一步）；0 = 只出轮廓线、不出片体
extern "C" __declspec(dllexport) int ShowProfileEx(
    int featureTag, int createSheet, char *msg, int msgLen)
{
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;
    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        NXOpen::TaggedObject *to = NXOpen::NXObjectManager::Get((tag_t)featureTag);
        NXOpen::Features::Feature *feat = dynamic_cast<NXOpen::Features::Feature *>(to);
        if (!feat) { sprintf_s(msg, (size_t)msgLen, "不是特征"); return -2; }

        NXOpen::BodyDes::OnestepUnformBuilder *b =
            work->OnestepUnforms()->CreateOnestepBuilder(feat);
        if (!b) { sprintf_s(msg, (size_t)msgLen, "builder 打开失败"); return -3; }

        int nPts = 0;
        try
        {
            std::vector<double> nodes;
            b->GetBlankShape(nodes);
            nPts = (int)(nodes.size() / 3);
        }
        catch (NXOpen::NXException &) { nPts = -1; }

        if (createSheet)
        {
            try { b->CreateSheetBody(true); }      // 生成展开片体（“创建轮廓”按钮）
            catch (NXOpen::NXException &) {}
        }
        b->DisplayProfile(true);   // 显示轮廓（等价界面“显示模型边界”）
        b->Destroy();

        sprintf_s(msg, (size_t)msgLen, "profile shown, blankNodes=%d sheet=%d", nPts, createSheet);
        return 0;
    }
    catch (NXOpen::NXException &e)
    {
        sprintf_s(msg, (size_t)msgLen, "NXOpen 异常: %s", e.Message());
        return -4;
    }
    catch (...) { sprintf_s(msg, (size_t)msgLen, "未知异常"); return -5; }
}

// 旧接口（桥在用）：默认就是生成片体的老行为
extern "C" __declspec(dllexport) int ShowProfile(int featureTag, char *msg, int msgLen)
{
    return ShowProfileEx(featureTag, 1, msg, msgLen);
}

// 读取已有一步式特征的全部关键参数（只读，不提交）
extern "C" __declspec(dllexport) int DumpOnestep(
    int featureTag, char *out, int outLen)
{
    if (!out || outLen <= 0) return -1;
    out[0] = 0;
    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        NXOpen::TaggedObject *to = NXOpen::NXObjectManager::Get((tag_t)featureTag);
        NXOpen::Features::Feature *feat = dynamic_cast<NXOpen::Features::Feature *>(to);
        if (!feat) { sprintf_s(out, (size_t)outLen, "not a feature"); return -2; }

        NXOpen::BodyDes::OnestepUnformBuilder *b =
            work->OnestepUnforms()->CreateOnestepBuilder(feat);
        if (!b) { sprintf_s(out, (size_t)outLen, "builder failed"); return -3; }

        sprintf_s(out, (size_t)outLen,
            "thickness=%.4f process=%d object=%d surface=%d mesh=%d conv=%d inferSize=%d",
            b->Thickness(), (int)b->ProcessType(), (int)b->ObjectType(),
            (int)b->SurfaceType(), (int)b->MeshElementType(),
            (int)b->SolverConvergencyLevel(), (int)b->InferElementSize());
        b->Destroy();
        return 0;
    }
    catch (NXOpen::NXException &e)
    {
        sprintf_s(out, (size_t)outLen, "NXException: %s", e.Message());
        return -4;
    }
    catch (...)
    {
        sprintf_s(out, (size_t)outLen, "unknown");
        return -5;
    }
}

// ======================= 制图三件套（2026-12-05） =======================
// journal 验证过的 NXOpen 路径：
//   1. DraftingDrawingSheetBuilder 建图（CustomSize / Metric / 第一角）
//   2. BaseViewBuilder 建基本视图（选 Top 模型视图，放置点）
//   3. ProjectedViewBuilder 建投影视图（父视图 + 放置点）
//   4. DxfdwgCreator 导出 DWG/DXF（ExportData=Drawing）
#include <NXOpen/Drawings_DraftingDrawingSheetCollection.hxx>
#include <NXOpen/Drawings_DraftingDrawingSheetBuilder.hxx>
#include <NXOpen/Drawings_DraftingDrawingSheet.hxx>
#include <NXOpen/Drawings_DrawingSheetBuilder.hxx>
#include <NXOpen/Drawings_DraftingViewCollection.hxx>
#include <NXOpen/Drawings_BaseViewBuilder.hxx>
#include <NXOpen/Drawings_ProjectedViewBuilder.hxx>
#include <NXOpen/Drawings_BaseView.hxx>
#include <NXOpen/Drawings_ProjectedView.hxx>
#include <NXOpen/Drawings_SelectModelViewBuilder.hxx>
#include <NXOpen/Drawings_ViewPlacementBuilder.hxx>
#include <NXOpen/Drawings_ViewScaleBuilder.hxx>
#include <NXOpen/Drawings_ParentViewBuilder.hxx>
#include <NXOpen/Drawings_SelectDraftingView.hxx>
#include <NXOpen/DxfdwgCreator.hxx>
#include <NXOpen/DexBuilder.hxx>
#include <NXOpen/ModelingView.hxx>
#include <NXOpen/ModelingViewCollection.hxx>
#include <NXOpen/DraftingManager.hxx>
#include <NXOpen/BaseCreator.hxx>
#include <NXOpen/Builder.hxx>
#include <NXOpen/SelectNXObject.hxx>
#include <NXOpen/View.hxx>
#include <NXOpen/ViewCollection.hxx>

// CreateDrawingSheet(name, width, height, scaleNum, scaleDen, firstAngle, msg, msgLen)
// 建图纸页。单位恒为毫米（Metric），比例 = scaleNum/scaleDen（如 1/1）。
extern "C" __declspec(dllexport) int CreateDrawingSheet(
    const char *name, double width, double height,
    double scaleNum, double scaleDen, int firstAngle,
    char *msg, int msgLen)
{
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;
    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        if (!work) { sprintf_s(msg, (size_t)msgLen, "无工作部件"); return -2; }

        NXOpen::Drawings::DraftingDrawingSheetBuilder *b =
            work->DraftingDrawingSheets()->CreateDraftingDrawingSheetBuilder(NULL);
        if (!b) { sprintf_s(msg, (size_t)msgLen, "sheet builder 失败"); return -3; }

        b->SetAutoStartViewCreation(false);
        b->SetOption(NXOpen::Drawings::DrawingSheetBuilder::SheetOptionCustomSize);
        b->SetUnits(NXOpen::Drawings::DrawingSheetBuilder::SheetUnitsMetric);
        b->SetHeight(height);
        b->SetLength(width);
        b->SetScaleNumerator(scaleNum);
        b->SetScaleDenominator(scaleDen);
        b->SetProjectionAngle(firstAngle
            ? NXOpen::Drawings::DrawingSheetBuilder::SheetProjectionAngleFirst
            : NXOpen::Drawings::DrawingSheetBuilder::SheetProjectionAngleThird);
        // SetNumber 是图纸编号（仅数字），图纸名用 SetName
        if (name && name[0])
        {
            bool allDigit = true;
            for (const char *p = name; *p; p++)
                if (*p < '0' || *p > '9') { allDigit = false; break; }
            if (allDigit) b->SetNumber(name);
            b->SetName(name);
        }

        NXOpen::NXObject *obj = b->Commit();
        b->Destroy();
        if (!obj) { sprintf_s(msg, (size_t)msgLen, "sheet commit 返回空"); return -4; }

        sprintf_s(msg, (size_t)msgLen, "sheet=%d\ninfo=%.0fx%.0f scale=%g/%g",
                  (int)obj->Tag(), width, height, scaleNum, scaleDen);
        return 0;
    }
    catch (NXOpen::NXException &e)
    {
        sprintf_s(msg, (size_t)msgLen, "NXOpen 异常: %s", e.Message());
        return -4;
    }
    catch (...) { sprintf_s(msg, (size_t)msgLen, "未知异常"); return -5; }
}

// CreateBaseView(sheetTag, placeX, placeY, scale, msg, msgLen)
// 在图纸上放基本视图（取自 Top 模型视图 = 俯视）。
extern "C" __declspec(dllexport) int CreateBaseView(
    int sheetTag, double placeX, double placeY, double scale,
    char *msg, int msgLen)
{
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;
    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        if (!work) { sprintf_s(msg, (size_t)msgLen, "无工作部件"); return -2; }

        work->Drafting()->EnterDraftingApplication();

        NXOpen::ModelingView *top =
            dynamic_cast<NXOpen::ModelingView *>(work->ModelingViews()->FindObject("Top"));
        if (!top) { sprintf_s(msg, (size_t)msgLen, "找不到 Top 模型视图"); return -3; }

        NXOpen::Drawings::BaseViewBuilder *b =
            work->DraftingViews()->CreateBaseViewBuilder(NULL);
        if (!b) { sprintf_s(msg, (size_t)msgLen, "base view builder 失败"); return -4; }

        b->Placement()->SetAssociative(true);
        b->SelectModelView()->SetSelectedView(top);
        // 比例 = numerator/denominator（1.0 比例传 1/1；scale 参数写成最简分数）
        int sn = 1, sd = 1;
        if (scale >= 1.0) { sn = (int)(scale * 1000 + 0.5); sd = 1000; }
        else if (scale > 0.0) { sn = 1; sd = (int)(1.0 / scale + 0.5); }
        b->Scale()->SetNumerator(sn);
        b->Scale()->SetDenominator(sd);
        // 视图样式继承"用户默认设置"（= UI 基本视图设置对话框里 设置源=用户默认设置，
        // journal 录制同款：baseViewBuilder1.Style.InheritSettingsFromCustomerDefault()）
        b->Style()->InheritSettingsFromCustomerDefault();
        b->Style()->ViewStyleSection()->SetDisplaySectionLine(true);

        NXOpen::Point3d pt(placeX, placeY, 0.0);
        b->Placement()->Placement()->SetValue(NULL, work->Views()->WorkView(), pt);

        NXOpen::NXObject *obj = b->Commit();
        b->Destroy();
        if (!obj) { sprintf_s(msg, (size_t)msgLen, "base view commit 返回空"); return -5; }

        sprintf_s(msg, (size_t)msgLen, "view=%d\nkind=baseview\nscale=%g",
                  (int)obj->Tag(), scale);
        return 0;
    }
    catch (NXOpen::NXException &e)
    {
        sprintf_s(msg, (size_t)msgLen, "NXOpen 异常: %s", e.Message());
        return -4;
    }
    catch (...) { sprintf_s(msg, (size_t)msgLen, "未知异常"); return -5; }
}

// CreateProjectedView(baseViewTag, placeX, placeY, dirCode, msg, msgLen)
// 从基本视图投影。dirCode: 0=上 1=右 2=下 3=左（按放置点方位自动对齐铰链线）。
extern "C" __declspec(dllexport) int CreateProjectedView(
    int baseViewTag, double placeX, double placeY, int dirCode,
    char *msg, int msgLen)
{
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;
    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        if (!work) { sprintf_s(msg, (size_t)msgLen, "无工作部件"); return -2; }

        NXOpen::TaggedObject *to = NXOpen::NXObjectManager::Get((tag_t)baseViewTag);
        NXOpen::Drawings::BaseView *parent = dynamic_cast<NXOpen::Drawings::BaseView *>(to);
        if (!parent) { sprintf_s(msg, (size_t)msgLen, "父视图不是 BaseView"); return -3; }

        work->Drafting()->EnterDraftingApplication();

        NXOpen::Drawings::ProjectedViewBuilder *b =
            work->DraftingViews()->CreateProjectedViewBuilder(NULL);
        if (!b) { sprintf_s(msg, (size_t)msgLen, "projected view builder 失败"); return -4; }

        b->Placement()->SetAssociative(true);
        b->Parent()->View()->SetValue(parent);
        // 视图样式继承"用户默认设置"（与基本视图一致，UI 设置源=用户默认设置）
        b->Style()->InheritSettingsFromCustomerDefault();
        b->Style()->ViewStyleSection()->SetDisplaySectionLine(true);

        // 放置点方位决定投影方向（同 UI 拖拽语义）
        NXOpen::Point3d pt(placeX, placeY, 0.0);
        b->Placement()->Placement()->SetValue(parent, work->Views()->WorkView(), pt);

        NXOpen::NXObject *obj = b->Commit();
        b->Destroy();
        if (!obj) { sprintf_s(msg, (size_t)msgLen, "projected view commit 返回空"); return -5; }

        static const char *dirs[] = { "top", "right", "bottom", "left" };
        sprintf_s(msg, (size_t)msgLen, "view=%d\nkind=projected\ndir=%s",
                  (int)obj->Tag(), dirs[dirCode & 3]);
        return 0;
    }
    catch (NXOpen::NXException &e)
    {
        sprintf_s(msg, (size_t)msgLen, "NXOpen 异常: %s", e.Message());
        return -4;
    }
    catch (...) { sprintf_s(msg, (size_t)msgLen, "未知异常"); return -5; }
}

// CenterView(viewTag, msg, msgLen)
// 把图纸视图移到图纸正中央：UF_DRAW_ask_view_borders 取视图边界中心 →
// UF_DRAW_ask_drawings+UF_DRAW_ask_drawing_info 取图纸尺寸 →
// UF_DRAW_move_view 平移到 图纸中心-视图中心 偏移处。viewTag=0 时取当前图纸第一个视图。
extern "C" __declspec(dllexport) int CenterView(
    int viewTag, char *msg, int msgLen)
{
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;
    try
    {
        tag_t view = (tag_t)viewTag;
        if (!view)
        {
            // 取当前图纸的第一个成员视图（NULL_TAG = 当前图纸）
            int numViews = 0;
            tag_p_t views = NULL;
            if (UF_DRAW_ask_views(NULL_TAG, &numViews, &views) != 0 || numViews < 1 || !views)
            { sprintf_s(msg, (size_t)msgLen, "图纸上没有视图"); return -3; }
            view = views[0];
            UF_free(views);
        }

        // 视图边界（图纸坐标）
        double vb[4] = { 0, 0, 0, 0 };
        if (UF_DRAW_ask_view_borders(view, vb) != 0)
        { sprintf_s(msg, (size_t)msgLen, "取视图边界失败"); return -4; }

        // 图纸尺寸（当前图纸；custom_size[] = [0]高 [1]长，标准图幅也走这组字段）
        UF_DRAW_info_t di;
        memset(&di, 0, sizeof(di));
        if (UF_DRAW_ask_drawing_info(NULL_TAG, &di) != 0)
        { sprintf_s(msg, (size_t)msgLen, "取图纸信息失败"); return -5; }
        double sh = di.size.custom_size[0];
        double sw = di.size.custom_size[1];
        if (sh <= 0 || sw <= 0) { sprintf_s(msg, (size_t)msgLen, "图纸尺寸异常"); return -6; }

        double vcx = (vb[0] + vb[2]) / 2.0;
        double vcy = (vb[1] + vb[3]) / 2.0;
        double dx = sw / 2.0 - vcx;
        double dy = sh / 2.0 - vcy;
        if (fabs(dx) < 0.001 && fabs(dy) < 0.001)
        {
            sprintf_s(msg, (size_t)msgLen, "view=%d\nalready_centered\ncenter=(%.2f,%.2f) sheet=(%.1fx%.1f)",
                      (int)view, vcx, vcy, sw, sh);
            return 0;
        }
        double refpt[2] = { dx, dy };
        if (UF_DRAW_move_view(view, refpt) != 0)
        { sprintf_s(msg, (size_t)msgLen, "移动视图失败"); return -7; }

        sprintf_s(msg, (size_t)msgLen,
            "view=%d\nmoved=(%.2f,%.2f)\nview_center=(%.2f,%.2f)->sheet_center(%.1f,%.1f)\nborders=[%.1f,%.1f,%.1f,%.1f]",
            (int)view, dx, dy, vcx, vcy, sw / 2.0, sh / 2.0, vb[0], vb[1], vb[2], vb[3]);
        return 0;
    }
    catch (NXOpen::NXException &e)
    {
        sprintf_s(msg, (size_t)msgLen, "NXOpen 异常: %s", e.Message());
        return -8;
    }
    catch (...) { sprintf_s(msg, (size_t)msgLen, "未知异常"); return -9; }
}
// journal 同款：DxfdwgCreator，ExportData=Drawing，DrawingList 控制导哪几张图。
extern "C" __declspec(dllexport) int ExportDwg(
    const char *drawingNames, const char *inputFile, const char *outputFile,
    int fmt, char *msg, int msgLen)
{
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;
    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        if (!sess) { sprintf_s(msg, (size_t)msgLen, "无会话"); return -2; }

        NXOpen::DxfdwgCreator *c = sess->DexManager()->CreateDxfdwgCreator();
        if (!c) { sprintf_s(msg, (size_t)msgLen, "创建 DxfdwgCreator 失败"); return -3; }

        c->SetExportData(NXOpen::DxfdwgCreator::ExportDataOptionDrawing);
        c->SetAutoCADRevision(NXOpen::DxfdwgCreator::AutoCADRevisionOptionsR2004);
        c->SetViewEditMode(true);
        c->SetFlattenAssembly(false);
        c->SetExportScaleValue(1.0);
        const auto settings = NxInstallFile("DXFDWG\\dxfdwg.def");
        c->SetSettingsFile(settings.c_str());
        c->SetOutputFileType(fmt == 1
            ? NXOpen::DxfdwgCreator::OutputFileTypeOptionDwg
            : NXOpen::DxfdwgCreator::OutputFileTypeOptionDxf);
        c->ObjectTypes()->SetCurves(true);
        c->ObjectTypes()->SetAnnotations(true);
        c->ObjectTypes()->SetStructures(true);
        c->SetWidthFactorMode(NXOpen::DxfdwgCreator::WidthfactorMethodOptionsAutomaticCalculation);
        c->SetLayerMask("1-256");
        if (drawingNames && drawingNames[0]) c->SetDrawingList(drawingNames);
        c->SetInputFile(inputFile);
        c->SetOutputFile(outputFile);
        c->SetProcessHoldFlag(false);

        c->Commit();
        c->Destroy();

        sprintf_s(msg, (size_t)msgLen, "export ok fmt=%s file=%s",
                  fmt == 1 ? "dwg" : "dxf", outputFile);
        return 0;
    }
    catch (NXOpen::NXException &e)
    {
        sprintf_s(msg, (size_t)msgLen, "NXOpen 异常: %s", e.Message());
        return -4;
    }
    catch (...) { sprintf_s(msg, (size_t)msgLen, "未知异常"); return -5; }
}

// 找面积最大的面（不限平面！），返回【该面 UV 中心处】的法向 + 面积 + 面积加权面心。
// 面积 = Σ|du×dv|·dudv（参数一阶导叉积模 × 微元）；法向取 uv 中点的 ask_face_props 单位法向。
// 摆正定义（大哥 2026-12-05 定稿）：最大面的面中心法向 → Z；平面件行为不变（平面法向处处一致），
// 主面是曲面的件（穹面/波面）以曲面最中心处法向为准。
extern "C" __declspec(dllexport) int LargestFaceNormal(
    int bodyTag, char *msg, int msgLen)
{
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;

    tag_t bd = (tag_t)bodyTag;
    int otype = 0, osub = 0;
    if (UF_OBJ_ask_type_and_subtype(bd, &otype, &osub) != 0 || otype != UF_solid_type)
    {
        sprintf_s(msg, (size_t)msgLen, "对象不存在或不是实体/片体 tag=%d", bodyTag);
        return -2;
    }

    uf_list_p_t faces = NULL;
    if (UF_MODL_ask_body_faces(bd, &faces) != 0 || faces == NULL)
    {
        sprintf_s(msg, (size_t)msgLen, "取面列表失败");
        return -2;
    }
    int nf = 0;
    UF_MODL_ask_list_count(faces, &nf);

    double bestArea = -1.0;
    double bestN[3] = {0, 0, 1};      // 赢家面 UV 中心处法向
    double bestC[3] = {0, 0, 0};
    int bestIdx = -1, bestType = 0, nPlanar = 0;
    for (int i = 0; i < nf; i++)
    {
        tag_t f = NULL_TAG;
        if (UF_MODL_ask_list_item(faces, i, &f) != 0 || f == NULL_TAG) continue;
        int ftype = 0;
        if (UF_MODL_ask_face_type(f, &ftype) == 0 && ftype == UF_MODL_PLANAR_FACE) nPlanar++;

        double umm[4] = {0, 0, 0, 0};
        if (UF_MODL_ask_face_uv_minmax(f, umm) != 0) continue;
        double du = umm[1] - umm[0], dv = umm[3] - umm[2];
        if (du <= 0 || dv <= 0) continue;

        // 5x5 网格积分面积 + 面积加权面心（曲面也照算，不做法向一致性过滤）
        double area = 0.0;
        double cx = 0, cy = 0, cz = 0;
        const int N = 5;
        for (int a = 0; a < N; a++)
        {
            for (int b = 0; b < N; b++)
            {
                double u = umm[0] + du * (a + 0.5) / N;
                double v = umm[2] + dv * (b + 0.5) / N;
                double pt[3] = {0}, d1[3] = {0}, d2[3] = {0};
                double uu[3] = {0}, vv[3] = {0}, nrm[3] = {0}, rad[2] = {0};
                double param[2] = { u, v };
                if (UF_MODL_ask_face_props(f, param, pt, d1, d2, uu, vv, nrm, rad) != 0) continue;
                double cxv = d1[1]*d2[2] - d1[2]*d2[1];
                double cyv = d1[2]*d2[0] - d1[0]*d2[2];
                double czv = d1[0]*d2[1] - d1[1]*d2[0];
                double dA = sqrt(cxv*cxv + cyv*cyv + czv*czv) * (du/N) * (dv/N);
                area += dA;
                cx += pt[0]*dA; cy += pt[1]*dA; cz += pt[2]*dA;
            }
        }
        if (area <= 1e-9) continue;
        if (area > bestArea)
        {
            bestArea = area;
            bestC[0]=cx/area; bestC[1]=cy/area; bestC[2]=cz/area;
            bestIdx = i; bestType = ftype;
            // 法向 = 该面 UV 中心处的单位法向
            double pt[3] = {0}, d1[3] = {0}, d2[3] = {0};
            double uu[3] = {0}, vv[3] = {0}, nrm[3] = {0}, rad[2] = {0};
            double param[2] = { umm[0] + du*0.5, umm[2] + dv*0.5 };
            if (UF_MODL_ask_face_props(f, param, pt, d1, d2, uu, vv, nrm, rad) == 0)
            {
                double ln = sqrt(nrm[0]*nrm[0] + nrm[1]*nrm[1] + nrm[2]*nrm[2]);
                if (ln > 1e-12)
                { bestN[0]=nrm[0]/ln; bestN[1]=nrm[1]/ln; bestN[2]=nrm[2]/ln; }
            }
        }
    }
    UF_MODL_delete_list(&faces);

    if (bestIdx < 0)
    {
        sprintf_s(msg, (size_t)msgLen, "没有可用面（面数=%d）", nf);
        return -3;
    }
    sprintf_s(msg, (size_t)msgLen,
              "nx=(%.6f,%.6f,%.6f) center=(%.3f,%.3f,%.3f) area=%.2f ftype=%d planar=%d total=%d bestIdx=%d",
              bestN[0], bestN[1], bestN[2], bestC[0], bestC[1], bestC[2],
              bestArea, bestType, nPlanar, nf, bestIdx);
    return 0;
}


// ======================= 轮廓后处理（手册 4.6） =======================
// 自由曲线按端点连通性分组，包围盒面积最大的一组 = 最外轮廓：移除参数 + 186色 + 线宽One
// clean=1：删除其余自由曲线 + 删除所有片体（只留实体）
extern "C" __declspec(dllexport) int OutlinePostProc(int clean, char *msg, int msgLen)
{
    if (!msg || msgLen <= 0) return -1;
    msg[0] = 0;
    try
    {
        NXOpen::Session *sess = NXOpen::Session::GetSession();
        NXOpen::Part *work = sess->Parts()->Work();
        if (!work) { sprintf_s(msg, (size_t)msgLen, "no work part"); return -1; }

        std::vector<NXOpen::Curve *> cv;
        NXOpen::CurveCollection::iterator it;
        for (it = work->Curves()->begin(); it != work->Curves()->end(); ++it)
            cv.push_back(*it);
        int n = (int)cv.size();
        if (n == 0) { sprintf_s(msg, (size_t)msgLen, "no free curves"); return -2; }

        std::vector<double> ex(n * 6, 0.0), bb(n * 4, 0.0);
        std::vector<int> ok(n, 0);
        for (int i = 0; i < n; i++)
        {
            UF_EVAL_p_t ev = NULL;
            double lim[2];
            tag_t tg = cv[i]->Tag();
            if (UF_EVAL_initialize(tg, &ev) != 0 || !ev) continue;
            if (UF_EVAL_ask_limits(ev, lim) == 0)
            {
                double p0[3] = {0}, p1[3] = {0}, d0[3] = {0}, d1[3] = {0};
                if (UF_EVAL_evaluate(ev, 0, lim[0], p0, d0) == 0 && UF_EVAL_evaluate(ev, 0, lim[1], p1, d1) == 0)
                {
                    for (int k = 0; k < 3; k++) { ex[i*6+k] = p0[k]; ex[i*6+3+k] = p1[k]; }
                    bb[i*4]   = min(p0[0], p1[0]);  bb[i*4+1] = min(p0[1], p1[1]);
                    bb[i*4+2] = max(p0[0], p1[0]);  bb[i*4+3] = max(p0[1], p1[1]);
                    for (int smp = 1; smp < 8; smp++)
                    {
                        double t = lim[0] + (lim[1] - lim[0]) * smp / 8.0, p[3], dd[3];
                        if (UF_EVAL_evaluate(ev, 0, t, p, dd) == 0)
                        {
                            if (p[0] < bb[i*4])   bb[i*4]   = p[0];
                            if (p[1] < bb[i*4+1]) bb[i*4+1] = p[1];
                            if (p[0] > bb[i*4+2]) bb[i*4+2] = p[0];
                            if (p[1] > bb[i*4+3]) bb[i*4+3] = p[1];
                        }
                    }
                    ok[i] = 1;
                }
            }
            UF_EVAL_free(ev);
        }

        // ---- 连通分量 ----
        std::vector<int> comp(n, -1);
        int nc = 0;
        std::vector<int> stk;
        for (int i = 0; i < n; i++)
        {
            if (!ok[i] || comp[i] >= 0) continue;
            comp[i] = nc; stk.push_back(i);
            while (!stk.empty())
            {
                int a = stk.back(); stk.pop_back();
                for (int j = 0; j < n; j++)
                {
                    if (!ok[j] || comp[j] >= 0) continue;
                    double dmin = 1e30;
                    for (int e1 = 0; e1 < 2; e1++) for (int e2 = 0; e2 < 2; e2++)
                    {
                        double d = 0;
                        for (int k = 0; k < 3; k++) { double v = ex[a*6+e1*3+k] - ex[j*6+e2*3+k]; d += v * v; }
                        if (d < dmin) dmin = d;
                    }
                    if (dmin < 1e-4) { comp[j] = nc; stk.push_back(j); }
                }
            }
            nc++;
        }
        std::vector<double> cArea(nc, 0.0), cMinX(nc, 1e30), cMinY(nc, 1e30), cMaxX(nc, -1e30), cMaxY(nc, -1e30);
        for (int i = 0; i < n; i++)
        {
            if (!ok[i]) continue;
            int c = comp[i];
            if (bb[i*4]   < cMinX[c]) cMinX[c] = bb[i*4];
            if (bb[i*4+1] < cMinY[c]) cMinY[c] = bb[i*4+1];
            if (bb[i*4+2] > cMaxX[c]) cMaxX[c] = bb[i*4+2];
            if (bb[i*4+3] > cMaxY[c]) cMaxY[c] = bb[i*4+3];
        }
        for (int c = 0; c < nc; c++) cArea[c] = (cMaxX[c]-cMinX[c]) * (cMaxY[c]-cMinY[c]);
        int best = -1; double bestA = -1;
        for (int c = 0; c < nc; c++) if (cArea[c] > bestA) { bestA = cArea[c]; best = c; }

        std::vector<NXOpen::NXObject *> outer, inner;
        for (int i = 0; i < n; i++)
        {
            if (!ok[i]) continue;
            if (comp[i] == best) outer.push_back(cv[i]); else inner.push_back(cv[i]);
        }
        int nOuter = (int)outer.size(), nInner = (int)inner.size();

        // ---- 移除参数（只对外轮廓） ----
        int removed = 0;
        if (nOuter > 0)
        {
            try
            {
                NXOpen::Features::RemoveParametersBuilder *rb = work->Features()->CreateRemoveParametersBuilder();
                for (size_t i = 0; i < outer.size(); i++) rb->Objects()->Add(outer[i]);
                rb->Commit();
                rb->Destroy();
                removed = nOuter;
            }
            catch (NXOpen::NXException &e) { sprintf_s(msg, (size_t)msgLen, "remove param warn: %s", e.Message()); }
        }

        // ---- 颜色 186 + 线宽 One（按 tag 重新取对象，移除参数后指针会变） ----
        {
            std::vector<NXOpen::DisplayableObject *> dobjs;
            for (size_t i = 0; i < outer.size(); i++)
            {
                NXOpen::DisplayableObject *d = dynamic_cast<NXOpen::DisplayableObject *>(
                    NXOpen::NXObjectManager::Get(outer[i]->Tag()));
                if (d) dobjs.push_back(d);
            }
            if (!dobjs.empty())
            {
                NXOpen::DisplayModification *dm = sess->DisplayManager()->NewDisplayModification();
                dm->SetApplyToAllFaces(true);
                dm->SetApplyToOwningParts(false);
                dm->SetNewColor(186);
                dm->SetNewWidth(NXOpen::DisplayableObject::ObjectWidthOne);
                dm->Apply(dobjs);
                delete dm;
            }
        }

        // ---- 清场 ----
        int delInner = 0, delSheet = 0;
        if (clean)
        {
            for (size_t i = 0; i < inner.size(); i++)
            {
                tag_t t = inner[i]->Tag();
                if (t && UF_OBJ_delete_object(t) == 0) delInner++;
            }
            std::vector<NXOpen::Body *> bodies(work->Bodies()->begin(), work->Bodies()->end());
            for (size_t i = 0; i < bodies.size(); i++)
            {
                if (bodies[i]->IsSheetBody())
                {
                    tag_t t = bodies[i]->Tag();
                    if (UF_OBJ_delete_object(t) == 0) delSheet++;
                }
            }
        }
        sess->UpdateManager()->DoUpdate(sess->SetUndoMark(NXOpen::Session::MarkVisibilityInvisible, "outline post"));

        sprintf_s(msg, (size_t)msgLen,
            "curves=%d comps=%d outer=%d (bbox %.1fx%.1f) inner=%d removedParam=%d clean=%d delInner=%d delSheet=%d",
            n, nc, nOuter, cMaxX[best]-cMinX[best], cMaxY[best]-cMinY[best], nInner, removed, clean, delInner, delSheet);
        return 0;
    }
    catch (NXOpen::NXException &e) { sprintf_s(msg, (size_t)msgLen, "NXOpen 异常: %s", e.Message()); return -4; }
    catch (...) { sprintf_s(msg, (size_t)msgLen, "未知异常"); return -5; }
}

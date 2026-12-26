#include "ProcessCommon.h"
#include <NXOpen/Body.hxx>
#include <NXOpen/BodyCollection.hxx>
#include <NXOpen/Features_Feature.hxx>
#include <NXOpen/Features_FeatureCollection.hxx>

// All operations run on NX's UI thread. Mark identifiers are session-local.
extern "C" __declspec(dllexport) int ProcessControl(const char *args, char *message, int capacity) {
    try {
        proc::Args a(args);
        auto s = NXOpen::Session::GetSession();
        auto p = proc::WorkPart();
        const auto action = a.s("action", "snapshot");
        auto mark = static_cast<NXOpen::Session::UndoMarkId>(a.i("mark_id", 0));
        std::vector<int> visibleBefore;
        bool recycled = false, unavailable = false;
        if (action == "begin") {
            for (auto item : s->GetAllUndoMarks(NXOpen::Session::MarkVisibilityVisible)) visibleBefore.push_back(static_cast<int>(item.Id));
            mark = s->SetUndoMark(NXOpen::Session::MarkVisibilityVisible, a.s("name", "NX MCP transaction").c_str());
        } else if (action == "rollback" || action == "commit") {
            proc::Require(a.i("part_tag") == static_cast<int>(p->Tag()), "Work part changed during transaction");
            proc::Require(s->DoesUndoMarkExist(mark, nullptr), "Undo mark no longer exists");
            if (action == "rollback") {
                s->UndoToMark(mark, nullptr);
                s->DeleteUndoMark(mark, nullptr);
            } else {
                proc::Require(s->UpdateManager()->DoUpdate(mark) == 0, "Transaction update failed");
                if (a.b("consolidate", false)) {
                    std::istringstream input(a.s("visible_marks_before"));
                    std::string token;
                    std::vector<int> prior;
                    while (std::getline(input, token, ',')) if (!token.empty()) prior.push_back(std::stoi(token));
                    for (auto item : s->GetAllUndoMarks(NXOpen::Session::MarkVisibilityVisible)) {
                        int id = static_cast<int>(item.Id);
                        if (item.Id != mark && std::find(prior.begin(), prior.end(), id) == prior.end())
                            s->SetUndoMarkVisibility(item.Id, nullptr, NXOpen::Session::MarkVisibilityInvisible);
                    }
                }
            }
        } else if (action == "undo") {
            if (a.i("mark_id", 0)) {
                proc::Require(s->DoesUndoMarkExist(mark, nullptr), "Undo mark no longer exists");
                s->UndoToMark(mark, nullptr);
                s->DeleteUndoMark(mark, nullptr);
            } else {
                int n = a.i("steps", 1);
                proc::Require(n >= 1 && n <= 100, "steps must be 1..100");
                s->UndoLastNVisibleMarks(n, &recycled, &unavailable);
                proc::Require(!unavailable, "NX undo is unavailable for some requested marks");
            }
        } else proc::Require(action == "snapshot", "Unknown control action");
        int bodies = 0, faces = 0, edges = 0, features = 0, timestamp = 0;
        const int since = a.i("since_timestamp", INT_MAX);
        std::ostringstream created;
        int newCount = 0, checked = 0, faults = 0, checkErrors = 0;
        for (auto *f : *p->Features()) {
            ++features;
            timestamp = std::max(timestamp, f->Timestamp());
            if (f->Timestamp() > since) {
                if (newCount++) created << ',';
                created << "{\"tag\":" << f->Tag() << ",\"name\":" << proc::Quote(f->GetFeatureName().GetUTF8Text()) << "}";
            }
        }
        for (auto it = p->Bodies()->begin(); it != p->Bodies()->end(); ++it) {
            ++bodies; faces += static_cast<int>((*it)->GetFaces().size()); edges += static_cast<int>((*it)->GetEdges().size());
            bool affected = false;
            for (auto *f : (*it)->GetFeatures()) if (f->Timestamp() > since) affected = true;
            if (affected) {
                int count = 0, *tokens = nullptr; tag_t *tags = nullptr;
                int rc = UF_MODL_ask_body_consistency((*it)->Tag(), &count, &tokens, &tags);
                if (tokens) UF_free(tokens); if (tags) UF_free(tags);
                ++checked; faults += count; if (rc) ++checkErrors;
            }
        }
        std::ostringstream out;
        out << "{\"action\":" << proc::Quote(action) << ",\"mark_id\":" << static_cast<int>(mark)
            << ",\"part_tag\":" << p->Tag() << ",\"bodies\":" << bodies << ",\"faces\":" << faces
            << ",\"edges\":" << edges << ",\"features\":" << features << ",\"last_feature_timestamp\":" << timestamp
            << ",\"created_features\":[" << created.str() << "],\"body_check\":{\"checked\":" << checked
            << ",\"fault_count\":" << faults << ",\"error_count\":" << checkErrors
            << ",\"status\":" << proc::Quote(checked ? "checked" : "not_checked")
            << ",\"passed\":" << (!checked ? "null" : faults == 0 && checkErrors == 0 ? "true" : "false") << "}"
            << ",\"visible_marks_before\":[";
        for (size_t index = 0; index < visibleBefore.size(); ++index) { if (index) out << ','; out << visibleBefore[index]; }
        out << "]"
            << ",\"marks_recycled\":" << (recycled ? "true" : "false") << "}";
        proc::Require(out.str().size() < static_cast<size_t>(capacity), "Control response overflow");
        strcpy_s(message, capacity, out.str().c_str()); return 0;
    } catch (const std::exception &e) {
        _snprintf_s(message, capacity, _TRUNCATE, "%s", e.what()); return -1;
    } catch (...) {
        _snprintf_s(message, capacity, _TRUNCATE, "NX transaction failed"); return -2;
    }
}

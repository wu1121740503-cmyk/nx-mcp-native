#include "ProcessCommon.h"
#include <uf_assem.h>
#include <NXOpen/Face.hxx>
#include <NXOpen/Edge.hxx>

// Internal integration-test support, intentionally absent from tools/list.
extern "C" __declspec(dllexport) int ProcessContext(const char *args, char *message, int capacity) {
    return proc::Run(args, message, capacity, "Process context", false, [&]() {
        proc::Args options(args);
        auto activate = options.i("activate", 0);
        if (activate) {
            proc::Check(UF_PART_set_display_part(static_cast<tag_t>(activate)));
            proc::Check(UF_ASSEM_set_work_part(static_cast<tag_t>(activate)));
        }
        auto close = options.i("close", 0);
        if (close) {
            auto current = proc::WorkPart()->Tag();
            proc::Require(current != static_cast<tag_t>(close), "Set the original part active before closing the test part");
            int status = UF_PART_close(static_cast<tag_t>(close), 0, 1);
            proc::Require(status <= 1, "Could not close the integration test part");
        }
        auto part = proc::WorkPart();
        std::ostringstream output;
        output << "{\"part\":" << part->Tag() << ",\"modified\":" << (part->IsModified() ? "true" : "false")
               << ",\"path\":" << proc::Quote(part->FullPath().GetUTF8Text()) << "}";
        if (!options.s("body").empty()) {
            auto object = proc::Resolve(options.s("body"));
            auto body = NXOpen::NXObjectManager::Get(proc::Body(object));
            auto nativeBody = dynamic_cast<NXOpen::Body *>(body);
            proc::Require(nativeBody != nullptr, "Body inspection failed");
            const auto faces = nativeBody->GetFaces();
            const auto edges = nativeBody->GetEdges();
            const double unitScale = part->PartUnits() == NXOpen::Part::UnitsMillimeters ? 1.0 : 25.4;
            output.seekp(-1, std::ios_base::end);
            output << ",\"body\":" << nativeBody->Tag() << ",\"faces\":[";
            for (size_t index = 0; index < faces.size(); ++index) {
                if (index) output << ',';
                output << faces[index]->Tag();
            }
            output << "],\"edges\":[";
            for (size_t index = 0; index < edges.size(); ++index) {
                if (index) output << ',';
                double first[3] = {}, second[3] = {};
                int vertexCount = 0;
                proc::Check(UF_MODL_ask_edge_verts(edges[index]->Tag(), first, second, &vertexCount));
                output << "{\"tag\":" << edges[index]->Tag() << ",\"vertex_count\":" << vertexCount
                       << ",\"first_mm\":[" << first[0] * unitScale << ',' << first[1] * unitScale << ',' << first[2] * unitScale
                       << "],\"second_mm\":[" << second[0] * unitScale << ',' << second[1] * unitScale << ',' << second[2] * unitScale << "]}";
            }
            output << "]}";
        }
        return output.str();
    });
}

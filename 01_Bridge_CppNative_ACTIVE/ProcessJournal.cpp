#include "ProcessCommon.h"
#include <NXOpen/JournalManager.hxx>
#include <NXOpen/NXVariant.hxx>
#include <NXOpen/Preferences_SessionPreferences.hxx>
#include <NXOpen/Preferences_SessionUserInterface.hxx>

// Session.Execute initializes NX's supported Python runtime on the NX UI thread.
// The wrapper and its JSON arguments are prepared by nx_journal_tools.py.
extern "C" __declspec(dllexport) int ProcessJournal(const char *args, char *message, int capacity) {
    try {
        proc::Args options(args);
        auto session = NXOpen::Session::GetSession();
        auto manager = session->JournalManager();
        auto action = options.s("action");
        if (action == "execute") {
            auto wrapper = options.s("wrapper");
            proc::Require(!wrapper.empty(), "Missing journal wrapper");
            std::vector<NXOpen::NXVariant> inputs;
            session->Execute(NXOpen::NXString(wrapper.c_str(), NXOpen::NXString::UTF8), "", "nx_mcp_main", inputs);
        } else if (action == "record") {
            proc::Require(!manager->IsJournalRecording(), "A journal is already recording");
            auto file = options.s("file");
            proc::Require(!file.empty(), "Missing recording filename");
            auto language = options.s("language", "python");
            using UI = NXOpen::Preferences::SessionUserInterface;
            auto ui = session->Preferences()->UserInterface();
            auto previous = ui->JournalLanguage();
            UI::JournalLanguageType selected = UI::JournalLanguageTypePython;
            if (language == "csharp") selected = UI::JournalLanguageTypeCs;
            else if (language == "vb") selected = UI::JournalLanguageTypeVisualBasic;
            else if (language == "java") selected = UI::JournalLanguageTypeJava;
            else if (language == "cpp") selected = UI::JournalLanguageTypeCPlusPlus;
            else proc::Require(language == "python", "Unknown journal language");
            ui->SetJournalLanguage(selected);
            try { manager->RecordJournal(NXOpen::NXString(file.c_str(), NXOpen::NXString::UTF8)); }
            catch (...) { ui->SetJournalLanguage(previous); throw; }
        } else if (action == "stop") {
            proc::Require(manager->IsJournalRecording(), "No journal is recording");
            manager->StopRecordingJournal();
        } else if (action == "pause") {
            proc::Require(manager->IsJournalRecording(), "No journal is recording");
            manager->SetPauseJournal(options.b("paused"));
            if (!options.s("block_styler").empty())
                manager->SetPauseJournalingOfBlockStylerCalls(options.b("block_styler"));
        } else if (action == "insert") {
            proc::Require(manager->IsJournalRecording(), "No journal is recording");
            auto path = options.s("text_file");
            int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.c_str(), -1, nullptr, 0);
            proc::Require(count > 0, "Invalid UTF-8 text path");
            std::wstring wide(count, L'\0');
            MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.c_str(), -1, &wide[0], count);
            FILE *file = nullptr;
            _wfopen_s(&file, wide.c_str(), L"rb");
            proc::Require(file != nullptr, "Cannot read inserted journal text");
            std::string text;
            char buffer[4096];
            size_t read;
            while ((read = fread(buffer, 1, sizeof(buffer), file)) > 0) text.append(buffer, read);
            fclose(file);
            auto value = NXOpen::NXString(text.c_str(), NXOpen::NXString::UTF8);
            if (options.s("kind", "comment") == "comment") manager->InsertComment(value);
            else manager->InsertUserDefinedCode(value);
        } else proc::Require(action == "status", "Unknown journal action");
        std::ostringstream output;
        output << "{\"recording\":" << (manager->IsJournalRecording() ? "true" : "false")
               << ",\"running\":" << (manager->IsJournalRunning() ? "true" : "false")
               << ",\"paused\":" << (manager->PauseJournal() ? "true" : "false")
               << ",\"block_styler_paused\":" << (manager->PauseJournalingOfBlockStylerCalls() ? "true" : "false")
               << ",\"language_id\":" << static_cast<int>(manager->JournalLanguage()) << "}";
        proc::Require(output.str().size() < static_cast<size_t>(capacity), "Journal response exceeds buffer");
        strcpy_s(message, capacity, output.str().c_str());
        return 0;
    } catch (const NXOpen::NXException &error) {
        _snprintf_s(message, capacity, _TRUNCATE, "NX error %d: %s", error.ErrorCode(), error.Message());
    } catch (const std::exception &error) {
        _snprintf_s(message, capacity, _TRUNCATE, "%s", error.what());
    } catch (...) {
        _snprintf_s(message, capacity, _TRUNCATE, "Unexpected journal-manager exception");
    }
    return -1;
}

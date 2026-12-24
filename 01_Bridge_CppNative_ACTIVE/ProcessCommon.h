#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <uf.h>
#include <uf_obj.h>
#include <uf_part.h>
#include <uf_modl.h>
#include <uf_object_types.h>
#include <NXOpen/Session.hxx>
#include <NXOpen/PartCollection.hxx>
#include <NXOpen/Part.hxx>
#include <NXOpen/NXObjectManager.hxx>
#include <NXOpen/NXObject.hxx>
#include <NXOpen/NXException.hxx>
#include <NXOpen/Body.hxx>
#include <NXOpen/Features_Feature.hxx>
#include <NXOpen/Update.hxx>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cerrno>
#include <functional>
#include <limits>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace proc {
inline void Require(bool valid, const std::string &message) {
    if (!valid) throw std::runtime_error(message);
}
inline void Check(int code) {
    if (!code) return;
    char message[1024] = {};
    UF_get_fail_message(code, message);
    throw std::runtime_error("NX error " + std::to_string(code) + ": " + message);
}
inline NXOpen::Part *WorkPart() {
    auto part = NXOpen::Session::GetSession()->Parts()->Work();
    Require(part != nullptr, "No work part");
    return part;
}
inline std::string Trim(const std::string &text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}
inline tag_t Resolve(const std::string &value) {
    auto text = Trim(value);
    if (text.empty()) return NULL_TAG;
    char *end = nullptr;
    errno = 0;
    unsigned long number = strtoul(text.c_str(), &end, 10);
    tag_t found = NULL_TAG;
    if (!errno && end != text.c_str() && !*end && number > 0 &&
        number <= std::numeric_limits<tag_t>::max()) {
        found = static_cast<tag_t>(number);
        Require(UF_OBJ_ask_status(found) == UF_OBJ_ALIVE, "Object tag is deleted or invalid: " + text);
    } else {
        tag_t object = NULL_TAG;
        // NX may capitalize a supplied name. Prefer the exact spelling when present.
        tag_t foldedMatch = NULL_TAG;
        bool ambiguous = false;
        while ((object = UF_OBJ_cycle_all(WorkPart()->Tag(), object)) != NULL_TAG) {
            char name[UF_OBJ_NAME_BUFSIZE] = {};
            if (UF_OBJ_ask_name(object, name) != 0 || !name[0]) continue;
            if (text == name) {
                Require(found == NULL_TAG, "Object name is ambiguous, use a tag: " + text);
                found = object;
            } else if (_stricmp(text.c_str(), name) == 0) {
                ambiguous = foldedMatch != NULL_TAG;
                foldedMatch = object;
            }
        }
        if (found == NULL_TAG) {
            Require(!ambiguous, "Object name is ambiguous, use a tag: " + text);
            found = foldedMatch;
        }
        Require(found != NULL_TAG, "Object not found: " + text);
    }
    tag_t owner = NULL_TAG;
    Check(UF_OBJ_ask_owning_part(found, &owner));
    Require(owner == WorkPart()->Tag(), "Object must belong to the work part");
    return found;
}
inline tag_t Body(tag_t object) {
    Require(object != NULL_TAG, "Body is required");
    auto nxobject = NXOpen::NXObjectManager::Get(object);
    if (auto body = dynamic_cast<NXOpen::Body *>(nxobject)) return body->Tag();
    if (auto feature = dynamic_cast<NXOpen::Features::Feature *>(nxobject)) {
        auto bodies = feature->GetBodies();
        Require(bodies.size() == 1, "Feature must contain exactly one body");
        return bodies.front()->Tag();
    }
    throw std::runtime_error("Object must be a body or a single-body feature");
}
inline std::vector<tag_t> Tags(const std::string &text) {
    std::vector<tag_t> result;
    size_t start = 0;
    while (start < text.size()) {
        auto end = text.find_first_of(",;", start);
        auto token = Trim(text.substr(start, end == std::string::npos ? end : end - start));
        Require(!token.empty(), "Empty object in tag list");
        auto tag = Resolve(token);
        Require(std::find(result.begin(), result.end(), tag) == result.end(), "Duplicate object in tag list");
        result.push_back(tag);
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return result;
}
inline void Name(tag_t object, const std::string &name) {
    if (!name.empty()) Check(UF_OBJ_set_name(object, name.c_str()));
}
class Args {
    std::string text_;
public:
    explicit Args(const char *text) : text_(text ? text : "") {}
    std::string s(const char *key, const std::string &fallback = "") const {
        std::string prefix = std::string(key) + "=";
        size_t start = 0;
        while (start < text_.size()) {
            auto end = text_.find_first_of("\r\n", start);
            auto line = text_.substr(start, end == std::string::npos ? end : end - start);
            if (line.compare(0, prefix.size(), prefix) == 0) return line.substr(prefix.size());
            if (end == std::string::npos) break;
            start = end + 1;
        }
        return fallback;
    }
    double d(const char *key, double fallback = 0) const {
        auto value = s(key);
        if (value.empty()) return fallback;
        char *end = nullptr;
        errno = 0;
        double number = strtod(value.c_str(), &end);
        Require(!errno && end != value.c_str() && !*end && std::isfinite(number), std::string("Invalid number: ") + key);
        return number;
    }
    int i(const char *key, int fallback = 0) const {
        double value = d(key, fallback);
        Require(value >= INT_MIN && value <= INT_MAX && floor(value) == value, std::string("Invalid integer: ") + key);
        return static_cast<int>(value);
    }
    bool b(const char *key, bool fallback = false) const {
        auto value = s(key);
        if (value.empty()) return fallback;
        if (value == "1" || value == "true" || value == "True") return true;
        if (value == "0" || value == "false" || value == "False") return false;
        throw std::runtime_error(std::string("Invalid boolean: ") + key);
    }
    tag_t tag(const char *key) const { return Resolve(s(key)); }
};
inline std::string Quote(const std::string &value) {
    std::string result = "\"";
    for (unsigned char c : value) {
        if (c == '"' || c == '\\') { result += '\\'; result += c; }
        else if (c < 32) {
            char escaped[7];
            sprintf_s(escaped, "\\u%04x", c);
            result += escaped;
        } else result += c;
    }
    return result + "\"";
}
template <typename Function>
int Run(const char *args, char *message, int capacity, const char *label,
        bool mutating, Function operation, bool update = true) {
    (void)args;
    NXOpen::Session *session = nullptr;
    NXOpen::Session::UndoMarkId mark = static_cast<NXOpen::Session::UndoMarkId>(0);
    bool marked = false;
    try {
        Require(message && capacity > 0, "Invalid response buffer");
        WorkPart();
        session = NXOpen::Session::GetSession();
        if (mutating) {
            mark = session->SetUndoMark(NXOpen::Session::MarkVisibilityVisible, label);
            marked = true;
        }
        std::string result = operation();
        Require(result.size() < static_cast<size_t>(capacity), "Response exceeds bridge limit, reduce query limits");
        if (marked && update) Require(session->UpdateManager()->DoUpdate(mark) == 0, "Model update failed");
        strcpy_s(message, capacity, result.c_str());
        return 0;
    } catch (const NXOpen::NXException &error) {
        if (marked) { try { session->UndoToMark(mark, nullptr); session->DeleteUndoMark(mark, nullptr); } catch (...) {} }
        if (message && capacity > 0) _snprintf_s(message, capacity, _TRUNCATE, "NX error %d: %s", error.ErrorCode(), error.Message());
        return -2;
    } catch (const std::exception &error) {
        if (marked) { try { session->UndoToMark(mark, nullptr); session->DeleteUndoMark(mark, nullptr); } catch (...) {} }
        if (message && capacity > 0) _snprintf_s(message, capacity, _TRUNCATE, "%s", error.what());
        return -1;
    } catch (...) {
        if (marked) { try { session->UndoToMark(mark, nullptr); session->DeleteUndoMark(mark, nullptr); } catch (...) {} }
        if (message && capacity > 0) strcpy_s(message, capacity, "Unexpected NX process-tool exception");
        return -3;
    }
}
}

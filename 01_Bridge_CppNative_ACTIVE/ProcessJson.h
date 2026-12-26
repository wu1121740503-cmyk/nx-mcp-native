#pragma once
#include "ProcessCommon.h"
#include <map>

// Small, strict JSON reader for structured tool arguments. Input schemas are
// validated in Python as well; this independently validates the native boundary.
namespace proc {
struct Json {
    enum Type { Null, Boolean, Number, String, Array, Object } type = Null;
    bool boolean = false;
    double number = 0;
    std::string string;
    std::vector<Json> array;
    std::map<std::string, Json> object;
    const Json &at(const std::string &key) const {
        static Json empty;
        auto found = object.find(key);
        return found == object.end() ? empty : found->second;
    }
    bool has(const std::string &key) const { return object.count(key) != 0; }
    std::string s(const std::string &fallback = "") const {
        if (type == Null) return fallback;
        if (type == String) return string;
        if (type == Number) { std::ostringstream out; out.precision(17); out << number; return out.str(); }
        throw std::runtime_error("Expected string or numeric tag");
    }
    double d(double fallback = 0) const { if (type == Null) return fallback; Require(type == Number, "Expected JSON number"); return number; }
    bool b(bool fallback = false) const { if (type == Null) return fallback; Require(type == Boolean, "Expected JSON boolean"); return boolean; }
};
class JsonReader {
    const std::string text_; size_t pos_ = 0;
    void ws() { while (pos_ < text_.size() && isspace(static_cast<unsigned char>(text_[pos_]))) ++pos_; }
    bool take(char c) { ws(); if (pos_ < text_.size() && text_[pos_] == c) { ++pos_; return true; } return false; }
    unsigned hex4() {
        unsigned code = 0;
        for (int n = 0; n < 4; ++n) {
            Require(pos_ < text_.size(), "Incomplete Unicode escape");
            char c = text_[pos_++]; unsigned v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 16;
            Require(v < 16, "Invalid Unicode escape"); code = code * 16 + v;
        } return code;
    }
    std::string quoted() {
        Require(take('"'), "Expected JSON string"); std::string out;
        while (pos_ < text_.size()) {
            unsigned char c = text_[pos_++]; if (c == '"') return out;
            Require(c >= 32, "Control character in JSON string");
            if (c != '\\') { out += c; continue; }
            Require(pos_ < text_.size(), "Incomplete JSON escape"); c = text_[pos_++];
            if (c == '"' || c == '\\' || c == '/') out += c;
            else if (c == 'b') out += '\b'; else if (c == 'f') out += '\f';
            else if (c == 'n') out += '\n'; else if (c == 'r') out += '\r'; else if (c == 't') out += '\t';
            else if (c == 'u') {
                unsigned code = hex4();
                if (code >= 0xd800 && code <= 0xdbff) { Require(pos_ + 2 <= text_.size() && text_.substr(pos_, 2) == "\\u", "Missing Unicode low surrogate"); pos_ += 2; unsigned low = hex4(); Require(low >= 0xdc00 && low <= 0xdfff, "Invalid Unicode low surrogate"); code = 0x10000 + ((code - 0xd800) << 10) + low - 0xdc00; }
                else Require(code < 0xdc00 || code > 0xdfff, "Unexpected Unicode low surrogate");
                if (code < 0x80) out += static_cast<char>(code);
                else if (code < 0x800) { out += static_cast<char>(0xc0 | (code >> 6)); out += static_cast<char>(0x80 | (code & 63)); }
                else if (code < 0x10000) { out += static_cast<char>(0xe0 | (code >> 12)); out += static_cast<char>(0x80 | ((code >> 6) & 63)); out += static_cast<char>(0x80 | (code & 63)); }
                else { out += static_cast<char>(0xf0 | (code >> 18)); out += static_cast<char>(0x80 | ((code >> 12) & 63)); out += static_cast<char>(0x80 | ((code >> 6) & 63)); out += static_cast<char>(0x80 | (code & 63)); }
            } else throw std::runtime_error("Invalid JSON escape");
        } throw std::runtime_error("Unclosed JSON string");
    }
    Json value(int depth) {
        Require(depth < 48, "JSON argument nesting too deep"); ws(); Require(pos_ < text_.size(), "Missing JSON value"); Json j;
        if (text_[pos_] == '"') { j.type = Json::String; j.string = quoted(); return j; }
        if (take('[')) { j.type = Json::Array; if (take(']')) return j; do { j.array.push_back(value(depth + 1)); } while (take(',')); Require(take(']'), "Missing closing JSON array bracket"); return j; }
        if (take('{')) { j.type = Json::Object; if (take('}')) return j; do { std::string key = quoted(); Require(take(':'), "Missing JSON colon"); Require(j.object.count(key) == 0, "Duplicate JSON key"); j.object.emplace(key, value(depth + 1)); } while (take(',')); Require(take('}'), "Missing closing JSON object bracket"); return j; }
        for (const auto &word : {std::string("true"), std::string("false"), std::string("null")}) {
            if (text_.compare(pos_, word.size(), word) == 0) { pos_ += word.size(); j.type = word == "null" ? Json::Null : Json::Boolean; j.boolean = word == "true"; return j; }
        }
        size_t begin = pos_; if (text_[pos_] == '-') ++pos_; Require(pos_ < text_.size(), "Invalid JSON number");
        if (text_[pos_] == '0') ++pos_; else { Require(text_[pos_] >= '1' && text_[pos_] <= '9', "Invalid JSON value"); while (pos_ < text_.size() && isdigit(static_cast<unsigned char>(text_[pos_]))) ++pos_; }
        if (pos_ < text_.size() && text_[pos_] == '.') { ++pos_; size_t digits = pos_; while (pos_ < text_.size() && isdigit(static_cast<unsigned char>(text_[pos_]))) ++pos_; Require(pos_ > digits, "Invalid JSON fraction"); }
        if (pos_ < text_.size() && (text_[pos_] == 'e' || text_[pos_] == 'E')) { ++pos_; if (pos_ < text_.size() && (text_[pos_] == '+' || text_[pos_] == '-')) ++pos_; size_t digits = pos_; while (pos_ < text_.size() && isdigit(static_cast<unsigned char>(text_[pos_]))) ++pos_; Require(pos_ > digits, "Invalid JSON exponent"); }
        j.type = Json::Number; j.number = strtod(text_.substr(begin, pos_ - begin).c_str(), nullptr); Require(std::isfinite(j.number), "Non-finite JSON number"); return j;
    }
public:
    explicit JsonReader(const std::string &text) : text_(text) {}
    Json read() { auto j = value(0); ws(); Require(pos_ == text_.size(), "Unexpected suffix in JSON"); return j; }
};
inline Json ParseJson(const std::string &text) { return JsonReader(text).read(); }
inline std::vector<tag_t> JsonTags(const Json &j) {
    if (j.type == Json::Null) return {};
    if (j.type == Json::String) return Tags(j.string);
    Require(j.type == Json::Array, "Expected array of tags"); std::vector<tag_t> out;
    for (const auto &v : j.array) { tag_t t = Resolve(v.s()); Require(std::find(out.begin(), out.end(), t) == out.end(), "Duplicate tag"); out.push_back(t); }
    return out;
}
}

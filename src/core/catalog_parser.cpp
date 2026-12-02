#include "catalog_parser.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <unordered_set>
#include <variant>

namespace litematica {
namespace {

constexpr int kMaxJsonDepth = 64;

char asciiLower(char c) noexcept {
    if (c >= 'A' && c <= 'Z') {
        return static_cast<char>(c - 'A' + 'a');
    }
    return c;
}

std::string toLowerCopy(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (char c : sv) {
        out.push_back(asciiLower(c));
    }
    return out;
}

std::string_view trimView(std::string_view sv) noexcept {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) {
        sv.remove_suffix(1);
    }
    return sv;
}

std::string trimCopy(std::string_view sv) {
    return std::string(trimView(sv));
}

bool iequals(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (asciiLower(a[i]) != asciiLower(b[i])) {
            return false;
        }
    }
    return true;
}

bool icontains(std::string_view haystack, std::string_view needle) noexcept {
    if (needle.empty()) {
        return true;
    }
    if (haystack.size() < needle.size()) {
        return false;
    }
    for (size_t i = 0; i <= haystack.size() - needle.size(); ++i) {
        bool match = true;
        for (size_t j = 0; j < needle.size(); ++j) {
            if (asciiLower(haystack[i + j]) != asciiLower(needle[j])) {
                match = false;
                break;
            }
        }
        if (match) {
            return true;
        }
    }
    return false;
}

bool iendsWith(std::string_view s, std::string_view suffix) noexcept {
    if (s.size() < suffix.size()) {
        return false;
    }
    return iequals(s.substr(s.size() - suffix.size()), suffix);
}

void appendUtf8(uint32_t cp, std::string& out) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | ((cp >> 6) & 0x1Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | ((cp >> 12) & 0x0Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0x10FFFFu) {
        out.push_back(static_cast<char>(0xF0u | ((cp >> 18) & 0x07u)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

std::string collapseWhitespace(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    bool in_ws = true; // trims leading whitespace
    for (char c : sv) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (!in_ws) {
                out.push_back(' ');
                in_ws = true;
            }
        } else {
            out.push_back(c);
            in_ws = false;
        }
    }
    if (!out.empty() && out.back() == ' ') {
        out.pop_back();
    }
    return out;
}

std::string_view stripQueryAndFragment(std::string_view url) noexcept {
    const size_t q = url.find('?');
    const size_t h = url.find('#');
    const size_t cut = std::min(q, h);
    if (cut != std::string_view::npos) {
        return url.substr(0, cut);
    }
    return url;
}

bool isDirectSchematicFileUrl(std::string_view url) noexcept {
    const std::string_view path = stripQueryAndFragment(url);
    return iendsWith(path, ".litematic") ||
           iendsWith(path, ".schem") ||
           iendsWith(path, ".schematic");
}

std::string extractSlugFromSchematicUrl(std::string_view url) {
    const std::string_view clean = stripQueryAndFragment(url);
    const std::string_view marker = "/schematic/";
    const size_t pos = clean.find(marker);
    if (pos == std::string_view::npos) {
        return {};
    }
    std::string_view rest = clean.substr(pos + marker.size());
    while (!rest.empty() && rest.front() == '/') {
        rest.remove_prefix(1);
    }
    const size_t slash = rest.find('/');
    if (slash != std::string_view::npos) {
        rest = rest.substr(0, slash);
    }
    return std::string(rest);
}

std::string humanizeSlugOrFilename(std::string_view slug_or_url) {
    std::string_view clean = stripQueryAndFragment(slug_or_url);
    const size_t slash = clean.rfind('/');
    if (slash != std::string_view::npos) {
        clean = clean.substr(slash + 1);
    }
    if (iendsWith(clean, ".litematic")) {
        clean.remove_suffix(10);
    } else if (iendsWith(clean, ".schematic")) {
        clean.remove_suffix(10);
    } else if (iendsWith(clean, ".schem")) {
        clean.remove_suffix(6);
    }
    std::string out;
    out.reserve(clean.size());
    bool cap_next = true;
    for (char c : clean) {
        if (c == '-' || c == '_' || c == '+') {
            if (!out.empty() && out.back() != ' ') {
                out.push_back(' ');
            }
            cap_next = true;
        } else {
            if (cap_next && c >= 'a' && c <= 'z') {
                out.push_back(static_cast<char>(c - 'a' + 'A'));
            } else {
                out.push_back(c);
            }
            cap_next = false;
        }
    }
    return trimCopy(out);
}

// ---------------------------------------------------------------------------
// Minimal dependency-free RFC-8259 JSON parser
// ---------------------------------------------------------------------------

struct JsonValue;
using JsonArray = std::vector<JsonValue>;
using JsonObject = std::vector<std::pair<std::string, JsonValue>>;

struct JsonValue {
    std::variant<std::nullptr_t, bool, int64_t, double, std::string, JsonArray, JsonObject> data;

    bool isNull() const noexcept { return std::holds_alternative<std::nullptr_t>(data); }
    bool isBool() const noexcept { return std::holds_alternative<bool>(data); }
    bool isInt() const noexcept { return std::holds_alternative<int64_t>(data); }
    bool isDouble() const noexcept { return std::holds_alternative<double>(data); }
    bool isString() const noexcept { return std::holds_alternative<std::string>(data); }
    bool isArray() const noexcept { return std::holds_alternative<JsonArray>(data); }
    bool isObject() const noexcept { return std::holds_alternative<JsonObject>(data); }

    const JsonArray* asArray() const noexcept { return std::get_if<JsonArray>(&data); }
    const JsonObject* asObject() const noexcept { return std::get_if<JsonObject>(&data); }
    const std::string* asString() const noexcept { return std::get_if<std::string>(&data); }

    std::string toStringScalar() const {
        if (const auto* s = std::get_if<std::string>(&data)) {
            return *s;
        }
        if (const auto* i = std::get_if<int64_t>(&data)) {
            return std::to_string(*i);
        }
        if (const auto* d = std::get_if<double>(&data)) {
            std::ostringstream oss;
            oss << *d;
            return oss.str();
        }
        if (const auto* b = std::get_if<bool>(&data)) {
            return *b ? "true" : "false";
        }
        return {};
    }

    int64_t toInt64(int64_t fallback = 0) const noexcept {
        if (const auto* i = std::get_if<int64_t>(&data)) {
            return *i;
        }
        if (const auto* d = std::get_if<double>(&data)) {
            return static_cast<int64_t>(*d);
        }
        if (const auto* s = std::get_if<std::string>(&data)) {
            int64_t val = fallback;
            const auto res = std::from_chars(s->data(), s->data() + s->size(), val);
            if (res.ec == std::errc{}) {
                return val;
            }
        }
        return fallback;
    }

    bool toBool(bool fallback = false) const noexcept {
        if (const auto* b = std::get_if<bool>(&data)) {
            return *b;
        }
        if (const auto* i = std::get_if<int64_t>(&data)) {
            return *i != 0;
        }
        if (const auto* s = std::get_if<std::string>(&data)) {
            if (iequals(*s, "true") || *s == "1") return true;
            if (iequals(*s, "false") || *s == "0") return false;
        }
        return fallback;
    }
};

class JsonParser {
public:
    explicit JsonParser(std::string_view input) noexcept : input_(input) {}

    bool parse(JsonValue& out, std::string& error) {
        skipWs();
        if (!parseValue(out, 0, error)) {
            return false;
        }
        skipWs();
        if (pos_ != input_.size()) {
            error = "Unexpected trailing characters after JSON root";
            return false;
        }
        return true;
    }

private:
    std::string_view input_;
    size_t pos_ = 0;

    void skipWs() noexcept {
        while (pos_ < input_.size() && std::isspace(static_cast<unsigned char>(input_[pos_]))) {
            ++pos_;
        }
    }

    bool parseHex4(uint32_t& out) noexcept {
        if (pos_ + 4 > input_.size()) {
            return false;
        }
        uint32_t val = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = input_[pos_++];
            val <<= 4;
            if (c >= '0' && c <= '9') {
                val |= static_cast<uint32_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                val |= static_cast<uint32_t>(c - 'a' + 10);
            } else if (c >= 'A' && c <= 'F') {
                val |= static_cast<uint32_t>(c - 'A' + 10);
            } else {
                return false;
            }
        }
        out = val;
        return true;
    }

    bool parseString(std::string& out, std::string& error) {
        if (pos_ >= input_.size() || input_[pos_] != '"') {
            error = "Expected '\"' to start JSON string";
            return false;
        }
        ++pos_;
        out.clear();
        while (pos_ < input_.size()) {
            const char c = input_[pos_++];
            if (c == '"') {
                return true;
            }
            if (static_cast<unsigned char>(c) < 0x20) {
                error = "Unescaped control character in JSON string";
                return false;
            }
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (pos_ >= input_.size()) {
                error = "Unterminated escape sequence in JSON string";
                return false;
            }
            const char esc = input_[pos_++];
            switch (esc) {
                case '"':  out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/':  out.push_back('/'); break;
                case 'b':  out.push_back('\b'); break;
                case 'f':  out.push_back('\f'); break;
                case 'n':  out.push_back('\n'); break;
                case 'r':  out.push_back('\r'); break;
                case 't':  out.push_back('\t'); break;
                case 'u': {
                    uint32_t cp = 0;
                    if (!parseHex4(cp)) {
                        error = "Invalid \\uXXXX escape in JSON string";
                        return false;
                    }
                    if (cp >= 0xD800u && cp <= 0xDBFFu) {
                        if (pos_ + 2 <= input_.size() && input_[pos_] == '\\' && input_[pos_ + 1] == 'u') {
                            pos_ += 2;
                            uint32_t low = 0;
                            if (!parseHex4(low) || low < 0xDC00u || low > 0xDFFFu) {
                                error = "Invalid UTF-16 surrogate pair in JSON string";
                                return false;
                            }
                            cp = 0x10000u + (((cp - 0xD800u) << 10) | (low - 0xDC00u));
                        }
                    }
                    appendUtf8(cp, out);
                    break;
                }
                default:
                    error = "Invalid escape sequence in JSON string";
                    return false;
            }
        }
        error = "Unterminated JSON string";
        return false;
    }

    bool parseNumber(JsonValue& out, std::string& error) {
        const size_t start = pos_;
        if (input_[pos_] == '-') {
            ++pos_;
        }
        if (pos_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
            error = "Invalid JSON number";
            return false;
        }
        if (input_[pos_] == '0') {
            ++pos_;
        } else {
            while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
                ++pos_;
            }
        }
        bool is_float = false;
        if (pos_ < input_.size() && input_[pos_] == '.') {
            is_float = true;
            ++pos_;
            if (pos_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
                error = "Invalid fractional JSON number";
                return false;
            }
            while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
                ++pos_;
            }
        }
        if (pos_ < input_.size() && (input_[pos_] == 'e' || input_[pos_] == 'E')) {
            is_float = true;
            ++pos_;
            if (pos_ < input_.size() && (input_[pos_] == '+' || input_[pos_] == '-')) {
                ++pos_;
            }
            if (pos_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
                error = "Invalid exponent in JSON number";
                return false;
            }
            while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
                ++pos_;
            }
        }

        const std::string_view num_sv = input_.substr(start, pos_ - start);
        if (!is_float) {
            int64_t ival = 0;
            const auto res = std::from_chars(num_sv.data(), num_sv.data() + num_sv.size(), ival);
            if (res.ec == std::errc{} && res.ptr == num_sv.data() + num_sv.size()) {
                out.data = ival;
                return true;
            }
        }
        double dval = 0.0;
        const std::string num_copy(num_sv);
        char* end = nullptr;
        dval = std::strtod(num_copy.c_str(), &end);
        if (end != num_copy.c_str() + num_copy.size()) {
            error = "Out-of-range JSON number";
            return false;
        }
        out.data = dval;
        return true;
    }

    bool parseValue(JsonValue& out, int depth, std::string& error) {
        if (depth > kMaxJsonDepth) {
            error = "JSON nesting depth exceeded limit";
            return false;
        }
        skipWs();
        if (pos_ >= input_.size()) {
            error = "Unexpected end of JSON input";
            return false;
        }
        const char c = input_[pos_];
        if (c == '{') {
            return parseObject(out, depth + 1, error);
        }
        if (c == '[') {
            return parseArray(out, depth + 1, error);
        }
        if (c == '"') {
            std::string s;
            if (!parseString(s, error)) {
                return false;
            }
            out.data = std::move(s);
            return true;
        }
        if (c == 't') {
            if (input_.substr(pos_, 4) == "true") {
                pos_ += 4;
                out.data = true;
                return true;
            }
            error = "Invalid JSON literal";
            return false;
        }
        if (c == 'f') {
            if (input_.substr(pos_, 5) == "false") {
                pos_ += 5;
                out.data = false;
                return true;
            }
            error = "Invalid JSON literal";
            return false;
        }
        if (c == 'n') {
            if (input_.substr(pos_, 4) == "null") {
                pos_ += 4;
                out.data = nullptr;
                return true;
            }
            error = "Invalid JSON literal";
            return false;
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            return parseNumber(out, error);
        }
        error = "Unexpected character in JSON input";
        return false;
    }

    bool parseArray(JsonValue& out, int depth, std::string& error) {
        ++pos_; // skip '['
        JsonArray arr;
        skipWs();
        if (pos_ < input_.size() && input_[pos_] == ']') {
            ++pos_;
            out.data = std::move(arr);
            return true;
        }
        while (true) {
            JsonValue elem;
            if (!parseValue(elem, depth, error)) {
                return false;
            }
            arr.push_back(std::move(elem));
            skipWs();
            if (pos_ >= input_.size()) {
                error = "Unterminated JSON array";
                return false;
            }
            if (input_[pos_] == ']') {
                ++pos_;
                out.data = std::move(arr);
                return true;
            }
            if (input_[pos_] != ',') {
                error = "Expected ',' or ']' in JSON array";
                return false;
            }
            ++pos_;
        }
    }

    bool parseObject(JsonValue& out, int depth, std::string& error) {
        ++pos_; // skip '{'
        JsonObject obj;
        skipWs();
        if (pos_ < input_.size() && input_[pos_] == '}') {
            ++pos_;
            out.data = std::move(obj);
            return true;
        }
        while (true) {
            skipWs();
            std::string key;
            if (!parseString(key, error)) {
                return false;
            }
            skipWs();
            if (pos_ >= input_.size() || input_[pos_] != ':') {
                error = "Expected ':' after JSON object key";
                return false;
            }
            ++pos_;
            JsonValue val;
            if (!parseValue(val, depth, error)) {
                return false;
            }
            obj.emplace_back(std::move(key), std::move(val));
            skipWs();
            if (pos_ >= input_.size()) {
                error = "Unterminated JSON object";
                return false;
            }
            if (input_[pos_] == '}') {
                ++pos_;
                out.data = std::move(obj);
                return true;
            }
            if (input_[pos_] != ',') {
                error = "Expected ',' or '}' in JSON object";
                return false;
            }
            ++pos_;
        }
    }
};

const JsonValue* findKeyCI(const JsonObject& obj, std::string_view key) noexcept {
    for (const auto& [k, v] : obj) {
        if (iequals(k, key)) {
            return &v;
        }
    }
    return nullptr;
}

const JsonValue* findAnyKeyCI(const JsonObject& obj,
                              std::initializer_list<std::string_view> keys) noexcept {
    for (std::string_view key : keys) {
        if (const JsonValue* v = findKeyCI(obj, key)) {
            if (!v->isNull()) {
                return v;
            }
        }
    }
    return nullptr;
}

std::string extractStringOrNamedField(const JsonValue* v,
                                      std::initializer_list<std::string_view> subkeys) {
    if (!v || v->isNull()) {
        return {};
    }
    if (v->isString() || v->isInt() || v->isDouble()) {
        return v->toStringScalar();
    }
    if (const auto* obj = v->asObject()) {
        if (const JsonValue* sub = findAnyKeyCI(*obj, subkeys)) {
            return sub->toStringScalar();
        }
    }
    return {};
}

void extractTagsFromValue(const JsonValue* v, std::vector<std::string>& out) {
    if (!v || v->isNull()) {
        return;
    }
    if (const auto* s = v->asString()) {
        std::string_view sv(*s);
        size_t start = 0;
        while (start < sv.size()) {
            const size_t comma = sv.find(',', start);
            std::string_view part = (comma == std::string_view::npos)
                                        ? sv.substr(start)
                                        : sv.substr(start, comma - start);
            std::string trimmed = trimCopy(part);
            if (!trimmed.empty()) {
                out.push_back(std::move(trimmed));
            }
            if (comma == std::string_view::npos) {
                break;
            }
            start = comma + 1;
        }
        return;
    }
    if (const auto* arr = v->asArray()) {
        for (const auto& item : *arr) {
            std::string val = extractStringOrNamedField(&item, {"name", "title", "label", "slug"});
            val = trimCopy(val);
            if (!val.empty()) {
                out.push_back(std::move(val));
            }
        }
    }
}

const JsonArray* findItemsArrayRecursive(const JsonObject& obj, int depth) noexcept {
    static constexpr std::array<std::string_view, 8> kListKeys = {
        "items", "schematics", "results", "entries", "hits", "records", "list", "data"
    };
    for (std::string_view k : kListKeys) {
        if (const JsonValue* v = findKeyCI(obj, k)) {
            if (const auto* arr = v->asArray()) {
                return arr;
            }
        }
    }
    if (depth >= 3) {
        return nullptr;
    }
    static constexpr std::array<std::string_view, 5> kContainerKeys = {
        "data", "result", "props", "pageProps", "payload"
    };
    for (std::string_view k : kContainerKeys) {
        if (const JsonValue* v = findKeyCI(obj, k)) {
            if (const auto* sub = v->asObject()) {
                if (const JsonArray* found = findItemsArrayRecursive(*sub, depth + 1)) {
                    return found;
                }
            }
        }
    }
    return nullptr;
}

bool looksLikeCatalogItem(const JsonObject& obj) noexcept {
    return findAnyKeyCI(obj, {"title", "name", "schematicName", "slug", "downloadUrl",
                              "download_url", "fileUrl", "file_url", "id"}) != nullptr;
}

CatalogEntry parseJsonEntry(const JsonObject& obj, std::string_view base_url) {
    CatalogEntry entry;

    if (const JsonValue* v = findAnyKeyCI(obj, {"id", "_id", "schematicId", "schematic_id", "uuid"})) {
        entry.id = trimCopy(v->toStringScalar());
    }
    if (const JsonValue* v = findAnyKeyCI(obj, {"slug", "urlSlug", "url_slug", "handle"})) {
        entry.slug = trimCopy(v->toStringScalar());
    }
    if (const JsonValue* v = findAnyKeyCI(obj, {"title", "name", "schematicName", "schematic_name"})) {
        entry.title = trimCopy(v->toStringScalar());
    }
    if (const JsonValue* v = findAnyKeyCI(obj, {"author", "creator", "username", "uploader", "owner", "user"})) {
        entry.author = trimCopy(extractStringOrNamedField(v, {"name", "displayName", "display_name", "username", "handle"}));
    }
    if (const JsonValue* v = findAnyKeyCI(obj, {"category", "categoryName", "category_name", "type"})) {
        entry.raw_category = trimCopy(extractStringOrNamedField(v, {"name", "title", "label", "slug"}));
    }
    if (const JsonValue* v = findAnyKeyCI(obj, {"tags", "tagList", "tag_list", "labels"})) {
        extractTagsFromValue(v, entry.tags);
    }
    if (const JsonValue* v = findAnyKeyCI(obj, {"categories"})) {
        extractTagsFromValue(v, entry.tags);
        if (entry.raw_category.empty() && !entry.tags.empty()) {
            entry.raw_category = entry.tags.front();
        }
    }

    if (const JsonValue* v = findAnyKeyCI(obj, {
            "downloadUrl", "download_url", "fileUrl", "file_url",
            "schematicUrl", "schematic_url", "litematicUrl", "litematic_url", "file"})) {
        std::string raw = trimCopy(extractStringOrNamedField(v, {"downloadUrl", "download_url", "url", "fileUrl"}));
        if (!raw.empty()) {
            entry.download_url = CatalogParser::resolveUrl(raw, base_url);
        }
    }
    if (entry.download_url.empty()) {
        if (const JsonValue* v = findKeyCI(obj, "url")) {
            std::string raw = trimCopy(v->toStringScalar());
            if (isDirectSchematicFileUrl(raw) || icontains(raw, "/download")) {
                entry.download_url = CatalogParser::resolveUrl(raw, base_url);
            }
        }
    }

    if (const JsonValue* v = findAnyKeyCI(obj, {
            "thumbnailUrl", "thumbnail_url", "thumbnail", "image",
            "imageUrl", "image_url", "previewUrl", "preview_url",
            "preview", "cover", "coverImage", "cover_image"})) {
        std::string raw = trimCopy(extractStringOrNamedField(v, {"url", "src", "imageUrl"}));
        if (!raw.empty()) {
            entry.thumbnail_url = CatalogParser::resolveUrl(raw, base_url);
        }
    }

    if (const JsonValue* v = findAnyKeyCI(obj, {"pageUrl", "page_url", "permalink", "href"})) {
        std::string raw = trimCopy(v->toStringScalar());
        if (!raw.empty()) {
            entry.page_url = CatalogParser::resolveUrl(raw, base_url);
        }
    }
    if (entry.page_url.empty()) {
        if (const JsonValue* v = findKeyCI(obj, "url")) {
            std::string raw = trimCopy(v->toStringScalar());
            if (!raw.empty() && !isDirectSchematicFileUrl(raw)) {
                entry.page_url = CatalogParser::resolveUrl(raw, base_url);
            }
        }
    }
    if (entry.page_url.empty() && !entry.slug.empty()) {
        entry.page_url = CatalogParser::resolveUrl("/schematic/" + entry.slug, base_url);
    }
    if (entry.slug.empty() && !entry.page_url.empty()) {
        entry.slug = extractSlugFromSchematicUrl(entry.page_url);
    }
    if (entry.title.empty() && !entry.slug.empty()) {
        entry.title = humanizeSlugOrFilename(entry.slug);
    } else if (entry.title.empty() && !entry.download_url.empty()) {
        entry.title = humanizeSlugOrFilename(entry.download_url);
    }

    if (const JsonValue* v = findAnyKeyCI(obj, {"description", "summary", "desc"})) {
        entry.description = trimCopy(v->toStringScalar());
    }
    if (const JsonValue* v = findAnyKeyCI(obj, {"fileFormat", "file_format", "format", "fileType", "file_type"})) {
        entry.file_format = toLowerCopy(trimView(v->toStringScalar()));
    }
    if (entry.file_format.empty() && !entry.download_url.empty()) {
        entry.file_format = CatalogParser::inferFileFormat(entry.download_url);
    }
    if (const JsonValue* v = findAnyKeyCI(obj, {"downloads", "downloadCount", "download_count"})) {
        entry.downloads = v->toInt64(0);
    }
    if (const JsonValue* v = findAnyKeyCI(obj, {"likes", "likeCount", "like_count", "stars"})) {
        entry.likes = v->toInt64(0);
    }

    entry.category = CatalogParser::normalizeCategory(entry.raw_category, entry.tags, entry.title);
    return entry;
}

void appendJsonEscaped(std::string_view sv, std::string& out) {
    out.push_back('"');
    for (unsigned char c : sv) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    static constexpr char kHex[] = "0123456789abcdef";
                    out += "\\u00";
                    out.push_back(kHex[(c >> 4) & 0x0F]);
                    out.push_back(kHex[c & 0x0F]);
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    out.push_back('"');
}

// ---------------------------------------------------------------------------
// Lightweight HTML helpers
// ---------------------------------------------------------------------------

struct HtmlAttr {
    std::string name;
    std::string value;
};

// Parses tag attributes starting after the tag name until '>' or '/>'.
// Advances `pos` past '>'.
void parseTagAttributes(std::string_view html, size_t& pos, std::vector<HtmlAttr>& attrs) {
    attrs.clear();
    const size_t n = html.size();
    while (pos < n) {
        while (pos < n && std::isspace(static_cast<unsigned char>(html[pos]))) {
            ++pos;
        }
        if (pos >= n) {
            return;
        }
        if (html[pos] == '>') {
            ++pos;
            return;
        }
        if (html[pos] == '/' && pos + 1 < n && html[pos + 1] == '>') {
            pos += 2;
            return;
        }

        const size_t name_start = pos;
        while (pos < n && !std::isspace(static_cast<unsigned char>(html[pos])) &&
               html[pos] != '=' && html[pos] != '>' && html[pos] != '/') {
            ++pos;
        }
        std::string name = toLowerCopy(html.substr(name_start, pos - name_start));
        while (pos < n && std::isspace(static_cast<unsigned char>(html[pos]))) {
            ++pos;
        }
        std::string value;
        if (pos < n && html[pos] == '=') {
            ++pos;
            while (pos < n && std::isspace(static_cast<unsigned char>(html[pos]))) {
                ++pos;
            }
            if (pos < n && (html[pos] == '"' || html[pos] == '\'')) {
                const char quote = html[pos++];
                const size_t val_start = pos;
                while (pos < n && html[pos] != quote) {
                    ++pos;
                }
                value = CatalogParser::decodeHtmlEntities(html.substr(val_start, pos - val_start));
                if (pos < n && html[pos] == quote) {
                    ++pos;
                }
            } else {
                const size_t val_start = pos;
                while (pos < n && !std::isspace(static_cast<unsigned char>(html[pos])) &&
                       html[pos] != '>') {
                    ++pos;
                }
                value = CatalogParser::decodeHtmlEntities(html.substr(val_start, pos - val_start));
            }
        }
        if (!name.empty()) {
            attrs.push_back({std::move(name), std::move(value)});
        }
    }
}

std::string_view getAttr(const std::vector<HtmlAttr>& attrs, std::string_view name) noexcept {
    for (const auto& a : attrs) {
        if (a.name == name) {
            return a.value;
        }
    }
    return {};
}

std::string stripHtmlTags(std::string_view html) {
    std::string raw;
    raw.reserve(html.size());
    bool in_tag = false;
    for (size_t i = 0; i < html.size(); ++i) {
        const char c = html[i];
        if (c == '<') {
            in_tag = true;
            raw.push_back(' ');
        } else if (c == '>' && in_tag) {
            in_tag = false;
        } else if (!in_tag) {
            raw.push_back(c);
        }
    }
    return collapseWhitespace(CatalogParser::decodeHtmlEntities(raw));
}

bool extractNextDataJson(std::string_view html, std::string_view& out_json) noexcept {
    size_t pos = 0;
    std::vector<HtmlAttr> attrs;
    while (pos < html.size()) {
        const size_t lt = html.find('<', pos);
        if (lt == std::string_view::npos) {
            break;
        }
        if (lt + 7 <= html.size() && iequals(html.substr(lt + 1, 6), "script")) {
            const char next_ch = (lt + 7 < html.size()) ? html[lt + 7] : '>';
            if (std::isspace(static_cast<unsigned char>(next_ch)) || next_ch == '>') {
                size_t p = lt + 7;
                parseTagAttributes(html, p, attrs);
                const std::string_view id = getAttr(attrs, "id");
                const size_t close = html.find("</script", p);
                if (close == std::string_view::npos) {
                    break;
                }
                if (id == "__NEXT_DATA__") {
                    out_json = trimView(html.substr(p, close - p));
                    return !out_json.empty();
                }
                const size_t close_gt = html.find('>', close);
                pos = (close_gt == std::string_view::npos) ? close + 8 : close_gt + 1;
                continue;
            }
        }
        pos = lt + 1;
    }
    return false;
}

bool isRelevantCatalogLink(std::string_view href) noexcept {
    if (href.empty() || href.front() == '#') {
        return false;
    }
    if (icontains(href, "javascript:") || icontains(href, "mailto:")) {
        return false;
    }
    return icontains(href, "/schematic/") || isDirectSchematicFileUrl(href);
}

std::string pickFirstSrcsetUrl(std::string_view srcset) {
    std::string_view first = trimView(srcset);
    const size_t comma = first.find(',');
    if (comma != std::string_view::npos) {
        first = trimView(first.substr(0, comma));
    }
    const size_t sp = first.find_first_of(" \t\r\n");
    if (sp != std::string_view::npos) {
        first = first.substr(0, sp);
    }
    return std::string(first);
}

// Extracts card-level fragments (<article>...</article>, <li ...>...</li>, or <div class="...card...">...</div>).
// Returns ranges [start, end) in `html`.
std::vector<std::pair<size_t, size_t>> findCardRanges(std::string_view html) {
    std::vector<std::pair<size_t, size_t>> ranges;
    std::vector<HtmlAttr> attrs;
    size_t pos = 0;

    while (pos < html.size()) {
        const size_t lt = html.find('<', pos);
        if (lt == std::string_view::npos) {
            break;
        }
        if (lt + 4 <= html.size() && html.substr(lt, 4) == "<!--") {
            const size_t end_c = html.find("-->", lt + 4);
            pos = (end_c == std::string_view::npos) ? html.size() : end_c + 3;
            continue;
        }
        if (lt + 1 >= html.size() || html[lt + 1] == '/') {
            pos = lt + 1;
            continue;
        }

        size_t p = lt + 1;
        while (p < html.size() && !std::isspace(static_cast<unsigned char>(html[p])) &&
               html[p] != '>' && html[p] != '/') {
            ++p;
        }
        const std::string tag = toLowerCopy(html.substr(lt + 1, p - (lt + 1)));
        parseTagAttributes(html, p, attrs);

        bool is_card_tag = (tag == "article");
        if (!is_card_tag && (tag == "div" || tag == "li")) {
            const std::string_view cls = getAttr(attrs, "class");
            if (icontains(cls, "card") || icontains(cls, "schematic-item") ||
                icontains(cls, "catalog-item") || icontains(cls, "grid-item")) {
                is_card_tag = true;
            }
        }

        if (!is_card_tag) {
            pos = p;
            continue;
        }

        // Find matching closing </tag>
        int depth = 1;
        size_t scan = p;
        size_t close_end = std::string_view::npos;
        while (scan < html.size() && depth > 0) {
            const size_t next_lt = html.find('<', scan);
            if (next_lt == std::string_view::npos) {
                break;
            }
            if (next_lt + 1 < html.size() && html[next_lt + 1] == '/') {
                size_t np = next_lt + 2;
                while (np < html.size() && !std::isspace(static_cast<unsigned char>(html[np])) &&
                       html[np] != '>') {
                    ++np;
                }
                const std::string ctag = toLowerCopy(html.substr(next_lt + 2, np - (next_lt + 2)));
                const size_t gt = html.find('>', np);
                scan = (gt == std::string_view::npos) ? html.size() : gt + 1;
                if (ctag == tag) {
                    --depth;
                    if (depth == 0) {
                        close_end = scan;
                        break;
                    }
                }
            } else {
                size_t np = next_lt + 1;
                while (np < html.size() && !std::isspace(static_cast<unsigned char>(html[np])) &&
                       html[np] != '>' && html[np] != '/') {
                    ++np;
                }
                const std::string otag = toLowerCopy(html.substr(next_lt + 1, np - (next_lt + 1)));
                const size_t gt = html.find('>', np);
                const bool self_close = (gt != std::string_view::npos && gt > next_lt && html[gt - 1] == '/');
                scan = (gt == std::string_view::npos) ? html.size() : gt + 1;
                if (!self_close && otag == tag) {
                    ++depth;
                }
            }
        }

        if (close_end != std::string_view::npos) {
            const std::string_view fragment = html.substr(lt, close_end - lt);
            if (icontains(fragment, "/schematic/") || icontains(fragment, ".litematic") ||
                icontains(fragment, ".schem")) {
                ranges.emplace_back(lt, close_end);
                pos = close_end;
                continue;
            }
        }
        pos = p;
    }
    return ranges;
}

void parseCardFragment(std::string_view frag,
                       std::string_view base_url,
                       CatalogEntry& out,
                       bool& has_relevant_link) {
    has_relevant_link = false;
    std::vector<HtmlAttr> attrs;
    size_t pos = 0;

    std::string heading_title;
    std::string anchor_title;
    std::string img_alt;

    while (pos < frag.size()) {
        const size_t lt = frag.find('<', pos);
        if (lt == std::string_view::npos) {
            break;
        }
        if (lt + 1 >= frag.size() || frag[lt + 1] == '/') {
            pos = lt + 1;
            continue;
        }

        size_t p = lt + 1;
        while (p < frag.size() && !std::isspace(static_cast<unsigned char>(frag[p])) &&
               frag[p] != '>' && frag[p] != '/') {
            ++p;
        }
        const std::string tag = toLowerCopy(frag.substr(lt + 1, p - (lt + 1)));
        parseTagAttributes(frag, p, attrs);

        if (tag == "a") {
            const std::string_view href = getAttr(attrs, "href");
            const size_t close_a = frag.find("</a>", p);
            const std::string inner = (close_a != std::string_view::npos)
                                          ? stripHtmlTags(frag.substr(p, close_a - p))
                                          : std::string();

            if (isRelevantCatalogLink(href)) {
                has_relevant_link = true;
                const std::string resolved = CatalogParser::resolveUrl(href, base_url);
                if (isDirectSchematicFileUrl(href) || icontains(href, "/download")) {
                    if (out.download_url.empty()) {
                        out.download_url = resolved;
                        out.file_format = CatalogParser::inferFileFormat(resolved);
                    }
                } else if (icontains(href, "/schematic/")) {
                    if (out.page_url.empty()) {
                        out.page_url = resolved;
                    }
                    if (out.slug.empty()) {
                        out.slug = extractSlugFromSchematicUrl(resolved);
                    }
                }

                if (anchor_title.empty()) {
                    const std::string_view t = getAttr(attrs, "title");
                    const std::string_view al = getAttr(attrs, "aria-label");
                    if (!t.empty()) {
                        anchor_title = trimCopy(t);
                    } else if (!al.empty()) {
                        anchor_title = trimCopy(al);
                    } else if (!inner.empty() && !iequals(inner, "download") &&
                               !iequals(inner, "view") && !iequals(inner, "details")) {
                        anchor_title = inner;
                    }
                }
            } else if (icontains(href, "category=") || icontains(href, "/category/")) {
                if (!inner.empty()) {
                    if (out.raw_category.empty()) {
                        out.raw_category = inner;
                    }
                    out.tags.push_back(inner);
                }
            }

            if (const std::string_view dl = getAttr(attrs, "data-download-url"); !dl.empty() && out.download_url.empty()) {
                out.download_url = CatalogParser::resolveUrl(dl, base_url);
                out.file_format = CatalogParser::inferFileFormat(out.download_url);
            }
        } else if (tag == "img") {
            if (out.thumbnail_url.empty()) {
                std::string_view src = getAttr(attrs, "src");
                if (src.empty()) src = getAttr(attrs, "data-src");
                if (src.empty()) src = getAttr(attrs, "data-lazy-src");
                std::string chosen = std::string(src);
                if (chosen.empty()) {
                    const std::string_view srcset = getAttr(attrs, "srcset");
                    if (!srcset.empty()) {
                        chosen = pickFirstSrcsetUrl(srcset);
                    }
                }
                if (!chosen.empty()) {
                    out.thumbnail_url = CatalogParser::resolveUrl(chosen, base_url);
                }
            }
            if (img_alt.empty()) {
                const std::string_view alt = getAttr(attrs, "alt");
                if (!alt.empty()) {
                    img_alt = trimCopy(alt);
                }
            }
        } else if (tag == "h1" || tag == "h2" || tag == "h3" || tag == "h4") {
            if (heading_title.empty()) {
                const std::string close_tag = "</" + tag + ">";
                const size_t close_h = frag.find(close_tag, p);
                if (close_h != std::string_view::npos) {
                    heading_title = stripHtmlTags(frag.substr(p, close_h - p));
                }
            }
        } else {
            const std::string_view cls = getAttr(attrs, "class");
            if (!cls.empty()) {
                const std::string close_tag = "</" + tag + ">";
                const size_t close_el = frag.find(close_tag, p);
                if (close_el != std::string_view::npos) {
                    const std::string inner = stripHtmlTags(frag.substr(p, close_el - p));
                    if (!inner.empty()) {
                        if (out.author.empty() &&
                            (icontains(cls, "author") || icontains(cls, "creator") ||
                             icontains(cls, "uploader") || icontains(cls, "username"))) {
                            std::string_view av(inner);
                            if (av.size() >= 3 && iequals(av.substr(0, 3), "by ")) {
                                av.remove_prefix(3);
                            }
                            out.author = trimCopy(av);
                        } else if (icontains(cls, "category") || icontains(cls, "badge") ||
                                   icontains(cls, "tag") || icontains(cls, "chip")) {
                            if (out.raw_category.empty() && icontains(cls, "category")) {
                                out.raw_category = inner;
                            }
                            out.tags.push_back(inner);
                        } else if (heading_title.empty() &&
                                   (icontains(cls, "title") || icontains(cls, "name"))) {
                            heading_title = inner;
                        }
                    }
                }
            }
        }

        pos = p;
    }

    if (!heading_title.empty()) {
        out.title = heading_title;
    } else if (!anchor_title.empty()) {
        out.title = anchor_title;
    } else if (!img_alt.empty()) {
        out.title = img_alt;
    } else if (!out.slug.empty()) {
        out.title = humanizeSlugOrFilename(out.slug);
    } else if (!out.download_url.empty()) {
        out.title = humanizeSlugOrFilename(out.download_url);
    }

    if (out.author.empty()) {
        const std::string plain = stripHtmlTags(frag);
        const size_t by_pos = plain.find("by ");
        if (by_pos != std::string::npos) {
            std::string_view rest = std::string_view(plain).substr(by_pos + 3);
            const size_t end = rest.find_first_of("|\n\r·•");
            if (end != std::string_view::npos) {
                rest = rest.substr(0, end);
            }
            std::string candidate = trimCopy(rest);
            if (!candidate.empty() && candidate.size() <= 40) {
                out.author = std::move(candidate);
            }
        }
    }

    out.category = CatalogParser::normalizeCategory(out.raw_category, out.tags, out.title);
}

void mergeOrAppendEntry(std::vector<CatalogEntry>& entries, CatalogEntry&& candidate) {
    auto sameEntry = [&](const CatalogEntry& existing) {
        if (!candidate.page_url.empty() && existing.page_url == candidate.page_url) {
            return true;
        }
        if (!candidate.slug.empty() && existing.slug == candidate.slug) {
            return true;
        }
        if (!candidate.download_url.empty() && existing.download_url == candidate.download_url) {
            return true;
        }
        return false;
    };

    for (auto& existing : entries) {
        if (sameEntry(existing)) {
            if (existing.title.empty()) existing.title = std::move(candidate.title);
            if (existing.author.empty()) existing.author = std::move(candidate.author);
            if (existing.download_url.empty()) existing.download_url = std::move(candidate.download_url);
            if (existing.file_format.empty()) existing.file_format = std::move(candidate.file_format);
            if (existing.thumbnail_url.empty()) existing.thumbnail_url = std::move(candidate.thumbnail_url);
            if (existing.page_url.empty()) existing.page_url = std::move(candidate.page_url);
            if (existing.slug.empty()) existing.slug = std::move(candidate.slug);
            if (existing.raw_category.empty()) existing.raw_category = std::move(candidate.raw_category);
            if (existing.category == CatalogCategory::Other && candidate.category != CatalogCategory::Other) {
                existing.category = candidate.category;
            }
            return;
        }
    }
    entries.push_back(std::move(candidate));
}

} // namespace

// ---------------------------------------------------------------------------
// CatalogParser public methods
// ---------------------------------------------------------------------------

CatalogParseResult CatalogParser::parseResponse(std::string_view response_body,
                                                std::string_view base_url) {
    const std::string_view trimmed = trimView(response_body);
    if (trimmed.empty()) {
        CatalogParseResult res;
        res.error = "Empty response body";
        return res;
    }
    if (trimmed.front() == '{' || trimmed.front() == '[') {
        return parseJson(trimmed, base_url);
    }
    return parseHtml(trimmed, base_url);
}

CatalogParseResult CatalogParser::parseJson(std::string_view json_text,
                                            std::string_view base_url) {
    CatalogParseResult result;
    result.is_json = true;

    const std::string_view trimmed = trimView(json_text);
    if (trimmed.empty()) {
        result.error = "Empty JSON input";
        return result;
    }

    JsonValue root;
    JsonParser parser(trimmed);
    if (!parser.parse(root, result.error)) {
        return result;
    }

    const JsonArray* items = nullptr;
    if (const auto* arr = root.asArray()) {
        items = arr;
    } else if (const auto* obj = root.asObject()) {
        if (const JsonValue* v = findAnyKeyCI(*obj, {"total", "totalCount", "total_count", "count"})) {
            result.total_count = v->toInt64(0);
        }
        if (const JsonValue* v = findAnyKeyCI(*obj, {"page", "currentPage", "current_page"})) {
            result.page = static_cast<int32_t>(v->toInt64(1));
        }
        if (const JsonValue* v = findAnyKeyCI(*obj, {"hasMore", "has_more", "hasNext", "has_next"})) {
            result.has_more = v->toBool(false);
        }

        items = findItemsArrayRecursive(*obj, 0);
        if (!items && looksLikeCatalogItem(*obj)) {
            CatalogEntry single = parseJsonEntry(*obj, base_url);
            if (!single.title.empty() || !single.page_url.empty() || !single.download_url.empty()) {
                result.entries.push_back(std::move(single));
            }
            result.ok = true;
            if (result.total_count == 0) {
                result.total_count = static_cast<int64_t>(result.entries.size());
            }
            return result;
        }
    }

    if (!items) {
        result.error = "JSON response does not contain a recognized catalog array";
        return result;
    }

    result.entries.reserve(items->size());
    for (const auto& item : *items) {
        if (const auto* item_obj = item.asObject()) {
            CatalogEntry entry = parseJsonEntry(*item_obj, base_url);
            if (!entry.title.empty() || !entry.page_url.empty() ||
                !entry.download_url.empty() || !entry.slug.empty()) {
                mergeOrAppendEntry(result.entries, std::move(entry));
            }
        }
    }

    result.ok = true;
    if (result.total_count == 0) {
        result.total_count = static_cast<int64_t>(result.entries.size());
    }
    return result;
}

CatalogParseResult CatalogParser::parseHtml(std::string_view html_text,
                                            std::string_view base_url) {
    CatalogParseResult result;
    result.is_json = false;

    const std::string_view trimmed = trimView(html_text);
    if (trimmed.empty()) {
        result.error = "Empty HTML input";
        return result;
    }

    // 1. Prefer embedded Next.js __NEXT_DATA__ JSON if present and non-empty.
    std::string_view next_json;
    if (extractNextDataJson(trimmed, next_json)) {
        CatalogParseResult json_res = parseJson(next_json, base_url);
        if (json_res.ok && !json_res.entries.empty()) {
            return json_res;
        }
    }

    // 2. Card-level extraction for <article>, <li>, or <div class="...card..."> blocks.
    const auto card_ranges = findCardRanges(trimmed);
    for (const auto& [start, end] : card_ranges) {
        CatalogEntry entry;
        bool has_link = false;
        parseCardFragment(trimmed.substr(start, end - start), base_url, entry, has_link);
        if (has_link) {
            mergeOrAppendEntry(result.entries, std::move(entry));
        }
    }

    // 3. Anchor-level fallback outside already-extracted cards.
    auto insideCard = [&](size_t offset) noexcept {
        for (const auto& [s, e] : card_ranges) {
            if (offset >= s && offset < e) {
                return true;
            }
        }
        return false;
    };

    std::vector<HtmlAttr> attrs;
    size_t pos = 0;
    while (pos < trimmed.size()) {
        const size_t lt = trimmed.find('<', pos);
        if (lt == std::string_view::npos) {
            break;
        }
        if (lt + 2 <= trimmed.size() && iequals(trimmed.substr(lt + 1, 1), "a")) {
            const char next_ch = (lt + 2 < trimmed.size()) ? trimmed[lt + 2] : '>';
            if (std::isspace(static_cast<unsigned char>(next_ch)) || next_ch == '>') {
                size_t p = lt + 2;
                parseTagAttributes(trimmed, p, attrs);
                if (!insideCard(lt)) {
                    const std::string_view href = getAttr(attrs, "href");
                    if (isRelevantCatalogLink(href)) {
                        CatalogEntry entry;
                        const std::string resolved = resolveUrl(href, base_url);
                        if (isDirectSchematicFileUrl(href) || icontains(href, "/download")) {
                            entry.download_url = resolved;
                            entry.file_format = inferFileFormat(resolved);
                        } else {
                            entry.page_url = resolved;
                            entry.slug = extractSlugFromSchematicUrl(resolved);
                        }

                        const size_t close_a = trimmed.find("</a>", p);
                        std::string inner;
                        if (close_a != std::string_view::npos) {
                            inner = stripHtmlTags(trimmed.substr(p, close_a - p));
                        }
                        const std::string_view t = getAttr(attrs, "title");
                        const std::string_view al = getAttr(attrs, "aria-label");
                        if (!t.empty()) {
                            entry.title = trimCopy(t);
                        } else if (!al.empty()) {
                            entry.title = trimCopy(al);
                        } else if (!inner.empty()) {
                            entry.title = inner;
                        } else if (!entry.slug.empty()) {
                            entry.title = humanizeSlugOrFilename(entry.slug);
                        } else {
                            entry.title = humanizeSlugOrFilename(resolved);
                        }

                        entry.category = normalizeCategory({}, {}, entry.title);
                        mergeOrAppendEntry(result.entries, std::move(entry));
                    }
                }
                pos = p;
                continue;
            }
        }
        pos = lt + 1;
    }

    result.ok = !result.entries.empty();
    result.total_count = static_cast<int64_t>(result.entries.size());
    if (!result.ok) {
        result.error = "No schematic entries found in HTML response";
    }
    return result;
}

std::string CatalogParser::serializeToJson(const CatalogParseResult& result) {
    std::string out;
    out.reserve(512 + result.entries.size() * 256);
    out += "{\"totalCount\":";
    out += std::to_string(result.total_count);
    out += ",\"page\":";
    out += std::to_string(result.page);
    out += ",\"hasMore\":";
    out += (result.has_more ? "true" : "false");
    out += ",\"items\":[";

    for (size_t i = 0; i < result.entries.size(); ++i) {
        if (i > 0) {
            out.push_back(',');
        }
        const auto& e = result.entries[i];
        out += "{\"id\":";
        appendJsonEscaped(e.id, out);
        out += ",\"slug\":";
        appendJsonEscaped(e.slug, out);
        out += ",\"title\":";
        appendJsonEscaped(e.title, out);
        out += ",\"author\":";
        appendJsonEscaped(e.author, out);
        out += ",\"category\":";
        appendJsonEscaped(e.raw_category.empty() ? categoryToString(e.category)
                                                 : std::string_view(e.raw_category),
                          out);
        out += ",\"normalizedCategory\":";
        appendJsonEscaped(categoryToString(e.category), out);
        out += ",\"tags\":[";
        for (size_t t = 0; t < e.tags.size(); ++t) {
            if (t > 0) out.push_back(',');
            appendJsonEscaped(e.tags[t], out);
        }
        out += "],\"pageUrl\":";
        appendJsonEscaped(e.page_url, out);
        out += ",\"downloadUrl\":";
        appendJsonEscaped(e.download_url, out);
        out += ",\"thumbnailUrl\":";
        appendJsonEscaped(e.thumbnail_url, out);
        out += ",\"description\":";
        appendJsonEscaped(e.description, out);
        out += ",\"fileFormat\":";
        appendJsonEscaped(e.file_format, out);
        out += ",\"downloads\":";
        out += std::to_string(e.downloads);
        out += ",\"likes\":";
        out += std::to_string(e.likes);
        out.push_back('}');
    }

    out += "]}";
    return out;
}

CatalogCategory CatalogParser::normalizeCategory(std::string_view raw_category) noexcept {
    const std::string_view trimmed = trimView(raw_category);
    if (trimmed.empty()) {
        return CatalogCategory::Other;
    }

    // Exact canonical names first
    if (iequals(trimmed, "all")) return CatalogCategory::All;
    if (iequals(trimmed, "houses") || iequals(trimmed, "house")) return CatalogCategory::Houses;
    if (iequals(trimmed, "redstone")) return CatalogCategory::Redstone;
    if (iequals(trimmed, "farms") || iequals(trimmed, "farm")) return CatalogCategory::Farms;
    if (iequals(trimmed, "medieval")) return CatalogCategory::Medieval;
    if (iequals(trimmed, "modern")) return CatalogCategory::Modern;
    if (iequals(trimmed, "statues") || iequals(trimmed, "statue")) return CatalogCategory::Statues;
    if (iequals(trimmed, "other")) return CatalogCategory::Other;

    // Keyword / synonym matching (order chosen to avoid false positives)
    if (icontains(trimmed, "farm") || icontains(trimmed, "grinder") ||
        icontains(trimmed, "breeder") || icontains(trimmed, "crop") ||
        icontains(trimmed, "villager") || icontains(trimmed, "sugarcane") ||
        icontains(trimmed, "bamboo") || icontains(trimmed, "kelp") ||
        icontains(trimmed, "cactus")) {
        return CatalogCategory::Farms;
    }
    if (icontains(trimmed, "redstone") || icontains(trimmed, "contraption") ||
        icontains(trimmed, "piston") || icontains(trimmed, "flying machine") ||
        icontains(trimmed, "sorter") || icontains(trimmed, "storage system") ||
        icontains(trimmed, "comparator") || icontains(trimmed, "tnt")) {
        return CatalogCategory::Redstone;
    }
    if (icontains(trimmed, "medieval") || icontains(trimmed, "castle") ||
        icontains(trimmed, "fortress") || icontains(trimmed, "citadel") ||
        icontains(trimmed, "tavern") || icontains(trimmed, "blacksmith") ||
        icontains(trimmed, "cathedral") || icontains(trimmed, "gothic") ||
        icontains(trimmed, "kingdom") || icontains(trimmed, "fantasy") ||
        icontains(trimmed, "keep")) {
        return CatalogCategory::Medieval;
    }
    if (icontains(trimmed, "modern") || icontains(trimmed, "contemporary") ||
        icontains(trimmed, "skyscraper") || icontains(trimmed, "futuristic") ||
        icontains(trimmed, "sci-fi") || icontains(trimmed, "scifi") ||
        icontains(trimmed, "cyberpunk") || icontains(trimmed, "minimalist") ||
        icontains(trimmed, "penthouse") || icontains(trimmed, "apartment")) {
        return CatalogCategory::Modern;
    }
    if (icontains(trimmed, "statue") || icontains(trimmed, "sculpture") ||
        icontains(trimmed, "pixel art") || icontains(trimmed, "pixelart") ||
        icontains(trimmed, "bust") || icontains(trimmed, "monument")) {
        return CatalogCategory::Statues;
    }
    if (icontains(trimmed, "house") || icontains(trimmed, "home") ||
        icontains(trimmed, "cottage") || icontains(trimmed, "villa") ||
        icontains(trimmed, "mansion") || icontains(trimmed, "cabin") ||
        icontains(trimmed, "manor") || icontains(trimmed, "hut") ||
        icontains(trimmed, "starter base") || icontains(trimmed, "survival base")) {
        return CatalogCategory::Houses;
    }

    return CatalogCategory::Other;
}

CatalogCategory CatalogParser::normalizeCategory(std::string_view raw_category,
                                                 const std::vector<std::string>& tags,
                                                 std::string_view fallback_text) noexcept {
    CatalogCategory cat = normalizeCategory(raw_category);
    if (cat != CatalogCategory::Other) {
        return cat;
    }
    for (const auto& tag : tags) {
        cat = normalizeCategory(tag);
        if (cat != CatalogCategory::Other) {
            return cat;
        }
    }
    if (!fallback_text.empty()) {
        cat = normalizeCategory(fallback_text);
        if (cat != CatalogCategory::Other) {
            return cat;
        }
    }
    return CatalogCategory::Other;
}

std::string_view CatalogParser::categoryToString(CatalogCategory category) noexcept {
    switch (category) {
        case CatalogCategory::All:      return "All";
        case CatalogCategory::Houses:   return "Houses";
        case CatalogCategory::Redstone: return "Redstone";
        case CatalogCategory::Farms:    return "Farms";
        case CatalogCategory::Medieval: return "Medieval";
        case CatalogCategory::Modern:   return "Modern";
        case CatalogCategory::Statues:  return "Statues";
        case CatalogCategory::Other:    return "Other";
    }
    return "Other";
}

std::string CatalogParser::resolveUrl(std::string_view url, std::string_view base_url) {
    const std::string_view u = trimView(url);
    if (u.empty()) {
        return {};
    }
    if (icontains(u.substr(0, std::min<size_t>(u.size(), 8)), "http://") ||
        icontains(u.substr(0, std::min<size_t>(u.size(), 8)), "https://") ||
        icontains(u.substr(0, std::min<size_t>(u.size(), 5)), "data:")) {
        return std::string(u);
    }

    std::string_view base = trimView(base_url);
    if (base.empty()) {
        base = kDefaultBaseUrl;
    }
    while (!base.empty() && base.back() == '/') {
        base.remove_suffix(1);
    }

    if (u.size() >= 2 && u[0] == '/' && u[1] == '/') {
        const size_t scheme_end = base.find("://");
        std::string_view scheme = (scheme_end != std::string_view::npos)
                                      ? base.substr(0, scheme_end)
                                      : std::string_view("https");
        return std::string(scheme) + ":" + std::string(u);
    }

    // Extract scheme://host[:port] from base
    std::string_view origin = base;
    const size_t scheme_pos = base.find("://");
    if (scheme_pos != std::string_view::npos) {
        const size_t path_pos = base.find('/', scheme_pos + 3);
        if (path_pos != std::string_view::npos) {
            origin = base.substr(0, path_pos);
        }
    }

    if (u.front() == '/') {
        return std::string(origin) + std::string(u);
    }
    return std::string(origin) + "/" + std::string(u);
}

std::string CatalogParser::decodeHtmlEntities(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (size_t i = 0; i < input.size(); ++i) {
        if (input[i] != '&') {
            out.push_back(input[i]);
            continue;
        }
        const size_t semi = input.find(';', i + 1);
        if (semi == std::string_view::npos || semi - i > 12) {
            out.push_back('&');
            continue;
        }
        const std::string_view ent = input.substr(i + 1, semi - (i + 1));
        if (ent == "amp") {
            out.push_back('&');
            i = semi;
        } else if (ent == "lt") {
            out.push_back('<');
            i = semi;
        } else if (ent == "gt") {
            out.push_back('>');
            i = semi;
        } else if (ent == "quot") {
            out.push_back('"');
            i = semi;
        } else if (ent == "apos" || ent == "#39") {
            out.push_back('\'');
            i = semi;
        } else if (ent == "nbsp") {
            out.push_back(' ');
            i = semi;
        } else if (!ent.empty() && ent[0] == '#') {
            uint32_t cp = 0;
            bool parsed = false;
            if (ent.size() > 2 && (ent[1] == 'x' || ent[1] == 'X')) {
                const auto res = std::from_chars(ent.data() + 2, ent.data() + ent.size(), cp, 16);
                parsed = (res.ec == std::errc{} && res.ptr == ent.data() + ent.size());
            } else if (ent.size() > 1) {
                const auto res = std::from_chars(ent.data() + 1, ent.data() + ent.size(), cp, 10);
                parsed = (res.ec == std::errc{} && res.ptr == ent.data() + ent.size());
            }
            if (parsed && cp > 0 && cp <= 0x10FFFFu) {
                appendUtf8(cp, out);
                i = semi;
            } else {
                out.push_back('&');
            }
        } else {
            out.push_back('&');
        }
    }
    return out;
}

std::string CatalogParser::inferFileFormat(std::string_view url_or_name) {
    const std::string_view clean = stripQueryAndFragment(trimView(url_or_name));
    if (iendsWith(clean, ".litematic")) return "litematic";
    if (iendsWith(clean, ".schem")) return "schem";
    if (iendsWith(clean, ".schematic")) return "schematic";
    return {};
}

// ---------------------------------------------------------------------------
// CatalogCache
// ---------------------------------------------------------------------------

CatalogCache::CatalogCache(std::filesystem::path cache_dir)
    : cache_dir_(std::move(cache_dir)) {}

std::string CatalogCache::makeKeyHash(std::string_view key) {
    uint64_t h = 14695981039346656037ULL;
    for (unsigned char c : key) {
        h ^= c;
        h *= 1099511628211ULL;
    }

    std::string prefix;
    prefix.reserve(32);
    for (char c : key) {
        if (prefix.size() >= 32) {
            break;
        }
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_') {
            prefix.push_back(c);
        } else if (prefix.empty() || prefix.back() != '_') {
            prefix.push_back('_');
        }
    }
    while (!prefix.empty() && prefix.back() == '_') {
        prefix.pop_back();
    }
    if (prefix.empty()) {
        prefix = "catalog";
    }

    static constexpr char kHex[] = "0123456789abcdef";
    std::string hex(16, '0');
    for (int i = 15; i >= 0; --i) {
        hex[static_cast<size_t>(i)] = kHex[h & 0xFu];
        h >>= 4;
    }
    return prefix + "_" + hex;
}

std::filesystem::path CatalogCache::rawPathFor(std::string_view key) const {
    return cache_dir_ / (makeKeyHash(key) + ".raw");
}

std::filesystem::path CatalogCache::parsedPathFor(std::string_view key) const {
    return cache_dir_ / (makeKeyHash(key) + ".json");
}

bool CatalogCache::writeFileAtomic(const std::filesystem::path& target,
                                   std::string_view content) {
    std::error_code ec;
    if (!target.parent_path().empty()) {
        std::filesystem::create_directories(target.parent_path(), ec);
        if (ec) {
            return false;
        }
    }

    std::filesystem::path tmp = target;
    tmp += ".tmp";

    {
        std::ofstream ofs(tmp, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) {
            return false;
        }
        ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
        ofs.flush();
        if (!ofs.good()) {
            ofs.close();
            std::filesystem::remove(tmp, ec);
            return false;
        }
    }

    std::filesystem::rename(tmp, target, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return false;
    }
    return true;
}

bool CatalogCache::isFileFresh(const std::filesystem::path& target,
                               std::chrono::seconds max_age) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(target, ec)) {
        return false;
    }
    if (max_age == std::chrono::seconds::max()) {
        return true;
    }
    if (max_age.count() <= 0) {
        return false;
    }
    const auto mtime = std::filesystem::last_write_time(target, ec);
    if (ec) {
        return false;
    }
    const auto now = std::filesystem::file_time_type::clock::now();
    if (now <= mtime) {
        return true;
    }
    return (now - mtime) <= max_age;
}

bool CatalogCache::readFileIfFresh(const std::filesystem::path& target,
                                   std::chrono::seconds max_age,
                                   std::string& out_content) {
    if (!isFileFresh(target, max_age)) {
        return false;
    }
    std::ifstream ifs(target, std::ios::binary);
    if (!ifs.is_open()) {
        return false;
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    if (ifs.bad()) {
        return false;
    }
    out_content = oss.str();
    return true;
}

bool CatalogCache::saveRawResponse(std::string_view key, std::string_view payload) const {
    return writeFileAtomic(rawPathFor(key), payload);
}

bool CatalogCache::loadRawResponse(std::string_view key,
                                   std::string& out_payload,
                                   std::chrono::seconds max_age) const {
    return readFileIfFresh(rawPathFor(key), max_age, out_payload);
}

bool CatalogCache::saveCatalog(std::string_view key, const CatalogParseResult& result) const {
    const std::string json = CatalogParser::serializeToJson(result);
    return writeFileAtomic(parsedPathFor(key), json);
}

bool CatalogCache::loadCatalog(std::string_view key,
                               CatalogParseResult& out_result,
                               std::chrono::seconds max_age) const {
    std::string json;
    if (!readFileIfFresh(parsedPathFor(key), max_age, json)) {
        return false;
    }
    out_result = CatalogParser::parseJson(json);
    return out_result.ok;
}

bool CatalogCache::isFresh(std::string_view key,
                           bool parsed_catalog,
                           std::chrono::seconds max_age) const {
    return isFileFresh(parsed_catalog ? parsedPathFor(key) : rawPathFor(key), max_age);
}

bool CatalogCache::invalidate(std::string_view key) const {
    std::error_code ec1;
    std::error_code ec2;
    const bool r1 = std::filesystem::remove(rawPathFor(key), ec1);
    const bool r2 = std::filesystem::remove(parsedPathFor(key), ec2);
    return r1 || r2;
}

size_t CatalogCache::pruneExpired(std::chrono::seconds max_age) const {
    std::error_code ec;
    if (!std::filesystem::is_directory(cache_dir_, ec)) {
        return 0;
    }
    size_t removed = 0;
    for (const auto& entry : std::filesystem::directory_iterator(cache_dir_, ec)) {
        if (!entry.is_regular_file(ec)) {
            continue;
        }
        const auto ext = entry.path().extension();
        if (ext != ".raw" && ext != ".json") {
            continue;
        }
        if (!isFileFresh(entry.path(), max_age)) {
            if (std::filesystem::remove(entry.path(), ec)) {
                ++removed;
            }
        }
    }
    return removed;
}

size_t CatalogCache::clear() const {
    std::error_code ec;
    if (!std::filesystem::is_directory(cache_dir_, ec)) {
        return 0;
    }
    size_t removed = 0;
    for (const auto& entry : std::filesystem::directory_iterator(cache_dir_, ec)) {
        if (!entry.is_regular_file(ec)) {
            continue;
        }
        const auto ext = entry.path().extension();
        if (ext == ".raw" || ext == ".json" || ext == ".tmp") {
            if (std::filesystem::remove(entry.path(), ec)) {
                ++removed;
            }
        }
    }
    return removed;
}

} // namespace litematica

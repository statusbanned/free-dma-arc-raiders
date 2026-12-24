// C++20, Windows x64, BasePanel: loot layout catalog parser/serializer/matcher.
#include "custom_items.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <unordered_map>

namespace base {
namespace {

constexpr const char* kSchemaName = "arc_panel_loot_layout";
constexpr int kSchemaVersion = 1;

struct JsonValue {
    enum class Type { Null, Bool, Number, String, Array, Object } type{Type::Null};
    bool boolean{};
    double number{};
    std::string string;
    std::vector<JsonValue> array;
    std::unordered_map<std::string, JsonValue> object;

    const JsonValue* get(const char* key) const {
        if (type != Type::Object) return nullptr;
        const auto it = object.find(key);
        return it == object.end() ? nullptr : &it->second;
    }
    double num(double fallback = 0.0) const { return type == Type::Number ? number : fallback; }
    bool boolean_or(bool fallback = false) const { return type == Type::Bool ? boolean : fallback; }
    std::string text() const { return type == Type::String ? string : std::string{}; }
};

class JsonParser {
public:
    explicit JsonParser(const std::string& s) : s_(s) {}
    bool parse(JsonValue& out) {
        skip();
        if (!parse_value(out)) return false;
        skip();
        return pos_ == s_.size();
    }
private:
    const std::string& s_;
    std::size_t pos_{};

    void skip() {
        while (pos_ < s_.size() && (s_[pos_] == ' ' || s_[pos_] == '\t' ||
            s_[pos_] == '\r' || s_[pos_] == '\n')) ++pos_;
    }
    bool consume(char c) {
        skip();
        if (pos_ < s_.size() && s_[pos_] == c) { ++pos_; return true; }
        return false;
    }
    static void append_utf8(std::string& out, unsigned cp) {
        if (cp <= 0x7f) out.push_back(static_cast<char>(cp));
        else if (cp <= 0x7ff) {
            out.push_back(static_cast<char>(0xc0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
        } else if (cp <= 0xffff) {
            out.push_back(static_cast<char>(0xe0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
        } else {
            out.push_back(static_cast<char>(0xf0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
        }
    }
    bool parse_string(std::string& out) {
        skip();
        if (pos_ >= s_.size() || s_[pos_] != '"') return false;
        ++pos_;
        out.clear();
        while (pos_ < s_.size()) {
            const unsigned char c = static_cast<unsigned char>(s_[pos_++]);
            if (c == '"') return true;
            if (c != '\\') { out.push_back(static_cast<char>(c)); continue; }
            if (pos_ >= s_.size()) return false;
            const char esc = s_[pos_++];
            switch (esc) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                if (pos_ + 4 > s_.size()) return false;
                unsigned cp = 0;
                for (int i = 0; i < 4; ++i) {
                    const char h = s_[pos_++];
                    cp <<= 4;
                    if (h >= '0' && h <= '9') cp |= static_cast<unsigned>(h - '0');
                    else if (h >= 'a' && h <= 'f') cp |= static_cast<unsigned>(h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F') cp |= static_cast<unsigned>(h - 'A' + 10);
                    else return false;
                }
                append_utf8(out, cp);
                break;
            }
            default: return false;
            }
        }
        return false;
    }
    bool parse_number(double& out) {
        skip();
        const std::size_t start = pos_;
        if (pos_ < s_.size() && (s_[pos_] == '-' || s_[pos_] == '+')) ++pos_;
        while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        if (pos_ < s_.size() && s_[pos_] == '.') {
            ++pos_;
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        }
        if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < s_.size() && (s_[pos_] == '-' || s_[pos_] == '+')) ++pos_;
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        }
        if (pos_ == start) return false;
        const std::string token = s_.substr(start, pos_ - start);
        char* end{};
        out = std::strtod(token.c_str(), &end);
        return end && *end == 0;
    }
    bool parse_value(JsonValue& out) {
        skip();
        if (pos_ >= s_.size()) return false;
        const char c = s_[pos_];
        if (c == '"') {
            out.type = JsonValue::Type::String;
            return parse_string(out.string);
        }
        if (c == '{') {
            out.type = JsonValue::Type::Object;
            ++pos_;
            if (consume('}')) return true;
            while (true) {
                std::string key;
                if (!parse_string(key)) return false;
                if (!consume(':')) return false;
                JsonValue value;
                if (!parse_value(value)) return false;
                out.object.emplace(std::move(key), std::move(value));
                if (consume('}')) return true;
                if (!consume(',')) return false;
            }
        }
        if (c == '[') {
            out.type = JsonValue::Type::Array;
            ++pos_;
            if (consume(']')) return true;
            while (true) {
                JsonValue value;
                if (!parse_value(value)) return false;
                out.array.push_back(std::move(value));
                if (consume(']')) return true;
                if (!consume(',')) return false;
            }
        }
        if (s_.compare(pos_, 4, "true") == 0) {
            out.type = JsonValue::Type::Bool; out.boolean = true; pos_ += 4; return true;
        }
        if (s_.compare(pos_, 5, "false") == 0) {
            out.type = JsonValue::Type::Bool; out.boolean = false; pos_ += 5; return true;
        }
        if (s_.compare(pos_, 4, "null") == 0) {
            out.type = JsonValue::Type::Null; pos_ += 4; return true;
        }
        out.type = JsonValue::Type::Number;
        return parse_number(out.number);
    }
};

std::string trim(const std::string& text) {
    std::size_t a = 0, b = text.size();
    while (a < b && std::isspace(static_cast<unsigned char>(text[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(text[b - 1]))) --b;
    return text.substr(a, b - a);
}

bool name_equals_ci(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) return false;
    return true;
}

std::string normalize_key(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (unsigned char c : text) {
        if (std::isalnum(c)) out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

bool matches_item_name(const std::string& target, const std::string& display_name,
    const std::string& asset_name, bool allow_contains) {
    if (target.empty()) return false;
    std::vector<std::string> candidates;
    auto add = [&](const std::string& raw) {
        std::string key = normalize_key(raw);
        if (key.empty()) return;
        candidates.push_back(key);
    };
    add(display_name);
    add(asset_name);
    if (!display_name.empty() || !asset_name.empty()) {
        std::vector<std::string> base;
        base.push_back(normalize_key(display_name));
        base.push_back(normalize_key(asset_name));
        const char* prefixes[] = {"daitem", "salvage", "trinket", "common", "weapon", "gadget", "mat"};
        for (const std::string& start : base) {
            std::string cur = start;
            for (int pass = 0; pass < 8; ++pass) {
                bool changed = false;
                for (const char* prefix : prefixes) {
                    const std::size_t n = std::char_traits<char>::length(prefix);
                    if (cur.size() > n && cur.compare(0, n, prefix) == 0) {
                        cur.erase(0, n);
                        changed = true;
                    }
                }
                if (!changed) break;
                add(cur);
            }
        }
    }
    static const std::unordered_map<std::string, std::string> kAliases = {
        {"oldbook", "tornbook"},
        {"adrenalinshot", "adrenalineshot"},
        {"exodusbook", "exodusmodules"},
    };
    for (auto& c : candidates) {
        const auto alias = kAliases.find(c);
        if (alias != kAliases.end()) c = alias->second;
    }
    for (const std::string& c : candidates) {
        if (c == target) return true;
        if (!allow_contains) continue;
        // Only explicit "contains" entries may widen a match; "exact" must
        // not turn Magnet into Magnetic Accelerator / Magnetron / Industrial Magnet.
        if (target.size() >= 5 && c.find(target) != std::string::npos) return true;
        if (c.size() >= 5 && target.find(c) != std::string::npos) return true;
    }
    return false;
}

void append_json_string(std::string& out, const std::string& text) {
    out.push_back('"');
    for (const unsigned char c : text) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[8]{};
                std::snprintf(buf, sizeof(buf), "\\u%04X", static_cast<unsigned>(c));
                out += buf;
            } else {
                out.push_back(static_cast<char>(c));
            }
            break;
        }
    }
    out.push_back('"');
}

std::string fmt_num(double value, int precision = 4) {
    char buf[64]{};
    if (std::fabs(value - std::round(value)) < 1e-6)
        std::snprintf(buf, sizeof(buf), "%.0f", value);
    else
        std::snprintf(buf, sizeof(buf), "%.*g", precision + 1, value);
    return buf;
}

} // namespace

void normalize_custom_items(CustomItemsConfig& cfg) {
    int next_big_id = 1, next_mini_id = 1;
    for (auto& big : cfg.big_classes) {
        if (big.id <= 0) big.id = next_big_id;
        next_big_id = (std::max)(next_big_id, big.id + 1);
        if (big.key.empty()) big.key = "group_" + std::to_string(big.id);
    }
    for (auto& mini : cfg.mini_classes) {
        if (mini.id <= 0) mini.id = next_mini_id;
        next_mini_id = (std::max)(next_mini_id, mini.id + 1);
        if (mini.key.empty()) mini.key = "category_" + std::to_string(mini.id);
        mini.big_index = -1;
        for (std::size_t b = 0; b < cfg.big_classes.size(); ++b) {
            if (cfg.big_classes[b].id == mini.big_class_id) {
                mini.big_index = static_cast<int>(b);
                break;
            }
        }
        if (mini.big_index < 0) {
            // fall back by key lookup or drop parent link
            mini.big_class_id = 0;
        } else {
            mini.big_class_id = cfg.big_classes[static_cast<std::size_t>(mini.big_index)].id;
        }
        for (float& channel : mini.color)
            channel = std::clamp(std::isfinite(channel) ? channel : 1.f, 0.f, 1.f);
        if (!std::isfinite(mini.distance)) mini.distance = 500.f;
        mini.distance = std::clamp(mini.distance, 10.f, 2000.f);
    }
    for (auto& item : cfg.items) {
        item.normalized_object_name = normalize_key(item.object_name);
        item.mini_index = -1;
        for (std::size_t m = 0; m < cfg.mini_classes.size(); ++m) {
            if (cfg.mini_classes[m].id == item.mini_class_id) {
                item.mini_index = static_cast<int>(m);
                break;
            }
        }
        if (item.mini_index < 0) {
            item.big_class_id = 0;
        } else {
            const auto& mini = cfg.mini_classes[static_cast<std::size_t>(item.mini_index)];
            item.big_class_id = cfg.big_classes[static_cast<std::size_t>(mini.big_index >= 0 ? mini.big_index : 0)].id;
            if (mini.big_index < 0) item.mini_index = -1;
        }
    }
    cfg.loaded = !cfg.big_classes.empty() && !cfg.mini_classes.empty();
    ++cfg.revision;
}

bool parse_custom_items_json(const std::string& text, CustomItemsConfig& out) {
    out = {};
    JsonValue root;
    JsonParser parser(text);
    if (!parser.parse(root)) return false;
    const JsonValue* schema = root.get("schema");
    if (!schema || schema->text() != kSchemaName) return false;
    if (const JsonValue* width = root.get("category_tab_width"))
        out.button_width = std::clamp(static_cast<int>(width->num(180.0)), 60, 400);
    const JsonValue* groups = root.get("groups");
    const JsonValue* entries = root.get("entries");
    if (!groups || groups->type != JsonValue::Type::Array ||
        !entries || entries->type != JsonValue::Type::Array) return false;
    int next_big_id = 1, next_mini_id = 1;
    for (const JsonValue& g : groups->array) {
        if (g.type != JsonValue::Type::Object) continue;
        const std::string key = g.get("key") ? g.get("key")->text() : std::string{};
        const std::string title = g.get("title") ? g.get("title")->text() : std::string{};
        if (key.empty() || title.empty()) continue;
        CustomBigClass big;
        big.id = next_big_id++;
        big.key = key;
        big.name = title;
        const std::size_t big_index = out.big_classes.size();
        out.big_classes.push_back(big);
        const JsonValue* categories = g.get("categories");
        if (!categories || categories->type != JsonValue::Type::Array) continue;
        for (const JsonValue& c : categories->array) {
            if (c.type != JsonValue::Type::Object) continue;
            const std::string ckey = c.get("key") ? c.get("key")->text() : std::string{};
            const std::string ctitle = c.get("title") ? c.get("title")->text() : std::string{};
            if (ckey.empty() || ctitle.empty()) continue;
            CustomMiniClass mini;
            mini.id = next_mini_id++;
            mini.key = ckey;
            mini.name = ctitle;
            mini.big_class_id = big.id;
            mini.big_index = static_cast<int>(big_index);
            mini.distance = static_cast<float>(std::clamp(c.get("range_m") ? c.get("range_m")->num(500.0) : 500.0, 10.0, 2000.0));
            if (const JsonValue* color = c.get("color"); color && color->type == JsonValue::Type::Array) {
                for (int i = 0; i < 3 && i < static_cast<int>(color->array.size()); ++i)
                    mini.color[static_cast<std::size_t>(i)] = std::clamp(
                        static_cast<float>(color->array[static_cast<std::size_t>(i)].num(1.0)), 0.f, 1.f);
            }
            out.mini_classes.push_back(std::move(mini));
        }
    }
    auto find_big = [&](const std::string& key) -> int {
        for (std::size_t i = 0; i < out.big_classes.size(); ++i)
            if (out.big_classes[i].key == key) return static_cast<int>(i);
        return -1;
    };
    auto find_mini = [&](int big_index, const std::string& key) -> int {
        for (std::size_t i = 0; i < out.mini_classes.size(); ++i)
            if (out.mini_classes[i].big_index == big_index && out.mini_classes[i].key == key)
                return static_cast<int>(i);
        return -1;
    };
    for (const JsonValue& e : entries->array) {
        if (e.type != JsonValue::Type::Object) continue;
        const std::string gkey = e.get("group") ? e.get("group")->text() : std::string{};
        const std::string ckey = e.get("category") ? e.get("category")->text() : std::string{};
        const int big_index = find_big(gkey);
        if (big_index < 0) continue;
        const int mini_index = find_mini(big_index, ckey);
        if (mini_index < 0) continue;
        const std::string target = e.get("target") ? e.get("target")->text() : std::string{"class"};
        const std::string match = e.get("match") ? e.get("match")->text() : std::string{"exact"};
        CustomEspItem item;
        item.big_class_id = out.big_classes[static_cast<std::size_t>(big_index)].id;
        item.mini_class_id = out.mini_classes[static_cast<std::size_t>(mini_index)].id;
        item.mini_index = mini_index;
        item.find_type = match == "contains" ? 1 : 0;
        item.is_draw = e.get("enabled") ? e.get("enabled")->boolean_or(false) : false;
        item.match_by_class = target != "item";
        item.object_name = e.get("object") ? e.get("object")->text() : std::string{};
        item.show_name = e.get("label") ? e.get("label")->text() : std::string{};
        if (item.object_name.empty()) continue;
        item.normalized_object_name = normalize_key(item.object_name);
        out.items.push_back(std::move(item));
    }
    out.loaded = !out.big_classes.empty() && !out.mini_classes.empty();
    normalize_custom_items(out);
    return out.loaded;
}

bool load_custom_items(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    std::ostringstream ss;
    ss << file.rdbuf();
    return parse_custom_items_json(ss.str(), custom_items());
}

bool save_custom_items(const std::filesystem::path& path, const CustomItemsConfig& cfg) {
    std::string out;
    out.reserve(64 * 1024);
    out += "{\n";
    out += "  \"schema\": \"arc_panel_loot_layout\",\n";
    out += "  \"version\": " + std::to_string(kSchemaVersion) + ",\n";
    out += "  \"category_tab_width\": " + std::to_string(std::clamp(cfg.button_width, 60, 400)) + ",\n";
    out += "  \"groups\": [\n";
    for (std::size_t bi = 0; bi < cfg.big_classes.size(); ++bi) {
        const auto& big = cfg.big_classes[bi];
        out += "    {\n      \"key\": ";
        append_json_string(out, big.key.empty() ? "group_" + std::to_string(big.id) : big.key);
        out += ",\n      \"title\": ";
        append_json_string(out, big.name);
        out += ",\n      \"categories\": [";
        bool first_cat = true;
        for (const auto& mini : cfg.mini_classes) {
            if (mini.big_index != static_cast<int>(bi)) continue;
            out += first_cat ? "\n" : ",\n";
            first_cat = false;
            out += "        {\n          \"key\": ";
            append_json_string(out, mini.key.empty() ? "category_" + std::to_string(mini.id) : mini.key);
            out += ",\n          \"title\": ";
            append_json_string(out, mini.name);
            out += ",\n          \"color\": [";
            for (int c = 0; c < 3; ++c) {
                if (c) out += ", ";
                out += fmt_num(std::clamp(mini.color[static_cast<std::size_t>(c)], 0.f, 1.f), 4);
            }
            out += "],\n          \"range_m\": " + fmt_num(std::clamp(mini.distance, 10.f, 2000.f), 1) + "\n        }";
        }
        if (!first_cat) out += "\n      ";
        out += "]\n    }";
        if (bi + 1 < cfg.big_classes.size()) out += ",";
        out += "\n";
    }
    out += "  ],\n  \"entries\": [\n";
    bool first_entry = true;
    for (const auto& item : cfg.items) {
        if (item.mini_index < 0 || item.mini_index >= static_cast<int>(cfg.mini_classes.size())) continue;
        const auto& mini = cfg.mini_classes[static_cast<std::size_t>(item.mini_index)];
        if (mini.big_index < 0 || mini.big_index >= static_cast<int>(cfg.big_classes.size())) continue;
        const auto& big = cfg.big_classes[static_cast<std::size_t>(mini.big_index)];
        if (!first_entry) out += ",\n";
        first_entry = false;
        out += "    {\n      \"group\": ";
        append_json_string(out, big.key);
        out += ",\n      \"category\": ";
        append_json_string(out, mini.key);
        out += ",\n      \"match\": \"" + std::string(item.find_type == 0 ? "exact" : "contains") + "\",\n";
        out += "      \"target\": \"" + std::string(item.match_by_class ? "class" : "item") + "\",\n";
        out += "      \"object\": ";
        append_json_string(out, item.object_name);
        out += ",\n      \"label\": ";
        append_json_string(out, item.show_name);
        out += ",\n      \"enabled\": " + std::string(item.is_draw ? "true" : "false") + "\n    }";
    }
    if (!first_entry) out += "\n  ";
    out += "]\n}\n";
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) return false;
    file.write(out.data(), static_cast<std::streamsize>(out.size()));
    return file.good();
}

CustomItemsConfig& custom_items() {
    static CustomItemsConfig config;
    return config;
}

int add_big_class(CustomItemsConfig& cfg, const std::string& name) {
    const std::string clean = trim(name);
    if (clean.empty()) return -1;
    for (const auto& big : cfg.big_classes)
        if (name_equals_ci(big.name, clean)) return -1;
    int next_id = 1;
    for (const auto& big : cfg.big_classes) next_id = (std::max)(next_id, big.id + 1);
    CustomBigClass big;
    big.id = next_id;
    big.name = clean;
    big.key = "group_" + std::to_string(big.id);
    while (std::any_of(cfg.big_classes.begin(), cfg.big_classes.end(),
        [&](const CustomBigClass& b) { return b.key == big.key; })) {
        big.id = ++next_id;
        big.key = "group_" + std::to_string(big.id);
    }
    cfg.big_classes.push_back(std::move(big));
    normalize_custom_items(cfg);
    return static_cast<int>(cfg.big_classes.size()) - 1;
}

int add_mini_class(CustomItemsConfig& cfg, int big_index, const std::string& name) {
    if (big_index < 0 || big_index >= static_cast<int>(cfg.big_classes.size())) return -1;
    const std::string clean = trim(name);
    if (clean.empty()) return -1;
    for (const auto& mini : cfg.mini_classes)
        if (mini.big_index == big_index && name_equals_ci(mini.name, clean)) return -1;
    int next_id = 1;
    for (const auto& mini : cfg.mini_classes) next_id = (std::max)(next_id, mini.id + 1);
    CustomMiniClass mini;
    mini.id = next_id;
    mini.key = "category_" + std::to_string(mini.id);
    while (std::any_of(cfg.mini_classes.begin(), cfg.mini_classes.end(),
        [&](const CustomMiniClass& c) { return c.key == mini.key; })) {
        mini.id = ++next_id;
        mini.key = "category_" + std::to_string(mini.id);
    }
    mini.big_index = big_index;
    mini.big_class_id = cfg.big_classes[static_cast<std::size_t>(big_index)].id;
    mini.name = clean;
    mini.color = {1.f, 1.f, 1.f};
    mini.distance = 500.f;
    cfg.mini_classes.push_back(std::move(mini));
    normalize_custom_items(cfg);
    return static_cast<int>(cfg.mini_classes.size()) - 1;
}

int add_esp_item(CustomItemsConfig& cfg, int big_index, int mini_index,
    const std::string& object_name, const std::string& show_name,
    int find_type, bool is_draw) {
    if (big_index < 0 || big_index >= static_cast<int>(cfg.big_classes.size())) return -1;
    if (mini_index < 0 || mini_index >= static_cast<int>(cfg.mini_classes.size())) return -1;
    if (cfg.mini_classes[static_cast<std::size_t>(mini_index)].big_index != big_index) return -1;
    const std::string object = trim(object_name);
    if (object.empty()) return -1;
    const std::string label = trim(show_name);
    const int type = find_type == 0 ? 0 : 1;
    const bool by_class = type == 1 || object.rfind("BP_", 0) == 0 || object.find("_C") != std::string::npos;
    for (std::size_t i = 0; i < cfg.items.size(); ++i) {
        auto& it = cfg.items[i];
        if (it.mini_index == mini_index && it.find_type == type && it.object_name == object) {
            if (!label.empty()) it.show_name = label;
            if (is_draw) it.is_draw = true;
            it.match_by_class = by_class;
            normalize_custom_items(cfg);
            return static_cast<int>(i);
        }
    }
    CustomEspItem item;
    item.big_class_id = cfg.big_classes[static_cast<std::size_t>(big_index)].id;
    item.mini_class_id = cfg.mini_classes[static_cast<std::size_t>(mini_index)].id;
    item.mini_index = mini_index;
    item.find_type = type;
    item.is_draw = is_draw;
    item.match_by_class = by_class;
    item.object_name = object;
    item.show_name = label;
    item.normalized_object_name = normalize_key(object);
    cfg.items.push_back(std::move(item));
    normalize_custom_items(cfg);
    return static_cast<int>(cfg.items.size()) - 1;
}

bool delete_big_class(CustomItemsConfig& cfg, int big_index) {
    if (big_index < 0 || big_index >= static_cast<int>(cfg.big_classes.size())) return false;
    const int big_id = cfg.big_classes[static_cast<std::size_t>(big_index)].id;
    cfg.big_classes.erase(cfg.big_classes.begin() + big_index);
    cfg.mini_classes.erase(std::remove_if(cfg.mini_classes.begin(), cfg.mini_classes.end(),
        [&](const CustomMiniClass& m) { return m.big_class_id == big_id; }), cfg.mini_classes.end());
    normalize_custom_items(cfg);
    cfg.items.erase(std::remove_if(cfg.items.begin(), cfg.items.end(),
        [](const CustomEspItem& it) { return it.mini_index < 0; }), cfg.items.end());
    normalize_custom_items(cfg);
    return true;
}

bool delete_mini_class(CustomItemsConfig& cfg, int mini_index) {
    if (mini_index < 0 || mini_index >= static_cast<int>(cfg.mini_classes.size())) return false;
    const int mini_id = cfg.mini_classes[static_cast<std::size_t>(mini_index)].id;
    cfg.mini_classes.erase(cfg.mini_classes.begin() + mini_index);
    normalize_custom_items(cfg);
    cfg.items.erase(std::remove_if(cfg.items.begin(), cfg.items.end(),
        [&](const CustomEspItem& it) { return it.mini_class_id == mini_id || it.mini_index < 0; }), cfg.items.end());
    normalize_custom_items(cfg);
    return true;
}

bool delete_esp_item(CustomItemsConfig& cfg, int item_index) {
    if (item_index < 0 || item_index >= static_cast<int>(cfg.items.size())) return false;
    cfg.items.erase(cfg.items.begin() + item_index);
    normalize_custom_items(cfg);
    return true;
}

bool CustomItemsConfig::item_is_container(int item_index) const {
    if (item_index < 0 || item_index >= static_cast<int>(items.size())) return false;
    const CustomEspItem& it = items[static_cast<std::size_t>(item_index)];
    for (const auto& big : big_classes) {
        if (big.id == it.big_class_id) return big.key == "storage";
    }
    return false;
}

std::vector<int> CustomItemsConfig::match_actor(const std::string& class_name,
    const std::string& item_display_name, const std::string& item_asset_name) const {
    std::vector<int> matches;
    if (!loaded || class_name.empty()) return matches;
    const std::string ncls = normalize_key(class_name);
    for (std::size_t i = 0; i < items.size(); ++i) {
        const CustomEspItem& it = items[i];
        bool ok = false;
        if (it.match_by_class) {
            if (it.find_type == 0) {
                ok = class_name == it.object_name || ncls == it.normalized_object_name;
                if (!ok && class_name.size() == it.object_name.size() + 2 &&
                    class_name.compare(0, it.object_name.size(), it.object_name) == 0 &&
                    class_name.compare(class_name.size() - 2, 2, "_C") == 0)
                    ok = true;
            } else {
                ok = class_name.find(it.object_name) != std::string::npos ||
                    (!it.normalized_object_name.empty() && ncls.find(it.normalized_object_name) != std::string::npos);
            }
        } else {
            ok = matches_item_name(it.normalized_object_name, item_display_name, item_asset_name,
                it.find_type != 0);
        }
        if (ok) matches.push_back(static_cast<int>(i));
    }
    return matches;
}

} // namespace base

#pragma once
#include "../../runtime/json_reader.h"
#include <algorithm>
#include <cstdint>
#include <set>
#include <vector>

namespace robdux_menu::releases {
constexpr size_t max_response = 256 * 1024;
constexpr int64_t refresh_seconds = 6 * 60 * 60;

inline bool digits(const std::string& s) {
    return !s.empty() && s.find_first_not_of("0123456789") == std::string::npos;
}

// APP_VER is NN.NN. The public PKG drops one leading zero and the GitHub
// tag adds a zero patch component. Compare the two installable components.
inline unsigned version(const std::string& label) {
    if ((label.size() != 4 && label.size() != 5) || label[label.size()-3] != '.') return 0;
    const auto major = label.substr(0, label.size()-3), minor = label.substr(label.size()-2);
    if (!digits(major) || !digits(minor)) return 0;
    return (major.size() == 2 ? (major[0]-'0') * 1000 : 0) +
           (major.back()-'0') * 100 + (minor[0]-'0') * 10 + minor[1]-'0';
}

inline std::string label(unsigned v) {
    return std::to_string(v / 100) + (v % 100 < 10 ? ".0" : ".") + std::to_string(v % 100);
}

inline unsigned tag_version(const std::string& tag) {
    if (tag.size() < 10 || tag.size() > 12 || tag.compare(0, 5, "ps4-v") ||
        tag.compare(tag.size()-2, 2, ".0")) return 0;
    auto v = tag.substr(5, tag.size()-7);
    if (v.size() >= 3 && v[v.size()-2] == '.') v.insert(v.size()-1, "0");
    return version(v);
}

class ReleaseList : private cordial::JsonReader {
    template<class Item> bool array(Item item) {
        if (!take('[')) return false;
        if (take(']')) return true;
        do {
            if (!item()) return false;
            if (take(']')) return true;
        } while (take(','));
        return false;
    }

    template<class Field> bool object(Field field) {
        if (!take('{')) return false;
        if (take('}')) return true;
        std::set<std::string> seen;
        do {
            std::string key;
            if (!string(key) || !take(':') || !seen.insert(key).second || !field(key)) return false;
            if (take('}')) return true;
        } while (take(','));
        return false;
    }

    bool asset(std::vector<std::string>& packages) {
        std::string name;
        bool uploaded = false, nonempty = false;
        if (!object([&](const std::string& key) {
            Value v;
            if (!value(v, 4)) return false;
            if (key == "name" && v.type == '"') name = v.text;
            if (key == "state") uploaded = v.type == '"' && v.text == "uploaded";
            if (key == "size") nonempty = v.type >= '1' && v.type <= '9' && digits(v.text);
            return true;
        })) return false;
        if (uploaded && nonempty && !name.empty()) packages.push_back(std::move(name));
        return true;
    }

    bool release(unsigned& latest) {
        unsigned v = 0;
        bool published = false, stable = false;
        std::vector<std::string> packages;
        if (!object([&](const std::string& key) {
            if (key == "assets") return array([&]{ return asset(packages); });
            Value field;
            if (!value(field, 2)) return false;
            if (key == "tag_name" && field.type == '"') v = tag_version(field.text);
            if (key == "draft") published = field.type == 'f';
            if (key == "prerelease") stable = field.type == 'f';
            return true;
        })) return false;
        if (published && stable && v > latest) {
            const auto name = "Robdux-PS4-Runtime-" + label(v) + ".pkg";
            if (std::find(packages.begin(), packages.end(), name) != packages.end()) latest = v;
        }
        return true;
    }
public:
    explicit ReleaseList(const std::string& response) : JsonReader(response) {}
    bool parse(unsigned& latest) {
        unsigned candidate = 0;
        if (s.size() > max_response || !array([&]{ return release(candidate); })) return false;
        ws();
        if (p != s.size()) return false;
        latest = candidate;
        return true;
    }
};

inline bool cached(const std::string& line, int64_t now, unsigned& latest) {
    const auto split = line.find(' ');
    if (split > 11 || line.back() != '\n' || line.size() != split + 6) return false;
    const auto timestamp = line.substr(0, split), number = line.substr(split+1, 4);
    if (!digits(timestamp) || !digits(number)) return false;
    int64_t checked = 0;
    for (char c : timestamp) checked = checked * 10 + c - '0';
    if (checked <= 0 || checked > now || now - checked >= refresh_seconds) return false;
    latest = 0;
    for (char c : number) latest = latest * 10 + c - '0';
    return true;
}
}

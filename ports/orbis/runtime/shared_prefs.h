#pragma once
#include <jnivm.h>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include <vector>

namespace cordial::shared_prefs {

inline std::mutex& root_mutex() {
    static std::mutex m;
    return m;
}
inline std::string& raw_files_root() {
    static std::string r;
    return r;
}
inline void set_files_root(const std::string& dir) {
    std::lock_guard<std::mutex> g(root_mutex());
    raw_files_root() = dir;
}
inline std::string get_files_root() {
    std::lock_guard<std::mutex> g(root_mutex());
    return raw_files_root();
}

class Store : public jnivm::Object {
public:
    std::string dir;
    std::string name;
    std::map<std::string, std::string> values;
    std::mutex lock;

    static std::string escape(const std::string& v) {
        std::string out;
        for (char c : v) {
            if (c == '\n') out += "\\n";
            else if (c == '\\') out += "\\\\";
            else out += c;
        }
        return out;
    }
    static std::string unescape(const std::string& v) {
        std::string out;
        for (size_t i = 0; i < v.size(); ++i) {
            if (v[i] == '\\' && i + 1 < v.size()) out += (v[++i] == 'n') ? '\n' : v[i];
            else out += v[i];
        }
        return out;
    }
    std::string path() const {
        if (dir.empty()) return {};
        std::string folder = dir + "/shared_prefs";
        ::mkdir(folder.c_str(), 0700);
        std::string base = name;
        auto slash = base.find_last_of('/');
        if (slash != std::string::npos) base = base.substr(slash + 1);
        std::string safe;
        for (char c : base) {
            safe += (std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_' || c == '-') ? c : '_';
        }
        if (safe.empty()) safe = "prefs";
        uint64_t h = 1469598103934665603ULL;
        for (unsigned char c : name) { h ^= c; h *= 1099511628211ULL; }
        char digest[9];
        std::snprintf(digest, sizeof(digest), "%08x", static_cast<unsigned>(h & 0xffffffffu));
        return folder + "/" + safe + "-" + digest + ".prefs";
    }
    void load() {
        auto p = path();
        if (p.empty()) return;
        FILE* f = std::fopen(p.c_str(), "rb");
        if (!f) return;
        char line[8192];
        while (std::fgets(line, sizeof(line), f)) {
            std::string s(line);
            while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
            auto a = s.find('\t');
            if (a == std::string::npos) continue;
            auto b = s.find('\t', a + 1);
            if (b == std::string::npos) continue;
            values[s.substr(a + 1, b - a - 1)] = unescape(s.substr(b + 1));
        }
        std::fclose(f);
    }
    void save() {
        auto p = path();
        if (p.empty()) return;
        std::string tmp = p + ".tmp";
        FILE* f = std::fopen(tmp.c_str(), "wb");
        if (!f) return;
        for (const auto& kv : values) {
            std::fprintf(f, "S\t%s\t%s\n", kv.first.c_str(), escape(kv.second).c_str());
        }
        std::fclose(f);
        std::rename(tmp.c_str(), p.c_str());
    }
};

class Editor : public jnivm::Object {
public:
    std::shared_ptr<Store> owner;
    std::map<std::string, std::string> staged;
    std::vector<std::string> removed;
    bool clear_all = false;

    std::shared_ptr<Editor> self() {
        return std::static_pointer_cast<Editor>(shared_from_this());
    }
    std::shared_ptr<Editor> putString(jnivm::ENV*, std::shared_ptr<jnivm::String> k, std::shared_ptr<jnivm::String> v) {
        if (k) staged[*k] = v ? std::string(*v) : std::string();
        return self();
    }
    std::shared_ptr<Editor> putInt(jnivm::ENV*, std::shared_ptr<jnivm::String> k, jint v) {
        if (k) staged[*k] = std::to_string(v);
        return self();
    }
    std::shared_ptr<Editor> putLong(jnivm::ENV*, std::shared_ptr<jnivm::String> k, jlong v) {
        if (k) staged[*k] = std::to_string(static_cast<long long>(v));
        return self();
    }
    std::shared_ptr<Editor> putFloat(jnivm::ENV*, std::shared_ptr<jnivm::String> k, jfloat v) {
        if (k) staged[*k] = std::to_string(v);
        return self();
    }
    std::shared_ptr<Editor> putBoolean(jnivm::ENV*, std::shared_ptr<jnivm::String> k, jboolean v) {
        if (k) staged[*k] = v ? "true" : "false";
        return self();
    }
    std::shared_ptr<Editor> remove(jnivm::ENV*, std::shared_ptr<jnivm::String> k) {
        if (k) removed.push_back(*k);
        return self();
    }
    std::shared_ptr<Editor> clear(jnivm::ENV*) {
        clear_all = true;
        return self();
    }
    void flush() {
        if (!owner) return;
        std::lock_guard<std::mutex> g(owner->lock);
        if (clear_all) owner->values.clear();
        for (const auto& k : removed) owner->values.erase(k);
        for (const auto& kv : staged) owner->values[kv.first] = kv.second;
        owner->save();
        staged.clear();
        removed.clear();
        clear_all = false;
    }
    void apply(jnivm::ENV*) { flush(); }
    jboolean commit(jnivm::ENV*) {
        if (!owner) return JNI_FALSE;
        flush();
        return JNI_TRUE;
    }
};

class Registry {
public:
    std::mutex mutex;
    std::map<std::string, std::shared_ptr<Store>> stores;

    std::shared_ptr<Store> get(const std::string& name) {
        std::string dir = get_files_root();
        std::string key = dir + "\n" + name;
        std::lock_guard<std::mutex> g(mutex);
        auto it = stores.find(key);
        if (it != stores.end()) return it->second;
        auto s = std::make_shared<Store>();
        s->dir = dir;
        s->name = name;
        s->load();
        stores[key] = s;
        return s;
    }
};

inline std::shared_ptr<Registry>& global_registry() {
    static auto reg = std::make_shared<Registry>();
    return reg;
}

inline std::shared_ptr<Store> get_for_object(jnivm::ENV*, jnivm::Object*, std::shared_ptr<jnivm::String> name, jint) {
    return global_registry()->get(name ? std::string(*name) : std::string("default"));
}

inline void register_classes(jnivm::ENV* env) {
    if (env->GetVM()->classes.count("android/content/SharedPreferences")) return;
    auto ed = env->GetClass<Editor>("android/content/SharedPreferences$Editor");
    ed->HookInstanceFunction(env, "putString", &Editor::putString);
    ed->HookInstanceFunction(env, "putInt", &Editor::putInt);
    ed->HookInstanceFunction(env, "putLong", &Editor::putLong);
    ed->HookInstanceFunction(env, "putFloat", &Editor::putFloat);
    ed->HookInstanceFunction(env, "putBoolean", &Editor::putBoolean);
    ed->HookInstanceFunction(env, "remove", &Editor::remove);
    ed->HookInstanceFunction(env, "clear", &Editor::clear);
    ed->HookInstanceFunction(env, "apply", &Editor::apply);
    ed->HookInstanceFunction(env, "commit", &Editor::commit);

    auto sp = env->GetClass<Store>("android/content/SharedPreferences");
    sp->HookInstanceFunction(env, "edit", [](jnivm::ENV*, Store* self) {
        auto e = std::make_shared<Editor>();
        e->owner = std::static_pointer_cast<Store>(self->shared_from_this());
        return e;
    });
    sp->HookInstanceFunction(env, "getString", [](jnivm::ENV*, Store* self, std::shared_ptr<jnivm::String> k, std::shared_ptr<jnivm::String> fb) {
        std::lock_guard<std::mutex> g(self->lock);
        auto it = k ? self->values.find(*k) : self->values.end();
        return it == self->values.end() ? fb : std::make_shared<jnivm::String>(it->second);
    });
    sp->HookInstanceFunction(env, "getInt", [](jnivm::ENV*, Store* self, std::shared_ptr<jnivm::String> k, jint fb) -> jint {
        std::lock_guard<std::mutex> g(self->lock);
        auto it = k ? self->values.find(*k) : self->values.end();
        if (it == self->values.end()) return fb;
        try { return std::stoi(it->second); } catch (...) { return fb; }
    });
    sp->HookInstanceFunction(env, "getLong", [](jnivm::ENV*, Store* self, std::shared_ptr<jnivm::String> k, jlong fb) -> jlong {
        std::lock_guard<std::mutex> g(self->lock);
        auto it = k ? self->values.find(*k) : self->values.end();
        if (it == self->values.end()) return fb;
        try { return std::stoll(it->second); } catch (...) { return fb; }
    });
    sp->HookInstanceFunction(env, "getFloat", [](jnivm::ENV*, Store* self, std::shared_ptr<jnivm::String> k, jfloat fb) -> jfloat {
        std::lock_guard<std::mutex> g(self->lock);
        auto it = k ? self->values.find(*k) : self->values.end();
        if (it == self->values.end()) return fb;
        try { return std::stof(it->second); } catch (...) { return fb; }
    });
    sp->HookInstanceFunction(env, "getBoolean", [](jnivm::ENV*, Store* self, std::shared_ptr<jnivm::String> k, jboolean fb) -> jboolean {
        std::lock_guard<std::mutex> g(self->lock);
        auto it = k ? self->values.find(*k) : self->values.end();
        if (it == self->values.end()) return fb;
        return it->second == "true" ? JNI_TRUE : JNI_FALSE;
    });
    sp->HookInstanceFunction(env, "contains", [](jnivm::ENV*, Store* self, std::shared_ptr<jnivm::String> k) -> jboolean {
        std::lock_guard<std::mutex> g(self->lock);
        return (k && self->values.count(*k)) ? JNI_TRUE : JNI_FALSE;
    });
}

} // namespace cordial::shared_prefs

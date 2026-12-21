#include "UnityRuntime.hpp"

#include <cstdarg>
#include <cstdio>
#include <unordered_map>
#include <mutex>

namespace UR {

Api api;

void Log(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    __android_log_vprint(ANDROID_LOG_INFO, UR_LOG_TAG, fmt, ap);
    va_end(ap);
}

bool InitApi(SymbolLookup lookup, void* userData) {
    std::vector<const char*> missing;

#define UR_REQ(field) \
    api.field = reinterpret_cast<decltype(api.field)>(lookup("il2cpp_" #field, userData)); \
    if (!api.field) missing.push_back("il2cpp_" #field)
#define UR_OPT(field) \
    api.field = reinterpret_cast<decltype(api.field)>(lookup("il2cpp_" #field, userData))

    UR_REQ(domain_get);
    UR_REQ(domain_get_assemblies);
    UR_REQ(assembly_get_image);
    UR_REQ(thread_attach);
    UR_OPT(thread_detach);
    UR_OPT(thread_current);
    UR_REQ(image_get_name);
    UR_OPT(image_get_filename);
    UR_OPT(image_get_class_count);
    UR_OPT(image_get_class);
    UR_REQ(class_from_name);
    UR_REQ(class_get_name);
    UR_REQ(class_get_namespace);
    UR_REQ(class_get_parent);
    UR_OPT(class_get_image);
    UR_REQ(class_get_type);
    UR_REQ(class_get_methods);
    UR_OPT(class_get_fields);
    UR_OPT(class_get_flags);
    UR_OPT(class_is_assignable_from);
    UR_REQ(method_get_name);
    UR_REQ(method_get_param_count);
    UR_REQ(method_get_param);
    UR_OPT(method_get_param_name);
    UR_OPT(method_get_return_type);
    UR_OPT(method_get_flags);
    UR_OPT(field_get_name);
    UR_OPT(field_get_offset);
    UR_OPT(field_get_type);
    // Standard IL2CPP exports the *_value names; accept the short names too.
    api.field_static_get = reinterpret_cast<decltype(api.field_static_get)>(lookup("il2cpp_field_static_get_value", userData));
    if (!api.field_static_get)
        api.field_static_get = reinterpret_cast<decltype(api.field_static_get)>(lookup("il2cpp_field_static_get", userData));
    api.field_static_set = reinterpret_cast<decltype(api.field_static_set)>(lookup("il2cpp_field_static_set_value", userData));
    if (!api.field_static_set)
        api.field_static_set = reinterpret_cast<decltype(api.field_static_set)>(lookup("il2cpp_field_static_set", userData));
    UR_OPT(field_get_value);
    UR_OPT(field_set_value);
    UR_REQ(class_from_il2cpp_type);
    UR_REQ(type_get_object);
    UR_OPT(type_get_class_or_element_class);
    UR_REQ(object_new);
    UR_OPT(object_unbox);
    UR_OPT(value_box);
    UR_REQ(runtime_invoke);
    UR_OPT(runtime_class_init);
    UR_REQ(string_new);
    UR_OPT(string_new_utf16);
    UR_OPT(string_length);
    UR_OPT(string_chars);
    UR_OPT(array_new);
    UR_OPT(array_length);
    UR_REQ(gchandle_new);
    UR_REQ(gchandle_get_target);
    UR_REQ(gchandle_free);
    UR_REQ(resolve_icall);

#undef UR_REQ
#undef UR_OPT

    if (!missing.empty()) {
        std::string list;
        for (auto s : missing) { list += s; list += ' '; }
        Log("InitApi missing required symbols: %s", list.c_str());
        return false;
    }
    Log("IL2CPP API resolved");
    return true;
}

bool AttachThread() {
    if (!api.domain_get || !api.thread_attach) return false;
    void* domain = api.domain_get();
    if (!domain) return false;
    void* thread = api.thread_attach(domain);
    Log("il2cpp attach domain=%p thread=%p", domain, thread);
    return thread != nullptr;
}

static std::vector<ImageEntry> g_images;
static std::unordered_map<std::string, void*> g_classCache;
static std::unordered_map<const void*, std::string> g_imageNames;

void RefreshImages() {
    g_images.clear();
    g_imageNames.clear();
    if (!api.domain_get || !api.domain_get_assemblies) return;
    void* domain = api.domain_get();
    if (!domain) return;
    size_t count = 0;
    const void* const* assemblies = api.domain_get_assemblies(domain, &count);
    if (!assemblies) return;
    g_images.reserve(count);
    for (size_t i = 0; i < count; i++) {
        if (!assemblies[i]) continue;
        const void* image = api.assembly_get_image(assemblies[i]);
        if (!image) continue;
        const char* name = api.image_get_name(image);
        if (!name) name = "";
        g_images.push_back({image, name});
        g_imageNames[image] = name;
    }
}

bool InitImages() {
    RefreshImages();
    Log("images enumerated: %zu", g_images.size());
    return !g_images.empty();
}

const std::vector<ImageEntry>& Images() { return g_images; }

const void* FindImage(const char* name) {
    for (auto& e : g_images) {
        if (e.name && strcmp(e.name, name) == 0) return e.image;
    }
    return nullptr;
}

void* FindClassInImage(const void* image, const char* ns, const char* name) {
    if (!image || !api.class_from_name) return nullptr;
    return api.class_from_name(image, ns ? ns : "", name);
}

void* FindClass(const char* ns, const char* name) {
    std::string key = std::string(ns ? ns : "") + "\x1f" + name;
    auto it = g_classCache.find(key);
    if (it != g_classCache.end()) return it->second;
    void* result = nullptr;
    for (auto& e : g_images) {
        void* c = api.class_from_name(e.image, ns ? ns : "", name);
        if (c) { result = c; break; }
    }
    if (!result) {
        // Assemblies may have been loaded after the last scan.
        RefreshImages();
        for (auto& e : g_images) {
            void* c = api.class_from_name(e.image, ns ? ns : "", name);
            if (c) { result = c; break; }
        }
    }
    if (result) g_classCache[key] = result;
    return result;
}

void ClearClassCache() { g_classCache.clear(); }

// ---------------------------------------------------------------------------
// Reflection
// ---------------------------------------------------------------------------
TypeInfo ParseType(const void* type) {
    TypeInfo out;
    if (!type) return out;
    uint32_t bits = 0;
    memcpy(&bits, reinterpret_cast<const char*>(type) + 8, sizeof(bits));
    int kind = (int) ((bits >> 16) & 0xFF);
    bool byref = ((bits >> 29) & 1) != 0;
    if (kind == 0x10 || kind == 0x0f) { // BYREF / PTR wrapper in some versions
        if (kind == 0x10) {
            const void* inner = nullptr;
            memcpy(&inner, type, sizeof(inner));
            if (inner) {
                auto parsed = ParseType(inner);
                parsed.byref = true;
                return parsed;
            }
        }
    }
    out.kind = kind;
    out.byref = byref;
    if (kind == 0x11 || kind == 0x12) {
        if (api.class_from_il2cpp_type) out.klass = api.class_from_il2cpp_type(type);
        if (!out.klass && api.type_get_class_or_element_class)
            out.klass = api.type_get_class_or_element_class(type);
    }
    return out;
}

static bool MatchesType(const void* type, const TS& spec) {
    TypeInfo ti = ParseType(type);
    if (spec.byref != -1 && (ti.byref ? 1 : 0) != spec.byref) return false;
    switch (spec.k) {
        case TK::Wild: return true;
        case TK::Void: return ti.kind == 0x01;
        case TK::Bool: return ti.kind == 0x02;
        case TK::Int: return ti.kind == 0x08;
        case TK::Float: return ti.kind == 0x0c;
        case TK::Double: return ti.kind == 0x0d;
        case TK::String: return ti.kind == 0x0e;
        case TK::Cls: {
            if (!spec.klass) return ti.kind == 0x11 || ti.kind == 0x12;
            if (ti.klass && ti.klass == spec.klass) return true;
            if (ti.klass && api.class_get_name) {
                const char* a = api.class_get_name(ti.klass);
                const char* b = api.class_get_name(spec.klass);
                const char* an = api.class_get_namespace(ti.klass);
                const char* bn = api.class_get_namespace(spec.klass);
                if (a && b && strcmp(a, b) == 0 && strcmp(an ? an : "", bn ? bn : "") == 0) return true;
            }
            return false;
        }
    }
    return false;
}

static std::string ClassQualifiedName(const void* cls) {
    if (!cls) return "?";
    const char* ns = api.class_get_namespace ? api.class_get_namespace(cls) : "";
    const char* name = api.class_get_name ? api.class_get_name(cls) : "?";
    if (ns && *ns) return std::string(ns) + "." + (name ? name : "?");
    return name ? name : "?";
}

static std::string QualifiedMethodName(const void* cls, const char* name) {
    return ClassQualifiedName(cls) + "::" + (name ? name : "?");
}

static std::string ParamSummary(const void* m) {
    std::string s = "(";
    if (api.method_get_param_count) {
        uint32_t pc = api.method_get_param_count(m);
        for (uint32_t i = 0; i < pc; i++) {
            if (i) s += ", ";
            const void* pt = api.method_get_param(m, i);
            TypeInfo ti = ParseType(pt);
            if (ti.klass) {
                if (api.class_get_namespace) {
                    const char* ns = api.class_get_namespace(ti.klass);
                    if (ns && *ns) { s += ns; s += '.'; }
                }
                s += api.class_get_name(ti.klass);
            } else {
                s += "kind";
                s += std::to_string(ti.kind);
            }
            if (ti.byref) s += '&';
        }
    }
    s += ")";
    return s;
}

static MethodRef TryBuildMethodRef(const void* cls, const void* m, const char* name) {
    MethodRef r;
    if (!m) return r;
    void* fn = nullptr;
    memcpy(&fn, m, sizeof(fn));
    if (fn) {
        r.info = m;
        r.fn = fn;
        r.rawIcall = false;
        r.name = name;
        return r;
    }
    // Some internal-call wrappers have no methodPointer: try the raw icall.
    if (api.resolve_icall) {
        std::string qn = QualifiedMethodName(cls, name);
        void* icall = api.resolve_icall(qn.c_str());
        if (icall) {
            r.info = m;
            r.fn = icall;
            r.rawIcall = true;
            r.name = name;
            return r;
        }
    }
    return r;
}

MethodRef FindMethod(const void* cls, const char* name, std::initializer_list<TS> params, bool logMissing) {
    MethodRef res;
    if (!cls || !name) {
        if (logMissing) Log("FindMethod: missing class for %s", name ? name : "?");
        return res;
    }
    std::vector<TS> specs(params);
    const void* nullFnMatch = nullptr;
    const void* cur = cls;
    for (int depth = 0; cur && depth < 64; depth++) {
        void* iter = nullptr;
        const void* m = nullptr;
        while ((m = api.class_get_methods(cur, &iter))) {
            const char* mn = api.method_get_name(m);
            if (!mn || strcmp(mn, name) != 0) continue;
            uint32_t pc = api.method_get_param_count(m);
            if (pc != specs.size()) continue;
            bool ok = true;
            for (uint32_t i = 0; i < pc; i++) {
                if (!MatchesType(api.method_get_param(m, i), specs[i])) { ok = false; break; }
            }
            if (!ok) continue;
            MethodRef candidate = TryBuildMethodRef(cur, m, name);
            if (candidate.valid()) return candidate;
            if (!nullFnMatch) nullFnMatch = m;
        }
        cur = api.class_get_parent(cur);
    }
    if (logMissing) {
        std::string overloads;
        const void* c = cls;
        for (int depth = 0; c && depth < 8; depth++) {
            void* iter = nullptr;
            const void* m = nullptr;
            while ((m = api.class_get_methods(c, &iter))) {
                const char* mn = api.method_get_name(m);
                if (!mn || strcmp(mn, name) != 0) continue;
                if (!overloads.empty()) overloads += "; ";
                overloads += ParamSummary(m);
                if (*reinterpret_cast<void* const*>(m)) overloads += " fn";
                else overloads += " null";
            }
            c = api.class_get_parent(c);
        }
        if (nullFnMatch) {
            Log("method %s::%s matched but has no callable pointer (overloads: %s)",
                ClassQualifiedName(cls).c_str(), name, overloads.c_str());
        } else {
            Log("method not found %s::%s/%zu (available: %s)",
                ClassQualifiedName(cls).c_str(), name, specs.size(),
                overloads.empty() ? "none" : overloads.c_str());
        }
    }
    return res;
}

MethodRef ResolveIcallMethod(const void* cls, const char* name, std::initializer_list<TS> params,
                             bool logMissing) {
    // First look for a metadata method just so we can get its MethodInfo* if it exists.
    MethodRef direct = FindMethod(cls, name, params, false);
    if (direct.valid() && direct.rawIcall) return direct;
    if (!cls || !api.resolve_icall) return direct;
    std::string qn = QualifiedMethodName(cls, name);
    void* fn = api.resolve_icall(qn.c_str());
    if (fn) {
        MethodRef r = direct;
        r.fn = fn;
        r.rawIcall = true;
        r.name = name;
        if (!r.info) {
            // runtime_invoke is unavailable without MethodInfo; callers only use direct calls for icalls.
        }
        return r;
    }
    if (logMissing && !direct.valid()) {
        Log("icall not found %s", qn.c_str());
    }
    return direct;
}

void* FindField(const void* cls, const char* name) {
    if (!cls || !name || !api.class_get_fields) return nullptr;
    const void* c = cls;
    for (int depth = 0; c && depth < 32; depth++) {
        void* iter = nullptr;
        const void* f = nullptr;
        while ((f = api.class_get_fields(c, &iter))) {
            const char* fn = api.field_get_name ? api.field_get_name(f) : nullptr;
            if (fn && strcmp(fn, name) == 0) return const_cast<void*>(f);
        }
        c = api.class_get_parent(c);
    }
    return nullptr;
}

bool GetStaticFieldRaw(const void* field, void* out, size_t size) {
    if (!field || !out || !api.field_static_get) return false;
    memset(out, 0, size);
    api.field_static_get(field, out);
    return true;
}

bool SetStaticFieldRaw(const void* field, const void* in, size_t size) {
    if (!field || !in || !api.field_static_set) return false;
    api.field_static_set(field, in);
    return true;
}

bool GetInstanceFieldRaw(void* obj, const void* field, void* out, size_t size) {
    if (!obj || !field || !out || !api.field_get_value) return false;
    memset(out, 0, size);
    api.field_get_value(obj, field, out);
    return true;
}

bool SetInstanceFieldRaw(void* obj, const void* field, const void* in, size_t size) {
    if (!obj || !field || !in || !api.field_set_value) return false;
    api.field_set_value(obj, field, in);
    return true;
}

void* NewStringRaw(const char* s) {
    if (!api.string_new) return nullptr;
    return api.string_new(s ? s : "");
}

std::string ReadStringRaw(void* monoString) {
    if (!monoString) return "";
    int32_t len = 0;
    const uint16_t* chars = nullptr;
    if (api.string_length && api.string_chars) {
        len = api.string_length(monoString);
        chars = reinterpret_cast<const uint16_t*>(api.string_chars(monoString));
    } else {
        memcpy(&len, reinterpret_cast<char*>(monoString) + 0x10, sizeof(len));
        chars = reinterpret_cast<const uint16_t*>(reinterpret_cast<char*>(monoString) + 0x14);
    }
    if (len <= 0 || !chars) return "";
    std::string out;
    out.reserve((size_t) len * 2);
    for (int32_t i = 0; i < len; i++) {
        uint32_t cp = chars[i];
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < len) {
            uint32_t lo = chars[i + 1];
            if (lo >= 0xDC00 && lo <= 0xDFFF) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                i++;
            }
        }
        if (cp < 0x80) out.push_back((char) cp);
        else if (cp < 0x800) {
            out.push_back((char) (0xC0 | (cp >> 6)));
            out.push_back((char) (0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back((char) (0xE0 | (cp >> 12)));
            out.push_back((char) (0x80 | ((cp >> 6) & 0x3F)));
            out.push_back((char) (0x80 | (cp & 0x3F)));
        } else {
            out.push_back((char) (0xF0 | (cp >> 18)));
            out.push_back((char) (0x80 | ((cp >> 12) & 0x3F)));
            out.push_back((char) (0x80 | ((cp >> 6) & 0x3F)));
            out.push_back((char) (0x80 | (cp & 0x3F)));
        }
    }
    return out;
}

} // namespace UR

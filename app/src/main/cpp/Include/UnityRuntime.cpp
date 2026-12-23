#include "UnityRuntime.hpp"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <chrono>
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

// ---------------------------------------------------------------------------
// /proc/self/maps-backed address validation (version-agnostic layout probes)
// ---------------------------------------------------------------------------
struct MemRange {
    uintptr_t start = 0;
    uintptr_t end = 0;
    bool r = false, w = false, x = false;
};

static std::vector<MemRange> g_memRanges;
static std::chrono::steady_clock::time_point g_memRangesAt;
static std::mutex g_memMutex;

static void RefreshMemRangesLocked() {
    auto now = std::chrono::steady_clock::now();
    if (!g_memRanges.empty() &&
        std::chrono::duration_cast<std::chrono::milliseconds>(now - g_memRangesAt).count() < 750)
        return;
    g_memRanges.clear();
    FILE* f = fopen("/proc/self/maps", "r");
    if (!f) return;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        unsigned long s = 0, e = 0;
        char perms[8] = {};
        if (sscanf(line, "%lx-%lx %7s", &s, &e, perms) == 3 && e > s) {
            MemRange r;
            r.start = (uintptr_t) s;
            r.end = (uintptr_t) e;
            r.r = perms[0] == 'r';
            r.w = perms[1] == 'w';
            r.x = perms[2] == 'x';
            g_memRanges.push_back(r);
        }
    }
    fclose(f);
    g_memRangesAt = now;
}

static bool RangeCoversLocked(uintptr_t a, size_t size, int need) {
    // need: 0 = readable, 1 = executable, 2 = writable
    // arm64 TBI pointer tagging (Unity 6 IL2CPP uses 0xb4...... class/object tags)
    // is ignored by the hardware but must be stripped before comparing with
    // /proc/self/maps ranges.
    a &= 0x00FFFFFFFFFFFFFFULL;
    if (!a) return false;
    if (size > (uintptr_t) -1 - a) return false;
    // /proc/self/maps is sorted by start address. Binary-search the last range
    // whose start <= a instead of walking every mapping (this is called by
    // IsAlive/IsPlausibleObject on hot paths, so avoid the per-range loop).
    size_t lo = 0, hi = g_memRanges.size();
    while (lo < hi) {
        size_t mid = lo + ((hi - lo) >> 1);
        if (g_memRanges[mid].start <= a) lo = mid + 1;
        else hi = mid;
    }
    if (lo == 0) return false;
    const MemRange& r = g_memRanges[lo - 1];
    if (a < r.start || a >= r.end) return false;
    if (need == 0 && !r.r) return false;
    if (need == 1 && !r.x) return false;
    if (need == 2 && !r.w) return false;
    if (size == 0) return true;
    return size <= (size_t) (r.end - a);
}

bool IsReadableAddress(const void* addr, size_t size) {
    if (!addr) return false;
    std::lock_guard<std::mutex> lk(g_memMutex);
    RefreshMemRangesLocked();
    return RangeCoversLocked((uintptr_t) addr, size, 0);
}

bool IsExecutableAddress(const void* addr) {
    if (!addr) return false;
    std::lock_guard<std::mutex> lk(g_memMutex);
    RefreshMemRangesLocked();
    return RangeCoversLocked((uintptr_t) addr, 4, 1);
}

static bool MemStringEquals(const void* addr, const char* expect) {
    if (!addr || !expect) return false;
    size_t n = strlen(expect);
    if (n > 200) return false;
    std::lock_guard<std::mutex> lk(g_memMutex);
    RefreshMemRangesLocked();
    if (!RangeCoversLocked((uintptr_t) addr, n + 1, 0)) return false;
    return memcmp(addr, expect, n + 1) == 0;
}

static bool MemCStringEquals(const char* a, const char* b) {
    if (!a || !b) return false;
    std::lock_guard<std::mutex> lk(g_memMutex);
    RefreshMemRangesLocked();
    for (int i = 0; i < 512; i++) {
        if (!RangeCoversLocked((uintptr_t) a + i, 1, 0) ||
            !RangeCoversLocked((uintptr_t) b + i, 1, 0))
            return false;
        unsigned char ca = (unsigned char) a[i];
        unsigned char cb = (unsigned char) b[i];
        if (ca != cb) return false;
        if (ca == 0) return true;
    }
    return false;
}

static std::string MemStringCopy(const char* s, size_t maxLen = 200) {
    std::string out;
    if (!s) return out;
    std::lock_guard<std::mutex> lk(g_memMutex);
    RefreshMemRangesLocked();
    for (size_t i = 0; i < maxLen; i++) {
        if (!RangeCoversLocked((uintptr_t) s + i, 1, 0)) break;
        char c = s[i];
        if (c == 0) break;
        out.push_back(c);
    }
    return out;
}

// Il2CppClass always starts with image, gc_desc, name, namespaze pointers.
// Validate that much before handing a class pointer back to libil2cpp.
static bool LooksLikeClass(const void* cls) {
    if (!cls || !IsReadableAddress(cls, 0x28)) return false;
    const void* image = nullptr;
    const void* name = nullptr;
    ptrdiff_t nameOff = 16;
    memcpy(&image, cls, sizeof(image));
    memcpy(&name, reinterpret_cast<const char*>(cls) + nameOff, sizeof(name));
    if (!image || !IsReadableAddress(image, 8)) return false;
    if (!name || !IsReadableAddress(name, 1)) return false;
    return true;
}

static bool ReadPtrAt(const void* base, size_t off, void*& out) {
    out = nullptr;
    if (!base) return false;
    std::lock_guard<std::mutex> lk(g_memMutex);
    RefreshMemRangesLocked();
    if (!RangeCoversLocked((uintptr_t) base + off, sizeof(void*), 0)) return false;
    memcpy(&out, reinterpret_cast<const char*>(base) + off, sizeof(out));
    return true;
}

void* SafeResolveIcall(const char* name) {
    if (!name || !*name) return nullptr;
    if (!api.resolve_icall) return nullptr;
    return api.resolve_icall(name);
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
    UR_OPT(class_value_size);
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
    UR_REQ(array_new);
    UR_OPT(array_length);
    // GC handles are optional: Unity builds differ on whether the exported
    // gchandle helpers exist, and every caller already has a null check or a
    // non-handle fallback path. Treating them as required used to abort InitApi
    // on builds that strip them.
    UR_OPT(gchandle_new);
    UR_OPT(gchandle_get_target);
    UR_OPT(gchandle_free);
    UR_OPT(resolve_icall);
    UR_OPT(custom_attrs_from_method);
    UR_OPT(custom_attrs_has_attr);
    UR_OPT(custom_attrs_get_attr);
    UR_OPT(custom_attrs_free);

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

bool MethodHasAttribute(const void* method, const void* attrClass) {
    if (!method || !attrClass || !api.custom_attrs_from_method ||
        !api.custom_attrs_has_attr || !IsReadableAddress(method, 8) ||
        !IsReadableAddress(attrClass, 8))
        return false;
    void* attrs = api.custom_attrs_from_method(method);
    if (!attrs) return false;
    bool has = api.custom_attrs_has_attr(attrs, attrClass);
    if (api.custom_attrs_free) api.custom_attrs_free(attrs);
    return has;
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
static TypeInfo ParseTypeImpl(const void* type, int depth) {
    TypeInfo out;
    if (depth > 8 || !type || !IsReadableAddress(type, 12)) return out;
    uint32_t bits = 0;
    memcpy(&bits, reinterpret_cast<const char*>(type) + 8, sizeof(bits));
    int kind = (int) ((bits >> 16) & 0xFF);
    // Il2CppType bitfield: attrs:16, type:8, num_mods:6, byref:1, pinned:1.
    // Older code read bit 29 (part of num_mods); accept either bit so ref/out
    // parameters are rejected safely without breaking older layouts.
    bool byref = (((bits >> 30) & 1) != 0) || (((bits >> 29) & 1) != 0);
    if (kind < 0x01 || kind > 0x21) {
        // Unexpected layout or corrupted type pointer: refuse to guess.
        return out;
    }
    if (kind == 0x10) { // IL2CPP_TYPE_BYREF: data points at the inner type
        const void* inner = nullptr;
        memcpy(&inner, type, sizeof(inner));
        if (inner && IsReadableAddress(inner, 12)) {
            auto parsed = ParseTypeImpl(inner, depth + 1);
            if (parsed.kind) {
                parsed.byref = true;
                return parsed;
            }
        }
    }
    if (kind == 0x0f) { // PTR: data points at element type
        const void* inner = nullptr;
        memcpy(&inner, type, sizeof(inner));
        if (inner && IsReadableAddress(inner, 12)) {
            auto parsed = ParseTypeImpl(inner, depth + 1);
            if (parsed.kind) {
                parsed.byref = true; // pointers behave like byref for matching purposes
                return parsed;
            }
        }
    }
    out.kind = kind;
    out.byref = byref;
    if (kind == 0x11 || kind == 0x12) {
        if (api.class_from_il2cpp_type) {
            void* cls = api.class_from_il2cpp_type(type);
            if (LooksLikeClass(cls)) out.klass = cls;
        }
        if (!out.klass && api.type_get_class_or_element_class) {
            void* cls = api.type_get_class_or_element_class(type);
            if (LooksLikeClass(cls)) out.klass = cls;
        }
    }
    // IL2CPP_TYPE_GENERICINST (0x15) is intentionally not resolved here:
    // some IL2CPP builds (e.g. Fearing Gorilla) crash inside
    // il2cpp_type_get_class_or_element_class for un-inflated generic
    // signatures such as GetComponentsInChildren<T>(). Generic-instance
    // parameters can still match wildcard specs without a concrete klass.
    return out;
}

TypeInfo ParseType(const void* type) {
    return ParseTypeImpl(type, 0);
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
            if (ti.klass && api.class_get_name && LooksLikeClass(ti.klass) && LooksLikeClass(spec.klass)) {
                const char* a = api.class_get_name(ti.klass);
                const char* b = api.class_get_name(spec.klass);
                if (!MemCStringEquals(a, b)) return false;
                const char* an = api.class_get_namespace ? api.class_get_namespace(ti.klass) : nullptr;
                const char* bn = api.class_get_namespace ? api.class_get_namespace(spec.klass) : nullptr;
                if (!an && !bn) return true;
                return MemCStringEquals(an, bn);
            }
            return false;
        }
    }
    return false;
}

static std::string ClassQualifiedName(const void* cls) {
    if (!LooksLikeClass(cls)) return "?";
    std::string ns = api.class_get_namespace ? MemStringCopy(api.class_get_namespace(cls)) : "";
    std::string name = api.class_get_name ? MemStringCopy(api.class_get_name(cls)) : "?";
    if (name.empty()) name = "?";
    if (!ns.empty()) return ns + "." + name;
    return name;
}

static std::string QualifiedMethodName(const void* cls, const char* name) {
    return ClassQualifiedName(cls) + "::" + (name ? name : "?");
}

static std::string ParamSummary(const void* m) {
    std::string s = "(";
    if (m && IsReadableAddress(m, 0x20) && api.method_get_param_count && api.method_get_param) {
        uint32_t pc = api.method_get_param_count(m);
        if (pc > 64) pc = 64;
        for (uint32_t i = 0; i < pc; i++) {
            if (i) s += ", ";
            const void* pt = api.method_get_param(m, i);
            TypeInfo ti = ParseType(pt);
            if (ti.klass && LooksLikeClass(ti.klass)) {
                std::string ns = api.class_get_namespace ? MemStringCopy(api.class_get_namespace(ti.klass)) : "";
                if (!ns.empty()) { s += ns; s += '.'; }
                s += api.class_get_name ? MemStringCopy(api.class_get_name(ti.klass)) : "?";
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
    if (!m || !IsReadableAddress(m, 0x20)) return r;
    void* fn = nullptr;
    memcpy(&fn, m, sizeof(fn));
    if (fn && IsExecutableAddress(fn)) {
        r.info = m;
        r.fn = fn;
        r.rawIcall = false;
        r.name = name;
        return r;
    }
    // MethodInfo layout differs across Unity versions. In older layouts offset
    // 0 is methodPointer, 8 is invoker_method, 16 is const char* name; in newer
    // Unity 6 builds a second executable method pointer (virtualMethodPointer)
    // can sit at offset 8 and the name pointer moves to offset 24. Only accept
    // the offset-8 pointer when the name is NOT at offset 16 and the name IS at
    // offset 24, so we never mistake an invoker_method for a direct method.
    if (!fn) {
        void* cand = nullptr;
        if (ReadPtrAt(m, 8, cand) && cand && IsExecutableAddress(cand)) {
            void* nameAt16 = nullptr;
            void* nameAt24 = nullptr;
            bool n16 = ReadPtrAt(m, 16, nameAt16) && name && MemStringEquals(nameAt16, name);
            bool n24 = ReadPtrAt(m, 24, nameAt24) && name && MemStringEquals(nameAt24, name);
            if (!n16 && n24) {
                r.info = m;
                r.fn = cand;
                r.rawIcall = false;
                r.name = name;
                return r;
            }
        }
    }
    // Some internal-call wrappers have no methodPointer: try the raw icall.
    if (api.resolve_icall && LooksLikeClass(cls)) {
        std::string qn = QualifiedMethodName(cls, name);
        void* icall = SafeResolveIcall(qn.c_str());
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
    if (!api.class_get_methods || !api.class_get_parent || !api.method_get_name ||
        !api.method_get_param_count || !api.method_get_param) {
        if (logMissing) Log("FindMethod: reflection API missing for %s", name);
        return res;
    }
    if (!LooksLikeClass(cls)) {
        if (logMissing) Log("FindMethod: invalid class pointer for %s", name);
        return res;
    }
    std::vector<TS> specs(params);
    const void* nullFnMatch = nullptr;
    const void* cur = cls;
    for (int depth = 0; cur && depth < 64; depth++) {
        if (!LooksLikeClass(cur)) break;
        void* iter = nullptr;
        const void* m = nullptr;
        int guard = 0;
        while (++guard < 20000 && (m = api.class_get_methods(cur, &iter))) {
            if (!m || !IsReadableAddress(m, 0x20)) continue;
            const char* mn = api.method_get_name(m);
            if (!mn || !MemStringEquals(mn, name)) continue;
            uint32_t pc = api.method_get_param_count(m);
            if (pc > 64 || pc != specs.size()) continue;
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
            if (!LooksLikeClass(c)) break;
            void* iter = nullptr;
            const void* m = nullptr;
            int guard = 0;
            while (++guard < 20000 && (m = api.class_get_methods(c, &iter))) {
                if (!m || !IsReadableAddress(m, 0x20)) continue;
                const char* mn = api.method_get_name(m);
                if (!mn || !MemStringEquals(mn, name)) continue;
                if (!overloads.empty()) overloads += "; ";
                overloads += ParamSummary(m);
                void* firstPtr = nullptr;
                memcpy(&firstPtr, m, sizeof(firstPtr));
                if (firstPtr && IsExecutableAddress(firstPtr)) overloads += " fn";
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
    void* fn = SafeResolveIcall(qn.c_str());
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

// v5.1.1 perf: IL2CPP reflection field lookups were re-scanning the entire class
// hierarchy (with /proc/self/maps checks per field) on every GetInstBool/GetInstObj
// call. Cache the resolved field per (class, name), including negative results.
// Using a vector of (name, field) avoids allocating a std::string on every lookup.
static std::mutex g_fieldCacheMutex;
static std::unordered_map<const void*, std::vector<std::pair<std::string, void*>>> g_fieldCache;

void* FindField(const void* cls, const char* name) {
    if (!cls || !name) return nullptr;
    {
        std::lock_guard<std::mutex> lk(g_fieldCacheMutex);
        auto it = g_fieldCache.find(cls);
        if (it != g_fieldCache.end()) {
            for (const auto& kv : it->second) {
                if (kv.first == name) return kv.second;
            }
        }
    }
    if (!api.class_get_fields || !api.class_get_parent || !api.field_get_name) return nullptr;
    if (!LooksLikeClass(cls)) return nullptr;
    void* found = nullptr;
    const void* c = cls;
    for (int depth = 0; c && depth < 32 && !found; depth++) {
        if (!LooksLikeClass(c)) break;
        void* iter = nullptr;
        const void* f = nullptr;
        int guard = 0;
        while (++guard < 20000 && (f = api.class_get_fields(c, &iter))) {
            if (!f || !IsReadableAddress(f, 0x10)) continue;
            const char* fn = api.field_get_name(f);
            if (fn && MemStringEquals(fn, name)) { found = const_cast<void*>(f); break; }
        }
        c = api.class_get_parent(c);
    }
    {
        std::lock_guard<std::mutex> lk(g_fieldCacheMutex);
        g_fieldCache[cls].push_back({std::string(name), found});
    }
    return found;
}

bool GetStaticFieldRaw(const void* field, void* out, size_t size) {
    if (!field || !out || !api.field_static_get) return false;
    memset(out, 0, size);
    api.field_static_get(field, out);
    return true;
}

// IL2CPP's field_set_value / field_static_set_value take a reference-typed
// value as the object pointer itself, but a value-typed value as a pointer to
// the raw bytes. Normalize callers' "pointer to value buffer" convention.
static bool UrFieldIsReference(const void* field) {
    if (!field || !api.field_get_type) return false;
    int k = ParseType(api.field_get_type(field)).kind;
    return k == 0x0e || k == 0x12 || k == 0x14 || k == 0x15 || k == 0x1c || k == 0x1d;
}

bool SetStaticFieldRaw(const void* field, const void* in, size_t size) {
    if (!field || !in || !api.field_static_set) return false;
    if (UrFieldIsReference(field)) {
        if (size < sizeof(void*)) return false;
        void* obj = nullptr;
        memcpy(&obj, in, sizeof(obj));
        api.field_static_set(field, obj);
        return true;
    }
    api.field_static_set(field, in);
    return true;
}

bool GetInstanceFieldRaw(void* obj, const void* field, void* out, size_t size) {
    if (!obj || !field || !out || !api.field_get_value) return false;
    // Hardening (v5.0): never hand an unreadable instance pointer or a field
    // offset outside the object to il2cpp_field_get_value. Stale Unity wrapper
    // pointers used to crash here during noclip/scene-change cleanup.
    if (!IsReadableAddress(obj, 0x10)) return false;
    if (api.field_get_offset) {
        size_t off = api.field_get_offset(field);
        if (off >= 0x10 && size > 0 && !IsReadableAddress(reinterpret_cast<char*>(obj) + off, size))
            return false;
    }
    memset(out, 0, size);
    api.field_get_value(obj, field, out);
    return true;
}

bool SetInstanceFieldRaw(void* obj, const void* field, const void* in, size_t size) {
    if (!obj || !field || !in || !api.field_set_value) return false;
    if (!IsReadableAddress(obj, 0x10)) return false;
    if (api.field_get_offset) {
        size_t off = api.field_get_offset(field);
        if (off >= 0x10 && size > 0 && !IsReadableAddress(reinterpret_cast<char*>(obj) + off, size))
            return false;
    }
    if (UrFieldIsReference(field)) {
        if (size < sizeof(void*)) return false;
        void* ref = nullptr;
        memcpy(&ref, in, sizeof(ref));
        api.field_set_value(obj, field, ref);
        return true;
    }
    api.field_set_value(obj, field, in);
    return true;
}

void* NewStringRaw(const char* s) {
    if (!api.string_new) return nullptr;
    return api.string_new(s ? s : "");
}

std::string ReadStringRaw(void* monoString) {
    if (!monoString || !IsReadableAddress(monoString, 0x14)) return "";
    int32_t len = 0;
    const uint16_t* chars = nullptr;
    if (api.string_length && api.string_chars) {
        len = api.string_length(monoString);
        chars = reinterpret_cast<const uint16_t*>(api.string_chars(monoString));
    } else {
        memcpy(&len, reinterpret_cast<char*>(monoString) + 0x10, sizeof(len));
        chars = reinterpret_cast<const uint16_t*>(reinterpret_cast<char*>(monoString) + 0x14);
    }
    if (len <= 0 || len > 65536 || !chars || !IsReadableAddress(chars, (size_t) len * 2)) return "";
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

#include "UniversalMenu.hpp"
#include "Soundboard.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

// ===========================================================================
// ME universal v4.0 "huge update" - extra mods, server/admin helpers and
// replicated identity features. All helpers here use raw IL2CPP reflection
// (runtime_invoke + exception checks) and keep their saved state in function-
// local statics so the existing Menu layout stays untouched.
// ===========================================================================

namespace UM {

// ---------------------------------------------------------------------------
// Small reflection / pinning helpers
// ---------------------------------------------------------------------------
static std::string HFmt(const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return std::string(buf);
}

static void* HClassOf(void* obj) {
    if (!obj) return nullptr;
    return *reinterpret_cast<void**>(obj);
}

static const char* HClassName(void* obj) {
    void* cls = HClassOf(obj);
    return (cls && api.class_get_name) ? api.class_get_name(cls) : nullptr;
}

static bool HInvokeOk(const MethodRef& m, void* self, void** params) {
    if (!m.valid() || !m.info || !api.runtime_invoke) return false;
    void* exc = nullptr;
    api.runtime_invoke(m.info, self, params, &exc);
    return exc == nullptr;
}

static void* HInvokeGet(const MethodRef& m, void* self, void** params, bool* ok = nullptr) {
    if (ok) *ok = false;
    if (!m.valid() || !m.info || !api.runtime_invoke) return nullptr;
    void* exc = nullptr;
    void* r = api.runtime_invoke(m.info, self, params, &exc);
    if (exc) return nullptr;
    if (ok) *ok = true;
    return r;
}

// Invokes a method returning a value type boxed result and unboxes it. Returns
// true only when no managed exception was thrown.
static bool HInvokeBoolRet(const MethodRef& m, void* self, void** params, bool* ret) {
    if (ret) *ret = false;
    void* exc = nullptr;
    if (!m.valid() || !m.info || !api.runtime_invoke) return false;
    void* r = api.runtime_invoke(m.info, self, params, &exc);
    if (exc) return false;
    if (ret) {
        void* u = r ? Unbox(r) : nullptr;
        *ret = u ? (*reinterpret_cast<uint8_t*>(u) != 0) : false;
    }
    return true;
}

static bool HUnboxBool(void* boxed, bool def = false) {
    if (!boxed) return def;
    void* u = Unbox(boxed);
    if (!u) return def;
    return *reinterpret_cast<uint8_t*>(u) != 0;
}

static int HUnboxInt(void* boxed, int def = 0) {
    if (!boxed) return def;
    void* u = Unbox(boxed);
    if (!u) return def;
    int32_t v = 0;
    memcpy(&v, u, sizeof(v));
    return (int) v;
}

static float HUnboxFloat(void* boxed, float def = 0.f) {
    if (!boxed) return def;
    void* u = Unbox(boxed);
    if (!u) return def;
    float v = def;
    memcpy(&v, u, sizeof(v));
    return v;
}

// ---------------------------------------------------------------------------
// Managed lifetime helper: pins every temporary object/string created for a
// managed call and releases the handles when the call returns.
// ---------------------------------------------------------------------------
struct HugePins {
    std::vector<GcHandle> handles;

    ~HugePins() {
        for (GcHandle h : handles) SafeGcHandleFree(h);
        handles.clear();
    }

    HugePins() = default;
    HugePins(const HugePins&) = delete;
    HugePins& operator=(const HugePins&) = delete;

    void* add(void* o) {
        if (!o) return nullptr;
        if (api.gchandle_new) {
            GcHandle h = api.gchandle_new(o, true);
            if (h) handles.push_back(h);
        }
        return o;
    }

    void* str(const char* s) {
        if (!s) s = "";
        void* o = NewStringRaw(s);
        return add(o);
    }

    void* boxBool(bool b) {
        static void* cBool = nullptr;
        static bool tried = false;
        if (!tried) {
            tried = true;
            cBool = FindClass("System", "Boolean");
        }
        if (!cBool || !api.value_box) return nullptr;
        uint8_t v = b ? 1 : 0;
        return add(api.value_box(cBool, &v));
    }

    void* boxInt(int v) {
        static void* cInt = nullptr;
        static bool tried = false;
        if (!tried) {
            tried = true;
            cInt = FindClass("System", "Int32");
        }
        if (!cInt || !api.value_box) return nullptr;
        int32_t iv = v;
        return add(api.value_box(cInt, &iv));
    }

    void* boxFloat(float v) {
        static void* cFloat = nullptr;
        static bool tried = false;
        if (!tried) {
            tried = true;
            cFloat = FindClass("System", "Single");
        }
        if (!cFloat || !api.value_box) return nullptr;
        float fv = v;
        return add(api.value_box(cFloat, &fv));
    }
};

static bool HInvokeStr1(const MethodRef& m, void* self, HugePins& pins, const char* s) {
    if (!m.valid() || !m.info || !api.runtime_invoke) return false;
    void* a = pins.str(s ? s : "");
    if (!a) return false;
    // IL2CPP runtime_invoke ABI: reference args are the raw object pointer.
    void* p[1] = {a};
    return HInvokeOk(m, self, p);
}

static bool HInvokeStr2(const MethodRef& m, void* self, HugePins& pins, const char* s1, const char* s2) {
    if (!m.valid() || !m.info || !api.runtime_invoke) return false;
    void* a = pins.str(s1 ? s1 : "");
    void* b = pins.str(s2 ? s2 : "");
    if (!a || !b) return false;
    void* p[2] = {a, b};
    return HInvokeOk(m, self, p);
}

static bool HInvokeStr1RetBool(const MethodRef& m, void* self, HugePins& pins, const char* s,
                               bool* ret = nullptr) {
    if (ret) *ret = false;
    if (!m.valid() || !m.info || !api.runtime_invoke) return false;
    void* a = pins.str(s ? s : "");
    if (!a) return false;
    void* p[1] = {a};
    return HInvokeBoolRet(m, self, p, ret);
}

// ---------------------------------------------------------------------------
// Hashtable helpers (Photon custom properties / room properties)
//
// Photon's Player.CustomProperties / Room.CustomProperties and the tables
// passed to SetCustomProperties(...) are ExitGames.Client.Photon.Hashtable
// (a Dictionary<object, object> subclass), so that type is preferred and
// System.Collections.Hashtable is only a fallback for non-Photon games.
//
// Every table call below uses the IL2CPP direct calling convention
// (self, args..., MethodInfo*) instead of il2cpp_runtime_invoke. The v4.1 live
// test crashed inside the reflection invoker while adding "admin" to a freshly
// created System.Collections.Hashtable (SIGSEGV at pc=0, tombstone_20), so the
// direct path avoids that invoker entirely and logs the chosen constructor.
// ---------------------------------------------------------------------------
static std::string HClassFullName(const void* cls) {
    if (!cls) return "?";
    const char* ns = api.class_get_namespace ? api.class_get_namespace(cls) : "";
    const char* n = api.class_get_name ? api.class_get_name(cls) : "?";
    return std::string(ns && *ns ? ns : "") + (ns && *ns ? "." : "") + (n ? n : "?");
}

static void* HPhotonHashtableClass() {
    static void* cls = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        cls = FindClass("ExitGames.Client.Photon", "Hashtable");
    }
    return cls;
}

static void* HSystemHashtableClass() {
    static void* cls = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        cls = FindClass("System.Collections", "Hashtable");
        if (!cls) cls = FindClass("", "Hashtable");
    }
    return cls;
}

static void* HHashtableClass() {
    static void* cls = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        cls = HPhotonHashtableClass();
        if (cls) {
            Log("huge table: using Photon Hashtable (%p) %s", cls, HClassFullName(cls).c_str());
        } else {
            cls = HSystemHashtableClass();
            Log("huge table: Photon Hashtable missing, fallback System.Collections.Hashtable (%p)", cls);
        }
    }
    return cls;
}

static void HLogTableMethod(const char* what, void* cls, const MethodRef& m) {
    if (!m.valid()) {
        Log("huge table: %s missing on %s", what, HClassFullName(cls).c_str());
        return;
    }
    uint32_t pc = api.method_get_param_count ? api.method_get_param_count(m.info) : 0;
    int rk = -1;
    if (api.method_get_return_type) {
        const void* rt = api.method_get_return_type(m.info);
        if (rt) {
            uint32_t bits = 0;
            memcpy(&bits, reinterpret_cast<const char*>(rt) + 8, sizeof(bits));
            rk = (int) ((bits >> 16) & 0xFF);
        }
    }
    Log("huge table: %s on %s params=%u retKind=%d fn=%p info=%p icall=%d", what,
        HClassFullName(cls).c_str(), pc, rk, m.fn, m.info, m.rawIcall ? 1 : 0);
}

static bool HParamLooksObjectLike(const void* pt) {
    if (!pt) return false;
    uint32_t bits = 0;
    memcpy(&bits, reinterpret_cast<const char*>(pt) + 8, sizeof(bits));
    int kind = (int) ((bits >> 16) & 0xFF);
    switch (kind) {
        case 0x12: // CLASS
        case 0x13: // VAR (generic parameter)
        case 0x14: // ARRAY
        case 0x15: // GENERICINST
        case 0x1c: // OBJECT
        case 0x1d: // SZARRAY
        case 0x1e: // MVAR
            return true;
        default:
            return false;
    }
}

// Finds name/paramCount on cls (or a parent) accepting only object-like
// parameters. Photon.Hashtable declares byte-key shortcuts (set_Item(byte,
// object), ContainsKey(byte), Remove(byte), get_Item(byte)) next to the object
// overloads; a wildcard search binds to a byte overload when it comes first.
static MethodRef HFindObjectMethod(void* cls, const char* name, int paramCount) {
    MethodRef r;
    if (!cls || !name) return r;
    const void* cur = cls;
    for (int depth = 0; cur && depth < 16; depth++) {
        void* iter = nullptr;
        const void* m = nullptr;
        while ((m = api.class_get_methods(cur, &iter))) {
            const char* mn = api.method_get_name ? api.method_get_name(m) : nullptr;
            if (!mn || strcmp(mn, name) != 0) continue;
            uint32_t pc = api.method_get_param_count ? api.method_get_param_count(m) : 0;
            if ((int) pc != paramCount) continue;
            bool ok = true;
            for (uint32_t i = 0; i < pc; i++) {
                if (!HParamLooksObjectLike(api.method_get_param(m, i))) { ok = false; break; }
            }
            if (!ok) continue;
            const void* fn = nullptr;
            memcpy(&fn, m, sizeof(fn));
            if (!fn) continue;
            r.info = m;
            r.fn = const_cast<void*>(fn);
            r.rawIcall = false;
            r.name = name;
            return r;
        }
        cur = api.class_get_parent(cur);
    }
    return r;
}

static void* HNewHashtable(HugePins& pins) {
    void* cls = HHashtableClass();
    if (!cls || !api.object_new) {
        Log("huge table: no Hashtable class / object_new unavailable");
        return nullptr;
    }
    void* ht = api.object_new(cls);
    if (!ht) {
        Log("huge table: object_new(%s) failed", HClassFullName(cls).c_str());
        return nullptr;
    }
    pins.add(ht);
    static void* seen = nullptr;
    static MethodRef ctor;
    if (seen != cls) {
        seen = cls;
        ctor = FindMethod(cls, ".ctor", {}, false);
        HLogTableMethod(".ctor", cls, ctor);
    }
    if (!ctor.valid()) return nullptr;
    CallI<void>(ctor, ht);
    MethodRef cnt = FindMethod(cls, "get_Count", {}, false);
    int n = cnt.valid() ? CallI<int>(cnt, ht) : -1;
    Log("huge table: created %s obj=%p count=%d", HClassFullName(cls).c_str(), ht, n);
    return ht;
}

static bool HHashtableSet(void* ht, void* key, void* val) {
    if (!ht || !key) return false;
    void* cls = HClassOf(ht);
    if (!cls) cls = HHashtableClass();
    if (!cls) return false;
    // set_Item first: unlike Add it also overwrites existing keys without
    // throwing, which keeps the direct native call exception-free.
    MethodRef m = HFindObjectMethod(cls, "set_Item", 2);
    if (!m.valid()) m = HFindObjectMethod(cls, "Add", 2);
    if (!m.valid()) {
        static bool logged = false;
        if (!logged) {
            logged = true;
            Log("huge table: set_Item/Add missing on %s", HClassFullName(cls).c_str());
        }
        return false;
    }
    CallI<void, void*, void*>(m, ht, key, val);
    return true;
}

static bool HHashtableContains(void* ht, void* key) {
    if (!ht || !key) return false;
    void* cls = HClassOf(ht);
    if (!cls) cls = HHashtableClass();
    if (!cls) return false;
    MethodRef m = HFindObjectMethod(cls, "ContainsKey", 1);
    if (!m.valid()) m = FindMethod(cls, "Contains", {TS::Wildcard(0)}, false);
    if (!m.valid()) return false;
    return CallI<bool, void*>(m, ht, key);
}

static void* HHashtableGet(void* ht, void* key, bool* ok = nullptr) {
    if (ok) *ok = false;
    if (!ht || !key) return nullptr;
    void* cls = HClassOf(ht);
    if (!cls) cls = HHashtableClass();
    if (!cls) return nullptr;
    MethodRef m = HFindObjectMethod(cls, "get_Item", 1);
    if (!m.valid()) return nullptr;
    void* r = CallI<void*, void*>(m, ht, key);
    if (ok) *ok = true;
    return r;
}

static int HHashtableCount(void* ht) {
    if (!ht) return 0;
    void* cls = HClassOf(ht);
    if (!cls) cls = HHashtableClass();
    if (!cls) return 0;
    MethodRef m = FindMethod(cls, "get_Count", {}, false);
    if (!m.valid()) return 0;
    return CallI<int>(m, ht);
}

static bool HHashtableRemove(void* ht, void* key) {
    if (!ht || !key) return false;
    void* cls = HClassOf(ht);
    if (!cls) cls = HHashtableClass();
    if (!cls) return false;
    MethodRef m = HFindObjectMethod(cls, "Remove", 1);
    if (!m.valid()) return false;
    CallI<void, void*>(m, ht, key);
    return true;
}

// Copies (key, value) pairs out of a Hashtable. Uses Keys + CopyTo(object[], 0)
// first and falls back to the IDictionaryEnumerator when CopyTo is unavailable.
static void HHashtableEntries(void* ht, std::vector<std::pair<void*, void*>>& out, int maxEntries = 48) {
    out.clear();
    if (!ht || maxEntries <= 0) return;
    void* cls = HClassOf(ht);
    if (!cls) cls = HHashtableClass();
    if (!cls) return;
    int n = HHashtableCount(ht);
    if (n <= 0) return;
    int want = n < maxEntries ? n : maxEntries;
    void* cObj = FindClass("System", "Object");
    if (cObj && api.array_new) {
        MethodRef mKeys = FindMethod(cls, "get_Keys", {}, false);
        bool ok = false;
        void* keys = HInvokeGet(mKeys, ht, nullptr, &ok);
        if (keys) {
            MethodRef mCopy = FindMethod(HClassOf(keys), "CopyTo", {TS::Wildcard(0), TS::Wildcard(0)}, false);
            if (mCopy.valid()) {
                void* arr = api.array_new(cObj, (size_t) want);
                if (arr) {
                    GcHandle arrHandle = api.gchandle_new ? api.gchandle_new(arr, true) : 0;
                    int32_t idx = 0;
                    // runtime_invoke ABI: reference args are raw pointers (arr), value args are pointers (&idx).
                    void* p[2] = {arr, &idx};
                    bool copied = HInvokeOk(mCopy, keys, p);
                    if (copied) {
                        for (int i = 0; i < want; i++) {
                            void* k = ArrayGet<void*>(arr, (uint32_t) i);
                            if (!k) continue;
                            bool gok = false;
                            void* v = HHashtableGet(ht, k, &gok);
                            out.push_back({k, gok ? v : nullptr});
                        }
                    }
                    if (arrHandle) SafeGcHandleFree(arrHandle);
                    if (copied && !out.empty()) return;
                }
            }
        }
    }
    // Enumerator fallback: IDictionaryEnumerator.MoveNext / Key / Value.
    MethodRef mEnum = FindMethod(cls, "GetEnumerator", {}, false);
    bool eok = false;
    void* en = HInvokeGet(mEnum, ht, nullptr, &eok);
    if (!en) return;
    void* ecls = HClassOf(en);
    if (!ecls) return;
    MethodRef mNext = FindMethod(ecls, "MoveNext", {}, false);
    MethodRef mKey = FindMethod(ecls, "get_Key", {}, false);
    MethodRef mVal = FindMethod(ecls, "get_Value", {}, false);
    for (int i = 0; i < maxEntries; i++) {
        bool nok = false;
        void* r = HInvokeGet(mNext, en, nullptr, &nok);
        if (!nok || !HUnboxBool(r, false)) break;
        bool kok = false, vok = false;
        void* k = HInvokeGet(mKey, en, nullptr, &kok);
        void* v = HInvokeGet(mVal, en, nullptr, &vok);
        if (kok && k) out.push_back({k, vok ? v : nullptr});
    }
}

static void HTableStr(void* ht, HugePins& pins, const char* key, const char* val) {
    void* k = pins.str(key);
    void* v = pins.str(val);
    if (k && ht) HHashtableSet(ht, k, v);
}

static void HTableInt(void* ht, HugePins& pins, const char* key, int val) {
    void* k = pins.str(key);
    void* v = pins.boxInt(val);
    if (k && ht) HHashtableSet(ht, k, v);
}

static void HTableFloat(void* ht, HugePins& pins, const char* key, float val) {
    void* k = pins.str(key);
    void* v = pins.boxFloat(val);
    if (k && ht) HHashtableSet(ht, k, v);
}

static void HTableBool(void* ht, HugePins& pins, const char* key, bool val) {
    void* k = pins.str(key);
    void* v = pins.boxBool(val);
    if (k && ht) HHashtableSet(ht, k, v);
}

static void HTableObj(void* ht, void* keyObj, void* valObj) {
    if (ht && keyObj) HHashtableSet(ht, keyObj, valObj);
}

// ---------------------------------------------------------------------------
// Custom-property display helpers
// ---------------------------------------------------------------------------
static std::string HPropValueToString(void* v) {
    if (!v) return "null";
    void* cls = HClassOf(v);
    const char* cn = (cls && api.class_get_name) ? api.class_get_name(cls) : nullptr;
    if (cn) {
        if (strcmp(cn, "String") == 0) return ReadStringRaw(v);
        if (strcmp(cn, "Boolean") == 0) return HUnboxBool(v, false) ? "true" : "false";
        if (strcmp(cn, "Int32") == 0) return std::to_string(HUnboxInt(v, 0));
        if (strcmp(cn, "Single") == 0) return HFmt("%.2f", HUnboxFloat(v, 0.f));
        if (strcmp(cn, "Double") == 0) {
            void* u = Unbox(v);
            double d = 0.0;
            if (u) memcpy(&d, u, sizeof(d));
            return HFmt("%.2f", d);
        }
        if (strcmp(cn, "Byte") == 0 || strcmp(cn, "Int16") == 0) {
            void* u = Unbox(v);
            int iv = 0;
            if (u) memcpy(&iv, u, sizeof(int16_t));
            return std::to_string(iv);
        }
    }
    return std::string("<") + (cn ? cn : "object") + ">";
}

static const char* kHugePrivKeys[] = {
        "admin", "isAdmin", "owner", "isOwner", "role", "permissions",
        "moderator", "vip", "rank", "developer", "isAdminOrOwner", "privilege"
};
static const int kHugePrivKeyCount = (int) (sizeof(kHugePrivKeys) / sizeof(kHugePrivKeys[0]));

static std::string HPropsSummaryKeys(void* ht, const char* const* keys, int nkeys, bool includeCount) {
    if (!ht) return "(none)";
    std::string out;
    int shown = 0;
    for (int i = 0; i < nkeys; i++) {
        if (!keys[i]) continue;
        void* k = PinnedString(keys[i]);
        if (!k) continue;
        if (!HHashtableContains(ht, k)) continue;
        bool ok = false;
        void* v = HHashtableGet(ht, k, &ok);
        if (shown) out += ' ';
        out += keys[i];
        out += '=';
        out += ok ? HPropValueToString(v) : std::string("?");
        shown++;
        if (out.size() > 240) break;
    }
    if (includeCount) {
        if (shown) out += ' ';
        out += "(n=" + std::to_string(HHashtableCount(ht)) + ")";
        shown++;
    }
    if (!shown) return includeCount ? "(empty)" : "(none)";
    return out;
}

static std::string HPropsSummaryAll(void* ht, int maxKeys = 10) {
    if (!ht) return "(none)";
    std::vector<std::pair<void*, void*>> entries;
    HHashtableEntries(ht, entries, maxKeys);
    if (entries.empty()) return HHashtableCount(ht) > 0 ? "(unreadable)" : "(empty)";
    std::string out;
    for (size_t i = 0; i < entries.size(); i++) {
        if (i) out += ' ';
        std::string key = ReadStringRaw(entries[i].first);
        if (key.empty()) key = "?";
        out += key;
        out += '=';
        out += HPropValueToString(entries[i].second);
        if (out.size() > 240) break;
    }
    return out;
}

// ---------------------------------------------------------------------------
// PhotonNetwork / Photon Player reflection helpers
// ---------------------------------------------------------------------------
static void* HPhotonClass() {
    static void* pn = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        pn = FindClass("Photon.Pun", "PhotonNetwork");
        if (!pn) pn = FindClass("", "PhotonNetwork");
    }
    return pn;
}

static void* HPlayerClass() {
    static void* pc = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        pc = FindClass("Photon.Realtime", "Player");
        if (!pc) pc = FindClass("", "PhotonPlayer");
        if (!pc) pc = FindClass("Photon.Pun", "PhotonPlayer");
    }
    return pc;
}

static void* HRoomClass() {
    static void* rc = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        rc = FindClass("Photon.Realtime", "Room");
        if (!rc) rc = FindClass("", "Room");
    }
    return rc;
}

// Calls a parameterless static/instance getter on PhotonNetwork (self = null).
static void* HPhotonStaticGet(const char* name, bool* ok = nullptr) {
    if (ok) *ok = false;
    void* pn = HPhotonClass();
    if (!pn) return nullptr;
    MethodRef m = FindMethod(pn, name, {}, false);
    return HInvokeGet(m, nullptr, nullptr, ok);
}

static bool HPhotonStaticBool(const char* name, bool def = false) {
    bool ok = false;
    void* r = HPhotonStaticGet(name, &ok);
    if (!ok) return def;
    return HUnboxBool(r, def);
}

static void* HLocalPhotonPlayer() {
    void* p = HPhotonStaticGet("get_LocalPlayer");
    if (!p) {
        // Some forks expose LocalPlayer as a static field.
        void* pn = HPhotonClass();
        if (pn) {
            void* f = FindField(pn, "LocalPlayer");
            if (f) {
                void* v = nullptr;
                if (GetStaticFieldRaw(f, &v, sizeof(v)) && v) return v;
            }
        }
    }
    return p;
}

static void* HCurrentRoom() {
    return HPhotonStaticGet("get_CurrentRoom");
}

static bool HPhotonInRoom() {
    return HPhotonStaticBool("get_InRoom", false);
}

static bool HPhotonIsMaster() {
    void* p = HLocalPhotonPlayer();
    if (!p) return false;
    void* cls = HClassOf(p);
    if (!cls) cls = HPlayerClass();
    if (!cls) return false;
    MethodRef m = FindMethod(cls, "get_IsMasterClient", {}, false);
    bool ok = false;
    bool ret = false;
    if (HInvokeBoolRet(m, p, nullptr, &ret)) return ret;
    (void) ok;
    return false;
}

static std::string HPhotonNickName() {
    void* p = HLocalPhotonPlayer();
    if (!p) return "";
    void* cls = HClassOf(p);
    if (!cls) cls = HPlayerClass();
    if (!cls) return "";
    MethodRef m = FindMethod(cls, "get_NickName", {}, false);
    bool ok = false;
    void* r = HInvokeGet(m, p, nullptr, &ok);
    return (ok && r) ? ReadStringRaw(r) : std::string();
}

// Reads Player.CustomProperties / Room.CustomProperties (method, field fallback).
static void* HObjectCustomProps(void* obj) {
    if (!obj) return nullptr;
    void* cls = HClassOf(obj);
    if (!cls) return nullptr;
    MethodRef m = FindMethod(cls, "get_CustomProperties", {}, false);
    bool ok = false;
    void* ht = HInvokeGet(m, obj, nullptr, &ok);
    if (ht) return ht;
    void* f = FindField(cls, "<CustomProperties>k__BackingField");
    if (!f) f = FindField(cls, "CustomProperties");
    if (f) {
        void* v = nullptr;
        if (GetInstanceFieldRaw(obj, f, &v, sizeof(v)) && v) return v;
    }
    return nullptr;
}

static bool HInvokePlayerSetProps(void* player, void* ht) {
    if (!player || !ht) return false;
    void* cls = HClassOf(player);
    if (!cls) cls = HPlayerClass();
    if (!cls) return false;
    // Try the 3-arg overload (properties, expectedValues, webFlags), then 2, then 1.
    {
        MethodRef m = FindMethod(cls, "SetCustomProperties",
                                 {TS::Wildcard(), TS::Wildcard(), TS::Wildcard()}, false);
        if (m.valid()) {
            void* p[3] = {ht, nullptr, nullptr};
            bool ret = false;
            if (HInvokeBoolRet(m, player, p, &ret)) return ret;
        }
    }
    {
        MethodRef m = FindMethod(cls, "SetCustomProperties", {TS::Wildcard(), TS::Wildcard()}, false);
        if (m.valid()) {
            void* p[2] = {ht, nullptr};
            bool ret = false;
            if (HInvokeBoolRet(m, player, p, &ret)) return ret;
        }
    }
    {
        MethodRef m = FindMethod(cls, "SetCustomProperties", {TS::Wildcard()}, false);
        if (m.valid()) {
            void* p[1] = {ht};
            bool ret = false;
            if (HInvokeBoolRet(m, player, p, &ret)) return ret;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// Static menu helpers shared by the huge mods
// ---------------------------------------------------------------------------
static Mod* HFind(Menu* m, const char* id) {
    return (m && id) ? m->FindMod(id) : nullptr;
}

static void HSetToggle(Menu* m, const char* id, bool on) {
    Mod* mod = HFind(m, id);
    if (!mod || mod->type != ModType::Toggle) return;
    if (mod->enabled == on) return;
    mod->enabled = on;
    if (mod->onToggle) mod->onToggle(on);
    m->uiDirtyText = true;
}

static bool HSetCycle(Menu* m, const char* id, int idx) {
    Mod* mod = HFind(m, id);
    if (!mod || mod->type != ModType::Cycle || mod->values.empty()) return false;
    if (idx < 0) idx = 0;
    if (idx >= (int) mod->values.size()) idx = (int) mod->values.size() - 1;
    mod->cycleIndex = idx;
    if (mod->onCycle) mod->onCycle(idx);
    m->uiDirtyText = true;
    return true;
}

static bool HCycleOne(Menu* m, const char* id) {
    Mod* mod = HFind(m, id);
    if (!mod || mod->type != ModType::Cycle || mod->values.empty()) return false;
    int n = (int) mod->values.size();
    return HSetCycle(m, id, (mod->cycleIndex + 1) % n);
}

static bool HResetSlider(Menu* m, const char* id) {
    Mod* mod = HFind(m, id);
    if (!mod || mod->type != ModType::Slider) return false;
    mod->sliderVal = mod->sliderDefault;
    if (mod->onSlide) mod->onSlide(mod->sliderVal);
    m->uiDirtyText = true;
    return true;
}

static bool HDoAction(Menu* m, const char* id) {
    Mod* mod = HFind(m, id);
    if (!mod || !mod->onAction) return false;
    mod->onAction();
    return true;
}

// Resets every Toggle/Cycle/Slider in one category the same way ResetAllMods
// does. Action rows and mods whose IDs start with skipPrefix are untouched.
static int HResetCategory(Menu* m, int cat, const char* skipPrefix = nullptr) {
    if (!m || cat < 0 || cat >= (int) m->cats.size()) return 0;
    int changed = 0;
    for (Mod& mod : m->cats[cat].mods) {
        if (skipPrefix && mod.id.rfind(skipPrefix, 0) == 0) continue;
        if (mod.type == ModType::Toggle && mod.enabled) {
            mod.enabled = false;
            if (mod.onToggle) mod.onToggle(false);
            changed++;
        } else if (mod.type == ModType::Cycle && mod.cycleIndex != 0) {
            mod.cycleIndex = 0;
            if (mod.onCycle) mod.onCycle(0);
            changed++;
        } else if (mod.type == ModType::Slider && std::fabs(mod.sliderVal - mod.sliderDefault) > 1e-6f) {
            mod.sliderVal = mod.sliderDefault;
            if (mod.onSlide) mod.onSlide(mod.sliderVal);
            changed++;
        }
    }
    if (changed) m->uiDirtyText = true;
    return changed;
}

static int HDisableTogglePrefix(Menu* m, const char* prefix, const char* exceptId = nullptr) {
    if (!m || !prefix) return 0;
    int changed = 0;
    for (auto& c : m->cats) {
        for (Mod& mod : c.mods) {
            if (mod.type != ModType::Toggle || !mod.enabled) continue;
            if (mod.id.rfind(prefix, 0) != 0) continue;
            if (exceptId && mod.id == exceptId) continue;
            mod.enabled = false;
            if (mod.onToggle) mod.onToggle(false);
            changed++;
        }
    }
    if (changed) m->uiDirtyText = true;
    return changed;
}

static int HCountMods(Menu* m) {
    int n = 0;
    if (!m) return 0;
    for (auto& c : m->cats) n += (int) c.mods.size();
    return n;
}

static void HNotifyUser(Menu* m, const std::string& s, float secs = 3.0f) {
    if (m) m->Notify(s, secs);
    Log("huge: %s", s.c_str());
}

// ---------------------------------------------------------------------------
// Admin / Owner privilege giver
// ---------------------------------------------------------------------------
enum HPrivKind { HPV_BOOL = 0, HPV_ONE = 1, HPV_NEG1 = 2, HPV_99 = 3 };

struct HPrivPropSpec {
    const char* key;
    int kind;
    int roleMask; // 1 admin, 2 owner, 4 moderator, 8 developer, 0 = every mode
};

static const HPrivPropSpec kHPrivProps[] = {
        {"admin", HPV_BOOL, 1},
        {"isAdmin", HPV_BOOL, 1},
        {"owner", HPV_BOOL, 2},
        {"isOwner", HPV_BOOL, 2},
        {"moderator", HPV_BOOL, 4},
        {"isModerator", HPV_BOOL, 4},
        {"developer", HPV_BOOL, 8},
        {"isDeveloper", HPV_BOOL, 8},
        {"vip", HPV_BOOL, 3},
        {"role", HPV_ONE, 0},
        {"rank", HPV_ONE, 0},
        {"permissions", HPV_NEG1, 0},
        {"privilege", HPV_NEG1, 0},
        {"level", HPV_99, 0},
};
static const int kHPrivPropCount = (int) (sizeof(kHPrivProps) / sizeof(kHPrivProps[0]));

static const char* HAdminModeName(int mode) {
    switch (mode) {
        case 1: return "Admin";
        case 2: return "Owner";
        case 3: return "Moderator";
        case 4: return "Developer";
        default: return "Admin+Owner";
    }
}

static int HAdminMask(int mode) {
    switch (mode) {
        case 1: return 1;
        case 2: return 2;
        case 3: return 4;
        case 4: return 8;
        default: return 3;
    }
}

static int HPrivIntValue(int kind) {
    switch (kind) {
        case HPV_ONE: return 1;
        case HPV_NEG1: return -1;
        case HPV_99: return 99;
        default: return 1;
    }
}

static int HPrivKindForKey(const std::string& key) {
    for (int i = 0; i < kHPrivPropCount; i++)
        if (key == kHPrivProps[i].key) return kHPrivProps[i].kind;
    return HPV_BOOL;
}

struct HugePropVal {
    int kind = 0; // 0 null, 1 bool, 2 int, 3 float, 4 string, 5 other
    bool b = false;
    int i = 0;
    float f = 0.f;
    std::string s;
};

struct HugeSavedProp {
    std::string key;
    bool existed = false;
    HugePropVal val;
};

static std::vector<HugeSavedProp> g_adminSavedProps;
static bool g_adminPropsApplied = false;

static HugePropVal HReadPropVal(void* v) {
    HugePropVal pv;
    if (!v) return pv;
    const char* cn = HClassName(v);
    if (cn) {
        if (strcmp(cn, "Boolean") == 0) {
            pv.kind = 1;
            pv.b = HUnboxBool(v, false);
            return pv;
        }
        if (strcmp(cn, "Int32") == 0) {
            pv.kind = 2;
            pv.i = HUnboxInt(v, 0);
            return pv;
        }
        if (strcmp(cn, "Single") == 0) {
            pv.kind = 3;
            pv.f = HUnboxFloat(v, 0.f);
            return pv;
        }
        if (strcmp(cn, "String") == 0) {
            pv.kind = 4;
            pv.s = ReadStringRaw(v);
            return pv;
        }
    }
    pv.kind = 5;
    return pv;
}

static void* HBoxPropVal(HugePins& pins, const HugePropVal& pv) {
    switch (pv.kind) {
        case 1: return pins.boxBool(pv.b);
        case 2: return pins.boxInt(pv.i);
        case 3: return pins.boxFloat(pv.f);
        case 4: return pins.str(pv.s.c_str());
        default: return nullptr;
    }
}

static bool HInvokeSetCustomProps(void* target, void* ht) {
    if (!target || !ht) return false;
    void* cls = HClassOf(target);
    if (!cls) return false;
    {
        MethodRef m = FindMethod(cls, "SetCustomProperties",
                                 {TS::Wildcard(), TS::Wildcard(), TS::Wildcard()}, false);
        if (m.valid()) {
            void* p[3] = {ht, nullptr, nullptr};
            bool ret = false;
            if (HInvokeBoolRet(m, target, p, &ret)) return ret;
        }
    }
    {
        MethodRef m = FindMethod(cls, "SetCustomProperties", {TS::Wildcard(), TS::Wildcard()}, false);
        if (m.valid()) {
            void* p[2] = {ht, nullptr};
            bool ret = false;
            if (HInvokeBoolRet(m, target, p, &ret)) return ret;
        }
    }
    {
        MethodRef m = FindMethod(cls, "SetCustomProperties", {TS::Wildcard()}, false);
        if (m.valid()) {
            void* p[1] = {ht};
            bool ret = false;
            if (HInvokeBoolRet(m, target, p, &ret)) return ret;
        }
    }
    return false;
}

bool Menu::HugeSetSyncedPrivileges(bool on) {
    void* player = HLocalPhotonPlayer();
    if (!player) {
        if (on) Log("huge admin: no Photon local player (not in a Photon room)");
        else {
            // Left the lobby / disconnected: nothing to restore, drop stale snapshots
            // so the next lobby snapshots its own original properties.
            if (g_adminPropsApplied || !g_adminSavedProps.empty())
                Log("huge admin: no local player; dropped stale saved prop state");
            g_adminSavedProps.clear();
            g_adminPropsApplied = false;
        }
        return false;
    }
    int mask = HAdminMask(netAdminMode);
    if (on) {
        HugePins pins;
        void* cur = HObjectCustomProps(player);
        Log("huge admin: local player=%p (%s) curProps=%p", player,
            HClassName(player) ? HClassName(player) : "?", cur);
        if (!g_adminPropsApplied) {
            g_adminSavedProps.clear();
            for (int i = 0; i < kHPrivPropCount; i++) {
                const HPrivPropSpec& spec = kHPrivProps[i];
                if (spec.roleMask && !(spec.roleMask & mask)) continue;
                HugeSavedProp sp;
                sp.key = spec.key;
                if (cur) {
                    void* k = pins.str(spec.key);
                    if (k && HHashtableContains(cur, k)) {
                        bool ok = false;
                        void* v = HHashtableGet(cur, k, &ok);
                        if (ok) {
                            sp.existed = true;
                            sp.val = HReadPropVal(v);
                        }
                    }
                }
                g_adminSavedProps.push_back(sp);
            }
        }
        void* ht = HNewHashtable(pins);
        if (!ht) {
            Log("huge admin: failed to allocate custom-properties table");
            return false;
        }
        for (int i = 0; i < kHPrivPropCount; i++) {
            const HPrivPropSpec& spec = kHPrivProps[i];
            if (spec.roleMask && !(spec.roleMask & mask)) continue;
            switch (spec.kind) {
                case HPV_BOOL: HTableBool(ht, pins, spec.key, true); break;
                case HPV_ONE: HTableInt(ht, pins, spec.key, 1); break;
                case HPV_NEG1: HTableInt(ht, pins, spec.key, -1); break;
                case HPV_99: HTableInt(ht, pins, spec.key, 99); break;
            }
        }
        Log("huge admin: table ht=%p count=%d, calling SetCustomProperties(%s)",
            ht, HHashtableCount(ht), HClassName(player) ? HClassName(player) : "?");
        bool ok = HInvokeSetCustomProps(player, ht);
        if (ok) g_adminPropsApplied = true;
        Log("huge admin: synced custom properties %s (%zu keys, mode=%s)",
            ok ? "SENT" : "FAILED", g_adminSavedProps.size(), HAdminModeName(netAdminMode));
        return ok;
    }
    if (!g_adminPropsApplied && g_adminSavedProps.empty()) return false;
    // Restore saved values. Keys that did not exist originally are reset with
    // explicit false / 0 boxes instead of null: a Photon Hashtable holding null
    // values crashed Player.SetCustomProperties during its entry scan
    // (tombstone_21, key read as 0x1), while fully boxed tables are accepted.
    HugePins pins;
    void* ht = HNewHashtable(pins);
    if (!ht) return false;
    int restored = 0, boxedFallback = 0;
    for (const HugeSavedProp& sp : g_adminSavedProps) {
        void* k = pins.str(sp.key.c_str());
        if (!k) continue;
        void* v = sp.existed ? HBoxPropVal(pins, sp.val) : nullptr;
        if (!v) {
            if (HPrivKindForKey(sp.key) == HPV_BOOL) v = pins.boxBool(false);
            else v = pins.boxInt(0);
            boxedFallback++;
        }
        if (HHashtableSet(ht, k, v)) restored++;
    }
    Log("huge admin: restoring %d saved keys (%d missing keys reset to false/0, table=%p count=%d)",
        restored, boxedFallback, ht, HHashtableCount(ht));
    bool ok = HInvokeSetCustomProps(player, ht);
    g_adminSavedProps.clear();
    g_adminPropsApplied = false;
    Log("huge admin: cleared custom properties %s", ok ? "SENT" : "FAILED");
    return ok;
}

static std::string HNormFieldName(const char* rawIn) {
    std::string s = rawIn ? rawIn : "";
    if (s.empty()) return s;
    if (s[0] == '<') {
        size_t gt = s.find('>');
        if (gt != std::string::npos && gt > 1) s = s.substr(1, gt - 1);
    } else if (s.size() >= 2 && s[0] == 'm' && s[1] == '_') {
        s = s.substr(2);
    } else if (s.size() >= 2 && s[0] == 'm' && std::isupper((unsigned char) s[1])) {
        s = s.substr(1);
    }
    std::string low;
    low.reserve(s.size());
    for (char c : s) {
        if (c == '_' || c == ' ' || c == '-' || c == '$') continue;
        low.push_back((char) std::tolower((unsigned char) c));
    }
    return low;
}

static bool HNameIn(const std::string& n, std::initializer_list<const char*> list) {
    for (const char* s : list) if (n == s) return true;
    return false;
}

struct HPrivFieldMatch {
    bool ok = false;
    int kind = 0;
};

static HPrivFieldMatch HMatchPrivField(const std::string& n, bool isBool, int mode) {
    HPrivFieldMatch r;
    int mask = HAdminMask(mode);
    if (isBool) {
        bool match = false;
        if (HNameIn(n, {"admin", "isadmin", "superadmin", "issuperadmin", "hasadmin",
                        "isadministrator", "administrator", "adminflag", "isadminuser"}))
            match = (mask & 1) != 0;
        else if (HNameIn(n, {"owner", "isowner", "hasowner", "host", "ishost", "creator",
                             "iscreator", "roomowner", "isroomowner"}))
            match = (mask & 2) != 0;
        else if (HNameIn(n, {"moderator", "ismoderator", "ismod", "mod", "moderatorflag"}))
            match = (mask & 4) != 0;
        else if (HNameIn(n, {"developer", "isdeveloper", "dev", "isdev", "developerflag",
                             "isdeveloperuser"}))
            match = (mask & 8) != 0;
        else if (HNameIn(n, {"privileged", "isprivileged", "privilegeduser", "isprivilegeduser",
                             "hasprivileges", "hasprivilege", "superuser", "issuperuser",
                             "isadminorowner", "adminorowner", "isowneroradmin", "staff", "isstaff"}))
            match = true;
        else if (HNameIn(n, {"vip", "isvip", "vipuser", "isvipuser"}))
            match = true;
        if (match) {
            r.ok = true;
            r.kind = HPV_BOOL;
        }
        return r;
    }
    if (HNameIn(n, {"role", "userrole", "playerrole", "roleid", "assignedrole", "rank", "userrank",
                    "rankid", "playerrank"})) {
        r.ok = true;
        r.kind = HPV_ONE;
    } else if (HNameIn(n, {"permissions", "permission", "permissionflags", "permissionlevel",
                           "privileges", "privilege", "privilegeflags", "privlevel"})) {
        r.ok = true;
        r.kind = HPV_NEG1;
    } else if (HNameIn(n, {"level", "adminlevel", "ranklevel", "accountlevel", "userlevel",
                           "accesslevel"})) {
        r.ok = true;
        r.kind = HPV_99;
    }
    return r;
}

struct HAdminFieldSave {
    void* obj = nullptr;
    GcHandle root = 0;
    const void* field = nullptr;
    bool isInt = false;
    bool oldBool = false;
    int oldInt = 0;
    int newInt = 0;
};

static std::vector<HAdminFieldSave> g_adminFields;
static float g_adminNextRescan = 0.f;
static float g_adminNextPropPush = 0.f;

static int HAdminTrackedIndex(void* obj, const void* field) {
    for (size_t i = 0; i < g_adminFields.size(); i++)
        if (g_adminFields[i].obj == obj && g_adminFields[i].field == field) return (int) i;
    return -1;
}

// Applies the privilege value to any newly discovered field and appends it to
// the saved list. Returns true when the field was newly tracked.
static bool HAdminConsiderField(Menu* m, void* obj, const void* field, const char* fieldName) {
    if (!api.field_get_type || !api.field_get_offset || !api.field_get_value || !api.field_set_value ||
        !field || !fieldName)
        return false;
    size_t off = api.field_get_offset(field);
    if (off == 0) return false; // static field: skip
    const void* ft = api.field_get_type(field);
    if (!ft) return false;
    TypeInfo ti = ParseType(ft);
    bool isBool = ti.kind == 0x02;
    bool isInt = ti.kind == 0x08;
    if (!isBool && !isInt) return false;
    std::string norm = HNormFieldName(fieldName);
    if (norm.empty()) return false;
    HPrivFieldMatch pm = HMatchPrivField(norm, isBool, m->netAdminMode);
    if (!pm.ok) return false;
    if (HAdminTrackedIndex(obj, field) >= 0) return false;
    if (g_adminFields.size() >= 512) return false;
    HAdminFieldSave s;
    s.obj = obj;
    s.field = field;
    s.isInt = isInt;
    if (isBool) {
        uint8_t ov = 0;
        api.field_get_value(obj, field, &ov);
        s.oldBool = ov != 0;
        s.newInt = 1;
        uint8_t nv = 1;
        api.field_set_value(obj, field, &nv);
    } else {
        int32_t ov = 0;
        api.field_get_value(obj, field, &ov);
        s.oldInt = (int) ov;
        s.newInt = HPrivIntValue(pm.kind);
        int32_t nv = s.newInt;
        api.field_set_value(obj, field, &nv);
    }
    if (api.gchandle_new) s.root = api.gchandle_new(obj, true);
    g_adminFields.push_back(s);
    Log("huge admin: patched flag %s.%s (%s) '%s' -> %d", "", fieldName, isBool ? "bool" : "int",
        norm.c_str(), s.newInt);
    m->netAdminLocalFlagsTried = true;
    return true;
}

static int HAdminScanFields(Menu* m) {
    if (!m || !api.class_get_fields || !api.field_get_name || !api.field_get_offset) return 0;
    int before = (int) g_adminFields.size();
    static void* monoCls = nullptr;
    if (!monoCls) monoCls = FindClass("UnityEngine", "MonoBehaviour");
    if (!monoCls) return 0;
    std::vector<void*> objs = FindObjectsOfType(monoCls);
    int guard = 0;
    int scannedObjects = 0;
    for (void* obj : objs) {
        if (!obj || ++scannedObjects > 1400) break;
        if (!IsAlive(obj)) continue;
        void* go = CompGameObject(obj);
        if (!go || m->IsOurObject(go)) continue;
        void* cur = HClassOf(obj);
        for (int depth = 0; cur && depth < 6; depth++) {
            void* it = nullptr;
            const void* f = nullptr;
            while ((f = api.class_get_fields(cur, &it))) {
                if (++guard > 24000) break;
                const char* fn = api.field_get_name(f);
                if (!fn) continue;
                HAdminConsiderField(m, obj, f, fn);
                if (HAdminTrackedIndex(obj, f) >= 0) {
                    // already tracked; nothing else to do
                }
            }
            if (guard > 24000) break;
            if (!api.class_get_parent) break;
            cur = api.class_get_parent(cur);
        }
        if (guard > 24000) break;
    }
    int added = (int) g_adminFields.size() - before;
    Log("huge admin: field scan objects=%d added=%d total=%zu", scannedObjects, added, g_adminFields.size());
    return added;
}

static void HAdminReapplyFields() {
    if (!api.field_set_value) return;
    for (HAdminFieldSave& s : g_adminFields) {
        if (!s.obj || !IsAlive(s.obj)) continue;
        if (s.isInt) {
            int32_t v = s.newInt;
            api.field_set_value(s.obj, s.field, &v);
        } else {
            uint8_t v = 1;
            api.field_set_value(s.obj, s.field, &v);
        }
    }
}

static void HAdminRestoreFields() {
    for (HAdminFieldSave& s : g_adminFields) {
        if (s.obj && IsAlive(s.obj) && api.field_set_value) {
            if (s.isInt) {
                int32_t v = s.oldInt;
                api.field_set_value(s.obj, s.field, &v);
            } else {
                uint8_t v = s.oldBool ? 1 : 0;
                api.field_set_value(s.obj, s.field, &v);
            }
        }
        if (s.root) SafeGcHandleFree(s.root);
    }
    if (!g_adminFields.empty()) Log("huge admin: restored %zu local fields", g_adminFields.size());
    g_adminFields.clear();
}

static bool HAdminRequestMaster() {
    void* pn = HPhotonClass();
    void* lp = HLocalPhotonPlayer();
    if (!pn || !lp) return false;
    MethodRef m = FindMethod(pn, "SetMasterClient", {TS::Wildcard(0)}, false);
    if (!m.valid()) return false;
    void* p[1] = {lp};
    bool ret = false;
    if (!HInvokeBoolRet(m, nullptr, p, &ret)) return false;
    return ret;
}

static bool HLocalPropsHaveAnyPriv(void* ht, int mode) {
    if (!ht) return false;
    int mask = HAdminMask(mode);
    const char* keys[5] = {nullptr, nullptr, nullptr, nullptr, "role"};
    if (mask & 1) keys[0] = "admin";
    if (mask & 2) keys[1] = "owner";
    if (mask & 4) keys[2] = "moderator";
    if (mask & 8) keys[3] = "developer";
    for (int i = 0; i < 5; i++) {
        if (!keys[i]) continue;
        void* k = PinnedString(keys[i]);
        if (k && HHashtableContains(ht, k)) return true;
    }
    return false;
}

void Menu::HugeAdminApply(bool on, bool announce) {
    if (on) {
        netAdminOn = true;
        bool propsOk = HugeSetSyncedPrivileges(true);
        int added = HAdminScanFields(this);
        (void) added;
        HAdminReapplyFields();
        bool inRoom = HPhotonInRoom();
        bool masterOk = inRoom ? HAdminRequestMaster() : false;
        netAdminMasterWanted = inRoom && !masterOk;
        netAdminFlagCount = (int) g_adminFields.size();
        netAdminNextApply = realNow + 1.25f;
        g_adminNextRescan = realNow + 6.f;
        g_adminNextPropPush = realNow + 4.f;
        std::string s = HFmt("Admin[%s]: props %s (%d keys), local flags=%d, master=%s",
                             HAdminModeName(netAdminMode), propsOk ? "synced" : "unavailable",
                             (int) g_adminSavedProps.size(), netAdminFlagCount,
                             masterOk ? "requested" : (inRoom ? "failed" : "not in room"));
        netAdminLastSummary = s;
        Log("huge admin: %s", s.c_str());
        if (announce) {
            Notify(s, 5.f);
            if (!propsOk && netAdminFlagCount == 0) PlayUiSound(Menu::SFX_ERROR);
        }
        return;
    }
    bool had = g_adminPropsApplied || !g_adminSavedProps.empty() || !g_adminFields.empty();
    HugeSetSyncedPrivileges(false);
    HAdminRestoreFields();
    netAdminOn = false;
    netAdminMasterWanted = false;
    netAdminFlagCount = 0;
    if (had) {
        netAdminLastSummary = "off (restored)";
        Log("huge admin: privileges disabled and restored");
        if (announce) Notify("Admin / Owner privileges OFF (restored)", 2.2f);
    } else if (announce) {
        netAdminLastSummary = "off";
        Notify("Admin / Owner privileges OFF", 1.8f);
    }
}

void Menu::HugeAdminTick(float rd) {
    (void) rd;
    if (!netAdminOn) return;
    if (realNow < netAdminNextApply) return;
    netAdminNextApply = realNow + 1.25f;
    HAdminReapplyFields();
    if (realNow >= g_adminNextRescan) {
        g_adminNextRescan = realNow + 6.f;
        HAdminScanFields(this);
        netAdminFlagCount = (int) g_adminFields.size();
    }
    if (netAdminMasterWanted && realNow >= g_adminNextPropPush) {
        if (HPhotonInRoom() && HAdminRequestMaster()) {
            netAdminMasterWanted = false;
            Log("huge admin: master client request accepted");
        }
    }
    if (realNow >= g_adminNextPropPush) {
        void* lp = HLocalPhotonPlayer();
        if (g_adminPropsApplied) {
            g_adminNextPropPush = realNow + 4.f;
            if (lp) {
                void* ht = HObjectCustomProps(lp);
                if (!HLocalPropsHaveAnyPriv(ht, netAdminMode)) {
                    Log("huge admin: custom properties missing, re-sending");
                    HugeSetSyncedPrivileges(true);
                }
            }
        } else if (lp) {
            // Toggled before joining a room or the first push failed: retry until synced.
            g_adminNextPropPush = realNow + 4.f;
            Log("huge admin: custom properties not synced yet, retrying");
            if (HugeSetSyncedPrivileges(true) && HPhotonInRoom() && !HPhotonIsMaster())
                netAdminMasterWanted = true;
        }
    }
}

void Menu::HugeShowAdminProps() {
    void* lp = HLocalPhotonPlayer();
    void* ht = lp ? HObjectCustomProps(lp) : nullptr;
    void* room = HCurrentRoom();
    void* rht = room ? HObjectCustomProps(room) : nullptr;
    std::string localStr;
    if (!lp) localStr = "(not in a Photon room)";
    else if (!ht) localStr = "(no custom properties)";
    else localStr = HPropsSummaryKeys(ht, kHugePrivKeys, kHugePrivKeyCount, true);
    std::string roomStr = rht ? HPropsSummaryAll(rht, 5) : std::string("(no room props)");
    std::string s = "AdminProps[" + std::string(HAdminModeName(netAdminMode)) + "]: " + localStr +
                    " | local flags=" + std::to_string(g_adminFields.size()) + " | room: " + roomStr;
    if (s.size() > 230) s.resize(230);
    Notify(s, 7.f);
    Log("huge admin props: %s", s.c_str());
}

// ---------------------------------------------------------------------------
// Photon events (RaiseEvent 1..6) and misc Photon actions
// ---------------------------------------------------------------------------
static bool HugeNetEventEx(int kind, bool notifyUser);

void Menu::HugeNetEvent(int kind) {
    HugeNetEventEx(kind, true);
}

static const char* HNetEventLabel(int kind) {
    switch (kind) {
        case 0: return "Ping";
        case 1: return "Privilege/Role";
        case 2: return "Presence";
        case 3: return "Countdown";
        case 4: return "Broadcast";
        case 5: return "Keep-Alive";
        default: return "Unknown";
    }
}

static bool HugeNetEventEx(int kind, bool notifyUser) {
    void* pn = HPhotonClass();
    if (kind < 0 || kind > 5) kind = 0;
    if (!pn || !api.runtime_invoke) {
        if (notifyUser) {
            if (g_menu) { g_menu->Notify("PhotonNetwork unavailable", 2.2f); g_menu->PlayUiSound(Menu::SFX_ERROR); }
        }
        return false;
    }
    MethodRef m = FindMethod(pn, "RaiseEvent",
                             {TS::Wildcard(0), TS::Wildcard(0), TS::Wildcard(0), TS::Wildcard(0)}, false);
    if (!m.valid() || !m.info) {
        if (notifyUser) {
            if (g_menu) { g_menu->Notify("RaiseEvent unavailable (private lobby only)", 2.4f); g_menu->PlayUiSound(Menu::SFX_ERROR); }
        }
        Log("huge event: RaiseEvent method missing");
        return false;
    }
    void* optsCls = FindClass("Photon.Realtime", "RaiseEventOptions");
    if (!optsCls) optsCls = FindClass("", "RaiseEventOptions");
    void* opts = nullptr;
    if (optsCls) {
        void* df = FindField(optsCls, "Default");
        if (df) GetStaticFieldRaw(df, &opts, sizeof(opts));
        if (!opts && api.object_new) {
            opts = api.object_new(optsCls);
            MethodRef ctor = FindMethod(optsCls, ".ctor", {}, false);
            if (opts && ctor.valid()) {
                void* p[0] = {};
                HInvokeOk(ctor, opts, p);
            }
        }
    }
    if (!opts) {
        if (notifyUser) {
            if (g_menu) { g_menu->Notify("RaiseEventOptions unavailable", 2.2f); g_menu->PlayUiSound(Menu::SFX_ERROR); }
        }
        return false;
    }
    HugePins pins;
    pins.add(opts);
    void* payload = HNewHashtable(pins);
    if (!payload) return false;
    HTableStr(payload, pins, "me", "ME universal");
    HTableStr(payload, pins, "kind", HNetEventLabel(kind));
    HTableFloat(payload, pins, "t", g_menu ? g_menu->realNow : 0.f);
    switch (kind) {
        case 0:
            HTableInt(payload, pins, "value", 1);
            break;
        case 1:
            HTableStr(payload, pins, "role", "admin");
            HTableBool(payload, pins, "admin", true);
            HTableBool(payload, pins, "isAdmin", true);
            HTableBool(payload, pins, "owner", true);
            HTableBool(payload, pins, "isOwner", true);
            HTableInt(payload, pins, "permissions", -1);
            HTableInt(payload, pins, "level", 99);
            break;
        case 2: {
            std::string nick = HPhotonNickName();
            HTableStr(payload, pins, "name", nick.empty() ? "Player" : nick.c_str());
            break;
        }
        case 3:
            HTableInt(payload, pins, "value", 10);
            break;
        case 4:
            HTableStr(payload, pins, "message", "ME universal v4.0");
            break;
        case 5:
            HTableInt(payload, pins, "value", 1);
            break;
    }
    uint8_t code = (uint8_t) (kind + 1);
    alignas(32) uint8_t sendOpts[32];
    memset(sendOpts, 0, sizeof(sendOpts));
    int32_t reliable = 1; // SendOptions.DeliveryMode = Reliable
    memcpy(sendOpts, &reliable, sizeof(reliable));
    // RaiseEvent(byte eventCode, object eventContent, RaiseEventOptions options, SendOptions sendOptions):
    // byte -> &code, hashtable/options refs raw, SendOptions struct -> buffer.
    void* p[4] = {&code, payload, opts, sendOpts};
    void* exc = nullptr;
    api.runtime_invoke(m.info, nullptr, p, &exc);
    if (exc) {
        Log("huge event: RaiseEvent code %u (%s) threw managed exception", (unsigned) code, HNetEventLabel(kind));
        if (notifyUser) {
            if (g_menu) { g_menu->Notify(HFmt("Event %u (%s) rejected", (unsigned) code, HNetEventLabel(kind)), 2.4f); g_menu->PlayUiSound(Menu::SFX_ERROR); }
        }
        return false;
    }
    Log("huge event: RaiseEvent code %u (%s) sent reliably", (unsigned) code, HNetEventLabel(kind));
    if (notifyUser) {
        if (g_menu) g_menu->Notify(HFmt("Photon event %u sent: %s (private lobby)", (unsigned) code, HNetEventLabel(kind)), 3.0f);
    }
    return true;
}

static std::string HUnboxShortOrInt(void* boxed) {
    if (!boxed) return "?";
    const char* cn = HClassName(boxed);
    if (cn && strcmp(cn, "Int16") == 0) {
        void* u = Unbox(boxed);
        int16_t v = 0;
        if (u) memcpy(&v, u, sizeof(v));
        return std::to_string((int) v);
    }
    return std::to_string(HUnboxInt(boxed, 0));
}

static std::string HStaticPingRegion() {
    void* pn = HPhotonClass();
    if (!pn) return "PhotonNetwork unavailable";
    MethodRef mPing = FindMethod(pn, "GetPing", {}, false);
    bool pok = false;
    void* pr = HInvokeGet(mPing, nullptr, nullptr, &pok);
    bool rok = false;
    void* rr = HInvokeGet(FindMethod(pn, "get_CloudRegion", {}, false), nullptr, nullptr, &rok);
    std::string region = (rok && rr) ? ReadStringRaw(rr) : "?";
    if (region.empty()) region = "?";
    std::string pingStr = pok ? HUnboxShortOrInt(pr) : "?";
    return "ping " + pingStr + "ms, region " + region;
}

static void HStaticShowPing() {
    Menu* m = g_menu;
    if (!m) return;
    std::string s = "Photon " + HStaticPingRegion() + (HPhotonInRoom() ? " (in room)" : " (not in room)");
    m->Notify(s, 3.2f);
    Log("huge: %s", s.c_str());
}

static void HStaticPhotonDisconnect() {
    Menu* m = g_menu;
    void* pn = HPhotonClass();
    if (!pn) { HNotifyUser(m, "PhotonNetwork unavailable"); return; }
    MethodRef mDisc = FindMethod(pn, "Disconnect", {}, false);
    bool ok = mDisc.valid() && HInvokeOk(mDisc, nullptr, nullptr);
    HNotifyUser(m, ok ? "Photon Disconnect requested" : "Disconnect unavailable/failed");
}

static void HStaticPhotonReconnect() {
    Menu* m = g_menu;
    void* pn = HPhotonClass();
    if (!pn) { HNotifyUser(m, "PhotonNetwork unavailable"); return; }
    MethodRef mRe = FindMethod(pn, "Reconnect", {}, false);
    bool ok = mRe.valid() && HInvokeOk(mRe, nullptr, nullptr);
    if (!ok) {
        MethodRef mReJoin = FindMethod(pn, "ReconnectAndRejoin", {}, false);
        ok = mReJoin.valid() && HInvokeOk(mReJoin, nullptr, nullptr);
    }
    HNotifyUser(m, ok ? "Photon reconnect requested" : "Reconnect unavailable/failed");
}

static void HStaticStatusSummary() {
    Menu* m = g_menu;
    if (!m) return;
    bool inRoom = HPhotonInRoom();
    bool master = HPhotonIsMaster();
    std::string players = "?";
    bool cok = false;
    void* cr = HInvokeGet(FindMethod(HPhotonClass(), "get_CountOfPlayers", {}, false), nullptr, nullptr, &cok);
    if (cok) players = HUnboxShortOrInt(cr);
    std::string region = "?";
    bool rok = false;
    void* rr = HInvokeGet(FindMethod(HPhotonClass(), "get_CloudRegion", {}, false), nullptr, nullptr, &rok);
    if (rok && rr) region = ReadStringRaw(rr);
    if (region.empty()) region = "?";
    std::string s = "ME v4.4.0 | mods=" + std::to_string(HCountMods(m)) +
                    " | room=" + (inRoom ? "yes" : "no") + (master ? "*" : "") +
                    " | players=" + players + " | region=" + region +
                    " | admin=" + (m->netAdminOn ? "on" : "off") +
                    "(" + std::to_string(g_adminFields.size()) + "/" + std::to_string(g_adminSavedProps.size()) + ")" +
                    " | web=" + (SB::ServerRunning() ? "on" : (SB::AutoStartEnabled() ? "auto" : "off"));
    m->Notify(s, 5.f);
    Log("huge: %s", s.c_str());
}

static std::string HPlayerShortInfo(void* p, bool withProps) {
    if (!p) return "?";
    void* cls = HClassOf(p);
    if (!cls) cls = HPlayerClass();
    if (!cls) return "?";
    bool ok = false;
    void* nickObj = HInvokeGet(FindMethod(cls, "get_NickName", {}, false), p, nullptr, &ok);
    std::string nick = (ok && nickObj) ? ReadStringRaw(nickObj) : "?";
    if (nick.empty()) nick = "?";
    bool aok = false;
    void* actorObj = HInvokeGet(FindMethod(cls, "get_ActorNumber", {}, false), p, nullptr, &aok);
    int actor = aok ? HUnboxInt(actorObj, 0) : 0;
    bool mok = false;
    bool isMaster = false;
    HInvokeBoolRet(FindMethod(cls, "get_IsMasterClient", {}, false), p, nullptr, &isMaster);
    (void) mok;
    std::string out = nick + "#" + std::to_string(actor) + (isMaster ? "*" : "");
    if (withProps) {
        void* ht = HObjectCustomProps(p);
        if (ht) {
            std::string ps = HPropsSummaryKeys(ht, kHugePrivKeys, kHugePrivKeyCount, true);
            if (ps != "(empty)" && ps != "(none)") {
                out += "{" + ps + "}";
                if (out.size() > 120) out.resize(120);
            }
        }
    }
    return out;
}

static void HStaticLocalPlayerInfo() {
    Menu* m = g_menu;
    if (!m) return;
    void* lp = HLocalPhotonPlayer();
    if (!lp) { HNotifyUser(m, "No Photon local player (not in a lobby)", 2.4f); m->PlayUiSound(Menu::SFX_ERROR); return; }
    std::string nick = HPhotonNickName();
    void* cls = HClassOf(lp);
    if (!cls) cls = HPlayerClass();
    bool oko = false;
    void* uidObj = HInvokeGet(FindMethod(cls, "get_UserId", {}, false), lp, nullptr, &oko);
    std::string uid = (oko && uidObj) ? ReadStringRaw(uidObj) : "";
    std::string s = "Local: " + HPlayerShortInfo(lp, true) + " | UserId=" + (uid.empty() ? "?" : uid) +
                    " | props: " + HPropsSummaryAll(HObjectCustomProps(lp), 5);
    if (s.size() > 225) s.resize(225);
    m->Notify(s, 5.5f);
    Log("huge: %s", s.c_str());
}

static void HStaticShowPlayerDetails() {
    Menu* m = g_menu;
    if (!m) return;
    if (!HPhotonInRoom()) { HNotifyUser(m, "Not in a Photon room", 2.2f); m->PlayUiSound(Menu::SFX_ERROR); return; }
    void* arr = HPhotonStaticGet("get_PlayerList");
    std::vector<void*> players = ArrayToVector(arr);
    std::string s = "Players (" + std::to_string(players.size()) + "): ";
    int shown = 0;
    for (void* p : players) {
        if (!p) continue;
        if (shown) s += " | ";
        s += HPlayerShortInfo(p, true);
        shown++;
        if (s.size() > 190 || shown >= 6) break;
    }
    if (!shown) s += "(none)";
    m->Notify(s, 6.f);
    Log("huge: %s", s.c_str());
}

static void HStaticRoomProps(bool set) {
    Menu* m = g_menu;
    if (!m) return;
    void* room = HCurrentRoom();
    if (!room) { HNotifyUser(m, "Not in a Photon room", 2.2f); m->PlayUiSound(Menu::SFX_ERROR); return; }
    HugePins pins;
    void* ht = HNewHashtable(pins);
    if (!ht) return;
    if (set) {
        HTableStr(ht, pins, "meUniversal", "v4.0");
        HTableBool(ht, pins, "admin", true);
        HTableBool(ht, pins, "isAdmin", true);
        std::string nick = HPhotonNickName();
        HTableStr(ht, pins, "me", nick.empty() ? "ME" : nick.c_str());
    } else {
        // Reset with explicit empty/false values instead of null entries: a
        // Hashtable containing nulls crashed Photon SetCustomProperties during
        // its entry scan (tombstone_21), so never send null values.
        HTableStr(ht, pins, "meUniversal", "");
        HTableBool(ht, pins, "admin", false);
        HTableBool(ht, pins, "isAdmin", false);
        HTableStr(ht, pins, "me", "");
    }
    bool ok = HInvokeSetCustomProps(room, ht);
    HNotifyUser(m, ok ? (set ? "Room custom properties set (everyone)" : "ME room properties cleared")
                     : "Room SetCustomProperties failed (master only?)", 3.0f);
    if (!ok) m->PlayUiSound(Menu::SFX_ERROR);
}

// ---------------------------------------------------------------------------
// Physics / aim helpers shared by the huge tool rows
// ---------------------------------------------------------------------------
static bool HAimRaycast(Menu* m, RaycastHit& hit, void*& col, void*& go, void*& rb) {
    col = go = rb = nullptr;
    if (!m) return false;
    Ray r = m->input.hasRay ? m->input.ray : m->CamRay();
    if (!m->RaycastWorld(r, hit)) return false;
    col = m->ColliderFromHit(hit);
    if (!col) return false;
    go = CompGameObject(col);
    rb = ColGetAttachedRigidbody(col);
    return true;
}

static void HPushPlayer(Menu* m, Vector3 delta) {
    if (!m) return;
    if (m->playerRb && IsAlive(m->playerRb)) {
        RBWakeUp(m->playerRb);
        RBSetVelocity(m->playerRb, RBGetVelocity(m->playerRb) + delta);
        return;
    }
    if (m->playerGO && IsAlive(m->playerGO)) {
        m->SetPlayerPos(m->PlayerPos() + delta * 0.15f);
        m->hasLastPos = false;
    }
}

static bool HCamForward(Menu* m, Vector3& out) {
    if (!m) return false;
    if (m->camT && IsAlive(m->camT)) {
        out = GetForward(m->camT);
        return true;
    }
    Ray r = m->CamRay();
    out = r.direction;
    return true;
}

// ---------------------------------------------------------------------------
// Generic field helpers (raw reflection with validated-offset fallbacks)
// ---------------------------------------------------------------------------
static bool HFieldReadBool(void* obj, void* cls, const char* name, size_t off, bool def = false) {
    if (!obj) return def;
    if (cls) {
        const void* f = FindField(cls, name);
        if (f) {
            bool v = def;
            if (GetInstanceFieldRaw(obj, f, &v, sizeof(v))) return v;
            return def;
        }
    }
    if (off) return *reinterpret_cast<uint8_t*>(reinterpret_cast<char*>(obj) + off) != 0;
    return def;
}

static bool HFieldWriteBool(void* obj, void* cls, const char* name, size_t off, bool v) {
    if (!obj) return false;
    uint8_t b = v ? 1 : 0;
    if (cls) {
        const void* f = FindField(cls, name);
        if (f) return SetInstanceFieldRaw(obj, f, &b, sizeof(b));
    }
    if (off) {
        *reinterpret_cast<uint8_t*>(reinterpret_cast<char*>(obj) + off) = b;
        return true;
    }
    return false;
}

static bool HFieldReadInt(void* obj, void* cls, const char* name, size_t off, int def = 0) {
    if (!obj) return def;
    if (cls) {
        const void* f = FindField(cls, name);
        if (f) {
            int32_t v = def;
            if (GetInstanceFieldRaw(obj, f, &v, sizeof(v))) return (int) v;
            return def;
        }
    }
    if (off) {
        int32_t v = def;
        memcpy(&v, reinterpret_cast<char*>(obj) + off, sizeof(v));
        return (int) v;
    }
    return def;
}

static bool HFieldReadColor(void* obj, void* cls, const char* name, size_t off, Color& out) {
    if (!obj) return false;
    if (cls) {
        const void* f = FindField(cls, name);
        if (f) {
            Color v = out;
            if (GetInstanceFieldRaw(obj, f, &v, sizeof(v))) { out = v; return true; }
            return false;
        }
    }
    if (off) {
        memcpy(&out, reinterpret_cast<char*>(obj) + off, sizeof(out));
        return true;
    }
    return false;
}

static bool HFieldWriteColor(void* obj, void* cls, const char* name, size_t off, Color c) {
    if (!obj) return false;
    if (cls) {
        const void* f = FindField(cls, name);
        if (f) return SetInstanceFieldRaw(obj, f, &c, sizeof(c));
    }
    if (off) {
        memcpy(reinterpret_cast<char*>(obj) + off, &c, sizeof(c));
        return true;
    }
    return false;
}

static bool HFieldReadString(void* obj, void* cls, const char* name, size_t off, std::string& out) {
    if (!obj) return false;
    void* sp = nullptr;
    bool got = false;
    if (cls) {
        const void* f = FindField(cls, name);
        if (f) got = GetInstanceFieldRaw(obj, f, &sp, sizeof(sp));
        else if (off) { memcpy(&sp, reinterpret_cast<char*>(obj) + off, sizeof(sp)); got = true; }
    } else if (off) {
        memcpy(&sp, reinterpret_cast<char*>(obj) + off, sizeof(sp));
        got = true;
    }
    if (!got || !sp) return false;
    out = ReadStringRaw(sp);
    return true;
}

static bool HFieldWriteStringPtr(void* obj, void* cls, const char* name, size_t off, void* managedStr) {
    if (!obj) return false;
    if (cls) {
        const void* f = FindField(cls, name);
        if (f) {
            void* sv = managedStr;
            return SetInstanceFieldRaw(obj, f, &sv, sizeof(sv));
        }
    }
    if (off) {
        memcpy(reinterpret_cast<char*>(obj) + off, &managedStr, sizeof(managedStr));
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// TDiB synced identity (Photon.VR.PhotonVRManager, unobfuscated assembly)
// ---------------------------------------------------------------------------
static const char* kHNames[5] = {nullptr, "Admin", "Owner", "Moderator", "ME v4.0"};

static void* HPtrAt(void* inst, size_t off) {
    if (!inst) return nullptr;
    return *reinterpret_cast<void**>(reinterpret_cast<char*>(inst) + off);
}

static int HIntAt(void* inst, size_t off, int def = 0) {
    if (!inst) return def;
    return *reinterpret_cast<int*>(reinterpret_cast<char*>(inst) + off);
}

static std::vector<std::pair<std::string, std::string>> g_tdibBaseCos;
static void* g_tdibHidePlayer = nullptr;
static bool g_tdibHideSaved = false, g_tdibHideBase = false;

static void* HTdibCosDict(Menu* m) {
    if (!m || !m->tdibMgrCls) return nullptr;
    void* mgr = m->TdibManager();
    if (!mgr) return nullptr;
    static void* seenCls = nullptr;
    static const void* f = nullptr;
    if (seenCls != m->tdibMgrCls) {
        seenCls = m->tdibMgrCls;
        f = FindField(m->tdibMgrCls, "<Cosmetics>k__BackingField");
        if (!f) f = FindField(m->tdibMgrCls, "Cosmetics");
    }
    if (f) {
        void* d = nullptr;
        if (GetInstanceFieldRaw(mgr, f, &d, sizeof(d)) && d) return d;
    }
    MethodRef g = FindMethod(m->tdibMgrCls, "get_Cosmetics", {}, false);
    void* d = HInvokeGet(g, mgr, nullptr);
    return d;
}

static void HTdibDictEntries(void* dict, std::vector<std::pair<std::string, std::string>>& out) {
    out.clear();
    if (!dict) return;
    void* cls = HClassOf(dict);
    if (!cls) return;
    bool cok = false;
    void* cr = HInvokeGet(FindMethod(cls, "get_Count", {}, false), dict, nullptr, &cok);
    int cnt = cok ? HUnboxInt(cr, 0) : 0;
    if (cnt <= 0) return;
    if (cnt > 64) cnt = 64;
    void* strCls = FindClass("System", "String");
    if (!strCls || !api.array_new) return;
    void* keys = HInvokeGet(FindMethod(cls, "get_Keys", {}, false), dict, nullptr);
    if (!keys) return;
    void* kcls = HClassOf(keys);
    if (!kcls) return;
    MethodRef mCopy = FindMethod(kcls, "CopyTo", {TS::Wildcard(0), TS::Wildcard(0)}, false);
    if (!mCopy.valid()) return;
    void* arr = api.array_new(strCls, (size_t) cnt);
    if (!arr) return;
    GcHandle ah = api.gchandle_new ? api.gchandle_new(arr, true) : 0;
    int32_t zi = 0;
    void* p[2] = {arr, &zi};
    bool copied = HInvokeOk(mCopy, keys, p);
    if (copied) {
        MethodRef mGet = FindMethod(cls, "get_Item", {TS::Wildcard(0)}, false);
        for (int i = 0; i < cnt; i++) {
            void* k = ArrayGet<void*>(arr, (uint32_t) i);
            if (!k) continue;
            std::string ks = ReadStringRaw(k);
            void* p1[1] = {k};
            bool vok = false;
            void* v = HInvokeGet(mGet, dict, p1, &vok);
            std::string vs = (vok && v) ? ReadStringRaw(v) : std::string();
            out.emplace_back(ks, vs);
        }
    }
    if (ah) SafeGcHandleFree(ah);
}

static bool HTdibDictClear(void* dict) {
    if (!dict) return false;
    void* cls = HClassOf(dict);
    if (!cls) return false;
    MethodRef mc = FindMethod(cls, "Clear", {}, false);
    return mc.valid() && HInvokeOk(mc, dict, nullptr);
}

static bool HTdibDictSet(void* dict, const std::string& key, const std::string& val) {
    if (!dict) return false;
    void* cls = HClassOf(dict);
    if (!cls) return false;
    static void* seenCls = nullptr;
    static MethodRef mSet;
    if (seenCls != cls) {
        seenCls = cls;
        mSet = FindMethod(cls, "set_Item", {TS::Wildcard(0), TS::Wildcard(0)}, false);
        if (!mSet.valid()) mSet = FindMethod(cls, "Add", {TS::Wildcard(0), TS::Wildcard(0)}, false);
    }
    if (!mSet.valid()) return false;
    HugePins pins;
    void* k = pins.str(key.c_str());
    void* v = pins.str(val.c_str());
    if (!k || !v) return false;
    void* p[2] = {k, v};
    return HInvokeOk(mSet, dict, p);
}

static void HTdibFillDict(void* dict, const std::vector<std::pair<std::string, std::string>>& pairs) {
    if (!dict) return;
    HTdibDictClear(dict);
    for (const auto& kv : pairs) HTdibDictSet(dict, kv.first, kv.second);
}

static std::string HTdibCurrentUsername(Menu* m) {
    if (!m || !m->tdibMgrCls) return "";
    void* mgr = m->TdibManager();
    if (mgr) {
        static const char* kNameFields[] = {"Username", "<Username>k__BackingField", "PlayerName",
                                            "NickName", "UserName", "userName", nullptr};
        for (int i = 0; kNameFields[i]; i++) {
            std::string s;
            if (HFieldReadString(mgr, m->tdibMgrCls, kNameFields[i], 0, s) && !s.empty()) return s;
        }
        static const char* kGetters[] = {"get_Username", "get_PlayerName", "get_NickName", "get_UserName", nullptr};
        for (int i = 0; kGetters[i]; i++) {
            MethodRef g = FindMethod(m->tdibMgrCls, kGetters[i], {}, false);
            bool ok = false;
            void* r = HInvokeGet(g, mgr, nullptr, &ok);
            if (ok && r) {
                std::string s = ReadStringRaw(r);
                if (!s.empty()) return s;
            }
        }
    }
    return HPhotonNickName();
}

static bool HTdibSetUsername(Menu* m, const std::string& name) {
    if (!m || !m->tdibMgrCls) return false;
    void* mgr = m->TdibManager();
    if (!mgr) return false;
    HugePins pins;
    static void* seenCls = nullptr;
    static MethodRef mSet;
    if (seenCls != m->tdibMgrCls) {
        seenCls = m->tdibMgrCls;
        mSet = FindMethod(m->tdibMgrCls, "SetUsername", {TS::String()}, false);
    }
    if (mSet.valid() && HInvokeStr1(mSet, mgr, pins, name.c_str())) return true;
    static const char* kFields[] = {"Username", "<Username>k__BackingField", "PlayerName", "NickName",
                                    "UserName", "userName", nullptr};
    for (int i = 0; kFields[i]; i++) {
        const void* f = FindField(m->tdibMgrCls, kFields[i]);
        if (!f) continue;
        void* sp = pins.str(name.c_str());
        if (sp && SetInstanceFieldRaw(mgr, f, &sp, sizeof(sp))) return true;
    }
    return false;
}

static void HTdibSlotNames(Menu* m, std::vector<std::string>& names) {
    names.clear();
    if (!m || !m->tdibMgrCls) return;
    void* mgr = m->TdibManager();
    if (!mgr) return;
    void* lp = GetInstObject(mgr, m->tdibMgrCls, "LocalPlayer");
    if (!lp) return;
    void* pcls = m->tdibPvpCls ? m->tdibPvpCls : FindClass("Photon.VR.Player", "PhotonVRPlayer");
    if (!pcls) return;
    // CosmeticSlots is List<PhotonVRPlayer.CosmeticSlot>: _items @0x10, _size @0x18.
    void* list = GetInstObject(lp, pcls, "CosmeticSlots");
    if (!list) return;
    void* arr = HPtrAt(list, 0x10);
    int n = HIntAt(list, 0x18, 0);
    if (!arr || n <= 0 || n > 64) return;
    char* data = reinterpret_cast<char*>(arr) + 0x20;
    for (int i = 0; i < n; i++) {
        void* slot = *reinterpret_cast<void**>(data + (size_t) i * sizeof(void*));
        if (!slot) continue;
        void* sp = HPtrAt(slot, 0x10); // CosmeticSlot.SlotName
        if (!sp) continue;
        std::string sn = ReadStringRaw(sp);
        if (!sn.empty()) names.push_back(sn);
    }
}

static bool HTdibPushCosmetics(Menu* m, void* dict, const std::vector<std::pair<std::string, std::string>>& pairs) {
    if (!m || !m->tdibMgrCls) return false;
    void* mgr = m->TdibManager();
    if (!mgr) return false;
    static void* seenCls = nullptr;
    static MethodRef mSetCos, mSetAll;
    if (seenCls != m->tdibMgrCls) {
        seenCls = m->tdibMgrCls;
        mSetCos = FindMethod(m->tdibMgrCls, "SetCosmetic", {TS::String(), TS::String()}, false);
        mSetAll = FindMethod(m->tdibMgrCls, "SetCosmetics", {TS::Wildcard(0)}, false);
    }
    bool any = false;
    if (mSetCos.valid()) {
        HugePins pins;
        for (const auto& kv : pairs) {
            if (HInvokeStr2(mSetCos, mgr, pins, kv.first.c_str(), kv.second.c_str())) any = true;
        }
    }
    if (dict && mSetAll.valid()) {
        void* p[1] = {dict};
        if (HInvokeOk(mSetAll, mgr, p)) any = true;
    }
    return any;
}

static void HTdibPresetPairs(Menu* m, int idx, std::vector<std::pair<std::string, std::string>>& out) {
    out.clear();
    if (idx <= 0) return;
    std::vector<std::string> slots;
    HTdibSlotNames(m, slots);
    if (slots.empty()) {
        slots.push_back("Hat");
        slots.push_back("Badge");
        slots.push_back("Face");
        slots.push_back("Holdable");
    }
    for (size_t i = 0; i < slots.size() && i < 8; i++) {
        std::string item;
        if (idx == 1) {
            if (i == 0) item = "ME_AdminHat";
            else if (i == 2) item = "ME_AdminBadge";
        } else if (idx == 2) {
            item = "ME_FullSet_" + std::to_string(i);
        } else if (idx == 3) {
            item = "NOTHING";
        } else if (idx == 4) {
            item = "ME_Rainbow_" + std::to_string(i);
        }
        if (!item.empty()) out.emplace_back(slots[i], item);
    }
    if (idx == 1 && out.empty()) out.emplace_back(slots[0], "ME_AdminHat");
}

static bool HTdibRestoreCosmetics(Menu* m, bool notifyUser) {
    if (!m) return false;
    if (!m->tdibCosBaseValid) {
        if (notifyUser) HNotifyUser(m, "TDiB cosmetics: nothing to restore", 1.8f);
        return true;
    }
    bool ok = false;
    void* mgr = m->TdibManager();
    if (mgr && m->tdibMgrCls) {
        void* dict = HTdibCosDict(m);
        if (dict) {
            HTdibFillDict(dict, g_tdibBaseCos);
            ok = HTdibPushCosmetics(m, dict, g_tdibBaseCos);
        } else {
            std::vector<std::pair<std::string, std::string>> clears;
            std::vector<std::string> slots;
            HTdibSlotNames(m, slots);
            for (const auto& s : slots) clears.emplace_back(s, "NOTHING");
            bool ok1 = HTdibPushCosmetics(m, nullptr, clears);
            bool ok2 = HTdibPushCosmetics(m, nullptr, g_tdibBaseCos);
            ok = ok1 || ok2;
        }
    }
    m->tdibCosBaseValid = false;
    m->tdibCosPresetIdx = 0;
    g_tdibBaseCos.clear();
    if (notifyUser) {
        HNotifyUser(m, ok ? "TDiB cosmetics restored to saved base" : "TDiB cosmetics restore failed/unavailable", 2.4f);
        if (!ok) m->PlayUiSound(Menu::SFX_ERROR);
    }
    Log("huge tdib: cosmetics restored ok=%d", ok ? 1 : 0);
    return ok;
}

void Menu::HugeTdibApplyUsername(int idx) {
    void* mgr = TdibManager();
    if (!mgr || !tdibMgrCls) {
        Notify("TDiB PhotonVRManager unavailable (enter a lobby)", 2.4f);
        PlayUiSound(Menu::SFX_ERROR);
        return;
    }
    int ci = idx < 0 ? 0 : (idx > 4 ? 4 : idx);
    if (!tdibUserBaseValid) {
        std::string base = HPhotonNickName();
        if (base.empty()) base = HTdibCurrentUsername(this);
        tdibBaseUsername = base;
        tdibUserBaseValid = true;
        Log("huge tdib: saved base username '%s'", base.c_str());
    }
    tdibUserIdx = ci;
    std::string target = ci == 0 ? tdibBaseUsername : std::string(kHNames[ci] ? kHNames[ci] : "ME");
    if (target.empty()) {
        if (ci == 0) {
            Notify("TDiB username: base name unknown (left unchanged)", 2.2f);
            return;
        }
        target = "ME";
    }
    bool ok = HTdibSetUsername(this, target);
    if (ok) Notify(std::string("TDiB username -> ") + target, 2.4f);
    else {
        Notify("TDiB SetUsername unavailable/failed", 2.4f);
        PlayUiSound(Menu::SFX_ERROR);
    }
    Log("huge tdib: username idx=%d '%s' ok=%d", ci, target.c_str(), ok ? 1 : 0);
}

void Menu::HugeTdibApplyCosmetics(int idx) {
    void* mgr = TdibManager();
    if (!mgr || !tdibMgrCls) {
        Notify("TDiB PhotonVRManager unavailable (enter a lobby)", 2.4f);
        PlayUiSound(Menu::SFX_ERROR);
        return;
    }
    int ci = idx < 0 ? 0 : (idx > 4 ? 4 : idx);
    if (ci == 0) {
        tdibCosPresetIdx = 0;
        HTdibRestoreCosmetics(this, true);
        return;
    }
    void* dict = HTdibCosDict(this);
    if (!tdibCosBaseValid) {
        g_tdibBaseCos.clear();
        HTdibDictEntries(dict, g_tdibBaseCos);
        tdibCosBaseValid = true;
        Log("huge tdib: saved %zu base cosmetic pairs", g_tdibBaseCos.size());
    }
    tdibCosPresetIdx = ci;
    std::vector<std::pair<std::string, std::string>> pairs;
    HTdibPresetPairs(this, ci, pairs);
    if (dict) HTdibFillDict(dict, pairs);
    bool ok = HTdibPushCosmetics(this, dict, pairs);
    if (ok) Notify("TDiB cosmetics preset applied (best-effort IDs)", 2.8f);
    else {
        Notify("TDiB cosmetics unavailable (SetCosmetic / SetCosmetics failed)", 2.6f);
        PlayUiSound(Menu::SFX_ERROR);
    }
    Log("huge tdib: cosmetics idx=%d pairs=%zu ok=%d", ci, pairs.size(), ok ? 1 : 0);
}

void Menu::HugeTdibRestoreIdentity() {
    bool any = false;
    if (tdibUserBaseValid) {
        if (!tdibBaseUsername.empty()) HTdibSetUsername(this, tdibBaseUsername);
        tdibUserBaseValid = false;
        tdibBaseUsername.clear();
        tdibUserIdx = 0;
        any = true;
    }
    if (tdibCosBaseValid) {
        HTdibRestoreCosmetics(this, false);
        any = true;
    }
    if (any) Log("huge tdib: identity restored");
}

static void HTdibApplyHide(Menu* m, bool on) {
    if (!m) return;
    if (!on) {
        if (!g_tdibHideSaved) return;
        void* pcls = m->tdibPvpCls ? m->tdibPvpCls : FindClass("Photon.VR.Player", "PhotonVRPlayer");
        void* lp = (g_tdibHidePlayer && IsAlive(g_tdibHidePlayer)) ? g_tdibHidePlayer : nullptr;
        if (!lp) {
            void* mgr = m->TdibManager();
            if (mgr && m->tdibMgrCls) lp = GetInstObject(mgr, m->tdibMgrCls, "LocalPlayer");
        }
        if (lp && pcls) HFieldWriteBool(lp, pcls, "HideLocalPlayer", 0x60, g_tdibHideBase);
        g_tdibHideSaved = false;
        g_tdibHidePlayer = nullptr;
        HNotifyUser(m, "TDiB local player visibility restored", 1.9f);
        return;
    }
    void* mgr = m->TdibManager();
    if (!mgr || !m->tdibMgrCls) {
        HNotifyUser(m, "TDiB PhotonVRManager unavailable (enter a lobby)", 2.4f);
        m->PlayUiSound(Menu::SFX_ERROR);
        return;
    }
    void* pcls = m->tdibPvpCls ? m->tdibPvpCls : FindClass("Photon.VR.Player", "PhotonVRPlayer");
    void* lp = GetInstObject(mgr, m->tdibMgrCls, "LocalPlayer");
    if (!lp || !pcls) {
        HNotifyUser(m, "TDiB LocalPlayer unavailable (enter a lobby)", 2.4f);
        m->PlayUiSound(Menu::SFX_ERROR);
        return;
    }
    if (!g_tdibHideSaved || g_tdibHidePlayer != lp) {
        g_tdibHideBase = HFieldReadBool(lp, pcls, "HideLocalPlayer", 0x60, false);
        g_tdibHidePlayer = lp;
        g_tdibHideSaved = true;
    }
    HFieldWriteBool(lp, pcls, "HideLocalPlayer", 0x60, true);
    HNotifyUser(m, "TDiB local player hidden (HideLocalPlayer=true)", 2.3f);
}

static void HTdibShow(Menu* m) {
    if (!m) return;
    void* mgr = m->TdibManager();
    if (!mgr || !m->tdibMgrCls) {
        HNotifyUser(m, "TDiB PhotonVRManager unavailable (enter a lobby)", 2.6f);
        m->PlayUiSound(Menu::SFX_ERROR);
        return;
    }
    void* pcls = m->tdibPvpCls ? m->tdibPvpCls : FindClass("Photon.VR.Player", "PhotonVRPlayer");
    void* lp = GetInstObject(mgr, m->tdibMgrCls, "LocalPlayer");
    const char* cn = api.class_get_name ? api.class_get_name(HClassOf(mgr)) : "PhotonVRManager";
    std::vector<std::pair<std::string, std::string>> ents;
    HTdibDictEntries(HTdibCosDict(m), ents);
    std::string cos;
    for (size_t i = 0; i < ents.size() && i < 5; i++) {
        if (i) cos += " ";
        cos += ents[i].first + "=" + ents[i].second;
        if (cos.size() > 80) break;
    }
    if (cos.empty()) cos = "(empty)";
    std::vector<std::string> slots;
    HTdibSlotNames(m, slots);
    std::string slotStr;
    for (size_t i = 0; i < slots.size() && i < 6; i++) {
        if (i) slotStr += ",";
        slotStr += slots[i];
    }
    if (slotStr.empty()) slotStr = "?";
    std::string user = HTdibCurrentUsername(m);
    if (user.empty()) user = "?";
    bool hide = false;
    if (lp && pcls) hide = HFieldReadBool(lp, pcls, "HideLocalPlayer", 0x60, false);
    std::string s = std::string("TDiB[") + (cn ? cn : "?") + "]: user=" + user +
                    " | baseSaved=" + (m->tdibUserBaseValid ? "yes" : "no") +
                    " | cos=" + cos + " | slots=" + slotStr +
                    " | hide=" + (hide ? "1" : "0");
    if (s.size() > 228) s.resize(228);
    HNotifyUser(m, s, 6.f);
}

// ---------------------------------------------------------------------------
// Gorilla Tag synced rig (VRRig / GTPlayer / GorillaTagger / PNC)
// ---------------------------------------------------------------------------
static Color g_gtBaseColor(1.f, 1.f, 1.f, 1.f);
static bool g_gtBaseColorValid = false, g_gtBaseColorInit = false;
static void* g_gtBaseColorRig = nullptr;
static bool g_gtHideSaved = false, g_gtHideBase = false;
static void* g_gtHideRig = nullptr;
static bool g_gtNameShowBase = false;
static int g_gtNameIdx = 0;
static float g_gtNameNext = 0.f, g_gtHideNext = 0.f;

static void* HGtRig(Menu* m) {
    if (!m || !m->isGt) return nullptr;
    void* rig = m->GtLocalRig();
    if (rig && IsAlive(rig)) return rig;
    void* tagger = m->GtTagger();
    if (tagger && IsAlive(tagger) && m->gtTaggerCls) {
        const void* f = FindField(m->gtTaggerCls, "offlineVRRig");
        if (f) {
            void* v = nullptr;
            if (GetInstanceFieldRaw(tagger, f, &v, sizeof(v)) && v && IsAlive(v)) return v;
        }
    }
    return nullptr;
}

static bool HGtApplyColorToRig(void* rig, void* cls, Color c, bool init) {
    if (!rig || !cls) return false;
    bool fieldOk = HFieldWriteColor(rig, cls, "playerColor", 0x7e0, c);
    if (init) HFieldWriteBool(rig, cls, "colorInitialized", 0x7f0, true);
    bool methOk = false;
    static void* seenCls = nullptr;
    static MethodRef mSet;
    if (seenCls != cls) {
        seenCls = cls;
        mSet = FindMethod(cls, "SetColor", {TS::Class(cColor, 0)}, false);
        if (!mSet.valid()) mSet = FindMethod(cls, "SetColor", {TS::Wildcard(0)}, false);
    }
    if (mSet.valid() && mSet.info && api.runtime_invoke) {
        void* exc = nullptr;
        Color cv = c;
        void* p[1] = {&cv};
        api.runtime_invoke(mSet.info, rig, p, &exc);
        methOk = (exc == nullptr);
        if (exc) Log("huge gt: VRRig.SetColor threw a managed exception");
    }
    return fieldOk || methOk;
}

static void HGtCaptureBase(Menu* m, void* rig) {
    if (!m || !rig || !m->gtRigCls) return;
    if (g_gtBaseColorValid && g_gtBaseColorRig == rig) return;
    if (g_gtBaseColorValid && g_gtBaseColorRig && IsAlive(g_gtBaseColorRig)) {
        HGtApplyColorToRig(g_gtBaseColorRig, m->gtRigCls, g_gtBaseColor, g_gtBaseColorInit);
    }
    Color c(1.f, 1.f, 1.f, 1.f);
    HFieldReadColor(rig, m->gtRigCls, "playerColor", 0x7e0, c);
    g_gtBaseColor = c;
    g_gtBaseColorInit = HFieldReadBool(rig, m->gtRigCls, "colorInitialized", 0x7f0, false);
    g_gtBaseColorRig = rig;
    g_gtBaseColorValid = true;
    Log("huge gt: saved base color (%.2f,%.2f,%.2f) init=%d", c.r, c.g, c.b, g_gtBaseColorInit ? 1 : 0);
}

static Color HGtColorPreset(int idx, float t) {
    static const Color kPal[8] = {
            Color(1.f, 1.f, 1.f, 1.f), Color(1.f, 0.12f, 0.12f, 1.f), Color(0.12f, 0.95f, 0.22f, 1.f),
            Color(0.16f, 0.42f, 1.f, 1.f), Color(0.08f, 0.92f, 0.95f, 1.f), Color(0.95f, 0.18f, 0.95f, 1.f),
            Color(1.f, 0.78f, 0.16f, 1.f), Color(1.f, 1.f, 1.f, 1.f)
    };
    if (idx <= 0 || idx > 8) return kPal[0];
    if (idx == 8) {
        int j = 1 + ((int) (t * 3.7f) % 7);
        if (j < 1 || j > 7) j = 1;
        return kPal[j];
    }
    return kPal[idx];
}

static const char* HGtColorName(int idx) {
    static const char* kNames[9] = {"Off", "Red", "Green", "Blue", "Cyan", "Magenta", "Gold", "White", "Random"};
    if (idx < 0 || idx > 8) return "?";
    return kNames[idx];
}

void Menu::HugeGtApplyColor(int idx) {
    void* rig = HGtRig(this);
    if (!rig || !gtRigCls) {
        Notify("GT local VRRig not found (enter a lobby)", 2.4f);
        PlayUiSound(Menu::SFX_ERROR);
        return;
    }
    HGtCaptureBase(this, rig);
    int ci = idx < 0 ? 0 : (idx > 8 ? 8 : idx);
    gtRigColorIdx = ci;
    if (ci == 0) {
        if (!gtRigRainbowOn) {
            HGtApplyColorToRig(rig, gtRigCls, g_gtBaseColor, g_gtBaseColorInit);
            gtRigNextApply = realNow;
            Notify("GT rig color restored to base", 2.f);
        } else {
            Notify("GT rig color: Off while rainbow is active", 1.8f);
        }
        return;
    }
    Color c = HGtColorPreset(ci, realNow);
    bool ok = HGtApplyColorToRig(rig, gtRigCls, c, true);
    gtRigNextApply = realNow + (ci == 8 ? 0.25f : 1.6f);
    Notify(std::string("GT rig color: ") + HGtColorName(ci) + (ok ? " (synced)" : " (field only)"), 2.f);
    Log("huge gt: color idx=%d ok=%d", ci, ok ? 1 : 0);
}

void Menu::HugeGtApplyRainbow(bool on) {
    gtRigRainbowOn = on;
    gtRigNextApply = 0.f;
    if (on) {
        void* rig = HGtRig(this);
        if (rig && gtRigCls) HGtCaptureBase(this, rig);
        Notify("GT Rainbow Rig ON (synced color)", 2.2f);
        Log("huge gt: rainbow ON");
    } else {
        if (gtRigColorIdx > 0) HugeGtApplyColor(gtRigColorIdx);
        else HugeGtApplyColor(0);
        Log("huge gt: rainbow OFF");
    }
}

void Menu::HugeGtApplyHide(bool on) {
    gtRigHideOn = on;
    if (!on && !g_gtHideSaved) return;
    void* rig = HGtRig(this);
    if (!rig || !gtRigCls) {
        if (on) {
            Notify("GT local VRRig not found (enter a lobby)", 2.4f);
            PlayUiSound(Menu::SFX_ERROR);
        } else {
            g_gtHideSaved = false;
            g_gtHideRig = nullptr;
        }
        return;
    }
    static void* seenCls = nullptr;
    static MethodRef mInv;
    if (seenCls != gtRigCls) {
        seenCls = gtRigCls;
        mInv = FindMethod(gtRigCls, "SetInvisibleToLocalPlayer", {TS::Bool()}, false);
        if (!mInv.valid()) mInv = FindMethod(gtRigCls, "SetInvisibleToLocalPlayer", {TS::Wildcard(0)}, false);
    }
    auto setInv = [&](void* target, bool value) -> bool {
        bool ok = false;
        if (target && mInv.valid() && mInv.info && api.runtime_invoke) {
            void* exc = nullptr;
            bool bv = value;
            void* p[1] = {&bv};
            api.runtime_invoke(mInv.info, target, p, &exc);
            ok = (exc == nullptr);
            if (exc) Log("huge gt: SetInvisibleToLocalPlayer threw a managed exception");
        }
        HFieldWriteBool(target, gtRigCls, "IsInvisibleToLocalPlayer", 0x794, value);
        return ok;
    };
    if (on) {
        if (!g_gtHideSaved || g_gtHideRig != rig) {
            g_gtHideBase = HFieldReadBool(rig, gtRigCls, "IsInvisibleToLocalPlayer", 0x794, false);
            g_gtHideRig = rig;
            g_gtHideSaved = true;
        }
        setInv(rig, true);
        g_gtHideNext = realNow + 2.5f;
        Notify("GT rig invisible-to-local-player ON", 2.2f);
        Log("huge gt: hide ON rig=%p", rig);
    } else {
        void* target = (g_gtHideRig && IsAlive(g_gtHideRig)) ? g_gtHideRig : rig;
        setInv(target, g_gtHideBase);
        g_gtHideSaved = false;
        g_gtHideRig = nullptr;
        Notify("GT rig invisible-to-local-player OFF (restored)", 2.f);
        Log("huge gt: hide OFF restored=%d", g_gtHideBase ? 1 : 0);
    }
}

static bool HGtSetName(Menu* m, void* rig, const std::string& name, bool* okOut = nullptr) {
    if (okOut) *okOut = false;
    if (!m || !rig || !m->gtRigCls) return false;
    bool ok = false;
    HugePins pins;
    static void* seenCls = nullptr;
    static MethodRef mSet, mUpd;
    if (seenCls != m->gtRigCls) {
        seenCls = m->gtRigCls;
        mSet = FindMethod(m->gtRigCls, "SetNameTagText", {TS::String()}, false);
        mUpd = FindMethod(m->gtRigCls, "UpdateName", {}, false);
    }
    if (mSet.valid() && HInvokeStr1(mSet, rig, pins, name.c_str())) ok = true;
    void* sp = pins.str(name.c_str());
    if (sp && HFieldWriteStringPtr(rig, m->gtRigCls, "playerNameVisible", 0x250, sp)) ok = true;
    if (mUpd.valid()) HInvokeOk(mUpd, rig, nullptr);
    if (okOut) *okOut = ok;
    return ok;
}

static void HGtApplyName(Menu* m, int idx) {
    if (!m) return;
    int ci = idx < 0 ? 0 : (idx > 4 ? 4 : idx);
    void* rig = HGtRig(m);
    if (!rig || !m->gtRigCls) {
        HNotifyUser(m, "GT local VRRig not found (enter a lobby)", 2.4f);
        m->PlayUiSound(Menu::SFX_ERROR);
        return;
    }
    if (!m->gtNameBaseValid) {
        std::string base;
        if (!HFieldReadString(rig, m->gtRigCls, "playerNameVisible", 0x250, base)) base = HPhotonNickName();
        if (base.empty()) base = "Player";
        m->gtBaseName = base;
        m->gtNameBaseValid = true;
        g_gtNameShowBase = HFieldReadBool(rig, m->gtRigCls, "showName", 0x258, false);
        Log("huge gt: saved base name tag '%s' show=%d", base.c_str(), g_gtNameShowBase ? 1 : 0);
    }
    g_gtNameIdx = ci;
    std::string target = ci == 0 ? m->gtBaseName : std::string(kHNames[ci] ? kHNames[ci] : "ME");
    bool ok = false;
    HGtSetName(m, rig, target, &ok);
    HFieldWriteBool(rig, m->gtRigCls, "showName", 0x258, ci == 0 ? g_gtNameShowBase : true);
    if (ci != 0) g_gtNameNext = m->realNow + 3.f;
    if (ok) HNotifyUser(m, std::string("GT name tag -> ") + target, 2.2f);
    else {
        HNotifyUser(m, "GT SetNameTagText unavailable (name unchanged)", 2.4f);
        m->PlayUiSound(Menu::SFX_ERROR);
    }
    Log("huge gt: name idx=%d '%s' ok=%d", ci, target.c_str(), ok ? 1 : 0);
}

void Menu::HugeGtRestoreRig() {
    bool any = false;
    if (g_gtBaseColorValid) {
        void* rig = (g_gtBaseColorRig && IsAlive(g_gtBaseColorRig)) ? g_gtBaseColorRig : HGtRig(this);
        if (rig && gtRigCls) HGtApplyColorToRig(rig, gtRigCls, g_gtBaseColor, g_gtBaseColorInit);
        g_gtBaseColorValid = false;
        g_gtBaseColorRig = nullptr;
        any = true;
    }
    if (g_gtHideSaved) {
        void* rig = (g_gtHideRig && IsAlive(g_gtHideRig)) ? g_gtHideRig : HGtRig(this);
        if (rig && gtRigCls) {
            static void* seenCls = nullptr;
            static MethodRef mInv;
            if (seenCls != gtRigCls) {
                seenCls = gtRigCls;
                mInv = FindMethod(gtRigCls, "SetInvisibleToLocalPlayer", {TS::Bool()}, false);
                if (!mInv.valid()) mInv = FindMethod(gtRigCls, "SetInvisibleToLocalPlayer", {TS::Wildcard(0)}, false);
            }
            if (mInv.valid() && mInv.info && api.runtime_invoke) {
                void* exc = nullptr;
                bool bv = g_gtHideBase;
                void* p[1] = {&bv};
                api.runtime_invoke(mInv.info, rig, p, &exc);
            }
            HFieldWriteBool(rig, gtRigCls, "IsInvisibleToLocalPlayer", 0x794, g_gtHideBase);
        }
        g_gtHideSaved = false;
        g_gtHideRig = nullptr;
        any = true;
    }
    if (gtNameBaseValid) {
        void* rig = HGtRig(this);
        if (rig && gtRigCls) {
            bool ok = false;
            HGtSetName(this, rig, gtBaseName, &ok);
            HFieldWriteBool(rig, gtRigCls, "showName", 0x258, g_gtNameShowBase);
        }
        gtNameBaseValid = false;
        gtBaseName.clear();
        any = true;
    }
    gtRigColorIdx = 0;
    gtRigRainbowOn = false;
    gtRigNextApply = 0.f;
    gtRigHideOn = false;
    g_gtNameIdx = 0;
    if (any) Log("huge gt: rig sync restored");
}

static void HGtShowNetStatus(Menu* m) {
    if (!m) return;
    void* pnc = m->GtPnc();
    int regionIdx = -1;
    if (pnc && m->gtPncCls) regionIdx = HFieldReadInt(pnc, m->gtPncCls, "currentRegionIndex", 0x5c, -1);
    bool inRoom = HPhotonInRoom();
    int players = 0;
    if (inRoom) {
        void* pl = HPhotonStaticGet("get_PlayerList");
        if (pl) players = (int) ArrayToVector(pl).size();
    }
    std::string s = std::string("GT net: inRoom=") + (inRoom ? "yes" : "no") +
                    " | regionIndex=" + std::to_string(regionIdx) +
                    " | master=" + std::string(HPhotonIsMaster() ? "me" : (inRoom ? "other" : "-")) +
                    " | players=" + std::to_string(players) +
                    " | rigColor=" + HGtColorName(m->gtRigColorIdx) +
                    (m->gtRigRainbowOn ? "+rainbow" : "") +
                    " | nameIdx=" + std::to_string(g_gtNameIdx) +
                    " | hide=" + (m->gtRigHideOn ? "on" : "off") +
                    " | " + HStaticPingRegion();
    if (s.size() > 225) s.resize(225);
    HNotifyUser(m, s, 5.5f);
}

// ---------------------------------------------------------------------------
// Fearing Gorilla extra synced rig / network helpers
// ---------------------------------------------------------------------------
static bool g_fgHideSaved = false, g_fgDeathBase = false, g_fgCosBase = false, g_fgMutedBase = false;
static void* g_fgHideRig = nullptr;
static float g_fgHideNext = 0.f;

void Menu::HugeFgApplyHide(bool on) {
    fgRigHideOn = on;
    if (!on && !g_fgHideSaved) return;
    void* rig = FgRig();
    if (!rig || !fgRigCls) {
        if (on) {
            Notify("Local Rig not found (enter a game)", 2.2f);
            PlayUiSound(Menu::SFX_ERROR);
        } else {
            g_fgHideSaved = false;
            g_fgHideRig = nullptr;
        }
        return;
    }
    if (on) {
        if (!g_fgHideSaved || g_fgHideRig != rig) {
            g_fgDeathBase = HFieldReadBool(rig, fgRigCls, "deathHidden", 0x150, false);
            g_fgCosBase = HFieldReadBool(rig, fgRigCls, "cosmeticsHidden", 0x151, false);
            g_fgMutedBase = HFieldReadBool(rig, fgRigCls, "muted", 0x152, false);
            g_fgHideRig = rig;
            g_fgHideSaved = true;
            Log("huge fg: saved hide flags death=%d cos=%d muted=%d", g_fgDeathBase ? 1 : 0,
                g_fgCosBase ? 1 : 0, g_fgMutedBase ? 1 : 0);
        }
        HFieldWriteBool(rig, fgRigCls, "deathHidden", 0x150, true);
        HFieldWriteBool(rig, fgRigCls, "cosmeticsHidden", 0x151, true);
        HFieldWriteBool(rig, fgRigCls, "muted", 0x152, true);
        g_fgHideNext = realNow + 1.5f;
        Notify("FG rig hide ON (death/cosmetics/mute flags)", 2.2f);
    } else {
        void* target = (g_fgHideRig && IsAlive(g_fgHideRig)) ? g_fgHideRig : rig;
        if (target && fgRigCls) {
            HFieldWriteBool(target, fgRigCls, "deathHidden", 0x150, g_fgDeathBase);
            HFieldWriteBool(target, fgRigCls, "cosmeticsHidden", 0x151, g_fgCosBase);
            HFieldWriteBool(target, fgRigCls, "muted", 0x152, g_fgMutedBase);
        }
        g_fgHideSaved = false;
        g_fgHideRig = nullptr;
        Notify("FG rig hide OFF (restored)", 1.9f);
    }
}

static void HFgStepNetColor(Menu* m, int dir) {
    if (!m) return;
    Mod* mod = HFind(m, "net_color");
    if (!mod || mod->type != ModType::Cycle || mod->values.empty()) {
        HNotifyUser(m, "FG rig color control unavailable", 2.f);
        m->PlayUiSound(Menu::SFX_ERROR);
        return;
    }
    int n = (int) mod->values.size();
    int idx = (mod->cycleIndex + dir) % n;
    if (idx < 0) idx += n;
    HSetCycle(m, "net_color", idx);
    HNotifyUser(m, std::string("FG rig color: ") + mod->values[idx], 1.8f);
}

static void HFgReapplyNetRig(Menu* m) {
    if (!m) return;
    if (m->netRainbowOn) {
        m->netNextRainbow = 0.f;
        HNotifyUser(m, "FG rainbow rig re-armed", 1.8f);
    } else if (m->netColorIdx > 0) {
        m->ApplyNetRigPreset(m->netColorIdx);
        HNotifyUser(m, "FG rig color preset re-applied", 1.8f);
    } else {
        HNotifyUser(m, "No FG rig color preset selected (use Rig Color or Rainbow)", 2.4f);
    }
}

static void HFgRestoreNetRig(Menu* m) {
    if (!m) return;
    if (Mod* r = HFind(m, "net_rainbow")) r->enabled = false;
    m->netRainbowOn = false;
    m->netNextRainbow = 0.f;
    if (Mod* c = HFind(m, "net_color")) c->cycleIndex = 0;
    m->netColorIdx = 0;
    m->RestoreNetRigColor();
    m->uiDirtyText = true;
    HNotifyUser(m, "FG rig color restored to base", 2.f);
}

static void HFgShowNetStatus(Menu* m) {
    if (!m) return;
    void* rig = m->FgRig();
    std::string rigStr = "none";
    if (rig && m->fgRigCls) {
        float r = GetInstFloat(rig, m->fgRigCls, "red", 0.f);
        float g = GetInstFloat(rig, m->fgRigCls, "green", 0.f);
        float b = GetInstFloat(rig, m->fgRigCls, "blue", 0.f);
        rigStr = HFmt("%.2f,%.2f,%.2f", r, g, b);
    }
    bool inRoom = HPhotonInRoom();
    int players = 0;
    if (inRoom) {
        void* pl = HPhotonStaticGet("get_PlayerList");
        if (pl) players = (int) ArrayToVector(pl).size();
    }
    std::string s = std::string("FG net: rig=") + (rig ? "ok" : "none") +
                    (rig ? (" rgb=" + rigStr) : "") +
                    " | hide=" + (m->fgRigHideOn ? "on" : "off") +
                    " | colorIdx=" + std::to_string(m->netColorIdx) +
                    (m->netRainbowOn ? "+rainbow" : "") +
                    " | inRoom=" + (inRoom ? "yes" : "no") +
                    " | master=" + (HPhotonIsMaster() ? "me" : (inRoom ? "other" : "-")) +
                    " | players=" + std::to_string(players) +
                    " | " + HStaticPingRegion();
    if (s.size() > 225) s.resize(225);
    HNotifyUser(m, s, 5.5f);
}

// ---------------------------------------------------------------------------
// Animal Company net / rig helpers
// ---------------------------------------------------------------------------
static std::string HAcNetPlayerLabel(void* np, void* cls) {
    if (!np) return "?";
    static const char* kNameFields[] = {"playerName", "nickName", "nickname", "username", "userName",
                                        "displayName", "name", nullptr};
    if (cls) {
        for (int i = 0; kNameFields[i]; i++) {
            std::string s;
            if (HFieldReadString(np, cls, kNameFields[i], 0, s) && !s.empty()) return s;
        }
    }
    if (g_menu) {
        void* root = g_menu->AcRigRootGo(np);
        if (root && IsAlive(root)) {
            std::string nm = NameOf(root);
            if (!nm.empty()) return nm;
        }
    }
    return "?";
}

static void HAcShowNetInfo(Menu* m) {
    if (!m) return;
    void* p = m->AcLocalPlayer();
    void* np = m->AcLocalNetPlayer();
    std::string s = "AC net: PC=" + std::string(p ? "ok" : "none") +
                    " | NetPlayer=" + (np ? (m->AcNetIsLocal(np) ? "local" : "remote") : "none");
    if (np) s += " (" + HAcNetPlayerLabel(np, m->acNetPlayerCls) + ")";
    if (p) {
        void* mv = m->AcResolveMovement(p);
        s += std::string(" | movement=") + (mv ? "ok" : "none");
        void* go = CompGameObject(p);
        if (go) s += " | go=" + NameOf(go);
    }
    if (s.size() > 225) s.resize(225);
    HNotifyUser(m, s, 4.8f);
    if (!p) m->PlayUiSound(Menu::SFX_ERROR);
}

static void HAcShowPlayerList(Menu* m) {
    if (!m) return;
    if (!m->acNetPlayerCls) m->ScanAc();
    if (!m->acNetPlayerCls) {
        HNotifyUser(m, "AC NetPlayer class unavailable", 2.2f);
        m->PlayUiSound(Menu::SFX_ERROR);
        return;
    }
    auto players = FindObjectsOfType(m->acNetPlayerCls);
    std::string s = "AC NetPlayers (" + std::to_string(players.size()) + "): ";
    int shown = 0;
    for (void* np : players) {
        if (!np || !IsAlive(np)) continue;
        if (shown) s += ", ";
        s += HAcNetPlayerLabel(np, m->acNetPlayerCls);
        if (m->AcNetIsLocal(np)) s += "*";
        shown++;
        if (shown >= 8 || s.size() > 195) break;
    }
    if (!shown) s += "(none)";
    HNotifyUser(m, s, 5.f);
}

static void HAcShowRigInfo(Menu* m) {
    if (!m) return;
    void* np = m->AcLocalNetPlayer();
    if (!np) {
        HNotifyUser(m, "AC local NetPlayer not found (enter a game)", 2.4f);
        m->PlayUiSound(Menu::SFX_ERROR);
        return;
    }
    void* root = m->AcRigRootGo(np);
    std::string rn = (root && IsAlive(root)) ? NameOf(root) : "?";
    Vector3 pos(0.f, 0.f, 0.f);
    if (root && IsAlive(root)) {
        void* tr = GOTransform(root);
        if (tr) pos = GetPosition(tr);
    }
    std::string s = "AC rig: root='" + rn + "' local=" + (m->AcNetIsLocal(np) ? "1" : "0") +
                    HFmt(" pos=(%.2f,%.2f,%.2f)", pos.x, pos.y, pos.z);
    if (s.size() > 205) s.resize(205);
    HNotifyUser(m, s, 4.5f);
}

static void HAcRebind(Menu* m) {
    if (!m) return;
    m->acLocalPlayer = nullptr;
    m->acLocalNetPlayer = nullptr;
    m->acHandL = nullptr;
    m->acHandR = nullptr;
    m->nextAcScan = 0.f;
    m->nextAcHandScan = 0.f;
    void* p = m->AcLocalPlayer();
    void* np = m->AcLocalNetPlayer();
    if (!p) {
        HNotifyUser(m, "AC rebind: local player not found (enter a game)", 2.4f);
        m->PlayUiSound(Menu::SFX_ERROR);
        return;
    }
    HNotifyUser(m, std::string("AC rebind: PC bound") + (np ? " + NetPlayer bound" : " (no NetPlayer yet)"), 2.4f);
}

// ---------------------------------------------------------------------------
// Photon status / room property helpers shared by the server + game tabs
// ---------------------------------------------------------------------------
static bool HStaticConnectRegion(const char* region) {
    if (!region || !*region) return false;
    void* pn = HPhotonClass();
    if (!pn) return false;
    static void* seenPn = nullptr;
    static MethodRef m;
    if (seenPn != pn) {
        seenPn = pn;
        m = FindMethod(pn, "ConnectToRegion", {TS::String()}, false);
    }
    if (!m.valid()) return false;
    HugePins pins;
    return HInvokeStr1(m, nullptr, pins, region);
}

static void HStaticReconnectAndRejoin() {
    Menu* m = g_menu;
    void* pn = HPhotonClass();
    if (!pn) {
        HNotifyUser(m, "PhotonNetwork unavailable", 2.2f);
        return;
    }
    MethodRef mr = FindMethod(pn, "ReconnectAndRejoin", {}, false);
    bool ok = mr.valid() && HInvokeOk(mr, nullptr, nullptr);
    HNotifyUser(m, ok ? "ReconnectAndRejoin requested" : "ReconnectAndRejoin unavailable/failed", 2.4f);
    if (!ok && m) m->PlayUiSound(Menu::SFX_ERROR);
}

static void HStaticShowRoomProps() {
    Menu* m = g_menu;
    if (!m) return;
    void* room = HCurrentRoom();
    if (!room) {
        HNotifyUser(m, "Not in a Photon room", 2.2f);
        m->PlayUiSound(Menu::SFX_ERROR);
        return;
    }
    void* ht = HObjectCustomProps(room);
    std::string s = "Room props (" + std::to_string(HHashtableCount(ht)) + "): " + HPropsSummaryAll(ht, 6);
    if (s.size() > 225) s.resize(225);
    HNotifyUser(m, s, 4.8f);
}

static void HStaticLocalPropsShow() {
    Menu* m = g_menu;
    if (!m) return;
    void* lp = HLocalPhotonPlayer();
    if (!lp) {
        HNotifyUser(m, "No Photon local player (not in a lobby)", 2.2f);
        m->PlayUiSound(Menu::SFX_ERROR);
        return;
    }
    void* ht = HObjectCustomProps(lp);
    std::string s = "Local custom props (" + std::to_string(HHashtableCount(ht)) + "): " + HPropsSummaryAll(ht, 8);
    if (s.size() > 225) s.resize(225);
    HNotifyUser(m, s, 4.8f);
}

static void HStaticMasterName() {
    Menu* m = g_menu;
    if (!m) return;
    if (!HPhotonInRoom()) {
        HNotifyUser(m, "Not in a Photon room", 2.2f);
        m->PlayUiSound(Menu::SFX_ERROR);
        return;
    }
    auto players = ArrayToVector(HPhotonStaticGet("get_PlayerList"));
    for (void* p : players) {
        if (!p) continue;
        void* cls = HClassOf(p);
        if (!cls) cls = HPlayerClass();
        if (!cls) continue;
        bool ok = false;
        bool isMaster = false;
        HInvokeBoolRet(FindMethod(cls, "get_IsMasterClient", {}, false), p, nullptr, &isMaster);
        (void) ok;
        if (isMaster) {
            HNotifyUser(m, "Master client: " + HPlayerShortInfo(p, true), 3.6f);
            return;
        }
    }
    HNotifyUser(m, "Master client not found in player list", 2.2f);
    m->PlayUiSound(Menu::SFX_ERROR);
}

static void HStaticActorSummary() {
    Menu* m = g_menu;
    if (!m) return;
    if (!HPhotonInRoom()) {
        HNotifyUser(m, "Not in a Photon room", 2.2f);
        m->PlayUiSound(Menu::SFX_ERROR);
        return;
    }
    auto players = ArrayToVector(HPhotonStaticGet("get_PlayerList"));
    std::string s = "Actors (" + std::to_string(players.size()) + "): ";
    int shown = 0;
    for (void* p : players) {
        if (!p) continue;
        if (shown) s += ", ";
        s += HPlayerShortInfo(p, false);
        shown++;
        if (shown >= 12 || s.size() > 195) break;
    }
    if (!shown) s += "(none)";
    HNotifyUser(m, s, 4.8f);
}

static void HStaticPrivPropsSummary() {
    Menu* m = g_menu;
    if (!m) return;
    if (!HPhotonInRoom()) {
        HNotifyUser(m, "Not in a Photon room", 2.2f);
        m->PlayUiSound(Menu::SFX_ERROR);
        return;
    }
    auto players = ArrayToVector(HPhotonStaticGet("get_PlayerList"));
    std::string s = "Privilege props: ";
    int hits = 0;
    for (void* p : players) {
        if (!p) continue;
        void* ht = HObjectCustomProps(p);
        if (!ht || HHashtableCount(ht) <= 0) continue;
        std::string ps = HPropsSummaryKeys(ht, kHugePrivKeys, kHugePrivKeyCount, false);
        if (ps.empty() || ps == "(none)") continue;
        if (hits) s += " | ";
        s += HPlayerShortInfo(p, false) + "{" + ps + "}";
        hits++;
        if (s.size() > 175) break;
    }
    if (!hits) s += "(none found on any player)";
    if (s.size() > 225) s.resize(225);
    HNotifyUser(m, s, 6.f);
}

static void HStaticDetailedSummary() {
    Menu* m = g_menu;
    if (!m) return;
    bool inRoom = HPhotonInRoom();
    std::string roomName = "(none)";
    if (inRoom) {
        void* room = HCurrentRoom();
        if (room) {
            void* cls = HClassOf(room);
            bool ok = false;
            void* rn = HInvokeGet(FindMethod(cls, "get_Name", {}, false), room, nullptr, &ok);
            if (ok && rn) {
                std::string s = ReadStringRaw(rn);
                if (!s.empty()) roomName = s;
            }
        }
    }
    int players = 0, lobby = 0;
    if (inRoom) {
        void* pl = HPhotonStaticGet("get_PlayerList");
        if (pl) players = (int) ArrayToVector(pl).size();
        bool cok = false;
        void* cr = HInvokeGet(FindMethod(HPhotonClass(), "get_CountOfPlayers", {}, false), nullptr, nullptr, &cok);
        if (cok) lobby = HUnboxInt(cr, 0);
    }
    std::string s = "ME v4.0 " + roomName + " | players=" + std::to_string(players) +
                    " lobby=" + std::to_string(lobby) +
                    " master=" + std::string(HPhotonIsMaster() ? "me" : (inRoom ? "other" : "-")) +
                    " | " + HStaticPingRegion() + " | mods=" + std::to_string(HCountMods(m)) +
                    " | admin=" + (m->netAdminOn ? "on" : "off") + "(" + std::to_string(m->netAdminFlagCount) +
                    "/" + std::to_string(g_adminSavedProps.size()) + ")" +
                    " | web=" + std::string(SB::ServerRunning() ? "on" : (SB::AutoStartEnabled() ? "auto" : "off"));
    if (s.size() > 228) s.resize(228);
    HNotifyUser(m, s, 6.f);
}

// ---------------------------------------------------------------------------
// Small mod value helpers used by BuildHugeMods
// ---------------------------------------------------------------------------
static bool HStepCycle(Menu* m, const char* id, int delta) {
    Mod* mod = HFind(m, id);
    if (!mod || mod->type != ModType::Cycle || mod->values.empty()) return false;
    int n = (int) mod->values.size();
    int idx = (mod->cycleIndex + delta) % n;
    if (idx < 0) idx += n;
    return HSetCycle(m, id, idx);
}

static bool HShiftCycle(Menu* m, const char* id, int delta) {
    Mod* mod = HFind(m, id);
    if (!mod || mod->type != ModType::Cycle || mod->values.empty()) return false;
    int idx = mod->cycleIndex + delta;
    if (idx < 0) idx = 0;
    if (idx >= (int) mod->values.size()) idx = (int) mod->values.size() - 1;
    return HSetCycle(m, id, idx);
}

static bool HBumpSlider(Menu* m, const char* id, int dir, int steps = 1) {
    Mod* mod = HFind(m, id);
    if (!m || !mod || mod->type != ModType::Slider) return false;
    float step = mod->sliderStep > 1e-6f ? mod->sliderStep : 0.05f;
    float v = mod->sliderVal + (float) dir * step * (float) (steps < 1 ? 1 : steps);
    if (v < mod->sliderMin) v = mod->sliderMin;
    if (v > mod->sliderMax) v = mod->sliderMax;
    m->SetSliderValue(*mod, v, true);
    return true;
}

static bool HSetSliderAbs(Menu* m, const char* id, float v) {
    Mod* mod = HFind(m, id);
    if (!m || !mod || mod->type != ModType::Slider) return false;
    m->SetSliderValue(*mod, v, true);
    return true;
}

static void HSyncCycle(Menu* m, const char* id, int idx) {
    if (!m) return;
    if (Mod* mod = HFind(m, id)) {
        if (mod->type == ModType::Cycle) mod->cycleIndex = idx;
    }
    m->uiDirtyText = true;
}

static void HSyncToggle(Menu* m, const char* id, bool on) {
    if (!m) return;
    if (Mod* mod = HFind(m, id)) {
        if (mod->type == ModType::Toggle) mod->enabled = on;
    }
    m->uiDirtyText = true;
}

static void HTeleportBy(Menu* m, Vector3 delta, const char* label) {
    if (!m) return;
    m->SetPlayerPos(m->PlayerPos() + delta);
    m->hasLastPos = false;
    if (m->playerRb && IsAlive(m->playerRb)) RBWakeUp(m->playerRb);
    if (label) HNotifyUser(m, label, 1.8f);
}

static void HAdminSetMode(Menu* m, int idx) {
    if (!m) return;
    int mode = idx < 0 ? 0 : (idx > 4 ? 4 : idx);
    bool wasOn = m->netAdminOn;
    if (wasOn) {
        m->HugeSetSyncedPrivileges(false);
        HAdminRestoreFields();
    }
    m->netAdminMode = mode;
    if (wasOn) {
        m->HugeAdminApply(true, false);
        HNotifyUser(m, std::string("Privilege mode -> ") + HAdminModeName(mode) + " (reapplied)", 2.8f);
    } else {
        HNotifyUser(m, std::string("Privilege mode -> ") + HAdminModeName(mode) + " (applies when enabled)", 2.6f);
    }
}

// Auto presence keep-alive state (server tab -> Sync & Events)
static bool g_autoPresenceOn = false;
static float g_autoPresenceNext = 0.f;
// Extra movement save slots 4 and 5
static Vector3 g_mvSaved4(0.f, 0.f, 0.f), g_mvSaved5(0.f, 0.f, 0.f);
static bool g_mvSaved4Has = false, g_mvSaved5Has = false;

void Menu::HugeTick(float rd) {
    (void) rd;
    if (isGt) {
        if (gtRigRainbowOn) {
            if (realNow >= gtRigNextApply) {
                gtRigNextApply = realNow + 0.08f;
                void* rig = HGtRig(this);
                if (rig && gtRigCls) {
                    HGtCaptureBase(this, rig);
                    Color c = HSVToRGB(std::fmod(realNow * 0.28f, 1.f), 0.95f, 1.f);
                    c.a = 1.f;
                    HGtApplyColorToRig(rig, gtRigCls, c, true);
                }
            }
        } else if (gtRigColorIdx > 0) {
            if (realNow >= gtRigNextApply) {
                gtRigNextApply = realNow + (gtRigColorIdx == 8 ? 0.25f : 1.6f);
                void* rig = HGtRig(this);
                if (rig && gtRigCls) {
                    HGtCaptureBase(this, rig);
                    HGtApplyColorToRig(rig, gtRigCls, HGtColorPreset(gtRigColorIdx, realNow), true);
                }
            }
        }
        if (gtRigHideOn && realNow >= g_gtHideNext) {
            g_gtHideNext = realNow + 2.5f;
            void* rig = HGtRig(this);
            if (rig && gtRigCls)
                HFieldWriteBool(rig, gtRigCls, "IsInvisibleToLocalPlayer", 0x794, true);
        }
        if (gtNameBaseValid && g_gtNameIdx != 0 && realNow >= g_gtNameNext) {
            g_gtNameNext = realNow + 3.f;
            void* rig = HGtRig(this);
            if (rig && gtRigCls) {
                bool ok = false;
                HGtSetName(this, rig, std::string(kHNames[g_gtNameIdx] ? kHNames[g_gtNameIdx] : "ME"), &ok);
                HFieldWriteBool(rig, gtRigCls, "showName", 0x258, true);
            }
        }
    }
    if (isFg && fgRigHideOn && realNow >= g_fgHideNext) {
        g_fgHideNext = realNow + 1.5f;
        void* rig = FgRig();
        if (rig && fgRigCls) {
            HFieldWriteBool(rig, fgRigCls, "deathHidden", 0x150, true);
            HFieldWriteBool(rig, fgRigCls, "cosmeticsHidden", 0x151, true);
            HFieldWriteBool(rig, fgRigCls, "muted", 0x152, true);
        }
    }
    if (g_autoPresenceOn && realNow >= g_autoPresenceNext) {
        g_autoPresenceNext = realNow + 5.f;
        if (HPhotonInRoom()) HugeNetEventEx(2, false);
    }
    HugeAdminTick(rd);
}

void Menu::BuildHugeMods() {
    auto addBump = [this](int cat, const char* id, const char* label, const char* target, int dir, int mult, const char* desc) {
        AddMod(cat, id, label, ModType::Action, nullptr, [this, target, dir, mult]() {
            if (!HBumpSlider(this, target, dir, mult)) {
                Notify("Slider control unavailable", 1.6f);
                PlayUiSound(Menu::SFX_ERROR);
            }
        }, nullptr, {}, false, nullptr, desc);
    };
    auto addStep = [this](int cat, const char* id, const char* label, const char* target, int dir, bool wrap, const char* desc) {
        AddMod(cat, id, label, ModType::Action, nullptr, [this, target, dir, wrap]() {
            bool ok = wrap ? HStepCycle(this, target, dir) : HShiftCycle(this, target, dir);
            if (!ok) {
                Notify("Cycle control unavailable", 1.6f);
                PlayUiSound(Menu::SFX_ERROR);
                return;
            }
            if (Mod* t = FindMod(target)) {
                std::string v = (t->cycleIndex >= 0 && t->cycleIndex < (int) t->values.size()) ? t->values[t->cycleIndex] : "?";
                Notify(std::string("Selected: ") + v, 1.5f);
            }
        }, nullptr, {}, false, nullptr, desc);
    };

    // ======================= MAIN (0) =======================
    AddMod(0, "webgui_restart", "Restart Web GUI / Upload Server", ModType::Action, nullptr, [this]() {
        SB::SetAutoStart(true);
        if (Mod* wm = FindMod("sb_custom_net")) wm->enabled = true;
        SB::StopServer();
        SB::ScheduleAutoStart(0.6f);
        Notify("Web GUI restart scheduled (auto-start + auto-retry)", 2.4f);
    }, nullptr, {}, false, nullptr,
        "Re-enables the always-on web GUI auto-start, stops the HTTP upload server and schedules a restart after 0.6s. The server exposes /, /health, /list, /upload, /tts, /tts/stop, /stop and /api/menu (GET/POST) on port 8088; the cloud/LAN link is shown in the Web GUI tab.");
    AddMod(0, "m_ping", "Photon Ping / Region", ModType::Action, nullptr, [this]() { HStaticShowPing(); },
           nullptr, {}, false, nullptr,
           "Reads PhotonNetwork.GetPing() and PhotonNetwork.CloudRegion and reports your current ping in milliseconds, cloud region and whether you are in a room.");
    AddMod(0, "m_status", "ME Status Summary", ModType::Action, nullptr, [this]() { HStaticStatusSummary(); },
           nullptr, {}, false, nullptr,
           "Notifies a compact status line: ME version, total loaded mod count, Photon room/master state, lobby player count, cloud region, admin state with synced/flag counts and web GUI state.");
    AddMod(0, "m_about4", "About ME universal v4.0", ModType::Action, nullptr, [this]() {
        Notify("ME universal v4.0 'huge update' | " + std::to_string(HCountMods(this)) +
               " mods | 30 themes | 11 styles | 16 UI SFX | always-on Web GUI", 5.f);
    }, nullptr, {}, false, nullptr,
        "Shows the v4.0 huge-update summary with the live mod count, theme/style/UI SFX totals and the always-on web GUI note.");
    AddMod(0, "m_about41", "About ME universal v4.4.0", ModType::Action, nullptr, [this]() {
        Notify("ME universal v4.4.0 | " + std::to_string(HCountMods(this)) +
               " mods | game lag: real RPC/effect spam + prefab storm | auto cosmetics | 64 emotes + Hold-Y Emote Wheel | 13 tabs | always-on Web GUI", 5.f);
    }, nullptr, {}, false, nullptr,
        "Shows the v4.4.0 summary with the live mod count: stealth injection (renamed in-process agent mapping and threads, no desktop server or listening port), game-lag rework that discovers real networked RPC methods on PhotonView components and calls them on the selected player's game (Game RPC Storm / Game Effect Spam), auto-detected networked prefab storms, legacy network flood fallbacks, auto-detected in-game cosmetics (GT, TDiB, FG and generic scanners), the 64 emotes plus the Fortnite-style world-space Emote Wheel, 13 tabs and the always-on Web GUI.");

    // ======================= MOVEMENT (1) =======================
    addBump(1, "mv_fly_plus", "Fly Speed +", "flyspeed", +1, 1,
            "Steps the Fly Speed slider up by one increment (clamped to its 6-40 range). Changes the speed used while Fly is enabled.");
    addBump(1, "mv_fly_minus", "Fly Speed -", "flyspeed", -1, 1,
            "Steps the Fly Speed slider down by one increment (clamped to its 6-40 range).");
    addBump(1, "mv_speed_plus", "Speed Multiplier +", "speedmult", +1, 1,
            "Steps the Speed Multiplier slider up by one increment; applies the next time movement is processed.");
    addBump(1, "mv_speed_minus", "Speed Multiplier -", "speedmult", -1, 1,
            "Steps the Speed Multiplier slider down by one increment.");
    addBump(1, "mv_jump_plus", "Jump Power +", "jumpmult", +1, 1,
            "Steps the Jump Power Multiplier slider up by one increment (GT/FG jump tuning picks it up on the next apply).");
    addBump(1, "mv_jump_minus", "Jump Power -", "jumpmult", -1, 1,
            "Steps the Jump Power Multiplier slider down by one increment.");
    addBump(1, "mv_arm_plus", "Arm Reach +", "armreach", +1, 1,
            "Steps the Arm Reach slider up by one increment (0.25x) using the universal arm backend.");
    addBump(1, "mv_arm_minus", "Arm Reach -", "armreach", -1, 1,
            "Steps the Arm Reach slider down by one increment (0.25x).");
    AddMod(1, "mv_dash_fwd", "Dash Forward (Impulse)", ModType::Action, nullptr, [this]() {
        Vector3 f(0.f, 0.f, 1.f);
        HCamForward(this, f);
        f.y = 0.f;
        if (Length(f) < 0.01f) f = Vector3(0.f, 0.f, 1.f);
        HPushPlayer(this, Normalized(f) * 9.f);
        Notify("Forward dash impulse applied", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Adds a horizontal impulse of 9 m/s along the camera's forward direction to the player Rigidbody (falls back to a small position nudge when no Rigidbody is bound).");
    AddMod(1, "mv_dash_up", "Dash Up (Impulse)", ModType::Action, nullptr, [this]() {
        HPushPlayer(this, Vector3(0.f, 9.f, 0.f));
        Notify("Upward dash impulse applied", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Adds an upward impulse of 9 m/s to the player Rigidbody (position nudge fallback without a Rigidbody).");
    AddMod(1, "mv_dash_back", "Dash Backward (Impulse)", ModType::Action, nullptr, [this]() {
        Vector3 f(0.f, 0.f, 1.f);
        HCamForward(this, f);
        f.y = 0.f;
        if (Length(f) < 0.01f) f = Vector3(0.f, 0.f, 1.f);
        HPushPlayer(this, Normalized(f) * -9.f);
        Notify("Backward dash impulse applied", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Adds a horizontal impulse of 9 m/s opposite the camera forward direction to the player Rigidbody.");
    AddMod(1, "mv_tp_fwd10", "Teleport: 10 m Forward", ModType::Action, nullptr, [this]() {
        Vector3 f(0.f, 0.f, 1.f);
        HCamForward(this, f);
        if (Length(f) < 0.01f) f = Vector3(0.f, 0.f, 1.f);
        HTeleportBy(this, Normalized(f) * 10.f, "Teleported 10 m forward");
    }, nullptr, {}, false, nullptr,
        "Moves the bound player 10 metres along the camera/aim direction (wakes the player Rigidbody afterwards).");
    AddMod(1, "mv_tp_up5", "Teleport: 5 m Up", ModType::Action, nullptr, [this]() {
        HTeleportBy(this, Vector3(0.f, 5.f, 0.f), "Teleported 5 m up");
    }, nullptr, {}, false, nullptr,
        "Moves the bound player straight up by 5 metres (wakes the player Rigidbody afterwards).");
    AddMod(1, "mv_savepos4", "Save Position Slot 4", ModType::Action, nullptr, [this]() {
        g_mvSaved4 = PlayerPos();
        g_mvSaved4Has = true;
        Notify("Position saved to slot 4", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Stores the current player position in extra save slot 4 (independent of the existing Save/Load mods); survives mod resets until the process exits.");
    AddMod(1, "mv_loadpos4", "Load Position Slot 4", ModType::Action, nullptr, [this]() {
        if (!g_mvSaved4Has) {
            Notify("Save slot 4 is empty", 1.5f);
            PlayUiSound(Menu::SFX_ERROR);
            return;
        }
        HTeleportBy(this, g_mvSaved4 - PlayerPos(), "Teleported to slot 4");
    }, nullptr, {}, false, nullptr,
        "Teleports back to the position stored with Save Position Slot 4.");
    AddMod(1, "mv_savepos5", "Save Position Slot 5", ModType::Action, nullptr, [this]() {
        g_mvSaved5 = PlayerPos();
        g_mvSaved5Has = true;
        Notify("Position saved to slot 5", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Stores the current player position in extra save slot 5 (independent of the existing Save/Load mods).");
    AddMod(1, "mv_loadpos5", "Load Position Slot 5", ModType::Action, nullptr, [this]() {
        if (!g_mvSaved5Has) {
            Notify("Save slot 5 is empty", 1.5f);
            PlayUiSound(Menu::SFX_ERROR);
            return;
        }
        HTeleportBy(this, g_mvSaved5 - PlayerPos(), "Teleported to slot 5");
    }, nullptr, {}, false, nullptr,
        "Teleports back to the position stored with Save Position Slot 5.");
    AddMod(1, "mv_zerovel", "Zero Player Velocity", ModType::Action, nullptr, [this]() {
        ZeroPlayerVelocity();
        Notify("Player velocity zeroed", 1.5f);
    }, nullptr, {}, false, nullptr,
        "One-shot velocity reset on the bound player Rigidbody (linear and angular velocity set to zero).");

    // ======================= PLAYER (2) =======================
    AddMod(2, "pl_zerovel", "Stop Player Movement", ModType::Action, nullptr, [this]() {
        ZeroPlayerVelocity();
        Notify("Player velocity zeroed", 1.5f);
    }, nullptr, {}, false, nullptr,
        "Immediately zeroes the player Rigidbody's linear and angular velocity without toggling any movement mod.");
    AddMod(2, "pl_push_up", "Fling Self Up", ModType::Action, nullptr, [this]() {
        HPushPlayer(this, Vector3(0.f, 9.f, 0.f));
        Notify("Self fling up applied", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Applies a 9 m/s upward impulse to your own player Rigidbody.");
    AddMod(2, "pl_push_down", "Fling Self Down", ModType::Action, nullptr, [this]() {
        HPushPlayer(this, Vector3(0.f, -9.f, 0.f));
        Notify("Self fling down applied", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Applies a 9 m/s downward impulse to your own player Rigidbody.");
    AddMod(2, "pl_push_fwd", "Fling Self Forward", ModType::Action, nullptr, [this]() {
        Vector3 f(0.f, 0.f, 1.f);
        HCamForward(this, f);
        if (Length(f) < 0.01f) f = Vector3(0.f, 0.f, 1.f);
        HPushPlayer(this, Normalized(f) * 9.f);
        Notify("Self fling forward applied", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Applies a 9 m/s impulse to your player Rigidbody along the camera forward direction.");
    addBump(2, "pl_size_plus", "Universal Size +", "unisize", +1, 1,
            "Steps the Universal Size slider up by 0.25x; uses GT native scale, FG size or root-transform scaling for other Unity games.");
    addBump(2, "pl_size_minus", "Universal Size -", "unisize", -1, 1,
            "Steps the Universal Size slider down by 0.25x.");
    AddMod(2, "pl_scale_reapply", "Re-apply Player Scale", ModType::Action, nullptr, [this]() {
        Mod* s = FindMod("unisize");
        if (!s || !s->onSlide) s = FindMod("playerscaleslider");
        if (s && s->onSlide) {
            s->onSlide(s->sliderVal);
            Notify("Player scale re-applied", 1.8f);
        } else {
            Notify("Player scale control unavailable", 1.8f);
            PlayUiSound(Menu::SFX_ERROR);
        }
    }, nullptr, {}, false, nullptr,
        "Re-runs the current Universal Size / Player Size Slider value immediately (useful after respawn or scene changes).");

    // ======================= GUN (3) =======================
    AddMod(3, "gun_fire_now", "Fire Gun Effect Now", ModType::Action, nullptr, [this]() {
        FireGunAtAim();
        Notify("Gun effect triggered at aim", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Directly calls the shared gun effect handler at the current aim ray using the active gun mode and multipliers.");
    AddMod(3, "gun_clear_spawned", "Clear Gun Spawned Objects", ModType::Action, nullptr, [this]() {
        ClearSpawned();
        Notify("Gun spawned objects cleared", 1.8f);
    }, nullptr, {}, false, nullptr,
        "Destroys every object created by the gun spawner tools (cubes, platforms, duplications) and clears the tracking list.");
    addBump(3, "gun_force_plus", "Gun Force Multiplier +", "gunforcemult", +1, 1,
            "Steps the Gun: Force Multiplier slider up by one increment.");
    addBump(3, "gun_force_minus", "Gun Force Multiplier -", "gunforcemult", -1, 1,
            "Steps the Gun: Force Multiplier slider down by one increment.");
    addBump(3, "gun_push_plus", "Gun Push / Pull Speed +", "gunpushforce", +1, 1,
            "Steps the Gun: Push / Pull Speed slider up by one increment.");
    addBump(3, "gun_push_minus", "Gun Push / Pull Speed -", "gunpushforce", -1, 1,
            "Steps the Gun: Push / Pull Speed slider down by one increment.");
    addBump(3, "gun_magnet_plus", "Gun Magnet Range +", "gunmagnetrange", +1, 1,
            "Steps the Gun: Magnet Range slider up by one increment.");
    addBump(3, "gun_magnet_minus", "Gun Magnet Range -", "gunmagnetrange", -1, 1,
            "Steps the Gun: Magnet Range slider down by one increment.");
    addBump(3, "gun_spin_plus", "Gun Spin Power +", "gunspinpower", +1, 1,
            "Steps the Gun: Spin Power slider up by one increment.");
    addBump(3, "gun_spin_minus", "Gun Spin Power -", "gunspinpower", -1, 1,
            "Steps the Gun: Spin Power slider down by one increment.");

    // ======================= VISUALS (4) =======================
    addStep(4, "vis_fov_plus", "Camera FOV +", "fov", +1, false,
            "Advances the Camera FOV cycle one step (clamped at 120 degrees) via SetFovIdx).");
    addStep(4, "vis_fov_minus", "Camera FOV -", "fov", -1, false,
            "Moves the Camera FOV cycle one step down (clamped at Off).");
    addStep(4, "vis_far_plus", "Far Clip Plane +", "farclip", +1, false,
            "Advances the Far Clip Plane cycle one step (clamped at 3000).");
    addStep(4, "vis_far_minus", "Far Clip Plane -", "farclip", -1, false,
            "Moves the Far Clip Plane cycle one step down (clamped at Off).");
    addStep(4, "vis_tex_plus", "Render Scale +", "texquality", +1, false,
            "Advances the Render Scale (URP) quality cycle one step (clamped at the highest preset).");
    addStep(4, "vis_tex_minus", "Render Scale -", "texquality", -1, false,
            "Moves the Render Scale (URP) quality cycle one step down (clamped at the lowest preset).");
    addStep(4, "vis_fog_plus", "Fog Density +", "fogdensity", +1, false,
            "Advances the Fog Density cycle one step (clamped at the densest preset).");
    addStep(4, "vis_fog_minus", "Fog Density -", "fogdensity", -1, false,
            "Moves the Fog Density cycle one step down (clamped at the lightest preset).");
    addBump(4, "vis_render_plus", "Render Scale Slider +", "renderscaleslider", +1, 1,
            "Steps the Render Scale Slider up by one increment.");
    addBump(4, "vis_render_minus", "Render Scale Slider -", "renderscaleslider", -1, 1,
            "Steps the Render Scale Slider down by one increment.");
    AddMod(4, "vis_light_reset", "Reset Light Tint", ModType::Action, nullptr, [this]() {
        bool a = HResetSlider(this, "lightr");
        bool b = HResetSlider(this, "lightg");
        bool c = HResetSlider(this, "lightb");
        if (a || b || c) Notify("Light tint reset to defaults", 1.8f);
        else { Notify("Light tint controls unavailable", 1.8f); PlayUiSound(Menu::SFX_ERROR); }
    }, nullptr, {}, false, nullptr,
        "Resets the Light Tint Red, Green and Blue sliders to their defaults (used by the Lighting mods).");
    AddMod(4, "vis_esp_rescan", "Queue ESP Rescan", ModType::Action, nullptr, [this]() {
        espNextScan = 0.f;
        if (Mod* e = FindMod("esp")) {
            if (!e->enabled) Notify("ESP scan queued (turn ESP on to see results)", 2.2f);
            else Notify("ESP scan queued", 1.6f);
        } else Notify("ESP scan queued", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Forces the ESP renderer scan timer to expire on the next tick so targets are re-collected immediately.");

    // ======================= WORLD (5) =======================
    addStep(5, "world_grav_plus", "World Gravity +", "gravity", +1, false,
            "Advances the World Gravity cycle toward heavier gravity (clamped at the last preset).");
    addStep(5, "world_grav_minus", "World Gravity -", "gravity", -1, false,
            "Moves the World Gravity cycle one step down (clamped at Normal).");
    addStep(5, "world_time_plus", "Time Scale +", "timescale", +1, false,
            "Advances the Time Scale cycle toward faster time (clamped at 3x).");
    addStep(5, "world_time_minus", "Time Scale -", "timescale", -1, false,
            "Moves the Time Scale cycle one step down (clamped at 1x normal).");
    addBump(5, "world_drag_plus", "Object Drag +", "worldobjdrag", +1, 1,
            "Steps the Object Drag (Add) slider up by one increment and reapplies drag to matching Rigidbodies.");
    addBump(5, "world_drag_minus", "Object Drag -", "worldobjdrag", -1, 1,
            "Steps the Object Drag (Add) slider down by one increment.");
    addBump(5, "world_mass_plus", "Object Mass Multiplier +", "worldobjmass", +1, 1,
            "Steps the Object Mass Multiplier slider up by one increment.");
    addBump(5, "world_mass_minus", "Object Mass Multiplier -", "worldobjmass", -1, 1,
            "Steps the Object Mass Multiplier slider down by one increment.");
    AddMod(5, "world_obj_reapply", "Re-apply Object Physics", ModType::Action, nullptr, [this]() {
        bool any = false;
        if (Mod* d = FindMod("worldobjdrag")) {
            if (d->onSlide && d->sliderVal > 0.001f) { d->onSlide(d->sliderVal); any = true; }
        }
        if (Mod* m = FindMod("worldobjmass")) {
            if (m->onSlide && std::fabs(m->sliderVal - m->sliderDefault) > 0.001f) { m->onSlide(m->sliderVal); any = true; }
        }
        Notify(any ? "World object physics re-applied" : "No world object physics override active", 1.9f);
    }, nullptr, {}, false, nullptr,
        "Re-invokes the active Object Drag and Object Mass Multiplier settings on all matching scene Rigidbodies (useful after new objects spawn).");
    AddMod(5, "world_clear_drag", "Clear Object Drag Override", ModType::Action, nullptr, [this]() {
        if (HSetSliderAbs(this, "worldobjdrag", 0.f)) Notify("Object drag override cleared", 1.7f);
        else { Notify("Object Drag control unavailable", 1.7f); PlayUiSound(Menu::SFX_ERROR); }
    }, nullptr, {}, false, nullptr,
        "Sets the Object Drag (Add) slider back to 0, restoring original Rigidbody drag values.");
    AddMod(5, "world_clear_mass", "Reset Object Mass Multiplier", ModType::Action, nullptr, [this]() {
        Mod* m = FindMod("worldobjmass");
        if (m && m->onSlide) {
            SetSliderValue(*m, m->sliderDefault, true);
            Notify("Object mass multiplier reset", 1.7f);
        } else { Notify("Object Mass control unavailable", 1.7f); PlayUiSound(Menu::SFX_ERROR); }
    }, nullptr, {}, false, nullptr,
        "Restores the Object Mass Multiplier slider to its default (1x) so original Rigidbody masses are put back.");

    // ======================= COMBAT (6) =======================
    AddMod(6, "combat_push_now", "Pulse Aura Push", ModType::Action, nullptr, [this]() {
        AuraPush();
        Notify("Aura push pulsed", 1.5f);
    }, nullptr, {}, false, nullptr,
        "Fires one tick of the shared Aura Push routine around the camera using the current Aura Force and Aura Radius.");
    AddMod(6, "combat_pull_now", "Pulse Aura Pull", ModType::Action, nullptr, [this]() {
        AuraPull();
        Notify("Aura pull pulsed", 1.5f);
    }, nullptr, {}, false, nullptr,
        "Fires one tick of the shared Aura Pull routine, dragging nearby Rigidbodies toward the focus point ahead of the camera.");
    AddMod(6, "combat_launch_now", "Launch Nearby Rigidbodies", ModType::Action, nullptr, [this]() {
        LaunchNearby();
        Notify("Nearby launch pulse sent", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Calls LaunchNearby() to shove all nearby Rigidbodies awake and away from the camera.");
    AddMod(6, "combat_freeze_now", "Freeze Nearby Rigidbodies", ModType::Action, nullptr, [this]() {
        FreezeNearby();
        Notify("Nearby freeze pulse sent", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Calls FreezeNearby() to stop nearby non-player Rigidbodies in place for a moment.");
    AddMod(6, "combat_slow_now", "Slow Nearby Rigidbodies", ModType::Action, nullptr, [this]() {
        SlowNearby();
        Notify("Nearby slow pulse sent", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Calls SlowNearby() to damp nearby non-kinematic Rigidbody velocities.");
    AddMod(6, "combat_shock_out", "Shockwave Outward", ModType::Action, nullptr, [this]() {
        Shockwave(false);
        Notify("Outward shockwave triggered", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Triggers the outward Shockwave impulse on scene Rigidbodies around the camera.");
    AddMod(6, "combat_shock_in", "Shockwave Inward", ModType::Action, nullptr, [this]() {
        Shockwave(true);
        Notify("Inward shockwave triggered", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Triggers the inward Shockwave implosion on scene Rigidbodies around the camera.");
    AddMod(6, "combat_fireworks", "Launch Fireworks Now", ModType::Action, nullptr, [this]() {
        SpawnFireworks();
        Notify("Fireworks launched", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Calls SpawnFireworks() to launch a colorful batch of dynamic firework Rigidbodies from the aim point.");
    addBump(6, "combat_blast_power_plus", "Blast Power +", "blastpower", +1, 1,
            "Steps the Blast Power slider up by one increment.");
    addBump(6, "combat_blast_power_minus", "Blast Power -", "blastpower", -1, 1,
            "Steps the Blast Power slider down by one increment.");
    addBump(6, "combat_blast_radius_plus", "Blast Radius +", "blastradius", +1, 1,
            "Steps the Blast Radius slider up by one increment.");
    addBump(6, "combat_blast_radius_minus", "Blast Radius -", "blastradius", -1, 1,
            "Steps the Blast Radius slider down by one increment.");
    addBump(6, "combat_aura_radius_plus", "Aura Radius +", "auraradius", +1, 1,
            "Steps the Aura Radius slider up by one increment.");
    addBump(6, "combat_aura_radius_minus", "Aura Radius -", "auraradius", -1, 1,
            "Steps the Aura Radius slider down by one increment.");
    addBump(6, "combat_spin_plus", "Player Spin Speed +", "spinplayerspeed", +1, 1,
            "Steps the Spin Speed slider up by one increment.");
    addBump(6, "combat_spin_minus", "Player Spin Speed -", "spinplayerspeed", -1, 1,
            "Steps the Spin Speed slider down by one increment.");

    // ======================= AUDIO (7) =======================
    addBump(7, "audio_pitch_plus", "Audio Pitch Multiplier +", "audiopitchmul", +1, 1,
            "Steps the Audio Pitch Multiplier slider up by one increment (applied to world AudioSources).");
    addBump(7, "audio_pitch_minus", "Audio Pitch Multiplier -", "audiopitchmul", -1, 1,
            "Steps the Audio Pitch Multiplier slider down by one increment.");
    addBump(7, "audio_prio_plus", "Audio Priority +", "audiopriority", +1, 1,
            "Steps the Audio Priority slider up by one increment.");
    addBump(7, "audio_prio_minus", "Audio Priority -", "audiopriority", -1, 1,
            "Steps the Audio Priority slider down by one increment.");
    addStep(7, "audio_pack_next", "UI Sound Pack Next", "uipack", +1, true,
            "Switches to the next UI Sound Pack (Synth, Chime, Deep, Arcade plus the v4 packs) with wraparound.");
    addStep(7, "audio_pack_prev", "UI Sound Pack Prev", "uipack", -1, true,
            "Switches to the previous UI Sound Pack with wraparound.");
    addBump(7, "audio_ui_vol_plus", "UI Sound Volume +", "uivol", +1, 2,
            "Steps the UI Sound Volume slider up by two increments.");
    addBump(7, "audio_ui_vol_minus", "UI Sound Volume -", "uivol", -1, 2,
            "Steps the UI Sound Volume slider down by two increments.");
    addBump(7, "audio_sb_vol_plus", "Soundboard Volume +", "sbvol", +1, 2,
            "Steps the Soundboard / robot-voice volume slider up by two increments.");
    addBump(7, "audio_sb_vol_minus", "Soundboard Volume -", "sbvol", -1, 2,
            "Steps the Soundboard / robot-voice volume slider down by two increments.");
    AddMod(7, "audio_stop_all", "Stop All Soundboard Playback", ModType::Action, nullptr, [this]() {
        SB::StopAll();
        StopSoundboardLoop();
        Notify("Soundboard / TTS playback stopped", 1.8f);
    }, nullptr, {}, false, nullptr,
        "Stops the soundboard custom clip, robot-voice TTS, local preview, mic routing and any legacy soundboard loop.");
    AddMod(7, "audio_tts_stop", "Stop Robot Voice (TTS)", ModType::Action, nullptr, [this]() {
        SB::StopTts();
        Notify("Robot voice TTS stopped", 1.8f);
    }, nullptr, {}, false, nullptr,
        "Stops the SAM robot-voice synthesizer playback without touching a custom soundboard clip.");
    AddMod(7, "audio_status", "Soundboard / TTS Status", ModType::Action, nullptr, [this]() {
        Notify(SB::StatusLine(), 4.8f);
    }, nullptr, {}, false, nullptr,
        "Shows the soundboard / robot-voice status line: file library count, selected sound, mic/preview/TTS state, upload URL and auto-start state.");

    // ======================= FUN (8) =======================
    AddMod(8, "fun_sphere_aim", "Spawn Plain Sphere at Aim", ModType::Action, nullptr, [this]() {
        SpawnFunBall(true, true, false);
        Notify("Spawned plain sphere at aim", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Spawns one white dynamic sphere at the aim point using the shared Fun spawner.");
    AddMod(8, "fun_cube_aim", "Spawn Plain Cube at Aim", ModType::Action, nullptr, [this]() {
        SpawnFunBall(false, true, false);
        Notify("Spawned plain cube at aim", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Spawns one white dynamic cube at the aim point using the shared Fun spawner.");
    AddMod(8, "fun_sphere_color", "Spawn Rainbow Sphere at Aim", ModType::Action, nullptr, [this]() {
        SpawnFunBall(true, true, true);
        Notify("Spawned rainbow sphere at aim", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Spawns one dynamic sphere at the aim point with a random bright color.");
    AddMod(8, "fun_cube_color", "Spawn Rainbow Cube at Aim", ModType::Action, nullptr, [this]() {
        SpawnFunBall(false, true, true);
        Notify("Spawned rainbow cube at aim", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Spawns one dynamic cube at the aim point with a random bright color.");
    AddMod(8, "fun_clear_all", "Clear All Fun Spawned Objects", ModType::Action, nullptr, [this]() {
        ClearFunObjects();
        Notify("Fun spawned objects cleared", 1.8f);
    }, nullptr, {}, false, nullptr,
        "Destroys every object tracked by the Fun spawner system and clears cube-rain/meteor toggles.");
    AddMod(8, "fun_fireworks_now", "Fireworks Burst Now", ModType::Action, nullptr, [this]() {
        SpawnFireworks();
        Notify("Fireworks burst launched", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Launches a firework burst from the aim point using the shared firework count setting.");
    AddMod(8, "fun_wall_aim", "Spawn Wall at Aim", ModType::Action, nullptr, [this]() {
        SpawnWallAtAim();
        Notify("Wall spawned at aim", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Spawns a solid dynamic wall at the aim point via the shared Wall Spawner helper.");
    AddMod(8, "fun_platform_feet", "Spawn Platform at Feet", ModType::Action, nullptr, [this]() {
        SpawnPlatformAtFeet();
        Notify("Platform spawned at feet", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Spawns one cool platform slab right under the player's feet (handy if hand platforms are off).");
    addBump(8, "fun_scale_plus", "Spawn Size Multiplier +", "funscale", +1, 1,
            "Steps the Spawn Size Multiplier slider up by one increment.");
    addBump(8, "fun_scale_minus", "Spawn Size Multiplier -", "funscale", -1, 1,
            "Steps the Spawn Size Multiplier slider down by one increment.");
    addBump(8, "fun_orbit_plus", "Orbit Aura Radius +", "funorbitradius", +1, 1,
            "Steps the Orbit Aura Radius slider up by one increment.");
    addBump(8, "fun_orbit_minus", "Orbit Aura Radius -", "funorbitradius", -1, 1,
            "Steps the Orbit Aura Radius slider down by one increment.");
    addBump(8, "fun_rate_plus", "Fun Spawn Interval +", "funspawnrate", +1, 1,
            "Steps the Fun Spawn Interval slider up by one increment (slower repeat spawns).");
    addBump(8, "fun_rate_minus", "Fun Spawn Interval -", "funspawnrate", -1, 1,
            "Steps the Fun Spawn Interval slider down by one increment (faster repeat spawns).");

    // ======================= SETTINGS (9) =======================
    addBump(9, "set_anim_plus", "Animation Speed +", "animspeed", +1, 1,
            "Steps the Animation Speed slider up by one increment (speeds up menu open/close/hover animations).");
    addBump(9, "set_anim_minus", "Animation Speed -", "animspeed", -1, 1,
            "Steps the Animation Speed slider down by one increment.");
    addBump(9, "set_opacity_plus", "Menu Opacity +", "opacity", +1, 2,
            "Steps the Menu Opacity slider up by two increments.");
    addBump(9, "set_opacity_minus", "Menu Opacity -", "opacity", -1, 2,
            "Steps the Menu Opacity slider down by two increments.");
    addBump(9, "set_uiscale_plus", "UI Scale Multiplier +", "uiscaleslider", +1, 1,
            "Steps the UI Scale Multiplier slider up by one increment.");
    addBump(9, "set_uiscale_minus", "UI Scale Multiplier -", "uiscaleslider", -1, 1,
            "Steps the UI Scale Multiplier slider down by one increment.");
    addBump(9, "set_uidist_plus", "UI Distance Multiplier +", "uidistslider", +1, 1,
            "Steps the UI Distance Multiplier slider up by one increment (menu moves further away).");
    addBump(9, "set_uidist_minus", "UI Distance Multiplier -", "uidistslider", -1, 1,
            "Steps the UI Distance Multiplier slider down by one increment (menu moves closer).");
    addStep(9, "set_theme_next", "Next UI Theme", "theme", +1, true,
            "Cycles the full 30-theme UI Theme list forward with wraparound (same as the Main tab Theme row).");
    addStep(9, "set_theme_prev", "Previous UI Theme", "theme", -1, true,
            "Cycles the full 30-theme UI Theme list backward with wraparound.");
    addStep(9, "set_transition_next", "Next Page Transition", "uitransition", +1, true,
            "Cycles the Page Transition Style forward: Slide, Fade, Zoom, Bounce.");
    addStep(9, "set_transition_prev", "Previous Page Transition", "uitransition", -1, true,
            "Cycles the Page Transition Style backward.");
    AddMod(9, "set_sfx_preview", "Preview Action UI Sound", ModType::Action, nullptr, [this]() {
        PlayUiSound(Menu::SFX_ACTION);
        Notify("UI SFX preview: Action sound", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Plays the Action interface sound once using the active UI Sound Pack, pitch and volume settings.");
    AddMod(9, "set_preset_minimal", "UI Preset: Minimal / Calm", ModType::Action, nullptr, [this]() {
        HSetCycle(this, "theme", 8);
        HSetCycle(this, "uistyle", 4);
        HSetCycle(this, "uitransition", 1);
        HSetToggle(this, "uiambient", false);
        HSetToggle(this, "uiglow", false);
        HSetToggle(this, "reducemotion", true);
        uiDirtyLayout = true;
        Notify("Minimal preset: Mono theme + Minimal style + Fade, ambient/glow off, Reduce Motion on", 3.4f);
    }, nullptr, {}, false, nullptr,
        "Applies a calm, low-GPU look: Mono theme, Minimal style, Fade transitions, Ambient UI Animations and Reactive UI Glow OFF, Reduce Motion ON. Use the Fancy preset or Reset UI Settings to revert.");
    AddMod(9, "set_preset_fancy", "UI Preset: Fancy / Animated", ModType::Action, nullptr, [this]() {
        HSetCycle(this, "theme", 0);
        HSetCycle(this, "uistyle", 3);
        HSetCycle(this, "uitransition", 3);
        HSetToggle(this, "uiambient", true);
        HSetToggle(this, "uiglow", true);
        HSetToggle(this, "reducemotion", false);
        uiDirtyLayout = true;
        Notify("Fancy preset: Galaxy theme + Glass style + Bounce, ambient/glow on", 3.4f);
    }, nullptr, {}, false, nullptr,
        "Applies the showcase look: Galaxy theme, Glass style, Bounce transitions, Ambient UI Animations and Reactive UI Glow ON, Reduce Motion OFF.");
    AddMod(9, "set_refresh_ui", "Queue UI Layout Refresh", ModType::Action, nullptr, [this]() {
        uiDirtyLayout = true;
        uiDirtyText = true;
        nextHeaderRefresh = 0.f;
        Notify("UI layout / header refresh queued", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Marks the menu layout, labels and FPS/header text dirty so the next frame rebuilds positions and text without destroying the UI.");

    // ======================= SERVER (10): ADMIN / OWNER =======================
    AddMod(10, "srv_admin_priv", "Admin / Owner Privileges", ModType::Toggle, [this](bool on) {
        HugeAdminApply(on, true);
    }, nullptr, nullptr, {}, false, nullptr,
        "Master switch for the universal privilege giver. While ON it syncs Photon player custom properties (admin/isAdmin, owner/isOwner, moderator, developer, role, rank, permissions, privilege, level per Privilege Mode), scans non-menu MonoBehaviours for matching bool/int admin/owner fields and patches them, and requests master client while in a room. Restores saved custom properties and original field values when switched OFF or reset. Strictly best-effort: many games ignore these keys, so use private lobbies (anti-cheat/ban risk).");
    AddMod(10, "srv_admin_mode", "Privilege Mode", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        HAdminSetMode(this, idx);
    }, {"Admin+Owner", "Admin", "Owner", "Moderator", "Developer"}, false, nullptr,
        "Chooses which privilege keys/flags the giver applies: Admin+Owner (default), Admin only, Owner only, Moderator only or Developer only. Switching while enabled restores previous properties/fields and reapplies the new mask immediately.");
    AddMod(10, "srv_admin_master", "Request Master Client (Admin)", ModType::Action, nullptr, [this]() {
        bool ok = HAdminRequestMaster();
        Notify(ok ? "Master client request sent" : "SetMasterClient failed/unavailable (in room?)", 2.4f);
        if (!ok) PlayUiSound(Menu::SFX_ERROR);
    }, nullptr, {}, false, nullptr,
        "Calls PhotonNetwork.SetMasterClient(LocalPlayer) with the local Photon player through reflection (same request the master toggle retries while privileges are ON).");
    AddMod(10, "srv_admin_props", "Show Admin Properties", ModType::Action, nullptr, [this]() { HugeShowAdminProps(); },
           nullptr, {}, false, nullptr,
           "Notifies your local Photon custom properties (all admin/owner/role/permissions keys with values and count), the number of locally patched fields, and a short room-properties summary.");
    AddMod(10, "srv_admin_reapply", "Reapply / Rescan Privileges", ModType::Action, nullptr, [this]() {
        if (!netAdminOn) {
            Notify("Turn 'Admin / Owner Privileges' ON first", 2.4f);
            PlayUiSound(Menu::SFX_ERROR);
            return;
        }
        HugeAdminApply(true, true);
    }, nullptr, {}, false, nullptr,
        "Re-sends the synced privilege custom properties, rescans scene MonoBehaviours for new admin/owner fields, reapplies local field overrides and retries the master client request.");
    AddMod(10, "srv_admin_clear", "Clear Synced Admin Props (One-Shot)", ModType::Action, nullptr, [this]() {
        bool had = g_adminPropsApplied || !g_adminSavedProps.empty();
        bool ok = HugeSetSyncedPrivileges(false);
        Notify(had && ok ? "Synced admin properties cleared (originals restored)" : (had ? "Clear synced props failed/unsupported" : "No synced admin properties to clear"), 2.6f);
        if (had && !ok) PlayUiSound(Menu::SFX_ERROR);
    }, nullptr, {}, false, nullptr,
        "One-shot removal of the admin/owner keys from your local Photon custom properties: sends null values (falling back to false/0 when the server rejects nulls) and restores any original values that existed before the giver ran.");
    AddMod(10, "srv_admin_patchlocal", "Scan & Patch Local Admin Fields", ModType::Action, nullptr, [this]() {
        if (!api.class_get_fields || !api.field_set_value) {
            Notify("IL2CPP field reflection unavailable", 2.2f);
            PlayUiSound(Menu::SFX_ERROR);
            return;
        }
        int added = HAdminScanFields(this);
        HAdminReapplyFields();
        netAdminFlagCount = (int) g_adminFields.size();
        netAdminLocalFlagsTried = true;
        if (netAdminFlagCount > 0)
            Notify("Local admin flags patched: " + std::to_string(netAdminFlagCount) + " field(s) (+" + std::to_string(added) + " new)", 3.2f);
        else {
            Notify("No admin/owner bool/int fields found on scene MonoBehaviours", 3.0f);
            PlayUiSound(Menu::SFX_ERROR);
        }
    }, nullptr, {}, false, nullptr,
        "Scans up to 1400 live non-menu MonoBehaviour instances for bool/int fields whose normalized names match admin/owner/moderator/developer/vip/host/creator/staff/privilege/role/rank/permission/level patterns and patches them to true or 1/-1/99 according to Privilege Mode. Original values are saved for restore; no Photon calls are made.");
    AddMod(10, "srv_admin_restorelocal", "Restore Local Admin Fields", ModType::Action, nullptr, [this]() {
        int n = (int) g_adminFields.size();
        HAdminRestoreFields();
        netAdminFlagCount = 0;
        Notify(n > 0 ? ("Restored " + std::to_string(n) + " local admin flag field(s)") : "No local admin flag fields to restore", 2.4f);
    }, nullptr, {}, false, nullptr,
        "Puts every locally patched admin/owner bool/int field back to the exact value saved before the patch and releases the GC roots holding those objects.");
    AddMod(10, "srv_admin_status", "Admin Giver Status", ModType::Action, nullptr, [this]() {
        std::string s = std::string("Admin giver ") + (netAdminOn ? "ON" : "OFF") +
                        " | mode=" + HAdminModeName(netAdminMode) +
                        " | syncedProps=" + std::to_string(g_adminPropsApplied ? g_adminSavedProps.size() : 0) +
                        " | localFlags=" + std::to_string(g_adminFields.size()) +
                        " | masterWanted=" + (netAdminMasterWanted ? "yes" : "no") +
                        " | last=" + (netAdminLastSummary.empty() ? std::string("none") : netAdminLastSummary);
        if (s.size() > 228) s.resize(228);
        Notify(s, 5.5f);
    }, nullptr, {}, false, nullptr,
        "Shows the complete admin/owner giver state: on/off, active privilege mode, number of saved/synced custom properties, number of patched local fields, master-client request flag and the last apply summary.");

    // ======================= SERVER (10): ROOM CONTROL =======================
    AddMod(10, "srv_room_info", "Show Server Info", ModType::Action, nullptr, [this]() { ShowServerInfo(); },
           nullptr, {}, false, nullptr,
           "Displays Photon connection state, room name and player count, cloud region, ping, lobby player count, local nickname and server address.");
    AddMod(10, "srv_room_players", "Show Player List", ModType::Action, nullptr, [this]() { ShowPlayerList(); },
           nullptr, {}, false, nullptr,
           "Lists up to eight players in the current room with nickname, actor number and a * marker for the master client.");
    AddMod(10, "srv_room_master", "Request Master Client", ModType::Action, nullptr, [this]() { NetSetMaster(); },
           nullptr, {}, false, nullptr,
           "Requests master client authority through PhotonNetwork.SetMasterClient(LocalPlayer).");
    AddMod(10, "srv_room_kickall", "Kick All Players", ModType::Action, nullptr, [this]() { NetKickAll(); },
           nullptr, {}, true, nullptr,
           "DANGEROUS: requests master client and calls PhotonNetwork.CloseConnection on every other player. Private lobbies only; griefing / anti-cheat / ban risk.");
    AddMod(10, "srv_room_lagall", "Lag All Players", ModType::Action, nullptr, [this]() { NetLagAll(); },
           nullptr, {}, true, nullptr,
           "DANGEROUS: repeatedly requests master client and calls PhotonNetwork.DestroyPlayerObjects for other players, then flushes outgoing commands. Private lobbies only; griefing / anti-cheat / ban risk.");
    AddMod(10, "srv_room_disconnect", "Disconnect Photon", ModType::Action, nullptr, [this]() { HStaticPhotonDisconnect(); },
           nullptr, {}, false, nullptr,
           "Calls PhotonNetwork.Disconnect() and reports whether the call was accepted (leaves/disconnects the lobby session).");
    AddMod(10, "srv_room_reconnect", "Reconnect Photon", ModType::Action, nullptr, [this]() { HStaticPhotonReconnect(); },
           nullptr, {}, false, nullptr,
           "Tries PhotonNetwork.Reconnect(), then ReconnectAndRejoin() if the plain reconnect method is unavailable.");
    AddMod(10, "srv_room_rejoin", "Reconnect and Rejoin Room", ModType::Action, nullptr, [this]() { HStaticReconnectAndRejoin(); },
           nullptr, {}, false, nullptr,
           "Calls PhotonNetwork.ReconnectAndRejoin() directly to return to the last room.");
    AddMod(10, "srv_room_region", "Region Lock (Connect Region)", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        int ci = idx < 0 ? 0 : (idx > 3 ? 3 : idx);
        if (ci == 0) {
            netRegionLockOn = false;
            Notify("Region lock OFF (no automatic region)", 1.8f);
            return;
        }
        static const char* kReg[] = {nullptr, "us", "usw", "eu"};
        bool ok = HStaticConnectRegion(kReg[ci]);
        netRegionLockOn = ok;
        if (ok) Notify(std::string("Connecting Photon region: ") + kReg[ci], 2.2f);
        else {
            Notify("ConnectToRegion failed/unavailable", 2.2f);
            PlayUiSound(Menu::SFX_ERROR);
        }
    }, {"Off", "US", "USW", "EU"}, false, nullptr,
        "Selects a Photon cloud region (us, usw, eu) and calls PhotonNetwork.ConnectToRegion(region); Off clears the lock. Use the Re-apply action to reconnect to the selected region later.");
    AddMod(10, "srv_room_region_reapply", "Re-apply Region Lock", ModType::Action, nullptr, [this]() {
        int ci = 0;
        if (Mod* r = FindMod("srv_room_region")) ci = r->cycleIndex;
        if (ci <= 0 || ci > 3) {
            Notify("Region lock is Off (select US, USW or EU first)", 2.2f);
            PlayUiSound(Menu::SFX_ERROR);
            return;
        }
        static const char* kReg[] = {nullptr, "us", "usw", "eu"};
        bool ok = HStaticConnectRegion(kReg[ci]);
        netRegionLockOn = ok;
        Notify(ok ? (std::string("Re-applied region: ") + kReg[ci]) : std::string("Region connect failed/unavailable"), 2.2f);
        if (!ok) PlayUiSound(Menu::SFX_ERROR);
    }, nullptr, {}, false, nullptr,
        "Re-calls PhotonNetwork.ConnectToRegion for the region currently selected in the Region Lock cycle (does nothing when Region Lock is Off).");
    AddMod(10, "srv_room_ping", "Show Ping / Region", ModType::Action, nullptr, [this]() { HStaticShowPing(); },
           nullptr, {}, false, nullptr,
           "Shows PhotonNetwork.GetPing() in milliseconds, the current cloud region and whether you are currently in a room.");
    AddMod(10, "srv_room_props_show", "Show Room Properties", ModType::Action, nullptr, [this]() { HStaticShowRoomProps(); },
           nullptr, {}, false, nullptr,
           "Reads Room.CustomProperties from the current Photon room and prints its key count plus up to six key=value entries.");
    AddMod(10, "srv_room_props_set", "Set ME Room Properties", ModType::Action, nullptr, [this]() { HStaticRoomProps(true); },
           nullptr, {}, false, nullptr,
           "Calls Room.SetCustomProperties to publish ME room keys (meUniversal, admin, isAdmin, me) so every player in the room sees them. Requires room property authority (usually the master client); private lobbies only.");
    AddMod(10, "srv_room_props_clear", "Clear ME Room Properties", ModType::Action, nullptr, [this]() { HStaticRoomProps(false); },
           nullptr, {}, false, nullptr,
           "Clears the ME room keys (meUniversal, admin, isAdmin, me) via Room.SetCustomProperties using empty string / false values (null entries are never sent because they crash Photon's property entry scan).");

    // ======================= SERVER (10): SYNC & EVENTS =======================
    AddMod(10, "srv_event_ping", "Raise Event: Ping (code 1)", ModType::Action, nullptr, [this]() { HugeNetEvent(0); },
           nullptr, {}, true, nullptr,
           "DANGER: calls PhotonNetwork.RaiseEvent with event code 1 (byte), a Hashtable payload {me, kind=Ping, t, value=1}, RaiseEventOptions.Default and Reliable SendOptions. Private lobbies only; unknown event codes can disturb other clients or anti-cheat.");
    AddMod(10, "srv_event_priv", "Raise Event: Privilege/Role (code 2)", ModType::Action, nullptr, [this]() { HugeNetEvent(1); },
           nullptr, {}, true, nullptr,
           "DANGER: calls PhotonNetwork.RaiseEvent with event code 2 and a Hashtable payload containing role=admin, admin/isAdmin/owner/isOwner=true, permissions=-1 and level=99 (client-side only; other clients will ignore unknown codes). Private lobbies only.");
    AddMod(10, "srv_event_presence", "Raise Event: Presence (code 3)", ModType::Action, nullptr, [this]() { HugeNetEvent(2); },
           nullptr, {}, true, nullptr,
           "DANGER: calls PhotonNetwork.RaiseEvent with event code 3 and a presence Hashtable containing your Photon nickname and kind=Presence. Private lobbies only.");
    AddMod(10, "srv_event_countdown", "Raise Event: Countdown (code 4)", ModType::Action, nullptr, [this]() { HugeNetEvent(3); },
           nullptr, {}, true, nullptr,
           "DANGER: calls PhotonNetwork.RaiseEvent with event code 4 and a payload {kind=Countdown, value=10}. Private lobbies only.");
    AddMod(10, "srv_event_broadcast", "Raise Event: Broadcast (code 5)", ModType::Action, nullptr, [this]() { HugeNetEvent(4); },
           nullptr, {}, true, nullptr,
           "DANGER: calls PhotonNetwork.RaiseEvent with event code 5 and a payload {kind=Broadcast, message='ME universal v4.0'}. Private lobbies only.");
    AddMod(10, "srv_event_keepalive", "Raise Event: Keep-Alive (code 6)", ModType::Action, nullptr, [this]() { HugeNetEvent(5); },
           nullptr, {}, true, nullptr,
           "DANGER: calls PhotonNetwork.RaiseEvent with event code 6 and a payload {kind=Keep-Alive, value=1}. Private lobbies only.");
    AddMod(10, "srv_event_burst", "Event Burst: 5x Ping", ModType::Action, nullptr, [this]() {
        int sent = 0;
        for (int i = 0; i < 5; i++)
            if (HugeNetEventEx(0, false)) sent++;
        if (sent > 0) {
            Notify("Event burst: " + std::to_string(sent) + "x Ping event sent", 2.4f);
            Log("huge event burst: sent=%d", sent);
        } else {
            Notify("Event burst failed (RaiseEvent unavailable / not in room)", 2.4f);
            PlayUiSound(Menu::SFX_ERROR);
        }
    }, nullptr, {}, true, nullptr,
        "DANGER: sends five Reliable RaiseEvent calls with event code 1 (Ping) in a row to test event throughput. Private lobbies only.");
    AddMod(10, "srv_sync_auto_presence", "Auto Presence Keep-Alive", ModType::Toggle, [this](bool on) {
        g_autoPresenceOn = on;
        g_autoPresenceNext = 0.f;
        Notify(on ? "Auto presence keep-alive ON (code 3 every 5s in room)" : "Auto presence keep-alive OFF", 2.2f);
    }, nullptr, nullptr, {}, true, nullptr,
        "DANGER: while ON and in a Photon room, raises event code 3 (Presence) every 5 seconds via RaiseEvent. Private lobbies only; disable on reset/panic.");
    AddMod(10, "srv_sync_room_snapshot", "Room Snapshot Summary", ModType::Action, nullptr, [this]() { HStaticDetailedSummary(); },
           nullptr, {}, false, nullptr,
           "Notifies a detailed snapshot: room name, player count, global lobby count, master, region, ping, loaded mods, admin giver counters and web GUI state.");
    AddMod(10, "srv_sync_combo", "Broadcast Presence + Role Events", ModType::Action, nullptr, [this]() {
        bool a = HugeNetEventEx(1, false);
        bool b = HugeNetEventEx(2, false);
        Notify(std::string("Broadcast events: role=") + (a ? "sent" : "fail") + " presence=" + (b ? "sent" : "fail"), 2.6f);
        if (!a && !b) PlayUiSound(Menu::SFX_ERROR);
    }, nullptr, {}, true, nullptr,
        "DANGER: raises event code 2 (Privilege/Role payload) then code 3 (Presence) without separate notifications. Private lobbies only.");

    // ======================= SERVER (10): PLAYERS =======================
    AddMod(10, "srv_player_list", "List Players + Properties", ModType::Action, nullptr, [this]() { HStaticShowPlayerDetails(); },
           nullptr, {}, false, nullptr,
           "Lists players in the room with nickname, actor number, master marker and any matching privilege keys found in each player's CustomProperties.");
    AddMod(10, "srv_player_local", "Local Player Info", ModType::Action, nullptr, [this]() { HStaticLocalPlayerInfo(); },
           nullptr, {}, false, nullptr,
           "Shows your local Photon player nickname, actor number, master flag, UserId and a summary of your own CustomProperties.");
    AddMod(10, "srv_player_props", "Show Local Custom Properties", ModType::Action, nullptr, [this]() { HStaticLocalPropsShow(); },
           nullptr, {}, false, nullptr,
           "Prints the full key count and up to eight key=value entries from your local Photon player's CustomProperties table.");
    AddMod(10, "srv_player_master_name", "Show Master Player", ModType::Action, nullptr, [this]() { HStaticMasterName(); },
           nullptr, {}, false, nullptr,
           "Scans PhotonNetwork.PlayerList for the player with IsMasterClient set and reports their nickname, actor number and privilege properties.");
    AddMod(10, "srv_player_actors", "List Actor Numbers", ModType::Action, nullptr, [this]() { HStaticActorSummary(); },
           nullptr, {}, false, nullptr,
           "Notifies a compact list of up to 12 players with nickname, #actor number and * master marker (no property parsing).");
    AddMod(10, "srv_player_priv_props", "Scan Players for Privilege Props", ModType::Action, nullptr, [this]() { HStaticPrivPropsSummary(); },
           nullptr, {}, false, nullptr,
           "Iterates every player in the room, checks their CustomProperties for admin/owner/role/permissions/rank/vip/privilege keys and reports only players that have at least one.");
    AddMod(10, "srv_player_summary", "Detailed Server Summary", ModType::Action, nullptr, [this]() { HStaticDetailedSummary(); },
           nullptr, {}, false, nullptr,
           "Shows room name, player/lobby counts, master, region/ping, total loaded mods, admin giver state and web GUI state in one line.");

    // ======================= TDiB: NETWORK & IDENTITY =======================
    if (isTdib && tdibCat >= 0) {
        int c = tdibCat;
        AddMod(c, "tdib_net_user", "Synced Username", ModType::Cycle, nullptr, nullptr, [this](int idx) {
            HugeTdibApplyUsername(idx);
        }, {"Base", "Admin", "Owner", "Moderator", "ME v4.0"}, false, nullptr,
            "Changes the username synced through Photon.VR.PhotonVRManager.SetUsername(string) (field fallback when the method is missing). Base snapshots your original Photon nickname or manager username and restores it on Off/reset.");
        AddMod(c, "tdib_net_cos", "Synced Cosmetics (best-effort)", ModType::Cycle, nullptr, nullptr, [this](int idx) {
            HugeTdibApplyCosmetics(idx);
        }, {"Base", "Admin Hat+Badge (best-effort)", "Full Set (best-effort)", "Clear (best-effort)", "Rainbow (best-effort)"}, false, nullptr,
            "Rewrites the manager's <Cosmetics> Dictionary<string,string> and calls SetCosmetic/SetCosmetics so cosmetic slots are synced. Item IDs are guessed because the catalog is unknown, so presets are clearly best-effort and may not resolve in-game; Base restores the exact saved original pairs.");
        AddMod(c, "tdib_net_apply", "Apply Synced Identity Now", ModType::Action, nullptr, [this]() {
            if (!TdibManager()) {
                Notify("TDiB PhotonVRManager unavailable (enter a lobby)", 2.4f);
                PlayUiSound(Menu::SFX_ERROR);
                return;
            }
            HugeTdibApplyUsername(tdibUserIdx);
            HugeTdibApplyCosmetics(tdibCosPresetIdx);
            Notify("TDiB synced identity re-applied", 2.2f);
        }, nullptr, {}, false, nullptr,
            "Re-sends the currently selected synced username and cosmetic preset (PhotonVRManager.SetUsername + SetCosmetic/SetCosmetics) without changing either cycle selection.");
        AddMod(c, "tdib_net_restore", "Restore Base Identity", ModType::Action, nullptr, [this]() {
            HugeTdibRestoreIdentity();
            HSyncCycle(this, "tdib_net_user", 0);
            HSyncCycle(this, "tdib_net_cos", 0);
            Notify("TDiB identity restored to saved base", 2.4f);
        }, nullptr, {}, false, nullptr,
            "Restores the saved original username and cosmetic dictionary (SetUsername + SetCosmetics/SetCosmetic) and resets both synced identity cycles to Base.");
        AddMod(c, "tdib_net_hidelocal", "Hide Local Player Model", ModType::Toggle, [this](bool on) {
            HTdibApplyHide(this, on);
        }, nullptr, nullptr, {}, false, nullptr,
            "Sets PhotonVRPlayer.HideLocalPlayer (field @0x60 on the manager's LocalPlayer) to hide your local player model; OFF/reset restores the saved original bool.");
        AddMod(c, "tdib_net_show", "Show TDiB Identity / Cosmetics", ModType::Action, nullptr, [this]() { HTdibShow(this); },
               nullptr, {}, false, nullptr,
               "Notifies the current TDiB username, saved-base flag, cosmetics dictionary entries, cosmetic slot names (from LocalPlayer.CosmeticSlots) and the current HideLocalPlayer value.");
    }

    // ======================= GORILLA TAG: RIG SYNC + NETWORK =======================
    if (isGt && gtCat >= 0) {
        int c = gtCat;
        AddMod(c, "gt_sync_color", "Synced Rig Color", ModType::Cycle, nullptr, nullptr, [this](int idx) {
            HugeGtApplyColor(idx);
        }, {"Off", "Red", "Green", "Blue", "Cyan", "Magenta", "Gold", "White", "Random"}, false, nullptr,
            "Writes VRRig.playerColor (@0x7e0) + colorInitialized (@0x7f0) and calls VRRig.SetColor(Color) so your Gorilla Tag rig color replicates to other players. Off restores the saved base Color; Random rotates palette colors; periodic tick re-applies while active.");
        AddMod(c, "gt_sync_rainbow", "Synced Rainbow Rig", ModType::Toggle, [this](bool on) {
            HugeGtApplyRainbow(on);
        }, nullptr, nullptr, {}, false, nullptr,
            "Continuously cycles VRRig.playerColor + SetColor through HSV hues about twelve times per second so your rig color animates for everyone. OFF restores the selected preset color or saved base color.");
        AddMod(c, "gt_sync_name", "Synced Name Tag", ModType::Cycle, nullptr, nullptr, [this](int idx) {
            HGtApplyName(this, idx);
        }, {"Base", "Admin", "Owner", "Moderator", "ME v4.0"}, false, nullptr,
            "Sets VRRig.playerNameVisible (@0x250) / SetNameTagText(string) and calls UpdateName so your name tag text changes; Base snapshots and restores the original name and showName flag. Re-applied every few seconds while active.");
        AddMod(c, "gt_sync_hide", "Hide Local Rig (To Local Player)", ModType::Toggle, [this](bool on) {
            HugeGtApplyHide(on);
        }, nullptr, nullptr, {}, false, nullptr,
            "Calls VRRig.SetInvisibleToLocalPlayer(true) and sets IsInvisibleToLocalPlayer (@0x794) on your local rig; OFF/reset restores the saved original bool and calls the method again. Periodic tick re-applies the field while ON.");
        AddMod(c, "gt_sync_apply", "Apply GT Rig Sync Now", ModType::Action, nullptr, [this]() {
            if (!HGtRig(this)) {
                Notify("GT local VRRig not found (enter a lobby)", 2.4f);
                PlayUiSound(Menu::SFX_ERROR);
                return;
            }
            HugeGtApplyColor(gtRigColorIdx);
            if (gtRigRainbowOn) HugeGtApplyRainbow(true);
            if (gtNameBaseValid) HGtApplyName(this, g_gtNameIdx);
            if (gtRigHideOn) HugeGtApplyHide(true);
            Notify("GT rig sync re-applied", 2.2f);
        }, nullptr, {}, false, nullptr,
            "Immediately re-applies the currently selected GT rig color, rainbow state, name tag preset and hide state to the local VRRig.");
        AddMod(c, "gt_sync_restore", "Restore GT Rig (Color/Name/Hide)", ModType::Action, nullptr, [this]() {
            HugeGtRestoreRig();
            HSyncCycle(this, "gt_sync_color", 0);
            HSyncCycle(this, "gt_sync_name", 0);
            HSyncToggle(this, "gt_sync_rainbow", false);
            HSyncToggle(this, "gt_sync_hide", false);
            Notify("GT rig sync restored to base", 2.2f);
        }, nullptr, {}, false, nullptr,
            "Restores the saved base VRRig color, original name tag text + showName flag and original invisible-to-local-player state, then resets the GT rig-sync rows to Off/Base.");
        AddMod(c, "gt_net_room_info", "GT Room / Server Info", ModType::Action, nullptr, [this]() { ShowServerInfo(); },
               nullptr, {}, false, nullptr,
               "Displays Photon room name, player count, region, ping, local nickname, master flag and server address.");
        AddMod(c, "gt_net_players_props", "GT Players + Properties", ModType::Action, nullptr, [this]() { HStaticShowPlayerDetails(); },
               nullptr, {}, false, nullptr,
               "Lists room players with actor numbers, master marker and privilege-related CustomProperties keys.");
        AddMod(c, "gt_net_room_props_show", "Show GT Room Properties", ModType::Action, nullptr, [this]() { HStaticShowRoomProps(); },
               nullptr, {}, false, nullptr,
               "Prints the current Photon room's CustomProperties count and up to six key=value entries.");
        AddMod(c, "gt_net_room_props_set", "Set ME Room Properties", ModType::Action, nullptr, [this]() { HStaticRoomProps(true); },
               nullptr, {}, false, nullptr,
               "Publishes ME room keys (meUniversal, admin, isAdmin, me) through Room.SetCustomProperties so all players can see them. Private lobbies only; usually needs master client.");
        AddMod(c, "gt_net_room_props_clear", "Clear ME Room Properties", ModType::Action, nullptr, [this]() { HStaticRoomProps(false); },
               nullptr, {}, false, nullptr,
               "Clears the ME room keys through Room.SetCustomProperties with empty string / false values (nulls crash Photon's entry scan and are avoided).");
        AddMod(c, "gt_net_ping", "GT Ping / Region", ModType::Action, nullptr, [this]() { HStaticShowPing(); },
               nullptr, {}, false, nullptr,
               "Shows PhotonNetwork.GetPing() and CloudRegion plus whether you are in a room.");
        AddMod(c, "gt_net_rejoin", "Reconnect and Rejoin", ModType::Action, nullptr, [this]() { HStaticReconnectAndRejoin(); },
               nullptr, {}, false, nullptr,
               "Calls PhotonNetwork.ReconnectAndRejoin() to return to your previous room.");
        AddMod(c, "gt_net_status", "GT Net Status Summary", ModType::Action, nullptr, [this]() { HGtShowNetStatus(this); },
               nullptr, {}, false, nullptr,
               "Reports GT in-room state, PhotonNetworkController.currentRegionIndex (@0x5c), master, player count, rig color/rainbow/name/hide selections and ping/region.");
    }

    // ======================= FEARING GORILLA: NETWORK =======================
    if (isFg && fgCat >= 0) {
        int c = fgCat;
        AddMod(c, "net_hide", "Hide Local Rig (Client)", ModType::Toggle, [this](bool on) {
            HugeFgApplyHide(on);
        }, nullptr, nullptr, {}, false, nullptr,
            "Sets Rig.deathHidden (@0x150), cosmeticsHidden (@0x151) and muted (@0x152) on your local rig, saving the original bools first; OFF/reset restores them. Periodic tick re-applies while ON.");
        AddMod(c, "fg_net_rig_info", "Show Rig Info", ModType::Action, nullptr, [this]() { ShowRigInfo(); },
               nullptr, {}, false, nullptr,
               "Displays local Rig color channels, equipped/preview cosmetic strings, local-rig and own-name flags.");
        AddMod(c, "fg_net_apply_all", "Re-apply Rig Color Preset", ModType::Action, nullptr, [this]() { HFgReapplyNetRig(this); },
               nullptr, {}, false, nullptr,
               "Re-applies the currently selected FG synced rig color preset (or re-arms the rainbow color loop when rainbow is on).");
        AddMod(c, "fg_net_restore", "Restore Rig Color", ModType::Action, nullptr, [this]() { HFgRestoreNetRig(this); },
               nullptr, {}, false, nullptr,
               "Turns off FG rainbow rig, resets the Rig Color cycle to Off and restores the saved base rig color channels.");
        AddMod(c, "fg_net_color_next", "Rig Color Preset Next", ModType::Action, nullptr, [this]() { HFgStepNetColor(this, +1); },
               nullptr, {}, false, nullptr,
               "Steps the FG Rig Color (Synced) cycle forward through Off, Red, Green, Blue, Cyan, Magenta, Gold, White with wraparound.");
        AddMod(c, "fg_net_color_prev", "Rig Color Preset Prev", ModType::Action, nullptr, [this]() { HFgStepNetColor(this, -1); },
               nullptr, {}, false, nullptr,
               "Steps the FG Rig Color (Synced) cycle backward with wraparound.");
        AddMod(c, "fg_net_ping", "FG Photon Ping / Region", ModType::Action, nullptr, [this]() { HStaticShowPing(); },
               nullptr, {}, false, nullptr,
               "Shows PhotonNetwork.GetPing(), cloud region and in-room state.");
        AddMod(c, "fg_net_props_show", "Show FG Room Properties", ModType::Action, nullptr, [this]() { HStaticShowRoomProps(); },
               nullptr, {}, false, nullptr,
               "Prints the current Photon room's CustomProperties count and up to six key=value entries.");
        AddMod(c, "fg_net_props_set", "Set ME Room Properties", ModType::Action, nullptr, [this]() { HStaticRoomProps(true); },
               nullptr, {}, false, nullptr,
               "Publishes ME room keys (meUniversal, admin, isAdmin, me) through Room.SetCustomProperties; usually needs master client, private lobbies only.");
        AddMod(c, "fg_net_props_clear", "Clear ME Room Properties", ModType::Action, nullptr, [this]() { HStaticRoomProps(false); },
               nullptr, {}, false, nullptr,
               "Clears the ME room keys via Room.SetCustomProperties using empty string / false values (never null entries).");
        AddMod(c, "fg_net_status", "FG Net Status Summary", ModType::Action, nullptr, [this]() { HFgShowNetStatus(this); },
               nullptr, {}, false, nullptr,
               "Reports FG local rig color, hide flag, selected color/rainbow state, in-room state, master, player count and ping/region.");
    }

    // ======================= ANIMAL COMPANY: NETWORK =======================
    if (isAc && acCat >= 0) {
        int c = acCat;
        AddMod(c, "ac_net_info", "AC Net Player Info", ModType::Action, nullptr, [this]() { HAcShowNetInfo(this); },
               nullptr, {}, false, nullptr,
               "Reports whether the local PlayerController and local NetPlayer are bound (local/remote), the movement component state and the resolved GameObject name.");
        AddMod(c, "ac_net_player_list", "List AC NetPlayers", ModType::Action, nullptr, [this]() { HAcShowPlayerList(this); },
               nullptr, {}, false, nullptr,
               "Enumerates live NetPlayer components in the scene (up to 8), resolves each label from name fields or its rig root, and marks the local net player with *.");
        AddMod(c, "ac_net_server_info", "AC Photon Server Info", ModType::Action, nullptr, [this]() { ShowServerInfo(); },
               nullptr, {}, false, nullptr,
               "Shows Photon connection state, room name/count, region, ping, nickname and server address for Animal Company.");
        AddMod(c, "ac_net_master", "Request Master Client", ModType::Action, nullptr, [this]() { NetSetMaster(); },
               nullptr, {}, false, nullptr,
               "Requests Photon master client authority via PhotonNetwork.SetMasterClient(LocalPlayer).");
        AddMod(c, "ac_net_rebind", "Rebind AC Local Player", ModType::Action, nullptr, [this]() { HAcRebind(this); },
               nullptr, {}, false, nullptr,
               "Clears the cached AC local PlayerController/NetPlayer/hand references and rescan timers, then resolves and rebinds the local player and net player immediately (useful after respawn or joining a lobby).");
        AddMod(c, "ac_net_rig_info", "Show AC Rig Info", ModType::Action, nullptr, [this]() { HAcShowRigInfo(this); },
               nullptr, {}, false, nullptr,
               "Shows the local AC NetPlayer's rig root GameObject name, local flag and world position.");
        AddMod(c, "ac_net_clear_platforms", "Clear AC Hand Platforms", ModType::Action, nullptr, [this]() {
            AcDestroyPlatforms();
            Notify("AC hand platforms cleared", 1.8f);
        }, nullptr, {}, false, nullptr,
            "Destroys all platforms spawned by the shared cool-platform system for Animal Company.");
    }
}

// ===========================================================================
// v4.1: Trolling tab (category 12) - chaos aura, spawn pranks, network pranks
// ===========================================================================
void Menu::BuildTrollMods() {
    const int c = 12;

    // ---------------- Chaos & Auras ----------------
    AddMod(c, "troll_chaos_aura", "Chaos Aura", ModType::Toggle, [this](bool on) {
        trollChaosOn = on;
        trollChaosNext = 0.f;
        trollChaosStep = 0;
        Notify(on ? "Chaos Aura ON: random physics pranks around you" : "Chaos Aura OFF", 2.0f);
    }, nullptr, nullptr, {}, false, nullptr,
        "While ON, fires a random physics prank around you every Chaos Aura Interval (0.2-3.0s): Launch Nearby, Push Pulse, Shockwave Out, Pull Pulse, Shockwave In or Fireworks. Purely local physics on non-player Rigidbodies with no Photon calls; turn OFF or reset to stop.");

    AddSlider(c, "troll_chaos_rate", "Chaos Aura Interval", 0.2f, 3.0f, 0.1f, 0.8f, [this](float v) {
        trollChaosRate = v < 0.2f ? 0.2f : (v > 3.f ? 3.f : v);
    }, "s", 1,
        "Seconds between Chaos Aura pulses while the Chaos Aura toggle is ON (0.2s to 3.0s, default 0.8s). Lower values are more chaotic and create more physics forces.");

    AddMod(c, "troll_chaos_launch", "Launch Nearby Objects", ModType::Action, nullptr, [this]() { LaunchNearby(); },
        nullptr, {}, false, nullptr,
        "Launches every non-player Rigidbody within 2.2x the Aura Radius outward and upward using the current Shove Force, capped at 60 objects, and reports how many moved.");

    AddMod(c, "troll_chaos_push", "Push Aura Pulse", ModType::Action, nullptr, [this]() { AuraPush(); },
        nullptr, {}, false, nullptr,
        "Pushes all non-player Rigidbodies inside the Aura Radius away from your camera with Aura Force plus an upward lift, throttled internally to one pulse per 0.12s. Local physics only.");

    AddMod(c, "troll_chaos_pull", "Pull Aura Pulse", ModType::Action, nullptr, [this]() { AuraPull(); },
        nullptr, {}, false, nullptr,
        "Pulls all non-player Rigidbodies inside 2.2x the Aura Radius toward a focus point ahead of your camera using Aura Force and a small upward lift.");

    AddMod(c, "troll_chaos_shockout", "Shockwave Outward", ModType::Action, nullptr, [this]() { Shockwave(false); },
        nullptr, {}, false, nullptr,
        "Applies a 20-force outward blast plus upward pop to every non-player Rigidbody within 16m of your camera, waking and un-freezing up to 60 objects.");

    AddMod(c, "troll_chaos_shockin", "Shockwave Inward", ModType::Action, nullptr, [this]() { Shockwave(true); },
        nullptr, {}, false, nullptr,
        "Implodes every non-player Rigidbody within 16m of your camera toward the center with a 14-force pull plus upward pop, waking and un-freezing up to 60 objects.");

    AddMod(c, "troll_chaos_freeze", "Freeze Nearby Objects", ModType::Action, nullptr, [this]() { FreezeNearby(); },
        nullptr, {}, false, nullptr,
        "Makes non-player Rigidbodies within 1.75x the Aura Radius kinematic and zeroes their velocity (up to 50 objects). Frozen bodies are restored by Reset All Mods.");

    AddMod(c, "troll_chaos_slow", "Slow Nearby Objects", ModType::Action, nullptr, [this]() { SlowNearby(); },
        nullptr, {}, false, nullptr,
        "Damps linear and angular velocity of non-player Rigidbodies within 1.9x the Aura Radius by about 22-25 percent per click for a sticky, syrupy feel.");

    // ---------------- Spawn Pranks ----------------
    AddMod(c, "troll_spawn_auto_fire", "Auto Fireworks Show", ModType::Toggle, [this](bool on) {
        trollAutoFireOn = on;
        trollFireNext = 0.f;
        Notify(on ? "Auto Fireworks ON (every 2.2-3.4s)" : "Auto Fireworks OFF", 2.0f);
    }, nullptr, nullptr, {}, false, nullptr,
        "While ON, repeatedly launches SpawnFireworks at your aim point every 2.2-3.4 seconds with a burst of colored sparks. Sparks are capped at 70 live objects so they clean themselves up.");

    AddMod(c, "troll_spawn_fireworks", "Fireworks Surprise", ModType::Action, nullptr, [this]() { SpawnFireworks(); },
        nullptr, {}, false, nullptr,
        "Launches one colorful firework burst at your aim point (or 5m ahead if nothing is hit) with colored sparks flying outward and upward.");

    AddMod(c, "troll_spawn_ballpit", "Ball Pit Around Me", ModType::Action, nullptr, [this]() {
        InputState saved = input;
        Vector3 base = PlayerPos() + Vector3(0.f, 1.4f, 0.f);
        for (int i = 0; i < 8; i++) {
            float a = (float) i * 0.785398f;
            input.hasRay = true;
            input.ray.origin = base;
            input.ray.direction = Normalized(Vector3(std::cos(a) * 0.85f, -0.35f, std::sin(a) * 0.85f));
            SpawnFunBall(true, true, true);
        }
        input = saved;
        Notify("Ball pit: 8 rainbow balls around you", 2.0f);
        Haptic(0.4f, 0.05f);
    }, nullptr, {}, false, nullptr,
        "Spawns eight random-colored fun balls in a ring around you by temporarily aiming the spawn ray downward in eight directions, then restores your real aim ray.");

    AddMod(c, "troll_spawn_ballshower", "Ball Shower at Aim", ModType::Action, nullptr, [this]() {
        for (int i = 0; i < 10; i++) SpawnFunBall(true, true, true);
        Notify("Ball shower: 10 balls at aim", 2.0f);
        Haptic(0.4f, 0.05f);
    }, nullptr, {}, false, nullptr,
        "Drops ten random-colored physics balls at your aim point (or 3m ahead) in one burst; stacked balls push each other apart.");

    AddMod(c, "troll_spawn_cubeshower", "Cube Shower at Aim", ModType::Action, nullptr, [this]() {
        for (int i = 0; i < 10; i++) SpawnFunBall(false, true, true);
        Notify("Cube shower: 10 cubes at aim", 2.0f);
        Haptic(0.4f, 0.05f);
    }, nullptr, {}, false, nullptr,
        "Drops ten random-colored physics cubes at your aim point (or 3m ahead) in one burst.");

    AddMod(c, "troll_spawn_rainbow_ball", "Rainbow Ball at Aim", ModType::Action, nullptr, [this]() { SpawnFunBall(true, true, true); },
        nullptr, {}, false, nullptr,
        "Spawns a single random-colored (rainbow-hue) physics ball at your aim point with a bright overlay material.");

    AddMod(c, "troll_spawn_rainbow_cube", "Rainbow Cube at Aim", ModType::Action, nullptr, [this]() { SpawnFunBall(false, true, true); },
        nullptr, {}, false, nullptr,
        "Spawns a single random-colored (rainbow-hue) physics cube at your aim point with a bright overlay material.");

    AddMod(c, "troll_spawn_wall", "Wall in Front of Aim", ModType::Action, nullptr, [this]() { SpawnWallAtAim(); },
        nullptr, {}, false, nullptr,
        "Builds a 4x3 wall of colored blocks at your aim point (or 4.5m ahead) using the current Wall Size setting.");

    AddMod(c, "troll_spawn_platform", "Platform at Feet", ModType::Action, nullptr, [this]() { SpawnPlatformAtFeet(); },
        nullptr, {}, false, nullptr,
        "Spawns a cool hand platform under your feet using the current Platform Color/style so you can stand on it or prank friends with it.");

    AddMod(c, "troll_spawn_grease", "Grease Nearby Objects", ModType::Toggle, [this](bool on) {
        trollGreaseOn = on;
        if (on) {
            trollGreaseSavedDrag = objDragAdd;
            float want = trollGreaseSavedDrag > 2.2f ? trollGreaseSavedDrag : 2.2f;
            ApplyObjectDrag(want);
            trollGreaseNext = realNow + 1.0f;
            Notify("Grease ON: world objects slide like ice", 2.0f);
        } else {
            float want = trollGreaseSavedDrag > 2.2f ? trollGreaseSavedDrag : 2.2f;
            if (objDragActive && std::fabs(objDragAdd - want) < 0.002f)
                ApplyObjectDrag(trollGreaseSavedDrag);
            Notify("Grease OFF", 1.8f);
        }
    }, nullptr, nullptr, {}, false, nullptr,
        "Adds ice-like linear drag to every non-player Rigidbody in the scene (drag raised to at least +2.2, re-applied to new objects every 0.9s while ON). OFF restores saved drag values unless you changed the World Object Drag slider in the meantime. Local physics only.");

    AddMod(c, "troll_spawn_clean", "Clean Up My Pranks", ModType::Action, nullptr, [this]() {
        ClearFunObjects();
        Notify("Pranks cleared (spawned balls, cubes, walls and sparks removed)", 2.2f);
    }, nullptr, {}, false, nullptr,
        "Destroys all fun objects spawned by the Fun and Trolling tabs (balls, cubes, walls, fireworks and rain) and turns off cube/meteor rain.");

    // ---------------- Network Pranks (private lobby only) ----------------
    AddMod(c, "troll_net_event_presence", "Fake Presence Broadcast", ModType::Action, nullptr, [this]() { HugeNetEventEx(2, true); },
        nullptr, {}, true, nullptr,
        "DANGER: raises Photon event code 3 (Presence) with a Hashtable payload containing your nickname and kind=Presence. Private lobbies only; raises unknown events other clients may ignore.");

    AddMod(c, "troll_net_event_countdown", "Fake Countdown Event", ModType::Action, nullptr, [this]() { HugeNetEventEx(3, true); },
        nullptr, {}, true, nullptr,
        "DANGER: raises Photon event code 4 (Countdown) with a payload {kind=Countdown, value=10}. Private lobbies only.");

    AddMod(c, "troll_net_event_broadcast", "Fake Broadcast Event", ModType::Action, nullptr, [this]() { HugeNetEventEx(4, true); },
        nullptr, {}, true, nullptr,
        "DANGER: raises Photon event code 5 (Broadcast) with kind=Broadcast and the message 'ME universal v4.0'. Private lobbies only.");

    AddMod(c, "troll_net_event_burst", "Event Ping Burst x5", ModType::Action, nullptr, [this]() {
        int sent = 0;
        for (int i = 0; i < 5; i++)
            if (HugeNetEventEx(0, false)) sent++;
        if (sent > 0) {
            Notify("Prank burst: " + std::to_string(sent) + "x Ping event sent", 2.2f);
        } else {
            Notify("Prank burst failed (RaiseEvent unavailable / not in room)", 2.4f);
            PlayUiSound(Menu::SFX_ERROR);
        }
    }, nullptr, {}, true, nullptr,
        "DANGER: sends five Reliable RaiseEvent calls with event code 1 (Ping) in a row. Private lobbies only.");

    AddMod(c, "troll_net_auto_broadcast", "Auto Broadcast Events", ModType::Toggle, [this](bool on) {
        trollAutoBroadcastOn = on;
        trollBcastNext = 0.f;
        Notify(on ? "Auto Broadcast ON: role/presence/countdown/broadcast every 8s (private lobby)" : "Auto Broadcast OFF", 2.2f);
    }, nullptr, nullptr, {}, true, nullptr,
        "DANGER: while ON and in a Photon room, raises one event every 8 seconds cycling through codes 2-5 (Privilege/Role, Presence, Countdown, Broadcast). Private lobbies only; disable or reset to stop.");

    AddMod(c, "troll_net_kickall", "Kick Everyone (Private Lobby)", ModType::Action, nullptr, [this]() { NetKickAll(); },
        nullptr, {}, true, nullptr,
        "DANGER: calls PhotonNetwork.CloseConnection / kick logic on every other player through the shared NetKickAll helper. Private lobbies only; other players may lose their session.");

    AddMod(c, "troll_net_lagall", "Lag Everyone (Private Lobby)", ModType::Action, nullptr, [this]() { NetLagAll(); },
        nullptr, {}, true, nullptr,
        "DANGER: hammers the shared Lag All helper to flood Photon traffic and lag other players. Private lobbies only.");

    AddMod(c, "troll_net_master", "Grab Master Client", ModType::Action, nullptr, [this]() { NetSetMaster(); },
        nullptr, {}, false, nullptr,
        "Requests master client authority (PhotonNetwork.SetMasterClient on the local player) with the shared server helper. Private lobbies only.");

    AddMod(c, "troll_net_disconnect", "Disconnect From Lobby", ModType::Action, nullptr, [this]() { HStaticPhotonDisconnect(); },
        nullptr, {}, true, nullptr,
        "DANGER: calls PhotonNetwork.Disconnect to leave the current room/lobby immediately. Private lobbies only.");

    AddMod(c, "troll_net_reconnect", "Reconnect Photon", ModType::Action, nullptr, [this]() { HStaticPhotonReconnect(); },
        nullptr, {}, true, nullptr,
        "DANGER: calls PhotonNetwork.Reconnect to re-establish the Photon connection. Private lobbies only.");

    AddMod(c, "troll_net_rejoin", "Reconnect & Rejoin Room", ModType::Action, nullptr, [this]() { HStaticReconnectAndRejoin(); },
        nullptr, {}, true, nullptr,
        "DANGER: calls PhotonNetwork.ReconnectAndRejoin to reconnect and rejoin the last room. Private lobbies only.");

    AddMod(c, "troll_net_admin_on", "Enable Admin + Owner Giver", ModType::Action, nullptr, [this]() { HugeAdminApply(true, true); },
        nullptr, {}, false, nullptr,
        "Turns ON the universal Admin / Owner privilege giver (syncs admin/owner Photon custom properties, patches local admin/owner fields and requests master client). Best-effort and game-dependent: many games ignore it. Private lobbies only; anti-cheat/ban risk.");

    AddMod(c, "troll_net_admin_off", "Disable Admin + Owner Giver", ModType::Action, nullptr, [this]() { HugeAdminApply(false, true); },
        nullptr, {}, false, nullptr,
        "Turns OFF the Admin / Owner privilege giver and restores saved Photon custom properties and locally patched admin/owner fields.");

    AddMod(c, "troll_net_players", "Show Player List", ModType::Action, nullptr, [this]() { ShowPlayerList(); },
        nullptr, {}, false, nullptr,
        "Shows the current Photon room player list with nicknames, actor numbers and master marker using the shared ShowPlayerList helper.");

    AddMod(c, "troll_net_room_props_set", "Tag ME Room Properties", ModType::Action, nullptr, [this]() { HStaticRoomProps(true); },
        nullptr, {}, false, nullptr,
        "Publishes ME room custom properties (meUniversal, admin, isAdmin, me) through Room.SetCustomProperties so everyone in the room can see them. Usually needs master client; private lobbies only.");

    AddMod(c, "troll_net_room_props_clear", "Clear ME Room Properties", ModType::Action, nullptr, [this]() { HStaticRoomProps(false); },
        nullptr, {}, false, nullptr,
        "Clears the ME room keys (meUniversal, admin, isAdmin, me) via Room.SetCustomProperties using empty string / false values (nulls crash Photon's entry scan). Private lobbies only.");

    AddMod(c, "troll_net_room_props_show", "Show Room Properties", ModType::Action, nullptr, [this]() { HStaticShowRoomProps(); },
        nullptr, {}, false, nullptr,
        "Reads Room.CustomProperties from the current Photon room and reports the key count plus up to six key=value entries.");

    (void) c;
}

void Menu::TrollTick(float rd) {
    (void) rd;
    if (trollChaosOn && realNow >= trollChaosNext) {
        float iv = trollChaosRate < 0.2f ? 0.2f : (trollChaosRate > 3.f ? 3.f : trollChaosRate);
        trollChaosNext = realNow + iv;
        switch (trollChaosStep++ % 6) {
            case 0: LaunchNearby(); break;
            case 1: AuraPush(); break;
            case 2: Shockwave(false); break;
            case 3: AuraPull(); break;
            case 4: Shockwave(true); break;
            default: SpawnFireworks(); break;
        }
    }
    if (trollAutoFireOn && realNow >= trollFireNext) {
        trollFireNext = realNow + 2.2f + (float) ((trollChaosStep++ * 7) % 5) * 0.3f;
        SpawnFireworks();
    }
    if (trollGreaseOn && realNow >= trollGreaseNext) {
        trollGreaseNext = realNow + 0.9f;
        float want = trollGreaseSavedDrag > 2.2f ? trollGreaseSavedDrag : 2.2f;
        ApplyObjectDrag(want);
    }
    if (trollAutoBroadcastOn && realNow >= trollBcastNext) {
        trollBcastNext = realNow + 8.f;
        if (HPhotonInRoom()) {
            int kind = 1 + (trollChaosStep++ % 4);
            HugeNetEventEx(kind, false);
        }
    }
}

} // namespace UM

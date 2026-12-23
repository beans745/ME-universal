#include "UniversalMenu.hpp"
#include "UniversalMenuStore.hpp"
#include <cctype>
#include <unordered_map>
#include <unordered_set>

namespace UM {

static Color DistColor(float d) {
    float t = std::max(0.f, std::min(1.f, d / 90.f));
    return Color(0.15f + 0.85f * t, 1.f - 0.72f * t, 0.25f + 0.1f * t, 1.f);
}

// ---------------------------------------------------------------------------
// Net prefab scanner: finds every active networked prefab component in the
// scene (PhotonView, with Unity.Netcode NetworkObject as a fallback), pins the
// wrappers between scans, and draws through-wall markers + tracers. Purely
// client-side: it never spawns or mutates networked objects.
// ---------------------------------------------------------------------------
struct NetPrefabTarget {
    void* view = nullptr;
    GcHandle viewHandle = 0;
    void* go = nullptr;
    GcHandle goHandle = 0;
    Vector3 center{};
    float dist = 0.f;
    int viewId = 0;
    bool mine = false;
    std::string name;
};

static constexpr int kNetPrefabMaxTargets = 96;
static std::vector<NetPrefabTarget> gNetPrefabs;
static bool gNetScanOn = false;
static float gNetScanNext = 0.f;
static void* gNetViewCls = nullptr;
static MethodRef gNetGetViewId, gNetGetIsMine;
static int gNetLastViews = -1;
static int gNetLastMarked = -1;
static int gNetNoClassLogs = 0;

// Network spawner state (PhotonNetwork.Instantiate / InstantiateRoomObject / InstantiateSceneObject).
struct NetSpawnedObj {
    void* go = nullptr;
    GcHandle handle = 0;
};
static std::vector<std::string> gNetSpawnNames;
static int gNetSpawnIdx = 0;
static std::vector<NetSpawnedObj> gNetSpawned;
// v4.3 game-lag prefab storm keeps its own bookkeeping so Stop Lag / Cleanup
// never destroys objects spawned from the normal Net Spawner tab.
static std::vector<NetSpawnedObj> gLagStormSpawned;
static int gLagStormSeq = 0;

// Prefab pool / catalog keys discovered through PhotonNetwork.PrefabPool and
// loaded ScriptableObject catalogs (Armory-style item lists). Cached between
// rescans so the dropdown lists real prefab ids instead of scene-instance names.
static std::vector<std::string> gNetPoolKeys;
static std::vector<std::string> gNetKeyPrefixes;
static bool gNetKeysScanned = false;
static constexpr int kNetMaxSpawnNames = 512;

static void ClearNetPrefabs() {
    for (auto& t : gNetPrefabs) {
        if (t.viewHandle) SafeGcHandleFree(t.viewHandle);
        if (t.goHandle) SafeGcHandleFree(t.goHandle);
    }
    gNetPrefabs.clear();
}

static void* ResolveNetViewClass() {
    if (gNetViewCls) return gNetViewCls;
    void* cls = FindClass("Photon.Pun", "PhotonView");
    if (!cls) cls = FindClass("", "PhotonView");
    if (!cls) cls = FindClassAnywhere("PhotonView");
    if (!cls) cls = FindClass("Unity.Netcode", "NetworkObject");
    if (!cls) cls = FindClassAnywhere("NetworkObject");
    if (!cls) return nullptr;
    gNetViewCls = cls;
    gNetGetViewId = FindMethod(cls, "get_ViewID", {}, false);
    if (!gNetGetViewId.valid()) gNetGetViewId = FindMethod(cls, "get_viewID", {}, false);
    if (!gNetGetViewId.valid()) gNetGetViewId = FindMethod(cls, "get_NetworkObjectId", {}, false);
    gNetGetIsMine = FindMethod(cls, "get_IsMine", {}, false);
    if (!gNetGetIsMine.valid()) gNetGetIsMine = FindMethod(cls, "get_IsOwner", {}, false);
    if (!gNetGetIsMine.valid()) gNetGetIsMine = FindMethod(cls, "get_HasAuthority", {}, false);
    const char* cn = (api.class_get_name) ? api.class_get_name(cls) : nullptr;
    const char* nsn = (api.class_get_namespace) ? api.class_get_namespace(cls) : nullptr;
    Log("net prefab scanner: class=%s ns=%s viewId=%d mine=%d",
        cn ? cn : "?", nsn ? nsn : "", gNetGetViewId.valid() ? 1 : 0, gNetGetIsMine.valid() ? 1 : 0);
    return cls;
}

static void* ResolveNetAltClass() {
    static void* alt = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        alt = FindClass("Unity.Netcode", "NetworkObject");
        if (!alt) alt = FindClass("", "NetworkObject");
        if (!alt) alt = FindClassAnywhere("NetworkObject");
    }
    return alt;
}

static Color NetPrefabColor(size_t idx, bool mine, float alpha) {
    static const Color pal[6] = {
            Color(0.20f, 0.95f, 1.00f), Color(1.00f, 0.55f, 0.12f),
            Color(1.00f, 0.30f, 0.85f), Color(0.55f, 1.00f, 0.30f),
            Color(0.65f, 0.55f, 1.00f), Color(1.00f, 0.90f, 0.20f)
    };
    Color c = mine ? Color(0.20f, 1.00f, 0.55f) : pal[idx % 6];
    c.a = alpha;
    return c;
}

// ---------------------------------------------------------------------------
// Prefab key discovery helpers (PhotonNetwork.PrefabPool dictionary fields and
// loaded ScriptableObject item catalogs such as Armory-style prefab lists).
// Everything is read-only reflection with exception-checked runtime_invoke.
// ---------------------------------------------------------------------------
static void* NetResolvePhotonNetwork();

static void* NetClassOf(void* obj) {
    return (obj && IsReadableAddress(obj, 8)) ? *reinterpret_cast<void**>(obj) : nullptr;
}

static std::string NetClassFullName(const void* c) {
    if (!c) return "?";
    const char* ns = api.class_get_namespace ? api.class_get_namespace(c) : nullptr;
    const char* n = api.class_get_name ? api.class_get_name(c) : "?";
    return std::string(ns && *ns ? ns : "") + (ns && *ns ? "." : "") + (n ? n : "?");
}

static std::string NetClassName(void* obj) {
    void* c = NetClassOf(obj);
    return (c && api.class_get_name) ? std::string(api.class_get_name(c) ? api.class_get_name(c) : "") : std::string();
}

static std::string NetLower(std::string s) {
    for (char& c : s) c = (char) std::tolower((unsigned char) c);
    return s;
}

static std::string NetTrim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char) s[a])) a++;
    while (b > a && std::isspace((unsigned char) s[b - 1])) b--;
    return s.substr(a, b - a);
}

// Scene instances carry Unity instance suffixes ("Cube (2)", "Thing(Clone)").
// They are display/scan names, never valid prefab keys on their own.
static std::string NetCanonicalSceneName(const std::string& raw) {
    std::string s = NetTrim(raw);
    for (int guard = 0; guard < 4; guard++) {
        std::string t = NetTrim(s);
        if (t.size() > 7) {
            std::string tail = NetLower(t.substr(t.size() - 7));
            if (tail == "(clone)") { s = NetTrim(t.substr(0, t.size() - 7)); continue; }
        }
        if (t.size() > 3 && t.back() == ')') {
            size_t p = t.rfind('(');
            if (p != std::string::npos && p > 0 && p + 1 < t.size() - 1) {
                bool digits = true;
                for (size_t i = p + 1; i + 1 < t.size(); i++)
                    if (!std::isdigit((unsigned char) t[i])) { digits = false; break; }
                if (digits) { s = NetTrim(t.substr(0, p)); continue; }
            }
        }
        break;
    }
    return s;
}

static bool NetTypeLooksReference(const void* ft) {
    if (!ft) return false;
    TypeInfo ti = ParseType(ft);
    switch (ti.kind) {
        case 0x0e: // STRING
        case 0x12: // CLASS
        case 0x14: // ARRAY
        case 0x15: // GENERICINST
        case 0x1c: // OBJECT
        case 0x1d: // SZARRAY
            return true;
        default:
            return false;
    }
}

static void NetInvoke(const MethodRef& m, void* self, void** params, void** ret, void** exc, bool* ok) {
    if (ret) *ret = nullptr;
    if (exc) *exc = nullptr;
    if (ok) *ok = false;
    if (!m.valid() || !m.info || !api.runtime_invoke) return;
    void* e = nullptr;
    void* r = api.runtime_invoke(m.info, self, params, &e);
    if (ret) *ret = r;
    if (exc) *exc = e;
    if (ok) *ok = (e == nullptr);
}

static void* NetInvokeObj(const MethodRef& m, void* self, void** params, bool* ok = nullptr) {
    void* r = nullptr;
    void* e = nullptr;
    bool good = false;
    NetInvoke(m, self, params, &r, &e, &good);
    if (ok) *ok = good;
    return good ? r : nullptr;
}

static bool NetInvokeVoid(const MethodRef& m, void* self, void** params, void** excOut = nullptr) {
    void* e = nullptr;
    bool good = false;
    NetInvoke(m, self, params, nullptr, &e, &good);
    if (excOut) *excOut = e;
    return good;
}

static bool NetReadBoolProp(void* cls, const char* name, bool& out) {
    if (!cls || !name) return false;
    MethodRef m = FindMethod(cls, name, {}, false);
    if (!m.valid()) return false;
    bool ok = false;
    void* r = NetInvokeObj(m, nullptr, nullptr, &ok);
    if (!ok || !r) return false;
    void* u = Unbox(r);
    if (!u) return false;
    out = (*reinterpret_cast<uint8_t*>(u) != 0);
    return true;
}

static std::string NetExceptionText(void* exc) {
    if (!exc) return "";
    void* excCls = NetClassOf(exc);
    std::string type = NetClassFullName(excCls);
    if (type.empty() || type == "?") type = "Exception";
    std::string msg;
    MethodRef m = excCls ? FindMethod(excCls, "get_Message", {}, false) : MethodRef{};
    if (!m.valid()) {
        void* sysExc = FindClass("System", "Exception");
        if (sysExc) m = FindMethod(sysExc, "get_Message", {}, false);
    }
    if (m.valid() && m.info && api.runtime_invoke) {
        void* e2 = nullptr;
        void* r = api.runtime_invoke(m.info, exc, nullptr, &e2);
        if (!e2 && r) msg = ReadStringRaw(r);
    }
    for (char& ch : msg)
        if (ch == '\n' || ch == '\r' || ch == '\t') ch = ' ';
    while (!msg.empty() && msg.back() == ' ') msg.pop_back();
    if (msg.size() > 150) { msg.resize(147); msg += "..."; }
    return msg.empty() ? type : (type + ": " + msg);
}

static void* NetResourcesLoadPrefab(const std::string& path) {
    if (path.empty()) return nullptr;
    static MethodRef m;
    static bool tried = false;
    if (!tried) {
        tried = true;
        if (cResources && cSystemType)
            m = FindMethod(cResources, "Load", {TS::String(), TS::Class(cSystemType)}, false);
        if (!m.valid() && cResources)
            m = FindMethod(cResources, "Load", {TS::String()}, false);
    }
    if (!m.valid() || !m.info || !api.runtime_invoke || !cGameObject) return nullptr;
    void* str = NewStringRaw(path.c_str());
    if (!str) return nullptr;
    GcHandle h = api.gchandle_new ? api.gchandle_new(str, true) : 0;
    void* p2[2] = {str, TypeObj(cGameObject)};
    void* p1[1] = {str};
    void* e = nullptr;
    void* r = api.runtime_invoke(m.info, nullptr, p2, &e);
    if (e) { e = nullptr; r = api.runtime_invoke(m.info, nullptr, p1, &e); }
    if (h) SafeGcHandleFree(h);
    if (e || !r) return nullptr;
    if (!IsAlive(r)) return nullptr;
    return r;
}

static bool NetResourcesHasPrefab(const std::string& path) {
    void* o = NetResourcesLoadPrefab(path);
    if (!o) return false;
    std::string cn = NetClassName(o);
    if (!cn.empty() && cn != "GameObject") return false;
    return true;
}

static void NetAddKey(std::vector<std::string>& out, const std::string& key) {
    if (key.empty() || key.size() > 160) return;
    if (key.rfind("IIUni_", 0) == 0) return;
    for (unsigned char ch : key) if (ch < 0x20) return;
    if (std::find(out.begin(), out.end(), key) == out.end()) out.push_back(key);
}

static bool NetIsStringObj(void* o) {
    return o && NetClassName(o) == "String";
}

static void NetCollectStringsFromArray(void* arr, std::vector<std::string>& out, int maxKeys) {
    if (!arr) return;
    uint32_t n = ArrayLength(arr);
    if (n > 512) n = 512;
    for (uint32_t i = 0; i < n && (int) out.size() < maxKeys; i++) {
        void* e = ArrayGet<void*>(arr, i);
        if (NetIsStringObj(e)) NetAddKey(out, ReadStringRaw(e));
    }
}

// Copies a string[]/List<string>/KeyCollection into a managed string[] and
// harvests it. Uses wildcard param matching so the runtime rejects mismatched
// element arrays with an exception instead of corrupting memory.
static bool NetTryCopyStrings(void* src, int want, std::vector<std::string>& out, int maxKeys) {
    if (!src || want <= 0 || !cSystemString || !api.array_new) return false;
    void* sc = NetClassOf(src);
    if (!sc) return false;
    MethodRef mCopy = FindMethod(sc, "CopyTo", {TS::Wildcard(0), TS::Int()}, false);
    if (!mCopy.valid()) return false;
    void* arr = api.array_new(cSystemString, (size_t) want);
    if (!arr) return false;
    GcHandle ah = api.gchandle_new ? api.gchandle_new(arr, true) : 0;
    int32_t idx = 0;
    void* p[2] = {arr, &idx};
    bool ok = NetInvokeVoid(mCopy, src, p);
    if (ok) {
        for (int i = 0; i < want && (int) out.size() < maxKeys; i++) {
            void* s = ArrayGet<void*>(arr, (uint32_t) i);
            if (NetIsStringObj(s)) NetAddKey(out, ReadStringRaw(s));
        }
    }
    if (ah) SafeGcHandleFree(ah);
    return ok;
}

static void NetCollectStringsFromEnumerator(void* coll, std::vector<std::string>& out, int maxKeys) {
    if (!coll || (int) out.size() >= maxKeys) return;
    void* cls = NetClassOf(coll);
    if (!cls) return;
    MethodRef mEnum = FindMethod(cls, "GetEnumerator", {}, false);
    if (!mEnum.valid()) return;
    bool ok = false;
    void* en = NetInvokeObj(mEnum, coll, nullptr, &ok);
    if (!ok || !en) return;
    void* ecls = NetClassOf(en);
    if (!ecls) return;
    MethodRef mNext = FindMethod(ecls, "MoveNext", {}, false);
    if (!mNext.valid()) return;
    for (int iter = 0; iter < 1024 && (int) out.size() < maxKeys; iter++) {
        bool nok = false;
        void* r = NetInvokeObj(mNext, en, nullptr, &nok);
        if (!nok || !r) break;
        void* u = Unbox(r);
        if (!u || *reinterpret_cast<uint8_t*>(u) == 0) break;
        MethodRef mKey = FindMethod(ecls, "get_Key", {}, false);
        if (mKey.valid()) {
            bool kok = false;
            void* k = NetInvokeObj(mKey, en, nullptr, &kok);
            if (kok && NetIsStringObj(k)) { NetAddKey(out, ReadStringRaw(k)); continue; }
        }
        MethodRef mCur = FindMethod(ecls, "get_Current", {}, false);
        if (!mCur.valid()) continue;
        bool cok = false;
        void* cur = NetInvokeObj(mCur, en, nullptr, &cok);
        if (!cok || !cur) continue;
        if (NetIsStringObj(cur)) { NetAddKey(out, ReadStringRaw(cur)); continue; }
        void* ccls = NetClassOf(cur);
        if (ccls) {
            MethodRef mCurKey = FindMethod(ccls, "get_Key", {}, false);
            if (mCurKey.valid()) {
                bool k2 = false;
                void* k = NetInvokeObj(mCurKey, cur, nullptr, &k2);
                if (k2 && NetIsStringObj(k)) NetAddKey(out, ReadStringRaw(k));
            }
        }
    }
}

static void NetCollectStringsFromCollection(void* coll, std::vector<std::string>& out, int maxKeys) {
    if (!coll || (int) out.size() >= maxKeys) return;
    void* cls = NetClassOf(coll);
    if (!cls) return;
    const char* cnRaw = api.class_get_name ? api.class_get_name(cls) : nullptr;
    std::string cn = cnRaw ? cnRaw : "";
    if (cn.size() >= 2 && cn.compare(cn.size() - 2, 2, "[]") == 0) {
        NetCollectStringsFromArray(coll, out, maxKeys);
        return;
    }
    std::string lc = NetLower(cn);
    bool looksMap = lc.find("dictionary") != std::string::npos || lc.find("hashtable") != std::string::npos ||
                    lc.find("map") != std::string::npos;
    bool looksList = lc.find("list") != std::string::npos || lc.find("hashset") != std::string::npos ||
                     lc.find("collection") != std::string::npos;
    if (!looksMap && !looksList) return;
    int cnt = -1;
    MethodRef mCount = FindMethod(cls, "get_Count", {}, false);
    if (mCount.valid()) {
        bool ok = false;
        void* r = NetInvokeObj(mCount, coll, nullptr, &ok);
        if (ok && r) {
            void* u = Unbox(r);
            if (u) { int32_t v = 0; memcpy(&v, u, sizeof(v)); cnt = (int) v; }
        }
    }
    if (cnt == 0) return;
    int budget = maxKeys - (int) out.size();
    if (budget <= 0) return;
    int want = (cnt > 0 && cnt < budget) ? cnt : budget;
    size_t before = out.size();
    if (looksMap) {
        MethodRef mKeys = FindMethod(cls, "get_Keys", {}, false);
        if (mKeys.valid()) {
            bool ok = false;
            void* keys = NetInvokeObj(mKeys, coll, nullptr, &ok);
            if (ok && keys) NetTryCopyStrings(keys, want, out, maxKeys);
        }
        if (out.size() == before) NetCollectStringsFromEnumerator(coll, out, maxKeys);
        return;
    }
    bool copied = NetTryCopyStrings(coll, want, out, maxKeys);
    if (!copied || out.size() == before) NetCollectStringsFromEnumerator(coll, out, maxKeys);
    if (out.size() == before && cnt > 0) {
        MethodRef mItem = FindMethod(cls, "get_Item", {TS::Int()}, false);
        if (mItem.valid()) {
            for (int i = 0; i < cnt && (int) out.size() < maxKeys; i++) {
                int32_t ii = i;
                void* p[1] = {&ii};
                bool ok = false;
                void* v = NetInvokeObj(mItem, coll, p, &ok);
                if (ok && NetIsStringObj(v)) NetAddKey(out, ReadStringRaw(v));
            }
        }
    }
}

static void NetInspectPoolFields(void* obj, int depth, std::unordered_set<void*>& seen,
                                 std::vector<std::string>& keys, int maxKeys) {
    if (!obj || depth > 3 || seen.size() > 48 || (int) keys.size() >= maxKeys) return;
    if (!seen.insert(obj).second) return;
    NetCollectStringsFromCollection(obj, keys, maxKeys);
    void* cls = NetClassOf(obj);
    if (!cls || !api.class_get_fields) return;
    const void* cur = cls;
    for (int cd = 0; cur && cd < 8 && (int) keys.size() < maxKeys; cd++) {
        void* iter = nullptr;
        const void* f = nullptr;
        while ((f = api.class_get_fields(cur, &iter))) {
            size_t off = api.field_get_offset ? api.field_get_offset(f) : 0;
            if (off == 0) continue; // static field
            const void* ft = api.field_get_type ? api.field_get_type(f) : nullptr;
            if (!NetTypeLooksReference(ft)) continue;
            void* val = nullptr;
            if (!GetInstanceFieldRaw(obj, f, &val, sizeof(val)) || !val || val == obj) continue;
            NetCollectStringsFromCollection(val, keys, maxKeys);
            if (depth < 2) {
                std::string lc = NetLower(NetClassName(val));
                if (lc.find("string") != std::string::npos || lc.find("gameobject") != std::string::npos ||
                    lc.find("transform") != std::string::npos || lc.find("monobehaviour") != std::string::npos ||
                    lc.find("dictionary") != std::string::npos || lc.find("list") != std::string::npos)
                    continue;
                NetInspectPoolFields(val, depth + 1, seen, keys, maxKeys);
            }
        }
        cur = api.class_get_parent(cur);
    }
}

static bool NetClassHasGameObjectField(void* cls) {
    if (!cls || !api.class_get_fields) return false;
    const void* cur = cls;
    for (int cd = 0; cur && cd < 8; cd++) {
        void* iter = nullptr;
        const void* f = nullptr;
        while ((f = api.class_get_fields(cur, &iter))) {
            const void* ft = api.field_get_type ? api.field_get_type(f) : nullptr;
            if (!ft) continue;
            TypeInfo ti = ParseType(ft);
            if (ti.klass == cGameObject) return true;
            if (ti.klass && api.class_get_name) {
                const char* n = api.class_get_name(ti.klass);
                const char* ns = api.class_get_namespace ? api.class_get_namespace(ti.klass) : "";
                if (n && strcmp(n, "GameObject") == 0 && (!ns || !*ns || strcmp(ns, "UnityEngine") == 0))
                    return true;
            }
        }
        cur = api.class_get_parent(cur);
    }
    return false;
}

// Inspects one loaded ScriptableObject. Armory-style catalogs expose a
// List<Item> field where each item has a GameObject prefab field plus a
// get_NetworkId()/get_PrefabName() string getter, and the catalog class
// carries a static "NetworkPrefix" (e.g. "Armory/").
static void NetCollectCatalogObject(void* so, std::vector<std::string>& keys,
                                    std::vector<std::string>& prefixes, int maxKeys) {
    if (!so) return;
    void* cls = NetClassOf(so);
    if (!cls || !api.class_get_fields) return;
    std::vector<std::string> localPrefixes;
    const void* cur = cls;
    for (int cd = 0; cur && cd < 8; cd++) {
        void* iter = nullptr;
        const void* f = nullptr;
        while ((f = api.class_get_fields(cur, &iter))) {
            const char* fn = api.field_get_name ? api.field_get_name(f) : nullptr;
            if (!fn) continue;
            const void* ft = api.field_get_type ? api.field_get_type(f) : nullptr;
            TypeInfo ti = ParseType(ft);
            if (ti.kind != 0x0e || ti.byref) continue;
            if (NetLower(fn).find("prefix") == std::string::npos) continue;
            void* sv = nullptr;
            size_t off = api.field_get_offset ? api.field_get_offset(f) : 0;
            if (off == 0) {
                if (!GetStaticFieldRaw(f, &sv, sizeof(sv))) continue;
            } else {
                if (!GetInstanceFieldRaw(so, f, &sv, sizeof(sv))) continue;
            }
            if (!NetIsStringObj(sv)) continue;
            std::string pv = ReadStringRaw(sv);
            if (pv.empty() || pv.size() > 80) continue;
            bool printable = true;
            for (unsigned char c : pv) if (c < 0x20) { printable = false; break; }
            if (!printable) continue;
            if (std::find(localPrefixes.begin(), localPrefixes.end(), pv) == localPrefixes.end())
                localPrefixes.push_back(pv);
        }
        cur = api.class_get_parent(cur);
    }

    cur = cls;
    for (int cd = 0; cur && cd < 8; cd++) {
        void* iter = nullptr;
        const void* f = nullptr;
        while ((f = api.class_get_fields(cur, &iter))) {
            size_t off = api.field_get_offset ? api.field_get_offset(f) : 0;
            if (off == 0) continue;
            const void* ft = api.field_get_type ? api.field_get_type(f) : nullptr;
            if (!NetTypeLooksReference(ft)) continue;
            void* val = nullptr;
            if (!GetInstanceFieldRaw(so, f, &val, sizeof(val)) || !val) continue;
            void* vcls = NetClassOf(val);
            if (!vcls) continue;
            const char* vcnRaw = api.class_get_name ? api.class_get_name(vcls) : nullptr;
            std::string vcn = vcnRaw ? vcnRaw : "";
            std::string lc = NetLower(vcn);
            bool isArray = vcn.size() >= 2 && vcn.compare(vcn.size() - 2, 2, "[]") == 0;
            bool isList = lc.find("list") != std::string::npos || lc.find("collection") != std::string::npos;
            if (!isArray && !isList) continue;
            int cnt = -1;
            if (isArray) {
                cnt = (int) ArrayLength(val);
            } else {
                MethodRef mc = FindMethod(vcls, "get_Count", {}, false);
                if (mc.valid()) {
                    bool ok = false;
                    void* r = NetInvokeObj(mc, val, nullptr, &ok);
                    if (ok && r) {
                        void* u = Unbox(r);
                        if (u) { int32_t iv = 0; memcpy(&iv, u, sizeof(iv)); cnt = (int) iv; }
                    }
                }
            }
            if (cnt <= 0 || cnt > 512) continue;
            MethodRef mItem = isArray ? MethodRef{} : FindMethod(vcls, "get_Item", {TS::Int()}, false);
            if (!isArray && !mItem.valid()) continue;
            int addedBefore = (int) keys.size();
            int scanned = 0;
            uint32_t arrLen = isArray ? ArrayLength(val) : 0;
            for (int i = 0; i < cnt && (int) keys.size() < maxKeys; i++) {
                void* item = nullptr;
                if (isArray) {
                    if ((uint32_t) i >= arrLen) break;
                    item = ArrayGet<void*>(val, (uint32_t) i);
                } else {
                    int32_t ii = i;
                    void* p[1] = {&ii};
                    bool ok = false;
                    item = NetInvokeObj(mItem, val, p, &ok);
                    if (!ok) continue;
                }
                if (!item) continue;
                void* icls = NetClassOf(item);
                if (!icls || !NetClassHasGameObjectField(icls)) continue;
                scanned++;
                // Prefer a GameObject field literally named prefab/model; otherwise first one.
                std::string prefabName, prefabAny;
                const void* ic = icls;
                for (int d2 = 0; ic && d2 < 8; d2++) {
                    void* it2 = nullptr;
                    const void* f2 = nullptr;
                    while ((f2 = api.class_get_fields(ic, &it2))) {
                        if ((api.field_get_offset ? api.field_get_offset(f2) : 0) == 0) continue;
                        const void* f2t = api.field_get_type ? api.field_get_type(f2) : nullptr;
                        TypeInfo ti = ParseType(f2t);
                        if (!ti.klass) continue;
                        const char* tn = api.class_get_name ? api.class_get_name(ti.klass) : nullptr;
                        if (!tn || strcmp(tn, "GameObject") != 0) continue;
                        void* gop = nullptr;
                        if (!GetInstanceFieldRaw(item, f2, &gop, sizeof(gop)) || !gop) continue;
                        std::string gn = NameOf(gop);
                        if (gn.empty()) continue;
                        if (prefabAny.empty()) prefabAny = gn;
                        const char* f2n = api.field_get_name ? api.field_get_name(f2) : nullptr;
                        std::string fl = f2n ? NetLower(f2n) : "";
                        if (fl.find("prefab") != std::string::npos || fl.find("model") != std::string::npos) {
                            prefabName = gn;
                            break;
                        }
                    }
                    if (!prefabName.empty()) break;
                    ic = api.class_get_parent(ic);
                }
                if (prefabName.empty()) prefabName = prefabAny;
                std::string id;
                static const char* kIdMethods[] = {"get_NetworkId", "get_NetworkID", "GetNetworkId",
                                                   "get_PrefabName", "get_PrefabId", "get_PrefabID",
                                                   "get_ResourceName", "get_Key"};
                for (const char* mn : kIdMethods) {
                    MethodRef gm = FindMethod(icls, mn, {}, false);
                    if (!gm.valid()) continue;
                    bool ok = false;
                    void* r = NetInvokeObj(gm, item, nullptr, &ok);
                    if (ok && NetIsStringObj(r)) {
                        std::string v = NetTrim(ReadStringRaw(r));
                        if (!v.empty() && v.size() <= 160) { id = v; break; }
                    }
                }
                // Resolve the actual Resources prefab path when possible. Catalogs
                // often expose a short id (or just a prefab name) while the Photon
                // pool key is prefix-qualified (e.g. "Armory/JB_Pistol").
                auto tryPrefixed = [&](const std::string& base, const std::vector<std::string>& pfxList,
                                       std::string& out) -> bool {
                    if (base.empty()) return false;
                    for (const std::string& pfx : pfxList) {
                        std::string cand = pfx + base;
                        if (NetResourcesHasPrefab(cand)) { out = cand; return true; }
                    }
                    return false;
                };
                std::string resolved;
                if (!id.empty()) {
                    bool hasPrefix = false;
                    for (const std::string& pfx : localPrefixes)
                        if (!pfx.empty() && id.compare(0, pfx.size(), pfx) == 0) { hasPrefix = true; break; }
                    for (const std::string& pfx : prefixes)
                        if (!hasPrefix && !pfx.empty() && id.compare(0, pfx.size(), pfx) == 0) { hasPrefix = true; break; }
                    if (hasPrefix || NetResourcesHasPrefab(id)) {
                        resolved = id;
                    } else if (!tryPrefixed(id, localPrefixes, resolved) &&
                               !tryPrefixed(id, prefixes, resolved)) {
                        if (!prefabName.empty() && prefabName != id &&
                            (tryPrefixed(prefabName, localPrefixes, resolved) ||
                             tryPrefixed(prefabName, prefixes, resolved))) {
                            // resolved to the prefab's qualified path
                        } else {
                            // No Resources asset matched; keep the catalog's own id
                            // as-is since a custom IPunPrefabPool may map it directly.
                            resolved = id;
                        }
                    }
                } else if (!prefabName.empty()) {
                    if (!tryPrefixed(prefabName, localPrefixes, resolved) &&
                        !tryPrefixed(prefabName, prefixes, resolved)) {
                        if (NetResourcesHasPrefab(prefabName)) resolved = prefabName;
                    }
                }
                if (!resolved.empty()) NetAddKey(keys, resolved);
            }
            if (scanned > 0 && (int) keys.size() > addedBefore) {
                for (const std::string& pv : localPrefixes) {
                    if (std::find(prefixes.begin(), prefixes.end(), pv) == prefixes.end() && prefixes.size() < 8)
                        prefixes.push_back(pv);
                }
                return;
            }
        }
        cur = api.class_get_parent(cur);
    }
    for (const std::string& pv : localPrefixes) {
        if (std::find(prefixes.begin(), prefixes.end(), pv) == prefixes.end() && prefixes.size() < 8)
            prefixes.push_back(pv);
    }
}

static void NetDiscoverPrefabKeys(std::vector<std::string>& keys, std::vector<std::string>& prefixes) {
    keys.clear();
    prefixes.clear();
    void* pn = NetResolvePhotonNetwork();
    if (pn) {
        void* pool = nullptr;
        MethodRef getPool = FindMethod(pn, "get_PrefabPool", {}, false);
        if (getPool.valid()) {
            bool ok = false;
            void* r = NetInvokeObj(getPool, nullptr, nullptr, &ok);
            if (ok) pool = r;
        }
        if (!pool) {
            const void* f = FindField(pn, "prefabPool");
            if (!f) f = FindField(pn, "PrefabPool");
            if (f) GetStaticFieldRaw(f, &pool, sizeof(pool));
        }
        if (pool) {
            std::unordered_set<void*> seen;
            NetInspectPoolFields(pool, 0, seen, keys, 256);
            Log("net prefab keys: PrefabPool=%s keys=%zu", NetClassFullName(NetClassOf(pool)).c_str(), keys.size());
        }
    }
    void* cSO = FindClass("UnityEngine", "ScriptableObject");
    if (!cSO) cSO = FindClass("", "ScriptableObject");
    if (cSO && Res_FindObjectsOfTypeAll.valid()) {
        void* typeObj = TypeObj(cSO);
        if (typeObj) {
            void* arr = CallS<void*>(Res_FindObjectsOfTypeAll, typeObj);
            if (arr) {
                GcHandle ah = api.gchandle_new ? api.gchandle_new(arr, true) : 0;
                uint32_t n = ArrayLength(arr);
                if (n > 512) n = 512;
                int inspected = 0;
                for (uint32_t i = 0; i < n && (int) keys.size() < 384; i++) {
                    void* so = ArrayGet<void*>(arr, i);
                    if (!so) continue;
                    NetCollectCatalogObject(so, keys, prefixes, 384);
                    inspected++;
                }
                if (ah) SafeGcHandleFree(ah);
                Log("net prefab keys: scriptableObjects=%u inspected=%d prefixes=%zu", n, inspected, prefixes.size());
            }
        }
    }
}

static void NetEnsureKeys(bool force) {
    if (gNetKeysScanned && !force) return;
    gNetKeysScanned = true;
    std::vector<std::string> keys, prefixes;
    NetDiscoverPrefabKeys(keys, prefixes);
    std::sort(keys.begin(), keys.end(), [](const std::string& a, const std::string& b) {
        return NetLower(a) < NetLower(b);
    });
    gNetPoolKeys = std::move(keys);
    gNetKeyPrefixes = std::move(prefixes);
    Log("net spawn key cache: %zu key(s), %zu prefix(es)", gNetPoolKeys.size(), gNetKeyPrefixes.size());
    std::string preview;
    for (size_t i = 0; i < gNetPoolKeys.size() && i < 24; i++) {
        if (i) preview += ", ";
        preview += gNetPoolKeys[i];
    }
    if (!preview.empty()) Log("net spawn keys: %s%s", preview.c_str(), gNetPoolKeys.size() > 24 ? ", ..." : "");
}

static std::string NetKeyBaseName(const std::string& key) {
    size_t p = key.find_last_of('/');
    return p == std::string::npos ? key : key.substr(p + 1);
}

static std::string NetFindMatchingKey(const std::string& canonical) {
    if (canonical.empty()) return "";
    std::string lc = NetLower(canonical);
    for (const std::string& k : gNetPoolKeys) {
        if (NetLower(k) == lc) return k;
        if (NetLower(NetKeyBaseName(k)) == lc) return k;
    }
    return "";
}

static void ScanNetPrefabs(Menu& menu, float now) {
    ClearNetPrefabs();
    gNetScanNext = now + 0.5f;
    void* cls = ResolveNetViewClass();
    if (!cls) {
        gNetScanNext = now + 2.f;
        if (gNetNoClassLogs++ < 2)
            Log("net prefab scanner: PhotonView / NetworkObject class not found");
        return;
    }
    std::vector<void*> views = FindObjectsOfType(cls);
    void* scanCls = cls;
    MethodRef idM = gNetGetViewId, mineM = gNetGetIsMine;
    if (views.empty()) {
        void* alt = ResolveNetAltClass();
        if (alt && alt != cls) {
            auto altViews = FindObjectsOfType(alt);
            if (!altViews.empty()) {
                views = std::move(altViews);
                scanCls = alt;
                idM = FindMethod(alt, "get_NetworkObjectId", {}, false);
                if (!idM.valid()) idM = FindMethod(alt, "get_ViewID", {}, false);
                mineM = FindMethod(alt, "get_IsOwner", {}, false);
                if (!mineM.valid()) mineM = FindMethod(alt, "get_HasAuthority", {}, false);
                if (!mineM.valid()) mineM = FindMethod(alt, "get_IsMine", {}, false);
            }
        }
    }
    Vector3 camPos = (menu.camT && IsAlive(menu.camT)) ? GetPosition(menu.camT) : menu.PlayerPos();
    float range = menu.espRange > 1.f ? menu.espRange : 90.f;
    std::unordered_set<void*> seen;
    std::vector<NetPrefabTarget> found;
    found.reserve(std::min<size_t>(views.size(), (size_t) kNetPrefabMaxTargets * 2));
    int skippedInactive = 0, skippedRange = 0, skippedBad = 0;
    for (void* pv : views) {
        if (!pv || !IsAlive(pv)) { skippedBad++; continue; }
        void* go = CompGameObject(pv);
        if (!go || !IsAlive(go) || !ActiveSelf(go)) { skippedInactive++; continue; }
        if (!seen.insert(go).second) continue;
        std::string nm = NameOf(go);
        if (nm.rfind("IIUni_", 0) == 0) continue;
        void* tr = CompTransform(pv);
        if (!tr || !IsAlive(tr)) tr = GOTransform(go);
        if (!tr || !IsAlive(tr)) { skippedBad++; continue; }
        Vector3 pos = GetPosition(tr);
        if (!std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z)) {
            skippedBad++;
            continue;
        }
        float dist = Distance(pos, camPos);
        if (dist > range) { skippedRange++; continue; }
        NetPrefabTarget t;
        t.view = pv;
        t.go = go;
        t.center = pos;
        t.dist = dist;
        std::string canon = NetCanonicalSceneName(nm);
        t.name = canon.empty() ? std::string("NetPrefab") : canon;
        if (idM.valid()) t.viewId = CallI<int>(idM, pv);
        else t.viewId = GetInstInt(pv, scanCls, "viewIdField", 0);
        if (mineM.valid()) t.mine = CallI<bool>(mineM, pv);
        t.viewHandle = api.gchandle_new ? api.gchandle_new(pv, true) : 0;
        t.goHandle = api.gchandle_new ? api.gchandle_new(go, true) : 0;
        found.push_back(std::move(t));
        if (found.size() >= (size_t) kNetPrefabMaxTargets * 4) break;
    }
    std::sort(found.begin(), found.end(), [](const NetPrefabTarget& a, const NetPrefabTarget& b) {
        return a.dist < b.dist;
    });
    if ((int) found.size() > kNetPrefabMaxTargets) {
        for (size_t i = kNetPrefabMaxTargets; i < found.size(); i++) {
            if (found[i].viewHandle) SafeGcHandleFree(found[i].viewHandle);
            if (found[i].goHandle) SafeGcHandleFree(found[i].goHandle);
        }
        found.resize(kNetPrefabMaxTargets);
    }
    gNetPrefabs = std::move(found);
    int marked = (int) gNetPrefabs.size();
    int viewsN = (int) views.size();
    if (viewsN != gNetLastViews || marked != gNetLastMarked) {
        gNetLastViews = viewsN;
        gNetLastMarked = marked;
        Log("net prefab scan: class=%s views=%d marked=%d inactive=%d out_of_range=%d bad=%d range=%.0f",
            NetClassFullName(scanCls).c_str(), viewsN, marked, skippedInactive, skippedRange, skippedBad, range);
    }
}

// v5.1.1 ESP rework: markers, tracers and tags cache their GameObject/Transform/
// material/property pointers (pinned via GC handles) and last written values.
// Pool GameObjects are moved to DontDestroyOnLoad so map transitions do not
// destroy them, and per-frame updates skip unchanged transform/color writes.
static bool EspColorDiffers(const Color& a, const Color& b, float eps = 0.004f) {
    return std::fabs(a.r - b.r) >= eps || std::fabs(a.g - b.g) >= eps ||
           std::fabs(a.b - b.b) >= eps || std::fabs(a.a - b.a) >= eps;
}

void* Menu::EnsureMarker(int idx) {
    if (idx < 0) return nullptr;
    while ((int) markerPool.size() <= idx) markerPool.push_back(EspMarkerObj{});
    EspMarkerObj& m = markerPool[idx];
    if (m.go) return m.go;
    void* go = CreatePrimitive(0); // Sphere
    if (!go) return nullptr;
    if (Obj_set_name.valid()) CallI<void>(Obj_set_name, go, NewStringRaw("IIUni_EspMarker"));
    DontDestroyOnLoad(go);
    void* col = GOGetComponent(go, cCollider);
    if (col) Destroy(col);
    void* tr = GOTransform(go);
    void* rend = GOGetComponent(go, cRenderer);
    if (rend) {
        // Raw factories: the pool entry owns exactly one GC pin (m.matHandle).
        void* mat = CreateChamMaterialRaw();
        if (!mat) mat = CreateLineMaterialRaw();
        if (mat) {
            SetMatColor(mat, Color(1, 1, 1, 1));
            if (Rend_set_sharedMaterial.valid()) CallI<void>(Rend_set_sharedMaterial, rend, mat);
            else SetRendererColor(rend, Color(1, 1, 1, 1));
            m.mat = mat;
            m.matProp = PickColorProp(mat);
            if (api.gchandle_new) m.matHandle = api.gchandle_new(mat, true);
        } else {
            SetRendererColor(rend, Color(1, 1, 1, 1));
        }
    }
    m.go = go;
    m.rend = rend;
    m.tr = tr;
    if (!m.mat) m.matProp = nullptr;
    SetActive(go, false);
    m.active = false;
    m.posValid = false;
    m.hasColor = false;
    m.scale = -1.f;
    if (api.gchandle_new) {
        m.goHandle = api.gchandle_new(go, true);
        if (tr) m.trHandle = api.gchandle_new(tr, true);
    }
    return go;
}

Menu::LineObj* Menu::EnsureLine(int idx) {
    if (idx < 0) return nullptr;
    while ((int) linePool.size() <= idx) linePool.push_back(LineObj{});
    LineObj& e = linePool[idx];
    if (e.go) return &e;
    // Use the through-wall cham shader when available so tracers stay visible
    // behind geometry; otherwise use the proven URP Unlit / overlay material.
    void* mat = CreateTracerMaterialRaw();
    bool tw = ChamMaterialThroughWall();
    if (!mat) return nullptr;
    void* go = CreatePrimitive(0);
    if (!go) { Destroy(mat); return nullptr; }
    if (Obj_set_name.valid()) CallI<void>(Obj_set_name, go, NewStringRaw("IIUni_Tracer"));
    DontDestroyOnLoad(go);
    void* col = GOGetComponent(go, cCollider);
    if (col) Destroy(col);
    void* rend = GOGetComponent(go, cRenderer);
    if (rend) Destroy(rend);
    void* lr = AddComponent(go, cLineRenderer);
    if (!lr) { Destroy(go); Destroy(mat); return nullptr; }
    CallI<void>(LR_set_useWorldSpace, lr, true);
    CallI<void>(LR_set_positionCount, lr, 2);
    CallI<void>(LR_set_startWidth, lr, 0.02f);
    CallI<void>(LR_set_endWidth, lr, 0.02f);
    CallI<void>(LR_set_material, lr, mat);
    SetActive(go, false);
    e.go = go;
    e.lr = lr;
    e.mat = mat;
    e.throughWall = tw;
    e.matProp = PickColorProp(mat);
    e.active = false;
    e.posValid = false;
    e.hasColor = false;
    e.widthValid = false;
    e.width = -1.f;
    if (api.gchandle_new) {
        e.goHandle = api.gchandle_new(go, true);
        e.lrHandle = api.gchandle_new(lr, true);
        e.matHandle = api.gchandle_new(mat, true);
    }
    return &linePool[idx];
}

void Menu::SetMarker(int idx, Vector3 pos, float scale, Color c) {
    void* go = EnsureMarker(idx);
    if (!go || idx < 0 || idx >= (int) markerPool.size()) return;
    EspMarkerObj& m = markerPool[idx];
    if (!m.active) {
        SetActiveUnchecked(go, true);
        m.active = true;
    }
    if (m.tr) {
        if (!m.posValid || std::fabs(m.pos.x - pos.x) > 1e-3f || std::fabs(m.pos.y - pos.y) > 1e-3f ||
            std::fabs(m.pos.z - pos.z) > 1e-3f) {
            SetPositionUnchecked(m.tr, pos);
            m.pos = pos;
            m.posValid = true;
        }
        if (m.scale < 0.f || std::fabs(m.scale - scale) > 1e-4f) {
            SetLocalScaleUnchecked(m.tr, Vector3(scale, scale, scale));
            m.scale = scale;
        }
    }
    if (m.hasColor && !EspColorDiffers(m.color, c)) return;
    if (m.mat) {
        SetMatColorUnchecked(m.mat, m.matProp, c);
        m.color = c;
        m.hasColor = true;
    } else if (m.rend) {
        SetRendererColor(m.rend, c);
        m.color = c;
        m.hasColor = true;
    }
}

void Menu::HideMarker(int idx) {
    if (idx < 0 || idx >= (int) markerPool.size()) return;
    EspMarkerObj& m = markerPool[idx];
    if (m.active) {
        if (m.go) SetActiveUnchecked(m.go, false);
        m.active = false;
    }
}

void Menu::SetLine(int idx, Vector3 a, Vector3 b, Color c) {
    LineObj* line = EnsureLine(idx);
    if (!line) return;
    if (!line->active) {
        SetActiveUnchecked(line->go, true);
        line->active = true;
        line->posValid = false;
        line->hasColor = false;
        line->widthValid = false;
    }
    if (!line->posValid ||
        std::fabs(line->p0.x - a.x) > 1e-3f || std::fabs(line->p0.y - a.y) > 1e-3f || std::fabs(line->p0.z - a.z) > 1e-3f ||
        std::fabs(line->p1.x - b.x) > 1e-3f || std::fabs(line->p1.y - b.y) > 1e-3f || std::fabs(line->p1.z - b.z) > 1e-3f) {
        CallI<void>(LR_SetPosition, line->lr, 0, a);
        CallI<void>(LR_SetPosition, line->lr, 1, b);
        line->p0 = a;
        line->p1 = b;
        line->posValid = true;
    }
    if (!line->hasColor || EspColorDiffers(line->color, c)) {
        if (line->throughWall) {
            // Cham shader multiplies vertex color by _Color: keep vertex color white
            // and tint through _Color, preserving the tracers' alpha.
            CallI<void>(LR_set_startColor, line->lr, Color(1.f, 1.f, 1.f, c.a));
            CallI<void>(LR_set_endColor, line->lr, Color(1.f, 1.f, 1.f, c.a));
        } else {
            CallI<void>(LR_set_startColor, line->lr, c);
            CallI<void>(LR_set_endColor, line->lr, c);
        }
        if (line->mat) SetMatColorUnchecked(line->mat, line->matProp, c);
        line->color = c;
        line->hasColor = true;
    }
    float lw = tracerWidth > 0.002f ? tracerWidth : 0.02f;
    if (!line->widthValid || std::fabs(line->width - lw) > 1e-4f) {
        if (LR_set_startWidth.valid()) CallI<void>(LR_set_startWidth, line->lr, lw);
        if (LR_set_endWidth.valid()) CallI<void>(LR_set_endWidth, line->lr, lw);
        line->width = lw;
        line->widthValid = true;
    }
}

void Menu::HideLine(int idx) {
    if (idx < 0 || idx >= (int) linePool.size()) return;
    LineObj& e = linePool[idx];
    if (e.active) {
        if (e.go) SetActiveUnchecked(e.go, false);
        e.active = false;
    }
}

// ---- v5.0 ESP / player tags 2.0: pooled world-space TextMesh labels -------------
void Menu::EnsureTag(int idx) {
    if (idx < 0) return;
    while ((int) tagPool.size() <= idx) tagPool.push_back(EspTagObj{});
    EspTagObj& e = tagPool[idx];
    if (e.go) return;
    if (!cTextMesh || !Obj_set_name.valid()) return;
    ResolveFont();
    void* go = CreateEmptyGameObject("IIUni_EspTag");
    if (!go) {
        go = CreatePrimitive(3); // Fallback: bare GameObject stripped down from a cube
        if (!go) return;
        CallI<void>(Obj_set_name, go, NewStringRaw("IIUni_EspTag"));
        void* col = GOGetComponent(go, cCollider);
        if (col) Destroy(col);
        void* rend = GOGetComponent(go, cRenderer);
        if (rend) Destroy(rend);
    }
    DontDestroyOnLoad(go);
    void* tm = AddComponent(go, cTextMesh);
    if (!tm) { Destroy(go); return; }
    void* tr = GOTransform(go);
    if (tr) {
        SetPosition(tr, Vector3(0.f, -500.f, 0.f));
        SetLocalScale(tr, Vector3(1.f, 1.f, 1.f));
    }
    if (TM_set_text.valid()) CallI<void>(TM_set_text, tm, NewStringRaw(""));
    if (TM_set_font.valid() && uiFont) CallI<void>(TM_set_font, tm, uiFont);
    if (TM_set_fontSize.valid()) CallI<void>(TM_set_fontSize, tm, 48);
    if (TM_set_characterSize.valid()) CallI<void>(TM_set_characterSize, tm, 0.07f);
    if (TM_set_anchor.valid()) CallI<void>(TM_set_anchor, tm, 4);
    if (TM_set_alignment.valid()) CallI<void>(TM_set_alignment, tm, 1);
    if (TM_set_color.valid()) CallI<void>(TM_set_color, tm, Color(1.f, 1.f, 1.f, 1.f));
    // TextMesh needs a renderer material; the default TextMesh material is auto-created
    // by Unity when the component is added, so no extra renderer setup is required.
    SetActive(go, false);
    e.go = go;
    e.tm = tm;
    e.tr = tr;
    e.active = false;
    e.hasColor = false;
    e.posValid = false;
    e.rotValid = false;
    e.scaleValid = false;
    e.last.clear();
    if (api.gchandle_new) {
        e.goHandle = api.gchandle_new(go, true);
        e.tmHandle = api.gchandle_new(tm, true);
        if (tr) e.trHandle = api.gchandle_new(tr, true);
    }
}

void Menu::SetTag(int idx, Vector3 pos, const std::string& text, Color c) {
    EnsureTag(idx);
    if (idx < 0 || idx >= (int) tagPool.size()) return;
    EspTagObj& e = tagPool[idx];
    if (!e.go || !e.tm) return;
    if (!e.active) {
        SetActiveUnchecked(e.go, true);
        e.active = true;
        e.posValid = false;
        e.rotValid = false;
        e.scaleValid = false;
    }
    if (e.tr) {
        if (!e.posValid || std::fabs(e.lastPos.x - pos.x) > 1e-3f || std::fabs(e.lastPos.y - pos.y) > 1e-3f ||
            std::fabs(e.lastPos.z - pos.z) > 1e-3f) {
            SetPositionUnchecked(e.tr, pos);
            e.lastPos = pos;
            e.posValid = true;
        }
        if (espCamValidNow) {
            const Quaternion& q = espCamRotNow;
            if (!e.rotValid || std::fabs(e.lastRot.x - q.x) > 1e-4f || std::fabs(e.lastRot.y - q.y) > 1e-4f ||
                std::fabs(e.lastRot.z - q.z) > 1e-4f || std::fabs(e.lastRot.w - q.w) > 1e-4f) {
                SetRotationUnchecked(e.tr, q);
                e.lastRot = q;
                e.rotValid = true;
            }
        }
        float d = espCamValidNow ? Distance(pos, espCamPosNow) : 20.f;
        float k = std::max(0.5f, std::min(6.f, d * 0.045f));
        float sc = (espTagScale > 0.05f ? espTagScale : 1.f) * k;
        if (!e.scaleValid || std::fabs(e.lastScale - sc) > 1e-3f) {
            SetLocalScaleUnchecked(e.tr, Vector3(sc, sc, sc));
            e.lastScale = sc;
            e.scaleValid = true;
        }
    }
    if (e.last != text) {
        if (TM_set_text.valid()) CallI<void>(TM_set_text, e.tm, NewStringRaw(text.c_str()));
        e.last = text;
    }
    if (TM_set_color.valid() && (!e.hasColor || EspColorDiffers(e.color, c))) {
        CallI<void>(TM_set_color, e.tm, c);
        e.color = c;
        e.hasColor = true;
    }
}

void Menu::HideTag(int idx) {
    if (idx < 0 || idx >= (int) tagPool.size()) return;
    EspTagObj& e = tagPool[idx];
    if (e.active) {
        if (e.go) SetActiveUnchecked(e.go, false);
        e.active = false;
    }
}

static std::string EspNameForRig(void* rig, void* go) {
    if (rig && IsAlive(rig)) {
        void* cls = *reinterpret_cast<void**>(rig);
        if (cls) {
            static const char* kNameFields[] = {
                    "playerNameVisible", "NickName", "nickName", "nickname",
                    "playerName", "PlayerName", "displayName", "DisplayName",
                    "username", "Username", "userName", "UserName",
                    "<NickName>k__BackingField", "<DisplayName>k__BackingField",
                    "<Username>k__BackingField", "<UserName>k__BackingField",
                    "<PlayerName>k__BackingField"};
            for (const char* fn : kNameFields) {
                const void* f = FindField(cls, fn);
                if (!f) continue;
                void* sp = nullptr;
                if (GetInstanceFieldRaw(rig, f, &sp, sizeof(sp)) && sp &&
                    IsReadableAddress(sp, 0x14)) {
                    std::string s = ReadStringRaw(sp);
                    if (!s.empty() && s.size() <= 48) return s;
                }
            }
            const void* cf = FindField(cls, "creator");
            if (cf) {
                void* creator = nullptr;
                if (GetInstanceFieldRaw(rig, cf, &creator, sizeof(creator)) && creator &&
                    IsAlive(creator)) {
                    void* ccls = *reinterpret_cast<void**>(creator);
                    if (ccls) {
                        const void* nf = FindField(ccls, "NickName");
                        if (nf) {
                            void* sp = nullptr;
                            if (GetInstanceFieldRaw(creator, nf, &sp, sizeof(sp)) && sp &&
                                IsReadableAddress(sp, 0x14)) {
                                std::string s = ReadStringRaw(sp);
                                if (!s.empty() && s.size() <= 48) return s;
                            }
                        }
                    }
                }
            }
        }
    }
    std::string g = go ? NameOf(go) : "";
    const std::string cloneSuffix = "(Clone)";
    if (g.size() > cloneSuffix.size() &&
        g.compare(g.size() - cloneSuffix.size(), cloneSuffix.size(), cloneSuffix) == 0)
        g.resize(g.size() - cloneSuffix.size());
    while (!g.empty() && (g.back() == ' ' || g.back() == '_')) g.pop_back();
    if (g.empty()) g = "Player";
    if (g.size() > 48) g.resize(48);
    return g;
}

static void ClearEspChamArrayCache(std::unordered_map<long long, void*>& cache);

void Menu::CleanupOverlayPools() {
    // Restore all chammed renderer materials while the target/renderer wrappers are
    // still pinned, then release every target/array handle.
    ClearEspTargets();
    ClearEspChamArrayCache(espChamArrayCache);
    ClearNetPrefabs();
    gNetScanNext = 0.f;
    gNetLastViews = gNetLastMarked = -1;
    espTargets.clear();
    espScanAt = 0.f;
    espChamState = -1;
    espChamLastRemote = -1;
    espChamShaderUsed = nullptr;
    espChamDirty = true;
    for (int i = 0; i < 8; i++) espBucketColValid[i] = false;

    // v5.1.2: fully tear down pooled overlay objects + their owned materials and
    // release the GC pins so repeated Clear Visuals / scene changes leave nothing stale.
    for (auto& m : markerPool) {
        if (m.go) SetActiveUnchecked(m.go, false);
        if (m.go) Destroy(m.go);
        if (m.mat) Destroy(m.mat);
        if (m.goHandle) SafeGcHandleFree(m.goHandle);
        if (m.matHandle) SafeGcHandleFree(m.matHandle);
        if (m.trHandle) SafeGcHandleFree(m.trHandle);
    }
    markerPool.clear();
    for (auto& e : linePool) {
        if (e.go) SetActiveUnchecked(e.go, false);
        if (e.go) Destroy(e.go);
        if (e.mat) Destroy(e.mat);
        if (e.goHandle) SafeGcHandleFree(e.goHandle);
        if (e.lrHandle) SafeGcHandleFree(e.lrHandle);
        if (e.matHandle) SafeGcHandleFree(e.matHandle);
    }
    linePool.clear();
    for (auto& e : tagPool) {
        if (e.go) SetActiveUnchecked(e.go, false);
        if (e.go) Destroy(e.go);
        if (e.goHandle) SafeGcHandleFree(e.goHandle);
        if (e.tmHandle) SafeGcHandleFree(e.tmHandle);
        if (e.trHandle) SafeGcHandleFree(e.trHandle);
    }
    tagPool.clear();
    // Bucket cham materials are owned by the ESP manager: one pin per material.
    for (size_t i = 0; i < espChamMats.size(); i++) {
        if (espChamMats[i]) Destroy(espChamMats[i]);
        if (i < espChamMatHandles.size() && espChamMatHandles[i]) SafeGcHandleFree(espChamMatHandles[i]);
    }
    espChamMats.clear();
    espChamMatHandles.clear();
    espChamColorProps.clear();
    espChamsApplied = false;
    espTargetsDirty = true;
    espNextColorUpdate = 0.f;
    espNextVisualUpdate = 0.f;
}

Color Menu::EspColorFor(int bucket, float dist, float alpha) {
    static const Color pal[8] = {
            Color(1.00f, 0.18f, 0.18f), Color(1.00f, 0.55f, 0.10f), Color(1.00f, 0.92f, 0.18f),
            Color(0.30f, 1.00f, 0.32f), Color(0.20f, 0.95f, 1.00f), Color(0.30f, 0.55f, 1.00f),
            Color(0.75f, 0.35f, 1.00f), Color(1.00f, 0.35f, 0.78f)
    };
    Color c;
    if (espColorMode == 1) {
        c = pal[bucket & 7];
    } else if (espColorMode == 2) {
        c = HSVToRGB(espRainbowPhase + (float) (bucket & 7) * 0.125f, 0.9f, 1.f);
    } else {
        c = DistColor(dist);
    }
    c.a = alpha;
    return c;
}

// Pinned GC handles for cached cham Material[] arrays, keyed like espChamArrayCache.
// File-local so the Menu layout (and its DWARF offsets) stays unchanged.
static std::unordered_map<long long, GcHandle> gEspChamArrayHandles;
static void ClearEspChamArrayCache(std::unordered_map<long long, void*>& cache) {
    for (auto& kv : gEspChamArrayHandles) SafeGcHandleFree(kv.second);
    gEspChamArrayHandles.clear();
    cache.clear();
}

// v5.1.1 perf: restore chams for one target only (keeps the target entry and its
// pinned rig/renderer handles so the next scan does not need to rebuild it).
static void RestoreTargetChams(Menu::EspPlayerTarget& t) {
    for (size_t i = 0; i < t.saved.size(); i++) {
        Menu::SavedRendMat& s = t.saved[i];
        void* rend = (i < t.rends.size()) ? t.rends[i] : s.rend;
        // origArr is a managed Material[] (not a UnityEngine.Object): never call IsAlive on it.
        // The gchandle keeps it pinned until after the restore call. The renderer wrapper is
        // pinned by t.rendHandles until after RestoreTargetChams returns.
        if (rend && s.origArr && IsAlivePinned(rend) && Rend_set_sharedMaterials.valid())
            CallI<void>(Rend_set_sharedMaterials, rend, s.origArr);
        if (s.origHandle) SafeGcHandleFree(s.origHandle);
        if (s.rendHandle) SafeGcHandleFree(s.rendHandle);
        s = Menu::SavedRendMat{};
    }
    t.saved.clear();
}

// v5.1.1: collect body renderers under a rig root by walking its Transform
// hierarchy (bounded). In known games this replaces a scene-wide
// FindObjectsOfType(Renderer) every 0.35s (thousands of renderers in big maps).
// v5.1.2: direct il2cpp calls inside the hierarchy walk (the transforms come from
// the live GameObject hierarchy, so no per-node /proc/self/maps validation) and
// tighter node/renderer caps.
static void CollectRigRendsByHierarchy(void* rootGo, std::vector<void*>& out) {
    out.clear();
    if (!rootGo || !cRenderer || !Comp_GetComponent.valid() || !Tr_get_childCount.valid() || !Tr_GetChild.valid()) return;
    const int kMaxTransforms = 360;
    const int kMaxRends = 48;
    if (!IsAlive(rootGo)) return;
    void* rootTr = GOTransform(rootGo);
    if (!rootTr) return;
    void* rendererType = TypeObj(cRenderer);
    if (!rendererType) return;
    std::vector<void*> stack;
    stack.reserve(64);
    stack.push_back(rootTr);
    int visited = 0;
    while (!stack.empty() && visited < kMaxTransforms && (int) out.size() < kMaxRends) {
        void* tr = stack.back();
        stack.pop_back();
        if (!tr) continue;
        visited++;
        void* r = CallI<void*>(Comp_GetComponent, tr, rendererType);
        if (r) {
            void* rklass = *reinterpret_cast<void**>(r);
            const char* rcn = (rklass && api.class_get_name) ? api.class_get_name(rklass) : nullptr;
            if (rcn && (strcmp(rcn, "SkinnedMeshRenderer") == 0 || strcmp(rcn, "MeshRenderer") == 0) &&
                Rend_get_enabled.valid() && CallI<bool>(Rend_get_enabled, r)) {
                void* rgo = Comp_get_gameObject.valid() ? CallI<void*>(Comp_get_gameObject, r) : nullptr;
                bool okName = true;
                if (rgo && Obj_get_name.valid()) {
                    void* sp = CallI<void*>(Obj_get_name, rgo);
                    if (sp && IsReadableAddress(sp, 0x14)) {
                        std::string nm = ReadStringRaw(sp);
                        if (nm.rfind("IIUni_", 0) == 0) okName = false;
                    }
                }
                if (okName) {
                    bool dup = false;
                    for (void* e : out) if (e == r) { dup = true; break; }
                    if (!dup) out.push_back(r);
                }
            }
        }
        int cn = CallI<int>(Tr_get_childCount, tr);
        if (cn > 64) cn = 64;
        for (int i = 0; i < cn; i++) {
            void* ch = CallI<void*>(Tr_GetChild, tr, i);
            if (ch && stack.size() < 1024) stack.push_back(ch);
        }
    }
}

void Menu::EnsureChamMaterials() {
    if (espChamMatHandles.size() < espChamMats.size())
        espChamMatHandles.resize(espChamMats.size(), 0);
    void* wantShader = GetChamShader();
    if (!espChamMats.empty() && wantShader && espChamShaderUsed == wantShader) {
        if (realNow < espNextMatCheck) return;
        espNextMatCheck = realNow + 2.f;
        bool ok = true;
        for (size_t i = 0; i < espChamMats.size(); i++) {
            void* m = espChamMats[i];
            bool alive = m && (espChamMatHandles[i] ? IsAlivePinned(m) : IsAlive(m));
            if (!alive) { ok = false; break; }
        }
        if (ok) return;
    }
    static float nextRetry = 0.f;
    if (espChamMats.empty() && nextRetry > 0.f && realNow < nextRetry) return;
    if (!espChamMats.empty()) {
        // Shader changed (e.g. fallback -> through-wall after gameplay shaders loaded):
        // drop cached arrays, destroy old bucket materials, release their pins and force
        // every tracked renderer to be reassigned.
        ClearEspChamArrayCache(espChamArrayCache);
        for (size_t i = 0; i < espChamMats.size(); i++) {
            if (espChamMats[i]) Destroy(espChamMats[i]);
            if (i < espChamMatHandles.size() && espChamMatHandles[i]) SafeGcHandleFree(espChamMatHandles[i]);
        }
        espChamMats.clear();
        espChamMatHandles.clear();
        espChamColorProps.clear();
        for (int i = 0; i < 8; i++) espBucketColValid[i] = false;
        espChamDirty = true;
    }
    espChamShaderUsed = wantShader;
    for (int i = 0; i < 8; i++) {
        void* m = CreateChamMaterialRaw();
        if (!m) break;
        espChamMats.push_back(m);
        espChamMatHandles.push_back(api.gchandle_new ? api.gchandle_new(m, true) : 0);
        espChamColorProps.push_back(PickColorProp(m));
    }
    if (!espChamMats.empty()) {
        espChamProbeLogged = false;
        espChamDirty = true;
    }
    if (!espChamProbeLogged && !espChamMats.empty()) {
        espChamProbeLogged = true;
        LogChamMaterialProbe(espChamMats[0], "esp");
        Log("esp chams: %zu bucket materials (shader='%s' throughWall=%d)",
            espChamMats.size(), ChamShaderNameRef().c_str(), ChamMaterialThroughWall() ? 1 : 0);
    }
    if (espChamMats.empty()) {
        nextRetry = realNow + 2.f;
        Log("esp chams: material creation failed (retrying in 2s)");
    }
}

void* Menu::GetChamArray(int bucket, int count) {
    if (count <= 0 || espChamMats.empty()) return nullptr;
    if (bucket < 0) bucket = 0;
    bucket %= (int) espChamMats.size();
    long long key = ((long long) bucket << 20) | (long long) count;
    auto it = espChamArrayCache.find(key);
    // Cached arrays are plain Il2CppArray (Material[]), not UnityEngine.Object; they are
    // pinned with a gchandle, so never run them through Object.op_Equality/IsAlive.
    if (it != espChamArrayCache.end() && it->second) return it->second;
    void* arr = api.array_new ? api.array_new(cMaterial, (size_t) count) : nullptr;
    if (!arr) return nullptr;
    void** data = ArrayData(arr);
    for (int i = 0; i < count; i++) data[i] = espChamMats[bucket];
    GcHandle handle = api.gchandle_new ? api.gchandle_new(arr, true) : 0;
    espChamArrayCache[key] = arr;
    gEspChamArrayHandles[key] = handle;
    return arr;
}

void Menu::RestoreEspChams() {
    for (auto& t : espPlayers) {
        if (!t.saved.empty()) RestoreTargetChams(t);
    }
    ClearEspChamArrayCache(espChamArrayCache);
    for (int i = 0; i < 8; i++) espBucketColValid[i] = false;
    espChamsApplied = false;
    espTargetsDirty = true;
    espNextColorUpdate = 0.f;
}

void Menu::ClearEspTargets() {
    for (auto& t : espPlayers) {
        RestoreTargetChams(t);
        if (t.rigHandle) SafeGcHandleFree(t.rigHandle);
        if (t.rootGoHandle) SafeGcHandleFree(t.rootGoHandle);
        if (t.rootTrHandle) SafeGcHandleFree(t.rootTrHandle);
        for (GcHandle h : t.rendHandles) if (h) SafeGcHandleFree(h);
        t.rendHandles.clear();
        t.rigHandle = 0;
        t.rootGoHandle = 0;
        t.rootTrHandle = 0;
    }
    espPlayers.clear();
    espTargetsDirty = true;
    espChamsApplied = false;
}

void Menu::ScanEspTargets(float now) {
    if (!cRenderer) return;
    espNextScan = now + (isGeneric ? 1.2f : 0.6f);
    if ((isGt && !gtRigCls) || (isAc && !acNetPlayerCls)) ScanAc();
    if (isTdib && (!tdibRigCls || !tdibPvpCls || !tdibMgrCls)) {
        if (realNow >= nextTdibScan) ScanTdib();
    }
    if (isDumb && (!dumbNpcCls || !dumbAvatarCls)) {
        if (realNow >= nextDumbScan) ScanDumb();
    }
    if (isKord && realNow >= nextKordScan) ScanKord();
    void* localRig = isGt ? GtLocalRig() : (isFg ? FgRig() :
                     (isTdib ? TdibLocalRig() : (isDumb ? DumbPlayer() :
                     (isKord ? (void*) KordLocalAvatar() :
                     (isGeneric && playerGO && IsAlive(playerGO) ? GOTransform(playerGO) : nullptr)))));
    if (isAc) localRig = AcLocalNetPlayer();
    Vector3 camPos = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
    float range = espRange > 1.f ? espRange : 90.f;
    auto isLocal = [&](void* rig) -> bool {
        if (!rig) return false;
        if (rig == localRig) return true;
        if (isAc) return AcNetIsLocal(rig);
        if (isGt && gtRigCls) {
            if (GetInstBool(rig, gtRigCls, "isOfflineVRRig", false)) return true;
            if (GetInstBool(rig, gtRigCls, "isMyPlayer", false)) return true;
        }
        if (isFg && fgRigCls) {
            if (GetInstBool(rig, fgRigCls, "isLocalRig", false)) return true;
        }
        if (isTdib) {
            if (tdibRigCls && GetInstBool(rig, tdibRigCls, "isLocalPlayer", false)) return true;
            void* mgr = TdibManager();
            if (mgr && tdibMgrCls) {
                void* lp = GetInstObject(mgr, tdibMgrCls, "LocalPlayer");
                if (lp && lp == rig) return true;
            }
        }
        if (isDumb) {
            void* dp = DumbPlayer();
            if (dp && rig == dp) return true;
            void* go = CompGameObject(rig);
            if (go) {
                std::string nm = NameOf(go);
                if (nm.find("Player Body") != std::string::npos ||
                    nm.find("Offline Avatar") != std::string::npos) return true;
            }
        }
        if (isKord) {
            // Svyaz.RealtimeAvatar local flags: <bwp> true, <bwo> (LocalPlayer) non-null,
            // or manager <bwt> pointing at this avatar. Only apply to actual avatar components.
            void* klass = *reinterpret_cast<void**>(rig);
            bool isAvatar = kordAvatarCls &&
                            (klass == kordAvatarCls ||
                             (api.class_is_assignable_from && api.class_is_assignable_from(kordAvatarCls, klass)));
            if (isAvatar) {
                if (rig == localRig) return true;
                if (GetInstBool(rig, kordAvatarCls, "<bwp>k__BackingField", false)) return true;
                void* lp = GetInstObject(rig, kordAvatarCls, "<bwo>k__BackingField");
                if (lp && IsAlive(lp)) return true;
                void* mgr = KordAvatarManager();
                if (mgr && kordAvatarMgrCls &&
                    GetInstObject(mgr, kordAvatarMgrCls, "<bwt>k__BackingField") == rig) return true;
            }
        }
        if (isGeneric) {
            void* g = CompGameObject(rig);
            if (g) {
                if (playerGO && IsAlive(playerGO)) {
                    void* t = GOTransform(g);
                    for (int d = 0; t && d < 16; d++) {
                        if (CompGameObject(t) == playerGO) return true;
                        t = GetParent(t);
                    }
                }
                std::string low = NameOf(g);
                for (char& ch : low) if (ch >= 'A' && ch <= 'Z') ch = (char) (ch - 'A' + 'a');
                if (low.rfind("iiuni_", 0) == 0) return true;
                if (low.find("localplayer") != std::string::npos ||
                    low.find("local player") != std::string::npos ||
                    low.find("localrig") != std::string::npos ||
                    low.find("local rig") != std::string::npos ||
                    low.find("myplayer") != std::string::npos ||
                    low.find("offline avatar") != std::string::npos ||
                    low.find("player body") != std::string::npos) return true;
            }
        }
        return false;
    };
    struct RigCand { void* rig = nullptr; bool local = false; };
    std::vector<RigCand> cands;
    auto pushCand = [&](void* rig) {
        if (!rig || !IsAlive(rig)) return;
        for (auto& c : cands) if (c.rig == rig) return;
        cands.push_back({rig, isLocal(rig)});
    };
    if (isGt && gtRigCls) {
        for (void* rig : FindObjectsOfType(gtRigCls)) pushCand(rig);
    } else if (isFg && fgRigCls) {
        for (void* rig : FindObjectsOfType(fgRigCls)) pushCand(rig);
    } else if (isAc && acNetPlayerCls) {
        for (void* np : FindObjectsOfType(acNetPlayerCls)) pushCand(np);
    } else if (isTdib) {
        // Prefer the networked PhotonVRPlayer avatar roots; fall back to ApeHandRig
        // components when the Photon player class is unavailable.
        if (tdibPvpCls) {
            for (void* pvp : FindObjectsOfType(tdibPvpCls)) pushCand(pvp);
        }
        if (cands.empty() && tdibRigCls) {
            for (void* rig : FindObjectsOfType(tdibRigCls)) pushCand(rig);
        }
    } else if (isDumb) {
        // GorillaNPC covers Capuchins / NPC bodies; NetAvatar covers networked players.
        if (dumbNpcCls) {
            for (void* npc : FindObjectsOfType(dumbNpcCls)) pushCand(npc);
        }
        if (dumbAvatarCls) {
            for (void* av : FindObjectsOfType(dumbAvatarCls)) pushCand(av);
        }
    } else if (isKord) {
        // Svyaz.RealtimeAvatar covers remote/local players; active Lurkers are also
        // highlighted as hostile targets (non-local so remotes never get skipped).
        if (kordAvatarCls) {
            for (void* av : FindObjectsOfType(kordAvatarCls)) pushCand(av);
        }
        if (kordLurkerCls) {
            for (void* lk : FindObjectsOfType(kordLurkerCls)) {
                if (!lk || !IsAlive(lk)) continue;
                void* lgo = CompGameObject(lk);
                if (lgo && ActiveSelf(lgo)) pushCand(lk);
            }
        }
    }
    std::vector<void*> allRends;
    if (isGeneric) {
        // Generic Unity IL2CPP fallback: no known player/avatar component. Discover
        // candidate character roots heuristically from the scene renderer list. This
        // is the only mode that still performs a scene-wide Renderer scan.
        allRends = cRenderer ? FindObjectsOfTypeUnfiltered(cRenderer) : std::vector<void*>{};
        auto lowerOf = [](std::string s) {
            for (char& ch : s) if (ch >= 'A' && ch <= 'Z') ch = (char) (ch - 'A' + 'a');
            return s;
        };
        auto hasAny = [](const std::string& s, std::initializer_list<const char*> keys) {
            for (const char* k : keys) if (s.find(k) != std::string::npos) return true;
            return false;
        };
        auto isCharName = [&](const std::string& s) {
            return hasAny(s, {"player", "character", "avatar", "humanoid", "enemy", "npc",
                              "monster", "creature", "remote", "target", "agent", "gorilla",
                              "soldier", "zombie", "guard", "citizen", "person", "goon",
                              "bot", "rig"});
        };
        void* camGo = camT ? CompGameObject(camT) : nullptr;
        auto isExcluded = [&](void* go) -> bool {
            if (!go || !IsAlive(go)) return true;
            if (playerGO && go == playerGO) return true;
            if (camGo && go == camGo) return true;
            std::string low = lowerOf(NameOf(go));
            if (low.rfind("iiuni_", 0) == 0) return true;
            if (hasAny(low, {"camera", "canvas", "hud", "ui_", "ui ", "uicanvas"})) return true;
            if (camGo && cTransform) {
                void* t = GOTransform(go);
                for (int d = 0; t && d < 64; d++) {
                    void* gg = CompGameObject(t);
                    if (gg == camGo) return true;
                    t = GetParent(t);
                }
            }
            if (playerGO && IsAlive(playerGO)) {
                void* t = GOTransform(go);
                for (int d = 0; t && d < 16; d++) {
                    void* gg = CompGameObject(t);
                    if (gg == playerGO) return true;
                    t = GetParent(t);
                }
            }
            return false;
        };
        auto rootOf = [&](void* rend, bool requireCharName) -> void* {
            if (!rend || !IsAlive(rend)) return nullptr;
            void* rgo = CompGameObject(rend);
            if (isExcluded(rgo)) return nullptr;
            void* tr = GOTransform(rgo);
            void* bestGo = nullptr;
            for (int d = 0; tr && d < 5; d++) {
                void* g = CompGameObject(tr);
                if (!g) break;
                if (g != rgo && isExcluded(g)) return nullptr;
                std::string low = lowerOf(NameOf(g));
                if (isCharName(low)) { bestGo = g; break; }
                tr = GetParent(tr);
            }
            if (!bestGo && !requireCharName) bestGo = rgo;
            return bestGo;
        };
        std::vector<void*> roots;
        auto addRoot = [&](void* go) {
            if (!go || !IsAlive(go) || roots.size() >= 256) return;
            for (void* r : roots) if (r == go) return;
            roots.push_back(go);
        };
        auto collectSkinned = [&](bool requireName) {
            for (void* r : allRends) {
                if (!r) continue;
                void* rk = *reinterpret_cast<void**>(r);
                const char* rcn = (rk && api.class_get_name) ? api.class_get_name(rk) : nullptr;
                if (!rcn || strcmp(rcn, "SkinnedMeshRenderer") != 0) continue;
                if (Rend_get_enabled.valid() && !CallI<bool>(Rend_get_enabled, r)) continue;
                void* go = rootOf(r, requireName);
                if (go) addRoot(go);
            }
        };
        auto collectNamedMeshes = [&]() {
            for (void* r : allRends) {
                if (!r) continue;
                void* rk = *reinterpret_cast<void**>(r);
                const char* rcn = (rk && api.class_get_name) ? api.class_get_name(rk) : nullptr;
                if (!rcn || strcmp(rcn, "MeshRenderer") != 0) continue;
                if (Rend_get_enabled.valid() && !CallI<bool>(Rend_get_enabled, r)) continue;
                void* go = rootOf(r, true);
                if (go) addRoot(go);
            }
        };
        if (genericEspMode == 1) {
            // Slow mode: every non-UI/non-local mesh root becomes a target (capped).
            for (void* r : allRends) {
                if (!r) continue;
                void* rk = *reinterpret_cast<void**>(r);
                const char* rcn = (rk && api.class_get_name) ? api.class_get_name(rk) : nullptr;
                if (!rcn || (strcmp(rcn, "SkinnedMeshRenderer") != 0 && strcmp(rcn, "MeshRenderer") != 0)) continue;
                if (Rend_get_enabled.valid() && !CallI<bool>(Rend_get_enabled, r)) continue;
                void* go = rootOf(r, false);
                if (go) addRoot(go);
                if (roots.size() >= 256) break;
            }
        } else {
            // Characters (Auto): skinned character roots with character-like names first,
            // then character-named MeshRenderers as a fallback.
            collectSkinned(true);
            if (roots.empty()) collectNamedMeshes();
        }
        // Drop roots that are descendants of another collected root (avoids duplicate chams).
        std::vector<void*> pruned;
        for (void* g : roots) {
            bool under = false;
            void* t = GOTransform(g);
            for (int d = 0; t && d < 32; d++) {
                void* parent = GetParent(t);
                if (!parent) break;
                void* pg = CompGameObject(parent);
                for (void* o : roots) if (o == pg) { under = true; break; }
                if (under) break;
                t = parent;
            }
            if (!under && pruned.size() < 256) pruned.push_back(g);
        }
        for (void* g : pruned) {
            void* tr = GOTransform(g);
            if (tr) pushCand(tr);
        }
        genericDiag.candidates = (int) cands.size();
        int locals = 0;
        for (auto& c : cands) if (c.local) locals++;
        genericDiag.localTargets = locals;
    }
    bool hasRemote = false;
    for (auto& c : cands) if (!c.local) { hasRemote = true; break; }
    size_t rendRejected = 0;

    auto pinnedAlive = [](void* o, GcHandle h) -> bool {
        return o && (h ? IsAlivePinned(o) : IsAlive(o));
    };
    auto freeTarget = [&](EspPlayerTarget& t) {
        RestoreTargetChams(t);
        if (t.rigHandle) SafeGcHandleFree(t.rigHandle);
        if (t.rootGoHandle) SafeGcHandleFree(t.rootGoHandle);
        if (t.rootTrHandle) SafeGcHandleFree(t.rootTrHandle);
        for (GcHandle h : t.rendHandles) if (h) SafeGcHandleFree(h);
        t.rendHandles.clear();
        t.rigHandle = 0;
        t.rootGoHandle = 0;
        t.rootTrHandle = 0;
    };

    auto computeTargetGeometry = [&](EspPlayerTarget& t, bool updateName) -> bool {
        Vector3 sum(0, 0, 0);
        int cnt = 0;
        bool camInside = false;
        float topY = -1e30f;
        if (!Rend_get_bounds.valid()) return false;
        for (size_t ri = 0; ri < t.rends.size(); ri++) {
            void* r = t.rends[ri];
            if (!r) continue;
            bool alive = (ri < t.rendHandles.size() && t.rendHandles[ri]) ? IsAlivePinned(r) : IsAlive(r);
            if (!alive) continue;
            Bounds b = CallI<Bounds>(Rend_get_bounds, r);
            if (!std::isfinite(b.center.x) || !std::isfinite(b.center.y) || !std::isfinite(b.center.z)) continue;
            sum += b.center;
            cnt++;
            float ey = std::fabs(b.extents.y);
            if (std::isfinite(ey) && b.center.y + ey > topY) topY = b.center.y + ey;
            if (std::fabs(camPos.x - b.center.x) <= b.extents.x + 0.08f &&
                std::fabs(camPos.y - b.center.y) <= b.extents.y + 0.08f &&
                std::fabs(camPos.z - b.center.z) <= b.extents.z + 0.08f)
                camInside = true;
        }
        bool trAlive = t.rootTr && (t.rootTrHandle ? IsAlivePinned(t.rootTr) : IsAlive(t.rootTr));
        Vector3 base = trAlive ? GetPositionUnchecked(t.rootTr) : PlayerPos();
        t.center = cnt ? sum / (float) cnt : base + Vector3(0, 1.15f, 0);
        t.centerOffset = t.center - base;
        if (topY > -1e20f) t.tagOffset = std::max(0.45f, std::min(4.0f, topY - t.center.y + 0.30f));
        if (updateName) {
            std::string nn = EspNameForRig(t.rig, t.rootGo);
            if (nn != t.name) {
                t.name = std::move(nn);
                t.tagMode = -1;
                t.tagMeter = -1;
            }
        }
        t.dist = Distance(t.center, camPos);
        return camInside;
    };

    // 1) Keep existing targets (and their bucket indices, GC pins and saved cham
    // materials) when they are still present, alive and in range.
    for (size_t i = 0; i < espPlayers.size();) {
        EspPlayerTarget& t = espPlayers[i];
        bool keep = t.rig && t.rootGo && t.rootTr &&
                    pinnedAlive(t.rig, t.rigHandle) && pinnedAlive(t.rootGo, t.rootGoHandle) &&
                    pinnedAlive(t.rootTr, t.rootTrHandle);
        bool candFound = false;
        bool candLocal = false;
        if (keep) {
            for (auto& c : cands) {
                if (c.rig == t.rig) { candFound = true; candLocal = c.local; break; }
            }
            if (!candFound) {
                // Solo/local fallback targets are not always part of the candidate class scan.
                if (t.local && !hasRemote) { candFound = true; candLocal = true; }
            }
            keep = candFound;
        }
        if (keep && candFound) {
            bool localNow = t.local || candLocal;
            if (localNow && !espSelfOn && hasRemote) keep = false;
            if (keep) t.local = localNow;
        }
        if (keep) {
            Vector3 rp = GetPositionUnchecked(t.rootTr);
            t.center = rp + t.centerOffset;
            t.dist = Distance(t.center, camPos);
            if (t.dist > range * 1.05f) keep = false;
        }
        if (!keep) {
            freeTarget(t);
            espPlayers.erase(espPlayers.begin() + i);
            espTargetsDirty = true;
            continue;
        }
        i++;
    }

    // 2) Add newly discovered rigs (appended so existing bucket colours stay stable).
    auto addTarget = [&](void* rig, bool localFlag) {
        if (!rig || !IsAlive(rig)) return;
        for (auto& p : espPlayers) if (p.rig == rig) return;
        // Animal Company's network player component lives on a different object than the
        // rendered avatar; resolve the avatar root so renderers are collected from it.
        void* go = (isAc && acNetPlayerCls) ? AcRigRootGo(rig) : nullptr;
        if (!go || !IsAlive(go)) go = CompGameObject(rig);
        if (!go || !IsAlive(go)) return;
        EspPlayerTarget t;
        t.rig = rig;
        t.rootGo = go;
        t.local = localFlag;
        t.rootTr = GOTransform(go);
        CollectRigRendsByHierarchy(go, t.rends);
        if (t.rends.empty()) { rendRejected++; return; }
        if (api.gchandle_new) {
            t.rendHandles.reserve(t.rends.size());
            for (void* r : t.rends) t.rendHandles.push_back(api.gchandle_new(r, true));
        } else {
            t.rendHandles.assign(t.rends.size(), 0);
        }
        t.nextRendRefresh = now + 10.f + (float) (espPlayers.size() % 3);
        bool camInside = computeTargetGeometry(t, true);
        // Robust local-rig detection: the first-person rig can be missing its isLocalRig
        // flag or sit right on top of the camera, and a ZTest-Always cham on it fills the
        // whole screen. Treat a rig as local when the camera is inside its hierarchy or
        // bounds, when its cam field points at the active camera, or when it is nearly
        // on top of the camera.
        bool localNow = t.local;
        if (!localNow && camT) {
            void* ctr = camT;
            for (int d = 0; ctr && d < 64; d++) {
                void* cgo = CompGameObject(ctr);
                if (cgo == go) { localNow = true; break; }
                ctr = GetParent(ctr);
            }
            if (!localNow && isFg && fgRigCls) {
                void* rc = GetInstObject(rig, fgRigCls, "cam");
                if (rc && (rc == camT || rc == cam)) localNow = true;
            }
        }
        if (!localNow && isGeneric) {
            std::string low = NameOf(go);
            for (char& ch : low) if (ch >= 'A' && ch <= 'Z') ch = (char) (ch - 'A' + 'a');
            if (low.find("localplayer") != std::string::npos ||
                low.find("local player") != std::string::npos ||
                low.find("localrig") != std::string::npos ||
                low.find("local rig") != std::string::npos ||
                low == "player" || low.find("player body") != std::string::npos ||
                low.find("offline avatar") != std::string::npos) localNow = true;
        }
        if (!localNow && camInside) localNow = true;
        if (!localNow && t.dist < 0.75f) localNow = true;
        t.local = localNow;
        if (t.dist > range) { freeTarget(t); rendRejected++; return; }
        if (localNow && !espSelfOn && hasRemote) { freeTarget(t); rendRejected++; return; }
        if (api.gchandle_new) {
            t.rigHandle = api.gchandle_new(rig, true);
            t.rootGoHandle = api.gchandle_new(go, true);
            if (t.rootTr) t.rootTrHandle = api.gchandle_new(t.rootTr, true);
        }
        espPlayers.push_back(std::move(t));
        espTargetsDirty = true;
    };
    for (auto& c : cands) {
        if (c.local && !espSelfOn && hasRemote) continue;
        addTarget(c.rig, c.local);
    }
    // Solo / empty-lobby fallback: highlight the local rig so the feature stays visibly testable.
    if (espPlayers.empty() && localRig) addTarget(localRig, true);

    // 3) Staggered per-target renderer/geometry refresh (cheap hierarchy walk, ~6s each)
    // and range/self pruning.
    for (size_t i = 0; i < espPlayers.size();) {
        EspPlayerTarget& t = espPlayers[i];
        bool kill = false;
        if (!t.rig || !pinnedAlive(t.rig, t.rigHandle) || !t.rootGo || !pinnedAlive(t.rootGo, t.rootGoHandle) ||
            !t.rootTr || !pinnedAlive(t.rootTr, t.rootTrHandle)) {
            kill = true;
        } else if (now >= t.nextRendRefresh) {
            t.nextRendRefresh = now + 10.f + (float) (i % 3);
            std::vector<void*> newRends;
            CollectRigRendsByHierarchy(t.rootGo, newRends);
            bool same = newRends.size() == t.rends.size();
            if (same) {
                for (size_t k = 0; k < newRends.size(); k++) {
                    if (newRends[k] != t.rends[k]) { same = false; break; }
                }
            }
            if (!same) {
                RestoreTargetChams(t);
                for (GcHandle h : t.rendHandles) if (h) SafeGcHandleFree(h);
                t.rendHandles.clear();
                t.rends = std::move(newRends);
                if (t.rends.empty()) {
                    kill = true;
                } else {
                    if (api.gchandle_new) {
                        t.rendHandles.reserve(t.rends.size());
                        for (void* r : t.rends) t.rendHandles.push_back(api.gchandle_new(r, true));
                    } else {
                        t.rendHandles.assign(t.rends.size(), 0);
                    }
                    computeTargetGeometry(t, true);
                    espTargetsDirty = true;
                }
            }
            if (!kill) {
                Vector3 rp = GetPositionUnchecked(t.rootTr);
                t.center = rp + t.centerOffset;
                t.dist = Distance(t.center, camPos);
            }
        } else {
            Vector3 rp = GetPositionUnchecked(t.rootTr);
            t.center = rp + t.centerOffset;
            t.dist = Distance(t.center, camPos);
        }
        if (!kill && t.dist > range * 1.05f) kill = true;
        if (!kill && t.local && !espSelfOn && hasRemote) kill = true;
        if (kill) {
            freeTarget(t);
            espPlayers.erase(espPlayers.begin() + i);
            espTargetsDirty = true;
            continue;
        }
        i++;
    }

    static size_t lastPlayers = (size_t) -1;
    static int lastRemote = -1;
    static size_t lastRends = (size_t) -1;
    static size_t lastCands = (size_t) -1;
    if (espPlayers.size() != lastPlayers || (hasRemote ? 1 : 0) != lastRemote ||
        allRends.size() != lastRends || cands.size() != lastCands) {
        lastPlayers = espPlayers.size();
        lastRemote = hasRemote ? 1 : 0;
        lastRends = allRends.size();
        lastCands = cands.size();
        Log("esp scan: players=%zu local=%p self=%d remote=%d cands=%zu sceneRends=%zu rejected=%zu",
            espPlayers.size(), localRig, espSelfOn ? 1 : 0, hasRemote ? 1 : 0, cands.size(),
            allRends.size(), rendRejected);
    }
}

void Menu::ApplyEspChams(float now) {
    EnsureChamMaterials();
    if (espChamMats.empty()) {
        if (espChamsApplied) RestoreEspChams();
        if (espChamState != 3) {
            espChamState = 3;
            Log("esp chams: no cham material available (markers/tracers only)");
            Notify("ESP: cham material unavailable - markers/tracers only", 2.4f);
        }
        return;
    }
    if (espChamColorProps.size() != espChamMats.size())
        espChamColorProps.resize(espChamMats.size(), nullptr);
    if (espColorMode == 2) espRainbowPhase = std::fmod(now * 0.12f, 1.f);
    float alpha = espAlpha < 0.05f ? 0.05f : (espAlpha > 1.f ? 1.f : espAlpha);

    // Throttled bucket material recolor (~15 Hz): per-frame material property
    // writes were a major per-frame cost when ESP was enabled.
    if (now >= espNextColorUpdate) {
        espNextColorUpdate = now + 0.066f;
        int nb = (int) espChamMats.size();
        if (nb > 8) nb = 8;
        for (size_t i = 0; i < espPlayers.size(); i++) {
            EspPlayerTarget& t = espPlayers[i];
            if (t.local) continue;
            int bucket = (int) (i & 7);
            if (bucket >= nb) continue;
            Color c = EspColorFor(bucket, t.dist, alpha);
            if (espBucketColValid[bucket] && !EspColorDiffers(espBucketColor[bucket], c)) continue;
            if ((size_t) bucket < espChamColorProps.size() && espChamColorProps[bucket])
                SetMatColorPropUnchecked(espChamMats[bucket], espChamColorProps[bucket], c);
            else
                SetMatColorUnchecked(espChamMats[bucket], espChamColorProps.size() > (size_t) bucket ? espChamColorProps[bucket] : nullptr, c);
            espBucketColor[bucket] = c;
            espBucketColValid[bucket] = true;
        }
    }

    // Renderer material swaps only happen when the target list, renderer lists or
    // cham materials actually changed. No per-frame sharedMaterials reads/allocations.
    if (!espTargetsDirty && !espChamDirty && espChamsApplied) return;
    if (espChamDirty) {
        for (auto& t : espPlayers) for (auto& s : t.saved) s.lastBucket = -1;
    }
    uint32_t gen = ++espChamGen;
    if (!gen) gen = ++espChamGen;
    int remoteTargets = 0, appliedRends = 0;
    for (size_t i = 0; i < espPlayers.size(); i++) {
        EspPlayerTarget& t = espPlayers[i];
        if (!t.rig || !(t.rigHandle ? IsAlivePinned(t.rig) : IsAlive(t.rig))) continue;
        if (t.local) continue;
        remoteTargets++;
        if (t.saved.size() != t.rends.size()) {
            t.saved.resize(t.rends.size());
            for (size_t k = 0; k < t.rends.size(); k++) {
                t.saved[k] = SavedRendMat{};
                t.saved[k].rend = t.rends[k];
                t.saved[k].lastBucket = -1;
            }
        }
        int bucket = (int) (i & 7);
        for (size_t k = 0; k < t.rends.size(); k++) {
            void* r = t.rends[k];
            if (!r) continue;
            bool rAlive = (k < t.rendHandles.size() && t.rendHandles[k]) ? IsAlivePinned(r) : IsAlive(r);
            if (!rAlive) continue;
            SavedRendMat& s = t.saved[k];
            s.rend = r;
            s.lastGen = gen;
            if (!s.origArr) {
                if (!Rend_get_sharedMaterials.valid() || !Rend_set_sharedMaterials.valid()) continue;
                void* arr = CallI<void*>(Rend_get_sharedMaterials, r);
                uint32_t n = ArrayLength(arr);
                if (!arr || n == 0) continue;
                s.origArr = arr;
                s.origHandle = api.gchandle_new ? api.gchandle_new(arr, true) : 0;
                s.lastCount = (int) n;
                s.lastBucket = -1;
            }
            if (s.lastCount <= 0) continue;
            appliedRends++;
            if (s.lastBucket != bucket) {
                void* chamArr = GetChamArray(bucket, s.lastCount);
                if (chamArr) {
                    CallI<void>(Rend_set_sharedMaterials, r, chamArr);
                    s.lastBucket = bucket;
                }
            }
        }
    }
    espTargetsDirty = false;
    espChamDirty = false;
    espChamsApplied = true;
    espNextColorUpdate = 0.f;
    int st = remoteTargets == 0 ? 0 : (appliedRends > 0 ? 1 : 2);
    if (st != espChamState || remoteTargets != espChamLastRemote) {
        // Log state transitions; only notify for the no-target/no-renderer cases so we
        // do not spam the notification every time a player walks in or out of range.
        if (st != espChamState) {
            Log("esp chams: state=%d remoteTargets=%d appliedRends=%d mats=%zu throughWall=%d shader='%s'",
                st, remoteTargets, appliedRends, espChamMats.size(),
                ChamMaterialThroughWall() ? 1 : 0, ChamShaderNameRef().c_str());
            if (st == 0) Notify("ESP: no other players in range - solo markers/tracers only", 2.6f);
            else if (st == 2) Notify("ESP: players found but no body renderers to cham", 2.6f);
        }
        espChamState = st;
        espChamLastRemote = remoteTargets;
    }
}

void Menu::UpdateESP(float now) {
    if (!espEnabled && !tracersEnabled && !espTagsOn && !gNetScanOn) return;

    Vector3 camPos(0, 0, 0), camFwd(0, 0, 1), camUp(0, 1, 0);
    Quaternion camRot(0, 0, 0, 1);
    bool camOk = camT && IsAlive(camT);
    if (camOk) {
        camPos = GetPositionUnchecked(camT);
        camFwd = GetForwardUnchecked(camT);
        camUp = GetUpUnchecked(camT);
        camRot = GetRotationUnchecked(camT);
    }
    espCamPosNow = camPos;
    espCamRotNow = camRot;
    espCamValidNow = camOk;

    bool playersOn = espEnabled || tracersEnabled || espTagsOn;
    if (playersOn) {
        if (now >= espNextScan) ScanEspTargets(now);
        // Cheap center update: root transform position + cached offset. Root wrappers are
        // pinned while tracked, so use the pinned liveness check and raw position getter
        // instead of full /proc/self/maps validation on every target every frame.
        for (size_t i = 0; i < espPlayers.size(); i++) {
            EspPlayerTarget& t = espPlayers[i];
            if (!t.rootTr) continue;
            bool trAlive = t.rootTrHandle ? IsAlivePinned(t.rootTr) : IsAlive(t.rootTr);
            if (!trAlive) continue;
            Vector3 rp = GetPositionUnchecked(t.rootTr);
            t.center = rp + t.centerOffset;
            t.dist = Distance(t.center, camPos);
        }
        if (espEnabled) ApplyEspChams(now);
        else if (espChamsApplied) RestoreEspChams();
    } else {
        if (espChamsApplied) RestoreEspChams();
        if (!espPlayers.empty()) ClearEspTargets();
    }

    if (gNetScanOn) {
        if (now >= gNetScanNext) ScanNetPrefabs(*this, now);
    } else if (!gNetPrefabs.empty()) {
        ClearNetPrefabs();
    }

    // v5.1.2: marker/tracer/tag transform + material writes are throttled to ~30 Hz.
    // Positions still look smooth in VR, while per-frame IL2CPP transform/material calls
    // and hidden-pool scans drop to a fraction of their previous cost.
    bool visualDue = now >= espNextVisualUpdate;
    if (!visualDue) return;
    espNextVisualUpdate = now + 0.033f;

    Vector3 start = camPos + camFwd * 0.25f - camUp * 0.2f;
    int usedM = 0, usedL = 0, usedT = 0;
    int nearestIdx = -1;
    float sizeMul = espSizeMult > 0.05f ? espSizeMult : 1.f;
    float alpha = espAlpha < 0.05f ? 0.05f : (espAlpha > 1.f ? 1.f : espAlpha);
    float tagRange = espTagRange > 1.f ? espTagRange : 60.f;
    auto tagColor = [](int mode, Color base) -> Color {
        switch (mode) {
            case 1: return Color(1.f, 1.f, 1.f, 1.f);
            case 2: return Color(0.35f, 1.00f, 0.45f, 1.f);
            case 3: return Color(1.00f, 0.30f, 0.30f, 1.f);
            case 4: return Color(1.00f, 0.92f, 0.25f, 1.f);
            case 5: return Color(0.30f, 0.95f, 1.00f, 1.f);
            default: return Color(base.r, base.g, base.b, 1.f);
        }
    };
    if (playersOn) {
        if (tracersEnabled && gtTracerNearest) {
            float bestD = 1e30f;
            for (size_t i = 0; i < espPlayers.size(); i++) {
                EspPlayerTarget& t = espPlayers[i];
                if (!t.rig || !(t.rigHandle ? IsAlivePinned(t.rig) : IsAlive(t.rig)) || t.local) continue;
                if (t.dist < bestD) { bestD = t.dist; nearestIdx = (int) i; }
            }
            if (nearestIdx < 0) {
                for (size_t i = 0; i < espPlayers.size(); i++) {
                    EspPlayerTarget& t = espPlayers[i];
                    if (!t.rig || !(t.rigHandle ? IsAlivePinned(t.rig) : IsAlive(t.rig))) continue;
                    if (t.dist < bestD) { bestD = t.dist; nearestIdx = (int) i; }
                }
            }
        }
        for (size_t i = 0; i < espPlayers.size(); i++) {
            EspPlayerTarget& t = espPlayers[i];
            if (!t.rig || !(t.rigHandle ? IsAlivePinned(t.rig) : IsAlive(t.rig))) continue;
            int bucket = (int) (i & 7);
            Color c = EspColorFor(bucket, t.dist, alpha);
            if (espEnabled) {
                float s = std::max(0.06f, std::min(0.42f, t.dist * 0.014f)) * sizeMul;
                SetMarker(usedM, t.center, s, c);
                usedM++;
            }
            if (tracersEnabled && (!gtTracerNearest || (int) i == nearestIdx)) {
                SetLine(usedL, start, t.center, c);
                usedL++;
            }
            if (espTagsOn && usedT < 32 && t.dist <= tagRange) {
                int meter = (int) (t.dist + 0.5f);
                if (meter != t.tagMeter || espTagMode != t.tagMode) {
                    char db[32];
                    snprintf(db, sizeof(db), "%.0fm", (double) meter);
                    std::string nm = t.name.empty() ? std::string("Player") : t.name;
                    if (espTagMode == 1) t.tagLabel = std::move(nm);
                    else if (espTagMode == 2) t.tagLabel = db;
                    else t.tagLabel = nm + "  [" + db + "]";
                    t.tagMeter = meter;
                    t.tagMode = espTagMode;
                }
                float off = t.tagOffset > 0.1f ? t.tagOffset : 0.75f;
                Vector3 tp = t.center;
                tp.y += off;
                SetTag(usedT, tp, t.tagLabel, tagColor(espTagColorMode, c));
                usedT++;
            }
            if (usedM >= 48 && usedL >= 48 && (!espTagsOn || usedT >= 32)) break;
        }
    }
    if (gNetScanOn) {
        for (size_t i = 0; i < gNetPrefabs.size(); i++) {
            NetPrefabTarget& t = gNetPrefabs[i];
            bool viewAlive = t.view && (t.viewHandle ? IsAlivePinned(t.view) : IsAlive(t.view));
            bool goAlive = t.go && (t.goHandle ? IsAlivePinned(t.go) : IsAlive(t.go));
            if (!viewAlive || !goAlive) continue;
            void* tr = GO_get_transform.valid() ? CallI<void*>(GO_get_transform, t.go) : nullptr;
            if (tr) {
                Vector3 p = GetPositionUnchecked(tr);
                if (std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z)) {
                    t.center = p;
                    t.dist = Distance(p, camPos);
                }
            }
            Color c = NetPrefabColor(i, t.mine, alpha);
            float s = std::max(0.05f, std::min(0.38f, t.dist * 0.012f)) * sizeMul;
            SetMarker(usedM, t.center, s, c);
            usedM++;
            SetLine(usedL, start, t.center, c);
            usedL++;
        }
    }
    for (int i = usedM; i < (int) markerPool.size(); i++) HideMarker(i);
    for (int i = usedL; i < (int) linePool.size(); i++) HideLine(i);
    for (int i = usedT; i < (int) tagPool.size(); i++) HideTag(i);
}

void Menu::ReleaseGrab() {
    if (grabbed.rb) {
        if (IsAlive(grabbed.rb)) RBSetIsKinematic(grabbed.rb, grabbed.wasKinematic);
        grabbed.rb = nullptr;
    }
}

void Menu::ClearSpawned() {
    for (void* go : spawnedObjs)
        if (go && IsAlive(go)) Destroy(go);
    spawnedObjs.clear();
}

void Menu::SpawnGunObject(bool platform, const RaycastHit* hit, Ray r) {
    Vector3 pos;
    if (hit) {
        pos = platform ? hit->point + Vector3(0, 0.06f, 0)
                       : hit->point + hit->normal * 0.4f;
    } else {
        pos = r.origin + r.direction * (platform ? 3.f : 4.f);
    }
    if (platform) {
        float psz = gunPlatSize > 0.1f ? gunPlatSize : 1.6f;
        SpawnCoolGunPlatform(pos, psz);
        return;
    }
    float csz = gunCubeSize > 0.02f ? gunCubeSize : 0.4f;
    Vector3 scale = Vector3(csz, csz, csz);
    void* go = CreatePrimitive(3); // Cube
    if (!go) return;
    if (Obj_set_name.valid()) CallI<void>(Obj_set_name, go, NewStringRaw("IIUni_Cube"));
    void* t = GOTransform(go);
    if (t) {
        SetPosition(t, pos);
        SetLocalScale(t, scale);
    }
    void* rend = GOGetComponent(go, cRenderer);
    if (rend) {
        Color c = HSVToRGB((float) ((tickCount * 37) % 360) / 360.f, 0.85f, 1.f);
        AssignOverlayMaterial(rend, c);
    }
    if (cRigidbody) {
        void* rb = AddComponent(go, cRigidbody);
        if (rb) {
            RBSetMass(rb, 1.f);
            RBSetDrag(rb, 0.f);
        }
    }
    spawnedObjs.push_back(go);
}

void Menu::EnsureGunLaser() {
    if (gunLineGo && !IsAlive(gunLineGo)) {
        gunLineGo = nullptr; gunLineLr = nullptr; gunLineMat = nullptr; gunLineActive = false;
    }
    if (!gunLineGo) {
        void* mat = CreateLineMaterial();
        if (mat) {
            void* go = CreatePrimitive(0);
            if (go) {
                if (Obj_set_name.valid()) CallI<void>(Obj_set_name, go, NewStringRaw("IIUni_GunLaser"));
                DontDestroyOnLoad(go);
                PinOverlayHandle(go);
                PinOverlayHandle(mat);
                void* col = GOGetComponent(go, cCollider);
                if (col) Destroy(col);
                void* rend = GOGetComponent(go, cRenderer);
                if (rend) Destroy(rend);
                void* lr = AddComponent(go, cLineRenderer);
                if (lr) {
                    CallI<void>(LR_set_useWorldSpace, lr, true);
                    CallI<void>(LR_set_positionCount, lr, 2);
                    CallI<void>(LR_set_startWidth, lr, 0.012f);
                    CallI<void>(LR_set_endWidth, lr, 0.004f);
                    CallI<void>(LR_set_material, lr, mat);
                    PinOverlayHandle(lr);
                    SetActive(go, false);
                    gunLineGo = go; gunLineLr = lr; gunLineMat = mat; gunLineActive = false;
                } else Destroy(go);
            }
        }
    }
    if (gunDotGo && !IsAlive(gunDotGo)) {
        gunDotGo = nullptr; gunDotRend = nullptr; gunDotMat = nullptr; gunDotActive = false;
    }
    if (!gunDotGo) {
        void* go = CreatePrimitive(0);
        if (go) {
            if (Obj_set_name.valid()) CallI<void>(Obj_set_name, go, NewStringRaw("IIUni_GunDot"));
            DontDestroyOnLoad(go);
            PinOverlayHandle(go);
            void* col = GOGetComponent(go, cCollider);
            if (col) Destroy(col);
            if (void* t = GOTransform(go)) SetLocalScale(t, Vector3(0.035f, 0.035f, 0.035f));
            gunDotGo = go;
            gunDotRend = GOGetComponent(go, cRenderer);
            PinOverlayHandle(gunDotRend);
            gunDotMat = AssignOverlayMaterial(gunDotRend, Color(1.f, 0.25f, 0.15f, 1.f));
            PinOverlayHandle(gunDotMat);
            gunDotActive = false;
            SetActive(go, false);
        }
    }
}

bool Menu::HasGunModOn() const {
    return gunLaserOn || gunTeleport || gunPlatform || gunCube || gunGrab || gunFreeze || gunDelete ||
           gunForce || gunExplode || gunScaleUp || gunScaleDown || gunPaint || gunDupe || gunLaunch ||
           gunZeroG || gunMagnet || gunFreezeRot || gunHeavy ||
           gunSpin || gunPull || gunPush || gunUnfreeze || gunAnchor || gunFlip || gunLevitate ||
           gunResetVel || gunMassless || gunRotate || gunSpark || gunVibrate || gunShock || gunImplode ||
           gunTrap || gunSmite;
}

// The blaster is only shown while at least one Gun mod is enabled. Opening the
// menu by itself must not spawn a first-person gun.
bool Menu::GunOutWanted() const { return HasGunModOn(); }

void Menu::EnsureGunVisual() {
    if (gunVisRoot && (!IsAlive(gunVisRoot) || !GOTransform(gunVisRoot))) {
        gunVisRoot = nullptr;
        gunFlashGo = nullptr;
        gunFlashMat = nullptr;
        gunFlashOn = false;
        gunVisOut = false;
        gunVisAccentMats.clear();
        gunVisCoreMats.clear();
    }
    if (gunFlashGo && (!IsAlive(gunFlashGo) || !GOTransform(gunFlashGo))) {
        gunFlashGo = nullptr;
        gunFlashMat = nullptr;
        gunFlashOn = false;
    }
    if (gunVisRoot) return;
    void* root = CreateEmptyGameObject("IIUni_GunVisual");
    if (!root) {
        static bool logged = false;
        if (!logged) { logged = true; Log("gun visual: CreateEmptyGameObject failed"); }
        return;
    }
    DontDestroyOnLoad(root);
    PinOverlayHandle(root);
    void* rootTr = GOTransform(root);
    if (!rootTr) { Destroy(root); return; }
    gunVisRoot = root;
    gunVisAccentMats.clear();
    gunVisCoreMats.clear();
    int parts = 0;
    // Lit body materials give the blaster real 3D shading; fall back to the URP unlit
    // overlay shader on builds that strip the lit shader. Accents stay unlit and pulse.
    const char* bodyShaderName = "Unlit";
    void* bodySh = nullptr;
    if (Shader_Find.valid()) {
        bodySh = CallS<void*>(Shader_Find, NewStringRaw("Universal Render Pipeline/Lit"));
        if (bodySh) bodyShaderName = "URP/Lit";
        if (!bodySh) {
            bodySh = CallS<void*>(Shader_Find, NewStringRaw("Universal Render Pipeline/Simple Lit"));
            if (bodySh) bodyShaderName = "URP/SimpleLit";
        }
    }
    if (!bodySh) { bodySh = GetOverlayShader(); bodyShaderName = "URP/Unlit"; }

    auto addPart = [&](int prim, Vector3 lpos, Vector3 lscale, Vector3 eulerDeg, Color col, int kind) {
        void* go = CreatePrimitive(prim);
        if (!go) return;
        if (Obj_set_name.valid()) CallI<void>(Obj_set_name, go, NewStringRaw("IIUni_GunPart"));
        PinOverlayHandle(go);
        void* colc = GOGetComponent(go, cCollider);
        if (colc) Destroy(colc);
        void* tr = GOTransform(go);
        if (tr) {
            SetParent(tr, rootTr);
            SetLocalPosition(tr, lpos);
            SetLocalRotation(tr, Euler(eulerDeg.x, eulerDeg.y, eulerDeg.z));
            SetLocalScale(tr, lscale);
        }
        void* rend = GOGetComponent(go, cRenderer);
        if (rend) {
            void* mat = nullptr;
            void* sh = (kind == 0 && bodySh) ? bodySh : GetOverlayShader();
            if (sh) {
                mat = NewMaterialWithShader(sh);
                if (mat) {
                    if (api.gchandle_new) api.gchandle_new(mat, true);
                    SetMatColor(mat, col);
                    if (kind == 0 && Mat_HasProperty.valid()) {
                        if (CallI<bool>(Mat_HasProperty, mat, PinnedString("_Metallic"))) SetMatFloat(mat, "_Metallic", 0.18f);
                        if (CallI<bool>(Mat_HasProperty, mat, PinnedString("_Smoothness"))) SetMatFloat(mat, "_Smoothness", 0.46f);
                    }
                    if (Rend_set_sharedMaterial.valid()) CallI<void>(Rend_set_sharedMaterial, rend, mat);
                    else { mat = nullptr; }
                }
            }
            if (!mat) mat = AssignOverlayMaterial(rend, col);
            if (kind == 1 && mat) gunVisAccentMats.push_back(mat);
            else if (kind == 2 && mat) gunVisCoreMats.push_back(mat);
        }
        parts++;
    };
    const Color darkBody(0.10f, 0.115f, 0.16f, 1.f);
    const Color body(0.15f, 0.175f, 0.24f, 1.f);
    const Color shroud(0.22f, 0.255f, 0.34f, 1.f);
    const Color metal(0.38f, 0.42f, 0.50f, 1.f);
    const Color barrel(0.27f, 0.30f, 0.39f, 1.f);
    const Color sight(0.48f, 0.52f, 0.62f, 1.f);
    const Color accentInit(0.45f, 0.65f, 1.0f, 1.f);
    const Color coreInit(0.85f, 0.93f, 1.f, 1.f);

    // Receiver, shroud and rear cap
    addPart(3, Vector3(0.f, 0.010f, 0.050f), Vector3(0.085f, 0.085f, 0.240f), Vector3(0, 0, 0), body, 0);
    addPart(3, Vector3(0.f, 0.062f, 0.075f), Vector3(0.065f, 0.038f, 0.210f), Vector3(0, 0, 0), shroud, 0);
    addPart(2, Vector3(0.f, 0.010f, -0.075f), Vector3(0.070f, 0.020f, 0.070f), Vector3(90, 0, 0), metal, 0);
    addPart(2, Vector3(0.f, 0.010f, -0.090f), Vector3(0.036f, 0.008f, 0.036f), Vector3(90, 0, 0), accentInit, 1);

    // Barrel stack + muzzle brake + glowing emitter
    addPart(2, Vector3(0.f, 0.028f, 0.235f), Vector3(0.062f, 0.135f, 0.062f), Vector3(90, 0, 0), barrel, 0);
    addPart(2, Vector3(0.f, 0.028f, 0.180f), Vector3(0.082f, 0.075f, 0.082f), Vector3(90, 0, 0), shroud, 0);
    addPart(2, Vector3(0.f, 0.028f, 0.365f), Vector3(0.095f, 0.030f, 0.095f), Vector3(90, 0, 0), metal, 0);
    addPart(2, Vector3(0.f, 0.028f, 0.397f), Vector3(0.050f, 0.008f, 0.050f), Vector3(90, 0, 0), coreInit, 2);

    // Under-barrel module + energy lens
    addPart(3, Vector3(0.f, -0.028f, 0.200f), Vector3(0.048f, 0.042f, 0.140f), Vector3(0, 0, 0), body, 0);
    addPart(0, Vector3(0.f, -0.028f, 0.272f), Vector3(0.032f, 0.032f, 0.020f), Vector3(0, 0, 0), accentInit, 1);

    // Energy strips along receiver sides + top rail + sights + side fins
    addPart(3, Vector3(0.0445f, 0.020f, 0.080f), Vector3(0.010f, 0.028f, 0.160f), Vector3(0, 0, 0), accentInit, 1);
    addPart(3, Vector3(-0.0445f, 0.020f, 0.080f), Vector3(0.010f, 0.028f, 0.160f), Vector3(0, 0, 0), accentInit, 1);
    addPart(3, Vector3(0.f, 0.085f, 0.090f), Vector3(0.016f, 0.010f, 0.150f), Vector3(0, 0, 0), coreInit, 2);
    addPart(3, Vector3(0.f, 0.095f, 0.170f), Vector3(0.012f, 0.026f, 0.018f), Vector3(0, 0, 0), sight, 0);
    addPart(3, Vector3(0.f, 0.112f, 0.170f), Vector3(0.008f, 0.008f, 0.008f), Vector3(0, 0, 0), coreInit, 2);
    addPart(3, Vector3(0.022f, 0.098f, -0.045f), Vector3(0.012f, 0.030f, 0.020f), Vector3(0, 0, 0), sight, 0);
    addPart(3, Vector3(-0.022f, 0.098f, -0.045f), Vector3(0.012f, 0.030f, 0.020f), Vector3(0, 0, 0), sight, 0);
    addPart(3, Vector3(0.047f, 0.058f, 0.020f), Vector3(0.012f, 0.030f, 0.060f), Vector3(0, 0, 0), metal, 0);
    addPart(3, Vector3(-0.047f, 0.058f, 0.020f), Vector3(0.012f, 0.030f, 0.060f), Vector3(0, 0, 0), metal, 0);

    // Grip, trigger guard, trigger, magazine with accent inlays
    addPart(3, Vector3(0.f, -0.115f, -0.035f), Vector3(0.062f, 0.160f, 0.075f), Vector3(16, 0, 0), darkBody, 0);
    addPart(3, Vector3(0.0325f, -0.105f, -0.052f), Vector3(0.008f, 0.090f, 0.030f), Vector3(16, 0, 0), accentInit, 1);
    addPart(3, Vector3(-0.0325f, -0.105f, -0.052f), Vector3(0.008f, 0.090f, 0.030f), Vector3(16, 0, 0), accentInit, 1);
    addPart(3, Vector3(0.f, -0.052f, 0.035f), Vector3(0.022f, 0.018f, 0.085f), Vector3(0, 0, 0), shroud, 0);
    addPart(3, Vector3(0.f, -0.032f, 0.028f), Vector3(0.012f, 0.034f, 0.018f), Vector3(-14, 0, 0), metal, 0);
    addPart(3, Vector3(0.f, -0.085f, 0.105f), Vector3(0.052f, 0.060f, 0.075f), Vector3(0, 0, 0), body, 0);
    addPart(3, Vector3(0.f, -0.085f, 0.145f), Vector3(0.030f, 0.034f, 0.008f), Vector3(0, 0, 0), accentInit, 1);

    // Muzzle flash (hidden until firing)
    {
        void* go = CreatePrimitive(0);
        if (go) {
            if (Obj_set_name.valid()) CallI<void>(Obj_set_name, go, NewStringRaw("IIUni_GunFlash"));
            void* colc = GOGetComponent(go, cCollider);
            if (colc) Destroy(colc);
            void* tr = GOTransform(go);
            if (tr) {
                SetParent(tr, rootTr);
                SetLocalPosition(tr, Vector3(0.f, 0.028f, 0.410f));
                SetLocalRotation(tr, Identity());
                SetLocalScale(tr, Vector3(0.09f, 0.09f, 0.13f));
            }
            void* rend = GOGetComponent(go, cRenderer);
            if (rend) gunFlashMat = AssignOverlayMaterial(rend, Color(1.f, 0.85f, 0.55f, 1.f));
            SetActive(go, false);
            gunFlashGo = go;
            gunFlashOn = false;
        }
    }
    SetActive(root, false);
    gunVisOut = false;
    gunVisBob = 0.f;
    gunRecoil = 0.f;
    Log("gun visual: built %d parts accent=%zu core=%zu flash=%p bodyShader=%s", parts,
        gunVisAccentMats.size(), gunVisCoreMats.size(), gunFlashGo, bodyShaderName);
}

void Menu::UpdateGunVisual(float rd) {
    if (rd < 0.f) rd = 0.f;
    if (rd > 0.1f) rd = 0.1f;
    bool want = GunOutWanted();
    if (!want) {
        if (gunVisOut) {
            if (gunVisRoot && IsAlive(gunVisRoot)) SetActive(gunVisRoot, false);
            gunVisOut = false;
        }
        gunRecoil = 0.f;
        if (gunFlashOn && gunFlashGo && IsAlive(gunFlashGo)) {
            SetActive(gunFlashGo, false);
            gunFlashOn = false;
        }
        return;
    }
    EnsureGunVisual();
    if (!gunVisRoot || !IsAlive(gunVisRoot)) return;
    if (!gunVisOut) {
        SetActive(gunVisRoot, true);
        gunVisOut = true;
        Log("gun visual: shown (open=%d mod=%d)", open ? 1 : 0, HasGunModOn() ? 1 : 0);
    }
    if (gunRecoil > 0.f) {
        gunRecoil -= rd * 6.8f;
        if (gunRecoil < 0.f) gunRecoil = 0.f;
    }
    gunVisBob += rd * (input.xrActive ? 1.9f : 2.6f);
    if (gunVisBob > 62.831853f) gunVisBob -= 62.831853f;

    Ray r = input.hasRay ? input.ray : CamRay();
    Vector3 fwd = Normalized(r.direction);
    if (Length(fwd) < 0.1f) fwd = (camT && IsAlive(camT)) ? Normalized(GetForward(camT)) : Vector3(0, 0, 1);
    if (Length(fwd) < 0.1f) fwd = Vector3(0, 0, 1);
    Vector3 upRef = (camT && IsAlive(camT)) ? GetUp(camT) : Vector3(0, 1, 0);
    if (std::fabs(Dot(fwd, upRef)) > 0.97f) upRef = Vector3(0, 0, 1);
    Quaternion aimQ = LookRotation(fwd, upRef);
    Vector3 right = Normalized(Cross(upRef, fwd));
    if (Length(right) < 0.1f) right = Vector3(1, 0, 0);
    float bobX = std::sin(gunVisBob) * (input.xrActive ? 0.0035f : 0.006f);
    float bobY = std::sin(gunVisBob * 2.f) * (input.xrActive ? 0.0025f : 0.004f);
    float sc = input.xrActive ? 0.62f : 0.70f;
    float recoilKick = gunRecoil * gunRecoil * (input.xrActive ? 0.045f : 0.075f);
    Vector3 offset;
    if (input.xrActive) {
        offset = right * (0.030f + bobX) + upRef * (-0.050f + bobY) + fwd * (0.045f - recoilKick);
    } else {
        offset = right * (0.210f + bobX) + upRef * (-0.175f + bobY) + fwd * (0.560f - recoilKick);
    }
    Vector3 rootPos = r.origin + offset;
    // Kick the muzzle up slightly while recoiling.
    Quaternion q = Mul(aimQ, Euler(-gunRecoil * 5.5f, gunRecoil * 1.8f * std::sin(gunVisBob * 0.5f), 0.f));
    void* tr = GOTransform(gunVisRoot);
    if (tr) {
        SetPosition(tr, rootPos);
        SetRotation(tr, q);
        SetLocalScale(tr, Vector3(sc, sc, sc));
    }
    gunMuzzlePos = rootPos + Rotate(q, Vector3(0.f, 0.028f * sc, 0.408f * sc));
    // Pulse accent materials with the active menu theme.
    float pulse = 0.78f + 0.22f * std::sin(realNow * 4.2f);
    Color acc = ColLerp(themeAccent, themeAccent2, 0.45f + 0.35f * std::sin(realNow * 2.1f));
    Color accOut(std::min(1.f, acc.r * pulse + 0.05f), std::min(1.f, acc.g * pulse + 0.05f),
                 std::min(1.f, acc.b * pulse + 0.05f), 1.f);
    Color coreOut(std::min(1.f, 0.72f + acc.r * 0.36f), std::min(1.f, 0.80f + acc.g * 0.30f),
                  std::min(1.f, 0.88f + acc.b * 0.20f), 1.f);
    for (void* m : gunVisAccentMats) if (m && IsAlive(m)) SetMatColor(m, accOut);
    for (void* m : gunVisCoreMats) if (m && IsAlive(m)) SetMatColor(m, coreOut);
    if (gunFlashGo && IsAlive(gunFlashGo)) {
        bool show = gunRecoil > 0.42f;
        if (show != gunFlashOn) {
            SetActive(gunFlashGo, show);
            gunFlashOn = show;
        }
        if (show) {
            float fs = 0.55f + gunRecoil * 0.95f;
            if (void* ft = GOTransform(gunFlashGo)) SetLocalScale(ft, Vector3(0.085f * fs, 0.085f * fs, 0.14f * fs));
            if (gunFlashMat && IsAlive(gunFlashMat)) {
                Color fc = ColLerp(Color(1.f, 0.92f, 0.62f, 1.f), accOut, 0.35f);
                SetMatColor(gunFlashMat, fc);
            }
        }
    }
}

void Menu::UpdateGunLaser() {
    bool show = gunLaserOn && !open && input.hasRay && gunVisOut;
    if (!show) {
        if (gunLineActive && gunLineGo && IsAlive(gunLineGo)) { SetActive(gunLineGo, false); gunLineActive = false; }
        if (gunDotActive && gunDotGo && IsAlive(gunDotGo)) { SetActive(gunDotGo, false); gunDotActive = false; }
        return;
    }
    EnsureGunLaser();
    if (!gunLineGo || !gunLineLr) return;
    Ray r = input.ray;
    RaycastHit hit{};
    bool hasHit = RaycastWorld(r, hit);
    Vector3 a = gunMuzzlePos;
    if (Length(a) < 0.001f) a = r.origin + r.direction * 0.05f;
    Vector3 b = hasHit ? hit.point : r.origin + r.direction * 8.f;
    if (!gunLineActive) { SetActive(gunLineGo, true); gunLineActive = true; }
    CallI<void>(LR_set_positionCount, gunLineLr, 2);
    CallI<void>(LR_SetPosition, gunLineLr, 0, a);
    CallI<void>(LR_SetPosition, gunLineLr, 1, b);
    CallI<void>(LR_set_startColor, gunLineLr, Color(1.f, 0.40f, 0.20f, 0.35f));
    CallI<void>(LR_set_endColor, gunLineLr, Color(1.f, 0.16f, 0.10f, 0.95f));
    if (gunLineMat && IsAlive(gunLineMat)) SetMatColor(gunLineMat, Color(1.f, 0.22f, 0.12f, 0.95f));
    if (gunDotGo) {
        if (hasHit) {
            if (!gunDotActive) { SetActive(gunDotGo, true); gunDotActive = true; }
            if (void* t = GOTransform(gunDotGo)) SetPosition(t, hit.point);
            if (gunDotMat && IsAlive(gunDotMat)) SetMatColor(gunDotMat, Color(1.f, 0.25f, 0.15f, 1.f));
        } else if (gunDotActive) {
            SetActive(gunDotGo, false);
            gunDotActive = false;
        }
    }
}

void Menu::GunTick() {
    if (gunMagnet) {
        if (open || !input.clickHeld) {
            gunMagnetRb = nullptr;
        } else {
            Ray r = input.hasRay ? input.ray : CamRay();
            if (!gunMagnetRb || !IsAlive(gunMagnetRb)) {
                gunMagnetRb = nullptr;
                RaycastHit hit{};
                if (RaycastWorld(r, hit)) {
                    void* col = ColliderFromHit(hit);
                    void* rb = col ? ColGetAttachedRigidbody(col) : nullptr;
                    if (rb && IsAlive(rb) && !(playerRb && rb == playerRb) && !IsPlayerObject(CompGameObject(rb))) {
                        gunMagnetRb = rb;
                        gunMagnetDist = std::max(1.0f, std::min(hit.distance, gunMagnetRange > 0.5f ? gunMagnetRange : 8.f));
                        RBSetIsKinematic(rb, false);
                    }
                }
            }
            if (gunMagnetRb && IsAlive(gunMagnetRb)) {
                Vector3 target = r.origin + r.direction * gunMagnetDist;
                Vector3 p = RBGetPosition(gunMagnetRb);
                Vector3 d = target - p;
                RBSetVelocity(gunMagnetRb, d * 9.f);
                RBWakeUp(gunMagnetRb);
            }
        }
    } else {
        gunMagnetRb = nullptr;
    }
    if (!gunGrab) {
        if (grabbed.rb) ReleaseGrab();
        return;
    }
    if (open || !input.clickHeld) {
        if (grabbed.rb) ReleaseGrab();
        return;
    }
    Ray r = input.hasRay ? input.ray : CamRay();
    if (!grabbed.rb) {
        RaycastHit hit{};
        if (RaycastWorld(r, hit)) {
            void* col = ColliderFromHit(hit);
            void* rb = col ? ColGetAttachedRigidbody(col) : nullptr;
            if (rb && IsAlive(rb) && !(playerRb && rb == playerRb) && !IsPlayerObject(CompGameObject(rb))) {
                grabbed.rb = rb;
                grabbed.wasKinematic = RBGetIsKinematic(rb);
                grabbed.dist = std::max(0.8f, std::min(hit.distance, 6.f));
                RBSetIsKinematic(rb, true);
            }
        }
    }
    if (grabbed.rb) {
        if (!IsAlive(grabbed.rb)) {
            grabbed.rb = nullptr;
            return;
        }
        Vector3 target = r.origin + r.direction * grabbed.dist;
        RBSetVelocity(grabbed.rb, Vector3(0, 0, 0));
        RBSetPosition(grabbed.rb, target);
        void* t = CompTransform(grabbed.rb);
        if (t) SetPosition(t, target);
    }
}

void Menu::HandleWorldClick() {
    Ray r = input.hasRay ? input.ray : CamRay();

    if (pendingBind) {
        if (!input.clickEdge) return;
        RaycastHit hit{};
        void* col = nullptr;
        if (RaycastWorld(r, hit)) col = ColliderFromHit(hit);
        if (col) {
            input.clickEdge = false;
            BindPlayerFromCollider(col);
        } else {
            Notify("Bind: point at a collider and click", 2.f);
        }
        return;
    }

    if (!input.clickEdge) return;
    bool did = false;
    gunLastDid = false;
    RaycastHit hit{};
    bool hasHit = RaycastWorld(r, hit);
    void* col = hasHit ? ColliderFromHit(hit) : nullptr;
    Log("world click: edge=1 o=(%.2f,%.2f,%.2f) d=(%.2f,%.2f,%.2f) hit=%d dist=%.2f col=%p",
        r.origin.x, r.origin.y, r.origin.z, r.direction.x, r.direction.y, r.direction.z,
        hasHit ? 1 : 0, hasHit ? hit.distance : -1.f, col);

    if (gunTeleport) {
        if (!playerGO || !IsAlive(playerGO)) {
            Notify("No player detected", 2.f);
        } else {
            Vector3 dest = hasHit ? hit.point + Vector3(0, 0.25f, 0) : r.origin + r.direction * 5.f;
            SetPlayerPos(dest);
            ZeroPlayerVelocity();
            hasLastPos = false;
        }
        did = true;
    }
    if (gunPlatform) {
        SpawnGunObject(true, hasHit ? &hit : nullptr, r);
        did = true;
    }
    if (gunCube) {
        SpawnGunObject(false, hasHit ? &hit : nullptr, r);
        did = true;
    }
    if (gunFreeze) {
        void* rb = col ? ColGetAttachedRigidbody(col) : nullptr;
        if (rb && IsAlive(rb) && !(playerRb && rb == playerRb) && !IsPlayerObject(CompGameObject(rb))) {
            bool already = false;
            for (auto& s : gunFrozenList) if (s.rb == rb) { already = true; break; }
            if (!already) {
                bool kin = RBGetIsKinematic(rb);
                if (!kin) {
                    RBSetVelocity(rb, Vector3(0, 0, 0));
                    if (RB_set_angularVelocity.valid()) RBSetAngularVelocity(rb, Vector3(0, 0, 0));
                    RBSetIsKinematic(rb, true);
                    gunFrozenList.push_back({rb, kin});
                }
            }
            did = true;
        }
    }
    if (gunDelete && col) {
        void* go = CompGameObject(col);
        if (go && IsAlive(go) && !IsPlayerObject(go) && !IsOurObject(go)) {
            Destroy(go);
            did = true;
        }
    }
    if (did) {
        input.clickEdge = false;
        gunLastDid = true;
        gunRecoil = 1.f;
        Haptic(0.35f, 0.04f);
    }
    if (input.clickEdge) GunModeClick(hasHit ? &hit : nullptr, (col && IsAlive(col)) ? col : nullptr, r);
    if (input.clickEdge && PunchFallbackClick(r)) { gunLastDid = true; gunRecoil = 1.f; return; }
}

bool Menu::PunchFallbackClick(Ray r) {
    bool active = fgPunchPowerMult > 1.001f || fgPunchRangeMult > 1.001f || fgPunchKnockdownMult > 1.001f ||
                  fgPunchLaunchMult > 1.001f || fgPunchVibeMult > 1.001f || fgOnePunch;
    if (!active) return false;
    RaycastHit hit{};
    if (!RaycastWorld(r, hit)) return false;
    float reach = 2.6f * fgPunchRangeMult;
    if (hit.distance > reach) return false;
    void* col = ColliderFromHit(hit);
    void* rb = col ? ColGetAttachedRigidbody(col) : nullptr;
    if (!rb || !IsAlive(rb) || (playerRb && rb == playerRb) || IsPlayerObject(CompGameObject(rb))) return false;
    RBSetIsKinematic(rb, false);
    RBWakeUp(rb);
    float mult = fgPunchPowerMult * fgPunchKnockdownMult * fgPunchLaunchMult;
    if (fgOnePunch) mult *= 30.f;
    Vector3 force = r.direction * (38.f * mult) + Vector3(0, 9.f * fgPunchLaunchMult, 0);
    RBAddForce(rb, force, 1);
    Haptic(std::min(1.f, 0.55f * fgPunchVibeMult), 0.06f);
    input.clickEdge = false;
    return true;
}

void Menu::GunModeClick(const RaycastHit* hit, void* col, Ray r) {
    bool active = gunForce || gunExplode || gunScaleUp || gunScaleDown || gunPaint || gunDupe ||
                  gunLaunch || gunZeroG || gunFreezeRot || gunHeavy ||
                  gunSpin || gunPull || gunPush || gunUnfreeze || gunAnchor || gunFlip ||
                  gunLevitate || gunResetVel || gunMassless || gunRotate || gunSpark || gunVibrate ||
                  gunShock || gunImplode || gunTrap || gunSmite;
    if (!active) return;
    Vector3 point = hit ? hit->point : r.origin + r.direction * 4.f;
    void* rb = col ? ColGetAttachedRigidbody(col) : nullptr;
    if (rb && (!IsAlive(rb) || (playerRb && rb == playerRb) || IsPlayerObject(CompGameObject(rb)))) rb = nullptr;
    bool did = false;

    if (gunForce && rb) {
        RBSetIsKinematic(rb, false);
        RBWakeUp(rb);
        float fm = (gunLaunchForce > 0.1f ? gunLaunchForce : 10.f) / 10.f;
        RBAddForce(rb, r.direction * (70.f * fm) + Vector3(0, 6.f, 0), 1);
        did = true;
    }
    if (gunExplode) {
        int n = 0;
        for (void* c : PhysicsOverlapSphere(point, 3.2f)) {
            if (!c || !IsAlive(c)) continue;
            void* erb = ColGetAttachedRigidbody(c);
            if (!erb || !IsAlive(erb) || (playerRb && erb == playerRb) || IsPlayerObject(CompGameObject(erb))) continue;
            RBSetIsKinematic(erb, false);
            RBWakeUp(erb);
            Vector3 d = RBGetPosition(erb) - point;
            float dist = Length(d);
            Vector3 dir = dist > 0.05f ? d / dist : Vector3(0, 1, 0);
            RBAddForce(erb, dir * (22.f + (3.2f - std::min(dist, 3.2f)) * 18.f) + Vector3(0, 8.f, 0), 1);
            if (++n >= 24) break;
        }
        did = true;
    }
    if ((gunScaleUp || gunScaleDown) && col) {
        void* t = CompTransform(col);
        if (t) {
            Vector3 s = GetLocalScale(t);
            float step = gunScaleStep > 1.01f ? gunScaleStep : 1.25f;
            float m = gunScaleUp ? step : (1.f / step);
            SetLocalScale(t, s * m);
            did = true;
        }
    }
    if (gunPaint && col) {
        void* go = CompGameObject(col);
        void* rend = go ? GOGetComponent(go, cRenderer) : nullptr;
        if (rend) {
            float h = (float) ((tickCount * 43) % 360) / 360.f;
            SetRendererColor(rend, HSVToRGB(h, 0.92f, 1.f));
            did = true;
        }
    }
    if (gunDupe && col) {
        void* go = CompGameObject(col);
        void* t = go ? GOTransform(go) : nullptr;
        if (go && t && IsAlive(go)) {
            Vector3 p = GetPosition(t) + Vector3(0, 0.3f, 0);
            int copies = gunDupeCount < 1 ? 1 : (gunDupeCount > 8 ? 8 : gunDupeCount);
            for (int ci = 0; ci < copies; ci++) {
                void* copy = InstantiateObjectAt(go, p + Vector3(0, 0.35f * (float) (ci & 1), 0.35f * (float) (ci >> 1)), GetRotation(t));
                if (copy) {
                    spawnedObjs.push_back(copy);
                    did = true;
                }
            }
        }
    }
    if (gunLaunch && rb) {
        RBSetIsKinematic(rb, false);
        RBWakeUp(rb);
        float fm = (gunLaunchForce > 0.1f ? gunLaunchForce : 10.f) / 10.f;
        RBAddForce(rb, r.direction * (55.f * fm) + Vector3(0, 45.f * fm, 0), 1);
        did = true;
    }
    if (gunZeroG && rb) {
        RBSetUseGravity(rb, false);
        RBSetIsKinematic(rb, false);
        RBWakeUp(rb);
        RBSetVelocity(rb, Vector3(0, 0, 0));
        did = true;
    }
    if (gunFreezeRot && rb) {
        RBSetFreezeRotation(rb, true);
        did = true;
    }
    if (gunHeavy && rb) {
        float m = RBGetMass(rb);
        RBSetMass(rb, (m > 0.01f ? m : 1.f) * 10.f);
        did = true;
    }
    float gpf = gunPushForce > 1.f ? gunPushForce : 15.f;
    if (gunSpin && rb) {
        RBSetIsKinematic(rb, false);
        RBWakeUp(rb);
        float sp = gunSpinPower > 0.5f ? gunSpinPower : 6.f;
        if (RB_set_angularVelocity.valid()) RBSetAngularVelocity(rb, Vector3(sp, sp * 0.7f, sp * 0.4f));
        did = true;
    }
    if (gunPull && rb) {
        RBSetIsKinematic(rb, false);
        RBWakeUp(rb);
        Vector3 d = (r.origin + r.direction * 2.5f) - RBGetPosition(rb);
        float dist = Length(d);
        Vector3 dir = dist > 0.05f ? d / dist : -r.direction;
        RBSetVelocity(rb, dir * gpf);
        did = true;
    }
    if (gunPush && rb) {
        RBSetIsKinematic(rb, false);
        RBWakeUp(rb);
        Vector3 d = RBGetPosition(rb) - r.origin;
        float dist = Length(d);
        Vector3 dir = dist > 0.05f ? d / dist : r.direction;
        RBSetVelocity(rb, dir * gpf);
        did = true;
    }
    if (gunUnfreeze && rb) {
        RBSetIsKinematic(rb, false);
        RBSetUseGravity(rb, true);
        RBWakeUp(rb);
        for (size_t i = 0; i < gunFrozenList.size();) {
            if (gunFrozenList[i].rb == rb) gunFrozenList.erase(gunFrozenList.begin() + (long) i);
            else i++;
        }
        did = true;
    }
    if (gunAnchor && rb) {
        RBSetVelocity(rb, Vector3(0, 0, 0));
        if (RB_set_angularVelocity.valid()) RBSetAngularVelocity(rb, Vector3(0, 0, 0));
        RBSetIsKinematic(rb, true);
        RBSetUseGravity(rb, false);
        RBSetFreezeRotation(rb, true);
        did = true;
    }
    if (gunFlip && col) {
        void* t = CompTransform(col);
        if (t) {
            Vector3 s = GetLocalScale(t);
            SetLocalScale(t, Vector3(-s.x, s.y, s.z));
            did = true;
        }
    }
    if (gunLevitate && rb) {
        RBSetIsKinematic(rb, false);
        RBSetUseGravity(rb, false);
        RBWakeUp(rb);
        RBSetVelocity(rb, Vector3(0, std::max(1.f, gpf * 0.5f), 0));
        did = true;
    }
    if (gunResetVel && rb) {
        RBSetVelocity(rb, Vector3(0, 0, 0));
        if (RB_set_angularVelocity.valid()) RBSetAngularVelocity(rb, Vector3(0, 0, 0));
        RBWakeUp(rb);
        did = true;
    }
    if (gunMassless && rb) {
        RBSetMass(rb, 0.05f);
        RBSetIsKinematic(rb, false);
        RBWakeUp(rb);
        did = true;
    }
    if (gunRotate && col) {
        void* t = CompTransform(col);
        if (t && Tr_get_eulerAngles.valid() && Tr_set_eulerAngles.valid()) {
            Vector3 e = CallI<Vector3>(Tr_get_eulerAngles, t);
            CallI<void>(Tr_set_eulerAngles, t, Vector3(e.x, e.y + 90.f, e.z));
            did = true;
        }
    }
    if (gunSpark) {
        if (cRigidbody) {
            int made = 0;
            for (int i = 0; i < 6; i++) {
                void* go = CreatePrimitive(0);
                if (!go) break;
                if (Obj_set_name.valid()) CallI<void>(Obj_set_name, go, NewStringRaw("IIUni_GunSpark"));
                void* t = GOTransform(go);
                float sc = 0.10f + 0.03f * (float) (i & 1);
                if (t) {
                    SetPosition(t, point + Vector3(0, 0.08f, 0));
                    SetLocalScale(t, Vector3(sc, sc, sc));
                }
                void* rend = GOGetComponent(go, cRenderer);
                if (rend) AssignCachedOverlayMaterial(rend, 1 + (i % 15), HSVToRGB((float) ((tickCount * 17 + i * 53) % 360) / 360.f, 0.95f, 1.f));
                void* srb = AddComponent(go, cRigidbody);
                if (srb) {
                    float a = (float) i * 1.047f;
                    RBSetMass(srb, 0.2f);
                    RBSetUseGravity(srb, false);
                    RBSetVelocity(srb, Vector3(std::cos(a) * 3.f, 2.f, std::sin(a) * 3.f));
                }
                funObjs.push_back(go);
                made++;
            }
            while (funObjs.size() > 70) {
                void* old = funObjs.front();
                funObjs.erase(funObjs.begin());
                if (old && IsAlive(old)) Destroy(old);
            }
            did = did || made > 0;
        }
    }
    if (gunVibrate && rb) {
        RBSetIsKinematic(rb, false);
        RBWakeUp(rb);
        float t = (float) tickCount;
        RBAddForce(rb, Vector3(std::sin(t * 12.9f) * gpf, std::cos(t * 7.3f) * gpf, std::sin(t * 3.7f) * gpf), 1);
        did = true;
    }
    if ((gunShock || gunImplode) && cRigidbody) {
        int n = 0;
        for (void* orb : FindObjectsOfType(cRigidbody)) {
            if (!orb || !IsAlive(orb) || RBGetIsKinematic(orb)) continue;
            if (playerRb && orb == playerRb) continue;
            void* go = CompGameObject(orb);
            if (!go || IsOurObject(go) || IsPlayerObject(go)) continue;
            Vector3 d = RBGetPosition(orb) - point;
            float dist = Length(d);
            if (dist > 5.f) continue;
            Vector3 dir = dist > 0.05f ? d / dist : Vector3(0, 1, 0);
            if (gunImplode) dir = dir * -0.6f;
            RBWakeUp(orb);
            RBAddForce(orb, dir * (gpf * (gunImplode ? 1.5f : 2.f)) + Vector3(0, 2.f, 0), 1);
            if (++n >= 24) break;
        }
        did = true;
    }
    if (gunTrap && cRigidbody) {
        int n = 0;
        for (void* orb : FindObjectsOfType(cRigidbody)) {
            if (!orb || !IsAlive(orb) || RBGetIsKinematic(orb)) continue;
            if (playerRb && orb == playerRb) continue;
            void* go = CompGameObject(orb);
            if (!go || IsOurObject(go) || IsPlayerObject(go)) continue;
            if (Distance(RBGetPosition(orb), point) > 4.f) continue;
            bool already = false;
            for (auto& s : gunFrozenList) if (s.rb == orb) { already = true; break; }
            if (already) continue;
            bool kin = RBGetIsKinematic(orb);
            RBSetVelocity(orb, Vector3(0, 0, 0));
            if (RB_set_angularVelocity.valid()) RBSetAngularVelocity(orb, Vector3(0, 0, 0));
            RBSetIsKinematic(orb, true);
            gunFrozenList.push_back({orb, kin});
            if (++n >= 20) break;
        }
        did = true;
    }
    if (gunSmite && rb) {
        RBSetIsKinematic(rb, false);
        RBSetUseGravity(rb, true);
        RBWakeUp(rb);
        RBAddForce(rb, Vector3(0, 400.f, 0) + r.direction * 30.f, 1);
        did = true;
    }
    if (did) {
        gunLastDid = true;
        input.clickEdge = false;
        gunRecoil = 1.f;
        Haptic(0.4f, 0.05f);
    }
}

void Menu::FireGunAtAim() {
    if (pendingBind) { Notify("Cancel Bind mode first", 2.f); PlayUiSound(SFX_ERROR); return; }
    bool anyInstant = gunTeleport || gunPlatform || gunCube || gunFreeze || gunDelete || gunForce || gunExplode ||
                      gunScaleUp || gunScaleDown || gunPaint || gunDupe || gunLaunch || gunZeroG ||
                      gunFreezeRot || gunHeavy ||
                      gunSpin || gunPull || gunPush || gunUnfreeze || gunAnchor || gunFlip ||
                      gunLevitate || gunResetVel || gunMassless || gunRotate || gunSpark || gunVibrate ||
                      gunShock || gunImplode || gunTrap || gunSmite ||
                      fgPunchPowerMult > 1.001f || fgPunchRangeMult > 1.001f || fgPunchKnockdownMult > 1.001f ||
                      fgPunchLaunchMult > 1.001f || fgPunchVibeMult > 1.001f || fgOnePunch;
    if (!anyInstant) {
        if (gunGrab || gunMagnet)
            Notify("Grab/Magnet: close menu and hold Trigger", 2.6f);
        else
            Notify("Turn on a Gun or Punch mod first", 2.6f);
        PlayUiSound(SFX_ERROR);
        return;
    }
    Ray prevRay = input.ray;
    bool prevHas = input.hasRay;
    bool prevHeld = input.clickHeld;
    bool prevEdge = input.clickEdge;
    input.ray = CamRay();
    input.hasRay = true;
    input.clickHeld = false;
    input.clickEdge = true;
    HandleWorldClick();
    input.ray = prevRay;
    input.hasRay = prevHas;
    input.clickHeld = prevHeld;
    input.clickEdge = prevEdge;
    if (gunLastDid) {
        gunRecoil = 1.f;
        Notify("GUN FIRED (center aim)", 1.4f);
        Haptic(0.55f, 0.06f);
    } else {
        Notify("Gun: nothing valid under center aim", 2.2f);
        PlayUiSound(SFX_ERROR);
    }
}

static std::vector<std::string> NetDefaultSpawnNames() {
    static const char* kDefaults[] = {"Cube", "Sphere", "Player", "Ball", "Grenade", "Platform", "Box", "Rock"};
    std::vector<std::string> v;
    v.reserve(8);
    for (const char* d : kDefaults) v.emplace_back(d);
    return v;
}

static void NetBuildSpawnNamesFromTargets(Menu& menu, bool notify) {
    NetEnsureKeys(false);
    std::vector<std::string> names;
    names.reserve(std::min<size_t>((size_t) kNetMaxSpawnNames, gNetPoolKeys.size() + gNetPrefabs.size() + 8));
    std::unordered_set<std::string> seen;
    auto addName = [&](const std::string& n) {
        if (n.empty() || names.size() >= (size_t) kNetMaxSpawnNames) return;
        if (!seen.insert(NetLower(n)).second) return;
        names.push_back(n);
    };
    // 1) Authoritative prefab keys from PhotonNetwork.PrefabPool / loaded catalogs
    //    (e.g. "Armory/JB_Pistol" style keys, sorted case-insensitively).
    for (const std::string& k : gNetPoolKeys) addName(k);
    // 2) Canonical scene-scan names (suffixes like " (2)" / "(Clone)" stripped),
    //    mapped onto the pool key when the pool uses path-style keys.
    for (const NetPrefabTarget& t : gNetPrefabs) {
        if (names.size() >= 96) break;
        if (t.name.empty()) continue;
        std::string matched = NetFindMatchingKey(t.name);
        addName(matched.empty() ? t.name : matched);
    }
    // 3) Common fallback names only when no real prefab keys were discovered;
    //    when a pool exists its keys are the only names worth trying.
    if (gNetPoolKeys.empty()) {
        for (const std::string& d : NetDefaultSpawnNames()) addName(d);
    }
    std::string cur;
    if (gNetSpawnIdx >= 0 && gNetSpawnIdx < (int) gNetSpawnNames.size()) cur = gNetSpawnNames[gNetSpawnIdx];
    gNetSpawnNames = std::move(names);
    gNetSpawnIdx = 0;
    if (!cur.empty()) {
        auto it = std::find(gNetSpawnNames.begin(), gNetSpawnNames.end(), cur);
        if (it == gNetSpawnNames.end()) {
            std::string mapped = NetFindMatchingKey(cur);
            if (!mapped.empty()) it = std::find(gNetSpawnNames.begin(), gNetSpawnNames.end(), mapped);
        }
        if (it != gNetSpawnNames.end()) gNetSpawnIdx = (int) (it - gNetSpawnNames.begin());
    }
    std::string list;
    for (size_t i = 0; i < gNetSpawnNames.size() && i < 24; i++) {
        if (i) list += ", ";
        list += gNetSpawnNames[i];
    }
    Log("net spawn list: %zu name(s) (poolKeys=%zu scanned=%zu): %s", gNetSpawnNames.size(), gNetPoolKeys.size(),
        gNetPrefabs.size(), list.c_str());
    if (notify) {
        char b[260];
        if (!gNetPoolKeys.empty())
            snprintf(b, sizeof(b), "Net Spawn list: %d prefab(s), %zu from prefab pool, target '%s'",
                     (int) gNetSpawnNames.size(), gNetPoolKeys.size(), menu.NetSpawnTargetName().c_str());
        else
            snprintf(b, sizeof(b), "Net Spawn list: %d prefab(s) (scanned + fallback), target '%s'",
                     (int) gNetSpawnNames.size(), menu.NetSpawnTargetName().c_str());
        menu.Notify(b, 3.2f);
        Log("%s", b);
    }
    menu.NetSpawnSyncMod();
}

static void* NetResolvePhotonNetwork() {
    void* pn = FindClass("Photon.Pun", "PhotonNetwork");
    if (!pn) pn = FindClass("", "PhotonNetwork");
    if (!pn) pn = FindClassAnywhere("PhotonNetwork");
    return pn;
}

static MethodRef NetFindSpawnMethod(void* pn, const char* name, int& argc) {
    argc = 5;
    MethodRef m = FindMethod(pn, name, {TS::String(), TS::Wildcard(), TS::Wildcard(), TS::Wildcard(), TS::Wildcard()}, false);
    if (m.valid()) return m;
    argc = 4;
    m = FindMethod(pn, name, {TS::String(), TS::Wildcard(), TS::Wildcard(), TS::Wildcard()}, false);
    if (m.valid()) return m;
    argc = 3;
    m = FindMethod(pn, name, {TS::String(), TS::Wildcard(), TS::Wildcard()}, false);
    if (m.valid()) return m;
    argc = 2;
    m = FindMethod(pn, name, {TS::String(), TS::Wildcard()}, false);
    if (m.valid()) return m;
    argc = 1;
    return FindMethod(pn, name, {TS::String()}, false);
}

std::string Menu::NetSpawnTargetName() const {
    if (gNetSpawnNames.empty()) return "Cube";
    int i = gNetSpawnIdx;
    if (i < 0 || i >= (int) gNetSpawnNames.size()) i = 0;
    return gNetSpawnNames[i];
}

int Menu::NetSpawnTargetCount() const { return (int) gNetSpawnNames.size(); }

void Menu::NetSpawnRefreshList() {
    NetEnsureKeys(true);
    ScanNetPrefabs(*this, realNow);
    NetBuildSpawnNamesFromTargets(*this, true);
    if (!gNetScanOn) ClearNetPrefabs();
}

void Menu::NetSpawnSyncMod() {
    if (gNetSpawnNames.empty()) gNetSpawnNames = NetDefaultSpawnNames();
    int n = (int) gNetSpawnNames.size();
    if (n <= 0) return;
    if (gNetSpawnIdx < 0 || gNetSpawnIdx >= n) gNetSpawnIdx = 0;
    if (Mod* m = FindMod("netspawn_target")) {
        m->values = gNetSpawnNames;
        m->cycleIndex = gNetSpawnIdx;
        m->dropdown = true;
    }
    if (ddOpenSlot >= 0) ClampDropdownScroll();
    uiDirtyText = true;
    uiDirtyLayout = true;
}

void Menu::NetSpawnSelectTarget(int idx) {
    if (gNetSpawnNames.empty()) {
        gNetSpawnNames = NetDefaultSpawnNames();
        gNetSpawnIdx = 0;
    }
    int n = (int) gNetSpawnNames.size();
    if (n <= 0) return;
    idx %= n;
    if (idx < 0) idx += n;
    gNetSpawnIdx = idx;
    if (Mod* m = FindMod("netspawn_target")) {
        m->values = gNetSpawnNames;
        m->cycleIndex = idx;
    }
    std::string s = "Net Spawn target: " + NetSpawnTargetName() + " (" + std::to_string(gNetSpawnIdx + 1) + "/" +
                    std::to_string(n) + ")";
    Notify(s, 2.2f);
    Log("%s", s.c_str());
    uiDirtyText = true;
}

void Menu::NetSpawnCycleTarget(int dir) {
    if (gNetSpawnNames.empty()) {
        NetSpawnRefreshList();
        return;
    }
    int n = (int) gNetSpawnNames.size();
    if (n <= 0) return;
    if (dir == 0) dir = 1;
    gNetSpawnIdx = ((gNetSpawnIdx + dir) % n + n) % n;
    if (Mod* m = FindMod("netspawn_target")) {
        m->values = gNetSpawnNames;
        m->cycleIndex = gNetSpawnIdx;
    }
    std::string s = "Net Spawn target: " + NetSpawnTargetName() + " (" + std::to_string(gNetSpawnIdx + 1) + "/" +
                    std::to_string(n) + ")";
    Notify(s, 2.2f);
    Log("%s", s.c_str());
    uiDirtyText = true;
}

void Menu::NetSpawnAt(int where, int kind) {
    if (gNetSpawnNames.empty()) NetSpawnRefreshList();
    std::string prefab = NetSpawnTargetName();
    void* pn = NetResolvePhotonNetwork();
    if (!pn) {
        Notify("Net Spawn: PhotonNetwork unavailable", 2.8f);
        Log("net spawn: PhotonNetwork class not found");
        PlayUiSound(SFX_ERROR);
        return;
    }
    const char* whereName = where == 0 ? "aim" : (where == 1 ? "front" : "feet");
    const char* mname = kind == 1 ? "InstantiateRoomObject" : (kind == 2 ? "InstantiateSceneObject" : "Instantiate");
    // If the selected entry is a scene/base name and the prefab pool knows a
    // full key for it (e.g. "Armory/JB_Pistol"), spawn with the real key.
    if (!gNetPoolKeys.empty()) {
        std::string resolved = NetFindMatchingKey(prefab);
        if (!resolved.empty() && resolved != prefab) {
            Log("net spawn: resolved '%s' -> prefab key '%s'", prefab.c_str(), resolved.c_str());
            prefab = resolved;
        }
    }
    // Pre-flight state checks give a useful message instead of an opaque
    // "Operation failed" exception from inside Photon.
    bool inRoom = false, isMaster = false;
    bool haveInRoom = NetReadBoolProp(pn, "get_InRoom", inRoom);
    bool haveMaster = NetReadBoolProp(pn, "get_IsMasterClient", isMaster);
    if (haveInRoom && !inRoom) {
        Notify("Net Spawn: not in a Photon room - join a private lobby first", 3.2f);
        Log("net spawn: aborted, InRoom=false (target='%s')", prefab.c_str());
        PlayUiSound(SFX_ERROR);
        return;
    }
    if (kind != 0 && haveMaster && !isMaster) {
        char b[180];
        snprintf(b, sizeof(b), "Net Spawn: %s needs Master Client", mname);
        Notify(b, 3.0f);
        Log("net spawn: aborted, %s requires master client (target='%s')", mname, prefab.c_str());
        PlayUiSound(SFX_ERROR);
        return;
    }
    int argc = 0;
    MethodRef m = NetFindSpawnMethod(pn, mname, argc);
    if (!m.valid() || !m.info || !api.runtime_invoke) {
        char b[180];
        snprintf(b, sizeof(b), "Net Spawn: PhotonNetwork.%s unavailable", mname);
        Notify(b, 2.8f);
        Log("net spawn: method %s not found (class=%p)", mname, pn);
        PlayUiSound(SFX_ERROR);
        return;
    }
    Ray r = CamRay();
    Vector3 pos{};
    if (where == 0) {
        RaycastHit hit{};
        bool hasHit = RaycastWorld(r, hit);
        pos = hasHit ? hit.point + hit.normal * 0.4f : r.origin + r.direction * 3.f;
    } else if (where == 1) {
        pos = r.origin + r.direction * 2.5f;
    } else {
        pos = PlayerPos() + Vector3(0.f, 0.4f, 0.f);
    }
    Quaternion rot = Identity();
    if (camT && IsAlive(camT)) rot = GetRotation(camT);
    void* str = NewStringRaw(prefab.c_str());
    if (!str) {
        Notify("Net Spawn: failed to allocate prefab name", 2.6f);
        return;
    }
    GcHandle strH = api.gchandle_new ? api.gchandle_new(str, true) : 0;
    uint8_t group = 0;
    void* data = nullptr;
    // IL2CPP runtime_invoke ABI: reference-type args (string, object[], Hashtable,
    // GameObject, ...) are passed as the raw object pointer; value-type args
    // (Vector3, Quaternion, byte, int, ...) are passed as a pointer to the value.
    void* a5[5] = {str, &pos, &rot, &group, data};
    void* a4[4] = {str, &pos, &rot, &group};
    void* a3[3] = {str, &pos, &rot};
    void* a2[2] = {str, &pos};
    void* a1[1] = {str};
    void** params = argc == 5 ? a5 : (argc == 4 ? a4 : (argc == 3 ? a3 : (argc == 2 ? a2 : a1)));
    void* exc = nullptr;
    void* ret = api.runtime_invoke(m.info, nullptr, params, &exc);
    if (strH) SafeGcHandleFree(strH);
    bool ok = exc == nullptr && ret != nullptr;
    std::string reason;
    if (!ok) reason = exc ? NetExceptionText(exc) : std::string("returned null");
    int spawnedViewId = -1;
    if (ok) {
        GcHandle h = api.gchandle_new ? api.gchandle_new(ret, true) : 0;
        gNetSpawned.push_back({ret, h});
        while (gNetSpawned.size() > 128) {
            if (gNetSpawned.front().handle) SafeGcHandleFree(gNetSpawned.front().handle);
            gNetSpawned.erase(gNetSpawned.begin());
        }
        if (gNetViewCls && gNetGetViewId.valid()) {
            void* spv = GOGetComponent(ret, gNetViewCls);
            if (spv) spawnedViewId = CallI<int>(gNetGetViewId, spv);
        }
    }
    char b[320];
    if (ok) {
        if (spawnedViewId >= 0)
            snprintf(b, sizeof(b), "Net Spawn OK: '%s' at %s (%s, viewID %d)", prefab.c_str(), whereName, mname,
                     spawnedViewId);
        else
            snprintf(b, sizeof(b), "Net Spawn OK: '%s' at %s (%s)", prefab.c_str(), whereName, mname);
    } else {
        snprintf(b, sizeof(b), "Net Spawn FAILED: '%s' at %s - %s", prefab.c_str(), whereName,
                 reason.empty() ? "unknown error" : reason.c_str());
    }
    Notify(b, ok ? 2.8f : 3.4f);
    Log("%s ret=%p exc=%p pos=(%.1f,%.1f,%.1f)%s%s", b, ret, exc, pos.x, pos.y, pos.z,
        reason.empty() ? "" : " reason=", reason.c_str());
    if (!ok) PlayUiSound(SFX_ERROR);
    uiDirtyText = true;
}

void Menu::NetSpawnClear() {
    void* pn = NetResolvePhotonNetwork();
    MethodRef mDestroy;
    if (pn && cGameObject) mDestroy = FindMethod(pn, "Destroy", {TS::Class(cGameObject)}, false);
    int netN = 0, localN = 0, failN = 0, skipped = 0;
    for (const NetSpawnedObj& e : gNetSpawned) {
        void* go = (e.handle && api.gchandle_get_target) ? api.gchandle_get_target(e.handle) : e.go;
        if (!go || !IsAlive(go)) {
            skipped++;
            if (e.handle) SafeGcHandleFree(e.handle);
            continue;
        }
        if (mDestroy.valid() && mDestroy.info && api.runtime_invoke) {
            void* p[1] = {go};
            void* exc = nullptr;
            api.runtime_invoke(mDestroy.info, nullptr, p, &exc);
            if (!exc) netN++;
            else {
                failN++;
                Log("net spawn clear: PhotonNetwork.Destroy('%s') failed: %s", NameOf(go).c_str(),
                    NetExceptionText(exc).c_str());
            }
        } else {
            Destroy(go);
            localN++;
        }
        if (e.handle) SafeGcHandleFree(e.handle);
    }
    gNetSpawned.clear();
    char b[220];
    if (netN > 0 || failN > 0) {
        if (failN > 0)
            snprintf(b, sizeof(b), "Net Spawn: destroyed %d object(s), %d failed (see log)", netN, failN);
        else
            snprintf(b, sizeof(b), "Net Spawn: destroyed %d spawned object(s)", netN);
    } else if (localN > 0) {
        snprintf(b, sizeof(b), "Net Spawn: destroyed %d locally (PhotonNetwork.Destroy missing)", localN);
    } else {
        snprintf(b, sizeof(b), "Net Spawn: 0 tracked objects to destroy");
    }
    Notify(b, 2.8f);
    Log("%s (local=%d failed=%d stale=%d)", b, localN, failN, skipped);
    uiDirtyText = true;
}

void Menu::NetSpawnSyncModeMods() {
    if (netSpawnWhere < 0) netSpawnWhere = 0;
    if (netSpawnWhere > 2) netSpawnWhere = 2;
    if (netSpawnKind < 0) netSpawnKind = 0;
    if (netSpawnKind > 2) netSpawnKind = 2;
    if (netPresetSlot < 0) netPresetSlot = 0;
    if (netPresetSlot > 2) netPresetSlot = 2;
    if (Mod* m = FindMod("netspawn_where")) m->cycleIndex = netSpawnWhere;
    if (Mod* m = FindMod("netspawn_kind")) m->cycleIndex = netSpawnKind;
    if (Mod* m = FindMod("netpreset_slot")) m->cycleIndex = netPresetSlot;
    uiDirtyText = true;
}

void Menu::NetSpawnInfo() {
    if (gNetSpawnNames.empty()) NetSpawnRefreshList();
    const char* whereName = netSpawnWhere == 0 ? "Aim" : (netSpawnWhere == 1 ? "In Front" : "At Feet");
    const char* kindName = netSpawnKind == 1 ? "Room Object" : (netSpawnKind == 2 ? "Scene Object" : "Instantiate");
    int n = (int) gNetSpawnNames.size();
    int idx = (n > 0 && gNetSpawnIdx >= 0 && gNetSpawnIdx < n) ? gNetSpawnIdx : 0;
    std::string s = "Net Spawn: target " + NetSpawnTargetName() + " (" + std::to_string(idx + 1) + "/" +
                    std::to_string(n) + ") | pos: " + whereName + " | kind: " + kindName;
    s += " | presets:";
    for (int i = 0; i < 3; i++) {
        s += " [" + std::to_string(i + 1) + "] ";
        if (!netPresets[i].valid) s += "empty";
        else s += netPresets[i].target;
    }
    Notify(s, 5.f);
    Log("net spawn info: %s", s.c_str());
}

void Menu::NetSpawnUseTarget() {
    if (gNetSpawnNames.empty()) NetSpawnRefreshList();
    if (gNetSpawnNames.empty()) {
        Notify("Net Spawn: no prefab targets available - press Rescan Prefabs", 2.8f);
        return;
    }
    NetSpawnSelectTarget(gNetSpawnIdx);
}

void Menu::NetPresetCycleSlot(int dir) {
    if (dir == 0) dir = 1;
    netPresetSlot = ((netPresetSlot + dir) % 3 + 3) % 3;
    UM::Store::SetOne("netpreset_slot", std::to_string(netPresetSlot));
    NetSpawnSyncModeMods();
    const NetSpawnPreset& p = netPresets[netPresetSlot];
    std::string s = "Spawn preset slot " + std::to_string(netPresetSlot + 1) + ": " +
                    (p.valid ? p.target : std::string("empty"));
    Notify(s, 2.2f);
    Log("%s", s.c_str());
}

void Menu::NetPresetSave() {
    if (gNetSpawnNames.empty()) NetSpawnRefreshList();
    int slot = netPresetSlot < 0 ? 0 : (netPresetSlot > 2 ? 2 : netPresetSlot);
    NetSpawnPreset& p = netPresets[slot];
    p.valid = true;
    p.target = NetSpawnTargetName();
    p.where = netSpawnWhere;
    p.kind = netSpawnKind;
    UM::Store::SetOne("netpreset_slot", std::to_string(slot));
    UM::Store::SetOne("netpreset" + std::to_string(slot),
                      std::to_string(p.where) + "|" + std::to_string(p.kind) + "|" + p.target);
    std::string s = "Preset " + std::to_string(slot + 1) + " saved: " + p.target;
    Notify(s, 2.4f);
    Log("net preset save: slot=%d target='%s' where=%d kind=%d", slot + 1, p.target.c_str(), p.where, p.kind);
}

void Menu::NetPresetLoad() {
    int slot = netPresetSlot < 0 ? 0 : (netPresetSlot > 2 ? 2 : netPresetSlot);
    const NetSpawnPreset& p = netPresets[slot];
    if (!p.valid || p.target.empty()) {
        Notify("Preset " + std::to_string(slot + 1) + " is empty - save one first", 2.4f);
        PlayUiSound(SFX_ERROR);
        return;
    }
    netSpawnWhere = p.where < 0 ? 0 : (p.where > 2 ? 2 : p.where);
    netSpawnKind = p.kind < 0 ? 0 : (p.kind > 2 ? 2 : p.kind);
    if (gNetSpawnNames.empty()) NetSpawnRefreshList();
    if (gNetSpawnNames.empty()) gNetSpawnNames = NetDefaultSpawnNames();
    int found = -1;
    for (size_t i = 0; i < gNetSpawnNames.size(); i++) {
        if (gNetSpawnNames[i] == p.target) { found = (int) i; break; }
    }
    if (found < 0) {
        std::string low = NetLower(p.target);
        for (size_t i = 0; i < gNetSpawnNames.size(); i++) {
            if (NetLower(gNetSpawnNames[i]) == low) { found = (int) i; break; }
        }
    }
    if (found < 0) {
        if ((int) gNetSpawnNames.size() >= kNetMaxSpawnNames) gNetSpawnNames.pop_back();
        gNetSpawnNames.push_back(p.target);
        found = (int) gNetSpawnNames.size() - 1;
    }
    gNetSpawnIdx = found;
    NetSpawnSyncMod();
    NetSpawnSyncModeMods();
    UM::Store::SetOne("netspawn_mode", std::to_string(netSpawnWhere) + "|" + std::to_string(netSpawnKind));
    std::string s = "Preset " + std::to_string(slot + 1) + " loaded: " + p.target + " (" +
                    std::to_string(found + 1) + "/" + std::to_string(gNetSpawnNames.size()) + ")";
    Notify(s, 2.6f);
    Log("net preset load: slot=%d target='%s' where=%d kind=%d", slot + 1, p.target.c_str(), netSpawnWhere, netSpawnKind);
}

void Menu::NetPresetSpawn() {
    int slot = netPresetSlot < 0 ? 0 : (netPresetSlot > 2 ? 2 : netPresetSlot);
    const NetSpawnPreset& p = netPresets[slot];
    if (!p.valid || p.target.empty()) {
        Notify("Preset " + std::to_string(slot + 1) + " is empty - save one first", 2.4f);
        PlayUiSound(SFX_ERROR);
        return;
    }
    NetPresetLoad();
    NetSpawnAt(netSpawnWhere, netSpawnKind);
}

void Menu::NetPresetClear() {
    int slot = netPresetSlot < 0 ? 0 : (netPresetSlot > 2 ? 2 : netPresetSlot);
    netPresets[slot] = NetSpawnPreset{};
    UM::Store::Remove("netpreset" + std::to_string(slot));
    Notify("Preset " + std::to_string(slot + 1) + " cleared", 2.0f);
    Log("net preset clear: slot=%d", slot + 1);
}

void Menu::NetPresetInfo() {
    std::string s = "Spawn presets (active slot " + std::to_string(netPresetSlot + 1) + "):";
    static const char* kWhere[] = {"Aim", "Front", "Feet"};
    static const char* kKind[] = {"Instantiate", "Room", "Scene"};
    for (int i = 0; i < 3; i++) {
        s += " | Slot " + std::to_string(i + 1) + ": ";
        const NetSpawnPreset& p = netPresets[i];
        if (!p.valid) s += "empty";
        else {
            int w = p.where < 0 ? 0 : (p.where > 2 ? 2 : p.where);
            int k = p.kind < 0 ? 0 : (p.kind > 2 ? 2 : p.kind);
            s += p.target + " (" + kWhere[w] + ", " + kKind[k] + ")";
        }
    }
    Notify(s, 5.f);
    Log("net preset info: %s", s.c_str());
}

// ---------------------------------------------------------------------------
// v4.3 game-lag prefab storm helpers
// ---------------------------------------------------------------------------
static bool NetLagPrefabSafe(const std::string& name) {
    if (name.empty()) return false;
    std::string lc = NetLower(name);
    static const char* kBad[] = {
            "player", "avatar", "rig", "camera", "canvas", "menu", "spawnpoint",
            "manager", "network", "controller", "local", "remote", "head", "body",
            "hand", "settings", "config", "gamemode", "scene", "logic", nullptr
    };
    for (int i = 0; kBad[i]; i++)
        if (lc.find(kBad[i]) != std::string::npos) return false;
    // UI objects are named "UI..." or contain "/UI"; reject short "ui" tokens.
    if (lc == "ui" || lc.rfind("ui_", 0) == 0 || lc.rfind("ui/", 0) == 0 ||
        lc.find("/ui") != std::string::npos || lc.find("_ui") != std::string::npos)
        return false;
    return true;
}

static void NetLagStormEnsureNames(Menu& menu) {
    NetEnsureKeys(false);
    if (gNetSpawnNames.empty()) {
        ScanNetPrefabs(menu, g_menu ? g_menu->realNow : 0.f);
        NetBuildSpawnNamesFromTargets(menu, false);
        if (!gNetScanOn) ClearNetPrefabs();
    }
}

int Menu::NetSpawnLagCandidates() {
    NetLagStormEnsureNames(*this);
    int n = 0;
    for (const std::string& s : gNetSpawnNames)
        if (NetLagPrefabSafe(s)) n++;
    return n;
}

static int NetLagStormDestroy(std::vector<NetSpawnedObj>& vec, void* pn, MethodRef mDestroy, size_t count) {
    int destroyed = 0;
    while (!vec.empty() && count-- > 0) {
        NetSpawnedObj e = vec.front();
        vec.erase(vec.begin());
        void* go = (e.handle && api.gchandle_get_target) ? api.gchandle_get_target(e.handle) : e.go;
        if (go && IsAlive(go)) {
            bool ok = false;
            if (mDestroy.valid() && mDestroy.info && api.runtime_invoke) {
                void* p[1] = {go};
                void* exc = nullptr;
                api.runtime_invoke(mDestroy.info, nullptr, p, &exc);
                ok = exc == nullptr;
            }
            if (!ok) Destroy(go);
            destroyed++;
        }
        if (e.handle) SafeGcHandleFree(e.handle);
    }
    (void) pn;
    return destroyed;
}

int Menu::NetSpawnLagStorm(const Vector3& pos, int count, int maxActive) {
    void* pn = NetResolvePhotonNetwork();
    if (!pn) return 0;
    bool inRoom = false;
    if (NetReadBoolProp(pn, "get_InRoom", inRoom) && !inRoom) return 0;
    NetLagStormEnsureNames(*this);
    std::vector<std::string> names;
    names.reserve(gNetSpawnNames.size());
    for (const std::string& s : gNetSpawnNames)
        if (NetLagPrefabSafe(s)) names.push_back(s);
    if (names.empty()) return 0;
    if (count < 1) count = 1;
    if (count > 12) count = 12;
    if (maxActive < 8) maxActive = 8;
    if (maxActive > 112) maxActive = 112;
    int argc = 0;
    MethodRef m = NetFindSpawnMethod(pn, "Instantiate", argc);
    if (!m.valid() || !m.info || !api.runtime_invoke) return 0;
    MethodRef mDestroy;
    if (cGameObject) mDestroy = FindMethod(pn, "Destroy", {TS::Class(cGameObject)}, false);
    int spawned = 0;
    Quaternion rot = Identity();
    uint8_t group = 0;
    for (int i = 0; i < count; i++) {
        while ((int) gLagStormSpawned.size() >= maxActive && !gLagStormSpawned.empty()) {
            NetLagStormDestroy(gLagStormSpawned, pn, mDestroy, 1);
        }
        const std::string& prefab = names[(size_t) (gLagStormSeq++) % names.size()];
        void* str = NewStringRaw(prefab.c_str());
        if (!str) break;
        GcHandle sh = api.gchandle_new ? api.gchandle_new(str, true) : 0;
        int seq = gLagStormSeq;
        Vector3 p = pos + Vector3(((seq % 5) - 2) * 0.35f, (seq % 3) * 0.25f,
                                  ((seq % 7) - 3) * 0.35f);
        uint8_t grp = group;
        void* data = nullptr;
        void* a5[5] = {str, &p, &rot, &grp, data};
        void* a4[4] = {str, &p, &rot, &grp};
        void* a3[3] = {str, &p, &rot};
        void* a2[2] = {str, &p};
        void* a1[1] = {str};
        void** params = argc == 5 ? a5 : (argc == 4 ? a4 : (argc == 3 ? a3 : (argc == 2 ? a2 : a1)));
        void* exc = nullptr;
        void* ret = api.runtime_invoke(m.info, nullptr, params, &exc);
        if (sh) SafeGcHandleFree(sh);
        if (exc || !ret) continue;
        GcHandle h = api.gchandle_new ? api.gchandle_new(ret, true) : 0;
        gLagStormSpawned.push_back({ret, h});
        spawned++;
    }
    return spawned;
}

int Menu::NetSpawnLagCleanup() {
    if (gLagStormSpawned.empty()) return 0;
    void* pn = NetResolvePhotonNetwork();
    MethodRef mDestroy;
    if (pn && cGameObject) mDestroy = FindMethod(pn, "Destroy", {TS::Class(cGameObject)}, false);
    return NetLagStormDestroy(gLagStormSpawned, pn, mDestroy, gLagStormSpawned.size());
}

bool Menu::NetPrefabScannerActive() const { return gNetScanOn; }

void Menu::ToggleNetPrefabScanner(bool on) {
    gNetScanOn = on;
    gNetScanNext = 0.f;
    if (auto* m = FindMod("netprefab")) m->enabled = on;
    if (auto* m = FindMod("gen_netprefab")) m->enabled = on;
    if (!on) {
        ClearNetPrefabs();
        gNetLastViews = gNetLastMarked = -1;
        if (!espEnabled && !tracersEnabled) overlayCleanupPending = true;
        Notify("Net Prefab Scanner OFF", 1.4f);
        return;
    }
    NetEnsureKeys(false);
    ScanNetPrefabs(*this, realNow);
    char b[220];
    if (!gNetViewCls) {
        snprintf(b, sizeof(b), "Net Prefab Scanner: PhotonView / NetworkObject not found");
    } else if (!gNetPoolKeys.empty()) {
        snprintf(b, sizeof(b), "Net Prefab Scanner ON: %zu in range, %zu prefab key(s)",
                 gNetPrefabs.size(), gNetPoolKeys.size());
    } else {
        snprintf(b, sizeof(b), "Net Prefab Scanner ON: %zu networked prefab(s) in range", gNetPrefabs.size());
    }
    Notify(b, 2.8f);
    Log("%s", b);
    if (gNetViewCls) NetBuildSpawnNamesFromTargets(*this, false);
}

void Menu::NetPrefabScanNow() {
    NetEnsureKeys(true);
    ScanNetPrefabs(*this, realNow);
    if (!gNetViewCls) {
        Notify("Net Prefab Scan: PhotonView unavailable", 2.6f);
        Log("net prefab scan: class unavailable");
        return;
    }
    int marked = (int) gNetPrefabs.size();
    Log("net prefab list: %d marked target(s) (views=%d, poolKeys=%zu)", marked, gNetLastViews,
        gNetPoolKeys.size());
    for (size_t i = 0; i < gNetPrefabs.size(); i++) {
        const NetPrefabTarget& t = gNetPrefabs[i];
        std::string matched = NetFindMatchingKey(t.name);
        char keyNote[200];
        if (!matched.empty() && NetLower(matched) != NetLower(t.name))
            snprintf(keyNote, sizeof(keyNote), " -> key '%s'", matched.c_str());
        else
            keyNote[0] = '\0';
        Log("net prefab[%zu]: '%s'%s viewID=%d mine=%d dist=%.1fm pos=(%.1f,%.1f,%.1f)",
            i, t.name.c_str(), keyNote, t.viewId, t.mine ? 1 : 0, t.dist, t.center.x, t.center.y, t.center.z);
    }
    char b[260];
    if (marked == 0) {
        if (!gNetPoolKeys.empty())
            snprintf(b, sizeof(b), "Net Prefab Scan: 0 in range (views=%d, %zu prefab key(s) cached)",
                     gNetLastViews, gNetPoolKeys.size());
        else
            snprintf(b, sizeof(b), "Net Prefab Scan: 0 in range (views=%d)", gNetLastViews);
    } else {
        snprintf(b, sizeof(b), "Net Prefab Scan: %d found - nearest '%s' %.1fm (viewID %d%s)",
                 marked, gNetPrefabs[0].name.c_str(), gNetPrefabs[0].dist, gNetPrefabs[0].viewId,
                 gNetPrefabs[0].mine ? ", mine" : "");
    }
    Notify(b, 3.2f);
    Log("%s", b);
    NetBuildSpawnNamesFromTargets(*this, false);
    if (!gNetScanOn) ClearNetPrefabs();
}

void Menu::ResetNetPrefabScanner() {
    gNetScanOn = false;
    gNetScanNext = 0.f;
    ClearNetPrefabs();
    gNetLastViews = gNetLastMarked = -1;
    gNetKeysScanned = false;
    gNetPoolKeys.clear();
    gNetKeyPrefixes.clear();
    if (auto* m = FindMod("netprefab")) m->enabled = false;
    if (auto* m = FindMod("gen_netprefab")) m->enabled = false;
}

} // namespace UM

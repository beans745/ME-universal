#include "UniversalMenu.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

// ===========================================================================
// Universal cosmetic backend (v4.3)
//
// Auto-detects the game's own cosmetic system using version-agnostic IL2CPP
// reflection and drives it through the game's wear/equip/unlock APIs:
//   - Gorilla Tag: GorillaNetworking.CosmeticsController
//   - Photon.VR (The Day It Began etc.): PhotonVRManager cosmetics dictionary
//   - Fearing Gorilla: Rig equipped*/preview* slots + Rig.kob(...)
//   - Any other Unity IL2CPP game: scans loaded classes for cosmetic/wardrobe/
//     outfit types, catalog getters and Wear/Equip/Set/Unlock style methods.
//
// Nothing here touches purchase/buy/delete methods. Every write is guarded by
// readable-memory checks and managed exceptions are detected via runtime_invoke.
// ===========================================================================

namespace UM {
namespace {

// ---------------------------------------------------------------------------
// basic managed helpers
// ---------------------------------------------------------------------------
void* CClassOf(void* obj) { return (obj && IsReadableAddress(obj, 8)) ? *reinterpret_cast<void**>(obj) : nullptr; }

const char* CClsName(void* cls) {
    return (cls && api.class_get_name) ? api.class_get_name(cls) : nullptr;
}

std::string CFullName(void* cls) {
    if (!cls) return "?";
    const char* ns = api.class_get_namespace ? api.class_get_namespace(cls) : nullptr;
    const char* nm = api.class_get_name ? api.class_get_name(cls) : nullptr;
    return std::string(ns && *ns ? ns : "") + (ns && *ns ? "." : "") + (nm ? nm : "?");
}

void* CClassByName(const char* ns, const char* name) {
    void* c = FindClass(ns, name);
    if (!c) c = FindClassAnywhere(name);
    return c;
}

bool CReadable(const void* p, size_t n) { return p && IsReadableAddress(p, n); }

struct CPins {
    std::vector<GcHandle> hs;
    ~CPins() {
        for (GcHandle h : hs) SafeGcHandleFree(h);
        hs.clear();
    }
    CPins() = default;
    CPins(const CPins&) = delete;
    CPins& operator=(const CPins&) = delete;
    void* add(void* o) {
        if (!o) return nullptr;
        if (api.gchandle_new) {
            GcHandle h = api.gchandle_new(o, true);
            if (h) hs.push_back(h);
        }
        return o;
    }
    void* str(const char* s) { return add(NewStringRaw(s ? s : "")); }
};

bool CUnboxBool(void* boxed, bool def = false) {
    if (!boxed) return def;
    void* u = Unbox(boxed);
    if (!u) return def;
    return *reinterpret_cast<uint8_t*>(u) != 0;
}

int CUnboxInt(void* boxed, int def = 0) {
    if (!boxed) return def;
    void* u = Unbox(boxed);
    if (!u) return def;
    int32_t v = 0;
    memcpy(&v, u, sizeof(v));
    return (int) v;
}

bool CIsStringObj(void* o) {
    if (!CReadable(o, 0x14)) return false;
    void* k = CClassOf(o);
    if (!CReadable(k, 0x10)) return false;
    const char* n = CClsName(k);
    return n && strcmp(n, "String") == 0;
}

int CFieldKind(const void* f) {
    if (!f || !api.field_get_type) return -1;
    return ParseType(api.field_get_type(f)).kind;
}

// Reads an 8-byte managed reference field only when the declared field type
// is actually a reference type. Value-type/struct fields are never copied
// into a pointer-sized buffer (that would overrun the buffer).
bool CReadRefField(void* obj, const void* field, void*& out) {
    out = nullptr;
    if (!obj || !field) return false;
    int k = CFieldKind(field);
    if (k != 0x0e && k != 0x12 && k != 0x14 && k != 0x15 && k != 0x1c && k != 0x1d)
        return false;
    return GetInstanceFieldRaw(obj, field, &out, sizeof(out)) && out != nullptr;
}

std::string CReadInstStr(void* obj, const void* field) {
    if (!obj || !field) return "";
    if (CFieldKind(field) != 0x0e) return "";
    void* sp = nullptr;
    if (!GetInstanceFieldRaw(obj, field, &sp, sizeof(sp)) || !sp) return "";
    if (!CReadable(sp, 0x14)) return "";
    std::string s = ReadStringRaw(sp);
    if (s.size() > 160) s.resize(160);
    return s;
}

std::string CReadFieldStr(void* obj, void* cls, const char* name) {
    if (!obj || !cls || !name) return "";
    return CReadInstStr(obj, FindField(cls, name));
}

bool CReadFieldBool(void* obj, void* cls, const char* name, bool def = false) {
    if (!obj || !cls || !name) return def;
    void* f = FindField(cls, name);
    if (!f || CFieldKind(f) != 0x02) return def;
    uint8_t v = 0;
    if (!GetInstanceFieldRaw(obj, f, &v, sizeof(v))) return def;
    return v != 0;
}

// Resolve a numeric enum value to its literal field name (e.g. CosmeticSlot.Head).
std::string CEnumName(const void* field, int val) {
    if (!field || !api.field_get_type || !api.class_get_fields) return "";
    TypeInfo ti = ParseType(api.field_get_type(field));
    if (!ti.klass) return "";
    void* iter = nullptr;
    const void* f = nullptr;
    while ((f = api.class_get_fields(ti.klass, &iter))) {
        const char* fn = api.field_get_name ? api.field_get_name(f) : nullptr;
        if (!fn || !*fn || strcmp(fn, "value__") == 0) continue;
        TypeInfo ft = ParseType(api.field_get_type(f));
        if (ft.kind != 0x08 && ft.kind != 0x11 && ft.kind != 0x05 && ft.kind != 0x06 && ft.kind != 0x07)
            continue;
        int32_t v = 0;
        GetStaticFieldRaw(f, &v, sizeof(v));
        if (v == val) return fn;
    }
    return "";
}

bool CWriteInstStr(void* obj, const void* field, const std::string& val) {
    if (!obj || !field) return false;
    void* sp = NewStringRaw(val.c_str());
    if (!sp) return false;
    return SetInstanceFieldRaw(obj, field, &sp, sizeof(sp));
}

// ---------------------------------------------------------------------------
// packed reflection invoker: packs string/bool/int/object args according to the
// method's real parameter types, then calls il2cpp_runtime_invoke.
// ---------------------------------------------------------------------------
enum CArgKind { CARG_STR = 0, CARG_BOOL, CARG_INT, CARG_OBJ, CARG_VAL };

struct CArg {
    int kind = CARG_STR;
    std::string s;
    bool b = false;
    int i = 0;
    void* o = nullptr;
    static CArg Str(const std::string& v) { CArg a; a.kind = CARG_STR; a.s = v; return a; }
    static CArg Bool(bool v) { CArg a; a.kind = CARG_BOOL; a.b = v; return a; }
    static CArg Int(int v) { CArg a; a.kind = CARG_INT; a.i = v; return a; }
    static CArg Obj(void* v) { CArg a; a.kind = CARG_OBJ; a.o = v; return a; }
    // Raw value-type data pointer (for structs stored inline in managed arrays):
    // passed through untouched as the argument address.
    static CArg Val(void* raw) { CArg a; a.kind = CARG_VAL; a.o = raw; return a; }
};

bool CCall(const MethodRef& m, void* self, const std::vector<CArg>& args,
           bool* okOut = nullptr, void** retOut = nullptr) {
    if (okOut) *okOut = false;
    if (retOut) *retOut = nullptr;
    if (!m.valid() || !m.info || !api.runtime_invoke) return false;
    uint32_t pc = api.method_get_param_count ? api.method_get_param_count(m.info) : (uint32_t) args.size();
    if (pc != args.size() || pc > 8) return false;
    CPins pins;
    uint64_t valBuf[8] = {};
    void* pv[8] = {};
    for (uint32_t i = 0; i < pc; i++) {
        const void* pt = api.method_get_param ? api.method_get_param(m.info, i) : nullptr;
        TypeInfo ti = ParseType(pt);
        int kind = ti.kind;
        const CArg& a = args[i];
        switch (a.kind) {
            case CARG_STR: {
                if (kind != 0x0e && kind != 0x12 && kind != 0x1c && kind != 0x13 && kind != 0x1e)
                    return false;
                void* s = pins.str(a.s.c_str());
                if (!s) return false;
                pv[i] = s;
                break;
            }
            case CARG_BOOL: {
                if (kind == 0x02) {
                    uint8_t b = a.b ? 1 : 0;
                    memcpy(&valBuf[i], &b, 1);
                    pv[i] = &valBuf[i];
                } else if (kind == 0x08) {
                    int32_t v = a.b ? 1 : 0;
                    memcpy(&valBuf[i], &v, 4);
                    pv[i] = &valBuf[i];
                } else if (kind == 0x05) {
                    uint8_t b = a.b ? 1 : 0;
                    memcpy(&valBuf[i], &b, 1);
                    pv[i] = &valBuf[i];
                } else {
                    return false;
                }
                break;
            }
            case CARG_INT: {
                if (kind == 0x08) {
                    int32_t v = a.i;
                    memcpy(&valBuf[i], &v, 4);
                    pv[i] = &valBuf[i];
                } else if (kind == 0x02) {
                    uint8_t b = a.i ? 1 : 0;
                    memcpy(&valBuf[i], &b, 1);
                    pv[i] = &valBuf[i];
                } else if (kind == 0x05) {
                    uint8_t b = (uint8_t) a.i;
                    memcpy(&valBuf[i], &b, 1);
                    pv[i] = &valBuf[i];
                } else if (kind == 0x0c) {
                    float f = (float) a.i;
                    memcpy(&valBuf[i], &f, 4);
                    pv[i] = &valBuf[i];
                } else if (kind == 0x11) {
                    int32_t v = a.i;
                    memcpy(&valBuf[i], &v, 4);
                    pv[i] = &valBuf[i];
                } else {
                    return false;
                }
                break;
            }
            case CARG_OBJ: {
                if (kind == 0x0e || kind == 0x12 || kind == 0x1c || kind == 0x14 || kind == 0x1d ||
                    kind == 0x15) {
                    pv[i] = a.o;
                } else if (kind == 0x11) {
                    // Boxed value type (e.g. Gorilla Tag CosmeticItem struct): the raw
                    // value lives after the 0x10-byte Il2CppObject header.
                    if (!a.o) return false;
                    pv[i] = (char*) a.o + 0x10;
                } else {
                    return false;
                }
                break;
            }
            case CARG_VAL: {
                if (!a.o) return false;
                pv[i] = a.o;
                break;
            }
            default:
                return false;
        }
    }
    void* exc = nullptr;
    void* r = api.runtime_invoke(m.info, self, pv, &exc);
    bool ok = exc == nullptr;
    if (okOut) *okOut = ok;
    if (ok && retOut) *retOut = r;
    return ok;
}

int CParamKind(const void* m, uint32_t i) {
    if (!api.method_get_param) return -1;
    TypeInfo ti = ParseType(api.method_get_param(m, i));
    return ti.kind;
}

bool CSig(const void* m, std::initializer_list<int> kinds) {
    uint32_t pc = api.method_get_param_count ? api.method_get_param_count(m) : 999;
    if (pc != kinds.size()) return false;
    uint32_t i = 0;
    for (int k : kinds) {
        if (CParamKind(m, i) != k) return false;
        i++;
    }
    return true;
}

MethodRef CMakeMethod(const void* cls, const void* m, const char* name) {
    (void) cls;
    MethodRef r;
    if (!m || !name) return r;
    void* fn = nullptr;
    memcpy(&fn, m, sizeof(fn));
    if (!fn || !IsExecutableAddress(fn)) {
        fn = nullptr;
        void* cand = nullptr;
        memcpy(&cand, reinterpret_cast<const char*>(m) + 8, sizeof(cand));
        if (!cand || !IsExecutableAddress(cand)) return r;
        void* nameAt24 = nullptr;
        memcpy(&nameAt24, reinterpret_cast<const char*>(m) + 24, sizeof(nameAt24));
        if (!nameAt24 || !IsReadableAddress(nameAt24, 2)) return r;
        if (strcmp(reinterpret_cast<const char*>(nameAt24), name) != 0) return r;
        fn = cand;
    }
    r.info = m;
    r.fn = fn;
    r.rawIcall = false;
    r.name = name;
    return r;
}

bool CReturnsCollection(const void* m) {
    if (!m || !api.method_get_return_type) return false;
    const void* rt = api.method_get_return_type(m);
    TypeInfo ti = ParseType(rt);
    if (ti.kind == 0x14 || ti.kind == 0x1d || ti.kind == 0x15) return true;
    const char* cn = (ti.klass && api.class_get_name) ? api.class_get_name(ti.klass) : nullptr;
    if (cn && (strncmp(cn, "List`1", 6) == 0 || strncmp(cn, "Dictionary`2", 11) == 0 ||
               strncmp(cn, "HashSet`1", 9) == 0)) return true;
    return false;
}

bool CFieldIsCollection(const void* field) {
    if (!field || !api.field_get_type) return false;
    const void* ft = api.field_get_type(field);
    TypeInfo ti = ParseType(ft);
    if (ti.kind == 0x14 || ti.kind == 0x1d || ti.kind == 0x15) return true;
    const char* cn = (ti.klass && api.class_get_name) ? api.class_get_name(ti.klass) : nullptr;
    if (cn && (strncmp(cn, "List`1", 6) == 0 || strncmp(cn, "Dictionary`2", 11) == 0 ||
               strncmp(cn, "HashSet`1", 9) == 0)) return true;
    return false;
}

bool CFieldIsString(const void* field) {
    if (!field || !api.field_get_type) return false;
    TypeInfo ti = ParseType(api.field_get_type(field));
    return ti.kind == 0x0e;
}

std::string CLower(const std::string& s) {
    std::string o;
    o.reserve(s.size());
    for (char c : s) o.push_back((char) std::tolower((unsigned char) c));
    return o;
}

bool CContains(const std::string& hay, const char* needle) {
    return hay.find(needle) != std::string::npos;
}

// ---------------------------------------------------------------------------
// cosmetic data model
// ---------------------------------------------------------------------------
enum CosAdapter { CA_NONE = 0, CA_GT, CA_TDIB, CA_FG, CA_GENERIC };

struct CosItem {
    std::string id;
    std::string label;
    std::string slot;
    void* obj = nullptr;
    int catIdx = -1; // GT: index into CosmeticsController._allCosmetics
};

struct CosSlot {
    std::string name;
    std::vector<CosItem> items;
};

struct CCand {
    void* cls = nullptr;
    void* inst = nullptr;
    MethodRef m;
    int sig = 0; // 0 (str), 1 (str,bool), 2 (int), 3 (str,int), 4 (int,bool), 5 ()
    int score = 0;
    std::string name;
    std::string clsName;
};

struct CSavedString { void* obj = nullptr; const void* field = nullptr; std::string val; };
struct CSavedBool { void* obj = nullptr; const void* field = nullptr; uint8_t val = 0; };
struct CSavedInt { void* obj = nullptr; const void* field = nullptr; int32_t val = 0; };
struct CSavedListItem { void* list = nullptr; std::string id; };
struct CEquipField { void* obj = nullptr; const void* field = nullptr; std::string name; };

struct CosState {
    bool scanned = false;
    int adapter = CA_NONE;
    std::string adapterName = "none";
    std::string detail;
    void* adapterClass = nullptr;
    void* adapterInst = nullptr;

    std::vector<CosSlot> slots;
    int slotIdx = 0;
    int itemIdx = 0;
    int presetStep = 0;

    float autoInterval = 5.f;
    float nextAuto = 0.f;
    bool autoCycle = false;
    bool autoRandom = false;

    std::vector<CCand> equipCands, unequipCands, unlockCands;
    std::vector<CEquipField> equipFields;
    std::vector<std::pair<void*, void*>> classInst;

    std::vector<CSavedString> savedStrings;
    std::vector<CSavedBool> savedBools;
    std::vector<CSavedInt> savedInts;
    std::vector<CSavedListItem> addedListItems;
    std::vector<CSavedListItem> addedObjListIds;
    std::vector<std::pair<void*, void*>> addedObjListItems;
    std::vector<std::pair<std::string, std::string>> savedTdib;
    bool savedTdibValid = false;
    bool unlockApplied = false;
    std::string lastError;
    bool diagLogged = false;

    // ---- v5.0 server-synced cosmetics (UpdateWornCosmetics(bool) + ME-to-ME display)
    struct SyncRemoteRig {
        void* rig = nullptr;
        void* temp = nullptr;
        GcHandle rigHandle = 0;
        std::vector<std::string> added;
        std::string sig;
        bool seen = false;
    };
    bool syncAuto = true;         // auto re-allow / re-sync local worn cosmetics
    bool meAllowRemote = true;    // ME-to-ME: allow remote rigs' synced items client-side
    void* syncLocalRig = nullptr;
    void* syncOwnedSet = nullptr;
    std::vector<std::string> syncGrantedIds;
    std::unordered_set<std::string> syncGrantedSet;
    std::vector<std::string> syncLastWorn;
    int syncProbeIdx = 0;
    float syncNextTick = 0.f;
    float syncNextResync = 0.f;
    std::vector<SyncRemoteRig> syncRemoteRigs;
    bool syncLoggedOnce = false;

    // ---- v5.1 try-on room sync (cosmeticWardrobe/tryOnSet vector)
    // While VRRig.inTryOnRoom is true on the local rig, the equipped set is
    // mirrored into CosmeticsController.tryOnSet before UpdateWornCosmetics.
    // RPC_UpdateCosmeticsWithTryonPacked carries tryOnSet as its second array;
    // other clients merge it into that rig's mergedSet while inTryOnRoom is
    // true, and VRRig.IsItemAllowed accepts item.canTryOn there. That is the
    // path that lets vanilla clients render unowned try-on-able cosmetics in
    // a map's try-on room. Never overwrites a tryOnSet that the game's own
    // try-on UI populated; only an empty set or our previous mirror is
    // replaced.
    bool tryOnSync = true;
    bool tryOnWasInRoom = false;
    bool tryOnGameManaged = false;
    std::string tryOnMirrorSig;    // signature of ids this menu last wrote
    std::string tryOnLastSeenSig;  // last observed tryOnSet signature
    std::string tryOnLastWornSig;  // last observed equipped-set signature
    int tryOnLastCount = 0;
    int tryOnWornCount = 0;
    int tryOnCanTryOnCount = 0;
};

CosState g_cos;

void CClampSelection() {
    if (g_cos.slots.empty()) {
        g_cos.slotIdx = 0;
        g_cos.itemIdx = 0;
        return;
    }
    if (g_cos.slotIdx < 0) g_cos.slotIdx = 0;
    if (g_cos.slotIdx >= (int) g_cos.slots.size()) g_cos.slotIdx = (int) g_cos.slots.size() - 1;
    int n = (int) g_cos.slots[g_cos.slotIdx].items.size();
    if (n <= 0) {
        g_cos.itemIdx = 0;
    } else {
        if (g_cos.itemIdx < 0) g_cos.itemIdx = 0;
        if (g_cos.itemIdx >= n) g_cos.itemIdx = n - 1;
    }
}

CosItem* CSelectedItem() {
    CClampSelection();
    if (g_cos.slots.empty()) return nullptr;
    auto& v = g_cos.slots[g_cos.slotIdx].items;
    if (v.empty()) return nullptr;
    return &v[g_cos.itemIdx];
}

CosSlot* CSlotByName(const std::string& name) {
    for (auto& s : g_cos.slots)
        if (CLower(s.name) == CLower(name)) return &s;
    return nullptr;
}

CosSlot& CEnsureSlot(const std::string& name) {
    CosSlot* s = CSlotByName(name);
    if (s) return *s;
    CosSlot ns;
    ns.name = name.empty() ? "All" : name;
    g_cos.slots.push_back(std::move(ns));
    return g_cos.slots.back();
}

void CAddItemToSlot(CosSlot& slot, const CosItem& it) {
    if (it.id.empty()) return;
    for (const auto& e : slot.items)
        if (e.id == it.id) return;
    if (slot.items.size() >= 2048) return;
    CosItem copy = it;
    copy.slot = slot.name;
    slot.items.push_back(std::move(copy));
}

void CAddRawItem(std::vector<CosItem>& raw, const CosItem& it) {
    if (it.id.empty() || it.id.size() > 120) return;
    std::string slot = it.slot.empty() ? "All" : it.slot;
    for (const auto& e : raw)
        if (e.id == it.id && CLower(e.slot) == CLower(slot)) return;
    if (raw.size() >= 2048) return;
    CosItem copy = it;
    copy.slot = slot;
    raw.push_back(std::move(copy));
}

void COrganizeSlots(std::vector<CosItem>& raw) {
    g_cos.slots.clear();
    for (auto& it : raw) {
        CosSlot& s = CEnsureSlot(it.slot.empty() ? "All" : it.slot);
        CAddItemToSlot(s, it);
    }
    CClampSelection();
}

void CExtractCollection(void* coll, std::vector<CosItem>& out, int depth = 0);
void CEntryFromObject(void* e, std::vector<CosItem>& out);

void CEntryFromObject(void* e, std::vector<CosItem>& out) {
    if (!e || !CReadable(e, 0x10)) return;
    if (CIsStringObj(e)) {
        std::string s = ReadStringRaw(e);
        if (s.empty() || s.size() > 120) return;
        CosItem it; it.id = s; it.label = s; it.slot = "All";
        CAddRawItem(out, it);
        return;
    }
    void* cls = CClassOf(e);
    if (!cls || !CReadable(cls, 0x10)) return;
    const char* cn = CClsName(cls);
    if (cn && (strcmp(cn, "String[]") == 0 || strncmp(cn, "List`1", 6) == 0 ||
               strncmp(cn, "Dictionary`2", 11) == 0)) {
        CExtractCollection(e, out, 1);
        return;
    }
    CosItem it;
    it.obj = e;
    static const char* kIdFields[] = {
            "itemName", "id", "Id", "ID", "cosmeticName", "cosmeticId", "playFabId",
            "itemId", "ItemId", "CosmeticId", "PlayFabId", "CosmeticName",
            "key", "Key", "name", "Name", nullptr
    };
    for (int i = 0; kIdFields[i] && it.id.empty(); i++) {
        std::string s = CReadFieldStr(e, cls, kIdFields[i]);
        if (!s.empty()) it.id = s;
    }
    if (it.id.empty()) return;
    static const char* kLabelFields[] = {
            "displayName", "DisplayName", "label", "Label", "title", "Title", "friendlyName",
            "name", "Name", "itemName", nullptr
    };
    for (int i = 0; kLabelFields[i] && it.label.empty(); i++) {
        std::string s = CReadFieldStr(e, cls, kLabelFields[i]);
        if (!s.empty()) it.label = s;
    }
    if (it.label.empty()) it.label = it.id;
    static const char* kSlotFields[] = {
            "itemSlot", "slot", "Slot", "slotName", "SlotName", "ItemClass", "itemClass",
            "category", "Category", "itemCategory", "bodyPart", "part", "type", "Type",
            nullptr
    };
    for (int i = 0; kSlotFields[i] && it.slot.empty(); i++) {
        std::string s = CReadFieldStr(e, cls, kSlotFields[i]);
        if (!s.empty()) { it.slot = s; break; }
        void* f = FindField(cls, kSlotFields[i]);
        if (!f) continue;
        if (api.field_get_offset && api.field_get_offset(f) < 0x10) continue;
        int32_t iv = 0;
        if (GetInstanceFieldRaw(e, f, &iv, sizeof(iv)) && iv >= 0 && iv < 96) {
            std::string en = CEnumName(f, iv);
            it.slot = en.empty() ? ("Category " + std::to_string(iv)) : en;
        }
    }
    if (it.label.size() > 120 || it.id.size() > 120 || it.slot.size() > 60) return;
    CAddRawItem(out, it);
}

void CExtractDictToItems(void* dict, std::vector<CosItem>& out, int depth) {
    if (!dict || depth > 2 || !CReadable(dict, 0x10)) return;
    void* cls = CClassOf(dict);
    if (!cls || !CReadable(cls, 0x10)) return;
    bool ok = false;
    void* r = nullptr;
    CCall(FindMethod(cls, "get_Count", {}, false), dict, {}, &ok, &r);
    int cnt = ok ? CUnboxInt(r, 0) : 0;
    if (cnt <= 0) return;
    if (cnt > 1024) cnt = 1024;
    void* strCls = FindClass("System", "String");
    if (!strCls || !api.array_new) return;
    bool kok = false;
    void* keys = nullptr;
    CCall(FindMethod(cls, "get_Keys", {}, false), dict, {}, &kok, &keys);
    if (!kok || !keys) return;
    CPins pins;
    pins.add(keys);
    void* kcls = CClassOf(keys);
    if (!kcls) return;
    MethodRef copy = FindMethod(kcls, "CopyTo", {TS::Wildcard(0), TS::Wildcard(0)}, false);
    if (!copy.valid()) return;
    void* arr = api.array_new(strCls, (size_t) cnt);
    if (!arr) return;
    pins.add(arr);
    bool cok = false;
    CCall(copy, keys, {CArg::Obj(arr), CArg::Int(0)}, &cok, nullptr);
    if (!cok) return;
    MethodRef getItem = FindMethod(cls, "get_Item", {TS::Wildcard(0)}, false);
    for (int i = 0; i < cnt; i++) {
        void* k = ArrayGet<void*>(arr, (uint32_t) i);
        if (!k || !CReadable(k, 0x14)) continue;
        std::string ks = ReadStringRaw(k);
        if (ks.empty() || ks.size() > 120) continue;
        bool addedValue = false;
        if (getItem.valid()) {
            bool vok = false;
            void* v = nullptr;
            CCall(getItem, dict, {CArg::Obj(k)}, &vok, &v);
            if (vok && v && CReadable(v, 0x10)) {
                if (CIsStringObj(v)) {
                    std::string vs = ReadStringRaw(v);
                    if (vs.size() > 120) vs.clear();
                    CosItem it;
                    it.id = ks;
                    it.label = vs.empty() ? ks : vs;
                    it.slot = "All";
                    CAddRawItem(out, it);
                    addedValue = true;
                } else {
                    size_t before = out.size();
                    CEntryFromObject(v, out);
                    if (out.size() > before) addedValue = true;
                }
            }
        }
        if (!addedValue) {
            CosItem it; it.id = ks; it.label = ks; it.slot = "All";
            CAddRawItem(out, it);
        }
    }
}

void CExtractCollection(void* coll, std::vector<CosItem>& out, int depth) {
    if (!coll || depth > 2 || !CReadable(coll, 0x10)) return;
    void* cls = CClassOf(coll);
    if (!cls || !CReadable(cls, 0x10)) return;
    const char* cn = CClsName(cls);
    if (!cn) return;
    if (depth == 0 && strcmp(cn, "String") == 0) {
        CEntryFromObject(coll, out);
        return;
    }
    if (strcmp(cn, "String[]") == 0) {
        uint32_t n = ArrayLength(coll);
        if (n > 2048) n = 2048;
        for (uint32_t i = 0; i < n; i++) {
            void* sp = ArrayGet<void*>(coll, i);
            if (!sp || !CReadable(sp, 0x14)) continue;
            std::string s = ReadStringRaw(sp);
            if (s.empty() || s.size() > 120) continue;
            CosItem it; it.id = s; it.label = s; it.slot = "All";
            CAddRawItem(out, it);
        }
        return;
    }
    if (strncmp(cn, "List`1", 6) == 0) {
        MethodRef gc = FindMethod(cls, "get_Count", {}, false);
        MethodRef gi = FindMethod(cls, "get_Item", {TS::Int()}, false);
        if (!gc.valid() || !gi.valid()) return;
        bool ok = false;
        void* r = nullptr;
        CCall(gc, coll, {}, &ok, &r);
        int n = ok ? CUnboxInt(r, 0) : 0;
        if (n <= 0) return;
        if (n > 2048) n = 2048;
        for (int i = 0; i < n; i++) {
            bool iok = false;
            void* iv = nullptr;
            CCall(gi, coll, {CArg::Int(i)}, &iok, &iv);
            if (!iok || !iv || !CReadable(iv, 0x10)) continue;
            CEntryFromObject(iv, out);
        }
        return;
    }
    if (strncmp(cn, "Dictionary`2", 11) == 0) {
        CExtractDictToItems(coll, out, depth + 1);
        return;
    }
    if (cn[0] && cn[strlen(cn) - 1] == ']') {
        uint32_t n = ArrayLength(coll);
        if (n > 2048) n = 2048;
        for (uint32_t i = 0; i < n; i++) {
            void* e = ArrayGet<void*>(coll, i);
            if (!e || !CReadable(e, 0x10)) continue;
            void* ec = CClassOf(e);
            if (!CReadable(ec, 0x10)) continue;
            CEntryFromObject(e, out);
        }
    }
}

bool CDictStringPairs(void* dict, std::vector<std::pair<std::string, std::string>>& out) {
    out.clear();
    if (!dict || !CReadable(dict, 0x10)) return false;
    void* cls = CClassOf(dict);
    if (!cls) return false;
    bool ok = false;
    void* r = nullptr;
    CCall(FindMethod(cls, "get_Count", {}, false), dict, {}, &ok, &r);
    int cnt = ok ? CUnboxInt(r, 0) : 0;
    if (cnt <= 0) return true;
    if (cnt > 1024) cnt = 1024;
    void* strCls = FindClass("System", "String");
    if (!strCls || !api.array_new) return false;
    bool kok = false;
    void* keys = nullptr;
    CCall(FindMethod(cls, "get_Keys", {}, false), dict, {}, &kok, &keys);
    if (!kok || !keys) return false;
    CPins pins;
    pins.add(keys);
    void* kcls = CClassOf(keys);
    if (!kcls) return false;
    MethodRef copy = FindMethod(kcls, "CopyTo", {TS::Wildcard(0), TS::Wildcard(0)}, false);
    if (!copy.valid()) return false;
    void* arr = api.array_new(strCls, (size_t) cnt);
    if (!arr) return false;
    pins.add(arr);
    bool cok = false;
    CCall(copy, keys, {CArg::Obj(arr), CArg::Int(0)}, &cok, nullptr);
    if (!cok) return false;
    MethodRef getItem = FindMethod(cls, "get_Item", {TS::Wildcard(0)}, false);
    if (!getItem.valid()) return false;
    for (int i = 0; i < cnt; i++) {
        void* k = ArrayGet<void*>(arr, (uint32_t) i);
        if (!k || !CReadable(k, 0x14)) continue;
        std::string ks = ReadStringRaw(k);
        bool vok = false;
        void* v = nullptr;
        CCall(getItem, dict, {CArg::Obj(k)}, &vok, &v);
        std::string vs = (vok && v && CIsStringObj(v)) ? ReadStringRaw(v) : std::string();
        out.emplace_back(ks, vs);
    }
    return true;
}

// ---------------------------------------------------------------------------
// small list helpers for unlock lists
// ---------------------------------------------------------------------------
bool CListAddString(void* list, const std::string& s) {
    if (!list || !CReadable(list, 0x10)) return false;
    void* cls = CClassOf(list);
    if (!cls) return false;
    static std::unordered_map<void*, MethodRef> cache;
    auto it = cache.find(cls);
    if (it == cache.end()) {
        MethodRef add = FindMethod(cls, "Add", {TS::String()}, false);
        if (!add.valid()) add = FindMethod(cls, "Add", {TS::Wildcard(0)}, false);
        it = cache.emplace(cls, add).first;
    }
    MethodRef add = it->second;
    if (!add.valid()) return false;
    bool ok = false;
    void* r = nullptr;
    CCall(add, list, {CArg::Str(s)}, &ok, &r);
    // HashSet<string>.Add returns bool (false when already present); List<string>.Add
    // returns void. Treat a false result as "not added" so Restore only removes ours.
    return ok && (!r || CUnboxBool(r, true));
}

bool CListRemoveString(void* list, const std::string& s) {
    if (!list || !CReadable(list, 0x10)) return false;
    void* cls = CClassOf(list);
    if (!cls) return false;
    static std::unordered_map<void*, MethodRef> cache;
    auto it = cache.find(cls);
    if (it == cache.end()) {
        MethodRef rem = FindMethod(cls, "Remove", {TS::String()}, false);
        if (!rem.valid()) rem = FindMethod(cls, "Remove", {TS::Wildcard(0)}, false);
        it = cache.emplace(cls, rem).first;
    }
    MethodRef rem = it->second;
    if (!rem.valid()) return false;
    bool ok = false;
    CCall(rem, list, {CArg::Str(s)}, &ok, nullptr);
    return ok;
}

bool CIsForbiddenName(const std::string& lower);

// ===========================================================================
// Adapter: Gorilla Tag (GorillaNetworking.CosmeticsController)
// ===========================================================================
void* CGTInstance(void* cls) {
    if (!cls) return nullptr;
    void* inst = nullptr;
    void* f = FindField(cls, "instance");
    if (!f) f = FindField(cls, "Instance");
    if (f) {
        if (GetStaticFieldRaw(f, &inst, sizeof(inst)) && inst && IsAlive(inst)) return inst;
    }
    for (void* o : FindObjectsOfType(cls)) {
        if (o && IsAlive(o)) return o;
    }
    return nullptr;
}

void CGTAddFieldCollection(void* inst, void* cls, const char* fieldName, std::vector<CosItem>& raw) {
    if (!inst || !cls || !fieldName) return;
    void* f = FindField(cls, fieldName);
    if (!f) return;
    void* coll = nullptr;
    if (!CReadRefField(inst, f, coll) || !CReadable(coll, 0x10)) return;
    CPins pins;
    pins.add(coll);
    CExtractCollection(coll, raw, 0);
}

// GT's CosmeticItem is a *struct* (152 bytes), so List<CosmeticItem>.get_Item
// boxes a fresh copy on every call and List<T>.Contains falls back to
// reflection-based ValueType.Equals. Both made give-all take seconds. Resolve
// the list + field handles once and read the raw array storage directly:
// IL2CPP field offsets include the 0x10-byte Il2CppObject header, so the byte
// offset inside the struct data is (fieldOffset - 0x10).
struct GtCatalog {
    void* list = nullptr;
    void* itemCls = nullptr;
    void* fName = nullptr;
    void* fLabel = nullptr;
    void* fCat = nullptr;
    void* fThrow = nullptr;
    void* fTryOn = nullptr;
    void* raw = nullptr; // element 0 of the backing CosmeticItem[] array
    int count = 0;
    int elemSize = 0;
    int nameOff = -1, labelOff = -1, catOff = -1, thrOff = -1, tryOnOff = -1; // v5.1: canTryOn offset
    MethodRef getItem, getCount;
    bool valid() const { return list && itemCls && fName && getItem.valid() && getCount.valid(); }
    bool hasRaw() const { return raw && elemSize > 0 && nameOff >= 0 && count > 0; }
    const char* elem(int i) const {
        return (raw && i >= 0 && i < count) ? ((const char*) raw + (size_t) i * (size_t) elemSize) : nullptr;
    }
};

// Read the backing array + logical size of a List<T> without going through
// get_Count/get_Item (which box value types).
bool CListRaw(void* list, void*& arr, int& size) {
    arr = nullptr;
    size = 0;
    if (!list || !CReadable(list, 0x20)) return false;
    void* lcls = CClassOf(list);
    if (!lcls) return false;
    void* fItems = FindField(lcls, "_items");
    void* fSize = FindField(lcls, "_size");
    if (!fItems || !fSize) return false;
    void* a = nullptr;
    int32_t n = 0;
    if (!GetInstanceFieldRaw(list, fItems, &a, sizeof(a)) || !a || !CReadable(a, 0x20)) return false;
    if (!GetInstanceFieldRaw(list, fSize, &n, sizeof(n)) || n < 0 || n > 16384) return false;
    if (api.array_length) {
        uint32_t cap = api.array_length(a);
        if (cap > 0 && (uint32_t) n > cap) return false;
    }
    arr = a;
    size = (int) n;
    return true;
}

bool CListSetSize(void* list, int size) {
    if (!list || size < 0 || !CReadable(list, 0x20)) return false;
    void* lcls = CClassOf(list);
    if (!lcls) return false;
    void* fSize = FindField(lcls, "_size");
    if (!fSize) return false;
    int32_t n = size;
    return SetInstanceFieldRaw(list, fSize, &n, sizeof(n));
}

std::string CGTReadRawStr(const char* elem, int off) {
    if (!elem || off < 0 || !CReadable(elem + off, sizeof(void*))) return "";
    void* sp = nullptr;
    memcpy(&sp, elem + off, sizeof(sp));
    if (!sp || !CReadable(sp, 0x14)) return "";
    std::string s = ReadStringRaw(sp);
    if (s.size() > 160) s.resize(160);
    return s;
}

int CGTFieldOff(const void* f) {
    if (!f || !api.field_get_offset) return -1;
    size_t off = api.field_get_offset(f);
    if (off < 0x10 || off > 0x4000) return -1;
    return (int) (off - 0x10);
}

bool CGTLoadCatalog(void* cls, void* inst, GtCatalog& out) {
    out = GtCatalog{};
    if (!cls || !inst) return false;
    void* f = FindField(cls, "_allCosmetics");
    if (!f) f = FindField(cls, "allCosmetics");
    if (!f || !CReadRefField(inst, f, out.list) || !CReadable(out.list, 0x10)) return false;
    void* lcls = CClassOf(out.list);
    if (!lcls) return false;
    out.getCount = FindMethod(lcls, "get_Count", {}, false);
    out.getItem = FindMethod(lcls, "get_Item", {TS::Int()}, false);
    if (!out.getCount.valid() || !out.getItem.valid()) return false;
    void* arr = nullptr;
    int n = 0;
    if (CListRaw(out.list, arr, n)) {
        out.raw = (char*) arr + 0x20;
        out.count = n;
    } else {
        bool ok = false;
        void* r = nullptr;
        CCall(out.getCount, out.list, {}, &ok, &r);
        out.count = ok ? CUnboxInt(r, 0) : 0;
    }
    if (out.count <= 0) return false;
    if (out.count > 4096) out.count = 4096;
    // One boxed item gives us the exact element class; pin it while reading.
    CPins pins;
    void* firstRaw = nullptr;
    bool iok = false;
    CCall(out.getItem, out.list, {CArg::Int(0)}, &iok, &firstRaw);
    void* first = firstRaw ? pins.add(firstRaw) : nullptr;
    if (!iok || !first || !CReadable(first, 0x10)) return false;
    out.itemCls = CClassOf(first);
    if (!out.itemCls) return false;
    out.fName = FindField(out.itemCls, "itemName");
    out.fLabel = FindField(out.itemCls, "displayName");
    out.fCat = FindField(out.itemCls, "itemCategory");
    out.fThrow = FindField(out.itemCls, "isThrowable");
    out.fTryOn = FindField(out.itemCls, "canTryOn");
    if (!out.fName) return false;
    if (api.class_value_size) {
        uint32_t align = 0;
        int sz = api.class_value_size(out.itemCls, &align);
        if (sz > 0 && sz <= 1024) out.elemSize = sz;
    }
    out.nameOff = CGTFieldOff(out.fName);
    out.labelOff = CGTFieldOff(out.fLabel);
    out.catOff = CGTFieldOff(out.fCat);
    out.thrOff = CGTFieldOff(out.fThrow);
    out.tryOnOff = CGTFieldOff(out.fTryOn);
    return true;
}

bool CGTGetItem(GtCatalog& cat, int idx, void*& out) {
    out = nullptr;
    if (!cat.valid() || idx < 0 || idx >= cat.count) return false;
    bool ok = false;
    CCall(cat.getItem, cat.list, {CArg::Int(idx)}, &ok, &out);
    return ok && out && CReadable(out, 0x10);
}

std::string CGTItemName(GtCatalog& cat, void* obj) {
    return (cat.fName && obj) ? CReadInstStr(obj, cat.fName) : std::string();
}

int CGTItemCat(GtCatalog& cat, void* obj) {
    int v = -1;
    if (cat.fCat && obj && GetInstanceFieldRaw(obj, cat.fCat, &v, sizeof(v))) return v;
    return -1;
}

bool CGTItemThrowable(GtCatalog& cat, void* obj) {
    uint8_t b = 0;
    return cat.fThrow && obj && GetInstanceFieldRaw(obj, cat.fThrow, &b, sizeof(b)) && b != 0;
}

std::string CGTCatSlotName(GtCatalog& cat, int c) {
    static std::unordered_map<int, std::string> cache;
    auto it = cache.find(c);
    if (it != cache.end()) return it->second;
    std::string n = (c >= 0 && cat.fCat) ? CEnumName(cat.fCat, c) : std::string();
    cache[c] = n;
    return n;
}

std::string CGTItemSlotName(GtCatalog& cat, void* obj) {
    return CGTCatSlotName(cat, CGTItemCat(cat, obj));
}

void* CGTGetLocalRig() {
    void* rigCls = g_menu ? g_menu->gtRigCls : nullptr;
    if (!rigCls) rigCls = FindClassAnywhere("VRRig");
    if (!rigCls) return nullptr;
    void* f = FindField(rigCls, "gLocalRig");
    void* rig = nullptr;
    if (f && GetStaticFieldRaw(f, &rig, sizeof(rig)) && rig && IsAlive(rig)) return rig;
    bool ok = false;
    CCall(FindMethod(rigCls, "get_LocalRig", {}, false), nullptr, {}, &ok, &rig);
    if (ok && rig && IsAlive(rig)) return rig;
    return nullptr;
}

void* CGTGetOwnedSet(void* rig) {
    if (!rig) return nullptr;
    void* rigCls = g_menu ? g_menu->gtRigCls : nullptr;
    if (!rigCls) rigCls = CClassOf(rig);
    if (!rigCls) return nullptr;
    void* f = FindField(rigCls, "_playerOwnedCosmetics");
    void* set = nullptr;
    if (f) CReadRefField(rig, f, set);
    return (set && CReadable(set, 0x10)) ? set : nullptr;
}

// Append a raw CosmeticItem struct (stored inline in _allCosmetics) to a
// List<CosmeticItem>. CARG_VAL hands List<T>.Add the struct data address
// directly, so no boxing, GC rooting or struct equality is involved.
// Cached MethodRef for Lists of the same managed class (Add is looked up once).
MethodRef CGTListAddMethod(void* lcls) {
    static std::unordered_map<void*, MethodRef> cache;
    auto it = cache.find(lcls);
    if (it != cache.end()) return it->second;
    MethodRef m = FindMethod(lcls, "Add", {TS::Wildcard(0)}, false);
    cache.emplace(lcls, m);
    return m;
}

bool CGTListAddValue(void* list, const void* rawValue) {
    if (!list || !rawValue || !CReadable(list, 0x10)) return false;
    void* lcls = CClassOf(list);
    if (!lcls) return false;
    MethodRef add = CGTListAddMethod(lcls);
    if (!add.valid()) return false;
    bool aok = false;
    CCall(add, list, {CArg::Val(const_cast<void*>(rawValue))}, &aok, nullptr);
    return aok;
}

// Batch appender for List<CosmeticItem>: copies raw struct bytes straight into
// the backing array (zero il2cpp invokes) and only falls back to List.Add when
// the array needs to grow. _size is kept current; _version is bumped once.
struct CGtListBatch {
    void* list = nullptr;
    void* lcls = nullptr;
    MethodRef add;
    void* arr = nullptr;
    char* base = nullptr;
    int size = 0, cap = 0, elemSize = 0;
    size_t offItems = 0, offSize = 0, offVer = 0;
    bool hasVer = false, dirtyVer = false, ok = false;
    std::unordered_set<std::string> have;

    void reload() {
        arr = *(void**) ((char*) list + offItems);
        size = *(int32_t*) ((char*) list + offSize);
        base = arr ? ((char*) arr + 0x20) : nullptr;
        cap = arr ? (int) (api.array_length ? api.array_length(arr) : *(int32_t*) ((char*) arr + 0x18)) : 0;
    }
    void init(void* l, int es, int nameOff) {
        list = l;
        elemSize = es;
        ok = false;
        if (!list || !CReadable(list, 0x20) || elemSize <= 0) return;
        lcls = CClassOf(list);
        if (!lcls) return;
        void* fi = FindField(lcls, "_items");
        void* fs = FindField(lcls, "_size");
        if (!fi || !fs || !api.field_get_offset) return;
        offItems = api.field_get_offset(fi);
        offSize = api.field_get_offset(fs);
        void* fv = FindField(lcls, "_version");
        if (fv) { offVer = api.field_get_offset(fv); hasVer = offVer > 0; }
        reload();
        if (!arr || !base || size < 0 || cap <= 0) return;
        have.reserve((size_t) size * 2 + 16);
        for (int i = 0; i < size; i++) {
            std::string id = CGTReadRawStr(base + (size_t) i * (size_t) elemSize, nameOff);
            if (!id.empty()) have.insert(std::move(id));
        }
        ok = true;
    }
    bool append(const void* raw) {
        if (!ok || !raw) return false;
        if (size >= cap) {
            if (!add.valid()) add = CGTListAddMethod(lcls);
            if (!add.valid()) return false;
            bool aok = false;
            CCall(add, list, {CArg::Val(const_cast<void*>(raw))}, &aok, nullptr);
            if (!aok) return false;
            reload();
            return true;
        }
        memcpy(base + (size_t) size * (size_t) elemSize, raw, (size_t) elemSize);
        size++;
        *(int32_t*) ((char*) list + offSize) = size;
        dirtyVer = true;
        return true;
    }
    void flush() {
        if (!ok || !dirtyVer) return;
        if (hasVer) {
            int32_t v = *(int32_t*) ((char*) list + offVer);
            *(int32_t*) ((char*) list + offVer) = v + 1;
        }
        dirtyVer = false;
    }
};

// Remove every List<CosmeticItem> entry whose itemName is in ids. When the
// catalog layout is known the backing array is compacted in place (O(n));
// otherwise fall back to boxed Remove calls.
void CGTListRemoveIds(void* list, const std::unordered_set<std::string>& ids, const GtCatalog* cat = nullptr) {
    if (!list || ids.empty() || !CReadable(list, 0x10)) return;
    if (cat && cat->hasRaw()) {
        void* arr = nullptr;
        int n = 0;
        if (!CListRaw(list, arr, n) || n <= 0) return;
        char* base = (char*) arr + 0x20;
        int w = 0;
        for (int i = 0; i < n; i++) {
            char* src = base + (size_t) i * (size_t) cat->elemSize;
            std::string id = CGTReadRawStr(src, cat->nameOff);
            if (!id.empty() && ids.count(id)) continue;
            if (w != i) memmove(base + (size_t) w * (size_t) cat->elemSize, src, (size_t) cat->elemSize);
            w++;
        }
        if (w == n) return;
        memset(base + (size_t) w * (size_t) cat->elemSize, 0, (size_t) (n - w) * (size_t) cat->elemSize);
        if (!CListSetSize(list, w)) return;
        void* lcls = CClassOf(list);
        void* fVer = lcls ? FindField(lcls, "_version") : nullptr;
        if (fVer) {
            int32_t ver = 0;
            if (GetInstanceFieldRaw(list, fVer, &ver, sizeof(ver))) {
                ver++;
                SetInstanceFieldRaw(list, fVer, &ver, sizeof(ver));
            }
        }
        return;
    }
    void* lcls = CClassOf(list);
    if (!lcls) return;
    MethodRef gc = FindMethod(lcls, "get_Count", {}, false);
    MethodRef gi = FindMethod(lcls, "get_Item", {TS::Int()}, false);
    MethodRef rem = FindMethod(lcls, "Remove", {TS::Wildcard(0)}, false);
    if (!gc.valid() || !gi.valid() || !rem.valid()) return;
    bool ok = false;
    void* r = nullptr;
    CCall(gc, list, {}, &ok, &r);
    int n = ok ? CUnboxInt(r, 0) : 0;
    if (n <= 0 || n > 4096) return;
    void* first = nullptr;
    bool iok = false;
    CCall(gi, list, {CArg::Int(0)}, &iok, &first);
    if (!iok || !first) return;
    void* itemCls = CClassOf(first);
    if (!itemCls) return;
    void* fName = FindField(itemCls, "itemName");
    if (!fName) return;
    for (int i = n - 1; i >= 0; i--) {
        void* obj = nullptr;
        bool gok = false;
        CCall(gi, list, {CArg::Int(i)}, &gok, &obj);
        if (!gok || !obj) continue;
        std::string id = CReadInstStr(obj, fName);
        if (id.empty() || !ids.count(id)) continue;
        CCall(rem, list, {CArg::Obj(obj)}, nullptr, nullptr);
    }
}

void CScanGT(void* cls) {
    g_cos.adapter = CA_GT;
    g_cos.adapterName = "Gorilla Tag";
    g_cos.adapterClass = cls;
    g_cos.adapterInst = CGTInstance(cls);
    std::vector<CosItem> raw;
    void* inst = g_cos.adapterInst;
    GtCatalog cat;
    bool fast = inst && CGTLoadCatalog(cls, inst, cat);
    if (fast && cat.hasRaw()) {
        // Raw array scan: no boxing, no get_Item calls.
        std::unordered_set<std::string> seen;
        seen.reserve((size_t) cat.count * 2);
        raw.reserve((size_t) cat.count);
        for (int i = 0; i < cat.count; i++) {
            const char* e = cat.elem(i);
            std::string id = CGTReadRawStr(e, cat.nameOff);
            if (id.empty() || id.size() > 120) continue;
            if (!seen.insert(id).second) continue;
            CosItem it;
            it.id = id;
            it.label = id;
            if (cat.labelOff >= 0) {
                std::string dn = CGTReadRawStr(e, cat.labelOff);
                if (!dn.empty() && dn.size() <= 120) it.label = dn;
            }
            int c = -1;
            if (cat.catOff >= 0) memcpy(&c, e + cat.catOff, sizeof(c));
            std::string slot = CGTCatSlotName(cat, c);
            it.slot = slot.empty() ? "All" : slot;
            it.catIdx = i;
            raw.push_back(std::move(it));
        }
    } else if (fast) {
        std::unordered_set<std::string> seen;
        seen.reserve((size_t) cat.count);
        raw.reserve((size_t) cat.count);
        for (int i = 0; i < cat.count; i++) {
            void* obj = nullptr;
            if (!CGTGetItem(cat, i, obj)) continue;
            CPins pin;
            void* p = pin.add(obj);
            std::string id = CGTItemName(cat, p);
            if (id.empty() || id.size() > 120) continue;
            if (!seen.insert(id).second) continue;
            CosItem it;
            it.id = id;
            it.label = id;
            if (cat.fLabel) {
                std::string dn = CReadInstStr(p, cat.fLabel);
                if (!dn.empty() && dn.size() <= 120) it.label = dn;
            }
            std::string slot = CGTItemSlotName(cat, p);
            it.slot = slot.empty() ? "All" : slot;
            it.catIdx = i;
            raw.push_back(std::move(it));
        }
    } else if (inst) {
        // Fallback for builds without _allCosmetics: old generic extraction.
        static const char* kGetters[] = {"get_allCosmetics", "get_v2_allCosmetics", nullptr};
        for (int i = 0; kGetters[i]; i++) {
            void* coll = nullptr;
            bool ok = false;
            CCall(FindMethod(cls, kGetters[i], {}, false), inst, {}, &ok, &coll);
            if (ok && coll && CReadable(coll, 0x10)) {
                CPins pins;
                pins.add(coll);
                CExtractCollection(coll, raw, 0);
            }
        }
        CGTAddFieldCollection(inst, cls, "allCosmetics", raw);
        CGTAddFieldCollection(inst, cls, "_allCosmetics", raw);
        CGTAddFieldCollection(inst, cls, "v2_allCosmetics", raw);
        CGTAddFieldCollection(inst, cls, "allCosmeticsDict", raw);
        CGTAddFieldCollection(inst, cls, "itemLists", raw);
        {
            std::vector<CosItem> catRaw;
            CGTAddFieldCollection(inst, cls, "catalogItems", catRaw);
            for (auto& c : catRaw) {
                bool known = false;
                for (auto& e : raw)
                    if (e.id == c.id) { known = true; break; }
                if (!known) CAddRawItem(raw, c);
            }
        }
        void* dnField = FindField(cls, "allCosmeticsItemIDsfromDisplayNamesDict");
        if (dnField) {
            void* dict = nullptr;
            if (CReadRefField(inst, dnField, dict) && CReadable(dict, 0x10)) {
                CPins pins;
                pins.add(dict);
                std::vector<std::pair<std::string, std::string>> pairs;
                if (CDictStringPairs(dict, pairs)) {
                    for (auto& kv : pairs) {
                        std::string id = kv.second.empty() ? kv.first : kv.second;
                        if (id.empty() || id.size() > 120) continue;
                        bool found = false;
                        for (auto& e : raw) {
                            if (e.id != id) continue;
                            if (!kv.first.empty() && e.label == e.id) e.label = kv.first;
                            found = true;
                            break;
                        }
                        if (!found) {
                            CosItem it;
                            it.id = id;
                            it.label = kv.first.empty() ? id : kv.first;
                            it.slot = "All";
                            CAddRawItem(raw, it);
                        }
                    }
                }
            }
        }
    }
    COrganizeSlots(raw);
    g_cos.detail = "CosmeticsController items=" + std::to_string(raw.size()) +
                   (inst ? (fast ? "" : " (fallback catalog)") : " (instance not found - enter a lobby)");
}

// ---- v5.0 sync helpers ----------------------------------------------------
// Cheap allow-list ensure used before applying/syncing worn items: adds the ids
// to VRRig._playerOwnedCosmetics and concatStringCosmeticsAllowed only (no
// wardrobe refresh, no notification). Returns how many ids were newly added.
int CGTAllowIdsQuiet(const std::vector<std::string>& ids) {
    if (ids.empty()) return 0;
    void* cls = g_cos.adapterClass;
    void* inst = g_cos.adapterInst ? g_cos.adapterInst : CGTInstance(cls);
    g_cos.adapterInst = inst;
    int added = 0;
    void* rig = CGTGetLocalRig();
    void* owned = CGTGetOwnedSet(rig);
    if (owned) {
        for (const std::string& id : ids) {
            if (id.empty() || id == "NOTHING" || id == "null" || id.size() > 120) continue;
            if (CListAddString(owned, id)) {
                g_cos.addedListItems.push_back({owned, id});
                added++;
            }
        }
    }
    if (cls && inst) {
        void* cf = FindField(cls, "concatStringCosmeticsAllowed");
        if (!cf) cf = FindField(cls, "concatStringOfCosmeticsAllowed");
        if (cf && CFieldKind(cf) == 0x0e) {
            void* csp = nullptr;
            std::string orig;
            if (GetInstanceFieldRaw(inst, cf, &csp, sizeof(csp)) && csp && CReadable(csp, 0x14))
                orig = ReadStringRaw(csp);
            if (orig.size() > 512 * 1024) orig.resize(512 * 1024);
            std::string next = orig;
            int concatAdded = 0;
            for (const std::string& id : ids) {
                if (id.empty() || id == "NOTHING" || id == "null" || id.size() > 120) continue;
                if (next.find(id) != std::string::npos) continue;
                next += id;
                concatAdded++;
            }
            if (concatAdded > 0) {
                bool saved = false;
                for (auto& s : g_cos.savedStrings)
                    if (s.obj == inst && s.field == cf) { saved = true; break; }
                if (!saved && g_cos.savedStrings.size() < 64)
                    g_cos.savedStrings.push_back({inst, cf, orig});
                CWriteInstStr(inst, cf, next);
            }
        }
    }
    return added;
}

// ===========================================================================
// v5.1 try-on room sync helpers (CosmeticWardrobe/tryOnSet vector)
//
// VRRig.IsItemAllowed allows an item when:
//   _playerOwnedCosmetics contains it, OR IsTemporaryCosmeticAllowed(rig,id),
//   OR IsGlobalCosmeticAutoGrant(id), OR (item.canTryOn && rig.inTryOnRoom).
// CosmeticsController.UpdateWornCosmetics(true) sends BOTH activeMergedSet and
// tryOnSet via RPC_UpdateCosmeticsWithTryonPacked. Receiving clients store both
// sets on the remote VRRig; VRRig.SetCosmeticsActive merges tryOnSet over
// cosmeticSet while that rig has inTryOnRoom=true (set by the map's own
// CosmeticBoundaryTrigger / CosmeticTryOnNotifier TRY_ON volume). So mirroring
// the equipped set into tryOnSet while our rig stands in a vanilla try-on zone
// makes unowned canTryOn items visible to unmodified clients inside the zone.
// ===========================================================================
bool CGTUpdateWorn(void* cls, void* inst, bool sync);
void CDetect(bool force);

void CTryOnForgetState() {
    g_cos.tryOnWasInRoom = false;
    g_cos.tryOnGameManaged = false;
    g_cos.tryOnMirrorSig.clear();
    g_cos.tryOnLastSeenSig.clear();
    g_cos.tryOnLastWornSig.clear();
}

void* CTryOnControllerSet(void* cls, void* inst, const char* fieldName) {
    if (!cls || !inst || !fieldName) return nullptr;
    void* f = FindField(cls, fieldName);
    void* set = nullptr;
    if (f && CReadRefField(inst, f, set) && set && CReadable(set, 0x10)) return set;
    std::string gn = std::string("get_") + fieldName;
    MethodRef g = FindMethod(cls, gn.c_str(), {}, false);
    if (g.valid()) {
        bool ok = false;
        set = nullptr;
        CCall(g, inst, {}, &ok, &set);
        if (ok && set && CReadable(set, 0x10)) return set;
    }
    return nullptr;
}

std::vector<std::string> CTryOnSetIds(void* set, GtCatalog& cat) {
    std::vector<std::string> out;
    if (!set || !cat.hasRaw() || !CReadable(set, 0x10)) return out;
    void* setCls = CClassOf(set);
    if (!setCls) return out;
    void* itf = FindField(setCls, "items");
    if (!itf) return out;
    void* arr = nullptr;
    if (!CReadRefField(set, itf, arr) || !arr || !CReadable(arr, 0x20)) return out;
    uint32_t n = ArrayLength(arr);
    if (n > 64) n = 64;
    const char* base = (const char*) arr + 0x20;
    for (uint32_t i = 0; i < n; i++) {
        const char* e = base + (size_t) i * (size_t) cat.elemSize;
        if (!CReadable(e + cat.nameOff, sizeof(void*))) continue;
        std::string id = CGTReadRawStr(e, cat.nameOff);
        if (id.empty() || id == "NOTHING" || id == "null") continue;
        out.push_back(id);
    }
    return out;
}

std::vector<std::string> CTryOnControllerSetIds(void* cls, void* inst, const char* fieldName, GtCatalog& cat) {
    return CTryOnSetIds(CTryOnControllerSet(cls, inst, fieldName), cat);
}

std::string CTryOnSig(const std::vector<std::string>& ids) {
    std::string sig;
    sig.reserve(ids.size() * 20 + 8);
    for (const std::string& id : ids) {
        sig += id;
        sig.push_back('\x1f');
    }
    return sig;
}

bool CGTCopyCosmeticSet(void* dst, void* src) {
    if (!dst || !src || !CReadable(dst, 0x10) || !CReadable(src, 0x10)) return false;
    void* setCls = CClassOf(dst);
    if (!setCls) return false;
    MethodRef copy = FindMethod(setCls, "CopyItems", {TS::Wildcard(0)}, false);
    if (!copy.valid()) return false;
    bool ok = false;
    CCall(copy, dst, {CArg::Obj(src)}, &ok, nullptr);
    return ok;
}

bool CGTClearCosmeticSetToNull(void* cls, void* inst, void* set) {
    if (!cls || !inst || !set || !CReadable(set, 0x10)) return false;
    void* setCls = CClassOf(set);
    if (!setCls) return false;
    MethodRef clear = FindMethod(setCls, "ClearSet", {TS::Wildcard(0)}, false);
    void* nf = FindField(cls, "nullItem");
    if (!clear.valid() || !nf || !api.field_get_offset) return false;
    size_t off = api.field_get_offset(nf);
    if (off < 0x10 || off > 0x4000) return false;
    char* nullItem = (char*) inst + off;
    if (!CReadable(nullItem, 0x10)) return false;
    bool ok = false;
    CCall(clear, set, {CArg::Val(nullItem)}, &ok, nullptr);
    return ok;
}

// Count how many equipped ids have CosmeticItem.canTryOn=true. Vanilla
// clients only allow an unowned item in a try-on zone when canTryOn is set,
// so this is the realistic upper bound of what Try-On Room Sync can show them.
int CTryOnCountCanTryOn(const GtCatalog& cat, const std::vector<std::string>& ids) {
    if (!cat.hasRaw() || cat.tryOnOff < 0 || ids.empty()) return -1;
    std::unordered_set<std::string> want(ids.begin(), ids.end());
    int found = 0;
    for (int i = 0; i < cat.count && !want.empty(); i++) {
        const char* e = cat.elem(i);
        if (!e || !CReadable(e + cat.nameOff, sizeof(void*))) continue;
        std::string id = CGTReadRawStr(e, cat.nameOff);
        if (id.empty() || !want.count(id)) continue;
        if (CReadable(e + cat.tryOnOff, 1) && e[cat.tryOnOff]) found++;
        want.erase(id);
    }
    return found;
}

// Inspect inTryOnRoom/currentWornSet/tryOnSet. Returns true when a fresh
// UpdateWornCosmetics(true) should be sent (entered zone, mirrored set, or an
// observed change in the equipped / try-on sets).
bool CTryOnScan(void* cls, void* inst, GtCatalog& cat, bool allowMirror) {
    if (!cls || !inst || !cat.hasRaw()) return false;
    void* rig = CGTGetLocalRig();
    void* rigCls = rig ? CClassOf(rig) : nullptr;
    bool inRoom = rig && rigCls && CReadFieldBool(rig, rigCls, "inTryOnRoom", false);
    if (!inRoom) {
        if (g_cos.tryOnWasInRoom) Log("cos tryon: left try-on zone");
        CTryOnForgetState();
        return false;
    }
    bool entered = !g_cos.tryOnWasInRoom;
    if (entered) {
        g_cos.tryOnWasInRoom = true;
        g_cos.tryOnMirrorSig.clear();
        g_cos.tryOnGameManaged = false;
        Log("cos tryon: entered try-on zone (inTryOnRoom=1)");
    }
    void* curSet = CTryOnControllerSet(cls, inst, "currentWornSet");
    void* trySet = CTryOnControllerSet(cls, inst, "tryOnSet");
    std::vector<std::string> worn = CTryOnSetIds(curSet, cat);
    std::string sigWorn = CTryOnSig(worn);
    std::vector<std::string> tryIds = CTryOnSetIds(trySet, cat);
    std::string sigTry = CTryOnSig(tryIds);
    bool changed = entered;
    bool mirrored = false;
    if (allowMirror && trySet && !sigWorn.empty()) {
        if (sigTry == sigWorn) {
            g_cos.tryOnMirrorSig = sigWorn;
            g_cos.tryOnGameManaged = false;
        } else if (sigTry.empty() ||
                   (!g_cos.tryOnMirrorSig.empty() && sigTry == g_cos.tryOnMirrorSig)) {
            if (curSet && CGTCopyCosmeticSet(trySet, curSet)) {
                mirrored = true;
                g_cos.tryOnMirrorSig = sigWorn;
                g_cos.tryOnGameManaged = false;
                changed = true;
                tryIds = worn;
                sigTry = sigWorn;
            }
        } else {
            // Populated by the game's own try-on UI (or another tool): leave it.
            if (!g_cos.tryOnGameManaged)
                Log("cos tryon: preserving game-managed tryOnSet (%zu item(s))", tryIds.size());
            g_cos.tryOnGameManaged = true;
        }
    }
    if (sigTry != g_cos.tryOnLastSeenSig) changed = true;
    if (sigWorn != g_cos.tryOnLastWornSig) {
        changed = true;
        g_cos.tryOnWornCount = (int) worn.size();
        int ct = CTryOnCountCanTryOn(cat, worn);
        if (ct >= 0) g_cos.tryOnCanTryOnCount = ct;
    }
    g_cos.tryOnLastSeenSig = sigTry;
    g_cos.tryOnLastWornSig = sigWorn;
    g_cos.tryOnLastCount = (int) tryIds.size();
    if (mirrored) Log("cos tryon: mirrored %zu equipped id(s) into tryOnSet", worn.size());
    return changed;
}

// Clearing on toggle-off: only clears tryOnSet when it still holds exactly
// what this menu mirrored, then broadcasts the empty set with the game RPC.
void CTryOnDisableCleanup() {
    void* cls = g_cos.adapterClass;
    void* inst = g_cos.adapterInst;
    if (!inst && cls) inst = CGTInstance(cls);
    if (g_cos.adapter == CA_GT && cls && inst && g_cos.tryOnWasInRoom &&
        !g_cos.tryOnMirrorSig.empty()) {
        GtCatalog cat;
        bool resend = false;
        if (CGTLoadCatalog(cls, inst, cat) && cat.hasRaw()) {
            void* trySet = CTryOnControllerSet(cls, inst, "tryOnSet");
            if (trySet) {
                std::vector<std::string> tryIds = CTryOnSetIds(trySet, cat);
                std::string sigTry = CTryOnSig(tryIds);
                if (!tryIds.empty() && sigTry == g_cos.tryOnMirrorSig &&
                    CGTClearCosmeticSetToNull(cls, inst, trySet)) {
                    resend = true;
                    Log("cos tryon: cleared mirrored tryOnSet on disable");
                }
            }
        }
        if (resend) {
            bool saved = g_cos.tryOnSync;
            g_cos.tryOnSync = false;
            CGTUpdateWorn(cls, inst, true);
            g_cos.tryOnSync = saved;
        }
    }
    CTryOnForgetState();
    g_cos.tryOnLastCount = 0;
    g_cos.tryOnWornCount = 0;
    g_cos.tryOnCanTryOnCount = 0;
}

void CTryOnStatus() {
    if (!g_cos.scanned) CDetect(false);
    void* cls = g_cos.adapterClass;
    void* inst = g_cos.adapterInst ? g_cos.adapterInst : CGTInstance(cls);
    g_cos.adapterInst = inst;
    if (g_cos.adapter != CA_GT || !cls || !inst) {
        if (g_menu) g_menu->Notify("Try-On Sync: Gorilla Tag cosmetics controller not available - enter a lobby first", 3.5f);
        return;
    }
    GtCatalog cat;
    bool haveCat = CGTLoadCatalog(cls, inst, cat) && cat.hasRaw();
    void* rig = CGTGetLocalRig();
    bool inRoom = false;
    if (rig) {
        void* rc = CClassOf(rig);
        if (rc) inRoom = CReadFieldBool(rig, rc, "inTryOnRoom", false);
    }
    std::vector<std::string> worn, tryIds;
    if (haveCat) {
        worn = CTryOnControllerSetIds(cls, inst, "currentWornSet", cat);
        tryIds = CTryOnControllerSetIds(cls, inst, "tryOnSet", cat);
    }
    int canTry = haveCat ? CTryOnCountCanTryOn(cat, worn) : -1;
    int zones = 0;
    if (void* zc = FindClassAnywhere("CosmeticTryOnNotifier")) zones += (int) FindObjectsOfType(zc).size();
    if (void* zc = FindClassAnywhere("CosmeticBoundaryTrigger")) zones += (int) FindObjectsOfType(zc).size();
    std::string s = std::string("Try-On Sync ") + (g_cos.tryOnSync ? "ON" : "OFF") +
                    " | zone: " + (inRoom ? "YES" : "NO") +
                    " | scene zones: " + std::to_string(zones) +
                    " | worn: " + std::to_string(worn.size()) +
                    " | canTryOn: " + (canTry >= 0 ? std::to_string(canTry) : std::string("?")) +
                    " | tryOnSet: " + std::to_string(tryIds.size());
    if (inRoom && !tryIds.empty()) {
        if (g_cos.tryOnGameManaged) s += " (game-managed)";
        else if (!g_cos.tryOnMirrorSig.empty() && g_cos.tryOnMirrorSig == CTryOnSig(worn)) s += " (mirrored)";
    }
    if (g_menu) g_menu->Notify(s, 6.f);
    Log("cos tryon status: %s", s.c_str());
    if (!inRoom && g_menu)
        g_menu->Notify("Step into a map try-on room / mirror area (VRRig.inTryOnRoom) - vanilla clients merge tryOnSet only while your rig is in the zone.", 7.f);
}

// Resolve CosmeticsController.UpdateWornCosmetics(bool sync) (fallback: the
// no-arg overload) once per class. Cached because method scanning every sync
// would be wasteful on the game thread.
MethodRef CGTFindUpdateWornMethod(void* cls) {
    static std::unordered_map<void*, MethodRef> cache;
    auto it = cache.find(cls);
    if (it != cache.end()) return it->second;
    MethodRef boolOne, noArg;
    const void* cur = cls;
    for (int depth = 0; cur && depth < 6; depth++) {
        void* iter = nullptr;
        const void* m = nullptr;
        while ((m = api.class_get_methods(cur, &iter))) {
            const char* mn = api.method_get_name ? api.method_get_name(m) : nullptr;
            if (!mn || strcmp(mn, "UpdateWornCosmetics") != 0) continue;
            uint32_t pc = api.method_get_param_count ? api.method_get_param_count(m) : 0;
            MethodRef mr = CMakeMethod(cur, m, mn);
            if (!mr.valid()) continue;
            if (pc == 1) {
                int k = CParamKind(m, 0);
                if ((k == 0x02 || k == 0x05 || k == 0x08 || k == 0x11) && !boolOne.valid())
                    boolOne = mr;
            } else if (pc == 0 && !noArg.valid()) {
                noArg = mr;
            }
        }
        if (boolOne.valid()) break;
        cur = api.class_get_parent(cur);
    }
    MethodRef pick = boolOne.valid() ? boolOne : noArg;
    cache.emplace(cls, pick);
    return pick;
}

bool CGTUpdateWorn(void* cls, void* inst, bool sync) {
    if (!cls || !inst) return false;
    MethodRef m = CGTFindUpdateWornMethod(cls);
    if (!m.valid() || !m.info) return false;
    uint32_t pc = api.method_get_param_count ? api.method_get_param_count(m.info) : 0;
    bool ok = false;
    if (pc == 1) CCall(m, inst, {CArg::Bool(sync)}, &ok, nullptr);
    else CCall(m, inst, {}, &ok, nullptr);
    return ok;
}

// Read the equipped cosmetic item ids of a VRRig's cosmeticSet/mergedSet.
// items is a managed CosmeticItem[]; read raw structs with catalog offsets.
std::vector<std::string> CGTReadRigSetIds(void* rig, void* rigCls, GtCatalog& cat) {
    std::vector<std::string> out;
    if (!rig || !rigCls || !cat.hasRaw()) return out;
    static const char* kSetFields[] = {"cosmeticSet", "mergedSet"};
    for (const char* setName : kSetFields) {
        void* sf = FindField(rigCls, setName);
        if (!sf) continue;
        void* set = nullptr;
        if (!CReadRefField(rig, sf, set) || !set || !CReadable(set, 0x10)) continue;
        void* setCls = CClassOf(set);
        if (!setCls) continue;
        void* itf = FindField(setCls, "items");
        if (!itf) continue;
        void* arr = nullptr;
        if (!CReadRefField(set, itf, arr) || !arr || !CReadable(arr, 0x20)) continue;
        uint32_t n = ArrayLength(arr);
        if (n > 64) n = 64;
        const char* base = (const char*) arr + 0x20;
        out.clear();
        for (uint32_t i = 0; i < n; i++) {
            const char* e = base + (size_t) i * (size_t) cat.elemSize;
            if (!CReadable(e + cat.nameOff, sizeof(void*))) continue;
            std::string id = CGTReadRawStr(e, cat.nameOff);
            if (id.empty() || id == "NOTHING" || id == "null") continue;
            out.push_back(id);
        }
        if (!out.empty()) return out;
    }
    return out;
}

// Read currentWornSet item ids from the CosmeticsController instance.
std::vector<std::string> CGTReadWornSetIds(void* cls, void* inst, GtCatalog& cat) {
    std::vector<std::string> out;
    if (!cls || !inst || !cat.hasRaw()) return out;
    void* sf = FindField(cls, "currentWornSet");
    if (!sf) sf = FindField(cls, "tryOnSet");
    if (!sf) return out;
    void* set = nullptr;
    if (!CReadRefField(inst, sf, set) || !set || !CReadable(set, 0x10)) return out;
    void* setCls = CClassOf(set);
    if (!setCls) return out;
    void* itf = FindField(setCls, "items");
    if (!itf) return out;
    void* arr = nullptr;
    if (!CReadRefField(set, itf, arr) || !arr || !CReadable(arr, 0x20)) return out;
    uint32_t n = ArrayLength(arr);
    if (n > 64) n = 64;
    const char* base = (const char*) arr + 0x20;
    for (uint32_t i = 0; i < n; i++) {
        const char* e = base + (size_t) i * (size_t) cat.elemSize;
        if (!CReadable(e + cat.nameOff, sizeof(void*))) continue;
        std::string id = CGTReadRawStr(e, cat.nameOff);
        if (id.empty() || id == "NOTHING" || id == "null") continue;
        out.push_back(id);
    }
    return out;
}

void CSyncRememberGranted(const std::vector<std::string>& ids) {
    for (const std::string& id : ids) {
        if (id.empty() || id == "NOTHING" || id == "null" || id.size() > 120) continue;
        if (g_cos.syncGrantedSet.insert(id).second && g_cos.syncGrantedIds.size() < 4096)
            g_cos.syncGrantedIds.push_back(id);
    }
}

bool CGTApplyItem(const CosItem& it) {
    void* cls = g_cos.adapterClass;
    void* inst = g_cos.adapterInst ? g_cos.adapterInst : CGTInstance(cls);
    g_cos.adapterInst = inst;
    if (!cls || !inst) return false;
    if (!it.id.empty() && it.id != "NOTHING" && it.id != "null") {
        CSyncRememberGranted({it.id});
        CGTAllowIdsQuiet({it.id});
    }
    // Catalog entries are structs boxed by get_Item; re-fetch the entry from the
    // live list by index so a stale/unrooted box can never be passed to the game.
    void* itemObj = it.obj;
    GtCatalog cat;
    CPins itemPins;
    if (it.catIdx >= 0 && CGTLoadCatalog(cls, inst, cat) && it.catIdx < cat.count) {
        void* fresh = nullptr;
        if (CGTGetItem(cat, it.catIdx, fresh)) itemObj = itemPins.add(fresh);
    }
    if (!itemObj) return false;
    void* set = nullptr;
    void* sf = FindField(cls, "currentWornSet");
    if (!sf) sf = FindField(cls, "tryOnSet");
    if (sf) {
        // Only read a reference field as an 8-byte pointer; a value-type set would overrun.
        CReadRefField(inst, sf, set);
    }
    if (!set) {
        MethodRef gs = FindMethod(cls, "get_currentWornSet", {}, false);
        bool gok = false;
        CCall(gs, inst, {}, &gok, &set);
        if (!gok) set = nullptr;
    }
    if (!set) return false;
    // Scan ApplyCosmeticItemToSet overloads: (set, item, bool/int, bool/int)
    bool any = false;
    const void* cur = cls;
    for (int depth = 0; cur && depth < 6 && !any; depth++) {
        void* iter = nullptr;
        const void* m = nullptr;
        while ((m = api.class_get_methods(cur, &iter))) {
            const char* mn = api.method_get_name ? api.method_get_name(m) : nullptr;
            if (!mn || strcmp(mn, "ApplyCosmeticItemToSet") != 0) continue;
            uint32_t pc = api.method_get_param_count ? api.method_get_param_count(m) : 0;
            if (pc != 4) continue;
            int k0 = CParamKind(m, 0), k1 = CParamKind(m, 1), k2 = CParamKind(m, 2), k3 = CParamKind(m, 3);
            if ((k0 != 0x12 && k0 != 0x11 && k0 != 0x15) ||
                (k1 != 0x12 && k1 != 0x11 && k1 != 0x15)) continue;
            if (k2 != 0x02 && k2 != 0x05 && k2 != 0x08 && k2 != 0x11) continue;
            if (k3 != 0x02 && k3 != 0x05 && k3 != 0x08 && k3 != 0x11) continue;
            MethodRef mr = CMakeMethod(cur, m, mn);
            if (!mr.valid()) continue;
            bool ok = false;
            CCall(mr, inst, {CArg::Obj(set), CArg::Obj(itemObj), CArg::Int(0), CArg::Int(1)}, &ok, nullptr);
            if (ok) any = true;
        }
        cur = api.class_get_parent(cur);
    }
    if (any) {
        CGTUpdateWorn(cls, inst, true);
        CCall(FindMethod(cls, "UpdateWardrobeModelsAndButtons", {}, false), inst, {}, nullptr, nullptr);
    }
    return any;
}

// Flip owned/unlocked flags and zero costs on a catalog entry, remembering the
// original values for Restore Saved Cosmetics. Only touches fields whose real
// type matches (bool/byte/int/enum/float), so unrelated fields are never hit.
bool CUnlockEntryFields(void* obj) {
    if (!obj || !CReadable(obj, 0x10)) return false;
    void* ecls = CClassOf(obj);
    if (!ecls || !CReadable(ecls, 0x10)) return false;
    bool did = false;
    void* iter = nullptr;
    const void* f = nullptr;
    while ((f = api.class_get_fields(ecls, &iter))) {
        const char* fn = api.field_get_name ? api.field_get_name(f) : nullptr;
        if (!fn) continue;
        if (api.field_get_offset && api.field_get_offset(f) < 0x10) continue;
        std::string lower = CLower(fn);
        int fk = CFieldKind(f);
        bool boolName = (CContains(lower, "owned") || CContains(lower, "unlock") ||
                         CContains(lower, "purchased") || CContains(lower, "available") ||
                         lower == "cantryon" || CContains(lower, "canuse"));
        bool intName = (CContains(lower, "owned") || CContains(lower, "unlock") ||
                        CContains(lower, "purchased"));
        bool costName = (CContains(lower, "cost") || CContains(lower, "price"));
        if (boolName && (fk == 0x02 || fk == 0x05)) {
            uint8_t b = 0;
            if (GetInstanceFieldRaw(obj, f, &b, sizeof(b))) {
                if (!b) {
                    bool seen = false;
                    for (auto& s : g_cos.savedBools)
                        if (s.obj == obj && s.field == f) { seen = true; break; }
                    if (!seen && g_cos.savedBools.size() < 4096)
                        g_cos.savedBools.push_back({obj, f, b});
                    uint8_t one = 1;
                    SetInstanceFieldRaw(obj, f, &one, sizeof(one));
                }
                did = true;
            }
        } else if (intName && (fk == 0x08 || fk == 0x11)) {
            int32_t v = 0;
            if (GetInstanceFieldRaw(obj, f, &v, sizeof(v))) {
                if (v != 1) {
                    bool seen = false;
                    for (auto& s : g_cos.savedInts)
                        if (s.obj == obj && s.field == f) { seen = true; break; }
                    if (!seen && g_cos.savedInts.size() < 4096)
                        g_cos.savedInts.push_back({obj, f, v});
                    int32_t one = 1;
                    SetInstanceFieldRaw(obj, f, &one, sizeof(one));
                }
                did = true;
            }
        } else if (costName && (fk == 0x08 || fk == 0x11 || fk == 0x0c)) {
            int32_t v = 0;
            if (GetInstanceFieldRaw(obj, f, &v, sizeof(v))) {
                if (v != 0) {
                    bool seen = false;
                    for (auto& s : g_cos.savedInts)
                        if (s.obj == obj && s.field == f) { seen = true; break; }
                    if (!seen && g_cos.savedInts.size() < 4096)
                        g_cos.savedInts.push_back({obj, f, v});
                    int32_t z = 0;
                    SetInstanceFieldRaw(obj, f, &z, sizeof(z));
                }
                did = true;
            }
        }
    }
    return did;
}

void CGTRefreshWardrobe() {
    void* cls = g_cos.adapterClass;
    void* inst = g_cos.adapterInst ? g_cos.adapterInst : CGTInstance(cls);
    if (!cls || !inst) return;
    // RefreshWardrobesAfterUnlockChange does the button/model refresh and fires
    // OnCosmeticsUpdated; older builds only have the two individual updates.
    MethodRef r = FindMethod(cls, "RefreshWardrobesAfterUnlockChange", {}, false);
    if (r.valid())
        CCall(r, inst, {}, nullptr, nullptr);
    else
        CCall(FindMethod(cls, "UpdateWardrobeModelsAndButtons", {}, false), inst, {}, nullptr, nullptr);
    CGTUpdateWorn(cls, inst, true);
}

// Give a specific set of GT cosmetic ids to the local player. The real gate is
// VRRig._playerOwnedCosmetics (IsItemAllowed checks it), so that HashSet is the
// primary write. unlockedCosmetics/category lists are filled in the same pass
// so the game's own wardrobe shows the items. Everything is saved for Restore.
//
// Fast path: read item ids/categories straight out of _allCosmetics' backing
// array, dedupe list membership with hash sets, and append the raw struct data
// via List<T>.Add. No boxing and no reflection-based struct equality.
void CGTGiveIds(const std::vector<std::string>& ids) {
    auto tStart = std::chrono::steady_clock::now();
    auto tMark = tStart;
    auto msSince = [&](const char* label) -> long long {
        auto now = std::chrono::steady_clock::now();
        long long ms = (long long) std::chrono::duration_cast<std::chrono::milliseconds>(now - tMark).count();
        tMark = now;
        if (label) Log("cos gt timing: %s %lld ms", label, ms);
        return ms;
    };
    void* cls = g_cos.adapterClass;
    void* inst = g_cos.adapterInst ? g_cos.adapterInst : CGTInstance(cls);
    g_cos.adapterInst = inst;
    if (!cls || !inst || ids.empty()) {
        if (g_menu) g_menu->Notify("Gorilla Tag controller not found - enter a room first", 3.f);
        return;
    }
    GtCatalog cat;
    bool haveCat = CGTLoadCatalog(cls, inst, cat);
    bool useRaw = haveCat && cat.hasRaw();
    struct GtGive { std::string id; int idx; int cat; bool thr; };
    std::vector<GtGive> items;
    std::unordered_set<std::string> wanted(ids.begin(), ids.end());
    std::unordered_set<std::string> seen;
    if (useRaw) {
        items.reserve(wanted.size());
        for (int i = 0; i < cat.count && items.size() < 4096; i++) {
            const char* e = cat.elem(i);
            std::string id = CGTReadRawStr(e, cat.nameOff);
            if (id.empty() || !wanted.count(id)) continue;
            if (!seen.insert(id).second) continue;
            int c = -1;
            if (cat.catOff >= 0) memcpy(&c, e + cat.catOff, sizeof(c));
            uint8_t thr = 0;
            if (cat.thrOff >= 0) thr = (uint8_t) e[cat.thrOff];
            items.push_back({id, i, c, thr != 0});
        }
    } else if (haveCat) {
        items.reserve(wanted.size());
        for (int i = 0; i < cat.count && items.size() < 4096; i++) {
            void* obj = nullptr;
            if (!CGTGetItem(cat, i, obj)) continue;
            CPins pin;
            void* p = pin.add(obj);
            std::string id = CGTItemName(cat, p);
            if (id.empty() || !wanted.count(id)) continue;
            if (!seen.insert(id).second) continue;
            items.push_back({id, i, CGTItemCat(cat, p), CGTItemThrowable(cat, p)});
        }
    }
    if (items.empty()) {
        for (auto& id : ids)
            if (!id.empty() && id != "NOTHING" && id != "null" && seen.insert(id).second)
                items.push_back({id, -1, -1, false});
    }
    if (items.empty()) {
        if (g_menu) g_menu->Notify("No Gorilla Tag cosmetics in the catalog to give", 3.f);
        return;
    }
    msSince("catalog");
    {
        std::vector<std::string> granted;
        granted.reserve(items.size());
        for (auto& it : items) granted.push_back(it.id);
        CSyncRememberGranted(granted);
    }

    int ownedAdded = 0, concatAdded = 0, listAdded = 0;
    // 1) VRRig._playerOwnedCosmetics - the actual IsItemAllowed gate.
    void* rig = CGTGetLocalRig();
    void* owned = CGTGetOwnedSet(rig);
    if (owned) {
        for (auto& it : items) {
            if (CListAddString(owned, it.id)) {
                g_cos.addedListItems.push_back({owned, it.id});
                ownedAdded++;
            }
        }
    }
    msSince("owned");
    // 2) concatStringCosmeticsAllowed. GT raw-concatenates ids without spaces;
    //    read the FULL string (CReadInstStr clips to 160 chars) and write once.
    void* cf = FindField(cls, "concatStringCosmeticsAllowed");
    if (!cf) cf = FindField(cls, "concatStringOfCosmeticsAllowed");
    if (cf && CFieldKind(cf) == 0x0e) {
        void* csp = nullptr;
        std::string orig;
        if (GetInstanceFieldRaw(inst, cf, &csp, sizeof(csp)) && csp && CReadable(csp, 0x14))
            orig = ReadStringRaw(csp);
        if (orig.size() > 512 * 1024) orig.resize(512 * 1024);
        std::string next = orig;
        size_t need = orig.size();
        for (auto& it : items) need += it.id.size();
        next.reserve(need);
        for (auto& it : items) {
            if (next.find(it.id) != std::string::npos) continue;
            next += it.id;
            concatAdded++;
        }
        if (concatAdded > 0) {
            bool saved = false;
            for (auto& s : g_cos.savedStrings)
                if (s.obj == inst && s.field == cf) { saved = true; break; }
            if (!saved && g_cos.savedStrings.size() < 64)
                g_cos.savedStrings.push_back({inst, cf, orig});
            if (!CWriteInstStr(inst, cf, next)) concatAdded = 0;
        }
    }
    msSince("concat");
    // 3) unlockedCosmetics + the matching per-category unlocked list.
    if (useRaw) {
        static const struct { int cat; const char* field; } kMap[] = {
                {1, "unlockedHats"}, {3, "unlockedFaces"}, {2, "unlockedBadges"},
                {4, "unlockedPaws"}, {6, "unlockedFurs"}, {7, "unlockedShirts"},
                {10, "unlockedPants"}, {9, "unlockedArms"}, {8, "unlockedBacks"},
                {5, "unlockedChests"}, {11, "unlockedTagFX"}, {12, "unlockedEars"},
                {13, "unlockedNoses"}, {14, "unlockedGlasses"}, {15, "unlockedEyes"},
                {16, "unlockedMouths"}, {17, "unlockedHair"}, {18, "unlockedFacialHair"},
                {19, "unlockedNeck"}, {20, "unlockedHoverboards"},
        };
        void* uList = nullptr;
        void* uf = FindField(cls, "unlockedCosmetics");
        if (uf) CReadRefField(inst, uf, uList);
        if (uList && !CReadable(uList, 0x10)) uList = nullptr;
        void* catLists[21] = {};
        for (auto& m : kMap) {
            if (m.cat < 1 || m.cat > 20) continue;
            void* f = FindField(cls, m.field);
            void* l = nullptr;
            if (f) CReadRefField(inst, f, l);
            if (l && CReadable(l, 0x10)) catLists[m.cat] = l;
        }
        void* throwList = nullptr;
        {
            void* f = FindField(cls, "unlockedThrowables");
            void* l = nullptr;
            if (f) CReadRefField(inst, f, l);
            if (l && CReadable(l, 0x10)) throwList = l;
        }
        // Explicit id sets + direct backing-array appends, one batch per list.
        std::unordered_map<void*, CGtListBatch> batches;
        auto getBatch = [&](void* list) -> CGtListBatch* {
            auto it = batches.find(list);
            if (it == batches.end()) {
                CGtListBatch b;
                b.init(list, cat.elemSize, cat.nameOff);
                it = batches.emplace(list, b).first;
            }
            return it->second.ok ? &it->second : nullptr;
        };
        for (auto& it : items) {
            if (it.idx < 0 || it.idx >= cat.count) continue;
            const char* e = cat.elem(it.idx);
            if (!e) continue;
            void* targets[2] = {uList, nullptr};
            if (it.cat >= 1 && it.cat <= 20)
                targets[1] = (it.cat == 4 && it.thr) ? throwList : catLists[it.cat];
            for (void* list : targets) {
                if (!list) continue;
                CGtListBatch* b = getBatch(list);
                if (!b || b->have.count(it.id)) continue;
                if (b->append(e)) {
                    b->have.insert(it.id);
                    g_cos.addedObjListIds.push_back({list, it.id});
                    listAdded++;
                }
            }
        }
        for (auto& kv : batches) kv.second.flush();
    } else if (haveCat) {
        // Fallback for builds without raw list access: boxed Add path.
        void* uf = FindField(cls, "unlockedCosmetics");
        void* uList = nullptr;
        if (uf) CReadRefField(inst, uf, uList);
        static const struct { int cat; const char* field; } kMap[] = {
                {1, "unlockedHats"}, {3, "unlockedFaces"}, {2, "unlockedBadges"},
                {4, "unlockedPaws"}, {6, "unlockedFurs"}, {7, "unlockedShirts"},
                {10, "unlockedPants"}, {9, "unlockedArms"}, {8, "unlockedBacks"},
                {5, "unlockedChests"}, {11, "unlockedTagFX"}, {12, "unlockedEars"},
                {13, "unlockedNoses"}, {14, "unlockedGlasses"}, {15, "unlockedEyes"},
                {16, "unlockedMouths"}, {17, "unlockedHair"}, {18, "unlockedFacialHair"},
                {19, "unlockedNeck"}, {20, "unlockedHoverboards"},
        };
        auto addTo = [&](void* list, const std::string& id, void* obj) {
            if (!list || !CReadable(list, 0x10) || !obj) return;
            void* lcls = CClassOf(list);
            if (!lcls) return;
            MethodRef add = FindMethod(lcls, "Add", {TS::Wildcard(0)}, false);
            if (!add.valid()) return;
            bool aok = false;
            CCall(add, list, {CArg::Obj(obj)}, &aok, nullptr);
            if (aok) {
                g_cos.addedObjListIds.push_back({list, id});
                listAdded++;
            }
        };
        for (auto& it : items) {
            if (it.idx < 0) continue;
            void* obj = nullptr;
            if (!CGTGetItem(cat, it.idx, obj)) continue;
            CPins pin;
            void* p = pin.add(obj);
            addTo(uList, it.id, p);
            const char* field = nullptr;
            for (auto& m : kMap)
                if (m.cat == it.cat) { field = m.field; break; }
            if (it.cat == 4 && it.thr) field = "unlockedThrowables";
            if (field) {
                void* f = FindField(cls, field);
                void* list = nullptr;
                if (f) CReadRefField(inst, f, list);
                addTo(list, it.id, p);
            }
        }
    }
    msSince("lists");
    CGTRefreshWardrobe();
    msSince("refresh");
    g_cos.unlockApplied = true;
    g_cos.lastError.clear();
    Log("cos gt give: ids=%zu cat=%d raw=%d owned=+%d concat=+%d lists=+%d rig=%p set=%p total=%lld ms",
        items.size(), haveCat ? 1 : 0, useRaw ? 1 : 0, ownedAdded, concatAdded, listAdded, rig, owned,
        (long long) std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - tStart).count());
    if (g_menu) {
        g_menu->Notify("GT cosmetics: " + std::to_string(items.size()) + " item(s) | owned +" +
                       std::to_string(ownedAdded) + " | lists +" + std::to_string(listAdded) +
                       " | allow-list +" + std::to_string(concatAdded), 4.5f);
    }
}

void CGTGiveAllToSelf(const std::vector<CosItem>& raw) {
    std::vector<std::string> ids;
    std::unordered_set<std::string> seen;
    for (auto& it : raw) {
        if (it.id.empty() || it.id == "NOTHING" || it.id == "null") continue;
        if (seen.insert(it.id).second) ids.push_back(it.id);
    }
    if (ids.empty()) {
        // Catalog may not have been scanned yet; read it directly.
        void* cls = g_cos.adapterClass;
        void* inst = g_cos.adapterInst ? g_cos.adapterInst : CGTInstance(cls);
        GtCatalog cat;
        if (cls && inst && CGTLoadCatalog(cls, inst, cat)) {
            for (int i = 0; i < cat.count; i++) {
                void* obj = nullptr;
                if (!CGTGetItem(cat, i, obj)) continue;
                std::string id = CGTItemName(cat, obj);
                if (!id.empty() && seen.insert(id).second) ids.push_back(id);
            }
        }
    }
    if (ids.empty()) {
        if (g_menu) g_menu->Notify("No Gorilla Tag cosmetics in the catalog to give", 3.f);
        return;
    }
    CGTGiveIds(ids);
}

void CGTUnlockAll(const std::vector<CosItem>& raw) {
    // GT UnlockItem is server-authoritative and O(n^2) (FindIndex + repeated
    // string concat), so use the fast local owned-set/list path instead.
    CGTGiveAllToSelf(raw);
}

void CGTUnequipIds(const std::vector<std::string>& ids) {
    void* cls = g_cos.adapterClass;
    void* inst = g_cos.adapterInst ? g_cos.adapterInst : CGTInstance(cls);
    g_cos.adapterInst = inst;
    if (!cls || !inst) return;
    void* set = nullptr;
    void* sf = FindField(cls, "currentWornSet");
    if (!sf) sf = FindField(cls, "tryOnSet");
    if (sf) CReadRefField(inst, sf, set);
    if (!set) {
        bool gok = false;
        CCall(FindMethod(cls, "get_currentWornSet", {}, false), inst, {}, &gok, &set);
        if (!gok) set = nullptr;
    }
    if (!set) return;
    MethodRef rem;
    const void* cur = cls;
    for (int depth = 0; cur && depth < 6 && !rem.valid(); depth++) {
        void* iter = nullptr;
        const void* m = nullptr;
        while ((m = api.class_get_methods(cur, &iter))) {
            const char* mn = api.method_get_name ? api.method_get_name(m) : nullptr;
            if (!mn || strcmp(mn, "RemoveCosmeticItemFromSet") != 0) continue;
            uint32_t pc = api.method_get_param_count ? api.method_get_param_count(m) : 0;
            if (pc != 3) continue;
            int k0 = CParamKind(m, 0), k1 = CParamKind(m, 1), k2 = CParamKind(m, 2);
            if (k0 != 0x12 && k0 != 0x11 && k0 != 0x15) continue;
            if (k1 != 0x0e) continue;
            if (k2 != 0x02 && k2 != 0x08 && k2 != 0x05) continue;
            rem = CMakeMethod(cur, m, mn);
            if (rem.valid()) break;
        }
        cur = api.class_get_parent(cur);
    }
    if (!rem.valid()) return;
    for (auto& id : ids) {
        if (id.empty() || id == "NOTHING" || id == "null") continue;
        CCall(rem, inst, {CArg::Obj(set), CArg::Str(id), CArg::Bool(true)}, nullptr, nullptr);
    }
    CGTRefreshWardrobe();
}

void CDetect(bool force);

// ===========================================================================
// v5.0 online sync: local auto-resync + ME-to-ME remote display mode
// ===========================================================================
MethodRef CSyncRigSetActiveMethod(void* rigCls) {
    static std::unordered_map<void*, MethodRef> cache;
    auto it = cache.find(rigCls);
    if (it != cache.end()) return it->second;
    MethodRef found;
    const void* cur = rigCls;
    for (int depth = 0; cur && depth < 6 && !found.valid(); depth++) {
        void* iter = nullptr;
        const void* m = nullptr;
        while ((m = api.class_get_methods(cur, &iter))) {
            const char* mn = api.method_get_name ? api.method_get_name(m) : nullptr;
            if (!mn || strcmp(mn, "SetCosmeticsActive") != 0) continue;
            uint32_t pc = api.method_get_param_count ? api.method_get_param_count(m) : 0;
            if (pc != 1) continue;
            int k = CParamKind(m, 0);
            if (k != 0x02 && k != 0x05 && k != 0x08) continue;
            found = CMakeMethod(cur, m, mn);
            if (found.valid()) break;
        }
        cur = api.class_get_parent(cur);
    }
    cache.emplace(rigCls, found);
    return found;
}

void CSyncCallRigActive(void* rig, void* rigCls) {
    if (!rig || !rigCls || !IsAlive(rig)) return;
    MethodRef m = CSyncRigSetActiveMethod(rigCls);
    if (m.valid()) CCall(m, rig, {CArg::Bool(false)}, nullptr, nullptr);
}

// VRRig._temporaryCosmetics (HashSet<string>): items listed here pass
// IsItemAllowed() on this client, which lets ActivateCosmetics render a remote
// rig's ME-synced cosmetic even when this client does not own it.
void* CSyncRigTempSet(void* rig, void* rigCls) {
    if (!rig || !rigCls) return nullptr;
    static std::unordered_map<void*, void*> cache;
    auto it = cache.find(rigCls);
    void* f = nullptr;
    if (it == cache.end()) {
        f = FindField(rigCls, "_temporaryCosmetics");
        if (!f) f = FindField(rigCls, "TemporaryCosmetics");
        cache.emplace(rigCls, f);
    } else {
        f = it->second;
    }
    if (f) {
        int k = CFieldKind(f);
        if (k == 0x0e || k == 0x12 || k == 0x14 || k == 0x15 || k == 0x1c || k == 0x1d) {
            void* temp = nullptr;
            if (CReadRefField(rig, f, temp) && temp && CReadable(temp, 0x10)) return temp;
            return nullptr;
        }
    }
    MethodRef getter = FindMethod(rigCls, "get_TemporaryCosmetics", {}, false);
    if (getter.valid()) {
        bool ok = false;
        void* temp = nullptr;
        CCall(getter, rig, {}, &ok, &temp);
        if (ok && temp && CReadable(temp, 0x10)) return temp;
    }
    return nullptr;
}

void CSyncRemoteClear() {
    for (auto& rec : g_cos.syncRemoteRigs) {
        void* target = (rec.rigHandle && api.gchandle_get_target) ? api.gchandle_get_target(rec.rigHandle) : rec.rig;
        if (target && IsAlive(target)) {
            void* temp = nullptr;
            if (rec.temp && CReadable(rec.temp, 0x10)) temp = rec.temp;
            else {
                void* rigCls = CClassOf(target);
                if (rigCls) temp = CSyncRigTempSet(target, rigCls);
            }
            if (temp) {
                for (const std::string& id : rec.added) CListRemoveString(temp, id);
                if (!rec.added.empty()) {
                    void* rigCls = CClassOf(target);
                    if (rigCls) CSyncCallRigActive(target, rigCls);
                }
            }
        }
        SafeGcHandleFree(rec.rigHandle);
    }
    g_cos.syncRemoteRigs.clear();
}

void CSyncLocalTick(void* cls, void* inst, GtCatalog* cat, float now) {
    if (!cls || !inst) return;
    bool dirty = false;
    // v5.1 try-on room sync runs on its own toggle so it also works with
    // auto-resync off. CTryOnScan only acts while the local rig is in a map
    // try-on zone (VRRig.inTryOnRoom) and leaves a game-populated tryOnSet
    // alone. It returns true on zone entry, a fresh mirror, or a set change
    // so the RPC is re-sent with the updated tryOnSet.
    if (g_cos.tryOnSync || g_cos.tryOnWasInRoom) {
        if (cat && cat->hasRaw() && CTryOnScan(cls, inst, *cat, g_cos.tryOnSync)) dirty = true;
    }
    if (!g_cos.syncAuto) {
        if (dirty && CGTUpdateWorn(cls, inst, true)) g_cos.syncNextResync = now + 8.f;
        return;
    }
    void* rig = CGTGetLocalRig();
    void* owned = CGTGetOwnedSet(rig);
    bool rigChanged = (rig != g_cos.syncLocalRig) || (owned != g_cos.syncOwnedSet);
    if (rigChanged) {
        g_cos.syncLocalRig = rig;
        g_cos.syncOwnedSet = owned;
        if (rig && owned && !g_cos.syncGrantedIds.empty()) {
            int added = 0;
            for (const std::string& id : g_cos.syncGrantedIds) {
                if (CListAddString(owned, id)) {
                    if (g_cos.addedListItems.size() < 16384)
                        g_cos.addedListItems.push_back({owned, id});
                    added++;
                }
            }
            if (added > 0) {
                dirty = true;
                Log("cos sync: rig/owned set changed, re-allowed %d id(s)", added);
            }
        }
        if (rig && !g_cos.syncGrantedIds.empty() && !g_cos.syncLoggedOnce) {
            g_cos.syncLoggedOnce = true;
            Log("cos sync: tracking local rig=%p owned=%p granted=%zu", rig, owned,
                g_cos.syncGrantedIds.size());
        }
    }
    bool haveCat = cat && cat->hasRaw();
    std::vector<std::string> worn;
    if (haveCat) worn = CGTReadWornSetIds(cls, inst, *cat);
    bool wipeSuspect = false;
    if (owned && !worn.empty()) {
        for (const std::string& id : worn) {
            if (!g_cos.syncGrantedSet.count(id)) continue;
            if (CListAddString(owned, id)) {
                if (g_cos.addedListItems.size() < 16384)
                    g_cos.addedListItems.push_back({owned, id});
                dirty = true;
                wipeSuspect = true;
            }
        }
    }
    // Round-robin probe of granted ids so a PlayFab SaveOwnedCosmetics clear is
    // also detected while wearing only vanilla-owned items.
    if (owned && !g_cos.syncGrantedIds.empty() && !wipeSuspect) {
        int total = (int) g_cos.syncGrantedIds.size();
        int probes = std::min(24, total);
        int added = 0;
        for (int k = 0; k < probes; k++) {
            int idx = g_cos.syncProbeIdx % total;
            g_cos.syncProbeIdx = (g_cos.syncProbeIdx + 1) % total;
            const std::string& id = g_cos.syncGrantedIds[(size_t) idx];
            if (CListAddString(owned, id)) {
                if (g_cos.addedListItems.size() < 16384)
                    g_cos.addedListItems.push_back({owned, id});
                added++;
            }
        }
        if (added > 0) {
            wipeSuspect = true;
            dirty = true;
        }
    }
    if (wipeSuspect && owned) {
        int added = 0;
        for (const std::string& id : g_cos.syncGrantedIds) {
            if (CListAddString(owned, id)) {
                if (g_cos.addedListItems.size() < 16384)
                    g_cos.addedListItems.push_back({owned, id});
                added++;
            }
        }
        Log("cos sync: allow-list loss detected, re-allowed %d id(s)", added);
    }
    bool wornChanged = (worn != g_cos.syncLastWorn);
    if (wornChanged) {
        g_cos.syncLastWorn = worn;
        dirty = true;
    }
    if (dirty) g_cos.syncNextResync = 0.f;
    if (dirty || now >= g_cos.syncNextResync) {
        // UpdateWornCosmetics(true): re-activates the local worn set against
        // the allow-list AND sends RPC_UpdateCosmeticsWithTryonPacked to others.
        if (CGTUpdateWorn(cls, inst, true)) g_cos.syncNextResync = now + 8.f;
        else g_cos.syncNextResync = now + 2.f;
    }
}

void CSyncRemoteTick(void* rigCls, GtCatalog& cat, float now) {
    (void) now;
    if (!rigCls) return;
    std::vector<void*> rigs = FindObjectsOfType(rigCls);
    void* localRig = CGTGetLocalRig();
    for (auto& rec : g_cos.syncRemoteRigs) rec.seen = false;
    for (void* rig : rigs) {
        if (!rig || !IsAlive(rig)) continue;
        if (rig == localRig) continue;
        if (GetInstBool(rig, rigCls, "isOfflineVRRig", false)) continue;
        if (GetInstBool(rig, rigCls, "isMyPlayer", false)) continue;
        int recIdx = -1;
        for (size_t r = 0; r < g_cos.syncRemoteRigs.size(); r++) {
            if (g_cos.syncRemoteRigs[r].rig == rig) { recIdx = (int) r; break; }
        }
        if (recIdx < 0) {
            if (g_cos.syncRemoteRigs.size() >= 64) continue;
            CosState::SyncRemoteRig rec;
            rec.rig = rig;
            rec.rigHandle = api.gchandle_new ? api.gchandle_new(rig, true) : 0;
            g_cos.syncRemoteRigs.push_back(std::move(rec));
            recIdx = (int) g_cos.syncRemoteRigs.size() - 1;
        }
        CosState::SyncRemoteRig& rec = g_cos.syncRemoteRigs[(size_t) recIdx];
        rec.seen = true;
        void* temp = CSyncRigTempSet(rig, rigCls);
        rec.temp = temp;
        std::vector<std::string> want = CGTReadRigSetIds(rig, rigCls, cat);
        std::string sig;
        sig.reserve(want.size() * 24);
        for (const std::string& id : want) { sig += id; sig += '|'; }
        if (sig == rec.sig) continue;
        rec.sig = sig;
        if (!temp) continue;
        bool changed = false;
        for (size_t a = 0; a < rec.added.size();) {
            const std::string& id = rec.added[a];
            if (std::find(want.begin(), want.end(), id) == want.end()) {
                if (CListRemoveString(temp, id)) changed = true;
                rec.added[a] = rec.added.back();
                rec.added.pop_back();
            } else {
                a++;
            }
        }
        for (const std::string& id : want) {
            if (std::find(rec.added.begin(), rec.added.end(), id) != rec.added.end()) continue;
            if (CListAddString(temp, id)) {
                rec.added.push_back(id);
                changed = true;
            }
        }
        if (changed) {
            CSyncCallRigActive(rig, rigCls);
            Log("cos me-sync: remote rig=%p equipped=%zu tempAdded=%zu -> refreshed", rig,
                want.size(), rec.added.size());
        }
    }
    for (size_t r = 0; r < g_cos.syncRemoteRigs.size();) {
        CosState::SyncRemoteRig& rec = g_cos.syncRemoteRigs[r];
        if (rec.seen) { r++; continue; }
        void* target = (rec.rigHandle && api.gchandle_get_target) ? api.gchandle_get_target(rec.rigHandle) : rec.rig;
        if (target && IsAlive(target)) {
            void* temp = (rec.temp && CReadable(rec.temp, 0x10)) ? rec.temp : nullptr;
            if (temp) {
                for (const std::string& id : rec.added) CListRemoveString(temp, id);
                if (!rec.added.empty()) {
                    void* rc = CClassOf(target);
                    if (rc) CSyncCallRigActive(target, rc);
                }
            }
        }
        SafeGcHandleFree(rec.rigHandle);
        g_cos.syncRemoteRigs[r] = std::move(g_cos.syncRemoteRigs.back());
        g_cos.syncRemoteRigs.pop_back();
    }
}

void CSyncTick() {
    if (!g_cos.scanned) {
        if (g_menu && g_menu->isGt) CDetect(false);
        if (!g_cos.scanned) return;
    }
    if (g_cos.adapter != CA_GT) return;
    float now = g_menu ? g_menu->realNow : 0.f;
    if (now < g_cos.syncNextTick) return;
    g_cos.syncNextTick = now + 1.0f;
    void* cls = g_cos.adapterClass;
    void* inst = g_cos.adapterInst ? g_cos.adapterInst : CGTInstance(cls);
    g_cos.adapterInst = inst;
    if (!cls) return;
    if (!g_cos.meAllowRemote && !g_cos.syncRemoteRigs.empty()) CSyncRemoteClear();
    if (!inst) return;
    GtCatalog cat;
    bool haveCat = CGTLoadCatalog(cls, inst, cat) && cat.hasRaw();
    if (g_cos.syncAuto || g_cos.tryOnSync || g_cos.tryOnWasInRoom)
        CSyncLocalTick(cls, inst, haveCat ? &cat : nullptr, now);
    if (g_cos.meAllowRemote) {
        void* rigCls = g_menu ? g_menu->gtRigCls : nullptr;
        if (!rigCls) rigCls = FindClassAnywhere("VRRig");
        if (rigCls && haveCat) CSyncRemoteTick(rigCls, cat, now);
    }
}

void CSyncForceNow() {
    void* cls = g_cos.adapterClass;
    void* inst = g_cos.adapterInst ? g_cos.adapterInst : CGTInstance(cls);
    g_cos.adapterInst = inst;
    g_cos.syncNextTick = 0.f;
    g_cos.syncNextResync = 0.f;
    if (!cls || !inst) {
        if (g_menu) g_menu->Notify("GT CosmeticsController not found - enter a lobby first", 2.8f);
        return;
    }
    std::vector<std::string> worn;
    GtCatalog cat;
    bool haveCat = CGTLoadCatalog(cls, inst, cat) && cat.hasRaw();
    if (haveCat) worn = CGTReadWornSetIds(cls, inst, cat);
    if (haveCat && (g_cos.tryOnSync || g_cos.tryOnWasInRoom))
        CTryOnScan(cls, inst, cat, g_cos.tryOnSync);
    if (!worn.empty()) CGTAllowIdsQuiet(worn);
    bool ok = CGTUpdateWorn(cls, inst, true);
    std::string s = ok ? "Cosmetics sync sent (" + std::to_string(worn.size()) + " equipped item(s))"
                       : "Cosmetics sync failed - UpdateWornCosmetics unavailable";
    if (g_menu) g_menu->Notify(s, 2.8f);
    Log("cos sync now: ok=%d worn=%zu granted=%zu", ok ? 1 : 0, worn.size(), g_cos.syncGrantedIds.size());
}

// ===========================================================================
// Adapter: Photon.VR (The Day It Began and Photon.VR games)
// ===========================================================================
void* CTdibManager(void* cls) {
    if (!cls) return nullptr;
    void* mgr = nullptr;
    bool ok = false;
    CCall(FindMethod(cls, "get_Manager", {}, false), nullptr, {}, &ok, &mgr);
    if (ok && mgr && IsAlive(mgr)) return mgr;
    static const char* kStaticFields[] = {"<Manager>k__BackingField", "Manager", "manager", "Instance", "instance", nullptr};
    for (int i = 0; kStaticFields[i]; i++) {
        void* f = FindField(cls, kStaticFields[i]);
        if (!f) continue;
        mgr = nullptr;
        if (GetStaticFieldRaw(f, &mgr, sizeof(mgr)) && mgr && IsAlive(mgr)) return mgr;
    }
    for (void* o : FindObjectsOfType(cls))
        if (o && IsAlive(o)) return o;
    return nullptr;
}

void* CTdibDict(void* cls, void* mgr) {
    if (!cls || !mgr) return nullptr;
    void* dict = nullptr;
    void* f = FindField(cls, "<Cosmetics>k__BackingField");
    if (!f) f = FindField(cls, "Cosmetics");
    if (CReadRefField(mgr, f, dict)) return dict;
    bool ok = false;
    CCall(FindMethod(cls, "get_Cosmetics", {}, false), mgr, {}, &ok, &dict);
    return ok ? dict : nullptr;
}

bool CTdibSetCosmetic(const std::string& slot, const std::string& item) {
    void* cls = g_cos.adapterClass;
    void* mgr = g_cos.adapterInst ? g_cos.adapterInst : CTdibManager(cls);
    g_cos.adapterInst = mgr;
    if (!cls || !mgr) return false;
    void* dict = CTdibDict(cls, mgr);
    if (!g_cos.savedTdibValid && dict) {
        if (CDictStringPairs(dict, g_cos.savedTdib)) g_cos.savedTdibValid = true;
    }
    if (dict) {
        void* dcls = CClassOf(dict);
        if (dcls) {
            MethodRef set = FindMethod(dcls, "set_Item", {TS::Wildcard(0), TS::Wildcard(0)}, false);
            if (!set.valid()) set = FindMethod(dcls, "Add", {TS::Wildcard(0), TS::Wildcard(0)}, false);
            CCall(set, dict, {CArg::Str(slot), CArg::Str(item)}, nullptr, nullptr);
        }
    }
    bool ok = false;
    MethodRef m = FindMethod(cls, "SetCosmetic", {TS::String(), TS::String()}, false);
    if (m.valid()) CCall(m, mgr, {CArg::Str(slot), CArg::Str(item)}, &ok, nullptr);
    if (dict) {
        MethodRef mall = FindMethod(cls, "SetCosmetics", {TS::Wildcard(0)}, false);
        if (mall.valid()) {
            bool aok = false;
            CCall(mall, mgr, {CArg::Obj(dict)}, &aok, nullptr);
            ok = ok || aok;
        }
    }
    return ok;
}

void CScanTdib(void* cls) {
    g_cos.adapter = CA_TDIB;
    g_cos.adapterName = "Photon.VR";
    g_cos.adapterClass = cls;
    g_cos.adapterInst = CTdibManager(cls);
    std::vector<CosItem> raw;
    void* mgr = g_cos.adapterInst;
    if (mgr) {
        void* dict = CTdibDict(cls, mgr);
        std::vector<std::pair<std::string, std::string>> pairs;
        if (CDictStringPairs(dict, pairs)) {
            for (auto& kv : pairs) {
                if (kv.first.empty()) continue;
                if (!kv.second.empty()) {
                    CosItem it; it.id = kv.second; it.label = kv.second; it.slot = kv.first;
                    CAddRawItem(raw, it);
                }
                CosItem none; none.id = "NOTHING"; none.label = "NOTHING (empty)"; none.slot = kv.first;
                CAddRawItem(raw, none);
            }
        }
        void* lp = nullptr;
        void* lf = FindField(cls, "LocalPlayer");
        if (lf) CReadRefField(mgr, lf, lp);
        void* pcls = CClassByName("Photon.VR.Player", "PhotonVRPlayer");
        if (lp && pcls) {
            void* list = nullptr;
            void* slf = FindField(pcls, "CosmeticSlots");
            if (CReadRefField(lp, slf, list)) {
                CPins pins;
                pins.add(list);
                std::vector<CosItem> tmp;
                CExtractCollection(list, tmp, 0);
                for (auto& it : tmp) CAddRawItem(raw, it);
                // Entries of CosmeticSlots use SlotName / Cosmetic fields.
                void* lcls = CClassOf(list);
                if (lcls) {
                    MethodRef gc = FindMethod(lcls, "get_Count", {}, false);
                    MethodRef gi = FindMethod(lcls, "get_Item", {TS::Int()}, false);
                    bool ok = false; void* r = nullptr;
                    CCall(gc, list, {}, &ok, &r);
                    int n = ok ? CUnboxInt(r, 0) : 0;
                    if (n > 64) n = 64;
                    for (int i = 0; i < n; i++) {
                        bool iok = false; void* e = nullptr;
                        CCall(gi, list, {CArg::Int(i)}, &iok, &e);
                        if (!iok || !e || !CReadable(e, 0x10)) continue;
                        void* ecls = CClassOf(e);
                        if (!ecls) continue;
                        std::string sn = CReadFieldStr(e, ecls, "SlotName");
                        std::string cv = CReadFieldStr(e, ecls, "Cosmetic");
                        if (sn.empty()) continue;
                        if (!cv.empty()) {
                            CosItem it; it.id = cv; it.label = cv; it.slot = sn;
                            CAddRawItem(raw, it);
                        }
                        CosItem none; none.id = "NOTHING"; none.label = "NOTHING (empty)"; none.slot = sn;
                        CAddRawItem(raw, none);
                    }
                }
            }
        }
    }
    // PhotonVRCosmeticsChanger carries test/catalog entries in some Photon.VR games.
    void* changerCls = CClassByName("Photon.VR.Testing", "PhotonVRCosmeticsChanger");
    if (changerCls) {
        int scanned = 0;
        for (void* comp : FindObjectsOfType(changerCls)) {
            if (!comp || !IsAlive(comp) || ++scanned > 4) continue;
            void* list = nullptr;
            void* f = FindField(changerCls, "Cosmetics");
            if (!CReadRefField(comp, f, list)) continue;
            CPins pins;
            pins.add(list);
            void* lcls = CClassOf(list);
            if (!lcls) continue;
            MethodRef gc = FindMethod(lcls, "get_Count", {}, false);
            MethodRef gi = FindMethod(lcls, "get_Item", {TS::Int()}, false);
            bool ok = false; void* r = nullptr;
            CCall(gc, list, {}, &ok, &r);
            int n = ok ? CUnboxInt(r, 0) : 0;
            if (n > 256) n = 256;
            for (int i = 0; i < n; i++) {
                bool iok = false; void* e = nullptr;
                CCall(gi, list, {CArg::Int(i)}, &iok, &e);
                if (!iok || !e || !CReadable(e, 0x10)) continue;
                void* ecls = CClassOf(e);
                if (!ecls) continue;
                std::string sn = CReadFieldStr(e, ecls, "SlotName");
                std::string cv = CReadFieldStr(e, ecls, "Cosmetic");
                if (sn.empty() || cv.empty()) continue;
                CosItem it; it.id = cv; it.label = cv; it.slot = sn;
                CAddRawItem(raw, it);
            }
        }
    }
    COrganizeSlots(raw);
    g_cos.detail = "PhotonVRManager slots=" + std::to_string(g_cos.slots.size()) +
                   " items=" + std::to_string(raw.size()) + (mgr ? "" : " (manager not found - join a lobby)");
}

bool CTdibRestore() {
    if (!g_cos.savedTdibValid) return false;
    int n = 0;
    for (auto& kv : g_cos.savedTdib) {
        if (CTdibSetCosmetic(kv.first, kv.second)) n++;
    }
    g_cos.savedTdibValid = false;
    if (g_menu) g_menu->Notify("Cosmetics restored: " + std::to_string(n) + " slot(s)", 2.4f);
    return n > 0;
}

// ===========================================================================
// Adapter: Fearing Gorilla (Rig equipped* / preview* fields + Rig.kob)
// ===========================================================================
const char* kFgEquipFields[] = {"equippedBadge", "equippedFace", "equippedHat", "equippedHoldable"};
const char* kFgPreviewFields[] = {"previewBadge", "previewFace", "previewHat", "previewHoldable"};
const char* kFgSlotNames[] = {"Badge", "Face", "Hat", "Holdable"};

bool CFgLooksLikeRig(void* cls) {
    if (!cls) return false;
    return FindField(cls, "equippedHat") && FindField(cls, "equippedBadge");
}

void* CFgLocalRig(void* cls) {
    if (!cls) return nullptr;
    for (void* r : FindObjectsOfType(cls)) {
        if (!r || !IsAlive(r)) continue;
        if (CReadFieldBool(r, cls, "isLocalRig", false)) return r;
    }
    return nullptr;
}

void CScanFG(void* cls) {
    g_cos.adapter = CA_FG;
    g_cos.adapterName = "Fearing Gorilla Rig";
    g_cos.adapterClass = cls;
    g_cos.adapterInst = CFgLocalRig(cls);
    std::vector<CosItem> raw;
    std::vector<void*> rigs = FindObjectsOfType(cls);
    if ((int) rigs.size() > 48) rigs.resize(48);
    for (int slot = 0; slot < 4; slot++) {
        for (void* r : rigs) {
            if (!r || !IsAlive(r)) continue;
            std::string v = CReadFieldStr(r, cls, kFgEquipFields[slot]);
            if (!v.empty() && v != "NOTHING") {
                CosItem it; it.id = v; it.label = v; it.slot = kFgSlotNames[slot];
                CAddRawItem(raw, it);
            }
        }
        CosItem none; none.id = "NOTHING"; none.label = "NOTHING (empty)"; none.slot = kFgSlotNames[slot];
        CAddRawItem(raw, none);
    }
    // allowedCosmeticIds can be a delimiter separated list on some builds.
    if (g_cos.adapterInst) {
        std::string allowed = CReadFieldStr(g_cos.adapterInst, cls, "allowedCosmeticIds");
        if (!allowed.empty() && allowed.size() <= 2000) {
            std::string tok;
            for (size_t i = 0; i <= allowed.size(); i++) {
                char c = i < allowed.size() ? allowed[i] : ',';
                if (c == ',' || c == ';' || c == '|' || c == ' ' || c == '\n' || c == '\t') {
                    if (tok.size() >= 2 && tok != "NOTHING") {
                        for (int s = 0; s < 4; s++) {
                            CosItem it; it.id = tok; it.label = tok; it.slot = kFgSlotNames[s];
                            CAddRawItem(raw, it);
                        }
                    }
                    tok.clear();
                } else {
                    tok.push_back(c);
                }
            }
        }
    }
    COrganizeSlots(raw);
    g_cos.detail = "Rig slots=4 items=" + std::to_string(raw.size()) +
                   (g_cos.adapterInst ? "" : " (local rig not found - enter a game)");
}

bool CFgApply(const std::string vals[4], const std::string prev[4], bool useKob) {
    void* cls = g_cos.adapterClass;
    void* rig = g_cos.adapterInst ? g_cos.adapterInst : CFgLocalRig(cls);
    g_cos.adapterInst = rig;
    if (!cls || !rig) return false;
    // Save originals once.
    for (int i = 0; i < 4; i++) {
        void* f = FindField(cls, kFgEquipFields[i]);
        if (!f) continue;
        bool seen = false;
        for (auto& s : g_cos.savedStrings)
            if (s.obj == rig && s.field == f) { seen = true; break; }
        if (!seen) g_cos.savedStrings.push_back({rig, f, CReadInstStr(rig, f)});
    }
    for (int i = 0; i < 4; i++) {
        void* pf = FindField(cls, kFgPreviewFields[i]);
        if (!pf) continue;
        bool seen = false;
        for (auto& s : g_cos.savedStrings)
            if (s.obj == rig && s.field == pf) { seen = true; break; }
        if (!seen) g_cos.savedStrings.push_back({rig, pf, CReadInstStr(rig, pf)});
    }
    bool ok = false;
    if (useKob) {
        MethodRef kob = FindMethod(cls, "kob",
                                   {TS::String(), TS::String(), TS::String(), TS::String(),
                                    TS::String(), TS::String(), TS::String(), TS::String()}, false);
        if (kob.valid()) {
            ok = CCall(kob, rig, {CArg::Str(vals[0]), CArg::Str(vals[1]), CArg::Str(vals[2]), CArg::Str(vals[3]),
                                  CArg::Str(prev[0]), CArg::Str(prev[1]), CArg::Str(prev[2]), CArg::Str(prev[3])},
                       nullptr, nullptr);
        }
    }
    if (!ok) {
        for (int i = 0; i < 4; i++) {
            void* f = FindField(cls, kFgEquipFields[i]);
            if (f) CWriteInstStr(rig, f, vals[i]);
            void* pf = FindField(cls, kFgPreviewFields[i]);
            if (pf) CWriteInstStr(rig, pf, vals[i]);
        }
        ok = true;
    }
    return ok;
}

void CFgApplySlot(const std::string& slotName, const std::string& value) {
    int idx = -1;
    for (int i = 0; i < 4; i++)
        if (CLower(kFgSlotNames[i]) == CLower(slotName)) { idx = i; break; }
    if (idx < 0) return;
    void* cls = g_cos.adapterClass;
    void* rig = g_cos.adapterInst ? g_cos.adapterInst : CFgLocalRig(cls);
    std::string cur[4], prev[4];
    for (int i = 0; i < 4; i++) {
        cur[i] = rig ? CReadFieldStr(rig, cls, kFgEquipFields[i]) : "";
        prev[i] = rig ? CReadFieldStr(rig, cls, kFgPreviewFields[i]) : "";
        if (cur[i].empty()) cur[i] = "NOTHING";
        if (prev[i].empty()) prev[i] = "NOTHING";
    }
    cur[idx] = value.empty() ? "NOTHING" : value;
    prev[idx] = cur[idx];
    CFgApply(cur, prev, true);
}

void CFgClearAll() {
    std::string vals[4] = {"NOTHING", "NOTHING", "NOTHING", "NOTHING"};
    std::string prev[4] = {"NOTHING", "NOTHING", "NOTHING", "NOTHING"};
    CFgApply(vals, prev, true);
}

void CFgRestoreAll() {
    if (g_cos.savedStrings.empty()) return;
    void* cls = g_cos.adapterClass;
    void* rig = g_cos.adapterInst;
    std::string cur[4], prev[4];
    for (int i = 0; i < 4; i++) {
        cur[i] = rig ? CReadFieldStr(rig, cls, kFgEquipFields[i]) : "NOTHING";
        prev[i] = rig ? CReadFieldStr(rig, cls, kFgPreviewFields[i]) : "NOTHING";
        if (cur[i].empty()) cur[i] = "NOTHING";
        if (prev[i].empty()) prev[i] = "NOTHING";
    }
    for (auto& s : g_cos.savedStrings) {
        if (!s.obj || !s.field) continue;
        CWriteInstStr(s.obj, s.field, s.val);
    }
    // Re-read the restored fields and sync them through Rig.kob.
    for (int i = 0; i < 4; i++) {
        cur[i] = rig ? CReadFieldStr(rig, cls, kFgEquipFields[i]) : "NOTHING";
        prev[i] = rig ? CReadFieldStr(rig, cls, kFgPreviewFields[i]) : "NOTHING";
        if (cur[i].empty()) cur[i] = "NOTHING";
        if (prev[i].empty()) prev[i] = "NOTHING";
    }
    CFgApply(cur, prev, true);
    g_cos.savedStrings.clear();
}

// ===========================================================================
// Generic IL2CPP cosmetics auto-scanner
// ===========================================================================
void* CClassInstance(void* cls) {
    for (auto& kv : g_cos.classInst)
        if (kv.first == cls) return (kv.second && IsAlive(kv.second)) ? kv.second : nullptr;
    return nullptr;
}

bool CGatherCandidateClasses(std::vector<void*>& classes, std::vector<std::string>& names) {
    if (!api.image_get_class_count || !api.image_get_class) return false;
    if (Images().empty()) RefreshImages();
    for (auto& e : Images()) {
        if (!e.image) continue;
        const char* iname = e.name ? e.name : "";
        if (strncmp(iname, "System", 6) == 0 || strncmp(iname, "UnityEngine", 11) == 0 ||
            strncmp(iname, "Unity.", 6) == 0 || strncmp(iname, "mscorlib", 8) == 0 ||
            strncmp(iname, "Mono.", 5) == 0 || strncmp(iname, "Photon", 6) == 0 ||
            strncmp(iname, "ExitGames", 9) == 0 || strncmp(iname, "Mirror", 6) == 0 ||
            strncmp(iname, "Unity.Netcode", 13) == 0 || strncmp(iname, "PlayFab", 7) == 0 ||
            strncmp(iname, "Oculus", 6) == 0 || strncmp(iname, "Meta", 4) == 0)
            continue;
        size_t n = api.image_get_class_count(e.image);
        if (n > 20000) n = 20000;
        for (size_t i = 0; i < n && classes.size() < 200; i++) {
            void* c = const_cast<void*>(api.image_get_class(e.image, i));
            if (!c || !CReadable(c, 0x10)) continue;
            const char* nm = api.class_get_name ? api.class_get_name(c) : nullptr;
            if (!nm || !*nm) continue;
            const char* ns = api.class_get_namespace ? api.class_get_namespace(c) : nullptr;
            std::string full = std::string(ns ? ns : "") + (ns && *ns ? "." : "") + nm;
            std::string lower = CLower(full);
            if (lower.rfind("unityengine.", 0) == 0 || lower.rfind("system.", 0) == 0 ||
                lower.rfind("tmpro.", 0) == 0 || lower.rfind("photon.", 0) == 0 ||
                lower.rfind("mirror.", 0) == 0 || lower.rfind("unity.netcode.", 0) == 0)
                continue;
            bool cand = false;
            if (CContains(lower, "cosmetic") || CContains(lower, "wardrobe") ||
                CContains(lower, "outfit") || CContains(lower, "loadout") ||
                CContains(lower, "accessor") || CContains(lower, "appearance") ||
                CContains(lower, "customiz") || CContains(lower, "customis") ||
                CContains(lower, "wearable"))
                cand = true;
            else if (CContains(lower, "skin") && !CContains(lower, "material") && !CContains(lower, "mesh") &&
                     !CContains(lower, "shader") && !CContains(lower, "texture") && !CContains(lower, "color") &&
                     !CContains(lower, "bone") && !CContains(lower, "weight"))
                cand = true;
            if (!cand) continue;
            classes.push_back(c);
            names.push_back(full);
        }
    }
    return !classes.empty();
}

int CEquipScore(const std::string& lower) {
    if (lower == "wearcosmetic" || lower == "wearitem") return 120;
    if (lower == "wear" || lower == "wearcosmetic") return 110;
    if (lower == "equipcosmetic" || lower == "equipitem") return 105;
    if (lower == "equip") return 100;
    if (lower == "setcosmetic" || lower == "setcosmeticitem") return 95;
    if (lower == "applycosmetic" || lower == "applycosmeticitem") return 90;
    if (lower == "changecosmetic" || lower == "changecosmetics") return 85;
    if (lower == "adopt") return 80;
    if (CContains(lower, "tryon")) return 75;
    if (CContains(lower, "wear")) return 70;
    if (CContains(lower, "equip")) return 68;
    if (CContains(lower, "cosmetic")) return 64;
    if (CContains(lower, "apply")) return 58;
    if (CContains(lower, "select")) return 54;
    if (CContains(lower, "put")) return 48;
    if (lower == "set" || lower == "setitem") return 44;
    return 0;
}

int CUnlockScore(const std::string& lower) {
    if (lower == "unlockitem" || lower == "unlockcosmetic") return 120;
    if (lower == "unlock") return 110;
    if (CContains(lower, "setunlocked")) return 100;
    if (CContains(lower, "grant")) return 90;
    if (CContains(lower, "addowned")) return 85;
    if (CContains(lower, "unlock") && !CContains(lower, "purchase") && !CContains(lower, "buy")) return 80;
    return 0;
}

int CUnequipScore(const std::string& lower) {
    if (lower == "takeoff" || lower == "unequip") return 120;
    if (lower == "removecosmetic" || lower == "removecosmeticitem") return 110;
    if (lower == "clearcosmetics" || lower == "clearallcosmetics" || lower == "resetcosmetics") return 100;
    if (lower == "clearall" || lower == "removeall") return 95;
    if (CContains(lower, "takeoff") || CContains(lower, "unequip")) return 90;
    if (CContains(lower, "remove") && CContains(lower, "cosmetic")) return 85;
    if (lower == "clear" || lower == "reset") return 70;
    return 0;
}

int CMatchSig(const void* m) {
    uint32_t pc = api.method_get_param_count ? api.method_get_param_count(m) : 999;
    if (pc == 1) {
        int k = CParamKind(m, 0);
        if (k == 0x0e) return 0; // (string)
        if (k == 0x08) return 2; // (int)
    } else if (pc == 2) {
        int k0 = CParamKind(m, 0), k1 = CParamKind(m, 1);
        if (k0 == 0x0e && k1 == 0x02) return 1; // (string, bool)
        if (k0 == 0x0e && k1 == 0x08) return 3; // (string, int)
        if ((k0 == 0x08 || k0 == 0x11) && k1 == 0x02) return 4; // (int/enum, bool)
    } else if (pc == 0) {
        return 5;
    }
    return -1;
}

bool CIsForbiddenName(const std::string& lower) {
    return CContains(lower, "purchase") || CContains(lower, "buy") || CContains(lower, "delete") ||
           CContains(lower, "destroy") || CContains(lower, "kick") || CContains(lower, "disconnect") ||
           CContains(lower, "quit") || CContains(lower, "leave") || CContains(lower, "ban");
}

void CAddCand(std::vector<CCand>& list, void* cls, void* inst, const void* m, const char* mn,
              int sig, int score, const std::string& clsName) {
    if (!m || !mn || sig < 0 || score <= 0) return;
    MethodRef mr = CMakeMethod(cls, m, mn);
    if (!mr.valid()) return;
    CCand c;
    c.cls = cls; c.inst = inst; c.m = mr; c.sig = sig; c.score = score; c.name = mn; c.clsName = clsName;
    list.push_back(c);
}

void CScanClassForCosmetics(void* cls, const std::string& clsName, std::vector<CosItem>& raw) {
    std::vector<void*> insts;
    void* singleton = nullptr;
    // Many catalogs are ScriptableObjects / singletons (e.g. CosmeticCatalog.Get())
    // which Object.FindObjectsOfType never returns; try the usual accessors first.
    static const char* kInstGetters[] = {
            "Get", "get_Instance", "get_instance", "GetInstance", "get_Loaded",
            "get_Catalog", "get_Config", "get_Current", "get_Data", nullptr
    };
    for (int i = 0; kInstGetters[i] && !singleton; i++) {
        MethodRef mg = FindMethod(cls, kInstGetters[i], {}, false);
        if (!mg.valid()) continue;
        void* r = nullptr;
        bool gok = false;
        CCall(mg, nullptr, {}, &gok, &r);
        if (gok && r && IsAlive(r) && CClassOf(r) == cls) singleton = r;
    }
    if (!singleton) {
        static const char* kInstFields[] = {
                "instance", "Instance", "<Instance>k__BackingField", "loaded", "Loaded",
                "current", "Current", "_instance", "catalog", "Catalog", nullptr
        };
        for (int i = 0; kInstFields[i] && !singleton; i++) {
            void* f = FindField(cls, kInstFields[i]);
            if (!f) continue;
            void* r = nullptr;
            if (GetStaticFieldRaw(f, &r, sizeof(r)) && r && IsAlive(r) && CClassOf(r) == cls)
                singleton = r;
        }
    }
    if (singleton) insts.push_back(singleton);
    {
        auto objs = FindObjectsOfType(cls);
        for (void* o : objs) {
            if (!o || !IsAlive(o) || o == singleton) continue;
            insts.push_back(o);
            if (insts.size() >= 4) break;
        }
    }
    void* inst = insts.empty() ? nullptr : insts[0];
    if (inst) g_cos.classInst.push_back({cls, inst});
    std::string clsLower = CLower(clsName);

    // --- methods
    const void* cur = cls;
    for (int depth = 0; cur && depth < 5; depth++) {
        void* iter = nullptr;
        const void* m = nullptr;
        while ((m = api.class_get_methods(cur, &iter))) {
            const char* mn = api.method_get_name ? api.method_get_name(m) : nullptr;
            if (!mn || !*mn) continue;
            std::string lower = CLower(mn);
            if (CIsForbiddenName(lower)) continue;
            uint32_t pc = api.method_get_param_count ? api.method_get_param_count(m) : 999;

            // Catalog getters
            if (pc == 0 && CReturnsCollection(m)) {
                bool catalogName = (lower == "get" || lower == "getall" || lower == "getcatalog" ||
                                    lower == "get_catalog" || lower == "get_all" || lower == "getallcosmetics" ||
                                    lower == "get_cosmetics" || lower == "get_allcosmetics" ||
                                    lower == "get_items" || lower == "get_available" || lower == "get_owned" ||
                                    lower == "get_definitions" || lower == "get_entries" || lower == "all" ||
                                    (CContains(lower, "cosmetic") && lower.rfind("get_", 0) == 0) ||
                                    (CContains(lower, "catalog") && lower.rfind("get", 0) == 0));
                if (catalogName) {
                    MethodRef mr = CMakeMethod(cur, m, mn);
                    if (mr.valid()) {
                        void* coll = nullptr;
                        bool ok = false;
                        if (inst) CCall(mr, inst, {}, &ok, &coll);
                        if ((!ok || !coll) && depth == 0) {
                            ok = false; coll = nullptr;
                            CCall(mr, nullptr, {}, &ok, &coll);
                        }
                        if (ok && coll && CReadable(coll, 0x10)) {
                            CPins pins;
                            pins.add(coll);
                            CExtractCollection(coll, raw, 0);
                        }
                    }
                }
            }

            // Equip / wear methods
            if (pc <= 2) {
                int sig = CMatchSig(m);
                if (pc == 0) {
                    // Only named wear/equip no-arg actions (refresh/apply set)
                    int sc = CEquipScore(lower);
                    int un = CUnequipScore(lower);
                    if (lower == "equipall" || lower == "wearall" || lower == "applycosmetics" ||
                        lower == "refreshcosmetics" || lower == "updateworncosmetics" ||
                        lower == "updatecosmetic" || lower == "refreshcosmetic") {
                        CCand c; c.cls = cls; c.inst = inst; c.m = CMakeMethod(cur, m, mn);
                        if (c.m.valid()) { c.sig = 5; c.score = 30; c.name = mn; c.clsName = clsName; g_cos.equipCands.push_back(c); }
                    }
                    (void) sc; (void) un;
                } else if (sig >= 0) {
                    int eq = CEquipScore(lower);
                    if (eq > 0) CAddCand(g_cos.equipCands, cls, inst, m, mn, sig, eq, clsName);
                    int un = CUnequipScore(lower);
                    if (un > 0) CAddCand(g_cos.unequipCands, cls, inst, m, mn, sig, un, clsName);
                    int ul = CUnlockScore(lower);
                    if (ul > 0) CAddCand(g_cos.unlockCands, cls, inst, m, mn, sig, ul, clsName);
                }
            }

            // Clear-everything no-arg methods
            if (pc == 0 && (lower == "clearcosmetics" || lower == "clearallcosmetics" ||
                            lower == "resetcosmetics" || lower == "unequipall" || lower == "clearall" ||
                            lower == "removeallcosmetics")) {
                CCand c; c.cls = cls; c.inst = inst; c.m = CMakeMethod(cur, m, mn);
                if (c.m.valid()) { c.sig = 5; c.score = 100; c.name = mn; c.clsName = clsName; g_cos.unequipCands.push_back(c); }
            }
        }
        cur = api.class_get_parent(cur);
    }

    // --- fields on instances (and safe static fields at offset < 0x10)
    for (int pass = 0; pass < 2; pass++) {
        void* target = pass == 0 ? inst : nullptr;
        if (pass == 0 && !target) continue;
        const void* c2 = cls;
        for (int depth = 0; c2 && depth < 4; depth++) {
            void* iter = nullptr;
            const void* f = nullptr;
            while ((f = api.class_get_fields(c2, &iter))) {
                const char* fn = api.field_get_name ? api.field_get_name(f) : nullptr;
                if (!fn || !*fn) continue;
                std::string lower = CLower(fn);
                size_t off = api.field_get_offset ? api.field_get_offset(f) : 0;
                if (pass == 0) {
                    if (off < 0x10) continue;
                    if (CFieldIsString(f)) {
                        if (CContains(lower, "equipped") || CContains(lower, "worn") ||
                            CContains(lower, "currentitem") || CContains(lower, "currentcosmetic") ||
                            CContains(lower, "selectedcosmetic") || CContains(lower, "preview")) {
                            bool dup = false;
                            for (auto& ef : g_cos.equipFields)
                                if (ef.obj == target && ef.field == f) { dup = true; break; }
                            if (!dup) g_cos.equipFields.push_back({target, f, lower});
                        }
                    }
                    if (CFieldIsCollection(f)) {
                        bool catField = CContains(lower, "cosmetic") || CContains(lower, "catalog") ||
                                        CContains(lower, "allitem") || CContains(lower, "allskin") ||
                                        CContains(lower, "items") || CContains(lower, "entries") ||
                                        CContains(lower, "skins") || CContains(lower, "hats") ||
                                        CContains(lower, "outfit") || CContains(lower, "accessor");
                        if (catField) {
                            void* coll = nullptr;
                            if (CReadRefField(target, f, coll) && CReadable(coll, 0x10)) {
                                CPins pins;
                                pins.add(coll);
                                CExtractCollection(coll, raw, 0);
                            }
                        }
                    }
                } else {
                    if (off >= 0x10) continue; // unsafe static field offset guess: only tiny statics
                    if (CFieldIsCollection(f)) {
                        bool catField = CContains(lower, "cosmetic") || CContains(lower, "catalog") ||
                                        CContains(lower, "items") || CContains(lower, "entries") ||
                                        CContains(lower, "skins") || CContains(lower, "hats") ||
                                        CContains(lower, "all");
                        if (!catField) continue;
                        void* coll = nullptr;
                        if (GetStaticFieldRaw(f, &coll, sizeof(coll)) && coll && CReadable(coll, 0x10)) {
                            CPins pins;
                            pins.add(coll);
                            CExtractCollection(coll, raw, 0);
                        }
                    }
                }
            }
            c2 = api.class_get_parent(c2);
        }
    }
    (void) clsLower;
}

void CScanGeneric() {
    g_cos.adapter = CA_GENERIC;
    g_cos.adapterName = "Auto-detected";
    g_cos.adapterClass = nullptr;
    g_cos.adapterInst = nullptr;
    g_cos.equipCands.clear();
    g_cos.unequipCands.clear();
    g_cos.unlockCands.clear();
    g_cos.equipFields.clear();
    g_cos.classInst.clear();
    g_cos.slots.clear();
    std::vector<void*> classes;
    std::vector<std::string> names;
    std::vector<CosItem> raw;
    if (!CGatherCandidateClasses(classes, names)) {
        g_cos.detail = "no cosmetic/wardrobe classes found";
        return;
    }
    for (size_t i = 0; i < classes.size(); i++) {
        CScanClassForCosmetics(classes[i], names[i], raw);
    }
    // Keep the most likely equip candidates first.
    auto byScore = [](const CCand& a, const CCand& b) {
        if (a.score != b.score) return a.score > b.score;
        return a.clsName < b.clsName;
    };
    std::stable_sort(g_cos.equipCands.begin(), g_cos.equipCands.end(), byScore);
    std::stable_sort(g_cos.unequipCands.begin(), g_cos.unequipCands.end(), byScore);
    std::stable_sort(g_cos.unlockCands.begin(), g_cos.unlockCands.end(), byScore);
    if (g_cos.equipCands.size() > 24) g_cos.equipCands.resize(24);
    if (g_cos.unequipCands.size() > 16) g_cos.unequipCands.resize(16);
    if (g_cos.unlockCands.size() > 16) g_cos.unlockCands.resize(16);
    COrganizeSlots(raw);
    std::string firstCls = classes.empty() ? "?" : names[0];
    g_cos.detail = "classes=" + std::to_string(classes.size()) + " items=" + std::to_string(raw.size()) +
                   " equip=" + std::to_string(g_cos.equipCands.size()) +
                   " unlock=" + std::to_string(g_cos.unlockCands.size()) +
                   " first=" + firstCls;
}

// ===========================================================================
// detection / operations
// ===========================================================================
bool CFieldIsBool(const void* field) {
    if (!field || !api.field_get_type) return false;
    return ParseType(api.field_get_type(field)).kind == 0x02;
}

bool CFieldIsInt(const void* field) {
    if (!field || !api.field_get_type) return false;
    return ParseType(api.field_get_type(field)).kind == 0x08;
}

void CDetect(bool force) {
    if (g_cos.scanned && !force) return;
    g_cos.scanned = true;
    g_cos.adapter = CA_NONE;
    g_cos.adapterName = "none";
    g_cos.detail.clear();
    g_cos.adapterClass = nullptr;
    g_cos.adapterInst = nullptr;
    g_cos.slots.clear();
    g_cos.slotIdx = 0;
    g_cos.itemIdx = 0;
    if (force) {
        g_cos.equipCands.clear();
        g_cos.unequipCands.clear();
        g_cos.unlockCands.clear();
        g_cos.equipFields.clear();
        g_cos.classInst.clear();
        g_cos.diagLogged = false;
    }

    void* gtCls = FindClass("GorillaNetworking", "CosmeticsController");
    if (!gtCls) gtCls = FindClassAnywhere("CosmeticsController");
    if (gtCls) {
        CScanGT(gtCls);
        Log("cos: adapter=GT %s", g_cos.detail.c_str());
        return;
    }
    void* pvCls = FindClass("Photon.VR", "PhotonVRManager");
    if (!pvCls) pvCls = FindClassAnywhere("PhotonVRManager");
    if (pvCls) {
        CScanTdib(pvCls);
        Log("cos: adapter=PhotonVR %s", g_cos.detail.c_str());
        return;
    }
    void* fgCls = g_menu ? g_menu->fgRigCls : nullptr;
    if (!fgCls || !CFgLooksLikeRig(fgCls)) {
        fgCls = FindClassAnywhere("Rig");
        if (fgCls && !CFgLooksLikeRig(fgCls)) fgCls = nullptr;
    }
    if (fgCls) {
        CScanFG(fgCls);
        Log("cos: adapter=FG %s", g_cos.detail.c_str());
        return;
    }
    CScanGeneric();
    g_cos.adapterName = "Auto-detected";
    Log("cos: adapter=Generic %s", g_cos.detail.c_str());
}

int CFlatBase(int si) {
    int flat = 0;
    for (int i = 0; i < si && i < (int) g_cos.slots.size(); i++)
        flat += (int) g_cos.slots[i].items.size();
    return flat;
}

int CRandInt(int mod) {
    if (mod <= 1) return 0;
    static uint32_t state = 0x9e3779b9u;
    uint32_t t = (uint32_t) ((g_menu ? g_menu->realNow : 0.f) * 1000.f) ^ (uint32_t) g_menu->tickCount;
    state = state * 1664525u + 1013904223u + t;
    return (int) ((state >> 8) % (uint32_t) mod);
}

bool CEquipAt(int si, int ii, bool quiet) {
    CDetect(false);
    if (g_cos.slots.empty()) {
        g_cos.lastError = "no cosmetic slots detected";
        if (!quiet && g_menu) g_menu->Notify("No cosmetics detected - use Auto-Detect All Cosmetics", 3.f);
        return false;
    }
    if (si < 0) si = 0;
    if (si >= (int) g_cos.slots.size()) si = (int) g_cos.slots.size() - 1;
    CosSlot& slot = g_cos.slots[si];
    if (slot.items.empty()) {
        g_cos.lastError = "slot has no items: " + slot.name;
        if (!quiet && g_menu) g_menu->Notify("Slot '" + slot.name + "' has no items", 2.4f);
        return false;
    }
    if (ii < 0) ii = 0;
    if (ii >= (int) slot.items.size()) ii = (int) slot.items.size() - 1;
    CosItem& item = slot.items[ii];
    g_cos.slotIdx = si;
    g_cos.itemIdx = ii;
    bool ok = false;

    switch (g_cos.adapter) {
        case CA_GT:
            ok = CGTApplyItem(item);
            if (!ok) g_cos.lastError = "GT ApplyCosmeticItemToSet failed";
            break;
        case CA_TDIB:
            ok = CTdibSetCosmetic(slot.name, item.id);
            if (!ok) g_cos.lastError = "PhotonVR SetCosmetic failed";
            break;
        case CA_FG:
            CFgApplySlot(slot.name, item.id);
            ok = true;
            g_cos.lastError.clear();
            break;
        case CA_GENERIC:
        default: {
            int flat = CFlatBase(si) + ii;
            for (auto& c : g_cos.equipCands) {
                if (c.sig == 5) continue;
                bool bok = false;
                switch (c.sig) {
                    case 0: CCall(c.m, c.inst, {CArg::Str(item.id)}, &bok, nullptr); break;
                    case 1: CCall(c.m, c.inst, {CArg::Str(item.id), CArg::Bool(true)}, &bok, nullptr); break;
                    case 2: CCall(c.m, c.inst, {CArg::Int(flat)}, &bok, nullptr); break;
                    case 3: CCall(c.m, c.inst, {CArg::Str(item.id), CArg::Int(0)}, &bok, nullptr); break;
                    case 4: CCall(c.m, c.inst, {CArg::Int(flat), CArg::Bool(true)}, &bok, nullptr); break;
                    default: break;
                }
                if (bok) {
                    ok = true;
                    g_cos.lastError.clear();
                    break;
                }
            }
            if (!ok) {
                std::string slotLower = CLower(slot.name);
                auto tryField = [&](const CEquipField& ef) -> bool {
                    if (!ef.obj || !ef.field || !IsAlive(ef.obj)) return false;
                    if (CLower(ef.name).find("preview") != std::string::npos) return false;
                    if (slotLower != "all" && ef.name.find(slotLower) == std::string::npos) return false;
                    bool seen = false;
                    for (auto& ss : g_cos.savedStrings)
                        if (ss.obj == ef.obj && ss.field == ef.field) { seen = true; break; }
                    if (!seen && g_cos.savedStrings.size() < 128)
                        g_cos.savedStrings.push_back({ef.obj, ef.field, CReadInstStr(ef.obj, ef.field)});
                    return CWriteInstStr(ef.obj, ef.field, item.id);
                };
                for (auto& ef : g_cos.equipFields) {
                    if (tryField(ef)) { ok = true; break; }
                }
                if (!ok && !g_cos.equipFields.empty()) {
                    if (tryField(g_cos.equipFields[0])) ok = true;
                }
                if (!ok) g_cos.lastError = "no callable Wear/Equip method or equipped field";
            }
            // Refresh / update methods (no-arg, 0 score equip cands).
            for (auto& c : g_cos.equipCands) {
                if (c.sig != 5) continue;
                bool rok = false;
                CCall(c.m, c.inst, {}, &rok, nullptr);
            }
            break;
        }
    }
    if (!quiet && g_menu) {
        if (ok) {
            g_menu->Notify("Equipped [" + slot.name + "] " + item.label, 2.2f);
        } else {
            g_menu->Notify("Equip failed: " + (g_cos.lastError.empty() ? std::string("unavailable") : g_cos.lastError), 2.8f);
        }
    }
    return ok;
}

bool CEquipSelected() {
    CDetect(false);
    if (g_cos.slots.empty()) {
        if (g_menu) g_menu->Notify("No cosmetics detected - use Auto-Detect All Cosmetics", 3.f);
        return false;
    }
    CClampSelection();
    return CEquipAt(g_cos.slotIdx, g_cos.itemIdx, false);
}

void CSlotCycle(int dir) {
    CDetect(false);
    if (g_cos.slots.empty()) {
        if (g_menu) g_menu->Notify("No cosmetic slots detected", 2.2f);
        return;
    }
    int n = (int) g_cos.slots.size();
    g_cos.slotIdx = (g_cos.slotIdx + (dir < 0 ? n - 1 : 1)) % n;
    g_cos.itemIdx = 0;
    if (g_menu) {
        auto& s = g_cos.slots[g_cos.slotIdx];
        g_menu->Notify("Slot " + std::to_string(g_cos.slotIdx + 1) + "/" + std::to_string(n) + ": " +
                       s.name + " (" + std::to_string(s.items.size()) + " items)", 2.2f);
    }
}

void CItemCycle(int dir) {
    CDetect(false);
    if (g_cos.slots.empty()) {
        if (g_menu) g_menu->Notify("No cosmetic slots detected", 2.2f);
        return;
    }
    CClampSelection();
    auto& items = g_cos.slots[g_cos.slotIdx].items;
    if (items.empty()) {
        if (g_menu) g_menu->Notify("This slot has no items", 2.2f);
        return;
    }
    int n = (int) items.size();
    g_cos.itemIdx = (g_cos.itemIdx + (dir < 0 ? n - 1 : 1)) % n;
    if (g_menu) {
        auto& it = items[g_cos.itemIdx];
        g_menu->Notify("Item " + std::to_string(g_cos.itemIdx + 1) + "/" + std::to_string(n) + ": " +
                       it.label + " [" + it.id + "]", 2.4f);
    }
}

bool CUnlockOne(const CosItem& it, int flat) {
    bool did = false;
    for (auto& c : g_cos.unlockCands) {
        if (c.sig == 5) continue;
        bool ok = false;
        switch (c.sig) {
            case 0: CCall(c.m, c.inst, {CArg::Str(it.id)}, &ok, nullptr); break;
            case 1: CCall(c.m, c.inst, {CArg::Str(it.id), CArg::Bool(true)}, &ok, nullptr); break;
            case 2: CCall(c.m, c.inst, {CArg::Int(flat)}, &ok, nullptr); break;
            case 3: CCall(c.m, c.inst, {CArg::Str(it.id), CArg::Int(0)}, &ok, nullptr); break;
            case 4: CCall(c.m, c.inst, {CArg::Int(flat), CArg::Bool(true)}, &ok, nullptr); break;
            default: break;
        }
        if (ok) { did = true; break; }
    }
    if (it.obj && CUnlockEntryFields(it.obj)) did = true;
    return did;
}

void CUnlockAll() {
    CDetect(false);
    if (g_cos.adapter == CA_GT) {
        std::vector<CosItem> raw;
        for (auto& s : g_cos.slots)
            for (auto& it : s.items) raw.push_back(it);
        CGTUnlockAll(raw);
        return;
    }
    if (g_cos.adapter != CA_GENERIC) {
        if (g_menu) g_menu->Notify("This game has no local unlock system - use Equip/Wear mods", 3.f);
        return;
    }
    int touched = 0;
    for (int si = 0; si < (int) g_cos.slots.size(); si++) {
        auto& slot = g_cos.slots[si];
        for (int i = 0; i < (int) slot.items.size() && touched < 400; i++) {
            if (CUnlockOne(slot.items[i], CFlatBase(si) + i)) touched++;
        }
    }
    // Add every discovered item id to owned/unlocked List<string> fields.
    for (auto& kv : g_cos.classInst) {
        void* inst = kv.second;
        if (!inst || !IsAlive(inst)) continue;
        void* cls = CClassOf(inst);
        if (!cls) continue;
        const void* c2 = cls;
        for (int depth = 0; c2 && depth < 4; depth++) {
            void* iter = nullptr;
            const void* f = nullptr;
            while ((f = api.class_get_fields(c2, &iter))) {
                const char* fn = api.field_get_name ? api.field_get_name(f) : nullptr;
                if (!fn) continue;
                if (api.field_get_offset && api.field_get_offset(f) < 0x10) continue;
                std::string lower = CLower(fn);
                if (!(CContains(lower, "unlock") || CContains(lower, "owned"))) continue;
                if (!CFieldIsCollection(f)) continue;
                void* list = nullptr;
                if (!CReadRefField(inst, f, list) || !CReadable(list, 0x10)) continue;
                void* lcls = CClassOf(list);
                const char* lcn = (lcls && api.class_get_name) ? api.class_get_name(lcls) : nullptr;
                if (!lcn || strncmp(lcn, "List`1", 6) != 0) continue;
                for (auto& slot : g_cos.slots) {
                    for (auto& it : slot.items) {
                        if (g_cos.addedListItems.size() >= 4096) break;
                        if (CListAddString(list, it.id))
                            g_cos.addedListItems.push_back({list, it.id});
                    }
                }
                touched++;
            }
            c2 = api.class_get_parent(c2);
        }
    }
    g_cos.unlockApplied = touched > 0;
    if (g_menu) {
        if (touched > 0) g_menu->Notify("Cosmetic unlock applied (" + std::to_string(touched) + " item(s))", 3.f);
        else g_menu->Notify("No cosmetic unlock methods/fields found", 3.f);
    }
    Log("cos generic unlock: touched=%d cands=%zu savedBools=%zu savedInts=%zu",
        touched, g_cos.unlockCands.size(), g_cos.savedBools.size(), g_cos.savedInts.size());
}

void CGiveAllToSelf() {
    CDetect(false);
    if (g_cos.adapter == CA_GT) {
        std::vector<CosItem> raw;
        for (auto& s : g_cos.slots)
            for (auto& it : s.items) raw.push_back(it);
        CGTGiveAllToSelf(raw);
        return;
    }
    if (g_cos.adapter == CA_GENERIC) {
        CUnlockAll();
        return;
    }
    if (g_cos.adapter == CA_TDIB) {
        int n = 0;
        for (auto& s : g_cos.slots)
            for (auto& it : s.items)
                if (it.id != "NOTHING") n++;
        if (g_menu) g_menu->Notify("Photon.VR has no unlock list - all " + std::to_string(n) +
                                   " item(s) are already wearable; use Equip/Presets", 4.f);
        return;
    }
    if (g_cos.adapter == CA_FG) {
        if (g_menu) g_menu->Notify("This game has no unlock list - rig cosmetics are already wearable; use Equip/Presets", 4.f);
        return;
    }
    if (g_menu) g_menu->Notify("No cosmetic system detected - run Auto-Detect All Cosmetics", 3.f);
}

void CUnlockSelected() {
    CDetect(false);
    CosItem* it = CSelectedItem();
    if (!it) {
        if (g_menu) g_menu->Notify("No item selected", 2.f);
        return;
    }
    CDetect(false);
    int flat = CFlatBase(g_cos.slotIdx) + g_cos.itemIdx;
    bool ok = false;
    if (g_cos.adapter == CA_GT) {
        CGTGiveIds({it->id});
        return;
    }
    if (g_cos.adapter == CA_GENERIC) ok = CUnlockOne(*it, flat);
    if (g_menu) g_menu->Notify(ok ? ("Unlock requested: " + it->label) : "Unlock not available for this item/game", 2.8f);
}

void CClearAllImpl(bool notifyUser) {
    CDetect(false);
    int n = 0;
    if (g_cos.adapter == CA_FG) {
        CFgClearAll();
        n = 1;
    } else if (g_cos.adapter == CA_TDIB) {
        int seen = 0;
        for (auto& slot : g_cos.slots) {
            if (++seen > 24) break;
            if (CTdibSetCosmetic(slot.name, "NOTHING")) n++;
        }
    } else if (g_cos.adapter == CA_GENERIC) {
        for (auto& c : g_cos.unequipCands) {
            if (c.sig != 5) continue;
            bool ok = false;
            CCall(c.m, c.inst, {}, &ok, nullptr);
            if (ok) n++;
        }
        for (int si = 0; si < (int) g_cos.slots.size(); si++) {
            auto& slot = g_cos.slots[si];
            if (slot.items.empty()) continue;
            int pick = (si == g_cos.slotIdx && g_cos.itemIdx < (int) slot.items.size()) ? g_cos.itemIdx : 0;
            CosItem& cur = slot.items[pick];
            int flat = CFlatBase(si) + pick;
            for (auto& c : g_cos.unequipCands) {
                if (c.sig == 5 || c.score < 80) continue;
                bool ok = false;
                switch (c.sig) {
                    case 0: CCall(c.m, c.inst, {CArg::Str(cur.id)}, &ok, nullptr); break;
                    case 1: CCall(c.m, c.inst, {CArg::Str(cur.id), CArg::Bool(false)}, &ok, nullptr); break;
                    case 2: CCall(c.m, c.inst, {CArg::Int(flat)}, &ok, nullptr); break;
                    case 3: CCall(c.m, c.inst, {CArg::Str(cur.id), CArg::Int(0)}, &ok, nullptr); break;
                    case 4: CCall(c.m, c.inst, {CArg::Int(flat), CArg::Bool(false)}, &ok, nullptr); break;
                    default: break;
                }
                if (ok) { n++; break; }
            }
        }
        for (auto& ef : g_cos.equipFields) {
            if (!ef.obj || !ef.field || !IsAlive(ef.obj)) continue;
            bool seen = false;
            for (auto& ss : g_cos.savedStrings)
                if (ss.obj == ef.obj && ss.field == ef.field) { seen = true; break; }
            if (!seen && g_cos.savedStrings.size() < 128)
                g_cos.savedStrings.push_back({ef.obj, ef.field, CReadInstStr(ef.obj, ef.field)});
            if (CWriteInstStr(ef.obj, ef.field, "")) n++;
        }
    } else if (g_cos.adapter == CA_GT) {
        std::vector<std::string> ids;
        for (auto& slot : g_cos.slots)
            for (auto& it : slot.items) ids.push_back(it.id);
        if (!ids.empty()) {
            CGTUnequipIds(ids);
            n = 1;
        }
    }
    if (notifyUser && g_menu) {
        if (n > 0) g_menu->Notify("Cleared cosmetics (" + std::to_string(n) + " action(s))", 2.6f);
        else g_menu->Notify("Current adapter has no clear/unequip method", 2.8f);
    }
}

void CRestoreGeneric() {
    if (!g_cos.addedObjListIds.empty()) {
        GtCatalog cat;
        bool haveCat = false;
        if (g_cos.adapter == CA_GT) {
            void* cls = g_cos.adapterClass;
            void* inst = g_cos.adapterInst ? g_cos.adapterInst : CGTInstance(cls);
            if (cls && inst) haveCat = CGTLoadCatalog(cls, inst, cat) && cat.hasRaw();
        }
        std::unordered_map<void*, std::unordered_set<std::string>> byList;
        for (auto& it : g_cos.addedObjListIds)
            if (it.list) byList[it.list].insert(it.id);
        for (auto& kv : byList)
            if (kv.first && IsAlive(kv.first))
                CGTListRemoveIds(kv.first, kv.second, haveCat ? &cat : nullptr);
        g_cos.addedObjListIds.clear();
    }
    for (auto it = g_cos.addedObjListItems.rbegin(); it != g_cos.addedObjListItems.rend(); ++it) {
        void* list = it->first;
        void* obj = it->second;
        if (!list || !IsAlive(list) || !obj) continue;
        void* lcls = CClassOf(list);
        if (!lcls) continue;
        MethodRef rem = FindMethod(lcls, "Remove", {TS::Wildcard(0)}, false);
        if (!rem.valid()) continue;
        CCall(rem, list, {CArg::Obj(obj)}, nullptr, nullptr);
    }
    g_cos.addedObjListItems.clear();
    for (auto it = g_cos.addedListItems.rbegin(); it != g_cos.addedListItems.rend(); ++it) {
        if (it->list && IsAlive(it->list)) CListRemoveString(it->list, it->id);
    }
    g_cos.addedListItems.clear();
    for (auto it = g_cos.savedInts.rbegin(); it != g_cos.savedInts.rend(); ++it) {
        if (it->obj && it->field && IsAlive(it->obj))
            SetInstanceFieldRaw(it->obj, it->field, &it->val, sizeof(it->val));
    }
    g_cos.savedInts.clear();
    for (auto it = g_cos.savedBools.rbegin(); it != g_cos.savedBools.rend(); ++it) {
        if (it->obj && it->field && IsAlive(it->obj))
            SetInstanceFieldRaw(it->obj, it->field, &it->val, sizeof(it->val));
    }
    g_cos.savedBools.clear();
    for (auto it = g_cos.savedStrings.rbegin(); it != g_cos.savedStrings.rend(); ++it) {
        if (it->obj && it->field && IsAlive(it->obj)) CWriteInstStr(it->obj, it->field, it->val);
    }
    g_cos.savedStrings.clear();
    g_cos.unlockApplied = false;
}

bool CRestoreCore() {
    if (!g_cos.scanned) return false;
    CDetect(false);
    bool any = false;
    switch (g_cos.adapter) {
        case CA_TDIB:
            if (g_cos.savedTdibValid) {
                int n = 0;
                for (auto& kv : g_cos.savedTdib)
                    if (CTdibSetCosmetic(kv.first, kv.second)) n++;
                g_cos.savedTdibValid = false;
                any = n > 0 || true;
            }
            break;
        case CA_FG:
            if (!g_cos.savedStrings.empty()) {
                CFgRestoreAll();
                any = true;
            }
            break;
        case CA_GENERIC:
            any = !g_cos.savedStrings.empty() || !g_cos.savedBools.empty() ||
                  !g_cos.savedInts.empty() || !g_cos.addedListItems.empty();
            CRestoreGeneric();
            break;
        case CA_GT:
            any = !g_cos.savedStrings.empty() || !g_cos.savedBools.empty() ||
                  !g_cos.savedInts.empty() || !g_cos.addedObjListItems.empty() ||
                  !g_cos.addedObjListIds.empty() || !g_cos.addedListItems.empty();
            CRestoreGeneric();
            if (any) CGTRefreshWardrobe();
            break;
        default:
            break;
    }
    return any;
}

void CRestore() {
    bool any = CRestoreCore();
    if (g_menu) g_menu->Notify(any ? "Original cosmetic state restored" : "Nothing to restore", 2.4f);
}

void CApplyPreset(bool randomMode) {
    CDetect(false);
    if (g_cos.slots.empty()) {
        if (g_menu) g_menu->Notify("No cosmetic slots detected - run Detect first", 3.f);
        return;
    }
    int applied = 0;
    int slotsTried = 0;
    if (!randomMode) g_cos.presetStep++;
    for (int si = 0; si < (int) g_cos.slots.size() && slotsTried < 24; si++) {
        auto& slot = g_cos.slots[si];
        if (slot.items.empty()) continue;
        slotsTried++;
        int pick = randomMode ? CRandInt((int) slot.items.size())
                              : (g_cos.presetStep % (int) slot.items.size());
        if (CEquipAt(si, pick, true)) applied++;
    }
    CClampSelection();
    if (g_menu) {
        g_menu->Notify(std::string(randomMode ? "Random outfit" : "Cycled outfit") + ": " +
                       std::to_string(applied) + " slot(s) equipped", 2.8f);
    }
    Log("cos preset: random=%d applied=%d step=%d", randomMode ? 1 : 0, applied, g_cos.presetStep);
}

void CUnequipSelected() {
    CDetect(false);
    if (g_cos.slots.empty()) {
        if (g_menu) g_menu->Notify("No cosmetic slots detected", 2.2f);
        return;
    }
    CClampSelection();
    auto& slot = g_cos.slots[g_cos.slotIdx];
    bool ok = false;
    if (g_cos.adapter == CA_FG) {
        CFgApplySlot(slot.name, "NOTHING");
        ok = true;
    } else if (g_cos.adapter == CA_TDIB) {
        ok = CTdibSetCosmetic(slot.name, "NOTHING");
    } else if (g_cos.adapter == CA_GT) {
        std::vector<std::string> ids;
        for (auto& it : slot.items) ids.push_back(it.id);
        CGTUnequipIds(ids);
        ok = !ids.empty();
    } else if (g_cos.adapter == CA_GENERIC) {
        CosItem* cur = CSelectedItem();
        int flat = CFlatBase(g_cos.slotIdx) + g_cos.itemIdx;
        if (cur) {
            for (auto& c : g_cos.unequipCands) {
                if (c.sig == 5) continue;
                bool bok = false;
                switch (c.sig) {
                    case 0: CCall(c.m, c.inst, {CArg::Str(cur->id)}, &bok, nullptr); break;
                    case 1: CCall(c.m, c.inst, {CArg::Str(cur->id), CArg::Bool(false)}, &bok, nullptr); break;
                    case 2: CCall(c.m, c.inst, {CArg::Int(flat)}, &bok, nullptr); break;
                    case 3: CCall(c.m, c.inst, {CArg::Str(cur->id), CArg::Int(0)}, &bok, nullptr); break;
                    case 4: CCall(c.m, c.inst, {CArg::Int(flat), CArg::Bool(false)}, &bok, nullptr); break;
                    default: break;
                }
                if (bok) { ok = true; break; }
            }
        }
        if (!ok) {
            std::string slotLower = CLower(slot.name);
            for (auto& ef : g_cos.equipFields) {
                if (!ef.obj || !ef.field || !IsAlive(ef.obj)) continue;
                if (CLower(ef.name).find("preview") != std::string::npos) continue;
                if (slotLower != "all" && ef.name.find(slotLower) == std::string::npos) continue;
                bool seen = false;
                for (auto& ss : g_cos.savedStrings)
                    if (ss.obj == ef.obj && ss.field == ef.field) { seen = true; break; }
                if (!seen && g_cos.savedStrings.size() < 128)
                    g_cos.savedStrings.push_back({ef.obj, ef.field, CReadInstStr(ef.obj, ef.field)});
                if (CWriteInstStr(ef.obj, ef.field, "")) { ok = true; break; }
            }
        }
    }
    if (g_menu) g_menu->Notify(ok ? ("Unequipped slot: " + slot.name) : "Unequip not available here", 2.4f);
}

std::string CStatusString() {
    CDetect(false);
    char buf[512];
    std::string slotInfo = "(none)";
    if (!g_cos.slots.empty()) {
        CClampSelection();
        auto& s = g_cos.slots[g_cos.slotIdx];
        slotInfo = s.name + " " + std::to_string(g_cos.slotIdx + 1) + "/" + std::to_string(g_cos.slots.size()) +
                   " items=" + std::to_string(s.items.size());
    }
    snprintf(buf, sizeof(buf), "Cosmetics: %s | %s | slot %s | saved=%zu/%zu/%zu%s%s",
             g_cos.adapterName.c_str(), g_cos.detail.c_str(), slotInfo.c_str(),
             g_cos.savedStrings.size(), g_cos.savedBools.size(), g_cos.savedInts.size(),
             (g_cos.adapter == CA_TDIB && g_cos.savedTdibValid) ? " | tdib backup" : "",
             g_cos.lastError.empty() ? "" : " | err: ");
    std::string out = buf;
    if (!g_cos.lastError.empty()) out += g_cos.lastError;
    return out;
}

void CDiag() {
    CDetect(true);
    Log("cos diag: %s", CStatusString().c_str());
    for (auto& s : g_cos.slots) {
        Log("cos slot '%s' items=%zu", s.name.c_str(), s.items.size());
        for (size_t i = 0; i < s.items.size() && i < 8; i++)
            Log("  cos item[%zu] id='%s' label='%s'", i, s.items[i].id.c_str(), s.items[i].label.c_str());
    }
    for (size_t i = 0; i < g_cos.equipCands.size() && i < 12; i++) {
        auto& c = g_cos.equipCands[i];
        Log("cos equip cand[%zu] %s::%s sig=%d score=%d", i, c.clsName.c_str(), c.name.c_str(), c.sig, c.score);
    }
    for (size_t i = 0; i < g_cos.unlockCands.size() && i < 8; i++) {
        auto& c = g_cos.unlockCands[i];
        Log("cos unlock cand[%zu] %s::%s sig=%d score=%d", i, c.clsName.c_str(), c.name.c_str(), c.sig, c.score);
    }
    Log("cos fields: equipFields=%zu classes=%zu", g_cos.equipFields.size(), g_cos.classInst.size());
    if (g_menu) g_menu->Notify("Cosmetic diagnostics: " + std::to_string(g_cos.slots.size()) +
                               " slot(s), " + std::to_string(g_cos.equipCands.size()) + " equip method(s)", 3.f);
}

} // namespace

// ===========================================================================
// mods
// ===========================================================================
void Menu::BuildCosmeticMods() {
    CSyncRemoteClear();
    CTryOnDisableCleanup();
    g_cos = CosState{};
    g_cos.autoInterval = 5.f;

    // ---- Detection
    AddMod(3, "cos_detect", "Auto-Detect All Cosmetics", ModType::Action, nullptr, [this]() {
        CDetect(true);
        Notify(CStatusString(), 5.f);
    }, nullptr, {}, false, nullptr,
        "Auto-scans the loaded Unity IL2CPP classes for the game's cosmetic system and every "
        "catalog source (Gorilla Tag CosmeticsController allCosmetics/allCosmeticsDict/itemLists/"
        "display-name map, Photon.VR PhotonVRManager, Fearing Gorilla Rig, or generic "
        "Cosmetic/Wardrobe/Outfit catalogs + Wear/Equip methods) and reports slot/item counts.");
    AddMod(3, "cos_status", "Cosmetic Status", ModType::Action, nullptr, [this]() {
        std::string s = CStatusString();
        if (!g_cos.slots.empty()) {
            CClampSelection();
            auto& slot = g_cos.slots[g_cos.slotIdx];
            s += " | selected: ";
            if (slot.items.empty()) s += "(empty)";
            else s += slot.items[g_cos.itemIdx].label + " [" + slot.items[g_cos.itemIdx].id + "]";
        }
        Notify(s, 6.f);
        Log("cos status: %s", s.c_str());
    }, nullptr, {}, false, nullptr,
        "Shows the detected cosmetic adapter, slot/item counts, the currently selected item, "
        "and how many saved values are waiting to be restored.");
    AddMod(3, "cos_rescan", "Rescan Cosmetics", ModType::Action, nullptr, [this]() {
        CDetect(true);
        Notify("Rescanned: " + std::string(g_cos.adapterName) + " | " + g_cos.detail, 3.5f);
    }, nullptr, {}, false, nullptr,
        "Drops the cached catalog/method scan and auto-detects again. Use this after changing "
        "lobbies or entering a new scene so newly loaded cosmetic items are picked up.");
    AddMod(3, "cos_diag", "Cosmetic Diagnostics", ModType::Action, nullptr, [this]() {
        CDiag();
    }, nullptr, {}, false, nullptr,
        "Writes the detected adapter, first few items per slot, candidate Wear/Equip/Unlock "
        "methods and field-apply candidates to the UniversalMenu log for debugging.");

    // ---- Unlock
    AddMod(3, "cos_give_all", "Give All Cosmetics to Myself", ModType::Action, nullptr, [this]() {
        CGiveAllToSelf();
    }, nullptr, {}, true, nullptr,
        "Auto-detects the cosmetic system, then gives every detected item to you locally. "
        "Gorilla Tag: adds every catalog id to VRRig._playerOwnedCosmetics (the IsItemAllowed "
        "gate) and concatStringCosmeticsAllowed, fills unlockedCosmetics plus every category "
        "list, and refreshes the wardrobe once. Generic games: runs the unlock/owned path. "
        "Never calls Purchase/Buy. Use Restore Saved Cosmetics to undo.");
    AddMod(3, "cos_unlock_all", "Unlock All Cosmetics", ModType::Action, nullptr, [this]() {
        CUnlockAll();
    }, nullptr, {}, true, nullptr,
        "Calls the game's own UnlockItem/Unlock/Grant style method for every catalog item and "
        "flips owned/unlocked/purchased flags on catalog entries while zeroing cost/price. Never "
        "calls Purchase/Buy. Gorilla Tag unlocks are server-authoritative; use Give All Cosmetics "
        "to Myself for the local allow-list path. Private/offline use only.");
    AddMod(3, "cos_lock_all", "Clear / Unequip All", ModType::Action, nullptr, [this]() {
        CClearAllImpl(true);
    }, nullptr, {}, true, nullptr,
        "Unequips everything: calls RemoveCosmeticItemFromSet for Gorilla Tag, sets all Fearing "
        "Gorilla slots to NOTHING, sets every Photon.VR cosmetic slot to NOTHING, or calls the "
        "generic TakeOff/Remove/Clear/Unequip methods and clears equipped* fields. Originals are "
        "saved so Restore Saved Cosmetics can undo it.");
    AddMod(3, "cos_restore", "Restore Saved Cosmetics", ModType::Action, nullptr, [this]() {
        CRestore();
    }, nullptr, {}, false, nullptr,
        "Restores the original equipped cosmetics and ownership state saved before the menu "
        "changed them (Gorilla Tag allow-list/unlocked lists/flags, Photon.VR dictionary backup, "
        "Fearing Gorilla Rig fields, generic equipped fields, unlock flags, zeroed prices and "
        "list additions).");

    // ---- Presets
    AddMod(3, "cos_preset_cycle", "Preset: Cycle Full Set", ModType::Action, nullptr, [this]() {
        CApplyPreset(false);
    }, nullptr, {}, false, nullptr,
        "Advances every detected slot to the next catalog item and equips it, producing a full "
        "outfit change each press. Use Show Selection / Catalog to inspect what was applied.");
    AddMod(3, "cos_preset_random", "Preset: Random Full Set", ModType::Action, nullptr, [this]() {
        CApplyPreset(true);
    }, nullptr, {}, false, nullptr,
        "Picks a random catalog item for every detected slot and equips the whole set through "
        "the game's own wear/equip path.");
    AddMod(3, "cos_preset_clear", "Preset: Clear Every Slot", ModType::Action, nullptr, [this]() {
        CClearAllImpl(true);
    }, nullptr, {}, false, nullptr,
        "Preset shortcut that unequips every slot (same as Clear / Unequip All).");
    AddMod(3, "cos_auto_cycle", "Auto Cycle Outfits", ModType::Toggle, [this](bool on) {
        g_cos.autoCycle = on;
        g_cos.nextAuto = 0.f;
        if (on) {
            g_cos.autoRandom = false;
            if (auto* m = FindMod("cos_auto_random")) m->enabled = false;
            Notify("Auto Cycle ON (every " + std::to_string((int) g_cos.autoInterval) + "s)", 2.4f);
        } else {
            Notify("Auto Cycle OFF", 1.6f);
        }
    }, nullptr, nullptr, {}, false, nullptr,
        "Automatically applies the next outfit for every slot at the Auto Outfit Interval. "
        "Turns off Auto Random when enabled.");
    AddMod(3, "cos_auto_random", "Auto Random Outfits", ModType::Toggle, [this](bool on) {
        g_cos.autoRandom = on;
        g_cos.nextAuto = 0.f;
        if (on) {
            g_cos.autoCycle = false;
            if (auto* m = FindMod("cos_auto_cycle")) m->enabled = false;
            Notify("Auto Random ON (every " + std::to_string((int) g_cos.autoInterval) + "s)", 2.4f);
        } else {
            Notify("Auto Random OFF", 1.6f);
        }
    }, nullptr, nullptr, {}, false, nullptr,
        "Automatically equips a random full outfit every Auto Outfit Interval. Turns off Auto "
        "Cycle when enabled.");
    AddSlider(3, "cos_auto_interval", "Auto Outfit Interval", 1.f, 30.f, 1.f, 5.f,
              [this](float v) { g_cos.autoInterval = v; }, "s", 0,
              "Seconds between automatic outfit changes while Auto Cycle or Auto Random is ON.");

    // ---- Online Sync (v5.0): UpdateWornCosmetics(bool) + ME-to-ME display
    if (Mod* m = AddMod(3, "cos_sync_auto", "Online Sync: Auto Resync", ModType::Toggle, [this](bool on) {
        g_cos.syncAuto = on;
        g_cos.syncNextTick = 0.f;
        g_cos.syncNextResync = 0.f;
        if (on) {
            g_cos.syncLocalRig = nullptr;
            g_cos.syncOwnedSet = nullptr;
            Notify("Online Sync auto-resync ON", 2.0f);
        } else {
            Notify("Online Sync auto-resync OFF", 1.6f);
        }
    }, nullptr, nullptr, {}, false, nullptr,
        "PRIVATE LOBBIES ONLY. Keeps the equipped cosmetics sent to other players in sync: before each serve this "
        "re-adds any menu-granted ids that Gorilla Tag's PlayFab inventory callback cleared from "
        "VRRig._playerOwnedCosmetics, then calls CosmeticsController.UpdateWornCosmetics(true) so the packed "
        "cosmetic set is re-sent with RPC_UpdateCosmeticsWithTryonPacked to everyone in the lobby. Re-applies when "
        "your outfit, local rig or allow-list changes. Vanilla Gorilla Tag clients still enforce their own local "
        "inventory gate (VRRig.IsItemAllowed) and may not render items they do not own; ME clients with "
        "'ME-to-ME Cosmetic Display' enabled will. GT 1.1.155: modifying cosmetics can risk your account - use a "
        "private lobby and a secondary account.")) {
        m->enabled = true;
    }
    if (Mod* m = AddMod(3, "cos_me_allow_remote", "Online Sync: ME-to-ME Display", ModType::Toggle, [this](bool on) {
        g_cos.meAllowRemote = on;
        if (!on) CSyncRemoteClear();
        g_cos.syncNextTick = 0.f;
        Notify(on ? "ME-to-ME cosmetic display ON" : "ME-to-ME cosmetic display OFF", 2.0f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Client-side display only. Adds the cosmetic ids sent over the network by other ME users' rigs "
        "(cosmeticSet/mergedSet) to that remote VRRig's _temporaryCosmetics allow set on THIS headset and calls "
        "SetCosmeticsActive(false), so their ME-synced cosmetics render here even if this account does not own "
        "them. Removes only the ids the menu added when they are unequipped or the toggle is turned off. Never "
        "modifies remote players or sends network data. Vanilla clients without ME cannot do this locally, so "
        "unowned cosmetics still will not render for them.")) {
        m->enabled = true;
    }
    AddMod(3, "cos_sync_now", "Online Sync: Send Worn Now", ModType::Action, nullptr, [this]() {
        CSyncForceNow();
    }, nullptr, {}, false, nullptr,
        "Immediately re-applies the allow-list for currently equipped items and calls UpdateWornCosmetics(true) "
        "to send RPC_UpdateCosmeticsWithTryonPacked to the other players in your private lobby. Use after "
        "equipping a cosmetic or if other ME users do not see your outfit yet.");
    AddMod(3, "cos_sync_info", "Online Sync: Status & Limits", ModType::Action, nullptr, [this]() {
        if (!g_cos.scanned) CDetect(false);
        int worn = 0;
        GtCatalog cat;
        void* cls = g_cos.adapterClass;
        void* inst = g_cos.adapterInst ? g_cos.adapterInst : CGTInstance(cls);
        if (cls && inst && CGTLoadCatalog(cls, inst, cat) && cat.hasRaw())
            worn = (int) CGTReadWornSetIds(cls, inst, cat).size();
        int remoteRigs = (int) g_cos.syncRemoteRigs.size();
        int remoteIds = 0;
        for (auto& r : g_cos.syncRemoteRigs) remoteIds += (int) r.added.size();
        std::string s = std::string("Online Sync: ") + (g_cos.syncAuto ? "auto ON" : "auto OFF") +
                        " | granted " + std::to_string(g_cos.syncGrantedIds.size()) +
                        " | worn " + std::to_string(worn) +
                        " | ME display " + (g_cos.meAllowRemote ? "ON" : "OFF") +
                        " (" + std::to_string(remoteRigs) + " rig(s), " + std::to_string(remoteIds) + " id(s))";
        Notify(s, 5.5f);
        Log("cos sync status: %s", s.c_str());
        Notify("Sync sends equipped cosmetics via RPC. Vanilla clients still block unowned items; ME clients can display them. Private lobby + secondary account recommended (ban risk).", 7.f);
    }, nullptr, {}, false, nullptr,
        "Reports Online Sync state: auto-resync, how many ids were granted locally, equipped count, ME-to-ME "
        "display state and how many remote rigs/ids are currently allowed client-side. Also reminds you of the "
        "visibility limits: cosmetics are sent via the game's own RPC_UpdateCosmeticsWithTryonPacked, but vanilla "
        "clients' VRRig.IsItemAllowed gate still blocks items they do not own; other ME users with ME-to-ME display "
        "enabled will see them. GT 1.1.155: permanent account unlocks are server-side and out of scope - use a "
        "private lobby and a secondary account to reduce ban risk.");
    if (Mod* m = AddMod(3, "cos_sync_tryon", "Online Sync: Try-On Room Sync", ModType::Toggle, [this](bool on) {
        g_cos.tryOnSync = on;
        g_cos.syncNextTick = 0.f;
        if (on) {
            CTryOnForgetState();
            Notify("Try-On Room Sync ON - active inside map try-on zones", 2.4f);
        } else {
            CTryOnDisableCleanup();
            Notify("Try-On Room Sync OFF", 1.6f);
        }
    }, nullptr, nullptr, {}, false, nullptr,
        "Vanilla-visibility vector for maps with a try-on room / mirror zone. While your rig has "
        "VRRig.inTryOnRoom=true (set by the map's CosmeticTryOnNotifier TRY_ON volume / CosmeticBoundaryTrigger), "
        "this mirrors your equipped currentWornSet into CosmeticsController.tryOnSet and calls "
        "UpdateWornCosmetics(true), so RPC_UpdateCosmeticsWithTryonPacked carries the tryOnSet to everyone. "
        "Unmodified clients merge tryOnSet over the rig's cosmeticSet while the rig is in a try-on zone and "
        "VRRig.IsItemAllowed then accepts any item with CosmeticItem.canTryOn=true even when they do not own it. "
        "A tryOnSet populated by the game's own try-on UI is left untouched; leaving the zone clears it as usual. "
        "Outside a try-on zone vanilla clients still block unowned items (only ME-to-ME display works there), "
        "and items with canTryOn=false stay hidden even inside the zone. Private lobby + secondary account "
        "recommended (GT 1.1.155 ban risk).")) {
        m->enabled = true;
    }
    AddMod(3, "cos_sync_tryon_status", "Online Sync: Try-On Status", ModType::Action, nullptr, [this]() {
        CTryOnStatus();
    }, nullptr, {}, false, nullptr,
        "Reports whether your local rig is inside a try-on zone (VRRig.inTryOnRoom), how many try-on zone "
        "components are in the scene, how many equipped items are canTryOn-capable, and how many ids are "
        "mirrored in CosmeticsController.tryOnSet. Use it to check that Try-On Room Sync is active before "
        "testing whether vanilla clients render an unowned item.");

    // ---- Wardrobe
    AddMod(3, "cos_slot_next", "Slot: Next", ModType::Action, nullptr, [this]() { CSlotCycle(1); },
           nullptr, {}, false, nullptr,
           "Cycles the active cosmetic slot forward (hat, face, badge, outfit, ...) through the "
           "auto-detected catalog.");
    AddMod(3, "cos_slot_prev", "Slot: Previous", ModType::Action, nullptr, [this]() { CSlotCycle(-1); },
           nullptr, {}, false, nullptr,
           "Cycles the active cosmetic slot backward.");
    AddMod(3, "cos_item_next", "Item: Next", ModType::Action, nullptr, [this]() { CItemCycle(1); },
           nullptr, {}, false, nullptr,
           "Moves the highlighted item forward inside the active slot without equipping it yet.");
    AddMod(3, "cos_item_prev", "Item: Previous", ModType::Action, nullptr, [this]() { CItemCycle(-1); },
           nullptr, {}, false, nullptr,
           "Moves the highlighted item backward inside the active slot.");
    AddMod(3, "cos_equip", "Equip Selected Item", ModType::Action, nullptr, [this]() { CEquipSelected(); },
           nullptr, {}, false, nullptr,
           "Equips the highlighted item through the game's own cosmetic system (ApplyCosmeticItemToSet "
           "for Gorilla Tag, SetCosmetic for Photon.VR, Rig fields/kob for Fearing Gorilla, or the "
           "auto-detected Wear/Equip/Set method for generic games).");
    AddMod(3, "cos_wear_next", "Equip Next Item", ModType::Action, nullptr, [this]() {
        CDetect(false);
        CItemCycle(1);
        CEquipSelected();
    }, nullptr, {}, false, nullptr,
        "Highlights the next item in the active slot and equips it in one press.");
    AddMod(3, "cos_unequip", "Unequip Current Slot", ModType::Action, nullptr, [this]() {
        CUnequipSelected();
    }, nullptr, {}, false, nullptr,
        "Removes the cosmetic in the active slot (NOTHING for Fearing Gorilla/Photon.VR, or the "
        "detected TakeOff/Remove/Unequip method or equipped field for generic games).");
    AddMod(3, "cos_unlock_item", "Unlock Selected Item", ModType::Action, nullptr, [this]() {
        CUnlockSelected();
    }, nullptr, {}, false, nullptr,
        "Runs the unlock path only for the highlighted item (UnlockItem/Unlock method or the "
        "catalog entry's owned/unlocked flag and cost).");
    AddMod(3, "cos_info", "Show Selection / Catalog", ModType::Action, nullptr, [this]() {
        CDetect(false);
        if (g_cos.slots.empty()) {
            Notify("No cosmetics detected - run Auto-Detect All Cosmetics", 3.f);
            return;
        }
        CClampSelection();
        auto& slot = g_cos.slots[g_cos.slotIdx];
        std::string s = "[" + slot.name + "] " + std::to_string(slot.items.size()) + " item(s)";
        if (!slot.items.empty()) {
            auto& it = slot.items[g_cos.itemIdx];
            s += " | " + std::to_string(g_cos.itemIdx + 1) + "/" + std::to_string(slot.items.size()) +
                 ": " + it.label + " [" + it.id + "]";
        }
        Notify(s, 4.f);
        Log("cos info: %s", s.c_str());
    }, nullptr, {}, false, nullptr,
        "Reports the active slot, its item count and the highlighted item's label and internal id.");
}

void Menu::CosmeticsTick(float rd) {
    (void) rd;
    CSyncTick();
    if (!g_cos.autoCycle && !g_cos.autoRandom) return;
    if (realNow < g_cos.nextAuto) return;
    g_cos.nextAuto = realNow + (g_cos.autoInterval > 0.5f ? g_cos.autoInterval : 5.f);
    CApplyPreset(g_cos.autoRandom && !g_cos.autoCycle);
}

void Menu::CosmeticsReset() {
    CSyncRemoteClear();
    g_cos.autoCycle = false;
    g_cos.autoRandom = false;
    g_cos.nextAuto = 0.f;
    g_cos.autoInterval = 5.f;
    g_cos.presetStep = 0;
    CRestoreCore();
    g_cos.syncLocalRig = nullptr;
    g_cos.syncOwnedSet = nullptr;
    g_cos.syncGrantedIds.clear();
    g_cos.syncGrantedSet.clear();
    g_cos.syncLastWorn.clear();
    g_cos.syncProbeIdx = 0;
    g_cos.syncNextTick = 0.f;
    g_cos.syncNextResync = 0.f;
    g_cos.syncLoggedOnce = false;
    // v5.0 defaults are ON for online sync; keep the toggle rows in sync.
    g_cos.syncAuto = true;
    g_cos.meAllowRemote = true;
    if (auto* m = FindMod("cos_sync_auto")) m->enabled = true;
    if (auto* m = FindMod("cos_me_allow_remote")) m->enabled = true;
    // v5.1 try-on room sync defaults ON; CTryOnDisableCleanup above already
    // cleared any mirrored tryOnSet and reset zone state.
    g_cos.tryOnSync = true;
    g_cos.tryOnLastCount = 0;
    g_cos.tryOnWornCount = 0;
    g_cos.tryOnCanTryOnCount = 0;
    if (auto* m = FindMod("cos_sync_tryon")) m->enabled = true;
    g_cos.slotIdx = 0;
    g_cos.itemIdx = 0;
    g_cos.lastError.clear();
    if (auto* m = FindMod("cos_auto_cycle")) m->enabled = false;
    if (auto* m = FindMod("cos_auto_random")) m->enabled = false;
    if (auto* m = FindMod("cos_auto_interval")) m->sliderVal = 5.f;
}

} // namespace UM

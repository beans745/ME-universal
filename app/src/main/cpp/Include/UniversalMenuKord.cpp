#include "UniversalMenu.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace UM {

// ---------------------------------------------------------------------------
// Kord (com.pangames.kord) support.
// Kord is a Unity 6 IL2CPP VR game whose social layer uses Svyaz.Realtime
// (LiteNetLib), NOT Photon, and GorillaLocomotion.Player for movement. Most
// gameplay field names are obfuscated; the live layouts below were verified
// against the running game and every write is baseline-saved and restored
// when the mod is disabled or the menu is reset. Client-side tuning only:
// use private lobbies and be aware of anti-cheat / account-ban risk.
// ---------------------------------------------------------------------------

static bool KRawOk(void* inst, size_t off, size_t n) {
    if (!inst || off > 0x20000 || !IsPlausibleObject(inst)) return false;
    return IsReadableAddress(reinterpret_cast<char*>(inst) + off, n);
}
static void* KRawPtr(void* inst, size_t off) {
    if (!KRawOk(inst, off, sizeof(void*))) return nullptr;
    return *reinterpret_cast<void**>(reinterpret_cast<char*>(inst) + off);
}
static float KRawFloat(void* inst, size_t off, float def = 0.f) {
    if (!KRawOk(inst, off, sizeof(float))) return def;
    return *reinterpret_cast<float*>(reinterpret_cast<char*>(inst) + off);
}
static void KRawSetFloat(void* inst, size_t off, float v) {
    if (KRawOk(inst, off, sizeof(float))) *reinterpret_cast<float*>(reinterpret_cast<char*>(inst) + off) = v;
}
static int KRawInt(void* inst, size_t off, int def = 0) {
    if (!KRawOk(inst, off, sizeof(int))) return def;
    return *reinterpret_cast<int*>(reinterpret_cast<char*>(inst) + off);
}
static bool KRawBool(void* inst, size_t off, bool def = false) {
    if (!KRawOk(inst, off, sizeof(unsigned char))) return def;
    return *reinterpret_cast<unsigned char*>(reinterpret_cast<char*>(inst) + off) != 0;
}
static Vector2 KRawVec2(void* inst, size_t off, Vector2 def = {0.f, 0.f}) {
    if (!KRawOk(inst, off, sizeof(Vector2))) return def;
    return *reinterpret_cast<Vector2*>(reinterpret_cast<char*>(inst) + off);
}
static Vector3 KRawVec3(void* inst, size_t off, Vector3 def = {0.f, 0.f, 0.f}) {
    if (!KRawOk(inst, off, sizeof(Vector3))) return def;
    return *reinterpret_cast<Vector3*>(reinterpret_cast<char*>(inst) + off);
}
static std::string KRawStr(void* inst, size_t off) {
    return ReadStringRaw(KRawPtr(inst, off));
}

static bool KordGoActiveInHierarchy(void* go) {
    if (!go || !IsAlive(go)) return false;
    void* tr = GOTransform(go);
    if (!tr) return ActiveSelf(go);
    for (int d = 0; d < 64 && tr; d++) {
        void* g = CompGameObject(tr);
        if (!g || !IsAlive(g) || !ActiveSelf(g)) return false;
        tr = GetParent(tr);
    }
    return true;
}

static bool KordAvatarIsLocal(void* av, void* localAv, void* mgr, void* avatarCls, void* mgrCls) {
    if (!av) return false;
    if (av == localAv) return true;
    if (!avatarCls) return false;
    if (GetInstBool(av, avatarCls, "<bwp>k__BackingField", false)) return true;
    void* lp = GetInstObject(av, avatarCls, "<bwo>k__BackingField");
    if (lp && IsAlive(lp)) return true;
    if (mgr && mgrCls) {
        void* w = GetInstObject(mgr, mgrCls, "<bwt>k__BackingField");
        if (w == av) return true;
    }
    return false;
}

void Menu::KordEnsureClasses() {
    if (!isKord) return;
    if (!kordPlayerCls) kordPlayerCls = FindClass("GorillaLocomotion", "Player");
    if (!kordAvatarCls) kordAvatarCls = FindClass("Svyaz", "RealtimeAvatar");
    if (!kordAvatarMgrCls) kordAvatarMgrCls = FindClass("Svyaz", "RealtimeAvatarManager");
    if (!kordRealtimeCls) kordRealtimeCls = FindClass("Svyaz", "Realtime");
    if (!kordAutoReconnectCls) kordAutoReconnectCls = FindClass("Svyaz", "AutoReconnect");
    if (!kordLurkerCls) kordLurkerCls = FindClass("", "Lurker");
    if (!kordLurkerSpawnerCls) kordLurkerSpawnerCls = FindClass("", "LurkerSpawner");
    if (!kordAfkCls) kordAfkCls = FindClass("GorillaLocomotion", "Afk");
    if (kordAutoReconnectCls && !kordAutoReconnectBaseCls && api.class_get_parent)
        kordAutoReconnectBaseCls = api.class_get_parent(kordAutoReconnectCls);
    if (kordLurkerCls && !kordLurkerBaseCls && api.class_get_parent)
        kordLurkerBaseCls = api.class_get_parent(kordLurkerCls);
    if (kordLurkerSpawnerCls && !kordLurkerSpawnerBaseCls && api.class_get_parent)
        kordLurkerSpawnerBaseCls = api.class_get_parent(kordLurkerSpawnerCls);
}

void* Menu::KordPlayer() {
    if (!isKord) return nullptr;
    KordEnsureClasses();
    if (!kordPlayerCls) return nullptr;
    if (kordPlayerInst && IsAlive(kordPlayerInst)) return kordPlayerInst;
    kordPlayerInst = nullptr;
    if (realNow < nextKordPlayerTry) return nullptr;
    nextKordPlayerTry = realNow + 0.25f;
    for (void* o : FindObjectsOfType(kordPlayerCls)) {
        if (o && IsAlive(o)) {
            kordPlayerInst = o;
            return o;
        }
    }
    return nullptr;
}

void* Menu::KordAvatarManager() {
    if (!isKord) return nullptr;
    KordEnsureClasses();
    if (!kordAvatarMgrCls) return nullptr;
    if (kordAvatarMgrInst && IsAlive(kordAvatarMgrInst)) return kordAvatarMgrInst;
    kordAvatarMgrInst = nullptr;
    for (void* o : FindObjectsOfType(kordAvatarMgrCls)) {
        if (o && IsAlive(o)) {
            kordAvatarMgrInst = o;
            return o;
        }
    }
    return nullptr;
}

void* Menu::KordLocalAvatar() {
    if (!isKord) return nullptr;
    KordEnsureClasses();
    if (kordLocalAvatar && IsAlive(kordLocalAvatar)) return kordLocalAvatar;
    kordLocalAvatar = nullptr;
    void* mgr = KordAvatarManager();
    if (mgr && kordAvatarMgrCls) {
        void* av = GetInstObject(mgr, kordAvatarMgrCls, "<bwt>k__BackingField");
        if (av && IsAlive(av)) {
            kordLocalAvatar = av;
            return av;
        }
    }
    if (kordAvatarCls) {
        for (void* av : FindObjectsOfType(kordAvatarCls)) {
            if (!av || !IsAlive(av)) continue;
            if (GetInstBool(av, kordAvatarCls, "<bwp>k__BackingField", false)) {
                kordLocalAvatar = av;
                return av;
            }
            void* lp = GetInstObject(av, kordAvatarCls, "<bwo>k__BackingField");
            if (lp && IsAlive(lp)) {
                kordLocalAvatar = av;
                return av;
            }
        }
    }
    return nullptr;
}

void* Menu::KordRealtime() {
    if (!isKord) return nullptr;
    KordEnsureClasses();
    if (kordRealtimeInst && IsAlive(kordRealtimeInst)) return kordRealtimeInst;
    kordRealtimeInst = nullptr;
    void* mgr = KordAvatarManager();
    if (mgr && kordAvatarMgrCls) {
        void* rt = GetInstObject(mgr, kordAvatarMgrCls, "bwx");
        if (rt && IsAlive(rt)) {
            kordRealtimeInst = rt;
            return rt;
        }
    }
    if (kordRealtimeCls) {
        for (void* rt : FindObjectsOfType(kordRealtimeCls)) {
            if (rt && IsAlive(rt)) {
                kordRealtimeInst = rt;
                return rt;
            }
        }
    }
    return nullptr;
}

void* Menu::KordAutoReconnect() {
    if (!isKord) return nullptr;
    KordEnsureClasses();
    if (!kordAutoReconnectCls) return nullptr;
    void* rt = KordRealtime();
    if (kordAutoReconnectInst && IsAlive(kordAutoReconnectInst)) {
        void* link = GetInstObject(kordAutoReconnectInst, kordAutoReconnectCls, "bui");
        if (!link) link = KRawPtr(kordAutoReconnectInst, 0x28);
        if ((!rt || link == rt) && link) return kordAutoReconnectInst;
    }
    kordAutoReconnectInst = nullptr;
    // The live component is the obfuscated base class of Svyaz.AutoReconnect.
    const void* searchCls = kordAutoReconnectBaseCls ? kordAutoReconnectBaseCls : kordAutoReconnectCls;
    for (void* o : FindObjectsOfType(searchCls)) {
        if (!o || !IsAlive(o)) continue;
        void* link = GetInstObject(o, kordAutoReconnectCls, "bui");
        if (!link) link = KRawPtr(o, 0x28);
        if (!link) continue;
        if (rt && link != rt) continue;
        kordAutoReconnectInst = o;
        return o;
    }
    return nullptr;
}

void* Menu::KordAfk() {
    if (!isKord) return nullptr;
    KordEnsureClasses();
    if (!kordAfkCls) return nullptr;
    if (kordAfkInst && IsAlive(kordAfkInst)) return kordAfkInst;
    kordAfkInst = nullptr;
    void* rt = KordRealtime();
    void* fallback = nullptr;
    for (void* o : FindObjectsOfType(kordAfkCls)) {
        if (!o || !IsAlive(o)) continue;
        if (!fallback) fallback = o;
        void* link = GetInstObject(o, kordAfkCls, "cnc");
        if (!link) link = KRawPtr(o, 0x20);
        if (!rt || link == rt) {
            kordAfkInst = o;
            return o;
        }
    }
    if (fallback) {
        kordAfkInst = fallback;
        return fallback;
    }
    return nullptr;
}

void* Menu::KordLurkerSpawner() {
    if (!isKord) return nullptr;
    KordEnsureClasses();
    if (kordLurkerSpawnerCls) {
        for (void* o : FindObjectsOfType(kordLurkerSpawnerCls)) {
            if (o && IsAlive(o)) return o;
        }
    }
    if (kordLurkerSpawnerBaseCls) {
        for (void* o : FindObjectsOfType(kordLurkerSpawnerBaseCls)) {
            if (o && IsAlive(o)) return o;
        }
    }
    return nullptr;
}

void* Menu::KordLurkerTemplate() {
    if (!isKord) return nullptr;
    void* sp = KordLurkerSpawner();
    if (!sp) return nullptr;
    void* t = GetInstObject(sp, kordLurkerSpawnerCls, "lurker");
    if (!t) t = KRawPtr(sp, 0x20);
    if (!t) {
        t = GetInstObject(sp, kordLurkerSpawnerCls, "bua");
        if (!t) t = KRawPtr(sp, 0x40);
    }
    return (t && IsAlive(t)) ? t : nullptr;
}

std::vector<void*> Menu::KordActiveLurkers() {
    std::vector<void*> out;
    if (!isKord) return out;
    KordEnsureClasses();
    if (!kordLurkerCls) return out;
    for (void* lk : FindObjectsOfType(kordLurkerCls)) {
        if (!lk || !IsAlive(lk)) continue;
        void* go = CompGameObject(lk);
        if (!go || !KordGoActiveInHierarchy(go)) continue;
        out.push_back(lk);
    }
    return out;
}

void* Menu::KordFindLurker(bool activeOnly) {
    if (!isKord) return nullptr;
    KordEnsureClasses();
    auto active = KordActiveLurkers();
    if (!active.empty()) return active[0];
    if (activeOnly) return nullptr;
    void* t = KordLurkerTemplate();
    return (t && IsAlive(t)) ? t : nullptr;
}

void Menu::ScanKord() {
    if (!isKord) return;
    nextKordScan = realNow + 1.2f;
    KordEnsureClasses();
    kordPlayerInst = KordPlayer();
    kordAvatarMgrInst = KordAvatarManager();
    kordRealtimeInst = KordRealtime();
    kordAutoReconnectInst = KordAutoReconnect();
    kordAfkInst = KordAfk();
    kordLocalAvatar = KordLocalAvatar();
    void* spawner = KordLurkerSpawner();
    void* lurkerTmpl = KordLurkerTemplate();
    int mask = (kordPlayerCls ? 1 : 0) | (kordAvatarCls ? 2 : 0) | (kordAvatarMgrCls ? 4 : 0) |
               (kordRealtimeCls ? 8 : 0) | (kordAutoReconnectCls ? 16 : 0) | (kordLurkerCls ? 32 : 0) |
               (kordLurkerSpawnerCls ? 64 : 0) | (kordAfkCls ? 128 : 0) | (kordPlayerInst ? 256 : 0) |
               (kordAvatarMgrInst ? 512 : 0) | (kordRealtimeInst ? 1024 : 0) |
               (kordLocalAvatar ? 2048 : 0) | (kordAutoReconnectInst ? 4096 : 0) |
               (kordAfkInst ? 8192 : 0) | (spawner ? 16384 : 0) | (lurkerTmpl ? 32768 : 0);
    static int lastMask = -1;
    if (mask != lastMask) {
        lastMask = mask;
        Log("kord scan: Player=%p Avatar=%p Mgr=%p Realtime=%p AutoReconnect=%p(base=%p) Lurker=%p(base=%p) Spawner=%p(base=%p) Afk=%p | inst player=%p mgr=%p rt=%p localAv=%p ar=%p afk=%p spawner=%p tmpl=%p",
            kordPlayerCls, kordAvatarCls, kordAvatarMgrCls, kordRealtimeCls, kordAutoReconnectCls,
            kordAutoReconnectBaseCls, kordLurkerCls, kordLurkerBaseCls, kordLurkerSpawnerCls,
            kordLurkerSpawnerBaseCls, kordAfkCls, kordPlayerInst, kordAvatarMgrInst, kordRealtimeInst,
            kordLocalAvatar, kordAutoReconnectInst, kordAfkInst, spawner, lurkerTmpl);
    }
}

void Menu::KordApplyTuning() {
    if (!isKord) return;
    bool any = kordLongArmsOn || kordHighJumpOn || kordSlideyOn || kordSpeedLimitVal > 1.001f;
    if (!any) {
        if (kordTuneBaseValid) {
            void* old = kordTuneTarget;
            if (old && IsAlive(old) && kordPlayerCls) {
                SetInstFloat(old, kordPlayerCls, "maxArmLength", kordArmBaseMax);
                SetInstFloat(old, kordPlayerCls, "unStickDistance", kordArmBaseUnstick);
                SetInstFloat(old, kordPlayerCls, "maxJumpSpeed", kordJumpBaseMax);
                SetInstFloat(old, kordPlayerCls, "jumpMultiplier", kordJumpBaseMul);
                SetInstFloat(old, kordPlayerCls, "velocityLimit", kordSpeedBase);
                SetInstFloat(old, kordPlayerCls, "defaultSlideFactor", kordSlideBase);
            }
            kordTuneBaseValid = false;
            kordTuneTarget = nullptr;
        }
        return;
    }
    void* p = KordPlayer();
    if (!p || !kordPlayerCls) return;
    if (!kordTuneBaseValid || kordTuneTarget != p) {
        if (kordTuneBaseValid && kordTuneTarget && IsAlive(kordTuneTarget) && kordPlayerCls) {
            void* old = kordTuneTarget;
            SetInstFloat(old, kordPlayerCls, "maxArmLength", kordArmBaseMax);
            SetInstFloat(old, kordPlayerCls, "unStickDistance", kordArmBaseUnstick);
            SetInstFloat(old, kordPlayerCls, "maxJumpSpeed", kordJumpBaseMax);
            SetInstFloat(old, kordPlayerCls, "jumpMultiplier", kordJumpBaseMul);
            SetInstFloat(old, kordPlayerCls, "velocityLimit", kordSpeedBase);
            SetInstFloat(old, kordPlayerCls, "defaultSlideFactor", kordSlideBase);
        }
        float v = GetInstFloat(p, kordPlayerCls, "maxArmLength", 1.5f);
        kordArmBaseMax = (std::isfinite(v) && v > 0.01f && v < 1000.f) ? v : 1.5f;
        v = GetInstFloat(p, kordPlayerCls, "unStickDistance", 1.f);
        kordArmBaseUnstick = (std::isfinite(v) && v > 0.01f && v < 1000.f) ? v : 1.f;
        v = GetInstFloat(p, kordPlayerCls, "maxJumpSpeed", 10.f);
        kordJumpBaseMax = (std::isfinite(v) && v > 0.01f && v < 1000.f) ? v : 10.f;
        v = GetInstFloat(p, kordPlayerCls, "jumpMultiplier", 1.1f);
        kordJumpBaseMul = (std::isfinite(v) && v > 0.01f && v < 1000.f) ? v : 1.1f;
        v = GetInstFloat(p, kordPlayerCls, "velocityLimit", 0.4f);
        kordSpeedBase = (std::isfinite(v) && v > 0.001f && v < 1000.f) ? v : 0.4f;
        v = GetInstFloat(p, kordPlayerCls, "defaultSlideFactor", 0.03f);
        kordSlideBase = (std::isfinite(v) && v >= 0.f && v < 1000.f) ? v : 0.03f;
        kordTuneBaseValid = true;
        kordTuneTarget = p;
        Log("kord tuning baselines: player=%p arm=%.3f/%.3f jump=%.3f/%.3f speed=%.3f slide=%.4f",
            p, kordArmBaseMax, kordArmBaseUnstick, kordJumpBaseMax, kordJumpBaseMul,
            kordSpeedBase, kordSlideBase);
    }
    float speed = kordSpeedLimitVal;
    if (!std::isfinite(speed) || speed < 1.f) speed = 1.f;
    if (speed > 64.f) speed = 64.f;
    SetInstFloat(p, kordPlayerCls, "maxArmLength", kordLongArmsOn ? kordArmBaseMax * 4.f : kordArmBaseMax);
    SetInstFloat(p, kordPlayerCls, "unStickDistance", kordLongArmsOn ? kordArmBaseUnstick * 3.f : kordArmBaseUnstick);
    SetInstFloat(p, kordPlayerCls, "maxJumpSpeed", kordHighJumpOn ? kordJumpBaseMax * 2.2f : kordJumpBaseMax);
    SetInstFloat(p, kordPlayerCls, "jumpMultiplier", kordHighJumpOn ? kordJumpBaseMul * 2.2f : kordJumpBaseMul);
    SetInstFloat(p, kordPlayerCls, "velocityLimit", kordSpeedBase * speed);
    SetInstFloat(p, kordPlayerCls, "defaultSlideFactor", kordSlideBase * (kordSlideyOn ? 5.f : 1.f));
}

static void* gKordAvatarScaleRoot = nullptr;
struct KordAvatarChildScale {
    void* tr = nullptr;
    Vector3 base;
};
static std::vector<KordAvatarChildScale> gKordAvatarScaleChildren;

static void KordRestoreAvatarScaleChildren() {
    for (auto& c : gKordAvatarScaleChildren) {
        if (c.tr && IsAlive(c.tr)) SetLocalScale(c.tr, c.base);
    }
    gKordAvatarScaleChildren.clear();
    gKordAvatarScaleRoot = nullptr;
}

void Menu::KordApplyScale(float mult, bool announce) {
    if (!isKord) return;
    if (!std::isfinite(mult) || mult < 0.25f) mult = 0.25f;
    if (mult > 4.f) mult = 4.f;
    if (std::fabs(mult - 1.f) <= 0.001f) {
        KordRestoreAvatarScaleChildren();
        if (kordScaleBaseValid) {
            if (kordScaleTarget && IsAlive(kordScaleTarget)) SetLocalScale(kordScaleTarget, kordBaseScale);
            kordScaleBaseValid = false;
            kordScaleTarget = nullptr;
        }
        kordScaleVal = 1.f;
        if (announce) Notify("Kord player scale restored to 1.00x", 1.4f);
        return;
    }
    void* avRoot = nullptr;
    if (void* av = KordLocalAvatar()) avRoot = CompTransform(av);
    if (avRoot && !IsAlive(avRoot)) avRoot = nullptr;
    if (avRoot) {
        // Kord's avatar sync resets the root localScale every frame, so scale the
        // avatar's direct child transforms (head/body/hands), whose scale persists.
        if (kordScaleBaseValid) {
            if (kordScaleTarget && IsAlive(kordScaleTarget)) SetLocalScale(kordScaleTarget, kordBaseScale);
            kordScaleBaseValid = false;
            kordScaleTarget = nullptr;
        }
        if (gKordAvatarScaleRoot != avRoot || gKordAvatarScaleChildren.empty()) {
            KordRestoreAvatarScaleChildren();
            gKordAvatarScaleRoot = avRoot;
            int n = ChildCount(avRoot);
            if (n < 0) n = 0;
            if (n > 16) n = 16;
            for (int i = 0; i < n; i++) {
                void* ch = GetChild(avRoot, i);
                if (!ch || !IsAlive(ch)) continue;
                Vector3 base = GetLocalScale(ch);
                if (!(base.x > 0.0001f) || !(base.y > 0.0001f) || !(base.z > 0.0001f) ||
                    !std::isfinite(base.x) || !std::isfinite(base.y) || !std::isfinite(base.z))
                    base = Vector3(1.f, 1.f, 1.f);
                KordAvatarChildScale e;
                e.tr = ch;
                e.base = base;
                gKordAvatarScaleChildren.push_back(e);
            }
        }
        if (!gKordAvatarScaleChildren.empty()) {
            for (auto& c : gKordAvatarScaleChildren) {
                if (c.tr && IsAlive(c.tr))
                    SetLocalScale(c.tr, Vector3(c.base.x * mult, c.base.y * mult, c.base.z * mult));
            }
            kordScaleVal = mult;
            if (announce) {
                char b[64];
                snprintf(b, sizeof(b), "Kord player scale %.2fx", mult);
                Notify(b, 1.5f);
            }
            return;
        }
    } else {
        KordRestoreAvatarScaleChildren();
    }
    void* target = avRoot;
    if (!target || !IsAlive(target)) {
        void* kp = KordPlayer();
        target = kp ? CompTransform(kp) : nullptr;
    }
    if (!target || !IsAlive(target)) return;
    if (!kordScaleBaseValid || kordScaleTarget != target) {
        if (kordScaleBaseValid && kordScaleTarget && IsAlive(kordScaleTarget) && kordScaleTarget != target)
            SetLocalScale(kordScaleTarget, kordBaseScale);
        kordBaseScale = GetLocalScale(target);
        if (!(kordBaseScale.x > 0.0001f) || !(kordBaseScale.y > 0.0001f) || !(kordBaseScale.z > 0.0001f) ||
            !std::isfinite(kordBaseScale.x) || !std::isfinite(kordBaseScale.y) || !std::isfinite(kordBaseScale.z))
            kordBaseScale = Vector3(1.f, 1.f, 1.f);
        kordScaleBaseValid = true;
        kordScaleTarget = target;
    }
    SetLocalScale(target, Vector3(kordBaseScale.x * mult, kordBaseScale.y * mult, kordBaseScale.z * mult));
    kordScaleVal = mult;
    if (announce) {
        char b[64];
        snprintf(b, sizeof(b), "Kord player scale %.2fx", mult);
        Notify(b, 1.5f);
    }
}

void Menu::KordApplyReconnectDelay(float v) {
    if (!isKord) return;
    if (!std::isfinite(v) || v < 0.25f) v = 0.25f;
    if (v > 30.f) v = 30.f;
    kordRetryVal = v;
    void* ar = KordAutoReconnect();
    if (!ar || !kordAutoReconnectCls) return;
    if (!kordRetryBaseValid || kordRetryTarget != ar) {
        if (kordRetryBaseValid && kordRetryTarget && IsAlive(kordRetryTarget) && kordRetryTarget != ar)
            SetInstFloat(kordRetryTarget, kordAutoReconnectCls, "retry", kordRetryBase);
        float base = GetInstFloat(ar, kordAutoReconnectCls, "retry", 3.f);
        if (!std::isfinite(base) || base <= 0.f || base > 120.f) base = 3.f;
        kordRetryBase = base;
        kordRetryBaseValid = true;
        kordRetryTarget = ar;
    }
    SetInstFloat(ar, kordAutoReconnectCls, "retry", v);
}

void Menu::KordTick(float rd) {
    if (!isKord) return;
    if (realNow >= nextKordScan) ScanKord();
    if (realNow >= kordNextPatch) {
        kordNextPatch = realNow + 0.25f;
        bool wantTune = kordLongArmsOn || kordHighJumpOn || kordSlideyOn ||
                        kordSpeedLimitVal > 1.001f || kordTuneBaseValid;
        if (wantTune) KordApplyTuning();
        if (std::fabs(kordScaleVal - 1.f) > 0.001f || kordScaleBaseValid)
            KordApplyScale(kordScaleVal, false);
        if (kordRetryBaseValid || std::fabs(kordRetryVal - 3.f) > 0.001f)
            KordApplyReconnectDelay(kordRetryVal);
    }
    (void) rd;
}

void Menu::KordRestoreAll() {
    if (kordTuneBaseValid) {
        void* p = kordTuneTarget;
        if (p && IsAlive(p) && kordPlayerCls) {
            SetInstFloat(p, kordPlayerCls, "maxArmLength", kordArmBaseMax);
            SetInstFloat(p, kordPlayerCls, "unStickDistance", kordArmBaseUnstick);
            SetInstFloat(p, kordPlayerCls, "maxJumpSpeed", kordJumpBaseMax);
            SetInstFloat(p, kordPlayerCls, "jumpMultiplier", kordJumpBaseMul);
            SetInstFloat(p, kordPlayerCls, "velocityLimit", kordSpeedBase);
            SetInstFloat(p, kordPlayerCls, "defaultSlideFactor", kordSlideBase);
        }
        kordTuneBaseValid = false;
        kordTuneTarget = nullptr;
    }
    KordRestoreAvatarScaleChildren();
    if (kordScaleBaseValid) {
        if (kordScaleTarget && IsAlive(kordScaleTarget)) SetLocalScale(kordScaleTarget, kordBaseScale);
        kordScaleBaseValid = false;
        kordScaleTarget = nullptr;
    }
    if (kordRetryBaseValid) {
        if (kordRetryTarget && IsAlive(kordRetryTarget) && kordAutoReconnectCls)
            SetInstFloat(kordRetryTarget, kordAutoReconnectCls, "retry", kordRetryBase);
        kordRetryBaseValid = false;
        kordRetryTarget = nullptr;
    }
    kordLongArmsOn = kordHighJumpOn = kordSlideyOn = false;
    kordSpeedLimitVal = 1.f;
    kordScaleVal = 1.f;
    kordRetryVal = 3.f;
    kordNextPatch = 0.f;
}

// ---------------------------------------------------------------------------
// Kord diagnostics / safe lobby actions (read-only or client-field writes;
// no obfuscated Svyaz network methods are invoked).
// ---------------------------------------------------------------------------

void Menu::KordShowRoomInfo() {
    if (!isKord) return;
    KordEnsureClasses();
    void* rt = KordRealtime();
    if (!rt) { Notify("Kord Realtime unavailable", 2.f); return; }
    void* opts = GetInstObject(rt, kordRealtimeCls, "_joinRoomOnStartOptions");
    if (!opts) opts = KRawPtr(rt, 0x20);
    if (!opts || !IsAlive(opts)) { Notify("JoinRoomOnStartOptions unavailable", 2.f); return; }
    bool en = KRawBool(opts, 0x10, false);
    int mode = KRawInt(opts, 0x14, -1);
    std::string rn = KRawStr(opts, 0x18);
    std::string rg = KRawStr(opts, 0x20);
    int cap = KRawInt(opts, 0x28, 0);
    char b[260];
    snprintf(b, sizeof(b), "Kord room: enabled=%d mode=%d cap=%d name='%.48s' group='%.32s'",
             en ? 1 : 0, mode, cap, rn.c_str(), rg.c_str());
    Notify(b, 4.5f);
    Log("kord room: opts=%p enabled=%d mode=%d cap=%d name='%s' group='%s'",
        opts, en ? 1 : 0, mode, cap, rn.c_str(), rg.c_str());
}

void Menu::KordShowServerInfo() {
    if (!isKord) return;
    KordEnsureClasses();
    void* rt = KordRealtime();
    if (!rt) { Notify("Kord Realtime unavailable", 2.f); return; }
    std::string server = KRawStr(rt, 0x28);
    std::string gist = KRawStr(rt, 0x10);
    float sendRate = KRawFloat(rt, 0x30, 0.f);
    bool bva = KRawBool(rt, 0x34, false), bvb = KRawBool(rt, 0x35, false), bvg = KRawBool(rt, 0x4c, false);
    int bvd = KRawInt(rt, 0x40, -1), bve = KRawInt(rt, 0x44, -1), bvf = KRawInt(rt, 0x48, -1);
    void* netMgr = KRawPtr(rt, 0x80);
    void* peer = KRawPtr(rt, 0x88);
    bool bvp = KRawBool(rt, 0x90, false), bvq = KRawBool(rt, 0x91, false), bvr = KRawBool(rt, 0x92, false),
         bvs = KRawBool(rt, 0x93, false), bvt = KRawBool(rt, 0x94, false);
    int bvu = KRawInt(rt, 0x98, -1), bvx = KRawInt(rt, 0xb0, -1), bwl = KRawInt(rt, 0x110, -1);
    char b[300];
    snprintf(b, sizeof(b), "Kord link: rate=%.0fHz srv='%.24s' gist='%.18s' flags=%d%d%d%d%d%d%d ids=%d/%d/%d net=%d peer=%d",
             sendRate, server.c_str(), gist.c_str(), bva ? 1 : 0, bvb ? 1 : 0, bvg ? 1 : 0,
             bvp ? 1 : 0, bvq ? 1 : 0, bvr ? 1 : 0, bvs ? 1 : 0,
             bvd, bve, bvf, netMgr ? 1 : 0, peer ? 1 : 0);
    Notify(b, 5.f);
    Log("kord link: rt=%p server='%s' gist='%s' sendRate=%.2f bva=%d bvb=%d bvg=%d bvd=%d bve=%d bvf=%d bvp=%d bvq=%d bvr=%d bvs=%d bvt=%d bvu=%d bvx=%d bwl=%d netMgr=%p peer=%p",
        rt, server.c_str(), gist.c_str(), sendRate, bva ? 1 : 0, bvb ? 1 : 0, bvg ? 1 : 0, bvd, bve, bvf,
        bvp ? 1 : 0, bvq ? 1 : 0, bvr ? 1 : 0, bvs ? 1 : 0, bvt ? 1 : 0, bvu, bvx, bwl, netMgr, peer);
}

void Menu::KordShowPlayerList() {
    if (!isKord) return;
    KordEnsureClasses();
    void* mgr = KordAvatarManager();
    void* local = KordLocalAvatar();
    if (!kordAvatarCls) { Notify("Kord RealtimeAvatar class unavailable", 2.f); return; }
    auto avatars = FindObjectsOfType(kordAvatarCls);
    Vector3 camPos = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
    int valid = 0, localN = 0, remoteN = 0;
    for (size_t i = 0; i < avatars.size() && i < 24; i++) {
        void* av = avatars[i];
        if (!av || !IsAlive(av)) continue;
        valid++;
        bool isLoc = KordAvatarIsLocal(av, local, mgr, kordAvatarCls, kordAvatarMgrCls);
        if (isLoc) localN++; else remoteN++;
        void* go = CompGameObject(av);
        void* tr = go ? GOTransform(go) : nullptr;
        Vector3 p = (tr && IsAlive(tr)) ? GetPosition(tr) : Vector3(0, 0, 0);
        float d = Distance(p, camPos);
        std::string nm = go ? NameOf(go) : "";
        Log("kord avatar[%zu]: %s comp=%p go=%p name='%.40s' pos=(%.1f,%.1f,%.1f) d=%.1fm",
            i, isLoc ? "local" : "remote", av, go, nm.c_str(), p.x, p.y, p.z, d);
    }
    char b[220];
    snprintf(b, sizeof(b), "Kord avatars: valid=%d local=%d remote=%d (scene=%zu) localAv=%p",
             valid, localN, remoteN, avatars.size(), local);
    Notify(b, 4.f);
    Log("kord player list: %s mgr=%p", b, mgr);
}

void Menu::KordShowAutoReconnectInfo() {
    if (!isKord) return;
    KordEnsureClasses();
    void* ar = KordAutoReconnect();
    if (!ar) {
        Notify("Kord AutoReconnect component not found", 2.2f);
        Log("kord autoreconnect: not found (class=%p base=%p)", kordAutoReconnectCls, kordAutoReconnectBaseCls);
        return;
    }
    float retry = GetInstFloat(ar, kordAutoReconnectCls, "retry", KRawFloat(ar, 0x20, 3.f));
    void* link = GetInstObject(ar, kordAutoReconnectCls, "bui");
    if (!link) link = KRawPtr(ar, 0x28);
    std::string s1 = ReadStringRaw(GetInstObject(ar, kordAutoReconnectCls, "buj"));
    std::string s2 = ReadStringRaw(GetInstObject(ar, kordAutoReconnectCls, "buk"));
    std::string s3 = ReadStringRaw(GetInstObject(ar, kordAutoReconnectCls, "bul"));
    bool bum = GetInstBool(ar, kordAutoReconnectCls, "bum", KRawBool(ar, 0x48, false));
    int bun = GetInstInt(ar, kordAutoReconnectCls, "bun", KRawInt(ar, 0x4c, -1));
    void* rt = KordRealtime();
    char b[260];
    snprintf(b, sizeof(b), "AutoReconnect: retry=%.1fs flag=%d int=%d link=%d | s1='%.18s' s2='%.18s' s3='%.18s'",
             retry, bum ? 1 : 0, bun, (link && link == rt) ? 1 : 0, s1.c_str(), s2.c_str(), s3.c_str());
    Notify(b, 5.f);
    Log("kord autoreconnect: comp=%p retry=%.2f link=%p rt=%p bum=%d bun=%d s1='%s' s2='%s' s3='%s'",
        ar, retry, link, rt, bum ? 1 : 0, bun, s1.c_str(), s2.c_str(), s3.c_str());
}

void Menu::KordShowAfkInfo() {
    if (!isKord) return;
    KordEnsureClasses();
    void* afk = KordAfk();
    std::string note;
    if (afk) {
        float timer = KRawFloat(afk, 0x5c, 0.f);
        bool flagA = KRawBool(afk, 0x60, false), flagB = KRawBool(afk, 0x61, false);
        int iv = KRawInt(afk, 0x80, -1);
        Vector3 p = KRawVec3(afk, 0x28, Vector3(0, 0, 0));
        std::string s1 = KRawStr(afk, 0x68), s2 = KRawStr(afk, 0x70), s3 = KRawStr(afk, 0x78);
        char buf[160];
        snprintf(buf, sizeof(buf), "AFK timer=%.0fs flags=%d%d int=%d pos=(%.1f,%.1f,%.1f)",
                 timer, flagA ? 1 : 0, flagB ? 1 : 0, iv, p.x, p.y, p.z);
        note = buf;
        Log("kord afk: comp=%p %s strings='%s'/'%s'/'%s'", afk, buf, s1.c_str(), s2.c_str(), s3.c_str());
    } else {
        note = "Kord Afk component unavailable";
    }
    static void* naCls = nullptr;
    if (!naCls) naCls = FindClass("GorillaLocomotion", "NeverAlone");
    std::string naNote;
    if (naCls) {
        for (void* na : FindObjectsOfType(naCls)) {
            if (!na || !IsAlive(na)) continue;
            Vector2 alone = KRawVec2(na, 0x20, Vector2(0, 0));
            float maxW = KRawFloat(na, 0x28, 0.f), privW = KRawFloat(na, 0x2c, 0.f);
            float f40 = KRawFloat(na, 0x40, -1.f), f44 = KRawFloat(na, 0x44, -1.f);
            int f48 = KRawInt(na, 0x48, -1);
            bool f4c = KRawBool(na, 0x4c, false), f4d = KRawBool(na, 0x4d, false);
            std::string s50 = KRawStr(na, 0x50);
            char b[180];
            snprintf(b, sizeof(b), "NeverAlone: alone=%.1f max=%.0f priv=%.0f f=%.1f/%.1f/%d %d%d",
                     alone.x, maxW, privW, f40, f44, f48, f4c ? 1 : 0, f4d ? 1 : 0);
            naNote = b;
            Log("kord neveralone: comp=%p %s aloneY=%.1f str='%s'", na, b, alone.y, s50.c_str());
            break;
        }
    }
    std::string msg = note + " | " + (naNote.empty() ? "NeverAlone unavailable" : naNote);
    Notify(msg, 5.f);
    Log("kord afk info: %s", msg.c_str());
}

void Menu::KordResetAfk() {
    if (!isKord) return;
    KordEnsureClasses();
    void* afk = KordAfk();
    if (!afk) { Notify("Kord Afk component unavailable", 2.f); return; }
    float before = KRawFloat(afk, 0x5c, 0.f);
    SetInstFloat(afk, kordAfkCls, "cnh", 0.f);
    KRawSetFloat(afk, 0x5c, 0.f);
    char b[120];
    snprintf(b, sizeof(b), "Kord AFK idle timer reset (%.0fs -> 0s)", before);
    Notify(b, 2.f);
    Log("kord: %s afk=%p", b, afk);
}

void Menu::KordSafeReconnect() {
    if (!isKord) return;
    KordEnsureClasses();
    void* rt = KordRealtime();
    if (!rt) { Notify("Kord Realtime unavailable", 2.f); return; }
    bool linked = KRawBool(rt, 0x34, false) || KRawBool(rt, 0x35, false) || KRawBool(rt, 0x90, false) ||
                  KRawBool(rt, 0x91, false) || KRawBool(rt, 0x92, false);
    void* peer = KRawPtr(rt, 0x88);
    // Safe client-side prep only: reset the idle timer, re-apply the retry delay
    // and report link state. No obfuscated Svyaz/LiteNetLib network calls.
    void* afk = KordAfk();
    if (afk) KRawSetFloat(afk, 0x5c, 0.f);
    if (kordRetryBaseValid || std::fabs(kordRetryVal - 3.f) > 0.001f) KordApplyReconnectDelay(kordRetryVal);
    void* ar = KordAutoReconnect();
    float retry = ar ? GetInstFloat(ar, kordAutoReconnectCls, "retry", KRawFloat(ar, 0x20, 3.f)) : 3.f;
    char b[230];
    snprintf(b, sizeof(b), "Safe reconnect prep: link=%d peer=%d retry=%.1fs afkReset=%d (no network calls; rejoin manually if needed)",
             linked ? 1 : 0, peer ? 1 : 0, retry, afk ? 1 : 0);
    Notify(b, 5.f);
    Log("kord safe reconnect prep: rt=%p ar=%p afk=%p linked=%d peer=%p retry=%.2f", rt, ar, afk,
        linked ? 1 : 0, peer, retry);
}

void Menu::KordLurkerInfo() {
    if (!isKord) return;
    KordEnsureClasses();
    auto lurkers = KordActiveLurkers();
    void* tmpl = KordLurkerTemplate();
    Vector3 camPos = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
    float bestD = 1e30f;
    Vector3 bestPos(0, 0, 0);
    for (void* lk : lurkers) {
        void* tr = CompTransform(lk);
        Vector3 p = tr ? GetPosition(tr) : Vector3(0, 0, 0);
        float d = Distance(p, camPos);
        if (d < bestD) { bestD = d; bestPos = p; }
        void* head = KRawPtr(lk, 0x28);
        Log("kord lurker: comp=%p tr=%p pos=(%.2f,%.2f,%.2f) d=%.2fm head=%p flag=%d", lk, tr, p.x, p.y, p.z, d,
            head, KRawBool(lk, 0xa0, false) ? 1 : 0);
    }
    char b[240];
    if (lurkers.empty()) {
        snprintf(b, sizeof(b), "Kord Lurkers: active=0 | template=%p (%s)", tmpl,
                 tmpl ? "prefab/inactive" : "none");
    } else {
        snprintf(b, sizeof(b), "Kord Lurkers: active=%zu nearest=%.1fm at (%.1f,%.1f,%.1f) template=%p",
                 lurkers.size(), bestD, bestPos.x, bestPos.y, bestPos.z, tmpl);
    }
    Notify(b, 4.f);
    size_t scene = kordLurkerCls ? FindObjectsOfType(kordLurkerCls).size() : (size_t) 0;
    Log("kord lurker info: %s scene=%zu", b, scene);
}

void Menu::KordSpawnerInfo() {
    if (!isKord) return;
    KordEnsureClasses();
    void* sp = KordLurkerSpawner();
    if (!sp) { Notify("Kord LurkerSpawner not found", 2.2f); return; }
    Vector2 delay = KRawVec2(sp, 0x30, Vector2(0, 0));
    Vector2 dist = KRawVec2(sp, 0x38, Vector2(0, 0));
    void* lurker = GetInstObject(sp, kordLurkerSpawnerCls, "lurker");
    if (!lurker) lurker = KRawPtr(sp, 0x20);
    void* bua = GetInstObject(sp, kordLurkerSpawnerCls, "bua");
    if (!bua) bua = KRawPtr(sp, 0x40);
    void* spots = GetInstObject(sp, kordLurkerSpawnerCls, "spots");
    if (!spots) spots = KRawPtr(sp, 0x28);
    float next = KRawFloat(sp, 0x48, 0.f);
    bool bub = KRawBool(sp, 0x4c, false);
    char b[280];
    snprintf(b, sizeof(b), "LurkerSpawner: next=%.1fs busy=%d delay=%.0f-%.0fs dist=%.1f-%.1fm template=%p active=%p spots=%p",
             next, bub ? 1 : 0, delay.x, delay.y, dist.x, dist.y, lurker, bua, spots);
    Notify(b, 5.f);
    Log("kord spawner: comp=%p %s", sp, b);
}

void Menu::KordPullLurker() {
    if (!isKord) return;
    KordEnsureClasses();
    auto active = KordActiveLurkers();
    void* tmpl = KordLurkerTemplate();
    void* target = nullptr;
    bool isTemplate = false;
    Vector3 camPos = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
    if (!active.empty()) {
        float best = 1e30f;
        for (void* lk : active) {
            if (!lk || !IsAlive(lk)) continue;
            void* tr = CompTransform(lk);
            if (!tr) continue;
            float d = Distance(GetPosition(tr), camPos);
            if (d < best) { best = d; target = lk; }
        }
    }
    if (!target && tmpl && IsAlive(tmpl)) { target = tmpl; isTemplate = true; }
    if (!target) { Notify("No Lurker or spawner template found", 2.4f); return; }
    void* go = CompGameObject(target);
    void* tr = go ? GOTransform(go) : nullptr;
    if (!tr || !IsAlive(tr)) { Notify("Lurker transform unavailable", 2.f); return; }
    Vector3 fwd = (camT && IsAlive(camT)) ? GetForward(camT) : Vector3(0, 0, 1);
    fwd.y = 0.f;
    if (Length(fwd) < 0.01f) fwd = Vector3(0, 0, 1);
    fwd = Normalized(fwd);
    Vector3 dst = camPos + fwd * 2.2f;
    Vector3 cur = GetPosition(tr);
    void* head = KRawPtr(target, 0x28);
    if (head && IsAlive(head)) {
        Vector3 hp = GetPosition(head);
        float offY = hp.y - cur.y;
        if (std::isfinite(offY) && std::fabs(offY) < 10.f) dst.y = camPos.y - offY;
    } else {
        dst.y = cur.y;
    }
    SetPosition(tr, dst);
    char b[200];
    snprintf(b, sizeof(b), "Pulled %s Lurker to (%.1f,%.1f,%.1f)",
             isTemplate ? "inactive template" : "active", dst.x, dst.y, dst.z);
    Notify(b, 3.f);
    Log("kord pull lurker: target=%p template=%d go=%p from=(%.2f,%.2f,%.2f) to=(%.2f,%.2f,%.2f)",
        target, isTemplate ? 1 : 0, go, cur.x, cur.y, cur.z, dst.x, dst.y, dst.z);
    Haptic(0.4f, 0.05f);
}

void Menu::KordClearLurkers() {
    if (!isKord) return;
    KordEnsureClasses();
    auto lurkers = KordActiveLurkers();
    void* tmpl = KordLurkerTemplate();
    int n = 0, skipped = 0;
    for (void* lk : lurkers) {
        if (!lk || !IsAlive(lk)) continue;
        if (tmpl && lk == tmpl) { skipped++; continue; }
        void* go = CompGameObject(lk);
        if (go && IsAlive(go)) {
            Destroy(go);
            n++;
        }
    }
    char b[200];
    if (n == 0) {
        if (lurkers.empty()) snprintf(b, sizeof(b), "No active Lurkers to clear");
        else snprintf(b, sizeof(b), "No removable Lurkers (kept %d template reference)", skipped);
    } else {
        snprintf(b, sizeof(b), "Cleared %d active Lurker(s)%s", n, skipped ? " (template kept)" : "");
    }
    Notify(b, 3.f);
    Log("kord clear lurkers: cleared=%d skippedTemplate=%d active=%zu", n, skipped, lurkers.size());
}

void Menu::KordRebind() {
    if (!isKord) return;
    kordPlayerCls = kordAvatarCls = kordAvatarMgrCls = kordRealtimeCls = nullptr;
    kordAutoReconnectCls = kordAutoReconnectBaseCls = nullptr;
    kordLurkerCls = kordLurkerBaseCls = kordLurkerSpawnerCls = kordLurkerSpawnerBaseCls = nullptr;
    kordAfkCls = nullptr;
    kordPlayerInst = kordAvatarMgrInst = kordRealtimeInst = kordLocalAvatar = nullptr;
    kordAutoReconnectInst = kordAfkInst = nullptr;
    nextKordPlayerTry = 0.f;
    nextKordScan = 0.f;
    KordEnsureClasses();
    ScanKord();
    EnsureRefs(true);
    EnsurePlayer(true);
    int avatars = kordAvatarCls ? (int) FindObjectsOfType(kordAvatarCls).size() : 0;
    char b[220];
    snprintf(b, sizeof(b), "Kord rebind: player=%p mgr=%p localAvatar=%p rt=%p avatars=%d",
             kordPlayerInst, kordAvatarMgrInst, kordLocalAvatar, kordRealtimeInst, avatars);
    Notify(b, 3.5f);
    Log("kord rebind: %s", b);
}

void Menu::BuildKordTab() {
    if (kordCat < 0) return;
    int c = kordCat;

    AddMod(c, "kord_longarms", "Kord Long Arms", ModType::Toggle, [this](bool on) {
        kordLongArmsOn = on;
        kordNextPatch = 0.f;
        KordApplyTuning();
        Notify(on ? "Kord Long Arms ON" : "Kord Long Arms OFF", 1.4f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Kord: multiplies GorillaLocomotion.Player maxArmLength by 4x and unStickDistance by 3x; restores the exact captured baselines when off or reset.");

    AddMod(c, "kord_highjump", "Kord High Jump", ModType::Toggle, [this](bool on) {
        kordHighJumpOn = on;
        kordNextPatch = 0.f;
        KordApplyTuning();
        Notify(on ? "Kord High Jump ON" : "Kord High Jump OFF", 1.4f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Kord: multiplies GorillaLocomotion.Player maxJumpSpeed and jumpMultiplier by 2.2x from the captured baseline; restores it when off or reset.");

    AddSlider(c, "kord_speedlimit", "Kord Speed Limit", 1.f, 64.f, 0.5f, 1.f, [this](float v) {
        kordSpeedLimitVal = v;
        KordApplyTuning();
    }, "x", 1,
        "Kord: scales GorillaLocomotion.Player velocityLimit continuously from 1x to 64x from the captured baseline. High values are very fast; use a private lobby.");

    AddMod(c, "kord_slidey", "Kord Slidey Hands", ModType::Toggle, [this](bool on) {
        kordSlideyOn = on;
        kordNextPatch = 0.f;
        KordApplyTuning();
        Notify(on ? "Kord Slidey Hands ON" : "Kord Slidey Hands OFF", 1.4f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Kord: multiplies GorillaLocomotion.Player defaultSlideFactor by 5x for low-friction sliding on surfaces; restores the captured baseline when off.");

    AddSlider(c, "kord_scale", "Kord Player Scale", 0.25f, 4.f, 0.05f, 1.f, [this](float v) {
        KordApplyScale(v, false);
    }, "x", 2,
        "Kord: scales the local Svyaz.RealtimeAvatar root (falls back to the Player transform) from 0.25x to 4x; 1x and reset restore the original scale.");

    AddMod(c, "kord_esp", "Kord ESP Chams", ModType::Toggle, [this](bool on) {
        espEnabled = on;
        espNextScan = 0.f;
        if (auto* m = FindMod("esp")) m->enabled = on;
        if (!on && !tracersEnabled && !NetPrefabScannerActive()) overlayCleanupPending = true;
        Notify(on ? "Kord ESP Chams ON" : "Kord ESP Chams OFF", 1.5f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Kord: universal through-wall chams on remote Svyaz.RealtimeAvatar players and active Lurkers; your own local avatar is filtered out while remotes exist.");

    AddMod(c, "kord_tracers", "Kord Tracers", ModType::Toggle, [this](bool on) {
        tracersEnabled = on;
        espNextScan = 0.f;
        if (auto* m = FindMod("tracers")) m->enabled = on;
        if (!on && !espEnabled && !NetPrefabScannerActive()) overlayCleanupPending = true;
        Notify(on ? "Kord Tracers ON" : "Kord Tracers OFF", 1.4f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Kord: draws through-wall tracer lines from your camera to every remote RealtimeAvatar player and active Lurker discovered by Kord ESP.");

    AddMod(c, "kord_lurkerinfo", "Lurker Radar / Info", ModType::Action, nullptr, [this]() { KordLurkerInfo(); },
        nullptr, {}, false, nullptr,
        "Kord: reports the number of active Lurker instances, the nearest Lurker distance/position and the spawner template pointer in the notification and log.");

    AddMod(c, "kord_spawnerinfo", "Lurker Spawner Info", ModType::Action, nullptr, [this]() { KordSpawnerInfo(); },
        nullptr, {}, false, nullptr,
        "Kord: reads LurkerSpawner next spawn time, busy flag, delay/distance ranges and lurker/spots references without modifying the spawner.");

    AddMod(c, "kord_pull_lurker", "Pull Lurker Here", ModType::Action, nullptr, [this]() { KordPullLurker(); },
        nullptr, {}, false, nullptr,
        "Kord: moves the nearest active Lurker (or the spawner template if none active) to 2.2m in front of your camera; never calls Instantiate.");

    AddMod(c, "kord_clear_lurkers", "Clear Active Lurkers", ModType::Action, nullptr, [this]() { KordClearLurkers(); },
        nullptr, {}, false, nullptr,
        "Kord: destroys active Lurker GameObjects via Object.Destroy while keeping the spawner's template reference intact; the spawner may create new ones later.");

    AddMod(c, "kord_room_info", "Room / Join Options Info", ModType::Action, nullptr, [this]() { KordShowRoomInfo(); },
        nullptr, {}, false, nullptr,
        "Kord: shows JoinRoomOnStartOptions (enabled, mode, room name, group name, capacity) from the live Svyaz.Realtime component.");

    AddMod(c, "kord_server_info", "Server / Link Diagnostics", ModType::Action, nullptr, [this]() { KordShowServerInfo(); },
        nullptr, {}, false, nullptr,
        "Kord: diagnostic readout of Svyaz.Realtime server/gist strings, send rate, connection booleans, id fields, NetManager and NetPeer pointers.");

    AddMod(c, "kord_playerlist", "Avatar / Player List", ModType::Action, nullptr, [this]() { KordShowPlayerList(); },
        nullptr, {}, false, nullptr,
        "Kord: counts local and remote Svyaz.RealtimeAvatar components in the scene and logs each avatar's GameObject name, position and distance.");

    AddMod(c, "kord_reconnect_info", "AutoReconnect Info", ModType::Action, nullptr, [this]() { KordShowAutoReconnectInfo(); },
        nullptr, {}, false, nullptr,
        "Kord: reads Svyaz.AutoReconnect retry delay, boolean/int fields and its three stored strings from the live reconnect component.");

    AddSlider(c, "kord_retrydelay", "AutoReconnect Retry", 0.5f, 30.f, 0.5f, 3.f, [this](float v) {
        KordApplyReconnectDelay(v);
    }, "s", 1,
        "Kord: sets Svyaz.AutoReconnect.retry (seconds) on the live reconnect component from 0.5s to 30s; the original value is restored on reset.");

    AddMod(c, "kord_saferconnect", "Safe Reconnect Prep", ModType::Action, nullptr, [this]() { KordSafeReconnect(); },
        nullptr, {}, false, nullptr,
        "Kord: client-side reconnect prep that resets the AFK idle timer, reapplies the retry delay and reports link state; it never invokes obfuscated network methods.");

    AddMod(c, "kord_afkinfo", "AFK / NeverAlone Info", ModType::Action, nullptr, [this]() { KordShowAfkInfo(); },
        nullptr, {}, false, nullptr,
        "Kord: reads GorillaLocomotion.Afk idle timer/flags/strings and GorillaLocomotion.NeverAlone alone-time wait fields for lobby diagnostics.");

    AddMod(c, "kord_resetafk", "Reset AFK Idle Timer", ModType::Action, nullptr, [this]() { KordResetAfk(); },
        nullptr, {}, false, nullptr,
        "Kord: resets the GorillaLocomotion.Afk idle timer field (cnh) to zero so the anti-AFK counter restarts without invoking network calls.");

    AddMod(c, "kord_rebind", "Rebind Kord References", ModType::Action, nullptr, [this]() { KordRebind(); },
        nullptr, {}, false, nullptr,
        "Kord: clears cached Svyaz/GorillaLocomotion class and instance references, rescans the current scene and rebinds the player and avatar manager.");
}

} // namespace UM

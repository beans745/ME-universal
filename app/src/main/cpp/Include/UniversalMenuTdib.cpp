#include "UniversalMenu.hpp"
#include <cstdio>

namespace UM {

// ---------------------------------------------------------------------------
// The Day It Began (TDiB) support.
// TDiB is a Gorilla-Tag-like Photon VR game (NewGorillaLocomotion.Player +
// Jittles.Weapons). Its Assembly-CSharp is unobfuscated, so most features are
// driven by named fields/methods. Anti-cheat: Jittles.Security / NetworkGuard /
// MovementWatch / IntegrityReport - use private lobbies and client-side mods.
// ---------------------------------------------------------------------------

static bool RawOk(void* inst, size_t off, size_t n) {
    if (!inst || off > 0x40000 || !IsPlausibleObject(inst)) return false;
    return IsReadableAddress(reinterpret_cast<char*>(inst) + off, n);
}
static void* RawPtr(void* inst, size_t off) {
    if (!RawOk(inst, off, sizeof(void*))) return nullptr;
    return *reinterpret_cast<void**>(reinterpret_cast<char*>(inst) + off);
}
static float RawFloat(void* inst, size_t off, float def = 0.f) {
    if (!RawOk(inst, off, sizeof(float))) return def;
    return *reinterpret_cast<float*>(reinterpret_cast<char*>(inst) + off);
}
static void RawSetFloat(void* inst, size_t off, float v) {
    if (RawOk(inst, off, sizeof(float))) *reinterpret_cast<float*>(reinterpret_cast<char*>(inst) + off) = v;
}
static bool RawBool(void* inst, size_t off, bool def = false) {
    if (!RawOk(inst, off, sizeof(bool))) return def;
    return *reinterpret_cast<bool*>(reinterpret_cast<char*>(inst) + off) != 0;
}
static void RawSetBool(void* inst, size_t off, bool v) {
    if (RawOk(inst, off, sizeof(bool))) *reinterpret_cast<bool*>(reinterpret_cast<char*>(inst) + off) = v ? 1 : 0;
}
static int RawInt(void* inst, size_t off, int def = 0) {
    if (!RawOk(inst, off, sizeof(int))) return def;
    return *reinterpret_cast<int*>(reinterpret_cast<char*>(inst) + off);
}
static void RawSetInt(void* inst, size_t off, int v) {
    if (RawOk(inst, off, sizeof(int))) *reinterpret_cast<int*>(reinterpret_cast<char*>(inst) + off) = v;
}

void* Menu::TdibPlayer() {
    if (!isTdib) return nullptr;
    if (!tdibPlayerCls) tdibPlayerCls = FindClass("NewGorillaLocomotion", "Player");
    if (!tdibPlayerCls) return nullptr;
    if (tdibPlayerInst && IsAlive(tdibPlayerInst)) return tdibPlayerInst;
    tdibPlayerInst = nullptr;
    void* f = FindField(tdibPlayerCls, "_instance");
    if (f) {
        void* inst = nullptr;
        if (GetStaticFieldRaw(f, &inst, sizeof(inst)) && inst && IsAlive(inst)) {
            tdibPlayerInst = inst;
            return inst;
        }
    }
    for (void* o : FindObjectsOfType(tdibPlayerCls)) {
        if (o && IsAlive(o)) {
            tdibPlayerInst = o;
            return o;
        }
    }
    return nullptr;
}

void* Menu::TdibLocalRig() {
    if (!isTdib) return nullptr;
    if (!tdibRigCls) tdibRigCls = FindClass("Jittles.Weapons", "ApeHandRig");
    if (!tdibRigCls) return nullptr;
    if (tdibLocalRig && IsAlive(tdibLocalRig)) return tdibLocalRig;
    tdibLocalRig = nullptr;
    static void* localField = nullptr;
    static void* seenCls = nullptr;
    if (seenCls != tdibRigCls) {
        seenCls = tdibRigCls;
        localField = FindField(tdibRigCls, "<Local>k__BackingField");
        if (!localField) localField = FindField(tdibRigCls, "Local");
    }
    if (localField) {
        void* inst = nullptr;
        if (GetStaticFieldRaw(localField, &inst, sizeof(inst)) && inst && IsAlive(inst)) {
            tdibLocalRig = inst;
            return inst;
        }
    }
    for (void* o : FindObjectsOfType(tdibRigCls)) {
        if (!o || !IsAlive(o)) continue;
        if (GetInstBool(o, tdibRigCls, "isLocalPlayer", false)) {
            tdibLocalRig = o;
            return o;
        }
    }
    return nullptr;
}

void* Menu::TdibManager() {
    if (!isTdib) return nullptr;
    if (!tdibMgrCls) tdibMgrCls = FindClass("Photon.VR", "PhotonVRManager");
    if (!tdibMgrCls) return nullptr;
    if (tdibMgrInst && IsAlive(tdibMgrInst)) return tdibMgrInst;
    tdibMgrInst = nullptr;
    static void* mgrField = nullptr;
    static void* seenCls = nullptr;
    if (seenCls != tdibMgrCls) {
        seenCls = tdibMgrCls;
        mgrField = FindField(tdibMgrCls, "<Manager>k__BackingField");
        if (!mgrField) mgrField = FindField(tdibMgrCls, "Manager");
    }
    if (mgrField) {
        void* inst = nullptr;
        if (GetStaticFieldRaw(mgrField, &inst, sizeof(inst)) && inst && IsAlive(inst)) {
            tdibMgrInst = inst;
            return inst;
        }
    }
    for (void* o : FindObjectsOfType(tdibMgrCls)) {
        if (o && IsAlive(o)) {
            tdibMgrInst = o;
            return o;
        }
    }
    return nullptr;
}

void* Menu::TdibLocalHealth() {
    if (!isTdib) return nullptr;
    if (!tdibHealthCls) tdibHealthCls = FindClass("Jittles.Weapons", "PlayerHealth");
    if (tdibHealthInst && IsAlive(tdibHealthInst)) return tdibHealthInst;
    tdibHealthInst = nullptr;
    void* rig = TdibLocalRig();
    if (rig && tdibRigCls) {
        void* h = GetInstObject(rig, tdibRigCls, "health");
        if (h && IsAlive(h)) {
            tdibHealthInst = h;
            return h;
        }
    }
    void* p = TdibPlayer();
    if (p) {
        void* go = CompGameObject(p);
        if (go && tdibHealthCls) {
            for (void* h : GetComponentsInChildren(go, tdibHealthCls)) {
                if (h && IsAlive(h)) {
                    tdibHealthInst = h;
                    return h;
                }
            }
        }
    }
    if (tdibHealthCls) {
        for (void* h : FindObjectsOfType(tdibHealthCls)) {
            if (h && IsAlive(h) && GetInstBool(h, tdibHealthCls, "isAuthority", false)) {
                tdibHealthInst = h;
                return h;
            }
        }
    }
    return nullptr;
}

void Menu::ScanTdib() {
    if (!isTdib) return;
    nextTdibScan = realNow + 1.2f;
    if (!tdibPlayerCls) tdibPlayerCls = FindClass("NewGorillaLocomotion", "Player");
    if (!tdibRigCls) tdibRigCls = FindClass("Jittles.Weapons", "ApeHandRig");
    if (!tdibHealthCls) tdibHealthCls = FindClass("Jittles.Weapons", "PlayerHealth");
    if (!tdibFirearmCls) tdibFirearmCls = FindClass("Jittles.Weapons", "Firearm");
    if (!tdibMagCls) tdibMagCls = FindClass("Jittles.Weapons", "Magazine");
    if (!tdibGrenadeCls) tdibGrenadeCls = FindClass("Jittles.Weapons", "Grenade");
    if (!tdibRecoilCls) tdibRecoilCls = FindClass("Jittles.Weapons", "WeaponRecoil");
    if (!tdibDefCls) tdibDefCls = FindClass("Jittles.Weapons", "WeaponDefinition");
    if (!tdibPouchCls) tdibPouchCls = FindClass("Jittles.Weapons", "MagazinePouch");
    if (!tdibMgrCls) tdibMgrCls = FindClass("Photon.VR", "PhotonVRManager");
    if (!tdibPvpCls) tdibPvpCls = FindClass("Photon.VR.Player", "PhotonVRPlayer");
    if (!tdibArmoryCls) tdibArmoryCls = FindClass("Jittles.Online", "ArmoryMenu");
    if (!tdibCatCls) tdibCatCls = FindClass("Jittles.Online", "ArmoryCatalog");
    if (!tdibItemCls) tdibItemCls = FindClass("Jittles.Online", "ArmoryItem");
    if (!tdibAllowCls) tdibAllowCls = FindClass("Jittles.Online", "ArmoryAllowance");
    if (!tdibTeleportCls) tdibTeleportCls = FindClass("", "BestTeleport");
    tdibPlayerInst = TdibPlayer();
    tdibLocalRig = TdibLocalRig();
    tdibMgrInst = TdibManager();
    int mask = (tdibPlayerCls ? 1 : 0) | (tdibRigCls ? 2 : 0) | (tdibHealthCls ? 4 : 0) |
               (tdibFirearmCls ? 8 : 0) | (tdibMagCls ? 16 : 0) | (tdibGrenadeCls ? 32 : 0) |
               (tdibMgrCls ? 64 : 0) | (tdibPvpCls ? 128 : 0) | (tdibArmoryCls ? 256 : 0) |
               (tdibTeleportCls ? 512 : 0) | (tdibPlayerInst ? 1024 : 0) | (tdibLocalRig ? 2048 : 0) |
               (tdibPouchCls ? 4096 : 0) | (tdibDefCls ? 8192 : 0) | (tdibCatCls ? 16384 : 0) |
               (tdibItemCls ? 32768 : 0) | (tdibAllowCls ? 65536 : 0);
    static int lastMask = -1;
    if (mask != lastMask) {
        lastMask = mask;
        Log("tdib scan: Player=%p Rig=%p Health=%p Gun=%p Mag=%p Pouch=%p Def=%p Grenade=%p Mgr=%p Pvp=%p Armory=%p Cat=%p Item=%p Allow=%p Tp=%p inst=%p localRig=%p",
            tdibPlayerCls, tdibRigCls, tdibHealthCls, tdibFirearmCls, tdibMagCls, tdibPouchCls, tdibDefCls, tdibGrenadeCls,
            tdibMgrCls, tdibPvpCls, tdibArmoryCls, tdibCatCls, tdibItemCls, tdibAllowCls, tdibTeleportCls, tdibPlayerInst, tdibLocalRig);
    }
}

void Menu::TdibApplyLongArms(bool on) {
    void* p = TdibPlayer();
    if (!p) return;
    if (!tdibArmBaseValid) {
        tdibArmBaseMax = GetInstFloat(p, tdibPlayerCls, "maxArmLength", 1.5f);
        tdibArmBaseUnstick = GetInstFloat(p, tdibPlayerCls, "unStickDistance", 1.f);
        tdibArmBaseValid = true;
    }
    if (on) {
        SetInstFloat(p, tdibPlayerCls, "maxArmLength", tdibArmBaseMax * 4.f);
        SetInstFloat(p, tdibPlayerCls, "unStickDistance", tdibArmBaseUnstick * 3.f);
    } else {
        SetInstFloat(p, tdibPlayerCls, "maxArmLength", tdibArmBaseMax);
        SetInstFloat(p, tdibPlayerCls, "unStickDistance", tdibArmBaseUnstick);
        tdibArmBaseValid = false;
    }
}

void Menu::TdibApplyHighJump(bool on) {
    void* p = TdibPlayer();
    if (!p) return;
    if (!tdibJumpBaseValid) {
        tdibJumpBaseMax = GetInstFloat(p, tdibPlayerCls, "maxJumpSpeed", 8.f);
        tdibJumpBaseMul = GetInstFloat(p, tdibPlayerCls, "jumpMultiplier", 1.1f);
        tdibJumpBaseValid = true;
    }
    if (on) {
        SetInstFloat(p, tdibPlayerCls, "maxJumpSpeed", tdibJumpBaseMax * 2.2f);
        SetInstFloat(p, tdibPlayerCls, "jumpMultiplier", tdibJumpBaseMul * 2.2f);
    } else {
        SetInstFloat(p, tdibPlayerCls, "maxJumpSpeed", tdibJumpBaseMax);
        SetInstFloat(p, tdibPlayerCls, "jumpMultiplier", tdibJumpBaseMul);
        tdibJumpBaseValid = false;
    }
}

void Menu::TdibApplyScale(float mult, bool announce) {
    void* p = TdibPlayer();
    if (!p) return;
    void* target = CompTransform(TdibLocalRig());
    if (!target || !IsAlive(target)) target = CompTransform(p);
    if (!target || !IsAlive(target)) return;
    if (!tdibScaleBaseValid || tdibScaleTarget != target) {
        tdibBaseScale = GetLocalScale(target);
        if (!(tdibBaseScale.x > 0.0001f) || !(tdibBaseScale.y > 0.0001f) || !(tdibBaseScale.z > 0.0001f))
            tdibBaseScale = Vector3(1.f, 1.f, 1.f);
        tdibScaleBaseValid = true;
        tdibScaleTarget = target;
    }
    if (!std::isfinite(mult) || mult < 0.25f) mult = 0.25f;
    if (mult > 4.f) mult = 4.f;
    SetLocalScale(target, Vector3(tdibBaseScale.x * mult, tdibBaseScale.y * mult, tdibBaseScale.z * mult));
    tdibScaleVal = mult;
    if (announce) {
        char b[64];
        snprintf(b, sizeof(b), "Player scale %.2fx", mult);
        Notify(b, 1.5f);
    }
}

void Menu::TdibApplySpeedLimit(float mult) {
    void* p = TdibPlayer();
    if (!p) return;
    if (!tdibSpeedLimitBaseValid) {
        tdibSpeedLimitBase = GetInstFloat(p, tdibPlayerCls, "velocityLimit", 0.4f);
        if (!(tdibSpeedLimitBase > 0.001f) || !std::isfinite(tdibSpeedLimitBase)) tdibSpeedLimitBase = 0.4f;
        tdibSpeedLimitBaseValid = true;
    }
    if (!std::isfinite(mult) || mult < 1.f) mult = 1.f;
    if (mult > 64.f) mult = 64.f;
    SetInstFloat(p, tdibPlayerCls, "velocityLimit", tdibSpeedLimitBase * mult);
    tdibSpeedLimitVal = mult;
}

void Menu::TdibApplyGod(bool on) {
    void* h = TdibLocalHealth();
    if (!h) return;
    if (on) {
        if (!tdibGodBaseValid) {
            tdibGodBaseCanDie = RawBool(h, 0x30, true);
            tdibGodBaseRegen = RawFloat(h, 0x4c, 0.f);
            tdibGodBaseRegenDelay = RawFloat(h, 0x50, 0.f);
            tdibGodBaseValid = true;
        }
        RawSetBool(h, 0x30, false);
        RawSetFloat(h, 0x4c, 100.f);
        RawSetFloat(h, 0x50, 0.f);
        if (RawBool(h, 0x68, false)) {
            MethodRef revive = FindMethod(tdibHealthCls, "Revive", {}, false);
            if (revive.valid()) CallI<void>(revive, h);
        }
    } else {
        if (tdibGodBaseValid) {
            RawSetBool(h, 0x30, tdibGodBaseCanDie);
            RawSetFloat(h, 0x4c, tdibGodBaseRegen);
            RawSetFloat(h, 0x50, tdibGodBaseRegenDelay);
            tdibGodBaseValid = false;
        }
    }
}

void Menu::TdibApplyColour(Color c) {
    void* mgr = TdibManager();
    if (!mgr) return;
    if (!tdibColorBaseValid) {
        tdibBaseColor = GetInstColor(mgr, tdibMgrCls, "Colour", Color(1, 1, 1, 1));
        tdibColorBaseValid = true;
    }
    SetInstColor(mgr, tdibMgrCls, "Colour", c);
    static MethodRef setColour;
    static void* seenCls = nullptr;
    if (seenCls != tdibMgrCls) {
        seenCls = tdibMgrCls;
        setColour = FindMethod(tdibMgrCls, "SetColour", {TS::Class(cColor, 0)}, false);
        if (!setColour.valid()) setColour = FindMethod(tdibMgrCls, "SetColour", {TS::Wildcard(0)}, false);
    }
    if (setColour.valid()) CallI<void>(setColour, mgr, c);
    void* lp = GetInstObject(mgr, tdibMgrCls, "LocalPlayer");
    if (lp && tdibPvpCls && IsAlive(lp)) {
        void* list = GetInstObject(lp, tdibPvpCls, "ColourObjects");
        if (list) {
            void* items = RawPtr(list, 0x10);
            int n = RawInt(list, 0x18, 0);
            if (items && n > 0 && n < 256) {
                void** data = reinterpret_cast<void**>(reinterpret_cast<char*>(items) + 0x20);
                for (int i = 0; i < n; i++) {
                    void* rend = data[i];
                    if (rend && IsAlive(rend)) SetRendererColor(rend, c);
                }
            }
        }
    }
}

void Menu::TdibRestoreColour() {
    if (!tdibColorBaseValid) return;
    void* mgr = TdibManager();
    if (mgr) {
        SetInstColor(mgr, tdibMgrCls, "Colour", tdibBaseColor);
        static MethodRef setColour;
        static void* seenCls = nullptr;
        if (seenCls != tdibMgrCls) {
            seenCls = tdibMgrCls;
            setColour = FindMethod(tdibMgrCls, "SetColour", {TS::Class(cColor, 0)}, false);
            if (!setColour.valid()) setColour = FindMethod(tdibMgrCls, "SetColour", {TS::Wildcard(0)}, false);
        }
        if (setColour.valid()) CallI<void>(setColour, mgr, tdibBaseColor);
    }
    tdibColorBaseValid = false;
    tdibRainbowOn = false;
}

void Menu::TdibApplyColourPreset(int idx) {
    static const Color kCols[] = {
            Color(1.f, 1.f, 1.f, 1.f), Color(1.f, 0.08f, 0.08f, 1.f), Color(0.08f, 1.f, 0.12f, 1.f),
            Color(0.10f, 0.35f, 1.f, 1.f), Color(1.f, 0.88f, 0.08f, 1.f), Color(1.f, 0.08f, 1.f, 1.f),
            Color(0.05f, 1.f, 1.f, 1.f), Color(1.f, 0.45f, 0.05f, 1.f), Color(0.55f, 0.15f, 1.f, 1.f)
    };
    tdibColorIdx = idx;
    if (idx == 9) {
        tdibRainbowOn = true;
        tdibNextColour = 0.f;
        Notify("Player colour: Rainbow", 1.4f);
        return;
    }
    tdibRainbowOn = false;
    if (idx == 10) {
        TdibRestoreColour();
        Notify("Player colour restored", 1.4f);
        return;
    }
    int ci = idx < 0 ? 0 : (idx > 8 ? 0 : idx);
    TdibApplyColour(kCols[ci]);
    Notify("Player colour preset applied", 1.4f);
}

bool Menu::TdibAnyGunModOn() {
    return tdibNoRecoilOn || tdibNoSpreadOn || tdibRapidFireOn || tdibInfAmmoOn ||
           tdibFireRateMult > 1.001f || tdibDamageMult > 1.001f || tdibRangeMult > 1.001f ||
           tdibImpactMult > 1.001f || tdibMagSizeMult > 1.001f ||
           tdibAutoFireOn || tdibOverPenOn || tdibHairTriggerOn || tdibInfMagsOn;
}

void Menu::TdibRestoreWeaponPatches() {
    for (auto& s : tdibDefSaves) {
        if (!s.obj || !IsAlive(s.obj)) continue;
        RawSetFloat(s.obj, 0x48, s.spread1);
        RawSetFloat(s.obj, 0x4c, s.spread2);
        RawSetFloat(s.obj, 0x2c, s.rpm);
        RawSetFloat(s.obj, 0x90, s.kick);
        RawSetFloat(s.obj, 0x94, s.climb);
        RawSetFloat(s.obj, 0x98, s.side);
        RawSetFloat(s.obj, 0x9c, s.strength);
        RawSetFloat(s.obj, 0x3c, s.damage);
        RawSetFloat(s.obj, 0x44, s.range);
        RawSetFloat(s.obj, 0x54, s.impact);
        RawSetBool(s.obj, 0x40, s.overPen);
        RawSetInt(s.obj, 0x28, s.fireMode);
        RawSetInt(s.obj, 0x6c, s.magCap);
        RawSetFloat(s.obj, 0x34, s.triggerPull);
        RawSetFloat(s.obj, 0x38, s.triggerReset);
    }
    tdibDefSaves.clear();
    for (auto& m : tdibMagSaves) {
        if (!m.mag || !IsAlive(m.mag)) continue;
        RawSetInt(m.mag, 0x28, m.capacity);
        if (m.capacity > 0 && RawInt(m.mag, 0x2c, 0) > m.capacity) RawSetInt(m.mag, 0x2c, m.capacity);
    }
    tdibMagSaves.clear();
    tdibInfAmmoStates.clear();
}

void Menu::TdibRestoreGunModes() {
    for (auto& s : tdibGunModes) {
        if (!s.gun || !IsAlive(s.gun)) continue;
        RawSetInt(s.gun, 0xb8, s.mode);
    }
    tdibGunModes.clear();
}

void Menu::TdibRestorePouches() {
    for (auto& s : tdibPouchSaves) {
        if (!s.obj || !IsAlive(s.obj)) continue;
        RawSetBool(s.obj, 0x2d, s.infinite);
        RawSetInt(s.obj, 0x30, s.reserve);
    }
    tdibPouchSaves.clear();
}

void Menu::TdibRestoreGunPatchesAll() {
    TdibRestoreWeaponPatches();
    TdibRestoreGunModes();
    TdibRestorePouches();
}

void Menu::TdibRefreshGunPatches() {
    tdibNextGunPatch = 0.f;
    if (TdibAnyGunModOn()) {
        TdibPatchWeapons();
    } else {
        TdibRestoreGunPatchesAll();
    }
}

void Menu::TdibPatchWeapons() {
    auto multOf = [](float m) { return (std::isfinite(m) && m > 0.0001f) ? m : 1.f; };
    float fireMul = multOf(tdibFireRateMult);
    float dmgMul = multOf(tdibDamageMult);
    float rangeMul = multOf(tdibRangeMult);
    float impactMul = multOf(tdibImpactMult);
    float magMulF = multOf(tdibMagSizeMult);
    auto magMulInt = [magMulF](int cap) -> int {
        if (cap <= 0 || magMulF <= 1.001f) return cap;
        double v = (double) cap * (double) magMulF;
        long long r = (long long) std::floor(v + 0.5);
        if (r < 1) r = 1;
        if (r > 9999) r = 9999;
        return (int) r;
    };

    if (tdibFirearmCls) {
        for (void* gun : FindObjectsOfType(tdibFirearmCls)) {
            if (!gun || !IsAlive(gun)) continue;
            void* def = RawPtr(gun, 0x20);
            if (def && IsAlive(def)) {
                TdibDefSave* save = nullptr;
                for (auto& s : tdibDefSaves) if (s.obj == def) { save = &s; break; }
                if (!save) {
                    TdibDefSave s;
                    s.obj = def;
                    s.spread1 = RawFloat(def, 0x48);
                    s.spread2 = RawFloat(def, 0x4c);
                    s.rpm = RawFloat(def, 0x2c);
                    s.kick = RawFloat(def, 0x90);
                    s.climb = RawFloat(def, 0x94);
                    s.side = RawFloat(def, 0x98);
                    s.strength = RawFloat(def, 0x9c);
                    s.damage = RawFloat(def, 0x3c);
                    s.range = RawFloat(def, 0x44);
                    s.impact = RawFloat(def, 0x54);
                    s.overPen = RawBool(def, 0x40, false);
                    s.fireMode = RawInt(def, 0x28, 0);
                    s.magCap = RawInt(def, 0x6c, 0);
                    s.triggerPull = RawFloat(def, 0x34, 0.f);
                    s.triggerReset = RawFloat(def, 0x38, 0.f);
                    tdibDefSaves.push_back(s);
                    save = &tdibDefSaves.back();
                }
                RawSetFloat(def, 0x48, tdibNoSpreadOn ? 0.f : save->spread1);
                RawSetFloat(def, 0x4c, tdibNoSpreadOn ? 0.f : save->spread2);
                // Remote NetworkFirearm.ShotOk enforces a rate gate of
                // rpm/60 * networkRateTolerance (capacity s11*3+10 tokens).
                // Never write networkRateTolerance; only allow a boost that fits
                // inside 98% of the tolerance budget so remote validation accepts
                // every shot instead of silently dropping RPC_Shot.
                float tol = RawFloat(def, 0x1a0, 1.f);
                if (!(tol > 0.f) || tol != tol || tol > 1.e6f) tol = 1.f;
                float rateCap = tol * 0.98f;
                if (rateCap < 1.f) rateCap = 1.f;
                float baseRpm = save->rpm > 0.f ? save->rpm : 0.f;
                float desiredRpm = (tdibRapidFireOn ? 1200.f : baseRpm) * fireMul;
                if (baseRpm > 0.f) {
                    float maxRpm = baseRpm * rateCap;
                    if (desiredRpm > maxRpm) desiredRpm = maxRpm;
                    if (desiredRpm < 0.f) desiredRpm = 0.f;
                }
                RawSetFloat(def, 0x2c, desiredRpm);
                RawSetFloat(def, 0x90, tdibNoRecoilOn ? 0.f : save->kick);
                RawSetFloat(def, 0x94, tdibNoRecoilOn ? 0.f : save->climb);
                RawSetFloat(def, 0x98, tdibNoRecoilOn ? 0.f : save->side);
                RawSetFloat(def, 0x9c, tdibNoRecoilOn ? 0.f : save->strength);
                RawSetFloat(def, 0x3c, save->damage * dmgMul);
                // Remote ShotOk rejects any hit farther than baseRange + 20m
                // from the shot origin. Cap patched range at baseRange + 19.5.
                float desiredRange = save->range * rangeMul;
                if (save->range > 0.f) {
                    float maxRange = save->range + 19.5f;
                    if (desiredRange > maxRange) desiredRange = maxRange;
                }
                if (desiredRange < 0.f) desiredRange = 0.f;
                RawSetFloat(def, 0x44, desiredRange);
                RawSetFloat(def, 0x54, save->impact * impactMul);
                RawSetBool(def, 0x40, tdibOverPenOn ? true : save->overPen);
                RawSetInt(def, 0x28, tdibAutoFireOn ? 1 : save->fireMode);
                // Remote HasRounds allows ShotCount count <= 2*magCapacity before
                // rejecting (security code 0xe). Bound capacity to 2x the base so
                // local magazine state never outruns remote validation.
                int newDefCap = save->magCap;
                if (magMulF > 1.001f && save->magCap > 0) {
                    long long baseCap = (long long) save->magCap;
                    long long v = (long long) magMulInt(save->magCap);
                    long long lim = baseCap * 2;
                    if (v > lim) v = lim;
                    if (v > 9999) v = 9999;
                    if (v < 1) v = 1;
                    newDefCap = (int) v;
                }
                RawSetInt(def, 0x6c, newDefCap);
                RawSetFloat(def, 0x34, tdibHairTriggerOn ? 0.05f : save->triggerPull);
                RawSetFloat(def, 0x38, tdibHairTriggerOn ? 0.02f : save->triggerReset);
            }
            if (tdibAutoFireOn) {
                TdibGunModeSave* ms = nullptr;
                for (auto& s : tdibGunModes) if (s.gun == gun) { ms = &s; break; }
                if (!ms) {
                    TdibGunModeSave s;
                    s.gun = gun;
                    s.mode = RawInt(gun, 0xb8, 0);
                    tdibGunModes.push_back(s);
                    ms = &tdibGunModes.back();
                }
                RawSetInt(gun, 0xb8, 1);
            }
            // NOTE: chambered/ammo refill and nextShotTime pacing are handled by
            // TdibInfAmmoTick() with a per-magazine remote shot budget. Forcing
            // Chambered/nextShotTime here every patch tick let local shots fire
            // past the remote ShotCount/HasRounds limit, so remote clients
            // silently dropped the extra shots (no damage).
        }
    }
    if (!tdibAutoFireOn && !tdibGunModes.empty()) TdibRestoreGunModes();

    if (tdibMagCls) {
        if (magMulF > 1.001f) {
            for (void* mag : FindObjectsOfType(tdibMagCls)) {
                if (!mag || !IsAlive(mag)) continue;
                TdibMagSave* ms = nullptr;
                for (auto& m : tdibMagSaves) if (m.mag == mag) { ms = &m; break; }
                if (!ms) {
                    TdibMagSave m;
                    m.mag = mag;
                    m.capacity = RawInt(mag, 0x28, 0);
                    tdibMagSaves.push_back(m);
                    ms = &tdibMagSaves.back();
                }
                if (ms->capacity <= 0) continue;
                long long baseCap = (long long) ms->capacity;
                long long v = (long long) magMulInt(ms->capacity);
                long long lim = baseCap * 2;
                if (v > lim) v = lim;
                if (v > 9999) v = 9999;
                int newCap = (int) v;
                if (newCap < 1) newCap = 1;
                int prevCap = RawInt(mag, 0x28, ms->capacity);
                if (prevCap != newCap) {
                    int rounds = RawInt(mag, 0x2c, 0);
                    RawSetInt(mag, 0x28, newCap);
                    if (rounds > newCap) RawSetInt(mag, 0x2c, newCap);
                    else if (newCap > prevCap && newCap > rounds) RawSetInt(mag, 0x2c, newCap);
                }
            }
        } else if (!tdibMagSaves.empty()) {
            for (auto& m : tdibMagSaves) {
                if (!m.mag || !IsAlive(m.mag)) continue;
                RawSetInt(m.mag, 0x28, m.capacity);
                if (m.capacity > 0 && RawInt(m.mag, 0x2c, 0) > m.capacity) RawSetInt(m.mag, 0x2c, m.capacity);
            }
            tdibMagSaves.clear();
        }
    }

    bool wantPouch = tdibInfAmmoOn || tdibInfMagsOn;
    if (wantPouch && tdibPouchCls) {
        for (void* pouch : FindObjectsOfType(tdibPouchCls)) {
            if (!pouch || !IsAlive(pouch)) continue;
            TdibPouchSave* ps = nullptr;
            for (auto& s : tdibPouchSaves) if (s.obj == pouch) { ps = &s; break; }
            if (!ps) {
                TdibPouchSave s;
                s.obj = pouch;
                s.infinite = RawBool(pouch, 0x2d, false);
                s.reserve = RawInt(pouch, 0x30, 0);
                tdibPouchSaves.push_back(s);
                ps = &tdibPouchSaves.back();
            }
            RawSetBool(pouch, 0x2d, true);
            if (RawInt(pouch, 0x30, 0) < 99) RawSetInt(pouch, 0x30, 99);
        }
    } else if (!wantPouch && !tdibPouchSaves.empty()) {
        TdibRestorePouches();
    }
}

void Menu::TdibInfAmmoTick() {
    if (!tdibInfAmmoOn || !isTdib) return;
    if (!tdibFirearmCls && !tdibMagCls) return;
    if (realNow >= tdibNextGunScan) {
        tdibNextGunScan = realNow + 0.20f;
        tdibGunCache.clear();
        tdibMagCache.clear();
        if (tdibFirearmCls) {
            for (void* g : FindObjectsOfType(tdibFirearmCls)) {
                if (g && IsAlive(g)) tdibGunCache.push_back(g);
            }
        }
        if (tdibMagCls) {
            for (void* m : FindObjectsOfType(tdibMagCls)) {
                if (m && IsAlive(m)) tdibMagCache.push_back(m);
            }
        }
    }
    // Remote clients accept at most 2*baseMagCapacity+1 shots per magazine
    // before NetworkFirearm.HasRounds fails (ShotCount security code 0xe).
    // Track shotCounter per gun and stop refilling once 2*baseCapacity shots
    // have been fired on the current magazine; a real magazine swap resets it.
    for (auto it = tdibInfAmmoStates.begin(); it != tdibInfAmmoStates.end();) {
        if (!it->gun || !IsAlive(it->gun)) it = tdibInfAmmoStates.erase(it);
        else ++it;
    }
    for (void* gun : tdibGunCache) {
        if (!gun || !IsAlive(gun)) continue;
        TdibInfAmmoState* st = nullptr;
        for (auto& s : tdibInfAmmoStates) if (s.gun == gun) { st = &s; break; }
        int counter = RawInt(gun, 0x10c, 0);
        if (!st) {
            TdibInfAmmoState ns;
            ns.gun = gun;
            ns.lastCounter = counter;
            tdibInfAmmoStates.push_back(ns);
            st = &tdibInfAmmoStates.back();
        }
        void* well = RawPtr(gun, 0x40);
        void* mag = (well && IsAlive(well)) ? RawPtr(well, 0x78) : nullptr;
        if (mag && !IsAlive(mag)) mag = nullptr;
        if (mag != st->mag) {
            // Magazine ejected/inserted: remote OnWellEjected resets ShotCount.
            st->mag = mag;
            st->lastCounter = counter;
            st->cycleShots = 0;
            st->exhausted = false;
        }
        int delta = counter - st->lastCounter;
        if (delta > 0) st->cycleShots += delta;
        st->lastCounter = counter;

        // Resolve the unpatched base magazine capacity for the remote budget.
        int baseCap = 0;
        void* def = RawPtr(gun, 0x20);
        if (def && IsAlive(def)) {
            for (auto& s : tdibDefSaves) {
                if (s.obj == def) { if (s.magCap > 0) baseCap = s.magCap; break; }
            }
        }
        if (baseCap <= 0 && mag) {
            for (auto& m : tdibMagSaves) {
                if (m.mag == mag) { if (m.capacity > 0) baseCap = m.capacity; break; }
            }
            if (baseCap <= 0) baseCap = RawInt(mag, 0x28, 0);
        }
        int budget = baseCap > 0 ? baseCap * 2 : 0;
        if (budget > 0 && st->cycleShots >= budget) {
            if (!st->exhausted) {
                st->exhausted = true;
                Log("TDiB infammo: gun=%p mag=%p reached remote budget %d/%d (baseCap=%d); reload/swap magazine to resume",
                    gun, mag, st->cycleShots, budget, baseCap);
                Notify("Infinite Ammo: reload needed (remote ammo limit)", 2.0f);
            }
            // Stop local firing instead of sending shots remote HasRounds rejects.
            RawSetBool(gun, 0xb1, false); // Chambered
            RawSetBool(gun, 0xb2, false); // BoltLockedBack
            RawSetBool(gun, 0xb3, false); // BoltHeldOpen
            if (mag) RawSetInt(mag, 0x2c, 0);
            continue;
        }
        RawSetBool(gun, 0xb1, true);  // Chambered
        RawSetBool(gun, 0xb2, false); // BoltLockedBack
        RawSetBool(gun, 0xb3, false); // BoltHeldOpen
        if (mag) {
            int cap = RawInt(mag, 0x28, 0);
            if (cap > 0 && RawInt(mag, 0x2c, 0) < cap) RawSetInt(mag, 0x2c, cap);
        }
    }
    for (void* mag : tdibMagCache) {
        if (!mag || !IsAlive(mag)) continue;
        bool magExhausted = false;
        for (auto& s : tdibInfAmmoStates) if (s.mag == mag && s.exhausted) { magExhausted = true; break; }
        if (magExhausted) continue;
        int cap = RawInt(mag, 0x28, 0);
        if (cap > 0 && RawInt(mag, 0x2c, 0) < cap) RawSetInt(mag, 0x2c, cap);
    }
}

void Menu::TdibGunInfo() {
    if (!isTdib) return;
    if (!tdibFirearmCls) tdibFirearmCls = FindClass("Jittles.Weapons", "Firearm");
    if (!tdibMagCls) tdibMagCls = FindClass("Jittles.Weapons", "Magazine");
    if (!tdibPouchCls) tdibPouchCls = FindClass("Jittles.Weapons", "MagazinePouch");
    std::vector<void*> guns;
    if (tdibFirearmCls) {
        for (void* g : FindObjectsOfType(tdibFirearmCls)) if (g && IsAlive(g)) guns.push_back(g);
    }
    int magCount = tdibMagCls ? (int) FindObjectsOfType(tdibMagCls).size() : 0;
    int pouchCount = tdibPouchCls ? (int) FindObjectsOfType(tdibPouchCls).size() : 0;
    if (guns.empty()) {
        char b[200];
        snprintf(b, sizeof(b), "TDiB Gun Info: no Firearm in scene | mags=%d pouches=%d", magCount, pouchCount);
        Notify(b, 3.5f);
        Log("%s", b);
        return;
    }
    void* gun = guns[0];
    void* def = RawPtr(gun, 0x20);
    bool defOk = def && IsAlive(def);
    void* well = RawPtr(gun, 0x40);
    void* mag = (well && IsAlive(well)) ? RawPtr(well, 0x78) : nullptr;
    std::string name = defOk ? ReadStringRaw(RawPtr(def, 0x18)) : "";
    if (name.empty()) name = "?";
    int defMode = defOk ? RawInt(def, 0x28, -1) : -1;
    int curMode = RawInt(gun, 0xb8, -1);
    float rpm = defOk ? RawFloat(def, 0x2c, 0.f) : 0.f;
    float dmg = defOk ? RawFloat(def, 0x3c, 0.f) : 0.f;
    float rng = defOk ? RawFloat(def, 0x44, 0.f) : 0.f;
    float impact = defOk ? RawFloat(def, 0x54, 0.f) : 0.f;
    float tol = defOk ? RawFloat(def, 0x1a0, 1.f) : 1.f;
    int defCap = defOk ? RawInt(def, 0x6c, 0) : 0;
    bool overPen = defOk ? RawBool(def, 0x40, false) : false;
    int cap = (mag && IsAlive(mag)) ? RawInt(mag, 0x28, 0) : 0;
    int rounds = (mag && IsAlive(mag)) ? RawInt(mag, 0x2c, 0) : 0;
    bool chambered = RawBool(gun, 0xb1, false);
    bool boltLocked = RawBool(gun, 0xb2, false);
    bool boltHeld = RawBool(gun, 0xb3, false);
    char b[420];
    snprintf(b, sizeof(b), "TDiB gun '%s': mode=%d cur=%d rpm=%.0f tol=%.2f dmg=%.1f rng=%.0f imp=%.1f defCap=%d mag=%d/%d ch=%d lock=%d held=%d pen=%d | guns=%d mags=%d pouches=%d",
             name.c_str(), defMode, curMode, rpm, tol, dmg, rng, impact, defCap, rounds, cap,
             chambered ? 1 : 0, boltLocked ? 1 : 0, boltHeld ? 1 : 0, overPen ? 1 : 0,
             (int) guns.size(), magCount, pouchCount);
    Notify(b, 5.f);
    Log("%s", b);
    for (int i = 0; i < (int) guns.size() && i < 4; i++) {
        void* g = guns[i];
        if (!g || !IsAlive(g)) continue;
        void* d = RawPtr(g, 0x20);
        void* w = RawPtr(g, 0x40);
        void* m = (w && IsAlive(w)) ? RawPtr(w, 0x78) : nullptr;
        std::string nm = (d && IsAlive(d)) ? ReadStringRaw(RawPtr(d, 0x18)) : "";
        Log("gun[%d] ptr=%p def=%p '%.32s' mode=%d/%d rpm=%.0f dmg=%.1f mag=%d/%d ch=%d lock=%d",
            i, g, d, nm.c_str(),
            d && IsAlive(d) ? RawInt(d, 0x28, -1) : -1, RawInt(g, 0xb8, -1),
            d && IsAlive(d) ? RawFloat(d, 0x2c, 0.f) : 0.f,
            d && IsAlive(d) ? RawFloat(d, 0x3c, 0.f) : 0.f,
            (m && IsAlive(m)) ? RawInt(m, 0x2c, 0) : 0, (m && IsAlive(m)) ? RawInt(m, 0x28, 0) : 0,
            RawBool(g, 0xb1, false) ? 1 : 0, RawBool(g, 0xb2, false) ? 1 : 0);
    }
}

void Menu::TdibRestoreGrenades() {
    for (auto& s : tdibGrenadeSaves) {
        if (!s.obj || !IsAlive(s.obj)) continue;
        RawSetFloat(s.obj, 0x20, s.fuse);
        RawSetFloat(s.obj, 0x24, s.dmg);
        RawSetFloat(s.obj, 0x28, s.inner);
        RawSetFloat(s.obj, 0x2c, s.outer);
        RawSetFloat(s.obj, 0x34, s.push);
    }
    tdibGrenadeSaves.clear();
}

void Menu::TdibPatchGrenades() {
    if (!tdibGrenadeCls) return;
    for (void* g : FindObjectsOfType(tdibGrenadeCls)) {
        if (!g || !IsAlive(g)) continue;
        TdibGrenadeSave* save = nullptr;
        for (auto& s : tdibGrenadeSaves) if (s.obj == g) { save = &s; break; }
        if (!save) {
            TdibGrenadeSave s;
            s.obj = g;
            s.fuse = RawFloat(g, 0x20);
            s.dmg = RawFloat(g, 0x24);
            s.inner = RawFloat(g, 0x28);
            s.outer = RawFloat(g, 0x2c);
            s.push = RawFloat(g, 0x34);
            tdibGrenadeSaves.push_back(s);
            save = &tdibGrenadeSaves.back();
        }
        RawSetFloat(g, 0x20, tdibGrenadeFuseVal);
        RawSetFloat(g, 0x24, save->dmg * tdibGrenadeDmgMul);
        RawSetFloat(g, 0x28, save->inner * tdibGrenadeRadiusMul);
        RawSetFloat(g, 0x2c, save->outer * tdibGrenadeRadiusMul);
        RawSetFloat(g, 0x34, save->push * 1.5f);
    }
}

void Menu::TdibHeal() {
    void* h = TdibLocalHealth();
    if (!h) {
        Notify("TDiB health component not found", 2.f);
        return;
    }
    MethodRef reset = FindMethod(tdibHealthCls, "ResetHealth", {}, false);
    MethodRef revive = FindMethod(tdibHealthCls, "Revive", {}, false);
    if (reset.valid()) CallI<void>(reset, h);
    if (revive.valid()) CallI<void>(revive, h);
    Notify("Health reset / revived", 1.6f);
}

void Menu::TdibTeleportNext() {
    if (!tdibTeleportCls) ScanTdib();
    if (!tdibTeleportCls) {
        Notify("No teleport points found", 1.8f);
        return;
    }
    auto list = FindObjectsOfType(tdibTeleportCls);
    if (list.empty()) {
        Notify("No BestTeleport objects in scene", 1.8f);
        return;
    }
    for (int tries = 0; tries < (int) list.size(); tries++) {
        int i = (tdibTpIdx + tries) % (int) list.size();
        void* tp = list[i];
        if (!tp || !IsAlive(tp)) continue;
        void* loc = GetInstObject(tp, tdibTeleportCls, "teleportLocation");
        if (!loc || !IsAlive(loc)) continue;
        void* tr = GOTransform(loc);
        if (!tr || !IsAlive(tr)) continue;
        Vector3 pos = GetPosition(tr) + Vector3(0.f, 0.15f, 0.f);
        SetPlayerPos(pos);
        ZeroPlayerVelocity();
        hasLastPos = false;
        tdibTpIdx = (i + 1) % (int) list.size();
        char b[96];
        snprintf(b, sizeof(b), "Teleported to point %d/%d", i + 1, (int) list.size());
        Notify(b, 1.8f);
        Haptic(0.4f, 0.05f);
        return;
    }
    Notify("Teleport points have no location", 1.8f);
}

void Menu::TdibArmoryScroll(int dir) {
    if (!tdibArmoryCls) ScanTdib();
    if (!tdibArmoryCls) {
        Notify("Armory menu not found", 1.8f);
        return;
    }
    auto list = FindObjectsOfType(tdibArmoryCls);
    for (void* m : list) {
        if (!m || !IsAlive(m)) continue;
        MethodRef scroll = FindMethod(tdibArmoryCls, "Scroll", {TS::Int()}, false);
        if (scroll.valid()) {
            CallI<void>(scroll, m, dir);
            Notify(dir > 0 ? "Armory: next item" : "Armory: previous item", 1.2f);
            return;
        }
    }
    Notify("Armory Scroll method unavailable", 1.8f);
}

void* Menu::TdibArmoryCatalog() {
    if (tdibArmoryCatalog) return tdibArmoryCatalog;
    if (!tdibCatCls) tdibCatCls = FindClass("Jittles.Online", "ArmoryCatalog");
    if (tdibCatCls) {
        static void* loadedField = nullptr;
        static void* seenCls = nullptr;
        if (seenCls != tdibCatCls) {
            seenCls = tdibCatCls;
            loadedField = FindField(tdibCatCls, "loaded");
        }
        if (loadedField) {
            void* inst = nullptr;
            if (GetStaticFieldRaw(loadedField, &inst, sizeof(inst)) && inst) {
                tdibArmoryCatalog = inst;
                return inst;
            }
        }
    }
    if (!tdibArmoryCls) tdibArmoryCls = FindClass("Jittles.Online", "ArmoryMenu");
    if (tdibArmoryCls) {
        for (void* m : FindObjectsOfType(tdibArmoryCls)) {
            if (!m || !IsAlive(m)) continue;
            void* cat = RawPtr(m, 0x20);
            if (cat) {
                tdibArmoryCatalog = cat;
                return cat;
            }
        }
    }
    return nullptr;
}

void Menu::TdibArmoryClearUses() {
    if (!tdibAllowCls) tdibAllowCls = FindClass("Jittles.Online", "ArmoryAllowance");
    if (!tdibAllowCls) return;
    if (!tdibAllowUsesField) tdibAllowUsesField = FindField(tdibAllowCls, "uses");
    if (!tdibAllowUnconfField) tdibAllowUnconfField = FindField(tdibAllowCls, "unconfirmed");
    void* fields[2] = {tdibAllowUsesField, tdibAllowUnconfField};
    MethodRef* clears[2] = {&tdibAllowUsesClear, &tdibAllowUnconfClear};
    for (int k = 0; k < 2; k++) {
        if (!fields[k]) continue;
        void* container = nullptr;
        if (!GetStaticFieldRaw(fields[k], &container, sizeof(container)) || !container) continue;
        if (!clears[k]->valid()) {
            void* klass = RawPtr(container, 0);
            if (!klass) continue;
            *clears[k] = FindMethod(klass, "Clear", {}, false);
        }
        if (clears[k]->valid()) CallI<void>(*clears[k], container);
    }
}

void Menu::TdibInstantArmoryTick() {
    if (!tdibInstantArmoryOn || !isTdib) return;
    // Install the Requisition hook lazily only while this mod is in use.
    TdibEnsureRequisitionHook();
    // Clear the allowance use counters every frame so the next request never waits.
    TdibArmoryClearUses();
    // Zero the menu's 12s askingUntil gate every frame so requests can be
    // spammed with zero delay.
    for (size_t i = 0; i < tdibArmoryMenus.size();) {
        void* m = tdibArmoryMenus[i];
        if (!m || !IsAlive(m)) {
            tdibArmoryMenus.erase(tdibArmoryMenus.begin() + (std::ptrdiff_t) i);
            continue;
        }
        RawSetFloat(m, 0x188, 0.f);
        i++;
    }
    if (realNow < tdibNextArmoryPatch) return;
    tdibNextArmoryPatch = realNow + 0.15f;
    void* cat = TdibArmoryCatalog();
    if (cat) {
        bool catSaved = false;
        for (auto& s : tdibArmoryCatalogSaves) if (s.obj == cat) { catSaved = true; break; }
        if (!catSaved) {
            TdibArmoryCatalogSave s;
            s.obj = cat;
            s.window = RawFloat(cat, 0x18, 0.f);
            tdibArmoryCatalogSaves.push_back(s);
        }
        RawSetFloat(cat, 0x18, 0.05f);
        void* list = RawPtr(cat, 0x20);
        if (list) {
            void* items = RawPtr(list, 0x10);
            int n = RawInt(list, 0x18, 0);
            if (items && n > 0 && n < 512) {
                void** data = reinterpret_cast<void**>(reinterpret_cast<char*>(items) + 0x20);
                for (int i = 0; i < n; i++) {
                    void* it = data[i];
                    if (!it) continue;
                    bool saved = false;
                    for (auto& s : tdibArmoryItemSaves) if (s.item == it) { saved = true; break; }
                    if (!saved) {
                        TdibArmoryItemSave s;
                        s.item = it;
                        s.perWindow = RawInt(it, 0x30, 1);
                        s.ownWindow = RawFloat(it, 0x34, 0.f);
                        tdibArmoryItemSaves.push_back(s);
                    }
                    RawSetInt(it, 0x30, 9999);
                    RawSetFloat(it, 0x34, 0.05f);
                }
            }
        }
    }
    if (!tdibArmoryCls) tdibArmoryCls = FindClass("Jittles.Online", "ArmoryMenu");
    if (tdibArmoryCls) {
        for (void* m : FindObjectsOfType(tdibArmoryCls)) {
            if (!m || !IsAlive(m)) continue;
            RawSetFloat(m, 0x188, 0.f); // askingUntil (12s wait gate)
            bool known = false;
            for (void* k : tdibArmoryMenus) if (k == m) { known = true; break; }
            if (!known) tdibArmoryMenus.push_back(m);
        }
    }
}

void Menu::TdibRestoreArmory() {
    for (auto& s : tdibArmoryCatalogSaves) {
        if (s.obj) RawSetFloat(s.obj, 0x18, s.window);
    }
    tdibArmoryCatalogSaves.clear();
    for (auto& s : tdibArmoryItemSaves) {
        if (s.item) {
            RawSetInt(s.item, 0x30, s.perWindow);
            RawSetFloat(s.item, 0x34, s.ownWindow);
        }
    }
    tdibArmoryItemSaves.clear();
    tdibArmoryMenus.clear();
    TdibArmoryClearUses();
}

bool Menu::TdibTryInstantIssue(void* m, std::string* outName) {
    if (!isTdib || !m || !IsAlive(m)) return false;
    if (!tdibArmoryCls) tdibArmoryCls = FindClass("Jittles.Online", "ArmoryMenu");
    if (!tdibCatCls) tdibCatCls = FindClass("Jittles.Online", "ArmoryCatalog");
    if (!tdibArmoryCls) return false;
    void* cat = RawPtr(m, 0x20);
    if (!cat) cat = TdibArmoryCatalog();
    if (!cat) return false;
    void* list = RawPtr(cat, 0x20);
    if (!list) return false;
    void* items = RawPtr(list, 0x10);
    int n = RawInt(list, 0x18, 0);
    if (!items || n <= 0 || n >= 512) return false;
    int idx = RawInt(m, 0x160, 0);
    if (idx < 0 || idx >= n) return false;
    void* item = reinterpret_cast<void**>(reinterpret_cast<char*>(items) + 0x20)[idx];
    if (!item) return false;
    // Match Requisition's own selection check: the item's spawn prefab must be alive.
    void* prefab = RawPtr(item, 0x20);
    if (!prefab || !IsAlive(prefab)) return false;
    MethodRef issue = FindMethod(tdibArmoryCls, "Issue", {TS::Wildcard(), TS::Wildcard()}, false);
    if (!issue.valid()) return false;
    RawSetFloat(m, 0x188, 0.f); // askingUntil gate
    TdibArmoryClearUses();
    CallI<void>(issue, m, item, (void*) nullptr);
    std::string nm = ReadStringRaw(RawPtr(item, 0x10));
    if (outName) *outName = nm;
    Log("armory instant issue menu=%p item=%p '%s' idx=%d prefab=%p", m, item, nm.c_str(), idx, prefab);
    return true;
}

void Menu::TdibArmoryIssueInstant() {
    if (!isTdib) return;
    if (!tdibArmoryCls) tdibArmoryCls = FindClass("Jittles.Online", "ArmoryMenu");
    if (tdibArmoryCls) {
        for (void* m : FindObjectsOfType(tdibArmoryCls)) {
            if (!m || !IsAlive(m)) continue;
            std::string nm;
            if (TdibTryInstantIssue(m, &nm)) {
                char b[160];
                snprintf(b, sizeof(b), "Instant armory request: %s", nm.empty() ? "item" : nm.c_str());
                Notify(b, 2.0f);
                return;
            }
        }
    }
    Notify("No Armory board in scene (stand near an Armory)", 2.2f);
}

void Menu::TdibTick(float rd) {
    if (!isTdib) return;
    if (realNow >= nextTdibScan) ScanTdib();
    if (tdibInfAmmoOn) TdibInfAmmoTick();
    if (tdibInstantArmoryOn) TdibInstantArmoryTick();
    if (TdibAnyGunModOn() && realNow >= tdibNextGunPatch) {
        tdibNextGunPatch = realNow + 0.35f;
        TdibPatchWeapons();
    }
    void* p = TdibPlayer();
    if (!p) return;

    if (tdibLongArmsOn && realNow >= tdibNextPatch) {
        tdibNextPatch = realNow + 0.20f;
        TdibApplyLongArms(true);
    }
    if (tdibHighJumpOn && realNow >= tdibNextPatch) {
        tdibNextPatch = realNow + 0.20f;
        TdibApplyHighJump(true);
    }
    if (tdibSpeedLimitVal > 1.001f && realNow >= tdibNextPatch) {
        tdibNextPatch = realNow + 0.50f;
        TdibApplySpeedLimit(tdibSpeedLimitVal);
    }
    if (std::fabs(tdibScaleVal - 1.f) > 0.001f && realNow >= tdibNextPatch) {
        tdibNextPatch = realNow + 0.50f;
        TdibApplyScale(tdibScaleVal, false);
    }
    if ((tdibGodOn || tdibNoBleedOn) && realNow >= tdibNextHealthPatch) {
        tdibNextHealthPatch = realNow + 0.50f;
        void* h = TdibLocalHealth();
        if (h) {
            if (tdibGodOn) {
                RawSetBool(h, 0x30, false);
                RawSetFloat(h, 0x4c, 100.f);
                RawSetFloat(h, 0x50, 0.f);
            }
            if (tdibNoBleedOn) {
                if (!tdibBleedBaseValid) {
                    tdibBleedBase = RawFloat(h, 0x48, 0.f);
                    tdibBleedBaseValid = true;
                }
                RawSetFloat(h, 0x48, 9999.f);
                RawSetFloat(h, 0x4c, 100.f);
                RawSetFloat(h, 0x50, 0.f);
            }
            if (RawBool(h, 0x68, false)) {
                MethodRef revive = FindMethod(tdibHealthCls, "Revive", {}, false);
                if (revive.valid()) CallI<void>(revive, h);
            }
        }
    }
    if (tdibGrenadeOn && realNow >= tdibNextGrenadePatch) {
        tdibNextGrenadePatch = realNow + 0.50f;
        TdibPatchGrenades();
    }
    if (tdibRainbowOn && realNow >= tdibNextColour) {
        tdibNextColour = realNow + 0.12f;
        tdibRainbowPhase += 0.02f;
        TdibApplyColour(HSVToRGB(tdibRainbowPhase, 0.85f, 1.f));
    } else if (!tdibRainbowOn && tdibColorIdx > 0 && tdibColorIdx < 9 && realNow >= tdibNextColour) {
        tdibNextColour = realNow + 1.0f;
        TdibApplyColourPreset(tdibColorIdx);
    }
    (void) rd;
}

void Menu::TdibRestoreAll() {
    if (tdibArmBaseValid) TdibApplyLongArms(false);
    if (tdibJumpBaseValid) TdibApplyHighJump(false);
    if (tdibSpeedLimitBaseValid) {
        void* p = TdibPlayer();
        if (p) SetInstFloat(p, tdibPlayerCls, "velocityLimit", tdibSpeedLimitBase);
        tdibSpeedLimitBaseValid = false;
    }
    if (tdibScaleBaseValid) {
        if (tdibScaleTarget && IsAlive(tdibScaleTarget)) SetLocalScale(tdibScaleTarget, tdibBaseScale);
        tdibScaleBaseValid = false;
        tdibScaleTarget = nullptr;
    }
    if (tdibGodBaseValid) TdibApplyGod(false);
    if (tdibBleedBaseValid) {
        void* h = TdibLocalHealth();
        if (h) RawSetFloat(h, 0x48, tdibBleedBase);
        tdibBleedBaseValid = false;
    }
    TdibRestoreGunPatchesAll();
    TdibRestoreArmory();
    tdibGunCache.clear();
    tdibMagCache.clear();
    tdibNextGunScan = 0.f;
    tdibNextGunPatch = 0.f;
    tdibNextArmoryPatch = 0.f;
    TdibRestoreGrenades();
    TdibRestoreColour();
    tdibLongArmsOn = tdibHighJumpOn = false;
    tdibGodOn = tdibNoBleedOn = false;
    tdibNoRecoilOn = tdibNoSpreadOn = tdibRapidFireOn = tdibInfAmmoOn = false;
    tdibFireRateMult = tdibDamageMult = tdibRangeMult = tdibImpactMult = tdibMagSizeMult = 1.f;
    tdibAutoFireOn = tdibOverPenOn = tdibHairTriggerOn = tdibInfMagsOn = false;
    tdibInstantArmoryOn = false;
    tdibGrenadeOn = false;
    tdibScaleVal = tdibSpeedLimitVal = 1.f;
    tdibColorIdx = 0;
    tdibRainbowOn = false;
    tdibNextPatch = tdibNextHealthPatch = tdibNextGrenadePatch = tdibNextColour = 0.f;
}

void Menu::BuildTdibTab() {
    if (tdibCat < 0) return;
    int c = tdibCat;

    AddMod(c, "tdib_longarms", "Long Arms", ModType::Toggle, [this](bool on) {
        tdibLongArmsOn = on;
        if (on) { tdibNextPatch = 0.f; TdibApplyLongArms(true); Notify("Long Arms ON", 1.4f); }
        else { TdibApplyLongArms(false); Notify("Long Arms OFF", 1.3f); }
    }, nullptr, nullptr, {}, false, nullptr,
        "Sets NewGorillaLocomotion.Player.maxArmLength to 4x and unStickDistance to 3x, restoring the exact baselines when off.");

    AddMod(c, "tdib_highjump", "High Jump", ModType::Toggle, [this](bool on) {
        tdibHighJumpOn = on;
        if (on) { tdibNextPatch = 0.f; TdibApplyHighJump(true); Notify("High Jump ON", 1.4f); }
        else { TdibApplyHighJump(false); Notify("High Jump OFF", 1.3f); }
    }, nullptr, nullptr, {}, false, nullptr,
        "Multiplies maxJumpSpeed and jumpMultiplier by 2.2x on your local Player, restoring baselines when off.");

    AddSlider(c, "tdib_speedlimit", "Speed Limit", 1.f, 64.f, 0.5f, 1.f, [this](float v) {
        TdibApplySpeedLimit(v);
    }, "x", 1,
        "Scales NewGorillaLocomotion.Player.velocityLimit continuously from 1x to 64x from the captured baseline. 1x restores the original limit and reset does too. High values are very fast and may trip Jittles.Security.MovementWatch; keep it low in public lobbies.");

    AddSlider(c, "tdib_scale", "Player Scale", 0.25f, 3.f, 0.05f, 1.f, [this](float v) {
        TdibApplyScale(v, false);
    }, "x", 2,
        "Scales the local ApeHandRig avatar root (falls back to the Player transform) continuously from 0.25x to 3x from the original scale; the camera is not scaled when the rig exists. 1x restores the baseline and reset does too.");

    AddMod(c, "tdib_god", "God Mode (No Death)", ModType::Toggle, [this](bool on) {
        tdibGodOn = on;
        tdibNextHealthPatch = 0.f;
        TdibApplyGod(on);
        Notify(on ? "God Mode ON (client-side)" : "God Mode OFF", 1.6f);
    }, nullptr, nullptr, {}, true, nullptr,
        "Client-side PlayerHealth patch: canDie=false, fast regen, instant revive. DANGEROUS: Jittles.Security/IntegrityReport may flag this; private lobbies only.");

    AddMod(c, "tdib_nobleed", "No Bleed-Out", ModType::Toggle, [this](bool on) {
        tdibNoBleedOn = on;
        tdibNextHealthPatch = 0.f;
        if (!on && tdibBleedBaseValid) {
            void* h = TdibLocalHealth();
            if (h) RawSetFloat(h, 0x48, tdibBleedBase);
            tdibBleedBaseValid = false;
        }
        Notify(on ? "No Bleed-Out ON" : "No Bleed-Out OFF", 1.5f);
    }, nullptr, nullptr, {}, true, nullptr,
        "Raises bleedOutSeconds and regen so you do not bleed out. Client-side only; anti-cheat risk in public lobbies.");

    AddMod(c, "tdib_heal", "Heal / Revive", ModType::Action, nullptr, [this]() { TdibHeal(); },
        nullptr, {}, false, nullptr, "Calls PlayerHealth.ResetHealth() and Revive() on your local health component.");

    AddMod(c, "tdib_norecoil", "No Recoil", ModType::Toggle, [this](bool on) {
        tdibNoRecoilOn = on;
        tdibNextPatch = 0.f;
        tdibNextGunScan = 0.f;
        TdibRefreshGunPatches();
        Notify(on ? "No Recoil ON" : "No Recoil OFF", 1.3f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Zeroes WeaponDefinition recoil kick/climb/side/strength on every firearm, restoring originals when disabled.");

    AddMod(c, "tdib_nospread", "No Spread", ModType::Toggle, [this](bool on) {
        tdibNoSpreadOn = on;
        tdibNextPatch = 0.f;
        tdibNextGunScan = 0.f;
        TdibRefreshGunPatches();
        Notify(on ? "No Spread ON" : "No Spread OFF", 1.3f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Sets WeaponDefinition spreadOneHanded and spreadTwoHanded to 0 on every firearm, restoring originals when disabled.");

    AddMod(c, "tdib_rapidfire", "Rapid Fire", ModType::Toggle, [this](bool on) {
        tdibRapidFireOn = on;
        tdibNextPatch = 0.f;
        tdibNextGunScan = 0.f;
        TdibRefreshGunPatches();
        Notify(on ? "Rapid Fire ON" : "Rapid Fire OFF", 1.3f);
    }, nullptr, nullptr, {}, true, nullptr,
        "Raises WeaponDefinition.roundsPerMinute toward 1200, clamped to baseRpm x max(1, networkRateTolerance x 0.98); networkRateTolerance is never modified. Keeps NetworkFirearm.ShotOk rate validation accepting your shots instead of dropping them. Restores originals when disabled.");

    AddMod(c, "tdib_infammo", "Infinite Ammo", ModType::Toggle, [this](bool on) {
        tdibInfAmmoOn = on;
        tdibInfAmmoStates.clear();
        tdibNextPatch = 0.f;
        tdibNextGunScan = 0.f;
        if (on) { TdibPatchWeapons(); TdibInfAmmoTick(); Notify("Infinite Ammo ON", 1.4f); }
        else { TdibRefreshGunPatches(); Notify("Infinite Ammo OFF", 1.3f); }
    }, nullptr, nullptr, {}, true, nullptr,
        "Refills every Firearm chamber and Magazine to capacity, clears bolt-lock and sets MagazinePouch.infinite with reserve>=99. Remote NetworkFirearm.HasRounds only accepts about 2x the base magazine capacity per magazine (ShotCount/HasRounds, security code 14), so ammo is refilled only up to 2x base capacity shots per magazine; after that the gun stops firing until you swap/reload the magazine, then refills resume. nextShotTime is no longer reset. DANGEROUS: inconsistent ammo state is networked, private lobbies only.");

    AddSlider(c, "tdib_firerate", "Fire Rate", 1.f, 20.f, 0.5f, 1.f, [this](float v) {
        tdibFireRateMult = v;
        TdibRefreshGunPatches();
    }, "x", 1,
        "Multiplies WeaponDefinition.roundsPerMinute continuously from 1x to 20x (stacks with Rapid Fire), clamped to baseRpm x max(1, networkRateTolerance x 0.98) so NetworkFirearm.ShotOk keeps accepting shots. If a weapon's networkRateTolerance is 1.0 this stays near base fire rate. 1x restores original rpm and reset clears it. DANGEROUS: private lobbies only.");

    AddSlider(c, "tdib_damage", "Damage", 1.f, 100.f, 1.f, 1.f, [this](float v) {
        tdibDamageMult = v;
        TdibRefreshGunPatches();
    }, "x", 0,
        "Multiplies WeaponDefinition.damage continuously from 1x to 100x (head/torso multipliers still apply). Local hits use the patched definition; if a remote client validates damage using its own unpatched definition, the bonus may not replicate. 1x restores original damage and reset clears it. DANGEROUS: anti-cheat risk, private lobbies only.");

    AddSlider(c, "tdib_range", "Range", 1.f, 100.f, 1.f, 1.f, [this](float v) {
        tdibRangeMult = v;
        TdibRefreshGunPatches();
    }, "x", 0,
        "Multiplies WeaponDefinition.range (max hitscan distance) continuously from 1x to 100x, capped at baseRange + 19.5m so hits stay inside NetworkFirearm.ShotOk's remote range check (baseRange + 20m). 1x restores original range and reset clears it.");

    AddSlider(c, "tdib_impact", "Knockback / Impact", 1.f, 50.f, 0.5f, 1.f, [this](float v) {
        tdibImpactMult = v;
        TdibRefreshGunPatches();
    }, "x", 1,
        "Multiplies WeaponDefinition.impactForce continuously from 1x to 50x (how hard shots shove players and physics props). High values can launch ragdolls very far; 1x restores original impact and reset clears it.");

    AddSlider(c, "tdib_magsize", "Magazine Size", 1.f, 25.f, 0.5f, 1.f, [this](float v) {
        tdibMagSizeMult = v;
        TdibRefreshGunPatches();
    }, "x", 1,
        "Multiplies WeaponDefinition.magazineCapacity and every live Magazine.capacity continuously from 1x to 25x, capped at 2x the base capacity (refills magazines on increase, clamps rounds on decrease). 1x restores base capacity and reset clears it. Remote NetworkFirearm HasRounds/ShotCount validation rejects after about 2x base capacity shots, so larger capacities are clamped.");

    AddMod(c, "tdib_hairtrigger", "Hair Trigger", ModType::Toggle, [this](bool on) {
        tdibHairTriggerOn = on;
        tdibNextPatch = 0.f;
        tdibNextGunScan = 0.f;
        TdibRefreshGunPatches();
        Notify(on ? "Hair Trigger ON" : "Hair Trigger OFF", 1.3f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Sets WeaponDefinition triggerPullThreshold to 0.05 and triggerResetThreshold to 0.02 on every firearm so shots fire with a light trigger pull and reset almost instantly. Restores originals when off.");

    AddMod(c, "tdib_autofire", "Force Full Auto", ModType::Toggle, [this](bool on) {
        tdibAutoFireOn = on;
        tdibNextPatch = 0.f;
        tdibNextGunScan = 0.f;
        TdibRefreshGunPatches();
        Notify(on ? "Force Full Auto ON" : "Force Full Auto OFF", 1.3f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Forces every Firearm to full-auto: writes WeaponDefinition.fireMode=FullAuto and Firearm.CurrentMode=FullAuto (0xb8), saving and restoring each gun's original mode when off.");

    AddMod(c, "tdib_overpen", "Over-Penetration", ModType::Toggle, [this](bool on) {
        tdibOverPenOn = on;
        tdibNextPatch = 0.f;
        tdibNextGunScan = 0.f;
        TdibRefreshGunPatches();
        Notify(on ? "Over-Penetration ON" : "Over-Penetration OFF", 1.3f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Sets WeaponDefinition.overPenetratesBodies so bullets pierce bodies instead of stopping on the first hit. Restores each weapon's original setting when off.");

    AddMod(c, "tdib_infmags", "Infinite Reserve Mags", ModType::Toggle, [this](bool on) {
        tdibInfMagsOn = on;
        tdibNextPatch = 0.f;
        tdibNextGunScan = 0.f;
        TdibRefreshGunPatches();
        Notify(on ? "Infinite Reserve Mags ON" : "Infinite Reserve Mags OFF", 1.3f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Sets MagazinePouch.infinite=true and reserveMagazines>=99 on every magazine pouch, so pouches never run out of refill magazines. Saves and restores the original pouch flags/counts when off.");

    AddMod(c, "tdib_instantarmory", "Instant Armory Requests", ModType::Toggle, [this](bool on) {
        tdibInstantArmoryOn = on;
        tdibNextArmoryPatch = 0.f;
        if (on) {
            TdibArmoryClearUses();
            TdibInstantArmoryTick();
            Notify("Instant Armory ON (no request cooldown)", 1.8f);
        } else {
            TdibRestoreArmory();
            Notify("Instant Armory OFF", 1.3f);
        }
    }, nullptr, nullptr, {}, true, nullptr,
        "Removes the Armory request cooldown with a Dobby hook on ArmoryMenu.Requisition: while on, every request clears ArmoryAllowance uses/unconfirmed and the 12s ArmoryMenu.askingUntil gate, validates the selected catalog item, and directly calls ArmoryMenu.Issue so requests fire back-to-back with no waiting. Also patches ArmoryItem.perWindow=9999, ownWindowSeconds/windowSeconds=0.05s and zeroes askingUntil as a fallback. Restores catalog values when off; the hook passes through to vanilla Requisition when off. DANGEROUS: bypasses server-authoritative allowance/ticket timing; anti-cheat risk, private lobbies only.");

    AddMod(c, "tdib_armoryissue", "Armory: Instant Request", ModType::Action, nullptr, [this]() { TdibArmoryIssueInstant(); },
        nullptr, {}, true, nullptr,
        "Directly calls ArmoryMenu.Issue on the currently selected armory item (same validated selection path as the Instant Armory Requisition hook), skipping ArmoryAllowance, ArmoryServer.Take and the 12s waiting gate so the item spawns immediately (magazines go to your hand, items spawn via ArmoryNetwork.RequestSpawn with a null ticket). Stand in front of an Armory board to pick the item. DANGEROUS: bypasses server-authoritative issue and ticket validation; works best solo or as host in private lobbies.");

    AddMod(c, "tdib_grenadepatch", "Grenade Tuning", ModType::Toggle, [this](bool on) {
        tdibGrenadeOn = on;
        tdibNextGrenadePatch = 0.f;
        if (on) { TdibPatchGrenades(); Notify("Grenade tuning ON", 1.4f); }
        else { TdibRestoreGrenades(); Notify("Grenade tuning OFF", 1.3f); }
    }, nullptr, nullptr, {}, true, nullptr,
        "Applies the Fuse / Damage / Radius sliders to every Grenade and restores originals when off. Networked damage is server-validated.");

    AddSlider(c, "tdib_grenadefuse", "Grenade Fuse", 0.2f, 8.f, 0.1f, 2.5f, [this](float v) {
        tdibGrenadeFuseVal = v;
        if (tdibGrenadeOn) tdibNextGrenadePatch = 0.f;
    }, "s", 1, "Grenade fuseSeconds applied while Grenade Tuning is on.");
    AddSlider(c, "tdib_grenadedmg", "Grenade Damage x", 0.5f, 10.f, 0.5f, 2.f, [this](float v) {
        tdibGrenadeDmgMul = v;
        if (tdibGrenadeOn) tdibNextGrenadePatch = 0.f;
    }, "x", 1, "Multiplier for Grenade.maxDamage while Grenade Tuning is on.");
    AddSlider(c, "tdib_grenaderadius", "Grenade Radius x", 0.5f, 6.f, 0.25f, 1.5f, [this](float v) {
        tdibGrenadeRadiusMul = v;
        if (tdibGrenadeOn) tdibNextGrenadePatch = 0.f;
    }, "x", 2, "Multiplier for Grenade inner/outer radius while Grenade Tuning is on.");

    AddMod(c, "tdib_colour", "Player Colour", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        TdibApplyColourPreset(idx);
    }, {"White", "Red", "Green", "Blue", "Yellow", "Magenta", "Cyan", "Orange", "Purple", "Rainbow", "Off"},
        false, nullptr, "Calls PhotonVRManager.SetColour and tints your local PhotonVRPlayer ColourObjects. Rainbow animates the colour.");

    AddMod(c, "tdib_handplatforms", "Platforms (Hands)", ModType::Toggle, [this](bool on) {
        coolPlatTdibOn = on;
        CoolPlatformsSetEnabled(3, on);
        Notify(on ? "Hand platforms ON (hold grip)" : "Hand platforms OFF", 1.6f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Hold left or right grip to spawn a solid neon platform under that hand. Shared cool-platform style with World > Platform Color.");

    AddMod(c, "tdib_tpnext", "Teleport: Next Point", ModType::Action, nullptr, [this]() { TdibTeleportNext(); },
        nullptr, {}, false, nullptr, "Cycles through BestTeleport objects and teleports your player to their teleportLocation.");

    AddMod(c, "tdib_armoryprev", "Armory: Previous", ModType::Action, nullptr, [this]() { TdibArmoryScroll(-1); },
        nullptr, {}, false, nullptr, "Calls ArmoryMenu.Scroll(-1) on the nearest armory board.");
    AddMod(c, "tdib_armorynext", "Armory: Next", ModType::Action, nullptr, [this]() { TdibArmoryScroll(1); },
        nullptr, {}, false, nullptr, "Calls ArmoryMenu.Scroll(1) on the nearest armory board.");
    AddMod(c, "tdib_requisition", "Armory: Requisition", ModType::Action, nullptr, [this]() {
        if (!tdibArmoryCls) ScanTdib();
        for (void* m : FindObjectsOfType(tdibArmoryCls)) {
            if (!m || !IsAlive(m)) continue;
            MethodRef req = FindMethod(tdibArmoryCls, "Requisition", {}, false);
            if (req.valid()) { CallI<void>(req, m); Notify("Armory requisition requested", 1.5f); return; }
        }
        Notify("Armory Requisition unavailable", 1.8f);
    }, nullptr, {}, true, nullptr,
        "Calls ArmoryMenu.Requisition() for the current item. While Instant Armory Requests is ON, the Requisition hook intercepts this call and issues the selected item immediately with no cooldown or allowance wait. DANGEROUS: server-authoritative item issue; anti-cheat risk.");
}

} // namespace UM

#include "UniversalMenu.hpp"
#include <cstdio>

namespace UM {

// ---------------------------------------------------------------------------
// Dumb Fun Sandbox ("Game of the year", com.UniversalProductions.Gameoftheyear)
// Unity 6000.1 IL2CPP. Its Assembly-CSharp field names are obfuscated, but the
// GorillaLocomotion.Player layout matches the classic Gorilla Tag player:
//   0x20 headCollider, 0x28 bodyCollider, 0x30/0x38 hand followers,
//   0x40/0x48 hand transforms, 0x78 Rigidbody,
//   0x84 maxArmLength, 0x88 unStickDistance, 0x8c velocityLimit,
//   0x90 maxJumpSpeed, 0x94 jumpMultiplier, 0x9c defaultSlideFactor.
// ---------------------------------------------------------------------------

static bool DRawOk(void* inst, size_t off, size_t n) {
    if (!inst || off > 0x20000 || !IsPlausibleObject(inst)) return false;
    return IsReadableAddress(reinterpret_cast<char*>(inst) + off, n);
}
static void* DRawPtr(void* inst, size_t off) {
    if (!DRawOk(inst, off, sizeof(void*))) return nullptr;
    return *reinterpret_cast<void**>(reinterpret_cast<char*>(inst) + off);
}
static float DRawFloat(void* inst, size_t off, float def = 0.f) {
    if (!DRawOk(inst, off, sizeof(float))) return def;
    return *reinterpret_cast<float*>(reinterpret_cast<char*>(inst) + off);
}
static void DRawSetFloat(void* inst, size_t off, float v) {
    if (DRawOk(inst, off, sizeof(float))) *reinterpret_cast<float*>(reinterpret_cast<char*>(inst) + off) = v;
}
static int DRawInt(void* inst, size_t off, int def = 0) {
    if (!DRawOk(inst, off, sizeof(int))) return def;
    return *reinterpret_cast<int*>(reinterpret_cast<char*>(inst) + off);
}
static void DRawSetInt(void* inst, size_t off, int v) {
    if (DRawOk(inst, off, sizeof(int))) *reinterpret_cast<int*>(reinterpret_cast<char*>(inst) + off) = v;
}
static unsigned char DRawByte(void* inst, size_t off, unsigned char def = 0) {
    if (!DRawOk(inst, off, sizeof(unsigned char))) return def;
    return *reinterpret_cast<unsigned char*>(reinterpret_cast<char*>(inst) + off);
}
static void DRawSetByte(void* inst, size_t off, unsigned char v) {
    if (DRawOk(inst, off, sizeof(unsigned char))) *reinterpret_cast<unsigned char*>(reinterpret_cast<char*>(inst) + off) = v;
}

void* Menu::DumbPlayer() {
    if (!isDumb) return nullptr;
    if (!dumbPlayerCls) dumbPlayerCls = FindClass("GorillaLocomotion", "Player");
    if (!dumbPlayerCls) return nullptr;
    if (dumbPlayerInst && IsAlive(dumbPlayerInst)) return dumbPlayerInst;
    dumbPlayerInst = nullptr;
    void* f = FindField(dumbPlayerCls, "CCANNLFBGMK");
    if (f) {
        void* inst = nullptr;
        if (GetStaticFieldRaw(f, &inst, sizeof(inst)) && inst && IsAlive(inst)) {
            dumbPlayerInst = inst;
            return inst;
        }
    }
    for (void* o : FindObjectsOfType(dumbPlayerCls)) {
        if (o && IsAlive(o)) {
            dumbPlayerInst = o;
            return o;
        }
    }
    return nullptr;
}

void* Menu::DumbStats() {
    if (!isDumb) return nullptr;
    if (!dumbStatsCls) dumbStatsCls = FindClass("", "PlayerStats");
    if (!dumbStatsCls) return nullptr;
    if (dumbStatsInst && IsAlive(dumbStatsInst)) return dumbStatsInst;
    dumbStatsInst = nullptr;
    void* f = FindField(dumbStatsCls, "<LPKACEKKJKE>k__BackingField");
    if (f) {
        void* inst = nullptr;
        if (GetStaticFieldRaw(f, &inst, sizeof(inst)) && inst && IsAlive(inst)) {
            dumbStatsInst = inst;
            return inst;
        }
    }
    for (void* o : FindObjectsOfType(dumbStatsCls)) {
        if (o && IsAlive(o)) {
            dumbStatsInst = o;
            return o;
        }
    }
    return nullptr;
}

void Menu::ScanDumb() {
    if (!isDumb) return;
    nextDumbScan = realNow + 1.2f;
    if (!dumbPlayerCls) dumbPlayerCls = FindClass("GorillaLocomotion", "Player");
    if (!dumbNpcCls) dumbNpcCls = FindClass("", "GorillaNPC");
    if (!dumbAvatarCls) dumbAvatarCls = FindClass("", "NetAvatar");
    if (!dumbStatsCls) dumbStatsCls = FindClass("", "PlayerStats");
    if (!dumbCheatCls) dumbCheatCls = FindClass("", "CheatMenu");
    dumbPlayerInst = DumbPlayer();
    dumbStatsInst = DumbStats();
    int mask = (dumbPlayerCls ? 1 : 0) | (dumbNpcCls ? 2 : 0) | (dumbAvatarCls ? 4 : 0) |
               (dumbStatsCls ? 8 : 0) | (dumbCheatCls ? 16 : 0) |
               (dumbPlayerInst ? 32 : 0) | (dumbStatsInst ? 64 : 0);
    static int lastMask = -1;
    if (mask != lastMask) {
        lastMask = mask;
        Log("dumb scan: Player=%p NPC=%p NetAvatar=%p Stats=%p Cheat=%p player=%p stats=%p",
            dumbPlayerCls, dumbNpcCls, dumbAvatarCls, dumbStatsCls, dumbCheatCls,
            dumbPlayerInst, dumbStatsInst);
    }
}

void Menu::DumbApplyLongArms(bool on) {
    void* p = DumbPlayer();
    if (!p) return;
    if (!dumbArmBaseValid) {
        dumbArmBaseMax = DRawFloat(p, 0x84, 1.5f);
        dumbArmBaseUnstick = DRawFloat(p, 0x88, 1.f);
        dumbArmBaseValid = true;
    }
    if (on) {
        DRawSetFloat(p, 0x84, dumbArmBaseMax * 4.f);
        DRawSetFloat(p, 0x88, dumbArmBaseUnstick * 3.f);
    } else {
        DRawSetFloat(p, 0x84, dumbArmBaseMax);
        DRawSetFloat(p, 0x88, dumbArmBaseUnstick);
        dumbArmBaseValid = false;
    }
}

void Menu::DumbApplyHighJump(bool on) {
    void* p = DumbPlayer();
    if (!p) return;
    if (!dumbJumpBaseValid) {
        dumbJumpBaseMax = DRawFloat(p, 0x90, 8.f);
        dumbJumpBaseMul = DRawFloat(p, 0x94, 1.1f);
        dumbJumpBaseValid = true;
    }
    if (on) {
        DRawSetFloat(p, 0x90, dumbJumpBaseMax * 2.2f);
        DRawSetFloat(p, 0x94, dumbJumpBaseMul * 2.2f);
    } else {
        DRawSetFloat(p, 0x90, dumbJumpBaseMax);
        DRawSetFloat(p, 0x94, dumbJumpBaseMul);
        dumbJumpBaseValid = false;
    }
}

void Menu::DumbApplySpeedLimit(float mult) {
    void* p = DumbPlayer();
    if (!p) return;
    if (!dumbSpeedLimitBaseValid) {
        dumbSpeedLimitBase = DRawFloat(p, 0x8c, 0.4f);
        if (!(dumbSpeedLimitBase > 0.001f) || !std::isfinite(dumbSpeedLimitBase)) dumbSpeedLimitBase = 0.4f;
        dumbSpeedLimitBaseValid = true;
    }
    if (!std::isfinite(mult) || mult < 1.f) mult = 1.f;
    if (mult > 64.f) mult = 64.f;
    DRawSetFloat(p, 0x8c, dumbSpeedLimitBase * mult);
    dumbSpeedLimitVal = mult;
}

void Menu::DumbApplySlide(bool on) {
    void* p = DumbPlayer();
    if (!p) return;
    if (!dumbSlideBaseValid) {
        dumbSlideBase = DRawFloat(p, 0x9c, 0.03f);
        dumbSlideBaseValid = true;
    }
    DRawSetFloat(p, 0x9c, dumbSlideBase * (on ? 5.f : 1.f));
    dumbSlideyOn = on;
}

void* Menu::FindPlayermodel(void* cam) {
    if (!cam || !IsAlive(cam)) return nullptr;
    void* camGo = CompGameObject(cam);
    void* mainCamT = camGo ? GOTransform(camGo) : nullptr;
    if (!mainCamT) mainCamT = cam;
    for (int i = 0; i < ChildCount(mainCamT); i++) {
        void* ch = GetChild(mainCamT, i);
        if (!ch || !IsAlive(ch)) continue;
        std::string nm = NameOf(CompGameObject(ch));
        if (nm.find("Playermodel") != std::string::npos || nm.find("Player Model") != std::string::npos)
            return ch;
    }
    // Fall back to any descendant with a matching name.
    for (int i = 0; i < ChildCount(mainCamT); i++) {
        void* ch = GetChild(mainCamT, i);
        if (!ch) continue;
        for (int j = 0; j < ChildCount(ch); j++) {
            void* ch2 = GetChild(ch, j);
            if (!ch2 || !IsAlive(ch2)) continue;
            std::string nm = NameOf(CompGameObject(ch2));
            if (nm.find("Playermodel") != std::string::npos || nm.find("Player Model") != std::string::npos)
                return ch2;
        }
    }
    return nullptr;
}

void Menu::DumbApplyScale(float mult, bool announce) {
    void* target = FindPlayermodel(camT);
    if (!target || !IsAlive(target)) {
        void* p = DumbPlayer();
        target = p ? CompTransform(p) : nullptr;
    }
    if (!target || !IsAlive(target)) return;
    if (!dumbScaleBaseValid || dumbScaleTarget != target) {
        dumbBaseScale = GetLocalScale(target);
        if (!(dumbBaseScale.x > 0.0001f) || !(dumbBaseScale.y > 0.0001f) || !(dumbBaseScale.z > 0.0001f))
            dumbBaseScale = Vector3(1.f, 1.f, 1.f);
        dumbScaleBaseValid = true;
        dumbScaleTarget = target;
    }
    if (!std::isfinite(mult) || mult < 0.25f) mult = 0.25f;
    if (mult > 4.f) mult = 4.f;
    SetLocalScale(target, Vector3(dumbBaseScale.x * mult, dumbBaseScale.y * mult, dumbBaseScale.z * mult));
    dumbScaleVal = mult;
    if (announce) {
        char b[64];
        snprintf(b, sizeof(b), "Player scale %.2fx", mult);
        Notify(b, 1.5f);
    }
}

void Menu::DumbRespawn() {
    void* st = DumbStats();
    if (!st) {
        Notify("PlayerStats not found", 2.f);
        return;
    }
    static MethodRef respawn;
    static void* seenCls = nullptr;
    if (seenCls != dumbStatsCls) {
        seenCls = dumbStatsCls;
        respawn = FindMethod(dumbStatsCls, "Respawn", {}, false);
    }
    if (respawn.valid()) {
        CallI<void>(respawn, st);
        Notify("Respawn requested", 1.6f);
    } else {
        Notify("Respawn method unavailable", 2.f);
    }
}

void Menu::DumbTeleportNearestNpc() {
    if (!dumbNpcCls) ScanDumb();
    if (!dumbNpcCls) {
        Notify("GorillaNPC class not found", 2.f);
        return;
    }
    Vector3 camPos = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
    void* best = nullptr;
    float bestD = 1e30f;
    for (void* npc : FindObjectsOfType(dumbNpcCls)) {
        if (!npc || !IsAlive(npc)) continue;
        void* go = CompGameObject(npc);
        if (!go) continue;
        std::string nm = NameOf(go);
        if (nm.find("Player Body") != std::string::npos) continue;
        void* tr = GOTransform(go);
        if (!tr || !IsAlive(tr)) continue;
        float d = Distance(GetPosition(tr), camPos);
        if (d < bestD) { bestD = d; best = tr; }
    }
    if (!best) {
        Notify("No NPCs found", 1.8f);
        return;
    }
    Vector3 npcPos = GetPosition(best);
    Vector3 dir = camPos - npcPos;
    dir.y = 0.f;
    if (Length(dir) < 0.01f) dir = Vector3(0, 0, 1);
    dir = Normalized(dir);
    SetPlayerPos(npcPos + dir * 1.2f + Vector3(0.f, 0.2f, 0.f));
    ZeroPlayerVelocity();
    hasLastPos = false;
    char b[80];
    snprintf(b, sizeof(b), "Teleported to nearest NPC (%.1fm)", bestD);
    Notify(b, 1.8f);
    Haptic(0.4f, 0.05f);
}

void Menu::DumbGunScan(bool refresh) {
    if (!isDumb) return;
    if (!dumbGunCls) dumbGunCls = FindClass("", "Gun");
    if (!dumbGunCls) return;
    (void) refresh;
    for (int i = 0; i < DUMB_GUN_SLOTS; i++) {
        if (dumbGunPtr[i] && !IsAlive(dumbGunPtr[i])) dumbGunPtr[i] = nullptr;
    }
    std::vector<void*> guns = FindObjectsOfType(dumbGunCls);
    for (void* g : guns) {
        if (!g || !IsAlive(g)) continue;
        bool seen = false;
        for (int i = 0; i < DUMB_GUN_SLOTS; i++) {
            if (dumbGunPtr[i] == g) { seen = true; break; }
        }
        if (seen) continue;
        int slot = -1;
        for (int i = 0; i < DUMB_GUN_SLOTS; i++) {
            if (!dumbGunPtr[i]) { slot = i; break; }
        }
        if (slot < 0) break;
        // Capture the exact pre-mod baselines for this instance.
        float c4 = DRawFloat(g, 0xc4, 10.f);
        if (!std::isfinite(c4) || c4 < 0.01f || c4 > 100000.f) c4 = 10.f;
        float dmg = DRawFloat(g, 0x4c, 25.f);
        if (!std::isfinite(dmg) || dmg <= 0.f || dmg > 1e7f) dmg = 25.f;
        float range = DRawFloat(g, 0x50, 100.f);
        if (!std::isfinite(range) || range <= 0.f || range > 1e7f) range = 100.f;
        float knock = DRawFloat(g, 0x54, 4.f);
        if (!std::isfinite(knock) || knock < 0.f || knock > 1e7f) knock = 4.f;
        dumbGunPtr[slot] = g;
        dumbGunBaseC4[slot] = c4;
        dumbGunBaseDmg[slot] = dmg;
        dumbGunBaseRange[slot] = range;
        dumbGunBaseKnock[slot] = knock;
        dumbGunBaseAuto[slot] = DRawByte(g, 0xc0, 0);
        Log("dumb gun bound: %p base fireRate=%.2f dmg=%.2f range=%.1f knock=%.2f auto=%d",
            g, c4, dmg, range, knock, (int) dumbGunBaseAuto[slot]);
    }
}

void Menu::DumbGunApply() {
    auto multOf = [](float m) { return (std::isfinite(m) && m > 0.0001f) ? m : 1.f; };
    float fm = multOf(dumbFireRateMult);
    float dm = multOf(dumbDamageMult);
    float rm = multOf(dumbRangeMult);
    float km = multOf(dumbKnockMult);
    for (int i = 0; i < DUMB_GUN_SLOTS; i++) {
        void* g = dumbGunPtr[i];
        if (!g || !IsAlive(g)) continue;
        DRawSetFloat(g, 0xc4, dumbGunBaseC4[i] * fm);
        DRawSetFloat(g, 0x4c, dumbGunBaseDmg[i] * dm);
        DRawSetFloat(g, 0x50, dumbGunBaseRange[i] * rm);
        DRawSetFloat(g, 0x54, dumbGunBaseKnock[i] * km);
        DRawSetByte(g, 0xc0, dumbAutoFireOn ? 1 : dumbGunBaseAuto[i]);
    }
}

void Menu::DumbGunRestore() {
    for (int i = 0; i < DUMB_GUN_SLOTS; i++) {
        void* g = dumbGunPtr[i];
        if (g && IsAlive(g)) {
            DRawSetFloat(g, 0xc4, dumbGunBaseC4[i]);
            DRawSetFloat(g, 0x4c, dumbGunBaseDmg[i]);
            DRawSetFloat(g, 0x50, dumbGunBaseRange[i]);
            DRawSetFloat(g, 0x54, dumbGunBaseKnock[i]);
            DRawSetByte(g, 0xc0, dumbGunBaseAuto[i]);
        }
        dumbGunPtr[i] = nullptr;
    }
}

void Menu::DumbGunResetState() {
    dumbFireRateMult = dumbDamageMult = dumbRangeMult = dumbKnockMult = 1.f;
    dumbInfAmmoOn = dumbAutoFireOn = false;
    nextDumbGunScan = 0.f;
}

void Menu::DumbGunTick(float rd) {
    if (!isDumb) return;
    (void) rd;
    bool anyField = dumbFireRateMult > 1.001f || dumbDamageMult > 1.001f || dumbRangeMult > 1.001f ||
                    dumbKnockMult > 1.001f || dumbAutoFireOn;
    if (!anyField && !dumbInfAmmoOn) return;
    if (realNow >= nextDumbGunScan) {
        nextDumbGunScan = realNow + 0.25f;
        DumbGunScan(true);
    }
    if (anyField) DumbGunApply();
    if (dumbInfAmmoOn) {
        for (int i = 0; i < DUMB_GUN_SLOTS; i++) {
            void* g = dumbGunPtr[i];
            if (!g || !IsAlive(g)) continue;
            void* mag = DRawPtr(g, 0x150);
            if (!mag || !IsAlive(mag)) continue;
            int cap = DRawInt(mag, 0x24, 0);
            if (cap < 1 || cap > 9999) cap = 30;
            int cur = DRawInt(mag, 0x20, 0);
            if (cur < cap) DRawSetInt(mag, 0x20, cap);
        }
    }
}

void Menu::DumbGunInfo() {
    if (!dumbGunCls) dumbGunCls = FindClass("", "Gun");
    if (!dumbGunCls) {
        Notify("Gun class not found", 2.f);
        return;
    }
    DumbGunScan(true);
    void* g = nullptr;
    for (int i = 0; i < DUMB_GUN_SLOTS; i++) {
        if (dumbGunPtr[i] && IsAlive(dumbGunPtr[i])) { g = dumbGunPtr[i]; break; }
    }
    if (!g) {
        Notify("No active Gun in world (hold a gun first)", 2.4f);
        return;
    }
    void* mag = DRawPtr(g, 0x150);
    int ammo = (mag && IsAlive(mag)) ? DRawInt(mag, 0x20, 0) : -1;
    int cap = (mag && IsAlive(mag)) ? DRawInt(mag, 0x24, 0) : -1;
    char b[200];
    snprintf(b, sizeof(b), "Gun: rate=%.1f dmg=%.1f range=%.0f knock=%.1f auto=%d | mag=%d/%d",
             DRawFloat(g, 0xc4, 0.f), DRawFloat(g, 0x4c, 0.f), DRawFloat(g, 0x50, 0.f),
             DRawFloat(g, 0x54, 0.f), (int) DRawByte(g, 0xc0, 0), ammo, cap);
    Notify(b, 4.f);
    Log("%s", b);
}

void Menu::DumbTick(float rd) {
    if (!isDumb) return;
    if (realNow >= nextDumbScan) ScanDumb();
    DumbGunTick(rd);
    void* p = DumbPlayer();
    if (!p) return;
    if (dumbLongArmsOn && realNow >= tdibNextPatch) {
        tdibNextPatch = realNow + 0.20f;
        DumbApplyLongArms(true);
    }
    if (dumbHighJumpOn && realNow >= tdibNextPatch) {
        tdibNextPatch = realNow + 0.20f;
        DumbApplyHighJump(true);
    }
    if (dumbSpeedLimitVal > 1.001f && realNow >= tdibNextPatch) {
        tdibNextPatch = realNow + 0.50f;
        DumbApplySpeedLimit(dumbSpeedLimitVal);
    }
    if (std::fabs(dumbScaleVal - 1.f) > 0.001f && realNow >= tdibNextPatch) {
        tdibNextPatch = realNow + 0.50f;
        DumbApplyScale(dumbScaleVal, false);
    }
    (void) rd;
}

void Menu::DumbRestoreAll() {
    if (dumbArmBaseValid) DumbApplyLongArms(false);
    if (dumbJumpBaseValid) DumbApplyHighJump(false);
    if (dumbSpeedLimitBaseValid) {
        void* p = DumbPlayer();
        if (p) DRawSetFloat(p, 0x8c, dumbSpeedLimitBase);
        dumbSpeedLimitBaseValid = false;
    }
    if (dumbSlideBaseValid) {
        void* p = DumbPlayer();
        if (p) DRawSetFloat(p, 0x9c, dumbSlideBase);
        dumbSlideBaseValid = false;
    }
    if (dumbScaleBaseValid) {
        if (dumbScaleTarget && IsAlive(dumbScaleTarget)) SetLocalScale(dumbScaleTarget, dumbBaseScale);
        dumbScaleBaseValid = false;
        dumbScaleTarget = nullptr;
    }
    DumbGunRestore();
    DumbGunResetState();
    dumbLongArmsOn = dumbHighJumpOn = dumbSlideyOn = false;
    dumbScaleVal = dumbSpeedLimitVal = 1.f;
    dumbEspAuto = false;
}

void Menu::BuildDumbTab() {
    if (dumbCat < 0) return;
    int c = dumbCat;

    AddMod(c, "dumb_longarms", "Long Arms", ModType::Toggle, [this](bool on) {
        dumbLongArmsOn = on;
        if (on) { tdibNextPatch = 0.f; DumbApplyLongArms(true); Notify("Long Arms ON", 1.4f); }
        else { DumbApplyLongArms(false); Notify("Long Arms OFF", 1.3f); }
    }, nullptr, nullptr, {}, false, nullptr,
        "Sets GorillaLocomotion.Player maxArmLength to 4x and unStickDistance to 3x, restoring the exact baselines when off.");

    AddMod(c, "dumb_highjump", "High Jump", ModType::Toggle, [this](bool on) {
        dumbHighJumpOn = on;
        if (on) { tdibNextPatch = 0.f; DumbApplyHighJump(true); Notify("High Jump ON", 1.4f); }
        else { DumbApplyHighJump(false); Notify("High Jump OFF", 1.3f); }
    }, nullptr, nullptr, {}, false, nullptr,
        "Multiplies maxJumpSpeed and jumpMultiplier by 2.2x on the local GorillaLocomotion.Player.");

    AddSlider(c, "dumb_speedlimit", "Speed Limit", 1.f, 64.f, 0.5f, 1.f, [this](float v) {
        DumbApplySpeedLimit(v);
    }, "x", 1,
        "Scales GorillaLocomotion.Player.velocityLimit continuously from 1x to 64x from the captured baseline. High values are very fast; use a private world.");

    AddMod(c, "dumb_slidey", "Slidey Hands", ModType::Toggle, [this](bool on) {
        DumbApplySlide(on);
        Notify(on ? "Slidey Hands ON" : "Slidey Hands OFF", 1.4f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Multiplies defaultSlideFactor by 5x for much lower friction while sliding on surfaces.");

    AddSlider(c, "dumb_scale", "Player Scale", 0.25f, 3.f, 0.05f, 1.f, [this](float v) {
        DumbApplyScale(v, false);
    }, "x", 2,
        "Scales the local Playermodel (falls back to the Player transform) continuously from 0.25x to 3x from the original scale; 1x restores the baseline and reset also restores it.");

    AddSlider(c, "dumb_gun_firerate", "Fire Rate", 1.f, 20.f, 0.5f, 1.f, [this](float v) {
        dumbFireRateMult = v;
        nextDumbGunScan = 0.f;
        DumbGunScan(true);
        DumbGunApply();
    }, "x", 1,
        "Multiplies every active Gun's fire rate (Gun+0xc4, shots/sec; default 10) continuously from 1x to 20x. Per-gun baseline is saved, 1x restores it and reset clears it.");

    AddSlider(c, "dumb_gun_damage", "Gun Damage", 1.f, 100.f, 1.f, 1.f, [this](float v) {
        dumbDamageMult = v;
        nextDumbGunScan = 0.f;
        DumbGunScan(true);
        DumbGunApply();
    }, "x", 0,
        "Multiplies every active Gun's damage (Gun+0x4c, default 25) continuously from 1x to 100x. Per-gun baseline is saved, 1x restores it and reset clears it.");

    AddSlider(c, "dumb_gun_range", "Gun Range", 1.f, 100.f, 1.f, 1.f, [this](float v) {
        dumbRangeMult = v;
        nextDumbGunScan = 0.f;
        DumbGunScan(true);
        DumbGunApply();
    }, "x", 0,
        "Multiplies every active Gun's raycast range (Gun+0x50, default 100) continuously from 1x to 100x. Per-gun baseline is saved, 1x restores it and reset clears it.");

    AddSlider(c, "dumb_gun_knockback", "Gun Knockback", 1.f, 25.f, 0.5f, 1.f, [this](float v) {
        dumbKnockMult = v;
        nextDumbGunScan = 0.f;
        DumbGunScan(true);
        DumbGunApply();
    }, "x", 1,
        "Multiplies every active Gun's impact/knockback impulse (Gun+0x54, default 4) continuously from 1x to 25x so shots send props and NPCs flying. Per-gun baseline is saved, 1x restores it and reset clears it.");

    AddMod(c, "dumb_gun_infammo", "Infinite Ammo", ModType::Toggle, [this](bool on) {
        dumbInfAmmoOn = on;
        nextDumbGunScan = 0.f;
        if (on) DumbGunScan(true);
        Notify(on ? "Infinite Ammo ON" : "Infinite Ammo OFF", 1.4f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Refills each held Gun's attached magazine (GunMagazine+0x20 ammo) up to its capacity (GunMagazine+0x24) every frame so guns never run dry or reload.");

    AddMod(c, "dumb_gun_autofire", "Auto Fire", ModType::Toggle, [this](bool on) {
        dumbAutoFireOn = on;
        nextDumbGunScan = 0.f;
        DumbGunScan(true);
        DumbGunApply();
        Notify(on ? "Auto Fire ON" : "Auto Fire OFF", 1.4f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Enables continuous automatic fire (Gun+0xc0) while the trigger is held, paced by the gun's fire rate. Restores the original flag when off or on reset.");

    AddMod(c, "dumb_handplatforms", "Platforms (Hands)", ModType::Toggle, [this](bool on) {
        coolPlatDumbOn = on;
        CoolPlatformsSetEnabled(4, on);
        Notify(on ? "Hand platforms ON (hold grip)" : "Hand platforms OFF", 1.6f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Hold left or right grip to spawn a solid neon platform under that hand. Shared cool-platform style with World > Platform Color.");

    AddMod(c, "dumb_esp", "NPC ESP Chams", ModType::Toggle, [this](bool on) {
        dumbEspAuto = on;
        espEnabled = on;
        espNextScan = 0.f;
        if (auto* m = FindMod("esp")) m->enabled = on;
        if (!on && !tracersEnabled && !NetPrefabScannerActive()) overlayCleanupPending = true;
        Notify(on ? "NPC ESP ON" : "NPC ESP OFF", 1.5f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Turns on the universal ESP chams, targeting GorillaNPC bodies (Capuchins and other NPCs). Your own Player Body is filtered out.");

    AddMod(c, "dumb_tracers", "NPC Tracers", ModType::Toggle, [this](bool on) {
        tracersEnabled = on;
        espNextScan = 0.f;
        if (auto* m = FindMod("tracers")) m->enabled = on;
        if (!on && !espEnabled && !NetPrefabScannerActive()) overlayCleanupPending = true;
        Notify(on ? "NPC Tracers ON" : "NPC Tracers OFF", 1.4f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Draws tracers to GorillaNPC bodies using the universal tracer system.");

    AddMod(c, "dumb_tpnpc", "Teleport to Nearest NPC", ModType::Action, nullptr, [this]() { DumbTeleportNearestNpc(); },
        nullptr, {}, false, nullptr, "Teleports you just in front of the closest GorillaNPC (Capuchin), ignoring your own Player Body.");

    AddMod(c, "dumb_respawn", "Respawn", ModType::Action, nullptr, [this]() { DumbRespawn(); },
        nullptr, {}, false, nullptr, "Calls PlayerStats.Respawn() to reset your character after death.");
}

} // namespace UM

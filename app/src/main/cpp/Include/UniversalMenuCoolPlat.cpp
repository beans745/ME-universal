#include "UniversalMenu.hpp"
#include <cstdio>

namespace UM {

// ---------------------------------------------------------------------------
// Shared "cool platforms" (FG / GT / AC / TDiB / Dumb Fun Sandbox)
// Each platform is a solid slab + a through-wall glow layer + a bright core
// stripe. Colors are animated for the Rainbow / Neon Pulse / Plasma / Gold
// styles, so every game gets the same good-looking platform system.
// ---------------------------------------------------------------------------

static const Color kCoolSolid[8] = {
        Color(0.02f, 0.02f, 0.025f, 1.f),
        Color(1.f, 1.f, 1.f, 1.f),
        Color(1.f, 0.06f, 0.06f, 1.f),
        Color(0.05f, 1.f, 0.12f, 1.f),
        Color(0.08f, 0.28f, 1.f, 1.f),
        Color(1.f, 0.88f, 0.08f, 1.f),
        Color(1.f, 0.06f, 1.f, 1.f),
        Color(0.05f, 1.f, 1.f, 1.f)
};

Color Menu::CoolPlatColor(int idx, float t, float alpha) {
    Color c;
    if (idx < 0) idx = 0;
    if (idx > 15) idx = 15;
    if (idx < 8) {
        c = kCoolSolid[idx];
    } else if (idx == 8) {
        c = HSVToRGB(t * 0.14f, 0.90f, 1.f);
    } else if (idx == 9) {
        float pulse = 0.62f + 0.38f * (0.5f + 0.5f * std::sin(t * 6.f));
        c = HSVToRGB(0.52f + 0.04f * std::sin(t * 2.2f), 0.85f, pulse);
    } else if (idx == 10) {
        c = HSVToRGB(0.72f + 0.16f * std::sin(t * 1.7f) + 0.04f * std::sin(t * 5.3f),
                     0.85f, 0.80f + 0.20f * std::sin(t * 4.1f));
    } else if (idx == 11) {
        float shimmer = 0.80f + 0.20f * (0.5f + 0.5f * std::sin(t * 5.f));
        c = Color(1.f * shimmer, 0.76f * shimmer, 0.18f * shimmer, 1.f);
    } else if (idx == 12) {
        float shimmer = 0.72f + 0.28f * (0.5f + 0.5f * std::sin(t * 3.4f));
        c = Color(0.08f * shimmer, 1.f * shimmer, 0.46f * shimmer, 1.f);
    } else if (idx == 13) {
        c = HSVToRGB(0.78f + 0.04f * std::sin(t * 2.6f), 0.82f,
                     0.84f + 0.16f * std::sin(t * 4.2f));
    } else if (idx == 14) {
        float flick = 0.5f + 0.5f * std::sin(t * 9.5f);
        c = Color(1.f, 0.30f + 0.48f * flick, 0.04f + 0.12f * flick, 1.f);
    } else {
        float shimmer = 0.78f + 0.22f * (0.5f + 0.5f * std::sin(t * 3.1f));
        c = Color(0.58f * shimmer, 0.86f * shimmer, 1.f, 1.f);
    }
    c.a = alpha < 0.f ? 0.f : (alpha > 1.f ? 1.f : alpha);
    return c;
}

void Menu::ApplyPlatformColorIdx(int idx) {
    if (idx < 0) idx = 0;
    if (idx > 15) idx = 15;
    coolPlatColorIdx = idx;
    if (idx < 8) {
        fgPlatColorIdx = idx;
        fgPlatColor = Vector3(kCoolSolid[idx].r, kCoolSolid[idx].g, kCoolSolid[idx].b);
    }
    if (auto* pm = FindMod("platcolor")) {
        if (pm->cycleIndex != idx) pm->cycleIndex = idx;
    }
    if (auto* fm = FindMod("fg_platcolor")) {
        int fi = idx < 8 ? idx : 0;
        if (fm->cycleIndex != fi) fm->cycleIndex = fi;
    }
    static int last = -1;
    if (last != idx) {
        last = idx;
        Log("platform color/style -> %d", idx);
    }
}

static void SetPlatTransform(void* go, Vector3 pos, Quaternion rot, Vector3 scale) {
    if (!go || !IsAlive(go)) return;
    void* tr = GOTransform(go);
    if (!tr) return;
    SetPosition(tr, pos);
    SetRotation(tr, rot);
    SetLocalScale(tr, scale);
}

static void CoolPlatDestroyOne(Menu::CoolPlat& p) {
    if (p.go && IsAlive(p.go)) Destroy(p.go);
    if (p.glowGo && IsAlive(p.glowGo)) Destroy(p.glowGo);
    if (p.coreGo && IsAlive(p.coreGo)) Destroy(p.coreGo);
    p = Menu::CoolPlat{};
}

void Menu::CoolPlatCreate(CoolPlat& p, bool left) {
    p = CoolPlat{};
    p.phase = left ? 0.f : 1.7f;

    p.go = CreatePrimitive(3);
    if (!p.go) return;
    if (Obj_set_name.valid())
        CallI<void>(Obj_set_name, p.go, NewStringRaw(left ? "IIUni_CoolPlatL" : "IIUni_CoolPlatR"));
    p.rend = GOGetComponent(p.go, cRenderer);
    p.mat = CreateLineMaterial();
    if (p.rend && p.mat) {
        SetMatColor(p.mat, Color(1, 1, 1, 1));
        if (Rend_set_sharedMaterial.valid()) CallI<void>(Rend_set_sharedMaterial, p.rend, p.mat);
    }

    p.glowGo = CreatePrimitive(3);
    if (p.glowGo) {
        if (Obj_set_name.valid())
            CallI<void>(Obj_set_name, p.glowGo, NewStringRaw(left ? "IIUni_CoolPlatGlowL" : "IIUni_CoolPlatGlowR"));
        p.glowRend = GOGetComponent(p.glowGo, cRenderer);
        p.glowMat = CreateChamMaterial();
        if (!p.glowMat) p.glowMat = CreateLineMaterial();
        if (p.glowRend && p.glowMat) {
            SetMatColor(p.glowMat, Color(1, 1, 1, 0.35f));
            if (Rend_set_sharedMaterial.valid()) CallI<void>(Rend_set_sharedMaterial, p.glowRend, p.glowMat);
        }
        SetActive(p.glowGo, false);
    }

    p.coreGo = CreatePrimitive(3);
    if (p.coreGo) {
        if (Obj_set_name.valid())
            CallI<void>(Obj_set_name, p.coreGo, NewStringRaw(left ? "IIUni_CoolPlatCoreL" : "IIUni_CoolPlatCoreR"));
        p.coreRend = GOGetComponent(p.coreGo, cRenderer);
        p.coreMat = CreateLineMaterial();
        if (p.coreRend && p.coreMat) {
            SetMatColor(p.coreMat, Color(1, 1, 1, 1));
            if (Rend_set_sharedMaterial.valid()) CallI<void>(Rend_set_sharedMaterial, p.coreRend, p.coreMat);
        }
        SetActive(p.coreGo, false);
    }

    SetActive(p.go, false);
    p.active = false;
}

void Menu::CoolPlatUpdate(CoolPlat& p, bool held, bool left, float rd) {
    (void) rd;
    if (p.go && !IsAlive(p.go)) p = CoolPlat{};
    if (p.glowGo && !IsAlive(p.glowGo)) { p.glowGo = nullptr; p.glowRend = nullptr; p.glowMat = nullptr; }
    if (p.coreGo && !IsAlive(p.coreGo)) { p.coreGo = nullptr; p.coreRend = nullptr; p.coreMat = nullptr; }

    if (!held) {
        if (p.go && IsAlive(p.go) && ActiveSelf(p.go)) SetActive(p.go, false);
        if (p.glowGo && IsAlive(p.glowGo) && ActiveSelf(p.glowGo)) SetActive(p.glowGo, false);
        if (p.coreGo && IsAlive(p.coreGo) && ActiveSelf(p.coreGo)) SetActive(p.coreGo, false);
        p.active = false;
        p.latched = false;
        return;
    }

    if (!p.go) {
        CoolPlatCreate(p, left);
        if (!p.go) return;
        p.latched = false;
    }

    if (!p.latched) {
        void* ht = FindHandTransform(!left);
        Vector3 pos;
        if (ht && IsAlive(ht)) {
            pos = GetPosition(ht) + Vector3(0.f, -0.08f, 0.f);
        } else if (camT && IsAlive(camT)) {
            Vector3 right = GetRight(camT);
            pos = GetPosition(camT) + right * (left ? -0.35f : 0.35f) + Vector3(0.f, -0.4f, 0.f) +
                  GetForward(camT) * 0.35f;
        } else {
            pos = PlayerPos() + Vector3(left ? -0.35f : 0.35f, -0.4f, 0.4f);
        }

        Quaternion rot = Identity();
        if (camT && IsAlive(camT)) {
            Vector3 fwd = GetForward(camT);
            if (std::fabs(fwd.x) > 1e-4f || std::fabs(fwd.z) > 1e-4f)
                rot = Euler(0.f, std::atan2(fwd.x, fwd.z) * 57.29578f, 0.f);
        }

        p.anchorPos = pos;
        p.anchorRot = rot;
        p.anchorSize = platformSize > 0.1f ? platformSize : 1.f;
        p.latched = true;

        float ps = p.anchorSize;
        SetPlatTransform(p.go, pos, rot, Vector3(0.62f * ps, 0.055f, 0.62f * ps));
        if (p.glowGo && IsAlive(p.glowGo))
            SetPlatTransform(p.glowGo, pos + Vector3(0.f, -0.045f, 0.f), rot,
                             Vector3(0.82f * ps, 0.022f, 0.82f * ps));
        if (p.coreGo && IsAlive(p.coreGo))
            SetPlatTransform(p.coreGo, pos + Vector3(0.f, 0.035f, 0.f), rot,
                             Vector3(0.11f * ps, 0.070f, 0.66f * ps));
    }

    if (!ActiveSelf(p.go)) SetActive(p.go, true);
    if (p.glowGo && IsAlive(p.glowGo) && !ActiveSelf(p.glowGo)) SetActive(p.glowGo, true);
    if (p.coreGo && IsAlive(p.coreGo) && !ActiveSelf(p.coreGo)) SetActive(p.coreGo, true);

    if (p.mat && IsAlive(p.mat))
        SetMatColor(p.mat, CoolPlatColor(coolPlatColorIdx, coolPlatTime + p.phase, 1.f));
    if (p.glowMat && IsAlive(p.glowMat))
        SetMatColor(p.glowMat, CoolPlatColor(coolPlatColorIdx, coolPlatTime + p.phase + 0.7f, 0.35f));
    if (p.coreMat && IsAlive(p.coreMat))
        SetMatColor(p.coreMat, CoolPlatColor(coolPlatColorIdx, coolPlatTime + p.phase + 1.4f, 1.f));
    p.active = true;
}

void Menu::CoolPlatformsSetEnabled(int src, bool on) {
    switch (src) {
        case 0: coolPlatFgOn = on; break;
        case 1: coolPlatGtOn = on; break;
        case 2: coolPlatAcOn = on; break;
        case 3: coolPlatTdibOn = on; break;
        case 4: coolPlatDumbOn = on; break;
        case 5: coolPlatGenericOn = on; break;
        case 6: coolPlatUniOn = on; break;
        default: break;
    }
    bool any = coolPlatFgOn || coolPlatGtOn || coolPlatAcOn || coolPlatTdibOn || coolPlatDumbOn ||
               coolPlatGenericOn || coolPlatUniOn;
    coolPlatOn = any;
    if (!any) CoolPlatformsOff();
}

void Menu::CoolPlatformsOff() {
    auto off = [](CoolPlat& p) {
        if (p.go && IsAlive(p.go) && ActiveSelf(p.go)) SetActive(p.go, false);
        if (p.glowGo && IsAlive(p.glowGo) && ActiveSelf(p.glowGo)) SetActive(p.glowGo, false);
        if (p.coreGo && IsAlive(p.coreGo) && ActiveSelf(p.coreGo)) SetActive(p.coreGo, false);
        p.active = false;
        p.latched = false;
    };
    off(coolPlatL);
    off(coolPlatR);
}

void Menu::CoolPlatformsDestroy() {
    CoolPlatDestroyOne(coolPlatL);
    CoolPlatDestroyOne(coolPlatR);
    for (auto& p : coolSpawned) CoolPlatDestroyOne(p);
    coolSpawned.clear();
    coolPlatOn = false;
    coolPlatGtOn = coolPlatFgOn = coolPlatAcOn = coolPlatTdibOn = coolPlatDumbOn = coolPlatGenericOn = false;
    coolPlatUniOn = false;
}

void Menu::CoolPlatformsTick(float rd) {
    coolPlatTime += rd;
    bool any = coolPlatFgOn || coolPlatGtOn || coolPlatAcOn || coolPlatTdibOn || coolPlatDumbOn ||
               coolPlatGenericOn || coolPlatUniOn;
    if (any != coolPlatOn) {
        coolPlatOn = any;
        if (!any) CoolPlatformsOff();
    }
    if (any) {
        CoolPlatUpdate(coolPlatL, inputLeftGrip, true, rd);
        CoolPlatUpdate(coolPlatR, input.rightGrip, false, rd);
    }

    // Animate the spawned (feet / gun) platforms and prune destroyed entries.
    for (size_t i = 0; i < coolSpawned.size();) {
        CoolPlat& p = coolSpawned[i];
        if (!p.go || !IsAlive(p.go)) {
            if (p.glowGo && IsAlive(p.glowGo)) Destroy(p.glowGo);
            if (p.coreGo && IsAlive(p.coreGo)) Destroy(p.coreGo);
            coolSpawned.erase(coolSpawned.begin() + (long) i);
            continue;
        }
        if (p.mat && IsAlive(p.mat))
            SetMatColor(p.mat, CoolPlatColor(coolPlatColorIdx, coolPlatTime + p.phase, 1.f));
        if (p.glowMat && IsAlive(p.glowMat))
            SetMatColor(p.glowMat, CoolPlatColor(coolPlatColorIdx, coolPlatTime + p.phase + 0.7f, 0.35f));
        if (p.coreMat && IsAlive(p.coreMat))
            SetMatColor(p.coreMat, CoolPlatColor(coolPlatColorIdx, coolPlatTime + p.phase + 1.4f, 1.f));
        i++;
    }
    if (coolSpawned.size() > 40) {
        size_t drop = coolSpawned.size() - 40;
        for (size_t i = 0; i < drop; i++) CoolPlatDestroyOne(coolSpawned[i]);
        coolSpawned.erase(coolSpawned.begin(), coolSpawned.begin() + (long) drop);
    }
}

void Menu::SpawnCoolPlatformAt(Vector3 pos, float width, const char* name) {
    if (width < 0.2f) width = 0.2f;
    CoolPlat p;
    p.phase = (float) coolSpawned.size() * 0.7f;
    CoolPlatCreate(p, false);
    if (!p.go) return;
    if (name && *name && Obj_set_name.valid())
        CallI<void>(Obj_set_name, p.go, NewStringRaw(name));

    Quaternion rot = Identity();
    if (camT && IsAlive(camT)) {
        Vector3 fwd = GetForward(camT);
        if (std::fabs(fwd.x) > 1e-4f || std::fabs(fwd.z) > 1e-4f)
            rot = Euler(0.f, std::atan2(fwd.x, fwd.z) * 57.29578f, 0.f);
    }
    SetPlatTransform(p.go, pos, rot, Vector3(width, 0.07f, width));
    if (p.glowGo && IsAlive(p.glowGo))
        SetPlatTransform(p.glowGo, pos + Vector3(0.f, -0.05f, 0.f), rot,
                         Vector3(width * 1.20f, 0.028f, width * 1.20f));
    if (p.coreGo && IsAlive(p.coreGo))
        SetPlatTransform(p.coreGo, pos + Vector3(0.f, 0.045f, 0.f), rot,
                         Vector3(width * 0.14f, 0.09f, width * 0.92f));

    SetActive(p.go, true);
    if (p.glowGo && IsAlive(p.glowGo)) SetActive(p.glowGo, true);
    if (p.coreGo && IsAlive(p.coreGo)) SetActive(p.coreGo, true);
    if (p.mat && IsAlive(p.mat))
        SetMatColor(p.mat, CoolPlatColor(coolPlatColorIdx, coolPlatTime + p.phase, 1.f));
    if (p.glowMat && IsAlive(p.glowMat))
        SetMatColor(p.glowMat, CoolPlatColor(coolPlatColorIdx, coolPlatTime + p.phase + 0.7f, 0.35f));
    if (p.coreMat && IsAlive(p.coreMat))
        SetMatColor(p.coreMat, CoolPlatColor(coolPlatColorIdx, coolPlatTime + p.phase + 1.4f, 1.f));
    p.active = true;
    coolSpawned.push_back(p);
}

void Menu::SpawnCoolPlatformAtFeet() {
    Vector3 base = PlayerPos();
    Vector3 camPos = (camT && IsAlive(camT)) ? GetPosition(camT) : base;
    float floorY = std::min(base.y, camPos.y - 1.0f);
    Vector3 fwd(0, 0, 1);
    if (camT && IsAlive(camT)) {
        fwd = GetForward(camT);
        fwd.y = 0.f;
        if (Length(fwd) < 0.01f) fwd = Vector3(0, 0, 1);
        fwd = Normalized(fwd);
    }
    Vector3 pos(base.x + fwd.x * 0.35f, floorY - 0.02f, base.z + fwd.z * 0.35f);
    float width = 1.6f * (platformSize > 0.1f ? platformSize : 1.f);
    SpawnCoolPlatformAt(pos, width, "IIUni_PlatFeet");
    Notify("Platform spawned at your feet", 1.6f);
    Haptic(0.35f, 0.04f);
}

void Menu::SpawnCoolGunPlatform(Vector3 pos, float psz) {
    float width = psz > 0.2f ? psz : 1.6f;
    SpawnCoolPlatformAt(pos, width, "IIUni_Platform");
    if (!coolSpawned.empty() && coolSpawned.back().go)
        spawnedObjs.push_back(coolSpawned.back().go);
}

void Menu::SpawnCoolPlatformAtAim() {
    Ray r = input.hasRay ? input.ray : CamRay();
    if (Length(r.direction) < 0.01f) r = CamRay();
    RaycastHit hit{};
    bool hasHit = RaycastWorld(r, hit);
    Vector3 base = hasHit ? hit.point : r.origin + r.direction * 4.5f;
    float ps = platformSize > 0.1f ? platformSize : 1.f;
    Vector3 pos = base + Vector3(0.f, 0.12f * ps, 0.f);
    SpawnCoolPlatformAt(pos, 1.6f * ps, "IIUni_PlatAim");
    Notify(hasHit ? "Platform spawned at aim hit" : "Platform spawned 4.5m ahead", 1.6f);
    Haptic(0.35f, 0.04f);
}

void Menu::SpawnCoolPlatformStairs() {
    Ray r = input.hasRay ? input.ray : CamRay();
    if (Length(r.direction) < 0.01f) r = CamRay();
    RaycastHit hit{};
    bool hasHit = RaycastWorld(r, hit);
    Vector3 base = hasHit ? hit.point : r.origin + r.direction * 4.5f;
    Vector3 fwd = r.direction;
    fwd.y = 0.f;
    if (Length(fwd) < 0.1f) fwd = Vector3(0, 0, 1);
    fwd = Normalized(fwd);
    float ps = platformSize > 0.1f ? platformSize : 1.f;
    for (int i = 0; i < 4; i++) {
        Vector3 p = base + fwd * ((float) i * 1.25f * ps) +
                    Vector3(0.f, 0.14f + (float) i * 0.55f * ps, 0.f);
        SpawnCoolPlatformAt(p, 1.45f * ps, "IIUni_PlatStairs");
    }
    Notify("Spawned 4 ascending platforms", 1.8f);
    Haptic(0.4f, 0.05f);
}

void Menu::ClearCoolPlatformsSpawned() {
    int n = (int) coolSpawned.size();
    for (auto& p : coolSpawned) CoolPlatDestroyOne(p);
    coolSpawned.clear();
    if (!spawnedObjs.empty()) {
        spawnedObjs.erase(std::remove_if(spawnedObjs.begin(), spawnedObjs.end(),
                                         [](void* g) { return !g || !IsAlive(g); }),
                          spawnedObjs.end());
    }
    Log("cool platforms: cleared %d spawned", n);
    Notify("Cleared " + std::to_string(n) + " spawned platform(s)", 1.8f);
}

void Menu::ShowCoolPlatformInfo() {
    int src = (coolPlatFgOn ? 1 : 0) + (coolPlatGtOn ? 1 : 0) + (coolPlatAcOn ? 1 : 0) +
              (coolPlatTdibOn ? 1 : 0) + (coolPlatDumbOn ? 1 : 0) + (coolPlatGenericOn ? 1 : 0) +
              (coolPlatUniOn ? 1 : 0);
    char b[220];
    snprintf(b, sizeof(b), "Platforms: spawned=%zu active=%d sources=%d size=%.2fx color=%d | game=%s",
             coolSpawned.size(), coolPlatOn ? 1 : 0, src,
             platformSize > 0.1f ? platformSize : 1.f, coolPlatColorIdx,
             isGeneric ? "Universal" : (isFg ? "FG" : (isGt ? "GT" : (isAc ? "AC" :
             (isTdib ? "TDiB" : (isDumb ? "Dumb" : (isKord ? "Kord" : "Other")))))));
    Notify(b, 4.f);
    Log("%s", b);
}

} // namespace UM

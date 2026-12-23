#include "UniversalMenu.hpp"
#include <dobby.h>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>
#include <atomic>
#include <time.h>

namespace UM {

using FnVoidInst = void (*)(void*, const void*);
using FnFloatStatic = float (*)(const void*);

static FnVoidInst g_origCamRender = nullptr;
static FnFloatStatic g_origTimeDelta = nullptr;
static FnFloatStatic g_origTimeUnscaled = nullptr;

static constexpr int kMaxMonoHooks = 8;
static FnVoidInst g_origMono[kMaxMonoHooks] = {};

// v5.1.1 performance: Time.deltaTime / unscaledDeltaTime are called dozens of
// times per frame by game code. They are only a fallback tick source, so gate
// them with a cheap native clock check instead of entering il2cpp reflection
// on every call. Primary hooks (Camera.Render / MonoBehaviour.Update) still
// drive the menu every frame.
static std::atomic<uint64_t> g_lastHookAttemptNs{0};
static constexpr uint64_t kSecondaryHookGateNs = 8000000ULL; // 8 ms

static inline uint64_t HookNowNs() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t) ts.tv_sec * 1000000000ULL + (uint64_t) ts.tv_nsec;
}

static void AfterHook(bool primary) {
    if (!g_menu) return;
    uint64_t now = HookNowNs();
    if (!primary) {
        uint64_t last = g_lastHookAttemptNs.load(std::memory_order_relaxed);
        if (last && now >= last && (now - last) < kSecondaryHookGateNs) return;
    }
    g_lastHookAttemptNs.store(now, std::memory_order_relaxed);
    g_menu->TryTickFromHook();
}

static void HookCamRender(void* self, const void* method) {
    if (g_origCamRender) g_origCamRender(self, method);
    AfterHook(true);
}

static float HookTimeDelta(const void* method) {
    float v = g_origTimeDelta ? g_origTimeDelta(method) : 0.f;
    AfterHook(false);
    return v;
}

static float HookTimeUnscaled(const void* method) {
    float v = g_origTimeUnscaled ? g_origTimeUnscaled(method) : 0.f;
    AfterHook(false);
    return v;
}

#define DEFINE_MONO_HOOK(N) \
    static void HookMono##N(void* self, const void* method) { \
        if (g_origMono[N]) g_origMono[N](self, method); \
        AfterHook(true); \
    }
DEFINE_MONO_HOOK(0)
DEFINE_MONO_HOOK(1)
DEFINE_MONO_HOOK(2)
DEFINE_MONO_HOOK(3)
DEFINE_MONO_HOOK(4)
DEFINE_MONO_HOOK(5)
DEFINE_MONO_HOOK(6)
DEFINE_MONO_HOOK(7)

static dobby_dummy_func_t g_monoHookFns[kMaxMonoHooks] = {
        (dobby_dummy_func_t) HookMono0, (dobby_dummy_func_t) HookMono1,
        (dobby_dummy_func_t) HookMono2, (dobby_dummy_func_t) HookMono3,
        (dobby_dummy_func_t) HookMono4, (dobby_dummy_func_t) HookMono5,
        (dobby_dummy_func_t) HookMono6, (dobby_dummy_func_t) HookMono7,
};

static int g_monoSlot = 0;
static std::vector<void*> g_hookedFns;

// Dobby writes a 16-byte absolute trampoline at the target when the hook lives
// >128MB away. If the target starts with an unconditional B thunk (common in
// IL2CPP for stubs), Dobby relocates that B to point inside its own overwritten
// prologue -> infinite recursion. Follow B thunks to the real body first.
static void* FollowBranchThunks(void* fn) {
    uint8_t* p = (uint8_t*) fn;
    for (int i = 0; i < 8 && p; i++) {
        uint32_t insn = *(const uint32_t*) p;
        if ((insn & 0xFC000000u) != 0x14000000u) break; // B imm26 only (not BL)
        int32_t imm26 = (int32_t)(insn << 6) >> 6;
        uint8_t* target = p + ((intptr_t) imm26 << 2);
        if (target == p) break;
        p = target;
    }
    return p;
}

static int HookMonoMethod(void* fn, const char* what, const char* clsName) {
    if (!fn) return -1;
    void* real = FollowBranchThunks(fn);
    for (void* f : g_hookedFns) if (f == fn || f == real) return -2;
    if (g_monoSlot >= kMaxMonoHooks) return -3;
    int slot = g_monoSlot;
    int r = DobbyHook(real, g_monoHookFns[slot], (dobby_dummy_func_t*) &g_origMono[slot]);
    Log("hook %s (%s) fn=%p real=%p ret=%d orig=%p", what, clsName ? clsName : "?", fn, real, r, (void*) g_origMono[slot]);
    if (r == 0) {
        g_hookedFns.push_back(fn);
        g_hookedFns.push_back(real);
        g_monoSlot++;
    }
    return r;
}

static FnVoidInst g_origTdibRequisition = nullptr;

static void HookTdibRequisition(void* self, const void* method) {
    if (g_menu && g_menu->isTdib && g_menu->tdibInstantArmoryOn && self) {
        if (g_menu->TdibTryInstantIssue(self)) return;
    }
    if (g_origTdibRequisition) g_origTdibRequisition(self, method);
}

void Menu::TdibEnsureRequisitionHook() {
    if (tdibRequisitionHookOk || tdibRequisitionHookTried) return;
    if (!isTdib || !tdibArmoryCls) return;
    tdibRequisitionHookTried = true;
    MethodRef req = FindMethod(tdibArmoryCls, "Requisition", {}, false);
    if (!req.valid() || req.rawIcall) {
        Log("TDiB ArmoryMenu.Requisition not hookable (valid=%d raw=%d)", req.valid() ? 1 : 0, req.rawIcall ? 1 : 0);
        return;
    }
    void* real = FollowBranchThunks(req.fn);
    int r = DobbyHook(real, (dobby_dummy_func_t) HookTdibRequisition, (dobby_dummy_func_t*) &g_origTdibRequisition);
    Log("hook ArmoryMenu.Requisition fn=%p real=%p ret=%d orig=%p", req.fn, real, r, (void*) g_origTdibRequisition);
    if (r == 0) {
        tdibRequisitionHookOk = true;
        g_hookedFns.push_back(real);
    }
}

static int ScoreMonoName(const char* name) {    if (!name) return 0;
    static const char* keys[] = {
            "Player", "Controller", "Manager", "Game", "Main", "Camera", "Menu",
            "Input", "Rig", "Character", "Locomotion", "UI", "XR", "Hand", "Gorilla"
    };
    int score = 0;
    for (const char* k : keys) if (strstr(name, k)) { score += 2; }
    if (strstr(name, "Button") || strstr(name, "Toggle") || strstr(name, "Slider")) score -= 3;
    if (name[0] == '<') score -= 10;
    return score;
}

struct MonoCandidate { int score; void* fn; std::string cls; };

static void DiscoverMonoHooks() {
    if (!api.image_get_class_count || !api.image_get_class) {
        Log("class enumeration API unavailable, skipping MonoBehaviour discovery");
        return;
    }
    std::vector<MonoCandidate> cands;
    static const char* skipPrefixes[] = {
            "mscorlib", "System", "Mono.", "netstandard", "UnityEngine", "Unity.",
            "Microsoft", "Newtonsoft", "Photon", "DOTween", "TMPro", "Purchasing", "com."
    };
    const auto& images = Images();
    for (const auto& ie : images) {
        const char* iname = ie.name ? ie.name : "";
        bool skip = false;
        for (const char* p : skipPrefixes) {
            if (strncmp(iname, p, strlen(p)) == 0) { skip = true; break; }
        }
        if (skip) continue;
        size_t count = 0;
        count = api.image_get_class_count(ie.image);
        for (size_t i = 0; i < count; i++) {
            void* cls = const_cast<void*>(api.image_get_class(ie.image, i));
            if (!cls) continue;
            const char* cname = api.class_get_name(cls);
            if (!cname || !cname[0] || cname[0] == '<') continue;
            bool isMono = false;
            const void* p = api.class_get_parent(cls);
            for (int d = 0; d < 10 && p; d++) {
                const char* pn = api.class_get_name(p);
                const char* pns = api.class_get_namespace(p);
                if (pn && strcmp(pn, "MonoBehaviour") == 0 && pns && strcmp(pns, "UnityEngine") == 0) {
                    isMono = true;
                    break;
                }
                p = api.class_get_parent(p);
            }
            if (!isMono) continue;
            int baseScore = ScoreMonoName(cname);
            if (baseScore < 0) continue;
            MethodRef lm = FindMethod(cls, "LateUpdate", {}, false);
            MethodRef um = FindMethod(cls, "Update", {}, false);
            if (lm.valid() && !lm.rawIcall) {
                int sc = baseScore + 3 + (um.valid() ? 1 : 0);
                cands.push_back({sc, lm.fn, std::string(cname) + ".LateUpdate"});
            }
            if (um.valid() && !um.rawIcall) {
                int sc = baseScore + (lm.valid() ? 1 : 0);
                cands.push_back({sc, um.fn, std::string(cname) + ".Update"});
            }
        }
    }
    std::sort(cands.begin(), cands.end(), [](const MonoCandidate& a, const MonoCandidate& b) {
        return a.score > b.score;
    });
    Log("MonoBehaviour candidates discovered: %zu", cands.size());
    int hooked = 0;
    for (const auto& c : cands) {
        if (hooked >= 5) break;
        int r = HookMonoMethod(c.fn, c.cls.c_str(), c.cls.c_str());
        if (r == 0) hooked++;
    }
}

void Menu::InstallHooks() {
    g_hookedFns.clear();
    g_monoSlot = 0;
    int count = 0;

    if (Cam_Render.valid()) {
        int r = DobbyHook(Cam_Render.fn, (dobby_dummy_func_t) HookCamRender, (dobby_dummy_func_t*) &g_origCamRender);
        Log("hook Camera.Render fn=%p ret=%d orig=%p", Cam_Render.fn, r, (void*) g_origCamRender);
        if (r == 0) { count++; g_hookedFns.push_back(Cam_Render.fn); }
    } else {
        Log("Camera.Render not available for hooking");
    }

    if (Time_get_deltaTime.valid()) {
        int r = DobbyHook(Time_get_deltaTime.fn, (dobby_dummy_func_t) HookTimeDelta, (dobby_dummy_func_t*) &g_origTimeDelta);
        Log("hook Time.get_deltaTime fn=%p ret=%d orig=%p", Time_get_deltaTime.fn, r, (void*) g_origTimeDelta);
        if (r == 0) { count++; g_hookedFns.push_back(Time_get_deltaTime.fn); }
    }
    if (Time_get_unscaledDeltaTime.valid()) {
        int r = DobbyHook(Time_get_unscaledDeltaTime.fn, (dobby_dummy_func_t) HookTimeUnscaled, (dobby_dummy_func_t*) &g_origTimeUnscaled);
        Log("hook Time.get_unscaledDeltaTime fn=%p ret=%d orig=%p", Time_get_unscaledDeltaTime.fn, r, (void*) g_origTimeUnscaled);
        if (r == 0) { count++; g_hookedFns.push_back(Time_get_unscaledDeltaTime.fn); }
    }

    void* es = FindClass("UnityEngine.EventSystems", "EventSystem");
    if (es) {
        MethodRef m = FindMethod(es, "Update", {}, false);
        if (m.valid() && !m.rawIcall) {
            if (HookMonoMethod(m.fn, "EventSystem.Update", "EventSystem") == 0) count++;
        } else {
            Log("EventSystem.Update not found");
        }
    } else {
        Log("EventSystem class not found");
    }

    // Arbitrary MonoBehaviour hooks are intentionally disabled: Dobby's 16-byte
    // prologue rewrite can corrupt thunks / short functions and freeze the game
    // (seen in Dumb Fun Sandbox: NetworkManagerCharacterSelection.LateUpdate).
    // Core Unity hooks above already tick the menu every frame.
    Log("discovered MonoBehaviour hooks disabled; using core hooks only");
    Log("hooks installed: %d", count);
    if (count == 0) Log("WARNING: no hooks installed - menu will not tick");
}

} // namespace UM

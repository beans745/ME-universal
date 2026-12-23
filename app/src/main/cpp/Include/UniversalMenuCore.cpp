#include "UniversalMenu.hpp"
#include "Soundboard.hpp"
#include "UniversalMenuStore.hpp"
#include <atomic>
#include <cstdio>

namespace UM {

Menu* g_menu = nullptr;
static Menu g_menuStorage;
static std::atomic<int> g_pendingAnchorMode{-1};

// Called by the stage-2 loader right after JNI_OnLoad.  The value is consumed
// on the Unity main thread in Menu::Tick so no Unity API is touched here.
extern "C" __attribute__((visibility("default"))) int IIUniversalSetAnchorMode(int mode) {
    if (mode < 0 || mode > 4) return -1;
    g_pendingAnchorMode.store(mode);
    return mode;
}

// Build identifier checked by the injector loaders after dlopen.  Loading an
// older libIIUniversalMenu.so (for example a stale copy left in another user
// or app data dir) must never be reported as a successful injection.
extern "C" __attribute__((visibility("default"))) int IIUniversalMenuVersion() {
    return 50102;
}

void* FindClassAnywhere(const char* name) {
    if (!name || !*name || !UR::api.image_get_class_count || !UR::api.image_get_class) return nullptr;
    if (UR::Images().empty()) UR::RefreshImages();
    for (int pass = 0; pass < 2; pass++) {
        for (auto& e : UR::Images()) {
            if (!e.image) continue;
            bool pref = e.name && (strstr(e.name, "DL.Animals.Core2025") || strstr(e.name, "Assembly-CSharp"));
            if (pass == 0 && !pref) continue;
            if (pass == 1 && pref) continue;
            size_t n = UR::api.image_get_class_count(e.image);
            for (size_t i = 0; i < n; i++) {
                void* c = const_cast<void*>(UR::api.image_get_class(e.image, i));
                const char* cn = (c && UR::api.class_get_name) ? UR::api.class_get_name(c) : nullptr;
                if (cn && strcmp(cn, name) == 0) return c;
            }
        }
    }
    return nullptr;
}

static const char* GameTagName(bool fg, bool gt, bool ac, bool tdib = false, bool dumb = false,
                               bool kord = false, bool generic = false) {
    return fg ? "FearingGorilla" : (gt ? "GorillaTag" : (ac ? "AnimalCompany" :
           (tdib ? "TheDayItBegan" : (dumb ? "DumbFunSandbox" :
           (kord ? "Kord" : (generic ? "UniversalFallback" : "Other"))))));
}

void Start() {
    if (!g_menu) g_menu = &g_menuStorage;
    g_menu->Start();
}

static bool IsAliveSafe(void* obj) {
    return obj && IsAlive(obj);
}

void Menu::Start() {
    if (started) return;
    started = true;
    realNow = prevReal = TimeRealtime();
    timeNow = prevTime = TimeNow();
    // v5.1.2: let the game finish its first frames before creating UGUI/audio objects.
    uiCreateNotBefore = realNow + 1.25f;
    unityVer = AppString(App_get_unityVersion);
    productName = AppString(App_get_productName);
    {
        std::string low = productName;
        for (char& ch : low) if (ch >= 'A' && ch <= 'Z') ch = (char) (ch - 'A' + 'a');
        isFg = low.find("fearing") != std::string::npos || low.find("fearinggorilla") != std::string::npos;
        if (!isFg && FindClass("FearingGorilla.Locomotion", "Player")) isFg = true;
        isGt = !isFg && (low.find("gorilla tag") != std::string::npos || low.find("gorillatag") != std::string::npos);
        if (!isGt && !isFg && FindClass("GorillaLocomotion", "GTPlayer")) isGt = true;
        isAc = !isFg && !isGt && (low.find("animal company") != std::string::npos ||
                                  low.find("animalcompany") != std::string::npos ||
                                  low.find("animal rivals") != std::string::npos ||
                                  low.find("animalrivals") != std::string::npos ||
                                  low.find("deadeye") != std::string::npos);
        if (!isAc && !isFg && !isGt) {
            isAc = (FindClassAnywhere("GorillaMovement") != nullptr ||
                    FindClassAnywhere("GorillaLocomotion") != nullptr) &&
                   (FindClassAnywhere("PlayerController") != nullptr ||
                    FindClassAnywhere("DLARX_NetworkPlayer") != nullptr ||
                    FindClassAnywhere("NetPlayer") != nullptr);
        }
        isTdib = !isFg && !isGt && !isAc &&
                 (low.find("thedayitbegan") != std::string::npos ||
                  low.find("the day it began") != std::string::npos ||
                  low.find("dayitbegan") != std::string::npos ||
                  low.find("day it began") != std::string::npos);
        if (!isTdib && !isFg && !isGt && !isAc) {
            isTdib = FindClass("NewGorillaLocomotion", "Player") != nullptr &&
                     FindClass("Jittles.Weapons", "Firearm") != nullptr;
        }
        isDumb = !isFg && !isGt && !isAc && !isTdib &&
                 (low.find("game of the year") != std::string::npos ||
                  low.find("gameoftheyear") != std::string::npos ||
                  low.find("dumb fun") != std::string::npos ||
                  low.find("dumbfun") != std::string::npos);
        if (!isDumb && !isFg && !isGt && !isAc && !isTdib) {
            isDumb = FindClass("GorillaLocomotion", "Player") != nullptr &&
                     FindClass("", "CheatMenu") != nullptr &&
                     FindClass("", "NetAvatar") != nullptr;
        }
        isKord = !isFg && !isGt && !isAc && !isTdib && !isDumb &&
                 (low.find("kord") != std::string::npos ||
                  (FindClass("Svyaz", "Realtime") != nullptr &&
                   (FindClass("Svyaz", "RealtimeAvatar") != nullptr || FindClass("", "Lurker") != nullptr)));
        isGeneric = !isFg && !isGt && !isAc && !isTdib && !isDumb && !isKord;
    }
    Log("=== ME universal Menu v5.1.2 starting | Unity %s | product '%s' | game=%s ===",
        unityVer.c_str(), productName.c_str(), GameTagName(isFg, isGt, isAc, isTdib, isDumb, isKord, isGeneric));
    EnsureRefs(true);
    UM::Store::Init();
    BuildMods();
    ApplyBuiltinDescriptions();
    LoadStoreState();
    SB::Init();
    InstallHooks();
    initialized = true;
    Log("initialized: game=%s cats=%zu mods=%d ui=%d tm=%d image=%d xr=%d input=%d",
        GameTagName(isFg, isGt, isAc, isTdib, isDumb, isKord, isGeneric),
        cats.size(), [this]() { int n = 0; for (auto& c : cats) n += (int) c.mods.size(); return n; }(),
        uiUseUGUI ? 1 : 0, uiUseTM ? 1 : 0, (cImage && Text_set_color.valid()) ? 1 : 0,
        hasXR ? 1 : 0, hasLegacyInput ? 1 : 0);
}

void Menu::TryTickFromHook() {
    if (!g_menu || !g_menu->started || g_menu->inTick) return;
    // Managed calls (including XR feature polling) require an IL2CPP-attached
    // thread. Cache the attachment probe per thread (one il2cpp call ever per
    // worker instead of one on every hook entry) and skip unattached threads;
    // the main-thread hooks drive the menu.
    static thread_local int tAttached = 0;
    if (tAttached == 0) {
        tAttached = (UR::api.thread_current && !UR::api.thread_current(nullptr)) ? -1 : 1;
    }
    if (tAttached < 0) return;
    try {
        g_menu->Tick();
    } catch (...) {
        if (g_menu) g_menu->inTick = false;
        static int errs = 0;
        if (++errs <= 5) Log("Tick exception #%d", errs);
    }
}

void Menu::Tick() {
    int fc = TimeFrameCount();
    if (fc >= 0) {
        if (fc == lastTickFrame) return;
        lastTickFrame = fc;
    }
    if (inTick) return;
    inTick = true;
    realNow = TimeRealtime();
    timeNow = TimeNow();
    realDt = realNow - prevReal;
    if (realDt < 0.f || realDt > 0.5f) realDt = 0.016f;
    dt = timeNow - prevTime;
    if (dt < 0.f || dt > 0.25f) dt = realDt;
    prevReal = realNow;
    prevTime = timeNow;
    tickCount++;

    fpsFrames++;
    if (realNow - fpsTimer >= 1.f) {
        fpsValue = fpsFrames;
        fpsFrames = 0;
        fpsTimer = realNow;
        uiDirtyText = true;
    }

    if (realNow >= nextRefScan) EnsureRefs();
    int pendingAnchor = g_pendingAnchorMode.exchange(-1);
    if (pendingAnchor >= 0) {
        SetUiAnchor(pendingAnchor);
        Log("menu anchor set by injector: mode=%d", uiAnchorMode);
    }
    RefreshAimHand();
    UpdateInput();

    if (input.toggleEdge) {
        open = !open;
        ResetHandTouch(); // a fresh open never inherits a held/stale touch press
        uiNextColorRefresh = 0.f;
        if (open) {
            uiDirtyLayout = true;
            uiDirtyText = true;
            hoverSlot = -1;
            sfxLastHoverSlot = -2;
            PlayUiSound(SFX_OPEN);
        } else {
            pendingBind = false;
            uiDirtyText = true;
            PlayUiSound(SFX_CLOSE);
            SaveStoreState();
        }
        Haptic(0.3f, 0.03f);
        Log("menu %s", open ? "opened" : "closed");
    }

    EnsureUI();
    if (uiCreated && uiRoot) {
        if (open && !wasOpen) {
            ApplyUiScale();
            SetActive(uiRoot, true);
            wasOpen = true;
            uiOpenT = 0.f;
            uiOpenTarget = 1.f;
            uiAnimActive = true;
            uiDirtyLayout = true;
            uiDirtyText = true;
            uiNextColorRefresh = 0.f;
            lastHoverSlot = -2;
            for (auto& h : uiHoverT) h = 0.f;
            for (auto& p : uiPressT) p = 0.f;
            uiPageSlide = 0.f;
            uiCatPulse = 0.6f;
            SyncUiCanvasCamera();
            if (!uiFirstOpenHealed) {
                // First real display: make sure the canvas has the live world camera,
                // texts are tracked by the font, every graphic is dirty and the canvas
                // is flushed. This heals an early-boot text-less UI without reloadui.
                uiFirstOpenHealed = true;
                uiSelfHealPasses = 2;
                uiNextSelfHeal = realNow + 0.20f;
                HealUiGraphics("first-open");
            }
        }
        if (!open && ddOpenSlot >= 0) CloseDropdown(false);
        uiOpenTarget = open ? 1.f : 0.f;
        if (!open && wasOpen) uiAnimActive = true;
    }

    if (!open) {
        dragSliderSlot = -1;
        UpdatePointerLine(Vector3(0, 0, 0), Vector3(0, 0, 0), false, Color(1, 1, 1, 1));
    }
    if (open) UpdateUiAnchor();
    if (open) HandleMenuPointer();
    else {
        UpdatePointerDot(Vector3(0, 0, 0), false, Color(1, 1, 1, 1));
        if (input.clickEdge) HandleWorldClick();
    }

    ModsTick(dt, realDt);
    {
        UM::Store::Tick(realNow);
        static float nextStoreSave = 0.f;
        if (realNow >= nextStoreSave) {
            nextStoreSave = realNow + 3.f;
            if (initialized) SaveStoreState();
        }
    }

    if (!open && searchTyping) CloseSearchKeyboard(false);
    if (uiCreated) {
        bool wantKb = open && (SB::TtsKeyboardOpen() || searchTyping);
        if (wantKb != kbUiShown) SetKeyboardUiVisible(wantKb);
        if (kbUiShown) RefreshKeyboard(realDt);
    }

    if (open && uiCreated) {
        if (uiSelfHealPasses > 0 && realNow >= uiNextSelfHeal) {
            // Two cheap follow-up passes (0.2s and ~0.75s after first open) catch a
            // font atlas / canvas batch that only became available after the first frame.
            uiSelfHealPasses--;
            uiNextSelfHeal = realNow + 0.55f;
            HealUiGraphics(uiSelfHealPasses > 0 ? "delayed-1" : "delayed-2");
        }
        if (uiDirtyLayout) { RefreshLayout(); uiNextColorRefresh = 0.f; }
        if (uiDirtyText) RefreshTexts();
        AnimateUI(realDt);
        RefreshColors(false); // internally throttled; interactions force immediate refresh
        if (showFps && realNow >= nextHeaderRefresh) {
            nextHeaderRefresh = realNow + 1.f;
            uiDirtyText = true;
        }
    } else if (uiCreated && wasOpen) {
        AnimateUI(realDt);
    }

    if (!notif.empty() && realNow >= notifUntil) {
        notif.clear();
        uiDirtyText = true;
        uiNextColorRefresh = 0.f;
    }
    inTick = false;
}

void Menu::EnsureRefs(bool force) {
    if (!force && realNow < nextRefScan) return;
    nextRefScan = realNow + 0.4f;
    EnsureCamera();
    if (isGt) ScanGt();
    if (isFg) ScanFg();
    if (isTdib) ScanTdib();
    if (isDumb) ScanDumb();
    if (isKord) ScanKord();
    if (isGeneric) ScanGeneric();
    if (playerGO && (!IsAliveSafe(playerGO) || (playerT && !IsAliveSafe(playerT)))) {
        playerGO = playerT = playerRb = playerCC = nullptr;
        manualPlayer = false;
        hasLastPos = false;
    }
    if (!manualPlayer) {
        bool ok = playerT && playerGO && IsAlive(playerT) && IsAlive(playerGO);
        if (!ok && realNow >= nextAutoPlayerTry) {
            EnsurePlayer(false);
            nextAutoPlayerTry = realNow + 1.2f;
        }
    }
    if (playerGO) {
        if (playerRb && !IsAliveSafe(playerRb)) playerRb = nullptr;
        if (playerCC && !IsAliveSafe(playerCC)) playerCC = nullptr;
        if (!playerRb && cRigidbody) playerRb = GOGetComponent(playerGO, cRigidbody);
        if (!playerCC && cCharacterController) playerCC = GOGetComponent(playerGO, cCharacterController);
        if (isGt && !playerRb) {
            void* gp = GtPlayer();
            if (gp && gtPlayerCls) {
                void* rb = GetInstObject(gp, gtPlayerCls, "<playerRigidBody>k__BackingField");
                if (rb && IsAlive(rb)) playerRb = rb;
            }
        }
        if (isTdib && !playerRb) {
            void* tp = TdibPlayer();
            if (tp && tdibPlayerCls) {
                void* rb = GetInstObject(tp, tdibPlayerCls, "playerRigidBody");
                if (rb && IsAlive(rb)) playerRb = rb;
            }
        }
        if (isDumb && !playerRb) {
            void* dp = DumbPlayer();
            if (dp && IsPlausibleObject(dp) && IsReadableAddress(reinterpret_cast<char*>(dp) + 0x78, sizeof(void*))) {
                void* rb = *reinterpret_cast<void**>(reinterpret_cast<char*>(dp) + 0x78);
                if (rb && IsAlive(rb)) playerRb = rb;
            }
        }
    }
}

void Menu::EnsureCamera() {
    // v5.1.2: always compare against Camera.main so a replaced/switched main camera
    // rebinds both our refs and Canvas.worldCamera (previously early-return kept a
    // stale camera and could leave world-space UGUI untargeted/invisible).
    void* curMain = CamGetMain();
    if (curMain && IsAlive(curMain)) {
        if (curMain != cam || !camT || !IsAlive(camT)) {
            void* prev = cam;
            cam = curMain;
            camT = CompTransform(cam);
            if (cam != prev || !camT) Log("camera resolved: cam=%p tr=%p", cam, camT);
            SyncUiCanvasCamera();
        }
        return;
    }
    if (cam && camT && IsAlive(cam) && IsAlive(camT)) return;
    void* prev = cam;
    cam = nullptr;
    camT = nullptr;
    cam = curMain;
    if (!cam || !IsAlive(cam)) {
        auto v = FindObjectsOfType(cCamera);
        float bestDepth = -1e9f;
        for (void* c : v) {
            if (!c || !IsAlive(c)) continue;
            float depth = Cam_get_depth.valid() ? CallI<float>(Cam_get_depth, c) : 0.f;
            if (!cam || depth > bestDepth) { cam = c; bestDepth = depth; }
        }
    }
    if (cam) camT = CompTransform(cam);
    if (cam != prev) {
        Log("camera resolved: cam=%p tr=%p", cam, camT);
        SyncUiCanvasCamera();
    }
}

void Menu::EnsurePlayer(bool force) {
    if (!camT || !IsAlive(camT)) return;
    if (!force && playerT && playerGO && IsAlive(playerT) && IsAlive(playerGO)) return;
    Vector3 camPos = GetPosition(camT);

    // 0b) The Day It Began: NewGorillaLocomotion.Player._instance owns the tracked Rigidbody.
    if (isTdib) {
        void* tp = TdibPlayer();
        if (tp && tdibPlayerCls) {
            void* go = CompGameObject(tp);
            void* tr = go ? GOTransform(go) : nullptr;
            if (go && tr && IsAlive(go) && IsAlive(tr)) {
                playerGO = go;
                playerT = tr;
                playerRb = GetInstObject(tp, tdibPlayerCls, "playerRigidBody");
                if (!playerRb || !IsAlive(playerRb))
                    playerRb = cRigidbody ? GOGetComponent(go, cRigidbody) : nullptr;
                playerCC = cCharacterController ? GOGetComponent(go, cCharacterController) : nullptr;
                manualPlayer = false;
                hasLastPos = false;
                Log("TDiB player bound: go=%p tr=%p rb=%p name='%s'",
                    playerGO, playerT, playerRb, NameOf(playerGO).c_str());
                return;
            }
        }
    }

    // 0c) Dumb Fun Sandbox: GorillaLocomotion.Player static instance owns the tracked Rigidbody.
    if (isDumb) {
        void* dp = DumbPlayer();
        if (dp) {
            void* go = CompGameObject(dp);
            void* tr = go ? GOTransform(go) : nullptr;
            if (go && tr && IsAlive(go) && IsAlive(tr)) {
                playerGO = go;
                playerT = tr;
                playerRb = (IsReadableAddress(reinterpret_cast<char*>(dp) + 0x78, sizeof(void*)))
                        ? *reinterpret_cast<void**>(reinterpret_cast<char*>(dp) + 0x78) : nullptr;
                if (!playerRb || !IsAlive(playerRb))
                    playerRb = cRigidbody ? GOGetComponent(go, cRigidbody) : nullptr;
                playerCC = cCharacterController ? GOGetComponent(go, cCharacterController) : nullptr;
                manualPlayer = false;
                hasLastPos = false;
                Log("Dumb player bound: go=%p tr=%p rb=%p name='%s'",
                    playerGO, playerT, playerRb, NameOf(playerGO).c_str());
                return;
            }
        }
    }

    // 0d) Kord: GorillaLocomotion.Player owns the local Rigidbody (obfuscated field dci @0x78).
    if (isKord) {
        void* kp = KordPlayer();
        if (kp && kordPlayerCls) {
            void* go = CompGameObject(kp);
            void* tr = go ? GOTransform(go) : nullptr;
            if (go && tr && IsAlive(go) && IsAlive(tr)) {
                playerGO = go;
                playerT = tr;
                playerRb = GetInstObject(kp, kordPlayerCls, "dci");
                if (!playerRb || !IsAlive(playerRb)) {
                    if (IsReadableAddress(reinterpret_cast<char*>(kp) + 0x78, sizeof(void*)))
                        playerRb = *reinterpret_cast<void**>(reinterpret_cast<char*>(kp) + 0x78);
                }
                if (!playerRb || !IsAlive(playerRb))
                    playerRb = cRigidbody ? GOGetComponent(go, cRigidbody) : nullptr;
                playerCC = cCharacterController ? GOGetComponent(go, cCharacterController) : nullptr;
                manualPlayer = false;
                hasLastPos = false;
                Log("Kord player bound: comp=%p go=%p tr=%p rb=%p name='%s'",
                    kp, playerGO, playerT, playerRb, NameOf(playerGO).c_str());
                return;
            }
        }
    }

    // 0) Gorilla Tag: bind the real local GTPlayer (has the tracked rigidbody + movement state).
    if (isGt) {
        void* gp = GtPlayer();
        if (gp && gtPlayerCls) {
            void* go = CompGameObject(gp);
            void* tr = go ? GOTransform(go) : nullptr;
            if (go && tr && IsAlive(go) && IsAlive(tr)) {
                playerGO = go;
                playerT = tr;
                playerRb = GetInstObject(gp, gtPlayerCls, "<playerRigidBody>k__BackingField");
                if (!playerRb || !IsAlive(playerRb))
                    playerRb = cRigidbody ? GOGetComponent(go, cRigidbody) : nullptr;
                playerCC = cCharacterController ? GOGetComponent(go, cCharacterController) : nullptr;
                manualPlayer = false;
                hasLastPos = false;
                Log("GT player bound: go=%p tr=%p rb=%p name='%s'",
                    playerGO, playerT, playerRb, NameOf(playerGO).c_str());
                return;
            }
        }
    }

    // 1) Walk up the camera hierarchy looking for a body component.
    void* cur = camT;
    for (int depth = 0; depth < 7 && cur; depth++) {
        void* cc = cCharacterController ? CompGetComponent(cur, cCharacterController) : nullptr;
        void* rb = cRigidbody ? CompGetComponent(cur, cRigidbody) : nullptr;
        if (cc || rb) {
            playerT = cur;
            playerGO = CompGameObject(cur);
            playerRb = rb;
            playerCC = cc;
            manualPlayer = false;
            hasLastPos = false;
            Log("player auto-bound from camera hierarchy: go=%p rb=%p cc=%p name='%s'",
                playerGO, playerRb, playerCC, NameOf(playerGO).c_str());
            return;
        }
        cur = GetParent(cur);
    }

    // 1b) Generic Unity fallback: look for a plainly-named local player object near the camera.
    if (isGeneric && cTransform) {
        auto trs = FindObjectsOfType(cTransform);
        float best = 6.f;
        void* bestT = nullptr;
        for (void* tr : trs) {
            if (!tr || !IsAlive(tr)) continue;
            void* g = CompGameObject(tr);
            if (!g || !IsAlive(g)) continue;
            std::string nm = NameOf(g);
            for (char& ch : nm) if (ch >= 'A' && ch <= 'Z') ch = (char) (ch - 'A' + 'a');
            bool localName = nm == "player" || nm == "localplayer" || nm == "local player" ||
                             nm.find("localplayer") != std::string::npos ||
                             nm.find("local player") != std::string::npos ||
                             nm.find("local rig") != std::string::npos ||
                             nm.find("localrig") != std::string::npos ||
                             nm.find("player body") != std::string::npos ||
                             nm.find("offline avatar") != std::string::npos ||
                             nm.find("player rig") != std::string::npos;
            if (!localName) continue;
            float d = Distance(GetPosition(tr), camPos);
            if (d < best) { best = d; bestT = tr; }
        }
        if (bestT) {
            void* g = CompGameObject(bestT);
            playerT = bestT;
            playerGO = g;
            playerRb = cRigidbody ? GOGetComponent(g, cRigidbody) : nullptr;
            playerCC = cCharacterController ? GOGetComponent(g, cCharacterController) : nullptr;
            manualPlayer = false;
            hasLastPos = false;
            Log("generic player bound by name (%.2fm): go=%p rb=%p cc=%p name='%s'",
                best, playerGO, playerRb, playerCC, NameOf(playerGO).c_str());
            return;
        }
    }

    // 2) Nearest CharacterController / Rigidbody to the camera.
    float bestDist = 2.6f;
    void* bestComp = nullptr;
    if (cCharacterController) {
        auto v = FindObjectsOfType(cCharacterController);
        for (void* o : v) {
            if (!o || !IsAlive(o)) continue;
            void* t = CompTransform(o);
            if (!t) continue;
            float d = Distance(GetPosition(t), camPos);
            if (d < bestDist) { bestDist = d; bestComp = o; }
        }
    }
    if (cRigidbody) {
        auto v = FindObjectsOfType(cRigidbody);
        for (void* o : v) {
            if (!o || !IsAlive(o)) continue;
            void* t = CompTransform(o);
            if (!t) continue;
            float d = Distance(GetPosition(t), camPos);
            if (d < bestDist - 0.05f) { bestDist = d; bestComp = o; }
        }
    }
    if (bestComp) {
        BindPlayerToComponent(bestComp);
        manualPlayer = false;
        hasLastPos = false;
        Log("player auto-bound (nearest %.2fm): go=%p rb=%p cc=%p name='%s'",
            bestDist, playerGO, playerRb, playerCC, NameOf(playerGO).c_str());
    }
}

void Menu::BindPlayerToComponent(void* comp) {
    if (!comp) return;
    void* t = CompTransform(comp);
    void* go = CompGameObject(comp);
    if (!t || !go) return;
    playerT = t;
    playerGO = go;
    playerRb = nullptr;
    playerCC = nullptr;
    if (cRigidbody) {
        void* rb = CompGetComponent(comp, cRigidbody);
        if (!rb) rb = GOGetComponent(go, cRigidbody);
        playerRb = rb;
    }
    if (cCharacterController) {
        void* cc = CompGetComponent(comp, cCharacterController);
        if (!cc) cc = GOGetComponent(go, cCharacterController);
        playerCC = cc;
    }
    hasLastPos = false;
}

void Menu::BindPlayerFromCollider(void* collider) {
    if (!collider) return;
    void* rb = ColGetAttachedRigidbody(collider);
    if (rb) {
        BindPlayerToComponent(rb);
    } else {
        // Walk up a few parents to find a body component on this collider's hierarchy.
        void* t = CompTransform(collider);
        bool found = false;
        for (int i = 0; i < 5 && t; i++) {
            void* cc = cCharacterController ? CompGetComponent(t, cCharacterController) : nullptr;
            void* crb = cRigidbody ? CompGetComponent(t, cRigidbody) : nullptr;
            if (cc || crb) {
                playerT = t;
                playerGO = CompGameObject(t);
                playerCC = cc;
                playerRb = crb;
                found = true;
                break;
            }
            t = GetParent(t);
        }
        if (!found) BindPlayerToComponent(collider);
    }
    manualPlayer = true;
    pendingBind = false;
    hasLastPos = false;
    uiDirtyText = true;
    Notify("Player bound: " + NameOf(playerGO), 3.f);
    Log("player bound manually: go=%p rb=%p cc=%p name='%s'",
        playerGO, playerRb, playerCC, NameOf(playerGO).c_str());
}

void Menu::BindPlayerNearest() {
    if (!camT || !IsAlive(camT)) { Notify("No camera found", 2.f); return; }
    Vector3 camPos = GetPosition(camT);
    float bestDist = 12.f;
    void* bestComp = nullptr;
    if (cCharacterController) {
        for (void* o : FindObjectsOfType(cCharacterController)) {
            if (!o || !IsAlive(o)) continue;
            void* t = CompTransform(o);
            if (!t) continue;
            float d = Distance(GetPosition(t), camPos);
            if (d < bestDist) { bestDist = d; bestComp = o; }
        }
    }
    if (cRigidbody) {
        for (void* o : FindObjectsOfType(cRigidbody)) {
            if (!o || !IsAlive(o)) continue;
            void* t = CompTransform(o);
            if (!t) continue;
            float d = Distance(GetPosition(t), camPos);
            if (d < bestDist - 0.05f) { bestDist = d; bestComp = o; }
        }
    }
    if (bestComp) {
        BindPlayerToComponent(bestComp);
        manualPlayer = true;
        hasLastPos = false;
        uiDirtyText = true;
        Notify("Player set (nearest " + std::to_string((int) bestDist) + "m): " + NameOf(playerGO), 3.f);
    } else {
        Notify("No player body within 12m", 2.f);
    }
}

bool Menu::IsPlayerObject(void* go) {
    if (!go) return false;
    void* rgo = nullptr;
    if (isGt) {
        void* rig = GtLocalRig();
        if (rig && IsAlive(rig)) rgo = CompGameObject(rig);
    }
    if (isTdib) {
        void* rig = TdibLocalRig();
        if (rig && IsAlive(rig)) rgo = CompGameObject(rig);
    }
    if (isDumb) {
        void* dp = DumbPlayer();
        if (dp && IsAlive(dp)) rgo = CompGameObject(dp);
    }
    if (isKord) {
        void* av = KordLocalAvatar();
        if (av && IsAlive(av)) rgo = CompGameObject(av);
    }
    if (playerGO && go == playerGO) return true;
    if (rgo && go == rgo) return true;
    if (!playerGO && !rgo) return false;
    void* t = GOTransform(go);
    for (int i = 0; i < 8 && t; i++) {
        void* g = CompGameObject(t);
        if (g && (g == playerGO || g == rgo)) return true;
        t = GetParent(t);
    }
    return false;
}

Vector3 Menu::PlayerPos() {
    if (playerT && IsAlive(playerT)) return GetPosition(playerT);
    if (playerRb && IsAlive(playerRb)) return RBGetPosition(playerRb);
    return Vector3(0, 0, 0);
}

void Menu::SetPlayerPos(Vector3 p) {
    if (playerT && IsAlive(playerT)) SetPosition(playerT, p);
    if (playerRb && IsAlive(playerRb)) RBSetPosition(playerRb, p);
}

void Menu::ZeroPlayerVelocity() {
    if (playerRb && IsAlive(playerRb)) {
        RBSetVelocity(playerRb, Vector3(0, 0, 0));
        if (RB_set_angularVelocity.valid()) RBSetAngularVelocity(playerRb, Vector3(0, 0, 0));
    }
}

Ray Menu::CamRay() {
    Ray r{};
    if (camT && IsAlive(camT)) {
        r.origin = GetPosition(camT);
        r.direction = GetForward(camT);
    } else {
        r.direction = Vector3(0, 0, 1);
    }
    return r;
}

static int ScoreRightHandName(const std::string& raw, float dist) {
    std::string low = raw;
    for (char& ch : low) if (ch >= 'A' && ch <= 'Z') ch = (char) (ch - 'A' + 'a');
    if (low.empty()) return -1000000;
    bool right = low.find("right") != std::string::npos || low.find("_r") != std::string::npos ||
                 low.find(".r") != std::string::npos || low == "rhand" || low == "handr";
    bool handy = low.find("hand") != std::string::npos || low.find("controller") != std::string::npos ||
                 low.find("pointer") != std::string::npos || low.find("palm") != std::string::npos;
    if (!right || !handy) return -1000000;
    if (low.find("left") != std::string::npos) return -1000000;
    int score = 100;
    if (low.find("controller") != std::string::npos) score += 40;
    if (low == "righthand controller" || low == "right hand controller" || low == "rightcontroller" ||
        low == "right controller")
        score += 60;
    if (low.find("attach") != std::string::npos || low.find("model") != std::string::npos ||
        low.find("mesh") != std::string::npos || low.find("visual") != std::string::npos)
        score -= 80;
    if (low.find("hand") != std::string::npos) score += 20;
    return score - (int) (dist * 25.f);
}

void Menu::SetAimHand(void* tr) {
    if (aimHandHandle && UR::api.gchandle_free) UR::api.gchandle_free(aimHandHandle);
    aimHandHandle = 0;
    aimHandT = tr;
    if (!tr) return;
    // Root the cached hand transform with a GC handle.  Without it the managed
    // Transform can be collected after a scene load while aimHandT still points at
    // freed memory, which crashed Animal Company inside Transform.get_position.
    if (UR::api.gchandle_new) {
        aimHandHandle = UR::api.gchandle_new(tr, false);
        if (aimHandHandle && UR::api.gchandle_get_target) {
            void* rooted = UR::api.gchandle_get_target(aimHandHandle);
            if (rooted) aimHandT = rooted;
        }
    }
}

void Menu::RefreshAimHand() {
    if (!camT || !IsAlive(camT)) { SetAimHand(nullptr); return; }
    Vector3 camPosNow = GetPosition(camT);
    // The local tracked controller always sits within arm's reach of the head camera.
    // Drop stale/wrong-rig cache entries (the previous bug picked a hand 3m+ away).
    if (aimHandT) {
        if (!IsAlive(aimHandT) || Distance(GetPosition(aimHandT), camPosNow) > 1.35f) SetAimHand(nullptr);
    }
    if (aimHandT) return;
    if (realNow < nextAimHandScanAt) return;
    nextAimHandScanAt = realNow + 0.45f;
    if (!camT || !IsAlive(camT)) return;
    Vector3 camPos = GetPosition(camT);

    // 1) Player-manager / player hand fields (e.g. FearingGorilla PlayerManager.rightHandTransform).
    auto readHand = [](void* cls, void* inst) -> void* {
        if (!cls || !inst) return nullptr;
        void* f = FindField(cls, "rightHandTransform");
        if (!f) return nullptr;
        void* tr = nullptr;
        GetInstanceFieldRaw(inst, f, &tr, sizeof(tr));
        return (tr && IsAlive(tr)) ? tr : nullptr;
    };
    void* found = nullptr;
    if (isFg) {
        void* pm = FindClass("", "PlayerManager");
        if (pm) {
            const char* statics[] = {"bubb", "instance", "Instance"};
            for (const char* sn : statics) {
                if (found) break;
                void* sf = FindField(pm, sn);
                if (!sf) continue;
                void* inst = nullptr;
                GetStaticFieldRaw(sf, &inst, sizeof(inst));
                if (!inst) continue;
                found = readHand(pm, inst);
                if (!found) {
                    void* bf = FindField(pm, "bubc");
                    void* player = nullptr;
                    if (bf) GetInstanceFieldRaw(inst, bf, &player, sizeof(player));
                    if (player) {
                        void* pcls = FindClass("FearingGorilla.Locomotion", "Player");
                        found = readHand(pcls, player);
                    }
                }
            }
            if (!found) {
                auto arr = FindObjectsOfType(pm);
                for (void* inst : arr) { found = readHand(pm, inst); if (found) break; }
            }
        }
        if (!found) {
            void* pcls = FindClass("FearingGorilla.Locomotion", "Player");
            if (pcls) {
                void* sf = FindField(pcls, "bwvt");
                void* inst = nullptr;
                if (sf) GetStaticFieldRaw(sf, &inst, sizeof(inst));
                if (inst) found = readHand(pcls, inst);
                if (!found) {
                    auto arr = FindObjectsOfType(pcls);
                    for (void* o : arr) { found = readHand(pcls, o); if (found) break; }
                }
            }
        }
    }
    if (!found && isGt) {
        // Gorilla Tag: GorillaTagger._instance holds leftHandTransform / rightHandTransform.
        void* tag = GtTagger();
        if (tag && gtTaggerCls) {
            void* tr = GetInstObject(tag, gtTaggerCls, "rightHandTransform");
            if (tr && IsAlive(tr) && Distance(GetPosition(tr), camPos) <= 1.6f) found = tr;
        }
    }
    if (!found && isTdib) {
        // The Day It Began: Player.rightHandTransform, else PhotonVRManager.RightHand,
        // else the local ApeHandRig right IK target.
        void* tp = TdibPlayer();
        if (tp && tdibPlayerCls) {
            void* tr = GetInstObject(tp, tdibPlayerCls, "rightHandTransform");
            if (tr && IsAlive(tr) && Distance(GetPosition(tr), camPos) <= 1.7f) found = tr;
        }
        if (!found) {
            void* mgr = TdibManager();
            if (mgr && tdibMgrCls) {
                void* tr = GetInstObject(mgr, tdibMgrCls, "RightHand");
                if (tr && IsAlive(tr) && Distance(GetPosition(tr), camPos) <= 1.7f) found = tr;
            }
        }
        if (!found) {
            void* rig = TdibLocalRig();
            if (rig && tdibRigCls) {
                void* tr = GetInstObject(rig, tdibRigCls, "rightIKTarget");
                if (tr && IsAlive(tr) && Distance(GetPosition(tr), camPos) <= 1.7f) found = tr;
            }
        }
    }
    if (!found && isDumb) {
        // Dumb Fun Sandbox: GorillaLocomotion.Player right-hand transform (+0x40).
        void* dp = DumbPlayer();
        if (dp && IsPlausibleObject(dp) && IsReadableAddress(reinterpret_cast<char*>(dp) + 0x40, sizeof(void*))) {
            void* tr = *reinterpret_cast<void**>(reinterpret_cast<char*>(dp) + 0x40);
            if (tr && IsAlive(tr) && Distance(GetPosition(tr), camPos) <= 1.7f) found = tr;
        }
    }
    if (!found && isKord) {
        // Kord: GorillaLocomotion.Player.rightHandTransform (live field @0x40).
        void* kp = KordPlayer();
        if (kp && kordPlayerCls) {
            void* tr = GetInstObject(kp, kordPlayerCls, "rightHandTransform");
            if (tr && IsAlive(tr) && Distance(GetPosition(tr), camPos) <= 1.7f) found = tr;
        }
    }
    if (!found && isAc) {
        // Animal Company: PlayerController._controllerTransformRight is the local
        // right controller. Newer builds renamed GorillaMovement -> GorillaLocomotion
        // and keep rightHandTransform on that component.
        if (!acPlayerCls) ScanAc();
        void* pc = AcLocalPlayer();
        if (pc && acPlayerCls) {
            static const char* kPcHandFields[] = {"_controllerTransformRight", "_handTransformRight", nullptr};
            for (int i = 0; kPcHandFields[i] && !found; i++) {
                void* tr = GetInstObject(pc, acPlayerCls, kPcHandFields[i]);
                if (tr && IsAlive(tr) && Distance(GetPosition(tr), camPos) <= 1.35f) found = tr;
            }
            if (!found) {
                void* mv = AcResolveMovement(pc);
                if (mv && acMoveCls) {
                    static const char* kMvHandFields[] = {"rightHandTransform", "rightHandFollower", nullptr};
                    for (int i = 0; kMvHandFields[i] && !found; i++) {
                        void* tr = GetInstObject(mv, acMoveCls, kMvHandFields[i]);
                        if (tr && IsAlive(tr) && Distance(GetPosition(tr), camPos) <= 1.35f) found = tr;
                    }
                }
            }
        }
    }
    // 2) Generic fallback: nearest plausible right-hand/controller transform to the camera.
    // This scans every Transform in the scene, so in known games (where the hand
    // should resolve from a field/tagger above) throttle it hard and only use it
    // as a fallback when the specific lookups keep failing.
    if (found && Distance(GetPosition(found), camPos) > 1.35f) found = nullptr;
    if (!found && cTransform) {
        static float nextGenericHandScan = 0.f;
        if (isGeneric || realNow >= nextGenericHandScan) {
            nextGenericHandScan = realNow + (isGeneric ? 0.5f : 2.5f);
            float best = -1e9f;
            auto trs = FindObjectsOfType(cTransform);
            for (void* t : trs) {
                if (!t || !IsAlive(t)) continue;
                std::string nm = NameOf(CompGameObject(t));
                float d = Distance(GetPosition(t), camPos);
                if (d > 1.35f) continue;
                int sc = ScoreRightHandName(nm, d);
                if (sc < -10000) continue;
                if (sc > best) { best = (float) sc; found = t; }
            }
        }
    }
    if (found) {
        SetAimHand(found);
        Vector3 p = GetPosition(found), fw = GetForward(found);
        Log("aim hand: '%s' tr=%p pos=(%.2f,%.2f,%.2f) fwd=(%.2f,%.2f,%.2f)",
            NameOf(CompGameObject(found)).c_str(), found, p.x, p.y, p.z, fw.x, fw.y, fw.z);
    }
}

void Menu::UpdateInput() {
    InputState& in = input;
    in.toggleEdge = in.clickEdge = false;
    in.keyToggleEdge = false;
    inputLeftGrip = false;

    bool xr = false;
    if (hasXR && camT) {
        if (xrUsePoller) {
            // Unity 6 / OpenXR path: the legacy XR feature icalls are gone, so read the
            // game's ControllerInputPoller (XRNode: LeftHand=4, RightHand=5, Head=3).
            xr = true;
            in.xrActive = true;
            in.rightTrigger = XRNodeFloat(CIP_TriggerFloat, 5) > 0.45f;
            // B (right secondary) is kept distinct from the menu toggle.
            in.rightSecondary = CIP_SecondaryButtonPress.valid() ? XRNodeBool(CIP_SecondaryButtonPress, 5)
                                                                 : false;
            in.rightGrip = XRNodeFloat(CIP_GripFloat, 5) > 0.5f ||
                           (CIP_GetGrab.valid() && XRNodeBool(CIP_GetGrab, 5));
            inputLeftGrip = XRNodeFloat(CIP_GripFloat, 4) > 0.5f ||
                            (CIP_GetGrab.valid() && XRNodeBool(CIP_GetGrab, 4));
            Vector2 v{};
            v = XRNodeVec2(CIP_Primary2DAxis, 5);
            in.rightStick = (std::fabs(v.x) > 0.02f || std::fabs(v.y) > 0.02f) ? v : Vector2(0, 0);
            in.leftTrigger = XRNodeFloat(CIP_TriggerFloat, 4) > 0.45f;
            // Menu toggle is Y on the LEFT controller (secondary button, XRNode.LeftHand=4).
            // Fall back to the left primary button only if the secondary method is absent.
            in.leftSecondary = CIP_SecondaryButtonPress.valid() ? XRNodeBool(CIP_SecondaryButtonPress, 4)
                              : (CIP_PrimaryButtonPress.valid() ? XRNodeBool(CIP_PrimaryButtonPress, 4)
                                                                : false);
            v = XRNodeVec2(CIP_Primary2DAxis, 4);
            in.leftStick = (std::fabs(v.x) > 0.02f || std::fabs(v.y) > 0.02f) ? v : Vector2(0, 0);
            in.mouseLeft = in.mouseRight = false;

            in.hasRay = false;
            if (aimHandT && IsAlive(aimHandT)) {
                Vector3 o = GetPosition(aimHandT);
                // Gorilla Tag's right-hand controller transform is the OpenXR grip pose.
                // Measured live while aiming at the menu: +X points out the back of the
                // hand, -X out of the palm, +Z is up along the handle, and -Y (Up) is
                // the forward pointing axis toward the panel. The controller's real aim
                // pose is pitched ~24 degrees up from -Y toward +Z (the OpenXR grip to
                // aim-pose offset), which matches the camera-forward calibration vector
                // (-Y + 0.44*+Z). ±X sent the pointer out the palm/back of the hand and
                // ±Z sent it out the side.
                Vector3 d = Normalized(isGt ? (-GetUp(aimHandT) + GetForward(aimHandT) * 0.44f)
                                             : GetForward(aimHandT));
                if (Length(d) > 0.5f) {
                    in.ray.origin = o;
                    in.ray.direction = d;
                    in.hasRay = true;
                }
            }
            if (!in.hasRay && CIP_DevicePosition.valid() && CIP_DeviceRotation.valid()) {
                // Reconstruct the right-hand world pose from the poller poses around the camera.
                // Both poses are in tracking space, so map them through camQ * inverse(headRot)
                // first; the old camQ-only mapping was wrong whenever the head was turned.
                Vector3 rp = XRNodeVec3(CIP_DevicePosition, 5);
                Vector3 hp = XRNodeVec3(CIP_DevicePosition, 3);
                Quaternion rq = XRNodeQuat(CIP_DeviceRotation, 5);
                Quaternion hq = XRNodeQuat(CIP_DeviceRotation, 3);
                if (Length(rp) > 0.01f && Length(rp) < 5.f && Length(hp) < 5.f &&
                    (hq.x * hq.x + hq.y * hq.y + hq.z * hq.z + hq.w * hq.w) > 0.25f) {
                    Quaternion camQ = GetRotation(camT);
                    Quaternion trackToWorld = Mul(camQ, Inv(hq));
                    Vector3 origin = GetPosition(camT) + Rotate(trackToWorld, rp - hp);
                    Quaternion wq = Mul(trackToWorld, rq);
                    Vector3 d = Normalized(Rotate(wq, isGt ? Normalized(Vector3(0, -1, 0.44f))
                                                            : Vector3(0, 0, 1)));
                    if (Length(d) > 0.5f) {
                        in.ray.origin = origin;
                        in.ray.direction = d;
                        in.hasRay = true;
                    }
                }
            }
            if (!in.hasRay) {
                in.ray = CamRay();
                in.hasRay = true;
            }
        } else {
            XRDevice rd = GetXRDevice(5);
            XRDevice ld = GetXRDevice(4);
            if (rd.deviceId != 0) {
                xr = true;
                in.xrActive = true;
                bool b = false;
                Vector2 v{};
                in.rightTrigger = XRTryBool(rd.deviceId, PinnedString("TriggerButton"), b) ? b : false;
                // Menu toggle is Y on the left controller (SecondaryButton); A/B stay free.
                in.rightSecondary = XRTryBool(rd.deviceId, PinnedString("SecondaryButton"), b) ? b : false;
                in.rightGrip = XRTryBool(rd.deviceId, PinnedString("GripButton"), b) ? b : false;
                in.rightStick = XRTryVec2(rd.deviceId, PinnedString("Primary2DAxis"), v) ? v : Vector2(0, 0);
                if (ld.deviceId != 0) {
                    in.leftTrigger = XRTryBool(ld.deviceId, PinnedString("TriggerButton"), b) ? b : false;
                    in.leftSecondary = XRTryBool(ld.deviceId, PinnedString("SecondaryButton"), b) ? b : false;
                    in.leftStick = XRTryVec2(ld.deviceId, PinnedString("Primary2DAxis"), v) ? v : Vector2(0, 0);
                    bool lg = false;
                    inputLeftGrip = XRTryBool(ld.deviceId, PinnedString("GripButton"), lg) ? lg : false;
                } else {
                    in.leftTrigger = false;
                    in.leftSecondary = false;
                    in.leftStick = Vector2(0, 0);
                    inputLeftGrip = false;
                }
                in.mouseLeft = in.mouseRight = false;

                // Aim with the right controller transform; fall back to head gaze.
                in.hasRay = false;
                if (aimHandT && IsAlive(aimHandT)) {
                    Vector3 o = GetPosition(aimHandT);
                    Vector3 d = Normalized(isGt ? (-GetUp(aimHandT) + GetForward(aimHandT) * 0.44f)
                                                 : GetForward(aimHandT));
                    if (Length(d) > 0.5f) {
                        in.ray.origin = o;
                        in.ray.direction = d;
                        in.hasRay = true;
                    }
                }
                if (!in.hasRay) {
                    in.ray = CamRay();
                    in.hasRay = true;
                }
            }
        }
    }

    if (!xr) {
        in.xrActive = false;
        in.hasRay = false;
        in.rightTrigger = in.rightSecondary = in.rightGrip = in.leftTrigger = false;
        in.leftStick = in.rightStick = Vector2(0, 0);
        Vector3 mp{};
        bool hasMouse = InputMousePosition(mp);
        if (hasMouse) {
            in.mouseX = mp.x;
            in.mouseY = mp.y;
            if (cam) {
                Ray r = CamScreenPointToRay(cam, Vector3(mp.x, mp.y, 0.f));
                if (Length(r.direction) > 0.01f) {
                    in.ray = r;
                    in.hasRay = true;
                }
            }
        }
        bool b = false;
        in.mouseLeft = InputMouseButton(0, 0, b) ? b : false;
        in.mouseRight = InputMouseButton(1, 0, b) ? b : false;
        bool yKey = false;
        in.leftSecondary = InputKey(121, Input_GetKey, yKey) && yKey; // Y key (desktop)
        if (InputKey(282, Input_GetKeyDown, b) && b) in.keyToggleEdge = true; // F1
        if (!in.hasRay) {
            in.ray = CamRay();
            in.hasRay = true;
        }
    }

    in.rightTriggerEdge = in.rightTrigger && !in.rightTriggerPrev;
    in.rightTriggerPrev = in.rightTrigger;
    in.rightSecondaryEdge = in.rightSecondary && !in.rightSecondaryPrev;
    in.rightSecondaryPrev = in.rightSecondary;
    in.leftSecondaryEdge = in.leftSecondary && !in.leftSecondaryPrev;
    in.leftSecondaryPrev = in.leftSecondary;
    in.mouseLeftEdge = in.mouseLeft && !in.mouseLeftPrev;
    in.mouseLeftPrev = in.mouseLeft;
    in.mouseRightEdge = in.mouseRight && !in.mouseRightPrev;
    in.mouseRightPrev = in.mouseRight;

    if (in.xrActive) {
        in.clickEdge = in.rightTriggerEdge;
        in.clickHeld = in.rightTrigger;
        // Open/close on Y (left controller secondary button) only.
        in.toggleEdge = in.leftSecondaryEdge;
    } else {
        in.clickEdge = in.mouseLeftEdge;
        in.clickHeld = in.mouseLeft;
        // Desktop: Y key, F1, or right mouse button toggles the menu.
        in.toggleEdge = in.leftSecondaryEdge || in.mouseRightEdge || in.keyToggleEdge;
    }
}

void Menu::Notify(const std::string& s, float seconds) {
    notif = s;
    notifUntil = realNow + seconds;
    uiToastT = 0.f;
    uiDirtyText = true;
    uiNextColorRefresh = 0.f;
    PlayUiSound(SFX_NOTIFY, 0.55f);
    Log("notify: %s", s.c_str());
}

void Menu::Haptic(float amp, float dur) {
    if (!haptics || !input.xrActive) return;
    if (xrUsePoller || !xrHaptic) {
        // Unity 6 / OpenXR: OVRInput.SetControllerVibration(frequency, amplitude, Controller.RTouch=2)
        if (OVRInput_SetControllerVibration.valid()) {
            float a = amp < 0.f ? 0.f : (amp > 1.f ? 1.f : amp);
            CallS<void>(OVRInput_SetControllerVibration, 0.6f, a, 2);
        }
        return;
    }
    if (!xrHaptic) return;
    XRDevice rd = GetXRDevice(5);
    if (rd.deviceId != 0) xrHaptic(rd.deviceId, 0, amp, dur);
}

bool Menu::RaycastWorld(Ray r, RaycastHit& hit) {
    return PhysicsRaycast(r.origin, r.direction, hit, 500.f, -5, 1);
}

void* Menu::FindObjectFromInstanceId(int id) {
    using Fn = void* (*)(int);
    static Fn fn = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        if (api.resolve_icall) fn = reinterpret_cast<Fn>(SafeResolveIcall("UnityEngine.Object::FindObjectFromInstanceID"));
        if (!fn) Log("FindObjectFromInstanceID icall unavailable");
    }
    if (!fn || id == 0) return nullptr;
    return fn(id);
}

void* Menu::ColliderFromHit(const RaycastHit& hit) {
    if (hit.colliderInstanceId != 0) {
        void* o = FindObjectFromInstanceId(hit.colliderInstanceId);
        if (o && CompTransform(o)) return o;
    }
    auto cols = PhysicsOverlapSphere(hit.point, 0.35f);
    if (!cols.empty()) return cols[0];
    static int missLogs = 0;
    if (missLogs++ < 6)
        Log("ColliderFromHit miss id=%d point=(%.2f,%.2f,%.2f) hitDist=%.2f",
            hit.colliderInstanceId, hit.point.x, hit.point.y, hit.point.z, hit.distance);
    return nullptr;
}

bool Menu::IsOurObject(void* go) {
    if (!go) return false;
    std::string n = NameOf(go);
    return n.rfind("IIUni", 0) == 0;
}

// v4.2 curation: keep only the requested feature set.
//  - Cat 3 is Cosmetics (cos_* only): all local gun mods are removed.
//  - Emotes are removed entirely.
//  - Cat 11 keeps network pranks (troll_net_*) plus the universal lag mods (lag_*).
//  - Client-side monster spawners (gunmonster / monster_*) are removed everywhere.
static bool IsModIdAllowed(int cat, const char* id) {
    if (!id || !*id) return false;
    if (strcmp(id, "gunmonster") == 0 || strncmp(id, "monster_", 8) == 0) return false;
    if (cat == 3) return strncmp(id, "cos_", 4) == 0;
    if (cat == 11) return strncmp(id, "troll_net_", 10) == 0 || strncmp(id, "lag_", 4) == 0;
    return true;
}

Mod* Menu::AddMod(int cat, const char* id, const char* label, ModType type,
                  std::function<void(bool)> onToggle, std::function<void()> onAction,
                  std::function<void(int)> onCycle, std::initializer_list<const char*> values,
                  bool danger, std::function<void(float)> onTick, const char* desc) {
    if (cat < 0 || cat >= (int) cats.size()) return nullptr;
    if (!IsModIdAllowed(cat, id)) return nullptr;
    Mod m;
    m.id = id;
    m.label = label;
    m.type = type;
    m.onToggle = std::move(onToggle);
    m.onAction = std::move(onAction);
    m.onCycle = std::move(onCycle);
    m.onTick = std::move(onTick);
    m.danger = danger;
    for (const char* v : values) m.values.emplace_back(v);
    if (desc && *desc) {
        m.desc = desc;
    } else {
        const char* kind = type == ModType::Toggle ? "Toggle" : (type == ModType::Cycle ? "Cycle" : (type == ModType::Slider ? "Slider" : "Action"));
        m.desc = std::string(cats[cat].name) + " · " + kind + " — " + label + ".";
        if (type == ModType::Toggle) m.desc += " Turns this feature on or off.";
        if (type == ModType::Cycle && !m.values.empty()) {
            m.desc += " Options: ";
            for (size_t i = 0; i < m.values.size(); i++) { if (i) m.desc += " / "; m.desc += m.values[i]; }
            m.desc += ".";
        }
        if (type == ModType::Action) m.desc += " Runs once when selected.";
    }
    cats[cat].mods.push_back(std::move(m));
    return &cats[cat].mods.back();
}

Mod* Menu::AddSlider(int cat, const char* id, const char* label, float mn, float mx, float step, float def,
                     std::function<void(float)> onSlide, const char* unit, int decimals, const char* desc) {
    if (cat < 0 || cat >= (int) cats.size()) return nullptr;
    if (!IsModIdAllowed(cat, id)) return nullptr;
    Mod m;
    m.id = id;
    m.label = label;
    m.type = ModType::Slider;
    m.sliderMin = mn;
    m.sliderMax = mx;
    m.sliderStep = step > 0.f ? step : (mx - mn) / 100.f;
    m.sliderDefault = def < mn ? mn : (def > mx ? mx : def);
    m.sliderVal = m.sliderDefault;
    m.sliderDecimals = decimals;
    m.sliderUnit = unit ? unit : "";
    m.onSlide = std::move(onSlide);
    if (desc && *desc) {
        m.desc = desc;
    } else {
        char buf[96];
        snprintf(buf, sizeof(buf), " (%.3g to %.3g%s)", mn, mx, unit ? unit : "");
        m.desc = std::string(cats[cat].name) + " · Slider — " + label + ": drag to adjust" + buf + ".";
    }
    cats[cat].mods.push_back(std::move(m));
    return &cats[cat].mods.back();
}

Mod* Menu::FindMod(const char* id) {
    for (auto& c : cats)
        for (auto& m : c.mods)
            if (m.id == id) return &m;
    return nullptr;
}

std::string Menu::ModDesc(const Mod& m) const {
    std::string d = m.desc.empty() ? m.label : m.desc;
    if (m.type == ModType::Toggle) {
        d += m.enabled ? "  [ON]" : "  [OFF]";
    } else if (m.type == ModType::Cycle) {
        if (!m.values.empty()) {
            int i = m.cycleIndex;
            if (i < 0) i = 0;
            if (i >= (int) m.values.size()) i = (int) m.values.size() - 1;
            d += "  [" + m.values[i] + "]";
        }
    } else if (m.type == ModType::Slider) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%.*f%s", m.sliderDecimals, m.sliderVal, m.sliderUnit.c_str());
        d += std::string("  [") + buf + "]";
    }
    return d;
}

void Menu::SetModDesc(const char* id, const char* desc) {
    if (!id || !desc) return;
    Mod* m = FindMod(id);
    if (m) m->desc = desc;
}

void Menu::ApplyBuiltinDescriptions() {
    static const struct { const char* id; const char* d; } kDesc[] = {
            {"noclip", "Hold right trigger (menu closed) while Noclip is on to pass through walls, floors and props. Disables your local body, head and hand colliders plus CharacterControllers/Rigidbodies, and restores them when you release the trigger."},
            {"longarms", "Stretches both arms to 3x reach with visible hand proxies. Grab and climb from far away in GT and FG."},
            {"fly", "Free-fly with the sticks: left stick moves, right stick up/down. Fly Mode switches between Normal, Smooth (velocity), Trigger Boost, 3D Look Flight and Glide. Collisions still apply unless Noclip is active and right trigger is held."},
            {"speed", "Multiplies movement speed. Very high values can trigger anti-cheat in public lobbies."},
            {"jump", "Multiplies jump power."},
            {"esp", "Highlights other players with a through-wall whole-body cham material plus distance markers. Your own first-person body is never chammed."},
            {"tracers", "Draws through-wall lines from your camera to every player."},
            {"esp_self", "Also add markers/tracers for your own rig (body chams are skipped so your view stays clear)."},
            {"esp_color", "Distance gradient, fixed palette, or animated rainbow colors for ESP."},
            {"esprange", "Maximum distance at which players are highlighted."},
            {"espsize", "Scale of the floating ESP markers."},
            {"espalpha", "Opacity of the player chams. Lower values are more see-through."},
            {"lights", "Disables scene lighting for a flat, bright view."},
            {"fov", "Changes the camera field of view."},
            {"farclip", "Extends the camera far clip plane so distant geometry stays visible."},
            {"fog", "Disables distance fog."},
            {"timescale", "Changes game time scale: slow motion, pause, or speed up."},
            {"gravity", "Changes world gravity."},
            {"freeze", "Freezes your player in place."},
            {"invisible", "Hides your own rig renderers from your view."},
            {"lowgrav", "Lowers gravity for floaty jumps."},
            {"bigplayers", "Scales all players up."},
            {"smallplayers", "Scales all players down."},
            {"shadows", "Toggles real-time shadows."},
            {"antialias", "Toggles MSAA anti-aliasing."},
            {"fps", "Shows a frames-per-second counter."},
            {"unlockfps", "Removes the frame rate cap."},
            {"batterysaver", "Caps frame rate to save battery."},
            {"resetall", "Turns every mod off and restores all original game values."},
            {"panic", "Immediately disables the menu and all active mods."},
            {"rejoin", "Reconnects to the current room."},
            {"disconnect", "Leaves the current room."},
    };
    for (auto& e : kDesc) SetModDesc(e.id, e.d);
}

void Menu::ActivateMod(Mod& m) {
    if (m.type == ModType::Toggle) {
        m.enabled = !m.enabled;
        if (m.onToggle) m.onToggle(m.enabled);
    } else if (m.type == ModType::Cycle) {
        if (!m.values.empty()) {
            m.cycleIndex = (m.cycleIndex + 1) % (int) m.values.size();
            if (m.onCycle) m.onCycle(m.cycleIndex);
        }
    } else {
        if (m.onAction) m.onAction();
    }
    {
        int foundCat = -1;
        for (int c = 0; c < (int) cats.size() && c < MAX_CATS && foundCat < 0; c++) {
            for (auto& mm : cats[(size_t) c].mods) {
                if (&mm == &m) { foundCat = c; break; }
            }
        }
        if (foundCat >= 0) RecordRecentMod(foundCat, m.id);
        if (IsPersistedSettingId(m.id)) SaveStoreState();
    }
    uiDirtyText = true;
}

void Menu::RestoreEngineOverrides() {
    if (timeSliderOn) {
        if (Time_set_timeScale.valid()) SetTimeScale(savedTimeScale);
        timeSliderOn = false;
    }
    if (gravitySliderOn) {
        PhysSetGravity(savedGravity);
        gravitySliderOn = false;
    }
    if (fixedDtSliderOn) {
        if (Time_set_fixedDeltaTime.valid()) SetFixedDelta(savedFixedDtVal);
        fixedDtSliderOn = false;
    }
    if (fovSliderOn) {
        if (fovCam && IsAlive(fovCam) && Cam_set_fieldOfView.valid())
            CallI<float>(Cam_set_fieldOfView, fovCam, savedFovVal);
        fovSliderOn = false;
        fovCam = nullptr;
        baseFovSet = false;
    }
    if (farSliderOn) {
        if (farCam && IsAlive(farCam) && Cam_set_farClipPlane.valid())
            CallI<float>(Cam_set_farClipPlane, farCam, savedFarVal);
        farSliderOn = false;
        farCam = nullptr;
        baseFarSet = false;
    }
    if (nearSliderOn) {
        if (nearCam && IsAlive(nearCam) && Cam_set_nearClipPlane.valid())
            CallI<float>(Cam_set_nearClipPlane, nearCam, savedNearVal);
        nearSliderOn = false;
        nearCam = nullptr;
    }
    if (ambientSliderOn) {
        if (RS_set_ambientIntensity.valid()) CallS<void>(RS_set_ambientIntensity, savedAmbientIntensity);
        ambientSliderOn = false;
    }
    if (fogDensSliderOn) {
        if (RS_set_fogDensity.valid()) CallS<void>(RS_set_fogDensity, savedFogDensity);
        fogDensSliderOn = false;
    }
    if (fogStartSliderOn) {
        if (RS_set_fogStartDistance.valid()) CallS<void>(RS_set_fogStartDistance, savedFogStart);
        fogStartSliderOn = false;
    }
    if (fogEndSliderOn) {
        if (RS_set_fogEndDistance.valid()) CallS<void>(RS_set_fogEndDistance, savedFogEnd);
        fogEndSliderOn = false;
    }
    if (shadowSliderOn) {
        if (URP_set_shadowDistance.valid()) URPSetFloat(URP_set_shadowDistance, savedShadowDist);
        else if (QS_set_shadowDistance.valid()) CallS<void>(QS_set_shadowDistance, savedShadowDist);
        shadowSliderOn = false;
    }
    if (renderScaleSliderOn) {
        if (URP_set_renderScale.valid()) URPSetFloat(URP_set_renderScale, savedRenderScale);
        renderScaleSliderOn = false;
    }
    if (lightSliderOn) {
        if (Light_set_intensity.valid()) {
            for (auto& p : lightBaseIntensity)
                if (p.first && IsAlive(p.first)) CallI<void>(Light_set_intensity, p.first, p.second);
        }
        lightBaseIntensity.clear();
        lightSliderOn = false;
    }
    if (ambientRgbOn) {
        if (RS_set_ambientLight.valid()) CallS<void>(RS_set_ambientLight, savedAmbientLightColor);
        ambientRgbOn = false;
    }
    if (fogRgbOn) {
        if (RS_set_fogColor.valid()) CallS<void>(RS_set_fogColor, savedFogColor);
        fogRgbOn = false;
    }
    if (reflectionSliderOn) {
        if (RS_set_reflectionIntensity.valid()) CallS<void>(RS_set_reflectionIntensity, savedReflectionVal);
        reflectionSliderOn = false;
    }
    if (lightRangeSliderOn) {
        if (Light_set_range.valid()) {
            for (auto& p : lightBaseRange)
                if (p.first && IsAlive(p.first)) CallI<void>(Light_set_range, p.first, p.second);
        }
        lightBaseRange.clear();
        lightRangeSliderOn = false;
    }
    if (lightTintOn) {
        if (Light_set_color.valid()) {
            for (auto& p : lightBaseColor)
                if (p.first && IsAlive(p.first)) CallI<void>(Light_set_color, p.first, p.second);
        }
        lightBaseColor.clear();
        lightTintOn = false;
    }
    ApplyObjectDrag(0.f);
    ApplyObjectMassScale(1.f);
    objSlowFactor = 0.f;
    objSpeedCap = 50.f;
    objAngularDamp = 0.f;
    objLevitateOn = false;
    objGravityOff = false;
    playerGravMult = 1.f;
    ExtraTick(0.016f);
}

void Menu::ResetAllMods() {
    // Stop custom soundboard/mic/server before resetting mod values so the
    // cycle reset below cannot restart mic playback on the first file.
    if (ddOpenSlot >= 0) CloseDropdown(false);
    SB::Reset();
    for (auto& c : cats) {
        for (auto& m : c.mods) {
            if (m.type == ModType::Toggle && m.enabled) {
                m.enabled = false;
                if (m.onToggle) m.onToggle(false);
            } else if (m.type == ModType::Cycle && m.cycleIndex != 0) {
                m.cycleIndex = 0;
                if (m.onCycle) m.onCycle(0);
            } else if (m.type == ModType::Slider && std::fabs(m.sliderVal - m.sliderDefault) > 1e-6f) {
                m.sliderVal = m.sliderDefault;
                if (m.onSlide) m.onSlide(m.sliderVal);
            }
        }
    }
    // v4.3: stop network lag flooding and restore any saved cosmetic state.
    LagReset();
    CosmeticsReset();
    pendingBind = false;
    ReleaseGrab();
    gunMagnetRb = nullptr;
    for (auto& s : gunFrozenList)
        if (s.rb && IsAlive(s.rb)) RBSetIsKinematic(s.rb, s.wasKinematic);
    gunFrozenList.clear();
    ClearFunObjects();
    RestoreAudio();
    if (playerInvisibleOn) TogglePlayerInvisible(false);
    if (nametagsHiddenOn) ToggleNametags(false);
    if (othersHiddenOn) ToggleOtherPlayers(false);
    if (partyLightsOn) TogglePartyLights(false);
    if (rainbowWorldOn) ToggleRainbowWorld(false);
    if (rainbowPlayerOn) ToggleRainbowPlayer(false);
    if (giantObjectsOn) ToggleScaleObjects(true, false);
    if (tinyObjectsOn) ToggleScaleObjects(false, false);
    if (altGravityOn) SetAltGravity(altGravityMode, false);
    if (slowmoOn) { slowmoOn = false; if (baseWorldTimeSet) SetTimeScale(baseWorldTimeScale); }
    if (pauseWorldOn) { pauseWorldOn = false; if (baseWorldTimeSet) SetTimeScale(baseWorldTimeScale); }
    baseWorldTimeSet = false;
    if (antiGravOn) {
        antiGravOn = false;
        if (playerRb && IsAlive(playerRb)) RBSetUseGravity(playerRb, true);
    }
    spinWorldOn = false;
    earthquakeOn = false;
    slowfallOn = false;
    fgHighJumpOn = false;
    fgSprintMult = 1.f;
    fgWalkMult = 1.f;
    fgJumpForceMult = 1.f;
    fgPunchPowerMult = fgPunchRangeMult = fgPunchKnockdownMult = fgPunchLaunchMult = fgPunchVibeMult = 1.f;
    fgOnePunch = false;
    ApplyFgJumpTuning(false);
    fgArmReachMult = 1.f;
    RestoreArmProxy();
    uniArmMult = 1.f;
    DestroyUniversalArmOverlay();
    RestoreUniversalSize();
    StopSoundboardLoop();
    SB::Reset();
    if (isGt) {
        gtStickyOn = gtSlideyOn = gtSwimOn = gtFloatyOn = false;
        gtVeloLimitVal = 1.f;
        gtNeedsApply = false;
        gtInWater = false;
        fgArmReachMult = 1.f;
        ApplyGtTuning();
        ApplyPlayerScale(1.f);
    }
    if (unlockFpsOn || batterySaverOn) {
        unlockFpsOn = batterySaverOn = false;
        AppSetTargetFrameRate(baseAltTargetFps);
        QSSetVSync(baseAltVSync);
    }
    if (fixedDtOn) {
        fixedDtOn = false;
        if (Time_set_fixedDeltaTime.valid()) SetFixedDelta(baseAltFixedDt);
    }
    ResetFgMonsterState();
    netRainbowOn = false;
    netNextRainbow = 0.f;
    netColorIdx = 0;
    if (netAntiAfkOn) {
        netAntiAfkOn = false;
        ToggleNetAntiAfk(false);
    }
    RestoreNetRigColor();
    overlayCleanupPending = true;
    NoclipRestore();
    RestoreEngineOverrides();
    ResetGameTabs();
    // v4.0 huge update: revert admin/synced changes then restore always-on UI defaults.
    HugeAdminApply(false, false);
    HugeTdibRestoreIdentity();
    HugeGtRestoreRig();
    HugeFgApplyHide(false);
    netAdminOn = false;
    netAdminMode = 0;
    netAdminNextApply = 0.f;
    netAdminMasterWanted = false;
    netAdminLocalFlagsTried = false;
    netAdminFlagCount = 0;
    netAdminLastSummary.clear();
    netRegionLockOn = false;
    tdibUserIdx = 0;
    tdibCosPresetIdx = 0;
    tdibUserBaseValid = false;
    tdibBaseUsername.clear();
    tdibCosBaseValid = false;
    gtRigColorIdx = 0;
    gtRigRainbowOn = false;
    gtRigNextApply = 0.f;
    gtNameBaseValid = false;
    gtBaseName.clear();
    gtRigHideOn = false;
    fgRigHideOn = false;
    uiAmbientFx = true;
    uiGlowOn = true;
    uiTransitionIdx = 0;
    uiFadeT = 0.f;
    uiGlowPhase = 0.f;
    uiSoundTestIdx = -1;
    uiSoundTestNext = 0.f;
    uiStartupPlayed = false;
    if (auto* um = FindMod("uiambient")) um->enabled = true;
    if (auto* gm = FindMod("uiglow")) gm->enabled = true;
    if (auto* tm = FindMod("uitransition")) tm->cycleIndex = 0;
    // v4.1: Trolling tick state + Home/Back navigation history.
    trollChaosOn = false;
    trollAutoFireOn = false;
    trollGreaseOn = false;
    trollAutoBroadcastOn = false;
    trollChaosRate = 0.8f;
    trollChaosNext = 0.f;
    trollFireNext = 0.f;
    trollGreaseNext = 0.f;
    trollBcastNext = 0.f;
    trollChaosStep = 0;
    trollGreaseSavedDrag = 0.f;
    navHistCount = 0;
    navNoPush = false;
    // Web GUI is always-on: restore auto-start and keep its toggle enabled.
    if (auto* wm = FindMod("sb_custom_net")) wm->enabled = true;
    SB::SetAutoStart(true);
    SB::ScheduleAutoStart(0.8f);
    uiSoundOn = true;
    uiSoundVolIdx = 0;
    uiSoundPackIdx = 0;
    uiSoundVolume = 1.f;
    audioPitchVal = 1.f;
    audioVolVal = 1.f;
    audioPitchIdx = audioVolIdx = 0;
    audioWobbleOn = audioTremoloOn = audioRandomOn = false;
    audioPitchMode = 0;
    audioSpatialScale = 1.f;
    audioDopplerScale = 1.f;
    audioPitchMul = 1.f;
    audioPriority = 128;
    // v4.8: handheld touch mode is the default UI anchor; restore it after the
    // generic mod reset loop has switched every toggle/cycle back to off/0.
    uiAnchorMode = 3;
    uiAnchorHand = nullptr;
    uiAnchorNextScan = 0.f;
    ResetHandTouch();
    if (auto* am = FindMod("uianchor")) am->cycleIndex = 3;
    if (auto* hm = FindMod("handheldmenu")) hm->enabled = true;
    ApplyUiScale();
    dragSliderSlot = -1;
    uiPageBounce = 0.f;
    for (int i = 0; i < ITEM_SLOTS; i++) uiFlashT[i] = 0.f;
    uiDirtyLayout = true;
    uiDirtyText = true;
    if (storeLoaded) SaveStoreState();
    Notify("All mods reset", 2.5f);
}

void Menu::ModsTick(float d, float rd) {
    SB::Tick(rd);
    HugeTick(rd);
    TrollTick(rd);
    CosmeticsTick(rd);
    LagTick(rd);
    if (overlayCleanupPending) {
        overlayCleanupPending = false;
        if (!espEnabled && !tracersEnabled && !espTagsOn && !NetPrefabScannerActive()) CleanupOverlayPools();
    }
    if (flyEnabled) FlyTick(d);
    if (noclipActive) NoclipTick();
    // Periodic reapply for universal size (games can reset player fields/transforms on respawn).
    if (!isGt && realNow >= nextUniSizeApply) {
        nextUniSizeApply = realNow + 0.5f;
        if (std::fabs(uniSizeMult - 1.f) > 0.002f) ApplyUniversalSize(uniSizeMult);
    }
    UpdateUniversalArmOverlay(rd);
    if (isGt) GtTick(rd);
    if (isFg) FgExtrasTick(rd);
    if (isAc) AcTick(rd);
    if (isTdib) TdibTick(rd);
    if (isDumb) DumbTick(rd);
    if (isKord) KordTick(rd);
    CoolPlatformsTick(rd);
    if (armProxy.active) ArmProxyTick(rd);
    else if (fgArmReachMult > 1.001f && realNow >= armRetryAt) {
        armRetryAt = realNow + 1.f;
        if ((isGt ? GtPlayer() : (isFg ? FgPlayer() : nullptr)) != nullptr) ApplyArmReach(fgArmReachMult);
    }
    bool gtSwimNow = isGt && gtSwimOn && gtInWater;
    if ((speedMult > 1.001f || fgSprintMult > 1.001f || fgWalkMult > 1.001f ||
         extraSpeedMult > 1.001f || extraSprintMult > 1.001f || extraWalkMult > 1.001f ||
         gtSwimNow) && !flyEnabled) SpeedTick(d);
    if (freezePlayerActive) EnforceFreeze();
    if (pauseWorldOn) {
        SetTimeScale(0.f);
    } else if (slowmoOn) {
        SetTimeScale(0.25f);
    } else if (timeScaleIdx > 0) {
        static const float kTime[] = {1.f, 0.5f, 0.25f, 0.1f, 0.f, 2.f, 3.f};
        if (timeScaleIdx < 7) SetTimeScale(kTime[timeScaleIdx]);
    } else if (timeSliderOn) {
        SetTimeScale(timeSliderVal);
    }
    if (gravityIdx > 0 && !altGravityOn) {
        static const float kGrav[] = {1.f, 0.5f, 0.25f, 0.f, 2.f, 3.f, -1.f};
        if (gravityIdx < 7) PhysSetGravity(baseGravity * kGrav[gravityIdx]);
    } else if (altGravityOn) {
        static const float kGrav[] = {0.f, -1.f, 3.f};
        if (altGravityMode >= 0 && altGravityMode < 3) {
            Vector3 g = baseAltGravity * kGrav[altGravityMode];
            if (altGravityMode == 1) g.y = std::fabs(baseAltGravity.y);
            PhysSetGravity(g);
        }
    } else if (gravitySliderOn) {
        PhysSetGravity(Vector3(savedGravity.x, gravitySliderVal, savedGravity.z));
    }
    if (fixedDtSliderOn && Time_set_fixedDeltaTime.valid()) SetFixedDelta(fixedDtVal);
    if (fovSliderOn && fovIdx == 0 && fovCam && IsAlive(fovCam) && Cam_set_fieldOfView.valid()) {
        if (CallI<float>(Cam_get_fieldOfView, fovCam) != fovSliderVal)
            CallI<float>(Cam_set_fieldOfView, fovCam, fovSliderVal);
    }
    if (farSliderOn && farIdx == 0 && farCam && IsAlive(farCam) && Cam_set_farClipPlane.valid())
        CallI<float>(Cam_set_farClipPlane, farCam, farSliderVal);
    if (nearSliderOn && nearCam && IsAlive(nearCam) && Cam_set_nearClipPlane.valid())
        CallI<float>(Cam_set_nearClipPlane, nearCam, nearSliderVal);
    if (ambientSliderOn && RS_set_ambientIntensity.valid())
        CallS<void>(RS_set_ambientIntensity, ambientSliderVal);
    if (fogDensSliderOn && RS_set_fogDensity.valid()) CallS<void>(RS_set_fogDensity, fogDensVal);
    if (fogStartSliderOn && RS_set_fogStartDistance.valid()) CallS<void>(RS_set_fogStartDistance, fogStartVal);
    if (fogEndSliderOn && RS_set_fogEndDistance.valid()) CallS<void>(RS_set_fogEndDistance, fogEndVal);
    if (shadowSliderOn) {
        if (URP_set_shadowDistance.valid()) URPSetFloat(URP_set_shadowDistance, shadowDistVal);
        else if (QS_set_shadowDistance.valid()) CallS<void>(QS_set_shadowDistance, shadowDistVal);
    }
    if (renderScaleSliderOn && URP_set_renderScale.valid()) URPSetFloat(URP_set_renderScale, renderScaleVal);
    if (lightSliderOn && Light_set_intensity.valid()) {
        for (auto& p : lightBaseIntensity)
            if (p.first && IsAlive(p.first)) CallI<void>(Light_set_intensity, p.first, p.second * lightIntensityVal);
    }
    if (fpsCapIdx > 0 && !unlockFpsOn && !batterySaverOn) {
        static const int kFps[] = {0, 30, 45, 60, 72, 90, 120, 144};
        if (fpsCapIdx < 8) {
            AppSetTargetFrameRate(kFps[fpsCapIdx]);
            QSSetVSync(0);
        }
    } else if (unlockFpsOn) {
        AppSetTargetFrameRate(120);
        QSSetVSync(0);
    } else if (batterySaverOn) {
        AppSetTargetFrameRate(45);
        QSSetVSync(0);
    }
    if (fovIdx > 0) {
        static const float kFov[] = {0.f, 60.f, 70.f, 80.f, 90.f, 100.f, 110.f, 120.f};
        if (fovIdx < 8 && Cam_get_fieldOfView.valid() && Cam_set_fieldOfView.valid()) {
            if (!fovCam || !IsAlive(fovCam)) {
                void* c = CamGetMain();
                if (c) { fovCam = c; baseFov = CallI<float>(Cam_get_fieldOfView, c); baseFovSet = true; uiDirtyText = true; }
            }
            if (fovCam && IsAlive(fovCam) && CallI<float>(Cam_get_fieldOfView, fovCam) != kFov[fovIdx])
                CallI<float>(Cam_set_fieldOfView, fovCam, kFov[fovIdx]);
        }
    }
    if (farIdx > 0) {
        static const float kFar[] = {0.f, 150.f, 300.f, 600.f, 1200.f, 3000.f};
        if (farIdx < 6 && Cam_get_farClipPlane.valid() && Cam_set_farClipPlane.valid()) {
            if (!farCam || !IsAlive(farCam)) {
                void* c = CamGetMain();
                if (c) { farCam = c; baseFar = CallI<float>(Cam_get_farClipPlane, c); baseFarSet = true; uiDirtyText = true; }
            }
            if (farCam && IsAlive(farCam) && CallI<float>(Cam_get_farClipPlane, farCam) != kFar[farIdx])
                CallI<float>(Cam_set_farClipPlane, farCam, kFar[farIdx]);
        }
    }
    if (fogOffActive && RSGetFog()) RSSetFog(false);
    if (espEnabled || tracersEnabled || espTagsOn || NetPrefabScannerActive()) UpdateESP(realNow);

    bool anyAudio = audioMuteAll || audioLoopAll || audioSpatialOff || audioDopplerOff ||
                    audioPaused || audioPitchIdx > 0 || audioVolIdx > 0 ||
                    audioWobbleOn || audioTremoloOn || audioRandomOn || audioPitchMode > 0 ||
                    std::fabs(audioSpatialScale - 1.f) > 0.002f || std::fabs(audioDopplerScale - 1.f) > 0.002f ||
                    std::fabs(audioPitchMul - 1.f) > 0.002f || audioPriority != 128;
    if (anyAudio) {
        if (realNow >= nextAudioScan || audioStates.empty()) ScanAudio();
        if (realNow >= nextAudioApply) { ApplyAudio(); nextAudioApply = realNow + 0.20f; }
    } else if (!audioStates.empty()) {
        RestoreAudio();
    }

    ExtraTick(rd);
    FunTick(rd);
    CombatTick(rd);
    GunTick();
    UpdateGunVisual(rd);
    UpdateGunLaser();
    if (isFg) UpdateFgMonsters(rd);

    for (auto& c : cats) {
        for (auto& m : c.mods) {
            if (!m.onTick) continue;
            bool run = m.type == ModType::Toggle ? m.enabled
                       : (m.type == ModType::Cycle ? m.cycleIndex > 0 : false);
            if (run) m.onTick(rd);
        }
    }

    if (playerT && IsAlive(playerT)) {
        lastPlayerPos = PlayerPos();
        hasLastPos = true;
    } else {
        hasLastPos = false;
    }
}

} // namespace UM

#pragma once

#include "UnityAPI.hpp"

#include <functional>
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>
#include <utility>

namespace UM {

using namespace UR;
using namespace U;

constexpr int THEME_COUNT = 42;
constexpr int UI_STYLE_COUNT = 11;

struct Rect {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    float cx() const { return (x0 + x1) * 0.5f; }
    float cy() const { return (y0 + y1) * 0.5f; }
    float w() const { return x1 - x0; }
    float h() const { return y1 - y0; }
    bool contains(float x, float y) const { return x >= x0 && x <= x1 && y >= y0 && y <= y1; }
};

enum class ModType { Toggle, Action, Cycle, Slider };

struct Mod {
    std::string id, label;
    ModType type = ModType::Toggle;
    bool enabled = false;
    std::vector<std::string> values;
    int cycleIndex = 0;
    float sliderMin = 0.f, sliderMax = 1.f, sliderStep = 0.05f;
    float sliderVal = 0.f, sliderDefault = 0.f;
    int sliderDecimals = 0;
    std::string sliderUnit;
    std::function<void(bool)> onToggle;
    std::function<void()> onAction;
    std::function<void(int)> onCycle;
    std::function<void(float)> onSlide;
    std::function<void(float)> onTick;
    std::function<std::string()> dynLabel;
    bool danger = false;
    std::string desc; // appended so legacy field offsets stay valid; shown in the UI description bar
    std::function<std::string()> dynValue;
    std::string group; // sub-tab group assigned by AssignGroups(); appended to keep legacy offsets valid
    // v4.1.2: Cycle mods with dropdown=true render as a list picker (VR popup + web <select>)
    // instead of click-to-cycle. Keeps type == ModType::Cycle so reset/active/helper logic works.
    bool dropdown = false;
    bool favorite = false; // v5.0: pinned to the virtual Favorites sub-tab
    bool IsDropdown() const { return type == ModType::Cycle && dropdown; }
};

struct Category { std::string name; std::vector<Mod> mods; };

struct InputState {
    bool xrActive = false;
    bool rightTrigger = false, rightTriggerPrev = false, rightTriggerEdge = false;
    bool rightSecondary = false, rightSecondaryPrev = false, rightSecondaryEdge = false;
    bool rightGrip = false, leftTrigger = false;
    // Left controller secondary button (Y) / desktop Y key.
    bool leftSecondary = false, leftSecondaryPrev = false, leftSecondaryEdge = false;
    Vector2 leftStick{0.f, 0.f}, rightStick{0.f, 0.f};
    bool mouseLeft = false, mouseLeftPrev = false, mouseLeftEdge = false;
    bool mouseRight = false, mouseRightPrev = false, mouseRightEdge = false;
    bool keyToggleEdge = false;
    bool clickEdge = false, clickHeld = false;
    bool toggleEdge = false;
    Ray ray{};
    bool hasRay = false;
    float mouseX = 0.f, mouseY = 0.f;
};

class Menu {
public:
    // ---- global state
    bool started = false, initialized = false, open = false;
    bool wasOpen = false;
    bool manualPlayer = false;
    int catIndex = 0, page = 0;
    std::vector<Category> cats;

    std::string notif;
    float notifUntil = 0.f;
    bool notifications = true, showFps = true, haptics = true;
    int menuScaleIdx = 2, menuDistIdx = 2;
    int fpsFrames = 0, fpsValue = 0;
    float fpsTimer = 0.f;
    std::string unityVer, productName;
    bool isFg = false, isGt = false;
    int fgCat = -1;
    float timeNow = 0.f, realNow = 0.f, prevTime = 0.f, prevReal = 0.f, dt = 0.f, realDt = 0.f;
    int lastTickFrame = -999999;
    bool inTick = false;
    int tickCount = 0;

    // ---- engine refs
    void* cam = nullptr;
    void* camT = nullptr;
    void* playerGO = nullptr;
    void* playerT = nullptr;
    void* playerRb = nullptr;
    void* playerCC = nullptr;
    void* aimHandT = nullptr;
    GcHandle aimHandHandle = 0;
    float nextAimHandScanAt = 0.f;
    float nextRefScan = 0.f;
    float nextAutoPlayerTry = 0.f;
    bool hasLastPos = false;
    Vector3 lastPlayerPos{};
    Vector3 savedPos{};
    bool hasSavedPos = false;
    bool pendingBind = false;
    InputState input;

    // ---- mod state / baselines
    bool baseTimeSet = false;
    float baseTimeScale = 1.f, baseFixedDelta = 0.02f;
    int timeScaleIdx = 0;
    bool baseGravitySet = false;
    Vector3 baseGravity{0.f, -9.81f, 0.f};
    int gravityIdx = 0;
    bool baseFpsSet = false;
    int baseTargetFps = -1, baseVSync = 0, fpsCapIdx = 0;
    bool baseAudioSet = false;
    float baseAudioVol = 1.f;
    bool baseFogSet = false, baseFog = false;
    int fovIdx = 0;
    bool baseFovSet = false;
    float baseFov = 60.f;
    void* fovCam = nullptr;
    int farIdx = 0;
    bool baseFarSet = false;
    float baseFar = 1000.f;
    void* farCam = nullptr;
    bool fogOffActive = false;

    struct RbState { void* rb = nullptr; bool wasKinematic = false; };

    bool freezePhysics = false;
    std::vector<RbState> freezePhysicsList;
    std::vector<void*> disabledLights;
    bool noclipActive = false;
    bool freezePlayerActive = false;
    void* freezeRb = nullptr;
    bool freezeWasKinematic = false, freezeWasGravity = true;
    Vector3 freezePos{};
    bool flyEnabled = false;
    float flySpeed = 10.f;
    int flyMode = 0; // 0 Normal, 1 Smooth velocity, 2 Trigger boost, 3 3D look flight, 4 Glide
    float speedMult = 1.f;

    bool espEnabled = false, tracersEnabled = false;
    // v5.0 ESP / player tags 2.0 (pooled world-space TextMesh labels)
    bool espTagsOn = false;
    int espTagMode = 0;       // 0 Name + Distance, 1 Name Only, 2 Distance Only
    int espTagColorMode = 0;  // 0 ESP Color, 1 White, 2 Green, 3 Red, 4 Yellow, 5 Cyan
    float espTagScale = 1.f;
    float espTagRange = 60.f;
    // v5.1.1 ESP rework: pools cache their transform/material property pointers
    // (pinned with GC handles) and last written values so per-frame updates skip
    // redundant il2cpp calls.
    struct EspTagObj {
        void* go = nullptr;
        void* tm = nullptr;
        void* tr = nullptr;
        GcHandle goHandle = 0;
        GcHandle tmHandle = 0;
        GcHandle trHandle = 0;
        std::string last;
        Color color{1.f, 1.f, 1.f, 1.f};
        Vector3 lastPos{0.f, -500.f, 0.f};
        Quaternion lastRot{0.f, 0.f, 0.f, 1.f};
        float lastScale = -1.f;
        bool hasColor = false;
        bool posValid = false;
        bool rotValid = false;
        bool scaleValid = false;
        bool active = false;
    };
    std::vector<EspTagObj> tagPool;
    float espScanAt = 0.f;
    float espRange = 90.f;
    int espSizeIdx = 1;
    float espSizeMult = 1.f;
    std::vector<void*> espTargets;
    struct EspMarkerObj {
        void* go = nullptr;
        void* rend = nullptr;
        void* mat = nullptr;
        void* matProp = nullptr;
        void* tr = nullptr;
        GcHandle goHandle = 0;
        GcHandle matHandle = 0;
        GcHandle trHandle = 0;
        Color color{1.f, 1.f, 1.f, 1.f};
        Vector3 pos{};
        float scale = -1.f;
        bool hasColor = false;
        bool posValid = false;
        bool active = false;
    };
    std::vector<EspMarkerObj> markerPool;
    struct LineObj {
        void* go = nullptr;
        void* lr = nullptr;
        void* mat = nullptr;
        void* matProp = nullptr;
        bool throughWall = false;
        GcHandle goHandle = 0;
        GcHandle lrHandle = 0;
        GcHandle matHandle = 0;
        Vector3 p0{};
        Vector3 p1{};
        Color color{1.f, 1.f, 1.f, 1.f};
        float width = -1.f;
        bool active = false;
        bool posValid = false;
        bool hasColor = false;
        bool widthValid = false;
    };
    std::vector<LineObj> linePool;
    void* pointerDotGo = nullptr;
    void* pointerDotRend = nullptr;
    void* pointerDotMat = nullptr;
    void* pointerLineGo = nullptr;
    void* pointerLineLr = nullptr;
    void* pointerLineMat = nullptr;
    bool pointerLineActive = false;
    void* gunLineGo = nullptr;
    void* gunLineLr = nullptr;
    void* gunLineMat = nullptr;
    void* gunDotGo = nullptr;
    void* gunDotRend = nullptr;
    void* gunDotMat = nullptr;
    bool gunLineActive = false, gunDotActive = false;
    bool gunLaserOn = false;

    // ---- server-sided (Photon / Rig) state
    bool netBaseValid = false;
    float netBaseR = 1.f, netBaseG = 1.f, netBaseB = 1.f;
    int netColorIdx = 0;
    bool netRainbowOn = false;
    float netNextRainbow = 0.f;
    void* netAppliedRig = nullptr;
    float netAppliedR = -1.f, netAppliedG = -1.f, netAppliedB = -1.f;
    bool netAntiAfkOn = false, netAntiAfkSaved = false, netAntiAfkBase = false;
    float netNextAntiAfk = 0.f;
    std::vector<std::string> netSavedEquipped;

    std::vector<void*> spawnedObjs;
    bool gunTeleport = false, gunPlatform = false, gunCube = false;
    bool gunGrab = false, gunFreeze = false, gunDelete = false;
    bool gunLastDid = false;
    std::vector<RbState> gunFrozenList;
    struct GrabState { void* rb = nullptr; bool wasKinematic = false; float dist = 3.f; } grabbed;

    // ---- UI state
    static constexpr int MAX_CATS = 13;
    static constexpr int MAX_GROUPS = 10;
    static constexpr int ITEM_SLOTS = 8;
    static constexpr int ANIM_SLOTS = MAX_CATS + ITEM_SLOTS + 7; // rail + rows + prev/next/close/home/back/handheld/search
    static constexpr float PANEL_W = 1180.f, PANEL_H = 800.f;
    static constexpr float BASE_SCALE = 0.00082f;

    struct UiText {
        void* go = nullptr;
        void* text = nullptr;
        void* rt = nullptr;
        std::string last;
        Color color{1, 1, 1, 1};
        bool hasColor = false;
        // v4.3.2 layout/animation caches: skip unchanged RectTransform/scale calls.
        float rX = 0.f, rY = 0.f, rW = -1.f, rH = -1.f;
        float scX = 1.f, scY = 1.f;
        bool hasRect = false, hasScale = false;
    };
    struct UiImage {
        void* go = nullptr;
        void* img = nullptr;
        void* rt = nullptr;
        Color color{1, 1, 1, 1};
        bool hasColor = false;
        // v4.3.2 layout/animation caches: skip unchanged RectTransform/scale calls.
        float rX = 0.f, rY = 0.f, rW = -1.f, rH = -1.f;
        float scX = 1.f, scY = 1.f;
        bool hasRect = false, hasScale = false;
    };

    bool uiCreated = false;
    void* uiRoot = nullptr;
    void* uiCanvas = nullptr;
    void* uiRootRt = nullptr;
    void* uiRootTr = nullptr;
    void* uiFont = nullptr;
    void* uiCanvasGroup = nullptr;
    GcHandle uiFontHandle = 0;
    // v5.1.1 crash hardening: GC handles pinning every UI GameObject/component we keep
    // raw pointers to. Without these the UI wrappers can be collected during a scene
    // change or GC pass and the next SetActive dereferences freed memory.
    std::vector<GcHandle> uiPinHandles;
    // v5.1.2 UI self-heal: every text/image component we build (dirtied/rebound if
    // the first UGUI update failed during early game boot).
    std::vector<void*> uiTextComps;
    std::vector<void*> uiImageComps;
    float uiCreateNotBefore = 0.f;
    bool uiFirstOpenHealed = false;
    int uiSelfHealPasses = 0;
    float uiNextSelfHeal = 0.f;
    // Persistent pins for overlay helpers (pointer dot/line, gun visuals) that outlive UI rebuilds.
    std::vector<GcHandle> overlayPinHandles;
    bool uiUseUGUI = false, uiUseTM = false;
    UiImage panelBg, asciiBg, sidebarBg, glowBg, topBar, notifBg, sidebarAccent;
    UiText catTitleT, headerT, notifT, footerT, pageT, descT;
    UiText catT[MAX_CATS];
    UiImage catBg[MAX_CATS];
    UiImage catAccent[MAX_CATS];
    UiText itemT[ITEM_SLOTS];
    UiImage itemBg[ITEM_SLOTS];
    UiImage itemAccent[ITEM_SLOTS];
    UiImage itemFill[ITEM_SLOTS];
    UiImage itemThumb[ITEM_SLOTS];
    UiImage grpBg[MAX_GROUPS], grpAccent[MAX_GROUPS];
    UiText grpT[MAX_GROUPS];
    UiText prevT, nextT, closeT;
    UiImage prevBg, nextBg, closeBg;
    UiImage handheldBg;
    UiText handheldT;
    bool uiDirtyLayout = true, uiDirtyText = true;
    int hoverSlot = -1, lastHoverSlot = -2;
    // ---- animated ASCII galaxy background (Galaxy style)
    bool asciiBgOn = true;
    bool asciiReady = false;
    void* asciiTex = nullptr;
    void* asciiSpr = nullptr;
    void* asciiArr = nullptr;
    int asciiFrames = 0;
    float asciiPhase = 0.f;
    float asciiNextFrame = 0.f;
    float asciiLastUpdate = 0.f;
    void BuildAsciiBackground();
    void UpdateAsciiBackground(float rd);
    void RefreshAsciiVisibility();
    float lastUiScale = -1.f, lastUiDist = -1.f;
    float nextHeaderRefresh = 0.f;

    // ---- theme / animation
    int themeIdx = 0;
    int uiStyleIdx = 0;
    int uiAnchorMode = 3; // 0 World, 1 Left Hand, 2 Right Hand, 3 Handheld Left, 4 Handheld Right
    void* uiAnchorHand = nullptr;
    float uiAnchorNextScan = 0.f;
    // Handheld touch input: the free hand presses the floating panel directly.
    // v5.1.2: the free hand resolves to the rig's visible hand transform.
    void* uiTouchHand = nullptr;
    float uiTouchNextScan = 0.f;
    float uiTouchNextAt = 0.f;
    bool uiTouchDown = false;
    bool uiTouchEdge = false;
    bool reduceMotion = false;
    float animSpeed = 1.f;
    float uiOpacity = 1.f;
    bool showFooter = true, showHints = true;
    Color themeAccent{0.10f, 0.85f, 0.95f, 1.f};
    Color themeAccent2{0.85f, 0.22f, 0.95f, 1.f};
    float uiOpenT = 0.f, uiOpenTarget = 0.f;
    float uiAccentPhase = 0.f, uiToastT = 0.f;
    float uiPageSlide = 0.f, uiCatPulse = 0.f;
    int uiPageDir = 1;
    bool uiAnimActive = false;
    float uiBaseScale = 1.f;
    float uiHoverT[ANIM_SLOTS] = {};
    float uiPressT[ANIM_SLOTS] = {};
    float uiFlashT[ITEM_SLOTS] = {};
    float uiPageBounce = 0.f;
    int dragSliderSlot = -1;

    // ---- UI sound state
    enum UiSfx {
        SFX_OPEN = 0, SFX_CLOSE, SFX_HOVER, SFX_CLICK, SFX_ON, SFX_OFF, SFX_CYCLE,
        SFX_PAGE, SFX_THEME, SFX_NOTIFY, SFX_ERROR, SFX_ACTION,
        SFX_TAB, SFX_SLIDER, SFX_BACK, SFX_STARTUP, SFX_COUNT
    };
    void* uiSfxGo = nullptr;
    void* uiSfxSource = nullptr;
    GcHandle uiSfxGoHandle = 0;
    GcHandle uiSfxSourceHandle = 0;
    void* uiSfxClips[SFX_COUNT] = {};
    GcHandle uiSfxClipHandles[SFX_COUNT] = {};
    bool uiSoundOn = true;
    float uiSoundNextTry = 0.f;
    bool uiSoundOk = false;
    int uiSoundVolIdx = 0; // legacy index (unused by slider)
    int uiSoundPackIdx = 0; // 0=Synth,1=Chime,2=Deep,3=Arcade
    float uiSoundVolume = 1.f;
    int sfxLastHoverSlot = -2;
    float sfxLastHoverAt = -10.f;
    void InitUiSounds();
    void PlayUiSound(int id, float vol = 1.f);

    // ---- Soundboard state (synthesized local AudioClips on a dedicated 2D AudioSource)
    static constexpr int SB_COUNT = 12;
    void* sbGo = nullptr;
    void* sbSource = nullptr;
    GcHandle sbGoHandle = 0;
    GcHandle sbSourceHandle = 0;
    void* sbClips[SB_COUNT] = {};
    GcHandle sbClipHandles[SB_COUNT] = {};
    float sbNextTry = 0.f;
    bool sbOk = false;
    bool sbLoopOn = false;
    int sbSelected = 0;
    float sbVolume = 0.8f;
    void InitSoundboard();
    void StopSoundboardLoop();
    void PlaySoundboard(int idx, float vol = 1.f);

    // ---- FG monster state
    void* fgStalkerCls = nullptr;
    int fgMonsterSel = 0;
    bool fgMonsterFollowOn = false;
    bool fgMonsterMagnetOn = false;
    bool fgMonsterOrbitOn = false;
    bool fgMonsterFreezeOn = false;
    bool fgMonsterBanishOn = false;
    bool fgMonsterEspOn = false;
    int fgMonsterSizeIdx = 0;
    std::vector<void*> fgMonsterForced;
    struct MonsterPos { void* go = nullptr; void* tr = nullptr; Vector3 pos{}; Vector3 scale{1, 1, 1}; bool wasActive = false; };
    std::vector<MonsterPos> fgMonsterFrozen;
    std::vector<MonsterPos> fgMonsterHidden;
    std::vector<std::pair<void*, Vector3>> fgMonsterScaleBase;
    std::vector<void*> fgMonsterEspObjs;
    std::vector<void*> fgMonsterEspMat;
    std::vector<void*> fgMonsterCache;
    float fgNextMonsterTick = 0.f;
    float fgNextMonsterEsp = 0.f;
    float fgNextMonsterScan = 0.f;
    void RefreshFgMonsterCache(bool force = false);
    void ScanFgMonsterClasses();
    std::vector<void*> GatherFgMonsters(bool activeOnly, std::vector<std::string>* names = nullptr);
    void SpawnFgMonsterAt(Vector3 pos);
    void BringFgMonsterTo(bool useAim);
    void UpdateFgMonsters(float rd);
    void UpdateFgMonsterEsp();
    void ClearFgMonsterEsp();
    void ResetFgMonsterState();

    // ---- FG-specific tuning state
    void* fgPlayerCls = nullptr;
    void* fgEasyCls = nullptr;
    void* fgPunchCls = nullptr;
    void* fgPunchHandCls = nullptr;
    void* fgHeartCls = nullptr;
    void* fgClimbCls = nullptr;
    void* fgRigCls = nullptr;
    void* fgPlayerInst = nullptr;
    void* fgEasyInst = nullptr;
    void* fgPunchInst = nullptr;
    void* fgHeartInst = nullptr;
    void* fgRigInst = nullptr;
    std::vector<void*> fgClimbInsts;
    float nextFgScan = 0.f;
    bool fgJumpBaseSet = false;
    bool fgHighJumpOn = false;
    float fgJumpBaseMul = 1.f, fgJumpBaseMax = 10.f, fgJumpForceMult = 1.f;
    float fgSprintMult = 1.f, fgWalkMult = 1.f;
    float fgPunchPowerMult = 1.f, fgPunchRangeMult = 1.f, fgPunchKnockdownMult = 1.f, fgPunchLaunchMult = 1.f, fgPunchVibeMult = 1.f;
    bool fgOnePunch = false;
    float fgArmReachMult = 1.f;
    bool fgArmBaseSet = false;
    void* fgArmBasePlayer = nullptr;
    float fgArmBaseReach = 1.f, fgArmBaseUnstick = 1.f;

    // ---- Gorilla Tag backend state (GorillaLocomotion.GTPlayer / VRRig / GorillaTagger)
    void* gtPlayerCls = nullptr;
    void* gtRigCls = nullptr;
    void* gtTaggerCls = nullptr;
    void* gtPncCls = nullptr;
    void* gtPlayerInst = nullptr;
    void* gtTaggerInst = nullptr;
    void* gtRigInst = nullptr;
    void* gtPncInst = nullptr;
    float nextGtScan = 0.f, nextGtRigScan = 0.f, nextGtTaggerScan = 0.f, nextGtPncScan = 0.f;
    float nextGtScaleApply = 0.f;
    bool gtTuneBaseSet = false;
    void* gtTuneBasePlayer = nullptr;
    float gtBaseMaxArm = 1.5f, gtBaseUnstick = 0.5f, gtBaseMaxJump = 6.5f, gtBaseJumpMul = 1.1f;
    float gtBaseSlideFactor = 0.03f, gtBaseSlideControl = 0.007f, gtBaseSlideVel = 0.7f;
    float gtBaseVelo = 0.3f, gtBaseBuoy = 0.f;
    bool gtStickyOn = false, gtSlideyOn = false, gtSwimOn = false, gtFloatyOn = false;
    float gtVeloLimitVal = 1.f;
    bool gtNeedsApply = false, gtInWater = false;
    void* gtRigGo = nullptr;
    bool gtScaleBaseSet = false;
    void* gtScaleBasePlayer = nullptr;
    float gtBaseScaleNative = 1.f, gtBaseScaleMult = 1.f, gtScaleTarget = 1.f;
    bool gtRigScaleBaseSet = false;
    void* gtScaleBaseRig = nullptr;
    float gtBaseRigScale = 1.f, gtBaseRigNative = 1.f;

    // ---- player visibility / fun state
    bool playerInvisibleOn = false;
    bool nametagsHiddenOn = false;
    bool othersHiddenOn = false;
    bool rainbowPlayerOn = false;
    bool partyLightsOn = false;
    bool rainbowWorldOn = false;
    bool spinWorldOn = false;
    bool giantObjectsOn = false, tinyObjectsOn = false;
    bool cubeRainOn = false, meteorRainOn = false;
    bool earthquakeOn = false, slowfallOn = false;
    bool antiGravOn = false;
    bool blackHoleOn = false;
    bool forceFieldOn = false;
    bool slowmoOn = false, pauseWorldOn = false;
    bool unlockFpsOn = false, batterySaverOn = false;
    bool fixedDtOn = false;
    bool altGravityOn = false;
    int altGravityMode = 0;
    float nextFunSpawn = 0.f, nextCombatPulse = 0.f;
    std::vector<void*> funObjs;
    std::vector<void*> playerHiddenRends;
    std::vector<void*> hiddenNametags;
    std::vector<void*> hiddenNametagRends;
    std::vector<void*> hiddenOtherRends;
    std::vector<std::pair<void*, Color>> partyBase, rainbowWorldBase, rainbowPlayerBase;
    std::vector<std::pair<void*, Vector3>> scaleBase;
    float baseWorldTimeScale = 1.f;
    bool baseWorldTimeSet = false;
    Vector3 baseAltGravity{0.f, -9.81f, 0.f};
    int baseAltTargetFps = -1, baseAltVSync = 0;
    float baseAltFixedDt = 0.02f;

    // ---- audio state
    struct AudioState {
        void* as = nullptr;
        float pitch = 1.f, spatial = 1.f, doppler = 1.f, volume = 1.f;
        int priority = 128;
        bool mute = false, loop = false, pausedByUs = false;
    };
    std::vector<AudioState> audioStates;
    float nextAudioScan = 0.f, nextAudioApply = 0.f;
    bool audioMuteAll = false, audioLoopAll = false, audioSpatialOff = false;
    bool audioDopplerOff = false, audioPaused = false;
    int audioPitchIdx = 0, audioVolIdx = 0;
    float audioPitchVal = 1.f, audioVolVal = 1.f;

    // ---- extra gun state
    bool gunForce = false, gunExplode = false, gunScaleUp = false, gunScaleDown = false;
    bool gunPaint = false, gunDupe = false, gunLaunch = false, gunZeroG = false;
    bool gunMagnet = false, gunFreezeRot = false, gunHeavy = false;
    void* gunMagnetRb = nullptr;
    float gunMagnetDist = 3.f;

    // ---- v3.5 Long Arms proxy state (visible arm/limb stretching in GT + FG)
    struct ArmProxyState {
        bool active = false;
        int mode = 0; // 1 = Gorilla Tag (GTPlayer raw layout), 2 = Fearing Gorilla (Player raw layout)
        void* player = nullptr;
        void* leftOrig = nullptr;
        void* rightOrig = nullptr;
        void* leftGo = nullptr;
        void* leftTr = nullptr;
        void* rightGo = nullptr;
        void* rightTr = nullptr;
        GcHandle leftHandle = 0, rightHandle = 0;
        float baseArmReach = 1.5f, baseUnstick = 0.5f;
        float baseMaxP = 1.5f, baseMaxL = 1.5f, baseMaxR = 1.5f;
        bool baseValid = false;
    };
    ArmProxyState armProxy;
    float armRetryAt = 0.f;
    void RestoreArmProxy();
    void ArmProxyTick(float rd);

    // ---- Universal arm changer (native GT/FG reach + visual overlay for other games)
    float uniArmMult = 1.f;
    void* uniArmLGo = nullptr;
    void* uniArmRGo = nullptr;
    void* uniArmLMat = nullptr;
    void* uniArmRMat = nullptr;
    GcHandle uniArmLHandle = 0;
    GcHandle uniArmRHandle = 0;
    void* uniArmLHand = nullptr;
    void* uniArmRHand = nullptr;
    float nextUniArmHandScan = 0.f;
    void ApplyUniversalArms(float mult);
    void UpdateUniversalArmOverlay(float rd);
    void DestroyUniversalArmOverlay();

    // ---- Universal size changer (GT native / FG size field / other games player root scale)
    float uniSizeMult = 1.f;
    float nextUniSizeApply = 0.f;
    void* uniSizeRoot = nullptr;
    Vector3 uniSizeBaseScale{1.f, 1.f, 1.f};
    bool uniSizeBaseValid = false;
    void* uniSizeFgPlayer = nullptr;
    float uniSizeFgBase = 1.f;
    bool uniSizeFgBaseValid = false;
    void ApplyUniversalSize(float mult);
    void RestoreUniversalSize();

    // ---- v3.5 ESP chams state (through-wall whole-body highlight) — v5.1.1 rework
    struct SavedRendMat {
        void* rend = nullptr;
        GcHandle rendHandle = 0;
        void* origArr = nullptr;
        GcHandle origHandle = 0;
        int lastBucket = -1;
        int lastCount = 0;
        uint32_t lastGen = 0;
    };
    struct EspPlayerTarget {
        void* rig = nullptr;
        GcHandle rigHandle = 0;
        void* rootGo = nullptr;
        GcHandle rootGoHandle = 0;
        void* rootTr = nullptr;
        GcHandle rootTrHandle = 0;
        bool local = false;
        std::vector<void*> rends;
        std::vector<GcHandle> rendHandles;
        std::vector<SavedRendMat> saved; // per-renderer original sharedMaterials + applied bucket
        Vector3 center{};
        Vector3 centerOffset{};          // center - root position at scan time
        float dist = 0.f;
        std::string name;
        float tagOffset = 0.55f;
        float nextRendRefresh = 0.f;
        // v5.1.2: cache the formatted distance tag so the per-frame ESP path does
        // not allocate strings / reformat unchanged labels.
        int tagMeter = -1;
        int tagMode = -1;
        std::string tagLabel;
    };
    std::vector<EspPlayerTarget> espPlayers;
    std::vector<void*> espChamMats;
    std::vector<GcHandle> espChamMatHandles;
    std::vector<void*> espChamColorProps;
    void* espChamShaderUsed = nullptr;
    std::unordered_map<long long, void*> espChamArrayCache;
    bool espSelfOn = false;
    int espColorMode = 0;
    float espAlpha = 0.92f;
    float espNextScan = 0.f;
    float espRainbowPhase = 0.f;
    bool espChamProbeLogged = false;
    uint32_t espChamGen = 0;
    int espChamState = -1;
    int espChamLastRemote = -1;
    bool espTargetsDirty = false;     // target list/renderer membership changed
    bool espChamDirty = false;        // cham materials/shader changed -> reapply all
    bool espChamsApplied = false;     // any renderer currently carries cham materials
    float espNextMatCheck = 0.f;
    float espNextColorUpdate = 0.f;
    float espNextVisualUpdate = 0.f;
    Color espBucketColor[8] = {};
    bool espBucketColValid[8] = {};
    Vector3 espCamPosNow{};
    Quaternion espCamRotNow{0.f, 0.f, 0.f, 1.f};
    bool espCamValidNow = false;
    bool overlayCleanupPending = false;
    void EnsureChamMaterials();
    void ScanEspTargets(float now);
    void ApplyEspChams(float now);
    void RestoreEspChams();
    void ClearEspTargets();
    void* GetChamArray(int bucket, int count);
    Color EspColorFor(int bucket, float dist, float alpha);

    // ---- v3.5 trigger-held Noclip state — v5.1.2 bounded local-hierarchy rebuild
    struct NoclipEntry {
        void* ptr = nullptr;
        GcHandle handle = 0;
        bool prev = false;   // collider enabled / detectCollisions / overlapRecovery
        bool prev2 = true;   // CharacterController enableOverlapRecovery
    };
    bool noclipEngaged = false;
    bool noclipScanLogged = false;
    float noclipNextScan = 0.f;
    float noclipNextReapply = 0.f;
    bool noclipFreeMove = false;
    float noclipMoveSpeed = 6.f;
    std::vector<NoclipEntry> noclipCols;
    std::vector<NoclipEntry> noclipCCs;
    std::vector<NoclipEntry> noclipRbs;
    int noclipRootCount = 0;
    int noclipVisitedTransforms = 0;
    void NoclipTick();
    void NoclipRestore();
    void NoclipScan();

    // ---- v3.5 engine / tuning slider overrides
    float tpDistance = 3.f;
    float flyVertSpeed = 0.8f;
    float extraSpeedMult = 1.f, extraSprintMult = 1.f, extraWalkMult = 1.f;
    float jumpSliderMult = 1.f;
    float slideFactorSliderMult = 1.f, slideControlSliderMult = 1.f, slideVelSliderMult = 1.f;
    float buoySliderAdd = 0.f, unstickSliderMult = 1.f, veloSliderMult = 1.f;
    bool timeSliderOn = false;
    float timeSliderVal = 1.f;
    float savedTimeScale = 1.f;
    bool gravitySliderOn = false;
    float gravitySliderVal = -9.81f;
    Vector3 savedGravity{0.f, -9.81f, 0.f};
    bool fixedDtSliderOn = false;
    float fixedDtVal = 0.02f;
    float savedFixedDtVal = 0.02f;
    bool fovSliderOn = false;
    float fovSliderVal = 60.f;
    float savedFovVal = 60.f;
    bool farSliderOn = false;
    float farSliderVal = 1000.f;
    float savedFarVal = 1000.f;
    bool nearSliderOn = false;
    float nearSliderVal = 0.3f;
    float savedNearVal = 0.3f;
    void* nearCam = nullptr;
    bool ambientSliderOn = false;
    float ambientSliderVal = 1.f;
    float savedAmbientIntensity = 1.f;
    bool fogDensSliderOn = false;
    float fogDensVal = 0.01f;
    float savedFogDensity = 0.01f;
    bool fogStartSliderOn = false;
    float fogStartVal = 0.f;
    float savedFogStart = 0.f;
    bool fogEndSliderOn = false;
    float fogEndVal = 300.f;
    float savedFogEnd = 300.f;
    bool shadowSliderOn = false;
    float shadowDistVal = 50.f;
    float savedShadowDist = 50.f;
    bool renderScaleSliderOn = false;
    float renderScaleVal = 1.f;
    float savedRenderScale = 1.f;
    bool lightSliderOn = false;
    float lightIntensityVal = 1.f;
    std::vector<std::pair<void*, float>> lightBaseIntensity;
    float uiScaleMul = 1.f;
    float gunPlatSize = 1.6f, gunCubeSize = 0.4f, gunLaunchForce = 10.f, gunMagnetRange = 8.f;
    float funSpawnScale = 1.f, rainSize = 0.35f, fireworkCount = 20.f, wallSize = 1.f, platformSize = 1.f;
    float shoveForce = 20.f, auraForce = 14.f, auraRadius = 4.f, blackholePull = 10.f, forcefieldPush = 18.f;
    void RestoreEngineOverrides();

    // ---- v3.5 Stage B: extended state for the large mod library
    Vector3 savedPos2{}, savedPos3{};
    bool hasSavedPos2 = false, hasSavedPos3 = false;
    float tracerWidth = 0.02f;
    float launchPowerMult = 1.f;
    float autoWalkSpeed = 3.f, autoJumpForce = 7.f, spinPlayerSpeed = 90.f;
    float fastFallMult = 1.35f, playerGravMult = 1.f;
    bool showDescBar = true, uiHaptics = false;
    float uiDistMul = 1.f;
    float objSlowFactor = 0.f, objSpeedCap = 50.f, objAngularDamp = 0.f;
    bool objGravityOff = false, objLevitateOn = false;
    bool objDragActive = false, objMassActive = false;
    bool objVerticalApplied = false;
    float objDragAdd = 0.f, objMassMul = 1.f, objRefreshAt = 0.f;
    bool playerGravApplied = false;
    std::vector<std::pair<void*, bool>> objGravitySaved;
    std::vector<std::pair<void*, float>> objDragBase, objMassBase;
    void ApplyObjectDrag(float add);
    void ApplyObjectMassScale(float mul);
    void ExtraTick(float rd);
    bool ambientRgbOn = false;
    float ambR = 0.212f, ambG = 0.227f, ambB = 0.259f;
    Color savedAmbientLightColor{0.212f, 0.227f, 0.259f, 1.f};
    bool fogRgbOn = false;
    float fogR = 0.5f, fogG = 0.5f, fogB = 0.5f;
    Color savedFogColor{0.5f, 0.5f, 0.5f, 1.f};
    bool reflectionSliderOn = false;
    float reflectionSliderVal = 1.f, savedReflectionVal = 1.f;
    bool lightRangeSliderOn = false;
    float lightRangeVal = 1.f;
    std::vector<std::pair<void*, float>> lightBaseRange;
    bool lightTintOn = false;
    float lightTintR = 1.f, lightTintG = 1.f, lightTintB = 1.f;
    std::vector<std::pair<void*, Color>> lightBaseColor;
    bool audioWobbleOn = false, audioTremoloOn = false, audioRandomOn = false;
    float audioWobbleDepth = 0.08f, audioWobbleRate = 1.5f;
    float audioTremoloDepth = 0.5f, audioTremoloRate = 5.f;
    float audioSpatialScale = 1.f, audioDopplerScale = 1.f, audioPitchMul = 1.f;
    int audioPriority = 128;
    int audioPitchMode = 0; // 0 normal, 1 chipmunk, 2 deep, 3 slow, 4 fast
    bool gunSpin = false, gunPull = false, gunPush = false, gunUnfreeze = false, gunAnchor = false;
    bool gunFlip = false, gunLevitate = false, gunResetVel = false, gunMassless = false, gunRotate = false;
    bool gunSpark = false, gunVibrate = false, gunShock = false, gunImplode = false, gunTrap = false, gunSmite = false;
    float gunScaleStep = 1.25f, gunSpinPower = 6.f, gunPushForce = 15.f;
    int gunDupeCount = 1;
    float blastRadius = 10.f, blastPower = 25.f, spinForce = 8.f, upForce = 15.f;
    int blastDirMode = 0;
    float objAngularCap = 0.f, objLiftPower = 2.5f, objGravMult = 1.f;
    float funOrbitRadius = 3.f, funSpawnRate = 0.2f;

    // ---- v3.6 game-specific tabs (Gorilla Tag / Animal Company / FG extras)
    bool isAc = false;
    int gtCat = -1, acCat = -1;
    bool inputLeftGrip = false;
    // GT tab
    bool gtTaggerScaleBaseSet = false;
    void* gtTaggerScaleBaseTagger = nullptr;
    Vector3 gtTaggerBaseScale{1.f, 1.f, 1.f};
    float gtTaggerScaleMult = 1.f;
    float gtNextTaggerScale = 0.f;
    bool gtTracerNearest = false;
    bool gtTracerNearestAuto = false;
    float gtNextJoinAt = 0.f;
    // FG extras
    Vector3 fgPlatColor{0.f, 0.f, 0.f};
    int fgPlatColorIdx = 0;
    bool fgHandPlatOn = false;
    void* fgPlatL = nullptr;
    void* fgPlatR = nullptr;
    void* fgPlatLMat = nullptr;
    void* fgPlatRMat = nullptr;
    bool fgRtFlyOn = false;
    // AC (Animal Company) state
    void* acPlayerCls = nullptr;
    void* acMoveCls = nullptr;
    void* acMoveMgrCls = nullptr;
    void* acNetPlayerCls = nullptr;
    void* acGliderCls = nullptr;
    void* acLocalPlayer = nullptr;
    void* acLocalNetPlayer = nullptr;
    void* acHandL = nullptr;
    void* acHandR = nullptr;
    float nextAcScan = 0.f;
    float nextAcHandScan = 0.f;
    float acNextLongApply = 0.f;
    float acNextSpeedApply = 0.f;
    bool acLongArmsOn = false;
    bool acLongBaseValid = false;
    void* acLongOwner = nullptr;
    void* acLongMove = nullptr;
    void* acLongTr = nullptr;
    bool acLongHasField = false;
    float acLongBaseField = 0.f;
    Vector3 acLongBaseScale{1.f, 1.f, 1.f};
    bool acSpeedBoostOn = false;
    void* acSpeedMove = nullptr;
    void* acSpeedPlayer = nullptr;
    void* acSpeedFields[6] = {};
    float acSpeedBase[6] = {};
    bool acSpeedNewLayout = false;
    float acSpeedCapBase = 0.f;
    bool acSpeedCapValid = false;
    bool acJoystickFlyOn = false;
    void* acJoyRb = nullptr;
    bool acJoyBaseGravity = true;
    bool acJoyBaseValid = false;
    bool acTriggerFlyOn = false;
    bool acPlatformsOn = false;
    void* acPlatL = nullptr;
    void* acPlatR = nullptr;
    void* acPlatLMat = nullptr;
    void* acPlatRMat = nullptr;
    bool acSpinBotOn = false;
    bool acExtendHitboxesOn = false;
    float acNextHitboxAt = 0.f;
    struct AcHitboxPatch { void* col = nullptr; int kind = 0; float origF = 0.f; Vector3 origV{}; };
    std::vector<AcHitboxPatch> acHitboxPatches;

    // ---- v3.6 UI redesign (appended after all earlier fields to preserve offsets)
    UiImage itemGlow[ITEM_SLOTS], itemTrack[ITEM_SLOTS], itemValBg[ITEM_SLOTS];
    UiText itemValT[ITEM_SLOTS];
    UiImage catGlow[MAX_CATS], catDot[MAX_CATS];
    UiText catNumT[MAX_CATS];
    UiImage brandBg, activeBg, descBg, descAccent, pageTrackBg, pageThumbBg, sideInfoBg, sideRule;
    UiText brandT, headerSubT, activeT, descTitleT, sideInfoT;
    int catLastPage[MAX_CATS] = {};
    int catGroup[MAX_CATS] = {};
    float uiGrpHoverT[MAX_GROUPS] = {};
    float uiGrpPressT[MAX_GROUPS] = {};
    float pageBarDragOffset = 0.f;

    // ---- v3.6 gun visual / hand-held blaster (appended to preserve earlier offsets)
    void* gunVisRoot = nullptr;
    std::vector<void*> gunVisAccentMats, gunVisCoreMats;
    void* gunFlashGo = nullptr;
    void* gunFlashMat = nullptr;
    bool gunFlashOn = false;
    bool gunVisOut = false;
    Vector3 gunMuzzlePos{};
    float gunRecoil = 0.f;
    float gunVisBob = 0.f;
    float navPageRepeatAt = 0.f, navCatRepeatAt = 0.f;
    int navPageDir = 0, navCatDir = 0;

    // ---- v3.7 The Day It Began (TDiB) support (appended to preserve earlier offsets)
    bool isTdib = false;
    int tdibCat = -1;
    void* tdibPlayerCls = nullptr;
    void* tdibRigCls = nullptr;
    void* tdibHealthCls = nullptr;
    void* tdibFirearmCls = nullptr;
    void* tdibMagCls = nullptr;
    void* tdibGrenadeCls = nullptr;
    void* tdibRecoilCls = nullptr;
    void* tdibDefCls = nullptr;
    void* tdibPouchCls = nullptr;
    void* tdibMgrCls = nullptr;
    void* tdibPvpCls = nullptr;
    void* tdibArmoryCls = nullptr;
    void* tdibCatCls = nullptr;
    void* tdibItemCls = nullptr;
    void* tdibAllowCls = nullptr;
    void* tdibTeleportCls = nullptr;
    void* tdibPlayerInst = nullptr;
    void* tdibLocalRig = nullptr;
    void* tdibMgrInst = nullptr;
    float nextTdibScan = 0.f;
    bool tdibLongArmsOn = false;
    float tdibArmBaseMax = 0.f, tdibArmBaseUnstick = 0.f;
    bool tdibArmBaseValid = false;
    bool tdibHighJumpOn = false;
    float tdibJumpBaseMax = 0.f, tdibJumpBaseMul = 0.f;
    bool tdibJumpBaseValid = false;
    float tdibScaleVal = 1.f;
    Vector3 tdibBaseScale{1.f, 1.f, 1.f};
    bool tdibScaleBaseValid = false;
    void* tdibScaleTarget = nullptr;
    float tdibSpeedLimitVal = 1.f;
    float tdibSpeedLimitBase = 0.f;
    bool tdibSpeedLimitBaseValid = false;
    bool tdibGodOn = false;
    bool tdibGodBaseValid = false;
    bool tdibGodBaseCanDie = true;
    float tdibGodBaseRegen = 0.f, tdibGodBaseRegenDelay = 0.f;
    bool tdibBleedBaseValid = false;
    float tdibBleedBase = 0.f;
    float tdibNextHealthPatch = 0.f;
    bool tdibNoBleedOn = false;
    void* tdibHealthInst = nullptr;
    bool tdibNoRecoilOn = false;
    struct TdibRecoilSave { void* obj = nullptr; float a = 0.f, b = 0.f, c = 0.f; };
    std::vector<TdibRecoilSave> tdibRecoilSaves;
    struct TdibDefSave {
        void* obj = nullptr;
        float spread1 = 0.f, spread2 = 0.f, rpm = 0.f;
        float kick = 0.f, climb = 0.f, side = 0.f, strength = 0.f;
        float damage = 0.f, range = 0.f, impact = 0.f;
        bool overPen = false;
        int fireMode = 0;
        int magCap = 0;
        float triggerPull = 0.f, triggerReset = 0.f;
    };
    std::vector<TdibDefSave> tdibDefSaves;
    bool tdibNoSpreadOn = false;
    bool tdibRapidFireOn = false;
    bool tdibInfAmmoOn = false;
    float tdibFireRateMult = 1.f, tdibDamageMult = 1.f, tdibRangeMult = 1.f, tdibImpactMult = 1.f, tdibMagSizeMult = 1.f;
    bool tdibAutoFireOn = false;
    bool tdibOverPenOn = false;
    bool tdibHairTriggerOn = false;
    bool tdibInfMagsOn = false;
    struct TdibGunModeSave { void* gun = nullptr; int mode = 0; };
    std::vector<TdibGunModeSave> tdibGunModes;
    struct TdibPouchSave { void* obj = nullptr; bool infinite = false; int reserve = 0; };
    std::vector<TdibPouchSave> tdibPouchSaves;
    struct TdibMagSave { void* mag = nullptr; int capacity = 0; };
    std::vector<TdibMagSave> tdibMagSaves;
    std::vector<void*> tdibGunCache;
    std::vector<void*> tdibMagCache;
    float tdibNextGunScan = 0.f;
    bool tdibGrenadeOn = false;
    struct TdibGrenadeSave { void* obj = nullptr; float fuse = 0.f, dmg = 0.f, inner = 0.f, outer = 0.f, push = 0.f; };
    std::vector<TdibGrenadeSave> tdibGrenadeSaves;
    float tdibGrenadeFuseVal = 2.5f, tdibGrenadeDmgMul = 2.f, tdibGrenadeRadiusMul = 1.5f;
    bool tdibRainbowOn = false;
    bool tdibColorBaseValid = false;
    Color tdibBaseColor{1.f, 1.f, 1.f, 1.f};
    int tdibColorIdx = 0;
    float tdibNextColour = 0.f;
    float tdibRainbowPhase = 0.f;
    int tdibTpIdx = 0;
    float tdibNextPatch = 0.f;
    float tdibNextGunPatch = 0.f;
    float tdibNextGrenadePatch = 0.f;
    // Instant Armory (no armory request cooldown)
    void* tdibArmoryCatalog = nullptr;
    bool tdibInstantArmoryOn = false;
    float tdibNextArmoryPatch = 0.f;
    struct TdibArmoryCatalogSave { void* obj = nullptr; float window = 0.f; };
    std::vector<TdibArmoryCatalogSave> tdibArmoryCatalogSaves;
    struct TdibArmoryItemSave { void* item = nullptr; int perWindow = 0; float ownWindow = 0.f; };
    std::vector<TdibArmoryItemSave> tdibArmoryItemSaves;
    std::vector<void*> tdibArmoryMenus;
    // Cached ArmoryAllowance containers + Clear methods and lazy Requisition hook state.
    void* tdibAllowUsesField = nullptr;
    void* tdibAllowUnconfField = nullptr;
    MethodRef tdibAllowUsesClear;
    MethodRef tdibAllowUnconfClear;
    bool tdibRequisitionHookTried = false;
    bool tdibRequisitionHookOk = false;
    struct TdibInfAmmoState {
        void* gun = nullptr;
        void* mag = nullptr;
        int lastCounter = 0;
        int cycleShots = 0;
        bool exhausted = false;
    };
    std::vector<TdibInfAmmoState> tdibInfAmmoStates;
    void* TdibArmoryCatalog();
    void TdibInstantArmoryTick();
    void TdibRestoreArmory();
    void TdibArmoryClearUses();
    void TdibArmoryIssueInstant();
    void TdibEnsureRequisitionHook();
    bool TdibTryInstantIssue(void* m, std::string* outName = nullptr);
    void ScanTdib();
    void TdibTick(float rd);
    void TdibRestoreAll();
    void TdibApplyLongArms(bool on);
    void TdibApplyHighJump(bool on);
    void TdibApplyScale(float mult, bool announce = false);
    void TdibApplySpeedLimit(float mult);
    void TdibApplyGod(bool on);
    void TdibApplyColour(Color c);
    void TdibRestoreColour();
    void TdibApplyColourPreset(int idx);
    void* TdibPlayer();
    void* TdibLocalRig();
    void* TdibManager();
    void* TdibLocalHealth();
    void TdibPatchWeapons();
    void TdibRestoreWeaponPatches();
    void TdibRestoreGunModes();
    void TdibRestorePouches();
    void TdibRestoreGunPatchesAll();
    bool TdibAnyGunModOn();
    void TdibRefreshGunPatches();
    void TdibInfAmmoTick();
    void TdibGunInfo();
    void TdibPatchGrenades();
    void TdibRestoreGrenades();
    void TdibHeal();
    void TdibTeleportNext();
    void TdibArmoryScroll(int dir);
    void BuildTdibTab();

    // ---- v3.7 Dumb Fun Sandbox ("Game of the year") support
    bool isDumb = false;
    int dumbCat = -1;
    void* dumbPlayerCls = nullptr;
    void* dumbNpcCls = nullptr;
    void* dumbAvatarCls = nullptr;
    void* dumbStatsCls = nullptr;
    void* dumbCheatCls = nullptr;
    void* dumbPlayerInst = nullptr;
    void* dumbStatsInst = nullptr;
    float nextDumbScan = 0.f;
    bool dumbLongArmsOn = false;
    float dumbArmBaseMax = 0.f, dumbArmBaseUnstick = 0.f;
    bool dumbArmBaseValid = false;
    bool dumbHighJumpOn = false;
    float dumbJumpBaseMax = 0.f, dumbJumpBaseMul = 0.f;
    bool dumbJumpBaseValid = false;
    float dumbScaleVal = 1.f;
    Vector3 dumbBaseScale{1.f, 1.f, 1.f};
    bool dumbScaleBaseValid = false;
    void* dumbScaleTarget = nullptr;
    float dumbSpeedLimitVal = 1.f;
    float dumbSpeedLimitBase = 0.f;
    bool dumbSpeedLimitBaseValid = false;
    bool dumbSlideyOn = false;
    float dumbSlideBase = 0.f;
    bool dumbSlideBaseValid = false;
    bool dumbEspAuto = false;
    // Dumb gun/weapon mods (raw-field, per-instance saved baselines)
    void* dumbGunCls = nullptr;
    float dumbFireRateMult = 1.f, dumbDamageMult = 1.f, dumbRangeMult = 1.f, dumbKnockMult = 1.f;
    bool dumbInfAmmoOn = false, dumbAutoFireOn = false;
    static constexpr int DUMB_GUN_SLOTS = 16;
    void* dumbGunPtr[DUMB_GUN_SLOTS] = {};
    float dumbGunBaseC4[DUMB_GUN_SLOTS] = {};
    float dumbGunBaseDmg[DUMB_GUN_SLOTS] = {};
    float dumbGunBaseRange[DUMB_GUN_SLOTS] = {};
    float dumbGunBaseKnock[DUMB_GUN_SLOTS] = {};
    unsigned char dumbGunBaseAuto[DUMB_GUN_SLOTS] = {};
    float nextDumbGunScan = 0.f;
    void ScanDumb();
    void DumbTick(float rd);
    void DumbRestoreAll();
    void DumbApplyLongArms(bool on);
    void DumbApplyHighJump(bool on);
    void DumbApplyScale(float mult, bool announce = false);
    void DumbApplySpeedLimit(float mult);
    void DumbApplySlide(bool on);
    void DumbRespawn();
    void DumbTeleportNearestNpc();
    void DumbGunTick(float rd);
    void DumbGunScan(bool refresh);
    void DumbGunApply();
    void DumbGunRestore();
    void DumbGunInfo();
    void DumbGunResetState();
    void* DumbPlayer();
    void* DumbStats();
    void* FindPlayermodel(void* cam);
    void BuildDumbTab();

    // ---- v3.7 Kord support (Svyaz LiteNetLib realtime + GorillaLocomotion.Player)
    bool isKord = false;
    int kordCat = -1;
    void* kordPlayerCls = nullptr;
    void* kordAvatarCls = nullptr;
    void* kordAvatarMgrCls = nullptr;
    void* kordRealtimeCls = nullptr;
    void* kordAutoReconnectCls = nullptr;
    void* kordAutoReconnectBaseCls = nullptr;
    void* kordLurkerCls = nullptr;
    void* kordLurkerBaseCls = nullptr;
    void* kordLurkerSpawnerCls = nullptr;
    void* kordLurkerSpawnerBaseCls = nullptr;
    void* kordAfkCls = nullptr;
    void* kordPlayerInst = nullptr;
    void* kordAvatarMgrInst = nullptr;
    void* kordRealtimeInst = nullptr;
    void* kordLocalAvatar = nullptr;
    void* kordAutoReconnectInst = nullptr;
    void* kordAfkInst = nullptr;
    float nextKordScan = 0.f;
    float nextKordPlayerTry = 0.f;
    bool kordLongArmsOn = false, kordHighJumpOn = false, kordSlideyOn = false;
    float kordSpeedLimitVal = 1.f;
    bool kordTuneBaseValid = false;
    void* kordTuneTarget = nullptr;
    float kordArmBaseMax = 1.5f, kordArmBaseUnstick = 1.f;
    float kordJumpBaseMax = 10.f, kordJumpBaseMul = 1.1f;
    float kordSpeedBase = 0.4f, kordSlideBase = 0.03f;
    float kordNextPatch = 0.f;
    float kordScaleVal = 1.f;
    Vector3 kordBaseScale{1.f, 1.f, 1.f};
    bool kordScaleBaseValid = false;
    void* kordScaleTarget = nullptr;
    float kordRetryVal = 3.f, kordRetryBase = 3.f;
    bool kordRetryBaseValid = false;
    void* kordRetryTarget = nullptr;
    void KordEnsureClasses();
    void* KordPlayer();
    void* KordAvatarManager();
    void* KordLocalAvatar();
    void* KordRealtime();
    void* KordAutoReconnect();
    void* KordAfk();
    void* KordLurkerSpawner();
    void* KordLurkerTemplate();
    void* KordFindLurker(bool activeOnly);
    std::vector<void*> KordActiveLurkers();
    void ScanKord();
    void KordTick(float rd);
    void KordRestoreAll();
    void KordApplyTuning();
    void KordApplyScale(float mult, bool announce = false);
    void KordApplyReconnectDelay(float v);
    void KordLurkerInfo();
    void KordSpawnerInfo();
    void KordPullLurker();
    void KordClearLurkers();
    void KordShowRoomInfo();
    void KordShowServerInfo();
    void KordShowPlayerList();
    void KordShowAutoReconnectInfo();
    void KordShowAfkInfo();
    void KordResetAfk();
    void KordSafeReconnect();
    void KordRebind();
    void BuildKordTab();

    // ---- v3.7 generic Unity IL2CPP fallback
    bool isGeneric = false;
    int genericCat = -1;
    struct GenericDiag {
        int images = 0;
        int classes = 0;
        int monoBehaviours = 0;
        int renderers = 0;
        int skinned = 0;
        int candidates = 0;
        int localTargets = 0;
    };
    GenericDiag genericDiag;
    int genericEspMode = 0; // 0 = Characters (Auto), 1 = All Meshes (Slow)
    float nextGenericScan = 0.f;
    void ScanGeneric(bool force = false);
    void BuildUniversalTab();
    void ResetGeneric();
    std::string GenericSummary() const;

    // ---- v3.7 shared cool platforms (FG / GT / AC / TDiB)
    struct CoolPlat {
        void* go = nullptr; void* rend = nullptr; void* mat = nullptr;
        void* glowGo = nullptr; void* glowRend = nullptr; void* glowMat = nullptr;
        void* coreGo = nullptr; void* coreRend = nullptr; void* coreMat = nullptr;
        bool active = false;
        bool latched = false;
        float phase = 0.f;
        Vector3 anchorPos;
        Quaternion anchorRot;
        float anchorSize = 1.f;
    };
    CoolPlat coolPlatL, coolPlatR;
    std::vector<CoolPlat> coolSpawned;
    bool coolPlatOn = false;
    bool coolPlatGtOn = false, coolPlatFgOn = false, coolPlatAcOn = false, coolPlatTdibOn = false, coolPlatDumbOn = false;
    bool coolPlatGenericOn = false;
    bool coolPlatUniOn = false;
    int coolPlatColorIdx = 0;
    float coolPlatTime = 0.f;
    void CoolPlatformsTick(float rd);
    void CoolPlatformsSetEnabled(int src, bool on);
    void CoolPlatformsOff();
    void CoolPlatformsDestroy();
    void CoolPlatUpdate(CoolPlat& p, bool held, bool left, float rd);
    void CoolPlatCreate(CoolPlat& p, bool left);
    Color CoolPlatColor(int idx, float t, float alpha);
    void ApplyPlatformColorIdx(int idx);
    void SpawnCoolPlatformAt(Vector3 pos, float scale, const char* name);
    void SpawnCoolPlatformAtFeet();
    void SpawnCoolGunPlatform(Vector3 pos, float psz);
    void SpawnCoolPlatformAtAim();
    void SpawnCoolPlatformStairs();
    void ClearCoolPlatformsSpawned();
    void ShowCoolPlatformInfo();

    // ---- core
    void Start();
    void Tick();
    void TryTickFromHook();
    void EnsureRefs(bool force = false);
    void EnsureCamera();
    void EnsurePlayer(bool force = false);
    void BindPlayerFromCollider(void* collider);
    void BindPlayerNearest();
    void BindPlayerToComponent(void* comp);
    bool IsPlayerObject(void* go);
    Vector3 PlayerPos();
    void SetPlayerPos(Vector3 p);
    void ZeroPlayerVelocity();
    void SetAimHand(void* tr);
    void RefreshAimHand();
    void UpdateInput();
    Ray CamRay();
    void Notify(const std::string& s, float seconds = 4.f);
    void Haptic(float amp = 0.45f, float dur = 0.05f);
    bool RaycastWorld(Ray r, RaycastHit& hit);
    void* ColliderFromHit(const RaycastHit& hit);
    void* FindObjectFromInstanceId(int id);
    bool IsOurObject(void* go);
    void InstallHooks();

    // ---- mods
    Mod* AddMod(int cat, const char* id, const char* label, ModType type,
                std::function<void(bool)> onToggle = nullptr,
                std::function<void()> onAction = nullptr,
                std::function<void(int)> onCycle = nullptr,
                std::initializer_list<const char*> values = {},
                bool danger = false,
                std::function<void(float)> onTick = nullptr,
                const char* desc = nullptr);
    Mod* AddSlider(int cat, const char* id, const char* label, float mn, float mx, float step, float def,
                   std::function<void(float)> onSlide, const char* unit = "", int decimals = 0,
                   const char* desc = nullptr);
    void SetModDesc(const char* id, const char* desc);
    void ApplyBuiltinDescriptions();
    std::string ModDesc(const Mod& m) const;
    void BuildMoreMods();
    void SetSliderValue(Mod& m, float v, bool notifyChange = false);
    Mod* FindMod(const char* id);
    void BuildMods();
    void BuildUniversalExtras();
    void BuildMainMods();
    void BuildMovementMods();
    void BuildPlayerMods();
    void BuildCombatMods();
    void BuildGunMods();
    void BuildVisualMods();
    void BuildWorldMods();
    void BuildAudioMods();
    void BuildFunMods();
    void BuildSettingsMods();
    void BuildExtraMods();
    void ActivateMod(Mod& m);
    void ResetAllMods();
    void ModsTick(float dt, float realDt);
    void FlyTick(float dt);
    void SpeedTick(float dt);
    void EnforceFreeze();
    void GunTick();
    void HandleWorldClick();
    void SpawnGunObject(bool platform, const RaycastHit* hit, Ray r);
    void ClearSpawned();
    void ToggleLights(bool on);
    void ToggleFreezePhysics(bool on);
    void ToggleNoclip(bool on);
    void ToggleFreezePlayer(bool on);
    void ReleaseGrab();
    void UpdateESP(float now);
    bool NetPrefabScannerActive() const;
    void ToggleNetPrefabScanner(bool on);
    void NetPrefabScanNow();
    void ResetNetPrefabScanner();
    void NetSpawnRefreshList();
    void NetSpawnCycleTarget(int dir);
    void NetSpawnSelectTarget(int idx);
    void NetSpawnSyncMod();
    void NetSpawnAt(int where, int kind);
    void NetSpawnClear();
    std::string NetSpawnTargetName() const;
    // v5.0 net prefab browser + spawn presets
    void NetSpawnSyncModeMods();
    void NetSpawnInfo();
    void NetSpawnUseTarget();
    void NetPresetCycleSlot(int dir);
    void NetPresetSave();
    void NetPresetLoad();
    void NetPresetSpawn();
    void NetPresetClear();
    void NetPresetInfo();
    struct NetSpawnPreset { bool valid = false; std::string target; int where = 0; int kind = 0; };
    NetSpawnPreset netPresets[3];
    int netPresetSlot = 0;
    int netSpawnWhere = 0, netSpawnKind = 0;
    // v4.3 game-lag prefab storm (separate tracking from the normal net spawner).
    int NetSpawnLagCandidates();
    int NetSpawnLagStorm(const Vector3& pos, int count, int maxActive);
    int NetSpawnLagCleanup();
    int NetSpawnTargetCount() const;
    void CleanupOverlayPools();
    void* EnsureMarker(int idx);
    LineObj* EnsureLine(int idx);
    void SetMarker(int idx, Vector3 pos, float scale, Color c);
    void HideMarker(int idx);
    void SetLine(int idx, Vector3 a, Vector3 b, Color c);
    void HideLine(int idx);
    void EnsureTag(int idx);
    void SetTag(int idx, Vector3 pos, const std::string& text, Color c);
    void HideTag(int idx);
    void SetTimeScaleIdx(int idx);
    void SetGravityIdx(int idx);
    void SetFpsCapIdx(int idx);
    void SetFovIdx(int idx);
    void SetFarIdx(int idx);
    void SetMenuScaleIdx(int idx);
    void SetMenuDistIdx(int idx);
    void SetUiAnchor(int mode);
    void ApplyUiScale();
    void BuildGameTabs();
    void BuildGtTab();
    void BuildFgTabExtras();
    void BuildAcTab();
    void ResetGameTabs();
    void NetSetMaster();
    void NetKickAll();
    void NetLagAll();
    void GtJoinRoomCode(const std::string& code);
    void GtConnectRegion(const char* region);
    void GtJoinPublicRoom();
    void GtDisconnect();
    void ApplyGtTaggerScale(float mult, bool announce = false);
    void RestoreGtTaggerScale();
    void FgExtrasTick(float rd);
    void FgPlatformsOff();
    void FgDestroyPlatforms();
    void AcDestroyPlatforms();
    void AcPlatformsOff();
    void ScanAc();
    void AcTick(float rd);
    void* AcLocalPlayer();
    void* AcResolveMovement(void* player);
    void* AcLocalNetPlayer();
    bool AcNetIsLocal(void* np);
    void* AcRigRootGo(void* np);
    void AcApplyLongArms();
    void AcRestoreLongArms();
    void AcApplySpeedBoost();
    void AcRestoreSpeedBoost();
    void AcRestoreJoystickFly();
    void AcRestoreHitboxes();

    // ---- game-specific tuning helpers
    void ScanGt();
    void* GtPlayer();
    void* GtTagger();
    void* GtLocalRig();
    void* GtPnc();
    bool GtInWater();
    void ApplyGtTuning();
    void ApplyPlayerScale(float mult);
    void GtTick(float rd);
    void ScanFg();
    void ApplyFgJumpTuning(bool notify = true);
    void* FgPlayer();
    void* FgEasy();
    void* FgPunch();
    void* FgHeart();
    void* FgRig();
    std::vector<void*> FgClimbs();
    void ApplyArmReach(float mult);
    void* FindHandTransform(bool right);
    void ScanAudio();
    void ApplyAudio();
    void RestoreAudio();
    void SetAltGravity(int mode, bool on);
    void TogglePlayerInvisible(bool on);
    void ToggleNametags(bool on);
    void ToggleOtherPlayers(bool on);
    void TogglePartyLights(bool on);
    void ToggleRainbowWorld(bool on);
    void ToggleRainbowPlayer(bool on);
    void ToggleScaleObjects(bool big, bool on);
    void ClearFunObjects();
    void SpawnFunBall(bool sphere, bool atAim, bool randomColor);
    void Shockwave(bool inward);
    void FunTick(float rd);
    void CombatTick(float rd);
    void GunModeClick(const RaycastHit* hit, void* col, Ray r);
    bool PunchFallbackClick(Ray r);
        void EnsureGunLaser();
    void UpdateGunLaser();
    bool HasGunModOn() const;
    bool GunOutWanted() const;
    void EnsureGunVisual();
    void UpdateGunVisual(float rd);
    void GatherPlayerRenderers(std::vector<void*>& out);
    void FireGunAtAim();
    void SpawnFireworks();
    void SpawnWallAtAim();
    void SpawnPlatformAtFeet();
    void LaunchNearby();
    void FreezeNearby();
    void AuraPush();
    void AuraPull();
    void SlowNearby();
    void TornadoTick();
    void BuildFgMonsterMods();
    void BuildServerMods();
    void CaptureNetRigBase();
    bool ApplyNetRigColor(float r, float g, float b);
    void RestoreNetRigColor();
    void ApplyNetRigPreset(int idx);
    void CopyNearestPlayerLook();
    bool EquipNetRigCosmetics(const std::string& badge, const std::string& face,
                              const std::string& hat, const std::string& holdable,
                              const std::string& pbadge, const std::string& pface,
                              const std::string& phat, const std::string& pholdable);
    void ToggleNetAntiAfk(bool on);
    void TickNetAntiAfk();
    void ShowServerInfo();
    void ShowPlayerList();
    void ShowRigInfo();

    // ---- UI
    void ResolveFont();
    void PinUiHandle(void* obj);
    void PinOverlayHandle(void* obj);
    void CreateUI();
    void DestroyUI();
    void EnsureUI();
    void SyncUiCanvasCamera();
    void HealUiGraphics(const char* reason);
    void BuildUiText(UiText& t, const char* name, float x, float y, float w, float h,
                     int fontSize, int align, bool bold);
    void BuildUiImage(UiImage& im, const char* name, float x, float y, float w, float h);
    void SetUiImageColor(UiImage& im, Color c, bool force = false);
    void SetUiTextString(UiText& t, const std::string& s, bool force = false);
    void SetUiTextColor(UiText& t, Color c, bool force = false);
    void PositionUiText(UiText& t, float x, float y, float w, float h);
    void PositionUiImage(UiImage& im, float x, float y, float w, float h);
    void PositionSliderSlot(int i, float rowX, float rowY, float scale);
    void RefreshLayout();
    void RefreshTexts();
    void RefreshColors(bool force = false);
    std::string ModLabel(const Mod& m);
    void AssignGroups();
    const std::vector<std::string>& GroupNames(int cat) const;
    const std::vector<int>& VisibleMods(int cat) const;
    int VisibleModCount(int cat) const;
    Mod* VisibleModAt(int cat, int visIdx);
    const Mod* VisibleModAt(int cat, int visIdx) const;
    Rect GroupTabRect(int g, int count) const;
    void SetGroup(int g);
    Rect CatRect(int i) const;
    Rect ItemRect(int i) const;
    void SetCategory(int idx);
    void SetPage(int p, int dir = 0);
    void ScrubPageFromY(float py, bool finish = false);
    void HandleMenuPointer();
    bool MenuPointerLocal(Vector3& outPx, bool& inside);
    bool HandTouchLocal(Vector3& outPx, bool& inside);
    void ResetHandTouch();
    int HitTestUI(float px, float py) const;
    void EnsurePointerDot();
    void UpdatePointerDot(Vector3 worldPos, bool visible, Color c);
    void EnsurePointerLine();
    void UpdatePointerLine(Vector3 from, Vector3 to, bool visible, Color c);
    void HandleSlotClick(int slot);
    void ApplyTheme(int idx);
    void ApplyUiStyle(int idx);
    void UpdateUiAnchor();
    void AnimateUI(float rd);
    void ResetAnimatedPositions();
    int AnimIndexForSlot(int slot) const;
    Color Accent(float a = 1.f) const;
    Color Accent2(float a = 1.f) const;

    // ---- in-menu on-panel robot voice keyboard (appended to preserve offsets)
    struct KbKey {
        UiImage bg;
        UiText label;
        Rect rect;
        std::string out;
        int action = 0; // 0 append out, 1 space, 2 backspace, 3 clear, 4 cancel, 5 done
    };
    std::vector<KbKey> kbKeys;
    UiImage kbPanel, kbPreviewBg;
    UiText kbPreviewT, kbHintT;
    std::vector<float> kbHoverT, kbPressT;
    int kbHover = -1, kbLastHover = -2;
    bool kbUiShown = false;
    void BuildKeyboardUI();
    void HideNormalContentForKeyboard();
    void SetKeyboardUiVisible(bool on);
    int HitTestKeyboard(float px, float py) const;
    void HandleKeyboardPointer();
    void RefreshKeyboard(float rd);

    // ---- v4.0 HUGE update: extra UI polish + server/admin state (appended to preserve offsets)
    bool uiAmbientFx = true;
    bool uiGlowOn = true;
    int uiTransitionIdx = 0; // 0 Slide, 1 Fade, 2 Zoom, 3 Bounce
    float uiFadeT = 0.f;
    float uiGlowPhase = 0.f;
    int uiSoundTestIdx = -1;
    float uiSoundTestNext = 0.f;
    bool uiStartupPlayed = false;
    bool netAdminOn = false;
    int netAdminMode = 0; // 0 Admin+Owner, 1 Admin, 2 Owner, 3 Moderator, 4 Developer
    float netAdminNextApply = 0.f;
    bool netAdminMasterWanted = false;
    bool netAdminLocalFlagsTried = false;
    int netAdminFlagCount = 0;
    std::string netAdminLastSummary;
    bool netRegionLockOn = false;
    // TDiB synced identity state
    int tdibUserIdx = 0;
    int tdibCosPresetIdx = 0;
    bool tdibUserBaseValid = false;
    std::string tdibBaseUsername;
    bool tdibCosBaseValid = false;
    // GT synced rig state
    int gtRigColorIdx = 0;
    bool gtRigRainbowOn = false;
    float gtRigNextApply = 0.f;
    bool gtNameBaseValid = false;
    std::string gtBaseName;
    bool gtRigHideOn = false;
    // FG extra synced state
    bool fgRigHideOn = false;
    // huge mods builders/helpers
    void BuildHugeMods();
    void HugeTick(float rd);
    void HugeAdminApply(bool on, bool announce = true);
    void HugeAdminTick(float rd);
    void HugeShowAdminProps();
    bool HugeSetSyncedPrivileges(bool on);
    void HugeTdibApplyUsername(int idx);
    void HugeTdibApplyCosmetics(int idx);
    void HugeTdibRestoreIdentity();
    void HugeGtApplyColor(int idx);
    void HugeGtApplyRainbow(bool on);
    void HugeGtApplyHide(bool on);
    void HugeGtRestoreRig();
    void HugeFgApplyHide(bool on);
    void HugeNetEvent(int kind);
    std::string ThemeName(int idx) const;
    std::string StyleName(int idx) const;

    // ---- v4.1: Trolling tab state, Home/Back navigation history + buttons (appended)
    struct NavEntry { int cat = 0; int page = 0; int group = 0; };
    NavEntry navHist[24];
    int navHistCount = 0;
    bool navNoPush = false;
    bool trollChaosOn = false;
    bool trollAutoFireOn = false;
    bool trollGreaseOn = false;
    bool trollAutoBroadcastOn = false;
    float trollGreaseSavedDrag = 0.f;
    float trollChaosRate = 0.8f;
    float trollChaosNext = 0.f;
    float trollFireNext = 0.f;
    float trollGreaseNext = 0.f;
    float trollBcastNext = 0.f;
    int trollChaosStep = 0;
    UiImage homeBg, backBg;
    UiText homeT, backT;
    void BuildTrollMods();
    void TrollTick(float rd);
    void TrollTargetCycle(int dir);
    void TrollTargetBurst(int kind);
    void TrollTargetKick();
    // ---- v4.3: universal network lag + auto-detected cosmetics
    void BuildLagMods();
    void LagTick(float rd);
    void LagReset();
    void BuildCosmeticMods();
    void CosmeticsTick(float rd);
    void CosmeticsReset();
    void PushNavHistory();
    void NavHome();
    void NavBack();

    // ---- v4.1.2 reusable dropdown selector popup (appended to preserve offsets)
    static constexpr int DD_SLOTS = 7; // visible option rows in the popup
    int ddOpenSlot = -1;               // row slot (100+i) whose dropdown is open, -1 = closed
    int ddHoverOpt = -1;               // absolute option index hovered, -1 = none
    int ddScroll = 0;                  // first visible option index
    UiImage ddPanelBg, ddTitleBg, ddScrollTrack, ddScrollThumb;
    UiText ddTitleT, ddHintT;
    UiImage ddOptBg[DD_SLOTS], ddOptAccent[DD_SLOTS];
    UiText ddOptT[DD_SLOTS];
    bool DropdownOpen() const { return ddOpenSlot >= 0; }
    const Mod* DropdownMod() const;
    Mod* DropdownMod();
    void OpenDropdown(int slot);
    void CloseDropdown(bool sound = false);
    void ClampDropdownScroll();
    void SelectDropdownOption(int absIdx);
    void ScrollDropdown(int delta);

    // ---- v4.3.2: mod-list caches, UI throttling + pointer state caches (appended)
    int modCacheEpoch = 1;
    mutable int groupCacheEpoch[MAX_CATS] = {};
    mutable int groupCacheCnt[MAX_CATS] = {};
    mutable std::vector<std::string> groupCache[MAX_CATS];
    mutable int visCacheEpoch[MAX_CATS] = {};
    mutable int visCacheCnt[MAX_CATS] = {};
    mutable int visCacheGroup[MAX_CATS] = {};
    mutable std::vector<int> visCache[MAX_CATS];
    float uiNextColorRefresh = 0.f;
    float uiRootScaleApplied = -1.f;
    float uiCanvasAlphaApplied = -1.f;
    bool pointerDotActive = false;
    bool pointerDotPosValid = false;
    bool pointerDotColValid = false;
    Vector3 pointerDotPos{};
    Color pointerDotCol{1, 1, 1, 1};
    float pointerDotScale = -1.f;
    bool pointerLinePosValid = false;
    bool pointerLineColValid = false;
    Vector3 pointerLineP0{}, pointerLineP1{};
    Color pointerLineCol{1, 1, 1, 1};

    // ---- v4.5: searchable mod list (appended to preserve offsets)
    struct SearchHit { int cat = 0; int mod = 0; };
    bool searchActive = false;
    bool searchTyping = false;
    std::string searchQuery, searchDraft, searchBackup;
    std::vector<SearchHit> searchHits;
    int searchEpoch = -1;
    UiImage searchBg;
    UiText searchT;
    void RefreshSearchHits();
    void OpenSearchKeyboard();
    void CloseSearchKeyboard(bool commit);
    void ExitSearch();
    bool SearchActive() const { return searchActive; }

    // ---- v5.1.2: handheld click point ball follows the free gorilla HAND transform
    // (rig rightHandTransform/leftHandTransform, fallback tracked hand transform)
    // instead of the index fingertip bone, which jittered / glitched in play.
    void* uiTouchRigHand = nullptr;
    Vector3 uiTouchPoint{};
    bool uiTouchPointValid = false;
    // ---- v4.9.3: press latch + block re-press from behind the panel
    bool uiTouchPressFired = false;
    bool uiTouchBlocked = false;
    // ---- v4.9.3: freeze the handheld panel's world pose while the free hand is near/pressing it
    bool hhLocked = false;
    Vector3 hhLockPos{}, hhLockHandPos{};
    Quaternion hhLockRot{};
    float hhRelockAt = 0.f;
    bool hhSmoothValid = false;
    Vector3 hhSmoothLocal{};
    void* ResolveGtFingertip(bool right, void* rig);

    // ---- v5.0 persistence, mod profiles, favorites / recent, ESP tags
    struct SavedModState {
        int cat = 0;
        std::string id;
        char kind = 't'; // t = toggle, c = cycle, s = slider
        bool b = false;
        int i = 0;
        float f = 0.f;
    };
    struct ModProfile { std::vector<SavedModState> states; };
    ModProfile modProfiles[3];
    int profileSlot = 0;
    std::vector<std::string> recentByCat[MAX_CATS];
    bool storeLoaded = false;
    bool IsPersistedSettingId(const std::string& id) const;
    void SaveStoreState();
    void LoadStoreState();
    void ToggleFavorite(Mod& m);
    void RecordRecentMod(int cat, const std::string& id);
    void RefreshGroupAfterModListChange();
    void SaveProfile(int slot);
    void ApplyProfile(int slot);
    void DeleteProfile(int slot);
    void ShowProfileInfo();
};

extern Menu* g_menu;
void* FindClassAnywhere(const char* name);
void Start();

} // namespace UM

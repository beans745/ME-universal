#pragma once

#include <cstdint>

namespace pvsdk {

// Compact skeleton representation for ESP. Up to 22 key bones from the avatar's
// own reference skeleton (Root, spine chain, head, arms, hands, legs, feet).
// Positions are world-space Unreal centimetres.
constexpr int kEspMaxBones = 22;

struct EspBone {
    float pos[3] = {};
    signed char parent = -1;   // index into EspTarget::bones, or -1
    signed char pad[3] = {};
};

// One tracked player marker in world space. The OpenXR overlay projects these
// points with the live per-eye OpenXR view pose and FOV, so boxes, names and
// skeleton lines stay attached to the player from both eyes.
struct EspTarget {
    float head[3] = {};     // world-space head position (cm)
    float feet[3] = {};     // world-space feet position (cm)
    float distance = 0.f;   // meters from the local head camera
    float health = 0.f;
    float maxHealth = 0.f;
    int team = -1;
    bool enemy = true;
    bool dead = false;
    int boneCount = 0;
    EspBone bones[kEspMaxBones];
    char name[32] = {};
};

// Called once when the OpenXR instance is bound (library ready inside Pavlov).
void init();

// Called every OpenXR frame from the overlay, even while the menu is closed.
void tick();

// Overlay-owned thumbstick sample for Fly Mode (OpenXR axes: x right, y up/
// forward). Pass menuOpen=true to force zero flight input while the menu is
// open; flight never consumes trigger input so shooting remains functional.
void set_controller_input(float lx, float ly, float rx, float ry, bool menuOpen);

// UI -> SDK state notifications. category/mod IDs are stable and match menu_mods.cpp.
void on_mod_changed(const char* categoryId, const char* modId, int type, bool on, int cycleIndex, float value);
void on_mod_action(const char* categoryId, const char* modId);
void reset_all();

void ui_log(const char* msg);  // menu-side diagnostic log line (forwarded to logcat)
const char* status();        // short one-line state for the Home dashboard / debug line
const char* probe_report();  // cached multi-line diagnostic report
const char* run_probe();     // forces a fresh UE runtime scan and returns the report

struct EspStyle {
    bool enabled = false;      // master Player ESP toggle (gates marker drawing)
    bool names = false;
    bool distance = false;
    bool health = false;
    bool teamColors = false;
    bool boxes = false;
    bool lines = false;
    bool skeleton = false;
    // v0.4.0 visual options (overlay-only decorations).
    int boxStyle = 0;          // 0 full box, 1 corner brackets, 2 minimal
    bool tracers = false;      // line from lower view centre to each target
    bool headRing = false;     // ring at the head position
    int distanceUnit = 0;      // 0 metres, 1 feet
    bool healthNumbers = false;  // numeric current health beside the bar
    int enemyColor = 0;        // 0 red, 1 amber, 2 cyan, 3 magenta, 4 green
    float alpha = 0.9f;        // global marker opacity
    float textScale = 1.0f;    // marker text size multiplier
    bool boxFill = false;      // translucent box fill
    bool aimFovCircle = false; // FOV cone ring for aimbot
    float aimFovDeg = 25.f;
};

// ESP support. esp_active() is safe to call every frame; esp_targets() copies
// the latest world-space markers into the caller's buffer; esp_style() returns
// which optional marker decorations are enabled in the menu.
bool esp_active();
bool aim_fov_ring_active();
EspStyle esp_style();
int esp_targets(EspTarget* out, int maxTargets);
int esp_count();
// Local head-camera world transform (Unreal centimetres / FQuat) refreshed with
// the latest ESP target scan. Used by the OpenXR overlay to map Unreal world
// directions into the live per-eye OpenXR view frames.
bool esp_camera(double t[3], double q[4]);

// Fire-time aim override, invoked by the Frida hook installed in
// frida/pavlov_spawn.js on the authoritative bullet-spawn path.
bool fire_aim_override(uintptr_t pc, uintptr_t params);
void set_fire_hook_ready(bool ready);
// Loader registers the live ProcessEvent address via pv_set_pump_target and
// signals pv_pump_hook_ready(1) only after Interceptor.attach succeeded (Frida
// rewrites the prologue bytes in place, so the native prologue check accepts
// the registered target once ready).
void set_pump_hook_ready(bool ready);

}  // namespace pvsdk

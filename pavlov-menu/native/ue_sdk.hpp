#pragma once

namespace pvsdk {

// One projected enemy/player marker for the ESP HUD layer.
struct EspTarget {
    float x = 0.f;          // normalized screen X (0 = left, 1 = right)
    float y = 0.f;          // normalized screen Y (0 = top, 1 = bottom)
    float distance = 0.f;   // meters from the local head camera
    float health = 0.f;
    float maxHealth = 0.f;
    int team = -1;
    bool enemy = true;
    char name[32] = {};
};

// Called once when the OpenXR instance is bound (library ready inside Pavlov).
void init();

// Called every OpenXR frame from the overlay, even while the menu is closed.
void tick();

// UI -> SDK state notifications. category/mod IDs are stable and match menu_mods.cpp.
void on_mod_changed(const char* categoryId, const char* modId, int type, bool on, int cycleIndex, float value);
void on_mod_action(const char* categoryId, const char* modId);
void reset_all();

const char* status();        // short one-line state for the Home dashboard / debug line
const char* probe_report();  // cached multi-line diagnostic report
const char* run_probe();     // forces a fresh UE runtime scan and returns the report

struct EspStyle {
    bool names = false;
    bool distance = false;
    bool health = false;
    bool teamColors = false;
    bool boxes = false;
    bool lines = false;
};

// ESP HUD support. esp_active() is safe to call every frame; esp_targets()
// copies the latest projected markers into the caller's buffer; esp_style()
// returns which optional marker decorations are enabled in the menu.
bool esp_active();
EspStyle esp_style();
int esp_targets(EspTarget* out, int maxTargets);
int esp_count();

}  // namespace pvsdk

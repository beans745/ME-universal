#pragma once

namespace pvsdk {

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

}  // namespace pvsdk

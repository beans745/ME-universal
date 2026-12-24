#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace pvui {

// Toggle/Cycle/Action/Slider keep their historic numeric values because the SDK
// stores this int in ModState.type (0=toggle, 1=cycle, 3=slider). Dropdown is a
// menu-side control that reuses ModValue.cycle; menu_ui reports it to the SDK
// as Cycle so existing SDK state handling stays intact.
enum class ModType : uint8_t { Toggle = 0, Cycle = 1, Action = 2, Slider = 3, Dropdown = 4 };

struct ModDef {
    std::string id;      // stable unique id, e.g. "movement_flyspeed"
    std::string name;    // short label shown in the list
    std::string desc;    // full description shown under the row and in the detail bar
    ModType type = ModType::Toggle;
    std::vector<std::string> options;  // Cycle only
    float minValue = 0.f, maxValue = 1.f, defaultValue = 0.f, step = 0.05f;
    const char* badge = nullptr;       // "RISK", "HOST", "LOCAL", "ACTION", "SDK"... or nullptr
    bool risky = false;                // styled with a red/orange accent and warning tooltip
};

struct CategoryDef {
    std::string id;    // stable category id
    std::string name;  // sidebar label
    std::string tagline;
    std::vector<ModDef> mods;
};

struct ModValue {
    bool on = false;
    int cycle = 0;
    float value = 0.f;
    float visualValue = 0.f;  // smooth slider display
    double actionFlashUntil = 0.0;
    double lastChanged = 0.0;
};

const std::vector<CategoryDef>& categories();
const CategoryDef& home_category();
std::vector<ModValue>& values();
int total_mod_count();
void reset_values_to_defaults(std::vector<ModValue>& out);

}  // namespace pvui

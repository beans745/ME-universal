#pragma once
#include <cstdint>

namespace pvui {

struct Settings {
    int theme = 0;
    int style = 0;
    float opacity = 0.94f;
    bool animate = true;
    bool handDock = false;
    bool followHead = false;
    bool large = false;
    bool cursor = true;
    bool descriptions = true;
    bool riskyBadge = true;
    bool compact = false;
    bool highContrast = false;
    bool sounds = true;
    bool confirmRisky = true;
    bool showTags = true;
    int pageSize = 8;
};

void init();      // create fonts and style, called after ImGui::CreateContext + backend init
void shutdown();  // free cached UI strings (ImGui context is destroyed by overlay)
void draw();      // ImGui::NewFrame() ... ImGui::Render() for one overlay frame
const Settings& settings();
bool take_close_request();

}  // namespace pvui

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
    // v0.4: world-space panel width (metres, 5:3 aspect) replaces the old
    // two-state Large Panel bool. uiScale drives text/row density (0.8-1.2),
    // glow drives the strength of lightweight additive accents (0-1.5).
    float panelWidth = 1.10f;
    float uiScale = 1.0f;
    float glow = 1.0f;
    bool cursor = true;
    bool descriptions = true;
    bool riskyBadge = true;
    bool compact = false;
    bool highContrast = false;
    bool feedbackPulse = true;  // ui_feedback: visual pulse / toast on UI actions
    bool activeOnly = false;    // ui_activeonly: filter list to non-default rows
    int sortMode = 0;           // ui_sort: 0 registry, 1 active first, 2 A-Z
    bool activeCount = false;   // ui_activecount: prominent active-count badge
    bool confirmRisky = true;
    bool showTags = true;
    int pageSize = 8;
};

void init();      // create fonts and style, called after ImGui::CreateContext + backend init
void shutdown();  // free cached UI strings (ImGui context is destroyed by overlay)
void draw();      // ImGui::NewFrame() ... ImGui::Render() for one overlay frame
const Settings& settings();
bool take_close_request();

// World-space panel width (metres, clamped to 0.80-1.80). The UI keeps a fixed
// 1600x960 design canvas and 5:3 aspect; the overlay maps it onto the quad.
float panel_width();
void set_panel_width(float w);

// Resize grab handle: rect in canvas pixels, and whether an ImGui resize drag
// is currently active. The overlay latches the XR pointer to this rect so a
// drag that leaves the panel still keeps ImGui MouseDown true.
bool resize_handle_rect(float* x, float* y, float* w, float* h);
bool resize_dragging();
void set_resize_dragging(bool active);

// Overlay-driven reveal: called when the menu opens/closes so the first visible
// frame starts a short eased fade instead of popping. on_visibility_changed
// resets the ImGui first-frame delta in the overlay.
void on_visibility_changed(bool visible);

}  // namespace pvui

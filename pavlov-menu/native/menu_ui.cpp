#include "menu_ui.hpp"
#include "menu_mods.hpp"
#include "ue_sdk.hpp"
#include "imgui.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

extern "C" const char* pv_debug();
extern "C" int pv_visible();

namespace pvui {
namespace {

constexpr float kCanvasW = 1600.f;
constexpr float kCanvasH = 960.f;
constexpr float kPanelX = 10.f, kPanelY = 10.f, kPanelW = 1580.f, kPanelH = 940.f;
constexpr float kSideX = 20.f, kSideY = 20.f, kSideW = 296.f, kSideH = 920.f;
constexpr float kMainX = 338.f, kMainRight = 1568.f;
constexpr float kMainW = kMainRight - kMainX;

struct Theme {
    const char* name;
    ImVec4 a, b, on;
};

const Theme kThemes[14] = {
    {"ME Red",  {0.94f, 0.14f, 0.14f, 1.f}, {1.00f, 0.34f, 0.24f, 1.f}, {0.34f, 0.05f, 0.06f, 0.97f}},
    {"Galaxy",  {0.36f, 0.50f, 1.00f, 1.f}, {1.00f, 0.36f, 0.86f, 1.f}, {0.08f, 0.14f, 0.46f, 0.97f}},
    {"Neon",    {0.08f, 0.86f, 0.96f, 1.f}, {0.86f, 0.20f, 0.96f, 1.f}, {0.085f, 0.40f, 0.28f, 0.97f}},
    {"Cyber",   {0.20f, 0.42f, 1.00f, 1.f}, {0.62f, 0.24f, 1.00f, 1.f}, {0.10f, 0.30f, 0.62f, 0.97f}},
    {"Sunset",  {1.00f, 0.46f, 0.18f, 1.f}, {1.00f, 0.20f, 0.52f, 1.f}, {0.52f, 0.24f, 0.10f, 0.97f}},
    {"Toxic",   {0.36f, 0.96f, 0.18f, 1.f}, {0.80f, 1.00f, 0.16f, 1.f}, {0.12f, 0.42f, 0.14f, 0.97f}},
    {"Ice",     {0.48f, 0.80f, 1.00f, 1.f}, {0.82f, 0.94f, 1.00f, 1.f}, {0.10f, 0.34f, 0.48f, 0.97f}},
    {"Blood",   {0.96f, 0.12f, 0.12f, 1.f}, {1.00f, 0.42f, 0.16f, 1.f}, {0.46f, 0.09f, 0.10f, 0.97f}},
    {"Gold",    {1.00f, 0.78f, 0.20f, 1.f}, {1.00f, 0.94f, 0.58f, 1.f}, {0.42f, 0.30f, 0.08f, 0.97f}},
    {"Mono",    {0.80f, 0.84f, 0.92f, 1.f}, {0.96f, 0.98f, 1.00f, 1.f}, {0.20f, 0.24f, 0.30f, 0.97f}},
    {"Ocean",   {0.14f, 0.62f, 0.96f, 1.f}, {0.25f, 0.92f, 0.88f, 1.f}, {0.05f, 0.24f, 0.46f, 0.97f}},
    {"Amber",   {1.00f, 0.62f, 0.10f, 1.f}, {1.00f, 0.88f, 0.42f, 1.f}, {0.46f, 0.24f, 0.04f, 0.97f}},
    {"Sakura",  {1.00f, 0.62f, 0.78f, 1.f}, {1.00f, 0.86f, 0.92f, 1.f}, {0.46f, 0.20f, 0.30f, 0.97f}},
    {"Void",    {0.52f, 0.42f, 0.96f, 1.f}, {0.14f, 0.70f, 0.94f, 1.f}, {0.12f, 0.08f, 0.34f, 0.97f}},
};

Settings g_settings;
ImFont* g_title = nullptr;
ImFont* g_header = nullptr;
ImFont* g_body = nullptr;
ImFont* g_small = nullptr;
const std::vector<CategoryDef>* g_cats = nullptr;
std::vector<int> g_offsets;
std::vector<int> g_pages;
std::unordered_map<std::string, int> g_modIndex;
int g_settingsCat = -1;
int g_category = 0;
int g_activeCat = -1, g_activeMod = -1;
std::string g_pendingRisk;
double g_pendingRiskUntil = 0.0;
bool g_closeRequest = false;
bool g_inited = false;
double g_time = 0.0;
std::string g_probeText;
bool g_probeRan = false;

// Dropdown popup state. g_ddVi is the global value index of the open dropdown
// (-1 = closed); g_ddScroll is the first visible option row. While open, the
// mod list suppresses its row InvisibleButtons so popup clicks cannot fall
// through, and the popup is drawn after the footer on the window draw list.
int g_ddVi = -1;
// Slider whose track was double-click-reset during the current mouse press; the
// rest of that press must not drag the value back away from the default.
int g_sliderResetVi = -1;
int g_ddCat = -1;
int g_ddMod = -1;      // local mod index inside g_ddCat
int g_ddScroll = 0;
float g_ddAnchorX = 0.f, g_ddAnchorY = 0.f, g_ddAnchorW = 0.f, g_ddAnchorH = 0.f;
constexpr int kDdVisible = 7;
double g_lastSettingLogTime = -1.0;

// ---------------------------------------------------------------------------
// v0.4 kinetic/material state
// ---------------------------------------------------------------------------
float g_uiScale = 1.f;        // live g_settings.uiScale, clamped 0.80-1.20
float g_glowMul = 1.f;        // live g_settings.glow, clamped 0-1.5
float g_fade = 1.f;           // panel reveal alpha + scale progress (0..1)
double g_revealStart = -10.0;
bool g_motion = true;         // master ui_animate toggle reflected for helpers
float g_grabHover = 0.f, g_grabActive = 0.f;
bool g_grabDrag = false;
double g_grabFlashUntil = -10.0;   // brief accent pulse after a resize drag ends
double g_pageSlideStart = -10.0;
float g_pageSlideDir = 0.f;
int g_pageSlideCat = -1;
double g_ddOpenAt = -10.0;          // g_time when the dropdown opened (popup ease-in)
std::vector<float> g_hoverAnim;  // per global mod index, eased 0..1
std::string g_toast;
double g_toastStart = -10.0, g_toastUntil = -10.0;
ImVec4 g_toastAccent{1.f, 1.f, 1.f, 1.f};
float g_catFade = 1.f;
int g_catFadeId = -1;
float g_pressAnim = 0.f;
std::string g_statusCache, g_probeCache, g_debugCache;
double g_statusCacheTime = -10.0, g_probeCacheTime = -10.0, g_debugCacheTime = -10.0;

constexpr float kGrabSize = 52.f;
constexpr float kGrabX = kPanelX + kPanelW - kGrabSize - 14.f;
constexpr float kGrabY = kPanelY + kPanelH - kGrabSize - 4.f;
constexpr float kMinPanelWidth = 0.80f, kMaxPanelWidth = 1.80f;
constexpr double kRevealSec = 0.18;
constexpr double kPageSlideSec = 0.16;

float ease_out_cubic(float t) {
    t = std::clamp(t, 0.f, 1.f);
    const float u = 1.f - t;
    return 1.f - u * u * u;
}
float approach(float cur, float target, float rate) {
    if (!g_motion) return target;
    const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.001f, 0.1f);
    return cur + (target - cur) * (1.f - std::exp(-rate * dt));
}
float glow_amp(float base) { return base * (0.55f + 0.45f * g_glowMul); }

// SDK diagnostics lock the SDK mutex and build strings; the sidebar and the
// dashboard both display them every frame, so refresh on a short cadence and
// share the snapshot instead of rebuilding multiple times per frame.
const std::string& cached_status() {
    if (g_time - g_statusCacheTime >= 0.25) {
        g_statusCacheTime = g_time;
        g_statusCache = pvsdk::status();
    }
    return g_statusCache;
}
const std::string& cached_probe() {
    if (g_time - g_probeCacheTime >= 0.50) {
        g_probeCacheTime = g_time;
        g_probeCache = pvsdk::probe_report();
    }
    return g_probeCache;
}
const std::string& cached_debug() {
    if (g_time - g_debugCacheTime >= 0.25) {
        g_debugCacheTime = g_time;
        const char* d = pv_debug();
        g_debugCache = d ? d : "";
    }
    return g_debugCache;
}

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------
ImVec4 mix(ImVec4 x, ImVec4 y, float t) {
    return {x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t, x.z + (y.z - x.z) * t, x.w + (y.w - x.w) * t};
}
ImVec4 with_alpha(ImVec4 c, float a) { c.w = a; return c; }
ImU32 col(ImVec4 c) {
    c.w *= g_fade;
    return ImGui::GetColorU32(c);
}
ImU32 col_a(ImVec4 c, float a) {
    c.w = a * g_fade;
    return ImGui::GetColorU32(c);
}

constexpr int kThemeCount = int(sizeof(kThemes) / sizeof(kThemes[0]));
const Theme& theme() { return kThemes[std::clamp(g_settings.theme, 0, kThemeCount - 1)]; }

void text(ImDrawList* dl, ImFont* font, ImVec2 pos, ImU32 color, const std::string& s) {
    if (!font || s.empty()) return;
    dl->AddText(font, font->FontSize * g_uiScale, pos, color, s.c_str());
}

float text_w(ImFont* font, const std::string& s) {
    if (!font || s.empty()) return 0.f;
    return font->CalcTextSizeA(font->FontSize * g_uiScale, FLT_MAX, 0.f, s.c_str()).x;
}

void text_right(ImDrawList* dl, ImFont* font, float rightX, float y, ImU32 color, const std::string& s) {
    text(dl, font, ImVec2(rightX - text_w(font, s), y), color, s);
}

void text_center(ImDrawList* dl, ImFont* font, float cx, float y, ImU32 color, const std::string& s) {
    text(dl, font, ImVec2(cx - text_w(font, s) * 0.5f, y), color, s);
}

// Scaled-text helpers for the small range/default hints under sliders and the
// "DEF" reset caption (reuses the small font atlas at a reduced pixel size).
float text_w_sz(ImFont* font, float size, const std::string& s) {
    if (!font || s.empty()) return 0.f;
    return font->CalcTextSizeA(size * g_uiScale, FLT_MAX, 0.f, s.c_str()).x;
}
void text_sz(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 color, const std::string& s) {
    if (!font || s.empty()) return;
    dl->AddText(font, size * g_uiScale, pos, color, s.c_str());
}
void text_center_sz(ImDrawList* dl, ImFont* font, float size, float cx, float y, ImU32 color, const std::string& s) {
    if (!font || s.empty()) return;
    dl->AddText(font, size * g_uiScale, ImVec2(cx - text_w_sz(font, size, s) * 0.5f, y), color, s.c_str());
}
void text_right_sz(ImDrawList* dl, ImFont* font, float size, float rightX, float y, ImU32 color, const std::string& s) {
    if (!font || s.empty()) return;
    dl->AddText(font, size * g_uiScale, ImVec2(rightX - text_w_sz(font, size, s), y), color, s.c_str());
}

std::string fmt_slider_value(const ModDef& m, float val) {
    char b[32];
    if (m.maxValue >= 100.f) std::snprintf(b, sizeof(b), "%.0f", val);
    else if (m.maxValue >= 10.f) std::snprintf(b, sizeof(b), "%.1f", val);
    else std::snprintf(b, sizeof(b), "%.2f", val);
    return b;
}

std::string fit_text(ImFont* font, const std::string& s, float maxWidth) {
    if (!font || maxWidth <= 0) return {};
    if (text_w(font, s) <= maxWidth) return s;
    const std::string dots = "...";
    const float dotsW = text_w(font, dots);
    // Binary search the longest prefix that fits; avoids O(L^2) re-measures on
    // long descriptions and badges drawn every frame.
    size_t lo = 0, hi = s.size();
    while (lo < hi) {
        const size_t mid = (lo + hi + 1) / 2;
        if (text_w(font, s.substr(0, mid)) + dotsW <= maxWidth) lo = mid;
        else hi = mid - 1;
    }
    if (lo == 0) return dots;
    return s.substr(0, lo) + dots;
}

void wrapped(ImDrawList* dl, ImFont* font, ImVec2 pos, ImU32 color, const std::string& s, float width) {
    if (!font || s.empty()) return;
    dl->AddText(font, font->FontSize * g_uiScale, pos, color, s.c_str(), nullptr, width);
}

void badge_pill(ImDrawList* dl, float x, float y, const std::string& label, ImVec4 accent) {
    if (!g_small) return;
    const float size = 16.f * g_uiScale;
    const float w = g_small->CalcTextSizeA(size, FLT_MAX, 0.f, label.c_str()).x + 14.f;
    const float h = 22.f * g_uiScale;
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), col_a(accent, .20f), 7.f);
    dl->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), col_a(accent, .65f), 7.f, 0, 1.f);
    dl->AddText(g_small, size, ImVec2(x + 7.f, y + (h - size) * 0.5f), col(with_alpha(accent, 1.f)), label.c_str());
}

ImVec4 badge_color(const char* badge) {
    // Neutral/theme-agnostic warm accents; the ME Red default theme reads red,
    // so tags stay legible without reintroducing the old navy/blue palette.
    if (!badge) return {0.78f, 0.72f, 0.72f, 1.f};
    if (!std::strcmp(badge, "RISK")) return {1.00f, 0.42f, 0.24f, 1.f};
    if (!std::strcmp(badge, "HOST")) return {1.00f, 0.34f, 0.38f, 1.f};
    if (!std::strcmp(badge, "ACTION")) return {0.98f, 0.72f, 0.42f, 1.f};
    if (!std::strcmp(badge, "SAFE")) return {0.80f, 0.78f, 0.74f, 1.f};
    if (!std::strcmp(badge, "UI")) return {0.82f, 0.76f, 0.76f, 1.f};
    return {0.88f, 0.66f, 0.58f, 1.f};
}

bool is_choice_type(ModType t) { return t == ModType::Cycle || t == ModType::Dropdown; }

// The SDK's ModState.type only knows 0/1/2/3 (and active_mod_count_locked only
// counts type 1 for cycles), so Dropdown rows are reported to the SDK as Cycle
// while keeping their own UI control type and shared ModValue.cycle state.
int sdk_type(ModType t) { return t == ModType::Dropdown ? int(ModType::Cycle) : int(t); }

bool is_default(const ModDef& m, const ModValue& v) {
    if (m.type == ModType::Toggle) return !v.on;
    if (is_choice_type(m.type)) return v.cycle == int(m.defaultValue + 0.5f);
    if (m.type == ModType::Slider) return std::fabs(v.value - m.defaultValue) < (m.maxValue - m.minValue) * 0.002f;
    return true;
}

// v0.4 UI scale: text grows/shrinks with ui_scale and the row footprint follows
// it, so density visibly changes. The page capacity is reduced when the taller
// rows no longer fit the 130..790 list band, which keeps every scaled row clear
// of the detail bar/footer instead of clipping.
float scaled_row_height() {
    const int style = std::clamp(g_settings.style, 0, 6);
    const float base = g_settings.compact ? 64.f : (style == 4 ? 70.f : 76.f);
    return base * std::clamp(g_uiScale, 0.80f, 1.20f);
}
int effective_page_size() {
    const int setting = std::clamp(g_settings.pageSize, 4, 8);
    const float stride = scaled_row_height() + 6.f;
    const int fit = std::max(1, int((660.f + 6.f) / stride));
    return std::clamp(std::min(setting, fit), 1, 8);
}

bool is_highlighted(const ModDef& m, const ModValue& v) {
    if (m.type == ModType::Action) return v.actionFlashUntil > g_time;
    return !is_default(m, v);
}

int enabled_in_cat(int ci) {
    int n = 0;
    const auto& cat = (*g_cats)[ci];
    auto& vals = values();
    for (size_t j = 0; j < cat.mods.size(); ++j) {
        const auto& m = cat.mods[j];
        if (m.type != ModType::Action && !is_default(m, vals[g_offsets[ci] + int(j)])) ++n;
    }
    return n;
}

// v0.4 list order: registry order, active-first, or A-Z, with the optional
// active-only filter dropping default controls and action buttons. Returned
// indices are local mod indices into the owning category.
bool mod_is_active(const ModDef& m, const ModValue& v) {
    if (m.type == ModType::Action) return false;
    return !is_default(m, v);
}
bool name_less_ci(const std::string& a, const std::string& b) {
    const size_t n = std::min(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) {
        const unsigned char ca = (unsigned char) a[i];
        const unsigned char cb = (unsigned char) b[i];
        const int la = (ca >= 'A' && ca <= 'Z') ? ca + 32 : ca;
        const int lb = (cb >= 'A' && cb <= 'Z') ? cb + 32 : cb;
        if (la != lb) return la < lb;
    }
    return a.size() < b.size();
}
void build_visible_order(int ci, std::vector<int>& out) {
    out.clear();
    if (!g_cats || ci < 0 || ci >= int(g_cats->size())) return;
    const auto& cat = (*g_cats)[ci];
    const auto& vals = values();
    out.reserve(cat.mods.size());
    for (int mi = 0; mi < int(cat.mods.size()); ++mi) {
        const auto& m = cat.mods[mi];
        const auto& v = vals[g_offsets[ci] + mi];
        if (g_settings.activeOnly && !mod_is_active(m, v)) continue;
        out.push_back(mi);
    }
    const int mode = std::clamp(g_settings.sortMode, 0, 2);
    if (mode == 1) {
        std::stable_partition(out.begin(), out.end(), [&](int mi) {
            return mod_is_active(cat.mods[mi], vals[g_offsets[ci] + mi]);
        });
    } else if (mode == 2) {
        std::stable_sort(out.begin(), out.end(), [&](int a, int b) {
            return name_less_ci(cat.mods[a].name, cat.mods[b].name);
        });
    }
}
bool order_contains_page(const std::vector<int>& order, int start, int show, int mi) {
    for (int i = start; i < start + show && i < int(order.size()); ++i)
        if (order[i] == mi) return true;
    return false;
}

ModValue* value_by_id(const char* id) {
    auto it = g_modIndex.find(id);
    if (it == g_modIndex.end()) return nullptr;
    auto& vals = values();
    return it->second < int(vals.size()) ? &vals[it->second] : nullptr;
}

bool flag_on(const char* id, bool fallback) {
    auto* v = value_by_id(id);
    return v ? v->on : fallback;
}
int flag_cycle(const char* id, int fallback) {
    auto* v = value_by_id(id);
    return v ? v->cycle : fallback;
}
float flag_value(const char* id, float fallback) {
    auto* v = value_by_id(id);
    return v ? v->value : fallback;
}

bool find_mod(const char* id, int& ci, int& mi) {
    if (!g_cats) return false;
    auto it = g_modIndex.find(id);
    if (it == g_modIndex.end()) return false;
    const int global = it->second;
    for (size_t c = 0; c < g_cats->size(); ++c) {
        const int start = g_offsets[c];
        const int count = int((*g_cats)[c].mods.size());
        if (global >= start && global < start + count) {
            ci = int(c);
            mi = global - start;
            return true;
        }
    }
    return false;
}

void rebuild_index(bool resetValues) {
    if (!g_cats) g_cats = &categories();
    size_t totalMods = 0;
    for (const auto& cat : *g_cats) totalMods += cat.mods.size();
    if (resetValues || values().size() != totalMods) reset_values_to_defaults(values());
    const size_t catCount = g_cats->size();
    g_offsets.assign(catCount, 0);
    g_pages.assign(catCount, 0);
    g_hoverAnim.assign(values().size(), 0.f);
    g_modIndex.clear();
    g_settingsCat = -1;
    int off = 0;
    for (size_t ci = 0; ci < catCount; ++ci) {
        g_offsets[ci] = off;
        const auto& cat = (*g_cats)[ci];
        if (cat.id == "settings") g_settingsCat = int(ci);
        for (size_t mi = 0; mi < cat.mods.size(); ++mi) {
            g_modIndex[cat.mods[mi].id] = off + int(mi);
        }
        off += int(cat.mods.size());
    }
}

// Keeps the value/offset tables consistent with the registry even if draw()
// is reached without a fresh init() (for example after a partial teardown).
void ensure_ready() {
    if (!g_cats) g_cats = &categories();
    size_t totalMods = 0;
    for (const auto& cat : *g_cats) totalMods += cat.mods.size();
    if (g_offsets.size() != g_cats->size() || g_pages.size() != g_cats->size() ||
        values().size() != totalMods) {
        rebuild_index(values().size() != totalMods);
    }
    if (g_cats->empty()) {
        g_category = 0;
        return;
    }
    if (g_category < 0 || g_category >= int(g_cats->size())) g_category = 0;
}

void sync_settings() {
    Settings s;
    s.theme = std::clamp(flag_cycle("ui_theme", 0), 0, kThemeCount - 1);
    s.style = std::clamp(flag_cycle("ui_style", 0), 0, 6);
    s.opacity = std::clamp(flag_value("ui_opacity", 0.94f), 0.55f, 1.0f);
    s.animate = flag_on("ui_animate", true);
    s.handDock = flag_on("ui_handdock", false);
    s.followHead = flag_on("ui_followhead", false);
    s.panelWidth = std::clamp(flag_value("ui_width", 1.10f), kMinPanelWidth, kMaxPanelWidth);
    s.uiScale = std::clamp(flag_value("ui_scale", 1.0f), 0.80f, 1.20f);
    s.glow = std::clamp(flag_value("ui_glow", 1.0f), 0.f, 1.5f);
    s.cursor = flag_on("ui_cursor", true);
    s.descriptions = flag_on("ui_descriptions", true);
    s.riskyBadge = flag_on("ui_riskybadge", true);
    s.compact = flag_on("ui_compact", false);
    s.highContrast = flag_on("ui_highcontrast", false);
    s.feedbackPulse = flag_on("ui_feedback", true);
    s.activeOnly = flag_on("ui_activeonly", false);
    s.sortMode = std::clamp(flag_cycle("ui_sort", 0), 0, 2);
    s.activeCount = flag_on("ui_activecount", false);
    s.confirmRisky = flag_on("ui_confirm_risky", true);
    s.showTags = flag_on("ui_showtags", true);
    static const int kPageSizes[3] = {4, 6, 8};
    s.pageSize = kPageSizes[std::clamp(flag_cycle("ui_pagesize", 2), 0, 2)];
    g_settings = s;
    g_uiScale = s.uiScale;
    g_glowMul = s.glow;
    g_motion = s.animate;
}

void notify_all_to_sdk() {
    if (!g_cats) return;
    auto& vals = values();
    for (size_t ci = 0; ci < g_cats->size(); ++ci) {
        const auto& cat = (*g_cats)[ci];
        if (cat.id == "settings") continue;
        for (size_t mi = 0; mi < cat.mods.size(); ++mi) {
            const auto& m = cat.mods[mi];
            if (m.type == ModType::Action) continue;
            const auto& v = vals[g_offsets[ci] + int(mi)];
            pvsdk::on_mod_changed(cat.id.c_str(), m.id.c_str(), sdk_type(m.type), v.on, v.cycle, v.value);
        }
    }
}

void apply_change(int ci, int mi) {
    const auto& cat = (*g_cats)[ci];
    const auto& m = cat.mods[mi];
    auto& v = values()[g_offsets[ci] + mi];
    v.lastChanged = g_time;
    if (cat.id == "settings") {
        sync_settings();
        // Slider drags/scrolls fire many changes per second; throttle the
        // per-change SDK log so drags stay smooth (the first change and the
        // settled value are always logged).
        if (g_time - g_lastSettingLogTime >= 0.2) {
            g_lastSettingLogTime = g_time;
            char buf[192];
            std::snprintf(buf, sizeof(buf), "ui setting %s -> type=%d on=%d cycle=%d value=%.3f", m.id.c_str(),
                          int(m.type), v.on ? 1 : 0, v.cycle, v.value);
            pvsdk::ui_log(buf);
        }
    } else {
        pvsdk::on_mod_changed(cat.id.c_str(), m.id.c_str(), sdk_type(m.type), v.on, v.cycle, v.value);
        if (g_settings.feedbackPulse) g_pressAnim = 1.f;
    }
}

void close_dropdown() {
    g_ddVi = -1;
    g_ddCat = -1;
    g_ddMod = -1;
    g_ddScroll = 0;
}

void open_dropdown(int vi, int ci, int mi, int selected) {
    const auto& m = (*g_cats)[ci].mods[mi];
    const int count = int(m.options.size());
    if (count <= 0) return;
    const int visible = std::min(kDdVisible, count);
    const int maxScroll = std::max(0, count - visible);
    g_ddVi = vi;
    g_ddCat = ci;
    g_ddMod = mi;
    g_ddOpenAt = g_time;
    g_ddScroll = std::clamp(selected - visible / 2, 0, maxScroll);
}

// v0.4 feedback toast (ui_feedback governs the pulse; toasts also announce
// range resets so a reset never looks like an unexplained jump).
void show_toast(const std::string& msg, ImVec4 accent, double dur = 1.9) {
    g_toast = msg;
    g_toastStart = g_time;
    g_toastUntil = g_time + dur;
    g_toastAccent = accent;
}

void toast_if_feedback(const std::string& msg, ImVec4 accent) {
    if (g_settings.feedbackPulse) show_toast(msg, accent);
}

void reset_all(bool close) {
    reset_values_to_defaults(values());
    sync_settings();
    pvsdk::reset_all();
    notify_all_to_sdk();
    g_pendingRisk.clear();
    g_activeCat = -1;
    g_activeMod = -1;
    g_probeText.clear();
    g_probeRan = false;
    close_dropdown();
    g_hoverAnim.assign(values().size(), 0.f);
    if (g_settings.feedbackPulse) {
        show_toast(close ? "Panic reset: all mods disabled" : "All mods reset to defaults", theme().b, 2.1);
        g_pressAnim = 1.f;
    }
    if (close) g_closeRequest = true;
}

// Reset every control in one owning category (Combat / Weapons / Visuals)
// back to its registry default and tell the SDK per changed row. Settings
// categories are never touched by the range-reset actions.
bool reset_category(const char* catId, int* changedOut) {
    int changed = 0;
    if (!g_cats) return false;
    auto& vals = values();
    for (size_t ci = 0; ci < g_cats->size(); ++ci) {
        const auto& cat = (*g_cats)[ci];
        if (cat.id != catId) continue;
        for (size_t mi = 0; mi < cat.mods.size(); ++mi) {
            const auto& m = cat.mods[mi];
            if (m.type == ModType::Action) continue;
            auto& v = vals[g_offsets[ci] + int(mi)];
            const bool defOn = false;
            const int defCycle = int(m.defaultValue + 0.5f);
            const float defValue = m.defaultValue;
            const bool needsReset = v.on != defOn || v.cycle != defCycle || std::fabs(v.value - defValue) > 1e-5f;
            if (!needsReset) continue;
            v.on = defOn;
            v.cycle = defCycle;
            v.value = defValue;
            v.visualValue = defValue;
            v.lastChanged = g_time;
            ++changed;
            pvsdk::on_mod_changed(cat.id.c_str(), m.id.c_str(), sdk_type(m.type), v.on, v.cycle, v.value);
        }
        break;
    }
    if (changedOut) *changedOut = changed;
    return true;
}

bool quick_toggle(const char* id) {
    int ci = -1, mi = -1;
    if (!find_mod(id, ci, mi)) return false;
    const auto& m = (*g_cats)[ci].mods[mi];
    if (m.type != ModType::Toggle) return false;
    auto& v = values()[g_offsets[ci] + mi];
    if (m.risky && g_settings.confirmRisky && !v.on) {
        if (g_pendingRisk == m.id && g_time < g_pendingRiskUntil) {
            v.on = true;
            g_pendingRisk.clear();
            apply_change(ci, mi);
        } else {
            g_pendingRisk = m.id;
            g_pendingRiskUntil = g_time + 2.5;
        }
    } else {
        v.on = !v.on;
        apply_change(ci, mi);
    }
    g_activeCat = ci;
    g_activeMod = mi;
    return v.on;
}

void fire_action(int ci, int mi) {
    const auto& cat = (*g_cats)[ci];
    const auto& m = cat.mods[mi];
    auto& v = values()[g_offsets[ci] + mi];
    v.actionFlashUntil = g_time + 0.55;
    if (cat.id == "settings") {
        if (m.id == "ui_reset_all") reset_all(false);
        else if (m.id == "ui_panic") reset_all(true);
        else if (m.id == "ui_close") g_closeRequest = true;
        else if (m.id == "ui_reset_combat" || m.id == "ui_reset_weapons" || m.id == "ui_reset_visuals") {
            const char* target = m.id == "ui_reset_combat" ? "combat"
                              : (m.id == "ui_reset_weapons" ? "weapons" : "visuals");
            const char* label = m.id == "ui_reset_combat" ? "Combat range reset"
                              : (m.id == "ui_reset_weapons" ? "Weapon range reset" : "Visual range reset");
            int changed = 0;
            reset_category(target, &changed);
            if (std::strcmp(target, "combat") == 0) {
                int enemyChanged = 0;
                reset_category("enemies", &enemyChanged);
                changed += enemyChanged;
            }
            char msg[96];
            std::snprintf(msg, sizeof(msg), "%s (%d changed)", label, changed);
            toast_if_feedback(msg, theme().b);
            if (g_settings.feedbackPulse) g_pressAnim = 1.f;
        }
        return;
    }
    pvsdk::on_mod_action(cat.id.c_str(), m.id.c_str());
    if (m.id == "engine_exec_test") {
        g_probeText = pvsdk::run_probe();
        g_probeRan = true;
    }
}

// ---------------------------------------------------------------------------
// Custom widgets
// ---------------------------------------------------------------------------
bool button(ImDrawList* dl, const char* id, float x, float y, float w, float h, const std::string& label,
            ImVec4 fill, ImVec4 fillHover, ImVec4 border, ImVec4 textCol, bool enabled = true, float radius = 10.f) {
    ImGui::PushID(id);
    ImGui::SetCursorPos(ImVec2(x, y));
    const bool pressed = ImGui::InvisibleButton("##btn", ImVec2(w, h)) && enabled;
    const bool hovered = ImGui::IsItemHovered() && enabled;
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), col(hovered ? fillHover : fill), radius);
    if (border.w > 0.f) dl->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), col_a(border, hovered ? 0.95f : border.w), radius, 0, 1.5f);
    const float fsz = g_body ? g_body->FontSize * g_uiScale : 26.f;
    const float tw = text_w(g_body, label);
    const float ty = y + (h - fsz) * 0.5f;
    const ImU32 tc = col(enabled ? textCol : with_alpha(textCol, 0.35f));
    if (g_body) dl->AddText(g_body, fsz, ImVec2(x + (w - tw) * 0.5f, ty), tc, label.c_str());
    ImGui::PopID();
    return pressed;
}

float v_visual(const char* id) {
    int ci = -1, mi = -1;
    if (!find_mod(id, ci, mi)) return 0.f;
    return values()[g_offsets[ci] + mi].visualValue;
}

// Headline quick-toggle card used by the Main dashboard. It edits the same
// ModValue as the full row in its owning category, so both views stay in sync.
void feature_card(ImDrawList* dl, const char* id, const char* label, const char* hint,
                  float x, float y, float w, float h) {
    const Theme& T = theme();
    const ImVec4 textMain = g_settings.highContrast ? ImVec4(1, 1, 1, 1) : ImVec4(0.97f, 0.95f, 0.95f, 1.f);
    const ImVec4 textDim = g_settings.highContrast ? ImVec4(0.94f, 0.93f, 0.93f, 1.f) : ImVec4(0.72f, 0.69f, 0.70f, 1.f);
    int ci = -1, mi = -1;
    const bool found = find_mod(id, ci, mi);
    bool on = false, risky = false;
    if (found) {
        on = values()[g_offsets[ci] + mi].on;
        risky = (*g_cats)[ci].mods[mi].risky;
    }
    const bool pending = !g_pendingRisk.empty() && g_pendingRisk == id && g_time < g_pendingRiskUntil;

    ImGui::PushID(id);
    ImGui::SetCursorPos(ImVec2(x, y));
    const bool clicked = ImGui::InvisibleButton("##feature", ImVec2(w, h));
    const bool hovered = ImGui::IsItemHovered();
    ImGui::PopID();

    ImVec4 bg = on ? with_alpha(mix(T.on, T.a, .18f), .95f) : ImVec4(0.075f, 0.045f, 0.050f, .92f);
    if (hovered) bg = mix(bg, with_alpha(T.a, .55f), .35f);
    if (pending) bg = mix(bg, ImVec4(0.55f, 0.25f, 0.08f, .95f), .55f);
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), col(bg), 14.f);
    if (on && g_glowMul > 0.f)
        dl->AddRectFilled(ImVec2(x + 1.f, y + 1.f), ImVec2(x + w - 1.f, y + h - 1.f),
                          col_a(T.b, .055f * glow_amp(1.f)), 13.f);
    const ImVec4 edge = pending ? ImVec4(1.f, 0.52f, 0.25f, 1.f)
                       : on ? T.b : (risky ? ImVec4(1.f, 0.45f, 0.26f, 1.f) : T.a);
    dl->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), col_a(edge, on || pending ? .85f : (hovered ? .65f : .34f)), 14.f, 0, 1.3f);
    dl->AddRectFilled(ImVec2(x + 12.f, y + 14.f), ImVec2(x + 16.f, y + h - 14.f),
                      col(with_alpha(on ? T.b : T.a, on ? .95f : .55f)), 2.f);

    const char* state = pending ? "CONFIRM" : (on ? "ON" : "OFF");
    const float stateW = text_w(g_small, state);
    const float labelMaxW = w - 26.f - 16.f - 52.f - 10.f - stateW - 10.f;
    const std::string labelFit = fit_text(g_body, label, std::max(40.f, labelMaxW));
    text(dl, g_body, ImVec2(x + 26.f, y + 11.f), col(on || hovered ? textMain : mix(textMain, textDim, .20f)), labelFit);
    text(dl, g_small, ImVec2(x + 26.f, y + 46.f), col(with_alpha(textDim, .92f)),
         fit_text(g_small, hint, w - 52.f));

    const float tw = 52.f, th = 24.f, tx = x + w - 16.f - tw, ty = y + 14.f;
    dl->AddRectFilled(ImVec2(tx, ty), ImVec2(tx + tw, ty + th),
                      col(on ? with_alpha(T.a, .95f) : ImVec4(0.12f, 0.06f, 0.07f, .96f)), th * .5f);
    dl->AddRect(ImVec2(tx, ty), ImVec2(tx + tw, ty + th),
                col_a(on ? T.b : ImVec4(.55f, .24f, .26f, 1.f), hovered ? .90f : .55f), th * .5f, 0, 1.4f);
    const float kv = found ? std::clamp(v_visual(id), 0.f, 1.f) : (on ? 1.f : 0.f);
    const float kx = tx + 12.f + kv * (tw - 24.f);
    dl->AddCircleFilled(ImVec2(kx, ty + th * .5f), 8.5f,
                        on ? IM_COL32(255, 255, 255, 255) : col(ImVec4(.80f, .74f, .74f, 1.f)), 20);
    text_right(dl, g_small, tx - 10.f, y + 17.f,
               col(pending ? ImVec4(1.f, .55f, .28f, 1.f) : (on ? T.b : textDim)), state);

    if (clicked && found) quick_toggle(id);
}

// ---------------------------------------------------------------------------
// Sidebar
// ---------------------------------------------------------------------------
void draw_sidebar(ImDrawList* dl) {
    const Theme& T = theme();
    const float op = g_settings.opacity;
    const ImVec4 textMain = g_settings.highContrast ? ImVec4(1, 1, 1, 1) : ImVec4(0.97f, 0.95f, 0.95f, 1.f);
    const ImVec4 textDim = g_settings.highContrast ? ImVec4(0.94f, 0.93f, 0.93f, 1.f) : ImVec4(0.72f, 0.69f, 0.70f, 1.f);
    const ImVec4 glass{0.048f, 0.030f, 0.032f, 1.f};

    dl->AddRectFilled(ImVec2(kSideX, kSideY), ImVec2(kSideX + kSideW, kSideY + kSideH),
                      col(with_alpha(glass, op * 0.97f)), 20.f);
    dl->AddRect(ImVec2(kSideX, kSideY), ImVec2(kSideX + kSideW, kSideY + kSideH), col_a(T.a, .36f), 20.f, 0, 1.2f);
    dl->AddRectFilledMultiColor(ImVec2(kSideX + 1.f, kSideY + 1.f), ImVec2(kSideX + kSideW - 1.f, kSideY + 96.f),
                                col_a(T.a, .12f * g_glowMul), col_a(T.b, .05f * g_glowMul), col_a(T.a, 0.f), col_a(T.a, 0.f));

    // Logo block (red/black ME mark)
    const float pulse = 0.5f + 0.5f * std::sin(float(g_time) * 1.6f);
    const ImVec2 logoC(kSideX + 42.f, kSideY + 48.f);
    dl->AddCircleFilled(logoC, 27.f + pulse * 1.2f * g_glowMul, col_a(T.a, .14f * g_glowMul), 28);
    dl->AddCircleFilled(logoC, 22.f, col(with_alpha(T.a, .96f)), 32);
    dl->AddCircle(logoC, 22.f, col_a(T.b, .90f), 32, 2.f);
    dl->AddCircle(logoC, 18.f, col_a(ImVec4(0.f, 0.f, 0.f, 1.f), .22f), 32, 1.2f);
    text_center(dl, g_header, logoC.x, logoC.y - g_header->FontSize * g_uiScale * 0.5f - 1.f,
                IM_COL32(12, 6, 6, 255), "ME");
    const float titleSz = std::clamp(g_header->FontSize * g_uiScale, 26.f, 40.f);
    dl->AddText(g_header, titleSz, ImVec2(kSideX + 72.f, kSideY + 18.f + (34.f - titleSz) * 0.5f),
                col(textMain), fit_text(g_header, "ME (Pavlov)", kSideW - 84.f).c_str());
    text_sz(dl, g_small, 18.f, ImVec2(kSideX + 73.f, kSideY + 58.f), col_a(T.b, .95f), "PAVLOV SHACK // UNREAL");
    dl->AddLine(ImVec2(kSideX + 18.f, kSideY + 90.f), ImVec2(kSideX + kSideW - 18.f, kSideY + 90.f),
                col_a(T.a, .30f), 1.2f);

    // Category list. Row geometry is derived from the space between the header
    // divider and the status card so the 9 registry rows stay comfortable and
    // the last row always clears the status card.
    const float catX = kSideX + 14.f, catW = kSideW - 28.f;
    const float listTop = kSideY + 100.f;
    const float scX = kSideX + 12.f, scY = kSideY + 674.f, scW = kSideW - 24.f, scH = 132.f;
    const int catCount = int(g_cats->size());
    const float availH = scY - listTop - 20.f;
    const float catStride = catCount > 0 ? std::clamp(availH / float(catCount), 34.f, 60.f) : 60.f;
    const float catH = catStride - 6.f;
    float y = listTop;
    static float catAnim[32] = {};
    for (int i = 0; i < catCount; ++i) {
        const auto& cat = (*g_cats)[i];
        ImGui::PushID(1000 + i);
        ImGui::SetCursorPos(ImVec2(catX, y));
        const bool pressed = ImGui::InvisibleButton("##cat", ImVec2(catW, catH));
        const bool hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        const bool selected = i == g_category;
        catAnim[i < 32 ? i : 0] = approach(catAnim[i < 32 ? i : 0], (hovered || selected) ? 1.f : 0.f, 14.f);
        const float hvNow = catAnim[i < 32 ? i : 0];
        if (hvNow > 0.01f) {
            dl->AddRectFilled(ImVec2(catX, y), ImVec2(catX + catW, y + catH),
                              col_a(selected ? T.a : mix(T.a, T.b, .25f), (selected ? .22f : .10f) * hvNow), 10.f);
        }
        if (selected) {
            const float barH = (catH - 16.f) * (0.82f + 0.18f * hvNow);
            dl->AddRectFilled(ImVec2(catX + 3.f, y + (catH - barH) * 0.5f), ImVec2(catX + 7.f, y + (catH + barH) * 0.5f),
                              col(with_alpha(T.b, .95f)), 2.f);
            dl->AddRectFilled(ImVec2(catX + 7.f, y + (catH - barH) * 0.5f), ImVec2(catX + 14.f, y + (catH + barH) * 0.5f),
                              col_a(T.b, .10f * g_glowMul * hvNow), 2.f);
        }
        const float bodySz = g_body->FontSize * g_uiScale;
        const std::string name = fit_text(g_body, cat.name, catW - 84.f);
        const float nameY = y + (catH - bodySz) * 0.5f;
        const float countY = y + (catH - g_small->FontSize * g_uiScale) * 0.5f;
        text(dl, g_body, ImVec2(catX + 18.f + 2.f * hvNow, nameY), col(selected ? textMain : mix(textDim, textMain, .35f * hvNow)), name);
        if (i != 0) {
            char count[32];
            const int en = enabled_in_cat(i);
            if (en > 0) std::snprintf(count, sizeof(count), "%d/%d", en, int(cat.mods.size()));
            else std::snprintf(count, sizeof(count), "%d", int(cat.mods.size()));
            text_right(dl, g_small, catX + catW - 12.f, countY, col_a(en > 0 ? T.b : textDim, en > 0 ? .95f : .58f), count);
        } else {
            text_right(dl, g_small, catX + catW - 12.f, countY, col_a(T.b, .85f), ">");
        }
        if (pressed) {
            g_category = i;
            g_pages[i] = 0;
            g_pendingRisk.clear();
            close_dropdown();
            if (g_catFadeId != i) {
                g_catFadeId = i;
                g_catFade = 0.f;
            }
            if (i == 0 || cat.mods.empty()) {
                g_activeCat = -1;
                g_activeMod = -1;
            } else {
                g_activeCat = i;
                g_activeMod = 0;
            }
        }
        y += catStride;
    }

    // Status card
    dl->AddRectFilled(ImVec2(scX, scY), ImVec2(scX + scW, scY + scH), col(with_alpha(glass, op * 0.95f)), 14.f);
    dl->AddRect(ImVec2(scX, scY), ImVec2(scX + scW, scY + scH), col_a(T.a, .34f), 14.f, 0, 1.f);
    dl->AddRectFilled(ImVec2(scX + 12.f, scY + 12.f), ImVec2(scX + 15.f, scY + 28.f), col(with_alpha(T.b, .9f)), 1.5f);
    text_sz(dl, g_small, 17.f, ImVec2(scX + 22.f, scY + 10.f), col(with_alpha(T.b, .95f)), "LIVE STATUS");
    dl->PushClipRect(ImVec2(scX + 8.f, scY + 38.f), ImVec2(scX + scW - 8.f, scY + scH - 6.f), true);
    dl->AddText(g_small, 17.f * std::min(g_uiScale, 1.05f), ImVec2(scX + 14.f, scY + 38.f), col(textDim), cached_status().c_str(), nullptr, scW - 28.f);
    dl->PopClipRect();

    // Footer hints
    const float hy = kSideY + 828.f;
    const float hx = kSideX + 24.f;
    const float hintSz = 17.f * std::clamp(g_uiScale, .95f, 1.06f);
    dl->AddLine(ImVec2(hx, hy - 14.f), ImVec2(kSideX + kSideW - 24.f, hy - 14.f), col_a(T.a, .25f), 1.f);
    dl->AddText(g_small, hintSz, ImVec2(hx, hy), col(with_alpha(T.b, .92f)), "Y");
    dl->AddText(g_small, hintSz, ImVec2(hx + 26.f, hy), col(textDim), "Open / close menu");
    dl->AddText(g_small, hintSz, ImVec2(hx, hy + 25.f), col(with_alpha(T.b, .92f)), "TRIGGER");
    dl->AddText(g_small, hintSz, ImVec2(hx + 74.f, hy + 25.f), col(textDim), "Select / toggle");
    dl->AddText(g_small, hintSz, ImVec2(hx, hy + 50.f), col(with_alpha(T.b, .92f)), "R-STICK");
    dl->AddText(g_small, hintSz, ImVec2(hx + 74.f, hy + 50.f), col(textDim), "Scroll / adjust");
    dl->AddText(g_small, hintSz, ImVec2(hx, hy + 75.f), col(ImVec4(1.f, 0.55f, 0.35f, .92f)), "Private lobbies only");
}

// ---------------------------------------------------------------------------
// Header + mod rows
// ---------------------------------------------------------------------------
struct HoveredMod {
    int cat = -1;
    int mod = -1;
};

void draw_controls_toggle(ImDrawList* dl, const ModDef& m, const ModValue& v, float rowX, float rowY, float rowW,
                          float rowH, bool hovered, bool pending, float press = 0.f) {
    const Theme& T = theme();
    const ImVec4 textDim = g_settings.highContrast ? ImVec4(0.94f, 0.93f, 0.93f, 1.f) : ImVec4(0.68f, 0.68f, 0.74f, 1.f);
    const float trackW = 82.f, trackH = 34.f;
    const float tx = rowX + rowW - 24.f - trackW, ty = rowY + (rowH - trackH) * 0.5f;
    const float kv = std::clamp(v.visualValue, 0.f, 1.f);
    dl->AddRectFilled(ImVec2(tx, ty), ImVec2(tx + trackW, ty + trackH),
                      col(mix(ImVec4(0.10f, 0.06f, 0.07f, .96f), with_alpha(T.a, .92f), kv)), trackH * 0.5f);
    dl->AddRect(ImVec2(tx, ty), ImVec2(tx + trackW, ty + trackH),
                col_a(v.on ? T.b : (hovered ? T.b : T.a), hovered ? .95f : (.45f + .35f * kv)), trackH * 0.5f, 0, 1.5f);
    if (kv > 0.02f)
        dl->AddRectFilled(ImVec2(tx + 2.f, ty + 2.f), ImVec2(tx + trackW - 2.f, ty + trackH - 2.f),
                          col_a(T.b, .10f * kv * glow_amp(1.f)), (trackH - 4.f) * 0.5f);
    const float kx = tx + 17.f + kv * (trackW - 34.f), ky = ty + trackH * 0.5f;
    const float kr = 12.5f - 1.0f * press;
    dl->AddCircleFilled(ImVec2(kx, ky), kr + 3.f, col_a(v.on ? T.b : ImVec4(0.f, 0.f, 0.f, 1.f), v.on ? .22f : .28f), 24);
    dl->AddCircleFilled(ImVec2(kx, ky), kr, v.on ? IM_COL32(255, 255, 255, 255) : col(ImVec4(0.74f, 0.72f, 0.78f, 1.f)), 24);
    const std::string stateLabel = pending ? "CONFIRM?" : (v.on ? "ON" : "OFF");
    const ImVec4 labelCol = pending ? ImVec4(1.f, 0.55f, 0.28f, 1.f) : (v.on ? with_alpha(T.b, 1.f) : textDim);
    text_right(dl, g_small, tx - 14.f, rowY + (rowH - g_small->FontSize * g_uiScale) * 0.5f, col(labelCol), stateLabel);
}

void draw_controls_cycle(ImDrawList* dl, const ModDef& m, const ModValue& v, float rowX, float rowY, float rowW,
                         float rowH, bool hovered) {
    const Theme& T = theme();
    const float bw = 190.f, bh = 40.f;
    const float bx = rowX + rowW - 24.f - bw, by = rowY + (rowH - bh) * 0.5f;
    dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bw, by + bh),
                      col(hovered ? ImVec4(0.20f, 0.08f, 0.09f, 0.96f) : ImVec4(0.10f, 0.05f, 0.06f, 0.92f)), 9.f);
    dl->AddRect(ImVec2(bx, by), ImVec2(bx + bw, by + bh), col_a(hovered ? T.b : T.a, hovered ? .90f : .40f), 9.f, 0, 1.2f);
    const int optCount = int(m.options.size());
    std::string label = "-";
    if (optCount > 0) {
        const int idx = std::clamp(v.cycle, 0, optCount - 1);
        if (idx < optCount) label = m.options[idx];
    }
    label = fit_text(g_body, label, bw - 44.f);
    text(dl, g_body, ImVec2(bx + 12.f, by + (bh - g_body->FontSize * g_uiScale) * 0.5f - 1.f),
         col(ImVec4(0.97f, 0.95f, 0.95f, 1.f)), label);
    text_right(dl, g_small, bx + bw - 10.f, by + (bh - g_small->FontSize * g_uiScale) * 0.5f,
               col(with_alpha(T.b, .95f)), ">");
}

// Dropdown trigger button visuals. The caller submits its InvisibleButton in
// the row's click block (so row hover/click state is known before the row
// background is painted) and writes the popup anchor globals when open.
void draw_controls_dropdown(ImDrawList* dl, const ModDef& m, const ModValue& v, float rowX, float rowY, float rowW,
                            float rowH, bool hovered, bool open) {
    const Theme& T = theme();
    const float bw = 190.f, bh = 40.f;
    const float bx = rowX + rowW - 24.f - bw, by = rowY + (rowH - bh) * 0.5f;
    const ImVec4 fill = open ? with_alpha(mix(T.a, ImVec4(0.08f, 0.03f, 0.04f, 1.f), 0.55f), 0.97f)
                       : (hovered ? ImVec4(0.20f, 0.08f, 0.09f, 0.96f) : ImVec4(0.10f, 0.05f, 0.06f, 0.92f));
    dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bw, by + bh), col(fill), 9.f);
    dl->AddRect(ImVec2(bx, by), ImVec2(bx + bw, by + bh),
                col_a(open ? T.b : (hovered ? T.b : T.a), open ? 1.f : (hovered ? 0.92f : 0.52f)), 9.f, 0, open ? 1.8f : 1.2f);
    const int optCount = int(m.options.size());
    std::string label = "-";
    if (optCount > 0) {
        const int idx = std::clamp(v.cycle, 0, optCount - 1);
        if (idx < optCount) label = m.options[idx];
    }
    label = fit_text(g_body, label, bw - 52.f);
    text(dl, g_body, ImVec2(bx + 12.f, by + (bh - g_body->FontSize * g_uiScale) * 0.5f - 1.f),
         col(ImVec4(0.97f, 0.95f, 0.95f, 1.f)), label);
    // Chevron: down when closed, up when open.
    const float cx = bx + bw - 20.f, cy = by + bh * 0.5f;
    const ImU32 chev = col(with_alpha(open ? T.b : (hovered ? T.b : T.a), 0.98f));
    if (open) dl->AddTriangleFilled(ImVec2(cx - 6.f, cy + 4.f), ImVec2(cx + 6.f, cy + 4.f), ImVec2(cx, cy - 4.f), chev);
    else dl->AddTriangleFilled(ImVec2(cx - 6.f, cy - 4.f), ImVec2(cx + 6.f, cy - 4.f), ImVec2(cx, cy + 4.f), chev);
}

void draw_controls_action(ImDrawList* dl, const ModDef& m, const ModValue& v, float rowX, float rowY, float rowW,
                          float rowH, bool hovered) {
    const Theme& T = theme();
    const bool flash = v.actionFlashUntil > g_time;
    const float bw = 112.f, bh = 40.f;
    const float bx = rowX + rowW - 24.f - bw, by = rowY + (rowH - bh) * 0.5f;
    const ImVec4 fill = flash ? with_alpha(T.b, .88f) : (hovered ? mix(T.a, ImVec4(0.35f, 0.10f, 0.12f, 1.f), 0.45f) : with_alpha(mix(T.a, ImVec4(0.12f, 0.05f, 0.06f, 1.f), 0.62f), .94f));
    dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bw, by + bh), col(fill), 10.f);
    dl->AddRect(ImVec2(bx, by), ImVec2(bx + bw, by + bh), col_a(hovered ? T.b : T.a, hovered ? .95f : .65f), 10.f, 0, 1.3f);
    text_center(dl, g_body, bx + bw * 0.5f, by + (bh - g_body->FontSize * g_uiScale) * 0.5f - 1.f,
                col(ImVec4(0.97f, 0.98f, 1.f, 1.f)), "RUN  >");
}

void draw_mod_list(ImDrawList* dl, HoveredMod& hoveredOut) {
    const Theme& T = theme();
    const auto& cat = (*g_cats)[g_category];
    auto& vals = values();
    const float op = g_settings.opacity;
    const ImVec4 textMain = g_settings.highContrast ? ImVec4(1, 1, 1, 1) : ImVec4(0.97f, 0.95f, 0.95f, 1.f);
    const ImVec4 textDim = g_settings.highContrast ? ImVec4(0.94f, 0.93f, 0.93f, 1.f) : ImVec4(0.72f, 0.69f, 0.70f, 1.f);
    const int style = std::clamp(g_settings.style, 0, 6);
    const float rowH = scaled_row_height();
    const float stride = rowH + 6.f;
    const float rowX = kMainX, rowW = kMainW;
    const float yStart = 130.f;
    static std::vector<int> order;
    build_visible_order(g_category, order);
    const int pageSize = effective_page_size();
    const int count = int(order.size());
    const int pages = std::max(1, (count + pageSize - 1) / pageSize);
    int& page = g_pages[g_category];
    page = std::clamp(page, 0, pages - 1);
    const int start = page * pageSize;
    const int show = std::min(pageSize, count - start);
    const float rowRound = style == 2 ? 20.f : (style == 0 ? 12.f : (style == 3 ? 14.f : (style == 4 ? 4.f : 9.f)));
    const bool minimal = style == 4;
    const float slideT = g_pageSlideCat == g_category
                             ? std::clamp(float((g_time - g_pageSlideStart) / kPageSlideSec), 0.f, 1.f)
                             : 1.f;
    const float slideOff = g_motion ? (1.f - ease_out_cubic(slideT)) * 12.f * g_pageSlideDir : 0.f;

    // Validate popup ownership against the currently visible page; switching
    // category or page closes any open dropdown.
    if (g_ddVi >= 0) {
        const bool valid = g_ddCat == g_category && g_ddMod >= 0 && g_ddMod < int(cat.mods.size()) &&
                           order_contains_page(order, start, show, g_ddMod) &&
                           g_ddVi == g_offsets[g_category] + g_ddMod &&
                           cat.mods[g_ddMod].type == ModType::Dropdown;
        if (!valid) close_dropdown();
    }
    const bool popupOpen = g_ddVi >= 0;

    if (show == 0) {
        // Empty state (active-only filter with no active controls) or filtered page.
        const float ey = 148.f;
        dl->AddRectFilled(ImVec2(rowX, ey), ImVec2(rowX + rowW, ey + 104.f), col(with_alpha(T.on, op * .70f)), 16.f);
        dl->AddRect(ImVec2(rowX, ey), ImVec2(rowX + rowW, ey + 104.f), col_a(T.a, .40f), 16.f, 0, 1.2f);
        text_center(dl, g_body, rowX + rowW * 0.5f, ey + 30.f, col(textMain),
                    g_settings.activeOnly ? "No active mods in this category" : "No mods in this category");
        text_center(dl, g_small, rowX + rowW * 0.5f, ey + 64.f, col(textDim),
                    g_settings.activeOnly ? "Turn off ACTIVE ONLY in Settings to see every row." : "Switch category from the sidebar.");
        return;
    }

    for (int n = 0; n < show; ++n) {
        const int mi = order[start + n];
        const int vi = g_offsets[g_category] + mi;
        const auto& m = cat.mods[mi];
        auto& v = vals[vi];
        const float y = yStart + n * stride + slideOff;
        const float rowRight = rowX + rowW;
        const bool isSlider = m.type == ModType::Slider;
        const bool isDropdown = m.type == ModType::Dropdown;
        const float ctrlStart = rowRight - 24.f - (isSlider ? 520.f : 200.f);
        const bool pending = !g_pendingRisk.empty() && g_pendingRisk == m.id && g_time < g_pendingRiskUntil;
        if (!g_pendingRisk.empty() && g_time >= g_pendingRiskUntil) g_pendingRisk.clear();
        const bool rowOpen = isDropdown && popupOpen && g_ddVi == vi;

        // While a dropdown popup is open every row item is suppressed so clicks
        // can never fall through to (or be claimed by) rows under the popup.
        bool rowHovered = false;
        bool clicked = false;
        bool ddTriggerHovered = false;
        if (!popupOpen) {
            if (isSlider || isDropdown) {
                ImGui::PushID(vi);
                ImGui::SetCursorPos(ImVec2(rowX, y));
                const bool textPressed = ImGui::InvisibleButton("##rowText", ImVec2(std::max(40.f, ctrlStart - 12.f - rowX), rowH));
                rowHovered = ImGui::IsItemHovered();
                if (isDropdown) clicked = textPressed;
                if (isDropdown) {
                    const float bx = rowRight - 24.f - 190.f;
                    const float by = y + (rowH - 40.f) * 0.5f;
                    ImGui::SetCursorPos(ImVec2(bx, by));
                    const bool trigPressed = ImGui::InvisibleButton("##dropdown", ImVec2(190.f, 40.f));
                    ddTriggerHovered = ImGui::IsItemHovered();
                    if (trigPressed) clicked = true;
                }
                ImGui::PopID();
            } else {
                ImGui::PushID(vi);
                ImGui::SetCursorPos(ImVec2(rowX, y));
                clicked = ImGui::InvisibleButton("##row", ImVec2(rowW, rowH));
                rowHovered = ImGui::IsItemHovered();
                ImGui::PopID();
            }
        }
        if (ddTriggerHovered) rowHovered = true;

        // Background
        const bool lit = is_highlighted(m, v);
        const bool flash = m.type == ModType::Action && v.actionFlashUntil > g_time;
        float hvNow = 0.f;
        if (vi < int(g_hoverAnim.size())) {
            float& hv = g_hoverAnim[vi];
            hv = approach(hv, rowHovered || rowOpen ? 1.f : 0.f, 16.f);
            hvNow = hv;
        }
        ImVec4 bg = lit ? with_alpha(mix(T.on, T.a, flash ? 0.55f : 0.12f), .95f) : ImVec4(0.060f, 0.038f, 0.042f, 0.86f);
        if (style == 3) bg.w *= 0.78f;
        if (hvNow > 0.f) bg = mix(bg, with_alpha(T.a, .40f), 0.35f * hvNow);
        if (rowOpen) bg = mix(bg, with_alpha(T.a, .42f), 0.42f);
        if (pending) bg = mix(bg, ImVec4(0.55f, 0.25f, 0.08f, 0.95f), 0.55f);
        bg.w = std::min(bg.w, std::max(0.86f, op));
        if (!minimal) {
            dl->AddRectFilled(ImVec2(rowX, y), ImVec2(rowX + rowW, y + rowH), col(bg), rowRound);
            const float bthick = style == 5 ? 2.2f : 1.1f;
            if (hvNow > .02f && g_glowMul > 0.f)
                dl->AddRectFilled(ImVec2(rowX, y), ImVec2(rowX + rowW, y + rowH), col_a(T.a, .045f * hvNow * glow_amp(1.f)), rowRound);
            if (rowHovered || lit || pending || m.risky || rowOpen) {
                const ImVec4 bc = rowOpen ? T.b : (pending ? ImVec4(1.f, 0.52f, 0.25f, 0.9f) : (m.risky && g_settings.riskyBadge ? ImVec4(1.f, 0.42f, 0.24f, rowHovered ? 0.75f : 0.35f) : T.a));
                dl->AddRect(ImVec2(rowX, y), ImVec2(rowX + rowW, y + rowH), col_a(bc, rowOpen ? 0.95f : (rowHovered ? 0.88f : bc.w * 0.7f)), rowRound, 0, rowOpen ? bthick + 0.5f : bthick);
            }
        } else {
            dl->AddLine(ImVec2(rowX + 8.f, y + rowH), ImVec2(rowX + rowW - 8.f, y + rowH), col_a(T.a, lit || rowOpen ? .55f : .18f), 1.f);
            if (rowHovered || rowOpen) dl->AddRectFilled(ImVec2(rowX, y), ImVec2(rowX + rowW, y + rowH), col_a(T.a, rowOpen ? .16f : .10f), 4.f);
        }
        if (lit || rowHovered || rowOpen) {
            dl->AddRectFilled(ImVec2(rowX + 7.f, y + 11.f), ImVec2(rowX + 11.f, y + rowH - 11.f),
                              col(with_alpha(rowOpen ? T.b : (pending ? ImVec4(1.f, 0.52f, 0.25f, 1.f) : (m.risky && g_settings.riskyBadge ? ImVec4(1.f, 0.42f, 0.24f, 1.f) : T.b)), .95f)), 2.f);
        }

        // Name + badges
        const float nameX = rowX + 24.f;
        const bool showDesc = g_settings.descriptions && (rowH >= 68.f);
        const float nameSz = g_body->FontSize * g_uiScale;
        const float nameY = showDesc ? y + rowH * 0.10f : y + (rowH - nameSz) * 0.5f - 1.f;
        const std::string shownName = fit_text(g_body, m.name, std::max(60.f,
            (m.type == ModType::Toggle ? rowRight - 24.f - 82.f - 14.f - text_w(g_small, "CONFIRM?") - 14.f : ctrlStart - 12.f) - nameX));
        text(dl, g_body, ImVec2(nameX, nameY), col(lit || rowHovered ? textMain : mix(textMain, textDim, 0.18f)), shownName);
        float badgeX = nameX + text_w(g_body, shownName) + 12.f;
        const float badgeY = nameY + (nameSz - 22.f * g_uiScale) * 0.5f;
        if (g_settings.showTags && m.badge && badgeX + text_w_sz(g_small, 16.f, m.badge) + 14.f < ctrlStart - 8.f) {
            badge_pill(dl, badgeX, badgeY, m.badge, badge_color(m.badge));
        }
        if (pending && badgeX + 150.f < ctrlStart) {
            text_sz(dl, g_small, 16.f, ImVec2(badgeX + 62.f, badgeY + 1.f), col(ImVec4(1.f, 0.62f, 0.30f, 1.f)), "click again");
        }

        // Inline description
        if (showDesc) {
            const float maxDescW = ctrlStart - nameX - 16.f;
            if (maxDescW > 90.f) {
                const std::string d = fit_text(g_small, m.desc, maxDescW);
                text(dl, g_small, ImVec2(nameX, y + rowH * 0.56f), col(with_alpha(textDim, .92f)), d);
            }
        }

        // Controls
        if (m.type == ModType::Toggle) {
            const float tpress = g_settings.feedbackPulse ? std::clamp(g_pressAnim, 0.f, 1.f) : 0.f;
            draw_controls_toggle(dl, m, v, rowX, y, rowW, rowH, rowHovered, pending, tpress);
        } else if (m.type == ModType::Cycle) {
            draw_controls_cycle(dl, m, v, rowX, y, rowW, rowH, rowHovered);
        } else if (m.type == ModType::Action) {
            draw_controls_action(dl, m, v, rowX, y, rowW, rowH, rowHovered);
        } else if (m.type == ModType::Dropdown) {
            const bool willOpen = rowOpen || clicked;
            if (willOpen) {
                g_ddAnchorX = rowX + rowW - 24.f - 190.f;
                g_ddAnchorY = y + (rowH - 40.f) * 0.5f;
                g_ddAnchorW = 190.f;
                g_ddAnchorH = 40.f;
            }
            draw_controls_dropdown(dl, m, v, rowX, y, rowW, rowH, ddTriggerHovered, willOpen);
        } else {
            // Slider: - [track with fill + knob] + [DEF] value/def hint, min/max under track
            const float ctrlRight = rowRight - 24.f;
            const float valueW = 96.f;
            const float btnW = 44.f, btnH = 44.f, resetW = 44.f;
            const float resetX = ctrlRight - valueW - 8.f - resetW;
            const float plusX = resetX - 8.f - btnW;
            const float trackX = ctrlStart + 54.f;
            const float trackW = 256.f;
            const float minusX = ctrlStart;
            const float cy = y + (rowH - btnH) * 0.5f;
            const float range = std::max(0.0001f, m.maxValue - m.minValue);
            const float step = m.step > 0.f ? m.step : range / 100.f;
            ImGui::PushID(vi);
            bool minusHovered = false, plusHovered = false, resetHovered = false;
            bool trackHovered = false, trackActive = false;
            if (g_sliderResetVi == vi && !ImGui::IsMouseDown(0)) g_sliderResetVi = -1;
            const bool resetHold = g_sliderResetVi == vi;
            if (!popupOpen) {
                // minus
                ImGui::SetCursorPos(ImVec2(minusX, cy));
                const bool minusPressed = ImGui::InvisibleButton("##minus", ImVec2(btnW, btnH));
                minusHovered = ImGui::IsItemHovered();
                if (minusPressed) {
                    const float nv = std::clamp(v.value - step, m.minValue, m.maxValue);
                    if (std::fabs(nv - v.value) > range * 0.0001f) {
                        v.value = nv;
                        apply_change(g_category, mi);
                    }
                }
                // track: press/click jumps to that value, drag while held, double-click resets
                ImGui::SetCursorPos(ImVec2(trackX, cy));
                ImGui::InvisibleButton("##track", ImVec2(trackW, btnH));
                trackHovered = ImGui::IsItemHovered();
                trackActive = ImGui::IsItemActive();
                const bool dbl = !resetHold && trackHovered && ImGui::IsMouseDoubleClicked(0);
                if (dbl) {
                    g_sliderResetVi = vi;
                    if (std::fabs(v.value - m.defaultValue) > range * 0.0001f) {
                        v.value = m.defaultValue;
                        apply_change(g_category, mi);
                    }
                } else if (!resetHold && trackActive) {
                    const float frac = std::clamp((ImGui::GetIO().MousePos.x - trackX) / trackW, 0.f, 1.f);
                    const float nv = std::clamp(m.minValue + frac * range, m.minValue, m.maxValue);
                    if (std::fabs(nv - v.value) > range * 0.0002f) {
                        v.value = nv;
                        apply_change(g_category, mi);
                    }
                }
                // plus
                ImGui::SetCursorPos(ImVec2(plusX, cy));
                const bool plusPressed = ImGui::InvisibleButton("##plus", ImVec2(btnW, btnH));
                plusHovered = ImGui::IsItemHovered();
                if (plusPressed) {
                    const float nv = std::clamp(v.value + step, m.minValue, m.maxValue);
                    if (std::fabs(nv - v.value) > range * 0.0001f) {
                        v.value = nv;
                        apply_change(g_category, mi);
                    }
                }
                // reset to default
                ImGui::SetCursorPos(ImVec2(resetX, cy));
                const bool resetPressed = ImGui::InvisibleButton("##reset", ImVec2(resetW, btnH));
                resetHovered = ImGui::IsItemHovered();
                if (resetPressed) {
                    if (std::fabs(v.value - m.defaultValue) > range * 0.0001f) {
                        v.value = m.defaultValue;
                        apply_change(g_category, mi);
                    }
                }
                // Mouse wheel / right-stick fine adjust while over this slider cluster.
                const ImVec2 mp = ImGui::GetIO().MousePos;
                const float wheel = ImGui::GetIO().MouseWheel;
                const bool clusterHovered = mp.x >= ctrlStart && mp.x <= ctrlRight && mp.y >= y && mp.y <= y + rowH;
                if (clusterHovered && wheel != 0.f && !trackActive) {
                    // Fine step: 1/5 of the row step per wheel notch (0.2x the
                    // old full-step jump), still clamped to [min, max].
                    const float nv = std::clamp(v.value + wheel * step * 0.2f, m.minValue, m.maxValue);
                    if (std::fabs(nv - v.value) > range * 0.0001f) {
                        v.value = nv;
                        apply_change(g_category, mi);
                    }
                }
            }
            ImGui::PopID();

            // Smooth knob/fill animation toward the real value (snaps while dragging).
            if (!std::isfinite(v.visualValue)) v.visualValue = v.value;
            if (trackActive) {
                v.visualValue = v.value;
            } else {
                const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.001f, 0.1f);
                const float k = 1.f - std::exp(-dt * 18.f);
                v.visualValue += (v.value - v.visualValue) * k;
                if (std::fabs(v.visualValue - v.value) < range * 0.0005f) v.visualValue = v.value;
            }
            v.visualValue = std::clamp(v.visualValue, m.minValue, m.maxValue);
            const float frac = std::clamp((v.visualValue - m.minValue) / range, 0.f, 1.f);
            const float defFrac = std::clamp((m.defaultValue - m.minValue) / range, 0.f, 1.f);
            const bool atMin = v.value <= m.minValue + range * 0.0005f;
            const bool atMax = v.value >= m.maxValue - range * 0.0005f;
            const bool isDef = is_default(m, v);
            const bool focus = trackHovered || trackActive || minusHovered || plusHovered || resetHovered;

            // minus / plus / reset buttons
            auto draw_step_button = [&](float bx, const char* glyph, bool hovered, bool dim) {
                dl->AddRectFilled(ImVec2(bx, cy), ImVec2(bx + btnW, cy + btnH),
                                  col(hovered ? with_alpha(mix(T.a, ImVec4(0.24f, 0.09f, 0.10f, 1.f), 0.45f), .96f)
                                              : ImVec4(0.095f, 0.052f, 0.058f, 0.93f)), 10.f);
                dl->AddRect(ImVec2(bx, cy), ImVec2(bx + btnW, cy + btnH),
                            col_a(hovered ? T.b : T.a, hovered ? .90f : .38f), 10.f, 0, 1.1f);
                text_center(dl, g_body, bx + btnW * 0.5f, cy + (btnH - g_body->FontSize * g_uiScale) * 0.5f - 1.f,
                            col(with_alpha(textMain, dim ? 0.42f : 0.98f)), glyph);
            };
            draw_step_button(minusX, "-", minusHovered, atMin);
            draw_step_button(plusX, "+", plusHovered, atMax);
            dl->AddRectFilled(ImVec2(resetX, cy), ImVec2(resetX + resetW, cy + btnH),
                              col(resetHovered ? with_alpha(mix(T.a, ImVec4(0.24f, 0.09f, 0.10f, 1.f), 0.35f), .96f)
                                               : ImVec4(0.12f, 0.05f, 0.06f, 0.93f)), 10.f);
            dl->AddRect(ImVec2(resetX, cy), ImVec2(resetX + resetW, cy + btnH),
                        col_a(resetHovered ? T.b : T.a, resetHovered ? .92f : (isDef ? .26f : .48f)), 10.f, 0, 1.1f);
            text_center_sz(dl, g_small, 15.f, resetX + resetW * 0.5f, cy + (btnH - 16.f) * 0.5f,
                           col(with_alpha(isDef && !resetHovered ? textDim : textMain, isDef && !resetHovered ? .66f : .96f)), "DEF");

            // track bar + fill
            const float barH = 16.f, barCy = cy + btnH * 0.5f;
            const float barY = barCy - barH * 0.5f;
            // Keep the 17px focus halo inside the track bounds.
            const float knobX = std::clamp(trackX + trackW * frac, trackX + 8.f, trackX + trackW - 8.f);
            dl->AddRectFilled(ImVec2(trackX, barY), ImVec2(trackX + trackW, barY + barH), col(ImVec4(0.070f, 0.030f, 0.034f, 0.97f)), barH * 0.5f);
            dl->AddRect(ImVec2(trackX, barY), ImVec2(trackX + trackW, barY + barH),
                        col_a(focus ? T.b : T.a, focus ? .90f : .42f), barH * 0.5f, 0, focus ? 1.5f : 1.1f);
            if (frac > 0.002f) {
                const ImVec4 fillCol = mix(T.a, T.b, frac * 0.55f);
                dl->AddRectFilled(ImVec2(trackX, barY + 2.f), ImVec2(knobX, barY + barH - 2.f), col(with_alpha(fillCol, .96f)), (barH - 4.f) * 0.5f);
            }
            // default marker tick
            const float defX = trackX + trackW * defFrac;
            dl->AddLine(ImVec2(defX, barY - 4.f), ImVec2(defX, barY + barH + 4.f), col_a(T.b, .82f), 2.f);
            // knob
            if (focus) dl->AddCircleFilled(ImVec2(knobX, barCy), 17.f, col_a(T.b, .16f), 28);
            dl->AddCircleFilled(ImVec2(knobX, barCy + 1.5f), 12.5f, IM_COL32(0, 0, 0, 96), 28);
            dl->AddCircleFilled(ImVec2(knobX, barCy), 11.5f, col(with_alpha(T.b, .98f)), 28);
            dl->AddCircleFilled(ImVec2(knobX, barCy), 8.2f, IM_COL32(250, 251, 255, 255), 24);
            dl->AddCircleFilled(ImVec2(knobX, barCy), 2.6f, col(with_alpha(T.a, 1.f)), 12);

            // min / max hints under the track (scaled small font)
            const ImU32 hintCol = col(with_alpha(textDim, .82f));
            const float hintY = barY + barH + 3.f;
            text_sz(dl, g_small, 14.f, ImVec2(trackX, hintY), hintCol, "min " + fmt_slider_value(m, m.minValue));
            text_right_sz(dl, g_small, 14.f, trackX + trackW, hintY, hintCol, "max " + fmt_slider_value(m, m.maxValue));

            // current value + default hint in the right-hand value column
            const std::string valStr = fmt_slider_value(m, v.value);
            text_right(dl, g_body, ctrlRight, y + (rowH >= 70.f ? 10.f : 6.f),
                       col(mix(textMain, T.b, focus ? 0.55f : 0.35f)), valStr);
            const std::string defStr = "def " + fmt_slider_value(m, m.defaultValue);
            text_right_sz(dl, g_small, 15.f, ctrlRight, y + (rowH >= 70.f ? 41.f : 36.f),
                          col(with_alpha(isDef ? T.b : textDim, isDef ? .88f : .78f)), defStr);

            if (focus) rowHovered = true;
        }

        if (rowHovered) {
            hoveredOut.cat = g_category;
            hoveredOut.mod = mi;
        }

        if (clicked) {
            if (m.type == ModType::Toggle) {
                if (m.risky && g_settings.confirmRisky && !v.on) {
                    if (pending) {
                        v.on = true;
                        g_pendingRisk.clear();
                        apply_change(g_category, mi);
                        g_activeCat = g_category;
                        g_activeMod = mi;
                    } else {
                        g_pendingRisk = m.id;
                        g_pendingRiskUntil = g_time + 2.5;
                    }
                } else {
                    v.on = !v.on;
                    apply_change(g_category, mi);
                    g_activeCat = g_category;
                    g_activeMod = mi;
                }
            } else if (m.type == ModType::Cycle) {
                if (!m.options.empty()) {
                    v.cycle = (std::clamp(v.cycle, 0, int(m.options.size()) - 1) + 1) % int(m.options.size());
                    apply_change(g_category, mi);
                    g_activeCat = g_category;
                    g_activeMod = mi;
                }
            } else if (m.type == ModType::Action) {
                fire_action(g_category, mi);
                g_activeCat = g_category;
                g_activeMod = mi;
            } else if (m.type == ModType::Dropdown) {
                if (!m.options.empty()) {
                    open_dropdown(vi, g_category, mi, v.cycle);
                    g_pendingRisk.clear();
                    g_activeCat = g_category;
                    g_activeMod = mi;
                }
            }
        }
    }
    // While the popup is open the footer keeps describing its owning mod.
    if (g_ddVi >= 0) {
        hoveredOut.cat = g_ddCat;
        hoveredOut.mod = g_ddMod;
    }
}

// ---------------------------------------------------------------------------
// Header (category title + pagination)
// ---------------------------------------------------------------------------
void draw_header(ImDrawList* dl) {
    const Theme& T = theme();
    const auto& cat = (*g_cats)[g_category];
    const ImVec4 textMain = g_settings.highContrast ? ImVec4(1, 1, 1, 1) : ImVec4(0.97f, 0.95f, 0.95f, 1.f);
    const ImVec4 textDim = g_settings.highContrast ? ImVec4(0.94f, 0.93f, 0.93f, 1.f) : ImVec4(0.72f, 0.69f, 0.70f, 1.f);

    text(dl, g_header, ImVec2(kMainX, 32.f), col(textMain), cat.name);
    const std::string tag = fit_text(g_small, cat.tagline, 540.f);
    text(dl, g_small, ImVec2(kMainX, 78.f), col(with_alpha(textDim, .95f)), tag);

    static std::vector<int> headerOrder;
    build_visible_order(g_category, headerOrder);
    const int visCount = int(headerOrder.size());

    if (g_category != 0 && !cat.mods.empty()) {
        char count[112];
        const int active = enabled_in_cat(g_category);
        if (g_settings.activeCount) {
            std::snprintf(count, sizeof(count), "%d ACTIVE  |  %d SHOWN / %d", active, visCount,
                          int(cat.mods.size()));
        } else if (g_settings.activeOnly) {
            std::snprintf(count, sizeof(count), "%d shown  |  %d active  |  %d total", visCount, active,
                          int(cat.mods.size()));
        } else {
            std::snprintf(count, sizeof(count), "%d mods  |  %d active", int(cat.mods.size()), active);
        }
        if (g_settings.activeCount) {
            const std::string cs(count);
            const float cw = text_w(g_small, cs);
            const float ch = std::max(26.f, g_small->FontSize * g_uiScale + 8.f);
            const float cx = 1328.f - cw - 12.f, cy = 74.f;
            dl->AddRectFilled(ImVec2(cx, cy), ImVec2(cx + cw + 24.f, cy + ch), col_a(T.a, .22f), ch * .5f);
            dl->AddRect(ImVec2(cx, cy), ImVec2(cx + cw + 24.f, cy + ch), col_a(active > 0 ? T.b : T.a, active > 0 ? .90f : .45f),
                        ch * .5f, 0, 1.4f);
            text_right(dl, g_small, 1316.f, cy + (ch - g_small->FontSize * g_uiScale) * 0.5f,
                       col(active > 0 ? T.b : textDim), cs);
        } else {
            text_right(dl, g_small, 1336.f, 84.f, col(with_alpha(textDim, .85f)), std::string(count));
        }

        if (visCount > 0) {
            const int pageSize = effective_page_size();
            const int pages = std::max(1, (visCount + pageSize - 1) / pageSize);
            int& page = g_pages[g_category];
            page = std::clamp(page, 0, pages - 1);
            const bool prevEnabled = page > 0;
            const bool nextEnabled = page + 1 < pages;
            if (button(dl, "page_prev", 1344.f, 44.f, 48.f, 44.f, "<", ImVec4(0.10f, 0.04f, 0.05f, 0.92f), with_alpha(mix(T.a, ImVec4(0.22f, 0.08f, 0.10f, 1.f), 0.45f), .96f), with_alpha(T.a, .60f), textMain, prevEnabled, 9.f)) {
                if (page > 0) {
                    page--;
                    g_pageSlideCat = g_category;
                    g_pageSlideStart = g_time;
                    g_pageSlideDir = -1.f;
                }
                g_pendingRisk.clear();
                close_dropdown();
            }
            char pageText[32];
            std::snprintf(pageText, sizeof(pageText), "%d / %d", page + 1, pages);
            text_center(dl, g_small, 1446.f, 55.f, col(textDim), pageText);
            if (button(dl, "page_next", 1496.f, 44.f, 48.f, 44.f, ">", ImVec4(0.10f, 0.04f, 0.05f, 0.92f), with_alpha(mix(T.a, ImVec4(0.24f, 0.09f, 0.10f, 1.f), 0.45f), .96f), with_alpha(T.a, .60f), textMain, nextEnabled, 9.f)) {
                if (page + 1 < pages) {
                    page++;
                    g_pageSlideCat = g_category;
                    g_pageSlideStart = g_time;
                    g_pageSlideDir = 1.f;
                }
                g_pendingRisk.clear();
                close_dropdown();
            }
        }
    }
    const float press = g_settings.feedbackPulse ? std::clamp(g_pressAnim, 0.f, 1.f) : 0.f;
    dl->AddLine(ImVec2(kMainX, 116.f), ImVec2(kMainRight, 116.f), col_a(T.a, .34f + .34f * press), 1.2f + press);
    if (press > .02f && g_glowMul > 0.f) {
        dl->AddRectFilled(ImVec2(kMainX, 114.f), ImVec2(kMainRight, 117.f),
                          col_a(T.b, .10f * press * glow_amp(1.f)), 1.5f);
    }
}

// ---------------------------------------------------------------------------
// Detail footer
// ---------------------------------------------------------------------------
void draw_footer(ImDrawList* dl, const HoveredMod& hovered) {
    const Theme& T = theme();
    const float op = g_settings.opacity;
    const ImVec4 textMain = g_settings.highContrast ? ImVec4(1, 1, 1, 1) : ImVec4(0.97f, 0.95f, 0.95f, 1.f);
    const ImVec4 textDim = g_settings.highContrast ? ImVec4(0.94f, 0.93f, 0.93f, 1.f) : ImVec4(0.72f, 0.69f, 0.70f, 1.f);
    int ci = hovered.cat, mi = hovered.mod;
    if (ci != g_category) {
        ci = g_activeCat;
        mi = g_activeMod;
    }
    const bool valid = ci == g_category && mi >= 0 && g_category != 0 && mi < int((*g_cats)[g_category].mods.size());
    const float fx = kMainX, fy = 800.f, fw = kMainW, fh = 140.f;
    dl->AddRectFilled(ImVec2(fx, fy), ImVec2(fx + fw, fy + fh), col(with_alpha(ImVec4(0.034f, 0.012f, 0.014f, 1.f), op * 0.96f)), 16.f);
    const bool risky = valid && ((*g_cats)[g_category].mods[mi].risky || ((*g_cats)[g_category].mods[mi].badge && !std::strcmp((*g_cats)[g_category].mods[mi].badge, "RISK")));
    dl->AddRect(ImVec2(fx, fy), ImVec2(fx + fw, fy + fh), col_a(risky ? ImVec4(1.f, 0.45f, 0.26f, 1.f) : T.a, risky ? .55f : .32f), 16.f, 0, 1.2f);

    if (!valid) {
        text(dl, g_small, ImVec2(fx + 22.f, fy + 24.f), col(with_alpha(T.b, .92f)), "DETAILS");
        const std::string hint = g_category == 0
            ? "Main shows headline cheats, quick toggles and session diagnostics. Use the sidebar to open the full mod list."
            : "Point at a mod to read its full description. Point at the selected row and pull the trigger to toggle or run it.";
        wrapped(dl, g_small, ImVec2(fx + 22.f, fy + 54.f), col(textDim), hint, fw - 44.f);
        return;
    }

    const auto& m = (*g_cats)[g_category].mods[mi];
    const auto& v = values()[g_offsets[g_category] + mi];
    text(dl, g_body, ImVec2(fx + 22.f, fy + 14.f), col(textMain), m.name);
    float bx = fx + 22.f + text_w(g_body, m.name) + 14.f;
    if (m.badge) {
        badge_pill(dl, bx, fy + 17.f, m.badge, badge_color(m.badge));
        bx += text_w_sz(g_small, 16.f, m.badge) + 30.f;
    }
    std::string state;
    if (m.type == ModType::Toggle) state = v.on ? "ENABLED" : "DISABLED";
    else if (is_choice_type(m.type)) {
        if (v.cycle >= 0 && v.cycle < int(m.options.size())) {
            state = "VALUE: " + m.options[v.cycle];
            if (m.type == ModType::Dropdown) {
                char ob[32];
                std::snprintf(ob, sizeof(ob), "  (%d/%d)", v.cycle + 1, int(m.options.size()));
                state += ob;
            }
        }
    } else if (m.type == ModType::Slider) {
        state = "VALUE: " + fmt_slider_value(m, v.value);
        state += "  |  RANGE " + fmt_slider_value(m, m.minValue) + " - " + fmt_slider_value(m, m.maxValue);
        state += "  |  DEFAULT " + fmt_slider_value(m, m.defaultValue);
        if (is_default(m, v)) state += "  (DEFAULT)";
    } else if (m.type == ModType::Action) state = "ACTION";
    text_right(dl, g_small, fx + fw - 22.f, fy + 20.f, col(with_alpha(T.b, .92f)), state);
    // Leave the bottom-right corner clear: the world resize grab handle sits
    // over it and must stay readable and unobstructed.
    const float descSz = std::clamp(21.f * g_uiScale, 17.f, 23.f);
    dl->PushClipRect(ImVec2(fx + 18.f, fy + 48.f), ImVec2(fx + fw - 66.f, fy + fh - 8.f), true);
    dl->AddText(g_small, descSz, ImVec2(fx + 22.f, fy + 50.f), col(with_alpha(textDim, .98f)), m.desc.c_str(), nullptr, fw - 92.f);
    dl->PopClipRect();
}

// ---------------------------------------------------------------------------
// Dropdown popup (drawn after the footer so it sits above rows and footer)
// ---------------------------------------------------------------------------
void draw_dropdown_popup(ImDrawList* dl) {
    if (g_ddVi < 0) return;
    if (!g_cats || g_ddCat != g_category || g_ddCat < 0 || g_ddCat >= int(g_cats->size())) {
        close_dropdown();
        return;
    }
    const auto& cat = (*g_cats)[g_ddCat];
    if (g_ddMod < 0 || g_ddMod >= int(cat.mods.size())) { close_dropdown(); return; }
    const auto& m = cat.mods[g_ddMod];
    if (m.type != ModType::Dropdown || m.options.empty()) { close_dropdown(); return; }
    auto& vals = values();
    if (g_ddVi < 0 || g_ddVi >= int(vals.size()) || g_ddVi != g_offsets[g_ddCat] + g_ddMod) {
        close_dropdown();
        return;
    }
    auto& v = vals[g_ddVi];

    const Theme& T = theme();
    const ImVec4 textMain = g_settings.highContrast ? ImVec4(1, 1, 1, 1) : ImVec4(0.97f, 0.95f, 0.95f, 1.f);
    const ImVec4 textDim = g_settings.highContrast ? ImVec4(0.94f, 0.93f, 0.93f, 1.f) : ImVec4(0.72f, 0.69f, 0.70f, 1.f);
    const int count = int(m.options.size());
    const int visible = std::min(kDdVisible, count);
    const int maxScroll = std::max(0, count - visible);
    const int selected0 = std::clamp(v.cycle, 0, count - 1);

    // Mouse wheel / right-stick scroll events drive the popup list.
    const float wheel = ImGui::GetIO().MouseWheel;
    if (wheel != 0.f && maxScroll > 0) {
        const int dir = wheel > 0.f ? -1 : 1;
        const int mag = std::max(1, int(std::fabs(wheel) * 2.f));
        g_ddScroll = std::clamp(g_ddScroll + dir * mag, 0, maxScroll);
    }
    g_ddScroll = std::clamp(g_ddScroll, 0, maxScroll);

    // Popup geometry: open below the trigger if it fits, otherwise above it,
    // clamped inside the header/canvas bounds. Metrics follow ui_scale so the
    // option rows keep the same text-to-padding ratio from 0.80 to 1.20.
    const float popupW = 320.f, pad = 6.f;
    const float ps = std::clamp(g_uiScale, 0.90f, 1.15f);
    const float headerH = 32.f * ps;
    const float itemH = 36.f * ps, itemStride = 40.f * ps;
    const float footerRowH = 36.f * ps;
    const float listH = visible * itemStride + 4.f;
    const float footerH = maxScroll > 0 ? 4.f + footerRowH : 0.f;
    const float popupH = pad + headerH + 4.f + listH + footerH + pad;
    const float px = std::clamp(g_ddAnchorX + g_ddAnchorW - popupW, 12.f, kCanvasW - 12.f - popupW);
    // Keep the popup on the canvas panel (10px inset), not just the window edge.
    const float topLimit = 32.f, botLimit = kCanvasH - 32.f;
    const float belowY = g_ddAnchorY + g_ddAnchorH + 6.f;
    const float aboveY = g_ddAnchorY - 6.f - popupH;
    float py = belowY;
    if (belowY + popupH > botLimit) {
        if (aboveY >= topLimit) py = aboveY;
        else py = std::clamp(aboveY, topLimit, std::max(topLimit, botLimit - popupH));
    }
    py = std::clamp(py, topLimit, std::max(topLimit, botLimit - popupH));

    const float listTop = py + pad + headerH + 4.f;
    const float listLeft = px + pad;
    const float listRight = px + popupW - pad;
    const float optX = listLeft + 2.f;
    const float sbW = 14.f;
    const float optW = popupW - pad * 2.f - 4.f - (maxScroll > 0 ? sbW : 0.f);

    ImGui::PushID("##dd_popup");
    ImGui::PushID(g_ddVi);

    // Panel, header, list well
    const float openAnim = g_motion ? std::clamp(ease_out_cubic(float((g_time - g_ddOpenAt) / 0.12)), 0.f, 1.f) : 1.f;
    const float visH = popupH * openAnim;
    dl->AddRectFilled(ImVec2(px + 2.f, py + 5.f), ImVec2(px + popupW + 2.f, py + visH + 5.f), IM_COL32(0, 0, 0, 120), 14.f);
    dl->AddRectFilled(ImVec2(px, py), ImVec2(px + popupW, py + visH),
                      col(with_alpha(mix(T.a, ImVec4(0.050f, 0.028f, 0.030f, 1.f), .22f), 0.985f)), 14.f);
    dl->AddRect(ImVec2(px, py), ImVec2(px + popupW, py + visH), col_a(T.b, .65f), 14.f, 0, 1.4f);
    dl->AddRectFilled(ImVec2(px + 8.f, py + 7.f), ImVec2(px + popupW - 8.f, py + 9.f), col_a(T.a, .42f), 1.f);
    const std::string title = fit_text(g_small, m.name, popupW - 104.f);
    text(dl, g_small, ImVec2(px + 14.f, py + pad + 2.f), col(with_alpha(T.b, .96f)), title);
    char cntText[32];
    std::snprintf(cntText, sizeof(cntText), "%d / %d", selected0 + 1, count);
    text_right(dl, g_small, px + popupW - 14.f, py + pad + 2.f, col(with_alpha(textDim, .92f)), cntText);
    dl->AddLine(ImVec2(px + 10.f, py + pad + headerH), ImVec2(px + popupW - 10.f, py + pad + headerH), col_a(T.a, .30f), 1.f);
    dl->AddRectFilled(ImVec2(listLeft - 2.f, listTop), ImVec2(listRight + 2.f, listTop + listH),
                      col_a(with_alpha(mix(T.a, ImVec4(0.040f, 0.022f, 0.024f, 1.f), .18f), 1.f), .60f), 10.f);

    // Scrollbar (draggable thumb; also works with mouse wheel / right stick).
    if (maxScroll > 0) {
        bool sbHovered = false, sbActive = false;
        ImGui::PushID(1900);
        ImGui::SetCursorPos(ImVec2(px + popupW - pad - 16.f, listTop));
        ImGui::InvisibleButton("##dd_sb", ImVec2(20.f, listH));
        sbHovered = ImGui::IsItemHovered();
        sbActive = ImGui::IsItemActive();
        ImGui::PopID();
        if (sbActive) {
            const float trackPad = 8.f;
            const float usable = std::max(1.f, listH - trackPad * 2.f - 24.f);
            const float frac = std::clamp((ImGui::GetIO().MousePos.y - (listTop + trackPad) - 12.f) / usable, 0.f, 1.f);
            g_ddScroll = std::clamp(int(std::lround(frac * maxScroll)), 0, maxScroll);
        }
        const float sbX = px + popupW - pad - 11.f;
        dl->AddRectFilled(ImVec2(sbX, listTop + 4.f), ImVec2(sbX + 6.f, listTop + listH - 4.f), col_a(mix(T.a, ImVec4(0.5f, 0.44f, 0.44f, 1.f), .8f), .12f), 3.f);
        const float trackH = listH - 8.f;
        const float thumbH = std::max(24.f, trackH * float(visible) / float(count));
        const float thumbY = listTop + 4.f + (trackH - thumbH) * float(g_ddScroll) / float(maxScroll);
        dl->AddRectFilled(ImVec2(sbX, thumbY), ImVec2(sbX + 6.f, thumbY + thumbH),
                          col(with_alpha(T.b, sbHovered || sbActive ? .98f : .78f)), 3.f);
    }

    // Pager footer for lists longer than one page.
    if (maxScroll > 0) {
        const float fy = py + pad + headerH + 4.f + listH + 4.f;
        const float btnW = 42.f * ps, btnH = footerRowH - 2.f;
        const ImVec4 btnFill(0.10f, 0.05f, 0.055f, 0.92f);
        const ImVec4 btnHover = with_alpha(mix(T.a, ImVec4(0.24f, 0.09f, 0.10f, 1.f), 0.45f), .96f);
        if (button(dl, "dd_prev", px + pad + 2.f, fy, btnW, btnH, "<", btnFill, btnHover, with_alpha(T.a, .6f), textMain, g_ddScroll > 0, 8.f)) {
            g_ddScroll = std::max(0, g_ddScroll - visible);
        }
        if (button(dl, "dd_next", px + popupW - pad - 2.f - btnW, fy, btnW, btnH, ">", btnFill, btnHover, with_alpha(T.a, .6f), textMain, g_ddScroll < maxScroll, 8.f)) {
            g_ddScroll = std::min(maxScroll, g_ddScroll + visible);
        }
        char range[48];
        std::snprintf(range, sizeof(range), "%d-%d / %d", g_ddScroll + 1, std::min(g_ddScroll + visible, count), count);
        text_center(dl, g_small, px + popupW * 0.5f, fy + (btnH - g_small->FontSize) * 0.5f, col(textDim), range);
    }
    g_ddScroll = std::clamp(g_ddScroll, 0, maxScroll);

    // Options
    int chosen = -1;
    dl->PushClipRect(ImVec2(listLeft, listTop), ImVec2(listRight, listTop + listH), true);
    for (int r = 0; r < visible; ++r) {
        const int oi = g_ddScroll + r;
        if (oi >= count) break;
        const float ix = optX;
        const float iy = listTop + 2.f + r * itemStride;
        ImGui::PushID(1000 + r);
        ImGui::SetCursorPos(ImVec2(ix, iy));
        const bool pressed = ImGui::InvisibleButton("##dd_opt", ImVec2(optW, itemH));
        const bool hov = ImGui::IsItemHovered();
        ImGui::PopID();
        const bool sel = oi == selected0;
        ImVec4 fill = sel ? with_alpha(T.a, .46f) : ImVec4(0.10f, 0.055f, 0.060f, .72f);
        if (hov) fill = sel ? with_alpha(mix(T.a, T.b, .35f), .68f) : with_alpha(T.a, .26f);
        dl->AddRectFilled(ImVec2(ix, iy), ImVec2(ix + optW, iy + itemH), col(fill), 8.f);
        if (sel || hov) dl->AddRect(ImVec2(ix, iy), ImVec2(ix + optW, iy + itemH), col_a(sel ? T.b : T.a, sel ? .95f : .62f), 8.f, 0, sel ? 1.5f : 1.1f);
        const float dotX = ix + 14.f, dotCy = iy + itemH * 0.5f;
        if (sel) {
            dl->AddCircleFilled(ImVec2(dotX, dotCy), 5.f, col(with_alpha(T.b, .98f)), 16);
            dl->AddCircleFilled(ImVec2(dotX, dotCy), 2.2f, col(ImVec4(0.060f, 0.020f, 0.022f, 1.f)), 12);
        } else {
            dl->AddCircle(ImVec2(dotX, dotCy), 4.2f, col_a(T.a, hov ? .85f : .38f), 16, 1.4f);
        }
        const std::string label = fit_text(g_body, m.options[oi], optW - 44.f);
        text(dl, g_body, ImVec2(ix + 28.f, iy + (itemH - g_body->FontSize * g_uiScale) * 0.5f - 1.f),
             col(sel || hov ? textMain : mix(textMain, textDim, .22f)), label);
        if (pressed) chosen = oi;
    }
    dl->PopClipRect();

    // Full-canvas outside-click catcher submitted last so it only gets hover
    // where no popup option/pager/scrollbar item already claimed it. A click
    // outside the popup rect closes it without touching the rows underneath
    // (those had all their own items suppressed for this frame).
    ImGui::PushID(2000);
    ImGui::SetCursorPos(ImVec2(0.f, 0.f));
    const bool outsidePressed = ImGui::InvisibleButton("##dd_catcher", ImVec2(kCanvasW, kCanvasH));
    ImGui::PopID();
    if (outsidePressed) {
        const ImVec2 mp = ImGui::GetIO().MousePos;
        const bool inside = mp.x >= px && mp.x <= px + popupW && mp.y >= py && mp.y <= py + popupH;
        if (!inside) close_dropdown();
    }

    ImGui::PopID();
    ImGui::PopID();

    if (chosen >= 0) {
        v.cycle = chosen;
        apply_change(g_ddCat, g_ddMod);
        g_activeCat = g_ddCat;
        g_activeMod = g_ddMod;
        g_pendingRisk.clear();
        close_dropdown();
    }
}

// ---------------------------------------------------------------------------
// Main dashboard
// ---------------------------------------------------------------------------
void draw_home(ImDrawList* dl) {
    const Theme& T = theme();
    const float op = g_settings.opacity;
    const ImVec4 textMain = g_settings.highContrast ? ImVec4(1, 1, 1, 1) : ImVec4(0.97f, 0.95f, 0.95f, 1.f);
    const ImVec4 textDim = g_settings.highContrast ? ImVec4(0.94f, 0.93f, 0.93f, 1.f) : ImVec4(0.72f, 0.69f, 0.70f, 1.f);
    const float x = kMainX, w = kMainW;

    // Hero
    dl->AddRectFilled(ImVec2(x, 130.f), ImVec2(x + w, 226.f), col(with_alpha(mix(T.a, ImVec4(0.040f, 0.020f, 0.022f, 1.f), 0.78f), op * 0.94f)), 18.f);
    dl->AddRect(ImVec2(x, 130.f), ImVec2(x + w, 226.f), col_a(T.a, .45f), 18.f, 0, 1.3f);
    dl->AddRectFilledMultiColor(ImVec2(x + 1.f, 131.f), ImVec2(x + w - 1.f, 180.f),
        col_a(T.a, .10f * g_glowMul), col_a(T.b, .04f * g_glowMul), col_a(T.b, 0.f), col_a(T.a, 0.f));
    const float titleHop = std::clamp(g_uiScale, 0.85f, 1.05f);
    dl->AddText(g_title, g_title->FontSize * titleHop, ImVec2(x + 24.f, 140.f - (titleHop - 1.f) * 8.f),
                col(textMain), "ME (Pavlov)");
    char sub[160];
    std::snprintf(sub, sizeof(sub), "Native Unreal Engine / OpenXR overlay  |  %d mods registered  |  menu starts closed", total_mod_count());
    const float subSz = std::clamp(g_small->FontSize * g_uiScale, 18.f, 22.f);
    dl->AddText(g_small, subSz, ImVec2(x + 26.f, 178.f), col(with_alpha(T.b, .95f)), sub);
    dl->AddText(g_small, std::clamp(17.f * g_uiScale, 15.f, 18.f), ImVec2(x + 26.f, 201.f), col(ImVec4(1.f, 0.55f, 0.30f, .95f)),
                "PRIVATE LOBBIES / OFFLINE TESTING ONLY - injected OpenXR layers can be detected and may result in a Pavlov ban.");

    // Headline quick controls
    dl->AddText(g_small, std::clamp(18.f * g_uiScale, 16.f, 20.f), ImVec2(x + 2.f, 238.f), col(with_alpha(T.b, .95f)), "QUICK CONTROLS");
    text_right(dl, g_small, x + w - 2.f, 240.f, col(with_alpha(textDim, .80f)), "tap a card to toggle");
    const float gap = 14.f, cw = (w - gap * 3.f) * 0.25f, ch = 86.f;
    struct QuickCard { const char* id; const char* label; const char* hint; };
    const QuickCard cards[8] = {
        {"combat_aimbot",     "Aimbot",        "Curve shots to nearest enemy"},
        {"op_rage",           "Rage Mode",     "Tank, refill, max fire, lethal"},
        {"visuals_esp",       "Player ESP",    "See players through walls"},
        {"visuals_espboxes",  "ESP Boxes",     "Box overlay for targets"},
        {"player_godmode",    "God Mode",      "Pin health and invulnerability"},
        {"combat_oneshot",    "One Shot Kill", "Lethal bullet damage"},
        {"weapons_infammo",   "Infinite Ammo", "Refills held gun every frame"},
        {"movement_fly",      "Fly Mode",      "Stick flight, release to hover"},
    };
    for (int i = 0; i < 8; ++i) {
        const float cx = x + (i % 4) * (cw + gap);
        const float cy = 262.f + (i / 4) * (ch + 10.f);
        feature_card(dl, cards[i].id, cards[i].label, cards[i].hint, cx, cy, cw, ch);
    }

    // Quick action buttons
    const float by = 460.f, bh = 52.f;
    const float bw = (w - gap * 3.f) * 0.25f;
    const ImVec4 btnFill(0.085f, 0.050f, 0.054f, .95f), btnHover = with_alpha(mix(T.a, ImVec4(0.22f, 0.08f, 0.09f, 1.f), .55f), .98f);
    if (button(dl, "main_probe", x, by, bw, bh, "Run Engine Probe", btnFill, btnHover, with_alpha(T.a, .65f), textMain, true, 12.f)) {
        // Fire the same action as Engine -> Run Engine Probe.
        for (size_t ci = 0; ci < g_cats->size(); ++ci) {
            if ((*g_cats)[ci].id != "engine") continue;
            for (size_t mi = 0; mi < (*g_cats)[ci].mods.size(); ++mi) {
                if ((*g_cats)[ci].mods[mi].id == "engine_exec_test") fire_action(int(ci), int(mi));
            }
        }
    }
    if (button(dl, "main_reset", x + (bw + gap), by, bw, bh, "Disable All Mods", btnFill, btnHover, with_alpha(T.a, .65f), textMain, true, 12.f)) reset_all(false);
    if (button(dl, "main_panic", x + (bw + gap) * 2.f, by, bw, bh, "Panic & Close", btnFill, with_alpha(ImVec4(0.72f, 0.18f, 0.18f, 1.f), .98f), with_alpha(ImVec4(1.f, 0.42f, 0.24f, 1.f), .85f), textMain, true, 12.f)) reset_all(true);
    if (button(dl, "main_close", x + (bw + gap) * 3.f, by, bw, bh, "Close Menu", btnFill, btnHover, with_alpha(T.a, .65f), textMain, true, 12.f)) g_closeRequest = true;

    // Diagnostics
    char sdkline[256];
    std::snprintf(sdkline, sizeof(sdkline), "SDK  %s", cached_status().c_str());
    const std::string& dbg = cached_debug();
    const std::string& probe = g_probeRan ? g_probeText : cached_probe();
    const float diagSz = std::clamp(18.f * g_uiScale, 16.f, 20.f);
    dl->AddRectFilled(ImVec2(x, 528.f), ImVec2(x + w, 696.f), col(with_alpha(ImVec4(0.032f, 0.016f, 0.018f, 1.f), op * 0.94f)), 16.f);
    dl->AddRect(ImVec2(x, 528.f), ImVec2(x + w, 696.f), col_a(T.a, .30f), 16.f, 0, 1.1f);
    dl->AddText(g_small, diagSz, ImVec2(x + 22.f, 536.f), col(with_alpha(T.b, .95f)), "SESSION DIAGNOSTICS");
    dl->PushClipRect(ImVec2(x + 16.f, 562.f), ImVec2(x + w - 16.f, 688.f), true);
    dl->AddText(g_small, diagSz, ImVec2(x + 22.f, 562.f), col(textDim), sdkline, nullptr, w - 44.f);
    dl->AddText(g_small, diagSz, ImVec2(x + 22.f, 588.f), col(with_alpha(textDim, .92f)), dbg.c_str(), nullptr, w - 44.f);
    dl->AddText(g_small, diagSz, ImVec2(x + 22.f, 646.f), col(with_alpha(textDim, .88f)), probe.c_str(), nullptr, w - 44.f);
    dl->PopClipRect();

    // Controls card
    dl->AddRectFilled(ImVec2(x, 710.f), ImVec2(x + w, 790.f), col(with_alpha(ImVec4(0.032f, 0.016f, 0.018f, 1.f), op * 0.94f)), 16.f);
    dl->AddRect(ImVec2(x, 710.f), ImVec2(x + w, 790.f), col_a(T.a, .28f), 16.f, 0, 1.1f);
    dl->AddText(g_small, diagSz, ImVec2(x + 22.f, 716.f), col(with_alpha(T.b, .95f)), "CONTROLS");
    dl->AddText(g_small, diagSz, ImVec2(x + 22.f, 742.f), col(textDim),
                "Y (left controller) opens or closes the menu. Point with the right controller and pull the trigger to select, toggle or run a mod.");
    dl->AddText(g_small, diagSz, ImVec2(x + 22.f, 764.f), col(with_alpha(textDim, .88f)),
                "Right thumbstick adjusts sliders and scrolls. Grab the bottom-right corner grip to resize the panel.");
}

// ---------------------------------------------------------------------------
// Background
// ---------------------------------------------------------------------------
void draw_ascii_logo(ImDrawList* dl) {
    // Red/black ME monogram ASCII art (interactive). Drawn inside the main panel
    // area as a background layer; cheap line-by-line rendering (no per-char draws).
    static const char* kArt[] = {
        "                        .                       *                        .",
        "                  *              .       .               .        *",
        "                                _______________________",
        "                          .---''  .        *        .  ''---.",
        "                      .-''    .                            .    ''-.",
        "                   .-'    *          .          .          *      '-.",
        "                 .'                        *                        '.",
        "                /       *    ##     ##  #########     *              \\",
        "               |             ###   ###  ##                          .  |",
        "               |        .    ## # # ##  ##       .                    |",
        "              |              ##  #  ##  #####              *           |",
        "              |    *         ##     ##  ##            .                 |",
        "               |             ##     ##  ##                              |",
        "               |        .    ##     ##  #########     .            *   |",
        "                \\       *                        *                   /",
        "                 '.    .          .    *     .          .    .    .'",
        "                   '-.    *    .                    .    *    .-'",
        "                *     ''-.        .          .        .-''      *",
        "                          ''---..____        ____..---''",
        "                            .     ''--------''      .",
        "                  .              *                *              .",
        "             *          .                 .                 .          *",
    };
    const int lines = int(sizeof(kArt) / sizeof(kArt[0]));
    const Theme& T = theme();
    const float op = g_settings.opacity;
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const float t = float(g_time);

    // Layout: center in the main content area.
    const float lineH = 24.f;
    const float blockH = lines * lineH;
    const float areaX = kMainX - 8.f;
    const float areaW = kMainW + 20.f;
    const float areaY = kPanelY + 120.f;
    const float areaH = kPanelY + kPanelH - 140.f - areaY;
    const float startY = areaY + std::max(0.f, (areaH - blockH) * 0.5f);

    // Mouse proximity glow (interactive): closer pointer brightens the logo.
    const float logoCx = areaX + areaW * 0.5f;
    const float logoCy = startY + blockH * 0.5f;
    const float mdx = mouse.x - logoCx;
    const float mdy = mouse.y - logoCy;
    const float mDist = std::sqrt(mdx * mdx + mdy * mdy);
    const float hoverBoost = std::clamp(1.f - mDist / 520.f, 0.f, 1.f);

    // Scanline sweep (moves down over time) when animation is enabled.
    const bool anim = g_settings.animate;
    const float sweep = anim ? (std::fmod(t * 90.f, blockH + 160.f) + startY - 80.f) : -9999.f;

    dl->PushClipRect(ImVec2(areaX, kPanelY + 14.f), ImVec2(kMainRight + 10.f, kPanelY + kPanelH - 14.f), true);
    for (int i = 0; i < lines; ++i) {
        const char* s = kArt[i];
        const float y = startY + i * lineH;
        // Horizontal glitch jitter on occasional beats (subtle, interactive feel).
        float xJitter = 0.f;
        if (anim) {
            const float glitchPhase = std::fmod(t * 0.55f + i * 0.13f, 3.7f);
            if (glitchPhase < 0.06f) xJitter = (std::sinf(t * 40.f + i) > 0.f ? 3.f : -3.f);
            else if (glitchPhase < 0.10f) xJitter = (std::sinf(t * 30.f + i * 2.f) > 0.f ? 1.5f : -1.5f);
        }

        // Per-line pulse + sweep highlight.
        const float pulse = anim ? (0.55f + 0.45f * std::sinf(t * 1.6f + i * 0.28f)) : 0.72f;
        const float sweepDist = std::fabs(y - sweep);
        const float sweepGlow = anim ? std::clamp(1.f - sweepDist / 70.f, 0.f, 1.f) : 0.f;
        const float baseA = 0.10f + pulse * 0.07f + hoverBoost * 0.10f + sweepGlow * 0.18f;

        // Detect "ME" letter rows (contain ##) for stronger red.
        bool isME = false;
        for (const char* p = s; *p; ++p) { if (*p == '#') { isME = true; break; } }
        ImVec4 c = isME ? mix(T.a, ImVec4(1.f, 0.28f, 0.22f, 1.f), 0.35f)
                        : mix(T.a, ImVec4(0.55f, 0.10f, 0.10f, 1.f), 0.45f);
        const float a = std::clamp(baseA * (isME ? 1.55f : 1.0f), 0.04f, 0.42f) * op;

        const float tw = g_small ? g_small->CalcTextSizeA(g_small->FontSize, FLT_MAX, 0.f, s).x : 0.f;
        const float x = areaX + (areaW - tw) * 0.5f + xJitter;
        if (g_small) dl->AddText(g_small, g_small->FontSize, ImVec2(x, y), col_a(c, a), s);

        // Sweep flare: a faint red line accent when the sweep passes.
        if (sweepGlow > 0.05f) {
            const float flareA = sweepGlow * 0.10f * op * (0.6f + hoverBoost * 0.6f);
            dl->AddLine(ImVec2(areaX + 60.f, y + lineH * 0.5f), ImVec2(areaX + areaW - 60.f, y + lineH * 0.5f),
                        col_a(T.b, flareA), 1.f);
        }
    }

    // Orbit ring glow ellipse (subtle, behind the ME) for extra logo feel.
    const float ringCx = logoCx;
    const float ringCy = logoCy + 8.f;
    dl->AddEllipse(ImVec2(ringCx, ringCy), ImVec2(360.f, 120.f), col_a(T.a, 0.10f * op * (0.7f + hoverBoost * 0.5f)), -0.18f, 48, 1.5f);
    dl->AddEllipse(ImVec2(ringCx, ringCy), ImVec2(362.f, 122.f), col_a(T.b, 0.05f * op), -0.18f, 48, 1.0f);
    dl->PopClipRect();
}

void draw_background(ImDrawList* dl) {
    const Theme& T = theme();
    const float op = g_settings.opacity;
    // Dark red-black base.
    const ImVec4 base = ImVec4(0.040f, 0.012f, 0.014f, 1.f);
    const ImVec4 base2 = ImVec4(0.020f, 0.008f, 0.010f, 1.f);
    dl->AddRectFilled(ImVec2(kPanelX + 2.f, kPanelY + 5.f), ImVec2(kPanelX + kPanelW + 2.f, kPanelY + kPanelH + 5.f), col(with_alpha(ImVec4(0.f, 0.f, 0.f, 1.f), .43f)), 24.f);
    dl->AddRectFilled(ImVec2(kPanelX, kPanelY), ImVec2(kPanelX + kPanelW, kPanelY + kPanelH),
                      col(with_alpha(base, op)), 24.f);

    // Subtle red depth bands.
    for (int i = 0; i < 6; ++i) {
        const float yy = kPanelY + 14.f + i * 34.f;
        dl->AddRectFilled(ImVec2(kMainX - 8.f, yy), ImVec2(kMainRight + 4.f, yy + 34.f),
                          col_a(mix(T.a, base2, 0.88f), op * 0.05f), 0.f);
    }
    // Red corner vignette glow.
    dl->AddRectFilledMultiColor(ImVec2(kPanelX, kPanelY), ImVec2(kPanelX + 420.f, kPanelY + 260.f),
        col_a(T.a, 0.10f * op), col_a(base2, 0.0f), col_a(base2, 0.0f), col_a(T.a, 0.03f * op));
    dl->AddRectFilledMultiColor(ImVec2(kPanelX + kPanelW - 420.f, kPanelY + kPanelH - 260.f), ImVec2(kPanelX + kPanelW, kPanelY + kPanelH),
        col_a(base2, 0.0f), col_a(T.a, 0.03f * op), col_a(T.a, 0.10f * op), col_a(base2, 0.0f));

    // Interactive ASCII ME logo background (always visible; motion gated by Animated Background).
    draw_ascii_logo(dl);

    // Foreground star/ember particles (red-tinted). Capped at 28 cheap dots;
    // motion is gated by the Animated Background (ui_animate) master toggle.
    if (g_settings.animate) {
        dl->PushClipRect(ImVec2(kMainX - 10.f, kPanelY + 12.f), ImVec2(kMainRight + 10.f, kPanelY + kPanelH - 12.f), true);
        for (int i = 0; i < 28; ++i) {
            const float sx = kMainX + std::fmod(97.31f * (i * 17 + 3), kMainW - 20.f);
            const float sy = kPanelY + 18.f + std::fmod(53.17f * (i * 29 + 11) + float(g_time) * (3.2f + (i % 5) * 1.2f), kPanelH - 36.f);
            const float tw = 0.28f + 0.32f * std::sin(float(g_time) * (0.8f + (i % 7) * 0.17f) + i * 1.7f);
            const ImVec4 c = (i % 4 == 0) ? T.b : T.a;
            dl->AddCircleFilled(ImVec2(sx, sy), 1.0f + (i % 4) * 0.30f, col_a(c, std::clamp(tw, 0.06f, 0.34f) * op), 8);
        }
        dl->PopClipRect();
    }

    // Main border (red accent).
    dl->AddRect(ImVec2(kPanelX, kPanelY), ImVec2(kPanelX + kPanelW, kPanelY + kPanelH), col_a(T.a, .55f), 24.f, 0, 1.6f);
    dl->AddRect(ImVec2(kPanelX + 1.f, kPanelY + 1.f), ImVec2(kPanelX + kPanelW - 1.f, kPanelY + kPanelH - 1.f), col_a(T.a, .12f), 23.f, 0, 1.0f);
}

// Bottom-right world resize grip. The geometry is fixed in 1600x960 canvas
// space (hitbox kGrabX/kGrabY/kGrabSize, shared with the overlay) so it never
// moves with the row layout; only its glow/readout animates with ui state.
void draw_resize_grip(ImDrawList* dl) {
    const Theme& T = theme();
    const float hv = std::clamp(g_grabHover, 0.f, 1.f);
    const float av = std::clamp(g_grabActive, 0.f, 1.f);
    const float heat = std::max(hv, av);
    const float x = kGrabX, y = kGrabY, s = kGrabSize;
    const ImVec4 glass{0.050f, 0.030f, 0.034f, .78f};
    const ImVec4 fill = mix(glass, with_alpha(T.a, .48f), .62f * hv + .32f * av);
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + s, y + s), col(fill), 12.f);
    dl->AddRect(ImVec2(x, y), ImVec2(x + s, y + s), col_a(heat > .01f ? T.b : T.a, .44f + .50f * heat), 12.f, 0, 1.3f + .5f * av);
    if (g_glowMul > 0.f && av > .01f) {
        dl->AddRectFilled(ImVec2(x + 2.f, y + 2.f), ImVec2(x + s - 2.f, y + s - 2.f),
                          col_a(T.a, .16f * av * glow_amp(1.f)), 10.f);
    }
    // Three diagonal grip strokes in the corner.
    for (int i = 0; i < 3; ++i) {
        const float off = 15.f + i * 9.f;
        dl->AddLine(ImVec2(x + s - off, y + s - 12.f), ImVec2(x + s - 12.f, y + s - off),
                    col(with_alpha(heat > .01f ? T.b : T.a, .58f + .38f * heat)), 2.4f);
    }
    // Width readout only while the grip is hovered or dragged.
    if (heat > .02f) {
        char buf[24];
        std::snprintf(buf, sizeof(buf), "%.2fm", std::clamp(g_settings.panelWidth, kMinPanelWidth, kMaxPanelWidth));
        const float fs = 16.f;
        const float tw = g_small ? g_small->CalcTextSizeA(fs, FLT_MAX, 0.f, buf).x : 36.f;
        const float pw = tw + 18.f, ph = 24.f;
        const float px = x - pw - 6.f, py = y + (s - ph) * 0.5f;
        dl->AddRectFilled(ImVec2(px, py), ImVec2(px + pw, py + ph), col(with_alpha(ImVec4(.050f, .030f, .032f, 1.f), .94f)), 7.f);
        dl->AddRect(ImVec2(px, py), ImVec2(px + pw, py + ph), col_a(T.a, .62f), 7.f, 0, 1.1f);
        if (g_small) dl->AddText(g_small, fs, ImVec2(px + 9.f, py + (ph - fs) * 0.5f), col(with_alpha(T.b, .98f)), buf);
    }
}

// Transient v0.4 feedback toast (ui_feedback). Drawn near the bottom of the
// main column with ease-in/out and a theme accent; gated by feedbackPulse.
void draw_toast(ImDrawList* dl) {
    if (g_toast.empty() || g_time >= g_toastUntil || !g_settings.feedbackPulse || !g_small) return;
    const float inT = std::clamp(float((g_time - g_toastStart) / 0.14), 0.f, 1.f);
    const float outT = std::clamp(float((g_toastUntil - g_time) / 0.28), 0.f, 1.f);
    const float a = ease_out_cubic(inT) * ease_out_cubic(outT);
    if (a <= 0.002f) return;
    const float fs = std::clamp(18.f * g_uiScale, 16.f, 21.f);
    const float tw = g_small->CalcTextSizeA(fs, FLT_MAX, 0.f, g_toast.c_str()).x;
    const float w = std::min(kMainW - 40.f, tw + 64.f);
    const float h = std::max(38.f, fs + 16.f);
    const float x = kMainX + (kMainW - w) * 0.5f;
    const float y = 888.f - h * 0.5f + (1.f - ease_out_cubic(inT)) * 8.f;
    dl->AddRectFilled(ImVec2(x + 2.f, y + 4.f), ImVec2(x + w + 2.f, y + h + 4.f), col(with_alpha(ImVec4(0.f, 0.f, 0.f, 1.f), .50f * a)), h * 0.5f);
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h),
                      col(with_alpha(mix(ImVec4(.070f, .040f, .045f, 1.f), g_toastAccent, .18f), .96f * a)), h * 0.5f);
    dl->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), col_a(g_toastAccent, .86f * a), h * 0.5f, 0, 1.4f);
    dl->AddCircleFilled(ImVec2(x + 18.f, y + h * 0.5f), 3.6f, col(with_alpha(g_toastAccent, a)), 12);
    dl->AddText(g_small, fs, ImVec2(x + 30.f, y + (h - fs) * 0.5f),
                col(with_alpha(ImVec4(.97f, .95f, .95f, 1.f), a)), g_toast.c_str());
}

}  // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
void init() {
    if (g_inited) return;
    g_inited = true;
    g_cats = &categories();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.BackendPlatformName = "pavlov_openxr_controller";
    io.BackendRendererName = "me_pavlov_openxr";
    io.DisplaySize = ImVec2(kCanvasW, kCanvasH);
    io.DisplayFramebufferScale = ImVec2(1.f, 1.f);

    FILE* check = std::fopen("/system/fonts/Roboto-Regular.ttf", "rb");
    if (check) {
        std::fclose(check);
        g_body = io.Fonts->AddFontFromFileTTF("/system/fonts/Roboto-Regular.ttf", 26.f);
        g_small = io.Fonts->AddFontFromFileTTF("/system/fonts/Roboto-Regular.ttf", 21.f);
        g_header = io.Fonts->AddFontFromFileTTF("/system/fonts/Roboto-Regular.ttf", 34.f);
        g_title = io.Fonts->AddFontFromFileTTF("/system/fonts/Roboto-Regular.ttf", 46.f);
    }
    if (!g_body || !g_small || !g_header || !g_title) {
        ImFontConfig cfg;
        cfg.SizePixels = 26.f;
        g_body = io.Fonts->AddFontDefault(&cfg);
        g_small = g_header = g_title = g_body;
    }
    io.Fonts->TexDesiredWidth = 2048;

    ImGui::StyleColorsDark();
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowPadding = ImVec2(0, 0);
    st.WindowBorderSize = 0.f;
    st.WindowRounding = 0.f;

    rebuild_index(true);
    sync_settings();
    g_category = 0;
    g_activeCat = -1;
    g_activeMod = -1;
    g_closeRequest = false;
    g_pendingRisk.clear();
    g_probeText.clear();
    g_probeRan = false;
    close_dropdown();
    notify_all_to_sdk();
    (void) g_settingsCat;
}

void shutdown() {
    g_title = g_header = g_body = g_small = nullptr;
    g_inited = false;
    g_cats = nullptr;
    g_offsets.clear();
    g_pages.clear();
    g_modIndex.clear();
    g_category = 0;
    g_activeCat = -1;
    g_activeMod = -1;
    g_closeRequest = false;
    g_pendingRisk.clear();
    g_probeText.clear();
    g_probeRan = false;
    close_dropdown();
}

const Settings& settings() { return g_settings; }

bool take_close_request() {
    const bool r = g_closeRequest;
    g_closeRequest = false;
    return r;
}

float panel_width() { return std::clamp(g_settings.panelWidth, kMinPanelWidth, kMaxPanelWidth); }

void set_panel_width(float w) {
    w = std::clamp(w, kMinPanelWidth, kMaxPanelWidth);
    if (std::fabs(w - g_settings.panelWidth) < 1e-5f) return;
    g_settings.panelWidth = w;
    // Mirror into the ui_width registry row without firing per-frame SDK/log
    // work during a drag; sync_settings() picks it up when the drag settles.
    if (auto* v = value_by_id("ui_width")) v->value = w;
}

bool resize_handle_rect(float* x, float* y, float* w, float* h) {
    if (x) *x = kGrabX;
    if (y) *y = kGrabY;
    if (w) *w = kGrabSize;
    if (h) *h = kGrabSize;
    return true;
}

bool resize_dragging() { return g_grabDrag; }
void set_resize_dragging(bool active) {
    if (g_grabDrag && !active) g_grabFlashUntil = g_time + 0.25;
    g_grabDrag = active;
}

void on_visibility_changed(bool visible) {
    if (visible) {
        g_revealStart = g_time;
        g_fade = 0.f;
        g_catFade = 1.f;
        g_catFadeId = -1;
        g_statusCacheTime = -10.0;
        g_probeCacheTime = -10.0;
        g_debugCacheTime = -10.0;
    } else {
        // Close: no fade-out frame is rendered; reset immediately so the next
        // open never inherits a half-faded alpha or a stale drag latch.
        g_revealStart = -10.0;
        g_fade = 1.f;
        g_grabDrag = false;
        g_grabFlashUntil = -10.0;
        g_grabHover = g_grabActive = 0.f;
        close_dropdown();
    }
}

void draw() {
    if (!g_body || !g_small || !g_header || !g_title) return;
    auto& io = ImGui::GetIO();
    g_time += double(std::clamp(io.DeltaTime, 0.001f, 0.1f));
    ensure_ready();
    g_uiScale = std::clamp(g_settings.uiScale, 0.80f, 1.20f);
    g_glowMul = std::clamp(g_settings.glow, 0.f, 1.5f);
    g_motion = g_settings.animate;
    // Panel reveal: short eased alpha ramp on open. Hitboxes never move; only
    // visual opacity changes, so pointer targeting stays exact from frame one.
    {
        const float rt = std::clamp(float((g_time - g_revealStart) / kRevealSec), 0.f, 1.f);
        g_fade = g_motion ? ease_out_cubic(rt) : 1.f;
        if (rt >= 1.f) g_revealStart = -10.0;
    }
    g_pressAnim = approach(g_pressAnim, 0.f, 7.f);
    g_catFade = approach(g_catFade, 1.f, 14.f);
    const bool grabLit = g_grabDrag || g_time < g_grabFlashUntil;
    g_grabActive = approach(g_grabActive, grabLit ? 1.f : 0.f, 18.f);
    const bool grabHovNow = grabLit || (io.MousePos.x >= kGrabX && io.MousePos.x <= kGrabX + kGrabSize &&
                                        io.MousePos.y >= kGrabY && io.MousePos.y <= kGrabY + kGrabSize);
    g_grabHover = approach(g_grabHover, grabHovNow ? 1.f : 0.f, 16.f);

    ImGui::NewFrame();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
    ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(kCanvasW, kCanvasH), ImGuiCond_Always);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoDecoration |
                                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                                   ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav;
    ImGui::Begin("##ii_pavlov_root", nullptr, flags);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    draw_background(dl);
    const float fullFade = g_fade;
    if (!g_cats->empty()) {
        draw_sidebar(dl);
        // Category switch eases the main column back in; hitboxes stay put.
        g_fade = fullFade * std::clamp(g_catFade, 0.f, 1.f);
        draw_header(dl);
        HoveredMod hovered;
        if (g_category == 0) {
            close_dropdown();
            draw_home(dl);
        } else {
            draw_mod_list(dl, hovered);
        }
        draw_footer(dl, hovered);
        g_fade = fullFade;
        if (g_ddVi >= 0 && g_category != 0) draw_dropdown_popup(dl);
    }
    draw_resize_grip(dl);
    draw_toast(dl);

    // Pointer cursor is drawn in the foreground draw list after all panels.
    const Theme& T = theme();
    if (g_settings.cursor && io.MousePos.x > -1000.f && io.MousePos.x < kCanvasW && io.MousePos.y > -1000.f && io.MousePos.y < kCanvasH) {
        ImDrawList* fg = ImGui::GetForegroundDrawList();
        const bool down = io.MouseDown[0];
        const float cs = std::clamp(g_uiScale, 0.85f, 1.15f);
        const float pr = g_grabDrag ? 1.35f : 1.f;
        fg->AddCircleFilled(io.MousePos, (down ? 5.5f : 4.0f) * cs * pr, col(ImVec4(1.f, 1.f, 1.f, .96f)), 20);
        fg->AddCircle(io.MousePos, (down ? 12.f : 10.f) * cs * pr, col_a(T.b, g_grabDrag ? 1.f : .95f), 24, 2.2f);
        fg->AddCircle(io.MousePos, (down ? 18.f : 15.f) * cs * pr, col_a(T.a, g_grabDrag ? .80f : .40f), 24, 1.2f);
    }

    ImGui::End();
    ImGui::PopStyleVar(3);
    ImGui::Render();
}

}  // namespace pvui

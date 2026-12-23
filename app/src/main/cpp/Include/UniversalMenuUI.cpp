#include "UniversalMenu.hpp"
#include "Soundboard.hpp"
#include <cstdio>

namespace UM {

static bool SameColor(const Color& a, const Color& b) {
    return std::fabs(a.r - b.r) < 0.0015f && std::fabs(a.g - b.g) < 0.0015f &&
           std::fabs(a.b - b.b) < 0.0015f && std::fabs(a.a - b.a) < 0.0015f;
}

static inline float ColLuma(const Color& c) {
    return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b;
}

static const Color kColPanel{0.020f, 0.028f, 0.056f, 0.985f};
static const Color kColSidebar{0.032f, 0.044f, 0.082f, 0.985f};
static const Color kColBtn{0.075f, 0.100f, 0.175f, 0.99f};
static const Color kColBtnHover{0.20f, 0.30f, 0.54f, 1.f};
static const Color kColCatSel{0.16f, 0.36f, 0.68f, 1.f};
static const Color kColOn{0.045f, 0.30f, 0.22f, 0.99f};
static const Color kColOnHover{0.075f, 0.48f, 0.35f, 1.f};
static const Color kColCycle{0.14f, 0.20f, 0.48f, 0.99f};
static const Color kColCycleHover{0.24f, 0.34f, 0.72f, 1.f};
static const Color kColDanger{0.42f, 0.075f, 0.10f, 0.99f};
static const Color kColDangerHover{0.70f, 0.14f, 0.19f, 1.f};
static const Color kColText{0.97f, 0.985f, 1.0f, 1.f};
static const Color kColTextDim{0.78f, 0.84f, 0.95f, 1.f};

struct ThemeDef { const char* name; Color a; Color b; Color on; };
static const ThemeDef kThemes[] = {
        {"Galaxy", {0.36f, 0.50f, 1.00f, 1.f}, {1.00f, 0.36f, 0.86f, 1.f}, {0.08f, 0.14f, 0.46f, 0.97f}},
        {"Neon",   {0.08f, 0.86f, 0.96f, 1.f}, {0.86f, 0.20f, 0.96f, 1.f}, {0.085f, 0.40f, 0.28f, 0.97f}},
        {"Cyber",  {0.20f, 0.42f, 1.00f, 1.f}, {0.62f, 0.24f, 1.00f, 1.f}, {0.10f, 0.30f, 0.62f, 0.97f}},
        {"Sunset", {1.00f, 0.46f, 0.18f, 1.f}, {1.00f, 0.20f, 0.52f, 1.f}, {0.52f, 0.24f, 0.10f, 0.97f}},
        {"Toxic",  {0.36f, 0.96f, 0.18f, 1.f}, {0.80f, 1.00f, 0.16f, 1.f}, {0.12f, 0.42f, 0.14f, 0.97f}},
        {"Ice",    {0.48f, 0.80f, 1.00f, 1.f}, {0.82f, 0.94f, 1.00f, 1.f}, {0.10f, 0.34f, 0.48f, 0.97f}},
        {"Blood",  {0.96f, 0.12f, 0.12f, 1.f}, {1.00f, 0.42f, 0.16f, 1.f}, {0.46f, 0.09f, 0.10f, 0.97f}},
        {"Gold",   {1.00f, 0.78f, 0.20f, 1.f}, {1.00f, 0.94f, 0.58f, 1.f}, {0.42f, 0.30f, 0.08f, 0.97f}},
        {"Mono",   {0.80f, 0.84f, 0.92f, 1.f}, {0.96f, 0.98f, 1.00f, 1.f}, {0.20f, 0.24f, 0.30f, 0.97f}},
        {"Emerald",{0.16f, 0.90f, 0.55f, 1.f}, {0.55f, 1.00f, 0.30f, 1.f}, {0.08f, 0.42f, 0.24f, 0.97f}},
        {"Vaporwave",{0.98f, 0.34f, 0.78f, 1.f}, {0.38f, 0.68f, 1.00f, 1.f}, {0.38f, 0.14f, 0.48f, 0.97f}},
        {"Lava",   {1.00f, 0.36f, 0.10f, 1.f}, {1.00f, 0.68f, 0.16f, 1.f}, {0.50f, 0.16f, 0.06f, 0.97f}},
        {"Frost",  {0.66f, 0.88f, 1.00f, 1.f}, {0.76f, 0.96f, 0.92f, 1.f}, {0.18f, 0.38f, 0.52f, 0.97f}},
        {"Royal",  {0.50f, 0.36f, 1.00f, 1.f}, {0.92f, 0.70f, 1.00f, 1.f}, {0.20f, 0.12f, 0.52f, 0.97f}},
        {"Mint",   {0.34f, 0.96f, 0.78f, 1.f}, {0.78f, 1.00f, 0.88f, 1.f}, {0.08f, 0.40f, 0.32f, 0.97f}},
        {"Candy",  {1.00f, 0.42f, 0.62f, 1.f}, {1.00f, 0.82f, 0.90f, 1.f}, {0.48f, 0.14f, 0.28f, 0.97f}},
        {"Matrix", {0.22f, 0.98f, 0.32f, 1.f}, {0.72f, 1.00f, 0.28f, 1.f}, {0.06f, 0.36f, 0.12f, 0.97f}},
        {"Ocean",  {0.14f, 0.62f, 0.96f, 1.f}, {0.25f, 0.92f, 0.88f, 1.f}, {0.05f, 0.24f, 0.46f, 0.97f}},
        {"Amber",  {1.00f, 0.62f, 0.10f, 1.f}, {1.00f, 0.88f, 0.42f, 1.f}, {0.46f, 0.24f, 0.04f, 0.97f}},
        {"Sakura", {1.00f, 0.62f, 0.78f, 1.f}, {1.00f, 0.86f, 0.92f, 1.f}, {0.46f, 0.20f, 0.30f, 0.97f}},
        {"Void",   {0.52f, 0.42f, 0.96f, 1.f}, {0.14f, 0.70f, 0.94f, 1.f}, {0.12f, 0.08f, 0.34f, 0.97f}},
        {"Aurora", {0.22f, 0.96f, 0.62f, 1.f}, {0.30f, 0.52f, 1.00f, 1.f}, {0.06f, 0.34f, 0.30f, 0.97f}},
        {"Midnight",{0.18f, 0.28f, 0.86f, 1.f}, {0.46f, 0.26f, 0.96f, 1.f}, {0.08f, 0.10f, 0.40f, 0.97f}},
        {"Solar",  {1.00f, 0.74f, 0.10f, 1.f}, {1.00f, 0.36f, 0.10f, 1.f}, {0.48f, 0.26f, 0.04f, 0.97f}},
        {"Crimson",{0.94f, 0.10f, 0.26f, 1.f}, {1.00f, 0.34f, 0.48f, 1.f}, {0.44f, 0.06f, 0.14f, 0.97f}},
        {"Forest", {0.18f, 0.70f, 0.32f, 1.f}, {0.62f, 0.90f, 0.24f, 1.f}, {0.08f, 0.34f, 0.16f, 0.97f}},
        {"Neon Pink",{1.00f, 0.20f, 0.72f, 1.f}, {0.50f, 0.24f, 1.00f, 1.f}, {0.46f, 0.06f, 0.38f, 0.97f}},
        {"Platinum",{0.72f, 0.80f, 0.94f, 1.f}, {0.96f, 0.98f, 1.00f, 1.f}, {0.22f, 0.28f, 0.40f, 0.97f}},
        {"Cosmic", {0.72f, 0.30f, 1.00f, 1.f}, {0.20f, 0.86f, 1.00f, 1.f}, {0.22f, 0.08f, 0.46f, 0.97f}},
        {"Rainbow",{1.00f, 0.30f, 0.30f, 1.f}, {0.30f, 0.80f, 1.00f, 1.f}, {0.32f, 0.14f, 0.42f, 0.97f}},
        {"Cobalt", {0.10f, 0.42f, 0.98f, 1.f}, {0.20f, 0.80f, 1.00f, 1.f}, {0.05f, 0.20f, 0.48f, 0.97f}},
        {"Magma",  {1.00f, 0.24f, 0.06f, 1.f}, {0.98f, 0.62f, 0.10f, 1.f}, {0.44f, 0.08f, 0.04f, 0.97f}},
        {"Jade",   {0.10f, 0.82f, 0.52f, 1.f}, {0.52f, 1.00f, 0.76f, 1.f}, {0.04f, 0.34f, 0.22f, 0.97f}},
        {"Rose Gold",{1.00f, 0.56f, 0.62f, 1.f}, {1.00f, 0.80f, 0.56f, 1.f}, {0.46f, 0.18f, 0.24f, 0.97f}},
        {"Abyss",  {0.06f, 0.28f, 0.52f, 1.f}, {0.10f, 0.62f, 0.82f, 1.f}, {0.03f, 0.12f, 0.28f, 0.97f}},
        {"Citrus", {1.00f, 0.84f, 0.12f, 1.f}, {0.60f, 1.00f, 0.18f, 1.f}, {0.36f, 0.30f, 0.04f, 0.97f}},
        {"Lavender",{0.62f, 0.52f, 1.00f, 1.f}, {1.00f, 0.72f, 1.00f, 1.f}, {0.24f, 0.16f, 0.48f, 0.97f}},
        {"Titanium",{0.56f, 0.62f, 0.72f, 1.f}, {0.86f, 0.90f, 0.96f, 1.f}, {0.18f, 0.22f, 0.30f, 0.97f}},
        {"Firefly",{1.00f, 0.88f, 0.30f, 1.f}, {0.34f, 1.00f, 0.60f, 1.f}, {0.26f, 0.24f, 0.06f, 0.97f}},
        {"Glacier",{0.36f, 0.72f, 0.98f, 1.f}, {0.72f, 0.98f, 1.00f, 1.f}, {0.08f, 0.26f, 0.44f, 0.97f}},
        {"Royal Blood",{0.66f, 0.06f, 0.28f, 1.f}, {0.98f, 0.26f, 0.40f, 1.f}, {0.30f, 0.03f, 0.12f, 0.97f}},
        {"Hologram",{0.20f, 1.00f, 0.86f, 1.f}, {0.86f, 0.32f, 1.00f, 1.f}, {0.06f, 0.32f, 0.36f, 0.97f}},
};

static const char* kStyleNames[UI_STYLE_COUNT] = {
        "Galaxy", "Classic", "Rounded", "Glass", "Minimal", "Bold", "Neon Pulse", "Compact",
        "Aurora", "Terminal", "Luxe"
};

// Style indices: 0 Galaxy, 1 Classic, 2 Rounded, 3 Glass, 4 Minimal, 5 Bold, 6 Neon Pulse, 7 Compact,
// 8 Aurora, 9 Terminal, 10 Luxe.
static bool IsGalaxyStyle(int st) { return st == 0; }
// v4.9 readability pass: every style uses a tall, consistent row so mod names
// and value pills stay legible and easy to tap in the 50%-scale handheld panel.
static float StyleItemH(int st) {
    if (st == 7) return 50.f; // Compact
    if (st == 9) return 52.f; // Terminal
    return 54.f;
}
static float StyleCatH(int st) {
    (void) st;
    return 42.f;
}
static float StyleItemAccentW(int st) {
    if (st == 8) return 9.f;
    if (st == 9) return 4.f;
    if (st == 10) return 10.f;
    return st == 4 ? 3.f : (st == 5 ? 10.f : (st == 7 ? 5.f : (st == 6 ? 7.f : (st == 0 ? 10.f : 6.f))));
}
static float StyleCatAccentW(int st) {
    if (st == 8) return 6.f;
    if (st == 9) return 3.f;
    if (st == 10) return 8.f;
    return st == 4 ? 3.f : (st == 5 ? 8.f : (st == 7 ? 4.f : (st == 0 ? 8.f : 5.f)));
}
static bool StyleUsesRounded(int st) {
    return st == 0 || st == 2 || st == 3 || st == 6 || st == 7 || st == 8 || st == 10;
}

static void SetImageSliced(Menu::UiImage& im, void* sprite, float ppuMultiplier) {
    if (!im.img) return;
    bool sliced = sprite && Img_set_sprite.valid() && Img_set_type.valid();
    if (Img_set_sprite.valid()) CallI<void>(Img_set_sprite, im.img, sliced ? sprite : nullptr);
    if (Img_set_type.valid()) CallI<void>(Img_set_type, im.img, sliced ? 1 : 0);
    if (sliced && ppuMultiplier > 0.f && Img_set_pixelsPerUnitMultiplier.valid())
        CallI<void>(Img_set_pixelsPerUnitMultiplier, im.img, ppuMultiplier);
}

static float SliderFrac(const Mod& m) {
    if (m.type != ModType::Slider) return 0.f;
    float span = m.sliderMax - m.sliderMin;
    if (span <= 1e-6f) return 0.f;
    float t = (m.sliderVal - m.sliderMin) / span;
    return std::max(0.f, std::min(1.f, t));
}

static std::string SliderValueText(const Mod& m) {
    char buf[48];
    snprintf(buf, sizeof(buf), "%.*f", m.sliderDecimals < 0 ? 0 : (m.sliderDecimals > 3 ? 3 : m.sliderDecimals),
             m.sliderVal);
    std::string s(buf);
    if (m.sliderDecimals > 0 && s.find('.') != std::string::npos) {
        while (!s.empty() && s.back() == '0') s.pop_back();
        if (!s.empty() && s.back() == '.') s.pop_back();
    }
    return s + m.sliderUnit;
}

// ---- v4.9 layout metrics (large, high-contrast touch targets) ------------
static constexpr float kRowLeftInset = 40.f;   // row x0 -> slider track start
static constexpr float kRowRightInset = 26.f;  // legacy inset (unused by new slider)
static constexpr float kSidebarCx = -438.f;
static constexpr float kSidebarW = 280.f;
static constexpr float kSidebarRowX0 = -564.f, kSidebarRowX1 = -312.f;
static constexpr float kCatTopCy = 314.f, kCatStride = 46.f;
static constexpr float kCatRowHalfH = 22.f;
static constexpr float kItemTopCy = 248.f, kItemStride = 58.f;
static constexpr float kItemHitHalfH = 28.f;
static constexpr float kScrollTopY = 270.f, kScrollBotY = -182.f;
static constexpr float kGrpTopY = 300.f, kGrpH = 40.f, kGrpX0 = -284.f, kGrpX1 = 560.f;
static constexpr float kGrpAccentH = 5.f;
static inline float GrpAccentCy(const Rect& gr) { return gr.y0 + 1.f + kGrpAccentH * 0.5f; }
static inline float GrpTextCy(const Rect& gr) { return gr.cy() + 2.f; }
static constexpr float kRowContentCx = 138.f; // (x0 + x1) / 2 of every mod row
static constexpr float kValPillW = 180.f;
static constexpr float kValPillH = 32.f;
static constexpr float kValPillRight = 12.f;
static constexpr float kRowLabelX0 = -246.f;  // just right of the accent bar
static constexpr float kRowLabelX1 = 354.f;   // 14px clear of the value pill
static constexpr float kRowLabelCx = (kRowLabelX0 + kRowLabelX1) * 0.5f;
static constexpr float kRowLabelW = kRowLabelX1 - kRowLabelX0;
static constexpr float kRowLabelOffX = kRowLabelCx - kRowContentCx;
static inline float RowValCx(const Rect& r) { return r.x1 - kValPillRight - kValPillW * 0.5f; }
// The pointer dot floats slightly in front of the panel plane (local -z is toward
// the viewer). Ray hits are resolved on that same plane so the visible dot lies
// exactly on the hand ray and hover testing matches the dot, not a shifted hit.
static constexpr float kPointerPlaneZ = -14.f;

static inline float RowSliderLeft(const Rect& r) { return r.x0 + kRowLeftInset; }
// v4.9: the slider rail ends before the value pill instead of running hidden
// underneath it, so the thumb stays visible at every value.
static inline float RowSliderRight(const Rect& r) {
    return r.x1 - kValPillRight - kValPillW - 20.f;
}

Rect Menu::CatRect(int i) const {
    float cy = kCatTopCy - (float) i * kCatStride;
    return Rect{kSidebarRowX0, cy - kCatRowHalfH, kSidebarRowX1, cy + kCatRowHalfH};
}
Rect Menu::ItemRect(int i) const {
    float cy = kItemTopCy - (float) i * kItemStride;
    return Rect{-284.f, cy - kItemHitHalfH, 560.f, cy + kItemHitHalfH};
}
Rect Menu::GroupTabRect(int g, int count) const {
    if (count < 1) count = 1;
    float total = kGrpX1 - kGrpX0;
    float gap = 8.f;
    float w = (total - gap * (float) (count - 1)) / (float) count;
    float x0 = kGrpX0 + (float) g * (w + gap);
    return Rect{x0, kGrpTopY - kGrpH * 0.5f, x0 + w, kGrpTopY + kGrpH * 0.5f};
}
// v4.3.2: cached per-category group / visible-mod lists. The old versions rebuilt
// std::vector<std::string>/std::vector<int> on every call, and the UI called them
// dozens of times per frame (heap churn + lag when opening the menu). Caches are
// keyed on modCacheEpoch (bumped when mods/groups are rebuilt) and, for the visible
// list, on the effective catGroup selection.
// v5.0: two virtual sub-tabs (Favorites / Recent) are appended after the real
// groups when they have content. AssignGroups caps real groups to MAX_GROUPS-2.
static const std::string kFavGroupName = "Favorites";
static const std::string kRecentGroupName = "Recent";
const std::vector<std::string>& Menu::GroupNames(int cat) const {
    static const std::vector<std::string> kEmpty;
    if (cat < 0 || cat >= (int) cats.size() || cat >= MAX_CATS) return kEmpty;
    static const std::string kGeneral = "General";
    const int cnt = (int) cats[cat].mods.size();
    auto& out = groupCache[cat];
    if (groupCacheEpoch[cat] != modCacheEpoch || groupCacheCnt[cat] != cnt) {
        out.clear();
        bool hasFav = false;
        for (const Mod& m : cats[cat].mods) {
            if (m.favorite) hasFav = true;
            const std::string& g = m.group.empty() ? kGeneral : m.group;
            if (g == kFavGroupName || g == kRecentGroupName) continue;
            if (std::find(out.begin(), out.end(), g) == out.end() && (int) out.size() < MAX_GROUPS - 2)
                out.push_back(g);
        }
        if (hasFav && (int) out.size() < MAX_GROUPS) out.push_back(kFavGroupName);
        if (!recentByCat[cat].empty() && (int) out.size() < MAX_GROUPS) {
            bool anyRecent = false;
            for (const std::string& id : recentByCat[cat]) {
                for (const Mod& m : cats[cat].mods) {
                    if (m.id == id) { anyRecent = true; break; }
                }
                if (anyRecent) break;
            }
            if (anyRecent) out.push_back(kRecentGroupName);
        }
        groupCacheEpoch[cat] = modCacheEpoch;
        groupCacheCnt[cat] = cnt;
    }
    return out;
}
const std::vector<int>& Menu::VisibleMods(int cat) const {
    static const std::vector<int> kEmpty;
    if (cat < 0 || cat >= (int) cats.size() || cat >= MAX_CATS) return kEmpty;
    const std::vector<std::string>& names = GroupNames(cat);
    const int cnt = (int) cats[cat].mods.size();
    int sel = 0;
    if (names.size() > 1) {
        sel = catGroup[cat];
        if (sel < 0) sel = 0;
        if (sel >= (int) names.size()) sel = (int) names.size() - 1;
    }
    auto& out = visCache[cat];
    if (visCacheEpoch[cat] == modCacheEpoch && visCacheCnt[cat] == cnt && visCacheGroup[cat] == sel) return out;
    out.clear();
    if (names.size() <= 1) {
        out.reserve(cats[cat].mods.size());
        for (int i = 0; i < cnt; i++) out.push_back(i);
    } else {
        static const std::string kGeneral = "General";
        const std::string want = names[(size_t) sel];
        if (want == kFavGroupName) {
            for (int i = 0; i < cnt; i++)
                if (cats[cat].mods[(size_t) i].favorite) out.push_back(i);
        } else if (want == kRecentGroupName) {
            for (const std::string& id : recentByCat[cat]) {
                for (int i = 0; i < cnt; i++) {
                    if (cats[cat].mods[(size_t) i].id != id) continue;
                    if (std::find(out.begin(), out.end(), i) == out.end()) out.push_back(i);
                    break;
                }
            }
        } else {
            for (int i = 0; i < cnt; i++) {
                const std::string& g = cats[cat].mods[(size_t) i].group.empty() ? kGeneral : cats[cat].mods[(size_t) i].group;
                if (g == want) out.push_back(i);
            }
        }
    }
    visCacheEpoch[cat] = modCacheEpoch;
    visCacheCnt[cat] = cnt;
    visCacheGroup[cat] = sel;
    return out;
}
int Menu::VisibleModCount(int cat) const {
    if (searchActive) return (int) searchHits.size();
    return (int) VisibleMods(cat).size();
}
Mod* Menu::VisibleModAt(int cat, int visIdx) {
    if (searchActive) {
        if (visIdx < 0 || visIdx >= (int) searchHits.size()) return nullptr;
        const SearchHit& h = searchHits[(size_t) visIdx];
        if (h.cat < 0 || h.cat >= (int) cats.size()) return nullptr;
        if (h.mod < 0 || h.mod >= (int) cats[(size_t) h.cat].mods.size()) return nullptr;
        return &cats[(size_t) h.cat].mods[(size_t) h.mod];
    }
    if (cat < 0 || cat >= (int) cats.size()) return nullptr;
    const auto& vis = VisibleMods(cat);
    if (visIdx < 0 || visIdx >= (int) vis.size()) return nullptr;
    return &cats[cat].mods[(size_t) vis[(size_t) visIdx]];
}
const Mod* Menu::VisibleModAt(int cat, int visIdx) const {
    if (searchActive) {
        if (visIdx < 0 || visIdx >= (int) searchHits.size()) return nullptr;
        const SearchHit& h = searchHits[(size_t) visIdx];
        if (h.cat < 0 || h.cat >= (int) cats.size()) return nullptr;
        if (h.mod < 0 || h.mod >= (int) cats[(size_t) h.cat].mods.size()) return nullptr;
        return &cats[(size_t) h.cat].mods[(size_t) h.mod];
    }
    if (cat < 0 || cat >= (int) cats.size()) return nullptr;
    const auto& vis = VisibleMods(cat);
    if (visIdx < 0 || visIdx >= (int) vis.size()) return nullptr;
    return &cats[cat].mods[(size_t) vis[(size_t) visIdx]];
}

static std::string SearchLower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = (char) (c - 'A' + 'a');
    }
    return s;
}

static std::string SearchTrim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char) s[a] <= ' ') a++;
    while (b > a && (unsigned char) s[b - 1] <= ' ') b--;
    return s.substr(a, b - a);
}

void Menu::RefreshSearchHits() {
    searchHits.clear();
    searchEpoch = modCacheEpoch;
    std::string q = SearchLower(SearchTrim(searchQuery));
    if (q.empty()) return;
    std::vector<std::string> tokens;
    size_t pos = 0;
    while (pos < q.size()) {
        while (pos < q.size() && q[pos] == ' ') pos++;
        size_t start = pos;
        while (pos < q.size() && q[pos] != ' ') pos++;
        if (pos > start) tokens.push_back(q.substr(start, pos - start));
    }
    if (tokens.empty()) return;
    for (int ci = 0; ci < (int) cats.size() && ci < MAX_CATS; ci++) {
        const Category& cat = cats[(size_t) ci];
        for (int mi = 0; mi < (int) cat.mods.size(); mi++) {
            const Mod& m = cat.mods[(size_t) mi];
            std::string hay = SearchLower(cat.name + " " + m.label + " " + m.id + " " + m.desc + " " +
                                          m.group);
            for (const std::string& v : m.values) hay += " " + SearchLower(v);
            bool all = true;
            for (const std::string& t : tokens) {
                if (hay.find(t) == std::string::npos) { all = false; break; }
            }
            if (all) searchHits.push_back(SearchHit{ci, mi});
        }
    }
    Log("search: query=\"%s\" hits=%zu", searchQuery.c_str(), searchHits.size());
}

void Menu::ExitSearch() {
    if (!searchActive && searchQuery.empty()) return;
    searchActive = false;
    searchQuery.clear();
    searchDraft.clear();
    searchHits.clear();
    searchEpoch = -1;
    page = 0;
    hoverSlot = -1;
    dragSliderSlot = -1;
    uiPageSlide = 1.f;
    uiPageDir = -1;
    uiDirtyLayout = true;
    uiDirtyText = true;
    uiFadeT = 1.f;
}

void Menu::OpenSearchKeyboard() {
    if (searchTyping) return;
    if (SB::TtsKeyboardOpen()) SB::CloseTtsKeyboard(false);
    searchTyping = true;
    searchBackup = searchQuery;
    searchDraft = searchQuery;
    hoverSlot = -1;
    dragSliderSlot = -1;
    if (ddOpenSlot >= 0) CloseDropdown(false);
    uiDirtyText = true;
    PlayUiSound(SFX_TAB, 0.85f);
    Notify("Search: type words, then DONE", 2.2f);
}

void Menu::CloseSearchKeyboard(bool commit) {
    if (!searchTyping) return;
    searchTyping = false;
    if (!commit) {
        searchDraft.clear();
        searchBackup.clear();
        uiDirtyText = true;
        Notify("Search canceled", 1.4f);
        return;
    }
    std::string q = SearchLower(SearchTrim(searchDraft));
    searchDraft.clear();
    searchBackup.clear();
    if (q.empty()) {
        ExitSearch();
        Notify("Search cleared", 1.4f);
        return;
    }
    searchQuery = q;
    searchActive = true;
    page = 0;
    hoverSlot = -1;
    dragSliderSlot = -1;
    RefreshSearchHits();
    uiDirtyLayout = true;
    uiDirtyText = true;
    uiPageSlide = 1.f;
    uiPageDir = 1;
    uiFadeT = 1.f;
    PlayUiSound(SFX_ON, 0.85f);
    Notify("Search: " + std::to_string(searchHits.size()) + " mods for \"" + q + "\"", 2.4f);
}

static Rect PrevRect() { return Rect{-284.f, -232.f, -148.f, -190.f}; }
static Rect NextRect() { return Rect{404.f, -232.f, 560.f, -190.f}; }
static Rect CloseRect() { return Rect{494.f, 337.f, 558.f, 377.f}; }
static Rect HomeRect() { return Rect{-564.f, -272.f, -442.f, -234.f}; }
static Rect BackRect() { return Rect{-434.f, -272.f, -312.f, -234.f}; }
static Rect NotifRect() { return Rect{-284.f, 280.f, 560.f, 320.f}; } // matches the sub-tab strip slot
static Rect SearchRect() { return Rect{156.f, 337.f, 328.f, 377.f}; }
static Rect HandheldRect() { return Rect{34.f, 337.f, 146.f, 377.f}; }
static Rect DescRect() { return Rect{-284.f, -346.f, 560.f, -240.f}; }
static Rect ScrollTrackRect() { return Rect{560.f, -184.f, 594.f, 274.f}; }
static Rect SideInfoRect() { return Rect{-564.f, -378.f, -312.f, -282.f}; }

// ---- v4.1.2 dropdown popup geometry (overlays the mod list area) ----
static Rect DdPanelRect() { return Rect{-290.f, -172.f, 564.f, 272.f}; }
static Rect DdOptionRect(int j) {
    float cy = 196.f - (float) j * 46.f; // j = 0..DD_SLOTS-1
    return Rect{-268.f, cy - 20.f, 524.f, cy + 20.f};
}
static Rect DdTrackRect() { return Rect{537.f, -100.f, 549.f, 216.f}; }

void Menu::PinUiHandle(void* obj) {
    if (obj && api.gchandle_new) uiPinHandles.push_back(api.gchandle_new(obj, true));
}

void Menu::PinOverlayHandle(void* obj) {
    if (obj && api.gchandle_new) overlayPinHandles.push_back(api.gchandle_new(obj, true));
}

void Menu::ResolveFont() {
    if (uiFont && IsAlive(uiFont)) return;
    if (uiFont) {
        if (uiFontHandle) { SafeGcHandleFree(uiFontHandle); uiFontHandle = 0; }
        uiFont = nullptr;
    }
    if (!cFont) return;
    uiFont = ResGetBuiltin(cFont, "Arial.ttf");
    if (!uiFont) uiFont = ResGetBuiltin(cFont, "LegacyRuntime.ttf");
    if (!uiFont) {
        auto fonts = FindObjectsOfType(cFont);
        if (!fonts.empty()) uiFont = fonts[0];
    }
    if (!uiFont) {
        const char* names[] = {"Roboto", "Droid Sans", "Arial", "sans-serif"};
        for (const char* n : names) {
            uiFont = FontCreateDynamic(n, 32);
            if (uiFont) break;
        }
    }
    // Pin the font once and keep the handle so the font is never collected/reused
    // while the UI (and world-space ESP TextMesh tags) reference it.
    if (uiFont && api.gchandle_new && !uiFontHandle) uiFontHandle = api.gchandle_new(uiFont, true);
}

static void* MakeUiObject(const char* name) {
    // v5.1.1: prefer a plain empty GameObject (no mesh components to create and
    // immediately destroy). Fall back to the old stripped-cube path if unavailable.
    void* go = CreateEmptyGameObject(name);
    if (go) return go;
    go = CreatePrimitive(3); // Cube, stripped down to a bare GameObject
    if (!go) return nullptr;
    void* col = GOGetComponent(go, cCollider);
    if (col) Destroy(col);
    void* rend = GOGetComponent(go, cRenderer);
    if (rend) Destroy(rend);
    if (Obj_set_name.valid()) CallI<void>(Obj_set_name, go, NewStringRaw(name));
    return go;
}

// v4.3.2: cached UI scale writes. The old AnimateUI/Reset/Keyboard paths called
// SetLocalScale on ~100 transforms every open frame even when the scale was unchanged.
static void ScaleUiGo(void* go, float& cx, float& cy, bool& has, float sx, float sy) {
    if (has && std::fabs(cx - sx) < 1e-5f && std::fabs(cy - sy) < 1e-5f) return;
    if (!go || !IsAlive(go)) return;
    void* t = GOTransform(go);
    if (!t) return;
    SetLocalScale(t, Vector3(sx, sy, 1.f));
    cx = sx; cy = sy; has = true;
}
static inline void ScaleUiImage(Menu::UiImage& im, float sx, float sy) {
    ScaleUiGo(im.go, im.scX, im.scY, im.hasScale, sx, sy);
}
static inline void ScaleUiText(Menu::UiText& t, float sx, float sy) {
    ScaleUiGo(t.go, t.scX, t.scY, t.hasScale, sx, sy);
}
static inline void ScaleUiOne(Menu::UiImage& im) { ScaleUiImage(im, 1.f, 1.f); }
static inline void ScaleUiOne(Menu::UiText& t) { ScaleUiText(t, 1.f, 1.f); }
static inline bool Near3(const Vector3& a, const Vector3& b, float eps = 1e-5f) {
    return std::fabs(a.x - b.x) < eps && std::fabs(a.y - b.y) < eps && std::fabs(a.z - b.z) < eps;
}

void Menu::BuildUiImage(UiImage& im, const char* name, float x, float y, float w, float h) {
    if (!uiUseUGUI || !cImage || !Text_set_color.valid()) return;
    void* go = MakeUiObject(name);
    if (!go) return;
    void* img = AddComponent(go, cImage);
    if (!img) { Destroy(go); return; }
    void* tr = GOTransform(go);
    CallI<void>(Tr_SetParent, tr, uiRootTr);
    SetLocalRotation(tr, Identity());
    SetLocalScale(tr, Vector3(1, 1, 1));
    void* rt = GOGetComponent(go, cRectTransform);
    if (!rt) rt = CompGetComponent(tr, cRectTransform);
    SetGraphicRaycastTarget(img, false);
    im.go = go;
    im.img = img;
    im.rt = rt;
    PinUiHandle(go);
    PinUiHandle(img);
    PinUiHandle(rt);
    uiImageComps.push_back(img);
    im.hasColor = false;
    im.hasRect = false;
    im.rW = -1.f;
    im.hasScale = true; im.scX = 1.f; im.scY = 1.f;
    PositionUiImage(im, x, y, w, h);
}

void Menu::PositionUiImage(UiImage& im, float x, float y, float w, float h) {
    if (!im.rt) return;
    if (im.hasRect && std::fabs(im.rX - x) < 1e-4f && std::fabs(im.rY - y) < 1e-4f &&
        std::fabs(im.rW - w) < 1e-4f && std::fabs(im.rH - h) < 1e-4f) return;
    CallI<void>(RT_set_anchorMin, im.rt, Vector2(0.5f, 0.5f));
    CallI<void>(RT_set_anchorMax, im.rt, Vector2(0.5f, 0.5f));
    CallI<void>(RT_set_pivot, im.rt, Vector2(0.5f, 0.5f));
    CallI<void>(RT_set_sizeDelta, im.rt, Vector2(w, h));
    CallI<void>(RT_set_anchoredPosition, im.rt, Vector2(x, y));
    // Reparenting from world origin leaves a huge stale local Z; anchoredPosition only fixes X/Y.
    Vector3 lp = GetLocalPosition(im.rt);
    if (std::fabs(lp.z) > 0.0001f) { lp.z = 0.f; SetLocalPosition(im.rt, lp); }
    im.rX = x; im.rY = y; im.rW = w; im.rH = h; im.hasRect = true;
}

void Menu::BuildUiText(UiText& t, const char* name, float x, float y, float w, float h,
                       int fontSize, int align, bool bold) {
    void* go = MakeUiObject(name);
    if (!go) return;
    if (uiUseUGUI) {
        void* txt = AddComponent(go, cUIText);
        if (!txt) { Destroy(go); return; }
        void* ctr = GOTransform(go);
        CallI<void>(Tr_SetParent, ctr, uiRootTr);
        SetLocalRotation(ctr, Identity());
        SetLocalScale(ctr, Vector3(1, 1, 1));
        void* rt = GOGetComponent(go, cRectTransform);
        if (!rt) rt = CompGetComponent(ctr, cRectTransform);
        CallI<void>(Text_set_font, txt, uiFont);
        CallI<void>(Text_set_fontSize, txt, fontSize);
        CallI<void>(Text_set_alignment, txt, align);
        CallI<void>(Text_set_supportRichText, txt, true);
        CallI<void>(Text_set_resizeTextForBestFit, txt, false);
        CallI<void>(Text_set_horizontalOverflow, txt, 1);
        CallI<void>(Text_set_verticalOverflow, txt, 1);
        CallI<void>(Text_set_raycastTarget, txt, false);
        if (Text_set_fontStyle.valid()) CallI<void>(Text_set_fontStyle, txt, bold ? 1 : 0);
        SetGraphicColor(txt, kColText);
        t.go = go;
        t.text = txt;
        t.rt = rt;
        PinUiHandle(go);
        PinUiHandle(txt);
        PinUiHandle(rt);
        uiTextComps.push_back(txt);
        t.color = kColText;
        t.hasColor = true;
        t.hasRect = false;
        t.rW = -1.f;
        t.hasScale = true; t.scX = 1.f; t.scY = 1.f;
        PositionUiText(t, x, y, w, h);
    } else if (uiUseTM) {
        void* tm = AddComponent(go, cTextMesh);
        if (!tm) { Destroy(go); return; }
        void* tr = GOTransform(go);
        CallI<void>(Tr_SetParent, tr, uiRootTr);
        SetLocalRotation(tr, Identity());
        SetLocalScale(tr, Vector3(1, 1, 1));
        CallI<void>(TM_set_text, tm, NewStringRaw(""));
        if (TM_set_font.valid()) CallI<void>(TM_set_font, tm, uiFont);
        CallI<void>(TM_set_fontSize, tm, 48);
        CallI<void>(TM_set_characterSize, tm, 0.08f);
        CallI<void>(TM_set_anchor, tm, 4);
        if (TM_set_alignment.valid()) CallI<void>(TM_set_alignment, tm, 1);
        CallI<void>(TM_set_color, tm, kColText);
        t.go = go;
        t.text = tm;
        t.rt = tr;
        PinUiHandle(go);
        PinUiHandle(tm);
        PinUiHandle(tr);
        t.color = kColText;
        t.hasColor = true;
        t.hasRect = false;
        t.rW = -1.f;
        t.hasScale = true; t.scX = 1.f; t.scY = 1.f;
        PositionUiText(t, x, y, w, h);
    }
}

void Menu::PositionUiText(UiText& t, float x, float y, float w, float h) {
    if (!t.rt) return;
    if (uiUseUGUI) {
        if (t.hasRect && std::fabs(t.rX - x) < 1e-4f && std::fabs(t.rY - y) < 1e-4f &&
            std::fabs(t.rW - w) < 1e-4f && std::fabs(t.rH - h) < 1e-4f) return;
        CallI<void>(RT_set_anchorMin, t.rt, Vector2(0.5f, 0.5f));
        CallI<void>(RT_set_anchorMax, t.rt, Vector2(0.5f, 0.5f));
        CallI<void>(RT_set_pivot, t.rt, Vector2(0.5f, 0.5f));
        CallI<void>(RT_set_sizeDelta, t.rt, Vector2(w, h));
        CallI<void>(RT_set_anchoredPosition, t.rt, Vector2(x, y));
        Vector3 lp = GetLocalPosition(t.rt);
        if (std::fabs(lp.z) > 0.0001f) { lp.z = 0.f; SetLocalPosition(t.rt, lp); }
        t.rX = x; t.rY = y; t.rW = w; t.rH = h; t.hasRect = true;
    } else {
        if (t.hasRect && std::fabs(t.rX - x) < 1e-4f && std::fabs(t.rY - y) < 1e-4f) return;
        SetLocalPosition(t.rt, Vector3(x * 0.001f, y * 0.001f, 0.f));
        t.rX = x; t.rY = y; t.rW = w; t.rH = h; t.hasRect = true;
    }
}

void Menu::SetUiImageColor(UiImage& im, Color c, bool force) {
    if (!im.img) return;
    if (!force && im.hasColor && SameColor(im.color, c)) return;
    SetGraphicColor(im.img, c);
    im.color = c;
    im.hasColor = true;
}

void Menu::SetUiTextString(UiText& t, const std::string& s, bool force) {
    if (!t.text) return;
    if (!force && t.last == s) return;
    t.last = s;
    void* str = NewStringRaw(s.c_str());
    if (uiUseUGUI) CallI<void>(Text_set_text, t.text, str);
    else CallI<void>(TM_set_text, t.text, str);
}

void Menu::SetUiTextColor(UiText& t, Color c, bool force) {
    if (!t.text) return;
    if (!force && t.hasColor && SameColor(t.color, c)) return;
    if (uiUseUGUI) SetGraphicColor(t.text, c);
    else CallI<void>(TM_set_color, t.text, c);
    t.color = c;
    t.hasColor = true;
}

static void SetGoActive(void* go, bool active) {
    if (go && IsAlive(go)) SetActive(go, active);
}

// ---------------------------------------------------------------------------
// Animated high-resolution ASCII galaxy background (Galaxy style, default)
// An 80x40 character grid is rasterised with a 12-level 7x10 pixel font into
// a 720x480 RGBA32 point-filtered texture and re-uploaded ~9.5 times per second.
// The art is a rotating two-arm logarithmic spiral galaxy with dust lanes,
// star-forming knots, drifting nebula clouds, a faint Milky Way band, a vignette,
// colour-temperature stars, subtle cell scanlines and a periodic shooting star.
// ---------------------------------------------------------------------------
static constexpr int ASCII_COLS = 80;
static constexpr int ASCII_ROWS = 40;
static constexpr int ASCII_CW = 9;
static constexpr int ASCII_CH = 12;
static constexpr int ASCII_TW = ASCII_COLS * ASCII_CW; // 720
static constexpr int ASCII_TH = ASCII_ROWS * ASCII_CH; // 480
static constexpr int ASCII_COUNT = ASCII_TW * ASCII_TH;

// 7x10 bitmaps (MSB = left column) for the 12-level ramp " .:-=+*xX#%@".
// Rasterised from Consolas 12px, centred in the 9x12 cell with baseline alignment.
static const uint8_t kAsciiGlyph[12][10] = {
        {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, // ' '
        {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x18, 0x18, 0x00, 0x00}, // '.'
        {0x00, 0x00, 0x18, 0x18, 0x00, 0x00, 0x18, 0x18, 0x00, 0x00}, // ':'
        {0x00, 0x00, 0x00, 0x00, 0x7E, 0x00, 0x00, 0x00, 0x00, 0x00}, // '-'
        {0x00, 0x00, 0x00, 0x3E, 0x00, 0x3E, 0x00, 0x00, 0x00, 0x00}, // '='
        {0x00, 0x00, 0x08, 0x08, 0x7E, 0x08, 0x08, 0x00, 0x00, 0x00}, // '+'
        {0x08, 0x3E, 0x1C, 0x3E, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00}, // '*'
        {0x00, 0x00, 0x00, 0x36, 0x1C, 0x1C, 0x36, 0x00, 0x00, 0x00}, // 'x'
        {0x00, 0x63, 0x36, 0x1C, 0x1C, 0x36, 0x63, 0x00, 0x00, 0x00}, // 'X'
        {0x14, 0x14, 0x7E, 0x14, 0x14, 0x7E, 0x24, 0x24, 0x00, 0x00}, // '#'
        {0x32, 0x56, 0x5C, 0x38, 0x1E, 0x1A, 0x2A, 0x66, 0x00, 0x00}, // '%'
        {0x1C, 0x32, 0x23, 0x5D, 0x57, 0x5E, 0x5E, 0x40, 0x60, 0x3C}, // '@'
};

static inline float AsciiHash(int x, int y, int seed) {
    uint32_t h = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u + (uint32_t) seed * 362437u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (float) (h & 0xFFFFFFu) / 16777216.f;
}
static inline float AsciiClamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float AsciiSmooth(float a, float b, float x) {
    float t = AsciiClamp((x - a) / (b - a), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}
static inline Color AsciiStarColor(float temp) {
    const Color blue(0.74f, 0.87f, 1.00f, 1.f), white(1.00f, 0.98f, 0.95f, 1.f),
                gold(1.00f, 0.82f, 0.58f, 1.f), rose(1.00f, 0.74f, 0.88f, 1.f);
    if (temp < 0.50f) return ColLerp(blue, white, temp / 0.50f);
    if (temp < 0.82f) return ColLerp(white, gold, (temp - 0.50f) / 0.32f);
    return ColLerp(gold, rose, (temp - 0.82f) / 0.18f);
}

void Menu::RefreshAsciiVisibility() {
    bool show = asciiReady && asciiBg.img && IsGalaxyStyle(uiStyleIdx) && asciiBgOn;
    if (asciiBg.go && IsAlive(asciiBg.go)) SetActive(asciiBg.go, show);
    if (show) {
        asciiNextFrame = 0.f;
        asciiBg.hasColor = false;
    }
}

void Menu::BuildAsciiBackground() {
    if (!uiUseUGUI || !asciiBg.img || !cTexture2D || !cSprite || !cColor || !api.object_new || !api.array_new) return;
    if (!asciiTex) {
        if (!Tex_SetPixels.valid() || (!Tex_ctor4.valid() && !Tex_ctor2.valid()) || !Sprite_Create.valid()) {
            Log("ascii bg unavailable: texture bindings missing");
            return;
        }
        void* tex = api.object_new(cTexture2D);
        if (!tex) return;
        if (Tex_ctor4.valid()) CallI<void>(Tex_ctor4, tex, ASCII_TW, ASCII_TH, 4, false);
        else CallI<void>(Tex_ctor2, tex, ASCII_TW, ASCII_TH);
        if (Tex_set_filterMode.valid()) CallI<void>(Tex_set_filterMode, tex, 0); // FilterMode.Point
        if (Tex_set_wrapMode.valid()) CallI<void>(Tex_set_wrapMode, tex, 1);   // TextureWrapMode.Clamp
        void* arr = api.array_new(cColor, (size_t) ASCII_COUNT);
        if (!arr) { Log("ascii bg: Color[] alloc failed"); return; }
        Color* px = reinterpret_cast<Color*>(reinterpret_cast<char*>(arr) + 0x20);
        for (int i = 0; i < ASCII_COUNT; i++) px[i] = Color(0.012f, 0.012f, 0.040f, 1.f);
        CallI<void>(Tex_SetPixels, tex, arr);
        if (Tex_Apply2.valid()) CallI<void>(Tex_Apply2, tex, false, false);
        else if (Tex_Apply1.valid()) CallI<void>(Tex_Apply1, tex, false);
        else if (Tex_Apply0.valid()) CallI<void>(Tex_Apply0, tex);
        URectVal rect{0.f, 0.f, (float) ASCII_TW, (float) ASCII_TH};
        Vector2 pivot{0.5f, 0.5f};
        UVec4Val border{0.f, 0.f, 0.f, 0.f};
        void* spr = CallS<void*>(Sprite_Create, tex, rect, pivot, 100.f, (uint32_t) 0, (int) 0, border);
        if (!spr) { Log("ascii bg: Sprite.Create failed"); return; }
        if (api.gchandle_new) {
            api.gchandle_new(tex, true);
            api.gchandle_new(spr, true);
            api.gchandle_new(arr, true);
        }
        asciiTex = tex;
        asciiArr = arr;
        asciiSpr = spr;
        Log("ascii bg: %dx%d texture, %dx%d chars, 7x10 font, 12 levels, point=%d clamp=%d spr=%p", ASCII_TW, ASCII_TH,
            ASCII_COLS, ASCII_ROWS, Tex_set_filterMode.valid() ? 1 : 0, Tex_set_wrapMode.valid() ? 1 : 0, spr);
    }
    if (asciiSpr) {
        if (Img_set_sprite.valid()) CallI<void>(Img_set_sprite, asciiBg.img, asciiSpr);
        if (Img_set_type.valid()) CallI<void>(Img_set_type, asciiBg.img, 0);
    }
    asciiReady = true;
    asciiFrames = 0;
    asciiNextFrame = 0.f;
    asciiLastUpdate = 0.f;
    asciiBg.hasColor = false;
    RefreshAsciiVisibility();
}

void Menu::UpdateAsciiBackground(float rd) {
    if (!asciiReady || !asciiBg.img || !asciiTex || !asciiArr) return;
    if (!IsGalaxyStyle(uiStyleIdx) || !asciiBgOn) return;
    // ~9.5 Hz texture upload keeps the 80x40 galaxy smooth while keeping the
    // CPU pixel-fill + Texture2D.SetPixels/Apply cost off the open-menu path.
    float period = reduceMotion ? 0.22f : 0.105f;
    float spd = reduceMotion ? 0.20f : 1.f;
    asciiPhase += rd * spd;
    if (realNow < asciiNextFrame && asciiFrames > 0) return;
    asciiNextFrame = realNow + period;

    const float t = asciiPhase;
    const float rot = t * 0.30f;
    // Spiral sits in the lower-right content area, framed by the category sidebar on the left.
    const float gcx = 50.8f, gcy = 14.4f;
    const float cellAspect = (float) ASCII_CH / (float) ASCII_CW; // 1.3333 (9x12 cells)
    Color* px = reinterpret_cast<Color*>(reinterpret_cast<char*>(asciiArr) + 0x20);
    for (int cy = 0; cy < ASCII_ROWS; cy++) {
        float fy = (float) cy + 0.5f;
        float v = fy / (float) ASCII_ROWS;
        for (int cx = 0; cx < ASCII_COLS; cx++) {
            float fx = (float) cx + 0.5f;
            float u = fx / (float) ASCII_COLS;
            // --- rotating two-arm logarithmic spiral galaxy with dust lanes + star-forming knots
            float dx = fx - gcx;
            float dy = (fy - gcy) * cellAspect;
            float r = std::sqrt(dx * dx + dy * dy);
            float theta = std::atan2(dy, dx);
            float th = theta - rot;
            float lr = std::log(r + 1.2f);
            float phase = 2.f * th - 3.45f * lr + 0.4f;
            float arms = 0.5f + 0.5f * std::cos(phase);
            float armSharp = arms * arms * arms;
            float armFactor = 0.32f * arms * arms + 0.68f * armSharp;
            float feather = 0.76f + 0.24f * std::sin(th * 6.f + r * 1.15f + t * 0.28f);
            float spurs = 0.5f + 0.5f * std::cos(4.f * th - 6.9f * lr + 1.1f + t * 0.15f);
            float armDetail = armFactor * (0.78f + 0.22f * spurs);
            float disk = std::exp(-r / 15.0f);
            float core = std::exp(-r * r / 9.2f);
            float knotSin = std::sin(lr * 9.5f + th * 2.0f - t * 0.25f);
            if (knotSin < 0.f) knotSin = 0.f;
            float k2 = knotSin * knotSin;
            float knots = disk * armSharp * (k2 * k2 * k2);
            float gal = core * 1.32f + disk * (0.10f + 1.85f * armDetail * feather) + knots * 0.75f;
            float lane = 0.5f + 0.5f * std::cos(phase + 2.1f);
            float laneDark = 1.0f - 0.28f * disk * (lane * lane);
            float galShade = gal * (0.94f * laneDark + 0.06f);
            // --- drifting multi-octave nebula clouds across the whole panel
            float n1 = std::sin(u * 6.8f + t * 0.07f + 1.25f * std::sin(v * 4.6f + 0.7f - t * 0.05f));
            float n2 = std::sin(u * 12.7f - v * 8.9f + 0.6f + t * 0.09f + 0.8f * std::sin(u * 4.1f + v * 5.2f));
            float n3 = std::sin(u * 22.0f + v * 17.0f + t * 0.05f);
            float nebRaw = 0.5f + 0.5f * (0.50f * n1 + 0.32f * n2 + 0.18f * n3);
            float neb = AsciiClamp((nebRaw - 0.36f) / 0.64f, 0.f, 1.f);
            neb = neb * neb * (3.f - 2.f * neb);
            // --- faint diagonal Milky Way band
            float bt = (v - (0.48f + 0.26f * (u - 0.5f)) + 0.045f * std::sin(u * 5.1f + t * 0.04f)) / 0.30f;
            float band = std::exp(-bt * bt);
            // --- deep-space colour with violet core haze + soft vignette
            float haze = std::exp(-r / 15.8f) * laneDark;
            float vx = (u - 0.5f) / 0.5f, vy = (v - 0.5f) / 0.5f;
            float vig = 1.0f - 0.22f * AsciiSmooth(0.15f, 1.15f, 0.5f * (vx * vx + vy * vy));
            float bgR = AsciiClamp((0.008f + 0.045f * haze * (0.65f + 0.35f * n2) + 0.024f * neb +
                                    0.012f * band + 0.004f * band * n3) * vig, 0.f, 1.f);
            float bgG = AsciiClamp((0.011f + 0.025f * haze + 0.030f * neb + 0.018f * band +
                                    0.008f * band * (0.5f + 0.5f * n1)) * vig, 0.f, 1.f);
            float bgB = AsciiClamp((0.036f + 0.095f * haze + 0.078f * neb + 0.040f * band + 0.014f * v) * vig,
                                   0.f, 1.f);
            Color bg(bgR, bgG, bgB, 1.f);
            // --- pinpoint stars with independent twinkle phases + colour temperatures
            float sh = AsciiHash(cx, cy, 17);
            float star = 0.f, scol = 0.f, shoot = 0.f;
            if (sh < 0.125f) {
                float mag = AsciiHash(cx, cy, 53);
                mag *= mag;
                float tw = 0.5f + 0.5f * std::sin(t * (0.9f + 3.4f * AsciiHash(cx, cy, 29)) +
                                                    6.2831853f * AsciiHash(cx, cy, 43));
                star = (0.18f + 0.72f * mag) * (0.28f + 0.72f * tw);
                if (mag > 0.84f) star *= 1.35f;
                scol = AsciiHash(cx, cy, 61);
            }
            // --- shooting star with a tapered trail every ~14s across the upper sky
            float mt = std::fmod(t, 14.f);
            if (mt > 11.2f && mt < 12.4f) {
                float k = (mt - 11.2f) / 1.2f;
                float hx = 8.0f + k * 63.0f;
                float hy = 36.8f - k * 13.5f;
                float tx = hx - 8.2f, ty = hy + 1.76f;
                float vx2 = hx - tx, vy2 = hy - ty;
                float l2 = vx2 * vx2 + vy2 * vy2;
                float pax = fx - tx, pay = fy - ty;
                float proj = AsciiClamp((pax * vx2 + pay * vy2) / l2, 0.f, 1.f);
                float qx = tx + proj * vx2, qy = ty + proj * vy2;
                float sdx = fx - qx, sdy = fy - qy;
                float sd = std::sqrt(sdx * sdx + sdy * sdy);
                if (sd < 1.35f) {
                    float tr = 1.0f - sd / 1.35f;
                    if (tr < 0.f) tr = 0.f;
                    float sstr = tr * tr * (0.30f + 0.70f * proj * proj) * 2.1f;
                    if (sstr > star) star = sstr;
                    if (sstr > shoot) shoot = sstr;
                }
            }
            float b = galShade + neb * 0.12f + band * 0.03f + star;
            int ci = (int) (b * 10.2f);
            if (ci < 0) ci = 0;
            if (ci > 11) ci = 11;
            Color col = bg;
            if (ci > 0) {
                float armMix = 0.5f + 0.5f * std::sin(th * 2.0f + r * 0.42f + t * 0.20f);
                Color armCol = ColLerp(Color(0.28f, 0.78f, 1.00f, 1.f), Color(1.00f, 0.38f, 0.86f, 1.f), armMix);
                float coreW = AsciiClamp(std::exp(-r * r / 10.2f) * 1.25f, 0.f, 1.f);
                Color galCol = ColLerp(armCol, Color(1.00f, 0.89f, 0.68f, 1.f), coreW);
                if (knots > 0.02f) {
                    galCol = ColLerp(galCol, Color(1.00f, 0.42f, 0.74f, 1.f), AsciiClamp(knots * 2.2f, 0.f, 1.f));
                }
                Color starC = shoot > 0.01f
                              ? ColLerp(Color(0.80f, 0.94f, 1.00f, 1.f), Color(1.f, 1.f, 1.f, 1.f), AsciiClamp(shoot, 0.f, 1.f))
                              : AsciiStarColor(scol);
                float t1 = 0.5f + 0.5f * n1, t2 = 0.5f + 0.5f * n2;
                Color nebCol = ColLerp(ColLerp(Color(0.16f, 0.44f, 0.98f, 1.f), Color(0.40f, 0.32f, 1.00f, 1.f), t1),
                                       Color(0.80f, 0.30f, 0.94f, 1.f), AsciiClamp(t2 * 0.9f, 0.f, 1.f));
                float wG = galShade > 0.f ? galShade : 0.f;
                float wS = star * 1.3f;
                float wN = neb * 0.12f + band * 0.03f;
                float inv = 1.f / (wG + wS + wN + 1e-4f);
                float cr = (galCol.r * wG + starC.r * wS + nebCol.r * wN) * inv;
                float cg = (galCol.g * wG + starC.g * wS + nebCol.g * wN) * inv;
                float cb = (galCol.b * wG + starC.b * wS + nebCol.b * wN) * inv;
                float whiten = AsciiClamp((b - 1.02f) * 1.2f, 0.f, 0.62f);
                cr += (1.f - cr) * whiten;
                cg += (1.f - cg) * whiten;
                cb += (1.f - cb) * whiten;
                float lum = AsciiClamp(0.54f + 0.56f * b, 0.46f, 1.0f);
                col = Color(AsciiClamp(cr * lum, 0.f, 1.f), AsciiClamp(cg * lum, 0.f, 1.f),
                            AsciiClamp(cb * lum, 0.f, 1.f), 1.f);
            }
            // --- rasterise the 9x12 cell background (subtle bottom scanline) and 7x10 glyph
            int px0 = cx * ASCII_CW, py0 = cy * ASCII_CH;
            Color scan(bgR * 0.86f, bgG * 0.86f, bgB * 0.86f, 1.f);
            for (int gy = 0; gy < ASCII_CH; gy++) {
                Color* row = px + (size_t) (py0 + gy) * ASCII_TW + px0;
                Color bgRow = (gy == 0) ? scan : bg;
                for (int gx = 0; gx < ASCII_CW; gx++) row[gx] = bgRow;
            }
            if (ci > 0) {
                const uint8_t* glyph = kAsciiGlyph[ci];
                for (int ry = 0; ry < 10; ry++) {
                    uint8_t bits = glyph[ry];
                    if (!bits) continue;
                    int py = py0 + 10 - ry;
                    Color* row = px + (size_t) py * ASCII_TW + px0 + 1;
                    for (int gx = 0; gx < 7; gx++) {
                        if (bits & (1 << (6 - gx))) row[gx] = col;
                    }
                }
            }
        }
    }
    CallI<void>(Tex_SetPixels, asciiTex, asciiArr);
    if (Tex_Apply1.valid()) CallI<void>(Tex_Apply1, asciiTex, false);
    else if (Tex_Apply2.valid()) CallI<void>(Tex_Apply2, asciiTex, false, false);
    else if (Tex_Apply0.valid()) CallI<void>(Tex_Apply0, asciiTex);
    asciiFrames++;
    if (asciiFrames == 1) Log("ascii bg: first frame drawn (%dx%d chars, 12-level galaxy, %dx%d texture)",
                              ASCII_COLS, ASCII_ROWS, ASCII_TW, ASCII_TH);
}

void Menu::CreateUI() {
    if (uiCreated) return;
    ResolveFont();
    bool canUGUI = hasUGUI && uiFont && cImage && Text_set_color.valid();
    bool canTM = !canUGUI && cTextMesh && uiFont && TM_set_text.valid();
    if (!canUGUI && !canTM) {
        static bool logged = false;
        if (!logged) {
            logged = true;
            Log("no usable UI backend (ugui=%d tm=%d textMeshClass=%p font=%p image=%p)",
                hasUGUI ? 1 : 0, cTextMesh ? 1 : 0, cTextMesh, uiFont, cImage);
        }
        return;
    }
    uiUseUGUI = canUGUI;
    uiUseTM = canTM;
    if (!uiPinHandles.empty()) {
        for (GcHandle h : uiPinHandles) SafeGcHandleFree(h);
        uiPinHandles.clear();
    }
    uiTextComps.clear();
    uiImageComps.clear();
    uiFirstOpenHealed = false;
    uiSelfHealPasses = 0;
    uiNextSelfHeal = 0.f;

    void* root = MakeUiObject("IIUniRoot");
    if (!root) return;
    // Keep the menu root across map/scene transitions; without this the game's
    // scene unload destroyed the UI while raw pointers were still cached.
    DontDestroyOnLoad(root);
    PinUiHandle(root);
    uiRoot = root;
    uiRootTr = GOTransform(root);
    if (uiUseUGUI) {
        uiCanvas = AddComponent(root, cCanvas);
        if (!uiCanvas) { Log("failed to add Canvas"); Destroy(root); uiRoot = nullptr; uiRootTr = nullptr; return; }
        // Adding Canvas replaces the plain Transform with a RectTransform; use the live component.
        uiRootRt = GOGetComponent(root, cRectTransform);
        if (!uiRootRt) {
            uiRootTr = GOTransform(root);
            uiRootRt = CompGetComponent(uiRootTr, cRectTransform);
        }
        if (uiRootRt) uiRootTr = uiRootRt;
        else uiRootTr = GOTransform(root);
        CallI<void>(Canvas_set_renderMode, uiCanvas, 2); // WorldSpace
        if (cam && Canvas_set_worldCamera.valid()) CallI<void>(Canvas_set_worldCamera, uiCanvas, cam);
        if (cCanvasScaler) {
            void* scaler = AddComponent(root, cCanvasScaler);
            if (scaler && CS_set_dynamicPixelsPerUnit.valid()) CallI<void>(CS_set_dynamicPixelsPerUnit, scaler, 1.f);
        }
        if (cGraphicRaycaster) AddComponent(root, cGraphicRaycaster);
        if (uiRootRt) {
            CallI<void>(RT_set_sizeDelta, uiRootRt, Vector2(PANEL_W, PANEL_H));
            CallI<void>(RT_set_anchorMin, uiRootRt, Vector2(0.5f, 0.5f));
            CallI<void>(RT_set_anchorMax, uiRootRt, Vector2(0.5f, 0.5f));
            CallI<void>(RT_set_pivot, uiRootRt, Vector2(0.5f, 0.5f));
        }
    }

    uiCanvasGroup = AddCanvasGroup(root);
    PinUiHandle(uiCanvas);
    PinUiHandle(uiRootRt);
    PinUiHandle(uiRootTr);
    if (uiCanvasGroup) PinUiHandle(uiCanvasGroup);
    if (uiCanvasGroup) SetCanvasGroupAlpha(uiCanvasGroup, 0.f);
    lastUiScale = -1.f;
    lastUiDist = -1.f;
    ApplyUiScale();

    int nCats = std::min((int) cats.size(), MAX_CATS);
    if (uiUseUGUI) {
        // Back layers first; UGUI draws in creation order. v4.9: the ASCII galaxy
        // now sits BEHIND the dark panel (not on top of it), so text, rows and
        // cards always sit on calm opaque surfaces instead of busy artwork.
        BuildUiImage(glowBg, "IIUniGlowBg", 0.f, 0.f, PANEL_W + 20.f, PANEL_H + 20.f);
        BuildUiImage(asciiBg, "IIUniAsciiBg", 0.f, 0.f, PANEL_W - 12.f, PANEL_H - 12.f);
        BuildUiImage(panelBg, "IIUniPanelBg", 0.f, 0.f, PANEL_W, PANEL_H);
        BuildUiImage(sidebarBg, "IIUniSidebarBg", kSidebarCx, 0.f, kSidebarW, PANEL_H - 28.f);
        BuildUiImage(sidebarAccent, "IIUniSideAccent", -575.f, 0.f, 5.f, 724.f);
        BuildUiImage(sideRule, "IIUniSideRule", -438.f, 340.f, 240.f, 2.f);
        Rect sir = SideInfoRect();
        BuildUiImage(sideInfoBg, "IIUniSideInfoBg", sir.cx(), sir.cy(), sir.w(), sir.h());
        BuildUiImage(topBar, "IIUniTopBar", 138.f, 327.f, 844.f, 3.f);
        BuildUiImage(brandBg, "IIUniBrandBg", -252.f, 357.f, 54.f, 54.f);
        BuildUiImage(activeBg, "IIUniActiveBg", 402.f, 357.f, 136.f, 40.f);
        BuildUiImage(handheldBg, "IIUniHandheldBg", 90.f, 357.f, 112.f, 40.f);
        BuildUiImage(searchBg, "IIUniSearchBg", 242.f, 357.f, 172.f, 40.f);
        Rect dr = DescRect();
        BuildUiImage(descBg, "IIUniDescBg", dr.cx(), dr.cy(), dr.w(), dr.h());
        BuildUiImage(descAccent, "IIUniDescAccent", dr.x0 + 18.f, dr.cy(), 5.f, dr.h() - 28.f);
        BuildUiImage(pageTrackBg, "IIUniPageTrack", 574.f, (kScrollTopY + kScrollBotY) * 0.5f, 8.f, kScrollTopY - kScrollBotY);
        BuildUiImage(pageThumbBg, "IIUniPageThumb", 574.f, (kScrollTopY + kScrollBotY) * 0.5f, 14.f, 34.f);
        float catH = StyleCatH(uiStyleIdx);
        for (int i = 0; i < nCats; i++) {
            Rect r = CatRect(i);
            BuildUiImage(catGlow[i], "IIUniCatGlow", r.cx(), r.cy(), r.w() + 8.f, catH + 4.f);
            BuildUiImage(catBg[i], "IIUniCatBg", r.cx(), r.cy(), r.w(), catH);
            BuildUiImage(catAccent[i], "IIUniCatAccent", r.x0 + 8.f, r.cy(), StyleCatAccentW(uiStyleIdx), catH - 14.f);
            BuildUiImage(catDot[i], "IIUniCatDot", r.x1 - 15.f, r.cy(), 8.f, 8.f);
        }
        float itemH = StyleItemH(uiStyleIdx);
        float itemAW = StyleItemAccentW(uiStyleIdx);
        for (int i = 0; i < ITEM_SLOTS; i++) {
            Rect r = ItemRect(i);
            float tLeft = RowSliderLeft(r), tRight = RowSliderRight(r);
            float tCx = (tLeft + tRight) * 0.5f, tW = tRight - tLeft;
            float tY = r.cy() - itemH * 0.5f + 6.f;
            float valX = RowValCx(r);
            BuildUiImage(itemGlow[i], "IIUniItemGlow", r.cx(), r.cy(), r.w() + 8.f, itemH + 4.f);
            BuildUiImage(itemBg[i], "IIUniItemBg", r.cx(), r.cy(), r.w(), itemH);
            BuildUiImage(itemTrack[i], "IIUniItemTrack", tCx, tY, tW, 6.f);
            BuildUiImage(itemFill[i], "IIUniItemFill", tCx, tY, 1.f, 6.f);
            BuildUiImage(itemThumb[i], "IIUniItemThumb", tLeft, tY, 16.f, 20.f);
            BuildUiImage(itemAccent[i], "IIUniItemAccent", r.x0 + 12.f + itemAW * 0.5f, r.cy(), itemAW, itemH - 18.f);
            BuildUiImage(itemValBg[i], "IIUniItemValBg", valX, r.cy(), kValPillW, kValPillH);
        }
        for (int g = 0; g < MAX_GROUPS; g++) {
            Rect gr = GroupTabRect(g, MAX_GROUPS);
            BuildUiImage(grpBg[g], "IIUniGrpBg", gr.cx(), gr.cy(), gr.w(), kGrpH);
            BuildUiImage(grpAccent[g], "IIUniGrpAccent", gr.cx(), GrpAccentCy(gr), gr.w(), kGrpAccentH);
        }
        BuildUiImage(prevBg, "IIUniPrevBg", -216.f, -211.f, 136.f, 42.f);
        BuildUiImage(nextBg, "IIUniNextBg", 482.f, -211.f, 156.f, 42.f);
        BuildUiImage(closeBg, "IIUniCloseBg", 526.f, 357.f, 64.f, 40.f);
        BuildUiImage(homeBg, "IIUniHomeBg", -503.f, -253.f, 122.f, 38.f);
        BuildUiImage(backBg, "IIUniBackBg", -373.f, -253.f, 122.f, 38.f);
        // Toast / hint pill is built after the sub-tab strip so it draws ABOVE the tabs.
        Rect nr = NotifRect();
        BuildUiImage(notifBg, "IIUniNotifBg", nr.cx(), nr.cy(), nr.w(), nr.h());
    }

    BuildUiText(catTitleT, "IIUniCatTitle", -452.f, 359.f, 210.f, 24.f, 16, 3, true);
    BuildUiText(brandT, "IIUniBrand", -252.f, 357.f, 50.f, 46.f, 27, 4, true);
    BuildUiText(headerT, "IIUniHeader", -98.f, 371.f, 236.f, 32.f, 27, 3, true);
    BuildUiText(headerSubT, "IIUniHeaderSub", -98.f, 341.f, 236.f, 22.f, 14, 3, false);
    BuildUiText(activeT, "IIUniActive", 402.f, 357.f, 128.f, 34.f, 14, 4, true);
    BuildUiText(handheldT, "IIUniHandheld", 90.f, 357.f, 104.f, 34.f, 13, 4, true);
    BuildUiText(searchT, "IIUniSearch", 242.f, 357.f, 160.f, 34.f, 14, 4, true);
    BuildUiText(pageT, "IIUniPage", 138.f, -211.f, 380.f, 38.f, 20, 4, true);
    BuildUiText(descTitleT, "IIUniDescTitle", 145.f, -260.f, 790.f, 26.f, 20, 3, true);
    BuildUiText(descT, "IIUniDesc", 145.f, -306.f, 790.f, 64.f, 17, 3, false);
    BuildUiText(sideInfoT, "IIUniSideInfo", -438.f, -330.f, 224.f, 88.f, 14, 3, false);
    BuildUiText(footerT, "IIUniFooter", 138.f, -367.f, 844.f, 22.f, 14, 4, false);
    for (int i = 0; i < nCats; i++) {
        Rect r = CatRect(i);
        BuildUiText(catNumT[i], "IIUniCatNum", r.x0 + 30.f, r.cy(), 28.f, 28.f, 15, 4, true);
        BuildUiText(catT[i], "IIUniCat", r.cx() + 11.f, r.cy(), 178.f, 34.f, 19, 3, true);
        char nb[8];
        snprintf(nb, sizeof(nb), "%02d", i + 1);
        SetUiTextString(catNumT[i], nb);
    }
    for (int i = 0; i < ITEM_SLOTS; i++) {
        Rect r = ItemRect(i);
        BuildUiText(itemT[i], "IIUniItem", kRowLabelCx, r.cy() + 2.f, kRowLabelW, StyleItemH(uiStyleIdx) - 12.f, 24, 3, true);
        BuildUiText(itemValT[i], "IIUniItemVal", RowValCx(r), r.cy(), kValPillW - 14.f, 28.f, 17, 4, true);
    }
    for (int g = 0; g < MAX_GROUPS; g++) {
        Rect gr = GroupTabRect(g, MAX_GROUPS);
        BuildUiText(grpT[g], "IIUniGrpT", gr.cx(), GrpTextCy(gr), gr.w() - 10.f, kGrpH - 8.f, 17, 4, true);
    }
    BuildUiText(prevT, "IIUniPrev", -216.f, -211.f, 128.f, 38.f, 19, 4, true);
    BuildUiText(nextT, "IIUniNext", 482.f, -211.f, 148.f, 38.f, 19, 4, true);
    BuildUiText(closeT, "IIUniClose", 526.f, 357.f, 58.f, 34.f, 22, 4, true);
    BuildUiText(homeT, "IIUniHome", -503.f, -253.f, 114.f, 34.f, 17, 4, true);
    BuildUiText(backT, "IIUniBack", -373.f, -253.f, 114.f, 34.f, 17, 4, true);
    // Toast text after the sub-tab labels, before the dropdown popup overlay.
    {
        Rect nr = NotifRect();
        BuildUiText(notifT, "IIUniNotif", nr.cx(), GrpTextCy(nr), nr.w() - 24.f, nr.h() - 8.f, 16, 4, true);
    }

    // Dropdown popup overlay: built AFTER all standard images and texts so UGUI
    // draws the panel above the mod rows and the option texts above the panel.
    if (uiUseUGUI) {
        BuildUiImage(ddPanelBg, "IIUniDdPanel", 137.f, 50.f, 854.f, 444.f);
        BuildUiImage(ddTitleBg, "IIUniDdTitleBg", 137.f, 248.f, 842.f, 40.f);
        BuildUiImage(ddScrollTrack, "IIUniDdTrack", 543.f, 58.f, 8.f, 316.f);
        BuildUiImage(ddScrollThumb, "IIUniDdThumb", 543.f, 216.f, 12.f, 32.f);
        for (int j = 0; j < DD_SLOTS; j++) {
            Rect orc = DdOptionRect(j);
            BuildUiImage(ddOptBg[j], "IIUniDdOptBg", orc.cx(), orc.cy(), orc.w(), orc.h());
            BuildUiImage(ddOptAccent[j], "IIUniDdOptAccent", orc.x0 + 14.f, orc.cy(), 7.f, orc.h() - 14.f);
        }
    }
    BuildUiText(ddTitleT, "IIUniDdTitleT", 137.f, 248.f, 812.f, 34.f, 20, 3, true);
    for (int j = 0; j < DD_SLOTS; j++) {
        Rect orc = DdOptionRect(j);
        BuildUiText(ddOptT[j], "IIUniDdOptT", orc.x0 + 42.f + (orc.w() - 56.f) * 0.5f, orc.cy(), orc.w() - 56.f, 32.f, 19, 3, true);
    }
    BuildUiText(ddHintT, "IIUniDdHint", 137.f, -135.f, 812.f, 24.f, 14, 4, false);

    if (uiUseUGUI) {
        auto bestFit = [](UiText& t, int mn, int mx) {
            if (!t.text) return;
            if (Text_set_resizeTextForBestFit.valid()) CallI<void>(Text_set_resizeTextForBestFit, t.text, true);
            if (Text_set_resizeTextMinSize.valid()) CallI<void>(Text_set_resizeTextMinSize, t.text, mn);
            if (Text_set_resizeTextMaxSize.valid()) CallI<void>(Text_set_resizeTextMaxSize, t.text, mx);
        };
        bestFit(notifT, 12, 16);
        bestFit(headerSubT, 10, 14);
        bestFit(handheldT, 9, 13);
        bestFit(searchT, 10, 14);
        for (int i = 0; i < ITEM_SLOTS; i++) {
            bestFit(itemT[i], 15, 24);
            bestFit(itemValT[i], 11, 17);
        }
        for (int i = 0; i < nCats; i++) bestFit(catT[i], 13, 19);
        for (int g = 0; g < MAX_GROUPS; g++) bestFit(grpT[g], 12, 17);
        bestFit(ddTitleT, 14, 20);
        bestFit(ddHintT, 10, 14);
        bestFit(descT, 12, 17);
        bestFit(footerT, 10, 14);
        for (int j = 0; j < DD_SLOTS; j++) bestFit(ddOptT[j], 13, 19);
        if (descT.text && Text_set_horizontalOverflow.valid()) CallI<void>(Text_set_horizontalOverflow, descT.text, 0);
    }

    SetUiTextString(catTitleT, "NAVIGATION");
    SetUiTextString(brandT, "ME");
    SetUiTextString(headerT, "ME UNIVERSAL");
    SetUiTextString(headerSubT, "v5.1.3");
    SetUiTextString(activeT, "0 ACTIVE");
    SetUiTextString(handheldT, "HANDHELD ON");
    SetUiTextString(searchT, "SEARCH");
    SetUiTextString(descTitleT, "WELCOME");
    SetUiTextString(descT, "Touch or point at a category, mod or button to see what it does. Trigger / touch: select or drag. R-Stick: pages. L-Stick: tabs. Y (left controller): open / close.");
    SetUiTextString(pageT, "PAGE 1 / 1");
    SetUiTextString(prevT, "< PREV");
    SetUiTextString(nextT, "NEXT >");
    SetUiTextString(closeT, "X");
    SetUiTextString(homeT, "HOME");
    SetUiTextString(backT, "BACK");

    if (uiUseUGUI) BuildAsciiBackground();
    BuildKeyboardUI();
    ApplyTheme(themeIdx);
    ApplyUiStyle(uiStyleIdx);
    uiOpenT = 0.f;
    uiOpenTarget = 0.f;
    uiAnimActive = false;
    uiCanvasAlphaApplied = 0.f;
    if (uiCanvasGroup) SetCanvasGroupAlpha(uiCanvasGroup, 0.f);
    if (uiRootTr) {
        float s0 = uiBaseScale > 0.f ? uiBaseScale : (BASE_SCALE * 1.f);
        SetLocalScale(uiRootTr, Vector3(s0 * 0.86f, s0 * 0.86f, s0 * 0.86f));
        uiRootScaleApplied = s0 * 0.86f;
        Vector3 rs0 = GetLocalScale(uiRootTr);
        Log("ui root: tr=%p plausible=%d scale=(%.4f,%.4f,%.4f)", uiRootTr,
            IsPlausibleObject(uiRootTr) ? 1 : 0, rs0.x, rs0.y, rs0.z);
    }

    SetActive(root, false);
    uiCreated = true;
    wasOpen = false;
    hoverSlot = -1;
    lastHoverSlot = -2;
    uiDirtyLayout = true;
    uiDirtyText = true;
    RefreshLayout();
    RefreshTexts();
    RefreshColors(true);
    InitUiSounds();
    Log("UI created: backend=%s root=%p canvas=%p rt=%p font=%p cats=%d",
        uiUseUGUI ? "UGUI" : "TextMesh", root, uiCanvas, uiRootRt, uiFont, nCats);
}

void Menu::DestroyUI() {
    if (uiRoot && IsAlive(uiRoot)) Destroy(uiRoot);
    uiRoot = nullptr;
    uiCanvas = nullptr;
    uiRootRt = nullptr;
    uiRootTr = nullptr;
    uiCanvasGroup = nullptr;
    // Release the pins only after the root has been destroyed.
    for (GcHandle h : uiPinHandles) SafeGcHandleFree(h);
    uiPinHandles.clear();
    uiTextComps.clear();
    uiImageComps.clear();
    uiFirstOpenHealed = false;
    uiSelfHealPasses = 0;
    uiNextSelfHeal = 0.f;
    // Keep the font reference cached (and pinned via uiFontHandle) across UI recreation.
    uiCreated = false;
    wasOpen = false;
    uiOpenT = 0.f;
    uiOpenTarget = 0.f;
    uiAnimActive = false;
    uiPageSlide = 0.f;
    uiCatPulse = 0.f;
    uiToastT = 0.f;
    hoverSlot = -1;
    lastHoverSlot = -2;
    ddOpenSlot = -1;
    ddHoverOpt = -1;
    ddScroll = 0;
    lastUiScale = -1.f;
    lastUiDist = -1.f;
    uiDirtyLayout = true;
    uiDirtyText = true;
    for (auto& h : uiHoverT) h = 0.f;
    for (auto& p : uiPressT) p = 0.f;
    for (auto& h : uiGrpHoverT) h = 0.f;
    for (auto& p : uiGrpPressT) p = 0.f;
    ResetHandTouch();
    for (int g = 0; g < MAX_GROUPS; g++) { grpBg[g] = UiImage{}; grpAccent[g] = UiImage{}; grpT[g] = UiText{}; }
    panelBg = UiImage{};
    asciiBg = UiImage{};
    asciiReady = false;
    asciiFrames = 0;
    asciiNextFrame = 0.f;
    asciiLastUpdate = 0.f;
    sidebarBg = UiImage{};
    glowBg = UiImage{};
    topBar = UiImage{};
    notifBg = UiImage{};
    sidebarAccent = UiImage{};
    catTitleT = UiText{};
    headerT = UiText{};
    notifT = UiText{};
    footerT = UiText{};
    pageT = UiText{};
    descT = UiText{};
    prevT = UiText{};
    nextT = UiText{};
    closeT = UiText{};
    prevBg = UiImage{};
    nextBg = UiImage{};
    closeBg = UiImage{};
    homeT = UiText{};
    backT = UiText{};
    homeBg = UiImage{};
    backBg = UiImage{};
    ddPanelBg = UiImage{};
    ddTitleBg = UiImage{};
    ddScrollTrack = UiImage{};
    ddScrollThumb = UiImage{};
    ddTitleT = UiText{};
    ddHintT = UiText{};
    for (int j = 0; j < DD_SLOTS; j++) {
        ddOptBg[j] = UiImage{}; ddOptAccent[j] = UiImage{}; ddOptT[j] = UiText{};
    }
    for (int i = 0; i < MAX_CATS; i++) {
        catBg[i] = UiImage{}; catAccent[i] = UiImage{}; catT[i] = UiText{};
        catGlow[i] = UiImage{}; catDot[i] = UiImage{}; catNumT[i] = UiText{};
    }
    for (int i = 0; i < ITEM_SLOTS; i++) {
        itemBg[i] = UiImage{}; itemAccent[i] = UiImage{}; itemT[i] = UiText{};
        itemFill[i] = UiImage{}; itemThumb[i] = UiImage{};
        itemGlow[i] = UiImage{}; itemTrack[i] = UiImage{}; itemValBg[i] = UiImage{}; itemValT[i] = UiText{};
    }
    brandBg = UiImage{}; activeBg = UiImage{}; handheldBg = UiImage{}; descBg = UiImage{}; descAccent = UiImage{};
    searchBg = UiImage{}; searchT = UiText{}; handheldT = UiText{};
    pageTrackBg = UiImage{}; pageThumbBg = UiImage{}; sideInfoBg = UiImage{}; sideRule = UiImage{};
    brandT = UiText{}; headerSubT = UiText{}; activeT = UiText{}; descTitleT = UiText{}; sideInfoT = UiText{};
    kbKeys.clear();
    kbPanel = UiImage{}; kbPreviewBg = UiImage{};
    kbPreviewT = UiText{}; kbHintT = UiText{};
    kbHoverT.clear(); kbPressT.clear();
    kbHover = -1; kbLastHover = -2; kbUiShown = false;
    dragSliderSlot = -1;
}

void Menu::EnsureUI() {
    if (uiCreated && (!uiRoot || !IsAlive(uiRoot) || !uiRootTr || !IsAlive(uiRootTr))) {
        Log("UI root lost, recreating");
        DestroyUI();
    }
    if (!uiCreated) {
        // v5.1.2 startup hardening: do not build UGUI/AudioSource objects during the
        // first frames of game boot (early AddComponent/Destroy calls silently failed
        // and produced a text-less, sound-less menu until a manual reloadui).
        // Wait for a short warm-up after Start() and, unless the user already opened
        // the menu, for the local player to be resolved (a reliable "game ready"
        // signal). Mid-session injections pre-create the UI ~1.2s after injection.
        bool warm = realNow >= uiCreateNotBefore;
        bool ready = warm && (open || (playerGO && playerT) || isGeneric);
        if (camT && IsAlive(camT) && ready) CreateUI();
    }
}

void Menu::SyncUiCanvasCamera() {
    if (!uiUseUGUI || !uiCanvas || !cam) return;
    if (!IsAlive(uiCanvas) || !IsAlive(cam)) return;
    if (Canvas_set_worldCamera.valid()) CallI<void>(Canvas_set_worldCamera, uiCanvas, cam);
}

void Menu::HealUiGraphics(const char* reason) {
    if (!uiCreated || !uiRoot) return;
    if (!IsAlive(uiRoot) || !uiRootTr || !IsAlive(uiRootTr)) return;
    ResolveFont();
    SyncUiCanvasCamera();
    if (!uiUseUGUI) return;
    // Re-bind the font (re-tracks the Text with FontUpdateTracker), rebuild all
    // tracked text meshes and dirty every UGUI graphic, then force a canvas update
    // so vertices/material state are regenerated on the current frame.
    if (uiFont && IsAlive(uiFont)) {
        if (Text_set_font.valid()) {
            for (void* t : uiTextComps)
                if (t && IsAlivePinned(t)) CallI<void>(Text_set_font, t, uiFont);
        }
        if (FontUpdate_RebuildForFont.valid()) {
            // Static method taking Font; CallS handles static invoke.
            CallS<void>(FontUpdate_RebuildForFont, uiFont);
        }
    }
    if (Graphic_SetAllDirty.valid()) {
        for (void* t : uiTextComps)
            if (t && IsAlivePinned(t)) CallI<void>(Graphic_SetAllDirty, t);
        for (void* im : uiImageComps)
            if (im && IsAlivePinned(im)) CallI<void>(Graphic_SetAllDirty, im);
    }
    uiDirtyLayout = true;
    uiDirtyText = true;
    uiNextColorRefresh = 0.f;
    SyncUiCanvasCamera();
    if (Canvas_ForceUpdateCanvases.valid()) CallS<void>(Canvas_ForceUpdateCanvases);
    Log("ui self-heal (%s): texts=%zu images=%zu font=%p canvas=%p cam=%p",
        reason ? reason : "?", uiTextComps.size(), uiImageComps.size(), uiFont, uiCanvas, cam);
}

void Menu::RefreshLayout() {
    if (!uiCreated || !uiRoot) return;
    if (!IsAlive(uiRoot)) {
        // The root was destroyed by the game (scene unload etc). Drop every stale
        // UI pointer and let EnsureUI rebuild next tick instead of writing to it.
        Log("RefreshLayout: UI root lost, recreating");
        DestroyUI();
        return;
    }
    int nCats = std::min((int) cats.size(), MAX_CATS);
    if (catIndex < 0) catIndex = 0;
    if (catIndex >= nCats) catIndex = 0;
    const auto& gnames = GroupNames(catIndex);
    int nGroups = (int) gnames.size();
    if (nGroups > 1) {
        if (catGroup[catIndex] < 0) catGroup[catIndex] = 0;
        if (catGroup[catIndex] >= nGroups) catGroup[catIndex] = nGroups - 1;
    } else {
        catGroup[catIndex] = 0;
    }
    if (searchActive && searchEpoch != modCacheEpoch) RefreshSearchHits();
    int nMods = cats.empty() ? 0 : VisibleModCount(catIndex);
    int pages = std::max(1, (nMods + ITEM_SLOTS - 1) / ITEM_SLOTS);
    if (page < 0) page = 0;
    if (page >= pages) page = pages - 1;
    if (!searchActive) catLastPage[catIndex] = page;

    // Dropdown popup validity: close it if the row no longer holds a dropdown mod.
    if (ddOpenSlot >= 0) {
        if (!DropdownMod()) {
            ddOpenSlot = -1;
            ddHoverOpt = -1;
            ddScroll = 0;
        } else {
            ClampDropdownScroll();
        }
    }

    for (int i = 0; i < MAX_CATS; i++) {
        bool vis = i < nCats;
        SetGoActive(catGlow[i].go, vis);
        SetGoActive(catBg[i].go, vis);
        SetGoActive(catAccent[i].go, vis);
        SetGoActive(catNumT[i].go, vis);
        SetGoActive(catT[i].go, vis);
        SetGoActive(catDot[i].go, vis);
    }
    for (int g = 0; g < MAX_GROUPS; g++) {
        bool vis = g < nGroups && nGroups > 1 && !searchActive;
        SetGoActive(grpBg[g].go, vis);
        SetGoActive(grpAccent[g].go, vis);
        SetGoActive(grpT[g].go, vis);
    }
    SetGoActive(searchBg.go, true);
    SetGoActive(searchT.go, true);
    SetGoActive(handheldBg.go, true);
    SetGoActive(handheldT.go, true);
    for (int i = 0; i < ITEM_SLOTS; i++) {
        bool vis = page * ITEM_SLOTS + i < nMods;
        SetGoActive(itemGlow[i].go, vis);
        SetGoActive(itemBg[i].go, vis);
        SetGoActive(itemAccent[i].go, vis);
        SetGoActive(itemT[i].go, vis);
        SetGoActive(itemValBg[i].go, vis);
        SetGoActive(itemValT[i].go, vis);
        if (!vis) {
            SetGoActive(itemFill[i].go, false);
            SetGoActive(itemThumb[i].go, false);
            SetGoActive(itemTrack[i].go, false);
        }
    }
    SetGoActive(footerT.go, showFooter);
    SetGoActive(descBg.go, showDescBar);
    SetGoActive(descAccent.go, showDescBar);
    SetGoActive(descTitleT.go, showDescBar);
    SetGoActive(descT.go, showDescBar);
    SetGoActive(pageTrackBg.go, pages > 1);
    SetGoActive(pageThumbBg.go, pages > 1);
    if (prevT.go && IsAlive(prevT.go)) SetActive(prevT.go, true);
    if (nextT.go && IsAlive(nextT.go)) SetActive(nextT.go, true);
    if (prevBg.go && IsAlive(prevBg.go)) SetActive(prevBg.go, true);
    if (nextBg.go && IsAlive(nextBg.go)) SetActive(nextBg.go, true);
    if (closeT.go && IsAlive(closeT.go)) SetActive(closeT.go, true);
    if (closeBg.go && IsAlive(closeBg.go)) SetActive(closeBg.go, true);
    if (homeBg.go && IsAlive(homeBg.go)) SetActive(homeBg.go, true);
    if (backBg.go && IsAlive(backBg.go)) SetActive(backBg.go, true);
    if (homeT.go && IsAlive(homeT.go)) SetActive(homeT.go, true);
    if (backT.go && IsAlive(backT.go)) SetActive(backT.go, true);

    // Dropdown popup overlay visibility.
    {
        const Mod* ddm = ddOpenSlot >= 0 ? DropdownMod() : nullptr;
        bool ddOpen = ddm != nullptr;
        int ddN = ddm ? (int) ddm->values.size() : 0;
        SetGoActive(ddPanelBg.go, ddOpen);
        SetGoActive(ddTitleBg.go, ddOpen);
        SetGoActive(ddTitleT.go, ddOpen);
        SetGoActive(ddHintT.go, ddOpen);
        bool ddScrollable = ddOpen && ddN > DD_SLOTS;
        SetGoActive(ddScrollTrack.go, ddScrollable);
        SetGoActive(ddScrollThumb.go, ddScrollable);
        for (int j = 0; j < DD_SLOTS; j++) {
            bool vis = ddOpen && (ddScroll + j) < ddN;
            SetGoActive(ddOptBg[j].go, vis);
            SetGoActive(ddOptAccent[j].go, vis);
            SetGoActive(ddOptT[j].go, vis);
        }
    }
    if (kbUiShown) HideNormalContentForKeyboard();
    ResetAnimatedPositions();
    uiDirtyLayout = false;
    uiDirtyText = true;
}

std::string Menu::ModLabel(const Mod& m) {
    if (m.dynLabel) return m.dynLabel();
    if (m.type == ModType::Toggle) return m.label + (m.enabled ? ": ON" : ": OFF");
    if (m.type == ModType::Cycle) {
        std::string v = m.cycleIndex >= 0 && m.cycleIndex < (int) m.values.size() ? m.values[m.cycleIndex] : "?";
        return m.label + ": " + v;
    }
    if (m.type == ModType::Slider) return m.label + ": " + SliderValueText(m);
    return m.label;
}

static std::string ModRowLabel(const Mod& m) {
    std::string s = m.dynLabel ? m.dynLabel() : m.label;
    if (m.favorite) s = "* " + s;
    return s;
}

static std::string ModRowValue(const Mod& m) {
    if (m.dynValue) return m.dynValue();
    if (m.type == ModType::Toggle) return m.enabled ? "ON" : "OFF";
    if (m.type == ModType::Cycle) {
        if (m.cycleIndex >= 0 && m.cycleIndex < (int) m.values.size()) return m.values[m.cycleIndex];
        return "-";
    }
    if (m.type == ModType::Slider) return SliderValueText(m);
    return "RUN";
}

static const char* ModTypeName(const Mod& m) {
    if (m.type == ModType::Toggle) return "TOGGLE";
    if (m.type == ModType::Cycle) return m.IsDropdown() ? "DROPDOWN" : "CYCLE";
    if (m.type == ModType::Slider) return "SLIDER";
    return m.danger ? "DANGEROUS ACTION" : "ACTION";
}

void Menu::RefreshTexts() {
    if (!uiCreated) return;
    int totalMods = 0, activeMods = 0;
    for (auto& c : cats) {
        totalMods += (int) c.mods.size();
        for (auto& m : c.mods) {
            if (m.type == ModType::Toggle && m.enabled) activeMods++;
            else if (m.type == ModType::Cycle && m.cycleIndex > 0) activeMods++;
            else if (m.type == ModType::Slider && std::fabs(m.sliderVal - m.sliderDefault) > 1e-4f) activeMods++;
        }
    }
    std::string gameName = isFg ? "Fearing Gorilla" : (isGt ? "Gorilla Tag" : (isAc ? "Animal Company" :
                           (isTdib ? "The Day It Began" : (isDumb ? "Dumb Fun Sandbox" :
                           (isKord ? "Kord" : "Universal")))));
    std::string sub = gameName + "  |  " + std::to_string(totalMods) + " mods  |  ";
    if (showFps) sub += std::to_string(fpsValue) + " FPS  |  ";
    sub += "v5.1.3";
    SetUiTextString(headerSubT, sub);
    SetUiTextString(headerT, "ME UNIVERSAL");
    SetUiTextString(handheldT, uiAnchorMode >= 3 ? "HANDHELD ON" : "HANDHELD OFF");
    SetUiTextString(activeT, std::to_string(activeMods) + " ACTIVE");
    {
        std::string sl = "SEARCH";
        if (searchActive) {
            std::string q = searchQuery;
            if (q.size() > 12) q = q.substr(0, 11) + "~";
            sl = "SEARCH: " + q;
        }
        SetUiTextString(searchT, sl);
    }

    std::string ntext;
    const auto& topGroups = GroupNames(catIndex);
    bool topTabStrip = topGroups.size() > 1;
    if (pendingBind) {
        ntext = "BIND MODE: aim at your player body and click (Trigger / LMB)";
    } else if (notifications && !notif.empty() && realNow < notifUntil) {
        ntext = notif;
    } else if (showHints && !topTabStrip) {
        ntext = "Trigger / touch: select  |  R-Stick: pages  |  L-Stick: tabs  |  Y (left): open / close  |  Player: " +
                (playerGO && IsAlive(playerGO) ? NameOf(playerGO) : std::string("not set"));
    } else {
        ntext = "";
    }
    SetUiTextString(notifT, ntext);
    SetUiTextString(footerT, std::string(kThemes[themeIdx < THEME_COUNT ? themeIdx : 0].name) + " / " +
                              kStyleNames[uiStyleIdx < UI_STYLE_COUNT ? uiStyleIdx : 0] + "  |  Unity " +
                              unityVer + "  |  " + productName);

    int nCats = std::min((int) cats.size(), MAX_CATS);
    std::string dtitle, dbody;
    bool descOn = showDescBar;
    if (ddOpenSlot >= 0 && DropdownMod()) {
        const Mod* dm = DropdownMod();
        dtitle = std::string("DROPDOWN  /  ") + ModRowLabel(*dm);
        dbody = "Choose a value from the list. Trigger an option to apply it; R-Stick or Up/Down scrolls long lists. Click outside the list or press Back / Home to cancel.";
        if (hoverSlot >= 400 && hoverSlot < 400 + DD_SLOTS) {
            int abs = ddScroll + (hoverSlot - 400);
            if (abs >= 0 && abs < (int) dm->values.size()) {
                dtitle = "SELECT  /  " + dm->values[abs];
                dbody = std::string(abs == dm->cycleIndex ? "Currently selected option. " : "Click to select this option. ") +
                        "Trigger: confirm  |  R-Stick or Up/Down: scroll  |  Click outside / Back: cancel.";
            }
        }
    } else if (hoverSlot >= 0 && hoverSlot < nCats) {
        dtitle = "CATEGORY  /  " + cats[hoverSlot].name;
        const auto& gs = GroupNames(hoverSlot);
        dbody = std::to_string((int) cats[hoverSlot].mods.size()) +
                " mods in this tab" + (gs.size() > 1 ? " across " + std::to_string((int) gs.size()) + " sub-tabs" : "") +
                ". Click to open it. Use the sub-tabs above the list to filter, R-Stick scrolls pages, L-Stick switches tabs.";
    } else if (hoverSlot >= 300 && hoverSlot < 300 + MAX_GROUPS && !cats.empty()) {
        const auto& gs = GroupNames(catIndex);
        int g = hoverSlot - 300;
        if (g < (int) gs.size()) {
            int count = 0;
            if (gs[g] == kFavGroupName) {
                for (const Mod& m : cats[catIndex].mods) if (m.favorite) count++;
            } else if (gs[g] == kRecentGroupName) {
                for (const std::string& id : recentByCat[catIndex]) {
                    for (const Mod& m : cats[catIndex].mods)
                        if (m.id == id) { count++; break; }
                }
            } else {
                for (const Mod& m : cats[catIndex].mods) {
                    const std::string mg = m.group.empty() ? std::string("General") : m.group;
                    if (mg == gs[g]) count++;
                }
            }
            dtitle = "SUB-TAB  /  " + gs[g];
            dbody = std::to_string(count) + " mod(s) in this group. Click to filter this tab to " + gs[g] +
                    ((gs[g] == kFavGroupName)
                         ? ". Press B (right controller) while hovering a mod row to add or remove it from Favorites."
                         : (gs[g] == kRecentGroupName
                                ? ". Recently used mods in this tab, newest first. Press B (right controller) on a row to favorite it."
                                : "."));
        }
    } else if (hoverSlot >= 100 && hoverSlot < 100 + ITEM_SLOTS && !cats.empty()) {
        const Mod* mp = VisibleModAt(catIndex, page * ITEM_SLOTS + (hoverSlot - 100));
        if (mp) {
            const Mod& m = *mp;
            dtitle = std::string(ModTypeName(m)) + "  /  " + ModRowLabel(m);
            if (searchActive) {
                int gi = page * ITEM_SLOTS + (hoverSlot - 100);
                if (gi >= 0 && gi < (int) searchHits.size()) {
                    int ci = searchHits[(size_t) gi].cat;
                    if (ci >= 0 && ci < (int) cats.size())
                        dtitle = "SEARCH  /  " + cats[(size_t) ci].name + "  /  " + ModTypeName(m);
                }
            }
            dbody = ModDesc(m);
            if (m.type == ModType::Slider) dbody += "  (Click or drag along the bar to adjust.)";
            if (m.IsDropdown()) dbody += "  (Click the row to open the option list.)";
        }
    } else if (hoverSlot == 207) {
        dtitle = "OCULUS / HANDHELD MENU";
        bool handOn = uiAnchorMode >= 3;
        std::string holder = uiAnchorMode == 4 ? "right" : "left";
        std::string presser = uiAnchorMode == 4 ? "left" : "right";
        dbody = (handOn
                    ? "Handheld touch mode is ON: the panel follows your " + holder +
                      " hand and your " + presser +
                      " hand presses buttons directly (a small ball marks the exact click point). "
                    : std::string("Handheld touch mode is OFF: the panel is world-locked and the right-hand pointer selects items. "))
                + "Click to switch. In handheld mode, touch a row and hold to drag sliders; move your hand away to release.";
    } else if (hoverSlot == 206) {
        dtitle = searchActive ? "SEARCH  /  " + searchQuery : "SEARCH MODS";
        dbody = "Searches every category by name, description and options. Click to open the on-panel keyboard, type one or more words and press DONE. Home, Back or any category tab exits search.";
    } else if (hoverSlot == 200) {
        dtitle = "PREVIOUS PAGE";
        dbody = "Shows the previous group of mods in this tab. Tip: use the scrollbar, R-Stick or PageUp / UpArrow.";
    } else if (hoverSlot == 201) {
        dtitle = "NEXT PAGE";
        dbody = "Shows the next group of mods in this tab. Tip: use the scrollbar, R-Stick or PageDown / DownArrow.";
    } else if (hoverSlot == 202) {
        dtitle = "CLOSE MENU";
        dbody = "Hides the panel without disabling active mods. Press Y on the left controller (or Y key / F1 / right mouse) to reopen.";
    } else if (hoverSlot == 203) {
        dtitle = "SCROLLBAR";
        dbody = "Drag up or down to jump through pages in this tab. Hover a row to see its description here.";
    } else if (hoverSlot == 204) {
        dtitle = "HOME";
        dbody = "Jumps back to the Main tab, first sub-tab and first page. Your current spot is saved in history so Back returns here.";
    } else if (hoverSlot == 205) {
        dtitle = "BACK";
        dbody = "Returns to the previous tab, sub-tab or page (up to 24 steps of history). Home also saves your spot so Back can return to it.";
    } else if (searchActive) {
        dtitle = "SEARCH  /  " + searchQuery;
        if (searchHits.empty()) {
            dbody = "No mods matched. Tap SEARCH to try different words, or BACK / HOME / a category tab to exit search.";
        } else {
            dbody = std::to_string((int) searchHits.size()) +
                    " matching mod(s). Tap a result to use it; use NEXT / PREV or R-Stick for more pages. "
                    "Tap SEARCH to edit the query, or BACK / HOME / a category tab to exit search.";
        }
    } else {
        dtitle = "ME UNIVERSAL  /  " + (cats.empty() ? std::string("MENU") : cats[catIndex].name);
        dbody = (uiAnchorMode >= 3
                    ? "Touch a category, mod or button with your free hand (the ball marks the click point) to select it. Hold on a slider and move your hand to drag. "
                    : "Point at a category, mod or button to see what it does. Trigger selects and drags sliders. ")
                + std::string("R-Stick scrolls pages, L-Stick switches tabs, Y on the left controller opens / closes.");
    }
    SetUiTextString(descTitleT, descOn ? dtitle : std::string());
    SetUiTextString(descT, descOn ? dbody : std::string());
    bool descVisible = descOn && !kbUiShown;
    SetGoActive(descBg.go, descVisible);
    SetGoActive(descAccent.go, descVisible);
    SetGoActive(descTitleT.go, descVisible);
    SetGoActive(descT.go, descVisible);

    // Sidebar info card doubles as a tips card or a live status summary.
    if (showHints) {
        SetUiTextString(sideInfoT,
                        uiAnchorMode >= 3
                        ? "CONTROLS\n"
                          "Hand Select / drag\n"
                          "R-Stick   Page up / down\n"
                          "L-Stick   Previous / next tab\n"
                          "Y (left)  Open / close menu"
                        : "CONTROLS\n"
                          "Trigger   Select / drag\n"
                          "R-Stick   Page up / down\n"
                          "L-Stick   Previous / next tab\n"
                          "Y (left)  Open / close menu");
    } else {
        SetUiTextString(sideInfoT,
                        "STATUS\n"
                        "Game: " + gameName + "\n"
                        "Active: " + std::to_string(activeMods) + " / " + std::to_string(totalMods) + "\n"
                        "Theme: " + std::string(kThemes[themeIdx < THEME_COUNT ? themeIdx : 0].name) + "\n"
                        "Style: " + std::string(kStyleNames[uiStyleIdx < UI_STYLE_COUNT ? uiStyleIdx : 0]));
    }
    SetUiTextString(catTitleT, "NAVIGATION");
    for (int i = 0; i < nCats; i++) SetUiTextString(catT[i], cats[i].name);

    const auto& gnames = GroupNames(catIndex);
    int nGroups = (int) gnames.size();
    if (nGroups > 1) {
        for (int g = 0; g < MAX_GROUPS && g < nGroups; g++) SetUiTextString(grpT[g], gnames[g]);
    }

    int nMods = cats.empty() ? 0 : VisibleModCount(catIndex);
    int pages = std::max(1, (nMods + ITEM_SLOTS - 1) / ITEM_SLOTS);
    for (int i = 0; i < ITEM_SLOTS; i++) {
        const Mod* mp = cats.empty() ? nullptr : VisibleModAt(catIndex, page * ITEM_SLOTS + i);
        if (mp) {
            std::string lbl = ModRowLabel(*mp);
            if (searchActive) {
                int gi = page * ITEM_SLOTS + i;
                if (gi >= 0 && gi < (int) searchHits.size()) {
                    int ci = searchHits[(size_t) gi].cat;
                    if (ci >= 0 && ci < (int) cats.size())
                        lbl = "[" + cats[(size_t) ci].name + "] " + lbl;
                }
            }
            SetUiTextString(itemT[i], lbl);
            SetUiTextString(itemValT[i], ModRowValue(*mp));
        }
        Rect r = ItemRect(i);
        PositionSliderSlot(i, r.cx(), r.cy(), 1.f);
    }
    if (searchActive)
        SetUiTextString(pageT, std::to_string(nMods) + " RESULTS  |  PAGE " + std::to_string(page + 1) +
                                   " / " + std::to_string(pages));
    else
        SetUiTextString(pageT, "PAGE " + std::to_string(page + 1) + " / " + std::to_string(pages));

    // ---- dropdown popup overlay text
    {
        const Mod* ddm = ddOpenSlot >= 0 ? DropdownMod() : nullptr;
        if (ddm) {
            ClampDropdownScroll();
            int ddN = (int) ddm->values.size();
            int sel = ddm->cycleIndex;
            if (sel < 0) sel = 0;
            if (sel >= ddN) sel = ddN > 0 ? ddN - 1 : 0;
            SetUiTextString(ddTitleT, "SELECT  /  " + ModRowLabel(*ddm) + "  (" + std::to_string(sel + 1) + " / " +
                                          std::to_string(ddN) + ")");
            SetUiTextString(ddHintT, "Trigger: choose an option  |  R-Stick / Up-Down: scroll  |  Click outside: cancel");
            for (int j = 0; j < DD_SLOTS; j++) {
                int abs = ddScroll + j;
                if (abs < ddN) {
                    std::string s = ddm->values[(size_t) abs];
                    if (abs == sel) s = "> " + s;
                    SetUiTextString(ddOptT[j], s);
                } else {
                    SetUiTextString(ddOptT[j], std::string());
                }
            }
        } else {
            SetUiTextString(ddTitleT, std::string());
            SetUiTextString(ddHintT, std::string());
            for (int j = 0; j < DD_SLOTS; j++) SetUiTextString(ddOptT[j], std::string());
        }
    }

    // Scrollbar thumb geometry.
    if (pages > 1) {
        float trackH = kScrollTopY - kScrollBotY;
        float frac = (float) page / (float) (pages - 1);
        float vis = std::max(1.f, (float) ITEM_SLOTS / (float) nMods);
        float thumbH = std::max(28.f, trackH * std::min(1.f, vis));
        float cy = kScrollTopY - thumbH * 0.5f - frac * (trackH - thumbH);
        PositionUiImage(pageThumbBg, 574.f, cy, 14.f, thumbH);
    }
    uiDirtyText = false;
}

void Menu::PositionSliderSlot(int i, float rowX, float rowY, float scale) {
    if (i < 0 || i >= ITEM_SLOTS) return;
    if (!uiCreated || cats.empty() || catIndex < 0 || catIndex >= (int) cats.size()) return;
    const Mod* mp = VisibleModAt(catIndex, page * ITEM_SLOTS + i);
    bool isS = mp && mp->type == ModType::Slider;
    SetGoActive(itemTrack[i].go, isS);
    SetGoActive(itemFill[i].go, isS);
    SetGoActive(itemThumb[i].go, isS);
    if (!isS) return;
    const Mod& m = *mp;
    Rect r = ItemRect(i);
    float rowH = StyleItemH(uiStyleIdx);
    float trackLeft = RowSliderLeft(r), trackRight = RowSliderRight(r);
    float trackW = std::max(1.f, trackRight - trackLeft);
    float trackYOff = rowY - rowH * 0.5f + 6.f;
    float frac = SliderFrac(m);
    float thumbW = 16.f;
    float thumbX = trackLeft + frac * trackW;
    float fillW = std::max(1.f, thumbX - trackLeft);
    PositionUiImage(itemTrack[i], rowX + ((trackLeft + trackRight) * 0.5f - r.cx()), trackYOff, trackW, 6.f);
    PositionUiImage(itemFill[i], rowX + ((trackLeft + 0.5f * fillW) - r.cx()), trackYOff, fillW, 6.f);
    PositionUiImage(itemThumb[i], rowX + (thumbX - r.cx()), trackYOff, thumbW, 20.f);
    ScaleUiImage(itemTrack[i], scale, scale);
    ScaleUiImage(itemFill[i], scale, scale);
    ScaleUiImage(itemThumb[i], scale, scale);
}

// ---- v4.1.2 dropdown selector popup helpers ---------------------------------
const Mod* Menu::DropdownMod() const {
    if (ddOpenSlot < 100 || ddOpenSlot >= 100 + ITEM_SLOTS || cats.empty()) return nullptr;
    if (catIndex < 0 || catIndex >= (int) cats.size()) return nullptr;
    const Mod* m = VisibleModAt(catIndex, page * ITEM_SLOTS + (ddOpenSlot - 100));
    if (!m || !m->IsDropdown() || m->values.empty()) return nullptr;
    return m;
}

Mod* Menu::DropdownMod() {
    return const_cast<Mod*>(static_cast<const Menu*>(this)->DropdownMod());
}

void Menu::ClampDropdownScroll() {
    const Mod* dm = DropdownMod();
    if (!dm) {
        ddScroll = 0;
        return;
    }
    int maxScroll = std::max(0, (int) dm->values.size() - DD_SLOTS);
    if (ddScroll < 0) ddScroll = 0;
    if (ddScroll > maxScroll) ddScroll = maxScroll;
}

void Menu::OpenDropdown(int slot) {
    if (slot < 100 || slot >= 100 + ITEM_SLOTS) return;
    ddOpenSlot = slot;
    ddHoverOpt = -1;
    ddScroll = 0;
    if (const Mod* dm = DropdownMod()) {
        int n = (int) dm->values.size();
        int sel = dm->cycleIndex;
        if (sel < 0) sel = 0;
        if (sel >= n) sel = n > 0 ? n - 1 : 0;
        int maxScroll = std::max(0, n - DD_SLOTS);
        ddScroll = std::max(0, std::min(maxScroll, sel - DD_SLOTS / 2));
    }
    uiDirtyLayout = true;
    uiDirtyText = true;
    uiAnimActive = true;
}

void Menu::CloseDropdown(bool sound) {
    if (ddOpenSlot < 0) return;
    ddOpenSlot = -1;
    ddHoverOpt = -1;
    ddScroll = 0;
    hoverSlot = -1;
    uiDirtyLayout = true;
    uiDirtyText = true;
    if (sound) PlayUiSound(SFX_BACK, 0.8f);
}

void Menu::ScrollDropdown(int delta) {
    if (ddOpenSlot < 0) return;
    const Mod* dm = DropdownMod();
    if (!dm) return;
    int maxScroll = std::max(0, (int) dm->values.size() - DD_SLOTS);
    int ns = ddScroll + delta;
    if (ns < 0) ns = 0;
    if (ns > maxScroll) ns = maxScroll;
    if (ns == ddScroll) return;
    ddScroll = ns;
    uiDirtyLayout = true;
    uiDirtyText = true;
    PlayUiSound(SFX_HOVER, 0.65f);
}

void Menu::SelectDropdownOption(int absIdx) {
    Mod* dm = DropdownMod();
    if (!dm || absIdx < 0 || absIdx >= (int) dm->values.size()) {
        CloseDropdown(true);
        return;
    }
    std::string id = dm->id;
    std::string name = dm->label;
    std::string val = dm->values[(size_t) absIdx];
    bool changed = dm->cycleIndex != absIdx;
    dm->cycleIndex = absIdx;
    ddOpenSlot = -1;
    ddHoverOpt = -1;
    ddScroll = 0;
    if (dm->onCycle) dm->onCycle(absIdx);
    uiDirtyLayout = true;
    uiDirtyText = true;
    uiAnimActive = true;
    PlayUiSound(SFX_CYCLE, 0.9f);
    Haptic(0.32f, 0.03f);
    if (changed) Notify(name + ": " + val, 1.9f);
    else Notify(name + ": " + val + " (already selected)", 1.5f);
    Log("dropdown: %s = '%s' (idx %d)", id.c_str(), val.c_str(), absIdx);
    hoverSlot = -1;
}

void Menu::RefreshColors(bool force) {
    if (!uiCreated) return;
    // v4.3.2: non-forced color refreshes are throttled (~12.5 Hz, ~9 Hz with Reduce Motion).
    // v4.9: rewritten high-contrast visual system. Every row, card and control is
    // opaque (or near-opaque) with pure-white text and a strong focus ring, so the
    // 50%-scale handheld panel stays readable over any game background.
    const float colorPeriod = reduceMotion ? 0.11f : 0.08f;
    if (!force) {
        if (realNow < uiNextColorRefresh) return;
    }
    uiNextColorRefresh = realNow + colorPeriod;
    Color acc = themeAccent, acc2 = themeAccent2;
    float op = uiOpacity;
    int st = uiStyleIdx;
    bool galaxy = IsGalaxyStyle(st);
    bool rounded = st == 2, glass = st == 3, minimal = st == 4, bold = st == 5, neon = st == 6;
    bool compact = st == 7, aurora = st == 8, terminal = st == 9, luxe = st == 10;
    (void) rounded; (void) compact; (void) aurora; (void) luxe;
    float pulse = reduceMotion ? 0.f : std::sin(uiAccentPhase * 2.1f);
    float pulse2 = reduceMotion ? 0.f : std::sin(uiAccentPhase * 3.0f);
    float p1 = 0.5f + 0.5f * pulse, p2 = 0.5f + 0.5f * pulse2;
    float np = (neon && !reduceMotion) ? (0.5f + 0.5f * std::sin(uiAccentPhase * 4.7f)) : 0.f;
    float np2 = (neon && !reduceMotion) ? (0.5f + 0.5f * std::sin(uiAccentPhase * 6.3f)) : 0.f;

    Color accMix = ColLerp(acc, acc2, galaxy ? 0.34f + 0.14f * p2 : 0.28f + 0.12f * p2);
    const Color kWhite(0.985f, 0.995f, 1.0f, 1.f);
    const Color kSoft(0.82f, 0.89f, 1.0f, 1.f);
    const Color kDarkInk(0.022f, 0.030f, 0.062f, 1.f);
    const Color kRowNeutral(0.095f, 0.135f, 0.260f, 1.f);
    const Color kRowHover(0.190f, 0.300f, 0.575f, 1.f);

    // ---- outer halo + panel + sidebar shell --------------------------------
    {
        float ga = minimal ? 0.30f + 0.08f * p1
                 : neon ? 0.42f + 0.22f * np
                 : galaxy ? 0.46f + 0.14f * p2
                 : bold ? 0.48f + 0.10f * p1 : 0.40f + 0.12f * p1;
        Color gc = galaxy ? ColLerp(acc, acc2, 0.30f + 0.25f * p2) : acc;
        SetUiImageColor(glowBg, Color(gc.r, gc.g, gc.b, ga * op), force);
    }
    {
        // Galaxy art is drawn behind the panel; keep it dim so it reads as a
        // subtle backdrop texture rather than competing with UI text.
        Color asciiCol(1.f, 1.f, 1.f, (galaxy && asciiBgOn) ? (0.86f + 0.08f * p2) * op : 0.f);
        SetUiImageColor(asciiBg, asciiCol, force);
    }
    Color panelBase = Color(0.030f + acc.r * 0.010f, 0.043f + acc.g * 0.010f,
                            0.086f + acc.b * 0.016f, 1.f);
    if (minimal) panelBase = Color(0.028f, 0.033f, 0.046f, 1.f);
    else if (bold) panelBase = Color(0.040f + acc.r * 0.040f, 0.050f + acc.g * 0.040f,
                                     0.080f + acc.b * 0.050f, 1.f);
    else if (glass) panelBase = Color(0.042f + acc.r * 0.028f, 0.058f + acc.g * 0.028f,
                                      0.110f + acc.b * 0.038f, 1.f);
    else if (terminal) panelBase = Color(0.018f, 0.044f, 0.034f, 1.f);
    else if (aurora) panelBase = Color(0.028f + acc.r * 0.018f, 0.048f + acc.g * 0.022f,
                                       0.095f + acc.b * 0.025f, 1.f);
    float panelA = galaxy ? (asciiBgOn ? 0.86f : 0.965f)
                  : glass ? 0.94f
                  : minimal ? 0.992f : 0.986f;
    panelBase.a = panelA * op;
    SetUiImageColor(panelBg, panelBase, force);

    Color sideBase = terminal ? Color(0.020f, 0.052f, 0.038f, 1.f)
                   : minimal ? Color(0.040f, 0.046f, 0.062f, 1.f)
                   : Color(0.045f + acc.r * 0.014f, 0.064f + acc.g * 0.014f,
                           0.122f + acc.b * 0.020f, 1.f);
    sideBase.a = (glass ? 0.92f : 0.985f) * op;
    SetUiImageColor(sidebarBg, sideBase, force);

    float saA = galaxy ? (0.90f + 0.08f * p2)
             : minimal ? 0.70f : neon ? (0.72f + 0.26f * np2) : 0.94f;
    Color saCol = galaxy ? ColLerp(acc2, Color(0.60f, 0.88f, 1.0f, 1.f), 0.22f + 0.18f * p1)
                         : ColLerp(acc2, acc, 0.20f);
    SetUiImageColor(sidebarAccent, Color(saCol.r, saCol.g, saCol.b, saA * op), force);

    float tbA = minimal ? 0.76f : neon ? (0.72f + 0.28f * np) : 0.96f;
    Color tbCol = galaxy ? ColLerp(acc, acc2, 0.34f + 0.28f * p2) : ColLerp(acc, acc2, 0.18f);
    SetUiImageColor(topBar, Color(tbCol.r, tbCol.g, tbCol.b, tbA * op), force);

    // ---- sidebar divider + controls/status card -----------------------------
    SetUiImageColor(sideRule, Color(acc.r, acc.g, acc.b, 0.55f * op), force);
    {
        Color card = Color(0.060f + acc.r * 0.018f, 0.086f + acc.g * 0.018f,
                           0.158f + acc.b * 0.026f, 1.f);
        if (minimal) card = Color(0.058f, 0.066f, 0.090f, 1.f);
        else if (terminal) card = Color(0.025f, 0.080f, 0.050f, 1.f);
        card.a = (glass ? 0.88f : 0.97f) * op;
        SetUiImageColor(sideInfoBg, card, force);
    }
    SetUiTextColor(catTitleT, Color(ColLerp(acc2, Color(1.f, 1.f, 1.f, 1.f), 0.35f).r,
                                    ColLerp(acc2, Color(1.f, 1.f, 1.f, 1.f), 0.35f).g,
                                    ColLerp(acc2, Color(1.f, 1.f, 1.f, 1.f), 0.35f).b, op), force);

    // ---- header: brand tile, title/subtitle, chips --------------------------
    {
        Color brandFill = ColLerp(ColScale(accMix, 0.78f), accMix, 0.58f);
        brandFill.a = op;
        SetUiImageColor(brandBg, brandFill, force);
        Color brandInk = ColLuma(brandFill) > 0.50f ? kDarkInk : Color(1.f, 1.f, 1.f, 1.f);
        brandInk.a = op;
        SetUiTextColor(brandT, brandInk, force);

        SetUiTextColor(headerT, Color(kWhite.r, kWhite.g, kWhite.b, op), force);
        SetUiTextColor(headerSubT, Color(kSoft.r, kSoft.g, kSoft.b, 0.96f * op), force);

        bool hasActive = !activeT.last.empty() && activeT.last[0] != '0';
        if (hasActive) {
            SetUiImageColor(activeBg, Color(0.050f, 0.390f, 0.255f, 0.995f * op), force);
            SetUiTextColor(activeT, Color(0.92f, 1.f, 0.95f, op), force);
        } else {
            SetUiImageColor(activeBg, Color(0.115f, 0.165f, 0.310f, 0.97f * op), force);
            SetUiTextColor(activeT, Color(0.80f, 0.88f, 1.f, 0.96f * op), force);
        }
    }

    // ---- toast / notification pill (same slot as the sub-tab strip) ---------
    bool notifToast = pendingBind || (notifications && !notif.empty() && realNow < notifUntil);
    bool notifTabStrip = !cats.empty() && GroupNames(catIndex).size() > 1;
    bool notifHint = !notifToast && showHints && !notifTabStrip;
    if (notifToast) {
        if (pendingBind) {
            SetUiImageColor(notifBg, Color(1.0f, 0.76f, 0.22f, 1.f * op), force);
            SetUiTextColor(notifT, Color(0.060f, 0.040f, 0.010f, op), force);
        } else {
            Color nbg = ColLerp(ColScale(ColLerp(acc, acc2, 0.30f), 0.74f), ColLerp(acc, acc2, 0.30f), 0.56f);
            nbg.a = 0.995f * op;
            SetUiImageColor(notifBg, nbg, force);
            Color nfg = ColLuma(nbg) > 0.50f ? kDarkInk : Color(1.f, 1.f, 1.f, 1.f);
            nfg.a = op;
            SetUiTextColor(notifT, nfg, force);
        }
    } else if (notifHint) {
        SetUiImageColor(notifBg, Color(0.075f, 0.110f, 0.220f, 0.95f * op), force);
        SetUiTextColor(notifT, Color(0.88f, 0.93f, 1.f, 0.96f * op), force);
    } else {
        SetUiImageColor(notifBg, Color(0, 0, 0, 0), force);
        SetUiTextColor(notifT, Color(0, 0, 0, 0), force);
    }

    // ---- description card ----------------------------------------------------
    {
        Color descFill = terminal ? Color(0.024f, 0.072f, 0.048f, 1.f)
                       : minimal ? Color(0.055f, 0.062f, 0.082f, 1.f)
                       : Color(0.055f + acc.r * 0.020f, 0.080f + acc.g * 0.020f,
                               0.152f + acc.b * 0.028f, 1.f);
        descFill.a = (glass ? 0.90f : 0.975f) * op;
        SetUiImageColor(descBg, descFill, force);
        Color da = ColLerp(acc, acc2, 0.35f + 0.18f * p1);
        SetUiImageColor(descAccent, Color(da.r, da.g, da.b, 0.98f * op), force);
        Color dtc = ColLerp(acc2, Color(1.f, 1.f, 1.f, 1.f), 0.38f + 0.10f * p1);
        dtc.a = op;
        SetUiTextColor(descTitleT, dtc, force);
        SetUiTextColor(descT, Color(0.94f, 0.97f, 1.0f, 0.99f * op), force);
        SetUiTextColor(sideInfoT, Color(0.84f, 0.90f, 1.0f, 0.96f * op), force);
    }

    // ---- scrollbar -----------------------------------------------------------
    SetUiImageColor(pageTrackBg, Color(1.f, 1.f, 1.f, 0.14f * op), force);
    {
        Color tc = ColLerp(acc, acc2, 0.28f + 0.20f * p1);
        SetUiImageColor(pageThumbBg, Color(tc.r, tc.g, tc.b, 0.96f * op), force);
    }

    // ---- sidebar category rail ---------------------------------------------
    int nCats = std::min((int) cats.size(), MAX_CATS);
    for (int i = 0; i < nCats; i++) {
        float h = uiHoverT[i], p = uiPressT[i];
        bool sel = i == catIndex;
        bool hasActive = false;
        for (const Mod& m : cats[i].mods) {
            if ((m.type == ModType::Toggle && m.enabled) || (m.type == ModType::Cycle && m.cycleIndex > 0)) {
                hasActive = true;
                break;
            }
        }
        Color unselBase = Color(0.100f, 0.140f, 0.260f, 1.f);
        Color unselHover = ColLerp(Color(0.190f, 0.290f, 0.555f, 1.f), acc, 0.18f);
        if (minimal) { unselBase = Color(0.095f, 0.110f, 0.150f, 1.f); unselHover = Color(0.170f, 0.205f, 0.290f, 1.f); }
        else if (terminal) { unselBase = Color(0.035f, 0.090f, 0.058f, 1.f); unselHover = Color(0.070f, 0.190f, 0.115f, 1.f); }
        Color selBase = ColLerp(ColScale(accMix, 0.72f), accMix, 0.55f);
        if (minimal) selBase = ColLerp(Color(0.155f, 0.185f, 0.270f, 1.f), acc, 0.28f);
        else if (terminal) selBase = Color(0.040f, 0.300f, 0.165f, 1.f);
        else if (bold) selBase = ColLerp(ColScale(accMix, 0.82f), accMix, 0.66f);
        Color selHover = ColLerp(selBase, Color(1.f, 1.f, 1.f, 1.f), 0.15f);
        Color base = sel ? selBase : unselBase;
        Color hov = sel ? selHover : unselHover;
        Color c = ColLerp(base, hov, h);
        if (p > 0.f) c = ColLerp(c, ColScale(c, 0.62f), p * 0.65f);
        c.a = (glass ? 0.95f : 0.99f) * op;
        SetUiImageColor(catBg[i], c, force);

        Color glowC = ColLerp(acc, acc2, 0.35f + 0.20f * p1);
        float glowA = sel ? (0.68f + 0.14f * p2) : (h * 0.40f);
        if (p > 0.f) glowA += p * 0.12f;
        SetUiImageColor(catGlow[i], Color(glowC.r, glowC.g, glowC.b, glowA * op), force);

        Color gca = sel ? ColLerp(acc2, Color(1.f, 1.f, 1.f, 1.f), 0.40f)
                        : ColLerp(acc, acc2, 0.35f);
        float caA = sel ? 0.98f : (0.42f + 0.58f * h);
        if (minimal && !sel) caA = 0.28f + 0.62f * h;
        SetUiImageColor(catAccent[i], Color(gca.r, gca.g, gca.b, caA * op), force);

        Color ink = ColLuma(c) > 0.50f ? kDarkInk : Color(1.f, 1.f, 1.f, 1.f);
        SetUiTextColor(catNumT[i], sel ? Color(ink.r, ink.g, ink.b, 0.94f * op)
                                       : Color(0.66f, 0.78f, 1.f, (0.80f + 0.18f * h) * op), force);
        SetUiTextColor(catT[i], sel ? Color(ink.r, ink.g, ink.b, op)
                                    : Color(0.95f, 0.97f, 1.f, (0.95f + 0.05f * h) * op), force);

        Color dotC;
        float dotA;
        if (sel) {
            dotC = ink;
            dotA = 0.90f;
        } else if (hasActive) {
            dotC = Color(0.36f, 1.0f, 0.62f, 1.f);
            dotA = 0.92f + 0.08f * p2;
        } else {
            dotC = Color(0.60f, 0.72f, 1.0f, 1.f);
            dotA = 0.35f + 0.35f * h;
        }
        SetUiImageColor(catDot[i], Color(dotC.r, dotC.g, dotC.b, dotA * op), force);
    }

    // ---- sub-tab strip (per-category mod groups) ----------------------------
    {
        const auto& gnames = GroupNames(catIndex);
        int nGroups = (int) gnames.size();
        int selG = catGroup[catIndex];
        for (int g = 0; g < MAX_GROUPS; g++) {
            bool active = nGroups > 1 && g < nGroups && g == selG;
            bool vis = nGroups > 1 && g < nGroups;
            if (!vis) {
                SetUiImageColor(grpBg[g], Color(0, 0, 0, 0), force);
                SetUiImageColor(grpAccent[g], Color(0, 0, 0, 0), force);
                SetUiTextColor(grpT[g], Color(0, 0, 0, 0), force);
                continue;
            }
            float h = uiGrpHoverT[g], p = uiGrpPressT[g];
            Color base, hov;
            if (active) {
                base = ColLerp(ColScale(accMix, 0.80f), accMix, 0.62f);
                if (minimal) base = ColLerp(Color(0.17f, 0.20f, 0.29f, 1.f), acc, 0.30f);
                else if (terminal) base = Color(0.045f, 0.330f, 0.180f, 1.f);
                else if (bold) base = ColLerp(ColScale(accMix, 0.88f), accMix, 0.72f);
                hov = ColLerp(base, Color(1.f, 1.f, 1.f, 1.f), 0.16f);
            } else {
                base = Color(0.110f, 0.160f, 0.310f, 1.f);
                hov = ColLerp(Color(0.200f, 0.310f, 0.580f, 1.f), acc, 0.18f);
                if (minimal) { base = Color(0.095f, 0.112f, 0.155f, 1.f); hov = Color(0.175f, 0.210f, 0.300f, 1.f); }
                else if (terminal) { base = Color(0.038f, 0.095f, 0.062f, 1.f); hov = Color(0.070f, 0.190f, 0.115f, 1.f); }
            }
            Color c = ColLerp(base, hov, h);
            if (p > 0.f) c = ColLerp(c, ColScale(c, 0.60f), p * 0.65f);
            c.a = 0.995f * op;
            SetUiImageColor(grpBg[g], c, force);

            Color gacc = active ? ColLerp(acc2, Color(1.f, 1.f, 1.f, 1.f), 0.55f)
                                : ColLerp(acc, acc2, 0.35f);
            float acA = active ? 1.f : (0.45f + 0.55f * h);
            SetUiImageColor(grpAccent[g], Color(gacc.r, gacc.g, gacc.b, acA * op), force);

            Color tc = active ? (ColLuma(c) > 0.50f ? kDarkInk : Color(1.f, 1.f, 1.f, 1.f))
                              : Color(0.95f, 0.97f, 1.f, (0.95f + 0.05f * h) * op);
            tc.a = op;
            SetUiTextColor(grpT[g], tc, force);
        }
    }

    // ---- content rows --------------------------------------------------------
    for (int i = 0; i < ITEM_SLOTS; i++) {
        const Mod* mp = VisibleModAt(catIndex, page * ITEM_SLOTS + i);
        if (!mp) continue;
        const Mod& m = *mp;
        int ai = MAX_CATS + i;
        float h = uiHoverT[ai], p = uiPressT[ai], fl = uiFlashT[i];
        if (ddOpenSlot == 100 + i) h = std::max(h, 0.85f);
        bool on = m.type == ModType::Toggle && m.enabled;
        bool isSlider = m.type == ModType::Slider;
        bool cyc = m.type == ModType::Cycle && m.cycleIndex > 0;
        bool activeKind = on || cyc;

        Color base = kRowNeutral, hov = kRowHover;
        if (on) { base = Color(0.055f, 0.315f, 0.235f, 1.f); hov = Color(0.075f, 0.475f, 0.355f, 1.f); }
        else if (isSlider) { base = Color(0.105f, 0.160f, 0.385f, 1.f); hov = Color(0.185f, 0.285f, 0.620f, 1.f); }
        else if (cyc) { base = Color(0.145f, 0.220f, 0.520f, 1.f); hov = Color(0.235f, 0.355f, 0.760f, 1.f); }
        else if (m.danger) { base = Color(0.430f, 0.085f, 0.130f, 1.f); hov = Color(0.690f, 0.150f, 0.215f, 1.f); }

        if (minimal) {
            base = ColLerp(base, Color(0.075f, 0.090f, 0.125f, 1.f), 0.52f);
            hov = ColLerp(hov, Color(0.165f, 0.205f, 0.295f, 1.f), 0.46f);
        } else if (glass) {
            base = ColLerp(base, Color(0.085f, 0.125f, 0.215f, 1.f), 0.18f);
        } else if (bold) {
            base = ColLerp(base, acc, 0.12f);
            hov = ColLerp(hov, acc2, 0.12f);
        } else if (neon) {
            base = ColLerp(base, acc, 0.04f + 0.07f * np);
            hov = ColLerp(hov, acc, 0.14f + 0.16f * np);
        } else if (terminal) {
            base = ColLerp(base, Color(0.025f, 0.100f, 0.055f, 1.f), 0.22f);
        }
        if (i % 2 == 1) base = ColLerp(base, Color(1.f, 1.f, 1.f, 1.f), 0.025f);

        Color c = ColLerp(base, hov, h);
        if (p > 0.f) c = ColLerp(c, ColScale(c, 0.66f), p * 0.65f);
        c.a = (glass ? 0.955f : 0.995f) * op;
        SetUiImageColor(itemBg[i], c, force);

        // Strong focus ring behind the hovered/touched/active row. At 50% handheld
        // scale this is the main cue for "which mod will I press?".
        Color glowC = m.danger ? Color(1.f, 0.38f, 0.42f, 1.f)
                    : on ? Color(0.36f, 1.f, 0.76f, 1.f)
                    : (isSlider || cyc) ? ColLerp(acc, acc2, 0.35f + 0.20f * p1)
                    : ColLerp(acc, acc2, 0.20f + 0.18f * p1);
        float glowA = h * 0.80f + fl * 0.52f + p * 0.26f;
        if (activeKind || isSlider) glowA = std::max(glowA, 0.18f + 0.05f * p1);
        if (galaxy && !(activeKind || isSlider || h > 0.01f || fl > 0.01f)) glowA = 0.f;
        SetUiImageColor(itemGlow[i], Color(glowC.r, glowC.g, glowC.b, std::min(1.f, glowA) * op), force);

        Color barCol = m.danger ? Color(1.0f, 0.42f, 0.45f, 1.f)
                     : on ? Color(0.36f, 1.0f, 0.76f, 1.f)
                     : isSlider ? ColLerp(acc2, Color(0.55f, 0.92f, 1.f, 1.f), 0.35f)
                     : cyc ? ColLerp(acc, Color(0.50f, 0.90f, 1.f, 1.f), 0.40f)
                     : ColLerp(acc2, acc, 0.45f + 0.20f * p1);
        float barA = (m.danger || activeKind || isSlider) ? 1.0f : (0.58f + 0.42f * h);
        if (minimal) barA = (m.danger || activeKind || isSlider) ? 0.96f : (0.42f + 0.58f * h);
        SetUiImageColor(itemAccent[i], Color(barCol.r, barCol.g, barCol.b, barA * op), force);

        // Right-hand value / state pill: semantic, bright and opaque.
        Color pill;
        if (m.type == ModType::Toggle) {
            pill = on ? Color(0.045f, 0.400f, 0.270f, 1.f) : Color(0.145f, 0.205f, 0.375f, 1.f);
        } else if (m.type == ModType::Cycle) {
            bool strong = cyc || m.IsDropdown();
            pill = strong ? ColLerp(Color(0.180f, 0.300f, 0.680f, 1.f), acc, 0.18f)
                          : Color(0.130f, 0.190f, 0.380f, 1.f);
        } else if (m.type == ModType::Slider) {
            pill = Color(0.160f, 0.250f, 0.560f, 1.f);
        } else {
            pill = m.danger ? Color(0.550f, 0.120f, 0.160f, 1.f) : Color(0.160f, 0.255f, 0.500f, 1.f);
        }
        if (h > 0.f) pill = ColLerp(pill, Color(1.f, 1.f, 1.f, 1.f), h * 0.10f);
        if (p > 0.f) pill = ColLerp(pill, ColScale(pill, 0.62f), p * 0.50f);
        pill.a = (glass ? 0.96f : 0.995f) * op;
        SetUiImageColor(itemValBg[i], pill, force);

        Color vtc = ColLuma(pill) > 0.50f ? kDarkInk : Color(1.f, 1.f, 1.f, 1.f);
        vtc.a = op;
        SetUiTextColor(itemValT[i], vtc, force);

        // Main label: pure white on opaque rows, warm white for danger rows.
        Color tc = m.danger ? Color(1.f, 0.91f, 0.89f, 1.f)
                 : on ? Color(0.92f, 1.f, 0.95f, 1.f)
                 : kWhite;
        if (p > 0.f) tc = ColLerp(tc, ColScale(tc, 0.82f), p * 0.40f);
        tc.a = op;
        SetUiTextColor(itemT[i], tc, force);

        if (isSlider) {
            Color trackC = Color(1.f, 1.f, 1.f, (0.20f + 0.08f * h) * op);
            SetUiImageColor(itemTrack[i], trackC, force);
            Color fc = ColLerp(acc, acc2, 0.25f + 0.25f * p1);
            fc.a = (glass ? 0.90f : 1.f) * op;
            SetUiImageColor(itemFill[i], fc, force);
            Color thc = ColLerp(Color(1.f, 1.f, 1.f, 1.f), acc, 0.14f);
            thc.a = 1.f * op;
            SetUiImageColor(itemThumb[i], thc, force);
        }
    }

    // ---- bottom navigation + close + handheld buttons -----------------------
    auto btnColor = [&](int ai, Color base, Color hov) {
        float h = uiHoverT[ai], p = uiPressT[ai];
        if (minimal) {
            base = ColLerp(base, Color(0.085f, 0.100f, 0.140f, 1.f), 0.55f);
            hov = ColLerp(hov, Color(0.170f, 0.205f, 0.295f, 1.f), 0.50f);
        } else if (galaxy) {
            base = ColLerp(base, Color(0.060f, 0.090f, 0.205f, 1.f), 0.16f);
            hov = ColLerp(hov, acc, 0.16f);
        } else if (neon) {
            hov = ColLerp(hov, acc2, 0.16f + 0.14f * np);
        } else if (terminal) {
            base = ColLerp(base, Color(0.030f, 0.090f, 0.058f, 1.f), 0.35f);
            hov = ColLerp(hov, Color(0.070f, 0.220f, 0.130f, 1.f), 0.35f);
        }
        Color c = ColLerp(base, hov, h);
        if (p > 0.f) c = ColLerp(c, ColScale(c, 0.62f), p * 0.70f);
        c.a = 0.995f * op;
        return c;
    };
    Color btnBase(0.115f, 0.165f, 0.320f, 1.f), btnHover(0.225f, 0.345f, 0.660f, 1.f);
    Color dangerBase(0.490f, 0.090f, 0.140f, 1.f), dangerHover(0.750f, 0.160f, 0.240f, 1.f);
    int bPrev = MAX_CATS + ITEM_SLOTS, bNext = bPrev + 1, bClose = bPrev + 2;
    int bHome = bPrev + 3, bBack = bPrev + 4, bHandheld = bPrev + 5, bSearch = bPrev + 6;
    bool handheldOn = uiAnchorMode >= 3;
    SetUiImageColor(prevBg, btnColor(bPrev, btnBase, btnHover), force);
    SetUiImageColor(nextBg, btnColor(bNext, btnBase, btnHover), force);
    SetUiImageColor(closeBg, btnColor(bClose, dangerBase, dangerHover), force);
    SetUiImageColor(homeBg, btnColor(bHome, btnBase, btnHover), force);
    SetUiImageColor(backBg, btnColor(bBack, btnBase, btnHover), force);
    {
        Color onBase(0.050f, 0.360f, 0.250f, 1.f), onHover(0.075f, 0.510f, 0.365f, 1.f);
        Color hc = btnColor(bHandheld, handheldOn ? onBase : btnBase, handheldOn ? onHover : btnHover);
        SetUiImageColor(handheldBg, hc, force);
    }
    {
        bool searchHot = searchActive || searchTyping;
        Color sBase = searchHot ? Color(0.060f, 0.360f, 0.300f, 1.f) : Color(0.115f, 0.210f, 0.400f, 1.f);
        Color sHover = searchHot ? Color(0.090f, 0.510f, 0.420f, 1.f) : Color(0.230f, 0.400f, 0.700f, 1.f);
        SetUiImageColor(searchBg, btnColor(bSearch, sBase, sHover), force);
        SetUiTextColor(searchT, searchHot ? Color(0.95f, 1.f, 1.f, op)
                                          : Color(0.90f, 0.96f, 1.f, 0.99f * op), force);
    }
    SetUiTextColor(prevT, Color(kWhite.r, kWhite.g, kWhite.b, op), force);
    SetUiTextColor(nextT, Color(kWhite.r, kWhite.g, kWhite.b, op), force);
    SetUiTextColor(closeT, Color(1.f, 1.f, 1.f, op), force);
    SetUiTextColor(homeT, Color(kWhite.r, kWhite.g, kWhite.b, op), force);
    SetUiTextColor(backT, Color(kWhite.r, kWhite.g, kWhite.b, op), force);
    SetUiTextColor(handheldT, handheldOn ? Color(0.92f, 1.f, 0.95f, op)
                                         : Color(0.86f, 0.92f, 1.f, 0.98f * op), force);
    SetUiTextColor(pageT, Color(0.95f, 0.98f, 1.f, 0.98f * op), force);
    SetUiTextColor(footerT, Color(0.76f, 0.85f, 1.0f, 0.92f * op), force);

    // ---- dropdown popup overlay ---------------------------------------------
    if (ddOpenSlot >= 0) {
        const Mod* dm = DropdownMod();
        if (dm) {
            int ddN = (int) dm->values.size();
            int sel = dm->cycleIndex;
            Color pcol = terminal ? Color(0.018f, 0.055f, 0.038f, 0.995f * op)
                        : minimal ? Color(0.040f, 0.046f, 0.064f, 0.995f * op)
                        : Color(0.050f + acc.r * 0.020f, 0.072f + acc.g * 0.020f,
                                0.140f + acc.b * 0.028f, 0.995f * op);
            SetUiImageColor(ddPanelBg, pcol, force);
            Color tbg = ColLerp(ColScale(accMix, 0.76f), accMix, 0.54f);
            tbg.a = 0.995f * op;
            SetUiImageColor(ddTitleBg, tbg, force);
            Color ttc = ColLuma(tbg) > 0.50f ? kDarkInk : Color(1.f, 1.f, 1.f, 1.f);
            ttc.a = op;
            SetUiTextColor(ddTitleT, ttc, force);
            SetUiTextColor(ddHintT, Color(0.80f, 0.88f, 1.f, 0.92f * op), force);
            for (int j = 0; j < DD_SLOTS; j++) {
                int abs = ddScroll + j;
                bool vis = abs < ddN;
                bool selected = vis && abs == sel;
                bool hovered = vis && ddHoverOpt == abs;
                Color base = selected ? Color(0.050f, 0.340f, 0.265f, 1.f)
                                      : Color(0.115f, 0.170f, 0.325f, 1.f);
                Color hov = ColLerp(Color(0.220f, 0.345f, 0.650f, 1.f), acc, 0.16f);
                Color c = hovered ? ColLerp(base, hov, 0.86f) : base;
                c.a = 0.995f * op;
                SetUiImageColor(ddOptBg[j], c, force);
                Color ac = selected ? Color(0.36f, 1.0f, 0.76f, 1.f) : ColLerp(acc, acc2, 0.35f + 0.20f * p1);
                float acA = selected ? 1.f : (hovered ? 0.95f : 0.50f);
                SetUiImageColor(ddOptAccent[j], Color(ac.r, ac.g, ac.b, acA * op), force);
                Color tc = selected ? Color(0.93f, 1.f, 0.96f, op)
                                    : Color(0.97f, 0.985f, 1.f, op);
                SetUiTextColor(ddOptT[j], tc, force);
            }
            if (ddN > DD_SLOTS) {
                SetUiImageColor(ddScrollTrack, Color(1.f, 1.f, 1.f, 0.14f * op), force);
                Color stc = ColLerp(acc, acc2, 0.30f + 0.25f * p1);
                SetUiImageColor(ddScrollThumb, Color(stc.r, stc.g, stc.b, 0.95f * op), force);
            }
        }
    }
}

int Menu::HitTestUI(float px, float py) const {
    // Modal dropdown popup: options + close button are clickable, anything else cancels it.
    if (ddOpenSlot >= 0) {
        if (const Mod* dm = DropdownMod()) {
            if (CloseRect().contains(px, py)) return 202;
            int ddN = (int) dm->values.size();
            for (int j = 0; j < DD_SLOTS && ddScroll + j < ddN; j++)
                if (DdOptionRect(j).contains(px, py)) return 400 + j;
            return 399;
        }
    }
    int nCats = std::min((int) cats.size(), MAX_CATS);
    if (!cats.empty() && catIndex >= 0 && catIndex < (int) cats.size() && !searchActive) {
        const auto& gnames = GroupNames(catIndex);
        int nGroups = (int) gnames.size();
        if (nGroups > 1) {
            for (int g = 0; g < nGroups && g < MAX_GROUPS; g++)
                if (GroupTabRect(g, nGroups).contains(px, py)) return 300 + g;
        }
    }
    for (int i = 0; i < nCats; i++)
        if (CatRect(i).contains(px, py)) return i;
    if (HandheldRect().contains(px, py)) return 207;
    if (SearchRect().contains(px, py)) return 206;
    if (PrevRect().contains(px, py)) return 200;
    if (NextRect().contains(px, py)) return 201;
    if (CloseRect().contains(px, py)) return 202;
    if (HomeRect().contains(px, py)) return 204;
    if (BackRect().contains(px, py)) return 205;
    int nMods = cats.empty() ? 0 : VisibleModCount(catIndex);
    int pages = std::max(1, (nMods + ITEM_SLOTS - 1) / ITEM_SLOTS);
    if (pages > 1 && ScrollTrackRect().contains(px, py)) return 203;
    for (int i = 0; i < ITEM_SLOTS && page * ITEM_SLOTS + i < nMods; i++)
        if (ItemRect(i).contains(px, py)) return 100 + i;
    return -1;
}

void Menu::SetCategory(int idx) {
    int nCats = std::min((int) cats.size(), MAX_CATS);
    if (idx < 0 || idx >= nCats) return;
    if (ddOpenSlot >= 0) CloseDropdown(false);
    bool wasSearch = searchActive;
    if (wasSearch) ExitSearch();
    if (catIndex == idx) {
        if (wasSearch) { uiDirtyLayout = true; uiDirtyText = true; }
        PlayUiSound(SFX_CLICK, 0.7f);
        return;
    }
    PushNavHistory();
    if (catIndex >= 0 && catIndex < MAX_CATS) catLastPage[catIndex] = page;
    catIndex = idx;
    int nMods = VisibleModCount(catIndex);
    int pages = std::max(1, (nMods + ITEM_SLOTS - 1) / ITEM_SLOTS);
    int want = (idx >= 0 && idx < MAX_CATS) ? catLastPage[idx] : 0;
    if (want < 0) want = 0;
    if (want >= pages) want = pages - 1;
    page = want;
    uiCatPulse = 1.f;
    uiPageSlide = 1.f;
    uiPageBounce = 1.f;
    uiPageDir = 1;
    hoverSlot = -1;
    dragSliderSlot = -1;
    uiDirtyLayout = true;
    uiDirtyText = true;
    uiFadeT = 1.f;
    PlayUiSound(SFX_TAB, 0.9f);
}

void Menu::SetGroup(int g) {
    if (cats.empty() || catIndex < 0 || catIndex >= (int) cats.size()) return;
    const auto& gnames = GroupNames(catIndex);
    int nGroups = (int) gnames.size();
    if (nGroups <= 1 || g < 0 || g >= nGroups) return;
    if (searchActive) ExitSearch();
    if (ddOpenSlot >= 0) CloseDropdown(false);
    if (catGroup[catIndex] == g) { PlayUiSound(SFX_CLICK, 0.7f); return; }
    PushNavHistory();
    catGroup[catIndex] = g;
    page = 0;
    uiPageSlide = 1.f;
    uiPageBounce = 1.f;
    uiPageDir = 1;
    hoverSlot = -1;
    dragSliderSlot = -1;
    for (int i = 0; i < MAX_GROUPS; i++) { uiGrpHoverT[i] = 0.f; uiGrpPressT[i] = 0.f; }
    uiDirtyLayout = true;
    uiDirtyText = true;
    uiFadeT = 1.f;
    PlayUiSound(SFX_TAB, 0.8f);
}

void Menu::SetPage(int p, int dir) {
    if (cats.empty()) return;
    int nMods = VisibleModCount(catIndex);
    int pages = std::max(1, (nMods + ITEM_SLOTS - 1) / ITEM_SLOTS);
    if (pages <= 1) return;
    if (ddOpenSlot >= 0) CloseDropdown(false);
    p %= pages;
    if (p < 0) p += pages;
    if (p == page) return;
    PushNavHistory();
    if (dir == 0) dir = (p > page) ? 1 : -1;
    page = p;
    uiPageSlide = 1.f;
    uiPageBounce = 1.f;
    uiPageDir = dir;
    dragSliderSlot = -1;
    uiDirtyLayout = true;
    uiDirtyText = true;
    uiFadeT = 1.f;
    PlayUiSound(dir < 0 ? SFX_BACK : SFX_PAGE);
}

// ---- v4.1 navigation history for the bottom-left HOME / BACK buttons -------------
void Menu::PushNavHistory() {
    if (navNoPush || cats.empty() || catIndex < 0 || catIndex >= (int) cats.size()) return;
    int g = (catIndex < MAX_CATS) ? catGroup[catIndex] : 0;
    if (navHistCount > 0) {
        const NavEntry& l = navHist[navHistCount - 1];
        if (l.cat == catIndex && l.page == page && l.group == g) return;
    }
    if (navHistCount >= 24) {
        for (int i = 1; i < 24; i++) navHist[i - 1] = navHist[i];
        navHistCount = 23;
    }
    navHist[navHistCount++] = NavEntry{catIndex, page, g};
}

void Menu::NavHome() {
    if (cats.empty()) return;
    if (ddOpenSlot >= 0) CloseDropdown(false);
    bool wasSearch = searchActive;
    if (wasSearch) ExitSearch();
    bool atHome = catIndex == 0 && page == 0 && catGroup[0] == 0;
    if (atHome) {
        PlayUiSound(SFX_CLICK, 0.8f);
        Notify(wasSearch ? "Search closed" : "Already at Home (Main tab)", 1.3f);
        return;
    }
    PushNavHistory();
    bool old = navNoPush;
    navNoPush = true;
    if (catIndex != 0) SetCategory(0);
    catGroup[0] = 0;
    page = 0;
    catLastPage[0] = 0;
    navNoPush = old;
    hoverSlot = -1;
    dragSliderSlot = -1;
    uiPageSlide = 1.f;
    uiPageDir = -1;
    uiPageBounce = 1.f;
    uiFadeT = 1.f;
    uiDirtyLayout = true;
    uiDirtyText = true;
    PlayUiSound(SFX_TAB, 0.85f);
    Notify("Home: Main tab", 1.4f);
}

void Menu::NavBack() {
    if (cats.empty()) return;
    if (ddOpenSlot >= 0) { CloseDropdown(false); return; }
    if (searchActive) {
        ExitSearch();
        hoverSlot = -1;
        dragSliderSlot = -1;
        PlayUiSound(SFX_BACK, 0.9f);
        Notify("Search closed", 1.4f);
        return;
    }
    if (navHistCount <= 0) {
        PlayUiSound(SFX_ERROR, 0.7f);
        Notify("Back: no previous location yet", 1.5f);
        return;
    }
    NavEntry e = navHist[--navHistCount];
    int nCats = std::min((int) cats.size(), MAX_CATS);
    if (nCats <= 0) return;
    if (e.cat < 0 || e.cat >= nCats) e.cat = 0;
    bool old = navNoPush;
    navNoPush = true;
    if (e.cat != catIndex) SetCategory(e.cat);
    const auto& gs = GroupNames(catIndex);
    int ng = (int) gs.size();
    int g = (ng > 1 && e.group >= 0 && e.group < ng) ? e.group : 0;
    if (catGroup[catIndex] != g) {
        if (ng > 1) SetGroup(g);
        else catGroup[catIndex] = 0;
    }
    int nMods = VisibleModCount(catIndex);
    int pages = std::max(1, (nMods + ITEM_SLOTS - 1) / ITEM_SLOTS);
    int pg = e.page;
    if (pg < 0) pg = 0;
    if (pg >= pages) pg = pages - 1;
    if (pg != page) SetPage(pg, -1);
    else page = pg;
    if (catIndex >= 0 && catIndex < MAX_CATS) catLastPage[catIndex] = page;
    navNoPush = old;
    hoverSlot = -1;
    dragSliderSlot = -1;
    uiPageSlide = 1.f;
    uiPageDir = -1;
    uiPageBounce = 1.f;
    uiFadeT = 1.f;
    uiDirtyLayout = true;
    uiDirtyText = true;
    PlayUiSound(SFX_BACK, 0.9f);
    Notify("Back: " + cats[catIndex].name, 1.4f);
}

void Menu::ScrubPageFromY(float py, bool finish) {
    if (cats.empty()) return;
    int nMods = VisibleModCount(catIndex);
    int pages = std::max(1, (nMods + ITEM_SLOTS - 1) / ITEM_SLOTS);
    if (pages <= 1) return;
    float trackH = kScrollTopY - kScrollBotY;
    float vis = std::max(1.f, (float) ITEM_SLOTS / (float) std::max(1, nMods));
    float th = std::max(28.f, trackH * std::min(1.f, vis));
    float centerY = py - pageBarDragOffset;
    float frac = (kScrollTopY - th * 0.5f - centerY) / std::max(1.f, trackH - th);
    if (frac < 0.f) frac = 0.f;
    if (frac > 1.f) frac = 1.f;
    int p = (int) std::floor(frac * (float) (pages - 1) + 0.5f);
    if (p < 0) p = 0;
    if (p >= pages) p = pages - 1;
    if (p != page) {
        uiPageDir = p > page ? 1 : -1;
        page = p;
        uiPageSlide = 0.55f;
        uiDirtyLayout = true;
        uiDirtyText = true;
    }
    if (finish) {
        PlayUiSound(SFX_PAGE);
        Notify("Page " + std::to_string(page + 1) + " / " + std::to_string(pages), 1.2f);
    }
}

void Menu::SetSliderValue(Mod& m, float v, bool notifyChange) {
    if (m.type != ModType::Slider) return;
    if (v < m.sliderMin) v = m.sliderMin;
    if (v > m.sliderMax) v = m.sliderMax;
    if (m.sliderStep > 1e-6f) {
        float steps = std::round((v - m.sliderMin) / m.sliderStep);
        v = m.sliderMin + steps * m.sliderStep;
        if (v < m.sliderMin) v = m.sliderMin;
        if (v > m.sliderMax) v = m.sliderMax;
    }
    if (std::fabs(v - m.sliderVal) < 1e-5f) return;
    m.sliderVal = v;
    if (m.onSlide) m.onSlide(v);
    uiDirtyText = true;
    uiAnimActive = true;
    if (notifyChange) {
        PlayUiSound(SFX_CYCLE, 0.7f);
        Haptic(0.3f, 0.025f);
        Notify(ModLabel(m), 1.3f);
    }
}

void Menu::HandleSlotClick(int slot) {
    int ai = AnimIndexForSlot(slot);
    if (ai >= 0 && ai < ANIM_SLOTS) uiPressT[ai] = 1.f;
    uiNextColorRefresh = 0.f; // interactions refresh colours immediately
    if (uiHaptics) Haptic(0.22f, 0.02f);
    uiAnimActive = true;
    dragSliderSlot = -1;
    if (slot == 206) {
        OpenSearchKeyboard();
        return;
    }
    if (slot == 207) {
        bool on = uiAnchorMode >= 3;
        SetUiAnchor(on ? 0 : 3);
        PlayUiSound(on ? SFX_OFF : SFX_ON);
        Notify(on ? "Handheld menu: OFF (world lock)" : "Handheld menu: ON (left hand, touch)", 2.f);
        return;
    }
    if (slot == 399) {
        CloseDropdown(true);
        return;
    }
    if (slot >= 400 && slot < 400 + DD_SLOTS) {
        int abs = ddScroll + (slot - 400);
        SelectDropdownOption(abs);
        return;
    }
    if (slot >= 0 && slot < MAX_CATS) {
        SetCategory(slot);
        return;
    }
    if (slot >= 300 && slot < 300 + MAX_GROUPS) {
        int g = slot - 300;
        if (g >= 0 && g < MAX_GROUPS) uiGrpPressT[g] = 1.f;
        SetGroup(g);
        return;
    }
    if (slot >= 100 && slot < 100 + ITEM_SLOTS) {
        int i = slot - 100;
        if (!cats.empty()) {
            Mod* mp = VisibleModAt(catIndex, page * ITEM_SLOTS + i);
            if (!mp) return;
            Mod& m = *mp;
            if (m.IsDropdown()) {
                OpenDropdown(slot);
                uiFlashT[i] = 1.f;
                uiCatPulse = std::max(uiCatPulse, 0.35f);
                PlayUiSound(SFX_CLICK, 0.85f);
                return;
            }
            ActivateMod(m);
            uiCatPulse = std::max(uiCatPulse, 0.35f);
            uiFlashT[i] = 1.f;
            uiDirtyText = true;
            if (m.type == ModType::Toggle) PlayUiSound(m.enabled ? SFX_ON : SFX_OFF);
            else if (m.type == ModType::Cycle) {
                if (m.id == "theme") PlayUiSound(SFX_THEME);
                else PlayUiSound(SFX_CYCLE);
            } else if (m.type == ModType::Slider) {
                PlayUiSound(SFX_SLIDER, 0.9f);
            } else {
                if (m.id == "close") PlayUiSound(SFX_CLOSE);
                else if (m.id == "panic") PlayUiSound(SFX_ERROR, 0.9f);
                else if (m.id == "resetall") PlayUiSound(SFX_OFF, 0.9f);
                else if (m.id == "reloadui" || m.id == "recenter") PlayUiSound(SFX_THEME, 0.8f);
                else PlayUiSound(SFX_ACTION);
            }
        }
        return;
    }
    if (slot == 200) {
        int before = page;
        SetPage(page - 1, -1);
        if (page != before) uiPageBounce = 1.f;
    } else if (slot == 201) {
        int before = page;
        SetPage(page + 1, 1);
        if (page != before) uiPageBounce = 1.f;
    } else if (slot == 202) {
        if (ddOpenSlot >= 0) CloseDropdown(false);
        open = false;
        uiOpenTarget = 0.f;
        uiAnimActive = true;
        uiDirtyText = true;
        PlayUiSound(SFX_CLOSE);
    } else if (slot == 203) {
        dragSliderSlot = 203;
        pageBarDragOffset = 0.f;
    } else if (slot == 204) {
        NavHome();
    } else if (slot == 205) {
        NavBack();
    }
}

bool Menu::MenuPointerLocal(Vector3& outPx, bool& inside) {
    inside = false;
    if (!uiRootTr || !input.hasRay) return false;
    Ray r = input.ray;
    Vector3 lo = InverseTransformPoint(uiRootTr, r.origin);
    Vector3 lt = InverseTransformPoint(uiRootTr, r.origin + r.direction * 10.f);
    Vector3 ld = lt - lo;
    if (std::fabs(ld.z) < 1e-9f) return false;
    float t = (-kPointerPlaneZ - lo.z) / ld.z;
    if (t < 0.f || t > 1.f) return false;
    Vector3 p = lo + ld * t;
    outPx = p;
    inside = std::fabs(p.x) <= PANEL_W * 0.5f && std::fabs(p.y) <= PANEL_H * 0.5f;
    return true;
}

void Menu::ResetHandTouch() {
    uiTouchHand = nullptr;
    uiTouchNextScan = 0.f;
    // Brief grace window after a reset/open so a hand already hovering over
    // where the panel appears cannot fire an accidental click on the first frame.
    uiTouchNextAt = realNow + 0.15f;
    uiTouchDown = false;
    uiTouchEdge = false;
    uiTouchPressFired = false;
    uiTouchBlocked = false;
    uiTouchRigHand = nullptr;
    uiTouchPointValid = false;
    // v4.9.3: drop the handheld pose lock / follow filter so a fresh open re-anchors.
    hhLocked = false;
    hhRelockAt = 0.f;
    hhSmoothValid = false;
}

// The handheld panel follows one hand; the other hand presses its front face.
// Local panel coordinates use the same pixel space as the UGUI elements, so the
// free hand's tracked transform position drives HitTestUI directly without a ray.
bool Menu::HandTouchLocal(Vector3& outPx, bool& inside) {
    inside = false;
    uiTouchEdge = false;
    uiTouchPointValid = false;
    if (!uiRootTr || !IsAlive(uiRootTr) || uiAnchorMode < 3) return false;
    // When the panel is held in the left hand (mode 3), the free hand is the right one.
    bool rightFree = uiAnchorMode != 4;
    if (!uiTouchHand || !IsAlive(uiTouchHand) || realNow >= uiTouchNextScan) {
        uiTouchNextScan = realNow + 0.4f;
        void* prevPoint = uiTouchRigHand;
        uiTouchHand = FindHandTransform(rightFree);
        uiTouchRigHand = nullptr;
        // v5.1.2: use the visible gorilla hand transform from the local rig when available.
        // The index fingertip bone could jump/jitter while grabbing or animating; the hand
        // transform gives a stable click point and keeps the ball on the hand.
        if (isGt && gtRigCls) {
            void* rig = GtLocalRig();
            if (rig && IsAlive(rig)) {
                void* rh = GetInstObject(rig, gtRigCls, rightFree ? "rightHandTransform" : "leftHandTransform");
                if (rh && IsAlive(rh)) uiTouchRigHand = rh;
            }
        }
        if (uiTouchRigHand != prevPoint) {
            if (uiTouchRigHand)
                Log("handheld click point: rig %s hand %s (%p)", rightFree ? "right" : "left",
                    NameOf(CompGameObject(uiTouchRigHand)).c_str(), uiTouchRigHand);
            else
                Log("handheld click point: using tracked %s hand transform (%p)", rightFree ? "right" : "left", uiTouchHand);
        }
    }
    if (uiTouchRigHand && (!IsPlausibleObject(uiTouchRigHand) || !IsAlive(uiTouchRigHand))) {
        uiTouchRigHand = nullptr;
        uiTouchNextScan = 0.f; // re-resolve the hand transform immediately
    }
    if (uiTouchHand && !IsAlive(uiTouchHand)) {
        uiTouchHand = nullptr;
        uiTouchNextScan = 0.f;
    }
    if (!uiTouchRigHand && !uiTouchHand) return false;

    // Gorilla Tag: click point = visible gorilla hand transform (rig hand when resolved).
    // Other games / missing rig: fall back to the tracked hand transform.
    void* pointTr = uiTouchRigHand ? uiTouchRigHand : uiTouchHand;
    Vector3 pointWorld = GetPosition(pointTr);
    // v5.1.3: nudge the visible touch ball / click point slightly forward along the view
    // direction (toward the panel) so it floats just in front of the hand mesh instead of
    // sitting inside the hand. The eye-ray hit test and panel press thresholds use this
    // same point, so hover and clicks stay aligned with the visible ball.
    if (camT && IsAlive(camT)) {
        pointWorld = pointWorld + GetForward(camT) * 0.06f;
    }
    uiTouchPoint = pointWorld;
    uiTouchPointValid = true;

    Vector3 lp = InverseTransformPoint(uiRootTr, pointWorld);
    // v4.9.3: hit-test where the visible ball appears to cover the panel from the eye,
    // not its orthographic projection. At contact (zM ~ 0) the two coincide; while
    // approaching from the front the highlight stays under the ball's visual footprint
    // instead of lagging toward the panel centre from depth parallax.
    float hx = lp.x, hy = lp.y;
    bool projected = false;
    if (camT && IsAlive(camT)) {
        Vector3 cl = InverseTransformPoint(uiRootTr, GetPosition(camT));
        float den = lp.z - cl.z;
        if (den > 1e-3f || den < -1e-3f) {
            float tt = -cl.z / den;
            if (tt > 0.2f && tt < 5.f) {
                hx = cl.x + (lp.x - cl.x) * tt;
                hy = cl.y + (lp.y - cl.y) * tt;
                projected = true;
            }
        }
    }
    outPx = Vector3(projected ? hx : lp.x, projected ? hy : lp.y, lp.z);
    float scale = uiRootScaleApplied > 1e-7f ? uiRootScaleApplied
                  : (uiBaseScale > 1e-7f ? uiBaseScale : BASE_SCALE);
    float zM = lp.z * scale; // negative = viewer/front side of the panel
    bool inBounds = std::fabs(outPx.x) <= PANEL_W * 0.5f + 12.f &&
                    std::fabs(outPx.y) <= PANEL_H * 0.5f + 12.f;

    // v4.9.3: touch state machine.
    //  - A press only starts when the fingertip comes in from the FRONT of the panel
    //    (within ~3 cm in front of the face). Once down it stays latched even if the
    //    finger pushes deep through the panel plane, so pulling the finger back out
    //    after a deep push can never fire a second click on the same button.
    //  - Releasing requires pulling back ~6 cm in front of the panel (hysteresis).
    //  - If the fingertip sits behind the panel without a press, presses are blocked
    //    until it has been pulled back out in front.
    bool wasDown = uiTouchDown;
    bool down;
    if (wasDown) {
        down = inBounds && zM > -0.058f && zM < 0.25f;
    } else {
        down = inBounds && !uiTouchBlocked && zM > -0.030f && zM < 0.045f;
        if (down && realNow < uiTouchNextAt) down = false;
    }
    if (!down) {
        // Update the behind-the-panel guard only while not pressed.
        if (zM > 0.015f) uiTouchBlocked = true;
        else if (zM < -0.058f) uiTouchBlocked = false;
        uiTouchPressFired = false;
        if (wasDown) uiTouchNextAt = realNow + 0.08f;
    }
    // Hover (highlight / description / slider drag) while close to the panel. It stays
    // active while pressed even if the finger pushed through the panel plane.
    inside = inBounds && zM > -0.20f && (zM < 0.045f || down);
    uiTouchEdge = down && !wasDown;
    uiTouchDown = down;
    return true;
}

void Menu::EnsurePointerDot() {
    if (pointerDotGo && !IsAlive(pointerDotGo)) {
        pointerDotGo = nullptr;
        pointerDotRend = nullptr;
        pointerDotMat = nullptr;
        pointerDotActive = false;
        pointerDotPosValid = false;
        pointerDotColValid = false;
        pointerDotScale = -1.f;
    }
    if (pointerDotGo) return;
    void* go = CreatePrimitive(0);
    if (!go) return;
    if (Obj_set_name.valid()) CallI<void>(Obj_set_name, go, NewStringRaw("IIUni_Pointer"));
    DontDestroyOnLoad(go);
    PinOverlayHandle(go);
    void* col = GOGetComponent(go, cCollider);
    if (col) Destroy(col);
    void* t = GOTransform(go);
    if (t) SetLocalScale(t, Vector3(0.022f, 0.022f, 0.022f));
    pointerDotGo = go;
    pointerDotRend = GOGetComponent(go, cRenderer);
    PinOverlayHandle(pointerDotRend);
    pointerDotMat = AssignOverlayMaterial(pointerDotRend, Color(1.f, 0.55f, 0.3f, 1.f));
    PinOverlayHandle(pointerDotMat);
    pointerDotActive = false;
    pointerDotPosValid = false;
    pointerDotColValid = false;
    pointerDotScale = 0.022f;
    SetActive(go, false);
}

void Menu::EnsurePointerLine() {
    if (pointerLineGo && !IsAlive(pointerLineGo)) {
        pointerLineGo = nullptr;
        pointerLineLr = nullptr;
        pointerLineMat = nullptr;
        pointerLineActive = false;
        pointerLinePosValid = false;
        pointerLineColValid = false;
    }
    if (pointerLineGo) return;
    void* mat = CreateLineMaterial();
    if (!mat) return;
    void* go = CreatePrimitive(0);
    if (!go) return;
    if (Obj_set_name.valid()) CallI<void>(Obj_set_name, go, NewStringRaw("IIUni_PointerLine"));
    DontDestroyOnLoad(go);
    PinOverlayHandle(go);
    PinOverlayHandle(mat);
    void* col = GOGetComponent(go, cCollider);
    if (col) Destroy(col);
    void* rend = GOGetComponent(go, cRenderer);
    if (rend) Destroy(rend);
    void* lr = AddComponent(go, cLineRenderer);
    if (!lr) { Destroy(go); return; }
    CallI<void>(LR_set_useWorldSpace, lr, true);
    CallI<void>(LR_set_positionCount, lr, 2);
    CallI<void>(LR_set_startWidth, lr, 0.008f);
    CallI<void>(LR_set_endWidth, lr, 0.003f);
    CallI<void>(LR_set_material, lr, mat);
    PinOverlayHandle(lr);
    pointerLineGo = go;
    pointerLineLr = lr;
    pointerLineMat = mat;
    pointerLineActive = false;
    pointerLinePosValid = false;
    pointerLineColValid = false;
    SetActive(go, false);
}

void Menu::UpdatePointerLine(Vector3 from, Vector3 to, bool visible, Color c) {
    if (pointerLineGo && !IsAlive(pointerLineGo)) {
        pointerLineGo = nullptr;
        pointerLineLr = nullptr;
        pointerLineMat = nullptr;
        pointerLineActive = false;
        pointerLinePosValid = false;
        pointerLineColValid = false;
    }
    if (!visible) {
        if (pointerLineActive && pointerLineGo) {
            SetActive(pointerLineGo, false);
            pointerLineActive = false;
        }
        return;
    }
    EnsurePointerLine();
    if (!pointerLineGo || !pointerLineLr) return;
    if (!pointerLineActive) {
        SetActive(pointerLineGo, true);
        pointerLineActive = true;
        pointerLinePosValid = false;
        pointerLineColValid = false;
    }
    // v4.3.2: skip unchanged LineRenderer writes (positionCount is set once at creation).
    if (!pointerLinePosValid || !Near3(from, pointerLineP0) || !Near3(to, pointerLineP1)) {
        CallI<void>(LR_SetPosition, pointerLineLr, 0, from);
        CallI<void>(LR_SetPosition, pointerLineLr, 1, to);
        pointerLineP0 = from;
        pointerLineP1 = to;
        pointerLinePosValid = true;
    }
    if (!pointerLineColValid || !SameColor(pointerLineCol, c)) {
        Color c0(c.r, c.g, c.b, c.a * 0.22f);
        CallI<void>(LR_set_startColor, pointerLineLr, c0);
        CallI<void>(LR_set_endColor, pointerLineLr, c);
        if (pointerLineMat && IsAlive(pointerLineMat)) SetMatColor(pointerLineMat, c);
        pointerLineCol = c;
        pointerLineColValid = true;
    }
}

void Menu::UpdatePointerDot(Vector3 worldPos, bool visible, Color c) {
    if (pointerDotGo && !IsAlive(pointerDotGo)) {
        pointerDotGo = nullptr;
        pointerDotRend = nullptr;
        pointerDotMat = nullptr;
        pointerDotActive = false;
        pointerDotPosValid = false;
        pointerDotColValid = false;
        pointerDotScale = -1.f;
    }
    if (!input.xrActive && !pointerDotGo) return;
    if (!visible) {
        if (pointerDotActive && pointerDotGo) {
            SetActive(pointerDotGo, false);
            pointerDotActive = false;
        }
        return;
    }
    EnsurePointerDot();
    if (!pointerDotGo) return;
    if (!pointerDotActive) {
        SetActive(pointerDotGo, true);
        pointerDotActive = true;
    }
    // v4.3.2: only touch the transform / material when the pointer actually moved or changed colour.
    if (!pointerDotPosValid || !Near3(pointerDotPos, worldPos)) {
        void* t = GOTransform(pointerDotGo);
        if (t) SetPosition(t, worldPos);
        pointerDotPos = worldPos;
        pointerDotPosValid = true;
    }
    if (!pointerDotColValid || !SameColor(pointerDotCol, c)) {
        if (pointerDotMat && IsAlive(pointerDotMat)) SetMatColor(pointerDotMat, c);
        else if (pointerDotRend) SetRendererColor(pointerDotRend, c);
        pointerDotCol = c;
        pointerDotColValid = true;
    }
}

void Menu::ApplyTheme(int idx) {
    if (idx < 0 || idx >= THEME_COUNT) idx = 0;
    themeIdx = idx;
    themeAccent = kThemes[idx].a;
    themeAccent2 = kThemes[idx].b;
    if (uiCreated) {
        RefreshColors(true);
        uiDirtyText = true;
    }
}

void Menu::ApplyUiStyle(int idx) {
    if (idx < 0 || idx >= UI_STYLE_COUNT) idx = 0;
    uiStyleIdx = idx;
    int st = idx;
    bool galaxy = IsGalaxyStyle(st);
    bool rounded = StyleUsesRounded(st);
    void* sprite = rounded ? GetRoundedSprite() : nullptr;
    // Galaxy uses a big 18px-radius rounded look (ppu 0.78) for pills/cards. The other
    // rounded styles keep the radii verified in v3.2: Rounded 1.0, Glass 0.90, Neon 0.85, Compact 1.15.
    float ppu = st == 0 ? 0.78f : (st == 2 ? 1.0f : (st == 3 ? 0.90f : (st == 6 ? 0.85f :
                (st == 7 ? 1.15f : (st == 8 ? 0.86f : (st == 10 ? 0.92f : 1.0f))))));
    auto slice = [&](UiImage& im) {
        if (rounded) SetImageSliced(im, sprite, ppu);
        else SetImageSliced(im, nullptr, 0.f);
    };
    slice(glowBg);
    slice(panelBg);
    slice(sidebarBg);
    slice(notifBg);
    slice(brandBg);
    slice(activeBg);
    slice(handheldBg);
    slice(searchBg);
    slice(descBg);
    slice(sideInfoBg);
    slice(pageThumbBg);
    slice(prevBg);
    slice(nextBg);
    slice(closeBg);
    slice(homeBg);
    slice(backBg);
    for (int i = 0; i < MAX_CATS; i++) {
        slice(catGlow[i]);
        slice(catBg[i]);
        if (catAccent[i].img) {
            if (galaxy) SetImageSliced(catAccent[i], sprite, ppu);
            else SetImageSliced(catAccent[i], nullptr, 0.f);
        }
    }
    for (int i = 0; i < ITEM_SLOTS; i++) {
        slice(itemGlow[i]);
        slice(itemBg[i]);
        slice(itemValBg[i]);
        slice(itemFill[i]);
        slice(itemThumb[i]);
        if (itemAccent[i].img) {
            if (galaxy) SetImageSliced(itemAccent[i], sprite, ppu);
            else SetImageSliced(itemAccent[i], nullptr, 0.f);
        }
    }
    if (topBar.rt) {
        float topH = st == 5 ? 8.f : (st == 4 ? 2.f : (st == 7 ? 3.f : (st == 8 ? 5.f : (st == 9 ? 2.f :
                     (st == 10 ? 6.f : (st == 0 ? 3.f : 4.f))))));
        PositionUiImage(topBar, 138.f, 327.f, 844.f, topH);
    }
    if (sidebarBg.rt) {
        PositionUiImage(sidebarBg, kSidebarCx, 0.f, kSidebarW, PANEL_H - 28.f);
    }
    if (sidebarAccent.rt) {
        float sw = st == 5 ? 8.f : (st == 4 ? 2.f : (st == 3 ? 3.f : (st == 8 ? 5.f : (st == 9 ? 2.f :
                   (st == 10 ? 6.f : 4.f)))));
        PositionUiImage(sidebarAccent, -578.f + sw * 0.5f, 0.f, sw, 724.f);
    }
    RefreshAsciiVisibility();
    if (uiRootTr && IsAlive(uiRootTr)) ApplyUiScale();
    uiDirtyLayout = true;
    uiDirtyText = true;
    if (uiCreated) {
        RefreshLayout();
        RefreshColors(true);
        if (started) Notify(std::string("Menu Style: ") + kStyleNames[idx], 1.6f);
    }
    Log("ui style: %s (idx=%d rounded=%d galaxy=%d ascii=%d ppu=%.2f sprite=%p)", kStyleNames[idx], idx,
        rounded ? 1 : 0, galaxy ? 1 : 0, (galaxy && asciiBgOn && asciiReady) ? 1 : 0, ppu, sprite);
}

std::string Menu::ThemeName(int idx) const {
    if (idx < 0 || idx >= THEME_COUNT) return "Galaxy";
    return kThemes[idx].name;
}

std::string Menu::StyleName(int idx) const {
    if (idx < 0 || idx >= UI_STYLE_COUNT) return "Galaxy";
    return kStyleNames[idx];
}

Color Menu::Accent(float a) const { Color c = themeAccent; c.a = a; return c; }
Color Menu::Accent2(float a) const { Color c = themeAccent2; c.a = a; return c; }

// ---------------------------------------------------------------------------
// Procedural UI sound effects (synthesized AudioClips, zero bundled assets)
// ---------------------------------------------------------------------------
static void SfxAddTone(std::vector<float>& buf, int sr, float start, float dur, float f0, float f1,
                       float vol, float harm, float decay) {
    int s0 = (int) (start * (float) sr);
    int n = (int) (dur * (float) sr);
    if (s0 < 0) s0 = 0;
    if (s0 + n > (int) buf.size()) n = (int) buf.size() - s0;
    if (n <= 0) return;
    double phase = 0.0;
    const double kTwoPi = 6.283185307179586;
    for (int i = 0; i < n; i++) {
        float u = (float) i / (float) n;
        float t = (float) i / (float) sr;
        float f = f0 + (f1 - f0) * u;
        phase += kTwoPi * (double) f / (double) sr;
        float env = std::pow(1.f - u, decay);
        float att = std::min(1.f, t * 180.f);
        float w = (float) std::sin(phase) + harm * (float) std::sin(phase * 2.0) +
                  0.28f * harm * (float) std::sin(phase * 3.0);
        buf[s0 + i] += vol * env * att * w;
    }
}

static void SfxAddNoise(std::vector<float>& buf, int sr, float start, float dur, float vol, float decay,
                        unsigned seed) {
    int s0 = (int) (start * (float) sr);
    int n = (int) (dur * (float) sr);
    if (s0 < 0) s0 = 0;
    if (s0 + n > (int) buf.size()) n = (int) buf.size() - s0;
    if (n <= 0) return;
    unsigned s = seed ? seed : 1u;
    float lp = 0.f;
    for (int i = 0; i < n; i++) {
        s = s * 1664525u + 1013904223u;
        float white = (float) ((s >> 8) & 0xFFFF) / 32768.f - 1.f;
        lp += (white - lp) * 0.16f;
        float u = (float) i / (float) n;
        float env = std::pow(1.f - u, decay);
        float att = std::min(1.f, (float) i / (float) sr * 220.f);
        buf[s0 + i] += vol * env * att * lp * 2.2f;
    }
}

void Menu::InitUiSounds() {
    // The SFX object lives in the active scene. A scene unload destroys it, which used to leave
    // stale managed pointers in uiSfxGo/uiSfxSource; IsAlive() on that reused GC memory could
    // report true and then SetPitch/PlayOneShot crashed inside libunity (Kord). Keep the wrappers
    // GC-rooted, persist the object with DontDestroyOnLoad, and rebuild cleanly if it ever dies.
    //
    // v5.1.2: use a plain empty GameObject + AddComponent(AudioSource) (no CreatePrimitive or
    // Destroy calls, which could silently fail during early boot and leak a broken object),
    // and replace the permanent init latch with a throttled retry that keeps already-built
    // clips. Missing text/sound on first boot now self-recovers without reloadui.
    if (uiSfxGo && !IsAlive(uiSfxGo)) {
        if (uiSfxSourceHandle) SafeGcHandleFree(uiSfxSourceHandle);
        if (uiSfxGoHandle) SafeGcHandleFree(uiSfxGoHandle);
        uiSfxSourceHandle = 0;
        uiSfxGoHandle = 0;
        uiSfxSource = nullptr;
        uiSfxGo = nullptr;
        uiSoundOk = false;
    } else if (uiSfxSource && !IsAlive(uiSfxSource)) {
        if (uiSfxGo && IsAlive(uiSfxGo)) Destroy(uiSfxGo);
        if (uiSfxSourceHandle) SafeGcHandleFree(uiSfxSourceHandle);
        if (uiSfxGoHandle) SafeGcHandleFree(uiSfxGoHandle);
        uiSfxSourceHandle = 0;
        uiSfxGoHandle = 0;
        uiSfxSource = nullptr;
        uiSfxGo = nullptr;
        uiSoundOk = false;
    }
    if (uiSoundOk && uiSfxSource && (uiSfxSourceHandle ? IsAlivePinned(uiSfxSource) : IsAlive(uiSfxSource))) return;
    if (realNow < uiSoundNextTry) return;
    uiSoundNextTry = realNow + 1.0f;
    if (!cAudioSource || !cAudioClip || !AC_Create.valid() || !AC_SetData.valid() || !AS_PlayOneShot.valid()) {
        Log("ui sfx unavailable (srcCls=%p clipCls=%p create=%d setData=%d oneShot=%d)",
            cAudioSource, cAudioClip, AC_Create.valid() ? 1 : 0, AC_SetData.valid() ? 1 : 0,
            AS_PlayOneShot.valid() ? 1 : 0);
        return;
    }
    void* go = uiSfxGo;
    void* src = uiSfxSource;
    if (!go || !src || !(uiSfxSourceHandle ? IsAlivePinned(src) : IsAlive(src))) {
        if (go && IsAlive(go)) Destroy(go);
        if (uiSfxSourceHandle) SafeGcHandleFree(uiSfxSourceHandle);
        if (uiSfxGoHandle) SafeGcHandleFree(uiSfxGoHandle);
        uiSfxSourceHandle = 0;
        uiSfxGoHandle = 0;
        uiSfxGo = nullptr;
        uiSfxSource = nullptr;
        go = CreateEmptyGameObject("IIUni_Sfx");
        if (!go) { Log("ui sfx: CreateEmptyGameObject failed"); return; }
        src = AddComponent(go, cAudioSource);
        if (!src) { Destroy(go); Log("ui sfx: AddComponent(AudioSource) failed"); return; }
        if (Obj_DontDestroyOnLoad.valid()) CallS<void>(Obj_DontDestroyOnLoad, go);
        if (AS_set_playOnAwake.valid()) CallI<void>(AS_set_playOnAwake, src, false);
        if (AS_set_spatialBlend.valid()) CallI<void>(AS_set_spatialBlend, src, 0.f);
        if (AS_set_loop.valid()) CallI<void>(AS_set_loop, src, false);
        if (AS_set_volume.valid()) CallI<void>(AS_set_volume, src, 1.f);
        if (AS_set_priority.valid()) CallI<void>(AS_set_priority, src, 0);
        uiSfxGo = go;
        uiSfxSource = src;
        if (UR::api.gchandle_new) {
            uiSfxGoHandle = UR::api.gchandle_new(go, true);
            uiSfxSourceHandle = UR::api.gchandle_new(src, true);
        }
    }

    const int sr = 44100;
    static const float kDur[SFX_COUNT] = {
        0.20f, 0.17f, 0.045f, 0.07f, 0.17f, 0.16f, 0.07f, 0.11f, 0.22f, 0.20f, 0.17f, 0.10f,
        0.09f, 0.035f, 0.12f, 0.50f
    };
    int made = 0;
    for (int c = 0; c < SFX_COUNT; c++) {
        if (uiSfxClips[c] && (uiSfxClipHandles[c] ? IsAlivePinned(uiSfxClips[c]) : IsAlive(uiSfxClips[c]))) {
            made++;
            continue;
        }
        if (uiSfxClips[c] || uiSfxClipHandles[c]) {
            if (uiSfxClipHandles[c]) SafeGcHandleFree(uiSfxClipHandles[c]);
            uiSfxClipHandles[c] = 0;
            uiSfxClips[c] = nullptr;
        }
        int n = (int) (kDur[c] * (float) sr);
        std::vector<float> buf((size_t) n, 0.f);
        switch (c) {
            case SFX_OPEN:
                SfxAddTone(buf, sr, 0.f, 0.19f, 420.f, 980.f, 0.34f, 0.25f, 1.7f);
                SfxAddTone(buf, sr, 0.05f, 0.12f, 980.f, 1320.f, 0.18f, 0.2f, 1.9f);
                break;
            case SFX_CLOSE:
                SfxAddTone(buf, sr, 0.f, 0.17f, 780.f, 320.f, 0.32f, 0.25f, 1.6f);
                break;
            case SFX_HOVER:
                SfxAddTone(buf, sr, 0.f, 0.045f, 1500.f, 1700.f, 0.17f, 0.12f, 2.2f);
                break;
            case SFX_CLICK:
                SfxAddTone(buf, sr, 0.f, 0.065f, 720.f, 520.f, 0.30f, 0.35f, 2.0f);
                break;
            case SFX_ON:
                SfxAddTone(buf, sr, 0.f, 0.075f, 660.f, 680.f, 0.26f, 0.30f, 1.8f);
                SfxAddTone(buf, sr, 0.055f, 0.11f, 990.f, 1180.f, 0.26f, 0.25f, 1.8f);
                break;
            case SFX_OFF:
                SfxAddTone(buf, sr, 0.f, 0.075f, 880.f, 800.f, 0.26f, 0.25f, 1.8f);
                SfxAddTone(buf, sr, 0.055f, 0.10f, 500.f, 300.f, 0.26f, 0.20f, 1.8f);
                break;
            case SFX_CYCLE:
                SfxAddTone(buf, sr, 0.f, 0.07f, 1100.f, 1400.f, 0.26f, 0.25f, 1.9f);
                break;
            case SFX_PAGE:
                SfxAddNoise(buf, sr, 0.f, 0.10f, 0.34f, 1.7f, 0x51u + (unsigned) tickCount);
                SfxAddTone(buf, sr, 0.f, 0.08f, 520.f, 760.f, 0.18f, 0.18f, 2.1f);
                break;
            case SFX_THEME:
                SfxAddTone(buf, sr, 0.00f, 0.06f, 523.f, 523.f, 0.24f, 0.3f, 2.0f);
                SfxAddTone(buf, sr, 0.045f, 0.06f, 659.f, 659.f, 0.24f, 0.3f, 2.0f);
                SfxAddTone(buf, sr, 0.09f, 0.06f, 784.f, 784.f, 0.24f, 0.3f, 2.0f);
                SfxAddTone(buf, sr, 0.135f, 0.085f, 1046.f, 1046.f, 0.26f, 0.25f, 1.8f);
                break;
            case SFX_NOTIFY:
                SfxAddTone(buf, sr, 0.f, 0.075f, 880.f, 880.f, 0.22f, 0.28f, 1.8f);
                SfxAddTone(buf, sr, 0.07f, 0.125f, 1320.f, 1320.f, 0.24f, 0.22f, 1.7f);
                break;
            case SFX_ERROR:
                SfxAddTone(buf, sr, 0.f, 0.17f, 185.f, 140.f, 0.30f, 0.55f, 1.3f);
                break;
            case SFX_ACTION:
                SfxAddTone(buf, sr, 0.f, 0.095f, 500.f, 1200.f, 0.28f, 0.22f, 1.9f);
                SfxAddTone(buf, sr, 0.06f, 0.045f, 1400.f, 1600.f, 0.16f, 0.2f, 2.0f);
                break;
            case SFX_TAB:
                SfxAddTone(buf, sr, 0.f, 0.055f, 620.f, 760.f, 0.24f, 0.22f, 1.9f);
                SfxAddTone(buf, sr, 0.035f, 0.06f, 900.f, 1040.f, 0.18f, 0.18f, 1.9f);
                break;
            case SFX_SLIDER:
                SfxAddTone(buf, sr, 0.f, 0.032f, 1280.f, 1420.f, 0.16f, 0.10f, 2.2f);
                break;
            case SFX_BACK:
                SfxAddTone(buf, sr, 0.f, 0.075f, 720.f, 620.f, 0.24f, 0.22f, 1.9f);
                SfxAddTone(buf, sr, 0.045f, 0.08f, 520.f, 380.f, 0.22f, 0.18f, 1.8f);
                break;
            case SFX_STARTUP:
                SfxAddTone(buf, sr, 0.00f, 0.12f, 523.f, 523.f, 0.22f, 0.25f, 1.8f);
                SfxAddTone(buf, sr, 0.09f, 0.12f, 659.f, 659.f, 0.22f, 0.25f, 1.8f);
                SfxAddTone(buf, sr, 0.18f, 0.12f, 784.f, 784.f, 0.22f, 0.25f, 1.8f);
                SfxAddTone(buf, sr, 0.27f, 0.22f, 1046.f, 1046.f, 0.26f, 0.22f, 1.6f);
                SfxAddTone(buf, sr, 0.34f, 0.15f, 1568.f, 1568.f, 0.12f, 0.15f, 1.9f);
                break;
            default:
                SfxAddTone(buf, sr, 0.f, 0.095f, 500.f, 1200.f, 0.28f, 0.22f, 1.9f);
                SfxAddTone(buf, sr, 0.06f, 0.045f, 1400.f, 1600.f, 0.16f, 0.2f, 2.0f);
                break;
        }
        for (float& v : buf) {
            if (v > 0.92f) v = 0.92f;
            if (v < -0.92f) v = -0.92f;
        }
        void* arr = NewFloatArray(buf);
        if (!arr) continue;
        char nm[32];
        snprintf(nm, sizeof(nm), "ii_sfx_%d", c);
        void* clip = CallS<void*>(AC_Create, NewStringRaw(nm), n, 1, sr, false);
        if (!clip) continue;
        bool ok = CallI<bool>(AC_SetData, clip, arr, 0);
        if (!ok) { Log("ui sfx: SetData failed clip=%d", c); continue; }
        if (api.gchandle_new) uiSfxClipHandles[c] = api.gchandle_new(clip, true);
        uiSfxClips[c] = clip;
        made++;
    }
    uiSoundOk = (made == SFX_COUNT);
    static int uiSfxFailLogs = 0;
    if (uiSoundOk) {
        uiSfxFailLogs = 0;
        Log("ui sfx init: clips=%d/%d src=%p go=%p ddol=%d rooted=%d/%llu,%llu", made, SFX_COUNT, src, go,
            Obj_DontDestroyOnLoad.valid() ? 1 : 0, (uiSfxGoHandle && uiSfxSourceHandle) ? 1 : 0,
            (unsigned long long) uiSfxGoHandle, (unsigned long long) uiSfxSourceHandle);
    } else {
        uiSoundNextTry = realNow + 1.0f;
        if (uiSfxFailLogs++ < 3)
            Log("ui sfx init incomplete: clips=%d/%d src=%p go=%p (will retry)", made, SFX_COUNT, src, go);
    }
}

void Menu::PlayUiSound(int id, float vol) {
    if (!uiSoundOn) return;
    if (id < 0 || id >= SFX_COUNT) return;
    bool sourceOk = uiSfxSource && (uiSfxSourceHandle ? IsAlivePinned(uiSfxSource) : IsAlive(uiSfxSource));
    if (!uiSoundOk || !sourceOk) {
        InitUiSounds();
        sourceOk = uiSfxSource && (uiSfxSourceHandle ? IsAlivePinned(uiSfxSource) : IsAlive(uiSfxSource));
        if (!uiSoundOk || !sourceOk) return;
    }
    void* clip = uiSfxClips[id];
    if (!clip || !AS_PlayOneShot.valid()) return;
    static const float kPitch[10] = {1.0f, 1.22f, 0.82f, 1.14f, 0.94f, 1.36f, 1.46f, 0.70f, 1.08f, 0.88f};
    int pi = uiSoundPackIdx < 0 ? 0 : (uiSoundPackIdx > 9 ? 9 : uiSoundPackIdx);
    if (AS_set_pitch.valid()) CallI<void>(AS_set_pitch, uiSfxSource, kPitch[pi]);
    float sv = uiSoundVolume < 0.f ? 0.f : (uiSoundVolume > 1.f ? 1.f : uiSoundVolume);
    float v = vol * sv;
    if (v < 0.01f) return;
    CallI<void>(AS_PlayOneShot, uiSfxSource, clip, v);
}

// ---------------------------------------------------------------------------
// Soundboard: 12 synthesized UI-style clips played on a dedicated 2D source.
// Clips and the source GameObject are GC-rooted and marked DontDestroyOnLoad,
// with the same stale-object recovery as InitUiSounds (Kord scene unloads).
// ---------------------------------------------------------------------------
void Menu::InitSoundboard() {
    if (sbGo && !IsAlive(sbGo)) {
        if (sbSourceHandle) SafeGcHandleFree(sbSourceHandle);
        if (sbGoHandle) SafeGcHandleFree(sbGoHandle);
        sbSourceHandle = sbGoHandle = 0;
        sbSource = nullptr;
        sbGo = nullptr;
        sbOk = false;
        sbLoopOn = false;
    } else if (sbSource && !IsAlive(sbSource)) {
        if (sbGo && IsAlive(sbGo)) Destroy(sbGo);
        if (sbSourceHandle) SafeGcHandleFree(sbSourceHandle);
        if (sbGoHandle) SafeGcHandleFree(sbGoHandle);
        sbSourceHandle = sbGoHandle = 0;
        sbSource = nullptr;
        sbGo = nullptr;
        sbOk = false;
        sbLoopOn = false;
    }
    if (sbOk && sbSource && (sbSourceHandle ? IsAlivePinned(sbSource) : IsAlive(sbSource))) return;
    if (realNow < sbNextTry) return;
    sbNextTry = realNow + 1.0f;
    if (!cAudioSource || !cAudioClip || !AC_Create.valid() || !AC_SetData.valid() || !AS_PlayOneShot.valid()) {
        Log("soundboard unavailable (srcCls=%p clipCls=%p create=%d setData=%d oneShot=%d)",
            cAudioSource, cAudioClip, AC_Create.valid() ? 1 : 0, AC_SetData.valid() ? 1 : 0,
            AS_PlayOneShot.valid() ? 1 : 0);
        return;
    }
    void* go = sbGo;
    void* src = sbSource;
    if (!go || !src || !(sbSourceHandle ? IsAlivePinned(src) : IsAlive(src))) {
        if (go && IsAlive(go)) Destroy(go);
        if (sbSourceHandle) SafeGcHandleFree(sbSourceHandle);
        if (sbGoHandle) SafeGcHandleFree(sbGoHandle);
        sbSourceHandle = sbGoHandle = 0;
        sbGo = nullptr;
        sbSource = nullptr;
        go = CreateEmptyGameObject("IIUni_SfxBoard");
        if (!go) { Log("soundboard: CreateEmptyGameObject failed"); return; }
        src = AddComponent(go, cAudioSource);
        if (!src) { Destroy(go); Log("soundboard: AddComponent(AudioSource) failed"); return; }
        if (Obj_DontDestroyOnLoad.valid()) CallS<void>(Obj_DontDestroyOnLoad, go);
        if (AS_set_playOnAwake.valid()) CallI<void>(AS_set_playOnAwake, src, false);
        if (AS_set_spatialBlend.valid()) CallI<void>(AS_set_spatialBlend, src, 0.f);
        if (AS_set_loop.valid()) CallI<void>(AS_set_loop, src, false);
        if (AS_set_volume.valid()) CallI<void>(AS_set_volume, src, sbVolume < 0.f ? 0.f : (sbVolume > 1.f ? 1.f : sbVolume));
        if (AS_set_priority.valid()) CallI<void>(AS_set_priority, src, 0);
        sbGo = go;
        sbSource = src;
        if (api.gchandle_new) {
            sbGoHandle = api.gchandle_new(go, true);
            sbSourceHandle = api.gchandle_new(src, true);
        }
    }

    const int sr = 44100;
    static const char* kNames[SB_COUNT] = {
        "sb_airhorn", "sb_bell", "sb_coin", "sb_laser", "sb_boing", "sb_alarm",
        "sb_drum", "sb_chime", "sb_trombone", "sb_powerup", "sb_quack", "sb_fanfare"
    };
    static const float kDur[SB_COUNT] = {
        0.85f, 0.80f, 0.32f, 0.30f, 0.55f, 0.65f, 0.35f, 0.95f, 0.95f, 0.50f, 0.42f, 0.90f
    };
    int made = 0;
    for (int c = 0; c < SB_COUNT; c++) {
        if (sbClips[c] && (sbClipHandles[c] ? IsAlivePinned(sbClips[c]) : IsAlive(sbClips[c]))) { made++; continue; }
        if (sbClips[c] || sbClipHandles[c]) {
            if (sbClipHandles[c]) SafeGcHandleFree(sbClipHandles[c]);
            sbClipHandles[c] = 0;
            sbClips[c] = nullptr;
        }
        int n = (int) (kDur[c] * (float) sr);
        std::vector<float> buf((size_t) n, 0.f);
        switch (c) {
            case 0: // Airhorn
                SfxAddTone(buf, sr, 0.f, 0.80f, 460.f, 425.f, 0.30f, 0.85f, 0.45f);
                SfxAddTone(buf, sr, 0.f, 0.80f, 578.f, 540.f, 0.20f, 0.70f, 0.45f);
                SfxAddTone(buf, sr, 0.f, 0.30f, 520.f, 660.f, 0.16f, 0.50f, 1.2f);
                SfxAddNoise(buf, sr, 0.f, 0.08f, 0.14f, 1.5f, 0x71u);
                break;
            case 1: // Bell
                SfxAddTone(buf, sr, 0.f, 0.80f, 1318.f, 1318.f, 0.26f, 0.40f, 3.0f);
                SfxAddTone(buf, sr, 0.f, 0.55f, 1976.f, 1976.f, 0.15f, 0.20f, 3.5f);
                SfxAddTone(buf, sr, 0.12f, 0.45f, 1318.f, 1318.f, 0.13f, 0.30f, 3.0f);
                break;
            case 2: // Coin
                SfxAddTone(buf, sr, 0.f, 0.10f, 988.f, 988.f, 0.30f, 0.15f, 1.2f);
                SfxAddTone(buf, sr, 0.07f, 0.24f, 1319.f, 1319.f, 0.30f, 0.15f, 2.2f);
                break;
            case 3: // Laser
                SfxAddTone(buf, sr, 0.f, 0.28f, 1800.f, 220.f, 0.32f, 0.55f, 1.4f);
                SfxAddTone(buf, sr, 0.f, 0.10f, 2400.f, 1200.f, 0.12f, 0.20f, 2.0f);
                break;
            case 4: // Boing
                for (int k = 0; k < 4; k++) {
                    float t0 = (float) k * 0.10f;
                    float f0 = 420.f - (float) k * 55.f;
                    SfxAddTone(buf, sr, t0, 0.24f, f0, f0 * 0.72f, 0.28f, 0.50f, 1.8f);
                }
                break;
            case 5: // Alarm
                for (int k = 0; k < 3; k++) {
                    SfxAddTone(buf, sr, (float) k * 0.20f, 0.09f, 880.f, 880.f, 0.26f, 0.35f, 1.0f);
                    SfxAddTone(buf, sr, (float) k * 0.20f + 0.09f, 0.09f, 660.f, 660.f, 0.26f, 0.35f, 1.0f);
                }
                break;
            case 6: // Drum
                SfxAddTone(buf, sr, 0.f, 0.30f, 140.f, 48.f, 0.45f, 0.35f, 2.3f);
                SfxAddNoise(buf, sr, 0.f, 0.08f, 0.26f, 1.8f, 0x3C1Du);
                break;
            case 7: // Chime
                {
                    static const float f[] = {523.25f, 659.25f, 783.99f, 1046.5f};
                    for (int k = 0; k < 4; k++)
                        SfxAddTone(buf, sr, (float) k * 0.11f, 0.55f, f[k], f[k], 0.22f, 0.25f, 2.4f);
                }
                break;
            case 8: // Trombone
                {
                    static const float f[] = {329.63f, 293.66f, 261.63f, 220.f, 174.61f};
                    for (int k = 0; k < 5; k++)
                        SfxAddTone(buf, sr, (float) k * 0.16f, 0.18f, f[k], f[k] * 0.96f, 0.25f, 0.75f, 0.8f);
                    SfxAddTone(buf, sr, 0.80f, 0.13f, 155.56f, 116.54f, 0.22f, 0.70f, 0.9f);
                }
                break;
            case 9: // Power Up
                for (int k = 0; k < 6; k++) {
                    float f0 = 320.f + (float) k * 150.f;
                    SfxAddTone(buf, sr, (float) k * 0.07f, 0.09f, f0, f0 * 1.15f, 0.24f, 0.35f, 1.4f);
                }
                break;
            case 10: // Quack
                SfxAddTone(buf, sr, 0.f, 0.12f, 260.f, 520.f, 0.30f, 0.85f, 1.2f);
                SfxAddTone(buf, sr, 0.11f, 0.22f, 520.f, 220.f, 0.28f, 0.85f, 1.6f);
                SfxAddNoise(buf, sr, 0.f, 0.05f, 0.10f, 1.4f, 0x1234u);
                break;
            case 11: // Fanfare
            default:
                SfxAddTone(buf, sr, 0.00f, 0.16f, 392.00f, 392.00f, 0.22f, 0.45f, 0.9f);
                SfxAddTone(buf, sr, 0.12f, 0.16f, 523.25f, 523.25f, 0.22f, 0.45f, 0.9f);
                SfxAddTone(buf, sr, 0.24f, 0.16f, 659.25f, 659.25f, 0.22f, 0.45f, 0.9f);
                SfxAddTone(buf, sr, 0.36f, 0.45f, 783.99f, 783.99f, 0.26f, 0.45f, 2.0f);
                SfxAddTone(buf, sr, 0.36f, 0.45f, 1046.5f, 1046.5f, 0.14f, 0.30f, 2.0f);
                break;
        }
        for (float& v : buf) {
            if (v > 0.92f) v = 0.92f;
            if (v < -0.92f) v = -0.92f;
        }
        void* arr = NewFloatArray(buf);
        if (!arr) continue;
        void* clip = CallS<void*>(AC_Create, NewStringRaw(kNames[c]), n, 1, sr, false);
        if (!clip) continue;
        if (!CallI<bool>(AC_SetData, clip, arr, 0)) { Log("soundboard: SetData failed clip=%d", c); continue; }
        if (api.gchandle_new) sbClipHandles[c] = api.gchandle_new(clip, true);
        sbClips[c] = clip;
        made++;
    }
    sbOk = (made == SB_COUNT);
    static int sbFailLogs = 0;
    if (sbOk) {
        sbFailLogs = 0;
        Log("soundboard init: clips=%d/%d src=%p go=%p ddol=%d rooted=%d/%llu,%llu",
            made, SB_COUNT, src, go, Obj_DontDestroyOnLoad.valid() ? 1 : 0,
            (sbGoHandle && sbSourceHandle) ? 1 : 0,
            (unsigned long long) sbGoHandle, (unsigned long long) sbSourceHandle);
    } else {
        sbNextTry = realNow + 1.0f;
        if (sbFailLogs++ < 3)
            Log("soundboard init incomplete: clips=%d/%d src=%p go=%p (will retry)", made, SB_COUNT, src, go);
    }
}

void Menu::StopSoundboardLoop() {
    if (sbSource && IsAlive(sbSource)) {
        if (AS_Stop.valid()) CallI<void>(AS_Stop, sbSource);
        if (AS_set_loop.valid()) CallI<void>(AS_set_loop, sbSource, false);
    }
    sbLoopOn = false;
}

void Menu::PlaySoundboard(int idx, float vol) {
    if (idx < 0 || idx >= SB_COUNT) return;
    bool sourceOk = sbSource && (sbSourceHandle ? IsAlivePinned(sbSource) : IsAlive(sbSource));
    if (!sbOk || !sourceOk) {
        InitSoundboard();
        sourceOk = sbSource && (sbSourceHandle ? IsAlivePinned(sbSource) : IsAlive(sbSource));
        if (!sbOk || !sourceOk) { Notify("Soundboard unavailable", 1.8f); return; }
    }
    void* clip = sbClips[idx];
    if (!clip || !AS_PlayOneShot.valid()) return;
    float sv = sbVolume < 0.f ? 0.f : (sbVolume > 1.f ? 1.f : sbVolume);
    float v = vol < 0.f ? 0.f : (vol > 1.f ? 1.f : vol);
    if (sv <= 0.001f || v <= 0.001f) return;
    if (AS_set_volume.valid()) CallI<void>(AS_set_volume, sbSource, sv);
    if (AS_set_pitch.valid()) CallI<void>(AS_set_pitch, sbSource, 1.f);
    CallI<void>(AS_PlayOneShot, sbSource, clip, v);
}

int Menu::AnimIndexForSlot(int slot) const {
    if (slot >= 0 && slot < MAX_CATS) return slot;
    if (slot >= 100 && slot < 100 + ITEM_SLOTS) return MAX_CATS + (slot - 100);
    if (slot == 200) return MAX_CATS + ITEM_SLOTS;
    if (slot == 201) return MAX_CATS + ITEM_SLOTS + 1;
    if (slot == 202) return MAX_CATS + ITEM_SLOTS + 2;
    if (slot == 204) return MAX_CATS + ITEM_SLOTS + 3;
    if (slot == 205) return MAX_CATS + ITEM_SLOTS + 4;
    if (slot == 207) return MAX_CATS + ITEM_SLOTS + 5;
    if (slot == 206) return MAX_CATS + ITEM_SLOTS + 6;
    return -1;
}

void Menu::ResetAnimatedPositions() {
    if (!uiCreated || !uiRoot) return;
    int nCats = std::min((int) cats.size(), MAX_CATS);
    int nMods = cats.empty() ? 0 : VisibleModCount(catIndex);
    int pages = std::max(1, (nMods + ITEM_SLOTS - 1) / ITEM_SLOTS);
    int st = uiStyleIdx;
    float catH = StyleCatH(st), catAW = StyleCatAccentW(st);
    float itemH = StyleItemH(st), itemAW = StyleItemAccentW(st);
    // v4.3.2: route resets through the cached scale helpers so subsequent
    // AnimateUI/RefreshKeyboard writes stay in sync with what is actually applied.
    auto scale1 = [](auto& e) { ScaleUiOne(e); };

    // ---- header / brand / chips / close / sidebar chrome (v4.9 layout grid)
    scale1(glowBg); scale1(topBar); scale1(sidebarAccent); scale1(sidebarBg);
    PositionUiImage(brandBg, -252.f, 357.f, 54.f, 54.f);
    PositionUiText(brandT, -252.f, 357.f, 50.f, 46.f);
    PositionUiText(headerT, -98.f, 371.f, 236.f, 32.f);
    PositionUiText(headerSubT, -98.f, 341.f, 236.f, 22.f);
    PositionUiImage(activeBg, 402.f, 357.f, 136.f, 40.f);
    PositionUiText(activeT, 402.f, 357.f, 128.f, 34.f);
    PositionUiImage(handheldBg, 90.f, 357.f, 112.f, 40.f);
    PositionUiText(handheldT, 90.f, 357.f, 104.f, 34.f);
    PositionUiImage(searchBg, 242.f, 357.f, 172.f, 40.f);
    PositionUiText(searchT, 242.f, 357.f, 160.f, 34.f);
    PositionUiImage(closeBg, 526.f, 357.f, 64.f, 40.f);
    PositionUiText(closeT, 526.f, 357.f, 58.f, 34.f);
    PositionUiImage(sideRule, -438.f, 340.f, 240.f, 2.f);
    PositionUiText(catTitleT, -452.f, 359.f, 210.f, 24.f);
    Rect sir = SideInfoRect();
    PositionUiImage(sideInfoBg, sir.cx(), sir.cy(), sir.w(), sir.h());
    PositionUiText(sideInfoT, -438.f, -330.f, 224.f, 88.f);
    scale1(brandBg); scale1(activeBg); scale1(handheldBg); scale1(closeBg);
    scale1(searchBg); scale1(searchT);
    scale1(brandT); scale1(activeT); scale1(handheldT); scale1(closeT);
    scale1(headerT); scale1(headerSubT); scale1(catTitleT); scale1(sideRule);
    scale1(sideInfoBg); scale1(sideInfoT);

    // ---- category rail
    for (int i = 0; i < nCats; i++) {
        Rect r = CatRect(i);
        PositionUiImage(catGlow[i], r.cx(), r.cy(), r.w() + 8.f, catH + 4.f);
        PositionUiImage(catBg[i], r.cx(), r.cy(), r.w(), catH);
        PositionUiImage(catAccent[i], r.x0 + 8.f + catAW * 0.5f, r.cy(), catAW, catH - 14.f);
        PositionUiImage(catDot[i], r.x1 - 15.f, r.cy(), 8.f, 8.f);
        PositionUiText(catNumT[i], r.x0 + 30.f, r.cy(), 28.f, 28.f);
        PositionUiText(catT[i], r.cx() + 11.f, r.cy(), 178.f, 34.f);
        scale1(catGlow[i]); scale1(catBg[i]); scale1(catAccent[i]);
        scale1(catDot[i]); scale1(catNumT[i]); scale1(catT[i]);
    }

    // ---- sub-tab strip
    {
        const auto& gnames = GroupNames(catIndex);
        int nGroups = (int) gnames.size();
        for (int g = 0; g < MAX_GROUPS; g++) {
            uiGrpHoverT[g] = 0.f;
            uiGrpPressT[g] = 0.f;
            if (nGroups > 1 && g < nGroups) {
                Rect gr = GroupTabRect(g, nGroups);
                PositionUiImage(grpBg[g], gr.cx(), gr.cy(), gr.w(), kGrpH);
                PositionUiImage(grpAccent[g], gr.cx(), GrpAccentCy(gr), gr.w(), kGrpAccentH);
                PositionUiText(grpT[g], gr.cx(), GrpTextCy(gr), gr.w() - 10.f, kGrpH - 8.f);
                scale1(grpBg[g]); scale1(grpAccent[g]); scale1(grpT[g]);
            }
        }
    }

    // ---- mod rows + sliders
    for (int i = 0; i < ITEM_SLOTS; i++) {
        Rect r = ItemRect(i);
        float valX = RowValCx(r);
        PositionUiImage(itemGlow[i], r.cx(), r.cy(), r.w() + 8.f, itemH + 4.f);
        PositionUiImage(itemBg[i], r.cx(), r.cy(), r.w(), itemH);
        PositionUiImage(itemAccent[i], r.x0 + 12.f + itemAW * 0.5f, r.cy(), itemAW, itemH - 18.f);
        PositionUiText(itemT[i], kRowLabelCx, r.cy() + 2.f, kRowLabelW, itemH - 12.f);
        PositionUiImage(itemValBg[i], valX, r.cy(), kValPillW, kValPillH);
        PositionUiText(itemValT[i], valX, r.cy(), kValPillW - 14.f, 28.f);
        scale1(itemGlow[i]); scale1(itemBg[i]); scale1(itemAccent[i]);
        scale1(itemT[i]); scale1(itemValBg[i]); scale1(itemValT[i]);
        scale1(itemTrack[i]); scale1(itemFill[i]); scale1(itemThumb[i]);
        PositionSliderSlot(i, r.cx(), r.cy(), 1.f);
    }

    // ---- toast / hint pill (matches the sub-tab strip rect, drawn above the tabs)
    Rect nr = NotifRect();
    PositionUiImage(notifBg, nr.cx(), nr.cy(), nr.w(), nr.h());
    PositionUiText(notifT, nr.cx(), GrpTextCy(nr), nr.w() - 24.f, nr.h() - 8.f);
    scale1(notifBg);
    scale1(notifT);

    // ---- description card + footer
    Rect dr = DescRect();
    PositionUiImage(descBg, dr.cx(), dr.cy(), dr.w(), dr.h());
    PositionUiImage(descAccent, dr.x0 + 18.f, dr.cy(), 5.f, dr.h() - 28.f);
    PositionUiText(descTitleT, 145.f, -260.f, 790.f, 26.f);
    PositionUiText(descT, 145.f, -306.f, 790.f, 64.f);
    PositionUiText(footerT, 138.f, -367.f, 844.f, 22.f);
    scale1(descBg); scale1(descAccent); scale1(descTitleT); scale1(descT); scale1(footerT);

    // ---- page nav + scrollbar
    PositionUiText(pageT, 138.f, -211.f, 380.f, 38.f);
    Rect pr = PrevRect(), nx = NextRect();
    PositionUiImage(prevBg, pr.cx(), pr.cy(), pr.w(), pr.h());
    PositionUiImage(nextBg, nx.cx(), nx.cy(), nx.w(), nx.h());
    PositionUiText(prevT, pr.cx(), pr.cy(), pr.w() - 8.f, 38.f);
    PositionUiText(nextT, nx.cx(), nx.cy(), nx.w() - 8.f, 38.f);
    scale1(prevBg); scale1(nextBg); scale1(prevT); scale1(nextT);
    Rect hr = HomeRect(), br = BackRect();
    PositionUiImage(homeBg, hr.cx(), hr.cy(), hr.w(), hr.h());
    PositionUiImage(backBg, br.cx(), br.cy(), br.w(), br.h());
    PositionUiText(homeT, hr.cx(), hr.cy(), hr.w() - 8.f, 34.f);
    PositionUiText(backT, br.cx(), br.cy(), br.w() - 8.f, 34.f);
    scale1(homeBg); scale1(backBg); scale1(homeT); scale1(backT);
    scale1(pageT);
    PositionUiImage(pageTrackBg, 574.f, (kScrollTopY + kScrollBotY) * 0.5f, 8.f, kScrollTopY - kScrollBotY);
    {
        float trackH = kScrollTopY - kScrollBotY;
        float frac = pages > 1 ? (float) page / (float) (pages - 1) : 0.f;
        float vis = std::max(1.f, (float) ITEM_SLOTS / (float) std::max(1, nMods));
        float th = std::max(28.f, trackH * std::min(1.f, vis));
        float cy = kScrollTopY - th * 0.5f - frac * (trackH - th);
        PositionUiImage(pageThumbBg, 574.f, cy, 14.f, th);
    }
    scale1(pageTrackBg);
    scale1(pageThumbBg);

    // ---- dropdown popup overlay (built last, drawn above the rows)
    {
        ClampDropdownScroll();
        const Mod* ddm = ddOpenSlot >= 0 ? DropdownMod() : nullptr;
        int ddN = ddm ? (int) ddm->values.size() : 0;
        Rect dpr = DdPanelRect();
        PositionUiImage(ddPanelBg, dpr.cx(), dpr.cy(), dpr.w(), dpr.h());
        PositionUiImage(ddTitleBg, 137.f, 248.f, 842.f, 40.f);
        PositionUiText(ddTitleT, 137.f, 248.f, 812.f, 34.f);
        PositionUiText(ddHintT, 137.f, -135.f, 812.f, 24.f);
        scale1(ddPanelBg); scale1(ddTitleBg); scale1(ddTitleT); scale1(ddHintT);
        for (int j = 0; j < DD_SLOTS; j++) {
            Rect orc = DdOptionRect(j);
            PositionUiImage(ddOptBg[j], orc.cx(), orc.cy(), orc.w(), orc.h());
            PositionUiImage(ddOptAccent[j], orc.x0 + 14.f, orc.cy(), 7.f, orc.h() - 14.f);
            PositionUiText(ddOptT[j], orc.x0 + 42.f + (orc.w() - 56.f) * 0.5f, orc.cy(), orc.w() - 56.f, 32.f);
            scale1(ddOptBg[j]); scale1(ddOptAccent[j]); scale1(ddOptT[j]);
        }
        if (ddN > DD_SLOTS) {
            Rect tr = DdTrackRect();
            float trackH = tr.h();
            float vis = (float) DD_SLOTS / (float) ddN;
            float th = std::max(28.f, trackH * std::min(1.f, vis));
            int maxScroll = std::max(1, ddN - DD_SLOTS);
            int sc = std::min(std::max(0, ddScroll), maxScroll);
            float frac = (float) sc / (float) maxScroll;
            float cy = tr.y1 - th * 0.5f - frac * (trackH - th);
            PositionUiImage(ddScrollTrack, tr.cx(), tr.cy(), 8.f, trackH);
            PositionUiImage(ddScrollThumb, tr.cx(), cy, 12.f, th);
            scale1(ddScrollTrack); scale1(ddScrollThumb);
        }
    }

    for (int i = 0; i < ITEM_SLOTS; i++) uiFlashT[i] = 0.f;
    uiPageBounce = 0.f;
}

void Menu::AnimateUI(float rd) {
    if (!uiCreated || !uiRoot) return;
    if (rd > 0.1f) rd = 0.1f;
    float sp = reduceMotion ? 0.f : animSpeed;
    uiAccentPhase += rd * (0.35f + sp * 1.15f);
    uiGlowPhase += rd * (0.5f + sp * 0.9f);
    UpdateAsciiBackground(rd);
    if (open && !uiStartupPlayed) {
        uiStartupPlayed = true;
        if (uiSoundOn) PlayUiSound(SFX_STARTUP, 0.85f);
    }

    // ---- open / close spring
    float kOpen = reduceMotion ? 1.f : 1.f - std::exp(-rd * 15.f * animSpeed);
    uiOpenT += (uiOpenTarget - uiOpenT) * kOpen;
    if (std::fabs(uiOpenT - uiOpenTarget) < 0.002f) uiOpenT = uiOpenTarget;

    float t = std::max(0.f, std::min(1.f, uiOpenT));
    float e;
    if (reduceMotion) e = t;
    else {
        const float c1 = 1.70158f, c3 = c1 + 1.f;
        float x = t - 1.f;
        e = 1.f + c3 * x * x * x + c1 * x * x;
    }
    float sf = 0.86f + 0.14f * e;
    if (uiRootTr && IsAlive(uiRootTr)) {
        float s = uiBaseScale * sf;
        // v4.3.2: skip unchanged root scale / CanvasGroup alpha once the open spring settles.
        if (std::fabs(s - uiRootScaleApplied) > 1e-7f) {
            SetLocalScale(uiRootTr, Vector3(s, s, s));
            uiRootScaleApplied = s;
        }
    }
    if (uiCanvasGroup) {
        float al = reduceMotion ? t : std::min(1.f, t * 1.5f);
        if (std::fabs(al - uiCanvasAlphaApplied) > 1e-5f) {
            SetCanvasGroupAlpha(uiCanvasGroup, al);
            uiCanvasAlphaApplied = al;
        }
    }
    static bool dbgSettleLogged = false;
    if (uiOpenTarget <= 0.f) dbgSettleLogged = false;
    if (open && !dbgSettleLogged && uiOpenT > 0.985f) {
        dbgSettleLogged = true;
        float cgA = (uiCanvasGroup && CG_get_alpha.valid()) ? CallI<float>(CG_get_alpha, uiCanvasGroup) : -1.f;
        Vector3 rs = (uiRootTr && IsAlive(uiRootTr)) ? GetLocalScale(uiRootTr) : Vector3(0, 0, 0);
        Log("anim settled: openT=%.3f opacity=%.2f baseScale=%.4f cg=%.3f panelA=%.2f rootScale=%.4f",
            uiOpenT, uiOpacity, uiBaseScale, cgA, panelBg.color.a, rs.x);
    }
    if (uiOpenTarget <= 0.f && uiOpenT <= 0.02f) {
        if (uiRoot && IsAlive(uiRoot)) SetActive(uiRoot, false);
        wasOpen = false;
        uiAnimActive = false;
        uiHoverT[0] = 0.f;
        return;
    }
    if (!open) return;

    int nCats = std::min((int) cats.size(), MAX_CATS);
    const auto& gnames = GroupNames(catIndex);
    int nGroups = (int) gnames.size();
    int nMods = cats.empty() ? 0 : VisibleModCount(catIndex);
    float kH = reduceMotion ? 1.f : 1.f - std::exp(-rd * 19.f * animSpeed);
    float kP = reduceMotion ? 1.f : std::exp(-rd * 9.5f * animSpeed);

    for (int i = 0; i < MAX_CATS; i++) {
        float target = (hoverSlot == i) ? 1.f : 0.f;
        uiHoverT[i] += (target - uiHoverT[i]) * kH;
        if (std::fabs(target - uiHoverT[i]) < 0.002f) uiHoverT[i] = target;
    }
    for (int g = 0; g < MAX_GROUPS; g++) {
        float target = (nGroups > 1 && g < nGroups && hoverSlot == 300 + g) ? 1.f : 0.f;
        uiGrpHoverT[g] += (target - uiGrpHoverT[g]) * kH;
        if (std::fabs(target - uiGrpHoverT[g]) < 0.002f) uiGrpHoverT[g] = target;
        uiGrpPressT[g] *= kP;
        if (uiGrpPressT[g] < 0.008f) uiGrpPressT[g] = 0.f;
    }
    for (int i = 0; i < ITEM_SLOTS; i++) {
        int ai = MAX_CATS + i;
        float target = (hoverSlot == 100 + i && page * ITEM_SLOTS + i < nMods) ? 1.f : 0.f;
        uiHoverT[ai] += (target - uiHoverT[ai]) * kH;
        if (std::fabs(target - uiHoverT[ai]) < 0.002f) uiHoverT[ai] = target;
    }
    int bBase = MAX_CATS + ITEM_SLOTS;
    static const int kBottomSlots[7] = {200, 201, 202, 204, 205, 207, 206};
    for (int b = 0; b < 7; b++) {
        int ai = bBase + b;
        int slot = kBottomSlots[b];
        float target = (hoverSlot == slot) ? 1.f : 0.f;
        uiHoverT[ai] += (target - uiHoverT[ai]) * kH;
        if (std::fabs(target - uiHoverT[ai]) < 0.002f) uiHoverT[ai] = target;
    }
    for (int i = 0; i < ANIM_SLOTS; i++) {
        uiPressT[i] *= kP;
        if (uiPressT[i] < 0.008f) uiPressT[i] = 0.f;
    }
    for (int i = 0; i < ITEM_SLOTS; i++) {
        uiFlashT[i] *= reduceMotion ? 0.f : std::exp(-rd * 4.2f * animSpeed);
        if (uiFlashT[i] < 0.006f) uiFlashT[i] = 0.f;
    }
    uiPageBounce *= reduceMotion ? 0.f : std::exp(-rd * 7.5f * animSpeed);
    if (uiPageBounce < 0.006f) uiPageBounce = 0.f;

    // ---- page / category / toast timers
    uiPageSlide *= reduceMotion ? 0.f : std::exp(-rd * 11.f * animSpeed);
    if (uiPageSlide < 0.003f) uiPageSlide = 0.f;
    uiCatPulse *= reduceMotion ? 0.f : std::exp(-rd * 9.f * animSpeed);
    if (uiCatPulse < 0.008f) uiCatPulse = 0.f;
    uiFadeT *= reduceMotion ? 0.f : std::exp(-rd * 9.f * animSpeed);
    if (uiFadeT < 0.006f) uiFadeT = 0.f;
    bool notifActive = pendingBind || (notifications && !notif.empty() && realNow < notifUntil);
    float toastTarget = notifActive ? 1.f : 0.f;
    float kT = reduceMotion ? 1.f : 1.f - std::exp(-rd * 14.f * animSpeed);
    uiToastT += (toastTarget - uiToastT) * kT;
    if (std::fabs(toastTarget - uiToastT) < 0.002f) uiToastT = toastTarget;

    // v4.3.2: the structural layout pass only runs while something is actually moving.
    // Ambient breathing and the pointer pulse live in the lightweight layer below, so
    // an idle open menu no longer repositions/scales every widget on every frame.
    bool anim = std::fabs(uiOpenT - uiOpenTarget) > 0.003f || uiPageSlide > 0.f || uiCatPulse > 0.f ||
                std::fabs(uiToastT - toastTarget) > 0.003f || uiPageBounce > 0.f || uiFadeT > 0.f;
    for (int i = 0; i < ANIM_SLOTS && !anim; i++) {
        if (uiHoverT[i] > 0.0005f) anim = true;
        if (uiPressT[i] > 0.f) anim = true;
    }
    for (int g = 0; g < MAX_GROUPS && !anim; g++) {
        if (uiGrpHoverT[g] > 0.0005f) anim = true;
        if (uiGrpPressT[g] > 0.f) anim = true;
    }
    for (int i = 0; i < ITEM_SLOTS && !anim; i++)
        if (uiFlashT[i] > 0.f) anim = true;

    if (anim) {
        uiAnimActive = true;
        auto easeOut = [](float x) {
            if (x < 0.f) x = 0.f;
            if (x > 1.f) x = 1.f;
            return 1.f - (1.f - x) * (1.f - x);
        };

        // ---- staggered open + page slide for category rail
        float catH = StyleCatH(uiStyleIdx), catAW = StyleCatAccentW(uiStyleIdx);
        float catDen = std::max(0.05f, 1.f - (float) (MAX_CATS - 1) * 0.022f);
        for (int i = 0; i < nCats; i++) {
            Rect r = CatRect(i);
            float st = easeOut((uiOpenT - i * 0.022f) / catDen);
            float ox = -(1.f - st) * 16.f;
            float sc = 1.f + (i == catIndex ? 0.045f * uiCatPulse : 0.f);
            PositionUiImage(catGlow[i], r.cx() + ox, r.cy(), r.w() + 8.f, catH + 4.f);
            PositionUiImage(catBg[i], r.cx() + ox, r.cy(), r.w(), catH);
            PositionUiImage(catAccent[i], r.x0 + 8.f + catAW * 0.5f + ox, r.cy(), catAW, catH - 14.f);
            PositionUiImage(catDot[i], r.x1 - 15.f + ox, r.cy(), 8.f, 8.f);
            PositionUiText(catNumT[i], r.x0 + 30.f + ox, r.cy(), 28.f, 28.f);
            PositionUiText(catT[i], r.cx() + 11.f + ox, r.cy(), 178.f, 34.f);
            ScaleUiImage(catGlow[i], sc, sc);
            ScaleUiImage(catBg[i], sc, sc);
            ScaleUiImage(catAccent[i], sc, sc);
            ScaleUiImage(catDot[i], sc, sc);
            ScaleUiText(catNumT[i], sc, sc);
            ScaleUiText(catT[i], sc, sc);
        }

        // ---- sub-tab strip hover / press feedback
        if (nGroups > 1) {
            for (int g = 0; g < nGroups && g < MAX_GROUPS; g++) {
                Rect r = GroupTabRect(g, nGroups);
                float h = uiGrpHoverT[g], p = uiGrpPressT[g];
                float sc = 1.f + h * 0.035f - p * 0.06f;
                float oy = h * 1.5f;
                PositionUiImage(grpBg[g], r.cx(), r.cy() + oy, r.w(), kGrpH);
                PositionUiImage(grpAccent[g], r.cx(), GrpAccentCy(r) + oy, r.w(), kGrpAccentH);
                PositionUiText(grpT[g], r.cx(), GrpTextCy(r) + oy, r.w() - 10.f, kGrpH - 8.f);
                ScaleUiImage(grpBg[g], sc, sc);
                ScaleUiImage(grpAccent[g], sc, sc);
                ScaleUiText(grpT[g], sc, sc);
            }
        }

        // ---- staggered open + page slide + hover/press pop for item rows
        float itemH = StyleItemH(uiStyleIdx), itemAW = StyleItemAccentW(uiStyleIdx);
        float itemDen = std::max(0.05f, 1.f - 7.f * 0.035f);
        float slide = reduceMotion ? 0.f : uiPageDir * 82.f * uiPageSlide;
        if (uiTransitionIdx == 1 || uiTransitionIdx == 2) slide = 0.f;
        for (int i = 0; i < ITEM_SLOTS; i++) {
            const Mod* mp = VisibleModAt(catIndex, page * ITEM_SLOTS + i);
            if (!mp) continue;
            const Mod& m = *mp;
            Rect r = ItemRect(i);
            float st = easeOut((uiOpenT - i * 0.035f) / itemDen);
            float oy = (1.f - st) * 20.f;
            if (uiTransitionIdx == 1) oy = 0.f;
            if (uiTransitionIdx == 2) oy = 0.f;
            if (uiTransitionIdx == 3) oy += std::sin(uiPageSlide * 3.14159265f) * 16.f * (uiPageDir >= 0 ? 1.f : -1.f);
            int ai = MAX_CATS + i;
            float h = uiHoverT[ai], p = uiPressT[ai], f = uiFlashT[i];
            float sc = 1.f + h * 0.012f - p * 0.022f + f * 0.055f;
            if (uiTransitionIdx == 2) sc *= 1.f - 0.075f * uiPageSlide;
            if (uiTransitionIdx == 1) sc *= 1.f + 0.035f * uiFadeT;
            if (uiTransitionIdx == 3 && uiPageSlide > 0.f)
                sc *= 1.f + 0.03f * std::sin(uiPageSlide * 3.14159265f);
            bool active = (m.type == ModType::Toggle && m.enabled) || (m.type == ModType::Cycle && m.cycleIndex > 0);
            float accentW = itemAW + f * (uiStyleIdx == 5 ? 10.f : 12.f) +
                            (active ? 1.5f + 1.5f * (0.5f + 0.5f * std::sin(uiAccentPhase * 3.f)) : 0.f);
            float x = r.cx() + slide;
            float y = r.cy() - oy;
            float valX = RowValCx(r) + slide;
            PositionUiImage(itemGlow[i], x, y, r.w() + 8.f, itemH + 4.f);
            PositionUiImage(itemBg[i], x, y, r.w(), itemH);
            PositionUiImage(itemAccent[i], r.x0 + 12.f + accentW * 0.5f + slide, y, accentW, itemH - 18.f);
            PositionUiText(itemT[i], kRowLabelCx + slide, y + 2.f, kRowLabelW, itemH - 12.f);
            PositionUiImage(itemValBg[i], valX, y, kValPillW, kValPillH);
            PositionUiText(itemValT[i], valX, y, kValPillW - 14.f, 28.f);
            ScaleUiImage(itemGlow[i], sc, sc);
            ScaleUiImage(itemBg[i], sc, sc);
            ScaleUiImage(itemAccent[i], sc, sc);
            ScaleUiText(itemT[i], sc, sc);
            ScaleUiImage(itemValBg[i], sc, sc);
            ScaleUiText(itemValT[i], sc, sc);
            PositionSliderSlot(i, x, y, sc);
        }

        // ---- toast slide / pop (only animates while a toast or bind prompt is active)
        bool toastOn = pendingBind || (notifications && !notif.empty() && realNow < notifUntil);
        float toastOff = toastOn ? (1.f - uiToastT) * 10.f : 0.f;
        Rect nr = NotifRect();
        PositionUiImage(notifBg, nr.cx(), nr.cy() + toastOff, nr.w(), nr.h());
        PositionUiText(notifT, nr.cx(), GrpTextCy(nr) + toastOff, nr.w() - 24.f, nr.h() - 8.f);
        float ts = toastOn ? (0.94f + 0.06f * uiToastT) : 1.f;
        ScaleUiImage(notifBg, ts, ts);
        ScaleUiText(notifT, ts, ts);

        // ---- bottom buttons: hover lift, press sink, page bounce
        {
            Rect br[7] = {PrevRect(), NextRect(), CloseRect(), HomeRect(), BackRect(), HandheldRect(), SearchRect()};
            UiImage* bi[7] = {&prevBg, &nextBg, &closeBg, &homeBg, &backBg, &handheldBg, &searchBg};
            UiText* bt[7] = {&prevT, &nextT, &closeT, &homeT, &backT, &handheldT, &searchT};
            float bh[7] = {38.f, 38.f, 34.f, 34.f, 34.f, 34.f, 34.f};
            float bpad[7] = {8.f, 8.f, 6.f, 8.f, 8.f, 8.f, 8.f};
            float bounce = uiPageBounce > 0.f ? std::sin(uiPageBounce * 3.14159265f) * 9.f : 0.f;
            for (int b = 0; b < 7; b++) {
                int ai = bBase + b;
                float h = uiHoverT[ai], p = uiPressT[ai];
                float sc = 1.f + h * 0.05f - p * 0.085f;
                float dx = 0.f;
                if (b == 0) dx = -bounce;
                else if (b == 1) dx = bounce;
                float cx = br[b].cx() + dx, cy = br[b].cy();
                PositionUiImage(*bi[b], cx, cy, br[b].w(), br[b].h());
                PositionUiText(*bt[b], cx, cy, br[b].w() - bpad[b], bh[b]);
                ScaleUiImage(*bi[b], sc, sc);
                ScaleUiText(*bt[b], sc, sc);
            }
        }
    } else if (uiAnimActive) {
        // Structural motion finished: snap every widget to its resting transform once.
        ResetAnimatedPositions();
        uiAnimActive = false;
    }

    // ---- lightweight always-on layer: ambient breathing + pointer pulse (cached scales,
    // so settled frames cost no native UI calls).
    if (uiAmbientFx && uiGlowOn && !reduceMotion) {
        float gp = 0.5f + 0.5f * std::sin(uiGlowPhase * 2.1f);
        float gp2 = 0.5f + 0.5f * std::sin(uiGlowPhase * 1.3f + 1.1f);
        float g1 = 1.f + 0.012f * gp;
        float g2 = 1.f + 0.055f * gp2;
        ScaleUiImage(glowBg, g1, g1);
        ScaleUiImage(brandBg, g2, g2);
        ScaleUiImage(sidebarAccent, 1.f, 1.f + 0.035f * gp);
        ScaleUiImage(topBar, 1.f + 0.025f * gp, 1.f);
    } else {
        ScaleUiOne(glowBg);
        ScaleUiOne(brandBg);
        ScaleUiOne(sidebarAccent);
        ScaleUiOne(topBar);
    }
    if (pointerDotGo && pointerDotActive && IsAlive(pointerDotGo)) {
        float ps = 0.022f * (1.f + (reduceMotion ? 0.f : 0.16f * std::sin(uiAccentPhase * 4.2f)));
        if (std::fabs(ps - pointerDotScale) > 1e-4f) {
            void* pt = GOTransform(pointerDotGo);
            if (pt) { SetLocalScale(pt, Vector3(ps, ps, ps)); pointerDotScale = ps; }
        }
    }
}

// ---------------------------------------------------------------------------
// In-menu robot voice keyboard (UGUI overlay on the menu panel)
// ---------------------------------------------------------------------------
void Menu::BuildKeyboardUI() {
    kbKeys.clear();
    if (!uiUseUGUI || !uiRootTr) return;

    BuildUiImage(kbPanel, "IIUniKbPanel", 136.f, -41.f, 860.f, 654.f);
    BuildUiImage(kbPreviewBg, "IIUniKbPreviewBg", 136.f, 236.f, 832.f, 58.f);
    BuildUiText(kbPreviewT, "IIUniKbPreviewT", 136.f, 236.f, 800.f, 46.f, 20, 3, true);
    if (kbPreviewT.text) {
        if (Text_set_resizeTextForBestFit.valid()) CallI<void>(Text_set_resizeTextForBestFit, kbPreviewT.text, true);
        if (Text_set_resizeTextMinSize.valid()) CallI<void>(Text_set_resizeTextMinSize, kbPreviewT.text, 12);
        if (Text_set_resizeTextMaxSize.valid()) CallI<void>(Text_set_resizeTextMaxSize, kbPreviewT.text, 20);
    }
    BuildUiText(kbHintT, "IIUniKbHintT", 136.f, -272.f, 800.f, 28.f, 14, 4, false);

    auto addKey = [&](float x0, float x1, float cy, const char* label, const char* out, int action, int fontSize) {
        KbKey k;
        k.rect = Rect{x0, cy - 37.f, x1, cy + 37.f};
        if (out) k.out = out;
        k.action = action;
        BuildUiImage(k.bg, "IIUniKbKey", k.rect.cx(), k.rect.cy(), k.rect.w(), k.rect.h());
        BuildUiText(k.label, "IIUniKbKeyT", k.rect.cx(), k.rect.cy(), std::max(24.f, k.rect.w() - 10.f), 64.f,
                    fontSize, 4, true);
        SetUiTextString(k.label, label);
        if (k.label.text && (k.rect.w() > 100.f || fontSize <= 15)) {
            if (Text_set_resizeTextForBestFit.valid()) CallI<void>(Text_set_resizeTextForBestFit, k.label.text, true);
            if (Text_set_resizeTextMinSize.valid()) CallI<void>(Text_set_resizeTextMinSize, k.label.text, 10);
            if (Text_set_resizeTextMaxSize.valid()) CallI<void>(Text_set_resizeTextMaxSize, k.label.text, fontSize);
        }
        kbKeys.push_back(k);
    };

    const char* r1[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"};
    for (int c = 0; c < 10; c++) {
        float x0 = -280.f + (float) c * 84.f;
        addKey(x0, x0 + 76.f, 160.f, r1[c], r1[c], 0, 22);
    }
    const char* r2[] = {"Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P"};
    const char* r2o[] = {"q", "w", "e", "r", "t", "y", "u", "i", "o", "p"};
    for (int c = 0; c < 10; c++) {
        float x0 = -280.f + (float) c * 84.f;
        addKey(x0, x0 + 76.f, 72.f, r2[c], r2o[c], 0, 22);
    }
    const char* r3[] = {"A", "S", "D", "F", "G", "H", "J", "K", "L"};
    const char* r3o[] = {"a", "s", "d", "f", "g", "h", "j", "k", "l"};
    for (int c = 0; c < 9; c++) {
        float x0 = -238.f + (float) c * 84.f;
        addKey(x0, x0 + 76.f, -16.f, r3[c], r3o[c], 0, 22);
    }
    const char* r4[] = {"Z", "X", "C", "V", "B", "N", "M", ",", ".", "?"};
    const char* r4o[] = {"z", "x", "c", "v", "b", "n", "m", ",", ".", "?"};
    for (int c = 0; c < 10; c++) {
        float x0 = -280.f + (float) c * 84.f;
        addKey(x0, x0 + 76.f, -104.f, r4[c], r4o[c], 0, 22);
    }
    addKey(-280.f, -36.f, -196.f, "SPACE", " ", 0, 15);
    addKey(-28.f, 132.f, -196.f, "BACKSPACE", nullptr, 2, 14);
    addKey(140.f, 216.f, -196.f, "CLEAR", nullptr, 3, 14);
    addKey(224.f, 384.f, -196.f, "CANCEL", nullptr, 4, 15);
    addKey(392.f, 552.f, -196.f, "DONE", nullptr, 5, 17);

    kbHoverT.assign(kbKeys.size(), 0.f);
    kbPressT.assign(kbKeys.size(), 0.f);
    SetGoActive(kbPanel.go, false);
    SetGoActive(kbPreviewBg.go, false);
    SetGoActive(kbPreviewT.go, false);
    SetGoActive(kbHintT.go, false);
    for (auto& k : kbKeys) {
        SetGoActive(k.bg.go, false);
        SetGoActive(k.label.go, false);
    }
}

void Menu::HideNormalContentForKeyboard() {
    if (!uiCreated) return;
    for (int i = 0; i < ITEM_SLOTS; i++) {
        SetGoActive(itemGlow[i].go, false);
        SetGoActive(itemBg[i].go, false);
        SetGoActive(itemTrack[i].go, false);
        SetGoActive(itemFill[i].go, false);
        SetGoActive(itemThumb[i].go, false);
        SetGoActive(itemAccent[i].go, false);
        SetGoActive(itemValBg[i].go, false);
        SetGoActive(itemT[i].go, false);
        SetGoActive(itemValT[i].go, false);
    }
    SetGoActive(descBg.go, false);
    SetGoActive(descAccent.go, false);
    SetGoActive(descTitleT.go, false);
    SetGoActive(descT.go, false);
    SetGoActive(footerT.go, false);
    SetGoActive(pageT.go, false);
    SetGoActive(prevBg.go, false);
    SetGoActive(nextBg.go, false);
    SetGoActive(prevT.go, false);
    SetGoActive(nextT.go, false);
    SetGoActive(closeBg.go, false);
    SetGoActive(closeT.go, false);
    SetGoActive(homeBg.go, false);
    SetGoActive(backBg.go, false);
    SetGoActive(homeT.go, false);
    SetGoActive(backT.go, false);
    SetGoActive(pageTrackBg.go, false);
    SetGoActive(pageThumbBg.go, false);
    SetGoActive(searchBg.go, false);
    SetGoActive(searchT.go, false);
    SetGoActive(handheldBg.go, false);
    SetGoActive(handheldT.go, false);
    for (int g = 0; g < MAX_GROUPS; g++) {
        SetGoActive(grpBg[g].go, false);
        SetGoActive(grpAccent[g].go, false);
        SetGoActive(grpT[g].go, false);
    }
}

void Menu::SetKeyboardUiVisible(bool on) {
    if (kbUiShown == on) return;
    if (on) {
        if (!uiCreated || !uiRoot) return;
        if (kbKeys.empty()) BuildKeyboardUI();
        if (kbKeys.empty()) return;
        kbUiShown = true;
        kbHover = -1;
        kbLastHover = -2;
        hoverSlot = -1;
        dragSliderSlot = -1;
        kbHoverT.assign(kbKeys.size(), 0.f);
        kbPressT.assign(kbKeys.size(), 0.f);
        HideNormalContentForKeyboard();
        SetUiImageColor(kbPanel, Color(0.030f, 0.042f, 0.082f, 0.995f), true);
        SetUiImageColor(kbPreviewBg, Color(0.070f, 0.100f, 0.195f, 0.995f), true);
        SetUiTextColor(kbPreviewT, Color(0.98f, 0.99f, 1.f, 1.f), true);
        SetUiTextColor(kbHintT, Color(0.82f, 0.89f, 1.f, 1.f), true);
        SetGoActive(kbPanel.go, true);
        SetGoActive(kbPreviewBg.go, true);
        SetGoActive(kbPreviewT.go, true);
        SetGoActive(kbHintT.go, true);
        for (auto& k : kbKeys) {
            SetGoActive(k.bg.go, true);
            SetGoActive(k.label.go, true);
        }
        uiDirtyText = true;
        RefreshKeyboard(0.f);
    } else {
        kbUiShown = false;
        kbHover = -1;
        kbLastHover = -2;
        SetGoActive(kbPanel.go, false);
        SetGoActive(kbPreviewBg.go, false);
        SetGoActive(kbPreviewT.go, false);
        SetGoActive(kbHintT.go, false);
        for (auto& k : kbKeys) {
            SetGoActive(k.bg.go, false);
            SetGoActive(k.label.go, false);
            ScaleUiOne(k.bg);
            ScaleUiOne(k.label);
        }
        kbHoverT.clear();
        kbPressT.clear();
        if (uiCreated) {
            RefreshLayout();
            uiDirtyText = true;
        }
    }
}

int Menu::HitTestKeyboard(float px, float py) const {
    for (int i = (int) kbKeys.size() - 1; i >= 0; i--) {
        if (kbKeys[(size_t) i].rect.contains(px, py)) return i;
    }
    return -1;
}

void Menu::RefreshKeyboard(float rd) {
    if (!kbUiShown || !uiCreated || kbKeys.empty()) return;
    Color acc = Accent(1.f);
    SetUiImageColor(kbPanel, Color(0.030f, 0.042f, 0.082f, 0.995f));
    SetUiImageColor(kbPreviewBg, Color(0.070f, 0.100f, 0.195f, 0.995f));

    std::string typed = searchTyping ? searchDraft : SB::TypedTtsText();
    std::string pv;
    bool touchMode = input.xrActive && uiAnchorMode >= 3;
    if (typed.empty()) {
        if (touchMode)
            pv = searchTyping ? "Search mods: touch keys with your free hand to type..."
                              : "Robot Voice Text: touch keys with your free hand to type...";
        else
            pv = searchTyping ? "Search mods: point at keys and pull Trigger to type..."
                              : "Robot Voice Text: point at keys and pull Trigger to type...";
    } else {
        std::string shown = typed;
        if (shown.size() > 72) shown = "..." + shown.substr(shown.size() - 68);
        pv = shown + "_";
    }
    SetUiTextString(kbPreviewT, pv);
    char hint[256];
    if (searchTyping) {
        snprintf(hint, sizeof(hint),
                 "Search Mods  |  %zu / 40 chars  |  %s types  |  DONE searches  |  CANCEL restores",
                 typed.size(), touchMode ? "Touch" : "Trigger");
    } else {
        snprintf(hint, sizeof(hint),
                 "Robot Voice  |  %zu / %d chars  |  %s types  |  DONE saves  |  CANCEL restores",
                 typed.size(), SB::TtsMaxChars(), touchMode ? "Touch" : "Trigger");
    }
    SetUiTextString(kbHintT, hint);

    float kH = rd > 0.f ? 1.f - std::exp(-rd * 18.f) : 1.f;
    float kP = rd > 0.f ? std::exp(-rd * 10.f) : 0.f;
    for (size_t i = 0; i < kbKeys.size(); i++) {
        KbKey& k = kbKeys[i];
        float target = (kbHover == (int) i) ? 1.f : 0.f;
        if (i < kbHoverT.size()) {
            kbHoverT[i] += (target - kbHoverT[i]) * kH;
            // Snap once settled so settled keys stop producing tiny scale/color changes.
            if (std::fabs(target - kbHoverT[i]) < 0.002f) kbHoverT[i] = target;
        }
        if (i < kbPressT.size()) {
            if (rd > 0.f) kbPressT[i] *= kP;
            if (kbPressT[i] < 0.01f) kbPressT[i] = 0.f;
        }
        float h = i < kbHoverT.size() ? kbHoverT[i] : 0.f;
        float p = i < kbPressT.size() ? kbPressT[i] : 0.f;
        Color base, hov, tcol(1.f, 1.f, 1.f, 1.f);
        if (k.action == 4) {
            base = Color(0.44f, 0.10f, 0.14f, 0.99f);
            hov = Color(0.78f, 0.20f, 0.26f, 1.f);
            tcol = Color(1.f, 0.94f, 0.94f, 1.f);
        } else if (k.action == 5) {
            base = Color(0.075f, 0.46f, 0.28f, 0.99f);
            hov = Color(0.16f, 0.76f, 0.48f, 1.f);
            tcol = Color(0.96f, 1.f, 0.98f, 1.f);
        } else if (k.action == 3) {
            base = Color(0.36f, 0.27f, 0.11f, 0.99f);
            hov = Color(0.62f, 0.47f, 0.19f, 1.f);
            tcol = Color(1.f, 0.97f, 0.88f, 1.f);
        } else if (k.action == 2) {
            base = Color(0.17f, 0.20f, 0.34f, 0.99f);
            hov = Color(0.30f, 0.42f, 0.68f, 1.f);
        } else {
            base = Color(0.15f, 0.19f, 0.33f, 0.99f);
            hov = ColLerp(Color(0.26f, 0.46f, 0.82f, 1.f), acc, 0.16f);
        }
        Color c = ColLerp(base, hov, h);
        if (p > 0.f) c = ColLerp(c, ColScale(c, 0.55f), p * 0.65f);
        c.a = 1.f;
        SetUiImageColor(k.bg, c);
        Color tc = ColLerp(tcol, Color(1.f, 1.f, 1.f, 1.f), h * 0.35f);
        tc.a = 1.f;
        SetUiTextColor(k.label, tc);
        float sc = 1.f + h * 0.045f - p * 0.06f;
        ScaleUiImage(k.bg, sc, sc);
        ScaleUiText(k.label, sc, sc);
    }
}

void Menu::HandleKeyboardPointer() {
    kbHover = -1;
    bool inside = false;
    bool hitPlane = false;
    bool touchValid = false;
    Vector3 px{};
    if (input.xrActive && uiAnchorMode >= 3) {
        touchValid = HandTouchLocal(px, inside);
        if (touchValid) hitPlane = true;
    }
    if (!touchValid && input.hasRay && uiRootTr) {
        hitPlane = MenuPointerLocal(px, inside);
    }
    if (inside) kbHover = HitTestKeyboard(px.x, px.y);
    if (touchValid) {
        // v4.9.3: press latch - fire once per press when the fingertip is over a key,
        // even if the press began just outside the key.
        input.clickHeld = uiTouchDown;
        bool fire = false;
        if (uiTouchDown && !uiTouchPressFired && kbHover >= 0) {
            fire = true;
            uiTouchPressFired = true;
            Log("handheld touch key: idx=%d px=(%.0f,%.0f)", kbHover, px.x, px.y);
        }
        input.clickEdge = fire;
    }
    Vector3 dotPos{};
    Color dotCol = Color(1.f, 0.72f, 0.42f, 1.f);
    if (hitPlane && !touchValid) {
        dotPos = TransformPoint(uiRootTr, Vector3(px.x, px.y, kPointerPlaneZ));
        if (inside) dotCol = kbHover >= 0 ? Accent(1.f) : Color(0.72f, 0.80f, 0.96f, 1.f);
    }
    if (touchValid) {
        // Handheld: keep the visible ball pinned to the free hand (never hidden)
        // and tint it green on press / accent on key hover.
        Color tc = Color(1.f, 0.72f, 0.36f, 1.f);
        if (uiTouchDown) tc = Color(0.30f, 1.f, 0.56f, 1.f);
        else if (inside && kbHover >= 0) tc = Accent(1.f);
        else if (inside) tc = Color(1.f, 0.88f, 0.48f, 1.f);
        Vector3 tp = uiTouchPointValid ? uiTouchPoint
                                       : TransformPoint(uiRootTr, Vector3(px.x, px.y, -8.f));
        UpdatePointerDot(tp, true, tc);
        UpdatePointerLine(Vector3(0, 0, 0), Vector3(0, 0, 0), false, Color(1, 1, 1, 1));
    } else if (input.xrActive) {
        if (hitPlane) {
            UpdatePointerDot(dotPos, true, dotCol);
            UpdatePointerLine(input.ray.origin, dotPos, true, dotCol);
        } else {
            UpdatePointerDot(Vector3(0, 0, 0), false, Color(1, 1, 1, 1));
            UpdatePointerLine(Vector3(0, 0, 0), Vector3(0, 0, 0), false, Color(1, 1, 1, 1));
        }
    } else {
        UpdatePointerLine(Vector3(0, 0, 0), Vector3(0, 0, 0), false, Color(1, 1, 1, 1));
    }
    if (input.xrActive && kbHover != kbLastHover) {
        if (kbHover >= 0 && realNow - sfxLastHoverAt > 0.04f) {
            PlayUiSound(SFX_HOVER, 0.65f);
            sfxLastHoverAt = realNow;
        }
        kbLastHover = kbHover;
    }
    if (input.clickEdge) {
        input.clickEdge = false;
        if (kbHover >= 0 && kbHover < (int) kbKeys.size()) {
            KbKey& k = kbKeys[(size_t) kbHover];
            if ((size_t) kbHover < kbPressT.size()) kbPressT[(size_t) kbHover] = 1.f;
            Haptic(0.32f, 0.025f);
            auto appendTyped = [&](const std::string& s) {
                if (!searchTyping) {
                    SB::TtsTypingAppend(s);
                    uiDirtyText = true;
                    return;
                }
                for (unsigned char ch : s) {
                    if (ch < 32 || ch > 126) continue;
                    if (searchDraft.size() >= 40) break;
                    if (ch == ' ' && (searchDraft.empty() || searchDraft.back() == ' ')) continue;
                    searchDraft.push_back((char) ch);
                }
                uiDirtyText = true;
            };
            if (k.action == 0) {
                PlayUiSound(SFX_CLICK, 0.62f);
                appendTyped(k.out);
            } else if (k.action == 1) {
                PlayUiSound(SFX_CLICK, 0.62f);
                appendTyped(" ");
            } else if (k.action == 2) {
                PlayUiSound(SFX_CLICK, 0.52f);
                if (searchTyping) {
                    if (!searchDraft.empty()) searchDraft.pop_back();
                    uiDirtyText = true;
                } else {
                    SB::TtsTypingBackspace();
                    uiDirtyText = true;
                }
            } else if (k.action == 3) {
                PlayUiSound(SFX_CYCLE, 0.6f);
                if (searchTyping) {
                    searchDraft.clear();
                    uiDirtyText = true;
                } else {
                    SB::TtsTypingClear();
                    uiDirtyText = true;
                }
            } else if (k.action == 4) {
                PlayUiSound(SFX_OFF, 0.8f);
                kbHover = -1;
                if (searchTyping) CloseSearchKeyboard(false);
                else SB::CloseTtsKeyboard(false);
                uiDirtyText = true;
            } else if (k.action == 5) {
                PlayUiSound(SFX_ON, 0.85f);
                kbHover = -1;
                if (searchTyping) CloseSearchKeyboard(true);
                else SB::CloseTtsKeyboard(true);
                uiDirtyText = true;
            }
        }
    }
}

void Menu::HandleMenuPointer() {
    hoverSlot = -1;
    if (!open || !uiRoot) {
        UpdatePointerDot(Vector3(0, 0, 0), false, Color(1, 1, 1, 1));
        UpdatePointerLine(Vector3(0, 0, 0), Vector3(0, 0, 0), false, Color(1, 1, 1, 1));
        ResetHandTouch();
        dragSliderSlot = -1;
        return;
    }
    if ((SB::TtsKeyboardOpen() || searchTyping) && !kbKeys.empty()) {
        HandleKeyboardPointer();
        return;
    }

    // ---- quick navigation: R-Stick pages, L-Stick categories, keyboard on desktop
    // While the dropdown popup is open, R-Stick / Up-Down scroll the option list instead.
    if (ddOpenSlot >= 0) {
        navPageDir = 0;
        navCatDir = 0;
        if (input.xrActive) {
            int dir = input.rightStick.y < -0.55f ? 1 : (input.rightStick.y > 0.55f ? -1 : 0);
            if (dir != 0) {
                if (navPageDir != dir) {
                    navPageDir = dir;
                    ScrollDropdown(dir);
                    navPageRepeatAt = realNow + 0.34f;
                } else if (realNow >= navPageRepeatAt) {
                    navPageRepeatAt = realNow + 0.17f;
                    ScrollDropdown(dir);
                }
            } else {
                navPageDir = 0;
                navPageRepeatAt = 0.f;
            }
        } else {
            int dir = 0;
            bool b = false;
            if (InputKey(274, Input_GetKeyDown, b) && b) dir = 1;        // DownArrow
            else if (InputKey(281, Input_GetKeyDown, b) && b) dir = 1;   // PageDown
            else if (InputKey(273, Input_GetKeyDown, b) && b) dir = -1;  // UpArrow
            else if (InputKey(280, Input_GetKeyDown, b) && b) dir = -1;  // PageUp
            if (dir != 0) ScrollDropdown(dir);
        }
    } else if (dragSliderSlot < 0) {
        int nCatsNav = std::min((int) cats.size(), MAX_CATS);
        if (input.xrActive) {
            int dir = input.rightStick.y < -0.55f ? 1 : (input.rightStick.y > 0.55f ? -1 : 0);
            if (dir != 0) {
                if (navPageDir != dir) {
                    navPageDir = dir;
                    int before = page;
                    SetPage(page + dir, dir);
                    navPageRepeatAt = realNow + 0.34f;
                    if (page != before) uiPageBounce = 1.f;
                } else if (realNow >= navPageRepeatAt) {
                    navPageRepeatAt = realNow + 0.17f;
                    int before = page;
                    SetPage(page + dir, dir);
                    if (page != before) uiPageBounce = 1.f;
                }
            } else {
                navPageDir = 0;
                navPageRepeatAt = 0.f;
            }
            int cdir = input.leftStick.x > 0.55f ? 1 : (input.leftStick.x < -0.55f ? -1 : 0);
            if (cdir != 0) {
                if (navCatDir != cdir) {
                    navCatDir = cdir;
                    if (nCatsNav > 0) SetCategory((catIndex + cdir + nCatsNav) % nCatsNav);
                    navCatRepeatAt = realNow + 0.38f;
                } else if (realNow >= navCatRepeatAt) {
                    navCatRepeatAt = realNow + 0.20f;
                    if (nCatsNav > 0) SetCategory((catIndex + cdir + nCatsNav) % nCatsNav);
                }
            } else {
                navCatDir = 0;
                navCatRepeatAt = 0.f;
            }
        } else {
            navPageDir = 0;
            navCatDir = 0;
            auto keyDown = [](int code) {
                bool b = false;
                return InputKey(code, Input_GetKeyDown, b) && b;
            };
            bool nextPage = keyDown(281) || keyDown(274);   // PageDown / DownArrow
            bool prevPage = keyDown(280) || keyDown(273);   // PageUp / UpArrow
            bool nextCat = keyDown(275) || keyDown(9);      // RightArrow / Tab
            bool prevCat = keyDown(276);                    // LeftArrow
            if (nextPage) { int before = page; SetPage(page + 1, 1); if (page != before) uiPageBounce = 1.f; }
            else if (prevPage) { int before = page; SetPage(page - 1, -1); if (page != before) uiPageBounce = 1.f; }
            else if (nextCat) { if (nCatsNav > 0) SetCategory((catIndex + 1) % nCatsNav); }
            else if (prevCat) { if (nCatsNav > 0) SetCategory((catIndex - 1 + nCatsNav) % nCatsNav); }
        }
    }

    bool inside = false;
    bool hitPlane = false;
    bool touchValid = false;
    Vector3 px{};
    Vector3 dotPos{};
    Color dotCol = Color(1.f, 0.55f, 0.3f, 1.f);
    if (input.xrActive && uiAnchorMode >= 3) {
        touchValid = HandTouchLocal(px, inside);
        if (touchValid) hitPlane = true;
    }
    if (!touchValid && input.hasRay && uiRootTr) {
        hitPlane = MenuPointerLocal(px, inside);
    }
    if (inside) {
        int newHover = HitTestUI(px.x, px.y);
        if (newHover != hoverSlot) {
            hoverSlot = newHover;
            uiDirtyText = true;
            uiNextColorRefresh = 0.f; // hover changes refresh colours immediately
        }
    }
    if (touchValid) {
        // v4.9.3: press latch - a press fires once on the control currently under the
        // fingertip. If the press started in a gap or slightly off a control, sliding
        // onto a control while still pressed activates it (no missed taps), and
        // dragging across controls during one press never fires twice.
        input.clickHeld = uiTouchDown;
        bool fire = false;
        if (uiTouchDown && !uiTouchPressFired && hoverSlot >= 0) {
            fire = true;
            uiTouchPressFired = true;
            Log("handheld touch click: slot=%d px=(%.0f,%.0f)", hoverSlot, px.x, px.y);
        }
        input.clickEdge = fire;
    }
    if (ddOpenSlot >= 0) {
        ddHoverOpt = (inside && hoverSlot >= 400 && hoverSlot < 400 + DD_SLOTS) ? ddScroll + (hoverSlot - 400) : -1;
    }
    if (hitPlane && !touchValid) {
        dotPos = TransformPoint(uiRootTr, Vector3(px.x, px.y, kPointerPlaneZ));
        if (inside) dotCol = Accent(1.f);
    }
    if (touchValid) {
        // Handheld: keep the visible ball pinned to the free hand (never hidden)
        // and tint it green on press / accent on control hover.
        Color tc = Color(1.f, 0.72f, 0.36f, 1.f);
        if (uiTouchDown) tc = Color(0.30f, 1.f, 0.56f, 1.f);
        else if (inside && hoverSlot >= 0) tc = Accent(1.f);
        else if (inside) tc = Color(1.f, 0.88f, 0.48f, 1.f);
        Vector3 tp = uiTouchPointValid ? uiTouchPoint
                                       : TransformPoint(uiRootTr, Vector3(px.x, px.y, -8.f));
        UpdatePointerDot(tp, true, tc);
        UpdatePointerLine(Vector3(0, 0, 0), Vector3(0, 0, 0), false, Color(1, 1, 1, 1));
    } else if (input.xrActive) {
        if (hitPlane) {
            UpdatePointerDot(dotPos, true, dotCol);
            UpdatePointerLine(input.ray.origin, dotPos, true, dotCol);
        } else {
            UpdatePointerDot(Vector3(0, 0, 0), false, Color(1, 1, 1, 1));
            UpdatePointerLine(Vector3(0, 0, 0), Vector3(0, 0, 0), false, Color(1, 1, 1, 1));
        }
    } else {
        UpdatePointerLine(Vector3(0, 0, 0), Vector3(0, 0, 0), false, Color(1, 1, 1, 1));
    }
    if (input.xrActive && dragSliderSlot < 0) {
        if (hoverSlot != sfxLastHoverSlot) {
            if (hoverSlot >= 0 && realNow - sfxLastHoverAt > 0.045f) {
                PlayUiSound(SFX_HOVER, 0.75f);
                sfxLastHoverAt = realNow;
            }
            sfxLastHoverSlot = hoverSlot;
        }
    } else if (input.xrActive && dragSliderSlot >= 0) {
        sfxLastHoverSlot = hoverSlot;
    }

    // ---- scrollbar drag: press & hold on the track, move up/down to scrub pages
    if (dragSliderSlot == 203) {
        int nMods = cats.empty() ? 0 : VisibleModCount(catIndex);
        int pages = std::max(1, (nMods + ITEM_SLOTS - 1) / ITEM_SLOTS);
        if (pages <= 1) {
            dragSliderSlot = -1;
        } else {
            if (!input.clickHeld) {
                input.clickEdge = false;
                dragSliderSlot = -1;
                if (hitPlane) ScrubPageFromY(px.y, true);
                else {
                    PlayUiSound(SFX_PAGE);
                    Notify("Page " + std::to_string(page + 1) + " / " + std::to_string(pages), 1.2f);
                }
            } else if (hitPlane) {
                ScrubPageFromY(px.y, false);
            }
            return;
        }
    }

    // ---- slider drag: press & hold on a slider row, move pointer along it
    if (dragSliderSlot >= 100 && dragSliderSlot < 100 + ITEM_SLOTS && !cats.empty()) {
        int i = dragSliderSlot - 100;
        Mod* mp = VisibleModAt(catIndex, page * ITEM_SLOTS + i);
        if (!mp || mp->type != ModType::Slider) {
            dragSliderSlot = -1;
        } else {
            Mod& m = *mp;
            if (hitPlane) {
                Rect r = ItemRect(i);
                float left = RowSliderLeft(r), right = RowSliderRight(r);
                float t = (px.x - left) / std::max(1.f, right - left);
                t = std::max(0.f, std::min(1.f, t));
                float before = m.sliderVal;
                SetSliderValue(m, m.sliderMin + t * (m.sliderMax - m.sliderMin), false);
                if (std::fabs(m.sliderVal - before) > 1e-6f) {
                    if (i >= 0 && i < ITEM_SLOTS) {
                        uiFlashT[i] = std::max(uiFlashT[i], 0.55f);
                        uiPressT[MAX_CATS + i] = std::max(uiPressT[MAX_CATS + i], 0.5f);
                    }
                    if (realNow - sfxLastHoverAt > 0.055f) {
                        PlayUiSound(SFX_HOVER, 0.5f);
                        sfxLastHoverAt = realNow;
                    }
                }
            }
            if (!input.clickHeld) {
                input.clickEdge = false;
                dragSliderSlot = -1;
                PlayUiSound(SFX_CYCLE, 0.8f);
                Haptic(0.35f, 0.03f);
                Notify(ModLabel(m), 1.3f);
            } else if (i >= 0 && i < ITEM_SLOTS) {
                uiPressT[MAX_CATS + i] = std::max(uiPressT[MAX_CATS + i], 0.45f);
            }
            return;
        }
    }

    // v5.0: B (right controller secondary) or F key over a mod row toggles its favorite pin.
    bool favToggle = false;
    if (input.rightSecondaryEdge) {
        favToggle = true;
        input.rightSecondaryEdge = false;
    } else if (!input.xrActive) {
        bool fb = false;
        if (InputKey(102, Input_GetKeyDown, fb) && fb) favToggle = true;
    }
    if (favToggle && hoverSlot >= 100 && hoverSlot < 100 + ITEM_SLOTS && !cats.empty()) {
        int i = hoverSlot - 100;
        Mod* mp = VisibleModAt(catIndex, page * ITEM_SLOTS + i);
        if (mp) {
            ToggleFavorite(*mp);
            PlayUiSound(mp->favorite ? SFX_ON : SFX_OFF, 0.8f);
            Haptic(0.25f, 0.025f);
        }
    }
    if (input.clickEdge) {
        input.clickEdge = false;
        if (hoverSlot >= 100 && hoverSlot < 100 + ITEM_SLOTS && !cats.empty()) {
            int i = hoverSlot - 100;
            Mod* mp = VisibleModAt(catIndex, page * ITEM_SLOTS + i);
            if (mp && mp->type == ModType::Slider) {
                Mod& m = *mp;
                if (hitPlane) {
                    dragSliderSlot = hoverSlot;
                    Rect r = ItemRect(i);
                    float left = RowSliderLeft(r), right = RowSliderRight(r);
                    float t = (px.x - left) / std::max(1.f, right - left);
                    t = std::max(0.f, std::min(1.f, t));
                    float before = m.sliderVal;
                    SetSliderValue(m, m.sliderMin + t * (m.sliderMax - m.sliderMin), false);
                    uiPressT[MAX_CATS + i] = 1.f;
                    uiFlashT[i] = 1.f;
                    uiAnimActive = true;
                    if (realNow - sfxLastHoverAt > 0.03f) {
                        PlayUiSound(SFX_CLICK, 0.72f);
                        sfxLastHoverAt = realNow;
                    }
                    Haptic(0.35f, 0.03f);
                    if (std::fabs(m.sliderVal - before) > 1e-6f) uiDirtyText = true;
                }
                return;
            }
        }
        if (hoverSlot == 203 && !cats.empty()) {
            int nMods = VisibleModCount(catIndex);
            int pages = std::max(1, (nMods + ITEM_SLOTS - 1) / ITEM_SLOTS);
            if (pages > 1) {
                float trackH = kScrollTopY - kScrollBotY;
                float vis = std::max(1.f, (float) ITEM_SLOTS / (float) std::max(1, nMods));
                float th = std::max(28.f, trackH * std::min(1.f, vis));
                float frac = (float) page / (float) (pages - 1);
                float thumbCy = kScrollTopY - th * 0.5f - frac * (trackH - th);
                dragSliderSlot = 203;
                if (hitPlane && std::fabs(px.y - thumbCy) <= th * 0.5f + 8.f) {
                    pageBarDragOffset = px.y - thumbCy;
                } else {
                    pageBarDragOffset = 0.f;
                    if (hitPlane) ScrubPageFromY(px.y, false);
                }
                PlayUiSound(SFX_CLICK, 0.7f);
                if (uiHaptics) Haptic(0.3f, 0.03f);
            }
            return;
        }
        if (hoverSlot >= 0) {
            HandleSlotClick(hoverSlot);
            Haptic(0.45f, 0.05f);
        }
    }
}

} // namespace UM

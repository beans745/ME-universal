#include "UniversalMenu.hpp"
#include "UniversalMenuStore.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace UM {

namespace {

std::vector<std::string> SplitPipe(const std::string& s, size_t maxParts) {
    std::vector<std::string> out;
    size_t pos = 0;
    while (pos <= s.size() && out.size() < maxParts) {
        size_t nxt = s.find('|', pos);
        if (nxt == std::string::npos || out.size() + 1 == maxParts) {
            out.push_back(s.substr(pos));
            break;
        }
        out.push_back(s.substr(pos, nxt - pos));
        pos = nxt + 1;
    }
    return out;
}

std::string FloatText(float v) {
    char b[40];
    snprintf(b, sizeof(b), "%.4f", (double) v);
    return std::string(b);
}

Mod* FindModInCat(Menu& menu, int cat, const std::string& id) {
    if (cat < 0 || cat >= (int) menu.cats.size()) return nullptr;
    for (Mod& m : menu.cats[(size_t) cat].mods)
        if (m.id == id) return &m;
    return nullptr;
}

bool IsProfileStateMod(const Mod& m) {
    if (m.type != ModType::Toggle && m.type != ModType::Cycle && m.type != ModType::Slider) return false;
    if (m.id == "resetall" || m.id == "panic" || m.id == "close" || m.id == "reloadui") return false;
    return true;
}

// Restore one saved toggle/cycle/slider value through the mod's callback so
// the underlying menu feature actually re-applies. Returns true if a callback
// fired (value changed).
bool ApplyStateValue(Mod& m, char kind, bool b, int i, float f) {
    if (m.type == ModType::Toggle && kind == 't') {
        if (m.enabled == b) return false;
        m.enabled = b;
        if (m.onToggle) m.onToggle(b);
        return true;
    }
    if (m.type == ModType::Cycle && kind == 'c') {
        if (m.values.empty()) return false;
        if (i < 0) i = 0;
        if (i >= (int) m.values.size()) i = (int) m.values.size() - 1;
        if (m.cycleIndex == i) return false;
        m.cycleIndex = i;
        if (m.onCycle) m.onCycle(i);
        return true;
    }
    if (m.type == ModType::Slider && kind == 's') {
        if (f < m.sliderMin) f = m.sliderMin;
        if (f > m.sliderMax) f = m.sliderMax;
        if (std::fabs(m.sliderVal - f) < 1e-5f) return false;
        m.sliderVal = f;
        if (m.onSlide) m.onSlide(f);
        return true;
    }
    return false;
}

bool ParseInt(const std::string& s, int& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    long v = strtol(s.c_str(), &end, 10);
    if (!end || end == s.c_str()) return false;
    out = (int) v;
    return true;
}

bool ParseFloat(const std::string& s, float& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    float v = strtof(s.c_str(), &end);
    if (!end || end == s.c_str()) return false;
    out = v;
    return true;
}

void PersistFavorites(Menu& menu) {
    std::vector<std::string> favs;
    for (int c = 0; c < (int) menu.cats.size() && c < Menu::MAX_CATS; c++) {
        for (const Mod& m : menu.cats[(size_t) c].mods) {
            if (!m.favorite) continue;
            favs.push_back(std::to_string(c) + "|" + m.id);
        }
    }
    UM::Store::Set("favs", favs);
}

void PersistRecents(Menu& menu) {
    std::vector<std::string> recs;
    for (int c = 0; c < Menu::MAX_CATS; c++) {
        for (const std::string& id : menu.recentByCat[c]) {
            if (id.empty()) continue;
            recs.push_back(std::to_string(c) + "|" + id);
        }
    }
    UM::Store::Set("recents", recs);
}

} // namespace

bool Menu::IsPersistedSettingId(const std::string& id) const {
    static const char* kIds[] = {
            "theme", "uistyle", "uianchor", "uipack", "uimute", "uivol",
            "scale", "dist", "haptics", "showfps", "notifs",
            "uiglow", "uiambient", "uitransition", "reducemotion", "opacity", "animspeed", "asciibg",
            "esp_self", "esp_color", "esp_tags", "esp_tag_mode", "esp_tag_color",
            "esp_tag_scale", "esp_tag_dist", "esprange", "espsize", "espalpha", "esptracerwidth",
            "cos_sync_auto", "cos_me_allow_remote", "cos_sync_tryon",
            nullptr
    };
    for (int i = 0; kIds[i]; i++)
        if (id == kIds[i]) return true;
    return false;
}

void Menu::SaveStoreState() {
    if (cats.empty()) return;
    std::vector<std::string> settings;
    for (int c = 0; c < (int) cats.size() && c < MAX_CATS; c++) {
        for (const Mod& m : cats[(size_t) c].mods) {
            if (!IsPersistedSettingId(m.id)) continue;
            std::string val;
            char kind = 't';
            if (m.type == ModType::Toggle) {
                kind = 't';
                val = m.enabled ? "1" : "0";
            } else if (m.type == ModType::Cycle) {
                kind = 'c';
                val = std::to_string(m.cycleIndex);
            } else if (m.type == ModType::Slider) {
                kind = 's';
                val = FloatText(m.sliderVal);
            } else {
                continue;
            }
            settings.push_back(std::to_string(c) + "|" + m.id + "|" + kind + "|" + val);
        }
    }
    UM::Store::Set("settings", settings);
    PersistFavorites(*this);
    PersistRecents(*this);
}

void Menu::LoadStoreState() {
    if (cats.empty()) return;
    UM::Store::Init();

    // ---- favorites
    for (int c = 0; c < (int) cats.size() && c < MAX_CATS; c++)
        for (Mod& m : cats[(size_t) c].mods) m.favorite = false;
    for (const std::string& line : UM::Store::Get("favs")) {
        auto p = SplitPipe(line, 2);
        if (p.size() < 2) continue;
        int c = 0;
        if (!ParseInt(p[0], c)) continue;
        Mod* m = FindModInCat(*this, c, p[1]);
        if (m) m->favorite = true;
    }

    // ---- recents
    for (int c = 0; c < MAX_CATS; c++) recentByCat[c].clear();
    for (const std::string& line : UM::Store::Get("recents")) {
        auto p = SplitPipe(line, 2);
        if (p.size() < 2) continue;
        int c = 0;
        if (!ParseInt(p[0], c) || c < 0 || c >= MAX_CATS) continue;
        if (!FindModInCat(*this, c, p[1])) continue;
        auto& v = recentByCat[c];
        if (std::find(v.begin(), v.end(), p[1]) == v.end() && v.size() < 8) v.push_back(p[1]);
    }

    // ---- persisted settings (theme/style/sounds/ESP)
    for (const std::string& line : UM::Store::Get("settings")) {
        auto p = SplitPipe(line, 4);
        if (p.size() < 4) continue;
        int c = 0;
        if (!ParseInt(p[0], c)) continue;
        if (!IsPersistedSettingId(p[1])) continue;
        Mod* m = FindModInCat(*this, c, p[1]);
        if (!m) continue;
        char kind = p[2].empty() ? 't' : p[2][0];
        bool b = false;
        int i = 0;
        float f = 0.f;
        if (kind == 't') {
            b = (p[3] == "1" || p[3] == "true");
        } else if (kind == 'c') {
            if (!ParseInt(p[3], i)) continue;
        } else if (kind == 's') {
            if (!ParseFloat(p[3], f)) continue;
        } else {
            continue;
        }
        ApplyStateValue(*m, kind, b, i, f);
    }

    // ---- saved mod profiles
    for (int slot = 0; slot < 3; slot++) {
        modProfiles[slot].states.clear();
        for (const std::string& line : UM::Store::Get("profile" + std::to_string(slot))) {
            auto p = SplitPipe(line, 4);
            if (p.size() < 4) continue;
            SavedModState st;
            if (!ParseInt(p[0], st.cat)) continue;
            st.id = p[1];
            st.kind = p[2].empty() ? 't' : p[2][0];
            if (st.kind == 't') {
                st.b = (p[3] == "1" || p[3] == "true");
            } else if (st.kind == 'c') {
                if (!ParseInt(p[3], st.i)) continue;
            } else if (st.kind == 's') {
                if (!ParseFloat(p[3], st.f)) continue;
            } else {
                continue;
            }
            if (FindModInCat(*this, st.cat, st.id)) modProfiles[slot].states.push_back(st);
        }
    }

    // ---- net spawner modes / presets
    {
        int slot = 0;
        if (ParseInt(UM::Store::GetOne("netpreset_slot", "0"), slot)) {
            if (slot < 0) slot = 0;
            if (slot > 2) slot = 2;
            netPresetSlot = slot;
        }
        if (Mod* m = FindMod("netpreset_slot")) m->cycleIndex = netPresetSlot;
        for (int s = 0; s < 3; s++) {
            netPresets[s] = NetSpawnPreset{};
            std::string line = UM::Store::GetOne("netpreset" + std::to_string(s), "");
            if (line.empty()) continue;
            auto p = SplitPipe(line, 3);
            if (p.size() < 3) continue;
            int where = 0, kind = 0;
            if (!ParseInt(p[0], where) || !ParseInt(p[1], kind)) continue;
            if (where < 0 || where > 2) where = 0;
            if (kind < 0 || kind > 2) kind = 0;
            if (p[2].empty()) continue;
            netPresets[s].valid = true;
            netPresets[s].target = p[2];
            netPresets[s].where = where;
            netPresets[s].kind = kind;
        }
        std::string mode = UM::Store::GetOne("netspawn_mode", "");
        if (!mode.empty()) {
            auto p = SplitPipe(mode, 2);
            if (p.size() >= 2) {
                int where = 0, kind = 0;
                if (ParseInt(p[0], where) && ParseInt(p[1], kind)) {
                    if (where >= 0 && where <= 2) netSpawnWhere = where;
                    if (kind >= 0 && kind <= 2) netSpawnKind = kind;
                }
            }
        }
        NetSpawnSyncModeMods();
    }

    // Favorites/recents/group layout may have changed since BuildMods cached them.
    storeLoaded = true;
    modCacheEpoch++;
    if (catIndex >= 0 && catIndex < (int) cats.size()) {
        const auto& gs = GroupNames(catIndex);
        if (catGroup[catIndex] < 0 || catGroup[catIndex] >= (int) gs.size()) catGroup[catIndex] = 0;
    }
    uiDirtyLayout = true;
    uiDirtyText = true;
    Log("store loaded: favorites=%zu recentCats=%d profileSlots=%zu/%zu/%zu",
        UM::Store::Get("favs").size(), (int) recentByCat[0].size() + (int) recentByCat[1].size(),
        modProfiles[0].states.size(), modProfiles[1].states.size(), modProfiles[2].states.size());
}

void Menu::RefreshGroupAfterModListChange() {
    modCacheEpoch++;
    if (catIndex >= 0 && catIndex < (int) cats.size() && catIndex < MAX_CATS) {
        const auto& gs = GroupNames(catIndex);
        if (catGroup[catIndex] < 0 || catGroup[catIndex] >= (int) gs.size()) catGroup[catIndex] = 0;
        if (!searchActive) {
            int n = (int) VisibleMods(catIndex).size();
            int pages = std::max(1, (n + ITEM_SLOTS - 1) / ITEM_SLOTS);
            if (page < 0) page = 0;
            if (page >= pages) page = pages - 1;
        }
    }
    if (searchActive) searchEpoch = -1;
    uiDirtyLayout = true;
    uiDirtyText = true;
}

void Menu::ToggleFavorite(Mod& m) {
    m.favorite = !m.favorite;
    PersistFavorites(*this);
    std::string label = m.label;
    Notify((m.favorite ? "Added to Favorites: " : "Removed from Favorites: ") + label, 1.8f);
    Log("favorites: %s '%s'", m.favorite ? "add" : "remove", m.id.c_str());
    RefreshGroupAfterModListChange();
}

void Menu::RecordRecentMod(int cat, const std::string& id) {
    if (cat < 0 || cat >= MAX_CATS || id.empty()) return;
    if (id == "close" || id == "panic" || id == "resetall" || id == "reloadui") return;
    if (!FindModInCat(*this, cat, id)) return;
    auto& v = recentByCat[cat];
    v.erase(std::remove(v.begin(), v.end(), id), v.end());
    v.insert(v.begin(), id);
    if (v.size() > 8) v.resize(8);
    PersistRecents(*this);
    RefreshGroupAfterModListChange();
}

void Menu::SaveProfile(int slot) {
    if (slot < 0 || slot >= 3) slot = 0;
    profileSlot = slot;
    ModProfile& p = modProfiles[slot];
    p.states.clear();
    std::vector<std::string> lines;
    for (int c = 0; c < (int) cats.size() && c < MAX_CATS; c++) {
        for (const Mod& m : cats[(size_t) c].mods) {
            if (!IsProfileStateMod(m)) continue;
            SavedModState st;
            st.cat = c;
            st.id = m.id;
            std::string val;
            if (m.type == ModType::Toggle) {
                st.kind = 't';
                st.b = m.enabled;
                val = m.enabled ? "1" : "0";
            } else if (m.type == ModType::Cycle) {
                st.kind = 'c';
                st.i = m.cycleIndex;
                val = std::to_string(m.cycleIndex);
            } else if (m.type == ModType::Slider) {
                st.kind = 's';
                st.f = m.sliderVal;
                val = FloatText(m.sliderVal);
            }
            p.states.push_back(st);
            lines.push_back(std::to_string(c) + "|" + m.id + "|" + std::string(1, st.kind) + "|" + val);
        }
    }
    UM::Store::Set("profile" + std::to_string(slot), lines);
    Notify("Profile " + std::to_string(slot + 1) + " saved (" + std::to_string(p.states.size()) + " mods)", 2.4f);
    Log("profile save: slot=%d mods=%zu", slot + 1, p.states.size());
}

void Menu::ApplyProfile(int slot) {
    if (slot < 0 || slot >= 3) slot = 0;
    profileSlot = slot;
    if (Mod* sm = FindMod("profile_slot")) sm->cycleIndex = profileSlot;
    const ModProfile& p = modProfiles[slot];
    if (p.states.empty()) {
        Notify("Profile " + std::to_string(slot + 1) + " is empty - save it first", 2.6f);
        return;
    }
    int applied = 0, missing = 0, changed = 0;
    for (const SavedModState& st : p.states) {
        Mod* m = FindModInCat(*this, st.cat, st.id);
        if (!m) { missing++; continue; }
        applied++;
        if (ApplyStateValue(*m, st.kind, st.b, st.i, st.f)) changed++;
    }
    // Keep the auto-outfit toggles mutually exclusive even if a hand-edited file
    // listed both as ON.
    Mod* ac = FindMod("cos_auto_cycle");
    Mod* ar = FindMod("cos_auto_random");
    if (ac && ar && ac->enabled && ar->enabled) {
        ar->enabled = false;
        if (ar->onToggle) ar->onToggle(false);
    }
    RefreshGroupAfterModListChange();
    Notify("Profile " + std::to_string(slot + 1) + " loaded: " + std::to_string(applied) +
           " mod(s), " + std::to_string(changed) + " changed" +
           (missing > 0 ? " (" + std::to_string(missing) + " unavailable)" : ""), 3.2f);
    Log("profile load: slot=%d applied=%d changed=%d missing=%d", slot + 1, applied, changed, missing);
}

void Menu::DeleteProfile(int slot) {
    if (slot < 0 || slot >= 3) slot = 0;
    size_t n = modProfiles[slot].states.size();
    modProfiles[slot].states.clear();
    UM::Store::Remove("profile" + std::to_string(slot));
    Notify("Profile " + std::to_string(slot + 1) + " cleared (" + std::to_string(n) + " mods removed)", 2.2f);
    Log("profile delete: slot=%d had=%zu", slot + 1, n);
}

void Menu::ShowProfileInfo() {
    std::string s = "Profiles (active slot " + std::to_string(profileSlot + 1) + "):";
    for (int i = 0; i < 3; i++) {
        s += " | Slot " + std::to_string(i + 1) + ": ";
        if (modProfiles[i].states.empty()) s += "empty";
        else s += std::to_string(modProfiles[i].states.size()) + " mods";
    }
    Notify(s, 4.5f);
    Log("profile info: %s", s.c_str());
}

} // namespace UM

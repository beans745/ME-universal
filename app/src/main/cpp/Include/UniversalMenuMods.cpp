#include "UniversalMenu.hpp"
#include "Soundboard.hpp"
#include "UniversalMenuStore.hpp"
#include <cctype>
#include <cstdio>
#include <memory>

namespace UM {

static float g_uiScaleTable[] = {0.75f, 0.9f, 1.0f, 1.15f, 1.3f, 1.5f};
static float g_uiDistTable[] = {0.9f, 1.1f, 1.3f, 1.6f, 2.0f};

// Assigns each mod to a sub-tab group (category -> sub-tab). Runs once after every
// mod builder has populated the categories so individual AddMod/AddSlider call
// sites do not need to know about UI grouping.
void Menu::AssignGroups() {
    modCacheEpoch++; // v4.3.2: invalidate cached group / visible-mod lists
    auto has = [](const std::string& id, std::initializer_list<const char*> list) {
        for (const char* s : list) if (id == s) return true;
        return false;
    };
    auto starts = [](const std::string& s, const char* p) { return s.rfind(p, 0) == 0; };
    for (int c = 0; c < (int) cats.size(); c++) {
        for (Mod& m : cats[c].mods) {
            const std::string& id = m.id;
            std::string g;
            switch (c) {
            case 0:
                if (has(id, {"theme", "prevtheme", "nextstyle", "prevstyle", "randtheme", "autotheme"})) g = "Themes";
                else if (has(id, {"unstuck", "resetarm", "resetesp"})) g = "Fixes";
                else g = "Menu";
                break;
            case 1:
                if (has(id, {"fly", "flymode", "flyspeedup", "flyspeeddown", "flyspeed", "flyvert",
                             "noclip", "noclipmove", "noclipspeed"})) g = "Fly";
                else if (has(id, {"speed", "speedmult", "velolimit", "sprint", "walkspeed", "speedextra",
                                  "sprintmult", "walkmult", "autowalk", "autowalkspeed", "autojump",
                                  "autojumpforce", "fastswim", "fastfall", "fastfallmult", "freezeplayer",
                                  "launch", "launchpower", "stopmom", "antigrav", "playergravscale",
                                  "floaty", "buoyancy", "spinplayer", "spinplayerspeed"})) g = "Speed";
                else if (has(id, {"tpup", "tpfwd", "tpaim", "tpdown", "up10", "fwd5", "tpdistance",
                                  "u1m", "u25m", "u50m", "u100m", "d1m", "d10m", "d25m",
                                  "f1m", "f10m", "f20m", "b3m", "b5m", "l3m", "r3m",
                                  "tporigin", "tpnorth", "tpsouth", "tpeast", "tpwest"})) g = "Teleport";
                else if (has(id, {"savepos", "loadpos", "savepos2", "loadpos2", "savepos3", "loadpos3"})) g = "Save/Load";
                else if (has(id, {"highjump", "superjump", "superjumpfwd", "longjump", "rocketjump",
                                  "jumpforce", "jumpmult"})) g = "Jumps";
                else if (has(id, {"longarms", "armreach", "sticky", "slidey", "slidemult", "slidecontrol",
                                  "slidevel", "unstickmult", "velocitylimit", "uniarm", "uniarm_reset"})) g = "Arms & Physics";
                else if (has(id, {"platcolor", "platformself", "spawnwall", "plat_hands", "plat_aim",
                                  "plat_stairs", "plat_clear"})) g = "Platforms";
                else g = "Movement";
                break;
            case 2:
                if (has(id, {"bindaim", "autoplayer", "nearestplayer", "autorebind", "autorespawn"})) g = "Binding";
                else if (has(id, {"invisible", "nametags", "hideothers", "pscale", "pscalereset",
                                  "playerscaleslider", "unisize", "unisize_preset", "unisize_reset"})) g = "Stealth & Size";
                else if (has(id, {"flingup", "flingfwd", "boostup", "boostfwd", "boostback", "boostleft",
                                  "boostright", "booststop", "spinlocalrig"})) g = "Boost";
                else g = "Player";
                break;
            case 3:
                if (starts(id, "cos_detect") || has(id, {"cos_status", "cos_rescan", "cos_diag"})) g = "Detection";
                else if (has(id, {"cos_give_all", "cos_unlock_all", "cos_lock_all", "cos_restore"})) g = "Unlock";
                else if (starts(id, "cos_preset") || starts(id, "cos_auto") || starts(id, "cos_random")) g = "Presets";
                else if (starts(id, "cos_sync") || starts(id, "cos_me")) g = "Online Sync";
                else g = "Wardrobe";
                break;
            case 4:
                if (has(id, {"esp", "tracers", "esp_self", "esp_color", "esprange", "espsize", "espalpha",
                             "esptracerwidth", "esp_tags", "esp_tag_mode", "esp_tag_color", "esp_tag_scale",
                             "esp_tag_dist"})) g = "ESP";
                else if (has(id, {"lights", "fullbright", "nightvision", "lightpulse", "lightflicker",
                                  "lightnoshadows", "discolights", "lightslider", "lightrangeslider",
                                  "lightr", "lightg", "lightb"})) g = "Lighting";
                else if (has(id, {"noshadows", "urpmainshadow", "urpaddshadow", "shadowcascades", "shadowdist",
                                  "shadowslider", "shadowquality", "aniso", "mainlightmode", "addlightmode"})) g = "Shadows";
                else if (has(id, {"texquality", "mastertex", "skinning", "aa", "pixlights", "hdrmode",
                                  "vsynccycle", "renderscaleslider"})) g = "Quality";
                else g = "Camera & Sky";
                break;
            case 5:
                if (has(id, {"timescale", "timeslider", "slowmo", "pauseworld", "freezephys", "fixeddt",
                             "fixeddtslider", "gravity", "gravslider", "gravityreset", "zerog", "reverseg",
                             "highg", "gravitydir"})) g = "Time & Gravity";
                else if (has(id, {"fpscap", "unlockfps", "battery"})) g = "Performance";
                else if (has(id, {"objnograv", "objlevitate", "objgravmode", "wakeall", "sleepall",
                                  "zerovelall", "stopspinall", "pushallup", "pushalldown", "pushallfwd",
                                  "pushallback", "pushallleft", "pushallright", "boostall", "worldobjdrag",
                                  "worldobjmass", "worldobjslow", "worldspeedcap", "worldangulardamp",
                                  "worldobjlift", "worldobjangcap"})) g = "Objects";
                else g = "World";
                break;
            case 6:
                if (starts(id, "combat_") || has(id, {"aurapush", "aurapull", "nearlaunch", "nearfreeze",
                                                      "nearslow", "auraforce", "auraradius", "shoveforce",
                                                      "spinforce", "upforce"})) g = "Auras";
                else if (starts(id, "aim")) g = "Aim";
                else g = "Blasts";
                break;
            case 7:
                if (starts(id, "sb_custom")) g = "Custom Sounds";
                else if (starts(id, "sb_tts")) g = "Robot Voice";
                else if (starts(id, "sb")) g = "Soundboard";
                else if (starts(id, "ui")) g = "UI Sounds";
                else g = "World Audio";
                break;
            case 8:
                if (starts(id, "profile")) g = "Profiles";
                else if (starts(id, "theme_") || id == "themenext") g = "Themes";
                else if (starts(id, "style_") || id == "randstyle") g = "Styles";
                else if (starts(id, "webgui")) g = "Web GUI";
                else if (has(id, {"haptics", "showfps", "notifs", "uihaptics", "haptictest", "animdemo",
                                  "autostyle", "animspeed", "uiambient", "uiglow", "uitransition",
                                  "uitestall"})) g = "Feedback";
                else g = "Interface";
                break;
            case 9:
                if (starts(id, "netprefab") || starts(id, "netspawn") || starts(id, "netscan") ||
                    starts(id, "netpreset")) g = "Net Prefabs";
                else if (starts(id, "srv_admin")) g = "Admin & Owner";
                else if (starts(id, "srv_room")) g = "Room Control";
                else if (starts(id, "srv_sync") || starts(id, "srv_event")) g = "Sync & Events";
                else if (starts(id, "srv_player")) g = "Players";
                else g = "Server Tools";
                break;
            case 11:
                if (starts(id, "troll_net_")) g = "Lobby Pranks";
                else if (starts(id, "lag_target") || has(id, {"lag_next_target", "lag_prev_target", "lag_status"})) g = "Target";
                else if (starts(id, "lag_game") || starts(id, "lag_prefab")) g = "Game Lag";
                else g = "Lag Flood";
                break;
            default:
                if (isTdib || c == tdibCat) {
                    if (has(id, {"tdib_longarms", "tdib_highjump", "tdib_speedlimit", "tdib_scale",
                                 "tdib_colour", "tdib_handplatforms", "tdib_tpnext"})) g = "Player";
                    else if (has(id, {"tdib_god", "tdib_nobleed", "tdib_heal"})) g = "Survival";
                    else if (starts(id, "tdib_grenade")) g = "Grenades";
                    else if (starts(id, "tdib_armory") || has(id, {"tdib_instantarmory", "tdib_requisition"})) g = "Armory";
                    else if (starts(id, "tdib_net_")) g = "Network & Identity";
                    else if (starts(id, "tdib_")) g = "Weapons";
                    else g = "General";
                } else if (isFg || c == fgCat) {
                    if (starts(id, "net_") || has(id, {"fg_setmaster", "fg_kickall", "fg_lagall"})) g = "Network";
                    else if (starts(id, "fg_fly") || has(id, {"fg_rtfly", "fg_flytoggle", "fg_nocliptoggle",
                                                              "fg_gravityoff"})) g = "Movement";
                    else if (has(id, {"fg_platcolor", "fg_handplatforms", "punchpower", "punchrange", "rigsmooth"}))
                        g = "Platforms & Combat";
                    else g = "General";
                } else if (isGt || c == gtCat) {
                    if (starts(id, "gt_sync_")) g = "Rig Sync";
                    else if (has(id, {"gt_longarms_scale", "gt_platforms", "gt_tracer_nearest"})) g = "Player";
                    else if (starts(id, "gt_net_")) g = "Room & Network";
                    else g = "Room & Network";
                } else if (isAc || c == acCat) {
                    if (starts(id, "ac_net_")) g = "Network";
                    else if (id == "ac_platforms") g = "Platforms";
                    else if (has(id, {"ac_extendhitboxes", "ac_spinbot"})) g = "Combat";
                    else g = "Movement";
                } else if (isDumb || c == dumbCat) {
                    if (starts(id, "dumb_gun")) g = "Weapons";
                    else if (has(id, {"dumb_esp", "dumb_tracers", "dumb_tpnpc", "dumb_respawn"})) g = "ESP & World";
                    else if (id == "dumb_handplatforms") g = "Platforms";
                    else g = "Player";
                } else if (isKord || c == kordCat) {
                    if (has(id, {"kord_esp", "kord_tracers"})) g = "ESP";
                    else if (has(id, {"kord_lurkerinfo", "kord_spawnerinfo", "kord_pull_lurker",
                                      "kord_clear_lurkers"})) g = "Lurkers";
                    else if (starts(id, "kord_")) {
                        if (has(id, {"kord_longarms", "kord_highjump", "kord_speedlimit", "kord_slidey",
                                     "kord_scale"})) g = "Player";
                        else g = "Server & Network";
                    } else g = "General";
                } else {
                    if (has(id, {"gen_info", "gen_rescan", "gen_copylog", "gen_bindself", "gen_bindnearest"})) g = "Diagnostics";
                    else if (has(id, {"gen_esp", "gen_tracers", "gen_espmode", "gen_reapplyesp",
                                      "gen_clearoverlay"})) g = "ESP & Tracers";
                    else if (has(id, {"gen_tpforward", "gen_unstuck", "gen_platforms", "gen_fly",
                                      "gen_noclip"})) g = "Movement";
                    else g = "Universal";
                }
                break;
            }
            m.group = g;
        }
        // Guarantee at most MAX_GROUPS distinct sub-tabs per category. v5.0 reserves
        // two slots for the virtual Favorites / Recent groups appended in GroupNames().
        std::vector<std::string> uniq;
        for (const Mod& m : cats[c].mods)
            if (std::find(uniq.begin(), uniq.end(), m.group) == uniq.end()) uniq.push_back(m.group);
        if ((int) uniq.size() > MAX_GROUPS - 2) {
            std::vector<std::string> keep(uniq.begin(), uniq.begin() + (MAX_GROUPS - 2));
            for (Mod& m : cats[c].mods) {
                if (std::find(keep.begin(), keep.end(), m.group) == keep.end()) m.group = "More";
            }
        }
    }
}

void Menu::BuildMods() {
    modCacheEpoch++; // v4.3.2: invalidate cached group / visible-mod lists
    cats.clear();
    // Universal categories 0..7 + Settings(8) + Server(9) + game/Universal tab (10) + Trolling(11).
    // Always 12 cats so the shared UI layout stays identical in every supported and
    // unknown game; the per-game tab stays at index 10.
    cats.resize(12);
    cats[0].name = "Main";
    cats[1].name = "Movement";
    cats[2].name = "Player";
    cats[3].name = "Cosmetics";
    cats[4].name = "Visuals";
    cats[5].name = "World";
    cats[6].name = "Combat";
    cats[7].name = "Audio";
    cats[8].name = "Settings";
    cats[9].name = "Server";
    cats[10].name = "Universal";
    cats[11].name = "Trolling";
    fgCat = -1;
    gtCat = -1;
    acCat = -1;
    tdibCat = -1;
    dumbCat = -1;
    kordCat = -1;
    genericCat = -1;
    if (isFg) {
        cats[10].name = "Fearing Gorilla";
        fgCat = 10;
    } else if (isGt) {
        cats[10].name = "Gorilla Tag";
        gtCat = 10;
    } else if (isAc) {
        cats[10].name = "Animal Company";
        acCat = 10;
    } else if (isTdib) {
        cats[10].name = "The Day It Began";
        tdibCat = 10;
    } else if (isDumb) {
        cats[10].name = "Dumb Fun Sandbox";
        dumbCat = 10;
    } else if (isKord) {
        cats[10].name = "Kord";
        kordCat = 10;
    } else {
        // Unknown Unity IL2CPP game: keep the Universal fallback tab at index 10.
        isGeneric = true;
        genericCat = 10;
    }

    // ---------------- Main ----------------
    AddMod(0, "close", "Close Menu", ModType::Action, nullptr, [this]() {
        open = false;
        uiDirtyText = true;
    });
    AddMod(0, "recenter", "Recenter Menu", ModType::Action, nullptr, [this]() {
        ApplyUiScale();
        uiDirtyLayout = true;
        uiDirtyText = true;
        Notify("Menu recentered", 1.5f);
    });
    AddMod(0, "handheldmenu", "Handheld Menu (Left Hand)", ModType::Toggle, [this](bool on) {
        SetUiAnchor(on ? 3 : 0);
        Notify(on ? "Handheld menu: left hand (touch)" : "Menu position: world lock", 1.6f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Gorilla Tag-style handheld menu, ON by default: the panel follows your left hand, stays angled toward your face and is pressed directly with your right hand (no ray pointer). Touch a row to select it and hold to drag sliders. Turn off for the normal world-locked pointer menu. Settings > Menu Position also offers Handheld Right Hand and the older On Left/Right Hand modes.");
    AddMod(0, "resetall", "Reset All Mods", ModType::Action, nullptr, [this]() {
        ResetAllMods();
    });

    // ---------------- Movement ----------------
    AddMod(1, "fly", "Fly", ModType::Toggle, [this](bool on) {
        flyEnabled = on;
        hasLastPos = false;
        if (on) {
            if (playerRb && IsAlive(playerRb)) {
                RBSetUseGravity(playerRb, false);
                RBSetVelocity(playerRb, Vector3(0, 0, 0));
            }
            Notify("Fly: L-stick move / R-stick up-down (flat: WASD, Space, Ctrl)", 4.f);
        } else {
            if (playerRb && IsAlive(playerRb)) RBSetUseGravity(playerRb, !antiGravOn);
            ZeroPlayerVelocity();
        }
    }, nullptr, nullptr, {}, false, nullptr,
        "Free-fly with the sticks: left stick moves, right stick up/down. Fly Mode changes the flight style (Normal, Smooth, Trigger Boost, 3D Look, Glide). Collisions still apply unless Noclip is active and right trigger is held.");
    AddMod(1, "speed", "Speed Boost", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static const float kMul[] = {1.f, 1.5f, 2.f, 3.f, 5.f, 8.f};
        speedMult = kMul[idx < 6 ? idx : 0];
        hasLastPos = false;
    }, {"Off", "1.5x", "2x", "3x", "5x", "8x"});
    AddMod(1, "noclip", "Noclip", ModType::Toggle, [this](bool on) {
        ToggleNoclip(on);
    });
    AddMod(1, "freezeplayer", "Freeze Player", ModType::Toggle, [this](bool on) {
        ToggleFreezePlayer(on);
    });
    AddMod(1, "tpup", "Teleport Up +3m", ModType::Action, nullptr, [this]() {
        if (!playerGO || !IsAlive(playerGO)) { Notify("No player detected - use Player > Bind", 2.f); return; }
        SetPlayerPos(PlayerPos() + Vector3(0, 3.f, 0));
        ZeroPlayerVelocity();
        hasLastPos = false;
        Notify("Teleported up", 1.5f);
    });
    AddMod(1, "tpfwd", "Teleport Forward", ModType::Action, nullptr, [this]() {
        if (!playerGO || !IsAlive(playerGO)) { Notify("No player detected - use Player > Bind", 2.f); return; }
        Vector3 dir = (camT && IsAlive(camT)) ? GetForward(camT) : Vector3(0, 0, 1);
        float dist = tpDistance > 0.2f ? tpDistance : 3.f;
        SetPlayerPos(PlayerPos() + dir * dist);
        ZeroPlayerVelocity();
        hasLastPos = false;
        char b[64];
        snprintf(b, sizeof(b), "Teleported forward %.1fm", dist);
        Notify(b, 1.5f);
    });
    AddMod(1, "tpaim", "Teleport to Aim", ModType::Action, nullptr, [this]() {
        if (!playerGO || !IsAlive(playerGO)) { Notify("No player detected - use Player > Bind", 2.f); return; }
        Ray r = input.hasRay ? input.ray : CamRay();
        RaycastHit hit{};
        Vector3 dest;
        if (RaycastWorld(r, hit)) dest = hit.point + Vector3(0, 0.3f, 0);
        else dest = r.origin + r.direction * 6.f;
        SetPlayerPos(dest);
        ZeroPlayerVelocity();
        hasLastPos = false;
        Notify("Teleported to aim", 1.5f);
    });
    AddMod(1, "savepos", "Save Position", ModType::Action, nullptr, [this]() {
        if (!playerGO || !IsAlive(playerGO)) { Notify("No player detected", 2.f); return; }
        savedPos = PlayerPos();
        hasSavedPos = true;
        Notify("Position saved", 1.5f);
    });
    AddMod(1, "loadpos", "Load Position", ModType::Action, nullptr, [this]() {
        if (!hasSavedPos) { Notify("No saved position", 2.f); return; }
        if (!playerGO || !IsAlive(playerGO)) { Notify("No player detected", 2.f); return; }
        SetPlayerPos(savedPos);
        ZeroPlayerVelocity();
        hasLastPos = false;
        Notify("Position loaded", 1.5f);
    });

    // ---------------- Player ----------------
    AddMod(2, "bindaim", "Bind Player (Aim)", ModType::Action, nullptr, [this]() {
        pendingBind = true;
        open = false;
        uiDirtyText = true;
        Notify("Aim at your player body and press Trigger / Left Click", 6.f);
    });
    AddMod(2, "autoplayer", "Auto-Detect Player", ModType::Action, nullptr, [this]() {
        manualPlayer = false;
        playerGO = playerT = playerRb = playerCC = nullptr;
        hasLastPos = false;
        EnsurePlayer(true);
        if (playerGO) Notify("Auto-detected: " + NameOf(playerGO), 3.f);
        else Notify("No player body found near camera", 3.f);
    });
    AddMod(2, "nearestplayer", "Set Player: Nearest Body", ModType::Action, nullptr, [this]() {
        BindPlayerNearest();
    });

    // ---------------- Gun ----------------
    AddMod(3, "guntp", "Gun: Teleport", ModType::Toggle, [this](bool on) { gunTeleport = on; });
    AddMod(3, "gunplat", "Gun: Spawn Platform", ModType::Toggle, [this](bool on) {
        gunPlatform = on;
        if (!on && !gunCube) ClearSpawned();
    });
    AddMod(3, "guncube", "Gun: Spawn Cube", ModType::Toggle, [this](bool on) {
        gunCube = on;
        if (!on && !gunPlatform) ClearSpawned();
    });
    AddMod(3, "gungrab", "Gun: Grab Object", ModType::Toggle, [this](bool on) {
        gunGrab = on;
        if (!on) ReleaseGrab();
    });
    AddMod(3, "gunfreeze", "Gun: Freeze Object", ModType::Toggle, [this](bool on) {
        gunFreeze = on;
        if (!on) {
            for (auto& s : gunFrozenList)
                if (s.rb && IsAlive(s.rb)) RBSetIsKinematic(s.rb, s.wasKinematic);
            gunFrozenList.clear();
        }
    });
    AddMod(3, "gundelete", "Gun: Delete Object", ModType::Toggle, [this](bool on) { gunDelete = on; },
           nullptr, nullptr, {}, true);

    // ---------------- Visuals ----------------
    AddMod(4, "esp", "ESP Chams", ModType::Toggle, [this](bool on) {
        espEnabled = on;
        espNextScan = 0.f;
        if (!on && !tracersEnabled && !espTagsOn && !NetPrefabScannerActive()) overlayCleanupPending = true;
    });
    AddMod(4, "tracers", "Tracers", ModType::Toggle, [this](bool on) {
        tracersEnabled = on;
        espNextScan = 0.f;
        if (!on && !espEnabled && !espTagsOn && !NetPrefabScannerActive()) overlayCleanupPending = true;
    });
    AddMod(4, "esp_self", "ESP: Include Self", ModType::Toggle, [this](bool on) {
        espSelfOn = on;
        espNextScan = 0.f;
    });
    AddMod(4, "esp_color", "ESP Color Mode", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        espColorMode = idx < 0 ? 0 : (idx > 2 ? 2 : idx);
    }, {"Distance", "Palette", "Rainbow"});
    AddMod(4, "esp_tags", "ESP: Player Tags", ModType::Toggle, [this](bool on) {
        espTagsOn = on;
        espNextScan = 0.f;
        if (!on && !espEnabled && !tracersEnabled && !NetPrefabScannerActive()) overlayCleanupPending = true;
    }, nullptr, nullptr, {}, false, nullptr,
           "Shows floating world-space labels above nearby players with their name and distance. Works with or without ESP chams/tracers; names come from the game's own player name field when available.");
    AddMod(4, "esp_tag_mode", "ESP Tag Mode", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        espTagMode = idx < 0 ? 0 : (idx > 2 ? 2 : idx);
    }, {"Name + Distance", "Name Only", "Distance Only"});
    AddMod(4, "esp_tag_color", "ESP Tag Color", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        espTagColorMode = idx < 0 ? 0 : (idx > 5 ? 5 : idx);
    }, {"ESP Color", "White", "Green", "Red", "Yellow", "Cyan"});
    AddMod(4, "lights", "Lights Out", ModType::Toggle, [this](bool on) { ToggleLights(on); });
    AddMod(4, "fov", "Camera FOV", ModType::Cycle, nullptr, nullptr, [this](int idx) { SetFovIdx(idx); },
           {"Off", "60", "70", "80", "90", "100", "110", "120"});
    AddMod(4, "farclip", "Far Clip Plane", ModType::Cycle, nullptr, nullptr, [this](int idx) { SetFarIdx(idx); },
           {"Off", "150", "300", "600", "1200", "3000"});
    AddMod(4, "fog", "Fog Off", ModType::Toggle, [this](bool on) {
        if (on) {
            if (!fogOffActive) {
                baseFog = RSGetFog();
                baseFogSet = true;
                fogOffActive = true;
            }
            RSSetFog(false);
        } else if (fogOffActive) {
            fogOffActive = false;
            if (baseFogSet) RSSetFog(baseFog);
        }
    });

    // ---------------- World ----------------
    AddMod(5, "timescale", "Time Scale", ModType::Cycle, nullptr, nullptr, [this](int idx) { SetTimeScaleIdx(idx); },
           {"1x (normal)", "0.5x", "0.25x", "0.1x", "0x (freeze)", "2x", "3x"});
    AddMod(5, "gravity", "World Gravity", ModType::Cycle, nullptr, nullptr, [this](int idx) { SetGravityIdx(idx); },
           {"Normal", "0.5x", "0.25x", "0x", "2x", "3x", "-1x"});
    AddMod(5, "fpscap", "FPS Cap", ModType::Cycle, nullptr, nullptr, [this](int idx) { SetFpsCapIdx(idx); },
           {"Off", "30", "45", "60", "72", "90", "120", "144"});
    AddMod(5, "mute", "Mute Audio", ModType::Toggle, [this](bool on) {
        if (on) {
            if (!baseAudioSet) { baseAudioVol = ALGetVolume(); baseAudioSet = true; }
            ALSetVolume(0.f);
        } else if (baseAudioSet) {
            ALSetVolume(baseAudioVol);
            baseAudioSet = false;
        }
    });
    AddMod(5, "freezephys", "Freeze Physics", ModType::Toggle, [this](bool on) { ToggleFreezePhysics(on); });
    AddMod(1, "platcolor", "Platform Color", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        ApplyPlatformColorIdx(idx);
    }, {"Black", "White", "Red", "Green", "Blue", "Yellow", "Magenta", "Cyan",
        "Rainbow", "Neon Pulse", "Plasma", "Gold", "Emerald", "Violet", "Fire", "Ice"}, false, nullptr,
        "Color/style used by all cool platforms (hand platforms, Spawn Platform at Feet/Aim/Stairs, Gun platform). Indices 0-7 are solid colors; Rainbow/Neon Pulse/Plasma/Gold/Emerald/Violet/Fire/Ice animate the glow and core.");

    // ---------------- Settings ----------------
    AddMod(8, "scale", "Menu Scale", ModType::Cycle, nullptr, nullptr, [this](int idx) { SetMenuScaleIdx(idx); },
           {"0.75x", "0.9x", "1.0x", "1.15x", "1.3x", "1.5x"});
    AddMod(8, "dist", "Menu Distance", ModType::Cycle, nullptr, nullptr, [this](int idx) { SetMenuDistIdx(idx); },
           {"0.9m", "1.1m", "1.3m", "1.6m", "2.0m"});
    AddMod(8, "haptics", "Haptics", ModType::Toggle, [this](bool on) { haptics = on; });
    AddMod(8, "showfps", "Show FPS", ModType::Toggle, [this](bool on) {
        showFps = on;
        uiDirtyText = true;
        nextHeaderRefresh = 0.f;
    });
    AddMod(8, "notifs", "Notifications", ModType::Toggle, [this](bool on) { notifications = on; uiDirtyText = true; });
    AddMod(8, "uistyle", "Menu Style", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        ApplyUiStyle(idx);
    }, {"Galaxy", "Classic", "Rounded", "Glass", "Minimal", "Bold", "Neon Pulse", "Compact",
        "Aurora", "Terminal", "Luxe"});
    AddMod(8, "uianchor", "Menu Position", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        SetUiAnchor(idx);
    }, {"World Lock", "On Left Hand", "On Right Hand", "Handheld (Left Hand)", "Handheld (Right Hand)"});

    // Defaults shown in the UI (state flags already default to true / index 2).
    if (auto* m = FindMod("haptics")) m->enabled = true;
    if (auto* m = FindMod("showfps")) m->enabled = true;
    if (auto* m = FindMod("notifs")) m->enabled = true;
    if (auto* m = FindMod("handheldmenu")) m->enabled = true;
    if (auto* m = FindMod("uianchor")) m->cycleIndex = 3;
    if (auto* m = FindMod("scale")) m->cycleIndex = menuScaleIdx;
    if (auto* m = FindMod("dist")) m->cycleIndex = menuDistIdx;

    BuildExtraMods();
    BuildMoreMods();
    if (auto* m = FindMod("gunlaser")) m->enabled = gunLaserOn;
    BuildServerMods();
    BuildGameTabs();
    BuildUniversalExtras();
    BuildHugeMods();
    BuildLagMods();
    BuildTrollMods();
    BuildCosmeticMods();
    NetSpawnSyncMod();
    // v5.0 mod profiles (slot selector + save/load/delete/info).
    AddMod(8, "profile_slot", "Profile Slot", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        profileSlot = idx < 0 ? 0 : (idx > 2 ? 2 : idx);
        Notify("Profile slot: " + std::to_string(profileSlot + 1), 1.6f);
    }, {"Slot 1", "Slot 2", "Slot 3"}, false, nullptr,
        "Selects which of the three mod profile slots Save / Load / Delete operates on. Each slot stores the ON/OFF state of every toggle plus every cycle choice and slider value (one-shot action buttons are not saved).");
    AddMod(8, "profile_save", "Profile: Save Current", ModType::Action, nullptr, [this]() {
        SaveProfile(profileSlot);
    }, nullptr, {}, false, nullptr,
        "Saves the current ON/OFF state of every toggle plus every cycle choice and slider value into the active profile slot. Stored on the device and restored on the next launch.");
    AddMod(8, "profile_load", "Profile: Load Active Slot", ModType::Action, nullptr, [this]() {
        ApplyProfile(profileSlot);
    }, nullptr, {}, false, nullptr,
        "Applies the active profile slot: toggles, cycles and sliders are restored through each mod's own callback so the features actually change. Mods that no longer exist are skipped.");
    AddMod(8, "profile_delete", "Profile: Delete Active Slot", ModType::Action, nullptr, [this]() {
        DeleteProfile(profileSlot);
    }, nullptr, {}, false, nullptr,
        "Clears the active profile slot and removes it from the saved store.");
    AddMod(8, "profile_info", "Profile: Show Slots", ModType::Action, nullptr, [this]() {
        ShowProfileInfo();
    }, nullptr, {}, false, nullptr,
        "Shows the active profile slot and how many mods are saved in each of the three slots.");
    // v4.1.2: upgrade useful multi-option cycles to dropdown selectors (VR popup + web <select>).
    for (const char* id : {"theme", "uistyle", "uianchor", "uitransition", "scale", "dist",
                           "esp_color", "fov", "farclip", "uipack", "sbsound", "sb_custom",
                           "flymode", "srv_admin_mode"}) {
        if (auto* m = FindMod(id)) m->dropdown = true;
    }
    AssignGroups();
}

void Menu::BuildExtraMods() {
    // ======================= MAIN (0) =======================
    AddMod(0, "theme", "UI Theme", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        ApplyTheme(idx);
    }, {"Galaxy", "Neon", "Cyber", "Sunset", "Toxic", "Ice", "Blood", "Gold", "Mono",
        "Emerald", "Vaporwave", "Lava", "Frost", "Royal", "Mint", "Candy", "Matrix",
        "Ocean", "Amber", "Sakura", "Void", "Aurora", "Midnight", "Solar", "Crimson",
        "Forest", "Neon Pink", "Platinum", "Cosmic", "Rainbow",
        "Cobalt", "Magma", "Jade", "Rose Gold", "Abyss", "Citrus", "Lavender", "Titanium",
        "Firefly", "Glacier", "Royal Blood", "Hologram"});
    AddMod(0, "panic", "Panic Button (Reset+Close)", ModType::Action, nullptr, [this]() {
        ResetAllMods();
        open = false;
        uiOpenTarget = 0.f;
        uiAnimActive = true;
        Notify("PANIC: all mods disabled", 2.5f);
    }, nullptr, {}, true);
    AddMod(0, "reloadui", "Reload UI", ModType::Action, nullptr, [this]() {
        DestroyUI();
        Notify("UI rebuilding...", 1.5f);
    });
    AddMod(0, "modcount", "Mod Count", ModType::Action, nullptr, [this]() {
        int n = 0;
        for (auto& c : cats) n += (int) c.mods.size();
        Notify(std::to_string(cats.size()) + " categories  |  " + std::to_string(n) + " mods loaded", 4.f);
    });
    AddMod(0, "about", "About ME universal", ModType::Action, nullptr, [this]() {
        int n = 0;
        for (auto& c : cats) n += (int) c.mods.size();
        Notify("ME universal v5.1.3  |  " + std::to_string(n) + " mods  |  Synced cosmetics + try-on room sync + ESP tags + profiles + net presets  |  Y (left) toggle + search", 5.f);
    });

    // ======================= MOVEMENT (1) =======================
    AddMod(1, "highjump", "High Jump", ModType::Toggle, [this](bool on) {
        fgHighJumpOn = on;
        ApplyFgJumpTuning();
        Notify(on ? "High Jump ON" : "High Jump OFF", 1.5f);
    });
    AddMod(1, "longarms", "Long Arms (3x Reach)", ModType::Toggle, [this](bool on) {
        ApplyArmReach(on ? 3.f : 1.f);
        if (auto* s = FindMod("armreach")) s->sliderVal = on ? 3.f : 1.f;
        Notify(on ? "Long Arms ON (3x reach)" : "Long Arms OFF", 1.6f);
    });
    AddSlider(1, "armreach", "Arm Reach", 1.f, 5.f, 0.25f, 1.f, [this](float v) {
        ApplyArmReach(v);
    }, "x", 2);
    AddSlider(1, "speedmult", "Speed Multiplier", 1.f, 5.f, 0.25f, 1.f, [this](float v) {
        speedMult = v;
        hasLastPos = false;
        uiDirtyText = true;
    }, "x", 2);
    AddMod(1, "fastswim", "Fast Swim", ModType::Toggle, [this](bool on) {
        if (isGt) {
            gtSwimOn = on;
            if (on) {
                if (!GtPlayer()) { Notify("Player component not found (enter a game)", 2.f); return; }
                Notify("Fast Swim ON (2.2x while in water)", 1.4f);
            }
            return;
        }
        static float base = -1.f;
        void* p = FgPlayer();
        if (!p) { if (on) Notify("Player component not found (enter a game)", 2.f); return; }
        if (base < 0.f) base = GetInstFloat(p, fgPlayerCls, "swimMultiplier", 1.f);
        SetInstFloat(p, fgPlayerCls, "swimMultiplier", on ? base * 2.5f : base);
        if (on) Notify("Fast Swim ON (2.5x)", 1.4f);
    });
    if (isFg) {
    AddMod(fgCat, "fastclimb", "Climb Power", ModType::Toggle, [this](bool on) {
        static float bRel = -1.f, bWeight = -1.f, bStiff = -1.f;
        auto climbs = FgClimbs();
        if (climbs.empty()) { Notify("Climbing component not found", 2.f); return; }
        if (bRel < 0.f) {
            bRel = GetInstFloat(climbs[0], fgClimbCls, "MaxReleaseVelocity", 10.f);
            bWeight = GetInstFloat(climbs[0], fgClimbCls, "Weight", 1.f);
            bStiff = GetInstFloat(climbs[0], fgClimbCls, "Stiffness", 1.f);
        }
        for (void* c : climbs) {
            SetInstFloat(c, fgClimbCls, "MaxReleaseVelocity", on ? bRel * 2.f : bRel);
            SetInstFloat(c, fgClimbCls, "Weight", on ? bWeight * 0.65f : bWeight);
            SetInstFloat(c, fgClimbCls, "Stiffness", on ? bStiff * 1.3f : bStiff);
        }
    });
    AddMod(fgCat, "climbreach", "Climb Reach", ModType::Toggle, [this](bool on) {
        static float bDist = -1.f;
        auto climbs = FgClimbs();
        if (climbs.empty()) { Notify("Climbing component not found", 2.f); return; }
        if (bDist < 0.f) bDist = GetInstFloat(climbs[0], fgClimbCls, "HandDist", 0.2f);
        for (void* c : climbs) SetInstFloat(c, fgClimbCls, "HandDist", on ? bDist * 1.8f : bDist);
    });
    }
    AddSlider(1, "velolimit", "Velocity Limit", 1.f, 10.f, 0.1f, 1.f, [this](float v) {
        if (v < 1.f) v = 1.f;
        if (isGt) {
            gtVeloLimitVal = v;
            if (GtPlayer()) ApplyGtTuning();
            return;
        }
        static void* baseObj = nullptr;
        static float base = 20.f;
        void* p = FgPlayer();
        if (!p) return;
        if (baseObj != p || !IsAlive(baseObj)) {
            baseObj = p;
            base = GetInstFloat(p, fgPlayerCls, "velocityLimit", 20.f);
            if (!(base > 0.01f) || !std::isfinite(base)) base = 20.f;
        }
        SetInstFloat(p, fgPlayerCls, "velocityLimit", base * v);
    }, "x", 2,
        "Scales the player velocity limit continuously from 1x to 10x. On Gorilla Tag this multiplies the native velocityLimit (0.3 baseline) and stacks with Velocity Limit (GT); on Fearing Gorilla it multiplies the native velocityLimit (20 baseline). High values are very fast; private worlds only.");
    AddSlider(1, "sprint", "Sprint Speed", 1.f, 5.f, 0.1f, 1.f, [this](float v) {
        if (v < 1.f) v = 1.f;
        fgSprintMult = v;
        hasLastPos = false;
        if (isFg) {
            static void* baseObj = nullptr;
            static float base = 6.f;
            void* e = FgEasy();
            if (e) {
                if (baseObj != e || !IsAlive(baseObj)) {
                    baseObj = e;
                    base = GetInstFloat(e, fgEasyCls, "SprintSpeed", 6.f);
                    if (!(base > 0.01f) || !std::isfinite(base)) base = 6.f;
                }
                SetInstFloat(e, fgEasyCls, "SprintSpeed", base * fgSprintMult);
            }
        }
    }, "x", 2,
        "Scales sprint speed continuously from 1x to 5x. On Fearing Gorilla it scales EasyMovement.SprintSpeed from its captured baseline and also feeds the universal speed tick; on other games the multiplier feeds the universal speed tick. 1x restores the original speed.");
    AddSlider(1, "walkspeed", "Walk Speed", 1.f, 5.f, 0.1f, 1.f, [this](float v) {
        if (v < 1.f) v = 1.f;
        fgWalkMult = v;
        hasLastPos = false;
        if (isFg) {
            static void* baseObj = nullptr;
            static float base = 3.f;
            void* e = FgEasy();
            if (e) {
                if (baseObj != e || !IsAlive(baseObj)) {
                    baseObj = e;
                    base = GetInstFloat(e, fgEasyCls, "WalkSpeed", 3.f);
                    if (!(base > 0.01f) || !std::isfinite(base)) base = 3.f;
                }
                SetInstFloat(e, fgEasyCls, "WalkSpeed", base * fgWalkMult);
            }
        }
    }, "x", 2,
        "Scales walk speed continuously from 1x to 5x. On Fearing Gorilla it scales EasyMovement.WalkSpeed from its captured baseline and also feeds the universal speed tick; on other games the multiplier feeds the universal speed tick. 1x restores the original speed.");
    AddSlider(1, "jumpforce", "Jump Force", 1.f, 5.f, 0.1f, 1.f, [this](float v) {
        if (v < 1.f) v = 1.f;
        fgJumpForceMult = v;
        if (isFg) {
            static void* baseObj = nullptr;
            static float base = 5.f;
            void* e = FgEasy();
            if (e) {
                if (baseObj != e || !IsAlive(baseObj)) {
                    baseObj = e;
                    base = GetInstFloat(e, fgEasyCls, "JumpForce", 5.f);
                    if (!(base > 0.01f) || !std::isfinite(base)) base = 5.f;
                }
                SetInstFloat(e, fgEasyCls, "JumpForce", base * fgJumpForceMult);
            }
        }
        ApplyFgJumpTuning(false);
    }, "x", 2,
        "Scales jump force continuously from 1x to 5x. On Fearing Gorilla it scales EasyMovement.JumpForce and Player jumpMultiplier/maxJumpSpeed; on Gorilla Tag it scales maxJumpSpeed/_jumpMultiplier; other games use the shared jump tuning. 1x restores the original jump power.");
    AddMod(1, "launch", "Launch Up", ModType::Action, nullptr, [this]() {
        if (playerRb && IsAlive(playerRb)) {
            RBSetUseGravity(playerRb, true);
            RBWakeUp(playerRb);
            RBSetVelocity(playerRb, Vector3(0, 0, 0));
            RBAddForce(playerRb, Vector3(0, 900.f, 0), 1);
            Notify("Launched!", 1.5f);
            Haptic(0.7f, 0.08f);
        } else Notify("No player rigidbody", 2.f);
    });
    AddMod(1, "stopmom", "Stop Momentum", ModType::Action, nullptr, [this]() {
        ZeroPlayerVelocity();
        Notify("Momentum cleared", 1.5f);
    });
    AddMod(1, "antigrav", "Anti-Gravity (Self)", ModType::Toggle, [this](bool on) {
        antiGravOn = on;
        if (playerRb && IsAlive(playerRb)) {
            RBSetUseGravity(playerRb, !on);
            if (on) RBSetVelocity(playerRb, Vector3(0, 0, 0));
            Notify(on ? "Self gravity OFF" : "Self gravity ON", 1.5f);
        } else Notify("No player rigidbody", 2.f);
    });
    AddMod(1, "sticky", "Sticky Hands", ModType::Toggle, [this](bool on) {
        if (isGt) {
            gtStickyOn = on;
            if (!GtPlayer()) { if (on) Notify("Player component not found (enter a game)", 2.f); return; }
            ApplyGtTuning();
            if (on) Notify("Sticky Hands ON (2x unstick)", 1.4f);
            return;
        }
        static float base = -1.f;
        void* p = FgPlayer();
        if (!p) { if (on) Notify("Player component not found (enter a game)", 2.f); return; }
        if (base < 0.f) base = GetInstFloat(p, fgPlayerCls, "unStickDistance", 1.f);
        SetInstFloat(p, fgPlayerCls, "unStickDistance", on ? base * 2.f : base);
        if (on) Notify("Sticky Hands ON (2x unstick)", 1.4f);
    });
    AddMod(1, "floaty", "Floaty Swim", ModType::Toggle, [this](bool on) {
        if (isGt) {
            gtFloatyOn = on;
            if (!GtPlayer()) { if (on) Notify("Player component not found (enter a game)", 2.f); return; }
            ApplyGtTuning();
            if (on) Notify("Floaty Swim ON (GT buoyancy boosted)", 1.4f);
            return;
        }
        static float base = -1.f;
        void* p = FgPlayer();
        if (!p) { if (on) Notify("Player component not found (enter a game)", 2.f); return; }
        if (base < 0.f) base = GetInstFloat(p, fgPlayerCls, "buoyancy", 1.f);
        SetInstFloat(p, fgPlayerCls, "buoyancy", on ? base * 3.f : base);
        if (on) Notify("Floaty Swim ON (3x buoyancy)", 1.4f);
    });
    AddMod(1, "slidey", "Slidey Hands", ModType::Toggle, [this](bool on) {
        if (isGt) {
            gtSlideyOn = on;
            if (!GtPlayer()) { if (on) Notify("Player component not found (enter a game)", 2.f); return; }
            ApplyGtTuning();
            if (on) Notify("Slidey Hands ON (GT slide boosted)", 1.4f);
            return;
        }
        static float bFac = -1.f, bSlip = -1.f;
        void* p = FgPlayer();
        if (!p) { if (on) Notify("Player component not found (enter a game)", 2.f); return; }
        if (bFac < 0.f) {
            bFac = GetInstFloat(p, fgPlayerCls, "defaultSlideFactor", 1.f);
            bSlip = GetInstFloat(p, fgPlayerCls, "fullSlip", 1.f);
        }
        SetInstFloat(p, fgPlayerCls, "defaultSlideFactor", on ? bFac * 2.f : bFac);
        SetInstFloat(p, fgPlayerCls, "fullSlip", on ? bSlip * 1.5f : bSlip);
        if (on) Notify("Slidey Hands ON", 1.4f);
    });

    // ======================= PLAYER (2) =======================
    AddMod(2, "invisible", "Invisible Player", ModType::Toggle, [this](bool on) {
        TogglePlayerInvisible(on);
    });
    AddMod(2, "nametags", "Hide Nametags", ModType::Toggle, [this](bool on) {
        ToggleNametags(on);
    });
    AddMod(2, "hideothers", "Hide Other Players", ModType::Toggle, [this](bool on) {
        ToggleOtherPlayers(on);
    });
    AddMod(2, "pscale", "Player Size", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static const float k[] = {1.f, 0.75f, 1.25f, 1.5f, 2.f};
        float mult = k[idx < 5 ? idx : 0];
        if (auto* u = FindMod("unisize")) u->sliderVal = mult;
        if (auto* s = FindMod("playerscaleslider")) s->sliderVal = mult;
        ApplyUniversalSize(mult);
    }, {"Off", "0.75x", "1.25x", "1.5x", "2x"}, false, nullptr,
        "Universal player size presets. GT uses the native scaleMultiplier, FG uses its size field, and other Unity games scale the bound player root transform (restored on Off/reset).");
    if (isFg) {
    AddSlider(fgCat, "punchpower", "Punch Power", 1.f, 10.f, 0.25f, 1.f, [this](float v) {
        static float bPlug = -1.f, bHand = -1.f;
        fgPunchPowerMult = v;
        ScanFg();
        void* p = FgPunch();
        auto hands = FindAllByName("PunchMod", "PunchHandManager");
        if (bPlug < 0.f) {
            if (p) bPlug = GetInstFloat(p, fgPunchCls, "strength", 10.f);
            if (!hands.empty()) bHand = GetInstFloat(hands[0], fgPunchHandCls, "strength", 10.f);
        }
        if (p && bPlug >= 0.f) SetInstFloat(p, fgPunchCls, "strength", bPlug * fgPunchPowerMult);
        if (bHand >= 0.f) for (void* h : hands) SetInstFloat(h, fgPunchHandCls, "strength", bHand * fgPunchPowerMult);
    }, "x", 2);
    AddSlider(fgCat, "punchrange", "Punch Range", 1.f, 4.f, 0.1f, 1.f, [this](float v) {
        static float base = -1.f;
        fgPunchRangeMult = v;
        auto hands = FindAllByName("PunchMod", "PunchHandManager");
        if (base < 0.f && !hands.empty()) base = GetInstFloat(hands[0], fgPunchHandCls, "maxDistance", 2.f);
        if (base > 0.f) for (void* h : hands) SetInstFloat(h, fgPunchHandCls, "maxDistance", base * fgPunchRangeMult);
    }, "x", 2);
    AddMod(fgCat, "punchknock", "Punch Knockdown", ModType::Toggle, [this](bool on) {
        static float bTime = -1.f, bSpeed = -1.f;
        fgPunchKnockdownMult = on ? 2.f : 1.f;
        auto hands = FindAllByName("PunchMod", "PunchHandManager");
        if (bTime < 0.f && !hands.empty()) {
            bTime = GetInstFloat(hands[0], fgPunchHandCls, "knockdownTime", 1.f);
            bSpeed = GetInstFloat(hands[0], fgPunchHandCls, "knockdownSpeed", 1.f);
        }
        if (bTime > 0.f) {
            for (void* h : hands) {
                SetInstFloat(h, fgPunchHandCls, "knockdownTime", on ? bTime * 2.f : bTime);
                SetInstFloat(h, fgPunchHandCls, "knockdownSpeed", on ? bSpeed * 1.5f : bSpeed);
            }
        }
        if (on) Notify("Punch Knockdown ON", 1.2f);
    });
    AddMod(fgCat, "punchvibe", "Punch Haptics x2", ModType::Toggle, [this](bool on) {
        static float base = -1.f;
        fgPunchVibeMult = on ? 2.f : 1.f;
        auto hands = FindAllByName("PunchMod", "PunchHandManager");
        if (base < 0.f && !hands.empty()) base = GetInstFloat(hands[0], fgPunchHandCls, "vibrationIntensity", 0.5f);
        if (base > 0.f) for (void* h : hands) SetInstFloat(h, fgPunchHandCls, "vibrationIntensity", on ? base * 2.f : base);
        if (on) Notify("Punch Haptics x2 ON", 1.2f);
    });
    AddSlider(fgCat, "rigsmooth", "Rig Smoothing", 0.05f, 1.f, 0.05f, 1.f, [this](float v) {
        if (v < 0.05f) v = 0.05f;
        if (v > 1.f) v = 1.f;
        void* r = FgRig();
        if (!r) return;
        static void* baseObj = nullptr;
        static float bF = 0.1f, bB = 0.1f;
        if (baseObj != r || !IsAlive(baseObj)) {
            baseObj = r;
            bF = GetInstFloat(r, fgRigCls, "fingerSmooth", 0.1f);
            bB = GetInstFloat(r, fgRigCls, "bodySmooth", 0.1f);
        }
        SetInstFloat(r, fgRigCls, "fingerSmooth", bF * v);
        SetInstFloat(r, fgRigCls, "bodySmooth", bB * v);
    }, "x", 2,
        "Scales Fearing Gorilla Rig.fingerSmooth and Rig.bodySmooth continuously from 1x (original) down to 0.05x. Lower values reduce the smoothing factor; 1x restores the captured baselines.");
    }

    // ======================= COMBAT (6) =======================
    AddMod(6, "shockwave", "Shockwave", ModType::Action, nullptr, [this]() { Shockwave(false); });
    AddMod(6, "implode", "Implosion Pulse", ModType::Action, nullptr, [this]() { Shockwave(true); });
    AddMod(6, "groundslam", "Ground Slam", ModType::Action, nullptr, [this]() {
        if (!cRigidbody) return;
        Vector3 p0 = PlayerPos();
        int n = 0;
        for (void* rb : FindObjectsOfType(cRigidbody)) {
            if (!rb || !IsAlive(rb) || RBGetIsKinematic(rb)) continue;
            if (playerRb && rb == playerRb) continue;
            void* go = CompGameObject(rb);
            if (!go || IsOurObject(go) || IsPlayerObject(go)) continue;
            if (Distance(RBGetPosition(rb), p0) > 9.f) continue;
            RBWakeUp(rb);
            RBAddForce(rb, Vector3(0, -16.f, 0), 1);
            if (++n >= 50) break;
        }
        Notify("Ground slam: " + std::to_string(n) + " objects", 2.f);
        Haptic(0.8f, 0.12f);
    });
    AddMod(6, "ragdoll", "Spin All Objects", ModType::Action, nullptr, [this]() {
        if (!cRigidbody) return;
        int n = 0;
        for (void* rb : FindObjectsOfType(cRigidbody)) {
            if (!rb || !IsAlive(rb) || RBGetIsKinematic(rb)) continue;
            if (playerRb && rb == playerRb) continue;
            void* go = CompGameObject(rb);
            if (!go || IsOurObject(go) || IsPlayerObject(go)) continue;
            if (RB_set_angularVelocity.valid()) RBSetAngularVelocity(rb, Vector3(3.f, 7.f, 1.5f));
            RBWakeUp(rb);
            if (++n >= 60) break;
        }
        Notify("Spun " + std::to_string(n) + " objects", 2.f);
    });
    AddMod(6, "launchfist", "Launch Fist", ModType::Action, nullptr, [this]() {
        Ray r = input.hasRay ? input.ray : CamRay();
        RaycastHit hit{};
        if (!RaycastWorld(r, hit)) { Notify("Nothing in aim", 2.f); return; }
        void* col = ColliderFromHit(hit);
        void* rb = col ? ColGetAttachedRigidbody(col) : nullptr;
        if (!rb || !IsAlive(rb) || (playerRb && rb == playerRb)) { Notify("No rigidbody at aim", 2.f); return; }
        RBSetIsKinematic(rb, false);
        RBWakeUp(rb);
        float sf = shoveForce > 0.1f ? shoveForce : 20.f;
        RBAddForce(rb, r.direction * (sf * 3.75f) + Vector3(0, sf * 1.4f, 0), 1);
        Notify("Launched object!", 1.5f);
        Haptic(0.5f, 0.06f);
    });
    AddMod(6, "blackhole", "Black Hole", ModType::Toggle, [this](bool on) {
        blackHoleOn = on;
        nextCombatPulse = 0.f;
        Notify(on ? "Black Hole ON" : "Black Hole OFF", 1.5f);
    }, nullptr, nullptr, {}, false, [this](float d) {
        if (!blackHoleOn) return;
    });
    AddMod(6, "forcefield", "Force Field", ModType::Toggle, [this](bool on) {
        forceFieldOn = on;
        nextCombatPulse = 0.f;
        Notify(on ? "Force Field ON" : "Force Field OFF", 1.5f);
    });
    if (isFg) {
    AddMod(fgCat, "megapunch", "One-Punch Mode", ModType::Toggle, [this](bool on) {
        static float bPlug = -1.f, bHand = -1.f;
        fgOnePunch = on;
        ScanFg();
        void* p = FgPunch();
        auto hands = FindAllByName("PunchMod", "PunchHandManager");
        if (bPlug < 0.f) {
            if (p) bPlug = GetInstFloat(p, fgPunchCls, "strength", 10.f);
            if (!hands.empty()) bHand = GetInstFloat(hands[0], fgPunchHandCls, "strength", 10.f);
        }
        if (p) SetInstFloat(p, fgPunchCls, "strength", on ? 250.f : bPlug);
        for (void* h : hands) SetInstFloat(h, fgPunchHandCls, "strength", on ? 250.f : bHand);
        Notify(on ? (p || !hands.empty() ? "ONE PUNCH MODE" : "ONE PUNCH MODE (built-in)") : "One-Punch OFF", 2.f);
    }, nullptr, nullptr, {}, true);
    AddMod(fgCat, "knockup", "Launch Knockdown", ModType::Toggle, [this](bool on) {
        static float bTime = -1.f;
        fgPunchLaunchMult = on ? 1.6f : 1.f;
        auto hands = FindAllByName("PunchMod", "PunchHandManager");
        if (bTime < 0.f && !hands.empty()) bTime = GetInstFloat(hands[0], fgPunchHandCls, "knockdownTime", 1.f);
        if (bTime > 0.f) for (void* h : hands) SetInstFloat(h, fgPunchHandCls, "knockdownTime", on ? bTime * 3.f : bTime);
    });
    }

    // ======================= GUN (3) =======================
    AddMod(3, "gunforce", "Gun: Force Push", ModType::Toggle, [this](bool on) { gunForce = on; });
    AddMod(3, "gunexplode", "Gun: Explosion", ModType::Toggle, [this](bool on) { gunExplode = on; });
    AddMod(3, "gunscaleup", "Gun: Grow Object", ModType::Toggle, [this](bool on) { gunScaleUp = on; });
    AddMod(3, "gunscaledown", "Gun: Shrink Object", ModType::Toggle, [this](bool on) { gunScaleDown = on; });
    AddMod(3, "gunpaint", "Gun: Rainbow Paint", ModType::Toggle, [this](bool on) { gunPaint = on; });
    AddMod(3, "gundupe", "Gun: Duplicate", ModType::Toggle, [this](bool on) { gunDupe = on; });
    AddMod(3, "gunlaunch", "Gun: Launch Object", ModType::Toggle, [this](bool on) { gunLaunch = on; });
    AddMod(3, "gunzerog", "Gun: Zero Gravity", ModType::Toggle, [this](bool on) { gunZeroG = on; });
    AddMod(3, "gunmagnet", "Gun: Magnet (Hold)", ModType::Toggle, [this](bool on) {
        gunMagnet = on;
        if (!on) gunMagnetRb = nullptr;
    });
    AddMod(3, "gunfrot", "Gun: Freeze Rotation", ModType::Toggle, [this](bool on) { gunFreezeRot = on; });
    AddMod(3, "gunheavy", "Gun: Heavy (x10)", ModType::Toggle, [this](bool on) { gunHeavy = on; });
    AddMod(3, "guncspawn", "Clear Spawned Objects", ModType::Action, nullptr, [this]() {
        ClearSpawned();
        Notify("Spawned objects cleared", 1.5f);
    });
    AddMod(3, "gunreset", "Gun: Release / Unfreeze All", ModType::Action, nullptr, [this]() {
        ReleaseGrab();
        gunMagnetRb = nullptr;
        for (auto& s : gunFrozenList)
            if (s.rb && IsAlive(s.rb)) RBSetIsKinematic(s.rb, s.wasKinematic);
        gunFrozenList.clear();
        Notify("Gun state cleared", 1.5f);
    });
    AddMod(3, "gunlaser", "Gun Laser (Aim Line)", ModType::Toggle, [this](bool on) {
        gunLaserOn = on;
        if (!on) {
            if (gunLineGo && IsAlive(gunLineGo)) SetActive(gunLineGo, false);
            if (gunDotGo && IsAlive(gunDotGo)) SetActive(gunDotGo, false);
            gunLineActive = gunDotActive = false;
        }
        Notify(on ? "Gun laser ON (visible with menu closed)" : "Gun laser OFF", 1.8f);
    });

    // ======================= VISUALS (4) =======================
    AddMod(4, "fullbright", "Fullbright", ModType::Toggle, [this](bool on) {
        static bool saved = false;
        static Color bCol{0.212f, 0.227f, 0.259f, 1.f};
        static float bInt = 1.f;
        if (!RS_set_ambientLight.valid()) { Notify("RenderSettings unavailable", 2.f); return; }
        if (on) {
            if (!saved) {
                bCol = RS_get_ambientLight.valid() ? CallS<Color>(RS_get_ambientLight) : Color(0.212f, 0.227f, 0.259f, 1.f);
                bInt = RS_get_ambientIntensity.valid() ? CallS<float>(RS_get_ambientIntensity) : 1.f;
                saved = true;
            }
            CallS<void>(RS_set_ambientLight, Color(1, 1, 1, 1));
            if (RS_set_ambientIntensity.valid()) CallS<void>(RS_set_ambientIntensity, 2.5f);
        } else if (saved) {
            CallS<void>(RS_set_ambientLight, bCol);
            if (RS_set_ambientIntensity.valid()) CallS<void>(RS_set_ambientIntensity, bInt);
            saved = false;
        }
    });
    AddMod(4, "nightvision", "Night Vision", ModType::Toggle, [this](bool on) {
        static bool saved = false;
        static Color bCol{0.212f, 0.227f, 0.259f, 1.f};
        static float bInt = 1.f;
        if (!RS_set_ambientLight.valid()) { Notify("RenderSettings unavailable", 2.f); return; }
        if (on) {
            if (!saved) {
                bCol = RS_get_ambientLight.valid() ? CallS<Color>(RS_get_ambientLight) : Color(0.212f, 0.227f, 0.259f, 1.f);
                bInt = RS_get_ambientIntensity.valid() ? CallS<float>(RS_get_ambientIntensity) : 1.f;
                saved = true;
            }
            CallS<void>(RS_set_ambientLight, Color(0.10f, 0.55f, 0.18f, 1.f));
            if (RS_set_ambientIntensity.valid()) CallS<void>(RS_set_ambientIntensity, 2.0f);
        } else if (saved) {
            CallS<void>(RS_set_ambientLight, bCol);
            if (RS_set_ambientIntensity.valid()) CallS<void>(RS_set_ambientIntensity, bInt);
            saved = false;
        }
    });
    AddMod(4, "skybox", "Skybox Off", ModType::Toggle, [this](bool on) {
        static bool saved = false;
        static void* baseSky = nullptr;
        if (!RS_set_skybox.valid()) { Notify("RenderSettings.skybox unavailable", 2.f); return; }
        if (on) {
            if (!saved) {
                baseSky = RS_get_skybox.valid() ? CallS<void*>(RS_get_skybox) : nullptr;
                saved = true;
            }
            CallS<void>(RS_set_skybox, nullptr);
        } else if (saved) {
            CallS<void>(RS_set_skybox, baseSky);
            saved = false;
        }
    });
    AddMod(4, "nearclip", "Near Clip", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static bool baseSet = false;
        static float base = 0.3f;
        static void* c = nullptr;
        void* camNow = CamGetMain();
        if (!camNow) return;
        if (!baseSet || c != camNow) {
            c = camNow;
            base = Cam_get_nearClipPlane.valid() ? CallI<float>(Cam_get_nearClipPlane, c) : 0.3f;
            baseSet = true;
        }
        static const float k[] = {0.f, 0.01f, 0.03f, 0.1f, 0.3f};
        if (Cam_set_nearClipPlane.valid()) CallI<float>(Cam_set_nearClipPlane, c, idx <= 0 ? base : k[idx < 5 ? idx : 0]);
    }, {"Off", "0.01", "0.03", "0.1", "0.3"});
    AddMod(4, "bgcolor", "Background Color", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static bool baseSet = false;
        static Color bCol{0, 0, 0, 1};
        static int bFlags = 1;
        static void* c = nullptr;
        void* camNow = CamGetMain();
        if (!camNow || !Cam_set_backgroundColor.valid()) return;
        if (!baseSet || c != camNow) {
            c = camNow;
            bCol = Cam_get_backgroundColor.valid() ? CallI<Color>(Cam_get_backgroundColor, c) : Color(0, 0, 0, 1);
            bFlags = Cam_get_clearFlags.valid() ? CallI<int>(Cam_get_clearFlags, c) : 1;
            baseSet = true;
        }
        static const Color k[] = {{0, 0, 0, 1}, {0.02f, 0.05f, 0.18f, 1}, {0.12f, 0.03f, 0.2f, 1},
                                  {0.02f, 0.18f, 0.08f, 1}, {0.25f, 0.03f, 0.03f, 1}, {1, 1, 1, 1}};
        if (idx <= 0) {
            CallI<void>(Cam_set_backgroundColor, c, bCol);
            if (Cam_set_clearFlags.valid()) CallI<void>(Cam_set_clearFlags, c, bFlags);
        } else {
            if (Cam_set_clearFlags.valid()) CallI<void>(Cam_set_clearFlags, c, 2);
            CallI<void>(Cam_set_backgroundColor, c, k[idx < 6 ? idx : 0]);
        }
    }, {"Off", "Black", "Blue", "Purple", "Green", "Red", "White"});
    AddMod(4, "noshadows", "No Shadows (URP)", ModType::Toggle, [this](bool on) {
        static bool saved = false;
        static bool sMain = true, sAdd = false, sSoft = true;
        if (!URP_set_supportsMainLightShadows.valid() && !URP_set_supportsAdditionalLightShadows.valid()) {
            Notify("URP shadow controls unavailable", 2.f);
            PlayUiSound(SFX_ERROR);
            return;
        }
        if (on) {
            if (!saved) {
                URPGetBool(URP_get_supportsMainLightShadows, sMain);
                URPGetBool(URP_get_supportsAdditionalLightShadows, sAdd);
                URPGetBool(URP_get_supportsSoftShadows, sSoft);
                saved = true;
            }
            URPSetBool(URP_set_supportsMainLightShadows, false);
            URPSetBool(URP_set_supportsAdditionalLightShadows, false);
            URPSetBool(URP_set_supportsSoftShadows, false);
        } else if (saved) {
            URPSetBool(URP_set_supportsMainLightShadows, sMain);
            URPSetBool(URP_set_supportsAdditionalLightShadows, sAdd);
            URPSetBool(URP_set_supportsSoftShadows, sSoft);
            saved = false;
        }
    });
    AddMod(4, "aa", "Anti-Aliasing (URP MSAA)", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static int base = 2;
        static bool saved = false;
        if (!URP_set_msaaSampleCount.valid()) {
            Notify("URP MSAA control unavailable", 2.f);
            PlayUiSound(SFX_ERROR);
            return;
        }
        if (!saved) {
            if (!URPGetInt(URP_get_msaaSampleCount, base)) base = 2;
            saved = true;
        }
        static const int k[] = {1, 2, 4, 8};
        int v = idx <= 0 ? base : k[idx < 4 ? idx : 0];
        URPSetInt(URP_set_msaaSampleCount, v);
    }, {"Default", "2x", "4x", "8x"});
    AddMod(4, "pixlights", "Pixel Lights (URP)", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static int base = 8;
        static bool saved = false;
        if (!URP_set_maxAdditionalLightsCount.valid()) {
            Notify("URP additional lights control unavailable", 2.f);
            PlayUiSound(SFX_ERROR);
            return;
        }
        if (!saved) {
            if (!URPGetInt(URP_get_maxAdditionalLightsCount, base)) base = 8;
            saved = true;
        }
        static const int k[] = {0, 1, 2, 4, 8, 16};
        int v = idx <= 0 ? base : k[idx < 6 ? idx : 0];
        URPSetInt(URP_set_maxAdditionalLightsCount, v);
    }, {"Default", "1", "2", "4", "8", "16"});
    AddMod(4, "shadowdist", "Shadow Distance (URP)", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static float base = 1000.f;
        static bool saved = false;
        if (!URP_set_shadowDistance.valid()) {
            Notify("URP shadow distance unavailable", 2.f);
            PlayUiSound(SFX_ERROR);
            return;
        }
        if (!saved) {
            if (!URPGetFloat(URP_get_shadowDistance, base)) base = 1000.f;
            saved = true;
        }
        static const float k[] = {20.f, 50.f, 100.f, 200.f, 500.f};
        float v = idx <= 0 ? base : k[idx < 6 ? idx - 1 : 0];
        URPSetFloat(URP_set_shadowDistance, v);
    }, {"Default", "20", "50", "100", "200", "500"});
    AddMod(4, "texquality", "Render Scale (URP)", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static float base = 1.f;
        static bool saved = false;
        if (!URP_set_renderScale.valid()) {
            Notify("URP Render Scale unavailable", 2.f);
            PlayUiSound(SFX_ERROR);
            return;
        }
        if (!saved) {
            if (!URPGetFloat(URP_get_renderScale, base)) base = 1.f;
            saved = true;
        }
        static const float k[] = {0.85f, 0.70f, 0.50f};
        float v = idx <= 0 ? base : k[idx < 4 ? idx - 1 : 0];
        URPSetFloat(URP_set_renderScale, v);
    }, {"100%", "85%", "70%", "50%"});
    AddMod(4, "aniso", "Soft Shadows (URP)", ModType::Toggle, [this](bool on) {
        static bool base = true;
        static bool saved = false;
        if (!URP_set_supportsSoftShadows.valid()) {
            Notify("URP soft shadows control unavailable", 2.f);
            PlayUiSound(SFX_ERROR);
            return;
        }
        if (on) {
            if (!saved) {
                if (!URPGetBool(URP_get_supportsSoftShadows, base)) base = true;
                saved = true;
            }
            URPSetBool(URP_set_supportsSoftShadows, true);
        } else if (saved) {
            URPSetBool(URP_set_supportsSoftShadows, base);
            saved = false;
        }
    });
    AddMod(4, "fogcolor", "Fog Color", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static bool saved = false;
        static Color base{0.5f, 0.5f, 0.5f, 1};
        if (!RS_set_fogColor.valid()) { Notify("Fog control unavailable", 2.f); PlayUiSound(SFX_ERROR); return; }
        if (!saved) { base = RS_get_fogColor.valid() ? CallS<Color>(RS_get_fogColor) : Color(0.5f, 0.5f, 0.5f, 1); saved = true; }
        static const Color k[] = {{0, 0, 0, 1}, {0.05f, 0.1f, 0.25f, 1}, {0.2f, 0.05f, 0.3f, 1},
                                  {0.05f, 0.25f, 0.1f, 1}, {0.4f, 0.05f, 0.05f, 1}};
        CallS<void>(RS_set_fogColor, idx <= 0 ? base : k[idx < 6 ? idx - 1 : 0]);
    }, {"Off", "Black", "Blue", "Purple", "Green", "Red"});
    AddMod(4, "fogdensity", "Fog Density", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static float base = 0.01f;
        static bool saved = false;
        if (!RS_set_fogDensity.valid()) { Notify("Fog control unavailable", 2.f); PlayUiSound(SFX_ERROR); return; }
        if (!saved) { base = RS_get_fogDensity.valid() ? CallS<float>(RS_get_fogDensity) : 0.01f; saved = true; }
        static const float k[] = {0.001f, 0.005f, 0.02f, 0.05f, 0.15f};
        CallS<void>(RS_set_fogDensity, idx <= 0 ? base : k[idx < 6 ? idx - 1 : 0]);
    }, {"Off", "0.001", "0.005", "0.02", "0.05", "0.15"});
    AddMod(4, "reflection", "Reflection Intensity", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static float base = 1.f;
        static bool saved = false;
        if (!RS_set_reflectionIntensity.valid()) { Notify("Reflection control unavailable", 2.f); PlayUiSound(SFX_ERROR); return; }
        if (!saved) { base = RS_get_reflectionIntensity.valid() ? CallS<float>(RS_get_reflectionIntensity) : 1.f; saved = true; }
        static const float k[] = {0.f, 0.5f, 1.f, 2.f};
        CallS<void>(RS_set_reflectionIntensity, idx <= 0 ? base : k[idx < 4 ? idx : 0]);
    }, {"Off", "0", "0.5", "1", "2"});

    // ======================= WORLD (5) =======================
    AddMod(5, "slowmo", "Slow Motion", ModType::Toggle, [this](bool on) {
        if (on) {
            if (!baseWorldTimeSet) { baseWorldTimeScale = GetTimeScale(); baseWorldTimeSet = true; }
            slowmoOn = true;
        } else {
            slowmoOn = false;
            if (!pauseWorldOn && baseWorldTimeSet) { SetTimeScale(baseWorldTimeScale); baseWorldTimeSet = false; }
        }
    });
    AddMod(5, "pauseworld", "Pause World", ModType::Toggle, [this](bool on) {
        if (on) {
            if (!baseWorldTimeSet) { baseWorldTimeScale = GetTimeScale(); baseWorldTimeSet = true; }
            pauseWorldOn = true;
        } else {
            pauseWorldOn = false;
            if (!slowmoOn && baseWorldTimeSet) { SetTimeScale(baseWorldTimeScale); baseWorldTimeSet = false; }
        }
    });
    AddMod(5, "zerog", "Zero Gravity", ModType::Toggle, [this](bool on) { SetAltGravity(0, on); });
    AddMod(5, "reverseg", "Reverse Gravity", ModType::Toggle, [this](bool on) { SetAltGravity(1, on); });
    AddMod(5, "highg", "High Gravity x3", ModType::Toggle, [this](bool on) { SetAltGravity(2, on); });
    AddMod(5, "unlockfps", "Unlock FPS (120)", ModType::Toggle, [this](bool on) {
        if (on) {
            if (!unlockFpsOn && !batterySaverOn) {
                baseAltTargetFps = App_get_targetFrameRate.valid() ? AppGetTargetFrameRate() : -1;
                baseAltVSync = QS_get_vSyncCount.valid() ? QSGetVSync() : 0;
            }
            unlockFpsOn = true;
            batterySaverOn = false;
            AppSetTargetFrameRate(120);
            QSSetVSync(0);
        } else {
            unlockFpsOn = false;
            AppSetTargetFrameRate(baseAltTargetFps);
            QSSetVSync(baseAltVSync);
        }
    });
    AddMod(5, "battery", "Battery Saver (45 FPS)", ModType::Toggle, [this](bool on) {
        if (on) {
            if (!unlockFpsOn && !batterySaverOn) {
                baseAltTargetFps = App_get_targetFrameRate.valid() ? AppGetTargetFrameRate() : -1;
                baseAltVSync = QS_get_vSyncCount.valid() ? QSGetVSync() : 0;
            }
            batterySaverOn = true;
            unlockFpsOn = false;
            AppSetTargetFrameRate(45);
            QSSetVSync(0);
        } else {
            batterySaverOn = false;
            AppSetTargetFrameRate(baseAltTargetFps);
            QSSetVSync(baseAltVSync);
        }
    });
    AddMod(5, "fixeddt", "Physics Step", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static bool baseSet = false;
        if (!baseSet || baseAltFixedDt <= 0.f) {
            baseAltFixedDt = Time_get_fixedDeltaTime.valid() ? GetFixedDelta() : 0.02f;
            if (baseAltFixedDt <= 0.f) baseAltFixedDt = 0.02f;
            baseSet = true;
        }
        static const float k[] = {0.02f, 0.0111f, 0.0083f, 0.0333f};
        fixedDtOn = idx > 0;
        if (idx <= 0) SetFixedDelta(baseAltFixedDt);
        else if (idx < 5) SetFixedDelta(k[idx - 1]);
    }, {"Off", "0.02 (50Hz)", "0.011 (90Hz)", "0.008 (120Hz)", "0.033 (30Hz)"});

    // ======================= AUDIO (7) =======================
    AddMod(7, "muteall", "Mute All Sources", ModType::Toggle, [this](bool on) {
        audioMuteAll = on;
        if (on && audioStates.empty()) ScanAudio();
        nextAudioApply = 0.f;
        ApplyAudio();
    });
    AddSlider(7, "pitch", "Global Pitch", 0.5f, 2.f, 0.05f, 1.f, [this](float v) {
        audioPitchVal = v;
        audioPitchIdx = std::fabs(v - 1.f) < 0.006f ? 0 : 1;
        if (audioStates.empty()) ScanAudio();
        nextAudioApply = 0.f;
        ApplyAudio();
    }, "x", 2);
    AddMod(7, "loopall", "Loop All Audio", ModType::Toggle, [this](bool on) {
        audioLoopAll = on;
        if (on && audioStates.empty()) ScanAudio();
        nextAudioApply = 0.f;
        ApplyAudio();
    });
    AddMod(7, "spatialoff", "3D Audio Off", ModType::Toggle, [this](bool on) {
        audioSpatialOff = on;
        if (on && audioStates.empty()) ScanAudio();
        nextAudioApply = 0.f;
        ApplyAudio();
    });
    AddMod(7, "doppleroff", "Doppler Off", ModType::Toggle, [this](bool on) {
        audioDopplerOff = on;
        if (on && audioStates.empty()) ScanAudio();
        nextAudioApply = 0.f;
        ApplyAudio();
    });
    AddSlider(7, "volume", "Master Volume", 0.f, 100.f, 5.f, 100.f, [this](float v) {
        audioVolVal = v / 100.f;
        audioVolIdx = audioVolVal < 0.999f ? 1 : 0;
        if (audioStates.empty()) ScanAudio();
        nextAudioApply = 0.f;
        ApplyAudio();
    }, "%", 0);
    AddMod(7, "pauseaudio", "Pause All Audio", ModType::Toggle, [this](bool on) {
        audioPaused = on;
        if (audioStates.empty()) ScanAudio();
        nextAudioApply = 0.f;
        ApplyAudio();
    });
    AddMod(7, "resumeaudio", "Resume All Audio", ModType::Action, nullptr, [this]() {
        if (auto* m = FindMod("pauseaudio")) m->enabled = false;
        audioPaused = false;
        for (auto& s : audioStates) {
            if (!s.as || !IsAlive(s.as)) continue;
            if (s.pausedByUs && AS_UnPause.valid()) CallI<void>(AS_UnPause, s.as);
            s.pausedByUs = false;
        }
        Notify("Audio resumed", 1.5f);
    });
    AddMod(7, "audioreset", "Reset Audio Mods", ModType::Action, nullptr, [this]() {
        audioMuteAll = audioLoopAll = audioSpatialOff = audioDopplerOff = audioPaused = false;
        audioPitchIdx = audioVolIdx = 0;
        audioPitchVal = audioVolVal = 1.f;
        for (const char* id : {"muteall", "pitch", "loopall", "spatialoff", "doppleroff", "volume", "pauseaudio"}) {
            if (auto* m = FindMod(id)) {
                if (m->type == ModType::Toggle) m->enabled = false;
                else if (m->type == ModType::Cycle) m->cycleIndex = 0;
                else if (m->type == ModType::Slider) { m->sliderVal = m->sliderDefault; if (m->onSlide) m->onSlide(m->sliderVal); }
            }
        }
        RestoreAudio();
        Notify("Audio restored", 2.f);
    });

    // ======================= FUN (8) =======================
    AddMod(-1, "party", "Party Lights", ModType::Toggle, [this](bool on) { TogglePartyLights(on); });
    AddMod(-1, "rainbowworld", "Rainbow World", ModType::Toggle, [this](bool on) { ToggleRainbowWorld(on); });
    AddMod(-1, "rainbowplayer", "Rainbow Player", ModType::Toggle, [this](bool on) { ToggleRainbowPlayer(on); });
    AddMod(-1, "spinworld", "Spin All Objects", ModType::Toggle, [this](bool on) {
        spinWorldOn = on;
        nextCombatPulse = 0.f;
    });
    AddMod(-1, "giant", "Giant Objects", ModType::Toggle, [this](bool on) { ToggleScaleObjects(true, on); });
    AddMod(-1, "tiny", "Tiny Objects", ModType::Toggle, [this](bool on) { ToggleScaleObjects(false, on); });
    AddMod(-1, "cubrain", "Cube Rain", ModType::Toggle, [this](bool on) {
        cubeRainOn = on;
        nextFunSpawn = 0.f;
    });
    AddMod(-1, "meteor", "Meteor Shower", ModType::Toggle, [this](bool on) {
        meteorRainOn = on;
        nextFunSpawn = 0.f;
    });
    AddMod(-1, "confetti", "Confetti Burst", ModType::Action, nullptr, [this]() {
        if (!cRigidbody) return;
        Vector3 p = (camT && IsAlive(camT)) ? GetPosition(camT) + GetForward(camT) * 2.5f : PlayerPos();
        for (int i = 0; i < 24; i++) {
            void* go = CreatePrimitive(3);
            if (!go) break;
            void* t = GOTransform(go);
            float a = (float) i * 0.2618f;
            float sc = 0.12f + (i % 3) * 0.04f;
            if (t) {
                SetPosition(t, p + Vector3(std::cos(a) * 0.5f, ((i % 5) - 2) * 0.25f, std::sin(a) * 0.5f));
                SetLocalScale(t, Vector3(sc, sc, sc));
            }
            void* rend = GOGetComponent(go, cRenderer);
            if (rend) AssignCachedOverlayMaterial(rend, 1 + (i % 15), HSVToRGB((float) (i * 37 % 360) / 360.f, 0.95f, 1.f));
            void* rb = AddComponent(go, cRigidbody);
            if (rb) {
                RBSetMass(rb, 0.3f);
                RBSetDrag(rb, 0.2f);
                RBSetUseGravity(rb, false);
                RBSetVelocity(rb, Vector3(std::cos(a) * 5.f, 2.f + (i % 4) * 1.5f, std::sin(a) * 5.f));
            }
            funObjs.push_back(go);
        }
        while (funObjs.size() > 70) {
            void* old = funObjs.front();
            funObjs.erase(funObjs.begin());
            if (old && IsAlive(old)) Destroy(old);
        }
        Notify("Confetti!", 1.5f);
        Haptic(0.5f, 0.06f);
    });
    AddMod(-1, "ballpit", "Ball Pit", ModType::Action, nullptr, [this]() {
        Vector3 base = PlayerPos() + Vector3(0, 1.2f, 0);
        for (int i = 0; i < 16; i++) {
            float a = (float) i * 0.3927f;
            SpawnFunBall(true, false, true);
            if (!funObjs.empty()) {
                void* go = funObjs.back();
                void* t = GOTransform(go);
                if (t) SetPosition(t, base + Vector3(std::cos(a) * 2.2f, 0.2f + (i % 3) * 0.3f, std::sin(a) * 2.2f));
            }
        }
        Notify("Ball pit spawned", 2.f);
    });
    AddMod(-1, "spawncube", "Spawn Cube (Aim)", ModType::Action, nullptr, [this]() {
        SpawnFunBall(false, true, true);
        Notify("Cube spawned", 1.2f);
    });
    AddMod(-1, "spawnball", "Spawn Ball (Aim)", ModType::Action, nullptr, [this]() {
        SpawnFunBall(true, true, true);
        Notify("Ball spawned", 1.2f);
    });
    AddMod(-1, "clearfun", "Clear Fun Objects", ModType::Action, nullptr, [this]() {
        ClearFunObjects();
        Notify("Fun objects cleared", 1.5f);
    });
    AddMod(-1, "randomtp", "Random Teleport", ModType::Action, nullptr, [this]() {
        if (!playerGO || !IsAlive(playerGO)) { Notify("No player detected", 2.f); return; }
        float a = (float) ((tickCount * 47) % 360) * 0.0174533f;
        float dist = 4.f + (float) ((tickCount * 13) % 10);
        SetPlayerPos(PlayerPos() + Vector3(std::cos(a) * dist, 1.5f, std::sin(a) * dist));
        ZeroPlayerVelocity();
        hasLastPos = false;
        Notify("Random teleport!", 1.5f);
        Haptic(0.5f, 0.05f);
    });
    AddMod(-1, "randomlaunch", "Random Launch", ModType::Action, nullptr, [this]() {
        if (!playerRb || !IsAlive(playerRb)) { Notify("No player rigidbody", 2.f); return; }
        float a = (float) ((tickCount * 71) % 360) * 0.0174533f;
        RBSetUseGravity(playerRb, true);
        RBWakeUp(playerRb);
        RBAddForce(playerRb, Vector3(std::cos(a) * 350.f, 650.f, std::sin(a) * 350.f), 1);
        Notify("Yeet!", 1.5f);
        Haptic(0.8f, 0.1f);
    });
    AddMod(-1, "skyhigh", "Sky High Teleport", ModType::Action, nullptr, [this]() {
        if (!playerGO || !IsAlive(playerGO)) { Notify("No player detected", 2.f); return; }
        SetPlayerPos(PlayerPos() + Vector3(0, 40.f, 0));
        ZeroPlayerVelocity();
        hasLastPos = false;
        Notify("Sent 40m up!", 2.f);
    });
    AddMod(-1, "earthquake", "Earthquake", ModType::Toggle, [this](bool on) {
        earthquakeOn = on;
        nextFunSpawn = 0.f;
    });
    AddMod(-1, "slowfall", "Slow Fall", ModType::Toggle, [this](bool on) {
        static float base = -1.f;
        if (!playerRb || !IsAlive(playerRb)) { Notify("No player rigidbody", 2.f); return; }
        if (base < 0.f) base = RBGetDrag(playerRb);
        RBSetDrag(playerRb, on ? 8.f : base);
    });

    // ======================= SETTINGS (9) =======================
    AddSlider(8, "animspeed", "Animation Speed", 0.25f, 3.f, 0.05f, 1.f, [this](float v) {
        animSpeed = v;
    }, "x", 2);
    AddMod(8, "reducemotion", "Reduce Motion", ModType::Toggle, [this](bool on) {
        reduceMotion = on;
        uiDirtyText = true;
    });
    AddSlider(8, "opacity", "Menu Opacity", 40.f, 100.f, 5.f, 100.f, [this](float v) {
        uiOpacity = v / 100.f;
    }, "%", 0);
    AddMod(8, "footer", "Show Footer", ModType::Toggle, [this](bool on) {
        showFooter = on;
        if (uiCreated && footerT.go && IsAlive(footerT.go)) SetActive(footerT.go, on);
    });
    AddMod(8, "hints", "Show Hints", ModType::Toggle, [this](bool on) {
        showHints = on;
        uiDirtyText = true;
    });
    if (Mod* am = AddMod(8, "uiambient", "Ambient UI Animations", ModType::Toggle, [this](bool on) {
        uiAmbientFx = on;
        uiDirtyText = true;
        Notify(on ? "Ambient UI animations ON" : "Ambient UI animations OFF", 1.5f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Animated glow pulses, drifting accent highlights and subtle brand pulsing across the menu even while idle. Purely visual eye-candy; turn off for a calmer panel or pair with Reduce Motion.")) am->enabled = true;
    if (Mod* gm = AddMod(8, "uiglow", "Reactive UI Glow", ModType::Toggle, [this](bool on) {
        uiGlowOn = on;
        uiDirtyText = true;
        Notify(on ? "Reactive UI glow ON" : "Reactive UI glow OFF", 1.5f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Highlights the active category, top bar and sidebar with an animated glow that breathes and follows theme accent colors. Disable for flat colors and lower GPU load.")) gm->enabled = true;
    AddMod(8, "uitransition", "Page Transition Style", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        uiTransitionIdx = idx < 0 ? 0 : (idx > 3 ? 0 : idx);
        uiFadeT = 1.f;
        uiPageSlide = 1.f;
        uiDirtyLayout = true;
        uiDirtyText = true;
        PlayUiSound(SFX_TAB);
    }, {"Slide", "Fade", "Zoom", "Bounce"}, false, nullptr,
        "Animation played when switching pages, categories and groups: Slide (classic horizontal push), Fade (cross-fade with a soft scale), Zoom (smooth zoom-in) or Bounce (springy overshoot). Works with Animation Speed and Reduce Motion.");
    AddMod(8, "uitestall", "Test Next UI Sound", ModType::Action, nullptr, [this]() {
        if (!uiSoundOn) { Notify("UI sounds are muted", 2.f); return; }
        if (!uiSoundOk) InitUiSounds();
        static const char* kNames[SFX_COUNT] = {"Open", "Close", "Hover", "Click", "Toggle On", "Toggle Off",
            "Cycle", "Page", "Theme", "Notify", "Error", "Action", "Tab", "Slider", "Back", "Startup"};
        uiSoundTestIdx = (uiSoundTestIdx + 1) % SFX_COUNT;
        PlayUiSound(uiSoundTestIdx);
        Notify(std::string("UI sound ") + std::to_string(uiSoundTestIdx + 1) + "/" + std::to_string(SFX_COUNT) + ": " + kNames[uiSoundTestIdx], 1.6f);
    }, nullptr, {}, false, nullptr,
        "Plays the next menu interface sound in order (Open, Close, Hover, Click, Toggle On/Off, Cycle, Page, Theme, Notify, Error, Action, Tab, Slider, Back, Startup) using the selected UI Sound Pack and pitch. Tap repeatedly to preview all 16 synthesized effects.");
    if (auto* m = AddMod(8, "asciibg", "ASCII Background", ModType::Toggle, [this](bool on) {
        asciiBgOn = on;
        RefreshAsciiVisibility();
        asciiNextFrame = 0.f;
        asciiBg.hasColor = false;
        uiDirtyText = true;
    })) m->enabled = true; // default ON (Galaxy style)
    AddMod(8, "resetui", "Reset UI Settings", ModType::Action, nullptr, [this]() {
        menuScaleIdx = 2; menuDistIdx = 2; themeIdx = 0; uiOpacity = 1.f; animSpeed = 1.f; reduceMotion = false;
        uiStyleIdx = 0; uiAnchorMode = 3; uiAnchorHand = nullptr; ResetHandTouch();
        asciiBgOn = true;
        uiAmbientFx = true; uiGlowOn = true; uiTransitionIdx = 0; uiFadeT = 0.f; uiGlowPhase = 0.f;
        if (auto* m = FindMod("asciibg")) m->enabled = true;
        if (auto* m = FindMod("uiambient")) m->enabled = true;
        if (auto* m = FindMod("uiglow")) m->enabled = true;
        if (auto* m = FindMod("uitransition")) m->cycleIndex = 0;
        for (const char* id : {"scale", "dist"}) if (auto* m = FindMod(id)) m->cycleIndex = 2;
        if (auto* m = FindMod("uistyle")) m->cycleIndex = 0;
        if (auto* m = FindMod("uianchor")) m->cycleIndex = 3;
        if (auto* m = FindMod("handheldmenu")) m->enabled = true;
        uiAnchorNextScan = 0.f;
        if (auto* m = FindMod("theme")) m->cycleIndex = 0;
        for (const char* id : {"animspeed", "opacity"}) {
            if (auto* m = FindMod(id)) {
                m->sliderVal = m->sliderDefault;
                if (m->type == ModType::Slider && m->onSlide) m->onSlide(m->sliderVal);
            }
        }
        if (auto* m = FindMod("reducemotion")) m->enabled = false;
        ApplyTheme(0);
        ApplyUiStyle(0);
        RefreshAsciiVisibility();
        asciiNextFrame = 0.f;
        ApplyUiScale();
        uiDirtyLayout = true;
        uiDirtyText = true;
        Notify("UI settings reset", 2.f);
    });
    AddMod(8, "haptictest", "Test Haptics", ModType::Action, nullptr, [this]() {
        Haptic(0.9f, 0.18f);
        Notify("Haptic pulse sent", 1.5f);
    });
    AddMod(8, "animdemo", "Replay Open Animation", ModType::Action, nullptr, [this]() {
        uiOpenT = 0.f;
        uiAnimActive = true;
        uiCatPulse = 1.f;
        for (auto& p : uiPressT) p = 0.f;
        uiDirtyLayout = true;
        Notify("Animation replay", 1.2f);
    });
    AddMod(8, "themenext", "Next Theme", ModType::Action, nullptr, [this]() {
        int next = (themeIdx + 1) % THEME_COUNT;
        if (auto* m = FindMod("theme")) m->cycleIndex = next;
        ApplyTheme(next);
    });

    // =======================================================================
    // v3.0 additions: UI sounds, gun fire button, utility mods, work everywhere
    // =======================================================================

    // --- Audio: UI sound controls (7) ---
    AddMod(7, "uimute", "Mute UI Sounds", ModType::Toggle, [this](bool on) {
        uiSoundOn = !on;
        uiDirtyText = true;
    });
    AddSlider(7, "uivol", "UI Sound Volume", 0.f, 100.f, 5.f, 100.f, [this](float v) {
        uiSoundVolume = v / 100.f;
        uiDirtyText = true;
    }, "%", 0);
    AddMod(7, "uipack", "UI Sound Pack", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        uiSoundPackIdx = idx < 0 ? 0 : (idx > 9 ? 9 : idx);
        uiDirtyText = true;
        PlayUiSound(SFX_ON);
    }, {"Synth", "Chime", "Deep", "Arcade", "Soft", "Chip", "Glass", "Sub", "Retro", "Lo-Fi"});
    AddMod(7, "uitest", "Test UI Sounds", ModType::Action, nullptr, [this]() {
        if (!uiSoundOn) { Notify("UI sounds are muted", 2.f); return; }
        if (!uiSoundOk) InitUiSounds();
        if (!uiSoundOk) { Notify("Audio clip bindings unavailable", 2.5f); return; }
        PlayUiSound(SFX_THEME);
        Notify("UI sound test (open the menu / click items for more)", 3.f);
    });

    // --- Gun (3) ---
    AddMod(3, "gunfire", "Gun: Fire (Center Aim)", ModType::Action, nullptr, [this]() {
        FireGunAtAim();
    });
    if (isFg) AddMod(fgCat, "gunmonster", "Gun: Spawn Monster at Aim", ModType::Action, nullptr, [this]() {
        Ray r = input.hasRay ? input.ray : CamRay();
        RaycastHit hit{};
        Vector3 pos;
        if (RaycastWorld(r, hit)) pos = hit.point + Vector3(0, 0.35f, 0);
        else pos = r.origin + r.direction * 4.5f;
        SpawnFgMonsterAt(pos);
    });

    // --- Movement (1) extra ---
    AddSlider(1, "flyspeed", "Fly Speed", 6.f, 40.f, 1.f, 10.f, [this](float v) {
        flySpeed = v;
    }, " m/s", 0);
    AddMod(1, "noclipmove", "Noclip: Free Move", ModType::Toggle, [this](bool on) {
        noclipFreeMove = on;
        if (on && !noclipActive) Notify("Enable Noclip for free movement", 2.f);
    });
    AddSlider(1, "noclipspeed", "Noclip Speed", 1.f, 20.f, 0.5f, 6.f, [this](float v) {
        noclipMoveSpeed = v;
    }, " m/s", 1);
    AddMod(1, "up10", "Teleport Up +10m", ModType::Action, nullptr, [this]() {
        if (!playerGO || !IsAlive(playerGO)) { Notify("No player detected - use Player > Bind", 2.f); PlayUiSound(SFX_ERROR); return; }
        SetPlayerPos(PlayerPos() + Vector3(0, 10.f, 0));
        ZeroPlayerVelocity();
        hasLastPos = false;
        Notify("Teleported up 10m", 1.5f);
    });
    AddMod(1, "tpdown", "Teleport Down -3m", ModType::Action, nullptr, [this]() {
        if (!playerGO || !IsAlive(playerGO)) { Notify("No player detected - use Player > Bind", 2.f); PlayUiSound(SFX_ERROR); return; }
        SetPlayerPos(PlayerPos() + Vector3(0, -3.f, 0));
        ZeroPlayerVelocity();
        hasLastPos = false;
        Notify("Teleported down", 1.5f);
    });
    AddMod(1, "fwd5", "Teleport Forward +5m", ModType::Action, nullptr, [this]() {
        if (!playerGO || !IsAlive(playerGO)) { Notify("No player detected - use Player > Bind", 2.f); PlayUiSound(SFX_ERROR); return; }
        Vector3 f = (camT && IsAlive(camT)) ? GetForward(camT) : Vector3(0, 0, 1);
        f.y = 0.f;
        if (Length(f) < 0.1f) f = Vector3(0, 0, 1);
        f = Normalized(f);
        SetPlayerPos(PlayerPos() + f * 5.f);
        ZeroPlayerVelocity();
        hasLastPos = false;
        Notify("Teleported forward 5m", 1.5f);
    });

    // --- Player (3) extra ---
    AddMod(2, "flingup", "Fling Self Up", ModType::Action, nullptr, [this]() {
        if (!playerRb || !IsAlive(playerRb)) { Notify("No player rigidbody", 2.f); PlayUiSound(SFX_ERROR); return; }
        RBSetIsKinematic(playerRb, false);
        RBSetUseGravity(playerRb, true);
        RBWakeUp(playerRb);
        Vector3 v = RBGetVelocity(playerRb);
        RBSetVelocity(playerRb, Vector3(v.x, 15.f, v.z));
        Notify("Launched upward", 1.4f);
        Haptic(0.6f, 0.07f);
    });
    AddMod(2, "flingfwd", "Fling Self Forward", ModType::Action, nullptr, [this]() {
        if (!playerRb || !IsAlive(playerRb)) { Notify("No player rigidbody", 2.f); PlayUiSound(SFX_ERROR); return; }
        Vector3 f = (camT && IsAlive(camT)) ? GetForward(camT) : Vector3(0, 0, 1);
        f.y = 0.f;
        if (Length(f) < 0.1f) f = Vector3(0, 0, 1);
        f = Normalized(f);
        RBSetIsKinematic(playerRb, false);
        RBSetUseGravity(playerRb, true);
        RBWakeUp(playerRb);
        RBSetVelocity(playerRb, f * 17.f + Vector3(0, 5.5f, 0));
        Notify("Flung forward", 1.4f);
        Haptic(0.6f, 0.07f);
    });

    // --- Combat (5) extra ---
    AddMod(6, "aurapush", "Push Aura", ModType::Toggle, [this](bool on) {
        if (on) Notify("Push Aura ON (nearby objects)", 1.6f);
    }, nullptr, nullptr, {}, false, [this](float) { AuraPush(); });
    AddMod(6, "aurapull", "Pull Aura", ModType::Toggle, [this](bool on) {
        if (on) Notify("Pull Aura ON (nearby objects)", 1.6f);
    }, nullptr, nullptr, {}, false, [this](float) { AuraPull(); });
    AddMod(6, "nearlaunch", "Launch Nearby Objects", ModType::Action, nullptr, [this]() { LaunchNearby(); });
    AddMod(6, "nearfreeze", "Freeze Nearby Objects", ModType::Action, nullptr, [this]() { FreezeNearby(); });
    AddMod(6, "nearslow", "Slow Nearby Objects", ModType::Toggle, [this](bool on) {
        if (on) Notify("Slow aura ON", 1.4f);
    }, nullptr, nullptr, {}, false, [this](float) { SlowNearby(); });

    // --- World (5) extra ---
    AddMod(5, "unfreezeall", "Unfreeze All Tracked Objects", ModType::Action, nullptr, [this]() {
        ReleaseGrab();
        gunMagnetRb = nullptr;
        for (auto& s : gunFrozenList)
            if (s.rb && IsAlive(s.rb)) RBSetIsKinematic(s.rb, s.wasKinematic);
        gunFrozenList.clear();
        if (freezePhysics) {
            if (auto* m = FindMod("freezephys")) m->enabled = false;
            ToggleFreezePhysics(false);
        }
        Notify("Unfroze all tracked objects", 2.f);
    });
    AddMod(5, "gravityreset", "Reset Gravity", ModType::Action, nullptr, [this]() {
        if (auto* m = FindMod("gravity")) m->cycleIndex = 0;
        SetGravityIdx(0);
        if (altGravityOn) SetAltGravity(altGravityMode, false);
        Notify("Gravity reset", 1.5f);
    });
    AddMod(1, "platformself", "Spawn Platform at Feet", ModType::Action, nullptr, [this]() { SpawnPlatformAtFeet(); });
    AddMod(1, "spawnwall", "Spawn Wall at Aim", ModType::Action, nullptr, [this]() { SpawnWallAtAim(); });

    // --- Visuals (2) extra ---
    AddSlider(4, "esprange", "ESP Range", 20.f, 200.f, 5.f, 90.f, [this](float v) {
        espRange = v;
        espNextScan = 0.f;
    }, "m", 0);
    AddSlider(4, "espsize", "ESP Marker Size", 0.5f, 2.f, 0.05f, 1.f, [this](float v) {
        espSizeMult = v;
        uiDirtyText = true;
    }, "x", 2);
    AddSlider(4, "espalpha", "ESP Cham Opacity", 0.1f, 1.f, 0.05f, 0.92f, [this](float v) {
        espAlpha = v;
    }, "", 2);
    AddSlider(4, "esp_tag_scale", "ESP Tag Scale", 0.5f, 2.5f, 0.05f, 1.f, [this](float v) {
        espTagScale = v;
    }, "x", 2);
    AddSlider(4, "esp_tag_dist", "ESP Tag Range", 10.f, 200.f, 5.f, 60.f, [this](float v) {
        espTagRange = v;
    }, "m", 0);

    // --- v3.5: many more live sliders ---
    // Gun (3)
    AddSlider(3, "gunplatsize", "Gun: Platform Size", 0.5f, 5.f, 0.1f, 1.6f, [this](float v) {
        gunPlatSize = v;
    }, "m", 2);
    AddSlider(3, "guncubesize", "Gun: Cube Size", 0.1f, 2.f, 0.05f, 0.4f, [this](float v) {
        gunCubeSize = v;
    }, "m", 2);
    AddSlider(3, "gunforcemult", "Gun: Force Multiplier", 1.f, 40.f, 0.5f, 10.f, [this](float v) {
        gunLaunchForce = v;
    }, "x", 1);
    AddSlider(3, "gunmagnetrange", "Gun: Magnet Range", 2.f, 20.f, 0.5f, 8.f, [this](float v) {
        gunMagnetRange = v;
    }, "m", 1);

    // Movement (1)
    AddSlider(1, "flyvert", "Fly Vertical Speed", 0.1f, 2.f, 0.05f, 0.8f, [this](float v) {
        flyVertSpeed = v;
    }, "x", 2);
    AddSlider(1, "tpdistance", "Teleport Forward Distance", 1.f, 20.f, 0.5f, 3.f, [this](float v) {
        tpDistance = v;
    }, "m", 1);
    AddSlider(1, "jumpmult", "Jump Power Multiplier", 1.f, 5.f, 0.05f, 1.f, [this](float v) {
        jumpSliderMult = v;
        if (isGt && gtPlayerCls) ApplyGtTuning();
        else if (isFg) ApplyFgJumpTuning(false);
    }, "x", 2);
    AddSlider(1, "slidemult", "Slide Factor (GT)", 0.1f, 5.f, 0.05f, 1.f, [this](float v) {
        slideFactorSliderMult = v;
        if (isGt && gtPlayerCls) ApplyGtTuning();
    }, "x", 2);
    AddSlider(1, "slidecontrol", "Slide Control (GT)", 0.1f, 5.f, 0.05f, 1.f, [this](float v) {
        slideControlSliderMult = v;
        if (isGt && gtPlayerCls) ApplyGtTuning();
    }, "x", 2);
    AddSlider(1, "slidevel", "Slide Velocity Limit (GT)", 0.1f, 5.f, 0.05f, 1.f, [this](float v) {
        slideVelSliderMult = v;
        if (isGt && gtPlayerCls) ApplyGtTuning();
    }, "x", 2);
    AddSlider(1, "unstickmult", "Unstick Distance", 0.5f, 5.f, 0.05f, 1.f, [this](float v) {
        unstickSliderMult = v;
        if (isGt && gtPlayerCls) ApplyGtTuning();
        else if (armProxy.active && armProxy.mode == 2 && fgPlayerCls)
            SetInstFloat(armProxy.player, fgPlayerCls, "unStickDistance",
                         armProxy.baseUnstick * std::max(1.f, fgArmReachMult * 0.75f) * unstickSliderMult);
    }, "x", 2);
    AddSlider(1, "velocitylimit", "Velocity Limit (GT)", 0.1f, 5.f, 0.05f, 1.f, [this](float v) {
        veloSliderMult = v;
        if (isGt && gtPlayerCls) ApplyGtTuning();
    }, "x", 2);
    AddSlider(1, "buoyancy", "Buoyancy Extra (GT)", 0.f, 10.f, 0.1f, 0.f, [this](float v) {
        buoySliderAdd = v;
        if (isGt && gtPlayerCls) ApplyGtTuning();
    }, "", 1);
    AddSlider(1, "speedextra", "Extra Speed Multiplier", 1.f, 5.f, 0.05f, 1.f, [this](float v) {
        extraSpeedMult = v;
        hasLastPos = false;
    }, "x", 2);
    AddSlider(1, "sprintmult", "Sprint Multiplier", 1.f, 5.f, 0.05f, 1.f, [this](float v) {
        extraSprintMult = v;
        hasLastPos = false;
    }, "x", 2);
    AddSlider(1, "walkmult", "Walk Multiplier", 1.f, 5.f, 0.05f, 1.f, [this](float v) {
        extraWalkMult = v;
        hasLastPos = false;
    }, "x", 2);

    // Combat (6)
    AddSlider(6, "auraforce", "Aura Force", 1.f, 60.f, 1.f, 14.f, [this](float v) {
        auraForce = v;
    }, "", 1);
    AddSlider(6, "auraradius", "Aura Radius", 1.f, 15.f, 0.5f, 4.f, [this](float v) {
        auraRadius = v;
    }, "m", 1);
    AddSlider(6, "shoveforce", "Shove Force", 1.f, 80.f, 1.f, 20.f, [this](float v) {
        shoveForce = v;
    }, "", 1);
    AddSlider(6, "blackholepull", "Black Hole Pull", 1.f, 50.f, 1.f, 10.f, [this](float v) {
        blackholePull = v;
    }, "", 1);
    AddSlider(6, "forcefieldpush", "Force Field Push", 1.f, 60.f, 1.f, 18.f, [this](float v) {
        forcefieldPush = v;
    }, "", 1);

    // World (5)
    AddSlider(5, "timeslider", "Time Scale Slider", 0.f, 5.f, 0.05f, 1.f, [this](float v) {
        if (auto* m = FindMod("timescale")) { if (m->cycleIndex != 0) { m->cycleIndex = 0; if (m->onCycle) m->onCycle(0); } }
        if (!timeSliderOn) {
            savedTimeScale = Time_get_timeScale.valid() ? CallS<float>(Time_get_timeScale) : 1.f;
            timeSliderOn = true;
        }
        timeSliderVal = v;
        if (Time_set_timeScale.valid()) SetTimeScale(v);
    }, "x", 2);
    AddSlider(5, "gravslider", "Gravity Slider", -30.f, 30.f, 0.25f, -9.81f, [this](float v) {
        if (auto* m = FindMod("gravity")) { if (m->cycleIndex != 0) { m->cycleIndex = 0; if (m->onCycle) m->onCycle(0); } }
        if (altGravityOn) SetAltGravity(altGravityMode, false);
        if (!gravitySliderOn) {
            savedGravity = PhysGetGravity();
            gravitySliderOn = true;
        }
        gravitySliderVal = v;
        PhysSetGravity(Vector3(savedGravity.x, v, savedGravity.z));
    }, " m/s2", 2);
    AddSlider(5, "fixeddtslider", "Physics Step Slider", 0.005f, 0.1f, 0.001f, 0.02f, [this](float v) {
        if (auto* m = FindMod("fixeddt")) { if (m->cycleIndex != 0) { m->cycleIndex = 0; if (m->onCycle) m->onCycle(0); } }
        if (!fixedDtSliderOn) {
            savedFixedDtVal = Time_get_fixedDeltaTime.valid() ? CallS<float>(Time_get_fixedDeltaTime) : 0.02f;
            fixedDtSliderOn = true;
        }
        fixedDtVal = v;
        if (Time_set_fixedDeltaTime.valid()) SetFixedDelta(v);
    }, "s", 3);

    // Visuals (4)
    AddSlider(4, "fovslider", "Camera FOV Slider", 30.f, 140.f, 1.f, 60.f, [this](float v) {
        if (auto* m = FindMod("fov")) { if (m->cycleIndex != 0) { m->cycleIndex = 0; if (m->onCycle) m->onCycle(0); } }
        if (!fovSliderOn) {
            fovCam = CamGetMain();
            if (!fovCam) return;
            savedFovVal = Cam_get_fieldOfView.valid() ? CallI<float>(Cam_get_fieldOfView, fovCam) : 60.f;
            fovSliderOn = true;
        }
        fovSliderVal = v;
        if (Cam_set_fieldOfView.valid() && fovCam && IsAlive(fovCam))
            CallI<float>(Cam_set_fieldOfView, fovCam, v);
    }, "deg", 1);
    AddSlider(4, "farslider", "Far Clip Slider", 100.f, 5000.f, 50.f, 1000.f, [this](float v) {
        if (auto* m = FindMod("farclip")) { if (m->cycleIndex != 0) { m->cycleIndex = 0; if (m->onCycle) m->onCycle(0); } }
        if (!farSliderOn) {
            farCam = CamGetMain();
            if (!farCam) return;
            savedFarVal = Cam_get_farClipPlane.valid() ? CallI<float>(Cam_get_farClipPlane, farCam) : 1000.f;
            farSliderOn = true;
        }
        farSliderVal = v;
        if (Cam_set_farClipPlane.valid() && farCam && IsAlive(farCam))
            CallI<float>(Cam_set_farClipPlane, farCam, v);
    }, "m", 0);
    AddSlider(4, "nearclipslider", "Near Clip Slider", 0.01f, 0.5f, 0.01f, 0.3f, [this](float v) {
        if (auto* m = FindMod("nearclip")) { if (m->cycleIndex != 0) { m->cycleIndex = 0; if (m->onCycle) m->onCycle(0); } }
        if (!nearSliderOn) {
            nearCam = CamGetMain();
            if (!nearCam) return;
            savedNearVal = Cam_get_nearClipPlane.valid() ? CallI<float>(Cam_get_nearClipPlane, nearCam) : 0.3f;
            nearSliderOn = true;
        }
        nearSliderVal = v;
        if (Cam_set_nearClipPlane.valid() && nearCam && IsAlive(nearCam))
            CallI<float>(Cam_set_nearClipPlane, nearCam, v);
    }, "m", 2);
    AddSlider(4, "ambslider", "Ambient Intensity", 0.f, 5.f, 0.1f, 1.f, [this](float v) {
        if (!ambientSliderOn) {
            savedAmbientIntensity = RS_get_ambientIntensity.valid() ? CallS<float>(RS_get_ambientIntensity) : 1.f;
            ambientSliderOn = true;
        }
        ambientSliderVal = v;
        if (RS_set_ambientIntensity.valid()) CallS<void>(RS_set_ambientIntensity, v);
    }, "", 1);
    AddSlider(4, "fogdensslider", "Fog Density Slider", 0.f, 0.2f, 0.005f, 0.01f, [this](float v) {
        if (auto* m = FindMod("fogdensity")) { if (m->cycleIndex != 0) { m->cycleIndex = 0; if (m->onCycle) m->onCycle(0); } }
        if (!fogDensSliderOn) {
            savedFogDensity = RS_get_fogDensity.valid() ? CallS<float>(RS_get_fogDensity) : 0.01f;
            fogDensSliderOn = true;
        }
        fogDensVal = v;
        if (RS_set_fogDensity.valid()) CallS<void>(RS_set_fogDensity, v);
    }, "", 3);
    AddSlider(4, "fogstartslider", "Fog Start Distance", 0.f, 1000.f, 10.f, 0.f, [this](float v) {
        if (!fogStartSliderOn) {
            savedFogStart = RS_get_fogStartDistance.valid() ? CallS<float>(RS_get_fogStartDistance) : 0.f;
            fogStartSliderOn = true;
        }
        fogStartVal = v;
        if (RS_set_fogStartDistance.valid()) CallS<void>(RS_set_fogStartDistance, v);
    }, "m", 0);
    AddSlider(4, "fogendslider", "Fog End Distance", 50.f, 3000.f, 25.f, 300.f, [this](float v) {
        if (!fogEndSliderOn) {
            savedFogEnd = RS_get_fogEndDistance.valid() ? CallS<float>(RS_get_fogEndDistance) : 300.f;
            fogEndSliderOn = true;
        }
        fogEndVal = v;
        if (RS_set_fogEndDistance.valid()) CallS<void>(RS_set_fogEndDistance, v);
    }, "m", 0);
    AddSlider(4, "shadowslider", "Shadow Distance Slider", 0.f, 500.f, 5.f, 50.f, [this](float v) {
        if (auto* m = FindMod("shadowdist")) { if (m->cycleIndex != 0) { m->cycleIndex = 0; if (m->onCycle) m->onCycle(0); } }
        if (!shadowSliderOn) {
            if (URP_get_shadowDistance.valid()) URPGetFloat(URP_get_shadowDistance, savedShadowDist);
            else if (QS_get_shadowDistance.valid()) savedShadowDist = CallS<float>(QS_get_shadowDistance);
            shadowSliderOn = true;
        }
        shadowDistVal = v;
        if (URP_set_shadowDistance.valid()) URPSetFloat(URP_set_shadowDistance, v);
        else if (QS_set_shadowDistance.valid()) CallS<void>(QS_set_shadowDistance, v);
    }, "m", 0);
    AddSlider(4, "renderscaleslider", "Render Scale Slider", 0.25f, 1.5f, 0.05f, 1.f, [this](float v) {
        if (auto* m = FindMod("texquality")) { if (m->cycleIndex != 0) { m->cycleIndex = 0; if (m->onCycle) m->onCycle(0); } }
        if (!renderScaleSliderOn) {
            URPGetFloat(URP_get_renderScale, savedRenderScale);
            renderScaleSliderOn = true;
        }
        renderScaleVal = v;
        if (URP_set_renderScale.valid()) URPSetFloat(URP_set_renderScale, v);
    }, "x", 2);
    AddSlider(4, "lightslider", "All Lights Intensity", 0.f, 3.f, 0.05f, 1.f, [this](float v) {
        if (!lightSliderOn) {
            lightBaseIntensity.clear();
            if (cLight) {
                for (void* l : FindObjectsOfType(cLight)) {
                    if (!l || !IsAlive(l)) continue;
                    float base = Light_get_intensity.valid() ? CallI<float>(Light_get_intensity, l) : 1.f;
                    lightBaseIntensity.push_back({l, base});
                    if (lightBaseIntensity.size() >= 96) break;
                }
            }
            lightSliderOn = true;
        }
        lightIntensityVal = v;
        if (Light_set_intensity.valid()) {
            for (auto& p : lightBaseIntensity)
                if (p.first && IsAlive(p.first)) CallI<void>(Light_set_intensity, p.first, p.second * v);
        }
    }, "x", 2);

    // Fun (8)
    AddSlider(8, "funscale", "Spawn Size Multiplier", 0.25f, 4.f, 0.05f, 1.f, [this](float v) {
        funSpawnScale = v;
    }, "x", 2);
    AddSlider(8, "wallsize", "Wall Block Size", 0.25f, 3.f, 0.05f, 1.f, [this](float v) {
        wallSize = v;
    }, "x", 2);
    AddSlider(8, "platformsize", "Platform Size", 0.25f, 4.f, 0.05f, 1.f, [this](float v) {
        platformSize = v;
    }, "x", 2);
    AddSlider(8, "firesparks", "Firework Spark Count", 5.f, 60.f, 1.f, 20.f, [this](float v) {
        fireworkCount = v;
    }, "", 0);
    AddSlider(8, "rainsize", "Cube Rain Size", 0.1f, 2.f, 0.05f, 0.35f, [this](float v) {
        rainSize = v;
    }, "m", 2);

    // --- Fun (2) extra ---
    AddMod(-1, "fireworks", "Fireworks Burst", ModType::Action, nullptr, [this]() { SpawnFireworks(); });
    AddMod(-1, "tornado", "Tornado Aura", ModType::Toggle, [this](bool on) {
        if (on) Notify("TORNADO!", 1.6f);
    }, nullptr, nullptr, {}, false, [this](float) { TornadoTick(); });

    if (isFg) BuildFgMonsterMods();
}

// ===========================================================================
// Helpers for game-specific, audio, fun and combat mods
// ===========================================================================
// ---------------------------------------------------------------------------
// Gorilla Tag backend (v3.4): GTPlayer / VRRig / GorillaTagger / PhotonNetworkController
// ---------------------------------------------------------------------------
void Menu::ScanGt() {
    if (!isGt) return;
    if (realNow < nextGtScan) return;
    nextGtScan = realNow + 0.8f;
    if (!gtPlayerCls) gtPlayerCls = FindClass("GorillaLocomotion", "GTPlayer");
    if (!gtRigCls) gtRigCls = FindClass("", "VRRig");
    if (!gtTaggerCls) gtTaggerCls = FindClass("", "GorillaTagger");
    if (!gtPncCls) gtPncCls = FindClass("GorillaNetworking", "PhotonNetworkController");

    if (gtPlayerCls) {
        static void* seenCls = nullptr;
        static void* instField = nullptr;
        static MethodRef mGetInst;
        if (seenCls != gtPlayerCls) {
            seenCls = gtPlayerCls;
            instField = FindField(gtPlayerCls, "_instance");
            mGetInst = FindMethod(gtPlayerCls, "get_Instance", {}, false);
        }
        void* p = nullptr;
        if (instField) GetStaticFieldRaw(instField, &p, sizeof(p));
        if ((!p || !IsAlive(p)) && mGetInst.valid()) p = CallS<void*>(mGetInst);
        if (!p || !IsAlive(p)) {
            for (void* o : FindObjectsOfType(gtPlayerCls)) if (o && IsAlive(o)) { p = o; break; }
        }
        if (p && IsAlive(p)) {
            if (p != gtPlayerInst) {
                gtPlayerInst = p;
                gtTuneBaseSet = false;
                gtScaleBaseSet = false;
                gtNeedsApply = true;
                void* go = CompGameObject(p);
                Log("GT bound GTPlayer=%p go=%p name='%s'", p, go, go ? NameOf(go).c_str() : "?");
            }
        } else if (gtPlayerInst && !IsAlive(gtPlayerInst)) {
            gtPlayerInst = nullptr;
            gtTuneBaseSet = false;
            gtScaleBaseSet = false;
        }
    }
    if (gtTaggerCls) {
        static void* seenCls = nullptr;
        static void* instField = nullptr;
        static MethodRef mGetInst;
        if (seenCls != gtTaggerCls) {
            seenCls = gtTaggerCls;
            instField = FindField(gtTaggerCls, "_instance");
            mGetInst = FindMethod(gtTaggerCls, "get_Instance", {}, false);
        }
        void* t = nullptr;
        if (instField) GetStaticFieldRaw(instField, &t, sizeof(t));
        if ((!t || !IsAlive(t)) && mGetInst.valid()) t = CallS<void*>(mGetInst);
        if (t && IsAlive(t)) {
            if (t != gtTaggerInst) { gtTaggerInst = t; Log("GT bound GorillaTagger=%p", t); }
        } else if (gtTaggerInst && !IsAlive(gtTaggerInst)) {
            gtTaggerInst = nullptr;
        }
    }
    if (gtRigCls) {
        static void* seenCls = nullptr;
        static void* localField = nullptr;
        static MethodRef mLocal;
        if (seenCls != gtRigCls) {
            seenCls = gtRigCls;
            localField = FindField(gtRigCls, "gLocalRig");
            mLocal = FindMethod(gtRigCls, "get_LocalRig", {}, false);
        }
        void* r = nullptr;
        if (localField) GetStaticFieldRaw(localField, &r, sizeof(r));
        if ((!r || !IsAlive(r)) && gtTaggerInst && gtTaggerCls)
            r = GetInstObject(gtTaggerInst, gtTaggerCls, "offlineVRRig");
        if ((!r || !IsAlive(r)) && mLocal.valid()) r = CallS<void*>(mLocal);
        if ((!r || !IsAlive(r)) && gtRigInst && IsAlive(gtRigInst)) r = gtRigInst;
        if (r && IsAlive(r)) {
            void* rgo = CompGameObject(r);
            if (r != gtRigInst || rgo != gtRigGo) {
                gtRigInst = r;
                gtRigGo = rgo;
                Log("GT bound local VRRig=%p go=%p", r, rgo);
                if (gtScaleTarget != 1.f) gtNeedsApply = true;
            }
        } else if (gtRigInst && !IsAlive(gtRigInst)) {
            gtRigInst = nullptr;
            gtRigGo = nullptr;
        }
    }
    if (gtPncCls) {
        static void* seenCls = nullptr;
        static void* instField = nullptr;
        if (seenCls != gtPncCls) {
            seenCls = gtPncCls;
            instField = FindField(gtPncCls, "Instance");
        }
        void* pnc = nullptr;
        if (instField) GetStaticFieldRaw(instField, &pnc, sizeof(pnc));
        if (pnc && IsAlive(pnc)) gtPncInst = pnc;
        else if (gtPncInst && !IsAlive(gtPncInst)) gtPncInst = nullptr;
    }
}
void* Menu::GtPlayer() {
    if (!isGt) return nullptr;
    if ((!gtPlayerInst || !IsAlive(gtPlayerInst)) && realNow >= nextGtScan) ScanGt();
    return (gtPlayerInst && IsAlive(gtPlayerInst)) ? gtPlayerInst : nullptr;
}
void* Menu::GtTagger() {
    if (!isGt) return nullptr;
    if ((!gtTaggerInst || !IsAlive(gtTaggerInst)) && realNow >= nextGtScan) ScanGt();
    return (gtTaggerInst && IsAlive(gtTaggerInst)) ? gtTaggerInst : nullptr;
}
void* Menu::GtLocalRig() {
    if (!isGt) return nullptr;
    if ((!gtRigInst || !IsAlive(gtRigInst)) && realNow >= nextGtScan) ScanGt();
    return (gtRigInst && IsAlive(gtRigInst)) ? gtRigInst : nullptr;
}
void* Menu::GtPnc() {
    if (!isGt) return nullptr;
    if ((!gtPncInst || !IsAlive(gtPncInst)) && realNow >= nextGtScan) ScanGt();
    return (gtPncInst && IsAlive(gtPncInst)) ? gtPncInst : nullptr;
}
bool Menu::GtInWater() {
    void* p = GtPlayer();
    if (!p || !gtPlayerCls) return false;
    return GetInstBool(p, gtPlayerCls, "bodyInWater", false) ||
           GetInstBool(p, gtPlayerCls, "headInWater", false);
}
void Menu::ApplyGtTuning() {
    if (!isGt) return;
    void* p = GtPlayer();
    if (!p || !gtPlayerCls) return;
    if (!gtTuneBaseSet || gtTuneBasePlayer != p) {
        gtTuneBasePlayer = p;
        gtBaseMaxArm = GetInstFloat(p, gtPlayerCls, "maxArmLength", 1.5f);
        gtBaseUnstick = GetInstFloat(p, gtPlayerCls, "unStickDistance", 0.5f);
        gtBaseMaxJump = GetInstFloat(p, gtPlayerCls, "maxJumpSpeed", 6.5f);
        gtBaseJumpMul = GetInstFloat(p, gtPlayerCls, "_jumpMultiplier", 1.1f);
        gtBaseSlideFactor = GetInstFloat(p, gtPlayerCls, "defaultSlideFactor", 0.03f);
        gtBaseSlideControl = GetInstFloat(p, gtPlayerCls, "slideControl", 0.007f);
        gtBaseSlideVel = GetInstFloat(p, gtPlayerCls, "slideVelocityLimit", 0.7f);
        gtBaseVelo = GetInstFloat(p, gtPlayerCls, "velocityLimit", 0.3f);
        gtBaseBuoy = GetInstFloat(p, gtPlayerCls, "buoyancyExtension", 0.f);
        gtTuneBaseSet = true;
        Log("GT tuning base: arm=%.3f unstick=%.3f maxJump=%.3f jumpMul=%.3f slide=%.4f slideCtrl=%.4f slideVel=%.3f velLimit=%.3f buoy=%.3f",
            gtBaseMaxArm, gtBaseUnstick, gtBaseMaxJump, gtBaseJumpMul, gtBaseSlideFactor,
            gtBaseSlideControl, gtBaseSlideVel, gtBaseVelo, gtBaseBuoy);
    }
    float armMul = fgArmReachMult;
    if (armMul < 0.5f) armMul = 0.5f;
    if (armMul > 8.f) armMul = 8.f;
    SetInstFloat(p, gtPlayerCls, "maxArmLength", gtBaseMaxArm * armMul);
    float unstickMul = std::max(1.f, armMul * 0.75f) * unstickSliderMult;
    if (gtStickyOn) unstickMul *= 2.f;
    SetInstFloat(p, gtPlayerCls, "unStickDistance", gtBaseUnstick * unstickMul);
    float jumpMul = fgJumpForceMult * (fgHighJumpOn ? 2.2f : 1.f) * jumpSliderMult;
    SetInstFloat(p, gtPlayerCls, "maxJumpSpeed", gtBaseMaxJump * jumpMul);
    SetInstFloat(p, gtPlayerCls, "_jumpMultiplier", gtBaseJumpMul * jumpMul);
    SetInstFloat(p, gtPlayerCls, "defaultSlideFactor", gtBaseSlideFactor * (gtSlideyOn ? 2.f : 1.f) * slideFactorSliderMult);
    SetInstFloat(p, gtPlayerCls, "slideControl", gtBaseSlideControl * (gtSlideyOn ? 1.5f : 1.f) * slideControlSliderMult);
    SetInstFloat(p, gtPlayerCls, "slideVelocityLimit", gtBaseSlideVel * (gtSlideyOn ? 1.3f : 1.f) * slideVelSliderMult);
    SetInstFloat(p, gtPlayerCls, "buoyancyExtension", gtBaseBuoy + (gtFloatyOn ? 2.5f : 0.f) + buoySliderAdd);
    SetInstFloat(p, gtPlayerCls, "velocityLimit",
                 gtBaseVelo * (gtVeloLimitVal > 1.001f ? gtVeloLimitVal : 1.f) * veloSliderMult);
    gtNeedsApply = false;
}
void Menu::ApplyPlayerScale(float mult) {
    if (mult < 0.25f) mult = 0.25f;
    if (mult > 4.f) mult = 4.f;
    gtScaleTarget = mult;
    if (!isGt) return;
    void* p = GtPlayer();
    if (!p || !gtPlayerCls) {
        if (mult > 1.01f) Notify("Player component not found", 2.f);
        return;
    }
    if (!gtScaleBaseSet || gtScaleBasePlayer != p) {
        gtScaleBasePlayer = p;
        gtBaseScaleMult = GetInstFloat(p, gtPlayerCls, "scaleMultiplier", 1.f);
        gtBaseScaleNative = GetInstFloat(p, gtPlayerCls, "nativeScale", 1.f);
        gtScaleBaseSet = true;
    }
    float target = gtBaseScaleMult * mult;
    float curP = GetInstFloat(p, gtPlayerCls, "scaleMultiplier", target);
    if (std::fabs(curP - target) > 0.01f) {
        static void* seenCls = nullptr;
        static MethodRef mGtSetMult;
        if (seenCls != gtPlayerCls) {
            seenCls = gtPlayerCls;
            mGtSetMult = FindMethod(gtPlayerCls, "SetScaleMultiplier", {TS::Float()}, false);
        }
        if (mGtSetMult.valid()) CallI<void>(mGtSetMult, p, target);
        if (std::fabs(GetInstFloat(p, gtPlayerCls, "scaleMultiplier", target) - target) > 0.01f)
            SetInstFloat(p, gtPlayerCls, "scaleMultiplier", target);
    }
    void* rig = GtLocalRig();
    if (rig && gtRigCls) {
        if (!gtRigScaleBaseSet || gtScaleBaseRig != rig) {
            gtScaleBaseRig = rig;
            gtBaseRigScale = GetInstFloat(rig, gtRigCls, "scaleMultiplier", 1.f);
            gtBaseRigNative = GetInstFloat(rig, gtRigCls, "nativeScale", 1.f);
            gtRigScaleBaseSet = true;
        }
        float rigTarget = gtBaseRigScale * mult;
        float curR = GetInstFloat(rig, gtRigCls, "scaleMultiplier", rigTarget);
        if (std::fabs(curR - rigTarget) > 0.01f) {
            static void* seenRigCls = nullptr;
            static MethodRef mVrSetMult, mVrScaleUpdate, mVrResize;
            if (seenRigCls != gtRigCls) {
                seenRigCls = gtRigCls;
                mVrSetMult = FindMethod(gtRigCls, "set_ScaleMultiplier", {TS::Float()}, false);
                mVrScaleUpdate = FindMethod(gtRigCls, "ScaleUpdate", {}, false);
                mVrResize = FindMethod(gtRigCls, "VRRigResize", {TS::Float()}, false);
            }
            if (mVrSetMult.valid()) CallI<void>(mVrSetMult, rig, rigTarget);
            if (std::fabs(GetInstFloat(rig, gtRigCls, "scaleMultiplier", rigTarget) - rigTarget) > 0.01f)
                SetInstFloat(rig, gtRigCls, "scaleMultiplier", rigTarget);
            if (mVrScaleUpdate.valid()) CallI<void>(mVrScaleUpdate, rig);
            else if (mVrResize.valid()) CallI<void>(mVrResize, rig, rigTarget);
        }
    }
    gtNeedsApply = false;
    static float lastLogged = -1.f;
    if (std::fabs(lastLogged - mult) > 0.001f) {
        lastLogged = mult;
        Log("pscale(GT): target %.2f (gtPlayer=%p rig=%p)", mult, p, rig);
    }
}

void Menu::RestoreUniversalSize() {
    if (uniSizeRoot && uniSizeBaseValid && IsAlive(uniSizeRoot))
        SetLocalScale(uniSizeRoot, uniSizeBaseScale);
    uniSizeRoot = nullptr;
    uniSizeBaseValid = false;
    uniSizeBaseScale = Vector3(1.f, 1.f, 1.f);
    if (uniSizeFgPlayer && uniSizeFgBaseValid && fgPlayerCls && IsAlive(uniSizeFgPlayer))
        SetInstFloat(uniSizeFgPlayer, fgPlayerCls, "size", uniSizeFgBase);
    uniSizeFgPlayer = nullptr;
    uniSizeFgBaseValid = false;
    uniSizeFgBase = 1.f;
    uniSizeMult = 1.f;
    nextUniSizeApply = 0.f;
}

void Menu::ApplyUniversalSize(float mult) {
    if (mult < 0.1f) mult = 0.1f;
    if (mult > 5.f) mult = 5.f;
    uniSizeMult = mult;
    bool one = std::fabs(mult - 1.f) < 0.002f;
    if (isGt) {
        // GT has its own network-aware scale handling through scaleMultiplier/rig sockets.
        RestoreUniversalSize();
        uniSizeMult = mult;
        ApplyPlayerScale(mult);
        return;
    }
    if (isFg) {
        // FG exposes a native player "size" field used by its avatar rig.
        if (uniSizeRoot && uniSizeBaseValid && IsAlive(uniSizeRoot))
            SetLocalScale(uniSizeRoot, uniSizeBaseScale);
        uniSizeRoot = nullptr;
        uniSizeBaseValid = false;
        void* p = FgPlayer();
        if (!p || !fgPlayerCls) {
            if (!one && realNow - nextUniSizeApply > 2.f) Notify("Player component not found", 1.8f);
            return;
        }
        if (!uniSizeFgBaseValid || uniSizeFgPlayer != p) {
            uniSizeFgPlayer = p;
            uniSizeFgBase = GetInstFloat(p, fgPlayerCls, "size", 1.f);
            if (uniSizeFgBase <= 0.f || uniSizeFgBase > 10.f) uniSizeFgBase = 1.f;
            uniSizeFgBaseValid = true;
        }
        SetInstFloat(p, fgPlayerCls, "size", uniSizeFgBase * mult);
        static float lastFgLog = -1.f;
        if (std::fabs(lastFgLog - mult) > 0.001f) {
            lastFgLog = mult;
            Log("unisize(FG): %.2fx size=%.2f", mult, uniSizeFgBase * mult);
        }
        return;
    }
    // Universal fallback (AC / TDiB / Dumb / generic): scale the avatar/player transform.
    if (one) {
        RestoreUniversalSize();
        return;
    }
    void* t = nullptr;
    if (isDumb) {
        // Prefer the visible Playermodel so the camera/controller rig is never scaled.
        t = FindPlayermodel(camT);
        if (!t || !IsAlive(t)) {
            void* dp = DumbPlayer();
            t = dp ? CompTransform(dp) : nullptr;
        }
    } else if (isTdib) {
        // Prefer the local ape rig so the camera is not scaled when it exists.
        void* rig = TdibLocalRig();
        t = rig ? CompTransform(rig) : nullptr;
        if (!t || !IsAlive(t)) {
            void* tp = TdibPlayer();
            t = tp ? CompTransform(tp) : nullptr;
        }
    } else if (isKord) {
        // Prefer the local RealtimeAvatar root so the camera/player rig is not scaled.
        void* av = KordLocalAvatar();
        t = av ? CompTransform(av) : nullptr;
        if (!t || !IsAlive(t)) {
            void* kp = KordPlayer();
            t = kp ? CompTransform(kp) : nullptr;
        }
    }
    if (!t || !IsAlive(t))
        t = (playerT && IsAlive(playerT)) ? playerT
                                          : ((playerGO && IsAlive(playerGO)) ? GOTransform(playerGO) : nullptr);
    if (!t) {
        if (realNow - nextUniSizeApply > 2.f) Notify("Player not bound - use Player > Bind Nearest Body", 2.f);
        return;
    }
    if (!uniSizeBaseValid || uniSizeRoot != t || !uniSizeRoot || !IsAlive(uniSizeRoot)) {
        if (uniSizeRoot && uniSizeBaseValid && IsAlive(uniSizeRoot))
            SetLocalScale(uniSizeRoot, uniSizeBaseScale);
        uniSizeRoot = t;
        uniSizeBaseScale = GetLocalScale(t);
        uniSizeBaseValid = true;
    }
    SetLocalScale(t, Vector3(uniSizeBaseScale.x * mult, uniSizeBaseScale.y * mult,
                             uniSizeBaseScale.z * mult));
    static float lastLog = -1.f;
    if (std::fabs(lastLog - mult) > 0.001f) {
        lastLog = mult;
        Log("unisize: %.2fx root=%p base=(%.2f,%.2f,%.2f)", mult, t,
            uniSizeBaseScale.x, uniSizeBaseScale.y, uniSizeBaseScale.z);
    }
}

void Menu::GtTick(float rd) {
    (void) rd;
    if (!isGt) return;
    void* p = GtPlayer();
    bool inWater = false;
    if (p && gtPlayerCls) {
        static void* seenCls = nullptr;
        static void* fBody = nullptr;
        static void* fHead = nullptr;
        if (seenCls != gtPlayerCls) {
            seenCls = gtPlayerCls;
            fBody = FindField(gtPlayerCls, "bodyInWater");
            fHead = FindField(gtPlayerCls, "headInWater");
        }
        bool bw = false, hw = false;
        if (fBody) GetInstanceFieldRaw(p, fBody, &bw, sizeof(bw));
        if (fHead) GetInstanceFieldRaw(p, fHead, &hw, sizeof(hw));
        inWater = bw || hw;
    }
    gtInWater = inWater;
    if (gtNeedsApply) {
        bool anyTune = fgHighJumpOn || fgJumpForceMult > 1.001f || fgArmReachMult > 1.001f ||
                       gtStickyOn || gtSlideyOn || gtFloatyOn || gtSwimOn || gtVeloLimitVal > 1.001f;
        if (anyTune) ApplyGtTuning();
        if (gtScaleTarget != 1.f) ApplyPlayerScale(gtScaleTarget);
        gtNeedsApply = false;
    }
    if (gtScaleTarget != 1.f && realNow >= nextGtScaleApply) {
        nextGtScaleApply = realNow + 0.5f;
        ApplyPlayerScale(gtScaleTarget);
    }
    if (gtTaggerScaleMult != 1.f && realNow >= gtNextTaggerScale) {
        gtNextTaggerScale = realNow + 0.35f;
        ApplyGtTaggerScale(gtTaggerScaleMult, false);
    }
}
void Menu::ScanFg() {
    if (!isFg) return;
    if (realNow < nextFgScan && fgPlayerInst && IsAlive(fgPlayerInst)) return;
    nextFgScan = realNow + 1.5f;
    fgPlayerCls = FindClass("FearingGorilla.Locomotion", "Player");
    fgEasyCls = FindClass("", "EasyMovement");
    fgPunchCls = FindClass("PunchMod", "Plugin");
    fgPunchHandCls = FindClass("PunchMod", "PunchHandManager");
    fgHeartCls = FindClass("", "HeartDash");
    fgClimbCls = FindClass("", "Climbing");
    fgRigCls = FindClass("", "Rig");
    auto first = [](void* cls) -> void* {
        if (!cls) return nullptr;
        for (void* o : FindObjectsOfType(cls)) if (o && IsAlive(o)) return o;
        return nullptr;
    };
    if (!fgPlayerInst || !IsAlive(fgPlayerInst)) fgPlayerInst = first(fgPlayerCls);
    if (!fgEasyInst || !IsAlive(fgEasyInst)) {
        fgEasyInst = first(fgEasyCls);
        if (!fgEasyInst && fgEasyCls && fgPlayerInst && IsAlive(fgPlayerInst)) {
            void* pgo = CompGameObject(fgPlayerInst);
            if (pgo) {
                for (void* o : GetComponentsInChildren(pgo, fgEasyCls))
                    if (o && IsAlive(o)) { fgEasyInst = o; break; }
            }
        }
    }
    if (!fgPunchInst || !IsAlive(fgPunchInst)) fgPunchInst = first(fgPunchCls);
    if (!fgHeartInst || !IsAlive(fgHeartInst)) fgHeartInst = first(fgHeartCls);
    if (!fgRigInst || !IsAlive(fgRigInst)) {
        fgRigInst = nullptr;
        if (fgRigCls) {
            for (void* o : FindObjectsOfType(fgRigCls)) {
                if (!o || !IsAlive(o)) continue;
                if (!fgRigInst) fgRigInst = o;
                if (GetInstBool(o, fgRigCls, "isLocalRig", false)) { fgRigInst = o; break; }
            }
        }
    }
    fgClimbInsts.clear();
    if (fgClimbCls) {
        for (void* o : FindObjectsOfType(fgClimbCls)) if (o && IsAlive(o)) fgClimbInsts.push_back(o);
    }
    int st = (fgPlayerCls ? 1 : 0) | (fgEasyCls ? 2 : 0) | (fgPunchCls ? 4 : 0) | (fgPunchHandCls ? 8 : 0) |
             (fgHeartCls ? 16 : 0) | (fgClimbCls ? 32 : 0) | (fgRigCls ? 64 : 0) |
             (fgPlayerInst ? 128 : 0) | (fgEasyInst ? 256 : 0) | (fgPunchInst ? 512 : 0) |
             (fgHeartInst ? 1024 : 0) | (fgRigInst ? 2048 : 0);
    static int lastSt = -1;
    if (st != lastSt) {
        lastSt = st;
        Log("fg scan: Player=%p Easy=%p Punch=%p Heart=%p Rig=%p Climbs=%zu | classes P=%p E=%p Pn=%p H=%p R=%p C=%p",
            fgPlayerInst, fgEasyInst, fgPunchInst, fgHeartInst, fgRigInst, fgClimbInsts.size(),
            fgPlayerCls, fgEasyCls, fgPunchCls, fgHeartCls, fgRigCls, fgClimbCls);
    }
}
void Menu::ApplyFgJumpTuning(bool notify) {
    if (isGt) {
        if (!GtPlayer()) {
            if (notify) Notify("Player component not found (enter a game)", 2.f);
            return;
        }
        ApplyGtTuning();
        return;
    }
    void* p = FgPlayer();
    if (!p) {
        if (notify) Notify("Player component not found", 2.f);
        return;
    }
    if (!fgJumpBaseSet) {
        fgJumpBaseMul = GetInstFloat(p, fgPlayerCls, "jumpMultiplier", 1.f);
        fgJumpBaseMax = GetInstFloat(p, fgPlayerCls, "maxJumpSpeed", 10.f);
        fgJumpBaseSet = true;
    }
    float mul = fgJumpForceMult * jumpSliderMult;
    if (fgHighJumpOn) mul *= 2.2f;
    SetInstFloat(p, fgPlayerCls, "jumpMultiplier", fgJumpBaseMul * mul);
    SetInstFloat(p, fgPlayerCls, "maxJumpSpeed", fgJumpBaseMax * mul);
}
void* Menu::FgPlayer() {
    if (!isFg) return nullptr;
    ScanFg();
    // Prefer PlayerManager.bubb.bubc (the local player's locomotion component) so mods
    // never target a remote Player instance when several exist.
    static void* pmCls = nullptr;
    static void* bubbF = nullptr;
    static void* bubcF = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        pmCls = FindClass("", "PlayerManager");
        if (pmCls) {
            bubbF = FindField(pmCls, "bubb");
            bubcF = FindField(pmCls, "bubc");
        }
    }
    if (pmCls && bubbF && bubcF) {
        void* inst = nullptr;
        if (GetStaticFieldRaw(bubbF, &inst, sizeof(inst)) && inst) {
            void* pl = nullptr;
            if (GetInstanceFieldRaw(inst, bubcF, &pl, sizeof(pl)) && pl && IsAlive(pl)) {
                fgPlayerInst = pl;
                return pl;
            }
        }
    }
    return (fgPlayerInst && IsAlive(fgPlayerInst)) ? fgPlayerInst : nullptr;
}
void* Menu::FgEasy() { ScanFg(); return (fgEasyInst && IsAlive(fgEasyInst)) ? fgEasyInst : nullptr; }
void* Menu::FgPunch() { ScanFg(); return (fgPunchInst && IsAlive(fgPunchInst)) ? fgPunchInst : nullptr; }
void* Menu::FgHeart() { ScanFg(); return (fgHeartInst && IsAlive(fgHeartInst)) ? fgHeartInst : nullptr; }
void* Menu::FgRig() {
    if (!isFg) return nullptr;
    ScanFg();
    // Prefer the PlayerManager's localRig when available.
    static void* pmCls = nullptr;
    static void* bubbF = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        pmCls = FindClass("", "PlayerManager");
        if (pmCls) bubbF = FindField(pmCls, "bubb");
    }
    if (pmCls && bubbF) {
        void* inst = nullptr;
        if (GetStaticFieldRaw(bubbF, &inst, sizeof(inst)) && inst) {
            void* r = GetInstObject(inst, pmCls, "localRig");
            if (!r || !IsAlive(r)) r = GetInstObject(inst, pmCls, "myRig");
            if (r && IsAlive(r)) { fgRigInst = r; return r; }
        }
    }
    return (fgRigInst && IsAlive(fgRigInst)) ? fgRigInst : nullptr;
}
std::vector<void*> Menu::FgClimbs() { ScanFg(); return fgClimbInsts; }

void Menu::ApplyArmReach(float mult) {
    if (mult < 0.5f) mult = 0.5f;
    if (mult > 8.f) mult = 8.f;
    fgArmReachMult = mult;
    if (mult <= 1.001f) {
        RestoreArmProxy();
        if (isGt) ApplyGtTuning();
        return;
    }
    if (isGt) {
        void* p = GtPlayer();
        if (!p) {
            if (mult > 1.01f) Notify("Player component not found (enter a game first)", 2.2f);
            return;
        }
        if (armProxy.active && (armProxy.mode != 1 || armProxy.player != p)) RestoreArmProxy();
        if (!armProxy.active) {
            void* lgo = CreateEmptyGameObject("IIUni_ArmProxyL");
            void* rgo = CreateEmptyGameObject("IIUni_ArmProxyR");
            void* ltr = lgo ? GOTransform(lgo) : nullptr;
            void* rtr = rgo ? GOTransform(rgo) : nullptr;
            if (!lgo || !rgo || !ltr || !rtr) {
                if (lgo) Destroy(lgo);
                if (rgo) Destroy(rgo);
                Notify("Long Arms: proxy creation failed", 2.2f);
                return;
            }
            if (!IsReadableAddress(reinterpret_cast<char*>(p) + 0x188, sizeof(void*)) ||
                !IsReadableAddress(reinterpret_cast<char*>(p) + 0x2a8, sizeof(void*)) ||
                !IsReadableAddress(reinterpret_cast<char*>(p) + 0x330, sizeof(float)) ||
                !IsReadableAddress(reinterpret_cast<char*>(p) + 0x1c4, sizeof(float)) ||
                !IsReadableAddress(reinterpret_cast<char*>(p) + 0x2e4, sizeof(float))) {
                Destroy(lgo);
                Destroy(rgo);
                Notify("Long Arms: player layout mismatch", 2.2f);
                return;
            }
            void* lOrig = *reinterpret_cast<void**>(reinterpret_cast<char*>(p) + 0x188);
            void* rOrig = *reinterpret_cast<void**>(reinterpret_cast<char*>(p) + 0x2a8);
            if (!lOrig || !rOrig || !IsAlive(lOrig) || !IsAlive(rOrig)) {
                Destroy(lgo);
                Destroy(rgo);
                Notify("Long Arms: hand transforms not ready", 2.2f);
                return;
            }
            armProxy = ArmProxyState{};
            armProxy.mode = 1;
            armProxy.player = p;
            armProxy.leftOrig = lOrig;
            armProxy.rightOrig = rOrig;
            armProxy.leftGo = lgo;
            armProxy.rightGo = rgo;
            armProxy.leftTr = ltr;
            armProxy.rightTr = rtr;
            armProxy.leftHandle = api.gchandle_new ? api.gchandle_new(lgo, true) : 0;
            armProxy.rightHandle = api.gchandle_new ? api.gchandle_new(rgo, true) : 0;
            armProxy.baseMaxP = *reinterpret_cast<float*>(reinterpret_cast<char*>(p) + 0x330);
            armProxy.baseMaxL = *reinterpret_cast<float*>(reinterpret_cast<char*>(p) + 0x1c4);
            armProxy.baseMaxR = *reinterpret_cast<float*>(reinterpret_cast<char*>(p) + 0x2e4);
            if (armProxy.baseMaxP < 0.01f) armProxy.baseMaxP = 1.5f;
            if (armProxy.baseMaxL < 0.01f) armProxy.baseMaxL = armProxy.baseMaxP;
            if (armProxy.baseMaxR < 0.01f) armProxy.baseMaxR = armProxy.baseMaxP;
            armProxy.baseArmReach = armProxy.baseMaxP;
            armProxy.baseUnstick = GetInstFloat(p, gtPlayerCls, "unStickDistance", 0.5f);
            armProxy.baseValid = true;
            *reinterpret_cast<void**>(reinterpret_cast<char*>(p) + 0x188) = ltr;
            *reinterpret_cast<void**>(reinterpret_cast<char*>(p) + 0x2a8) = rtr;
            armProxy.active = true;
            Log("longarms(GT): proxies %p/%p (orig %p/%p) base maxP=%.2f L=%.2f R=%.2f",
                ltr, rtr, lOrig, rOrig, armProxy.baseMaxP, armProxy.baseMaxL, armProxy.baseMaxR);
        }
        *reinterpret_cast<float*>(reinterpret_cast<char*>(p) + 0x330) = armProxy.baseMaxP * mult;
        *reinterpret_cast<float*>(reinterpret_cast<char*>(p) + 0x1c4) = armProxy.baseMaxL * mult;
        *reinterpret_cast<float*>(reinterpret_cast<char*>(p) + 0x2e4) = armProxy.baseMaxR * mult;
        ApplyGtTuning();
        ArmProxyTick(0.f);
        Log("longarms(GT): reach x%.2f active=%d", mult, armProxy.active ? 1 : 0);
        return;
    }

    void* p = FgPlayer();
    if (!p || !fgPlayerCls) {
        if (mult > 1.01f) Notify("Player component not found (enter a game first)", 2.2f);
        return;
    }
    if (armProxy.active && (armProxy.mode != 2 || armProxy.player != p)) RestoreArmProxy();
    if (!armProxy.active) {
        void* lgo = CreateEmptyGameObject("IIUni_ArmProxyL");
        void* rgo = CreateEmptyGameObject("IIUni_ArmProxyR");
        void* ltr = lgo ? GOTransform(lgo) : nullptr;
        void* rtr = rgo ? GOTransform(rgo) : nullptr;
        if (!lgo || !rgo || !ltr || !rtr) {
            if (lgo) Destroy(lgo);
            if (rgo) Destroy(rgo);
            Notify("Long Arms: proxy creation failed", 2.2f);
            return;
        }
        if (!IsReadableAddress(reinterpret_cast<char*>(p) + 0x48, sizeof(void*)) ||
            !IsReadableAddress(reinterpret_cast<char*>(p) + 0x40, sizeof(void*))) {
            Destroy(lgo);
            Destroy(rgo);
            Notify("Long Arms: player layout mismatch", 2.2f);
            return;
        }
        void* lOrig = *reinterpret_cast<void**>(reinterpret_cast<char*>(p) + 0x48);
        void* rOrig = *reinterpret_cast<void**>(reinterpret_cast<char*>(p) + 0x40);
        if (!lOrig || !rOrig || !IsAlive(lOrig) || !IsAlive(rOrig)) {
            Destroy(lgo);
            Destroy(rgo);
            Notify("Long Arms: hand transforms not ready", 2.2f);
            return;
        }
        armProxy = ArmProxyState{};
        armProxy.mode = 2;
        armProxy.player = p;
        armProxy.leftOrig = lOrig;
        armProxy.rightOrig = rOrig;
        armProxy.leftGo = lgo;
        armProxy.rightGo = rgo;
        armProxy.leftTr = ltr;
        armProxy.rightTr = rtr;
        armProxy.leftHandle = api.gchandle_new ? api.gchandle_new(lgo, true) : 0;
        armProxy.rightHandle = api.gchandle_new ? api.gchandle_new(rgo, true) : 0;
        armProxy.baseArmReach = GetInstFloat(p, fgPlayerCls, "armReach", 1.5f);
        armProxy.baseUnstick = GetInstFloat(p, fgPlayerCls, "unStickDistance", 0.5f);
        armProxy.baseValid = true;
        *reinterpret_cast<void**>(reinterpret_cast<char*>(p) + 0x48) = ltr;
        *reinterpret_cast<void**>(reinterpret_cast<char*>(p) + 0x40) = rtr;
        armProxy.active = true;
        Log("longarms(FG): proxies %p/%p (orig %p/%p) base armReach=%.2f unstick=%.2f",
            ltr, rtr, lOrig, rOrig, armProxy.baseArmReach, armProxy.baseUnstick);
    }
    SetInstFloat(p, fgPlayerCls, "armReach", armProxy.baseArmReach * mult);
    SetInstFloat(p, fgPlayerCls, "unStickDistance",
                 armProxy.baseUnstick * std::max(1.f, mult * 0.75f) * unstickSliderMult);
    ArmProxyTick(0.f);
    Log("longarms(FG): reach x%.2f active=%d", mult, armProxy.active ? 1 : 0);
}

void Menu::ArmProxyTick(float rd) {
    (void) rd;
    if (!armProxy.active || fgArmReachMult <= 1.001f) return;
    void* p = armProxy.player;
    if (!p || !IsAlive(p)) { RestoreArmProxy(); return; }
    void* head = nullptr;
    if (armProxy.mode == 1) {
        if (camT && IsAlive(camT)) head = camT;
        if (!head) {
            void* tag = GtTagger();
            if (tag && gtTaggerCls) head = GetInstObject(tag, gtTaggerCls, "headCollider");
            if (head && !CompTransform(head)) head = nullptr;
        }
        if (head && !CompTransform(head) && cTransform) head = nullptr;
    } else {
        void* hc = fgPlayerCls ? GetInstObject(p, fgPlayerCls, "headCollider") : nullptr;
        if (hc && IsAlive(hc)) head = CompTransform(hc);
        if ((!head || !IsAlive(head)) && camT && IsAlive(camT)) head = camT;
    }
    Vector3 h = head ? GetPosition(head) : PlayerPos() + Vector3(0, 1.5f, 0);
    Vector3 l = GetPosition(armProxy.leftOrig);
    Vector3 r = GetPosition(armProxy.rightOrig);
    Quaternion lq = GetRotation(armProxy.leftOrig);
    Quaternion rq = GetRotation(armProxy.rightOrig);
    float k = fgArmReachMult;
    if (armProxy.leftTr) {
        SetPosition(armProxy.leftTr, h + (l - h) * k);
        SetRotation(armProxy.leftTr, lq);
        SetLocalScale(armProxy.leftTr, Vector3(1, 1, 1));
    }
    if (armProxy.rightTr) {
        SetPosition(armProxy.rightTr, h + (r - h) * k);
        SetRotation(armProxy.rightTr, rq);
        SetLocalScale(armProxy.rightTr, Vector3(1, 1, 1));
    }
    if (armProxy.mode == 1 && armProxy.baseValid) {
        if (IsReadableAddress(reinterpret_cast<char*>(p) + 0x330, sizeof(float)))
            *reinterpret_cast<float*>(reinterpret_cast<char*>(p) + 0x330) = armProxy.baseMaxP * k;
        if (IsReadableAddress(reinterpret_cast<char*>(p) + 0x1c4, sizeof(float)))
            *reinterpret_cast<float*>(reinterpret_cast<char*>(p) + 0x1c4) = armProxy.baseMaxL * k;
        if (IsReadableAddress(reinterpret_cast<char*>(p) + 0x2e4, sizeof(float)))
            *reinterpret_cast<float*>(reinterpret_cast<char*>(p) + 0x2e4) = armProxy.baseMaxR * k;
    } else if (armProxy.mode == 2 && fgPlayerCls) {
        SetInstFloat(p, fgPlayerCls, "unStickDistance",
                     armProxy.baseUnstick * std::max(1.f, k * 0.75f) * unstickSliderMult);
    }
}

void Menu::RestoreArmProxy() {
    if (!armProxy.active) return;
    void* p = armProxy.player;
    if (p && IsAlive(p)) {
        if (armProxy.mode == 1) {
            if (IsReadableAddress(reinterpret_cast<char*>(p) + 0x188, sizeof(void*)))
                *reinterpret_cast<void**>(reinterpret_cast<char*>(p) + 0x188) = armProxy.leftOrig;
            if (IsReadableAddress(reinterpret_cast<char*>(p) + 0x2a8, sizeof(void*)))
                *reinterpret_cast<void**>(reinterpret_cast<char*>(p) + 0x2a8) = armProxy.rightOrig;
            if (IsReadableAddress(reinterpret_cast<char*>(p) + 0x330, sizeof(float)))
                *reinterpret_cast<float*>(reinterpret_cast<char*>(p) + 0x330) = armProxy.baseMaxP;
            if (IsReadableAddress(reinterpret_cast<char*>(p) + 0x1c4, sizeof(float)))
                *reinterpret_cast<float*>(reinterpret_cast<char*>(p) + 0x1c4) = armProxy.baseMaxL;
            if (IsReadableAddress(reinterpret_cast<char*>(p) + 0x2e4, sizeof(float)))
                *reinterpret_cast<float*>(reinterpret_cast<char*>(p) + 0x2e4) = armProxy.baseMaxR;
        } else if (armProxy.mode == 2) {
            if (IsReadableAddress(reinterpret_cast<char*>(p) + 0x48, sizeof(void*)))
                *reinterpret_cast<void**>(reinterpret_cast<char*>(p) + 0x48) = armProxy.leftOrig;
            if (IsReadableAddress(reinterpret_cast<char*>(p) + 0x40, sizeof(void*)))
                *reinterpret_cast<void**>(reinterpret_cast<char*>(p) + 0x40) = armProxy.rightOrig;
            if (fgPlayerCls) {
                SetInstFloat(p, fgPlayerCls, "armReach", armProxy.baseArmReach);
                SetInstFloat(p, fgPlayerCls, "unStickDistance", armProxy.baseUnstick);
            }
        }
    }
    if (armProxy.leftGo && IsAlive(armProxy.leftGo)) Destroy(armProxy.leftGo);
    if (armProxy.rightGo && IsAlive(armProxy.rightGo)) Destroy(armProxy.rightGo);
    if (armProxy.leftHandle) SafeGcHandleFree(armProxy.leftHandle);
    if (armProxy.rightHandle) SafeGcHandleFree(armProxy.rightHandle);
    Log("longarms: restored original hand transforms (mode %d)", armProxy.mode);
    armProxy = ArmProxyState{};
}

void Menu::DestroyUniversalArmOverlay() {
    if (uniArmLGo && IsAlive(uniArmLGo)) Destroy(uniArmLGo);
    if (uniArmRGo && IsAlive(uniArmRGo)) Destroy(uniArmRGo);
    if (uniArmLHandle) SafeGcHandleFree(uniArmLHandle);
    if (uniArmRHandle) SafeGcHandleFree(uniArmRHandle);
    uniArmLGo = uniArmRGo = nullptr;
    uniArmLMat = uniArmRMat = nullptr;
    uniArmLHandle = uniArmRHandle = 0;
    uniArmLHand = uniArmRHand = nullptr;
    nextUniArmHandScan = 0.f;
}

void Menu::ApplyUniversalArms(float mult) {
    if (mult < 1.f) mult = 1.f;
    if (mult > 4.f) mult = 4.f;
    uniArmMult = mult;
    if (isGt || isFg) {
        // GT / FG have native arm reach fields plus the existing ArmProxy system.
        DestroyUniversalArmOverlay();
        ApplyArmReach(mult);
        return;
    }
    if (mult <= 1.001f) {
        DestroyUniversalArmOverlay();
        return;
    }
    // Other games: neon visual stretch overlay built in UpdateUniversalArmOverlay.
    static float lastLog = -1.f;
    if (std::fabs(lastLog - mult) > 0.001f) {
        lastLog = mult;
        Log("uniarm: %.2fx visual overlay (non-GT/FG game)", mult);
    }
}

void Menu::UpdateUniversalArmOverlay(float rd) {
    (void) rd;
    if (uniArmMult <= 1.001f) {
        if (uniArmLGo || uniArmRGo) DestroyUniversalArmOverlay();
        return;
    }
    if (isGt || isFg) return;
    if (!cRenderer) return;
    if (!uniArmLGo || !IsAlive(uniArmLGo) || !uniArmRGo || !IsAlive(uniArmRGo)) {
        DestroyUniversalArmOverlay();
        void* lgo = CreatePrimitive(3);
        void* rgo = CreatePrimitive(3);
        if (!lgo || !rgo) {
            if (lgo) Destroy(lgo);
            if (rgo) Destroy(rgo);
            return;
        }
        void* lcol = GOGetComponent(lgo, cCollider);
        if (lcol) Destroy(lcol);
        void* rcol = GOGetComponent(rgo, cCollider);
        if (rcol) Destroy(rcol);
        if (Obj_set_name.valid()) {
            CallI<void>(Obj_set_name, lgo, NewStringRaw("IIUni_ArmVisL"));
            CallI<void>(Obj_set_name, rgo, NewStringRaw("IIUni_ArmVisR"));
        }
        void* lrend = GOGetComponent(lgo, cRenderer);
        void* rrend = GOGetComponent(rgo, cRenderer);
        void* lmat = CreateChamMaterial();
        if (!lmat) lmat = CreateLineMaterial();
        void* rmat = CreateChamMaterial();
        if (!rmat) rmat = CreateLineMaterial();
        if (lrend && lmat) CallI<void>(Rend_set_sharedMaterial, lrend, lmat);
        if (rrend && rmat) CallI<void>(Rend_set_sharedMaterial, rrend, rmat);
        SetActive(lgo, false);
        SetActive(rgo, false);
        uniArmLGo = lgo;
        uniArmRGo = rgo;
        uniArmLMat = lmat;
        uniArmRMat = rmat;
        if (api.gchandle_new) {
            uniArmLHandle = api.gchandle_new(lgo, true);
            uniArmRHandle = api.gchandle_new(rgo, true);
        }
        uniArmLHand = nullptr;
        uniArmRHand = nullptr;
        nextUniArmHandScan = 0.f;
    }
    if (realNow >= nextUniArmHandScan || (uniArmLHand && !IsAlive(uniArmLHand)) ||
        (uniArmRHand && !IsAlive(uniArmRHand))) {
        nextUniArmHandScan = realNow + 0.4f;
        uniArmLHand = FindHandTransform(false);
        uniArmRHand = FindHandTransform(true);
    }
    bool hasCam = camT && IsAlive(camT);
    Vector3 head = hasCam ? GetPosition(camT) : (PlayerPos() + Vector3(0.f, 1.5f, 0.f));
    Vector3 rr = hasCam ? GetRight(camT) : Vector3(1.f, 0.f, 0.f);
    Vector3 uu = hasCam ? GetUp(camT) : Vector3(0.f, 1.f, 0.f);
    Vector3 ff = hasCam ? GetForward(camT) : Vector3(0.f, 0.f, 1.f);
    float k = uniArmMult;

    auto updateSide = [&](bool right, void* go, void* mat, void* hand) {
        if (!go || !IsAlive(go)) return;
        void* tr = GOTransform(go);
        if (!tr) return;
        float side = right ? 1.f : -1.f;
        Vector3 est = head + rr * (side * 0.28f) - uu * 0.25f + ff * 0.35f;
        Vector3 hp = est;
        if (hand && IsAlive(hand)) {
            Vector3 h = GetPosition(hand);
            float d = Distance(h, head);
            if (d > 0.08f && d < 3.5f) hp = h;
        }
        Vector3 shoulder = head + rr * (side * 0.20f) - uu * 0.28f - ff * 0.06f;
        Vector3 endpoint = head + (hp - head) * k;
        Vector3 dir = endpoint - shoulder;
        float len = Length(dir);
        if (len < 0.08f || len > 40.f) {
            if (ActiveSelf(go)) SetActive(go, false);
            return;
        }
        Vector3 mid = shoulder + dir * 0.5f;
        float yaw = std::atan2(dir.x, dir.z) * 57.29578f;
        float pitch = -std::asin(std::max(-1.f, std::min(1.f, dir.y / len))) * 57.29578f;
        float thick = 0.075f + 0.018f * std::min(k, 4.f);
        SetPosition(tr, mid);
        SetRotation(tr, Euler(pitch, yaw, 0.f));
        SetLocalScale(tr, Vector3(thick, thick, len));
        if (mat && IsAlive(mat)) {
            float h = std::fmod(coolPlatTime * 0.07f + (right ? 0.55f : 0.05f), 1.f);
            Color c = HSVToRGB(h, 0.72f, 1.f);
            c.a = 1.f;
            SetMatColor(mat, c);
        }
        if (!ActiveSelf(go)) SetActive(go, true);
    };
    updateSide(false, uniArmLGo, uniArmLMat, uniArmLHand);
    updateSide(true, uniArmRGo, uniArmRMat, uniArmRHand);
}

void* Menu::FindHandTransform(bool right) {
    if (isDumb) {
        void* dp = DumbPlayer();
        if (dp && IsPlausibleObject(dp) && IsReadableAddress(reinterpret_cast<char*>(dp) + (right ? 0x40 : 0x48), sizeof(void*))) {
            void* tr = *reinterpret_cast<void**>(reinterpret_cast<char*>(dp) + (right ? 0x40 : 0x48));
            if (tr && IsAlive(tr)) return tr;
        }
    }
    if (isTdib) {
        void* tp = TdibPlayer();
        if (tp && tdibPlayerCls) {
            void* tr = GetInstObject(tp, tdibPlayerCls, right ? "rightHandTransform" : "leftHandTransform");
            if (tr && IsAlive(tr)) return tr;
        }
        void* mgr = TdibManager();
        if (mgr && tdibMgrCls) {
            void* tr = GetInstObject(mgr, tdibMgrCls, right ? "RightHand" : "LeftHand");
            if (tr && IsAlive(tr)) return tr;
        }
        void* rig = TdibLocalRig();
        if (rig && tdibRigCls) {
            void* tr = GetInstObject(rig, tdibRigCls, right ? "rightIKTarget" : "leftIKTarget");
            if (tr && IsAlive(tr)) return tr;
        }
    }
    if (isGt) {
        void* tag = GtTagger();
        if (tag && gtTaggerCls) {
            void* tr = GetInstObject(tag, gtTaggerCls, right ? "rightHandTransform" : "leftHandTransform");
            if (tr && IsAlive(tr)) return tr;
        }
    }
    if (isKord) {
        void* kp = KordPlayer();
        if (kp && kordPlayerCls) {
            void* tr = GetInstObject(kp, kordPlayerCls, right ? "rightHandTransform" : "leftHandTransform");
            if (tr && IsAlive(tr)) return tr;
        }
    }
    static void* pmCls = nullptr;
    static void* bubbF = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        pmCls = FindClass("", "PlayerManager");
        if (pmCls) bubbF = FindField(pmCls, "bubb");
    }
    void* inst = nullptr;
    if (pmCls) {
        if (bubbF) GetStaticFieldRaw(bubbF, &inst, sizeof(inst));
        if (!inst) {
            auto pms = FindObjectsOfType(pmCls);
            for (void* o : pms) if (o && IsAlive(o)) { inst = o; break; }
        }
    }
    if (inst) {
        const char* fieldsR[] = {"rightHandTransform", "rightHandTrigger"};
        const char* fieldsL[] = {"leftHandTransform", "leftHandTrigger"};
        const char** fields = right ? fieldsR : fieldsL;
        for (int i = 0; i < 2; i++) {
            void* tr = GetInstObject(inst, pmCls, fields[i]);
            if (tr && IsAlive(tr)) return tr;
        }
    }
    // Fallback: find a matching hand transform near the camera.
    if (!cTransform) return nullptr;
    Vector3 camPos = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
    void* best = nullptr;
    float bestD = 1.6f;
    for (void* t : FindObjectsOfType(cTransform)) {
        if (!t || !IsAlive(t)) continue;
        std::string nm = NameOf(CompGameObject(t));
        std::string low = nm;
        for (auto& ch : low) ch = (char) std::tolower((unsigned char) ch);
        if (right) {
            if (low.find("lefthand") != std::string::npos || low.find("left hand") != std::string::npos ||
                low.find("hand.l") != std::string::npos) continue;
            if (low.find("righthand") == std::string::npos && low.find("right hand") == std::string::npos &&
                low.find("hand.r") == std::string::npos && low.find("right") == std::string::npos) continue;
        } else {
            if (low.find("righthand") != std::string::npos || low.find("right hand") != std::string::npos ||
                low.find("hand.r") != std::string::npos) continue;
            if (low.find("lefthand") == std::string::npos && low.find("left hand") == std::string::npos &&
                low.find("hand.l") == std::string::npos && low.find("left") == std::string::npos) continue;
        }
        float d = Distance(GetPosition(t), camPos);
        if (d < bestD) { bestD = d; best = t; }
    }
    return best;
}

// Gorilla Tag: resolve the exact visual index-fingertip Transform of the free hand
// (offlineVRRig -> leftIndex/rightIndex VRMapIndex -> fingerBone3 -> f_index.03.*_end).
// Controller grip poses sit ~30 cm behind the visible gorilla hand, so handheld touch
// must hit-test at this live fingertip position to match what the player sees.
void* Menu::ResolveGtFingertip(bool right, void* rig) {
    if (!isGt || !rig || !IsPlausibleObject(rig) || !gtRigCls) return nullptr;
    void* map = GetInstObject(rig, gtRigCls, right ? "rightIndex" : "leftIndex");
    if (!map || !IsPlausibleObject(map)) return nullptr;
    void* mapCls = nullptr;
    memcpy(&mapCls, map, sizeof(mapCls));
    if (!mapCls || !IsReadableAddress(mapCls, 0x60)) return nullptr;
    void* bone3 = GetInstObject(map, mapCls, "fingerBone3");
    if (!bone3 || !IsPlausibleObject(bone3)) return nullptr;
    int n = ChildCount(bone3);
    void* child3 = nullptr;
    // Verified Gorilla Tag hierarchy: child[3] of fingerBone3 is f_index.03.<L|R>_end.
    // Prefer an explicit *_end child by name so a hierarchy change still lands on the tip.
    for (int i = 0; i < n && i < 10; i++) {
        void* c = GetChild(bone3, i);
        if (!c || !IsPlausibleObject(c)) continue;
        if (i == 3) child3 = c;
        std::string nm = NameOf(CompGameObject(c));
        if (nm.find("_end") != std::string::npos || nm.find("End") != std::string::npos) return c;
    }
    if (child3) return child3;
    return bone3;
}

void Menu::ScanAudio() {
    nextAudioScan = realNow + 2.5f;
    std::vector<AudioState> old = audioStates;
    audioStates.clear();
    auto list = FindAudioSources();
    for (void* as : list) {
        if (!as || !IsAlive(as)) continue;
        AudioState s;
        s.as = as;
        bool found = false;
        for (auto& o : old) {
            if (o.as == as) { s = o; found = true; break; }
        }
        if (!found) {
            if (AS_get_pitch.valid()) s.pitch = CallI<float>(AS_get_pitch, as);
            if (AS_get_mute.valid()) s.mute = CallI<bool>(AS_get_mute, as);
            if (AS_get_loop.valid()) s.loop = CallI<bool>(AS_get_loop, as);
            if (AS_get_spatialBlend.valid()) s.spatial = CallI<float>(AS_get_spatialBlend, as);
            if (AS_get_dopplerLevel.valid()) s.doppler = CallI<float>(AS_get_dopplerLevel, as);
            if (AS_get_volume.valid()) s.volume = CallI<float>(AS_get_volume, as);
            if (AS_get_priority.valid()) s.priority = CallI<int>(AS_get_priority, as);
        }
        audioStates.push_back(s);
    }
}

void Menu::ApplyAudio() {
    if (!cAudioSource) return;
    static const float kPitchMode[] = {1.f, 1.5f, 0.6f, 0.75f, 1.35f};
    float modeMul = kPitchMode[audioPitchMode >= 0 && audioPitchMode < 5 ? audioPitchMode : 0];
    float pitch = audioPitchVal * modeMul * audioPitchMul;
    float vol = audioVolVal < 0.f ? 0.f : (audioVolVal > 1.f ? 1.f : audioVolVal);
    bool basePitchOn = std::fabs(pitch - 1.f) > 0.006f;
    size_t idx = 0;
    for (auto& s : audioStates) {
        if (!s.as || !IsAlive(s.as)) continue;
        float p = pitch;
        if (audioRandomOn) {
            float h = std::fmod((float) ((idx * 37) % 23) * 0.093f + (float) (tickCount % 97) * 0.0007f, 1.f);
            p *= 0.78f + h * 0.44f;
        }
        if (audioWobbleOn)
            p *= 1.f + std::sin(realNow * audioWobbleRate * 6.2831853f + (float) idx * 0.73f) * audioWobbleDepth;
        if (p < 0.05f) p = 0.05f;
        if (p > 4.f) p = 4.f;
        bool pitchOn = basePitchOn || audioRandomOn || audioWobbleOn;
        if (AS_set_pitch.valid()) CallI<void>(AS_set_pitch, s.as, pitchOn ? p : s.pitch);
        if (AS_set_mute.valid()) CallI<void>(AS_set_mute, s.as, audioMuteAll ? true : s.mute);
        if (AS_set_loop.valid()) CallI<void>(AS_set_loop, s.as, audioLoopAll ? true : s.loop);
        float sp = s.spatial * audioSpatialScale;
        if (sp < 0.f) sp = 0.f;
        if (sp > 1.f) sp = 1.f;
        if (AS_set_spatialBlend.valid()) CallI<void>(AS_set_spatialBlend, s.as, audioSpatialOff ? 0.f : sp);
        float dp = s.doppler * audioDopplerScale;
        if (AS_set_dopplerLevel.valid()) CallI<void>(AS_set_dopplerLevel, s.as, audioDopplerOff ? 0.f : dp);
        float v = vol;
        if (audioTremoloOn)
            v *= 1.f - audioTremoloDepth * (0.5f + 0.5f * std::sin(realNow * audioTremoloRate * 6.2831853f + (float) idx * 0.5f));
        if (v < 0.f) v = 0.f;
        if (AS_set_volume.valid()) CallI<void>(AS_set_volume, s.as, s.volume * v);
        if (AS_set_priority.valid()) CallI<void>(AS_set_priority, s.as, audioPriority);
        if (audioPaused) {
            if (!s.pausedByUs) {
                if (AS_Pause.valid()) CallI<void>(AS_Pause, s.as);
                s.pausedByUs = true;
            }
        } else if (s.pausedByUs) {
            if (AS_UnPause.valid()) CallI<void>(AS_UnPause, s.as);
            s.pausedByUs = false;
        }
        idx++;
    }
}

void Menu::RestoreAudio() {
    for (auto& s : audioStates) {
        if (!s.as || !IsAlive(s.as)) continue;
        if (s.pausedByUs && AS_UnPause.valid()) CallI<void>(AS_UnPause, s.as);
        s.pausedByUs = false;
        if (AS_set_pitch.valid()) CallI<void>(AS_set_pitch, s.as, s.pitch);
        if (AS_set_mute.valid()) CallI<void>(AS_set_mute, s.as, s.mute);
        if (AS_set_loop.valid()) CallI<void>(AS_set_loop, s.as, s.loop);
        if (AS_set_spatialBlend.valid()) CallI<void>(AS_set_spatialBlend, s.as, s.spatial);
        if (AS_set_dopplerLevel.valid()) CallI<void>(AS_set_dopplerLevel, s.as, s.doppler);
        if (AS_set_volume.valid()) CallI<void>(AS_set_volume, s.as, s.volume);
        if (AS_set_priority.valid()) CallI<void>(AS_set_priority, s.as, s.priority);
    }
    audioStates.clear();
    nextAudioScan = 0.f;
}

void Menu::SetAltGravity(int mode, bool on) {
    if (on) {
        if (!altGravityOn) {
            baseAltGravity = PhysGetGravity();
            altGravityOn = true;
        }
        altGravityMode = mode;
    } else {
        bool was = altGravityOn;
        altGravityOn = false;
        if (was) PhysSetGravity(baseAltGravity);
    }
}

void Menu::GatherPlayerRenderers(std::vector<void*>& out) {
    out.clear();
    ScanFg();
    auto addRoot = [&](void* rootGo) {
        if (!rootGo || !IsAlive(rootGo)) return;
        for (void* r : GetComponentsInChildren(rootGo, cRenderer)) {
            if (!r || !IsAlive(r)) continue;
            bool dup = false;
            for (void* e : out) if (e == r) { dup = true; break; }
            if (!dup) out.push_back(r);
        }
    };
    if (playerGO && IsAlive(playerGO)) addRoot(playerGO);
    if (isGt) {
        if (void* gp = GtPlayer()) addRoot(CompGameObject(gp));
        if (void* gr = GtLocalRig()) addRoot(CompGameObject(gr));
        if (void* gt = GtTagger()) {
            if (gtTaggerCls) {
                void* orr = GetInstObject(gt, gtTaggerCls, "offlineVRRig");
                if (orr && IsAlive(orr)) addRoot(CompGameObject(orr));
            }
        }
        return;
    }
    void* fp = FgPlayer();
    if (fp && IsAlive(fp)) addRoot(CompGameObject(fp));
    void* fr = FgRig();
    if (fr && IsAlive(fr)) addRoot(CompGameObject(fr));
}

void Menu::TogglePlayerInvisible(bool on) {
    if (on) {
        if (playerInvisibleOn) return;
        playerInvisibleOn = true;
        playerHiddenRends.clear();
        if (!playerGO || !IsAlive(playerGO)) { Notify("No player detected", 2.f); return; }
        std::vector<void*> rends;
        GatherPlayerRenderers(rends);
        for (void* r : rends) {
            if (r && IsAlive(r) && RendGetEnabled(r)) {
                RendSetEnabled(r, false);
                playerHiddenRends.push_back(r);
            }
        }
        Notify("Player hidden (" + std::to_string(playerHiddenRends.size()) + " renderers)", 2.f);
    } else {
        playerInvisibleOn = false;
        for (void* r : playerHiddenRends) if (r && IsAlive(r)) RendSetEnabled(r, true);
        playerHiddenRends.clear();
    }
}

void Menu::ToggleNametags(bool on) {
    if (on) {
        if (nametagsHiddenOn) return;
        nametagsHiddenOn = true;
        hiddenNametags.clear();
        hiddenNametagRends.clear();
        if (isGt) {
            if (!gtRigCls) ScanGt();
            if (gtRigCls) {
                for (void* rig : FindObjectsOfType(gtRigCls)) {
                    if (!rig || !IsAlive(rig)) continue;
                    void* anchor = GetInstObject(rig, gtRigCls, "nameTagAnchor");
                    if (anchor && IsAlive(anchor) && ActiveSelf(anchor)) {
                        bool dup = false;
                        for (void* e : hiddenNametags) if (e == anchor) { dup = true; break; }
                        if (!dup) { SetActive(anchor, false); hiddenNametags.push_back(anchor); }
                    }
                    void* txt = GetInstObject(rig, gtRigCls, "playerText1");
                    if (txt && IsAlive(txt)) {
                        void* tgo = CompGameObject(txt);
                        if (tgo && IsAlive(tgo) && ActiveSelf(tgo)) {
                            bool dup = false;
                            for (void* e : hiddenNametags) if (e == tgo) { dup = true; break; }
                            if (!dup) { SetActive(tgo, false); hiddenNametags.push_back(tgo); }
                        }
                    }
                }
            }
            Notify("Nametags hidden (" + std::to_string(hiddenNametags.size()) + ")", 2.f);
            return;
        }
        auto tags = FindAllByName("", "Nametag");
        auto mgrs = FindAllByName("", "NameTagManagers");
        tags.insert(tags.end(), mgrs.begin(), mgrs.end());
        for (void* t : tags) {
            if (!t || !IsAlive(t)) continue;
            void* go = CompGameObject(t);
            if (go && IsAlive(go) && ActiveSelf(go)) {
                SetActive(go, false);
                hiddenNametags.push_back(go);
            }
        }
        Notify("Nametags hidden (" + std::to_string(hiddenNametags.size()) + ")", 2.f);
    } else {
        nametagsHiddenOn = false;
        for (void* go : hiddenNametags) if (go && IsAlive(go)) SetActive(go, true);
        hiddenNametags.clear();
    }
}

void Menu::ToggleOtherPlayers(bool on) {
    if (on) {
        if (othersHiddenOn) return;
        othersHiddenOn = true;
        hiddenOtherRends.clear();
        if (isGt) {
            if (!gtRigCls) ScanGt();
            void* local = GtLocalRig();
            void* gp = GtPlayer();
            void* gpGo = gp ? CompGameObject(gp) : nullptr;
            if (gtRigCls) {
                for (void* rig : FindObjectsOfType(gtRigCls)) {
                    if (!rig || !IsAlive(rig) || rig == local) continue;
                    if (GetInstBool(rig, gtRigCls, "isOfflineVRRig", false)) continue;
                    if (GetInstBool(rig, gtRigCls, "isMyPlayer", false)) continue;
                    void* go = CompGameObject(rig);
                    if (!go || !IsAlive(go) || go == gpGo) continue;
                    if (playerGO && IsPlayerObject(go)) continue;
                    for (void* r : GetComponentsInChildren(go, cRenderer)) {
                        if (r && IsAlive(r) && RendGetEnabled(r)) {
                            RendSetEnabled(r, false);
                            hiddenOtherRends.push_back(r);
                        }
                    }
                }
            }
            Notify("Other players hidden (" + std::to_string(hiddenOtherRends.size()) + " renderers)", 2.f);
            return;
        }
        ScanFg();
        auto rigs = FindAllByName("", "Rig");
        for (void* rig : rigs) {
            if (!rig || !IsAlive(rig)) continue;
            if (fgRigCls && GetInstBool(rig, fgRigCls, "isLocalRig", false)) continue;
            void* go = CompGameObject(rig);
            if (!go || !IsAlive(go) || (playerGO && IsPlayerObject(go))) continue;
            for (void* r : GetComponentsInChildren(go, cRenderer)) {
                if (r && IsAlive(r) && RendGetEnabled(r)) {
                    RendSetEnabled(r, false);
                    hiddenOtherRends.push_back(r);
                }
            }
        }
        Notify("Other players hidden (" + std::to_string(hiddenOtherRends.size()) + " renderers)", 2.f);
    } else {
        othersHiddenOn = false;
        for (void* r : hiddenOtherRends) if (r && IsAlive(r)) RendSetEnabled(r, true);
        hiddenOtherRends.clear();
    }
}

void Menu::TogglePartyLights(bool on) {
    if (on) {
        if (partyLightsOn) return;
        partyLightsOn = true;
        partyBase.clear();
        if (!cLight) return;
        auto lights = FindObjectsOfType(cLight);
        int n = 0;
        for (void* l : lights) {
            if (!l || !IsAlive(l)) continue;
            Color c = Light_get_color.valid() ? CallI<Color>(Light_get_color, l) : Color(1, 1, 1, 1);
            partyBase.push_back({l, c});
            if (++n >= 64) break;
        }
    } else {
        partyLightsOn = false;
        for (auto& b : partyBase)
            if (b.first && IsAlive(b.first) && Light_set_color.valid())
                CallI<void>(Light_set_color, b.first, b.second);
        partyBase.clear();
    }
}

void Menu::ToggleRainbowWorld(bool on) {
    if (on) {
        if (rainbowWorldOn) return;
        rainbowWorldOn = true;
        rainbowWorldBase.clear();
        if (!cRenderer) return;
        auto rends = FindObjectsOfType(cRenderer);
        int n = 0;
        for (void* r : rends) {
            if (!r || !IsAlive(r) || !RendGetEnabled(r)) continue;
            void* go = CompGameObject(r);
            if (!go || IsOurObject(go) || IsPlayerObject(go)) continue;
            void* mat = RendGetMaterial(r);
            if (!mat) continue;
            Color c = Mat_get_color.valid() ? CallI<Color>(Mat_get_color, mat) : Color(1, 1, 1, 1);
            rainbowWorldBase.push_back({r, c});
            if (++n >= 80) break;
        }
    } else {
        rainbowWorldOn = false;
        for (auto& b : rainbowWorldBase) {
            if (b.first && IsAlive(b.first)) {
                void* mat = RendGetMaterial(b.first);
                if (mat) SetMatColor(mat, b.second);
            }
        }
        rainbowWorldBase.clear();
    }
}

void Menu::ToggleRainbowPlayer(bool on) {
    if (on) {
        if (rainbowPlayerOn) return;
        rainbowPlayerOn = true;
        rainbowPlayerBase.clear();
        if (!playerGO || !IsAlive(playerGO)) return;
        std::vector<void*> rends;
        GatherPlayerRenderers(rends);
        for (void* r : rends) {
            if (!r || !IsAlive(r)) continue;
            void* mat = RendGetMaterial(r);
            if (!mat) continue;
            Color c = Mat_get_color.valid() ? CallI<Color>(Mat_get_color, mat) : Color(1, 1, 1, 1);
            rainbowPlayerBase.push_back({r, c});
        }
        Notify("Rainbow Player ON (" + std::to_string(rainbowPlayerBase.size()) + " renderers)", 1.5f);
    } else {
        rainbowPlayerOn = false;
        for (auto& b : rainbowPlayerBase) {
            if (b.first && IsAlive(b.first)) {
                void* mat = RendGetMaterial(b.first);
                if (mat) SetMatColor(mat, b.second);
            }
        }
        rainbowPlayerBase.clear();
    }
}

void Menu::ToggleScaleObjects(bool big, bool on) {
    if (on) {
        if (big ? giantObjectsOn : tinyObjectsOn) return;
        if (big && tinyObjectsOn) {
            if (auto* m = FindMod("tiny")) m->enabled = false;
            ToggleScaleObjects(false, false);
        } else if (!big && giantObjectsOn) {
            if (auto* m = FindMod("giant")) m->enabled = false;
            ToggleScaleObjects(true, false);
        }
        if (big) giantObjectsOn = true; else tinyObjectsOn = true;
        scaleBase.clear();
        if (!cRigidbody) return;
        auto rbs = FindObjectsOfType(cRigidbody);
        int n = 0;
        for (void* rb : rbs) {
            if (!rb || !IsAlive(rb)) continue;
            if (playerRb && rb == playerRb) continue;
            void* go = CompGameObject(rb);
            if (!go || IsOurObject(go) || IsPlayerObject(go)) continue;
            void* t = CompTransform(rb);
            if (!t) continue;
            Vector3 b = GetLocalScale(t);
            scaleBase.push_back({t, b});
            float m = big ? 1.5f : 0.6f;
            SetLocalScale(t, b * m);
            if (++n >= 120) break;
        }
        Notify(std::string(big ? "Giant objects: " : "Tiny objects: ") + std::to_string(scaleBase.size()), 2.5f);
    } else {
        if (big) giantObjectsOn = false; else tinyObjectsOn = false;
        for (auto& b : scaleBase)
            if (b.first && IsAlive(b.first)) SetLocalScale(b.first, b.second);
        scaleBase.clear();
    }
}

void Menu::ClearFunObjects() {
    for (void* go : funObjs) if (go && IsAlive(go)) Destroy(go);
    funObjs.clear();
    cubeRainOn = false;
    meteorRainOn = false;
    if (auto* m = FindMod("cubrain")) m->enabled = false;
    if (auto* m = FindMod("meteor")) m->enabled = false;
    uiDirtyText = true;
}

void Menu::SpawnFunBall(bool sphere, bool atAim, bool randomColor) {
    Ray r = input.hasRay ? input.ray : CamRay();
    RaycastHit hit{};
    bool hasHit = atAim && RaycastWorld(r, hit);
    Vector3 pos;
    if (hasHit) pos = hit.point + hit.normal * 0.45f;
    else if (atAim) pos = r.origin + r.direction * 3.f;
    else {
        float rx = (float) ((tickCount * 73) % 100) / 100.f - 0.5f;
        float rz = (float) ((tickCount * 37) % 100) / 100.f - 0.5f;
        pos = PlayerPos() + Vector3(rx * 4.f, 2.2f, rz * 4.f);
    }
    void* go = CreatePrimitive(sphere ? 0 : 3);
    if (!go) return;
    if (Obj_set_name.valid()) CallI<void>(Obj_set_name, go, NewStringRaw("IIUni_Fun"));
    void* t = GOTransform(go);
    float sc = sphere ? 0.28f : 0.36f;
    if (t) {
        SetPosition(t, pos);
        SetLocalScale(t, Vector3(sc, sc, sc));
    }
    void* rend = GOGetComponent(go, cRenderer);
    if (rend) {
        float h = randomColor ? (float) ((tickCount * 53 + (int) funObjs.size() * 17) % 360) / 360.f : 0.55f;
        AssignCachedOverlayMaterial(rend, 1 + ((int) funObjs.size() % 15), HSVToRGB(h, 0.9f, 1.f));
    }
    if (cRigidbody) {
        void* rb = AddComponent(go, cRigidbody);
        if (rb) {
            RBSetMass(rb, 1.f);
            RBSetDrag(rb, 0.05f);
        }
    }
    funObjs.push_back(go);
    while (funObjs.size() > 70) {
        void* old = funObjs.front();
        funObjs.erase(funObjs.begin());
        if (old && IsAlive(old)) Destroy(old);
    }
}

void Menu::Shockwave(bool inward) {
    if (!cRigidbody) return;
    Vector3 center = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
    auto rbs = FindObjectsOfType(cRigidbody);
    int n = 0;
    for (void* rb : rbs) {
        if (!rb || !IsAlive(rb)) continue;
        if (playerRb && rb == playerRb) continue;
        void* go = CompGameObject(rb);
        if (!go || IsOurObject(go) || IsPlayerObject(go)) continue;
        if (RBGetIsKinematic(rb)) continue;
        Vector3 p = RBGetPosition(rb);
        Vector3 d = p - center;
        float dist = Length(d);
        if (dist < 0.2f || dist > 16.f) continue;
        Vector3 dir = Normalized(d);
        if (inward) dir = dir * -1.f;
        RBSetIsKinematic(rb, false);
        RBWakeUp(rb);
        RBAddForce(rb, dir * (inward ? 14.f : 20.f) + Vector3(0, 3.f, 0), 1);
        if (++n >= 60) break;
    }
    Notify(std::string(inward ? "Black pulse: " : "Shockwave: ") + std::to_string(n) + " objects", 2.f);
    Haptic(0.6f, 0.09f);
}

void Menu::FunTick(float rd) {
    if (partyLightsOn) {
        for (size_t i = 0; i < partyBase.size(); i++) {
            void* l = partyBase[i].first;
            if (!l || !IsAlive(l) || !Light_set_color.valid()) continue;
            float h = std::fmod(realNow * 0.17f + (float) i * 0.13f, 1.f);
            CallI<void>(Light_set_color, l, HSVToRGB(h, 0.95f, 1.f));
        }
    }
    if (rainbowWorldOn) {
        for (size_t i = 0; i < rainbowWorldBase.size(); i++) {
            void* r = rainbowWorldBase[i].first;
            if (!r || !IsAlive(r)) continue;
            void* mat = RendGetMaterial(r);
            if (!mat) continue;
            float h = std::fmod(realNow * 0.13f + (float) i * 0.037f, 1.f);
            SetMatColor(mat, HSVToRGB(h, 0.9f, 1.f));
        }
    }
    if (rainbowPlayerOn) {
        for (size_t i = 0; i < rainbowPlayerBase.size(); i++) {
            void* r = rainbowPlayerBase[i].first;
            if (!r || !IsAlive(r)) continue;
            void* mat = RendGetMaterial(r);
            if (!mat) continue;
            float h = std::fmod(realNow * 0.35f + (float) i * 0.11f, 1.f);
            SetMatColor(mat, HSVToRGB(h, 0.9f, 1.f));
        }
    }
    if (spinWorldOn && realNow >= nextCombatPulse) {
        nextCombatPulse = realNow + 0.15f;
        if (cRigidbody) {
            int n = 0;
            for (void* rb : FindObjectsOfType(cRigidbody)) {
                if (!rb || !IsAlive(rb) || RBGetIsKinematic(rb)) continue;
                if (playerRb && rb == playerRb) continue;
                void* go = CompGameObject(rb);
                if (!go || IsOurObject(go) || IsPlayerObject(go)) continue;
                if (RB_set_angularVelocity.valid()) RBSetAngularVelocity(rb, Vector3(1.5f, 4.f, 0.8f));
                RBWakeUp(rb);
                if (++n >= 50) break;
            }
        }
    }
    if ((cubeRainOn || meteorRainOn) && realNow >= nextFunSpawn) {
        nextFunSpawn = realNow + (meteorRainOn ? 0.18f : 0.10f);
        Vector3 p = PlayerPos();
        float rx = (float) ((tickCount * 91) % 120) / 120.f - 0.5f;
        float rz = (float) ((tickCount * 47) % 120) / 120.f - 0.5f;
        Vector3 pos = p + Vector3(rx * 8.f, meteorRainOn ? 12.f + (tickCount % 4) : 6.f, rz * 8.f);
        void* go = CreatePrimitive(cubeRainOn && !meteorRainOn ? 3 : 0);
        if (go) {
            if (Obj_set_name.valid()) CallI<void>(Obj_set_name, go, NewStringRaw("IIUni_Rain"));
            void* t = GOTransform(go);
            float sc = (cubeRainOn && !meteorRainOn ? 0.35f : 0.3f) * (rainSize > 0.05f ? rainSize / 0.35f : 1.f);
            if (t) { SetPosition(t, pos); SetLocalScale(t, Vector3(sc, sc, sc)); }
            void* rend = GOGetComponent(go, cRenderer);
            if (rend) {
                float h = (float) ((tickCount * 29) % 360) / 360.f;
                AssignCachedOverlayMaterial(rend, 1 + ((int) (tickCount % 15)), HSVToRGB(h, 0.9f, 1.f));
            }
            if (cRigidbody) {
                void* rb = AddComponent(go, cRigidbody);
                if (rb) {
                    RBSetMass(rb, meteorRainOn ? 4.f : 1.f);
                    RBSetVelocity(rb, Vector3(0, meteorRainOn ? -14.f : -2.f, 0));
                }
            }
            funObjs.push_back(go);
            while (funObjs.size() > 70) {
                void* old = funObjs.front();
                funObjs.erase(funObjs.begin());
                if (old && IsAlive(old)) Destroy(old);
            }
        }
    }
    if (earthquakeOn && realNow >= nextFunSpawn) {
        nextFunSpawn = realNow + 0.16f;
        if (cRigidbody) {
            int n = 0;
            for (void* rb : FindObjectsOfType(cRigidbody)) {
                if (!rb || !IsAlive(rb) || RBGetIsKinematic(rb)) continue;
                if (playerRb && rb == playerRb) continue;
                void* go = CompGameObject(rb);
                if (!go || IsOurObject(go) || IsPlayerObject(go)) continue;
                float a = (float) ((tickCount * 53 + n * 37) % 360) * 0.0174533f;
                RBWakeUp(rb);
                RBAddForce(rb, Vector3(std::cos(a) * 8.f, 6.f, std::sin(a) * 8.f), 1);
                if (++n >= 40) break;
            }
        }
    }
}

void Menu::CombatTick(float rd) {
    if ((!blackHoleOn && !forceFieldOn) || realNow < nextCombatPulse) return;
    nextCombatPulse = realNow + 0.08f;
    if (!cRigidbody || !camT || !IsAlive(camT)) return;
    Vector3 camPos = GetPosition(camT);
    Vector3 center = camPos + GetForward(camT) * 4.f;
    int n = 0;
    for (void* rb : FindObjectsOfType(cRigidbody)) {
        if (!rb || !IsAlive(rb) || RBGetIsKinematic(rb)) continue;
        if (playerRb && rb == playerRb) continue;
        void* go = CompGameObject(rb);
        if (!go || IsOurObject(go) || IsPlayerObject(go)) continue;
        Vector3 p = RBGetPosition(rb);
        Vector3 d;
        float f;
        if (blackHoleOn) {
            d = center - p;
            float dist = Length(d);
            if (dist > 20.f) continue;
            Vector3 dir = dist > 0.01f ? d / dist : Vector3(0, 1, 0);
            f = (blackholePull > 0.1f ? blackholePull : 10.f) + std::min(dist, 12.f) * 2.5f;
            RBSetIsKinematic(rb, false);
            RBWakeUp(rb);
            RBAddForce(rb, dir * f, 1);
        } else {
            d = p - camPos;
            float dist = Length(d);
            float ffR = 7.f * ((auraRadius > 0.5f ? auraRadius : 4.f) / 4.f);
            if (dist < 0.4f || dist > ffR) continue;
            Vector3 dir = d / dist;
            f = (forcefieldPush > 0.1f ? forcefieldPush : 18.f) + (ffR - dist) * 5.f;
            RBWakeUp(rb);
            RBAddForce(rb, dir * f + Vector3(0, 2.f, 0), 1);
        }
        if (++n >= 45) break;
    }
}

void Menu::FlyTick(float d) {
    if (!playerT || !IsAlive(playerT)) return;
    float lx = 0.f, ly = 0.f, up = 0.f;
    if (input.xrActive) {
        lx = input.leftStick.x;
        ly = input.leftStick.y;
        up = input.rightStick.y;
        if (std::fabs(lx) < 0.15f) lx = 0.f;
        if (std::fabs(ly) < 0.15f) ly = 0.f;
        if (std::fabs(up) < 0.15f) up = 0.f;
    } else {
        auto key = [](int code) -> float {
            bool b = false;
            return (InputKey(code, Input_GetKey, b) && b) ? 1.f : 0.f;
        };
        lx = key(100) - key(97);   // D - A
        ly = key(119) - key(115);  // W - S
        up = key(32) - key(306);   // Space - LeftControl
    }
    float speed = flySpeed > 0.5f ? flySpeed : 10.f;
    Quaternion camRot = (camT && IsAlive(camT)) ? GetRotation(camT) : Identity();
    Vector3 lookFwd = Normalized(Rotate(camRot, Vector3(0, 0, 1)));
    if (Length(lookFwd) < 0.1f) lookFwd = Vector3(0, 0, 1);
    Vector3 fwd = Rotate(camRot, Vector3(0, 0, 1));
    fwd.y = 0.f;
    fwd = Normalized(fwd);
    if (Length(fwd) < 0.1f) fwd = Vector3(0, 0, 1);
    Vector3 right = Rotate(camRot, Vector3(1, 0, 0));
    right.y = 0.f;
    right = Normalized(right);
    if (Length(right) < 0.1f) right = Vector3(1, 0, 0);

    bool hasRb = playerRb && IsAlive(playerRb);
    if (hasRb && RBGetUseGravity(playerRb)) RBSetUseGravity(playerRb, false);

    bool boostHeld = input.xrActive ? input.rightTrigger : input.clickHeld;
    Vector3 delta{};
    if (flyMode == 3) {
        // 3D Look Flight: forward/back follows full camera pitch.
        Vector3 move = lookFwd * ly + right * lx + Vector3(0.f, up * flyVertSpeed, 0.f);
        delta = move * (speed * d);
    } else {
        float f = ly;
        float v = up * flyVertSpeed;
        if (flyMode == 4) {
            // Glide: gentle auto-forward when the left stick is released, slow sink unless climbing.
            if (std::fabs(ly) < 0.15f) f = 0.55f;
            if (std::fabs(up) < 0.15f) v = -0.14f * flyVertSpeed;
        }
        delta = (fwd * f + right * lx) * (speed * d) + Vector3(0.f, v * speed * d, 0.f);
        if (flyMode == 2 && boostHeld) {
            // Trigger Boost: hold trigger to rocket along the camera aim direction.
            delta += lookFwd * (speed * 1.35f * d);
        }
    }

    if (flyMode == 1 && hasRb && !RBGetIsKinematic(playerRb)) {
        // Smooth: drive Rigidbody velocity instead of snapping the transform (collides naturally).
        float inv = d > 0.0001f ? d : 0.0001f;
        Vector3 vel = delta / inv;
        RBWakeUp(playerRb);
        RBSetVelocity(playerRb, vel);
        return;
    }
    if (hasRb) RBSetVelocity(playerRb, Vector3(0, 0, 0));
    if (Length(delta) < 1e-6f) return;
    Vector3 pos = PlayerPos() + delta;
    if (hasRb) RBSetPosition(playerRb, pos);
    SetPosition(playerT, pos);
}

void Menu::SpeedTick(float d) {
    if (!playerT || !IsAlive(playerT) || !hasLastPos) return;
    float mult = speedMult * fgSprintMult * fgWalkMult * extraSpeedMult * extraSprintMult * extraWalkMult;
    if (isGt && gtSwimOn && gtInWater) mult *= 2.2f;
    if (mult > 20.f) mult = 20.f;
    if (mult <= 1.001f) return;
    Vector3 pos = PlayerPos();
    Vector3 delta = pos - lastPlayerPos;
    float len = Length(delta);
    if (len > 1e-5f && len < 2.0f) {
        Vector3 target = pos + delta * (mult - 1.f);
        if (playerRb && IsAlive(playerRb)) RBSetPosition(playerRb, target);
        SetPosition(playerT, target);
    }
}

void Menu::EnforceFreeze() {
    if (!playerT || !IsAlive(playerT)) return;
    SetPlayerPos(freezePos);
    ZeroPlayerVelocity();
}

void Menu::ToggleNoclip(bool on) {
    if (on) {
        if (noclipActive) return;
        noclipActive = true;
        noclipEngaged = false;
        noclipScanLogged = false;
        noclipNextScan = 0.f;
        noclipNextReapply = 0.f;
        Notify("Noclip ON - hold right trigger to pass through walls", 2.8f);
        Log("noclip: mod enabled (hold right trigger to engage)");
    } else {
        if (!noclipActive) return;
        noclipActive = false;
        bool wasEngaged = noclipEngaged;
        NoclipRestore();
        Notify(wasEngaged ? "Noclip OFF (colliders restored)" : "Noclip OFF", 1.5f);
        Log("noclip: mod disabled");
    }
}

void Menu::NoclipRestore() {
    if (!noclipCols.empty() || !noclipCCs.empty() || !noclipRbs.empty())
        Log("noclip: restoring %zu colliders, %zu cc, %zu rbs",
            noclipCols.size(), noclipCCs.size(), noclipRbs.size());
    auto entryAlive = [](const NoclipEntry& e) -> bool {
        if (!e.ptr) return false;
        return e.handle ? IsAlivePinned(e.ptr) : IsAlive(e.ptr);
    };
    for (auto& e : noclipCols) {
        if (entryAlive(e)) ColSetEnabled(e.ptr, e.prev);
        if (e.handle) SafeGcHandleFree(e.handle);
    }
    noclipCols.clear();
    for (auto& e : noclipCCs) {
        if (entryAlive(e)) {
            CCSetDetectCollisions(e.ptr, e.prev);
            CCSetOverlapRecovery(e.ptr, e.prev2);
        }
        if (e.handle) SafeGcHandleFree(e.handle);
    }
    noclipCCs.clear();
    for (auto& e : noclipRbs) {
        if (entryAlive(e)) RBSetDetectCollisions(e.ptr, e.prev);
        if (e.handle) SafeGcHandleFree(e.handle);
    }
    noclipRbs.clear();
    noclipEngaged = false;
    noclipNextScan = 0.f;
    noclipNextReapply = 0.f;
    noclipScanLogged = false;
    noclipRootCount = 0;
    noclipVisitedTransforms = 0;
}

// v5.1.2 Noclip rebuild: instead of FindObjectsOfType on Collider/CharacterController/
// Rigidbody every 0.25s plus O(roots * sceneColliders * hierarchyDepth) parent walks,
// walk only the bounded local-player / local-rig transform subtrees and query their
// components directly. Every collected wrapper is pinned with a GC handle while
// engaged, reapply runs at 10 Hz, and restore is a single pass over the small lists.
void Menu::NoclipScan() {
    noclipNextScan = realNow + 0.5f;
    auto alreadyTracked = [&](void* c) -> bool {
        for (auto& e : noclipCols) if (e.ptr == c) return true;
        for (auto& e : noclipCCs) if (e.ptr == c) return true;
        for (auto& e : noclipRbs) if (e.ptr == c) return true;
        return false;
    };
    auto addCol = [&](void* col) {
        if (!col || alreadyTracked(col) || !IsAlive(col)) return;
        NoclipEntry e;
        e.ptr = col;
        e.handle = api.gchandle_new ? api.gchandle_new(col, true) : 0;
        e.prev = ColGetEnabled(col);
        if (e.prev) ColSetEnabled(col, false);
        noclipCols.push_back(e);
    };
    auto addCc = [&](void* cc) {
        if (!cc || alreadyTracked(cc) || !IsAlive(cc)) return;
        NoclipEntry e;
        e.ptr = cc;
        e.handle = api.gchandle_new ? api.gchandle_new(cc, true) : 0;
        e.prev = CCGetDetectCollisions(cc);
        e.prev2 = CCGetOverlapRecovery(cc);
        CCSetDetectCollisions(cc, false);
        CCSetOverlapRecovery(cc, false);
        noclipCCs.push_back(e);
    };
    auto addRb = [&](void* rb) {
        if (!rb || alreadyTracked(rb) || !IsAlive(rb)) return;
        NoclipEntry e;
        e.ptr = rb;
        e.handle = api.gchandle_new ? api.gchandle_new(rb, true) : 0;
        e.prev = RBGetDetectCollisions(rb);
        if (e.prev) RBSetDetectCollisions(rb, false);
        noclipRbs.push_back(e);
    };
    // Classify a freshly discovered collider and add it once. Existing entries are pinned,
    // so the raw pointer compare in alreadyTracked is safe and skips repeated IsAlive calls.
    auto addAnyCollider = [&](void* col) {
        if (!col || alreadyTracked(col) || !IsAlive(col)) return;
        void* klass = nullptr;
        memcpy(&klass, col, sizeof(klass));
        bool isCc = cCharacterController && klass &&
                    (klass == cCharacterController ||
                     (api.class_is_assignable_from &&
                      api.class_is_assignable_from(cCharacterController, klass)));
        if (isCc) addCc(col);
        else addCol(col);
    };
    size_t colsBefore = noclipCols.size(), ccsBefore = noclipCCs.size(), rbsBefore = noclipRbs.size();

    std::vector<void*> roots;
    roots.reserve(24);
    auto addGo = [&](void* go) {
        if (!go || roots.size() >= 32) return;
        if (!IsPlausibleObject(go) || !IsAlive(go)) return;
        for (void* e : roots) if (e == go) return;
        roots.push_back(go);
    };
    auto addCompRoot = [&](void* comp) {
        if (!comp || !IsPlausibleObject(comp) || !IsAlive(comp)) return;
        addGo(CompGameObject(comp));
    };
    auto addTrRoot = [&](void* tr) {
        if (!tr || !IsPlausibleObject(tr) || !IsAlive(tr)) return;
        addGo(CompGameObject(tr));
    };
    auto addObjFieldRoot = [&](void* inst, void* cls, const char* field) {
        if (!inst || !cls || !IsPlausibleObject(inst) || !IsAlive(inst)) return;
        void* obj = GetInstObject(inst, cls, field);
        if (!obj || !IsPlausibleObject(obj) || !IsAlive(obj)) return;
        addGo(CompGameObject(obj));
    };
    auto addRawPtrRoot = [&](void* inst, int off) {
        if (!inst || off < 0 || !IsPlausibleObject(inst) || !IsAlive(inst)) return;
        if (!IsReadableAddress(reinterpret_cast<char*>(inst) + off, sizeof(void*))) return;
        void* obj = *reinterpret_cast<void**>(reinterpret_cast<char*>(inst) + off);
        if (!obj || !IsPlausibleObject(obj) || !IsAlive(obj)) return;
        addGo(CompGameObject(obj));
    };
    // Bounded parent fallback for games whose local player sits under a small wrapper.
    // Never climb into scene/world/manager nodes or wide containers (>16 children).
    auto addParentRoots = [&](void* tr, int maxUp) {
        void* cur = tr;
        for (int i = 0; cur && i < maxUp; i++) {
            if (!IsPlausibleObject(cur) || !IsAlive(cur)) break;
            void* parent = Tr_get_parent.valid() ? CallI<void*>(Tr_get_parent, cur) : nullptr;
            if (!parent || !IsPlausibleObject(parent) || !IsAlive(parent)) break;
            int pc = ChildCount(parent);
            if (pc > 16) break;
            void* pgo = CompGameObject(parent);
            if (!pgo || !IsPlausibleObject(pgo) || !IsAlive(pgo)) break;
            std::string low = NameOf(pgo);
            for (char& ch : low) if (ch >= 'A' && ch <= 'Z') ch = (char) (ch - 'A' + 'a');
            if (low.find("scene") != std::string::npos || low.find("world") != std::string::npos ||
                low.find("environment") != std::string::npos || low.find("level") != std::string::npos ||
                low.find("room") != std::string::npos || low.find("network") != std::string::npos ||
                low.find("manager") != std::string::npos)
                break;
            addGo(pgo);
            cur = parent;
        }
    };

    if (playerGO && IsAlive(playerGO)) addGo(playerGO);
    if (camT && IsAlive(camT)) addTrRoot(camT);
    if (isGt) {
        if (void* gp = GtPlayer()) {
            addCompRoot(gp);
            if (gtPlayerCls) addObjFieldRoot(gp, gtPlayerCls, "<playerRigidBody>k__BackingField");
        }
        if (void* gr = GtLocalRig()) addCompRoot(gr);
        if (void* gt = GtTagger()) {
            addCompRoot(gt);
            if (gtTaggerCls) addObjFieldRoot(gt, gtTaggerCls, "offlineVRRig");
        }
    } else if (isTdib) {
        if (void* tp = TdibPlayer()) {
            addCompRoot(tp);
            addObjFieldRoot(tp, tdibPlayerCls, "headCollider");
            addObjFieldRoot(tp, tdibPlayerCls, "bodyCollider");
            addObjFieldRoot(tp, tdibPlayerCls, "playerRigidBody");
            addTrRoot(GetInstObject(tp, tdibPlayerCls, "leftHandFollower"));
            addTrRoot(GetInstObject(tp, tdibPlayerCls, "rightHandFollower"));
            addTrRoot(GetInstObject(tp, tdibPlayerCls, "leftHandTransform"));
            addTrRoot(GetInstObject(tp, tdibPlayerCls, "rightHandTransform"));
        }
        if (void* rig = TdibLocalRig()) {
            addCompRoot(rig);
            addObjFieldRoot(rig, tdibRigCls, "head");
            addObjFieldRoot(rig, tdibRigCls, "leftInteractor");
            addObjFieldRoot(rig, tdibRigCls, "rightInteractor");
            addTrRoot(GetInstObject(rig, tdibRigCls, "leftIKTarget"));
            addTrRoot(GetInstObject(rig, tdibRigCls, "rightIKTarget"));
        }
        if (void* mgr = TdibManager()) {
            addObjFieldRoot(mgr, tdibMgrCls, "Head");
            addObjFieldRoot(mgr, tdibMgrCls, "LeftHand");
            addObjFieldRoot(mgr, tdibMgrCls, "RightHand");
            addObjFieldRoot(mgr, tdibMgrCls, "LocalPlayer");
        }
        if (void* ht = FindHandTransform(true)) addTrRoot(ht);
        if (void* ht = FindHandTransform(false)) addTrRoot(ht);
    } else if (isDumb) {
        if (void* dp = DumbPlayer()) {
            addCompRoot(dp);
            // Dumb Fun Sandbox Player raw layout: headCollider +0x20, bodyCollider +0x28,
            // leftHandFollower +0x30, rightHandFollower +0x38, rightHandTransform +0x40,
            // leftHandTransform +0x48, Rigidbody +0x78.
            addRawPtrRoot(dp, 0x20);
            addRawPtrRoot(dp, 0x28);
            addRawPtrRoot(dp, 0x30);
            addRawPtrRoot(dp, 0x38);
            addRawPtrRoot(dp, 0x40);
            addRawPtrRoot(dp, 0x48);
            addRawPtrRoot(dp, 0x78);
        }
        if (void* ht = FindHandTransform(true)) addTrRoot(ht);
        if (void* ht = FindHandTransform(false)) addTrRoot(ht);
    } else if (isKord) {
        if (void* kp = KordPlayer()) {
            addCompRoot(kp);
            addParentRoots(CompTransform(kp), 2);
            if (kordPlayerCls) {
                addObjFieldRoot(kp, kordPlayerCls, "headCollider");
                addObjFieldRoot(kp, kordPlayerCls, "bodyCollider");
                addObjFieldRoot(kp, kordPlayerCls, "leftHandFollower");
                addObjFieldRoot(kp, kordPlayerCls, "rightHandFollower");
                addObjFieldRoot(kp, kordPlayerCls, "leftHandTransform");
                addObjFieldRoot(kp, kordPlayerCls, "rightHandTransform");
            }
        }
        if (void* av = KordLocalAvatar()) {
            addCompRoot(av);
            addParentRoots(CompTransform(av), 2);
        }
        if (void* ht = FindHandTransform(true)) addTrRoot(ht);
        if (void* ht = FindHandTransform(false)) addTrRoot(ht);
    } else if (isAc) {
        if (void* ap = AcLocalPlayer()) {
            addCompRoot(ap);
            addParentRoots(CompTransform(ap), 2);
        }
        if (void* an = AcLocalNetPlayer()) {
            addCompRoot(an);
            addParentRoots(CompTransform(an), 2);
        }
        if (void* ht = FindHandTransform(true)) addTrRoot(ht);
        if (void* ht = FindHandTransform(false)) addTrRoot(ht);
    } else {
        // Generic / fallback: static local-player instance only (no scene-wide scan).
        static void* locoCls = nullptr;
        static bool locoTried = false;
        static const void* locoInstField = nullptr;
        static MethodRef locoGetInst;
        if (!locoTried) {
            locoTried = true;
            void* c = FindClass("GorillaLocomotion", "Player");
            if (c && (FindField(c, "headCollider") || FindField(c, "bodyCollider"))) {
                locoCls = c;
                locoInstField = FindField(c, "_instance");
                locoGetInst = FindMethod(c, "get_Instance", {}, false);
            }
        }
        if (locoCls) {
            void* p = nullptr;
            if (locoInstField) GetStaticFieldRaw(locoInstField, &p, sizeof(p));
            if ((!p || !IsAlive(p)) && locoGetInst.valid()) p = CallS<void*>(locoGetInst);
            if (p && IsAlive(p)) {
                addCompRoot(p);
                addObjFieldRoot(p, locoCls, "headCollider");
                addObjFieldRoot(p, locoCls, "bodyCollider");
                addObjFieldRoot(p, locoCls, "leftHandFollower");
                addObjFieldRoot(p, locoCls, "rightHandFollower");
                addObjFieldRoot(p, locoCls, "leftHandTransform");
                addObjFieldRoot(p, locoCls, "rightHandTransform");
            }
        }
        if (isFg) {
            if (void* fp = FgPlayer()) {
                addCompRoot(fp);
                // Fearing Gorilla Player raw layout: headCollider +0x20, bodyCollider +0x28,
                // leftHandFollower +0x30, rightHandFollower +0x38, rightHandTransform +0x40,
                // leftHandTransform +0x48, Rigidbody +0x178 (obfuscated field name).
                addRawPtrRoot(fp, 0x20);
                addRawPtrRoot(fp, 0x28);
                addRawPtrRoot(fp, 0x30);
                addRawPtrRoot(fp, 0x38);
                addRawPtrRoot(fp, 0x40);
                addRawPtrRoot(fp, 0x48);
                addRawPtrRoot(fp, 0x178);
            }
            if (void* fr = FgRig()) {
                addCompRoot(fr);
                // Rig raw layout: rightHand +0x28, leftHand +0x30, head +0x20, turnRoot +0x88.
                addRawPtrRoot(fr, 0x20);
                addRawPtrRoot(fr, 0x28);
                addRawPtrRoot(fr, 0x30);
                addRawPtrRoot(fr, 0x88);
            }
        }
        if (void* ht = FindHandTransform(true)) addTrRoot(ht);
        if (void* ht = FindHandTransform(false)) addTrRoot(ht);
    }
    noclipRootCount = (int) roots.size();

    // Bounded local-hierarchy BFS over active transforms: two component queries per
    // transform, no FindObjectsOfType, no per-component parent walks.
    // v5.1.2: skip inactive branches (their whole subtree cannot collide), collect
    // EVERY Collider on each transform (some player controllers carry two), and size
    // the caps to cover the full active local player + rig subtrees.
    const int kMaxTotal = 1500;
    const int kMaxPerRoot = 1200;
    std::vector<void*> visited;
    visited.reserve(1024);
    int visitedCount = 0;
    auto colTypeObj = cCollider ? TypeObj(cCollider) : nullptr;
    auto rbTypeObj = cRigidbody ? TypeObj(cRigidbody) : nullptr;
    for (void* rootGo : roots) {
        void* rootTr = GOTransform(rootGo);
        if (!rootTr || !IsAlive(rootTr)) continue;
        std::vector<void*> stack;
        stack.reserve(128);
        stack.push_back(rootTr);
        int perRoot = 0;
        while (!stack.empty() && perRoot < kMaxPerRoot && visitedCount < kMaxTotal) {
            void* cur = stack.back();
            stack.pop_back();
            if (!cur) continue;
            bool seen = false;
            for (void* v : visited) if (v == cur) { seen = true; break; }
            if (seen) continue;
            visited.push_back(cur);
            perRoot++;
            visitedCount++;
            bool active = true;
            if (Comp_get_gameObject.valid() && GO_get_activeSelf.valid()) {
                void* cgo = CallI<void*>(Comp_get_gameObject, cur);
                if (cgo) active = CallI<bool>(GO_get_activeSelf, cgo);
            }
            if (!active) continue; // children are inactive in hierarchy as well
            if (colTypeObj && Comp_GetComponent.valid()) {
                void* col = CallI<void*>(Comp_GetComponent, cur, colTypeObj);
                if (col) {
                    bool gotAll = false;
                    if (Comp_GetComponents.valid()) {
                        void* compsArr = CallI<void*>(Comp_GetComponents, cur, colTypeObj);
                        if (compsArr) {
                            uint32_t n = ArrayLength(compsArr);
                            void** data = ArrayData(compsArr);
                            if (data && n > 0) {
                                if (n > 16) n = 16;
                                void* found[16];
                                for (uint32_t k = 0; k < n; k++) found[k] = data[k];
                                for (uint32_t k = 0; k < n; k++) addAnyCollider(found[k]);
                                gotAll = true;
                            }
                        }
                    }
                    if (!gotAll) addAnyCollider(col);
                }
            }
            if (rbTypeObj && RB_set_detectCollisions.valid() && Comp_GetComponent.valid()) {
                void* rb = CallI<void*>(Comp_GetComponent, cur, rbTypeObj);
                if (rb) addRb(rb);
            }
            int cn = Tr_get_childCount.valid() ? CallI<int>(Tr_get_childCount, cur) : 0;
            if (cn > 64) cn = 64;
            if (Tr_GetChild.valid()) {
                for (int i = 0; i < cn && stack.size() < 1024; i++) {
                    void* ch = CallI<void*>(Tr_GetChild, cur, i);
                    if (ch && ch != cur) stack.push_back(ch);
                }
            }
        }
    }
    noclipVisitedTransforms = visitedCount;

    // Explicit local rigidbodies that may not be reachable from the walked roots.
    if (playerRb && IsAlive(playerRb)) addRb(playerRb);
    if (isGt) {
        void* gp = GtPlayer();
        if (gp && gtPlayerCls) {
            void* rb = GetInstObject(gp, gtPlayerCls, "<playerRigidBody>k__BackingField");
            if (rb && IsAlive(rb)) addRb(rb);
        }
    } else if (isFg) {
        void* fp = FgPlayer();
        if (fp && fgPlayerCls) {
            void* rb = GetInstObject(fp, fgPlayerCls, "bodyRigidbody");
            if (rb && IsAlive(rb)) addRb(rb);
        }
    }
    bool added = noclipCols.size() != colsBefore || noclipCCs.size() != ccsBefore ||
                 noclipRbs.size() != rbsBefore;
    if (!noclipScanLogged || added) {
        noclipScanLogged = true;
        Log("noclip: scan roots=%d visited=%d cols=%zu cc=%zu rbs=%zu",
            noclipRootCount, noclipVisitedTransforms, noclipCols.size(), noclipCCs.size(), noclipRbs.size());
    }
}

void Menu::NoclipTick() {
    if (!noclipActive) {
        if (noclipEngaged) NoclipRestore();
        return;
    }
    // Trigger-held Noclip (reference behavior): while the mod is on, the menu is
    // closed and right trigger is held, local body/head/hand colliders are disabled.
    // Releasing the trigger restores every collider immediately.
    bool held = input.xrActive ? input.rightTrigger : input.clickHeld;
    bool want = held && !open;
    if (!want) {
        if (noclipEngaged) {
            NoclipRestore();
            Log("noclip: released - colliders restored");
        }
        return;
    }
    if (!noclipEngaged) {
        noclipEngaged = true;
        noclipScanLogged = false;
        noclipNextScan = 0.f;
        noclipNextReapply = 0.f;
        Log("noclip: engaged (right trigger held)");
    }
    if (realNow >= noclipNextScan) NoclipScan();
    // Re-disable anything the game re-enabled. 10 Hz is plenty and keeps the
    // per-frame cost near zero; all entries are pinned so the liveness check is cheap.
    if (realNow >= noclipNextReapply) {
        noclipNextReapply = realNow + 0.1f;
        for (auto& e : noclipCols) {
            if (!e.ptr) continue;
            if (!(e.handle ? IsAlivePinned(e.ptr) : IsAlive(e.ptr))) continue;
            if (Col_get_enabled.valid() && Col_set_enabled.valid() && CallI<bool>(Col_get_enabled, e.ptr))
                CallI<void>(Col_set_enabled, e.ptr, false);
        }
        for (auto& e : noclipCCs) {
            if (!e.ptr) continue;
            if (!(e.handle ? IsAlivePinned(e.ptr) : IsAlive(e.ptr))) continue;
            if (CC_set_detectCollisions.valid()) CallI<void>(CC_set_detectCollisions, e.ptr, false);
            if (CC_set_enableOverlapRecovery.valid()) CallI<void>(CC_set_enableOverlapRecovery, e.ptr, false);
        }
        for (auto& e : noclipRbs) {
            if (!e.ptr) continue;
            if (!(e.handle ? IsAlivePinned(e.ptr) : IsAlive(e.ptr))) continue;
            if (RB_set_detectCollisions.valid() &&
                (!RB_get_detectCollisions.valid() || CallI<bool>(RB_get_detectCollisions, e.ptr)))
                CallI<void>(RB_set_detectCollisions, e.ptr, false);
        }
    }

    // Optional direct stick movement: guarantees you can travel through geometry even if
    // the game's own locomotion refuses to move without colliders.
    if (noclipFreeMove && !flyEnabled && playerT && IsAlive(playerT)) {
        float lx = 0.f, ly = 0.f, up = 0.f;
        if (input.xrActive) {
            lx = input.leftStick.x; ly = input.leftStick.y; up = input.rightStick.y;
            if (std::fabs(lx) < 0.15f) lx = 0.f;
            if (std::fabs(ly) < 0.15f) ly = 0.f;
            if (std::fabs(up) < 0.15f) up = 0.f;
        } else {
            auto key = [](int code) -> float {
                bool b = false;
                return (InputKey(code, Input_GetKey, b) && b) ? 1.f : 0.f;
            };
            lx = key(100) - key(97);
            ly = key(119) - key(115);
            up = key(32) - key(306);
        }
        if (std::fabs(lx) > 0.01f || std::fabs(ly) > 0.01f || std::fabs(up) > 0.01f) {
            Quaternion camRot = (camT && IsAlive(camT)) ? GetRotation(camT) : Identity();
            Vector3 fwd = Rotate(camRot, Vector3(0, 0, 1));
            fwd.y = 0.f; fwd = Normalized(fwd);
            if (Length(fwd) < 0.1f) fwd = Vector3(0, 0, 1);
            Vector3 right = Rotate(camRot, Vector3(1, 0, 0));
            right.y = 0.f; right = Normalized(right);
            if (Length(right) < 0.1f) right = Vector3(1, 0, 0);
            Vector3 delta = (right * lx + fwd * ly) * (noclipMoveSpeed * dt) + Vector3(0, up * noclipMoveSpeed * dt, 0);
            if (Length(delta) > 1e-6f) {
                Vector3 pos = PlayerPos() + delta;
                ZeroPlayerVelocity();
                SetPlayerPos(pos);
                hasLastPos = false;
            }
        }
    }
}

void Menu::ToggleFreezePlayer(bool on) {
    if (on) {
        if (!playerGO || !IsAlive(playerGO)) {
            Notify("No player detected - use Player > Bind", 2.5f);
            freezePlayerActive = false;
            return;
        }
        freezePlayerActive = true;
        freezePos = PlayerPos();
        freezeRb = (playerRb && IsAlive(playerRb)) ? playerRb : nullptr;
        if (freezeRb) {
            freezeWasKinematic = RBGetIsKinematic(freezeRb);
            freezeWasGravity = RBGetUseGravity(freezeRb);
            RBSetIsKinematic(freezeRb, true);
            RBSetUseGravity(freezeRb, false);
            RBSetVelocity(freezeRb, Vector3(0, 0, 0));
        }
        hasLastPos = false;
        Notify("Player frozen", 1.5f);
    } else {
        freezePlayerActive = false;
        if (freezeRb && IsAlive(freezeRb)) {
            RBSetIsKinematic(freezeRb, freezeWasKinematic);
            RBSetUseGravity(freezeRb, freezeWasGravity);
        }
        freezeRb = nullptr;
    }
}

void Menu::ToggleFreezePhysics(bool on) {
    if (on) {
        freezePhysicsList.clear();
        if (!cRigidbody) return;
        auto rbs = FindObjectsOfType(cRigidbody);
        for (void* rb : rbs) {
            if (!rb || !IsAlive(rb)) continue;
            if (playerRb && rb == playerRb) continue;
            if (IsPlayerObject(CompGameObject(rb))) continue;
            bool kin = RBGetIsKinematic(rb);
            if (kin) continue;
            freezePhysicsList.push_back({rb, kin});
            RBSetVelocity(rb, Vector3(0, 0, 0));
            if (RB_set_angularVelocity.valid()) RBSetAngularVelocity(rb, Vector3(0, 0, 0));
            RBSetIsKinematic(rb, true);
        }
        Notify("Frozen " + std::to_string(freezePhysicsList.size()) + " rigidbodies", 3.f);
    } else {
        for (auto& s : freezePhysicsList)
            if (s.rb && IsAlive(s.rb)) RBSetIsKinematic(s.rb, s.wasKinematic);
        freezePhysicsList.clear();
    }
}

void Menu::ToggleLights(bool on) {
    if (on) {
        disabledLights.clear();
        if (!cLight) return;
        auto lights = FindObjectsOfType(cLight);
        for (void* l : lights) {
            if (!l || !IsAlive(l)) continue;
            if (Beh_get_enabled.valid() && CallI<bool>(Beh_get_enabled, l)) {
                CallI<void>(Beh_set_enabled, l, false);
                disabledLights.push_back(l);
            }
        }
        Notify("Lights off (" + std::to_string(disabledLights.size()) + ")", 2.f);
    } else {
        for (void* l : disabledLights)
            if (l && IsAlive(l)) CallI<void>(Beh_set_enabled, l, true);
        disabledLights.clear();
    }
}

void Menu::SetTimeScaleIdx(int idx) {
    if (idx <= 0) {
        if (baseTimeSet) {
            SetTimeScale(baseTimeScale);
            baseTimeSet = false;
        }
        timeScaleIdx = 0;
    } else {
        if (!baseTimeSet) {
            baseTimeScale = GetTimeScale();
            baseTimeSet = true;
        }
        timeScaleIdx = idx;
        static const float kTime[] = {1.f, 0.5f, 0.25f, 0.1f, 0.f, 2.f, 3.f};
        if (idx < 7) SetTimeScale(kTime[idx]);
    }
}

void Menu::SetGravityIdx(int idx) {
    if (idx <= 0) {
        if (baseGravitySet) {
            PhysSetGravity(baseGravity);
            baseGravitySet = false;
        }
        gravityIdx = 0;
    } else {
        if (!baseGravitySet) {
            baseGravity = PhysGetGravity();
            baseGravitySet = true;
        }
        gravityIdx = idx;
        static const float kGrav[] = {1.f, 0.5f, 0.25f, 0.f, 2.f, 3.f, -1.f};
        if (idx < 7) PhysSetGravity(baseGravity * kGrav[idx]);
    }
}

void Menu::SetFpsCapIdx(int idx) {
    if (idx <= 0) {
        if (baseFpsSet) {
            AppSetTargetFrameRate(baseTargetFps);
            QSSetVSync(baseVSync);
            baseFpsSet = false;
        }
        fpsCapIdx = 0;
    } else {
        if (!baseFpsSet) {
            baseTargetFps = AppGetTargetFrameRate();
            baseVSync = QSGetVSync();
            baseFpsSet = true;
        }
        fpsCapIdx = idx;
        static const int kFps[] = {0, 30, 45, 60, 72, 90, 120, 144};
        if (idx < 8) {
            AppSetTargetFrameRate(kFps[idx]);
            QSSetVSync(0);
        }
    }
}

void Menu::SetFovIdx(int idx) {
    static const float kFov[] = {0.f, 60.f, 70.f, 80.f, 90.f, 100.f, 110.f, 120.f};
    if (idx <= 0) {
        if (baseFovSet && fovCam && IsAlive(fovCam) && Cam_set_fieldOfView.valid())
            CallI<float>(Cam_set_fieldOfView, fovCam, baseFov);
        baseFovSet = false;
        fovCam = nullptr;
        fovIdx = 0;
        return;
    }
    if (idx >= 8) return;
    void* c = CamGetMain();
    if (!c) { Notify("No main camera", 2.f); fovIdx = 0; return; }
    if (!baseFovSet || fovCam != c) {
        fovCam = c;
        baseFov = Cam_get_fieldOfView.valid() ? CallI<float>(Cam_get_fieldOfView, c) : 60.f;
        baseFovSet = true;
    }
    if (Cam_set_fieldOfView.valid()) CallI<float>(Cam_set_fieldOfView, c, kFov[idx]);
    fovIdx = idx;
}

void Menu::SetFarIdx(int idx) {
    static const float kFar[] = {0.f, 150.f, 300.f, 600.f, 1200.f, 3000.f};
    if (idx <= 0) {
        if (baseFarSet && farCam && IsAlive(farCam) && Cam_set_farClipPlane.valid())
            CallI<float>(Cam_set_farClipPlane, farCam, baseFar);
        baseFarSet = false;
        farCam = nullptr;
        farIdx = 0;
        return;
    }
    if (idx >= 6) return;
    void* c = CamGetMain();
    if (!c) { Notify("No main camera", 2.f); farIdx = 0; return; }
    if (!baseFarSet || farCam != c) {
        farCam = c;
        baseFar = Cam_get_farClipPlane.valid() ? CallI<float>(Cam_get_farClipPlane, c) : 1000.f;
        baseFarSet = true;
    }
    if (Cam_set_farClipPlane.valid()) CallI<float>(Cam_set_farClipPlane, c, kFar[idx]);
    farIdx = idx;
}

void Menu::SetMenuScaleIdx(int idx) {
    if (idx < 0 || idx >= 6) idx = 2;
    menuScaleIdx = idx;
    ApplyUiScale();
}

void Menu::SetMenuDistIdx(int idx) {
    if (idx < 0 || idx >= 5) idx = 2;
    menuDistIdx = idx;
    ApplyUiScale();
}

void Menu::SetUiAnchor(int mode) {
    if (mode < 0 || mode > 4) mode = 0;
    uiAnchorMode = mode;
    uiAnchorHand = nullptr;
    uiAnchorNextScan = 0.f;
    ResetHandTouch();
    if (auto* m = FindMod("uianchor")) m->cycleIndex = mode;
    if (auto* m = FindMod("handheldmenu")) m->enabled = (mode == 3 || mode == 4);
    ApplyUiScale();
    uiDirtyText = true;
}

void Menu::ApplyUiScale() {
    if (!uiRootTr || !IsAlive(uiRootTr)) return;
    float s = uiUseTM ? 1.f : BASE_SCALE * g_uiScaleTable[menuScaleIdx < 6 ? menuScaleIdx : 2] *
                            (uiScaleMul > 0.05f ? uiScaleMul : 1.f);
    if (uiStyleIdx == 7) s *= 0.86f; // Compact style
    // Handheld mode is held much closer than the world-locked panel, so shrink
    // it to a comfortable tablet size instead of filling the whole view.
    if (uiAnchorMode >= 3) s *= 0.50f;
    float dist = g_uiDistTable[menuDistIdx < 5 ? menuDistIdx : 2] * (uiDistMul > 0.05f ? uiDistMul : 1.f);
    uiBaseScale = s;
    SetLocalScale(uiRootTr, Vector3(s, s, s));
    uiRootScaleApplied = s; // v4.3.2: keep AnimateUI root-scale cache in sync
    if (uiAnchorMode != 0) {
        UpdateUiAnchor();
        lastUiScale = s;
        lastUiDist = dist;
        return;
    }
    // World-lock the panel in front of the camera so head-gaze aiming also works when
    // no controller pointer pose is available.
    if (camT && IsAlive(camT)) {
        SetPosition(uiRootTr, GetPosition(camT) + GetForward(camT) * dist);
        SetRotation(uiRootTr, GetRotation(camT));
    } else {
        SetLocalPosition(uiRootTr, Vector3(0, 0, dist));
        SetLocalRotation(uiRootTr, Identity());
    }
    lastUiScale = s;
    lastUiDist = dist;
}

void Menu::UpdateUiAnchor() {
    if (!uiRootTr || !IsAlive(uiRootTr)) return;
    if (uiAnchorMode < 1 || uiAnchorMode > 4) return;
    bool rightHand = (uiAnchorMode == 2 || uiAnchorMode == 4);
    bool handheld = (uiAnchorMode >= 3);
    if (!uiAnchorHand || !IsAlive(uiAnchorHand) || realNow >= uiAnchorNextScan) {
        uiAnchorNextScan = realNow + 0.4f;
        uiAnchorHand = FindHandTransform(rightHand);
    }
    bool camOk = camT && IsAlive(camT);
    float baseDist = g_uiDistTable[menuDistIdx < 5 ? menuDistIdx : 2];
    if (uiDistMul > 0.05f) baseDist *= uiDistMul;
    // v4.9.2: handheld panel distance from the eyes. The panel is a tablet floating
    // in front of the face, never a tray lying flat underneath it.
    float viewDist = baseDist * 0.34f;
    if (viewDist < 0.36f) viewDist = 0.36f;
    if (viewDist > 0.60f) viewDist = 0.60f;
    if (!uiAnchorHand || !IsAlive(uiAnchorHand)) {
        // Hand tracking not available yet: fall back to world-lock in front of the camera
        // so the menu never ends up stuck at a stale or far-away position.
        if (camOk) {
            float fallbackDist = handheld ? viewDist : baseDist;
            SetPosition(uiRootTr, GetPosition(camT) + GetForward(camT) * fallbackDist);
            SetRotation(uiRootTr, GetRotation(camT));
        }
        return;
    }
    Vector3 hp = GetPosition(uiAnchorHand);
    if (!camOk) {
        SetPosition(uiRootTr, hp + Vector3(0, 0.1f, 0));
        return;
    }
    Vector3 camPos = GetPosition(camT);
    Quaternion camRot = GetRotation(camT);
    Vector3 camUp = GetUp(camT);
    Vector3 camFwd = GetForward(camT);
    Vector3 camRight = GetRight(camT);
    Vector3 toCam = Normalized(camPos - hp);
    if (Length(toCam) < 0.1f) toCam = -camFwd;
    if (handheld) {
        // v4.9.2: the held panel stays screen-parallel (same rotation as the head) and
        // is clamped into a comfortable, reachable box in front of the eyes while still
        // following the holding hand inside that box. The previous radial
        // LookRotation(pos - camPos, camUp) collapsed into a rolled, edge-on tray under
        // the chin whenever the holding hand sat below the eyes, so the menu opened
        // with its sound but was invisible. Clamping also pulls the panel back into
        // view when the holding hand drops to the side.
        Vector3 raw = hp + toCam * (baseDist * 0.075f) + camUp * 0.095f;
        Vector3 rel = raw - camPos;
        float lx = Dot(rel, camRight);
        float ly = Dot(rel, camUp);
        float lz = Dot(rel, camFwd);
        float minZ = viewDist - 0.06f, maxZ = viewDist + 0.12f;
        float minY = -0.12f, maxY = 0.10f;
        float minX = -0.20f, maxX = 0.20f;
        if (lz < minZ) lz = minZ; else if (lz > maxZ) lz = maxZ;
        if (ly < minY) ly = minY; else if (ly > maxY) ly = maxY;
        if (lx < minX) lx = minX; else if (lx > maxX) lx = maxX;
        if (lz < 0.30f) lz = 0.30f;

        // v4.9.3: is the free hand near/pressing the panel? (Uses last frame's
        // hand point sample; HandTouchLocal runs right after this in Tick.) While it is,
        // the panel pose is frozen in world space so holding-hand tremble cannot slide
        // controls out from under the free hand mid-tap.
        bool fingerNear = false;
        if (uiTouchPointValid && uiRootTr && IsAlive(uiRootTr)) {
            float scNow = uiRootScaleApplied > 1e-7f ? uiRootScaleApplied
                          : (uiBaseScale > 1e-7f ? uiBaseScale : BASE_SCALE);
            Vector3 tpLocal = InverseTransformPoint(uiRootTr, uiTouchPoint);
            float tz = tpLocal.z * scNow;
            fingerNear = std::fabs(tpLocal.x) <= PANEL_W * 0.5f + 140.f &&
                         std::fabs(tpLocal.y) <= PANEL_H * 0.5f + 170.f &&
                         tz < 0.12f && tz > -0.34f;
        }
        if (hhLocked) {
            // Stay locked while the free hand is near and the holding hand has not been
            // moved deliberately (> 14 cm) to reposition the panel.
            if (fingerNear && realNow >= hhRelockAt && Distance(hp, hhLockHandPos) <= 0.14f) {
                SetPosition(uiRootTr, hhLockPos);
                SetRotation(uiRootTr, hhLockRot);
                hhSmoothValid = false;
                return;
            }
            hhLocked = false;
            if (fingerNear) hhRelockAt = realNow + 0.35f; // let the moved panel settle before re-locking
            hhSmoothValid = false;                        // snap the follow filter to the new target
        }

        // Low-pass the camera-local target so arm tremble does not jitter the panel.
        // Smoothing happens in camera-local space, so head turns still track instantly.
        if (!hhSmoothValid) {
            hhSmoothLocal = Vector3(lx, ly, lz);
            hhSmoothValid = true;
        } else {
            float fdt = realDt;
            if (fdt < 0.f) fdt = 0.016f;
            if (fdt > 0.05f) fdt = 0.05f;
            float k = 1.f - std::exp(-fdt * 16.f);
            hhSmoothLocal.x += (lx - hhSmoothLocal.x) * k;
            hhSmoothLocal.y += (ly - hhSmoothLocal.y) * k;
            hhSmoothLocal.z += (lz - hhSmoothLocal.z) * k;
        }
        Vector3 pos = camPos + camRight * hhSmoothLocal.x + camUp * hhSmoothLocal.y + camFwd * hhSmoothLocal.z;
        SetPosition(uiRootTr, pos);
        SetRotation(uiRootTr, camRot);
        if (fingerNear && realNow >= hhRelockAt) {
            // Lock the exact pose we just placed the panel at; it stays frozen until the
            // free hand leaves or the holding hand is moved deliberately.
            hhLocked = true;
            hhLockPos = pos;
            hhLockRot = camRot;
            hhLockHandPos = hp;
        }
        return;
    }
    // Hand-anchored modes 1/2: keep the panel between the hand and the face, but guard
    // LookRotation against the degenerate straight-down hand pose.
    Vector3 pos = hp + toCam * (baseDist * 0.55f) + camUp * 0.06f;
    SetPosition(uiRootTr, pos);
    Vector3 look = pos - camPos;
    float lookLen = Length(look);
    if (lookLen < 1e-4f) SetRotation(uiRootTr, camRot);
    else {
        look = look / lookLen;
        if (std::fabs(Dot(look, camUp)) > 0.92f) SetRotation(uiRootTr, camRot);
        else SetRotation(uiRootTr, LookRotation(look, camUp));
    }
}

// ===========================================================================
// v3.0: extra actions / auras / fun
// ===========================================================================
void Menu::SpawnFireworks() {
    if (!cRigidbody) { Notify("Rigidbody class unavailable", 2.f); return; }
    Ray r = input.hasRay ? input.ray : CamRay();
    RaycastHit hit{};
    Vector3 base;
    if (RaycastWorld(r, hit)) base = hit.point + Vector3(0, 0.4f, 0);
    else base = r.origin + r.direction * 5.f;
    int count = (int) (fireworkCount > 0.5f ? fireworkCount : 20.f);
    if (count < 1) count = 1;
    if (count > 60) count = 60;
    float fs = funSpawnScale > 0.05f ? funSpawnScale : 1.f;
    int made = 0;
    for (int i = 0; i < count; i++) {
        void* go = CreatePrimitive(0);
        if (!go) break;
        if (Obj_set_name.valid()) CallI<void>(Obj_set_name, go, NewStringRaw("IIUni_Firework"));
        void* t = GOTransform(go);
        float sc = (0.14f + (float) (i % 3) * 0.03f) * fs;
        if (t) { SetPosition(t, base + Vector3(0, 0.1f, 0)); SetLocalScale(t, Vector3(sc, sc, sc)); }
        void* rend = GOGetComponent(go, cRenderer);
        if (rend) {
            float h = std::fmod(0.06f * (float) i + (float) tickCount * 0.013f, 1.f);
            AssignCachedOverlayMaterial(rend, 1 + (i % 15), HSVToRGB(h, 0.95f, 1.f));
        }
        void* rb = AddComponent(go, cRigidbody);
        if (rb) {
            RBSetMass(rb, 0.4f);
            RBSetDrag(rb, 0.05f);
            float a = (float) i * 0.6283f;
            float sp = 3.5f + (float) (i % 4) * 1.4f;
            RBSetVelocity(rb, Vector3(std::cos(a) * sp, 5.5f + (float) (i % 5) * 1.4f, std::sin(a) * sp));
        }
        funObjs.push_back(go);
        made++;
    }
    while (funObjs.size() > 70) {
        void* old = funObjs.front();
        funObjs.erase(funObjs.begin());
        if (old && IsAlive(old)) Destroy(old);
    }
    Notify("Fireworks! " + std::to_string(made) + " sparks", 1.8f);
    Haptic(0.6f, 0.08f);
}

void Menu::SpawnWallAtAim() {
    Ray r = input.hasRay ? input.ray : CamRay();
    RaycastHit hit{};
    bool hasHit = RaycastWorld(r, hit);
    Vector3 base = hasHit ? hit.point : r.origin + r.direction * 4.5f;
    Vector3 rt = (camT && IsAlive(camT)) ? GetRight(camT) : Vector3(1, 0, 0);
    rt.y = 0.f;
    if (Length(rt) < 0.1f) rt = Vector3(1, 0, 0);
    rt = Normalized(rt);
    Vector3 fwd = r.direction;
    fwd.y = 0.f;
    if (Length(fwd) < 0.1f) fwd = Vector3(0, 0, 1);
    fwd = Normalized(fwd);
    float ws = wallSize > 0.05f ? wallSize : 1.f;
    int made = 0;
    for (int row = 0; row < 3; row++) {
        for (int col = 0; col < 4; col++) {
            void* go = CreatePrimitive(3);
            if (!go) break;
            if (Obj_set_name.valid()) CallI<void>(Obj_set_name, go, NewStringRaw("IIUni_Wall"));
            void* t = GOTransform(go);
            if (t) {
                Vector3 p = base - fwd * (0.35f * ws) + rt * ((float) col - 1.5f) * (0.82f * ws) +
                            Vector3(0, 0.3f * ws + (float) row * 0.82f * ws, 0);
                SetPosition(t, p);
                SetLocalScale(t, Vector3(0.78f * ws, 0.78f * ws, 0.78f * ws));
            }
            void* rend = GOGetComponent(go, cRenderer);
            if (rend) {
                float h = std::fmod(0.55f + 0.08f * (float) col + 0.05f * (float) row, 1.f);
                AssignCachedOverlayMaterial(rend, 1 + ((row * 4 + col) % 15), HSVToRGB(h, 0.75f, 0.95f));
            }
            funObjs.push_back(go);
            made++;
        }
    }
    while (funObjs.size() > 70) {
        void* old = funObjs.front();
        funObjs.erase(funObjs.begin());
        if (old && IsAlive(old)) Destroy(old);
    }
    Notify("Wall spawned (" + std::to_string(made) + " blocks)", 1.8f);
    Haptic(0.4f, 0.05f);
}

void Menu::SpawnPlatformAtFeet() {
    SpawnCoolPlatformAtFeet();
}

void Menu::LaunchNearby() {
    if (!cRigidbody) { Notify("Rigidbody class unavailable", 2.f); return; }
    Vector3 center = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
    float R = (auraRadius > 0.5f ? auraRadius : 4.f) * 2.2f;
    float sf = shoveForce > 0.1f ? shoveForce : 20.f;
    float fm = sf / 20.f;
    int n = 0;
    for (void* rb : FindObjectsOfType(cRigidbody)) {
        if (!rb || !IsAlive(rb)) continue;
        if (playerRb && rb == playerRb) continue;
        void* go = CompGameObject(rb);
        if (!go || IsOurObject(go) || IsPlayerObject(go)) continue;
        Vector3 p = RBGetPosition(rb);
        Vector3 d = p - center;
        float dist = Length(d);
        if (dist < 0.3f || dist > R) continue;
        Vector3 dir = dist > 0.02f ? d / dist : Vector3(0, 1, 0);
        RBSetIsKinematic(rb, false);
        RBWakeUp(rb);
        RBAddForce(rb, Vector3(dir.x * 9.f * fm, 26.f * fm, dir.z * 9.f * fm), 1);
        if (++n >= 60) break;
    }
    Notify("Launched " + std::to_string(n) + " nearby objects", 1.8f);
    Haptic(0.55f, 0.07f);
}

void Menu::FreezeNearby() {
    if (!cRigidbody) { Notify("Rigidbody class unavailable", 2.f); return; }
    Vector3 center = PlayerPos();
    float R = (auraRadius > 0.5f ? auraRadius : 4.f) * 1.75f;
    int n = 0;
    for (void* rb : FindObjectsOfType(cRigidbody)) {
        if (!rb || !IsAlive(rb)) continue;
        if (playerRb && rb == playerRb) continue;
        void* go = CompGameObject(rb);
        if (!go || IsOurObject(go) || IsPlayerObject(go)) continue;
        Vector3 p = RBGetPosition(rb);
        float dist = Distance(p, center);
        if (dist < 0.3f || dist > R) continue;
        if (RBGetIsKinematic(rb)) continue;
        bool already = false;
        for (auto& s : gunFrozenList) if (s.rb == rb) { already = true; break; }
        if (already) continue;
        bool kin = RBGetIsKinematic(rb);
        RBSetVelocity(rb, Vector3(0, 0, 0));
        if (RB_set_angularVelocity.valid()) RBSetAngularVelocity(rb, Vector3(0, 0, 0));
        RBSetIsKinematic(rb, true);
        gunFrozenList.push_back({rb, kin});
        if (++n >= 50) break;
    }
    Notify("Froze " + std::to_string(n) + " nearby objects", 1.8f);
    Haptic(0.4f, 0.05f);
}

void Menu::AuraPush() {
    static float nextAt = 0.f;
    if (realNow < nextAt) return;
    nextAt = realNow + 0.12f;
    if (!cRigidbody) return;
    Vector3 center = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
    float R = (auraRadius > 0.5f ? auraRadius : 4.f) * 1.75f;
    float af = auraForce > 0.1f ? auraForce : 14.f;
    int n = 0;
    for (void* rb : FindObjectsOfType(cRigidbody)) {
        if (!rb || !IsAlive(rb) || RBGetIsKinematic(rb)) continue;
        if (playerRb && rb == playerRb) continue;
        void* go = CompGameObject(rb);
        if (!go || IsOurObject(go) || IsPlayerObject(go)) continue;
        Vector3 d = RBGetPosition(rb) - center;
        float dist = Length(d);
        if (dist < 0.4f || dist > R) continue;
        Vector3 dir = d / dist;
        RBWakeUp(rb);
        RBAddForce(rb, dir * (af * 1.6f + (R - dist) * 3.f) + Vector3(0, 3.5f, 0), 1);
        if (++n >= 40) break;
    }
}

void Menu::AuraPull() {
    static float nextAt = 0.f;
    if (realNow < nextAt) return;
    nextAt = realNow + 0.12f;
    if (!cRigidbody) return;
    Vector3 center = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
    Vector3 fwd = (camT && IsAlive(camT)) ? GetForward(camT) : Vector3(0, 0, 1);
    Vector3 focus = center + fwd * ((auraRadius > 0.5f ? auraRadius : 4.f) * 0.75f);
    float R = (auraRadius > 0.5f ? auraRadius : 4.f) * 2.2f;
    float af = auraForce > 0.1f ? auraForce : 14.f;
    int n = 0;
    for (void* rb : FindObjectsOfType(cRigidbody)) {
        if (!rb || !IsAlive(rb) || RBGetIsKinematic(rb)) continue;
        if (playerRb && rb == playerRb) continue;
        void* go = CompGameObject(rb);
        if (!go || IsOurObject(go) || IsPlayerObject(go)) continue;
        Vector3 p = RBGetPosition(rb);
        Vector3 d = focus - p;
        float dist = Length(d);
        if (dist < 0.3f || dist > R) continue;
        Vector3 dir = d / dist;
        RBWakeUp(rb);
        RBAddForce(rb, dir * (af * 1.3f + (R - dist) * 2.f) + Vector3(0, 2.f, 0), 1);
        if (++n >= 40) break;
    }
}

void Menu::SlowNearby() {
    static float nextAt = 0.f;
    if (realNow < nextAt) return;
    nextAt = realNow + 0.10f;
    if (!cRigidbody) return;
    Vector3 center = PlayerPos();
    for (void* rb : FindObjectsOfType(cRigidbody)) {
        if (!rb || !IsAlive(rb) || RBGetIsKinematic(rb)) continue;
        if (playerRb && rb == playerRb) continue;
        void* go = CompGameObject(rb);
        if (!go || IsOurObject(go) || IsPlayerObject(go)) continue;
        if (Distance(RBGetPosition(rb), center) > (auraRadius > 0.5f ? auraRadius : 4.f) * 1.9f) continue;
        Vector3 v = RBGetVelocity(rb);
        RBSetVelocity(rb, v * 0.78f);
        if (RB_get_angularVelocity.valid() && RB_set_angularVelocity.valid())
            RBSetAngularVelocity(rb, RBGetAngularVelocity(rb) * 0.75f);
    }
}

void Menu::TornadoTick() {
    static float nextAt = 0.f;
    if (realNow < nextAt) return;
    nextAt = realNow + 0.07f;
    if (!cRigidbody) return;
    Vector3 center = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
    int n = 0;
    for (void* rb : FindObjectsOfType(cRigidbody)) {
        if (!rb || !IsAlive(rb) || RBGetIsKinematic(rb)) continue;
        if (playerRb && rb == playerRb) continue;
        void* go = CompGameObject(rb);
        if (!go || IsOurObject(go) || IsPlayerObject(go)) continue;
        Vector3 p = RBGetPosition(rb);
        Vector3 rel = p - center;
        rel.y = 0.f;
        float dist = Length(rel);
        float R = (auraRadius > 0.5f ? auraRadius : 4.f) * 2.2f;
        if (dist < 0.6f || dist > R) continue;
        Vector3 tangent(-rel.z / dist, 0.f, rel.x / dist);
        Vector3 inward = (center - p);
        inward.y = 0.f;
        RBSetIsKinematic(rb, false);
        RBWakeUp(rb);
        float tf = (shoveForce > 0.1f ? shoveForce : 20.f) * 1.3f;
        RBAddForce(rb, tangent * tf + inward * 7.f + Vector3(0, 10.f, 0), 1);
        if (++n >= 40) break;
    }
}

// ===========================================================================
// v3.0: Fearing Gorilla monster control
// ===========================================================================
static void* FgMonsterFieldGo(void* inst, void* cls, const char* field) {
    if (!inst || !cls) return nullptr;
    void* f = FindField(cls, field);
    if (!f) return nullptr;
    void* go = nullptr;
    if (!GetInstanceFieldRaw(inst, f, &go, sizeof(go))) return nullptr;
    return (go && IsAlive(go)) ? go : nullptr;
}

static void* FgStalkerGoExact(const char* exact) {
    void* cls = FindClass("", "StalkerManager");
    if (!cls) return nullptr;
    auto arr = FindObjectsOfType(cls);
    for (void* m : arr) {
        void* go = FgMonsterFieldGo(m, cls, "stalkerMonster");
        if (!go) continue;
        if (NameOf(go) == exact) return go;
    }
    return nullptr;
}

static void* FgFirstComponentGo(const char* className) {
    void* cls = FindClass("", className);
    if (!cls) return nullptr;
    auto arr = FindObjectsOfType(cls);
    for (void* comp : arr) {
        if (!comp || !IsAlive(comp)) continue;
        void* go = CompGameObject(comp);
        if (go && IsAlive(go)) return go;
    }
    return nullptr;
}

static void* ResolveFgMonsterGo(int sel, std::string* outName) {
    void* go = nullptr;
    const char* label = "Monster";
    switch (sel) {
        case 0: go = FgStalkerGoExact("Stalker"); label = "Stalker"; break;
        case 1: go = FgStalkerGoExact("BearStalker"); label = "BearStalker"; break;
        case 2: go = FgStalkerGoExact("StalkerAngel"); label = "StalkerAngel"; break;
        case 3: go = FgFirstComponentGo("MonsterNavigation"); label = "Wendigo"; break;
        case 4: go = FgFirstComponentGo("FakePlayer"); label = "Mimic"; break;
        case 5: go = FgFirstComponentGo("ItGhost"); label = "ItGhost"; break;
        default: break;
    }
    if (!go) go = FgStalkerGoExact("Stalker");
    if (!go) {
        const char* alts[] = {"MonsterNavigation", "FakePlayer", "ItGhost", "Goatman", "Spider", "PBBV"};
        for (const char* a : alts) {
            go = FgFirstComponentGo(a);
            if (go) { label = a; break; }
        }
    }
    if (outName) *outName = go ? NameOf(go) : label;
    return go;
}

void Menu::ScanFgMonsterClasses() {
    if (!fgStalkerCls) fgStalkerCls = FindClass("", "StalkerManager");
}

void Menu::RefreshFgMonsterCache(bool force) {
    if (!force && realNow < fgNextMonsterScan) return;
    fgNextMonsterScan = realNow + 1.0f;
    ScanFgMonsterClasses();
    std::vector<void*> out;
    auto add = [&](void* go) {
        if (!go || !IsAlive(go)) return;
        for (void* e : out) if (e == go) return;
        out.push_back(go);
    };
    if (fgStalkerCls) {
        for (void* m : FindObjectsOfType(fgStalkerCls))
            add(FgMonsterFieldGo(m, fgStalkerCls, "stalkerMonster"));
    }
    const char* clsNames[] = {"FakePlayer", "MonsterNavigation", "ItGhost", "GhostChaser"};
    for (const char* cn : clsNames) {
        void* c = FindClass("", cn);
        if (!c) continue;
        for (void* comp : FindObjectsOfType(c)) {
            if (!comp || !IsAlive(comp)) continue;
            add(CompGameObject(comp));
        }
    }
    fgMonsterCache.swap(out);
}

std::vector<void*> Menu::GatherFgMonsters(bool activeOnly, std::vector<std::string>* names) {
    RefreshFgMonsterCache(false);
    std::vector<void*> out;
    out.reserve(fgMonsterCache.size());
    for (void* go : fgMonsterCache) {
        if (!go || !IsAlive(go)) continue;
        if (activeOnly && !ActiveSelf(go)) continue;
        bool dup = false;
        for (void* e : out) if (e == go) { dup = true; break; }
        if (dup) continue;
        out.push_back(go);
        if (names) names->push_back(NameOf(go));
    }
    return out;
}

void Menu::SpawnFgMonsterAt(Vector3 pos) {
    std::string nm;
    void* go = ResolveFgMonsterGo(fgMonsterSel, &nm);
    if (!go) {
        Notify("No monster instance found in this map", 2.5f);
        PlayUiSound(SFX_ERROR);
        return;
    }
    SetActive(go, true);
    if (void* t = GOTransform(go)) SetPosition(t, pos);
    if (cRigidbody) {
        if (void* rb = GOGetComponent(go, cRigidbody)) {
            RBSetVelocity(rb, Vector3(0, 0, 0));
            RBWakeUp(rb);
        }
    }
    bool already = false;
    for (void* f : fgMonsterForced) if (f == go) { already = true; break; }
    if (!already) fgMonsterForced.push_back(go);
    Notify("SPAWNED " + nm, 2.f);
    Haptic(0.5f, 0.06f);
}

void Menu::BringFgMonsterTo(bool useAim) {
    void* target = nullptr;
    auto all = GatherFgMonsters(false);
    for (void* go : all) if (go && ActiveSelf(go)) { target = go; break; }
    std::string tn;
    if (!target) target = ResolveFgMonsterGo(fgMonsterSel, &tn);
    if (!target) {
        Notify("No monster found in scene - spawn one first", 2.4f);
        PlayUiSound(SFX_ERROR);
        return;
    }
    tn = NameOf(target);
    SetActive(target, true);
    Vector3 pp = PlayerPos();
    Vector3 dest;
    if (useAim) {
        Ray r = input.hasRay ? input.ray : CamRay();
        dest = r.origin + r.direction * 1.9f;
        if (Distance(dest, pp) > 6.f) {
            Vector3 f = (camT && IsAlive(camT)) ? GetForward(camT) : Vector3(0, 0, 1);
            dest = pp + f * 2.4f;
        }
        if (Distance(dest, pp) < 0.8f) {
            Vector3 f = (camT && IsAlive(camT)) ? GetForward(camT) : Vector3(0, 0, 1);
            dest = pp + f * 2.4f;
        }
    } else {
        Vector3 f = (camT && IsAlive(camT)) ? GetForward(camT) : Vector3(0, 0, 1);
        f.y = 0.f;
        if (Length(f) < 0.1f) f = Vector3(0, 0, 1);
        f = Normalized(f);
        dest = pp + f * 2.3f;
    }
    dest.y = pp.y - 0.35f;
    if (void* t = GOTransform(target)) SetPosition(t, dest);
    if (cRigidbody) {
        if (void* rb = GOGetComponent(target, cRigidbody)) {
            RBSetVelocity(rb, Vector3(0, 0, 0));
            RBWakeUp(rb);
        }
    }
    bool already = false;
    for (void* f : fgMonsterForced) if (f == target) { already = true; break; }
    if (!already) fgMonsterForced.push_back(target);
    Notify((useAim ? "Brought " : "Teleported ") + tn + (useAim ? " to gun" : " to you"), 2.f);
    Haptic(0.45f, 0.05f);
}

void Menu::UpdateFgMonsterEsp() {
    auto all = GatherFgMonsters(true);
    int idx = 0;
    float sizeMul = espSizeMult > 0.05f ? espSizeMult : 1.f;
    for (void* go : all) {
        if (idx >= 14) break;
        if (idx >= (int) fgMonsterEspObjs.size()) {
            void* s = CreatePrimitive(0);
            if (!s) break;
            if (Obj_set_name.valid()) CallI<void>(Obj_set_name, s, NewStringRaw("IIUni_MonEsp"));
            void* col = GOGetComponent(s, cCollider);
            if (col) Destroy(col);
            void* mr = GOGetComponent(s, cRenderer);
            void* mm = mr ? AssignOverlayMaterial(mr, Color(1, 0.3f, 0.1f, 1.f)) : nullptr;
            fgMonsterEspObjs.push_back(s);
            while (fgMonsterEspMat.size() < fgMonsterEspObjs.size()) fgMonsterEspMat.push_back(nullptr);
            fgMonsterEspMat[idx] = mm;
        }
        void* s = fgMonsterEspObjs[idx];
        if (!s || !IsAlive(s)) { idx++; continue; }
        if (!ActiveSelf(s)) SetActive(s, true);
        void* gt = GOTransform(go);
        Vector3 p = gt ? GetPosition(gt) : Vector3(0, 0, 0);
        p.y += 1.1f;
        if (void* t = GOTransform(s)) {
            SetPosition(t, p);
            float sc = (0.20f + 0.05f * std::sin(realNow * 5.f + (float) idx)) * sizeMul;
            SetLocalScale(t, Vector3(sc, sc, sc));
        }
        Color mc = HSVToRGB(std::fmod(0.96f + 0.06f * std::sin(realNow * 3.5f + (float) idx * 0.9f), 1.f), 0.92f, 1.f);
        if (idx < (int) fgMonsterEspMat.size() && fgMonsterEspMat[idx] && IsAlive(fgMonsterEspMat[idx]))
            SetMatColor(fgMonsterEspMat[idx], mc);
        else if (void* rend = GOGetComponent(s, cRenderer)) {
            fgMonsterEspMat.resize(fgMonsterEspObjs.size(), nullptr);
            fgMonsterEspMat[idx] = AssignOverlayMaterial(rend, mc);
        }
        idx++;
    }
    for (int i = idx; i < (int) fgMonsterEspObjs.size(); i++) {
        void* s = fgMonsterEspObjs[i];
        if (s && IsAlive(s) && ActiveSelf(s)) SetActive(s, false);
    }
}

void Menu::ClearFgMonsterEsp() {
    for (void* s : fgMonsterEspObjs)
        if (s && IsAlive(s) && ActiveSelf(s)) SetActive(s, false);
}

void Menu::UpdateFgMonsters(float rd) {
    if (fgMonsterEspOn) UpdateFgMonsterEsp();
    else if (!fgMonsterEspObjs.empty()) ClearFgMonsterEsp();

    bool motion = fgMonsterFollowOn || fgMonsterMagnetOn || fgMonsterOrbitOn || fgMonsterFreezeOn;
    bool scale = fgMonsterSizeIdx != 0;
    if (!motion && !scale && fgMonsterForced.empty()) return;
    if (realNow < fgNextMonsterTick) return;
    float step = realNow - (fgNextMonsterTick - 0.10f);
    fgNextMonsterTick = realNow + 0.10f;
    if (step < 0.02f || step > 0.25f) step = 0.10f;

    if (!fgMonsterBanishOn) {
        for (void* go : fgMonsterForced) {
            if (!go || !IsAlive(go)) continue;
            if (!ActiveSelf(go)) SetActive(go, true);
        }
    }
    if (fgMonsterFreezeOn) {
        auto all = GatherFgMonsters(false);
        for (size_t i = 0; i < all.size() && i < 12; i++) {
            void* go = all[i];
            void* tr = GOTransform(go);
            if (!tr) continue;
            size_t found = (size_t) -1;
            for (size_t k = 0; k < fgMonsterFrozen.size(); k++)
                if (fgMonsterFrozen[k].go == go) { found = k; break; }
            if (found == (size_t) -1) {
                if (!ActiveSelf(go)) continue;
                MonsterPos mp;
                mp.go = go;
                mp.tr = tr;
                mp.pos = GetPosition(tr);
                mp.wasActive = true;
                fgMonsterFrozen.push_back(mp);
            } else {
                SetPosition(tr, fgMonsterFrozen[found].pos);
            }
        }
    }
    if (!fgMonsterFreezeOn && (fgMonsterFollowOn || fgMonsterMagnetOn || fgMonsterOrbitOn)) {
        auto active = GatherFgMonsters(true);
        Vector3 pp = PlayerPos();
        Vector3 f = (camT && IsAlive(camT)) ? GetForward(camT) : Vector3(0, 0, 1);
        f.y = 0.f;
        if (Length(f) < 0.1f) f = Vector3(0, 0, 1);
        f = Normalized(f);
        Vector3 followT = pp + f * 2.5f;
        followT.y = pp.y - 0.35f;
        Vector3 aimT = followT;
        if (fgMonsterMagnetOn) {
            Ray r = input.hasRay ? input.ray : CamRay();
            RaycastHit hit{};
            if (RaycastWorld(r, hit) && hit.distance < 9.f) aimT = hit.point + Vector3(0, 0.35f, 0);
            else aimT = r.origin + r.direction * 2.2f;
        }
        int total = (int) active.size();
        for (int i = 0; i < total && i < 8; i++) {
            void* go = active[i];
            void* tr = GOTransform(go);
            if (!tr) continue;
            if (fgMonsterOrbitOn) {
                float a = realNow * 0.85f + (float) i * 6.2831853f / (float) std::max(1, total);
                Vector3 dst = pp + Vector3(std::cos(a) * 3.3f,
                                           -0.35f + 0.35f * std::sin(realNow * 2.1f + (float) i),
                                           std::sin(a) * 3.3f);
                SetPosition(tr, dst);
                continue;
            }
            Vector3 dst = fgMonsterMagnetOn ? aimT : followT;
            Vector3 cur = GetPosition(tr);
            Vector3 d = dst - cur;
            float dist = Length(d);
            if (dist < 0.2f) continue;
            float sp = (fgMonsterMagnetOn ? 7.5f : 4.8f) * step;
            if (sp > dist) sp = dist;
            SetPosition(tr, cur + d * (sp / dist));
        }
    }
    if (fgMonsterSizeIdx != 0) {
        float mul = fgMonsterSizeIdx == 1 ? 3.0f : 0.4f;
        auto all = GatherFgMonsters(false);
        for (void* go : all) {
            if (!go || !IsAlive(go) || !ActiveSelf(go)) continue;
            void* tr = GOTransform(go);
            if (!tr) continue;
            size_t found = (size_t) -1;
            for (size_t k = 0; k < fgMonsterScaleBase.size(); k++)
                if (fgMonsterScaleBase[k].first == go) { found = k; break; }
            Vector3 base;
            if (found == (size_t) -1) {
                base = GetLocalScale(tr);
                fgMonsterScaleBase.push_back({go, base});
            } else {
                base = fgMonsterScaleBase[found].second;
            }
            SetLocalScale(tr, base * mul);
        }
    }
}

void Menu::ResetFgMonsterState() {
    for (auto& sb : fgMonsterScaleBase)
        if (sb.first && IsAlive(sb.first))
            if (void* tr = GOTransform(sb.first)) SetLocalScale(tr, sb.second);
    fgMonsterScaleBase.clear();
    for (auto& h : fgMonsterHidden)
        if (h.go && IsAlive(h.go) && h.wasActive) SetActive(h.go, true);
    fgMonsterHidden.clear();
    fgMonsterFrozen.clear();
    fgMonsterForced.clear();
    ClearFgMonsterEsp();
    for (void* s : fgMonsterEspObjs)
        if (s && IsAlive(s)) Destroy(s);
    fgMonsterEspObjs.clear();
    fgMonsterEspMat.clear();
    fgMonsterFollowOn = fgMonsterMagnetOn = fgMonsterOrbitOn = false;
    fgMonsterFreezeOn = fgMonsterBanishOn = fgMonsterEspOn = false;
    fgMonsterSizeIdx = 0;
    if (auto* m = FindMod("monster_size")) m->cycleIndex = 0;
}

void Menu::BuildFgMonsterMods() {
    ScanFgMonsterClasses();
    // ---------------- MONSTERS (10) ----------------
    AddMod(fgCat, "monster_type", "Monster Type", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        fgMonsterSel = idx < 0 ? 0 : idx;
    }, {"Stalker", "BearStalker", "StalkerAngel", "Wendigo", "Mimic", "ItGhost"});
    AddMod(fgCat, "monster_spawn", "Spawn Monster (In Front)", ModType::Action, nullptr, [this]() {
        Vector3 pp = PlayerPos();
        Vector3 f = (camT && IsAlive(camT)) ? GetForward(camT) : Vector3(0, 0, 1);
        f.y = 0.f;
        if (Length(f) < 0.1f) f = Vector3(0, 0, 1);
        f = Normalized(f);
        Vector3 pos = pp + f * 4.6f;
        pos.y = pp.y - 0.35f;
        SpawnFgMonsterAt(pos);
    });
    AddMod(fgCat, "monster_bring_gun", "Bring Monster to Gun", ModType::Action, nullptr, [this]() {
        BringFgMonsterTo(true);
    });
    AddMod(fgCat, "monster_bring_me", "Bring Monster to Me", ModType::Action, nullptr, [this]() {
        BringFgMonsterTo(false);
    });
    AddMod(fgCat, "monster_all", "Spawn All Monsters", ModType::Action, nullptr, [this]() {
        Vector3 pp = PlayerPos();
        Vector3 f = (camT && IsAlive(camT)) ? GetForward(camT) : Vector3(0, 0, 1);
        f.y = 0.f;
        if (Length(f) < 0.1f) f = Vector3(0, 0, 1);
        f = Normalized(f);
        Vector3 right(f.z, 0.f, -f.x);
        std::vector<void*> gos;
        std::vector<std::string> nms;
        for (int k = 0; k < 6; k++) {
            std::string nm;
            void* go = ResolveFgMonsterGo(k, &nm);
            if (!go) continue;
            bool dup = false;
            for (void* e : gos) if (e == go) { dup = true; break; }
            if (dup) continue;
            gos.push_back(go);
            nms.push_back(NameOf(go));
        }
        int cnt = (int) gos.size();
        if (cnt == 0) { Notify("No monsters found in this map", 2.4f); PlayUiSound(SFX_ERROR); return; }
        for (int i = 0; i < cnt; i++) {
            void* go = gos[i];
            SetActive(go, true);
            float a = ((float) i - (float) (cnt - 1) * 0.5f) * 0.52f;
            Vector3 dir = f * std::cos(a) + right * std::sin(a);
            Vector3 pos = pp + dir * 5.f;
            pos.y = pp.y - 0.35f;
            if (void* t = GOTransform(go)) SetPosition(t, pos);
            bool already = false;
            for (void* x : fgMonsterForced) if (x == go) { already = true; break; }
            if (!already) fgMonsterForced.push_back(go);
        }
        Notify("SPAWNED " + std::to_string(cnt) + " monsters", 2.f);
        Haptic(0.6f, 0.07f);
    });
    AddMod(fgCat, "monster_ring", "Summon Ring Around Me", ModType::Action, nullptr, [this]() {
        auto all = GatherFgMonsters(false);
        int cnt = (int) all.size();
        if (cnt == 0) { Notify("No monsters found in this map", 2.4f); PlayUiSound(SFX_ERROR); return; }
        Vector3 pp = PlayerPos();
        for (int i = 0; i < cnt && i < 10; i++) {
            void* go = all[i];
            SetActive(go, true);
            float a = (float) i * 6.2831853f / (float) cnt;
            Vector3 pos = pp + Vector3(std::cos(a) * 3.3f, -0.35f, std::sin(a) * 3.3f);
            if (void* t = GOTransform(go)) SetPosition(t, pos);
            bool already = false;
            for (void* x : fgMonsterForced) if (x == go) { already = true; break; }
            if (!already) fgMonsterForced.push_back(go);
        }
        Notify("Summoned " + std::to_string(cnt) + " monsters around you", 2.f);
        Haptic(0.5f, 0.06f);
    });
    AddMod(fgCat, "monster_aim", "Teleport Monsters to Aim", ModType::Action, nullptr, [this]() {
        Ray r = input.hasRay ? input.ray : CamRay();
        RaycastHit hit{};
        Vector3 p;
        if (RaycastWorld(r, hit)) p = hit.point + Vector3(0, 0.4f, 0);
        else p = r.origin + r.direction * 4.f;
        auto all = GatherFgMonsters(false);
        int cnt = (int) all.size();
        if (cnt == 0) { Notify("No monsters found in this map", 2.4f); PlayUiSound(SFX_ERROR); return; }
        for (int i = 0; i < cnt && i < 10; i++) {
            void* go = all[i];
            SetActive(go, true);
            float a = (float) i * 1.2566f;
            Vector3 pos = p + Vector3(std::cos(a) * 0.9f, 0, std::sin(a) * 0.9f);
            if (void* t = GOTransform(go)) SetPosition(t, pos);
            bool already = false;
            for (void* x : fgMonsterForced) if (x == go) { already = true; break; }
            if (!already) fgMonsterForced.push_back(go);
        }
        Notify("Teleported " + std::to_string(cnt) + " monsters to aim", 2.f);
        Haptic(0.45f, 0.05f);
    });
    AddMod(fgCat, "monster_follow", "Monster Follow Me", ModType::Toggle, [this](bool on) {
        fgMonsterFollowOn = on;
        if (on) Notify("Monsters will approach you", 1.6f);
    });
    AddMod(fgCat, "monster_magnet", "Monster Magnet (Aim)", ModType::Toggle, [this](bool on) {
        fgMonsterMagnetOn = on;
        if (on) Notify("Monsters pulled toward aim", 1.6f);
    });
    AddMod(fgCat, "monster_orbit", "Monster Orbit", ModType::Toggle, [this](bool on) {
        fgMonsterOrbitOn = on;
        if (on) Notify("Monster Orbit ON", 1.6f);
    });
    AddMod(fgCat, "monster_freeze", "Freeze Monsters (Lock Pos)", ModType::Toggle, [this](bool on) {
        fgMonsterFreezeOn = on;
        if (on) { fgMonsterFrozen.clear(); Notify("Monsters locked in place", 1.6f); }
        else { fgMonsterFrozen.clear(); Notify("Monsters unfrozen", 1.3f); }
    });
    AddMod(fgCat, "monster_banish", "Banish Monsters (Hide)", ModType::Toggle, [this](bool on) {
        fgMonsterBanishOn = on;
        if (on) {
            fgMonsterHidden.clear();
            for (void* go : GatherFgMonsters(true)) {
                if (!go) continue;
                MonsterPos h;
                h.go = go;
                h.wasActive = true;
                if (void* tr = GOTransform(go)) h.pos = GetPosition(tr);
                fgMonsterHidden.push_back(h);
                SetActive(go, false);
            }
            Notify("Banished " + std::to_string(fgMonsterHidden.size()) + " active monsters", 2.f);
        } else {
            int n = 0;
            for (auto& h : fgMonsterHidden)
                if (h.go && IsAlive(h.go)) { SetActive(h.go, true); n++; }
            fgMonsterHidden.clear();
            if (n) Notify("Restored " + std::to_string(n) + " monsters", 1.6f);
        }
    });
    AddMod(fgCat, "monster_esp", "Monster ESP", ModType::Toggle, [this](bool on) {
        fgMonsterEspOn = on;
        if (on) Notify("Monster ESP ON", 1.4f);
        else ClearFgMonsterEsp();
    });
    AddMod(fgCat, "monster_size", "Monster Size", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        fgMonsterSizeIdx = idx < 0 ? 0 : (idx > 2 ? 2 : idx);
        if (fgMonsterSizeIdx == 0) {
            for (auto& sb : fgMonsterScaleBase)
                if (sb.first && IsAlive(sb.first))
                    if (void* tr = GOTransform(sb.first)) SetLocalScale(tr, sb.second);
            fgMonsterScaleBase.clear();
        } else {
            Notify(fgMonsterSizeIdx == 1 ? "GIANT MONSTERS (3x)" : "TINY MONSTERS (0.4x)", 1.6f);
        }
    }, {"Normal", "Giant 3x", "Tiny 0.4x"});
    AddMod(fgCat, "monster_stalkers", "Bring Stalker Trio", ModType::Action, nullptr, [this]() {
        const char* wants[3] = {"Stalker", "BearStalker", "StalkerAngel"};
        Vector3 pp = PlayerPos();
        Vector3 f = (camT && IsAlive(camT)) ? GetForward(camT) : Vector3(0, 0, 1);
        f.y = 0.f;
        if (Length(f) < 0.1f) f = Vector3(0, 0, 1);
        f = Normalized(f);
        Vector3 right(f.z, 0.f, -f.x);
        int n = 0;
        for (int i = 0; i < 3; i++) {
            void* go = FgStalkerGoExact(wants[i]);
            if (!go) continue;
            SetActive(go, true);
            Vector3 pos = pp + f * 4.4f + right * ((float) i - 1.f) * 1.9f;
            pos.y = pp.y - 0.35f;
            if (void* t = GOTransform(go)) SetPosition(t, pos);
            bool already = false;
            for (void* x : fgMonsterForced) if (x == go) { already = true; break; }
            if (!already) fgMonsterForced.push_back(go);
            n++;
        }
        Notify(n ? "Brought " + std::to_string(n) + " stalkers" : "Stalkers not found in this map", 2.f);
        if (n) Haptic(0.5f, 0.06f); else PlayUiSound(SFX_ERROR);
    });
    AddMod(fgCat, "monster_mimic", "Bring Mimic", ModType::Action, nullptr, [this]() {
        void* go = FgFirstComponentGo("FakePlayer");
        if (!go) { Notify("Mimic not found in this map", 2.f); PlayUiSound(SFX_ERROR); return; }
        Vector3 pp = PlayerPos();
        Vector3 f = (camT && IsAlive(camT)) ? GetForward(camT) : Vector3(0, 0, 1);
        f.y = 0.f;
        if (Length(f) < 0.1f) f = Vector3(0, 0, 1);
        f = Normalized(f);
        Vector3 pos = pp + f * 3.2f;
        pos.y = pp.y - 0.35f;
        SetActive(go, true);
        if (void* t = GOTransform(go)) SetPosition(t, pos);
        bool already = false;
        for (void* x : fgMonsterForced) if (x == go) { already = true; break; }
        if (!already) fgMonsterForced.push_back(go);
        Notify("Brought Mimic", 1.8f);
        Haptic(0.45f, 0.05f);
    });
    AddMod(fgCat, "monster_wendigo", "Bring Wendigo", ModType::Action, nullptr, [this]() {
        void* go = FgFirstComponentGo("MonsterNavigation");
        if (!go) { Notify("Wendigo not found in this map", 2.f); PlayUiSound(SFX_ERROR); return; }
        Vector3 pp = PlayerPos();
        Vector3 f = (camT && IsAlive(camT)) ? GetForward(camT) : Vector3(0, 0, 1);
        f.y = 0.f;
        if (Length(f) < 0.1f) f = Vector3(0, 0, 1);
        f = Normalized(f);
        Vector3 pos = pp + f * 3.2f;
        pos.y = pp.y - 0.35f;
        SetActive(go, true);
        if (void* t = GOTransform(go)) SetPosition(t, pos);
        bool already = false;
        for (void* x : fgMonsterForced) if (x == go) { already = true; break; }
        if (!already) fgMonsterForced.push_back(go);
        Notify("Brought Wendigo", 1.8f);
        Haptic(0.45f, 0.05f);
    });
    AddMod(fgCat, "monster_despawn", "Despawn Active Monsters", ModType::Action, nullptr, [this]() {
        auto active = GatherFgMonsters(true);
        int n = 0;
        for (void* go : active) {
            if (!go || !IsAlive(go)) continue;
            SetActive(go, false);
            n++;
        }
        fgMonsterForced.clear();
        Notify("Despawned " + std::to_string(n) + " monsters", 1.8f);
    });
}

// ===========================================================================
// Server-sided tab (Photon / Rig synced state)
// ===========================================================================
static std::string NetReadInstString(void* inst, void* cls, const char* field) {
    if (!inst || !cls || !field) return "";
    void* f = FindField(cls, field);
    if (!f) return "";
    void* sp = nullptr;
    if (!GetInstanceFieldRaw(inst, f, &sp, sizeof(sp)) || !sp) return "";
    return ReadStringRaw(sp);
}

void Menu::CaptureNetRigBase() {
    if (netBaseValid) return;
    void* rig = FgRig();
    if (!rig || !fgRigCls) return;
    netBaseR = GetInstFloat(rig, fgRigCls, "red", 1.f);
    netBaseG = GetInstFloat(rig, fgRigCls, "green", 1.f);
    netBaseB = GetInstFloat(rig, fgRigCls, "blue", 1.f);
    netBaseValid = true;
    Log("server: saved base rig color (%.2f,%.2f,%.2f)", netBaseR, netBaseG, netBaseB);
}

bool Menu::ApplyNetRigColor(float r, float g, float b) {
    void* rig = FgRig();
    if (!rig || !fgRigCls) return false;
    static void* cls = nullptr;
    static MethodRef mKlg;
    if (cls != fgRigCls || !mKlg.valid()) {
        cls = fgRigCls;
        mKlg = FindMethod(fgRigCls, "klg", {TS::Float(), TS::Float(), TS::Float()}, false);
        if (mKlg.valid()) Log("server: bound Rig.klg(r,g,b)");
    }
    if (!mKlg.valid()) return false;
    CallI<void>(mKlg, rig, r, g, b);
    netAppliedRig = rig;
    netAppliedR = r;
    netAppliedG = g;
    netAppliedB = b;
    return true;
}

void Menu::RestoreNetRigColor() {
    if (!netBaseValid) return;
    ApplyNetRigColor(netBaseR, netBaseG, netBaseB);
}

void Menu::ApplyNetRigPreset(int idx) {
    if (idx <= 0) {
        netColorIdx = 0;
        if (!netRainbowOn) RestoreNetRigColor();
        return;
    }
    CaptureNetRigBase();
    netColorIdx = idx;
    struct Preset { float r, g, b; const char* name; };
    static const Preset k[] = {
            {1.f, 1.f, 1.f, "Off"},
            {1.f, 0.12f, 0.12f, "Red"},
            {0.12f, 0.95f, 0.22f, "Green"},
            {0.16f, 0.42f, 1.f, "Blue"},
            {0.08f, 0.92f, 0.95f, "Cyan"},
            {0.95f, 0.18f, 0.95f, "Magenta"},
            {1.f, 0.78f, 0.16f, "Gold"},
            {1.f, 1.f, 1.f, "White"},
    };
    int i = idx < 8 ? idx : 0;
    const Preset& p = k[i];
    if (ApplyNetRigColor(p.r, p.g, p.b)) Log("server: rig color '%s' (%.2f,%.2f,%.2f)", p.name, p.r, p.g, p.b);
}

bool Menu::EquipNetRigCosmetics(const std::string& badge, const std::string& face,
                                const std::string& hat, const std::string& holdable,
                                const std::string& pbadge, const std::string& pface,
                                const std::string& phat, const std::string& pholdable) {
    void* rig = FgRig();
    if (!rig || !fgRigCls) return false;
    static void* cls = nullptr;
    static MethodRef mKob;
    if (cls != fgRigCls || !mKob.valid()) {
        cls = fgRigCls;
        mKob = FindMethod(fgRigCls, "kob",
                          {TS::String(), TS::String(), TS::String(), TS::String(),
                           TS::String(), TS::String(), TS::String(), TS::String()}, false);
    }
    if (!mKob.valid()) { Notify("Rig.kob unavailable", 2.f); return false; }
    const std::string* vals[8] = {&badge, &face, &hat, &holdable, &pbadge, &pface, &phat, &pholdable};
    void* strs[8] = {};
    GcHandle handles[8] = {};
    for (int i = 0; i < 8; i++) {
        strs[i] = NewStringRaw(vals[i]->c_str());
        if (!strs[i]) strs[i] = NewStringRaw("");
        if (strs[i] && api.gchandle_new) handles[i] = api.gchandle_new(strs[i], true);
    }
    CallI<void>(mKob, rig, strs[0], strs[1], strs[2], strs[3], strs[4], strs[5], strs[6], strs[7]);
    for (int i = 0; i < 8; i++)
        if (handles[i]) SafeGcHandleFree(handles[i]);
    return true;
}

void Menu::CopyNearestPlayerLook() {
    if (!fgRigCls) ScanFg();
    void* local = FgRig();
    if (!local || !fgRigCls) {
        Notify("Local Rig not found (enter a game)", 2.4f);
        PlayUiSound(SFX_ERROR);
        return;
    }
    void* lt = CompTransform(local);
    Vector3 lp = lt ? GetPosition(lt) : PlayerPos();
    void* best = nullptr;
    float bestD = 1e9f;
    for (void* r : FindObjectsOfType(fgRigCls)) {
        if (!r || !IsAlive(r) || r == local) continue;
        if (GetInstBool(r, fgRigCls, "isLocalRig", false)) continue;
        void* rt = CompTransform(r);
        Vector3 rp = rt ? GetPosition(rt) : lp;
        float d = Distance(rp, lp);
        if (d < bestD) { bestD = d; best = r; }
    }
    if (!best) {
        Notify("No other players nearby", 2.4f);
        PlayUiSound(SFX_ERROR);
        return;
    }
    auto rd = [&](const char* f) { return NetReadInstString(best, fgRigCls, f); };
    std::string b = rd("equippedBadge"), f = rd("equippedFace"), h = rd("equippedHat"), ho = rd("equippedHoldable");
    std::string pb = rd("previewBadge"), pf = rd("previewFace"), ph = rd("previewHat"), pho = rd("previewHoldable");
    auto orNothing = [](std::string& s) { if (s.empty()) s = "NOTHING"; };
    orNothing(b); orNothing(f); orNothing(h); orNothing(ho);
    orNothing(pb); orNothing(pf); orNothing(ph); orNothing(pho);
    bool ok = EquipNetRigCosmetics(b, f, h, ho, pb, pf, ph, pho);
    // mirror the other player's synced rig color as well
    CaptureNetRigBase();
    float cr = GetInstFloat(best, fgRigCls, "red", -1.f);
    float cg = GetInstFloat(best, fgRigCls, "green", -1.f);
    float cb = GetInstFloat(best, fgRigCls, "blue", -1.f);
    bool colorOk = false;
    if (cr >= 0.f && cg >= 0.f && cb >= 0.f) {
        if (auto* m = FindMod("net_color")) m->cycleIndex = 0;
        netColorIdx = 0;
        if (!netRainbowOn) colorOk = ApplyNetRigColor(cr, cg, cb);
    }
    if (ok) {
        Notify(std::string("Copied nearest look: ") + h + (colorOk ? " + color" : ""), 2.6f);
        Log("server: copied look from rig=%p hat='%s' badge='%s' face='%s' hold='%s' rgb=(%.2f,%.2f,%.2f)",
            best, h.c_str(), b.c_str(), f.c_str(), ho.c_str(), cr, cg, cb);
    } else {
        PlayUiSound(SFX_ERROR);
    }
}

void Menu::ToggleNetAntiAfk(bool on) {
    netAntiAfkOn = on;
    netNextAntiAfk = 0.f;
    if (isKord) {
        void* afk = KordAfk();
        if (!afk) { netAntiAfkOn = false; Notify("Kord AFK component unavailable", 2.2f); return; }
        netNextAntiAfk = realNow;
        if (on) {
            TickNetAntiAfk();
            Notify("Anti-AFK Kick ON (Kord idle timer reset)", 1.8f);
        } else {
            Notify("Anti-AFK Kick OFF", 1.5f);
        }
        Log("server: Kord anti-afk %s", on ? "ON" : "OFF");
        return;
    }
    if (isGt) {
        void* pnc = GtPnc();
        if (!pnc || !gtPncCls) { Notify("PhotonNetworkController unavailable", 2.f); return; }
        bool cur = GetInstBool(pnc, gtPncCls, "disableAFKKick", false);
        if (on) {
            if (!netAntiAfkSaved) { netAntiAfkBase = cur; netAntiAfkSaved = true; }
            SetInstBool(pnc, gtPncCls, "disableAFKKick", true);
            netNextAntiAfk = realNow + 1.5f;
            Notify("Anti-AFK Kick ON", 1.8f);
        } else {
            SetInstBool(pnc, gtPncCls, "disableAFKKick", netAntiAfkSaved ? netAntiAfkBase : cur);
            netAntiAfkSaved = false;
            Notify("Anti-AFK Kick OFF", 1.5f);
        }
        Log("server: GT anti-afk %s (was=%d pnc=%p)", on ? "ON" : "OFF", cur ? 1 : 0, pnc);
        return;
    }
    void* cls = FindClass("networking", "PhotonController");
    if (!cls) { Notify("PhotonController unavailable", 2.f); return; }
    void* inst = nullptr;
    for (void* o : FindObjectsOfType(cls)) if (o && IsAlive(o)) { inst = o; break; }
    if (!inst) { Notify("PhotonController not found", 2.f); return; }
    bool cur = GetInstBool(inst, cls, "noAfkKick", false);
    if (on) {
        if (!netAntiAfkSaved) { netAntiAfkBase = cur; netAntiAfkSaved = true; }
        SetInstBool(inst, cls, "noAfkKick", true);
        netNextAntiAfk = realNow + 1.5f;
        Notify("Anti-AFK Kick ON", 1.8f);
    } else {
        SetInstBool(inst, cls, "noAfkKick", netAntiAfkSaved ? netAntiAfkBase : cur);
        netAntiAfkSaved = false;
        Notify("Anti-AFK Kick OFF", 1.5f);
    }
    Log("server: anti-afk %s (was=%d)", on ? "ON" : "OFF", cur ? 1 : 0);
}

void Menu::TickNetAntiAfk() {
    if (!netAntiAfkOn || realNow < netNextAntiAfk) return;
    netNextAntiAfk = realNow + 1.5f;
    if (isKord) {
        void* afk = KordAfk();
        if (afk && kordAfkCls && GetInstFloat(afk, kordAfkCls, "cnh", 0.f) != 0.f)
            SetInstFloat(afk, kordAfkCls, "cnh", 0.f);
        return;
    }
    if (isGt) {
        void* pnc = GtPnc();
        if (pnc && gtPncCls && !GetInstBool(pnc, gtPncCls, "disableAFKKick", false))
            SetInstBool(pnc, gtPncCls, "disableAFKKick", true);
        return;
    }
    void* cls = FindClass("networking", "PhotonController");
    if (!cls) return;
    for (void* o : FindObjectsOfType(cls)) {
        if (!o || !IsAlive(o)) continue;
        if (!GetInstBool(o, cls, "noAfkKick", false)) SetInstBool(o, cls, "noAfkKick", true);
    }
}

void Menu::ShowServerInfo() {
    if (isKord) { KordShowServerInfo(); return; }
    static void* pn = nullptr;
    static MethodRef mInRoom, mConnected, mRegion, mServer, mPing, mCount, mNick, mMaster;
    if (!pn) {
        pn = FindClass("Photon.Pun", "PhotonNetwork");
        if (pn) {
            mInRoom = FindMethod(pn, "get_InRoom", {}, false);
            mConnected = FindMethod(pn, "get_IsConnected", {}, false);
            mRegion = FindMethod(pn, "get_CloudRegion", {}, false);
            mServer = FindMethod(pn, "get_ServerAddress", {}, false);
            mPing = FindMethod(pn, "GetPing", {}, false);
            mCount = FindMethod(pn, "get_CountOfPlayers", {}, false);
            mNick = FindMethod(pn, "get_NickName", {}, false);
            mMaster = FindMethod(pn, "get_IsMasterClient", {}, false);
        }
    }
    if (!pn) { Notify("PhotonNetwork class not found", 2.f); return; }
    bool inRoom = mInRoom.valid() ? CallS<bool>(mInRoom) : false;
    bool connected = mConnected.valid() ? CallS<bool>(mConnected) : false;
    bool master = mMaster.valid() ? CallS<bool>(mMaster) : false;
    int ping = mPing.valid() ? CallS<int>(mPing) : -1;
    int players = mCount.valid() ? CallS<int>(mCount) : 0;
    std::string region = mRegion.valid() ? ReadStringRaw(CallS<void*>(mRegion)) : "";
    std::string server = mServer.valid() ? ReadStringRaw(CallS<void*>(mServer)) : "";
    std::string nick = mNick.valid() ? ReadStringRaw(CallS<void*>(mNick)) : "";
    std::string roomInfo = "not in room";
    if (inRoom) {
        static void* roomCls = FindClass("Photon.Realtime", "Room");
        static MethodRef mRoom, rName, rPlayers;
        if (!mRoom.valid()) mRoom = FindMethod(pn, "get_CurrentRoom", {}, false);
        if (roomCls && !rName.valid()) {
            rName = FindMethod(roomCls, "get_Name", {}, false);
            rPlayers = FindMethod(roomCls, "get_PlayerCount", {}, false);
        }
        void* room = mRoom.valid() ? CallS<void*>(mRoom) : nullptr;
        if (room) {
            std::string rn = rName.valid() ? ReadStringRaw(CallI<void*>(rName, room)) : "";
            int rp = rPlayers.valid() ? CallI<int>(rPlayers, room) : 0;
            roomInfo = "room '" + rn + "' (" + std::to_string(rp) + ")";
        } else {
            roomInfo = "in room";
        }
    }
    std::string s = std::string("Net: ") + (connected ? "connected" : "offline") + " | " + roomInfo +
                    " | region " + (region.empty() ? "?" : region) +
                    " | ping " + std::to_string(ping) + "ms | lobby " + std::to_string(players) +
                    " | " + nick + (master ? " [MASTER]" : "");
    if (!server.empty() && server != "0.0.0.0:0") s += " | " + server;
    Notify(s, 5.f);
    Log("server: info %s", s.c_str());
}

void Menu::ShowPlayerList() {
    if (isKord) { KordShowPlayerList(); return; }
    static void* pn = nullptr;
    static MethodRef mInRoom, mList;
    if (!pn) {
        pn = FindClass("Photon.Pun", "PhotonNetwork");
        if (pn) {
            mInRoom = FindMethod(pn, "get_InRoom", {}, false);
            mList = FindMethod(pn, "get_PlayerList", {}, false);
        }
    }
    if (!pn) { Notify("PhotonNetwork class not found", 2.f); return; }
    bool inRoom = mInRoom.valid() ? CallS<bool>(mInRoom) : false;
    if (!inRoom) { Notify("Not in a room (lobby)", 2.f); return; }
    void* arr = mList.valid() ? CallS<void*>(mList) : nullptr;
    if (!arr) { Notify("Player list unavailable", 2.f); return; }
    static void* playerCls = FindClass("Photon.Realtime", "Player");
    static MethodRef pNick, pActor, pMaster;
    if (playerCls && !pNick.valid()) {
        pNick = FindMethod(playerCls, "get_NickName", {}, false);
        pActor = FindMethod(playerCls, "get_ActorNumber", {}, false);
        pMaster = FindMethod(playerCls, "get_IsMasterClient", {}, false);
    }
    int n = (int) ArrayLength(arr);
    std::string s = "Room players (" + std::to_string(n) + "): ";
    int shown = 0;
    for (int i = 0; i < n && shown < 8; i++) {
        void* p = ArrayGet<void*>(arr, (uint32_t) i);
        if (!p) continue;
        std::string nick = pNick.valid() ? ReadStringRaw(CallI<void*>(pNick, p)) : "?";
        int actor = pActor.valid() ? CallI<int>(pActor, p) : 0;
        bool master = pMaster.valid() ? CallI<bool>(pMaster, p) : false;
        if (nick.empty()) nick = "?";
        if (shown) s += ", ";
        s += nick + "#" + std::to_string(actor);
        if (master) s += "*";
        shown++;
        if (s.size() > 130) break;
    }
    if (shown == 0) s += "(none)";
    Notify(s, 5.f);
    Log("server: %s", s.c_str());
}

void Menu::ShowRigInfo() {
    void* rig = FgRig();
    if (!rig || !fgRigCls) {
        Notify("Local Rig not found (enter a game)", 2.4f);
        PlayUiSound(SFX_ERROR);
        return;
    }
    float r = GetInstFloat(rig, fgRigCls, "red", 0.f);
    float g = GetInstFloat(rig, fgRigCls, "green", 0.f);
    float b = GetInstFloat(rig, fgRigCls, "blue", 0.f);
    bool local = GetInstBool(rig, fgRigCls, "isLocalRig", false);
    bool ownName = GetInstBool(rig, fgRigCls, "showOwnName", false);
    std::string hat = NetReadInstString(rig, fgRigCls, "equippedHat");
    std::string badge = NetReadInstString(rig, fgRigCls, "equippedBadge");
    std::string face = NetReadInstString(rig, fgRigCls, "equippedFace");
    std::string hold = NetReadInstString(rig, fgRigCls, "equippedHoldable");
    char buf[240];
    snprintf(buf, sizeof(buf), "Rig local=%d rgb=(%.2f,%.2f,%.2f) hat=%s badge=%s face=%s hold=%s ownName=%d",
             local ? 1 : 0, r, g, b, hat.empty() ? "-" : hat.c_str(), badge.empty() ? "-" : badge.c_str(),
             face.empty() ? "-" : face.c_str(), hold.empty() ? "-" : hold.c_str(), ownName ? 1 : 0);
    Notify(buf, 5.f);
    Log("server: %s", buf);
}

// ===========================================================================
// Stage B engine helpers: object drag / mass / extended tick enforcement
// ===========================================================================
static bool FindSavedFloat(const std::vector<std::pair<void*, float>>& v, void* key, float& out) {
    for (const auto& p : v) {
        if (p.first == key) { out = p.second; return true; }
    }
    return false;
}

void Menu::ApplyObjectDrag(float add) {
    objDragAdd = add < 0.f ? 0.f : add;
    if (!cRigidbody) return;
    if (objDragAdd <= 0.001f) {
        for (auto& p : objDragBase)
            if (p.first && IsAlive(p.first)) RBSetDrag(p.first, p.second);
        objDragBase.clear();
        objDragActive = false;
        return;
    }
    for (void* rb : FindObjectsOfType(cRigidbody)) {
        if (!rb || !IsAlive(rb) || (playerRb && rb == playerRb)) continue;
        void* go = CompGameObject(rb);
        if (go && (IsOurObject(go) || IsPlayerObject(go))) continue;
        float base = 0.f;
        if (!FindSavedFloat(objDragBase, rb, base)) {
            base = RBGetDrag(rb);
            objDragBase.push_back({rb, base});
        }
        RBSetDrag(rb, base + objDragAdd);
    }
    objDragActive = true;
}

void Menu::ApplyObjectMassScale(float mul) {
    objMassMul = mul < 0.01f ? 0.01f : mul;
    if (!cRigidbody) return;
    if (std::fabs(objMassMul - 1.f) <= 0.001f) {
        for (auto& p : objMassBase)
            if (p.first && IsAlive(p.first)) RBSetMass(p.first, p.second);
        objMassBase.clear();
        objMassActive = false;
        return;
    }
    for (void* rb : FindObjectsOfType(cRigidbody)) {
        if (!rb || !IsAlive(rb) || (playerRb && rb == playerRb)) continue;
        void* go = CompGameObject(rb);
        if (go && (IsOurObject(go) || IsPlayerObject(go))) continue;
        float base = 1.f;
        if (!FindSavedFloat(objMassBase, rb, base)) {
            base = RBGetMass(rb);
            if (base <= 0.0001f) base = 1.f;
            objMassBase.push_back({rb, base});
        }
        RBSetMass(rb, base * objMassMul);
    }
    objMassActive = true;
}

void Menu::ExtraTick(float rd) {
    if (rd <= 0.f) rd = 0.016f;
    if (rd > 0.1f) rd = 0.1f;

    // ---- per-frame checks on non-player rigidbodies
    bool bodyTick = objSlowFactor > 0.001f || objSpeedCap < 49.9f || objAngularDamp > 0.001f ||
                    objAngularCap > 0.01f || objLevitateOn || objGravityOff || objDragActive || objMassActive ||
                    std::fabs(objGravMult - 1.f) > 0.01f;
    if (bodyTick && cRigidbody) {
        bool wantNoGrav = objGravityOff || objLevitateOn;
        bool refreshBases = realNow >= objRefreshAt;
        if (refreshBases) objRefreshAt = realNow + 0.5f;
        for (void* rb : FindObjectsOfType(cRigidbody)) {
            if (!rb || !IsAlive(rb) || (playerRb && rb == playerRb)) continue;
            void* go = CompGameObject(rb);
            if (go && (IsOurObject(go) || IsPlayerObject(go))) continue;
            bool kinematic = RBGetIsKinematic(rb);

            if (refreshBases) {
                if (objDragActive) {
                    float base = 0.f;
                    if (!FindSavedFloat(objDragBase, rb, base)) {
                        base = RBGetDrag(rb) - objDragAdd;
                        if (base < 0.f) base = 0.f;
                        objDragBase.push_back({rb, base});
                    }
                    RBSetDrag(rb, base + objDragAdd);
                }
                if (objMassActive) {
                    float base = 1.f;
                    if (!FindSavedFloat(objMassBase, rb, base)) {
                        base = RBGetMass(rb) / objMassMul;
                        if (base <= 0.0001f) base = 1.f;
                        objMassBase.push_back({rb, base});
                    }
                    RBSetMass(rb, base * objMassMul);
                }
            }
            if (kinematic) continue;

            if (wantNoGrav) {
                bool saved = false;
                for (const auto& p : objGravitySaved) {
                    if (p.first == rb) { saved = true; break; }
                }
                if (!saved) objGravitySaved.push_back({rb, RBGetUseGravity(rb)});
                if (RBGetUseGravity(rb)) RBSetUseGravity(rb, false);
                if (objLevitateOn) {
                    Vector3 v = RBGetVelocity(rb);
                    float lift = objLiftPower > 0.1f ? objLiftPower : 2.5f;
                    float wantY = 0.7f + lift * 0.45f;
                    if (v.y < wantY) RBSetVelocity(rb, Vector3(v.x, v.y + (8.f + lift * 3.f) * rd, v.z));
                }
            } else if (RBGetUseGravity(rb) && std::fabs(objGravMult - 1.f) > 0.01f) {
                float m = RBGetMass(rb);
                if (m <= 0.0001f) m = 1.f;
                RBAddForce(rb, Vector3(0.f, 9.81f * (objGravMult - 1.f) * m, 0.f), 0);
            }

            if (objSlowFactor > 0.001f || objSpeedCap < 49.9f || objAngularDamp > 0.001f || objAngularCap > 0.01f) {
                Vector3 v = RBGetVelocity(rb);
                if (objSlowFactor > 0.001f) {
                    float f = 1.f - objSlowFactor * rd;
                    if (f < 0.f) f = 0.f;
                    v = v * f;
                }
                if (objSpeedCap < 49.9f) {
                    float sp = Length(v);
                    if (sp > objSpeedCap && sp > 0.0001f) v = v * (objSpeedCap / sp);
                }
                RBSetVelocity(rb, v);
                if ((objAngularDamp > 0.001f || objAngularCap > 0.01f) && RB_set_angularVelocity.valid()) {
                    Vector3 av = RBGetAngularVelocity(rb);
                    if (objAngularDamp > 0.001f) {
                        float f = 1.f - objAngularDamp * rd;
                        if (f < 0.f) f = 0.f;
                        av = av * f;
                    }
                    if (objAngularCap > 0.01f) {
                        float asp = Length(av);
                        if (asp > objAngularCap) av = av * (objAngularCap / asp);
                    }
                    RBSetAngularVelocity(rb, av);
                }
            }
        }
    }
    if (!objGravityOff && !objLevitateOn && !objGravitySaved.empty()) {
        for (auto& p : objGravitySaved)
            if (p.first && IsAlive(p.first)) RBSetUseGravity(p.first, p.second);
        objGravitySaved.clear();
    }

    // ---- player personal gravity multiplier
    if (playerRb && IsAlive(playerRb)) {
        if (std::fabs(playerGravMult - 1.f) > 0.002f) {
            if (playerGravMult <= 0.01f) {
                if (RBGetUseGravity(playerRb)) RBSetUseGravity(playerRb, false);
                Vector3 v = RBGetVelocity(playerRb);
                if (v.y < 0.f) RBSetVelocity(playerRb, Vector3(v.x, v.y * (1.f - std::min(1.f, 8.f * rd)), v.z));
            } else {
                if (!RBGetUseGravity(playerRb)) RBSetUseGravity(playerRb, true);
                float m = RBGetMass(playerRb);
                if (m <= 0.0001f) m = 1.f;
                RBAddForce(playerRb, Vector3(0.f, 9.81f * (playerGravMult - 1.f) * m, 0.f), 0);
            }
            playerGravApplied = true;
        } else if (playerGravApplied) {
            if (!RBGetUseGravity(playerRb)) RBSetUseGravity(playerRb, true);
            playerGravApplied = false;
        }
    }
}

void Menu::BuildServerMods() {
    // ---------------- SERVER (10): universal Photon mods ----------------
    // ---------------- Net Prefabs sub-tab: scanner + network spawner ----------------
    AddMod(9, "netprefab", "Net Prefab Scanner", ModType::Toggle, [this](bool on) {
        ToggleNetPrefabScanner(on);
    }, nullptr, nullptr, {}, false, nullptr,
        "Scans every active networked prefab (PhotonView, or Unity.Netcode NetworkObject as a fallback) in the scene - the networked objects replicated to other players - and draws through-wall markers and tracers with ownership colors (green = yours, palette = others). Purely client-side overlay: it does not spawn or modify networked objects. Scans within ESP range, marks the nearest 96, and logs canonical names (suffixes like ' (2)' and '(Clone)' stripped), view IDs and ownership. Private lobbies only.");
    AddMod(9, "netprefab_list", "Net Prefabs: Scan & List", ModType::Action, nullptr, [this]() {
        NetPrefabScanNow();
    }, nullptr, {}, false, nullptr,
        "Runs an immediate net prefab scan and writes every active networked prefab's canonical name, matching prefab-pool key (when one exists), view ID, ownership and distance to the UniversalMenu log, with a notification showing the total and nearest prefab. Also refreshes the spawn target list and re-reads the Photon prefab pool.");
    if (Mod* tm = AddMod(9, "netspawn_target", "Net Spawn Target", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        NetSpawnSelectTarget(idx);
    }, {"Cube"}, false, nullptr,
        "Dropdown selector for the prefab name used by the Net Spawn actions. Click the row in VR (or pick from the dropdown in the web GUI) to choose the target; the current target is shown on the row. Real prefab-pool keys (for example 'Armory/JB_Pistol' style ids read from PhotonNetwork.PrefabPool or loaded prefab catalogs) are listed first and mapped from scanned scene names; common fallback names are only appended when no pool keys can be discovered. Use Net Spawn: Rescan Prefabs after joining a private lobby.")) {
        tm->dropdown = true;
        tm->values = {"Cube", "Sphere", "Player", "Ball", "Grenade", "Platform", "Box", "Rock"};
    }
    AddMod(9, "netspawn_rescan", "Net Spawn: Rescan Prefabs", ModType::Action, nullptr, [this]() {
        NetSpawnRefreshList();
    }, nullptr, {}, false, nullptr,
        "Re-reads the Photon prefab pool / loaded prefab catalogs, scans active networked prefabs and rebuilds the Net Spawn Target dropdown: real prefab keys first sorted alphabetically, then de-duplicated canonical scene names, and fallback names only if no pool keys exist. Keeps your current selection when it still resolves. Use this after entering a private lobby so the spawner targets prefabs that actually exist in this game.");
    // ---- v5.0 net prefab browser + selectable spawn mode + persisted presets ----
    AddMod(9, "netspawn_prev", "Net Prefab Browser: Previous", ModType::Action, nullptr, [this]() {
        NetSpawnCycleTarget(-1);
    }, nullptr, {}, false, nullptr,
        "Steps the Net Spawn Target dropdown backward by one prefab in the discovered list (wrapping around), toggles the row to the new target and reports its position.");
    AddMod(9, "netspawn_next", "Net Prefab Browser: Next", ModType::Action, nullptr, [this]() {
        NetSpawnCycleTarget(1);
    }, nullptr, {}, false, nullptr,
        "Steps the Net Spawn Target dropdown forward by one prefab in the discovered list (wrapping around), updates the row and reports its position.");
    AddMod(9, "netspawn_use", "Net Prefab Browser: Use Target", ModType::Action, nullptr, [this]() {
        NetSpawnUseTarget();
    }, nullptr, {}, false, nullptr,
        "Confirms the currently highlighted prefab in the Net Spawn Target dropdown and reports it with its index in the discovered list. Use Previous / Next (or the dropdown) first to browse.");
    AddMod(9, "netspawn_where", "Net Spawn: Position Mode", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        netSpawnWhere = idx < 0 ? 0 : (idx > 2 ? 2 : idx);
        Store::SetOne("netspawn_mode", std::to_string(netSpawnWhere) + "|" + std::to_string(netSpawnKind));
        NetSpawnSyncModeMods();
    }, {"Aim (Raycast)", "In Front (2.5m)", "At Feet"}, false, nullptr,
        "Selects where Net Spawn places the object when using Net Spawn: Use Selected Mode or saving a spawn preset: Aim raycasts from the camera and offsets 0.4m from the surface (or 3m ahead if nothing is hit); In Front places it 2.5m straight ahead; At Feet places it 0.4m above your player position.");
    AddMod(9, "netspawn_kind", "Net Spawn: Object Kind", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        netSpawnKind = idx < 0 ? 0 : (idx > 2 ? 2 : idx);
        Store::SetOne("netspawn_mode", std::to_string(netSpawnWhere) + "|" + std::to_string(netSpawnKind));
        NetSpawnSyncModeMods();
    }, {"Instantiate (Owned)", "Room Object (Master)", "Scene Object (Master)"}, false, nullptr,
        "Selects which PhotonNetwork method Net Spawn: Use Selected Mode and spawn presets call. Instantiate creates an object owned by you; Room Object and Scene Object require Master Client (scene objects persist until destroyed). Private lobbies only.");
    AddMod(9, "netspawn_go", "Net Spawn: Use Selected Mode", ModType::Action, nullptr, [this]() {
        NetSpawnAt(netSpawnWhere, netSpawnKind);
    }, nullptr, {}, true, nullptr,
        "PRIVATE LOBBY ONLY. Spawns the selected Net Spawn Target using the Position Mode and Object Kind chosen above. Room/Scene objects require Master Client. Unknown prefabs can fail or crash clients; public-lobby use risks account bans.");
    AddMod(9, "netspawn_info", "Net Spawn: Show Status", ModType::Action, nullptr, [this]() {
        NetSpawnInfo();
    }, nullptr, {}, false, nullptr,
        "Shows the current Net Spawn target and its position in the list, the selected position/object mode, and a summary of the three spawn preset slots.");
    AddMod(9, "netpreset_slot", "Spawn Preset: Active Slot", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        netPresetSlot = idx < 0 ? 0 : (idx > 2 ? 2 : idx);
        Store::SetOne("netpreset_slot", std::to_string(netPresetSlot));
        NetSpawnSyncModeMods();
        const NetSpawnPreset& p = netPresets[netPresetSlot];
        Notify("Spawn preset slot " + std::to_string(netPresetSlot + 1) + ": " +
               (p.valid ? p.target : std::string("empty")), 2.2f);
    }, {"Slot 1", "Slot 2", "Slot 3"}, false, nullptr,
        "Selects which of the three spawn preset slots Save / Load / Spawn / Clear operates on. Each slot remembers a Net Spawn target prefab plus its position mode and object kind, and is persisted on the device across restarts.");
    AddMod(9, "netpreset_save", "Spawn Preset: Save Current", ModType::Action, nullptr, [this]() {
        NetPresetSave();
    }, nullptr, {}, false, nullptr,
        "Saves the current Net Spawn Target, Position Mode and Object Kind into the active spawn preset slot on the device.");
    AddMod(9, "netpreset_load", "Spawn Preset: Load Slot", ModType::Action, nullptr, [this]() {
        NetPresetLoad();
    }, nullptr, {}, false, nullptr,
        "Restores the active slot's target into the Net Spawn Target dropdown and applies its saved Position Mode and Object Kind. If the target is missing from the current list it is re-added so it stays selectable.");
    AddMod(9, "netpreset_spawn", "Spawn Preset: Load & Spawn", ModType::Action, nullptr, [this]() {
        NetPresetSpawn();
    }, nullptr, {}, true, nullptr,
        "PRIVATE LOBBY ONLY. Loads the active preset slot (target + position mode + object kind) and immediately spawns it. Room/Scene kinds require Master Client. Unknown prefabs can fail or crash clients; public-lobby use risks account bans.");
    AddMod(9, "netpreset_clear", "Spawn Preset: Clear Slot", ModType::Action, nullptr, [this]() {
        NetPresetClear();
    }, nullptr, {}, false, nullptr,
        "Clears the active spawn preset slot and removes it from the saved store.");
    AddMod(9, "netpreset_info", "Spawn Preset: Show Slots", ModType::Action, nullptr, [this]() {
        NetPresetInfo();
    }, nullptr, {}, false, nullptr,
        "Shows the active preset slot and the saved target plus mode for all three slots.");
    AddMod(9, "netspawn_aim", "Net Spawn: At Aim (Everyone)", ModType::Action, nullptr, [this]() {
        NetSpawnAt(0, 0);
    }, nullptr, {}, true, nullptr,
        "PRIVATE LOBBY ONLY. Calls PhotonNetwork.Instantiate for the selected Net Spawn Target at your aim point (raycast hit + 0.4m, or 3m ahead when aiming at nothing) with your camera rotation, so every player in the room receives the networked object. Checks PhotonNetwork.InRoom first and reports the actual exception message on failure. The name must match a prefab in the game's Photon prefab pool/Resources. Unknown prefabs fail or can kick/crash clients; spawning objects in public lobbies risks account bans.");
    AddMod(9, "netspawn_front", "Net Spawn: In Front (Everyone)", ModType::Action, nullptr, [this]() {
        NetSpawnAt(1, 0);
    }, nullptr, {}, true, nullptr,
        "PRIVATE LOBBY ONLY. Calls PhotonNetwork.Instantiate for the selected Net Spawn Target 2.5m in front of your camera so every player in the room receives the networked object. Checks PhotonNetwork.InRoom first and reports the exception message if the prefab is not in the pool. The name must exist in the game's Photon prefab pool/Resources; unknown prefabs can fail or crash clients, and public-lobby use risks account bans.");
    AddMod(9, "netspawn_feet", "Net Spawn: At Feet (Everyone)", ModType::Action, nullptr, [this]() {
        NetSpawnAt(2, 0);
    }, nullptr, {}, true, nullptr,
        "PRIVATE LOBBY ONLY. Calls PhotonNetwork.Instantiate for the selected Net Spawn Target at your feet (+0.4m) so every player in the room receives the networked object. Checks PhotonNetwork.InRoom first and reports the exception message if the prefab is not in the pool. The name must exist in the game's Photon prefab pool/Resources; unknown prefabs can fail or crash clients, and public-lobby use risks account bans.");
    AddMod(9, "netspawn_room", "Net Spawn: Room Object (Master)", ModType::Action, nullptr, [this]() {
        NetSpawnAt(0, 1);
    }, nullptr, {}, true, nullptr,
        "PRIVATE LOBBY ONLY, master client only. Calls PhotonNetwork.InstantiateRoomObject for the selected target at your aim point; room objects belong to the room instead of your player and are cleaned up when the room is left. Pre-checks InRoom and IsMasterClient and reports the exception message on failure. Unknown prefabs can fail or crash clients, and public-lobby use risks account bans.");
    AddMod(9, "netspawn_scene", "Net Spawn: Scene Object (Master)", ModType::Action, nullptr, [this]() {
        NetSpawnAt(0, 2);
    }, nullptr, {}, true, nullptr,
        "PRIVATE LOBBY ONLY, master client only. Calls PhotonNetwork.InstantiateSceneObject for the selected target at your aim point; scene objects persist in the room scene for all players until destroyed. Pre-checks InRoom and IsMasterClient and reports the exception message on failure. Unknown prefabs can fail or crash clients, and public-lobby use risks account bans.");
    AddMod(9, "netspawn_clear", "Net Spawn: Destroy Spawned", ModType::Action, nullptr, [this]() {
        NetSpawnClear();
    }, nullptr, {}, false, nullptr,
        "Tracks every object spawned by the Net Spawn actions and destroys them through PhotonNetwork.Destroy(GameObject) so they are removed for all players in the room; tracks up to 128 objects and reports per-object failures in the log. Falls back to local UnityEngine.Object.Destroy only if the networked overload is missing. Run this before leaving a private lobby if you spawned test objects.");
    // ---------------- FG-specific synced rig mods live in the Fearing Gorilla tab ----------------
    if (isFg) {
    AddMod(fgCat, "net_color", "Rig Color (Synced)", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        ApplyNetRigPreset(idx);
    }, {"Off", "Red", "Green", "Blue", "Cyan", "Magenta", "Gold", "White"},
            false, [this](float rd) {
        (void) rd;
        if (netRainbowOn || netColorIdx <= 0) return;
        void* rig = FgRig();
        if (!rig || !fgRigCls) return;
        static const Color k[] = {{1, 1, 1, 1}, {1, .12f, .12f, 1}, {.12f, .95f, .22f, 1}, {.16f, .42f, 1, 1},
                                  {.08f, .92f, .95f, 1}, {.95f, .18f, .95f, 1}, {1, .78f, .16f, 1}, {1, 1, 1, 1}};
        int i = netColorIdx < 8 ? netColorIdx : 1;
        if (netAppliedRig != rig || std::fabs(GetInstFloat(rig, fgRigCls, "red", -99.f) - k[i].r) > 0.02f)
            ApplyNetRigColor(k[i].r, k[i].g, k[i].b);
    });
    AddMod(fgCat, "net_rainbow", "Rainbow Rig (Synced)", ModType::Toggle, [this](bool on) {
        netRainbowOn = on;
        netNextRainbow = 0.f;
        if (on) {
            CaptureNetRigBase();
            Notify("Rainbow Rig ON (synced)", 2.f);
        } else {
            if (netColorIdx > 0) ApplyNetRigPreset(netColorIdx);
            else RestoreNetRigColor();
            Notify("Rainbow Rig OFF", 1.6f);
        }
        Log("server: rainbow rig %s", on ? "ON" : "OFF");
    }, nullptr, nullptr, {}, false, [this](float rd) {
        (void) rd;
        if (!netRainbowOn || realNow < netNextRainbow) return;
        netNextRainbow = realNow + 0.09f;
        float h = std::fmod(realNow * 0.28f, 1.f);
        Color c = HSVToRGB(h, 0.95f, 1.f);
        ApplyNetRigColor(c.r, c.g, c.b);
    });
    AddMod(fgCat, "net_copylook", "Copy Look: Nearest Player", ModType::Action, nullptr, [this]() {
        CopyNearestPlayerLook();
    });
    AddMod(fgCat, "net_stripcos", "Strip Own Cosmetics (Synced)", ModType::Toggle, [this](bool on) {
        void* rig = FgRig();
        if (!rig || !fgRigCls) {
            Notify("Local Rig not found", 2.f);
            PlayUiSound(SFX_ERROR);
            return;
        }
        static const char* fields[8] = {"equippedBadge", "equippedFace", "equippedHat", "equippedHoldable",
                                        "previewBadge", "previewFace", "previewHat", "previewHoldable"};
        if (on) {
            netSavedEquipped.clear();
            for (int i = 0; i < 8; i++)
                netSavedEquipped.push_back(NetReadInstString(rig, fgRigCls, fields[i]));
            std::string nothing = "NOTHING";
            bool ok = EquipNetRigCosmetics(nothing, nothing, nothing, nothing,
                                           nothing, nothing, nothing, nothing);
            Notify(ok ? "Cosmetics stripped (synced)" : "Failed to strip cosmetics", 2.f);
            if (!ok) PlayUiSound(SFX_ERROR);
        } else {
            if (netSavedEquipped.size() == 8) {
                bool ok = EquipNetRigCosmetics(netSavedEquipped[0], netSavedEquipped[1], netSavedEquipped[2],
                                               netSavedEquipped[3], netSavedEquipped[4], netSavedEquipped[5],
                                               netSavedEquipped[6], netSavedEquipped[7]);
                Notify(ok ? "Cosmetics restored" : "Failed to restore cosmetics", 2.f);
                if (!ok) PlayUiSound(SFX_ERROR);
            } else {
                Notify("No saved cosmetics to restore", 2.f);
            }
        }
        Log("server: strip cosmetics %s", on ? "ON" : "OFF");
    });
    }
    AddMod(9, "net_antiafk", "Anti-AFK Kick (Lobby)", ModType::Toggle, [this](bool on) {
        ToggleNetAntiAfk(on);
    }, nullptr, nullptr, {}, false, [this](float rd) {
        (void) rd;
        if (netAntiAfkOn) TickNetAntiAfk();
    });
    AddMod(9, "net_info", "Server Info", ModType::Action, nullptr, [this]() {
        ShowServerInfo();
    });
    AddMod(9, "net_players", "Player List", ModType::Action, nullptr, [this]() {
        ShowPlayerList();
    });
    if (isFg) {
    AddMod(fgCat, "net_ownname", "Show Own Name", ModType::Toggle, [this](bool on) {
        void* rig = FgRig();
        if (!rig || !fgRigCls) {
            Notify("Local Rig not found (enter a game)", 2.2f);
            PlayUiSound(SFX_ERROR);
            return;
        }
        static bool base = false;
        static bool saved = false;
        if (on) {
            if (!saved) { base = GetInstBool(rig, fgRigCls, "showOwnName", false); saved = true; }
            SetInstBool(rig, fgRigCls, "showOwnName", true);
        } else if (saved) {
            SetInstBool(rig, fgRigCls, "showOwnName", base);
            saved = false;
        }
        Notify(on ? "Show Own Name ON" : "Show Own Name OFF", 1.6f);
    });
    AddMod(fgCat, "net_resetcolor", "Reset Rig Color", ModType::Action, nullptr, [this]() {
        netRainbowOn = false;
        if (auto* r = FindMod("net_rainbow")) r->enabled = false;
        if (auto* c = FindMod("net_color")) c->cycleIndex = 0;
        netColorIdx = 0;
        RestoreNetRigColor();
        Notify("Rig color reset", 2.f);
    });
    }
}

// ===========================================================================
// v3.5 Stage B: large universal mod library (BuildMoreMods)
// ===========================================================================
void Menu::BuildMoreMods() {
    auto flatFwd = [this]() -> Vector3 {
        Vector3 f = (camT && IsAlive(camT)) ? GetForward(camT) : Vector3(0, 0, 1);
        f.y = 0.f;
        if (Length(f) < 0.1f) f = Vector3(0, 0, 1);
        return Normalized(f);
    };
    auto flatRight = [this]() -> Vector3 {
        Vector3 r = (camT && IsAlive(camT)) ? GetRight(camT) : Vector3(1, 0, 0);
        r.y = 0.f;
        if (Length(r) < 0.1f) r = Vector3(1, 0, 0);
        return Normalized(r);
    };
    auto tpRel = [this](Vector3 d, const char* what) {
        if (!playerGO || !IsAlive(playerGO)) {
            Notify("No player detected - use Player > Bind", 2.f);
            PlayUiSound(SFX_ERROR);
            return;
        }
        SetPlayerPos(PlayerPos() + d);
        ZeroPlayerVelocity();
        hasLastPos = false;
        if (what && *what) Notify(what, 1.4f);
    };
    auto boostPlayer = [this](Vector3 dir, float power, bool setVel, const char* msg) {
        if (!playerGO || !IsAlive(playerGO)) {
            Notify("No player detected - use Player > Bind", 2.f);
            PlayUiSound(SFX_ERROR);
            return;
        }
        if (playerRb && IsAlive(playerRb)) {
            RBSetIsKinematic(playerRb, false);
            RBSetUseGravity(playerRb, true);
            RBWakeUp(playerRb);
            if (setVel) RBSetVelocity(playerRb, dir * power);
            else RBAddForce(playerRb, dir * power, 1);
        } else {
            SetPlayerPos(PlayerPos() + dir * (setVel ? power * 0.05f : 0.7f));
        }
        hasLastPos = false;
        if (msg) Notify(msg, 1.4f);
        Haptic(0.45f, 0.05f);
    };
    auto aimPoint = [this](float fallback) -> Vector3 {
        Ray r = input.hasRay ? input.ray : CamRay();
        RaycastHit hit{};
        if (RaycastWorld(r, hit)) return hit.point;
        return r.origin + r.direction * fallback;
    };
    auto trimFun = [this]() {
        while (funObjs.size() > 90) {
            void* old = funObjs.front();
            funObjs.erase(funObjs.begin());
            if (old && IsAlive(old)) Destroy(old);
        }
    };
    auto spawnPrim = [this, trimFun](int prim, Vector3 pos, float scale, Color c, bool grav, Vector3 vel) -> void* {
        void* go = CreatePrimitive(prim);
        if (!go) return nullptr;
        if (Obj_set_name.valid()) CallI<void>(Obj_set_name, go, NewStringRaw("IIUni_More"));
        void* t = GOTransform(go);
        if (t) {
            SetPosition(t, pos);
            SetLocalScale(t, Vector3(scale, scale, scale));
        }
        void* rend = GOGetComponent(go, cRenderer);
        if (rend) AssignCachedOverlayMaterial(rend, 1 + ((int) funObjs.size() % 15), c);
        if (cRigidbody) {
            void* rb = AddComponent(go, cRigidbody);
            if (rb) {
                RBSetMass(rb, 1.f);
                RBSetDrag(rb, 0.05f);
                RBSetUseGravity(rb, grav);
                if (Length(vel) > 0.001f) RBSetVelocity(rb, vel);
            }
        }
        funObjs.push_back(go);
        trimFun();
        return go;
    };
    auto nearbyForce = [this](Vector3 center, float radius, int mode, float power, Vector3 dir) -> int {
        if (!cRigidbody) return 0;
        int n = 0;
        for (void* rb : FindObjectsOfType(cRigidbody)) {
            if (!rb || !IsAlive(rb)) continue;
            if (playerRb && rb == playerRb) continue;
            void* go = CompGameObject(rb);
            if (!go || IsOurObject(go) || IsPlayerObject(go)) continue;
            Vector3 p = RBGetPosition(rb);
            Vector3 d = p - center;
            float dist = Length(d);
            if (dist > radius) continue;
            if (mode == 6) {
                RBSetVelocity(rb, Vector3(0, 0, 0));
                if (RB_set_angularVelocity.valid()) RBSetAngularVelocity(rb, Vector3(0, 0, 0));
                if (++n >= 60) break;
                continue;
            }
            if (RBGetIsKinematic(rb)) continue;
            RBSetIsKinematic(rb, false);
            RBWakeUp(rb);
            Vector3 nd = dist > 0.05f ? d / dist : Vector3(0, 1, 0);
            Vector3 inDir = Normalized(center - p);
            if (mode == 0) RBAddForce(rb, nd * power, 1);
            else if (mode == 1) RBAddForce(rb, inDir * power, 1);
            else if (mode == 2) RBAddForce(rb, Vector3(0, power, 0), 1);
            else if (mode == 3) RBAddForce(rb, Vector3(0, -power, 0), 1);
            else if (mode == 4) {
                float a = (float) ((tickCount * 53 + n * 97) % 360) * 0.0174533f;
                RBAddForce(rb, Vector3(std::cos(a) * power, std::sin(a * 1.7f) * power, std::sin(a) * power), 1);
            } else if (mode == 5) {
                Vector3 tang(-nd.z, 0.f, nd.x);
                RBAddForce(rb, tang * power + Vector3(0, power * 0.25f, 0), 1);
            } else if (mode == 7) RBAddForce(rb, inDir * power * 1.5f, 1);
            else if (mode == 8) RBAddForce(rb, dir * power, 1);
            else if (mode == 9) RBAddForce(rb, Normalized(nd * 0.4f + Vector3(0, 0.8f, 0)) * power, 1);
            if (++n >= 60) break;
        }
        return n;
    };
    auto gunSpawnShape = [this, spawnPrim](int prim, float scale, const char* name) {
        Ray r = input.hasRay ? input.ray : CamRay();
        RaycastHit hit{};
        Vector3 p;
        if (RaycastWorld(r, hit)) p = hit.point + hit.normal * (0.35f * scale);
        else p = r.origin + r.direction * 4.f;
        float fs = funSpawnScale > 0.05f ? funSpawnScale : 1.f;
        Color c = HSVToRGB((float) ((tickCount * 37 + prim * 53 + 17) % 360) / 360.f, 0.9f, 1.f);
        void* go = spawnPrim(prim, p, scale * fs, c, true, Vector3(0, 0, 0));
        Notify(go ? (std::string("Spawned ") + name) : std::string("Spawn failed"), 1.4f);
    };

    // ======================= MAIN (0) — 7 extra =======================
    AddMod(0, "prevtheme", "Previous Theme", ModType::Action, nullptr, [this]() {
        int t = (themeIdx - 1 + THEME_COUNT) % THEME_COUNT;
        if (auto* m = FindMod("theme")) m->cycleIndex = t;
        ApplyTheme(t);
        Notify("Theme index " + std::to_string(t + 1), 1.4f);
    });
    AddMod(0, "nextstyle", "Next Menu Style", ModType::Action, nullptr, [this]() {
        int n = (uiStyleIdx + 1) % UI_STYLE_COUNT;
        if (auto* m = FindMod("uistyle")) m->cycleIndex = n;
        ApplyUiStyle(n);
        Notify("Menu style changed", 1.4f);
    });
    AddMod(0, "prevstyle", "Previous Menu Style", ModType::Action, nullptr, [this]() {
        int n = (uiStyleIdx - 1 + UI_STYLE_COUNT) % UI_STYLE_COUNT;
        if (auto* m = FindMod("uistyle")) m->cycleIndex = n;
        ApplyUiStyle(n);
        Notify("Menu style changed", 1.4f);
    });
    AddMod(0, "randtheme", "Random Theme", ModType::Action, nullptr, [this]() {
        int t = (int) ((tickCount * 7 + (int) (realNow * 13.f) + 3) % THEME_COUNT);
        if (t < 0) t += THEME_COUNT;
        if (auto* m = FindMod("theme")) m->cycleIndex = t;
        ApplyTheme(t);
        Notify("Random theme applied", 1.4f);
    });
    AddMod(0, "autotheme", "Auto-Cycle Theme", ModType::Toggle, [this](bool on) {
        Notify(on ? "Auto theme cycling ON" : "Auto theme cycling OFF", 1.4f);
    }, nullptr, nullptr, {}, false, [this](float) {
        static float nextAt = 0.f;
        if (realNow < nextAt) return;
        nextAt = realNow + 1.6f;
        int t = (themeIdx + 1) % THEME_COUNT;
        if (auto* m = FindMod("theme")) m->cycleIndex = t;
        ApplyTheme(t);
    });
    AddMod(0, "unstuck", "Unstuck (+0.6m)", ModType::Action, nullptr, [this, tpRel]() {
        if (!playerGO || !IsAlive(playerGO)) { Notify("No player detected", 2.f); return; }
        SetPlayerPos(PlayerPos() + Vector3(0, 0.6f, 0));
        ZeroPlayerVelocity();
        hasLastPos = false;
        Notify("Unstuck: lifted 0.6m", 1.4f);
    });
    AddMod(0, "gameinfo", "Game / Unity Info", ModType::Action, nullptr, [this]() {
        std::string gn = isGt ? "Gorilla Tag" : (isFg ? "Fearing Gorilla" :
                         (isAc ? "Animal Company" : (isTdib ? "The Day It Began" :
                         (isDumb ? "Dumb Fun Sandbox" : (isKord ? "Kord" : "Universal (generic fallback)")))));
        Notify(productName + "  |  Unity " + unityVer + "  |  " + gn, 4.f);
    });

    // ======================= MOVEMENT (1) — 39 extra =======================
    AddSlider(1, "launchpower", "Launch Power Multiplier", 0.25f, 3.f, 0.05f, 1.f, [this](float v) {
        launchPowerMult = v;
    }, "x", 2);
    AddSlider(1, "autowalkspeed", "Auto-Walk Speed", 0.5f, 12.f, 0.5f, 3.f, [this](float v) {
        autoWalkSpeed = v;
    }, " m/s", 1);
    AddSlider(1, "autojumpforce", "Auto-Jump Force", 2.f, 20.f, 0.5f, 7.f, [this](float v) {
        autoJumpForce = v;
    }, "", 1);
    AddSlider(1, "spinplayerspeed", "Spin Speed", 10.f, 360.f, 5.f, 90.f, [this](float v) {
        spinPlayerSpeed = v;
    }, " deg/s", 0);
    AddSlider(1, "fastfallmult", "Fast Fall Multiplier", 1.f, 3.f, 0.05f, 1.35f, [this](float v) {
        fastFallMult = v;
    }, "x", 2);
    AddSlider(1, "playergravscale", "Player Gravity Scale", 0.f, 3.f, 0.1f, 1.f, [this](float v) {
        playerGravMult = v;
    }, "g", 1);

    AddMod(1, "autowalk", "Auto-Walk Forward", ModType::Toggle, [this](bool on) {
        hasLastPos = false;
        Notify(on ? "Auto-walk ON" : "Auto-walk OFF", 1.4f);
    }, nullptr, nullptr, {}, false, [this, flatFwd](float rd) {
        if (!playerGO || !IsAlive(playerGO)) return;
        SetPlayerPos(PlayerPos() + flatFwd() * (autoWalkSpeed * rd));
        hasLastPos = false;
    });
    AddMod(1, "autojump", "Auto-Jump", ModType::Toggle, [this](bool on) {
        Notify(on ? "Auto-jump ON" : "Auto-jump OFF", 1.4f);
    }, nullptr, nullptr, {}, false, [this](float) {
        if (!playerRb || !IsAlive(playerRb)) return;
        static float nextAt = 0.f;
        if (realNow < nextAt) return;
        nextAt = realNow + 0.9f;
        RBSetIsKinematic(playerRb, false);
        RBSetUseGravity(playerRb, true);
        RBWakeUp(playerRb);
        Vector3 v = RBGetVelocity(playerRb);
        RBSetVelocity(playerRb, Vector3(v.x, autoJumpForce, v.z));
    });
    AddMod(1, "spinplayer", "Spin Player Body", ModType::Toggle, [this](bool on) {
        Notify(on ? "Player spin ON" : "Player spin OFF", 1.4f);
    }, nullptr, nullptr, {}, false, [this](float rd) {
        if (!playerT || !IsAlive(playerT)) return;
        SetRotation(playerT, Mul(Euler(0.f, spinPlayerSpeed * rd, 0.f), GetRotation(playerT)));
    });
    AddMod(1, "fastfall", "Fast Fall", ModType::Toggle, [this](bool on) {
        Notify(on ? "Fast fall ON" : "Fast fall OFF", 1.4f);
    }, nullptr, nullptr, {}, false, [this](float rd) {
        if (!playerRb || !IsAlive(playerRb)) return;
        Vector3 v = RBGetVelocity(playerRb);
        if (v.y < -2.f) {
            float m = fastFallMult > 1.f ? fastFallMult : 1.35f;
            float nv = v.y * std::pow(m, rd * 8.f);
            if (nv < -45.f) nv = -45.f;
            RBSetVelocity(playerRb, Vector3(v.x, nv, v.z));
        }
    });

    // Directional teleports (15)
    AddMod(1, "u1m", "Teleport Up +1m", ModType::Action, nullptr, [this, tpRel]() { tpRel(Vector3(0, 1.f, 0), "Up 1m"); });
    AddMod(1, "u25m", "Teleport Up +25m", ModType::Action, nullptr, [this, tpRel]() { tpRel(Vector3(0, 25.f, 0), "Up 25m"); });
    AddMod(1, "u50m", "Teleport Up +50m", ModType::Action, nullptr, [this, tpRel]() { tpRel(Vector3(0, 50.f, 0), "Up 50m"); });
    AddMod(1, "u100m", "Teleport Up +100m", ModType::Action, nullptr, [this, tpRel]() { tpRel(Vector3(0, 100.f, 0), "Up 100m"); });
    AddMod(1, "d1m", "Teleport Down -1m", ModType::Action, nullptr, [this, tpRel]() { tpRel(Vector3(0, -1.f, 0), "Down 1m"); });
    AddMod(1, "d10m", "Teleport Down -10m", ModType::Action, nullptr, [this, tpRel]() { tpRel(Vector3(0, -10.f, 0), "Down 10m"); });
    AddMod(1, "d25m", "Teleport Down -25m", ModType::Action, nullptr, [this, tpRel]() { tpRel(Vector3(0, -25.f, 0), "Down 25m"); });
    AddMod(1, "f1m", "Teleport Forward +1m", ModType::Action, nullptr, [this, tpRel, flatFwd]() { tpRel(flatFwd() * 1.f, "Forward 1m"); });
    AddMod(1, "f10m", "Teleport Forward +10m", ModType::Action, nullptr, [this, tpRel, flatFwd]() { tpRel(flatFwd() * 10.f, "Forward 10m"); });
    AddMod(1, "f20m", "Teleport Forward +20m", ModType::Action, nullptr, [this, tpRel, flatFwd]() { tpRel(flatFwd() * 20.f, "Forward 20m"); });
    AddMod(1, "b3m", "Teleport Back -3m", ModType::Action, nullptr, [this, tpRel, flatFwd]() { tpRel(flatFwd() * -3.f, "Back 3m"); });
    AddMod(1, "b5m", "Teleport Back -5m", ModType::Action, nullptr, [this, tpRel, flatFwd]() { tpRel(flatFwd() * -5.f, "Back 5m"); });
    AddMod(1, "l3m", "Strafe Left 3m", ModType::Action, nullptr, [this, tpRel, flatRight]() { tpRel(flatRight() * -3.f, "Left 3m"); });
    AddMod(1, "r3m", "Strafe Right 3m", ModType::Action, nullptr, [this, tpRel, flatRight]() { tpRel(flatRight() * 3.f, "Right 3m"); });
    AddMod(1, "tporigin", "Teleport to Origin", ModType::Action, nullptr, [this]() {
        if (!playerGO || !IsAlive(playerGO)) { Notify("No player detected", 2.f); return; }
        SetPlayerPos(Vector3(0.f, 3.f, 0.f));
        ZeroPlayerVelocity();
        hasLastPos = false;
        Notify("Teleported to origin (0, 3, 0)", 1.6f);
    });
    AddMod(1, "tpnorth", "World North (+Z) 5m", ModType::Action, nullptr, [this, tpRel]() { tpRel(Vector3(0, 0, 5), "+Z 5m"); });
    AddMod(1, "tpsouth", "World South (-Z) 5m", ModType::Action, nullptr, [this, tpRel]() { tpRel(Vector3(0, 0, -5), "-Z 5m"); });
    AddMod(1, "tpeast", "World East (+X) 5m", ModType::Action, nullptr, [this, tpRel]() { tpRel(Vector3(5, 0, 0), "+X 5m"); });
    AddMod(1, "tpwest", "World West (-X) 5m", ModType::Action, nullptr, [this, tpRel]() { tpRel(Vector3(-5, 0, 0), "-X 5m"); });
    AddMod(1, "savepos2", "Save Position (Slot 2)", ModType::Action, nullptr, [this]() {
        if (!playerGO || !IsAlive(playerGO)) { Notify("No player detected", 2.f); return; }
        savedPos2 = PlayerPos();
        hasSavedPos2 = true;
        Notify("Saved position slot 2", 1.5f);
    });
    AddMod(1, "loadpos2", "Load Position (Slot 2)", ModType::Action, nullptr, [this]() {
        if (!hasSavedPos2) { Notify("Slot 2 empty", 2.f); return; }
        if (!playerGO || !IsAlive(playerGO)) { Notify("No player detected", 2.f); return; }
        SetPlayerPos(savedPos2);
        ZeroPlayerVelocity();
        hasLastPos = false;
        Notify("Loaded position slot 2", 1.5f);
    });
    AddMod(1, "savepos3", "Save Position (Slot 3)", ModType::Action, nullptr, [this]() {
        if (!playerGO || !IsAlive(playerGO)) { Notify("No player detected", 2.f); return; }
        savedPos3 = PlayerPos();
        hasSavedPos3 = true;
        Notify("Saved position slot 3", 1.5f);
    });
    AddMod(1, "loadpos3", "Load Position (Slot 3)", ModType::Action, nullptr, [this]() {
        if (!hasSavedPos3) { Notify("Slot 3 empty", 2.f); return; }
        if (!playerGO || !IsAlive(playerGO)) { Notify("No player detected", 2.f); return; }
        SetPlayerPos(savedPos3);
        ZeroPlayerVelocity();
        hasLastPos = false;
        Notify("Loaded position slot 3", 1.5f);
    });
    // ======================= PLAYER (2) — 17 extra =======================
    AddSlider(2, "playerscaleslider", "Player Size Slider", 0.25f, 3.f, 0.05f, 1.f, [this](float v) {
        if (auto* u = FindMod("unisize")) u->sliderVal = v;
        ApplyUniversalSize(v);
    }, "x", 2, "Continuous universal player scale (0.25x-3x). GT uses native scaleMultiplier, FG uses size, and any other Unity game scales the bound player root transform; 1x restores the original scale.");
    AddMod(2, "pscalereset", "Reset Player Scale", ModType::Action, nullptr, [this]() {
        if (auto* m = FindMod("pscale")) m->cycleIndex = 0;
        if (auto* s = FindMod("playerscaleslider")) s->sliderVal = 1.f;
        if (auto* u = FindMod("unisize")) u->sliderVal = 1.f;
        if (auto* p = FindMod("unisize_preset")) p->cycleIndex = 0;
        ApplyUniversalSize(1.f);
        Notify("Player scale reset", 1.5f);
    }, nullptr, {}, false, nullptr,
        "Resets Player Size, Player Size Slider, Universal Size and Size Preset to 1x and restores the original player scale (native field or root transform).");
    AddMod(2, "boostup", "Boost Self Up", ModType::Action, nullptr, [this, boostPlayer]() {
        boostPlayer(Vector3(0, 1, 0), 22.f * launchPowerMult, true, "Boosted up");
    });
    AddMod(2, "boostfwd", "Boost Self Forward", ModType::Action, nullptr, [this, boostPlayer, flatFwd]() {
        boostPlayer(flatFwd() + Vector3(0, 0.25f, 0), 20.f * launchPowerMult, true, "Boosted forward");
    });
    AddMod(2, "boostback", "Boost Self Back", ModType::Action, nullptr, [this, boostPlayer, flatFwd]() {
        boostPlayer(flatFwd() * -1.f + Vector3(0, 0.25f, 0), 20.f * launchPowerMult, true, "Boosted back");
    });
    AddMod(2, "boostleft", "Boost Self Left", ModType::Action, nullptr, [this, boostPlayer, flatRight]() {
        boostPlayer(flatRight() * -1.f + Vector3(0, 0.2f, 0), 18.f * launchPowerMult, true, "Boosted left");
    });
    AddMod(2, "boostright", "Boost Self Right", ModType::Action, nullptr, [this, boostPlayer, flatRight]() {
        boostPlayer(flatRight() + Vector3(0, 0.2f, 0), 18.f * launchPowerMult, true, "Boosted right");
    });
    AddMod(2, "booststop", "Stop Self Motion", ModType::Action, nullptr, [this]() {
        ZeroPlayerVelocity();
        if (playerRb && IsAlive(playerRb)) {
            RBSetVelocity(playerRb, Vector3(0, 0, 0));
            if (RB_set_angularVelocity.valid()) RBSetAngularVelocity(playerRb, Vector3(0, 0, 0));
        }
        hasLastPos = false;
        Notify("Motion stopped", 1.4f);
    });
    AddMod(2, "autorebind", "Auto-Rebind Player", ModType::Toggle, [this](bool on) {
        Notify(on ? "Auto-rebind ON" : "Auto-rebind OFF", 1.4f);
    }, nullptr, nullptr, {}, false, [this](float) {
        static float nextAt = 0.f;
        if (realNow < nextAt) return;
        nextAt = realNow + 1.5f;
        if (!playerGO || !IsAlive(playerGO)) {
            manualPlayer = false;
            EnsurePlayer(true);
        }
    });
    AddMod(2, "autorespawn", "Auto-Respawn (Fall Guard)", ModType::Toggle, [this](bool on) {
        Notify(on ? "Fall guard ON" : "Fall guard OFF", 1.4f);
    }, nullptr, nullptr, {}, false, [this](float) {
        if (!playerGO || !IsAlive(playerGO)) return;
        Vector3 p = PlayerPos();
        if (p.y < -40.f) {
            Vector3 dest = (hasLastPos && lastPlayerPos.y > -20.f) ? lastPlayerPos + Vector3(0, 1.5f, 0) : Vector3(0, 8.f, 0);
            SetPlayerPos(dest);
            ZeroPlayerVelocity();
            hasLastPos = false;
            Notify("Fall guard: respawned", 1.8f);
        }
    });
    AddMod(2, "spinlocalrig", "Spin Local Rig", ModType::Toggle, [this](bool on) {
        Notify(on ? "Local rig spin ON" : "Local rig spin OFF", 1.4f);
    }, nullptr, nullptr, {}, false, [this](float rd) {
        void* rigGo = nullptr;
        if (isGt) rigGo = gtRigGo;
        else if (isFg) {
            void* r = FgRig();
            rigGo = r ? CompGameObject(r) : nullptr;
        }
        if (!rigGo || !IsAlive(rigGo)) return;
        void* t = GOTransform(rigGo);
        if (t) SetRotation(t, Mul(Euler(0.f, spinPlayerSpeed * rd, 0.f), GetRotation(t)));
    });

    // ======================= GUN (3) — 29 extra =======================
    AddSlider(3, "gunscalestep", "Gun: Scale Step", 1.05f, 2.f, 0.05f, 1.25f, [this](float v) {
        gunScaleStep = v;
    }, "x", 2);
    AddSlider(3, "gunspinpower", "Gun: Spin Power", 1.f, 20.f, 0.5f, 6.f, [this](float v) {
        gunSpinPower = v;
    }, "", 1);
    AddSlider(3, "gunpushforce", "Gun: Push / Pull Speed", 5.f, 40.f, 1.f, 15.f, [this](float v) {
        gunPushForce = v;
    }, " m/s", 0);
    AddSlider(3, "gundupecount", "Gun: Duplicate Count", 1.f, 8.f, 1.f, 1.f, [this](float v) {
        gunDupeCount = (int) (v + 0.5f);
    }, "", 0);
    AddMod(3, "gunspin", "Gun: Spin Object", ModType::Toggle, [this](bool on) { gunSpin = on; });
    AddMod(3, "gunpull", "Gun: Pull Object", ModType::Toggle, [this](bool on) { gunPull = on; });
    AddMod(3, "gunpush", "Gun: Push Object", ModType::Toggle, [this](bool on) { gunPush = on; });
    AddMod(3, "gununfreeze", "Gun: Unfreeze Object", ModType::Toggle, [this](bool on) { gunUnfreeze = on; });
    AddMod(3, "gunanchor", "Gun: Anchor Object", ModType::Toggle, [this](bool on) { gunAnchor = on; });
    AddMod(3, "gunflip", "Gun: Mirror Object", ModType::Toggle, [this](bool on) { gunFlip = on; });
    AddMod(3, "gunlevitate", "Gun: Levitate Object", ModType::Toggle, [this](bool on) { gunLevitate = on; });
    AddMod(3, "gunresetvel", "Gun: Stop Object", ModType::Toggle, [this](bool on) { gunResetVel = on; });
    AddMod(3, "gunmassless", "Gun: Feather Weight", ModType::Toggle, [this](bool on) { gunMassless = on; });
    AddMod(3, "gunrotate", "Gun: Rotate 90°", ModType::Toggle, [this](bool on) { gunRotate = on; });
    AddMod(3, "gunspark", "Gun: Spark Burst", ModType::Toggle, [this](bool on) { gunSpark = on; });
    AddMod(3, "gunvibrate", "Gun: Vibrate Object", ModType::Toggle, [this](bool on) { gunVibrate = on; });
    AddMod(3, "gunshock", "Gun: Shockwave at Hit", ModType::Toggle, [this](bool on) { gunShock = on; });
    AddMod(3, "gunimplode", "Gun: Implode at Hit", ModType::Toggle, [this](bool on) { gunImplode = on; });
    AddMod(3, "guntrap", "Gun: Freeze Area", ModType::Toggle, [this](bool on) { gunTrap = on; });
    AddMod(3, "gunsmite", "Gun: Smite Object", ModType::Toggle, [this](bool on) { gunSmite = on; });

    AddMod(3, "gspawn_sphere", "Gun: Spawn Sphere", ModType::Action, nullptr, [this, gunSpawnShape]() { gunSpawnShape(0, 0.35f, "sphere"); });
    AddMod(3, "gspawn_capsule", "Gun: Spawn Capsule", ModType::Action, nullptr, [this, gunSpawnShape]() { gunSpawnShape(1, 0.35f, "capsule"); });
    AddMod(3, "gspawn_cyl", "Gun: Spawn Cylinder", ModType::Action, nullptr, [this, gunSpawnShape]() { gunSpawnShape(2, 0.35f, "cylinder"); });
    AddMod(3, "gspawn_cube", "Gun: Spawn Cube at Aim", ModType::Action, nullptr, [this, gunSpawnShape]() { gunSpawnShape(3, 0.35f, "cube"); });
    AddMod(3, "gspawn_plane", "Gun: Spawn Plane", ModType::Action, nullptr, [this, gunSpawnShape]() { gunSpawnShape(4, 0.5f, "plane"); });
    AddMod(3, "gspawn_quad", "Gun: Spawn Quad", ModType::Action, nullptr, [this, gunSpawnShape]() { gunSpawnShape(5, 0.5f, "quad"); });
    AddMod(3, "gspawn_row", "Gun: Spawn Cube Row", ModType::Action, nullptr, [this, spawnPrim, aimPoint, flatRight]() {
        Vector3 base = aimPoint(4.f);
        for (int i = 0; i < 4; i++) {
            Color c = HSVToRGB((float) ((tickCount * 23 + i * 41) % 360) / 360.f, 0.9f, 1.f);
            spawnPrim(3, base + flatRight() * ((float) i - 1.5f) * 0.55f + Vector3(0, 0.3f, 0), 0.32f, c, true, Vector3(0, 0, 0));
        }
        Notify("Cube row spawned", 1.4f);
    });
    AddMod(3, "gspawn_pillar", "Gun: Spawn Cube Stack", ModType::Action, nullptr, [this, spawnPrim, aimPoint]() {
        Vector3 base = aimPoint(4.f);
        for (int i = 0; i < 4; i++) {
            Color c = HSVToRGB((float) ((tickCount * 19 + i * 29) % 360) / 360.f, 0.85f, 1.f);
            spawnPrim(3, base + Vector3(0, 0.32f + (float) i * 0.52f, 0), 0.32f, c, true, Vector3(0, 0, 0));
        }
        Notify("Cube stack spawned", 1.4f);
    });
    AddMod(3, "gspawn_clear", "Gun: Clear Spawned Objects", ModType::Action, nullptr, [this]() {
        ClearSpawned();
        Notify("Spawned gun objects cleared", 1.4f);
    });

    // ======================= VISUALS (4) — 32 extra =======================
    auto applyAmbientRgb = [this]() {
        if (!ambientRgbOn) {
            savedAmbientLightColor = RS_get_ambientLight.valid() ? CallS<Color>(RS_get_ambientLight) : Color(0.212f, 0.227f, 0.259f, 1.f);
            ambientRgbOn = true;
        }
        if (RS_set_ambientLight.valid()) CallS<void>(RS_set_ambientLight, Color(ambR, ambG, ambB, 1.f));
    };
    auto applyFogRgb = [this]() {
        if (!fogRgbOn) {
            savedFogColor = RS_get_fogColor.valid() ? CallS<Color>(RS_get_fogColor) : Color(0.5f, 0.5f, 0.5f, 1.f);
            fogRgbOn = true;
        }
        if (RS_set_fogColor.valid()) CallS<void>(RS_set_fogColor, Color(fogR, fogG, fogB, 1.f));
    };
    auto applyLightTint = [this]() {
        if (!lightTintOn) {
            if (cLight && Light_get_color.valid()) {
                for (void* l : FindObjectsOfType(cLight)) {
                    if (!l || !IsAlive(l)) continue;
                    lightBaseColor.push_back({l, CallI<Color>(Light_get_color, l)});
                    if (lightBaseColor.size() >= 128) break;
                }
            }
            lightTintOn = true;
        }
        if (Light_set_color.valid()) {
            for (auto& p : lightBaseColor) {
                if (!p.first || !IsAlive(p.first)) continue;
                Color c = p.second;
                CallI<void>(Light_set_color, p.first, Color(c.r * lightTintR, c.g * lightTintG, c.b * lightTintB, c.a));
            }
        }
    };

    AddSlider(4, "ambr", "Ambient Red", 0.f, 1.f, 0.02f, 0.212f, [this, applyAmbientRgb](float v) {
        ambR = v;
        applyAmbientRgb();
    }, "", 2);
    AddSlider(4, "ambg", "Ambient Green", 0.f, 1.f, 0.02f, 0.227f, [this, applyAmbientRgb](float v) {
        ambG = v;
        applyAmbientRgb();
    }, "", 2);
    AddSlider(4, "ambb", "Ambient Blue", 0.f, 1.f, 0.02f, 0.259f, [this, applyAmbientRgb](float v) {
        ambB = v;
        applyAmbientRgb();
    }, "", 2);
    AddSlider(4, "fogr", "Fog Red", 0.f, 1.f, 0.02f, 0.5f, [this, applyFogRgb](float v) {
        fogR = v;
        applyFogRgb();
    }, "", 2);
    AddSlider(4, "fogg", "Fog Green", 0.f, 1.f, 0.02f, 0.5f, [this, applyFogRgb](float v) {
        fogG = v;
        applyFogRgb();
    }, "", 2);
    AddSlider(4, "fogb", "Fog Blue", 0.f, 1.f, 0.02f, 0.5f, [this, applyFogRgb](float v) {
        fogB = v;
        applyFogRgb();
    }, "", 2);
    AddSlider(4, "reflectionslider", "Reflection Intensity Slider", 0.f, 3.f, 0.05f, 1.f, [this](float v) {
        if (!RS_set_reflectionIntensity.valid()) return;
        if (std::fabs(v - 1.f) < 0.005f) {
            if (reflectionSliderOn) {
                CallS<void>(RS_set_reflectionIntensity, savedReflectionVal);
                reflectionSliderOn = false;
            }
            return;
        }
        if (!reflectionSliderOn) {
            savedReflectionVal = RS_get_reflectionIntensity.valid() ? CallS<float>(RS_get_reflectionIntensity) : 1.f;
            reflectionSliderOn = true;
        }
        reflectionSliderVal = v;
        CallS<void>(RS_set_reflectionIntensity, v);
    }, "x", 2);
    AddSlider(4, "lightrangeslider", "Light Range Multiplier", 0.25f, 4.f, 0.05f, 1.f, [this](float v) {
        if (!Light_set_range.valid()) return;
        if (std::fabs(v - 1.f) < 0.01f) {
            if (lightRangeSliderOn) {
                for (auto& p : lightBaseRange)
                    if (p.first && IsAlive(p.first)) CallI<void>(Light_set_range, p.first, p.second);
                lightBaseRange.clear();
                lightRangeSliderOn = false;
            }
            return;
        }
        if (!lightRangeSliderOn) {
            if (cLight) {
                for (void* l : FindObjectsOfType(cLight)) {
                    if (!l || !IsAlive(l)) continue;
                    float base = Light_get_range.valid() ? CallI<float>(Light_get_range, l) : 10.f;
                    lightBaseRange.push_back({l, base});
                    if (lightBaseRange.size() >= 128) break;
                }
            }
            lightRangeSliderOn = true;
        }
        for (auto& p : lightBaseRange)
            if (p.first && IsAlive(p.first)) CallI<void>(Light_set_range, p.first, p.second * v);
    }, "x", 2);
    AddSlider(4, "lightr", "Light Tint Red", 0.f, 1.f, 0.05f, 1.f, [this, applyLightTint](float v) {
        lightTintR = v;
        applyLightTint();
    }, "", 2);
    AddSlider(4, "lightg", "Light Tint Green", 0.f, 1.f, 0.05f, 1.f, [this, applyLightTint](float v) {
        lightTintG = v;
        applyLightTint();
    }, "", 2);
    AddSlider(4, "lightb", "Light Tint Blue", 0.f, 1.f, 0.05f, 1.f, [this, applyLightTint](float v) {
        lightTintB = v;
        applyLightTint();
    }, "", 2);
    AddSlider(4, "esptracerwidth", "ESP Tracer Width", 0.004f, 0.12f, 0.004f, 0.02f, [this](float v) {
        tracerWidth = v;
    }, "m", 3);

    AddMod(4, "urpmainshadow", "URP: Main Shadows Off", ModType::Toggle, [this](bool on) {
        static bool saved = false, base = true;
        if (!URP_set_supportsMainLightShadows.valid()) { Notify("URP main shadows unavailable", 2.f); return; }
        if (on) {
            if (!saved) { URPGetBool(URP_get_supportsMainLightShadows, base); saved = true; }
            URPSetBool(URP_set_supportsMainLightShadows, false);
        } else if (saved) {
            URPSetBool(URP_set_supportsMainLightShadows, base);
            saved = false;
        }
    });
    AddMod(4, "urpaddshadow", "URP: Additional Shadows Off", ModType::Toggle, [this](bool on) {
        static bool saved = false, base = false;
        if (!URP_set_supportsAdditionalLightShadows.valid()) { Notify("URP additional shadows unavailable", 2.f); return; }
        if (on) {
            if (!saved) { URPGetBool(URP_get_supportsAdditionalLightShadows, base); saved = true; }
            URPSetBool(URP_set_supportsAdditionalLightShadows, false);
        } else if (saved) {
            URPSetBool(URP_set_supportsAdditionalLightShadows, base);
            saved = false;
        }
    });
    AddMod(4, "hdrmode", "URP: HDR Boost", ModType::Toggle, [this](bool on) {
        static bool saved = false, base = true;
        if (!URP_set_supportsHDR.valid()) { Notify("URP HDR unavailable", 2.f); return; }
        if (on) {
            if (!saved) { URPGetBool(URP_get_supportsHDR, base); saved = true; }
            URPSetBool(URP_set_supportsHDR, true);
        } else if (saved) {
            URPSetBool(URP_set_supportsHDR, base);
            saved = false;
        }
    });
    AddMod(4, "shadowcascades", "URP: Shadow Cascades", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static bool saved = false;
        static int base = 1;
        if (!URP_set_shadowCascadeCount.valid()) return;
        if (!saved) { if (!URPGetInt(URP_get_shadowCascadeCount, base)) base = 1; saved = true; }
        static const int k[] = {1, 2, 3, 4};
        URPSetInt(URP_set_shadowCascadeCount, idx <= 0 ? base : k[std::min(idx - 1, 3)]);
    }, {"Default", "1", "2", "3", "4"});
    AddMod(4, "mainlightmode", "URP: Main Light Mode", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static bool saved = false;
        static int base = 2;
        if (!URP_set_mainLightRenderingMode.valid()) return;
        if (!saved) { if (!URPGetInt(URP_get_mainLightRenderingMode, base)) base = 2; saved = true; }
        static const int k[] = {0, 1, 2};
        URPSetInt(URP_set_mainLightRenderingMode, idx <= 0 ? base : k[std::min(idx - 1, 2)]);
    }, {"Default", "Disabled", "Per Vertex", "Per Pixel"});
    AddMod(4, "addlightmode", "URP: Additional Light Mode", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static bool saved = false;
        static int base = 1;
        if (!URP_set_additionalLightsRenderingMode.valid()) return;
        if (!saved) { if (!URPGetInt(URP_get_additionalLightsRenderingMode, base)) base = 1; saved = true; }
        static const int k[] = {0, 1, 2};
        URPSetInt(URP_set_additionalLightsRenderingMode, idx <= 0 ? base : k[std::min(idx - 1, 2)]);
    }, {"Default", "Disabled", "Per Vertex", "Per Pixel"});
    AddMod(4, "mastertex", "Texture Quality Cap", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static bool saved = false;
        static int base = 0;
        if (!QS_set_masterTextureLimit.valid()) return;
        if (!saved) {
            base = QS_get_masterTextureLimit.valid() ? CallS<int>(QS_get_masterTextureLimit) : 0;
            saved = true;
        }
        static const int k[] = {0, 1, 2, 3};
        CallS<void>(QS_set_masterTextureLimit, idx <= 0 ? base : k[std::min(idx - 1, 3)]);
    }, {"Default", "Half", "Quarter", "Eighth"});
    AddMod(4, "shadowquality", "Shadow Quality (QS)", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static bool saved = false;
        static int base = 2;
        if (!QS_set_shadows.valid()) return;
        if (!saved) { base = QS_get_shadows.valid() ? CallS<int>(QS_get_shadows) : 2; saved = true; }
        static const int k[] = {2, 1, 0};
        CallS<void>(QS_set_shadows, idx <= 0 ? base : k[std::min(idx - 1, 2)]);
    }, {"Default", "All", "Hard Only", "Disable"});
    AddMod(4, "skinning", "Skin Weights Quality", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static bool saved = false;
        static int base = 2;
        if (!QS_set_skinWeights.valid()) return;
        if (!saved) { base = QS_get_skinWeights.valid() ? CallS<int>(QS_get_skinWeights) : 2; saved = true; }
        static const int k[] = {1, 2, 4};
        CallS<void>(QS_set_skinWeights, idx <= 0 ? base : k[std::min(idx - 1, 2)]);
    }, {"Default", "1 Bone", "2 Bones", "4 Bones"});
    AddMod(4, "vsynccycle", "VSync Mode", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static bool saved = false;
        static int base = 0;
        if (!saved) { base = QSGetVSync(); saved = true; }
        static const int k[] = {0, 1, 2};
        QSSetVSync(idx <= 0 ? base : k[std::min(idx - 1, 2)]);
    }, {"Base", "Off", "On", "Double"});
    struct LightFxState {
        std::vector<std::pair<void*, float>> bases;
        float nextAt = 0.f;
    };
    auto pulseState = std::make_shared<LightFxState>();
    auto flickerState = std::make_shared<LightFxState>();
    auto discoBases = std::make_shared<std::vector<std::pair<void*, Color>>>();
    AddMod(4, "lightpulse", "Light Pulse", ModType::Toggle, [this, pulseState](bool on) {
        if (on) {
            pulseState->bases.clear();
            pulseState->nextAt = 0.f;
            if (cLight) {
                for (void* l : FindObjectsOfType(cLight)) {
                    if (!l || !IsAlive(l)) continue;
                    float base = Light_get_intensity.valid() ? CallI<float>(Light_get_intensity, l) : 1.f;
                    pulseState->bases.push_back({l, base});
                    if (pulseState->bases.size() >= 128) break;
                }
            }
            Notify("Light pulse ON", 1.2f);
        } else {
            if (Light_set_intensity.valid())
                for (auto& p : pulseState->bases)
                    if (p.first && IsAlive(p.first)) CallI<void>(Light_set_intensity, p.first, p.second);
            pulseState->bases.clear();
        }
    }, nullptr, nullptr, {}, false, [this, pulseState](float) {
        if (realNow < pulseState->nextAt) return;
        pulseState->nextAt = realNow + 0.05f;
        if (!Light_set_intensity.valid()) return;
        for (size_t i = 0; i < pulseState->bases.size(); i++) {
            auto& p = pulseState->bases[i];
            if (!p.first || !IsAlive(p.first)) continue;
            float m = 0.65f + 0.35f * std::sin(realNow * 4.2f + (float) (i % 12) * 0.52f);
            CallI<void>(Light_set_intensity, p.first, p.second * m);
        }
    });
    AddMod(4, "lightflicker", "Light Flicker", ModType::Toggle, [this, flickerState](bool on) {
        if (on) {
            flickerState->bases.clear();
            flickerState->nextAt = 0.f;
            if (cLight) {
                for (void* l : FindObjectsOfType(cLight)) {
                    if (!l || !IsAlive(l)) continue;
                    float base = Light_get_intensity.valid() ? CallI<float>(Light_get_intensity, l) : 1.f;
                    flickerState->bases.push_back({l, base});
                    if (flickerState->bases.size() >= 128) break;
                }
            }
            Notify("Light flicker ON", 1.2f);
        } else {
            if (Light_set_intensity.valid())
                for (auto& p : flickerState->bases)
                    if (p.first && IsAlive(p.first)) CallI<void>(Light_set_intensity, p.first, p.second);
            flickerState->bases.clear();
        }
    }, nullptr, nullptr, {}, false, [this, flickerState](float) {
        if (realNow < flickerState->nextAt) return;
        flickerState->nextAt = realNow + 0.06f;
        if (!Light_set_intensity.valid()) return;
        for (size_t i = 0; i < flickerState->bases.size(); i++) {
            auto& p = flickerState->bases[i];
            if (!p.first || !IsAlive(p.first)) continue;
            float s = std::sin(realNow * 19.f + (float) i * 3.7f);
            float f = 0.55f + 0.45f * (s > 0.2f ? 1.f : 0.15f);
            CallI<void>(Light_set_intensity, p.first, p.second * f);
        }
    });
    AddMod(4, "lightnoshadows", "Disable Light Shadows", ModType::Toggle, [this](bool on) {
        static std::vector<std::pair<void*, int>> bases;
        if (!Light_set_shadows.valid()) { Notify("Light shadows unavailable", 2.f); return; }
        if (on) {
            bases.clear();
            if (cLight) {
                for (void* l : FindObjectsOfType(cLight)) {
                    if (!l || !IsAlive(l)) continue;
                    int base = Light_get_shadows.valid() ? CallI<int>(Light_get_shadows, l) : 0;
                    bases.push_back({l, base});
                    CallI<void>(Light_set_shadows, l, 0);
                    if (bases.size() >= 128) break;
                }
            }
            Notify("Light shadows disabled", 1.4f);
        } else {
            for (auto& p : bases)
                if (p.first && IsAlive(p.first)) CallI<void>(Light_set_shadows, p.first, p.second);
            bases.clear();
        }
    });
    AddMod(4, "discolights", "Rainbow Disco Lights", ModType::Toggle, [this, discoBases](bool on) {
        if (on) {
            discoBases->clear();
            if (cLight && Light_get_color.valid()) {
                for (void* l : FindObjectsOfType(cLight)) {
                    if (!l || !IsAlive(l)) continue;
                    discoBases->push_back({l, CallI<Color>(Light_get_color, l)});
                    if (discoBases->size() >= 128) break;
                }
            }
            Notify("Disco lights ON", 1.2f);
        } else {
            if (Light_set_color.valid())
                for (auto& p : *discoBases)
                    if (p.first && IsAlive(p.first)) CallI<void>(Light_set_color, p.first, p.second);
            discoBases->clear();
        }
    }, nullptr, nullptr, {}, false, [this, discoBases](float) {
        static float nextAt = 0.f;
        if (realNow < nextAt) return;
        nextAt = realNow + 0.08f;
        if (!Light_set_color.valid() || !cLight) return;
        int i = 0;
        for (void* l : FindObjectsOfType(cLight)) {
            if (!l || !IsAlive(l)) continue;
            float h = std::fmod(realNow * 0.25f + (float) i * 0.13f, 1.f);
            CallI<void>(Light_set_color, l, HSVToRGB(h, 0.95f, 1.f));
            if (++i >= 64) break;
        }
    });


    // ======================= WORLD (5) — 25 extra =======================
    auto globalPush = [this](Vector3 dir, float power, float lift) -> int {
        if (!cRigidbody) return 0;
        int n = 0;
        for (void* rb : FindObjectsOfType(cRigidbody)) {
            if (!rb || !IsAlive(rb) || RBGetIsKinematic(rb)) continue;
            if (playerRb && rb == playerRb) continue;
            void* go = CompGameObject(rb);
            if (!go || IsOurObject(go) || IsPlayerObject(go)) continue;
            RBWakeUp(rb);
            RBAddForce(rb, dir * power + Vector3(0, lift, 0), 1);
            if (++n >= 120) break;
        }
        return n;
    };
    AddSlider(5, "worldobjdrag", "Object Drag (Add)", 0.f, 5.f, 0.1f, 0.f, [this](float v) {
        ApplyObjectDrag(v);
    }, "", 1);
    AddSlider(5, "worldobjmass", "Object Mass Multiplier", 0.1f, 5.f, 0.1f, 1.f, [this](float v) {
        ApplyObjectMassScale(v);
    }, "x", 1);
    AddSlider(5, "worldobjslow", "Object Slow Factor", 0.f, 0.9f, 0.05f, 0.f, [this](float v) {
        objSlowFactor = v;
    }, "", 2);
    AddSlider(5, "worldspeedcap", "Object Speed Cap (50=off)", 1.f, 50.f, 1.f, 50.f, [this](float v) {
        objSpeedCap = v;
    }, " m/s", 0);
    AddSlider(5, "worldangulardamp", "Object Spin Damping", 0.f, 0.95f, 0.05f, 0.f, [this](float v) {
        objAngularDamp = v;
    }, "", 2);
    AddSlider(5, "worldobjlift", "Levitation Lift Power", 0.5f, 10.f, 0.5f, 2.5f, [this](float v) {
        objLiftPower = v;
    }, "", 1);
    AddSlider(5, "worldobjangcap", "Object Max Spin (0=off)", 0.f, 30.f, 1.f, 0.f, [this](float v) {
        objAngularCap = v;
    }, " rad/s", 0);
    AddMod(5, "objnograv", "Objects Zero-G (Toggle)", ModType::Toggle, [this](bool on) {
        static std::vector<std::pair<void*, bool>> base;
        if (!cRigidbody) return;
        if (on) {
            base.clear();
            for (void* rb : FindObjectsOfType(cRigidbody)) {
                if (!rb || !IsAlive(rb) || (playerRb && rb == playerRb)) continue;
                void* go = CompGameObject(rb);
                if (!go || IsOurObject(go) || IsPlayerObject(go)) continue;
                base.push_back({rb, RBGetUseGravity(rb)});
                RBSetUseGravity(rb, false);
                if (base.size() >= 150) break;
            }
            Notify("Object gravity off: " + std::to_string(base.size()), 1.6f);
        } else {
            for (auto& p : base)
                if (p.first && IsAlive(p.first)) RBSetUseGravity(p.first, p.second);
            base.clear();
        }
    });
    AddMod(5, "objlevitate", "Levitate All Objects", ModType::Toggle, [this](bool on) {
        objLevitateOn = on;
        Notify(on ? "Levitation ON" : "Levitation OFF", 1.4f);
    });
    AddMod(5, "objgravmode", "Object Gravity Mode", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static const float k[] = {1.f, 0.f, 0.25f, 2.f};
        objGravMult = k[idx >= 0 && idx < 4 ? idx : 0];
        Notify("Object gravity mode updated", 1.4f);
    }, {"Normal", "Zero-G", "0.25x", "2x"});
    AddMod(5, "gravitydir", "Gravity Direction", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static bool saved = false;
        static Vector3 base{0, -9.81f, 0};
        if (!saved) { base = PhysGetGravity(); saved = true; }
        float m = Length(base);
        if (m < 1.f) m = 9.81f;
        if (idx <= 0) { PhysSetGravity(base); return; }
        Vector3 g = Vector3(0, -m, 0);
        if (idx == 1) g = Vector3(-m, 0, 0);
        else if (idx == 2) g = Vector3(m, 0, 0);
        else if (idx == 3) g = Vector3(0, 0, m);
        else if (idx == 4) g = Vector3(0, 0, -m);
        else if (idx >= 5) g = Vector3(0, m, 0);
        PhysSetGravity(g);
    }, {"Down", "Left (-X)", "Right (+X)", "Forward (+Z)", "Back (-Z)", "Up"});

    AddMod(5, "worldresetphys", "Reset World Physics", ModType::Action, nullptr, [this]() {
        if (altGravityOn) SetAltGravity(altGravityMode, false);
        if (auto* m = FindMod("gravity")) { m->cycleIndex = 0; if (m->onCycle) m->onCycle(0); }
        if (auto* m = FindMod("gravitydir")) { m->cycleIndex = 0; if (m->onCycle) m->onCycle(0); }
        if (auto* m = FindMod("gravslider")) { m->sliderVal = m->sliderDefault; if (m->onSlide) m->onSlide(m->sliderDefault); }
        if (auto* m = FindMod("timeslider")) { m->sliderVal = m->sliderDefault; if (m->onSlide) m->onSlide(m->sliderDefault); }
        if (auto* m = FindMod("timescale")) { m->cycleIndex = 0; if (m->onCycle) m->onCycle(0); }
        if (auto* m = FindMod("fixeddtslider")) { m->sliderVal = m->sliderDefault; if (m->onSlide) m->onSlide(m->sliderDefault); }
        if (auto* m = FindMod("fixeddt")) { m->cycleIndex = 0; if (m->onCycle) m->onCycle(0); }
        if (auto* m = FindMod("objgravmode")) { m->cycleIndex = 0; objGravMult = 1.f; }
        if (freezePhysics) {
            if (auto* m = FindMod("freezephys")) m->enabled = false;
            ToggleFreezePhysics(false);
        }
        slowmoOn = pauseWorldOn = false;
        baseWorldTimeSet = false;
        SetTimeScale(1.f);
        Notify("World physics reset", 2.f);
    });
    AddMod(5, "wakeall", "Wake All Objects", ModType::Action, nullptr, [this]() {
        int n = 0;
        if (cRigidbody) {
            for (void* rb : FindObjectsOfType(cRigidbody)) {
                if (!rb || !IsAlive(rb) || (playerRb && rb == playerRb) || RBGetIsKinematic(rb)) continue;
                RBWakeUp(rb);
                if (++n >= 150) break;
            }
        }
        Notify("Woke " + std::to_string(n) + " objects", 1.6f);
    });
    AddMod(5, "sleepall", "Sleep All Objects", ModType::Action, nullptr, [this]() {
        int n = 0;
        if (cRigidbody) {
            for (void* rb : FindObjectsOfType(cRigidbody)) {
                if (!rb || !IsAlive(rb) || (playerRb && rb == playerRb) || RBGetIsKinematic(rb)) continue;
                RBSleep(rb);
                if (++n >= 150) break;
            }
        }
        Notify("Slept " + std::to_string(n) + " objects", 1.6f);
    });
    AddMod(5, "zerovelall", "Zero Velocity All Objects", ModType::Action, nullptr, [this]() {
        int n = 0;
        if (cRigidbody) {
            for (void* rb : FindObjectsOfType(cRigidbody)) {
                if (!rb || !IsAlive(rb) || (playerRb && rb == playerRb) || RBGetIsKinematic(rb)) continue;
                void* go = CompGameObject(rb);
                if (!go || IsPlayerObject(go)) continue;
                RBSetVelocity(rb, Vector3(0, 0, 0));
                if (RB_set_angularVelocity.valid()) RBSetAngularVelocity(rb, Vector3(0, 0, 0));
                if (++n >= 150) break;
            }
        }
        Notify("Stopped " + std::to_string(n) + " objects", 1.6f);
    });
    AddMod(5, "stopspinall", "Stop All Object Spin", ModType::Action, nullptr, [this]() {
        int n = 0;
        if (cRigidbody && RB_set_angularVelocity.valid()) {
            for (void* rb : FindObjectsOfType(cRigidbody)) {
                if (!rb || !IsAlive(rb) || (playerRb && rb == playerRb) || RBGetIsKinematic(rb)) continue;
                RBSetAngularVelocity(rb, Vector3(0, 0, 0));
                if (++n >= 150) break;
            }
        }
        Notify("Stopped spin on " + std::to_string(n) + " objects", 1.6f);
    });
    AddMod(5, "pushallup", "Launch All Objects Up", ModType::Action, nullptr, [this, globalPush]() {
        int n = globalPush(Vector3(0, 0, 0), 0.f, blastPower > 1.f ? blastPower * 1.4f : 35.f);
        Notify("Lifted " + std::to_string(n) + " objects", 1.6f);
    });
    AddMod(5, "pushalldown", "Slam All Objects Down", ModType::Action, nullptr, [this, globalPush]() {
        int n = globalPush(Vector3(0, -1, 0), blastPower > 1.f ? blastPower * 1.2f : 30.f, 0.f);
        Notify("Slammed " + std::to_string(n) + " objects", 1.6f);
    });
    AddMod(5, "pushallfwd", "Push All Forward", ModType::Action, nullptr, [this, globalPush, flatFwd]() {
        int n = globalPush(flatFwd(), blastPower > 1.f ? blastPower * 1.6f : 40.f, 6.f);
        Notify("Pushed " + std::to_string(n) + " objects forward", 1.6f);
    });
    AddMod(5, "pushallback", "Push All Backward", ModType::Action, nullptr, [this, globalPush, flatFwd]() {
        int n = globalPush(flatFwd() * -1.f, blastPower > 1.f ? blastPower * 1.6f : 40.f, 6.f);
        Notify("Pushed " + std::to_string(n) + " objects back", 1.6f);
    });
    AddMod(5, "pushallleft", "Push All Left", ModType::Action, nullptr, [this, globalPush, flatRight]() {
        int n = globalPush(flatRight() * -1.f, blastPower > 1.f ? blastPower * 1.5f : 38.f, 5.f);
        Notify("Pushed " + std::to_string(n) + " objects left", 1.6f);
    });
    AddMod(5, "pushallright", "Push All Right", ModType::Action, nullptr, [this, globalPush, flatRight]() {
        int n = globalPush(flatRight(), blastPower > 1.f ? blastPower * 1.5f : 38.f, 5.f);
        Notify("Pushed " + std::to_string(n) + " objects right", 1.6f);
    });
    AddMod(5, "boostall", "Turbo Boost All Objects", ModType::Action, nullptr, [this, globalPush, flatFwd]() {
        int n = globalPush(flatFwd() + Vector3(0, 0.3f, 0), blastPower > 1.f ? blastPower * 2.4f : 60.f, 10.f);
        Notify("Boosted " + std::to_string(n) + " objects", 1.6f);
    });

    // ======================= COMBAT (6) — 33 extra =======================
    AddSlider(6, "blastradius", "Blast Radius", 1.f, 30.f, 0.5f, 10.f, [this](float v) {
        blastRadius = v;
    }, "m", 1);
    AddSlider(6, "blastpower", "Blast Power", 1.f, 100.f, 1.f, 25.f, [this](float v) {
        blastPower = v;
    }, "", 0);
    AddSlider(6, "spinforce", "Spin Field Force", 0.f, 30.f, 0.5f, 8.f, [this](float v) {
        spinForce = v;
    }, "", 1);
    AddSlider(6, "upforce", "Updraft Force", 0.f, 60.f, 1.f, 15.f, [this](float v) {
        upForce = v;
    }, "", 0);
    AddMod(6, "blastdir", "Blast Direction", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        blastDirMode = idx < 0 ? 0 : (idx > 6 ? 0 : idx);
    }, {"Forward", "Up", "Down", "Left", "Right", "Back", "Random"});

    AddMod(6, "combat_spinfield", "Spin Field Aura", ModType::Toggle, [this](bool on) {
        Notify(on ? "Spin field ON" : "Spin field OFF", 1.3f);
    }, nullptr, nullptr, {}, false, [this, nearbyForce](float) {
        static float nextAt = 0.f;
        if (realNow < nextAt) return;
        nextAt = realNow + 0.08f;
        Vector3 center = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
        float R = auraRadius > 0.5f ? auraRadius * 2.2f : 8.8f;
        nearbyForce(center, R, 5, spinForce > 0.2f ? spinForce : 8.f, Vector3(0, 0, 0));
    });
    AddMod(6, "combat_updraft", "Updraft Aura", ModType::Toggle, [this](bool on) {
        Notify(on ? "Updraft ON" : "Updraft OFF", 1.3f);
    }, nullptr, nullptr, {}, false, [this, nearbyForce](float) {
        static float nextAt = 0.f;
        if (realNow < nextAt) return;
        nextAt = realNow + 0.10f;
        Vector3 center = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
        float R = auraRadius > 0.5f ? auraRadius * 2.2f : 8.8f;
        nearbyForce(center, R, 2, upForce > 0.5f ? upForce : 15.f, Vector3(0, 0, 0));
    });
    AddMod(6, "combat_downdraft", "Downdraft Aura", ModType::Toggle, [this](bool on) {
        Notify(on ? "Downdraft ON" : "Downdraft OFF", 1.3f);
    }, nullptr, nullptr, {}, false, [this, nearbyForce](float) {
        static float nextAt = 0.f;
        if (realNow < nextAt) return;
        nextAt = realNow + 0.10f;
        Vector3 center = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
        float R = auraRadius > 0.5f ? auraRadius * 2.2f : 8.8f;
        nearbyForce(center, R, 3, upForce > 0.5f ? upForce : 15.f, Vector3(0, 0, 0));
    });
    AddMod(6, "combat_jitter", "Jitter Force Field", ModType::Toggle, [this](bool on) {
        Notify(on ? "Jitter field ON" : "Jitter field OFF", 1.3f);
    }, nullptr, nullptr, {}, false, [this, nearbyForce](float) {
        static float nextAt = 0.f;
        if (realNow < nextAt) return;
        nextAt = realNow + 0.08f;
        Vector3 center = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
        float R = auraRadius > 0.5f ? auraRadius * 2.2f : 8.8f;
        nearbyForce(center, R, 4, blastPower > 1.f ? blastPower * 0.7f : 17.f, Vector3(0, 0, 0));
    });
    AddMod(6, "combat_windn", "Wind North (+Z)", ModType::Toggle, [this](bool on) {
        Notify(on ? "North wind ON" : "North wind OFF", 1.3f);
    }, nullptr, nullptr, {}, false, [this, nearbyForce](float) {
        static float nextAt = 0.f;
        if (realNow < nextAt) return;
        nextAt = realNow + 0.10f;
        Vector3 center = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
        float R = auraRadius > 0.5f ? auraRadius * 2.4f : 9.6f;
        nearbyForce(center, R, 8, blastPower > 1.f ? blastPower : 25.f, Vector3(0, 0, 1));
    });
    AddMod(6, "combat_winds", "Wind South (-Z)", ModType::Toggle, [this](bool on) {
        Notify(on ? "South wind ON" : "South wind OFF", 1.3f);
    }, nullptr, nullptr, {}, false, [this, nearbyForce](float) {
        static float nextAt = 0.f;
        if (realNow < nextAt) return;
        nextAt = realNow + 0.10f;
        Vector3 center = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
        float R = auraRadius > 0.5f ? auraRadius * 2.4f : 9.6f;
        nearbyForce(center, R, 8, blastPower > 1.f ? blastPower : 25.f, Vector3(0, 0, -1));
    });
    AddMod(6, "combat_winde", "Wind East (+X)", ModType::Toggle, [this](bool on) {
        Notify(on ? "East wind ON" : "East wind OFF", 1.3f);
    }, nullptr, nullptr, {}, false, [this, nearbyForce](float) {
        static float nextAt = 0.f;
        if (realNow < nextAt) return;
        nextAt = realNow + 0.10f;
        Vector3 center = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
        float R = auraRadius > 0.5f ? auraRadius * 2.4f : 9.6f;
        nearbyForce(center, R, 8, blastPower > 1.f ? blastPower : 25.f, Vector3(1, 0, 0));
    });
    AddMod(6, "combat_windw", "Wind West (-X)", ModType::Toggle, [this](bool on) {
        Notify(on ? "West wind ON" : "West wind OFF", 1.3f);
    }, nullptr, nullptr, {}, false, [this, nearbyForce](float) {
        static float nextAt = 0.f;
        if (realNow < nextAt) return;
        nextAt = realNow + 0.10f;
        Vector3 center = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
        float R = auraRadius > 0.5f ? auraRadius * 2.4f : 9.6f;
        nearbyForce(center, R, 8, blastPower > 1.f ? blastPower : 25.f, Vector3(-1, 0, 0));
    });
    AddMod(6, "combat_chill", "Chill Aura (Hold Objects)", ModType::Toggle, [this](bool on) {
        Notify(on ? "Chill aura ON" : "Chill aura OFF", 1.3f);
    }, nullptr, nullptr, {}, false, [this, nearbyForce](float) {
        static float nextAt = 0.f;
        if (realNow < nextAt) return;
        nextAt = realNow + 0.08f;
        Vector3 center = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
        float R = auraRadius > 0.5f ? auraRadius * 1.9f : 7.6f;
        nearbyForce(center, R, 6, 0.f, Vector3(0, 0, 0));
    });
    AddMod(6, "combat_orbit", "Orbit Force Aura", ModType::Toggle, [this](bool on) {
        Notify(on ? "Orbit aura ON" : "Orbit aura OFF", 1.3f);
    }, nullptr, nullptr, {}, false, [this, nearbyForce](float) {
        static float nextAt = 0.f;
        if (realNow < nextAt) return;
        nextAt = realNow + 0.09f;
        Vector3 center = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
        float R = auraRadius > 0.5f ? auraRadius * 2.2f : 8.8f;
        float p = (spinForce > 0.2f ? spinForce : 8.f) + (blastPower > 1.f ? blastPower * 0.4f : 10.f);
        nearbyForce(center, R, 5, p, Vector3(0, 0, 0));
    });

    AddMod(6, "blastup", "Blast: Up", ModType::Action, nullptr, [this, nearbyForce]() {
        int n = nearbyForce(PlayerPos(), blastRadius, 2, blastPower * 1.6f, Vector3(0, 0, 0));
        Notify("Blast up: " + std::to_string(n) + " objects", 1.5f);
        Haptic(0.5f, 0.06f);
    });
    AddMod(6, "blastdown", "Blast: Down", ModType::Action, nullptr, [this, nearbyForce]() {
        int n = nearbyForce(PlayerPos(), blastRadius, 3, blastPower * 1.6f, Vector3(0, 0, 0));
        Notify("Blast down: " + std::to_string(n) + " objects", 1.5f);
        Haptic(0.5f, 0.06f);
    });
    AddMod(6, "blastfwd", "Blast: Forward", ModType::Action, nullptr, [this, nearbyForce, flatFwd]() {
        int n = nearbyForce(PlayerPos(), blastRadius, 8, blastPower * 1.5f, flatFwd());
        Notify("Blast forward: " + std::to_string(n) + " objects", 1.5f);
        Haptic(0.5f, 0.06f);
    });
    AddMod(6, "blastback", "Blast: Backward", ModType::Action, nullptr, [this, nearbyForce, flatFwd]() {
        int n = nearbyForce(PlayerPos(), blastRadius, 8, blastPower * 1.5f, flatFwd() * -1.f);
        Notify("Blast back: " + std::to_string(n) + " objects", 1.5f);
        Haptic(0.5f, 0.06f);
    });
    AddMod(6, "blastleft", "Blast: Left", ModType::Action, nullptr, [this, nearbyForce, flatRight]() {
        int n = nearbyForce(PlayerPos(), blastRadius, 8, blastPower * 1.5f, flatRight() * -1.f);
        Notify("Blast left: " + std::to_string(n) + " objects", 1.5f);
        Haptic(0.5f, 0.06f);
    });
    AddMod(6, "blastright", "Blast: Right", ModType::Action, nullptr, [this, nearbyForce, flatRight]() {
        int n = nearbyForce(PlayerPos(), blastRadius, 8, blastPower * 1.5f, flatRight());
        Notify("Blast right: " + std::to_string(n) + " objects", 1.5f);
        Haptic(0.5f, 0.06f);
    });
    AddMod(6, "blastrandom", "Blast: Random Chaos", ModType::Action, nullptr, [this, nearbyForce]() {
        int n = nearbyForce(PlayerPos(), blastRadius, 4, blastPower * 1.5f, Vector3(0, 0, 0));
        Notify("Chaos blast: " + std::to_string(n) + " objects", 1.5f);
        Haptic(0.5f, 0.06f);
    });
    AddMod(6, "blastcustom", "Blast: Selected Direction", ModType::Action, nullptr, [this, nearbyForce, flatFwd, flatRight]() {
        int m = blastDirMode;
        if (m == 6) m = (tickCount % 4) + 0; // random-ish cardinals
        Vector3 dir = flatFwd();
        int mode = 8;
        if (m == 1) mode = 2;
        else if (m == 2) mode = 3;
        else if (m == 3) dir = flatRight() * -1.f;
        else if (m == 4) dir = flatRight();
        else if (m == 5) dir = flatFwd() * -1.f;
        else if (m == 6) { mode = 4; }
        int n = nearbyForce(PlayerPos(), blastRadius, mode, blastPower * 1.5f, dir);
        Notify("Blast: " + std::to_string(n) + " objects", 1.5f);
        Haptic(0.5f, 0.06f);
    });
    AddMod(6, "blast_toward", "Blast: Pull to Aim", ModType::Action, nullptr, [this, nearbyForce, aimPoint]() {
        int n = nearbyForce(aimPoint(6.f), blastRadius, 1, blastPower * 1.4f, Vector3(0, 0, 0));
        Notify("Pulled " + std::to_string(n) + " objects to aim", 1.5f);
        Haptic(0.5f, 0.06f);
    });
    AddMod(6, "blast_away", "Blast: Push from Aim", ModType::Action, nullptr, [this, nearbyForce, aimPoint]() {
        int n = nearbyForce(aimPoint(6.f), blastRadius, 0, blastPower * 1.5f, Vector3(0, 0, 0));
        Notify("Pushed " + std::to_string(n) + " objects from aim", 1.5f);
        Haptic(0.5f, 0.06f);
    });
    AddMod(6, "blast_explode", "Blast: Explode at Aim", ModType::Action, nullptr, [this, nearbyForce, aimPoint]() {
        int n = nearbyForce(aimPoint(6.f), blastRadius, 9, blastPower * 1.8f, Vector3(0, 0, 0));
        Notify("Explosion: " + std::to_string(n) + " objects", 1.5f);
        Haptic(0.6f, 0.08f);
    });
    AddMod(6, "blast_implode", "Blast: Implode at Aim", ModType::Action, nullptr, [this, nearbyForce, aimPoint]() {
        int n = nearbyForce(aimPoint(6.f), blastRadius, 7, blastPower * 1.5f, Vector3(0, 0, 0));
        Notify("Implosion: " + std::to_string(n) + " objects", 1.5f);
        Haptic(0.6f, 0.08f);
    });
    auto onAimRb = [this](int op) {
        Ray r = input.hasRay ? input.ray : CamRay();
        RaycastHit hit{};
        if (!RaycastWorld(r, hit)) { Notify("Nothing at aim", 2.f); PlayUiSound(SFX_ERROR); return; }
        void* col = ColliderFromHit(hit);
        void* rb = col ? ColGetAttachedRigidbody(col) : nullptr;
        if (!rb || !IsAlive(rb) || (playerRb && rb == playerRb) || IsPlayerObject(CompGameObject(rb))) {
            Notify("No rigidbody at aim", 2.f);
            PlayUiSound(SFX_ERROR);
            return;
        }
        float p = blastPower > 1.f ? blastPower : 25.f;
        if (op == 2) {
            bool already = false;
            for (auto& s : gunFrozenList) if (s.rb == rb) { already = true; break; }
            if (!already) {
                bool kin = RBGetIsKinematic(rb);
                RBSetVelocity(rb, Vector3(0, 0, 0));
                if (RB_set_angularVelocity.valid()) RBSetAngularVelocity(rb, Vector3(0, 0, 0));
                RBSetIsKinematic(rb, true);
                gunFrozenList.push_back({rb, kin});
            }
            Notify("Target frozen", 1.4f);
        } else {
            RBSetIsKinematic(rb, false);
            RBWakeUp(rb);
            if (op == 0) { RBAddForce(rb, Vector3(0, p * 8.f, 0), 1); Notify("Target launched up", 1.4f); }
            else if (op == 1) { RBAddForce(rb, r.direction * (p * 8.f) + Vector3(0, p * 2.f, 0), 1); Notify("Target launched", 1.4f); }
            else if (op == 3) {
                if (RB_set_angularVelocity.valid())
                    RBSetAngularVelocity(rb, Vector3(spinForce > 0.2f ? spinForce : 8.f, (spinForce > 0.2f ? spinForce : 8.f) * 0.6f, 0.5f));
                else RBAddForce(rb, Vector3(p, p * 0.4f, 0), 1);
                Notify("Target spun", 1.4f);
            } else if (op == 4) {
                RBSetVelocity(rb, Vector3(0, 0, 0));
                if (RB_set_angularVelocity.valid()) RBSetAngularVelocity(rb, Vector3(0, 0, 0));
                Notify("Target stopped", 1.4f);
            } else if (op == 5) {
                RBSetUseGravity(rb, false);
                RBSetVelocity(rb, Vector3(0, 3.f, 0));
                Notify("Target levitating", 1.4f);
            }
        }
        Haptic(0.45f, 0.05f);
    };
    AddMod(6, "aimlaunchup", "Aim: Launch Up", ModType::Action, nullptr, [this, onAimRb]() { onAimRb(0); });
    AddMod(6, "aimlaunchfwd", "Aim: Launch Forward", ModType::Action, nullptr, [this, onAimRb]() { onAimRb(1); });
    AddMod(6, "aimfreeze", "Aim: Freeze Target", ModType::Action, nullptr, [this, onAimRb]() { onAimRb(2); });
    AddMod(6, "aimspin", "Aim: Spin Target", ModType::Action, nullptr, [this, onAimRb]() { onAimRb(3); });
    AddMod(6, "aimzero", "Aim: Stop Target", ModType::Action, nullptr, [this, onAimRb]() { onAimRb(4); });
    AddMod(6, "aimlevitate", "Aim: Levitate Target", ModType::Action, nullptr, [this, onAimRb]() { onAimRb(5); });

    // ======================= AUDIO (7) — 16 extra =======================
    auto kickAudio = [this]() {
        if (audioStates.empty()) ScanAudio();
        nextAudioApply = 0.f;
        ApplyAudio();
    };
    AddSlider(7, "wobbledepth", "Pitch Wobble Depth", 0.f, 0.5f, 0.01f, 0.08f, [this, kickAudio](float v) {
        audioWobbleDepth = v;
        kickAudio();
    }, "", 2);
    AddSlider(7, "wobblerate", "Pitch Wobble Rate", 0.1f, 10.f, 0.1f, 1.5f, [this, kickAudio](float v) {
        audioWobbleRate = v;
        kickAudio();
    }, " Hz", 1);
    AddSlider(7, "tremolodepth", "Tremolo Depth", 0.f, 1.f, 0.05f, 0.5f, [this, kickAudio](float v) {
        audioTremoloDepth = v;
        kickAudio();
    }, "", 2);
    AddSlider(7, "tremolorate", "Tremolo Rate", 0.5f, 20.f, 0.5f, 5.f, [this, kickAudio](float v) {
        audioTremoloRate = v;
        kickAudio();
    }, " Hz", 1);
    AddSlider(7, "audiosliderspatial", "3D Audio Scale", 0.f, 1.f, 0.05f, 1.f, [this, kickAudio](float v) {
        audioSpatialScale = v;
        kickAudio();
    }, "x", 2);
    AddSlider(7, "audiosliderdoppler", "Doppler Scale", 0.f, 5.f, 0.1f, 1.f, [this, kickAudio](float v) {
        audioDopplerScale = v;
        kickAudio();
    }, "x", 2);
    AddSlider(7, "audiopriority", "Audio Priority", 0.f, 256.f, 1.f, 128.f, [this, kickAudio](float v) {
        audioPriority = (int) (v + 0.5f);
        kickAudio();
    }, "", 0);
    AddSlider(7, "audiopitchmul", "Audio Pitch Multiplier", 0.25f, 2.f, 0.05f, 1.f, [this, kickAudio](float v) {
        audioPitchMul = v;
        kickAudio();
    }, "x", 2);
    AddMod(7, "wobble", "Pitch Wobble", ModType::Toggle, [this, kickAudio](bool on) {
        audioWobbleOn = on;
        kickAudio();
        Notify(on ? "Pitch wobble ON" : "Pitch wobble OFF", 1.3f);
    });
    AddMod(7, "tremolo", "Volume Tremolo", ModType::Toggle, [this, kickAudio](bool on) {
        audioTremoloOn = on;
        kickAudio();
        Notify(on ? "Tremolo ON" : "Tremolo OFF", 1.3f);
    });
    AddMod(7, "randpitch", "Random Source Pitch", ModType::Toggle, [this, kickAudio](bool on) {
        audioRandomOn = on;
        kickAudio();
        Notify(on ? "Random pitch ON" : "Random pitch OFF", 1.3f);
    });
    AddMod(7, "pitchmode", "Audio Pitch Mode", ModType::Cycle, nullptr, nullptr, [this, kickAudio](int idx) {
        audioPitchMode = idx < 0 ? 0 : (idx > 4 ? 4 : idx);
        kickAudio();
    }, {"Normal", "Chipmunk", "Deep", "Slow", "Fast"});
    AddMod(7, "audioplayall", "Play All Sources", ModType::Action, nullptr, [this]() {
        ScanAudio();
        int n = 0;
        if (AS_Play.valid()) {
            for (auto& s : audioStates) {
                if (!s.as || !IsAlive(s.as)) continue;
                CallI<void>(AS_Play, s.as);
                n++;
                if (n >= 64) break;
            }
        }
        Notify("Play triggered on " + std::to_string(n) + " sources", 1.8f);
    });
    AddMod(7, "audiostopall", "Stop All Sources", ModType::Action, nullptr, [this]() {
        ScanAudio();
        int n = 0;
        if (AS_Stop.valid()) {
            for (auto& s : audioStates) {
                if (!s.as || !IsAlive(s.as)) continue;
                CallI<void>(AS_Stop, s.as);
                n++;
                if (n >= 64) break;
            }
        }
        Notify("Stopped " + std::to_string(n) + " sources", 1.8f);
    });
    AddMod(7, "audiorescan", "Rescan Audio Sources", ModType::Action, nullptr, [this]() {
        ScanAudio();
        nextAudioApply = 0.f;
        Notify("Audio sources scanned: " + std::to_string((int) audioStates.size()), 2.f);
    });
    AddMod(7, "audioextrareset", "Reset Extra Audio FX", ModType::Action, nullptr, [this]() {
        audioWobbleOn = audioTremoloOn = audioRandomOn = false;
        audioPitchMode = 0;
        audioSpatialScale = 1.f;
        audioDopplerScale = 1.f;
        audioPitchMul = 1.f;
        audioPriority = 128;
        audioWobbleDepth = 0.08f;
        audioTremoloDepth = 0.5f;
        for (const char* id : {"wobble", "tremolo", "randpitch"}) if (auto* m = FindMod(id)) m->enabled = false;
        if (auto* m = FindMod("pitchmode")) m->cycleIndex = 0;
        for (const char* id : {"wobbledepth", "wobblerate", "tremolodepth", "tremolorate", "audiosliderspatial",
                               "audiosliderdoppler", "audiopriority", "audiopitchmul"}) {
            if (auto* m = FindMod(id)) {
                m->sliderVal = m->sliderDefault;
                if (m->onSlide) m->onSlide(m->sliderVal);
            }
        }
        RestoreAudio();
        Notify("Extra audio effects reset", 1.8f);
    });

    // ======================= FUN (8) — 32 extra =======================
    AddSlider(8, "funspawnrate", "Fun Spawn Interval", 0.05f, 1.f, 0.05f, 0.2f, [this](float v) {
        funSpawnRate = v;
    }, " s", 2);
    AddSlider(8, "funorbitradius", "Orbit Aura Radius", 1.f, 8.f, 0.25f, 3.f, [this](float v) {
        funOrbitRadius = v;
    }, "m", 2);
    auto funAim = [aimPoint](float lift) -> Vector3 {
        return aimPoint(4.f) + Vector3(0, lift, 0);
    };

    AddMod(-1, "fspawn_sphere", "Spawn: Sphere at Aim", ModType::Action, nullptr, [this, spawnPrim, funAim]() {
        float fs = funSpawnScale > 0.05f ? funSpawnScale : 1.f;
        spawnPrim(0, funAim(0.45f), 0.42f * fs, HSVToRGB(0.55f, 0.85f, 1.f), true, Vector3(0, 0, 0));
        Notify("Sphere spawned", 1.2f);
    });
    AddMod(-1, "fspawn_capsule", "Spawn: Capsule at Aim", ModType::Action, nullptr, [this, spawnPrim, funAim]() {
        float fs = funSpawnScale > 0.05f ? funSpawnScale : 1.f;
        spawnPrim(1, funAim(0.55f), 0.35f * fs, HSVToRGB(0.32f, 0.85f, 1.f), true, Vector3(0, 0, 0));
        Notify("Capsule spawned", 1.2f);
    });
    AddMod(-1, "fspawn_cyl", "Spawn: Cylinder at Aim", ModType::Action, nullptr, [this, spawnPrim, funAim]() {
        float fs = funSpawnScale > 0.05f ? funSpawnScale : 1.f;
        spawnPrim(2, funAim(0.5f), 0.35f * fs, HSVToRGB(0.08f, 0.85f, 1.f), true, Vector3(0, 0, 0));
        Notify("Cylinder spawned", 1.2f);
    });
    AddMod(-1, "fspawn_cube", "Spawn: Cube at Aim", ModType::Action, nullptr, [this, spawnPrim, funAim]() {
        float fs = funSpawnScale > 0.05f ? funSpawnScale : 1.f;
        spawnPrim(3, funAim(0.45f), 0.4f * fs, HSVToRGB(0.75f, 0.85f, 1.f), true, Vector3(0, 0, 0));
        Notify("Cube spawned", 1.2f);
    });
    AddMod(-1, "fspawn_plane", "Spawn: Plane at Aim", ModType::Action, nullptr, [this, spawnPrim, funAim]() {
        float fs = funSpawnScale > 0.05f ? funSpawnScale : 1.f;
        spawnPrim(4, funAim(0.25f), 0.6f * fs, HSVToRGB(0.18f, 0.8f, 1.f), false, Vector3(0, 0, 0));
        Notify("Plane spawned", 1.2f);
    });
    AddMod(-1, "fspawn_quad", "Spawn: Quad at Aim", ModType::Action, nullptr, [this, spawnPrim, funAim]() {
        float fs = funSpawnScale > 0.05f ? funSpawnScale : 1.f;
        spawnPrim(5, funAim(0.35f), 0.5f * fs, HSVToRGB(0.92f, 0.85f, 1.f), false, Vector3(0, 0, 0));
        Notify("Quad spawned", 1.2f);
    });
    AddMod(-1, "fspawn_ring", "Spawn: Cube Ring", ModType::Action, nullptr, [this, spawnPrim, funAim]() {
        Vector3 base = funAim(0.35f);
        float fs = funSpawnScale > 0.05f ? funSpawnScale : 1.f;
        for (int i = 0; i < 8; i++) {
            float a = (float) i * 0.7854f;
            Color c = HSVToRGB((float) (i * 45 % 360) / 360.f, 0.9f, 1.f);
            spawnPrim(3, base + Vector3(std::cos(a), 0.15f, std::sin(a)) * (1.15f * fs), 0.3f * fs, c, true, Vector3(0, 0, 0));
        }
        Notify("Cube ring spawned", 1.4f);
    });
    AddMod(-1, "fspawn_star", "Spawn: Star Burst", ModType::Action, nullptr, [this, spawnPrim, funAim]() {
        Vector3 base = funAim(0.55f);
        float fs = funSpawnScale > 0.05f ? funSpawnScale : 1.f;
        for (int i = 0; i < 10; i++) {
            float a = (float) i * 0.6283f;
            Color c = HSVToRGB((float) (i * 36 % 360) / 360.f, 0.9f, 1.f);
            Vector3 dir(std::cos(a), (float) (i % 2) * 0.4f, std::sin(a));
            spawnPrim(0, base + dir * (0.65f * fs), 0.22f * fs, c, true, dir * 2.5f);
        }
        Notify("Star burst spawned", 1.4f);
    });

    AddMod(-1, "struct_stairs", "Build: Stairs", ModType::Action, nullptr, [this, spawnPrim, aimPoint, flatFwd]() {
        Vector3 base = aimPoint(4.f);
        Vector3 f = flatFwd();
        for (int i = 0; i < 6; i++) {
            Color c = HSVToRGB((float) (i * 25 % 360) / 360.f, 0.85f, 1.f);
            spawnPrim(3, base + f * ((float) i * 0.52f) + Vector3(0, 0.28f + (float) i * 0.42f, 0), 0.48f, c, false, Vector3(0, 0, 0));
        }
        Notify("Built stairs (6 steps)", 1.4f);
    });
    AddMod(-1, "struct_tower", "Build: Tower", ModType::Action, nullptr, [this, spawnPrim, aimPoint]() {
        Vector3 base = aimPoint(4.f);
        for (int i = 0; i < 8; i++) {
            Color c = HSVToRGB((float) ((i * 40 + 180) % 360) / 360.f, 0.85f, 1.f);
            spawnPrim(3, base + Vector3(0, 0.28f + (float) i * 0.5f, 0), 0.48f, c, false, Vector3(0, 0, 0));
        }
        Notify("Built tower (8 blocks)", 1.4f);
    });
    AddMod(-1, "struct_bridge", "Build: Bridge", ModType::Action, nullptr, [this, spawnPrim, aimPoint, flatFwd]() {
        Vector3 base = aimPoint(4.f);
        Vector3 f = flatFwd();
        Vector3 r(-f.z, 0.f, f.x);
        for (int i = 0; i < 8; i++) {
            Color c = HSVToRGB(0.12f + (float) (i % 3) * 0.03f, 0.8f, 1.f);
            spawnPrim(3, base + f * ((float) i - 3.5f) * 0.62f + Vector3(0, 1.9f, 0), 0.42f, c, false, Vector3(0, 0, 0));
        }
        for (int s = 0; s < 2; s++) {
            Vector3 end = base + f * (s == 0 ? -2.6f : 2.6f);
            for (int k = 0; k < 3; k++)
                spawnPrim(3, end + Vector3(0, 0.28f + (float) k * 0.5f, 0) + r * 0.42f, 0.36f, HSVToRGB(0.6f, 0.6f, 0.9f), false, Vector3(0, 0, 0));
        }
        Notify("Built bridge (14 blocks)", 1.4f);
    });
    AddMod(-1, "struct_ringwall", "Build: Ring Wall", ModType::Action, nullptr, [this, spawnPrim, aimPoint]() {
        Vector3 base = aimPoint(4.f);
        for (int i = 0; i < 16; i++) {
            float a = (float) i * 0.3927f;
            Color c = HSVToRGB((float) (i * 22 % 360) / 360.f, 0.8f, 1.f);
            spawnPrim(3, base + Vector3(std::cos(a) * 1.9f, 0.3f, std::sin(a) * 1.9f), 0.38f, c, false, Vector3(0, 0, 0));
        }
        Notify("Built ring wall (16 blocks)", 1.4f);
    });
    AddMod(-1, "struct_pyramid", "Build: Pyramid", ModType::Action, nullptr, [this, spawnPrim, aimPoint, flatFwd, flatRight]() {
        Vector3 base = aimPoint(4.f);
        Vector3 f = flatFwd();
        Vector3 r = flatRight();
        for (int l = 0; l < 4; l++) {
            int count = 4 - l;
            for (int i = 0; i < count; i++) {
                float off = ((float) i - (float) (count - 1) * 0.5f) * 0.52f;
                Color c = HSVToRGB((float) ((l * 70 + 20) % 360) / 360.f, 0.85f, 1.f);
                spawnPrim(3, base + r * off + f * off * 0.35f + Vector3(0, 0.28f + (float) l * 0.5f, 0), 0.46f, c, false, Vector3(0, 0, 0));
            }
        }
        Notify("Built pyramid (10 blocks)", 1.4f);
    });
    AddMod(-1, "struct_arch", "Build: Arch", ModType::Action, nullptr, [this, spawnPrim, aimPoint, flatRight]() {
        Vector3 base = aimPoint(4.f);
        Vector3 r = flatRight();
        for (int s = -1; s <= 1; s += 2) {
            for (int k = 0; k < 4; k++)
                spawnPrim(3, base + r * ((float) s * 1.25f) + Vector3(0, 0.3f + (float) k * 0.55f, 0), 0.45f, HSVToRGB(0.5f, 0.75f, 1.f), false, Vector3(0, 0, 0));
        }
        for (int i = 0; i < 5; i++)
            spawnPrim(3, base + r * (((float) i - 2.f) * 0.52f) + Vector3(0, 2.55f, 0), 0.44f, HSVToRGB(0.08f, 0.85f, 1.f), false, Vector3(0, 0, 0));
        Notify("Built arch (13 blocks)", 1.4f);
    });
    AddMod(-1, "struct_pillar", "Build: Pillar", ModType::Action, nullptr, [this, spawnPrim, aimPoint]() {
        Vector3 base = aimPoint(4.f);
        for (int i = 0; i < 10; i++) {
            Color c = HSVToRGB((float) ((i * 31 + 200) % 360) / 360.f, 0.75f, 1.f);
            spawnPrim(2, base + Vector3(0, 0.3f + (float) i * 0.55f, 0), 0.42f, c, false, Vector3(0, 0, 0));
        }
        Notify("Built pillar (10 segments)", 1.4f);
    });
    AddMod(-1, "struct_maze", "Build: Mini Maze", ModType::Action, nullptr, [this, spawnPrim, aimPoint, flatFwd, flatRight]() {
        Vector3 base = aimPoint(4.f);
        Vector3 f = flatFwd();
        Vector3 r = flatRight();
        static const unsigned rows[5] = {0x1Fu, 0x11u, 0x15u, 0x11u, 0x1Fu};
        int made = 0;
        for (int z = 0; z < 5; z++) {
            for (int x = 0; x < 5; x++) {
                if (!(rows[z] & (1u << x))) continue;
                float ox = ((float) x - 2.f) * 0.7f;
                float oz = ((float) z - 2.f) * 0.7f;
                if ((x == 2 && z == 4)) continue;
                Color c = HSVToRGB((float) ((x * 40 + z * 25) % 360) / 360.f, 0.65f, 0.95f);
                spawnPrim(3, base + r * ox + f * oz + Vector3(0, 0.35f, 0), 0.5f, c, false, Vector3(0, 0, 0));
                made++;
            }
        }
        Notify("Built mini maze (" + std::to_string(made) + " blocks)", 1.4f);
    });
    AddMod(-1, "struct_fort", "Build: Fort", ModType::Action, nullptr, [this, spawnPrim, aimPoint, flatFwd, flatRight]() {
        Vector3 base = aimPoint(4.f);
        Vector3 f = flatFwd();
        Vector3 r = flatRight();
        int made = 0;
        for (int cx = -1; cx <= 1; cx += 2) {
            for (int cz = -1; cz <= 1; cz += 2) {
                for (int k = 0; k < 3; k++) {
                    Color c = HSVToRGB(0.58f, 0.5f, 1.f);
                    spawnPrim(3, base + r * ((float) cx * 1.7f) + f * ((float) cz * 1.7f) + Vector3(0, 0.3f + (float) k * 0.55f, 0), 0.46f, c, false, Vector3(0, 0, 0));
                    made++;
                }
            }
        }
        for (int i = -1; i <= 1; i++) {
            spawnPrim(3, base + r * ((float) i * 0.6f) + f * 1.75f + Vector3(0, 1.45f, 0), 0.48f, HSVToRGB(0.08f, 0.8f, 1.f), false, Vector3(0, 0, 0));
            made++;
        }
        Notify("Built fort (" + std::to_string(made) + " blocks)", 1.4f);
    });
    AddMod(-1, "struct_spiral", "Build: Spiral Stair", ModType::Action, nullptr, [this, spawnPrim, aimPoint]() {
        Vector3 base = aimPoint(4.f);
        for (int i = 0; i < 16; i++) {
            float a = (float) i * 0.55f;
            Color c = HSVToRGB((float) (i * 22 % 360) / 360.f, 0.85f, 1.f);
            spawnPrim(3, base + Vector3(std::cos(a) * 1.4f, 0.3f + (float) i * 0.32f, std::sin(a) * 1.4f), 0.34f, c, false, Vector3(0, 0, 0));
        }
        Notify("Built spiral stair (16 blocks)", 1.4f);
    });

    auto snowTimer = std::make_shared<float>(0.f);
    auto bubbleTimer = std::make_shared<float>(0.f);
    auto fountainTimer = std::make_shared<float>(0.f);
    auto spinCubeTimer = std::make_shared<float>(0.f);
    auto orbitTimer = std::make_shared<float>(0.f);
    AddMod(-1, "fun_snow", "Snowfall", ModType::Toggle, [this, snowTimer](bool on) {
        *snowTimer = 0.f;
        Notify(on ? "Snowfall ON" : "Snowfall OFF", 1.3f);
    }, nullptr, nullptr, {}, false, [this, spawnPrim, snowTimer](float) {
        if (realNow < *snowTimer) return;
        *snowTimer = realNow + (funSpawnRate > 0.02f ? funSpawnRate : 0.2f);
        Vector3 p = PlayerPos();
        float rx = (float) ((tickCount * 73) % 100) / 100.f - 0.5f;
        float rz = (float) ((tickCount * 37) % 100) / 100.f - 0.5f;
        Vector3 pos = p + Vector3(rx * 10.f, 5.f + (float) (tickCount % 3), rz * 10.f);
        spawnPrim(0, pos, 0.11f + (float) (tickCount % 3) * 0.025f, HSVToRGB(0.58f, 0.12f, 1.f), true, Vector3(0, -1.2f, 0));
    });
    AddMod(-1, "fun_bubbles", "Bubble Machine", ModType::Toggle, [this, bubbleTimer](bool on) {
        *bubbleTimer = 0.f;
        Notify(on ? "Bubbles ON" : "Bubbles OFF", 1.3f);
    }, nullptr, nullptr, {}, false, [this, spawnPrim, bubbleTimer](float) {
        if (realNow < *bubbleTimer) return;
        *bubbleTimer = realNow + (funSpawnRate > 0.02f ? funSpawnRate : 0.2f);
        Vector3 p = PlayerPos();
        float a = (float) ((tickCount * 53) % 360) * 0.0174533f;
        Vector3 pos = p + Vector3(std::cos(a) * 1.2f, 0.4f + (float) (tickCount % 4) * 0.25f, std::sin(a) * 1.2f);
        float h = (float) ((tickCount * 29) % 360) / 360.f;
        spawnPrim(0, pos, 0.22f + (float) (tickCount % 3) * 0.05f, HSVToRGB(h, 0.55f, 1.f), false, Vector3(0, 1.4f, 0));
    });
    AddMod(-1, "fun_fountain", "Ball Fountain", ModType::Toggle, [this, fountainTimer](bool on) {
        *fountainTimer = 0.f;
        Notify(on ? "Fountain ON" : "Fountain OFF", 1.3f);
    }, nullptr, nullptr, {}, false, [this, spawnPrim, fountainTimer](float) {
        if (realNow < *fountainTimer) return;
        *fountainTimer = realNow + (funSpawnRate > 0.02f ? funSpawnRate : 0.2f);
        Vector3 p = PlayerPos();
        float a = (float) ((tickCount * 61) % 360) * 0.0174533f;
        Vector3 pos = p + Vector3(0, 1.2f, 0);
        float h = (float) ((tickCount * 17) % 360) / 360.f;
        spawnPrim(0, pos, 0.24f + (float) (tickCount % 2) * 0.06f, HSVToRGB(h, 0.9f, 1.f), true,
                  Vector3(std::cos(a) * 2.2f, 8.5f + (float) (tickCount % 3), std::sin(a) * 2.2f));
    });
    AddMod(-1, "fun_spincubes", "Spinning Cube Spawner", ModType::Toggle, [this, spinCubeTimer](bool on) {
        *spinCubeTimer = 0.f;
        Notify(on ? "Spinning cubes ON" : "Spinning cubes OFF", 1.3f);
    }, nullptr, nullptr, {}, false, [this, spawnPrim, spinCubeTimer](float) {
        if (realNow < *spinCubeTimer) return;
        *spinCubeTimer = realNow + (funSpawnRate > 0.02f ? funSpawnRate : 0.2f);
        Vector3 p = PlayerPos();
        float a = (float) ((tickCount * 41) % 360) * 0.0174533f;
        Vector3 pos = p + Vector3(std::cos(a) * 2.4f, 2.2f + (float) (tickCount % 3) * 0.3f, std::sin(a) * 2.4f);
        float h = (float) ((tickCount * 47) % 360) / 360.f;
        void* go = spawnPrim(3, pos, 0.34f, HSVToRGB(h, 0.9f, 1.f), false, Vector3(0, 1.f, 0));
        if (go && cRigidbody && RB_set_angularVelocity.valid()) {
            void* rb = GOGetComponent(go, cRigidbody);
            if (rb) RBSetAngularVelocity(rb, Vector3(3.f, 6.f, 2.f));
        }
    });
    AddMod(-1, "fun_orbit", "Orbiting Force Field", ModType::Toggle, [this, orbitTimer](bool on) {
        *orbitTimer = 0.f;
        Notify(on ? "Orbit field ON" : "Orbit field OFF", 1.3f);
    }, nullptr, nullptr, {}, false, [this, nearbyForce, orbitTimer](float) {
        if (realNow < *orbitTimer) return;
        *orbitTimer = realNow + 0.10f;
        Vector3 center = (camT && IsAlive(camT)) ? GetPosition(camT) : PlayerPos();
        float R = (funOrbitRadius > 0.5f ? funOrbitRadius : 3.f) + 3.f;
        nearbyForce(center, R, 5, 10.f, Vector3(0, 0, 0));
    });

    AddMod(-1, "fun_spawnrow", "Spawn: Ball Row", ModType::Action, nullptr, [this, spawnPrim, funAim, flatRight]() {
        Vector3 base = funAim(0.4f);
        Vector3 r = flatRight();
        float fs = funSpawnScale > 0.05f ? funSpawnScale : 1.f;
        for (int i = 0; i < 5; i++) {
            Color c = HSVToRGB((float) (i * 60 % 360) / 360.f, 0.9f, 1.f);
            spawnPrim(0, base + r * ((float) i - 2.f) * 0.55f * fs, 0.26f * fs, c, true, Vector3(0, 0, 0));
        }
        Notify("Spawned ball row", 1.3f);
    });
    AddMod(-1, "fun_bigball", "Spawn: Giant Ball", ModType::Action, nullptr, [this, spawnPrim, funAim]() {
        float fs = funSpawnScale > 0.05f ? funSpawnScale : 1.f;
        spawnPrim(0, funAim(1.6f * fs), 1.5f * fs, HSVToRGB(0.33f, 0.85f, 1.f), true, Vector3(0, 0, 0));
        Notify("Giant ball spawned", 1.4f);
    });
    AddMod(-1, "fun_bigcube", "Spawn: Giant Cube", ModType::Action, nullptr, [this, spawnPrim, funAim]() {
        float fs = funSpawnScale > 0.05f ? funSpawnScale : 1.f;
        spawnPrim(3, funAim(1.5f * fs), 1.4f * fs, HSVToRGB(0.75f, 0.85f, 1.f), true, Vector3(0, 0, 0));
        Notify("Giant cube spawned", 1.4f);
    });
    AddMod(-1, "fun_ballshower", "Spawn: Ball Shower", ModType::Action, nullptr, [this, spawnPrim, funAim]() {
        Vector3 base = funAim(4.5f);
        float fs = funSpawnScale > 0.05f ? funSpawnScale : 1.f;
        for (int i = 0; i < 10; i++) {
            float a = (float) i * 0.6283f;
            Color c = HSVToRGB((float) (i * 36 % 360) / 360.f, 0.9f, 1.f);
            spawnPrim(0, base + Vector3(std::cos(a) * 0.75f * fs, (float) (i % 3) * 0.4f, std::sin(a) * 0.75f * fs),
                      0.26f * fs, c, true, Vector3(0, -3.f, 0));
        }
        Notify("Ball shower spawned", 1.4f);
    });
    AddMod(-1, "fun_hoop", "Spawn: Floating Hoop", ModType::Action, nullptr, [this, spawnPrim, aimPoint, flatFwd, flatRight]() {
        Vector3 base = aimPoint(4.f) + Vector3(0, 2.2f, 0);
        Vector3 f = flatFwd();
        Vector3 r = flatRight();
        float fs = funSpawnScale > 0.05f ? funSpawnScale : 1.f;
        for (int i = 0; i < 14; i++) {
            float a = (float) i * 0.4488f;
            Color c = HSVToRGB((float) (i * 26 % 360) / 360.f, 0.9f, 1.f);
            spawnPrim(0, base + r * (std::cos(a) * 1.6f * fs) + f * (std::sin(a) * 1.6f * fs), 0.2f * fs, c, false, Vector3(0, 0, 0));
        }
        Notify("Floating hoop spawned", 1.4f);
    });
    AddMod(-1, "fun_torus", "Spawn: Cube Torus", ModType::Action, nullptr, [this, spawnPrim, aimPoint, flatFwd, flatRight]() {
        Vector3 base = aimPoint(4.f) + Vector3(0, 1.8f, 0);
        Vector3 f = flatFwd();
        Vector3 r = flatRight();
        float fs = funSpawnScale > 0.05f ? funSpawnScale : 1.f;
        for (int i = 0; i < 12; i++) {
            float a = (float) i * 0.5236f;
            float rr = 1.3f * fs + 0.35f * std::cos(a * 3.f);
            Color c = HSVToRGB((float) (i * 30 % 360) / 360.f, 0.85f, 1.f);
            spawnPrim(3, base + r * (std::cos(a) * rr) + f * (std::sin(a) * rr) + Vector3(0, std::sin(a * 3.f) * 0.35f, 0),
                      0.24f * fs, c, false, Vector3(0, 0, 0));
        }
        Notify("Cube torus spawned", 1.4f);
    });
    AddMod(-1, "fun_clearspawned", "Clear Spawned Gun Objects", ModType::Action, nullptr, [this]() {
        ClearSpawned();
        Notify("Spawned gun objects cleared", 1.3f);
    });

    // ======================= SETTINGS (9) — 37 extra =======================
    AddSlider(8, "uiscaleslider", "UI Scale Multiplier", 0.5f, 2.f, 0.05f, 1.f, [this](float v) {
        uiScaleMul = v;
        ApplyUiScale();
    }, "x", 2);
    AddSlider(8, "uidistslider", "UI Distance Multiplier", 0.5f, 2.f, 0.05f, 1.f, [this](float v) {
        uiDistMul = v;
        ApplyUiScale();
    }, "x", 2);
    AddMod(8, "descbar", "Hide Description Bar", ModType::Toggle, [this](bool on) {
        showDescBar = !on;
        uiDirtyText = true;
        Notify(on ? "Description bar hidden" : "Description bar shown", 1.3f);
    });
    AddMod(8, "uihaptics", "Hover/Click Haptics", ModType::Toggle, [this](bool on) {
        uiHaptics = on;
        Notify(on ? "UI haptics ON" : "UI haptics OFF", 1.3f);
    });
    auto autoStyleTimer = std::make_shared<float>(0.f);
    AddMod(8, "autostyle", "Auto-Cycle Styles", ModType::Toggle, [this, autoStyleTimer](bool on) {
        *autoStyleTimer = 0.f;
        Notify(on ? "Auto style cycling ON" : "Auto style cycling OFF", 1.3f);
    }, nullptr, nullptr, {}, false, [this, autoStyleTimer](float) {
        if (realNow < *autoStyleTimer) return;
        *autoStyleTimer = realNow + 4.f;
        int n = (uiStyleIdx + 1) % UI_STYLE_COUNT;
        if (auto* m = FindMod("uistyle")) m->cycleIndex = n;
        ApplyUiStyle(n);
    });

    auto themePreset = [this](int idx, const char* name) {
        if (idx < 0 || idx >= THEME_COUNT) idx = 0;
        if (auto* m = FindMod("theme")) m->cycleIndex = idx;
        ApplyTheme(idx);
        Notify(std::string("Theme: ") + name, 1.5f);
    };
    AddMod(8, "theme_galaxy", "Theme: Galaxy", ModType::Action, nullptr, [this, themePreset]() { themePreset(0, "Galaxy"); });
    AddMod(8, "theme_neon", "Theme: Neon", ModType::Action, nullptr, [this, themePreset]() { themePreset(1, "Neon"); });
    AddMod(8, "theme_cyber", "Theme: Cyber", ModType::Action, nullptr, [this, themePreset]() { themePreset(2, "Cyber"); });
    AddMod(8, "theme_sunset", "Theme: Sunset", ModType::Action, nullptr, [this, themePreset]() { themePreset(3, "Sunset"); });
    AddMod(8, "theme_toxic", "Theme: Toxic", ModType::Action, nullptr, [this, themePreset]() { themePreset(4, "Toxic"); });
    AddMod(8, "theme_ice", "Theme: Ice", ModType::Action, nullptr, [this, themePreset]() { themePreset(5, "Ice"); });
    AddMod(8, "theme_blood", "Theme: Blood", ModType::Action, nullptr, [this, themePreset]() { themePreset(6, "Blood"); });
    AddMod(8, "theme_gold", "Theme: Gold", ModType::Action, nullptr, [this, themePreset]() { themePreset(7, "Gold"); });
    AddMod(8, "theme_mono", "Theme: Mono", ModType::Action, nullptr, [this, themePreset]() { themePreset(8, "Mono"); });
    AddMod(8, "theme_emerald", "Theme: Emerald", ModType::Action, nullptr, [this, themePreset]() { themePreset(9, "Emerald"); });
    AddMod(8, "theme_vaporwave", "Theme: Vaporwave", ModType::Action, nullptr, [this, themePreset]() { themePreset(10, "Vaporwave"); });
    AddMod(8, "theme_lava", "Theme: Lava", ModType::Action, nullptr, [this, themePreset]() { themePreset(11, "Lava"); });
    AddMod(8, "theme_frost", "Theme: Frost", ModType::Action, nullptr, [this, themePreset]() { themePreset(12, "Frost"); });
    AddMod(8, "theme_royal", "Theme: Royal", ModType::Action, nullptr, [this, themePreset]() { themePreset(13, "Royal"); });
    AddMod(8, "theme_mint", "Theme: Mint", ModType::Action, nullptr, [this, themePreset]() { themePreset(14, "Mint"); });
    AddMod(8, "theme_candy", "Theme: Candy", ModType::Action, nullptr, [this, themePreset]() { themePreset(15, "Candy"); });
    AddMod(8, "theme_matrix", "Theme: Matrix", ModType::Action, nullptr, [this, themePreset]() { themePreset(16, "Matrix"); });
    AddMod(8, "theme_ocean", "Theme: Ocean", ModType::Action, nullptr, [this, themePreset]() { themePreset(17, "Ocean"); });
    AddMod(8, "theme_amber", "Theme: Amber", ModType::Action, nullptr, [this, themePreset]() { themePreset(18, "Amber"); });
    AddMod(8, "theme_sakura", "Theme: Sakura", ModType::Action, nullptr, [this, themePreset]() { themePreset(19, "Sakura"); });
    AddMod(8, "theme_void", "Theme: Void", ModType::Action, nullptr, [this, themePreset]() { themePreset(20, "Void"); });
    AddMod(8, "theme_aurora", "Theme: Aurora", ModType::Action, nullptr, [this, themePreset]() { themePreset(21, "Aurora"); });
    AddMod(8, "theme_midnight", "Theme: Midnight", ModType::Action, nullptr, [this, themePreset]() { themePreset(22, "Midnight"); });
    AddMod(8, "theme_solar", "Theme: Solar", ModType::Action, nullptr, [this, themePreset]() { themePreset(23, "Solar"); });
    AddMod(8, "theme_crimson", "Theme: Crimson", ModType::Action, nullptr, [this, themePreset]() { themePreset(24, "Crimson"); });
    AddMod(8, "theme_forest", "Theme: Forest", ModType::Action, nullptr, [this, themePreset]() { themePreset(25, "Forest"); });
    AddMod(8, "theme_neonpink", "Theme: Neon Pink", ModType::Action, nullptr, [this, themePreset]() { themePreset(26, "Neon Pink"); });
    AddMod(8, "theme_platinum", "Theme: Platinum", ModType::Action, nullptr, [this, themePreset]() { themePreset(27, "Platinum"); });
    AddMod(8, "theme_cosmic", "Theme: Cosmic", ModType::Action, nullptr, [this, themePreset]() { themePreset(28, "Cosmic"); });
    AddMod(8, "theme_rainbow", "Theme: Rainbow", ModType::Action, nullptr, [this, themePreset]() { themePreset(29, "Rainbow"); });
    AddMod(8, "theme_cobalt", "Theme: Cobalt", ModType::Action, nullptr, [this, themePreset]() { themePreset(30, "Cobalt"); });
    AddMod(8, "theme_magma", "Theme: Magma", ModType::Action, nullptr, [this, themePreset]() { themePreset(31, "Magma"); });
    AddMod(8, "theme_jade", "Theme: Jade", ModType::Action, nullptr, [this, themePreset]() { themePreset(32, "Jade"); });
    AddMod(8, "theme_rosegold", "Theme: Rose Gold", ModType::Action, nullptr, [this, themePreset]() { themePreset(33, "Rose Gold"); });
    AddMod(8, "theme_abyss", "Theme: Abyss", ModType::Action, nullptr, [this, themePreset]() { themePreset(34, "Abyss"); });
    AddMod(8, "theme_citrus", "Theme: Citrus", ModType::Action, nullptr, [this, themePreset]() { themePreset(35, "Citrus"); });
    AddMod(8, "theme_lavender", "Theme: Lavender", ModType::Action, nullptr, [this, themePreset]() { themePreset(36, "Lavender"); });
    AddMod(8, "theme_titanium", "Theme: Titanium", ModType::Action, nullptr, [this, themePreset]() { themePreset(37, "Titanium"); });
    AddMod(8, "theme_firefly", "Theme: Firefly", ModType::Action, nullptr, [this, themePreset]() { themePreset(38, "Firefly"); });
    AddMod(8, "theme_glacier", "Theme: Glacier", ModType::Action, nullptr, [this, themePreset]() { themePreset(39, "Glacier"); });
    AddMod(8, "theme_royalblood", "Theme: Royal Blood", ModType::Action, nullptr, [this, themePreset]() { themePreset(40, "Royal Blood"); });
    AddMod(8, "theme_hologram", "Theme: Hologram", ModType::Action, nullptr, [this, themePreset]() { themePreset(41, "Hologram"); });

    auto stylePreset = [this](int idx) {
        int n = (idx < 0 || idx >= UI_STYLE_COUNT) ? 0 : idx;
        if (auto* m = FindMod("uistyle")) m->cycleIndex = n;
        ApplyUiStyle(n);
    };
    AddMod(8, "style_galaxy", "Style: Galaxy", ModType::Action, nullptr, [stylePreset]() { stylePreset(0); });
    AddMod(8, "style_classic", "Style: Classic", ModType::Action, nullptr, [stylePreset]() { stylePreset(1); });
    AddMod(8, "style_rounded", "Style: Rounded", ModType::Action, nullptr, [stylePreset]() { stylePreset(2); });
    AddMod(8, "style_glass", "Style: Glass", ModType::Action, nullptr, [stylePreset]() { stylePreset(3); });
    AddMod(8, "style_minimal", "Style: Minimal", ModType::Action, nullptr, [stylePreset]() { stylePreset(4); });
    AddMod(8, "style_bold", "Style: Bold", ModType::Action, nullptr, [stylePreset]() { stylePreset(5); });
    AddMod(8, "style_neonpulse", "Style: Neon Pulse", ModType::Action, nullptr, [stylePreset]() { stylePreset(6); });
    AddMod(8, "style_compact", "Style: Compact", ModType::Action, nullptr, [stylePreset]() { stylePreset(7); });
    AddMod(8, "style_aurora", "Style: Aurora", ModType::Action, nullptr, [stylePreset]() { stylePreset(8); });
    AddMod(8, "style_terminal", "Style: Terminal", ModType::Action, nullptr, [stylePreset]() { stylePreset(9); });
    AddMod(8, "style_luxe", "Style: Luxe", ModType::Action, nullptr, [stylePreset]() { stylePreset(10); });

    AddMod(8, "randstyle", "Random Menu Style", ModType::Action, nullptr, [this, stylePreset]() {
        int n = (int) ((tickCount * 3 + (int) (realNow * 7.f) + 1) % UI_STYLE_COUNT);
        if (n < 0) n += UI_STYLE_COUNT;
        stylePreset(n);
    });

    // ======================= COMBAT (6) — 8 extra =======================
    auto diagBlast = [this, nearbyForce, flatFwd, flatRight](float fw, float rt, float hp, const char* msg) {
        Vector3 dir = flatFwd() * fw + flatRight() * rt;
        if (Length(dir) > 0.01f) dir = Normalized(dir);
        int n = nearbyForce(PlayerPos(), blastRadius, 8, (blastPower > 1.f ? blastPower : 25.f) * hp, dir);
        Notify(std::string(msg) + ": " + std::to_string(n) + " objects", 1.5f);
        Haptic(0.5f, 0.06f);
    };
    AddMod(6, "blast_fwdleft", "Blast: Diagonal Forward-Left", ModType::Action, nullptr, [diagBlast]() { diagBlast(1.f, -1.f, 1.5f, "Diagonal blast"); });
    AddMod(6, "blast_fwdright", "Blast: Diagonal Forward-Right", ModType::Action, nullptr, [diagBlast]() { diagBlast(1.f, 1.f, 1.5f, "Diagonal blast"); });
    AddMod(6, "blast_backleft", "Blast: Diagonal Back-Left", ModType::Action, nullptr, [diagBlast]() { diagBlast(-1.f, -1.f, 1.5f, "Diagonal blast"); });
    AddMod(6, "blast_backright", "Blast: Diagonal Back-Right", ModType::Action, nullptr, [diagBlast]() { diagBlast(-1.f, 1.f, 1.5f, "Diagonal blast"); });
    AddMod(6, "blast_vortex", "Blast: Vortex Spin", ModType::Action, nullptr, [this, nearbyForce]() {
        float R = blastRadius > 1.f ? blastRadius : 10.f;
        float p = (spinForce > 0.2f ? spinForce : 8.f) * 2.2f;
        int n = nearbyForce(PlayerPos(), R, 5, p, Vector3(0, 0, 0));
        Notify("Vortex spun " + std::to_string(n) + " objects", 1.5f);
        Haptic(0.5f, 0.06f);
    });
    AddMod(6, "blast_quake", "Blast: Chaos Quake", ModType::Action, nullptr, [this, nearbyForce]() {
        float R = blastRadius > 1.f ? blastRadius : 10.f;
        float p = (blastPower > 1.f ? blastPower : 25.f) * 1.7f;
        int n = nearbyForce(PlayerPos(), R, 4, p, Vector3(0, 0, 0));
        n += nearbyForce(PlayerPos(), R, 9, p * 0.6f, Vector3(0, 0, 0));
        Notify("Quake shook " + std::to_string(n) + " objects", 1.5f);
        Haptic(0.65f, 0.09f);
    });
    AddMod(6, "blast_ceiling", "Blast: Sky Launch", ModType::Action, nullptr, [this, nearbyForce]() {
        float R = (blastRadius > 1.f ? blastRadius : 10.f) * 1.25f;
        float p = (blastPower > 1.f ? blastPower : 25.f) * 2.1f;
        int n = nearbyForce(PlayerPos(), R, 9, p, Vector3(0, 0, 0));
        Notify("Sky launched " + std::to_string(n) + " objects", 1.5f);
        Haptic(0.55f, 0.07f);
    });
    AddMod(6, "blast_floor", "Blast: Ground Slam", ModType::Action, nullptr, [this, nearbyForce]() {
        float R = (blastRadius > 1.f ? blastRadius : 10.f) * 1.2f;
        float p = (blastPower > 1.f ? blastPower : 25.f) * 1.9f;
        int n = nearbyForce(PlayerPos(), R, 3, p, Vector3(0, 0, 0));
        Notify("Ground slammed " + std::to_string(n) + " objects", 1.5f);
        Haptic(0.55f, 0.07f);
    });

    // ======================= AUDIO (7) — 4 extra =======================
    AddMod(7, "audioapply", "Apply Audio Effects Now", ModType::Action, nullptr, [this]() {
        if (audioStates.empty()) ScanAudio();
        nextAudioApply = 0.f;
        ApplyAudio();
        Notify("Audio effects applied", 1.5f);
    });

    // ======================= MOVEMENT (1) — 4 extra =======================
    AddMod(1, "superjump", "Super Jump (Vertical)", ModType::Action, nullptr, [this, boostPlayer]() {
        boostPlayer(Vector3(0, 1, 0), 34.f * (launchPowerMult > 0.1f ? launchPowerMult : 1.f), true, "Super jump!");
    });
    AddMod(1, "superjumpfwd", "Super Jump Forward", ModType::Action, nullptr, [this, boostPlayer, flatFwd]() {
        boostPlayer(flatFwd() + Vector3(0, 0.85f, 0), 26.f * (launchPowerMult > 0.1f ? launchPowerMult : 1.f), true, "Long jump!");
    });
    AddMod(1, "longjump", "Long Jump (Flat)", ModType::Action, nullptr, [this, boostPlayer, flatFwd]() {
        boostPlayer(flatFwd() + Vector3(0, 0.25f, 0), 30.f * (launchPowerMult > 0.1f ? launchPowerMult : 1.f), true, "Long jump!");
    });
    AddMod(1, "rocketjump", "Rocket Jump", ModType::Action, nullptr, [this, boostPlayer]() {
        boostPlayer(Vector3(0, 1, 0), 48.f * (launchPowerMult > 0.1f ? launchPowerMult : 1.f), false, "Rocket jump!");
    });

    // ======================= MAIN (0) — 4 extra =======================
    AddMod(0, "clearnotif", "Clear Notification", ModType::Action, nullptr, [this]() {
        notif.clear();
        notifUntil = 0.f;
        uiDirtyText = true;
    });
    AddMod(0, "resetarm", "Reset Long Arms", ModType::Action, nullptr, [this]() {
        fgArmReachMult = 1.f;
        RestoreArmProxy();
        uniArmMult = 1.f;
        DestroyUniversalArmOverlay();
        if (auto* s = FindMod("armreach")) {
            s->sliderVal = s->sliderDefault;
            if (s->onSlide) s->onSlide(s->sliderVal);
        }
        if (auto* u = FindMod("uniarm")) u->sliderVal = 1.f;
        if (auto* m = FindMod("longarms")) m->enabled = false;
        Notify("Long arms reset", 1.5f);
    });
    AddMod(0, "resetesp", "Reset ESP & Tracers", ModType::Action, nullptr, [this]() {
        for (const char* id : {"esp", "tracers", "esp_self", "esp_tags"}) {
            if (auto* m = FindMod(id)) {
                if (m->enabled) { m->enabled = false; if (m->onToggle) m->onToggle(false); }
            }
        }
        espEnabled = false;
        tracersEnabled = false;
        espSelfOn = false;
        espTagsOn = false;
        ResetNetPrefabScanner();
        overlayCleanupPending = true;
        uiDirtyText = true;
        Notify("ESP, tags, tracers & net prefab scanner reset", 1.7f);
    });

    // __UM_MORE_MODS_CONTINUE__
}

// ===========================================================================
// Universal extras (Fly modes, universal platforms, soundboard, universal
// size changer, universal arm reach). Added to the shared base categories so
// they are available in every supported game and in the generic fallback.
// ===========================================================================
void Menu::BuildUniversalExtras() {
    // ---------------- Fly modes (Movement) ----------------
    AddMod(1, "flymode", "Fly Mode", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        int i = idx < 0 ? 0 : (idx > 4 ? 0 : idx);
        flyMode = i;
        static const char* kNames[] = {"Normal (Sticks)", "Smooth (Velocity)", "Trigger Boost (Hold RT)",
                                       "3D Look Flight", "Glide"};
        Notify(std::string("Fly mode: ") + kNames[i], 1.6f);
    }, {"Normal (Sticks)", "Smooth (Velocity)", "Trigger Boost (Hold RT)", "3D Look Flight", "Glide"},
           false, nullptr,
           "Selects how Fly moves your player while Fly is enabled: Normal snaps position with the sticks; Smooth drives Rigidbody velocity for collision-friendly flight; Trigger Boost rockets along camera aim while holding trigger; 3D Look Flight moves along full camera pitch; Glide auto-moves forward with a gentle sink unless climbing.");
    auto bumpFly = [this](float d) {
        float v = flySpeed + d;
        if (v < 6.f) v = 6.f;
        if (v > 40.f) v = 40.f;
        flySpeed = v;
        if (auto* s = FindMod("flyspeed")) s->sliderVal = v;
        char b[64];
        snprintf(b, sizeof(b), "Fly speed %.0f", v);
        Notify(b, 1.3f);
    };
    AddMod(1, "flyspeedup", "Fly Speed +", ModType::Action, nullptr, [bumpFly]() { bumpFly(1.f); },
           nullptr, {}, false, nullptr, "Increases Fly Speed by 1 (6-40) and syncs the Fly Speed slider.");
    AddMod(1, "flyspeeddown", "Fly Speed -", ModType::Action, nullptr, [bumpFly]() { bumpFly(-1.f); },
           nullptr, {}, false, nullptr, "Decreases Fly Speed by 1 (6-40) and syncs the Fly Speed slider.");

    // ---------------- Universal arm changer (Movement) ----------------
    AddSlider(1, "uniarm", "Universal Arm Reach", 1.f, 4.f, 0.1f, 1.f, [this](float v) {
        ApplyUniversalArms(v);
    }, "x", 1,
        "Universal arm length (1x-4x). In Gorilla Tag and Fearing Gorilla this uses the native arm reach/proxy system. In every other Unity game it draws glowing elongated arm overlays from your shoulders to stretched hand positions using tracked hands (or controller estimates).");
    AddMod(1, "uniarm_reset", "Reset Universal Arms", ModType::Action, nullptr, [this]() {
        if (auto* u = FindMod("uniarm")) u->sliderVal = 1.f;
        ApplyUniversalArms(1.f);
        Notify("Universal arm reach reset", 1.5f);
    }, nullptr, {}, false, nullptr,
        "Resets Universal Arm Reach to 1x and removes the stretched arm overlay / native long-arm tuning.");

    // ---------------- Universal size changer (Player) ----------------
    AddSlider(2, "unisize", "Universal Size", 0.25f, 3.f, 0.05f, 1.f, [this](float v) {
        if (auto* s = FindMod("playerscaleslider")) s->sliderVal = v;
        ApplyUniversalSize(v);
    }, "x", 2,
        "Universal player size slider (0.25x-3x). Gorilla Tag uses native scaleMultiplier, Fearing Gorilla uses its size field, and AC / TDiB / Dumb / any unknown Unity game scales the bound player root transform from a saved baseline, restoring it at 1x or on reset.");
    AddMod(2, "unisize_preset", "Size Preset", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        static const float k[] = {1.f, 0.25f, 0.5f, 0.75f, 1.25f, 1.5f, 2.f, 3.f};
        float mult = k[idx < 8 ? idx : 0];
        if (auto* u = FindMod("unisize")) u->sliderVal = mult;
        if (auto* s = FindMod("playerscaleslider")) s->sliderVal = mult;
        ApplyUniversalSize(mult);
        char b[64];
        snprintf(b, sizeof(b), "Player size %.2fx", mult);
        Notify(b, 1.4f);
    }, {"1x", "0.25x", "0.5x", "0.75x", "1.25x", "1.5x", "2x", "3x"}, false, nullptr,
        "Quick universal player size presets from 0.25x to 3x; applies immediately and syncs the Universal Size and Player Size sliders.");
    AddMod(2, "unisize_reset", "Reset Universal Size", ModType::Action, nullptr, [this]() {
        if (auto* u = FindMod("unisize")) u->sliderVal = 1.f;
        if (auto* p = FindMod("unisize_preset")) p->cycleIndex = 0;
        if (auto* s = FindMod("playerscaleslider")) s->sliderVal = 1.f;
        if (auto* m = FindMod("pscale")) m->cycleIndex = 0;
        ApplyUniversalSize(1.f);
        Notify("Universal size reset", 1.5f);
    }, nullptr, {}, false, nullptr,
        "Resets Universal Size, Size Preset, Player Size and Player Size Slider to 1x and restores the captured player scale baseline.");

    // ---------------- Universal platforms (Movement) ----------------
    AddMod(1, "plat_hands", "Platforms (Hands - Universal)", ModType::Toggle, [this](bool on) {
        coolPlatUniOn = on;
        CoolPlatformsSetEnabled(6, on);
        Notify(on ? "Universal hand platforms ON (hold grip)" : "Universal hand platforms OFF", 1.7f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Hold left or right grip to spawn a solid neon cool platform under that hand in ANY Unity game, including games without their own platform tab. Uses Platform Color styles and Platform Size.");
    AddMod(1, "plat_aim", "Spawn Platform at Aim", ModType::Action, nullptr, [this]() {
        SpawnCoolPlatformAtAim();
    }, nullptr, {}, false, nullptr,
        "Raycasts from your aim/camera (fallback 4.5m ahead) and spawns a solid neon cool platform at the hit point. Honors Platform Size and Platform Color in every game.");
    AddMod(1, "plat_stairs", "Spawn Platform Stairs (4)", ModType::Action, nullptr, [this]() {
        SpawnCoolPlatformStairs();
    }, nullptr, {}, false, nullptr,
        "Spawns four ascending neon platforms along your aim direction starting at the aim hit (or 4.5m ahead), handy for climbing in any Unity game. Honors Platform Size and Platform Color.");
    AddMod(1, "plat_clear", "Clear Spawned Platforms", ModType::Action, nullptr, [this]() {
        ClearCoolPlatformsSpawned();
    }, nullptr, {}, false, nullptr,
        "Destroys every platform spawned by the shared cool-platform system (feet, aim, stairs, gun) while leaving hand platforms and world objects intact.");

    // ---------------- Soundboard (Audio) ----------------
    static const char* kSbLabels[SB_COUNT] = {
        "Airhorn", "Bell", "Coin", "Laser", "Boing", "Alarm",
        "Drum", "Chime", "Trombone", "Power Up", "Quack", "Fanfare"
    };
    AddMod(7, "sbsound", "Soundboard: Select Sound", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        int i = idx < 0 ? 0 : (idx >= SB_COUNT ? 0 : idx);
        sbSelected = i;
        static const char* kNames[SB_COUNT] = {
            "Airhorn", "Bell", "Coin", "Laser", "Boing", "Alarm",
            "Drum", "Chime", "Trombone", "Power Up", "Quack", "Fanfare"
        };
        if (sbLoopOn && sbSource && IsAlive(sbSource) && sbClips[i] && AS_set_clip.valid()) {
            if (AS_Stop.valid()) CallI<void>(AS_Stop, sbSource);
            CallI<void>(AS_set_clip, sbSource, sbClips[i]);
            if (AS_set_loop.valid()) CallI<void>(AS_set_loop, sbSource, true);
            if (AS_set_volume.valid()) {
                float sv = sbVolume < 0.f ? 0.f : (sbVolume > 1.f ? 1.f : sbVolume);
                CallI<void>(AS_set_volume, sbSource, sv);
            }
            if (AS_Play.valid()) CallI<void>(AS_Play, sbSource);
        }
        Notify(std::string("Soundboard selected: ") + kNames[i], 1.5f);
    }, {"Airhorn", "Bell", "Coin", "Laser", "Boing", "Alarm", "Drum", "Chime", "Trombone",
        "Power Up", "Quack", "Fanfare"}, false, nullptr,
        "Chooses the active synthesized soundboard sound (12 procedural clips: Airhorn, Bell, Coin, Laser, Boing, Alarm, Drum, Chime, Trombone, Power Up, Quack, Fanfare). Use Soundboard: Play Selected or a direct sound button to play it; changing this while looping switches the looped sound.");
    AddMod(7, "sbplay", "Soundboard: Play Selected", ModType::Action, nullptr, [this]() {
        PlaySoundboard(sbSelected, 1.f);
    }, nullptr, {}, false, nullptr,
        "Plays the sound currently selected in Soundboard: Select Sound on the local 2D soundboard AudioSource at the Soundboard Volume.");
    AddMod(7, "sbrand", "Soundboard: Random Sound", ModType::Action, nullptr, [this]() {
        static uint32_t rng = 0x9E3779B9u;
        rng = rng * 1664525u + 1013904223u + (uint32_t) (tickCount & 0xFFFF);
        int i = (int) ((rng >> 16) % (uint32_t) SB_COUNT);
        sbSelected = i;
        if (auto* m = FindMod("sbsound")) m->cycleIndex = i;
        PlaySoundboard(i, 1.f);
        static const char* kNames[SB_COUNT] = {
            "Airhorn", "Bell", "Coin", "Laser", "Boing", "Alarm",
            "Drum", "Chime", "Trombone", "Power Up", "Quack", "Fanfare"
        };
        Notify(std::string("Soundboard: ") + kNames[i], 1.3f);
    }, nullptr, {}, false, nullptr,
        "Picks a pseudo-random soundboard clip, syncs the selector and plays it once.");
    AddMod(7, "sbloop", "Soundboard: Loop Selected", ModType::Toggle, [this](bool on) {
        if (!on) {
            StopSoundboardLoop();
            Notify("Soundboard loop OFF", 1.2f);
            return;
        }
        if (!sbOk || !sbSource || !IsAlive(sbSource)) {
            InitSoundboard();
            if (!sbOk || !sbSource || !IsAlive(sbSource)) {
                if (auto* m = FindMod("sbloop")) m->enabled = false;
                Notify("Soundboard unavailable", 1.8f);
                return;
            }
        }
        int i = sbSelected < 0 ? 0 : (sbSelected >= SB_COUNT ? 0 : sbSelected);
        if (!sbClips[i] || !AS_Play.valid() || !AS_set_clip.valid()) {
            if (auto* m = FindMod("sbloop")) m->enabled = false;
            Notify("Soundboard loop unavailable", 1.8f);
            return;
        }
        if (AS_Stop.valid()) CallI<void>(AS_Stop, sbSource);
        CallI<void>(AS_set_clip, sbSource, sbClips[i]);
        if (AS_set_loop.valid()) CallI<void>(AS_set_loop, sbSource, true);
        if (AS_set_volume.valid()) {
            float sv = sbVolume < 0.f ? 0.f : (sbVolume > 1.f ? 1.f : sbVolume);
            CallI<void>(AS_set_volume, sbSource, sv);
        }
        if (AS_set_pitch.valid()) CallI<void>(AS_set_pitch, sbSource, 1.f);
        CallI<void>(AS_Play, sbSource);
        sbLoopOn = true;
        static const char* kNames[SB_COUNT] = {
            "Airhorn", "Bell", "Coin", "Laser", "Boing", "Alarm",
            "Drum", "Chime", "Trombone", "Power Up", "Quack", "Fanfare"
        };
        Notify(std::string("Soundboard loop ON: ") + kNames[i], 1.6f);
    }, nullptr, nullptr, {}, false, nullptr,
        "Loops the selected synthesized soundboard clip on the dedicated 2D soundboard AudioSource until disabled, Stop is used, or Reset All Mods runs.");
    AddSlider(7, "sbvol", "Soundboard Volume", 0.f, 100.f, 5.f, 80.f, [this](float v) {
        sbVolume = v < 0.f ? 0.f : (v > 100.f ? 1.f : v / 100.f);
        if (sbSource && IsAlive(sbSource) && AS_set_volume.valid())
            CallI<void>(AS_set_volume, sbSource, sbVolume);
    }, "%", 0,
        "Output volume for soundboard one-shots and looping playback (0-100%). Independent from UI sound effects and game audio mods.");
    AddMod(7, "sb_stop", "Soundboard: Stop", ModType::Action, nullptr, [this]() {
        StopSoundboardLoop();
        if (auto* m = FindMod("sbloop")) m->enabled = false;
        Notify("Soundboard stopped", 1.2f);
    }, nullptr, {}, false, nullptr,
        "Stops the soundboard loop immediately and disables the Soundboard: Loop Selected toggle.");

    static const char* kSbActionIds[SB_COUNT] = {
        "sb_airhorn", "sb_bell", "sb_coin", "sb_laser", "sb_boing", "sb_alarm",
        "sb_drum", "sb_chime", "sb_trombone", "sb_powerup", "sb_quack", "sb_fanfare"
    };
    static const char* kSbActionDescs[SB_COUNT] = {
        "Plays the synthesized Airhorn sound once on the local soundboard AudioSource.",
        "Plays the synthesized Bell sound once on the local soundboard AudioSource.",
        "Plays the synthesized Coin pickup sound once on the local soundboard AudioSource.",
        "Plays the synthesized Laser zap once on the local soundboard AudioSource.",
        "Plays the synthesized springy Boing once on the local soundboard AudioSource.",
        "Plays the synthesized two-tone Alarm once on the local soundboard AudioSource.",
        "Plays the synthesized Drum hit once on the local soundboard AudioSource.",
        "Plays the synthesized ascending Chime once on the local soundboard AudioSource.",
        "Plays the synthesized descending Trombone once on the local soundboard AudioSource.",
        "Plays the synthesized rising Power Up once on the local soundboard AudioSource.",
        "Plays the synthesized Quack once on the local soundboard AudioSource.",
        "Plays the synthesized victory Fanfare once on the local soundboard AudioSource."
    };
    for (int i = 0; i < SB_COUNT; i++) {
        std::string label = std::string("Soundboard: ") + kSbLabels[i];
        AddMod(7, kSbActionIds[i], label.c_str(), ModType::Action, nullptr,
               [this, i]() { PlaySoundboard(i, 1.f); }, nullptr, {}, false, nullptr,
               kSbActionDescs[i]);
    }

    // ---------------- Custom Soundboard (uploaded sounds + mic routing) ----------------
    AddMod(7, "sb_custom", "Soundboard: Custom Sound", ModType::Cycle, nullptr, nullptr, [this](int idx) {
        SB::SelectIndex(idx);
    }, {"No files - use Upload Server"}, false, nullptr,
        "Selects an uploaded custom sound from the Soundboard folder. Turn on Soundboard: Upload Server and open the displayed URL in a browser to upload WAV, MP3, OGG or FLAC files, then play the selected sound through your microphone or preview it locally.");
    AddMod(7, "sb_custom_play", "Soundboard: Play Custom (Mic)", ModType::Action, nullptr, [this]() {
        if (auto* lm = FindMod("sb_custom_loop")) lm->enabled = false;
        SB::PlayMic(SB::SelectedIndex(), false);
    }, nullptr, {}, false, nullptr,
        "Decodes the selected uploaded sound and plays it once through your Kord microphone voice stream at high quality (Opus 64 kbps, 16 kHz mono). Join a private lobby first; the original microphone clip is restored when playback stops or Reset All Mods runs. Use Play Custom & Hear to also hear it locally at the same time.");
    AddMod(7, "sb_custom_preview", "Soundboard: Hear Custom (Local)", ModType::Action, nullptr, [this]() {
        SB::PlayPreview(SB::SelectedIndex(), false);
    }, nullptr, {}, false, nullptr,
        "Plays the selected uploaded sound locally on the headset soundboard AudioSource so only you hear it, without using the microphone or network. Supports WAV, MP3, OGG and FLAC files. Use Play Custom & Hear to also send it through your microphone at the same time.");
    AddMod(7, "sb_custom_hear", "Soundboard: Play Custom & Hear", ModType::Action, nullptr, [this]() {
        if (auto* lm = FindMod("sb_custom_loop")) lm->enabled = false;
        SB::PlayBoth(SB::SelectedIndex(), false);
    }, nullptr, {}, false, nullptr,
        "Plays the selected uploaded custom sound through your Kord microphone voice stream and at the same time on the headset so you can hear exactly what others hear. Join a private lobby for mic playback; Stop Custom cancels both. If the microphone voice is unavailable it falls back to local hearing only.");
    AddMod(7, "sb_custom_loop", "Soundboard: Loop Custom (Mic)", ModType::Toggle, [this](bool on) {
        if (!on) {
            SB::StopMic(true);
            Notify("Custom mic loop OFF", 1.2f);
            return;
        }
        if (!SB::PlayMic(SB::SelectedIndex(), true)) {
            if (auto* lm = FindMod("sb_custom_loop")) lm->enabled = false;
        }
    }, nullptr, nullptr, {}, false, nullptr,
        "Loops the selected uploaded sound through your Kord microphone voice stream until disabled, Stop Custom is used, or Reset All Mods runs. Changing the selected custom sound while looping switches the loop to the new file.");
    AddMod(7, "sb_custom_stop", "Soundboard: Stop Custom", ModType::Action, nullptr, [this]() {
        SB::StopAll();
        if (auto* lm = FindMod("sb_custom_loop")) lm->enabled = false;
        Notify("Custom soundboard stopped", 1.6f);
    }, nullptr, {}, false, nullptr,
        "Stops custom microphone playback, robot voice speech and local preview immediately, restores the original Kord microphone AudioClip, and disables the Loop Custom (Mic) toggle.");
    AddSlider(7, "sb_custom_vol", "Soundboard: Custom Gain", 0.f, 200.f, 5.f, 100.f, [this](float v) {
        SB::SetGain(v);
    }, "%", 0,
        "Playback gain for uploaded custom sounds from 0 to 200 percent (default 100). Applies live to microphone routing and local preview; samples are limited to avoid clipping.");
    Mod* netMod = AddMod(7, "sb_custom_net", "Web GUI + Soundboard Server", ModType::Toggle, [this](bool on) {
        if (!on) {
            SB::SetAutoStart(false);
            SB::StopServer();
            Notify("Web GUI server OFF", 1.6f);
            return;
        }
        SB::SetAutoStart(true);
        if (!SB::StartServer()) {
            Notify("Web GUI server failed to start - retrying in background", 2.6f);
        }
    }, nullptr, nullptr, {}, false, nullptr,
        "Always-on local web control panel on port 8088 (auto-starts ~2s after the menu loads and retries if stopped). Opens a full headset control panel in any browser on the same Wi-Fi: upload/manage custom sounds, play through the mic or locally, robot-voice text-to-speech, and a Menu Control tab with live access to every category, group, toggle, cycle, slider and action, plus theme/style switching, open/close, recenter, reset and panic. Turning this toggle off stops the server and disables auto-start; turn it back on to restart it. Uploaded files are saved to the game's Soundboard folder.");
    if (netMod) {
        netMod->enabled = true;
        netMod->dynLabel = []() {
            return std::string("Web GUI Control: ") + (SB::ServerRunning() ? SB::UploadUrl() : std::string("starting..."));
        };
    }
    AddMod(7, "sb_custom_refresh", "Soundboard: Refresh Files", ModType::Action, nullptr, [this]() {
        SB::RefreshFiles(true);
    }, nullptr, {}, false, nullptr,
        "Rescans the Soundboard folder for uploaded WAV, MP3, OGG and FLAC files and updates the Custom Sound selector. Use after uploading from a browser or pushing files with adb.");
    AddMod(7, "sb_tts_repeat", "Soundboard: Repeat Robot Voice", ModType::Action, nullptr, [this]() {
        SB::RepeatLastTts();
    }, nullptr, {}, false, nullptr,
        "Speaks the last robot-voice phrase again through your Kord microphone. Phrases can be typed in-game with Soundboard: Type Robot Voice or on the Soundboard web page Robot Voice box.");
    Mod* ttsTypeMod = AddMod(7, "sb_tts_type", "Soundboard: Type Robot Voice", ModType::Action, nullptr, [this]() {
        SB::OpenTtsKeyboard();
    }, nullptr, {}, false, nullptr,
        "Opens the built-in robot voice keyboard right on the menu panel. Point at the letter keys and pull Trigger to type words, use BACKSPACE or CLEAR to edit, then press DONE to save or CANCEL to restore the previous words. After saving, use Soundboard: Play Robot Voice (Mic) to speak through your microphone or Soundboard: Play & Hear Robot Voice to listen locally on the headset. The web page Robot Voice box also still works.");
    if (ttsTypeMod) {
        ttsTypeMod->dynLabel = []() {
            std::string text = SB::TypedTtsText();
            if (text.size() > 34) text = text.substr(0, 32) + "..";
            if (SB::TtsKeyboardOpen())
                return std::string("Robot Voice Text [typing]: ") + (text.empty() ? std::string("...") : text);
            if (text.empty()) return std::string("Robot Voice Text: (tap to type)");
            return "Robot Voice Text: " + text;
        };
        ttsTypeMod->dynValue = []() {
            return std::string(SB::TtsKeyboardOpen() ? "TYPING" : "TYPE");
        };
    }
    AddMod(7, "sb_tts_play", "Soundboard: Play Robot Voice (Mic)", ModType::Action, nullptr, [this]() {
        SB::SpeakTypedTts(1);
    }, nullptr, {}, false, nullptr,
        "Speaks the typed robot-voice words off-line through your Kord microphone voice stream at high quality (Opus 64 kbps, 16 kHz mono). Type words first with Soundboard: Type Robot Voice and press DONE to save; join a private lobby so others can hear it. Your original microphone clip is restored when speech finishes or Stop Custom is used.");
    AddMod(7, "sb_tts_hear", "Soundboard: Play & Hear Robot Voice", ModType::Action, nullptr, [this]() {
        SB::SpeakTypedTts(2);
    }, nullptr, {}, false, nullptr,
        "Plays the typed robot-voice words locally on the headset soundboard so you can hear exactly what they sound like without using the microphone or network. Type words first with Soundboard: Type Robot Voice and press DONE to save. Use Soundboard: Stop Custom to cancel it.");
}

} // namespace UM

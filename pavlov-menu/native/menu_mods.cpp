#include "menu_mods.hpp"

#include <algorithm>
#include <unordered_set>

namespace pvui {
namespace {

ModDef toggle(std::string id, std::string name, std::string desc, const char* badge = "LOCAL", bool risky = false) {
    ModDef m;
    m.id = std::move(id);
    m.name = std::move(name);
    m.desc = std::move(desc);
    m.type = ModType::Toggle;
    m.badge = badge;
    m.risky = risky;
    return m;
}

// Option-list rows. `asDropdown` keeps the registry call spelled cycle(...) so
// tools/check_mods.py still counts every choice row, while selecting Dropdown
// rendering (popup list) in the UI.
ModDef cycle(std::string id, std::string name, std::string desc, std::vector<std::string> options,
             int defaultIndex = 0, const char* badge = "LOCAL", bool risky = false, bool asDropdown = false) {
    ModDef m;
    m.id = std::move(id);
    m.name = std::move(name);
    m.desc = std::move(desc);
    m.type = asDropdown ? ModType::Dropdown : ModType::Cycle;
    m.options = std::move(options);
    const int lastIdx = m.options.empty() ? 0 : int(m.options.size()) - 1;
    m.defaultValue = float(std::clamp(defaultIndex, 0, lastIdx));
    m.badge = badge;
    m.risky = risky;
    return m;
}

ModDef slider(std::string id, std::string name, std::string desc, float minValue, float maxValue, float defaultValue,
              const char* badge = "LOCAL", bool risky = false) {
    ModDef m;
    m.id = std::move(id);
    m.name = std::move(name);
    m.desc = std::move(desc);
    m.type = ModType::Slider;
    m.minValue = minValue;
    m.maxValue = maxValue;
    m.defaultValue = defaultValue;
    m.step = (maxValue - minValue) / 100.f;
    m.badge = badge;
    m.risky = risky;
    return m;
}

ModDef action(std::string id, std::string name, std::string desc, const char* badge = "ACTION", bool risky = false) {
    ModDef m;
    m.id = std::move(id);
    m.name = std::move(name);
    m.desc = std::move(desc);
    m.type = ModType::Action;
    m.badge = badge;
    m.risky = risky;
    return m;
}

std::vector<CategoryDef> build_categories() {
    std::vector<CategoryDef> cats;

    // 0 — Main is rendered as a status / quick-action dashboard by menu_ui.
    cats.push_back({"main", "Main", "Headline features, quick toggles and session status.", {}});

    // 1 — Player (local survivability, pawn state and lobby helpers)
    {
        CategoryDef c{"player", "Player", "Local survivability, pawn state, body scale and lobby helpers.", {}};
        c.mods.push_back(toggle("player_godmode", "God Mode",
            "Pins your local health component to max health, clears the dead flag, zeroes its incoming damage multiplier and sets pawn invulnerability while active. Client-side only; server kill volumes and round resets can still apply."));
        c.mods.push_back(toggle("player_infinitearmor", "Infinite Armor",
            "Holds your pawn's Armour and HelmetArmour values at 100 or above while active, then restores the captured baseline."));
        c.mods.push_back(toggle("player_noslow", "Ignore Slow Effects",
            "Neutralises PavlovPawn SlowMultiplier, MaxSlowDuration and HitSlowDuration on your local pawn so slows no longer drag your movement, then restores the captured baselines."));
        c.mods.push_back(toggle("player_cameraclip", "No Camera Clip",
            "Disables PavlovPawn bCameraClipProtectionEnabled and clears VRPawn bCameraClip while active so your view is not faded or pushed back when your head enters geometry. Restores the captured bool baselines when disabled.",
            "LOCAL"));
        c.mods.push_back(slider("player_playspace", "Play Space Limit",
            "Multiplies your local pawn's PlaySpaceLimits vector to enlarge the allowed room-scale boundary. 1.0x restores the captured baseline.",
            1.0f, 10.0f, 1.0f));
        c.mods.push_back(toggle("player_oob", "Out-of-Bounds Bypass",
            "Disables VRPawn bOOBEnabled, clears PavlovPawn bUnderPlaySpaceExploit and holds PlaySpaceExploitKillDelay at one hour while active. Restores the captured bool and delay baselines when disabled."));
        c.mods.push_back(slider("op_bodyscale", "Giant / Tiny Mode",
            "Scales your local pawn RootComponent RelativeScale3D from 0.25x to 3.0x for a tiny or giant body. May be reset by the game on respawn or teleport; 1x restores the captured scale.",
            0.25f, 3.0f, 1.0f, "RISK", true));
        c.mods.push_back(toggle("player_virtualstock", "Virtual Stock",
            "Enables PavlovPlayerState bVirtualStock on your local player state so two-handed weapons brace against a virtual shoulder. Restores the captured baseline when disabled."));
        c.mods.push_back(toggle("player_vignette", "No Motion Vignette",
            "Zeroes MovementVignetteComponent IntensityMultiplier, Intensity and TargetIntensity on your local pawn so motion vignette darkening never appears. Restores all three captured baselines when disabled."));
        c.mods.push_back(slider("player_spawnprotect", "Spawn Protection",
            "Overrides PavlovPawn SpawnProtectionDuration in seconds (0 disables spawn protection, 60 holds a long window). The 5.0 s default leaves the game value untouched and restores the captured baseline.",
            0.0f, 60.0f, 5.0f));
        c.mods.push_back(toggle("player_silentsteps", "Silent Footsteps",
            "Raises PavlovPawn FootStepInterval and MinFootStepInterval to 30 seconds while active so your local footsteps stop triggering sounds and haptics, restoring the captured baselines when disabled."));
        c.mods.push_back(toggle("player_infinitecash", "Infinite Cash",
            "Holds your local PavlovPlayerState Cash field at 99999 in modes that use the buy menu."));
        c.mods.push_back(toggle("player_instantrespawn", "Instant Respawn",
            "Sets your PavlovPlayerState RespawnCountdown and ExtraRespawnCountdown to zero so you re-enter the round immediately."));
        c.mods.push_back(slider("player_healthregen", "Health Regeneration",
            "Regenerates your local VHealthComponent Health toward MaxHealth at this many HP per second while alive. 0 leaves health untouched; disabling restores the captured baseline only if the game has not changed Health since our last write.",
            0.0f, 100.0f, 0.0f));
        c.mods.push_back(slider("player_maxhealth", "Max Health",
            "Multiplies your local VHealthComponent MaxHealth from 0.5x to 5.0x. 1.0x restores the captured baseline. God Mode and healing still cap at the resulting maximum.",
            0.5f, 5.0f, 1.0f, "RISK", true));
        c.mods.push_back(slider("player_damagetaken", "Damage Taken",
            "Multiplies your local VHealthComponent incoming damage multiplier from 0x to 2x. 0 ignores damage, 1.0x restores the captured baseline; God Mode overrides this while active.",
            0.0f, 2.0f, 1.0f, "RISK", true));
        c.mods.push_back(slider("player_falldamagescale", "Fall Damage Scale",
            "Scales PavlovMovementComponent FallDamage from 0x to 3x. 0.0x is equivalent to No Fall Damage for the damage field only; 1.0x restores the captured baseline. No Fall Damage overrides this while active.",
            0.0f, 3.0f, 1.0f));
        c.mods.push_back(slider("player_footsteprate", "Footstep Interval",
            "Multiplies PavlovPawn FootStepInterval and MinFootStepInterval from 0.25x to 4x (below 1x steps more often, above 1x less often). 1.0x restores both captured baselines; Silent Footsteps overrides this while active.",
            0.25f, 4.0f, 1.0f));
        c.mods.push_back(slider("player_vignettescale", "Motion Vignette Scale",
            "Scales MovementVignetteComponent IntensityMultiplier, Intensity and TargetIntensity from 0x to 1.5x. 0 removes the vignette, 1.0x restores the captured baselines; No Motion Vignette overrides this while active.",
            0.0f, 1.5f, 1.0f));
        c.mods.push_back(toggle("player_lefthanded", "Left-Handed Mode",
            "Clears PavlovPlayerState bRightHanded while active so the avatar switches to its left-handed pose and equipment layout. Restores the captured baseline when disabled; the game may reset it on respawn."));
        c.mods.push_back(slider("player_armorregenspd", "Armor Regeneration",
            "Regenerates your local PavlovPawn Armour and HelmetArmour toward 100 at this many points per second while below 100. 0 disables regeneration; Infinite Armor overrides this while active.",
            0.0f, 100.0f, 0.0f));
        c.mods.push_back(slider("player_heightoffset", "Player Height Offset",
            "Scales VRPawn HeightOffsetScale from 0.7x to 1.3x to fine-tune your in-game eye height. 1.0x restores the captured baseline.",
            0.7f, 1.3f, 1.0f));
        c.mods.push_back(slider("player_teleportfade", "Teleport Fade Duration",
            "Scales VRPawn TeleportFadeDuration from 0x to 2x. 0 removes the teleport fade, 1.0x restores the captured baseline.",
            0.0f, 2.0f, 1.0f));
        c.mods.push_back(cycle("player_namespoof", "Name Spoofer / Hider",
            "Rewrites your local PavlovPlayerState PlayerNamePrivate in place: Hide Name replaces it with invisible zero-width characters, while the Spoof options show Guest, Player or Bot to other players in private lobbies. Restores the original name when turned off or when your player state changes.",
            {"Off", "Hide Name", "Spoof: Guest", "Spoof: Player", "Spoof: Bot"}, 0, "RISK", true, true));
        cats.push_back(std::move(c));
    }

    // 2 — Movement (jump-free: Pavlov has no jump)
    {
        CategoryDef c{"movement", "Movement", "Jump, gravity, friction and flight tuning for your pawn.", {}};
        c.mods.push_back(slider("movement_speed", "Move Speed",
            "Multiplies your pawn's maximum walking speed from 0.25x to 25x (below 0.5x works as slow walk). Values above 2x can trigger server movement checks.",
            0.25f, 25.0f, 1.0f, "RISK", true));
        c.mods.push_back(slider("movement_sprint", "Sprint Speed",
            "Multiplies SprintSpeedMultiplier independently of walking speed.", 0.25f, 5.0f, 1.0f, "RISK", true));
        c.mods.push_back(slider("movement_sprintaccel", "Sprint Acceleration",
            "Multiplies PavlovMovementComponent SprintAccelerationMultiplier so sprinting reaches top speed faster or slower. Restores the captured baseline at 1.0x.",
            0.25f, 5.0f, 1.0f));
        c.mods.push_back(slider("movement_crouch", "Crouch Speed",
            "Multiplies crouched movement speed so you can move at walking pace while crouched.", 0.25f, 4.0f, 1.0f));
        c.mods.push_back(toggle("movement_fly", "Fly Mode",
            "Switches your character to proper flying movement. Left thumbstick moves horizontally relative to where you look; right thumbstick up/down ascends or descends. Release the sticks to hover. Restores movement mode, velocity and captured bounds when disabled; flight input pauses while the menu is open."));
        c.mods.push_back(slider("movement_flyspeed", "Fly Speed",
            "Sets maximum flight speed in meters per second while Fly Mode is active (left stick horizontal, right stick vertical).", 1.0f, 30.0f, 8.0f));
        c.mods.push_back(toggle("movement_aircontrol", "Full Air Control",
            "Allows full directional acceleration while airborne instead of the restricted default air control."));
        c.mods.push_back(slider("movement_aircontrolboost", "Air Control Boost",
            "Multiplies CharacterMovement AirControlBoostMultiplier so air steering ramps up faster. 1x restores the captured baseline.",
            1.0f, 5.0f, 1.0f));
        c.mods.push_back(slider("movement_crouchheight", "Crouch Height",
            "Scales CharacterMovement CrouchedHalfHeight so your crouched capsule is shorter or taller (0.5x-2x). 1x restores the captured baseline.",
            0.5f, 2.0f, 1.0f));
        c.mods.push_back(cycle("movement_friction", "Ground Friction",
            "Chooses the ground friction preset: Normal leaves the game values untouched, Ice Skating sets GroundFriction to 0.05, and Zero Friction removes ground friction and braking entirely. Normal restores the captured baselines.",
            {"Normal", "Ice Skating", "Zero Friction"}, 0));
        c.mods.push_back(toggle("movement_stepheight", "High Step Height",
            "Raises MaxStepHeight so your pawn walks over ledges and curbs without needing a jump."));
        c.mods.push_back(toggle("movement_instantstop", "Instant Stop",
            "Raises walking braking deceleration so you stop on the exact frame you release the thumbstick."));
        c.mods.push_back(slider("movement_accel", "Acceleration",
            "Multiplies MaxAcceleration so you reach top speed faster or drift longer after changing direction.",
            0.25f, 5.0f, 1.0f));
        c.mods.push_back(slider("movement_adsspeed", "ADS Move Speed",
            "Multiplies ADSSpeedMultiplier so aiming down sights slows your movement less or more. 2.5x reaches normal walking pace; 1.0x restores the captured baseline.",
            0.25f, 5.0f, 1.0f));
        c.mods.push_back(toggle("movement_steepslopes", "Steep Slopes",
            "Raises WalkableFloorAngle to at least 80 degrees and sets WalkableFloorZ to its cosine so steep ramps and slopes count as walkable. Restores both captured baselines."));
        c.mods.push_back(toggle("movement_airmomentum", "Air Momentum",
            "Zeroes FallingLateralFriction and BrakingDecelerationFalling so horizontal speed is preserved while airborne. Restores the captured baselines when disabled."));
        c.mods.push_back(slider("movement_gravity", "Personal Gravity",
            "Multiplies gravity acceleration on your pawn only: 0 floats, 0.35x is low gravity, 1x restores the captured baseline, and above 1x falls faster.",
            0.0f, 5.0f, 1.0f));
        c.mods.push_back(toggle("movement_nofalldamage", "No Fall Damage",
            "Disables PavlovMovementComponent bApplyFallDamage, clears FallDamage and enables local PavlovGameState bNoFallDamage while active. Restores captured flags when disabled."));
        c.mods.push_back(slider("movement_jumpheight", "Jump Height",
            "Scales CharacterMovement JumpZVelocity from 0.25x to 3.0x so supported jump inputs launch higher or lower. 1.0x restores the captured baseline; Pavlov normally has no jump input, so this only matters where jump is bound.",
            0.25f, 3.0f, 1.0f));
        c.mods.push_back(cycle("movement_multijump", "Extra Jumps",
            "Overrides Character.JumpMaxCount to 2, 3 or 5 while active (Off restores the captured baseline). Requires the game or a keybind to issue jump inputs; Pavlov normally has no jump input.",
            {"Off", "2 Jumps", "3 Jumps", "5 Jumps"}, 0));
        cats.push_back(std::move(c));
    }

    // 3 — Combat (aim assistance, projectile damage and bullet behavior)
    {
        CategoryDef c{"combat", "Combat", "Projectile aim assistance, damage, penetration and bullet behavior.", {}};
        c.mods.push_back(toggle("combat_aimbot", "Aimbot",
            "VR-safe projectile aimbot: redirects every bullet you fire toward the nearest valid enemy inside the Aimbot FOV cone without moving your view. Set Aimbot FOV to 180 or higher for full 360-degree targeting. Works on the authoritative fire path in offline or locally hosted lobbies, with live-projectile velocity redirect as fallback.",
            "RISK", true));
        c.mods.push_back(slider("combat_aimbotfov", "Aimbot FOV",
            "Maximum angle in degrees from your aim direction that Aimbot will acquire targets within. Values of 180 or higher ignore the cone entirely and pick the nearest target in range.",
            1.0f, 360.0f, 25.0f, "RISK", true));
        c.mods.push_back(cycle("combat_aimbone", "Aim Bone",
            "Chooses which body part the aimbot curves projectiles toward using live avatar skeleton bones.",
            {"Head", "Neck", "Chest", "Pelvis"}, 0, "RISK", true, true));
        c.mods.push_back(toggle("combat_aimlead", "Aim Lead",
            "Leads moving targets by their measured velocity and your fired bullet's current speed so projectiles intercept instead of trailing.",
            "RISK", true));
        c.mods.push_back(toggle("combat_skipdead", "Skip Dead Targets",
            "Stops aimbot from selecting dead players or targets whose health has dropped to zero. On by default; death is also re-checked at aim time so a target that dies between scans is dropped."));
        c.mods.push_back(slider("combat_aimstrength", "Aim Strength",
            "Blends each fired projectile's direction toward the selected aim point. 1.0 is full aimbot redirection; lower values give a partial aim assist.",
            0.1f, 1.0f, 1.0f, "RISK", true));
        c.mods.push_back(cycle("combat_aimpriority", "Target Priority",
            "Chooses how Aimbot picks between valid enemies inside the FOV and range: closest to the crosshair, nearest distance, or lowest health.",
            {"Angle", "Nearest", "Lowest HP"}, 0, "RISK", true, true));
        c.mods.push_back(slider("combat_aimrange", "Aimbot Range",
            "Maximum distance in meters at which players are collected as Aimbot targets, independent of the ESP distance limit.",
            5.0f, 300.0f, 100.0f, "RISK", true));
        c.mods.push_back(toggle("combat_oneshot", "One Shot Kill",
            "Raises the Damage field on every bullet you fire to at least 1000 (and raises vehicle damage to 1000) so a single projectile hit is lethal.",
            "RISK", true));
        c.mods.push_back(slider("combat_damage", "Damage Multiplier",
            "Multiplies the Damage field on every VRBullet you fire while active.", 1.0f, 25.0f, 1.0f, "RISK", true));
        c.mods.push_back(toggle("combat_penetration", "Full Penetration",
            "Marks your fired projectiles as thin-surface penetrating and raises their Penetration value to at least 100.", "RISK", true));
        c.mods.push_back(slider("combat_penmul", "Penetration Power",
            "Multiplies the Penetration field on every local VRBullet you fire, captured once per round and restored when returned to 1x. Combines with Full Penetration, which keeps a minimum of 100.",
            0.0f, 10.0f, 1.0f, "RISK", true));
        c.mods.push_back(slider("combat_bulletspeed", "Bullet Speed",
            "Multiplies the velocity magnitude of every projectile you fire relative to its captured spawn speed. Restores the base speed when returned to 1x.",
            0.25f, 5.0f, 1.0f, "RISK", true));
        c.mods.push_back(slider("combat_bulletlife", "Bullet Range",
            "Scales each fired projectile's MaxLifeSpan so rounds stay alive longer or expire sooner. Restores the captured lifespan when returned to 1x.",
            0.5f, 5.0f, 1.0f, "RISK", true));
        c.mods.push_back(toggle("combat_nobulletdrop", "No Bullet Drop",
            "Sets ProjectileGravityScale to zero on live rounds you fire so bullets travel straight without dropping, then restores each round's captured gravity scale.", "RISK", true));
        c.mods.push_back(slider("combat_impactforce", "Impact Force",
            "Multiplies the ImpactForce of projectiles you fire for stronger physics hits and ragdoll launches. Restores each round's captured baseline when returned to 1x.",
            0.0f, 10.0f, 1.0f, "RISK", true));
        c.mods.push_back(slider("combat_vehicledamage", "Vehicle Damage",
            "Multiplies the VehicleDamage field on every VRBullet you fire, captured once per round and restored when returned to 1x. Useful against light vehicles in private lobbies.",
            0.25f, 25.0f, 1.0f, "RISK", true));
        c.mods.push_back(toggle("combat_slowrounds", "Slowing Rounds",
            "Sets VRBullet bShouldSlow=true on every local projectile you fire so players hit by your rounds are slowed, restoring each round's captured bool baseline when disabled.",
            "RISK", true));
        c.mods.push_back(slider("combat_bulletgravity", "Bullet Gravity",
            "Multiplies ProjectileGravityScale on every local bullet you fire from 0x to 3x. 1.0x restores each round's captured gravity; No Bullet Drop overrides this to zero while active.",
            0.0f, 3.0f, 1.0f, "RISK", true));
        c.mods.push_back(toggle("combat_aimtriggeronly", "Aim Only While Firing",
            "Restricts Aimbot projectile redirection and live-bullet steering to moments when either trigger is held, so shots only curve once you actually pull the trigger.",
            "RISK", true));
        c.mods.push_back(slider("combat_aimleadfactor", "Aim Lead Factor",
            "Scales the velocity lead prediction used by Aim Lead from 0x to 3x. 1.0x is the standard time-of-flight lead, 0x aims directly at the target's current position.",
            0.0f, 3.0f, 1.0f));
        c.mods.push_back(toggle("combat_aimfovcircle", "Aim FOV Ring",
            "Draws a ring in the headset overlay around your view centre matching the current Aimbot FOV cone. Overlay only; does not change targeting by itself."));
        c.mods.push_back(slider("combat_effectsize", "Impact Effect Scale",
            "Scales VRBullet EffectScale on every local projectile you fire for larger or smaller impact effects (0.25x-5x). Each round's captured baseline is restored when returned to 1x.",
            0.25f, 5.0f, 1.0f));
        c.mods.push_back(toggle("op_rage", "Rage Mode",
            "One-click raid-boss combo: pins health and clears death/damage multiplier, holds armor at 100 or above, refills the held gun, forces maximum fire rate with zero recoil and spread, and makes fired bullets lethal with full penetration. Disable to restore every captured baseline.",
            "RISK", true));
        c.mods.push_back(action("op_killall", "Kill All Enemies",
            "Immediately kills every enemy player in the round via VHealthComponent.Kill on the game thread (direct health/dead fallback only when the native kill is unavailable or has no effect). Players only (never zombies or bots), skips you, lobby ghosts/spectators and dead players. With Team Override on Game Teams it skips teammates and any pawn whose team cannot be resolved; FFA override treats everyone as an enemy. Host/offline authority required.",
            "RISK", true));
        cats.push_back(std::move(c));
    }

    // 4 — Weapons (fire rate, reload, recoil, spread, magazine and interaction handling)
    {
        CategoryDef c{"weapons", "Weapons", "Fire rate, reload, recoil, accuracy, magazine and handling modifiers for the held weapon.", {}};
        c.mods.push_back(toggle("weapons_infammo", "Infinite Ammo",
            "Refills the held gun's loaded magazine, chamber and bolt state every frame so you never need to reload. Replaces the old Infinite Ammo, Infinite Reserve, Instant Reload, Auto Reload and No Reload toggles, which all drove this same refill.",
            "RISK", true));
        c.mods.push_back(cycle("weapons_firerate", "Fire Rate",
            "Divides the held gun's FireRate shot interval by the selected multiplier and clears FireDelay while active. The Max option also resets FireRateTimer every frame, reproducing the old Rapid Fire toggle.",
            {"1x", "2x", "4x", "8x", "16x", "Max"}, 0, "RISK", true));
        c.mods.push_back(slider("weapons_reloadspeed", "Reload Speed",
            "Scales the held gun's reload and magazine timers (ReloadCooldown, ManualReloadCooldown, InsertTime, MagSlideTime and NoInsertDelay). 2x halves reload time, 10x is nearly instant; 1x restores the captured baselines.",
            0.25f, 10.0f, 1.0f, "RISK", true));
        c.mods.push_back(toggle("weapons_hairtrigger", "Hair Trigger",
            "Lowers the held gun's FireThreashold to almost zero so the slightest trigger pull starts firing."));
        c.mods.push_back(toggle("weapons_fastbolt", "Fast Bolt",
            "Drives the held gun's BoltReleaseCooldown and SlideReleaseTime to zero and clears BoltReleaseTimer and SlideTimer so bolt and slide actions finish instantly.", "LOCAL"));
        c.mods.push_back(slider("weapons_recoilscale", "Recoil Multiplier",
            "Multiplies the held gun's RecoilMul by this factor (1x restores the captured value). 0 also zeroes the Recoil and DynamicPivotRecoil accumulators like the old No Recoil toggle; 0.10 equals the old Low Recoil toggle.",
            0.0f, 5.0f, 1.0f, "RISK", true));
        c.mods.push_back(slider("weapons_recoilperbullet", "Recoil Per Bullet",
            "Multiplies VRGun RecoilPerBullet so each round in a spray adds more or less recoil (0 removes per-bullet recoil). 1x restores the captured baseline.",
            0.0f, 5.0f, 1.0f, "RISK", true));
        c.mods.push_back(slider("weapons_recoilrecovery", "Recoil Recovery",
            "Divides the held gun's CounterRecoilDuration by this factor so recoil recovers faster (or slower below 1x). Restores the captured duration at 1x.",
            0.25f, 4.0f, 1.0f));
        c.mods.push_back(slider("weapons_pivotrecovery", "Pivot Recoil Recovery",
            "Divides VRGun CounterPivotRecoilDuration by this factor so pivoted recoil returns faster (or slower below 1x). 1x restores the captured duration.",
            0.25f, 4.0f, 1.0f));
        c.mods.push_back(slider("weapons_recoilnorm", "Recoil Normalization",
            "Multiplies VRGun RecoilNormalizationRate so the held gun's recoil settles back to center faster or slower. 1x restores the captured rate.",
            0.25f, 5.0f, 1.0f));
        c.mods.push_back(slider("weapons_recoilpullback", "Recoil Pullback",
            "Scales VRGun CounterRecoilPullback so the held gun returns more or less toward its resting position after recoil (0 removes pullback; 1x restores the captured baseline).",
            0.0f, 1.0f, 1.0f));
        c.mods.push_back(slider("weapons_recoilkick", "Visual Recoil",
            "Scales the held gun's camera-kick fields (RecoilAngleMul, RecoilAngleLateralMul, RecoilTraslationMul, PivotRecoilMul, PivotRecoilLateralMul and RecoilCurveScale). 0 removes visual kick entirely.",
            0.0f, 3.0f, 1.0f));
        c.mods.push_back(slider("weapons_recoilangle", "Recoil Pitch",
            "Scales only VRGun RecoilAngleMul (vertical camera-kick pitch) from 0x to 2x and composes with Visual Recoil. 1.0x restores the captured baseline.",
            0.0f, 2.0f, 1.0f));
        c.mods.push_back(slider("weapons_recoillateral", "Recoil Lateral",
            "Scales only VRGun RecoilAngleLateralMul (sideways camera-kick yaw) from 0x to 2x and composes with Visual Recoil. 1.0x restores the captured baseline.",
            0.0f, 2.0f, 1.0f));
        c.mods.push_back(slider("weapons_recoiltrans", "Recoil Translation",
            "Scales only VRGun RecoilTraslationMul (physical backward gun kick) from 0x to 2x and composes with Visual Recoil. 1.0x restores the captured baseline.",
            0.0f, 2.0f, 1.0f));
        c.mods.push_back(slider("weapons_pivotpitch", "Pivot Recoil Pitch",
            "Scales only VRGun PivotRecoilMul (vertical pivot kick) from 0x to 2x and composes with Visual Recoil. 1.0x restores the captured baseline.",
            0.0f, 2.0f, 1.0f));
        c.mods.push_back(slider("weapons_pivotyaw", "Pivot Recoil Yaw",
            "Scales only VRGun PivotRecoilLateralMul (sideways pivot kick) from 0x to 2x and composes with Visual Recoil. 1.0x restores the captured baseline.",
            0.0f, 2.0f, 1.0f));
        c.mods.push_back(slider("weapons_recoilcurve", "Recoil Curve",
            "Scales only VRGun RecoilCurveScale (how quickly visual recoil ramps over a burst) from 0x to 2x and composes with Visual Recoil. 1.0x restores the captured baseline.",
            0.0f, 2.0f, 1.0f));
        c.mods.push_back(slider("weapons_spreadscale", "Spread Multiplier",
            "Multiplies BulletSpraySpread and EvenSpread on the held gun (1x restores the captured values). 0 gives pinpoint accuracy, replacing the old No Spread and Laser Accuracy toggles.",
            0.0f, 5.0f, 1.0f, "RISK", true));
        c.mods.push_back(slider("weapons_limitedspread", "Limited Spray Spread",
            "Multiplies VRGun LimitedBulletSpraySpreadMul so limited-spray weapons tighten or widen their pellet cone (0 collapses the cone). 1x restores the captured baseline.",
            0.0f, 5.0f, 1.0f, "RISK", true));
        c.mods.push_back(toggle("weapons_evenspread", "Even Spread",
            "Forces VRGun bUseEvenSpread=true so the held weapon distributes its pellet/cone spread evenly instead of randomly, then restores the captured baseline when disabled."));
        c.mods.push_back(cycle("weapons_magcap", "Magazine Capacity",
            "Multiplies the held magazine's MaxBullets by the selected factor; 8x replaces the old Oversized Magazines toggle and 1x restores the original capacity.",
            {"1x", "2x", "4x", "8x", "16x"}, 0, "LOCAL"));
        c.mods.push_back(toggle("weapons_quickreload", "Quick Reload Chamber",
            "Enables VRGun bTakeBulletOnQuickReload on the held weapon so quick reloads also feed a chambered round. Restores the captured baseline when disabled."));
        c.mods.push_back(toggle("weapons_magchamber", "Magazine Chambers Round",
            "Sets VRGun bReloadChamberByMagazine and bChamberOnMagazine so installing a magazine also feeds a chambered round on supported weapons. Restores both captured baselines when disabled."));
        c.mods.push_back(cycle("weapons_cocking", "Cocking Bypass",
            "Overrides VRGun cocking flags on the held weapon: Skip First enables bSkipFirstCock, No Cocking enables bDisableCocking. Default restores both captured baselines; blueprints that ignore these flags are unaffected.",
            {"Default", "Skip First", "No Cocking"}, 0));
        c.mods.push_back(cycle("weapons_burstcount", "Burst Count",
            "Overrides the held gun's VRGun BurstCount so burst-fire modes fire 3, 5, 8, 12 or 20 rounds per burst, and shortens BurstDelay. Default restores the captured BurstCount and BurstDelay baselines.",
            {"Default", "3", "5", "8", "12", "20"}, 0, "RISK", true));
        c.mods.push_back(slider("weapons_burstspacing", "Burst Spacing",
            "Multiplies the delay between rounds inside a burst (BurstDelay) from 0.25x to 4x. Also works on native burst guns without overriding BurstCount; 1.0x restores the captured baseline.",
            0.25f, 4.0f, 1.0f));
        c.mods.push_back(toggle("weapons_invertroll", "Invert Roll Recoil",
            "Flips the held gun's VRGun bInvertRollRecoil setting relative to its captured baseline so roll recoil pulls the opposite way. Restores the baseline when disabled."));
        c.mods.push_back(slider("weapons_maggrab", "Mag Grab Rate",
            "Multiplies VRGun MagGrabRateMax so the held magazine grabs to its slot faster or more gently. 1x restores the captured baseline.",
            0.25f, 5.0f, 1.0f));
        c.mods.push_back(slider("weapons_mageject", "Magazine Eject Force",
            "Scales the held magazine's MagEjectMultiplier for stronger or weaker mag ejection physics. Restores the captured baseline when returned to 1x.",
            0.0f, 5.0f, 1.0f));
        c.mods.push_back(slider("weapons_muzzleflash", "Muzzle Flash Size",
            "Scales the held gun's MuzzleFlashScale for larger or smaller muzzle flashes. Restores the captured baseline when returned to 1x.",
            0.25f, 5.0f, 1.0f));
        c.mods.push_back(slider("weapons_muzzleflashdur", "Muzzle Flash Duration",
            "Scales the held gun's MuzzleFlashDuration to make muzzle flashes linger longer or vanish faster. Restores the captured baseline when returned to 1x.",
            0.25f, 5.0f, 1.0f));
        c.mods.push_back(toggle("interaction_easymag", "Easy Mag Slide",
            "Enables the held magazine's bEasyMagSlide flag so magazine insertion and removal are easier in VR, then restores the captured value when disabled."));
        c.mods.push_back(toggle("interaction_magslap", "Mag Slap",
            "Enables VRMagazine bAllowMagSlap on the held magazine and shortens SlapReinsertTime so mag slaps work on weapons that normally disallow them. Restores both captured baselines when disabled."));
        c.mods.push_back(slider("interaction_magslapsens", "Mag Slap Sensitivity",
            "Divides VRMagazine SlapVelocityThreshold and SlapForwardThreshold by this factor so slower, lighter mag slaps register (up to 10x easier). 1x restores both captured baselines.",
            1.0f, 10.0f, 1.0f));
        c.mods.push_back(toggle("interaction_fullmerge", "Full Mag Merge",
            "Sets VRMagazine bForceFullMerge and bMergeAmmoCount true on the held magazine so magazine merges use full ammo counts on supported weapons. Restores both captured baselines when disabled."));
        c.mods.push_back(toggle("interaction_pocket", "Pocket Heavy Weapons",
            "Forces VRItem bCanBePocketed=true on the held gun and magazine so they can be stored in shoulder pouches, restoring both captured baselines when disabled."));
        c.mods.push_back(toggle("interaction_pocketmags", "Pocket All Magazines",
            "Forces VRItem bCanBePocketed=true on the held magazine only, without changing the gun flag, so loose magazines fit shoulder pouches on any weapon. Restores the captured baseline when disabled."));
        c.mods.push_back(action("weapons_refillnow", "Refill Held Weapon",
            "Immediately tops up the currently held weapon's magazine, chamber and bolt state on the game thread using the same refill path as Infinite Ammo, without leaving a continuous mod enabled. Logs magazine counts before and after."));
        c.mods.push_back(action("weapons_givekit", "Give Starter Kit",
            "Gives the local pawn an AK-47 and an M9 on the game thread via the local PavlovPawn.Give path (host/offline authority only, same checks as Spawn Weapon). Logs each spawn result."));
        c.mods.push_back(cycle("weapons_gunspawn", "Weapon Spawner",
            "Chooses which weapon the Spawn Weapon action gives you via the local PavlovPawn.Give path. Weapon names are matched against the live SpawnableEquipment list.",
            {"AK-47", "AK-12", "AK-47 Classic", "M4 (Vanas)", "AUG", "AWP", "M16", "AR-9", "SMG", "MP5", "P90", "Uzi",
             "Deagle", "M9", "1911", "Revolver", "SPAS-12", "Sawed-Off", "Auto Shotgun", "Drum Shotgun", "Trench Gun",
             "SKS", "Kar98", "Thompson", "Taser", "Crowbar", "Knife"}, 0, "RISK", true, true));
        c.mods.push_back(action("weapons_gungive", "Spawn Weapon",
            "Gives the weapon selected in Weapon Spawner to your local pawn on the game thread using only the local PavlovPawn.Give function (never ServerGive/Buy/ServerBuy; refuses Give if it carries Net RPC flags). Only adds a weapon when the local pawn is ROLE_Authority (host/offline); otherwise logs role and count unchanged. Logs whether a new local VRGun appeared.",
            "RISK"));
        c.mods.push_back(cycle("weapons_vehicle", "Vehicle Spawner",
            "Chooses which vehicle the Spawn Vehicle action requests. Names are matched against live PavlovGameState VehicleInfoMap keys (with common aliases); only works in rounds or modes that include the vehicle.",
            {"Panzer IV", "Sherman", "T-34", "Tiger", "ATV", "Truck", "Kubelwagen", "Willys Jeep", "Willys (Soviet)", "Motorcycle"},
            0, "RISK", true, true));
        c.mods.push_back(action("weapons_vehiclespawn", "Spawn Vehicle",
            "Resolves the live round game mode via GameState.AuthorityGameMode (handles Blueprint game mode subclasses), then spawns the selected vehicle near your pawn through PavlovGameMode.SpawnVehicleForPawn, with PavlovGameMode.SpawnVehicle as fallback. Logs clearly when the mode/map has no such vehicle or vehicles are not allowed; host/offline only.",
            "RISK"));
        c.mods.push_back(action("weapons_instantplant", "Instant Plant",
            "Skips the hold-to-plant timer for the Armed bomb you are carrying: calls Bomb.PlantAt(nearest BombPlantSpot, true) on the game thread using the bomb's existing hand Controller. Requires an Armed (State=1) bomb whose Controller is a resolved local hand controller; use Plant Anywhere for a StandBy/dropped bomb. Host/offline only.",
            "RISK", true));
        c.mods.push_back(action("weapons_plantanywhere", "Plant Anywhere",
            "Force-plants the bomb from anywhere via Bomb.PlantAt(nearest BombPlantSpot, bForce=true) on the game thread. Works on a StandBy (unarmed/dropped) bomb via the force-plant path (a stale Controller pointer is temporarily cleared) and on an Armed bomb (a local controller is borrowed only when the bomb's Controller is null/invalid). A temporarily written Controller is restored only if the plant fails; parameters are resolved by name and the action skips if unresolved. Host/offline only.",
            "RISK", true));
        c.mods.push_back(action("weapons_defuse", "Defuse Bomb",
            "Immediately defuses the planted bomb via Bomb.Defuse(local pawn, bSnipped=false) on the game thread without holding the defuse interaction. Requires a Planted bomb; refused on non-authority clients to avoid desync.",
            "RISK", true));
        c.mods.push_back(action("weapons_detonate", "Detonate Bomb",
            "Immediately detonates the live bomb via Bomb.Detonate on the game thread, skipping the fuse timer (sets Detonated and fires the local detonation event). Native Detonate only acts on the authority/host, so it is refused on non-authority clients.",
            "RISK", true));
        c.mods.push_back(action("weapons_givebomb", "Give Bomb",
            "Gives the round's unplanted (StandBy or Armed) Bomb actor to your local pawn via PavlovPawn.GiveBomb on the game thread (targets the pawn's local InventoryLogic bomb slot; refuses GiveBomb if it carries Net RPC flags) and reports whether IsCarryingBomb succeeds. Host/offline only (local pawn must be ROLE_Authority). Logs clearly when no bomb or local pawn is available.",
            "RISK", true));
        cats.push_back(std::move(c));
    }

    // 5 — Visuals (ESP markers, team classification and camera field of view)
    {
        CategoryDef c{"visuals", "Visuals", "Per-eye world-space ESP markers, skeleton, team overrides and camera field of view.", {}};
        c.mods.push_back(toggle("visuals_esp", "Player ESP",
            "Projects world-space player markers per eye through the live OpenXR view poses and lens FOVs so boxes, names and skeletons stay attached to players instead of a head-locked HUD.",
            "RISK", true));
        c.mods.push_back(toggle("visuals_espboxes", "ESP Boxes",
            "Draws a world-anchored box from each player's head to their feet instead of a simple dot marker."));
        c.mods.push_back(toggle("visuals_espskeleton", "ESP Skeleton",
            "Draws a stick skeleton from the player's live avatar bone transforms using the character's own reference skeleton.",
            "LOCAL"));
        c.mods.push_back(toggle("visuals_espnames", "ESP Names",
            "Shows each tracked player's display name above their marker."));
        c.mods.push_back(toggle("visuals_espdistance", "ESP Distance",
            "Adds the distance in meters to every player marker."));
        c.mods.push_back(toggle("visuals_esphealth", "ESP Health Bars",
            "Draws a health bar beside each tracked player marker when a VHealthComponent is present."));
        c.mods.push_back(toggle("visuals_espteam", "ESP Team Colors",
            "Colors markers green for teammates and red for enemies using the game's TeamId fields."));
        c.mods.push_back(toggle("visuals_esplines", "ESP Tracer Lines",
            "Draws a line from the bottom center of your view toward each tracked player."));
        c.mods.push_back(slider("visuals_espdistance_limit", "ESP Max Distance",
            "Maximum distance in meters at which player markers and aim targets are tracked.", 5.0f, 300.0f, 100.0f));
        c.mods.push_back(toggle("visuals_espenemyonly", "Enemies Only ESP",
            "Only draws ESP markers for players on the opposing team using detected TeamId values. Free-for-all treats every other player as an enemy."));
        c.mods.push_back(toggle("visuals_espnodead", "Hide Dead Players",
            "Skips ESP markers for dead players whose health has dropped to zero or whose dead flag is set."));
        c.mods.push_back(cycle("visuals_espboxstyle", "ESP Box Style",
            "Selects how ESP Boxes are drawn: Full Box is the classic outline, Corners draws only the four corner brackets, and Minimal draws a compact bracket pair.",
            {"Full Box", "Corners", "Minimal"}, 0, "LOCAL", false, true));
        c.mods.push_back(toggle("visuals_esptracer", "ESP Tracers",
            "Draws an additional thin tracer from the lower centre of your view straight to each tracked player marker, independent of the line-list style."));
        c.mods.push_back(toggle("visuals_espheadring", "ESP Head Ring",
            "Draws a small circle around each tracked player's head position in addition to the box marker."));
        c.mods.push_back(cycle("visuals_espdistunit", "ESP Distance Unit",
            "Chooses whether ESP Distance labels are shown in metres or feet.", {"Meters", "Feet"}, 0, "LOCAL", false, true));
        c.mods.push_back(toggle("visuals_esphealthnum", "ESP Health Numbers",
            "Shows the current health value as a number beside each player's ESP health bar."));
        c.mods.push_back(cycle("visuals_espcolor", "ESP Enemy Color",
            "Sets the accent colour used for enemy markers across boxes, skeletons, rings and tracers. Teammates still use the team colour.",
            {"Red", "Amber", "Cyan", "Magenta", "Green"}, 0, "LOCAL", false, true));
        c.mods.push_back(slider("visuals_espalpha", "ESP Opacity",
            "Global opacity for all ESP markers from 0.25 to 1.0. Lower values keep the overlay readable over bright scenes.",
            0.25f, 1.0f, 0.9f));
        c.mods.push_back(slider("visuals_esptextscale", "ESP Text Scale",
            "Scales the size of ESP name, distance and health text from 0.75x to 1.5x.",
            0.75f, 1.5f, 1.0f));
        c.mods.push_back(toggle("visuals_espboxfill", "ESP Box Fill",
            "Adds a translucent fill inside each player's ESP box for faster target recognition."));
        c.mods.push_back(cycle("visuals_teammode", "Team Override",
            "Overrides how tracked players are classified for ESP colors and aim targeting. Game Teams uses the game's TeamId values, Free For All treats every other tracked player as an enemy, and All Teammates treats everyone as a teammate and skips them as aim targets.",
            {"Game Teams", "Free For All", "All Teammates"}, 0, "LOCAL", false, true));
        c.mods.push_back(slider("visuals_fov", "Field of View",
            "Overrides the local camera's default field of view in degrees and restores it when reset.", 60.0f, 130.0f, 90.0f));
        cats.push_back(std::move(c));
    }

    // 6 — Enemies (private-lobby local target-side modifiers)
    {
        CategoryDef c{"enemies", "Enemies", "Local target-side modifiers for tracked other players in private lobbies.", {}};
        c.mods.push_back(toggle("op_onehp", "One HP Enemies",
            "Pins tracked other players' VHealthComponent Health to 1 while active, then restores each target's captured Health when disabled or out of scope. Most effective in offline or locally hosted private lobbies; client-side only.",
            "RISK", true));
        c.mods.push_back(toggle("op_freeze", "Freeze Enemies",
            "Sets tracked other players' CharacterMovement MaxWalkSpeed and MaxWalkSpeedCrouched to zero while active and restores the captured baselines when disabled or out of scope. Most effective in offline or locally hosted private lobbies.",
            "RISK", true));
        c.mods.push_back(slider("op_enemygrav", "Enemy Gravity",
            "Scales tracked other players' CharacterMovement GravityScale (0 floats them, 5 slams them down). Restores captured baselines when returned to 1x or when targets leave scope.",
            0.0f, 5.0f, 1.0f, "RISK", true));
        c.mods.push_back(slider("op_enemysize", "Giant / Tiny Enemies",
            "Scales tracked other players' RootComponent RelativeScale3D from 0.25x to 3x for tiny or giant enemies. Restores each target's captured scale at 1x or when the target leaves scope. Client-side only; most reliable in offline or locally hosted private lobbies.",
            0.25f, 3.0f, 1.0f, "RISK", true));
        c.mods.push_back(slider("op_enemyspeed", "Enemy Speed",
            "Scales tracked other players' CharacterMovement MaxWalkSpeed and MaxWalkSpeedCrouched from 0x to 2x (0 is a speed-only freeze). Restores captured baselines at 1x or when targets leave scope; Freeze Enemies overrides to zero while active.",
            0.0f, 2.0f, 1.0f, "RISK", true));
        c.mods.push_back(toggle("op_enemyarmor", "Strip Enemy Armor",
            "Holds tracked other players' PavlovPawn Armour and HelmetArmour at zero while active so body and helmet armor no longer absorb damage. Restores each target's captured values when disabled or out of scope. Client-side only; most reliable in offline or locally hosted private lobbies.",
            "RISK", true));
        c.mods.push_back(action("op_killnearest", "Kill Nearest Enemy",
            "Kills the closest living enemy player in the round via VHealthComponent.Kill on the game thread, with the same direct health/dead fallback as Kill All Enemies. Skips you, teammates under Game Teams, dead players and unresolved teams. Host/offline authority required.",
            "RISK", true));
        cats.push_back(std::move(c));
    }

    // 7 — Engine (diagnostics)
    {
        CategoryDef c{"engine", "Engine", "Unreal runtime discovery and diagnostics.", {}};
        c.mods.push_back(action("engine_exec_test", "Run Engine Probe",
            "Runs a fresh reflection scan of GObjects, the FName pool and validated local-player bindings, then updates the session diagnostics.", "ACTION"));
        c.mods.push_back(toggle("engine_dumpobjects", "Log Active World Actors",
            "Writes a concise list of Actor-derived objects to logcat for diagnostics when switched on."));
        c.mods.push_back(action("engine_dumpheld", "Log Held Weapon Props",
            "Scans for the currently held gun, magazine and gun state, and writes their reflected property offsets and values to logcat.", "ACTION"));
        c.mods.push_back(action("engine_probecoverage", "Log Binding Coverage",
            "Writes a summary of tracked mods, active mods, resolved/driven field bindings and local player state to logcat. Useful for checking which optional properties exist in the current build.", "ACTION"));
        c.mods.push_back(action("engine_dumpplayers", "Log Tracked Players",
            "Writes a one-line-per-player diagnostic to logcat with name, class, team, health, dead flag, enemy classification and distance for every actor currently discovered.", "ACTION"));
        c.mods.push_back(action("engine_rebind", "Rebind Local Player",
            "Drops and re-resolves the local player, pawn, movement, health and player-state bindings so a respawn or map change is picked up immediately. Refused while any mod is active or driving fields.", "ACTION"));
        cats.push_back(std::move(c));
    }

    // 8 — Settings (handled by menu_ui itself; never forwarded to the SDK).
    {
        CategoryDef c{"settings", "Settings", "Menu appearance, interaction and safety controls.", {}};
        c.mods.push_back(cycle("ui_theme", "Theme",
            "Selects the menu accent palette. ME Red is the Pavlov red-and-black default; other palettes remain available.",
            {"ME Red", "Galaxy", "Neon", "Cyber", "Sunset", "Toxic", "Ice", "Blood", "Gold", "Mono", "Ocean", "Amber", "Sakura", "Void"}, 0, "UI", false, true));
        c.mods.push_back(cycle("ui_style", "UI Style",
            "Selects the panel and row shape language, from the default Galaxy layout through Minimal, Bold and Neon Pulse variants. Use Compact Rows for tighter row spacing.",
            {"Galaxy", "Classic", "Rounded", "Glass", "Minimal", "Bold", "Neon Pulse"}, 0, "UI", false, true));
        c.mods.push_back(slider("ui_opacity", "Panel Opacity",
            "Controls how opaque the menu background is against the game world.", 0.55f, 1.0f, 0.94f, "UI"));
        c.mods.push_back(toggle("ui_animate", "Animated Background",
            "Animates the ME logo background (scan sweep, glitch pulse and ember particles). When off, the logo stays static.", "UI"));
        c.mods.push_back(toggle("ui_handdock", "Hand Dock",
            "Docks the menu near your left controller instead of floating in front of your head.", "UI"));
        c.mods.push_back(toggle("ui_followhead", "Follow Head",
            "Locks the menu in front of your face as you look around. Off by default so the menu floats in place where you opened it.", "UI"));
        c.mods.push_back(slider("ui_width", "Panel Width",
            "Sets the physical width of the in-VR panel in metres from 0.80 m to 1.80 m at a fixed 5:3 aspect. You can also drag the grab handle at the bottom-right corner of the panel.",
            0.80f, 1.80f, 1.10f, "UI"));
        c.mods.push_back(slider("ui_scale", "UI Scale",
            "Scales menu text, rows and controls together from 0.80x to 1.20x without changing the panel's physical size.",
            0.80f, 1.20f, 1.0f, "UI"));
        c.mods.push_back(slider("ui_glow", "Accent Glow",
            "Controls the strength of the menu's additive red accent glow and pulse animation from 0 (flat) to 1.5 (strong).",
            0.0f, 1.5f, 1.0f, "UI"));
        c.mods.push_back(toggle("ui_activeonly", "Show Active Only",
            "Filters the mod list to rows whose value differs from their default, so you can review everything currently armed in one place.", "UI"));
        c.mods.push_back(cycle("ui_sort", "Sort Mods",
            "Orders rows within the current category: Registry keeps the built-in order, Active First puts modified rows at the top, and A-Z sorts by display name.",
            {"Registry", "Active first", "A-Z"}, 0, "UI", false, true));
        c.mods.push_back(toggle("ui_activecount", "Active Count Badge",
            "Shows a prominent count of all non-default mods in the header.", "UI"));
        c.mods.push_back(toggle("ui_feedback", "UI Feedback Pulse",
            "Flashes a short accent pulse and status toast when you toggle a mod or fire an action. Visual only; never sends controller haptics.", "UI"));
        c.mods.push_back(action("ui_reset_combat", "Reset Combat & Enemies",
            "Turns off every active mod in the Combat and Enemies categories and restores their defaults, leaving Player, Movement, Weapons, Visuals, Engine and Settings untouched.", "SAFE"));
        c.mods.push_back(action("ui_reset_weapons", "Reset Weapons",
            "Turns off every active mod in the Weapons category and restores its defaults, leaving all other categories untouched.", "SAFE"));
        c.mods.push_back(action("ui_reset_visuals", "Reset Visuals",
            "Turns off every active mod in the Visuals category and restores its defaults, leaving all other categories untouched.", "SAFE"));
        c.mods.push_back(toggle("ui_cursor", "Pointer Cursor",
            "Draws a glowing cursor at the laser pointer hit point.", "UI"));
        c.mods.push_back(toggle("ui_descriptions", "Inline Descriptions",
            "Shows a one-line description under every mod name in addition to the detail bar.", "UI"));
        c.mods.push_back(toggle("ui_riskybadge", "Risk Highlights",
            "Highlights mods marked risky with an orange row border and accent stripe.", "UI"));
        c.mods.push_back(toggle("ui_compact", "Compact Rows",
            "Places more mod rows on screen at once with shorter row heights.", "UI"));
        c.mods.push_back(toggle("ui_highcontrast", "High Contrast Text",
            "Brightens secondary text and borders for easier reading in bright scenes.", "UI"));
        c.mods.push_back(action("ui_reset_all", "Disable All Mods",
            "Immediately turns off every active mod and restores Settings defaults. Does not close the menu.", "SAFE"));
        c.mods.push_back(action("ui_panic", "Panic Disable & Close",
            "Turns off every active mod, restores Settings defaults and closes the menu immediately.", "SAFE"));
        c.mods.push_back(action("ui_close", "Close Menu",
            "Closes the in-VR menu without changing any active mods. Press Y on the left controller to reopen.", "UI"));
        c.mods.push_back(cycle("ui_pagesize", "Mods Per Page",
            "Sets how many mods are listed on one page before pagination controls appear.",
            {"4", "6", "8"}, 2, "UI", false, true));
        c.mods.push_back(toggle("ui_confirm_risky", "Confirm Risky Mods",
            "Requires a second click on the same row before a mod marked RISK can be enabled.", "UI"));
        c.mods.push_back(toggle("ui_showtags", "Show Mod Badges",
            "Shows the HOST, LOCAL, ACTION and RISK badge pills next to mod names.", "UI"));
        cats.push_back(std::move(c));
    }

    // Sanity: stable unique IDs and non-empty descriptions.
    std::unordered_set<std::string> seen;
    for (auto& c : cats) {
        for (auto& m : c.mods) {
            if (!seen.insert(m.id).second) m.id += "_dup";
            if (m.desc.empty()) m.desc = m.name + " has no description yet.";
        }
    }
    return cats;
}

const CategoryDef g_home = [] {
    CategoryDef c{"main", "Main", "Headline features, quick toggles and session status.", {}};
    return c;
}();

}  // namespace

const std::vector<CategoryDef>& categories() {
    static const std::vector<CategoryDef> cats = build_categories();
    return cats;
}

const CategoryDef& home_category() { return g_home; }

std::vector<ModValue>& values() {
    static std::vector<ModValue> vals;
    return vals;
}

int total_mod_count() {
    int n = 0;
    for (const auto& c : categories()) n += int(c.mods.size());
    return n;
}

void reset_values_to_defaults(std::vector<ModValue>& out) {
    size_t total = 0;
    for (const auto& c : categories()) total += c.mods.size();
    out.assign(total, {});
    size_t idx = 0;
    for (const auto& c : categories()) {
        for (const auto& m : c.mods) {
            auto& v = out[idx++];
            v.on = false;
            v.cycle = int(m.defaultValue + 0.5f);
            v.value = m.defaultValue;
            v.visualValue = m.defaultValue;
            // Settings that should be enabled on a fresh launch. Gameplay
            // mods start disabled so a test never leaves anything armed, except
            // Skip Dead Targets: it only filters aimbot selection (never changes
            // game state) and keeps the aimbot off corpses out of the box.
            if (m.id == "ui_animate" || m.id == "ui_cursor" || m.id == "ui_descriptions" ||
                m.id == "ui_riskybadge" || m.id == "ui_feedback" || m.id == "ui_confirm_risky" ||
                m.id == "ui_showtags" || m.id == "combat_skipdead") {
                v.on = true;
            }
        }
    }
}

}  // namespace pvui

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

ModDef cycle(std::string id, std::string name, std::string desc, std::vector<std::string> options,
             int defaultIndex = 0, const char* badge = "LOCAL", bool risky = false) {
    ModDef m;
    m.id = std::move(id);
    m.name = std::move(name);
    m.desc = std::move(desc);
    m.type = ModType::Cycle;
    m.options = std::move(options);
    m.defaultValue = float(std::clamp(defaultIndex, 0, int(m.options.size()) - 1));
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

ModDef action(std::string id, std::string name, std::string desc, const char* badge = "ACTION") {
    ModDef m;
    m.id = std::move(id);
    m.name = std::move(name);
    m.desc = std::move(desc);
    m.type = ModType::Action;
    m.badge = badge;
    return m;
}

std::vector<CategoryDef> build_categories() {
    std::vector<CategoryDef> cats;

    // 0 — Main is rendered as a status / quick-action dashboard by menu_ui.
    cats.push_back({"main", "Main", "Headline features, quick toggles and session status.", {}});

    // 1 — Player (local survivability)
    {
        CategoryDef c{"player", "Player", "Local survivability and armor fields validated against Pavlov pawns.", {}};
        c.mods.push_back(toggle("player_godmode", "God Mode",
            "Pins your local health component to max health, clears the dead flag and zeroes its incoming damage multiplier. Client-side only; server kill volumes and round resets can still apply."));
        c.mods.push_back(toggle("player_infinitehealth", "Infinite Health",
            "Refills the local VHealthComponent Health field every frame without touching the pawn armor fields. Works when your pawn exposes a health component."));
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
        c.mods.push_back(toggle("player_virtualstock", "Virtual Stock",
            "Enables PavlovPlayerState bVirtualStock on your local player state so two-handed weapons brace against a virtual shoulder. Restores the captured baseline when disabled."));
        c.mods.push_back(toggle("player_vignette", "No Motion Vignette",
            "Zeroes MovementVignetteComponent IntensityMultiplier, Intensity and TargetIntensity on your local pawn so motion vignette darkening never appears. Restores all three captured baselines when disabled."));
        c.mods.push_back(slider("player_spawnprotect", "Spawn Protection",
            "Overrides PavlovPawn SpawnProtectionDuration in seconds (0 disables spawn protection, 60 holds a long window). The 5.0 s default leaves the game value untouched and restores the captured baseline.",
            0.0f, 60.0f, 5.0f));
        c.mods.push_back(toggle("player_silentsteps", "Silent Footsteps",
            "Raises PavlovPawn FootStepInterval and MinFootStepInterval to 30 seconds while active so your local footsteps stop triggering sounds and haptics, restoring the captured baselines when disabled."));
        cats.push_back(std::move(c));
    }

    // 2 — Movement (jump-free: Pavlov has no jump)
    {
        CategoryDef c{"movement", "Movement", "Jump-free movement tuning for Pavlov's character movement component.", {}};
        c.mods.push_back(slider("movement_speed", "Move Speed",
            "Multiplies your pawn's maximum walking speed while active. Values above 2x can trigger server movement checks.",
            0.25f, 5.0f, 1.0f, "RISK", true));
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
        c.mods.push_back(toggle("movement_slowwalk", "Slow Walk",
            "Caps your movement speed to a precise slow-walk pace for quiet or steady aiming."));
        c.mods.push_back(toggle("movement_aircontrol", "Full Air Control",
            "Allows full directional acceleration while airborne instead of the restricted default air control."));
        c.mods.push_back(slider("movement_aircontrolboost", "Air Control Boost",
            "Multiplies CharacterMovement AirControlBoostMultiplier so air steering ramps up faster. 1x restores the captured baseline.",
            1.0f, 5.0f, 1.0f));
        c.mods.push_back(slider("movement_crouchheight", "Crouch Height",
            "Scales CharacterMovement CrouchedHalfHeight so your crouched capsule is shorter or taller (0.5x-2x). 1x restores the captured baseline.",
            0.5f, 2.0f, 1.0f));
        c.mods.push_back(toggle("movement_nofriction", "Zero Friction",
            "Removes ground friction and braking from your pawn so momentum persists after you stop pushing the stick."));
        c.mods.push_back(toggle("movement_ice", "Ice Skating",
            "Cuts ground friction to a small fraction for a slippery drift feel."));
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
        c.mods.push_back(toggle("movement_nofalldamage", "No Fall Damage",
            "Disables PavlovMovementComponent bApplyFallDamage, clears FallDamage and enables local PavlovGameState bNoFallDamage while active. Restores captured flags when disabled."));
        cats.push_back(std::move(c));
    }

    // 3 — Combat
    {
        CategoryDef c{"combat", "Combat", "Projectile aim assistance, damage and weapon behavior.", {}};
        c.mods.push_back(toggle("combat_aimbot", "Aimbot",
            "VR-safe projectile aimbot: curves any bullet you fire toward the nearest enemy head inside the Aimbot FOV cone. It redirects VRBullet velocity rather than fighting the runtime's motion-controller tracking.",
            "RISK", true));
        c.mods.push_back(slider("combat_aimbotfov", "Aimbot FOV",
            "Maximum angle in degrees from your aim direction that projectile aim assistance will acquire targets within.",
            1.0f, 90.0f, 25.0f, "RISK", true));
        c.mods.push_back(toggle("combat_silentaim", "Silent Aim",
            "Redirects your fired projectiles toward the nearest enemy inside the Aimbot FOV cone without moving your view or controller. Uses the same VRBullet velocity path as Aimbot.",
            "RISK", true));
        c.mods.push_back(cycle("combat_aimbone", "Aim Bone",
            "Chooses which body part the aimbot and silent aim curve projectiles toward using live avatar skeleton bones.",
            {"Head", "Neck", "Chest", "Pelvis"}, 0, "RISK", true));
        c.mods.push_back(toggle("combat_aimlead", "Aim Lead",
            "Leads moving targets by their measured velocity and your fired bullet's current speed so projectiles intercept instead of trailing.",
            "RISK", true));
        c.mods.push_back(toggle("combat_skipdead", "Skip Dead Targets",
            "Stops aimbot and silent aim from selecting dead players or targets whose health has dropped to zero."));
        c.mods.push_back(toggle("combat_oneshot", "One Shot Kill",
            "Raises the Damage field on every bullet you fire to at least 1000 so a single projectile hit is lethal.",
            "RISK", true));
        c.mods.push_back(slider("combat_damage", "Damage Multiplier",
            "Multiplies the Damage field on every VRBullet you fire while active.", 1.0f, 25.0f, 1.0f, "RISK", true));
        c.mods.push_back(toggle("combat_norecoil", "No Recoil",
            "Holds the held gun's Recoil and DynamicPivotRecoil accumulators at zero while firing.", "RISK", true));
        c.mods.push_back(toggle("combat_nospread", "No Spread",
            "Zeroes BulletSpraySpread and EvenSpread on your held gun and restores the captured values when released.",
            "RISK", true));
        c.mods.push_back(toggle("combat_penetration", "Full Penetration",
            "Marks your fired projectiles as thin-surface penetrating and raises their Penetration value.", "RISK", true));
        c.mods.push_back(toggle("combat_infiniteammo", "Infinite Ammo",
            "Refills the loaded magazine and chamber of your held gun every frame so you never need to reload.",
            "RISK", true));
        c.mods.push_back(toggle("combat_infinitereserve", "Infinite Reserve Mags",
            "Keeps the held gun's magazine and chamber topped up whenever rounds are spent.", "LOCAL"));
        c.mods.push_back(slider("combat_aimstrength", "Aim Strength",
            "Blends each fired projectile's direction toward the selected aim point. 1.0 is full aimbot redirection; lower values give a partial aim assist.",
            0.1f, 1.0f, 1.0f, "RISK", true));
        c.mods.push_back(cycle("combat_aimpriority", "Target Priority",
            "Chooses how Aimbot and Silent Aim pick between valid enemies inside the FOV and range: closest to the crosshair, nearest distance, or lowest health.",
            {"Angle", "Nearest", "Lowest HP"}, 0, "RISK", true));
        c.mods.push_back(slider("combat_aimrange", "Aimbot Range",
            "Maximum distance in meters at which players are collected as Aimbot and Silent Aim targets, independent of the ESP distance limit.",
            5.0f, 300.0f, 100.0f, "RISK", true));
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
        c.mods.push_back(slider("combat_penmul", "Penetration Power",
            "Multiplies the Penetration field on every local VRBullet you fire, captured once per round and restored when returned to 1x. Combines with Full Penetration, which keeps a minimum of 100.",
            0.0f, 10.0f, 1.0f, "RISK", true));
        c.mods.push_back(toggle("combat_slowrounds", "Slowing Rounds",
            "Sets VRBullet bShouldSlow=true on every local projectile you fire so players hit by your rounds are slowed, restoring each round's captured bool baseline when disabled.",
            "RISK", true));
        c.mods.push_back(slider("combat_effectsize", "Impact Effect Scale",
            "Scales VRBullet EffectScale on every local projectile you fire for larger or smaller impact effects (0.25x-5x). Each round's captured baseline is restored when returned to 1x.",
            0.25f, 5.0f, 1.0f));
        cats.push_back(std::move(c));
    }

    // 4 — Weapons
    {
        CategoryDef c{"weapons", "Weapons", "Fire rate, reload, recoil, accuracy and magazine modifiers for the held weapon.", {}};
        c.mods.push_back(toggle("weapons_infammo", "Infinite Ammo",
            "Keeps every equipped firearm's current magazine full without depleting rounds.", "RISK", true));
        c.mods.push_back(toggle("weapons_infreserve", "Infinite Reserve",
            "Keeps your held gun's ammunition topped up when firing.", "RISK", true));
        c.mods.push_back(toggle("weapons_noreload", "No Reload Needed",
            "Automatically refills the magazine and chambers a round without playing a reload.", "RISK", true));
        c.mods.push_back(toggle("weapons_rapidfire", "Rapid Fire",
            "Cuts the held gun's FireRate shot interval to near-per-frame, clears FireDelay and resets FireRateTimer so automatic and semi-auto weapons fire at maximum cadence.",
            "RISK", true));
        c.mods.push_back(cycle("weapons_firerate", "Fire Rate",
            "Divides the held gun's FireRate shot interval by the selected multiplier while leaving FireDelay intact.",
            {"1x", "2x", "4x", "8x", "16x", "Max"}, 0, "RISK", true));
        c.mods.push_back(toggle("weapons_fastreload", "Fast Reload",
            "Shortens the held gun's ReloadCooldown and ManualReloadCooldown plus the magazine's InsertTime, MagSlideTime and NoInsertDelay.",
            "RISK", true));
        c.mods.push_back(toggle("weapons_hairtrigger", "Hair Trigger",
            "Lowers the held gun's FireThreashold to almost zero so the slightest trigger pull starts firing."));
        c.mods.push_back(slider("weapons_recoilscale", "Recoil Multiplier",
            "Multiplies the held gun's RecoilMul by this factor (0 removes recoil entirely). Restores the original value when returned to 1x.",
            0.0f, 5.0f, 1.0f, "RISK", true));
        c.mods.push_back(slider("weapons_spreadscale", "Spread Multiplier",
            "Multiplies BulletSpraySpread and EvenSpread on the held gun (0 gives pinpoint accuracy). Restores the original values when returned to 1x.",
            0.0f, 5.0f, 1.0f, "RISK", true));
        c.mods.push_back(cycle("weapons_magcap", "Magazine Capacity",
            "Multiplies the held magazine's MaxBullets by the selected factor; the original capacity is restored when set back to 1x.",
            {"1x", "2x", "4x", "8x", "16x"}, 0, "LOCAL"));
        c.mods.push_back(toggle("weapons_tinyrecoil", "Low Recoil",
            "Scales the held gun's RecoilMul down to ten percent of its captured value while active."));
        c.mods.push_back(toggle("weapons_nospread", "Laser Accuracy",
            "Eliminates BulletSpraySpread and EvenSpread on the firearm you are holding.", "RISK", true));
        c.mods.push_back(slider("weapons_recoilkick", "Visual Recoil",
            "Scales the held gun's camera-kick fields (RecoilAngleMul, RecoilAngleLateralMul, RecoilTraslationMul, PivotRecoilMul, PivotRecoilLateralMul and RecoilCurveScale). 0 removes visual kick entirely.",
            0.0f, 3.0f, 1.0f));
        c.mods.push_back(slider("weapons_reloadspeed", "Reload Speed",
            "Scales the held gun's reload and magazine timers (ReloadCooldown, ManualReloadCooldown, InsertTime, MagSlideTime and NoInsertDelay). 2x halves reload time; baselines restore at 1x.",
            0.25f, 5.0f, 1.0f, "RISK", true));
        c.mods.push_back(toggle("weapons_fastbolt", "Fast Bolt",
            "Drives the held gun's BoltReleaseCooldown and SlideReleaseTime to zero and clears BoltReleaseTimer and SlideTimer so bolt and slide actions finish instantly.", "LOCAL"));
        c.mods.push_back(slider("weapons_muzzleflash", "Muzzle Flash Size",
            "Scales the held gun's MuzzleFlashScale for larger or smaller muzzle flashes. Restores the captured baseline when returned to 1x.",
            0.25f, 5.0f, 1.0f));
        c.mods.push_back(slider("weapons_mageject", "Magazine Eject Force",
            "Scales the held magazine's MagEjectMultiplier for stronger or weaker mag ejection physics. Restores the captured baseline when returned to 1x.",
            0.0f, 5.0f, 1.0f));
        c.mods.push_back(cycle("weapons_burstcount", "Burst Count",
            "Overrides the held gun's VRGun BurstCount so burst-fire modes fire 3, 5, 8, 12 or 20 rounds per burst, and shortens BurstDelay. Default restores the captured BurstCount and BurstDelay baselines.",
            {"Default", "3", "5", "8", "12", "20"}, 0, "RISK", true));
        c.mods.push_back(toggle("weapons_evenspread", "Even Spread",
            "Forces VRGun bUseEvenSpread=true so the held weapon distributes its pellet/cone spread evenly instead of randomly, then restores the captured baseline when disabled."));
        c.mods.push_back(slider("weapons_recoilrecovery", "Recoil Recovery",
            "Divides the held gun's CounterRecoilDuration by this factor so recoil recovers faster (or slower below 1x). Restores the captured duration at 1x.",
            0.25f, 4.0f, 1.0f));
        c.mods.push_back(toggle("weapons_invertroll", "Invert Roll Recoil",
            "Flips the held gun's VRGun bInvertRollRecoil setting relative to its captured baseline so roll recoil pulls the opposite way. Restores the baseline when disabled."));
        c.mods.push_back(toggle("weapons_quickreload", "Quick Reload Chamber",
            "Enables VRGun bTakeBulletOnQuickReload on the held weapon so quick reloads also feed a chambered round. Restores the captured baseline when disabled."));
        c.mods.push_back(slider("weapons_muzzleflashdur", "Muzzle Flash Duration",
            "Scales the held gun's MuzzleFlashDuration to make muzzle flashes linger longer or vanish faster. Restores the captured baseline when returned to 1x.",
            0.25f, 5.0f, 1.0f));
        c.mods.push_back(slider("weapons_recoilperbullet", "Recoil Per Bullet",
            "Multiplies VRGun RecoilPerBullet so each round in a spray adds more or less recoil (0 removes per-bullet recoil). 1x restores the captured baseline.",
            0.0f, 5.0f, 1.0f, "RISK", true));
        c.mods.push_back(slider("weapons_recoilnorm", "Recoil Normalization",
            "Multiplies VRGun RecoilNormalizationRate so the held gun's recoil settles back to center faster or slower. 1x restores the captured rate.",
            0.25f, 5.0f, 1.0f));
        c.mods.push_back(slider("weapons_pivotrecovery", "Pivot Recoil Recovery",
            "Divides VRGun CounterPivotRecoilDuration by this factor so pivoted recoil returns faster (or slower below 1x). 1x restores the captured duration.",
            0.25f, 4.0f, 1.0f));
        c.mods.push_back(slider("weapons_recoilpullback", "Recoil Pullback",
            "Scales VRGun CounterRecoilPullback so the held gun returns more or less toward its resting position after recoil (0 removes pullback; 1x restores the captured baseline).",
            0.0f, 1.0f, 1.0f));
        c.mods.push_back(slider("weapons_limitedspread", "Limited Spray Spread",
            "Multiplies VRGun LimitedBulletSpraySpreadMul so limited-spray weapons tighten or widen their pellet cone (0 collapses the cone). 1x restores the captured baseline.",
            0.0f, 5.0f, 1.0f, "RISK", true));
        c.mods.push_back(cycle("weapons_cocking", "Cocking Bypass",
            "Overrides VRGun cocking flags on the held weapon: Skip First enables bSkipFirstCock, No Cocking enables bDisableCocking. Default restores both captured baselines; blueprints that ignore these flags are unaffected.",
            {"Default", "Skip First", "No Cocking"}, 0));
        c.mods.push_back(toggle("weapons_magchamber", "Magazine Chambers Round",
            "Sets VRGun bReloadChamberByMagazine and bChamberOnMagazine so installing a magazine also feeds a chambered round on supported weapons. Restores both captured baselines when disabled."));
        c.mods.push_back(slider("weapons_maggrab", "Mag Grab Rate",
            "Multiplies VRGun MagGrabRateMax so the held magazine grabs to its slot faster or more gently. 1x restores the captured baseline.",
            0.25f, 5.0f, 1.0f));
        cats.push_back(std::move(c));
    }

    // 5 — Visuals
    {
        CategoryDef c{"visuals", "Visuals", "Per-eye world-space ESP markers, skeleton and camera field of view.", {}};
        c.mods.push_back(toggle("visuals_esp", "Player ESP",
            "Projects world-space player markers per eye through the live OpenXR view poses and lens FOVs so boxes, names and skeletons stay attached to players instead of a head-locked HUD.",
            "RISK", true));
        c.mods.push_back(toggle("visuals_espnames", "ESP Names",
            "Shows each tracked player's display name above their marker."));
        c.mods.push_back(toggle("visuals_espdistance", "ESP Distance",
            "Adds the distance in meters to every player marker."));
        c.mods.push_back(toggle("visuals_esphealth", "ESP Health Bars",
            "Draws a health bar beside each tracked player marker when a VHealthComponent is present."));
        c.mods.push_back(toggle("visuals_espteam", "ESP Team Colors",
            "Colors markers green for teammates and red for enemies using the game's TeamId fields."));
        c.mods.push_back(toggle("visuals_espboxes", "ESP Boxes",
            "Draws a world-anchored box from each player's head to their feet instead of a simple dot marker."));
        c.mods.push_back(toggle("visuals_espskeleton", "ESP Skeleton",
            "Draws a stick skeleton from the player's live avatar bone transforms using the character's own reference skeleton.",
            "LOCAL"));
        c.mods.push_back(toggle("visuals_esplines", "ESP Tracer Lines",
            "Draws a line from the bottom center of your view toward each tracked player."));
        c.mods.push_back(slider("visuals_espdistance_limit", "ESP Max Distance",
            "Maximum distance in meters at which player markers and aim targets are tracked.", 5.0f, 300.0f, 100.0f));
        c.mods.push_back(slider("visuals_fov", "Field of View",
            "Overrides the local camera's default field of view in degrees and restores it when reset.", 60.0f, 130.0f, 90.0f));
        c.mods.push_back(toggle("visuals_espenemyonly", "Enemies Only ESP",
            "Only draws ESP markers for players on the opposing team using detected TeamId values. Free-for-all treats every other player as an enemy."));
        c.mods.push_back(toggle("visuals_espnodead", "Hide Dead Players",
            "Skips ESP markers for dead players whose health has dropped to zero or whose dead flag is set."));
        cats.push_back(std::move(c));
    }

    // 6 — World (local gravity)
    {
        CategoryDef c{"world", "World", "Local gravity environment controls for your movement component.", {}};
        c.mods.push_back(toggle("movement_nogravity", "Zero Gravity",
            "Scales world gravity to zero for your movement component so you float instead of falling."));
        c.mods.push_back(toggle("movement_lowgrav", "Low Gravity",
            "Applies a 0.35x gravity multiplier to your pawn for floaty movement."));
        c.mods.push_back(cycle("movement_gravity", "Personal Gravity",
            "Overrides gravity acceleration on your pawn only for a custom gravity feel.",
            {"0.10x", "0.25x", "0.50x", "0.75x", "1.00x", "1.50x", "2.00x"}, 4));
        cats.push_back(std::move(c));
    }

    // 7 — Interaction (reload and magazine handling)
    {
        CategoryDef c{"interaction", "Interaction", "Reload handling and magazine capacity for held weapons.", {}};
        c.mods.push_back(toggle("weapons_instantreload", "Instant Reload",
            "Refills the held weapon's magazine and chamber as soon as rounds are missing.", "RISK", true));
        c.mods.push_back(toggle("weapons_autoreload", "Auto Reload",
            "Keeps the magazine topped up whenever the held weapon is not full.", "RISK", true));
        c.mods.push_back(toggle("weapons_infmag", "Oversized Magazines",
            "Multiplies the held magazine's MaxBullets by eight and fills to the expanded capacity; restores the original capacity when released."));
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
        cats.push_back(std::move(c));
    }

    // 8 — Fun (ESP team modes)
    {
        CategoryDef c{"fun", "Fun", "Local ESP target-side overrides for private lobbies.", {}};
        c.mods.push_back(toggle("fun_ffa", "Free For All ESP",
            "Treats every other tracked player as an enemy for ESP colors and projectile aim target selection.", "LOCAL"));
        c.mods.push_back(toggle("fun_teams", "Force Same Team ESP",
            "Treats all tracked players as teammates for ESP colors and skips them as aim targets.", "LOCAL"));
        cats.push_back(std::move(c));
    }

    // 9 — Lobby (local economy / respawn)
    {
        CategoryDef c{"lobby", "Lobby", "Local spending money and respawn countdown fields.", {}};
        c.mods.push_back(toggle("player_infinitecash", "Infinite Cash",
            "Holds your local PavlovPlayerState Cash field at 99999 in modes that use the buy menu."));
        c.mods.push_back(toggle("player_instantrespawn", "Instant Respawn",
            "Sets your PavlovPlayerState RespawnCountdown and ExtraRespawnCountdown to zero so you re-enter the round immediately."));
        cats.push_back(std::move(c));
    }

    // 10 — Engine (diagnostics)
    {
        CategoryDef c{"engine", "Engine", "Unreal runtime discovery and diagnostics.", {}};
        c.mods.push_back(action("engine_exec_test", "Run Engine Probe",
            "Runs a fresh reflection scan of GObjects, the FName pool and validated local-player bindings, then updates the session diagnostics.", "ACTION"));
        c.mods.push_back(toggle("engine_dumpobjects", "Log Active World Actors",
            "Writes a concise list of Actor-derived objects to logcat for diagnostics when switched on."));
        c.mods.push_back(action("engine_dumpheld", "Log Held Weapon Props",
            "Scans for the currently held gun, magazine and gun state, and writes their reflected property offsets and values to logcat.", "ACTION"));
        cats.push_back(std::move(c));
    }

    // 11 — OP (private-lobby only extreme modifiers with real reflected fields)
    {
        CategoryDef c{"op", "OP", "Private-lobby only: extreme client-side modifiers with captured baseline restore.", {}};
        c.mods.push_back(toggle("op_rage", "Rage Mode",
            "One-click raid-boss combo: pins health and clears death/damage multiplier, holds armor at 100 or above, refills the held gun, forces rapid fire with zero FireDelay, zero RecoilMul and zero spread, and makes fired bullets lethal with full penetration. Disable to restore every captured baseline.",
            "RISK", true));
        c.mods.push_back(toggle("op_aim360", "360 Aim",
            "Redirects every bullet you fire toward the nearest enemy anywhere around you, ignoring the Aimbot FOV cone (range still follows the Aimbot Range slider). Works on its own or alongside Aimbot and Silent Aim.",
            "RISK", true));
        c.mods.push_back(slider("op_speeddemon", "Speed Demon",
            "Multiplies MaxWalkSpeed by up to 25x on top of the Move Speed slider. Expect server movement corrections online; 1x restores the captured baseline.",
            1.0f, 25.0f, 1.0f, "RISK", true));
        c.mods.push_back(slider("op_bodyscale", "Giant / Tiny Mode",
            "Scales your local pawn RootComponent RelativeScale3D from 0.25x to 3.0x for a tiny or giant body. May be reset by the game on respawn or teleport; 1x restores the captured scale.",
            0.25f, 3.0f, 1.0f, "RISK", true));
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
        cats.push_back(std::move(c));
    }

    // 12 — Settings (handled by menu_ui itself; never forwarded to the SDK).
    {
        CategoryDef c{"settings", "Settings", "Menu appearance, interaction and safety controls.", {}};
        c.mods.push_back(cycle("ui_theme", "Theme",
            "Selects the menu accent palette. The default Galaxy theme matches the ME menu blue-on-deep-space look.",
            {"Galaxy", "Neon", "Cyber", "Sunset", "Toxic", "Ice", "Blood", "Gold", "Mono", "Ocean", "Amber", "Sakura", "Void"}, 0, "UI"));
        c.mods.push_back(cycle("ui_style", "UI Style",
            "Selects the panel and row shape language, from the default Galaxy layout through Compact and Minimal variants.",
            {"Galaxy", "Classic", "Rounded", "Glass", "Minimal", "Bold", "Neon Pulse", "Compact"}, 0, "UI"));
        c.mods.push_back(slider("ui_opacity", "Panel Opacity",
            "Controls how opaque the menu background is against the game world.", 0.55f, 1.0f, 0.94f, "UI"));
        c.mods.push_back(toggle("ui_animate", "Animated Background",
            "Draws a subtle moving starfield inside the menu panel.", "UI"));
        c.mods.push_back(toggle("ui_handdock", "Hand Dock",
            "Docks the menu near your left controller instead of floating in front of your head.", "UI"));
        c.mods.push_back(toggle("ui_followhead", "Follow Head",
            "Locks the menu in front of your face as you look around. Off by default so the menu floats in place where you opened it.", "UI"));
        c.mods.push_back(toggle("ui_large", "Large Panel",
            "Increases the physical size of the in-VR panel by twenty percent.", "UI"));
        c.mods.push_back(toggle("ui_cursor", "Pointer Cursor",
            "Draws a glowing cursor at the laser pointer hit point.", "UI"));
        c.mods.push_back(toggle("ui_descriptions", "Inline Descriptions",
            "Shows a one-line description under every mod name in addition to the detail bar.", "UI"));
        c.mods.push_back(toggle("ui_riskybadge", "Show Risk Badges",
            "Marks combat, host-authority and anti-cheat-sensitive mods with a RISK badge.", "UI"));
        c.mods.push_back(toggle("ui_compact", "Compact Rows",
            "Places more mod rows on screen at once with shorter row heights.", "UI"));
        c.mods.push_back(toggle("ui_highcontrast", "High Contrast Text",
            "Brightens secondary text and borders for easier reading in bright scenes.", "UI"));
        c.mods.push_back(action("ui_reset_all", "Disable All Mods",
            "Immediately turns off every active mod and restores Settings defaults. Does not close the menu.", "SAFE"));
        c.mods.push_back(action("ui_panic", "Panic Disable & Close",
            "Turns off every active mod, restores Settings defaults and closes the menu immediately.", "SAFE"));
        c.mods.push_back(action("ui_close", "Close Menu",
            "Closes the in-VR menu without changing any active mods. Press A on the right controller to reopen.", "UI"));
        c.mods.push_back(cycle("ui_pagesize", "Mods Per Page",
            "Sets how many mods are listed on one page before pagination controls appear.",
            {"4", "6", "8"}, 2, "UI"));
        c.mods.push_back(toggle("ui_sounds", "UI Haptics",
            "Triggers a short controller vibration when a mod is toggled or an action fires.", "UI"));
        c.mods.push_back(toggle("ui_confirm_risky", "Confirm Risky Mods",
            "Requires a second click on the same row before a mod marked RISK can be enabled.", "UI"));
        c.mods.push_back(toggle("ui_showtags", "Show Category Badges",
            "Shows the HOST, LOCAL, ACTION and RISK badges next to mod names.", "UI"));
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
            // Settings that should be enabled on a fresh launch. All gameplay
            // mods start disabled so a test never leaves anything armed.
            if (m.id == "ui_animate" || m.id == "ui_cursor" || m.id == "ui_descriptions" ||
                m.id == "ui_riskybadge" || m.id == "ui_sounds" || m.id == "ui_confirm_risky" ||
                m.id == "ui_showtags") {
                v.on = true;
            }
        }
    }
}

}  // namespace pvui

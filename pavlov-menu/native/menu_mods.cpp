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

    // 0 — Home is rendered as a status / quick-action dashboard by menu_ui.
    cats.push_back({"home", "Home", "Menu overview, session status and quick actions.", {}});

    // 1 — Player
    {
        CategoryDef c{"player", "Player", "Local player survivability, status and economy tweaks.", {}};
        c.mods.push_back(toggle("player_godmode", "God Mode",
            "Keeps your local health pinned while active so incoming damage cannot kill you. Client-side only; server kill volumes and round resets can still apply."));
        c.mods.push_back(toggle("player_infinitehealth", "Infinite Health",
            "Locks the local health component above zero every frame. Use God Mode instead if health regeneration is being simulated by the server."));
        c.mods.push_back(toggle("player_fastheal", "Fast Regeneration",
            "Multiplies the local health regeneration rate so missing health refills almost instantly."));
        c.mods.push_back(toggle("player_nofalldamage", "No Fall Damage",
            "Suppresses fall damage applied to your own pawn by the game's movement component."));
        c.mods.push_back(toggle("player_infinitestamina", "Infinite Stamina",
            "Stops stamina from draining while sprinting, jumping or using melee."));
        c.mods.push_back(toggle("player_faststamina", "Fast Stamina Regen",
            "Restores stamina at several times the normal rate while Infinite Stamina is off."));
        c.mods.push_back(toggle("player_infinitearmor", "Infinite Armor",
            "Prevents armor and helmet durability values on your pawn from decreasing."));
        c.mods.push_back(toggle("player_nofriendlyfire", "No Friendly Fire",
            "Prevents your own shots and melee hits from damaging teammates when the lobby enables friendly fire."));
        c.mods.push_back(toggle("player_autorevive", "Auto Revive",
            "Automatically revives your pawn as soon as the downed state begins, when the current game mode permits reviving."));
        c.mods.push_back(toggle("player_selfrevive", "Self Revive",
            "Lets your pawn revive itself without waiting for a teammate to reach you. Server-hosted modes may reject the state change."));
        c.mods.push_back(toggle("player_instantrespawn", "Instant Respawn",
            "Shortens the local respawn countdown to zero so you re-enter the round immediately."));
        c.mods.push_back(toggle("player_fastrevive", "Fast Revive",
            "Accelerates the revive interaction so downed teammates get back up faster."));
        c.mods.push_back(toggle("player_antiflash", "Flash Immunity",
            "Blocks flashbang and stun grenade screen effects from being applied to your pawn."));
        c.mods.push_back(toggle("player_antismoke", "Smoke Immunity",
            "Prevents smoke grenades from hiding the scene for your local camera."));
        c.mods.push_back(toggle("player_nofallstun", "No Fall Stun",
            "Removes the slow-down and camera dip that the movement component applies after a heavy landing."));
        c.mods.push_back(toggle("player_noheadbob", "No Head Bob",
            "Disables procedural head bob while moving so the view stays completely steady."));
        c.mods.push_back(toggle("player_infinitecash", "Infinite Cash",
            "Keeps your local spending money at a high value in modes that use the buy menu."));
        c.mods.push_back(toggle("player_freepurchases", "Free Purchases",
            "Makes buy-menu purchases cost zero so you can buy weapons and equipment without spending cash."));
        c.mods.push_back(toggle("player_buyanywhere", "Buy Anywhere",
            "Allows the buy menu to open outside the normal buy zones and phases when the mode supports buying."));
        c.mods.push_back(toggle("player_unlockall", "Unlock All Items",
            "Removes local unlock and level checks from the equipment selection screens."));
        c.mods.push_back(toggle("player_unlockcosmetics", "Unlock Cosmetics",
            "Shows locked cosmetic items as available in the local customization preview."));
        c.mods.push_back(toggle("player_nodeduct", "No Purchase Deduction",
            "Prevents cash from being deducted after a purchase while leaving the purchase itself intact."));
        c.mods.push_back(toggle("player_fastuseweapons", "Fast Equipment Use",
            "Shortens use delays for bandages, armor plates and other carried equipment."));
        c.mods.push_back(toggle("player_autopickupcash", "Auto Collect Cash",
            "Automatically collects nearby cash drops and objective tokens for your pawn."));
        c.mods.push_back(cycle("player_scale", "Player Scale",
            "Scales your local pawn mesh and collision capsule. Larger scales can clip through low ceilings; smaller scales can make you harder to hit.",
            {"Tiny", "Small", "Normal", "Large", "Giant"}, 2));
        c.mods.push_back(toggle("player_bighands", "Big Hands",
            "Scales your tracked hand visuals up so weapons and items look oversized in first person."));
        c.mods.push_back(toggle("player_smallhands", "Small Hands",
            "Scales your tracked hand visuals down for a smaller weapon viewmodel."));
        c.mods.push_back(toggle("player_thirdperson", "Third Person View",
            "Moves the local camera behind your pawn when the game's camera component allows external view targets."));
        c.mods.push_back(toggle("player_invisible", "Local Invisibility",
            "Hides your local pawn mesh from your own view and requests hidden visibility from the server."));
        c.mods.push_back(toggle("player_noserverdamage", "Ignore Damage Events",
            "Drops incoming point and radial damage events on your local pawn before health is reduced."));
        c.mods.push_back(toggle("player_bunnyhop", "Bunny Hop",
            "Preserves horizontal speed through landings and lets you chain jumps without friction loss."));
        c.mods.push_back(toggle("player_nofootsteps", "Silent Footsteps",
            "Suppresses footstep sound notifications generated by your own pawn."));
        c.mods.push_back(cycle("player_healthregen", "Health Regen Mode",
            "Selects how local health is restored: normal gameplay, fast regeneration, or a constant full-health lock.",
            {"Normal", "Fast", "Instant"}, 0));
        cats.push_back(std::move(c));
    }

    // 2 — Movement
    {
        CategoryDef c{"movement", "Movement", "Speed, gravity, flight, noclip and teleport tools.", {}};
        c.mods.push_back(slider("movement_speed", "Move Speed",
            "Multiplies your pawn's maximum walking speed while active. Values above 2x can trigger server movement checks.",
            0.25f, 5.0f, 1.0f, "RISK", true));
        c.mods.push_back(slider("movement_sprint", "Sprint Speed",
            "Multiplies sprint speed independently of walking speed.", 0.25f, 5.0f, 1.0f, "RISK", true));
        c.mods.push_back(slider("movement_crouch", "Crouch Speed",
            "Multiplies crouched movement speed so you can move at walking pace while crouched.", 0.25f, 4.0f, 1.0f));
        c.mods.push_back(slider("movement_jump", "Jump Height",
            "Multiplies the vertical impulse applied when you jump.", 0.25f, 6.0f, 1.0f));
        c.mods.push_back(slider("movement_flyspeed", "Fly Speed",
            "Sets the movement speed used while Fly Mode or Noclip is active.", 1.0f, 30.0f, 8.0f));
        c.mods.push_back(toggle("movement_fly", "Fly Mode",
            "Adds vertical lift along your controller's aim direction while jump is held or the fly input is engaged. Gravity is suspended while flying."));
        c.mods.push_back(toggle("movement_noclip", "Noclip",
            "Moves your entire pawn freely through geometry by disabling collision checks while keeping your camera at the pawn's position.",
            "RISK", true));
        c.mods.push_back(toggle("movement_nogravity", "Zero Gravity",
            "Scales world gravity to zero for your movement component so you float instead of falling."));
        c.mods.push_back(cycle("movement_gravity", "Personal Gravity",
            "Overrides gravity acceleration on your pawn only. Useful for low-gravity jumps or heavy, grounded movement.",
            {"0.10x", "0.25x", "0.50x", "0.75x", "1.00x", "1.50x", "2.00x"}, 4));
        c.mods.push_back(toggle("movement_moonjump", "Moon Jump",
            "Applies a low-gravity arc while airborne and restores normal gravity on landing, for long floaty jumps."));
        c.mods.push_back(toggle("movement_aircontrol", "Full Air Control",
            "Allows full directional acceleration while airborne instead of the restricted default air control."));
        c.mods.push_back(toggle("movement_nofriction", "Zero Friction",
            "Removes ground friction from your pawn so momentum persists after you stop pushing the stick."));
        c.mods.push_back(toggle("movement_ice", "Ice Skating",
            "Cuts ground friction to a small fraction while boosting acceleration, giving a slippery drift feel."));
        c.mods.push_back(toggle("movement_autosprint", "Auto Sprint",
            "Forces sprint to remain engaged whenever you are moving forward."));
        c.mods.push_back(toggle("movement_slowwalk", "Slow Walk",
            "Caps your movement speed to a precise slow-walk pace for quiet or steady aiming."));
        c.mods.push_back(toggle("movement_airsprint", "Air Sprint",
            "Keeps your sprint speed multiplier active while jumping and falling."));
        c.mods.push_back(toggle("movement_bhop", "Auto Bunny Hop",
            "Automatically re-jumps the moment you touch the ground while holding a movement direction."));
        c.mods.push_back(toggle("movement_stepheight", "High Step Height",
            "Raises the maximum step height so your pawn walks over ledges and curbs without jumping."));
        c.mods.push_back(toggle("movement_instantstop", "Instant Stop",
            "Removes sliding when you release the thumbstick so you stop on the exact frame you let go."));
        c.mods.push_back(toggle("movement_ghost", "Ghost Through Players",
            "Ignores collision with other player capsules while still colliding with world geometry."));
        c.mods.push_back(toggle("movement_wallrun", "Wall Run Assist",
            "Preserves forward speed and adds slight upward lift while pressing against steep surfaces."));
        c.mods.push_back(toggle("movement_slideboost", "Slide Boost",
            "Adds a short speed burst whenever a slide starts."));
        c.mods.push_back(cycle("movement_momentum", "Momentum Preset",
            "Quickly applies a coordinated set of movement values for common play styles.",
            {"Normal", "Fast", "Ice", "Moon", "Tactical"}, 0));
        c.mods.push_back(slider("movement_dashdist", "Blink Distance",
            "Sets how far the Blink Forward and Blink Up actions move your pawn in meters.", 1.0f, 30.0f, 5.0f));
        c.mods.push_back(action("movement_blinkfwd", "Blink Forward",
            "Teleports your entire pawn the configured Blink Distance along the direction you are aiming."));
        c.mods.push_back(action("movement_blinkup", "Blink Up",
            "Teleports your entire pawn straight upward by the configured Blink Distance."));
        c.mods.push_back(action("movement_savepos", "Save Position",
            "Stores your current pawn position and orientation as the recall point."));
        c.mods.push_back(action("movement_loadpos", "Load Position",
            "Teleports your pawn back to the last position saved with Save Position."));
        c.mods.push_back(toggle("movement_stickyfeet", "Sticky Feet",
            "Prevents sliding down steep slopes by increasing ground friction on ramps."));
        c.mods.push_back(toggle("movement_highjump", "High Jump",
            "Doubles jump impulse in addition to the Jump Height slider for a fast one-click boost."));
        c.mods.push_back(toggle("movement_lowgrav", "Low Gravity",
            "Applies a 0.35x gravity multiplier to your pawn for floaty movement."));
        c.mods.push_back(toggle("movement_antiknockback", "No Knockback",
            "Cancels external launch impulses so explosions and melee hits do not push your pawn."));
        cats.push_back(std::move(c));
    }

    // 3 — Combat
    {
        CategoryDef c{"combat", "Combat", "Damage, accuracy, aim assistance and hit handling.", {}};
        c.mods.push_back(slider("combat_damage", "Damage Multiplier",
            "Multiplies damage dealt by your weapons and melee attacks before the server receives the hit.",
            0.5f, 25.0f, 1.0f, "RISK", true));
        c.mods.push_back(slider("combat_firerate", "Fire Rate Multiplier",
            "Multiplies the allowed fire rate of automatic and semi-automatic weapons.", 1.0f, 10.0f, 1.0f, "RISK", true));
        c.mods.push_back(slider("combat_range", "Range Multiplier",
            "Extends hit-scan and projectile range so shots connect at longer distances.", 0.5f, 10.0f, 1.0f, "RISK", true));
        c.mods.push_back(slider("combat_knockback", "Knockback Multiplier",
            "Multiplies physical impulse applied to players and physics props hit by your weapons.", 0.5f, 8.0f, 1.0f));
        c.mods.push_back(toggle("combat_norecoil", "No Recoil",
            "Prevents weapon recoil from moving your controller aim while firing.", "RISK", true));
        c.mods.push_back(toggle("combat_nospread", "No Spread",
            "Removes random bullet spread so every shot travels exactly along the barrel direction.", "RISK", true));
        c.mods.push_back(toggle("combat_nosway", "No Weapon Sway",
            "Disables idle breathing and hand sway on weapon viewmodels so aim stays perfectly still."));
        c.mods.push_back(toggle("combat_noadsslow", "Instant ADS",
            "Removes the transition time and movement slowdown when aiming down sights."));
        c.mods.push_back(toggle("combat_oneshot", "One Shot Kill",
            "Forces lethal damage on the first valid hit against another pawn. Extremely obvious to other players and servers.", "RISK", true));
        c.mods.push_back(toggle("combat_headshot", "Always Headshot",
            "Treats every valid hit you land as a headshot for damage and hit feedback.", "RISK", true));
        c.mods.push_back(toggle("combat_noflinch", "No Hit Flinch",
            "Prevents incoming damage from flinching your weapon or shaking your view."));
        c.mods.push_back(toggle("combat_noselfdamage", "No Self Damage",
            "Prevents your own explosions and ricochets from damaging you."));
        c.mods.push_back(toggle("combat_nofriendly", "No Friendly Damage",
            "Stops your attacks from applying damage to players on your own team."));
        c.mods.push_back(toggle("combat_infiniteammo", "Infinite Ammo",
            "Stops the loaded magazine count from decreasing so your weapon never needs a reload.", "RISK", true));
        c.mods.push_back(toggle("combat_instantreload", "Instant Reload",
            "Sets reload timers to zero so magazines refill on the first frame.", "RISK", true));
        c.mods.push_back(toggle("combat_noreload", "Skip Reload Animation",
            "Skips the reload animation while still refilling the magazine."));
        c.mods.push_back(toggle("combat_infinitereserve", "Infinite Reserve Mags",
            "Stops reserve magazine counts from decreasing when reloading.", "LOCAL"));
        c.mods.push_back(toggle("combat_infinitegrenades", "Unlimited Grenades",
            "Keeps your throwable grenade count from decreasing when you throw.", "RISK", true));
        c.mods.push_back(toggle("combat_instantthrow", "Instant Grenade Throw",
            "Removes the wind-up delay before a thrown grenade leaves your hand."));
        c.mods.push_back(toggle("combat_penetration", "Full Penetration",
            "Lets bullets pass through thin cover and still damage targets behind it."));
        c.mods.push_back(toggle("combat_hitscan", "Instant Hit Projectiles",
            "Increases projectile velocity so bullets behave almost like hit-scan shots."));
        c.mods.push_back(toggle("combat_aimassist", "Aim Assist",
            "Gently magnetizes your aim toward the nearest visible enemy while firing or aiming.", "RISK", true));
        c.mods.push_back(slider("combat_aimstrength", "Aim Assist Strength",
            "Controls how strongly Aim Assist pulls toward targets. Higher values are easier to detect in replays.",
            0.0f, 1.0f, 0.35f, "RISK", true));
        c.mods.push_back(toggle("combat_snapaim", "Aim Snap",
            "Snaps your aim toward the closest enemy head when you press the fire trigger.", "RISK", true));
        c.mods.push_back(toggle("combat_meleereach", "Extended Melee Reach",
            "Increases the trace distance of knife and bayonet attacks.", "RISK", true));
        c.mods.push_back(toggle("combat_killaura", "Melee Aura",
            "Automatically applies melee damage to nearby enemies while active. This is a blatant cheat and is only suitable for private testing.",
            "RISK", true));
        c.mods.push_back(toggle("combat_nomuzzle", "No Muzzle Flash",
            "Hides muzzle flash particles locally so your view stays clear during sustained fire."));
        c.mods.push_back(toggle("combat_noshells", "No Shell Casings",
            "Stops ejected shell casings from spawning locally to reduce visual clutter."));
        c.mods.push_back(toggle("combat_hitmarker", "Hit Marker Sound",
            "Plays a local confirmation sound whenever a shot or melee hit connects."));
        c.mods.push_back(toggle("combat_damagenumbers", "Damage Numbers", "Shows floating damage numbers above targets you hit."));
        cats.push_back(std::move(c));
    }

    // 4 — Weapons
    {
        CategoryDef c{"weapons", "Weapons", "Weapon handling, equipment and attachment behaviour.", {}};
        c.mods.push_back(toggle("weapons_infammo", "Infinite Ammo",
            "Keeps every equipped firearm's current magazine full without depleting rounds.", "RISK", true));
        c.mods.push_back(toggle("weapons_infreserve", "Infinite Reserve",
            "Keeps reserve ammunition full when reloading.", "RISK", true));
        c.mods.push_back(toggle("weapons_rapidfire", "Rapid Fire",
            "Shortens the delay between shots for all firearms you hold.", "RISK", true));
        c.mods.push_back(toggle("weapons_instantreload", "Instant Reload",
            "Finishes weapon reloads immediately after they start."));
        c.mods.push_back(toggle("weapons_noreload", "No Reload Needed",
            "Automatically refills the magazine when it reaches zero without playing a reload."));
        c.mods.push_back(toggle("weapons_nodrop", "No Weapon Drop",
            "Prevents your held weapon from being dropped by hits, deaths or interaction input."));
        c.mods.push_back(toggle("weapons_infinity", "Infinite Durability",
            "Prevents weapon condition and attachment wear from decreasing."));
        c.mods.push_back(toggle("weapons_quickdraw", "Quick Draw",
            "Reduces the time needed to raise a weapon after switching or holstering."));
        c.mods.push_back(toggle("weapons_instantswitch", "Instant Switch",
            "Removes the equip delay when switching between weapons and equipment."));
        c.mods.push_back(toggle("weapons_nohitsway", "Zero Idle Sway",
            "Locks the weapon model to your hand with no breathing sway."));
        c.mods.push_back(toggle("weapons_noads", "Instant Scope",
            "Opens scopes and enters aim-down-sights instantly."));
        c.mods.push_back(toggle("weapons_noscope", "Remove Scope Overlay",
            "Hides the black scope vignette so you keep full peripheral vision while zoomed."));
        c.mods.push_back(toggle("weapons_nolights", "Disable Weapon Light",
            "Turns off tactical flashlight beams locally to avoid revealing your position."));
        c.mods.push_back(toggle("weapons_inflaser", "Always Laser",
            "Forces laser sights to stay on for weapons that support them."));
        c.mods.push_back(toggle("weapons_infammopickup", "Magnetize Ammo",
            "Pulls nearby ammunition boxes straight into your inventory."));
        c.mods.push_back(toggle("weapons_infgrenade", "Unlimited Grenades",
            "Prevents carried grenade counts from decreasing.", "RISK", true));
        c.mods.push_back(toggle("weapons_instthrow", "Instant Throw",
            "Skips the throw wind-up for grenades and throwables."));
        c.mods.push_back(cycle("weapons_grenadefuse", "Grenade Fuse",
            "Overrides the fuse duration on thrown grenades. Short fuses detonate almost immediately; long fuses act like timers.",
            {"Instant", "Short", "Default", "Long", "Very Long"}, 2));
        c.mods.push_back(toggle("weapons_nobomb", "Freeze Bomb Timer",
            "Stops the planted bomb countdown while active in bomb-defusal modes."));
        c.mods.push_back(toggle("weapons_instantplant", "Instant Plant",
            "Completes bomb planting as soon as the interaction begins."));
        c.mods.push_back(toggle("weapons_instantdefuse", "Instant Defuse",
            "Completes bomb defusal as soon as the interaction begins."));
        c.mods.push_back(toggle("weapons_longknife", "Long Knife",
            "Extends the knife hit trace so melee connects from further away.", "RISK", true));
        c.mods.push_back(toggle("weapons_bayonet", "Bayonet Always Ready",
            "Allows bayonet thrusts without the normal readiness delay."));
        c.mods.push_back(toggle("weapons_nosprintlower", "No Sprint Lower",
            "Keeps your weapon raised while sprinting instead of lowering it."));
        c.mods.push_back(toggle("weapons_nobloom", "No Barrel Bloom",
            "Removes movement and rapid-fire accuracy bloom from your shots."));
        c.mods.push_back(toggle("weapons_fullauto", "Force Full Auto",
            "Makes semi-automatic firearms fire continuously while the trigger is held.", "RISK", true));
        c.mods.push_back(toggle("weapons_autopistol", "Auto Pistol",
            "Lets pistols fire at their maximum cycle rate while the trigger is held."));
        c.mods.push_back(toggle("weapons_infmag", "Oversized Magazines",
            "Multiplies magazine capacity by eight for every firearm you pick up."));
        c.mods.push_back(toggle("weapons_fastbolt", "Fast Bolt Action",
            "Shortens bolt cycling time on bolt-action rifles."));
        c.mods.push_back(toggle("weapons_nopump", "Skip Pump Animation",
            "Removes the pump action delay from shotguns."));
        c.mods.push_back(toggle("weapons_infshells", "Unlimited Shotgun Shells",
            "Keeps shotgun tube and reserve counts full.", "RISK", true));
        c.mods.push_back(toggle("weapons_tinyrecoil", "Low Recoil",
            "Scales recoil down to ten percent without removing it completely."));
        c.mods.push_back(toggle("weapons_nospread", "Laser Accuracy",
            "Eliminates spread on all firearms you fire.", "RISK", true));
        c.mods.push_back(toggle("weapons_autoreload", "Auto Reload",
            "Starts a reload automatically whenever your magazine is empty and the weapon is not holstered."));
        cats.push_back(std::move(c));
    }

    // 5 — Visuals
    {
        CategoryDef c{"visuals", "Visuals", "Player markers, wall visibility, shaders and post-processing.", {}};
        c.mods.push_back(toggle("visuals_esp", "Player ESP",
            "Draws player markers, names and distances through walls. The overlay renders in a separate OpenXR quad layer without green-screen artifacts.",
            "RISK", true));
        c.mods.push_back(toggle("visuals_espnames", "ESP Names",
            "Shows each tracked player's display name under their marker."));
        c.mods.push_back(toggle("visuals_espdistance", "ESP Distance",
            "Adds the distance in meters to every player marker."));
        c.mods.push_back(toggle("visuals_esphealth", "ESP Health Bars",
            "Draws a health bar beside each tracked player marker."));
        c.mods.push_back(toggle("visuals_espteam", "ESP Team Colors",
            "Colors markers blue for teammates and red for enemies when the game exposes team information."));
        c.mods.push_back(toggle("visuals_espboxes", "ESP Boxes",
            "Draws a bounding box around tracked players instead of a simple dot marker."));
        c.mods.push_back(toggle("visuals_espskeleton", "ESP Skeleton",
            "Draws bone lines for tracked players so limb positions remain readable through cover."));
        c.mods.push_back(toggle("visuals_esplines", "ESP Tracer Lines",
            "Draws a straight line from your view toward each tracked player."));
        c.mods.push_back(toggle("visuals_espitems", "Item ESP",
            "Highlights weapons, ammo and objective items lying in the world."));
        c.mods.push_back(toggle("visuals_espbomb", "Bomb ESP",
            "Highlights the planted bomb and its carrier through walls."));
        c.mods.push_back(slider("visuals_espdistance_limit", "ESP Max Distance",
            "Maximum distance in meters at which player markers are shown.", 5.0f, 300.0f, 100.0f));
        c.mods.push_back(toggle("visuals_chams", "Player Chams",
            "Applies a flat bright material override to other player meshes so they stand out from the environment.", "RISK", true));
        c.mods.push_back(cycle("visuals_chamscolor", "Chams Color",
            "Selects the flat material color used by Player Chams.", {"Magenta", "Cyan", "Lime", "Red", "White", "Blue"}, 0));
        c.mods.push_back(toggle("visuals_fullbright", "Fullbright",
            "Raises the world's ambient and skylight contribution so dark corners are clearly visible."));
        c.mods.push_back(toggle("visuals_nofog", "No Fog",
            "Disables distance and height fog locally so long sightlines stay clear."));
        c.mods.push_back(toggle("visuals_noshadows", "No Shadows",
            "Turns off dynamic shadow casting locally for better visibility and performance."));
        c.mods.push_back(toggle("visuals_wireframe", "Wireframe World",
            "Renders the scene in wireframe to reveal geometry and player silhouettes behind thin walls."));
        c.mods.push_back(toggle("visuals_xray", "X-Ray Vision",
            "Applies a screen-wide depth trick that makes players visible through nearby walls.", "RISK", true));
        c.mods.push_back(toggle("visuals_nopost", "No Post Processing",
            "Disables bloom, lens flare and tone-mapping effects for a flat, competitive image."));
        c.mods.push_back(toggle("visuals_nomotionblur", "No Motion Blur",
            "Removes camera motion blur so fast turns stay sharp."));
        c.mods.push_back(toggle("visuals_novignette", "No Vignette",
            "Removes the dark screen-edge vignette from the local image."));
        c.mods.push_back(toggle("visuals_nobloom", "No Bloom",
            "Disables bloom glow around bright lights and muzzle flashes."));
        c.mods.push_back(toggle("visuals_nochromatic", "No Chromatic Aberration",
            "Removes color fringing at high-contrast edges."));
        c.mods.push_back(slider("visuals_gamma", "Gamma",
            "Adjusts the output gamma curve. Values above 1 brighten shadows without changing light placement.", 0.5f, 2.5f, 1.0f));
        c.mods.push_back(slider("visuals_brightness", "Brightness",
            "Adjusts overall display brightness in the local post-process pipeline.", 0.5f, 2.0f, 1.0f));
        c.mods.push_back(slider("visuals_contrast", "Contrast",
            "Adjusts contrast between dark and bright areas for easier target recognition.", 0.5f, 2.0f, 1.0f));
        c.mods.push_back(slider("visuals_saturation", "Saturation",
            "Adjusts color saturation. Zero produces a grayscale image; high values make team colors pop.", 0.0f, 2.0f, 1.0f));
        c.mods.push_back(slider("visuals_fov", "Field of View",
            "Overrides the local camera's horizontal field of view in degrees.", 60.0f, 130.0f, 90.0f));
        c.mods.push_back(toggle("visuals_sharpen", "Sharpening",
            "Applies a light sharpening pass to the local image so distant heads are easier to spot."));
        c.mods.push_back(toggle("visuals_nightvision", "Night Vision",
            "Applies a green monochrome amplification filter to the local view."));
        c.mods.push_back(toggle("visuals_thermal", "Thermal Vision",
            "Highlights warm player silhouettes against cooler world geometry."));
        c.mods.push_back(toggle("visuals_tracers", "Bullet Tracers",
            "Draws bright, long-lived tracer lines for every bullet you fire."));
        c.mods.push_back(toggle("visuals_hitboxes", "Show Hitboxes",
            "Draws collision capsules around players for debugging aim and hit registration."));
        c.mods.push_back(toggle("visuals_bones", "Show Bones",
            "Displays the local pawn skeleton for debugging weapon and hand alignment."));
        c.mods.push_back(toggle("visuals_nametags", "Always Show Nametags",
            "Shows player nametags regardless of distance or line of sight."));
        c.mods.push_back(toggle("visuals_nohud", "Hide HUD",
            "Hides the game's HUD widgets for a clean view of the scene."));
        c.mods.push_back(toggle("visuals_killfeed", "Hide Kill Feed",
            "Hides the kill feed while keeping other HUD elements visible."));
        c.mods.push_back(toggle("visuals_crosshair", "Force Crosshair",
            "Shows a permanent center crosshair even when the current weapon hides its own."));
        cats.push_back(std::move(c));
    }

    // 6 — World
    {
        CategoryDef c{"world", "World", "Time, gravity, physics and environment controls.", {}};
        c.mods.push_back(slider("world_timescale", "World Time Scale",
            "Scales global game time. Values below 1 slow the match; values above 1 speed it up.", 0.1f, 3.0f, 1.0f, "HOST", true));
        c.mods.push_back(toggle("world_freeze", "Freeze World Time",
            "Pauses global world time. In multiplayer sessions only the host's world can actually pause.", "HOST", true));
        c.mods.push_back(cycle("world_timeofday", "Time of Day",
            "Forces the map's sun angle to a fixed time of day when the level exposes a directional light or sky actor.",
            {"Default", "Dawn", "Morning", "Noon", "Dusk", "Midnight"}, 0));
        c.mods.push_back(slider("world_gravity", "World Gravity",
            "Overrides global Z gravity in cm/s^2. Negative values pull downward; positive values pull upward.",
            -2000.0f, 500.0f, -980.0f, "HOST"));
        c.mods.push_back(slider("world_playerscale", "World Scale",
            "Scales the world's time dilation and movement physics together for a macro or micro world feel.", 0.5f, 2.0f, 1.0f, "HOST"));
        c.mods.push_back(toggle("world_nofog", "Clear Weather",
            "Removes atmospheric fog and weather particles from the level locally."));
        c.mods.push_back(toggle("world_norain", "Disable Rain",
            "Hides rain and snow particle emitters so the scene stays crisp."));
        c.mods.push_back(toggle("world_noparticles", "Disable Particles",
            "Stops non-essential particle systems from rendering to improve visibility."));
        c.mods.push_back(toggle("world_nograss", "No Foliage",
            "Hides grass and small foliage instances that can conceal players."));
        c.mods.push_back(toggle("world_nosky", "Remove Sky Dome",
            "Hides the sky dome and distant backdrop so only playable geometry renders."));
        c.mods.push_back(toggle("world_infinite", "Infinite Match Time",
            "Keeps the round timer from reaching zero by resetting it while active.", "HOST", true));
        c.mods.push_back(toggle("world_extratime", "Long Rounds",
            "Adds a large buffer to the round timer when a match begins.", "HOST"));
        c.mods.push_back(action("world_spawncube", "Spawn Cube",
            "Spawns a physics cube at your aim point for testing physics and weapon impacts.", "ACTION"));
        c.mods.push_back(action("world_sphere", "Spawn Sphere",
            "Spawns a rolling physics sphere at your aim point. Fun for bowling into objectives.", "ACTION"));
        c.mods.push_back(action("world_clearprops", "Clear Spawned Props",
            "Removes every prop spawned by the World tools during this session.", "ACTION"));
        c.mods.push_back(toggle("world_keepclutter", "Limit Clutter",
            "Culls small decorative static meshes beyond twenty meters to keep sightlines clean."));
        c.mods.push_back(toggle("world_nolights", "Disable Dynamic Lights",
            "Turns off dynamic point and spot lights locally for a flat, consistent scene."));
        c.mods.push_back(toggle("world_fog", "Force Dense Fog",
            "Adds heavy local fog for testing visibility and thermal-style gameplay."));
        c.mods.push_back(toggle("world_blood", "Disable Gore",
            "Suppresses blood and impact decals locally."));
        c.mods.push_back(slider("world_sunpitch", "Sun Pitch",
            "Adjusts the local directional light pitch for custom shadow direction.", -80.0f, 80.0f, -45.0f));
        cats.push_back(std::move(c));
    }

    // 7 — Interaction
    {
        CategoryDef c{"interaction", "Interaction", "Use reach, doors, pickups and inventory access.", {}};
        c.mods.push_back(toggle("interaction_longreach", "Long Arm Interact",
            "Extends the distance used by your hand interaction traces so you can use buttons and levers from further away."));
        c.mods.push_back(toggle("interaction_grabany", "Grab Any Item",
            "Lets your hands pick up physics objects that are normally fixed or too heavy.", "LOCAL"));
        c.mods.push_back(toggle("interaction_autopickup", "Auto Pickup",
            "Automatically collects nearby weapons, magazines, armor and objective items."));
        c.mods.push_back(toggle("interaction_nocooldown", "No Use Cooldown",
            "Removes cooldowns on buttons, levers and other interactable actors."));
        c.mods.push_back(toggle("interaction_instantuse", "Instant Use",
            "Completes hold-to-use interactions immediately."));
        c.mods.push_back(toggle("interaction_openalldoors", "Open All Doors",
            "Unlocks and opens nearby doors regardless of team or key requirements."));
        c.mods.push_back(toggle("interaction_nolocks", "Disable Locks",
            "Bypasses key and permission checks on interactable objects."));
        c.mods.push_back(toggle("interaction_infcarry", "Unlimited Carry",
            "Lets you carry multiple objective items or equipment pieces at once."));
        c.mods.push_back(toggle("interaction_oob", "Out of Bounds Reach",
            "Extends interaction traces through thin walls so you can activate objects from the other side."));
        c.mods.push_back(toggle("interaction_autowire", "Auto Wire",
            "Automatically completes wiring or connection minigames when available."));
        c.mods.push_back(toggle("interaction_autohack", "Auto Hack",
            "Automatically solves hacking or code-entry interactions when the mode uses them."));
        c.mods.push_back(toggle("interaction_showprompts", "Always Show Prompts",
            "Displays interaction prompts even when the object is beyond the normal use range."));
        c.mods.push_back(slider("interaction_reach", "Interact Distance",
            "Sets how far the long interaction trace reaches in meters.", 1.0f, 20.0f, 4.0f));
        c.mods.push_back(toggle("interaction_fastmenu", "Fast Buy Menu",
            "Removes the open and close animation delays from the buy menu."));
        c.mods.push_back(toggle("interaction_autobuy", "Quick Buy Loadout",
            "Automatically buys the currently preferred rifle, armor and ammo when a buy phase starts."));
        c.mods.push_back(toggle("interaction_autostore", "Quick Store",
            "Automatically stores equipped items when entering a buy zone."));
        c.mods.push_back(toggle("interaction_infmagpickup", "Infinite Mag Pickups",
            "Stops dropped magazines from disappearing so you can reuse them indefinitely."));
        c.mods.push_back(toggle("interaction_autobandage", "Auto Use Bandage",
            "Automatically uses a bandage or healing item when your health falls below the configured threshold."));
        c.mods.push_back(slider("interaction_bandagehp", "Bandage Threshold",
            "Health percentage below which Auto Use Bandage triggers.", 10.0f, 90.0f, 50.0f));
        c.mods.push_back(toggle("interaction_autoplate", "Auto Use Armor",
            "Automatically equips or applies armor plates when your armor is damaged."));
        cats.push_back(std::move(c));
    }

    // 8 — Fun
    {
        CategoryDef c{"fun", "Fun", "Ragdolls, scale tricks, physics pranks and visual toys.", {}};
        c.mods.push_back(toggle("fun_ragdoll", "Ragdoll All Players",
            "Forces nearby player pawns into ragdoll state for local physics fun.", "HOST", true));
        c.mods.push_back(toggle("fun_giant", "Giant Mode",
            "Scales your pawn and camera up to triple size. Requires open space to avoid clipping."));
        c.mods.push_back(toggle("fun_tiny", "Tiny Mode",
            "Scales your pawn and camera down to one quarter size for a toy-soldier view."));
        c.mods.push_back(toggle("fun_lowgrav", "Moon Gravity",
            "Sets gravity to roughly one sixth of normal so every jump becomes a slow arc."));
        c.mods.push_back(toggle("fun_highjump", "Super Jump",
            "Multiplies jump impulse by four for enormous leaps."));
        c.mods.push_back(toggle("fun_speed", "Sonic Speed",
            "Sets movement speed to five times normal for fast traversal."));
        c.mods.push_back(toggle("fun_slowmo", "Slow Motion",
            "Drops world time scale to twenty-five percent for cinematic fights."));
        c.mods.push_back(toggle("fun_fastmo", "Fast Forward",
            "Raises world time scale to one hundred and fifty percent."));
        c.mods.push_back(toggle("fun_bigbullets", "Big Bullets",
            "Scales bullet and tracer visuals up to make shots easy to see."));
        c.mods.push_back(toggle("fun_rainbow", "Rainbow World",
            "Cycles the local light color through a rainbow palette."));
        c.mods.push_back(toggle("fun_disco", "Disco Lights",
            "Pulses local dynamic light colors and brightness to the beat of a built-in timer."));
        c.mods.push_back(toggle("fun_invert", "Inverted Controls",
            "Inverts vertical look for a disorienting challenge run."));
        c.mods.push_back(toggle("fun_spin", "Spinning Cameras",
            "Slowly rolls every tracked player's camera locally for a dizzy party effect."));
        c.mods.push_back(toggle("fun_nofriction", "Banana Floor",
            "Removes ground friction for every pawn the host controls, creating a slippery arena."));
        c.mods.push_back(toggle("fun_bounce", "Bouncy Players",
            "Restores a large fraction of vertical velocity on landing so players bounce."));
        c.mods.push_back(toggle("fun_ffa", "Free For All",
            "Disables team filtering locally so every other player is treated as an enemy.", "HOST"));
        c.mods.push_back(toggle("fun_teams", "Force Same Team",
            "Treats all players as teammates locally for hit color and team checks.", "HOST"));
        c.mods.push_back(action("fun_explode", "Launch Nearby Players",
            "Applies a radial impulse to nearby pawns and physics props for a shockwave prank.", "ACTION"));
        c.mods.push_back(action("fun_tornado", "Tornado Launch",
            "Lifts nearby physics objects and players into a spinning updraft.", "ACTION"));
        c.mods.push_back(toggle("fun_teleportall", "Gather Everyone",
            "Teleports nearby players to a point in front of you when host authority is available.", "HOST", true));
        c.mods.push_back(toggle("fun_evil", "Creepy Ambience",
            "Replaces ambient cues locally with low-pass filtered eerie tones for custom game modes."));
        c.mods.push_back(toggle("fun_voices", "Robot Voice",
            "Adds a light pitch-shift effect to your microphone monitor locally."));
        c.mods.push_back(toggle("fun_squeak", "Squeaky Steps",
            "Plays a cartoon squeak whenever your pawn lands from a jump."));
        c.mods.push_back(toggle("fun_vibrate", "Controller Rumble",
            "Enables stronger haptic feedback on shots, hits and landings."));
        c.mods.push_back(toggle("fun_trails", "Player Trails",
            "Draws a bright ribbon behind every tracked player for easy visual tracking."));
        c.mods.push_back(toggle("fun_fireworks", "Impact Fireworks",
            "Replaces bullet impact effects with colorful burst particles locally."));
        c.mods.push_back(toggle("fun_paint", "Paintball Mode",
            "Gives bullet impacts bright team-colored splats for a paintball match."));
        c.mods.push_back(toggle("fun_ball", "Gravity Ball",
            "Spawns a bouncy physics ball at your hand when the menu opens."));
        c.mods.push_back(toggle("fun_pet", "Follow Companion",
            "Spawns a small floating companion that follows your left hand around."));
        c.mods.push_back(toggle("fun_hat", "Tiny Hat",
            "Attaches a tiny prop hat on top of your own viewmodel for style."));
        c.mods.push_back(toggle("fun_noclipall", "Noclip Everyone",
            "Disables collision on nearby pawns when the host has authority."));
        c.mods.push_back(toggle("fun_bighead", "Big Heads",
            "Scales the head bone of nearby players up for a classic party mode."));
        cats.push_back(std::move(c));
    }

    // 9 — Lobby
    {
        CategoryDef c{"lobby", "Lobby", "Host-side match controls, bot management and round state.", {}};
        c.mods.push_back(action("lobby_start", "Start Match",
            "Requests an immediate match start from the current lobby host.", "HOST"));
        c.mods.push_back(action("lobby_restart", "Restart Match",
            "Restarts the current match or map from the host's game mode actor.", "HOST"));
        c.mods.push_back(action("lobby_skipwarmup", "Skip Warmup",
            "Ends the warmup phase immediately and moves to the first live round.", "HOST"));
        c.mods.push_back(action("lobby_win", "Win Round",
            "Forces the current round to end in your team's favor when host authority is present.", "HOST"));
        c.mods.push_back(action("lobby_lose", "Lose Round",
            "Forces the current round to end in the opposing team's favor.", "HOST"));
        c.mods.push_back(action("lobby_draw", "Draw Round",
            "Ends the current round with no winner.", "HOST"));
        c.mods.push_back(action("lobby_nextmap", "Next Map",
            "Asks the host game mode to advance to the next map in rotation.", "HOST"));
        c.mods.push_back(action("lobby_instantswitch", "Swap Teams",
            "Requests a team swap for the local player through the game mode.", "HOST"));
        c.mods.push_back(action("lobby_spectate", "Toggle Spectate",
            "Toggles spectator mode for the local player when the game mode allows it.", "HOST"));
        c.mods.push_back(toggle("lobby_pause", "Pause Match",
            "Requests a host pause of the current match clock and actors.", "HOST"));
        c.mods.push_back(toggle("lobby_bots", "Fill With Bots",
            "Keeps empty player slots filled with AI bots when the selected mode supports them.", "HOST"));
        c.mods.push_back(action("lobby_kickbots", "Remove All Bots",
            "Removes every AI bot currently spawned by the game mode.", "HOST"));
        c.mods.push_back(slider("lobby_roundtime", "Round Time Minutes",
            "Sets the round timer length in minutes for modes that expose a configurable clock.", 1.0f, 30.0f, 5.0f, "HOST"));
        c.mods.push_back(slider("lobby_scorelimit", "Score Limit",
            "Sets the number of rounds or points needed to win the match.", 1.0f, 30.0f, 10.0f, "HOST"));
        c.mods.push_back(slider("lobby_respawntime", "Respawn Delay Seconds",
            "Overrides the respawn delay used by the game mode.", 0.0f, 30.0f, 5.0f, "HOST"));
        c.mods.push_back(toggle("lobby_friendlyfire", "Enable Friendly Fire",
            "Turns on friendly fire in the current match when the host can change mode rules.", "HOST"));
        c.mods.push_back(toggle("lobby_nofriendlyfire", "Disable Friendly Fire",
            "Turns off friendly fire for the lobby when host rule changes are available.", "HOST"));
        c.mods.push_back(toggle("lobby_unlimitedrounds", "Unlimited Rounds",
            "Keeps the match running after the score limit is reached.", "HOST"));
        c.mods.push_back(toggle("lobby_allmaps", "Unlock All Maps",
            "Removes local map-selection restrictions in the create-game screen."));
        c.mods.push_back(toggle("lobby_allmodes", "Unlock All Modes",
            "Removes local mode-selection restrictions in the create-game screen."));
        c.mods.push_back(action("lobby_copycode", "Copy Server Code",
            "Copies the current lobby join code to the device clipboard when the game exposes it.", "ACTION"));
        cats.push_back(std::move(c));
    }

    // 10 — Engine
    {
        CategoryDef c{"engine", "Engine", "Unreal runtime, console variables, diagnostics and performance.", {}};
        c.mods.push_back(toggle("engine_console", "Enable Developer Console",
            "Unlocks the Unreal developer console so commands can be entered or executed by the menu.", "LOCAL"));
        c.mods.push_back(action("engine_exec_test", "Run Engine Probe",
            "Runs a read-only diagnostic pass against the Unreal object tables and writes the result to the debug status line.", "ACTION"));
        c.mods.push_back(toggle("engine_fps", "Show FPS",
            "Enables Unreal's on-screen frame rate and frame time display."));
        c.mods.push_back(toggle("engine_stats", "Show Render Stats",
            "Toggles Unreal's render statistics overlay for frame timing and draw calls."));
        c.mods.push_back(toggle("engine_collision", "Show Collision",
            "Enables the console collision debug view so collision primitives are drawn in the world."));
        c.mods.push_back(toggle("engine_bounds", "Show Bounds",
            "Draws bounding boxes around actors to inspect bounds and culling."));
        c.mods.push_back(toggle("engine_nav", "Show Navigation",
            "Displays the navigation mesh and path query debug information."));
        c.mods.push_back(toggle("engine_vsync", "Disable VSync",
            "Turns off vertical sync for the rendering thread when the RHI honours the setting."));
        c.mods.push_back(slider("engine_fpslimit", "FPS Limit",
            "Caps the frame rate to a fixed value to save battery or stabilize frame pacing.", 30.0f, 120.0f, 72.0f));
        c.mods.push_back(slider("engine_resolution", "Resolution Scale",
            "Scales the internal render resolution. Lower values improve performance; higher values sharpen the image.", 50.0f, 150.0f, 100.0f));
        c.mods.push_back(toggle("engine_tonemapper", "Disable Tone Mapper",
            "Turns off the filmic tone mapper for a flatter, high-contrast image."));
        c.mods.push_back(toggle("engine_tsr", "Disable Temporal AA",
            "Disables temporal anti-aliasing and upscaling so the image stays crisp in motion."));
        c.mods.push_back(toggle("engine_lumen", "Disable Lumen",
            "Disables Lumen global illumination and reflections when the engine build supports the switch."));
        c.mods.push_back(toggle("engine_nanite", "Disable Nanite",
            "Disables Nanite virtualized geometry rendering for a lower-cost fallback path."));
        c.mods.push_back(toggle("engine_occlusion", "Disable Occlusion Culling",
            "Turns off software occlusion queries so hidden geometry still renders."));
        c.mods.push_back(toggle("engine_async", "Disable Async Compute",
            "Turns off asynchronous compute work to troubleshoot GPU timing or flicker."));
        c.mods.push_back(toggle("engine_log", "Verbose Logging",
            "Raises the local log verbosity so engine warnings are written to logcat."));
        c.mods.push_back(action("engine_gc", "Force Garbage Collection",
            "Asks the Unreal garbage collector to run a full collection pass.", "ACTION"));
        c.mods.push_back(action("engine_flush", "Flush Rendering Commands",
            "Forces the render thread to flush pending rendering commands.", "ACTION"));
        c.mods.push_back(action("engine_reloadcfg", "Reload Config",
            "Requests the engine to reload its configuration files without restarting the match.", "ACTION"));
        c.mods.push_back(toggle("engine_benchmark", "Benchmark Overlay",
            "Shows a compact average/min FPS and frame-time readout drawn by the menu overlay."));
        c.mods.push_back(toggle("engine_dumpobjects", "Log Active World Actors",
            "Writes a concise list of actors in the current world to logcat for diagnostics."));
        cats.push_back(std::move(c));
    }

    // 11 — Settings (handled by menu_ui itself; never forwarded to the SDK).
    {
        CategoryDef c{"settings", "Settings", "Menu appearance, interaction and safety controls.", {}};
        c.mods.push_back(cycle("ui_theme", "Theme",
            "Selects the menu accent palette. The default Galaxy theme matches the II Universal Menu blue-on-deep-space look.",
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
    CategoryDef c{"home", "Home", "Menu overview, session status and quick actions.", {}};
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

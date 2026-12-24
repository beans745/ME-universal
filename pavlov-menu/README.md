# ME (Pavlov) - Pavlov Shack (Unreal Engine 5.1 / OpenXR)

Standalone, client-side OpenXR overlay port of **ME Universal Menu** for
`com.vankrupt.pavlov` (Pavlov Shack, Unreal Engine 5.1). It is a separate
arm64 library (`libIIPavlovMenu.so`) with its own spawn-time loader; it does
not replace, bundle or modify `libIIUniversalMenu.so` or the existing Unity
injector. The in-VR menu is branded **ME (Pavlov)**.

> **Private / offline lobbies only.** Modifying online games can get your
> account banned. Use **Disable All Mods** / **Panic Disable & Close** before
> leaving a session.

## v0.4.0 follow-up fixes: skeleton, aimbot, ESP, self-contained folder

> **Verification status:** built clean (arm64-v8a Release, zero warnings) and
> live-probed in an offline TDM match on Quest 3S against Pavlov 1.0.33. The
> in-round probe captured 17 tracked targets with 21 compacted bones each,
> head/feet separation 165.5 cm and feet on the avatar root ground plane;
> ESP layer rendering stayed active (`esp=1`, `espEyes=2`,
> `espRendered == espLayers`). Visual marker alignment in the headset and
> aimbot fire on a bot were not captured before the test process was killed
> by Android low-memory; those remain to be confirmed in a fresh round.
> `fireHooked` is false on Pavlov 1.0.33 (the old entry signature no longer
> matches), so the fire-time override is inactive and the live-projectile
> velocity redirect is the active aim path.

- **Skeleton FK.** `RawRefBonePose` is parent-local, not component-space.
  Skeleton sampling now composes the full parent chain with
  `ComponentToWorld` translation/rotation/scale (clamped world scale) using a
  generation-stamped thread-local cache and cycle guard. The previously empty
  `CachedComponentSpaceTransforms` is no longer required.
- **Aimbot head target.** The head aim point is the raw head bone with the
  legacy +8 cm offset removed; skeleton head, ESP head ring, box top and aim
  target use the same world point. The foot midpoint is projected onto the
  avatar-root ground plane along component up. Degenerate FK poses (max span
  below 25 cm) fall back to component-scaled 165/85/80 cm body estimates.
- **Bounds.** The `BoolProperty+0x7a` masks `bCachedLocalBoundsUpToDate`
  (`0x01`) and `bCachedWorldSpaceBoundsUpToDate` (`0x02`) are resolved live;
  component-local bounds are transformed by `ComponentToWorld` before building
  the ESP box.
- **ESP layout and filtering.** Distance labels flip above the box and clamp
  into view; the health number picks the bar side that fits; single-endpoint
  synthetic boxes are viewport-culled by intersection; `visuals_esp` alone
  draws a base dot marker; dead/team colours and the on-screen box requirement
  are preserved.
- **Aimbot skips dead players automatically.** `combat_skipdead` (Skip Dead
  Targets) now defaults on at launch, and `pick_aim_point_locked` re-reads the
  candidate's `VHealthComponent` `bDead` flag and Health/MaxHealth at aim time
  (`aim_point_dead_locked`). A target that dies between ESP scans is dropped
  from the aim list instead of steering fired projectiles at the corpse; the
  ESP scan also skips dead targets while the filter is on.
- **Self-contained folder.** `pavlov-menu/` now bundles what it needs to reach
  the headset: Windows `platform-tools/adb.exe` (plus DLLs), Linux
  `platform-tools-linux/adb`, `frida-server/frida-server-17.32.1-android-arm64.xz`,
  the pinned Frida 17.32.1 Python runtime under `tools/`
  (`frida_runtime.json`, `vendor/`, `vendor-linux/`), `tools/connect_headset.py`
  and `frida/frida_bootstrap.py`. `ConnectHeadset.bat` connects ADB (USB,
  saved IP, mDNS or quick LAN scan); `InjectPavlov.bat` starts frida-server and
  launches the harness. Only Python 3.7+ is required -- the first run unpacks
  the bundled Frida core into `%LOCALAPPDATA%\MEUniversal` (or
  `$XDG_CACHE_HOME` on Linux); no pip install or separate adb download.
- **Spawn/attach recovery.** `pavlov_test.py` no longer aborts with a
  traceback when Frida's spawn attach fails (reported error:
  `frida.TransportError: agent connection closed unexpectedly`). It discards
  the spawned process, force-stops Pavlov, launches it through Activity
  Manager for the Android user that actually has the package installed
  (auto-detected from `dumpsys package` / `pm list packages --user`, e.g.
  user 10 on Quest), waits for the PID and retries attach. Frida spawn errors
  (previously only `InvalidArgumentError`) fall through the same path, and
  attach failures log the relevant logcat crash/agent lines.
  `pavlov_inject.py` also replaces leftover frida-server processes that are
  not the bundled binary at `/data/local/tmp/fs` (wrong version/path) and
  restarts the bundled server once before retrying a failed launch.

## What's new in v0.4.0

> **Verification status:** v0.4.0 is static/build-verified, and has a
> boot/lobby live smoke test on Quest 3S (spawn load, overlay render, menu
> open/close, tab/paging, slider/DEF controls, world-space resize drag, Aim
> FOV Ring with Player ESP off) driven through the harness pointer API.
> Physical controller input, in-round gameplay, the new gameplay handlers and
> ESP markers on real players still need a private/offline round.

Menu visual overhaul, world-space resize, 51 added rows and an audit pass over
the existing mods. The curated registry is now **9 categories / 180 mods**
(was 9 / 131): Main, Player (24), Movement (20), Combat (25), Weapons (49),
Visuals (22), Enemies (7), Engine (6) and Settings (27). Row mix: 71 toggles,
6 cycle rows, 13 dropdown rows, 68 sliders and 22 action rows. `ui_large` and
the inert `ui_sounds` row were retired (resize/scale and a real feedback pulse
replace them) for +51 added / -2 removed = 49 net-new rows.

- **ME Red glass + kinetic visuals (menu_ui).** Default ME Red theme now drives
  dark red-tinted glass cards with gradient borders, a top sheen, subtle
  vignette and a slow scanline sweep; interactive ME logo/pulse; capped ember
  particle layer (28 particles max) and red-accented selection, slider fill
  and dropdown highlight. Hover, press, toggle knob, slider knob/fill, sidebar
  selection, category-switch fade, panel reveal fade and dropdown open all use
  eased motion driven by frame time. `ui_animate` off snaps everything to its
  final state. Hitboxes stay at final layout coordinates during animations.
- **World-space resize + UI scale.** New Settings rows:
  - `ui_width` Panel Width (0.80-1.80 m, default 1.10): continuous panel
    width. The bottom-right corner grip is a world-space drag handle: press
    the trigger on it and pull away from or toward the panel centre to grow or
    shrink the quad at its fixed 5:3 aspect. The drag is latched while the
    trigger is held (the ray may leave the quad), clicks underneath and game
    action are suppressed during the drag, and release restores normal pointer
    routing. Only the quad size changes; the 1600x960 swapchain is reused.
  - `ui_scale` UI Scale (0.80-1.20x, default 1.0): scales text, row footprint
    and page capacity so density visibly changes without overlap.
  - `ui_glow` Accent Glow (0-1.5x, default 1.0): scales accent glows, sheen
    and border brightness.
  - `ui_activeonly` Show Active Only, `ui_sort` Sort Mods (Registry Order /
    Active First / A-Z), `ui_activecount` Active Count Badge, `ui_feedback`
    UI Feedback Pulse (press pulse, action flash and transient toast; visual
    only, no controller haptics).
  - `ui_reset_combat` Reset Combat & Enemies, `ui_reset_weapons` Reset
    Weapons, `ui_reset_visuals` Reset Visuals: scoped reset actions for their
    category groups; Disable All Mods remains the full reset.
- **Overlay render pacing.** The 40 Hz menu render gate is removed; the menu
  renders at the headset display rate so eased animations stay smooth. Open
  visibility hooks reset timing and drag state on show/hide/toggle/close/stop.
- **Player rows (10):** Health Regeneration (HP/s toward MaxHealth while
  alive), Max Health (0.5x-5x), Damage Taken (0x-2x multiplier), Fall Damage
  Scale (0x-3x on `PavlovMovementComponent.FallDamage`), Footstep Interval
  (0.25x-4x on `FootStepInterval`/`MinFootStepInterval`), Motion Vignette
  Scale, Left-Handed Mode, Armor Regeneration, Player Height Offset,
  Teleport Fade Duration. Driven fields capture a baseline and restore it when
  returned to default or disabled.
- **Movement rows (2):** Jump Height (0.25x-3x `JumpZVelocity`) and
  Extra Jumps (Off / 2 / 3 / 5 jumps by overriding `Character.JumpMaxCount`
  while active; Off restores the baseline. Pavlov has no built-in jump input,
  so it needs a jump keybind or game-side input).
- **Combat rows (4):** Bullet Gravity (0x-3x on local projectiles), Aim Only
  While Firing (aim assist only acts while the trigger is held), Aim Lead
  Factor (0x-3x on the lead-prediction distance), Aim FOV Ring (overlay ring
  around view centre matching the Aimbot FOV angle; hidden at 180 degrees and
  above where targeting is 360-style). Aim FOV Ring works with Player ESP off.
- **Weapons rows (10):** Recoil Pitch, Recoil Lateral, Recoil Translation,
  Pivot Recoil Pitch, Pivot Recoil Yaw, Recoil Curve, Burst Spacing, Pocket All
  Magazines, Refill Held Weapon (game-thread action) and Give Starter Kit
  (game-thread action giving the local pawn a starter loadout via the same
  local-only `PavlovPawn.Give` path as Weapon Spawner).
- **Enemies rows (3):** Enemy Speed (scales tracked enemy movement speed),
  Strip Enemy Armor (drives tracked enemy armor to zero while active) and Kill
  Nearest Enemy (game-thread action that applies damage to the nearest tracked
  enemy). All target-side modifications are local and only act on other
  players already discovered by the private-lobby tracker.
- **Engine rows (3):** Log Binding Coverage (logs which optional fields
  resolved), Log Tracked Players (one line per tracked player to logcat) and
  Rebind Local Player (re-resolves local pawn/components immediately; refused
  while any mod is active).
- **ESP style rows (9):** Box Style (Full Box / Corners / Minimal), Box Fill
  (translucent fill inside the ESP box), ESP Tracers (thin lower-view-centre
  line to each marker), ESP Head Ring (ring at the projected head), Distance
  Unit (Meters / Feet), Health Numbers (numeric HP beside the health bar), Enemy
  Color (Red / Amber / Cyan / Magenta / Green palette), ESP Opacity (0.25-1.0
  global ESP alpha) and ESP Text Scale (0.75x-1.5x for names, distance and HP
  numbers). All are per-eye overlay-only and respect the existing vertex
  budgets and distance fade.
- **Dropdown expansion (13 rows).** Four new dropdowns join the nine v0.3.0
  ones (Name Spoofer 5, Aim Bone 4, Target Priority 3, Weapon Spawner 27,
  Vehicle Spawner 10, Team Override 3, Theme 14, UI Style 7, Mods Per Page 3):
  ESP Box Style (3), ESP Distance Unit (2), ESP Enemy Color (5) and Sort Mods
  (3). Fire Rate (6) and Burst Count (6) stay inline cycle rows.
- **Audit and lag fixes across existing mods:**
  - `PropCacheKey` now stores its property name inline (length-bounded copy)
    with a class+name hash, removing the per-lookup string key and heap
    allocation from the reflection cache hot path.
  - Bullet scans reject duplicate actors with an O(1) scratch set instead of a
    linear walk over the cache for every candidate object.
  - ESP/aim target scratch vectors are reused across ticks instead of
    reallocating/regrowing every frame; transparent `state_locked`,
    `toggle_locked` and `slider_value_locked` lookups avoid temporary
    `std::string` construction in per-tick handlers.
  - Per-second regeneration uses a wall-clock frame delta, so enabling a
    regen slider no longer produces a one-frame spike.
  - Field restore logic only writes a baseline back when the field still
    holds the value we last drove, so game-side changes are not overwritten on
    disable. God Mode releases its Health hold before regeneration runs; Max
    Health, Damage Taken, Fall Damage Scale, Recoil and Pivot Recoil restore
    their captured baselines.
  - Fast-bolt disable no longer zeroes live `BoltReleaseTimer` / `SlideTimer`
    countdown fields (which could freeze an in-flight bolt cycle); only the
    captured config durations are restored.
  - `engine_exec_test` now performs a fresh reflection scan and report rebuild
    instead of being a no-op once the SDK has initialised.
  - Burst Count and Burst Delay overrides are tracked separately, so returning
    Burst Count to Default restores `BurstCount` even while Burst Spacing stays
    active; `pv_stop` takes the overlay state mutex like the other `pv_*`
    entry points.
- **Live smoke test (boot/lobby only).** v0.4.0 loaded at spawn on Quest 3S
  (`libReady`, `bound`, `xrHooked`, `vkHooked`, `mapped=26/26`, `tracked=137`,
  `pumpHooked=true`; `fireHooked=false` in the boot lobby). With the menu open
  it rendered every display frame (`rendered`/`layers` advancing, `cpu_ms`
  ~0.35-0.45), switched tabs, paged, toggled Aim FOV Ring, adjusted sliders and
  reset Panel Width with DEF, and dragged the corner grip (`panel` 1.09 -> 0.85
  -> DEF reset 1.10, `hit=1` during drag and `hit=0` after release). Aim FOV
  Ring on with Player ESP off raised `active=1`, `espEyes=2` and advancing
  `espRendered`/`espLayers` (~0.3-1.1 ms); turning it off cleanly returned
  `active=0`, `espEyes=0`. This used harness pointer injection, not a physical
  controller; in-round gameplay, new gameplay handlers and ESP markers on real
  players remain untested.

## What's new in v0.3.0

> **Verification status:** v0.3.0 is static/build-verified only. No headset
> live testing was performed for this release; the Pavlov 1.0.33 game update
> changed native code under the dynamic hook resolvers, so live hook/overlay
> and in-round behaviour still need confirmation in a private/offline lobby.

Reliability and control update. The curated registry is now **9 categories /
131 mods** (was 9 / 125): Main, Player (14), Movement (18), Combat (21),
Weapons (39), Visuals (13), Enemies (4), Engine (3) and Settings (19). The
new rows are 6 OP actions (Kill All Enemies plus 5 bomb actions), the
27-option Weapon Spawner and 10-option Vehicle Spawner are now dropdowns, and
all 43 sliders use the new minus/plus/track/DEF control.

- **Registry (9 categories / 131 mods).** Row mix: 61 toggles, 5 cycle rows,
  9 dropdown rows, 43 sliders and 13 action rows. The 9 dropdowns are Name
  Spoofer / Hider (5 choices), Aim Bone (4), Target Priority (3), Weapon
  Spawner (27), Vehicle Spawner (10), Team Override (3), Theme (14), UI Style
  (7) and Mods Per Page (3). Dropdown rows keep the existing cycle
  value/state handling (`ModValue.cycle`) and are reported to the SDK as
  Cycle, so existing settings and state handling stay compatible.

- **GUI rebrand (red/black + interactive ME ASCII logo).** Default theme is now
  **ME Red** (red/black; index 0 of the 14 `ui_theme` choices, with Void as
  index 13 so all 14 options are selectable). The menu background renders an
  interactive ME-monogram ASCII art logo (mouse-proximity glow, scan sweep,
  subtle glitch pulse, red ember particles) behind the main panel; "Animated
  Background" toggles the motion while keeping the logo visible.
  Sidebar/header/controls were retinted to match the red/black look.

- **Dynamic Frida hook resolution (Pavlov 1.0.33-ready).** Game updates move
  native code, so neither hook depends on a hardcoded offset any more. The
  native SDK resolves `UObject::ProcessEvent` from the live vtable slot
  (cached atomically) and exports `pv_process_event_addr` /
  `pv_set_pump_target`; `frida/pavlov_spawn.js` polls every 200 ms while the
  pump hook is unresolved, registers the address, attaches
  `Interceptor.attach`, and only then calls `pv_pump_hook_ready(1)` so the
  native prologue check accepts the registered target. A native
  `try_to_lock` guard prevents the JS poll from deadlocking with the game
  thread. The fire-time aim hook is found by scanning executable
  `libUnreal.so` mappings for its 88-byte position-independent entry
  signature (`FIRE_HOOK_PATTERN`), with up to 3 attempts 2 s apart; a missing
  or ambiguous signature (not exactly 1 match) leaves fire-time aim disabled
  with a clear log instead of hooking a guessed address (bullet-velocity aim
  remains).
  Both hooks were only static/build-verified for this release; live attach on
  the updated game build was not tested here.

- **New OP actions (exact row IDs; host/offline only, see the safety model
  for authority gates).** All six are
  queued from the overlay thread and executed only on the game thread through
  the `pv_game_pump` ProcessEvent hook. There is no off-thread tick fallback:
  if the pump hook is not ready/attached, queued requests are logged and
  expired after about 5 seconds instead of calling UFunctions concurrently
  with the game thread. They carry the RISK badge and confirmation, and log a
  clear reason when they refuse or cannot run. They only affect the local
  client and send nothing to a server; use them only in private/offline host
  lobbies.
  - **Kill All Enemies (`op_killall`, Combat)** — requires local controller and
    pawn, and requires the local pawn's reflected `Role` to be
    `ROLE_Authority` (3); on clients it logs `host/offline only ... not
    attempting` and does nothing. Walks live tracked player `PavlovPawn`
    objects only: lobby ghosts/spectators (classes deriving from GhostPawn, or
    names containing Ghost/Spectator), Zombie/bot classes (name containing
    Zombie or Bot), `Default__` archetypes, the local pawn and its controller
    pawn, and dead pawns (`bDead` true or `Health <= 0`) are skipped. For each
    remaining target it resolves the `VHealthComponent` and calls
    `VHealthComponent.Kill` on the game thread. Only when that native call is
    unavailable or has no effect does it fall back to writing `Health = 0` and
    `bDead = true` on the health component (logged as `fallback`). It does not call any zombie-specific function
    (players only). Team Override is honored: Game Teams refuses to run if the
    local team cannot be resolved and otherwise skips pawns whose team
    (`PlayerState.TeamId`, pawn fallback) equals the local team or cannot be
    resolved; Free For All treats every other tracked player as an enemy; All
    Teammates skips everyone. Logs counts of enemies, killed, fallback,
    no-effect, skipped team/dead/no-health plus team mode.
  - **Instant Plant (`weapons_instantplant`, Weapons)** — requires the local
    pawn, a live unplanted `Bomb` in Armed state (`State=1`) that is already
    bound to a valid local hand `Controller` (the local right or left
    `VRItemController`), host/offline authority (`Bomb.Role ==
    ROLE_Authority`), and a `BombPlantSpot` on the map. It never fabricates
    or modifies a controller; the local hand-controller check fails closed
    when controllers are not resolved, and StandBy/dropped bombs are refused.
    Resolves the nearest `BombPlantSpot` (via
    `PavlovStatics.FindClosestBombPlantSpot` with `BombPlantSpot` scan
    fallback) and calls `Bomb.PlantAt(Spot, bForce=true)` on the game thread
    after resolving the `Spot`/`bForce` parameters by name (skipped and logged
    if unresolved), skipping the hold-to-plant timer, using the bomb's
    existing controller. Logs clearly when no local pawn, no live/Armed bomb,
    no local controller, no plant spot, non-authority, parameters unresolved,
    or `PlantAt` had no effect.
  - **Plant Anywhere (`weapons_plantanywhere`, Weapons)** — works on an
    unplanted StandBy (`State=0`) or Armed (`State=1`) bomb and requires the
    local pawn, host/offline authority (`Bomb.Role == ROLE_Authority`), a
    live bomb and a `BombPlantSpot`. Calls `Bomb.PlantAt(nearest
    BombPlantSpot, bForce=true)` on the game thread regardless of the
    player's distance to that spot. For a StandBy bomb it uses the native
    null-controller force path; a stale controller pointer on a StandBy bomb
    is temporarily zeroed so the helper never dereferences it. For an Armed
    bomb whose `Controller` is null/invalid it temporarily borrows a local
    `VRItemController` for the call; an existing valid controller is left
    untouched. The previous Controller value is restored only if the dispatch
    failed or the bomb did not become Planted **and** the field still holds
    the value written; on a successful plant the native result is left
    untouched (a stale StandBy pointer stays cleared). It does not create a
    bomb or a plant spot, resolves UFunction parameters fail-closed, and logs
    when the bomb is already planted, not plantable, non-authority, no spot is
    found, parameters are unresolved, or the dispatch had no effect.
  - **Defuse Bomb (`weapons_defuse`, Weapons)** — requires the local pawn, a
    live bomb in Planted state (`State=2`), and host/offline authority
    (`Bomb.Role == ROLE_Authority`). Calls `Bomb.Defuse(Defuser=local pawn,
    bSnipped=false)` directly on the game thread without holding the defuse
    interaction, resolving `Defuser`/`bSnipped` by name and skipping if
    unresolved, then logs the bomb state before/after (`no effect` if it did
    not change). Refuses and logs when no bomb exists, the bomb is not planted,
    parameters are unresolved, or the client lacks authority.
  - **Detonate Bomb (`weapons_detonate`, Weapons)** — requires a live bomb not
    already `Detonated` (4) or `Defused` (5) and host/offline authority
    (`Bomb.Role == ROLE_Authority`). Calls `Bomb.Detonate` on the game thread
    to skip the fuse timer and logs the state before/after (`no effect` if it
    did not change). Refuses and logs when no bomb exists, the bomb already
    ended, or the client lacks authority.
  - **Give Bomb (`weapons_givebomb`, Weapons)** — requires the local pawn, a
    live unplanted bomb in a non-terminal state (not Planted=2; StandBy=0 and
    Armed=1 are accepted), and host/offline authority (local pawn `Role ==
    ROLE_Authority`=3). Refuses with a log on clients. Also refuses if the
    resolved `PavlovPawn.GiveBomb` UFunction carries Net/NetReliable RPC flags
    (checked from `uf.flags`) or if its `Bomb` parameter cannot be resolved.
    Calls `PavlovPawn.GiveBomb(bomb)` on the local pawn on the game thread
    (local inventory bomb-slot path), then calls `PavlovPawn.IsCarryingBomb`
    and logs dispatched/carrying plus the local pawn role and bomb state
    before/after. Logs clearly when no bomb/local pawn exists, the bomb is
    planted or the state cannot be given, the client is not authority, or the
    UFunction/parameter is missing.

- **Weapon Spawner fixed (`weapons_gunspawn` + `weapons_gungive`).** The
  spawner is a 27-option dropdown (AK-47, AK-12, AK-47 Classic, M4 (Vanas),
  AUG, AWP, M16, AR-9, SMG, MP5, P90, Uzi, Deagle, M9, 1911, Revolver,
  SPAS-12, Sawed-Off, Auto Shotgun, Drum Shotgun, Trench Gun, SKS, Kar98,
  Thompson, Taser, Crowbar, Knife). It resolves the selected name against raw
  FNames in the live `PavlovGameState.SpawnableEquipment` list (exact
  case-insensitive match first, then normalized-key fallback). **Spawn
  Weapon** calls only the local `PavlovPawn.Give` UFunction on the game
  thread with `EquipmentName` set to the matched raw FName, `Skin=0`,
  `bWithAmmo=1`, `bByBuyMenu=0`. All four parameter offsets are resolved by
  name and the call fails closed if any is unresolved; `Give` itself is also
  refused if its UFunction carries Net/NetReliable RPC flags. No `ServerGive`,
  `Buy`, `ServerBuy` or other NetServer RPC is invoked anywhere in the client,
  avoiding the server-call path that can disconnect online clients. The native
  `Give` implementation only builds the weapon for a local pawn with
  `ROLE_Authority`; it logs the dispatched result, the local pawn `Role` (with
  a `host/offline only` note when not `ROLE_Authority`) and local `VRGun` count
  before/after (`count unchanged` if no new gun appeared). It needs a round
  whose `SpawnableEquipment` list contains the selected weapon; the
  boot/ghost menu has an empty list and logs that.

- **Vehicle Spawner fixed (`weapons_vehicle` + `weapons_vehiclespawn`).**
  10-option dropdown (Panzer IV, Sherman, T-34, Tiger, ATV, Truck,
  Kubelwagen, Willys Jeep, Willys (Soviet), Motorcycle). Resolves the live
  authority game mode via `PavlovGameState.AuthorityGameMode` (accepting
  Blueprint `PavlovGameMode` subclasses such as `BaseGameMode_C`,
  `PushGamemode_C`, `TTTv2GameMode_C`, ...; rejects `Default__` archetypes),
  with a fallback scan for a live instance whose class chain is-a
  `PavlovGameMode`. It reads raw FNames from `PavlovGameState.VehicleInfoMap`
  and preserves the exact FName spelling and number while matching options
  with normalized aliases. **Spawn Vehicle** refuses to attempt unless the
  resolved game mode's `Role` is exactly `ROLE_Authority` (3) (unknown role
  fails closed), logging `host/offline only ... to avoid client desync`; it
  also refuses and logs when the mode's `bAllowVehicles` is false. Primary
  call: `PavlovGameMode.SpawnVehicleForPawn(localPawn, vehicleFName)` on the
  game thread, checking its boolean return; all parameters (`Pawn`, `Vehicle`,
  `ReturnValue`) are resolved by name and the call is skipped if unresolved.
  Fallback (if the primary is missing or returns false):
  `PavlovGameMode.SpawnVehicle(SpawnTransform, vehicleFName)` with a world
  transform built 2.5 m in front of the local pawn, 30 cm up; its
  `SpawnTransform`, `VehicleID` and `ReturnValue` offsets are also resolved by
  name and skipped if unresolved.
  There is no `Pavlov_GameLogic.SpawnVehicle` call. It logs clearly when
  `AuthorityGameMode`/`VehicleInfoMap` is missing, no matching vehicle is
  available (for example outside a vehicle-capable round), the local
  transform cannot be read for the fallback, or neither call confirms the
  spawn.

- **Dropdown rows (9).** Option rows that used to cycle on trigger click now
  open a popup list anchored to the row: 7 options visible at a time, mouse
  wheel / right thumbstick scrolling, draggable scrollbar, `<` / `>` pager
  with an `n-m / total` counter, selected-option dot and click-to-choose.
  Outside clicks close the popup without reaching the rows underneath; the
  footer keeps describing the owning mod and its full description while open.

- **Sliders reworked (43 rows).** Every slider now has `-` / `+` step
  buttons, a clickable and draggable track with knob and fill, a `DEF` reset
  button, a live value plus `def <default>` hint, and `min`/`max` labels
  under the track. Double-clicking the track resets to the default; dragging
  jumps the value (with smooth knob/fill animation when not dragging); the
  mouse wheel or right thumbstick over the slider cluster fine-steps by one
  step. The default position is marked with a tick on the track.

## What's new in v0.2.9

Feature, reliability and live-checked overlay update. The curated registry is
now **9 categories / 125 mods** (was 13 / 142): Main, Player (14), Movement
(18), Combat (20), Weapons (34), Visuals (13), Enemies (4), Engine (3) and
Settings (19). New in this build: weapon and vehicle spawners, a name
spoofer/hider, ground-start joystick Fly Mode, an Infinite Ammo rewrite for
the live `VRGunState` layout, ESP cleanup, combat/aimbot lag hardening and the
menu button moved to left Y.

- **Registry consolidated (9 categories / 125 mods).** Overlapping toggles
  were merged into single controls: ammo toggles -> Weapons > Infinite Ammo;
  old Rapid Fire -> Fire Rate; old No Recoil / Low Recoil -> Recoil
  Multiplier; old No Spread / Laser Accuracy -> Spread Multiplier; gravity ->
  Gravity slider (0-5x); friction -> Friction slider; Slow Walk / Speed Demon
  -> Move Speed; old Silent Aim / OP 360 Aim -> Aimbot (FOV 1-360 degrees;
  180 or higher is full 360-degree targeting). The old Interaction/Fun/OP
  rows were folded into Player, Combat, Weapons, Visuals and Enemies. Main
  keeps 8 quick cards (Aimbot, Rage Mode, Player ESP, ESP Boxes, God Mode, One
  Shot Kill, Infinite Ammo, Fly Mode) wired to the new IDs; menu style cycles
  0-6 with font and missing-state guards.
- **Weapon Spawner + Spawn Weapon (Weapons).** The cycle chooses from 27
  weapons by case-insensitively matching names in the live
  `PavlovGameState.SpawnableEquipment` array. Spawn Weapon queues the request
  and calls the game's own `PavlovPawn.Give` (with `PavlovPawn.ServerGive`,
  then `PavlovPlayerController.Buy` / `ServerBuy` fallbacks) to give the
  weapon to your local pawn. Success is confirmed by counting local `VRGun`
  objects before/after each attempt, and concise status lines are logged.
- **Vehicle Spawner + Spawn Vehicle (Weapons).** Maps 10 vehicles (Panzer IV,
  Sherman, T-34, Tiger, ATV, Truck, Kubelwagen, Willys Jeep, Willys (Soviet),
  Motorcycle) to raw FNames copied from the live
  `PavlovGameState.VehicleInfoMap`. Spawn Vehicle tries
  `PavlovGameMode.SpawnVehicleForPawn` first, then
  `PavlovGameMode.SpawnVehicle` with a transform in front of the local pawn,
  then `Pavlov_GameLogic.SpawnVehicle` on the `Default__Pavlov_GameLogic` CDO.
  Missing vehicle lists, `bAllowVehicles=0` and not-in-a-round conditions are
  logged clearly.
- **Game-thread spawn pump.** Overlay-thread actions cannot safely call
  Unreal UFunctions, so action rows only queue work. `frida/pavlov_spawn.js`
  resolves the new `pv_game_pump` export and attaches a signature-checked
  Frida hook to the `ProcessEvent` wrapper in `libUnreal.so` at `+0x645d044`
  (16-byte live prologue `fd 7b bd a9 f6 57 01 a9 fd 03 00 91 f4 4f 02 a9`).
  On each wrapper call the hook invokes `pv_game_pump()`, which drains queued
  spawn requests on the game thread using an atomic fast path, try-lock and
  re-entrancy guard. After the loader verifies the 16-byte prologue and
  attaches the hook it calls `pv_pump_hook_ready(1)`; because Frida rewrites
  the wrapper entry bytes in place, the SDK accepts the known wrapper RVA as
  `ProcessEvent` only while that verified hook is active (it still requires
  the original prologue when the hook is not installed). If the hook is
  unavailable, `tick()` drains after a short grace period; stale requests
  expire and the queue is cleared on reset. `rpc.exports.state()` reports
  `pumpHooked`. UFunction validation also accepts the `0xFFFF` ReturnValueOffset
  sentinel used by void functions such as `SetMovementMode`, `Give`, `Buy` and
  `ServerGive` (the first live Fly test exposed that these were being rejected).
- **Fly Mode starts on the ground and uses the thumbsticks.** Enabling Fly
  Mode calls `CharacterMovementComponent.SetMovementMode(MOVE_Flying, 0)`
  with the live parameter names `NewMovementMode`/`NewCustomMode` through
  `ProcessEvent` (raw MovementMode byte as fallback, throttled retry if the
  game changes mode), so it no longer needs a jump or falling off an object.
  Left thumbstick moves horizontally relative to HMD look; right
  thumbstick Y ascends/descends; releasing the sticks hovers; flight input
  pauses while the menu is open and both triggers stay free for shooting.
  Disabling restores the captured movement mode, custom mode, velocity,
  `MaxFlySpeed`, `BrakingDecelerationFlying` and acceleration baselines.
- **Infinite Ammo rewritten for the live VRGunState layout.**
  `VRGunState.Bullets` is the UInt16 loaded-round count (the previous code
  treated it as a chamber bitmask) and `Chambers` is a TArray of per-chamber
  bytes. Refill now tops `Bullets` up to magazine capacity without shrinking
  larger values, marks chamber bytes loaded (`1`), clamps
  `ActiveChamber`/`ChamberNum`/`Chambers.Num`, sets
  `bBulletInChamber=1`/`bHammerReady=1`, clears
  `bBoltLocked`/`bChargingLocked` and zeroes transient burst/slide/bolt
  timers. Magazine lookup falls back to controller-held `VRMagazine` objects
  whose `Gun` links back, remembers last capacity, and held-gun detection is
  sticky through transient pickup/reload pointer flicker using the persistent
  class cache. This addresses Infinite Ammo sometimes not applying when the
  magazine link or chamber state was mid-reload.
- **Name Spoofer / Hider (Player).** Cycle: Off / Hide Name (three U+200B
  zero-width spaces) / Spoof: Guest / Spoof: Player / Spoof: Bot. It rewrites
  the local `PavlovPlayerState.PlayerNamePrivate` FString in place using the
  build's 2-byte UTF-16 TCHAR layout when the existing capacity fits, and
  restores the captured original name on Off, player-state change, respawn or
  reset.
- **ESP cleanup.** Removed the automatic dot-marker fallback and the fake
  5-point spine fallback. ESP draws only real tracked data: boxes when
  head/feet projection succeeds, and the avatar reference skeleton only when
  a pose was actually sampled (`havePose`). Skeleton sampling runs after a
  coarse component/root distance cull; existing style toggles are preserved.
- **Combat/aimbot lag and crash hardening.** Bullet GObjects scanning is
  gated to active bullet settings, or to trigger pulls / observed fire calls
  when only Aimbot is active; tail windows are smaller, rolling sweeps are
  bounded, the round cache is capped at 512 and each round's local-ownership
  check is memoized once per tick. Target scans run every 4 ticks once
  populated with smaller tail/budget and a 64-target cap; local TeamId offsets
  are cached per pawn/player-state pair; class/offset caches are capped at
  4096 entries; UFunction/reflection caches are cleared on rediscovery and
  reset. These target frame spikes and the previously reported friend crash,
  whose exact root cause could not be confirmed without a log.
- **Menu button moved from right A to left Y.** The menu now opens/closes on
  the **Y button of the left controller** (`/user/hand/left/input/y/click`,
  with the game's mirrored Y action as fallback). The press is consumed from
  the game until release; diagnostics report `yOwned`, `gameY` and `ownY`.
- **Live validation (final 1,104,320-byte build, boot/ghost-menu state).**
  Build: 1,104,320 bytes, MD5 `e54bcce15e3db7031e9e4ce49e333085`, SHA-256
  `5760601b777705031c46da78a4db9108ffccbc5c971679e4164612662b796de7`.
  Spawned through `frida/pavlov_test.py`: `lib written 1104320 bytes ok=true`,
  `dlopen ok`, `sym ... pumpReady=...` resolved, `fire hook attached in
  libUnreal.so @ +0x4667e68`, `game pump hook attached in libUnreal.so @
  +0x645d044`, and `/state` reported `fireHooked=true`, `pumpHooked=true`,
  `bound=true`, `xrHooked=true`, `vkHooked=true`. UE discovery reported
  `81235 objs, 35 name blocks | mapped=23/23`; the local summary transitioned
  from `PC=PlayerController Pawn=Boot_Pawn_C Move=()` to
  `PC=PavlovPlayerController Pawn=BP_PavlovGhost_C
  Move=CharMoveComp(PavlovMovementComponent) health=no armor=no ps=yes` - the
  headset was idling at the boot/ghost menu, not in a round. `/show?on=1`
  opened the menu (`visible=1`, `rendered`/`layers` advancing, `error=` empty)
  and synthetic `/click` input worked across the 9-category sidebar, Weapons
  pages, cycle rows and action rows:
  - **Fly Mode:** toggled on and logged `fly: start comp=0x... mode=5 custom=0
    hasMode=1 hasCustom=1 setMode=1` - the game-thread ProcessEvent call to
    `SetMovementMode` succeeded on the live `PavlovMovementComponent`; toggled
    off cleanly (`active 0`, no errors).
  - **Aimbot quick card:** toggled on/off (`active 0->1->0`, status
    `fire=0/0/0 fh=1` while active).
  - **Player ESP:** enabled/disabled cleanly (`ESP Vulkan per-eye HUD ready (2
    swapchains, format 43)`, `esp=1 espN=0 espEyes=2`, then `esp=0 espN=0
    espEyes=0` with no other players in the menu).
  - **Weapon Spawner + Spawn Weapon:** cycled to option 1, logged `action
    weapons/weapons_gungive`, `queued spawn kind=1 option=1` and ~10 ms later
    on the game-thread pump `gungive: SpawnableEquipment unavailable (num=0)`.
  - **Vehicle Spawner + Spawn Vehicle:** cycled to option 1, logged `queued
    spawn kind=2 option=1` and ~9 ms later `vehicle: VehicleInfoMap
    unavailable (not in a vehicle-capable round)`.
  - **Name Spoofer / Hider:** cycled through all five options
    (`cycle=1..4,0`), no errors.
  Live testing also caught an initial wrong 12-byte pump signature (corrected
  to the live 16-byte prologue above and re-verified), the rejected `0xFFFF`
  void-function return offset, the Frida-patched `ProcessEvent` prologue
  (`pv_pump_hook_ready` fix above) and the leftover "A" footer hint (now "Y").
  **Not live-verified:** actual weapon/vehicle spawn completion (the menu has
  empty `SpawnableEquipment`/`VehicleInfoMap` lists), actual in-round stick
  flight/restore, Infinite Ammo on a held gun, Name Spoofer rewriting an
  active player name, ESP boxes/skeleton/names on other players, in-match
  aimbot fire override, and a physical left-Y press. Those need a
  private/offline round and were validated statically/offline only; the
  boot/ghost menu has no held gun, no other active players and no round
  GameState lists.

## What's new in v0.2.8

Injector path fix for testing on other headsets and profiles. No mod, menu or
native library changes: the stripped arm64-v8a library is byte-identical to
v0.2.7 (1,006,880 bytes, MD5 `6eb6b4854f243dbb14012cf71cd86642`, SHA-256
`526ba58200315de1de1b3e830f0735c2ffe44ad89d261c10d2a7a590f1330af1`), and the
registry is unchanged at **13 categories / 142 mods**.

- **Reported failure:** on a tester's headset the injector stopped at
  `open /data/user/10/com.vankrupt.pavlov/files/libIIPavlovMenu.so failed fd=-1 errno=2`,
  `lib written 1006880 bytes ok=false`, `lib-ready ok=False`, and exited with
  code 2.
- **Root causes (injector only):**
  1. `frida/pavlov_test.py` resolved the app data dir with
     `adb shell readlink -f /data/data/com.vankrupt.pavlov/files`. The `adb
     shell` user cannot traverse app-private data directories (mode 0700), so
     the command returns nothing and the harness always fell back to the
     hardcoded `/data/user/10/com.vankrupt.pavlov/files`. On a headset where
     Pavlov runs under the main user (`/data/user/0`) or another profile that
     path does not exist, so `open(..., O_CREAT)` returns `ENOENT` (`errno=2`).
  2. `ensureDir()` in `frida/pavlov_spawn.js` was defined but never called.
     Even on a user-10 headset, a fresh install or cleared app data has no
     `files/` subdirectory until the game creates it, so the spawn-time write
     would fail with `ENOENT` there too.
- **Fix:**
  - `pavlov_spawn.js` now resolves the real per-user data path inside
    Pavlov's own process from `/proc/self/status` (`Uid` ->
    `/data/user/<user>/<pkg>/files/...`), so user 0, user 10 and other
    profiles all work. Candidates are tried in order: the UID-derived
    `/data/user/<user>/...` path, `/data/data/<pkg>/files/...`, then the path
    supplied by the harness. Before writing, it calls `ensureDir()` so a
    missing `files/` directory is created by the app process itself. The
    library is dlopen'd only after a successful write; the selected path is
    logged as `lib path ...` and returned as `rpc.exports.state().libPath`.
  - `pavlov_test.py` now logs its path as a fallback
    (`app lib fallback: ...`) because the real per-user path is resolved
    in-process from the app UID.
- **Validation:** `node --check frida/pavlov_spawn.js` and `py_compile` pass;
  the static v0.2.8 audit verifies UID-based path resolution, `ensureDir()`
  before the write, candidate ordering, log lines and README notes. Live
  startup on the user-10 test headset was re-verified with the new loader:
  `lib path /data/user/10/com.vankrupt.pavlov/files/libIIPavlovMenu.so`, no
  mkdir error, `lib written 1006880 bytes ok=true`, `dlopen ok`,
  `fire hook attached in libUnreal.so @ +0x4667e68`, `libReady=true`,
  `bound=true`, `fireHooked=true`, UE `mapped=23/23`, `tracked=121`. Creating
  and removing a directory from Pavlov's UID through the Frida session also
  succeeded. The user-0 / missing-`files/` scenario reported by the tester
  could not be reproduced on this user-10 headset, so it was validated from
  the UID-derived path logic and the in-process `mkdir` check rather than a
  live user-0 run.

## What's new in v0.2.7

Aimbot / Silent Aim fix at the authoritative bullet-spawn call plus a full
visual rework of the ESP overlay. The mod registry is unchanged at **13
categories / 142 mods**.

- **Aimbot / Silent Aim now override the shot at fire time.** The previous
  implementation rewrote `VRBullet.ProjectileMovement.Velocity` from the
  render-thread SDK tick, which raced the authoritative round spawned
  synchronously on the game thread in offline / locally hosted matches, so the
  first authoritative shot left the barrel un-aimed. `frida/pavlov_spawn.js`
  now waits for `libUnreal.so` and attaches Frida `Interceptor` to
  `libUnreal.so+0x4667e68` (`PavlovPlayerController` spawn UFunction, called
  from the BP gun `Fired` path only when the gun has authority). Before
  attaching it validates the first 16 function bytes
  (`ee 0f 16 fc ed 33 01 6d eb 2b 02 6d e9 23 03 6d`) and logs/skips on a
  mismatch. On every call the hook invokes the new native export
  `pv_fire_params(pc, params)`.
- **`fire_aim_override` (native):** counts the call, checks that Aimbot,
  Silent Aim or OP 360 Aim is enabled, validates that the params Pawn matches
  the local pawn, then picks a target with the existing aim selector (Aimbot
  FOV cone, Aimbot Range, Aim Bone, Aim Lead, Target Priority, Skip Dead; OP
  360 Aim ignores the cone). It reads the local `Avatar` (falling back to the
  pawn root component) world transform with scale, converts the target world
  position into the avatar-local aim vector (inverse quaternion rotation and
  scale divide), and writes the three doubles back to `params+0x08..0x20`
  before the game transforms them into the world-space `HitLocation` and
  spawns the authoritative round. First 4 and every 25th application are
  logged to the `IIPavlovMenu` logcat tag (`fire aim applied #n: target=...
  local=... pc=...`). Works when the local machine has authority (offline or
  locally hosted private lobbies); remote dedicated-server clients cannot
  redirect server-side shots this way. The per-tick `VRBullet` velocity
  redirect is kept as a fallback (for example for non-authority paths).
- **Fire-hook diagnostics:** `rpc.exports.state()` now includes
  `fireHooked`; `pv_fire_hook_ready(1)` is called once the hook is attached.
  While a combat mod is active, the SDK status line also reports
  `fire=<applied>/<local>/<calls> fh=<0|1> sh=<local shooter class, or first
  shooter class seen>` alongside `bul=`/`aim=`, so the hook state and every
  authoritative fire call can be checked live.
- **ESP rework (`xr_overlay.cpp`, `draw_esp_eye`):**
  - Boxes are now thinner: a 1.2px colored outline (alpha 235) over a 2.3px
    dark halo inset by 0.9px, plus bright corner brackets
    (`clamp(bw*0.24, 6, 14)px` long, 1.9px thick). Box width is
    `max(h*0.50, 10)px`.
  - Skeleton uses a 2.2px dark underlay, 1.1px colored bones and 1.35px joint
    dots.
  - Health bar is a slim 3px bar 6px left of the box with a dark shell and
    rounded 1.5px backing, filled green above 50%, amber above 25%, red below.
  - Tracers are a faint 1.0px line (alpha 78) to the upper chest
    (`top + h*0.18`).
  - The no-box fallback marker is a 2.6px colored dot over a 4px dark dot.
  - Names are 17px in the target color, distances 14px soft white, both with
    1px shadows and clamped horizontally inside the view.
  - Colors: enemy `(255, 86, 92)`, team `(92, 232, 152)` (when Team Colors is
    on), dead `(158, 164, 180)`. All existing ESP style toggles (Boxes,
    Skeleton, Health, Names, Distance, Tracers, Team Colors, max distance,
    Enemies Only, Hide Dead) are preserved.
- **Validation:** clean arm64-v8a build succeeds with only the two pre-existing
  unused-symbol warnings; `llvm-nm -D` confirms all previous `pv_*` exports
  plus `pv_fire_params` and `pv_fire_hook_ready`; `python tools/check_mods.py`
  reports 13 categories / 142 mods with no duplicate or bad IDs;
  `node --check frida/pavlov_spawn.js` passes; the offline static audit
  (`check_v027_static.py`) verifies the hook offset/signature, native exports,
  JS hook and fire-override logic, ESP constants and this README. **Live
  startup was verified on device:** the new library loaded through
  `frida/pavlov_spawn.js`, the log reported
  `fire hook attached in libUnreal.so @ +0x4667e68` with no signature
  mismatch, `/state` reported `fireHooked: true`, and the menu rendered when
  opened through the harness (`visible=1`, layers advancing) without errors.
  Toggling the Main-tab Aimbot quick card on and off through the harness
  `/click` endpoint changed the live SDK status to
  `active=1 | bul=0/0 aim=0 fire=0/0/0 fh=1` and back to `active=0`, confirming
  the new `fire=`/`fh=` diagnostics and hook-ready flag on device. **In-match
  firing and the reworked ESP visuals were not live-verified** because the
  harness cannot enter a match or pull the trigger; confirm the `fire=`
  counters incrementing and the ESP look in a private/offline match.

## What's new in v0.2.6

Offline-only feature update (no live headset testing was performed for this
version). The curated registry is now **13 categories / 142 mods** (was 13 /
123), with 19 new mods wired to validated reflected UE fields and captured
baselines. The 13-category sidebar geometry is unchanged.

- **New Player mods (3):**
  - **No Motion Vignette** toggle: zeroes `MovementVignetteComponent`
    `IntensityMultiplier`, `Intensity` and `TargetIntensity` on the local pawn
    (resolved from `PavlovPawnBase.MovementVignette`, with an outer/class-name
    fallback scan), restoring all three captured baselines when disabled.
  - **Spawn Protection** slider (0-60 s, default 5 s): overrides
    `PavlovPawn.SpawnProtectionDuration`; 0 disables spawn protection, 60
    holds a long window, and the 5 s default leaves the game value untouched
    and restores the captured baseline.
  - **Silent Footsteps** toggle: raises `PavlovPawn.FootStepInterval` and
    `MinFootStepInterval` to at least 30 s so local footsteps stop triggering
    sounds and haptics; restores both captured baselines when disabled.
- **New Movement mods (2):**
  - **Crouch Height** slider (0.5-2x): scales
    `CharacterMovementComponent.CrouchedHalfHeight`; 1x restores the baseline.
  - **Air Control Boost** slider (1-5x): scales
    `AirControlBoostMultiplier`; 1x restores the baseline.
- **New Combat mods (2):**
  - **Slowing Rounds** toggle: sets `VRBullet.bShouldSlow=true` on every local
    projectile you fire, capturing and restoring each round's bool baseline.
  - **Impact Effect Scale** slider (0.25-5x): scales `VRBullet.EffectScale` on
    each local projectile you fire, capturing and restoring each round's
    baseline.
- **New Weapons mods (8):**
  - **Recoil Per Bullet** slider (0-5x): multiplies `VRGun.RecoilPerBullet`
    (0 removes per-bullet recoil); 1x restores the baseline.
  - **Recoil Normalization** slider (0.25-5x): multiplies
    `RecoilNormalizationRate`; 1x restores the baseline.
  - **Pivot Recoil Recovery** slider (0.25-4x): divides
    `CounterPivotRecoilDuration` so pivoted recoil returns faster; 1x restores
    the baseline.
  - **Recoil Pullback** slider (0-1x): scales `CounterRecoilPullback` (0
    removes pullback); 1x restores the baseline.
  - **Limited Spray Spread** slider (0-5x): multiplies
    `LimitedBulletSpraySpreadMul`; 1x restores the baseline.
  - **Cocking Bypass** cycle (Default / Skip First / No Cocking): drives
    `VRGun.bSkipFirstCock` / `bDisableCocking`; Default restores both captured
    baselines.
  - **Magazine Chambers Round** toggle: sets `bReloadChamberByMagazine` and
    `bChamberOnMagazine`; restores both captured baselines when disabled.
  - **Mag Grab Rate** slider (0.25-5x): multiplies `MagGrabRateMax`; 1x
    restores the baseline.
- **New Interaction mods (3):**
  - **Mag Slap Sensitivity** slider (1-10x): divides
    `VRMagazine.SlapVelocityThreshold` and `SlapForwardThreshold` so lighter
    mag slaps register; 1x restores both baselines.
  - **Full Mag Merge** toggle: sets `bForceFullMerge` and `bMergeAmmoCount`;
    restores both captured baselines when disabled.
  - **Pocket Heavy Weapons** toggle: forces `VRItem.bCanBePocketed=true` on
    the held gun and magazine; restores both captured baselines when disabled.
- **New OP mod (1; private/offline lobbies only):**
  - **Giant / Tiny Enemies** slider (0.25-3x): scales tracked other players'
    `RootComponent.RelativeScale3D` (three doubles). Each target's captured
    scale is restored at 1x, when the target leaves scope, or when the mod is
    disabled. Client-side only; most reliable in offline or locally hosted
    private lobbies.
- **Diagnostics:** the Engine report adds a v0.2.6 binding line (`vignette`,
  `spawnprot`, `steps`, `crouchH`, `airBoost`, `gun`).
- **Validation (static only):** clean arm64-v8a build succeeds with only the
  two pre-existing unused-symbol warnings; required `pv_*` exports verified
  with `llvm-nm`; `python tools/check_mods.py` reports 13 categories / 142
  mods / no duplicate or bad IDs / no short descriptions;
  `node --check frida/pavlov_spawn.js` passes; the offline synthetic UE
  scanner/reflection simulation (`ue_sim.py`) passes; a static audit confirms
  all 19 new mods are wired into the registry and SDK, 29 reflected properties
  exist in the offline class dump, and the new gun/mag/bullet/player/enemy
  baselines are captured, applied and restored. **v0.2.3 through v0.2.6 were
  not tested on a live device**; all v0.2.6 features are offline/static
  validated only.

## What's new in v0.2.5

Offline-only feature update (no live headset testing was performed for this
version). The curated registry is now **13 categories / 123 mods** (was 12 /
104), all wired to validated reflected UE fields with captured baseline
restore. A new private-lobby **OP** category joins the 12 existing categories,
and the sidebar uses a tighter row height/stride (40/42 px) when more than 12
categories are present so the last row still clears the status card.

- **New OP tab (7 mods; private/offline lobbies only):**
  - **Rage Mode** toggle: one-click combo that pins local health, clears
    `bDead` and `DamageMultiplier`, holds Armour and HelmetArmour at 100 or
    above, refills the held gun (`VRMagazine.Bullets`, `VRGunState.Bullets`
    chamber bitmask, chamber/hammer/bolt flags), forces Rapid Fire with zero
    `FireDelay`/`RecoilMul`/spread, and makes fired rounds lethal
    (`Damage >= 1000`, `VehicleDamage >= 1000`, `Penetration >= 100`). Every
    captured baseline is restored when disabled.
  - **360 Aim** toggle: redirects fired rounds toward the nearest enemy
    anywhere around the player, ignoring the Aimbot FOV cone while still
    respecting Aimbot Range, Aim Bone, Aim Lead, Target Priority and Skip Dead.
  - **Speed Demon** slider (1-25x): multiplies `MaxWalkSpeed` on top of the
    Move Speed slider; 1x restores the captured baseline.
  - **Giant / Tiny Mode** slider (0.25-3x): scales the local pawn's
    `RootComponent.RelativeScale3D` (three doubles); 1x restores the captured
    scale.
  - **One HP Enemies** toggle: pins each tracked other player's
    `VHealthComponent.Health` to 1 while skipping dead targets, and restores
    each target's captured Health when disabled or when the target leaves
    scope.
  - **Freeze Enemies** toggle: zeroes `MaxWalkSpeed` and
    `MaxWalkSpeedCrouched` on tracked other players' movement components and
    restores both baselines when disabled or when a target leaves scope.
  - **Enemy Gravity** slider (0-5x): scales tracked other players'
    `GravityScale` (0 floats them, 5 slams them down) and restores each
    target's captured baseline at 1x or when it leaves scope.
  - These are client-side only; target-side effects are most reliable in
    offline or locally hosted private lobbies.
- **New Player mods (4):**
  - **No Camera Clip** toggle: sets
    `PavlovPawn.bCameraClipProtectionEnabled` and `VRPawn.bCameraClip` to
    false while active, restoring both captured bool baselines.
  - **Play Space Limit** slider (1-10x): scales the local pawn's
    `PlaySpaceLimits` vector (three doubles); 1x restores the captured
    baseline.
  - **Out-of-Bounds Bypass** toggle: clears `VRPawn.bOOBEnabled` and
    `PavlovPawn.bUnderPlaySpaceExploit`, and holds
    `PlaySpaceExploitKillDelay` at one hour (3600 s), restoring all three
    captured baselines when disabled.
  - **Virtual Stock** toggle: enables `PavlovPlayerState.bVirtualStock` on the
    local player state and restores the captured baseline when disabled.
- **New Weapons and Interaction mods (7):**
  - Weapons > **Burst Count** cycle (Default / 3 / 5 / 8 / 12 / 20):
    overrides `VRGun.BurstCount` and caps `BurstDelay` at 0.04 s; Default
    restores both captured baselines.
  - Weapons > **Even Spread** toggle: forces `VRGun.bUseEvenSpread=true` with
    captured baseline restore.
  - Weapons > **Recoil Recovery** slider (0.25-4x): divides
    `VRGun.CounterRecoilDuration` by the factor so recoil recovers faster (or
    slower below 1x); 1x restores the captured duration.
  - Weapons > **Invert Roll Recoil** toggle: flips `VRGun.bInvertRollRecoil`
    relative to its captured baseline and restores the baseline when disabled.
  - Weapons > **Quick Reload Chamber** toggle: enables
    `VRGun.bTakeBulletOnQuickReload` and restores the captured baseline.
  - Weapons > **Muzzle Flash Duration** slider (0.25-5x): scales
    `VRGun.MuzzleFlashDuration`; 1x restores the captured baseline.
  - Interaction > **Mag Slap** toggle: sets `VRMagazine.bAllowMagSlap=true`
    and caps `SlapReinsertTime` at 0.03 s, restoring both captured baselines
    when disabled.
- **New Combat mod (1):** Combat > **Penetration Power** slider (0-10x)
  multiplies `VRBullet.Penetration` on every local round, captured once per
  round and restored when returned to 1x; combines with Full Penetration,
  which keeps a minimum of 100.
- **Diagnostics:** the Engine report adds a v0.2.5 binding line (`clip`, `oob`,
  `killdelay`, `vstock`, `playSpace`, `scale`, `enemies`), and the status line
  reports tracked OP enemy targets (`eng=N`) alongside the combat counters.
- **Validation (static only):** clean arm64-v8a build succeeds with only the
  two pre-existing unused-symbol warnings; required `pv_*` exports verified
  with `llvm-nm`; `python tools/check_mods.py` reports 13 categories / 123
  mods / no duplicate or bad IDs / no short descriptions;
  `node --check frida/pavlov_spawn.js` passes; the offline synthetic UE
  scanner/reflection simulation (`ue_sim.py`) still passes; a static audit
  confirms all 19 new mods are wired into the registry and SDK, all 23
  reflected properties exist in the offline class dump, and the new gun/player/
  enemy baselines are captured, applied and restored. **v0.2.3, v0.2.4 and
  v0.2.5 were not tested on a live device**; all v0.2.5 features are
  offline/static validated only.

## What's new in v0.2.4

Offline-only reliability and feature update (no live headset testing was
performed for this version). The curated registry is now **12 categories /
104 mods**, all wired to validated reflected UE fields or existing SDK paths
with captured baseline restore.

- **Infinite Ammo fixed and hardened.** Held-gun detection now reads
  `VRItemController.Pickup` before the generic `VRController.Grabbed` slot,
  accepts a direct `VRGun`, a `VRMagazine` whose `Gun` points back to the
  firearm, or any other item with a reflected `Gun` pointer, and validates the
  class through the reflected `VRGun` inheritance chain (`is_a`) instead of a
  class-name substring. A locally-owned last-valid-gun cache bridges pickup
  transitions, and the throttled GObjects fallback uses the same class-chain
  and ownership checks. Ammo refill itself now:
  - tops up `VRMagazine.Bullets` to `MaxBullets`;
  - writes `VRGunState.Bullets` as a per-chamber bitmask
    `(1 << ChamberNum) - 1` (capped at 16 chambers / `0xFFFF`) instead of
    writing the chamber count, and resets out-of-range `ActiveChamber`;
  - forces `bBulletInChamber=1`, `bHammerReady=1`, `bBoltLocked=0` and
    `bChargingLocked=0` on the held `VRGun`;
  - clears transient `BurstDelayTimer`, `SlideTimer` and `BoltReleaseTimer`
    values that can leave a refilled gun stuck mid-cycle.

  This fixes both **Combat > Infinite Ammo** and **Weapons > Infinite Ammo**
  (and the shared refill path used by reserve/auto-reload mods). Field effects
  are offline-validated only because live testing was skipped.
- **Fly Mode redesigned around proper `MOVE_Flying`.** Instead of only zeroing
  gravity and driving vertical speed from the triggers, Fly Mode now switches
  `CharacterMovementComponent.MovementMode` to `MOVE_Flying` (5), sets
  `CustomMovementMode=0` and `bCheatFlying=true`, raises `MaxFlySpeed` from the
  Fly Speed slider (1-30 m/s), and zeroes `BrakingDecelerationFlying` while
  active. Each frame it writes the double-precision `Velocity` vector:
  - **left thumbstick** = horizontal movement relative to HMD look direction
    (0.15 deadzone, diagonal-normalised);
  - **right thumbstick Y** = ascend / descend.
  Flight input is owned by the OpenXR overlay (`pvsdk::set_controller_input`
  from `wrappedEndFrame`) so **both triggers remain free for shooting**, and
  flight velocity is zeroed while the menu is open so the player hovers
  instead of drifting. Toggling Fly Mode off, changing pawn, resetting/purging
  mods or losing the movement component restores the captured `MovementMode`,
  `CustomMovementMode`, `bCheatFlying`, `Velocity`, `MaxFlySpeed` and
  `BrakingDecelerationFlying` (and returns `MaxAcceleration` to the
  Acceleration slider's effective value or its baseline). If either
  `MovementMode` or `Velocity` cannot be resolved, Fly Mode stays safely
  inactive and logs the reason rather than freezing the pawn.
- **4 new functional mods (100 -> 104):**
  - **Movement > Sprint Acceleration** slider: scales
    `PavlovMovementComponent.SprintAccelerationMultiplier` (captured baseline
    restore at 1x).
  - **Movement > ADS Move Speed** slider: scales `ADSSpeedMultiplier`
    (baseline 0.4; 2.5x removes the usual ADS slowdown and 1x restores it).
  - **Movement > No Fall Damage** toggle: pins
    `PavlovMovementComponent.bApplyFallDamage=false`, clears `FallDamage` and
    sets the local `PavlovGameState.bNoFallDamage` flag while active, then
    restores the captured bool baselines.
  - **Combat > Vehicle Damage** slider: multiplies `VRBullet.VehicleDamage` on
    each local round (captured once per round, restored when returned to 1x).
- **Diagnostics:** mapped movement bindings now report up to **21/21**
  (`SprintAccelerationMultiplier`, `ADSSpeedMultiplier`, `MaxFlySpeed`,
  `BrakingDecelerationFlying`, `bApplyFallDamage` and local
  `PavlovGameState.bNoFallDamage` included alongside the existing movement
  fields; `bCheatFlying` is also captured for Fly Mode restore). The Fly
  start/unavailable reason is logged to the `IIPavlovMenu` logcat tag.
- **Validation (static only):** clean arm64-v8a build succeeds with only the
  two pre-existing unused-symbol warnings; required `pv_*` exports verified
  with `llvm-nm`; `python tools/check_mods.py` reports 12 categories / 104
  mods / no duplicate or bad IDs / no short descriptions;
  `node --check frida/pavlov_spawn.js` passes; the offline synthetic UE
  scanner/reflection simulation (`ue_sim.py`) still passes. Existing live
  validation remains limited to the previously tested v0.2.0-v0.2.2 paths
  listed below; **v0.2.3 and v0.2.4 were not tested on a live device**, and
  Infinite Ammo and the new `MOVE_Flying` Fly Mode path are offline-validated
  only.

## What's new in v0.2.3

Offline/compile-validated functional expansion (no live headset testing in this
round): 19 new mods bring the curated registry to **12 categories / 100 mods**,
all wired to validated reflected UE fields or existing SDK paths with captured
baseline restore.

- **Combat controls:** Aim Strength slider (blends projectile direction toward
  the target; 1.0 = full redirect), Target Priority cycle (Angle / Nearest /
  Lowest HP), independent Aimbot Range slider (5-300 m), Bullet Speed
  (0.25-5x), Bullet Range / `MaxLifeSpan` (0.5-5x), No Bullet Drop
  (`ProjectileGravityScale` zeroed on live local rounds and restored when off)
  and Impact Force (0-10x). Per-round baselines are captured once and restored
  when a slider returns to 1x or its toggle is disabled.
- **Weapons controls (baseline-restored):** Visual Recoil slider
  (`RecoilAngleMul`, `RecoilAngleLateralMul`, `RecoilTraslationMul`,
  `PivotRecoilMul`, `PivotRecoilLateralMul`, `RecoilCurveScale`), Reload Speed
  slider (scales `ReloadCooldown`, `ManualReloadCooldown`, `InsertTime`,
  `MagSlideTime`, `NoInsertDelay` and cooperates with Fast Reload), Fast Bolt
  (`BoltReleaseCooldown`, `SlideReleaseTime`, clears `BoltReleaseTimer` and
  `SlideTimer`), Muzzle Flash Size (`MuzzleFlashScale`) and Magazine Eject
  Force (`MagEjectMultiplier`).
- **Interaction:** Easy Mag Slide toggle (`VRMagazine.bEasyMagSlide`, restored).
- **Player:** Ignore Slow Effects toggle (`SlowMultiplier`, `MaxSlowDuration`,
  `HitSlowDuration` on the local PavlovPawn, restored).
- **Movement:** Steep Slopes toggle (`WalkableFloorAngle` at least 80 degrees
  plus matching `WalkableFloorZ` cosine) and Air Momentum toggle
  (`FallingLateralFriction` and `BrakingDecelerationFalling` zeroed); mapped
  movement bindings now 15/15.
- **Visuals:** Enemies Only ESP (filters markers using detected `TeamId`,
  respecting Free For All / Force Same Team) and Hide Dead Players. ESP max
  distance and Aimbot Range are now independent filters.
- **Engine:** Log Held Weapon Props action dumps the held gun, magazine and gun
  state reflected properties to logcat for offline diagnosis.
- **Validation (static only):** arm64-v8a build succeeds (only the two
  pre-existing unused-symbol warnings), required exports present, `python
  tools/check_mods.py` reports 12 categories / 100 mods / 100 unique IDs,
  `node --check frida/pavlov_spawn.js` passes. No live device testing was
  performed for this version.

## What's new in v0.2.2

- **Per-eye world-space ESP (markers now stick to players instead of a
  head-locked screen).** The overlay renders two transparent 1024x1024
  swapchains (left and right eye) in separate ImGui passes and submits two
  eye-specific composition quads (`XR_EYE_VISIBILITY_LEFT` /
  `XR_EYE_VISIBILITY_RIGHT`). Each frame locates both eyes with
  `xrLocateViews` at the frame's `displayTime` in the local space and projects
  targets through the live asymmetric lens `XrFovf` tangents. Unreal camera
  axes (+X forward, +Y right, +Z up) from the tracked `HeadCamera` rotation are
  mapped onto the OpenXR center-eye basis, then offset to each eye for IPD
  parallax. Quad pose and size are recomputed every frame to cover each eye's
  FOV (`d=1.6 m`, `w=d*(tanR-tanL)`, `h=d*(tanU-tanD)`, shifted by the
  asymmetric FOV center). If views cannot be located it falls back to the
  tracked head pose with a symmetric stereo FOV. `pv_debug` now reports
  `espEyes` alongside the ESP counters.
- **Real skeleton ESP and world-space targets.** The SDK samples each target's
  live avatar through `VRAvatarComponent` (`SkeletalMesh`,
  `CachedComponentSpaceTransforms`, `CachedWorldOrLocalSpaceBounds`) and the
  character's own `USkeletalMesh` reference skeleton (`FMeshBoneInfo` +
  `FTransform` ref pose) to extract 21 key bones (root, pelvis, spine_01-03,
  clavicles, upper/lower arms, hands, neck, head, thighs, calves, feet) with
  parent links. ESP boxes span the world-space head/feet positions with
  fallbacks in order: avatar skeleton -> bounds -> `HeadCamera` -> component ->
  root. `Visuals > ESP Skeleton` draws the live bone stick figure, with a
  minimal 5-point spine fallback when no avatar mesh is streamed yet.
- **Aimbot / Silent Aim / bullet mods now act on live rounds.** Bullet
  ownership accepts every local link (`VRBullet.Shooter` matched against the
  local pawn/PlayerController/PlayerState/controllers/held item/held gun, plus
  Outer chain and `Controller`/`Owner`/`Parent`/`Instigator`/`Pawn`
  properties), with fallbacks to the bullet's `Owner`/`Instigator` and then
  `GunClass` equal to the held gun while the round is within 2.5 m. While the
  trigger is held the VRBullet list is rescanned every tick so fast
  projectiles are caught on spawn. The velocity redirect uses the selected aim
  bone, per-target velocity smoothing plus measured bullet speed for Aim Lead,
  and skips dead targets when enabled. One Shot Kill, Damage Multiplier and
  Full Penetration capture each round's base `Damage` once and apply it to live
  local rounds. Diagnostics show `bul=owned/seen aim=redirected` while a
  combat mod is active.
- **New Combat controls:** Aim Bone cycle (Head / Neck / Chest / Pelvis), Aim
  Lead, Skip Dead Targets (enabled by default; live re-checked when aiming).
- **New Weapons controls (with baseline restore):** Rapid Fire, Fire Rate
  (1x / 2x / 4x / 8x / 16x / Max), Fast Reload, Hair Trigger, Recoil
  Multiplier (0-5x), Spread Multiplier (0-5x), Magazine Capacity
  (1x / 2x / 4x / 8x / 16x). These drive `VRGun.FireRate`, `FireDelay`,
  `FireRateTimer`, `FireThreashold`, `RecoilMul`, `BulletSpraySpread`,
  `EvenSpread`, `ReloadCooldown`, `ManualReloadCooldown` and
  `VRMagazine.MaxBullets`, `InsertTime`, `MagSlideTime`, `NoInsertDelay`.
- **New Movement control:** Acceleration slider (multiplies
  `MaxAcceleration`; mapped movement bindings now 11/11).
- **Curated mod registry: 12 categories / 81 mods** (was 69).
- **Clean ESP shutdown:** disabling Player ESP resets `espEyes` to 0 and stops
  swapchain rendering and composition layer submission.

## What's new in v0.2.0

- **Controllers stay functional in-game.** OpenXR
  `xrSuggestInteractionProfileBindings` replaces *all* prior suggestions for
  the same interaction profile, so the overlay now merges its own 15 bindings
  into the game's suggestion call (game 34 + overlay 15), with a fallback that
  restores the game's original bindings if the merged call fails. The Frida
  loader also binds on the game's first suggestion call. Verified working
  in-game with the overlay loaded.
- **UE 5.1 FName decoding fixed.** `FNameEntryId` stores the block index in the
  high 16 bits and `byte offset / 2` in the low 16 bits, and name blocks are
  128 KB (not 64 KB). This fixed object/class/local-player resolution; live
  status now reports `UE: ~81k objs, 35 name blocks | mapped=10/10 | tracked=49`.
- **Curated mod registry: 12 categories / 69 mods.** Jump-based rows were
  removed (Pavlov has no jump) along with unimplemented toggles, so every
  listed mod maps to an implemented SDK binding or a marked diagnostic/UI
  action.
- **ME (Pavlov) Main tab.** Category 0 is a dashboard with 8 quick cards
  (Aimbot, Silent Aim, Player ESP, ESP Boxes, God Mode, One Shot Kill,
  Infinite Ammo, Fly Mode), quick actions (Disable All Mods, Panic, Close,
  Run Engine Probe), session diagnostics and a controls legend.
- **New gameplay features:**
  - **Movement/World (live-validated):** Move Speed, Sprint Speed, Crouch
    Speed, Fly Mode (trigger rise/sink + hover, gravity suspended), Fly Speed,
    Slow Walk, Full Air Control, Zero Friction, Ice Skating, High Step Height,
    Instant Stop, Zero Gravity, Low Gravity, Personal Gravity cycle.
  - **Lobby (live-validated):** Infinite Cash (`PavlovPlayerState.Cash`),
    Instant Respawn (`RespawnCountdown` / `ExtraRespawnCountdown`), both
    restored to captured baselines when disabled.
  - **Combat/Weapons (pending private match):** VR-safe projectile Aimbot and
    Silent Aim redirect fired `VRBullet` `ProjectileMovement` velocity toward
    the nearest enemy head inside the Aimbot FOV cone (no view/controller
    fighting), One Shot Kill, Damage Multiplier, No Recoil, No Spread, Full
    Penetration, Infinite Ammo, Infinite Reserve Mags, Instant Reload, Auto
    Reload, Oversized Magazines (8x with restore), Low Recoil, Laser Accuracy.
    Bullet discovery is cached and rescanned every 4-6 ticks so aim assist
    does not tank frame rate; held-gun modifiers capture and restore baselines.
  - **Player (pending private match):** God Mode, Infinite Health (local
    `VHealthComponent`), Infinite Armor (`Armour`/`HelmetArmour`).
  - **Visuals ESP HUD (layer live-validated, markers pending real enemies):**
    a second OpenXR swapchain and ImGui context submit a head-locked
    transparent quad at 1.25 m (90-degree horizontal HUD FOV, alpha-blended
    composition layer) that renders even when the menu is closed. Supports
    dot/box markers, names, distance, health bars, team colors, tracer lines
    and a max distance slider (5-300 m). Markers are projected from other
    players' live `HeadCamera` transforms.
  - **Field of View** slider on `PlayerCameraManager.DefaultFOV` (live-validated).
- **Synthetic click control API fixed.** `pv_click_point` now uses a
  wall-clock hold window (5 s while held, 500 ms release tail) so the harness
  `/click` endpoint reliably toggles UI controls.
- **Debug string** now reports ESP pipeline counters
  (`esp`, `espN`, `espRendered`, `espLayers`, `espMs`) alongside the existing
  overlay and UE SDK status.

## Live validation status

Earlier releases (v0.2.x) were validated live in a headset against
`com.vankrupt.pavlov` (spawn-time load, Quest 3S / Android 14). The v0.2.9 live
session ran in the boot/main menu, not a round, so in-round gameplay remains
offline/static validated. **v0.3.0 was not live-tested.** v0.4.0 had a live
boot/lobby smoke test on Quest 3S using the harness pointer API (menu
render/open/close, tabs, paging, controls, resize drag, Aim FOV Ring) but no
physical-controller or in-round test; rows for v0.2.x and the v0.4.0 smoke
rows below are historical/limited and do not certify in-round behaviour.

| Area | Status |
|---|---|
| Overlay render, menu open/close, Main tab quick cards, Disable All Mods | Verified live |
| OpenXR controller bindings + game controllers after overlay load | Verified live |
| UE runtime discovery, FName decode, local PlayerController/Pawn/MovementComponent, FOV baseline | Verified live |
| Lobby: Infinite Cash (99999, restores 900), Instant Respawn (0, restores 1) | Verified live |
| Movement: legacy gravity-based Fly Mode (GravityScale 0, restores 1), Move/Sprint/Crouch speeds, Full Air Control, Zero Friction, Ice Skating, High Step Height, Instant Stop | Verified live at v0.2.0; v0.2.4 `MOVE_Flying` / thumbstick Fly Mode redesign is offline-validated only |
| Visuals: Field of View slider (DefaultFOV baseline 90) | Verified live |
| Visuals: per-eye ESP layer pipeline (`esp=1`, `espEyes=2`, `espRendered`/`espLayers` advancing 2 per frame at ~0.2-0.3 ms/frame, clean stop when disabled, no logged errors) | Verified live |
| Menu registry: paged Visuals/Weapons/Combat lists, toggles, cycles, sliders, RISK confirm, Disable All Mods (81 mods, 12 categories at v0.2.2) | Verified live (v0.2.2 registry); v0.2.3 (100 mods), v0.2.4 (104 mods), v0.2.5 (123 mods, 13 categories), v0.2.6 (142 mods, 13 categories) and v0.2.7 (142 mods, fire hook + ESP rework) statically checked only; v0.2.9 9-category sidebar, Weapons pagination, cycle rows and action rows verified live in the boot menu |
| v0.2.7 startup: spawn-time load, `libUnreal.so+0x4667e68` fire hook attach (`fireHooked: true`, log `fire hook attached ...`, no signature mismatch), harness-opened menu rendering (`visible=1`, layers advancing, no logged errors), Main-tab Aimbot quick card toggled via `/click` with live status `fire=0/0/0 fh=1` | Verified live (startup / lobby) |
| v0.2.7 fire-time aim override (`fire=` counters in a match) and reworked ESP visuals | Implemented; in-match firing and ESP visuals pending a real private/offline match (harness cannot enter a match or pull the trigger) |
| v0.2.8 injector path fix: in-process UID path resolution, `lib path /data/user/10/...`, `lib written ... ok=true`, `dlopen ok`, `fireHooked=true`, UE `mapped=23/23`, `tracked=121` | Verified live (v0.2.8 on user-10 headset); user-0 / missing `files/` scenario covered by UID-derived path and in-process mkdir check, not reproduced live here |
| v0.2.9 startup + hooks: spawn-time load (`lib written 1104320 bytes ok=true`, `dlopen ok`), `fireHooked: true`, `pumpHooked: true`, log `game pump hook attached in libUnreal.so @ +0x645d044`, `pv_pump_hook_ready` resolved, UE `mapped=23/23`; harness-opened menu (`visible=1`, `rendered`/`layers` advancing, no errors); Aimbot quick card `active 0->1->0` (`fire=0/0/0 fh=1`); Player ESP clean enable/disable (`esp=1 espEyes=2` -> `esp=0`, no players in boot menu) | Verified live (final v0.2.9 build, boot/ghost menu) |
| v0.2.9 Fly Mode start: `ProcessEvent` call logged `fly: start comp=0x... mode=5 custom=0 hasMode=1 hasCustom=1 setMode=1` on `PavlovMovementComponent`; disable logged no errors and active returned to 0 | Verified live (start/stop call in boot/ghost menu); actual in-round stick flight and movement restore still need a private/offline round |
| v0.2.9 spawner queue -> game-thread pump: Weapon Spawner cycle option 1 + Spawn Weapon `queued spawn kind=1 option=1` -> `gungive: SpawnableEquipment unavailable (num=0)`; Vehicle Spawner option 1 + Spawn Vehicle `queued spawn kind=2 option=1` -> `vehicle: VehicleInfoMap unavailable (not in a vehicle-capable round)`; Name Spoofer / Hider cycle `1..4,0` | Verified live to the queue/pump/handler stage in the boot/ghost menu (actual spawn needs a round) |
| v0.2.9 in-round features: weapon/vehicle spawn confirmation, in-round stick flight/restore, Infinite Ammo on a held gun, Name Spoofer UTF-16 rewrite on an active name, ESP boxes/skeleton on players, in-match aimbot fire override, physical left-Y press | Offline/static validated only; the boot/ghost menu has `BP_PavlovGhost_C`, no held gun, empty GameState lists and no other active player names, so a private/offline round is still needed |
| Gameplay cost with Aimbot active in lobby (menu closed): ~71.5 FPS vs ~73.7 FPS idle | Verified live |
| ESP markers/skeletons, aimbot / silent aim, bullet damage/penetration, held-gun and magazine mods, health/armor mods | Implemented via reflected fields and live-linked bullet/skeleton paths; pending a real private match because the tested lobby only had ghost pawns (no `AvatarComp`, no held guns, no live bullets, only a ~999 m ghost outside the FOV/distance clamp) |
| v0.3.0 final build: stripped library size / MD5 / SHA-256, exports and static ELF checks | Verified offline (Release arm64 build + static audit); **not live-tested** against the Pavlov 1.0.33 update — `fireHooked`/`pumpHooked`/overlay visibility are unconfirmed live for this build |
| v0.3.0 registry/UI: 9-category sidebar (131 mods), 9 dropdown rows (Theme 14 options including ME Red and Void), 43 slider rows (`-`/`+`/track/`DEF`, double-click reset, wheel fine-step) | Static/build verified only — no live headset test performed for this release |
| v0.3.0 spawners: Weapon Spawner local `PavlovPawn.Give` only (no `ServerGive`/`Buy`/`ServerBuy`), Vehicle Spawner `AuthorityGameMode` -> `VehicleInfoMap` -> `SpawnVehicleForPawn` -> `SpawnVehicle` (host/offline authority required) | Static/build verified only — actual spawns require a round and were not live-tested |
| v0.3.0 OP actions: `op_killall`, `weapons_instantplant`, `weapons_plantanywhere`, `weapons_defuse`, `weapons_detonate`, `weapons_givebomb` (host/offline authority gates; game-thread ProcessEvent pump only) | Static/build verified only — not live-tested in a round |
| v0.3.0 in-round gameplay (actual weapon/vehicle spawn confirmation, plant/defuse/detonate/give-bomb effects, Kill All on real players, VR dropdown/slider input, final-build hooks after the Pavlov 1.0.33 update) | Not live-tested for this release (explicitly offline/static validation only); requires a private/offline round |
| v0.4.0 final build: stripped library size / MD5 / SHA-256, exports and static ELF checks | Verified offline (Release arm64 build, zero warnings + static audit); live spawn load on Quest 3S verified (`libReady`, `bound`, `xrHooked`, `vkHooked`, `mapped=26/26`, `tracked=137`, `pumpHooked=true`); `fireHooked=false` in the boot lobby and no in-round test |
| v0.4.0 menu overhaul: ME Red glass + kinetic UI, eased hover/press/page/reveal/dropdown motion, capped particle layer, feedback toast, 9-category sidebar (180 mods), 13 dropdown rows, 68 sliders, 22 actions | Live smoke-verified in boot/lobby via harness pointer injection (menu opened/closed via `/show`, rendered every frame, Settings/Combat tab switch, paging, Aim FOV Ring toggle, slider +/- clicks, no logged errors); visual smoothness judged only from counters, physical trigger/Y-button use and in-round state untested |
| v0.4.0 world-space resize: corner grip drag (0.80-1.80 m, 5:3 preserved), `ui_scale` / `ui_glow`, active-only / sort / active-count / feedback pulse, scoped reset actions, 40 Hz gate removal | Live pointer-injection smoke: `panel` 1.10 -> 1.09 (`ui_width` minus) -> 0.85 (grip drag) -> 1.10 (`ui_width` DEF reset), `hit=1` during drag and `hit=0` after release; physical trigger/controller drag feel untested |
| v0.4.0 new mods (51 added rows: player, movement, combat, weapons, enemies, engine, ESP style rows) and SDK audit/lag fixes | Only Aim FOV Ring tested live in boot/lobby with Player ESP off (`active=1`, `espEyes=2`, `espRendered`/`espLayers` advancing ~0.3-1.1 ms, clean `active=0`/`espEyes=0` on off); all other new gameplay handlers and ESP style rows remain untested in a private/offline round |
| v0.4.0 follow-up build: FK skeleton, aimbot head point, ESP bounds/layout | Built clean (Release arm64, zero warnings). Live offline TDM probe on Quest 3S (Pavlov 1.0.33): 17 targets, 21 compacted bones each with valid parents, head equals head bone, head-feet 165.5 cm, feet on avatar-root ground plane; `esp=1`, `espEyes=2`, `espRendered == espLayers`. Headset visual marker alignment and firing at a bot were not captured before Android low-memory killed the process; `fireHooked=false` on 1.0.33, so the live-projectile velocity redirect is the active aim path (fire-time override inactive) |
| v0.4.0 aimbot skips dead players by default: `combat_skipdead` default-on, `aim_point_dead_locked` re-reads `bDead`/Health/MaxHealth at pick time | Built clean (Release arm64); `py_compile` not applicable (C++); release verifier checks default, live check and new hashes. Not yet re-tested in a live round with a bot dying mid-fire |
| v0.4.0 self-contained folder: bundled adb, frida-server archive, Frida 17.32.1 runtime, `ConnectHeadset.bat` | Bundled runtime cold-unpacks and imports Frida 17.32.1 (~7 s first run), `find_adb()` / `find_server_archive()` resolve the bundled files, Python modules compile. End-to-end `ConnectHeadset.bat` / `InjectPavlov.bat` run not repeated this round because the headset was offline |
| v0.4.0 spawn/attach recovery (`frida.TransportError: agent connection closed unexpectedly`) | `py_compile` passes; Android user-detection parser unit-tested with mocked adb output. A failed spawn attach now discards the process, launches via Activity Manager for the detected Android user, retries attach and logs logcat diagnostics; the injector replaces mismatched frida-server processes and retries once. Not yet reproduced/confirmed on the reporting headset (it was unreachable while fixing) |

## Safety model

- **Private / offline lobbies only.** The menu is for private/offline lobbies.
  Modifying online games can get your account banned. Use **Disable All Mods**
  or **Panic Disable & Close** before leaving a session.
- **Client-side local-only.** The menu runs inside your local
  `com.vankrupt.pavlov` client and makes no network requests. The Weapon
  Spawner calls only the local `PavlovPawn.Give` (no `ServerGive`, `Buy`,
  `ServerBuy` or other NetServer RPC anywhere in the client), and the Vehicle
  Spawner calls only the local `PavlovGameMode` functions.
- **Authority-gated actions only take effect for the host/offline.**
  `op_killall`, `weapons_instantplant`, `weapons_plantanywhere`,
  `weapons_defuse`, `weapons_detonate`, `weapons_givebomb` and the Vehicle
  Spawner explicitly require `ROLE_Authority` (Role 3) on the local pawn, bomb
  or resolved game mode and refuse/log on non-authority clients. The Weapon
  Spawner calls the local `PavlovPawn.Give` only (the native implementation
  builds the weapon only for an authority pawn) and logs the local role /
  host-offline hint plus the `VRGun` count before/after, so non-authority
  sessions show `count unchanged`. Use all of them only in private/offline
  lobbies where your client is host.
- **Spawn-time load only.** `frida/pavlov_test.py` force-stops the game by
  default and loads the library while Pavlov is paused at spawn, before
  Unreal creates its OpenXR session. Do not inject into an already-running
  or already-injected process.
- **No game/device files are modified.** The library is written to the app's
  own private `files/` directory through the Frida session and loaded with
  `dlopen(RTLD_NOW)`. Installed APKs, OBBs, root modules and device settings
  are untouched.
- **Safe fallback when the engine cannot be resolved.** Discovery of
  `libUnreal.so`, the `FNamePool` block table, `GObjects` and the `UStruct`
  layout is read-only and validated before any write. If validation fails,
  the menu still renders, unbound mods remain tracked no-ops, and the
  diagnostics report what failed. `Engine > Run Engine Probe` retries the
  scan on demand.
- **Held-drive mods with baseline restore.** While active, a bound field is
  kept at the computed value; when switched off the captured baseline is
  restored once and the game regains control. Baselines are recaptured after
  a respawn, level change or pawn swap. Only validated reflected fields are
  written.
- **Own OpenXR input, merged bindings.** The overlay creates its own action
  set, action spaces and bindings and intercepts `xrSuggestInteractionProfileBindings`
  to append its bindings to the game's suggestion instead of replacing them.
  Trigger input is only suppressed from the game while the ray is over the
  open panel.

## Layout

```
pavlov-menu/
  native/
    xr_overlay.cpp   OpenXR interception, merged bindings, Vulkan/GLES menu + dual per-eye ESP renderers
    menu_ui.cpp      Dear ImGui menu (ME (Pavlov), ME Red glass + kinetic UI, Main dashboard, 9 categories, resize grip, dropdowns, minus/plus/DEF sliders, themes, paged lists)
    menu_mods.cpp    Curated mod/category registry (9 categories, 180 mods)
    ue_sdk.cpp       UE 5.1 scanner, reflection bindings, bullet/gun/ESP/aim logic, spawners, name spoofer, diagnostics
  frida/
    pavlov_spawn.js  Spawn-time Frida loader + OpenXR/Vulkan hooks + fire hook (+0x4667e68) + game-thread pump hook (+0x645d044)
    pavlov_test.py   Live test/control harness (ADB + Frida + optional local HTTP API)
    pavlov_inject.py One-shot injector: ADB device lookup + frida-server setup + harness launch
    frida_bootstrap.py Loads the bundled Frida runtime (unpacks the compressed core once)
  vendor/            Dear ImGui (MIT) and Khronos OpenXR headers (Apache-2.0)
  platform-tools/    Bundled Windows adb.exe + AdbWinApi.dll + AdbWinUsbApi.dll
  platform-tools-linux/adb  Bundled Linux adb
  frida-server/frida-server-17.32.1-android-arm64.xz  Bundled matching frida-server (pushed to /data/local/tmp/fs)
  tools/
    frida_runtime.json  Bundled Frida runtime manifest (version, archive/core size and SHA-256)
    vendor/             Windows amd64 Frida 17.32.1 runtime (compressed) + typing_extensions
    vendor-linux/       Linux x86_64 Frida 17.32.1 runtime (compressed) + typing_extensions
    connect_headset.py  ADB auto-connect (USB, saved IP, mDNS, LAN scan)
    check_mods.py       Static mod-registry sanity check (no compiler required)
  ConnectHeadset.bat  One-click ADB connect helper for the headset
  InjectPavlov.bat    One-click injector launcher
  build.ps1           NDK/CMake build + strip + MD5 helper (Windows)
  CMakeLists.txt      arm64-v8a C++20 shared library build
```

## Build

Requirements (not bundled): Android NDK r27c, Android SDK CMake 3.22.1 and
Ninja. The defaults in `build.ps1` point at the local NDK/CMake used during
development; override them if yours differ:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -Clean `
  -Ndk "C:\path\to\android-ndk-r27c" `
  -SdkCmake "C:\path\to\Android\Sdk\cmake\3.22.1\bin\cmake.exe" `
  -Ninja "C:\path\to\Android\Sdk\cmake\3.22.1\bin\ninja.exe"
```

The build produces `build/libIIPavlovMenu.stripped.so` (arm64-v8a, stripped)
and prints its size and MD5. Required exported symbols (`llvm-nm -D`):

```
pv_bind  pv_xr_wrapper  pv_vk_wrapper  pv_debug  pv_show
pv_toggle  pv_visible  pv_click_point  pv_stop
pv_fire_params  pv_fire_hook_ready  pv_pump_hook_ready  pv_game_pump
```

## Quick inject (one-click .bat)

The folder is self-contained: it includes `platform-tools\adb.exe`, the
matching `frida-server` archive and the pinned Frida Python runtime. The only
host requirement is **64-bit Python 3.7+** in PATH (`py -3` or `python`).

1. Double-click **`ConnectHeadset.bat`** if the headset is not already
   connected over ADB. It tries USB, the saved IP in `headset_ip.txt`, ADB
   mDNS discovery, a quick LAN scan on port 5555, then asks for the IP. You
   can also pass it directly: `ConnectHeadset.bat 192.168.1.50` (wireless ADB
   must already be enabled on the headset; over USB run `adb tcpip 5555` once).
2. Double-click **`InjectPavlov.bat`**. It:

   - Finds the connected headset with the bundled ADB (mDNS and saved-IP
     fallback included).
   - Loads the bundled Frida runtime (first run unpacks
     `tools\vendor\frida\_frida.pyd.xz` into
     `%LOCALAPPDATA%\MEUniversal\frida-17.32.1-win_amd64`, about 7 seconds;
     later runs reuse the cache).
   - Ensures `frida-server` is running on the headset at `127.0.0.1:27043`
     (extracts `frida-server\frida-server-17.32.1-android-arm64.xz` if
     needed, pushes it to `/data/local/tmp/fs`, starts it through `su`, and
     forwards the port).
   - Force-stops Pavlov, spawns it under Frida with
     `build\libIIPavlovMenu.stripped.so`, and loads the overlay before Unreal
     creates its OpenXR session.

Keep the black console window open while playing. Closing it or pressing
Ctrl+C detaches and stops the menu.

- Headset not auto-detected? Run `InjectPavlov.bat 192.168.1.50` (connects
  over ADB to `<ip>:5555`) or `InjectPavlov.bat --serial <serial>`.
- Extra arguments are passed to `frida/pavlov_inject.py`: `--lib PATH`,
  `--seconds N`, `--port N`, `--control-port N`.
- No pip install is required for Frida. If the bundled runtime is unavailable
  on an unsupported platform/Python, `frida==17.32.1` installed via pip is
  used as fallback.
- On Linux, run `python3 tools/connect_headset.py` (uses
  `platform-tools-linux/adb`) and then `python3 frida/pavlov_inject.py`.
- In the headset: **Y (left controller)** opens/closes the menu, right trigger
  clicks, right thumbstick scrolls. Private/offline lobbies only.

Manual alternative (the .bat runs this for you):

```powershell
# with frida-server already running on the headset at 127.0.0.1:27043
.\platform-tools\adb.exe forward tcp:27043 tcp:27043
py -3 frida\pavlov_inject.py --serial 192.168.1.50:5555
```

## Running the live test harness

Requirements: a rooted Quest/Android headset with ADB access, Pavlov Shack
(`com.vankrupt.pavlov`) installed for any headset user (the app data path is
resolved in-process from the app UID) and 64-bit Python 3.7+. ADB and the
Frida runtime are bundled in this folder; a system `frida` module is only a
fallback when the bundled runtime cannot load. The default ADB serial is
`10.0.0.49:5555`; pass `--serial` for another device.

From this `pavlov-menu/` directory:

```sh
python frida/pavlov_test.py --seconds 20
python frida/pavlov_test.py --serial 192.168.1.50:5555 --seconds 30 --logcat
python frida/pavlov_test.py --seconds 300 --control-port 8765
```

Or from the repository root:

```sh
python pavlov-menu/frida/pavlov_test.py \
  --lib pavlov-menu/build/libIIPavlovMenu.stripped.so --seconds 20
```

Useful options: `--lib` (default `build/libIIPavlovMenu.stripped.so`),
`--logfile` (default `logs/live.log`), `--logcat` (also stream
`IIPavlovMenu` logcat), `--port` (remote Frida device port, default 27043),
`--control-port` (optional localhost HTTP API: `/state`, `/debug`, `/toggle`,
`/show`, `/click`, `/logs`, `/quit`), `--no-stop` (skip the default
`am force-stop` before spawning; only use when you know the game is fresh).

In the headset:

- **Y (left controller)** opens/closes the menu. The press is consumed by
  the menu and suppressed from the game until released (diagnostics report
  `yOwned`, `gameY`, `ownY`).
- Point with the **right controller aim ray**; pull the **right trigger** to
  select, toggle, adjust or run the row under the ray. Trigger input is only
  suppressed from the game while the ray is over the panel.
- **Right thumbstick** is forwarded as wheel input while the ray is over the
  panel (and suppressed from the game); switch list pages with the `<` / `>`
  arrows in the category header. Sliders are dragged with the pointer while
  holding the trigger. (The Unity search/keyboard is not part of this port
  yet.)
- **RISK mods** need a second click within 2.5 s to enable (`Settings >
  Confirm Risky Mods`, on by default); switching them off takes one click.

Diagnostics:

- Main tab status line: `UE: ...` (library loaded, object/name-block counts,
  mapped movement bindings, tracked/active mods).
- **Engine > Run Engine Probe** forces a fresh scan and shows the diagnostic
  report (base/span, writable region size, `GObjects`/`NamePool` state,
  layout variant, local PlayerController/Pawn/MovementComponent summary,
  binding counts, FOV status).
- `pv_debug` reports overlay state plus `esp`, `espN`, `espEyes`, `espRendered`,
  `espLayers`, `espMs`; while a combat mod is active the SDK status also shows
  `bul=owned/seen aim=redirected`, `fire=applied/local/calls` (authoritative
  fire-hook calls, local-pawn calls, overridden shots), `fh=0|1` (fire hook
  attached) and `sh=<shooter class>` (local shooter class seen on owned
  bullets, or the first shooter class otherwise).
- `/state` also reports `fireHooked` and `pumpHooked` from the Frida loader;
  the log shows `fire hook attached in libUnreal.so @ +0x4667e68` and
  `game pump hook attached in libUnreal.so @ +0x645d044` (or a
  signature-mismatch line if the game build differs).
- Logcat tag: `IIPavlovMenu`.

First live-test checklist:

1. Overlay renders in the headset; menu starts closed; **Y (left controller)**
   toggles it.
2. Right-hand aim hover and trigger click work; trigger does not fire while
   the ray is over the panel and works normally after closing.
3. Verify movement in-game with controllers while the overlay is loaded.
4. Enable one movement/lobby/FOV mod at a time, verify the effect, disable it,
   and confirm normal values are restored.
5. In a private match with real players, verify ESP markers and combat/weapon
   mods, then **Disable All Mods** and **Panic Disable & Close**.
6. Confirm no crash/logcat errors and restore any device state touched for
   testing.

## UE runtime mapping

`ue_sdk.cpp` discovers `libUnreal.so` through `dl_iterate_phdr` plus
`/proc/self/maps` (including anonymous `.bss`/writable mappings), scans
writable regions for `FUObjectArray` (`GObjects`) and the `FNamePool` block
table, validates candidate tables, and auto-detects the UE 5.1 `UStruct`
layout variant (plain or `FStructBaseChain`). `FNameEntryId` is decoded with a
128 KB block size and 2-byte offset scale. It resolves the local
`PlayerController -> Pawn -> MovementComponent` and `PlayerCameraManager`,
plus tracked player pawns, and looks up reflected fields by name across the
class hierarchy.

Bound fields (when present and validated):

- **Movement:** `MaxWalkSpeed`, `SprintSpeedMultiplier`,
  `SprintAccelerationMultiplier`, `MaxWalkSpeedCrouched`, `MaxAcceleration`,
  `ADSSpeedMultiplier`, `GravityScale`, `MovementMode`, `CustomMovementMode`,
  `bCheatFlying`, `Velocity` (double-precision, written for Fly Mode),
  `MaxFlySpeed`, `BrakingDecelerationFlying`, `AirControl`, `GroundFriction`,
  `BrakingFrictionFactor`, `MaxStepHeight`, `BrakingDecelerationWalking`,
  `WalkableFloorAngle`, `WalkableFloorZ`, `FallingLateralFriction`,
  `BrakingDecelerationFalling`, `PavlovMovementComponent.bApplyFallDamage`
  and `FallDamage`, plus local `PavlovGameState.bNoFallDamage`.
- **Camera:** `PlayerCameraManager.DefaultFOV`.
- **PlayerState:** `PavlovPlayerState.Cash`, `RespawnCountdown`,
  `ExtraRespawnCountdown`, `bVirtualStock`.
- **Pawn/Health:** `VHealthComponent` health/max health, `bDead`,
  `Armour`, `HelmetArmour`, damage multiplier, `TeamId`/`bInvulnerable`,
  `SlowMultiplier`, `MaxSlowDuration`, `HitSlowDuration`,
  `PavlovPawn.PlaySpaceLimits`, `bUnderPlaySpaceExploit`,
  `PlaySpaceExploitKillDelay`, `bCameraClipProtectionEnabled`,
  `VRPawn.bCameraClip`, `bOOBEnabled` and local `RootComponent.RelativeScale3D`
  where the pawn class exposes them.
- **Weapons/projectiles:** `VRGun` (`Recoil`, `DynamicPivotRecoil`,
  `RecoilMul`, `BulletSpraySpread`, `EvenSpread`, `FireRate`, `FireDelay`,
  `FireRateTimer`, `FireThreashold`, `ReloadCooldown`, `ManualReloadCooldown`,
  `RecoilAngleMul`, `RecoilAngleLateralMul`, `RecoilTraslationMul`,
  `PivotRecoilMul`, `PivotRecoilLateralMul`, `RecoilCurveScale`,
  `BoltReleaseCooldown`, `SlideReleaseTime`, `BoltReleaseTimer`, `SlideTimer`,
  `BurstDelayTimer`, `BurstCount`, `BurstDelay`, `bUseEvenSpread`,
  `CounterRecoilDuration`, `bInvertRollRecoil`, `bTakeBulletOnQuickReload`,
  `bBulletInChamber`, `bHammerReady`, `bBoltLocked`, `bChargingLocked`,
  `MuzzleFlashScale`, `MuzzleFlashDuration`, magazine/chamber refs),
  `VRMagazine` (`MaxBullets`, `Bullets`, `Gun`, `InsertTime`, `MagSlideTime`,
  `NoInsertDelay`, `MagEjectMultiplier`, `bEasyMagSlide`, `bAllowMagSlap`,
  `SlapReinsertTime`), `VRGunState` (`Bullets` chamber bitmask, `ChamberNum`,
  `ActiveChamber`) and `VRBullet` (`Damage`, `VehicleDamage`, `ImpactForce`,
  `MaxLifeSpan`, `Penetration` and the penetration fields, `Shooter`,
  `GunClass`, impacted flag, root/movement components,
  `ProjectileMovement.Velocity` and `ProjectileGravityScale`). Held guns are
  discovered through `VRItemController.Pickup` / `VRController.Grabbed` and
  validated with the reflected `VRGun` class chain.
- **ESP / tracked players:** other player pawns with avatar skeleton / bounds /
  `HeadCamera` / root transforms, health, team and movement-component fields,
  projected per eye through the live OpenXR views and lens FOVs. The OP
  target-side mods reuse the same throttled player scan and restore captured
  baselines per target when a mod is disabled or the target leaves scope.

Unresolved mods stay tracked and remain safe no-ops; no guessed offsets are
written.

## Offline validation

- Clean arm64-v8a Release build succeeds with zero warnings; required exports
  verified with `llvm-nm` (`pv_game_pump`, `pv_pump_hook_ready`,
  `pv_process_event_addr`, `pv_set_pump_target` included).
- `python tools/check_mods.py`: 9 categories, 180 mods, no duplicate/bad ids,
  no short descriptions.
- `node --check frida/pavlov_spawn.js` passes.
- Bundled headset tooling: `py_compile` passes for
  `frida/frida_bootstrap.py`, `frida/pavlov_inject.py`, `frida/pavlov_test.py`
  and `tools/connect_headset.py`; a cold-cache `load_frida()` unpacked the
  bundled `_frida.pyd.xz` and imported Frida 17.32.1; `find_adb()` and
  `find_server_archive()` resolve the bundled `platform-tools/adb.exe` and
  `frida-server-17.32.1-android-arm64.xz`.
- Static v0.4.0 audit (`verify_release_v040.py`): checks the 9-category /
  180-mod registry split (71 toggles + 6 cycle rows + 13 dropdowns + 68
  sliders + 22 actions, per-category counts), added/removed row IDs, all 13
  dropdown option counts, new Settings and ESP-style registry rows, the v0.4
  UI/overlay API wiring (`panel_width`, `set_panel_width`,
  `resize_handle_rect`, `resize_dragging`, `on_visibility_changed`), overlay
  resize-drag capture and removal of the 40 Hz menu gate, ESP style drawing
  hooks, README v0.4.0 text, final build exports/size/MD5/SHA-256 and the
  release zip layout.
- Initial v0.4.0 release build (stripped library, `build.ps1` Release arm64,
  2026-12-23): 1,253,336 bytes, MD5
  `9a099ff162b0952310469d8ce68e2063`, SHA-256
  `b10d329eb16920be855ce17962ec85e97459666aaa469c569a2397bac21f43e3`;
  unstripped `libIIPavlovMenu.so` 11,848,216 bytes. Live boot/lobby smoke test
  passed on Quest 3S via harness pointer injection.
- Skip-dead aimbot build (`build.ps1` Release arm64, 2026-12-24):
  stripped library **1,262,248 bytes**, MD5
  `0871acadc5f727665b063c21fdc7f37f`, SHA-256
  `a8e900f662cfd6f2ef2b6397829e5a0b8324af09c64969d7905245d0db2d925e`;
  unstripped `libIIPavlovMenu.so` 11,946,976 bytes, MD5
  `910bffb7e277ca3f3ee8e6d202715c56`, SHA-256
  `5333673e69120aaaec200302bc353bee97ad7aa1b9a2dc4c4d43b91c49a1009c`.
  `git diff --check` clean; the follow-up skeleton/aimbot/ESP build was
  live-probed in an offline TDM match for skeleton/FK values and ESP layer
  activity (see the follow-up section above). The skip-dead default/live
  re-check was build- and static-verified only on this rebuild; in-round visual
  ESP markers, bot-fire aimbot and physical controller input still remain
  pending.
- Static v0.2.6 audit: all 19 new mod IDs are present in both the registry and
  SDK, every gameplay registry ID is referenced by `ue_sdk.cpp`, 29 reflected
  properties exist in the offline class dump, and the new gun/mag, bullet,
  player/movement and enemy-scale baseline flags are captured, applied and
  restored; the 13-category sidebar still clears the status card (last row
  bottom 662 < 694).
- Static v0.2.7 audit (`check_v027_static.py`): verifies the fire hook offset
  `0x4667e68` and 16-byte signature in `pavlov_spawn.js`, the queued
  `pv_fire_params`/`pv_fire_hook_ready` exports in the stripped library,
  `fire_aim_override` wiring (pawn match, `pick_aim_point_locked`, Avatar/Root
  fallback, inverse-quaternion local conversion, write at `params+8`, counters
  and status `fire=`/`fh=`), `fireHooked` in RPC state, ESP rework constants
  (1.2px outline, 2.3px halo, 1.9px brackets, 1.1px skeleton, 3px health bar,
  1.0px tracer, 17px/14px text) and the v0.2.7 README section.
- Static v0.2.8 audit (`check_v028_static.py`): verifies UID-based runtime
  path resolution (`/proc/self/status` with explicit `readText(4096)`),
  `ensureDir()` before `writeBytes`, candidate order (`/data/user/<uid>`,
  `/data/data`, harness fallback), the `lib path` log and `libPath` state,
  unchanged library hash and the v0.2.8 README section.
- Static v0.2.9 audit (`check_v029_static.py`): verifies the 9-category /
  125-mod registry and new IDs, the 27 weapon / 10 vehicle option tables,
  `pv_game_pump` and `pv_pump_hook_ready` exports, the 16-byte
  `+0x645d044` pump hook signature and `pv_pump_hook_ready(1)` call in
  `pavlov_spawn.js`, ProcessEvent prologue/verified-hook handling and the
  `0xFFFF` return-offset sentinel, `SetMovementMode` live parameter names,
  `VRGunState` ammo rewrite/magazine fallback, `PlayerNamePrivate` UTF-16
  spoof/restore wiring, ESP real-data-only cleanup, left-Y binding/footer,
  final library size/hashes and the v0.2.9 README section.
- Static v0.3.0 audit (run after the final rebuild): checks the 9-category /
  131-mod registry split, the six new OP action IDs and game-thread routing,
  9 dropdown rows (27 weapon / 10 vehicle / 14 theme options), 43 sliders, the
  local-only Weapon Spawner (`PavlovPawn.Give`, no `ServerGive`/`Buy`/
  `ServerBuy`), the Vehicle Spawner (`AuthorityGameMode`, `VehicleInfoMap`,
  `SpawnVehicleForPawn` -> `SpawnVehicle`, no `Pavlov_GameLogic.SpawnVehicle`
  call), fail-closed UFunction parameter resolution, the game-thread-only
  pump (no tick fallback), final build exports/size/MD5/SHA-256 and the
  release zip layout. Final v0.3.0 stripped library (`build.ps1` Release
  arm64, 2026-12-23): **1,158,856 bytes**, MD5
  `7ff78fbc9efcb87846e5b03a068409d9`, SHA-256
  `43db622257c868a3eb47885553bc1c54a7f8ebace610976c34c83a06c175e815`;
  unstripped `libIIPavlovMenu.so` 10,895,096 bytes. No live device/round
  result exists for v0.3.0: live validation is pending.
- v0.2.3 through v0.2.6 were not tested on a live device (compile, static
  checks and offline simulation only). For v0.2.7, startup/hook attach, menu
  rendering and the combat status line (`fire=0/0/0 fh=1`) were verified live
  on device in the lobby; in-match firing and ESP visuals were not. For
  v0.2.8, the new injector path resolution and load were verified live on the
  user-10 headset; the user-0 / missing-`files/` scenario was not reproduced
  live here. For v0.2.9, the final build's startup, both hooks, menu UI,
  Fly Mode `SetMovementMode` start/stop call, cycle/action routing, spawn
  queue -> game-thread pump dispatch and the boot/ghost-menu ESP/Aimbot
  status toggles were verified live; in-round gameplay features listed as not
  live-verified above still need a private/offline round. **v0.3.0 was not
  live-tested at all.** **v0.4.0** passed a live boot/lobby smoke test on
  Quest 3S via harness pointer injection (spawn load, overlay render, menu
  open/close, tabs/paging, slider/DEF clicks, world-space resize drag, Aim FOV
  Ring with ESP off); v0.4.0 in-round gameplay, physical controller use, ESP
  markers on real players and the other new gameplay handlers are still
  static/build verified only. The follow-up skeleton/aimbot/ESP build was
  live-probed in an offline TDM match: 17 targets with 21 compacted bones,
  head/feet separation 165.5 cm, feet on the avatar-root ground plane and ESP
  layers active; headset visual marker alignment and bot-fire aimbot were not
  captured before the process was killed by low-memory, and `fireHooked` is
  false on Pavlov 1.0.33 (velocity-redirect aim path only). The skip-dead
  aimbot rebuild is build/static verified only (not yet re-tested in-round).

## Release artifacts

For the `pavlov-v0.4.0` pre-release:

- `libIIPavlovMenu.so` (stripped arm64-v8a library)
- `pavlov_spawn.js` (spawn-time loader)
- `pavlov_test.py` (live test harness)
- `InjectPavlov.bat` + `pavlov_inject.py` (one-click PC injector)
- `ConnectHeadset.bat` + `tools/connect_headset.py` (ADB connect helper)
- `platform-tools/` + `platform-tools-linux/` (bundled adb)
- `frida-server/frida-server-17.32.1-android-arm64.xz` (bundled frida-server archive)
- `tools/frida_runtime.json` + `tools/vendor{,-linux}/` + `frida/frida_bootstrap.py`
  (bundled Frida 17.32.1 Python runtime)

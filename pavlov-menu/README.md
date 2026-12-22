# ME Universal Menu - Pavlov Shack (Unreal Engine 5.1 / OpenXR)

Standalone, client-side OpenXR overlay port of **ME Universal Menu** for
`com.vankrupt.pavlov` (Pavlov Shack, Unreal Engine 5.1). It is a separate
arm64 library (`libIIPavlovMenu.so`) with its own spawn-time loader; it does
not replace, bundle or modify `libIIUniversalMenu.so` or the existing Unity
injector.

> **Private / offline lobbies only.** Modifying online games can get your
> account banned. This build is **offline-validated and not yet live-tested
> in a headset**; treat the first in-headset run as a test and use
> **Disable All Mods** / **Panic & Close** before leaving a session.

## Safety model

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
- **Held-drive movement mods.** While active, a bound float is kept at the
  computed value; when switched off, the captured baseline is restored once
  and the game regains control. Baselines are recaptured after a respawn,
  level change or pawn swap.
- **Own OpenXR input.** The overlay creates its own action set, action spaces
  and suggested bindings, and wraps the game's OpenXR/Vulkan entry points.
  It does not depend on the game's action handles; trigger clicks are only
  suppressed from the game while the ray is over the open panel.

## Layout

```
pavlov-menu/
  native/
    xr_overlay.cpp   OpenXR interception, own action set/spaces, Vulkan/GLES overlay renderer
    menu_ui.cpp      Dear ImGui menu (12 categories, 300 mods, themes, paged lists)
    menu_mods.cpp    Mod/category registry (same baseline layout as ME Universal Menu)
    ue_sdk.cpp       UE 5.1 runtime scanner, reflection bindings and diagnostics
  frida/
    pavlov_spawn.js  Spawn-time Frida loader + OpenXR/Vulkan function hooks
    pavlov_test.py   Live test/control harness (ADB + Frida + optional local HTTP API)
  vendor/            Dear ImGui (MIT) and Khronos OpenXR headers (Apache-2.0)
  tools/check_mods.py Static mod-registry sanity check (no compiler required)
  build.ps1          NDK/CMake build + strip + MD5 helper (Windows)
  CMakeLists.txt     arm64-v8a C++20 shared library build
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
```

## Running the live test harness

Requirements: a rooted Quest/Android headset with ADB access, Pavlov Shack
(`com.vankrupt.pavlov`) installed for the headset user (default user 10),
Python 3 with the `frida` module, and `adb` in `PATH`. The default ADB serial
is `10.0.0.49:5555`; pass `--serial` for another device.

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

- **A (right controller)** opens/closes the menu. The press is consumed by
  the menu and suppressed from the game until released.
- Point with the **right controller aim ray**; pull the **right trigger** to
  select, toggle, adjust or run the row under the ray. Trigger input is only
  suppressed from the game while the ray is over the panel.
- **Right thumbstick** is forwarded as wheel input while the ray is over the
  panel (and suppressed from the game); switch list pages with the `<` / `>`
  arrows in the category header. Sliders are dragged with the pointer while
  holding the trigger. (The v4.5 Unity search/keyboard is not part of this
  port yet.)

Diagnostics:

- Home status line: `UE: ...` (library loaded, object/name-block counts,
  mapped movement bindings, tracked/active mods).
- **Engine > Run Engine Probe** forces a fresh scan and shows the diagnostic
  report (base/span, writable region size, `GObjects`/`NamePool` state,
  layout variant, local PlayerController/Pawn/MovementComponent summary,
  binding counts, FOV status).
- Logcat tag: `IIPavlovMenu`.

First live-test checklist:

1. Overlay renders in the headset; menu starts closed; **A** toggles it.
2. Right-hand aim hover and trigger click work; trigger does not fire while
   the ray is over the panel and works normally after closing.
3. `sdk=UE: ...` status and **Run Engine Probe** populate once in the main
   menu/lobby; record the reported layout variant and bound fields.
4. Enable one movement slider/toggle at a time, verify the effect, disable
   it, and confirm normal game movement is restored.
5. Test FOV slider, then **Disable All Mods** and **Panic & Close**.
6. Confirm no crash/logcat errors and restore any device state touched for
   testing.

## UE runtime mapping

`ue_sdk.cpp` discovers `libUnreal.so` through `dl_iterate_phdr` plus
`/proc/self/maps` (including anonymous `.bss`/writable mappings), scans
writable regions for `FUObjectArray` (`GObjects`) and the `FNamePool` block
table, validates candidate tables, and auto-detects the UE 5.1 `UStruct`
layout variant (plain or `FStructBaseChain`). It resolves the local
`PlayerController -> Pawn -> MovementComponent` and looks up reflected fields
by name across the class hierarchy.

Bound at this stage (when the fields validate):

- `MaxWalkSpeed` (`Move Speed`), `MaxWalkSpeedCrouched` (`Crouch Speed`),
  `JumpZVelocity` (`Jump Height`, `High Jump`, `Moon Jump`),
  `GravityScale` (`Personal Gravity`, `Low Gravity`, `Moon Jump`),
  `AirControl` (`Full Air Control`), `GroundFriction` (`Zero Friction`,
  `Ice Skating`), `BrakingFrictionFactor` (`Zero Friction`).
- `PlayerCameraManager.DefaultFOV` (`Visuals > Field of View`).

All other mods in the 12-category / 300-mod registry stay tracked and remain
safe no-ops until a binding is implemented; unresolved entries are reported
as such rather than writing guessed offsets.

## Offline validation

- Clean arm64-v8a build passes with zero warnings/errors; required exports
  verified with `llvm-nm`.
- `python tools/check_mods.py`: 12 categories, 300 mods, no duplicate/bad ids,
  no short descriptions.
- `node --check frida/pavlov_spawn.js` passes; a host mock test covers both
  binding paths (direct `xrCreateSession` hook first, and
  `xrGetInstanceProcAddr` first), confirming one `pv_bind` call and wrapped
  pointer dispatch.
- Python synthetic UE memory model validates name-pool candidate scoring,
  `GObjects` scan, plain layout detection, local player resolution, all seven
  movement field bindings and writes.
- **Not yet validated against a live Pavlov process.**

## Release artifacts

For the `pavlov-v0.1.0` pre-release:

- `libIIPavlovMenu.so` (stripped arm64-v8a library)
- `pavlov_spawn.js` (spawn-time loader)
- `pavlov_test.py` (live test harness)

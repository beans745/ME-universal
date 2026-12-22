# ME Injector (Android app)

Standalone root wrapper for **ME Universal Menu v4.9.5** on-device arm64 injector.

`ME-Injector.apk` bundles the arm64 stealth payload (patched `frida-inject 17.32.1` +
`libIIUniversalMenu.so`) and presents the injector menu in a Quest-friendly
2D panel. No PC, Frida server, listening port, ADB port forward, or separate
download is needed.

## Stealth

- The patched engine maps its in-target agent as `/memfd:libart-jit-64.so`
  instead of `frida-agent-64.so`.
- In-target Frida threads use generic names (`JobWorker`, `audio`, `codec`,
  `UnityWorker`, `Work-N`).
- The helper runs through a hardlink named `media.codec` inside a root-only
  payload directory, so its process name is `media.codec`.
- Only two short-lived attaches run per injection (`dlopen` then a fresh
  attach calling `JNI_OnLoad`); both detach when done. No server or port is
  ever started.

## Requirements

- Rooted **arm64** Quest / Android device (KernelSU or Magisk).
- Superuser access granted to **ME Injector** (`dev.beans745.meinjector`).
- A **64-bit Unity IL2CPP** game. Pavlov / standalone Unreal games and
  non-Unity apps are not supported.
- Use **private / offline lobbies only**. Modding online games can get your
  account banned.
- TDiB (`com.jittles.thedayitbegan`) is intentionally blocked.

## Use

1. Install `ME-Injector.apk` on the headset.
2. Open **ME Injector** and press **START** (grant root via `su`).
   - Approve the SukiSU / KernelSU / Magisk superuser prompt on your headset.
   - If no prompt appears, or START reports that `su` could not be started,
     press **Root help** to open the root manager and enable **ME Injector**
     (`dev.beans745.meinjector`) under Superuser.
   - If ME Injector is not listed there, a su-hiding module is blocking the
     request (this is common with the **ReBalance SU Hider** module on Quest).
     Temporarily disable that module or add ME Injector to the manager's
     allowlist, then press **START** again.
   - **Handheld menu is ON by default** (fresh installs): START launches the
     in-game menu as a left-hand held Gorilla Tag-style touch panel (mode 3).
     Before START you can tap the **Handheld menu: ON/OFF** button to switch
     to the world-locked menu (mode 0) or back. The button state is saved
     across app restarts and an explicit saved OFF choice is preserved.
3. The app extracts and verifies the bundled v4.9.5 payload in its own app
   cache, then the root shell copies it to `/data/local/tmp/me` (first run or
   when the bundle changes, ~40 MB) and opens the interactive injector menu in
   the output panel.
4. Open your Unity game first, then inject:
   - **a Auto-inject**: inject the foreground game, or the only running
     Unity game.
   - **p Package**: type any Unity IL2CPP package name and press **Send**.
   - **1-5**: launch/inject the known games (Fearing Gorilla, Gorilla Tag,
     Animal Company, Dumb Fun Sandbox, Kord).
   - Other running Unity IL2CPP apps are listed as numbers; type the number
     in the input box and press **Send**.
   - **s Status**, **l Logs**, **u Update payload**, **r Reload menu**,
     **0 Exit** are also available.
5. Go back to the game and press **Y on the left controller** to open the
   ME Universal menu.

Payload update reliability (v4.9.0+):

- When START is pressed, the app extracts `assets/me-device.zip` in Java into
  its private cache and verifies the bundle MD5, the `me.sh` version,
  `LIB_MD5`/`FRIDA_MD5`, the library and engine MD5s, and the loader files.
  The root shell then copies only the verified files into
  `/data/local/tmp/me` using standard toybox commands (`cp`/`mv`), so existing
  installs no longer need `unzip`, busybox or GitHub access.
- The root bootstrap first stops stale interactive `sh .../me.sh` sessions
  left behind by an earlier app install, and `me.sh` does the same before
  injecting and before replacing its payload. An old session can therefore no
  longer deploy a stale v4.5.0/v4.9.0 payload after an update.
- The root bootstrap requires matching `.bundle.md5`, `.menu.version` and
  `.payload.ok` markers plus matching `me.sh` version/`LIB_MD5`/`FRIDA_MD5`
  lines and binary hashes. Before replacing files it removes the old markers,
  after copying it re-verifies the installed files, and only then publishes
  fresh markers and launches `me.sh`. If the app-extracted cache is ever
  unavailable, it falls back to APK asset extraction or the pinned GitHub
  download; stale payloads are refused.
- `u Update payload` / `sh me.sh refresh` validate staged version, file sizes
  and hashes, drop the sentinel before replacing files, replace `me.sh` itself
  atomically, and verify the installed files before publishing markers. Older
  bundles are rejected so a stale zip cannot downgrade the injector.
- Before injecting, `me.sh` verifies the staged payload library md5, copies it
  into the game's files directory, verifies the deployed copy's md5 too, and
  re-fetches the payload once if the staged copy does not match.
- Automatic refresh (v4.9.5): each time `me.sh` prepares the payload it probes
  the tiny `ondevice/me.sh` on GitHub `main` at most once every 6 hours
  (short timeout, so offline headsets do not stall). Only a strictly newer
  version downloads and verifies the full bundle, swaps the script/library/
  loaders atomically, and reloads the current command automatically.
  `ME_AUTO_UPDATE=0` disables it, `ME_UPDATE_INTERVAL=<seconds>` changes the
  interval, and `u Update payload` / `sh me.sh refresh` forces it now.

`dlopen` reliability and diagnostics (v4.9.5):

- `me.sh` checks that the target process is 64-bit arm64 before attaching and
  rejects 32-bit (`armeabi-v7a`) apps with a clear message; the status output
  and menus mark running 32-bit Unity apps as `[32-bit unsupported]`.
- Stage 1 validates the deployed library ELF class/machine, then tries
  `dlopen(RTLD_NOW)`, `dlopen(RTLD_LAZY)`, and finally `android_dlopen_ext()`
  with `ANDROID_DLEXT_USE_LIBRARY_FD` and an already-open read-only fd.
- Failed attempts capture `dlerror()` and log the real linker reason (for
  example a bad ELF, missing file, SELinux denial or unresolved symbol)
  instead of the old generic `ME_DLOPEN_ERR dlopen returned NULL` message.
- The library is copied with the SELinux label taken from the app's existing
  data directory (`/data/user/<user>/<package>`), not a freshly created
  `files/` directory that may have a generic label.
- The native library is linked with 16 KB segment alignment (`-z
  max-page-size=16384`) for Android 15+ devices with 16 KB memory pages.

For the in-game **handheld Gorilla Tag-style touch menu** (ON by default),
use the injector's **Handheld menu** toggle before START (or press `h` in the
injector terminal menu / run `sh /data/local/tmp/me/me.sh handheld off` to opt
out), or switch live in-game with the top-bar **HANDHELD ON/OFF** button,
**Main > Handheld Menu (Left Hand)** or **Settings > Menu Position**. In
handheld mode the panel is smaller (50% scale), floats screen-parallel in a
clamped view box in front of the face (v4.9.2 anchor fix), follows the holding
hand and is pressed directly with the free hand's gorilla index fingertip; a
small visible ball marks that exact click point (v4.9.1). v4.9.3 stabilises
clicking: the panel world pose is frozen while the free fingertip is near or
pressing it (holding-hand tremble cannot slide controls away mid-tap), the
follow motion is low-pass filtered otherwise, hit testing uses the eye ray
through the fingertip so the highlight stays under the visible ball, a press
fires once on the control under the fingertip (sliding onto a control while
pressed still counts), pushing a finger deep through the panel cannot
double-click on pull-back, and release uses ~6 cm hysteresis. If no fingertip
is found, the tracked hand transform and then the ray pointer are used as
fallbacks. The menu opens/closes with **Y on the left controller** (v4.9.1).
The injector mode is handed to the library after `JNI_OnLoad` and applied on
the Unity main thread at the start of the next injection.

v4.9.3 verification (live on Quest 3S in Gorilla Tag, private/offline room):
the C++ library was rebuilt and stripped (ELF64 AArch64, exports `JNI_OnLoad`,
`IIUniversalStart`, `IIUniversalSetAnchorMode`, `IIUniversalIsInitialized`
present; `v4.9.3` strings present and `v4.9.2`/`v4.9.1` absent) and injected
into the live Gorilla Tag process through the updated `me.sh` (payload marker
4.9.3, library md5 be3bc5e50f8b8125f5f00c6864ed36cf, deployed library md5
verified, "=== ME universal Menu v4.9.3 starting ===" and "initialized:
game=GorillaTag cats=12 mods=682" logged). The menu was opened and closed with
Y on the left controller; the panel rendered screen-parallel in front of the
user at the clamped view distance with the visible ball pinned to
`f_index.03.R_end`; touch clicks logged their slots and hit the intended
category tabs, sub-tabs, page buttons, sliders and action rows with no
duplicate or pull-back clicks. `me.sh gorilla` now waits up to 90 s for cold
starts to map `libil2cpp.so`. The release APK was rebuilt and re-signed (v3
signature verified, versionCode 493 / versionName 4.9.3, embedded
`assets/me-device.zip` md5 1b62e81a6e231fa52cfbdf16f0d9472c matching
`LIB_MD5`, installed on the test headset) and `me.sh` (inside the bundle)
passes `sh -n` on the device. The search keyboard/result flow itself was not
re-exercised in this live session; its code path is unchanged from v4.9.1 and
uses the same stabilised fingertip press latch for every key tap.

v4.9.4 changes the injector branding only: the launcher icon
(`res/mipmap-xxxhdpi/ic_launcher.png`) and a new 48dp header logo both use the
galaxy "ME" logo (`branding/me-logo-512.png`); menu payload behaviour is
unchanged from v4.9.3. Versions are bumped to 4.9.4 / versionCode 494 across
the app, `me.sh` and the library. APK rebuilt and re-signed (v3 signature
verified, versionCode 494 / versionName 4.9.4, launcher icon pixel-matches
the galaxy logo, embedded `assets/me-device.zip` md5
f637128e14f1420a519c447e6a891f51 matching `LIB_MD5`); library rebuilt and
stripped (`v4.9.4` strings present, `v4.9.3` absent, exports intact).

v4.9.5 keeps the v4.9.4 menu behaviour and galaxy branding, and focuses on
the on-device injector: automatic GitHub update checks every 6 hours (with
strictly-newer version check, full bundle hash validation, atomic swap and
command reload), `dlerror()`-based `dlopen` diagnostics with lazy and
`android_dlopen_ext(fd)` fallbacks, pre-attach 32-bit process rejection, and
16 KB-aligned ELF segments. Versions are bumped to 4.9.5 / versionCode 495
across the app, `me.sh` and the library. On the Quest 3S test headset the
end-to-end auto-update from a v4.9.4-labelled script to the v4.9.5 bundle was
verified over a local HTTP feed (update notice, bundle download, script
replacement, reload into `ME Universal Menu v4.9.5`, payload marker
4.9.5:d4705d2b563a196c25c25024a63be10a:1fac4a9ba8a53a4e3b99a9e867495366).
The new stage-1 loader was exercised on a dummy root process: successful
`ME_DLOPEN_OK ... via=dlopen-now` against the real library, and captured
linker `dlerror()` text through all three fallback attempts against a bad
ELF, without the fallback flag error. APK rebuilt and re-signed (v3 signature
verified, versionCode 495 / versionName 4.9.5, embedded
`assets/me-device.zip` md5 6e1a892e9cd25908157602fd2784365b matching
`LIB_MD5`); library rebuilt and stripped (ELF64 AArch64, 16 KB segment
alignment, `v4.9.5` strings present, `v4.9.4` absent, exports `JNI_OnLoad`,
`IIUniversalStart`, `IIUniversalSetAnchorMode`, `IIUniversalIsInitialized`).

After each action the app automatically sends the menu's
`Press Enter to return to the menu` keypress and brings back the main menu.
Closing the app / pressing **0 Exit** ends the root session and stops the
injector menu process.

## What is verified

Verified on Quest 3S (Android 14, SukiSU / KernelSU):

- APK installs and launches; UI renders in the Quest 2D panel.
- Root session starts through `su`, installs/extracts the bundled payload
  from the APK to `/data/local/tmp/me`, and the interactive menu runs.
- Foreground/Unity process detection, known game list, status/logs actions.
- Root launch tries `su`, `/system/bin/su`, `/system/xbin/su`, `/sbin/su`,
  `/debug_ramdisk/su`, and the KernelSU / Magisk paths. Root help explains
  exactly how to grant access if `su` is hidden by a module.
- Stealth engine verified on a dummy root process: maps show
  `/memfd:libart-jit-64.so (deleted)`, threads are `UnityWorker`, `audio`,
  `Work-0`, `codec`, `JobWorker`, helper process is `media.codec`, and all
  agent mappings/threads disappear after the injector is stopped.

**Not yet live-tested through the APK:** the actual two-stage `dlopen` ->
fresh-attach `JNI_OnLoad` injection into a running game. The app runs the
same `me.sh` two-stage flow as the on-device bundle; if an injection fails,
use **l Logs** / `sh /data/local/tmp/me/me.sh logs`.

## Rebuild

```sh
python build.py
```

Output: `dist/ME-Injector.apk` (signed with the standard Android debug
keystore). Requires Android SDK build-tools + a platform `android.jar`, a
JDK, and `../ondevice/me-device.zip`. The build script injects the bundle MD5,
library MD5, Frida engine MD5 and menu version into `BuildConfig`, checks the
bundle against `ondevice/me.sh`, and embeds the bundle as
`assets/me-device.zip`.

The app prepares the payload from the bundled asset by default and only falls
back to the pinned GitHub download if the bundled cache cannot be used.
`u Update payload` in the menu re-downloads from GitHub.

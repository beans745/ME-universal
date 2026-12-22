# ME Injector (Android app)

Standalone root wrapper for **ME Universal Menu v4.8.0** on-device arm64 injector.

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
3. The app extracts the bundled v4.8.0 payload to `/data/local/tmp/me` (first
   run or when the bundle changes, ~40 MB) and opens the interactive injector
   menu in the output panel.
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
5. Go back to the game and press **A on the right controller** to open the
   ME Universal menu.

The bundled payload is verified before it starts: the app checks the payload
MD5, the `me.sh` version and the menu library MD5, and refuses to launch a
stale payload if an update fails. `u Update payload` and `sh me.sh refresh`
now also replace `me.sh` itself from the bundle, so older installs can no
longer get stuck on an old build.

For the in-game **handheld Gorilla Tag-style touch menu** (ON by default),
use the injector's **Handheld menu** toggle before START (or press `h` in the
injector terminal menu / run `sh /data/local/tmp/me/me.sh handheld off` to opt
out), or switch live in-game with the top-bar **HANDHELD ON/OFF** button,
**Main > Handheld Menu (Left Hand)** or **Settings > Menu Position**. In
handheld mode the panel is smaller (50% scale), follows the holding hand and
is pressed directly with the free hand; the ray pointer dot/line and trigger
clicks are hidden while hand touch is available. The injector mode is handed
to the library after `JNI_OnLoad` and applied on the Unity main thread at the
start of the next injection.

v4.8.0 static verification only: the APK/library rebuild, embedded bundle
hash, `me.sh` syntax, loader JS syntax and ELF exports/strings were checked;
no live headset injection or VR play test was performed for the handheld
touch/default change.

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
JDK, and `../ondevice/me-device.zip`. The build script injects the bundle's
MD5 into `BuildConfig` and embeds the bundle as `assets/me-device.zip`.

The app falls back to downloading the same pinned bundle from GitHub if the
bundled asset cannot be read. `u Update payload` in the menu re-downloads
from GitHub.

# ME Injector (Android app)

Standalone root wrapper for **ME Universal Menu v4.1.5** on-device arm64 injector.

`ME-Injector.apk` bundles the arm64 payload (`frida-inject 17.32.1` +
`libIIUniversalMenu.so`) and presents the injector menu in a Quest-friendly
2D panel. No PC, `frida-server`, ADB port forward, or separate download is
needed.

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
2. Open **ME Injector** and press **START — grant root (su)**.
   - Approve the KernelSU / Magisk superuser prompt on your headset.
   - If your setup hides `su` from apps until they are granted (for example
     a su-hiding module), grant ME Injector superuser access in the root
     manager first, then press **START** again.
3. The app extracts the bundled payload to `/data/local/tmp/me` (first run
   only, ~40 MB) and opens the interactive injector menu in the output panel.
4. Open your Unity game first, then inject:
   - **a Auto-inject** — inject the foreground game, or the only running
     Unity game.
   - **p Package** — type any Unity IL2CPP package name and press **Send**.
   - **1–5** — launch/inject the known games (Fearing Gorilla, Gorilla Tag,
     Animal Company, Dumb Fun Sandbox, Kord).
   - Other running Unity IL2CPP apps are listed as numbers; type the number
     in the input box and press **Send**.
   - **s Status**, **l Logs**, **u Update payload**, **r Reload menu**,
     **0 Exit** are also available.
5. Go back to the game and press **A on the right controller** to open the
   ME Universal menu.

After each action the app automatically sends the menu's
`Press Enter to return to the menu` keypress and brings back the main menu.
Closing the app / pressing **0 Exit** ends the root session and stops the
injector menu process.

## What is verified

Verified on Quest 3S (Android 14, KernelSU):

- APK installs and launches; UI renders in the Quest 2D panel.
- Root session starts through `su`, installs/extracts the bundled payload
  from the APK to `/data/local/tmp/me`, and the interactive menu runs.
- Foreground/Unity process detection, known game list, status/logs actions.

**Not yet live-tested:** the actual two-stage `dlopen` -> fresh-attach
`JNI_OnLoad` injection into a running game. The app runs the same `me.sh`
two-stage flow as the on-device bundle; if an injection fails, use
**l Logs** / `sh /data/local/tmp/me/me.sh logs`.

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

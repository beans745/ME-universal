ME Universal Menu v4.9.0 - on-device arm64 injector (rooted Quest / Android)
==============================================================================

This is an on-device alternative to the desktop injector.  The desktop
"Linux" bundle (injectmenu.sh + Linux Frida runtime + adb) is x86_64 and
cannot run natively inside the Quest's arm64 Android shell.

Bundle files (usually installed under /data/local/tmp/me):
  me.sh                  Interactive on-device injector (main program)
  frida-inject           Patched Frida 17.32.1 frida-inject (android-arm64)
                         stealth engine: libart-jit-* agent mapping,
                         generic thread names, media.codec helper alias
                         (md5 1fac4a9ba8a53a4e3b99a9e867495366,
                         85804960 bytes)
  libIIUniversalMenu.so  ME Universal Menu v4.9.0
                         (md5 334f39299556addc0014d590244cf40a,
                         14146552 bytes)
  me_dlopen.js.in        Stage 1 loader: direct dlopen(RTLD_NOW)
  me_onload.js.in        Stage 2 loader: fresh attach calls JNI_OnLoad
  README.txt             This file

Stealth:
  - No Frida server is started and no listening port or ADB forward is used.
    Only two short-lived on-device attaches run, then detach.
  - The patched engine maps the agent as /memfd:libart-jit-64.so instead of
    frida-agent-64.so and uses generic thread names (JobWorker, audio,
    codec, UnityWorker, Work-N).
  - The helper runs through a hardlink named media.codec inside the
    root-only payload directory, so its process name is media.codec.
  - The payload directory is root-only (0700).

Updating the payload:
  - ME-Injector.apk now extracts assets/me-device.zip in Java, verifies the
    bundle MD5 plus the me.sh version, library MD5, Frida MD5 and loader
    files, then the root shell copies the verified files into this
    directory and publishes fresh .bundle.md5/.menu.version/.payload.ok
    markers.  Existing Quest installs therefore update without needing
    unzip, busybox or GitHub access.
  - `sh me.sh refresh` (or menu option `u`) still downloads the latest
    bundle over the network, validates the staged version, sizes and
    hashes, drops the payload sentinel before replacing files, atomically
    replaces me.sh itself and re-verifies the installed files before
    publishing markers.  It rejects older bundles so a stale zip cannot
    downgrade the injector.
  - `sh me.sh status` shows the active menu version.

Handheld menu toggle (injector + in-game):
  - Default: handheld left-hand touch mode (mode 3) is ON when no saved
    preference exists. Press `h` in this injector menu (or run
    `sh me.sh handheld [on|off|left|right]`), or use the Handheld menu
    toggle in ME-Injector.apk. The setting is saved in `.anchor_mode`
    and a saved value (including 0 = world lock) is preserved. Missing
    or invalid `.anchor_mode` defaults to 3; `ME_HANDHELD=1` forces 3,
    `ME_HANDHELD=0` opts out, and `ME_ANCHOR_MODE=0..4` overrides.
  - In-game: the top-bar HANDHELD ON/OFF button switches handheld touch
    mode (mode 3) and world lock (mode 0) live. Main > "Handheld Menu
    (Left Hand)" and Settings > "Menu Position" expose the same setting
    plus Handheld (Right Hand), On Left/Right Hand and World Lock.
  - Handheld touch: the panel follows the holding hand at 50% of the
    floating panel scale and is pressed directly with the free hand
    (no ray pointer, dot or line). Touch a row to select; hold and move
    along a slider to drag. The in-panel keyboard also accepts touch.
    If no free-hand transform can be found, the old ray pointer remains
    as a fallback.

The two-stage load matches the desktop injector: stage 1 calls
dlopen(RTLD_NOW) in a short-lived attach and detaches; after a pause,
stage 2 attaches again in a fresh session and calls JNI_OnLoad with the
existing JavaVM.  This avoids the Module.load() loader-thread crash on
Unity IL2CPP games.  Before either stage runs, the scripts patch the
agent's cached Android API level (read from ro.build.version.sdk) so
Android 14+ does not report API level 0 through the legacy property API.

Run (from a root shell on the Quest, with your Unity game already open):
  sh /data/local/tmp/me/me.sh

If you are not root yet, me.sh tries su and the common KernelSU / Magisk
su paths.  Grant your terminal/shell app superuser access in SukiSU,
KernelSU, or Magisk.  If su is hidden from apps until they are granted
(for example by the ReBalance SU Hider module), disable that module
temporarily or add the app to the root manager's allowlist first.

The menu auto-detects the foreground app and every running 64-bit Unity
IL2CPP process.  Press:
  a  Auto-detect the foreground / running Unity game and inject it
  1-5  Pick a known game (it is launched if installed but not running)
  6+  Pick another running Unity IL2CPP app (auto-detected)
  p  Inject by package name (any supported 64-bit Unity IL2CPP package)
  s  Status
  l  Logs
  u  Re-download / refresh the payload bundle
  h  Toggle handheld menu for the next injection
  0  Exit

Known-game shortcuts (also launch the game if needed):
  fearing   Fearing Gorilla      com.TH3GangGames.FearingGorillaVR
  gorilla   Gorilla Tag          com.AnotherAxiom.GorillaTag
  animal    Animal Company       woosterGames.animalCompany
  dumb      Dumb Fun Sandbox     com.UniversalProductions.Gameoftheyear
  kord      Kord                 com.pangames.kord

TDiB (com.jittles.thedayitbegan) is intentionally blocked everywhere.
No PC, frida-server or ADB port forward is needed once this bundle is on
the device.

Inside the injector, the library is deployed to:
  /data/user/<user>/<package>/files/libIIUniversalMenu.so
with the app's UID, mode 755 and the app data SELinux label.

Once injected, go back to the game and press A on the right controller
to open the menu.  Never inject a second library into a process that
already has libIIUniversalMenu.so mapped; restart the game instead.

Logs:
  /data/local/tmp/me/last_inject.log
  logcat -d | grep -i -E 'UniversalMenu|IIUniversalMenu|ME universal' | tail -n 40

WARNING: Use private/offline lobbies only.  Modding online games can get
your account banned.

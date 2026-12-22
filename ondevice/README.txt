ME Universal Menu v4.9.5 - on-device arm64 injector (rooted Quest / Android)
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
  libIIUniversalMenu.so  ME Universal Menu v4.9.5
                         (md5 d4705d2b563a196c25c25024a63be10a,
                         14154544 bytes; 16 KB segment-aligned)
  me_dlopen.js.in        Stage 1 loader: dlopen with dlerror diagnostics,
                         lazy-binding and android_dlopen_ext(fd) fallback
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
  - Automatic update check (v4.9.5): whenever me.sh prepares the payload it
    probes the tiny `ondevice/me.sh` on GitHub `main` at most once every
    6 hours (21600 s), with a short timeout so offline headsets do not stall.
    Only a strictly newer version triggers a full bundle download; the
    bundle is validated exactly like `refresh`, installed atomically, and
    the current command is reloaded automatically.  Any failure is silent
    and keeps the installed payload.  `ME_AUTO_UPDATE=0` disables the check;
    `ME_UPDATE_INTERVAL=<seconds>` changes the interval; `sh me.sh refresh`
    forces an immediate check/download.
  - The app bootstrap and me.sh both stop stale interactive `sh .../me.sh`
    sessions (left behind by an older app install) before swapping the
    payload or injecting, so an old session cannot deploy a stale
    payload.  Injection also re-verifies the staged payload
    library md5 and the deployed library md5 in the game's files
    directory before running the loaders.
  - `sh me.sh status` shows the active menu version.
  - Injector branding (v4.9.4+): ME-Injector.apk uses the galaxy "ME"
    logo for its launcher icon and in the app header.
  - 64-bit / ELF validation (v4.9.5): me.sh checks the target process class
    before attaching and rejects 32-bit (armeabi-v7a) apps with a clear
    message; status/menus mark running 32-bit Unity apps as
    `[32-bit unsupported]`. Menu payload behaviour is unchanged from
    v4.9.4.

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
  - Handheld touch (v4.9.3 click stabilisation, on top of the v4.9.2 anchor
    fix): the panel floats screen-parallel in front of your face at a
    comfortable reachable distance, follows the holding hand inside a clamped
    view box so it never ends up as an edge-on tray under the chin when the
    holding hand is low, and is pressed directly with the free hand's gorilla
    index fingertip (the live visual fingertip end bone). A small visible
    ball marks the exact click point and tints on hover/press.
      * While the free fingertip is near or pressing the panel its world pose
        is frozen, so holding-hand tremble cannot slide controls out from
        under your finger mid-tap. Otherwise the follow motion is low-pass
        filtered in camera-local space (head turns still track instantly).
        Moving the holding hand by more than 14 cm repositions the panel.
      * Hit testing uses the eye ray through the fingertip, so the hover
        highlight stays under the visible ball exactly where it covers the
        panel; at contact the two coincide.
      * A press latches and fires once on the control under the fingertip;
        if the press starts in a gap or slightly off a control, sliding onto
        a control while still pressed activates it, and one press can never
        fire twice.
      * Press on the front of the panel (~3 cm before the face); once down
        it stays latched even if the finger pushes deep through the panel,
        so pulling back out cannot double-click. Release needs pulling back
        ~6 cm in front (hysteresis), and a fingertip behind the panel is
        blocked from starting a press until pulled back out in front.
    Touch a row to select; hold and move along a slider to drag. The
    in-panel keyboard accepts the same fingertip touch. If no fingertip
    can be found, the tracked hand transform and then the ray pointer are
    used as fallbacks.
  - Menu toggle: press Y on the LEFT controller to open/close (desktop:
    Y key, F1 or right mouse).
  - Search: tap SEARCH, type with the on-panel keyboard, press DONE; results
    are paged/searchable and BACK/HOME or a category tab exits search.

The two-stage load matches the desktop injector: stage 1 calls
dlopen(RTLD_NOW) in a short-lived attach and detaches; after a pause,
stage 2 attaches again in a fresh session and calls JNI_OnLoad with the
existing JavaVM.  This avoids the Module.load() loader-thread crash on
Unity IL2CPP games.  Before either stage runs, the scripts patch the
agent's cached Android API level (read from ro.build.version.sdk) so
Android 14+ does not report API level 0 through the legacy property API.

Stage 1 dlopen diagnostics (v4.9.5):
  - If dlopen fails, the loader reads `dlerror()` and logs the real linker
    reason instead of the old generic `dlopen returned NULL` message.
  - It first checks the target process ELF class (rejecting 32-bit with an
    explicit message) and the deployed library ELF class/machine, then
    tries RTLD_NOW, RTLD_LAZY, and finally android_dlopen_ext() with an
    already-open read-only fd (ANDROID_DLEXT_USE_LIBRARY_FD), so path,
    namespace or lazy-symbol quirks can still succeed.
  - The deployed library is copied into the app's own files/ directory with
    the app UID, mode 755 and the SELinux label taken from the app's
    existing data directory (`/data/user/<user>/<package>`), then its MD5
    is re-verified before stage 1 runs.
  - The library ELF is linked with 16 KB segment alignment for Android 15+
    devices using 16 KB memory pages.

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

Known-game shortcuts (also launch the game if needed; cold starts are
waited on for up to 90 seconds before giving up):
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

Once injected, go back to the game and press Y on the left controller
to open the menu.  Never inject a second library into a process that
already has libIIUniversalMenu.so mapped; restart the game instead.

Logs:
  /data/local/tmp/me/last_inject.log
  logcat -d | grep -i -E 'UniversalMenu|IIUniversalMenu|ME universal' | tail -n 40

WARNING: Use private/offline lobbies only.  Modding online games can get
your account banned.

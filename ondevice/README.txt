ME Universal Menu v5.1.3 - on-device arm64 injector (rooted Quest / Android)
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
  libIIUniversalMenu.so  ME Universal Menu v5.1.3
                         (md5 75574f9d5ed265cbff598b2985648f91,
                         14948040 bytes; 16 KB segment-aligned)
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
  - Server-synced cosmetics + try-on rooms (v5.0.0 / v5.1.0 / v5.1.1 / v5.1.2 / v5.1.3):
      * Cosmetics tab -> Online Sync: the menu adds equipped items to the
        local allow-list and calls CosmeticsController.UpdateWornCosmetics(true)
        so the packed cosmetic set is sent to the private lobby with
        RPC_UpdateCosmeticsWithTryonPacked.  Auto Resync re-adds menu-granted
        ids after Gorilla Tag's PlayFab inventory callback clears them and
        re-sends when your outfit, rig or allow-list changes.  ME-to-ME Display
        lets other ME users' clients render your ME-synced cosmetics by adding
        the ids they receive to that remote rig's _temporaryCosmetics set.
        Vanilla clients still block unowned items via VRRig.IsItemAllowed;
        permanent server-side unlocks are out of scope.  GT 1.1.155: use a
        private lobby and a secondary account (account-ban risk).
      * v5.1.0 Try-On Room Sync (default ON): while your rig has
        VRRig.inTryOnRoom=true (inside a map try-on zone set by
        CosmeticTryOnNotifier TRY_ON / CosmeticBoundaryTrigger), the menu
        mirrors currentWornSet into CosmeticsController.tryOnSet with
        CosmeticSet.CopyItems and calls UpdateWornCosmetics(true) so the RPC
        carries both sets.  Unmodified clients merge tryOnSet over cosmeticSet
        while the rig is in the zone and VRRig.IsItemAllowed accepts any item
        with CosmeticItem.canTryOn=true even when they do not own it.  A
        tryOnSet populated by the game's own try-on UI is preserved; leaving
        the zone clears it as usual.  Try-On Status reports zone state.  The
        vector is confirmed from the GT 1.1.155 libil2cpp disassembly; live GT
        try-on verification is still pending (see root README.txt).
      * v5.1.3 handheld touch-point forward offset:
          - The visible handheld touch ball and click point are nudged 6 cm
            forward along the camera view direction from the rig/tracked hand
            transform, so the ball floats just in front of the hand mesh instead
            of sitting inside the hand.  The eye-ray hover test and press
            thresholds use the same offset point, so hover, clicks and the ball
            stay aligned.
          - Built offline while the test Quest 3S (10.0.0.49:5555) was offline;
            static checks only (lib version 50103 / 0xc3b7, 16 KB LOAD align
            0x4000, v5.1.3 strings present / v5.1.2 absent, APK v3 signed,
            embedded bundle matches).  Live in-headset click verification is
            pending the next headset session.
      * v5.1.2 UI/sound, hand-click, ESP and noclip rebuild:
          - Fresh-start UI: EnsureUI waits for a short warmup and available
            player/camera, Canvas.worldCamera rebinds to the live main camera, the
            UI font is pinned, and first-open/delayed self-heal passes rebuild
            text/image lists, material state and CanvasRenderer state.  UI sound
            init now retries with a plain empty GameObject +
            AddComponent(AudioSource), pins its GameObject/AudioSource/clips with
            GC handles and DontDestroyOnLoad, and rebuilds all 16/16 clips cleanly
            after scene transitions.
          - Handheld touch click point now follows the free gorilla hand transform
            from the local rig (VRRig.rightHandTransform / leftHandTransform, for
            example CenterHand) instead of the index fingertip.  The visible ball
            and hit testing both use that hand point; the tracked hand transform
            and ray pointer remain fallbacks.
          - ESP rebuilt for stability and performance: raw material builders with
            one owned GC pin per bucket material, pinned target/renderer/array
            handles checked with IsAlivePinned, unchecked transform/material writes
            on pinned pools, cached tag labels, 30 Hz overlay writes, lighter
            hierarchy walks (360 transforms / 48 renderers) and full cleanup of
            pools, materials, arrays and pins.
          - Noclip rebuilt: bounded local-hierarchy BFS over active transforms only
            (no FindObjectsOfType, no per-component parent walks), collects every
            Collider on each transform via GetComponents<Collider> (covers
            multi-collider hand controllers), pins each collected collider /
            CharacterController / Rigidbody with a GC handle while engaged,
            re-applies at 10 Hz, rescans at 0.5 s, and restores all prior
            enabled / detectCollisions / overlapRecovery states and frees every pin
            on release or disable.  Caps 1500 transforms total / 1200 per root cover
            the full active Gorilla Tag local player + VRRig subtrees.
          - Live verification (Quest 3S, Gorilla Tag 1.1.155, private/offline,
            fresh process pid 25587): payload loaded via me.sh with version=50102
            and all stale lib copies swept; 61 active IIUni menu Text components
            (60 with generated vertices, 2752 vertices); UI sfx 16/16 clips and
            open/close PlayOneShot ii_sfx_1 / ii_sfx_0; pointer-to-CenterHand
            distance 0.00004 m; ESP tag/tracer/marker ON/OFF clean (solo FPS
            73-77 on / 78-82 off); noclip scan roots=3 visited=729 cols=27 cc=0
            rbs=5 disabled all 19 enabled active colliders (8 already disabled,
            including both colliders on each multi-collider hand controller) and
            restored 27/27 with 0 mismatches; FPS 80-84; no crash.
      * v5.1.1 ESP / performance / crash-hardening rework:
          - ESP target scan: known games walk each rig hierarchy once (bounded)
            and keep targets/GC pins between scans (0.6 s cadence, staggered 6 s
            renderer refresh) instead of a scene-wide Renderer scan every 0.35 s;
            generic unknown-game mode keeps the scene scan but is opt-in.
          - ESP chams: renderer sharedMaterials are captured once per targeted
            renderer and material swaps only run when targets/materials change;
            bucket colours update at ~15 Hz via cached material color properties.
          - Overlay pools (markers/tracers/tags): pool objects are moved to
            DontDestroyOnLoad and pin their transforms/materials; per-frame updates
            skip unchanged positions, scales, colours, labels and widths, and tag
            rotation/scale use one cached camera read per frame.
          - General runtime: /proc/self/maps address checks binary-search the
            mappings; FindField caches field lookups; Time.deltaTime hooks are gated
            by a native clock + per-thread IL2CPP attachment cache; the generic
            aim-hand full-scene fallback is throttled in known games.
          - Crash hardening: UI root, canvas and every UI GameObject/Text/Image/
            RectTransform are pinned with GC handles, the UI root uses
            DontDestroyOnLoad, and RefreshLayout recreates cleanly if the root is
            lost.  Fixed the Gorilla Tag 1.1.155 menu-open crash in SetActive.
      * ESP / player tags 2.0 (pooled TextMesh name / distance labels with mode,
        color, scale and range settings), Net prefab browser + 3 spawn presets,
        3 mod profiles + Favorites / Recent sub-tabs, 42 themes and 10 UI sound
        packs.  Crash-hardening pass across movement / world / game mods.
      * Settings, favorites, recents, profiles and net presets persist in the
        host app's private files dir: files/UniversalMenu/store.cfg.
  - Lethal Ape support (v4.9.7): Lethal Ape (com.Karma.LethalApe, Unity
    6000.2) obfuscates its IL2CPP runtime exports in libil2cpp.so: its 241
    standard il2cpp_* exports are replaced by per-build random names (in
    the same order), so the stock lookup failed in InitApi and JNI_OnLoad
    returned -1.  libIIUniversalMenu.so now recognizes that build (guarded
    by distinctive exports KNriIila_Lx / hvMopbxYmtN / CMFnVNlciHZ /
    oEtffAHcpCZ) and resolves its required/optional runtime symbols from
    an explicit 56-entry ordinal-matched table.  Use `sh me.sh lethal` or
    `sh me.sh lethalape`, menu option `6`, or the ME-Injector "6 Lethal
    Ape" button.  me.sh also reports a specific hint if a future game build
    still fails JNI_OnLoad with hidden/renamed IL2CPP exports.
  - Stale library sweep and version guard (v4.9.6):
      * On startup, injection and refresh, me.sh scans all users' app data
        (/data/user/*/*/files, cache/bundled-payload, code_cache, no_backup),
        /data/data, /data/local/tmp and /data/media through init's mount
        namespace (/proc/1/root), and atomically replaces every stale
        libIIUniversalMenu*.so with the verified v5.1.3 library.  Owner,
        group, mode and the directory's SELinux label are preserved, the
        replacement is MD5-verified, and TDiB
        (com.jittles.thedayitbegan, and *tdib* backups) is always skipped.
        A `.libsweep` marker (version:lib md5) makes this a one-time cost per
        menu update.  This fixes old copies surviving under secondary users
        (for example user 10) or old app caches after an injector update.
      * The target library is deployed through the game process's own root
        (/proc/<pid>/root/data/user/<user>/<package>/files), so a root shell
        trapped in the injector app's private mount namespace can no longer
        write a shadow /data/user/<n> copy that the game never sees.  The
        deployed MD5 is re-verified and the mapped inode(s) in
        /proc/<pid>/maps must equal the deployed inode after dlopen and
        after the stability wait.
      * The library exports IIUniversalMenuVersion() returning 50103.
        Stage 1 checks it after dlopen (and rejects an already-mapped older
        library) and logs `ME_DLOPEN_OK ... version=50103`.  Stage 2 checks it
        before JNI_OnLoad and logs `ME_LIB_VERSION 50103`; stale libraries
        log `ME_ONLOAD_ERR stale libIIUniversalMenu.so ...` and are not
        loaded.  me.sh requires the version marker plus `ME_INIT 1` and
        writes a per-process `.loaded.<pid>` marker
        (version:md5:inode:starttime), so status no longer depends on logcat
        rotation.  Status/menus show `MENU LOADED v5.1.3`,
        `MAPPED v5.1.3 (not verified)` or `STALE OLD LIB MAPPED - restart game`.
  - Fast startup fix (v4.9.6): stale-session cleanup now runs a single
    `ps -A -o PID,ARGS | awk` pass instead of looping /proc/[0-9]* with
    tr/sed per process (which forked thousands of processes, adding tens of
    seconds to minutes to each app START and sometimes hanging forever on a
    racing /proc/<pid>/cmdline read).  The library sweep is skipped once
    `.libsweep` matches the current version/hash, and the app reuses its
    `.verified` cache marker (bundle md5 + sizes + lib/frida md5 tuple)
    instead of re-hashing ~100 MB every time it opens; full hashes are still verified
    when extracting, installing or refreshing, and the library hash is
    checked before every injection.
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
  - Handheld touch (v5.1.3 forward-offset ball, on top of the v5.1.2
    hand-point revision of the v4.9.3 click stabilisation): the panel floats
    screen-parallel in front of your face at a comfortable reachable distance,
    follows the holding hand inside a clamped view box so it never ends up as
    an edge-on tray under the chin when the holding hand is low, and is pressed
    directly with the free hand's visible gorilla hand transform from the local
    rig (VRRig.rightHandTransform / VRRig.leftHandTransform, e.g. CenterHand)
    instead of the index fingertip bone. The small visible ball marks the hand
    click point and tints on hover/press; in v5.1.3 the ball/click point floats
    6 cm forward along the view direction from the hand transform so it sits in
    front of the hand mesh instead of inside the hand.
      * While the free hand is near or pressing the panel its world pose is
        frozen, so holding-hand tremble cannot slide controls out from under
        your hand mid-tap. Otherwise the follow motion is low-pass filtered
        in camera-local space (head turns still track instantly). Moving the
        holding hand by more than 14 cm repositions the panel.
      * Hit testing uses the eye ray through the hand point, so the hover
        highlight stays under the visible ball exactly where it covers the
        panel; at contact the two coincide.
      * A press latches and fires once on the control under the hand point;
        if the press starts in a gap or slightly off a control, sliding onto
        a control while still pressed activates it, and one press can never
        fire twice.
      * Press on the front of the panel (~3 cm before the face); once down it
        stays latched even if the hand pushes deep through the panel, so
        pulling back out cannot double-click. Release needs pulling back
        ~6 cm in front (hysteresis), and a hand point behind the panel is
        blocked from starting a press until pulled back out in front.
    Touch a row to select; hold and move along a slider to drag. The
    in-panel keyboard accepts the same hand-point touch. If no rig hand
    transform can be resolved, the tracked hand transform and then the ray
    pointer are used as fallbacks.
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
  - Since v4.9.6 it also verifies IIUniversalMenuVersion() == 40907 after
    every load attempt (and for an already-mapped library), logging
    `ME_DLOPEN_OK ... version=50000` or `ME_DLOPEN_ERR stale ...` and
    stopping instead of reporting a stale library as loaded.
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
  1-6  Pick a known game (it is launched if installed but not running)
  7+   Pick another running Unity IL2CPP app (auto-detected)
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
  lethal    Lethal Ape           com.Karma.LethalApe

TDiB (com.jittles.thedayitbegan) is intentionally blocked everywhere.
No PC, frida-server or ADB port forward is needed once this bundle is on
the device.

Inside the injector, the library is deployed (through the target process's
/proc/<pid>/root namespace) to:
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

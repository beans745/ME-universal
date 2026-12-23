ME universal Menu - Portable Folder
===================================

Auto-connect the headset (Windows & Linux)
------------------------------------------
  ConnectHeadset.bat        (Windows)
  ./connect_headset.sh      (Linux)

  Run this first if ADB is not connected yet. It tries, in order:
    1. USB cable (already-authorized devices; waits briefly for the
       "Allow USB debugging" prompt if the headset is unauthorized).
    2. Saved wireless IP in headset_ip.txt.
    3. mDNS discovery of wireless ADB services on the local network.
    4. A quick scan of your local network for wireless ADB (port 5555).
    5. Asks you to type the headset IP if nothing was found.

  You can also pass the IP directly:
    ConnectHeadset.bat 10.0.0.49:5555
    ./connect_headset.sh 192.168.1.50

  For Wi-Fi, wireless ADB must be enabled on the headset at least once
  (connect USB, then run: platform-tools\adb.exe tcpip 5555), and the PC
  and headset must be on the same network. The IP that worked is saved to
  headset_ip.txt for next time; delete that file to clear it.

Quick start (Windows)
---------------------
  1. Connect the headset with USB debugging enabled (USB or wireless ADB).
     If needed, run ConnectHeadset.bat to auto-connect.
  2. Double-click InjectMenu.bat.
     - The interactive menu shows a colored logo, live device/foreground and
       stealth status, the game list (with running indicators) and tools:
       Auto-detect, Current foreground app, Inject any package, Process viewer,
       Device/game status, Logs, Clean up legacy Frida server & port forward,
       Exit.
     - Pick a game number (1-6) or a tool number. The injector deploys
       libIIUniversalMenu.so and runs the patched stealth engine over ADB for
       two short attaches (direct dlopen, then a fresh attach calling
       JNI_OnLoad); it does not restart a game that is already running.
     - No Frida server, listening port or ADB port forward is started. The
       first run extracts the bundled patched engine from ondevice\me-device.zip
       into %LOCALAPPDATA%\MEUniversal\frida-inject-17.32.1-android-arm64\
       (about 86 MB) and uploads it once to /data/local/tmp/me (root-only).
       Later runs reuse the cache and start immediately. The portable folder
       itself is never modified at runtime.
     - Stealth: the in-target agent maps as /memfd:libart-jit-64.so instead of
       frida-agent-64.so, its threads use generic names (JobWorker, audio,
       codec, UnityWorker, Work-N), and the helper runs through a hardlink
       named media.codec. Both attaches detach when the stage finishes; no
       Frida server or port remains after injection.
  3. In the game, press Y on the left controller to open the menu.
     - Every menu section now has sub-tabs along the top of the mod list to
       group its mods (for example "Net Prefabs" under Server); L-Stick
       switches tabs, R-Stick scrolls pages. The SEARCH button sits in the top
       bar and opens the on-panel keyboard. The Trolling tab (#12) is after
       the game tab and contains remote-player pranks; HOME / BACK buttons sit
       bottom-left above the status card (see the version sections below).
     - The Net Prefab scanner and spawner now live in Server > Net Prefabs.
       Spawning is for PRIVATE LOBBIES ONLY (account-ban risk).
  4. Stealth injection leaves no server or forward to stop. If an older
     injector version left a legacy Frida server or port forward behind, choose
     "Clean up legacy Frida server & port forward" in the menu (or run
     "InjectMenu.bat stop"). It only targets kworker/frida-server and the old
     tcp:27043 forward; a hidden "sensorhub" server and its existing port
     forward are never killed/removed.
  5. Process viewer: choose "Process viewer" in the menu, or run
     "InjectMenu.bat procs" (add "all" to include non-app processes). It reads
     the device process list over ADB ps, tags the foreground app, supported
     games and processes with the menu loaded, and reports any legacy server
     process still present.
  6. If something fails, run "InjectMenu.bat logs 40" to print recent
     UniversalMenu logcat lines, or "InjectMenu.bat check" to test Python, ADB,
     the bundled stealth engine and the optional legacy Frida runtime without a
     headset.

Quick start (Linux)
-------------------
  1. Connect the headset with USB debugging enabled (USB or wireless ADB).
     For USB on Debian/Ubuntu you may need the udev rules from
     "android-sdk-platform-tools-common"; wireless ADB needs no udev rules.
  2. chmod +x injectmenu.sh connect_headset.sh   (if the copy lost exec bits)
  3. ./connect_headset.sh     (if ADB is not connected yet)
  4. ./injectmenu.sh
     - Same interactive menu and options as Windows (games 1-6, then Auto,
       Current, Any, Process viewer, Status, Logs, Clean up legacy server,
       Exit).
     - The first run unpacks the bundled stealth inject engine into
       ~/.cache/me-universal (override with ME_CACHE_DIR). No Frida server or
       port is used.
  5. In the game, press Y on the left controller to open the menu.
  6. No server cleanup is needed after stealth injection. If an older version
     left a legacy server/forward behind, run "./injectmenu.sh stop" once.

  CLI examples (both platforms):
     InjectMenu.bat status          ./injectmenu.sh status
     InjectMenu.bat auto            ./injectmenu.sh auto
     InjectMenu.bat gt              ./injectmenu.sh gt
     InjectMenu.bat any com.x.y     ./injectmenu.sh any com.x.y
     InjectMenu.bat procs           ./injectmenu.sh procs
     InjectMenu.bat procs all       ./injectmenu.sh procs all
     InjectMenu.bat stop            ./injectmenu.sh stop
     InjectMenu.bat logs 40         ./injectmenu.sh logs 40
     InjectMenu.bat check           ./injectmenu.sh check
     InjectMenu.bat version         ./injectmenu.sh version

  Handheld menu toggle (injector):
     - In the interactive injector menu press h to toggle the handheld
       menu (left-hand Gorilla Tag-style panel) for the next fresh
       injection; "status" shows the current toggle state.  You can also
       start the desktop injector with ME_HANDHELD=1.
     - On-device: ME-Injector.apk has a "Handheld menu" toggle (saved
       across restarts), and me.sh accepts "handheld [on|off|left|right]"
       or the menu's h option.  The mode is saved in /data/local/tmp/me/
       .anchor_mode and passed to the library through the stage-2 loader.

  Injector terminal UI:
     - ANSI colors and Unicode logo/boxes are enabled automatically on a
       color terminal (UTF-8 output + Windows VT mode on). For plain output
       set NO_COLOR=1 or ME_PLAIN=1; set ME_NO_CLEAR=1 to keep the scrollback
       when the interactive menu redraws; FORCE_COLOR=1 forces color when
       stdout is redirected.
     - "status" now reports the stealth engine state (installed/stale/not
       uploaded yet) and any legacy Frida server or port forward left by an
       older injector version.

  WARNING: Use private lobbies only. Modding online games can get your
  account banned - use a secondary account where possible.

ME universal v5.1.3 "Handheld touch ball moved forward off the hand"
-------------------------------------------------------------------------------------------
  - Handheld touch point forward offset (Gorilla Tag and fallback hands):
      * HandTouchLocal now nudges the visible touch ball / click point 6 cm
        forward along the main camera view direction from the rig hand transform
        (VRRig.rightHandTransform / leftHandTransform, e.g. CenterHand) or the
        tracked hand transform fallback, so the ball floats just in front of the
        hand mesh instead of sitting inside the hand.  The eye-ray hover test and
        panel press thresholds use the same offset point, so hover highlights,
        clicks and the visible ball stay aligned.  The offset is only applied
        while the main camera is alive; if no camera is available the old
        hand-position point is kept.
  - Offline verification (the test Quest 3S 10.0.0.49:5555 was offline at build
    time: ADB connect timed out and the device showed offline):
      * Library rebuilt and stripped (ELF64 AArch64, 16 KB LOAD alignment 0x4000;
        exports JNI_OnLoad, IIUniversalStart, IIUniversalSetAnchorMode,
        IIUniversalIsInitialized and IIUniversalMenuVersion returning 50103
        (0xc3b7); v5.1.3 strings present, v5.1.2 absent; handheld click point: rig
        strings present; me.sh VERSION 5.1.3 / LIB_VERSION_CODE 50103 /
        LIB_MD5 / LIB_SIZE updated).
      * APK rebuilt and re-signed (APK Signature Scheme v3 verified, versionCode
        513 / versionName 5.1.3, embedded assets/me-device.zip md5
        51f6134cbbb9af517b463e5d8564ddba matching local bundle).
      * Pending live verification: headset reconnect/payload deploy, visual check
        of the forward-offset ball in headset, and GT click test.  All v5.1.2
        live-verified behavior (UI text/sfx, ESP, noclip, restore, FPS) is
        carried forward unchanged.
  - Bundle/versions updated to v5.1.3 (versionCode 513 / library version 50103):
      * ME-Injector.apk v5.1.3 (versionCode 513 / versionName 5.1.3), md5
        b7fad7ff659f0af1dbb719657b61633c (40411489 bytes), sha256
        a6f16e880194e64a51164b19ff7b70b2f0560184ff5518da8f7d9e007189a21d.
      * ondevice/me-device.zip md5 51f6134cbbb9af517b463e5d8564ddba
        (40227230 bytes), sha256
        ef0a758954db97c5d490ef0082302558c90e04aa9eb07f67cfdabd5dc2c7d81e
        (me.sh inside md5 748d24757cbb57823618d254d600d709, 55948 bytes;
        README.txt inside md5 87a54890c8dc0b192f2f4428b275a0c6, 22396 bytes).
      * libIIUniversalMenu.so v5.1.3 md5
        75574f9d5ed265cbff598b2985648f91 (14948040 bytes), sha256
        1cb26e9e5078ab9f5612112a3e0f7f9925958e8fcd371c57d1b2ef90281925d7.
        Patched frida-inject unchanged at md5
        1fac4a9ba8a53a4e3b99a9e867495366 (85804960 bytes).
      * v5.1.2 UI/sound/hand-click/ESP/noclip rebuild and earlier releases are
        carried forward unchanged.

ME universal v5.1.2 "UI text/sound restore, hand-point clicks, ESP + noclip rebuild"
-------------------------------------------------------------------------------------------
  - Fresh-start UI text + UI sounds:
      * EnsureUI waits for a short warmup and an available player/camera, rebinds
        Canvas.worldCamera to the live main camera, pins the UI font, and runs the
        first-open pass plus two delayed self-heal passes that rebuild text/image
        lists, material state and CanvasRenderer state.
      * UI sound init no longer latches on an early boot failure: it uses a plain
        empty GameObject + AddComponent(AudioSource), pins the
        GameObject/AudioSource/all clips with GC handles and DontDestroyOnLoad,
        retries until all 16/16 synthesized clips are built, and rebuilds cleanly
        after scene transitions.
  - Handheld touch click point (Gorilla Tag):
      * Handheld mode (left-hand panel) now uses the free gorilla hand transform
        from the local rig (VRRig.rightHandTransform / leftHandTransform, for
        example CenterHand) instead of the finger/index-tip bone.  The visible ball
        and hit-testing both use that hand point, so clicks no longer glitch when
        the finger tip pose is off.  The tracked hand transform and ray pointer
        remain fallbacks; the in-panel keyboard and search use the same point.
  - ESP rebuild (Visuals > ESP / Tracers / Tags / Include Self):
      * Raw material builders with one owned GC pin per bucket material, pinned
        target/renderer/array handles checked with IsAlivePinned, unchecked
        transform/material writes on pinned pools, cached tag labels, 30 Hz
        overlay writes, lighter bounded hierarchy walks (360 transforms / 48
        renderers) and full cleanup of pools, materials, arrays and pins.
      * Live solo check: ESP (include self), tracers and player tags ON produced
        active IIUni_EspTag ("WONTON  [1m]"), IIUni_Tracer and IIUni_EspMarker
        with rendEnabled=1; toggling all four OFF was clean, no crash; FPS
        73-77 with ESP on and 78-82 after turning it off.
  - Noclip rebuild (Movement > Noclip):
      * Bounded local-hierarchy BFS starting from Gorilla Tag roots (GTPlayer,
        Main Camera, local VRRig), active transforms only (inactive subtrees are
        skipped), no FindObjectsOfType and no per-component parent walks.
      * Every Collider on a transform is collected via GetComponents<Collider>
        (first GetComponent<Collider>, then GetComponents on hits copying up to 16
        pointers to a stack array), so multi-collider hand controllers are fully
        covered.  Colliders classified as CharacterController vs Collider, all
        added; raw-pointer dedupe runs before IsAlive.  Every collected collider /
        CharacterController / Rigidbody is pinned with a GC handle while engaged.
      * Re-applies at 10 Hz, rescans at 0.5 s, and restores every prior enabled /
        detectCollisions / overlapRecovery state and frees every pin on release or
        disable.  Caps raised to 1500 transforms total / 1200 per root (GT local
        VRRig subtree alone is ~902 transforms, ~673 active); GT has no
        CharacterControllers, so cc=0 is expected.
      * Live fresh-process check (pid 25587): noclip scan logged roots=3
        visited=729 cols=27 cc=0 rbs=5.  An independent active-only BFS probe
        reproduced visited=729 / 581 active GOs / 27 colliders (19 enabled, 8
        already disabled including both colliders on each RightHand Controller and
        LeftHand Controller GO).  After NoclipScan all 19 enabled colliders were
        disabled, 0 still enabled; NoclipRestore restored 27/27 with 0 mismatches;
        FPS 80-84; no crash.  Toggling noclip ON/OFF via the web API logged clean
        enable/disable without crashing.
  - Live verification on Quest 3S (Gorilla Tag 1.1.155, private/offline lobby,
    fresh process pid 25587 injected with me.sh):
      * Payload marker 5.1.2:1ec6a11a7c016929e3b38d9f3f393ac3:1fac4a9ba8a53a4e3b99a9e867495366;
        .loaded.25587 marker 5.1.2:1ec6a11a7c016929e3b38d9f3f393ac3:4686847:766852;
        logs: ME_DLOPEN_OK base=0x7040875000 size=15704064 via=dlopen-now
        version=50102, ME_LIB_VERSION 50102, ME_ANCHOR req=3 ret=3 state=ok,
        ME_INIT 1, ME_ONLOAD_OK ret=65542.  The library sweep replaced stale copies
        while leaving TDiB and dev.vrfrida untouched.
      * UI: 61 active IIUni Text components (60 with generated vertices, 2752
        total vertices; samples: Cosmetics, CONTROLS..., Mod Count, Touch a
        category..., Panic Button (Reset+Close), BACK, X, Recenter Menu) and 61
        with text generator chars; ui sfx init logged clips=16/16
        src=0x6fe7eb1120 go=0x6fe7eb1160 ddol=1 rooted=1; closing/opening the menu
        triggered PlayOneShot ii_sfx_1 and ii_sfx_0.
      * Hand click point: IIUni_Pointer activeSelf=1 at
        (-68.7859, 11.4841, -83.2340) equal to CenterHand at the same position;
        pointer-to-hand distance 0.00004 m.
      * ESP: see above (solo only; remote-player cham validation needs a second
        player and remains pending).
  - Pending / limits:
      * Remote-player ESP cham validation still needs an active lobby with a
        second player; physical in-headset hand-click testing and live Gorilla
        Tag try-on zone sync validation remain pending.  Permanent server-side
        cosmetic unlocks are out of scope.  Gorilla Tag 1.1.155 ban risk remains:
        use private/offline lobbies and a secondary account where possible.
  - Bundle/versions updated to v5.1.2 (versionCode 512 / library version 50102):
      * ME-Injector.apk v5.1.2 (versionCode 512 / versionName 5.1.2), md5
        035c20102c2a345f2b41f6d33a361230 (40411489 bytes), sha256
        cdc700cd0f21b7c2811e4d466f13575cb770c1a4dfa03a8043491337172cb253.
      * ondevice/me-device.zip md5 b0f147413a33f77d44f5d65784865fa9
        (40226924 bytes), sha256
        f0174b17034593f0b5fef74829204b8b50224cd67f9bdc9a5e4f6f023ec0787a
        (me.sh inside md5 58a4f92e75a6e14f0690310eaa52cb8f, 55948 bytes;
        README.txt inside md5 20168809a8e14c162334c37117c0b821, 21350 bytes).
      * libIIUniversalMenu.so v5.1.2 md5
        1ec6a11a7c016929e3b38d9f3f393ac3 (14947720 bytes), sha256
        f94ca84949a8c5601f7f83f17d44cecc66250ec5d8fb11e66d79efd56bb14df2.
        Patched frida-inject unchanged at md5
        1fac4a9ba8a53a4e3b99a9e867495366 (85804960 bytes).
      * Library rebuilt and stripped (ELF64 AArch64, 16 KB segment alignment
        0x4000; exports JNI_OnLoad, IIUniversalStart, IIUniversalSetAnchorMode,
        IIUniversalIsInitialized and IIUniversalMenuVersion returning 50102
        (0xc3b6); v5.1.2 strings present, v5.1.1 absent; handheld click point: rig
        strings present; me.sh passes sh -n and its LIB_MD5/LIB_SIZE match).
      * APK rebuilt and re-signed (APK Signature Scheme v3 verified, versionCode
        512 / versionName 5.1.2, embedded assets/me-device.zip md5
        b0f147413a33f77d44f5d65784865fa9 matching local bundle).
      * v5.1.1 ESP / performance groundwork and v5.1.0 Try-On Room Sync behavior
        are carried forward unchanged.

ME universal v5.1.1 "ESP / performance rework + menu-open crash hardening"
-------------------------------------------------------------------------------------------
  - ESP / performance rework (Visuals > ESP, tracers, tags, net prefab scan):
      * Known games (Gorilla Tag, Fearing Gorilla, Animal Company, TDiB, Dumb Fun
        Sandbox, Kord) no longer call FindObjectsOfType(Renderer) over the whole
        scene every 0.35 s.  The scanner still refreshes rig components on a
        0.6 s cadence, but collects renderers by walking each rig's Transform
        hierarchy once (bounded to 640 transforms and 64 SkinnedMeshRenderer /
        MeshRenderer components per rig, skipping IIUni_ overlay objects), and
        re-walks only one rig at a time every ~6 s to pick up added/removed
        cosmetic or body renderers.  Target entries, bucket indices (colours)
        and pinned GC handles are kept across scans; only added, removed,
        out-of-range or local/self targets change.
      * ESP chams: each targeted renderer's original sharedMaterials array is
        read and pinned once per target (not every frame).  Material arrays are
        built once per (bucket, material count) and pinned in a cache, and
        assigned with Renderer.set_sharedMaterials only when the target list,
        renderer list, bucket, or cham materials actually change.  The eight
        shared bucket materials are recoloured at ~15 Hz through cached
        material colour property pointers instead of per-frame per-renderer
        material writes.
      * Overlay pools (markers, tracer lines, world-space TextMesh tags): pool
        objects are moved to DontDestroyOnLoad and pinned.  Marker/tag transforms,
        tracer LineRenderer positions/colours/widths, tag rotation and scale,
        and tag text/colour are only written when the value actually changes;
        tags use the single camera position/rotation cached once per frame in
        UpdateESP.  Unchanged values are skipped entirely.
      * Generic unknown-game mode still uses the scene renderer scan
        (Characters (Auto) or All Meshes (Slow)) at the 0.6 s cadence.
      * Motivating measurement (v5.1.0): with ESP on in Dumb Fun Sandbox
        (~1975 scene renderers), enabled frames took about 7 seconds and froze
        the game; disabling ESP restored normal frames.  The v5.1.1 rework
        removes the per-frame scene scan / material churn responsible for that.
  - General menu overhead reduction:
      * /proc/self/maps address checks (IsReadableAddress / IsExecutableAddress /
        IsPlausibleObject hot path) now binary-search the sorted mappings
        instead of walking the whole mapping list on every check.
      * FindField results are cached per class (including negative lookups) in a
        mutex-protected map, avoiding repeated field scans.
      * Time.deltaTime / Time.unscaledDeltaTime hooks are gated by a native
        clock_gettime check (at most one fallback attempt every 8 ms) and
        TryTickFromHook caches IL2CPP thread attachment per thread, so game
        code calling Time.deltaTime many times per frame no longer re-enters
        IL2CPP reflection on every call.  Camera.Render and MonoBehaviour
        hooks remain ungated primary tick sources.
      * The generic aim-hand fallback (FindObjectsOfType(Transform)) is
        throttled to 2.5 s in known games (0.5 s in generic fallback mode).
      * New UI objects are created as plain empty GameObjects instead of
        temporary primitives that create and destroy colliders/renderers.
  - Menu-open crash hardening (Gorilla Tag 1.1.155):
      * Live v5.1.0 crashed on opening the menu in Gorilla Tag 1.1.155:
        SEGV_ACCERR in Menu::SetGoActive <- RefreshLayout <- Tick (the UI
        GameObject/component wrappers had no managed GC root, and the UI root
        was not protected from scene transitions).
      * The UI root, Canvas, CanvasGroup, RectTransform/Transform and every
        UGUI Image/Text/TextMesh GameObject and component created for the menu
        and keyboard are now pinned with il2cpp_gchandle_new; DestroyUI frees
        them after destroying the root.  The UI root is moved to
        DontDestroyOnLoad, RefreshLayout checks IsAlive(uiRoot) and recreates
        the UI cleanly if the root is ever lost, and SetGoActive validates the
        object with IsAlive before calling SetActive.
      * Pointer dot/line, ESP marker/tracer/tag pools, gun visuals and their
        materials are also moved to DontDestroyOnLoad and pinned with GC handles.
  - Bundle/versions updated to v5.1.1 (versionCode 511 / library version 50101):
      * ME-Injector.apk v5.1.1 (versionCode 511), md5
        7a67fd117bedeb03334bcae68d1c44cb (40403297 bytes), sha256
        0e899f6cb65b343876aa8ea191beabd8b8a765461bf8d8334dac200f469c4a8d.
      * ondevice/me-device.zip md5 8a9256d0e18184f7a1a1ec057f81968d
        (40219035 bytes), sha256
        c28edb692a21c1e0ed44aadaced02f3ad82628973e8a810e0305cd3ead76aee4
        (me.sh inside md5 545ad71ce45bc5eda7cf04c644422a04, 55948 bytes;
        README.txt inside md5 f0f7e75bfbaf8a95be4c30d6bdf1a1ea, 18269 bytes).
      * libIIUniversalMenu.so v5.1.1 md5
        deae388630bde9ee660a0d8255d6ecf3 (14911952 bytes), sha256
        f323a5ddd4e6181ec8c00f002482b8b8feeb025c2762504a54e386ae242e1d2b.
        Patched frida-inject unchanged at md5
        1fac4a9ba8a53a4e3b99a9e867495366 (85804960 bytes).
      * Library rebuilt and stripped (ELF64 AArch64, 16 KB segment alignment
        0x4000; exports JNI_OnLoad, IIUniversalStart, IIUniversalSetAnchorMode,
        IIUniversalIsInitialized and IIUniversalMenuVersion returning 50101
        (0xc3b5); v5.1.1 strings present, v5.1.0 absent; Try-On Room Sync /
        cos_sync_tryon / inTryOnRoom strings retained; me.sh passes sh -n).
      * APK rebuilt and re-signed (APK Signature Scheme v3 verified,
        versionCode 511 / versionName 5.1.1, embedded assets/me-device.zip md5
        8a9256d0e18184f7a1a1ec057f81968d matching local bundle).
      * v5.1.0 Try-On Room Sync behavior is carried forward unchanged (default
        ON, cos_sync_tryon persisted, Try-On Status action).
  - Live verification status: the Quest 3S (10.0.0.49:5555) went offline /
    unreachable during this rework session (ADB connect, ping, mDNS and subnet
    probe all returned nothing), so v5.1.1 artifacts were verified offline only
    and on-device deployment, the Gorilla Tag menu-open retest, and the ESP
    frame-time retest in Dumb Fun Sandbox remain pending the next session.
    Until then the previous on-device payload remains the v5.1.0 build.

ME universal v5.1.0 "Try-On Room Sync for vanilla-visible Gorilla Tag cosmetics"
--------------------------------------------------------------------------------------------
  - Try-on zone sync (Cosmetics tab > Online Sync):
      * Question: can Gorilla Tag's CosmeticWardrobe / try-on systems make
        unowned synced cosmetics visible on vanilla clients?  Confirmed
        against the current GT 1.1.155 libil2cpp disassembly:
          - VRRig.IsItemAllowed accepts an item when itemName is special,
            when it is a starter/owned item (VRRig._playerOwnedCosmetics),
            when IsTemporaryCosmeticAllowed(rig, id) is true, when
            IsGlobalCosmeticAutoGrant(id) is true, or else when
            CosmeticItem.canTryOn (0x40) is true AND rig.inTryOnRoom (0x468)
            is true.
          - CosmeticsController.UpdateWornCosmetics(bool sync, bool playfx)
            merges currentWornSet + tempUnlockedSet into activeMergedSet,
            updates the local rig with (activeMergedSet, tryOnSet) and sends
            RPC_UpdateCosmeticsWithTryonPacked containing BOTH activeMergedSet
            and tryOnSet packed arrays.  ValidatePackedItems only checks the
            packed format/slot count, not ownership.
          - VRRig.SetCosmeticsActive copies prevSet then, when inTryOnRoom is
            true, merges mergedSet = tryOnSet over cosmeticSet (otherwise
            tryOnSet is ignored); CosmeticSet.ActivateCosmetic re-checks
            VRRig.IsItemAllowed for every slot.  inTryOnRoom is set on each
            client's local copy of a rig by the map's own CosmeticTryOnNotifier
            (TRY_ON mode -> SetRigTryOn) / CosmeticBoundaryTrigger volumes.
          - Leaving the zone runs SetRigTryOn(false): the local client clears
            tryOnSet with nullItem, calls UpdateWornCosmetics(true) and the
            items stop rendering on vanilla clients.
          - CosmeticWardrobe (m_useTemporarySet) / tempUnlockedSet /
            _temporaryCosmetics are map-driven: remote vanilla clients still
            gate each id via IsItemAllowed, and SetRigTemporarySpace only
            unlocks the zone's unlockList ids on the rig's local copy, so the
            wardrobe/temp-space path is not a generic bypass.  The try-on zone
            path is the one generic vanilla-visible vector for canTryOn items.
      * New mod "Online Sync: Try-On Room Sync" (default ON, persisted as
        cos_sync_tryon in <app files>/UniversalMenu/store.cfg): once per
        second, while the local VRRig has inTryOnRoom=true, it reads
        CosmeticsController.tryOnSet and currentWornSet, and when tryOnSet is
        empty (or still holds the menu's previous mirror) copies the equipped
        set into tryOnSet with CosmeticSet.CopyItems and calls
        UpdateWornCosmetics(true), sending the tryOnSet to the lobby.  It
        re-mirrors when the worn set changes, preserves any tryOnSet populated
        by the game's own try-on UI, and on toggle-off clears tryOnSet only if
        it still matches the menu's mirror (then re-sends).  Runs on its own
        toggle even when Auto Resync is off.
      * New action "Online Sync: Try-On Status": reports inTryOnRoom YES/NO,
        active CosmeticTryOnNotifier + CosmeticBoundaryTrigger count, equipped
        count, how many equipped ids have CosmeticItem.canTryOn=true, and the
        tryOnSet count with (mirrored)/(game-managed) state.
      * Limits: only works inside maps that actually have a try-on zone;
        vanilla clients still block unowned items outside the zone (use
        ME-to-ME Display there) and block items with canTryOn=false even inside
        the zone; permanent server-side unlocks remain out of scope.  Static
        verification: GT 1.1.155 libil2cpp.so md5 7491eaf2e6f101efb61fb3b450a3c185
        (203,470,336 bytes) at VRRig.IsItemAllowed 0x54967C4,
        VRRig.SetTryOn 0x588DFB0, VRRig.SetCosmeticsActive 0x5494FEC,
        CosmeticSet.ActivateCosmetic 0x5A47924, UpdateWornCosmetics 0x5A1057C,
        ValidatePackedItems 0x5A150E4, CosmeticSet.CopyItems 0x5A47290,
        ClearSet 0x5A47610, temp-space helpers 0x588E1E0/0x588E2F8.
  - Bundle/versions updated to v5.1.0 (versionCode 510 / library version 50100):
      * ME-Injector.apk v5.1.0 (versionCode 510), md5
        2ebd7882ce2328861d25410e086de17b (40382817 bytes), sha256
        1e9eeba0aaeb4e7d8fee9c4748b5bf720bd2c4490040b23808c9c55066849936.
      * ondevice/me-device.zip md5 a9e185a8d7e1363ecd5559b88304d09b
        (40201069 bytes), sha256
        af78f52b59955854763535fef1b1a53a9dfac213c474bb7b70b778f5b28a16ca
        (me.sh inside md5 4e6a7589e4602bbd5e829c65cae9de58, 55948 bytes;
        README.txt inside md5 4bb989f49f89ce3f3d97be8fe4e5d696, 16710 bytes).
      * libIIUniversalMenu.so v5.1.0 md5
        cdda69a500271b80bdea2dfb99e89b70 (14839488 bytes), sha256
        779cec8e88160b185190720b38d6f4cab4c999bac73bede7977120b3a2b22adb.
        Patched frida-inject unchanged at md5
        1fac4a9ba8a53a4e3b99a9e867495366 (85804960 bytes).
      * Library rebuilt and stripped (ELF64 AArch64, 16 KB segment alignment
        0x4000; exports JNI_OnLoad, IIUniversalStart, IIUniversalSetAnchorMode,
        IIUniversalIsInitialized and IIUniversalMenuVersion returning 50100
        (0xc3b4); v5.1.0 strings present, v5.0.0 absent; Try-On Room Sync /
        cos_sync_tryon / inTryOnRoom strings present; me.sh passes sh -n).
      * APK rebuilt and re-signed (APK Signature Scheme v3 verified,
        versionCode 510 / versionName 5.1.0, embedded assets/me-device.zip md5
        a9e185a8d7e1363ecd5559b88304d09b matching local bundle; galaxy icon
        unchanged); installed on user 0 (both user 0 and user 10 report
        installed=true at versionCode 510 / versionName 5.1.0).
      * Payload /data/local/tmp/me updated to v5.1.0; payload markers
        .menu.version 5.1.0, .bundle.md5
        a9e185a8d7e1363ecd5559b88304d09b, .payload.ok
        5.1.0:cdda69a500271b80bdea2dfb99e89b70:1fac4a9ba8a53a4e3b99a9e867495366;
        status reports v5.1.0.  The one-time sweep replaced 38 stale
        libIIUniversalMenu.so copies across user 0/user 10 apps and
        /data/local/tmp with the v5.1.0 library; TDiB
        (com.jittles.thedayitbegan and *tdib* backups) and dev.vrfrida files
        were left untouched.
      * Live sandbox check (Dumb Fun Sandbox com.UniversalProductions.Gameoftheyear,
        pid 28977, user 10, Unity 6000.1.0f1, injected with ME v5.1.0): logcat
        logged "=== ME universal Menu v5.1.0 starting | Unity 6000.1.0f1 |
        product 'Game of the year' | game=DumbFunSandbox ===", "initialized:
        game=DumbFunSandbox cats=12 mods=692", "JNI_OnLoad: initialized ok",
        "UI created: backend=UGUI cats=12", menu opened with handheld touch
        clicks working (slot=203, slot=207 -> Handheld menu: OFF (world lock));
        no fatal errors.  The headset stayed in its sandbox session, so live
        Gorilla Tag 1.1.155 injection and the try-on room sync test are
        intentionally deferred to a later session; until then the try-on
        vector is verified by static GT 1.1.155 disassembly only.

ME universal v5.0.0 "Server-synced Gorilla Tag cosmetics + ESP tags 2.0, profiles & net presets"
-------------------------------------------------------------------------------------------
  - Server-synced Gorilla Tag cosmetics (Cosmetics tab > Online Sync):
      * Before each serve, menu-granted cosmetic ids are ensured in the local
        allow-list (VRRig._playerOwnedCosmetics and
        concatStringCosmeticsAllowed) and CosmeticsController.UpdateWornCosmetics(true)
        is called, which merges currentWornSet/tempUnlockedSet into activeMergedSet
        and sends RPC_UpdateCosmeticsWithTryonPacked to the other players in the
        private lobby so the equipped set is sent over the network.
      * Online Sync: Auto Resync (default ON) tracks the local rig / owned-set /
        worn-set every second, re-adds granted ids that Gorilla Tag's PlayFab
        inventory callback (SaveOwnedCosmetics) cleared, re-applies the equipped
        ids and re-sends the RPC when the outfit, rig or allow-list changes, and
        re-syncs periodically. Send Worn Now forces an immediate sync; Status &
        Limits reports sync state.
      * Online Sync: ME-to-ME Display (default ON) is client-side only: for each
        remote VRRig it reads the cosmeticSet/mergedSet ids sent by that rig,
        adds them to that rig's _temporaryCosmetics HashSet on THIS headset and
        calls SetCosmeticsActive(false) so ME users' synced outfits render even
        if the local account does not own them; removed ids are cleaned up when
        unequipped or when the toggle is turned off.
      * Visibility limit: vanilla Gorilla Tag clients still enforce their own
        VRRig.IsItemAllowed inventory gate, so unowned items sent by RPC may not
        render on vanilla clients; other ME clients with ME-to-ME Display see
        them. Permanent server-side unlocks are out of scope. GT 1.1.155:
        modifying cosmetics can risk your account - use a private lobby and a
        secondary account.
  - ESP / player tags 2.0 (Visuals > ESP):
      * Pooled world-space TextMesh tags (cap 32) billboarded to the camera with
        distance scaling; mode Name+Distance / Name / Distance; color modes
        ESP / White / Green / Red / Yellow / Cyan; scale and range sliders;
        player names read from GT rig fields (playerNameVisible, creator.NickName
        or name field fallbacks) with GameObject-name fallback. Existing chams,
        markers and tracers preserved; tags hidden on cleanup.
  - Net prefab browser + spawn presets (Server > Net Prefabs):
      * netspawn_prev/next/use/where/kind/go/info browser controls plus 3 saved
        spawn presets (netpreset_slot/save/load/spawn/clear/info) that remember
        the prefab target, position placement mode and spawn kind, persisted in
        the host app's private files dir.
  - Mod profiles, favorites and recents:
      * 3 profile slots (profile_slot/save/load/delete/info) save and restore
        every toggle/cycle/slider mod through its live callback (action mods are
        skipped); auto-outfit cycle/random are kept mutually exclusive.
      * Favorites / Recent virtual sub-tabs appear at the end of a tab's sub-tab
        row when populated; press B (right controller secondary) or F while
        hovering a mod row to favorite it. Real groups are capped at MAX_GROUPS-2.
      * Persisted in <app files>/UniversalMenu/store.cfg (key=value lines,
        atomic temp-file rename, 0.45 s debounced flush, saved on menu close and
        every 3 s when changed): favorites, recents, profile0..2, theme/UI/ESP
        settings, netpreset0..2, netpreset_slot, netspawn_mode.
  - UI polish: kThemes extended to 42 themes (added Cobalt, Magma, Jade,
    Rose Gold, Abyss, Citrus, Lavender, Titanium, Firefly, Glacier, Royal Blood,
    Hologram with theme mods) and 10 UI sound packs (Synth, Chime, Deep, Arcade,
    Soft, Chip, Glass, Sub, Retro, Lo-Fi).
  - Crash-hardening pass across the menu (movement/world/game mods including
    noclip): IsAlive/NameOf now validate the managed wrapper header and object
    plausibility before calling Object.op_Equality/op_Inequality or reading
    names; Unity API helpers guard null/identity transform cases; cached
    component/rig pointers are re-validated before use in Dumb/Kord/TDiB/
    Fearing Gorilla/NetLag/GameTabs paths. (Root-cause reproduction of the
    reported noclip crash was not possible without logs; the pass hardens the
    common stale-wrapper paths.)
  - Bundle/versions updated to v5.0.0:
      * ME-Injector.apk v5.0.0 (versionCode 500), md5
        def1e1c69314434aedc50cd3c5d799fa (40370529 bytes), sha256
        dc5ae8391edae2a6c5d85c67b26e7736520ed86f4bd911e91a6f04ba0775f655.
      * ondevice/me-device.zip md5 c355a7b20a5f843a05981d077688da55
        (40189453 bytes), sha256
        45f4de6e316522af18430e0f73fc5b0fdee111199f13d088acd85c774426c11e
        (me.sh inside md5 74431008d6627c3889f899f45b22ae53, 55948 bytes;
        README.txt inside md5 a69ff6ce5633f0c3908f3d8e5ad33e13, 15805 bytes).
      * libIIUniversalMenu.so v5.0.0 md5
        d451a296b25c9819090f82b8446f3b2f (14801784 bytes), sha256
        2897acc8aef3dd5c8ecd00ca76d341d318aa42fe8b04d476437b92641cb6b0bf.
        Patched frida-inject unchanged at md5
        1fac4a9ba8a53a4e3b99a9e867495366 (85804960 bytes).
  - Built and deployed on Quest 3S (Android 14, SukiSU/KernelSU):
      * Library rebuilt and stripped (ELF64 AArch64, 16 KB segment alignment
        0x4000; exports JNI_OnLoad, IIUniversalStart, IIUniversalSetAnchorMode,
        IIUniversalIsInitialized and IIUniversalMenuVersion returning 50000
        (0xc350); v5.0.0 strings present, v4.9.7 absent; Online Sync /
        Favorites / netpreset / esp_tag strings present).
      * APK rebuilt and re-signed (APK Signature Scheme v3 verified,
        versionCode 500 / versionName 5.0.0, embedded assets/me-device.zip md5
        c355a7b20a5f843a05981d077688da55 matching local bundle and LIB_MD5;
        galaxy icon/header unchanged); installed on user 0 and user 10.
      * Payload /data/local/tmp/me updated (me.sh, README.txt,
        libIIUniversalMenu.so, loaders; markers .bundle.md5 c355a7...,
        .menu.version 5.0.0, .payload.ok 5.0.0:d451a2...:1fac4a...,
        .libsweep 5.0.0:d451a2...; me.sh passes sh -n; status reports v5.0.0).
        The one-time sweep replaced 38 stale libIIUniversalMenu.so copies
        across user 0/user 10 apps and /data/local/tmp with the v5.0.0 library;
        TDiB (com.jittles.thedayitbegan and *tdib* backups) and dev.vrfrida
        files were left untouched.
      * Gorilla Tag 1.1.155 live injection (Unity 6000.2.9f1, pid 11993, user
        10, injected while loaded): last_inject.log ME_DLOPEN_OK
        base=0x7b35045000 size=15556608 via=dlopen-now version=50000,
        ME_LIB_VERSION 50000, ME_ANCHOR req=3 ret=3 state=ok, ME_INIT 1,
        ME_ONLOAD_OK ret=65542 init=1; .loaded.11993 =
        5.0.0:d451a296b25c9819090f82b8446f3b2f:6406856:1013696. Logcat:
        images=181, FOT1/FOB3 bindings, "=== ME universal Menu v5.0.0
        starting | Unity 6000.2.9f1 | product 'Gorilla Tag' | game=GorillaTag
        ===", GT bound GTPlayer/GorillaTagger/local VRRig, "store loaded",
        "initialized: game=GorillaTag cats=12 mods=721", "hooks installed: 4",
        "JNI_OnLoad: initialized ok", "UI created: backend=UGUI", "cos:
        adapter=GT CosmeticsController items=2267". The tester then opened
        the menu with Y on the left controller ("menu opened", handheld
        fingertip f_index.03.R_end, "ascii bg: first frame drawn", "anim
        settled: openT=0.987"), touch-clicked slots ("handheld touch click:
        slot=3/100/301", Cosmetics info "items=2267 | slot Set 1/14
        items=131"), triggered Give All ("cos gt give: ids=2267 ... owned
        +2199 concat +2200 lists +4207 ... total=518 ms"), and ME-to-ME
        Display processed a remote rig ("cos me-sync: remote rig=0x7c21e1b000
        equipped=5 tempAdded=5 -> refreshed"). The menu closed cleanly ("menu
        closed"), the store was rewritten at 17:39, and GT remained alive with
        no fatal signals or UniversalMenu errors.

ME universal v4.9.7 "Lethal Ape obfuscated-IL2CPP support"
-------------------------------------------------------------------------------------------
  - Fixes the "JNI_OnLoad stage failed" error (JNI_OnLoad returned -1) when
    injecting into Lethal Ape (com.Karma.LethalApe, Unity 6000.2.6f2):
      * Root cause: Lethal Ape's libil2cpp.so has no standard il2cpp_* exports
        and renames its entire 241-entry IL2CPP runtime API export block
        (0x1c6b014..0x1c6c60c, immediately after
        UnityAdsEngineSetDidFinishCallback) with per-build random names in the
        exact same order as stock Unity 6. InitApi() could not resolve its
        required symbols, so JNI_OnLoad returned -1 and the menu never
        initialized.
      * The library now has an explicit kLethalApeExports table (56
        required/optional runtime API mappings, including domain_get,
        domain_get_assemblies, class_from_name, string_new, array_new,
        object_new, runtime_invoke and field_static_get/set_value) resolved
        from the verified ordinal map and guarded by the distinctive Lethal
        Ape exports KNriIila_Lx, hvMopbxYmtN, CMFnVNlciHZ and oEtffAHcpCZ.
        Other known games keep their existing symbol tables.
      * Lethal Ape is known game 6: "sh me.sh lethal" / "lethalape",
        interactive menu option 6, and the ME-Injector "6 Lethal Ape" button.
        If a future game build still hides/renames its IL2CPP exports, me.sh
        prints a targeted hint pointing to the UniversalMenu log.
      * me.sh's "Launching ..." message now goes to stderr so the
        launch-and-wait helper's stdout carries only the process line.
  - Menu/gameplay payload behaviour is unchanged from v4.9.6 (left-controller
    Y toggle, handheld fingertip touch ball, search, stealth injection,
    stale-library sweep and version guard). Versions bumped to 4.9.7
    (versionCode 497 / library version 40907) across app, me.sh and library.
  - Bundle/versions updated to v4.9.7:
      * ME-Injector.apk v4.9.7 (versionCode 497), md5
        92d0f1916128e4ac48dd76b4767fac9a (40239457 bytes), sha256
        f47f3c756c2ea597d1ed2b680a6583063596c700291b3d7c4d3c0013f7a1ba3b.
      * ondevice/me-device.zip md5 5893c618800f0e948be290b31af6035c
        (40056818 bytes), sha256
        7bbe33736fd8526ecc50b3ad3f1efb079a52a0d6268d414d19489e1f6537ef13
        (me.sh inside md5 34f856eb45fddbdbf8dd6188c0dd38bb, 55948 bytes;
        README.txt inside md5 a67677dc6fed9b193e1acd9ba2a9aba6, 14478 bytes).
      * libIIUniversalMenu.so v4.9.7 md5
        e5d869736b64ebc0f71eaae783a08446 (14159232 bytes), sha256
        7929a107ef0f5593b926f32425ef77445a4c41719cc1c310ac6d67692f24b780.
        Patched frida-inject unchanged at md5
        1fac4a9ba8a53a4e3b99a9e867495366 (85804960 bytes).
  - Verified on the Quest 3S (Android 14, SukiSU/KernelSU):
      * Library rebuilt and stripped (ELF64 AArch64, 16 KB segment-aligned;
        exports JNI_OnLoad, IIUniversalStart, IIUniversalSetAnchorMode,
        IIUniversalIsInitialized and IIUniversalMenuVersion -> 40907;
        v4.9.7 strings present, v4.9.6 absent; all 56 table entries resolve
        in Lethal Ape's dynsym and all four guard exports are present).
      * APK rebuilt and re-signed (APK Signature Scheme v3 verified,
        versionCode 497 / versionName 4.9.7, embedded assets/me-device.zip
        md5 5893c618800f0e948be290b31af6035c matching local bundle and
        LIB_MD5; galaxy launcher icon/header unchanged); installed on user 0
        and user 10. Payload /data/local/tmp/me updated (markers .bundle.md5
        5893c6..., .menu.version 4.9.7, .payload.ok
        4.9.7:e5d869...:1fac..., .libsweep 4.9.7:e5d869...; me.sh md5
        34f856... passes sh -n; status reports v4.9.7).
      * Lethal Ape restarted (pid 17947, user 10) and injected with
        "ME_AUTO_UPDATE=0 sh /data/local/tmp/me/me.sh lethal": success.
        last_inject.log: ME_DLOPEN_OK base=0x7bfc87a000 size=14913536
        via=dlopen-now version=40907; ME_LIB_VERSION 40907; ME_ANCHOR req=3
        ret=3 state=ok; ME_INIT 1; ME_ONLOAD_OK ret=65542
        vm=0xb400007f6a389540 base=0x7bfc87a000 init=1. .loaded.17947 =
        4.9.7:e5d869736b64ebc0f71eaae783a08446:6406419:454346;
        /proc/17947/maps maps
        /data/user/10/com.Karma.LethalApe/files/libIIUniversalMenu.so
        (inode 6406419). Logcat UniversalMenu(17947): "il2cpp symbols
        collected: 2402 base=0x7e19d10000 obfuscated=56", "IL2CPP API
        resolved", "il2cpp attach ...", and generic scene scans running
        (images=97 classes=14357 behaviours~2144 renderers~2438). The
        one-time sweep replaced stale copies in user 0/10 app data with the
        v4.9.7 library; TDiB's library (md5
        f352698dc40016aa7c43a5caa2192cd4) and libIIUniversalMenu_tdib.so
        (md5 a5760fc86ba6ca034962c0694d07628b) were left untouched, and
        dev.vrfrida had no library files touched.

ME universal v4.9.6 "Global stale-library sweep + version guard + fast injector startup"
--------------------------------------------------------------------------------------------
  - Fix for stale libIIUniversalMenu.so loading old menu versions in-game
    (for example v4.5.0 / v4.9.3 / v3.6 reported after updating):
      * Root spawned by ME-Injector runs inside the app's private mount
        namespace where other users' /data/user/<n> trees are hidden or
        shadowed; the old injector wrote a shadow library the game never saw,
        while the game still dlopen()ed its real old copy. me.sh now sweeps
        and replaces every stale libIIUniversalMenu*.so across all users/apps
        through init's mount namespace (/proc/1/root): /data/user/*/*/files,
        cache/libIIUniversalMenu*, cache/bundled-payload/*, code_cache,
        no_backup, /data/data, /data/local/tmp and /data/media. Replacement
        is atomic (temp + rename), MD5-verified, preserves owner/group/mode
        and the directory's SELinux label, and always skips TDiB
        (com.jittles.thedayitbegan) paths and *tdib* backups. A
        version+hash-keyed .libsweep marker makes the sweep a one-time cost
        per menu update.
      * Target deployment writes through the game's own root
        (/proc/<pid>/root/data/user/<user>/<package>/files), verifies the
        deployed MD5, and requires the mapped inode(s) in /proc/<pid>/maps to
        equal the deployed inode after dlopen and after the stability wait.
      * libIIUniversalMenu.so now exports IIUniversalMenuVersion() returning
        40906. Stage 1 checks it after every dlopen attempt (and rejects an
        already-mapped older library) and logs ME_DLOPEN_OK ... version=40906;
        stage 2 checks it before JNI_OnLoad and logs ME_LIB_VERSION 40906.
        Stale libraries log "ME_DLOPEN_ERR stale..." / "ME_ONLOAD_ERR stale
        libIIUniversalMenu.so..." and are never reported as loaded. me.sh
        requires ME_LIB_VERSION 40906 + ME_INIT 1 + matching mapped inode and
        writes a per-process .loaded.<pid> marker
        (version:md5:inode:starttime); status/menus show "MENU LOADED v4.9.6",
        "MAPPED v4.9.6 (not verified)" or "STALE OLD LIB MAPPED - restart game".
  - Injector startup speed fix ("takes like 3 minutes to load and sometimes
    doesn't even work"):
      * me.sh kill_stale_injectors and the APK root bootstrap previously
        looped /proc/[0-9]* and forked tr + sed for every process (~726 on
        the Quest). That took ~24-33 s per call (and me.sh called it several
        times), and a racing read of an exiting process's /proc/<pid>/cmdline
        could block forever in pipe_read, hanging START. Both now use one
        ps -A -o PID,ARGS | awk pass (~0.1-0.2 s) and also clean up orphaned
        bootstrap shells.
      * The sweep marker skips rescanning on normal runs; the app writes a
        .verified cache marker (bundle md5 + sizes + lib/frida md5s) so later
        opens do not re-hash ~100 MB; the bootstrap installed_ok check uses
        sizes + version strings + markers instead of repeated MD5s. Full
        hashes are still verified during extraction/install/refresh and the
        library MD5 is checked before every injection.
  - Menu payload behaviour is unchanged from v4.9.5 (left-controller Y
    toggle, handheld fingertip touch ball and click stabilisation, search
    flow, stealth injection, galaxy injector branding). Versions bumped to
    4.9.6 (versionCode 496) across app, me.sh and library.
  - Bundle/versions updated to v4.9.6:
      * ME-Injector.apk v4.9.6 (versionCode 496), md5
        6669b85a2863420569c5b7ee47cda0c0 (40235361 bytes), sha256
        44b2a2905d0881f507e599dcebeee4a220d9e22606732deb38d1f4f636f5581d.
      * ondevice/me-device.zip md5 8ad985e416a88d2ca681daa7024e49f8
        (40053876 bytes), sha256
        6483c0fc7fd08fe114c82c6b43f172cf65e7975fcf3a06d0a26df5c47c1ed9bc
        (me.sh inside md5 bd41239e716a416112d28d5c474b4474, 55402 bytes).
      * libIIUniversalMenu.so v4.9.6 md5
        0378a8502b39c8642bac7a9b8d3d8388 (14154752 bytes), sha256
        28a0e1a0701e390057ed1afa781c20725d6cc38917a7d22995feebcb610b3c01.
      * Patched frida-inject unchanged at md5
        1fac4a9ba8a53a4e3b99a9e867495366 (85804960 bytes).
  - Verified on the Quest 3S (Android 14, SukiSU/KernelSU):
      * End-to-end v4.9.6 injection from the injector app's private mount
        namespace (busybox nsenter -t <app pid> -m) into a running Unity
        IL2CPP app (com.villaredux.stripes, pid 27783, user 10) completed in
        ~13 s. The library deployed via /proc/27783/root/.../files (inode
        6381838, md5 0378a8502b39c8642bac7a9b8d3d8388); last_inject.log showed
        ME_DLOPEN_OK ... via=dlopen-now version=40906, ME_LIB_VERSION 40906,
        ME_ANCHOR req=3 ret=3 state=ok, ME_INIT 1 and ME_ONLOAD_OK ... init=1;
        .loaded.27783 recorded 4.9.6:0378...:6381838:292564. me.sh status from
        the app namespace took ~1 s and reported [MENU LOADED v4.9.6]; a
        second inject also took ~1 s and reported already loaded (old loop
        took 24-33 s for version/status and could hang).
      * APK v4.9.6 installed on both user 0 and user 10 (versionCode 496 /
        versionName 4.9.6); app START installed the bundled payload to
        /data/local/tmp/me (markers: .bundle.md5 8ad985..., .menu.version
        4.9.6, .payload.ok 4.9.6:0378...:1fac..., .libsweep
        4.9.6:0378a8502b39c8642bac7a9b8d3d8388; me.sh md5
        bd41239e716a416112d28d5c474b4474) and displayed the v4.9.6 interactive
        menu. The one-time sweep replaced every old copy in user 0/user 10 app
        files, app caches and bundled-payload caches plus 19 old
        libIIUniversalMenu*.so variants in /data/local/tmp with the v4.9.6
        library (owner/group/mode preserved); TDiB's
        com.jittles.thedayitbegan/files/libIIUniversalMenu.so and
        libIIUniversalMenu_tdib.so were left untouched.
      * Library rebuilt and stripped (ELF64 AArch64, 16 KB segment-aligned,
        v4.9.6 strings present, v4.9.5 absent; exports JNI_OnLoad,
        IIUniversalStart, IIUniversalSetAnchorMode, IIUniversalIsInitialized
        and IIUniversalMenuVersion -> 40906, disassembly mov w0,#0x9fca; ret).
      * APK rebuilt and re-signed (APK Signature Scheme v3 verified,
        versionCode 496 / versionName 4.9.6, embedded assets/me-device.zip md5
        8ad985e416a88d2ca681daa7024e49f8 matching local bundle and LIB_MD5,
        galaxy launcher icon and header unchanged); me.sh passes sh -n on the
        device.

ME universal v4.9.5 "On-device auto-update + dlopen diagnostics"
----------------------------------------------------------------------------
  - On-device injector auto-update: me.sh now probes the small
    ondevice/me.sh on GitHub main at most once every 6 hours (21600 s)
    while preparing the payload, with a short timeout so offline headsets
    do not stall. Only a strictly newer version triggers a full bundle
    download; the staged bundle is validated (version, LIB_MD5/FRIDA_MD5,
    sizes and hashes), installed atomically, re-verified and the current
    command is reloaded automatically. Failures are silent and keep the
    installed payload. Disable with ME_AUTO_UPDATE=0, change the interval
    with ME_UPDATE_INTERVAL=<seconds>, or force an immediate download with
    "sh me.sh refresh" / menu option u.
  - dlopen robustness and diagnostics (fixes the unexplained
    "ME_DLOPEN_ERR dlopen returned NULL"):
      * Stage 1 now checks the target process ELF class (32-bit targets are
        rejected with an explicit message) and validates the deployed
        library is ELF64 AArch64 before loading.
      * It captures dlerror() after every attempt, so the log now shows the
        real linker reason (bad ELF, missing file, SELinux, missing symbol,
        namespace error, etc.) instead of a generic NULL message.
      * Fallback chain: dlopen(RTLD_NOW) -> dlopen(RTLD_LAZY) ->
        android_dlopen_ext() with ANDROID_DLEXT_USE_LIBRARY_FD and a
        read-only fd opened by the loader.
      * me.sh rejects 32-bit (armeabi-v7a) games before attaching and marks
        running 32-bit Unity apps as [32-bit unsupported] in status/menus.
      * The deployed library gets the SELinux label of the app's existing
        data directory (/data/user/<user>/<package>) rather than a freshly
        created files/ directory.
      * The native library is linked with 16 KB segment alignment
        (-Wl,-z,max-page-size=16384) for Android 15+ 16 KB-page devices.
      * tools/universal_injector.py (desktop injector) has the matching
        dlerror()/ELF validation/fallback loader improvements.
  - me.sh status and menus now list running Unity processes (fixed a
    missing trailing newline when piping UP_LIST into while-read loops).
  - Menu payload behaviour is unchanged from v4.9.4 (left-Y toggle,
    fingertip touch ball and click stabilisation, search flow, stealth
    injection, galaxy injector branding). Versions are bumped to 4.9.5
    (versionCode 495) across the app, me.sh and the library.
  - Bundle/versions updated to v4.9.5:
      * ME-Injector.apk v4.9.5 (versionCode 495), md5
        2fb7d829898519db560db2f7c05f2df6 (40231265 bytes), sha256
        5660dee8db216fa27930d85c69932b46d67f15c19d6a7ece4afcd6773b750afd.
      * ondevice/me-device.zip md5 6e1a892e9cd25908157602fd2784365b
        (40049130 bytes), sha256
        d918f0767e7c082ca755c725d3cb9b164b86c18a1272b0b81153ab19ed0a4bfc.
      * libIIUniversalMenu.so v4.9.5 md5
        d4705d2b563a196c25c25024a63be10a (14154544 bytes), sha256
        377b5c9d963ca8f02528ed11f4391c8ca76ab7af553337101dc53b3782e0d8bd.
      * Patched frida-inject unchanged at md5
        1fac4a9ba8a53a4e3b99a9e867495366 (85804960 bytes).
  - Verified on the Quest 3S (Android 14, SukiSU/KernelSU):
      * End-to-end auto-update: a v4.9.4-labelled script was run in an
        isolated /data/local/tmp test directory against a local HTTP feed
        serving the v4.9.5 me.sh and me-device.zip; it detected v4.9.5,
        downloaded the 40 MB bundle, replaced and verified the payload,
        reloaded, and reported Version/ Payload ver 4.9.5 with payload
        marker 4.9.5:d4705d2b563a196c25c25024a63be10a:
        1fac4a9ba8a53a4e3b99a9e867495366. A same/older remote version
        probe left the payload untouched.
      * Stage-1 loader tested on a dummy root process: real library loaded
        via dlopen-now (ME_DLOPEN_OK ... via=dlopen-now, 16 KB-aligned ELF
        mapped, JNI_OnLoad/IIUniversal* exports intact); bad-ELF test
        returned captured linker dlerror() text from dlopen-now, dlopen-lazy
        and android_dlopen_ext-fd (no invalid-flag fallback error).
      * me.sh (inside bundle) passes sh -n on device; status now lists the
        running Gorilla Tag process as pid 11015 user 10.
      * APK rebuilt/re-signed (APK Signature Scheme v3 verified, versionCode
        495 / versionName 4.9.5, embedded assets/me-device.zip md5
        6e1a892e9cd25908157602fd2784365b matching LIB_MD5, galaxy launcher
        icon pixel-matches branding/me-logo-512.png); library rebuilt and
        stripped (ELF64 AArch64, load segments aligned 0x4000, v4.9.5
        strings present, v4.9.4 absent; exports JNI_OnLoad, IIUniversalStart,
        IIUniversalSetAnchorMode, IIUniversalIsInitialized).
      * Installed on the test Quest 3S: APK versionCode 495 / versionName
        4.9.5 and /data/local/tmp/me payload v4.9.5 verified (me.sh status
        reports ME Universal Menu v4.9.5, payload marker matches).

ME universal v4.9.4 "Injector galaxy logo"
----------------------------------------------------------------------------
  - ME-Injector.apk now uses the galaxy "ME" logo for its launcher icon
    (res/mipmap-xxxhdpi/ic_launcher.png, replaced with the 512x512
    branding/me-logo-512.png artwork) and shows the same logo at 48dp in the
    app header next to "ME Universal Injector".
  - Menu payload behaviour is unchanged from v4.9.3; versions are bumped to
    4.9.4 (versionCode 494) across the app, on-device injector and library so
    the rebuilt APK is distinguishable from the v4.9.3 build.
  - Bundle/versions updated to v4.9.4:
      * ME-Injector.apk v4.9.4 (versionCode 494), md5
        b8a10b2fdc37908779144cba59e58b07 (40227169 bytes), sha256
        b97e7336b4331dc8e852c5a6b68a4cd1085ae1e18780b9b5ddcd2714d636a442.
      * ondevice/me-device.zip md5 f637128e14f1420a519c447e6a891f51
        (40045819 bytes), libIIUniversalMenu.so md5
        ffb3aeb3255ad287e7a614f5a0069f74 (14154544 bytes).
      * Patched frida-inject unchanged at md5
        1fac4a9ba8a53a4e3b99a9e867495366 (85804960 bytes).
  - Verified: APK rebuilt/re-signed (v3 signature verified, versionCode 494 /
    versionName 4.9.4, embedded assets/me-device.zip md5
    f637128e14f1420a519c447e6a891f51 matching LIB_MD5, launcher icon and
    header logo pixel-match branding/me-logo-512.png); library rebuilt and
    stripped (v4.9.4 strings present, v4.9.3 absent; exports JNI_OnLoad,
    IIUniversalStart, IIUniversalSetAnchorMode, IIUniversalIsInitialized);
    APK installed on the test Quest.

ME universal v4.9.3 "Handheld click stabilisation: locked panel, eye-ray fingertip cursor, single-shot press latch"
--------------------------------------------------------------------------------------------------------------
  - Handheld clicking is now stable and precise (v4.9.3, on top of the v4.9.2
    visible-anchor fix):
      * Panel pose lock: while the free fingertip is near or pressing the panel
        (within ~34 cm in front of its plane and around its bounds), the
        handheld panel's world pose is frozen, so holding-hand tremble cannot
        slide controls out from under the fingertip mid-tap. Otherwise the
        follow motion is low-pass filtered in camera-local space (head turns
        still track instantly). Moving the holding hand more than 14 cm
        deliberately repositions the panel, with a 0.35 s settle before
        re-locking.
      * Eye-ray hit testing: the hover/click point is where the eye ray through
        the live fingertip hits the panel plane, so the highlight stays under
        the visible fingertip ball exactly where it covers the panel. At
        contact (zM ~ 0) this coincides with the physical fingertip position.
      * Press latch: a press fires once on the control under the fingertip. If
        the press begins in a gap or slightly off a control, sliding onto a
        control while still pressed activates it (fewer missed taps), and one
        press can never activate two controls.
      * Push-through guard: a press only starts from the front of the panel
        (~3 cm before the face). Once down it stays latched even if the finger
        pushes deep through the panel plane, so pulling the finger back out can
        no longer fire a second click on the same button; release needs pulling
        back ~6 cm in front of the panel. A fingertip sitting behind the panel
        is blocked from starting a press until pulled back out in front.
      * Fingertip resolution: if the Gorilla Tag fingertip transform dies mid-use
        it is re-resolved on the next frame instead of falling back to the
        controller grip for up to 0.4 s.
      * Diagnostics: each touch activation logs
        "handheld touch click: slot=... px=(...)" or
        "handheld touch key: idx=... px=(...)" to the UniversalMenu logcat tag.
  - On-device injector: cold-start launch wait raised from 30 s to 90 s so
    Gorilla Tag / other large Unity games that take longer than 30 s to map
    libil2cpp.so still get injected by `me.sh gorilla` without a manual launch.
  - Bundle/versions updated to v4.9.3:
      * ME-Injector.apk v4.9.3 (versionCode 493), md5
        301ffc2480c4d932a0a5dfd73c1c7e60 (40087905 bytes).
      * ondevice/me-device.zip md5 1b62e81a6e231fa52cfbdf16f0d9472c
        (40045686 bytes), libIIUniversalMenu.so md5
        be3bc5e50f8b8125f5f00c6864ed36cf (14154544 bytes).
      * Patched frida-inject unchanged at md5
        1fac4a9ba8a53a4e3b99a9e867495366 (85804960 bytes).
  - Live-verified on Quest 3S in Gorilla Tag (private/offline room): v4.9.3
    injected into the live process (pid logged "=== ME universal Menu v4.9.3
    starting ===" and "menu anchor set by injector: mode=3"), left-Y opened and
    closed the menu on demand, the panel rendered screen-parallel in front of
    the user with the fingertip ball pinned to f_index.03.R_end, and logged
    touch clicks hit the intended categories, sub-tabs, page buttons, sliders
    and action rows with no duplicate or push-through clicks.
  - Preserved: authenticated dev.vrfrida untouched, two-stage stealth
    injection, TDiB block, private/offline lobbies only, v4.9 UI redesign,
    fingertip click point + visible ball, left-Y toggle, search feature.

ME universal v4.9.2 "Handheld panel anchor fix: visible screen-parallel tablet"
-------------------------------------------------------------------------------
  - Fixed the live v4.9.1 issue where the handheld menu opened with sound but
    was invisible: Menu::UpdateUiAnchor in handheld modes 3/4 previously built
    a radial LookRotation from the panel toward the eyes, which collapsed into
    a rolled, edge-on horizontal tray under the chin when the holding hand sat
    low (root 0.23 m below the camera with forward ~ (0,-1,0)).
  - Handheld modes now keep the panel screen-parallel (rotation = camera
    rotation) and clamp its position into a comfortable camera-local view box
    (view distance clamp(baseDist * 0.34, 0.36 m, 0.60 m), z in
    [viewDist-0.06, viewDist+0.12], y in [-0.12, 0.10], x in [-0.20, 0.20],
    floor z >= 0.30 m) while still following the holding hand inside the box.
    Missing-hand fallback and modes 1/2 use the same distance/rotation guards;
    UpdateUiAnchor now also applies the UI distance multiplier.
  - Bundle/versions updated to v4.9.2:
      * ME-Injector.apk v4.9.2 (versionCode 492), md5
        6db887270e27604c58e40470ecaa7d3f (40087905 bytes).
      * ondevice/me-device.zip md5 f345bee2517188d989d029dfe39da7de
        (40044218 bytes), libIIUniversalMenu.so md5
        10ef3b69d91062a87d885d4e7dadbebe (14152352 bytes).

ME universal v4.9.1 "Left-Y toggle + gorilla fingertip touch ball + finished search"
----------------------------------------------------------------------------------
  - Menu toggle is now Y on the LEFT controller only:
      * In XR the toggle reads ControllerInputPoller.SecondaryButtonPress for
        XRNode.LeftHand (Y); A/B on the right controller are no longer bound to
        the menu. Legacy XR input reads the left controller SecondaryButton,
        and desktop input keeps Y key / F1 / right mouse as fallbacks.
      * Toggling is edge-triggered, resets handheld touch state, and applies a
        short 0.15 s touch grace window so the panel cannot spawn under a
        hovering fingertip and click by itself. Hints, injector messages and
        docs now all say Y on the left controller.
  - Handheld touch clicks at the real gorilla fingertip with a visible ball:
      * Gorilla Tag: resolves the local VRRig's leftIndex/rightIndex VRMapIndex,
        fingerBone3 and the live f_index.03.<L|R>_end Transform, so hit testing,
        hover, clicks and slider/scrollbar drag use the exact visual fingertip
        instead of the controller grip ~30 cm behind the hand.
      * A small 2.2 cm ball is pinned to the fingertip while handheld mode is on
        (no longer hidden in touch mode) and tints on hover/press/active button.
      * Falls back to the tracked hand transform, then the ray pointer, in
        non-Gorilla Tag games or if the fingertip transform is unavailable.
  - Search feature finished and polished:
      * SEARCH now has the same hover-lift / press-sink animation and color
        states as the other bottom buttons; pressing it (now reliably reachable
        by fingertip) opens the on-panel QWERTY keyboard, lets you type words,
        and DONE runs multi-word search across category, label, id, description,
        group and option values.
      * Results show "[Category] mod", result count and paging; sliders,
        dropdowns and toggles work from search hits. Empty results show a clear
        "No mods matched" description; SEARCH edits the current query, and BACK
        / HOME / a category tab exits search.
  - Injector hardening:
      * The app bootstrap and me.sh both stop stale interactive
        `sh .../me.sh` sessions before swapping the payload or injecting,
        so an old session left behind by an earlier app version cannot
        deploy a stale v4.5.0/v4.9.0 payload after an app update.
      * Injection re-verifies the staged payload library md5 and the deployed
        library md5 in the game's files directory before running the loaders.
  - Bundle/versions updated to v4.9.1:
      * ME-Injector.apk v4.9.1 (versionCode 491), md5
        8694b034c42ffbe5cd1111cc17715d43 (40083809 bytes).
      * ondevice/me-device.zip md5 f8b5feb0b9f7a3b2eda21e61c4f21793
        (40043018 bytes), libIIUniversalMenu.so md5
        8d2c82db923d846dc0cca13815c30121 (14151056 bytes).
      * Patched frida-inject unchanged at md5
        1fac4a9ba8a53a4e3b99a9e867495366 (85804960 bytes).
  - Preserved: authenticated dev.vrfrida untouched, two-stage stealth
    injection, TDiB block, hidden sensorhub/45129 untouched, private/offline
    lobbies only, v4.9 high-contrast UI redesign, existing themes/web GUI/mods.

ME universal v4.9.0 "High-contrast readable menu redesign + reliable payload updates"
------------------------------------------------------------------------------------
  - Whole menu redesign focused on readability and easier mod picking:
      * Floating/world-locked and handheld panels now use near-opaque dark
        navy surfaces (0.965-0.992 alpha, 0.86 only for Galaxy when the ASCII
        background is on), pure-white main labels and high-contrast semantic
        value pills instead of text washing out over the animated background.
      * Larger, bolder typography throughout: 24px bold row labels in a wide
        600px label column, 17px bold value text in 180x32 value pills, 20px
        description titles / 17px description body, larger header title and
        subtitle, larger category/tab text, larger footer/page text and a
        brighter, bolder in-panel keyboard preview.
      * Taller 54px mod rows on a 58px stride (8 slots per page), 42px
        category tabs on a 46px stride, and 56px-tall row hit targets so rows
        are much easier to pick and activate. Header chips, HOME/BACK,
        PREV/NEXT and CLOSE buttons all have larger hit rectangles.
      * Cleaner visual hierarchy: stronger hover/focus/selected glow, bright
        blue hover fills, semantic opaque ON/OFF/cycle value pills, automatic
        dark/white ink on filled selections, wider accent bars, larger page
        scrollbar track/thumb, and the Galaxy ASCII art layer moved behind the
        main panel so it can never sit behind row text.
      * Same 12 categories, 8-slot pages, styles/themes, sub-tabs, dropdowns,
        search keyboard, web GUI and mod set; layout/animation updates in
        ResetAnimatedPositions/AnimateUI/ApplyUiStyle match the new geometry.
  - Reliable Quest payload updates for existing users:
      * ME-Injector.apk now extracts assets/me-device.zip in Java into its
        private app cache and verifies the bundle MD5, VERSION, LIB_MD5,
        FRIDA_MD5, library/engine MD5s and loader files before asking for
        root. The root shell copies the verified files into
        /data/local/tmp/me with standard toybox cp/mv, so updates no longer
        depend on unzip, busybox or GitHub access on the headset.
      * The bootstrap verifies the installed me.sh manifest lines and both
        binary hashes, requires matching .bundle.md5/.menu.version/.payload.ok
        markers, removes stale markers before replacing files, re-verifies
        the installed payload, writes fresh markers only after success, and
        refuses to launch a stale build. APK asset extraction and pinned
        GitHub download remain as secondary fallbacks.
      * ondevice/me.sh extract_bundle/refresh_payload now validate staged
        version, LIB_SIZE/FRIDA_SIZE and hashes, reject older bundles, drop
        the payload sentinel before replacement, replace me.sh atomically,
        and verify the installed files before publishing markers.
  - Bundle/versions updated to v4.9.0:
      * ME-Injector.apk v4.9.0 (versionCode 490), md5
        ecc6d7d0c3c66d2ab299afae75c65bdb (40083809 bytes).
      * ondevice/me-device.zip md5 4412ad51db11e4aaf1f228bff9a5fd11
        (40040034 bytes), libIIUniversalMenu.so md5
        334f39299556addc0014d590244cf40a (14146552 bytes).
      * Patched frida-inject unchanged at md5
        1fac4a9ba8a53a4e3b99a9e867495366 (85804960 bytes).
  - Build/static verification only for this update: library stripped and
    APK rebuilt, shell/Python/Java/JS syntax and bootstrap-shell harness
    checks, ELF64 arm64 export/string and APK bundle/hash checks; no headset
    contact, injection or VR play test was performed.
  - Preserved: authenticated dev.vrfrida untouched, two-stage stealth
    injection, TDiB block, hidden sensorhub/45129 untouched, private/offline
    lobbies only, existing UI styles/web GUI/mod set.

ME universal v4.8.0 "Handheld touch menu ON by default + top-bar button"
-------------------------------------------------------------------------
  - Handheld Gorilla Tag-style menu is now the default and is touch-driven:
      * The library starts in handheld left-hand mode (mode 3). A dedicated
        top-bar button between the title and Search shows "HANDHELD ON" or
        "HANDHELD OFF" and switches live between handheld left hand (3) and
        world lock (0), acting as the in-game Oculus/VR menu button.
      * In handheld mode the panel follows the holding hand, stays angled
        toward the face, and is scaled to 50% of the floating panel (smaller
        tablet feel) while keeping the existing UI theme and layout.
      * The free hand presses the panel directly: hand position is mapped
        into panel-local coordinates and drives hover, press, click and
        slider/scrollbar drag with press/release hysteresis. The ray pointer
        dot, pointer line and trigger clicks are hidden/suppressed while a
        free-hand transform is available; if no hand transform is found the
        old ray pointer remains as a fallback. The in-panel keyboard accepts
        the same touch path. Pointer behavior outside handheld mode (world
        lock, desktop and keyboard navigation) is unchanged.
      * Main > "Handheld Menu (Left Hand)", Settings > "Menu Position",
        Reset All Mods and Reset UI Settings now restore handheld ON (mode 3)
        as the default; Handheld Right, On Left/Right Hand and World Lock
        remain available.
      * Fresh injector preferences default to handheld ON in ME-Injector,
        me.sh (missing/invalid .anchor_mode -> 3, saved values including 0
        preserved, ME_HANDHELD=0 opt-out, ME_HANDHELD=1 / ME_ANCHOR_MODE
        overrides) and desktop tools/universal_injector.py (ME_HANDHELD=0
        disables the default). Saved explicit OFF choices are preserved.
  - Bundle/versions updated to v4.8.0:
      * ME-Injector.apk v4.8.0 (versionCode 480), payload bundle
        51b838d312cd90741bad2276d14d65c2 (40044250 bytes),
        libIIUniversalMenu.so md5 d2566e6bc69c75a42066560b5ade2f10
        (14156616 bytes), ME-Injector.apk md5
        11d920b8e98fc9ce1ad483da0bd52d7b (40083809 bytes).
      * Patched frida-inject unchanged at md5
        1fac4a9ba8a53a4e3b99a9e867495366 (85804960 bytes).
  - Build/static verification only for this update: library and APK
    rebuilt, shell/Python/JS syntax checks, ELF64 arm64 export/string
    checks, bundle/APK hashes checked; no headset injection or VR play
    test was performed.
  - Preserved: UI themes/styles/web GUI, two-stage stealth injection, TDiB
    block, hidden sensorhub/45129 untouched, dev.vrfrida untouched.

ME universal v4.7.0 "Handheld menu toggle in the injectors"
-----------------------------------------------------------
  - Injector handheld menu toggle (in addition to the in-game toggle):
      * ME-Injector.apk now has a large "Handheld menu: OFF/ON" button on
        the main screen.  The choice is saved in app preferences and shown
        before START; ON passes mode 3 (left-hand handheld) to the payload,
        OFF passes mode 0 (world lock).  The root bootstrap writes the mode
        to /data/local/tmp/me/.anchor_mode only after verifying the bundled
        payload version and library MD5, so stale builds are still refused.
      * me.sh reads .anchor_mode (root-only 0600), adds "h" to the
        interactive menu, "sh me.sh handheld [on|off|left|right]" plus
        ME_HANDHELD=1 / ME_ANCHOR_MODE=0..4 env overrides, and reports the
        handheld state in status.  The mode is substituted into
        me_onload.js.in (@ANCHOR_MODE@) for the next injection.
      * Desktop tools/universal_injector.py: press "h" in the interactive
        menu to toggle the handheld menu (shown in the menu and status),
        or set ME_HANDHELD=1; ONLOAD_JS injects the requested mode on the
        next fresh injection.
      * New exported library API IIUniversalSetAnchorMode(int mode) stores
        the requested mode atomically from the stage-2 loader; the Unity
        main thread consumes it in Menu::Tick() via the existing
        SetUiAnchor() (no Unity API calls from the Frida thread).  The
        stage-2 loader logs ME_ANCHOR req/ret/state so the injector can
        confirm the request.
      * In-game behavior is unchanged from v4.6.0: Main > "Handheld Menu
        (Left Hand)" and Settings > "Menu Position" (Handheld Left/Right,
        On Left/Right Hand, World Lock) still switch the mode live.
      * Build/static verification only for this change (library and APK
        builds, sh -n, py_compile, node --check on both loader scripts,
        ELF export/string checks, bundle/APK hash checks); no headset
        injection or VR play test was performed.
  - Bundle/versions updated to v4.7.0:
      * ME-Injector.apk v4.7.0 (versionCode 470), payload bundle
        1f039f197e34b6786b72f62118a23655 (40040866 bytes),
        libIIUniversalMenu.so md5 cc167892954cb69eb2d07a18e2c32bb6
        (14150456 bytes), ME-Injector.apk md5
        dfe139de0e8724bb8967769461239718 (40079713 bytes).
      * Patched frida-inject unchanged at md5
        1fac4a9ba8a53a4e3b99a9e867495366 (85804960 bytes).
  - Preserved: UI/styles/web GUI, two-stage stealth injection, TDiB block,
    hidden sensorhub/45129 untouched, dev.vrfrida untouched.

ME universal v4.6.0 "Handheld GT menu + self-updating Quest payload"
--------------------------------------------------------------------
  - Handheld Gorilla Tag-style menu:
      * New Main > "Handheld Menu (Left Hand)" toggle and new Settings >
        Menu Position choices "Handheld (Left Hand)" and "Handheld (Right
        Hand)" (cycle indices 3 and 4, alongside World Lock / On Left Hand /
        On Right Hand).
      * In handheld mode the panel follows your controller every frame, sits
        just above the hand and stays angled toward your face, scaled to 66%
        so it feels like a held tablet instead of a wall panel. The
        right-hand pointer works unchanged. Turning the toggle off or picking
        World Lock returns to the normal world-locked menu.
      * No live VR testing was performed for this build, as requested.
  - Fixed Quest on-device updates getting stuck on an old build (such as
    4.3.1):
      * me.sh now extracts the full bundle into a staging directory, checks
        the staged library and Frida hashes against the staged script,
        rejects older bundles, and atomically replaces me.sh itself. Older
        4.3.1/4.5 scripts never replaced themselves, so Update Payload (u)
        or the old script could keep running an old build.
      * The payload verification mark now includes the menu version; the
        script reloads itself when updated and reports the new version.
      * ME-Injector.apk v4.6.0 checks bundle MD5 plus menu script version and
        library MD5 before running me.sh. If extraction or verification
        fails it refuses to launch a stale payload and shows a clear error
        instead of silently staying on 4.3.1. After a successful extraction
        it writes .menu.version and re-verifies VERSION/lib md5 before exec.
      * Standalone APK UI updated for Quest: larger two-row action buttons,
        header shows menu + injector versions, larger terminal text, and the
        bundled payload update path is now verified end to end.
  - Bundle/versions updated to v4.6.0:
      * ME-Injector.apk v4.6.0 (versionCode 460), payload bundle
        b26ab2683b24bdd0366a3680599b2314 (40039182 bytes),
        libIIUniversalMenu.so md5 e04e133de7da86089bbc66a3453ab91a
        (14149152 bytes), ME-Injector.apk md5
        64af72c79da24eb473a8b21f96f1d6ad (40075617 bytes).
      * Patched frida-inject unchanged at md5
        1fac4a9ba8a53a4e3b99a9e867495366 (85804960 bytes).
  - Preserved: UI/styles/web GUI, two-stage stealth injection, TDiB block,
    hidden sensorhub/45129 untouched, dev.vrfrida untouched.

ME universal v4.5.0 "Higher-res ASCII galaxy + search + fast GT cosmetics + remote Trolling"
-----------------------------------------------------------------------------------------
  - Higher-quality animated ASCII galaxy background (Galaxy style):
      * Rebuilt the background art from a 48x24 / 288x192 grid using a 5x7
        glyph atlas into an 80x40 grid rasterised at 720x480 (4.3x the
        characters, 6.25x the pixels) with a 12-level 7x10 Consolas-style
        ramp " .:-=+*xX#%@", centred in 9x12 cells with subtle bottom
        scanlines and colour-temperature stars.
      * Richer scene: rotating two-arm log spiral with dust lanes and
        star-forming knots, multi-octave drifting nebula, faint diagonal
        Milky Way band, vignette, arm/core cyan-magenta-gold palette and a
        tapered shooting-star trail every ~14s. Upload rate stays ~9.5 Hz.
      * Live-verified in Gorilla Tag (Quest 3S): "ascii bg: 720x480 texture,
        80x40 chars, 7x10 font, 12 levels" and "first frame drawn (80x40
        chars, 12-level galaxy, 720x480 texture)" with the menu rendering
        normally and no startup errors.
  - Menu search:
      * New SEARCH button in the top bar opens the on-panel keyboard;
        DONE commits, CANCEL backs out, CLEAR/empty exits. Search matches
        case-insensitive multi-word queries across category, mod label, id,
        description, group and cycle-option values in every category.
      * Results replace the current list with paging and result counts;
        Home, Back or any category tab exits search. The sub-tab strip hides
        while search results are shown. Search query/hits are logged.
  - Gorilla Tag cosmetics speed + correctness:
      * Give-all now drives the raw IL2CPP catalog and inventory lists
        directly: _allCosmetics scan, unlockedCosmetics HashSet + concat
        allow-list string, per-slot List<CosmeticItem> appends and wardrobe
        refresh. List appends batch-write structs into the backing array and
        update _size/_version once (fallback to List.Add on growth); HashSet
        Add/Remove MethodRefs are cached per class.
      * Measured in Gorilla Tag with 2245 catalog items: ~420 ms total
        (catalog 23 ms, owned 151 ms, concat 90 ms, lists 137 ms, refresh
        17 ms; was ~11.6 s). Repeat give-all reports owned +0 / lists +0,
        Restore Saved Cosmetics restores lists/concat/owned, and re-giving
        works. Fixed Unity IL2CPP 152-byte CosmeticItem struct offsets and
        full concatStringCosmeticsAllowed read/write.
  - Gorilla Tag pointer aim direction:
      * GT's rightHandTransform is the OpenXR grip pose; live calibration
        showed camera-forward in hand-local space is about (0.04, -0.91,
        0.41). Pointer now aims along -Up + 0.44*Forward (and the fallback
        rotates (0,-1,0.44) by camera*inverse-hand rotation) instead of out
        the palm/back/side.
  - Hand platforms latch while held:
      * Pulling either grip anchors that hand's platform position, rotation
        and size once; while the grip stays held the platform stays fixed in
        place even if the hand moves. Releasing deactivates and clears the
        latch; the next grip-down re-anchors fresh.
  - Injection success verification:
      * PC injector, on-device me.sh and stage-2 loader now require
        IIUniversalIsInitialized(), a mapped libIIUniversalMenu.so and a
        recent UniversalMenu "initialized:" log line for the target PID
        before reporting success. A mapped-but-uninitialized library is
        reported as failure and requires a game restart; fixes false
        "loaded" reports such as the Oculus injector case.
  - Removed emotes:
      * Deleted Emotes.cpp/.hpp from the build, removed BuildEmoteMods and
        all EM:: hooks, and dropped the Emotes category/mods and wheel.
        Categories are now 12 tabs: Settings=8, Server=9, game/Universal=10,
        Trolling=11. No emote or hold-Y wheel behavior remains.
  - Trolling reworked to target other players only:
      * Trolling tab now holds remote-player and lobby pranks; local
        self-pranks/chaos/spawn/grease/admin/room-props entries were removed.
      * Kept target selection controls (Target mode / Prev / Next / Status)
        and added remote actions: Effect Spam, RPC Storm, Prefab Storm at
        Target, Event Burst, Lag Burst, Kick Player plus lobby pranks (Fake
        Presence/Countdown/Broadcast, Event Ping Burst x5, Auto Broadcast,
        Kick Everyone, Lag Everyone). Lag mods build before Trolling so the
        target card is available.
  - Bundle/versions updated to v4.5.0:
      * ME-Injector.apk v4.5.0 (versionCode 450), payload bundle
        720615c3b0885c67a1e0f9452273629b (40036581 bytes),
        libIIUniversalMenu.so md5 748fcde76cb8a8035cb23882ffb7c9d5
        (14137080 bytes), ME-Injector.apk md5
        21817c72061d46aa4cb294552aaa19a3 (40075617 bytes).
      * Patched frida-inject unchanged at md5
        1fac4a9ba8a53a4e3b99a9e867495366 (85804960 bytes).
  - Live verification: fresh Gorilla Tag PID injected once with the cleaned
    v4.5.0 library (12 categories, 681 mods, no emote mods), ASCII background
    720x480/80x40/12-level confirmed, cosmetics give-all/repeat/restore
    verified. In-headset VR checks for pointer direction, hand-platform
    latch, search keyboard interaction and remote Trolling actions in a
    private lobby are still recommended; use private/offline lobbies only.
  - Preserved: UI/styles/web GUI, two-stage stealth injection, TDiB block,
    hidden sensorhub/45129 untouched, dev.vrfrida untouched.

ME universal v4.4.0 "Stealth Frida: hidden agent mapping, threads and process"
-------------------------------------------------------------------------------
  - Made Frida hidden on both the PC injector and the on-device APK/bundle:
      * Patched the bundled arm64 frida-inject 17.32.1 engine in place (same
        size/offsets) so the in-target agent maps as
        /memfd:libart-jit-64.so instead of frida-agent-64.so. Resource names,
        the raw agent SONAME and all exact agent-name strings now use
        libart-jit-*.
      * Renamed the in-target agent threads: gum-js-loop -> JobWorker,
        gmain -> audio, gdbus -> codec, pool-spawner -> UnityWorker,
        pool-%d -> Work-%d. A dummy-process test showed only generic threads
        and no Frida/Gum names, and all agent maps/threads disappeared after
        the injector was stopped.
      * The engine is executed through a hardlink named media.codec inside a
        root-only (0700) /data/local/tmp/me directory, so the helper process
        reports media.codec instead of frida-inject. Temp scripts/logs use
        generic .cache_* names inside the same root-only directory.
      * PC injector backend switched from frida-server to the same on-device
        two-stage frida-inject flow used by me.sh: stage 1 direct
        dlopen(RTLD_NOW), detach; stage 2 fresh attach calls JNI_OnLoad with
        the existing JavaVM, detach. No Frida server, listening port, ADB port
        forward or Python Frida runtime is used for injection.
      * PC menu/status/process viewer now use ADB process inspection and report
        the stealth engine state; "stop" remains only to clean up legacy
        kworker/frida-server processes and the old tcp:27043 forward, never
        harming sensorhub/45129.
      * Updated the API-level patch lookup in both PC and on-device loaders to
        find the libart-jit-* mapping; the embedded agent verification offsets
        are unchanged because the binary was patched in place.
      * Added tools/stealth_patch.py to reproduce the in-place binary patch.
  - Cosmetics tab: auto-detect + give-all-to-self:
      * Renamed the detection action to "Auto-Detect All Cosmetics" and made
        it scan every Gorilla Tag catalog source (allCosmetics, allCosmeticsDict,
        itemLists, PlayFab catalogItems, display-name map) in addition to
        Photon.VR, Fearing Gorilla Rig and the generic IL2CPP scanner.
      * Added "Give All Cosmetics to Myself": auto-detects, then for Gorilla Tag
        appends every catalog id to concatStringCosmeticsAllowed, adds every
        item to unlockedCosmetics plus unlockedHats/Faces/Badges/Holdable,
        flips owned/cost flags and refreshes the wardrobe. Generic games use
        the unlock/owned path; Photon.VR/Fearing Gorilla report that all items
        are already wearable. Restore Saved Cosmetics undoes the changes.
      * Added Gorilla Tag unequip/clear through RemoveCosmeticItemFromSet and
        dictionary-value extraction for generic cosmetic catalogs.
  - Bundle/versions updated to v4.4.0:
      * ME-Injector.apk v4.4.0 (versionCode 440), payload bundle
        bf57b56a1a1733622bb0eb17c6be29bb, libIIUniversalMenu.so md5
        78d918f9647d0ff2b502e425d20cc3d4 (14438048 bytes).
      * Patched frida-inject md5 1fac4a9ba8a53a4e3b99a9e867495366
        (85804960 bytes).
  - Preserved: UI/styles/web GUI, 64 emotes + hold-Y Emote Wheel, two-stage
    injection, targeted lag mods, TDiB block, hidden sensorhub/45129 untouched,
    and dev.vrfrida untouched.

ME universal v4.3.2 "Gorilla Tag aim fix + open-menu lag fix"
----------------------------------------------------------------
  - Fixed the Gorilla Tag pointer aiming out the back of the hand:
      * Gorilla Tag's right-hand controller transform is the OpenXR grip
        pose: +Z runs up the handle, +X points out the back of the gorilla
        hand, and -X points out the palm/front of the hand. v4.3.1 aimed
        with +Z (straight up); the first v4.3.2 build aimed with +X (out the
        back of the hand). The menu now aims with -X on Gorilla Tag, so the
        pointer comes out the front of the hand; other games keep +Z.
      * The ControllerInputPoller fallback now maps right-hand poses through
        camQ * inverse(headRot) instead of camQ alone (the old formula was
        wrong whenever the head was turned) and uses the same -X aim axis on
        Gorilla Tag.
      * The -X axis was confirmed live in Gorilla Tag from the controller
        and hand-bone hierarchy (palm/front = controller -X). This build
        uses that axis; restart Gorilla Tag and re-inject to pick it up.
  - Fixed menu-open lag / FPS drops while the menu is open:
      * Cached per-category sub-tab group names and visible-mod lists (were
        rebuilt as heap vectors dozens of times per frame).
      * Cached UI RectTransform positions/sizes, transform scales and
        per-widget colors so unchanged writes are skipped.
      * Split structural animation from the always-on ambient layer: once
        the open animation settles, the layout pass snaps once and stops
        repositioning every widget each frame; ambient breathing and the
        pointer pulse stay in a lightweight cached layer.
      * Throttled non-forced color refreshes (~12.5 Hz, ~9 Hz with Reduce
        Motion); clicks, hovers, layout changes, notifications and themes
        still refresh immediately.
      * Throttled the galaxy ASCII background texture upload (~9.5 Hz
        instead of ~18 Hz), cached pointer dot/line updates, and snapped
        keyboard hover states so settled keys stop changing.
      * Live-verified in Gorilla Tag: menu open ~87 FPS vs ~84 FPS closed
        (within noise, Quest 90 Hz target) with no per-frame slowdown.
  - Standalone on-device injector updated for v4.3.2:
      * ME-Injector.apk now bundles the v4.3.2 payload and reports version
        4.3.2 (versionCode 432), so the old v4.1.5 payload is replaced on
        the next START.
      * Root launch tries su plus the common KernelSU / Magisk paths and
        adds a Root help button. If a su-hiding module such as ReBalance SU
        Hider blocks the request, the app explains how to grant ME Injector
        in SukiSU / KernelSU / Magisk and retry.
      * me.sh tries the same su paths and prints the same grant guidance.
  - Version text/header updated to v4.3.2.

ME universal v4.3.1 "Unity 6 menu scale fix + Frida 17 JS fix"
----------------------------------------------------------------
  - Fixed the menu appearing gigantic and lagging the whole game on Unity 6
    builds (reproduced in Dumb Fun Sandbox 6000.1.0f1 and Gorilla Tag
    6000.2.9f1; live-verified in Gorilla Tag at 13 tabs / 743 mods):
      * IsPlausibleObject() read the IL2CPP class name at a hardcoded
        Il2CppClass+0x10 offset. Unity 6 moved it, so every Transform check
        failed and SetPosition/SetRotation/SetLocalScale silently did nothing.
        The menu root stayed at world origin with localScale 1 (a ~1084 metre
        canvas) instead of being placed 1.3 m in front of the camera at scale
        0.0008, which caused massive overdraw and FPS drops.
      * It now asks the game's own il2cpp_class_get_name() via the already
        resolved IL2CPP API (after a readability check on the class pointer),
        so it works on Unity 2022/2023 and Unity 6 without raw offsets.
      * Added one startup log line: "ui root: tr=... plausible=1
        scale=(0.0007,...)" so scale issues are visible immediately.
  - Fixed the PC and on-device two-stage loaders on Frida 17.32.1:
      * Frida 17 removed Memory.readByteArray(ptr, len); the Android 14
        agent API-level patch failed at stage 1 with
        "dlopen failed: agent API-level patch failed: TypeError: not a function".
      * Both loaders now use ptr.readByteArray(len) directly. Verified live on
        Dumb Fun Sandbox (13 tabs / 712 mods) and Gorilla Tag (13 tabs /
        743 mods) with no restart.
      * Note: an already-open InjectMenu window keeps the old script in
        memory; close and reopen InjectMenu.bat to pick up the fix.
  - Version text/header updated to v4.3.1.

ME universal v4.3.0 "Game lag: real RPCs, effects + prefab storm"
----------------------------------------------------------------
  - Game-lag rework (cat 12, "Lag"): lag now aims at the target player's
    own game instead of only sending dummy network traffic:
      * Game RPC Storm (targeted): discovers real networked RPC methods on
        every PhotonView (observed components first, then any MonoBehaviour on
        the same GameObject) and calls PhotonView.RPC with the real method
        name and valid default arguments for the selected player(s). The
        target's client executes the game's own effect/sound/gameplay code
        repeatedly, causing FPS drops, GC churn and stutter. Methods marked
        [PunRPC] / Photon.RPC are preferred when the IL2CPP build exports
        il2cpp_custom_attrs_* (symbols added to the suffix whitelist);
        otherwise a name heuristic (rpc/play/sound/effect/particle/anim...)
        is used. Engine callbacks and dangerous names (kick, disconnect,
        destroy, save/load, purchase, teleport, damage, kill, respawn, ...)
        are filtered out, and parameters are limited to bool/int/float/
        string/Vector2-4/Quaternion/Color.
      * Game Effect Spam (targeted): the same real RPC discovery restricted
        to effect/sound/particle/animation methods, with payload-sized string
        arguments to maximize per-call load on the target.
      * Game Prefab Storm (lobby-wide): spawns auto-detected safe networked
        prefabs (reusing the Net Spawner prefab-key scanner) at the target
        player's position and recycles them through PhotonNetwork.Destroy to
        keep the target's game instantiating/rendering/physics-simulating.
        It keeps its own tracking list and never deletes objects from the
        normal Net Spawner tab.
      * Lag Method now lists Auto (game load first), Game RPC Storm, Game
        Effect Spam, Game Prefab Storm, Photon Targeted Events, Photon Raw
        RPC Flood, Mirror Message Flood, Netcode RPC Flood and Generic Sync
        Storm. Auto prefers real game RPCs, then prefab storm, then legacy
        Photon events; Mirror/Netcode/Generic backends keep their existing
        floods. Payload Size also pads Effect Spam strings.
      * New actions: Scan Game RPCs (reports total/effect/confirmed counts and
        example names), Cleanup Game Prefab Storm, and Stop Lag now also
        removes storm prefabs. Status shows discovered RPC/prefab counts.
      * RPC/effect discovery is throttled (10-20 s rescans; the heavier
        all-MonoBehaviour fallback at most once a minute) so scanning does
        not itself add local hitches. Targeted RPCs reuse pinned argument
        arrays and back off failing entries after three rejections.
  - Version text/header and injector UI updated to v4.3.0. Live in-game
    validation of the new game-lag methods was not possible in this build
    environment (no root / private lobby available), so treat them as
    best-effort until tested in a private lobby.
  - WARNING: private/offline lobbies only. Game Prefab Storm also loads your
    own client, and heavy RPC/effect floods can freeze or disconnect other
    players.

ME universal v4.2.0 "Auto cosmetics + targeted network lag"
-----------------------------------------------------------
  - Client-side cleanup: the old random-gun / monster-spawner rows and the
    local-only troll and fun spawner rows are no longer registered. Cat 3 is
    now "Cosmetics", cat 8 is "Emotes" and cat 12 is "Lag". The universal
    platform mods moved into Movement (cat 1), and every registration is
    filtered by ID so a stray old call cannot bring a removed row back.
  - Auto-detected in-game cosmetics (cat 3) use each game's own wardrobe
    system instead of generic self-visuals:
      * Gorilla Tag: GorillaNetworking.CosmeticsController inventory, worn
        set, ApplyCosmeticItemToSet, UpdateWornCosmetics and UnlockItem
        variants; entry owned/unlocked flags and costs are edited only when
        their real field type matches.
      * The Day It Began: Photon.VR manager Cosmetics dictionary and
        CosmeticSlots, SetCosmetic/SetCosmetics, with the game's NOTHING
        sentinel respected.
      * Fearing Gorilla: local Rig equipped badge/face/hat/holdable and the
        preview fields, synced through Rig.kob with the original strings
        saved for restore.
      * Any other Unity IL2CPP game: a reflection scanner looks for
        cosmetic/wardrobe/outfit/loadout/skin classes, catalog getters and
        arrays/lists/dictionaries, Wear/Equip/Set/Adopt methods, unlock
        methods or owned flags, equipped string fields and save/restore.
      * Mods: Detect / Status / Rescan / Diag, Unlock All / Clear-Unequip
        All / Restore Saved, Preset cycle/random/clear, Auto Cycle / Auto
        Random + interval, Slot/Item next/prev, Equip Selected/Next,
        Unequip Current Slot, Unlock Selected, Show Selection/Catalog.
  - Targeted network lag (cat 12) works on the detected network backend and
    can lag everyone, the nearest player, the player you are aiming at, or a
    selected player:
      * Target mode All / Nearest / Aimed / Selected, Next/Prev Target and
        Status.
      * Method Auto / Photon Targeted Events / Photon RPC Storm / Mirror
        Message Flood / Netcode RPC Flood / Generic Sync Storm, plus payload
        size, intensity and interval controls, a Lag Flood toggle, a one-shot
        burst and Stop/Reset.
      * Photon uses RaiseEvent with TargetActors and padded Hashtable
        payloads; Photon RPCs use PhotonView.RPC with Player/RpcTarget
        overloads; Mirror uses connection.Send byte[]/ArraySegment<byte>;
        Netcode calls zero-argument NetworkBehaviour RPCs; Svyaz/other
        backends fall back to their send/sync methods. All method pointers
        are validated (offset 0 or the newer offset 8 with the name at
        offset 24) before they are called.
  - Unity compatibility hardening: every reflected type/method/field access
    now validates readable and executable memory through /proc/self/maps,
    handles BYREF/PTR wrappers, accepts the newer MethodInfo layout only when
    its name matches, tolerates missing optional GC-handle/resolve-icall
    exports, and falls back to Resources.FindObjectsOfTypeAll when the old
    FindObjectsOfType overload is stripped. Transform getters/setters now
    reject implausible/stale object pointers before they reach libunity.
  - Frida stability fix: on Android 14+ the Frida 17.32.1 agent's legacy
    __system_property_get("ro.build.version.sdk") call returns the
    "Must use __system_property_read_callback() to read" placeholder, so the
    agent caches API level 0 and can crash in gum-js-loop or hand Unity bad
    pointers. Both injectors now read the real SDK level, locate the mapped
    frida-agent, verify the expected ELF/rodata/code bytes and patch the
    cached value before any Frida module or memory enumeration. If the patch
    cannot be verified the injector aborts cleanly instead of loading.
  - Mod counts now depend on the detected game and the curated categories;
    the header/status line shows the live count. The old 988 union / 854 on
    The Day It Began totals no longer apply because client-side rows were
    removed and the auto-detected cosmetic/lag rows were added. Header
    subtitle reads v4.2.0.

ME universal v4.0 "huge update"
------------------------------
  - 878 mods total (215 new since v3.6): 30 UI themes, 11 menu styles,
    16 synthesized interface sounds and 6 UI sound packs.
  - New Server sub-tabs: Admin & Owner, Room Control, Sync & Events,
    Players, Net Prefabs and Server Tools.
  - New game-tab network sub-tabs: TDiB Network & Identity, GT Rig Sync,
    GT Room & Network, FG Network and AC Network.
  - Always-on Web GUI with full menu control (see below).
  - Universal Admin/Owner privilege giver: best-effort Photon custom
    properties (admin/isAdmin, owner/isOwner, role, rank, permissions,
    privilege, level, ...) plus local bool/int field patching. It also
    requests master client while enabled. PRIVATE LOBBIES ONLY. Many games
    ignore these keys; online use can get your account banned.
  - Extra UI polish: ambient animations, reactive glow, page transitions,
    extra themes/styles/sound packs and startup/tab/slider sounds.
    Reduce Motion, Animation Speed and all sound volume controls still work.

ME universal v4.1.1 "Trolling + Home/Back + admin crash fix"
------------------------------------------------------------
  - Hotfix (v4.1.1): fixed the SIGSEGV when enabling Admin / Owner
    Privileges (`srv_admin_priv`) or clearing room properties. Photon's
    Hashtable helpers now call IL2CPP method pointers directly instead of
    il2cpp_runtime_invoke (which crashed inside Hashtable.Add), pick the
    object overloads of set_Item/Add/ContainsKey/get_Item/Remove instead of
    the byte-key shortcuts, and never send null values inside a property
    table (a Photon SetCustomProperties entry scan crashed on null entries;
    missing saved keys are reset with boxed false / 0 instead). Verified
    live on The Day It Began: ON/OFF, privilege mode cycles, status/props
    actions, Trolling admin on/off, room-props actions and Reset all stay
    crash-free.
  - 916 mods total (38 new since v4.0: 37 in the new Trolling tab plus an
    "About ME universal v4.1.1" status action in Main).
  - New Trolling tab (#13 in the sidebar, after the game tab) with three
    sub-tabs:
      Chaos & Auras  - Chaos Aura toggle with a 0.2-3.0s interval slider
                       (default 0.8s), Launch Nearby Objects, Push/Pull
                       Aura Pulse, Shockwave Outward/Inward, Freeze Nearby
                       and Slow Nearby Objects.
      Spawn Pranks   - Auto Fireworks Show toggle, Fireworks Surprise,
                       Ball Pit Around Me, Ball Shower at Aim, Cube Shower
                       at Aim, Rainbow Ball/Cube at Aim, Wall in Front of
                       Aim, Platform at Feet, Grease Nearby Objects toggle
                       and Clean Up My Pranks.
      Network Pranks - Fake Presence/Countdown/Broadcast events, Event
                       Ping Burst x5, Auto Broadcast Events, Kick/Lag
                       Everyone, Grab Master Client, Disconnect/Reconnect/
                       Rejoin, Enable/Disable Admin + Owner Giver, Show
                       Player List, Tag/Clear/Show ME Room Properties.
                       PRIVATE LOBBIES ONLY - account-ban risk.
  - New bottom-left HOME and BACK buttons between the category rail and
    the status card: HOME jumps to the Main tab, first sub-tab and page 1;
    BACK walks back through up to 24 previous tab, sub-tab and page
    changes. Both work with the in-game pointer and from the web GUI Menu
    tab (Home/Back buttons, /api/menu actions "home" and "back").
  - Sidebar category rows are now compact 44px steps with 40-42px style
    heights so all 13 tabs plus Home/Back and the status card fit cleanly
    in every theme and menu style. Header subtitle reads v4.1.1.
  - Trolling network pranks carry the same private-lobby / account-ban
    warning as the Server tab tools.

ME universal v4.1.2 "Dropdown selectors + net spawn ABI fix"
-----------------------------------------------------------
  - New reusable dropdown selector:
      * VR: clicking a dropdown row opens a modal option-list popup over the
        mod list (7 visible rows, scrollbar when there are more). Point and
        pull the trigger to choose an option; R-Stick / Up-Down (or
        PageUp/PageDown) scrolls long lists; click outside the list, press
        Back/Home, or close the menu to cancel. The selected option is marked
        with ">" and the row pill always shows the current value.
      * Web GUI Menu Control: dropdown mods are rendered as a <select> that
        posts action=set (reusing the existing cycle setter); /api/menu now
        emits "type":"dropdown" plus "dropdown":true alongside cycleIndex,
        values and value.
  - Converted 15 multi-option settings to dropdowns: Net Spawn Target, UI
    Theme (30 themes), Menu Style (11 styles), Menu Position, Page Transition
    Style, Menu Scale, Menu Distance, ESP Color Mode, Camera FOV, Far Clip
    Plane, UI Sound Pack, Soundboard: Select Sound, Soundboard: Custom Sound,
    Fly Mode and Privilege Mode.
  - Net Spawn Target is now a proper dropdown backed by the scanned
    networked prefab names plus the common fallback names. Rescanning or
    selecting in either VR or the web GUI keeps the list, index and row value
    in sync.
  - Fixed the live SIGBUS/SIGSEGV crash in the net prefab spawner
    (NetSpawnAt / Destroy Spawned): il2cpp_runtime_invoke reference-type
    arguments must be raw object pointers, not pointers to pointers. The same
    ABI audit fixed other reference-arg call sites (room/network helpers,
    Photon custom properties, admin privilege helpers and Hashtable CopyTo).
    Verified live on The Day It Began: prefab rescan and target selection,
    aim/front/feet/room/scene spawn attempts and Destroy Spawned now report
    graceful OK/FAILED notifications instead of crashing; admin ON/OFF stays
    crash-free. PRIVATE LOBBIES ONLY - spawning and admin tools risk account
    bans.
  - Mod counts and IDs are unchanged (916 union / 782 on The Day It Began,
    37 Trolling mods); header subtitle reads v4.1.2.

ME universal v4.1.3 "Bigger top tabs + pool-aware net prefab spawner"
--------------------------------------------------------------------
  - Top sub-tab strip is much more visible:
      * Sub-tab buttons are now 38px tall (was 26px), bold 16px labels with
        best-fit down to 10px, wider 8px gaps, high-contrast tinted fills in
        every menu style, near-white inactive text and a thick 5px bright
        underline on every tab. The active tab gets a bright accent fill with
        automatic dark or white text chosen by luminance so all 30 themes stay
        readable.
      * Toast notifications / the BIND MODE prompt now draw ABOVE the sub-tab
        strip in the same slot (opaque dark-tinted pill with luminance-picked
        text, or amber for bind mode) instead of being covered by the tabs.
        The permanent hint pill is hidden while a sub-tab strip is shown (the
        CONTROLS card in the sidebar already lists the controls).
  - Net prefab scanner / spawner fixes:
      * The scanner strips Unity instance suffixes (" (2)", "(Clone)") so
        scanned names are canonical prefab names, and falls back from
        PhotonView to Unity.Netcode NetworkObject when no PhotonView exists.
      * Rescan / Scan & List now read the real Photon prefab pool via
        PhotonNetwork.PrefabPool (dictionary/list/array string keys, walking
        wrapper fields such as ArmoryPrefabPool.inner) and loaded
        ScriptableObject prefab catalogs (item lists with a GameObject prefab
        field, an id getter like get_NetworkId and a static prefix such as
        "Armory/"), verifying candidate keys with Resources.Load. Real pool
        keys are listed first in Net Spawn Target; canonical scanned scene
        names are mapped onto matching pool keys; the old Cube/Sphere/...
        fallback names are only appended when no pool keys can be found.
      * The selected target is preserved by name across rescans (including
        mapping a scene name onto its full pool key), and spawns resolve a
        display name to its pool key before calling PhotonNetwork.Instantiate.
      * Spawn actions pre-check PhotonNetwork.InRoom (and IsMasterClient for
        Room/Scene objects) and report the real exception message in the
        notification and log instead of an opaque failure.
      * Spawned objects are tracked with pinned GC handles (up to 128) and
        Destroy Spawned calls PhotonNetwork.Destroy(GameObject) specifically
        (exact overload), logging and counting any per-object failures.
  - Mod counts and IDs are unchanged (916 union / 782 on The Day It Began,
    37 Trolling mods); header subtitle reads v4.1.3.

ME universal v4.1.5 "Hold-Y Emote Wheel"
----------------------------------------
  - Emote Wheel (Fortnite-style) now opens only while you hold Y on the
    left Touch controller (or the desktop Y key) with the main menu
    closed. Release Y to hide the wheel; the active emote and its song
    keep playing. The wheel still needs its "Emote Wheel (Fortnite-style)"
    toggle enabled and still hides while the menu is open or closing.
  - While holding Y, aim with the right-hand pointer and pull Trigger on
    an emote slot to play it; "<" / ">" flip the 8 pages of 8 emotes,
    RANDOM plays any of the 64, the centre hub stops the current emote
    (or starts a random one when idle), and X turns the wheel toggle off
    without stopping the emote. Placement in front of the camera, theme
    colours and all 64 emotes / mic-routed songs are unchanged.
  - Enabling the toggle now shows a "Hold Y (menu closed) to open the
    Emote Wheel" toast. Mod counts remain 988 union / 854 on The Day It
    Began (72 new); header subtitle reads v4.1.5.

ME universal v4.1.4 "Fortnite-style emote wheel + 64 synced emote songs"
-----------------------------------------------------------------------
  - New Fun-tab groups "Emote Wheel" and "Emotes" (72 new mods: 8 wheel /
    control mods + 64 emote actions):
      * "Emote Wheel (Fortnite-style)" toggle enables a world-space radial
        wheel in front of the camera while the menu is closed (opened by
        holding Y from v4.1.5). 8 emotes
        per page on an 8-page wheel (64 emotes total), styled with the
        active theme's colours and rounded corners. Point at a slot and
        pull Trigger to play that emote and its song; "<" / ">" flip
        pages, RANDOM plays any of the 64, the centre hub stops the
        current emote (or starts a random one when idle), and X hides
        the wheel without stopping the emote. The wheel follows the
        headset camera and hides whenever the main menu is open or
        closing.
      * Wheel controls also available as normal mods: Previous Page,
        Next Page, Random Emote, Stop Current Emote, Emote Song Output
        (dropdown: Local + Mic / Local Only / Mute Songs), Emote
        Animation Speed (0.5x-2.0x slider) and Loop Current Emote.
      * 64 emotes including Billy Bounce, Floss, Dab, Orange Justice,
        Take the L, Best Mates, Electro Shuffle, Fresh, Reanimated,
        Ride the Pony, Default Dance, Hype, Llama Bell, Scenario,
        Rollie, Windmill, Robot, Breakdown, Star Power, Glitter,
        Groove Jam, Slide Step, T-Pose, Salute, Clap, Wave, Cheer,
        Disco, Twist, Pop Lock, Freeze, Bow, Cross Step, Wind Up,
        Heart Hands, Push It, Twirl, Roof Raiser, Wiggle, Mannequin,
        Shimmy Pop, Bounce Pump, Slow Sway, Victory Pose, Running Man,
        Parade Wave, Arm Cross, Windmill Spin, Robo Box, Robot Glide,
        Spotlight, Rope Twirl, Heart Pop, Twin Push, Cheer Jump,
        Dab Switch, Jazz Hands, Disco Point, Floss Party, Bounce Bass,
        Salute Spin, Freeze Frame, Grand Bow and Final Groove. Every
        emote is an "Emote: <name>" action mod with its own pose routine
        and its own song.
  - Original procedural chiptune songs (no bundled audio files, nothing
    sampled or transcribed from existing music): 16 kHz mono float PCM
    generated on demand with square/triangle/saw leads, bass, arpeggios
    and kick/noise drums, matched to each emote's tempo and duration.
    Only the 8 most recently used songs stay cached (~5 MB total), so
    the portable folder and APK stay small.
  - Emote songs play through your microphone by default: "Local + Mic"
    starts the headset preview and routes the same synthetic PCM through
    the local Svyaz voice microphone (existing soundboard mic-swap path,
    Opus 64 kbps) so other players hear the song while the emote happens;
    both outputs stop when the emote ends (or loop with Loop Current
    Emote). If the mic path is unavailable (not in a lobby / mic not
    active) the song still plays locally and the toast reports it.
    "Local Only" skips the mic; "Mute Songs" animates silently.
  - Emotes animate the local avatar rig where present (Kord avatar
    head/hands, Gorilla Tag VRMap override targets, Fearing Gorilla
    IKRigger override targets, or generic head/hand transforms),
    adding root-relative limb offsets on top of live player movement and
    restoring the saved local position/rotation/scale on stop, reset,
    rig loss or scene change.
  - Mod counts: 988 union / 854 on The Day It Began (72 new); header
    subtitle reads v4.1.4.

What is in this folder
----------------------
  ConnectHeadset.bat       Windows auto-connect launcher (USB or Wi-Fi).
  connect_headset.sh       Linux auto-connect launcher.
  tools\connect_headset.py Auto-connect logic (USB, saved IP, mDNS, LAN scan).
  headset_ip.txt           Saved wireless ADB address (created after a
                           successful Wi-Fi connect; safe to delete).
  platform-tools\          Windows ADB (adb.exe + AdbWinApi.dll + AdbWinUsbApi.dll).
  platform-tools-linux\    Linux ADB (x86_64). Both are used automatically.
  frida-server\            Legacy Frida server archive kept for older builds;
                           the stealth injector never unpacks or starts it.
  tools\vendor\            Optional legacy Frida Python runtime for Windows
                           (17.32.1, win_amd64, abi3 - Python 3.7+). Not needed
                           for stealth injection; only checked by "check".
  tools\vendor-linux\      Optional legacy Frida Python runtime for Linux x86_64.
  tools\frida_runtime.json Sizes and SHA-256 hashes for the optional legacy
                           runtime/server archives.
  tools\stealth_patch.py   Reproducible in-place patcher for arm64 frida-inject
                           (libart-jit-* mapping, generic thread names).
  tools\universal_injector.py   Injector logic (ADB deploy + stealth two-stage
                           injection: direct dlopen, then JNI_OnLoad; no server).
  InjectMenu.bat           Windows launcher (prefers "py -3").
  injectmenu.sh            Linux launcher.
  libIIUniversalMenu.so    Built arm64 menu library used for injection.
  ME-universal.apk         Legacy optional APK wrapper (v4.1.5). It is NOT
                           installed on the headset and NOT needed for
                           injection. For the standalone on-device root
                           injector use android-injector\ME-Injector.apk
                           (v4.9.7, bundles the same payload as me-device.zip).
  android-injector\        Standalone root-wrapper APK project + signed
                           ME-Injector.apk (root/su required, no PC needed).
  ondevice\                On-device arm64 stealth bundle (me-device.zip,
                           me.sh, COMMAND.txt) for rooted Quest / Android shells.
  app\src\, gradle\, ...   Source and Gradle project for rebuilding.
  pavlov-menu\             Standalone Pavlov/UE 5.1 OpenXR port source,
                           build.ps1, Frida spawn loader and test harness
                           (offline-validated; see pavlov-menu\README.md).

  The patched stealth engine is unpacked once into the user cache:
    Windows: %LOCALAPPDATA%\MEUniversal\
    Linux:   ~/.cache/me-universal/ (or $ME_CACHE_DIR)
  Deleting that cache is safe; it is recreated on the next run. The cache is
  outside the portable folder, so the folder stays about 175 MB instead of
  about 1 GB. Build caches (.gradle, .idea, app\build, app\.cxx) and unused
  non-arm64 OpenSSL libraries were removed; the final .so and APK are kept at
  the top level.

Injection and compatibility notes
---------------------------------
  - The menu library is loaded with a direct dlopen(RTLD_NOW) and JNI_OnLoad is
    called from a separate stealth attach.  Module.load() runs on the injected
    agent's JS thread and crashes Unity IL2CPP games, so it is not used.
  - Both injectors use the patched frida-inject over a short-lived on-device
    attach. No Frida server, listening port or ADB port forward is created.
    The agent maps as libart-jit-64.so, uses generic thread names, and the
    helper process is media.codec inside the root-only payload directory.
  - On Android 14+ both injectors patch the agent's cached API level before the
    agent enumerates modules.  The patch is verified against the bundled
    libart-jit agent ELF and is aborted cleanly on an unexpected build.
  - Library deployment verifies the remote MD5 and requires root (su).  A
    checksum mismatch stops before injection instead of loading a truncated
    or stale library.
  - Game launch uses "cmd activity start-activity" plus ADB ps polling (the
    same flow as the on-device injector); no early Frida attach or legacy
    zygote64 (zymbiote) repair is performed on the stealth path.
  - Animal Company (Unity 6000.3) uses GorillaLocomotion / NetPlayer /
    PlayerController bindings and pointer-sized IL2CPP GC handles.  Local
    player, movement, long arms and speed boost bind in the main menu; ESP and
    other NetPlayer features bind once you are in a lobby.
  - Stealth injection needs no cleanup: both stages detach and remove their
    temp scripts/logs.  "stop" is kept only to clean up legacy servers/forwards
    from older injector versions; it targets kworker/frida-server and the old
    tcp:27043 forward only. The hidden "sensorhub" server and its existing
    tcp:45129 forward are never killed or removed.
  - JNI_OnLoad return values are validated; if the process dies after loading,
    the injector prints recent UniversalMenu logcat lines automatically.
  - The injector never modifies installed APKs/OBBs, never restarts a game
    that already has the menu loaded without asking, and never kills a hidden
    "sensorhub" Frida server or removes its existing ADB forward.
  - Visible branding is "ME universal" / "ME"; internal symbols and files keep
    their original names.
  - A separate standalone Pavlov (Unreal Engine 5.1 / OpenXR) adaptation lives
    in pavlov-menu\ (source, build.ps1, Frida spawn loader, test harness and
    its own README.md). See the Pavlov section below.

Pavlov Shack (Unreal Engine 5.1 / OpenXR) - pavlov-menu\
-------------------------------------------------------
  - Separate arm64 library (libIIPavlovMenu.so) and spawn-time Frida loader
    for com.vankrupt.pavlov; in-VR menu branded "ME (Pavlov)". It does not
    replace libIIUniversalMenu.so or change the Unity/Quest injector or web
    GUI. Private/offline lobbies only.
  - Build from pavlov-menu\ with "powershell -File build.ps1 -Clean" (NDK r27c
    + CMake 3.22.1); output is build\libIIPavlovMenu.stripped.so.
  - Quick inject: double-click pavlov-menu\InjectPavlov.bat while the headset
    is connected over ADB. It finds the device, starts frida-server on port
    27043 if needed (su), force-stops and spawns Pavlov, and loads the menu.
    Keep the console window open while playing. Optional IP argument:
    "InjectPavlov.bat 192.168.1.50". Requires Python 3 with frida installed.
  - Live test harness: "python frida\pavlov_test.py --seconds 20" from
    pavlov-menu\ (requires rooted headset, adb, Python frida; default serial
    10.0.0.49:5555, override with --serial). The harness force-stops Pavlov
    and injects at spawn; never inject into an already-running/injected
    process.
  - Overlay OpenXR bindings are merged into the game's
    xrSuggestInteractionProfileBindings call (game bindings preserved), so
    controllers keep working in-game with the overlay loaded. Verified live.
  - UE 5.1 FName decoding fixed (128 KB name blocks, high-16-bit block index,
    offset/2); live discovery resolves GObjects, 35 name blocks, local
    PlayerController/Pawn/MovementComponent and PlayerCameraManager.
  - Curated registry: 12 categories / 104 mods. Jump-based mods removed (no
    jump in Pavlov). Main tab is a dashboard with quick cards (Aimbot, Silent
    Aim, Player ESP, ESP Boxes, God Mode, One Shot Kill, Infinite Ammo, Fly
    Mode), quick actions, diagnostics and controls.
  - v0.2.2 ESP redesign: markers and skeleton are now world-space and projected
    per eye through the live OpenXR views/FOVs (two transparent swapchains,
    LEFT/RIGHT composition quads), instead of a head-locked screen. Live
    skeleton sampling uses each avatar's skeletal mesh bones/bounds with
    HeadCamera/root fallbacks; Visuals > ESP Skeleton draws the bone figure.
    Verified live: dual-eye pipeline (espEyes=2, 2 layers/frame, ~0.2-0.3 ms,
    clean stop on disable). Visible markers/skeletons still need a private
    match with real players (lobby only has ghost pawns).
  - v0.2.2 combat/weapon upgrades: bullet ownership checks all local links
    (Shooter/Owner/Outer/controller/held gun + GunClass proximity fallback)
    with per-tick rescans while the trigger is held; Aimbot/Silent Aim use a
    selectable Aim Bone (Head/Neck/Chest/Pelvis), Aim Lead and Skip Dead
    Targets. New Weapons mods: Rapid Fire, Fire Rate (1x-16x/Max), Fast
    Reload, Hair Trigger, Recoil/Spread multipliers, Magazine Capacity.
    New Movement mod: Acceleration (MaxAcceleration, mapped 11/11).
  - v0.2.3 offline expansion (no live device testing): +19 mods (total 100 /
    12 categories). Combat: Aim Strength, Target Priority (Angle/Nearest/
    Lowest HP), independent Aimbot Range, Bullet Speed, Bullet Range
    (MaxLifeSpan), No Bullet Drop (ProjectileGravityScale) and Impact Force.
    Weapons: Visual Recoil, Reload Speed, Fast Bolt, Muzzle Flash Size and
    Magazine Eject Force. Interaction: Easy Mag Slide. Player: Ignore Slow
    Effects. Movement: Steep Slopes and Air Momentum (mapped 15/15). Visuals:
    Enemies Only ESP and Hide Dead Players. Engine: Log Held Weapon Props.
    All drive validated reflected fields with captured baseline restore;
    static build/registry checks pass.
  - v0.2.4 offline fixes/expansion (no live device testing): Infinite Ammo
    held-gun resolution fixed (VRItemController.Pickup first, Grabbed fallback,
    VRMagazine.Gun wrapper, VRGun class-chain validation, local ownership and
    last-gun cache) and refill hardened (magazine to MaxBullets, VRGunState
    per-chamber bitmask instead of chamber count, ActiveChamber bounds,
    bBulletInChamber/bHammerReady=1, bBoltLocked/bChargingLocked=0, transient
    burst/slide/bolt timers cleared). Fly Mode rewritten to proper MOVE_Flying
    with overlay-owned thumbsticks: left stick horizontal relative to HMD look,
    right stick Y ascend/descend, both triggers free for shooting, hover while
    menu is open, full MovementMode/CustomMovementMode/bCheatFlying/Velocity/
    MaxFlySpeed/BrakingDecelerationFlying restore (and safe no-op if mode or
    Velocity fields cannot be resolved). +4 mods (total 104 / 12 categories):
    Sprint Acceleration, ADS Move Speed, No Fall Damage (PavlovMovementComponent
    bApplyFallDamage/FallDamage plus local PavlovGameState bNoFallDamage) and
    Vehicle Damage (VRBullet.VehicleDamage). Mapped movement bindings 21/21.
    Static build, mod-registry and synthetic UE simulation checks pass; no live
    headset testing was performed for v0.2.3 or v0.2.4.
  - Live-validated in a headset lobby (v0.2.0-v0.2.2): Infinite Cash, Instant
    Respawn, legacy gravity-based Fly Mode (v0.2.0; the v0.2.4 MOVE_Flying
    redesign is offline-validated only), Move/Sprint/Crouch speeds, Slow Walk,
    Full Air Control, Zero Friction, Ice Skating, High Step Height, Instant
    Stop, Field of View, per-eye ESP layer pipeline (counters advancing, no
    errors, clean stop) and full baseline restore; the v0.2.2 mod rows were
    live paged/toggled/cycled in-menu.
  - Combat/Weapons (projectile Aimbot/Silent Aim, One Shot Kill, Damage
    Multiplier, No Recoil, No Spread, Full Penetration, ammo/magazine/fire
    rate mods), Player health/armor mods and on-player ESP markers/skeletons
    are implemented through reflected UE fields and live-linked bullet and
    skeleton paths; field effects are pending validation in a private match
    with real players because the tested lobby only had ghost pawns without
    avatars, health components, held guns or live bullets.
  - If the runtime cannot be resolved, the menu still renders with tracked
    no-op mods and diagnostics; Engine > Run Engine Probe rescans on demand.
    Full details and validation status are in pavlov-menu\README.md.

Soundboard web GUI (always on, full menu control)
------------------------------------------------
  - The web GUI starts automatically about 2 seconds after the menu loads
    and retries every ~8 seconds if the port is not ready. It is always on
    by default; the "Web GUI + Soundboard Server" toggle in the Audio tab
    can stop/restart it (turning it off also disables auto-start).
  - The headset listens on port 8088; open http://<headset-ip>:8088/ from a
    PC or phone on the same network (or use an adb forward such as
    "adb forward tcp:18088 tcp:8088" and open http://127.0.0.1:18088/).
  - Soundboard tab: upload, delete, preview playback, mic playback,
    play-and-hear (mic + local), loop, gain, robot-voice text-to-speech
    with voice presets and stop controls. Typed robot words work through
    the mic path and mic+local playback, with a local preview fallback.
  - Menu Control tab: live access to every category, group, toggle, cycle
    or dropdown, slider and action, plus theme/style switching, open/close,
    recenter, reset and panic. Dropdown mods use a <select> that applies the
    chosen option immediately. Home/Back buttons and the "home"/"back"
    /api/menu actions jump to Main or step back through navigation history.
    Changes made in the headset appear in the browser and commands from the
    browser apply in the headset.
  - Main endpoints: / (web GUI), /health, /list, /upload, /tts, /tts/stop,
    /stop, /api/menu (GET snapshot, POST commands), plus /api/state, /file,
    /play, /select and /delete used by the page.
  - Uploaded files are saved to the game's files/Soundboard folder and are
    decoded to 16 kHz mono for microphone playback.
  - Use the toggle or "Stop" cleanup if you do not want the page reachable
    on your LAN.

Requirements
------------
  - Windows x64 or Linux x86_64 with 64-bit Python 3.7+ in PATH
    ("py -3" or "python" on Windows, "python3" on Linux).
  - An arm64 Quest/Android headset with USB debugging and root (su).
  - No Python Frida module, frida-server or port forward is needed for stealth
    injection. A standard Python build with the built-in lzma module is only
    needed if "check" unpacks the optional legacy Frida runtime archive.
  - Rebuilding the C++ library requires Android SDK/NDK/Gradle, which are not
    bundled. On Windows run "gradlew.bat assembleDebug"; on Linux run
    "chmod +x gradlew && ./gradlew assembleDebug" after pointing
    local.properties (or ANDROID_HOME) at your SDK. Only arm64-v8a is built.
  - "InjectMenu.bat check" verifies Python, ADB, the bundled stealth engine and
    the optional legacy Frida runtime. If the stealth engine check fails,
    re-extract the full ME universal folder/zip so ondevice\me-device.zip is
    present. If only the optional legacy runtime check warns, stealth
    injection still works.

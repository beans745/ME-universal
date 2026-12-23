# ME Injector (Android app)

Standalone root wrapper for **ME Universal Menu v5.1.3** on-device arm64 injector.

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
3. The app extracts and verifies the bundled v5.1.3 payload in its own app
   cache, then the root shell copies it to `/data/local/tmp/me` (first run or
   when the bundle changes, ~40 MB), runs the one-time stale-library sweep and
   opens the interactive injector menu in the output panel.
4. Open your Unity game first, then inject:
   - **a Auto-inject**: inject the foreground game, or the only running
     Unity game.
   - **p Package**: type any Unity IL2CPP package name and press **Send**.
   - **1-6**: launch/inject the known games (Fearing Gorilla, Gorilla Tag,
     Animal Company, Dumb Fun Sandbox, Kord, Lethal Ape).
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
- Global stale-library sweep (v4.9.6): before injecting (and whenever it
  prepares the payload at startup/refresh), `me.sh` walks all users' app data
  through init's mount namespace (`/proc/1/root`) plus `/data/data`,
  `/data/local/tmp` and `/data/media`, and atomically replaces every stale
  `libIIUniversalMenu*.so` copy with the verified v5.1.3 library. Owner,
  group, mode and the directory's SELinux label are preserved, each
  replacement is MD5-verified, and TDiB paths plus `*tdib*` backups are
  always skipped. A version+hash-keyed `.libsweep` marker makes this a
  one-time cost per menu update; a running game keeps its old mapped inode
  and is rejected instead of being falsely reported as loaded.
- Multi-user deploy and mapped-inode verification (v4.9.6): the library is
  written through the target game's own root
  (`/proc/<pid>/root/data/user/<user>/<package>/files`), so a root shell
  spawned inside the injector app's private mount namespace can no longer
  write a shadow `/data/user/<n>` file the game never sees. The deployed MD5
  must match `LIB_MD5`, and the inode(s) mapped in `/proc/<pid>/maps` must
  equal the deployed inode after dlopen and after the stability wait.
- Library version guard (v4.9.6): `libIIUniversalMenu.so` exports
  `IIUniversalMenuVersion()` returning `50103`. Stage 1 checks it after every
  dlopen attempt (and rejects an already-mapped older library) and logs
  `ME_DLOPEN_OK ... version=50103`; stage 2 checks it before `JNI_OnLoad` and
  logs `ME_LIB_VERSION 50103` (stale libraries log `ME_ONLOAD_ERR stale ...`
  and never report success). `me.sh` requires `ME_LIB_VERSION 50103` plus
  `ME_INIT 1`, re-checks the mapped inode, and stores a `.loaded.<pid>`
  marker (version:md5:inode:starttime) so status survives logcat rotation.
- Fast startup fix (v4.9.6): stale-session cleanup now uses one
  `ps -A -o PID,ARGS | awk` pass instead of looping `/proc/[0-9]*` with
  `tr`/`sed` per process. The old loop forked thousands of processes on the
  Quest, adding tens of seconds to minutes to every app START and sometimes
  hanging forever on a racing `/proc/<pid>/cmdline` read. The app also reuses
  its verified cache marker (`.verified`) and size checks on later opens
  instead of re-hashing ~100 MB every time; full MD5s are still verified on
  extraction/install/refresh and the library MD5 before every injection.
- Lethal Ape / obfuscated IL2CPP support (v4.9.7): Lethal Ape
  (`com.Karma.LethalApe`, Unity 6000.2.6f2) previously failed with
  `JNI_OnLoad returned -1` because its `libil2cpp.so` has no standard
  `il2cpp_*` exports and renames its entire 241-entry IL2CPP API export block
  (`0x1c6b014..0x1c6c60c`, right after
  `UnityAdsEngineSetDidFinishCallback`) with per-build random names in the
  same order as standard Unity 6. `InitApi()` therefore failed required
  symbol checks. The library now detects that build (guarded by distinctive
  exports `KNriIila_Lx`, `hvMopbxYmtN`, `CMFnVNlciHZ`, `oEtffAHcpCZ`) and
  resolves its required/optional runtime symbols from an explicit
  ordinal-matched table (56 mappings, including `domain_get`,
  `domain_get_assemblies`, `class_from_name`, `string_new`, `array_new`,
  `object_new`, `runtime_invoke`, `field_static_get_value` and
  `field_static_set_value`). Lethal Ape is known game **6** (`lethal` /
  `lethalape` in `me.sh`); if a future build hides/renames its exports,
  `me.sh` now points at the obfuscated-IL2CPP failure in the UniversalMenu
  log instead of leaving only a bare `JNI_OnLoad returned -1`.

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
hand and is pressed directly with the free hand's visible gorilla hand
transform from the local rig (`VRRig.rightHandTransform` /
`VRRig.leftHandTransform`, e.g. `CenterHand`; v5.1.2 replaces the old index
fingertip bone); a small visible ball marks that hand click point. In v5.1.3 the
ball/click point floats **6 cm forward** along the main camera view direction
from the hand transform so it sits just in front of the hand mesh instead of
inside the hand (hit testing and press thresholds use the same offset point).
Click stabilisation: the panel world pose is frozen while the free hand is near
or pressing it (holding-hand tremble cannot slide controls away mid-tap), the
follow motion is low-pass filtered otherwise, hit testing uses the eye ray
through the hand point so the highlight stays under the visible ball, a press
fires once on the control under the hand point (sliding onto a control while
pressed still counts), pushing the hand deep through the panel cannot
double-click on pull-back, and release uses ~6 cm hysteresis. If no rig hand
transform is found, the tracked hand transform and then the ray pointer are
used as fallbacks. The menu opens/closes with **Y on the left controller** (v4.9.1).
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

v5.1.3 moves the handheld touch ball/click point slightly forward off the hand:

- **Touch point forward offset:** in `HandTouchLocal` the world click point (and therefore the visible `IIUni_Pointer` ball and eye-ray hover projection) is shifted **6 cm forward along the main camera forward direction** from the rig hand transform (`VRRig.rightHandTransform` / `leftHandTransform`, e.g. `CenterHand`) or the tracked hand fallback. The ball now floats just in front of the hand mesh rather than sitting inside it; the eye-ray hover test and panel press thresholds use the same offset point, so clicks stay under the visible ball.
- **Versions:** v5.1.3 / versionCode 513 / library version 50103 (`0xc3b7`) across APK, `me.sh` and `libIIUniversalMenu.so`. `ME-Injector.apk` 40411489 bytes md5 `b7fad7ff659f0af1dbb719657b61633c` (sha256 `a6f16e880194e64a51164b19ff7b70b2f0560184ff5518da8f7d9e007189a21d`); `me-device.zip` 40227230 bytes md5 `51f6134cbbb9af517b463e5d8564ddba` (sha256 `ef0a758954db97c5d490ef0082302558c90e04aa9eb07f67cfdabd5dc2c7d81e`; `me.sh` inside md5 `748d24757cbb57823618d254d600d709`, 55948 bytes; `README.txt` inside md5 `87a54890c8dc0b192f2f4428b275a0c6`, 22396 bytes); `libIIUniversalMenu.so` 14948040 bytes md5 `75574f9d5ed265cbff598b2985648f91` (sha256 `1cb26e9e5078ab9f5612112a3e0f7f9925958e8fcd371c57d1b2ef90281925d7`); patched `frida-inject` unchanged md5 `1fac4a9ba8a53a4e3b99a9e867495366` (85804960 bytes). ELF 16 KB LOAD alignment 0x4000, `v5.1.3` strings present / `v5.1.2` absent, APK v3 signature verified, embedded bundle md5 matches.
- **Verification:** built and verified offline only ? the test Quest 3S (10.0.0.49:5555) was offline at build time (ADB connect timed out, device showed offline). Live payload deployment and in-headset ball/click visual check are pending the next headset session; all v5.1.2 live-verified behavior is carried forward unchanged. See root `README.txt`.

v5.1.2 fixes the fresh-start UI/sound regressions, moves handheld clicks to the gorilla hand, and rebuilds ESP and noclip:

- **Fresh-start UI text + UI sounds:** `EnsureUI` waits for a short warmup and an available player/camera, `Canvas.worldCamera` is rebound to the live main camera, the UI font is pinned, and first-open plus two delayed self-heal passes rebuild text/image lists, material state and CanvasRenderer state. UI sound init no longer latches on an early boot failure: it uses a plain empty GameObject + `AddComponent(AudioSource)`, pins the GameObject/AudioSource/all clips with GC handles and `DontDestroyOnLoad`, retries until all 16/16 synthesized clips are built, and rebuilds cleanly after scene transitions.
- **Handheld touch click point:** handheld mode (left-hand panel) now follows the free gorilla hand's visible transform from the local rig (`VRRig.rightHandTransform` / `leftHandTransform`, e.g. `CenterHand`) instead of the index fingertip, so the ball and hit-testing stay on the stable hand point. Tracked hand transform and ray pointer remain fallbacks; search/keyboard use the same hand point.
- **ESP rebuild:** raw material builders with one owned GC pin per bucket material; pinned target/renderer/array handles checked with `IsAlivePinned`; unchecked transform/material writes on pinned pools; cached tag labels; 30 Hz overlay writes; bounded hierarchy walks (360 transforms / 48 renderers); full teardown of pools, materials, arrays and pins.
- **Noclip rebuild:** bounded local-hierarchy BFS over active transforms only (no `FindObjectsOfType` or per-component parent walks), every Collider on each transform collected via `GetComponents<Collider>` (multi-collider hand controllers included), each collected collider / CharacterController / Rigidbody pinned while engaged, re-applied at 10 Hz, rescanned at 0.5 s, and fully restored (enabled / detectCollisions / overlapRecovery) with all pins freed on release/disable. Caps 1500 transforms total / 1200 per root cover the full active Gorilla Tag local player + VRRig subtrees.
- **Versions:** v5.1.2 / versionCode 512 / library version 50102 (`0xc3b6`) across APK, `me.sh` and `libIIUniversalMenu.so`. `ME-Injector.apk` 40411489 bytes md5 `035c20102c2a345f2b41f6d33a361230` (sha256 `cdc700cd0f21b7c2811e4d466f13575cb770c1a4dfa03a8043491337172cb253`); `me-device.zip` 40226924 bytes md5 `b0f147413a33f77d44f5d65784865fa9` (sha256 `f0174b17034593f0b5fef74829204b8b50224cd67f9bdc9a5e4f6f023ec0787a`; `me.sh` inside md5 `58a4f92e75a6e14f0690310eaa52cb8f`, 55948 bytes; `README.txt` inside md5 `20168809a8e14c162334c37117c0b821`, 21350 bytes); `libIIUniversalMenu.so` 14947720 bytes md5 `1ec6a11a7c016929e3b38d9f3f393ac3` (sha256 `f94ca84949a8c5601f7f83f17d44cecc66250ec5d8fb11e66d79efd56bb14df2`); patched `frida-inject` unchanged md5 `1fac4a9ba8a53a4e3b99a9e867495366` (85804960 bytes). ELF 16 KB LOAD alignment 0x4000, `v5.1.2` strings present / `v5.1.1` absent, APK v3 signature verified, embedded bundle md5 matches. v5.1.1 ESP performance groundwork and v5.1.0 Try-On Room Sync are carried forward unchanged. Live Quest 3S verification (Gorilla Tag 1.1.155, fresh pid 25587): 61 active menu Text components (60 with generated vertices, 2752 verts), 16/16 UI sfx clips with open/close PlayOneShot, pointer-to-CenterHand 0.00004 m, ESP solo tag/tracer/marker ON/OFF clean (FPS 73-77 on / 78-82 off), and noclip scan roots=3 visited=729 cols=27 cc=0 rbs=5 disabling all 19 enabled active colliders (both colliders on each multi-collider hand controller tracked) with 27/27 restored and 0 mismatches (FPS 80-84). See root `README.txt` for details and pending items.

v5.1.1 reworks ESP/performance and hardens the menu against crashes:

- **ESP / performance rework:** in known games (Gorilla Tag, Fearing Gorilla,
  Animal Company, TDiB, Dumb Fun Sandbox, Kord) the ESP scanner no longer calls
  `FindObjectsOfType(Renderer)` over the whole scene every 0.35 s. It finds rig
  components at a 0.6 s cadence and walks each rig's Transform hierarchy once
  (bounded to 640 transforms / 64 SkinnedMeshRenderer+MeshRenderer per rig,
  excluding `IIUni_` overlays), refreshing one rig's renderers every ~6 s.
  Existing target entries, colour buckets and GC pins persist across scans.
  Chams capture each renderer's original `sharedMaterials` once (pinned), build
  cached `Material[]` arrays per bucket+count, swap materials only when targets,
  renderers, buckets or cham materials change, and recolour the eight shared
  bucket materials at ~15 Hz via cached colour property pointers. Marker/tracer/
  tag overlay pools are moved to `DontDestroyOnLoad`, pinned, and skip unchanged
  transform/position/colour/width/text/rotation/scale writes; tags share the one
  camera read per frame. Generic unknown-game mode keeps the scene scan at 0.6 s.
- **Menu overhead:** `/proc/self/maps` checks binary-search the sorted mappings;
  `FindField` caches lookups per class (including misses); `Time.deltaTime` /
  `unscaledDeltaTime` hooks are gated by an 8 ms native clock check and a
  per-thread IL2CPP attachment cache; the generic aim-hand Transform fallback is
  throttled (2.5 s in known games); UI objects use plain empty GameObjects.
- **Menu-open crash fix:** the v5.1.0 live crash in Gorilla Tag 1.1.155
  (`SEGV_ACCERR` in `SetGoActive` <- `RefreshLayout` <- `Tick`) came from UI
  GameObjects/components having no managed GC root and the UI root not being
  protected from scene transitions. The UI root, Canvas, CanvasGroup, transforms
  and every UI Image/Text/GameObject are now pinned with GC handles, the root
  uses `DontDestroyOnLoad`, and `RefreshLayout`/`SetGoActive` recreate or skip
  cleanly if the root is lost. Overlay/gun objects and materials are also
  `DontDestroyOnLoad` + pinned.
- **Versions:** v5.1.1 / versionCode 511 / library version 50101 (0xc3b5) across
  APK, `me.sh` and `libIIUniversalMenu.so`. `ME-Injector.apk` 40403297 bytes md5
  `7a67fd117bedeb03334bcae68d1c44cb` (sha256 `0e899f6c...`); `me-device.zip`
  40219035 bytes md5 `8a9256d0e18184f7a1a1ec057f81968d`; `libIIUniversalMenu.so`
  14911952 bytes md5 `deae388630bde9ee660a0d8255d6ecf3` (sha256 `f323a5dd...`);
  patched `frida-inject` unchanged md5 `1fac4a9ba8a53a4e3b99a9e867495366`. ELF
  16 KB LOAD alignment 0x4000, v5.1.1 strings present / v5.1.0 absent, APK v3
  signature verified, embedded bundle md5 matches. Offline verification only:
  the Quest 3S was unreachable/asleep during this session, so deployment and
  live Gorilla Tag / Dumb Fun Sandbox retests are pending; on-device payload
  remains v5.1.0 until the next session. v5.1.0 Try-On Room Sync is carried
  forward unchanged.

v5.1.0 adds **Try-On Room Sync** for Gorilla Tag's try-on / mirror zones:

- **Vanilla-visibility vector:** in Gorilla Tag 1.1.155, `VRRig.IsItemAllowed`
  accepts an item when it is in `_playerOwnedCosmetics`, temporarily allowed,
  globally auto-granted, or when `CosmeticItem.canTryOn` is true and the rig's
  `inTryOnRoom` flag is set. `CosmeticsController.UpdateWornCosmetics(true)`
  always sends both `activeMergedSet` and `tryOnSet` in
  `RPC_UpdateCosmeticsWithTryonPacked`, and `VRRig.SetCosmeticsActive` merges
  `tryOnSet` over `cosmeticSet` while `inTryOnRoom` is true. Unmodified clients
  therefore render unowned try-on-able items when the rig is physically inside
  a map try-on zone (set by the map's `CosmeticTryOnNotifier` TRY_ON volume /
  `CosmeticBoundaryTrigger`).
- **Menu feature (Cosmetics -> Online Sync -> Try-On Room Sync, default ON):**
  while the local rig has `VRRig.inTryOnRoom=true`, the menu copies
  `currentWornSet` into `CosmeticsController.tryOnSet` via
  `CosmeticSet.CopyItems` and calls `UpdateWornCosmetics(true)` on zone entry
  and on outfit/try-on changes, so the RPC carries the mirrored set. A
  `tryOnSet` populated by the game's own try-on UI is preserved, and leaving
  the zone lets the game clear it normally. Toggling off clears only a set the
  menu itself mirrored. **Try-On Status** reports `inTryOnRoom`, active zone
  components, equipped count, `canTryOn` coverage and `tryOnSet` count.
- **Limits:** vanilla clients still block unowned items outside try-on zones
  (only ME-to-ME Display works there), non-`canTryOn` items stay hidden even
  inside a zone, and temporary-space/`CosmeticWardrobe` unlock lists are
  map-driven (not a generic bypass). GT 1.1.155: static disassembly confirms
  the code path; live Gorilla Tag try-on verification is still pending (the
  test headset stayed in its sandbox session).
- **Versions:** v5.1.0 / versionCode 510 / library version 50100 across APK,
  `me.sh` and `libIIUniversalMenu.so`. `ME-Injector.apk` 40382817 bytes md5
  `2ebd7882ce2328861d25410e086de17b`; `me-device.zip` 40201069 bytes md5
  `a9e185a8d7e1363ecd5559b88304d09b`; `libIIUniversalMenu.so` 14839488 bytes
  md5 `cdda69a500271b80bdea2dfb99e89b70`. Deployed on Quest 3S (Android 14):
  APK installed on user 0 and user 10; payload updated to v5.1.0 and 38 stale
  libraries swept (TDiB and `dev.vrfrida` untouched); Dumb Fun Sandbox live
  injection verified v5.1.0 init, menu open and handheld clicks with no fatal
  errors.

v5.0.0 adds server-synced Gorilla Tag cosmetics and menu upgrades:

- **Online Sync (Cosmetics tab):** before each serve, menu-granted cosmetic ids
  are re-added to `VRRig._playerOwnedCosmetics` /
  `concatStringCosmeticsAllowed` when Gorilla Tag's PlayFab inventory callback
  clears them, then `CosmeticsController.UpdateWornCosmetics(true)` merges the
  worn set and sends `RPC_UpdateCosmeticsWithTryonPacked` to the private lobby.
  Auto Resync re-applies on outfit/rig/allow-list changes and every few
  seconds; Send Worn Now forces an immediate sync; Status & Limits reports
  sync state and the visibility limits.
- **ME-to-ME Display:** other ME clients add the cosmetic ids received from a
  remote rig's `cosmeticSet`/`mergedSet` to that rig's `_temporaryCosmetics`
  set and call `SetCosmeticsActive(false)`, so ME-synced outfits render even
  when the local account does not own them. Vanilla Gorilla Tag clients still
  enforce `VRRig.IsItemAllowed` and will not render unowned items; permanent
  server-side unlocks are out of scope. GT 1.1.155: private lobby and a
  secondary account are strongly recommended (account-ban risk).
- **ESP / player tags 2.0:** pooled TextMesh name/distance labels with mode
  (name+distance / name / distance), color, scale and range settings, name
  extraction from GT rigs, camera billboarding, cap 32 tags.
- **Net prefab browser + spawn presets:** 3 saved spawn presets
  (slot/save/load/spawn/clear/info) persisted with the active position/kind.
- **Mod profiles, favorites, recents:** 3 profile slots save/restore all
  toggle/cycle/slider mods; Favorites / Recent virtual sub-tabs appear when
  populated; press B (right controller secondary) or F while hovering a row
  to favorite it. Persisted in the host app's private
  `files/UniversalMenu/store.cfg` with a 0.45 s debounced atomic flush.
- **UI polish:** 42 themes (Cobalt, Magma, Jade, Rose Gold, Abyss, Citrus,
  Lavender, Titanium, Firefly, Glacier, Royal Blood, Hologram added) and 10 UI
  sound packs; crash-hardening across movement/world/game mods (validated
  wrapper headers before `IsAlive`/`op_Equality`, guarded component caches).
- **Versions:** v5.0.0 / versionCode 500 / library version 50000 across APK,
  `me.sh` and `libIIUniversalMenu.so`. Built artifacts: `ME-Injector.apk`
  40370529 bytes md5 `def1e1c69314434aedc50cd3c5d799fa`; `me-device.zip`
  40189453 bytes md5 `c355a7b20a5f843a05981d077688da55`; `libIIUniversalMenu.so`
  14801784 bytes md5 `d451a296b25c9819090f82b8446f3b2f`. Deployed on Quest 3S
  (Android 14): APK installed on user 0 and user 10; payload markers
  `.menu.version 5.0.0`, `.payload.ok 5.0.0:d451a2...:1fac4a...`,
  `.bundle.md5 c355a7...`; the one-time sweep replaced 38 stale libraries
  (TDiB and `dev.vrfrida` untouched).

v4.9.7 adds Lethal Ape (`com.Karma.LethalApe`, Unity 6000.2.6f2) support
after the reported `JNI_OnLoad returned -1`:

- Root cause: Lethal Ape's `libil2cpp.so` has no standard `il2cpp_*` exports;
  its 241-entry IL2CPP API block (`0x1c6b014..0x1c6c60c`, right after
  `UnityAdsEngineSetDidFinishCallback`) uses per-build random export names in
  the exact same order as Unity 6. `InitApi()` failed required checks, so
  `JNI_OnLoad` returned `-1` (`JNI_ERR`).
- Fix: `kLethalApeExports` resolves 56 required/optional runtime symbols by
  ordinal, guarded by distinctive exports `KNriIila_Lx`, `hvMopbxYmtN`,
  `CMFnVNlciHZ`, `oEtffAHcpCZ`; existing games keep their existing tables.
- Lethal Ape is known game 6: `me.sh lethal` / `lethalape`, interactive menu
  `6`, and the injector's **6 Lethal Ape** button. `me.sh` also shows an
  obfuscated-IL2CPP hint if another build fails `JNI_OnLoad`.
- Versions bumped to 4.9.7 / versionCode 497 / library version 40907 across
  app, `me.sh` and the library; menu payload behavior is unchanged from
  v4.9.6.
- Verified on Quest 3S (Android 14, SukiSU/KernelSU): APK v4.9.7 (40239457
  bytes, md5 `92d0f1916128e4ac48dd76b4767fac9a`) installed on user 0 and user
  10 with embedded bundle md5 `5893c618800f0e948be290b31af6035c` matching
  local; library rebuilt and stripped (14159232 bytes, md5
  `e5d869736b64ebc0f71eaae783a08446`, `v4.9.7` strings present, `v4.9.6`
  absent, exports `JNI_OnLoad`, `IIUniversalStart`,
  `IIUniversalSetAnchorMode`, `IIUniversalIsInitialized`,
  `IIUniversalMenuVersion` returning 40907, 16 KB segment alignment).
  `me.sh` (55948 bytes, md5 `34f856eb45fddbdbf8dd6188c0dd38bb`) passes
  `sh -n`; production payload markers `.bundle.md5 5893c6...`,
  `.menu.version 4.9.7`, `.payload.ok 4.9.7:e5d869...:1fac...`, `.libsweep
  4.9.7:e5d869...`. Lethal Ape was restarted (pid 17947, user 10) and
  injected with `me.sh lethal`; `last_inject.log` showed `ME_DLOPEN_OK
  base=0x7bfc87a000 size=14913536 via=dlopen-now version=40907`,
  `ME_LIB_VERSION 50000`, `ME_ANCHOR req=3 ret=3 state=ok`, `ME_INIT 1`,
  `ME_ONLOAD_OK ret=65542 vm=0xb400007f6a389540 base=0x7bfc87a000 init=1`,
  `.loaded.17947 = 4.9.7:e5d869736b64ebc0f71eaae783a08446:6406419:454346`,
  and mapped inode 6406419 matched. Logcat showed `il2cpp symbols
  collected: 2402 ... obfuscated=56`, `IL2CPP API resolved`, `il2cpp attach
  ...` and the generic tick scan running (images=97 classes=14357).
  TDiB's library and `libIIUniversalMenu_tdib.so` backup, and `dev.vrfrida`
  files, were left untouched.

v4.9.6 keeps the v4.9.5 menu behaviour (left-Y toggle, handheld fingertip
touch ball and click stabilisation, search, stealth injection, galaxy
branding) and fixes stale library loading plus injector startup:

- `me.sh` now replaces every stale `libIIUniversalMenu*.so` copy across all
  users/apps through `/proc/1/root` (preserving owner/mode/SELinux label and
  skipping TDiB), deploys through the target's `/proc/<pid>/root`, verifies
  the deployed MD5 and mapped inode, and enforces `IIUniversalMenuVersion()`
  == 40906 in both loader stages (`ME_LIB_VERSION 40906` + `ME_INIT 1`).
- Startup no longer scans `/proc/[0-9]*` with `tr`/`sed` per process; a
  single `ps | awk` pass replaces it, and the one-time sweep is cached by
  `.libsweep` while the app cache uses a `.verified` marker.
- Verified on the Quest 3S (Android 14, SukiSU/KernelSU):
  - End-to-end injection from the injector app's private mount namespace
    (via `nsenter -t <app pid> -m`) into a running Unity IL2CPP app
    (`com.villaredux.stripes`, pid 27783, user 10) completed in ~13 s and
    deployed via `/proc/27783/root/.../files/libIIUniversalMenu.so`
    (inode 6381838, md5 `0378a8502b39c8642bac7a9b8d3d8388`); log showed
    `ME_DLOPEN_OK ... version=40906`, `ME_LIB_VERSION 40906`,
    `ME_ANCHOR req=3 ret=3 state=ok`, `ME_INIT 1`, `ME_ONLOAD_OK ... init=1`;
    `me.sh status` reported `[MENU LOADED v4.9.6]` in ~1 s and a second
    inject reported already loaded in ~1 s (previously status/version calls
    took 24-33 s and could hang).
  - App START on the Quest installed the v4.9.6 payload from the APK bundle
    (bundle md5 `8ad985e416a88d2ca681daa7024e49f8`), wrote markers
    `4.9.6` / `4.9.6:0378...:1fac...` / `.libsweep 4.9.6:0378...`, and the
    sweep replaced every old copy in user 0/user 10 app files, caches,
    bundled-payload caches and 19 old `/data/local/tmp` variants with the
    v4.9.6 library; TDiB's library and `libIIUniversalMenu_tdib.so` were left
    untouched.
  - APK rebuilt and re-signed (v3 signature verified, versionCode 496 /
    versionName 4.9.6, embedded `assets/me-device.zip` md5
    `8ad985e416a88d2ca681daa7024e49f8` matching local and `LIB_MD5`), installed
    on both user 0 and user 10; library rebuilt and stripped (ELF64 AArch64,
    16 KB segment alignment, `v4.9.6` strings present, `v4.9.5` absent,
    exports `JNI_OnLoad`, `IIUniversalStart`, `IIUniversalSetAnchorMode`,
    `IIUniversalIsInitialized`, `IIUniversalMenuVersion` returning 40906).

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

v4.9.7 verified the two-stage `dlopen` -> fresh-attach `JNI_OnLoad`
injection into Lethal Ape with its obfuscated IL2CPP runtime exports;
v4.9.6 verified the same flow from the app's own private mount namespace
with the bundled `me.sh` against another Unity IL2CPP app (see the v4.9.7
and v4.9.6 notes above). If an injection still fails on a specific game,
use **l Logs** / `sh /data/local/tmp/me/me.sh logs` to see the exact loader
message.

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

ME Universal Menu v4.3.0 - on-device arm64 injector (rooted Quest / Android)
==============================================================================

This is an on-device alternative to the desktop injector.  The desktop
"Linux" bundle (injectmenu.sh + Linux Frida runtime + adb) is x86_64 and
cannot run natively inside the Quest's arm64 Android shell.

Bundle files (usually installed under /data/local/tmp/me):
  me.sh                  Interactive on-device injector (main program)
  frida-inject           Official Frida 17.32.1 frida-inject (android-arm64)
  libIIUniversalMenu.so  ME Universal Menu v4.3.0
                         (md5 02f1d45fe508ab732a94f8787c55801a,
                         14391288 bytes)
  me_dlopen.js.in        Stage 1 loader: direct dlopen(RTLD_NOW)
  me_onload.js.in        Stage 2 loader: fresh attach calls JNI_OnLoad
  README.txt             This file

The two-stage load matches the desktop injector: stage 1 calls
dlopen(RTLD_NOW) in a short-lived attach and detaches; after a pause,
stage 2 attaches again in a fresh session and calls JNI_OnLoad with the
existing JavaVM.  This avoids the Module.load() gum-js-loop crash on
Unity IL2CPP games.  Before either stage runs, the scripts patch Frida's
cached Android API level (read from ro.build.version.sdk) so Android 14+
does not report API level 0 through the legacy property API.

Run (from a root shell on the Quest, with your Unity game already open):
  sh /data/local/tmp/me/me.sh

The menu auto-detects the foreground app and every running 64-bit Unity
IL2CPP process.  Press:
  a  Auto-detect the foreground / running Unity game and inject it
  1-5  Pick a known game (it is launched if installed but not running)
  6+  Pick another running Unity IL2CPP app (auto-detected)
  p  Inject by package name (any supported 64-bit Unity IL2CPP package)
  s  Status
  l  Logs
  u  Re-download / refresh the payload bundle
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

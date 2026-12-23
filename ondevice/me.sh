#!/system/bin/sh
# ME Universal Menu v5.1.2 - on-device arm64 injector for rooted Android / Quest.
# One script: interactive menu, foreground auto-detect, known games, any Unity IL2CPP app.
# Stealth: runs the bundled engine through an innocuous hardlink alias and the
# patched 17.32.1 engine reports a generic agent mapping/thread names. No Frida
# server and no listening port are ever started by this script.
set -u

VERSION="5.1.2"
FRIDA_VERSION="17.32.1"
LIB_MD5="1ec6a11a7c016929e3b38d9f3f393ac3"
LIB_VERSION_CODE=50102
FRIDA_MD5="1fac4a9ba8a53a4e3b99a9e867495366"
LIB_SIZE=14947720
FRIDA_SIZE=85804960
PAYLOAD_MARK="$VERSION:$LIB_MD5:$FRIDA_MD5"
BUNDLE_URL="${ME_BUNDLE_URL:-https://raw.githubusercontent.com/beans745/ME-universal/main/ondevice/me-device.zip}"
SCRIPT_URL="${ME_SCRIPT_URL:-https://raw.githubusercontent.com/beans745/ME-universal/main/ondevice/me.sh}"
UPDATE_INTERVAL="${ME_UPDATE_INTERVAL:-21600}"

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" 2>/dev/null && pwd || echo /data/local/tmp/me)"
DIR="${ME_DIR:-$SCRIPT_DIR}"
UPDATE_CHECK_FILE="$DIR/.update_check"
SELF="$SCRIPT_DIR/$(basename -- "$0")"
ZIP="$DIR/me-device.zip"
LOG="$DIR/last_inject.log"
ANCHOR_FILE="$DIR/.anchor_mode"
ANCHOR_MODE=3
ORIG_ARG="${1:-}"
SELF_START_MD5="$(md5sum "$SELF" 2>/dev/null | awk '{print $1}')"
SCRIPT_UPDATED=0

# Re-exec as root when needed. Try every common su location so a hidden
# /system/bin/su (for example the ReBalance SU Hider module) does not stop
# the script before the root manager can grant access.
if [ "$(id -u 2>/dev/null)" != "0" ]; then
  for s in su /system/bin/su /system/xbin/su /sbin/su /debug_ramdisk/su /data/adb/ksu/bin/su /data/adb/magisk/su; do
    if command -v "$s" >/dev/null 2>&1 || [ -x "$s" ]; then
      exec "$s" -c "sh '$SELF' $*"
    fi
  done
  echo "ERROR: root is required. Run 'su' first, then run this script again." >&2
  echo "Grant this terminal/shell app superuser access in SukiSU, KernelSU, or Magisk." >&2
  echo "If su is hidden by a module (for example ReBalance SU Hider), disable that" >&2
  echo "module temporarily or add the app to the root manager's allowlist." >&2
  exit 1
fi

say() { printf '[me] %s\n' "$*"; }
warn() { printf '[me] %s\n' "$*" >&2; }
die() { printf '[me] ERROR: %s\n' "$*" >&2; exit 1; }

load_anchor_mode() {
  # Default is handheld left-hand touch mode (3). ME_HANDHELD=1 forces it on,
  # ME_HANDHELD=0 opts out, ME_ANCHOR_MODE=0..4 overrides, and a saved valid
  # .anchor_mode (including 0) is preserved across launches.
  if [ "${ME_HANDHELD:-0}" = "1" ]; then ANCHOR_MODE=3; return 0; fi
  if [ -n "${ME_ANCHOR_MODE:-}" ]; then
    case "$ME_ANCHOR_MODE" in
      0|1|2|3|4) ANCHOR_MODE="$ME_ANCHOR_MODE" ;;
      *) ANCHOR_MODE=3 ;;
    esac
    return 0
  fi
  if [ "${ME_HANDHELD:-}" = "0" ]; then ANCHOR_MODE=0; return 0; fi
  _am="3"
  if [ -f "$ANCHOR_FILE" ]; then
    _am="$(cat "$ANCHOR_FILE" 2>/dev/null | tr -d ' \r\n')"
  fi
  case "$_am" in
    0|1|2|3|4) ANCHOR_MODE="$_am" ;;
    *) ANCHOR_MODE=3 ;;
  esac
}

anchor_label() {
  case "${1:-$ANCHOR_MODE}" in
    1) echo "ON (left hand)" ;;
    2) echo "ON (right hand)" ;;
    3) echo "ON (left hand, handheld)" ;;
    4) echo "ON (right hand, handheld)" ;;
    *) echo "OFF" ;;
  esac
}

save_anchor_mode() {
  if printf '%s\n' "$ANCHOR_MODE" > "$ANCHOR_FILE" 2>/dev/null; then
    chmod 600 "$ANCHOR_FILE" 2>/dev/null || true
    return 0
  fi
  warn "could not save handheld setting to $ANCHOR_FILE"
  return 1
}

toggle_handheld() {
  load_anchor_mode
  if [ "$ANCHOR_MODE" = "0" ]; then ANCHOR_MODE=3; else ANCHOR_MODE=0; fi
  save_anchor_mode || return 1
  if [ "$ANCHOR_MODE" = "3" ]; then
    say "Handheld menu: ON (left hand) - applies to the next injection."
  else
    say "Handheld menu: OFF - next injection uses the normal world-locked menu."
  fi
}

load_anchor_mode

known_pkg() {
  case "$1" in
    fearing) echo "com.TH3GangGames.FearingGorillaVR" ;;
    gorilla) echo "com.AnotherAxiom.GorillaTag" ;;
    animal)  echo "woosterGames.animalCompany" ;;
    dumb)    echo "com.UniversalProductions.Gameoftheyear" ;;
    kord)    echo "com.pangames.kord" ;;
    lethal)  echo "com.Karma.LethalApe" ;;
  esac
}

known_label() {
  case "$1" in
    fearing) echo "Fearing Gorilla" ;;
    gorilla) echo "Gorilla Tag" ;;
    animal)  echo "Animal Company" ;;
    dumb)    echo "Dumb Fun Sandbox" ;;
    kord)    echo "Kord" ;;
    lethal)  echo "Lethal Ape" ;;
  esac
}

label_for_pkg() {
  case "$1" in
    com.TH3GangGames.FearingGorillaVR) echo "Fearing Gorilla" ;;
    com.AnotherAxiom.GorillaTag) echo "Gorilla Tag" ;;
    woosterGames.animalCompany) echo "Animal Company" ;;
    com.UniversalProductions.Gameoftheyear) echo "Dumb Fun Sandbox" ;;
    com.pangames.kord) echo "Kord" ;;
    com.Karma.LethalApe) echo "Lethal Ape" ;;
    *) echo "$1" ;;
  esac
}

is_known_pkg() {
  case "$1" in
    com.TH3GangGames.FearingGorillaVR|com.AnotherAxiom.GorillaTag|woosterGames.animalCompany|com.UniversalProductions.Gameoftheyear|com.pangames.kord|com.Karma.LethalApe) return 0 ;;
    *) return 1 ;;
  esac
}

# The menu logs "initialized: game=..." from Menu::Start before JNI_OnLoad
# returns.  A mapped library without that marker is a failed injection, not a
# loaded menu; require a game restart instead of re-injecting.
menu_init_line() {
  _mpid="$1"; _msince="${2:-0}"
  logcat -d -v epoch -s UniversalMenu:V 2>/dev/null | \
    awk -v p="$_mpid" -v s="$_msince" \
      '$2 == p && $6 == "initialized:" && ($1 + 0) >= (s + 0) { print; exit }'
}

menu_initialized() {
  [ -n "$(menu_init_line "$1" "${2:-0}")" ]
}

menu_state() {
  _pid="$1"
  if ! grep -q "libIIUniversalMenu.so" "/proc/$_pid/maps" 2>/dev/null; then
    echo "not-loaded"
  elif mapped_lib_current "$_pid"; then
    if loaded_marker_ok "$_pid" || menu_initialized "$_pid"; then
      echo "loaded"
    else
      echo "mapped-current"
    fi
  else
    echo "mapped-stale"
  fi
}

# libIIUniversalMenu.so mappings in /proc/<pid>/maps.  Replacements use
# rename(2), so a game that still has an old library mapped keeps a different
# inode than the file currently on disk.  Compare both inode and md5 through
# the target process root so namespace mismatches cannot fool verification.
mapped_lib_inode() {
  awk 'index($0,"libIIUniversalMenu.so"){print $5; exit}' "/proc/$1/maps" 2>/dev/null
}

mapped_lib_path() {
  awk 'index($0,"libIIUniversalMenu.so"){print $6; exit}' "/proc/$1/maps" 2>/dev/null
}

pid_starttime() {
  awk '{print $22; exit}' "/proc/$1/stat" 2>/dev/null
}

mapped_lib_current() {
  _mcp="$1"
  _mcpath="$(mapped_lib_path "$_mcp")"
  _mcinode="$(mapped_lib_inode "$_mcp")"
  [ -n "$_mcpath" ] && [ -n "$_mcinode" ] || return 1
  case "$_mcpath" in *" (deleted)") return 1 ;; esac
  _mcreal="/proc/$_mcp/root$_mcpath"
  [ -f "$_mcreal" ] || return 1
  _mcdisk="$(stat -c %i "$_mcreal" 2>/dev/null || true)"
  [ "$_mcdisk" = "$_mcinode" ] || return 1
  [ "$(md5sum "$_mcreal" 2>/dev/null | awk '{print $1}')" = "$LIB_MD5" ]
}

loaded_marker_ok() {
  _lmp="$1"; _lmmark="$DIR/.loaded.$_lmp"
  [ -f "$_lmmark" ] || return 1
  _lmst="$(pid_starttime "$_lmp")"
  _lminode="$(mapped_lib_inode "$_lmp")"
  [ -n "$_lmst" ] && [ -n "$_lminode" ] || return 1
  [ "$(cat "$_lmmark" 2>/dev/null)" = "$VERSION:$LIB_MD5:$_lminode:$_lmst" ]
}

write_loaded_marker() {
  _wmp="$1"
  _wmst="$(pid_starttime "$_wmp")"
  _wminode="$(mapped_lib_inode "$_wmp")"
  [ -n "$_wmst" ] && [ -n "$_wminode" ] || return 0
  printf '%s' "$VERSION:$LIB_MD5:$_wminode:$_wmst" > "$DIR/.loaded.$_wmp" 2>/dev/null || true
  chmod 600 "$DIR/.loaded.$_wmp" 2>/dev/null || true
}

menu_label() {
  _mlp="$1"
  if ! grep -q "libIIUniversalMenu.so" "/proc/$_mlp/maps" 2>/dev/null; then
    echo "not loaded"
    return 0
  fi
  if mapped_lib_current "$_mlp"; then
    if loaded_marker_ok "$_mlp" || menu_initialized "$_mlp"; then
      echo "MENU LOADED v$VERSION"
    else
      echo "MAPPED v$VERSION (not verified)"
    fi
  else
    echo "STALE OLD LIB MAPPED - restart game"
  fi
}

pid_is_arm64() {
  # True for 64-bit arm64 processes; false for 32-bit (armeabi-v7a) apps.
  _pp="$1"
  [ -n "$_pp" ] || return 1
  if command -v od >/dev/null 2>&1; then
    _cls="$(od -An -tu1 -j4 -N1 "/proc/$_pp/exe" 2>/dev/null | tr -d ' \r\n')"
    case "$_cls" in
      2) return 0 ;;
      1) return 1 ;;
    esac
  fi
  # Fallback: 64-bit apps map libil2cpp.so from .../lib/arm64/.
  if grep -m1 "libil2cpp.so" "/proc/$_pp/maps" 2>/dev/null | grep -q "arm64"; then
    return 0
  fi
  return 1
}

is_system_pkg() {
  case "$1" in
    com.oculus.*|com.meta.*|com.facebook.*|com.android.*|com.google.android.*|android|system|com.sukisu.*|bin.mt.plus|com.cxinventor.*|com.anagan79.*|ru.zdevs.*|moe.shizuku.*)
      return 0 ;;
    *) return 1 ;;
  esac
}

payload_present() {
  [ -f "$DIR/frida-inject" ] && [ -f "$DIR/libIIUniversalMenu.so" ] && \
    [ -f "$DIR/me_dlopen.js.in" ] && [ -f "$DIR/me_onload.js.in" ] && \
    [ "$(stat -c %s "$DIR/frida-inject" 2>/dev/null || true)" = "$FRIDA_SIZE" ] && \
    [ "$(stat -c %s "$DIR/libIIUniversalMenu.so" 2>/dev/null || true)" = "$LIB_SIZE" ]
}

payload_verified() {
  payload_present || return 1
  [ "$(cat "$DIR/.payload.ok" 2>/dev/null)" = "$PAYLOAD_MARK" ]
}

verify_payload_deep() {
  payload_present || return 1
  [ "$(md5sum "$DIR/libIIUniversalMenu.so" 2>/dev/null | awk '{print $1}')" = "$LIB_MD5" ] || return 1
  [ "$(md5sum "$DIR/frida-inject" 2>/dev/null | awk '{print $1}')" = "$FRIDA_MD5" ] || return 1
  printf '%s' "$PAYLOAD_MARK" > "$DIR/.payload.ok" 2>/dev/null || true
  return 0
}

find_busybox() {
  if command -v busybox >/dev/null 2>&1; then command -v busybox; return 0; fi
  for bb in /data/adb/ksu/bin/busybox /data/adb/magisk/busybox /system/bin/busybox /system/xbin/busybox; do
    if [ -x "$bb" ]; then echo "$bb"; return 0; fi
  done
  return 1
}

download_file() {
  url="$1"; out="$2"
  if command -v curl >/dev/null 2>&1; then
    curl -fL --connect-timeout 15 --max-time 600 -o "$out" "$url" >/dev/null 2>&1 && return 0
  fi
  if command -v wget >/dev/null 2>&1; then
    wget -q -T 30 -O "$out" "$url" >/dev/null 2>&1 && return 0
  fi
  bb="$(find_busybox 2>/dev/null || true)"
  if [ -n "$bb" ]; then
    "$bb" wget -q -T 30 -O "$out" "$url" >/dev/null 2>&1 && return 0
  fi
  return 1
}

download_quick() {
  # Short-timeout download used by the periodic version probe so an offline
  # headset never stalls injection for more than a few seconds.
  url="$1"; out="$2"
  rm -f "$out" 2>/dev/null || true
  if command -v curl >/dev/null 2>&1; then
    if command -v timeout >/dev/null 2>&1; then
      timeout 10 curl -fsSL --connect-timeout 4 --max-time 8 -o "$out" "$url" >/dev/null 2>&1 && return 0
    else
      curl -fsSL --connect-timeout 4 --max-time 8 -o "$out" "$url" >/dev/null 2>&1 && return 0
    fi
  fi
  if command -v wget >/dev/null 2>&1; then
    if command -v timeout >/dev/null 2>&1; then
      timeout 10 wget -q -T 8 -O "$out" "$url" >/dev/null 2>&1 && return 0
    else
      wget -q -T 8 -O "$out" "$url" >/dev/null 2>&1 && return 0
    fi
  fi
  bb="$(find_busybox 2>/dev/null || true)"
  if [ -n "$bb" ]; then
    if command -v timeout >/dev/null 2>&1; then
      timeout 10 "$bb" wget -q -T 8 -O "$out" "$url" >/dev/null 2>&1 && return 0
    else
      "$bb" wget -q -T 8 -O "$out" "$url" >/dev/null 2>&1 && return 0
    fi
  fi
  rm -f "$out" 2>/dev/null || true
  return 1
}

version_lt() {
  # Returns 0 when dotted version $1 is strictly older than $2.
  awk -v a="$1" -v b="$2" 'BEGIN {
    n = split(a, A, "."); m = split(b, B, ".");
    k = n > m ? n : m;
    for (i = 1; i <= k; i++) {
      x = (i <= n ? A[i] : 0) + 0; y = (i <= m ? B[i] : 0) + 0;
      if (x < y) exit 0;
      if (x > y) exit 1;
    }
    exit 1;
  }'
}

extract_bundle() {
  [ -f "$ZIP" ] || return 1
  STAGE="$DIR/.stage.$$"
  rm -rf "$STAGE" 2>/dev/null || true
  mkdir -p "$STAGE" 2>/dev/null || return 1
  _unpacked=0
  if command -v unzip >/dev/null 2>&1; then
    unzip -oq "$ZIP" -d "$STAGE" >/dev/null 2>&1 && _unpacked=1
  fi
  if [ "$_unpacked" = 0 ]; then
    bb="$(find_busybox 2>/dev/null || true)"
    if [ -n "$bb" ]; then
      "$bb" unzip -oq "$ZIP" -d "$STAGE" >/dev/null 2>&1 && _unpacked=1
    fi
  fi
  if [ "$_unpacked" = 0 ] || [ ! -s "$STAGE/me.sh" ] || [ ! -s "$STAGE/frida-inject" ] || \
     [ ! -s "$STAGE/libIIUniversalMenu.so" ] || [ ! -s "$STAGE/me_dlopen.js.in" ] || \
     [ ! -s "$STAGE/me_onload.js.in" ]; then
    rm -rf "$STAGE" 2>/dev/null || true
    return 1
  fi

  # Validate the staged bundle against its own manifest before touching the
  # installed files. This rejects stale local bundles (for example an old
  # 4.3.1 zip still sitting in /data/local/tmp/me) and prevents downgrading
  # the running injector script to an older build.
  _staged_ver="$(grep '^VERSION=' "$STAGE/me.sh" 2>/dev/null | head -n 1 | cut -d'"' -f2)"
  _staged_lib="$(grep '^LIB_MD5=' "$STAGE/me.sh" 2>/dev/null | head -n 1 | cut -d'"' -f2)"
  _staged_frida="$(grep '^FRIDA_MD5=' "$STAGE/me.sh" 2>/dev/null | head -n 1 | cut -d'"' -f2)"
  _staged_libsize="$(grep '^LIB_SIZE=' "$STAGE/me.sh" 2>/dev/null | head -n 1 | cut -d'=' -f2 | tr -d '"')"
  _staged_fridasize="$(grep '^FRIDA_SIZE=' "$STAGE/me.sh" 2>/dev/null | head -n 1 | cut -d'=' -f2 | tr -d '"')"
  _stage_lib_actual="$(md5sum "$STAGE/libIIUniversalMenu.so" 2>/dev/null | awk '{print $1}')"
  _stage_frida_actual="$(md5sum "$STAGE/frida-inject" 2>/dev/null | awk '{print $1}')"
  _stage_lib_size="$(stat -c %s "$STAGE/libIIUniversalMenu.so" 2>/dev/null || true)"
  _stage_frida_size="$(stat -c %s "$STAGE/frida-inject" 2>/dev/null || true)"
  if [ -z "$_staged_ver" ] || [ -z "$_staged_lib" ] || [ -z "$_staged_frida" ] || \
     [ -z "$_staged_libsize" ] || [ -z "$_staged_fridasize" ] || \
     [ "$_staged_lib" != "$_stage_lib_actual" ] || \
     [ "$_staged_frida" != "$_stage_frida_actual" ] || \
     [ "$_staged_libsize" != "$_stage_lib_size" ] || \
     [ "$_staged_fridasize" != "$_stage_frida_size" ] || version_lt "$_staged_ver" "$VERSION"; then
    rm -rf "$STAGE" 2>/dev/null || true
    return 1
  fi

  # Drop the verification sentinel before replacing anything, so an
  # interrupted install can never leave a stale ".payload.ok" behind.
  rm -f "$DIR/.payload.ok" 2>/dev/null || true

  # Install the new script atomically too. Older me.sh builds never replaced
  # themselves, which is how a Quest could keep running an old 4.3.1 payload
  # forever even after the bundle and library had been updated.
  chmod 700 "$STAGE/me.sh" 2>/dev/null || true
  _new_md5="$(md5sum "$STAGE/me.sh" 2>/dev/null | awk '{print $1}')"
  _old_md5="$(md5sum "$SELF" 2>/dev/null | awk '{print $1}')"
  if ! mv -f "$STAGE/me.sh" "$SELF" 2>/dev/null; then
    rm -rf "$STAGE" 2>/dev/null || true
    return 1
  fi
  chmod 700 "$SELF" 2>/dev/null || true
  if [ -n "$_new_md5" ] && [ "$_new_md5" != "$_old_md5" ]; then
    SCRIPT_UPDATED=1
  fi

  _install_ok=1
  for _f in frida-inject libIIUniversalMenu.so me_dlopen.js.in me_onload.js.in README.txt; do
    if [ -f "$STAGE/$_f" ]; then
      mv -f "$STAGE/$_f" "$DIR/$_f" 2>/dev/null || { _install_ok=0; break; }
    fi
  done
  rm -rf "$STAGE" 2>/dev/null || true
  if [ "$_install_ok" != 1 ]; then
    rm -f "$DIR/.payload.ok" "$DIR/.menu.version" "$DIR/.bundle.md5" 2>/dev/null || true
    return 1
  fi
  chmod 700 "$DIR/frida-inject" 2>/dev/null || true
  chmod 700 "$SELF" 2>/dev/null || true
  chmod 600 "$DIR/libIIUniversalMenu.so" "$DIR/me_dlopen.js.in" "$DIR/me_onload.js.in" "$DIR/README.txt" 2>/dev/null || true

  # Verify what actually landed in $DIR before publishing the sentinels.
  _inst_lib="$(md5sum "$DIR/libIIUniversalMenu.so" 2>/dev/null | awk '{print $1}')"
  _inst_frida="$(md5sum "$DIR/frida-inject" 2>/dev/null | awk '{print $1}')"
  if [ "$_inst_lib" != "$_staged_lib" ] || [ "$_inst_frida" != "$_staged_frida" ]; then
    rm -f "$DIR/.payload.ok" "$DIR/.menu.version" "$DIR/.bundle.md5" 2>/dev/null || true
    return 1
  fi
  printf '%s\n' "$_staged_ver" > "$DIR/.menu.version" 2>/dev/null || true
  md5sum "$ZIP" 2>/dev/null | awk '{print $1}' > "$DIR/.bundle.md5" 2>/dev/null || true
  printf '%s' "$_staged_ver:$_staged_lib:$_staged_frida" > "$DIR/.payload.ok" 2>/dev/null || true
  return 0
}

reload_updated_script() {
  [ "${SCRIPT_UPDATED:-0}" = 1 ] || return 1
  chmod 700 "$SELF" 2>/dev/null || true
  _newver="$(grep '^VERSION=' "$SELF" 2>/dev/null | head -n 1 | cut -d'"' -f2)"
  say "Injector script updated to v${_newver:-new}; reloading..."
  if [ -n "${ORIG_ARG:-}" ] && [ "$ORIG_ARG" != "refresh" ] && [ "$ORIG_ARG" != "update" ]; then
    exec sh "$SELF" "$ORIG_ARG"
  fi
  exec sh "$SELF"
}

fetch_bundle() {
  TMPZIP="$DIR/.me-device.$$.zip"
  rm -f "$TMPZIP" 2>/dev/null || true
  say "Downloading ME Universal payload bundle..."
  if download_file "$BUNDLE_URL" "$TMPZIP" && [ -s "$TMPZIP" ]; then
    if mv -f "$TMPZIP" "$ZIP" 2>/dev/null; then return 0; fi
  fi
  rm -f "$TMPZIP" 2>/dev/null || true
  return 1
}

harden_payload_dir() {
  # Root-only payload directory: other apps/processes cannot list it or read
  # the engine, library, loader scripts or injector logs.
  chown 0:0 "$DIR" 2>/dev/null || true
  for f in me.sh frida-inject libIIUniversalMenu.so me_dlopen.js.in me_onload.js.in README.txt me-device.zip .payload.ok .bundle.md5 .menu.version .anchor_mode .update_check .libsweep last_inject.log; do
    [ -e "$DIR/$f" ] && chown 0:0 "$DIR/$f" 2>/dev/null || true
  done
  for f in "$DIR"/.loaded.*; do
    [ -e "$f" ] && chown 0:0 "$f" 2>/dev/null || true
  done
  chmod 700 "$DIR" 2>/dev/null || true
  chmod 700 "$DIR/frida-inject" "$SELF" 2>/dev/null || true
  chmod 600 "$DIR/libIIUniversalMenu.so" "$DIR/me_dlopen.js.in" "$DIR/me_onload.js.in" \
    "$DIR/README.txt" "$DIR/.payload.ok" "$DIR/.bundle.md5" "$DIR/.menu.version" "$DIR/.anchor_mode" "$DIR/.update_check" "$DIR/.libsweep" "$DIR/last_inject.log" "$DIR"/.loaded.* 2>/dev/null || true
  chmod 600 "$DIR/me-device.zip" 2>/dev/null || true
}

auto_update_check() {
  # Keep on-device payloads current without re-running the bootstrap one-liner.
  # Probes the tiny ondevice/me.sh on main at most once per UPDATE_INTERVAL
  # seconds (default 6h; ME_AUTO_UPDATE=0 disables, ME_UPDATE_INTERVAL=seconds
  # overrides) and downloads + verifies the full bundle only when the remote
  # version is strictly newer.  Failures are silent and keep the installed
  # payload; extract_bundle also refuses to downgrade.
  case "${ME_AUTO_UPDATE:-1}" in
    0|false|no|off|False|No|Off|FALSE|NO|OFF) return 0 ;;
  esac
  case "${UPDATE_INTERVAL:-21600}" in
    ''|*[!0-9]*) UPDATE_INTERVAL=21600 ;;
  esac
  [ "$UPDATE_INTERVAL" -gt 0 ] || return 0
  _now="$(date +%s 2>/dev/null || echo 0)"
  case "$_now" in ''|*[!0-9]*) return 0 ;; esac
  _last="$(cat "$UPDATE_CHECK_FILE" 2>/dev/null | tr -d ' \r\n')"
  case "$_last" in ''|*[!0-9]*) _last=0 ;; esac
  if [ "$_last" -gt 0 ] && [ $((_now - _last)) -lt "$UPDATE_INTERVAL" ]; then
    return 0
  fi
  mkdir -p "$DIR" 2>/dev/null || true
  printf '%s\n' "$_now" > "$UPDATE_CHECK_FILE" 2>/dev/null || true
  chmod 600 "$UPDATE_CHECK_FILE" 2>/dev/null || true
  _tmp="$DIR/.me.remote.$$"
  if ! download_quick "$SCRIPT_URL" "$_tmp" || [ ! -s "$_tmp" ]; then
    rm -f "$_tmp" 2>/dev/null || true
    return 0
  fi
  _rver="$(grep '^VERSION=' "$_tmp" 2>/dev/null | head -n 1 | cut -d'"' -f2)"
  rm -f "$_tmp" 2>/dev/null || true
  if [ -z "$_rver" ] || ! version_lt "$VERSION" "$_rver"; then
    return 0
  fi
  say "Update available: v$VERSION -> v$_rver (auto-update)."
  if fetch_bundle && extract_bundle; then
    harden_payload_dir 2>/dev/null || true
    if [ "${SCRIPT_UPDATED:-0}" = 1 ]; then
      reload_updated_script
    fi
    say "Payload updated to v$_rver."
    return 0
  fi
  warn "Auto-update to v$_rver failed; keeping installed v$VERSION."
  return 0
}

# Replace every stale libIIUniversalMenu.so on the headset with the verified
# payload library.  Root spawned from ME-Injector runs inside the app's private
# mount namespace (where other users/apps' data dirs are hidden); /proc/1/root
# resolves through init's mount namespace so all /data/user/<n>/<pkg>/files
# copies are visible and replaced, not a shadow copy on tmpfs.
sweep_replace_one() {
  _swf="$1"
  case "$_swf" in *"/com.jittles.thedayitbegan/"*) return 0 ;; esac
  case "${_swf##*/}" in *[Tt][Dd][Ii][Bb]*) return 0 ;; esac
  [ -f "$_swf" ] || return 0
  if [ "$(stat -c %s "$_swf" 2>/dev/null || true)" = "$LIB_SIZE" ] && \
     [ "$(md5sum "$_swf" 2>/dev/null | awk '{print $1}')" = "$LIB_MD5" ]; then
    return 0
  fi
  _swdir="$(dirname "$_swf")"
  _swtmp="$_swdir/.libIIUniversalMenu.so.me"
  _swuid="$(stat -c %u "$_swf" 2>/dev/null || echo 0)"
  _swgid="$(stat -c %g "$_swf" 2>/dev/null || echo 0)"
  _swmode="$(stat -c %a "$_swf" 2>/dev/null || echo 755)"
  _swctx="$(stat -c %C "$_swdir" 2>/dev/null | tr -d '\r\n' || true)"
  rm -f "$_swtmp" 2>/dev/null || true
  cp "$DIR/libIIUniversalMenu.so" "$_swtmp" 2>/dev/null || return 1
  chown "$_swuid:$_swgid" "$_swtmp" 2>/dev/null || true
  chmod "$_swmode" "$_swtmp" 2>/dev/null || chmod 755 "$_swtmp" 2>/dev/null || true
  case "$_swctx" in u:object_r:*) chcon "$_swctx" "$_swtmp" 2>/dev/null || true ;; esac
  if [ "$(md5sum "$_swtmp" 2>/dev/null | awk '{print $1}')" != "$LIB_MD5" ]; then
    rm -f "$_swtmp" 2>/dev/null || true
    return 1
  fi
  if ! mv -f "$_swtmp" "$_swf" 2>/dev/null; then
    rm -f "$_swtmp" 2>/dev/null || true
    return 1
  fi
  chown "$_swuid:$_swgid" "$_swf" 2>/dev/null || true
  chmod "$_swmode" "$_swf" 2>/dev/null || true
  case "$_swctx" in u:object_r:*) chcon "$_swctx" "$_swf" 2>/dev/null || true ;; esac
  sweep_changed=$((sweep_changed + 1))
  say "Replaced stale library: ${_swf#$_G}"
  return 0
}

sweep_stale_libs() {
  [ -f "$DIR/libIIUniversalMenu.so" ] || return 0
  [ "$(md5sum "$DIR/libIIUniversalMenu.so" 2>/dev/null | awk '{print $1}')" = "$LIB_MD5" ] || return 0
  _mark="$DIR/.libsweep"
  _want="$VERSION:$LIB_MD5"
  if [ "${ME_FORCE_SWEEP:-0}" != 1 ] && [ "$(cat "$_mark" 2>/dev/null)" = "$_want" ]; then
    return 0
  fi
  _G="/proc/1/root"
  if [ ! -d "$_G/data/user" ]; then _G=""; fi
  _slist="$DIR/.sweep.$$"
  _sseen="$DIR/.sweepseen.$$"
  : > "$_slist" 2>/dev/null || return 0
  : > "$_sseen" 2>/dev/null || true
  if command -v find >/dev/null 2>&1; then
    # Shallow scan covers every /data/user/<n>/<pkg>/files dir (all users);
    # the explicit globs below also catch older bundled-payload caches and the
    # current app cache without walking all 200+ app data trees (which is slow).
    for _sroot in "$_G/data/user" "$_G/data/local/tmp" "$_G/data/media"; do
      [ -d "$_sroot" ] || continue
      _sdepth=4
      [ "$_sroot" = "$_G/data/media" ] && _sdepth=5
      find "$_sroot" -maxdepth "$_sdepth" -type f -name 'libIIUniversalMenu*.so' 2>/dev/null >> "$_slist" || true
    done
  fi
  for _sf in \
    "$_G"/data/user/*/*/files/libIIUniversalMenu*.so \
    "$_G"/data/user/*/*/cache/libIIUniversalMenu*.so \
    "$_G"/data/user/*/*/cache/bundled-payload/*/libIIUniversalMenu*.so \
    "$_G"/data/user/*/*/code_cache/libIIUniversalMenu*.so \
    "$_G"/data/user/*/*/no_backup/libIIUniversalMenu*.so \
    "$_G"/data/data/*/files/libIIUniversalMenu*.so \
    "$_G"/data/data/*/cache/libIIUniversalMenu*.so \
    "$_G"/data/data/*/cache/bundled-payload/*/libIIUniversalMenu*.so \
    "$_G"/data/local/tmp/libIIUniversalMenu*.so \
    "$_G"/data/local/tmp/*/libIIUniversalMenu*.so \
    "$_G"/data/local/tmp/*/*/libIIUniversalMenu*.so \
    "$_G"/data/media/*/Download/libIIUniversalMenu*.so; do
    [ -f "$_sf" ] && printf '%s\n' "$_sf" >> "$_slist"
  done
  sweep_changed=0
  _sfailed=0
  while IFS= read -r _sf; do
    [ -n "$_sf" ] || continue
    case "$_sf" in *"/com.jittles.thedayitbegan/"*) continue ;; esac
    case "${_sf##*/}" in *[Tt][Dd][Ii][Bb]*) continue ;; esac
    if grep -qxF "$_sf" "$_sseen" 2>/dev/null; then continue; fi
    printf '%s\n' "$_sf" >> "$_sseen" 2>/dev/null || true
    case "$_sf" in "$DIR/libIIUniversalMenu.so"|"$_G$DIR/libIIUniversalMenu.so") continue ;; esac
    if ! sweep_replace_one "$_sf"; then
      _sfailed=$((_sfailed + 1))
      warn "Could not replace stale library: ${_sf#$_G}"
    fi
  done < "$_slist"
  rm -f "$_slist" "$_sseen" 2>/dev/null || true
  if [ "$sweep_changed" -gt 0 ]; then
    say "Stale library sweep: replaced $sweep_changed old libIIUniversalMenu.so file(s) with v$VERSION."
  fi
  if [ "$_sfailed" = 0 ]; then
    printf '%s' "$_want" > "$_mark" 2>/dev/null || true
    chmod 600 "$_mark" 2>/dev/null || true
  fi
  [ "$_sfailed" = 0 ]
}

payload_ready() {
  harden_payload_dir
  sweep_stale_libs || true
  return 0
}

ensure_payload() {
  auto_update_check
  if payload_verified; then
    payload_ready
    return 0
  fi
  if payload_present && verify_payload_deep; then
    payload_ready
    return 0
  fi

  if [ -f "$ZIP" ]; then
    say "Extracting payload bundle..."
    extract_bundle || true
    reload_updated_script || true
  fi
  if verify_payload_deep; then
    payload_ready
    return 0
  fi

  if fetch_bundle; then
    say "Extracting payload bundle..."
    extract_bundle || true
    reload_updated_script || true
  fi
  if verify_payload_deep; then
    payload_ready
    return 0
  fi
  die "payload missing or corrupt in $DIR (need frida-inject, libIIUniversalMenu.so, me_dlopen.js.in, me_onload.js.in). Check the Quest's internet connection and re-run the bootstrap command."
}

refresh_payload() {
  if fetch_bundle && extract_bundle; then
    if [ "${SCRIPT_UPDATED:-0}" = 1 ]; then
      harden_payload_dir
      reload_updated_script
    fi
    if verify_payload_deep; then
      harden_payload_dir
      ME_FORCE_SWEEP=1 sweep_stale_libs || true
      say "Payload refreshed."
      return 0
    fi
  fi
  if verify_payload_deep; then
    harden_payload_dir
  else
    rm -f "$DIR/.payload.ok" 2>/dev/null || true
  fi
  warn "Payload refresh failed; existing payload was left in place if intact."
  return 1
}

# Scan for running 64-bit Unity IL2CPP processes. Sets UP_LIST as pid|pkg|uid|user lines.
# One awk pass reads candidate app maps (much faster than forking grep per /proc/*).
scan_unity_procs() {
  UP_LIST="$(ps -A -o PID,NAME 2>/dev/null | awk '
    NR > 1 && NF >= 2 {
      pid = $1; name = $2;
      if (name ~ /^\[/) next;
      if (name !~ /\./) next;
      sub(/:.*/, "", name);
      if (name == "com.jittles.thedayitbegan") next;
      if (name ~ /^(com\.oculus\.|com\.meta\.|com\.facebook\.|com\.android\.|com\.google\.android\.|android\.|system\.|com\.sukisu\.|bin\.mt\.plus|ru\.zdevs\.|com\.cxinventor\.|com\.anagan79\.|moe\.shizuku\.)/) next;
      f = "/proc/" pid "/maps";
      found = 0;
      while ((getline line < f) > 0) {
        if (index(line, "libil2cpp.so") > 0) { found = 1; break; }
      }
      close(f);
      if (!found) next;
      uid = "";
      sf = "/proc/" pid "/status";
      while ((getline sline < sf) > 0) {
        if (index(sline, "Uid:") == 1) { split(sline, a, /[ \t]+/); uid = a[2]; break; }
      }
      close(sf);
      if (uid == "") next;
      printf "%s|%s|%s|%d\n", pid, name, uid, int(uid / 100000);
    }')"
}

proc_line_for_pkg() {
  printf '%s' "$UP_LIST" | awk -F'|' -v p="$1" '$2==p { print; exit }'
}

proc_count() {
  if [ -z "$UP_LIST" ]; then echo 0; return; fi
  printf '%s' "$UP_LIST" | awk 'NF>0 { c++ } END { print c+0 }'
}

# Parse foreground candidates from dumpsys. Sets FG_LIST as "user pkg" lines.
parse_fg() {
  FG_LIST="$(dumpsys activity activities 2>/dev/null | \
    grep -E 'topResumedActivity=|ResumedActivity:|mResumedActivity:|mFocusedApp=' | \
    sed -n 's/.* u\([0-9][0-9]*\) \([A-Za-z0-9_.][A-Za-z0-9_.]*\)\/.*/\1 \2/p' | \
    awk 'NF==2 { print; exit }')"
  if [ -z "$FG_LIST" ]; then
    FG_LIST="$(dumpsys window 2>/dev/null | \
      grep -E 'mCurrentFocus=|mFocusedApp=' | \
      sed -n 's/.* u\([0-9][0-9]*\) \([A-Za-z0-9_.][A-Za-z0-9_.]*\)\/.*/\1 \2/p' | \
      awk 'NF==2 { print; exit }')"
  fi
}

first_fg() {
  printf '%s\n' "$FG_LIST" | awk 'NF==2 { print; exit }'
}

first_game_fg() {
  if [ -z "$FG_LIST" ]; then return 0; fi
  printf '%s\n' "$FG_LIST" | while read -r fu fp; do
    case "$fp" in
      com.oculus.*|com.meta.*|com.facebook.*|com.android.*|com.google.android.*) continue ;;
    esac
    if printf '%s' "$UP_LIST" | awk -F'|' -v p="$fp" '$2==p { found=1 } END { exit !found }'; then
      printf '%s %s\n' "$fu" "$fp"
      break
    fi
  done
}

find_install_user() {
  p="$1"
  if printf '%s' "$UP_LIST" | awk -F'|' -v p="$p" '$2==p { found=1 } END { exit !found }'; then
    printf '%s' "$UP_LIST" | awk -F'|' -v p="$p" '$2==p { print $4; exit }'
    return 0
  fi
  users="$(pm list users 2>/dev/null | sed -n 's/.*UserInfo{\([0-9][0-9]*\):.*/\1/p')"
  for u in $users 10 0; do
    if pm list packages --user "$u" "$p" 2>/dev/null | grep -q "package:$p"; then
      echo "$u"
      return 0
    fi
  done
  return 1
}

component_for_pkg() {
  p="$1"
  dumpsys package "$p" 2>/dev/null | awk -v p="$p/" '/filter/ && index($0,p) { for(i=1;i<=NF;i++) if (index($i,p)==1) { print $i; exit } }'
}

launch_and_wait() {
  p="$1"
  u="$2"
  comp="$(component_for_pkg "$p")"
  [ -n "$comp" ] || comp="$p/com.unity3d.player.UnityPlayerActivity"
  say "Launching $(label_for_pkg "$p") (user $u)..." >&2
  am start --user "$u" -n "$comp" >/dev/null 2>&1 || cmd activity start-activity --user "$u" -n "$comp" >/dev/null 2>&1 || true
  waited=0
  while [ "$waited" -lt 90 ]; do
    sleep 1
    waited=$((waited + 1))
    scan_unity_procs
    line="$(proc_line_for_pkg "$p")"
    if [ -n "$line" ]; then
      printf '%s\n' "$line"
      return 0
    fi
  done
  return 1
}

nap() {
  sleep 0.2 2>/dev/null || sleep 1
}

STEALTH_DIR="$DIR/.s"
STEALTH_BIN="$STEALTH_DIR/media.codec"
STAGE_PID=""
STAGE_FILES=""

cleanup_stage_files() {
  if [ -n "${STAGE_PID:-}" ] && kill -0 "$STAGE_PID" 2>/dev/null; then
    kill "$STAGE_PID" 2>/dev/null || true
    sleep 0.2 2>/dev/null || true
    if kill -0 "$STAGE_PID" 2>/dev/null; then kill -9 "$STAGE_PID" 2>/dev/null || true; fi
  fi
  STAGE_PID=""
  if [ -n "${STAGE_FILES:-}" ]; then
    rm -f $STAGE_FILES 2>/dev/null || true
    STAGE_FILES=""
  fi
}
trap cleanup_stage_files EXIT

prepare_stealth_bin() {
  mkdir -p "$STEALTH_DIR" 2>/dev/null || return 1
  rm -f "$STEALTH_BIN" 2>/dev/null || true
  ln "$DIR/frida-inject" "$STEALTH_BIN" 2>/dev/null || cp "$DIR/frida-inject" "$STEALTH_BIN" 2>/dev/null || return 1
  chown 0:0 "$DIR" "$STEALTH_DIR" "$STEALTH_BIN" 2>/dev/null || true
  chmod 700 "$DIR" "$STEALTH_DIR" 2>/dev/null || true
  chmod 700 "$STEALTH_BIN" 2>/dev/null || true
  return 0
}

# Kill orphaned injector sessions left behind by an earlier app update/reinstall.
# An old interactive `sh .../me.sh` can otherwise stay alive and deploy a stale
# in-memory copy of the payload while a new APK is being installed.
# Uses one ps+awk pass: looping /proc/* with tr/sed forks thousands of
# processes on a Quest (726 processes) and delayed every injector start ~30s.
kill_stale_injectors() {
  _stale="$(ps -A -o PID,ARGS 2>/dev/null | awk -v self="$$" -v a="$DIR/me.sh" -v b="/data/local/tmp/me/me.sh" '
    $1 ~ /^[0-9]+$/ && $1 != self {
      base = $2; sub(/^.*\//, "", base);
      if ((base == "sh" || base == "dash" || base == "bash") && ($3 == a || $3 == b)) print $1;
      else if ((base == "sh" || base == "dash" || base == "bash") && $3 == "-c" && index($0, "D=/data/local/tmp/me; S=") > 0) print $1;
    }')"
  for _q in $_stale; do
    if kill -9 "$_q" 2>/dev/null; then
      say "Stopped stale injector session (pid $_q)."
    fi
  done
  return 0
}

detach_frida() {
  fp="$1"
  if kill -0 "$fp" 2>/dev/null; then
    kill "$fp" 2>/dev/null || true
    k=0
    while kill -0 "$fp" 2>/dev/null && [ "$k" -lt 20 ]; do
      nap
      k=$((k + 1))
    done
    if kill -0 "$fp" 2>/dev/null; then
      kill -9 "$fp" 2>/dev/null || true
    fi
  fi
  wait "$fp" 2>/dev/null || true
}

inject_proc() {
  pid="$1"; pkg="$2"; uid="$3"; user="$4"
  case "$pkg" in
    com.jittles.thedayitbegan)
      warn "TDiB is intentionally blocked by policy."
      return 1 ;;
  esac
  [ -n "$pid" ] && [ -n "$pkg" ] && [ -n "$uid" ] && [ -n "$user" ] || { warn "invalid process info"; return 1; }

  if ! grep -q "libil2cpp.so" "/proc/$pid/maps" 2>/dev/null; then
    warn "$pkg (pid $pid) is no longer a running Unity IL2CPP process."
    return 1
  fi
  if ! pid_is_arm64 "$pid"; then
    warn "$(label_for_pkg "$pkg") ($pkg) is a 32-bit process; ME Universal Menu requires a 64-bit arm64-v8a Unity IL2CPP game."
    warn "32-bit / armeabi-v7a games are not supported by this arm64-only library."
    return 1
  fi

  ensure_payload || return 1
  # Root spawned by ME-Injector can run in the app's private mount namespace
  # where other users' /data/user/<n> directories do not exist.  Replace every
  # stale libIIUniversalMenu.so through init's namespace (/proc/1/root) first.
  # .libsweep is version+md5 keyed so this is a one-time cost per app/menu
  # update; normal injects have all files current and skip the scan.
  sweep_stale_libs || true

  if grep -q "libIIUniversalMenu.so" "/proc/$pid/maps" 2>/dev/null; then
    if mapped_lib_current "$pid"; then
      if loaded_marker_ok "$pid" || menu_initialized "$pid"; then
        write_loaded_marker "$pid" 2>/dev/null || true
        say "ME Universal Menu v$VERSION is already loaded in $(label_for_pkg "$pkg") (pid $pid)."
        say "Close and reopen the game if you want to reload it."
        return 0
      fi
      warn "libIIUniversalMenu.so (v$VERSION) is mapped in $(label_for_pkg "$pkg") (pid $pid),"
      warn "but the menu has not been verified as initialized."
      warn "Close and reopen the game, then inject again."
      return 1
    fi
    _oldinode="$(mapped_lib_inode "$pid")"
    _oldpath="$(mapped_lib_path "$pid")"
    warn "An old/stale libIIUniversalMenu.so is still mapped in $(label_for_pkg "$pkg") (pid $pid)."
    warn "  mapped inode: ${_oldinode:-unknown}"
    warn "  mapped path : ${_oldpath:-unknown}"
    warn "The on-disk library has been updated to v$VERSION, but a running game keeps"
    warn "the old library in memory. Close and reopen the game completely, then inject again."
    return 1
  fi

  kill_stale_injectors
  SRC="$DIR/libIIUniversalMenu.so"
  SRC_MD5="$(md5sum "$SRC" 2>/dev/null | awk '{print $1}')"
  if [ -z "$SRC_MD5" ] || [ "$SRC_MD5" != "$LIB_MD5" ]; then
    rm -f "$DIR/.payload.ok" 2>/dev/null || true
    ensure_payload || return 1
    SRC_MD5="$(md5sum "$SRC" 2>/dev/null | awk '{print $1}')"
  fi
  if [ -z "$SRC_MD5" ] || [ "$SRC_MD5" != "$LIB_MD5" ]; then
    warn "payload library checksum mismatch (got ${SRC_MD5:-missing}, need $LIB_MD5 for v$VERSION)"
    return 1
  fi
  prepare_stealth_bin || { warn "could not prepare the stealth injector binary in $STEALTH_DIR"; return 1; }

  # Deploy through the target process's own root (/proc/<pid>/root).  The
  # injector shell may be trapped in a private app mount namespace where
  # /data/user/10 is a shadow directory; writing there is invisible to the
  # game, which then dlopen()s the old real file and still reports success.
  TROOT="/proc/$pid/root"
  [ -d "$TROOT" ] || { warn "cannot access target process root $TROOT"; return 1; }
  if [ -d "$TROOT/data/user/$user/$pkg" ]; then
    APP_DATA="/data/user/$user/$pkg"
  elif [ -d "$TROOT/data/data/$pkg" ]; then
    APP_DATA="/data/data/$pkg"
  elif [ -d "$TROOT/data/user/$user" ]; then
    APP_DATA="/data/user/$user/$pkg"
  elif [ -d "$TROOT/data/data" ]; then
    APP_DATA="/data/data/$pkg"
  else
    warn "cannot resolve the app data dir for $pkg (user $user) in the target namespace"
    return 1
  fi
  FILES="$APP_DATA/files"
  RAPP="$TROOT$APP_DATA"
  RFILES="$TROOT$FILES"
  RFILES_EXISTED=0
  [ -d "$RFILES" ] && RFILES_EXISTED=1
  mkdir -p "$RFILES" 2>/dev/null || { warn "could not create $FILES (via $RFILES)"; return 1; }
  # Prefer the real SELinux label of the existing app data dir (it carries the
  # per-app categories).  Use paths through /proc/<pid>/root so the label and
  # write target come from the game's namespace, not the app's shadow view.
  CTX="$(stat -c %C "$RAPP" 2>/dev/null | tr -d '\r\n' || true)"
  case "$CTX" in
    u:object_r:app_data_file:*) ;;
    *) CTX="$(stat -c %C "$RFILES" 2>/dev/null | tr -d '\r\n' || true)" ;;
  esac
  case "$CTX" in
    u:object_r:*) ;;
    *) CTX="u:object_r:app_data_file:s0:c$(( (uid % 100000) % 10000 )),c256,c$((512 + user)),c768" ;;
  esac
  if [ "$RFILES_EXISTED" = 0 ]; then
    chown "$uid:$uid" "$RFILES" 2>/dev/null || true
    chmod 771 "$RFILES" 2>/dev/null || true
    chcon "$CTX" "$RFILES" 2>/dev/null || true
  fi

  SRC="$DIR/libIIUniversalMenu.so"
  DST="$FILES/libIIUniversalMenu.so"
  RDST="$TROOT$DST"
  RTMP="$RFILES/.libIIUniversalMenu.so.me"
  OLD_MD5="$(md5sum "$RDST" 2>/dev/null | awk '{print $1}' || true)"
  rm -f "$RTMP" 2>/dev/null || true
  cp "$SRC" "$RTMP" 2>/dev/null || { warn "could not copy library into $FILES via target namespace"; return 1; }
  chown "$uid:$uid" "$RTMP" 2>/dev/null || true
  chmod 755 "$RTMP" 2>/dev/null || true
  chcon "$CTX" "$RTMP" 2>/dev/null || true

  TMP_MD5="$(md5sum "$RTMP" 2>/dev/null | awk '{print $1}')"
  if [ -z "$SRC_MD5" ] || [ "$SRC_MD5" != "$TMP_MD5" ]; then
    rm -f "$RTMP" 2>/dev/null || true
    warn "library checksum mismatch after copy (via target namespace)"
    return 1
  fi
  mv -f "$RTMP" "$RDST" 2>/dev/null || { rm -f "$RTMP" 2>/dev/null || true; warn "could not move library into place via target namespace"; return 1; }
  chown "$uid:$uid" "$RDST" 2>/dev/null || true
  chmod 755 "$RDST" 2>/dev/null || true
  chcon "$CTX" "$RDST" 2>/dev/null || true
  DST_MD5="$(md5sum "$RDST" 2>/dev/null | awk '{print $1}')"
  if [ -z "$DST_MD5" ] || [ "$DST_MD5" != "$LIB_MD5" ]; then
    warn "deployed library checksum mismatch (got ${DST_MD5:-missing}, need $LIB_MD5 for v$VERSION)"
    return 1
  fi
  DEPLOYED_INODE="$(stat -c %i "$RDST" 2>/dev/null || true)"
  if [ -z "$DEPLOYED_INODE" ]; then
    warn "could not stat the deployed library in the target namespace"
    return 1
  fi
  if [ -n "$OLD_MD5" ] && [ "$OLD_MD5" != "$LIB_MD5" ]; then
    say "Replaced old library in $(label_for_pkg "$pkg") files dir (old md5 $OLD_MD5)"
  fi

  API_LEVEL="$(getprop ro.build.version.sdk 2>/dev/null | tr -d '\r\n')"
  case "$API_LEVEL" in
    ''|*[!0-9]*) warn "could not read ro.build.version.sdk for the Frida agent patch."; return 1 ;;
  esac
  if [ "$API_LEVEL" -lt 1 ] || [ "$API_LEVEL" -gt 99 ]; then
    warn "invalid Android API level '$API_LEVEL' for the Frida agent patch."
    return 1
  fi

  DL_NAME=".cache_dl.$$.js"
  OL_NAME=".cache_ol.$$.js"
  load_anchor_mode
  DL_JS="$STEALTH_DIR/$DL_NAME"
  OL_JS="$STEALTH_DIR/$OL_NAME"
  DL_LOG="$STEALTH_DIR/.cache_dl.$$.log"
  OL_LOG="$STEALTH_DIR/.cache_ol.$$.log"
  sed -e "s|@LIB_PATH@|$DST|g" -e "s|@API_LEVEL@|$API_LEVEL|g" -e "s|@LIB_VERSION_CODE@|$LIB_VERSION_CODE|g" "$DIR/me_dlopen.js.in" > "$DL_JS" 2>/dev/null || { warn "could not create dlopen loader script"; return 1; }
  sed -e "s|@API_LEVEL@|$API_LEVEL|g" -e "s|@ANCHOR_MODE@|$ANCHOR_MODE|g" -e "s|@LIB_VERSION_CODE@|$LIB_VERSION_CODE|g" "$DIR/me_onload.js.in" > "$OL_JS" 2>/dev/null || { warn "could not create onload loader script"; rm -f "$DL_JS" 2>/dev/null || true; return 1; }
  if grep -q "@LIB_VERSION_CODE@" "$DL_JS" "$OL_JS" 2>/dev/null; then
    rm -f "$DL_JS" "$OL_JS" 2>/dev/null || true
    warn "loader script version placeholder was not substituted"
    return 1
  fi
  chmod 600 "$DL_JS" "$OL_JS" 2>/dev/null || true
  STAGE_FILES="$DL_JS $OL_JS $DL_LOG $OL_LOG"

  : > "$LOG" 2>/dev/null || true
  say "Deploying to $DST"
  say "Injecting into $(label_for_pkg "$pkg") ($pkg, pid $pid, user $user)..."
  if [ "$ANCHOR_MODE" != "0" ]; then
    say "Startup menu anchor: $(anchor_label "$ANCHOR_MODE")"
  fi

  # Stage 1: short-lived attach calls dlopen(RTLD_NOW), then detach.
  : > "$DL_LOG" 2>/dev/null || true
  ( cd "$STEALTH_DIR" && exec ./media.codec -p "$pid" -s "./$DL_NAME" ) > "$DL_LOG" 2>&1 &
  FPID=$!
  STAGE_PID="$FPID"
  S1_OK=0
  i=0
  while [ "$i" -lt 75 ]; do
    if grep -q "ME_DLOPEN_OK" "$DL_LOG" 2>/dev/null; then S1_OK=1; break; fi
    if grep -q "ME_DLOPEN_ERR" "$DL_LOG" 2>/dev/null; then break; fi
    if ! kill -0 "$FPID" 2>/dev/null; then break; fi
    nap
    i=$((i + 1))
  done
  detach_frida "$FPID"
  STAGE_PID=""
  cat "$DL_LOG" >> "$LOG" 2>/dev/null || true
  if [ "$S1_OK" != "1" ]; then
    warn "dlopen stage failed."
    cat "$DL_LOG" 2>/dev/null >&2
    if grep -q "32-bit" "$DL_LOG" 2>/dev/null; then
      warn "This game is 32-bit; only 64-bit arm64-v8a Unity IL2CPP games are supported."
    elif grep -q "stale" "$DL_LOG" 2>/dev/null; then
      warn "The loader rejected a stale/old libIIUniversalMenu.so (expected v$VERSION, build $LIB_VERSION_CODE)."
      warn "Close and reopen the game completely, then inject again."
    elif grep -q "dlopen returned NULL" "$DL_LOG" 2>/dev/null; then
      warn "The linker error after 'dlopen returned NULL:' above is the exact reason (missing/corrupt file, permissions, namespace or symbol error)."
      warn "Try restarting the game and injecting again; if it persists run 'sh $SELF logs'."
    fi
    cleanup_stage_files
    return 1
  fi
  # Let the first session fully detach, then verify the target survived.
  sleep 1
  if ! kill -0 "$pid" 2>/dev/null || ! grep -q "libIIUniversalMenu.so" "/proc/$pid/maps" 2>/dev/null; then
    warn "Target process died or library was unmapped after dlopen."
    cleanup_stage_files
    return 1
  fi
  MAP_INODES="$(awk 'index($0,"libIIUniversalMenu.so"){print $5}' "/proc/$pid/maps" 2>/dev/null | sort -u | tr '\n' ' ')"
  if [ "$MAP_INODES" != "$DEPLOYED_INODE " ]; then
    warn "A stale libIIUniversalMenu.so was loaded (mapped inodes: ${MAP_INODES:-none}; expected $DEPLOYED_INODE for v$VERSION)."
    warn "Close and reopen the game completely, then inject again."
    cleanup_stage_files
    return 1
  fi

  # Stage 2: fresh attach calls JNI_OnLoad with the existing JavaVM, then detach.
  OL_START="$(date +%s 2>/dev/null || echo 0)"
  : > "$OL_LOG" 2>/dev/null || true
  ( cd "$STEALTH_DIR" && exec ./media.codec -p "$pid" -s "./$OL_NAME" ) > "$OL_LOG" 2>&1 &
  FPID=$!
  STAGE_PID="$FPID"
  S2_OK=0
  i=0
  while [ "$i" -lt 125 ]; do
    if grep -q "ME_ONLOAD_OK" "$OL_LOG" 2>/dev/null; then S2_OK=1; break; fi
    if grep -q "ME_ONLOAD_ERR" "$OL_LOG" 2>/dev/null; then break; fi
    if ! kill -0 "$FPID" 2>/dev/null; then break; fi
    nap
    i=$((i + 1))
  done
  detach_frida "$FPID"
  STAGE_PID=""
  cat "$OL_LOG" >> "$LOG" 2>/dev/null || true
  cleanup_stage_files

  if [ "$S2_OK" != "1" ]; then
    warn "JNI_OnLoad stage failed."
    cat "$LOG" 2>/dev/null >&2
    if grep -q "stale" "$LOG" 2>/dev/null; then
      warn "The loader rejected a stale/old libIIUniversalMenu.so (expected v$VERSION, build $LIB_VERSION_CODE)."
      warn "Close and reopen the game completely, then inject again."
    elif logcat -d -v brief -s UniversalMenu:I 2>/dev/null | grep -q "InitApi missing required symbols"; then
      warn "This game hides or renames its IL2CPP runtime exports (obfuscated libil2cpp build)."
      warn "This game version is not supported by this injector build yet; see the UniversalMenu log for the missing symbols."
    fi
    return 1
  fi
  if ! grep -q "ME_LIB_VERSION $LIB_VERSION_CODE" "$LOG" 2>/dev/null; then
    warn "JNI_OnLoad stage did not report library version $LIB_VERSION_CODE (stale library loaded)."
    cat "$LOG" 2>/dev/null >&2
    return 1
  fi
  if ! grep -q "ME_INIT 1" "$LOG" 2>/dev/null; then
    warn "JNI_OnLoad returned success, but IIUniversalIsInitialized() did not report ready."
    warn "The library is mapped but the menu did not start. Close and reopen the game."
    return 1
  fi
  # ME_LIB_VERSION + ME_INIT 1 + mapped inode prove the menu initialized even
  # when logd rotates or drops the UniversalMenu 'initialized:' logcat line.
  j=0
  while [ "$j" -lt 15 ]; do
    if menu_initialized "$pid" "$((OL_START - 2))"; then break; fi
    if ! kill -0 "$pid" 2>/dev/null; then break; fi
    nap
    j=$((j + 1))
  done
  # Match the desktop injector's post-JNI_OnLoad stability check.
  sleep 4
  if kill -0 "$pid" 2>/dev/null; then
    MAP_INODES="$(awk 'index($0,"libIIUniversalMenu.so"){print $5}' "/proc/$pid/maps" 2>/dev/null | sort -u | tr '\n' ' ')"
    if [ "$MAP_INODES" != "$DEPLOYED_INODE " ]; then
      warn "The mapped libIIUniversalMenu.so changed during verification (inodes: ${MAP_INODES:-none}; expected $DEPLOYED_INODE)."
      warn "Close and reopen the game, then inject again."
      return 1
    fi
    write_loaded_marker "$pid" 2>/dev/null || true
    say "Injected ME Universal Menu v$VERSION into $(label_for_pkg "$pkg") (pid $pid, user $user)."
    say "Go back to the game and press Y on the left controller to open the menu."
    return 0
  fi
  warn "Game process exited after JNI_OnLoad. Check logs: sh $SELF logs"
  return 1
}

inject_pkg() {
  pkg="$1"
  case "$pkg" in
    com.jittles.thedayitbegan) warn "TDiB is intentionally blocked by policy."; return 1 ;;
  esac
  scan_unity_procs
  line="$(proc_line_for_pkg "$pkg")"
  if [ -n "$line" ]; then
    IFS='|' read -r pid p o_uid o_user <<EOF
$line
EOF
    inject_proc "$pid" "$pkg" "$o_uid" "$o_user"
    return $?
  fi
  u="$(find_install_user "$pkg")" || { warn "$pkg is not installed or not running."; return 1; }
  line="$(launch_and_wait "$pkg" "$u")" || { warn "could not launch $pkg (or it did not map libil2cpp.so within 90s)."; return 1; }
  IFS='|' read -r pid p o_uid o_user <<EOF
$line
EOF
  inject_proc "$pid" "$pkg" "$o_uid" "$o_user"
}

inject_alias_or_pkg() {
  arg="$1"
  case "$arg" in
    fearing|gorilla|animal|dumb|kord|lethal|lethalape) inject_pkg "$(known_pkg "${arg%ape}")" ;;
    tdib|thedayitbegan|com.jittles.thedayitbegan) warn "TDiB is intentionally blocked by policy."; return 1 ;;
    *.*) inject_pkg "$arg" ;;
    *) warn "Unknown game/package: $arg"; return 1 ;;
  esac
}

inject_auto() {
  scan_unity_procs
  parse_fg
  line="$(first_game_fg)"
  if [ -n "$line" ]; then
    set -- $line
    fu="$1"; fp="$2"
    pline="$(proc_line_for_pkg "$fp")"
    if [ -n "$pline" ]; then
      IFS='|' read -r pid pkg uid user <<EOF
$pline
EOF
      inject_proc "$pid" "$pkg" "$uid" "$user"
      return $?
    fi
  fi

  cnt="$(proc_count)"
  if [ "$cnt" = "0" ]; then
    warn "No running 64-bit Unity IL2CPP game found. Open a game first, or pick a game from the menu to launch it."
    return 1
  fi
  if [ "$cnt" = "1" ]; then
    line="$(printf '%s' "$UP_LIST" | awk 'NF>0 { print; exit }')"
    IFS='|' read -r pid pkg uid user <<EOF
$line
EOF
    inject_proc "$pid" "$pkg" "$uid" "$user"
    return $?
  fi

  say "Multiple Unity games are running. Choose one:"
  n=0
  printf '%s\n' "$UP_LIST" | while IFS='|' read -r pid pkg uid user; do
    [ -n "${pkg:-}" ] || continue
    n=$((n + 1))
    printf '  %2d  %s  (%s, pid %s, user %s)\n' "$n" "$(label_for_pkg "$pkg")" "$pkg" "$pid" "$user"
  done
  printf 'Select number: '
  IFS= read -r pick || return 1
  case "$pick" in
    ''|*[!0-9]*) warn "Invalid selection."; return 1 ;;
  esac
  line="$(printf '%s' "$UP_LIST" | awk -F'|' -v want="$pick" 'NF>0 { n++; if (n==want) { print; exit } }')"
  [ -n "$line" ] || { warn "Invalid selection."; return 1; }
  IFS='|' read -r pid pkg uid user <<EOF
$line
EOF
  inject_proc "$pid" "$pkg" "$uid" "$user"
}

show_logs() {
  say "Last injector run log ($LOG):"
  if [ -s "$LOG" ]; then cat "$LOG"; else echo "  (empty)"; fi
  echo
  say "Recent UniversalMenu logcat lines:"
  logcat -d -t 400 2>/dev/null | grep -i -E 'UniversalMenu|IIUniversalMenu|ME universal' | tail -n 40 || true
}

show_status() {
  scan_unity_procs
  parse_fg
  echo "  Version       : ME Universal Menu v$VERSION"
  [ -f "$DIR/.menu.version" ] && echo "  Payload ver   : $(cat "$DIR/.menu.version" 2>/dev/null)"
  load_anchor_mode
  echo "  Handheld menu : $(anchor_label "$ANCHOR_MODE")"
  echo "  Injector      : $SELF"
  echo "  Payload dir   : $DIR"
  echo "  Root          : uid $(id -u)"
  echo "  Stealth       : on-device alias + renamed agent/threads (no server/port)"
  if [ -f "$DIR/frida-inject" ]; then
    echo "  Inject engine : $(prepare_stealth_bin 2>/dev/null && "$STEALTH_BIN" --version 2>/dev/null | head -n 1 || echo missing)"
  else
    echo "  Inject engine : missing"
  fi
  fg="$(first_fg)"
  if [ -n "$fg" ]; then
    set -- $fg
    echo "  Foreground    : $(label_for_pkg "$2")  ($2, user $1)"
  else
    echo "  Foreground    : not detected"
  fi
  echo "  Running Unity : $(proc_count)"
  if [ -n "$UP_LIST" ]; then
    printf '%s\n' "$UP_LIST" | while IFS='|' read -r pid pkg uid user; do
      [ -n "${pkg:-}" ] || continue
      loaded="$(menu_label "$pid")"
      if [ "$pkg" = "com.jittles.thedayitbegan" ]; then loaded="blocked";
      elif [ "$loaded" = "not loaded" ] && ! pid_is_arm64 "$pid" 2>/dev/null; then loaded="32-bit unsupported"; fi
      printf '    %-24s %-42s pid %-7s user %s  [%s]\n' "$(label_for_pkg "$pkg")" "$pkg" "$pid" "$user" "$loaded"
    done
  fi
}

print_menu() {
  scan_unity_procs
  parse_fg
  echo "=============================================================="
  echo "  ME UNIVERSAL MENU v$VERSION  |  On-Device Arm64 Injector"
  echo "  Unity IL2CPP only  |  Stealth Frida $FRIDA_VERSION  |  no PC, server or port"
  echo "=============================================================="
  fg="$(first_fg)"
  if [ -n "$fg" ]; then
    set -- $fg
    echo "  Foreground : $(label_for_pkg "$2")  ($2, user $1)"
  else
    echo "  Foreground : not detected"
  fi
  fgline="$(first_game_fg)"
  if [ -n "$fgline" ]; then
    set -- $fgline
    echo "  In-game    : $(label_for_pkg "$2")  ($2, user $1)"
    echo "               Press 'a' to inject this game now."
  else
    echo "  In-game    : no foreground Unity game detected"
  fi
  echo
  echo "  KNOWN GAMES"
  n=0
  for key in fearing gorilla animal dumb kord lethal; do
    n=$((n + 1))
    kp="$(known_pkg "$key")"
    kl="$(known_label "$key")"
    line="$(proc_line_for_pkg "$kp")"
    if [ -n "$line" ]; then
      IFS='|' read -r pid p uid user <<EOF
$line
EOF
      tag="running  pid $pid  user $user"
      _mlabel="$(menu_label "$pid")"
      if [ "$_mlabel" != "not loaded" ]; then
        tag="$tag  [$_mlabel]"
      elif ! pid_is_arm64 "$pid" 2>/dev/null; then
        tag="$tag  [32-bit unsupported]"
      fi
    else
      u="$(find_install_user "$kp" 2>/dev/null || true)"
      if [ -n "$u" ]; then tag="not running  (installed user $u)"; else tag="not running"; fi
    fi
    printf '  %2d  %-20s %-42s %s\n' "$n" "$kl" "$kp" "$tag"
  done
  echo

  echo "  OTHER RUNNING UNITY APPS  (auto-detected)"
  extra=0
  if [ -n "$UP_LIST" ]; then
    while IFS='|' read -r pid pkg uid user; do
      [ -n "${pkg:-}" ] || continue
      if is_known_pkg "$pkg"; then continue; fi
      extra=$((extra + 1))
      idx=$((6 + extra))
      tag="running  pid $pid  user $user"
      _mlabel="$(menu_label "$pid")"
      if [ "$_mlabel" != "not loaded" ]; then tag="$tag  [$_mlabel]";
      elif ! pid_is_arm64 "$pid" 2>/dev/null; then tag="$tag  [32-bit unsupported]"; fi
      printf '  %2d  %-20s %-42s %s\n' "$idx" "$(label_for_pkg "$pkg")" "$pkg" "$tag"
    done <<EOF
$UP_LIST
EOF
  fi
  if [ "$extra" = "0" ]; then
    echo "      (no other Unity apps running)"
  fi
  echo
  echo "  TOOLS"
  echo "   a  Auto-detect foreground / running Unity game and inject"
  echo "   p  Inject by package name"
  echo "   s  Device, game and payload status"
  echo "   l  Show injector / UniversalMenu logs"
  echo "   u  Re-download / refresh payload bundle (internet)"
  echo "   r  Refresh"
  echo "   h  Toggle handheld menu for next injection ($(anchor_label "$ANCHOR_MODE"))"
  echo "   0  Exit"
  echo
  echo "  WARNING: Use private/offline lobbies. Modding online games can ban your account."
  echo
}

interactive_menu() {
  while :; do
    print_menu
    printf '  Select option to inject (or tool): '
    IFS= read -r choice || { echo; return 0; }
    echo
    case "$choice" in
      ''|0|q|exit)
        return 0 ;;
      a|A|auto)
        inject_auto ;;
      p|P|package)
        printf '  Package name: '
        IFS= read -r pkg || pkg=""
        if [ -n "$pkg" ]; then inject_alias_or_pkg "$pkg"; fi ;;
      s|S|status)
        show_status ;;
      l|L|logs)
        show_logs ;;
      u|U|update)
        refresh_payload || true ;;
      r|R|refresh)
        continue ;;
      h|H|handheld)
        toggle_handheld || true ;;
      *[!0-9]*)
        warn "Invalid option: $choice" ;;
      *)
        if [ "$choice" -ge 1 ] && [ "$choice" -le 6 ]; then
          idx="$choice"
          i=0
          for key in fearing gorilla animal dumb kord lethal; do
            i=$((i + 1))
            if [ "$i" = "$idx" ]; then
              inject_pkg "$(known_pkg "$key")"
              break
            fi
          done
        else
          # Extra running Unity app by its menu number (7 + extra index - 1).
          scan_unity_procs
          found_line="$(printf '%s' "$UP_LIST" | awk -F'|' -v want="$choice" -v known="com.TH3GangGames.FearingGorillaVR,com.AnotherAxiom.GorillaTag,woosterGames.animalCompany,com.UniversalProductions.Gameoftheyear,com.pangames.kord,com.Karma.LethalApe" '
            BEGIN { n=6; split(known, k, ","); for (i in k) km[k[i]]=1 }
            NF>0 { if ($2 in km) continue; n++; if (n==want) { print; exit } }')"
          if [ -n "$found_line" ]; then
            IFS='|' read -r pid pkg uid user <<EOF
$found_line
EOF
            inject_proc "$pid" "$pkg" "$uid" "$user"
          else
            warn "Invalid option: $choice"
          fi
        fi ;;
    esac
    echo
    printf '  Press Enter to return to the menu...'
    IFS= read -r _pause || true
  done
}

usage() {
  echo "ME Universal Menu v$VERSION - on-device arm64 injector"
  echo
  echo "Usage:"
  echo "  sh $SELF                 Interactive menu (detect + choose to inject)"
  echo "  sh $SELF auto            Auto-inject foreground / only running Unity game"
  echo "  sh $SELF current         Inject the foreground Unity game"
  echo "  sh $SELF <game|package>  Inject that game (launches it if needed)"
  echo "  sh $SELF status          Show status"
  echo "  sh $SELF logs            Show recent logs"
  echo "  sh $SELF handheld [on|off|left|right]  Set handheld menu for next injection"
  echo "  sh $SELF refresh         Re-download payload bundle (GitHub now)"
  echo "Auto-update: checks GitHub at most every 6h (ME_AUTO_UPDATE=0 disables;"
  echo "             ME_UPDATE_INTERVAL=<seconds> changes the interval)."
  echo
  echo "Aliases: fearing, gorilla, animal, dumb, kord, lethal"
  echo "Any other 64-bit Unity IL2CPP package can be given as a package name."
}

kill_stale_injectors

case "${1:-}" in
  ''|menu|ui)
    ensure_payload || exit 1
    interactive_menu ;;
  help|-h|--help)
    usage ;;
  version|-v|--version)
    echo "ME Universal Menu on-device injector v$VERSION (Frida $FRIDA_VERSION)" ;;
  status|st)
    ensure_payload || exit 1
    show_status ;;
  logs|log)
    show_logs ;;
  refresh|update)
    refresh_payload || exit 1 ;;
  handheld|anchor|hh)
    case "${2:-}" in
      on|left|3) ANCHOR_MODE=3 ;;
      right|4) ANCHOR_MODE=4 ;;
      off|world|0) ANCHOR_MODE=0 ;;
      '') if [ "$ANCHOR_MODE" = "0" ]; then ANCHOR_MODE=3; else ANCHOR_MODE=0; fi ;;
      *) die "usage: sh $SELF handheld [on|off|left|right]" ;;
    esac
    save_anchor_mode || exit 1
    echo "Handheld menu: $(anchor_label "$ANCHOR_MODE")" ;;
  auto|a)
    ensure_payload || exit 1
    inject_auto ;;
  current|fg|foreground)
    ensure_payload || exit 1
    inject_auto ;;
  *)
    ensure_payload || exit 1
    inject_alias_or_pkg "$1" ;;
esac

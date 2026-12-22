#!/usr/bin/env python3
"""One-click injector for the ME universal Menu (Windows / ADB / stealth engine)."""

import base64
import hashlib
import json
import os
import platform
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import zipfile
import zlib

IS_WINDOWS = os.name == "nt"
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

FRIDA_VERSION = "17.32.1"
frida = None
FRIDA_IMPORT_ERROR = ""
FRIDA_RUNTIME_PATH = ""
_FRIDA_LOAD_TRIED = False

# Stealth on-device engine.  The patched frida-inject binary runs on the
# headset only for the two short stages; no Frida server, listening port or ADB
# forward is created.  Its agent uses the libart-jit-* memfd name and generic
# thread names, and it is executed through a hardlink with a harmless process
# name.
ONDEVICE_DIR = os.path.join(ROOT, "ondevice")
ONDEVICE_BUNDLE = os.path.join(ONDEVICE_DIR, "me-device.zip")
FRIDA_INJECT_MD5 = "1fac4a9ba8a53a4e3b99a9e867495366"
FRIDA_INJECT_SIZE = 85804960
FRIDA_INJECT_SHA256 = "ce02812c6f79c59d7538fcda61317e9cc19af4092c4d6aab11c40dbd5a1ab354"
STEALTH_REMOTE_DIR = "/data/local/tmp/me"
STEALTH_REMOTE_BIN = STEALTH_REMOTE_DIR + "/frida-inject"
STEALTH_REMOTE_ALIAS_DIR = STEALTH_REMOTE_DIR + "/.s"
STEALTH_REMOTE_ALIAS = STEALTH_REMOTE_ALIAS_DIR + "/media.codec"
_STEALTH_ENGINE_READY = False

DEFAULT_FRIDA_PORT = 27043   # legacy forward cleaned up by 'stop'
HIDDEN_FRIDA_PORT = 45129    # RASPSU sensorhub; never managed
FRIDA_PORT = None
FRIDA_ADDR = None
FRIDA_STARTED_BY_US = False
FRIDA_OWNED_PIDS = set()
FORWARDS_ADDED = set()
FRIDA_HIDDEN_NAMES = ("sensorhub",)
PKG_RE = re.compile(r"^[A-Za-z0-9_]+(?:\.[A-Za-z0-9_]+)+$")

if IS_WINDOWS:
    ADB_CANDIDATES = [os.path.join(ROOT, "platform-tools", "adb.exe")]
else:
    ADB_CANDIDATES = [
        os.path.join(ROOT, "platform-tools-linux", "adb"),
        os.path.join(ROOT, "platform-tools", "adb"),
    ]
BUNDLED_FRIDA_SERVER = os.path.join(ROOT, "frida-server", "frida-server-17.32.1-android-arm64")
BUNDLED_FRIDA_SERVER_XZ = BUNDLED_FRIDA_SERVER + ".xz"
FRIDA_SERVER_NAMES = ("kworker", "frida-server", "fs")
RUNTIME_MANIFEST = os.path.join(ROOT, "tools", "frida_runtime.json")
# Never kill/manage a hidden server such as RASPSU's "sensorhub" unless we
# started it ourselves.  Names are process labels, not Android package names.
ADB = None


# ---------------------------------------------------------------------------
# Terminal UI helpers (colored logo, boxes, status icons)
# ---------------------------------------------------------------------------
_ANSI = False
_UNICODE = True


def _setup_console():
    global _ANSI, _UNICODE
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(encoding="utf-8", errors="replace")
        except Exception:
            pass
    enc = getattr(sys.stdout, "encoding", None) or "utf-8"
    try:
        "\u2588\u2554\u2550\u2557\u2713\u2500".encode(enc)
        _UNICODE = True
    except Exception:
        _UNICODE = False
    if os.environ.get("NO_COLOR") or os.environ.get("ME_PLAIN", "").strip().lower() in ("1", "true", "yes"):
        _ANSI = False
        return
    try:
        tty = bool(sys.stdout.isatty())
    except Exception:
        tty = False
    if not tty and os.environ.get("FORCE_COLOR", "").strip().lower() not in ("1", "true", "yes"):
        _ANSI = False
        return
    if IS_WINDOWS:
        try:
            import ctypes
            k32 = ctypes.windll.kernel32
            for hid in (-11, -12):
                h = k32.GetStdHandle(hid)
                mode = ctypes.c_uint32()
                if k32.GetConsoleMode(h, ctypes.byref(mode)):
                    k32.SetConsoleMode(h, mode.value | 0x0004)
        except Exception:
            pass
    _ANSI = True


_UI_COLORS = {
    "bold": "1", "dim": "2", "red": "1;91", "green": "1;92", "yellow": "1;93",
    "blue": "1;94", "magenta": "1;95", "cyan": "1;96", "white": "1;97",
    "gray": "38;5;244", "darkgray": "38;5;240", "accent": "1;38;5;45",
    "violet": "1;38;5;141", "orange": "1;38;5;208", "teal": "1;38;5;44",
}


def _paint(text, code):
    if not _ANSI:
        return text
    return "\033[%sm%s\033[0m" % (code, text)


def clr(text, name):
    return _paint(text, _UI_COLORS.get(name, "0"))


def _strip_ansi(s):
    return re.sub(r"\x1b\[[0-9;]*m", "", s)


def _sym(uni, ascii_):
    return uni if _UNICODE else ascii_


def _ok(msg):
    print("  " + clr(_sym("\u2713 ", "+ "), "green") + msg)


def _info(msg):
    print("  " + clr(_sym("\u2022 ", "* "), "cyan") + msg)


def _warn(msg):
    print("  " + clr(_sym("! ", "! "), "yellow") + msg)


def _err(msg):
    print("  " + clr(_sym("\u2717 ", "x "), "red") + msg)


_LOGO_UNICODE = [
    "  \u2588\u2588\u2588\u2557   \u2588\u2588\u2588\u2557\u2588\u2588\u2588\u2588\u2588\u2588\u2588\u2557",
    "  \u2588\u2588\u2588\u2588\u2557 \u2588\u2588\u2588\u2588\u2551\u2588\u2588\u2554\u2550\u2550\u2550\u2550\u255d",
    "  \u2588\u2588\u2554\u2588\u2588\u2588\u2588\u2554\u2588\u2588\u2551\u2588\u2588\u2588\u2588\u2588\u2557  ",
    "  \u2588\u2588\u2551\u255a\u2588\u2588\u2554\u255d\u2588\u2588\u2551\u2588\u2588\u2554\u2550\u2550\u255d  ",
    "  \u2588\u2588\u2551 \u255a\u2550\u255d \u2588\u2588\u2551\u2588\u2588\u2588\u2588\u2588\u2588\u2588\u2557",
    "  \u255a\u2550\u255d     \u255a\u2550\u255d\u255a\u2550\u2550\u2550\u2550\u2550\u2550\u255d",
]
_LOGO_ASCII = [
    "  ##   ## ######",
    "  ### ### ##     ",
    "  ####### #####  ",
    "  ## # ## ##     ",
    "  ##   ## ###### ",
]


def print_logo(subtitle=""):
    lines = _LOGO_UNICODE if _UNICODE else _LOGO_ASCII
    palette = ["51", "45", "39", "33", "99", "141", "213"]
    for i, line in enumerate(lines):
        print(_paint(line, "1;38;5;%s" % palette[i % len(palette)]))
    tag = "ME UNIVERSAL MENU  v4.9.5  \u00b7  Stealth Frida %s" % FRIDA_VERSION
    if subtitle:
        tag += "  \u00b7  " + subtitle
    if not _UNICODE:
        tag = tag.replace("\u00b7", "|")
    inner_w = max(44, len(_strip_ansi(tag)) + 4)
    if _UNICODE:
        tl, tr, bl, br, hz, vt = "\u256d", "\u256e", "\u2570", "\u256f", "\u2500", "\u2502"
    else:
        tl, tr, bl, br, hz, vt = "+", "+", "+", "+", "-", "|"
    print(_paint("  " + tl + hz * inner_w + tr, "38;5;39"))
    pad = " " * max(0, inner_w - 2 - len(_strip_ansi(tag)))
    print(_paint("  " + vt, "38;5;39") + " " + _paint(tag, "1;97") + pad + " " + _paint(vt, "38;5;39"))
    print(_paint("  " + bl + hz * inner_w + br, "38;5;39"))


def _rule(title=""):
    hz = "\u2500" if _UNICODE else "-"
    if title:
        bar = " " + hz * max(4, 66 - len(title) - 5)
        print()
        print("  " + clr(_sym("\u2500\u2500 ", "-- ") + title, "cyan") + clr(bar, "38;5;240"))
    else:
        print("  " + clr(hz * 66, "38;5;240"))


def _box(title, rows, width=68):
    hz = "\u2500" if _UNICODE else "-"
    vt = "\u2502" if _UNICODE else "|"
    tl, tr, bl, br = ("\u256d", "\u256e", "\u2570", "\u256f") if _UNICODE else ("+", "+", "+", "+")
    inner = max(width - 2, max([len(_strip_ansi(r)) for r in rows] + [0]) + 2)
    tail = max(1, inner - len(title) - 3)
    print("  " + clr(tl + hz, "38;5;39") + " " + clr(title, "1;96") + " " +
          clr(hz * tail + tr, "38;5;39"))
    for r in rows:
        vis = len(_strip_ansi(r))
        print("  " + clr(vt, "38;5;39") + " " + r + " " * max(0, inner - 2 - vis) + " " +
              clr(vt, "38;5;39"))
    print("  " + clr(bl + hz * inner + br, "38;5;39"))


def _clear_screen():
    if not _ANSI:
        return
    if os.environ.get("ME_NO_CLEAR", "").strip().lower() in ("1", "true", "yes"):
        return
    try:
        if not sys.stdout.isatty():
            return
    except Exception:
        return
    sys.stdout.write("\033[2J\033[H")
    sys.stdout.flush()


# ---------------------------------------------------------------------------
# Bundled Frida runtime / server extraction
# ---------------------------------------------------------------------------
# The compiled Frida core is ~320 MB uncompressed, so it is shipped as .xz
# archives and unpacked once into the user's cache directory.  The portable
# folder stays small and is never modified at runtime.  Older layouts with a
# raw tools/vendor/frida/_frida.pyd (or .so) and raw frida-server binary are
# still supported.

def cache_root():
    env = os.environ.get("ME_CACHE_DIR", "").strip()
    if env:
        return env
    if IS_WINDOWS:
        base = os.environ.get("LOCALAPPDATA") or os.environ.get("APPDATA") or os.path.expanduser("~")
        return os.path.join(base, "MEUniversal")
    base = os.environ.get("XDG_CACHE_HOME") or os.path.join(os.path.expanduser("~"), ".cache")
    return os.path.join(base, "me-universal")


def _ensure_dir(path):
    try:
        os.makedirs(path, exist_ok=True)
        return path
    except OSError:
        alt = os.path.join(tempfile.gettempdir(), "MEUniversal-cache", os.path.basename(path))
        os.makedirs(alt, exist_ok=True)
        return alt


def load_runtime_manifest():
    try:
        with open(RUNTIME_MANIFEST, "r", encoding="utf-8") as f:
            data = json.load(f)
        return data if isinstance(data, dict) else {}
    except Exception:
        return {}


def _sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def _cache_is_ready(marker_path, target_path, expected_size=None, expected_sha=None):
    try:
        if not os.path.isfile(target_path):
            return False
        actual_size = os.path.getsize(target_path)
        if expected_size is not None and actual_size != expected_size:
            return False
        with open(marker_path, "r", encoding="utf-8") as f:
            marker = json.load(f)
        if not marker.get("ready"):
            return False
        if expected_sha and marker.get("sha256") != expected_sha:
            return False
        if marker.get("size") != actual_size:
            return False
        return True
    except Exception:
        return False


def _write_marker(marker_path, sha256, size):
    tmp = "%s.tmp.%d" % (marker_path, os.getpid())
    with open(tmp, "w", encoding="utf-8", newline="\n") as f:
        json.dump({"ready": True, "version": FRIDA_VERSION, "sha256": sha256, "size": size}, f)
    os.replace(tmp, marker_path)


def _extract_xz(archive, dst, expected_size=None, expected_sha256=None, archive_sha256=None, label="Frida asset"):
    try:
        import lzma
    except Exception as e:
        raise RuntimeError(
            "Python lzma support is missing (%s). Use a standard Python 3.7+ build or install frida with pip."
            % e
        )
    if archive_sha256:
        actual_arc_sha = _sha256_file(archive)
        if actual_arc_sha.lower() != archive_sha256.lower():
            raise RuntimeError(
                "%s archive checksum mismatch (expected %s, got %s). Re-extract the full ME universal.zip."
                % (label, archive_sha256, actual_arc_sha)
            )
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    tmp = "%s.tmp.%d" % (dst, os.getpid())
    h = hashlib.sha256()
    total = 0
    try:
        with lzma.open(archive, "rb") as src, open(tmp, "wb") as out:
            while True:
                chunk = src.read(1024 * 1024)
                if not chunk:
                    break
                out.write(chunk)
                h.update(chunk)
                total += len(chunk)
    except Exception:
        try:
            os.remove(tmp)
        except OSError:
            pass
        raise
    if expected_size is not None and total != expected_size:
        try:
            os.remove(tmp)
        except OSError:
            pass
        raise RuntimeError("%s size mismatch after unpacking (expected %d, got %d)." % (label, expected_size, total))
    if expected_sha256 and h.hexdigest().lower() != expected_sha256.lower():
        try:
            os.remove(tmp)
        except OSError:
            pass
        raise RuntimeError("%s checksum mismatch after unpacking. Re-extract the full ME universal.zip." % label)
    os.replace(tmp, dst)


def _copy_runtime_sources(vendor_dir, cache_dir, package_dir):
    src_pkg = os.path.join(vendor_dir, package_dir)
    dst_pkg = os.path.join(cache_dir, package_dir)
    os.makedirs(dst_pkg, exist_ok=True)
    for name in ("__init__.py", "aio.py", "py.typed", "_frida.pyi"):
        src = os.path.join(src_pkg, name)
        if os.path.isfile(src):
            shutil.copyfile(src, os.path.join(dst_pkg, name))
    te = os.path.join(vendor_dir, "typing_extensions.py")
    if os.path.isfile(te):
        shutil.copyfile(te, os.path.join(cache_dir, "typing_extensions.py"))


def _platform_runtime_key():
    if IS_WINDOWS:
        return "win_amd64" if sys.maxsize > 2**32 else ""
    machine = platform.machine().lower()
    if machine in ("x86_64", "amd64"):
        return "linux_x86_64"
    return ""


def prepare_vendor_runtime(verbose=False):
    """Return the directory to add to sys.path for importing frida.

    Raw tools/vendor layouts are used directly.  Compressed .xz layouts are
    unpacked once into cache_root()/frida-<version>-<platform>/.
    """
    key = _platform_runtime_key()
    if not key:
        # Windows 32-bit cannot load the bundled 64-bit core; non-x86_64
        # Linux hosts fall back to a system-installed frida module.
        return ""
    manifest = load_runtime_manifest()
    entry = (manifest.get("runtimes") or {}).get(key) or {}
    vendor_rel = entry.get("vendor") or ("tools/vendor" if IS_WINDOWS else "tools/vendor-linux")
    package_dir = entry.get("package_dir") or "frida"
    core_name = entry.get("core") or ("_frida.pyd" if IS_WINDOWS else "_frida.abi3.so")
    vendor_dir = os.path.join(ROOT, vendor_rel.replace("/", os.sep))
    raw_core = os.path.join(vendor_dir, package_dir, core_name)
    if os.path.isfile(raw_core):
        return vendor_dir if os.path.isdir(vendor_dir) else ""
    archive_rel = entry.get("archive") or (vendor_rel + "/" + package_dir + "/" + core_name + ".xz")
    archive = os.path.join(ROOT, archive_rel.replace("/", os.sep))
    if not os.path.isfile(archive):
        return vendor_dir if os.path.isdir(vendor_dir) else ""
    expected_size = entry.get("size")
    expected_sha = entry.get("sha256")
    archive_sha = entry.get("archive_sha256")
    base = _ensure_dir(os.path.join(cache_root(), "frida-%s-%s" % (FRIDA_VERSION, key)))
    pkg_dir = os.path.join(base, package_dir)
    core_dst = os.path.join(pkg_dir, core_name)
    marker = os.path.join(base, ".ready.json")
    if _cache_is_ready(marker, core_dst, expected_size, expected_sha):
        return base
    if verbose:
        print("Preparing bundled Frida %s runtime for %s (first run only)..." % (FRIDA_VERSION, key))
    else:
        print("Preparing bundled Frida runtime (first run only; cached afterwards)...")
    _copy_runtime_sources(vendor_dir, base, package_dir)
    _extract_xz(archive, core_dst, expected_size, expected_sha, archive_sha, "Frida %s runtime" % key)
    _write_marker(marker, expected_sha or _sha256_file(core_dst), os.path.getsize(core_dst))
    return base


def ensure_frida_module(verbose=False):
    global frida, FRIDA_IMPORT_ERROR, FRIDA_RUNTIME_PATH, _FRIDA_LOAD_TRIED
    if frida is not None:
        return frida
    if _FRIDA_LOAD_TRIED:
        return None
    _FRIDA_LOAD_TRIED = True
    runtime = ""
    setup_error = ""
    try:
        runtime = prepare_vendor_runtime(verbose=verbose)
    except Exception as e:
        setup_error = str(e)
    FRIDA_RUNTIME_PATH = runtime
    if runtime and runtime not in sys.path:
        sys.path.insert(0, runtime)
    try:
        import frida as _frida_mod
    except Exception as e:
        err = setup_error or str(e)
        if setup_error and str(e) not in setup_error:
            err = "%s (%s)" % (setup_error, e)
        if IS_WINDOWS and sys.maxsize <= 2**32:
            err = "The bundled Frida runtime is 64-bit; install 64-bit Python 3.7+. (%s)" % err
        FRIDA_IMPORT_ERROR = err
        frida = None
        return None
    frida = _frida_mod
    FRIDA_IMPORT_ERROR = ""
    return frida


def materialize_bundled_frida_server():
    if os.path.isfile(BUNDLED_FRIDA_SERVER):
        return BUNDLED_FRIDA_SERVER
    if not os.path.isfile(BUNDLED_FRIDA_SERVER_XZ):
        raise RuntimeError(
            "Bundled Frida server is missing (%s or %s)." % (BUNDLED_FRIDA_SERVER, BUNDLED_FRIDA_SERVER_XZ)
        )
    manifest = load_runtime_manifest()
    entry = manifest.get("frida_server") or {}
    expected_size = entry.get("size")
    expected_sha = entry.get("sha256")
    archive_sha = entry.get("archive_sha256")
    base = _ensure_dir(os.path.join(cache_root(), "frida-server-%s-android-arm64" % FRIDA_VERSION))
    out = os.path.join(base, "frida-server")
    marker = os.path.join(base, ".ready.json")
    if _cache_is_ready(marker, out, expected_size, expected_sha):
        return out
    print("Preparing bundled Frida server (first run only; cached afterwards)...")
    _extract_xz(BUNDLED_FRIDA_SERVER_XZ, out, expected_size, expected_sha, archive_sha, "Frida server")
    _write_marker(marker, expected_sha or _sha256_file(out), os.path.getsize(out))
    return out


def materialize_bundled_frida_inject():
    """Extract the patched stealth frida-inject engine from ondevice/me-device.zip."""
    if not os.path.isfile(ONDEVICE_BUNDLE):
        raise RuntimeError(
            "Bundled stealth inject engine is missing (%s).\n"
            "Re-extract the full ME universal folder/zip." % ONDEVICE_BUNDLE
        )
    base = _ensure_dir(os.path.join(cache_root(), "frida-inject-%s-android-arm64" % FRIDA_VERSION))
    out = os.path.join(base, "frida-inject")
    marker = os.path.join(base, ".ready.json")
    if _cache_is_ready(marker, out, FRIDA_INJECT_SIZE, FRIDA_INJECT_SHA256):
        return out
    print("Preparing bundled stealth inject engine (first run only; cached afterwards)...")
    try:
        with zipfile.ZipFile(ONDEVICE_BUNDLE) as z:
            data = z.read("frida-inject")
    except Exception as e:
        raise RuntimeError("Could not read stealth inject engine from %s: %s" % (ONDEVICE_BUNDLE, e))
    actual_md5 = hashlib.md5(data).hexdigest()
    actual_sha = hashlib.sha256(data).hexdigest()
    if (len(data) != FRIDA_INJECT_SIZE or actual_md5 != FRIDA_INJECT_MD5
            or actual_sha != FRIDA_INJECT_SHA256):
        raise RuntimeError(
            "Bundled stealth inject engine failed its checksum "
            "(size=%d md5=%s sha256=%s).\nRe-extract the ME universal folder/zip."
            % (len(data), actual_md5, actual_sha)
        )
    tmp = out + ".tmp.%d" % os.getpid()
    try:
        with open(tmp, "wb") as f:
            f.write(data)
        os.replace(tmp, out)
    finally:
        try:
            if os.path.exists(tmp):
                os.remove(tmp)
        except OSError:
            pass
    _write_marker(marker, FRIDA_INJECT_SHA256, FRIDA_INJECT_SIZE)
    return out

# Known headset build with a zymbiote-corrupted zygote64.  At process spawn the
# injector restores the libmedia.so page and the libandroid_runtime.so GOT slot
# only when the device's on-disk libraries match these exact hashes.
ZYMB_MEDIA_MD5 = "7e827b808f0a8e5cbdb6db7c34a1ddb7"
ZYMB_RUNTIME_MD5 = "4d345c3c22fa170aeb87b73f88bd3cc5"
ZYMB_RUNTIME_GOT_OFF = 0x25a1d8
ZYMB_MEDIA_OFF = 0x8c000
ZYMB_MEDIA_PATCH_ZLIB_B64 = (
    "eNpN0yEwgwEcQPHdgiA4BEHAfRjmThAEQdiZIAgLCwsLXxAWFgRBEBYEwY0gCMKCIAiCIAgLguCcsCAIC4IgCO4mOP+Xvhd/"
    "6aXXzuVexiqbg9FWcjqTn+61cTXckWvhrlwP9+U0nJ/NvBtO5Ea4JDfDqbxHX96nLx/Qlw/pyy36c5mP6MvH9OUT+vIZffmcvnxBX76k"
    "L3foz2e+oi9f05dv6Mu39OU7+vI9ffmBvtylX8j8SF9+oi8/05df6cs9+vIbffmdvtynv5D5g778SV/+oi9/05d/6Mu/9OU/+nK+"
    "HP3FzEPhRB4Ol+SRcCqPh1vyRLgjT4a78lS4Lyf0lzIX6MtF+vIKfXmVvrxGX16nL2/Ql0v0i5m36Mvb9OUd+nKFvlylL9foy3X6"
    "ckp/Wf/Tlxv05WZ58A8rfIh7"
)


def _zymb_patch_bytes():
    try:
        raw = zlib.decompress(base64.b64decode(ZYMB_MEDIA_PATCH_ZLIB_B64))
    except Exception:
        return b""
    return raw if len(raw) == 0x478 else b""


ZYMB_MEDIA_PATCH = _zymb_patch_bytes()
ZYMB_MEDIA_PATCH_HEX = ZYMB_MEDIA_PATCH.hex()

LIB_CANDIDATES = [
    os.path.join(ROOT, "libIIUniversalMenu.so"),
    os.path.join(ROOT, "app", "build", "intermediates", "stripped_native_libs", "debug",
                 "stripDebugDebugSymbols", "out", "lib", "arm64-v8a", "libIIUniversalMenu.so"),
    os.path.join(ROOT, "app", "build", "intermediates", "merged_native_libs", "debug",
                 "mergeDebugNativeLibs", "out", "lib", "arm64-v8a", "libIIUniversalMenu.so"),
]

GAMES = {
    "fg": {
        "label": "Fearing Gorilla",
        "pkg": "com.TH3GangGames.FearingGorillaVR",
        "wait": 18,
        "aliases": ["fearing", "fearinggorilla", "fearing gorilla", "1"],
    },
    "gt": {
        "label": "Gorilla Tag",
        "pkg": "com.AnotherAxiom.GorillaTag",
        "wait": 22,
        "aliases": ["gorilla", "gorillatag", "gorilla tag", "2"],
    },
    "ac": {
        "label": "Animal Company",
        "pkg": "woosterGames.animalCompany",
        "wait": 20,
        "aliases": ["animal", "animalcompany", "animal company", "3"],
    },
    "tdib": {
        "label": "The Day It Began",
        "pkg": "com.jittles.thedayitbegan",
        "wait": 22,
        "aliases": ["tdib", "dayitbegan", "the day it began", "4"],
    },
    "dumb": {
        "label": "Dumb Fun Sandbox",
        "pkg": "com.UniversalProductions.Gameoftheyear",
        "wait": 20,
        "aliases": ["dumb", "dumbfun", "dumb fun sandbox", "5"],
    },
}
ORDER = ["fg", "gt", "ac", "tdib", "dumb"]
SERIAL = None
_handheld_env = os.environ.get("ME_HANDHELD", "").strip().lower()
# v4.8: handheld left-hand touch menu is the default; explicit 0/false/off opts out.
HANDHELD_MENU = _handheld_env not in ("0", "false", "no", "off")

# Loading the menu with Module.load() crashes Unity IL2CPP targets because the
# loader runs on the injected agent's JS thread (/memfd:libart-jit-64.so).  The
# workaround is a direct dlopen() with RTLD_NOW, followed by a separate attach
# that calls JNI_OnLoad() from a fresh script/session.
# The embedded 17.32.1 agent reads ro.build.version.sdk through the legacy
# __system_property_get(), which on Android 14+ returns the placeholder string
# "Must use __system_property_read_callback() to read". Parsed as an int that
# caches API level 0 and breaks module/memory enumeration (crashes in the agent
# JS thread / bogus pointers). Patch the cached value in the agent before any
# agent module or memory API call runs.
AGENT_API_PATCH_JS = r"""
var AGENT_API_LEVEL = __AGENT_API_LEVEL__;
function patchAgentApiLevel() {
  try {
    if (!(AGENT_API_LEVEL > 0 && AGENT_API_LEVEL < 100)) {
      return {ok:false, err:'invalid API level ' + AGENT_API_LEVEL};
    }
    var maps = File.readAllText('/proc/self/maps');
    var lines = maps.split('\n');
    var base = null;
    for (var i = 0; i < lines.length; i++) {
      var line = lines[i];
      if (line.indexOf('libart-jit-') < 0) continue;
      var parts = line.trim().split(/\s+/);
      if (parts.length < 5) continue;
      if (parseInt(parts[2], 16) !== 0) continue;
      var dash = parts[0].indexOf('-');
      if (dash <= 0) continue;
      base = ptr('0x' + parts[0].substring(0, dash));
      break;
    }
    if (base === null) {
      return {ok:false, err:'agent mapping not found in /proc/self/maps'};
    }
    if (base.readU32() !== 0x464c457f) {
      return {ok:false, err:'agent ELF magic mismatch at ' + base};
    }
    function readCString(addr, max) {
      var out = '';
      for (var n = 0; n < max; n++) {
        var c = addr.add(n).readU8();
        if (c === 0) break;
        out += String.fromCharCode(c);
      }
      return out;
    }
    var prop = readCString(base.add(0x2d7b17), 32);
    if (prop !== 'ro.build.version.sdk') {
      return {ok:false, err:"agent version mismatch (sdk string '" + prop + "')"};
    }
    var want = [0xff, 0x03, 0x02, 0xd1, 0xfd, 0x7b, 0x06, 0xa9,
                0xf3, 0x3b, 0x00, 0xf9, 0xfd, 0x83, 0x01, 0x91];
    var got = new Uint8Array(base.add(0xee72ec).readByteArray(want.length));
    for (var j = 0; j < want.length; j++) {
      if (got[j] !== want[j]) {
        return {ok:false, err:'agent version mismatch (getter bytes changed)'};
      }
    }
    var slot = base.add(0x2618054);
    var before = slot.readS32();
    if (before === AGENT_API_LEVEL) {
      return {ok:true, base:'' + base, before:before, after:before, patched:false};
    }
    try {
      slot.writeS32(AGENT_API_LEVEL);
    } catch (eWrite) {
      var page = slot.and(ptr(0xfff).not());
      Memory.protect(page, 0x1000, 'rw-');
      slot.writeS32(AGENT_API_LEVEL);
    }
    var after = slot.readS32();
    if (after !== AGENT_API_LEVEL) {
      return {ok:false, err:'agent API cache verify failed (' + after + ')'};
    }
    return {ok:true, base:'' + base, before:before, after:after, patched:true};
  } catch (e) {
    return {ok:false, err:'' + e + ' ' + (e.stack || '')};
  }
}
"""

# Standalone scripts loaded by frida-inject -s.  They execute immediately on
# load and print marker lines to stdout; the host wrapper polls the log, reads
# the marker, then terminates frida-inject to detach.  Module.load() is never
# used because it crashes Unity IL2CPP targets.
DLOPEN_JS = AGENT_API_PATCH_JS + r"""
(function () {
  var LIB_PATH = __LIB_PATH__;
  function findGlobalExport(name) {
    if (Module.findGlobalExportByName) return Module.findGlobalExportByName(name);
    if (Module.findExportByName) return Module.findExportByName(null, name);
    return null;
  }
  function readDlCString(p) {
    try {
      if (p === null || p.isNull()) return '';
      var s = p.readUtf8String();
      if (s === null) return '';
      if (s.length > 400) s = s.substring(0, 400);
      return s;
    } catch (e) {
      return '';
    }
  }
  function getDlError() {
    try {
      var addr = findGlobalExport('dlerror');
      if (!addr) return '';
      var fn = new NativeFunction(addr, 'pointer', []);
      return readDlCString(fn());
    } catch (e) {
      return 'dlerror failed: ' + e;
    }
  }
  function targetIs32Bit() {
    try {
      var f = new File('/proc/self/exe', 'rb');
      var b = new Uint8Array(f.readBytes(5));
      f.close();
      if (b.length >= 5 && b[0] === 0x7f && b[1] === 0x45 && b[2] === 0x4c && b[3] === 0x46) {
        return b[4] === 1;
      }
    } catch (e) {
    }
    return false;
  }
  function checkLibraryFile() {
    try {
      var f = new File(LIB_PATH, 'rb');
      var hdr = new Uint8Array(f.readBytes(20));
      f.close();
      if (hdr.length < 20) return 'library file is too small (' + hdr.length + ' bytes): ' + LIB_PATH;
      if (!(hdr[0] === 0x7f && hdr[1] === 0x45 && hdr[2] === 0x4c && hdr[3] === 0x46)) {
        return 'library file is not an ELF binary: ' + LIB_PATH;
      }
      if (hdr[4] !== 2) return 'library file is not a 64-bit ELF (class ' + hdr[4] + '): ' + LIB_PATH;
      var machine = hdr[18] | (hdr[19] << 8);
      if (machine !== 0xb7) return 'library file is not AArch64 (e_machine=' + machine + '): ' + LIB_PATH;
      return '';
    } catch (e) {
      return 'cannot read library file ' + LIB_PATH + ': ' + e;
    }
  }
  try {
    var prep = patchAgentApiLevel();
    if (!prep.ok) {
      console.log('ME_DLOPEN_ERR agent API-level patch failed: ' + prep.err);
      return;
    }
    if (prep.patched) {
      console.log('ME_AGENT_API patched base=' + prep.base + ' ' + prep.before + '->' + prep.after);
    }
    var already = Process.findModuleByName('libIIUniversalMenu.so');
    if (already) {
      console.log('ME_DLOPEN_OK already base=' + already.base + ' size=' + already.size);
      return;
    }
    if (targetIs32Bit()) {
      console.log('ME_DLOPEN_ERR target process is 32-bit; ME Universal Menu requires a 64-bit arm64-v8a Unity IL2CPP game');
      return;
    }
    var fileErr = checkLibraryFile();
    if (fileErr) {
      console.log('ME_DLOPEN_ERR ' + fileErr);
      return;
    }
    var dlopenAddr = findGlobalExport('dlopen');
    if (!dlopenAddr) {
      console.log('ME_DLOPEN_ERR dlopen export not found');
      return;
    }
    var fDlopen = new NativeFunction(dlopenAddr, 'pointer', ['pointer', 'int']);
    var p = Memory.allocUtf8String(LIB_PATH);
    var errors = [];
    function attempt(label, fn) {
      getDlError();
      var h = fn();
      var m = Process.findModuleByName('libIIUniversalMenu.so');
      if (m) {
        console.log('ME_DLOPEN_OK base=' + m.base + ' size=' + m.size + ' via=' + label +
                    (h.isNull() ? ' (null-handle-mapped)' : ''));
        return true;
      }
      if (!h.isNull()) {
        errors.push(label + ': module not found in maps after dlopen');
        return false;
      }
      var err = getDlError();
      if (!err) err = 'dlopen returned NULL';
      errors.push(label + ': ' + err);
      return false;
    }
    if (attempt('dlopen-now', function () { return fDlopen(p, 2); })) return;
    if (attempt('dlopen-lazy', function () { return fDlopen(p, 1); })) return;
    var extAddr = findGlobalExport('android_dlopen_ext');
    var openAddr = findGlobalExport('open');
    var closeAddr = findGlobalExport('close');
    if (extAddr && openAddr) {
      var fd = -1;
      try {
        var fOpen = new NativeFunction(openAddr, 'int', ['pointer', 'int', 'int']);
        var fClose = closeAddr ? new NativeFunction(closeAddr, 'int', ['int']) : null;
        fd = fOpen(p, 0, 0);
        if (fd >= 0) {
          var fExt = new NativeFunction(extAddr, 'pointer', ['pointer', 'int', 'pointer']);
          var info = Memory.alloc(64);
          for (var i = 0; i < 64; i++) info.add(i).writeU8(0);
          info.writeU64(0x10);
          info.add(28).writeS32(fd);
          info.add(32).writeS64(0);
          if (attempt('android_dlopen_ext-fd', function () { return fExt(p, 2, info); })) return;
        } else {
          var fdErr = getDlError();
          errors.push('open-fd: open returned ' + fd + (fdErr ? ' (' + fdErr + ')' : ''));
        }
        if (fClose && fd >= 0) fClose(fd);
      } catch (eFd) {
        errors.push('android_dlopen_ext-fd exception: ' + eFd);
      }
    } else {
      errors.push('android_dlopen_ext unavailable');
    }
    console.log('ME_DLOPEN_ERR dlopen returned NULL: ' + errors.join(' | ') + ' [path=' + LIB_PATH + ']');
  } catch (e) {
    console.log('ME_DLOPEN_ERR ' + e + ' ' + (e.stack || ''));
  }
})();
"""

ONLOAD_JS = AGENT_API_PATCH_JS + r"""
(function () {
  var ANCHOR_MODE = __ANCHOR_MODE__;
  function findGlobalExport(name) {
    if (Module.findGlobalExportByName) return Module.findGlobalExportByName(name);
    if (Module.findExportByName) return Module.findExportByName(null, name);
    return null;
  }
  try {
    var prep = patchAgentApiLevel();
    if (!prep.ok) {
      console.log('ME_ONLOAD_ERR agent API-level patch failed: ' + prep.err);
      return;
    }
    if (prep.patched) {
      console.log('ME_AGENT_API patched base=' + prep.base + ' ' + prep.before + '->' + prep.after);
    }
    var m = Process.findModuleByName('libIIUniversalMenu.so');
    if (!m) {
      console.log('ME_ONLOAD_ERR libIIUniversalMenu.so is not mapped');
      return;
    }
    var onload = m.findExportByName('JNI_OnLoad');
    if (!onload) {
      console.log('ME_ONLOAD_ERR JNI_OnLoad export not found');
      return;
    }
    var getVMs = findGlobalExport('JNI_GetCreatedJavaVMs');
    if (!getVMs) {
      console.log('ME_ONLOAD_ERR JNI_GetCreatedJavaVMs not found');
      return;
    }
    var buf = Memory.alloc(16); buf.writePointer(ptr(0));
    var n = Memory.alloc(4); n.writeInt(0);
    var fGet = new NativeFunction(getVMs, 'int', ['pointer', 'int', 'pointer']);
    var r = fGet(buf, 1, n);
    var vm = buf.readPointer();
    if (r !== 0 || vm.isNull()) {
      console.log('ME_ONLOAD_ERR no JavaVM (r=' + r + ')');
      return;
    }
    var fOnLoad = new NativeFunction(onload, 'int', ['pointer', 'pointer']);
    var ret = fOnLoad(vm, ptr(0));
    if (ret <= 0) {
      console.log('ME_ONLOAD_ERR JNI_OnLoad returned ' + ret);
      return;
    }
    var init = -1;
    try {
      var initAddr = m.findExportByName('IIUniversalIsInitialized');
      if (initAddr) {
        var fInit = new NativeFunction(initAddr, 'int', []);
        init = fInit();
      }
    } catch (eInit) {
      init = -1;
    }
    var anchor = 0;
    var anchorState = 'off';
    if (ANCHOR_MODE > 0) {
      try {
        var setAnchorAddr = m.findExportByName('IIUniversalSetAnchorMode');
        if (setAnchorAddr) {
          var fSetAnchor = new NativeFunction(setAnchorAddr, 'int', ['int']);
          anchor = fSetAnchor(ANCHOR_MODE);
          anchorState = (anchor === ANCHOR_MODE) ? 'ok' : 'failed';
        } else {
          anchorState = 'export-missing';
        }
      } catch (eAnchor) {
        anchorState = 'error:' + eAnchor;
      }
    }
    console.log('ME_ANCHOR req=' + ANCHOR_MODE + ' ret=' + anchor + ' state=' + anchorState);
    console.log('ME_INIT ' + init);
    console.log('ME_ONLOAD_OK ret=' + ret + ' vm=' + vm + ' base=' + m.base + ' init=' + init);
  } catch (e) {
    console.log('ME_ONLOAD_ERR ' + e + ' ' + (e.stack || ''));
  }
})();
"""

ZYMB_REPAIR_JS = r"""
var PATCH_HEX = '__PATCH_HEX__';
var MEDIA_OFF = __MEDIA_OFF__;
var GOT_OFF = __GOT_OFF__;
function unhex(h) {
  var a = [];
  for (var i = 0; i < h.length; i += 2) a.push(parseInt(h.substr(i, 2), 16));
  return a;
}
rpc.exports = {
  repair: function() {
    try {
      var media = Process.findModuleByName('libmedia.so');
      var rt = Process.findModuleByName('libandroid_runtime.so');
      if (!media || !rt) return JSON.stringify({ok:false, retry:true, err:'libraries not mapped yet'});
      var selAddr = Module.findGlobalExportByName('selinux_android_setcontext');
      if (!selAddr) return JSON.stringify({ok:false, err:'selinux_android_setcontext export not found'});
      var mediaPage = media.base.add(MEDIA_OFF);
      var slot = rt.base.add(GOT_OFF);
      var bytes = unhex(PATCH_HEX);
      var cur = Array.from(new Uint8Array(mediaPage.readByteArray(bytes.length)));
      var samePage = true;
      for (var i = 0; i < bytes.length; i++) {
        if (cur[i] !== bytes[i]) { samePage = false; break; }
      }
      var gotBefore = slot.readPointer();
      var gotOk = gotBefore.equals(selAddr);
      if (!samePage) {
        Memory.patchCode(mediaPage, bytes.length, function (code) { code.writeByteArray(bytes); });
      }
      if (!gotOk) {
        var rng = Process.findRangeByAddress(slot);
        var prot = rng ? rng.protection : 'r--';
        var pg = slot.and(ptr(0xfff).not());
        Memory.protect(pg, 0x1000, 'rw-');
        slot.writePointer(selAddr);
        Memory.protect(pg, 0x1000, prot);
      }
      return JSON.stringify({ok:true, needed:(!samePage || !gotOk), patchedPage:!samePage,
                             patchedGot:!gotOk, gotOk:slot.readPointer().equals(selAddr),
                             mediaBase:'' + media.base, rtBase:'' + rt.base});
    } catch (e) {
      return JSON.stringify({ok:false, err:'' + e + ' ' + (e.stack || '')});
    }
  }
};
"""


def find_adb():
    for path in ADB_CANDIDATES:
        if os.path.isfile(path):
            if not IS_WINDOWS:
                try:
                    os.chmod(path, 0o755)
                except OSError:
                    pass
            return path
    found = shutil.which("adb")
    if found:
        return found
    raise RuntimeError(
        "adb was not found. The bundled copy is missing (%s).\n"
        "Restore the platform-tools folder(s) or install Android platform-tools."
        % " or ".join(ADB_CANDIDATES)
    )


def adb_path():
    global ADB
    if ADB is None:
        ADB = find_adb()
    return ADB


def adb(args, timeout=60):
    cmd = [adb_path()]
    if SERIAL:
        cmd += ["-s", SERIAL]
    cmd += list(args)
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, errors="ignore", timeout=timeout)
    except FileNotFoundError:
        raise RuntimeError("adb was not found (%s)." % " or ".join(ADB_CANDIDATES))
    except subprocess.TimeoutExpired:
        return 124, "adb command timed out"
    out = (r.stdout or "") + (r.stderr or "")
    return r.returncode, out


def sh(cmd, timeout=30):
    return adb(["shell", cmd], timeout=timeout)


def sh_root(cmd, timeout=30):
    """Run a shell command through su -c with safe quoting."""
    return sh("su -c %s" % shlex.quote(cmd), timeout=timeout)


def _saved_headset_serial():
    try:
        with open(os.path.join(ROOT, "headset_ip.txt"), "r", encoding="utf-8", errors="ignore") as f:
            for line in f:
                line = line.strip()
                if line and not line.startswith("#"):
                    return line
    except OSError:
        pass
    return ""


def pick_device():
    global SERIAL
    try:
        r = subprocess.run([adb_path(), "devices"], capture_output=True, text=True, errors="ignore", timeout=15)
    except FileNotFoundError:
        raise RuntimeError("adb was not found (%s)." % " or ".join(ADB_CANDIDATES))
    except subprocess.TimeoutExpired:
        raise RuntimeError("adb devices timed out.")
    devices = []
    for line in (r.stdout or "").splitlines():
        parts = line.split()
        if len(parts) >= 2 and parts[1] == "device":
            devices.append(parts[0])
    if not devices:
        raise RuntimeError(
            "No ADB device is connected/authorized.\n"
            "Connect the headset and accept USB debugging, or run %s first."
            % ("ConnectHeadset.bat" if IS_WINDOWS else "./connect_headset.sh")
        )
    env_serial = os.environ.get("ADB_SERIAL", "").strip()
    saved = _saved_headset_serial()
    preferred = [s for s in (env_serial, saved, "10.0.0.49:5555") if s]
    SERIAL = None
    for serial in preferred:
        if serial in devices:
            SERIAL = serial
            break
    if SERIAL is None:
        SERIAL = devices[0]
        if len(devices) > 1:
            print("Multiple ADB devices found: %s. Using %s (set ADB_SERIAL to override)." % (", ".join(devices), SERIAL))
    _ok("ADB device: " + clr(SERIAL, "green"))


def get_proc_uid(pid):
    rc, out = sh("cat /proc/%d/status" % pid, timeout=10)
    m = re.search(r"^Uid:\s+(\d+)", out, re.M)
    if m:
        return int(m.group(1))
    return None


def find_proc(pkg):
    """Return {pid, user, uid} for a running package, or None."""
    rc, out = sh("ps -A -o USER,PID,NAME", timeout=20)
    lines = out.splitlines()
    if rc != 0 or not lines or "PID" not in lines[0]:
        rc, out = sh("ps -A", timeout=20)
    for line in out.splitlines():
        parts = line.split()
        if len(parts) < 2 or parts[-1] != pkg:
            continue
        pid = None
        user = None
        for tok in parts[:-1]:
            if tok.isdigit() and pid is None:
                pid = int(tok)
            m = re.match(r"^u(\d+)_a\d+$", tok)
            if m and user is None:
                user = int(m.group(1))
        if pid is None:
            continue
        uid = get_proc_uid(pid)
        if uid is not None:
            user = uid // 100000
        return {"pkg": pkg, "pid": pid, "user": user, "uid": uid}
    return None


def find_pid(pkg):
    proc = find_proc(pkg)
    return proc["pid"] if proc else None


_USERS_CACHE = None
_PKG_UIDS_CACHE = {}


def list_users():
    global _USERS_CACHE
    if _USERS_CACHE is not None:
        return list(_USERS_CACHE)
    rc, out = sh("pm list users", timeout=15)
    users = []
    for m in re.finditer(r"UserInfo\{(\d+):", out):
        u = int(m.group(1))
        if u not in users:
            users.append(u)
    _USERS_CACHE = list(users)
    return users


def parse_foreground():
    """Detect the foreground package/user from dumpsys activity (fallback window)."""
    rc, out = sh("dumpsys activity activities", timeout=25)
    lines = out.splitlines()
    markers = ("topResumedActivity=", "ResumedActivity:", "mResumedActivity:", "mFocusedApp=")
    for marker in markers:
        for line in lines:
            if marker not in line:
                continue
            m = re.search(r"u(\d+)\s+([A-Za-z0-9_.]+)/([A-Za-z0-9_.$]+)", line)
            if m:
                return {"user": int(m.group(1)), "pkg": m.group(2), "activity": m.group(3)}
    rc, out = sh("dumpsys window", timeout=25)
    for line in out.splitlines():
        if "mCurrentFocus=" not in line and "mFocusedApp=" not in line:
            continue
        m = re.search(r"u(\d+)\s+([A-Za-z0-9_.]+)/([A-Za-z0-9_.$]+)", line)
        if m:
            return {"user": int(m.group(1)), "pkg": m.group(2), "activity": m.group(3)}
    return None


def get_pkg_uid(pkg, user):
    if user not in _PKG_UIDS_CACHE:
        rc, out = sh("cmd package list packages -U --user %d" % user, timeout=20)
        if rc != 0 or "package:" not in (out or ""):
            rc, out = sh("pm list packages -U --user %d" % user, timeout=20)
        if rc != 0:
            return None
        found = {}
        for line in (out or "").splitlines():
            line = line.strip()
            if not line.startswith("package:"):
                continue
            parts = line.split()
            name = parts[0][len("package:"):]
            m = re.search(r"\buid:(\d+)", line)
            if name and m:
                found[name] = int(m.group(1))
        _PKG_UIDS_CACHE[user] = found
    return _PKG_UIDS_CACHE[user].get(pkg)


def resolve_pkg_target(pkg, label=None, preferred_user=None, proc=None):
    label = label or pkg
    users = []

    def add_user(u):
        if u is not None and u not in users:
            users.append(u)

    if preferred_user is not None:
        add_user(preferred_user)
    if proc and proc.get("user") is not None:
        add_user(proc["user"])
    for u in list_users():
        add_user(u)
    add_user(10)
    add_user(0)
    for user in users:
        uid = get_pkg_uid(pkg, user)
        if uid is None and proc and proc.get("user") == user and proc.get("uid") is not None:
            uid = proc["uid"]
        if uid is None:
            continue
        app_id = uid - user * 100000
        if app_id < 0:
            app_id = uid
        cat_app = app_id % 10000
        cat_user = 512 + user
        ctx = "u:object_r:app_data_file:s0:c%d,c256,c%d,c768" % (cat_app, cat_user)
        files_dir = "/data/user/%d/%s/files" % (user, pkg)
        # Prefer the real SELinux label of the existing data dir when available.
        rc, out = sh_root("stat -c %%C %s 2>/dev/null" % files_dir, timeout=15)
        for line in (out or "").splitlines():
            line = line.strip()
            if line.startswith("u:object_r:"):
                ctx = line
                break
        return {
            "pkg": pkg,
            "label": label,
            "user": user,
            "uid": uid,
            "ctx": ctx,
            "dst": files_dir + "/libIIUniversalMenu.so",
        }
    raise RuntimeError("%s (%s) is not installed for any Android user." % (label, pkg))


def resolve_target(game):
    proc = find_proc(game["pkg"])
    preferred = proc["user"] if proc else None
    return resolve_pkg_target(game["pkg"], game["label"], preferred_user=preferred, proc=proc)


def inspect_unity_il2cpp(pkg, pid=None):
    info = {"arm64": False, "il2cpp": False, "abi": "", "libPath": "", "maps": "", "codePath": ""}
    rc, out = sh("dumpsys package %s" % pkg, timeout=30)
    m = re.search(r"primaryCpuAbi=(\S*)", out)
    abi = m.group(1) if m else ""
    if abi in ("null", "--"):
        abi = ""
    info["abi"] = abi
    if abi:
        info["arm64"] = "arm64" in abi
    cp = re.search(r"codePath=(\S+)", out)
    code_path = cp.group(1) if cp else ""
    info["codePath"] = code_path
    if code_path:
        arm_lib = code_path.rstrip("/") + "/lib/arm64/libil2cpp.so"
        rc2, out2 = sh_root("test -f %s && echo yes || echo no" % arm_lib, timeout=15)
        if "yes" in out2:
            info["il2cpp"] = True
            info["arm64"] = True
            info["libPath"] = arm_lib
        else:
            v7_lib = code_path.rstrip("/") + "/lib/armeabi-v7a/libil2cpp.so"
            rc3, out3 = sh_root("test -f %s && echo yes || echo no" % v7_lib, timeout=15)
            if "yes" in out3:
                info["il2cpp"] = True
                info["libPath"] = v7_lib
    if not info["il2cpp"]:
        # Modern apps often use extractNativeLibs=false, so libil2cpp.so stays
        # inside the base/split APK instead of codePath/lib/arm64/.  APK zip
        # entry names are stored as plain text, so grep -a can detect it without
        # requiring unzip to be installed on the headset.
        rc_p, paths = sh("pm path %s" % pkg, timeout=20)
        apks = [ln.strip()[len("package:"):] for ln in (paths or "").splitlines()
                if ln.strip().startswith("package:")]
        for apk in apks:
            qapk = shlex.quote(apk)
            rc_g, _ = sh_root(
                "grep -a -m1 -F 'lib/arm64-v8a/libil2cpp.so' %s >/dev/null 2>&1 || "
                "grep -a -m1 -F 'lib/arm64/libil2cpp.so' %s >/dev/null 2>&1" % (qapk, qapk),
                timeout=25)
            if rc_g == 0:
                info["il2cpp"] = True
                info["arm64"] = True
                info["libPath"] = apk + "!/lib/arm64-v8a/libil2cpp.so"
                break
            rc_g2, _ = sh_root(
                "grep -a -m1 -F 'lib/armeabi-v7a/libil2cpp.so' %s >/dev/null 2>&1" % qapk,
                timeout=25)
            if rc_g2 == 0:
                info["il2cpp"] = True
                info["libPath"] = apk + "!/lib/armeabi-v7a/libil2cpp.so"
                break
    if pid:
        rc4, maps = sh_root("grep -m1 -F libil2cpp.so /proc/%d/maps" % pid, timeout=15)
        for line in maps.splitlines():
            if "libil2cpp.so" in line:
                info["il2cpp"] = True
                info["maps"] = line.strip()
                # APK-embedded libs map as ".../base.apk!/lib/arm64-v8a/libil2cpp.so",
                # so match "arm64" rather than only "/lib/arm64/".
                if "arm64" in line:
                    info["arm64"] = True
                elif "/lib/armeabi" in line:
                    info["arm64"] = False
                break
    return info


def validate_unity_il2cpp(pkg, proc=None):
    p = proc if proc is not None else find_proc(pkg)
    pid = p["pid"] if p else None
    info = inspect_unity_il2cpp(pkg, pid)
    if not info["arm64"]:
        raise RuntimeError(
            "%s is not a 64-bit arm64-v8a app%s.\n"
            "This menu only supports 64-bit Unity IL2CPP games; 32-bit or non-ARM builds need a separate port.\n"
            "  primaryCpuAbi=%s libPath=%s maps=%s"
            % (pkg, (" (primaryCpuAbi=%s)" % info["abi"]) if info["abi"] else "",
               info["abi"] or "?", info["libPath"] or "(none)", info["maps"] or "(none)")
        )
    if not info["il2cpp"]:
        raise RuntimeError(
            "%s does not look like a Unity IL2CPP game (libil2cpp.so not found).\n"
            "Only 64-bit Unity IL2CPP games are supported; non-Unity, Mono, or encrypted/custom engines need a per-game adapter.\n"
            "  primaryCpuAbi=%s codePath=%s" % (pkg, info["abi"] or "?", info["codePath"] or "(none)")
        )
    return info


def find_local_lib():
    for p in LIB_CANDIDATES:
        if os.path.isfile(p):
            return p
    raise RuntimeError(
        "Built menu library not found.\n"
        "Build it first (gradlew.bat assembleDebug), expected:\n  %s" % LIB_CANDIDATES[0]
    )


def file_md5(path):
    h = hashlib.md5()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def deploy_lib(target):
    src = find_local_lib()
    rc, root_out = sh("su -c id", timeout=10)
    if rc != 0 or "uid=0" not in (root_out or ""):
        raise RuntimeError("Root (su) is required to deploy the menu library. Grant root access on the headset and try again.")
    _info("Deploying menu library (%d bytes)..." % os.path.getsize(src))
    local_md5 = file_md5(src)
    rc, out = adb(["push", src, "/data/local/tmp/libIIUniversalMenu_deploy.so"], timeout=120)
    if rc != 0:
        raise RuntimeError("adb push failed:\n%s" % out.strip())
    files_dir = os.path.dirname(target["dst"])
    script = """#!/system/bin/sh
set -e
SRC=/data/local/tmp/libIIUniversalMenu_deploy.so
DIR="%s"
DST="%s"
mkdir -p "$DIR"
chown %d:%d "$DIR"
chmod 771 "$DIR"
chcon %s "$DIR" 2>/dev/null || true
rm -f "$DST.new"
cp "$SRC" "$DST.new"
chown %d:%d "$DST.new"
chmod 755 "$DST.new"
chcon %s "$DST.new"
mv -f "$DST.new" "$DST"
ls -lZ "$DST"
md5sum "$DST"
rm -f "$SRC"
""" % (files_dir, target["dst"], target["uid"], target["uid"], shlex.quote(target["ctx"]),
       target["uid"], target["uid"], shlex.quote(target["ctx"]))
    tmp = os.path.join(tempfile.gettempdir(), "deploy_universal_menu_%d.sh" % os.getpid())
    with open(tmp, "w", encoding="ascii", newline="\n") as f:
        f.write(script)
    try:
        rc, out = adb(["push", tmp, "/data/local/tmp/deploy_universal_menu.sh"], timeout=60)
        if rc != 0:
            raise RuntimeError("Could not push deploy script:\n%s" % out.strip())
        rc, out = sh("su -c 'sh /data/local/tmp/deploy_universal_menu.sh'", timeout=60)
    finally:
        try:
            os.remove(tmp)
        except OSError:
            pass
        sh("su -c 'rm -f /data/local/tmp/deploy_universal_menu.sh'", timeout=10)
    if rc != 0 or target["dst"] not in out:
        raise RuntimeError("Deploy failed:\n%s" % out.strip())
    m = re.search(r"(?m)^([0-9a-fA-F]{32})\s", out or "")
    if not m or m.group(1).lower() != local_md5:
        raise RuntimeError("Deployed library checksum mismatch (expected %s, got %s)." % (
            local_md5, m.group(1) if m else "no md5 output"))
    _ok("Deployed to %s " % target["dst"] + clr("(md5 %s)" % local_md5, "gray"))


def adb_forward_list():
    """Return {local_port: remote_port} for existing adb port forwards."""
    rc, out = adb(["forward", "--list"], timeout=15)
    fwd = {}
    for line in (out or "").splitlines():
        parts = line.split()
        if len(parts) >= 3 and parts[-2].startswith("tcp:") and parts[-1].startswith("tcp:"):
            try:
                fwd[int(parts[-2][4:])] = int(parts[-1][4:])
            except ValueError:
                pass
    return fwd


def find_frida_procs():
    """Return [(pid, label)] for legacy Frida servers and hidden servers (sensorhub)."""
    rc, out = sh("ps -A", timeout=20)
    procs = []
    for line in out.splitlines():
        parts = line.split()
        if len(parts) < 2:
            continue
        label = parts[-1]
        if label in FRIDA_HIDDEN_NAMES or label in FRIDA_SERVER_NAMES:
            pid = None
            for tok in parts[1:]:
                if tok.isdigit():
                    pid = tok
                    break
            if pid:
                procs.append((pid, label))
    return sorted(set(procs))


def stop_frida_server(verbose=True, explicit=False):
    """Clean up legacy Frida servers/forwards left by older injector versions.

    Stealth injection never starts a server, listening port or ADB forward, so
    this is only used by the explicit 'stop' command.  Hidden servers such as
    RASPSU's "sensorhub" and unrelated processes are never touched.
    """
    global FRIDA_STARTED_BY_US, FRIDA_PORT, FRIDA_ADDR
    procs = find_frida_procs()
    if explicit or FRIDA_OWNED_PIDS:
        kill_pids = {pid for pid, label in procs if label in ("kworker", "frida-server")}
    else:
        kill_pids = set()
    killed = []
    for pid in sorted(kill_pids):
        rc, out = sh("su -c 'kill -9 %s'" % pid, timeout=15)
        if rc == 0:
            killed.append(pid)
    ports = set(FORWARDS_ADDED)
    if explicit and FRIDA_PORT is None:
        env_port = os.environ.get("ME_FRIDA_PORT", "").strip()
        if env_port != str(HIDDEN_FRIDA_PORT):
            fwd = adb_forward_list()
            if fwd.get(DEFAULT_FRIDA_PORT) == DEFAULT_FRIDA_PORT:
                ports.add(DEFAULT_FRIDA_PORT)
    removed_ports = []
    for port in sorted(ports):
        if port == HIDDEN_FRIDA_PORT and port not in FORWARDS_ADDED:
            continue
        adb(["forward", "--remove", "tcp:%d" % port], timeout=15)
        removed_ports.append(port)
    time.sleep(0.3)
    hidden = [label for _, label in procs if label in FRIDA_HIDDEN_NAMES]
    if verbose:
        if killed:
            _ok("Legacy Frida server stopped " + clr("(PID %s)" % ", ".join(killed), "gray"))
        if removed_ports:
            _ok("Removed legacy ADB forward " + clr(", ".join("tcp:%d" % p for p in removed_ports), "gray"))
        if not killed and not removed_ports:
            _info("No legacy Frida server or port forward to clean up.")
        if hidden:
            _info("Left hidden Frida server running " + clr("(%s)" % ", ".join(sorted(set(hidden))), "gray"))
    FRIDA_OWNED_PIDS.clear()
    FORWARDS_ADDED.clear()
    FRIDA_STARTED_BY_US = False
    FRIDA_PORT = None
    FRIDA_ADDR = None
    return killed, removed_ports


def _parse_remote_engine_state(out):
    m = re.search(r"ME_SIZE=(\d+)", out or "")
    d = re.search(r"(?m)^\s*([0-9a-fA-F]{32})\s", out or "")
    if m and d:
        return int(m.group(1)), d.group(1).lower()
    if m:
        return int(m.group(1)), ""
    return None


def _remote_stealth_engine_state():
    """Return (size, md5) for the remote stealth engine, or None when absent."""
    p = STEALTH_REMOTE_BIN
    cmd = ("if [ -f %s ]; then echo ME_SIZE=$(stat -c %%s %s 2>/dev/null); "
           "md5sum %s 2>/dev/null; fi" % (p, p, p))
    rc, out = sh_root(cmd, timeout=30)
    return _parse_remote_engine_state(out)


def _remote_matches_engine(state):
    return bool(state and state[0] == FRIDA_INJECT_SIZE and state[1] == FRIDA_INJECT_MD5)


def ensure_stealth_engine():
    """Upload/prepare the patched frida-inject engine and its harmless alias.

    No Frida server, listening port or ADB forward is created.  The binary is
    stored root-only under /data/local/tmp/me and executed through a hardlink
    named media.codec so the helper process does not advertise Frida.
    """
    global _STEALTH_ENGINE_READY
    if _STEALTH_ENGINE_READY:
        return
    rc, root_out = sh("su -c id", timeout=10)
    if rc != 0 or "uid=0" not in (root_out or ""):
        raise RuntimeError(
            "Root (su) is required for stealth injection. "
            "Grant root access on the headset and try again."
        )
    state = _remote_stealth_engine_state()
    remote_ok = _remote_matches_engine(state)
    if not remote_ok:
        local_bin = materialize_bundled_frida_inject()
        tmp_remote = "/data/local/tmp/.me-inject.new"
        sh_root("rm -f %s" % tmp_remote, timeout=10)
        _info("Uploading bundled stealth engine (%d bytes, frida-inject %s)..." %
              (FRIDA_INJECT_SIZE, FRIDA_VERSION))
        rc, out = adb(["push", local_bin, tmp_remote], timeout=300)
        if rc != 0:
            raise RuntimeError("Could not upload stealth engine:\n%s" % (out or "").strip())
        check_cmd = ("chmod 755 %s 2>/dev/null; echo ME_SIZE=$(stat -c %%s %s 2>/dev/null); "
                     "md5sum %s 2>/dev/null" % (tmp_remote, tmp_remote, tmp_remote))
        rc, out = sh_root(check_cmd, timeout=30)
        if not _remote_matches_engine(_parse_remote_engine_state(out)):
            sh_root("rm -f %s" % tmp_remote, timeout=10)
            raise RuntimeError(
                "Uploaded stealth engine checksum mismatch (expected md5 %s, got %s)." %
                (FRIDA_INJECT_MD5, ((_parse_remote_engine_state(out) or (0, "?"))[1]))
            )
        install_cmd = (
            "set -e; mkdir -p %s %s; chown 0:0 %s %s 2>/dev/null || true; "
            "chmod 700 %s %s; mv -f %s %s; chmod 755 %s"
            % (STEALTH_REMOTE_DIR, STEALTH_REMOTE_ALIAS_DIR,
               STEALTH_REMOTE_DIR, STEALTH_REMOTE_ALIAS_DIR,
               STEALTH_REMOTE_DIR, STEALTH_REMOTE_ALIAS_DIR,
               tmp_remote, STEALTH_REMOTE_BIN, STEALTH_REMOTE_BIN)
        )
        rc, out = sh_root(install_cmd, timeout=30)
        if rc != 0:
            sh_root("rm -f %s" % tmp_remote, timeout=10)
            raise RuntimeError("Could not install stealth engine:\n%s" % (out or "").strip())
    else:
        prep_dirs = (
            "mkdir -p %s %s; chown 0:0 %s %s 2>/dev/null || true; chmod 700 %s %s"
            % (STEALTH_REMOTE_DIR, STEALTH_REMOTE_ALIAS_DIR,
               STEALTH_REMOTE_DIR, STEALTH_REMOTE_ALIAS_DIR,
               STEALTH_REMOTE_DIR, STEALTH_REMOTE_ALIAS_DIR)
        )
        rc, out = sh_root(prep_dirs, timeout=30)
        if rc != 0:
            raise RuntimeError("Could not prepare stealth engine directory:\n%s" % (out or "").strip())
    alias_cmd = (
        "set -e; rm -f %s; ln %s %s 2>/dev/null || cp %s %s; "
        "chown 0:0 %s 2>/dev/null || true; chmod 755 %s"
        % (STEALTH_REMOTE_ALIAS, STEALTH_REMOTE_BIN, STEALTH_REMOTE_ALIAS,
           STEALTH_REMOTE_BIN, STEALTH_REMOTE_ALIAS,
           STEALTH_REMOTE_ALIAS, STEALTH_REMOTE_ALIAS)
    )
    rc, out = sh_root(alias_cmd, timeout=30)
    if rc != 0:
        raise RuntimeError("Could not prepare stealth engine alias:\n%s" % (out or "").strip())
    _STEALTH_ENGINE_READY = True
    _ok("Stealth engine ready " + clr("(alias media.codec; no Frida server or port)", "gray"))


def _proc_alive(pid):
    rc, out = sh_root("kill -0 %d 2>/dev/null && echo alive || echo dead" % int(pid), timeout=10)
    return "alive" in (out or "")


def _run_stealth_stage(pid, js_text, ok_marker, err_marker, polls, timeout_s, label):
    """Run one short frida-inject stage over ADB, poll its marker, then detach."""
    tag = "%s_%d_%d_%d" % ("dl" if ok_marker == "ME_DLOPEN_OK" else "ol",
                           int(pid), os.getpid(), int(time.time() * 1000) % 100000)
    remote_script = "/data/local/tmp/.cache_%s.sh" % tag
    tmpdir = tempfile.mkdtemp(prefix="me_stealth_")
    local_script = os.path.join(tmpdir, "run.sh")
    wrapper = r"""#!/system/bin/sh
set -u
S="__SDIR__"
JS_NAME=".cache___TAG__.js"
JS="$S/$JS_NAME"
LOG="$S/.cache___TAG__.log"
FPID=""
cleanup() {
  if [ -n "$FPID" ] && kill -0 "$FPID" 2>/dev/null; then
    kill "$FPID" 2>/dev/null || true
  fi
  rm -f "$JS" "$LOG" 2>/dev/null || true
}
trap cleanup EXIT HUP INT TERM
cat > "$JS" <<'MEJS_EOF'
__JS__
MEJS_EOF
chmod 600 "$JS" 2>/dev/null || true
: > "$LOG" 2>/dev/null || true
cd "$S" || exit 1
./media.codec -p __PID__ -s "./$JS_NAME" > "$LOG" 2>&1 &
FPID=$!
OK=0
i=0
while [ "$i" -lt __POLLS__ ]; do
  if grep -q "__OK__" "$LOG" 2>/dev/null; then OK=1; break; fi
  if grep -q "__ERR__" "$LOG" 2>/dev/null; then break; fi
  if ! kill -0 "$FPID" 2>/dev/null; then break; fi
  sleep 0.2 2>/dev/null || sleep 1
  i=$((i + 1))
done
if kill -0 "$FPID" 2>/dev/null; then
  kill "$FPID" 2>/dev/null || true
  k=0
  while kill -0 "$FPID" 2>/dev/null && [ "$k" -lt 20 ]; do
    sleep 0.2 2>/dev/null || sleep 1
    k=$((k + 1))
  done
  if kill -0 "$FPID" 2>/dev/null; then kill -9 "$FPID" 2>/dev/null || true; fi
fi
wait "$FPID" 2>/dev/null || true
cat "$LOG" 2>/dev/null || true
[ "$OK" = "1" ]
"""
    for key, val in (("__SDIR__", STEALTH_REMOTE_ALIAS_DIR), ("__TAG__", tag),
                     ("__PID__", str(int(pid))), ("__POLLS__", str(int(polls))),
                     ("__OK__", ok_marker), ("__ERR__", err_marker)):
        wrapper = wrapper.replace(key, val)
    wrapper = wrapper.replace("__JS__", js_text.rstrip("\n"))
    with open(local_script, "w", encoding="utf-8", newline="\n") as f:
        f.write(wrapper)
    out = ""
    try:
        rc, push_out = adb(["push", local_script, remote_script], timeout=30)
        if rc != 0:
            raise RuntimeError("Could not push %s wrapper script:\n%s" % (label, (push_out or "").strip()))
        run_cmd = "chmod 600 %s; sh %s; RC=$?; rm -f %s; exit $RC" % (
            remote_script, remote_script, remote_script)
        rc, out = sh_root(run_cmd, timeout=timeout_s)
    finally:
        try:
            sh_root("rm -f %s %s/.cache_%s.js %s/.cache_%s.log 2>/dev/null"
                    % (remote_script, STEALTH_REMOTE_ALIAS_DIR, tag,
                       STEALTH_REMOTE_ALIAS_DIR, tag), timeout=10)
        except Exception:
            pass
        shutil.rmtree(tmpdir, ignore_errors=True)
    ok = (ok_marker in out) and (err_marker not in out)
    return ok, out


def _last_stage_lines(text, limit=16):
    lines = [ln.strip() for ln in (text or "").splitlines() if ln.strip()]
    if not lines:
        return "(no output from stealth engine)"
    return "\n  ".join(lines[-limit:])


def is_loaded_in_proc(pid):
    rc, out = sh("su -c 'grep -q libIIUniversalMenu.so /proc/%d/maps && echo loaded || echo no'" % pid, timeout=20)
    lines = [ln.strip() for ln in (out or "").splitlines() if ln.strip()]
    return bool(lines) and lines[-1] == "loaded"


_UM_INIT_RE = re.compile(
    r"^\s*([0-9]+(?:\.[0-9]+)?)\s+(\d+)\s+(\d+)\s+\w\s+UniversalMenu:\s+initialized:")


def menu_init_log(pid, since_epoch=None):
    """Return the UniversalMenu 'initialized:' line for pid, or '' if absent."""
    try:
        rc, out = sh("logcat -d -v epoch -s UniversalMenu:V 2>/dev/null", timeout=20)
    except Exception:
        return ""
    for line in reversed((out or "").splitlines()):
        m = _UM_INIT_RE.match(line)
        if not m or int(m.group(2)) != int(pid):
            continue
        if since_epoch is not None and float(m.group(1)) < float(since_epoch):
            continue
        return line
    return ""


def menu_state_in_proc(pid):
    """loaded / mapped-uninitialized / not-loaded, based on maps + startup log."""
    if not is_loaded_in_proc(pid):
        return "not-loaded"
    return "loaded" if menu_init_log(pid) else "mapped-uninitialized"


def _wait_menu_initialized(pid, since_epoch, timeout_s=8.0):
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        if not _proc_alive(pid):
            return False
        if menu_init_log(pid, since_epoch=since_epoch):
            return True
        time.sleep(0.4)
    return False


_ZYMB_BUILD_CACHE = None
SYSTEM_PROC_NAMES = ("sh", "am", "logcat", "cmd", "app_process64", "app_process", "toybox", "su")


def _device_matches_known_zymbiote_build():
    global _ZYMB_BUILD_CACHE
    if _ZYMB_BUILD_CACHE is not None:
        return _ZYMB_BUILD_CACHE
    paths = (
        "/system/lib64/libmedia.so",
        "/apex/com.android.media/lib64/libmedia.so",
        "/system/lib64/libandroid_runtime.so",
        "/apex/com.android.runtime/lib64/libandroid_runtime.so",
    )
    cmd = "md5sum %s 2>/dev/null" % " ".join(paths)
    rc, out = sh(cmd, timeout=20)
    found = {}
    for line in (out or "").splitlines():
        parts = line.split()
        if len(parts) >= 2:
            found[os.path.basename(parts[1])] = parts[0].lower()
    ok = (found.get("libmedia.so") == ZYMB_MEDIA_MD5 and
          found.get("libandroid_runtime.so") == ZYMB_RUNTIME_MD5)
    if not ok:
        print("  zymbiote repair skipped: headset libmedia/libandroid_runtime build not recognized.")
    _ZYMB_BUILD_CACHE = ok
    return ok


def get_device_api_level():
    """Read ro.build.version.sdk for the Frida agent API-level cache patch."""
    rc, out = sh("getprop ro.build.version.sdk", timeout=10)
    lines = [ln.strip() for ln in (out or "").splitlines() if ln.strip()]
    val = lines[-1] if lines else ""
    if rc != 0 or not re.fullmatch(r"\d{1,3}", val):
        raise RuntimeError(
            "Could not read ro.build.version.sdk from the headset (adb rc=%s, output=%r)."
            % (rc, (out or "").strip()[:120]))
    api = int(val)
    if not (1 <= api <= 99):
        raise RuntimeError("Unsupported Android API level %d from ro.build.version.sdk." % api)
    return api


def launch_and_wait(game, target, wait=None):
    pkg = game["pkg"]
    user = target["user"]
    wait = game.get("wait", 18) if wait is None else wait
    print("Launching %s..." % game["label"])
    rc, comp_out = sh("cmd package resolve-activity --brief --user %d %s" % (user, pkg), timeout=30)
    comp = ""
    for line in (comp_out or "").splitlines():
        line = line.strip()
        if "/" in line and " " not in line:
            comp = line
    if rc != 0 or not comp:
        raise RuntimeError("Could not resolve launcher activity for %s:\n%s" % (game["label"], (comp_out or "").strip()))
    cmd = "cmd activity start-activity --user %d -n %s" % (user, shlex.quote(comp))
    t0 = time.time()
    rc, out = sh(cmd, timeout=30)
    if rc != 0 or ("Error:" in out) or ("Exception" in out):
        raise RuntimeError("Could not launch %s:\n%s" % (game["label"], (out or "").strip()))
    pid = None
    deadline = time.time() + 25.0
    while time.time() < deadline:
        pid = find_pid(pkg)
        if pid:
            break
        time.sleep(0.3)
    if not pid:
        raise RuntimeError("%s did not start within 25 seconds." % game["label"])
    elapsed = time.time() - t0
    _ok("Game started (PID %d, %.2fs)." % (pid, elapsed))
    remain = wait - elapsed
    if remain > 0:
        _info("Waiting %.0fs for Unity to finish loading..." % remain)
        time.sleep(remain)
    return pid


def recent_um_logs(max_lines=20):
    try:
        rc, out = sh("logcat -d -s UniversalMenu:V -t 300 2>/dev/null", timeout=15)
    except Exception:
        return []
    lines = [ln for ln in (out or "").splitlines() if "UniversalMenu" in ln]
    return lines[-max_lines:]


def inject_frida(game, pid, target):
    """Deploy two-stage injection through the stealth on-device engine."""
    ensure_stealth_engine()
    if not _proc_alive(pid):
        raise RuntimeError("Target process %d is no longer running." % pid)
    api_level = get_device_api_level()
    anchor_mode = 3 if HANDHELD_MENU else 0
    dlopen_js = (DLOPEN_JS.replace("__AGENT_API_LEVEL__", str(api_level))
                 .replace("__LIB_PATH__", json.dumps(target["dst"])))
    onload_js = (ONLOAD_JS.replace("__AGENT_API_LEVEL__", str(api_level))
                 .replace("__ANCHOR_MODE__", str(anchor_mode)))
    _info("Attaching to %s (PID %d) with stealth engine..." % (game["label"], pid))
    if anchor_mode:
        _info("Handheld menu toggle: ON (left hand, applied on load)")

    # Stage 1: direct dlopen(RTLD_NOW) in a short-lived attach.  Module.load()
    # would run on the Gum JS thread and crash Unity IL2CPP targets.
    print("    " + clr("loading library (direct dlopen)...", "gray"))
    ok, out = _run_stealth_stage(pid, dlopen_js, "ME_DLOPEN_OK", "ME_DLOPEN_ERR",
                                 polls=75, timeout_s=40, label="dlopen")
    m_api = re.search(r"ME_AGENT_API patched base=(\S+) (\S+)", out or "")
    if m_api:
        _info("Agent API-level cache patched %s (base=%s)." % (m_api.group(2), m_api.group(1)))
    if not ok:
        raise RuntimeError("dlopen stage failed:\n  " + _last_stage_lines(out))
    if "ME_DLOPEN_OK already" in out:
        state = menu_state_in_proc(pid)
        if state == "loaded":
            _info("Menu is already loaded in this game session.")
            if HANDHELD_MENU:
                _info("Handheld toggle applies to a fresh injection; use the in-game menu to switch now.")
            return "already"
        raise RuntimeError(
            "libIIUniversalMenu.so is already mapped in PID %d, but the menu never "
            "logged 'initialized:'. This session cannot be injected again. Restart "
            "the game and run the injector on the fresh process." % pid)
    m = re.search(r"ME_DLOPEN_OK\s+base=(\S+)\s+size=(\d+)", out or "")
    if m:
        _ok("dlopen ok " + clr("(base=%s size=%s)" % (m.group(1), m.group(2)), "gray"))
    else:
        _ok("dlopen ok")
    time.sleep(1.0)
    if not _proc_alive(pid):
        raise RuntimeError("Target process died after dlopen. JNI_OnLoad was not called.")
    if not is_loaded_in_proc(pid):
        raise RuntimeError("Target process is alive but libIIUniversalMenu.so is not mapped after dlopen.")

    # Stage 2: separate fresh attach calls JNI_OnLoad with the existing JavaVM.
    print("    " + clr("calling JNI_OnLoad (separate attach)...", "gray"))
    t_stage2 = time.time()
    ok, out = _run_stealth_stage(pid, onload_js, "ME_ONLOAD_OK", "ME_ONLOAD_ERR",
                                 polls=125, timeout_s=50, label="JNI_OnLoad")
    if not ok:
        logs = recent_um_logs(8)
        extra = ("\nRecent UniversalMenu logs:\n  " + "\n  ".join(logs)) if logs else ""
        raise RuntimeError("JNI_OnLoad failed:\n  " + _last_stage_lines(out) + extra)
    m2 = re.search(r"ME_ONLOAD_OK\s+ret=(-?\d+)\s+vm=(\S+)\s+base=(\S+)", out or "")
    if not m2:
        raise RuntimeError("JNI_OnLoad stage returned an unexpected result:\n  " + _last_stage_lines(out))
    ret = int(m2.group(1))
    if ret <= 0:
        raise RuntimeError("JNI_OnLoad returned invalid value %r." % ret)
    _ok("JNI_OnLoad returned %s " % ret + clr("(base=%s)" % m2.group(3), "gray"))
    if anchor_mode:
        anchor_m = re.search(r"ME_ANCHOR\s+req=(\d+)\s+ret=(-?\d+)\s+state=(\S+)", out or "")
        if anchor_m and int(anchor_m.group(1)) == anchor_mode and int(anchor_m.group(2)) == anchor_mode:
            _ok("Handheld menu enabled for this injection " + clr("(left hand)", "gray"))
        else:
            _warn("Handheld menu was requested but not confirmed by the library"
                  + (": " + anchor_m.group(0) if anchor_m else " (no ME_ANCHOR marker)."))
    # IIUniversalIsInitialized() is the authoritative check: JNI_OnLoad is only
    # allowed to report success after Menu::Start has set initialized=true.
    init_m = re.search(r"ME_INIT\s+(-?\d+)", out or "")
    if init_m:
        init_val = int(init_m.group(1))
        if init_val != 1:
            logs = recent_um_logs(15)
            extra = ("\nRecent UniversalMenu logs:\n  " + "\n  ".join(logs)) if logs else ""
            if not _proc_alive(pid):
                raise RuntimeError("Target process died after JNI_OnLoad.%s" % extra)
            raise RuntimeError(
                "JNI_OnLoad returned success, but IIUniversalIsInitialized() returned %d. "
                "The library is mapped but the menu did not start; restart the game before "
                "trying again.%s" % (init_val, extra))
    elif not _wait_menu_initialized(pid, t_stage2 - 5.0, timeout_s=8.0):
        logs = recent_um_logs(15)
        extra = ("\nRecent UniversalMenu logs:\n  " + "\n  ".join(logs)) if logs else ""
        if not _proc_alive(pid):
            raise RuntimeError("Target process died after JNI_OnLoad.%s" % extra)
        raise RuntimeError(
            "JNI_OnLoad returned success, but no UniversalMenu 'initialized:' marker "
            "was logged for PID %d. The library is mapped but the menu did not start; "
            "restart the game before trying again.%s" % (pid, extra))
    time.sleep(3.5)
    if not _proc_alive(pid):
        logs = recent_um_logs(15)
        extra = ("\nRecent UniversalMenu logs:\n  " + "\n  ".join(logs)) if logs else "\nRun the 'logs' command after the crash for details."
        raise RuntimeError("Target process died after JNI_OnLoad.%s" % extra)
    _ok(clr("Menu injected successfully.", "green") + " Press Y on the left controller to open it.")
    _info("Stealth engine detached; no Frida server or listening port is left running.")
    _info("The menu stays loaded until %s is restarted." % game["label"])
    return "injected"


def inject_pkg(pkg, label=None, preferred_user=None, allow_launch=True, interactive=True,
               known=False, wait=18):
    """Deploy + inject into an arbitrary package. Never restarts a running app."""
    if not PKG_RE.match(pkg or ""):
        raise RuntimeError("Invalid package name: %s" % pkg)
    label = label or pkg
    print()
    _rule("TARGET")
    print("  " + clr(label, "white") + "  " + clr("(" + pkg + ")", "gray"))
    print()
    proc = find_proc(pkg)
    fg = parse_foreground()
    if preferred_user is None and fg and fg["pkg"] == pkg:
        preferred_user = fg["user"]
    if preferred_user is None and proc and proc.get("user") is not None:
        preferred_user = proc["user"]
    target = resolve_pkg_target(pkg, label, preferred_user=preferred_user, proc=proc)
    _ok("Installed: user %d, uid %d | SELinux %s" % (target["user"], target["uid"], target["ctx"]))
    pid = proc["pid"] if proc else None
    validate_unity_il2cpp(pkg, proc)
    _ok("Validated: 64-bit arm64-v8a Unity IL2CPP (libil2cpp.so found)")
    game = {"label": label, "pkg": pkg, "wait": wait}
    state = menu_state_in_proc(pid) if pid else "not-loaded"
    if state == "mapped-uninitialized":
        raise RuntimeError(
            "libIIUniversalMenu.so is mapped in %s (PID %d), but the menu never "
            "logged 'initialized:'. The previous injection failed; restart the "
            "game before injecting again." % (label, pid))
    if state == "loaded":
        if known and interactive:
            _warn("%s is already running with the menu loaded (PID %d)." % (label, pid))
            ans = input("  " + clr("Restart the game to load the deployed build? [y/N]: ", "bold")).strip().lower()
            if ans not in ("y", "yes"):
                _info("Nothing changed. Close/restart the game manually if you want to reload the menu.")
                return "already"
            deploy_lib(target)
            sh("su -c 'am force-stop %s'" % pkg, timeout=20)
            time.sleep(1.5)
            pid = launch_and_wait(game, target, wait=wait)
            return inject_frida(game, pid, target)
        _info("%s is already running with the menu loaded (PID %d). Not restarting." % (label, pid))
        return "already"
    if pid:
        _info("%s is running (PID %d), menu not loaded. Deploying and injecting without restarting..." % (label, pid))
        deploy_lib(target)
        return inject_frida(game, pid, target)
    if not allow_launch:
        raise RuntimeError("%s (%s) is not running. Open the app first, then run 'current' again." % (label, pkg))
    deploy_lib(target)
    pid = launch_and_wait(game, target, wait=wait)
    return inject_frida(game, pid, target)


def inject_game(key, interactive=True):
    game = GAMES[key]
    return inject_pkg(game["pkg"], label=game["label"], allow_launch=True,
                      interactive=interactive, known=True, wait=game["wait"])


def cmd_current(interactive=True):
    fg = parse_foreground()
    if not fg:
        _err("Could not detect a foreground app. Open the game first, or use: any <package>")
        return 1
    pkg = fg["pkg"]
    user = fg["user"]
    key = None
    for k, game in GAMES.items():
        if game["pkg"] == pkg:
            key = k
            break
    if key:
        _info(clr("Foreground: ", "gray") + clr(GAMES[key]["label"], "cyan") + clr(" (user %d)" % user, "gray"))
        res = inject_game(key, interactive=interactive)
    else:
        _info(clr("Foreground: ", "gray") + clr(pkg, "cyan") + clr(" (user %d)" % user, "gray"))
        res = inject_pkg(pkg, label=pkg, preferred_user=user, allow_launch=False,
                         interactive=interactive, known=False)
    return 0 if res in ("injected", "already") else 1


def cmd_any(arg=None, interactive=True):
    if not arg:
        return cmd_current(interactive=interactive)
    key = resolve_key(arg)
    if key:
        res = inject_game(key, interactive=interactive)
    else:
        res = inject_pkg(arg, label=arg, allow_launch=True, interactive=interactive, known=False)
    return 0 if res in ("injected", "already") else 1


def cmd_check():
    import platform as _platform
    bits = 64 if sys.maxsize > 2**32 else 32
    _info("Python %s (%d-bit) on %s" % (_platform.python_version(), bits, _platform.system()))
    if sys.version_info < (3, 7):
        _err("Python 3.7 or newer is required.")
        return 1
    _ok("Python runtime OK")
    try:
        find_adb()
        _ok("ADB found: %s" % adb_path())
    except Exception as e:
        _warn("ADB check failed: %s" % e)
    try:
        engine = materialize_bundled_frida_inject()
        _ok("Stealth engine OK: %s (%d bytes, md5 %s)" %
            (engine, os.path.getsize(engine), file_md5(engine)))
    except Exception as e:
        _err("Stealth engine check failed: %s" % e)
        return 1
    try:
        find_local_lib()
        _ok("Menu library found: %s" % find_local_lib())
    except Exception as e:
        _warn(str(e))
    mod = ensure_frida_module(verbose=True)
    if mod is None:
        _warn("Legacy Frida Python runtime unavailable (%s); stealth injection does not need it." %
              (FRIDA_IMPORT_ERROR or "unknown error"))
    else:
        _ok("Legacy Frida %s runtime available from %s (not needed for stealth injection)" %
            (getattr(mod, "__version__", "?"), FRIDA_RUNTIME_PATH or "(system)"))
    return 0


def cmd_logs(count=40):
    try:
        count = max(1, int(count))
    except Exception:
        count = 40
    try:
        rc, out = sh("logcat -d -s UniversalMenu:V -t 400 2>/dev/null", timeout=20)
    except Exception as e:
        _err(str(e))
        return 1
    lines = [ln for ln in (out or "").splitlines() if "UniversalMenu" in ln]
    if not lines:
        try:
            rc, out = sh("logcat -d -t 400 2>/dev/null", timeout=20)
            lines = [ln for ln in (out or "").splitlines() if "UniversalMenu" in ln]
        except Exception:
            lines = []
    if not lines:
        _warn("No UniversalMenu log lines found. Reproduce the issue, then run logs again.")
        return 1
    print()
    _rule("UNIVERSALMENU LOGS  (last %d)" % min(count, len(lines)))
    for ln in lines[-count:]:
        print("  " + ln)
    return 0


def _device_process_table():
    """Return {pid: (user, name)} from the headset's ps output."""
    table = {}
    rc, out = sh("ps -A -o USER,PID,NAME", timeout=20)
    for line in (out or "").splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[1].isdigit():
            table[int(parts[1])] = (parts[0], parts[2])
    if table:
        return table
    rc, out = sh("ps -A", timeout=20)
    for line in (out or "").splitlines():
        parts = line.split()
        if len(parts) >= 3 and parts[1].isdigit():
            table[int(parts[1])] = (parts[0], parts[-1])
    return table


def _is_app_user(user):
    return bool(re.match(r"^u\d+_a\d+$", user or ""))


def _proc_rows(rows, fg_pid, supported):
    lines = []
    for pid, name, user, is_app in rows:
        tags = []
        base = name.split(":")[0]
        if pid == fg_pid:
            tags.append(clr("FOREGROUND", "cyan"))
        if base in supported:
            tags.append(clr("GAME: " + supported[base], "green"))
        if pid == fg_pid or base in supported:
            try:
                state = menu_state_in_proc(pid)
                if state == "loaded":
                    tags.append(clr("MENU LOADED", "magenta"))
                elif state == "mapped-uninitialized":
                    tags.append(clr("MENU MAPPED (NOT INIT)", "red"))
            except Exception:
                pass
        tag_txt = ("  " + " ".join(tags)) if tags else ""
        lines.append("%s %s  %s%s" % (clr("%6d" % pid, "gray"), clr(name, "white"),
                                      clr("[" + (user or "?") + "]", "darkgray"), tag_txt))
    if not lines:
        lines = [clr("(none)", "gray")]
    return lines


def cmd_procs(show_all=False):
    table = _device_process_table()
    if not table:
        _err("Could not read the device process list over ADB.")
        return 1
    fg = parse_foreground()
    fg_pid = find_pid(fg["pkg"]) if fg else None
    supported = {g["pkg"]: g["label"] for g in GAMES.values()}
    visible_apps = []
    visible_other = []
    for pid, (user, name) in sorted(table.items()):
        is_app = _is_app_user(user) or pid == fg_pid or name.split(":")[0] in supported
        if is_app:
            visible_apps.append((pid, name, user, True))
        else:
            visible_other.append((pid, name, user, False))
    print()
    _rule("DEVICE PROCESS VIEW  (STEALTH / ADB)")
    print("  " + clr("Engine     ", "gray") + "stealth on-device inject engine " + clr("(no server, no listening port)", "darkgray"))
    print("  " + clr("Mode       ", "gray") + "ADB ps process inspection")
    print("  " + clr("Visible    ", "gray") + clr("%d processes" % len(table), "white") + clr("  (%d app processes)" % len(visible_apps), "gray"))
    if fg:
        print("  " + clr("Foreground ", "gray") + clr("%s (user %d)" % (fg["pkg"], fg["user"]), "cyan"))
    print()
    _box("APP PROCESSES (%d)" % len(visible_apps), _proc_rows(visible_apps, fg_pid, supported))
    if show_all:
        print()
        _box("ALL OTHER PROCESSES (%d)" % len(visible_other),
             _proc_rows(visible_other, fg_pid, supported))
    else:
        print()
        _info(clr("%d non-app process(es) hidden - run 'procs all' to show every process." % len(visible_other), "gray"))
    print()
    legacy = find_frida_procs()
    if legacy:
        desc = ", ".join("%s (PID %s%s)" % (label, pid, ", hidden/not managed" if label in FRIDA_HIDDEN_NAMES else "")
                         for pid, label in legacy)
        _info("Legacy server process(es) present: " + clr(desc, "gray"))
        _info("Stealth injection does not use them; run 'stop' to clean up kworker/frida-server.")
    else:
        _ok("No Frida server is running; injection attaches briefly and detaches when done.")
    print()
    return 0


def _stealth_engine_remote_text():
    try:
        state = _remote_stealth_engine_state()
    except Exception as e:
        return "unknown (%s)" % e
    if _remote_matches_engine(state):
        return "installed (patched frida-inject %s, alias media.codec)" % FRIDA_VERSION
    if state:
        return "stale (size %d, md5 %s; replaced on next inject)" % state
    return "not installed (uploaded on first inject)"


def cmd_status():
    print()
    _rule("DEVICE / GAME STATUS")
    print("  " + clr("Handheld menu  ", "gray") +
          (clr("ON (left hand)", "green") if HANDHELD_MENU else clr("OFF", "white")))
    fg = parse_foreground()
    if fg:
        proc = find_proc(fg["pkg"])
        if proc:
            state = menu_state_in_proc(proc["pid"])
            extra = "PID %d | menu %s" % (
                proc["pid"],
                "LOADED" if state == "loaded" else
                ("MAPPED (not initialized)" if state == "mapped-uninitialized" else "not loaded"))
            try:
                info = inspect_unity_il2cpp(fg["pkg"], proc["pid"])
                extra += " | IL2CPP %s" % ("arm64 OK" if info["arm64"] and info["il2cpp"] else "not supported")
            except Exception:
                pass
        else:
            extra = "process not found"
        print("  " + clr("Foreground     ", "gray") + clr(fg["pkg"], "cyan") + " (user %d)" % fg["user"] + clr("  | " + extra, "gray"))
    else:
        print("  " + clr("Foreground     ", "gray") + "(not detected)")
    for key in ORDER:
        game = GAMES[key]
        try:
            target = resolve_target(game)
        except Exception as e:
            print("  " + clr("%-18s" % game["label"], "white") + " : " + clr(str(e), "red"))
            continue
        pid = find_pid(game["pkg"])
        if pid:
            state = clr("RUNNING", "green") + " (PID %d)" % pid
            mstate = menu_state_in_proc(pid)
            if mstate == "loaded":
                state += " | " + clr("menu LOADED", "magenta")
            elif mstate == "mapped-uninitialized":
                state += " | " + clr("menu MAPPED (not initialized)", "red")
            else:
                state += " | menu not loaded"
        else:
            state = clr("not running", "gray")
        print("  " + clr("%-18s" % game["label"], "white") + " : user=%d uid=%d | %s" %
              (target["user"], target["uid"], state))
    print()
    try:
        print("  " + clr("Stealth engine ", "gray") + "on-device alias + renamed agent/threads " +
              clr("(no server, no port)", "gray"))
        print("  " + clr("Engine file    ", "gray") + _stealth_engine_remote_text())
        procs = find_frida_procs()
        if procs:
            desc = ", ".join("%s (PID %s%s)" % (label, pid, ", hidden/not managed" if label in FRIDA_HIDDEN_NAMES else "")
                             for pid, label in procs)
            print("  " + clr("Legacy servers ", "gray") + "running - " + desc +
                  clr("  (not used by stealth injection)", "darkgray"))
        else:
            print("  " + clr("Legacy servers ", "gray") + clr("none", "gray"))
        fwd = adb_forward_list()
        ports = [p for p in (HIDDEN_FRIDA_PORT, DEFAULT_FRIDA_PORT) if p in fwd]
        if ports:
            print("  " + clr("Legacy forward ", "gray") + ", ".join("tcp:%d" % p for p in ports) +
                  clr("  (not used by stealth injection; 'stop' removes tcp:%d)" % DEFAULT_FRIDA_PORT, "darkgray"))
    except Exception:
        pass
    print("")
    return 0


def cmd_auto(interactive=True):
    fg = parse_foreground()
    fg_info = None
    if fg:
        for key, game in GAMES.items():
            if game["pkg"] == fg["pkg"]:
                return 0 if inject_game(key, interactive=interactive) in ("injected", "already") else 1
        try:
            proc = find_proc(fg["pkg"])
            fg_info = inspect_unity_il2cpp(fg["pkg"], proc["pid"] if proc else None)
        except Exception as e:
            fg_info = {"error": str(e)}
        if isinstance(fg_info, dict) and fg_info.get("arm64") and fg_info.get("il2cpp"):
            try:
                return cmd_current(interactive=interactive)
            except Exception as e:
                _err("Injection failed for %s: %s" % (fg["pkg"], e))
                return 1
    running = []
    for key in ORDER:
        pid = find_pid(GAMES[key]["pkg"])
        if pid:
            running.append((key, pid))
    if not running:
        if fg:
            _err("Foreground app %s is not a supported 64-bit Unity IL2CPP game." % fg["pkg"])
            if isinstance(fg_info, dict):
                if "error" in fg_info:
                    _info(clr("detection error: %s" % fg_info["error"], "gray"))
                else:
                    _info(clr("primaryCpuAbi=%s il2cpp=%s libPath=%s" %
                              (fg_info.get("abi") or "?", fg_info.get("il2cpp"),
                               fg_info.get("libPath") or "(not found)"), "gray"))
                    if fg_info.get("maps"):
                        _info(clr("maps=%s" % fg_info["maps"][:240], "gray"))
        else:
            _warn("No supported game is currently running and no foreground game was detected.")
        return 1
    if len(running) == 1:
        key = running[0][0]
        return 0 if inject_game(key, interactive=interactive) in ("injected", "already") else 1
    print("  " + clr("Running supported games:", "white"))
    for i, (key, pid) in enumerate(running, 1):
        print("    " + clr(str(i).rjust(2), "accent") + "  " + clr(GAMES[key]["label"], "white") +
              clr("  (PID %d)" % pid, "gray"))
    ans = input("  " + clr("Select game: ", "bold")).strip()
    if not ans.isdigit() or not (1 <= int(ans) <= len(running)):
        _err("Invalid selection.")
        return 2
    res = inject_game(running[int(ans) - 1][0], interactive=interactive)
    return 0 if res in ("injected", "already") else 1


def resolve_key(arg):
    a = (arg or "").strip().lower()
    if a in GAMES:
        return a
    for key, game in GAMES.items():
        if a in game["aliases"]:
            return key
    return None


def print_menu():
    _clear_screen()
    print_logo()
    print()
    dev_txt = SERIAL or "(not connected)"
    fg_txt = "not detected"
    fg = None
    try:
        fg = parse_foreground()
    except Exception:
        pass
    if fg:
        fg_txt = "%s  (user %d)" % (fg["pkg"], fg["user"])
    stealth_txt = "on-device stealth (no server / no port)"
    try:
        legacy = [label for _pid, label in find_frida_procs() if label not in FRIDA_HIDDEN_NAMES]
        if legacy:
            stealth_txt += "  |  legacy server: " + ", ".join(sorted(set(legacy))) + " (use stop)"
    except Exception:
        pass
    print("  " + clr("DEVICE     ", "gray") + clr(dev_txt, "white"))
    print("  " + clr("FOREGROUND ", "gray") + clr(fg_txt, "cyan"))
    print("  " + clr("STEALTH    ", "gray") + clr(stealth_txt, "white"))
    print("  " + clr("HANDHELD   ", "gray") + clr("ON (left hand, next injection)" if HANDHELD_MENU else "OFF",
                                                      "green" if HANDHELD_MENU else "white"))
    print()
    running_names = set()
    try:
        running_names = {name for _user, name in _device_process_table().values()}
    except Exception:
        pass
    game_rows = []
    for i, key in enumerate(ORDER, 1):
        game = GAMES[key]
        running = game["pkg"] in running_names
        pad = " " * max(1, 22 - len(game["label"]))
        row = "%s  %s%s%s" % (clr(str(i).rjust(2), "accent"), clr(game["label"], "white"), pad,
                             clr(game["pkg"], "darkgray"))
        if running:
            row += "  " + clr(_sym("\u25cf ", "* "), "green") + clr("running", "green")
        else:
            row += "  " + clr(_sym("\u25cb ", "- "), "darkgray") + clr("not running", "darkgray")
        game_rows.append(row)
    _box("GAMES", game_rows)
    print()
    n = len(ORDER)
    tool_rows = [
        "%s  %s" % (clr(str(n + 1).rjust(2), "accent"), "Auto-detect & inject the foreground or running game"),
        "%s  %s" % (clr(str(n + 2).rjust(2), "accent"), "Inject the current foreground Unity IL2CPP app"),
        "%s  %s" % (clr(str(n + 3).rjust(2), "accent"), "Inject any package " + clr("(enter a package name)", "darkgray")),
        "%s  %s" % (clr(str(n + 4).rjust(2), "accent"), "Device process viewer " + clr("(ADB ps; no Frida server)", "darkgray")),
        "%s  %s" % (clr(str(n + 5).rjust(2), "accent"), "Device, game & stealth status"),
        "%s  %s" % (clr(str(n + 6).rjust(2), "accent"), "Show recent UniversalMenu logs"),
        "%s  %s" % (clr(str(n + 7).rjust(2), "accent"), "Clean up legacy Frida server & port forward"),
        "%s  %s" % (clr(" h", "accent"), "Toggle handheld menu for next injection " +
                   clr("(currently %s)" % ("ON left hand" if HANDHELD_MENU else "OFF"), "darkgray")),
        "%s  %s" % (clr(" 0", "accent"), "Exit"),
    ]
    _box("TOOLS", tool_rows)
    print()
    launcher = "InjectMenu.bat" if IS_WINDOWS else "./injectmenu.sh"
    print("  " + clr("CLI ", "gray") + clr("%s [fg|gt|ac|tdib|dumb|auto|current|any [package]|procs [all]|status|stop|logs [lines]|check]" % launcher, "darkgray"))
    print("  " + clr("! ", "yellow") + clr("Modding online games can get your account banned. Use private lobbies / a secondary account.", "yellow"))
    print()


def interactive_loop():
    global HANDHELD_MENU
    n = len(ORDER)
    while True:
        try:
            print_menu()
        except Exception:
            pass
        try:
            choice = input("  " + clr(_sym("\u276f ", "> "), "accent") + clr("Select option: ", "bold")).strip()
        except (EOFError, KeyboardInterrupt):
            return 0
        if choice in ("", "0"):
            return 0
        try:
            if choice.lower() in ("h", "handheld"):
                HANDHELD_MENU = not HANDHELD_MENU
                _info("Handheld menu for next injection: " +
                      (clr("ON (left hand)", "green") if HANDHELD_MENU else clr("OFF", "white")))
            elif choice.isdigit() and 1 <= int(choice) <= n:
                key = ORDER[int(choice) - 1]
                inject_game(key, interactive=True)
            elif choice == str(n + 1):
                cmd_auto(interactive=True)
            elif choice == str(n + 2):
                cmd_current(interactive=True)
            elif choice == str(n + 3):
                pkg = input("  Package name: ").strip()
                if pkg:
                    cmd_any(pkg, interactive=True)
            elif choice == str(n + 4):
                cmd_procs()
            elif choice == str(n + 5):
                cmd_status()
            elif choice == str(n + 6):
                cmd_logs(40)
            elif choice == str(n + 7):
                stop_frida_server(explicit=True)
            else:
                _warn("Unknown option: %s" % choice)
        except KeyboardInterrupt:
            print("\nCancelled.")
            return 130
        except Exception as e:
            print()
            _err(str(e))
        try:
            input("\n  " + clr("Press Enter to continue...", "gray"))
        except (EOFError, KeyboardInterrupt):
            return 0


def print_usage():
    launcher = "InjectMenu.bat" if IS_WINDOWS else "./injectmenu.sh"
    print()
    _rule("USAGE")
    print("  " + clr("%s [options]" % launcher, "white"))
    print()
    rows = [
        ("fg|gt|ac|tdib|dumb", "Deploy & inject a built-in game (launches it if needed)"),
        ("current", "Inject the app currently in the foreground (no restart)"),
        ("any [package]", "Inject the foreground app, or a specific package"),
        ("auto", "Prefer the foreground Unity IL2CPP app, else a running game"),
        ("procs [all]", "List device processes via ADB (all = include system processes)"),
        ("status", "Show foreground app, supported games and stealth engine state"),
        ("stop", "Clean up any legacy Frida server and the old ADB port forward (27043)"),
        ("logs [lines]", "Show recent UniversalMenu logcat lines (default 40)"),
        ("check", "Check Python, bundled stealth engine and Frida runtime (no device needed)"),
        ("version", "Show injector and Frida versions"),
    ]
    for cmd, desc in rows:
        print("  " + clr(cmd.ljust(20), "accent") + clr(desc, "white"))
    print()
    _info("Run with no arguments for the interactive menu.")
    _info("In the interactive menu press 'h' to toggle Handheld menu (ON by default), or set ME_HANDHELD=0 to disable.")
    _info("The stealth inject engine is unpacked once into the user cache on first use.")
    _info("Injection uses short-lived on-device attaches only: no Frida server, port or ADB forward.")


def main():
    _setup_console()
    args = [a.strip() for a in sys.argv[1:] if a.strip()]
    first = args[0].lower() if args else ""
    if first in ("help", "--help", "-h", "/?"):
        print_logo("help")
        print_usage()
        return 0
    if first in ("version", "--version", "-v"):
        print_logo()
        print("  ME universal injector " + clr("v4.9.5", "white") + "  " + clr("\u00b7", "gray") +
              "  stealth Frida " + clr(FRIDA_VERSION, "green"))
        return 0
    if first in ("check", "--check", "check-frida"):
        print_logo("runtime check")
        return cmd_check()
    try:
        pick_device()
    except Exception as e:
        print_logo()
        print()
        _err(str(e))
        return 1
    if not args:
        try:
            return interactive_loop()
        except KeyboardInterrupt:
            print("\nCancelled.")
            return 130
    print_logo()
    print()
    if first in ("status", "--status"):
        return cmd_status()
    if first in ("procs", "processes", "process", "--procs"):
        show_all = len(args) > 1 and args[1].lower() in ("all", "-a", "--all")
        return cmd_procs(show_all=show_all)
    if first in ("stop", "stop-frida", "--stop-frida"):
        stop_frida_server(explicit=True)
        return 0
    if first in ("logs", "log", "--logs"):
        return cmd_logs(args[1] if len(args) > 1 else 40)
    if first in ("auto", "--auto"):
        return cmd_auto(interactive=True)
    if first in ("current", "foreground", "--current"):
        return cmd_current(interactive=True)
    if first in ("any", "inject", "--any"):
        arg = args[1] if len(args) > 1 else None
        return cmd_any(arg, interactive=True)
    key = resolve_key(first if len(args) == 1 else " ".join(args))
    if key is None:
        _err("Unknown option: %s" % " ".join(args))
        print_usage()
        return 2
    return 0 if inject_game(key, interactive=True) in ("injected", "already") else 1


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        print("\n  " + clr("Cancelled.", "yellow"))
        sys.exit(130)
    except Exception as e:
        if os.environ.get("ME_DEBUG", "").strip().lower() in ("1", "true", "yes"):
            raise
        _err(str(e))
        sys.exit(1)

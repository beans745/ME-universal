#!/usr/bin/env python3
"""One-shot spawn-time injector for ME (Pavlov).

Run this through InjectPavlov.bat (or `python frida/pavlov_inject.py`).
It finds the headset over ADB, starts the matching frida-server on the
device if it is not already running, and then launches the existing
spawn-time harness (pavlov_test.py).

Private/offline lobbies only. The harness force-stops Pavlov first and
loads the library before Unreal creates its OpenXR session; never inject a
second copy into an already-loaded process.
"""
from __future__ import annotations

import argparse
import glob
import json
import lzma
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
PAVLOV_DIR = HERE.parent
REPO_ROOT = PAVLOV_DIR.parent
PKG = "com.vankrupt.pavlov"
DEFAULT_FRIDA_PORT = 27043
FRIDA_SERVER_DEVICE_PATH = "/data/local/tmp/fs"

if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))
import frida_bootstrap  # noqa: E402

frida = None


def get_frida():
    global frida
    if frida is None:
        frida = frida_bootstrap.load_frida(verbose=False)
    return frida


def find_adb() -> str:
    exe = "adb.exe" if os.name == "nt" else "adb"
    for cand in (
        PAVLOV_DIR / "platform-tools" / exe,
        PAVLOV_DIR / "platform-tools" / "adb",
        PAVLOV_DIR / "platform-tools-linux" / "adb",
        REPO_ROOT / "platform-tools" / exe,
        REPO_ROOT / "platform-tools" / "adb",
        REPO_ROOT / "platform-tools-linux" / "adb",
    ):
        if cand.is_file():
            return str(cand)
    found = shutil.which("adb")
    if found:
        return found
    raise RuntimeError(
        "adb not found (expected bundled pavlov-menu/platform-tools/adb.exe or adb in PATH)"
    )


def list_devices(adb: str) -> list[str]:
    r = subprocess.run([adb, "devices"], capture_output=True, text=True, timeout=20)
    devices: list[str] = []
    for line in r.stdout.splitlines()[1:]:
        parts = line.split()
        if len(parts) >= 2 and parts[1] == "device":
            devices.append(parts[0])
    return devices


def try_mdns_connect(adb: str) -> None:
    try:
        r = subprocess.run([adb, "mdns", "services"], capture_output=True, text=True, timeout=10)
    except Exception:
        return
    for line in r.stdout.splitlines():
        if "_adb._tcp" not in line:
            continue
        parts = line.split()
        addr = parts[-1] if parts else ""
        if re.fullmatch(r"\d+\.\d+\.\d+\.\d+:\d+", addr):
            print(f"Found headset over mDNS: {addr}")
            subprocess.run([adb, "connect", addr], capture_output=True, text=True, timeout=15)
            time.sleep(1.5)
            if list_devices(adb):
                return


def resolve_serial(adb: str, wanted: str | None) -> str:
    devices = list_devices(adb)
    if wanted:
        serial = wanted.strip()
        if re.fullmatch(r"\d+\.\d+\.\d+\.\d+", serial):
            serial += ":5555"
        if serial not in devices and re.fullmatch(r"\d+\.\d+\.\d+\.\d+:\d+", serial):
            print(f"Connecting to {serial} ...")
            r = subprocess.run([adb, "connect", serial], capture_output=True, text=True, timeout=20)
            msg = (r.stdout + r.stderr).strip()
            if msg:
                print("  " + msg)
            time.sleep(1.5)
            devices = list_devices(adb)
        if serial not in devices:
            raise RuntimeError(
                f"Device '{serial}' is not connected. Check Wi-Fi ADB on the headset or run 'adb devices'.\n"
                "Connected devices: " + (", ".join(devices) if devices else "(none)")
            )
        return serial

    if not devices:
        try_mdns_connect(adb)
        devices = list_devices(adb)
    if not devices:
        for ipfile in (PAVLOV_DIR / "headset_ip.txt", REPO_ROOT / "headset_ip.txt"):
            try:
                saved = ipfile.read_text(encoding="utf-8").strip()
            except OSError:
                saved = ""
            if saved:
                try:
                    return resolve_serial(adb, saved)
                except RuntimeError:
                    pass
    if not devices:
        raise RuntimeError(
            "No headset connected over ADB.\n"
            "Enable Wireless debugging / ADB on the headset, or run: InjectPavlov.bat <headset-ip>"
        )
    if len(devices) > 1:
        print(f"Multiple devices connected; using {devices[0]} (pass --serial to pick another)")
    return devices[0]


def adb_run(adb: str, serial: str, *args: str, timeout: float = 60.0, check: bool = False) -> subprocess.CompletedProcess[str]:
    r = subprocess.run([adb, "-s", serial, *args], capture_output=True, text=True, timeout=timeout)
    if check and r.returncode != 0:
        raise RuntimeError(f"adb {' '.join(args)} failed: {(r.stdout + r.stderr).strip()}")
    return r


def remote_frida_ok(port: int) -> bool:
    fr = get_frida()
    if fr is None:
        return False
    try:
        dev = fr.get_device_manager().add_remote_device(f"127.0.0.1:{port}")
        dev.enumerate_processes()
        return True
    except Exception:
        return False


def find_server_archive() -> Path | None:
    fr = get_frida()
    version = getattr(fr, "__version__", "") if fr is not None else ""
    local_dir = PAVLOV_DIR / "frida-server"
    candidates: list[Path] = []
    if version:
        candidates += [
            local_dir / f"frida-server-{version}-android-arm64.xz",
            HERE / f"frida-server-{version}-android-arm64.xz",
            REPO_ROOT / "frida-server" / f"frida-server-{version}-android-arm64.xz",
        ]
    candidates += [Path(p) for p in glob.glob(str(local_dir / "frida-server-*-android-arm64.xz"))]
    candidates += [Path(p) for p in glob.glob(str(REPO_ROOT / "frida-server" / "frida-server-*-android-arm64.xz"))]
    candidates += [Path(p) for p in glob.glob(str(HERE / "frida-server-*-android-arm64.xz"))]
    for c in candidates:
        if c.is_file():
            return c
    return None


def download_server_archive() -> Path:
    fr = get_frida()
    version = (getattr(fr, "__version__", "") if fr is not None else "") or "17.32.1"
    name = f"frida-server-{version}-android-arm64.xz"
    dest = Path(tempfile.gettempdir()) / name
    if dest.is_file() and dest.stat().st_size > 0:
        return dest
    url = f"https://github.com/frida/frida/releases/download/{version}/{name}"
    print(f"Downloading {url} ...")
    tmp = dest.with_suffix(".part")
    urllib.request.urlretrieve(url, tmp)
    tmp.replace(dest)
    return dest


def decompress_server(archive: Path) -> Path:
    cached = Path(tempfile.gettempdir()) / "me_pavlov_frida_server"
    expected = None
    try:
        manifest = json.loads((PAVLOV_DIR / "tools" / "frida_runtime.json").read_text(encoding="utf-8"))
        expected = int((manifest.get("frida_server") or {}).get("size") or 0) or None
    except (OSError, ValueError, TypeError):
        expected = None
    if (
        cached.is_file()
        and cached.stat().st_size > 0
        and (expected is None or cached.stat().st_size == expected)
    ):
        return cached
    print(f"Extracting {archive.name} ...")
    tmp = cached.with_suffix(".part")
    with lzma.open(archive, "rb") as src, open(tmp, "wb") as dst:
        shutil.copyfileobj(src, dst, length=1024 * 1024)
    tmp.replace(cached)
    return cached


def remote_file_size(adb: str, serial: str, path: str) -> int:
    r = adb_run(adb, serial, "shell", f"stat -c %s {path} 2>/dev/null || echo 0")
    out = r.stdout.strip().splitlines()
    try:
        return int(out[-1]) if out else 0
    except ValueError:
        return 0


def list_frida_server_processes(adb: str, serial: str) -> list[tuple[int, str]]:
    """Running processes that look like a frida-server (any name or path)."""
    r = adb_run(
        adb, serial, "shell",
        "ps -A -o PID,ARGS 2>/dev/null | grep -E 'frida-server|/data/local/tmp/fs( |$)' | grep -v grep",
    )
    found: list[tuple[int, str]] = []
    for line in (r.stdout or "").splitlines():
        parts = line.strip().split(None, 1)
        if len(parts) == 2 and parts[0].isdigit():
            found.append((int(parts[0]), parts[1]))
    return found


def frida_server_running(adb: str, serial: str) -> bool:
    return any(FRIDA_SERVER_DEVICE_PATH in args for _, args in list_frida_server_processes(adb, serial))


def remote_process_exe_size(adb: str, serial: str, pid: int) -> int:
    """Size of the executable a frida-server process was started from (0 = unknown)."""
    r = adb_run(adb, serial, "shell", f"su -c 'stat -L -c %s /proc/{pid}/exe 2>/dev/null'")
    out = r.stdout.strip().splitlines()
    try:
        if out and out[-1].isdigit():
            return int(out[-1])
    except ValueError:
        pass
    r = adb_run(adb, serial, "shell", f"su -c 'ls -lL /proc/{pid}/exe 2>/dev/null'")
    m = re.match(r"^[d-][rwxst-]{9}\s+\d+\s+\S+\s+\S+\s+(\d+)\s", r.stdout.strip())
    return int(m.group(1)) if m else 0


def kill_frida_servers(adb: str, serial: str, procs: list[tuple[int, str]]) -> None:
    for pid, _ in procs:
        adb_run(adb, serial, "shell", f"su -c 'kill -9 {pid} 2>/dev/null'")
    time.sleep(0.5)


def ensure_frida_server(adb: str, serial: str, port: int, restart: bool = False) -> None:
    adb_run(adb, serial, "forward", f"tcp:{port}", f"tcp:{port}", check=True)
    archive = find_server_archive() or download_server_archive()
    binary = decompress_server(archive)
    local_size = binary.stat().st_size

    procs = list_frida_server_processes(adb, serial)
    if restart:
        # Kill every frida-server we can see, plus a best-effort pattern kill for
        # a server hidden from `ps` (e.g. renamed or started under another user).
        if procs:
            kill_frida_servers(adb, serial, procs)
        adb_run(adb, serial, "shell", "su -c 'pkill -9 -f frida-server 2>/dev/null'")
        procs = []
    else:
        # A leftover frida-server from a different Frida version/path (pip,
        # Magisk, an older bundle) answers the port but can drop its agent on
        # spawn/attach ("agent connection closed unexpectedly"). Replace
        # anything that is not the bundled binary at the bundled path.
        foreign: list[tuple[int, str]] = []
        for pid, args in procs:
            size = remote_process_exe_size(adb, serial, pid)
            if FRIDA_SERVER_DEVICE_PATH not in args or (size and size != local_size):
                foreign.append((pid, args))
        if foreign:
            print("Replacing existing frida-server process(es): "
                  + ", ".join(f"pid {p}" for p, _ in foreign))
            kill_frida_servers(adb, serial, foreign)
            procs = [(p, a) for p, a in procs if all(p != f for f, _ in foreign)]
        if procs and remote_frida_ok(port):
            return
        if procs:
            # Our server is running but no longer answers; replace it.
            print("Restarting unresponsive frida-server ...")
            kill_frida_servers(adb, serial, procs)
            procs = []
        elif remote_frida_ok(port):
            # A reachable server we cannot see in ps is already serving the port.
            return

    # Give a killed server a moment to release the port.
    for _ in range(10):
        if not remote_frida_ok(port):
            break
        time.sleep(0.2)

    print("Starting frida-server on headset ...")
    if remote_file_size(adb, serial, FRIDA_SERVER_DEVICE_PATH) != local_size:
        print(f"Pushing frida-server ({local_size} bytes) to {FRIDA_SERVER_DEVICE_PATH} ...")
        adb_run(adb, serial, "push", str(binary), FRIDA_SERVER_DEVICE_PATH, timeout=180, check=True)
        chmod = adb_run(adb, serial, "shell", f"su -c 'chmod 755 {FRIDA_SERVER_DEVICE_PATH}'")
        if chmod.returncode != 0:
            raise RuntimeError(
                "Could not chmod frida-server through 'su'. Root access on the headset is required.\n"
                + (chmod.stdout + chmod.stderr).strip()
            )

    start_script = Path(tempfile.gettempdir()) / "start_fs_me.sh"
    start_script.write_text(
        "#!/system/bin/sh\n"
        f"nohup {FRIDA_SERVER_DEVICE_PATH} -l 127.0.0.1:{port} >/dev/null 2>&1 </dev/null &\n"
        'echo "fs_started=$!"\n',
        encoding="ascii",
    )
    adb_run(adb, serial, "push", str(start_script), "/data/local/tmp/start_fs_me.sh", check=True)
    r = adb_run(adb, serial, "shell", "su -c 'sh /data/local/tmp/start_fs_me.sh'")
    adb_run(adb, serial, "shell", "rm -f /data/local/tmp/start_fs_me.sh")
    if "fs_started=" not in r.stdout:
        raise RuntimeError(
            "Could not start frida-server through 'su'. Root access on the headset is required.\n"
            + (r.stdout + r.stderr).strip()
        )

    adb_run(adb, serial, "forward", f"tcp:{port}", f"tcp:{port}", check=True)
    for _ in range(30):
        if remote_frida_ok(port):
            print("frida-server is ready.")
            return
        time.sleep(0.4)
    raise RuntimeError("frida-server did not become reachable on the headset.")


def restart_frida_server(adb: str, serial: str, port: int) -> None:
    print("Restarting frida-server ...")
    ensure_frida_server(adb, serial, port, restart=True)


def main() -> int:
    ap = argparse.ArgumentParser(description="Inject ME (Pavlov) at spawn time.")
    ap.add_argument("--serial", default=None, help="ADB serial or headset IP (auto-detected when omitted)")
    ap.add_argument("--lib", default="build/libIIPavlovMenu.stripped.so", help="path to libIIPavlovMenu.so")
    ap.add_argument("--seconds", type=float, default=86400.0, help="how long to keep the menu loaded (default: 86400)")
    ap.add_argument("--port", type=int, default=DEFAULT_FRIDA_PORT, help="remote frida-server port (default: 27043)")
    ap.add_argument("--control-port", type=int, default=0, help="optional localhost HTTP control port")
    args = ap.parse_args()

    global frida
    frida = frida_bootstrap.load_frida(verbose=False)
    if frida is None:
        print("Frida runtime could not be loaded: " + (frida_bootstrap.last_error() or "unknown error"))
        print("The bundled runtime lives under tools/ (frida_runtime.json, vendor/, vendor-linux/).")
        print("Restore those files from the release zip, or install frida==17.32.1 with pip.")
        return 1

    adb = find_adb()
    serial = resolve_serial(adb, args.serial)
    print(f"Using device: {serial}")

    lib = Path(args.lib)
    if not lib.is_absolute():
        candidates = [PAVLOV_DIR / lib, Path.cwd() / lib]
        lib = next((c for c in candidates if c.is_file()), PAVLOV_DIR / lib)
    if not lib.is_file():
        print(f"Library not found: {lib}")
        print("Build it first with build.ps1 or pass --lib <path>.")
        return 1

    ensure_frida_server(adb, serial, args.port)

    cmd = [
        sys.executable,
        "-u",
        str(HERE / "pavlov_test.py"),
        "--serial",
        serial,
        "--port",
        str(args.port),
        "--lib",
        str(lib),
        "--seconds",
        str(args.seconds),
    ]
    if args.control_port:
        cmd += ["--control-port", str(args.control_port)]

    print("Injecting ME (Pavlov) at spawn ...")
    print("Keep this window open while playing. Close it or press Ctrl+C to detach.")
    print("In the headset: Y (left controller) opens the menu, right trigger clicks, right thumbstick scrolls.")
    print()
    try:
        rc = subprocess.call(cmd, cwd=str(PAVLOV_DIR))
        if rc not in (0, 130):
            # A stale/mismatched frida-server can fail the first spawn or
            # attach. Restart the bundled server once and retry the launch.
            print(f"\nLaunch failed (exit code {rc}). Restarting frida-server and retrying once ...\n")
            restart_frida_server(adb, serial, args.port)
            rc = subprocess.call(cmd, cwd=str(PAVLOV_DIR))
    except KeyboardInterrupt:
        print("\nDetaching ...")
        rc = 0
    return rc


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        print(f"\nERROR: {exc}")
        sys.exit(1)

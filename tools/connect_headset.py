#!/usr/bin/env python3
"""Auto-connect ADB to a Quest/Android headset over USB or Wi-Fi."""

import concurrent.futures
import os
import re
import shutil
import socket
import subprocess
import sys
import time

IS_WINDOWS = os.name == "nt"
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if IS_WINDOWS:
    ADB_CANDIDATES = [os.path.join(ROOT, "platform-tools", "adb.exe")]
else:
    ADB_CANDIDATES = [
        os.path.join(ROOT, "platform-tools-linux", "adb"),
        os.path.join(ROOT, "platform-tools", "adb"),
    ]
IP_FILE = os.path.join(ROOT, "headset_ip.txt")
WIRELESS_PORT = 5555
ADB = None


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


def adb(args, timeout=30):
    try:
        r = subprocess.run(
            [ADB] + list(args),
            capture_output=True,
            text=True,
            errors="ignore",
            timeout=timeout,
        )
    except FileNotFoundError:
        return 127, "adb not found"
    except subprocess.TimeoutExpired:
        return 124, "adb command timed out"
    return r.returncode, (r.stdout or "") + (r.stderr or "")


def parse_devices():
    rc, out = adb(["devices", "-l"])
    devices = []
    for line in out.splitlines():
        line = line.strip()
        if not line or line.startswith("List of devices") or line.startswith("*"):
            continue
        parts = line.split()
        if len(parts) < 2:
            continue
        if parts[1] not in ("device", "unauthorized", "offline", "authorizing", "recovery"):
            continue
        model = ""
        m = re.search(r"\bmodel:(\S+)", line)
        if m:
            model = m.group(1)
        devices.append({"serial": parts[0], "state": parts[1], "model": model})
    return devices


def describe_device(serial):
    rc, out = adb(
        ["-s", serial, "shell",
         "getprop ro.product.model; getprop ro.build.version.release; getprop ro.product.cpu.abi"],
        timeout=15,
    )
    vals = [v.strip() for v in out.splitlines() if v.strip()]
    model = vals[0] if len(vals) > 0 else "unknown model"
    release = vals[1] if len(vals) > 1 else "?"
    abi = vals[2] if len(vals) > 2 else "?"
    rc2, root_out = adb(["-s", serial, "shell", "su -c id"], timeout=10)
    root = "yes" if "uid=0" in root_out else "no"
    return "%s | Android %s | %s | root: %s" % (model, release, abi, root)


def normalize_addr(addr):
    addr = (addr or "").strip()
    if not addr:
        return ""
    addr = re.sub(r"^(?:adb://|tcp://)", "", addr, flags=re.I)
    if ":" not in addr:
        addr += ":%d" % WIRELESS_PORT
    return addr


def is_valid_addr(addr):
    m = re.match(r"^([A-Za-z0-9_.-]+):(\d{1,5})$", addr)
    return bool(m) and 1 <= int(m.group(2)) <= 65535


def load_saved_ips():
    ips = []
    if os.path.isfile(IP_FILE):
        try:
            with open(IP_FILE, "r", encoding="utf-8", errors="ignore") as f:
                for line in f:
                    line = line.strip()
                    if line and not line.startswith("#"):
                        ips.append(line)
        except OSError:
            pass
    return ips


def save_ip(addr):
    try:
        with open(IP_FILE, "w", encoding="utf-8", newline="\n") as f:
            f.write(addr + "\n")
    except OSError:
        pass


def mdns_candidates():
    found = []
    rc, out = adb(["mdns", "services"], timeout=10)
    for line in out.splitlines():
        if "_adb" not in line:
            continue
        for tok in line.split():
            m = re.match(r"^(\d{1,3}(?:\.\d{1,3}){3}):(\d{1,5})$", tok)
            if m:
                found.append(tok)
    return found


def local_ipv4():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("8.8.8.8", 80))
        return s.getsockname()[0]
    except OSError:
        return None
    finally:
        s.close()


def probe_port(ip, port, timeout=0.35):
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    s.settimeout(timeout)
    try:
        if s.connect_ex((ip, port)) == 0:
            return ip
    except OSError:
        pass
    finally:
        s.close()
    return None


def scan_lan(port=WIRELESS_PORT):
    ip = local_ipv4()
    if not ip or ip.startswith("127."):
        return []
    prefix = ".".join(ip.split(".")[:3])
    hosts = ["%s.%d" % (prefix, i) for i in range(1, 255) if "%s.%d" % (prefix, i) != ip]
    hits = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=64) as ex:
        futures = [ex.submit(probe_port, h, port) for h in hosts]
        for fut in concurrent.futures.as_completed(futures):
            try:
                r = fut.result()
            except Exception:
                r = None
            if r:
                hits.append(r)
    return hits


def try_connect(addr):
    addr = normalize_addr(addr)
    if not is_valid_addr(addr):
        return None
    rc, out = adb(["connect", addr], timeout=20)
    time.sleep(0.4)
    for d in parse_devices():
        if d["serial"] == addr and d["state"] == "device":
            return addr
    return None


def finish(serial, model=""):
    print("")
    print("ADB connected: %s" % serial)
    try:
        print("Device: %s" % describe_device(serial))
    except Exception:
        pass
    print("Next: run InjectMenu.bat (Windows) or ./injectmenu.sh (Linux).")
    return 0


def main():
    global ADB
    args = [a.strip() for a in sys.argv[1:] if a.strip()]
    if any(a in ("help", "--help", "-h", "/?") for a in args):
        print("Usage: ConnectHeadset.bat [headset_ip[:port]] [--no-scan]")
        print("  Tries USB first, then saved IP (headset_ip.txt), mDNS discovery,")
        print("  a quick local-network scan for wireless ADB (port 5555), and")
        print("  finally asks for the headset IP.")
        print("  On Wi-Fi, wireless ADB must already be enabled on the headset")
        print("  (e.g. over USB: adb tcpip 5555).")
        return 0
    no_scan = "--no-scan" in args
    user_candidates = [a for a in args if not a.startswith("-")]

    try:
        ADB = find_adb()
    except Exception as e:
        print("ERROR: %s" % e)
        return 1
    adb(["start-server"], timeout=30)

    # 1. USB / already connected
    devices = parse_devices()
    good = [d for d in devices if d["state"] == "device"]
    if good:
        for d in good:
            print("Already connected: %s%s" % (d["serial"], (" (%s)" % d["model"]) if d["model"] else ""))
        return finish(good[0]["serial"])

    unauthorized = [d for d in devices if d["state"] == "unauthorized"]
    offline = [d for d in devices if d["state"] == "offline"]
    if offline:
        print("Reconnecting offline device(s)...")
        for d in offline:
            adb(["reconnect", d["serial"]], timeout=15)
        time.sleep(1.0)
        devices = parse_devices()
        good = [d for d in devices if d["state"] == "device"]
        if good:
            return finish(good[0]["serial"])
        unauthorized = [d for d in devices if d["state"] == "unauthorized"]

    if unauthorized:
        print("Headset found over USB, but USB debugging is not authorized yet.")
        print("Put on the headset and tap 'Allow' on the USB debugging prompt...")
        deadline = time.time() + 12.0
        while time.time() < deadline:
            time.sleep(1.0)
            devices = parse_devices()
            good = [d for d in devices if d["state"] == "device"]
            if good:
                return finish(good[0]["serial"])
            unauthorized = [d for d in devices if d["state"] == "unauthorized"]
            if not unauthorized:
                break
        if unauthorized:
            print("Still unauthorized. Accept the prompt in the headset, then run this again.")

    # 2. Explicit CLI address, saved IP, mDNS, then LAN scan
    candidates = []
    for addr in user_candidates + load_saved_ips():
        a = normalize_addr(addr)
        if a and a not in candidates and is_valid_addr(a):
            candidates.append(a)

    for c in mdns_candidates():
        if c not in candidates:
            candidates.append(c)

    for addr in candidates:
        print("Trying %s..." % addr)
        if try_connect(addr):
            save_ip(addr)
            return finish(addr)

    if not no_scan:
        print("Scanning local network for wireless ADB (port %d)..." % WIRELESS_PORT)
        for ip in scan_lan():
            addr = "%s:%d" % (ip, WIRELESS_PORT)
            if addr in candidates:
                continue
            print("Found device at %s, connecting..." % addr)
            if try_connect(addr):
                save_ip(addr)
                return finish(addr)

    # 3. Ask the user as a last resort
    if sys.stdin and sys.stdin.isatty():
        try:
            answer = input("Enter headset IP (e.g. 192.168.1.50 or 10.0.0.49:5555), or Enter to skip: ").strip()
        except (EOFError, KeyboardInterrupt):
            answer = ""
        if answer:
            addr = normalize_addr(answer)
            print("Trying %s..." % addr)
            if try_connect(addr):
                save_ip(addr)
                return finish(addr)
            print("Could not connect to %s." % addr)

    print("")
    print("No headset found.")
    print("USB:   plug in a data-capable cable, enable Developer Mode + USB debugging,")
    print("       then accept the 'Allow USB debugging' prompt in the headset.")
    print("Wi-Fi: wireless ADB must be enabled on the headset at least once")
    print("       (connect USB, run: platform-tools\\adb.exe tcpip 5555),")
    print("       and the PC and headset must be on the same network.")
    print("You can also pass the IP directly: ConnectHeadset.bat 10.0.0.49:5555")
    return 1


if __name__ == "__main__":
    sys.exit(main())

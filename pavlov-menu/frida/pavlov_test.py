#!/usr/bin/env python3
"""Spawn Pavlov under Frida with the II OpenXR overlay library.

Examples:
  python pavlov_test.py --seconds 20
  python pavlov_test.py --control-port 8765 --seconds 300
"""
from __future__ import annotations

import argparse
import json
import os
import queue
import re
import shutil
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

ROOT = Path(__file__).resolve().parent
PAVLOV_DIR = ROOT.parent
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))
import frida_bootstrap  # noqa: E402

frida = None

PKG = "com.vankrupt.pavlov"
SERIAL = "10.0.0.49:5555"


def find_adb() -> str:
    exe = "adb.exe" if os.name == "nt" else "adb"
    for cand in (
        PAVLOV_DIR / "platform-tools" / exe,
        PAVLOV_DIR / "platform-tools" / "adb",
        PAVLOV_DIR / "platform-tools-linux" / "adb",
        PAVLOV_DIR.parent / "platform-tools" / exe,
        PAVLOV_DIR.parent / "platform-tools" / "adb",
        PAVLOV_DIR.parent / "platform-tools-linux" / "adb",
    ):
        if cand.is_file():
            return str(cand)
    found = shutil.which("adb")
    if found:
        return found
    raise RuntimeError(
        "adb not found (expected bundled pavlov-menu/platform-tools/adb.exe or adb in PATH)"
    )


ADB = find_adb()
GAME_COMPONENT = f"{PKG}/com.epicgames.unreal.GameActivity"


def adb(*args: str, timeout: float = 20.0) -> subprocess.CompletedProcess[str]:
    return subprocess.run([ADB, "-s", SERIAL, *args], capture_output=True, text=True, timeout=timeout)


def android_users_for_package() -> list[int]:
    """Android user ids that can run Pavlov, most likely first.

    Pavlov is often installed only for the headset's secondary user (user 10),
    not for user 0. Frida's spawn cannot see per-user-only apps, so the
    Activity Manager fallback must start the right user, and only that user.
    """
    candidates: list[int] = []

    def add(user: int | None) -> None:
        if user is not None and user >= 0 and user not in candidates:
            candidates.append(user)

    # The appId in the package's UID encodes the Android user: 1010223 -> 10.
    try:
        r = adb("shell", "dumpsys", "package", PKG)
        m = re.search(r"\buserId=(\d+)", r.stdout or "")
        if m:
            add(int(m.group(1)) // 100000)
    except Exception:  # noqa: BLE001
        pass
    # Any user reported by the package manager as having Pavlov installed.
    try:
        r = adb("shell", "pm", "list", "users")
        for m in re.finditer(r"UserInfo\{(\d+):", r.stdout or ""):
            user = int(m.group(1))
            try:
                pr = adb("shell", "pm", "list", "packages", "--user", str(user), PKG)
                if PKG in (pr.stdout or ""):
                    add(user)
            except Exception:  # noqa: BLE001
                pass
    except Exception:  # noqa: BLE001
        pass
    # Current foreground Android user, then the Quest secondary/primary users.
    try:
        r = adb("shell", "am", "get-current-user")
        m = re.search(r"\b(\d+)\b", r.stdout or "")
        if m:
            add(int(m.group(1)))
    except Exception:  # noqa: BLE001
        pass
    add(10)
    add(0)
    return candidates


class Runner:
    def __init__(self, args: argparse.Namespace) -> None:
        self.args = args
        self.logs: list[dict] = []
        self.lock = threading.Lock()
        self.script = None
        self.rpc_lock = threading.Lock()
        self.stopping = threading.Event()
        self.done = threading.Event()
        self.lib_ready = threading.Event()
        self.dev = None
        self.sess = None
        self.pid = None
        self.launched_via_am = False
        self.logfile = None

    def add_log(self, kind: str, text: str, echo: bool = True) -> None:
        rec = {"ts": round(time.time(), 3), "kind": kind, "text": text}
        with self.lock:
            self.logs.append(rec)
            if self.logfile:
                self.logfile.write(json.dumps(rec, ensure_ascii=False) + "\n")
                self.logfile.flush()
        if echo:
            print(f"[{kind}] {text}", flush=True)

    def on_message(self, message, data) -> None:
        if message.get("type") == "error":
            self.add_log("js-error", f"{message.get('description')} | {message.get('stack', '')[:1500]}")
            return
        payload = message.get("payload")
        if isinstance(payload, dict):
            t = payload.get("t")
            if t == "log":
                self.add_log("log", str(payload.get("m", "")))
            elif t == "dbg":
                self.add_log("dbg", str(payload.get("m", "")))
            elif t == "lib-ready":
                self.add_log("lib-ready", f"ok={payload.get('ok')}")
                if payload.get("ok"):
                    self.lib_ready.set()
                else:
                    self.done.set()
        else:
            self.add_log("msg", str(payload))

    def on_detached(self, reason, crash=None) -> None:
        self.add_log("detached", f"{reason} {crash or ''}")
        self.done.set()

    def rpc(self, name: str, *args):
        with self.rpc_lock:
            if not self.script:
                return None
            fn = getattr(self.script.exports_sync, name)
            return fn(*args)

    def logcat_thread(self) -> None:
        try:
            proc = subprocess.Popen(
                [ADB, "-s", SERIAL, "logcat", "-v", "time", "-s", "IIPavlovMenu:*"],
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                text=True,
                bufsize=1,
            )
            assert proc.stdout is not None
            for line in proc.stdout:
                if self.stopping.is_set():
                    break
                line = line.rstrip()
                if line:
                    self.add_log("logcat", line)
            proc.terminate()
        except Exception as exc:  # noqa: BLE001
            self.add_log("logcat-err", str(exc))

    def _wait_for_pid(self, timeout: float = 8.0) -> int | None:
        t0 = time.time()
        while time.time() - t0 < timeout:
            try:
                procs = [p for p in self.dev.enumerate_processes() if p.name == PKG]
            except Exception:  # noqa: BLE001
                procs = []
            if procs:
                return procs[0].pid
            try:
                r = adb("shell", "pidof", PKG, timeout=5)
                m = re.search(r"\b(\d+)\b", r.stdout or "")
                if m:
                    return int(m.group(1))
            except Exception:  # noqa: BLE001
                pass
            time.sleep(0.03)
        return None

    def _attach(self, pid: int, attempts: int = 4):
        last: Exception | None = None
        for i in range(attempts):
            try:
                return self.dev.attach(pid, persist_timeout=300)
            except Exception as exc:  # noqa: BLE001
                last = exc
                self.add_log("info", f"attach pid={pid} attempt {i + 1}/{attempts} failed: {exc}")
                time.sleep(0.35)
        assert last is not None
        raise last

    def _log_attach_diagnostics(self) -> None:
        """Log the tail of crash/agent lines so an attach failure is actionable."""
        try:
            r = adb("shell", "logcat", "-d", "-t", "150", "*:E")
            pat = re.compile(r"frida|SIGSEGV|SIGABRT|SIGBUS|DEBUG|vankrupt|pavlov|lowmemorykiller", re.I)
            lines = [l.strip() for l in (r.stdout or "").splitlines() if pat.search(l)]
            for line in lines[-12:]:
                self.add_log("diag", line[:220])
        except Exception:  # noqa: BLE001
            pass

    def _discard_spawn(self) -> None:
        if self.pid:
            try:
                self.dev.kill(self.pid)
            except Exception:  # noqa: BLE001
                pass
        try:
            adb("shell", "am", "force-stop", PKG)
        except Exception:  # noqa: BLE001
            pass
        time.sleep(0.5)

    def _launch_via_am(self) -> int | None:
        for user in android_users_for_package():
            r = adb("shell", "am", "start", "--user", str(user), "-n", GAME_COMPONENT)
            out = (r.stdout + " " + r.stderr).strip()
            self.add_log("info", f"am start --user {user} rc={r.returncode} {out[:200]}")
            if "Error" in out:
                continue
            t0 = time.time()
            pid = self._wait_for_pid(8.0)
            if pid is not None:
                self.add_log("info", f"launched pid={pid} (user {user}) after {int((time.time() - t0) * 1000)} ms")
                time.sleep(0.05)
                return pid
            self.add_log("info", f"Pavlov did not appear after am start --user {user}")
        return None

    def start(self) -> bool:
        args = self.args
        if args.logfile:
            Path(args.logfile).parent.mkdir(parents=True, exist_ok=True)
            self.logfile = open(args.logfile, "a", encoding="utf-8")
            self.logfile.write(f"--- run {time.strftime('%Y-%m-%d %H:%M:%S')} ---\n")
        if args.stop_first:
            r = adb("shell", "am", "force-stop", PKG)
            self.add_log("adb", f"force-stop rc={r.returncode} {r.stderr.strip()}")
            time.sleep(0.6)

        # `adb shell` cannot traverse app-private data dirs (0700), so
        # readlink usually fails. The Frida script resolves the real per-user
        # path in-process from its UID and falls back to this path.
        data_dir = adb("shell", "readlink -f /data/data/%s/files" % PKG).stdout.strip()
        if not data_dir or not data_dir.startswith("/data/"):
            data_dir = "/data/user/10/%s/files" % PKG
        app_lib = f"{data_dir}/libIIPavlovMenu.so"
        self.add_log("info", f"app lib fallback: {app_lib} (per-user path resolved in-process)")

        self.dev = frida.get_device_manager().add_remote_device(f"127.0.0.1:{args.port}")
        launched_via_am = False
        self.sess = None
        spawn_error = ""
        try:
            self.pid = self.dev.spawn([PKG])
            self.add_log("info", f"spawned pid={self.pid}")
        except Exception as exc:  # noqa: BLE001
            # Usually InvalidArgumentError when Pavlov is installed only for a
            # secondary headset user: frida's app lookup cannot see it. Some
            # headset/Frida combinations also fail spawn transport outright.
            spawn_error = str(exc)
            self.add_log("info", f"frida spawn unavailable ({exc}); launching via am start")
            self.pid = None
        else:
            try:
                self.sess = self._attach(self.pid)
            except Exception as exc:  # noqa: BLE001
                # e.g. TransportError: agent connection closed unexpectedly.
                # The spawned process can crash or lose its agent on some
                # headset/Frida builds; discard it and start cleanly instead.
                spawn_error = str(exc)
                self.add_log("info", f"frida spawn attach failed ({exc}); restarting via am start")
                self._log_attach_diagnostics()
                self._discard_spawn()
                self.pid = None
                self.sess = None

        if self.sess is None:
            pid = self._launch_via_am()
            if pid is None:
                self.add_log("err", "Pavlov process did not start (am start failed for all users)")
                return False
            self.pid = pid
            launched_via_am = True
            try:
                self.sess = self._attach(self.pid)
            except Exception as exc:  # noqa: BLE001
                self.add_log("err", f"could not attach to Pavlov pid={pid}: {exc}")
                self._log_attach_diagnostics()
                self.add_log("err", "frida-server may be unhealthy; restart it and try again")
                return False
        self.sess.on("detached", self.on_detached)
        self.launched_via_am = launched_via_am

        lib_path = Path(args.lib)
        if not lib_path.is_absolute():
            candidates = [Path.cwd() / lib_path, ROOT.parent / lib_path, ROOT / lib_path]
            lib_path = next((c for c in candidates if c.is_file()), ROOT.parent / lib_path)
        lib_bytes = lib_path.read_bytes()
        self.add_log("info", f"lib {lib_path.name} {len(lib_bytes)} bytes")
        js = (ROOT / "pavlov_spawn.js").read_text(encoding="utf-8").replace("__LIB_PATH__", app_lib)
        self.script = self.sess.create_script(js)
        self.script.on("message", self.on_message)
        self.script.load()
        # Frida 17 sends ArrayBuffer for binary data.
        if hasattr(self.script, "post"):
            self.script.post({"type": "lib"}, data=lib_bytes)

        t0 = time.time()
        while time.time() - t0 < 8.0 and not self.lib_ready.is_set() and not self.done.is_set():
            time.sleep(0.05)
        self.add_log("info", f"lib_ready={self.lib_ready.is_set()}")
        if not self.lib_ready.is_set():
            return False

        if args.logcat:
            threading.Thread(target=self.logcat_thread, daemon=True).start()

        if not launched_via_am:
            self.dev.resume(self.pid)
            self.add_log("info", "resumed")
        else:
            self.add_log("info", "already running (am start attach)")
        return True

    def shutdown(self) -> None:
        if self.stopping.is_set():
            return
        self.stopping.set()
        try:
            if self.script and self.sess and not self.done.is_set():
                self.rpc("stop")
        except Exception:  # noqa: BLE001
            pass
        try:
            if self.sess:
                self.sess.detach()
        except Exception:  # noqa: BLE001
            pass
        try:
            if self.logfile:
                self.logfile.close()
        except Exception:  # noqa: BLE001
            pass

    def serve_control(self, port: int) -> None:
        runner = self

        class Handler(BaseHTTPRequestHandler):
            def log_message(self, fmt, *a):  # noqa: A003
                return

            def reply(self, obj, code: int = 200) -> None:
                body = json.dumps(obj, ensure_ascii=False).encode("utf-8")
                self.send_response(code)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def do_GET(self):  # noqa: N802
                u = urlparse(self.path)
                q = parse_qs(u.query)
                try:
                    if u.path == "/state":
                        try:
                            st = runner.rpc("state")
                        except Exception as exc:  # noqa: BLE001
                            st = {"rpcError": str(exc)}
                        with runner.lock:
                            tail = runner.logs[-int(q.get("tail", ["30"])[0]):]
                        self.reply({"state": st, "logs": tail})
                    elif u.path == "/debug":
                        self.reply({"debug": runner.rpc("debug")})
                    elif u.path == "/toggle":
                        self.reply({"visible": runner.rpc("toggle")})
                    elif u.path == "/show":
                        v = 1 if q.get("on", ["1"])[0] not in ("0", "false", "") else 0
                        self.reply({"visible": runner.rpc("show", v)})
                    elif u.path == "/click":
                        x = int(q.get("x", ["800"])[0])
                        y = int(q.get("y", ["480"])[0])
                        down = 1 if q.get("down", ["1"])[0] not in ("0", "false") else 0
                        self.reply({"ok": runner.rpc("click", x, y, down)})
                    elif u.path == "/logs":
                        since = int(q.get("since", ["0"])[0])
                        with runner.lock:
                            self.reply({"logs": runner.logs[since:], "next": len(runner.logs)})
                    elif u.path == "/quit":
                        self.reply({"bye": True})
                        threading.Thread(target=lambda: (runner.shutdown(), self.server.shutdown()), daemon=True).start()
                    else:
                        self.reply({"error": "unknown"}, 404)
                except Exception as exc:  # noqa: BLE001
                    self.reply({"error": str(exc)}, 500)

        srv = ThreadingHTTPServer(("127.0.0.1", port), Handler)
        self.add_log("info", f"control server on http://127.0.0.1:{port} pid={self.pid}")
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        return srv


def main() -> int:
    global SERIAL, frida
    frida = frida_bootstrap.load_frida(verbose=False)
    if frida is None:
        print("Frida runtime could not be loaded: " + (frida_bootstrap.last_error() or "unknown error"))
        print("The bundled runtime lives under tools/ (frida_runtime.json, vendor/, vendor-linux/).")
        print("Restore those files from the release zip, or install frida==17.32.1 with pip.")
        return 1
    ap = argparse.ArgumentParser()
    ap.add_argument("--seconds", type=float, default=20.0)
    ap.add_argument("--serial", default=SERIAL, help="ADB device serial (default: %(default)s)")
    ap.add_argument("--port", type=int, default=27043)
    ap.add_argument("--control-port", type=int, default=0)
    ap.add_argument("--lib", default="build/libIIPavlovMenu.stripped.so")
    ap.add_argument("--logfile", default="logs/live.log")
    ap.add_argument("--logcat", action="store_true")
    ap.add_argument("--stop-first", action="store_true", default=True)
    ap.add_argument("--no-stop", dest="stop_first", action="store_false")
    ap.add_argument("--no-resume", action="store_true")
    args = ap.parse_args()
    if args.serial:
        SERIAL = args.serial

    runner = Runner(args)
    if not runner.start():
        runner.shutdown()
        return 2
    if args.no_resume:
        runner.add_log("info", "spawn paused (--no-resume)")
        time.sleep(args.seconds)
        runner.shutdown()
        return 0
    srv = runner.serve_control(args.control_port) if args.control_port else None
    t0 = time.time()
    next_push = t0
    try:
        while not runner.done.is_set():
            now = time.time()
            if srv is None and now - t0 >= args.seconds:
                break
            if now >= next_push:
                try:
                    st = runner.rpc("state")
                    if st:
                        dbg = st.get("debug", "")
                        self_line = (f"STATE libReady={st.get('libReady')} bound={st.get('bound')} "
                                     f"xrHooked={st.get('xrHooked')} vkHooked={st.get('vkHooked')} "
                                     f"visible={st.get('visible')} | {dbg}")
                        # Suppress duplicate states.
                        if not runner.logs or self_line not in runner.logs[-1].get("text", ""):
                            runner.add_log("state", self_line)
                except Exception as exc:  # noqa: BLE001
                    runner.add_log("state-err", str(exc)[:300])
                next_push = now + (1.0 if srv else 0.5)
            if srv is not None:
                runner.stopping.wait(0.1)
            else:
                time.sleep(0.05)
    finally:
        runner.shutdown()
    return 0


if __name__ == "__main__":
    sys.exit(main())

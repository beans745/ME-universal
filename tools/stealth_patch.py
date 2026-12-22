#!/usr/bin/env python3
"""Patch Frida 17.32.1 arm64 frida-inject for in-target stealth.

The arm64 frida-inject binary embeds the 64-bit Frida agent as a compressed
resource.  In-place string replacements of equal-or-shorter length preserve all
offsets (including the agent's embedded ELF and the API-level cache patch
offsets used by the injectors), while changing:

  * the in-target memfd / resource names from frida-agent* to libart-jit*
  * the raw agent SONAME from libfrida-agent-raw.so to libart-jit-raw.so
  * Frida's GLib/Gum thread names (gum-js-loop, gmain, gdbus, pool-spawner,
    pool-%d) to generic worker names

Usage:
  python tools/stealth_patch.py ORIGINAL_FRIDA_INJECT OUTPUT_FRIDA_INJECT
"""

import hashlib
import os
import sys

# (old, new) must be exact NUL-terminated strings and len(new) <= len(old).
REPLACEMENTS = [
    # Agent memfd / resource lookup names seen in /proc/<pid>/maps and on disk.
    (b"frida-agent-<arch>.so", b"libart-jit-<arch>.so"),
    (b"frida-agent-64.so", b"libart-jit-64.so"),
    (b"frida-agent-32.so", b"libart-jit-32.so"),
    (b"frida-agent-arm.so", b"libart-jit-arm.so"),
    (b"frida-agent-arm64.so", b"libart-jit-arm64.so"),
    (b"frida-agent.so", b"libart-jit.so"),
    (b"libfrida-agent-raw.so", b"libart-jit-raw.so"),
    (b"frida-agent-container", b"media.extractor"),
    # GLib / Gum thread names observed inside the attached target.
    (b"gum-js-loop", b"JobWorker"),
    (b"gmain", b"audio"),
    (b"gdbus", b"codec"),
    (b"pool-spawner", b"UnityWorker"),
    (b"pool-%d", b"Work-%d"),
]


def patch_bytes(data):
    buf = bytearray(data)
    counts = {}
    for old, new in REPLACEMENTS:
        if len(new) > len(old):
            raise ValueError("replacement longer than original: %r -> %r" % (old, new))
        needle = b"\x00" + old + b"\x00"
        repl = b"\x00" + new + (b"\x00" * (len(old) - len(new) + 1))
        start = 0
        n = 0
        while True:
            i = buf.find(needle, start)
            if i < 0:
                break
            buf[i:i + len(needle)] = repl
            n += 1
            start = i + len(needle)
        if n == 0:
            raise ValueError("expected NUL-terminated string not found: %r" % old)
        counts[old.decode("ascii")] = n
    out = bytes(buf)
    # Make sure every exact NUL-terminated original name is gone.  Shorter
    # substrings inside unrelated symbols are intentionally left untouched.
    for old, _new in REPLACEMENTS:
        if (b"\x00" + old + b"\x00") in out:
            raise AssertionError("original string still present: %r" % old)
    return out, counts


def main(argv):
    if len(argv) != 3:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    src, dst = argv[1], argv[2]
    with open(src, "rb") as f:
        data = f.read()
    out, counts = patch_bytes(data)
    if len(out) != len(data):
        raise AssertionError("patch changed binary size")
    tmp = dst + ".tmp"
    with open(tmp, "wb") as f:
        f.write(out)
    os.replace(tmp, dst)
    print("patched:", dst)
    print("size  :", len(out))
    print("md5   :", hashlib.md5(out).hexdigest())
    print("sha256:", hashlib.sha256(out).hexdigest())
    for name, n in counts.items():
        print("  %-24s %d" % (name, n))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

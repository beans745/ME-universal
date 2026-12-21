#!/usr/bin/env bash
# ME universal Menu - auto-connect to the headset over USB or Wi-Fi (Linux).
set -u
cd "$(dirname "$0")" || exit 1

if command -v python3 >/dev/null 2>&1; then
    PY=python3
elif command -v python >/dev/null 2>&1; then
    PY=python
else
    echo "Python 3 was not found in PATH."
    echo "Install Python 3.7+ and make sure 'python3' works from a terminal."
    exit 1
fi

if [ -f platform-tools-linux/adb ]; then
    chmod +x platform-tools-linux/adb 2>/dev/null || true
fi

"$PY" tools/connect_headset.py "$@"
RC=$?
echo
if [ "$RC" -eq 0 ]; then
    echo "Finished."
else
    echo "Finished with error code $RC."
fi
exit "$RC"

#!/usr/bin/env bash
# ME universal Menu launcher for Linux.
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

# A zip copy may lose the executable bit on the bundled ADB binary.
if [ -f platform-tools-linux/adb ]; then
    chmod +x platform-tools-linux/adb 2>/dev/null || true
fi

# Check for a usable Frida runtime (bundled compressed runtime or system
# package). --check also unpacks the bundled .xz archive on first use.
if ! "$PY" tools/universal_injector.py --check >/dev/null 2>&1
then
    echo "Frida runtime failed to load."
    echo "The bundled tools/vendor-linux is for x86_64 Python 3.7+; system Frida can be used instead."
    "$PY" tools/universal_injector.py --check 2>&1 || true
    echo "Reinstall it with:"
    echo "  $PY -m pip install frida==17.32.1 typing_extensions"
    echo "Or extract the full ME universal.zip, not only the small update zip."
    exit 1
fi

"$PY" tools/universal_injector.py "$@"
RC=$?
echo
if [ "$RC" -eq 0 ]; then
    echo "Finished."
else
    echo "Finished with error code $RC."
fi
exit "$RC"

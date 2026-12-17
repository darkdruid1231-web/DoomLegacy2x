#!/bin/sh
# The -tracedemo flag is parsed at startup, before the IWAD check, and stays
# silent when it is absent. No map is loaded: a missing -iwad exits as soon as
# the flag has been recorded.
# usage: run_trace_flag_test.sh <doomlegacy>
BIN=$(readlink -f "$1")
[ -n "$BIN" ] && [ -x "$BIN" ] || { echo "skipped: doomlegacy binary"; exit 77; }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
cd "$T" || exit 1

# Disabled: naming a file without a window must not create it.
"$BIN" -headless -nosound -tracefile "$T/off.txt" -iwad "$T/missing.wad" >/dev/null 2>&1 || true
if [ -f "$T/off.txt" ]; then
    echo "FAIL: trace file created while disabled"
    exit 1
fi

"$BIN" -headless -nosound -tracedemo 4:9 -tracefile "$T/trace.txt" -tracemonsters -iwad "$T/missing.wad" >/dev/null 2>&1 || true
HEAD=$(head -n 1 "$T/trace.txt" 2>/dev/null || true)
echo "$HEAD" | grep -q '# parity-trace 4:9 monsters=1' || {
    echo "FAIL: trace header '$HEAD'"
    exit 1
}

# Environment switches, same window language as the 1x DL_* dump vars.
env DL_TRACEDDEMO=2:3 DL_TRACEFILE="$T/env.txt" DL_TRACEMONSTERS=1 \
    "$BIN" -headless -nosound -iwad "$T/missing.wad" >/dev/null 2>&1 || true
HEAD=$(head -n 1 "$T/env.txt" 2>/dev/null || true)
echo "$HEAD" | grep -q '# parity-trace 2:3 monsters=1' || {
    echo "FAIL: env trace header '$HEAD'"
    exit 1
}

echo "trace flag ok"

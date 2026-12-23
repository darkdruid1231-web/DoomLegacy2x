#!/bin/bash
# -addbottic N must queue "addbot" once the map is running. A leftover debug guard
# used to skip that call unless HX_MV was set. Needs DOOM1.WAD and legacy.wad; no 1.x binary.
# usage: run_addbottic_test.sh <DOOM1.WAD> <2x dir>
IWAD=$(readlink -f "$1" 2>/dev/null)
D2=$(readlink -f "$2" 2>/dev/null)
[ -f "$IWAD" ] && [ -x "$D2/doomlegacy" ] && [ -f "$D2/legacy.wad" ] || {
    echo "skipped: no IWAD or binary"
    exit 77
}
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
( cd "$W" && timeout 30 "$D2/doomlegacy" -headless -maxtics 12 -statedump s.txt -addbottic 5 \
    -iwad "$IWAD" -file "$D2/legacy.wad" -nosound -warp 1 >/dev/null 2>&1 || true )
python3 - "$W/s.txt" <<'PY'
import sys
path = sys.argv[1]
players = {}
cur = None
try:
    lines = open(path)
except OSError:
    print("FAIL: no state dump")
    sys.exit(1)
for ln in lines:
    p = ln.split()
    if not p:
        continue
    if p[0] == "T":
        cur = int(p[1])
        players[cur] = 0
    elif p[0] == "M" and cur is not None and p[1] == "1":
        players[cur] += 1
if players.get(4, 0) != 1:
    print("FAIL: expected one player before -addbottic, got", players.get(4))
    sys.exit(1)
if players.get(12, 0) < 2:
    print("FAIL: -addbottic did not add a bot; players at tic 12 =", players.get(12))
    sys.exit(1)
print("addbottic added a bot")
PY

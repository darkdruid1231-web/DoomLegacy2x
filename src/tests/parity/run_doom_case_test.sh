#!/bin/bash
# Doom cases the shareware demos do not cover: thinker order when a monster is listed
# before the player start, and crusher blood on a version 109 demo.
# usage: run_doom_case_test.sh <order-sp|order-coop|crush> <DOOM1.WAD> <2x dir>
# Needs DL_1X_DIR (1.48.18 with the state-dump hook) and a display for 1.x.
CASE=$1
IWAD=$(readlink -f "$2" 2>/dev/null)
D2=$(readlink -f "$3" 2>/dev/null)
[ -n "$DL_1X_DIR" ] && [ -x "$DL_1X_DIR/doomlegacy" ] && [ -f "$IWAD" ] && [ -x "$D2/doomlegacy" ] && [ -f "$D2/legacy.wad" ] || {
    echo "skipped: set DL_1X_DIR and provide DOOM1.WAD"
    exit 77
}
: "${DISPLAY:=:1}"
export DISPLAY
HERE=$(cd "$(dirname "$0")" && pwd)
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT

python3 - "$CASE" "$W/casedemo.lmp" <<'PY'
import sys
case, path = sys.argv[1], sys.argv[2]
if case == "order-sp":
    players, tics, fwd, kind = [0], 50, 25, "order"
elif case == "order-coop":
    players, tics, fwd, kind = [0, 1], 50, 25, "order"
elif case == "crush":
    players, tics, fwd, kind = [0], 41, -20, "crush"
else:
    raise SystemExit("unknown case")
hdr = bytes([109, 2, 1, 1, 0, 0, 0, 0, 0]) + bytes(1 if i in players else 0 for i in range(4))
tic = bytes([fwd & 0xFF, 0, 0, 0])
open(path, "wb").write(hdr + b"".join(tic for _ in range(tics) for _p in players) + bytes([0x80]))
open(path + ".kind", "w").write(kind)
open(path + ".tics", "w").write(str(tics))
PY
KIND=$(cat "$W/casedemo.lmp.kind")
TICS=$(cat "$W/casedemo.lmp.tics")
python3 "$HERE/mk_doom_case_wad.py" "$IWAD" "$KIND" "$W/map.wad" || exit 1

( cd "$W" && DL_STATEDUMP="$W/s1.txt" DL_MAXTICS=$TICS SDL_AUDIODRIVER=dummy XDG_RUNTIME_DIR=/tmp \
    timeout 40 "$DL_1X_DIR/doomlegacy" -iwad "$IWAD" -file "$DL_1X_DIR/legacy.wad" map.wad -nosound -nodraw -timedemo casedemo >/dev/null 2>&1 || true )
( cd "$W" && timeout 40 "$D2/doomlegacy" -headless -maxtics $TICS -statedump s2.txt \
    -iwad "$IWAD" -file "$D2/legacy.wad" map.wad -nosound -playdemo casedemo >/dev/null 2>&1 || true )
[ -s "$W/s1.txt" ] && [ -s "$W/s2.txt" ] || { echo "FAIL: missing dump"; exit 1; }
python3 "$HERE/compare_dumps.py" "$W/s1.txt" "$W/s2.txt" --tol 1.0 || exit 1
if [ "$CASE" = crush ]; then
    python3 - "$W/s1.txt" <<'PY' || exit 1
import sys
hurt = False
for ln in open(sys.argv[1]):
    if ln.startswith("M 1 ") and int(ln.split()[5]) < 100:
        hurt = True
        break
if not hurt:
    print("FAIL: crusher never damaged the player")
    sys.exit(1)
print("crusher damaged the player")
PY
fi

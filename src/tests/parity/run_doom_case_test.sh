#!/bin/bash
# Doom cases the shareware demos do not cover: thinker order when a monster is listed
# before the player start, deathmatch starts, a version 148 demo, and crusher blood.
# usage: run_doom_case_test.sh <order-sp|order-coop|order-dm|order-148|crush> <DOOM1.WAD> <2x dir>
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
    players, tics, fwd, kind, dm = [0], 50, 25, "order", 0
elif case == "order-coop":
    players, tics, fwd, kind, dm = [0, 1], 50, 25, "order", 0
elif case == "order-dm":
    players, tics, fwd, kind, dm = [0], 79, 25, "order", 1
elif case == "order-148":
    players, tics, fwd, kind, dm = [0], 50, 0, "order", 0
elif case == "crush":
    players, tics, fwd, kind, dm = [0], 150, -20, "crush", 0
else:
    raise SystemExit("unknown case")
hdr = bytes([109, 2, 1, 1, dm, 0, 0, 0, 0]) + bytes(1 if i in players else 0 for i in range(4))
tic = bytes([fwd & 0xFF, 0, 0, 0])
open(path, "wb").write(hdr + b"".join(tic for _ in range(tics) for _p in players) + bytes([0x80]))
open(path + ".kind", "w").write(kind)
open(path + ".tics", "w").write(str(tics))
PY
KIND=$(cat "$W/casedemo.lmp.kind")
TICS=$(cat "$W/casedemo.lmp.tics")
python3 "$HERE/mk_doom_case_wad.py" "$IWAD" "$KIND" "$W/map.wad" || exit 1

DEMO=casedemo
if [ "$CASE" = order-148 ]; then
    # 1.48.18 writes the version 148 header. DL_MAXTICS ends the recording.
    ( cd "$W" && DL_MAXTICS=12 SDL_AUDIODRIVER=dummy XDG_RUNTIME_DIR=/tmp \
        timeout 20 "$DL_1X_DIR/doomlegacy" -iwad "$IWAD" -file "$DL_1X_DIR/legacy.wad" map.wad \
        -warp 1 1 -skill 3 -record order148 -nosound -nodraw >/dev/null 2>&1 || true )
    [ -s "$W/order148.lmp" ] || { echo "FAIL: version 148 demo was not recorded"; exit 1; }
    DEMO=order148
fi

( cd "$W" && DL_STATEDUMP="$W/s1.txt" DL_MAXTICS=$TICS SDL_AUDIODRIVER=dummy XDG_RUNTIME_DIR=/tmp \
    timeout 40 "$DL_1X_DIR/doomlegacy" -iwad "$IWAD" -file "$DL_1X_DIR/legacy.wad" map.wad -nosound -nodraw -timedemo "$DEMO" >/dev/null 2>&1 || true )
( cd "$W" && timeout 40 "$D2/doomlegacy" -headless -maxtics $TICS -statedump s2.txt \
    -iwad "$IWAD" -file "$D2/legacy.wad" map.wad -nosound -playdemo "$DEMO" >/dev/null 2>&1 || true )
[ -s "$W/s1.txt" ] && [ -s "$W/s2.txt" ] || { echo "FAIL: missing dump"; exit 1; }
python3 "$HERE/compare_dumps.py" "$W/s1.txt" "$W/s2.txt" --tol 1.0 || exit 1
if [ "$CASE" = crush ]; then
    python3 - "$W/s1.txt" <<'PY' || exit 1
import sys
hurt = False
paused = False
prev = None
for ln in open(sys.argv[1]):
    if ln.startswith("M 1 "):
        hp = int(ln.split()[5])
        if hp < 100:
            hurt = True
        if prev is not None and hp == prev and hp < 100:
            paused = True
        prev = hp
if not hurt:
    print("FAIL: crusher never damaged the player")
    sys.exit(1)
if not paused:
    print("FAIL: crusher never paused")
    sys.exit(1)
print("crusher damaged the player and paused")
PY
fi
if [ "$CASE" = order-dm ]; then
    python3 - "$W/s1.txt" "$W/s2.txt" <<'PY' || exit 1
import sys

def tic1(path):
    actors = []
    rnd = None
    for ln in open(path):
        p = ln.split()
        if not p:
            continue
        if p[0] == "T":
            if rnd is not None:
                break
            rnd = int(p[2])
        elif p[0] == "M" and rnd is not None:
            actors.append((int(p[1]), float(p[2]), float(p[3])))
    return rnd, actors

r1, a1 = tic1(sys.argv[1])
r2, a2 = tic1(sys.argv[2])
if r1 != r2:
    print("FAIL: spawn RNG %s (1x) vs %s (2x)" % (r1, r2))
    sys.exit(1)
# 1.x dumps in thinker order: the monster was listed before the deathmatch spawn.
if [n for n, _, _ in a1][:2] != [3004, 1]:
    print("FAIL: 1x thinker order", [n for n, _, _ in a1])
    sys.exit(1)
players = [a for a in a2 if a[0] == 1]
if not players or abs(players[0][2] - (-3500.0)) > 1.0:
    print("FAIL: 2x player is not on a deathmatch start", players)
    sys.exit(1)
print("deathmatch spawn RNG %d, player on a deathmatch start" % r1)
PY
fi
if [ "$CASE" = order-148 ]; then
    python3 - "$W/s1.txt" "$W/s2.txt" <<'PY' || exit 1
import sys

def rng_at(path, tic):
    for ln in open(path):
        p = ln.split()
        if p and p[0] == "T" and int(p[1]) == tic:
            return int(p[2])
    return None

a, b = rng_at(sys.argv[1], 9), rng_at(sys.argv[2], 9)
if a is None or b is None or a != b:
    print("FAIL: tic 9 RNG %s (1x) vs %s (2x)" % (a, b))
    sys.exit(1)
print("version 148 tic 9 RNG %d" % a)
PY
fi

#!/bin/bash
# Run the FS patrol map in 1x (reference build) and 2x, then diff the script output.
# usage: run_patrol_compare.sh <DOOM1.WAD> <1x-binary-dir with legacy.wad> <2x-binary-dir with legacy.wad+doomlegacy>
# Needs an X display (Xvfb) because both engines open a window.  The 1x binary must echo console
# text to stdout (the reference build patches GenPrintf_va in console.c to do so).
set -e
: "${DISPLAY:=:77}"; export DISPLAY   # Xvfb :77 by default
IWAD=$(readlink -f "$1"); D1=$(readlink -f "$2"); D2=$(readlink -f "$3")
HERE=$(cd "$(dirname "$0")" && pwd); W=$(mktemp -d)
python3 "$HERE/mk_patrol_wad.py" "$IWAD" 147 "$W/p1.wad"
python3 "$HERE/mk_patrol_wad.py" "$IWAD" 148 "$W/p2.wad"
: > "$W/x.cfg"
( cd "$D1" && SDL_AUDIODRIVER=dummy XDG_RUNTIME_DIR=/tmp timeout 45 ./doomlegacy -iwad "$IWAD" -file "$W/p1.wad" -nosound -warp 1 1 +exec "$W/x.cfg" > "$W/o1.log" 2>&1 || true )
( cd "$W" && SDL_AUDIODRIVER=dummy timeout 45 "$D2/doomlegacy" -iwad "$IWAD" -file "$D2/legacy.wad" p2.wad -nosound -warp 1 +exec x.cfg > "$W/o2.log" 2>&1 || true )
sed 's/\x1b\[[0-9;]*m//g' "$W/o1.log" | grep -a "TOUCH\|spawned\|weapons\|after give" | cut -c1-120 > "$W/out1x.txt"
grep -a "TOUCH\|spawned\|weapons\|after give" "$W/stdout.txt" | cut -c1-120 > "$W/out2x.txt"
# the touch tic numbers legitimately differ (random numbers, tic base), so compare the shape
norm() { sed 's/ t=[0-9]*//' "$1" | head -${2:-9}; }
if diff <(norm "$W/out1x.txt") <(norm "$W/out2x.txt"); then echo "PATROL PARITY OK (same event sequence)"; else echo "PATROL PARITY FAILED"; exit 1; fi
echo "tics 1x:"; grep -o "t=[0-9]*" "$W/out1x.txt" | tr '\n' ' '; echo; echo "tics 2x:"; grep -o "t=[0-9]*" "$W/out2x.txt" | tr '\n' ' '; echo

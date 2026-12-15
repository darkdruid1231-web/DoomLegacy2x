#!/bin/bash
# System test: an FS script in a real map calls player and object functions (armor, frags, colour, mapthings, checkcvar, testlocation, get/setobjproperty, healobj, objstate); the printed results
# must equal what 1x prints for the same script (1x t_func.c:698, 790, 940).
# usage: run_fsfuncs_test.sh <DOOM1.WAD> <2x dir with doomlegacy and legacy.wad>
# Exit 77 (ctest SKIP) when the WAD or the binary is missing.
IWAD=$(readlink -f "$1" 2>/dev/null); D2=$(readlink -f "$2" 2>/dev/null)
[ -f "$IWAD" ] && [ -x "$D2/doomlegacy" ] && [ -f "$D2/legacy.wad" ] || { echo "skipped: no IWAD or binary"; exit 77; }
HERE=$(cd "$(dirname "$0")" && pwd); W=$(mktemp -d)
python3 "$HERE/mk_fsfuncs_wad.py" "$IWAD" 148 "$W/f.wad" || exit 1
( cd "$W" && timeout 60 "$D2/doomlegacy" -headless -maxtics 5 -iwad "$IWAD" -file "$D2/legacy.wad" f.wad -nosound -warp 1 >/dev/null 2>&1 )
cat > "$W/expect.txt" <<'X'
T armor set=150
T armor get=150
T armor low=50
T frag1=1
T frag2=2
T frag absent=0
T color set=3
T color get=3
T clocktic running=1
T things=1
T cvar none=[]
T setcorona ok
T testloc=1
T prop get=20
T prop set=50
T heal=50
T heal arg=7
T state=1
T end
X
grep -h "^T [a-z]" "$W"/stdout.txt "$W"/stderr.txt 2>/dev/null > "$W/got.txt"
if diff "$W/expect.txt" "$W/got.txt"; then echo PASS; rm -rf "$W"; else echo "FAIL (see $W)"; exit 1; fi

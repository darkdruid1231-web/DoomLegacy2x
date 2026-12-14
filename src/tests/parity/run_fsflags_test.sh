#!/bin/bash
# System test: an FS script in a real map calls objflag2/objeflag/lineflag; the printed results
# must show that each function edits its own flag word (1x t_func.c:1749, 1795, 3838).
# usage: run_fsflags_test.sh <DOOM1.WAD> <2x dir with doomlegacy and legacy.wad>
# Exit 77 (ctest SKIP) when the WAD or the binary is missing.
IWAD=$(readlink -f "$1" 2>/dev/null); D2=$(readlink -f "$2" 2>/dev/null)
[ -f "$IWAD" ] && [ -x "$D2/doomlegacy" ] && [ -f "$D2/legacy.wad" ] || { echo "skipped: no IWAD or binary"; exit 77; }
HERE=$(cd "$(dirname "$0")" && pwd); W=$(mktemp -d)
python3 "$HERE/mk_flags_wad.py" "$IWAD" 148 "$W/f.wad" || exit 1
( cd "$W" && timeout 60 "$D2/doomlegacy" -headless -maxtics 5 -iwad "$IWAD" -file "$D2/legacy.wad" f.wad -nosound -warp 1 >/dev/null 2>&1 )
cat > "$W/expect.txt" <<'X'
T flags2 set=1
T flags2 get=1
T eflags untouched=0
T eflags set=1
T flags2 untouched=0
T flags2 clear=0
T flags2 range=0
T line set=8192
T line clear=0
T end
X
grep -h "^T [a-z]" "$W"/stdout.txt "$W"/stderr.txt 2>/dev/null > "$W/got.txt"
if diff "$W/expect.txt" "$W/got.txt"; then echo PASS; rm -rf "$W"; else echo "FAIL (see $W)"; exit 1; fi

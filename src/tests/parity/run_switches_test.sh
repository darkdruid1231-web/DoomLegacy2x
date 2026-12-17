#!/bin/sh
# 1x command-line switches (1x d_main.c:2910 -deh, 3376 -nomonsters): -nomonsters leaves no monsters
# on the map, -deh <file> loads a DeHackEd patch (a Zombieman with 300 hit points here).
# Usage: run_switches_test.sh <DOOM1.WAD> <2x dir>
IWAD="$1"
D2="$2"
[ -f "$IWAD" ] && [ -x "$D2/doomlegacy" ] && [ -f "$D2/legacy.wad" ] || exit 77

T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
printf 'Patch File for DeHackEd v3.0\nDoom version = 21\nPatch format = 6\n\nThing 3 (Zombieman)\nHit points = 300\n' > "$T/z.deh"

run() {
    out="$1"; shift
    (cd "$D2" && SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 120 ./doomlegacy -headless -maxtics 3 \
        -statedump "$out" -iwad "$IWAD" -warp 1 -skill 4 "$@" >/dev/null 2>&1)
}

run "$T/plain.txt"
run "$T/nomon.txt" -nomonsters
run "$T/deh.txt" -deh "$T/z.deh"

plain=$(grep -c '^M' "$T/plain.txt")
nomon=$(grep -c '^M' "$T/nomon.txt")
deh=$(grep -c ' 300$' "$T/deh.txt")
echo "monsters: plain $plain, -nomonsters $nomon; zombiemen with 300 hp under -deh: $deh"
[ "$plain" -gt 20 ] || { echo "FAIL: the plain run has no monsters"; exit 1; }
[ "$nomon" -lt 10 ] || { echo "FAIL: -nomonsters left monsters"; exit 1; }
[ "$deh" -gt 0 ] || { echo "FAIL: -deh did not load the patch"; exit 1; }
echo PASS

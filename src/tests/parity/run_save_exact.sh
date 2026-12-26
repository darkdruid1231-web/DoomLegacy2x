#!/bin/sh
# A loaded game must go on exactly as the game that was saved would have: a netgame client that
# joins by savegame has to stay in step with the machines that never stopped (docs/NETPLAY.md).
# For each map: play without input, save at tic 100, play on; then load and compare tic by tic.
#
# Usage: run_save_exact.sh <DOOM1.WAD> <dir with doomlegacy and legacy.wad>
# Exits 77 when the WAD or the binary is not there.
IWAD="$1"
D2="$2"
[ -f "$IWAD" ] && [ -x "$D2/doomlegacy" ] && [ -f "$D2/legacy.wad" ] || exit 77

T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
cd "$T" || exit 1

run() {
    HOME="$T" XDG_RUNTIME_DIR=/tmp SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
        timeout 90 "$D2/doomlegacy" -headless -nosound -iwad "$IWAD" -file "$D2/legacy.wad" $DL_ARGS "$@"
}

for map in ${DL_MAPS:-11 15 19}; do
    rm -f saved.txt loaded.txt
    run -warp $map -skill 4 -netpace 3 -statedump "$T/saved.txt" -attic 100 "save 1 test" \
        -maxtics 600 >save.log 2>&1
    run -loadgame 1 -statedump "$T/loaded.txt" -maxtics 400 >load.log 2>&1
    awk -v map=$map '
    FNR == 1 { file++ }
    /^T / { if (file == 1) ns++; else nl++ }
    /^[TM] / { if (file == 1) saved[ns] = saved[ns] $0 "\n"; else loaded[nl] = loaded[nl] $0 "\n" }
    END {
        if (nl < 400) { print "FAIL: map " map ": the loaded game ran " (nl + 0) " tics"; exit 1 }
        for (i = 1; i <= 400; i++)
            if (loaded[i] != saved[100 + i]) {
                printf "FAIL: map %s differs %d tics after loading\nsaved:\n%sloaded:\n%s", map, i,
                       saved[100 + i], loaded[i]
                exit 1
            }
        print "map " map ": 400 tics identical after loading"
    }
    ' saved.txt loaded.txt || { tail -5 load.log; exit 1; }
done
echo PASS

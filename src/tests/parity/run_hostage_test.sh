#!/bin/bash
# ctest wrapper: smoke test of the hostage map variation (#90, 1x ENABLE_HOSTAGE).
# Starts E1M1 headless with add_hostage and hostage_action 2 for 300 tics and passes when the run ends
# normally (hostage spawn, actor registration and the Look/Follow/Flee actions did not crash).
# usage: run_hostage_test.sh <DOOM1.WAD> <2x dir>
IWAD=$1; D2=$2
[ -f "$IWAD" ] && [ -x "$D2/doomlegacy" ] || { echo "skipped: provide DOOM1.WAD"; exit 77; }
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
for act in 0 1 2 3; do
    HOME=$W timeout 120 "$D2/doomlegacy" -headless -iwad "$IWAD" -file "$D2/legacy.wad" -nosound -warp 11 \
        +add_hostage 10 +hostage_action $act -maxtics 300 -statedump "$W/dump$act.txt" >/dev/null 2>&1
    rc=$?
    [ $rc -eq 0 ] && grep -q "^T 300 " "$W/dump$act.txt" || { echo "hostage_action $act: rc=$rc, run did not finish"; exit 1; }
done
echo "hostage smoke test passed"

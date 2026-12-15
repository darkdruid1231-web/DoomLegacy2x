#!/bin/bash
# ctest wrapper: the ticcmds of a bot built by 1x B_BuildTiccmd and 2x ACBot::BuildTiccmd must agree.
# usage: run_botcmd_test.sh <DOOM1.WAD> <2x dir> [tics]
# Needs a 1x reference build (see README.md) in $DL_1X_DIR and an X server for it. Exit 77 (skip) otherwise.
IWAD=$1; D2=$2; TICS=${3:-300}
[ -n "$DL_1X_DIR" ] && [ -x "$DL_1X_DIR/doomlegacy" ] && [ -f "$IWAD" ] && [ -x "$D2/doomlegacy" ] || { echo "skipped: set DL_1X_DIR and provide DOOM1.WAD"; exit 77; }
HERE=$(cd "$(dirname "$0")" && pwd)
# The 1x reference build is occasionally non-deterministic (its bot may start a tic late): a real
# difference shows in every run, so allow DL_TRIES (default 1) runs.
for try in $(seq 1 "${DL_TRIES:-1}"); do
    OUT=$("$HERE/run_botcmd_compare.sh" "$IWAD" "$DL_1X_DIR" "$D2" "$TICS" 2>&1)
    echo "$OUT" | grep -q "bot ticcmds agree" && break
done
echo "$OUT" | tail -5
echo "$OUT" | grep -q "bot ticcmds agree"

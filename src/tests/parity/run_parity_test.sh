#!/bin/bash
# ctest wrapper: run one parity scenario and pass only when the 1x and 2x dumps agree.
# usage: run_parity_test.sh <scenario: patrol|combat|mbf> <tics> <DOOM1.WAD> <2x dir>
# Needs a 1x reference build (see README.md) in $DL_1X_DIR and an X server for it ($DISPLAY, or Xvfb :77).
# Exit 77 (ctest SKIP) when any of these is missing.
SC=$1; N=$2; IWAD=$3; D2=$4
[ -n "$DL_1X_DIR" ] && [ -x "$DL_1X_DIR/doomlegacy" ] && [ -f "$IWAD" ] && [ -x "$D2/doomlegacy" ] || { echo "skipped: set DL_1X_DIR and provide DOOM1.WAD"; exit 77; }
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$(SCENARIO=$SC "$HERE/run_state_compare.sh" "$IWAD" "$DL_1X_DIR" "$D2" "$N" --tol 1.0 2>&1)
echo "$OUT" | tail -5
echo "$OUT" | grep -q "dumps agree over"

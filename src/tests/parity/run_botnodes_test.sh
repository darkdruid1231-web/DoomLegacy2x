#!/bin/bash
# ctest wrapper: build the bot node graph of one map in 1x and 2x and pass only when they agree.
# usage: run_botnodes_test.sh <episode> <map> <DOOM1.WAD> <2x dir>
# Needs a 1x reference build (see README.md) in $DL_1X_DIR and an X server for it. Exit 77 (skip) otherwise.
EP=$1; MAP=$2; IWAD=$3; D2=$4
[ -n "$DL_1X_DIR" ] && [ -x "$DL_1X_DIR/doomlegacy" ] && [ -f "$IWAD" ] && [ -x "$D2/doomlegacy" ] || { echo "skipped: set DL_1X_DIR and provide DOOM1.WAD"; exit 77; }
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$("$HERE/run_botnodes_compare.sh" "$IWAD" "$DL_1X_DIR" "$D2" "$EP" "$MAP" 2>&1)
echo "$OUT" | tail -5
echo "$OUT" | grep -q "bot node graphs agree"

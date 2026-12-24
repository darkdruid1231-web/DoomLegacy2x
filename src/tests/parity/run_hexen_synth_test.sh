#!/bin/bash
# Play a seeded random-input Hexen demo on one map in headless 2.x and in chocolate-hexen and require the same RNG
# index and player state on every tic. Covers maps and play the three shipped demos never reach.
# usage: run_hexen_synth_test.sh <2x dir> <map> <seed> [tics=1500] [skill=3] [class=0] [players=1] [pieces]
#   pieces: put the three pieces of player 1's fourth weapon on their start
# Inputs from the environment (none is in the repository, so the test skips with 77 without them):
#   DL_HEXEN_WAD           the commercial IWAD
#   DL_CHOCOLATE_HEXEN     a chocolate-hexen built with chocolate_raven_dump.patch
D2=$1; MP=$2; SEED=$3; N=${4:-1500}; SK=${5:-3}; CL=${6:-0}; NP=${7:-1}; PIECES=$8
[ -f "$DL_HEXEN_WAD" ] && [ -x "$DL_CHOCOLATE_HEXEN" ] && [ -x "$D2/doomlegacy" ] && [ -f "$D2/legacy.wad" ] || exit 77
command -v python3 >/dev/null || exit 77
IWAD=$(readlink -f "$DL_HEXEN_WAD"); CH=$(readlink -f "$DL_CHOCOLATE_HEXEN"); D2=$(readlink -f "$D2")
HERE=$(cd "$(dirname "$0")" && pwd)
# KEEP_DIR=<dir> keeps demo.wad, ref.txt and s2.txt there (for raven_callers.sh and for reading the dumps)
if [ -n "$KEEP_DIR" ]; then W=$(mkdir -p "$KEEP_DIR" && cd "$KEEP_DIR" && pwd); else W=$(mktemp -d); trap 'rm -rf "$W"' EXIT; fi
python3 -I "$HERE/gen_hexen_demo.py" "$W/demo.wad" $MP $SEED $N $SK $CL $NP ${PIECES:+"$IWAD"} || exit 1
# vanilla reads freed memory in places; a fixed address layout keeps the reference run repeatable
NOASLR=; command -v setarch >/dev/null && NOASLR="setarch -R"
# vanilla ends a demo at the first respawn unless -demoextend is given
# REF_CACHE=<dir> keeps the vanilla dump of a demo, keyed by the demo and the chocolate binary: a repeat run (after a
# 2.x change only) skips the slow vanilla run
CKEY=
if [ -n "$REF_CACHE" ]; then
    mkdir -p "$REF_CACHE"
    CKEY=$( (cat "$W/demo.wad"; stat -c '%s %Y' "$CH"; echo "$DMF $DMX") | sha256sum | cut -c1-32 )
fi
if [ -n "$CKEY" ] && [ -s "$REF_CACHE/$CKEY.txt" ]; then
    cp "$REF_CACHE/$CKEY.txt" "$W/ref.txt"
else
    ( cd "$W" && HX_DUMP="$W/ref.txt" HOME="$W" SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 240 $NOASLR \
        "$CH" -iwad "$IWAD" -file "$W/demo.wad" -nosound -nomusic -demoextend -timedemo XDEMO >/dev/null 2>&1 || true )
    [ -n "$CKEY" ] && [ -s "$W/ref.txt" ] && cp "$W/ref.txt" "$REF_CACHE/$CKEY.txt"
fi
( cd "$W" && DL_DUMP_SHOOTABLE=1 HOME="$W" timeout 240 "$D2/doomlegacy" -headless -nosound -iwad "$IWAD" -file "$D2/legacy.wad" \
    -file "$W/demo.wad" -maxtics $((N + 50)) -statedump s2.txt -demoextend -playdemo XDEMO >/dev/null 2>&1 || true )
[ -s "$W/ref.txt" ] || { echo "FAIL: no reference dump"; exit 1; }
[ -s "$W/s2.txt" ] || { echo "FAIL: no 2.x dump"; exit 1; }
RUN0_ONLY=1 python3 -I "$HERE/compare_raven_dump.py" "$W/s2.txt" "$W/ref.txt"

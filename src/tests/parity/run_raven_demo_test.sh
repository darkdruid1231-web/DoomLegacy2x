#!/bin/bash
# Replay a Heretic or Hexen demo in headless 2.x and require the same RNG index and player state on every
# tic as the reference dump from chocolate-doom (chocolate_raven_dump.patch, HX_DUMP=<file>).
# usage: run_raven_demo_test.sh <heretic|hexen> <2x dir> <demo number> [tics=3300]
# Inputs from the environment (none is in the repository, so the test skips with 77 without them):
#   DL_HERETIC_WAD / DL_HEXEN_WAD   the commercial IWAD
#   DL_RAVEN_REF                    a directory with <game>_demo<N>.txt, the HX_DUMP output of a
#                                   chocolate-doom built with chocolate_raven_dump.patch
GAME=$1; D2=$2; K=$3; N=${4:-3300}
case "$GAME" in heretic) IWAD=$DL_HERETIC_WAD;; hexen) IWAD=$DL_HEXEN_WAD;; *) exit 77;; esac
REF=$DL_RAVEN_REF/${GAME}_demo$K.txt
[ -f "$IWAD" ] && [ -f "$REF" ] && [ -x "$D2/doomlegacy" ] && [ -f "$D2/legacy.wad" ] || exit 77
command -v python3 >/dev/null || exit 77
IWAD=$(readlink -f "$IWAD"); D2=$(readlink -f "$D2"); REF=$(readlink -f "$REF")
HERE=$(cd "$(dirname "$0")" && pwd)
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
( cd "$W" && HOME="$W" timeout 240 "$D2/doomlegacy" -headless -nosound -iwad "$IWAD" \
    -file "$D2/legacy.wad" -maxtics $N -statedump s2.txt -playdemo demo$K >/dev/null 2>&1 || true )
[ -s "$W/s2.txt" ] || { echo "FAIL: no dump"; exit 1; }
python3 -I "$HERE/compare_raven_dump.py" "$W/s2.txt" "$REF"

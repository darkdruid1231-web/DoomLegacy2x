#!/bin/bash
# Run the patrol map for N tics in 1x (reference build with ref1x.patch) and in headless 2x,
# then report the first tic where the state dumps diverge.
# SCENARIO=patrol (default) or combat selects mk_<scenario>_wad.py
# usage: run_state_compare.sh <DOOM1.WAD> <1x dir (doomlegacy + 1x legacy.wad)> <2x dir> [tics=300] [-- compare opts]
set -e
: "${DISPLAY:=:77}"; export DISPLAY
IWAD=$(readlink -f "$1"); D1=$(readlink -f "$2"); D2=$(readlink -f "$3"); N=${4:-300}; shift $(( $# < 4 ? $# : 4 ))
HERE=$(cd "$(dirname "$0")" && pwd); W=$(mktemp -d)
python3 "$HERE/mk_${SCENARIO:-patrol}_wad.py" "$IWAD" 147 "$W/p1.wad"
python3 "$HERE/mk_${SCENARIO:-patrol}_wad.py" "$IWAD" 148 "$W/p2.wad"
: > "$W/x.cfg"
( cd "$D1" && DL_STATEDUMP="$W/s1.txt" DL_MAXTICS=$N SDL_AUDIODRIVER=dummy XDG_RUNTIME_DIR=/tmp timeout 120 ./doomlegacy -iwad "$IWAD" -file "$W/p1.wad" -nosound -warp 1 1 +exec "$W/x.cfg" >/dev/null 2>&1 || true )
( cd "$W" && timeout 120 "$D2/doomlegacy" -headless -maxtics $N -statedump s2.txt -iwad "$IWAD" -file "$D2/legacy.wad" p2.wad -nosound -warp 1 >/dev/null 2>&1 || true )
echo "state dumps in $W"
python3 "$HERE/compare_dumps.py" "$W/s1.txt" "$W/s2.txt" "$@"

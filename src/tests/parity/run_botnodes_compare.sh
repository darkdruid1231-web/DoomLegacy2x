#!/bin/bash
# Build the bot node graph of E<ep>M<map> in 1x (reference build with ref1x.patch) and in headless 2x,
# then compare the two graphs (node positions, links, costs).
# usage: run_botnodes_compare.sh <DOOM1.WAD> <1x dir (doomlegacy + 1x legacy.wad)> <2x dir> [episode=1] [map=1]
set -e
: "${DISPLAY:=:77}"; export DISPLAY
IWAD=$(readlink -f "$1"); D1=$(readlink -f "$2"); D2=$(readlink -f "$3"); EP=${4:-1}; MAP=${5:-1}
HERE=$(cd "$(dirname "$0")" && pwd); W=$(mktemp -d)
: > "$W/x.cfg"
( cd "$D1" && DL_BOTNODES="$W/n1.txt" DL_STATEDUMP="$W/s1.txt" DL_MAXTICS=3 SDL_AUDIODRIVER=dummy XDG_RUNTIME_DIR=/tmp timeout 120 ./doomlegacy -iwad "$IWAD" -nosound -warp $EP $MAP +exec "$W/x.cfg" >/dev/null 2>&1 || true )
( cd "$W" && timeout 120 "$D2/doomlegacy" -headless -maxtics 3 -statedump s2.txt -botnodes n2.txt -iwad "$IWAD" -file "$D2/legacy.wad" -nosound -warp $((EP * 10 + MAP)) >/dev/null 2>&1 || true )   # 2x -warp takes the mapinfo map number (ep*10+map)
echo "node dumps in $W"
python3 "$HERE/compare_botnodes.py" "$W/n1.txt" "$W/n2.txt" "${@:6}"

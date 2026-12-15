#!/bin/bash
# Bot ticcmd parity: E1M1 with items and no monsters (mk_bot_wad.py), coop, a bot added at tic 5; compare
# the ticcmd the bot builds each tic (1x DL_CMDDUMP, 2x -cmddump).
# usage: run_botcmd_compare.sh <DOOM1.WAD> <1x dir> <2x dir> [tics=400]
set -e
: "${DISPLAY:=:77}"; export DISPLAY
IWAD=$(readlink -f "$1"); D1=$(readlink -f "$2"); D2=$(readlink -f "$3"); N=${4:-400}
HERE=$(cd "$(dirname "$0")" && pwd); W=$(mktemp -d)
python3 "$HERE/mk_bot_wad.py" "$IWAD" "$W/b.wad"
: > "$W/x.cfg"
( cd "$D1" && DL_ADDBOT_TIC=5 DL_CMDDUMP="$W/c1.txt" DL_LOOKDUMP="$W/k1.txt" DL_STATEDUMP="$W/s1.txt" DL_MAXTICS=$N SDL_AUDIODRIVER=dummy XDG_RUNTIME_DIR=/tmp timeout 120 ./doomlegacy -iwad "$IWAD" -file "$W/b.wad" -nosound -warp 1 1 +exec "$W/x.cfg" >/dev/null 2>&1 || true )
( cd "$W" && timeout 120 "$D2/doomlegacy" -headless -maxtics $N -statedump s2.txt -cmddump c2.txt -lookdump k2.txt -addbottic 5 -iwad "$IWAD" -file "$D2/legacy.wad" b.wad -nosound -warp 1 >/dev/null 2>&1 || true )
echo "dumps in $W"
python3 "$HERE/compare_cmds.py" --look "$W/k1.txt" "$W/k2.txt" || LOOK=1
python3 "$HERE/compare_cmds.py" "$W/c1.txt" "$W/c2.txt"

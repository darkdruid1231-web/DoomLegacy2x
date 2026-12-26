#!/bin/sh
# "-server N" must win over the wait_players that an earlier run left in the config file.
#
# Usage: run_wait_players.sh <DOOM1.WAD> <dir with doomlegacy and legacy.wad>
# Exits 77 when the WAD or the binary is not there.
IWAD="$1"
D2="$2"
[ -f "$IWAD" ] && [ -x "$D2/doomlegacy" ] && [ -f "$D2/legacy.wad" ] || exit 77

T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
cd "$T" || exit 1
PORT=${DL_TEST_PORT:-$((29000 + ($$ % 1000)))}

# nobody connects, so the server waits until the time is up
for n in 3 2; do
    HOME="$T" XDG_RUNTIME_DIR=/tmp SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
        timeout 5 "$D2/doomlegacy" -headless -nosound -iwad "$IWAD" -file "$D2/legacy.wad" \
        -dedicated -server $n -port $PORT -warp 11 >log 2>&1
    grep -q "Waiting for players: $n," log ||
        { echo "FAIL: -server $n:"; grep "Waiting for players" log; exit 1; }
done
echo PASS

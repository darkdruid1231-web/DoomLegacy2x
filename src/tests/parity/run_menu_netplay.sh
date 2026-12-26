#!/usr/bin/env bash
# Hosting and joining a netgame from the menus, with key presses posted as a keyboard's (-keys).
#   lan      the host is picked from the list the LAN search fills
#   address  its address is typed in
# Both copies must get into the level and stay identical.
#   noanswer an address with nothing there: the player is told
#   screen   with a window (Xvfb): the game shows in the list, and quitting there is clean
#            (needs xvfb-run and ImageMagick, or it skips)
# Usage: run_menu_netplay.sh <DOOM1.WAD> <dir with doomlegacy and legacy.wad> lan|address|noanswer
set -u
IWAD=${1:?usage: run_menu_netplay.sh <DOOM1.WAD> <2x dir> lan|address|noanswer}
D2=${2:?}
HOW=${3:?}
[ -f "$IWAD" ] || { echo "SKIP: no IWAD at $IWAD"; exit 77; }
for f in "$D2/doomlegacy" "$D2/legacy.wad"; do
    [ -e "$f" ] || { echo "SKIP: missing $f"; exit 77; }
done
T=$(mktemp -d)
HP=
cleanup() {
    [ -n "$HP" ] && kill "$HP" 2>/dev/null
    rm -rf "$T"
}
trap cleanup EXIT
# our own port, so that a search finds only our host
PORT=$((24000 + $$ % 2000))
[ "$HOW" = address ] && PORT=$((PORT + 2000))
PORT=${DL_TEST_PORT:-$PORT}
TICS=300

run() {
    mkdir -p "$T/$1/home" && cd "$T/$1" && shift &&
        HOME="$T/$1/home" XDG_RUNTIME_DIR=/tmp SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
            exec timeout "${LIMIT:-90}" "$D2/doomlegacy" -headless -nosound -iwad "$IWAD" -file "$D2/legacy.wad" \
            -port "$PORT" "$@" >log.txt 2>&1
}

# Main menu > Multiplayer > Online Play
ONLINE="wait:70 esc down enter down enter"
# Host Game > 1 Player > Start Server: down to Start
HOST="$ONLINE enter enter down down down down down down down enter"
if [ "$HOW" = lan ]; then
    # Join Game, give the search a few seconds, down past Refresh, Address and Join to the first server
    JOIN="$ONLINE down enter wait:200 down down down down wait:10 enter"
else
    # Join Game, down to Address, type it, down to "Join this address"
    JOIN="$ONLINE down enter down down enter type:127.0.0.1:$PORT enter down enter"
fi

if [ "$HOW" = noanswer ]; then
    LIMIT=45 # nothing ends this run but the clock
    run join -keys "$ONLINE down enter down down enter type:127.0.0.1:9 enter down enter wait:900 look" &
    wait $!
    grep -qa "KEY look -> message: No answer from the server" "$T/join/stdout.txt" ||
        { echo "FAIL: not told"; grep -a "^KEY" "$T/join/stdout.txt" | tail -n 4; exit 1; }
    echo "PASS: told that there was no answer"
    exit 0
fi

if [ "$HOW" = screen ]; then
    command -v xvfb-run >/dev/null && command -v import >/dev/null && command -v convert >/dev/null ||
        { echo "SKIP: needs xvfb-run and ImageMagick"; exit 77; }
    # shot <name>: the Join screen's server rows, as a player sees them; then stop the game
    shot() {
        mkdir -p "$T/$1/home" && cd "$T/$1" || exit 1
        HOME="$T/$1/home" XDG_RUNTIME_DIR=/tmp SDL_AUDIODRIVER=dummy SDL_RENDER_DRIVER=software \
            T="$T" N="$1" D2="$D2" IWAD="$IWAD" PORT="$PORT" KEYS="$ONLINE down enter wait:9000" \
            xvfb-run -a -s "-screen 0 640x400x24" bash -c '
                timeout --preserve-status 18 "$D2/doomlegacy" -nosound -window -width 640 -height 400 \
                    -iwad "$IWAD" -file "$D2/legacy.wad" -port "$PORT" -keys "$KEYS" >log.txt 2>&1 &
                sleep 12
                import -window root png:- | convert png:- -crop 540x40+54+206 +repage "$T/$N.ppm"
                wait $!'
        rc=$?
        cd "$T" || exit 1
        [ "$rc" = 0 ] || { echo "FAIL: the game ended with $rc"; tail -n 5 "$T/$1/log.txt"; exit 1; }
    }
    shot nobody # "No servers found"
    run host -keys "$HOST wait:2000" &
    HP=$!
    sleep 5
    shot somebody
    cmp -s "$T/nobody.ppm" "$T/somebody.ppm" && { echo "FAIL: the list does not show the game"; exit 1; }
    echo "PASS: the game shows in the list"
    exit 0
fi

run host -statedump "$T/host.txt" -netpace 28 -maxtics $((TICS + 100)) -keys "$HOST" &
HP=$!
sleep 5
run join -statedump "$T/join.txt" -clientdump -maxtics "$TICS" -netmove -keys "$JOIN" &
wait $!
wait "$HP"
HP=

fail() {
    echo "FAIL: $1"
    for c in host join; do
        echo "--- $c"
        grep -ahE "^KEY|Error|Waiting|Starting|Connect|entered" "$T/$c/stdout.txt" "$T/$c/log.txt" 2>/dev/null |
            grep -v argv | tail -n 20
    done
    exit 1
}
if [ "$HOW" = lan ]; then
    grep -qa "KEY down -> Connect Server / server " "$T/join/stdout.txt" || fail "the game was not in the list"
fi
# the host leaves "Public Server" alone: no master server
grep -qa "master server" "$T/host/stdout.txt" && fail "the host announced itself to the master server"
grep -qa "Starting the game with 2 players" "$T/host/stdout.txt" || fail "the game did not start"
n=$(grep -c "^T " "$T/join.txt" 2>/dev/null)
[ "${n:-0}" -ge "$TICS" ] || fail "the joiner ran ${n:-0} tics"
# every tic the joiner ran, as the host had it
awk '/^T /{t=$2} t{print t" "$0}' "$T/host.txt" | sort >"$T/h"
awk '/^T /{t=$2} t{print t" "$0}' "$T/join.txt" | sort >"$T/j"
[ -z "$(comm -13 "$T/h" "$T/j")" ] || fail "the joiner differs from the host"
echo "PASS: hosted from the menu and joined ($HOW), identical for $n tics"

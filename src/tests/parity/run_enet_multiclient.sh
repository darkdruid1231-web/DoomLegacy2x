#!/bin/sh
# Server plus three clients over ENet on localhost, against a real IWAD.
# The clients walk forward (-netmove). The server's state dump must show three
# player pawns, and at least one of them must have moved.
#
# Usage: run_enet_multiclient.sh <DOOM1.WAD> <dir with doomlegacy and legacy.wad>
# Exits 77 when the WAD or the binary is not there.
IWAD="$1"
D2="$2"
[ -f "$IWAD" ] && [ -x "$D2/doomlegacy" ] && [ -f "$D2/legacy.wad" ] || exit 77

PORT=${DL_TEST_PORT:-$((27000 + ($$ % 1000)))}
T=$(mktemp -d)
SP=""; C1=""; C2=""; C3=""
cleanup() {
    kill $SP $C1 $C2 $C3 2>/dev/null || true
    wait $SP $C1 $C2 $C3 2>/dev/null || true
    rm -rf "$T"
}
trap cleanup EXIT

# Background jobs must be started in this shell. A job started inside $(...) dies
# with that subshell, so the server would exit before the clients connected.
mkdir -p "$T/home"
HOME="$T/home" XDG_RUNTIME_DIR=/tmp SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
    timeout 90 "$D2/doomlegacy" -headless -nosound -iwad "$IWAD" -file "$D2/legacy.wad" \
    -statedump "$T/server.txt" -dedicated -server 3 -port "$PORT" -netpace 20 -maxtics 80 \
    >"$T/server.log" 2>&1 &
SP=$!
# Wad load happens before the socket opens. Wait until the server is listening.
i=0
while [ "$i" -lt 80 ]; do
    if grep -q "ENet server initialized" "$T/server.log" 2>/dev/null; then
        break
    fi
    if ! kill -0 "$SP" 2>/dev/null; then
        echo "FAIL: server exited before it listened"
        cat "$T/server.log"
        exit 1
    fi
    i=$((i + 1))
    sleep 0.25
done
if ! grep -q "ENet server initialized" "$T/server.log"; then
    echo "FAIL: server never opened the ENet socket"
    cat "$T/server.log"
    exit 1
fi

HOME="$T/home" XDG_RUNTIME_DIR=/tmp SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
    timeout 90 "$D2/doomlegacy" -headless -nosound -iwad "$IWAD" -file "$D2/legacy.wad" \
    -statedump "$T/c1.txt" -connect "127.0.0.1:$PORT" -netmove -maxtics 120 \
    >"$T/c1.log" 2>&1 &
C1=$!
HOME="$T/home" XDG_RUNTIME_DIR=/tmp SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
    timeout 90 "$D2/doomlegacy" -headless -nosound -iwad "$IWAD" -file "$D2/legacy.wad" \
    -statedump "$T/c2.txt" -connect "127.0.0.1:$PORT" -netmove -maxtics 120 \
    >"$T/c2.log" 2>&1 &
C2=$!
HOME="$T/home" XDG_RUNTIME_DIR=/tmp SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
    timeout 90 "$D2/doomlegacy" -headless -nosound -iwad "$IWAD" -file "$D2/legacy.wad" \
    -statedump "$T/c3.txt" -connect "127.0.0.1:$PORT" -netmove -maxtics 120 \
    >"$T/c3.log" 2>&1 &
C3=$!

wait "$SP" || true

joined=$(grep -c "entered the game" "$T/server.log" || true)
echo "players that entered: $joined"
if [ "$joined" -lt 3 ]; then
    echo "FAIL: wanted 3 clients to join"
    echo "---- server (tail) ----"
    tail -n 30 "$T/server.log"
    exit 1
fi
if ! grep -q "Starting the game" "$T/server.log"; then
    echo "FAIL: the server never left the wait for players"
    tail -n 20 "$T/server.log"
    exit 1
fi

# Player pawns are doomednum 1. Compare an early tic that already has three of them
# with a later one: -netmove makes the clients walk, so a coordinate has to change.
awk '
/^T / { tic = $2; n = 0; next }
/^M 1 / && tic != "" {
    x[tic, n] = $3
    y[tic, n] = $4
    n++
    count[tic] = n
}
END {
    first = ""
    last = ""
    for (k in count) {
        if (count[k] < 3)
            continue
        if (first == "" || k + 0 < first + 0)
            first = k
        if (last == "" || k + 0 > last + 0)
            last = k
    }
    if (first == "") {
        print "FAIL: no tic had three player pawns"
        exit 2
    }
    # A spawn settling is a few units; walking for the paced tics is much more.  The players
    # face north, and each axis has to be looked at: the lines are sorted, so compare sums.
    x0 = 0; x1 = 0; y0 = 0; y1 = 0
    for (i = 0; i < 3; i++) {
        x0 += x[first, i]; x1 += x[last, i]
        y0 += y[first, i]; y1 += y[last, i]
    }
    delta = (x1 > x0 ? x1 - x0 : x0 - x1) + (y1 > y0 ? y1 - y0 : y0 - y1)
    printf "player pawns: tic %s -> tic %s, moved %.1f\n", first, last, delta
    if (first == last || delta < 32) {
        print "FAIL: the three players did not walk (spawn settling is not enough)"
        exit 2
    }
}
' "$T/server.txt" || {
    echo "---- server (tail) ----"
    tail -n 40 "$T/server.log"
    exit 1
}

echo PASS

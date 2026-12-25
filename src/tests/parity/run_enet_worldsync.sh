#!/bin/sh
# One server and one client over ENet: the client's world must hold the same players and
# monsters, at the same places, as the server's on the same map tic.
#
# The map is E1M1 with only the player start and a zombieman that a script walks between two
# path nodes (mk_patrol_wad.py), so there is one thing that must move by itself.
#
# Usage: run_enet_worldsync.sh <DOOM1.WAD> <dir with doomlegacy and legacy.wad>
# Exits 77 when the WAD or the binary is not there.
IWAD="$1"
D2="$2"
[ -f "$IWAD" ] && [ -x "$D2/doomlegacy" ] && [ -f "$D2/legacy.wad" ] || exit 77
HERE=$(cd "$(dirname "$0")" && pwd)

PORT=$((28000 + ($$ % 1000)))
T=$(mktemp -d)
SP=""; C1=""
cleanup() {
    kill $SP $C1 2>/dev/null || true
    wait $SP $C1 2>/dev/null || true
    rm -rf "$T"
}
trap cleanup EXIT

# 148 is MT_NODE in 2.x
python3 "$HERE/mk_patrol_wad.py" "$IWAD" 148 "$T/patrol.wad" || exit 1
mkdir -p "$T/home"

run() {
    # the engine writes stdout.txt and friends into the working directory
    cd "$T" && HOME="$T/home" XDG_RUNTIME_DIR=/tmp SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
        exec timeout 60 "$D2/doomlegacy" -headless -nosound -iwad "$IWAD" \
        -file "$D2/legacy.wad" "$T/patrol.wad" "$@"
}

run -statedump "$T/server.txt" -dedicated -server 1 -port "$PORT" -netpace 28 -maxtics 200 \
    >"$T/server.log" 2>&1 &
SP=$!
i=0
while ! grep -q "ENet server initialized" "$T/server.log" 2>/dev/null; do
    i=$((i + 1))
    if [ "$i" -ge 80 ] || ! kill -0 "$SP" 2>/dev/null; then
        echo "FAIL: server never opened the ENet socket"
        cat "$T/server.log"
        exit 1
    fi
    sleep 0.25
done

run -statedump "$T/client.txt" -clientdump -connect "127.0.0.1:$PORT" -maxtics 100 \
    >"$T/client.log" 2>&1 &
C1=$!
wait "$C1" || true
wait "$SP" || true

# Every M line of the client must equal the server's at the same tic.
awk '
FNR == 1 { file++ }
/^T / { tic = $2; if (file == 2) ctics++; next }
/^M / {
    if (file == 1) server[tic] = server[tic] $0 "\n"
    else client[tic] = client[tic] $0 "\n"
}
END {
    if (ctics < 100) { print "FAIL: the client ran only " ctics+0 " map tics"; exit 1 }
    for (t = 1; t <= 100; t++) {
        if (server[t] == "") { print "FAIL: server has nothing at tic " t; exit 1 }
        if (client[t] != server[t]) {
            printf "FAIL: worlds differ at tic %d\nserver:\n%sclient:\n%s", t, server[t],
                   (client[t] == "" ? "(no players or monsters)\n" : client[t])
            exit 1
        }
    }
    print "PASS: 100 tics identical"
}
' "$T/server.txt" "$T/client.txt"

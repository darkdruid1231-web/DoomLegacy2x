#!/bin/sh
# A server and its clients over ENet must run the same game: every machine's players and
# monsters, and its random number index, are compared on every map tic (docs/NETPLAY.md).
#
# patrol  one client on E1M1 with only the player start and a zombieman that a script walks
#         between two path nodes (mk_patrol_wad.py): something that must move by itself.
# combat  three clients on E1M5, skill 4, who walk, turn, shoot and press use.
#
# Usage: run_enet_worldsync.sh <DOOM1.WAD> <dir with doomlegacy and legacy.wad> [patrol|combat]
# Exits 77 when the WAD or the binary is not there.
IWAD="$1"
D2="$2"
SCENARIO="${3:-patrol}"
[ -f "$IWAD" ] && [ -x "$D2/doomlegacy" ] && [ -f "$D2/legacy.wad" ] || exit 77
HERE=$(cd "$(dirname "$0")" && pwd)

PORT=$((28000 + ($$ % 1000)))
T=$(mktemp -d)
SP=""; CP=""
cleanup() {
    kill $SP $CP 2>/dev/null || true
    wait $SP $CP 2>/dev/null || true
    rm -rf "$T"
}
trap cleanup EXIT
mkdir -p "$T/home"

PWAD=""
case "$SCENARIO" in
patrol)
    # 148 is MT_NODE in 2.x
    python3 "$HERE/mk_patrol_wad.py" "$IWAD" 148 "$T/patrol.wad" || exit 1
    PWAD="$T/patrol.wad"
    CLIENTS=1; TICS=100; SERVER_ARGS=""; CLIENT_ARGS="-netmove" ;;
combat)
    CLIENTS=3; TICS=700; SERVER_ARGS="-warp 15 -skill 4"; CLIENT_ARGS="-netmove -netfight" ;;
*)
    echo "unknown scenario $SCENARIO"; exit 1 ;;
esac

# run <working directory> <args>: the engine writes stdout.txt and friends where it runs
run() {
    mkdir -p "$T/$1" && cd "$T/$1" && shift &&
        HOME="$T/home" XDG_RUNTIME_DIR=/tmp SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
            exec timeout 90 "$D2/doomlegacy" -headless -nosound -iwad "$IWAD" \
            -file "$D2/legacy.wad" $PWAD "$@"
}

run server -statedump "$T/server.txt" -dedicated -server "$CLIENTS" -port "$PORT" -netpace 28 \
    -maxtics $((TICS + 100)) $SERVER_ARGS >"$T/server.log" 2>&1 &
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

n=1
while [ "$n" -le "$CLIENTS" ]; do
    run "client$n" -statedump "$T/client$n.txt" -clientdump $CLIENT_ARGS \
        -connect "127.0.0.1:$PORT" -maxtics "$TICS" >"$T/client$n.log" 2>&1 &
    CP="$CP $!"
    n=$((n + 1))
done
for p in $CP; do wait "$p" || true; done
# the server has nobody left to play with
kill "$SP" 2>/dev/null || true
wait "$SP" 2>/dev/null || true
CP=""; SP=""

# Every T line (tic, random index) and M line (player or monster) must be the server's.
n=1
while [ "$n" -le "$CLIENTS" ]; do
    awk -v tics="$TICS" -v who="client $n" '
    FNR == 1 { file++ }
    /^T / { tic = $2 }
    /^[TM] / {
        if (file == 1) server[tic] = server[tic] $0 "\n"
        else client[tic] = client[tic] $0 "\n"
    }
    END {
        for (t = 1; t <= tics; t++) {
            if (server[t] == "") { print "FAIL: server has nothing at tic " t; exit 1 }
            if (client[t] != server[t]) {
                printf "FAIL: %s differs at tic %d\nserver:\n%s%s:\n%s", who, t, server[t], who,
                       (client[t] == "" ? "(nothing)\n" : client[t])
                exit 1
            }
        }
        if (index(server[tics], "M 1 ") == 0) { print "FAIL: no players"; exit 1 }
    }
    ' "$T/server.txt" "$T/client$n.txt" || exit 1
    n=$((n + 1))
done

# the players must have gone somewhere, or the client input never reached the server
awk -v tics="$TICS" '
/^T / { tic = $2; n = 0 }
/^M 1 / { if (tic == 1) first[$3 " " $4] = 1; else if (tic == tics && !(($3 " " $4) in first)) moved++ }
END { if (!moved) { print "FAIL: no player walked"; exit 1 } }
' "$T/server.txt" || exit 1

echo "PASS: $CLIENTS client(s) identical to the server for $TICS tics"

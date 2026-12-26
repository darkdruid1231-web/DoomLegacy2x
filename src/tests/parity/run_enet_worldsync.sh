#!/bin/sh
# A server and its clients over ENet must run the same game: every machine's players and
# monsters, and its random number index, are compared on every map tic (docs/NETPLAY.md).
#
# patrol  one client on E1M1 with only the player start and a zombieman that a script walks
#         between two path nodes (mk_patrol_wad.py): something that must move by itself.
# combat  three clients on E1M5, skill 4, who walk, turn, shoot and press use.
# join    as combat, but with one client at the start.  Two more join the running game one after
#         the other and leave it again before the end: every one must stay in step while it is
#         there, and the first one after they have gone.
# kick    two clients; the first one's player commits suicide, then the server kicks the second.
# maps    two clients from E1M1; the server exits each level at its tic 150, so everyone goes
#         through intermission after intermission.  A third joins during the first one.
# vote    two clients; one presses fire between the levels and one never does, so the next level
#         comes when the intermission's time is up and not before.
# repair_nudge, repair_massacre   two clients; the second one's game is spoiled at tic 150 (its
#         player moved, or every monster killed) and the server has to put it right.
# dm      three clients in a deathmatch: dying, respawning and frags.
# bots    two clients, and the server adds two bots.
# split   two clients, the first with two players on one screen.
# orders  two clients; the server kills a player, then every monster.
# migrate three clients; a player hosts, and leaves.  Client 1 takes over and the game goes on.
# migrate_crash  the same, but the host is killed and says nothing.
# migrate_bots   the host has a bot, which the new host takes over.
# migrate_twice  the new host leaves too, and client 2 takes over.
# migrate_exit   the host leaves between two levels.
# hosted_bots    a player hosts, two clients join, and there is a bot.
# crowd   more players than the map has starts (three clients and three bots), and a late joiner.
# long    three clients for 3000 tics, leaving the level at tic 600 of every map.
# warp    two clients; the server changes to E1M7 with "map" at tic 150 of every map.
#
# Usage: run_enet_worldsync.sh <DOOM1.WAD> <dir with doomlegacy and legacy.wad> [patrol|combat|join|kick|maps|warp|vote|long|repair_nudge|repair_massacre|dm|bots|split|orders|migrate|migrate_crash|migrate_bots|migrate_twice|migrate_exit|hosted_bots|crowd]
# DL_CLIENT_DIR=<dir> takes the clients' doomlegacy from there (another build of the same source).
# DL_NETSIM="delay jitter loss" puts udp_proxy.py between the clients and the server (ms, ms, %,
# each way).  The machines must stay identical whatever the connection does.
# Exits 77 when the WAD or the binary is not there.
IWAD="$1"
D2="$2"
SCENARIO="${3:-patrol}"
[ -f "$IWAD" ] && [ -x "$D2/doomlegacy" ] && [ -f "$D2/legacy.wad" ] || exit 77
HERE=$(cd "$(dirname "$0")" && pwd)

# ctest gives each test its own 20 ports (tests/CMakeLists.txt): +0 the server, +1 the proxy,
# +2+n the port client n hosts on if it takes over
PORT=${DL_TEST_PORT:-$((28000 + ($$ % 1000)))}
T=$(mktemp -d)
SP=""; CP=""; PP=""; JOIN_AT=""; ATTIC=""; REPAIR=""; KICKED_AT=""; STAYER=""; CLASSES=""
cleanup() {
    kill $SP $CP $PP 2>/dev/null || true
    wait $SP $CP 2>/dev/null || true
    # DL_TEST_LOGS=DIR keeps what every machine printed and dumped
    [ -z "$DL_TEST_LOGS" ] || cp -r "$T/." "$DL_TEST_LOGS"
    rm -rf "$T"
}
trap cleanup EXIT
mkdir -p "$T/home"

PWAD=""
LIMIT=90 # seconds a machine may run
case "$SCENARIO" in
patrol)
    # 148 is MT_NODE in 2.x
    python3 "$HERE/mk_patrol_wad.py" "$IWAD" 148 "$T/patrol.wad" || exit 1
    PWAD="$T/patrol.wad"
    CLIENTS=1; TICS=100; SERVER_ARGS=""; CLIENT_ARGS="-netmove" ;;
combat)
    CLIENTS=3; TICS=700; SERVER_ARGS="-warp 15 -skill 4"; CLIENT_ARGS="-netmove -netfight" ;;
join)
    CLIENTS=1; TICS=700; SERVER_ARGS="-warp 15 -skill 4"; CLIENT_ARGS="-netmove -netfight"
    JOIN_AT="150 250"; JOIN_TICS=300
    # over a bad connection a joiner gets in late: stay until one has left again
    [ -z "$DL_NETSIM" ] || { TICS=1100; LIMIT=150; } ;;
kick)
    # the second client is kicked at tic 250; only the first stays to the end
    CLIENTS=2; TICS=500; KICKED_AT=250; SERVER_ARGS="-warp 15 -skill 4"
    CLIENT_ARGS="-netmove -netfight" ;;
maps)
    CLIENTS=2; TICS=500; SERVER_ARGS="-warp 11 -skill 4 -debug game"
    CLIENT_ARGS="-netmove -netfight -debug game"
    CLIENT_ARGS="$CLIENT_ARGS -interwait 5000" # time to join between two levels
    ATTIC="150 exitlevel"; JOIN_AT="150"; JOIN_TICS=200 ;;
vote)
    CLIENTS=2; TICS=250; SERVER_ARGS="-warp 11 -skill 4 -debug game"
    CLIENT_ARGS="-netmove -netfight -debug game"
    ATTIC="150 intermissiontime 6; exitlevel" ;;
repair_nudge|repair_massacre)
    CLIENTS=2; TICS=900; LIMIT=200; SERVER_ARGS="-warp 15 -skill 4 -debug game"
    CLIENT_ARGS="-netmove -netfight"
    REPAIR=${SCENARIO#repair_} ;; # repair is on by default
dm)
    CLIENTS=3; TICS=1200; SERVER_ARGS="-warp 11 -skill 4 -deathmatch -debug game"
    CLIENT_ARGS="-netmove -netfight -debug game" ;;
bots)
    CLIENTS=2; TICS=900; SERVER_ARGS="-warp 11 -skill 4 -debug game"
    CLIENT_ARGS="-netmove -netfight -debug game"
    ATTIC="5 addbot; addbot" ;;
split)
    CLIENTS=2; TICS=700; SERVER_ARGS="-warp 15 -skill 4 -debug game"
    CLIENT_ARGS="-netmove -netfight -debug game" ;;
orders)
    CLIENTS=2; TICS=700; SERVER_ARGS="-warp 15 -skill 4 -debug game"
    CLIENT_ARGS="-netmove -netfight -debug game"
    ATTIC="150 kill 1; kill monsters" ;;
migrate|migrate_crash|migrate_bots|migrate_twice|migrate_exit)
    CLIENTS=3; TICS=700; LIMIT=150; SERVER_ARGS="-warp 15 -skill 4 -debug game"
    CLIENT_ARGS="-netmove -netfight -debug game"
    HOSTQUIT=250; HEIR=1; OTHERS="2 3"; LEFT=3
    # five in all, on a map with four starts
    [ "$SCENARIO" = migrate_bots ] && { SERVER_ARGS="$SERVER_ARGS +bots 1"; LEFT=4; }
    [ "$SCENARIO" = migrate_exit ] && { SERVER_ARGS="$SERVER_ARGS +intermissiontime 8"; CLIENT_ARGS="$CLIENT_ARGS -interwait 999999"; }
    [ "$SCENARIO" = migrate_twice ] && { HEIR=2; OTHERS="3"; LEFT=2; TICS=900; LIMIT=200; } ;;
hosted_bots)
    # like bots, but the server is a player too
    CLIENTS=2; TICS=600; LIMIT=150; SERVER_ARGS="-warp 15 -skill 4 -debug game +bots 1"
    CLIENT_ARGS="-netmove -netfight -debug game"
    HOSTED_PLAYER=1 ;;
crowd)
    CLIENTS=3; TICS=900; LIMIT=200; SERVER_ARGS="-warp 15 -skill 4 -debug game +bots 3"
    CLIENT_ARGS="-netmove -netfight -debug game"
    JOIN_AT=200; JOIN_TICS=300 ;;
long)
    # a few minutes of play through several maps, for slow drift
    CLIENTS=3; TICS=3000; LIMIT=300; SERVER_ARGS="-warp 11 -skill 4 -debug game"
    CLIENT_ARGS="-netmove -netfight -debug game"
    ATTIC="600 exitlevel" ;;
polys)
    # Hexen: every polyobj moves from tic 100 and two clients join while they do
    CLIENTS=1; TICS=700; SERVER_ARGS="-warp 1 -skill 4 -movepolys 100"
    CLIENT_ARGS="-netmove -netfight -movepolys 100"
    JOIN_AT="150 250"; JOIN_TICS=300 ;;
hubs)
    # Hexen: to and fro between two maps of a hub.  The second client joins while the first map
    # is stored away, so it must be given that too.
    CLIENTS=1; TICS=900; LIMIT=200; SERVER_ARGS="-warp 1 -skill 4 -debug game -hubtravel 150"
    CLIENT_ARGS="-netmove -netfight -hubtravel 150"
    JOIN_AT=150; JOIN_TICS=500 ;;
classes)
    # Hexen: a fighter, a cleric and a mage with all their weapons, and a fourth who joins
    CLIENTS=3; TICS=1400; LIMIT=200; SERVER_ARGS="-warp 1 -skill 2 -arm 105"
    CLIENT_ARGS="-netmove -netfight -arm 105"
    CLASSES=1; JOIN_AT=400; JOIN_TICS=600 ;;
warp)
    CLIENTS=2; TICS=400; SERVER_ARGS="-warp 11 -skill 4"; CLIENT_ARGS="-netmove -netfight"
    ATTIC="150 map E1M7" ;;
*)
    echo "unknown scenario $SCENARIO"; exit 1 ;;
esac

# the scenarios name Doom's maps (Heretic has the same); Hexen's are MAP01, MAP02...
NEXT_MAP=E1M7
case "$(basename "$IWAD")" in
hexen*)
    NEXT_MAP=MAP02
    SERVER_ARGS=$(echo "$SERVER_ARGS" | sed 's/-warp 1[15]/-warp 1/')
    [ "$SCENARIO" = warp ] && ATTIC="150 map $NEXT_MAP" ;;
esac

# DL_ARGS: more switches for every machine, such as -tracedemo 420:440 -tracefile rnd.txt
# run <working directory> <args>: the engine writes stdout.txt and friends where it runs
run() {
    BIN="$D2/doomlegacy"
    case "$1" in client*) BIN="${DL_CLIENT_DIR:-$D2}/doomlegacy" ;; esac
    mkdir -p "$T/$1" && cd "$T/$1" && shift &&
        HOME="$T/home" XDG_RUNTIME_DIR=/tmp SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
            exec timeout "$LIMIT" "$BIN" -headless -nosound -iwad "$IWAD" \
            -file "$D2/legacy.wad" $PWAD $DL_ARGS "$@"
}

set --
[ "$KICKED_AT" ] && set -- -attic "$KICKED_AT" "kick 2"
[ "$ATTIC" ] && set -- -attic "${ATTIC%% *}" "${ATTIC#* }"
# the server starts when this many players are in
PLAYERS=$CLIENTS
[ "$SCENARIO" = split ] && PLAYERS=$((CLIENTS + 1))
HOSTED="-dedicated"
if [ "$HOSTED_PLAYER" ]; then
    PLAYERS=$((CLIENTS + 1))
    HOSTED="-netmove -netfight"
fi
if [ "$HOSTQUIT" ]; then
    PLAYERS=$((CLIENTS + 1)) # the host plays too
    HOSTED="-netmove -netfight"
    [ "$SCENARIO" != migrate_crash ] && set -- -attic "$HOSTQUIT" "quit"
    [ "$SCENARIO" = migrate_exit ] && set -- -attic "$HOSTQUIT" "exitlevel; wait 70; quit"
fi
run server -statedump "$T/server.txt" $HOSTED -server "$PLAYERS" -port "$PORT" -netpace 28 \
    -maxtics $((TICS * 3)) $SERVER_ARGS "$@" >"$T/server.log" 2>&1 &
SP=$!
i=0
# a dedicated server prints to the console, a playing one to stdout.txt
while ! grep -qs "ENet server initialized" "$T/server.log" "$T/server/stdout.txt"; do
    i=$((i + 1))
    if [ "$i" -ge 80 ] || ! kill -0 "$SP" 2>/dev/null; then
        echo "FAIL: server never opened the ENet socket"
        cat "$T/server.log"
        exit 1
    fi
    sleep 0.25
done

CONNECT=$PORT
if [ "$DL_NETSIM" ]; then
    CONNECT=$((PORT + 1))
    # shellcheck disable=SC2086
    python3 "$HERE/udp_proxy.py" "$CONNECT" "$PORT" $DL_NETSIM >"$T/proxy.log" 2>&1 &
    PP=$!
    i=0
    until grep -q ready "$T/proxy.log" 2>/dev/null; do
        i=$((i + 1))
        [ "$i" -lt 80 ] && kill -0 "$PP" 2>/dev/null || { echo "FAIL: no proxy"; exit 1; }
        sleep 0.25
    done
fi

# client <number> <map tics to run before it quits>
client() {
    number=$1
    tics=$2
    shift 2
    # vote: the second player never presses anything between the levels
    [ "$SCENARIO" = vote ] && [ "$number" = 2 ] && set -- -interwait 999999 "$@"
    [ "$REPAIR" ] && [ "$number" = 2 ] && set -- -desync 150 "$REPAIR" "$@"
    [ "$CLASSES" ] && set -- -pclass $(((number - 1) % 3)) "$@"
    [ "$SCENARIO" = split ] && [ "$number" = 1 ] && set -- -splitscreen "$@"
    # the first one in will be the next host: it listens here, and stays to the end
    if [ "$HOSTQUIT" ]; then
        set -- -port $((PORT + 2 + number)) "$@"
        [ "$number" = "$HEIR" ] && tics=$((tics + 300))
        [ "$SCENARIO" = migrate_twice ] && [ "$number" = 1 ] && set -- -attic 500 "quit" "$@"
    fi
    run "client$number" -statedump "$T/client$number.txt" -clientdump $CLIENT_ARGS \
        -connect "127.0.0.1:$CONNECT" -maxtics "$tics" "$@" >"$T/client$number.log" 2>&1 &
    CP="$CP $!"
}

if [ "$KICKED_AT" ]; then
    client 1 "$TICS" -attic 100 "kill me"
    STAYER=$!
    # the second one must be player 2
    i=0
    until grep -q "(player 1)" "$T/server.log" 2>/dev/null || [ "$i" -ge 80 ]; do
        i=$((i + 1))
        sleep 0.25
    done
    client 2 "$TICS"
elif [ "$HOSTQUIT" ]; then
    # One at a time: their player numbers say who hosts next.  A playing host's log is buffered,
    # so there is nothing to wait for; the game does not start before the last one is in.
    n=1
    while [ "$n" -le "$CLIENTS" ]; do
        client "$n" "$TICS"
        sleep 2
        n=$((n + 1))
    done
    if [ "$SCENARIO" = migrate_crash ]; then
        i=0
        until grep -q "^T $HOSTQUIT " "$T/server.txt" 2>/dev/null || [ "$i" -ge 240 ]; do
            i=$((i + 1))
            sleep 0.25
        done
        pkill -9 -P "$SP" 2>/dev/null || true
        kill -9 "$SP" 2>/dev/null || true
    fi
else
    n=1
    while [ "$n" -le "$CLIENTS" ]; do
        client "$n" "$TICS"
        n=$((n + 1))
    done
fi
n=$CLIENTS
for at in $JOIN_AT; do
    i=0
    while ! grep -q "^T $at " "$T/server.txt" 2>/dev/null; do
        i=$((i + 1))
        if [ "$i" -ge 240 ] || ! kill -0 "$SP" 2>/dev/null; then
            echo "FAIL: the server never reached tic $at"
            echo "server's last: $(grep '^T ' "$T/server.txt" 2>/dev/null | tail -n 1)"
            tail -n 15 "$T/server.log" "$T/server/stdout.txt" 2>/dev/null
            exit 1
        fi
        sleep 0.25
    done
    n=$((n + 1))
    client "$n" "$JOIN_TICS"
done
# a kicked client goes back to its title screen and stays there
for p in ${STAYER:-$CP}; do wait "$p" || true; done
[ "$STAYER" ] && kill $CP 2>/dev/null
# the server has nobody left to play with
kill "$SP" 2>/dev/null || true
wait "$SP" 2>/dev/null || true
CP=""; SP=""

# told <client number> <text>: did that client see the message?
told() {
    grep -qF "$2" "$T/client$1.log" "$T/client$1/stdout.txt" 2>/dev/null
}

# Every T line (tic, random index) and M line (player or monster) must be the server's.
# compare <client number> <map tics it ran>: from its first tic, block for block.  Tic numbers
# start over when a level restarts (and when a kicked client plays the title demo), so a block is
# found by what it says, not by its number.
compare() {
    # a machine that never got into the game: say what it and the server printed
    if ! grep -q "^T " "$T/client$1.txt" 2>/dev/null; then
        echo "--- client $1"; tail -n 15 "$T/client$1.log"; tail -n 15 "$T/client$1/stdout.txt" 2>/dev/null
        echo "--- server"; tail -n 15 "$T/server.log"
    fi
    awk -v tics="$2" -v who="client $1" '
    FNR == 1 { file++ }
    /^T / { if (file == 1) ns++; else nc++ }
    /^[TM] / {
        if (file == 1) server[ns] = server[ns] $0 "\n"
        else client[nc] = client[nc] $0 "\n"
    }
    END {
        if (nc < tics) { print "FAIL: " who " ran only " (nc + 0) " tics"; exit 1 }
        for (first = 1; first <= ns; first++)
            if (server[first] == client[1]) break
        if (first > ns) {
            printf "FAIL: the server never had the first tic of %s:\n%s", who, client[1]
            exit 1
        }
        for (i = 1; i <= tics; i++) {
            s = server[first + i - 1]
            if (client[i] != s) {
                printf "FAIL: %s differs from the server\nserver:\n%s%s:\n%s", who, s, who, client[i]
                exit 1
            }
        }
        if (index(client[tics], "M 1 ") == 0) { print "FAIL: no players"; exit 1 }
    }
    ' "$T/server.txt" "$T/client$1.txt"
}

# tail <client number> <tics>: the last tics it ran are the server's again
same_at_end() {
    awk -v tics="$2" '
    FNR == 1 { file++ }
    /^T / { if (file == 1) ns++; else nc++ }
    /^[TM] / {
        if (file == 1) server[ns] = server[ns] $0 "\n"
        else client[nc] = client[nc] $0 "\n"
    }
    END {
        for (first = 1; first <= ns; first++)
            if (server[first] == client[nc - tics + 1]) break
        for (i = 0; i < tics; i++)
            if (server[first + i] != client[nc - tics + 1 + i]) exit 1
    }
    ' "$T/server.txt" "$T/client$1.txt"
}

if [ "$REPAIR" ]; then
    compare 1 "$TICS" || exit 1
    grep -q "desync:" "$T/client2/stdout.txt" || { echo "FAIL: nothing was spoiled"; exit 1; }
    grep -q "Consistency failure" "$T/server.log" || { echo "FAIL: no fault was noticed"; exit 1; }
    ! grep -q "Kick node" "$T/server.log" ||
        { echo "FAIL: the player was kicked"; grep -E "Consistency|Repair|Kick|savegame" "$T/server.log" | head -30; exit 1; }
    same_at_end 2 300 || {
        echo "FAIL: client 2 is still different at the end"
        grep -E "Consistency|Repair|Kick|savegame" "$T/server.log" | head -30; exit 1; }
    echo "PASS: client 2 was repaired"
    exit 0
fi

if [ "$HOSTQUIT" ]; then
    grep -qF "You are the host now" "$T/client$HEIR.log" "$T/client$HEIR/stdout.txt" ||
        { echo "FAIL: client $HEIR never took over"; tail -n 8 "$T/client$HEIR.log"; exit 1; }
    died=$(grep "^T " "$T/server.txt" | tail -n 1 | cut -d' ' -f2)
    [ "$died" -lt $((HOSTQUIT + 150)) ] || { echo "FAIL: the host was still there at tic $died"; exit 1; }
    ! grep -qhs "Consistency failure" "$T/server.log" "$T/server/stdout.txt" "$T/client$HEIR.log" "$T/client$HEIR/stdout.txt" ||
        { echo "FAIL: the machines disagreed"; grep -hs -m4 "Consistency failure" "$T/server.log" "$T/server/stdout.txt" "$T/client$HEIR.log" "$T/client$HEIR/stdout.txt"; exit 1; }
    # from here the new host is the reference
    cp "$T/client$HEIR.txt" "$T/server.txt"
    for n in $OTHERS; do
        t=$(grep -c "^T " "$T/client$n.txt")
        [ "$t" -ge "$TICS" ] || { echo "FAIL: client $n stopped after $t tics"; tail -n 8 "$T/client$n.log"; exit 1; }
        same_at_end "$n" 300 || { echo "FAIL: client $n differs from the new host"; exit 1; }
    done
    last=$(grep "^T " "$T/server.txt" | tail -n 1 | cut -d' ' -f2)
    [ "$last" -ge $((HOSTQUIT + 300)) ] || { echo "FAIL: the game ended at tic $last"; exit 1; }
    # the old host's own player is gone, everyone else is there
    grep -qhF "goes on with $LEFT players" "$T/client$HEIR.log" "$T/client$HEIR/stdout.txt" ||
        { echo "FAIL: not $LEFT players:"; grep -h "goes on with" "$T/client$HEIR.log" "$T/client$HEIR/stdout.txt"; exit 1; }
    echo "PASS: the game went on with client $HEIR as host"
    exit 0
fi

if [ "$KICKED_AT" ]; then
    compare 1 "$TICS" || exit 1
    compare 2 $((KICKED_AT - 50)) || exit 1
    told 1 "has been kicked" || { echo "FAIL: client 1 was not told of the kick"; exit 1; }
else
    n=1
    while [ "$n" -le "$CLIENTS" ]; do
        compare "$n" "$TICS" || exit 1
        # the server waited for it, so it was there from the start
        head -n 1 "$T/client$n.txt" | grep -q "^T 1 " ||
            { echo "FAIL: client $n was not there from the start"; exit 1; }
        n=$((n + 1))
    done
fi
n=$CLIENTS
for at in $JOIN_AT; do
    n=$((n + 1))
    compare "$n" "$JOIN_TICS" || exit 1
    # it must have joined a game that was already running
    # (in maps it arrives between two levels, so its first tic is the next level's first)
    [ "$SCENARIO" = maps ] || [ "$SCENARIO" = hubs ] ||
        awk -v at="$at" '/^T / { if ($2 <= at) exit 1; exit 0 }' "$T/client$n.txt" ||
        { echo "FAIL: client $n did not join a running game"; exit 1; }
done

if [ "$SCENARIO" = hubs ]; then
    [ "$(grep -a -m1 -o "Loading map MAP0." "$T/client2/stdout.txt")" = "Loading map MAP02" ] ||
        { echo "FAIL: client 2 did not join while the first map was stored"; exit 1; }
    [ "$(cat "$T/server.log" "$T/server/stdout.txt" 2>/dev/null | grep -a -c "Loading a hubsave")" -ge 3 ] ||
        { echo "FAIL: no travel back to a stored map"; exit 1; }
fi

if [ "$SCENARIO" = maps ] || [ "$SCENARIO" = warp ]; then
    # the clients must really have been through the level changes
    [ "$(grep -c "^T 1 " "$T/client1.txt")" -ge 3 ] ||
        { echo "FAIL: client 1 did not get through two level changes"; exit 1; }
    if [ "$SCENARIO" = warp ]; then
        grep -q "Loading map $NEXT_MAP" "$T/client1/stdout.txt" ||
            { echo "FAIL: client 1 never went to $NEXT_MAP"; exit 1; }
    else
        grep -q "when the next level has started" "$T/server.log" ||
            { echo "FAIL: client 3 did not join between two levels"; exit 1; }
    fi
fi

# the server compares each client's checksum of the world with its own all along
if [ "$SCENARIO" = orders ]; then
    grep -q "monsters killed" "$T/server.log" || { echo "FAIL: the server killed no monsters"; exit 1; }
fi
if [ -z "$REPAIR" ] && grep -q "Consistency failure" "$T/server.log"; then
    echo "FAIL: the consistency check found a fault:"
    grep -m3 "Consistency failure" "$T/server.log"
    exit 1
fi

# logged <text>: did the server and the first client both write it?
logged() {
    grep -qF "$1" "$T/server.log" && { told 1 "$1"; }
}
if [ "$SCENARIO" = maps ]; then
    logged "everyone wants to skip" || { echo "FAIL: the players did not vote to skip"; exit 1; }
fi
if [ "$SCENARIO" = vote ]; then
    grep -q "^T 1 " "$T/client1.txt" && [ "$(grep -c "^T 1 " "$T/client1.txt")" -ge 2 ] ||
        { echo "FAIL: client 1 never got to the next level"; exit 1; }
    logged "1 of 2 want to skip" || { echo "FAIL: the one vote was not counted"; exit 1; }
    logged "intermission time is up" || { echo "FAIL: the timer did not end it"; exit 1; }
    ! logged "everyone wants to skip" || { echo "FAIL: one vote was enough"; exit 1; }
fi

# the others are told who joins and leaves, a joiner not about those who were there before it
if [ "$SCENARIO" = join ]; then
    for p in 2 3; do
        told 1 "entered the game (player $p)" ||
            { echo "FAIL: client 1 was not told that player $p joined"; exit 1; }
    done
    told 1 "left the game" || { echo "FAIL: client 1 was not told that a player left"; exit 1; }
    ! told 2 "entered the game (player 1)" ||
        { echo "FAIL: client 2 was told of a player who was there before it"; exit 1; }
fi

echo "PASS: $CLIENTS client(s) identical to the server for $TICS tics"

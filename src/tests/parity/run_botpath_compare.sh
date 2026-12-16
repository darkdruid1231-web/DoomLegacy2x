#!/bin/bash
# Compare B_FindNextNode (1x) with BotNodes::FindPath (2x) on one stock map: a seeded set of
# start/destination pairs taken from the node graph (plus a repeated query and a start==dest one).
# usage: run_botpath_compare.sh <DOOM1.WAD> <1x dir> <2x dir> [episode=1] [map=1] [queries=40]
set -e
: "${DISPLAY:=:77}"; export DISPLAY
IWAD=$(readlink -f "$1"); D1=$(readlink -f "$2"); D2=$(readlink -f "$3"); EP=${4:-1}; MAP=${5:-1}; NQ=${6:-40}
W=$(mktemp -d); : > "$W/x.cfg"
# the node positions for the queries come from a 2x graph dump (the graph itself is compared by run_botnodes_compare.sh)
( cd "$W" && timeout 120 "$D2/doomlegacy" -headless -maxtics 3 -statedump s0.txt -botnodes n0.txt -iwad "$IWAD" -file "$D2/legacy.wad" -nosound -warp $((EP * 10 + MAP)) >/dev/null 2>&1 || true )
Q=$(python3 - "$W/n0.txt" "$NQ" <<'PY'
import random, sys
nodes = [tuple(map(int, l.split()[1:3])) for l in open(sys.argv[1]) if l.startswith("N ")]
r = random.Random(97)
q = []
for i in range(int(sys.argv[2])):
    a, b = r.choice(nodes), r.choice(nodes)
    q.append("%d,%d,%d,%d" % (a + b))
q.insert(1, q[0])                       # the same route twice: 1x's stale total_cost must not matter
q.append("%d,%d,%d,%d" % (nodes[0] + nodes[0]))   # start == destination
print(";".join(q))
PY
)
( cd "$D1" && DL_BOTPATH="$W/p1.txt" DL_BOTPATHQ="$Q" DL_STATEDUMP="$W/s1.txt" DL_MAXTICS=3 SDL_AUDIODRIVER=dummy XDG_RUNTIME_DIR=/tmp timeout 120 ./doomlegacy -iwad "$IWAD" -nosound -warp $EP $MAP +exec "$W/x.cfg" >/dev/null 2>&1 || true )
( cd "$W" && timeout 120 "$D2/doomlegacy" -headless -maxtics 3 -statedump s2.txt -botpath p2.txt -botpathq "q$Q" -iwad "$IWAD" -file "$D2/legacy.wad" -nosound -warp $((EP * 10 + MAP)) >/dev/null 2>&1 || true )
echo "path dumps in $W"
[ -s "$W/p1.txt" ] && [ -s "$W/p2.txt" ] || { echo "no path dump"; exit 1; }
FOUND=$(grep -c "^Q .* 1$" "$W/p1.txt" || true); TOTAL=$(grep -c "^Q" "$W/p1.txt")
if cmp -s "$W/p1.txt" "$W/p2.txt"; then
    echo "bot paths agree: $TOTAL queries ($FOUND found), $(grep -c '^P' "$W/p1.txt") path nodes"
else
    echo "bot paths DIFFER"; diff "$W/p1.txt" "$W/p2.txt" | head -20; exit 1
fi

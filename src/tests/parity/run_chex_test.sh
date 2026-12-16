#!/bin/sh
# Chex Quest end to end: the iwad is recognised (by its lumps, whatever the file name), and the
# map names, the one episode and the end of the game after E1M5 are Chex Quest's.
# Usage: run_chex_test.sh <chex.wad> <2x dir>
# 1x reference: d_main.c GDESC_chex1, p_chex.c Chex1_PatchEngine (HUSTR_E1M*), m_menu.c
# (episode names), g_game.c (the original ends at E1M5, "!modifiedgame").
IWAD="$1"
D2="$2"
[ -f "$IWAD" ] && [ -x "$D2/doomlegacy" ] && [ -f "$D2/legacy.wad" ] && command -v python3 >/dev/null || exit 77

T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

# a PWAD, the game is then modified
python3 - "$T" <<'PY'
import struct, sys
d = b'map E7M7 { levelname = "no map" }'
open(sys.argv[1] + '/p.wad', 'wb').write(
    struct.pack('<4sii', b'PWAD', 1, 12 + len(d)) + d + struct.pack('<ii8s', 12, len(d), b'UMAPINFO'))
PY

run() {
    warp="$1"; shift
    (cd "$D2" && HOME="$T" ./doomlegacy -headless -iwad "$IWAD" -file legacy.wad "$@" -nosound -warp "$warp" \
        -maxtics 3 -mapinfodump "$T/mi.txt" >/dev/null 2>&1) || { echo "run failed: $warp $*"; exit 1; }
}
expect() {
    grep -qx "$1" "$T/mi.txt" || { echo "missing '$1' in:"; cat "$T/mi.txt"; exit 1; }
}

run 11
expect "nicename E1M1: Landing Zone"
expect "nextlevel 12"
expect "episode 1 E1M1 | Rescue on Baziok | "
[ "$(grep -c '^episode ' "$T/mi.txt")" = 1 ] || { echo "more than one episode"; cat "$T/mi.txt"; exit 1; }

run 15
expect "nicename E1M5: Caverns of Bazoik"
expect "nextlevel 16"
expect "exitnormal -1"   # the original game ends here
expect "exitsecret -1"

run 15 +deathmatch 1
expect "exitnormal 16"   # not in deathmatch: 1x G_DoCompleted goes on to E1M6

run 15 -file "$T/p.wad"
expect "exitnormal 16"   # with a PWAD the game goes on

run 11
expect "exitnormal 12"
echo "chex ok"

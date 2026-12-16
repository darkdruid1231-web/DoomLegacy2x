#!/bin/sh
# UMAPINFO end to end: a PWAD with a UMAPINFO lump changes the MapInfo of E1M1 and the episodes.
# Usage: run_umapinfo_test.sh <DOOM1.WAD> <2x dir>
# 1x reference: umapinfo.c UMI_Load_LevelInfo (author, music, skytexture, exitpic, partime)
# and G_Do_umapinfo (next, endgame).
IWAD="$1"
D2="$2"
[ -f "$IWAD" ] && [ -x "$D2/doomlegacy" ] && [ -f "$D2/legacy.wad" ] && command -v python3 >/dev/null || exit 77

T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

python3 - "$T" <<'PY'
import struct, sys
t = sys.argv[1]
def wad(name, text):
    d = text.encode()
    open(f'{t}/{name}', 'wb').write(
        struct.pack('<4sii', b'PWAD', 1, 12 + len(d)) + d + struct.pack('<ii8s', 12, len(d), b'UMAPINFO'))
wad('a.wad', '''
map E1M1
{
  levelname = "Test Hangar"
  author = "Tester"
  skytexture = "SKY3"
  music = "D_E1M3"
  exitpic = "INTERPIC"
  levelpic = "WILV01"
  partime = 5
  next = "E1M3"
  nextsecret = "E1M9"
}
map E1M5 { nextsecret = "E1M2" } 
map E7M7 { levelname = "not a map of this wad" }
''')
wad('b.wad', '''
map E1M1
{
  label = clear
  levelname = "No Label"
  endgame = true
  episode = clear
}
map E1M2 { episode = "M_NEW1", "New One", "n" }
''')
PY

run() {
    (cd "$D2" && HOME="$T" ./doomlegacy -headless -iwad "$IWAD" -file legacy.wad "$@" -nosound -warp 11 \
        -maxtics 3 -mapinfodump "$T/mi.txt" >/dev/null 2>&1) || { echo "run failed: $*"; exit 1; }
}
expect() {
    grep -qx "$1" "$T/mi.txt" || { echo "missing '$1' in:"; cat "$T/mi.txt"; exit 1; }
}

run
expect "nicename E1M1: Hangar"
expect "nextlevel 12"
expect "secretlevel 19"
expect "episode 4 E4M1 | Thy Flesh Consumed | M_EPI4"

run -file "$T/a.wad"
expect "nicename E1M1: Test Hangar" # the default label is the map name
expect "author Tester"
expect "sky1 SKY3"
expect "music D_E1M3"
expect "interpic INTERPIC"
expect "namepic WILV01"
expect "partime 5"
expect "nextlevel 13"
expect "secretlevel 19" # E1M9 is a number that exists, 1x does not check either
expect "episode 4 E4M1 | Thy Flesh Consumed | M_EPI4"

# the later file wins, endgame ends the game after the map and has priority over next
run -file "$T/a.wad" -file "$T/b.wad"
expect "nicename No Label"
expect "nextlevel -1"
expect "secretlevel -1"
expect "author Tester"
expect "episode 1 E1M1 | New One | M_NEW1"

echo "umapinfo test passed"

#!/bin/bash
# Replay the stock DOOM1.WAD demo DEMO<k> in 1x (reference build with ref1x.patch) and in headless 2x
# for N tics and require identical state dumps (player position, monsters, RNG index).
# usage: run_demo_test.sh <DOOM1.WAD> <2x dir> [demo=1] [tics=27]   (1x reference build: $DL_1X_DIR)
# Known gap: after ~tic 28 of DEMO1 the player running down the steps differs slightly (see PARITY_GAPS.md).
[ -n "$DL_1X_DIR" ] || exit 77
IWAD=$(readlink -f "$1"); D1=$(readlink -f "$DL_1X_DIR"); D2=$(readlink -f "$2"); K=${3:-1}; N=${4:-27}
[ -f "$IWAD" ] && [ -x "$D1/doomlegacy" ] && [ -x "$D2/doomlegacy" ] && [ -f "$D2/legacy.wad" ] || exit 77
command -v python3 >/dev/null || exit 77
: "${DISPLAY:=:77}"; export DISPLAY
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
HERE=$(cd "$(dirname "$0")" && pwd)
python3 -I - "$IWAD" "$K" "$W/demo$K.lmp" <<'P' || exit 77
import struct,sys
d=open(sys.argv[1],'rb').read()
n,o=struct.unpack('<ii',d[4:12])
for i in range(n):
    p,s,name=struct.unpack('<ii8s',d[o+16*i:o+16*i+16])
    if name.rstrip(b'\0')==b'DEMO'+sys.argv[2].encode():
        open(sys.argv[3],'wb').write(d[p:p+s]); sys.exit(0)
sys.exit(1)
P
( cd "$W" && DL_STATEDUMP="$W/s1.txt" DL_MAXTICS=$N SDL_AUDIODRIVER=dummy XDG_RUNTIME_DIR=/tmp timeout 120 "$D1/doomlegacy" -iwad "$IWAD" -file "$D1/legacy.wad" -nosound -playdemo demo$K >/dev/null 2>&1 || true )
( cd "$W" && timeout 120 "$D2/doomlegacy" -headless -maxtics $N -statedump s2.txt -iwad "$IWAD" -file "$D2/legacy.wad" -nosound -playdemo demo$K >/dev/null 2>&1 || true )
[ -s "$W/s1.txt" ] && [ -s "$W/s2.txt" ] || { echo "FAIL: missing dump"; exit 1; }
python3 "$HERE/compare_dumps.py" "$W/s1.txt" "$W/s2.txt"

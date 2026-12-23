#!/bin/bash
# Which P_Random calls differ at one tic? Prints vanilla (left) and 2.x (right) callers side by side.
# Use it after run_raven_synth_test.sh / run_hexen_synth_test.sh reports "RNG diverges at tic N" (run those with
# KEEP_DIR=<dir> so demo.wad is kept).
#
# usage: raven_callers.sh <heretic|hexen> <2x build dir> <KEEP_DIR> <tic> [extra args for both engines, e.g. -deathmatch]
#   DL_HERETIC_WAD / DL_HEXEN_WAD    the IWAD
#   DL_CHOCOLATE_HERETIC / _HEXEN    chocolate built with chocolate_raven_dump.patch AND chocolate_raven_rng_callers.patch
#                                    (and not stripped: the names come from addr2line on its symbols)
# The tic is the 2.x label (vanilla leveltime+1). Left column: vanilla index and function. Right: 2.x index and function.
# A line that is only on one side is the extra or missing roll; read the function names around it.
G=$1; D2=$(readlink -f "$2"); W=$(readlink -f "$3"); T=$4; shift 4
if [ "$G" = heretic ]; then IWAD=$DL_HERETIC_WAD; CH=$DL_CHOCOLATE_HERETIC; else IWAD=$DL_HEXEN_WAD; CH=$DL_CHOCOLATE_HEXEN; fi
IWAD=$(readlink -f "$IWAD"); CH=$(readlink -f "$CH")
[ -f "$W/demo.wad" ] || { echo "no $W/demo.wad (run the synth test with KEEP_DIR=$W)"; exit 1; }
# chocolate is a PIE: with ASLR off the executable loads at 0x555555554000, so the printed return address minus that
# is a file offset addr2line understands
BASE=$((0x555555554000))
( cd "$W" && HX_W=$T HOME="$W" SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 300 setarch -R "$CH" -iwad "$IWAD" \
    -file demo.wad -nosound -nomusic -demoextend "$@" -timedemo XDEMO 2>&1 >/dev/null ) | grep -a "^RC" | \
  while read -r _ _ addr idx _; do
    echo "${idx#idx=} $(addr2line -f -e "$CH" "$(printf '0x%x' $((addr - BASE)))" | head -1)"
  done > "$W/callers_vanilla.txt"
( cd "$W" && HOME="$W" timeout 300 "$D2/doomlegacy" -headless -nosound -iwad "$IWAD" -file "$D2/legacy.wad" -file demo.wad \
    -maxtics $((T + 2)) -statedump "$W/callers_2x_dump.txt" -demoextend "$@" -tracedemo $T:$T -tracefile "$W/callers_2x.tr" \
    -tracemonsters -playdemo XDEMO >/dev/null 2>&1 )
grep -a "^RNG" "$W/callers_2x.tr" | awk '{print $3,$5}' | sed 's/(.*//;s/+0x.*//' > "$W/callers_2x.txt"
paste -d'|' "$W/callers_vanilla.txt" "$W/callers_2x.txt" | column -t -s'|'

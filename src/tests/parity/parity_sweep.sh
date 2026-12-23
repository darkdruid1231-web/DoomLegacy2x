#!/bin/bash
# Run many random-input parity cases in parallel and print one table: which ones are in sync, and for the ones that are
# not, the first tic that differs and the first actor that differs.
#
# usage: parity_sweep.sh <heretic|hexen> <2x build dir> <spec>...
#   heretic spec  EPISODE:MAP:SEED      e.g. 3:2:34
#   hexen spec    MAP:SEED              e.g. 7:8
#   A MAP or SEED may be a range:  1:1-9:5   (episode 1, maps 1 to 9, seed 5);  1-13:4   (Hexen maps 1 to 13, seed 4)
# Environment (all optional):
#   TICS=1500 SKILL=3 PLAYERS=1 DM=0 (Heretic deathmatch) CLASS=0 (Hexen: 0 fighter, 1 cleric, 2 mage)
#   JOBS=<n>        parallel cases (default: the CPU count)
#   OUT=<dir>       results (default ./sweep_out): results.tsv, and one directory per failing case with demo.wad and
#                   the two dumps (passing cases are deleted unless KEEP_ALL=1)
#   REF_CACHE=<dir> vanilla dumps are cached here (default $OUT/refcache), so a second sweep after a 2.x change only
#                   reruns 2.x
# Inputs as for run_raven_synth_test.sh / run_hexen_synth_test.sh (DL_HERETIC_WAD, DL_CHOCOLATE_HERETIC, ...).
# Quick check after every change: TICS=300 with a few dozen cases. Before a commit: the ctest, then a wider sweep.
# Exit 0 if every case is in sync, 1 if one is not, 77 if the inputs are missing.
G=$1; D2=$(readlink -f "$2"); shift 2
[ "$G" = heretic ] || [ "$G" = hexen ] || { sed -n 2,19p "$0"; exit 2; }
[ $# -gt 0 ] || { sed -n 2,19p "$0"; exit 2; }
HERE=$(cd "$(dirname "$0")" && pwd)
export TICS=${TICS:-1500} SKILL=${SKILL:-3} PLAYERS=${PLAYERS:-1} DM=${DM:-0} CLASS=${CLASS:-0}
JOBS=${JOBS:-$(nproc 2>/dev/null || echo 2)}
OUT=$(mkdir -p "${OUT:-sweep_out}" && cd "${OUT:-sweep_out}" && pwd)
export REF_CACHE=${REF_CACHE:-$OUT/refcache}
export G D2 HERE OUT KEEP_ALL
expand() { # 3-5 -> 3 4 5, 7 -> 7
    case $1 in *-*) seq "${1%-*}" "${1#*-}" ;; *) echo "$1" ;; esac
}
: > "$OUT/cases.txt"
for spec in "$@"; do
    IFS=: read -r a b c <<< "$spec"
    if [ "$G" = heretic ]; then
        for m in $(expand "$b"); do for s in $(expand "$c"); do echo "$a $m $s" >> "$OUT/cases.txt"; done; done
    else
        for m in $(expand "$a"); do for s in $(expand "$b"); do echo "$m $s" >> "$OUT/cases.txt"; done; done
    fi
done
one() {
    local id dir r
    id=${G}_$(echo "$*" | tr ' ' '_'); dir=$OUT/$id
    rm -rf "$dir"
    if [ "$G" = heretic ]; then
        r=$(KEEP_DIR=$dir "$HERE/run_raven_synth_test.sh" "$D2" "$1" "$2" "$3" "$TICS" "$SKILL" "$PLAYERS" "$DM" 2>&1 | tail -1); rc=$?
    else
        r=$(KEEP_DIR=$dir "$HERE/run_hexen_synth_test.sh" "$D2" "$1" "$2" "$TICS" "$SKILL" "$CLASS" "$PLAYERS" 2>&1 | tail -1); rc=$?
    fi
    case $r in
    "in sync"*)
       n=${r#in sync for }; n=${n% tics}
       # vanilla ends a demo early when the player dies and -demoextend cannot continue (a reload); say so
       if [ "$n" -lt $((TICS * 9 / 10)) ] 2>/dev/null; then r="$r (SHORT: the run ended before $TICS)"; fi
       printf '%s\tok\t%s\n' "$id" "$r" ;;
    FAIL*) printf '%s\tDIFF\t%s\n' "$id" "$r" ;;
    *) a=$(python3 -I "$HERE/actor_diff.py" "$dir/s2.txt" "$dir/ref.txt" --max 1 2>&1 | head -2 | tr '\n' ' ')
       printf '%s\tDIFF\t%s | %s\n' "$id" "$r" "$a" ;;
    esac > "$dir.result" 2>/dev/null || true
    [ -s "$dir.result" ] || printf '%s\tDIFF\t%s\n' "$id" "$r" > "$dir.result"
    if grep -q "	ok	" "$dir.result" && [ -z "$KEEP_ALL" ]; then rm -rf "$dir"; fi
    cat "$dir.result"
}
export -f expand one
# a skipped case (missing inputs) must not look like a pass
if [ "$G" = heretic ]; then probe=$("$HERE/run_raven_synth_test.sh" "$D2" 1 1 1 5 2>&1 | tail -1; echo "rc=${PIPESTATUS[0]}")
else probe=$("$HERE/run_hexen_synth_test.sh" "$D2" 1 1 5 2>&1 | tail -1; echo "rc=${PIPESTATUS[0]}"); fi
case $probe in *rc=77*) echo "inputs missing (see the header of this script)"; exit 77 ;; esac
xargs -a "$OUT/cases.txt" -P "$JOBS" -L 1 bash -c 'one $0 $@' > "$OUT/results.tsv"
sort -o "$OUT/results.tsv" "$OUT/results.tsv"
cut -f1-3 "$OUT/results.tsv" | column -t -s$'\t'
n=$(wc -l < "$OUT/results.tsv"); bad=$(grep -c "	DIFF	" "$OUT/results.tsv")
echo "$((n - bad)) of $n in sync ($OUT/results.tsv; failing cases kept in $OUT/<id>/)"
[ "$bad" -eq 0 ]

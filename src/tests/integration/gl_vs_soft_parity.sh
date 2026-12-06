#!/usr/bin/env bash
# OpenGL-vs-software parity test (guards the bug where render_opengl remapped
# linedef vertices to renumbered GL vertices, scrambling collision geometry).
#
# For each map it runs the engine twice with -statedump (software, then -opengl)
# and requires: identical linedef geometry hash ("E geom linehash=..."), and
# identical player trajectory under a forced walk (-dumpwalk).
#
# Usage: gl_vs_soft_parity.sh <doomlegacy binary>
# Environment: DOOMLEGACY_IWAD (DOOM2.WAD), optional DOOMLEGACY_PHOBIA (phobiata.wad)
# Exit 77 = skipped.
set -u
BIN="${1:?usage: $0 <doomlegacy binary>}"
IWAD="${DOOMLEGACY_IWAD:-}"
PWAD="${DOOMLEGACY_PHOBIA:-}"
skip() { echo "SKIP: $*"; exit 77; }
[[ -x "$BIN" ]] || skip "engine binary not found: $BIN"
[[ -f "$IWAD" ]] || skip "set DOOMLEGACY_IWAD to DOOM2.WAD"
[[ -f "$(dirname "$BIN")/legacy.wad" ]] || skip "legacy.wad missing next to the binary"
RUN=()
if [[ -z "${DISPLAY:-}" ]]; then
    command -v xvfb-run >/dev/null || skip "no DISPLAY and no xvfb-run"
    RUN=(xvfb-run -a -s "-screen 0 1024x768x24")
fi
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
cd "$(dirname "$BIN")" || exit 1

run() { # tag, extra-args..., (writes $TMP/<tag>.log)
    local tag="$1"; shift
    LIBGL_ALWAYS_SOFTWARE=1 SDL_AUDIODRIVER=dummy timeout 200 "${RUN[@]}" "$BIN" \
        -iwad "$IWAD" -skill 3 -nosound -statedump "$TMP/$tag.log" \
        -dumpevery 1 -dumpmaxtic 330 -dumpwalk 120 -dumpfwd 40 "$@" >/dev/null 2>&1
}
player() { awk '$1=="A" && $3==1 {print $2,$5,$6,$7,$NF}' "$1"; }
geom()   { grep -o 'linehash=[0-9a-f]*' "$1"; }

fail=0
check() { # label, extra-args...
    local label="$1"; shift
    run soft "$@"; run gl "$@" -opengl
    local gs gg
    gs="$(geom "$TMP/soft.log")"; gg="$(geom "$TMP/gl.log")"
    if [[ -z "$gs" || "$gs" != "$gg" ]]; then
        echo "FAIL $label: linedef geometry differs ($gs vs $gg)"; fail=1; return
    fi
    if ! diff <(player "$TMP/soft.log") <(player "$TMP/gl.log") >/dev/null; then
        echo "FAIL $label: player trajectory differs between software and OpenGL"; fail=1; return
    fi
    echo "ok   $label"
}

for m in 1 2 4 7 15; do check "DOOM2 MAP$m" -warp $m; done
[[ -f "$PWAD" ]] && check "Phobia MAP01" -file "$PWAD" -warp 1
exit $fail

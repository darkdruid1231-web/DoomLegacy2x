#!/usr/bin/env bash
# Regression test for issue #35 (Phobia wad backwards compatibility).
#
# Runs the engine headless on DOOM2.WAD + phobiata.wad with -statedump and checks
# the behaviours that broke when DEHACKED lumps were read from the wrong file:
#   - the intro script's teleport succeeds (was "teleport-blocked" by monsters)
#   - the "Welcome to Phobia..." tip fires
#   - no FraggleScript errors are raised
#
# Usage: phobia_regression.sh <doomlegacy binary>
# Environment:
#   DOOMLEGACY_IWAD     path to DOOM2.WAD            (test is skipped if unset/missing)
#   DOOMLEGACY_PHOBIA   path to phobiata.wad         (test is skipped if unset/missing)
# Needs legacy.wad next to the binary. Uses xvfb-run when there is no display.
# Exit 77 means "skipped" (see SKIP_RETURN_CODE in tests/CMakeLists.txt).
set -u

BIN="${1:?usage: $0 <doomlegacy binary>}"
IWAD="${DOOMLEGACY_IWAD:-}"
PWAD="${DOOMLEGACY_PHOBIA:-}"

skip() { echo "SKIP: $*"; exit 77; }

[[ -x "$BIN" ]] || skip "engine binary not found: $BIN"
[[ -f "$IWAD" ]] || skip "set DOOMLEGACY_IWAD to DOOM2.WAD"
[[ -f "$PWAD" ]] || skip "set DOOMLEGACY_PHOBIA to phobiata.wad"
[[ -f "$(dirname "$BIN")/legacy.wad" ]] || skip "legacy.wad missing next to the binary"

RUN=()
if [[ -z "${DISPLAY:-}" ]]; then
    command -v xvfb-run >/dev/null || skip "no DISPLAY and no xvfb-run"
    RUN=(xvfb-run -a -s "-screen 0 1024x768x24")
fi

LOG="$(mktemp)"
trap 'rm -f "$LOG"' EXIT

cd "$(dirname "$BIN")" || exit 1
LIBGL_ALWAYS_SOFTWARE=1 SDL_AUDIODRIVER=dummy timeout 240 "${RUN[@]}" "$BIN" \
    -iwad "$IWAD" -file "$PWAD" -warp 1 -skill 3 -nosound \
    -statedump "$LOG" -dumpevery 0 -dumpmaxtic 300 >/dev/null 2>&1
rc=$?
[[ $rc -eq 0 ]] || { echo "FAIL: engine exited with $rc"; exit 1; }

fail=0
check() { # description, pattern, want (present|absent)
    local n; n=$(grep -c -E "$2" "$LOG")
    if [[ "$3" == present && $n -eq 0 ]] || [[ "$3" == absent && $n -ne 0 ]]; then
        echo "FAIL: $1 (pattern '$2', $n matches, wanted $3)"; fail=1
    else
        echo "ok:   $1"
    fi
}

check "teleport happens"                 '^E [0-9]+ teleport silent='    present
check "teleport is not blocked"          '^E [0-9]+ teleport-blocked'    absent
check "welcome tip is shown"             'timedtip.*Welcome to Phobia'   present
check "no FraggleScript errors"          '^E [0-9]+ scripterr'           absent

exit $fail

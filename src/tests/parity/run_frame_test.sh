#!/bin/bash
# ctest wrapper: one frame, 1.48.18 vs 2.x. Exit 77 when the iwad, the 1x binary,
# or (for gl) a display is missing.
# usage: run_frame_test.sh <scene> <DOOM1.WAD> <2x dir> <common/wads dir> [soft|gl]
# 1x reference build (doomlegacy + legacy.wad): $DL_1X_DIR
SCENE=$1; IWAD=$2; D2=$3; WADS=$4; RENDERER=${5:-soft}
[ -n "$DL_1X_DIR" ] && [ -x "$DL_1X_DIR/doomlegacy" ] && [ -f "$DL_1X_DIR/legacy.wad" ] && \
    [ -f "$IWAD" ] && [ -x "$D2/doomlegacy" ] && [ -f "$D2/legacy.wad" ] || {
    echo "skipped: set DL_1X_DIR and provide DOOM1.WAD"
    exit 77
    }
command -v python3 >/dev/null || exit 77
if [ "$RENDERER" = "gl" ] && [ -z "$DISPLAY" ] && ! command -v xvfb-run >/dev/null; then
    echo "skipped: OpenGL capture needs Xvfb or DISPLAY"
    exit 77
fi
HERE=$(cd "$(dirname "$0")" && pwd)
# Software tries the SDL dummy driver first. OpenGL needs Xvfb or a real display.
if [ -z "$DISPLAY" ] && command -v xvfb-run >/dev/null; then
    exec xvfb-run -a -s "-screen 0 1280x960x24" python3 -I "$HERE/compare_frames.py" run \
        --renderer "$RENDERER" --scene "$SCENE" --iwad "$IWAD" \
        --bin1 "$DL_1X_DIR/doomlegacy" --legacy1 "$DL_1X_DIR/legacy.wad" \
        --bin2 "$D2/doomlegacy" --legacy2 "$D2/legacy.wad" \
        --wads "$WADS" --timeout 180
fi
exec python3 -I "$HERE/compare_frames.py" run \
    --renderer "$RENDERER" --scene "$SCENE" --iwad "$IWAD" \
    --bin1 "$DL_1X_DIR/doomlegacy" --legacy1 "$DL_1X_DIR/legacy.wad" \
    --bin2 "$D2/doomlegacy" --legacy2 "$D2/legacy.wad" \
    --wads "$WADS" --timeout 180

#!/bin/sh
# Packs a Linux build into one AppImage file: the program, legacy.wad, the soundfont and the
# libraries a system may lack.  The C library, the graphics drivers, X11, ALSA and the like
# are the system's own (linuxdeploy's exclude list).
#
#   make_appimage.sh <build folder> <output file>
#
# The build folder must hold doomlegacy, legacy.wad and TimGM6mb.sf2.  Where SDL3 is not a
# system package, set LD_LIBRARY_PATH to its lib folder.  Needs curl.
set -eu

LINUXDEPLOY=1-alpha-20251107-1
LINUXDEPLOY_SHA256=c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d

[ $# -eq 2 ] || { echo "usage: $0 <build folder> <output file>" >&2; exit 2; }
src=$(cd "$(dirname "$0")" && pwd)
build=$(cd "$1" && pwd)
mkdir -p "$(dirname "$2")"
output=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

curl -sSfL --retry 3 -o "$work/linuxdeploy" \
    "https://github.com/linuxdeploy/linuxdeploy/releases/download/$LINUXDEPLOY/linuxdeploy-x86_64.AppImage"
echo "$LINUXDEPLOY_SHA256  $work/linuxdeploy" | sha256sum -c -
chmod +x "$work/linuxdeploy"

# the game looks for its files beside the program
mkdir -p "$work/AppDir/usr/bin"
cp "$build/legacy.wad" "$build/TimGM6mb.sf2" "$src/resources/TimGM6mb-license.txt" \
    "$work/AppDir/usr/bin/"

cd "$work"
# no FUSE in containers; strip is left out as linuxdeploy's own is older than the libraries
APPIMAGE_EXTRACT_AND_RUN=1 NO_STRIP=1 LDAI_OUTPUT="$output" OUTPUT="$output" ./linuxdeploy \
    --appdir AppDir \
    --executable "$build/doomlegacy" \
    --desktop-file "$src/packaging/doomlegacy.desktop" \
    --icon-file "$src/packaging/doomlegacy.png" \
    --output appimage
test -x "$output"

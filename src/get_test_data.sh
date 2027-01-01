#!/bin/sh
# Puts what the tests need beside the program in a build folder: an IWAD (Freedoom stands in for
# Doom), legacy.wad and the soundfont.
#
#   get_test_data.sh <build folder>
set -eu

URL=https://github.com/freedoom/freedoom/releases/download/v0.13.0/freedoom-0.13.0.zip
SHA256=3f9b264f3e3ce503b4fb7f6bdcb1f419d93c7b546f4df3e874dd878db9688f59

[ $# -eq 1 ] || { echo "usage: $0 <build folder>" >&2; exit 2; }
src=$(dirname "$0")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
curl -sSfL --retry 3 -o "$work/freedoom.zip" "$URL"
echo "$SHA256  $work/freedoom.zip" | sha256sum -c -
python3 -m zipfile -e "$work/freedoom.zip" "$work"
cp "$work/freedoom-0.13.0/freedoom1.wad" "$1/DOOM1.WAD"
cp "$src/resources/legacy.wad" "$1/legacy.wad"
sh "$src/get_soundfont.sh" "$1"

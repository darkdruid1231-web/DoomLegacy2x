#!/bin/sh
# Puts what the tests need beside the program in a build folder: an IWAD (Freedoom stands in for
# Doom), legacy.wad and the soundfont.  The comparisons with Doom Legacy 1.48.18 were recorded with
# the shareware Doom 1.9, which goes into shareware/: id Software's own archive, unchanged.
#
#   get_test_data.sh <build folder>
set -eu

URL=https://github.com/freedoom/freedoom/releases/download/v0.13.0/freedoom-0.13.0.zip
SHA256=3f9b264f3e3ce503b4fb7f6bdcb1f419d93c7b546f4df3e874dd878db9688f59
SHAREWARE_MIRRORS="https://youfailit.net/pub/idgames https://mirrors.lug.mtu.edu/idgames
    https://ftpmirror1.infania.net/pub/idgames"
SHAREWARE_SHA256=cacf0142b31ca1af00796b4a0339e07992ac5f21bc3f81e7532fe1b5e1b486e6

[ $# -eq 1 ] || { echo "usage: $0 <build folder>" >&2; exit 2; }
src=$(dirname "$0")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
curl -sSfL --retry 3 -o "$work/freedoom.zip" "$URL"
echo "$SHA256  $work/freedoom.zip" | sha256sum -c -
python3 -m zipfile -e "$work/freedoom.zip" "$work"
cp "$work/freedoom-0.13.0/freedoom1.wad" "$1/DOOM1.WAD"
got=
for mirror in $SHAREWARE_MIRRORS; do
    if curl -sSfL --retry 2 --connect-timeout 15 --max-time 120 -o "$work/doom19s.zip" \
            "$mirror/idstuff/doom/doom19s.zip" &&
            echo "$SHAREWARE_SHA256  $work/doom19s.zip" | sha256sum -c -; then
        got=yes
        break
    fi
done
[ -n "$got" ] || { echo "no mirror has the shareware Doom" >&2; exit 1; }
# It holds a self-extracting archive in two parts
python3 -m zipfile -e "$work/doom19s.zip" "$work/doom19s"
cat "$work/doom19s/DOOMS_19.1" "$work/doom19s/DOOMS_19.2" > "$work/dooms_19.exe"
python3 -m zipfile -e "$work/dooms_19.exe" "$work/shareware"
mkdir -p "$1/shareware"
cp "$work/shareware/DOOM1.WAD" "$1/shareware/DOOM1.WAD"
cp "$src/resources/legacy.wad" "$1/legacy.wad"
sh "$src/get_soundfont.sh" "$1"

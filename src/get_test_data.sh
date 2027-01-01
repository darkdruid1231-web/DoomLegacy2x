#!/bin/sh
# Puts what the tests need beside the program in a build folder: an IWAD (Freedoom stands in for
# Doom), legacy.wad and the soundfont.  The comparisons with Doom Legacy 1.48.18 were recorded with
# the shareware Doom 1.9 and those with Heretic with the shareware Heretic 1.2, which go into
# shareware/, from id Software's own archives.
#
#   get_test_data.sh <build folder>
set -eu

URL=https://github.com/freedoom/freedoom/releases/download/v0.13.0/freedoom-0.13.0.zip
SHA256=3f9b264f3e3ce503b4fb7f6bdcb1f419d93c7b546f4df3e874dd878db9688f59
SHAREWARE_MIRRORS="https://youfailit.net/pub/idgames https://mirrors.lug.mtu.edu/idgames
    https://ftpmirror1.infania.net/pub/idgames"
DOOM_SHA256=cacf0142b31ca1af00796b4a0339e07992ac5f21bc3f81e7532fe1b5e1b486e6
HERETIC_SHA256=5ffbb47e4a5750fef144c312973ee5782266b4a63474b77478103b6c1aaed39d

[ $# -eq 1 ] || { echo "usage: $0 <build folder>" >&2; exit 2; }
src=$(dirname "$0")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
curl -sSfL --retry 3 -o "$work/freedoom.zip" "$URL"
echo "$SHA256  $work/freedoom.zip" | sha256sum -c -
python3 -m zipfile -e "$work/freedoom.zip" "$work"
cp "$work/freedoom-0.13.0/freedoom1.wad" "$1/DOOM1.WAD"

# shareware <folder on the mirrors> <archive> <SHA-256> <name of its parts> <WAD>
shareware() {
    got=
    for mirror in $SHAREWARE_MIRRORS; do
        if curl -sSfL --retry 2 --connect-timeout 15 --max-time 120 -o "$work/$2.zip" \
                "$mirror/idstuff/$1/$2.zip" &&
                echo "$3  $work/$2.zip" | sha256sum -c -; then
            got=yes
            break
        fi
    done
    [ -n "$got" ] || { echo "no mirror has $2.zip" >&2; exit 1; }
    # It holds a self-extracting archive in two parts
    python3 -m zipfile -e "$work/$2.zip" "$work/$2"
    cat "$work/$2/$4.1" "$work/$2/$4.2" > "$work/$2.exe"
    python3 -m zipfile -e "$work/$2.exe" "$work/$2-files"
    cp "$work/$2-files/$5" "$to/$5"
}
to=$1/shareware
mkdir -p "$to"
shareware doom doom19s "$DOOM_SHA256" DOOMS_19 DOOM1.WAD
shareware heretic htic_v12 "$HERETIC_SHA256" HTIC_V12 HERETIC1.WAD
cp "$src/resources/legacy.wad" "$1/legacy.wad"
sh "$src/get_soundfont.sh" "$1"

#!/bin/sh
# Downloads TimGM6mb.sf2, the soundfont the game ships for MIDI and MUS music, into a
# folder.  Put it next to the program.  Its license is in resources/TimGM6mb-license.txt.
#
#   get_soundfont.sh <folder>
set -eu

URL=https://raw.githubusercontent.com/musescore/musescore-old/90c33ef9d87b3f5ff92efd3b07d89eb455fb1fef/mscore/share/sound/TimGM6mb.sf2
SHA256=c5378b62028c920cb11e4803327983fee2f2cdff5dc89c708e39da417e51c854

[ $# -eq 1 ] || { echo "usage: $0 <folder>" >&2; exit 2; }
mkdir -p "$1"
curl -sSfL --retry 3 -o "$1/TimGM6mb.sf2.part" "$URL"
echo "$SHA256  $1/TimGM6mb.sf2.part" | sha256sum -c -
mv "$1/TimGM6mb.sf2.part" "$1/TimGM6mb.sf2"

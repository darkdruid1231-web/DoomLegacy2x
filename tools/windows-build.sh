#!/usr/bin/env bash
# Build Doom Legacy 2.x on Windows the same way CI does, and install it into the test folder.
# Run from an "MSYS2 UCRT64" shell (NOT plain MSYS / MinGW64 / CLANG64):
#   bash tools/windows-build.sh [install_dir]        # default install dir: /c/doomlegacy-windows
# First run installs the packages (a few minutes); later runs are incremental.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
REPO="$PWD"
DEST="${1:-/c/doomlegacy-windows}"

if [[ "${MSYSTEM:-}" != "UCRT64" ]]; then
    echo "Open the 'MSYS2 UCRT64' shell and rerun (current MSYSTEM='${MSYSTEM:-none}')." >&2
    exit 1
fi

if [[ ! -f build/.deps-installed ]] && [[ ! -f src/build-windows/.deps-installed ]]; then
    pacman -Syy --noconfirm
    pacman -S --needed --noconfirm \
        mingw-w64-ucrt-x86_64-{gcc,ninja,cmake,pkg-config,glew,SDL2,SDL2_mixer,libpng,libjpeg-turbo,openal,libvorbis,flac,mpg123,opus,wavpack,zlib,freetype,enet} \
        flex lemon bison zip git
    mkdir -p src/build-windows && touch src/build-windows/.deps-installed
fi

mkdir -p src/build-windows
cd src/build-windows
cmake -G Ninja -DCMAKE_BUILD_TYPE=Release ..
ninja
cd "$REPO"

mkdir -p src/release
bash src/build_wad.sh "$REPO/src/release/legacy.wad"
test -f src/release/legacy.wad

mkdir -p "$DEST"
cp src/build-windows/{doomlegacy.exe,doomlegacy-game.dll} "$DEST/"
cp src/release/legacy.wad "$DEST/"
ldd src/build-windows/doomlegacy-game.dll | grep '/ucrt64/' | awk '{print $3}' | xargs -I{} cp -u {} "$DEST/"
echo "Installed to $DEST (exe, legacy.wad, DLLs). Done."

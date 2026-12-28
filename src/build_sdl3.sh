#!/bin/sh
# Builds SDL3 and SDL3_mixer from their release sources and installs them into a
# folder, for systems whose packages do not have them yet (Ubuntu 24.04 and older).
#
#   build_sdl3.sh <folder>
#
# Then configure the game with
#   PKG_CONFIG_PATH=<folder>/lib/pkgconfig cmake ...
#
# Needs cmake, ninja, a C compiler, curl, and the development packages of what SDL
# should drive (X11, Wayland, ALSA, PulseAudio, ...) and of the music formats
# (fluidsynth, vorbis, FLAC, mpg123, opusfile, wavpack, xmp). On Ubuntu the list is
# in .github/workflows/build.yml.
set -eu

SDL_VERSION=3.4.2
SDL_SHA256=ef39a2e3f9a8a78296c40da701967dd1b0d0d6e267e483863ce70f8a03b4050c
MIXER_VERSION=3.2.0
MIXER_SHA256=1f86fae7226d58f2ad210ca4d9e06488db722230032803423d83bad6d35fc395

[ $# -eq 1 ] || { echo "usage: $0 <install folder>" >&2; exit 2; }
mkdir -p "$1"
prefix=$(cd "$1" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"

fetch() { # url file sha256
    curl -sSfL --retry 3 -o "$2" "$1"
    echo "$3  $2" | sha256sum -c -
    tar -xzf "$2"
}

fetch "https://github.com/libsdl-org/SDL/releases/download/release-$SDL_VERSION/SDL3-$SDL_VERSION.tar.gz" \
    sdl.tar.gz "$SDL_SHA256"
cmake -G Ninja -S "SDL3-$SDL_VERSION" -B sdl -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_INSTALL_LIBDIR=lib -DSDL_TEST_LIBRARY=OFF
cmake --build sdl
cmake --install sdl

# The decoders are linked, not loaded at run time, so that ldd sees what a release needs.
fetch "https://github.com/libsdl-org/SDL_mixer/releases/download/release-$MIXER_VERSION/SDL3_mixer-$MIXER_VERSION.tar.gz" \
    mixer.tar.gz "$MIXER_SHA256"
cmake -G Ninja -S "SDL3_mixer-$MIXER_VERSION" -B mixer -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_PREFIX_PATH="$prefix" \
    -DSDLMIXER_VENDORED=OFF -DSDLMIXER_DEPS_SHARED=OFF
cmake --build mixer
cmake --install mixer

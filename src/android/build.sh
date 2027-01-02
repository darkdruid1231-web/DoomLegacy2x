#!/bin/bash
# Builds the native half of the Android app: the libraries the game needs and the game itself, for
# each processor, and gathers them with the game's files for Gradle (see ../docs/android.md).
#
#   ANDROID_NDK=<folder of the NDK> build.sh <abi>...      arm64-v8a for phones, x86_64 for emulators
#   gradle assembleDebug
#
# Needs cmake, ninja, git, curl, python3, flex, bison and lemon.  Libraries that are built already are
# left alone; delete build/<abi> to start over.
set -euo pipefail

game=yes
if [ "${1:-}" = -libraries ]; then # and not the game
    game=
    shift
fi
[ $# -ge 1 ] || { echo "usage: ANDROID_NDK=... $0 <abi>..." >&2; exit 2; }
: "${ANDROID_NDK:?is not set}"
here=$(cd "$(dirname "$0")" && pwd)
src=$(dirname "$here")
out=$here/build
mkdir -p "$out/src"

# --- sources, each checked against what it was when this was written

tarball() { # name url sha256
    [ -d "$out/src/$1" ] && return
    curl -sSfL --retry 3 -o "$out/src/$1.tar.gz" "$2"
    echo "$3  $out/src/$1.tar.gz" | sha256sum -c -
    mkdir "$out/src/$1.part"
    tar -xzf "$out/src/$1.tar.gz" -C "$out/src/$1.part" --strip-components=1
    mv "$out/src/$1.part" "$out/src/$1"
}

checkout() { # name repository tag commit [submodule]
    [ -d "$out/src/$1" ] && return
    rm -rf "$out/src/$1.part"
    git -c advice.detachedHead=false clone -q --depth 1 -b "$3" "https://github.com/$2.git" "$out/src/$1.part"
    [ "$(git -C "$out/src/$1.part" rev-parse HEAD)" = "$4" ] || { echo "$2 $3 is not $4" >&2; exit 1; }
    [ -z "${5:-}" ] || git -C "$out/src/$1.part" submodule update -q --init --depth 1 "$5"
    mv "$out/src/$1.part" "$out/src/$1"
}

value() { sed -n "s/^$1=//p" "$src/build_sdl3.sh"; } # the same SDL as everywhere else
sdl=$(value SDL_VERSION) mixer=$(value MIXER_VERSION)
tarball SDL3 "https://github.com/libsdl-org/SDL/releases/download/release-$sdl/SDL3-$sdl.tar.gz" "$(value SDL_SHA256)"
tarball SDL3_mixer "https://github.com/libsdl-org/SDL_mixer/releases/download/release-$mixer/SDL3_mixer-$mixer.tar.gz" \
    "$(value MIXER_SHA256)"
tarball glew https://github.com/nigels-com/glew/releases/download/glew-2.2.0/glew-2.2.0.tgz \
    d4fc82893cfb00109578d0a1a2337fb8ca335b3ceccf97b97e5cc7f08e4353e1
checkout freetype freetype/freetype VER-2-13-3 42608f77f20749dd6ddc9e0536788eaad70ea4b5
checkout png pnggroup/libpng v1.6.58 3061454d980de7d53608f594194cfac722721d2a
checkout jpeg libjpeg-turbo/libjpeg-turbo 3.1.2 4e151a4ad91001b3aa8c2ece2205c15f487ce320
checkout enet lsalzman/enet v1.3.18 2662c0de09e36f2a2030ccc2c528a3e4c9e8138a
checkout fluidsynth FluidSynth/fluidsynth v2.5.6 e5b11058a619246cea42976dacb76ca54be3d45d gcem

# --- one processor after the other

build() { # name options...: configures, builds and installs src/<name>
    local name=$1
    shift
    [ -f "$lib/$name.done" ] && return
    echo "== $name for $abi"
    cmake "${android[@]}" -S "$out/src/$name" -B "$out/$abi/$name" -DCMAKE_INSTALL_PREFIX="$lib" \
        -DCMAKE_INSTALL_LIBDIR=lib "$@" > "$out/$abi/$name.log" 2>&1 || { tail -40 "$out/$abi/$name.log"; exit 1; }
    cmake --build "$out/$abi/$name" >> "$out/$abi/$name.log" 2>&1 || { tail -60 "$out/$abi/$name.log"; exit 1; }
    cmake --install "$out/$abi/$name" >> "$out/$abi/$name.log"
    touch "$lib/$name.done"
}

for abi in "$@"; do
    lib=$out/$abi/lib
    mkdir -p "$lib"
    android=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK/build/cmake/android.toolchain.cmake"
        -DANDROID_ABI="$abi" -DANDROID_PLATFORM=android-24 -DANDROID_STL=c++_static
        -DCMAKE_FIND_ROOT_PATH="$lib" -DCMAKE_PREFIX_PATH="$lib" -DCMAKE_POSITION_INDEPENDENT_CODE=ON
        # new phones have memory pages of 16 KB
        "-DCMAKE_SHARED_LINKER_FLAGS=-Wl,-z,max-page-size=16384"
        -DCMAKE_POLICY_VERSION_MINIMUM=3.5)
    if command -v ccache > /dev/null; then
        android+=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
    fi
    export PKG_CONFIG_LIBDIR=$lib/lib/pkgconfig:$lib/share/pkgconfig
    unset PKG_CONFIG_PATH

    build SDL3 -DSDL_TEST_LIBRARY=OFF -DSDL_SHARED=ON -DSDL_STATIC=OFF
    build fluidsynth -DBUILD_SHARED_LIBS=ON -Dosal=cpp11 -Denable-openmp=off -Denable-network=off -Denable-ipv6=off \
        -Denable-aufile=off -Denable-dbus=off -Denable-ladspa=off -Denable-libsndfile=off -Denable-libinstpatch=off \
        -Denable-readline=off -Denable-sdl3=off -Denable-oss=off -Denable-alsa=off -Denable-pulseaudio=off \
        -Denable-pipewire=off -Denable-jack=off
    # music in the WADs: MIDI and MUS by FluidSynth, and Ogg, MP3 and FLAC by what SDL_mixer has inside
    build SDL3_mixer -DSDLMIXER_VENDORED=OFF -DSDLMIXER_DEPS_SHARED=OFF -DSDLMIXER_STRICT=ON -DSDLMIXER_TESTS=OFF \
        -DSDLMIXER_EXAMPLES=OFF -DSDLMIXER_GME=OFF -DSDLMIXER_MOD=OFF -DSDLMIXER_OPUS=OFF -DSDLMIXER_WAVPACK=OFF \
        -DSDLMIXER_FLAC_LIBFLAC=OFF -DSDLMIXER_MP3_MPG123=OFF -DSDLMIXER_VORBIS_VORBISFILE=OFF \
        -DSDLMIXER_MIDI_TIMIDITY=OFF
    build png -DPNG_SHARED=OFF -DPNG_TESTS=OFF -DPNG_TOOLS=OFF
    build jpeg -DENABLE_SHARED=OFF -DWITH_TURBOJPEG=OFF -DWITH_SIMD=OFF
    build freetype -DBUILD_SHARED_LIBS=OFF -DFT_DISABLE_HARFBUZZ=ON -DFT_DISABLE_BROTLI=ON -DFT_DISABLE_BZIP2=ON \
        -DFT_DISABLE_PNG=ON
    build enet
    # what the game's CMakeLists.txt asks pkg-config for and nobody here has written
    printf 'Name: zlib\nDescription: in the NDK\nVersion: 1.3\nLibs: -lz\n' > "$lib/lib/pkgconfig/zlib.pc"
    printf 'Name: libenet\nDescription: ENet\nVersion: 1.3.18\nLibs: -L%s -lenet\nCflags: -I%s\n' \
        "$lib/lib/static" "$lib/include" > "$lib/lib/pkgconfig/libenet.pc" # its install puts the library there

    [ -n "$game" ] || continue
    echo "== the game for $abi"
    cmake "${android[@]}" -S "$src" -B "$out/$abi/game" -DBUILD_TESTING=OFF -DGLEW_ROOT_DIR="$out/src/glew" \
        -DCMAKE_BUILD_TYPE=Release
    cmake --build "$out/$abi/game" --target doomlegacy -- -k 0

    mkdir -p "$out/jniLibs/$abi"
    cp "$lib"/lib/lib{SDL3,SDL3_mixer,fluidsynth}.so "$out/jniLibs/$abi/"
    cp "$(find "$out/$abi/game" -name libmain.so)" "$out/jniLibs/$abi/"
    # names of functions stay, for crash reports
    "$ANDROID_NDK"/toolchains/llvm/prebuilt/*/bin/llvm-strip --strip-debug "$out/jniLibs/$abi"/*.so
done

[ -n "$game" ] || exit 0

# --- what is the same for all

rm -rf "$out/sdl-java"
cp -r "$out/src/SDL3/android-project/app/src/main/java" "$out/sdl-java"

assets=$out/assets
mkdir -p "$assets"
cp "$src/resources/legacy.wad" "$src/resources/TimGM6mb-license.txt" "$assets/"
[ -f "$assets/TimGM6mb.sf2" ] || sh "$src/get_soundfont.sh" "$assets"
if [ ! -f "$assets/freedoom1.wad" ]; then
    url=$(sed -n 's/^URL=//p' "$src/get_test_data.sh")
    curl -sSfL --retry 3 -o "$out/freedoom.zip" "$url"
    echo "$(sed -n 's/^SHA256=//p' "$src/get_test_data.sh")  $out/freedoom.zip" | sha256sum -c -
    python3 -m zipfile -e "$out/freedoom.zip" "$out/freedoom"
    cp "$out"/freedoom/freedoom-*/COPYING.txt "$assets/freedoom-license.txt"
    cp "$out"/freedoom/freedoom-*/freedoom1.wad "$assets/"
fi
# the app unpacks these again when they are others than last time
(cd "$assets" && sha256sum legacy.wad TimGM6mb.sf2 freedoom1.wad > stamp.txt)

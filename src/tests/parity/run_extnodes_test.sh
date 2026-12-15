#!/bin/bash
# ctest wrapper: maps with prebuilt extended nodes (#50) must play like the same map with normal nodes.
# Builds E1M1 with ZDBSP as XNOD, ZNOD, XGLN and ZGLN (the bundled ZDBSP library, compiled by this script),
# runs each headless for 200 tics and compares the state dump with the one of the stock map.
# usage: run_extnodes_test.sh <DOOM1.WAD> <2x dir> <src dir>
IWAD=$1; D2=$2; SRC=$3
Z=$SRC/thirdparty/zdbsp
[ -f "$IWAD" ] && [ -x "$D2/doomlegacy" ] && [ -f "$Z/processor.cpp" ] && command -v g++ >/dev/null || { echo "skipped: need DOOM1.WAD, the zdbsp sources and g++"; exit 77; }
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
g++ -std=c++11 -O1 -w -DNDEBUG -DDISABLE_SSE -I"$Z" -I"$Z/zlib" "$SRC/tests/parity/zdbsp_ext_driver.cpp" \
    "$Z"/nodebuild.cpp "$Z"/nodebuild_classify_nosse2.cpp "$Z"/nodebuild_events.cpp "$Z"/nodebuild_extract.cpp \
    "$Z"/nodebuild_gl.cpp "$Z"/nodebuild_utility.cpp "$Z"/processor.cpp "$Z"/processor_udmf.cpp "$Z"/sc_man.cpp \
    "$Z"/wad.cpp "$Z"/blockmapbuilder.cpp "$Z"/zdbsp_library_stubs.cpp -lz -o "$W/zdbsp" 2>"$W/cc.txt" || { cat "$W/cc.txt"; echo "skipped: zdbsp driver does not build"; exit 77; }

run() { # name, extra wad
    HOME=$W timeout 120 "$D2/doomlegacy" -headless -iwad "$IWAD" -file "$D2/legacy.wad" $2 -nosound -warp 11 \
        -maxtics 200 -statedump "$W/$1.txt" >/dev/null 2>&1
    rc=$?
    [ $rc -eq 0 ] && grep -q "^T 200 " "$W/$1.txt" || { echo "$1: rc=$rc, run did not finish"; exit 1; }
}
run base ""
for m in xnod znod xgln zgln; do
    "$W/zdbsp" "$IWAD" "$W/$m.wad" E1M1 $m >/dev/null 2>&1 || { echo "zdbsp failed for $m"; exit 1; }
    run $m "$W/$m.wad"
    cmp -s "$W/base.txt" "$W/$m.txt" || { echo "$m: state differs from the stock nodes"; exit 1; }
done
echo "extended nodes test passed"

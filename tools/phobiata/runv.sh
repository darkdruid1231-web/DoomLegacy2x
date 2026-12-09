#!/bin/bash
# usage: runv.sh 1|2 display tag viewtic views
W=/mnt/user-data/uploads/doomlegacy-windows
D=/tmp/shots/$3; mkdir -p $D; rm -f $D/*
pkill -f "Xvfb :$2" ; Xvfb :$2 -screen 0 1024x768x24 >/dev/null 2>&1 &
sleep 2
export DISPLAY=:$2 LIBGL_ALWAYS_SOFTWARE=1 SDL_AUDIODRIVER=dummy
if [ $1 = 1 ]; then cd /tmp/b1/bin; export HOME=/root; B=./doomlegacy; else cd /tmp/build; B=./doomlegacy; fi
timeout 900 $B -iwad $W/DOOM2.WAD -file $W/phobiata.wad -warp ${WARP:-1} -skill 3 -nosound -opengl -width 1024 -height 768 -statedump $D/s.log -dumpdraw -dumpevery 1 -dumpmaxtic $(( $4 + 150 )) -dumpviewtic $4 -dumpviews "$5" -dumpshotdir $D $6 >/dev/null 2>$D/err.txt

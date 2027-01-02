#!/bin/bash
# Plays the app on a connected device or emulator with fingers from adb, and keeps what the screen
# showed.  Fails if the game stops or a finger does nothing.
#
#   try.sh <apk> <folder for the pictures> [game args...]
# Extra args go to the game, for example -software or -opengl.
set -euo pipefail

apk=$1 out=$2 app=org.doomlegacy.game
shift 2
mkdir -p "$out"
game_args=("$@")
start_game() {
    if [ ${#game_args[@]} -gt 0 ]; then
        local joined
        joined=$(IFS=,; echo "${game_args[*]}")
        adb shell am start -W -n "$app/.DoomActivity" --esa args "$joined"
    else
        adb shell am start -W -n "$app/.DoomActivity"
    fi
}

finish() {
    adb logcat -d > "$out/logcat.txt" || true
    adb root > /dev/null 2>&1 && adb wait-for-device || true # an emulator's system allows it, a phone's does not
    adb shell ls -lR "/data/media/0/Android/data/$app/files" > "$out/files.txt" 2>&1 || true
    for f in stdout.txt stderr.txt config.cfg; do
        adb shell cat "/data/media/0/Android/data/$app/files/legacy/$f" > "$out/$f" || true
    done
}
trap finish EXIT

picture() { adb exec-out screencap -p > "$out/$1.png"; }
running() { adb shell pidof "$app" > /dev/null || { echo "the game has stopped $1" >&2; exit 1; }; }
# OpenGL on the emulator can take tens of seconds to finish a frame while a map loads.
wait_drawn() { # $1 picture name, $2 seconds
    local name=$1 left=$2
    while [ "$left" -gt 0 ]; do
        picture "$name"
        python3 - "$out/$name.png" "$name" <<'P' && return 0
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert("L")
w, h = im.size
# skip the status bar.  The startup console is only partly lit; the Freedoom
# title and a level fill the screen.
pix = list(im.crop((0, 40, w, h - 40)).getdata())
lit = sum(1 for p in pix if p > 12)
need = 2 if sys.argv[2] == "title" else 20
sys.exit(0 if lit * need > len(pix) else 1)
P
        sleep 1
        left=$((left - 1))
        running "while waiting for $name"
    done
    echo "the $name picture stayed black" >&2
    exit 1
}
wait_changed() { # $1 old picture, $2 new picture, $3 seconds
    local old=$1 new=$2 left=$3
    while [ "$left" -gt 0 ]; do
        picture "$new"
        python3 - "$out/$old.png" "$out/$new.png" <<'P' && return 0
import sys
from PIL import Image, ImageChops
a, b = (Image.open(f).convert("L").resize((240, 108)) for f in sys.argv[1:])
n = sum(ImageChops.difference(a, b).histogram()[24:]) * 1000 // (240 * 108)
sys.exit(0 if n >= 60 else 1)
P
        sleep 3
        left=$((left - 3))
        running "while waiting for $new"
    done
    echo "$new still looks like $old" >&2
    exit 1
}
differ() { # so many of a thousand pixels changed by more than a little
    python3 - "$out/$1.png" "$out/$2.png" <<'P'
import sys
from PIL import Image, ImageChops
a, b = (Image.open(f).convert("L").resize((240, 108)) for f in sys.argv[1:])
n = sum(ImageChops.difference(a, b).histogram()[24:]) * 1000 // (240 * 108)
print(sys.argv[1], sys.argv[2], n, "of 1000 changed")
sys.exit(n < 60)
P
}

adb install -r "$apk"
adb shell settings put secure immersive_mode_confirmations confirmed
adb logcat -c
adb shell input keyevent KEYCODE_WAKEUP
adb shell wm dismiss-keyguard
# Pixel 6 is 2400x1080: Auto draws 1200x540, a multiple of 4, and a padded pitch stays hidden.
# 2316x1080 is the Galaxy S22 Ultra default; Auto draws 1158x540, whose 8-bit rows SDL pads.
adb shell wm size 1080x2316

sleep 20 # a system that has just started still changes its settings, and that restarts apps

# the title, then the menu with a tap.  Do not wait so long that the demo starts:
# a map load on the emulator can sit for tens of seconds and ignore the tap.
start_game
running "while it started"
wait_drawn title 90
read -r w h < <(python3 -c "from PIL import Image; print(*Image.open('$out/title.png').size)")
echo "the screen is $w x $h"
[ "$w" -gt "$h" ] || { echo "not in landscape" >&2; exit 1; }
[ "$w" -eq 2316 ] && [ "$h" -eq 1080 ] || echo "note: screen is $w x $h, not 2316x1080"
# X and Y in thousandths of the screen
at() { echo "$(($1 * w / 1000)) $(($2 * h / 1000))"; }
# Escape opens the menu from the title.  The first menu frame on the emulator
# can take tens of seconds, and a demo map load ignores input until it draws.
for i in 1 2 3 4 5 6 7 8; do
    adb shell input keyevent KEYCODE_ESCAPE
    adb shell input tap $(at 500 500)
    adb shell input keyevent KEYCODE_ENTER
    picture menu
    if python3 - "$out/title.png" "$out/menu.png" <<'P'
import sys
from PIL import Image, ImageChops
a, b = (Image.open(f).convert("L").resize((240, 108)) for f in sys.argv[1:])
n = sum(ImageChops.difference(a, b).histogram()[24:]) * 1000 // (240 * 108)
sys.exit(0 if n >= 60 else 1)
P
    then
        break
    fi
    sleep 8
done
wait_changed title menu 60
running "in the menu"
# Software Auto size at 2316x1080 pads 8-bit rows.  OpenGL draws the full screen.
if [[ " ${game_args[*]-} " == *" -software "* ]]; then
python3 - "$out/menu.png" <<'P' # a padded row pitch shears every later row sideways
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert("L")
w, h = im.size
pix = im.load()
y0, y1 = h - 40, h - 8
best, score0 = 0, -1
for shift in range(-30, 31):
    score = n = 0
    for x in range(0, w, 2):
        xx = x + shift
        if 0 <= xx < w:
            score += 255 - abs(pix[x, y0] - pix[xx, y1])
            n += 1
    if n and score / n > score0:
        score0, best = score / n, shift
print("menu row drift", best)
if abs(best) > 2:
    sys.exit("the picture is sheared by %d px" % best)
P
fi

# a level
adb shell am force-stop "$app"
if [ ${#game_args[@]} -gt 0 ]; then
    joined=$(IFS=,; echo "${game_args[*]}")
    adb shell am start -W -n "$app/.DoomActivity" --esa args "$joined,-warp,1,1,-skill,1"
else
    adb shell am start -W -n "$app/.DoomActivity" --esa args "-warp,1,1,-skill,1"
fi
sleep 20
running "in the level"
wait_drawn level 90
# the stick is held for a while
adb shell "input motionevent DOWN $(at 120 700); input motionevent MOVE $(at 120 600); input motionevent MOVE $(at 120 450); sleep 8"
picture walking
adb shell "input motionevent UP $(at 120 450)"
differ level walking
adb shell input swipe $(at 560 500) $(at 760 500) 400
sleep 1
picture turned
differ walking turned
adb shell "input motionevent DOWN $(at 910 650); sleep 1"
picture firing
adb shell "input motionevent UP $(at 910 650)"
running "after playing"

# to another app and back
adb shell input keyevent KEYCODE_HOME
sleep 3
adb shell am start -n "$app/.DoomActivity"
sleep 4
running "after coming back"
picture back
# the system's Back is Esc
adb shell input keyevent KEYCODE_BACK
sleep 3
picture paused
differ back paused

# a game of one's own, picked from the phone's files: Freedoom under another name.  The game starts again with it
unzip -p "$apk" assets/freedoom1.wad > "$out/doom.wad"
adb push "$out/doom.wad" /sdcard/Download/doom.wad > /dev/null
rm "$out/doom.wad"
adb shell am force-stop "$app"
start_game
sleep 15
adb shell input tap $(at 500 500)
sleep 2
adb shell input keyevent KEYCODE_DPAD_DOWN KEYCODE_DPAD_DOWN KEYCODE_DPAD_DOWN KEYCODE_DPAD_DOWN KEYCODE_ENTER
sleep 2
picture games
adb shell input tap $(at 240 350) # Add games
sleep 6
picture picker
before=$(adb shell pidof "$app")
spot() { # where the phone shows this text
    adb exec-out uiautomator dump /dev/tty | python3 -c '
import re, sys
m = re.search(r"text=.%s. [^>]*bounds=.\W(\d+),(\d+)\W+(\d+),(\d+)\W" % re.escape(sys.argv[1]), sys.stdin.read())
if not m:
    sys.exit("the phone does not show " + sys.argv[1])
a, b, c, d = map(int, m.groups())
print((a + c) // 2, (b + d) // 2)' "$1"
}
where=$(spot doom.wad)
adb shell input tap $where
sleep 25
running "after adding a game"
picture added
[ "$(adb shell pidof "$app")" != "$before" ] || { echo "the game did not start again" >&2; exit 1; }
echo "all good"

#!/bin/bash
# Plays the app on a connected device or emulator with fingers from adb, and keeps what the screen
# showed.  Fails if the game stops or a finger does nothing.
#
#   try.sh <apk> <folder for the pictures>
set -euo pipefail

apk=$1 out=$2 app=org.doomlegacy.game
mkdir -p "$out"

finish() {
    adb logcat -d > "$out/logcat.txt" || true
    adb shell run-as "$app" find files "/storage/emulated/0/Android/data/$app/files" > "$out/files.txt" 2>&1 || true
    for f in stdout.txt stderr.txt config.cfg; do
        adb shell run-as "$app" cat "/storage/emulated/0/Android/data/$app/files/legacy/$f" > "$out/$f" || true
    done
}
trap finish EXIT

picture() { adb exec-out screencap -p > "$out/$1.png"; }
running() { adb shell pidof "$app" > /dev/null || { echo "the game has stopped $1" >&2; exit 1; }; }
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

sleep 20 # a system that has just started still changes its settings, and that restarts apps

# the title, then the menu with a tap
adb shell am start -W -n "$app/.DoomActivity"
sleep 25
running "while it started"
picture title
read -r w h < <(python3 -c "from PIL import Image; print(*Image.open('$out/title.png').size)")
echo "the screen is $w x $h"
[ "$w" -gt "$h" ] || { echo "not in landscape" >&2; exit 1; }
# X and Y in thousandths of the screen
at() { echo "$(($1 * w / 1000)) $(($2 * h / 1000))"; }
adb shell input tap $(at 500 500)
sleep 3
picture menu
running "in the menu"

# a level
adb shell am force-stop "$app"
adb shell am start -W -n "$app/.DoomActivity" --esa args "-warp,1,1,-skill,1"
sleep 20
running "in the level"
picture level
# the stick is held for a while
adb shell "input motionevent DOWN $(at 120 700); input motionevent MOVE $(at 120 600); input motionevent MOVE $(at 120 450); sleep 1"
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
adb shell am start -W -n "$app/.DoomActivity"
sleep 15
adb shell input tap $(at 500 500)
sleep 2
adb shell input keyevent KEYCODE_DPAD_DOWN KEYCODE_DPAD_DOWN KEYCODE_DPAD_DOWN KEYCODE_DPAD_DOWN KEYCODE_ENTER
sleep 2
picture games
adb shell input keyevent KEYCODE_DPAD_UP KEYCODE_ENTER # the last line: Add games
sleep 6
picture picker
before=$(adb shell pidof "$app")
spot() { # where the phone shows this text
    adb exec-out uiautomator dump /dev/tty | python3 -c '
import re, sys
m = re.search("text=\"" + re.escape(sys.argv[1]) + "\"[^>]*bounds=\"\\[(\d+),(\d+)\\]\\[(\d+),(\d+)\\]", sys.stdin.read())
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
adb shell run-as "$app" ls "/storage/emulated/0/Android/data/$app/files/doom.wad"
echo "all good"

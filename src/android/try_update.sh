#!/bin/bash
# Installs an old build on an emulator and sees whether it replaces itself with a new one, which it is
# offered from here (see UpdateActivity.java).  The app and its saved games are removed first.
#
#   try_update.sh <new apk> <its version code> <old apk, made with -Pupdates=http://10.0.2.2:8765/> <folder for the pictures>
set -euo pipefail

apk=$1 number=$2 old=$3 out=$4 app=org.doomlegacy.game
mkdir -p "$out"
site=$(mktemp -d)
cp "$apk" "$site/new.apk"
python3 "$(dirname "$0")/describe.py" "$number" test "$site/new.apk" > "$site/android.json"
python3 -m http.server 8765 --directory "$site" > "$out/site.txt" 2>&1 &
server=$!
finish() {
    kill $server || true
    adb logcat -d > "$out/logcat.txt" || true
    rm -r "$site"
}
trap finish EXIT

picture() { adb exec-out screencap -p > "$out/$1.png"; }
build() { adb shell dumpsys package "$app" | sed -n 's/.*versionCode=\([0-9]*\).*/\1/p' | head -1; }

adb uninstall "$app" > /dev/null || true
adb install "$old"
[ "$(build)" = 1 ]
adb shell appops set "$app" REQUEST_INSTALL_PACKAGES allow # what the player allows once
adb shell settings put secure immersive_mode_confirmations confirmed # no note over the picture
adb logcat -c
# the emulator often has no route yet, and the old app looks only once
for i in $(seq 30); do
    curl -sf "http://127.0.0.1:8765/android.json" > /dev/null && break
    sleep 1
done
curl -sf "http://127.0.0.1:8765/android.json" > /dev/null
for i in $(seq 30); do
    adb shell ping -c 1 -W 1 10.0.2.2 > /dev/null 2>&1 && break
    sleep 1
done
for i in $(seq 30); do
    adb shell dumpsys connectivity | grep -q NOT_METERED && break
    sleep 1
done
adb shell dumpsys connectivity | grep -m3 "NOT_METERED\|Active default network" || true
tap_update() { # the phone asks when the network is not Wi-Fi
    adb exec-out uiautomator dump /dev/tty 2>/dev/null | python3 -c '
import re, sys
m = re.search(r"text=.UPDATE. [^>]*bounds=.\W(\d+),(\d+)\W+(\d+),(\d+)\W", sys.stdin.read())
if not m:
    sys.exit(1)
a, b, c, d = map(int, m.groups())
print((a + c) // 2, (b + d) // 2)' | {
        read -r x y && adb shell input tap "$x" "$y"
    } || true
}
try_update() {
    adb shell am force-stop "$app" # it looks for a newer build only when it starts
    adb shell am start -n "$app/.UpdateActivity"
    for i in $(seq 40); do
        [ $((i % 5)) != 2 ] || picture "update$i"
        [ "$(build)" != "$number" ] || return 0
        tap_update
        sleep 1
    done
    return 1
}
try_update || try_update || try_update
[ "$(build)" = "$number" ] || { echo "still build $(build)" >&2; exit 1; }
echo "updated to build $number"
sleep 8
picture updated
if adb shell pidof "$app" > /dev/null; then echo "it opened again by itself"; else echo "it has to be opened again"; fi

# the new one finds nothing newer and plays
adb shell am start -W -n "$app/.UpdateActivity"
sleep 25
picture playing
adb shell dumpsys activity activities | grep "ResumedActivity.*DoomActivity"

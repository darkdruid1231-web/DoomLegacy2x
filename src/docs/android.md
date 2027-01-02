# Doom Legacy on Android

For phones and tablets with a 64-bit processor and Android 7 or later. This is a test version: it draws with
the software renderer, because the OpenGL renderer needs desktop OpenGL and Android has OpenGL ES.

## Installing

1. Get `doomlegacy-android.apk`: on GitHub, **Actions > Android**, the newest run, **Artifacts**. It comes in a zip file.
2. Open the APK on the phone. Android asks once whether this app may install others.
3. Start **Doom Legacy**. Freedoom: Phase 1 is in the app, so there is something to play at once.

A newer APK installs over the old one and keeps the saved games.

## Your own games

**Change game > Add games** opens the phone's file picker. Choose `doom.wad`, `doom2.wad`, `heretic.wad`, `hexen.wad`
and so on, or a zip file that has them. The game starts again with the last one.

With a cable and a computer they can also be put in `Android/data/org.doomlegacy.game/files`. Saved games, settings
and the log files are in `legacy` there.

## Playing with your fingers

| Where | What it does |
| --- | --- |
| Left side, anywhere | A stick: it comes up under your thumb. Further out is faster |
| Right side, anywhere | Drag to turn |
| **FIRE** | Fires while you hold it. Drag from it to aim while firing |
| **USE**, **JUMP** | Open doors and press switches; jump, where the game allows it |
| **PREV**, **NEXT** | Another weapon |
| **MAP** | The map. Drag to move it, two fingers make it larger and smaller |
| **MENU** | The menu, and so does the phone's Back |
| **<**, **ITEM**, **>** | Heretic and Hexen: choose and use an item |
| **CHAT** | With players elsewhere |

**Options > Controller** has how fast dragging turns you, whether it also looks up and down, and whether the
controls show. *Automatic* puts them away while you play with a controller, which works as on a computer. With several
players on one screen there are no touch controls.

The same controls exist on other systems with a touchscreen. They are off there until you switch them on.

## Building

```bash
ANDROID_NDK=/path/to/ndk src/android/build.sh arm64-v8a   # the libraries and the game
cd src/android && gradle assembleDebug                    # the app: app/build/outputs/apk/debug
src/android/try.sh app-debug.apk pictures                 # plays it on a connected device
```

It was made with NDK 27.3, Gradle 8.14 and Java 17. GitHub does all three for pull requests that change something
here (`.github/workflows/android.yml`).

`debug.keystore` signs test versions. It is not a secret and proves nothing about who built an APK: install only
those from this repository. A version for a store needs a key of its own.

## The code

- `interface/sdl/i_android.cpp` and `android/app/src/main/java`: unpacking the game's files, adding games, starting again.
- `include/touchpad.h`, `interface/sdl/i_touch.cpp`: the touch controls.
- `android/gl_none.cpp`: empty stand-ins for the OpenGL functions that Android lacks.

# Doom Legacy on Android

For phones and tablets with a 64-bit processor and Android 7 or later. OpenGL is the default
renderer. If the phone cannot give the game an OpenGL ES 3 context, it starts the software
renderer instead and says so in the console. **Options > Video > Renderer** still offers software.

## Installing

1. Get `doomlegacy-android.apk`: on GitHub, **Releases > Android, newest build**.
2. Open the APK on the phone. Android asks once whether this app may install others.
3. Start **Doom Legacy**. Freedoom: Phase 1 is in the app, so there is something to play at once.

## Newer builds

The app updates itself. When it starts, it looks for a newer build of `main`, downloads it and installs it, and
then closes: open it again. Saved games and added WADs stay. The first time, Android asks whether Doom Legacy may
install apps. Before Android 12 it asks at every update.

- On Wi-Fi this happens by itself. On mobile data the app asks first, because a build is about 50 MB.
- **Play without updating** starts the game at once. Without a connection it starts by itself after a few seconds.
- A game in progress is never interrupted: the app only looks when it starts.

A newer APK can also be installed by hand over the old one. Versions from before this was added need that once.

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
here (`.github/workflows/android.yml`). The emulator run draws with OpenGL at 2316×1080, the Galaxy S22 Ultra
default, and also checks the software renderer.

`debug.keystore` signs test versions. It is not a secret and proves nothing about who built an APK: install only
those from this repository. A version for a store needs a key of its own.

## The code

- `interface/sdl/i_android.cpp` and `android/app/src/main/java`: unpacking the game's files, adding games, starting again.
- `UpdateActivity.java` and `InstallReceiver.java` there: newer builds. The workflow publishes each build of `main` that
  passed its test in the release `android`, and `android.json` there names the newest. Only builds made with
  `-Pupdates=<address>` look for others, so your own stay.
- `include/touchpad.h`, `interface/sdl/i_touch.cpp`: the touch controls.
- `android/gles_compat.cpp` and `android/include/GL`: OpenGL ES 3 for the renderer in `video/hardware`. Desktop
  OpenGL is unchanged. The compatibility layer fills in immediate mode, the matrix stack, GLU, fog, alpha test
  and client arrays, and rewrites GLSL `#version 330 compatibility` to `#version 300 es`. Targets that ask for
  RGBA16F become RGBA8 on a phone that cannot draw into float buffers.

The OpenGL ES renderer can be built for Linux too, which is much quicker than an emulator: configure with
`-DUSE_GLES=ON`, and take a picture with that build and one with a normal build (`LIBGL_ALWAYS_SOFTWARE=1
SDL_VIDEO_DRIVER=offscreen doomlegacy -opengl -window -warp 1 -framedump a.ppm -frametic 60`). They should look the
same. `MESA_DEBUG=context` writes every call that OpenGL ES refuses to `stderr.txt`.

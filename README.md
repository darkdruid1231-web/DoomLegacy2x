# Doom Legacy

A source port of the classic Doom engine, extended with OpenGL rendering, multiplayer, splitscreen, and mod support. The codebase is a mix of C and C++ targeting the `src/` directory.

## What it looks like

The before and after pictures use the original game files, without texture packs. The effects are settings under **Options > Video** and need the OpenGL renderer.

### Light, sun rays and fog

Torches, plasma and fireballs light the walls around them, and lamps have a soft halo (both on by default). Sun rays, thick fog, bloom, dark corners, reflections and lamps with shadows are there to switch on.

![Dynamic lights, sun rays and thick fog in Doom II, off and on](src/docs/screenshots/readme-lights.jpg)

More pairs: [glow, shadows and reflections](src/docs/screenshots/effects-1.jpg), [dark corners, lamp shadows and bloom](src/docs/screenshots/effects-2.jpg), [smooth edges and bullet holes](src/docs/screenshots/effects-3.jpg).

### Sharper textures, weapons and monsters

**Redraw textures** draws the original art again at four times the size when it is loaded, so shapes up close have clear outlines instead of blocks. *Everything* includes monsters, weapons, the [status bar and the title screens](src/docs/screenshots/redrawn-screens.jpg). **Fine grain** adds detail to walls and floors right in front of you. Both are on by default and can be switched off under Options > Video > Textures.

![Walls in Hexen and Doom II and a weapon, original and redrawn](src/docs/screenshots/readme-redrawn.jpg)

### Monsters that look solid

**Solid monsters** gives the flat pictures of monsters, items and weapons light and shade, and torches light them from their side. With *Turning too*, monsters also [turn smoothly](src/docs/screenshots/turning-monsters.jpg) as you walk around them. *Light and shade* is the default.

![Two monsters between torches, before and with Solid monsters](src/docs/screenshots/readme-solid-monsters.jpg)

### Shadows in the shape of the monster

Monsters, barrels and other things throw their own outline on floors, stairs and walls, away from the lamps near them or the sun. This is the default. **Shadows** set to *Round spots* gives the monsters a round spot instead.

![Monsters and barrels, before and with outline shadows](src/docs/screenshots/outline-shadows.jpg)

### Menus in the style of each game

The modern menus take their colors, letters and pictures from the game you play. Here are Doom and Heretic.

![Choosing an episode in Doom and in Heretic](src/docs/screenshots/readme-menus.jpg)

### Co-op and deathmatch

Names and health over your friends, and at the end of a co-op level the way through the episode and what each player did. Deathmatch has its own scores and podium.

![Co-op in Doom II, and the end of a co-op level in Doom](src/docs/screenshots/readme-coop.jpg)

**What will it cost?** Options > Video > *What effects cost* measures each effect on your device and can choose those that fit your frame rate. The effects have been tested on a Steam Deck.

## Features

Full feature list: [`docs/features.md`](src/docs/features.md)

### Graphics
- OpenGL hardware-accelerated renderer ✅
- Dynamic GL node generation (ZDBSP) ✅
- Deferred lighting with G-buffer (normals, albedo, depth) 🚧
- Dynamic lights: per-actor light definitions (LIGHTDEFS lump), projectile lights, weapon flash 🚧
- Corona halos with distance fade and projectile flicker 🚧
- Blob shadows (Doom64-style), bloom, SSAO, screen-space reflections, volumetric fog, sun rays 🚧
- Original textures and sprites redrawn at four times the size, fine grain, light and shade on sprites (on by default) 🚧
- MD2/MD3 model support ✅
- glb model support (future) ❌
- Hi-res PNG/JPEG texture and sprite support (tested with DoomHDTextures.pk3 & marcelus_hd_sprites.pk3) ✅
  <img width="586" height="333" alt="Screenshot 2026-03-18 234342" src="https://github.com/user-attachments/assets/cfd0bf7c-9ec5-4467-bba9-2ba73f8fd5ff" />
- Software renderer, up to 3840x2160 ✅
- Smooth motion: more than 35 frames a second (`Smooth Motion` in Video Options, on by default) ✅
- Resizable window that keeps the picture's shape, and sharp on high-density screens ✅

### Gameplay
- Doom, Heretic, and Hexen support 🚧
- Up to 8 players on one screen, each extra player on a controller 🚧 ([`docs/controllers.md`](src/docs/controllers.md))
- Modern menus for controller, keyboard, mouse and touch, sized for the Steam Deck; the classic ones are a switch away ([`docs/menus.md`](src/docs/menus.md)) ✅
- A test version for Android phones and tablets, with touch controls ([`docs/android.md`](src/docs/android.md)) ✅
- Controller support: rumble, gyro aim, per-player settings ✅
<img width="586" height="333" alt="Screenshot 2026-03-19 000707" src="https://github.com/user-attachments/assets/1334a695-84d0-4c8c-9645-d57717f4554b" />

- Deathmatch, co-op, teamplay, capture the flag (domination, assault in future)
- Level hubs (return to visited maps) ✅
- Chex Quest support (`chex.wad`): Chex-specific monsters, green blood splats, lighting and HUD ✅
- Boom / MBF / MBF21 compatibility, selected per WAD (see below) ✅
- Bots: a port of the 1x bot AI (node graph, path finding, item and target selection, combat, doors and switches) ✅

### Compatibility
- Automatic detection of Vanilla, Boom, MBF, MBF21, Heretic and Hexen content (lump scan of WAD, PK3 and PAK files); the result is reported when the WAD loads
- MBF: friendly monsters, helper dogs, `dropoff`/`pursuit`/`monkeys`/`staylift`/`helpfriend` options, bouncing and touchy things, torque, and 1x-style target-search class lists
- MBF21: the full set of monster and weapon action pointers, thing and weapon flags, and DeHackEd fields
- Gameplay options carried over from 1x: `instadeath`, `voodoo_mode`, `drown`, `tiredrun`, `allowjump`, `allowturbo`, `allowexitlevel`, `pickupflash`, `doordelay`, `slow_react`, `invul_skymap`, `zerotag`, `weaponrecoil` and others
- Deviations from 1x are deliberate and documented in the tests that cite the 1x source

### Networking
- Host a game from the menus or run a dedicated server, over ENet. As in 1x, only the players' input is sent and every machine runs the game itself
- Join a game that is already running
- If a player hosting leaves or crashes, another player takes over (Doom co-op, and tested with Heretic and Hexen). Over the internet that player's port must be reachable
- LAN games are found automatically; a master server list for public games
- Download of missing WADs and savegames from the server, repair of a game that has fallen out of step, `wait_players`, `kick`
- Server-side and client-side bots

Design and known limits: [`docs/NETPLAY.md`](src/docs/NETPLAY.md). Netplay has only been tested on one computer and with simulated bad connections, not yet between two real ones.

### Editing / Modding
- WAD, PK3/ZIP, PAK, and directory resource files ✅
- ZDoom-style MAPINFO, UMAPINFO, partial DECORATE, SNDINFO, SNDSEQ, ANIMDEFS ✅
- DeHackEd / BEX support (including DEHEXTRA) ✅
- ZDoom extended node formats (XNOD, ZNOD, XGLN) ✅
- FraggleScript scripting, including path nodes, `setcorona` and the 1x debug commands (`t_running`, `t_runscript`) ✅
- LIGHTDEFS lump for data-driven per-actor light definitions ✅

## Building

Full compile instructions: [`docs/compiling.md`](src/docs/compiling.md)

CI (`.github/workflows/build.yml`) runs three jobs on every push: a Linux build with the full test suite, a Windows build (MSYS2 UCRT64, MinGW, Ninja) with the test suite, and a Linux AddressSanitizer + UndefinedBehaviorSanitizer build that runs the whole suite with leak detection. The Windows MSYS2 path below and a Linux Ninja build are both supported.

### Linux

Install a C++ compiler, CMake, Ninja, pkg-config, SDL3, SDL3_mixer (where the system has no packages for them, `src/build_sdl3.sh` builds both), GLEW, OpenGL, libpng, libjpeg, zlib, freetype, OpenAL, ENet, flex and lemon (the package list used by CI is in the workflow file), then:

```bash
cd src
mkdir -p build && cd build
cmake -G Ninja ..
ninja
```

The build must be out of tree.

### Windows (MSYS2/UCRT64)

1. Install [MSYS2](https://www.msys2.org/) and open the **MSYS2 UCRT64** shell.
2. Install dependencies:
   ```bash
   pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-cmake \
             mingw-w64-ucrt-x86_64-pkg-config mingw-w64-ucrt-x86_64-glew \
             mingw-w64-ucrt-x86_64-sdl3 mingw-w64-ucrt-x86_64-sdl3-mixer \
             mingw-w64-ucrt-x86_64-libpng mingw-w64-ucrt-x86_64-libjpeg-turbo \
             mingw-w64-ucrt-x86_64-openal mingw-w64-ucrt-x86_64-libvorbis \
             mingw-w64-ucrt-x86_64-flac mingw-w64-ucrt-x86_64-mpg123 \
             mingw-w64-ucrt-x86_64-opus mingw-w64-ucrt-x86_64-wavpack \
             mingw-w64-ucrt-x86_64-zlib mingw-w64-ucrt-x86_64-freetype \
             mingw-w64-ucrt-x86_64-enet flex lemon bison
   ```
3. Build:
   ```bash
   cd src
   mkdir -p build && cd build
   cmake -G Ninja ..
   ninja
   ```

> **Important:** Always use the Ninja generator. Do **not** use `-G "MinGW Makefiles"` — its incremental dependency tracker is broken on Windows and will silently skip recompilation of changed files.

Incremental builds: just run `ninja` again from the `build/` directory.

## Running

### The Linux download

`DoomLegacy-x86_64.AppImage` is the whole game in one file. Make it executable, put your IWAD in the same folder and start it:

```bash
chmod +x DoomLegacy-x86_64.AppImage
./DoomLegacy-x86_64.AppImage -opengl
```

With several games in that folder or in Steam, it asks which one to play the first time. **Change game** in the title menu asks again. `-iwad` skips the question.

On a Steam Deck OpenGL is the default. Options, Video Options, Renderer chooses for the next start.

It is built on Ubuntu 24.04, so it needs a distribution at least as new (glibc 2.38).

### From a build

```bash
# OpenGL mode (recommended)
./doomlegacy -opengl -iwad doom.wad

# Software mode
./doomlegacy -iwad doom.wad

# Jump straight to a level
./doomlegacy -opengl -iwad doom.wad -warp 1 1

# Play back a demo
./doomlegacy -iwad doom.wad -playdemo demo1

# Chex Quest
./doomlegacy -iwad chex.wad

# Headless run for testing (no window, virtual clock): run N tics and dump the state
./doomlegacy -headless -maxtics 300 -statedump out.txt -iwad doom1.wad -warp 1 1
```

You need two data files:

- A game WAD (IWAD): `doom.wad`, `doom2.wad`, `doom1.wad`, `heretic.wad`, `hexen.wad`, `chex.wad` or `chex3.wad`. Not included.
- `legacy.wad`, Doom Legacy's own data, next to the program or in the folder you start it from. The downloads include it; for your own build, copy `src/resources/legacy.wad` into the build directory.

Music in MIDI or MUS form also needs a soundfont, see [`docs/compiling.md`](src/docs/compiling.md).

### Playing together

- **One screen:** Multiplayer > Play on this screen (Local Play in the classic menus), or press **Start** on another controller during a local game.
- **Host:** Multiplayer > Online Play > Host Game.
- **Join:** Multiplayer > Online Play > Join Game. Games on your network are listed; otherwise type the address.

The game uses UDP port 5029 (`-port` changes it). A firewall on the host may need to let it through, and over the internet the host's router has to forward it.

### In-game console

Press the key below **Esc** to open the console. On a Steam Deck, first switch it on in **Options > Menus > Console key**. Full command reference: [`docs/console.md`](src/docs/console.md)

Useful OpenGL cvars:

| CVar | Default | Description |
|---|---|---|
| `gr_dynamiclighting` | On | Enable per-actor dynamic lights |
| `gr_coronas` | On | Enable corona halos on light sources |
| `gr_coronasize` | 1 | Corona scale (1–10) |
| `gr_hands` | Off | The weapon turns in the player's hands (needs `gr_solid`) |
| `gr_between` | Off | Monsters bend from one animation picture to the next |
| `gr_blocks` | Off | Barrels, keys, ammo and other items are models of small blocks, made from their pictures |
| `gr_soft` | On | Smoke and fire fade where they touch a wall, feet and things darken the floor |
| `gr_liquids` | On | Water, blood, lava, acid and swamps on floors and walls move, mirror and glow. Off: the pictures of the original games. Pictures from other WADs stay as they are |
| `gr_shadows` | Outline | Shadows: Off, On (round spots under monsters), Outline (everybody's own outline, on floors and walls) |
| `gr_staticlighting` | On | Enable static light emitters |
| `gr_deferred` | Off | Deferred G-buffer lighting pass |
| `gr_godrays` | Off | Sun rays |
| `gr_volfog` | Off | Thick fog |
| `gr_bloom` | Off | Bloom |
| `gr_ssao` | Off | Dark corners (ambient occlusion) |
| `gr_redraw` | All | Redraw textures at four times the size: `Walls` or `All` |
| `gr_grain` | 20 | Fine grain on walls and floors up close (0–100) |
| `gr_solid` | Light | Light and shade on sprites: `Light`, or `Turn` to turn them too |

`gr_measure` is a command: it measures what each effect costs in the current view.

## Project Structure

```
src/
  engine/       Game logic: AI, actors, physics, map loading
  audio/        SDL3_mixer sound and music
  video/        Rendering: OpenGL renderer, software renderer, hardware/
    hardware/   GL-specific: oglrenderer, shaders, G-buffer, shadow maps, post-FX
  net/          Networking (LNet over ENet: connections, master server client, file transfer)
  lnet/         Network layer backends
  engine/bots/  Bot AI (ported from 1x)
  engine/scripting/  FraggleScript
  interface/    SDL3 input/video abstraction
  util/         Static utility library
  include/      All public headers
  resources/    legacy.wad assets (textures, LIGHTDEFS, lumps)
  docs/         documentation
  tests/        Unit and integration tests
```

Key headers:
- `include/doomdef.h` — core constants and enums
- `include/doomtype.h` — core types (`fixed_t`, `angle_t`)
- `include/hardware/oglrenderer.hpp` — OpenGL renderer class
- `include/hardware/hw_gbuffer.h` — deferred G-buffer
- `include/hardware/hw_lightdefs.h` — LIGHTDEFS data-driven lights
- `include/g_actor.h` — base actor class

## Testing

```bash
cd src/build
ctest              # run all registered tests
./test_fixed_t     # fixed-point arithmetic
./test_actor       # actor/mobj system
./test_console     # console output
./test_mapinfo     # MAPINFO parsing
./test_ticstream_gtest # network tic stream
```

Some tests require a WAD file in the build directory — copy or symlink `doom.wad` or `doom2.wad` there first.

About 500 tests are registered (unit tests with GoogleTest, engine-level tests that link the real engine, and system tests). Tests that need a WAD that is missing report as skipped, not failed.

### 1x parity tests

Much of the compatibility work is checked against Doom Legacy 1.48.18 ("1x"). A patched reference build of 1x played a set of demos and scenario PWADs once, and what it did is recorded in `src/tests/parity/recorded`. The tests run the 2x engine headless on the same demos and PWADs (patrol, combat, MBF monsters, bots with pickups, doors and missiles) and compare its per-tic state dumps with the recordings: RNG index, actor positions, bot node graphs, found paths and the ticcmds a bot builds. They need the shareware `DOOM1.WAD`, which `src/get_test_data.sh` fetches, and not 1x itself. Set `DL_1X_DIR` to a 1x reference build to run 1x beside 2x instead. Heretic is compared the same way with the original game (played by chocolate-heretic), on the levels and demos of the shareware Heretic, which the script fetches too. Setup and the list of scenarios are in [`src/tests/parity/README.md`](src/tests/parity/README.md).

These tests are driven by Python scripts, so they run on Windows as well as Linux (a test that lacks an input, such as a commercial WAD, skips). The Windows build leaves out the tests that need POSIX sockets.

## Documentation

All docs are in [`src/docs/`](src/docs/):

| File | Contents |
|---|---|
| `features.md` | Full feature list and implementation status |
| `compiling.md` | Detailed build instructions for all platforms |
| `console.md` | All console commands and cvars |
| `controllers.md` | Controllers and split screen |
| `menus.md` | The modern and the classic menus |
| `NETPLAY.md` | How network play works, and its limits |
| `editing.md` | WAD/mod editing reference |
| `legacy.md` | General gameplay manual |
| `TODO.md` | Known issues and planned work |
| `PARITY_GAPS.md` | Where 2x differs from Doom Legacy 1x, and how to prove parity |
| `BUGS.md` | Known bugs |

Also: [`src/tests/parity/README.md`](src/tests/parity/README.md) (1x parity tooling) and [`tools/phobiata/README.md`](tools/phobiata/README.md).

## License

Based on the Doom Legacy engine. Licensed under the GNU General Public License v2 or later. See source file headers for details.

## Credits

- Original Doom engine: id Software
- Doom Legacy development team
- See [`docs/legacy.md`](src/docs/legacy.md) for the manual

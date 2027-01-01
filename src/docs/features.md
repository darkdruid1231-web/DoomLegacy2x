# Doom Legacy features

As of version 2.0, the Legacy game engine has been rewritten in C++. A host of features were added to the game. Here is a short summary.

**Status indicators:**
- *Planning stage*
- *Partly implemented*
- *Almost finished*
- Done

## Graphics

- *Almost finished* — A brand new OpenGL graphics engine.
- Support for v2 and v5 GL nodes and glVIS.
- Hi-res sprites/textures/flats, PNG and JPEG/JFIF support.
- Software renderer up to 3840x2160.
- Smooth motion: more than 35 frames a second (on by default).
- Resizable window that keeps the picture's shape, sharp on high-density screens.
- Generic graphic presentations for game objects. Support for sprites, *MD2s and MD3s* (partly implemented).

## Sound and Music

The multimedia interface is SDL3, the Simple DirectMedia Layer. This makes Legacy easily portable and offers great multimedia capabilities. Music is produced using the SDL3_mixer library. Highlights:

- MIDI and MUS music through a soundfont (TimGM6mb comes with the downloads).
- Supports MUS, MIDI, MP3 and Ogg Vorbis music, as well as various module formats.
- Original Doom and WAV/RIFF sounds.
- Software 3D sound renderer.

## Gameplay

Doom Legacy 2.0 supports Doom, Heretic and Hexen. Gameplay is nearly the same as in original games. However, it can be enhanced with the following features:

- *Partly implemented* — Network play over ENet. As in 1x, only the players' input is sent and every machine runs the game itself. Hosting and joining from the menus, dedicated servers, joining a game in progress, download of missing WADs and savegames, repair of a game that has fallen out of step, `kick`, `wait_players`, master server list and LAN discovery. See `NETPLAY.md`.
- When a player hosting leaves or crashes, another player takes over and the game goes on.
- Advanced teamplay. Deathmatch, blue against red, co-operative, capture the flag (`ctf 1`, on levels made for it), domination (`domination 1`, on any level), assault (`assault 1`, on any level; from the console for now, and bots do not play it yet).
- Bots: a port of the 1x bot AI (node graph, path finding, item and target selection, combat, missile avoidance, doors, switches and respawn), usable on the server and as client-side bots. Loading bots as DLLs is still in the planning stage.
- Boom, MBF and MBF21 compatibility, detected per WAD: friendly monsters and helper dogs, MBF/MBF21 actions and flags, torque, and the 1x gameplay options (`instadeath`, `voodoo_mode`, `drown`, `tiredrun`, `allowjump`, `doordelay`, `slow_react`, ...).
- Chex Quest (`chex.wad`) support.
- Asynchronous map changes, several maps can be run simultaneously.
- Level hubs (it's possible to return to a previously visited map).
- All weapons from Doom/Heretic/Hexen usable in any game type if you supply the required graphics and sounds! Weapon groups à la Half-Life.
- Customizable translucent HUD.
- Modern menus for controller, keyboard, mouse and touch, or the classic ones (`menus.md`).
- Up to eight-way splitscreen. Extra players use controllers, with rumble, gyro aim and their own settings (`controllers.md`).

## Editing

- LevelInfo lumps.
- Hexen/ZDoom-style MAPINFO support, with extensions. Free level ordering, hubs à la Hexen.
- UMAPINFO support.
- ZDoom extended nodes (XNOD, ZNOD, XGLN).
- FraggleScript, including path nodes, `setcorona`, and the `t_running` and `t_runscript` debug commands.
- Headless mode (`-headless -maxtics N -statedump file`) with a virtual clock, used by the 1x-versus-2x parity tests.
- Partial DECORATE support (Actors).
- SNDINFO and SNDSEQ support, with extensions.
- ANIMDEFS support.
- Supported datafile formats: WAD, WAD2/3, PAK, ZIP/PK3.
- Normal directories can be used as resource "files".
- Essential DeHackEd and BEX support with extensions, including DEHEXTRA and the MBF21 fields.
- Cross-over games: Doom/Heretic/Hexen entities in the same level, players playing Hellspawn instead of Marines...
- Voodoo dolls finally work.
- Internal BLOCKMAP builder enables ridiculously huge maps.
- *DLL modifiability* (planning stage).

## Other new features of interest (mainly for programmers)

- Zone Memory system replaced with malloc/free. No more fiddling with -mb.
- Second level dedicated cache system for textures, sounds, sprites etc.
- New game objects with custom AI are easy to make through inheritance.
- New save/load system with zlib compression.
- Damage system with different types of damage.
- Beautiful Doxygen documentation of the source code.

# 2x versus 1x: parity gaps and how to prove parity

Compared against Doom Legacy 1.48.18 ("1x"). The comparison covered logic and tables, not rendering or audio output. Names were extracted with regular expressions from the 1x C source and from 2x, so a name listed as missing was confirmed by hand, and the lists are not guaranteed to be complete.

See also [`REMAINING_GAPS.md`](REMAINING_GAPS.md) for a prioritized summary of open work.

Status: 2x does **not** have full parity with 1x yet.

## What matches

- All 153 FraggleScript functions in 1x exist in 2x.
- Demos: 2x reads and writes the 1x `demo144` format and accepts demo versions 120 to 200.
- Boom generalized lines, 3D floors, scrollers, friction and pushers, DeHackEd, MBF and MBF21 are implemented.
- Checked against 1x with state-dump parity tests (Doom only): monster patrol, combat, the MBF monsters, bot node graphs, bot paths, bot ticcmds (including combat, missiles, weapons, doors).

## Confirmed gaps

### Command-line options (task 108): done

The 1x game switches (`-nomonsters` `-respawn` `-fast` `-deathmatch` `-altdeath` `-teamplay` `-timer` `-turbo` `-coopmonsters` `-infight` `-nomouse` `-nojoy` `-nofiles` `-deh` `-dehacked` `-nocheckwadversion` `-splitscreen`) are implemented in `D_ApplyGameSwitches` (`engine/d_main.cpp`). Platform switches that make no sense here (`-sounddriver`, `-winmidi`, `-cdrom`, `-bpp`, `-lang`, ...) are accepted and print a note. Test: `switches_smoke`.

### Console commands (task 109): no gap

The commands first listed as missing (`nextsong`, `playlist`, `vid_*`, ...) exist only in 1x platform directories (`macos/`, `win32/`, `djgppdos/`) and `t_dumpscript` is commented out in 1x. Nothing to port for the Linux/SDL build.

### Cvars (task 110): done

1x names that 2x renamed (`allowmlook`, `mouse2sensx/y`, `dynamiclighting`, `staticlighting`, `corona`, `coronasize`) act on the 2x cvar. 1x cvars with no 2x feature (`vid_wait`, ...) are accepted and ignored, so 1x config files load without "Unknown command". Test: `legacycvar_engine_gtest`. `watereffect`, `fogeffect`, `skygen` and `maxsplats` are real: water/fog drive the software effect table and the screen-copy water span, skygen runs the 1.48.18 240-row blob generator, and maxsplats caps the wall-splat pool.

### Name inventory (task 111): done

`tests/parity/inventory/inventory.py` (ctest `inventory_names`) checks that every 1x cvar, console command, command-line option and FraggleScript function or variable (564 names, snapshot in `1x_names.txt`, platform directories excluded) exists in 2x or is on `allow.txt` with a reason. The 49 allowed names are listed there as GAP (could be ported: Map Variation cvars, `predictingmonsters`, font-size cvars, `-dehthing`, `-cfgmod`, `-noloadfail`), DEVIATION (player-2 cvars such as `name2` and `skin2`, replaced by per-player settings) or N/A. A 1x name that is missing and not allowed fails the test; an allowed name that 2x gains must be removed from the list. `-window` was ported while building it.

### Savegames (task 118, nice to have)

2x writes its own archive format and no reader for the 1x format was found. Reading 1x saves is wanted but low priority.

### Network protocol: out of scope

2x uses ENet and LNet, 1x its own UDP protocol and `mserv`. The two cannot join each other's games. Decision: network compatibility with 1x is **not needed**, so this is not a gap.

ENet games with more than two clients (join, ticcmds, chat, options, suicide, viewpoint, disconnect, and rejoin into a saved slot) are covered by `ThreeClients.JoinPlayAndRejoinOverENet` and, against shareware, by `enet_multiclient`. Heretic and Hexen netgames have not been run. See `REMAINING_GAPS.md`.

### Lost in the merge (task 117)

Chex Quest plasma, rocket and BFG light colours restored in `hw_lightdefs.cpp` (`s_defSprLights` entries 1–6 matching 1x `p_lights.c`).

## Partly implemented in 2x

- **Heretic.** 1x ships complete Heretic (`p_heretic.c`, `p_henemy.c`, `p_hpspr.c`). 2x has the code, but it has never run against a Heretic or Hexen WAD (task 116).
- **Linedef specials.** `ConvertLineDef` (`engine/p_xlat.cpp`) turns Doom, Boom, MBF and Legacy numbers into specials 2.x runs. Checked against 1.48.18: script lines 272–279, lights, friction, wind, current, push, scrollers 214–218 and 245–255, crushers, the raise-and-change plat, the floor toggle and the turbo stairs. 271 is unused (1.48.18 has no MBF sky transfer). Vertical pushers 292–295 are not executed. Test: `linedef_gtest`.
- **Software frames (task 115):** `parity_frame_e1m1_open`, `parity_frame_demo1_e1m5`, `parity_frame_colortst`, `parity_frame_e1m1_corona` and `parity_frame_e1m1_skygen` grab one 320×200 8-bit frame from 1.48.18 and from 2.x (`compare_frames.py`, `-framedump`). E1M1 at tic 15 (walls, floor, ceiling, weapon, HUD) is MAE 0.86, 3.5% of pixels over 8 levels. DEMO1 at tic 250 is MAE 0.94, 4.5%. colortst at tic 8 (colour, fog, water) is MAE 1.48, 3.6% of the view. Gamma 0 leaves PLAYPAL unchanged. Doom specials 242, 260 and 280–306 are rewritten into the Hexen extension before the sidedef loader runs, so 1.48.18's colormap, water, fog and fog-sheet paths actually attach. A colormap name that is not a lump uses extra colormap 0, which is what 1.48.18's `R_ColormapNumForName` returns. Still open: some DEMO1 tics (tic 40 is MAE 7.6, mostly the floor), a 5-pixel colortst column at x=196, sound mixing, intermission and finale screens. `fogtst.zip` and `waterfail.wad` segfault in this 1.48.18 build on shareware `DOOM1.WAD`.

**OpenGL frames (SDL2).** `parity_gl_frame_*` is the same five scenes through the hardware renderer (`--renderer gl`, Xvfb + llvmpipe). 2.x reads the back buffer with `glReadPixels` before `SDL_GL_SwapWindow`. 1.48.18 is hooked at `SDL_GL_SwapBuffers`. Captures are 320×200, gamma 0, filter value 1 (1.48.18's default Bilinear; 2.x mode 1 is linear mag and nearest mip). E1M1 tic 15 is MAE 14.3, 43% of pixels over 8: the room, weapon and HUD match, and the error is texel alignment on the floor and the lower walls. DEMO1 tic 250 is MAE 19.8 (the corridor, pinky, shotgun and muzzle flash; sprite edges are softer). colortst tic 8 is view MAE 11.2: the red sector light is on the same walls and floor as 1.48.18. The E1M1 opening shows neither sky nor a torch, so the corona and skygen shots are that same frame. SDL2 had stubbed `SDL_SetGamma` (the ramp is `SDL_SetWindowGammaRamp` again; default 10 is identity, and the ramp is applied by the display, so a readback stays linear, as in 1.48.18). Mode NL was selecting a linear mag filter; mag now follows bit 0 of the mode. A white point light at the camera during `extralight` washed the DEMO1 ceiling (mean about 211 against 1.48.18's 43); the flash is the small light-level bump 1.x uses, and dynamic-light overlays fade per vertex. `WriteScreenshot` works for the SDL2 GL window. PostFX, deferred lighting, MSAA and `gr_quality` are 2.x additions and are off in the matched shot. `gr_quality` Medium still switches the filter to NL and anisotropy to 4 when the user picks it.

## Menus (tasks 119 to 122)

Compared by reading the menu tables in 1x `m_menu.c` and 2x `engine/menu/menu.cpp`, mapping each menu entry to the registered cvar name. Menus were not run, items hidden behind `#if` in 1x may not be built, and menus defined at run time from `MENUDEF` lumps were not counted. Non-cvar items (actions, links) were only compared by menu, not entry by entry.

The 1x menus reach 154 registered cvars, the 2x menus 131. 76 cvars are on a 1x menu and on no 2x menu, and 56 are on a 2x menu and no 1x menu.

### On a 1x menu, missing from the 2x menus

- **Gameplay and MBF** (1x Advanced Options 1 and 2, Game Options): `dropoff` `pursuit` `monkeys` `helpfriend` `staylift` `falloff` `distfriend` `monsterfriction` `monstergravity` `doorstuck` `mon_avoidhazard` `mon_backing` `predictingmonsters` `monsterbehavior` `blockmap_gen` `allowturbo`. Several of these were added to 2x during the parity work and are reachable only from the console (task 119).
- **Network transfer:** `download_files` `download_savegame` `netrepair` (Connect Options); `sv_download_files` `sv_download_savegame` `sv_netrepair` (Server Options).
- **Sound:** `music_source` `musserver_opt` `snd_opt` `rndsoundpitch` `menusound`.
- **Mouse and joystick:** `mousedouble` `mousemotion` `grabinput` `mouse2type` `invertmouse2` `joydeadzone` `joydouble`.
- **Effects and video:** `fuzzymode` `maxsplats` `sprites_limit` `skygen` `watereffect` `fogeffect` `oof_2s` `corrclipwidth` `con_fontsize` `msg_fontsize` `darkback` `gammafunc` `viewfit` `vid_ticrate` `vid_wait` `gr_translucenthud` `gr_fov` `gr_corona_draw` `gr_polygon_shape` `monball_light`.
- **Other:** the ServerMenu `monsters` and `nextmap`, and the Map Adjust items (`add_litter` `add_vermin` `add_robot`, `vary_size`, `vary_percent`, `monster_vary`, `monsterhealth`, `ammopickup`, `armorpickup`, `healthpickup`, `size_vermin`, `mapthingadjustmaster`).

Some of these have a 2x equivalent under another name (for example `vid_wait` is `vsync`, `gr_fov` is `fov`, `corona` is `gr_coronas`), and some cvars do not exist in 2x at all (see task 110). Task 120 separates the two cases.

### 1x menus with no 2x counterpart (task 121)

- Launch menu: `home`, `doomwaddir`, `config`, `switch`, `iwad`, `game`.
- Map Adjust (variation) menu.
- Joystick options.
- Two Player setup.
- The Connect page with server search.

These need a decision from the project owner: port, replace with a `MENUDEF` page, or drop.

### On a 2x menu, not in 1x

Quality presets, anti-aliasing, anisotropic filtering, the PostFX pages (bloom, FXAA, SSAO, god rays, volumetric fog, sun position), deferred lighting, SSR, cube shadows, normal maps, aspect ratio, FPS limit, `allowpause`, `exitmode`, `hiddenplayers`, `masterserver`, `weaponrecoil`, `voodoodolls`, `jumpspeed` and the master server and search address settings. These are additions, not regressions, but they should be listed as such in the manual.

### Proof (task 122)

Extend the inventory test so that every cvar on a 1x menu must be on a 2x menu or on an allow-list with a reason. That keeps the lists above from going stale.

### Menu tree parity (tasks 119 to 122)

The submenu structure itself is part of parity, not only which cvars are reachable. 1x defines 49 menus (`menu_t` in `m_menu.c`), 2x 36 (`Menu` in `engine/menu/menu.cpp`). Matched by name or role: Main, Episode, Skill (1x `NewDef`), Load, Save, Options, Game Options, Net Options, Server Options, Sound, Video Options, Video Mode, Mouse, Control 1 and 2, Read This 1 and 2, OpenGL Options and its Lighting, Fog, Color and Dev pages.

Only in 1x: Single/Multi (`SingleMultiDef`), Two Player, Second Mouse Config, Player Options, Player Director, Setup Multi Player, Menu Options, Effects 1 and 2, Joystick, **Adv Options 1 and 2**, **Map Variation**, **Bot Options**, Connect Options, MP Options, Mouse Control, Control 3, Drawmode, Directory, Message, Lighting, Launch.

Only in 2x: Local Play, Host Game, Online Play, Quality, OpenGL Normal Map, PostFX and Deferred pages, plus the new "Advanced Options" screen (`AdvGameOptionDef`), which holds the MBF options that 1x spreads over Adv Options 1 and 2.

**Menu status (tasks 119 and 120).** Done: Game Options is rebuilt as the 1x tree (short page, Adv Options 1 and 2, Bot Options, Network Options; the 2x-only options sit on Adv Options 3). Decision: the other 1x menu options (download files and netgame repair, music source, sound pitch, grab input, mouse and joystick extras, Effects pages) are not needed for now and are not in the 2x menus; the cvars still work from the console and from config files.

**Deliberate deviation: controls are per player.** 1x has two local players (`ControlDef`, `ControlDef2`, `ControlDef3`, `SecondMouseCfgdef`, `TwoPlayerDef`). 2x supports `NUM_LOCALHUMANS` (4) local players and wants the controls to scale by player: key bindings are `gamecontrol[player][...]`, and the mouse cvars are arrays (`cv_usemouse[]`, `cv_mousesensx[]` and so on). So the 1x control, mouse-2 and two-player menus are not copied; the 2x per-player menus replace them. Design (decided): the default is one local player. When a second, third or fourth local player joins, that player can customize their own controls, but there is no separate menu for each player. The same Controls and Mouse menus edit whichever local player is being set up. Today's menus are hard-wired: Input Settings edits player 1 and `Mouse2OptionsDef`, `ControlDef` and `ControlDef2` serve player 2, so players 3 and 4 cannot be configured. The menu parity test must treat 1x's per-player control menus as covered by the per-player ones, and the 1x config lines (`setcontrol`, `setcontrol2`, `mouse2sens*`) must keep working (they do: task 110).

Open work: reproduce 1x's Game Options page layout (about 13 items with links to Adv Options, Map Variation, Bot Options and Network Options) and move the 2x extras behind the same links, so the menu tree matches 1x wherever 2x has the feature. 2x-only pages stay.

## How to prove parity

Each layer catches things the one before it cannot.

1. **Inventory test (task 111).** Fail when a 1x command, cvar, option, FS function, DeHackEd keyword or linedef special has no 2x counterpart. An allow-list records deliberate exclusions. It keeps this file's lists from going stale.
2. **Demo replay (task 112).** Play `demo1` to `demo4` from `DOOM1.WAD`, plus demos recorded in 1x, in both engines headless, and compare the per-tic state dump. This exercises the whole game.
3. **One scenario per special, weapon and attack (task 113).** Extend `src/tests/parity` with generated maps. Run `gcov` on the 1x reference to show which 1x lines no scenario reaches.
4. **Round trips (task 114).** `config.cfg`, `.deh` and `.bex` patches, FS scripts. Savegames are task 118.
5. **Image comparison (task 115).** `tests/parity/compare_frames.py` grabs the same software frame from both engines. The existing `-dumpshotdir` path shells out to ImageMagick, so 2.x has `-framedump file -frametic N` instead. ctest: `parity_frame_*` (exit 77 without the shareware `DOOM1.WAD`).
6. **Heretic and Hexen (task 116).** All of the above needs their IWADs.

## Defining "backwards compatible"

| Level | What it needs | Rough size (estimate) |
|---|---|---|
| Content: WADs, DeHackEd, FraggleScript, demos | Mostly done; steps 2 to 4 above prove it | medium |
| Launch and config: command line, console, cvars | Tasks 108 to 111 | small, a day or two |
| Visual and audio | Task 115, plus music commands in task 109 | large |
| Savegames | New reader for the 1x format (task 118) | large; nice to have, low priority |
| Network | Not required (decided) | none |

## Task index

108 command-line options, 109 console commands, 110 cvars, 111 inventory test, 112 demo replay, 113 per-special scenarios, 114 round trips, 115 renderer image comparison, 116 Heretic and Hexen IWADs, 117 Chex light colours, 118 1x savegame reader (nice to have), 119 menus: gameplay and MBF options, 120 menus: net, sound, mouse, joystick and effects options, 121 menus: decide on whole 1x menus, 122 menu parity test.

## Demo replay vs 1x (#112)

`parity_demo1` replays the stock DEMO1 (E1M5) in 1x and headless 2x and compares the state dumps
(player, monsters, RNG index): identical for the first 85 tics. Fixed on the way: `-playdemo` works
headless, vanilla demo cmds are doubled to 2x units, player lookup is 1-based, the vanilla cmd runs
one tic after it is read (as in 1x), `lastlook` rolls follow 1x's version gate, the player cannot
thrust while airborne (1x `EN_move_doom`), old-demo bug compatibility (`compat::SetDemoDefaults`,
e.g. the sleeping sergeant sight bug) is applied while a pre-129 demo plays and restored after.
While a demo is playing, the player's thinker is moved to the front of the list so monsters see it after it moved. A normal game leaves the pawn where it was spawned, after the map things, so a monster's hit thrusts the player before its own move and the slide is in that same tic. Quitting still inside a demo puts the user's cvars back before `config.cfg` is written; otherwise the next launch keeps the demo's settings (`helpfriend` off, `distfriend` 0) and the non-demo parity maps diverge at the first chase.

Those fixes got DEMO1 through the opening of E1M5. `parity_demo1` now checks the first 599 tics. Ported on the way:
old-version blood spawn, vertical thrust and corpse handling (version < 131 shrinks the corpse in P_KillMobj),
vanilla demos never climbing onto a thing, non-solid movers skipping thing checks, and the 1x
`P_Move` "good" quirk for doors, plus the weapon bob rules (no bob on the firing tic, bob friction before version 145) and the corpse health rules.

Against this 1.48.18 build the previous tree diverges on DEMO1 at tic 89. The fixes below carry DEMO1 through the shareware lump (`parity_demo1`, 5025 dumps; 1.x writes one extra idle tic). Tic 1954 was a rocket `Touch` had already exploded, exploded again from `CheckMissileSpawn`, so the splash hit the player twice. A dead player's height is now quartered before v1.31, and a missile whose feet sit on a thing's top still hits it. DEMO2 matches the shareware lump (`parity_demo2`, 3835 dumps). DEMO3 matches the shareware lump (`parity_demo3`, 2133 dumps; 1.x writes one extra idle tic). The tic 876 fall was the unimplemented raise-to-nearest plat (Doom 22 / ZDoom 228) on sector 91. The tic 870 pellet flew over the player because autoaim's slope was passed to `LineAttack` as a sine. The tic 1502 sergeant stayed on a floor that 1.x turbo-lowered: the sector's glow marked it busy, and the XDOOM height was 136 instead of 8. The old tic 629 miss was a lift a monster starts in 1.x: `ConvertLineDef` now lets monsters activate vanilla specials 4, 10, 88, 32, 33 and 34, and those plats move at 1.x speed (`PLATSPEED*4`, blazing `*8`). `TryMove` applies the ledge test only when a contacted line lowered the dropoff. The tic 1167 drift was a short wall-slide trace using an exact cross product where 1.x uses `P_PointOnLineSide`. The second-life tic 1825 split was feet smoke on a vanilla demo: 1.x does not spawn it before version 125, and the spawn was consuming two gameplay randoms. The tic 600 slide hit linedef 0 because vanilla tests that linedef in every blockmap cell; 2.x had skipped the leading zero. The tic 199 fireball was exploding on a corpse it was flying over: before v1.12 solids block at any height, but missiles still test overhead. Shareware `DOOM1.WAD` has no DEMO4. Earlier fixes: the blockmap thing iterator keeps the rest of the cell when a pickup unlinks itself, autoaim can target a barrel, and a monster only treats a linedef as opened when `ActivateLine` actually uses it.


## Independent deep-dive findings (December 2026)

These were verified by direct comparison of 1x 1.48.18 sources against the current 2x tree (not solely from prior notes).

### Software renderer
- `r_splats.cpp` matches 1x size and function; `maxsplats` cvar is ignored.
- `r_skygen.cpp` is the 1.48.18 blob-enclosure generator (merge, enclosure, `edge_by_slope`, star modes). The drawer samples the generated 240-row columns.
- Software coronas use the per-sprite light table (colour, radius, flicker). `S_SKIN` skins supply a sprite, a colour translation, and the ten player-sound replacements in software mode.
- `cv_watereffect` / `cv_fogeffect` select 1.x effects. Linedefs 300–304 fill the effect table. Fog uses a fog span; translucent swimmable floors use the screen-copy water span, far to near with the other 3D floors.
- See `REMAINING_GAPS.md` Priority 2 for details.

### Linedef specials
- Audited against 1.48.18. `linedef_gtest` covers specials 0–306, every non-zero XDOOM row, and scrollers 1024–1026.
- 272–279 start FraggleScript. 270, 271 and 296–299 do nothing. 284–288 are translucency. 292–295 are not executed.
- Legacy specials 242, 260, 280–283 and 289–306 are the Legacy extension in `p_spec.cpp`.
- MBF21 scrollers 1024/1025/1026 are in `SpawnLineSpecials`.

### Polyobjects and morph
Hexen polyobjects (move, rotate, swing and slide doors, crush, mirror, override, subsector and blockmap relink, ACS wait) and Heretic/Hexen morph (monster unmorph, player beak/snout, view height, death freeze, no telefrag) are implemented. `polyobj_morph_gtest` builds a map in memory; it does not load a commercial Heretic or Hexen IWAD. Still open: one polyobj per subsector, static blockmap line lists (the poly chain is what follows a moved poly), sound only when SNDSEQ defines the sequence, and wraiths, serpents and minotaurs that are morphed stay morphed.

### Polish / partial implementations
Finale, intermission, and HUD contain multiple FIXMEs and TODOs (cast overflow, E2PAL first-time only, missing fades, splitscreen, mana vials, etc.). These are cosmetic for standard Doom but should be tracked. Full list in `REMAINING_GAPS.md` Priority 4.

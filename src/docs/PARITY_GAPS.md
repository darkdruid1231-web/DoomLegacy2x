# 2x versus 1x: parity gaps and how to prove parity

Compared against Doom Legacy 1.48.18 ("1x"). The comparison covered logic and tables, not rendering or audio output. Names were extracted with regular expressions from the 1x C source and from 2x, so a name listed as missing was confirmed by hand, and the lists are not guaranteed to be complete.

Status: 2x does **not** have full parity with 1x yet.

## What matches

- All 153 FraggleScript functions in 1x exist in 2x.
- Demos: 2x reads and writes the 1x `demo144` format and accepts demo versions 120 to 200.
- Boom generalized lines, 3D floors, scrollers, friction and pushers, DeHackEd, MBF and MBF21 are implemented.
- Checked against 1x with state-dump parity tests (Doom only): monster patrol, combat, the MBF monsters, bot node graphs, bot paths, bot ticcmds (including combat, missiles, weapons, doors).

## Confirmed gaps

### Command-line options (task 108)

2x reads about 60 options, 1x about 80. Missing in 2x:

| Group | Options |
|---|---|
| Game setup | `-nomonsters` `-respawn` `-fast` `-deathmatch` `-altdeath` `-teamplay` `-timer` `-turbo` `-game` `-devgame` `-wart` |
| Files and language | `-deh` `-dehacked` `-nofiles` `-lang` `-nocheckwadversion` |
| Input and display | `-nomouse` `-nojoy` `-nodinput` `-window` `-native` `-highcolor` `-truecolor` `-bpp` `-screendeg` `-splitscreen` |
| Multiplayer and sound | `-coopmonsters` `-coopsound` `-infight` `-sounddriver` `-winmidi` `-cdrom` `-cddev` |

`-nomonsters` exists as a cvar in 2x but has no startup switch. `-deh` and the multiplayer switches were not traced through the 2x loader. 1x reference: `d_main.c` around lines 3376 to 3440.

### Console commands (task 109)

Missing in 2x: `nextsong` `prevsong` `playsong` `playrandom` `playlist` `stopplaylist` `t_dumpscript` `vid_mode` `vid_modeinfo` `vid_modelist` `vid_nummodes`.

### Cvars (task 110)

Confirmed absent in 2x: `switches` `crosshairscale` `overlay` `play_mode` `nextmap` `bright` `watereffect` `fogeffect` `skygen` `maxsplats` `screenshotdir` `musserver_cmd` `musserver_arg` `musserver_opt` `vid_wait`.

The first regular-expression diff listed about 90 names; many were false positives because 2x declares cvars in several forms (for example `fraglimit`, `timelimit`, `deathmatch`, `dropoff`, `viewsize`). About 25 were checked by hand. The rest still need checking.

### Savegames (task 118, nice to have)

2x writes its own archive format and no reader for the 1x format was found. Reading 1x saves is wanted but low priority.

### Network protocol: out of scope

2x uses ENet and LNet, 1x its own UDP protocol and `mserv`. The two cannot join each other's games. Decision: network compatibility with 1x is **not needed**, so this is not a gap.

### Lost in the merge (task 117)

Chex Quest plasma, rocket and BFG light colours. Main's GL light system replaced the 2x sprite-light table. The torch, candle and column overrides were moved; these colours were not. Put them back in `video/hardware/hw_lightdefs.cpp`, `GetSpriteLightOverride`.

## Partly implemented in 2x

- **Heretic.** 1x ships complete Heretic (`p_heretic.c`, `p_henemy.c`, `p_hpspr.c`). 2x has the code, but it has never run against a Heretic or Hexen WAD (task 116).
- **Linedef specials.** 2x translates Doom and Boom specials into a Hexen-style table, so a number-by-number comparison with the 286 `case` labels in 1x `p_spec.c` is not possible. An earlier audit found no gaps; no test enumerates them (task 113).
- **Not examined at all:** software renderer output (fuzz, translucency, fog, sky, splats), status bar, menus, sound mixing, intermission and finale screens (task 115).

## How to prove parity

Each layer catches things the one before it cannot.

1. **Inventory test (task 111).** Fail when a 1x command, cvar, option, FS function, DeHackEd keyword or linedef special has no 2x counterpart. An allow-list records deliberate exclusions. It keeps this file's lists from going stale.
2. **Demo replay (task 112).** Play `demo1` to `demo4` from `DOOM1.WAD`, plus demos recorded in 1x, in both engines headless, and compare the per-tic state dump. This exercises the whole game.
3. **One scenario per special, weapon and attack (task 113).** Extend `src/tests/parity` with generated maps. Run `gcov` on the 1x reference to show which 1x lines no scenario reaches.
4. **Round trips (task 114).** `config.cfg`, `.deh` and `.bex` patches, FS scripts. Savegames are task 118.
5. **Image comparison (task 115).** Screenshot the same frames in software mode in both engines and diff with a tolerance, using the existing `-dump*` options.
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

108 command-line options, 109 console commands, 110 cvars, 111 inventory test, 112 demo replay, 113 per-special scenarios, 114 round trips, 115 renderer image comparison, 116 Heretic and Hexen IWADs, 117 Chex light colours, 118 1x savegame reader (nice to have).

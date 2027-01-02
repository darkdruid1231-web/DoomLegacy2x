# Parity tooling (1x vs 2x)

The method behind these tools (compare both engines tic by tic, find the first difference, fix, add a test) is written
down in `src/docs/PARITY_METHOD.md`. Start there.

## Recordings

1x ran each comparison once, and what it wrote is in `recorded/<test>.tar.xz` (3 MB together). `ref1x.py`
unpacks that instead of running 1x, so the tests need the shareware `DOOM1.WAD` (`src/get_test_data.sh`) and no
1x, display or compiler. Each recording holds the SHA-1 of its IWAD, and of everything else that decides the
outcome (test map, demo, arguments). With another IWAD the test skips; when the test changed, it fails until it
is recorded again:

```
export DL_1X_DIR=/path/to/ref1x DISPLAY=:77   # runs 1x itself, beside 2x
DL_1X_RECORD=1 ctest -R parity_patrol         # and saves what it wrote
```

Record again only because a test changed, never to make one pass. The release (1.48.18, svn r1749) made all of them
except `botcmd-*`, `botnodes-*` and `botpath-*`, whose hooks need svn trunk r1790. That revision agrees with the
release on the shareware demos and the patrol, combat, MBF and order maps.

`recorded/heretic-*` are the same for Heretic: what chocolate-heretic wrote with the shareware Heretic 1.2
(`shareware/HERETIC1.WAD`, also from `src/get_test_data.sh`), for its three demos and the random-input demos on
E1M1 to E1M9. A netgame keeps the lines of the players and leaves out the monsters, which the test does not compare.
To record: `DL_CHOCOLATE_HERETIC=/path/to/chocolate-heretic DL_1X_RECORD=1 ctest -R 'parity_heretic_.*e1m'`, with
chocolate-heretic built with the dump and the actors patch. Hexen has no recordings.

`recorded/vanilla-*` are what chocolate-doom wrote for the title demos of Freedoom and the shareware Doom: the RNG
index and the players. To record: `DL_CHOCOLATE_DOOM=/path/to/chocolate-doom DL_1X_RECORD=1 ctest -R '^vanilla_'`, with
chocolate-doom built with `chocolate_doom_dump.patch`.

Reference build of 1x (Doom Legacy 1.48.18, SVN mirror), patched with `ref1x.patch`:
`console.c` echoes game messages to stdout, `p_tick.c` writes a per-tic state dump
(`DL_STATEDUMP=file DL_MAXTICS=N`).  Apply with `patch -p1 -d <1x>/ < ref1x.patch`, build with
`make -j4 MAKE_OPTIONS_PRESENT=1 OS=LINUX SMIF=SDL HAVE_MIXER=1` (needs libsdl1.2-dev, libsdl-mixer1.2-dev),
and run it with the real 1x `legacy.wad`.

2x runs headless: `doomlegacy -headless -maxtics N -statedump f [-rndindex N] ...` (virtual clock, SDL
dummy drivers, no rendering; 300 tics take ~0.3 s).

* `run_state_compare.py` – patrol map in both engines, then `compare_dumps.py` reports the first
  diverging tic (RNG index or actor state). A single-player death restarts the map and the dump
  tic goes back to 1; `compare_dumps.py` walks each stretch between restarts in dump order, and
  `diff_trace.py` reads the first stretch only.
* `run_botnodes_compare.py <DOOM1.WAD> <1x dir> <2x dir> [ep] [map] [--verbose]` – builds the bot node graph
  of a stock map in both engines (1x `DL_BOTNODES=file`, 2x `-botnodes file`) and `compare_botnodes.py`
  compares node positions, links and costs.
* `run_botpath_compare.py <DOOM1.WAD> <1x dir> <2x dir> [ep] [map] [queries]` – runs 1x `B_FindNextNode`
  (`DL_BOTPATH=file`, `DL_BOTPATHQ="sx,sy,dx,dy;..."`) and 2x `BotNodes::FindPath` (`-botpath file -botpathq
  qSX,SY,DX,DY;...`) on seeded node pairs and compares the returned node lists. The 1x hook clears every
  node's `total_cost` between queries (1x never does, so a repeated search of the same route fails there;
  set `DL_BOTPATH_STALE=1` to see that); 2x always clears them.
* `run_botcmd_compare.py <DOOM1.WAD> <1x dir> <2x dir> [tics]` – E1M1 with pickups and no monsters
  (`mk_bot_wad.py`), a bot added at tic 5 (1x `DL_ADDBOT_TIC`, 2x `-addbottic`) and the ticcmd it builds each
  tic dumped (1x `DL_CMDDUMP`, 2x `-cmddump`); `compare_cmds.py` reports the first differing tics.
  1x values are doubled (2x commands are twice the 1x units). `run_botcmd_test.py` is the ctest wrapper
  (`parity_botcmd`). This needs the Doom-family fixed-point player thrust in `PlayerPawn::Move`.
  `BOT_SCENARIO=combat` adds a zombieman, shotgun guy and imp (`parity_botcmd_combat`).
  The script runs 2x with `-stalecost`, a test hook that keeps 1x's stale `total_cost`: 1x never clears the
  costs of a path search, so a bot that searches the same route twice fails the second time. The game does not
  reproduce that bug (it clears the costs); without the hook the combat run differs from tic 370 on. The 1x reference is occasionally non-deterministic,
  so the test allows 3 tries (`DL_TRIES`).
* `run_patrol_compare.py` – script-output comparison of the same map.
* `mk_patrol_wad.py`, `mk_combat_wad.py`, `mk_mbf_wad.py` – build the scenario PWADs (`SCENARIO=patrol|combat|mbf`).

Dump format: see `include/headless.h`.

### Software frames (task 115)

`compare_frames.py` grabs one software frame from 1.48.18 and from 2.x and prints a short
block: resolution, MAE, RMSE, percent of pixels over a channel threshold, per-channel error,
top/mid/bottom bands, a 3x3 grid, and the bounding box of the largest diff cluster.
`--png` writes one image, `1.x | 2.x | amplified diff`.

2.x: `-framedump file.ppm -frametic N -width W -height H` (with `-warp` or `-timedemo`). No
flag, no work. The run is one tic per presented frame and does not sleep. 1.48.18 has no
framebuffer flag; `framehook.c` is an `LD_PRELOAD` on `SDL_UpdateRect` that writes the same
PPM when `leveltime` hits `DL_FRAMETIC`. `DL_FAST=1` advances the SDL clock instead of sleeping.

```
python3 src/tests/parity/compare_frames.py run --scene e1m1_open --iwad DOOM1.WAD \
    --bin1 "$DL_1X_DIR/doomlegacy" --legacy1 "$DL_1X_DIR/legacy.wad" \
    --bin2 "$D2/doomlegacy" --legacy2 "$D2/legacy.wad" --png e1m1.png
python3 src/tests/parity/compare_frames.py report a.ppm b.ppm --thr 8 --mae 6 --pct 8
```

Scenes: `e1m1_open` (tic 15, HUD included; MAE ≤ 2, ≤ 6% of pixels), `demo1_e1m5` (DEMO1 tic 250;
MAE ≤ 2.5, ≤ 8%), `colortst` (legacy colour, fog and water as E1M1, status bar masked;
MAE ≤ 2.5, ≤ 8%), `e1m1_corona` (same spawn with software coronas forced on; MAE ≤ 2.5, ≤ 8%),
`e1m1_skygen` (same spawn with `skygen 12`; MAE ≤ 3, ≤ 10% of the view). `fogtst.zip` and
`waterfail.wad` do not run in 1.48.18 against shareware `DOOM1.WAD` (Doom II texture names, then
a segfault), so the fog and water coverage is the colortst frame.
ctest `parity_frame_*` skips with exit 77 when the shareware `DOOM1.WAD` is missing, same
as `parity_demo*`. `frame_compare_script` checks the report math and needs neither.

### OpenGL frames

`--renderer gl` grabs the same scenes from the OpenGL back buffer. 2.x `-framedump` calls
`glReadPixels` before the swap and stores the rows right-side up. 1.48.18 is hooked at
`SDL_GL_SwapBuffers` when `DL_FRAMEGL=1` (the software `SDL_UpdateRect` hook stays quiet).
Both run under Xvfb with `LIBGL_ALWAYS_SOFTWARE=1`. The dummy SDL video driver is not used.
The report and the 3-panel PNG are the same as software: `1.x GL | 2.x GL | amplified diff`.

The matched config uses 1.48.18's default filter value 1 (Bilinear there, LN here), dynamic
and static light on, fog on, coronas at each engine's default, and the 2.x-only post effects
off. ctest `parity_gl_frame_*` skips with exit 77 when the shareware `DOOM1.WAD` or
OpenGL is missing. 2.x uses SDL's offscreen driver; only 1.x itself needs a display. E1M1 at tic 15 is MAE 14.3 (43% of pixels over 8). DEMO1 at tic 250 is
MAE 19.8. colortst at tic 8 is view MAE 11.2. The E1M1 opening has no sky and no torch in
frame, so the corona and skygen shots match that frame.

### Targeted trace

When a demo diverges, cap the replay at the first bad tic and log only that window
instead of adding prints and replaying the whole demo.

2.x (no work unless the flag is set; outside the window the hot path is one branch):

```
doomlegacy -headless -maxtics 50 -statedump s2.txt -tracedemo 40:42 -tracefile t2.txt \
    -iwad DOOM1.WAD -file legacy.wad -playdemo demo1
```

`-tracedemo <start>:<end>` (or a single tic) logs, one line each, only in that inclusive
window: `RNG` (index, value, caller), `DMG` (target, source, inflictor, damage, health),
`AIM` / `LATK` (slope or sine, hit), and player `MOVE` / `SLIDE` (start xy, target xy,
result, blocking line or thing). `-tracemonsters` adds monster moves. The same three
switches are `DL_TRACEDDEMO`, `DL_TRACEFILE` and `DL_TRACEMONSTERS`; a flag on the command
line wins. Pass `-tracefile` — the engine redirects stderr to `stderr.txt` shortly after
startup.

`diff_trace.py` reads the dumps (and trace logs, when you have them):

```
# fields that differ on the first bad tic, then the first trace line that differs
python3 src/tests/parity/diff_trace.py compare s1.txt s2.txt --trace t1.txt t2.txt

# one trace: the mismatch tic and one tic on either side
python3 src/tests/parity/diff_trace.py compare s1.txt s2.txt --trace t2.txt

# replay only as far as the first mismatch (exponential, then binary, on {maxtics})
python3 src/tests/parity/diff_trace.py bisect --hi 1953 \
    --cmd-a 'DL_STATEDUMP={dump} DL_MAXTICS={maxtics} "$D1/doomlegacy" -iwad "$IWAD" -playdemo demo1' \
    --cmd-b '"$D2/doomlegacy" -headless -maxtics {maxtics} -statedump {dump} -iwad "$IWAD" -file "$D2/legacy.wad" -playdemo demo1' \
    --trace-cmd '"$D2/doomlegacy" -headless -maxtics {maxtics} -statedump {dump} -tracedemo {lo}:{hi} -tracefile {trace} -iwad "$IWAD" -file "$D2/legacy.wad" -playdemo demo1'

# or start the full cap and kill both as soon as a flushed tic differs (2.x fflush each tic)
python3 src/tests/parity/diff_trace.py watch --hi 1953 --dump-a s1.txt --dump-b s2.txt \
    --cmd-a '...' --cmd-b '"$D2/doomlegacy" -headless -maxtics {maxtics} -statedump {dump} ...'
```

Placeholders in the commands: `{maxtics}` `{dump}` `{lo}` `{hi}` `{trace}`.
Exit 0 when the dumps agree, 1 on the first divergence, 2 if a run produces no dump.

Status of the patrol scenario (`run_state_compare.py <DOOM1.WAD> <1x> <2x> 3000 --tol 1.0`): the RNG index
is identical to 1x over 3000 tics and the zombie follows the same path; positions drift by about
0.1 map units over 2800 tics because 2x multiplies the friction in floating point where 1x uses
truncating fixed point (`--tol 0.1` reports tic 2798; `--rng-only` ignores positions).

Status of the combat scenario (`SCENARIO=combat`, a zombieman and an imp against an idle player):
RNG index, positions and health agree over 1200 tics (shooting, melee, fireball, pain, thrust, blood,
player death, and the monsters' `P_Random(pr_friends)` rolls over the dead player on the friends class
list, which 2x reproduces since the class lists were ported).

Status of the MBF scenario (`SCENARIO=mbf`: friend zombieman, enemy imp, enemy sergeant, friend imp and a
helper dog on E1M1, with a damaging sector): `MBF_ONLY=1,2,3` keeps only those monster indices (the player
is always kept). The full scenario and every subset tried agree for 1000 tics. Behaviours ported for this: player wall
sliding (fixed-point `P_SlideMove`), 1x's lossy fixed-point `P_InterceptVector` and its infinite-line test
for short traces in `PIT_AddLineIntercepts`, non-solid movers (corpses) passing living things under Boom
rules, `pursuecount` reset in `A_Look`, and the MBF `MF_JUSTHIT` memory of a melee attack.

## Running under ctest

`ctest` has three optional system tests that skip (exit 77) when their inputs are missing:

- `fsflags_system` needs `DOOM1.WAD` and `legacy.wad` in the build directory.
- `parity_*` of Doom compare with the recordings (see above) and need the shareware `DOOM1.WAD`, or `doom.wad` or
  `doom2.wad`, in the build directory.

### Missile scenario (`BOT_SCENARIO=missile`)

Two imps, a demon, a cacodemon and a barrel. Bot ticcmds agree with r1790 for 215 tics
(`parity_botcmd_missile`), then a slide leaves the bot 0.01 units off; the cause is open. Notes:

- `ref1x.patch` makes 1x's `regulate()` use the player number instead of the mobj address (ASLR made the
  1x reference non-deterministic). 2x's `Regulate` does the same.
- `Actor::CheckPosition` checks things before lines like 1x `P_CheckPosition`, so a missile blocked by both a
  wall and a thing hits the thing.
- A dead bot keeps `angleturn = pmo->angle >> 16` in its ticcmd.

### Weapons scenario (`BOT_SCENARIO=weapons`)

An arsenal and ammo beside the bot's start and a baron, an arachnotron, a cacodemon and a lost soul. The bot
fights, dies under the baron and respawns; ticcmds agree with r1790 for 655 tics (`parity_botcmd_weapons`).
What it needed:

- A Doom skull that slams a non-shootable thing (an item) still rolls `P_Random` and damages it
  (1x `p_map.c:768`); 2x returned early. Heretic/Hexen keep the early return.
- The z-reach test in `PIT_CheckThing` and the climb onto a thing in `Actor::TryMove` apply only to players,
  missiles and non-solid bouncers for the Doom family (1x gives `MF2_PASSMOBJ` to `MT_PLAYER` only).
- `Actor::XYMovement` splits a fast move into two steps (and fireballs into four) like 1x for the Doom family.
- A player's knockback uses the damage before the armor takes its share (`thrust_damage`).
- A Doom player runs 1x `P_CheckOnmobj` (`Actor::CheckOnMobj`) before its z movement, so a corpse under a monster
  stays on the floor instead of being thrown up by a thrust.
- `Respawn::Step`: the tic that notices the death only sets the timer, so the bot presses "use" one tic later.
- `ACBot::ResetState` is 1x `B_SpawnBot`: the bot's memory (look timer, targets, tasks) is cleared at every spawn.
- 2x does not overwrite a bot's last ticcmd yaw when it spawns, and `compare_cmds.py` does not compare the
  dumped pawn angle on a tic with "use" (2x respawns the pawn in that tic, 1x one tic later).

### Doors scenario (`BOT_SCENARIO=doors`)

No pickups, the bot starts in front of a door of E1M1: it looks for special lines, presses "use" at the door, goes
through the nukage room and on. Tics 1-376 agree (`parity_botcmd_doors`). Notes:

- `ACBot::SectorDamage` reads `sec->damage`: 2x turns the sector special into flags and a damage amount at load
  time, so decoding `sec->special` like 1x found no damage and the bot walked into nukage.
- The 1x move is a signed char that can reach +-127 (and wraps when a backup move is huge), 2x's ticcmd is a
  char of twice the units. The command is the 1x char doubled and clamped to 2x's range, so a 1x speed above 63
  (first at tic 349 here) moves the 1x bot more than the 2x one and the runs drift apart from there.
- `compare_cmds.py` maps the 1x jump button (64) to the 2x one (4).

## FS player functions (fsfuncs_system)

`mk_fsfuncs_wad.py` + `run_fsfuncs_test.py` run `playerarmor`, `playeraddfrag` and `skincolor` in E1M1;
the expected lines are what 1x prints for the same script. Notes:
- 1x prints every fixed-point value as `array` (`playerpitch`, `objangle`, `0.0`), so fixed results are not compared.
- `script_error` aborts the running script in both engines, so error paths are not in the sequence.
- `setcorona` edits the sprite light table (`hw_spritelight.cpp`); the test only checks that it runs. 1x tests for 7 args
  but reads 8 (its own doc lists 8); 2x accepts 3, 7 (dynamic radius unchanged) and 8. Fixed args given as plain ints are
  converted (24 means 24.0). The GL renderer uses an edited entry for sprites mapped to it; unedited lights keep 2x's own look
  (colour from RGB, alpha ignored; corona size = corona_radius/4). Software mode draws no lights, as in 1x.
- Deliberate differences: `playeraddfrag(p)` awards a normal frag to the score (player and team) instead of 1x's separate
  `addfrags` counter (not kept across levels or in savegames, not carried over when a player leaves), and `playeraddfrag(p,q)`
  runs the normal `Frag(p,q)`; `playerpitch` set applies to the pawn at once (1x sets
  `localaiming`, visible a tic later); `playerproperty` 0..2 (`extramovefactor`, `jumpgravity`, control lock) live in `fsmove.h`:
  extra move factor is added to the Doom-family movefactor, the jump speed replaces `jumpspeed` (Doom family),
  the lock empties the primary human player's ticcmd (bots are not locked); all reset at level end; no printed
  result, so only `test_fsmove_gtest` and the script not aborting are checked; `warp` with reset 0 leaves the map via `ExitMap`.
- Also covered: `mapthings`, `checkcvar` (unknown variable), `testlocation`, `get/setobjproperty`, `healobj`,
  `objstate`. `sectoreffect`, `setfade`, `setlinetexture` and `playdemo` have no printed result; `setlinetexture`
  with an unknown tag is an error in both engines (aborts the script, so it comes last).
- `objstate`/`get/setobjproperty` state selectors are indices of the 2x state table. `playdemo` is deferred through
  the console like every 2x demo start. `setfade` is drawn by `V_DrawFSFade` (software: palette blend, GL: tinted
  quad) and cleared with the level, like 1x `fs_fadealpha`. `clock`/`clocktic` use `game.tic`, the 2x `gametic` (counts across levels like 1x); the first level starts one tic later than in 1x (2x loads the level after incrementing the tic), so only `> 0` is compared.

### Heretic and Hexen demos against chocolate-doom

`run_raven_demo_test.py <heretic|hexen> <2x dir> <demo>` replays `demo1`–`demo3` in headless 2.x and
`compare_raven_dump.py` requires the same RNG index (`prndindex`) and player x/y/z/health on every tic
as a reference dump. Make the reference: apply `chocolate_raven_dump.patch` (`patch -p1`) to
chocolate-doom, build `chocolate-heretic` / `chocolate-hexen`, and run
`HX_DUMP=heretic_demo1.txt SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy chocolate-heretic -iwad heretic.wad -nosound -nomusic -timedemo demo1`
(the same for the other demos; name the files `<game>_demo<N>.txt`). Run the ctests with
`DL_HERETIC_WAD`, `DL_HEXEN_WAD` and `DL_RAVEN_REF` (the directory of dumps) set, and with a
`legacy.wad` rebuilt by `src/build_wad.sh` next to `doomlegacy`. Without them the Heretic demos compare the
shareware Heretic's own three demos with the recordings, and the Hexen ones skip (77).
`parity_heretic_demo1`–`3` and `parity_hexen_demo1`–`3`.

### Heretic random-input demos against chocolate-heretic

`run_raven_synth_test.py <2x dir> <episode> <map> <seed> [tics] [skill]` builds a demo of seeded random
inputs (`gen_raven_demo.py`: movement, turning, fire, use, weapon changes), plays it in headless 2.x and in
chocolate-heretic (built with `chocolate_raven_dump.patch`, run live with `HX_DUMP`), and compares RNG index and
player state on every tic with `compare_raven_dump.py`. It reaches maps, monsters, lava and sludge, volcanoes and
weapons that the three shipped demos never use. Episode 1 compares with the recordings (see above); the other
episodes need `DL_HERETIC_WAD` and `DL_CHOCOLATE_HERETIC` (the patched binary), else the test skips with 77. ctest names: `parity_heretic_synth_e<E>m<M>s<seed>`. Maps and seeds not in
`tests/CMakeLists.txt` still diverge: see `docs/REMAINING_GAPS.md`.

### Finding the missing roll: `raven_callers.py`

When a synth test says `RNG diverges at tic N`, run it again with `KEEP_DIR=<dir>`, then
`raven_callers.py <heretic|hexen> <2x dir> <dir> N [-deathmatch]`. It prints the vanilla and 2.x `P_Random` callers for
that tic side by side. It needs chocolate built with `chocolate_raven_dump.patch` and `chocolate_raven_rng_callers.patch`.

### `actor_diff.py` and `parity_sweep.py`

`actor_diff.py <s2.txt> <ref.txt>` names the first shootable thing that differs between the two dumps, tic by tic
(needs the actors patch for chocolate). `parity_sweep.py <heretic|hexen> <2x dir> <specs...>` runs many random-input
cases in parallel and prints one table; see the header of each script and `src/docs/PARITY_METHOD.md`.

### Doom cases the shareware demos miss

`run_doom_case_test.py order-sp|order-coop|order-dm|order-148|crush <DOOM1.WAD> <2x dir>` builds a small
E1M1 PWAD and a demo. `order-*` lists a zombieman before the player start, so thinker order and the coop
lastlook roll are visible. `order-dm` is a deathmatch demo: the player starts on a deathmatch spot, and
the dumps are checked for thinker order and spawn RNG. `order-148` records a version 148 demo with
1.48.18 and compares through tic 50, including the tic 9 wake. `crush` walks backward onto a W1 fast
crusher; the dumps are compared through tic 150, past the rising stroke where crushing pauses.
`run_addbottic_test.py <DOOM1.WAD> <2x dir>` checks that `-addbottic` adds a bot and needs no 1.48.18 binary.

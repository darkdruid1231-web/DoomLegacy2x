# How parity with vanilla is measured

Doom Legacy 2.x has to play Heretic and Hexen demos, and seeded random play, exactly as the original games do.
"Exactly" is checked with one technique: run both engines on the same inputs and compare a per-tic dump. The first
tic that differs points at the bug. This page is the method, the tools and the traps. Per-tool detail is in
`src/tests/parity/README.md`; open gaps are in `docs/REMAINING_GAPS.md`.

The reference for Heretic and Hexen is **vanilla** (chocolate-heretic, chocolate-hexen), not Doom Legacy 1.x:
1.x never had Hexen. For Doom, the reference is a patched 1.48.18 build (`ref1x.patch`).

## The idea

1. Both engines get the same input: a shipped demo, or a **seeded random-input demo** written by
   `gen_raven_demo.py` (Heretic) / `gen_hexen_demo.py` (Hexen). Random input reaches maps, monsters, damage floors,
   weapons, pickups and respawns that the three shipped demos never touch.
2. Each engine writes one dump line per game tic. The important fields are the **P_Random index** and the player's
   x, y, z and health. The RNG index is the sensitive one: every roll any actor makes moves it, so a monster that
   thinks one tic early, or a missed `P_Random()` call, shows up at once, long before anything is visible.
3. `compare_raven_dump.py` finds the first tic where they differ and says what (`RNG diverges at tic N: 2x a
   vanilla b`, or the field that differs).
4. Fix, repeat. A tic that was fixed becomes a ctest so it stays fixed.

## Tools (all in `src/tests/parity/`)

| Tool | What it does |
|---|---|
| `chocolate_raven_dump.patch` | Patch for chocolate-doom: `HX_DUMP=file` writes `P tic x y z health angle prndindex` per tic. Apply with `patch -p1` in the chocolate-doom tree, build `chocolate-heretic` and `chocolate-hexen`. |
| `chocolate_raven_actors.patch` | Apply after the dump patch: adds `M tic x y z health` for every shootable thing to the dump (`player` at the end for the other players). The cooperative tests and `actor_diff.py` need it. |
| `chocolate_raven_rng_callers.patch` | Apply after the dump patch: `HX_W=<tic>` or `<lo>-<hi>` prints every `P_Random` call with the caller's address. |
| `gen_raven_demo.py`, `gen_hexen_demo.py` | Write a seeded random-input demo as a PWAD (`demo.wad`, lump `XDEMO`). Players 1 to 4, skill, class (Hexen). |
| `run_raven_synth_test.py`, `run_hexen_synth_test.py` | Generate a demo, play it in chocolate and in headless 2.x, compare. Exit 77 = skipped (inputs missing). `KEEP_DIR=<dir>` keeps `demo.wad`, `ref.txt` and `s2.txt`. |
| `compare_raven_dump.py` | The comparison. `RUN0_ONLY=1` compares only the first life (see traps). |
| `actor_diff.py` | The first tic where *any* shootable thing differs, which is usually several tics before the RNG index does, and which thing and which field (`z 191.92 -> 223.20`). `actor_diff.py <s2.txt> <ref.txt>`; the synth scripts already ask 2.x for the full list (`DL_DUMP_SHOOTABLE=1`). |
| `parity_sweep.py` | Runs many cases in parallel and prints one table (in sync, or first bad tic and first bad actor). Vanilla dumps are cached, so the second sweep after a 2.x change only reruns 2.x. |
| `raven_callers.py` | Side by side list of vanilla and 2.x `P_Random` callers at one tic. This is how you find *which* call is missing or extra. |
| `run_raven_demo_test.py` | The shipped demos (`demo1` to `demo3`) against dumps made once with chocolate (`DL_RAVEN_REF`), or for the shareware Heretic against the recordings in `recorded/`. |
| `chocolate_doom_dump.patch` | The same for `chocolate-doom` itself: `HX_DUMP=file` writes `T tic prndindex` and an `M` line per player and monster, the format of `-statedump`. |
| `run_vanilla_demo_test.py` | The title demos of Freedoom and the shareware Doom against `recorded/vanilla-*`. `DL_CHOCOLATE_DOOM=<chocolate-doom> DL_1X_RECORD=1` records them again. |
| `diff_trace.py`, `compare_dumps.py`, ... | The Doom (1.x) side; see the README. |

Demos of Doom 1.9 or older play by vanilla's rules, not by Doom Legacy's (`VanillaDoomDemo()`): they were recorded
with vanilla, so with any other rule they drift off and the player dies early. Doom Legacy 1.x did that, and
`-legacydemo` plays them its way, for `run_demo_test.py`, which compares with 1.x.

2.x switches used: `-headless -nosound -statedump FILE -maxtics N -playdemo XDEMO -demoextend`, plus
`-tracedemo A:B -tracefile F -tracemonsters` for the per-call RNG trace (`RNG tic idx value caller`), `-deathmatch`
for a deathmatch demo. See AGENTS.md for what the trace flags log.

## One-time setup

```bash
# chocolate-doom needs SDL2 and SDL2_net (Debian/Ubuntu: libsdl2-dev libsdl2-net-dev).
# Apply the patches in this order: the actors hunks expect the dump patch already in p_tick.c.
cd chocolate-doom && for p in chocolate_raven_dump chocolate_raven_actors chocolate_raven_rng_callers; do patch -p1 < <repo>/src/tests/parity/$p.patch; done
mkdir -p build && cd build && cmake -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo .. && ninja chocolate-heretic chocolate-hexen
# binaries: build/src/chocolate-heretic and build/src/chocolate-hexen
# (if cmake trips over FluidSynth, add -DCMAKE_DISABLE_FIND_PACKAGE_FluidSynth=ON; the sound is not used)
# keep the symbols: raven_callers.py reads function names with addr2line

# shipped-demo dumps for DL_RAVEN_REF (repeat for demo2, demo3, and chocolate-hexen / hexen.wad)
mkdir -p /path/to/shipped-demo-dumps
HX_DUMP=/path/to/shipped-demo-dumps/heretic_demo1.txt SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
  build/src/chocolate-heretic -iwad /path/heretic.wad -nosound -nomusic -timedemo demo1

# 2.x: see AGENTS.md (out-of-tree cmake + ninja).
# build_wad.sh writes src/resources/legacy.wad by default; copy that file next to doomlegacy.
export DL_HERETIC_WAD=/path/heretic.wad DL_HEXEN_WAD=/path/hexen.wad          # never committed
export DL_CHOCOLATE_HERETIC=.../build/src/chocolate-heretic DL_CHOCOLATE_HEXEN=.../build/src/chocolate-hexen
export DL_RAVEN_REF=/path/to/shipped-demo-dumps
```

The IWADs, and any commercial data, stay out of the repository.

## The loop

```bash
cd src/build
# 1. find a divergence: Hexen map 7, seed 8, 1500 tics, skill 3, fighter, 1 player
KEEP_DIR=/tmp/w ../tests/parity/run_hexen_synth_test.py $PWD 7 8 1500 3 0 1
#    -> "RNG diverges at tic 344: 2x 179 vanilla 180"
# 2. which call? vanilla (left) and 2.x (right), same tic
../tests/parity/raven_callers.py hexen $PWD /tmp/w 344
#    a vanilla-only line (e.g. P_TryWalk) is the roll 2.x never makes; read the names around it
# 3. find out why: usually the state of one actor differs a few tics earlier. Look at where it first differs.
# 4. fix 2.x so that it does what *vanilla* does (see the traps), rerun step 1 until "in sync for N tics"
# 5. add the case to tests/CMakeLists.txt (the `foreach(spec ...)` list), `cmake .`, run ctest, commit
```

Heretic: `run_raven_synth_test.py <2x dir> <episode> <map> <seed> [tics skill players deathmatch]`, e.g.
`... 4 3 40 3000 3 4 1` is e4m3, seed 40, 3000 tics, skill 3, 4 players, deathmatch.

For a difference that is not an RNG roll (a position, a health value) the dumps give the tic. Look at what differs
and at the tics before it.

### Many cases at once, and a faster loop

```bash
# a quick tier after every change: 300 tics, a few dozen cases, in parallel
TICS=300 ../tests/parity/parity_sweep.py heretic $PWD 1-5:1-9:1        # episodes x maps are given as ranges E:M:SEED
TICS=1500 CLASS=1 ../tests/parity/parity_sweep.py hexen $PWD 1-13:4     # cleric, maps 1 to 13, seed 4
DM=1 PLAYERS=4 TICS=3000 ../tests/parity/parity_sweep.py heretic $PWD 4:3:40
```

`REF_CACHE=<dir>` (the sweep sets it to `$OUT/refcache`) makes the synth scripts keep the slow vanilla dump keyed by
the demo and the chocolate binary, so repeat runs after a 2.x edit take a second or two. A case that is "in sync" for
far fewer tics than asked is marked SHORT: vanilla ended the run early (a death it cannot continue), so most of the
case was not compared.

When a case differs, look at it in this order: `actor_diff.py` (which thing, which field, how many tics before the RNG
moved), then `raven_callers.py` (which roll), then a temporary print.

### Getting at what vanilla did

Add a temporary `fprintf(stderr, ...)` to the chocolate tree wherever you need it (the thing at the spot, its flags,
the weapon being given) and the same to 2.x, and read both at the tic that matters. Mark every such line
`TEMPDEBUG` (a single standalone line each), never commit them, and remove them with
`sed -i '/TEMPDEBUG/d'` (a whole line goes, so keep each print on one line). `grep -rn TEMPDEBUG engine include util`
must be empty before a commit. The chocolate tree is never committed either.

## Traps (each one cost time)

- **Run chocolate with `setarch -R`** (ASLR off). Vanilla reads freed memory in a few places and a fixed layout keeps
  the reference run repeatable. `raven_callers.py` also needs it to turn addresses into names.
- **Tic labels.** The 2.x dump and trace label a tic one higher than 2.x's raw `maptic`. Vanilla `leveltime+1` is the
  label. The scripts use the label everywhere. Do not mix.
- **Single player death.** With `-demoextend` vanilla reloads the level after a death and keeps its RNG index; 2.x
  starts a new game with index 0. Anything after the first death is out of scope, so the Hexen script compares the
  first life only (`RUN0_ONLY=1`).
- **Do not guess what vanilla does: look.** Two Heretic deathmatch divergences were written off as "vanilla reads
  freed memory" for a long time. Printing the probe mobj in vanilla showed it was a bloody skull (radius 4) and a
  crushed corpse (radius 0), both ordinary data. And one of them was a plain 2.x bug (a weapon table indexed in a
  different order). Only call something undefined behaviour after you have read the value.
- **2.x enums are not vanilla's.** mobjtype is vanilla index + 309 for Hexen; weapons are in a different order for
  Heretic; flag bits differ (vanilla `MF_SOLID` is 0x2, 2.x's 0x4). Any table copied from vanilla must be indexed by
  the 2.x value, not the vanilla number.
- **Heretic and Hexen share code in 2.x.** The line-special table, `ZMovement`, the pickup code. A fix that is
  right for Hexen can break Heretic: guard it with `game.mode == gm_hexen` or `gm_heretic`, and run both families
  of ctest before committing.
- **Full ctest takes about ten minutes.** Run it in the background; the environment variables above must be exported
  in the same shell command as `ctest`. The demo and synth subset is
  `ctest -R "parity_(heretic|hexen)_demo|parity_(heretic|hexen)_synth"`. After editing `tests/CMakeLists.txt` run
  `cmake .` first. Do not run `doomlegacy` by hand while a ctest runs.
- **Commit only after the check passes.** Chain with `&&`, not `;`.

## What this found (for scale)

Heretic: demo parity on `demo1` to `demo3`; 81 of 81 random deathmatch maps and 42 of 42 coop maps in sync over
2500 to 3000 tics. Hexen: the three demos, plus twelve random maps in sync (`parity_hexen_synth_m*`). The causes
were things like a missing `P_Random()` roll, a monster that thought on the wrong tic, a platform whose lowest floor
needed +8, a corpse that stood on something, a debris object that z-clipped against a monster (the fire demon's
rocks), a respawn probe of the wrong size.

Not covered: Hexen map 7 (the reference run does not finish), the cleric and mage classes, Hexen netgames, real
ENet netplay.

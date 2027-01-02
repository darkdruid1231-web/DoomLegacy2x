# AGENTS.md

Doom Legacy 2.x (`src/`). Out-of-tree CMake build, C++11. Networking is **ENet**
(`LNetInterface` in `src/net/n_interface.cpp`, `EnetNetworkAdapter` in
`src/net/EnetNetworkAdapter.cpp`). TNL was replaced by ENet. `TNL_STUB_BUILD`
(set in `src/CMakeLists.txt`) only keeps the old OpenTNL type names compiling.
There is no TNL library to enable. `src/lnet/` is an include-only stub.

How parity is measured, and how to find and fix a divergence: `src/docs/PARITY_METHOD.md`.
Open work: `src/docs/REMAINING_GAPS.md`. Historical parity notes: `src/docs/PARITY_GAPS.md`.
Tool detail: `src/tests/parity/README.md`.
Safe C++ ratchet (pinned 0.5.32): `tools/safec/README.md`.
Safe C++ migration plan: `src/docs/SAFE_CPP_MIGRATION_PLAN.md`.

## Branch and commits

- Branch off `main` and open a pull request against `main`. Do not push directly to `main`.
- Never commit `DOOM1.WAD`, commercial IWADs (`doom.wad`, `doom2.wad`, Heretic, Hexen, Chex, …), or reference binaries (a 1.48.18 `doomlegacy`, or that tree's `legacy.wad`).
- 2.x's own `src/resources/legacy.wad` is source. The shareware IWAD and the 1.48.18 binary stay outside the repo.

## Build

In-tree builds are rejected.

```bash
cd src
mkdir -p build && cd build
cmake -G Ninja -DCMAKE_BUILD_TYPE=Release ..
ninja
```

Windows is MSYS2 UCRT64 + Ninja. Do not use the MinGW Makefiles generator. See `src/docs/compiling.md`.

## Debug output

Only game messages go to the screen. Developer messages use `CONS_Debug(dbg::CAT_xxx, ...)`
(`include/debug_cats.h`): they always go to stdout and the log file, and reach the screen only while
their category is on. Categories: `video map acs special texture sound net demo ai game`.
Switch them on with the console command `debug <list>` (no argument lists them), `-debug acs,map`,
or `DL_DEBUG=acs,map`. `all`, `none` and `-name` work in the list; `-devparm` means all.

## Tests

```bash
cd src/build
ctest --output-on-failure
```

Run only the tests near the change, then open the pull request; CI is the gate. Do not run the full set first.

```bash
ctest -j4 -R ticstream  # tests near the change
ctest -j8 -LE nightly   # what a pull request runs (on 4 processors)
ctest -j4               # everything, as the daily run does
```

A pull request runs one netgame of each main kind; the other netgames (label `nightly`, the bad-connection ones among them) and the sanitizers run daily on `main`. After a change to netplay, run the netgames for that feature locally. A push to `main` runs no tests, and builds only if `main` is not exactly what the pull request built. If the daily run fails, fix it before other work. The sanitizer job plays the same tests with the game data, and also fails on any report that ASan or UBSan leaves, whether or not a test noticed. `src/get_test_data.sh <build folder>` fetches that data; configure a slow build with `-DTEST_TIME_FACTOR=3`.

WAD and 1.48.18 tests exit **77** when their inputs are missing (`SKIP_RETURN_CODE 77`). That is a skip, not a failure. CTest passes `${CMAKE_BINARY_DIR}/DOOM1.WAD` and the build directory. To run them instead of skipping:

1. Run `sh src/get_test_data.sh src/build`. It puts Freedoom in the build directory as `DOOM1.WAD` and the shareware Doom in `shareware/DOOM1.WAD`, where the comparisons with 1.48.18 look for it (a shareware `src/build/DOOM1.WAD` works too), and the shareware Heretic in `shareware/HERETIC1.WAD`. Do not commit any of them.
2. Put 2.x `legacy.wad` next to the binary (`src/build/legacy.wad`, from `src/resources/legacy.wad` or `src/build_wad.sh`). `doomlegacy` is already there after `ninja`.
3. Nothing more for the comparisons with 1.48.18: what it does is recorded in `src/tests/parity/recorded`. To run 1.x itself beside 2.x, point `DL_1X_DIR` at a build that contains `doomlegacy` and the real 1.x `legacy.wad`; 1.x needs a display (`DISPLAY`, or Xvfb). `DL_1X_RECORD=1` then replaces the recordings. Do that only when a test itself changed, or a new one was added: never to make a failing test pass.

```bash
export DL_1X_DIR=/path/to/ref1x
export DISPLAY=:77
ctest --output-on-failure -R 'parity_|fsflags|fsfuncs'
```

`fsflags_system` and `fsfuncs_system` need only the IWAD, `doomlegacy`, and `legacy.wad` in the build directory. `parity_patrol`, `parity_combat`, `parity_mbf_*`, `parity_demo1`–`parity_demo3`, `parity_botnodes_*`, `parity_botpath_*`, and `parity_botcmd*` compare with the recordings and need the shareware IWAD; `parity_heretic_demo*` and the `parity_heretic_synth_*` of episode 1 do so with the shareware Heretic, the other episodes need `DL_HERETIC_WAD` and `DL_CHOCOLATE_HERETIC`; `parity_doom_demo*` and `parity_doom2_demo*` need `doom.wad` and `doom2.wad` in the build directory. `MBF_ONLY` selects an MBF subset (`parity_mbf_enemies` is `2,3`, `parity_mbf_friends` is `4,5`, `parity_mbf_slide` is `1,2,3`, `parity_mbf_corpse` is `1,2,4`). `BOT_SCENARIO` selects the bot map (`combat`, `missile`, `weapons`, `doors`).

`phobia_regression` skips unless `DOOMLEGACY_IWAD` and `DOOMLEGACY_PHOBIA` are set. The script tests are Python (`parity/dltest.py` holds what they share), so they run on Windows too.

## Safe C++ ratchet (`tools/safec/`)

Safe C++ 0.5.32 (`safec++` / `safecc`) is an alpha checker. The tree already has
tens of thousands of unique diagnostic sites, so CI fails a pull request only
when a `(file, code)` count of unique sites **increases**. `SCX0028` and
`SCX0030` share one bucket, and SDL3 headers are scanned from a non-system
include path, so a different SDL prefix does not fail the check. Existing
sites are tolerated. Counts may fall; when they do, lower
`tools/safec/baseline.json`.

```bash
tools/safec/install.sh
export PATH="$HOME/.local/bin:$PATH"
# configure src/build with -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DBUILD_TESTING=OFF
python3 tools/safec/safec_ratchet.py check        # summary vs origin/main
python3 tools/safec/safec_ratchet.py baseline     # rewrite the baseline
```

The scan uses each TU's `compile_commands.json` flags plus
`-fsyntax-only -fsafe-c-bounds=proven -ferror-limit=0`. Unique sites are
`file:line:col:code`. Tests, thirdparty, GoogleTest, and generated
`ntexture.*.c` are excluded. Detail: `tools/safec/README.md`.

### Writing code that passes it

Run `check` on your change before the first commit, not after the pull request. Never raise the
baseline, and never mark engine code `DL_UNSAFE`, to get a pull request through.

- A new file has no baseline: it must have **zero** findings. In an old file, each finding you add has
  to be made up for by fixing one of the same code there.
- No new globals or mutable statics. State belongs to `Map`, `PlayerInfo` or `GameInfo`. Tables are
  `static const`.
- A new cvar is a global, so it adds `SCX0024` and `SCX0194` in `cvars.h` and in the file that defines
  it. Fix as many there: a cvar that one file uses is `static` in it and not in `cvars.h`, and its
  `CV_PossibleValue_t` table is `const`.
- New structs hold plain values (numbers, `vec_t`, `std::vector` of them), not pointers to actors, map
  things or sectors. A struct with a pointer in it is flagged wherever it is a local, a field or a
  reference parameter. Give every field a starting value.
- `.at(i)` instead of `[i]`, `.front()` and `.back()`. For the raw arrays of a map use `safe::item`,
  for bytes the rest of `safe/bytes.h`, for C functions and C strings `safe/cstr.h`.
- Do not keep a reference or a range-`for` into a member list while calling something that may change
  the map. Loop by index and copy what you need: `const Mark m = marks.at(k);`.
- No `new`, no `&local`, no iterators of `std::map`, `std::list` or `std::deque`. Call the function that
  already makes the thing (`Map::MoveDoor`, `Map::SpawnPlayerAt`, `Map::Nav`), or make one from the code
  that does it now, so that its count stays the same.
- Do not pass `this` and something inside it to the same call. Ask a `const` question and change your own
  fields: `if (mp->AssaultHolds(this)) vel.x = vel.y = 0;`.

## Parity tools (`src/tests/parity/`)

### Windowed demo / gameplay trace

2.x does nothing unless the window is set. Outside the window the hot path is one branch. A command-line flag wins over the environment variable. Pass `-tracefile`: the engine redirects stderr to `stderr.txt` soon after startup.

```bash
doomlegacy -headless -maxtics 50 -statedump s2.txt \
    -tracedemo 40:42 -tracefile t2.txt -tracemonsters \
    -iwad DOOM1.WAD -file legacy.wad -playdemo demo1
```

Same switches: `DL_TRACEDDEMO`, `DL_TRACEFILE`, `DL_TRACEMONSTERS`.

`-tracedemo <start>:<end>` (or one tic) logs, one line each, only in that inclusive window: `RNG`, `DMG`, `AIM` / `LATK`, and player `MOVE` / `SLIDE`. `-tracemonsters` adds monster moves.

`diff_trace.py` reads state dumps and, when given, trace logs. Exit 0 if the dumps agree, 1 on the first divergence, 2 if a run produces no dump. Placeholders: `{maxtics}` `{dump}` `{lo}` `{hi}` `{trace}`.

```bash
python3 src/tests/parity/diff_trace.py compare s1.txt s2.txt --trace t1.txt t2.txt
python3 src/tests/parity/diff_trace.py compare s1.txt s2.txt --trace t2.txt
python3 src/tests/parity/diff_trace.py bisect --hi 1953 --cmd-a '...' --cmd-b '...' --trace-cmd '...'
python3 src/tests/parity/diff_trace.py watch --hi 1953 --dump-a s1.txt --dump-b s2.txt --cmd-a '...' --cmd-b '...'
```

`compare` prints the fields that differ on the first bad tic, then the first trace line that differs (two logs), or the one log for that tic and one tic on either side. `bisect` replays only as far as the first mismatch (exponential, then binary, on `{maxtics}`). `watch` starts the full cap and kills both as soon as a flushed tic differs (2.x fflush each tic).

`compare_dumps.py` is the state-dump diff (first diverging tic: RNG index or actor state). A death restart sends the dump tic back to 1; the comparer walks each stretch between restarts in dump order. `run_demo_test.py <DOOM1.WAD> <2x dir> [demo] [tics]` is the ctest wrapper for `parity_demo1` (5025), `parity_demo2` (3835), and `parity_demo3` (2133). It skips with 77 without `DL_1X_DIR`, the IWAD, both binaries, and both `legacy.wad` files. `run_state_compare.py` is the patrol/combat/MBF driver behind `run_parity_test.py`.

### Software and OpenGL frames

2.x: `-framedump FILE -frametic N` with `-width` / `-height`, `-warp`, or `-timedemo`. No flag, no work. One tic per presented frame, no sleep. OpenGL reads the back buffer with `glReadPixels` before the swap (rows right-side up).

1.48.18 has no framebuffer flag. `src/tests/parity/framehook.c` is an `LD_PRELOAD` on `SDL_UpdateRect` that writes the same PPM when `leveltime` hits `DL_FRAMETIC`. `DL_FAST=1` advances the SDL clock instead of sleeping. OpenGL hooks `SDL_GL_SwapBuffers` when `DL_FRAMEGL=1` (the software hook stays quiet). Both GL runs use Xvfb and `LIBGL_ALWAYS_SOFTWARE=1`, not the dummy SDL video driver.

`compare_frames.py` subcommands: `run`, `report`, `selftest`. `--png` writes one image, `1.x | 2.x | amplified diff`. Exit 0 pass, 1 over tolerance, 2 run error, 77 missing input.

```bash
python3 src/tests/parity/compare_frames.py run --scene e1m1_open --iwad DOOM1.WAD \
    --bin1 "$DL_1X_DIR/doomlegacy" --legacy1 "$DL_1X_DIR/legacy.wad" \
    --bin2 "$D2/doomlegacy" --legacy2 "$D2/legacy.wad" --png e1m1.png
python3 src/tests/parity/compare_frames.py report a.ppm b.ppm --thr 8 --mae 6 --pct 8
python3 src/tests/parity/compare_frames.py selftest
```

`--renderer gl` is the OpenGL path. Scenes: `e1m1_open`, `demo1_e1m5`, `colortst`, `e1m1_corona`, `e1m1_skygen`. Tolerances are in the script (software MAE about 2–3; GL is looser). `run_frame_test.py <scene> <DOOM1.WAD> <2x dir> <common/wads> [soft|gl]` is the ctest wrapper. It uses `xvfb-run` when `DISPLAY` is unset.

ctest names:

- `parity_frame_e1m1_open`, `parity_frame_demo1_e1m5`, `parity_frame_colortst`, `parity_frame_e1m1_corona`, `parity_frame_e1m1_skygen`
- `parity_gl_frame_*` for the same scenes (skip 77 without the shareware `DOOM1.WAD` or OpenGL)
- `frame_compare_script` runs `compare_frames.py selftest` and needs neither

### 1.48.18 reference build

`src/tests/parity/ref1x.patch` against Doom Legacy 1.48.18: `console.c` echoes messages to stdout, `p_tick.c` writes the per-tic dump (`DL_STATEDUMP=file`, `DL_MAXTICS=N`) plus the bot-node, bot-path, and command-dump hooks. Apply and build:

```bash
patch -p1 -d <1x>/ < src/tests/parity/ref1x.patch
make -j4 MAKE_OPTIONS_PRESENT=1 OS=LINUX SMIF=SDL HAVE_MIXER=1
```

Needs `libsdl1.2-dev` and `libsdl-mixer1.2-dev`. Run that binary with the real 1.x `legacy.wad`. The bot hooks (`b_look.c`) apply to svn trunk from r1790 on, not to the 1.48.18 release; the recordings of `parity_bot*` come from r1790 and all others from the release. Later trunk revisions (r1806) play the stock demos differently. 2.x headless: `doomlegacy -headless -maxtics N -statedump f [-rndindex N] ...`.

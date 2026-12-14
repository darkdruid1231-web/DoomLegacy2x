# Parity tooling (1x vs 2x)

Reference build of 1x (Doom Legacy 1.48.18, SVN mirror), patched with `ref1x.patch`:
`console.c` echoes game messages to stdout, `p_tick.c` writes a per-tic state dump
(`DL_STATEDUMP=file DL_MAXTICS=N`).  Apply with `patch -p1 -d <1x>/ < ref1x.patch`, build with
`make -j4 MAKE_OPTIONS_PRESENT=1 OS=LINUX SMIF=SDL HAVE_MIXER=1` (needs libsdl1.2-dev, libsdl-mixer1.2-dev),
and run it with the real 1x `legacy.wad`.

2x runs headless: `doomlegacy -headless -maxtics N -statedump f [-rndindex N] ...` (virtual clock, SDL
dummy drivers, no rendering; 300 tics take ~0.3 s).

* `run_state_compare.sh` – patrol map in both engines, then `compare_dumps.py` reports the first
  diverging tic (RNG index or actor state).
* `run_patrol_compare.sh` – script-output comparison of the same map.
* `mk_patrol_wad.py` – builds the scenario PWAD.

Dump format: see `include/headless.h`.

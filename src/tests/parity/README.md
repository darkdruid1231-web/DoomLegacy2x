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
* `mk_patrol_wad.py`, `mk_combat_wad.py`, `mk_mbf_wad.py` – build the scenario PWADs (`SCENARIO=patrol|combat|mbf`).

Dump format: see `include/headless.h`.

Status of the patrol scenario (`run_state_compare.sh <DOOM1.WAD> <1x> <2x> 3000 --tol 1.0`): the RNG index
is identical to 1x over 3000 tics and the zombie follows the same path; positions drift by about
0.1 map units over 2800 tics because 2x multiplies the friction in floating point where 1x uses
truncating fixed point (`--tol 0.1` reports tic 2798; `--rng-only` ignores positions).

Status of the combat scenario (`SCENARIO=combat`, a zombieman and an imp against an idle player):
RNG index, positions and health agree over tics 1..221 (shooting, melee, fireball, pain, thrust,
blood, player death). Tic 222 diverges on purpose-less 1x behaviour: 1x leaves the dead player on
its "friends" class list, so every monster's `P_LookForMonsters` keeps rolling
`P_Random(pr_friends)`. 2x has no class lists and does not roll. This is a deliberate deviation (decided with the
project owner): 2x skips the roll, so the combat scenario is only expected to match up to the
player's death.

Status of the MBF scenario (`SCENARIO=mbf`: friend zombieman, enemy imp, enemy sergeant, friend imp and a
helper dog on E1M1, with a damaging sector): `MBF_ONLY=1,2,3` keeps only those monster indices (the player
is always kept). Agreeing with 1x for 300 tics: `2,3` (enemies only), `4,5` (friend imp + dog), `1,4`.
Known remaining divergences, all caused by one missing piece: 1x MBF searches for targets among
*monsters* through blockmap rings and then through a random-length prefix of the friends/enemies class
list (`P_LookForMonsters`, `P_MoveClasslistRangeLast`, p_enemy.c:2336-2415), and rolls `pr_friends` for it.
2x iterates all thinkers, so any enemy with a friend on the map draws a different number of random numbers
(e.g. `MBF_ONLY=3,4` at tic 9).  `1,2` additionally drifts by about 1 unit after 270 tics (player pushed).

## Running under ctest

`ctest` has three optional system tests that skip (exit 77) when their inputs are missing:

- `fsflags_system` needs `DOOM1.WAD` and `legacy.wad` in the build directory.
- `parity_patrol`, `parity_combat`, `parity_mbf_enemies` and `parity_mbf_friends` also need `DL_1X_DIR` (a 1x reference build, see above) and an X server for 1x (`DISPLAY`).

Example: `DL_1X_DIR=/path/to/ref1x DISPLAY=:77 ctest -R "parity_|fsflags"`.

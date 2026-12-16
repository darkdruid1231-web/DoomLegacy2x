# Doom Legacy to-do list

The parity work against 1x is tracked in [`PARITY_GAPS.md`](PARITY_GAPS.md).

Known gaps and open decisions, as of the 1x parity work. See `BUGS.md` for problems and `features.md` for what exists.

## Untested content

- Heretic and Hexen code paths (including the Hexen rule fixes) have never been run against real Heretic or Hexen WADs. Only `DOOM1.WAD` and `CHEX.WAD` have been available. Changes that are Doom-only are gated on `game.mode < gm_heretic`.
- Chex Quest: the crosshair and black-bar drawing (stretch of full-screen pics with `y == -1`) is untested, because no Chex newmaps WAD was available. It applies to both renderers.
- The GL renderer was not run in the headless parity tests; they cover game state only.

## Not ported from 1x

- Chex Quest plasma, rocket and BFG light colours. Lights now come from the shared table in `video/hardware/hw_lightdefs.cpp`, where the Chex torch, candle and column overrides are applied.
- Capture the flag, domination and assault game modes (planning stage), and bots as DLLs.

## Deliberate deviations and open decisions

- Monster momentum keeps 1x's `momy` typo (y momentum scaled by x momentum) in the dropoff and ledge-unstick code. No other port has it; it is Doom Legacy's own monster-momentum model. Revisit only if a parity scenario shows it matters.
- Things get `dropoffz` from the map geometry at spawn, while 1x leaves it at 0 until the first move. Judged harmless for torque.
- The player's thrust is fixed point in Doom-family games to match 1x; other games keep the float code.
- The bot path search clears node costs between searches. 1x never does, so a bot that searches the same route twice fails the second time there. The `-stalecost` test hook reproduces the 1x behaviour.

## Tests

- No 1x-versus-2x scenario makes a thing hang over a ledge, so torque is checked only by a unit test against the 1x formula. A barrel next to a platform edge in `tests/parity/mk_mbf_wad.py` would cover it.
- The shell-script parity and smoke tests are disabled on Windows. The tests that use POSIX sockets (`mserv_client`, `discovery_engine`) are not built there.
- The 1x reference build is occasionally non-deterministic, so the bot command comparison allows three tries (`DL_TRIES`). `umapinfo_smoke` once failed under `ctest -j2` and passed alone.
- The Windows build can only be checked through CI.

## Network

- ~~`SV_Close()`~~ Done.
- ~~`rpcSendOptions_c2s`~~ Done.
- Client cluster derivation done (from map info).
- Local player add/remove done (splitscreen).
- Bots: `B_RegulateBots` called on server start.
- Client wait uses `cv_wait_players`.
- ~~Multiplayer save/rejoin~~ Slots preserved on load.
- Test with more than two clients and with Heretic or Hexen.
- The old OpenTNL code is built as a stub (`TNL_STUB_BUILD`) and could be removed.

## Documentation

- ~~`legacy.md`~~ Multiplayer, bots, and splitscreen sections filled.


## Deep-dive additions (December 2026)

### Software renderer
- Software coronas: skeleton in `r_corona.cpp` (hooked into DrawVisSprite). Remaining: full alpha draw + light-table lookup.
- Software skins: colormap hook in `r_skin.cpp`. Remaining: per-skin translation tables.
- Implement `skygen` (or document as dropped).
- ~~Wire `maxsplats`~~ Done (cv_maxsplats limits wall splat pool).
- Implement or drop `watereffect` / `fogeffect`.

### Linedef specials
- ~~Implement MBF21 tagged scrollers (1024/1025/1026)~~ Done.
- Verify zeros and 271–279 in the XDOOM table.

### Polish
- Fix finale cast overflow and E2PAL first-time palette.
- Add Heretic finale fades.
- Address intermission spacing, splitscreen, and name-drawing TODOs.
- HUD: class data, mana vials, weapon pieces, message priorities.

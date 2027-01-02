# Remaining gaps (1x parity and open work)

Consolidated, independently verified view of open work as of December 2026 deep-dive on `feature/1x-parity-port`.
Full historical notes live in `PARITY_GAPS.md` and `TODO.md`.

## Priority 1 — Demo replay (task 112)

| Demo   | Map  | Status                                      |
|--------|------|---------------------------------------------|
| DEMO1  | E1M5 | 5025 dumps match (full lump, one idle tic short) |
| DEMO2  | E1M3 | 3835 dumps match (full lump, one idle tic short) |
| DEMO3  | E1M7 | 2133 dumps match (full lump, one idle tic short) |
| DEMO4  | —    | Not in shareware DOOM1.WAD                  |
| `doom.wad` and `doom2.wad` DEMO1–3 | see below | Five of the six match; `doom2.wad` DEMO3 still diverges on the second life |
| 1x-recorded demos | — | Not yet compared                     |

DEMO2 was compared tic by tic against 1.48.18. The match now runs for 3835 dumps. The tic 629 wake is the gunshot crossing a lift a shotgun guy lowered: linedef 179 is special 88, and 1.x lets a monster start that plat. The XDOOM table left `T_ALLOWMONSTER` clear on specials 4, 10 and 88 (and on the locked manual doors 32, 33 and 34), so 2.x ignored the crossing, the lip at linedef 178 stayed shut, and the zombieman's sector never got a soundtarget. `ConvertLineDef` now sets the monster-activation flag for those vanilla types. The same lifts also ran at the wrong speed (XDOOM stored 1 and 4; 1.x uses `PLATSPEED*4` and `*8` for the blazing plats), so the plat was still down after 1.x had raised it again. A zombieman walking on the returned plat then stopped at tic 819 because 2.x treated a higher neighbor as a ledge. 1.x applies that test only when a contacted line lowered `tmr_dropoffz` (`tmr_dropoffline`); `TryMove` now does the same. The tic 1167 X drift was the second slide along a diagonal wall. A short trace in 1.x uses `P_PointOnLineSide` (the `>>16` product); 2.x used an exact cross product, so the retry missed the wall and kept a different momentum. Short traces now use `P_PointOnLineSide`. The second-life tic 1825 RNG split was feet smoke in a damaging sector: 1.x `P_SpawnSmoke` returns immediately when the demo version is below 125, and 2.x was spawning the puff with two gameplay `P_Random` calls (monster `lastlook`, then the tic count). `SpawnSmoke` now follows that version gate and, from 1.25 on, uses the same four gameplay rolls as 1.x. Every dump both engines write for the 3836-tic lump matches (3835 dumps, `parity_demo2`). 1.x then records one more idle tic, RNG still 170.

DEMO3 matches the shareware lump (2133 dumps, `parity_demo3`). 1.x then records one more idle tic. The tic 870 miss was a sergeant pellet: autoaim returns dz/XY, a slope, and `LineAttack` treated it as sin(pitch), so the shot flew over the player and skipped the pain-chance `P_Random`. `AimLineAttack` now returns the sine of that slope. The later tic 1502 miss was a turbo-lower floor under a glowing light. The glow thinker was occupying `lightingdata`, which made the sector look busy, and the XDOOM height byte 136 aimed the floor 136 above the highest neighbor instead of 8. Glow, strobe and flicker no longer mark the sector busy, and specials 36, 70, 71 and 98 use height 8.

DEMO1 matches the shareware lump (5025 dumps, `parity_demo1`). 1.x then records one more idle tic. The tic 876 fall was sector 91, a nukage pool at -24 that 1.x had already raised to 56. Doom special 22 is a raise-to-nearest plat, and the XDOOM table turns it into ZDoom type 228, which 2.x did not run. That plat now rises at `PLATSPEED/2`, copies the front floor texture, clears the sector special, and stays up. Tic 1710 was a sliding barrel: a rocket with negative momentum took a half step in 2.x that vanilla does not take, so the blast caught the player. Tic 1892 was nukage on landing; 1.x does not apply that instant damage before v1.25. Tic 1954 was the same rocket counted twice: `Touch` already exploded it on the monster it hit during the spawn nudge, and `CheckMissileSpawn` exploded it again, so the player took the 64-point splash a second time and died. A later corpse slide missed a two-sided step because a dead player kept full height; 1.x quarters that height before v1.31. The fourth life then missed a barrel whose top was exactly at the fireball's feet: the height test treated that as overhead, and 1.x's test is strict.

### Registered Doom and Doom II demos

DEMO1–3 of registered `doom.wad` 1.9 and `doom2.wad` 1.9 were compared with 1.48.18. A single-player death
reloads the map and the dump tic goes back to 1; 1.48.18 does the same. `compare_dumps.py` now walks each
stretch between restarts, so a later restart no longer hides the first mismatch.

Fixed:
- Super shotgun pellets skipped the two vertical-spread `P_Random` calls and used `RandomS()`. They now use
  the 1.48.18 damage, angle and slope rolls, including the older demo-version order.
- Doom autoaim keeps the 1.48.18 fixed slope, so those pellet slopes match.
- Demo versions before 112 end a hitscan with no puff when both sides of the hit line have a sky ceiling.
- Pre-Boom demos clip things after a sector move with the blockmap walk, as 1.48.18 does.
- Doom hitscans use the full weapon range on the XY plane. A steep melee swing no longer ends short of a glancing target.
- Vanilla demos leave `EV_legacy` at 0, so `P_LookForPlayers` does not take the version 147 early stop. The search keeps going until two in-game players have been examined.
- Before Legacy 1.44 a missile is not stopped just because the floor ahead is above its feet. `TryMove` only rejects a step taller than 24, and `ZMovement` explodes the missile if it is still at or below the floor.
- A platform clips things once, inside the floor move. A second clip after a corpse was crushed to radius 0 dropped that corpse to the floor under its center one tic early.
- A dead Doom floater loses `MF_FLOAT`, so a cacodemon corpse falls instead of stepping toward its target's height.
- Before Legacy 1.12 a Doom melee skips the ledge height test, so an imp below the player still attacks.
- A vanilla-demo player still walks over a monster on a lower floor, and does not land on that monster while falling. Standing on things starts at Legacy 1.31.
- Doom switch 102 lowers a floor to the highest surrounding floor. The translated move kept a positive speed, so the floor snapped to its destination in one tic. A positive speed now points down when the destination is below. A turbo lower that already passes a negative speed is unchanged.
- God mode and invulnerability ignore damage below 1000, but 1.48.18 applies the damage thrust first. 2.x returned before that thrust, so an invulnerable player did not recoil.
- A Doom skull that slams into something returns to its spawn state during the hit, before z movement. The spawn state's look can retarget the skull on that same tic. The state change had been deferred until after the thinker.
- `A_SkullAttack` drops a target whose health is already 0 and does not charge the corpse, as 1.48.18 does.

Registered demo status (1.x writes one extra idle tic, same as shareware). Each matching demo is compared through the last tic both engines dump. The lump itself is one command tic longer:

| IWAD | Demo | Map | Lump tics | Compared | Result |
|------|------|-----|-----------|----------|--------|
| `doom.wad` | DEMO1 | E1M5 | 1710 | through tic 1709, the last shared dump | matches (`parity_doom_demo1`) |
| `doom.wad` | DEMO2 | E2M2 | 2347 | through tic 2346, the last shared dump | matches (`parity_doom_demo2`) |
| `doom.wad` | DEMO3 | E3M5 | 3863 | through tic 3862, the last shared dump | matches (`parity_doom_demo3`) |
| `doom2.wad` | DEMO1 | MAP11 | 1205 | through tic 1204, the last shared dump | matches (`parity_doom2_demo1`) |
| `doom2.wad` | DEMO2 | MAP05 | 2001 | both lives, 1916 + 84 tics, last shared dumps | matches (`parity_doom2_demo2`) |
| `doom2.wad` | DEMO3 | MAP26 | 4471 | first life matches; second life is a known skip | `parity_doom2_demo3` compares the first life; segment 2 is a documented 1.48.18 bug |

The earlier `doom.wad` DEMO2 tic 268 report was a stale dump. A fresh run of the tree before the hitscan fix already matched that tic; the real first mismatch was tic 1403, a berserk punch that aimed at an imp and then missed because the XY range had been shortened by the aim slope.

`doom.wad` DEMO3 tic 2368 was an invulnerable player hit by a baron. 1.48.18 applied the thrust and kept health at 100; 2.x skipped the thrust. After that fix the demo stayed in sync until tic 3734, where a lost soul charged a corpse. 1.48.18 `A_SkullAttack` clears a dead target and does not start the charge. The earlier slam also has to enter the spawn state before z movement, or the skull floats to the wrong height and a later charge hits another skull.

`doom2.wad` DEMO3 first life matches through the death at tic 1182. On the reload, 1.48.18's dump has two extra player things at (60, 0) and (69, 0), and the RNG index is 183 instead of 181. MAP26 has one player-1 start. Those two things are voodoo dolls. `P_LoadThings` fills and spawns one map thing at a time, and the player start is thing 0, so `P_SpawnPlayer` scans every mapthing slot before the later slots have been loaded. `Z_Malloc` does not clear the block. On this reload the leftover bytes in slots 73 and 241 read as type 1 with a null mobj, and 1.48.18 spawns a doll for each. Each doll's `P_SpawnMobj` takes the version 109 lastlook roll, which is the two extra RNG steps. The dolls are not inert: by tic 8 a lost soul is in a different place, and by tic 100 the doll at (69, 0) has health 89. The first load of the same map does not spawn them, because those leftover slots then have a non-null mobj pointer. `doom2.wad` DEMO2 also reloads and does not grow extra dolls, so the leftover depends on the previous level's freed blocks. 2.x clears `mapthings` and loads every thing before spawning the player, so it does not see those slots. Copying the dolls would mean reproducing 1.48.18's zone contents after the first life, which 2.x's allocator does not share. Ruled out as the first mismatch: a missing lastlook roll on a real MAP26 thing, a different real spawn order, and state left in the player or the RNG across the death. The first life uses the same 203 rolls and the same actors. **Decided (2026-12-26): left as it is.** It is a 1.48.18 bug and 2.x does not imitate it. `parity_doom2_demo3` now runs this demo: the first life must match, and the second life is a known skip (`compare_dumps.py --known-from-segment 2`).

Other Doom mismatches with 1.48.18, fixed against `main`:

- Deathmatch demos spawn players at the deathmatch starts. The deathmatch spots now use the same unused-spot timer as the coop starts, and a pre-1.29 deathmatch spawn takes the lastlook roll after the map things. `parity_doom_order_dm` compares thinker order and spawn RNG.
- A version 148 demo with a monster listed before the player start matches through tic 50 (`parity_doom_order_148`). The demo's zero compatibility vector had turned pursuit back on, so the monster kept a target threshold and skipped the help-friend roll at tic 9.
- `parity_doom_crusher` compares through tic 150. Doom crushers damage only on the downward stroke, so crushing pauses while the ceiling rises, as in 1.48.18.
- Doom fast crushers 6, 77, 164 and 183 now become generic crusher special 205. The translated bytes are down speed 16, up speed 16, NoSlowdown and damage 10. Left as special 42, those bytes were read as a slow crush that dealt 16 damage, and the crusher reached the player about 56 tics late.

## Priority 2 — Software renderer fidelity (expanded from task 115)

Independent comparison of 1x `r_*.c` vs 2x `video/r_*.cpp`:

- **r_splats**: Fully ported (~660 lines both sides). `cv_splats` on/off works. `cv_maxsplats` is now wired (wall splat pool limit, matching 1x; floor splats still use MAXLEVELSPLATS).
- **r_sky**: `cv_skygen` is real and active. `r_skygen.cpp` is the 1.48.18 blob-enclosure generator: dominant-colour fill, `sky_blob` merge and enclosure, `edge_by_slope`, and the star modes. Generated columns are 240 rows and the sky drawer samples with that height (not a 256-row mask).
- **r_things**: Software coronas use the same per-sprite light table as the hardware renderer (`LookupSpriteCorona` / `hw_lightdefs`), including colour, radius and flicker. Sprites with no corona are skipped. Software skins are loaded by the S_SKIN loader in `r_sprite.cpp` (sprite, face, colour translation, and the ten `ds*` sound replacements). See `src/docs/SKINS.md`.
- **r_segs**: Core wall, thick-side, masked, and splat paths exist. 1x’s custom drawmem/pool16 helpers and deeper fog/opening management are simplified or absent.
- **watereffect / fogeffect**: Cvars use the 1.x effect list (Clear, Fog Dust, Fog Sheet, …). `r_fogwater.cpp` keeps the `fweff` table. Linedef specials 300/301/302/304 read a `#aaaX` upper texture into that table, and the software plane drawer uses the alpha (translucent span) or a fog span. Translucent swimmable floors are drawn by the 1.x screen-copy water span, far to near with the other 3D floors: what is behind is copied, and the water is mixed over that copy with a ripple. Fog floors stay on the fog span.

Image comparison (task 115) is in. E1M1 tic 15 and DEMO1 tic 250 match 1.48.18 within MAE 1 and about 4% of pixels over an 8-level threshold (column edges and one status-bar face pixel). colortst tic 8 is MAE 1.48 and 3.6% of the view: the right-edge strip (x=280–319, y=0–62) was gray because linedefs 242/260/280–306 never became the Hexen extension the sidedef loader and the fog-sheet drawer understand, and a missing colormap lump did not fall back to extra colormap 0 the way 1.48.18 does. Gamma 0 is the raw palette. Still open: DEMO1 tic 40's floor (MAE 7.6), and a 5-pixel-wide colortst column at x=196. Tolerances are in `tests/parity/compare_frames.py`. `e1m1_corona` and `e1m1_skygen` (skygen mode 12) match the same E1M1 frame. `fogtst.zip` and `waterfail.wad` do not run in this 1.48.18 build against shareware.

OpenGL, same scenes (`parity_gl_frame_*`, Xvfb + llvmpipe), is compared at 640x480. In a wider window 2.x widens the view (Hor+) and keeps the HUD 4:3 where 1.48.18 stretches both; that is deliberate, and at 320x200 it swamped everything else (E1M1 view MAE 9.9, colortst 11.2). At 4:3, E1M1 tic 15 is view MAE 1.3 and colortst tic 8 is 1.9. DEMO1 tic 250 is 5.8 (software draws that frame within 1.4). Sprites stand on their thing as in 1.48.18 `HWR_ProjectSprite`, and only the rocket kinds, lamps, torches and candles have a corona; what is left in that frame is mostly the shade of the translucent blood and of the nearer right-hand wall. Bloom, SSAO, deferred, FXAA, god rays and volumetric fog are 2.x-only and default off. `gr_quality` defaults to Medium, a sharper filter than 1.48.18's Bilinear when the user has not set `gr_filtermode`.

## Priority 3 — Linedef specials

Audited against Doom Legacy 1.48.18 (`P_CrossSpecialLine`, `P_UseSpecialLine`, `P_ShootSpecialLine`, `P_SpawnSpecials`, `P_SpawnScrollers`, `P_SpawnPushers`). `ConvertLineDef` in `p_xlat.cpp` rewrites those numbers for Doom and Doom II. Heretic keeps its own conversion table. `linedef_gtest` fails if a Doom special 0–306 converts to a type 2.x does not execute.

- **271** is unused. 1.48.18 has no MBF sky-transfer case. **272–279** are FraggleScript triggers (walk, use and gun; one-shot and repeat; 273 and 275 are one-sided). They become extension 150, subtype 128. A monster can cross 272–275 only when the line has the all-trigger flag. Use and gun script lines are player-only. A gun line does not change the switch texture.
- **270** and **296–299** are unused. **284–288** stay render-only translucency: the drawer reads `doomspecial`, and the special itself is cleared so a crossing does nothing. **292–295** (vertical wind and current) are not executed. The pusher thinker applies horizontal wind, current and point push.
- XDOOM zeros that 1.48.18 does run are rewritten: floor and ceiling light **213/261**, friction **223**, wind **224**, current **225**, point push **226**, scrollers **214–218** and **245–255**, instant movers **290/291**. Left alone, 223–225 and 245–250 were a ZDoom floor scroller, a ceiling scroller, an elevator or a donut.
- XDOOM targets that had no handler now run. **205** is the crusher: fast crush is `CEILSPEED*2` and does not crawl when blocked, and the damage is 10. **230** is the raise-and-change plat at `PLATSPEED/2` (height byte 3 is 24, 4 is 32). **231** toggles the floor between the floor and the ceiling, and a second press wakes the plat that is waiting. Turbo stairs **100/127/257/259** use speed 4, a step of 16, and crush. Wall scrolls **48** and **85** move by one unit. Doom **151/166/186** lower the floor as well as raising the ceiling. A Doom teleport byte unpacks into a target and the teleport flags, so monster-only and line-to-line teleports work. Hexen special 70 still passes its arguments separately.
- **242, 260, 280–283, 289, 300–306** were already rewritten into the Legacy extension. Boom generalized lines and MBF21 scrollers 1024–1026 are unchanged.
- 1.48.18 clears linedef 264 even when the teleport does not happen. 2.x clears it only when the teleport works.

## Priority 4 — Menus and UI polish (tasks 119–122)

- Menu code volume: 1x `m_menu.c` 7191 lines vs 2x `menu.cpp` 3875 lines. Many 1x pages and cvars remain console-only or absent.
- Finale / intermission / HUD FIXMEs and TODOs (cosmetic for standard Doom, more noticeable on endings and Hexen):
  - Finale end now returns to GS_INTRO (title).
  - Cast scroll is clipped to the frame buffer.
  - E2PAL is applied every time the underwater screen is drawn.
  - Heretic finale stages trigger screenwipe for fade out/in.
  - Intermission spacing restored to 33; player names drawn above faces.
  - HUD comments updated for message priority and word-wrap.

## Priority 5 — Other open items

| Item | Status | Notes |
|------|--------|-------|
| Heretic/Hexen IWADs (116) | Demos in sync | Heretic `demo1`–`demo3` and Hexen `demo1`–`demo3` match vanilla (chocolate-heretic / vanilla Hexen per-tic dump: `prndindex`, player and COUNTKILL things) for their whole length. Random-input demos (`parity_heretic_synth_*`: hard, nightmare, baby and long runs over E1–E5) also match. Sweeps of seeds 13–33 over E1–E5 at skills 0–4 and up to 4000 tics find no divergence. The shareware Heretic runs under ctest without a commercial WAD: its three demos and the runs on E1, compared with recordings; the items and weapons vanilla leaves out of it are left out. Cooperative netgames (2 to 4 players, played as a demo) also match chocolate-heretic over 200+ sweep runs at skills 3 and 4 (see Netgame parity); real network play has the three-client smoke run only |
| Chex light colours (117) | Done | Plasma, rocket and BFG colours are in `hw_lightdefs.cpp`; Chex also suppresses the Doom torch/candle coronas |
| 1x savegame reader (118) | Missing | 2x uses own format; 1x `p_saveg.c` is 4145 lines |
| Per-special scenarios (113) | Open | Extend parity maps; gcov 1x |
| Round-trips (114) | Open | config.cfg, .deh/.bex, FraggleScript |
| Menu parity test (122) | Open | Automated cvar exposure check |
| Polyobjects / morph | Done | Move, rotate, crush, block, mirror, subsector and blockmap relink, morph/unmorph. `polyobj_morph_gtest`. Edge cases below. |
| Network protocol | Out of scope | ENet vs 1x UDP (lockstep as in 1x, see `NETPLAY.md`) |
| Safe C++ migration | Plan in `SAFE_CPP_MIGRATION_PLAN.md` | Ratchet is in `tools/safec/`. C library wrappers cover util_base and audio. Hardware OpenGL calls, `v_video.cpp`, `v_canvas.cpp`, `r_data.cpp`, `r_font.cpp`, and the automap use vouched wrappers. Software coronas read and write their image through bounds-checked helpers. Software splats clear their storage through `safe::fill`. The fog and water table copies and clears through the same helpers. The chat HUD builds its hint pairs from `std::string`. The console copies and formats through the C library wrappers. Animation definitions compare tokens through `safe::strcasecmp`. Skin colour names and sprite prefixes use the same helpers. Font glyph colours copy through `safe::copy`. Plane height and visplane tops clear through `safe::fill`. Software screen and wipe copies use `safe::copy`. Header initialization covers compat, player, bot, and the OpenGL renderer structs. The util_base pilot covers demo format, tic stream, net repair, and palette copy. Video, menu, and interface use checked map lookups and initialized locals. Later phases stay open |

## Deliberate deviations (not bugs)

- Monster momentum keeps 1x `momy` typo in dropoff/ledge-unstick.
- Things get `dropoffz` from map geometry at spawn (1x leaves 0 until first move).
- Player thrust is fixed-point in Doom-family games.
- Bot path search clears node costs (1x does not; `-stalecost` hook reproduces).

## How to prove the next layer

1. DEMO1, DEMO2 and DEMO3 match the shareware lumps (each one idle tic short of 1.x). Shareware has no DEMO4. 1x-recorded demos are still open.
2. Software frames: E1M1 tic 15, DEMO1 tic 250 and colortst tic 8 match 1.48.18 (colortst MAE 1.48, 3.6% of the view). Corona and skygen captures of that E1M1 frame match too. A thin colortst column at x=196 and some demo floors are still open (`parity_frame_*`). OpenGL frames of the same scenes are in `parity_gl_frame_*` (at 4:3: E1M1 view MAE 1.3, colortst 1.9, DEMO1 5.8). The SDL2 gamma ramp, NL mag filter, sector colormap tint and the weapon-flash point light are fixed. Floor texel alignment and demo sprite edges still differ.
3. Linedef specials 0–306 are audited (`linedef_gtest`). MBF21 scrollers 1024–1026 are in `SpawnLineSpecials`. Vertical pushers 292–295 are not executed.
4. Decide menu surface and fix the listed finale/HUD polish items.
5. Heretic cooperative and deathmatch netgames match vanilla as multi-player demos (deathmatch with `-deathmatch` given to both engines, 78 of 81 sweep runs agree on every tic; the rest are the e3m6 runs, where a Clink acts one tic late); real ENet play and Hexen netgames have no vanilla comparison. Hexen has no random-input comparison yet.


## HUD TODOs applied
- Flight icon spins only while flying (`MF2_FLY`).
- Mana vial proxies and weapon-piece icons added to Hexen HUD.
- Armor piece icons enabled.
- Frag table allocation clarified with null check.
- Message priority and word-wrap comments updated.


## HUD widget refinements
- `HudVial` widget added for mana vials (vertical fill proxy).
- `HudFadeIcon` widget added for armor pieces (nothing / fuzz / alt / normal).


## Chex light colours (task 117)
- Plasma, rocket, and BFG light colours added to `s_defSprLights` in `hw_lightdefs.cpp`.


## Remaining stubs and multiplayer gaps (December 2026)

### Network
Networking is ENet (`EnetNetworkAdapter`, `LNetInterface`). `TNL_STUB_BUILD` only keeps the old OpenTNL type names compiling. There is no separate TNL library to enable.

- ~~`SV_Close()`~~ Implemented and called from `SV_SetServerState(false)`.
- ~~`rpcSendOptions_c2s`~~ Implemented (sends PKT_OPTIONS_C2S with payload).
- Client derives its cluster from the map in the game-start packet (`initial_map`), not from map 1.
- Local player add/remove now matches splitscreen count (excess players removed).
- Bots: `B_RegulateBots` is called on the server path when starting; client mirrors the request.
- Client wait uses existing `cv_wait_players` (set by `-server N` via `NetWait_ParseCommandLine`).
- `-dedicated`/`-server` with `-warp` opens the socket before the map starts. Previously that path never called `SV_SetServerState`, so nobody could join.
- The server reads every datagram waiting on the socket each tic (capped at 256). One packet per tic left the other clients' ticcmds queued, and the single pending-command slot kept only the one that was read.
- The listen host accepts up to `sv_maxplayers` (32). It used to stop at 16.
- Game-state packets are up to 8 KB, which fits 32 players, and the receive buffer matches that. A 1450-byte buffer was cutting the packet off once it held about 15 pawns.
- Multiplayer save/rejoin: remote slots are kept on load. A joining client with the same name takes that slot back (the address hash includes the UDP port, so a new connection does not match it). A full server still accepts that rejoin. A mid-game disconnect is `PST_REMOVE` and the next join is a new player.
- Checked with one server and three clients on localhost (`ThreeClients.JoinPlayAndRejoinOverENet`: join, one ticcmd each in a single server update, chat, rename, suicide, viewpoint, disconnect, rejoin into the same slot). `enet_multiclient` runs the same shape in the real binary against `DOOM1.WAD` (three players walk on E1M1). Heretic and Hexen pass the same `run_enet_multiclient.py` smoke run (three clients join and walk); vanilla comparison exists only for Heretic cooperative play as a multi-player demo (see Netgame parity).

### Other incomplete areas
- 1x savegame format reader missing.
- Some 1x menu pages/cvars deliberately not exposed (console still works).
- Software renderer: skygen and the screen-copy water span run. Frame comparison covers E1M1, a DEMO1 tic, colortst, coronas and skygen. The colortst fog-sheet strip matches; a 5-pixel column at x=196 and some demo floors still differ.
- OpenGL (SDL2): the back buffer is captured and compared with 1.48.18. Colored sector light, the gamma ramp and NL filtering work. DEMO1 wall and translucency shades still differ slightly (`parity_gl_frame_*`). The E1M1 opening does not show a sky or a torch.
- Scattered TODOs in MD3, map and actor (mostly edge cases). Polyobject and morph TODOs in `p_polyobj.cpp` / `p_user.cpp` are done (`polyobj_morph_gtest`).
- `legacy.md` multiplayer, bots, and splitscreen sections filled.

### Netplay is lockstep; Doom works from level to level

New games, joining, leaving and changing maps stay in sync. See `NETPLAY.md` for the design and the
steps still open (packet loss, Heretic/Hexen, host migration).

### What already works for multiplayer
- Join, play, download missing files, chat, suicide, options, viewpoint, disconnect and save-slot rejoin, over ENet, with more than two clients (Doom shareware). Heretic and Hexen pass the same `run_enet_multiclient.py` smoke run (three clients join and walk); vanilla comparison exists only for Heretic cooperative play as a multi-player demo (see Netgame parity).


## RPC edge cases (December 2026)

### Fixed
- Options, suicide, POV-change, message, and kick handlers check `getRemainingBits()` before reading.
- `readString` fails when the packet ends before the NUL or the text does not fit in the buffer. A short read used to look like a shorter string of zeros, and the next field was then parsed from nothing. Chat, message, netvar, kick, the connect reject reason, the roster, server info, netvars and the file list all stop on that failure. A short roster does not mark the players it has not listed yet as gone. A short join request adds nobody.
- Player options fail the decode when the name is longer than 32 characters or the fixed tail is missing, before the rate limit is charged.
- Ticcmd and game-state decodes still fail closed on a short packet.
- String reads use an explicit cap at the call (256 bytes, 32 for a player name, 64 for a roster name).
- `PKT_DISCONNECT` marks players `PST_REMOVE`, clears the connection pointer, and does not touch the connection after a client has deleted it.
- POV change verifies the target is owned by the connection or that spying is allowed.
- Options reject empty or over-32-character names after the ownership check.
- Chat, suicide, and options are rate-limited per connection (8 / 35 / 10 tics).
- Tests: `rpc_decode_gtest`, `join_engine_gtest` (`RpcDecode`, `PlayerOptionsWire`, `JoinDecode`, `ThreeClients`), `netfile_gtest` (`ACutOffListIsRejected`).

## Float `Random()` call sites

A survey of `engine/` finds 19 uses of the float generators (`Random`, `RandomS`, `RandomGauss`).
Heretic gameplay had two, `A_BoltSpark` and `A_FirePhoenixPL2`; both now use the vanilla table RNG
and vanilla arithmetic. The rest are Doom-only (`p_pspr.cpp` scatter, `p_enemy.cpp` drops and
boss-brain rockets), Hexen (`p_xenemy.cpp`, no random-input comparison exists yet) or bot AI
(`bots/acbot.cpp`). Hexen's sites are still unverified.

## Netgame parity

Heretic cooperative netgames are compared with chocolate-heretic as a demo with 2 to 4 players
(`gen_raven_demo.py ... [players]`, ctest `parity_heretic_synth_coop*`). Both play the same cmds; the
reference header's `playeringame` marks `netgame`. What made them agree:

- 2x plays a demo with several players as that many local players (`cv_splitscreen` is set for the demo and
  put back once the demo's game is gone; changing it earlier removes the players and crashes).
- Each player's spawn roll and thinker place follow its start in the thing list (`player_roll_index[4]`).
- In a netgame the monsters look for players again when they cannot see their target, and the Heretic and
  Hexen "player is dead, hunt monsters" code is single player only (`game.multiplayer` counts as a netgame).
- Demo players do not telefrag on spawn, and hurt each other (no team damage check).

Sweeps of 2, 3 and 4 players over eight maps with seeds 21 and 22 agree on every tic the reference
demo runs. Deathmatch (`parity_heretic_synth_dm*`): level-start spots, fog and rolls, respawn after USE one tic later
as in `G_Ticker`, the vanilla weapon pickup rules, integer armor, auto-use of inventory health in deathmatch (urns add health without the 100 cap), and fast
crusher special 77. Slide movement re-reads the momentum after the first move (a teleport zeroes it), and Heretic stairs
build at FLOORSPEED. Known differences: e3m6 (a Clink acts one tic later than vanilla), and vanilla's own
segfault on e2m2. Not covered: real network play (the three-client smoke run only), coop respawn
telefog, Hexen netgames, and netgames with the 2x ENet protocol itself.

## Respawn comparison (`-demoextend`)

Vanilla Heretic ends a demo at the first respawn unless `-demoextend` is given. The synthetic specs now pass it,
so respawns are compared. `compare_raven_dump.py` compares the k-th run of tics of each dump with the k-th run of
the other, because a single-player respawn reloads the level and the tic count restarts.

Last sweeps (2500-3000 tics, `-demoextend`): deathmatch 81 of 81 in sync (1 to 26 maps, 2 to 4 players; the last two,
e3m2 s34 np3 and e4m3 s40 np4, are the `parity_heretic_synth_dmlong*` tests), coop 42 of 42. Those two were once
thought to be a vanilla read of freed memory; they were not. Vanilla G_CheckSpot probes with players[n].mo, the
player's old mobj: after A_SkullPop that is the MT_BLOODYSKULL (radius 4, height 4), and a corpse that a closing
sector crushed has radius and height 0, so vanilla accepts spots a full-size player would not. `RavenSpotFree` now
probes with that size. The e4m3 run also showed a weapon-pickup bug: `GiveWeapon` indexed vanilla's WeaponValue table
by 2x's different weapon order (gauntlets second, phoenix rod before skull rod), so a pickup did not switch weapons.

## Hexen random-input comparison

`gen_hexen_demo.py` writes a seeded random-input Hexen demo; `run_hexen_synth_test.py <build> <map> <seed> [tics skill class players]`
plays it in chocolate-hexen (`DL_CHOCOLATE_HEXEN`, built with `chocolate_raven_dump.patch`, `-demoextend`) and in 2.x
headless, then runs `compare_raven_dump.py`. ctest runs `parity_hexen_synth_m<map>s<seed>` (skip 77 without
`DL_HEXEN_WAD` and `DL_CHOCOLATE_HEXEN`). One player, fighter, 1500 tics, skill 3:

- In sync and in ctest: map 3 seed 4, map 8 seed 9, map 2 seed 3, map 1 seed 1, map 1 seed 2, map 6 seed 7, map 5 seed 6, map 9 seed 10, map 10 seed 11, map 13 seed 14, map 11 seed 12, map 12 seed 13.
- Map 1 seed 2 was a fire demon spawning rocks on itself: the rocks (non-shootable, no vanilla MF2_PASSMOBJ) landed on the demon through the z-clip and gave it their z momentum. In Hexen only the player and shootable things now do the z-clip.
  at tic 607; with the narrower rule it diverges at tic 344, so the skip rule is not yet exactly vanilla's.
- Map 4 seed 5 is in sync for the 231 tics the reference runs (it ends there); not in ctest.
- Map 7 seed 8: Hexen MAPINFO warp 7 is Shadow Wood (`MAP13`). The IWAD has no `MAP07` lump, so a demo that asks for map 7 used to produce no Chocolate dump. `gen_hexen_demo.py` now resolves warp numbers through `warptrans`. Map 13 seed 8 is in sync for 1499 tics (`parity_hexen_synth_m7s8`). Maps 11, 12 and 13 are in sync for as many tics as the reference runs (947, 563, 956).
- Fixed by this work: a Hexen player killed by a fire hit that leaves the health above -50 after over 25 damage now takes the flame death without the death-tic roll, as vanilla P_KillMobj does; Hexen A_Chase no longer clears a monster's target threshold when its target is dead (vanilla only counts it down), so a centaur no longer switched to a new attacker too early; a dead Hexen player no longer checks for a thing under it (P_KillMobj clears MF2_PASSMOBJ), so the corpse falls off a ledge like vanilla, and keeps a stale MF2_ONMOBJ so it keeps its friction while falling; the Hexen player corpse is a quarter as tall at once, as vanilla P_KillMobj does (monsters looking for a fight with the dead player saw it from the wrong height); a Hexen missile steps up a floor of up to 24 units like a Heretic one (2x blocked it at any step, so a fire demon missile exploded early); a Hexen destructible tree is 24 high from the moment it dies (the player climbs onto it as vanilla does; 2x only shrank it to 24 later); Hexen platforms (Plat_PerpetualRaise, Plat_DownWaitUpStay) now stop 8 units above the lowest surrounding floor, as vanilla does (the player stood 8 low on such a platform); a Hexen corpse no longer counts as blocking at any height in PIT_CheckThing (P_KillMobj clears MF2_PASSMOBJ) and does not take the z skip; A_SerpentChase, A_SerpentWalk and A_FastChase re-looked for a target whenever the target was
  out of sight; vanilla does that only in a netgame, so a serpent that was chasing a monster dropped it and lost a move; a Hexen blood splatter spawned by a missile hit now records the victim as its owner (vanilla's
  target), so the splatter no longer hits the victim and explodes with an extra damage roll; a Hexen thing number shared by two types now spawns the first type like vanilla (thing 9 is a
  rock, not the Minotaur); a non-player Hexen shootable or no-gravity thing that would end a z step inside a solid thing skips that step
  (the fake-moved position is clamped to floor and ceiling first) instead of landing on it. The exact vanilla rule
  (MF2_PASSMOBJ per type) is not reproduced: 2x's MF2_NOPASSMOBJ data also drives the XY clipping, so setting it from
  vanilla's table made things worse; the sky-wall no-puff rule
  of PTR_ShootTraverse now applies to Hexen as well as Heretic.
- After a single-player death under -demoextend, vanilla reloads the level and keeps its RNG index, while 2.x starts a new game with index 0. That is outside demo scope (vanilla ends a demo there), so the synth test compares only the first run of tics (`RUN0_ONLY`).
- Cleric and mage (one player, the fighter's maps and seeds, 1500 tics, skill 3) are in sync and in ctest
  (`parity_hexen_synth_c1_*`, `c2_*`). Map 7 seed 8 was not run for these classes.
- Fixed by the class runs: a Hexen player takes full falling damage in water or lava and none while flying, computed
  in fixed point as vanilla; a centaur's shield no longer reflects the mage's ripping wand missile, and it deflects
  other missiles after the damage roll, at half the missile's own speed; a Hexen missile blocked by a wall explodes
  at once, so it no longer moves vertically that tic and splashes; the float bob table is the exact integer one of
  1x and vanilla (it was computed with `sin`); a Hexen player no longer looks for a thing to stand on a second time
  after the z move, which left friction on in mid-air.
- Cooperative play, 2 to 4 players (player 1 a fighter, then cleric, mage, fighter; the same 13 maps and seeds):
  all 39 runs are in sync and in ctest (`parity_hexen_synth_coop*`). Fixed by these runs: each demo player gets
  its recorded class; no auto-aim at, or Wraithverge hits on, fellow players; another class' weapon is refused; lava
  is judged by vanilla's recorded floor flat; clay pots break on landing; a spawned item's bobbing phase; a missile
  level with a head hits it; poison takes health only, with no thrust, armor or pain roll; a waggling floor moves by
  the bob table and carries a floating thing that rests on it; only vanilla's
  `MF2_PASSMOBJ` types and missiles pass over or under a thing (original demos only; normal play keeps 2.x's
  wider passing, on purpose); a player's big splash alerts monsters, and a splash is judged by the recorded
  floor flat.
- Hexen fourth weapons: the `parity_hexen_pieces_*` tests put the three pieces on player 1's start and compare with
  chocolate-hexen. All 39 single-player and all 39 two-player co-op runs match.
- Hexen quirks reproduced for demo playback only (normal play keeps 2x's behaviour): a new Wraithverge spirit seeks
  whatever anyone's attack last aimed at, and a spirit whose hit wakes a monster touches nothing more on that step.
  The second is reproduced for spirits only; vanilla's shared "mover" variables can be overwritten this way by any
  nested position check.
- Deathmatch is not measured.
- `compare_raven_dump.py` skips player positions on one tic only: the last tic of a run, and only when both dumps then start another run. That tic is the Hexen level exit. Vanilla ends the demo there; 2.x has already loaded the next map. RNG on that tic is still compared. A position mismatch on any earlier tic still fails. This is what the two-player pieces runs on maps 4 and 12, and `parity_hexen_synth_coop2_m5s6`, needed.
- Mage MAP13 seed 8 (registered as `parity_hexen_synth_c2_m7s8`, warp 7) diverges at tic 1062, RNG 146 vs 145. The test stays registered and skips with that reason.

## Known skipped tests

Each skip is narrow and names the reason. CTest skip code is 77; GoogleTest uses `GTEST_SKIP`.

| Test | Why it skips | Doc |
|------|----------------|-----|
| `netaddr_gtest` / `NetAddr.UnresolvableNameInvalid` | Some sandboxes resolve every hostname, including `.invalid`. The empty-address case still runs. | this section |
| `parity_doom2_demo3` second life | 1.48.18 spawns extra voodoo dolls on MAP26 reload. First life must still match. | Registered Doom and Doom II demos, above |
| `parity_botnodes_*`, `parity_botpath_*`, `parity_botcmd*` | With `DL_1X_DIR`: skip when that binary has no `DL_BOTNODES` / `DL_BOTPATH` / `DL_LOOKDUMP` hook. Rebuild with `ref1x.patch`. | `src/tests/parity/README.md` |
| `gl_vs_soft_parity` | Skip when OpenGL cannot start (`Could not set OpenGL vidmode`). | this section |
| `chex_smoke`, `phobia_regression`, `parity_gl_frame_*` | Skip when the extra WAD, IWAD, or OpenGL is missing. | `AGENTS.md` |
| Hexen synth map with no lump after warp resolve | Skip 77 if the IWAD has neither `MAP##` nor a `warptrans` for that number. | Hexen random-input comparison, above |
| `parity_hexen_synth_c2_m7s8` | Mage MAP13 seed 8 diverges at tic 1062. The case stays registered. | Hexen random-input comparison, above |
| `modern_menus_episodes`, `slopes` | Skip when the IWAD is not Freedoom: Doom already has episode pictures, and the slope walk is cut from Freedoom E1M1. | this section |
| `gl_smoke_railing` | Skip when the IWAD has no `MIDGRATE` texture (shareware `DOOM1.WAD`). | this section |
# Phobiata visual-parity test harness (2.x vs 1.x)

Used for issue #35 (Phobia wad backwards compatibility). Renders fixed camera
positions in both engines and saves screenshots plus per-frame diagnostics.

## Setup (what the scripts assume)
- WADs: `/mnt/user-data/uploads/doomlegacy-windows/{DOOM2.WAD,phobiata.wad}` (edit `W=` in the script otherwise).
- 2.x build in `/tmp/build` (`cd /tmp/build && ninja`; tests: `ctest -j8`).
- 1.x (`legacy_one`, source `/tmp/l1/legacy_one/trunk/src`) built in `/tmp/b1`, binary `/tmp/b1/bin/doomlegacy`.
- Xvfb + software GL (`LIBGL_ALWAYS_SOFTWARE=1`). Use a **distinct display number per run**.
- Use `-config /tmp/fresh.cfg` (extra arg 6) for a clean config; the shared
  `~/.doomlegacy/config.cfg` can hold an invalid `gr_filtermode`.

## Usage
```
WARP=1 tools/phobiata/runv.sh <1|2> <display> <tag> <viewtic> "<x,y,z,yaw;x,y,z,yaw;...>" [extra args]
```
- `1` = legacy_one, `2` = 2.x. Output in `/tmp/shots/<tag>/` (`v00.bmp|png`, `v00.bmp.txt` diagnostics, `views.txt`, `s.log`).
- A run takes ~100-115 s per set at 1024x768 (llvmpipe). Run sequentially (parallel runs distort timing); in
  background use `nohup` and poll. `runvs.sh` is the same at 160x120.
- Env: `WARP=<map>` (default 1), `SD_INGAME=1` (in-engine BMP screenshot + `.bmp.txt`),
  `DOOMLEGACY_NOBATCH=1` (disable GL batching), `DOOMLEGACY_BATCHDBG`, `DOOMLEGACY_LIGHTDBG=1` (print light positions).
- `sharp.py <bmp...>`: Laplacian sharpness of the weapon box (430,507,594,675).

## Reference views (MAP01 = Phobiata start map, viewtic 450)
Format `x,y,z,yaw` (yaw in degrees, 0 = east).
| Name | View | Purpose |
|---|---|---|
| heavy lava/bridge | `32,32,40,0` | worst-case draw load; lanterns on the bridge, statues, lava (BLOOD1), coronas |
| light | `32,32,40,90` | light-load baseline |
| gate corridor | `1150,40,40,90` | gate/railing masked bars, 3D floors |
| gate corridor 2 | `1250,40,40,55` | gate bars diff check |
| lantern close-up | `1180,128,40,0` (+ `1180,128,60,0`) | lantern/light height check (dark corridor) |

Baseline image sets (if still present): `/tmp/shots/b1` (1.x), `/tmp/shots/fn` (2.x NOBATCH, fresh config), `/tmp/shots/gb` (batched).
Linux reference numbers, heavy view: rb_drawn=3927 rb_occrej=417 rb_frustrej=35 flats=15456 wallquads=24516 ffloor_sectors=315 ffloors=868.

## Compare recipe
Put 1.x and 2.x PNG/BMP of the same view side by side (PIL crop+resize), plus an amplified diff (x3) to see differences.

## Windows test loop
User downloads CI artifact `doomlegacy-windows` (exe + `legacy.wad`, must be packaged), copies both to
`C:\doomlegacy-windows`, runs commands given in chat; results are read via the device bridge from
`/mnt/user-data/uploads/doomlegacy-windows/...`.

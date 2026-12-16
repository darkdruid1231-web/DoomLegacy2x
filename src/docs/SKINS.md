# Software skins

2x loads `S_SKIN` lumps at startup (`R_InitSkins` in `d_main.cpp`) and builds colormap tables used by the software sprite drawer.

## S_SKIN lump format

A minimal `S_SKIN` lump (text) looks like:

```
name = myskin
sprite = PLAY
face = STF
translation = 112:127=176:191
```

### Common keywords (1x compatible)

| Keyword       | Meaning                                      |
|---------------|----------------------------------------------|
| `name`        | Skin name (used by `skin` cvar / player)     |
| `sprite`      | Sprite prefix to replace (usually `PLAY`)    |
| `face`        | Status-bar face prefix (usually `STF`)       |
| `translation` | Palette remap range (`start:end=newstart:newend`) |

## Example: red player skin

Create a WAD containing:

- `S_SKIN` (text lump):
  ```
  name = redplayer
  sprite = PLAY
  face = STF
  translation = 112:127=176:191
  ```
- Replacement sprites `PLAYA1`, `PLAYA2`, … (or whatever frames you override)
- Optional face patches `STFST00`, `STFST01`, …

Load the WAD. At init, `R_LoadSkinLump` reads the `S_SKIN` and builds a 256-byte colormap. The software drawer prefers `R_GetSkinColormap(skin)` over the generic translation map when a skin is active.

## Console / config

```
skin redplayer
```

(or the per-player equivalent). The skin index is looked up by name and the corresponding colormap is applied when drawing the player sprite.

## Current 2x support

- `R_InitSkins()` scans for `S_SKIN` lumps after the file cache is ready.
- `R_LoadSkinLump()` builds a colormap (identity by default; simple keyword remaps are applied).
- The sprite drawer calls `R_GetSkinColormap` and uses the result when non-NULL.
- Full 1x keyword parsing (all translation ranges, sound replacements, etc.) is still being expanded; the load path and drawer hook are live.

## Adding a skin at runtime

Skins are normally loaded from WADs at startup. To register a colormap programmatically:

```cpp
byte *map = /* 256-byte translation */;
R_SetSkinColormap(skinIndex, map);
```

`skinIndex` is 1-based (0 = no skin).

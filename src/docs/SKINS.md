# Software skins

2x loads `S_SKIN` lumps from `R_InitSkins` in `r_sprite.cpp` (reached from `R_InitSprites` during `R_ServerInit`). That loader registers the sprite and face and, when the lump asks for one, a 256-byte colour translation built by `R_BuildSkinTranslation`.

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
| `dsplpain` … `dsouch` | Replacement lump for that player sound (`dsplpain = dsnewpain`) |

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

Load the WAD. At init, `R_AddSkins` reads every `S_SKIN` (and `S_SKIN1`, …) lump and builds the colormap. In software mode the player sprite is the skin's sprite, and `translation` (or `color red` / `blue` / `brown` / …) replaces the player-colour ramp for that skin.

## Console / config

```
skin redplayer
```

(or the per-player equivalent). The skin index is looked up by name and the corresponding colormap is applied when drawing the player sprite.

## Current 2x support

- `R_InitSkins()` creates the marine skin, then `R_AddSkins` scans each loaded file for `S_SKIN` lumps.
- `name`, `sprite` and `face` select the skin. `sprite` must be four characters (`PLAY` or a replacement prefix whose lumps are between `S_START` and `S_END`).
- `translation 112:127=32:47` remaps a palette range. `color red` (also brown, gray, blue, yellow, lightred) remaps the green player ramp the same way the built-in colour tables do.
- A skin translation is what the software sprite drawer uses. With no translation, the player's colour (`options.color`) still remaps the green ramp.
- Sound replacements are applied. A line `dsplpain = dsouch2` (also `slop`, `oof`, `pldeth`, `pdiehi`, `noway`, `punch`, `radio`, `jump`, `ouch`) registers `DSOUCH2` and `S_StartSound` plays that lump when the actor's skin replaces the matching `DSPLPAIN` (and the other nine). Unset slots keep the original sound.

Skin 0 is the built-in marine and does not replace the player sprite. `options.skin` selects a later skin by index.

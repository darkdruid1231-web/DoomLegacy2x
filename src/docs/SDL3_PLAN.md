# Moving from SDL2 to SDL3

Steps 1 to 4 are done (2026-12-28), and step 5 is written but not yet tried with
real devices; step 6 is not started. Facts about input are read from the SDL 3.4.2 source
(Ubuntu's `libsdl3_3.4.2+ds` tarball); what is not checked is marked so.

## Why

One reason: a keyboard and mouse of one's own for each split-screen player. SDL2
merges all keyboards into one and all mice into one. Controllers do not need SDL3.

## What SDL3 gives, per system

| System | Own mice | Own keyboards |
| --- | --- | --- |
| Windows | Yes, while the mouse is in relative mode (raw input) | Yes, with the hint `SDL_HINT_WINDOWS_RAW_KEYBOARD` set |
| Linux, X11 (XInput2) | Yes | **No.** Per-keyboard events are behind `USE_XINPUT2_KEYBOARD`, off by default, so every key press carries one shared keyboard id |
| Linux, Wayland | Per seat | Per seat. Most desktops have one seat, so in practice no |

So SDL3 alone does **not** deliver own keyboards on Linux. To get them there we
would read XInput2 raw key events ourselves (`XI_RawKeyPress` carries the source
device). That is a small, separate, X11-only file; on Wayland it would cover
games running through XWayland only as far as the compositor passes devices on,
which needs testing.

Not checked: how this behaves with real hardware on either system, and whether a
shared build of SDL3 on a given distribution was compiled with the option above.

## Work, in order

1. **Build**: find SDL3 and SDL3_mixer in CMake, both CI images (MSYS2 has
   packages; the Ubuntu runner may be too old for them, not checked) and the
   release packaging in `build.yml`, which copies the SDL libraries by name.
2. **Mechanical renames** in `interface/sdl/` (about 5,400 lines): headers,
   event names, `SDL_GameController*` becomes `SDL_Gamepad*`, key events lose
   `keysym`, functions return `bool` in place of 0 or -1. SDL ships scripts for
   much of this.
3. **Audio**, the largest real change. `i_sound.cpp` mixes sound effects in its
   own callback, which becomes an `SDL_AudioStream` callback. Music goes through
   SDL_mixer (`Mix_OpenAudio`, `Mix_SetPostMix` and about a dozen others);
   SDL_mixer 3 is a new design and needs a rewrite of that part (from general
   knowledge, not checked).
4. **Screen**: window creation, fullscreen and resizing changed; check high-DPI
   on both systems, where window size and pixel size differ. The renderers are
   not rewritten: software presents as before, OpenGL keeps its context.
5. **Own keyboards and mice**: give each device to a player by a press, as
   controllers do now (`PadSeats` can serve), then route its events to that
   player's controls. Mice need relative mode. Keyboard-only players need a
   second set of default keys no more; each device uses the same ones.
6. **Linux keyboards** as above, if wanted.

Steps 1 to 4 are one change that must leave the game behaving as before. The
tests with virtual controllers and the frame comparisons cover much of it; sound,
fullscreen and resizing need a person.

## Also worth doing then, and not more

- Nothing in the controller work (rumble, light, gyro) waits for SDL3.
- Do not replace the renderers with SDL_GPU in the same move.

## Risks

- A distribution without SDL3 packages could no longer build 2.x.
- Test machines cannot press two real keyboards; step 5 needs hand testing.

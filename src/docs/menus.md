# Menus

There are two sets of menus. **Options > Menus > Menu style** switches from the modern ones to
the classic ones at any time, also during a game; **Options > Menu style** in the classic menus
switches back. On the console it is `menustyle Modern` or `menustyle Classic`. Modern is the
default, on a Steam Deck and on a desktop.

## The modern menus

They are drawn for 1280x800, the screen of a Steam Deck, and scale to any window of at least
640x400. A smaller one, and a game built without FreeType, has the classic menus.

- The title picture of the game fills the screen, its demos follow, and any key or button opens
  the menu. Beside the menu they go on. **Behind the menu** in Options keeps the picture still.
- A saved game has a picture of where it was made, the map, the skill, the time and the health.
  They are in a file next to it, `savegame_0.pic` for `savegame_0.sav`, which can be missing.
- **Continue** in the title menu loads the newest one.
- Letters, colours, pointer and the bar at the bottom come from the game that is loaded.

| | Keyboard | Controller | Mouse or finger |
| --- | --- | --- | --- |
| Move | arrows | d-pad, left stick | point |
| Choose | Enter, Space | A | click, tap |
| Back | Esc, Backspace | B | right button, or *Back* in the bar |
| Change a setting | left, right | left, right | its two arrows |
| Next tab | Q, E, Page Up, Page Down | LB, RB | click it |
| Back to default | X | X | *Default* in the bar |
| Delete a saved game | Y, Delete | Y | *Delete* in the bar |
| Back to the game | P | Start | *Back to the game* in the bar |

The bar at the bottom shows what works on the page, with the names of the keys or of the
buttons of the controller, whichever was used last. **Button names** in Options fixes one.

Some pages exist only in the classic menus and open from the modern ones as they are: key
bindings, server, bot and network options, advanced rules, all video options, video modes,
local play, hosting and joining. Going back from them leads to the modern menus.

## In the code

`engine/menu/modern.cpp` has the pages, `video/v_canvas.cpp` draws (both renderers) and
`engine/save_info.cpp` writes the pictures of the saved games. `Menu` (`engine/menu/menu.cpp`)
decides which set is showing. `tests/parity/run_modern_menus.py` tests them.

The small letters are Saira SemiCondensed (`resources/SairaSemiCondensed-OFL.license`).

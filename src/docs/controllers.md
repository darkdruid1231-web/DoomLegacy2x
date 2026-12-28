# Controllers on a split screen

Up to eight people can play on one screen. Player 1 has the keyboard and mouse;
a controller can drive any of the eight, and others can bring keyboards and mice
of their own (below).

## Joining and leaving

| Press | What happens |
| --- | --- |
| **A** on a new controller | It drives player 1 |
| **Start** on a new controller | A player of its own joins (local games only) |
| **Back**, held 1.5 s | That player leaves |

A controller that is unplugged and plugged in again gets its player back.

## In the game

Left stick moves, right stick turns and looks. **RT** fires, **A** uses,
**B** or **LT** jumps, **X** flies down, **LB**/**RB** change weapon, **Y** shows
the map, **R3** looks straight ahead, the d-pad works the inventory, **Start**
opens the menu.

## Light and button names

A controller with a light shows its player's colour. PlayStation and Switch
controllers are told about with the names printed on their buttons (**Cross** for
**A**, **Options** or **+** for **Start**, and so on); this page uses the Xbox names.

## Your own name, colour and skin

Tap **Back**. A panel opens in your own view; the others play on.
D-pad up and down pick a line, left and right change it, **B** or another tap of
**Back** closes it.

- **Name**: left and right step through ready-made names. **A** spells your own:
  up and down change the letter, left and right move, **A** keeps it, **B** does not.
- **Colour**, **Skin** (when skins are loaded), **Species**, **Crosshair**, **Autoaim**.
  A new species takes effect the next time you start.
- **Rumble**: the controller shakes when you fire and harder when you are hit.
- **Turn speed**: how fast the right stick turns you, 25% to 200%.
- **Deadzone**: how far a stick moves before anything happens, 5% to 40%. Raise it
  if a worn stick drifts.
- **Gyro aim** (only on controllers that have a gyroscope): turning the
  controller itself turns the view, on top of the right stick.

The choices are saved for each player number in `config.cfg` and come back on the
next run. The same settings are in the menu under *Setup Player*, and on the
console as `player <0-7> <name|color|skin|species|rumble|turnspeed|deadzone|gyro|...> <value>`.

# A keyboard and mouse of your own

Controllers are not needed for a second or third player: plug in another keyboard,
and a mouse if you like. Nothing changes unless somebody asks for it: until then
every keyboard and mouse drives player 1, as always.

| Do | What happens |
| --- | --- |
| Press **Enter** on another keyboard, during a level | That keyboard gets a player of its own |
| Hold **Enter** and click a mouse | The mouse is that player's too |
| Hold **Delete** 1.5 s | That player leaves |

Player 1 should have pressed a key before the next keyboard presses Enter: the
first keyboard used is taken to be player 1's. A keyboard of one's own uses
player 1's key bindings and mouse settings. Menus, the console and chat stay
shared.

**Linux:** mice can be told apart, but SDL as usually built reports every
keyboard as one, so a second keyboard cannot join yet. Windows can.

Not yet tried with real keyboards and mice.

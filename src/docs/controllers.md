# Controllers on a split screen

Up to eight people can play on one screen. Player 1 has the keyboard and mouse;
a controller can drive any of the eight.

## Joining and leaving

| Press | What happens |
| --- | --- |
| **A** on a new controller | It drives player 1 |
| **Start** on a new controller | A player of its own joins (local games only) |
| **Back**, held 1.5 s | That player leaves |

A controller that is unplugged and plugged in again gets its player back.

The controls of a Steam Deck need no joining: they drive player 1 from the first touch, and
**Start** opens the menu. If another controller already has player 1 they join like any other.

## In the game

Left stick moves, right stick turns and looks. **RT** fires, **A** uses,
**B** or **LT** jumps, **X** flies down, **LB**/**RB** change weapon, **Y** shows
the map, **R3** looks straight ahead, the d-pad works the inventory, **Start**
opens the menu. There the left stick or the d-pad moves, **A** chooses and **B** goes back; where the
game asks for yes or no, **A** is yes and **B** no.

While the map is open, **RT** and **LT** zoom in and out, faster the harder they are pulled, the
right stick moves it, and **R3** goes back to the player. **X** marks the middle of the map with a
white cross, and clears the mark again: every player has one, on a map of their own. With several
players every arrow has its player's colour. The left stick
still walks, but the controller does not turn or fire until **Y** closes it.

No button opens the console, and any button closes it. On a Steam Deck the console key is off as well,
until **Options > Menus > Console key** switches it on.

The menu also works by touch: tap an item to choose it, tap or drag a slider, swipe a long
menu, and tap **BACK** at the top left to leave. A tap on the title screen opens it.

In the modern menus (see `menus.md`) the left stick moves too, **LB**/**RB** change the tab,
**X** puts a setting back to its default, **Y** deletes a saved game, and any button opens
the menu from the title and the demos.

On a Steam Deck, naming a save or typing an address brings up Steam's keyboard. It stays away
while a real keyboard is in use. **Steam + X** opens it by hand.

## Light and button names

A controller with a light shows its player's colour. PlayStation and Switch
controllers are told about with the names printed on their buttons (**Cross** for
**A**, **Options** or **+** for **Start**, and so on); this page uses the Xbox names.

## Changing what the buttons do

**Options > Controller > Change buttons** lists every button of player 1's controller, the d-pad,
the clicks of the sticks and the four buttons on the back that some controllers have. Left and right
choose what it does in the game, **X** puts one back, and **Reset all buttons** all of them. Several
buttons may do the same. **Start** and **Back** always do what they do, and so do the buttons in the
menus and on the open map.

*Button layout*, below it, shows what the buttons do now, and what they do on the map.

With Steam Input on, the back buttons of a Steam Deck do what Steam has them do.

The other players' buttons are changed on the console: `player 1 button_l4 map`. The buttons are `a b x y
l1 r1 l2 r2 l3 r3 up down left right l4 r4 l5 r5`, and what they can do is `none fire use jump
flydown map prevweapon nextweapon center itemprev itemnext itemuse`.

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
- **Gyro aim** (off at first, and only on controllers that have a gyroscope): turning the
  controller itself turns the view, on top of the right stick.
  It works however you hold it. On a Steam Deck this needs the game to see the Deck's own
  controls: in Game Mode switch Steam Input off for the game, or leave it on and set the
  gyro to act as a mouse in Steam's controller settings instead.
- **Gyro left/right** and **Gyro up/down**: how far the view turns with the controller, 25% to
  600%. At 100% it turns as far as the controller; it starts at 475% and 300%.

The choices are saved for each player number in `config.cfg` and come back on the
next run. The same settings are in the menu under *Setup Player*, and on the
console as `player <0-7> <name|color|skin|species|rumble|turnspeed|deadzone|gyro|gyroturn|gyrolook|...> <value>`.

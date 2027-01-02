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

After a tap the bar has larger buttons to tap and no names, saved games have a **Delete** of their own, and Options
has a page **Touch** in the place of **Mouse**. This is how the Android app starts. A button of a controller or the
arrows of a keyboard bring their names back, and the next tap takes them away again.

Some pages exist only in the classic menus and open from the modern ones as they are: key
bindings, server, bot and network options, advanced rules, hosting and joining. Going back from them leads to the modern menus.

## Video

**Options, Video** has the renderer, the quality in one step, brightness, field of view and the FPS
limit. Pages of their own have the rest: **Screen and resolution**, **Classic look** (status bar, bullet
holes, see-through things), **Textures and colors**, **Lights and shadows** and **Fog and sun**.
A setting that does nothing at the moment is gray, and the box beside it says why: the other
renderer has it, or something else has to be on first. *Quality: Medium (changed)* means that one
of the settings it stands for was changed since.

**What effects cost** draws the view you have in a game many times, with one effect of OpenGL after the
other, and shows how many milliseconds each adds to a picture on this device. *Choose for me* then
switches on those that fit the frame rate you aim for, with 30% to spare. The console command
`gr_measure` writes the same numbers into the console and the log.

**Display mode** is *Full Screen*, *Borderless* (a window as large as the screen, so the mouse can go
to a second screen and other programs come up at once) or *Windowed*. **Aspect ratio** has the
shapes that the screen can show in that mode, and **Resolution** the sizes that have the shape. In a
borderless window the picture may be smaller than the screen: it is enlarged, with black bars where
the shapes differ (`borderlesssize` in the console).

On Windows with OpenGL, a picture that fills the screen reaches one row over its top. Graphics drivers send
a window that fits the screen exactly past the desktop, and Discord or OBS, which share or record the
window, then show a picture that stands still.

What you choose in these three is used when you press Enter or A. The game then asks whether to
keep it, and goes back after 15 seconds without an answer.

## Choosing the game

**Change game** in the title menu shows the games on this computer with their own title
pictures. Doom Legacy looks for the usual names (`doom2.wad`, `heretic.wad` and so on, in small
or capital letters) in the folder it is started from or `DOOMWADDIR`, beside the program, in its
settings folder, and in the Doom, Heretic, Hexen and Chex Quest folders of every Steam library.
Freedoom is recognized under any of those names. Strife is shown but cannot be played.

The window stays: it shows the title picture of the game you choose until that one has loaded, a
second or two, and then its menu. The next start has the same game again (`game.cfg`
in the settings folder). `-iwad` still decides when it is given. Add-ons given with `-file` are
not taken along to another game. On Windows the program and its window are the same for all games,
so Discord and OBS go on sharing it. The first time, with more than one game, the question comes
before the title menu.

The classic menus cannot change the game. With them a plain list asks before each start.

Each game has six saved games of its own, in `saves/<game>/` in the settings folder. Games saved
by older versions stay where they are; the game they belong to takes over a copy the first time
it starts. Doom and Freedoom cannot be told apart by a saved game, so the first of them to start
gets it.

## Players

How you look only matters where others see it, so **Your marine** (name, color, skin, species)
is on the Multiplayer page, and in the menu during a game with others. The settings that also
count when you play alone, crosshair and messages, are in Options too.

**Multiplayer** asks one thing at a time, and only what matters after the answer before:

1. *Where?* Play on this screen, host on your network, host online, or join a game.
2. *What?* Co-op or deathmatch (not when joining).
3. *The rules* of that kind: friendly fire and skill for co-op; items, monsters, limits and teams
   for deathmatch. Skill is there when there are monsters, friendly fire when there are teams. When
   others come from elsewhere, a second tab has the name, the room and how many to wait for.
   *More rules* has exits, respawn times, bots and what players may do.
4. *Who is playing?* Everybody on this screen, also when the others are elsewhere, and also when
   you join somebody else's game.

**Join a game** lists the games on the network, or those on the public list, with kind, level and
players, and takes an address. Hosting online puts the game on that list (`sv_public`); the router
of the host has to send the UDP port (`-port`, 5029) to that computer. **Waiting for players**
shows who is there already; `S` or A starts at once.

**Who is playing?** is where everybody on this screen joins, up to eight:

| | Controller | Keyboard and mouse |
|---|---|---|
| Join | Start or A on a controller without a player | `+` adds a player without one |
| Ready | A | Enter |
| Color | left and right | `Y`, then Color |
| Side, in blue against red | left and right | `S` |
| Name, skin and the rest | Y, in your own part of the picture; everybody at once | `Y` |
| Leave | B | `X` removes the chosen player |
| Start | Start | `P` |

The picture is how the screen will be shared, and the controller buzzes when it joins. Player 1
has the keyboard and mouse, or the controller that opened the page. When somebody leaves, the
players behind move up. After the game, those with a controller are still there. A new game from
the title menu is again for one, with the rules as they were. Joining during a level works too.

There are 19 colors. The first 11 are those of Doom Legacy 1.x, with their numbers; the others
are made from the closest colors in the palette of the game (`include/skincolors.h`). In team
play by color each is a team.

**Blue against red** (Teams on the page with the rules, `teamplay Sides`) has two sides. In "Who is
playing?" left is blue and right is red, and the middle leaves it to the game, which puts you where
fewer are. Bots fill up the smaller side, and change over when people come or go. Marines, names and
lists have the color of the side; your own color is kept for other games. During a game, change
sides in your player page or with `side red`. `include/sides.h` has the rule for who goes where.

**Capture the flag** is the third kind of game beside co-op and deathmatch (`ctf 1`). It is played with
these sides on levels that have a flag for each; only those are in its list, and only those come after
one another. In Heretic and Hexen, without any, the card is gray and says what is missing. Walk over the other side's flag to take it, and over your own, at home, to
score. That does not count while your own flag is away. Who dies drops the flag; its own side
returns it by walking over it, or it goes home by itself after 20 seconds. The corner of the screen
says where both flags are, and the messages who took, dropped, returned or brought home which.
Signs show the way (`engine/menu/flag_screens.cpp`): to whoever carries a flag for your side, also
through walls, to a thief only while you see them, to a flag on the floor, and home for a carrier, whose view gets a frame. What happens to your own flag, or to
the one you carry, is told in large letters. The button for flying down (X, `G` or `.` on the keypad)
puts the flag down for a team mate; you cannot pick it up again yourself for two seconds.
Bots play it (`engine/bots/b_flag.cpp`): one in three stays at home, the others go for the flag, go along with
whoever carries it, and get their own back. `b_nav.cpp` finds their way, with doors, lifts, teleporters and the
switches that open something elsewhere. They too have to spot a thief: without that they go and wait at
the thief's base.
Three levels come with the game, for Doom and Doom II: Crossfire (small), Poison Canal and Two Keeps
(large). They are in `legacy.wad`, are only offered for capture the flag, and follow one another. Levels
of other files come before them. `tools/ctf_maps/make_ctf_maps.py` draws them; `AddOwnLevels` in
`g_mapinfo.cpp` puts them in the list.
`engine/ctf.cpp` has the rules, [editing.md](editing.md#new-thing-types) what a level needs.

**Domination** is the fourth kind (`domination 1`). Blue against red again, for posts A, B and C (two to
five). Stand in the ring of lamps around a post for two seconds to take it; more of a side are faster,
and while both sides are there nothing moves. Each post gives its side a point every 5 seconds, and frags
give none; the first to 100 wins. The top corner shows both scores and the posts: blue is a square, red a
diamond, nobody's a dashed circle. Signs show the way to every post, through walls for both sides, but
never who is there. It is played on any level: where none are marked, the game picks places far from each
other (`Map::ChoosePosts` in `engine/dom.cpp`). The end screen says who held which post when. Bots play
it too (`engine/bots/b_flag.cpp`): they spread out over the posts that are not theirs or are being taken,
and stay in the ring of the one they guard.

**Assault** is the fifth kind (`assault 1`). One side takes goals on the way to
the exit, one after the other, and the other side holds it off; then they change places. The top corner shows who attacks (a sword) and who defends (a shield), the
goals and the clock; a sign leads to the goal that is fought for, through walls for both sides; a bar shows how
far it is, with marks at the thirds that stay. Between the rounds a page says what the first side did and what the
second has to do (`engine/menu/assault_screens.cpp`). `engine/assault.cpp`
has the rules, [console.md](console.md) the settings, [editing.md](editing.md#new-thing-types) what a level can mark.
The page with the rules asks for the goals on the way, the seconds for each, how long the defenders get ready and have to regroup after a goal, the minutes per
goal, how long everybody waits to come back, and with which weapons. The end screen says who won with how many goals, or who was faster, and when each
side took which. Bots play both
sides (`engine/bots/b_assault.cpp`): up to three attackers go into the ring while the others stand guard around it, and the
defenders stand around the goal, watch the way that the attackers come, and go into the ring when somebody is at work there.
The Dam comes with the game, for Doom and Doom II. It is a big level with five goals, map number 911, and is only offered for assault; the
page with the rules starts with it. Its goals are marked, so the page does not ask for their number. `tools/assault_maps/make_assault_maps.py`
draws it and its pictures into `src/resources`; it takes a Doom WAD for the palette, needs Python with shapely and numpy, and zdbsp.
In a level with 3D floors bots know each floor by its height (`engine/bots/b_nav.cpp`), and swim up out of deep water.

Who plays as a monster has no green to recolor. Another part of each kind takes the color
(`video/r_skin.cpp`): the skin of an imp, the brain of a spider, the clothes of a zombie. With the
first color, green, a monster keeps its own. Artwork that has its colors elsewhere in the palette
gets the color where its most common hue is.

## During co-op and deathmatch

With the modern menus, a game with more than one player also shows:

- **Co-op:** name and health over your friends, and everybody's health in the top right corner.
- **Deathmatch:** your place, who leads, the limits, and who got whom.
- **Dead:** who got you, the scores, and the button that brings you back.
- **The scores key** (or button): the list of players, in co-op too.
- **Several on one screen:** the name and place of each at the top of their part; the limits where
  the parts meet. With three players the fourth part has the scores.
- **End of a level in co-op:** the game's map of the episode with the way you went and where you go
  next; kills, items and secrets of the whole team, in bars made of what each player did; and who
  did how much, with titles for whoever is alone at the top: kills, damage done, secrets, things
  picked up, shots, deaths, damage taken. Doom II, Hexen and episodes without a map show the way as a road of levels. In Hexen it comes when
  you leave a hub and sums up kills, pickups and deaths in all its levels (it marks no
  items or secrets to count); the portals inside go straight on, as in the
  original. The way since the game was last started is known; after loading, the map assumes the levels before.
- **End of a level in deathmatch:** the first three on a podium, the table, and the next level.

Equal scores share a place. The classic menus keep the classic screens. In a deathmatch without
teams all can hurt each other; `teamdamage` is about teams and co-op only.

## Talking to the others

In a game with players elsewhere (`engine/hud/chat.cpp`), what they write is at the bottom left,
with their names in their colors, and fades. `T`, or up on the d-pad, opens the window: there is
what was said before (Page Up), and a line to write. Tab, or Y, changes between everyone and the
team, where there are teams; Enter, or A, sends; Esc, or B, closes. On a Steam Deck its keyboard
opens. The stick goes on moving you meanwhile. *Options, Menus, Chat* turns all of it off.

What happens to the others is at the top right: who got whom, how somebody died, who came and
left. What you pick up and find is at the top left, for you alone (*Messages*). The classic menus
have everything at the top, as before.

## Pictures of the episodes

An episode shows the map that the game draws between its levels. One without a map in a game
where others have one (the fourth of Doom, the fourth and fifth of Heretic) gets a map drawn from
its levels, seen from above, with a road from one to the next. Where no episode has a map
(Freedoom and most add-ons), they show a view of where they start.
A second copy of the program makes that in the background, without a window, in under a second
(`engine/scenery.cpp`, `-scenery`), and the picture is kept in `pictures/` in the settings folder.

## In the code

`engine/menu/modern.cpp` has the pages, `engine/menu/match_screens.cpp` the co-op and deathmatch
screens, `video/v_canvas.cpp` draws (both renderers) and
`engine/save_info.cpp` writes the pictures of the saved games and `engine/game_list.cpp` finds
the games. `Menu` (`engine/menu/menu.cpp`)
decides which set is showing. `tests/parity/run_modern_menus.py` tests them, and
`run_choose_game.py` the choice of game.

The small letters are Saira SemiCondensed (`resources/SairaSemiCondensed-OFL.license`).

/// \file
/// \brief Game controllers: hot-plugging, press to join, and each one driving its own player.

#ifndef i_pad_h
#define i_pad_h 1

#include <string>
#include <vector>

#include "padcontrol.h"
#include "padextras.h"

union SDL_Event;

/// What a seat's controller asks of this tic.
struct PadInput
{
    PadMove move;
    bool fire, use, jump, flydown;
    bool center;     ///< look straight ahead
    int weapon_step; ///< -1 previous weapon, +1 next
};

/// Takes controller events (and the raw joystick events that controllers also send).
/// Returns true if the event is dealt with.
bool I_PadEvent(const union SDL_Event &e);

class PlayerInfo;

/// Draws the set-up panel of this view's player, if they have it open, or what the buttons do
/// while they look at the map.
void I_PadDrawPanel(PlayerInfo *p, int vp);

/// How much of the bottom of the whole-screen map tells what the controller does there, in pixels.
int I_PadMapHelpHeight();

/// Call once a frame with the number of game tics gone by.
void I_PadTicker(int tics);

/// The player of a seat does something with their items: gc_invprev, gc_invnext or gc_invuse.
void I_PadInventory(int seat, int control);

/// A key goes down and up, as a controller's buttons do in the menus.
/// Not \p from_pad: the menus do not name buttons of a controller after it.
void I_PadPressKey(int key, bool from_pad = true);

/// Fills in what the controller of a seat wants.  False if the seat has none.
bool I_PadBuild(int seat, int forward_speed, int side_speed, PadInput &out);

/// \name "Who is playing?", before a game on this screen
//@{
/// Those who still have a controller from the last game stay.  \p by_pad: a controller led here,
/// and if it has no player yet it is player 1's.  Returns how many players there are.
int I_PadLobby(bool by_pad);
/// A player leaves: their controller is free, and the players behind them move up.
void I_PadLeave(int seat);
/// What a player's controller is called, "" without one.
std::string I_PadOf(int seat);
/// The lines of the set-up panel a player has open.  False: it is closed.
bool I_PadPanel(int seat, std::vector<std::string> &lines, int &cursor);
//@}

/// For tests, "pad:N:..." of -keys: virtual controller N is plugged in ("on"), pulled ("off"),
/// pressed ("a", "start"...), held down ("+back"), let go ("-back") or pushed ("ly:-32767").
bool I_PadScript(const std::string &command);

/// "A: yes, B: no" with the names on the controller that works the menu, "" if none does.
std::string I_PadYesNo();

/// What is printed on a button of the controller that works the menu (or of any there is).
std::string I_PadButtonName(padextras::Button b);

/// ... and on one that can be given something else to do, \p input of padbind::Input.
std::string I_PadInputName(int input);

/// Whether player 1's controller can feel being turned.  True as long as there is none to ask.
bool I_PadFeelsTurning();

/// The game ends: leave the controllers as they were.
void I_PadShutdown();

#endif

/// \file
/// \brief Game controllers: hot-plugging, press to join, and each one driving its own player.

#ifndef i_pad_h
#define i_pad_h 1

#include <string>

#include "padcontrol.h"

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

/// Fills in what the controller of a seat wants.  False if the seat has none.
bool I_PadBuild(int seat, int forward_speed, int side_speed, PadInput &out);

/// For tests, "pad:N:..." of -keys: virtual controller N is plugged in ("on"), pulled ("off"),
/// pressed ("a", "start"...), held down ("+back"), let go ("-back") or pushed ("ly:-32767").
bool I_PadScript(const std::string &command);

/// "A: yes, B: no" with the names on the controller that works the menu, "" if none does.
std::string I_PadYesNo();

/// The game ends: leave the controllers as they were.
void I_PadShutdown();

#endif

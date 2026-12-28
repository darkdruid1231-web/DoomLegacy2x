/// \file
/// \brief Split screen players with a keyboard and mouse of their own (see kbmcontrol.h).

#ifndef i_kbm_h
#define i_kbm_h 1

#include <string>

/// A key of keyboard 'id' went down or up ('key' is the game's key code).  Returns true if it
/// belongs to a player with a keyboard of their own, and is no key of the shared game.
bool I_KbmKey(unsigned id, int key, bool down, bool repeat);

/// Mouse 'id' moved.  True if it is a player's own.
bool I_KbmMotion(unsigned id, float dx, float dy);

/// A button (1 left, 2 middle, 3 right...) of mouse 'id'.  True if it is, or now becomes, a
/// player's own.
bool I_KbmButton(unsigned id, int button, bool down);

void I_KbmKeyboardRemoved(unsigned id);
void I_KbmMouseRemoved(unsigned id);

/// Call once a frame with the number of game tics gone by.
void I_KbmTicker(int tics);

/// The keys held down on the own keyboard of a seat, or NULL if it has none.
bool *I_KbmKeys(int seat);

/// What the seat's own mouse has moved since the last call: right and up positive.
void I_KbmMouse(int seat, int &dx, int &dy);

/// For tests, "kbd:N:..." and "mouse:N:..." of -keys: pretend keyboard or mouse N.
/// "kbd:2:enter" presses, "kbd:2:+up" holds, "kbd:2:-up" lets go; "mouse:2:click",
/// "mouse:2:move:DX:DY".
bool I_KbmScript(const std::string &command);

#endif

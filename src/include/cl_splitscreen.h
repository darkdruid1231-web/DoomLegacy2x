/// \file
/// \brief Local players joining and leaving a game that is running.

#ifndef cl_splitscreen_h
#define cl_splitscreen_h 1

/// Adds the local player of a seat (0-7) to the running game and gives them a view.
/// False if that can't be done now: in a netgame, a demo, or with the game full.
bool CL_AddLocalPlayer(int seat);

/// Takes a seat's player out again.  Player 1 can't leave.
bool CL_RemoveLocalPlayer(int seat);

/// Turns the view of a seat's player into their map and back.
void G_ToggleMapOfPlayer(int seat);

#endif

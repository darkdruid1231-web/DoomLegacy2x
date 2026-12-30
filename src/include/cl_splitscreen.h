/// \file
/// \brief Local players joining and leaving a game that is running.

#ifndef cl_splitscreen_h
#define cl_splitscreen_h 1

#include <string>

/// Adds the local player of a seat (0-7) to the running game and gives them a view.
/// False if that can't be done now: in a netgame, a demo, or with the game full.
bool CL_AddLocalPlayer(int seat);

/// Takes a seat's player out again.  Player 1 can't leave.
bool CL_RemoveLocalPlayer(int seat);

/// Turns the view of a seat's player into their map and back.
void G_ToggleMapOfPlayer(int seat);

/// Whether a seat's player is looking at their map.
bool G_MapOfPlayer(int seat);

/// Their controller works that map, once a tic: zoom in (1) or out (-1) or slower, and move it
/// by a part of its width.
void G_LookAtMap(int seat, float zoom, float x, float y);

/// The map goes back to the player and stays with them.
void G_FollowOnMap(int seat);

/// Marks the middle of their map, or clears the mark they have: everybody has one of their own.
void G_MarkMap(int seat);
bool G_MapMarked(int seat);

/// For tests: the maps that are open and what they show, "" if none is.
std::string G_DescribeMaps();

#endif

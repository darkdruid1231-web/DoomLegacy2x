/// \file
/// \brief Which crosshair a view gets.

#ifndef crosshair_h
#define crosshair_h 1

class PlayerInfo;

/// Crosshair to draw over this player's view: 0 none, 1 cross, 2 angle, 3 point.
/// 1.48.18 hu_stuff.c: "not when viewing demos nor with chasecam".
int R_CrosshairStyle(const PlayerInfo *player);

#endif

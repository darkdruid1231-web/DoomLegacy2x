// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2027 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Playing on a touchscreen: the game's side of touchpad.h.

#ifndef i_touch_h
#define i_touch_h 1

struct PadInput;
union SDL_Event;

/// A finger in the game itself.  False: it is not for the game, the menus may have it.
bool I_TouchEvent(const union SDL_Event &e);

/// Something else than a finger is used to play.
void I_TouchPutAway();

/// Adds what player 1's fingers want to \p out.  False if they want nothing.
bool I_TouchBuild(int forward_speed, int side_speed, PadInput &out);

/// There is a screen to touch.
bool I_HasTouch();

/// Draws the controls over the game.
void I_TouchDraw();

#endif

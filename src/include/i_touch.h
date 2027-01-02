// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2027 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Playing on a touchscreen: the game's side of touchpad.h.

#ifndef i_touch_h
#define i_touch_h 1

#include "touchpad.h"

struct PadInput;

/// The fingers of player 1, and how they like it.
touch::Pad &I_Touch();

/// A finger in the game itself, at a part of the window.  False: it is not for the game, the menus may have it.
bool I_TouchFinger(touch::Doing doing, unsigned long long id, float x, float y);

/// Something else than a finger is used to play.
void I_TouchPutAway();

/// Adds what player 1's fingers want to \p out.  False if they want nothing.
bool I_TouchBuild(int forward_speed, int side_speed, PadInput &out);

/// There is a screen to touch.
bool I_HasTouch();

/// Draws the controls over the game.
void I_TouchDraw();

#endif

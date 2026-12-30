// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// Copyright (C) 2026 by DooM Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief What each video effect costs on this device.

#ifndef ogl_speed_h
#define ogl_speed_h 1

#include <string>
#include <vector>

struct consvar_t;

/// Draws the view of player 1 again and again with one effect at a time, and waits for the
/// graphics chip after each picture.  The settings are the player's own again after every step.
namespace speed
{

struct Row
{
    const char *name;
    consvar_t *cv;
    int on;       ///< the value it was measured with
    bool light;   ///< on top of deferred lighting
    float ms;     ///< more than without it, or below 0: not measured yet
};

void Start();
void Stop();
bool Busy();
/// Has something to show.
bool Done();
float Progress(); ///< 0..1

/// Measures one more thing, if Busy().  Once a frame, before the views are drawn.
void Step();

float Plain();   ///< a picture without any effect, in milliseconds
float Current(); ///< with the settings of now, by the sum of what they cost
/// Switches on what this device can show at \p fps, and the rest off.
void Choose(int fps);
const std::vector<Row> &Rows();

/// Into the console.
void Print();

} // namespace speed

#endif

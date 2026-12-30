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
/// \file
/// \brief Smoke, fireballs and explosions that fade where they touch something, without a hard edge.

#ifndef hw_soft_h
#define hw_soft_h 1

namespace soft
{

/// Begins them: everything that they can touch has been drawn.  Returns false if the chip cannot.
/// \param port x, y, width and height of the view in the framebuffer
bool Begin(const int port[4]);

/// Makes OpenGL draw sprites that way.  The picture is on unit 0; its third texture coordinate says how
/// thick the sprite is, half of it.
void Use();
void Done();

/// The OpenGL context is about to go.
void ForgetGL();

} // namespace soft

#endif

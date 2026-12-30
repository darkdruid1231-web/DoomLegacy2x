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
/// \brief Sharper textures up close: redrawn by the graphics chip when they are loaded.

#ifndef hw_detail_h
#define hw_detail_h 1

#include <SDL3/SDL_opengl.h>

namespace detail
{

enum
{
    SCALE = 4 ///< a redrawn texture is this much larger in both directions
};

/// The chip can do it, and a texture of this size is worth it.
bool Possible(int width, int height);

/// Draws \p tex again, SCALE times as large, and returns the new texture with its mipmaps, or 0.
/// Outlines become smooth and sharp, and rough places get a fine grain.  Every SCALE x SCALE pixels
/// have the color of the old one on average, so nothing changes from far away.
/// \param tiles the texture repeats, so its left edge goes on at the right one
GLuint Redraw(GLuint tex, int width, int height, bool tiles);

/// The OpenGL context is about to go.
void ForgetGL();

} // namespace detail

#endif

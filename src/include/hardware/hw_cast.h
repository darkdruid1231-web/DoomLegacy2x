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
/// \brief Shadows with the outline of who throws them, on whatever is behind.

#ifndef hw_cast_h
#define hw_cast_h 1

namespace cast
{

/// The view that is being drawn.  Its matrices are in use.
struct view_t
{
    float eye[3];
    int port[4]; ///< x, y, width, height in the framebuffer
};

/// A picture that stands upright in the way of a light.
struct card_t
{
    unsigned tex = 0;
    bool flip = false;
    bool round = false; ///< it looks the same from all sides, like a barrel: so its shadow is round too
    float foot[3];                  ///< where its thing stands
    float left, top, width, height; ///< of the picture, as seen from the light, from there
    float light[3];
    float strength; ///< how much light it takes away, 0 to 1
    float soft;     ///< how fast the edge gets blurred on the way
    float length;   ///< the shadow has faded away at this distance
    float end;      ///< a wall ends it at this distance from the light
};

/// The corners of the space that a shadow can be in: the picture, then where it is at the end.
/// Returns false if the light is where the picture is.
bool Space(const card_t &c, float corner[8][3]);

/// Copies the depth of what has been drawn to a texture and binds that to unit 1: it cannot be read while
/// it is in use.  \p port is x, y, width and height of the view in the framebuffer.
unsigned CopyDepth(const int port[4]);

/// Begins the shadows of a view: only the level may have been drawn.  Returns false if the chip cannot.
/// \param albedo there is a light pass, which must know about the shadows
bool Begin(const view_t &view, bool albedo);
void Draw(const card_t &c);
void End();

/// The OpenGL context is about to go.
void ForgetGL();

} // namespace cast

#endif

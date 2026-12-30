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
/// \brief In-between frames of monsters: each picture bends towards the next one.

#ifndef hw_bend_h
#define hw_bend_h 1

#include <vector>

namespace bend
{

/// How far each part of a picture moves until it is where the next picture has it, at the nodes of a mesh
/// that covers the picture from its upper left corner.
struct field_t
{
    int across = 0, down = 0; ///< nodes
    float cells_x = 0, cells_y = 0; ///< how many of their distances the picture is wide and high
    std::vector<float> move;  ///< to the right and up, in texels
    float scale = 1;          ///< map units for each texel

    /// At a place on the picture, 0 to 1 from the left and from the top.  In map units.
    void At(float s, float t, float &right, float &up) const;
};

struct picture_t
{
    int width = 0, height = 0;
    std::vector<unsigned char> rgba; ///< from the top down
};

/// Compares two pictures.  The upper left corner of \p a is at \p dx, \p dy (down) in \p b.
field_t Compare(const picture_t &a, const picture_t &b, float dx, float dy);

/// The same for two OpenGL textures; \p width is that of the first one on the map, \p dx and \p dy are in
/// map units too.  It is worked out beside the game: until it is ready this returns NULL.
const field_t *Between(unsigned a, unsigned b, float width, float dx, float dy);

/// How far a picture is bent, up to half of the way, and to which side.
/// \param since tics since the picture came
/// \param left tics until the next one, or less than 0 if there is none
/// \return more than 0: towards the next picture; less: it still comes from the last one
float Amount(float since, float left);

/// \p tex is about to be deleted.
void Forget(unsigned tex);

/// The OpenGL context is about to go.
void ForgetGL();

} // namespace bend

#endif

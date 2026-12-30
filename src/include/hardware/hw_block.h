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
/// \brief Items as models of small blocks, made from their pictures.

#ifndef hw_block_h
#define hw_block_h 1

#include <vector>

#include "hardware/hw_solid.h"

namespace block
{

struct vert_t
{
    float at[3]; ///< in texels: right (from the middle), to the front, up (from the bottom)
    unsigned char color[4];
    signed char normal[4];
};

enum kind_t
{
    SLAB,
    THIN, ///< a key card
    ROUND, ///< turned around its middle, like a flask
    BARREL ///< round too, and the picture shows its top from above
};

/// Makes a model of a picture, four corners for each side of a block that can be seen.
/// \param rgba 4 bytes for each of its texels, from the top down
std::vector<vert_t> MakeModel(const unsigned char *rgba, int width, int height, kind_t kind);

/// What kind a thing is, by the name of its sprite.
kind_t KindOf(const char *sprite);

/// Draws the model of an OpenGL texture, made when it is first needed.  The matrix places it on the map,
/// where the picture is \p width wide.  Returns false if there is none.
bool Draw(unsigned tex, kind_t kind, float width, float bright, const solid::light_t &light);

/// \p tex is about to be deleted.
void Forget(unsigned tex);

/// The OpenGL context is about to go.
void ForgetGL();

} // namespace block

#endif

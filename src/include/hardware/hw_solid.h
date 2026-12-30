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
/// \brief Monsters, items and weapons that look solid: a shape is made up for each flat picture.

#ifndef hw_solid_h
#define hw_solid_h 1

#include <vector>

namespace solid
{

/// What the shader needs to know about a picture.
struct shape_t
{
    int width = 0, height = 0;
    float depth = 0;                 ///< how far its thickest part stands out, in texels
    std::vector<unsigned char> rgba; ///< x and y of the normal (right, up), and the height / depth
};

/// Makes up the shape of a picture from its outline and its shading.
/// \param rgba 4 bytes for each of its texels, from the top down
/// \param held a weapon: it goes on below the picture
shape_t MakeShape(const unsigned char *rgba, int width, int height, bool held);

/// The picture in an OpenGL texture, the first level of it that is not over \p largest texels wide or high.
std::vector<unsigned char> ReadTexture(unsigned tex, int &width, int &height, int largest = 200);

/// The same for an OpenGL texture.  Returns a new texture, or 0.
unsigned MakeTexture(unsigned tex, bool held, float &depth);

enum
{
    MAX_LIGHTS = 12
};

/// How a batch of sprites is lit.  All places are as the eye sees them.
struct light_t
{
    int count = 0;
    float at[MAX_LIGHTS][4];    ///< and how far it reaches
    float color[MAX_LIGHTS][4];
    float up[3] = {0, 1, 0};    ///< which way is up on the sprites
};

/// Makes OpenGL draw sprites that way.  The picture is on unit 0; its third texture coordinate says how
/// far (the sine) it has to be turned to the right, or 9 for one that shines by itself.
/// Returns false if the chip cannot.
bool Use(unsigned shape, float depth, const light_t &light, bool held);

/// The OpenGL context is about to go.
void ForgetGL();

} // namespace solid

#endif

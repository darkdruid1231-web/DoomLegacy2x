// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: r_sky.cpp 498 2007-10-06 21:30:23Z smite-meister $
//
// Copyright (C) 1993-1996 by id Software, Inc.
// Copyright (C) 1998-2006 by DooM Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
//-----------------------------------------------------------------------------

/// \file
/*!
  \brief Sky rendering.

  The DOOM sky is a texture map like any wall, wrapping around. A 1024 columns equal 360 degrees.
  The default sky map is 256 columns and repeats 4 times on a 320 screen?

  The "sky flat" is not used in rendering, just to let the engine know
  that a particular sector ceiling is in fact the sky.
*/

#include "r_sky.h"
#include "command.h"
#include "cvars.h"
#include "doomdef.h"
#include "r_data.h"

int skytexturemid;
float skyyscale = 1;

//  Setup sky draw for old or new skies (new skies = freelook 256x240)
//
//  Call at loadlevel after skytexture is set, and when skygen changes
//
void R_SetupSkyDraw(Material *skytex)
{
    // Generate extended sky if skygen requests it
    const bool generated = R_Generate_Sky(skytex) != NULL;

    // note: the TEXTURES lump doesn't have the taller size of Legacy
    //       skies, but the patches it use will give the right size

    // The material itself is left alone: it outlives the level, so a scale changed here
    // would add up from map to map.
    skyyscale = skytex->tex[0].yscale;

    if (generated || skytex->tex[0].t->height > 128)
    {
        // horizon line on 256x240 generated skies and freelook textures of Legacy or heretic
        skytexturemid = 200;
        // normal aspect ratio corrected scale
    }
    else
    {
        // the horizon line in a 256x128 sky texture
        skytexturemid = 100;
        // 1.x r_sky.c R_Set_Sky_Scale: only "stretch" doubles the texture vertically
        if (cv_skygen.value == 250)
            skyyscale /= 2;
    }
}

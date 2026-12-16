// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: g_team.cpp 307 2006-02-11 16:38:54Z jussip $
//
// Copyright (C) 2003-2004 by DooM Legacy Team.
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
//
//
//
//-----------------------------------------------------------------------------

/// \file
/// \brief Team system

#include "g_team.h"

/// constructor
TeamInfo::TeamInfo()
{
    name = "Romero's Roughnecks";
    color = 0;
    score = 0;
}

const char *TeamInfo::ColorName(int color)
{
    static const char *const names[NUM_COLORS] = {"Green",      "Gray",       "Brown", "Red",
                                                  "light gray", "light brown", "light red",
                                                  "light blue", "Blue",       "Yellow", "Beige"};
    return (color >= 0 && color < NUM_COLORS) ? names[color] : "Unknown team";
}

// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: m_random.h 531 2008-11-02 09:03:56Z smite-meister $
//
// Copyright (C) 1993-1996 by id Software, Inc.
// Copyright (C) 1998-2008 by DooM Legacy Team.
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
/// \brief Pseudorandom numbers.

#ifndef m_random_h
#define m_random_h 1

#include "doomtype.h"
#include "m_fixed.h"

// The fractional numbers below (Random, RandomS, RandomGauss) belong to the play simulation: their
// stream starts over with every game and is saved with it, so that all machines of a netgame draw
// the same.  P_Random is a separate stream.

/// The stream's state, for savegames.
void P_GetFloatState(uint32_t &lo, uint32_t &hi);
void P_SetFloatState(uint32_t lo, uint32_t hi);

/// The same for bots, which only the server runs: [0,1) and (-1,1).  Not saved or shared.
float B_Uniform();
float B_UniformS();

/// Uniformly distributed pseudo-random numbers in the range [0,1).
float RandomUniform();
inline float Random()
{
    return RandomUniform();
}
/// Uniformly distributed pseudo-random numbers in the range [min,max).
inline float Random(float min, float max)
{
    return RandomUniform() * (max - min) + min;
}

/// Pseudo-random numbers following a pyramid distribution in the range (-1,1).
float RandomS();

/// N(0,1) normally distributed pseudo-random numbers.
float RandomGauss();

/// Returns a number from 0 to 255, from a lookup table.
byte M_Random();

/// As M_Random, but used only by the play simulation.
byte P_Random();
byte P_GetRandomIndex();
void P_SetRandomIndex(byte i);
int P_SignedRandom();

/// Raven (Heretic/Hexen) code scales one P_Random() byte straight into 16.16 fixed point, as in
/// "(P_Random() - 128) << 12". These give the same value in map units (raw / 65536), and always
/// make exactly one roll, so the RNG stays in step with the original.
inline float P_RandomUnits(int bias, int shift)
{
    return float((int(P_Random()) - bias) * (1 << shift)) / 65536.0f;
}

/// "P_SubRandom() << shift": two rolls, first minus second (the order the original evaluates them).
inline float P_SubRandomUnits(int shift)
{
    const int a = P_Random();
    const int b = P_Random();
    return float((a - b) * (1 << shift)) / 65536.0f;
}

/// Cosmetic stream (1x m_random.c:68): blood splat placement. Not part of the play simulation.
byte N_Random();

/// Switch the table to Hexen's (its demos and its RNG sequence need it).
void M_UseHexenRandomTable();

// Fix randoms for demos.
void M_ClearRandom();

byte P_GetRandIndex();

void P_SetRandIndex(byte rindex);

/// Bot generation's own stream (1x B_Random), so that it does not touch the play simulation.
byte B_Random();
byte B_GetRandIndex();
void B_SetRandIndex(byte rindex);

/// Extended random with a long period, 0..65535 (1x E_Random).  Not synchronised.
int E_Random();

#endif

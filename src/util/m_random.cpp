// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: m_random.cpp 531 2008-11-02 09:03:56Z smite-meister $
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
/// \brief Random number LUT.
///
/// Original Doom required this to keep network games synchronized.

#include "m_random.h"
#include "doomdef.h"
#include "doomtype.h"
#include "parity_trace.h"
#include <stdlib.h>

//
// M_Random
// Returns a 0-255 number
//
byte rndtable[256] = {
    0,   8,   109, 220, 222, 241, 149, 107, 75,  248, 254, 140, 16,  66,  74,  21,  211, 47,  80,
    242, 154, 27,  205, 128, 161, 89,  77,  36,  95,  110, 85,  48,  212, 140, 211, 249, 22,  79,
    200, 50,  28,  188, 52,  140, 202, 120, 68,  145, 62,  70,  184, 190, 91,  197, 152, 224, 149,
    104, 25,  178, 252, 182, 202, 182, 141, 197, 4,   81,  181, 242, 145, 42,  39,  227, 156, 198,
    225, 193, 219, 93,  122, 175, 249, 0,   175, 143, 70,  239, 46,  246, 163, 53,  163, 109, 168,
    135, 2,   235, 25,  92,  20,  145, 138, 77,  69,  166, 78,  176, 173, 212, 166, 113, 94,  161,
    41,  50,  239, 49,  111, 164, 70,  60,  2,   37,  171, 75,  136, 156, 11,  56,  42,  146, 138,
    229, 73,  146, 77,  61,  98,  196, 135, 106, 63,  197, 195, 86,  96,  203, 113, 101, 170, 247,
    181, 113, 80,  250, 108, 7,   255, 237, 129, 226, 79,  107, 112, 166, 103, 241, 24,  223, 239,
    120, 198, 58,  60,  82,  128, 3,   184, 66,  143, 224, 145, 224, 81,  206, 163, 45,  63,  90,
    168, 114, 59,  33,  159, 95,  28,  139, 123, 98,  125, 196, 15,  70,  194, 253, 54,  14,  109,
    226, 71,  17,  161, 93,  186, 87,  244, 138, 20,  52,  123, 251, 26,  36,  17,  46,  52,  231,
    232, 76,  31,  221, 84,  37,  216, 165, 212, 106, 197, 242, 98,  43,  39,  175, 254, 145, 190,
    84,  118, 222, 187, 136, 120, 163, 236, 249};

/// Hexen's own table (hexen/m_random.c); Doom, Heretic and Strife share the one above.
static const byte hexen_rndtable[256] = {
    201,   1, 243,  19,  18,  42, 183, 203, 101, 123, 154, 137,  34, 118,  10, 216,
    135, 246,   0, 107, 133, 229,  35, 113, 177, 211, 110,  17, 139,  84, 251, 235,
    182, 166, 161, 230, 143,  91,  24,  81,  22,  94,   7,  51, 232, 104, 122, 248,
    175, 138, 127, 171, 222, 213,  44,  16,   9,  33,  88, 102, 170, 150, 136, 114,
     62,   3, 142, 237,   6, 252, 249,  56,  74,  30,  13,  21, 180, 199,  32, 132,
    187, 234,  78, 210,  46, 131, 197,   8, 206, 244,  73,   4, 236, 178, 195,  70,
    121,  97, 167, 217, 103,  40, 247, 186, 105,  39,  95, 163,  99, 149, 253,  29,
    119,  83, 254,  26, 202,  65, 130, 155,  60,  64, 184, 106, 221,  93, 164, 196,
    112, 108, 179, 141,  54, 109,  11, 126,  75, 165, 191, 227,  87, 225, 156,  15,
     98, 162, 116,  79, 169, 140, 190, 205, 168, 194,  41, 250,  27,  20,  14, 241,
     50, 214,  72, 192, 220, 233,  67, 148,  96, 185, 176, 181, 215, 207, 172,  85,
     89,  90, 209, 128, 124,   2,  55, 173,  66, 152,  47, 129,  59,  43, 159, 240,
    239,  12, 189, 212, 144,  28, 200,  77, 219, 198, 134, 228,  45,  92, 125, 151,
      5,  53, 255,  52,  68, 245, 160, 158,  61,  86,  58,  82, 117,  37, 242, 145,
     69, 188, 115,  76,  63, 100,  49, 111, 153,  80,  38,  57, 174, 224,  71, 231,
     23,  25,  48, 218, 120, 147, 208,  36, 226, 223, 193, 238, 157, 204, 146,  31};

void M_UseHexenRandomTable()
{
    for (int i = 0; i < 256; i++)
        rndtable[i] = hexen_rndtable[i];
}

static byte rndindex = 0;
static byte prndindex = 0;
static byte nrndindex = 0; // cosmetic 'new legacy' stream (1x m_random.c:68)
static byte brndindex = 0; // bots and other automation (1x m_random.c:60)

// the fractional numbers of the simulation and of the bots
static const uint64_t FLOAT_SEED = 0x1234ABCD330EULL;
static uint64_t play_state = FLOAT_SEED;
static uint64_t bot_state = FLOAT_SEED;

// the play stream's position, for code that has to undo a roll it cannot avoid (a temporary probe mobj)
byte P_GetRandomIndex() { return prndindex; }
void P_SetRandomIndex(byte i) { prndindex = i; }

#ifndef DEBUGRANDOM

// P_Random is used throughout all the p_xxx game code.
byte P_Random()
{
    const unsigned idx = ++prndindex;
    const byte v = rndtable[idx];
    // One predicted branch when tracing is off. The return address is read only
    // on the cold side, and only inside the requested tic window.
    if (PARITY_UNLIKELY(parity_trace_hot))
        ParityTrace_Random(idx, v, PARITY_RETURN_ADDR());
    return v;
}

// lot of code used P_Random()-P_Random() since C don't define
// evaluation order it is compiler depenent so this allow network play
// between different compilers
int P_SignedRandom()
{
    int r = P_Random();
    return r - P_Random();
}

#else

byte P_Random2(char *a, int b)
{
    CONS_Printf("P_Random at : %sp %d\n", a, b);
    const unsigned idx = ++prndindex;
    const byte v = rndtable[idx];
    if (PARITY_UNLIKELY(parity_trace_hot))
        ParityTrace_Random(idx, v, PARITY_RETURN_ADDR());
    return v;
}

int P_SignedRandom2(char *a, int b)
{
    int r;
    CONS_Printf("P_SignedRandom at : %sp %d\n", a, b);
    r = rndtable[++prndindex];
    return r - rndtable[++prndindex];
}

#endif

byte N_Random()
{
    return rndtable[++nrndindex];
}

byte M_Random()
{
    return rndtable[++rndindex];
}

void M_ClearRandom()
{
    rndindex = prndindex = 0;
    brndindex = 0;
    nrndindex = 0;
    play_state = bot_state = FLOAT_SEED;
}

// for savegame and join in game
byte P_GetRandIndex()
{
    return prndindex;
}

// load game
void P_SetRandIndex(byte rindex)
{
    prndindex = rindex;
}

// The 48-bit generator of drand48 (SVID), with its state above where it can be saved.
static float Draw(uint64_t &state)
{
    state = (state * 0x5DEECE66DULL + 0xB) & 0xFFFFFFFFFFFFULL;
    return float(state >> 24) / float(1 << 24); // 24 bits, so that it stays below 1
}

void P_GetFloatState(uint32_t &lo, uint32_t &hi)
{
    lo = uint32_t(play_state);
    hi = uint32_t(play_state >> 32);
}

void P_SetFloatState(uint32_t lo, uint32_t hi)
{
    play_state = (uint64_t(hi) << 32) | lo;
}

float B_Uniform()
{
    return Draw(bot_state);
}

float B_UniformS()
{
    float a = Draw(bot_state); // two statements: the order of evaluation must be fixed
    return a - Draw(bot_state);
}

float RandomUniform()
{
    return Draw(play_state);
}

float RandomS()
{
    float a = Draw(play_state);
    return a - Draw(play_state);
}

float RandomGauss()
{
    return RandomS(); // FIXME real gaussian
}

// ---- 1x m_random.c: separate random streams for bot generation ----

// Bots and other automation: does not disturb the play simulation.
byte B_Random()
{
    brndindex += 11; // 1x m_random.c: B_Random steps by 11
    return rndtable[brndindex];
}

byte B_GetRandIndex()
{
    return brndindex;
}

void B_SetRandIndex(byte rindex)
{
    brndindex = rindex;
}

// [WDJ] Extended random, has long repeat period (1x m_random.c:240).  Returns an unsigned 16 bit
// number.  A linear congruential generator, multiplier chosen as in 1x for a period of about
// 2135_949311, stirred with an odd constant.
static uint32_t rng1 = 33331;
static uint32_t rng_stir = 1;

int E_Random()
{
    rng1 = ((rng1 & 0xFFFF) * 65184) + 1 + (rng1 >> 16);
    rng_stir += 21611;
    return (rng1 ^ rng_stir) & 0xFFFF;
}

// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// Copyright (C) 2024 by DooM Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief Data-driven light emitter definitions loaded from LIGHTDEFS lumps.

#ifndef hw_lightdefs_h
#define hw_lightdefs_h 1

#include "info.h"    // mobjtype_t

struct FrameLight;
class DActor;

/// Light emitter definition (read from LIGHTDEFS lump or the hardcoded table).
struct LightEmitterDef
{
    mobjtype_t type;    ///< Actor type that emits this light.
    float radius;       ///< Attenuation radius in world units.
    float r, g, b;      ///< Light color (0-1).
    float flicker;      ///< Flicker amplitude fraction (0 = steady).
};

/// Parse a LIGHTDEFS text lump and merge entries into the runtime table.
/// Safe to call multiple times (later entries overwrite earlier ones for the
/// same actor type).  lump is a WAD lump number; pass -1 to skip.
void ParseLightDefs(int lump);

/// Fill `out` for the actor `da` if it has a registered light definition.
/// Returns true if a definition was found and out was filled.
bool GetActorLight(const DActor *da, FrameLight &out);

/// FraggleScript setcorona() support.  Light numbers are the *_L constants
/// (PLASMA_L..KFR1_L).  Fields: 0 = corona colour/radius, 1 = dynamic light
/// colour/radius.  Colour is r | g<<8 | b<<16 | a<<24.
enum { SPRLIGHT_CORONA = 0, SPRLIGHT_DYNAMIC = 1 };
void HWR_SetSpriteLight(int num, int which, unsigned color, bool setcolor, float radius, bool setradius);

/// setcorona() type field (legacy_one SPLGT_/SPLT_ values):
/// bit 0 = corona, bit 1 = dynamic light, high nibble = flicker style.
enum { SPLGT_CORONA = 0x01, SPLGT_DYNAMIC = 0x02, SPLT_FIELD = 0xF0,
       SPLT_ROCKET = 0x10, SPLT_LAMP = 0x20, SPLT_FIRE = 0x30, SPLT_LIGHT = 0xC0,
       SPLT_FIREFLY = 0xD0, SPLT_RANDOM = 0xE0, SPLT_PULSE = 0xF0 };
/// Set the whole type field of a sprite light (setcorona type).
void HWR_SetSpriteLightType(int num, int flags);

/// If a script override applies to the sprite, fill `out` (position excluded).
bool GetSpriteLightOverride(int sprite, FrameLight &out);

/// Software coronas. Always considers the 1.x built-in sprite lights, then any
/// setcorona() override. Hardware GetSpriteLightOverride stays script-gated.
struct SpriteCoronaInfo
{
    unsigned char r, g, b, a;
    float radius;
    int ltype;
    float zoff;
};
bool LookupSpriteCorona(int sprite, SpriteCoronaInfo &out);

/// Called once at startup to populate the table from the hardcoded defaults.
void InitLightDefs();

#endif // hw_lightdefs_h

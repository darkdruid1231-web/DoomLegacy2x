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
/// \brief Sprite light table (1x sprite_light[]), editable by FraggleScript setcorona.
///
/// Port of legacy_one r_defs.h spr_light_t / sprite_light_ind_e and p_lights.c
/// sprite_light[] (defaults).  Only the Doom sprites are mapped to light ids;
/// Heretic/Hexen keep the 2x emitter table.

#ifndef hw_spritelight_h
#define hw_spritelight_h 1

#include <stdint.h>
#include "info.h"

/// Light ids (1x sprite_light_ind_e order; FS scripts index by number).
enum sprite_light_ind_e
{
  LT_NOLIGHT,
  LT_PLASMA, LT_PLASMAEXP, LT_ROCKET, LT_ROCKETEXP, LT_BFG, LT_BFGEXP,
  LT_BLUETALL, LT_GREENTALL, LT_REDTALL,
  LT_BLUESMALL, LT_GREENSMALL, LT_REDSMALL,
  LT_TECHLAMP, LT_TECHLAMP2, LT_COLUMN, LT_CANDLE, LT_CANDLEABRE,
  LT_REDBALL, LT_GREENBALL, LT_ROCKET2,
  LT_FX03, LT_FX17, LT_FX00, LT_FX08, LT_FX04, LT_FX02,
  LT_WTRH, LT_SRTC, LT_CHDL, LT_KFR1,
  NUM_LIGHTS
};

enum sprite_light_flags_e
{
  SPLGT_none    = 0,
  SPLGT_corona  = 0x01,
  SPLGT_dynamic = 0x02,
  SPLT_rocket   = 0x10,  ///< random corona alpha (flicker)
  SPLT_lamp     = 0x20,
  SPLT_fire     = 0x30,
  SPLT_light    = 0xC0,
  SPLT_firefly  = 0xD0,
  SPLT_random   = 0xE0,
  SPLT_pulse    = 0xF0,
  SPLGT_light   = 0x03,
  SPLGT_rocket  = 0x13
};

enum sprite_light_impl_flags_e
{
  SLI_type_set   = 0x02,
  SLI_corona_set = 0x04,
  SLI_changed    = 0x08   ///< edited by a script: the renderer must use this entry
};

/// Colour as 4 bytes (alpha is intensity).
struct spr_rgba_t
{
  uint8_t red, green, blue, alpha;
  uint32_t Pack() const { return ((uint32_t)alpha << 24) | (red << 16) | (green << 8) | blue; }
  void Unpack(uint32_t v) { alpha = v >> 24; red = v >> 16; green = v >> 8; blue = v; }
};

struct spr_light_t
{
  int   splgt_flags;
  float light_xoffset, light_yoffset;
  spr_rgba_t corona_color;
  float corona_radius;
  spr_rgba_t dynamic_color;
  float dynamic_radius;
  float dynamic_sqrradius;
  int   impl_flags;
};

extern spr_light_t sprite_light[NUM_LIGHTS];

/// Restore the 1x defaults (called at level start / script clear).
void SpriteLight_Reset();

/// Light id of a sprite (LT_NOLIGHT if none).
int SpriteLight_ForSprite(int sprite);

/// Parse a hex colour string like 1x String_to_RGBA (AARRGGBB, stops at non-hex).
uint32_t SpriteLight_ParseColor(const char *s);

/// The setcorona(id, what, value) operations.  `fval` is the fixed value as double.
/// \return false for an unknown `what`.
bool SpriteLight_SetField(int id, int what, int ival, double fval, bool isstring, const char *sval);

/// The setcorona(id, type, xoff, yoff, color, radius, dyncolor, dynradius) form.
void SpriteLight_SetAll(int id, int type, double xoff, double yoff, uint32_t ccol, double cradius,
                        uint32_t dcol, double dradius);

#endif

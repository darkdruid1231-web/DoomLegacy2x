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
/// \brief Sprite light table; port of legacy_one p_lights.c sprite_light[] and
/// t_func.c SF_SetCorona field semantics.

#include "hardware/hw_spritelight.h"

static const spr_light_t default_sprite_light[NUM_LIGHTS] = {
    { SPLGT_none, 0, 0, {0,0,0,0}, 24.0f, {0,0,0,0}, 0.0f, 0.0f, 0 },
    { SPLGT_dynamic, 0, 0, {80,119,255,96}, 24.0f, {96,119,247,32}, 80.0f, 6400.0f, 0 },
    { SPLGT_dynamic, 0, 0, {80,119,255,96}, 24.0f, {96,119,247,64}, 120.0f, 14400.0f, 0 },
    { SPLGT_rocket, 0, 0, {240,96,96,96}, 20.0f, {247,247,32,64}, 120.0f, 14400.0f, 0 },
    { SPLGT_dynamic, 0, 0, {240,96,96,96}, 20.0f, {247,247,32,96}, 200.0f, 40000.0f, 0 },
    { SPLGT_dynamic, 0, 0, {119,247,119,96}, 120.0f, {96,240,96,128}, 200.0f, 40000.0f, 0 },
    { SPLGT_dynamic, 0, 0, {119,247,119,96}, 120.0f, {96,240,96,96}, 400.0f, 160000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_fire, 0, 27, {112,112,255,128}, 75.0f, {80,80,255,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_fire, 0, 27, {96,255,96,80}, 75.0f, {112,255,112,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_fire, 0, 27, {255,112,80,112}, 75.0f, {255,112,80,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_fire, 0, 14, {112,112,255,128}, 60.0f, {80,80,255,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_fire, 0, 14, {112,255,112,96}, 60.0f, {112,255,112,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_fire, 0, 14, {255,112,80,112}, 60.0f, {255,112,80,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_lamp, 0, 33, {176,176,255,128}, 75.0f, {176,176,255,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_lamp, 0, 26, {176,176,255,128}, 60.0f, {176,176,255,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_lamp, 3, 19, {240,240,176,128}, 60.0f, {240,240,176,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_fire, 0, 6, {240,240,176,96}, 20.0f, {240,240,176,48}, 30.0f, 900.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_fire, 0, 30, {240,240,176,96}, 60.0f, {240,240,176,48}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic, 0, 0, {240,96,96,96}, 0.0f, {255,112,32,48}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic, 0, 0, {119,247,119,96}, 120.0f, {96,240,96,48}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic, 0, 0, {240,96,96,96}, 20.0f, {247,247,32,64}, 120.0f, 14400.0f, 0 },
    { SPLGT_dynamic, 0, 0, {80,255,119,96}, 24.0f, {96,247,119,32}, 80.0f, 6400.0f, 0 },
    { SPLGT_dynamic, 0, 0, {80,119,255,96}, 24.0f, {96,119,247,64}, 80.0f, 6400.0f, 0 },
    { SPLGT_dynamic, 0, 0, {255,32,32,96}, 24.0f, {247,32,32,48}, 80.0f, 6400.0f, 0 },
    { SPLGT_rocket, 0, 0, {240,96,96,96}, 20.0f, {247,192,32,64}, 120.0f, 14400.0f, 0 },
    { SPLGT_rocket, 0, 0, {240,96,96,96}, 20.0f, {247,192,32,32}, 120.0f, 14400.0f, 0 },
    { SPLGT_rocket, 0, 0, {240,96,96,96}, 20.0f, {247,247,32,23}, 120.0f, 14400.0f, 0 },
    { SPLGT_dynamic, 0, 68, {240,96,96,96}, 60.0f, {247,160,32,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic, 0, 27, {240,96,96,96}, 60.0f, {247,160,32,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic, 0, -8, {240,96,96,96}, 60.0f, {247,112,32,80}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_fire, 0, 27, {240,96,96,96}, 60.0f, {247,160,32,64}, 100.0f, 10000.0f, 0 },
};

spr_light_t sprite_light[NUM_LIGHTS] = {
    { SPLGT_none, 0, 0, {0,0,0,0}, 24.0f, {0,0,0,0}, 0.0f, 0.0f, 0 },
    { SPLGT_dynamic, 0, 0, {80,119,255,96}, 24.0f, {96,119,247,32}, 80.0f, 6400.0f, 0 },
    { SPLGT_dynamic, 0, 0, {80,119,255,96}, 24.0f, {96,119,247,64}, 120.0f, 14400.0f, 0 },
    { SPLGT_rocket, 0, 0, {240,96,96,96}, 20.0f, {247,247,32,64}, 120.0f, 14400.0f, 0 },
    { SPLGT_dynamic, 0, 0, {240,96,96,96}, 20.0f, {247,247,32,96}, 200.0f, 40000.0f, 0 },
    { SPLGT_dynamic, 0, 0, {119,247,119,96}, 120.0f, {96,240,96,128}, 200.0f, 40000.0f, 0 },
    { SPLGT_dynamic, 0, 0, {119,247,119,96}, 120.0f, {96,240,96,96}, 400.0f, 160000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_fire, 0, 27, {112,112,255,128}, 75.0f, {80,80,255,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_fire, 0, 27, {96,255,96,80}, 75.0f, {112,255,112,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_fire, 0, 27, {255,112,80,112}, 75.0f, {255,112,80,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_fire, 0, 14, {112,112,255,128}, 60.0f, {80,80,255,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_fire, 0, 14, {112,255,112,96}, 60.0f, {112,255,112,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_fire, 0, 14, {255,112,80,112}, 60.0f, {255,112,80,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_lamp, 0, 33, {176,176,255,128}, 75.0f, {176,176,255,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_lamp, 0, 26, {176,176,255,128}, 60.0f, {176,176,255,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_lamp, 3, 19, {240,240,176,128}, 60.0f, {240,240,176,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_fire, 0, 6, {240,240,176,96}, 20.0f, {240,240,176,48}, 30.0f, 900.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_fire, 0, 30, {240,240,176,96}, 60.0f, {240,240,176,48}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic, 0, 0, {240,96,96,96}, 0.0f, {255,112,32,48}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic, 0, 0, {119,247,119,96}, 120.0f, {96,240,96,48}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic, 0, 0, {240,96,96,96}, 20.0f, {247,247,32,64}, 120.0f, 14400.0f, 0 },
    { SPLGT_dynamic, 0, 0, {80,255,119,96}, 24.0f, {96,247,119,32}, 80.0f, 6400.0f, 0 },
    { SPLGT_dynamic, 0, 0, {80,119,255,96}, 24.0f, {96,119,247,64}, 80.0f, 6400.0f, 0 },
    { SPLGT_dynamic, 0, 0, {255,32,32,96}, 24.0f, {247,32,32,48}, 80.0f, 6400.0f, 0 },
    { SPLGT_rocket, 0, 0, {240,96,96,96}, 20.0f, {247,192,32,64}, 120.0f, 14400.0f, 0 },
    { SPLGT_rocket, 0, 0, {240,96,96,96}, 20.0f, {247,192,32,32}, 120.0f, 14400.0f, 0 },
    { SPLGT_rocket, 0, 0, {240,96,96,96}, 20.0f, {247,247,32,23}, 120.0f, 14400.0f, 0 },
    { SPLGT_dynamic, 0, 68, {240,96,96,96}, 60.0f, {247,160,32,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic, 0, 27, {240,96,96,96}, 60.0f, {247,160,32,64}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic, 0, -8, {240,96,96,96}, 60.0f, {247,112,32,80}, 100.0f, 10000.0f, 0 },
    { SPLGT_dynamic|SPLGT_corona|SPLT_fire, 0, 27, {240,96,96,96}, 60.0f, {247,160,32,64}, 100.0f, 10000.0f, 0 },
};

void SpriteLight_Reset()
{
  for (int i = 0; i < NUM_LIGHTS; i++)
    sprite_light[i] = default_sprite_light[i];
}

int SpriteLight_ForSprite(int sprite)
{
  switch (sprite)
  {
    case SPR_BAL1: return LT_REDBALL;
    case SPR_BAL2: return LT_REDBALL;
    case SPR_PLSS: return LT_PLASMA;
    case SPR_PLSE: return LT_PLASMAEXP;
    case SPR_MISL: return LT_ROCKET;
    case SPR_BFS1: return LT_BFG;
    case SPR_BFE1: return LT_BFGEXP;
    case SPR_TFOG: return LT_GREENBALL;
    case SPR_IFOG: return LT_PLASMA;
    case SPR_FATB: return LT_REDBALL;
    case SPR_MANF: return LT_ROCKET2;
    case SPR_BAL7: return LT_GREENBALL;
    case SPR_SKUL: return LT_REDBALL;
    case SPR_APLS: return LT_GREENBALL;
    case SPR_APBX: return LT_GREENBALL;
    case SPR_BEXP: return LT_ROCKETEXP;
    case SPR_COLU: return LT_COLUMN;
    case SPR_CAND: return LT_CANDLE;
    case SPR_CBRA: return LT_CANDLEABRE;
    case SPR_TBLU: return LT_BLUETALL;
    case SPR_TGRN: return LT_GREENTALL;
    case SPR_TRED: return LT_REDTALL;
    case SPR_SMBT: return LT_BLUESMALL;
    case SPR_SMGT: return LT_GREENSMALL;
    case SPR_SMRT: return LT_REDSMALL;
    case SPR_TLMP: return LT_TECHLAMP;
    case SPR_TLP2: return LT_TECHLAMP2;
    // Heretic (1x sprite_light_ind)
    case SPR_CHDL: return LT_CHDL;
    case SPR_SRTC: return LT_SRTC;
    case SPR_KFR1: return LT_KFR1;
    case SPR_WTRH: return LT_WTRH;
    case SPR_FX17: return LT_FX17;
    case SPR_FX02: return LT_FX02;
    case SPR_FX00: return LT_FX00;
    case SPR_FX04: return LT_FX04;
    case SPR_FX08: return LT_FX08;
    case SPR_FX03: return LT_FX03;
  default: return LT_NOLIGHT;
  }
}

uint32_t SpriteLight_ParseColor(const char *s)
{
  uint32_t v = 0;
  for (; *s; s++)
  {
    int d;
    if (*s >= '0' && *s <= '9') d = *s - '0';
    else if (*s >= 'A' && *s <= 'F') d = *s - 'A' + 10;
    else if (*s >= 'a' && *s <= 'f') d = *s - 'a' + 10;
    else break;
    v = (v << 4) + d;
  }
  return v;
}

bool SpriteLight_SetField(int id, int what, int ival, double fval, bool isstring, const char *sval)
{
  if (id < 0 || id >= NUM_LIGHTS)
    return true;  // 1x ignores out-of-range ids
  spr_light_t *sl = &sprite_light[id];
  switch (what)
  {
  case 0:
    sl->splgt_flags = ival;
    sl->impl_flags |= SLI_type_set;
    break;
  case 1: sl->light_xoffset = fval; break;
  case 2: sl->light_yoffset = fval; break;
  case 3:
    sl->corona_color.Unpack(isstring ? SpriteLight_ParseColor(sval) : (uint32_t)ival);
    if (sl->corona_color.alpha == 0)
      sl->corona_color.alpha = 0xff;  // Phobiata fix
    if (sl->splgt_flags == 0)
      sl->splgt_flags = SPLGT_dynamic | SPLGT_corona | SPLT_light;  // Chex newmaps fix
    break;
  case 4: sl->corona_radius = fval; break;
  case 5:
    sl->dynamic_color.Unpack(isstring ? SpriteLight_ParseColor(sval) : (uint32_t)ival);
    break;
  case 6:
    sl->dynamic_radius = fval;
    sl->dynamic_sqrradius = fval * fval;
    break;
  default:
    return false;
  }
  sl->impl_flags |= SLI_changed | SLI_corona_set;
  return true;
}

void SpriteLight_SetAll(int id, int type, double xoff, double yoff, uint32_t ccol, double cradius,
                        uint32_t dcol, double dradius)
{
  if (id < 0 || id >= NUM_LIGHTS)
    return;
  spr_light_t *sl = &sprite_light[id];
  sl->splgt_flags = type;
  sl->impl_flags |= SLI_type_set;
  sl->light_xoffset = xoff;
  sl->light_yoffset = yoff;
  sl->corona_color.Unpack(ccol);
  sl->corona_radius = cradius;
  if (sl->corona_color.alpha == 0)
    sl->corona_color.alpha = 0xff;
  sl->dynamic_color.Unpack(dcol);
  sl->dynamic_radius = dradius;
  sl->dynamic_sqrradius = dradius * dradius;
  sl->impl_flags |= SLI_changed | SLI_corona_set;
}

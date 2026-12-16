// Emacs style mode select   -*- C++ -*-
// r_fogwater.cpp - Per-sector water and fog effect table
#include "doomdef.h"
#include "command.h"
#include "cvars.h"
#include "console.h"
#include "r_draw.h"
#include <cstdlib>
#include <cstring>

enum { FW_CLEAR = 0, FW_FOG_DUST = 1, FW_FOG = 2 };

struct fogwater_t
{
    int effect;   // FW_*
    int alpha;    // 0-255
    int flags;
};

static fogwater_t *fweff = NULL;
static int fweff_num = 0;
static int fweff_alloc = 0;

static int water_mode = FW_CLEAR;
static int fog_mode = FW_FOG_DUST;

void R_Clear_FW_effect()
{
    if (fweff)
        free(fweff);
    fweff = NULL;
    fweff_num = fweff_alloc = 0;
}

int R_Create_FW_effect(int effect, int alpha)
{
    if (fweff_num >= fweff_alloc)
    {
        fweff_alloc = fweff_alloc ? fweff_alloc * 2 : 16;
        fogwater_t *grown = (fogwater_t *)malloc(fweff_alloc * sizeof(fogwater_t));
        if (!grown)
            return -1;
        if (fweff)
        {
            memcpy(grown, fweff, fweff_num * sizeof(fogwater_t));
            free(fweff);
        }
        fweff = grown;
    }
    fogwater_t *e = &fweff[fweff_num];
    e->effect = effect;
    e->alpha = alpha;
    e->flags = 0;
    return fweff_num++;
}

void R_UpdateFogWater()
{
    water_mode = cv_watereffect.value;
    fog_mode = cv_fogeffect.value;
    // Update default entries if table exists
    if (fweff_num > 1)
        fweff[1].effect = water_mode;
    if (fweff_num > 2)
        fweff[2].effect = fog_mode;
}

int R_GetWaterEffect() { return water_mode; }
int R_GetFogEffect() { return fog_mode; }

int R_FogWaterAlpha(bool is_water)
{
    int mode = is_water ? water_mode : fog_mode;
    switch (mode)
    {
    case FW_CLEAR:    return 0;
    case FW_FOG_DUST: return 96;
    case FW_FOG:      return 160;
    default:          return 0;
    }
}

// Per-sector query (index 0 unused, matching 1x)
int R_GetFWAlpha(int index)
{
    if (!fweff || index <= 0 || index >= fweff_num)
        return R_FogWaterAlpha(false);
    return fweff[index].alpha;
}

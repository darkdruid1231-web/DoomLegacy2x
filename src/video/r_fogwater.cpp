// Emacs style mode select   -*- C++ -*-
// Per-sector water and fog effect table, matching 1.x r_data.c.
#include "r_fogwater.h"
#include "command.h"
#include "cvars.h"
#include "doomdef.h"
#include "safe/cstr.h"
#include <cstdlib>
#include <cstring>

struct fogwater_t
{
    int effect;
    int alpha;
    int fsh_alpha;
    int flags;
};

static fogwater_t *fweff = NULL;
static int fweff_num = 0;
static int fweff_alloc = 0;

static int Grow()
{
    if (fweff_num >= fweff_alloc)
    {
        int n = fweff_alloc ? fweff_alloc + 16 : 16;
        fogwater_t *grown = (fogwater_t *)malloc(n * sizeof(fogwater_t));
        if (!grown)
            return -1;
        if (fweff)
        {
            safe::copy(grown, size_t(n) * sizeof(fogwater_t), fweff, size_t(fweff_num) * sizeof(fogwater_t),
                       size_t(fweff_num) * sizeof(fogwater_t));
            free(fweff);
        }
        safe::fill(grown + fweff_num, size_t(n - fweff_num) * sizeof(fogwater_t), 0,
                   size_t(n - fweff_num) * sizeof(fogwater_t));
        fweff = grown;
        fweff_alloc = n;
    }
    return fweff_num++;
}

static const int kCode[] = {
    FW_clear, FW_cast, FW_colormap, FW_inside, FW_foglite, FW_fogdust, FW_fogsheet, FW_fogfluid};

static void ApplyCvars()
{
    if (!fweff || fweff_num < 5)
        return;
    fweff[FWF_water].effect = cv_watereffect.value;
    fweff[FWF_fog].effect = cv_fogeffect.value;
    fweff[FWF_opaque_water].effect = fweff[FWF_water].effect;
    for (int i = 5; i < fweff_num; i++)
    {
        int f = fweff[i].flags;
        int def = f & FWF_index;
        if (def <= 0 || def >= fweff_num)
            continue;
        if (f & FWF_default_effect)
            fweff[i].effect = fweff[def].effect;
        if (f & FWF_default_alpha)
        {
            fweff[i].alpha = fweff[def].alpha;
            fweff[i].fsh_alpha = fweff[def].fsh_alpha;
        }
    }
}

void R_Clear_FW_effect()
{
    if (!fweff)
    {
        for (int i = 0; i < 5; i++)
            Grow();
        fweff[0].effect = FW_clear;
        fweff[0].alpha = 0;
        fweff[0].flags = 0;

        fweff[FWF_water].effect = FW_clear;
        fweff[FWF_water].alpha = 128;
        fweff[FWF_water].fsh_alpha = 128;
        fweff[FWF_water].flags = FWF_water | FWF_default_alpha | FWF_default_effect;

        fweff[FWF_fog].effect = FW_fogdust;
        fweff[FWF_fog].alpha = 110;
        fweff[FWF_fog].fsh_alpha = 99;
        fweff[FWF_fog].flags = FWF_fog | FWF_default_alpha | FWF_default_effect;

        fweff[FWF_opaque_water].effect = FW_clear;
        fweff[FWF_opaque_water].alpha = 190;
        fweff[FWF_opaque_water].fsh_alpha = 190;
        fweff[FWF_opaque_water].flags = FWF_opaque_water | FWF_default_alpha | FWF_default_effect;

        fweff[FWF_solid_floor].effect = FW_clear;
        fweff[FWF_solid_floor].alpha = 128;
        fweff[FWF_solid_floor].fsh_alpha = 128;
        fweff[FWF_solid_floor].flags = FWF_solid_floor;
        ApplyCvars();
    }
    fweff_num = 5;
}

static int Digits(const char *s)
{
    if (!s || s[0] < '0' || s[0] > '9' || s[1] < '0' || s[1] > '9' || s[2] < '0' || s[2] > '9')
        return -1;
    return (s[0] - '0') * 100 + (s[1] - '0') * 10 + (s[2] - '0');
}

int R_Create_FW_effect(int special_linedef, const char *tstr)
{
    if (!fweff)
        R_Clear_FW_effect();
    int def = (special_linedef == 304) ? FWF_opaque_water
            : (special_linedef == 302) ? FWF_fog
            : (special_linedef == 301) ? FWF_water
            : (special_linedef == 300) ? FWF_solid_floor
                                       : 0;
    if (!tstr || tstr[0] != '#')
        return def;

    int idx = Grow();
    if (idx < 0)
        return def;
    fogwater_t *e = &fweff[idx];
    *e = fweff[def];
    int alpha = Digits(tstr + 1);
    if (alpha >= 0)
    {
        if (alpha > 255)
            alpha = 255;
        e->alpha = alpha;
        e->flags &= ~FWF_default_alpha;
    }
    char ch = tstr[4];
    if (ch >= 'A' && ch < 'A' + (int)(sizeof(kCode) / sizeof(kCode[0])))
    {
        e->effect = kCode[ch - 'A'];
        e->flags &= ~FWF_default_effect;
    }
    if (special_linedef == 300)
        e->effect = FW_clear;
    if (e->effect == FW_foglite)
        e->fsh_alpha = e->alpha * 60 / 100;
    else if (e->effect == FW_fogdust)
        e->fsh_alpha = e->alpha * 90 / 100;
    else if (e->effect == FW_fogsheet)
        e->fsh_alpha = e->alpha * 80 / 100;
    else
        e->fsh_alpha = e->alpha;
    return idx;
}

void R_UpdateFogWater()
{
    if (!fweff)
        R_Clear_FW_effect();
    ApplyCvars();
}

int R_GetFWEffect(int index)
{
    if (!fweff || index <= 0 || index >= fweff_num)
        return FW_clear;
    return fweff[index].effect;
}

int R_GetFWAlpha(int index)
{
    if (!fweff || index <= 0 || index >= fweff_num)
        return 0;
    return fweff[index].alpha;
}

bool R_FW_IsFog(int effect)
{
    return effect == FW_inside || effect == FW_foglite || effect == FW_fogdust ||
           effect == FW_fogsheet || effect == FW_fogfluid || effect == FW_colormap;
}

// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: r_plane.cpp 452 2007-05-17 17:11:02Z smite-meister $
//
// Copyright (C) 1993-1996 by id Software, Inc.
// Copyright (C) 1998-2007 by DooM Legacy Team.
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
/// \brief Drawing the floors and ceilings,
/// while maintaining a per column clipping list only.
/// Moreover, the sky areas have to be determined.

#include "compat.h"
#include "console.h"
#include "doomdef.h"

#include "g_game.h"
#include "g_map.h"

#include "r_data.h"
#include "r_defs.h"
#include "r_draw.h"
#include "r_plane.h"
#include "r_fogwater.h"
#include "r_render.h"
#include "r_sky.h"
#include "r_splats.h" //faB(21jan):testing
#include "safe/bytes.h"
#include "safe/cstr.h"
#include "v_video.h"

#include "w_wad.h"
#include "z_zone.h"

planefunction_t floorfunc;
planefunction_t ceilingfunc;

// From here came the obnoxious "visplane bug".
// SoM: 3/23/2000: Use Boom visplane hashing.
#define MAXVISPLANES 128

static visplane_t *visplanes[MAXVISPLANES];
static visplane_t *freetail;
static visplane_t **freehead = &freetail;

visplane_t *floorplane;
visplane_t *ceilingplane;

visplane_t *currentplane;

planemgr_t ffloor[MAXFFLOORS];
int numffloors;

// SoM: 3/23/2000: Boom visplane hashing routine.
inline unsigned visplane_hash(Material *pic, int lightlevel, fixed_t height)
{
    return unsigned(uintptr_t(pic) * 3 + lightlevel + height.value() * 7) & (MAXVISPLANES - 1);
}

// #define MAXOPENINGS     MAXVIDWIDTH*128

// SoM: 3/23/2000: Use boom opening limit removal
size_t maxopenings;
short *openings, *lastopening;

//
// Clip values are the solid pixel bounding the range.
//  floorclip starts out SCREENHEIGHT
//  ceilingclip starts out -1
//
short floorclip[MAXVIDWIDTH];
short ceilingclip[MAXVIDWIDTH];
fixed_t frontscale[MAXVIDWIDTH];

#ifdef OLDWATER
short waterclip[MAXVIDWIDTH]; // added:18-02-98:WATER!
bool itswater;                // added:24-02-98:WATER!
#endif

//
// spanstart holds the start of a plane span
// initialized to 0 at start
//
int spanstart[MAXVIDHEIGHT];
// int                     spanstop[MAXVIDHEIGHT]; //added:08-02-98: Unused!!

//
// texture mapping
//
int *planezlight;
fixed_t planeheight;

// added:10-02-98: yslopetab is what yslope used to be,
//                 yslope points somewhere into yslopetab,
//                 now (viewheight/2) slopes are calculated above and
//                 below the original viewheight for mouselook
//                 (this is to calculate yslopes only when really needed)
//                 (when mouselookin', yslope is moving into yslopetab)
//                 Check R_SetupFrame, R_SetViewSize for more...
fixed_t yslopetab[MAXVIDHEIGHT * 4];
fixed_t *yslope;

fixed_t distscale[MAXVIDWIDTH]; ///< 1/abs(cos(xtoviewangle[i]))
fixed_t basexscale;
fixed_t baseyscale;

/// save some calculations for same-height planes
fixed_t cachedheight[MAXVIDHEIGHT];
fixed_t cacheddistance[MAXVIDHEIGHT];
fixed_t cachedxstep[MAXVIDHEIGHT];
fixed_t cachedystep[MAXVIDHEIGHT];

fixed_t xoffs, yoffs;

// profile stuff ---------------------------------------------------------
// #define TIMING
#ifdef TIMING
#include "p5prof.h"
long long mycount;
long long mytotal = 0;
unsigned long nombre = 100000;
#endif
// profile stuff ---------------------------------------------------------

//
// R_MapPlane
//
// Uses global vars:
//  planeheight
//  ds_source
//  basexscale
//  baseyscale
//  viewx
//  viewy
//  xoffs
//  yoffs
//
// BASIC PRIMITIVE
//
static int bgofs;
static int wtofs = 0;
static int itswater = 0; ///< 2: with its depth and what it mirrors, see WaterView
static byte *water_screen = NULL;
static int water_screen_bytes = 0;

// current span texture properties
static fixed_t ds_tex_xscale, ds_tex_yscale;

void R_MapPlane(int y, int x1, int x2) // t1
{
#ifdef RANGECHECK
    if (x2 < x1 || x1 < 0 || x2 >= viewwidth || (unsigned)y > viewheight)
    {
        I_Error("R_MapPlane: %i, %i at %i", x1, x2, y);
    }
#endif

    fixed_t distance;

    if (planeheight != cachedheight[y])
    {
        cachedheight[y] = planeheight;
        distance = cacheddistance[y] = planeheight * yslope[y];
        ds_xstep = cachedxstep[y] = distance * basexscale * ds_tex_xscale;
        ds_ystep = cachedystep[y] = distance * baseyscale * ds_tex_yscale;
    }
    else
    {
        distance = cacheddistance[y];
        ds_xstep = cachedxstep[y];
        ds_ystep = cachedystep[y];
    }
    fixed_t length = distance * distscale[x1];
    angle_t angle = (currentplane->viewangle + xtoviewangle[x1]) >> ANGLETOFINESHIFT;
    // SoM: Wouldn't it be faster just to add viewx and viewy to the plane's
    // x/yoffs anyway?? (Besides, it serves my purpose well for portals!)
    ds_xfrac = /*viewx +*/ ((finecosine[angle] * length) + xoffs) * ds_tex_xscale;
    ds_yfrac = /*-viewy*/ (yoffs - (finesine[angle] * length)) * ds_tex_yscale;

    // Swimmable 3D water (linedef 301/304) ripples the surface. 1.x did this only
    // inside OLDWATER, which is never defined, so the software water was flat.
    if (currentplane && currentplane->ffloor && (currentplane->ffloor->flags & FF_SWIMMABLE))
    {
        int effect = currentplane->ffloor->fw_effect ? R_GetFWEffect(currentplane->ffloor->fw_effect)
                                                     : FW_clear;
        if (!R_FW_IsFog(effect))
        {
            extern int sw_water_phase;
            int wobble = (sw_water_phase + y * 5) & 8191;
            fixed_t shift;
            shift.setvalue(finesine[wobble].value() >> 11);
            ds_xfrac += shift;
            ds_yfrac += shift;
        }
    }

    if (itswater)
    {
        // 1.x r_plane.c OLDWATER: ripple the copied view by a distance-scaled sine.
        int dist = distance.value();
        int denom = dist >> 9;
        if (denom == 0)
            denom = 1;
        int wobble = (wtofs + ((dist << 6) >> 16)) & 8191;
        bgofs = finesine[wobble].value() / denom;
        bgofs >>= 16;
        angle = (angle + 2048) & 8191;
        ds_xfrac += bgofs * finecosine[angle];
        ds_yfrac += bgofs * finesine[angle];
        if (y + bgofs >= viewheight)
            bgofs = viewheight - y - 1;
        if (y + bgofs < 0)
            bgofs = -y;
    }

    if (currentplane->extra_colormap && !fixedcolormap)
        ds_colormap = currentplane->extra_colormap->colormap;
    else
        ds_colormap = R.base_colormap;

    if (fixedcolormap)
        ds_colormap += fixedcolormap;
    else
    {
        int index = (distance >> LIGHTZSHIFT).floor();

        if (index >= MAXLIGHTZ)
            index = MAXLIGHTZ - 1;

        ds_colormap += planezlight[index];
    }

    ds_y = y;
    ds_x1 = x1;
    ds_x2 = x2;
    // high or low detail

// added:16-01-98:profile hspans drawer.
#ifdef TIMING
    ProfZeroTimer();
#endif

    spanfunc();
    sw_profiler.spans++;

#ifdef TIMING
    RDMSR(0x10, &mycount);
    mytotal += mycount; // 64bit add
    if (nombre-- == 0)
        I_Error("spanfunc() CPU Spy reports: 0x%d %d\n", *((int *)&mytotal + 1), (int)mytotal);
#endif
}

//
// R_ClearPlanes
// At begining of frame.
//
// Fab:26-04-98:
// NOTE : uses con_clipviewtop, so that when console is on,
//        don't draw the part of the view hidden under the console
void Rend::R_ClearPlanes()
{
    int i, p;
    angle_t angle;

#ifdef OLDWATER
    int waterz;
#endif

    // opening / clipping determination
    for (i = 0; i < viewwidth; i++)
    {
        floorclip[i] = viewheight;
        ceilingclip[i] = con_clipviewtop; // Fab:26-04-98: was -1
        frontscale[i] = fixed_t::FMAX;
        for (p = 0; p < MAXFFLOORS; p++)
        {
            ffloor[p].f_clip[i] = viewheight;
            ffloor[p].c_clip[i] = con_clipviewtop;
        }
    }

    numffloors = 0;

#ifdef OLDWATER
    // added:18-02-98:WATER! clear the waterclip
    if (tag < 0)
        waterz = (-tag) << FRACBITS;
    else
        waterz = fixed_t::FMIN;

    if (viewz > waterz)
    {
        for (i = 0; i < viewwidth; i++)
            waterclip[i] = viewheight;
    }
    else
    {
        for (i = 0; i < viewwidth; i++)
            waterclip[i] = -1;
    }
#endif

    // SoM: 3/23/2000
    for (i = 0; i < MAXVISPLANES; i++)
        for (*freehead = visplanes[i], visplanes[i] = NULL; *freehead;)
            freehead = &(*freehead)->next;

    lastopening = openings;

    // texture calculation
    safe::fill(static_cast<void *>(cachedheight), sizeof(cachedheight), 0, sizeof(cachedheight));

    // left to right mapping
    angle = (viewangle - ANG90) >> ANGLETOFINESHIFT;

    // scale will be unit scale at SCREENWIDTH/2 distance
    basexscale = finecosine[angle] / centerxfrac;
    baseyscale = -finesine[angle] / centerxfrac;
}

// SoM: 3/23/2000: New function, by Lee Killough
static visplane_t *new_visplane(unsigned hash)
{
    visplane_t *check = freetail;
    if (!check)
        check = (visplane_t *)calloc(1, sizeof *check);
    else if (!(freetail = freetail->next))
        freehead = &freetail;
    check->next = visplanes[hash];
    visplanes[hash] = check;
    return check;
}

//
// R_FindPlane : cherche un visplane ayant les valeurs identiques:
//               meme hauteur, meme flattexture, meme lightlevel.
//               Sinon en alloue un autre.
//               Merde. Documentation en francais.
// TODO  R_FindPlane could use some cleanup/redesign...
visplane_t *Rend::R_FindPlane(fixed_t height,
                              Material *pic,
                              int lightlevel,
                              fixed_t xoff,
                              fixed_t yoff,
                              fadetable_t *planecolormap,
                              ffloor_t *ffloor,
                              bool sky)
{
    visplane_t *check;
    unsigned hash; // SoM: 3/23/2000

    xoff += viewx; // SoM
    yoff = -viewy + yoff;

    if (sky)
    {
        height = 0; // all skys map together
        lightlevel = 0;
    }

    // SoM: 3/23/2000: New visplane algorithm uses hash table -- killough
    hash = visplane_hash(pic, lightlevel, height);

    for (check = visplanes[hash]; check; check = check->next)
        if (height == check->height && pic == check->pic && lightlevel == check->lightlevel &&
            xoff == check->xoffs && yoff == check->yoffs &&
            planecolormap == check->extra_colormap && !ffloor && !check->ffloor &&
            check->viewz == viewz && check->viewangle == viewangle)
            return check;

    check = new_visplane(hash);

    check->sky = sky;
    check->height = height;
    check->pic = pic;
    check->lightlevel = lightlevel;
    check->minx = vid.width;
    check->maxx = -1;
    check->xoffs = xoff;
    check->yoffs = yoff;
    check->extra_colormap = planecolormap;
    check->ffloor = ffloor;
    check->watersurface = false;
    check->viewz = viewz;
    check->viewangle = viewangle;

    safe::fill(static_cast<void *>(check->top), sizeof(check->top), 0xff, sizeof(check->top));

    return check;
}

//
// R_CheckPlane : return same visplane or alloc a new one if needed
//
visplane_t *R_CheckPlane(visplane_t *pl, int start, int stop)
{
    int intrl;
    int intrh;
    int unionl;
    int unionh;
    int x;

    if (start < pl->minx)
    {
        intrl = pl->minx;
        unionl = start;
    }
    else
    {
        unionl = pl->minx;
        intrl = start;
    }

    if (stop > pl->maxx)
    {
        intrh = pl->maxx;
        unionh = stop;
    }
    else
    {
        unionh = pl->maxx;
        intrh = stop;
    }

    // added 30-12-97 : 0xff ne vaut plus -1 avec un short...
    for (x = intrl; x <= intrh; x++)
        if (pl->top[x] != 0xffff)
            break;

    // SoM: 3/23/2000: Boom code
    if (x > intrh)
        pl->minx = unionl, pl->maxx = unionh;
    else
    {
        unsigned hash = visplane_hash(pl->pic, pl->lightlevel, pl->height);
        visplane_t *new_pl = new_visplane(hash);

        new_pl->sky = pl->sky;
        new_pl->height = pl->height;
        new_pl->pic = pl->pic;
        new_pl->lightlevel = pl->lightlevel;
        new_pl->xoffs = pl->xoffs; // killough 2/28/98
        new_pl->yoffs = pl->yoffs;
        new_pl->extra_colormap = pl->extra_colormap;
        new_pl->ffloor = pl->ffloor;
        new_pl->viewz = pl->viewz;
        new_pl->viewangle = pl->viewangle;
        pl = new_pl;
        pl->minx = start;
        pl->maxx = stop;
        safe::fill(static_cast<void *>(pl->top), sizeof(pl->top), 0xff, sizeof(pl->top));
    }
    return pl;
}

//
// R_ExpandPlane
//
// SoM: This function basically expands the visplane or I_Errors
// The reason for this is that when creating 3D floor planes, there is no
// need to create new ones with R_CheckPlane, because 3D floor planes
// are created by subsector and there is no way a subsector can graphically
// overlap.
void R_ExpandPlane(visplane_t *pl, int start, int stop)
{
    int intrl;
    int intrh;
    int unionl;
    int unionh;
    int x;

    if (start < pl->minx)
    {
        intrl = pl->minx;
        unionl = start;
    }
    else
    {
        unionl = pl->minx;
        intrl = start;
    }

    if (stop > pl->maxx)
    {
        intrh = pl->maxx;
        unionh = stop;
    }
    else
    {
        unionh = pl->maxx;
        intrh = stop;
    }

    for (x = start; x <= stop; x++)
        if (pl->top[x] != 0xffff)
            break;

    // SoM: 3/23/2000: Boom code
    if (x > stop)
        pl->minx = unionl, pl->maxx = unionh;
    //    else
    //      I_Error("R_ExpandPlane: planes in same subsector overlap?!\nminx: %i, maxx: %i, start:
    //      %i, stop: %i\n", pl->minx, pl->maxx, start, stop);

    pl->minx = unionl, pl->maxx = unionh;
}

//
// R_MakeSpans
//
void R_MakeSpans(int x, int t1, int b1, int t2, int b2)
{
    while (t1 < t2 && t1 <= b1)
    {
        R_MapPlane(t1, spanstart[t1], x - 1);
        t1++;
    }
    while (b1 > b2 && b1 >= t1)
    {
        R_MapPlane(b1, spanstart[b1], x - 1);
        b1--;
    }

    while (t2 < t1 && t2 <= b2)
    {
        spanstart[t2] = x;
        t2++;
    }
    while (b2 > b1 && b2 >= t2)
    {
        spanstart[b2] = x;
        b2--;
    }
}

// 1.x R_DrawWaterSpan_8: the water over the already-drawn view, which is
// sampled from the screen copy with a ripple offset.
// There is no screens[2] (NUMSCREENS is 2); the copy lives in water_screen.
void R_SetWaterScreen(byte *copy)
{
    water_screen = copy;
}

void R_DrawWaterSpan_8(void)
{
    if (ds_x2 < ds_x1 || ds_x1 < 0 || ds_x2 >= vid.width || ds_y < 0 || ds_y >= vid.height)
        return;
    if (!water_screen || !ds_source || !ylookup || !ds_transmap || !ds_colormap)
        return;

    int bpp = vid.BytesPerPixel < 1 ? 1 : vid.BytesPerPixel;
    int rowbytes = vid.width * bpp;
    int sy = ds_y + bgofs;
    if (sy < 0)
        sy = 0;
    if (sy >= vid.height)
        sy = vid.height - 1;

    fixed_t xfrac = ds_xfrac;
    fixed_t yfrac = ds_yfrac;
    int count = ds_x2 - ds_x1 + 1;
    byte *dest = ylookup[ds_y] + columnofs[ds_x1];
    byte *src = water_screen + (sy * rowbytes + columnofs[ds_x1]);
    unsigned xmask = ((1u << ds_xbits) - 1u) << 16;
    unsigned ymask = (1u << ds_ybits) - 1u;
    int xshift = 16 - ds_ybits;

    while (count--)
    {
        int spot = (int)(((xfrac.value() & xmask) >> xshift) | (yfrac.floor() & (int)ymask));
        int flat = ds_source[spot];
        if (bpp == 1)
            *dest = ds_colormap[ds_transmap[(flat << 8) + *src]];
        else if (bpp == 2)
        {
            unsigned short pix = *(unsigned short *)src;
            int bias = (flat - 128) >> 4;
            int r = ((pix >> 10) & 31) + bias;
            int g = ((pix >> 5) & 31) + bias;
            int b = (pix & 31) + bias;
            if (r < 0)
                r = 0;
            if (g < 0)
                g = 0;
            if (b < 0)
                b = 0;
            if (r > 31)
                r = 31;
            if (g > 31)
                g = 31;
            if (b > 31)
                b = 31;
            *(unsigned short *)dest = (unsigned short)((r << 10) | (g << 5) | b);
        }
        dest += bpp;
        src += bpp;
        xfrac += ds_xstep;
        yfrac += ds_ystep;
    }
}

static void R_DrawDeepWaterSpan_8()
{
    R.water.DrawSpan(safe::item(cacheddistance, MAXVIDHEIGHT, ds_y)->Float(), planeheight.Float(), water_screen,
                     R.Flow(currentplane->ffloor->secnum), R.Rings(), ds_tex_xscale.Float(), ds_tex_yscale.Float());
}

int sw_water_phase = 0;

void Rend::R_DrawPlanes()
{
    visplane_t *pl;
    int x, i;
    Material *skytex = m->skytexture;
    sw_water_phase = (int)(game.tic * 40);
    wtofs += 75;

    //
    // DRAW NON-WATER VISPLANES FIRST
    //
#ifdef OLDWATER
    bool watertodraw = false;
    itswater = false;
#endif

    spanfunc = basespanfunc;

    for (i = 0; i < MAXVISPLANES; i++, pl++)
        for (pl = visplanes[i]; pl; pl = pl->next)
        {
#ifdef OLDWATER
            if (pl->picnum == 1998) // dont draw water visplanes now.
            {
                watertodraw = true;
                continue;
            }
#endif

            // sky flat
            if (pl->sky)
            {
                extern fixed_t pspriteyscale;
                // added:12-02-98: use correct aspect ratio scale
                dc_iscale = (1 / pspriteyscale) * skyyscale;

                // Kik test non-moving sky .. weird
                // cy = centery;
                // centery = (viewheight/2);

                // Sky is allways drawn full bright,
                //  i.e. colormaps[0] is used.
                // Because of this hack, sky is not affected
                //  by INVUL inverse mapping.
            // 1x r_plane.c:766, invul sky bug fix from PrBoom
            if (compat::Get().invul_skymap && fixedcolormap)
                dc_colormap = fixedcolormap + base_colormap;
            else
                dc_colormap = base_colormap;
                if (R.water.Under())
                    dc_colormap = R.water.SkyColormap(); // through the surface
                dc_texturemid = skytexturemid;
                for (x = pl->minx; x <= pl->maxx; x++)
                {
                    dc_yl = pl->top[x];
                    dc_yh = pl->bottom[x];

                    if (dc_yl <= dc_yh)
                    {
                        fixed_t skycol;
                        skycol.setvalue((viewangle + xtoviewangle[x]) >>
                                        (ANGLETOSKYSHIFT - fixed_t::FBITS));
                        dc_x = x;
                        extern byte *R_SkyGen_GetColumn(int col);
                        extern int R_SkyGen_Height();
                        byte *gencol = R_SkyGen_GetColumn(skycol.value() >> fixed_t::FBITS);
                        if (gencol)
                        {
                            dc_source = gencol;
                            dc_texheight = R_SkyGen_Height(); // 240, not the 256-row sky mask
                        }
                        else
                        {
                            dc_source = skytex->GetColumn(skycol);
                            dc_texheight = skytex->tex[0].t->height;
                        }
                        skycolfunc();
                    }
                }
                // centery = cy;
                continue;
            }

            if (pl->ffloor)
                continue;

            R_DrawSinglePlane(pl, true);
        }

        // Water is drawn with the other 3D floors, by R_DrawWater.
}

void Rend::R_DrawSinglePlane(visplane_t *pl, bool handlesource)
{
    int light = 0;
    int x;
    int stop;
    int angle;

    if (pl->minx > pl->maxx)
        return;

    spanfunc = basespanfunc;
    if (pl->ffloor)
    {
        int effect = pl->ffloor->fw_effect ? R_GetFWEffect(pl->ffloor->fw_effect) : FW_clear;
        int alpha = pl->ffloor->fw_effect ? R_GetFWAlpha(pl->ffloor->fw_effect) : pl->ffloor->alpha;
        bool fog = (pl->ffloor->flags & FF_FOG) || (pl->ffloor->fw_effect && R_FW_IsFog(effect));
        bool translucent = (pl->ffloor->flags & FF_TRANSLUCENT) && !fog && alpha > 0 && alpha < 250;
        if (translucent)
        {
            spanfunc = R_DrawTranslucentSpan_8;
            // Closest of the three software translucency tables (50%, 20%, 10%).
            int which = alpha >= 96 ? 0 : alpha >= 40 ? 1 : 2;
            ds_transmap = transtables[which];
            if (pl->extra_colormap && pl->extra_colormap->fog)
                light = (pl->lightlevel >> LIGHTSEGSHIFT);
            else
                light = LIGHTLEVELS - 1;
        }
        else if (fog)
        {
            spanfunc = R_DrawFogSpan_8;
            light = (pl->lightlevel >> LIGHTSEGSHIFT);
        }
        else if (pl->extra_colormap && pl->extra_colormap->fog)
            light = (pl->lightlevel >> LIGHTSEGSHIFT);
        else
            light = (pl->lightlevel >> LIGHTSEGSHIFT) + extralight;
    }
    else
    {
        if (pl->extra_colormap && pl->extra_colormap->fog)
            light = (pl->lightlevel >> LIGHTSEGSHIFT);
        else
            light = (pl->lightlevel >> LIGHTSEGSHIFT) + extralight;
    }

    if (viewangle != pl->viewangle)
    {
        safe::fill(static_cast<void *>(cachedheight), sizeof(cachedheight), 0, sizeof(cachedheight));

        angle = (pl->viewangle - ANG90) >> ANGLETOFINESHIFT;

        basexscale = finecosine[angle] / centerxfrac;
        baseyscale = -finesine[angle] / centerxfrac;
        viewangle = pl->viewangle;
    }

    currentplane = pl;

    if (handlesource)
    {
        Material *m = pl->pic;
        if (!m)
            return; // HACK, should be done more intelligently (earlier!)

        ds_tex_xscale = m->tex[0].xscale;
        ds_tex_yscale = m->tex[0].yscale;

        Texture *t = m->tex[0].t;
        ds_source = t->GetData();
        ds_xbits = t->w_bits;
        ds_ybits = t->h_bits;
    }

    xoffs = pl->xoffs;
    yoffs = pl->yoffs;
    planeheight = abs(pl->height - pl->viewz);

    if (light >= LIGHTLEVELS)
        light = LIGHTLEVELS - 1;

    if (light < 0)
        light = 0;

    if (itswater && spanfunc == R_DrawTranslucentSpan_8)
        spanfunc = itswater == 2 ? R_DrawDeepWaterSpan_8 : R_DrawWaterSpan_8;

    planezlight = zlight[light];

    stop = pl->maxx + 1;

    for (x = pl->minx; x <= stop; x++)
    {
        // the columns beside the plane are empty: their top is the largest unsigned value
        const bool before = x > pl->minx, here = x < stop;
        R_MakeSpans(x, before ? pl->top[x - 1] : 0xffff, before ? pl->bottom[x - 1] : 0,
                    here ? pl->top[x] : 0xffff, here ? pl->bottom[x] : 0);
    }

    /*
    if(handlesource)
      Z_ChangeTag (ds_source, PU_CACHE);
    */
}

void R_PlaneBounds(visplane_t *plane)
{
    int i;
    int hi, low;

    hi = plane->top[plane->minx];
    low = plane->bottom[plane->minx];

    for (i = plane->minx + 1; i <= plane->maxx; i++)
    {
        if (plane->top[i] < hi)
            hi = plane->top[i];
        if (plane->bottom[i] > low)
            low = plane->bottom[i];
    }
    plane->high = hi;
    plane->low = low;
}

void R_DrawWater(visplane_t *plane)
{
    // only the rows of the plane (R_PlaneBounds), and those beside them for the ripple
    const bool above = plane->height < plane->viewz;
    if (above && plane->height == *plane->ffloor->bottomheight)
        return; // nobody sees the bottom of the water: there is the floor
    const int first = R.water.Surface(plane->ffloor, plane->height, above, plane->minx, plane->maxx, plane->top, plane->bottom);
    const int top = first >= 0 ? first : max(0, plane->high - 2);
    const int rows = min(viewheight - 1, plane->low + 2) + 1 - top;
    const int rowbytes = vid.width * max(1, int(vid.BytesPerPixel));
    if (rows <= 0 || rowbytes <= 0)
        return;
    if (water_screen_bytes < rowbytes * vid.height)
    {
        free(water_screen);
        water_screen_bytes = rowbytes * vid.height;
        water_screen = (byte *)malloc(water_screen_bytes);
    }
    if (!water_screen)
    {
        water_screen_bytes = 0;
        return;
    }
    VID_BlitLinearScreen(ylookup[top], water_screen + top * rowbytes, rowbytes, rows, rowbytes, rowbytes);
    if (first >= 0 && above)
        R.R_MirrorSprites(plane, water_screen);
    itswater = first >= 0 ? 2 : 1;
    R.R_DrawSinglePlane(plane, true);
    itswater = 0;
}

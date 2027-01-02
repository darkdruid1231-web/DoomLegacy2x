// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: r_draw16.cpp 310 2006-02-11 17:14:10Z jussip $
//
// Copyright (C) 1998-2005 by DooM Legacy Team.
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
//-----------------------------------------------------------------------------

/// \file
/// \brief 16bpp (HIGHCOLOR) span/column drawer functions
//
//  NOTE: no includes because this is included as part of r_draw.c
//
// THIS IS THE VERY BEGINNING OF DOOM LEGACY's HICOLOR MODE (or TRUECOLOR)
// Doom Legacy will use HICOLOR textures, rendered through software, and
// may use MMX, or WILL use MMX to get a decent speed.
//

#include "doomtype.h"

#include "r_draw.h"
#include "r_render.h"

// ==========================================================================
// COLUMNS
// ==========================================================================

// r_data.c
extern short color8to16[256]; // remap color index to highcolor
extern short *hicolormaps;    // remap high colors to high colors..

#define HIMASK1                                                                                    \
    0x7bde // kick out the upper bit of each
           // composant (we're in 5:5:5)

// Wall column drawer, 1x r_draw16.c R_DrawColumn_16: every pixel is
//   color8to16[ dc_colormap[ dc_source[...] ] ]
// The source column is 8-bit palette data like for the 8-bit drawer, and wraps like it at the
// texture height (the Tutti-Frutti fix, as in R_DrawColumn_8).
static void DrawColumn16(int heightmask_base)
{
    int count = dc_yh - dc_yl + 1;

    // Zero length, column does not exceed a pixel.
    if (count <= 0)
        return;

#ifdef RANGECHECK
    if ((unsigned)dc_x >= (unsigned)vid.width || dc_yl < 0 || dc_yh >= vid.height)
        I_Error("R_DrawColumn: %i to %i at %i", dc_yl, dc_yh, dc_x);
#endif

    // Framebuffer destination address.
    short *dest = (short *)(ylookup[dc_yl] + columnofs[dc_x]);

    // Determine scaling, which is the only mapping to be done.
    fixed_t fracstep = dc_iscale;
    fixed_t frac = dc_texturemid + (dc_yl - centery) * fracstep;

    const byte *source = dc_source;
    const lighttable_t *colormap = dc_colormap;
    int heightmask = heightmask_base;
    if (heightmask_base & (heightmask_base + 1)) // not a power of two minus one
    {
        heightmask++;
        fixed_t fheightmask = heightmask;

        if (frac < 0)
            while ((frac += fheightmask) < 0)
                ;
        else
            while (frac >= fheightmask)
                frac -= fheightmask;

        do
        {
            *dest = color8to16[colormap[source[frac.floor()]]];
            dest += vid.width;
            if ((frac += fracstep) >= fheightmask)
                frac -= fheightmask;
        } while (--count);
    }
    else
    {
        do
        {
            *dest = color8to16[colormap[source[frac.floor() & heightmask]]];
            dest += vid.width;
            frac += fracstep;
        } while (--count);
    }
}

void R_DrawColumn_16(void)
{
    DrawColumn16(dc_texheight - 1);
}

// Tall and generated skies. 1x hard-coded a 256-row mask (r_draw16.c) while a
// generated column is SKYGEN_HEIGHT (240) rows; sample with dc_texheight so a
// row past 239 wraps inside the column instead of reading the next one.
void R_DrawSkyColumn_16(void)
{
    int rows = dc_texheight > 0 ? dc_texheight : 256;
    DrawColumn16(rows - 1);
}

//
//
// #ifndef USEASM
void R_DrawFuzzColumn_16()
{
    short *dest;
    fixed_t frac;
    fixed_t fracstep;

    // Adjust borders. Low...
    if (!dc_yl)
        dc_yl = 1;

    // .. and high.
    if (dc_yh == viewheight - 1)
        dc_yh = viewheight - 2;

    int count = dc_yh - dc_yl;

    // Zero length.
    if (count < 0)
        return;

#ifdef RANGECHECK
    if ((unsigned)dc_x >= vid.width || dc_yl < 0 || dc_yh >= vid.height)
    {
        I_Error("R_DrawFuzzColumn: %i to %i at %i", dc_yl, dc_yh, dc_x);
    }
#endif

    // Does not work with blocky mode.
    dest = (short *)(ylookup[dc_yl] + columnofs[dc_x]);

    // Looks familiar.
    fracstep = dc_iscale;
    frac = dc_texturemid + (dc_yl - centery) * fracstep;

    do
    {
        // Lookup framebuffer, and retrieve
        //  a pixel that is either one column
        //  left or right of the current one.
        // Add index from colormap to index.
        // 1x: dim the neighbouring pixel by 8% (alpha 235/256) per 5:5:5 component.
        uint32_t dc = (unsigned short)dest[fuzzoffset[fuzzpos]];
        *dest = (short)(((((dc & 0x7C00) * 235) >> 8) & 0x7C00)
                        | ((((dc & 0x03E0) * 235) >> 8) & 0x03E0)
                        | ((((dc & 0x001F) * 235) >> 8) & 0x001F));

        // Clamp table lookup index.
        if (++fuzzpos == FUZZTABLE)
            fuzzpos = 0;

        dest += vid.width;

        frac += fracstep;
    } while (count--);
}
// #endif

//
//
// #ifndef USEASM
void R_DrawTranslucentColumn_16(void)
{
    int count;
    short *dest;
    fixed_t frac;
    fixed_t fracstep;

    // byte*               src;

    // check out coords for src*
    if ((dc_yl < 0) || (dc_x >= vid.width))
        return;

    count = dc_yh - dc_yl;
    if (count < 0)
        return;

#ifdef RANGECHECK
    if ((unsigned)dc_x >= vid.width || dc_yl < 0 || dc_yh >= vid.height)
    {
        I_Error("R_DrawColumn: %i to %i at %i", dc_yl, dc_yh, dc_x);
    }

#endif

    // FIXME. As above.
    // src  = ylookup[dc_yl] + columnofs[dc_x+2];
    dest = (short *)(ylookup[dc_yl] + columnofs[dc_x]);

    // Looks familiar.
    fracstep = dc_iscale;
    frac = dc_texturemid + (dc_yl - centery) * fracstep;

    // Here we do an additional index re-mapping.
    do
    {
        // A wall picture repeats, dc_texheight is 0 for what does not
        int row = frac.floor();
        if (dc_texheight > 0)
            row = ((row % dc_texheight) + dc_texheight) % dc_texheight;
        // 50/50 blend in 5:5:5
        *dest = (short)((((color8to16[dc_source[row]] >> 1) & 0x3def) +
                         ((*dest >> 1) & 0x3def)) & 0x7fff);

        dest += vid.width;
        frac += fracstep;
    } while (count--);
}
// #endif

//
// Smoke shade: 1x R_DrawShadeColumn_16, a 50/50 blend of the existing pixel with a white
// whose brightness comes from the source value through the light table.
void R_DrawShadeColumn_16(void)
{
    if ((dc_yl < 0) || (dc_x >= vid.width))
        return;

    int count = dc_yh - dc_yl;
    if (count < 0)
        return;

    short *dest = (short *)(ylookup[dc_yl] + columnofs[dc_x]);
    fixed_t fracstep = dc_iscale;
    fixed_t frac = dc_texturemid + (dc_yl - centery) * fracstep;

    do
    {
        // 8-bit path: R.base_colormap[(src << 8) + *dest]; here the light table picks a
        // grey from the source value and it is blended 50/50 with the destination.
        byte sc = R.base_colormap[(dc_source[frac.floor()] << 8) + 4];
        *dest = (short)((((color8to16[sc] >> 1) & 0x3def) + ((*dest >> 1) & 0x3def)) & 0x7fff);
        dest += vid.width;
        frac += fracstep;
    } while (count--);
}

//
//
// #ifndef USEASM
void R_DrawTranslatedColumn_16(void)
{
    int count;
    short *dest;
    fixed_t frac;
    fixed_t fracstep;

    count = dc_yh - dc_yl;
    if (count < 0)
        return;

#ifdef RANGECHECK
    if ((unsigned)dc_x >= vid.width || dc_yl < 0 || dc_yh >= vid.height)
    {
        I_Error("R_DrawColumn: %i to %i at %i", dc_yl, dc_yh, dc_x);
    }

#endif

    dest = (short *)(ylookup[dc_yl] + columnofs[dc_x]);

    // Looks familiar.
    fracstep = dc_iscale;
    frac = dc_texturemid + (dc_yl - centery) * fracstep;

    // Here we do an additional index re-mapping.
    do
    {
        *dest = color8to16[dc_colormap[dc_translation[dc_source[frac.floor()]]]];
        dest += vid.width;

        frac += fracstep;
    } while (count--);
}
// #endif

// ==========================================================================
// SPANS
// ==========================================================================

//
//
// #ifndef USEASM
void R_DrawSpan_16(void)
{
#ifdef RANGECHECK
    if (ds_x2 < ds_x1 || ds_x1 < 0 || ds_x2 >= vid.width || (unsigned)ds_y > (unsigned)vid.height)
        I_Error("R_DrawSpan: %i to %i at %i", ds_x1, ds_x2, ds_y);
#endif

    short *dest = (short *)(ylookup[ds_y] + columnofs[ds_x1]);
    int count = ds_x2 - ds_x1 + 1;

    // Same sampling as R_DrawSpan_8 (power-of-two flats, spot = xbits:ybits), but the pixel is
    // color8to16[ ds_colormap[ ds_source[spot] ] ] (1x r_draw16.c R_DrawSpan_16).
    Uint32 xmask = ((1 << ds_xbits) - 1) << 16;
    Uint32 ymask = (1 << ds_ybits) - 1;
    int xshift = 16 - ds_ybits;

    while (count)
    {
        int spot = ((ds_xfrac.value() & xmask) >> xshift) | (ds_yfrac.floor() & ymask);
        *dest++ = color8to16[ds_colormap[ds_source[spot]]];
        ds_xfrac += ds_xstep;
        ds_yfrac += ds_ystep;
        count--;
    }
}
// #endif

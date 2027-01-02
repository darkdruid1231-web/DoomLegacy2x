// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: r_draw.cpp 504 2007-12-16 17:58:26Z smite-meister $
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
/// \brief Software renderer: span/column drawer functions, all related global variables
///
/// All drawing to the view buffer is accomplished in this file.
/// The other refresh files only know about coordinates,
/// not the architecture of the frame buffer.
/// The frame buffer is a linear one, and we need only the base address.
/// NOTE: Actual drawing routines found in r_draw8.cpp and r_draw16.cpp

#include <cstdlib>

#include "command.h"
#include "doomdef.h"
#include "g_game.h"
#include "g_pawn.h"

#include "hud.h"

#include "m_random.h"

#include "r_data.h"
#include "r_draw.h"
#include "splitlayout.h"
#include "cvars.h"
#include "safe/cstr.h"
#include "v_canvas.h"
#include "v_video.h"

#include "w_wad.h"
#include "z_zone.h"

#include "i_video.h"

#include "hardware/oglrenderer.hpp"

//==========================================================================
//                     COMMON DATA FOR 8bpp AND 16bpp
//==========================================================================

int viewwidth, viewheight;    ///< single 3D viewport width and height in pixels
int viewwindowx, viewwindowy; ///< x,y coords of first viewport in pixels

// pointer to the start of each line of the screen,
// these tables convert viewport coords into LFB offsets
byte **ylookup;
byte *ylookup1[MAXVIDHEIGHT]; // for view1 (splitscreen)

// x byte offset for columns inside the viewwindow
// so the first column starts at (SCRWIDTH-VIEWWIDTH)/2
int columnofs[MAXVIDWIDTH];

byte translationtables[MAXSKINCOLORS][256];
/// Hexen: the fighter's golden parts, and the blue ones of the cleric and the mage
static byte hexen_tables[2][MAXSKINCOLORS][256];

const byte *R_PlayerTranslation(int color, int pclass, bool original, const char *sprite)
{
    if (sprite && R_IsSpecies(sprite))
        return R_SpeciesTranslation(color, sprite);
    if (color < 0 || color >= MAXSKINCOLORS || (color == 0 && (original || game.mode != gm_hexen)))
        return NULL;
    return game.mode == gm_hexen ? hexen_tables[pclass != PCLASS_FIGHTER][color] : translationtables[color];
}

/// The color of the palette that is nearest.  A wrong hue is worse than a wrong brightness.
static byte NearestShade(const byte *pal, const int *want)
{
    int best = 0, least = -1;
    for (int i = 0; i < 256; i++)
    {
        const int d[3] = {pal[i * 3] - want[0], pal[i * 3 + 1] - want[1], pal[i * 3 + 2] - want[2]};
        const int mean = (d[0] + d[1] + d[2]) / 3;
        int away = 0;
        for (int k = 0; k < 3; k++)
            away += d[k] * d[k] + 2 * (d[k] - mean) * (d[k] - mean);
        if (least < 0 || away < least)
        {
            least = away;
            best = i;
        }
    }
    return byte(best);
}

//=========================================================================
//                      COLUMN DRAWING VARIABLES
//=========================================================================

/*!
  \defgroup g_sw_columndrawer Software renderer: column drawing
  \ingroup g_sw

  The column drawing routines of the software renderer handle the drawing of wall textures and
  sprites to the framebuffer. They use a number of global variables starting with "dc_" for
  parameter passing.

  The texturemapping for the i:th pixel in the column is given by
  ylookup[dc_yl+i][columnofs[dc_x]] = dc_colormap[dc_source[(dc_texturemid +
  (dc_yl+i-centery)*dc_iscale) % dc_texheight]];

  *R_DrawColumn_8: basic
  *R_DrawFuzzColumn_8: messes with dc_yl, dc_yh, uses dest[fuzzoffset[fuzzpos]] as source, maps it
  with lighttable 6 *R_DrawTranslucentColumn_8: adds a dc_transmap[source][dest] mapping before the
  final dc_colormap R_DrawShadeColumn_8: chooses lightlevel colormap depending on source pixel,
  applies it on dest. What if source pixel >= 34? R_DrawTranslatedColumn_8: adds a dc_translation
  colormap before the final dc_colormap *R_DrawFogColumn_8: applies dc_colormap to dest, no source
  *R_DrawColumnShadowed_8: for fake floors shadowing walls

  @{*/
int dc_x;         ///< viewport x coordinate of the column
int dc_yl, dc_yh; ///< low and high y limits of the column in viewport coords

byte *dc_source;       ///< unmasked column data for the source texture
int dc_texheight;      ///< height of repeating source texture, zero for nonrepeating ones
fixed_t dc_iscale;     ///< inverse scaling factor (viewport_coord * dc_iscale = texture_coord)
fixed_t dc_texturemid; ///< texture y coordinate corresponding to the center of the viewport

lighttable_t *dc_colormap; ///< lighttable to use
byte *dc_transmap;         ///< translucency table to use
byte *dc_translation;      ///< translation colormap to use

/// These are for 3D floors that cast shadows on walls.
r_lightlist_t *dc_lightlist = NULL;
int dc_numlights = 0;
int dc_maxlights;
//@}

//=========================================================================
//                      SPAN DRAWING CODE STUFF
//=========================================================================

/*!
  \defgroup g_sw_spandrawer Software renderer: span drawing
  \ingroup g_sw

  The span drawing routines of the software renderer handle the drawing of floor textures to the
  framebuffer. They use a number of global variables starting with "ds_" for parameter passing.

  *R_DrawSpan_8: basic
  *R_DrawTranslucentSpan_8: adds a ds_transmap[source][dest] mapping before the final ds_colormap
  *R_DrawFogSpan_8: applies ds_colormap to dest, no source
  @{*/
int ds_y;         ///< viewport y coordinate for the span
int ds_x1, ds_x2; ///< start and end viewport x coords for the span

byte *ds_source;            ///< 2^n * 2^m -sized raw texture data
int ds_xbits, ds_ybits;     ///< n, m
fixed_t ds_xfrac, ds_yfrac; ///< starting texture offsets
fixed_t ds_xstep, ds_ystep; ///< texture scaling

lighttable_t *ds_colormap; ///< lighttable to use
byte *ds_transmap;         ///< translucency table to use
//@}

//==========================================================================
//  drawer routines for software mode 8bpp/16bpp
//==========================================================================

void (*basecolfunc)();  // default column func
void (*colfunc)();      // standard column up to 128 high posts
void (*fuzzcolfunc)();  // standard fuzzy effect column drawer
void (*transcolfunc)(); // translucent column drawer
void (*shadecolfunc)(); // smokie test..
void (*skycolfunc)();   // new sky column drawer draw posts >128 high

void (*basespanfunc)(); // default span func
void (*spanfunc)();     // span drawer, use a 64x64 tile

//==========================================================================
//                        OLD DOOM FUZZY EFFECT
//==========================================================================

//
// Spectre/Invisibility.
//
#define FUZZOFF (1)

int fuzzoffset[FUZZTABLE] = {
    FUZZOFF,  -FUZZOFF, FUZZOFF,  -FUZZOFF, FUZZOFF,  FUZZOFF,  -FUZZOFF, FUZZOFF,  FUZZOFF,
    -FUZZOFF, FUZZOFF,  FUZZOFF,  FUZZOFF,  -FUZZOFF, FUZZOFF,  FUZZOFF,  FUZZOFF,  -FUZZOFF,
    -FUZZOFF, -FUZZOFF, -FUZZOFF, FUZZOFF,  -FUZZOFF, -FUZZOFF, FUZZOFF,  FUZZOFF,  FUZZOFF,
    FUZZOFF,  -FUZZOFF, FUZZOFF,  -FUZZOFF, FUZZOFF,  FUZZOFF,  -FUZZOFF, -FUZZOFF, FUZZOFF,
    FUZZOFF,  -FUZZOFF, -FUZZOFF, -FUZZOFF, -FUZZOFF, FUZZOFF,  FUZZOFF,  FUZZOFF,  FUZZOFF,
    -FUZZOFF, FUZZOFF,  FUZZOFF,  -FUZZOFF, FUZZOFF};

int fuzzpos = 0; // move through the fuzz table

//  fuzzoffsets are dependend of vid width, for optimising purpose
//  this is called by SCR_Recalc() whenever the screen size changes
//
void R_RecalcFuzzOffsets()
{
    for (int i = 0; i < FUZZTABLE; i++)
        fuzzoffset[i] = (fuzzoffset[i] < 0) ? -vid.width : vid.width;
}

// =========================================================================
//                   TRANSLATION COLORMAP CODE
// =========================================================================

//  Creates the translation tables to map the green color ramp to
//  another ramp (gray, brown, red, ...)
//
//  This is precalculated for drawing the player sprites in the player's
//  chosen color
//
void R_InitTranslationTables()
{
    if (devparm)
        CONS_Printf(" Creating translation tables.\n");

    int i, j;

    // player color translation (now static)
    // translationtables = (byte *)Z_MallocAlign(256 * MAXSKINCOLORS, PU_STATIC, 0, 8);

    // The first translation table is basically an identity map
    // (excepting the translucent palette index). It is taken from COLORMAP.
    byte *temp = R_GetFadetable(0)->colormap;
    for (i = 0; i < 256; i++)
        translationtables[0][i] = temp[i];

    // TODO Hexen has different translation colormaps
    // for each color AND each playerclass???: TRANTBL[0-8]
    /*
    for (i = 0; i < 3*(MAXPLAYERS-1); i++)
      {
        int lump = fc.GetNumForName("TRANTBL0") + i;
        fc.ReadLumpHeader(lump, translationtables[i], 256);
      }
    */

    // translate just the 16 green colors
    for (i = 0; i < 256; i++)
    {
        if ((game.mode < gm_heretic && i >= 112 && i <= 127) ||
            (game.mode >= gm_heretic && i >= 225 && i <= 240))
        {
            if (game.mode >= gm_heretic)
            {
                translationtables[1][i] = 0 + (i - 225);   // dark gray
                translationtables[2][i] = 67 + (i - 225);  // brown
                translationtables[3][i] = 145 + (i - 225); // red
                translationtables[4][i] = 9 + (i - 225);   // light gray
                translationtables[5][i] = 74 + (i - 225);  // light brown
                translationtables[6][i] = 150 + (i - 225); // light red
                translationtables[7][i] = 192 + (i - 225); // light blue
                translationtables[8][i] = 185 + (i - 225); // dark blue
                translationtables[9][i] = 114 + (i - 225); // yellow
                translationtables[10][i] = 95 + (i - 225); // beige
            }
            else
            {
                int index = i - 112;

                // map green ramp to gray, brown, red
                translationtables[1][i] = 0x60 + index;
                translationtables[2][i] = 0x40 + index;
                translationtables[3][i] = 0x20 + index;
                translationtables[4][i] = 0x58 + index; // light gray
                translationtables[5][i] = 0x38 + index; // light brown
                translationtables[6][i] = 0xb0 + index; // light red
                translationtables[7][i] = 0xc0 + index; // light blue

                if (index < 9)
                    translationtables[8][i] = 0xc7 + index; // dark blue
                else
                    translationtables[8][i] = 0xf0 - 9 + index;

                if (index < 8)
                    translationtables[9][i] = 0xe0 + index; // yellow
                else
                    translationtables[9][i] = 0xa0 - 8 + index;

                translationtables[10][i] = 0x80 + index; // beige
            }
        }
        else
        {
            // Keep all other colors as is.
            for (j = 1; j < MAXSKINCOLORS; j++)
                translationtables[j][i] = i;
        }
    }

    // the newer colours have no ramp in the palette: the closest colour there is for each shade
    const int first = game.mode >= gm_heretic ? 225 : 112;
    byte pal[768]{};
    fc.ReadLumpHeader(fc.GetNumForName("PLAYPAL"), pal, sizeof(pal));
    for (j = 1; j < MAXSKINCOLORS; j++)
    {
        const SkinColor &c = GetSkinColor(j);
        if (!c.from[0])
            continue;
        for (int shade = 0; shade < 16; shade++)
        {
            int want[3]{};
            // Raven's ramps go from dark to light
            const int s = game.mode >= gm_heretic ? 15 - shade : shade;
            for (int k = 0; k < 3; k++)
                want[k] = c.from[k] + (c.to[k] - c.from[k]) * s / 15;
            translationtables[j][first + shade] = NearestShade(pal, want);
        }
    }

    if (game.mode != gm_hexen)
        return;
    static const int RAMP[2][2] = {{246, 254}, {146, 163}}; // dark to light, as in TRANTBL0 ...
    for (int who = 0; who < 2; who++)
        for (j = 0; j < MAXSKINCOLORS; j++)
        {
            const SkinColor &c = GetSkinColor(j);
            for (i = 0; i < 256; i++)
                hexen_tables[who][j][i] = i;
            for (i = RAMP[who][0]; i <= RAMP[who][1]; i++)
            {
                const int span = RAMP[who][1] - RAMP[who][0], s = i - RAMP[who][0];
                int want[3]{};
                for (int k = 0; k < 3; k++)
                {
                    const int light = c.from[0] ? c.from[k] : c.light[k], dark = c.from[0] ? c.to[k] : c.light[k] / 5;
                    want[k] = dark + (light - dark) * s / span;
                }
                hexen_tables[who][j][i] = NearestShade(pal, want);
            }
        }
}

// ==========================================================================
//               COMMON DRAWER FOR 8 AND 16 BIT COLOR MODES
// ==========================================================================

// in a perfect world, all routines would be compatible for either mode,
// and optimised enough
//
// in reality, the few routines that can work for either mode, are
// put here

// Creates lookup tables for getting the framebuffer address
//  of a pixel to draw.
void R_InitViewBuffer(int width, int height)
{
    int i;
    int bytesperpixel = vid.BytesPerPixel;

    if (bytesperpixel < 1 || bytesperpixel > 4)
        I_Error("R_InitViewBuffer : wrong bytesperpixel value %d\n", bytesperpixel);

    // Column offset for those columns of the view window, but
    // relative to the entire screen
    for (i = 0; i < width; i++)
        columnofs[i] = (viewwindowx + i) * bytesperpixel;

    // Precalculate all row offsets.
    for (i = 0; i < height; i++)
    {
        ylookup1[i] = vid.screens[0] + (i + viewwindowy) * vid.width * bytesperpixel;
    }
}

//
//  Window border and background textures
//
Material *window_border[8];
Material *window_background; // used to fill the space around the viewport

void R_InitViewBorder()
{
    CONS_Printf("R_InitViewBorder: start\n");

    // Try to load textures but handle failures gracefully
    const char *Doom_borders[] = {
        "BRDR_T", "BRDR_B", "BRDR_L", "BRDR_R", "BRDR_TL", "BRDR_TR", "BRDR_BL", "BRDR_BR"};
    const char *Raven_borders[] = {
        "BORDT", "BORDB", "BORDL", "BORDR", "BORDTL", "BORDTR", "BORDBL", "BORDBR"};
    const char **bname;
    if (game.mode < gm_heretic)
        bname = Doom_borders;
    else
        bname = Raven_borders;

    for (int i = 0; i < 8; i++)
        window_border[i] = materials.Get(bname[i]);

    // choose and cache the default bg texture
    switch (game.mode)
    {
        case gm_doom2:
            // DOOM II border patch, original was GRNROCK
            window_background = materials.Get("GRNROCK", TEX_floor);
            break;
        case gm_heretic:
            if (fc.FindNumForName("e2m1") == -1)
                window_background = materials.Get("FLOOR04", TEX_floor);
            else
                window_background = materials.Get("FLAT513", TEX_floor);
            break;
        case gm_hexen:
            window_background = materials.Get("F_022", TEX_floor);
            break;
        default:
            // DOOM border patch.
            window_background = materials.Get("FLOOR7_2", TEX_floor);
    }
    CONS_Printf("R_InitViewBorder: done\n");
}

//
// Fills the back screen with a pattern for variable screen sizes
// Also draws a beveled edge.
//
void R_FillBackScreen()
{
    // HW draws everything directly
    if (rendermode != render_soft)
        return;

    int x, y;
    int step, boff;

    // added:08-01-98:draw pattern around the status bar too (when hires),
    //                 so return only when in full-screen without status bar.
    if ((viewwidth == vid.width) && (viewheight == vid.height))
        return;

    Material *t = window_background;

    // Skip if no background material loaded
    if (!t)
        return;

    for (y = 0; y < vid.height; y += t->worldheight)
        for (x = 0; x < vid.width; x += t->worldwidth)
            t->Draw(x, y, 1);

    // added:08-01-98:dont draw the borders when viewwidth is full vid.width.
    // Split-screen views fill their cells: there is only the pattern beside the status bars.
    if (viewwidth == vid.width || cv_splitscreen.value)
        return;

    if (game.mode >= gm_heretic)
    {
        step = 16;
        boff = 4; // borderoffset
    }
    else
    {
        step = 8;
        boff = 8;
    }

    // A view only a few pixels narrower than the screen (1366 is not a multiple of 8) has no
    // room for the frame: drawing it would write outside the picture.
    if (viewwindowx < boff || viewwindowy < boff)
        return;

    for (x = 0; x < viewwidth; x += step)
        window_border[BRDR_T]->Draw(viewwindowx + x, viewwindowy - boff, 1);

    for (x = 0; x < viewwidth; x += step)
        window_border[BRDR_B]->Draw(viewwindowx + x, viewwindowy + viewheight, 1);

    for (y = 0; y < viewheight; y += step)
        window_border[BRDR_L]->Draw(viewwindowx - boff, viewwindowy + y, 1);

    for (y = 0; y < viewheight; y += step)
        window_border[BRDR_R]->Draw(viewwindowx + viewwidth, viewwindowy + y, 1);

    // Draw beveled corners.
    window_border[BRDR_TL]->Draw(viewwindowx - boff, viewwindowy - boff, 1);
    window_border[BRDR_TR]->Draw(viewwindowx + viewwidth, viewwindowy - boff, 1);
    window_border[BRDR_BL]->Draw(viewwindowx - boff, viewwindowy + viewheight, 1);
    window_border[BRDR_BR]->Draw(viewwindowx + viewwidth, viewwindowy + viewheight, 1);
}

//
// Blit part of back buffer to visible screen
//
void R_VideoErase(unsigned ofs, int count)
{
    // LFB copy.
    // This might not be a good idea if memcpy
    //  is not optiomal, e.g. byte by byte on
    //  a 32bit CPU, as GNU GCC/Linux libc did
    //  at one point.
    const int bpp = vid.BytesPerPixel > 1 ? 2 : 1; // ofs and count are in pixels
    const size_t screen_bytes = size_t(vid.height) * size_t(vid.rowbytes);
    const size_t start = size_t(ofs) * size_t(bpp);
    if (start > screen_bytes)
        std::abort();
    safe::copy(vid.screens[0] + start, screen_bytes - start, vid.screens[1] + start, screen_bytes - start,
               size_t(count) * size_t(bpp));
}

//
// Split screen: the pattern under one view, where its status bar goes.
//
void R_DrawSplitBarBack(const SplitCell &c)
{
    for (int y = c.y + viewheight; y < c.y + c.h; y++)
        R_VideoErase(y * vid.width + c.x, c.w);
}

//
// Blits the view border from backbuffer to visible screen.
//
void R_DrawViewBorder()
{
    if (rendermode == render_opengl)
    {
        OGLRenderer::DrawViewBorder();
        return;
    }

    if (viewwidth == vid.width || cv_splitscreen.value)
        return;

    R_VideoErase(0, (vid.height - hud.stbarheight) * vid.width);
    /*
    int top  = (vid.height -hud.stbarheight -viewheight) >> 1;
    int side = (vid.width - viewwidth) >> 1;

    // copy top and one line of left side
    R_VideoErase(0, top*vid.width + side);

    // copy one line of right side and bottom
    int ofs = (viewheight + top)*vid.width - side;
    R_VideoErase(ofs, top*vid.width + side);

    // copy sides using wraparound
    ofs = top*vid.width + vid.width-side;
    side <<= 1;

    //added:05-02-98:simpler using our new VID_Blit routine
    VID_BlitLinearScreen(vid.screens[1]+ofs, vid.screens[0]+ofs,
                 side, viewheight-1, vid.width, vid.width);
    */
}

//--------------------------------------------------------------------------
//                        SCREEN WIPE EFFECTS
//--------------------------------------------------------------------------

CV_PossibleValue_t screenslink_cons_t[] = {{0, "none"}, {1, "color"}, {2, "melt"}, {0, NULL}};
consvar_t cv_screenslink = {"screenlink", "2", CV_SAVE, screenslink_cons_t};

struct wipe_t
{
    void (*init)(int width, int height);
    bool (*perform)(int width, int height, int ticks);
    void (*exit)();
};

static byte *wipe_scr_start = NULL;
static byte *wipe_scr_end = NULL;
static byte *wipe_scr = NULL;

static void wipe_initColorXForm(int width, int height)
{
    const size_t wipe_bytes = (size_t)width * height * vid.BytesPerPixel;
    safe::copy(wipe_scr, wipe_bytes, wipe_scr_start, wipe_bytes, wipe_bytes);
}

// BP:the original one, work only in hicolor
/*
int wipe_doColorXForm(int width, int height, int ticks)
{
  int newval;

  bool changed = false;
  byte *w = wipe_scr;
  byte *e = wipe_scr_end;

  while (w != wipe_scr + width*height)
    {
      if (*w != *e)
    {
      if (*w > *e)
        {
          newval = *w - ticks;
          if (newval < *e)
        *w = *e;
          else
        *w = newval;
          changed = true;
        }
      else if (*w < *e)
        {
          newval = *w + ticks;
          if (newval > *e)
        *w = *e;
          else
        *w = newval;
          changed = true;
        }
    }
      w++;
      e++;
    }

  return !changed;
}
*/

static bool wipe_doColorXForm(int width, int height, int ticks)
{
    static int slowdown = 0;

    byte newval;
    bool changed = false;

    while (ticks--)
    {
        // slowdown
        if (slowdown++)
        {
            slowdown = 0;
            return false;
        }

        byte *w = wipe_scr;
        byte *e = wipe_scr_end;

        while (w != wipe_scr + width * height)
        {
            if (*w != *e)
            {
                if ((newval = transtables[tr_transmor - 1][(*e << 8) + *w]) == *w)
                    if ((newval = transtables[tr_transmed - 1][(*e << 8) + *w]) == *w)
                        if ((newval = transtables[tr_transmor - 1][(*w << 8) + *e]) == *w)
                            newval = *e;
                *w = newval;
                changed = true;
            }
            w++;
            e++;
        }
    }

    return !changed;
}

static void wipe_exitColorXForm()
{
}

// transposes an array
// width/height are element counts; keep them size_t so the index and size
// arithmetic below cannot overflow int for large screens.
static void wipe_shittyColMajorXform(short *array, size_t width, size_t height)
{
    short *dest = static_cast<short *>(Z_Malloc(width * height * sizeof(short), PU_STATIC, 0));

    for (size_t y = 0; y < height; y++)
        for (size_t x = 0; x < width; x++)
            dest[x * height + y] = array[y * width + x];

    const size_t xform_bytes = width * height * sizeof(short);
    safe::copy(array, xform_bytes, dest, xform_bytes, xform_bytes);

    Z_Free(dest);
}

static int *column_y = NULL; // the y coordinate of the melt for each column

static void wipe_initMelt(int width, int height)
{
    // copy start screen to main screen
    const size_t wipe_bytes = (size_t)width * height * vid.BytesPerPixel;
    safe::copy(wipe_scr, wipe_bytes, wipe_scr_start, wipe_bytes, wipe_bytes);

    // makes this wipe faster (in theory)
    // to have stuff in column-major format
    // Widen before multiplying: width and BytesPerPixel are both int, so the
    // product would otherwise be computed in int and could overflow.
    const size_t shorts_per_row = (size_t)width * (size_t)vid.BytesPerPixel / sizeof(short);
    wipe_shittyColMajorXform((short *)wipe_scr_start, shorts_per_row, (size_t)height);
    wipe_shittyColMajorXform((short *)wipe_scr_end, shorts_per_row, (size_t)height);

    // setup initial column positions
    // (y<0 => not ready to scroll yet)
    column_y = static_cast<int *>(Z_Malloc((size_t)width * sizeof(int), PU_STATIC, 0));
    column_y[0] = -(M_Random() % 16);
    for (int i = 1; i < width; i++)
    {
        int r = (M_Random() % 3) - 1;
        column_y[i] = column_y[i - 1] + r;
        if (column_y[i] > 0)
            column_y[i] = 0;
        else if (column_y[i] == -16)
            column_y[i] = -15;
    }
    // dup for normal speed in high res
    for (int i = 0; i < width; i++)
        column_y[i] *= vid.dupy;
}

static bool wipe_doMelt(int width, int height, int ticks)
{
    bool done = true;

    width = (width * vid.BytesPerPixel) / sizeof(short);

    while (ticks--)
    {
        for (int i = 0; i < width; i++)
        {
            if (column_y[i] < 0)
            {
                column_y[i]++;
                done = false;
            }
            else if (column_y[i] < height)
            {
                int dy = (column_y[i] < 16) ? column_y[i] + 1 : 8;
                dy *= vid.dupy;
                if (column_y[i] + dy >= height)
                    dy = height - column_y[i];

                short *s = reinterpret_cast<short *>(wipe_scr_end) + i * height + column_y[i];
                short *d = reinterpret_cast<short *>(wipe_scr) + column_y[i] * width + i;

                int idx = 0;
                for (int j = dy; j; j--)
                {
                    d[idx] = *(s++);
                    idx += width;
                }
                column_y[i] += dy;
                s = reinterpret_cast<short *>(wipe_scr_start) + i * height;
                d = reinterpret_cast<short *>(wipe_scr) + column_y[i] * width + i;
                idx = 0;
                for (int j = height - column_y[i]; j; j--)
                {
                    d[idx] = *(s++);
                    idx += width;
                }
                done = false;
            }
        }
    }

    return done;
}

static void wipe_exitMelt()
{
    Z_Free(column_y);
    column_y = NULL;
}

static wipe_t wipes[] = {{wipe_initColorXForm, wipe_doColorXForm, wipe_exitColorXForm},
                         {wipe_initMelt, wipe_doMelt, wipe_exitMelt}};

static byte *ReadScreen()
{
    byte *temp = static_cast<byte *>(calloc((size_t)vid.height * vid.rowbytes, 1));
    if (temp)
    {
        const size_t screen_bytes = (size_t)vid.height * vid.rowbytes;
        safe::copy(temp, screen_bytes, vid.screens[0], screen_bytes, screen_bytes);
    }

    return temp; // no memory
}

// save the 'before' screen of the wipe (the one that melts down)
// picture: in OpenGL, only what was beside the modern title menu
bool wipe_StartScreen(bool picture)
{
    if (cv_screenslink.value == 0)
        return false; // no wipes required
    if (rendermode == render_opengl)
        return canvas::StartWipe(picture);

    return (wipe_scr_start = ReadScreen());
}

// save the 'after' screen of the wipe (the one that show behind the melt)
bool wipe_EndScreen()
{
    if (rendermode == render_opengl)
    {
        canvas::EndWipe();
        return true;
    }
    wipe_scr_end = ReadScreen();
    if (wipe_scr_end)
    {
        // initialize the wipe algorithm
        wipe_scr = vid.screens[0];
        wipes[cv_screenslink.value - 1].init(vid.width, vid.height);
        return true;
    }

    free(wipe_scr_start); // no memory, no wipe
    wipe_scr_start = NULL;
    return false;
}

// perform the wipe
bool wipe_ScreenWipe(int ticks)
{
    if (rendermode == render_opengl)
        return canvas::Wipe(ticks, cv_screenslink.value == 2);

    int i = cv_screenslink.value - 1;

    // do a piece of wipe-in
    if (ticks < 0 || wipes[i].perform(vid.width, vid.height, ticks))
    {
        // finish the wipe
        wipes[i].exit();
        free(wipe_scr_start);
        free(wipe_scr_end);
        wipe_scr_start = wipe_scr_end = wipe_scr = NULL;
        return true;
    }

    return false;
}

// -----------------------
// Software renderer profiling
// -----------------------
#include "command.h"

struct sw_profiler_t sw_profiler;

static void Command_SWDrawStats_f();

void R_ResetSWProfiler()
{
    static bool commands_registered = false;
    if (!commands_registered)
    {
        COM.AddCommand("sw_drawstats", Command_SWDrawStats_f);
        commands_registered = true;
    }

    sw_profiler.wall_columns = 0;
    sw_profiler.masked_columns = 0;
    sw_profiler.spans = 0;
    sw_profiler.getcolumn_calls = 0;
    sw_profiler.masked_seg_calls = 0;
}

static void Command_SWDrawStats_f()
{
    CONS_Printf("SW Draw Stats this frame:\n");
    CONS_Printf("  Wall columns:    %d\n", sw_profiler.wall_columns);
    CONS_Printf("  Masked columns:  %d\n", sw_profiler.masked_columns);
    CONS_Printf("  Spans:           %d\n", sw_profiler.spans);
    CONS_Printf("  GetColumn calls: %d\n", sw_profiler.getcolumn_calls);
    CONS_Printf("  Masked segs:    %d\n", sw_profiler.masked_seg_calls);
}

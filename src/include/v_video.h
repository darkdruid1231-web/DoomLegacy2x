// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: v_video.h 527 2008-01-27 02:25:14Z smite-meister $
//
// Copyright (C) 1993-1996 by id Software, Inc.
// Copyright (C) 1998-2006 by DooM Legacy Team.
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
/// \brief Texture blitting, blitting rectangles between buffers. Font system.

#ifndef v_video_h
#define v_video_h 1

#include "doomdef.h"
#include "doomtype.h"
#include "m_fixed.h"
#include <stddef.h>
#include <vector>

/// flags for drawing Textures
enum texture_draw_e
{
    V_SLOC = 0x10000,      // scale starting location
    V_SSIZE = 0x20000,     // scale size
    V_FLIPX = 0x40000,     // mirror the patch in the vertical direction
    V_MAP = 0x80000,       // use a colormap
    V_WHITEMAP = 0x100000, // white colormap (for V_DrawString)
    V_TL = 0x200000,       // translucency using transmaps

    V_SCALE = V_SLOC | V_SSIZE,

    V_FLAGMASK = 0xFFFF0000,
    V_SCREENMASK = 0xF
};

/// Software renderer: shrink 2D drawing into one split-screen view (splitlayout.h) until reset.
void V_SetSplitHud(int players, int view);
void V_ResetSplitHud();
/// Until V_EndTextBox, graphics drawn without flags are placed at (x, y) screen pixels plus
/// scale times their own position, and are scale times their own size.  Used for text whose
/// size depends on the room it has rather than on the screen's.
void V_BeginTextBox(float scale, float x, float y);
void V_EndTextBox(int view);
/// Give one split-screen view the colours of PLAYPAL palette number \p palette.
void V_TintView(int players, int view, int palette);
/// Fill a box given in screen pixels with one colour.
void V_FillScreenBox(int x, int y, int w, int h, unsigned char r, unsigned char g, unsigned char b);
/// Separate the split-screen views with lines.
void V_DrawSplitFrame(int players);

/// \brief ABC for fonts
class font_t
{
#define TABWIDTH 32.0

  public:
    float lineskip, advance; ///< Basically world dimensions of the character '0' in the font.

  public:
    virtual ~font_t();

    /// Draw a single UCS-4 character, return width.
    virtual float DrawCharacter(float x, float y, int c, int flags) = 0;
    /// Draw an unkerned UTF-8 string, return string width.
    float DrawString(float x, float y, const char *str, int flags);

    /// Returns the width of the unkerned UTF-8 string in world units.
    virtual float StringWidth(const char *str) = 0;
    /// Returns the width of the first n characters of the unkerned UTF-8 string in world units.
    virtual float StringWidth(const char *str, int n) = 0;

    /// Returns the lineskip of the font in world units.
    inline float Height() const
    {
        return lineskip;
    }
    /// Returns the advance of the font in world units.
    inline float Width() const
    {
        return advance;
    }

    /// Advanced composition is available (kerning etc.).
    virtual bool CanCompose() const
    {
        return false;
    }
    /// Renders the UFT-8 string using kerning into a Material.
    virtual class Material *ComposeString(const char *str)
    {
        return NULL;
    }

    /// Initialize the font system.
    static void Init();

    /// Get the TrueType console font (or NULL if not available).
    static font_t *GetConsoleFont();

    /// Menu text: the TrueType font, or hud_font if that could not be loaded.  Heretic and Hexen
    /// keep hud_font: the TrueType glyphs are coloured by Doom palette numbers.
    static font_t *GetMenuFont();

    /// The TrueType font at the size of the game's large lettering (level names, "Finished"),
    /// edged as the menu text is and placed by the top of its capitals.  NULL where
    /// GetMenuFont() is not the TrueType font.
    static font_t *GetTitleFont();
    /// The digits that go with it.
    static font_t *GetNumberFont();
};

extern font_t *hud_font;
extern font_t *big_font;

/// color translation
extern byte translationtables[MAXSKINCOLORS][256];
/// How a player's sprite is recolored, or NULL.  Hexen's classes have their color in different
/// shades, and none of them is green to begin with: \p original leaves the first color as it is.
/// \p sprite is what the player looks like, for those who are no human (R_SpeciesTranslation).
const byte *R_PlayerTranslation(int color, int pclass, bool original, const char *sprite = NULL);
/// Monsters have no green to recolor: another part of each takes the player's color.  NULL if
/// \p sprite is none of them; the first color leaves a monster as it is.
const byte *R_SpeciesTranslation(int color, const char *sprite);
bool R_IsSpecies(const char *sprite);
extern byte *current_colormap; // for applying colormaps to Drawn Textures

void VID_BlitLinearScreen(
    byte *srcptr, byte *destptr, int width, int height, int srcrowbytes, int destrowbytes);

void V_CopyRect(float srcx,
                float srcy,
                int srcscrn,
                float width,
                float height,
                float destx,
                float desty,
                int destscrn);

// Draw a linear block of pixels into the view buffer.
void V_DrawBlock(int x, int y, int scrn, int width, int height, byte *src);
// Reads a linear block of pixels into the view buffer.
void V_GetBlock(int x, int y, int scrn, int width, int height, byte *dest);

// added:05-02-98: fill a box with a single color
void V_DrawFill(int x, int y, int w, int h, int c);

// added:10-02-98: fade down the screen buffer before drawing the menu over
extern struct consvar_t cv_darkback; ///< how dark the screen is behind a menu
void V_DrawFadeScreen();

/// FraggleScript setfade(): a translucent colour laid over the whole view (1x fs_fadecolor/alpha).
/// color is 0xRRGGBB, alpha 0..255 (0 = off). Reset at the end of every level.
extern unsigned fs_fadecolor;
extern int fs_fadealpha;
void V_DrawFSFade();
// added:20-03-98: test console
void V_DrawFadeConsBack(float x1, float y1, float x2, float y2);

// Switch to/from full-screen 2D OGL mode (no HUD aspect-ratio pillarboxing) for console.
void V_SetupConsoleDraw();

/// Until V_EndWideBar, scaled graphics fill the width of the screen: \p left, in 320-wide
/// coordinates, is drawn at its left edge and left + 320 at its right one.
void V_BeginWideBar(float left);
void V_EndWideBar();
void V_RestoreHUDDraw();

/// Draw Doom HUD art at \p sx by \p sy screen pixels, shifted by (\p ofsx, \p ofsy).
/// Software swaps vid.dupx/dupy for the call; OpenGL draws in screen pixels.
void V_BeginUIScale(int sx, int sy, int ofsx, int ofsy);
void V_EndUIScale();
bool V_UIScaleOn();
int V_UIScaleX();
int V_UIScaleY();
int V_UIOfsX();
int V_UIOfsY();

// added:12-02-98:
void V_DrawTiltView(byte *viewbuffer);

// added:05-04-98: test persp. correction !!
void V_DrawPerspView(byte *viewbuffer, int aiming);

/// Draw the columns of a Doom patch (patch_t, `len` bytes) into the destination rectangle
/// [dest_tl, dest_tr) x [dest_tl, dest_bl) of the framebuffer.  col/row are the starting
/// position in texels, colfrac/rowfrac the texels per destination pixel.  Never reads outside
/// the patch.
void DrawPatchData(const byte *patch, size_t len, byte *dest_tl, byte *dest_tr, byte *dest_bl,
                   fixed_t col, fixed_t row, fixed_t colfrac, fixed_t rowfrac, int flags);

#endif

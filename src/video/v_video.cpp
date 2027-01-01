// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: v_video.cpp 520 2008-01-07 01:37:12Z smite-meister $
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
/// \brief Texture blitting, blitting rectangles between buffers.

#include "safe/gl.h"

#include <ctype.h>

#include "command.h"
#include "console.h"
#include "doomdef.h"

#include "r_data.h"
#include "r_draw.h"

#include "screen.h"
#include "v_video.h"
#include "splitlayout.h"
#include "w_wad.h"

#include "i_video.h"
#include "z_zone.h"

#include "hardware/oglrenderer.hpp"

using namespace std;

#include "swpixel.h"
#include "darkback.h"

byte *current_colormap; // for applying colormaps to Drawn Textures

//=================================================================
//                    2D Drawing of Textures
//=================================================================

static SplitCell split_cell;
static int split_shrink = 1; // 1: drawing on the whole screen

void V_SetSplitHud(int players, int view)
{
    split_cell = SplitViewCell(players, view, vid.width, vid.height);
    split_shrink = SplitShrink(players);
}

void V_ResetSplitHud()
{
    split_shrink = 1;
}

static bool wide_bar = false; // see V_BeginWideBar
static float wide_left = 0;


static float ScaledX(float x)
{
    if (vid.ui_scale_on)
        return vid.ui_ofsx + x * vid.ui_sx;
    return wide_bar ? (x - wide_left) * vid.fdupx : x * vid.dupx;
}

static float ScaledY(float y)
{
    if (vid.ui_scale_on)
        return vid.ui_ofsy + y * vid.ui_sy;
    return y * vid.dupy;
}

static float ScaledWidth(float w)
{
    if (vid.ui_scale_on)
        return w * vid.ui_sx;
    return w * (wide_bar ? vid.fdupx : vid.dupx);
}

static float ScaledHeight(float h)
{
    if (vid.ui_scale_on)
        return h * vid.ui_sy;
    return h * vid.dupy;
}

static float box_scale = 0; // 0: no text box
static float box_x, box_y;

void V_BeginTextBox(float scale, float x, float y)
{
    box_scale = scale;
    box_x = x;
    box_y = y;
    if (rendermode == render_opengl)
    {
        oglrenderer->SetFullScreenViewport();
        oglrenderer->Setup2DMode_Full(); // screen pixels, no HUD pillarboxing
    }
}

void V_EndTextBox(int view)
{
    box_scale = 0;
    if (rendermode == render_opengl)
    {
        oglrenderer->SetViewport(view);
        oglrenderer->Setup2DMode();
    }
}

/// Fill a box given in screen pixels with one colour.
void V_FillScreenBox(int x, int y, int w, int h, byte r, byte g, byte b)
{
    if (rendermode == render_opengl)
    {
        safe::Enable(GL_SCISSOR_TEST);
        safe::Scissor(x, vid.height - y - h, w, h);
        safe::ClearColor(r / 255.0f, g / 255.0f, b / 255.0f, 1.0f);
        safe::Clear(GL_COLOR_BUFFER_BIT);
        safe::ClearColor(0, 0, 0, 1.0f);
        safe::Disable(GL_SCISSOR_TEST);
        return;
    }

    byte colour = NearestColor(r, g, b);
    byte *dest = swpixel::At(0, x, y);
    for (; h > 0; h--, dest += swpixel::RowBytes())
        swpixel::Fill(dest, w, colour);
}

void V_TintView(int players, int view, int palette)
{
    SplitCell c = SplitViewCell(players, view, vid.width, vid.height);
    const RGB_t *tinted = &vid.palette[palette * 256];

    if (rendermode == render_soft && swpixel::Bpp() == 1)
    {
        byte map[256]{};
        for (int i = 0; i < 256; i++)
            map[i] = NearestColor(tinted[i].r, tinted[i].g, tinted[i].b);

        byte *row = swpixel::At(0, c.x, c.y);
        for (int y = 0; y < c.h; y++, row += swpixel::RowBytes())
            for (int x = 0; x < c.w; x++)
                row[x] = map[row[x]];
        return;
    }

    // Other modes blend a colour over the view.  The tinted palette is (1 - a) * colour + a * tint;
    // black and white in it give a and the tint.
    const RGB_t &black = tinted[NearestColor(0, 0, 0)];
    const RGB_t &white = tinted[NearestColor(255, 255, 255)];
    float a = 1.0f - ((white.r - black.r) + (white.g - black.g) + (white.b - black.b)) / 765.0f;
    a = max(0.0f, min(a, 1.0f));
    if (a <= 0)
        return;
    float tint[3] = {min(black.r / a, 255.0f), min(black.g / a, 255.0f), min(black.b / a, 255.0f)};

    if (rendermode == render_opengl)
    {
        safe::PushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT);
        safe::Disable(GL_TEXTURE_2D);
        safe::Disable(GL_DEPTH_TEST);
        safe::Disable(GL_ALPHA_TEST);
        safe::Disable(GL_CULL_FACE);
        safe::Enable(GL_BLEND);
        safe::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        safe::Color4f(tint[0] / 255, tint[1] / 255, tint[2] / 255, a);
        safe::MatrixMode(GL_PROJECTION);
        safe::PushMatrix();
        safe::LoadIdentity();
        safe::MatrixMode(GL_MODELVIEW);
        safe::PushMatrix();
        safe::LoadIdentity();
        safe::Rectf(-1, -1, 1, 1); // the whole viewport, which is this view
        safe::PopMatrix();
        safe::MatrixMode(GL_PROJECTION);
        safe::PopMatrix();
        safe::MatrixMode(GL_MODELVIEW);
        safe::PopAttrib();
        return;
    }

    short *row = reinterpret_cast<short *>(swpixel::At(0, c.x, c.y));
    for (int y = 0; y < c.h; y++, row += vid.width)
        for (int x = 0; x < c.w; x++)
        {
            int out = 0;
            for (int k = 0; k < 3; k++)
            {
                int shift = 10 - 5 * k;
                int v = ((row[x] >> shift) & 31) * (1 - a) + tint[k] / 8 * a;
                out |= min(v, 31) << shift;
            }
            row[x] = short(out);
        }
}

void V_DrawSplitFrame(int players)
{
    int cols = 0, rows = 0;
    SplitGrid(players, cols, rows);
    int cw = vid.width / cols, ch = vid.height / rows;

    // a silver line between the views
    int t = max(2, vid.height / 240);
    for (int i = 1; i < cols; i++)
        V_FillScreenBox(i * cw - t / 2, 0, t, vid.height, 168, 168, 176);
    for (int i = 1; i < rows; i++)
        V_FillScreenBox(0, i * ch - t / 2, vid.width, t, 168, 168, 176);
}

void Material::Draw(float x, float y, int scrn)
{
    if (box_scale > 0)
    {
        DrawStretched(box_x + (x - leftoffs) * box_scale, box_y + (y - topoffs) * box_scale,
                      worldwidth * box_scale, worldheight * box_scale,
                      (scrn & V_MAP) ? current_colormap : NULL);
        return;
    }

    if (rendermode == render_opengl)
    {
        if (oglrenderer && oglrenderer->ReadyToDraw())
        {
            // OpenGL cannot remap while it draws: it needs the remapped picture
            Material *m = (scrn & V_MAP) && current_colormap
                              ? R_TranslatedMaterial(this, current_colormap)
                              : this;
            if (vid.ui_scale_on && (scrn & V_SLOC) && (scrn & V_SSIZE))
            {
                DrawStretched(vid.ui_ofsx + (x - leftoffs) * vid.ui_sx, vid.ui_ofsy + (y - topoffs) * vid.ui_sy,
                              worldwidth * vid.ui_sx, worldheight * vid.ui_sy,
                              (scrn & V_MAP) ? current_colormap : NULL);
                return;
            }
            oglrenderer->Draw2DGraphic_Doom(x, y, m, scrn & V_FLAGMASK);
        }
        return;
    }

    int flags = scrn & V_FLAGMASK;
    scrn &= V_SCREENMASK;
    const int bpp = swpixel::Bpp(), rb = swpixel::RowBytes();
    byte *dest_tl = vid.screens[scrn] + size_t(vid.scaledofs) * bpp; // destination top left in LFB

    // location scaling
    if (flags & V_SLOC)
    {
        x = ScaledX(x);
        y = ScaledY(y);
    }

    // size scaling
    fixed_t colfrac = tex[0].xscale;
    fixed_t rowfrac = tex[0].yscale;

    // clipping to LFB
    int x2, y2; // clipped past-the-end coords of the lower right corner in LFB

    float scalex = flags & V_SSIZE ? ScaledWidth(1) : 1;
    float scaley = flags & V_SSIZE ? (vid.ui_scale_on ? vid.ui_sy : vid.dupy) : 1;
    if (split_shrink > 1)
    {
        SplitMapPoint(split_cell, split_shrink, vid.width, vid.height, x, y);
        scalex /= split_shrink;
        scaley /= split_shrink;
    }

    x -= leftoffs * scalex;
    y -= topoffs * scaley;
    x2 = min(int(x + worldwidth * scalex), vid.width);
    y2 = min(int(y + worldheight * scaley), vid.height);
    colfrac /= scalex;
    rowfrac /= scaley;

    // clipped upper left corner
    int x1 = max(int(x), 0);
    int y1 = max(int(y), 0);

#ifdef RANGECHECK
    if (y < 0 || y2 > vid.height)
    {
        fprintf(stderr, "Patch at (%f,%f) exceeds LFB.\n", x, y);
        // No I_Error abort - what is up with TNT.WAD?
        return;
    }
#endif

    if (x1 >= x2 || y1 >= y2)
        return;

    // limits in LFB
    dest_tl += y1 * rb + x1 * bpp;               // top left
    byte *dest_tr = dest_tl + (x2 - x1) * bpp;   // top right, past-the-end
    byte *dest_bl = dest_tl + (y2 - y1) * rb;    // bottom left, past-the-end

    // starting location in texture space
    fixed_t col;
    if (flags & V_FLIPX)
    {
        col = (x2 - x - 1) * colfrac; // a little back from right edge
        colfrac = -colfrac;           // reverse stride
    }
    else
    {
        col = (x1 - x) * colfrac;
    }

    fixed_t row = (y1 - y) * rowfrac;

    tex[0].t->Draw(dest_tl, dest_tr, dest_bl, col, row, colfrac, rowfrac, flags);
}

void PatchTexture::Draw(byte *dest_tl,
                        byte *dest_tr,
                        byte *dest_bl,
                        fixed_t col,
                        fixed_t row,
                        fixed_t colfrac,
                        fixed_t rowfrac,
                        int flags)
{
    // Lazy-load patch pixel data if not already loaded.
    // patch_data stays NULL until GeneratePatch() is called, matching
    // the pattern used by GetData() and GetMaskedColumn().
    if (!patch_data)
    {
        GeneratePatch();
        if (!patch_data)  // still NULL after GeneratePatch? then lump is bad
            return;
    }

    DrawPatchData(patch_data, size_t(fc.LumpLength(lump)), dest_tl, dest_tr, dest_bl, col, row, colfrac,
                  rowfrac, flags);
}

void DrawPatchData(const byte *patch, size_t len, byte *dest_tl, byte *dest_tr, byte *dest_bl,
                   fixed_t col, fixed_t row, fixed_t colfrac, fixed_t rowfrac, int flags)
{
    if (!patch || len < sizeof(patch_t) || vid.width <= 0 || rowfrac <= fixed_t(0))
        return;

    const patch_t *p = reinterpret_cast<const patch_t *>(patch);
    const int patchwidth = p->width;
    if (len < sizeof(patch_t) + size_t(patchwidth) * 4)
        return;

    const int bpp = swpixel::Bpp(), rb = swpixel::RowBytes();

    // destination rows available in this draw call
    const int dest_rows = int((dest_bl - dest_tl) / rb);
    if (dest_rows <= 0)
        return;

    const byte *end = patch + len;

    for (; dest_tl < dest_tr; col += colfrac, dest_tl += bpp)
    {
        int c = col.floor();
        if (c < 0 || c >= patchwidth)
            continue; // rounding at the edges of a scaled draw

        // a column starts at columnofs[c] and is a list of posts ended by 0xff
        size_t ofs = p->columnofs[c];
        if (ofs >= len)
            continue;
        const post_t *post = reinterpret_cast<const post_t *>(patch + ofs);

        while (reinterpret_cast<const byte *>(post) + 1 <= end && post->topdelta != 0xff)
        {
            // a post is topdelta, length, pad, length pixels, pad
            if (reinterpret_cast<const byte *>(post) + 3 + post->length > end)
                break;

            const int top = post->topdelta;
            const int bottom = top + post->length; // one past the last texel row

            // destination rows whose sampling position row + k*rowfrac falls inside the post
            fixed_t pos = row;
            byte *dest = dest_tl;
            for (int k = 0; k < dest_rows; k++, pos += rowfrac, dest += rb)
            {
                int sr = pos.floor();
                if (sr < top)
                    continue;
                if (sr >= bottom)
                    break; // rows only increase

                byte pixel = post->data[sr - top];

                // the compiler is supposed to optimize the ifs out of the loop
                if (flags & V_MAP)
                    pixel = current_colormap[pixel];

                if (flags & V_TL)
                    swpixel::PutTranslucent(dest, pixel);
                else
                    swpixel::Put(dest, pixel);
            }
            post = reinterpret_cast<const post_t *>(&post->data[post->length + 1]); // next post
        }
    }
}

void LumpTexture::Draw(byte *dest_tl,
                       byte *dest_tr,
                       byte *dest_bl,
                       fixed_t col,
                       fixed_t startrow,
                       fixed_t colfrac,
                       fixed_t rowfrac,
                       int flags)
{
    byte *base = GetData(); // in col-major order!
    const int bpp = swpixel::Bpp(), rb = swpixel::RowBytes();

    for (; dest_tl < dest_tr; col += colfrac, dest_tl += bpp, dest_bl += bpp)
    {
        byte *source = base + height * col.floor();

        fixed_t row = startrow;
        for (byte *dest = dest_tl; dest < dest_bl; row += rowfrac, dest += rb)
        {
            byte pixel = source[row.floor()];

            // the compiler is supposed to optimize the ifs out of the loop
            if (flags & V_MAP)
                pixel = current_colormap[pixel];

            if (flags & V_TL)
                swpixel::PutTranslucent(dest, pixel);
            else
                swpixel::Put(dest, pixel);
        }
    }
}

// Draw the material stretched to fill exactly the given screen pixel rectangle.
// OGL: maps to a normalized [0,1] quad. SW: computes colfrac/rowfrac to cover the
// full image across w x h pixels regardless of the image's native dimensions.
void Material::DrawStretched(float x, float y, float w, float h, const byte *map)
{
    if (rendermode == render_opengl && oglrenderer && oglrenderer->ReadyToDraw())
    {
        float l      = x / vid.width;
        float r      = (x + w) / vid.width;
        float gl_top = 1.0f - y / vid.height;
        float gl_bot = 1.0f - (y + h) / vid.height;
        oglrenderer->Draw2DGraphic(l, gl_bot, r, gl_top, map ? R_TranslatedMaterial(this, map) : this);
        return;
    }
    // Fall through to SW path when OGL is not ready (e.g. loading screen).

    // SW: stretch the full image to exactly w x h screen pixels.
    TextureRef &tr = tex[0];
    int ix = (int)x;
    int iy = (int)y;
    int x2 = min(ix + (int)w, vid.width);
    int y2 = min(iy + (int)h, vid.height);
    if (x2 <= ix || y2 <= iy)
        return;

    // Advance one full image across the draw rectangle.
    fixed_t colfrac = (float)tr.t->width  / (float)(x2 - ix);
    fixed_t rowfrac = (float)tr.t->height / (float)(y2 - iy);

    byte *dest_tl = swpixel::At(0, ix, iy);
    byte *dest_tr = dest_tl + (x2 - ix) * swpixel::Bpp();
    byte *dest_bl = dest_tl + (y2 - iy) * swpixel::RowBytes();

    byte *const before = current_colormap;
    if (map)
        current_colormap = const_cast<byte *>(map);
    tr.t->Draw(dest_tl, dest_tr, dest_bl, fixed_t(0), fixed_t(0), colfrac, rowfrac, map ? V_MAP : 0);
    current_colormap = before;
}

// Draw the top draw_h rows of the image as if it were full_h pixels tall (no stretch).
// The image is placed at (x,y) and scaled to w x full_h, but only the top draw_h rows
// are visible — like sliding a curtain down over a fixed background.
// OGL: draws the full-height quad and uses GL_SCISSOR_TEST to clip the bottom.
// SW: advances rowfrac over full_h rows but writes only draw_h destination rows.
void Material::DrawStretchedTop(float x, float y, float w, float draw_h, float full_h)
{
    if (draw_h <= 0.0f || full_h <= 0.0f)
        return;
    if (draw_h >= full_h)
    {
        DrawStretched(x, y, w, full_h);
        return;
    }

    if (rendermode == render_opengl && oglrenderer && oglrenderer->ReadyToDraw())
    {
        float l      = x / vid.width;
        float r      = (x + w) / vid.width;
        float gl_top = 1.0f - y / vid.height;
        float gl_bot = 1.0f - (y + full_h) / vid.height; // full-height quad bottom

        // Scissor clips output to the top draw_h rows of the screen slot.
        safe::Enable(GL_SCISSOR_TEST);
        safe::Scissor(0, (int)(vid.height - (y + draw_h)), (int)vid.width, (int)draw_h);
        oglrenderer->Draw2DGraphic(l, gl_bot, r, gl_top, this);
        safe::Disable(GL_SCISSOR_TEST);
        return;
    }

    // SW: sample only the top draw_h/full_h fraction of the image.
    TextureRef &tr = tex[0];
    int ix = (int)x;
    int iy = (int)y;
    int x2 = min(ix + (int)w,      vid.width);
    int y2 = min(iy + (int)draw_h, vid.height);
    if (x2 <= ix || y2 <= iy)
        return;

    // colfrac: advance one full image width across w columns.
    fixed_t colfrac = (float)tr.t->width  / (float)(x2 - ix);
    // rowfrac: advance one full image height across full_h rows (not draw_h).
    fixed_t rowfrac = (float)tr.t->height / (float)full_h;

    byte *dest_tl = swpixel::At(0, ix, iy);
    byte *dest_tr = dest_tl + (x2 - ix) * swpixel::Bpp();
    byte *dest_bl = dest_tl + (y2 - iy) * swpixel::RowBytes();

    tr.t->Draw(dest_tl, dest_tr, dest_bl, fixed_t(0), fixed_t(0), colfrac, rowfrac, 0);
}

// Draw the image with its bottom edge at bottom_y, h pixels tall. If bottom_y < h the
// top of the image is above the screen and is clipped (image slides in/out from above).
// OGL: the quad extends above the screen; the clip planes handle it automatically.
// SW: off-screen rows are skipped by offsetting into the source image.
void Material::DrawStretchedBottom(float x, float bottom_y, float w, float h)
{
    if (h <= 0.0f)
        return;

    if (rendermode == render_opengl && oglrenderer && oglrenderer->ReadyToDraw())
    {
        float l      = x / vid.width;
        float r      = (x + w) / vid.width;
        float gl_bot = 1.0f - bottom_y / vid.height;
        float gl_top = 1.0f - (bottom_y - h) / vid.height; // may be > 1.0 when top is off-screen
        oglrenderer->Draw2DGraphic(l, gl_bot, r, gl_top, this);
        return;
    }

    // SW: the image keeps its proportions, covers the whole band (x, bottom_y - h .. bottom_y, w wide)
    // and is centred in it, what sticks out is cut off.  A big picture is first shrunk with area
    // averaging: sampling single pixels of it turns thin lines into a smear.
    TextureRef &tr = tex[0];
    const int iw = tr.t->width, ih = tr.t->height;
    if (iw <= 0 || ih <= 0 || w < 1.0f)
        return;

    const float scale = max(w / iw, h / ih);
    const int dw = max(1, int(iw * scale + 0.5f));
    const int dh = max(1, int(ih * scale + 0.5f));
    const int left = int(x) + (int(w) - dw) / 2;                 // may be negative
    const int top = int(bottom_y - h) + (int(h) - dh) / 2;      // may be negative

    // the part of the band that is on the screen
    const int band_x1 = max(0, int(x)), band_x2 = min(int(x + w), vid.width);
    const int band_y1 = max(0, int(bottom_y - h)), band_y2 = min(int(bottom_y), vid.height);
    if (band_x2 <= band_x1 || band_y2 <= band_y1)
        return;

    if (PNGTexture *png = dynamic_cast<PNGTexture *>(tr.t))
    {
        const byte *src = png->GetFitted(dw, dh);
        if (src)
        {
            for (int sy = band_y1; sy < band_y2; sy++)
            {
                const int iy = sy - top;
                if (iy < 0 || iy >= dh)
                    continue;
                const byte *row = src + size_t(iy) * dw;
                byte *dest = swpixel::At(0, band_x1, sy);
                for (int sx = band_x1; sx < band_x2; sx++, dest += swpixel::Bpp())
                {
                    const int ix = sx - left;
                    if (ix >= 0 && ix < dw)
                        swpixel::Put(dest, row[ix]);
                }
            }
            return;
        }
    }

    // other texture types: the plain stretch
    int ix = (int)x;
    int x2 = min(ix + (int)w, vid.width);
    int img_top = (int)(bottom_y - h);
    int dest_y = max(0, img_top);
    int dest_y2 = min((int)bottom_y, vid.height);
    if (x2 <= ix || dest_y2 <= dest_y)
        return;
    fixed_t colfrac = (float)iw / (float)(x2 - ix);
    fixed_t rowfrac = (float)ih / h;
    fixed_t row_start = (float)(dest_y - img_top) * (float)ih / h;
    byte *dest_tl = swpixel::At(0, ix, dest_y);
    byte *dest_tr = dest_tl + (x2 - ix) * swpixel::Bpp();
    byte *dest_bl = dest_tl + (dest_y2 - dest_y) * swpixel::RowBytes();
    tr.t->Draw(dest_tl, dest_tr, dest_bl, fixed_t(0), row_start, colfrac, rowfrac, 0);
}

void Material::DrawFullscreen()
{
    if (rendermode == render_opengl && oglrenderer && oglrenderer->ReadyToDraw())
    {
        oglrenderer->DrawFullscreenGraphic(this, worldwidth, worldheight);
        return;
    }
    // SW fallback: stretch to fill the framebuffer.
    DrawStretched(0, 0, vid.width, vid.height);
}

void Material::DrawFill(int x, int y, int w, int h)
{
    if (rendermode == render_opengl)
    {
        if (oglrenderer && oglrenderer->ReadyToDraw())
        {
            if (vid.ui_scale_on)
                DrawStretched(ScaledX(x), ScaledY(y), ScaledWidth(w), ScaledHeight(h));
            else
                oglrenderer->Draw2DGraphicFill_Doom(x, y, w, h, this);
        }
        return;
    }

    tex[0].t->DrawFill(x, y, w, h);
}

// Fills a box of pixels using a repeated texture as a pattern,
// scaled to screen size.
void LumpTexture::DrawFill(int x, int y, int w, int h)
{
    byte *flat = GetData(); // in col-major order
    const int bpp = swpixel::Bpp(), rb = swpixel::RowBytes();
    const int sx = vid.ui_scale_on ? vid.ui_sx : vid.dupx;
    const int sy = vid.ui_scale_on ? vid.ui_sy : vid.dupy;
    byte *base_dest = swpixel::At(0, ScaledX(x), ScaledY(y));

    w *= sx;
    h *= sy;

    fixed_t dx = fixed_t(1) / sx;
    fixed_t dy = fixed_t(1) / sy;

    fixed_t xfrac = 0;
    for (int u = 0; u < w; u++, xfrac += dx, base_dest += bpp)
    {
        fixed_t yfrac = 0;
        byte *src = flat + (xfrac.floor() % width) * height;
        byte *dest = base_dest;
        for (int v = 0; v < h; v++, yfrac += dy)
        {
            swpixel::Put(dest, src[yfrac.floor() % height]);
            dest += rb;
        }
    }
}

//=================================================================
//                         Blitting
//=================================================================

/// Copies a rectangular area from one screen buffer to another
void V_CopyRect(float srcx,
                float srcy,
                int srcscrn,
                float width,
                float height,
                float destx,
                float desty,
                int destscrn)
{
    // Only used to restore the status bar from the background; a split-screen view redraws it whole.
    if (split_shrink > 1)
        return;

    // WARNING don't mix
    if ((srcscrn & V_SLOC) || (destscrn & V_SLOC))
    {
        srcx = ScaledX(srcx);
        srcy = ScaledY(srcy);
        width = ScaledWidth(width);
        height = ScaledHeight(height);
        destx = ScaledX(destx);
        desty = ScaledY(desty);
    }
    srcscrn &= 0xffff;
    destscrn &= 0xffff;

#ifdef RANGECHECK
    if (srcx < 0 || srcx + width > vid.width || srcy < 0 || srcy + height > vid.height ||
        destx < 0 || destx + width > vid.width || desty < 0 || desty + height > vid.height ||
        (unsigned)srcscrn > 4 || (unsigned)destscrn > 4)
        I_Error("Bad V_CopyRect %d %d %d %d %d %d %d %d",
                srcx,
                srcy,
                srcscrn,
                width,
                height,
                destx,
                desty,
                destscrn);
#endif

    int sx = int(srcx);
    int sy = int(srcy);
    int dx = int(destx);
    int dy = int(desty);
    int w = wide_bar ? min(int(srcx + width), vid.width) - sx : int(width); // to the last column drawn
    int h = int(height);

    byte *src = swpixel::At(srcscrn, sx, sy);
    byte *dest = swpixel::At(destscrn, dx, dy);
    const int rb = swpixel::RowBytes();

    for (; h > 0; h--)
    {
        memcpy(dest, src, size_t(w) * swpixel::Bpp());
        src += rb;
        dest += rb;
    }
}

// Copy a rectangular area from one bitmap to another (8bpp)
void VID_BlitLinearScreen(
    byte *src, byte *dest, int width, int height, int srcrowbytes, int destrowbytes)
{
    if (srcrowbytes == destrowbytes)
        memcpy(dest, src, (size_t)srcrowbytes * height);
    else
    {
        while (height--)
        {
            memcpy(dest, src, width);

            dest += destrowbytes;
            src += srcrowbytes;
        }
    }
}

//======================================================================
//                     Misc. drawing stuff
//======================================================================

//  Fills a box of pixels with a single color, NOTE: scaled to screen size
void V_DrawFill(int x, int y, int w, int h, int c)
{
    if (rendermode != render_soft)
    {
        const RGB_t &rgb = vid.palette[c & 255];
        float l, r, t, b;
        if (vid.ui_scale_on)
        {
            l = ScaledX(x) / float(vid.width);
            r = ScaledX(x + w) / float(vid.width);
            t = 1 - ScaledY(y) / float(vid.height);
            b = 1 - ScaledY(y + h) / float(vid.height);
        }
        else
        {
            l = x / float(BASEVIDWIDTH);
            r = (x + w) / float(BASEVIDWIDTH);
            t = 1 - y / float(BASEVIDHEIGHT);
            b = 1 - (y + h) / float(BASEVIDHEIGHT);
        }
        safe::PushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT);
        safe::Disable(GL_TEXTURE_2D);
        safe::Disable(GL_ALPHA_TEST);
        safe::Disable(GL_CULL_FACE);
        safe::Color4ub(rgb.r, rgb.g, rgb.b, 255);
        safe::Rectf(l, b, r, t);
        safe::PopAttrib();
        return;
    }

    float px = ScaledX(x), py = ScaledY(y);
    w = ScaledWidth(w);
    h = ScaledHeight(h);
    if (split_shrink > 1)
    {
        SplitMapPoint(split_cell, split_shrink, vid.width, vid.height, px, py);
        w /= split_shrink;
        h /= split_shrink;
    }

    int x1 = int(px), y1 = int(py), x2 = int(px + w), y2 = int(py + h);
    if (x1 < 0)
        x1 = 0;
    if (y1 < 0)
        y1 = 0;
    if (x2 > vid.width)
        x2 = vid.width;
    if (y2 > vid.height)
        y2 = vid.height;
    if (x1 >= x2 || y1 >= y2)
        return;

    byte *dest = swpixel::At(0, x1, y1);
    for (int v = y1; v < y2; v++, dest += swpixel::RowBytes())
        swpixel::Fill(dest, x2 - x1, byte(c));
}

//
//  Fade all the screen buffer, so that the menu is more readable,
//  especially now that we use the small hufont in the menus...
//
static CV_PossibleValue_t darkback_cons_t[] = {{0, "Half"}, {1, "Med"}, {2, "Dark"}, {0, NULL}};
consvar_t cv_darkback = {"darkback", "1", CV_SAVE, darkback_cons_t};

void V_DrawFadeScreen()
{
    const int setting = cv_darkback.value;
    if (rendermode != render_soft)
    {
        // 1x HWR_FadeScreenMenuBack: black, as opaque as what the software screen loses
        if (oglrenderer && oglrenderer->ReadyToDraw())
        {
            V_SetupConsoleDraw(); // the whole screen, not only the 4:3 part the menu is in
            oglrenderer->DrawTint(0, 0, 0, (255 - darkback::Alpha(setting)) / 255.0f);
            V_RestoreHUDDraw();
        }
        return;
    }

    if (swpixel::Bpp() == 2)
    {
        // highcolor (5:5:5): scale every colour component
        for (int y = 0; y < vid.height; y++)
        {
            short *wput = reinterpret_cast<short *>(vid.screens[0] + size_t(vid.width) * y * 2);
            for (int x = 0; x < vid.width; x++, wput++)
                *wput = short(darkback::Dim555(*wput, darkback::Alpha(setting)));
        }
        return;
    }

    int w = vid.width >> 2;

    byte p1, p2, p3, p4;
    byte *fadetable = R_GetFadetable(0)->colormap + darkback::ColormapLevel(setting) * 256;

    for (int y = 0; y < vid.height; y++)
    {
        int *buf = (int *)(vid.screens[0] + vid.width * y);
        for (int x = 0; x < w; x++)
        {
            int quad = buf[x];
            p1 = fadetable[quad & 255];
            p2 = fadetable[(quad >> 8) & 255];
            p3 = fadetable[(quad >> 16) & 255];
            p4 = fadetable[quad >> 24];
            buf[x] = (p4 << 24) | (p3 << 16) | (p2 << 8) | p1;
        }
    }

}

unsigned fs_fadecolor = 0;
int fs_fadealpha = 0;

void V_DrawFSFade()
{
    if (fs_fadealpha <= 0)
        return;

    int a = fs_fadealpha > 255 ? 255 : fs_fadealpha;
    int r = (fs_fadecolor >> 16) & 255, g = (fs_fadecolor >> 8) & 255, b = fs_fadecolor & 255;

    if (rendermode != render_soft)
    {
        if (rendermode == render_opengl && oglrenderer && oglrenderer->ReadyToDraw())
        {
            V_SetupConsoleDraw();
            oglrenderer->DrawTint(r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f);
            V_RestoreHUDDraw();
        }
        return;
    }

    if (!vid.screens[0])
        return;

    if (swpixel::Bpp() == 2)
    {
        // highcolor: blend every pixel towards the fade colour (5:5:5)
        int fr = r >> 3, fg = g >> 3, fb = b >> 3;
        for (int y = 0; y < vid.height; y++)
        {
            short *p = reinterpret_cast<short *>(vid.screens[0] + size_t(vid.width) * y * 2);
            for (int x = 0; x < vid.width; x++, p++)
            {
                int pr = (*p >> 10) & 31, pg = (*p >> 5) & 31, pb = *p & 31;
                pr = (pr * (255 - a) + fr * a) / 255;
                pg = (pg * (255 - a) + fg * a) / 255;
                pb = (pb * (255 - a) + fb * a) / 255;
                *p = short((pr << 10) | (pg << 5) | pb);
            }
        }
        return;
    }

    // software: every palette entry is blended towards the fade colour and quantized back
    if (!vid.palette)
        return;

    byte table[256]{};
    for (int i = 0; i < 256; i++)
    {
        const RGB_t &c = vid.palette[i];
        table[i] = NearestColor((c.r * (255 - a) + r * a) / 255,
                                (c.g * (255 - a) + g * a) / 255,
                                (c.b * (255 - a) + b * a) / 255);
    }

    byte *p = vid.screens[0];
    byte *end = p + vid.width * vid.height;
    for (; p < end; p++)
        *p = table[*p];
}

// Switch to full-screen 2D mode (no HUD aspect-ratio pillarboxing) for console rendering.
// Call before drawing the console background and text.
void V_SetupConsoleDraw()
{
    if (rendermode == render_opengl && oglrenderer && oglrenderer->ReadyToDraw())
        oglrenderer->Setup2DMode_Full();
}

// Restore the standard pillarboxed 2D mode after console rendering so that
// subsequent HUD/menu drawing is properly aspect-corrected.
void V_RestoreHUDDraw()
{
    if (rendermode == render_opengl && oglrenderer && oglrenderer->ReadyToDraw())
        oglrenderer->Setup2DMode();
}

void V_BeginWideBar(float left)
{
    wide_bar = true;
    wide_left = left;
    V_SetupConsoleDraw(); // OpenGL: the whole width
}

void V_EndWideBar()
{
    wide_bar = false;
    V_RestoreHUDDraw();
}

void V_BeginUIScale(int sx, int sy, int ofsx, int ofsy)
{
    vid.ui_saved_dupx = vid.dupx;
    vid.ui_saved_dupy = vid.dupy;
    vid.ui_saved_scaledofs = vid.scaledofs;
    vid.ui_sx = sx > 0 ? sx : 1;
    vid.ui_sy = sy > 0 ? sy : 1;
    vid.ui_ofsx = ofsx;
    vid.ui_ofsy = ofsy;
    vid.ui_scale_on = true;
    vid.dupx = vid.ui_sx;
    vid.dupy = vid.ui_sy;
    vid.scaledofs = 0; // ScaledX/ScaledY already add the offset
    if (rendermode == render_opengl && oglrenderer && oglrenderer->ReadyToDraw())
    {
        oglrenderer->SetFullScreenViewport();
        oglrenderer->Setup2DMode_Full();
    }
}

void V_EndUIScale()
{
    if (!vid.ui_scale_on)
        return;
    vid.ui_scale_on = false;
    vid.dupx = vid.ui_saved_dupx;
    vid.dupy = vid.ui_saved_dupy;
    vid.scaledofs = vid.ui_saved_scaledofs;
    V_RestoreHUDDraw();
}

bool V_UIScaleOn()
{
    return vid.ui_scale_on;
}

int V_UIScaleX()
{
    return vid.ui_scale_on ? vid.ui_sx : vid.dupx;
}

int V_UIScaleY()
{
    return vid.ui_scale_on ? vid.ui_sy : vid.dupy;
}

int V_UIOfsX()
{
    return vid.ui_scale_on ? vid.ui_ofsx : 0;
}

int V_UIOfsY()
{
    return vid.ui_scale_on ? vid.ui_ofsy : 0;
}

/// Simple translucence with one color, coords are true LFB coords
void V_DrawFadeConsBack(float x1, float y1, float x2, float y2)
{
    if (rendermode != render_soft)
    {
        // FIXME OGLRenderer::FadeScreenMenuBack(0x00500000, y2);
        return;
    }

    // Defensive: check for uninitialized video or console
    if (!vid.screens[0] || !greenmap || vid.width <= 0 || vid.height <= 0)
        return;

    // Clamp coordinates to screen bounds
    if (x1 < 0)
        x1 = 0;
    if (y1 < 0)
        y1 = 0;
    if (x2 > vid.width)
        x2 = vid.width;
    if (y2 > vid.height)
        y2 = vid.height;
    if (x1 >= x2 || y1 >= y2)
        return;

    if (vid.BytesPerPixel == 1)
    {
        for (int y = int(y1); y < int(y2); y++)
        {
            byte *buf = vid.screens[0] + vid.width * y;
            for (int x = int(x1); x < int(x2); x++)
                buf[x] = greenmap[buf[x]];
        }
    }
    else
    {
        int w = int(x2 - x1);
        for (int y = int(y1); y < int(y2); y++)
        {
            short *wput = (short *)(vid.screens[0] + size_t(vid.width) * y * 2) + int(x1);
            for (int x = 0; x < w; x++)
            {
                *wput = ((*wput & 0x7bde) + (15 << 5)) >> 1;
                wput++;
            }
        }
    }
}

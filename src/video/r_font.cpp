// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id:$
//
// Copyright (C) 1998-2009 by DooM Legacy Team.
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
/// \brief Font system.

#include "safe/cstr.h"
#include "safe/gl.h"

#include "console.h"
#include "g_game.h"

#include "i_video.h"
#include "r_data.h"
#include "screen.h"
#include "swpixel.h"
#include "v_video.h"

#include "w_wad.h"
#include "z_zone.h"

// SDL_ttf is enabled via CMake when HAVE_TTF is defined
#ifndef HAVE_TTF
#define NO_TTF
#endif

/// ucs2 because SDL_ttf currently only understands Unicode codepoints within the BMP.
static int utf8_to_ucs2(const char *utf8, Uint16 *ucs2)
{
    int ch = *(const byte *)utf8;

    // TODO check that in multibyte seqs bytes other than first start with bits 10, otherwise give
    // error

    if (ch < 0x80)
    {
        *ucs2 = ch;
        return 1;
    }

    int n = strlen(utf8);

    if (ch < 0xe0) // >= 0xc0)
    {
        if (n < 2)
            return 0;
        ch = int(utf8[0] & 0x1f) << 6;
        ch |= int(utf8[1] & 0x3f);
        *ucs2 = ch;
        return 2;
    }
    else if (ch < 0xf0)
    {
        if (n < 3)
            return 0;
        ch = int(utf8[0] & 0x0f) << 12;
        ch |= int(utf8[1] & 0x3f) << 6;
        ch |= int(utf8[2] & 0x3f);
        *ucs2 = ch;
        return 3;
    }
    else
    {
        if (n < 4)
            return 0;
        ch = int(utf8[0] & 0x07) << 18;
        ch |= int(utf8[1] & 0x3f) << 12;
        ch |= int(utf8[2] & 0x3f) << 6;
        ch |= int(utf8[3] & 0x3f);
        *ucs2 = ch;
        return 4;
    }
}

#define HU_FONTSTART '!'                            // the first font character
#define HU_FONTEND '_'                              // the last font character
#define HU_FONTSIZE (HU_FONTEND - HU_FONTSTART + 1) // default font size

// Doom:
// STCFN033-95 + 121 : small red font

// Heretic:
// FONTA01-59 : medium silver font
// FONTB01-58 : large green font, some symbols empty

// Hexen:
// FONTA01-59 : medium silver font
// FONTAY01-59 : like FONTA but yellow
// FONTB01-58 : large red font, some symbols empty

font_t *hud_font;
font_t *big_font;

font_t::~font_t()
{
}

//======================================================================
//                          RASTER FONTS
//======================================================================

/// \brief Doom-style raster font
class rasterfont_t : public font_t
{
  protected:
    char start, end;                    ///< first and last ASCII characters included in the font
    std::vector<class Material *> font; ///< one Material per symbol

  public:
    rasterfont_t(int startlump, int endlump, char firstchar = '!');
    virtual ~rasterfont_t();

    virtual float DrawCharacter(float x, float y, int c, int flags);
    virtual float StringWidth(const char *str);
    virtual float StringWidth(const char *str, int n);
};

rasterfont_t::rasterfont_t(int startlump, int endlump, char firstchar)
{
    if (startlump < 0 || endlump < 0)
        I_Error("Incomplete font!\n");

    int truesize = endlump - startlump + 1; // we have this many lumps
    char lastchar = firstchar + truesize - 1;

    // the font range must include '!' and '_'. We will duplicate letters if need be.
    start = min(firstchar, '!');
    end = max(lastchar, '_');
    int size = end - start + 1;

    font.resize(size);

    for (int i = start; i <= end; i++)
        if (i < firstchar || i > lastchar)
            // replace the missing letters with the first char
            font[i - start] = materials.GetLumpnum(startlump);
        else
            font[i - start] = materials.GetLumpnum(i - firstchar + startlump);

    // use the character '0' as a "prototype" for the font
    if (start <= '0' && '0' <= end)
    {
        lineskip = font['0' - start]->worldheight + 1;
        advance = font['0' - start]->worldwidth;
    }
    else
    {
        lineskip = font[0]->worldheight + 1;
        advance = font[0]->worldwidth;
    }
}

rasterfont_t::~rasterfont_t()
{
    for (int i = start; i <= end; i++)
        font[i - start]->Release();

    font.clear();
}

float rasterfont_t::DrawCharacter(float x, float y, int c, int flags)
{
    if (flags & V_WHITEMAP)
    {
        current_colormap = whitemap;
        flags |= V_MAP;
    }

    c = toupper(c & 0x7f); // just ASCII here
    if (c < start || c > end)
        return 4; // render a little space for unknown chars in DrawString

    Material *m = font[c - start];
    // Defensive: check for null material (font not fully loaded)
    if (!m)
        return 4;

    m->Draw(x, y, flags);

    return m->worldwidth;
}

//  Draw a string using the font
//  NOTE: the text is centered for screens larger than the base width
float font_t::DrawString(float x, float y, const char *str, int flags)
{
    float dupx = 1;
    float dupy = 1;

    if (rendermode == render_opengl)
    {
        const bool base_coords = (flags & V_SLOC) && (flags & V_SSIZE);

        if (flags & V_SSIZE)
        {
            // When drawing in Doom base coordinates, keep advances unscaled.
            dupx = base_coords ? 1.0f : vid.fdupx;
            dupy = base_coords ? 1.0f : vid.fdupy;
        }

        if ((flags & V_SLOC) && !base_coords)
        {
            x *= vid.fdupx;
            y *= vid.fdupy;
            flags &= ~V_SLOC; // not passed on to Texture::Draw
        }
    }
    else
    {
        if (flags & V_SSIZE)
        {
            dupx = V_UIScaleX();
            dupy = V_UIScaleY();
        }

        if (flags & V_SLOC)
        {
            x = V_UIOfsX() + x * V_UIScaleX();
            y = V_UIOfsY() + y * V_UIScaleY();
            flags &= ~V_SLOC; // not passed on to Texture::Draw
        }
    }

    // cursor coordinates
    float cx = x;
    float cy = y;
    float rowheight = lineskip * dupy;

    while (*str)
    {
        Uint16 c = 0;
        int skip = utf8_to_ucs2(str, &c);
        if (!skip) // bad ucs-8 string
            break;

        str += skip;

        if (c == '\n')
        {
            cx = x;
            cy += rowheight;
            continue;
        }

        cx += dupx * DrawCharacter(cx, cy, c, flags);
    }

    return cx - x;
}

// returns the width of the string (unscaled)
float rasterfont_t::StringWidth(const char *str)
{
    float w = 0;

    while (*str)
    {
        Uint16 c = 0;
        int skip = utf8_to_ucs2(str, &c);
        if (!skip) // bad ucs-8 string
            return 0;

        str += skip;

        c = toupper(c & 0x7f); // just ASCII
        if (c < start || c > end)
            w += 4;
        else
            w += font[c - start]->worldwidth;
    }

    return w;
}

// returns the width of the next n chars of str
float rasterfont_t::StringWidth(const char *str, int n)
{
    float w = 0;

    for (; *str && n > 0; n--)
    {
        Uint16 c = 0;
        int skip = utf8_to_ucs2(str, &c);
        if (!skip) // bad ucs-8 string
            return 0;

        str += skip;

        c = toupper(c & 0x7f); // just ASCII
        if (c < start || c > end)
            w += 4;
        else
            w += font[c - start]->worldwidth;
    }

    return w;
}

//======================================================================
//                         TRUETYPE FONTS
//======================================================================

#ifndef NO_TTF
#include <ft2build.h>
#include FT_FREETYPE_H

// Render FreeType glyphs at 2x display size so GL has enough source pixels for
// smooth LINEAR magnification. SCALE halves the world size back to display size.
#define SCALE 2.0f

/// FreeType-based RGBA texture (owns the pixel buffer)
class FTTexture : public LumpTexture
{
    byte *pixels_rgba; // owned, allocated with new byte[]
    byte pal_index;    // the letter's colour in the software renderer
    byte rim_index;    // and its outline's
    byte split;        // red channel from which a texel is letter, not outline

    /// Column-major palette numbers for the software renderer, for a shaded letter; NULL for a
    /// flat one, which needs only the two above.
    byte *shaded;

    virtual void GLGetData() {}

  public:
    FTTexture(const char *n, int w, int h, byte *rgba, byte index, byte rim, byte split_at,
              byte *indices = NULL)
        : LumpTexture(n, -1, w, h), pixels_rgba(rgba), pal_index(index), rim_index(rim),
          split(split_at), shaded(indices)
    {
    }

    virtual ~FTTexture()
    {
        delete[] pixels_rgba;
        pixels_rgba = NULL;
        delete[] shaded;
        shaded = NULL;
    }

    virtual byte *GetData() { return pixels_rgba; }

    virtual GLuint GLPrepare()
    {
        // Upload if not yet uploaded or if ClearGLTextures() reset gl_id to NOTEXTURE
        // after a GL context recreation. pixels_rgba is kept alive for re-upload.
        if (gl_id == NOTEXTURE)
        {
            safe::GenTextures(1, &gl_id);
            safe::BindTexture(GL_TEXTURE_2D, gl_id);
            safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

            // pixels_rgba is stored column-major by BuildGlyph (pixel[row,col] at rgba[col*h+row]).
            // glTexImage2D expects row-major, so transpose: column-major → row-major.
            byte *rgba_rowmajor = new byte[(size_t)width * height * 4];
            for (int row = 0; row < height; row++)
            {
                for (int col = 0; col < width; col++)
                {
                    // Source: column-major pixel(row,col) at [col*h+row]
                    const byte *src = pixels_rgba + ((size_t)col * height + row) * 4;
                    // Dest: row-major pixel(row,col) at [row*w+col]
                    byte *dst = rgba_rowmajor + ((size_t)row * width + col) * 4;
                    dst[0] = src[0]; // R
                    dst[1] = src[1]; // G
                    dst[2] = src[2]; // B
                    dst[3] = src[3]; // A
                }
            }
            safe::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, rgba_rowmajor);
            delete[] rgba_rowmajor;
        }
        return gl_id;
    }

    /// Software renderer: composite RGBA glyph onto screen.
    /// The glyph alpha is the coverage value. Pixel color is fixed red (palette 179).
    virtual void Draw(byte *dest_tl,
                      byte *dest_tr,
                      byte *dest_bl,
                      fixed_t col,
                      fixed_t startrow,
                      fixed_t colfrac,
                      fixed_t rowfrac,
                      int flags) override;
};

// FTTexture::Draw — composites RGBA glyph onto the software renderer framebuffer.
//
// In the TTF glyph data, the R channel stores the STCFN palette index (179 = average
// red), G and B are 0, and A is the FreeType coverage value. The base
// LumpTexture::Draw would misread R as a palette index — but that happens to work
// for the 8-bit indexed surface case since the palette lookup in I_FinishUpdate
// maps index 179 → red. In highcolor swpixel::Put converts the index with color8to16.
//
// Palette index 179 in the standard Doom PLAYPAL is approximately RGB(166, 16, 16).
void FTTexture::Draw(byte *dest_tl,
                     byte *dest_tr,
                     byte *dest_bl,
                     fixed_t col,
                     fixed_t startrow,
                     fixed_t colfrac,
                     fixed_t rowfrac,
                     int flags)
{
    const byte *base = pixels_rgba; // row-major RGBA

    const int bpp = swpixel::Bpp(), rb = swpixel::RowBytes();

    for (; dest_tl < dest_tr; col += colfrac, dest_tl += bpp, dest_bl += bpp)
    {
        // The sampling position can fall just outside the glyph (rounding at its edges,
        // or a scaled/clipped draw): such texels are transparent, never read.
        int c = col.floor();
        if (c < 0 || c >= width)
            continue;
        const byte *source = base + (size_t)c * height * 4;
        fixed_t row = startrow;
        for (byte *dest = dest_tl; dest < dest_bl; row += rowfrac, dest += rb)
        {
            int r = row.floor();
            if (r < 0 || r >= height)
                continue;
            Uint8 alpha = source[(size_t)r * 4 + 3];
            if (alpha < 96)
                continue; // transparent

            // palette index, or its highcolor value
            if (shaded)
                swpixel::Put(dest, shaded[(size_t)c * height + r]);
            else
                swpixel::Put(dest, source[(size_t)r * 4] >= split ? pal_index : rim_index);
        }
    }
}

/// \brief TrueType font using FreeType directly
class ttfont_t : public font_t
{
  protected:
    byte *data; ///< Raw contents of the .ttf file.

    int ascent; ///< max ascent of all glyphs in the font in texels

    struct glyph_t
    {
        int minx, maxx, miny, maxy, advance;
        Material *mat;

        glyph_t() : mat(NULL) {}

        ~glyph_t()
        {
            if (mat)
            {
                delete mat->tex[0].t;
                mat->tex.clear();
                delete mat;
                mat = NULL;
            }
        }
    };

    const float scale; ///< texels to a 320x200 unit
    const int edge;    ///< outline width in texels
    const int spacing; ///< texels between letters, for their outlines
    const bool bevel;  ///< shaded as the large menu pictures are

    glyph_t glyphcache[3][256]; ///< Prerendered Latin-1 glyphs: red, white, gray.

    bool BuildGlyph(glyph_t &g, int c, int colour);

  public:
    FT_Library ft_library;
    FT_Face    ft_face;

    /// The usual text is 16 texels high at 2 to a unit, with a one unit edge.
    ttfont_t(int lump, int texels = 16, float per_unit = SCALE, int edge_texels = 2,
             int spacing_texels = 2, char top_of = 0, bool bevelled = false)
        : scale(per_unit), edge(edge_texels), spacing(spacing_texels), bevel(bevelled)
    {
        data = static_cast<byte *>(fc.CacheLumpNum(lump, PU_DAVE));

        ft_face = NULL;
        ft_library = NULL;
        // a font that cannot be read is done without: see Valid()
        if (FT_Init_FreeType(&ft_library) ||
            FT_New_Memory_Face(ft_library, (const FT_Byte *)data,
                               (FT_Long)fc.LumpLength(lump), 0, &ft_face))
        {
            ft_face = NULL;
            return;
        }

        // Explicitly select Unicode charmap so FT_Load_Char uses Unicode codepoints.
        // Without this, FreeType may pick Symbol or Mac Roman encoding and map
        // ASCII codes to wrong glyphs (e.g. 'D' renders as 'T').
        if (FT_Select_Charmap(ft_face, FT_ENCODING_UNICODE) != 0)
        {
            // No Unicode charmap — log which encodings are available.
            CONS_Printf("FreeType: no Unicode charmap in TTFCONSL font (%d charmaps):\n",
                        ft_face->num_charmaps);
            for (int i = 0; i < ft_face->num_charmaps; i++)
                CONS_Printf("  charmap %d: platform %d encoding %d\n", i,
                            ft_face->charmaps[i]->platform_id,
                            ft_face->charmaps[i]->encoding_id);
        }

        FT_Set_Pixel_Sizes(ft_face, 0, texels);

        ascent   = ft_face->size->metrics.ascender >> 6;
        // text is placed by the top of this letter's outline, as a picture would be
        if (top_of && !FT_Load_Char(ft_face, top_of, FT_LOAD_RENDER))
            ascent = ft_face->glyph->bitmap_top;
        lineskip = (ft_face->size->metrics.height  >> 6) / scale;

        FT_Load_Char(ft_face, '0', FT_LOAD_DEFAULT);
        advance = (ft_face->glyph->advance.x >> 6) / scale;

    }

    bool Valid() const
    {
        return ft_face != NULL;
    }

    virtual ~ttfont_t()
    {
        if (ft_face)
            FT_Done_Face(ft_face);       ft_face    = NULL;
        FT_Done_FreeType(ft_library); ft_library = NULL;
        Z_Free(data);                data       = NULL;
    }

    virtual float StringWidth(const char *str)
    {
        int total = 0;
        while (*str)
        {
            Uint16 c = 0;
            int skip = utf8_to_ucs2(str, &c);
            if (!skip) break;
            str += skip;
            if (FT_Load_Char(ft_face, c, FT_LOAD_DEFAULT) == 0)
                total += (ft_face->glyph->advance.x >> 6) + spacing;
        }
        return float(total) / scale; // as DrawCharacter advances
    }

    virtual float StringWidth(const char *str, int n)
    {
        int total = 0;
        while (*str && n > 0)
        {
            Uint16 c = 0;
            int skip = utf8_to_ucs2(str, &c);
            if (!skip) break;
            str += skip;
            n--;
            if (FT_Load_Char(ft_face, c, FT_LOAD_DEFAULT) == 0)
                total += (ft_face->glyph->advance.x >> 6) + spacing;
        }
        return float(total) / scale; // as DrawCharacter advances
    }

    virtual float DrawCharacter(float x, float y, int c, int flags);
};

bool ttfont_t::BuildGlyph(glyph_t &g, int c, int colour)
{
    if (FT_Load_Char(ft_face, c, FT_LOAD_RENDER))
        return false;

    FT_GlyphSlot slot = ft_face->glyph;
    FT_Bitmap   &bm   = slot->bitmap;

    g.advance = (slot->advance.x >> 6) + spacing;
    g.minx    = slot->bitmap_left;
    g.maxy    = slot->bitmap_top;
    g.miny    = g.maxy - (int)bm.rows;
    g.maxx    = g.minx + (int)bm.width;

    // As the raster font's letters are: a one unit (SCALE texels) outline in a darker shade of
    // the letter's own colour, which is what lets them be read over any background.
    // The large lettering is built from square blocks, one to a 320x200 pixel as the pictures
    // were drawn: 'cell' texels across, with one block of outline around.
    const int cell = bevel ? max(1, (int)scale) : 1;
    const int cw = ((int)bm.width + cell - 1) / cell;
    const int ch = ((int)bm.rows + cell - 1) / cell;
    const int w = bevel ? cw * cell + 2 * edge : (int)bm.width + 2 * edge;
    const int h = bevel ? ch * cell + 2 * edge : (int)bm.rows + 2 * edge;
    byte *rgba = new byte[w * h * 4](); // column-major: pixel(row, col) at [col * h + row]

    // letter and outline: red as the raster font's (palettes 179 and 191); white and gray (the
    // headings and disabled rows) brighter than the raster font's, to be readable.
    // GL takes the colours, the software renderer the palette numbers.
    static const byte body[3][3] = {{215, 0, 0}, {239, 239, 239}, {183, 183, 183}};
    static const byte rim[3][3] = {{67, 0, 0}, {79, 79, 79}, {63, 63, 63}};
    static const byte body_index[3] = {179, 80, 88};
    static const byte rim_indices[3] = {191, 104, 106};
    const byte index = body_index[colour];
    const byte rim_index = rim_indices[colour];

    byte *indices = bevel ? new byte[w * h]() : NULL;

    auto coverage = [&bm](int col, int row) -> int {
        if (col < 0 || row < 0 || col >= (int)bm.width || row >= (int)bm.rows)
            return 0;
        return bm.buffer[row * bm.pitch + col];
    };
    for (int col = 0; col < w && !bevel; col++)
        for (int row = 0; row < h; row++)
        {
            const int a = coverage(col - edge, row - edge);
            int around = a; // the most the letter covers within the outline's reach
            for (int dx = -edge; dx <= edge; dx++)
                for (int dy = -edge; dy <= edge; dy++)
                    around = max(around, coverage(col - edge + dx, row - edge + dy));
            byte *dst = rgba + ((size_t)col * h + row) * 4;
            for (int c3 = 0; c3 < 3; c3++)
                dst[c3] = byte((body[colour][c3] * a + rim[colour][c3] * (255 - a)) / 255);
            dst[3] = byte(around);
        }

    if (bevel)
    {
        // six steps from dark to bright
        static const byte shade[3][6] = {{127, 155, 179, 203, 227, 255},
                                         {127, 147, 175, 199, 231, 255},
                                         {127, 147, 167, 167, 183, 183}};
        static const byte shade_index[3][6] = {{186, 184, 182, 180, 178, 176},
                                               {96, 92, 89, 85, 81, 4},
                                               {96, 92, 90, 90, 88, 88}};

        // is this block of the letter filled?
        auto block = [&](int x, int y) -> bool {
            if (x < 0 || y < 0 || x >= cw || y >= ch)
                return false;
            int sum = 0;
            for (int i = 0; i < cell; i++)
                for (int j = 0; j < cell; j++)
                    sum += coverage(x * cell + i, y * cell + j);
            return sum >= 112 * cell * cell;
        };

        for (int x = -1; x <= cw; x++)
            for (int y = -1; y <= ch; y++)
            {
                const bool filled = block(x, y);
                bool outline = false;
                for (int dx = -1; dx <= 1 && !filled; dx++)
                    for (int dy = -1; dy <= 1; dy++)
                        outline = outline || block(x + dx, y + dy);
                if (!filled && !outline)
                    continue;

                int level = 0;
                if (filled)
                {
                    // Where the block is across its stroke: a glint runs along the middle of
                    // an upright stroke, and along the upper part of a level one.
                    int left = 0, right = 0, up = 0, down = 0;
                    while (block(x - left - 1, y))
                        left++;
                    while (block(x + right + 1, y))
                        right++;
                    while (block(x, y - up - 1))
                        up++;
                    while (block(x, y + down + 1))
                        down++;
                    if (left + right <= up + down) // upright
                        level = min(left, right) > 0 ? 4 : right > 0 ? 3 : 2;
                    else
                        level = up == 1 || (up == 0 && down == 0) ? 4 : up == 0 ? 3 : down == 0 ? 1 : 2;

                    // darker towards the top and bottom of the letter
                    const float in = float(min(y, ch - 1 - y)) / max(1, ch / 2);
                    level += in < 0.2f ? -1 : in > 0.6f ? 1 : 0;

                    // speckle, the same every time for a given letter
                    unsigned n = (c * 73856093u) ^ ((x + 2) * 19349663u) ^ ((y + 2) * 83492791u);
                    n = (n ^ (n >> 13)) * 1274126177u;
                    n >>= 28;
                    level += n < 5 ? -1 : n < 13 ? 0 : 1;
                    // one step down overall: the pictures are mostly the darker shades
                    level = max(0, min(level - 1, 5));
                }

                const byte index_here = filled ? shade_index[colour][level] : rim_index;
                byte rgb[3]{};
                for (int c3 = 0; c3 < 3; c3++)
                    rgb[c3] = !filled                ? rim[colour][c3]
                              : (colour == 0 && c3) ? 0 // red is red alone
                                                     : shade[colour][level];
                for (int i = 0; i < cell; i++)
                    for (int j = 0; j < cell; j++)
                    {
                        const int col = edge + x * cell + i, row = edge + y * cell + j;
                        if (col < 0 || row < 0 || col >= w || row >= h)
                            continue;
                        const size_t at = (size_t)col * h + row;
                        indices[at] = index_here;
                        safe::copy(rgba + at * 4, size_t(w) * size_t(h) * 4 - at * 4, rgb, sizeof(rgb), 3);
                        rgba[at * 4 + 3] = 255;
                    }
            }
    }

    string name("glyph ");
    name += (char)c;

    const byte split = byte((body[colour][0] + rim[colour][0]) / 2);
    Texture *t = new FTTexture(name.c_str(), w, h, rgba, index, rim_index, split, indices);
    // topoffs: pixels the glyph top sits ABOVE the draw origin.
    // For baseline alignment: glyph top is (ascent - bitmap_top) pixels BELOW cursor.
    // "Below" means a negative topoffs value (Draw2DGraphic subtracts topoffs from t,
    // so negative topoffs increases t → moves image down toward the screen bottom).
    t->topoffs  = (short)(slot->bitmap_top - ascent + edge);
    t->leftoffs = (short)(-slot->bitmap_left + edge);

    g.mat = new Material(name.c_str(), t, scale, scale);
    g.mat->tex[0].min_filter = GL_LINEAR;
    g.mat->tex[0].mag_filter = bevel ? GL_NEAREST : GL_LINEAR; // keep the blocks square
    materials.RegisterMaterial(g.mat); // ensures ClearGLTextures() resets gl_id on context recreation
    return true;
}

float ttfont_t::DrawCharacter(float x, float y, int c, int flags)
{
    // coloured as the raster font would be
    const byte *map = (flags & V_WHITEMAP) ? whitemap : (flags & V_MAP) ? current_colormap : NULL;
    const int colour = map == whitemap ? 1 : map == graymap ? 2 : 0;

    if (c < 32)
        return 0;
    else if (c < 256)
    {
        glyph_t &g = glyphcache[colour][c];
        if (!g.mat && !BuildGlyph(g, c, colour))
            return 0;
        g.mat->Draw(x, y, flags);
        return float(g.advance) / scale;
    }
    else
    {
        glyph_t temp;
        if (!BuildGlyph(temp, c, colour))
            return 0;
        temp.mat->Draw(x, y, flags);
        return float(temp.advance) / scale;
    }
}

#endif

// Global pointer to TTF font for console use (separate from HUD font)
#ifndef NO_TTF
static ttfont_t *console_ttf = NULL;
static ttfont_t *title_ttf = NULL;
static ttfont_t *number_ttf = NULL;
#endif

// initialize the font system, load the fonts
void font_t::Init()
{
    int startlump, endlump;

    // "hud font"
    switch (game.mode)
    {
        case gm_heretic:
        case gm_hexen:
            startlump = fc.GetNumForName("FONTA01");
            endlump = fc.GetNumForName("FONTA59");
            break;
        default:
            startlump = fc.GetNumForName("STCFN033");
            endlump = fc.GetNumForName("STCFN095");
    }

    hud_font = new rasterfont_t(startlump, endlump);

    // "big font"
    if (fc.FindNumForName("FONTB_S") < 0)
        big_font = NULL;
    else
    {
        startlump = fc.FindNumForName("FONTB01");
        endlump = fc.GetNumForName("FONTB58");
        big_font = new rasterfont_t(startlump, endlump);
    }

#ifndef NO_TTF
    int lump = fc.FindNumForName("TTFCONSL");
    if (lump < 0)
    {
        CONS_Printf("FreeType: 'TTFCONSL' lump not found\n");
        return;
    }
    console_ttf = new ttfont_t(lump);
    if (!console_ttf->Valid())
    {
        CONS_Printf("FreeType: the TTFCONSL font could not be read\n");
        delete console_ttf;
        console_ttf = NULL;
        return;
    }
    CONS_Printf("FreeType: loaded %s %s\n",
                console_ttf->ft_face->family_name,
                console_ttf->ft_face->style_name);
    // about as tall as the pictures of the results screen, and less heavy than the small text
    // doubled: a 2/3 unit edge
    // the menu text's look at a larger size: the same one unit edge (3 texels), the capitals
    // at the top, and digits about as tall as the small capitals
    title_ttf  = new ttfont_t(lump, 46, 3, 3, 2, 'H', true);
    number_ttf = new ttfont_t(lump, 36, 3, 3, 2, '0', true);
#endif

}

// Get the TTF font for console rendering (or NULL if not available)
font_t *font_t::GetMenuFont()
{
    font_t *ttf = game.mode < gm_heretic ? GetConsoleFont() : NULL;
    return ttf ? ttf : hud_font;
}

font_t *font_t::GetTitleFont()
{
#ifdef NO_TTF
    return NULL;
#else
    return game.mode < gm_heretic ? title_ttf : NULL;
#endif
}

font_t *font_t::GetNumberFont()
{
#ifdef NO_TTF
    return NULL;
#else
    return game.mode < gm_heretic ? number_ttf : NULL;
#endif
}

font_t *font_t::GetConsoleFont()
{
#ifdef NO_TTF
    return NULL;
#else
    return console_ttf;
#endif
}



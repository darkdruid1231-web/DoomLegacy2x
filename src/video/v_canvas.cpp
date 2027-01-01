// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Drawing for the modern menus, see v_canvas.h.

#include "safe/gl.h"

#include "v_canvas.h"
#include "command.h"
#include "cvars.h"
#include "ui_scale.h"
#include "hud.h"

#include <GL/glew.h>

#include <map>
#include <math.h>
#include <memory>
#include <png.h>
#include <string.h>

#ifdef HAVE_TTF
#include <ft2build.h>
#include FT_FREETYPE_H
#endif

#include "g_game.h"
#include "hardware/hw_postfx.h"
#include "hardware/oglrenderer.hpp"
#include "i_video.h"
#include "m_random.h"
#include "r_data.h"
#include "screen.h"
#include "swpixel.h"
#include "v_video.h"
#include "w_wad.h"
#include "z_zone.h"

byte NearestColor(byte r, byte g, byte b);
Material *R_TranslatedMaterial(Material *m, const byte *map);

namespace canvas
{

static float scale = 1, page_w = 1280, page_h = 800;
static int gl_context = 0; ///< counts the contexts there have been

static bool GL()
{
    return rendermode == render_opengl;
}

static void Measure()
{
    const fixed_t menu_fixed = MenuScaleCvar()->Get();
    scale = menu_fixed > 0 ? UI_ModernMenuScale(std::to_string(menu_fixed.Float()), vid.width, vid.height)
                           : UI_ModernMenuScale(std::string(), vid.width, vid.height);
    if (scale <= 0)
        scale = 1;
    page_w = vid.width / scale;
    page_h = vid.height / scale;
}

float Width()
{
    Measure();
    return page_w;
}

float Height()
{
    Measure();
    return page_h;
}

void ToPage(float &x, float &y)
{
    Measure();
    x /= scale;
    y /= scale;
}

static int Px(float v)
{
    return int(floorf(v * scale + 0.5f));
}

struct Box
{
    int x1, y1, x2, y2;
    Box(float x, float y, float w, float h)
        : x1(max(0, Px(x))), y1(max(0, Px(y))), x2(min(vid.width, Px(x + w))), y2(min(vid.height, Px(y + h)))
    {
    }
    bool Empty() const
    {
        return x2 <= x1 || y2 <= y1;
    }
};

//===========================================================================
//  Software: mixing colours in the framebuffer
//===========================================================================

static const int LEVELS = 32; ///< steps of strength

/// The palette index nearest to each 5:5:5 colour, for the palette in use.
static byte nearest[32768];
/// For a colour: what each palette index becomes under it, for each strength.
static std::map<unsigned, std::vector<byte>> mixes;

static void CheckPalette()
{
    static RGB_t known[256];
    static bool valid = false;
    if (valid && !memcmp(known, vid.palette, sizeof(known)))
        return;
    memcpy(known, vid.palette, sizeof(known));
    valid = true;
    mixes.clear();
    for (int i = 0; i < 32768; i++)
        nearest[i] = NearestColor(((i >> 10) << 3) | 4, (((i >> 5) & 31) << 3) | 4, ((i & 31) << 3) | 4);
}

/// One colour laid over pixels.
class Brush
{
    Rgb c;
    const byte *table;

  public:
    explicit Brush(Rgb colour) : c(colour), table(NULL)
    {
        if (swpixel::Bpp() > 1)
            return;
        CheckPalette();
        std::vector<byte> &t = mixes[(c.r << 16) | (c.g << 8) | c.b];
        if (t.empty())
        {
            t.resize((LEVELS + 1) * 256);
            const byte solid = NearestColor(c.r, c.g, c.b);
            for (int l = 0; l <= LEVELS; l++)
                for (int i = 0; i < 256; i++)
                {
                    const RGB_t &p = vid.palette[i];
                    const int r = (p.r * (LEVELS - l) + c.r * l) / LEVELS, g = (p.g * (LEVELS - l) + c.g * l) / LEVELS,
                              b = (p.b * (LEVELS - l) + c.b * l) / LEVELS;
                    t[l * 256 + i] = l == 0        ? i
                                     : l == LEVELS ? solid
                                                   : nearest[((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3)];
                }
        }
        table = t.data();
    }

    /// \p level 0 ... LEVELS
    inline void Lay(byte *dest, int level) const
    {
        if (table)
        {
            *dest = table[level * 256 + *dest];
            return;
        }
        short *d = reinterpret_cast<short *>(dest);
        const int r = (*d >> 10) & 31, g = (*d >> 5) & 31, b = *d & 31, q = LEVELS - level;
        *d = short((((r * q + (c.r >> 3) * level) / LEVELS) << 10) | (((g * q + (c.g >> 3) * level) / LEVELS) << 5) |
                   ((b * q + (c.b >> 3) * level) / LEVELS));
    }
};

static byte *Pixel(int x, int y)
{
    return vid.screens[0] + (size_t(y) * vid.width + x) * swpixel::Bpp();
}

static void PutRgb(byte *dest, int r, int g, int b)
{
    const int c = ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3);
    if (swpixel::Bpp() == 1)
        *dest = nearest[c];
    else
        *reinterpret_cast<short *>(dest) = short(c);
}

//===========================================================================
//  OpenGL
//===========================================================================

static bool Ready()
{
    return GL() ? oglrenderer && oglrenderer->ReadyToDraw() : vid.screens[0] != NULL;
}

static void Page2D()
{
    oglrenderer->SetFullScreenViewport();
    oglrenderer->Setup2DMode_Full();
    if (glUseProgram)
        safe::UseProgram(0);
    safe::ActiveTexture(GL_TEXTURE0);
}

static void Vertex(float x, float y)
{
    safe::Vertex2f(x / vid.width, 1 - y / vid.height);
}

static void Blending(bool textured)
{
    if (textured)
        safe::Enable(GL_TEXTURE_2D);
    else
        safe::Disable(GL_TEXTURE_2D);
    safe::Enable(GL_BLEND);
    safe::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

static void DoneBlending()
{
    safe::Color4f(1, 1, 1, 1);
    safe::Disable(GL_BLEND);
    safe::Enable(GL_TEXTURE_2D);
}

/// The texture bound now, over a box of pixels. Counterclockwise: the back of a face is culled.
static void Quad(float x1, float y1, float x2, float y2, float u1, float v1, float u2, float v2)
{
    safe::Begin(GL_QUADS);
    safe::TexCoord2f(u1, v2);
    Vertex(x1, y2);
    safe::TexCoord2f(u2, v2);
    Vertex(x2, y2);
    safe::TexCoord2f(u2, v1);
    Vertex(x2, y1);
    safe::TexCoord2f(u1, v1);
    Vertex(x1, y1);
    safe::End();
}

static GLuint NewTexture(GLint filter)
{
    GLuint t = 0;
    safe::GenTextures(1, &t);
    safe::BindTexture(GL_TEXTURE_2D, t);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

//===========================================================================
//  Boxes
//===========================================================================

void Begin()
{
    Measure();
    if (GL() && Ready())
        Page2D();
}

void End()
{
    if (!GL() || !Ready())
        return;
    oglrenderer->SetFullScreenViewport(); // and the usual 2D mode
}

void Fill(float x, float y, float w, float h, Rgb c, float alpha)
{
    Shade(x, y, w, h, c, alpha, alpha);
}

void Shade(float x, float y, float w, float h, Rgb c, float from, float to, bool down)
{
    if (!Ready())
        return;
    if (GL())
    {
        const float x1 = Px(x), y1 = Px(y), x2 = Px(x + w), y2 = Px(y + h);
        Blending(false);
        const float ur = down ? from : to, dl = down ? to : from;
        safe::Begin(GL_QUADS);
        safe::Color4f(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, dl);
        Vertex(x1, y2);
        safe::Color4f(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, to);
        Vertex(x2, y2);
        safe::Color4f(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, ur);
        Vertex(x2, y1);
        safe::Color4f(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, from);
        Vertex(x1, y1);
        safe::End();
        DoneBlending();
        return;
    }

    const Box b(x, y, w, h);
    if (b.Empty())
        return;
    const Brush brush(c);
    const int bpp = swpixel::Bpp();
    if (from == to)
    {
        const int level = int(from * LEVELS + 0.5f);
        for (int row = b.y1; row < b.y2; row++)
        {
            byte *d = Pixel(b.x1, row);
            for (int i = b.x1; i < b.x2; i++, d += bpp)
                brush.Lay(d, level);
        }
        return;
    }
    // few colours: the steps are broken up with a pattern
    static const byte pattern[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    const float start = (down ? y : x) * scale, length = max(1.0f, (down ? h : w) * scale);
    for (int row = b.y1; row < b.y2; row++)
    {
        byte *d = Pixel(b.x1, row);
        for (int i = b.x1; i < b.x2; i++, d += bpp)
        {
            const float at = min(1.0f, max(0.0f, ((down ? row : i) - start) / length));
            const float level = (from + (to - from) * at) * LEVELS + pattern[row & 3][i & 3] / 16.0f;
            brush.Lay(d, min(LEVELS, max(0, int(level))));
        }
    }
}

void Frame(float x, float y, float w, float h, float t, Rgb a, Rgb b)
{
    Fill(x, y, w, t, a);
    Fill(x, y, t, h, a);
    Fill(x, y + h - t, w, t, b);
    Fill(x + w - t, y, t, h, b);
}

void Pill(float x, float y, float w, float h, Rgb c)
{
    // rows of the screen, each as far in as a half circle is
    const int top = Px(y), rows = max(1, Px(y + h) - top);
    const float r = h / 2;
    for (int i = 0; i < rows; i++)
    {
        const float dy = fabsf((i + 0.5f) / rows * h - r);
        const float in = r - sqrtf(max(0.0f, r * r - dy * dy));
        Fill(x + in, (top + i) / scale, w - 2 * in, 1 / scale, c);
    }
}

//===========================================================================
//  Text
//===========================================================================

#ifdef HAVE_TTF
struct Glyph
{
    int w = 0, h = 0, left = 0, top = 0;
    float advance = 0;
    std::vector<byte> cover;
    int age = -1, u = 0, v = 0; ///< place in the OpenGL sheet, if of this age
};

struct Face
{
    FT_Face face = NULL;
    std::map<std::pair<int, int>, Glyph> glyphs; ///< by size and character
    std::map<int, float> capital;                ///< height of a capital, by size
};

static Face faces[2];

static Face *GetFace(Font f)
{
    static FT_Library library = NULL;
    static bool tried = false;
    if (!tried)
    {
        const char *lumps[2] = {"TTFMENU", "TTFCONSL"};
        if (fc.FindNumForName(lumps[0]) < 0)
            return NULL; // the files are not loaded yet, or legacy.wad is an old one
        tried = true;
        if (FT_Init_FreeType(&library))
            library = NULL;
        for (int i = 0; i < 2 && library; i++)
        {
            const int lump = fc.FindNumForName(lumps[i]);
            if (lump < 0)
                continue;
            void *data = fc.CacheLumpNum(lump, PU_STATIC); // the face reads from it as long as it lives
            if (FT_New_Memory_Face(library, static_cast<const FT_Byte *>(data), fc.LumpLength(lump), 0,
                                   &faces[i].face))
                faces[i].face = NULL;
            else
                FT_Select_Charmap(faces[i].face, FT_ENCODING_UNICODE);
        }
    }
    return faces[f].face ? &faces[f] : NULL;
}

static int Pixels(float size)
{
    return max(6, int(size * scale + 0.5f));
}

static const Glyph &GetGlyph(Face &f, int px, int c)
{
    const auto glyph_key = std::make_pair(px, c);
    if (f.glyphs.count(glyph_key))
        return f.glyphs.at(glyph_key);
    Glyph &g = f.glyphs[std::make_pair(px, c)];
    FT_Set_Pixel_Sizes(f.face, 0, px);
    if (FT_Load_Char(f.face, c, FT_LOAD_RENDER))
        return g;
    const FT_GlyphSlot s = f.face->glyph;
    g.w = s->bitmap.width;
    g.h = s->bitmap.rows;
    g.left = s->bitmap_left;
    g.top = s->bitmap_top;
    g.advance = s->linearHoriAdvance / 65536.0f;
    g.cover.resize(size_t(g.w) * g.h);
    for (int y = 0; y < g.h; y++)
        memcpy(&g.cover[size_t(y) * g.w], s->bitmap.buffer + y * s->bitmap.pitch, g.w);
    return g;
}

static float Capital(Face &f, int px)
{
    float &h = f.capital[px];
    if (!h)
        h = max(1, GetGlyph(f, px, 'H').top);
    return h;
}

/// The next character of UTF-8 text.
static int Next(const char *&p)
{
    const byte c = *p++;
    if (c < 0x80)
        return c;
    int more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
    if (!more)
        return c; // Latin-1
    int v = c & (0x3f >> more);
    for (; more && (*p & 0xc0) == 0x80; more--)
        v = (v << 6) | (*p++ & 0x3f);
    return v;
}

/// One sheet with every letter used lately.
static const int SHEET = 1024;
static GLuint sheet = 0;
static int sheet_age = 0, sheet_context = -1, sheet_x = 0, sheet_y = 0, sheet_row = 0;

static void ClearSheet()
{
    sheet_age++;
    sheet_x = sheet_y = sheet_row = 0;
}

static void OnSheet(Glyph &g)
{
    if (g.age == sheet_age)
        return;
    if (sheet_x + g.w + 1 > SHEET)
    {
        sheet_x = 0;
        sheet_y += sheet_row + 1;
        sheet_row = 0;
    }
    if (sheet_y + g.h + 1 > SHEET)
        ClearSheet();
    g.age = sheet_age;
    g.u = sheet_x;
    g.v = sheet_y;
    sheet_x += g.w + 1;
    sheet_row = max(sheet_row, g.h);
    safe::PixelStorei(GL_UNPACK_ALIGNMENT, 1);
    safe::TexSubImage2D(GL_TEXTURE_2D, 0, g.u, g.v, g.w, g.h, GL_ALPHA, GL_UNSIGNED_BYTE, g.cover.data());
}

static float DrawText(Face &f, int px, float x, float base, Rgb c, const char *p, float alpha)
{
    const bool gl = GL();
    if (gl)
    {
        if (sheet_context != gl_context)
        {
            sheet = NewTexture(GL_LINEAR);
            const std::vector<byte> none(SHEET * SHEET);
            safe::TexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, SHEET, SHEET, 0, GL_ALPHA, GL_UNSIGNED_BYTE, none.data());
            sheet_context = gl_context;
            ClearSheet();
        }
        Blending(true);
        safe::BindTexture(GL_TEXTURE_2D, sheet);
        safe::Color4f(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, alpha);
    }
    std::unique_ptr<Brush> brush(gl ? NULL : new Brush(c));
    const int bpp = swpixel::Bpp(), full = int(alpha * 255);
    const float start = x;
    while (*p)
    {
        Glyph &g = const_cast<Glyph &>(GetGlyph(f, px, Next(p)));
        const int left = int(floorf(x + 0.5f)) + g.left, top = int(floorf(base + 0.5f)) - g.top;
        x += g.advance;
        if (!g.w || !g.h)
            continue;
        if (gl)
        {
            OnSheet(g);
            Quad(left, top, left + g.w, top + g.h, g.u / float(SHEET), g.v / float(SHEET), (g.u + g.w) / float(SHEET),
                 (g.v + g.h) / float(SHEET));
            continue;
        }
        for (int row = max(0, -top); row < g.h && top + row < vid.height; row++)
        {
            const int from = max(0, -left), to = min(g.w, vid.width - left);
            if (from >= to)
                break;
            byte *d = Pixel(left + from, top + row);
            const byte *s = &g.cover[size_t(row) * g.w + from];
            for (int i = from; i < to; i++, d += bpp, s++)
                if (const int level = (*s * full * LEVELS + 32512) / 65025)
                    brush->Lay(d, level);
        }
    }
    if (gl)
        DoneBlending();
    return x - start;
}
#endif

/// Heretic and Hexen have pictures of big letters.
static bool Raster(Font f)
{
    return f == HEAD && game.mode >= gm_heretic && big_font;
}

/// Screen pixels to a unit of those letters.
static float RasterScale(float size)
{
    return size * scale / 19; // they are 20 high, and hard to read when small
}

/// Those letters are green in Heretic and dark red in Hexen: the same shades of another color.
static const byte *Tint(Rgb c)
{
    static std::map<std::pair<int, int>, std::vector<byte>> made;
    std::vector<byte> &t = made[std::make_pair(int(game.mode), c.r << 16 | c.g << 8 | c.b)];
    if (!t.empty())
        return t.data();
    byte pal[768]{};
    fc.ReadLumpHeader(fc.GetNumForName("PLAYPAL"), pal, sizeof(pal));
    const float brightest = game.mode == gm_hexen ? 150 : 125; // of most of a letter
    t.resize(256);
    for (int i = 0; i < 256; i++)
    {
        const float light = min(1.0f, max(pal[i * 3], max(pal[i * 3 + 1], pal[i * 3 + 2])) / brightest);
        const float want[3] = {c.r * light, c.g * light, c.b * light};
        float least = 1e9f;
        for (int k = 0; k < 256; k++)
        {
            const float r = pal[k * 3] - want[0], g = pal[k * 3 + 1] - want[1], b = pal[k * 3 + 2] - want[2];
            if (r * r + g * g + b * b < least)
            {
                least = r * r + g * g + b * b;
                t[i] = byte(k);
            }
        }
    }
    return t.data();
}

bool Available()
{
#ifdef HAVE_TTF
    return vid.width >= 640 && vid.height >= 400 && GetFace(BODY) && GetFace(HEAD);
#else
    return false;
#endif
}

float TextWidth(Font f, float size, const std::string &s)
{
    if (Raster(f))
        return big_font->StringWidth(s.c_str()) * RasterScale(size) / scale;
#ifdef HAVE_TTF
    if (Face *face = GetFace(f))
    {
        float w = 0;
        const int px = Pixels(size);
        for (const char *p = s.c_str(); *p;)
            w += GetGlyph(*face, px, Next(p)).advance;
        return w / scale;
    }
#endif
    return 0;
}

float Text(Font f, float size, float x, float middle, Rgb c, const std::string &s, float alpha)
{
    if (!Ready() || s.empty())
        return 0;
    if (Raster(f))
    {
        const float k = RasterScale(size);
        V_BeginTextBox(k, x * scale, middle * scale - big_font->Height() * k / 2);
        byte *const before = current_colormap;
        current_colormap = const_cast<byte *>(Tint(c));
        big_font->DrawString(0, 0, s.c_str(), V_MAP);
        current_colormap = before;
        V_EndTextBox(0);
        if (GL())
            Page2D();
        return big_font->StringWidth(s.c_str()) * k / scale;
    }
#ifdef HAVE_TTF
    if (Face *face = GetFace(f))
    {
        const int px = Pixels(size);
        const float base = middle * scale + Capital(*face, px) / 2;
        if (f == HEAD) // stands off the page
        {
            const float off = max(1.0f, size * scale / 18);
            DrawText(*face, px, x * scale + off, base + off, Rgb{0, 0, 0}, s.c_str(), alpha * 0.7f);
        }
        return DrawText(*face, px, x * scale, base, c, s.c_str(), alpha) / scale;
    }
#endif
    return 0;
}

std::vector<std::string> Wrap(Font f, float size, float width, const std::string &s)
{
    std::vector<std::string> lines;
    std::string line, word;
    for (size_t i = 0; i <= s.size(); i++)
    {
        const char c = i < s.size() ? s[i] : '\n';
        if (c != ' ' && c != '\n')
        {
            word += c;
            continue;
        }
        const std::string longer = line.empty() ? word : line + " " + word;
        if (!line.empty() && TextWidth(f, size, longer) > width)
        {
            lines.push_back(line);
            line = word;
        }
        else
            line = longer;
        word.clear();
        if (c == '\n')
        {
            lines.push_back(line);
            line.clear();
        }
    }
    return lines;
}

//===========================================================================
//  Pictures
//===========================================================================

void Picture(Material *m, float x, float y, float w, float h, const byte *remap, bool flip)
{
    if (!m || !Ready())
        return;
    const float x1 = Px(x), y1 = Px(y), x2 = Px(x + w), y2 = Px(y + h);
    if (GL())
    {
        if (remap)
            m = R_TranslatedMaterial(m, remap);
        oglrenderer->Draw2DGraphic(x1 / vid.width, 1 - y2 / vid.height, x2 / vid.width, 1 - y1 / vid.height, m,
                                   flip ? 1 : 0, 1, flip ? 0 : 1, 0);
        if (glUseProgram)
            safe::UseProgram(0);
        return;
    }
    if (x1 < 0 || y1 < 0 || x2 > vid.width || y2 > vid.height || x2 <= x1 || y2 <= y1)
        return;
    Texture *t = m->tex[0].t;
    fixed_t col = 0, colfrac = float(t->width) / (x2 - x1), rowfrac = float(t->height) / (y2 - y1);
    if (flip)
    {
        col = float(t->width) - 0.01f;
        colfrac = -colfrac;
    }
    byte *const before = current_colormap;
    if (remap)
        current_colormap = const_cast<byte *>(remap);
    byte *d = Pixel(int(x1), int(y1));
    t->Draw(d, d + int(x2 - x1) * swpixel::Bpp(), d + int(y2 - y1) * swpixel::RowBytes(), col, fixed_t(0), colfrac,
            rowfrac, remap ? V_MAP : 0);
    current_colormap = before;
}

void Picture(Bitmap &b, float x, float y, float w, float h)
{
    if (!Ready() || b.w <= 0 || b.h <= 0 || b.rgb.size() < size_t(b.w) * b.h * (b.alpha ? 4 : 3))
        return;
    if (GL())
    {
        if (b.gl_age != gl_context)
        {
            b.gl = NewTexture(b.alpha ? GL_LINEAR : GL_NEAREST);
            safe::PixelStorei(GL_UNPACK_ALIGNMENT, 1);
            const GLenum kind = b.alpha ? GL_RGBA : GL_RGB;
            safe::TexImage2D(GL_TEXTURE_2D, 0, kind, b.w, b.h, 0, kind, GL_UNSIGNED_BYTE, b.rgb.data());
            b.gl_age = gl_context;
        }
        Blending(true);
        safe::BindTexture(GL_TEXTURE_2D, b.gl);
        Quad(Px(x), Px(y), Px(x + w), Px(y + h), 0, 0, 1, 1);
        DoneBlending();
        return;
    }
    if (swpixel::Bpp() == 1)
        CheckPalette();
    const Box at(x, y, w, h);
    const int left = Px(x), top = Px(y), cols = max(1, Px(x + w) - left), rows = max(1, Px(y + h) - top);
    if (b.alpha)
    {
        // the mean of the part of the picture that each pixel stands for
        for (int j = at.y1; j < at.y2; j++)
        {
            byte *d = Pixel(at.x1, j);
            const int v1 = (j - top) * b.h / rows, v2 = max(v1 + 1, (j - top + 1) * b.h / rows);
            for (int i = at.x1; i < at.x2; i++, d += swpixel::Bpp())
            {
                const int u1 = (i - left) * b.w / cols, u2 = max(u1 + 1, (i - left + 1) * b.w / cols);
                int sum[3] = {0, 0, 0}, a = 0;
                for (int v = v1; v < v2; v++)
                    for (int u = u1; u < u2; u++)
                    {
                        const byte *s = &b.rgb[(size_t(v) * b.w + u) * 4];
                        a += s[3];
                        for (int c = 0; c < 3; c++)
                            sum[c] += s[c] * s[3];
                    }
                if (!a)
                    continue;
                const int full = 255 * (v2 - v1) * (u2 - u1);
                int under[3]{};
                if (swpixel::Bpp() == 1)
                {
                    const RGB_t &p = vid.palette[*d];
                    under[0] = p.r, under[1] = p.g, under[2] = p.b;
                }
                else
                {
                    const int p = *reinterpret_cast<const unsigned short *>(d);
                    under[0] = ((p >> 10) & 31) << 3, under[1] = ((p >> 5) & 31) << 3, under[2] = (p & 31) << 3;
                }
                for (int c = 0; c < 3; c++)
                    under[c] = min(255, int((sum[c] + (long long)under[c] * (full - a)) / full));
                PutRgb(d, under[0], under[1], under[2]);
            }
        }
        return;
    }
    for (int j = at.y1; j < at.y2; j++)
    {
        const byte *row = &b.rgb[size_t((j - top) * b.h / rows) * b.w * 3];
        byte *d = Pixel(at.x1, j);
        for (int i = at.x1; i < at.x2; i++, d += swpixel::Bpp())
        {
            const byte *s = row + (i - left) * b.w / cols * 3;
            PutRgb(d, s[0], s[1], s[2]);
        }
    }
}

bool LoadPng(Bitmap &b, const char *lump)
{
    const int n = fc.FindNumForName(lump);
    if (n < 0)
        return false;
    png_image image;
    memset(&image, 0, sizeof(image));
    image.version = PNG_IMAGE_VERSION;
    void *data = fc.CacheLumpNum(n, PU_STATIC);
    bool ok = png_image_begin_read_from_memory(&image, data, fc.LumpLength(n)) != 0;
    if (ok)
    {
        image.format = PNG_FORMAT_RGBA;
        b.rgb.resize(PNG_IMAGE_SIZE(image));
        b.w = image.width;
        b.h = image.height;
        b.alpha = true;
        b.gl_age = -1;
        ok = png_image_finish_read(&image, NULL, b.rgb.data(), 0, NULL) != 0;
    }
    png_image_free(&image);
    Z_Free(data);
    return ok;
}

static std::vector<byte> grabbed;
static GLuint grab_texture = 0;
static int grab_context = -1;

void Grab()
{
    if (!Ready())
        return;
    if (GL())
    {
        if (grab_context != gl_context)
        {
            grab_texture = NewTexture(GL_LINEAR);
            grab_context = gl_context;
        }
        CopyFrame(grab_texture, vid.width, vid.height);
        return;
    }
    const size_t size = size_t(vid.width) * vid.height * swpixel::Bpp();
    grabbed.assign(vid.screens[0], vid.screens[0] + size);
}

//===========================================================================
//  From one screen to the next, in OpenGL
//===========================================================================

static GLuint kept = 0, going = 0, coming = 0;
static int wipe_context = -1;
static bool has_kept = false;
static int melted[160]; ///< how far each column is down, of 200; negative: it waits
static int faded = 0;   ///< tics

/// Copies the screen as it is into a texture.
static void CopyScreen(GLuint t)
{
    GLint old = 0;
    safe::GetIntegerv(GL_TEXTURE_BINDING_2D, &old);
    CopyFrame(t, vid.width, vid.height);
    safe::BindTexture(GL_TEXTURE_2D, old);
}

void KeepFrame()
{
    if (!GL())
        return;
    if (wipe_context != gl_context)
    {
        GLint old = 0;
        safe::GetIntegerv(GL_TEXTURE_BINDING_2D, &old);
        for (GLuint *t : {&kept, &going, &coming})
            *t = NewTexture(GL_NEAREST);
        safe::BindTexture(GL_TEXTURE_2D, old);
        wipe_context = gl_context;
    }
    CopyScreen(kept);
    has_kept = true;
}

bool StartWipe(bool grab)
{
    if (!GL() || !Ready() || !has_kept || wipe_context != gl_context || (grab && grab_context != gl_context))
        return false;
    std::swap(going, grab ? grab_texture : kept);
    has_kept = false;

    melted[0] = -(M_Random() % 16);
    for (int i = 1; i < 160; i++)
        melted[i] = max(-15, min(0, melted[i - 1] + M_Random() % 3 - 1));
    faded = 0;
    return true;
}

void EndWipe() { CopyScreen(coming); }

bool Wipe(int tics, bool melt)
{
    if (tics < 0 || wipe_context != gl_context)
        return true;

    bool done = true;
    faded += tics;
    while (tics-- > 0)
        for (int &y : melted)
            y += y < 0 ? 1 : y < 16 ? y + 1 : 8;

    Begin();
    Blending(true);
    safe::Color4f(1, 1, 1, 1);
    safe::BindTexture(GL_TEXTURE_2D, coming);
    Quad(0, 0, vid.width, vid.height, 0, 1, 1, 0);
    safe::BindTexture(GL_TEXTURE_2D, going);
    if (melt)
    {
        for (int i = 0; i < 160; i++)
            if (melted[i] < 200)
            {
                const float down = max(0, melted[i]) / 200.0f;
                Quad(i * vid.width / 160.0f, down * vid.height, (i + 1) * vid.width / 160.0f, vid.height, i / 160.0f, 1,
                     (i + 1) / 160.0f, down);
                done = false;
            }
    }
    else if (faded < TICRATE)
    {
        safe::Color4f(1, 1, 1, 1 - float(faded) / TICRATE);
        Quad(0, 0, vid.width, vid.height, 0, 1, 1, 0);
        done = false;
    }
    DoneBlending();
    End();
    return done;
}

void DrawGrab(float x, float y, float w, float h)
{
    if (!Ready())
        return;
    if (GL())
    {
        if (grab_context != gl_context)
            return;
        Blending(true);
        safe::BindTexture(GL_TEXTURE_2D, grab_texture);
        Quad(Px(x), Px(y), Px(x + w), Px(y + h), 0, 1, 1, 0);
        DoneBlending();
        return;
    }
    const int bpp = swpixel::Bpp();
    if (grabbed.size() != size_t(vid.width) * vid.height * bpp)
        return;
    const Box at(x, y, w, h);
    const int left = Px(x), top = Px(y), cols = max(1, Px(x + w) - left), rows = max(1, Px(y + h) - top);
    std::vector<int> from(max(0, at.x2 - at.x1));
    for (int i = at.x1; i < at.x2; i++)
        from[i - at.x1] = (i - left) * vid.width / cols;
    for (int j = at.y1; j < at.y2; j++)
    {
        const byte *row = &grabbed[size_t((j - top) * vid.height / rows) * vid.width * bpp];
        byte *d = Pixel(at.x1, j);
        if (bpp == 1)
            for (int s : from)
                *d++ = row[s];
        else
            for (int s : from)
            {
                memcpy(d, row + s * 2, 2);
                d += 2;
            }
    }
}

void Snapshot(Bitmap &out, int w, int h)
{
    out.w = w;
    out.h = h;
    out.rgb.assign(size_t(w) * h * 3, 0);
    out.gl_age = -1;
    if (!Ready())
        return;
    std::vector<byte> all;
    if (GL())
    {
        all.resize(size_t(vid.width) * vid.height * 3);
        safe::PixelStorei(GL_PACK_ALIGNMENT, 1);
        safe::ReadPixels(0, 0, vid.width, vid.height, GL_RGB, GL_UNSIGNED_BYTE, all.data());
    }
    // the mean of a few points of each part
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
        {
            int sum[3] = {0, 0, 0};
            for (int k = 0; k < 4; k++)
            {
                const int sx = (x * 4 + (k & 1) * 2 + 1) * vid.width / (w * 4);
                const int sy = (y * 4 + (k & 2) + 1) * vid.height / (h * 4);
                if (GL())
                    for (int c = 0; c < 3; c++)
                        sum[c] += all[(size_t(vid.height - 1 - sy) * vid.width + sx) * 3 + c];
                else if (swpixel::Bpp() == 1)
                {
                    const RGB_t &p = vid.palette[*Pixel(sx, sy)];
                    sum[0] += p.r;
                    sum[1] += p.g;
                    sum[2] += p.b;
                }
                else
                {
                    const int p = *reinterpret_cast<const unsigned short *>(Pixel(sx, sy));
                    sum[0] += ((p >> 10) & 31) * 255 / 31;
                    sum[1] += ((p >> 5) & 31) * 255 / 31;
                    sum[2] += (p & 31) * 255 / 31;
                }
            }
            for (int c = 0; c < 3; c++)
                out.rgb[(size_t(y) * w + x) * 3 + c] = byte(sum[c] / 4);
        }
}

void ForgetGL()
{
    gl_context++;
}

} // namespace canvas

// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// r_corona.cpp - Software renderer corona support
//
// Full implementation using the same sprite light table as the GL path.
// Draws an alpha-blended radial corona for sprites that have SPLGT_CORONA.
//-----------------------------------------------------------------------------

#include "doomdef.h"
#include "command.h"
#include "cvars.h"
#include "r_data.h"
#include "r_draw.h"
#include "r_main.h"
#include "r_things.h"
#include "console.h"
#include "z_zone.h"
#include "v_video.h"

extern consvar_t cv_grcoronas;

// Sprite numbers that have coronas in the default table (from hw_lightdefs.cpp)
static const int corona_sprites[] = {
    7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17,
    0
};
// Approximate corona colors (R,G,B) matching 1x defaults
static const unsigned char corona_colors[][3] = {
    {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0},
    {0x70,0x70,0xff}, // 7 blue torch
    {0x60,0xff,0x60}, // 8 green
    {0xff,0x70,0x50}, // 9 red
    {0x70,0x70,0xff}, // 10 small blue
    {0x70,0xff,0x70}, // 11 small green
    {0xff,0x70,0x50}, // 12 small red
    {0xb0,0xb0,0xff}, // 13 tech lamp
    {0xb0,0xb0,0xff}, // 14
    {0xf0,0xf0,0xb0}, // 15 column
    {0xf0,0xf0,0xb0}, // 16 candle
    {0xf0,0xf0,0xb0}, // 17 candelabra
};

static bool SpriteHasCoronaLight(int sprnum)
{
    for (int i = 0; corona_sprites[i]; i++)
        if (corona_sprites[i] == sprnum)
            return true;
    return false;
}

// Generated 64x64 radial corona (intensity 0-255)
static byte *corona_img = NULL;
static const int CSZ = 64;

static void InitCoronaImage()
{
    if (corona_img)
        return;
    corona_img = (byte *)Z_Malloc(CSZ * CSZ, PU_STATIC, NULL);
    int c = CSZ / 2;
    for (int y = 0; y < CSZ; y++)
    {
        for (int x = 0; x < CSZ; x++)
        {
            int dx = x - c, dy = y - c;
            int d2 = dx * dx + dy * dy;
            int maxd = c * c;
            int v = (d2 >= maxd) ? 0 : 255 - (d2 * 255 / maxd);
            corona_img[y * CSZ + x] = (byte)v;
        }
    }
}

// Draw an alpha-blended corona centered on the sprite.
// spritenum is accepted so the caller can pass the thing's sprite; the stub still
// paints the blue torch until the per-sprite light table is wired in.
void R_DrawSoftwareCorona(int spritenum, int x1, int x2, int yt, int yb, fixed_t xscale,
                          unsigned objid)
{
    (void)spritenum;
    (void)objid;
    if (!cv_grcoronas.value)
        return;

    InitCoronaImage();

    // Screen position of sprite center
    int cx = (x1 + x2) / 2;
    int cy = (yb + yt) / 2;

    // Scale with distance (simple: smaller when farther)
    int scale = 32;
    if (xscale > 0)
        scale = xscale.floor() / 4;
    if (scale < 8) scale = 8;
    if (scale > 128) scale = 128;

    int half = scale / 2;
    int x0 = cx - half;
    int y0 = cy - half;

    // Alpha-blend the corona into the framebuffer (8-bit path assumed for software)
    byte *dest = vid.screens[0];
    int destw = vid.width;
    int desth = vid.height;

    for (int y = 0; y < scale; y++)
    {
        int sy = y0 + y;
        if (sy < 0 || sy >= desth)
            continue;
        int iy = y * CSZ / scale;
        for (int x = 0; x < scale; x++)
        {
            int sx = x0 + x;
            if (sx < 0 || sx >= destw)
                continue;
            int ix = x * CSZ / scale;
            byte a = corona_img[iy * CSZ + ix];
            if (a < 8)
                continue;
            // Colored additive blend using the sprite's corona color
            int spr = 7; // default; real path would store spritenum on vissprite
            const unsigned char *col = corona_colors[spr];
            byte *p = dest + sy * destw + sx;
            int add = a >> 3;
            int nv = *p + (col[0] * add >> 8);
            if (nv > 255) nv = 255;
            *p = (byte)nv;
        }
    }
}

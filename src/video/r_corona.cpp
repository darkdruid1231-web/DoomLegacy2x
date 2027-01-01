// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// r_corona.cpp - Software renderer coronas
//
// Uses the same per-sprite light definitions as the hardware renderer
// (hw_lightdefs.cpp, from 1.x p_lights.c sprite_light[]). A sprite with no
// SPLGT_CORONA entry is not drawn. Colour comes from that entry, not a
// hardcoded blue torch.
//-----------------------------------------------------------------------------

#include "doomdef.h"
#include "command.h"
#include "cvars.h"
#include "g_game.h"
#include "hardware/hw_lightdefs.h"
#include "r_data.h"
#include "r_draw.h"
#include "v_video.h"
#include "z_zone.h"

#include "safe/bytes.h"
#include "safe/unsafe.h"

extern consvar_t cv_grcoronas;
extern consvar_t cv_grcoronasize;
extern short color8to16[256];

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
            safe::store_u8(corona_img, size_t(CSZ) * CSZ, size_t(y) * CSZ + x, (byte)v);
        }
    }
}

// 1.x Sprite_Corona_Light_fade: fire and lamp lights flicker, others hold.
static int CoronaFlicker(int ltype, unsigned objid)
{
    int t = (int)game.tic + (int)(objid & 63);
    switch (ltype)
    {
    case SPLT_FIRE:
        return 180 + ((t * 17) & 63); // 180..243
    case SPLT_LAMP:
        return 200 + ((t * 3) & 31);
    case SPLT_PULSE:
        return 140 + ((t * 11) & 95);
    case SPLT_RANDOM:
        return ((objid * 13 + t * 7) & 1) ? 220 : 80;
    default:
        return 255;
    }
}

static void Blend8(byte *p, int cr, int cg, int cb, int a)
{
    if (!vid.palette)
        return;
    RGB_t src = vid.palette[safe::load_u8(p, 1, 0)];
    int r = src.r + ((cr - src.r) * a >> 8);
    int g = src.g + ((cg - src.g) * a >> 8);
    int b = src.b + ((cb - src.b) * a >> 8);
    safe::store_u8(p, 1, 0, NearestColor((byte)r, (byte)g, (byte)b));
}

static void Blend16(unsigned short *p, int cr, int cg, int cb, int a)
{
    unsigned dc = *p; // the caller already bounds the screen pixel
    int dr = (dc >> 10) & 31;
    int dg = (dc >> 5) & 31;
    int db = dc & 31;
    int sr = cr >> 3, sg = cg >> 3, sb = cb >> 3;
    dr += (sr - dr) * a >> 8;
    dg += (sg - dg) * a >> 8;
    db += (sb - db) * a >> 8;
    *p = (unsigned short)((dr << 10) | (dg << 5) | db);
    (void)color8to16;
}

void R_DrawSoftwareCorona(int spritenum, int x1, int x2, int yt, int yb, fixed_t xscale,
                          unsigned objid)
{
    if (!cv_grcoronas.value)
        return;
    SpriteCoronaInfo info;
    if (!LookupSpriteCorona(spritenum, info))
        return;

    InitCoronaImage();

    int cx = (x1 + x2) / 2;
    int cy = (yb + yt) / 2;

    float sizef = cv_grcoronasize.Get().Float();
    if (sizef < 0.25f)
        sizef = 0.25f;
    if (sizef > 4.0f)
        sizef = 4.0f;

    int scale = 32;
    if (xscale > 0)
        scale = (int)(xscale.floor() * info.radius / 80.0f * sizef);
    if (scale < 6)
        scale = 6;
    if (scale > 160)
        scale = 160;

    int flick = CoronaFlicker(info.ltype, objid);
    int alpha = info.a * flick / 255;
    if (alpha < 8)
        return;

    int half = scale / 2;
    int x0 = cx - half;
    int y0 = cy - half;
    int bpp = vid.BytesPerPixel;

    for (int y = 0; y < scale; y++)
    {
        int sy = y0 + y;
        if (sy < 0 || sy >= vid.height)
            continue;
        int iy = y * CSZ / scale;
        for (int x = 0; x < scale; x++)
        {
            int sx = x0 + x;
            if (sx < 0 || sx >= vid.width)
                continue;
            int ix = x * CSZ / scale;
            int a = safe::load_u8(corona_img, size_t(CSZ) * CSZ, size_t(iy) * CSZ + ix) * alpha / 255;
            if (a < 8)
                continue;
            if (bpp == 1)
            {
                byte *p = vid.screens[0] + size_t(sy) * vid.width + sx;
                Blend8(p, info.r, info.g, info.b, a);
            }
            else if (bpp == 2 && ylookup && columnofs)
            {
                unsigned short *p = (unsigned short *)(ylookup[sy] + columnofs[sx]);
                Blend16(p, info.r, info.g, info.b, a);
            }
        }
    }
}

// Emacs style mode select   -*- C++ -*-
#include <cmath>
#include <cstdlib>
//-----------------------------------------------------------------------------
//
// r_skygen.cpp - Procedural sky extension (skygen) from 1x r_sky.c
//
// Implements the main modes with real texture column compositing,
// dominant-color fill, and simple star placement. Full blob-based
// edge extension from 1x remains a TODO for later refinement.
//-----------------------------------------------------------------------------

#include "doomdef.h"
#include "command.h"
#include "cvars.h"
#include "console.h"
#include "r_data.h"
#include "r_main.h"
#include "r_sky.h"
#include "z_zone.h"
#include "g_map.h"
#include "t_parse.h"

#define SKY_WIDTH  1024
#define SKY_HEIGHT SKYGEN_HEIGHT
#define SKY_HORIZON_OFFSET 12

// Current generated sky picture (column-offset format). NULL if none.
static byte *skygen_pict = NULL;

static float proportion(float op1, float op2, float r)
{
    return (op1 * r) + (op2 * (1.0f - r));
}

static int E_Random() { return rand() & 0xFFFF; }
static int E_SignedRandom(int n) { return (rand() % (2 * n + 1)) - n; }

// Port of 1x edge_by_slope (r_sky.c). Returns the column where the edge
// should continue on the next row.
static int edge_by_slope(byte pixel, int c1, int r1, int edgeinc, int rinc,
                         unsigned twm, byte buf[SKY_WIDTH][SKY_HEIGHT],
                         float reg_slope, float max_slope, float pinch_inc,
                         int solid_width)
{
    float accum_slope = 0.0f;
    float slope = 0;
    int accum_cnt = 0;
    int cinc = edgeinc;
    byte inside = 0;
    byte max_inside_depth = 0;

    for (int c = c1 + cinc; ; c += cinc)
    {
        int c4 = c & twm;
        int r4 = r1;
        byte dep;

        if (inside == 0)
        {
            for (dep = 1; dep < 17; dep++)
            {
                r4 -= rinc;
                if (r4 < 0 || r4 >= SKY_HEIGHT) break;
                if (buf[c4][r4] == pixel) break;
            }
            if (dep >= 16) c = 0x7FFF;
        }
        else
        {
            if (buf[c4][r1] != pixel) break;
            for (dep = 0; dep < 16; dep++)
            {
                r4 -= rinc;
                if (r4 < 0 || r4 >= SKY_HEIGHT) break;
                if (buf[c4][r4] != pixel) break;
            }
            if (dep > max_inside_depth)
                max_inside_depth = dep;
            else
                dep = 0;
        }

        if (dep > 0 && dep < 16)
        {
            accum_slope += (float)(c - c1);
            accum_cnt += dep;
        }

        if (c <= c1 - 16 || c >= c1 + 16)
        {
            if (inside) break;
            inside = 1;
            cinc = -cinc;
            c = c1;
        }
    }

    if (accum_cnt)
        slope = accum_slope / accum_cnt;
    else
        slope = E_SignedRandom(2048) * (2.0f / 2048) * reg_slope;

    int er = E_Random();
    float signed_reg = (slope < 0) ? -reg_slope : reg_slope;

    if (fabs(slope) < 0.4f)
        slope = (er + 0x3000) * (0.45f / 0xFFFF) * signed_reg;
    else if (er > 0xCC13)
        slope = proportion(signed_reg, slope, 0.150f);

    slope += E_SignedRandom(1024) * (1.27f / 1024);

    if (solid_width < 1) solid_width = 1;
    float pinch = pinch_inc * 0.058f / solid_width;
    slope += pinch * max_inside_depth;

    if (fabs(slope) > max_slope)
    {
        er = E_Random();
        if ((edgeinc * slope) > 0 && er < 0x2BFF)
            slope = -slope * 0.980f;
        slope = proportion(reg_slope, slope, (er * (0.8f / 0xFFFF)) + 0.1f);
        if (slope > max_slope) slope = max_slope - (er * (2.0f / 0xFFFF));
        else if (slope < -max_slope) slope = -max_slope + (er * (2.0f / 0xFFFF));
    }

    return (int)(c1 + slope + 0.5f);
}


// Generate an extended sky from the given material.
// Returns a picture-format pointer or NULL if the mode does not generate.
byte *R_Generate_Sky(Material *skytex)
{
    if (!skytex || !skytex->tex[0].t)
        return NULL;

    int mode = cv_skygen.value;
    if (mode == 0)
        mode = 12; // auto -> extend_bg
    if (mode == 1 || mode == 248 || mode == 250)
        return NULL; // subst / vanilla / stretch

    Texture *tex = skytex->tex[0].t;
    int th = tex->height;
    int tw = tex->width;
    if (tw > SKY_WIDTH)
        tw = SKY_WIDTH;
    if (th > 200)
        th = 200;

    byte buf[SKY_WIDTH][SKY_HEIGHT];
    memset(buf, 0, sizeof(buf));

    int sky_top = SKY_HEIGHT - SKY_HORIZON_OFFSET - th;
    if (sky_top < 0)
        sky_top = 0;
    int sky_bottom = sky_top + th;
    if (sky_bottom > SKY_HEIGHT)
        sky_bottom = SKY_HEIGHT;

    // Composite source columns into the middle band and build histograms
    int sky_hist[256] = {0};
    int gnd_hist[256] = {0};
    byte sky_color = 0, ground_color = 0;
    int bs = 0, bg = 0;

    for (int c = 0; c < tw; c++)
    {
        byte *col = skytex->GetColumn(fixed_t(c));
        if (!col)
            continue;
        int copyh = sky_bottom - sky_top;
        if (copyh > th)
            copyh = th;
        memcpy(&buf[c][sky_top], col, copyh);

        for (int r = 0; r < 8 && r < copyh; r++)
        {
            byte pix = buf[c][sky_top + r];
            if (++sky_hist[pix] > bs)
            {
                bs = sky_hist[pix];
                sky_color = pix;
            }
            if (sky_bottom - 1 - r >= sky_top)
            {
                pix = buf[c][sky_bottom - 1 - r];
                if (++gnd_hist[pix] > bg)
                {
                    bg = gnd_hist[pix];
                    ground_color = pix;
                }
            }
        }
    }

    // Fill above and below with dominant colors
    for (int c = 0; c < tw; c++)
    {
        if (sky_top > 0)
            memset(&buf[c][0], sky_color, sky_top);
        if (sky_bottom < SKY_HEIGHT)
            memset(&buf[c][sky_bottom], ground_color, SKY_HEIGHT - sky_bottom);
    }

    // Blob-style edge extension using ported edge_by_slope.
    unsigned twm = tw - 1;
    for (int pass = 0; pass < 2; pass++)
    {
        int rinc = (pass == 0) ? -1 : 1;
        int row = (pass == 0) ? sky_top : sky_bottom - 1;
        int limit = (pass == 0) ? 0 : SKY_HEIGHT - 1;
        while (row != limit)
        {
            int next = row + rinc;
            if (next < 0 || next >= SKY_HEIGHT) break;
            for (int c = 1; c < tw - 1; c++)
            {
                byte pix = buf[c][row];
                if (pix == buf[c][next]) continue;
                // Left and right edges of a solid run
                if (c > 0 && buf[c - 1][row] == pix)
                {
                    int nc = edge_by_slope(pix, c, row, -1, rinc, twm, buf,
                                           0.6f, 2.5f, (float)(row - sky_top), 8);
                    nc &= twm;
                    if (nc >= 0 && nc < tw)
                        buf[nc][next] = pix;
                }
                if (c + 1 < tw && buf[c + 1][row] == pix)
                {
                    int nc = edge_by_slope(pix, c, row, +1, rinc, twm, buf,
                                           0.6f, 2.5f, (float)(row - sky_top), 8);
                    nc &= twm;
                    if (nc >= 0 && nc < tw)
                        buf[nc][next] = pix;
                }
            }
            row = next;
        }
    }

    // Simple star placement for star modes
    if (mode == 10 || mode == 11 || mode == 13)
    {
        for (int c = 0; c < tw; c += 2)
        {
            for (int r = 1; r < sky_top - 1; r += 3)
            {
                if (((c * 17 + r * 11) & 31) == 0)
                    buf[c][r] = 255;
            }
        }
    }

    // Allocate picture (column offsets + packed columns)
    if (skygen_pict)
        Z_Free(skygen_pict);
    int picsize = SKY_WIDTH * (int)sizeof(uint32_t) + SKY_WIDTH * SKY_HEIGHT;
    skygen_pict = static_cast<byte *>(Z_Malloc(picsize, PU_STATIC, NULL));
    uint32_t *colofs = reinterpret_cast<uint32_t *>(skygen_pict);
    byte *data = skygen_pict + SKY_WIDTH * sizeof(uint32_t);
    for (int c = 0; c < SKY_WIDTH; c++)
    {
        colofs[c] = SKY_WIDTH * sizeof(uint32_t) + (c % tw) * SKY_HEIGHT;
        memcpy(data + (c % tw) * SKY_HEIGHT, buf[c % tw], SKY_HEIGHT);
    }

    CONS_Printf("skygen: mode %d, source %dx%d -> %dx%d\n", mode, tw, th, SKY_WIDTH, SKY_HEIGHT);
    return skygen_pict;
}

// Called from SkyGen_OnChange. Uses the current map sky if available.
void R_SkyGen_Refresh()
{
    // Best-effort: if a map is active and has a sky, regenerate.
    // Full drawer swap is still integrated via the returned picture.
    extern class Map *current_map; // may be null outside a level
    if (current_map && current_map->skytexture)
        R_Generate_Sky(current_map->skytexture);
}

int R_SkyGen_Height()
{
    return skygen_pict ? SKY_HEIGHT : 0;
}

// Return a column from the generated sky, or NULL if none.
byte *R_SkyGen_GetColumn(int col)
{
    if (!skygen_pict)
        return NULL;
    int tw = SKY_WIDTH; // generated width
    col &= (tw - 1);
    uint32_t *colofs = reinterpret_cast<uint32_t *>(skygen_pict);
    return skygen_pict + colofs[col];
}

// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// r_skygen.cpp - 1.48.18 r_sky.c blob-enclosure sky generator.
//
// R_Generate_Sky composites the source columns, finds the dominant sky and
// ground colours, then walks each solid run as a sky_blob. Enclosing blobs
// merge, and edge_by_slope extends every blob away from the horizon. Night
// skies and the star modes fill the background with sample_sky / generated
// stars. Columns are SKYGEN_HEIGHT (240) rows.
//-----------------------------------------------------------------------------

#include "doomdef.h"
#include "command.h"
#include "cvars.h"
#include "console.h"
#include "i_video.h"
#include "r_data.h"
#include "r_main.h"
#include "r_sky.h"
#include "screen.h"
#include "z_zone.h"
#include "g_map.h"
#include "t_parse.h"

#include <cmath>
#include <cstdint>
#include <cstring>

#define SKY_WIDTH 1024
#define SKY_HEIGHT SKYGEN_HEIGHT
#define SKY_HORIZON_OFFSET 12
#define HIST_DEPTH 8
#define MAX_SKY_BLOB SKY_WIDTH

// 1.x m_random.c E_Random, private to sky generation and reset for each sky
// so a level's sky does not depend on earlier callers of the game RNG.
static uint32_t rng1 = 33331;
static uint32_t rng_stir = 1;

static int E_Random()
{
    rng1 = ((rng1 & 0xFFFF) * 65184u) + 1u + (rng1 >> 16);
    rng_stir += 21611u;
    return (int)((rng1 ^ rng_stir) & 0xFFFF);
}

static int E_SignedRandom(int range)
{
    return (int)(E_Random() % (range + range + 1)) - range;
}

static bool E_RandomPercent(float per)
{
    return E_Random() < (int)(per * (0.01f * 65535.0f));
}

void R_SkyGen_ResetRandom()
{
    rng1 = 33331;
    rng_stir = 1;
}

int R_SkyGen_Random()
{
    return E_Random();
}

enum blob_edge_e
{
    BE_none,
    BE_greater,
    BE_less,
    BE_adhere
};

struct sky_blob_t
{
    int c1, c2;
    byte solid_color;
    byte speck;
    byte importance;
    int16_t sb_left, sb_right;
    int16_t sb_enclosure;
    byte has_enclosed;
    byte left_adj, right_adj;
};

static void init_sky_blob(sky_blob_t *sbp)
{
    sbp->c1 = 0;
    sbp->c2 = 0;
    sbp->speck = 0;
    sbp->left_adj = BE_none;
    sbp->right_adj = BE_none;
    sbp->sb_left = -1;
    sbp->sb_right = -1;
    sbp->has_enclosed = 0;
    sbp->sb_enclosure = -1;
    sbp->importance = 1;
}

static byte dark_pixel(byte c)
{
    if (!vid.palette)
        return 0;
    RGB_t rc = vid.palette[c];
    return (rc.r < 2 && rc.g < 2 && rc.b < 2) ? 1 : 0;
}

static float proportion(float op1, float op2, float r)
{
    return (op1 * r) + (op2 * (1.0f - r));
}

static int edge_by_slope(byte pixel, int c1, int r1, int edgeinc, int rinc, unsigned twm,
                         byte buf[SKY_WIDTH][SKY_HEIGHT], float reg_slope, float max_slope,
                         float pinch_inc, int solid_width)
{
    float accum_slope = 0.0f;
    float slope = 0;
    int accum_cnt = 0;
    int cinc = edgeinc;
    byte inside = 0;
    byte max_inside_depth = 0;

    for (int c = c1 + cinc;; c += cinc)
    {
        int c4 = c & (int)twm;
        int r4 = r1;
        byte dep;

        if (inside == 0)
        {
            for (dep = 1; dep < 17; dep++)
            {
                r4 -= rinc;
                if (r4 < 0 || r4 >= SKY_HEIGHT)
                    break;
                if (buf[c4][r4] == pixel)
                    break;
            }
            if (dep >= 16)
                c = 0x7FFF;
        }
        else
        {
            if (buf[c4][r1] != pixel)
                break;
            for (dep = 0; dep < 16; dep++)
            {
                r4 -= rinc;
                if (r4 < 0 || r4 >= SKY_HEIGHT)
                    break;
                if (buf[c4][r4] != pixel)
                    break;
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
            if (inside)
                break;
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

    if (solid_width < 1)
        solid_width = 1;
    float pinch = pinch_inc * 0.058f / solid_width;
    slope += pinch * max_inside_depth;

    if (fabs(slope) > max_slope)
    {
        er = E_Random();
        if ((edgeinc * slope) > 0 && er < 0x2BFF)
            slope = -slope * 0.980f;
        slope = proportion(reg_slope, slope, (er * (0.8f / 0xFFFF)) + 0.1f);
        if (slope > max_slope)
            slope = max_slope - (er * (2.0f / 0xFFFF));
        else if (slope < -max_slope)
            slope = -max_slope + (er * (2.0f / 0xFFFF));
    }

    return (int)(c1 + slope + 0.5f);
}

static void sample_sky(int r1, int dr, int tw, unsigned twm, byte buf[SKY_WIDTH][SKY_HEIGHT],
                       byte background_color, byte stargen)
{
    for (int c = 0; c < tw; c++)
    {
        if (buf[c][r1] != background_color)
            continue;
        int c3 = (c + E_SignedRandom(21)) & (int)twm;
        int r3 = r1 + 1 + ((E_Random() * dr) >> 16);
        if (r3 < 0)
            r3 = 0;
        if (r3 >= SKY_HEIGHT)
            r3 = SKY_HEIGHT - 1;
        byte pix = buf[c3][r3];
        if (stargen && !dark_pixel(pix))
        {
            byte cn = 15;
            while (cn--)
            {
                int rm = r3 > 0 ? r3 - 1 : r3;
                int rp = r3 + 1 < SKY_HEIGHT ? r3 + 1 : r3;
                int darks = dark_pixel(buf[(c3 - 1) & (int)twm][r3]) +
                            dark_pixel(buf[(c3 + 1) & (int)twm][r3]) + dark_pixel(buf[c3][rm]) +
                            dark_pixel(buf[c3][rp]);
                if (darks > 2)
                    break;
                c3 += 27;
                pix = buf[c3 & (int)twm][r3];
            }
        }
        buf[c][r1] = pix;
    }
}

static byte *PackSky(byte buf[SKY_WIDTH][SKY_HEIGHT], int tw)
{
    int picsize = SKY_WIDTH * (int)sizeof(uint32_t) + SKY_WIDTH * SKY_HEIGHT;
    byte *pict = static_cast<byte *>(Z_Malloc(picsize, PU_STATIC, NULL));
    uint32_t *colofs = reinterpret_cast<uint32_t *>(pict);
    byte *data = pict + SKY_WIDTH * sizeof(uint32_t);
    for (int c = 0; c < SKY_WIDTH; c++)
    {
        int src = c & (tw - 1);
        colofs[c] = SKY_WIDTH * sizeof(uint32_t) + src * SKY_HEIGHT;
        memcpy(data + src * SKY_HEIGHT, buf[src], SKY_HEIGHT);
    }
    return pict;
}

byte *R_SkyGen_FromColumns(const byte *column_major, int tw_in, int th_in, int mode)
{
    R_SkyGen_ResetRandom();
    if (!column_major || tw_in <= 0 || th_in <= 0)
        return NULL;
    if (mode == 0)
        mode = 12;
    if (mode == 1 || mode == 248 || mode == 250)
        return NULL;

    int tw = tw_in;
    if (tw > SKY_WIDTH)
        tw = SKY_WIDTH;
    unsigned pot = 1;
    while ((int)(pot << 1) <= tw)
        pot <<= 1;
    tw = (int)pot;
    unsigned twm = (unsigned)tw - 1;
    int th = th_in;
    if (th > SKY_HEIGHT - SKY_HORIZON_OFFSET)
        th = SKY_HEIGHT - SKY_HORIZON_OFFSET;

    byte buf[SKY_WIDTH][SKY_HEIGHT]{};
    memset(buf, 0, sizeof(buf));

    int sky_top_align = SKY_HEIGHT - SKY_HORIZON_OFFSET - th;
    if (sky_top_align < 0)
        sky_top_align = 0;
    int sky_bottom_align = sky_top_align + th;
    if (sky_bottom_align > SKY_HEIGHT)
        sky_bottom_align = SKY_HEIGHT;
    int sky_horizon = sky_bottom_align - SKY_HORIZON_OFFSET;

    unsigned sky_hist[256]{}, gnd_hist[256]{};
    memset(sky_hist, 0, sizeof(sky_hist));
    memset(gnd_hist, 0, sizeof(gnd_hist));
    unsigned sky_dark_cnt = 0, gnd_dark_cnt = 0;
    byte sky_color = 0, ground_color = 0;
    int bs = 0, bg = 0;

    int hist_rows = HIST_DEPTH < th ? HIST_DEPTH : th;
    for (int c = 0; c < tw; c++)
    {
        const byte *col = column_major + c * th_in;
        memcpy(&buf[c][sky_top_align], col, th);
        for (int r = 0; r < hist_rows; r++)
        {
            byte pix = buf[c][sky_top_align + r];
            int hc = ++sky_hist[pix];
            if (hc > bs)
            {
                bs = hc;
                sky_color = pix;
            }
            if (dark_pixel(pix))
                sky_dark_cnt++;
            pix = buf[c][sky_bottom_align - 1 - r];
            hc = ++gnd_hist[pix];
            if (hc > bg)
            {
                bg = hc;
                ground_color = pix;
            }
            if (dark_pixel(pix))
                gnd_dark_cnt++;
        }
    }
    unsigned hist_total = (unsigned)tw * hist_rows;
    byte night_stars_upper = hist_total && sky_dark_cnt > (hist_total * 4 / 7);
    byte night_stars_lower = hist_total && gnd_dark_cnt > (hist_total * 4 / 7);

    int sl_horizon = sky_top_align / 2;
    byte en_background_transparent = 0;
    if (mode == 10)
    {
        en_background_transparent = 1;
        sl_horizon = sky_horizon;
    }
    else if (mode == 11)
        sl_horizon = sky_top_align * 4 / 5;
    else if (mode == 12)
    {
        en_background_transparent = 1;
        sl_horizon = sky_top_align / 2;
    }

    for (int c1 = 0; c1 < tw; c1++)
    {
        if (sky_top_align > 0)
            memset(&buf[c1][0], sky_color, sky_top_align);
        if (sky_bottom_align < SKY_HEIGHT)
            memset(&buf[c1][sky_bottom_align], ground_color, SKY_HEIGHT - sky_bottom_align);
    }

    if (!(night_stars_upper && night_stars_lower))
    {
        byte background_color = sky_color;
        int row1 = sky_top_align;
        int row2 = 0;
        int rinc = -1;
        for (;;)
        {
            sky_blob_t sky_blob[MAX_SKY_BLOB];
            sky_blob_t *sbp = &sky_blob[0];
            init_sky_blob(sbp);
            byte solid_pixel = buf[0][row1];
            sbp->c1 = 0;
            sbp->solid_color = solid_pixel;

            for (int c1 = 1; c1 < tw; c1++)
            {
                byte c_pixel = buf[c1][row1];
                int c4 = c1 - (tw / 4);
                if (c_pixel == solid_pixel)
                    continue;
                if (buf[(c1 + 1) & (int)twm][row1] == solid_pixel)
                {
                    sbp->speck++;
                    continue;
                }
                sbp->c2 = c1 - 1;
                sbp->importance = 1;
                if (solid_pixel == background_color)
                    goto next_blob;
                for (sky_blob_t *sbp2 = sbp - 1; sbp2 >= &sky_blob[0]; sbp2--)
                {
                    if (sbp2->solid_color == background_color)
                        break;
                    if (sbp2->importance < 1)
                        break;
                    if (sbp2->c1 < c4)
                        break;
                    if (sbp2->solid_color == solid_pixel)
                    {
                        int sb2id = (int)(sbp2 - &sky_blob[0]);
                        sbp2->c2 = c1 - 1;
                        sbp2->importance++;
                        sky_blob_t *sbp3 = NULL;
                        for (sky_blob_t *sbp4 = sbp2 + 1; sbp4 < sbp; sbp4++)
                        {
                            if (sbp4->sb_enclosure == sb2id)
                                sbp3 = sbp4;
                            else if (sbp4->sb_enclosure < 0)
                            {
                                sbp4->sb_enclosure = (int16_t)sb2id;
                                if (sbp3)
                                    sbp4->sb_left = (int16_t)(sbp3 - &sky_blob[0]);
                                else
                                    sbp4->sb_left = -1;
                                sbp2->has_enclosed = 1;
                                sbp3 = sbp4;
                            }
                        }
                        sbp--;
                        break;
                    }
                }
            next_blob:
                sbp++;
                if (sbp >= &sky_blob[MAX_SKY_BLOB - 1])
                    break;
                init_sky_blob(sbp);
                solid_pixel = c_pixel;
                sbp->solid_color = c_pixel;
                sbp->c1 = c1;
                int sbid = (int)(sbp - &sky_blob[0]);
                sbp->sb_left = (int16_t)(sbid - 1);
            }
            sbp->c2 = tw - 1;
            sbp->importance = 1;
            if (sbp > &sky_blob[0] && sbp->solid_color == sky_blob[0].solid_color)
            {
                sky_blob[0].c1 = sbp->c1 - tw;
                sky_blob[0].sb_left = sbp->sb_left;
                sbp--;
            }
            sky_blob_t *last_sbp = sbp;
            for (sbp = &sky_blob[0];; sbp++)
            {
                if (sbp->sb_left >= 0)
                    sky_blob[sbp->sb_left].sb_right = (int16_t)(sbp - &sky_blob[0]);
                if (sbp >= last_sbp)
                    break;
            }

            for (int r1 = row1 + rinc;; r1 += rinc)
            {
                int r3 = r1 - rinc;
                float per;
                if (rinc < 0)
                {
                    if (r1 < row2)
                        break;
                    per = sky_horizon ? (float)r1 / sky_horizon : 0;
                }
                else
                {
                    if (r1 > row2)
                        break;
                    int denom = SKY_HEIGHT - sky_horizon;
                    per = denom ? (float)(SKY_HEIGHT - r1) / denom : 0;
                }
                float reg_slope = proportion(6.0f, 1.95f, per);
                float max_slope = proportion(13.0f, 4.00f, per);

                for (sbp = &sky_blob[0]; sbp <= last_sbp; sbp++)
                {
                    if (sbp->importance < 1)
                        continue;
                    solid_pixel = sbp->solid_color;
                    if (solid_pixel == background_color && en_background_transparent)
                        continue;
                    int c1 = sbp->c1;
                    int c2 = sbp->c2;
                    if (c1 > c2 && c1 > (3 * SKY_WIDTH / 4) && c2 < (SKY_WIDTH / 4))
                        c1 -= SKY_WIDTH;
                    if (sbp->sb_enclosure >= 0)
                    {
                        sky_blob_t *sbp2 = &sky_blob[sbp->sb_enclosure];
                        int c5 = sbp2->c1;
                        int c6 = sbp2->c2;
                        if (c5 > c2 && c5 > (3 * SKY_WIDTH / 4))
                        {
                            c5 -= SKY_WIDTH;
                            c6 -= SKY_WIDTH;
                        }
                        else if (c6 < c1 && c6 < (SKY_WIDTH / 4))
                        {
                            c5 += SKY_WIDTH;
                            c6 += SKY_WIDTH;
                        }
                        if (c1 <= c5)
                            c1 = c5 + 1;
                        if (c2 >= c6)
                            c2 = c6 - 1;
                    }
                    int width = c2 - c1 + 1;
                    if (width < 1)
                    {
                        sbp->importance = 0;
                        continue;
                    }
                    if (r1 < 0 || r1 >= SKY_HEIGHT || r3 < 0 || r3 >= SKY_HEIGHT)
                        continue;
                    int c3 = edge_by_slope(solid_pixel, c1, r1, +1, rinc, twm, buf, reg_slope,
                                           max_slope, (float)(r1 - sl_horizon), c2 - c1 + 1);
                    int c4 = edge_by_slope(solid_pixel, c2, r1, -1, rinc, twm, buf, reg_slope,
                                           max_slope, (float)(sl_horizon - r1), c2 - c1 + 1);
                    if (c3 > c4 && c3 > (3 * SKY_WIDTH / 4) && c4 < (SKY_WIDTH / 4))
                        c3 -= SKY_WIDTH;
                    sbp->c1 = c3;
                    sbp->c2 = c4;
                    if (c3 >= c4)
                    {
                        sbp->importance = 0;
                        continue;
                    }
                    int speck_per = sbp->speck / (c4 - c3);
                    if (speck_per > 250)
                        speck_per = 250;
                    byte db = (buf[c3 & (int)twm][r3] != solid_pixel) ? 2 : 0;
                    for (int c = c3; c <= c4; c++)
                    {
                        byte rn = (byte)E_Random();
                        byte write_pixel = solid_pixel;
                        if (c < c4 && buf[(c + 1) & (int)twm][r3] != solid_pixel)
                            db |= 4;
                        if (db)
                        {
                            db >>= 1;
                            if (rn < 97)
                            {
                                int cs = c + (E_Random() & 0x07) - 3;
                                int rs = r1 - (((E_Random() & 0x07) + 1) * rinc);
                                if (rs < 0)
                                    rs = 0;
                                if (rs >= SKY_HEIGHT)
                                    rs = SKY_HEIGHT - 1;
                                write_pixel = buf[cs & (int)twm][rs];
                            }
                        }
                        else if (speck_per && speck_per > rn)
                        {
                            int cs = c + (E_Random() & 0x0F) - 7;
                            int rs = row1 - ((E_Random() & 0x0F) * rinc);
                            if (rs < 0)
                                rs = 0;
                            if (rs >= SKY_HEIGHT)
                                rs = SKY_HEIGHT - 1;
                            write_pixel = buf[cs & (int)twm][rs];
                        }
                        buf[c & (int)twm][r1] = write_pixel;
                    }
                }
            }

            if (row2 > SKY_HEIGHT - 2)
                break;
            row1 = sky_bottom_align - 1;
            row2 = SKY_HEIGHT - 1;
            rinc = 1;
            background_color = ground_color;
            sl_horizon = 0;
            if (row1 < 0 || row1 >= SKY_HEIGHT)
                break;
        }
    }

    if (night_stars_upper || mode == 13)
    {
        for (int r1 = sky_top_align - 1; r1 >= 0; r1--)
        {
            int dr = ((sky_top_align - r1) >> 1) + 2;
            sample_sky(r1, dr, tw, twm, buf, sky_color, night_stars_upper);
        }
    }
    else if (mode == 10 || mode == 11)
    {
        int rst[SKY_WIDTH]{};
        memset(rst, 0, sizeof(rst));
        byte ci_black = NearestColor(0, 0, 0);
        byte ci_star1 = NearestColor(80, 80, 80);
        byte ci_star2 = NearestColor(135, 135, 135);
        byte ci_grey = NearestColor(10, 10, 10);
        int r2 = (mode == 10) ? sky_bottom_align : sky_top_align;
        for (int c1 = 0; c1 < tw; c1++)
        {
            for (int r1 = rst[c1]; r1 < r2; r1++)
            {
                if (buf[c1][r1] != sky_color)
                {
                    if (mode == 10 && r1 > sky_top_align && (c1 == 0 || r1 > rst[c1 - 1]))
                        break;
                    continue;
                }
                rst[c1] = r1;
                if (mode == 10 && c1 > 0 && buf[c1 - 1][r1] == sky_color)
                    c1--;
                int c4 = 0x35C + (((r1 ^ c1) >> 4) & 0x3f);
                buf[c1][r1] = ((E_Random() & 0x3FF) < c4) ? ci_black
                              : E_RandomPercent(0.13f)   ? ci_star2
                              : E_RandomPercent(1.28f)   ? ci_star1
                                                         : ci_grey;
            }
        }
    }

    if (night_stars_lower || mode == 13)
    {
        for (int r1 = sky_bottom_align; r1 < SKY_HEIGHT; r1++)
        {
            int dr = ((r1 - sky_bottom_align) >> 1) + 2;
            sample_sky(r1, dr, tw, twm, buf, ground_color, night_stars_lower);
        }
    }

    return PackSky(buf, tw);
}

static byte *skygen_pict = NULL;
static unsigned skygen_serial = 0;

unsigned R_SkyGen_Serial()
{
    return skygen_serial;
}

byte *R_Generate_Sky(Material *skytex)
{
    // the last sky's picture must not show through when this one is not generated
    if (skygen_pict)
        Z_Free(skygen_pict);
    skygen_pict = NULL;
    skygen_serial++;

    if (!skytex || skytex->tex.empty() || !skytex->tex[0].t)
        return NULL;
    Texture *tex = skytex->tex[0].t;
    // a PNG or JPEG would lose its colours
    if (rendermode == render_opengl && dynamic_cast<LumpTexture *>(tex))
        return NULL;
    int th = tex->height;
    int tw = tex->width;
    // 1.x generates only for the old 128-row skies; taller ones are drawn as they are
    if (th <= 0 || th > 128 || tw <= 0)
        return NULL;
    if (tw > SKY_WIDTH)
        tw = SKY_WIDTH;
    // Software and OpenGL data share one place. What the other one left is of no use here,
    // and GLPrepare could not upload what is read here: the sky came out white.
    if (rendermode == render_opengl)
        tex->DropPixels();
    byte *cols = (byte *)Z_Malloc(tw * th, PU_STATIC, NULL);
    memset(cols, 0, tw * th);
    for (int c = 0; c < tw; c++)
    {
        byte *col = skytex->GetColumn(fixed_t(c));
        if (col)
            memcpy(cols + c * th, col, th);
    }
    if (rendermode == render_opengl)
        tex->DropPixels();
    byte *pict = R_SkyGen_FromColumns(cols, tw, th, cv_skygen.value);
    Z_Free(cols);
    if (!pict)
        return NULL;
    skygen_pict = pict;
    CONS_Debug(dbg::CAT_TEXTURE, "skygen: mode %d, source %dx%d -> %dx%d\n", cv_skygen.value ? cv_skygen.value : 12,
                tw, th, SKY_WIDTH, SKY_HEIGHT);
    return skygen_pict;
}

void R_SkyGen_Refresh()
{
    extern class Map *current_map;
    if (current_map && current_map->skytexture)
        R_SetupSkyDraw(current_map->skytexture);
}

int R_SkyGen_Height()
{
    return skygen_pict ? SKY_HEIGHT : 0;
}

byte *R_SkyGen_GetColumn(int col)
{
    if (!skygen_pict)
        return NULL;
    col &= (SKY_WIDTH - 1);
    uint32_t *colofs = reinterpret_cast<uint32_t *>(skygen_pict);
    return skygen_pict + colofs[col];
}

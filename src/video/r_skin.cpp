// Emacs style mode select   -*- C++ -*-
// Skin colour translation. The S_SKIN loader lives in r_sprite.cpp; this builds
// the colormap that loader stores on skin_t.
#include "doomdef.h"
#include "r_sprite.h"
#include "z_zone.h"
#include "g_game.h"
#include "r_data.h"
#include "r_draw.h"
#include "v_video.h"
#include "w_wad.h"
#include <cctype>
#include <math.h>
#include <cstring>
#include <map>
#include <vector>

#include "safe/cstr.h"

static int RampStart(const char *name)
{
    if (!safe::strcasecmp(name, "red"))
        return 0x20;
    if (!safe::strcasecmp(name, "brown"))
        return 0x40;
    if (!safe::strcasecmp(name, "gray") || !safe::strcasecmp(name, "grey"))
        return 0x60;
    if (!safe::strcasecmp(name, "lightred"))
        return 0xb0;
    if (!safe::strcasecmp(name, "blue") || !safe::strcasecmp(name, "lightblue"))
        return 0xc0;
    if (!safe::strcasecmp(name, "yellow"))
        return 0xe0;
    return -1;
}

static void MapGreen(byte *map, int dest)
{
    for (int i = 0; i < 16; i++)
        map[112 + i] = (byte)(dest + i);
}

static bool ApplyRange(byte *map, const char *spec)
{
    int a = 0, b = 0, c = 0, d = 0;
    if (sscanf(spec, "%d:%d=%d:%d", &a, &b, &c, &d) != 4)
        return false;
    if (a < 0 || b > 255 || c < 0 || d > 255 || b < a || d < c)
        return false;
    int srcn = b - a;
    int dstn = d - c;
    for (int i = 0; i <= srcn; i++)
    {
        int di = dstn ? (i * dstn / srcn) : 0;
        map[a + i] = (byte)(c + di);
    }
    return true;
}

byte *R_BuildSkinTranslation(const char *text)
{
    if (!text)
        return NULL;
    byte *map = (byte *)Z_Malloc(256, PU_STATIC, NULL);
    for (int i = 0; i < 256; i++)
        map[i] = (byte)i;
    bool any = false;

    const char *p = text;
    while (*p)
    {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
            p++;
        char key[32]{}, val[64]{};
        int k = 0, v = 0;
        while (*p && *p != '=' && *p != ' ' && *p != '\t' && *p != '\n' && k < 31)
            key[k++] = *p++;
        key[k] = 0;
        while (*p == ' ' || *p == '\t' || *p == '=')
            p++;
        while (*p && *p != '\n' && *p != '\r' && v < 63)
            val[v++] = *p++;
        val[v] = 0;
        while (v > 0 && (val[v - 1] == ' ' || val[v - 1] == '\t'))
            val[--v] = 0;
        if (!key[0])
            continue;
        int ramp = -1;
        if (!safe::strcasecmp(key, "translation") || !safe::strcasecmp(key, "color") || !safe::strcasecmp(key, "colour"))
            ramp = RampStart(val);
        if (ramp >= 0)
        {
            MapGreen(map, ramp);
            any = true;
        }
        else if (!safe::strcasecmp(key, "translation") && ApplyRange(map, val))
            any = true;
    }
    if (!any)
    {
        Z_Free(map);
        return NULL;
    }
    return map;
}

//==========================================================================
//  Players who are no human
//==========================================================================

/// The part of a monster that takes the player's color: up to three ranges of the palette.
/// Eyes, teeth, blood, metal and weapons stay as they are.
struct species_t
{
    const char *sprite;
    byte range[3][2];
};

static const species_t doom_species[] = {
    {"POSS", {{128, 159}, {9, 12}}},
    {"SPOS", {{24, 47}}},
    {"CPOS", {{32, 47}}},
    {"SSWV", {{192, 207}, {240, 246}}},
    {"TROO", {{64, 79}}},
    {"SARG", {{16, 47}}},
    {"SKUL", {{64, 79}, {128, 151}}},
    {"HEAD", {{168, 191}}},
    {"BOSS", {{16, 47}}},
    {"BOS2", {{48, 79}, {128, 151}}},
    {"SKEL", {{64, 79}, {128, 151}}},
    {"PAIN", {{128, 151}}},
    {"VILE", {{48, 79}, {128, 151}}},
    {"FATT", {{48, 79}}},
    {"BSPI", {{128, 159}}},
    {"SPID", {{48, 79}, {128, 151}}},
    {"CYBR", {{48, 79}}},
};

static const species_t heretic_species[] = {
    {"CHKN", {{8, 35}}},
    {"MUMM", {{95, 111}}},
    {"BEAS", {{65, 111}}},
    {"SNKE", {{65, 111}}},
    {"HEAD", {{8, 47}}},
    {"CLNK", {{65, 111}}},
    {"WZRD", {{1, 24}}},
    {"IMPX", {{145, 160}}},
    {"KNIG", {{8, 47}}},
    {"SRCR", {{225, 240}}},
    {"SOR2", {{145, 160}}},
    {"MNTR", {{65, 94}}},
};

static const species_t *FindSpecies(const char *sprite)
{
    if (game.mode < gm_heretic)
    {
        for (const species_t &s : doom_species)
            if (!safe::strncasecmp(s.sprite, sprite, 4))
                return &s;
    }
    else if (game.mode == gm_heretic)
    {
        for (const species_t &s : heretic_species)
            if (!safe::strncasecmp(s.sprite, sprite, 4))
                return &s;
    }
    return NULL;
}

bool R_IsSpecies(const char *sprite)
{
    return FindSpecies(sprite) != NULL;
}

void R_CommonHue(const int *count, const byte *pal, bool *part)
{
    int hues[12] = {}, bucket[256]{}, grays = 0, all = 0;
    for (int i = 0; i < 256; i++)
    {
        const int r = pal[i * 3], g = pal[i * 3 + 1], b = pal[i * 3 + 2];
        const int high = max(r, max(g, b)), span = high - min(r, min(g, b));
        bucket[i] = -1; // nearly black: a shadow
        if (high < 24)
            continue;
        all += count[i];
        if (span * 4 < high)
        {
            bucket[i] = 12;
            grays += count[i];
            continue;
        }
        const float sixth = high == r ? float(g - b) / span : high == g ? 2 + float(b - r) / span : 4 + float(r - g) / span;
        bucket[i] = int(sixth * 2 + 12) % 12;
        hues[bucket[i]] += count[i];
    }
    int best = 0;
    for (int h = 1; h < 12; h++)
        if (hues[h] + hues[(h + 1) % 12] > hues[best] + hues[(best + 1) % 12])
            best = h;
    const bool gray = (hues[best] + hues[(best + 1) % 12]) * 4 < all && grays > 0;
    for (int i = 0; i < 256; i++)
        part[i] = gray ? bucket[i] == 12 : bucket[i] == best || bucket[i] == (best + 1) % 12;
}

void R_BuildColorTables(const int *count, const byte *pal, const bool *part, byte *tables)
{
    // its darkest and lightest shade get those of the player's color
    auto light = [&pal](int i) { return pal[i * 3] * 3 + pal[i * 3 + 1] * 6 + pal[i * 3 + 2]; };
    int low = 2550, high = 0;
    for (int i = 0; i < 256; i++)
        if (part[i] && count[i])
        {
            low = min(low, light(i));
            high = max(high, light(i));
        }
    high = max(high, low + 400);
    const bool raven = game.mode >= gm_heretic;
    for (int c = 0; c < MAXSKINCOLORS; c++)
        for (int i = 0; i < 256; i++)
        {
            // from the lightest shade, 0; the last ones are left out, they would hide the drawing
            const float k = max(0.0f, min(1.0f, float(light(i) - low) / (high - low)));
            const int shade = int(12 * (1 - powf(k, 0.7f)) + 0.5f);
            // Raven's ramps go from dark to light
            tables[c * 256 + i] =
                part[i] ? translationtables[c][raven ? 240 - shade : 112 + shade] : byte(i);
        }
}

/// How often each color of the palette is used in the first frames, those of walking.
static void CountColors(const char *sprite, int *count)
{
    sprite_t *spr = sprites.Get(sprite);
    if (!spr)
        return;
    std::vector<byte> pixels;
    for (int f = 0; f < spr->numframes && f < 4; f++)
        for (int side = 0; side < (spr->spriteframes[f].rotate ? 8 : 1); side++)
        {
            Material *m = spr->spriteframes[f].tex[side];
            PatchTexture *t = m ? dynamic_cast<PatchTexture *>(m->tex[0].t) : NULL;
            if (!t)
                continue;
            pixels.assign(size_t(t->width) * t->height, TRANSPARENTPIXEL);
            t->CopyData(pixels.data());
            for (byte p : pixels)
                if (p != TRANSPARENTPIXEL)
                    count[p]++;
        }
    spr->Release();
}

const byte *R_SpeciesTranslation(int color, const char *sprite)
{
    const species_t *s = FindSpecies(sprite);
    if (!s || color <= 0 || color >= MAXSKINCOLORS)
        return NULL;

    // made when first seen; the address must stay, as R_TranslatedMaterial goes by it
    static std::map<const species_t *, std::vector<byte>> made;
    std::vector<byte> &tables = made[s];
    if (tables.empty())
    {
        tables.resize(MAXSKINCOLORS * 256);
        int count[256] = {}, all = 0, covered = 0;
        CountColors(s->sprite, count);
        bool part[256] = {};
        for (const byte *r : s->range)
            for (int i = r[0]; r[1] && i <= r[1]; i++)
                part[i] = true;
        for (int i = 0; i < 256; i++)
        {
            all += count[i];
            covered += part[i] ? count[i] : 0;
        }
        byte pal[768]{};
        fc.ReadLumpHeader(fc.GetNumForName("PLAYPAL"), pal, sizeof(pal));
        if (covered * 8 < all) // other artwork (a mod, Freedoom) has its colors elsewhere
            R_CommonHue(count, pal, part);

        R_BuildColorTables(count, pal, part, tables.data());
    }
    return &tables[color * 256];
}

// Emacs style mode select   -*- C++ -*-
// r_skin.cpp - Software skin loading and colormap support
#include "doomdef.h"
#include "r_data.h"
#include "r_draw.h"
#include "w_wad.h"
#include "z_zone.h"
#include "console.h"
#include <cstring>

static byte *skin_colormaps[8] = {NULL};
static int num_skins = 0;

byte *R_GetSkinColormap(int skin)
{
    if (skin <= 0 || skin >= 8)
        return NULL;
    return skin_colormaps[skin];
}

void R_SetSkinColormap(int skin, byte *map)
{
    if (skin > 0 && skin < 8)
        skin_colormaps[skin] = map;
}

// Parse a simple S_SKIN lump and create a translation colormap.
// Full 1x parses many keywords; this handles the common "sprite" and
// translation ranges enough to produce a usable colormap.
void R_LoadSkinLump(int lump)
{
    if (num_skins >= 7)
        return;
    int len = fc.LumpLength(lump);
    if (len <= 0 || len > 4096)
        return;
    char *data = (char *)Z_Malloc(len + 1, PU_STATIC, NULL);
    fc.ReadLump(lump, data);
    data[len] = 0;

    // Create a default identity colormap; real translation would remap ranges.
    byte *map = (byte *)Z_Malloc(256, PU_STATIC, NULL);
    for (int i = 0; i < 256; i++)
        map[i] = (byte)i;

    // Look for a simple "translation" or color keyword (stub parse)
    if (strstr(data, "red") || strstr(data, "RED"))
    {
        // Example: shift greens toward red-ish indices
        for (int i = 112; i < 128; i++)
            map[i] = (byte)(i - 80);
    }

    num_skins++;
    skin_colormaps[num_skins] = map;
    CONS_Printf("Loaded skin %d from lump %d\n", num_skins, lump);
    Z_Free(data);
}

void R_InitSkins()
{
    num_skins = 0;
    for (int i = 0; i < 8; i++)
        skin_colormaps[i] = NULL;
    // Scan for S_SKIN lumps
    int num = fc.GetNumForName("S_SKIN");
    if (num >= 0)
        R_LoadSkinLump(num);
}

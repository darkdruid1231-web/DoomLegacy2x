// Emacs style mode select   -*- C++ -*-
// Skin colour translation. The S_SKIN loader lives in r_sprite.cpp; this builds
// the colormap that loader stores on skin_t.
#include "doomdef.h"
#include "r_sprite.h"
#include "z_zone.h"
#include <cctype>
#include <cstring>

static int RampStart(const char *name)
{
    if (!strcasecmp(name, "red"))
        return 0x20;
    if (!strcasecmp(name, "brown"))
        return 0x40;
    if (!strcasecmp(name, "gray") || !strcasecmp(name, "grey"))
        return 0x60;
    if (!strcasecmp(name, "lightred"))
        return 0xb0;
    if (!strcasecmp(name, "blue") || !strcasecmp(name, "lightblue"))
        return 0xc0;
    if (!strcasecmp(name, "yellow"))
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
    int a, b, c, d;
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
        char key[32], val[64];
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
        if (!strcasecmp(key, "translation") || !strcasecmp(key, "color") || !strcasecmp(key, "colour"))
            ramp = RampStart(val);
        if (ramp >= 0)
        {
            MapGreen(map, ramp);
            any = true;
        }
        else if (!strcasecmp(key, "translation") && ApplyRange(map, val))
            any = true;
    }
    if (!any)
    {
        Z_Free(map);
        return NULL;
    }
    return map;
}

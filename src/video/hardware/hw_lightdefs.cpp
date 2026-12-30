// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// Copyright (C) 2024 by DooM Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief Data-driven light emitter table (LIGHTDEFS lump support).

#include "hardware/hw_lightdefs.h"
#include "chex.h"
#include "hardware/oglrenderer.hpp"  // FrameLight
#include "g_actor.h"                 // DActor
#include "w_wad.h"
#include "doomdef.h"
#include "console.h"
#include "z_zone.h"
#include <map>
#include <cstring>
#include <cstdlib>
#include <cstdio>

// ---------------------------------------------------------------------------
// Runtime-extensible emitter table keyed by mobjtype_t.
// ---------------------------------------------------------------------------
static std::map<mobjtype_t, LightEmitterDef> g_lightEmitters;

/// Hardcoded defaults — same values as the old static table in oglrenderer.cpp.
static const LightEmitterDef s_defaultDefs[] = {
    { MT_MISC29,       256.0f, 1.0f, 1.0f, 0.9f, 0.0f },
    { MT_MISC30,       192.0f, 1.0f, 1.0f, 0.9f, 0.0f },
    { MT_ARTITORCH,    200.0f, 1.0f, 0.6f, 0.1f, 0.0f },
    { MT_ZTWINEDTORCH, 256.0f, 1.0f, 0.5f, 0.1f, 0.0f },
    { MT_ZWALLTORCH,   192.0f, 1.0f, 0.5f, 0.1f, 0.0f },
    { MT_ZFIREBULL,    256.0f, 1.0f, 0.4f, 0.0f, 0.0f },
    { MT_BRASSTORCH,   192.0f, 1.0f, 0.5f, 0.1f, 0.0f },
    { MT_ZBLUE_CANDLE, 128.0f, 0.4f, 0.5f, 1.0f, 0.0f },
};
static const int NUM_DEFAULT_DEFS =
    (int)(sizeof(s_defaultDefs) / sizeof(s_defaultDefs[0]));

void InitLightDefs()
{
    g_lightEmitters.clear();
    for (int i = 0; i < NUM_DEFAULT_DEFS; i++)
        g_lightEmitters[s_defaultDefs[i].type] = s_defaultDefs[i];

    // Scan all loaded WAD/PK3 files for LIGHTDEFS lumps and parse them.
    int nfiles = (int)fc.Size();
    for (int fi = 0; fi < nfiles; fi++)
    {
        int lump = fc.FindNumForNameFile("LIGHTDEFS", fi);
        if (lump >= 0)
            ParseLightDefs(lump);
    }
}

// ---------------------------------------------------------------------------
// LIGHTDEFS lump parser
// Syntax (line-oriented, case-insensitive):
//
//   pointlight <name> { color <r> <g> <b>; radius <n>; [flicker <f>;] }
//   actor <actorname_or_MT_xxx> light <lightname>
//
// Lines starting with '//' are comments.
// ---------------------------------------------------------------------------

/// Look up mobjtype_t by canonical name (e.g. "MT_MISC29").
/// Returns MT_UNKNOWN (or -1) if not found.
static mobjtype_t FindMobjType(const char *name)
{
    // The mobjinfo[] table stores names as mtypes[] in some ports.
    // For now, do a simple linear scan of the known type names.
    // We support the "MT_xxx" convention.
    for (int t = 0; t < NUMMOBJTYPES; t++)
    {
        const char *tname = mobjinfo[t].classname;
        if (tname && strcasecmp(tname, name) == 0)
            return (mobjtype_t)t;
    }
    return (mobjtype_t)-1;
}

/// Skip whitespace. Returns pointer past whitespace.
static const char *SkipWS(const char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}

/// Skip to end of line.
static const char *SkipLine(const char *p)
{
    while (*p && *p != '\n') p++;
    if (*p == '\n') p++;
    return p;
}

void ParseLightDefs(int lump)
{
    if (lump < 0) return;

    int len = fc.LumpLength(lump);
    char *buf = (char *)Z_Malloc(len + 1, PU_DAVE, NULL);
    fc.ReadLump(lump, buf);
    buf[len] = '\0';

    // Named light definitions.
    struct NamedLight {
        char name[64];
        LightEmitterDef def;
    };
    std::map<std::string, LightEmitterDef> namedLights;

    const char *p = buf;
    int linenum = 1;
    while (*p)
    {
        p = SkipWS(p);
        if (!*p) break;

        // Comment
        if (p[0] == '/' && p[1] == '/')
        {
            p = SkipLine(p);
            linenum++;
            continue;
        }

        char token[64];
        if (sscanf(p, "%63s", token) != 1) { p = SkipLine(p); linenum++; continue; }
        p += strlen(token);

        if (strcasecmp(token, "pointlight") == 0)
        {
            char lname[64];
            if (sscanf(p, " %63s", lname) != 1) { p = SkipLine(p); linenum++; continue; }
            p = SkipWS(p + strlen(lname) + 1);

            // Expect opening brace
            if (*p == '{') p++;

            LightEmitterDef def;
            def.type    = (mobjtype_t)-1;
            def.radius  = 128.0f;
            def.r = def.g = def.b = 1.0f;
            def.flicker = 0.0f;

            // Parse key-value pairs until '}'
            while (*p && *p != '}')
            {
                p = SkipWS(p);
                if (!*p || *p == '}') break;
                if (p[0] == '/' && p[1] == '/') { p = SkipLine(p); linenum++; continue; }

                char key[32];
                if (sscanf(p, "%31s", key) != 1) { p = SkipLine(p); linenum++; continue; }
                p += strlen(key);

                if (strcasecmp(key, "color") == 0)
                    sscanf(p, " %f %f %f", &def.r, &def.g, &def.b);
                else if (strcasecmp(key, "radius") == 0)
                    sscanf(p, " %f", &def.radius);
                else if (strcasecmp(key, "flicker") == 0)
                    sscanf(p, " %f", &def.flicker);

                // Skip to next semicolon or '}'
                while (*p && *p != ';' && *p != '}' && *p != '\n') p++;
                if (*p == ';') p++;
            }
            if (*p == '}') p++;

            namedLights[std::string(lname)] = def;
        }
        else if (strcasecmp(token, "actor") == 0)
        {
            char aname[64], keyword[16], lname[64];
            if (sscanf(p, " %63s %15s %63s", aname, keyword, lname) != 3)
            {
                p = SkipLine(p); linenum++; continue;
            }

            if (strcasecmp(keyword, "light") == 0)
            {
                mobjtype_t mt = FindMobjType(aname);
                if (mt == (mobjtype_t)-1)
                    CONS_Printf("LIGHTDEFS line %d: unknown actor '%s'\n", linenum, aname);
                else
                {
                    std::map<std::string, LightEmitterDef>::iterator it =
                        namedLights.find(std::string(lname));
                    if (it == namedLights.end())
                        CONS_Printf("LIGHTDEFS line %d: unknown light '%s'\n", linenum, lname);
                    else
                    {
                        LightEmitterDef def = it->second;
                        def.type = mt;
                        g_lightEmitters[mt] = def;
                    }
                }
            }
            p = SkipLine(p); linenum++;
        }
        else
        {
            p = SkipLine(p); linenum++;
        }
    }

    Z_Free(buf);
    CONS_Printf("ParseLightDefs: loaded %d light definitions.\n",
                (int)g_lightEmitters.size());
}

// ---------------------------------------------------------------------------
// FraggleScript setcorona() overrides, keyed by light number (see FS_things.h).
// Mapping of light numbers to sprites mirrors legacy_one's sprite_light[].
// ---------------------------------------------------------------------------
#define NUM_SPR_LIGHTS 31
struct SprLightOverride
{
    bool dynSet, corSet;
    bool dynColSet, dynRadSet, corColSet, corRadSet; ///< which individual fields a script set
    unsigned dynColor, corColor;
    float dynRadius, corRadius;
    int flags;       ///< SPLGT_/SPLT_ type field
    bool typeSet;    ///< type explicitly set by a script
};
static SprLightOverride g_sprOverride[NUM_SPR_LIGHTS];
struct SprOverrideInit
{
    SprOverrideInit()
    {
        for (int i = 0; i < NUM_SPR_LIGHTS; i++)
        {
            memset(&g_sprOverride[i], 0, sizeof(g_sprOverride[i]));
            g_sprOverride[i].flags = SPLGT_CORONA | SPLGT_DYNAMIC; // default: both
        }
    }
} s_sprOverrideInit;
static bool g_anyOverride = false;


// legacy_one p_lights.c sprite_light[] built-in defaults for the Doom decorations that are
// not touched by a script.  Colours are r,g,b (0-255); zoff is the light height above the feet.
struct DefSprLight { int num; int flags; float zoff; unsigned ccol, dcol; float cradius, dradius; };
#define RGB3(r, g, b) ((unsigned)(r) | ((unsigned)(g) << 8) | ((unsigned)(b) << 16) | 0x40000000u) /* alpha 0x40 as in 1.x */
#define RGB3A(r, g, b, a) ((unsigned)(r) | ((unsigned)(g) << 8) | ((unsigned)(b) << 16) | ((unsigned)(a) << 24))
static const DefSprLight s_defSprLights[] = {
    // Weapons (1x p_lights.c LT_PLASMA / LT_ROCKET / LT_BFG).  Only the rocket has a corona in 1.x.
    {  1, SPLGT_DYNAMIC, 0, RGB3A(0x50, 0x77, 0xff, 0x60), RGB3A(0x60, 0x77, 0xf7, 0x20), 24,  80 }, // plasma
    {  2, SPLGT_DYNAMIC, 0, RGB3A(0x50, 0x77, 0xff, 0x60), RGB3A(0x60, 0x77, 0xf7, 0x40), 24, 120 }, // plasma exp
    {  3, SPLGT_DYNAMIC | SPLGT_CORONA, 0, RGB3A(0xf0, 0x60, 0x60, 0x60), RGB3A(0xf7, 0xf7, 0x20, 0x40), 20, 120 }, // rocket
    {  4, SPLGT_DYNAMIC, 0, RGB3A(0xf0, 0x60, 0x60, 0x60), RGB3A(0xf7, 0xf7, 0x20, 0x60), 20, 200 }, // rocket exp
    {  5, SPLGT_DYNAMIC, 0, RGB3A(0x77, 0xf7, 0x77, 0x60), RGB3A(0x60, 0xf0, 0x60, 0x80), 120, 200 }, // BFG
    {  6, SPLGT_DYNAMIC, 0, RGB3A(0x77, 0xf7, 0x77, 0x60), RGB3A(0x60, 0xf0, 0x60, 0x60), 120, 400 }, // BFG exp
    {  7, SPLGT_DYNAMIC | SPLGT_CORONA | SPLT_FIRE, 27, RGB3A(0x70, 0x70, 0xff, 0x80), RGB3(0x50, 0x50, 0xff), 75, 100 }, // blue torch
    {  8, SPLGT_DYNAMIC | SPLGT_CORONA | SPLT_FIRE, 27, RGB3A(0x60, 0xff, 0x60, 0x50), RGB3(0x70, 0xff, 0x70), 75, 100 }, // green torch
    {  9, SPLGT_DYNAMIC | SPLGT_CORONA | SPLT_FIRE, 27, RGB3A(0xff, 0x70, 0x50, 0x70), RGB3(0xff, 0x70, 0x50), 75, 100 }, // red torch
    { 10, SPLGT_DYNAMIC | SPLGT_CORONA | SPLT_FIRE, 14, RGB3A(0x70, 0x70, 0xff, 0x80), RGB3(0x50, 0x50, 0xff), 60, 100 }, // small blue torch
    { 11, SPLGT_DYNAMIC | SPLGT_CORONA | SPLT_FIRE, 14, RGB3A(0x70, 0xff, 0x70, 0x60), RGB3(0x70, 0xff, 0x70), 60, 100 }, // small green torch
    { 12, SPLGT_DYNAMIC | SPLGT_CORONA | SPLT_FIRE, 14, RGB3A(0xff, 0x70, 0x50, 0x70), RGB3(0xff, 0x70, 0x50), 60, 100 }, // small red torch
    { 13, SPLGT_DYNAMIC | SPLGT_CORONA | SPLT_LAMP, 33, RGB3A(0xb0, 0xb0, 0xff, 0x80), RGB3(0xb0, 0xb0, 0xff), 75, 100 }, // tech lamp
    { 14, SPLGT_DYNAMIC | SPLGT_CORONA | SPLT_LAMP, 26, RGB3A(0xb0, 0xb0, 0xff, 0x80), RGB3(0xb0, 0xb0, 0xff), 60, 100 }, // tech lamp 2
    { 15, SPLGT_DYNAMIC | SPLGT_CORONA | SPLT_LAMP, 19, RGB3A(0xf0, 0xf0, 0xb0, 0x80), RGB3(0xf0, 0xf0, 0xb0), 60, 100 }, // column
    { 16, SPLGT_DYNAMIC | SPLGT_CORONA | SPLT_FIRE,  6, RGB3A(0xf0, 0xf0, 0xb0, 0x60), RGB3A(0xf0, 0xf0, 0xb0, 0x30), 20,  30 }, // candle
    { 17, SPLGT_DYNAMIC | SPLGT_CORONA | SPLT_FIRE, 30, RGB3A(0xf0, 0xf0, 0xb0, 0x60), RGB3A(0xf0, 0xf0, 0xb0, 0x30), 60, 100 }, // candelabra
};

struct SprLightMap { int sprite; int num; };
static const SprLightMap s_sprLightMap[] = {
    { SPR_PLSS, 1 },  { SPR_IFOG, 1 },  { SPR_PLSE, 2 },  { SPR_MISL, 3 },
    { SPR_BEXP, 4 },  { SPR_BFS1, 5 },  { SPR_BFE1, 6 },  { SPR_TBLU, 7 },
    { SPR_TGRN, 8 },  { SPR_TRED, 9 },  { SPR_SMBT, 10 }, { SPR_SMGT, 11 },
    { SPR_SMRT, 12 }, { SPR_TLMP, 13 }, { SPR_TLP2, 14 }, { SPR_COLU, 15 },
    { SPR_CAND, 16 }, { SPR_CBRA, 17 }, { SPR_BAL1, 18 }, { SPR_BAL2, 18 },
    { SPR_FATB, 18 }, { SPR_SKUL, 18 }, { SPR_BAL7, 19 }, { SPR_APLS, 19 },
    { SPR_APBX, 19 }, { SPR_TFOG, 19 }, { SPR_MANF, 20 },
};

void HWR_SetSpriteLight(int num, int which, unsigned color, bool setcolor, float radius, bool setradius)
{
    if (num < 1 || num >= NUM_SPR_LIGHTS)
        return;
    SprLightOverride &o = g_sprOverride[num];
    if (which == SPRLIGHT_DYNAMIC)
    {
        if (setcolor)  { o.dynColor = color;  o.dynSet = true; o.dynColSet = true; }
        if (setradius) { o.dynRadius = radius; o.dynSet = true; o.dynRadSet = true; }
    }
    else
    {
        if (setcolor)  { o.corColor = color;  o.corSet = true; o.corColSet = true; }
        if (setradius) { o.corRadius = radius; o.corSet = true; o.corRadSet = true; }
        // Chex Quest newmaps fix (legacy_one): type was set to 0, then a corona
        // colour is set => the corona must be enabled (steady light).
        if (setcolor && o.flags == 0)
            o.flags = SPLGT_CORONA | SPLGT_DYNAMIC | SPLT_LIGHT;
    }
    g_anyOverride = true;
}

void HWR_SetSpriteLightType(int num, int flags)
{
    if (num < 1 || num >= NUM_SPR_LIGHTS)
        return;
    g_sprOverride[num].flags = flags;
    g_sprOverride[num].typeSet = true;
    g_anyOverride = true;
}

bool GetSpriteLightOverride(int sprite, FrameLight &out)
{
    for (size_t i = 0; i < sizeof(s_sprLightMap) / sizeof(s_sprLightMap[0]); i++)
    {
        if (s_sprLightMap[i].sprite != sprite)
            continue;
        // Without a script the torches, lamps and candles have the built-in lights of 1.x, and
        // the shots those of spriteLightTable.
        if (!g_anyOverride && s_sprLightMap[i].num < 7)
            return false;
        const SprLightOverride &o = g_sprOverride[s_sprLightMap[i].num];
        if (!(o.dynSet || o.corSet || o.typeSet))
        {
            // Not touched by a script: use the 1.x built-in light for this sprite, if any.
            for (size_t k = 0; k < sizeof(s_defSprLights) / sizeof(s_defSprLights[0]); k++)
            {
                const DefSprLight &d = s_defSprLights[k];
                if (d.num != s_sprLightMap[i].num)
                    continue;
                // 1x GM_chexquest1 (p_lights.c): no lights for the Doom torches, candle and candelabra,
                // the column light sits 3 units up
                if (D_IsChexQuest() && ((d.num >= 7 && d.num <= 12) || d.num == 16 || d.num == 17))
                    return false;
                out.dynamic = (d.flags & SPLGT_DYNAMIC) != 0;
                out.corona = (d.flags & SPLGT_CORONA) != 0;
                // 1.x blends the light additively with the colour's alpha as intensity.
                float da = (d.dcol >> 24) / 255.0f;
                out.r = (d.dcol & 0xFF) / 255.0f * da;
                out.g = ((d.dcol >> 8) & 0xFF) / 255.0f * da;
                out.b = ((d.dcol >> 16) & 0xFF) / 255.0f * da;
                out.radius = d.dradius;
                out.ownCorona = true;
                out.cr = (d.ccol & 0xFF) / 255.0f;
                out.cg = ((d.ccol >> 8) & 0xFF) / 255.0f;
                out.cb = ((d.ccol >> 16) & 0xFF) / 255.0f;
                out.cradius = d.cradius;
                out.calpha = (d.ccol >> 24) / 255.0f;
                out.ltype = (unsigned char)(d.flags & SPLT_FIELD);
                out.zoff = (D_IsChexQuest() && d.num == 15) ? 3.0f : d.zoff;
                return true;
            }
            return false;
        }

        // A field the script did not set falls back to the other one, so a
        // script that sets only one colour/radius still gets both effects.
        // Fields the script left alone keep the 1.x built-in value for this light (Phobiata sets
        // only the colours of the column/candelabra lights, never a radius).
        const DefSprLight *def = NULL;
        for (size_t k = 0; k < sizeof(s_defSprLights) / sizeof(s_defSprLights[0]); k++)
            if (s_defSprLights[k].num == s_sprLightMap[i].num)
                def = &s_defSprLights[k];
        unsigned dc = o.dynColSet ? o.dynColor : (def ? def->dcol : (o.corColSet ? o.corColor : o.dynColor));
        float dr = o.dynRadSet ? o.dynRadius : (def ? def->dradius : (o.corRadSet ? o.corRadius : o.dynRadius));
        unsigned cc = o.corColSet ? o.corColor : (def ? def->ccol : (o.dynColSet ? o.dynColor : o.corColor));
        float cr = o.corRadSet ? o.corRadius : (def ? def->cradius : (o.dynRadSet ? o.dynRadius : o.corRadius));
        if (def)
            out.zoff = def->zoff;
        bool wantDyn = (o.flags & SPLGT_DYNAMIC) && (dc & 0xFFFFFF) && dr > 0.0f;
        bool wantCor = (o.flags & SPLGT_CORONA) && (cc & 0xFFFFFF) && cr > 0.0f;
        if (!wantDyn && !wantCor)
            return false; // script switched this light off or left it undefined

        out.dynamic = wantDyn;
        out.corona = wantCor;
        // 1.x uses the colour's alpha literally as the light intensity: a script colour with alpha 0
        // (Phobiata's lanterns: ff6600, alpha 0) gives an invisible dynamic light, not a full-strength one.
        float dalpha = (dc >> 24) / 255.0f;
        out.r = (dc & 0xFF) / 255.0f * dalpha;
        out.g = ((dc >> 8) & 0xFF) / 255.0f * dalpha;
        out.b = ((dc >> 16) & 0xFF) / 255.0f * dalpha;
        out.radius = dr;
        out.ownCorona = true;
        out.cr = (cc & 0xFF) / 255.0f;
        out.cg = ((cc >> 8) & 0xFF) / 255.0f;
        out.cb = ((cc >> 16) & 0xFF) / 255.0f;
        out.cradius = cr;
        out.calpha = (cc >> 24) ? (cc >> 24) / 255.0f : 1.0f;
        out.ltype = (unsigned char)(o.flags & SPLT_FIELD);
        // legacy_one fix-up for old wads (Phobiata, newmaps) that set a corona but never a
        // type: a bright corona with a tiny radius is a firefly-like light, a mid radius a lamp.
        if (o.corSet && (!o.typeSet || out.ltype == 0) && (cc >> 24) > 0xDF)
        {
            if (cr < 10.0f)
                out.ltype = SPLT_LIGHT;
            else if (cr < 80.0f)
                out.ltype = SPLT_LAMP;
        }
        return true;
    }
    return false;
}

bool LookupSpriteCorona(int sprite, SpriteCoronaInfo &out)
{
    FrameLight fl;
    if (g_anyOverride && GetSpriteLightOverride(sprite, fl))
    {
        if (!fl.corona)
            return false;
        out.r = (unsigned char)(fl.cr * 255.0f);
        out.g = (unsigned char)(fl.cg * 255.0f);
        out.b = (unsigned char)(fl.cb * 255.0f);
        out.a = (unsigned char)(fl.calpha * 255.0f);
        out.radius = fl.cradius;
        out.ltype = fl.ltype;
        out.zoff = fl.zoff;
        return out.a > 2 && out.radius > 0.0f;
    }
    if (g_anyOverride)
        return false; // a script touched lights and this sprite is not one of them

    for (size_t i = 0; i < sizeof(s_sprLightMap) / sizeof(s_sprLightMap[0]); i++)
    {
        if (s_sprLightMap[i].sprite != sprite)
            continue;
        for (size_t k = 0; k < sizeof(s_defSprLights) / sizeof(s_defSprLights[0]); k++)
        {
            const DefSprLight &d = s_defSprLights[k];
            if (d.num != s_sprLightMap[i].num)
                continue;
            if (!(d.flags & SPLGT_CORONA))
                return false;
            // 1x Chex: no corona on the Doom torches, candle or candelabra.
            if (D_IsChexQuest() && ((d.num >= 7 && d.num <= 12) || d.num == 16 || d.num == 17))
                return false;
            out.r = (unsigned char)(d.ccol & 0xFF);
            out.g = (unsigned char)((d.ccol >> 8) & 0xFF);
            out.b = (unsigned char)((d.ccol >> 16) & 0xFF);
            out.a = (unsigned char)((d.ccol >> 24) & 0xFF);
            out.radius = d.cradius;
            out.ltype = d.flags & SPLT_FIELD;
            out.zoff = (D_IsChexQuest() && d.num == 15) ? 3.0f : d.zoff;
            return out.a > 2 && out.radius > 0.0f;
        }
        return false;
    }
    return false;
}

bool GetActorLight(const DActor *da, FrameLight &out)
{
    std::map<mobjtype_t, LightEmitterDef>::const_iterator it =
        g_lightEmitters.find(da->type);
    if (it == g_lightEmitters.end())
        return false;

    const LightEmitterDef &def = it->second;
    out.x = da->pos.x.Float();
    out.y = da->pos.y.Float();
    out.z = da->pos.z.Float() + 32.0f;
    out.r = def.r;
    out.g = def.g;
    out.b = def.b;
    out.radius = def.radius;

    // Flicker: vary radius slightly each frame using a hash of the actor address.
    if (def.flicker > 0.0f)
    {
        // Cheap pseudo-random flicker tied to current time.
        unsigned tick = (unsigned)(size_t)da ^ (unsigned)(size_t)(da->state);
        float noise = (float)(tick & 0xFF) / 255.0f;  // 0..1
        out.radius *= 1.0f - def.flicker * noise;
    }

    return true;
}

// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: oglrenderer.cpp 536 2009-06-29 06:46:13Z smite-meister $
//
// Copyright (C) 2006-2007 by DooM Legacy Team.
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
/// \brief OpenGL renderer.

#define GL_GLEXT_PROTOTYPES 1

#if defined(_WIN32) || defined(__MINGW32__)
#define GLEW_STATIC
#endif
#include "safe/bytes.h"
#include "safe/cstr.h"
#include "safe/gl.h"

#if defined(_WIN32) || defined(__MINGW32__) || defined(__linux__)
#define GLEW_NO_GDL
#include "crosshair.h"
#include "sprite_geom.h"
#include "sprite_halo.h"
#include "palettecopy.h"
#include <GL/glew.h>
#endif
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#ifdef __ANDROID__
#include "gles_compat.h"
#endif

// Compatibility macros for SDL1/SDL2 screen dimension access
// SDL2 uses SDL_GetWindowSize which takes two pointers
// We need to provide wrapper functions
inline int SDL_GetWindowWidth_wrapper(SDL_Window *w) { int width, height; SDL_GetWindowSize(w, &width, &height); return width; }
inline int SDL_GetWindowHeight_wrapper(SDL_Window *w) { int width, height; SDL_GetWindowSize(w, &width, &height); return height; }
#define SDL_GetWindowWidth SDL_GetWindowWidth_wrapper
#define SDL_GetWindowHeight SDL_GetWindowHeight_wrapper
#define SCREEN_W(w) SDL_GetWindowWidth(w)
#define SCREEN_H(h) SDL_GetWindowHeight(h)

#include "command.h"
#include "cvars.h"
#include "doomdef.h"

#include "g_actor.h"
#include "g_game.h"
#include "g_map.h"
#include "g_mapinfo.h"
#include "p_polyobj.h"
#include "g_pawn.h"
#include "g_player.h"
#include "p_maputl.h"

#include "frame_dump.h"
#include "hardware/oglhelpers.hpp"
#include "splitlayout.h"
#include "hardware/oglrenderer.hpp"
#include "m_statedump.h"
#include "hardware/oglshaders.h"
#include "hardware/hw_detail.h"
#include "game/g_blockmap.h"
#include "hardware/hw_bend.h"
#include "hardware/hw_block.h"
#include "hardware/hw_cast.h"
#include "hardware/hw_soft.h"
#include "hardware/hw_solid.h"
#include "hardware/hw_postfx.h"
#include "interp.h"
#include "i_video.h"
#include "hardware/hw_gbuffer.h"
#include "hardware/hw_shadowmap.h"
#include <chrono>
#include "hardware/hw_lightdefs.h"
#include "hardware/hw_quadbatch.h"

#include "am_map.h"
#include "m_random.h"
#include "r_data.h"
#include "r_splats.h"
#include "r_fountain.h"
#include "r_bsp.h"
#include "r_draw.h"
#include "r_render.h"
#include "r_main.h"
#include "r_presentation.h"
#include "r_sky.h"
#include "r_sprite.h"
#include "r_things.h"
#include "hud.h"
#include "screen.h"
#include "tables.h"
#include "v_canvas.h"
#include "v_video.h"
#include "w_wad.h" // Need file cache to get playpal.
#include "z_zone.h"

#include <algorithm>
#include <map>
#include <tuple>
#include <functional>
#include <vector>  // std::partial_sort
#include <cmath>
#include <cstdio>  // snprintf

extern trace_t trace;

void MD3_InitNormLookup();

// Forward declaration for profiling console command
static void Command_GrDrawStats_f();

// CVar definitions (declared extern in cvars.h; hwr_render.cpp is not compiled).
// Initialize value=1 so features are active before Reg() is called.
consvar_t cv_grstaticlighting = {"gr_staticlighting", "On", CV_SAVE, CV_OnOff, NULL, 1};
static CV_PossibleValue_t shadows_cons_t[] = {{0, "Off"}, {1, "On"}, {2, "Outline"}, {0, NULL}};
consvar_t cv_grshadows        = {"gr_shadows",        "Outline", CV_SAVE, shadows_cons_t, NULL, 2};
// cv_grcoronas / cv_grcoronasize defined in oglhelpers.cpp
consvar_t cv_grdebugwall      = {"gr_debugwall",     "0",   CV_SAVE, NULL, NULL, 1};
consvar_t cv_grbatchquads     = {"gr_batchquads",    "Off", CV_SAVE, CV_OnOff, NULL, 1};
static consvar_t cv_monball_light    = {"monball_light",     "On", CV_SAVE, CV_OnOff, NULL, 1};

// Software R_FakeFlat copies midmap onto extra_colormap while it draws, and a Boom
// 242 control sector's colormap rides on heightsec. OpenGL never calls R_FakeFlat, so
// a 282 coloured-light sector (midmap set, extra_colormap still null) drew grey.
static fadetable_t *GLColormap(Map *mp, sector_t *sec)
{
    if (!sec)
        return NULL;
    fadetable_t *f = sec->midmap ? sec->midmap : sec->extra_colormap;
    if (sec->heightsec >= 0 && sec->heightsec_type == sector_t::CS_boom && mp &&
        sec->heightsec < mp->numsectors)
    {
        sector_t *ctrl = &mp->sectors[sec->heightsec];
        if (ctrl->midmap)
            f = ctrl->midmap;
        else if (!f)
            f = ctrl->extra_colormap;
    }
    return f;
}

// rgba is R+(G<<8)+(B<<16)+(alpha<<24), alpha 0..25. Lerp white toward the tint.
static void ColormapTint(fadetable_t *ec, float &cmr, float &cmg, float &cmb)
{
    if (!ec || ec->rgba == 0)
        return;
    float tr = ((ec->rgba) & 0xff) / 255.0f;
    float tg = ((ec->rgba >> 8) & 0xff) / 255.0f;
    float tb = ((ec->rgba >> 16) & 0xff) / 255.0f;
    float ta = ((ec->rgba >> 24) & 0xff) / 25.0f;
    if (ta > 1.0f)
        ta = 1.0f;
    float inv = 1.0f - ta;
    cmr = inv + ta * tr;
    cmg = inv + ta * tg;
    cmb = inv + ta * tb;
}

/// Convert Doom light level (0-255) to OpenGL color component (0.0-1.0).
/// Same curve as 1.x (hw_main.c Init_LumLut): quintic with f(0)=0, f(1)=1,
/// f(.5)=.5 and slope K=1.95 at .5, tuned to match the software renderer's
/// brightness.  The previous piecewise-linear ramp was far darker (light 128
/// gave 0.26 instead of 0.50, and every level <= 89 was pure black).
static float LightLevelToFloat(int lightlevel)
{
    if (lightlevel < 0)   lightlevel = 0;
    if (lightlevel > 255) lightlevel = 255;
    const float K = 1.95f;
    const float A = -24 + 16 * K, B = 60 - 40 * K, C = 32 * K - 50, D = -8 * K + 15;
    float x = lightlevel / 255.0f;
    float xx = x * x, xxx = x * xx;
    float f = (A * xx * xxx + B * xx * xx + C * xxx + D * xx);
    f = floorf(f * 255.0f) / 255.0f; // 1.x stores this as a byte
    if (f < 0.0f) f = 0.0f;
    if (f > 1.0f) f = 1.0f;
    return f;
}

/// Light level in effect at a height in a sector with 3D floors (mirrors
/// R_GetPlaneLight on the sector's lightlist); dflt when no list is built.
static int SectorLightAt(const sector_t *sec, float h, int dflt)
{
    if (!sec || !sec->lightlist || sec->numlights < 2)
        return dflt;
    int idx = sec->numlights - 1;
    for (int i = 1; i < sec->numlights; i++)
        if (sec->lightlist[i].height.Float() <= h)
        {
            idx = i - 1;
            break;
        }
    return sec->lightlist[idx].lightlevel ? *sec->lightlist[idx].lightlevel : dflt;
}

// Dynamic light emitter table is now managed by hw_lightdefs.cpp (Phase B).
// InitLightDefs() populates the table at startup; ParseLightDefs() extends it.

// ---------------------------------------------------------------------------
// Sprite-based dynamic light table.
// Maps projectile/effect sprite numbers to light properties.
// Values ported from legacy_one/trunk/src/p_lights.c sprite_light[] table.
// ---------------------------------------------------------------------------
struct SpriteLightDef {
    spritenum_t sprite;
    float r, g, b;
    float radius;
};

static const SpriteLightDef spriteLightTable[] = {
    // Doom projectiles
    { SPR_MISL, 0.97f, 0.97f, 0.13f, 120.0f },  // Rocket: yellow-white
    { SPR_PLSS, 0.13f, 0.31f, 1.00f,  80.0f },  // Plasma shot: electric blue
    { SPR_BFS1, 0.13f, 1.00f, 0.13f, 200.0f },  // BFG ball: green
    { SPR_BAL1, 1.00f, 0.31f, 0.06f, 100.0f },  // Imp fireball: red-orange
    { SPR_BAL2, 1.00f, 0.31f, 0.06f, 100.0f },  // Cacodemon fireball: red-orange
    { SPR_FATB, 1.00f, 0.40f, 0.06f, 100.0f },  // Mancubus fireball: orange
    { SPR_APLS, 0.13f, 0.31f, 1.00f,  80.0f },  // Arachnotron plasma: blue
    { SPR_BAL7, 0.94f, 0.60f, 0.10f,  90.0f },  // Revenant tracer: orange-yellow
    // Doom explosions / impact flashes (larger radius)
    { SPR_BFE1, 0.13f, 1.00f, 0.13f, 300.0f },  // BFG explosion: bright green
    { SPR_BFE2, 0.13f, 1.00f, 0.13f, 200.0f },  // BFG secondary flash: green
    { SPR_PLSE, 0.13f, 0.31f, 1.00f, 100.0f },  // Plasma impact: blue
    { SPR_APBX, 0.13f, 0.31f, 1.00f, 100.0f },  // Arachnotron impact: blue
    { SPR_FBXP, 1.00f, 0.60f, 0.10f, 200.0f },  // Fireball explosion: orange
    // Heretic projectiles (colours and radii from legacy_one sprite_light[] LT_FX*)
    { SPR_FX17, 0.38f, 0.47f, 0.97f,  80.0f },  // Blaster/Ethereal arrow: blue
    { SPR_FX03, 0.38f, 0.97f, 0.47f,  80.0f },  // Elven wand / crossbow: green
    { SPR_FX00, 0.97f, 0.13f, 0.13f,  80.0f },  // Red projectile
    { SPR_FX02, 0.97f, 0.97f, 0.13f, 120.0f },  // Yellow rocket-like
    { SPR_FX04, 0.97f, 0.75f, 0.13f, 120.0f },  // Orange
    { SPR_FX08, 0.97f, 0.75f, 0.13f, 120.0f },  // Orange
};
static const int NUM_SPRITE_LIGHTS = sizeof(spriteLightTable) / sizeof(spriteLightTable[0]);

/// Collect all dynamic lights for this frame: static decorative emitters,
/// sprite-based projectile lights, and a point light at the camera when firing.
void OGLRenderer::CollectDynamicLights(Actor *pov)
{
    framelights.clear();
    coronalights.clear();
    lg_cells.clear(); lg_always.clear(); lg_w = lg_h = 0;
    if (!mp)
        return;

    // 1.x brightens the whole view by extralight<<4 (a colormap step), which the weapon
    // sprite already does. A white point light at the camera washed the ceiling out
    // (DEMO1 tic 250 went from ~43 to ~211) and is not how 1.48.18 draws the flash.

    // Walk every sector's thing list for static emitters and projectile lights.
    for (int i = 0; i < mp->numsectors; i++)
    {
        sector_t *sec = &mp->sectors[i];
        const size_t nlights0 = framelights.size();
        struct TagSec { std::vector<FrameLight> &v; size_t n0; int sec; ~TagSec() { for (size_t k = n0; k < v.size(); k++) v[k].sec = sec; } } tagsec = {framelights, nlights0, i};
        for (Actor *th = sec->thinglist; th; th = th->snext)
        {
            DActor *da = dynamic_cast<DActor *>(th);
            if (!da)
                continue;

            FrameLight fl;

            // --- FraggleScript setcorona() overrides (e.g. Phobiata) ---
            if (da->state && GetSpriteLightOverride(da->state->sprite, fl))
            {
                fl.x = da->pos.x.Float();
                fl.y = da->pos.y.Float();
                fl.z = (da->pos.z + (da->height >> 1)).Float();
                if (fl.zoff < 1e8f)
                    fl.z = da->pos.z.Float() + fl.zoff; // 1.x built-in light height
                // 1.x puts the corona at the centre of the drawn sprite quad.
                if (da->pres)
                {
                    spriteframe_t *sf = da->pres->GetFrame();
                    Material *sm = NULL;
                    for (int r = 0; sf && r < 8 && !sm; r++)
                        sm = sf->tex[r];
                    if (sm)
                    {
                        const float top = SpriteTop(sm->topoffs, sm->worldheight);
                        fl.coronaz = da->pos.z.Float() + top - (fl.ltype == SPLT_FIRE ? 0.3f : 0.5f) * sm->worldheight; // a flame is at the top
                    }
                }
                // Phobiata's lantern posts are COLU things whose sprite is a blank 64x128 placeholder;
                // the visible lantern head is level geometry 2 units above the thing's feet.
                // (The sprite-centre rule above put the glow ~48 units above the lantern.)
                if (da->state->sprite == SPR_COLU && da->pres)
                {
                    spriteframe_t *sf2 = da->pres->GetFrame();
                    Material *sm2 = NULL;
                    for (int r = 0; sf2 && r < 8 && !sm2; r++)
                        sm2 = sf2->tex[r];
                    if (sm2 && sm2->worldheight > 100.0f)
                    {
                        fl.z = da->pos.z.Float() + 2.0f;
                        fl.coronaz = fl.z;
                    }
                }
                if (getenv("DOOMLEGACY_LIGHTDBG")) fprintf(stderr, "LT spr=%d pos=%.0f,%.0f,%.1f h=%.1f fl.z=%.1f coronaz=%.1f zoff=%.1f\n", (int)da->state->sprite, fl.x, fl.y, da->pos.z.Float(), da->height.Float(), fl.z, fl.coronaz, fl.zoff);
                fl.isProjectile = false;
                fl.objid = (unsigned)(((uintptr_t)da) >> 1) >> 1;
                framelights.push_back(fl);
                continue;
            }

            // --- Static decorative emitters (data-driven via hw_lightdefs) ---
            if (GetActorLight(da, fl))
            {
                fl.isProjectile = false;
                framelights.push_back(fl);
                continue;
            }

            // --- Sprite-based lights (projectiles and explosions) ---
            // Any actor whose current sprite matches the table emits light.
            // Gated by cv_monball_light so players can disable it (legacy_one parity).
            if (!cv_monball_light.value)
                continue;
            if (!da->state)
                continue;
            spritenum_t spr = da->state->sprite;
            for (int j = 0; j < NUM_SPRITE_LIGHTS; j++)
            {
                if (spr == spriteLightTable[j].sprite)
                {
                    FrameLight fl;
                    fl.x = da->pos.x.Float();
                    fl.y = da->pos.y.Float();
                    // Vertical center of actor.
                    fl.z = (da->pos.z + (da->height >> 1)).Float();
                    fl.r = spriteLightTable[j].r;
                    fl.g = spriteLightTable[j].g;
                    fl.b = spriteLightTable[j].b;
                    fl.radius = spriteLightTable[j].radius;
                    fl.isProjectile = true;
                    const statenum_t st = statenum_t(G_StateNumber(da->state));
                    fl.corona = SpriteHasHalo(spr, (st >= S_EXPLODE1 && st <= S_EXPLODE3) ||
                                                   (st >= S_FATSHOTX1 && st <= S_FATSHOTX3));
                    framelights.push_back(fl);
                    break;
                }
            }
        }
    }

    // Split by setcorona() style: coronas are drawn from coronalights, only
    // 'dynamic' lights illuminate geometry / cast shadows.
    for (size_t k = 0; k < framelights.size(); k++)
        if (framelights[k].corona)
            coronalights.push_back(framelights[k]);
    framelights.erase(std::remove_if(framelights.begin(), framelights.end(),
                                     [](const FrameLight &l) { return !l.dynamic; }),
                      framelights.end());
    BuildLightGrid();
}

void OGLRenderer::BuildLightGrid()
{
    lg_cells.clear(); lg_always.clear(); lg_w = lg_h = 0;
    lg_stamp.assign(framelights.size(), 0); lg_cur = 0;
    float minx = 1e30f, miny = 1e30f, maxx = -1e30f, maxy = -1e30f;
    for (const FrameLight &fl : framelights)
    {
        if (fl.radius > 1024.0f) continue;
        minx = std::min(minx, fl.x - fl.radius); maxx = std::max(maxx, fl.x + fl.radius);
        miny = std::min(miny, fl.y - fl.radius); maxy = std::max(maxy, fl.y + fl.radius);
    }
    if (minx > maxx) { for (size_t i = 0; i < framelights.size(); i++) lg_always.push_back((int)i); return; }
    lg_minx = minx; lg_miny = miny;
    lg_w = std::min(1024, (int)((maxx - minx) / LG_CELL) + 1);
    lg_h = std::min(1024, (int)((maxy - miny) / LG_CELL) + 1);
    lg_cells.assign((size_t)lg_w * lg_h, std::vector<int>());
    for (size_t i = 0; i < framelights.size(); i++)
    {
        const FrameLight &fl = framelights[i];
        if (fl.radius > 1024.0f) { lg_always.push_back((int)i); continue; }
        int x0 = std::max(0, (int)((fl.x - fl.radius - minx) / LG_CELL)), x1 = std::min(lg_w - 1, (int)((fl.x + fl.radius - minx) / LG_CELL));
        int y0 = std::max(0, (int)((fl.y - fl.radius - miny) / LG_CELL)), y1 = std::min(lg_h - 1, (int)((fl.y + fl.radius - miny) / LG_CELL));
        for (int cy = y0; cy <= y1; cy++)
            for (int cx = x0; cx <= x1; cx++)
                lg_cells[(size_t)cy * lg_w + cx].push_back((int)i);
    }
}


/// Radial light texture, same profile as Legacy 1.x HWR_SetLight (linear falloff, 128x128).
static GLuint GetDynLightTex()
{
    static GLuint tex = 0;
    static SDL_GLContext made_for = NULL;
    if (made_for != SDL_GL_GetCurrentContext())
    {
        made_for = SDL_GL_GetCurrentContext(); // a new window: the old texture went with the old one
        static unsigned char data[128 * 128 * 4]{};
        for (int i = 0; i < 128; i++)
            for (int j = 0; j < 128; j++)
            {
                int pos = (i - 64) * (i - 64) + (j - 64) * (j - 64);
                unsigned char a = (pos <= 63 * 63) ? (unsigned char)(255 - (int)(4 * sqrtf((float)pos))) : 0;
                unsigned char *d = &data[(i * 128 + j) * 4];
                d[0] = d[1] = d[2] = 255;
                d[3] = a;
            }
        safe::GenTextures(1, &tex);
        safe::BindTexture(GL_TEXTURE_2D, tex);
        safe::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 128, 128, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
        safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    return tex;
}

/// 1.x only lights a surface with the sprites it has already processed: its BSP walk is
/// front-to-back and a sector's things join the light list when the first visible
/// subsector of that sector is reached (planes drawn first, then sprites, then walls).
bool OGLRenderer::LightAllowed(const FrameLight &fl, bool wall) const
{
    // 1.x lights a surface only with sprites already processed in its front-to-back BSP walk, so its
    // lighting shifts as the player moves.  That is unwanted here: lights are stable by default.
    // Set DOOMLEGACY_1X_LIGHTORDER=1 to get the old 1.x-order emulation back.
    static const bool oneXOrder = getenv("DOOMLEGACY_1X_LIGHTORDER") != nullptr;
    if (!oneXOrder || !occ_on || fl.sec < 0 || cur_sub_order < 0)
        return true;
    size_t idx = (size_t)(&fl - &framelights[0]);
    if (idx < occ_lightvis.size() && !occ_lightvis[idx])
        return false; // the sprite is culled (outside the view / unseen sector): no light in 1.x
    int o = occ_secorder[fl.sec];
    if (o < 0)
        return false;
    return wall ? o <= cur_sub_order : o < cur_sub_order;
}

struct DbgTimer
{
    double &acc; std::chrono::steady_clock::time_point t0;
    DbgTimer(double &a) : acc(a), t0(std::chrono::steady_clock::now()) {}
    ~DbgTimer() { acc += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); }
};


// ---- Static geometry batching ---------------------------------------------------------
void OGLRenderer::BatchBegin() const
{
    batching = true;
    for (auto &b : batch_list)
        b.v.clear();
    for (auto &lights : ovl_batch)
        lights.clear();
    masked_runs.clear();
    masked_polys.clear();
}

void OGLRenderer::BatchAddPoly(Material *m, const BatchVert *pv, int n, bool masked) const
{
    if (masked || batch_ordered)
    {
        // Transparent texels blend with what is behind them, so keep these in draw order
        // (consecutive polys of one material share a run).
        if (masked_runs.empty() || !masked_runs.back().Is(m, batch_water) || masked_runs.back().fog[0] != fog_color[0] ||
            masked_runs.back().fog[1] != fog_color[1] || masked_runs.back().fog[2] != fog_color[2])
        {
            masked_runs.emplace_back();
            masked_runs.back().Begin(m, batch_water);
            for (int k = 0; k < 3; k++) masked_runs.back().fog[k] = fog_color[k];
        }
        std::vector<BatchVert> &mv = masked_runs.back().v;
        bool flat = true;
        for (int i = 1; i < n; i++)
            flat = flat && pv[i].z == pv[0].z;
        masked_polys.push_back({masked_runs.size() - 1, mv.size(), flat, pv[0].z});
        for (int i = 1; i + 1 < n; i++)
        {
            mv.push_back(pv[0]);
            mv.push_back(pv[i]);
            mv.push_back(pv[i + 1]);
        }
        return;
    }
    // Fog colour may differ per sector, so it is part of the bucket identity.
    unsigned fr = (unsigned)(fog_color[0] * 255.0f + 0.5f), fg = (unsigned)(fog_color[1] * 255.0f + 0.5f),
             fb = (unsigned)(fog_color[2] * 255.0f + 0.5f);
    unsigned long long key = ((unsigned long long)(uintptr_t)m * 1469598103934665603ull) ^
                             (((unsigned long long)fr << 16 | fg << 8 | fb) * 0x9e3779b97f4a7c15ull) ^
                             ((unsigned long long)(batch_liquid + 1) * 0xc2b2ae3d27d4eb4full);
    size_t idx;
    if (!batch_index.count(key) || batch_list.at(batch_index.at(key)).m != m || batch_list.at(batch_index.at(key)).liquid != batch_liquid ||
        batch_list.at(batch_index.at(key)).fog[0] != fog_color[0] ||
        batch_list.at(batch_index.at(key)).fog[1] != fog_color[1] || batch_list.at(batch_index.at(key)).fog[2] != fog_color[2])
    {
        // hash collision or new bucket: linear fallback search, then create
        idx = batch_list.size();
        for (size_t i = 0; i < batch_list.size(); i++)
            if (batch_list.at(i).m == m && batch_list.at(i).liquid == batch_liquid && batch_list.at(i).fog[0] == fog_color[0] && batch_list.at(i).fog[1] == fog_color[1] &&
                batch_list.at(i).fog[2] == fog_color[2])
            {
                idx = i;
                break;
            }
        if (idx == batch_list.size())
        {
            batch_list.emplace_back();
            batch_list.back().m = m;
            batch_list.back().liquid = batch_liquid;
            for (int k = 0; k < 3; k++) batch_list.back().fog[k] = fog_color[k];
        }
        batch_index[key] = idx;
    }
    else
        idx = batch_index.at(key);
    std::vector<BatchVert> &v = batch_list[idx].v;
    for (int i = 1; i + 1 < n; i++) // triangle fan
    {
        v.push_back(pv[0]);
        v.push_back(pv[i]);
        v.push_back(pv[i + 1]);
    }
}

void OGLRenderer::BatchDrawBucket(BatchBucket &b, size_t first, size_t count) const
{
    count = std::min(count, b.v.size() - first);
    if (!count)
        return;
    b.m->GLUse();
    if (safe::IsEnabled(GL_FOG) == GL_TRUE)
    {
        GLfloat fc[4] = {b.fog[0], b.fog[1], b.fog[2], 1.0f};
        safe::Fogfv(GL_FOG_COLOR, fc);
    }
    safe::Normal3f(0.0f, 0.0f, 1.0f);
    const BatchVert *p = b.v.data() + first;
    safe::VertexPointer(3, GL_FLOAT, sizeof(BatchVert), &p->x);
    safe::ColorPointer(4, GL_FLOAT, sizeof(BatchVert), &p->r);
    if (b.soft)
        soft::Use();
    const bool is_water = waters.Use(b.water), is_liquid = b.liquid >= 0 && liquids_move;
    if (is_liquid && b.liquid >= LiquidSurfaces::FALLS)
        liquids.UseFall(b.liquid);
    else if (is_liquid)
        liquids.Use(mp->liquids.Pool(b.liquid), WaterSurfaces::RingsOn(mp->rings, (mp->maptic + Interp_Behind()) / TICRATE,
                                                                       mp->liquids.SectorsOf(b.liquid)));
    const bool is_solid = !b.soft && !is_water && !is_liquid && UseSolid(b.m, p, count);
    safe::TexCoordPointer(is_solid || b.soft ? 3 : 2, GL_FLOAT, sizeof(BatchVert), &p->s);
    safe::DrawArrays(GL_TRIANGLES, 0, (GLsizei)count);
    if (b.soft)
        soft::Done();
    if (is_solid)
        ShaderProg::UsePlain();
    if (is_water)
        waters.Done();
    if (is_liquid)
        liquids.Done();
}

/// The average color of the picture that is in use.
static water_color_t PictureColor()
{
    water_color_t c;
    GLint w[1] = {0}, h[1] = {0};
    safe::GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, w);
    safe::GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, h);
    size_t n = 1;
    for (const GLint v : w) n *= std::max(v, 0);
    for (const GLint v : h) n *= std::max(v, 0);
    if (!n)
        return c;
    std::vector<float> px(n * 4);
    safe::PixelStorei(GL_PACK_ALIGNMENT, 4);
    safe::GetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_FLOAT, px.data());
    float alpha = 0;
    for (const float v : px) // red, green, blue, alpha: each moves one place on
    {
        const float red = c.r;
        c.r = c.g;
        c.g = c.b;
        c.b = alpha;
        alpha = red + v / n;
    }
    return c;
}

/// A new view begins: is the camera in water?
void OGLRenderer::FindEyeWater()
{
    waters.Clear();
    const subsector_t *at = mp->GetSubsector(fixed_t(x), fixed_t(y));
    if (const ffloor_t *in = WaterAround(at->sector, fixed_t(z)))
        waters.EyeIn(WaterNumber(in));
}

/// Which of the waters in this view it is.
int OGLRenderer::WaterNumber(const ffloor_t *f)
{
    const int known = waters.Find(f->secnum);
    if (known >= 0)
        return known;
    Material *m = *f->toppic;
    water_color_t c;
    const std::string picture = safe::text(m->GetName());
    if (!waters.Known(picture, c))
    {
        m->GLUse();
        current_material = NULL;
        c = PictureColor();
        c = WaterDepths(c.r, c.g, c.b);
        waters.Learn(picture, c);
    }
    const float light = cv_grstaticlighting.value ? LightLevelToFloat(WaterLight(f)) : 1.0f;
    WaterSurfaces::body_t body;
    body.sector = f->secnum;
    body.depth.r = c.r * light;
    body.depth.g = c.g * light;
    body.depth.b = c.b * light;
    body.cover = (f->flags & FF_TRANSLUCENT) ? std::min(f->alpha, 255) / 255.0f * 0.4f : 1.0f;
    body.below = z < f->topheight->Float();
    const WaterFlow &flow = mp->Flow(f->secnum);
    if (flow.kind != WATER_ANY)
    {
        body.kind = flow.kind;
        body.wind_x = flow.wind_x;
        body.wind_y = flow.wind_y;
        body.flow = waters.FlowTexture(flow);
        body.wide = m->worldwidth;
        body.high = m->worldheight;
        if (body.kind == WATER_RIVER)
            body.depth = RiverDepths(body.depth);
    }
    return waters.Add(body);
}

const float SPRITE_REACH = 1.6f; ///< how far a lamp lights sprites, times its radius on the walls

/// The nearest of the lamps in \p found, as the eye sees them.  They get brighter than on the walls: there
/// it is only a glow, here it has to show the shape.
void OGLRenderer::TakeLamps(near_t &found, solid::light_t &light) const
{
    light.count = std::min(int(found.size()), int(solid::MAX_LIGHTS));
    std::partial_sort(found.begin(), found.begin() + light.count, found.end(),
                      [](const std::pair<float, const FrameLight *> &a,
                         const std::pair<float, const FrameLight *> &b) { return a.first < b.first; });
    for (int i = 0; i < light.count; i++)
    {
        const FrameLight &fl = *found[i].second;
        for (int k = 0; k < 3; k++)
            light.at[i][k] = view_mv[k] * fl.x + view_mv[4 + k] * fl.y + view_mv[8 + k] * fl.z + view_mv[12 + k];
        light.at[i][3] = fl.radius * SPRITE_REACH;
        light.color[i][0] = fl.r * 2.5f;
        light.color[i][1] = fl.g * 2.5f;
        light.color[i][2] = fl.b * 2.5f;
        light.color[i][3] = 1;
    }
}

/// Draws \p m, a sprite that is in use, with a shape and the lights around it: the quads in \p v, or the
/// weapon in the player's hands if that is NULL.
bool OGLRenderer::UseSolid(Material *m, const BatchVert *v, size_t count) const
{
    if (!cv_grsolid.value || m->mode != TEX_sprite || m->shader || m->tex.empty() || !m->tex[0].t)
        return false;
    float depth = 0;
    const GLuint shape = m->tex[0].t->GLShape(v == NULL, depth);
    if (!shape)
        return false;

    solid::light_t light;
    const float *mv = view_mv;
    if (v)
        for (int k = 0; k < 3; k++)
            light.up[k] = mv[8 + k];
    if (cv_grdynamiclighting.value)
    {
        static near_t found;
        found.clear();
        for (const FrameLight &fl : framelights)
        {
            float best = 1e9f;
            if (!v)
                best = sqrtf((fl.x - x) * (fl.x - x) + (fl.y - y) * (fl.y - y) + (fl.z - z) * (fl.z - z));
            else
                for (size_t i = 0; i < count; i += 6) // from the middle of each quad, less its size
                {
                    const BatchVert &a = v[i], &c = v[i + 2];
                    const float dx = (a.x + c.x) / 2 - fl.x, dy = (a.y + c.y) / 2 - fl.y, dz = (a.z + c.z) / 2 - fl.z;
                    best = std::min(best, sqrtf(dx * dx + dy * dy + dz * dz) - (c.z - a.z) / 2);
                }
            if (best < fl.radius * SPRITE_REACH)
                found.push_back({best / fl.radius, &fl});
        }
        TakeLamps(found, light);
    }
    return solid::Use(shape, depth, light, !v);
}

/// \param kind 0: no liquids, 1: falls, 2: pools
void OGLRenderer::DrawBuckets(int kind) const
{
    for (auto &b : batch_list)
        if (kind == (b.liquid < 0 ? 0 : b.liquid >= LiquidSurfaces::FALLS ? 1 : 2))
            BatchDrawBucket(b);
}

/// The light of lamps, added to surfaces that have been drawn.
void OGLRenderer::DrawLightRun(const std::vector<OvlVert> &v) const
{
    safe::Disable(GL_ALPHA_TEST);
    safe::BlendFunc(GL_SRC_ALPHA, GL_ONE);
    safe::DepthMask(GL_FALSE);
    safe::DepthFunc(GL_LEQUAL);
    safe::Enable(GL_POLYGON_OFFSET_FILL);
    safe::PolygonOffset(-1.0f, -2.0f);
    ShaderProg::DisableShaders();
    safe::Enable(GL_TEXTURE_2D);
    safe::BindTexture(GL_TEXTURE_2D, GetDynLightTex());
    const OvlVert *p = v.data();
    safe::VertexPointer(3, GL_FLOAT, sizeof(OvlVert), &p->x);
    safe::ColorPointer(4, GL_FLOAT, sizeof(OvlVert), &p->r);
    safe::TexCoordPointer(2, GL_FLOAT, sizeof(OvlVert), &p->s);
    safe::DrawArrays(GL_TRIANGLES, 0, (GLsizei)v.size());
    safe::Disable(GL_POLYGON_OFFSET_FILL);
    safe::DepthMask(GL_TRUE);
    safe::DepthFunc(GL_LESS);
    safe::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    safe::Enable(GL_ALPHA_TEST);
}

/// Looks for the liquids of a new level.
void OGLRenderer::FindLiquids()
{
    liquids.NoFalls();
    liquids_move = false;
    if (!cv_grliquids.value || (mp->liquids.level && mp->liquids.level == liquid_level))
        return;
    if (!mp->liquids.level)
    {
        mp->FindLiquids();
        mp->liquids.level = ++liquid_levels;
    }
    liquid_level = mp->liquids.level;
    liquids.NewLevel();
}

/// Which pool the floor here belongs to, -1 if it is drawn as a picture.
int OGLRenderer::PoolNumber(const subsector_t *ss, Material *m)
{
    if (!cv_grliquids.value || mp->liquids.spots.empty())
        return -1;
    int shows = liquids.Known(2 * m->id_number);
    if (shows < 0)
    {
        // somebody else's picture under the same name is not replaced
        shows = LiquidOfFlat(safe::text(m->GetName()));
        // an animation moves its pictures from one material to the next, so it is the name of the picture
        if (m->tex.empty() || !OriginalArt(safe::text(m->tex.front().t->GetName()), m->tex.front().t->lump))
            shows = LIQUID_NONE;
        liquids.Learn(2 * m->id_number, shows);
    }
    if (!shows)
        return -1;
    const int pool = mp->liquids.PoolOf(ss->sector->number);
    if (pool < 0)
        return -1;
    const int liquid = mp->liquids.Pool(pool).liquid;
    return liquid == shows || (liquid == LIQUID_BLOOD && shows == LIQUID_ROCK) ? pool : -1;
}

/// Which fall this part of a wall is, -1 if it is drawn as a picture.
int OGLRenderer::FallNumber(Material *m, float foot, float top, const sector_t *front)
{
    if (!cv_grliquids.value || !m || !front || batch_water >= 0 || batch_ordered)
        return -1;
    LiquidSurfaces::fall_t f;
    f.liquid = liquids.Known(2 * m->id_number + 1);
    if (f.liquid < 0)
    {
        f.liquid = LIQUID_NONE;
        if (!m->tex.empty())
        {
            DoomTexture *t = dynamic_cast<DoomTexture *>(m->tex.at(0).t);
            const fall_art_t art = LiquidOfWall(t ? safe::text(t->GetName()) : std::string());
            // somebody else's picture under the same name is not replaced
            if (art.liquid && t->patchcount == 1 && OriginalArt(art.patch, safe::item(t->patches, 1, 0)->patchlump))
                f.liquid = art.liquid;
        }
        liquids.Learn(2 * m->id_number + 1, f.liquid);
    }
    if (!f.liquid)
        return -1;
    f.foot = foot;
    f.top = top;
    f.wide = m->worldwidth;
    if (std::fabs(foot - front->floorheight.Float()) < 8)
        f.foam = mp->liquids.PoolOf(front->number) >= 0 ? 1.0f : 0.4f;
    return liquids.Fall(f);
}

/// True if light from one of the pools can be in the view.
bool OGLRenderer::LiquidLight() const
{
    std::vector<float> mv;
    for (const float v : cached_mv)
        mv.push_back(v);
    for (const LiquidMap::lit_t &l : mp->liquids.lit)
    {
        // is a corner of its rectangle before the eye?
        const float fx = mv.at(2), fy = mv.at(6), off = mv.at(14);
        const float nearest = std::min(fx * l.x1, fx * l.x2) + std::min(fy * l.y1, fy * l.y2) + off;
        if (l.x1 < l.x2 && nearest < std::fabs(mv.at(10)) * 2000)
            return true;
    }
    return false;
}

/// The liquids on floors, after everything else that is opaque: they mirror it.
void OGLRenderer::DrawLiquids(const int (&port)[4])
{
    const float now = (mp->maptic + Interp_Behind()) / TICRATE;
    if (cv_grliquids.value && LiquidLight())
        liquids.Light(port, now, mp->liquids, postfx.GBufferBound());
    bool pools = false, falls = false;
    for (size_t i = 0; i < batch_list.size(); i++)
        if (!batch_list.at(i).v.empty())
        {
            falls = falls || batch_list.at(i).liquid >= LiquidSurfaces::FALLS;
            pools = pools || (batch_list.at(i).liquid >= 0 && batch_list.at(i).liquid < LiquidSurfaces::FALLS);
        }
    if (!pools && !falls)
        return;
    safe::ActiveTexture(GL_TEXTURE0);
    safe::Enable(GL_TEXTURE_2D);
    safe::ClientActiveTexture(GL_TEXTURE0);
    safe::EnableClientState(GL_VERTEX_ARRAY);
    safe::EnableClientState(GL_COLOR_ARRAY);
    safe::EnableClientState(GL_TEXTURE_COORD_ARRAY);
    if (falls)
    {
        liquids_move = liquids.BeginFalls(now);
        DrawBuckets(1);
    }
    if (pools)
    {
        safe::ActiveTexture(GL_TEXTURE5);
        const unsigned ripples = waters.Ripples();
        if (mp->liquids.swamp)
            liquids.Trail(mp->trail, now, x, y);
        liquids_move = liquids.Begin(port, now, mp->liquids, ripples);
        safe::ActiveTexture(GL_TEXTURE0);
        DrawBuckets(2);
    }
    if (!ovl_batch.at(1).empty())
        DrawLightRun(ovl_batch.at(1));
    ovl_batch.at(1).clear();
    safe::DisableClientState(GL_VERTEX_ARRAY);
    safe::DisableClientState(GL_COLOR_ARRAY);
    safe::DisableClientState(GL_TEXTURE_COORD_ARRAY);
    safe::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    current_material = NULL;
}

// transparent == false: opaque surfaces + their light overlays (before the actors are drawn).
// transparent == true: translucent/masked surfaces, drawn after the actors like legacy_one's
// HWR_Render3DWater, so sprites below a lava/water surface are seen through it.
void OGLRenderer::BatchFlush(bool transparent) const
{
    batching = false;
    bool any = transparent ? !masked_runs.empty() || !trans_quads.empty() : !ovl_batch.at(0).empty();
    if (!transparent)
        for (auto &b : batch_list)
            if (!b.v.empty()) { any = true; break; }
    if (!any)
        return;

    safe::ActiveTexture(GL_TEXTURE0);
    safe::Enable(GL_TEXTURE_2D);
    safe::Enable(GL_ALPHA_TEST);
    safe::AlphaFunc(GL_GREATER, 0.02f);
    safe::Enable(GL_BLEND);
    safe::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    safe::TexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    safe::ClientActiveTexture(GL_TEXTURE0);
    safe::EnableClientState(GL_VERTEX_ARRAY);
    safe::EnableClientState(GL_COLOR_ARRAY);
    safe::EnableClientState(GL_TEXTURE_COORD_ARRAY);

    GLfloat saved_fog[4] = {fog_color[0], fog_color[1], fog_color[2], 1.0f};
    const bool fog_on = safe::IsEnabled(GL_FOG) == GL_TRUE;

    // 1. opaque surfaces
    if (!transparent)
    {
        static const bool bdbg = getenv("DOOMLEGACY_BATCHDBG") != nullptr;
        static int bdbg_n = 0;
        if (bdbg && (bdbg_n++ % 200) == 100)
        {
            for (auto &b : batch_list)
                if (!b.v.empty())
                    fprintf(stderr, "BATCH %-10s mode=%d masked=%d verts=%zu aniso=%d\n", b.m->GetName(), (int)b.m->mode,
                            (b.m->tex.size() && b.m->tex[0].t && b.m->tex[0].t->Masked()) ? 1 : 0, b.v.size(), (int)b.m->tex.size());
            for (auto &b : masked_runs)
                if (b.m && !b.v.empty())
                    fprintf(stderr, "ORDERED %-10s verts=%zu\n", b.m->GetName(), b.v.size());
        }
    }
    if (!transparent)
    {
        DrawBuckets(0);
        // The liquids come after the sprites.  Until then their old pictures are there, for the soft edges of
        // the sprites to blend with, but not in the depth.
        safe::DepthMask(GL_FALSE);
        DrawBuckets(2);
        DrawBuckets(1);
        safe::DepthMask(GL_TRUE);
    }

    // 2. additive dynamic-light overlays over the finished opaque surfaces
    if (!transparent && !ovl_batch.at(0).empty())
    {
        if (fog_on)
            safe::Fogfv(GL_FOG_COLOR, saved_fog);
        DrawLightRun(ovl_batch.at(0));
        ovl_batch.at(0).clear();
    }

    // 3. transparent surfaces (railings, grates, water) and their own overlays, in order,
    // with the see-through sprites (smoke, blood, spectres) in their places among them
    std::vector<std::pair<size_t, const SpriteQuad *>> sprites;
    if (transparent)
    {
        for (const SpriteQuad &q : trans_quads)
            sprites.emplace_back(SpritePlace(q), &q);
        std::stable_sort(sprites.begin(), sprites.end(), [](const std::pair<size_t, const SpriteQuad *> &a,
                                                            const std::pair<size_t, const SpriteQuad *> &b)
                         { return a.first != b.first ? a.first < b.first : a.second->depth > b.second->depth; });
    }
    size_t next_sprite = 0;
    // draw the sprites that belong before this masked poly
    auto drawSprites = [&](size_t before)
    {
        if (next_sprite == sprites.size() || sprites[next_sprite].first > before)
            return;
        BatchBucket s;
        safe::Disable(GL_CULL_FACE);
        for (; next_sprite < sprites.size() && sprites[next_sprite].first <= before; next_sprite++)
        {
            const SpriteQuad &q = *sprites[next_sprite].second;
            if (s.m != q.m || s.soft != q.soft)
            {
                BatchDrawBucket(s);
                s.v.clear();
                s.m = q.m;
                s.soft = q.soft;
                for (int k = 0; k < 3; k++) s.fog[k] = saved_fog[k];
                frame_sprite_batches++;
            }
            for (int k : {0, 1, 2, 0, 2, 3})
                s.v.push_back(q.v[k]);
        }
        BatchDrawBucket(s);
        safe::Enable(GL_CULL_FACE);
    };

    size_t poly = 0;
    if (transparent)
    for (size_t r = 0; r < masked_runs.size(); r++)
    {
        BatchBucket &b = masked_runs[r];
        if (b.m)
        {
            size_t done = 0;
            for (; poly < masked_polys.size() && masked_polys[poly].run == r; poly++)
                if (next_sprite < sprites.size() && sprites[next_sprite].first <= poly)
                {
                    BatchDrawBucket(b, done, masked_polys[poly].first - done);
                    done = masked_polys[poly].first;
                    drawSprites(poly);
                }
            BatchDrawBucket(b, done);
            continue;
        }
        if (b.ov.empty())
            continue;
        if (fog_on)
            safe::Fogfv(GL_FOG_COLOR, saved_fog);
        DrawLightRun(b.ov);
    }
    drawSprites(size_t(-1));

    if (fog_on)
        safe::Fogfv(GL_FOG_COLOR, saved_fog);
    safe::DisableClientState(GL_VERTEX_ARRAY);
    safe::DisableClientState(GL_COLOR_ARRAY);
    safe::DisableClientState(GL_TEXTURE_COORD_ARRAY);
    safe::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    current_material = NULL; // force the next surface to rebind its texture
}

void OGLRenderer::DrawDynLightOverlay(const float *v, int n, float nx, float ny, float nz, bool wall) const
{
    DbgTimer _t(dbg_t_overlay);
    dbg_ovl_calls++;
    if (!cv_grdynamiclighting.value || framelights.empty() || n < 3 || postfx.GBufferBound())
        return; // the light pass adds them later
    if (!wall) dbg_ovl_floor++;
    float mn[3] = {v[0], v[1], v[2]}, mx[3] = {v[0], v[1], v[2]};
    for (int i = 1; i < n; i++)
        for (int k = 0; k < 3; k++)
        {
            mn[k] = std::min(mn[k], v[i * 3 + k]);
            mx[k] = std::max(mx[k], v[i * 3 + k]);
        }
    bool started = false, alpha_was_on = false;
    // Candidate lights from the spatial grid (order is irrelevant: the overlay is additive).
    static std::vector<int> cand;
    cand.clear();
    if (lg_stamp.size() == framelights.size())
    {
        if (++lg_cur == 0) { std::fill(lg_stamp.begin(), lg_stamp.end(), 0u); lg_cur = 1; }
        for (int i : lg_always) { lg_stamp[i] = lg_cur; cand.push_back(i); }
        if (lg_w > 0)
        {
            int x0 = (int)std::floor((mn[0] - lg_minx) / LG_CELL), x1 = (int)std::floor((mx[0] - lg_minx) / LG_CELL);
            int y0 = (int)std::floor((mn[1] - lg_miny) / LG_CELL), y1 = (int)std::floor((mx[1] - lg_miny) / LG_CELL);
            x0 = std::max(x0, 0); y0 = std::max(y0, 0); x1 = std::min(x1, lg_w - 1); y1 = std::min(y1, lg_h - 1);
            for (int cy = y0; cy <= y1; cy++)
                for (int cx = x0; cx <= x1; cx++)
                    for (int i : lg_cells[(size_t)cy * lg_w + cx])
                        if (lg_stamp[i] != lg_cur) { lg_stamp[i] = lg_cur; cand.push_back(i); }
        }
    }
    else
        for (size_t i = 0; i < framelights.size(); i++) cand.push_back((int)i);
    for (size_t ci = 0; ci < cand.size(); ci++)
    {
        const FrameLight &fl = framelights[cand[ci]];
        float R = fl.radius;
        if (R <= 1.0f || !LightAllowed(fl, wall))
            continue;
        // Light must be in front of the surface and within reach.
        float d = (fl.x - v[0]) * nx + (fl.y - v[1]) * ny + (fl.z - v[2]) * nz;
        if (d <= 0.0f || d >= R)
            continue;
        // Sphere / bounding box test.
        float ds = 0;
        const float lp[3] = {fl.x, fl.y, fl.z};
        for (int k = 0; k < 3; k++)
        {
            float e = lp[k] < mn[k] ? mn[k] - lp[k] : (lp[k] > mx[k] ? lp[k] - mx[k] : 0.0f);
            ds += e * e;
        }
        if (ds >= R * R)
            continue;
        if (batching)
        {
            // Deferred: collect as triangles; drawn in BatchFlush after all surfaces.
            dbg_ovl_polys++;
            float kk = 1.0f - (d * d) / (R * R);
            float scl = 0.5f / R;
            float ghx = ny, ghy = -nx;
            OvlVert pv[64];
            int cnt = std::min(n, 64);
            for (int i = 0; i < cnt; i++)
            {
                float px = v[i * 3 + 0], py = v[i * 3 + 1], pz = v[i * 3 + 2];
                float s2, t2;
                if (wall)
                {
                    s2 = 0.5f + ((px - fl.x) * ghx + (py - fl.y) * ghy) * scl;
                    t2 = 0.5f + (pz - fl.z) * scl * 1.2f;
                }
                else
                {
                    s2 = 0.5f + (px - fl.x) * scl;
                    t2 = 0.5f + (py - fl.y) * scl;
                }
                // Per vertex, or a whole ceiling polygon is one flat colour and the
                // clamped light texture smears the hotspot across the room.
                float dx = px - fl.x, dy = py - fl.y, dz = pz - fl.z;
                float dist = sqrtf(dx * dx + dy * dy + dz * dz);
                float atten = kk * (1.0f - dist / R);
                if (atten < 0.0f)
                    atten = 0.0f;
                pv[i] = {px, py, pz, fl.r * atten, fl.g * atten, fl.b * atten, atten, s2, t2};
            }
            std::vector<OvlVert> *dst = &ovl_batch.at(batch_liquid >= 0);
            if (batch_ordered)
            {
                if (masked_runs.empty() || masked_runs.back().m != NULL)
                    masked_runs.emplace_back(); // overlay run (m == NULL)
                dst = &masked_runs.back().ov;
            }
            for (int i = 1; i + 1 < cnt; i++)
            {
                dst->push_back(pv[0]);
                dst->push_back(pv[i]);
                dst->push_back(pv[i + 1]);
            }
            continue;
        }
        if (!started)
        {
            started = true;
            alpha_was_on = safe::IsEnabled(GL_ALPHA_TEST) == GL_TRUE;
            safe::Enable(GL_BLEND);
            safe::BlendFunc(GL_SRC_ALPHA, GL_ONE);
            safe::Disable(GL_ALPHA_TEST);
            safe::DepthMask(GL_FALSE);
            safe::DepthFunc(GL_LEQUAL);
            // The overlay is coplanar with the surface it lights.  Some drivers (Intel on
            // Windows) do not give it bit-identical depth, so it would fail LEQUAL and the
            // floor would stay unlit; pull it slightly toward the camera.
            safe::Enable(GL_POLYGON_OFFSET_FILL);
            safe::PolygonOffset(-1.0f, -2.0f);
            safe::Enable(GL_TEXTURE_2D);
            safe::BindTexture(GL_TEXTURE_2D, GetDynLightTex());
            safe::TexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        }
        dbg_ovl_polys++;
        float k = 1.0f - (d * d) / (R * R); // 1.x DL_HIGH_QUALITY alpha falloff
        float sc = 0.5f / R;
        float hx = ny, hy = -nx; // horizontal direction along a wall
        safe::Begin(GL_POLYGON);
        for (int i = 0; i < n; i++)
        {
            float px = v[i * 3 + 0], py = v[i * 3 + 1], pz = v[i * 3 + 2];
            float s, t;
            if (wall)
            {
                s = 0.5f + ((px - fl.x) * hx + (py - fl.y) * hy) * sc;
                t = 0.5f + (pz - fl.z) * sc * 1.2f;
            }
            else
            {
                s = 0.5f + (px - fl.x) * sc;
                t = 0.5f + (py - fl.y) * sc;
            }
            float dx = px - fl.x, dy = py - fl.y, dz = pz - fl.z;
            float dist = sqrtf(dx * dx + dy * dy + dz * dz);
            float atten = k * (1.0f - dist / R);
            if (atten < 0.0f)
                atten = 0.0f;
            safe::Color4f(fl.r * atten, fl.g * atten, fl.b * atten, atten);
            safe::TexCoord2f(s, t);
            safe::Vertex3f(px, py, pz);
        }
        safe::End();
    }
    if (started)
    {
        safe::Disable(GL_POLYGON_OFFSET_FILL);
        safe::DepthMask(GL_TRUE);
        safe::DepthFunc(GL_LESS);
        safe::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        if (alpha_was_on) safe::Enable(GL_ALPHA_TEST); // transparent wall texels must not write depth
        safe::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
        current_material = NULL; // force the next surface to rebind its texture
    }
}

/// Accumulate dynamic light RGB contribution at world point (px, py, pz).
/// Results are added (not clamped) into r, g, b — caller clamps to [0,1].
void OGLRenderer::AccumDynLight(float px, float py, float pz,
                                float &r, float &g, float &b) const
{
    for (size_t i = 0; i < framelights.size(); i++)
    {
        const FrameLight &fl = framelights[i];
        float dx = px - fl.x, dy = py - fl.y, dz = pz - fl.z;
        float dist2 = dx*dx + dy*dy + dz*dz;
        if (dist2 >= fl.radius * fl.radius)
            continue;
        float atten = 1.0f - sqrtf(dist2) / fl.radius;
        r += fl.r * atten;
        g += fl.g * atten;
        b += fl.b * atten;
    }
}

/// Transform framelights world positions to eye-space and upload to the shader.
/// Called once per surface when a GLSL shader is active — replaces CPU AccumDynLight.
void OGLRenderer::SetShaderDynamicLights(ShaderProg *prog) const
{
    // Phase 3.1: when the deferred light pass is active, dynamic lights are
    // accumulated in a separate screen-space pass after the geometry pass.
    // Zero out the forward shader's dynamic light count to avoid double-counting.
    if (postfx.GBufferBound())
    {
        prog->SetDynamicLights(NULL, NULL, 0);
        return;
    }

    // Pick the MAX_SHADER_LIGHTS lights nearest the camera (maps like Phobia
    // have hundreds of emitters; taking the first N in list order drops the
    // lights next to the player).
    int total = (int)framelights.size();
    int count = total < MAX_SHADER_LIGHTS ? total : MAX_SHADER_LIGHTS;
    if (count == 0)
    {
        prog->SetDynamicLights(NULL, NULL, 0);
        return;
    }
    int order[MAX_SHADER_LIGHTS]{};
    if (total <= MAX_SHADER_LIGHTS)
    {
        for (int i = 0; i < count; i++) order[i] = i;
    }
    else
    {
        float bestd[MAX_SHADER_LIGHTS]{};
        int n = 0;
        for (int i = 0; i < total; i++)
        {
            const FrameLight &fl = framelights[i];
            if (fl.radius <= 1.0f) continue; // too small to light anything
            float dx = fl.x - x, dy = fl.y - y, dz = fl.z - z;
            float d = dx*dx + dy*dy + dz*dz - fl.radius * fl.radius; // distance to light's edge
            int pos = n < count ? n++ : count;
            if (pos == count)
            {
                int worst = 0;
                for (int k = 1; k < count; k++) if (bestd[k] > bestd[worst]) worst = k;
                if (d >= bestd[worst]) continue;
                pos = worst;
            }
            bestd[pos] = d; order[pos] = i;
        }
        count = n;
        if (count == 0) { prog->SetDynamicLights(NULL, NULL, 0); return; }
    }

    // Use cached MV instead of safe::GetFloatv(eliminates per-surface GPU stall)
    const GLfloat *mv = cached_mv;

    float eyePos[MAX_SHADER_LIGHTS * 4]{};
    float colors[MAX_SHADER_LIGHTS * 3]{};

    for (int i = 0; i < count; i++)
    {
        const FrameLight &fl = framelights[order[i]];
        float wx = fl.x, wy = fl.y, wz = fl.z;
        // Column-major MV multiply: eye = MV * [wx wy wz 1]
        eyePos[i*4+0] = mv[0]*wx + mv[4]*wy + mv[8] *wz + mv[12];
        eyePos[i*4+1] = mv[1]*wx + mv[5]*wy + mv[9] *wz + mv[13];
        eyePos[i*4+2] = mv[2]*wx + mv[6]*wy + mv[10]*wz + mv[14];
        eyePos[i*4+3] = fl.radius;
        colors[i*3+0] = fl.r;
        colors[i*3+1] = fl.g;
        colors[i*3+2] = fl.b;
    }
    prog->SetDynamicLights(eyePos, colors, count);
}

// ---------------------------------------------------------------------------
// Blob shadow system (Phase 4)
// ---------------------------------------------------------------------------

/// Build a 64×64 circular gradient texture used for all blob shadows.
/// Alpha is highest at the centre, zero at the edges.  Called once from InitGLState.
void OGLRenderer::InitShadowTexture()
{
    const int SIZE = 64;
    unsigned char data[SIZE * SIZE * 4]{};
    const float cx = SIZE * 0.5f, cy = SIZE * 0.5f;
    const float maxDist = SIZE * 0.5f;

    for (int y = 0; y < SIZE; y++)
    {
        for (int x = 0; x < SIZE; x++)
        {
            float dx = x - cx, dy = y - cy;
            float dist = sqrtf(dx*dx + dy*dy);
            float a = 1.0f - dist / maxDist;
            if (a < 0.0f) a = 0.0f;
            a = a * a;  // quadratic falloff — softer edge
            int i = (y * SIZE + x) * 4;
            data[i+0] = 0;
            data[i+1] = 0;
            data[i+2] = 0;
            data[i+3] = (unsigned char)(a * 200);  // peak alpha ~78%
        }
    }

    safe::GenTextures(1, &shadowTex);
    safe::BindTexture(GL_TEXTURE_2D, shadowTex);
    safe::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, SIZE, SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

/// Load the real 1.x CORONA lump (8-byte header + 256x256 AI88) used for corona halos.
/// Falls back to a Gaussian if the lump is missing.
void OGLRenderer::InitCoronaTexture()
{
    safe::GenTextures(1, &coronaTex);
    safe::BindTexture(GL_TEXTURE_2D, coronaTex);

    int lump = fc.FindNumForName("CORONA");
    if (lump >= 0 && fc.LumpLength(lump) >= 8 + 256 * 256 * 2)
    {
        const byte *p = static_cast<const byte *>(fc.CacheLumpNum(lump, PU_STATIC));
        static unsigned char data[256 * 256 * 4]{};
        const byte *src = p + 8;
        for (int i = 0; i < 256 * 256; i++)
        {
            data[i*4+0] = data[i*4+1] = data[i*4+2] = src[i*2];
            data[i*4+3] = src[i*2+1];
        }
        safe::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 256, 256, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    }
    else
    {
        const int SIZE = 64;
        static unsigned char data[SIZE * SIZE * 4]{};
        const float c0 = SIZE * 0.5f, inv2s2 = 1.0f / (2.0f * SIZE * 0.22f * SIZE * 0.22f);
        for (int y = 0; y < SIZE; y++)
            for (int x = 0; x < SIZE; x++)
            {
                float dx = x - c0, dy = y - c0;
                int i = (y * SIZE + x) * 4;
                data[i] = data[i+1] = data[i+2] = 255;
                data[i+3] = (unsigned char)(expf(-(dx*dx + dy*dy) * inv2s2) * 255);
            }
        safe::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, SIZE, SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    }
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void OGLRenderer::UploadMatrixUBO()
{
    if (!matrix_ubo) return;

    // Compute MVP = proj * mv (column-major matrix multiply)
    GLfloat mvp[16]{};
    for (int col = 0; col < 4; col++)
        for (int row = 0; row < 4; row++) {
            float sum = 0.0f;
            for (int k = 0; k < 4; k++)
                sum += cached_proj[k*4+row] * cached_mv[col*4+k];
            mvp[col*4+row] = sum;
        }

    safe::BindBuffer(GL_UNIFORM_BUFFER, matrix_ubo);
    safe::BufferSubData(GL_UNIFORM_BUFFER, 0,   64, cached_mv);
    safe::BufferSubData(GL_UNIFORM_BUFFER, 64,  64, cached_proj);
    safe::BufferSubData(GL_UNIFORM_BUFFER, 128, 64, mvp);
    safe::BindBuffer(GL_UNIFORM_BUFFER, 0);
}

/// Draw a blob shadow on the floor under `thing`.
/// Only monsters and players cast shadows (Doom64 style — items do not).
/// The shadow fades as the actor rises above the floor, giving a height cue.
void OGLRenderer::DrawBlobShadow(Actor *thing) const
{
    if (!shadowTex)
        return;

    // Skip projectiles, out-of-sector actors, and invisible actors.
    if (thing->flags & (MF_MISSILE | MF_NOSECTOR))
        return;

    if (cv_grsoft.value && (thing->flags & (MF_NOBLOCKMAP | MF_SHADOW)))
        return;
    // Only monsters and players cast shadows — items and decorations only darken the floor they are on.
    bool isMonster = (thing->flags & MF_COUNTKILL) != 0;
    bool isPlayer  = (dynamic_cast<const PlayerPawn *>(thing) != NULL);
    const bool isThing = !isMonster && !isPlayer;
    if (isThing && !cv_grsoft.value)
        return;

    float floorZ      = thing->floorz.Float();
    float actorZ      = thing->pos.z.Float();
    float heightAbove = actorZ - floorZ;

    // Fade and shrink as the actor rises (full at floor, gone at 192 units up).
    float fade = 1.0f - heightAbove / 192.0f;
    if (fade <= 0.0f) return;
    if (fade > 1.0f)  fade = 1.0f;

    // Shadow radius matches the actor's collision footprint exactly (1:1).
    float shadowRadius = thing->radius.Float() * fade;
    if (isThing)
    {
        bool flip = 0;
        float turn = 0;
        const spritepres_t *pres = dynamic_cast<const spritepres_t *>(thing->pres);
        const Material *m = pres && heightAbove < 1 ? pres->SeenFrom(thing, x, y, flip, turn) : NULL;
        if (!m)
            return;
        shadowRadius = min(32.0f, 0.6f * m->worldwidth);
    }
    if (shadowRadius < 4.0f)
        return;

    float ax = thing->pos.x.Float();
    float ay = thing->pos.y.Float();
    float az = floorZ + 0.5f;  // just above the floor to avoid z-fighting

    // Phase E: find the nearest dynamic light within 256 units.
    // Brighter/closer lights cast a slightly directional shadow and reduce
    // the blob's opacity (the floor is already lit, so the shadow is less noticeable).
    float shadowOpacity = fade;
    float offsetX = 0.0f, offsetY = 0.0f;
    {
        float bestDist2 = 256.0f * 256.0f;
        const FrameLight *nearest = NULL;
        for (size_t li = 0; li < framelights.size(); li++)
        {
            const FrameLight &fl = framelights[li];
            float dx = ax - fl.x, dy = ay - fl.y;
            float d2 = dx*dx + dy*dy;
            if (d2 < bestDist2) { bestDist2 = d2; nearest = &fl; }
        }
        if (nearest)
        {
            float atten = 1.0f - sqrtf(bestDist2) / 256.0f;
            float brightness = (nearest->r * 0.299f + nearest->g * 0.587f + nearest->b * 0.114f)
                               * atten;
            // Bright light → lighter shadow (floor is already lit)
            shadowOpacity *= 1.0f - brightness * 0.5f;

            // Offset shadow slightly away from light source (directional shadow).
            float ldx = ax - nearest->x, ldy = ay - nearest->y;
            float llen = sqrtf(ldx*ldx + ldy*ldy);
            if (llen > 1.0f)
            {
                float shift = shadowRadius * 0.25f * atten;
                offsetX = (ldx / llen) * shift;
                offsetY = (ldy / llen) * shift;
            }
        }
    }

    safe::BindTexture(GL_TEXTURE_2D, shadowTex);
    safe::Enable(GL_BLEND);
    safe::BlendFunc(GL_ZERO, GL_ONE_MINUS_SRC_ALPHA);
    safe::Disable(GL_ALPHA_TEST);   // gradient would be clipped at alpha < 0.5
    safe::DepthMask(GL_FALSE);      // read depth but don't write it

    float cx = ax + offsetX, cy = ay + offsetY;
    if (cv_grshadows.value != 1 || isThing) // the outline says where the light is; this only where the feet are
    {
        cx = ax;
        cy = ay;
        shadowOpacity = 0.6f * fade;
    }
    safe::Color4f(0.0f, 0.0f, 0.0f, shadowOpacity);
    safe::Begin(GL_QUADS);
    safe::TexCoord2f(0.0f, 0.0f); safe::Vertex3f(cx - shadowRadius, cy - shadowRadius, az);
    safe::TexCoord2f(1.0f, 0.0f); safe::Vertex3f(cx + shadowRadius, cy - shadowRadius, az);
    safe::TexCoord2f(1.0f, 1.0f); safe::Vertex3f(cx + shadowRadius, cy + shadowRadius, az);
    safe::TexCoord2f(0.0f, 1.0f); safe::Vertex3f(cx - shadowRadius, cy + shadowRadius, az);
    safe::End();
}

/// A ray that looks for the first wall up to the ceiling in its way.
static struct
{
    float x, y, dx, dy, hit;
} ray;

static bool RayLine(line_t *l)
{
    const float lx = l->v1->x.Float(), ly = l->v1->y.Float();
    const float ex = l->v2->x.Float() - lx, ey = l->v2->y.Float() - ly;
    const float den = ray.dx * ey - ray.dy * ex;
    if (fabsf(den) < 1e-6f)
        return true;
    const float t = ((lx - ray.x) * ey - (ly - ray.y) * ex) / den;
    const float u = ((lx - ray.x) * ray.dy - (ly - ray.y) * ray.dx) / den;
    if (t <= 0 || t >= ray.hit || u < 0 || u > 1)
        return true;
    if (l->backsector && l->frontsector)
    {
        const float low = max(l->frontsector->floorheight, l->backsector->floorheight).Float();
        const float high = min(l->frontsector->ceilingheight, l->backsector->ceilingheight).Float();
        if (low < high)
            return true;
    }
    ray.hit = t;
    return true;
}

/// Which part of the way it gets, 1 is all of it.
static float Reaches(blockmap_t *map, const float from[2], const float to[2])
{
    ray = {from[0], from[1], to[0] - from[0], to[1] - from[1], 1};
    int ox = 0, oy = 0, w = 0, h = 0;
    map->SightGeometry(ox, oy, w, h);
    const fixed_t ax = from[0], ay = from[1], bx = to[0], by = to[1];
    validcount++;
    for (int cy = max(0, map->CellY(min(ay, by))); cy <= min(h - 1, map->CellY(max(ay, by))); cy++)
        for (int cx = max(0, map->CellX(min(ax, bx))); cx <= min(w - 1, map->CellX(max(ax, bx))); cx++)
            map->SightBlockLines(cx, cy, RayLine);
    return ray.hit;
}

/// Shadows of all things that stand in the light, with their outline.  Only the level may have been
/// drawn, for they fall on it.
void OGLRenderer::DrawOutlineShadows() const
{
    if (!mp || !mp->blockmap)
        return;
    const float VISIBLE = 1500;
    bool begun = false;

    for (int i = 0; i < mp->numsectors; i++)
        for (Actor *th = mp->sectors[i].thinglist; th; th = th->snext)
        {
            const float px = th->pos.x.Float(), py = th->pos.y.Float(), pz = th->pos.z.Float();
            const float seen = hypotf(px - x, py - y);
            if (seen > VISIBLE || (th->flags2 & MF2_DONTDRAW) || (th->flags & (MF_MISSILE | MF_NOSECTOR | MF_SHADOW)))
                continue;
            spritepres_t *pres = dynamic_cast<spritepres_t *>(th->pres);
            // what shines or is seen through throws no shadow
            if (!pres || pres->GetFrameFlags() & (TFF_FULLBRIGHT | TFF_TRANSMASK | TFF_SMOKESHADE))
                continue;
            const float ex = cached_mv[0] * px + cached_mv[4] * py + cached_mv[8] * pz + cached_mv[12];
            const float ez = cached_mv[2] * px + cached_mv[6] * py + cached_mv[10] * pz + cached_mv[14];
            if (ez > 350 || (fabsf(ex) - 350) * cached_proj[0] > 350 - ez) // its shadow is not in view either
                continue;

            struct
            {
                float at[3], strength, soft, reach;
            } light[3];
            int lights = 0;
            float lit = 0;
            // the two lamps that light it most
            const float middle = pz + 0.5f * th->height.Float();
            if (cv_grdynamiclighting.value)
                for (const FrameLight &fl : framelights)
                {
                    const float z = fl.coronaz < 1e8f ? fl.coronaz : fl.z, d = hypotf(fl.x - px, fl.y - py);
                    const float REACH = 2.5f; // farther than its glow: it is the light of the room too
                    const float glow = 1 - sqrtf(d * d + (z - middle) * (z - middle)) / (fl.radius * REACH);
                    // from right above there is no outline
                    if (glow <= 0 || d < max(8.0f, 0.4f * fabsf(z - middle)))
                        continue;
                    const float s = min(0.8f, 2.2f * glow * max(fl.r, max(fl.g, fl.b)));
                    int k = lights;
                    if (lights == 2)
                    {
                        k = light[0].strength < light[1].strength ? 0 : 1;
                        if (light[k].strength >= s)
                            continue;
                    }
                    else
                        lights++;
                    // most lamps are lower than a monster: its shadow would be a big blur on the ceiling
                    light[k] = {{fl.x, fl.y, max(z, pz + 1.6f * th->height.Float())}, s, 0.05f, 260};
                }
            const float here[2] = {px, py};
            for (int k = 0; k < lights; k++)
                if (Reaches(mp->blockmap, here, light[k].at) < 1) // behind a wall
                    light[k--] = light[--lights];
            for (int k = 0; k < lights; k++)
                lit = max(lit, light[k].strength);
            // Without a lamp the light of the room comes from high above, and outside from the sun.
            {
                const float az = cv_grsunazimuth.value * float(M_PI / 180);
                const bool outside = mp->sectors[i].SkyCeiling();
                const float up = tanf((outside ? min(max(cv_grsunaltitude.value, 35), 60) : 55) * float(M_PI / 180));
                const float D = 4000, s = (outside ? 0.65f : 0.5f) * (1 - lit / 0.8f);
                if (s > 0.05f)
                    light[lights++] = {{px + D * sinf(az), py + D * cosf(az), pz + D * up}, s, outside ? 0.02f : 0.07f, 160};
            }

            for (int k = 0; k < lights; k++)
            {
                cast::card_t c;
                float turn = 0;
                const Material *m = pres->SeenFrom(th, light[k].at[0], light[k].at[1], c.flip, turn);
                if (!m || m->tex.empty() || !m->tex[0].t)
                    continue;
                c.strength = light[k].strength * min(1.0f, 4 * (1 - seen / VISIBLE));
                c.left = m->leftoffs;
                c.top = SpriteTop(m->topoffs, m->worldheight);
                c.width = m->worldwidth;
                c.height = m->worldheight;
                c.round = !pres->HasSides() && c.width < 1.3f * c.height; // what lies there is not
                c.foot[0] = px;
                c.foot[1] = py;
                c.foot[2] = pz;
                memcpy(c.light, light[k].at, sizeof(c.light));
                c.soft = light[k].soft;
                c.length = light[k].reach;
                const float d = hypotf(px - c.light[0], py - c.light[1]);
                const float past[2] = {px + (px - c.light[0]) * c.length / d, py + (py - c.light[1]) * c.length / d};
                c.end = d + c.length * Reaches(mp->blockmap, here, past) + 4;
                c.tex = m->tex[0].t->GLPrepare();
                if (!begun)
                {
                    cast::view_t v = {{x, y, z}, {}};
                    safe::GetIntegerv(GL_VIEWPORT, v.port);
                    if (!cast::Begin(v, postfx.GBufferBound()))
                        return;
                    begun = true;
                }
                cast::Draw(c);
            }
        }
    if (begun)
    {
        cast::End();
        ShaderProg::UsePlain();
    }
}

/// Draw blob shadows for every actor in the map in a single pass after all
/// floor geometry has been rendered.  The depth test clips each shadow quad
/// to whichever floor faces it overlaps, so shadows span subsector boundaries.
void OGLRenderer::DrawAllBlobShadows() const
{
    if (!mp || !shadowTex)
        return;

    // Set up shadow state once for the whole pass.
    GLboolean was_blend = 0, was_depth = 0, was_tex2d = 0, was_alpha = 0, was_depth_mask = 0;
    GLint saved_depth_func = 0, saved_blend_src = 0, saved_blend_dst = 0;
    safe::GetBooleanv(GL_BLEND,            &was_blend);
    safe::GetBooleanv(GL_DEPTH_TEST,       &was_depth);
    safe::GetBooleanv(GL_TEXTURE_2D,       &was_tex2d);
    safe::GetBooleanv(GL_ALPHA_TEST,       &was_alpha);
    safe::GetBooleanv(GL_DEPTH_WRITEMASK,  &was_depth_mask);
    safe::GetIntegerv(GL_DEPTH_FUNC,       &saved_depth_func);
    safe::GetIntegerv(GL_BLEND_SRC,        &saved_blend_src);
    safe::GetIntegerv(GL_BLEND_DST,        &saved_blend_dst);
    safe::Enable(GL_TEXTURE_2D);
    safe::Enable(GL_BLEND);
    safe::Enable(GL_DEPTH_TEST);
    safe::DepthFunc(GL_LEQUAL);     // ≤ so the shadow sits on the floor surface

    for (int i = 0; i < mp->numsectors; i++)
    {
        sector_t *sec = &mp->sectors[i];
        for (Actor *th = sec->thinglist; th; th = th->snext)
            if (!(th->flags2 & MF2_DONTDRAW))
                DrawBlobShadow(th);
    }

    if (!was_blend)      safe::Disable(GL_BLEND); else safe::Enable(GL_BLEND);
    if (!was_depth)      safe::Disable(GL_DEPTH_TEST);
    if (!was_tex2d)      safe::Disable(GL_TEXTURE_2D);
    if (was_alpha)       safe::Enable(GL_ALPHA_TEST); else safe::Disable(GL_ALPHA_TEST);
    // Restore depth mask — DrawBlobShadow sets GL_FALSE and relies on DrawAllCoronas
    // to restore it, but coronas bail early when framelights is empty.  Without this
    // restore, safe::Clear(GL_DEPTH_BUFFER_BIT) silently does nothing on subsequent frames,
    // leaving a stale depth buffer that causes surfaces to fail the depth test as the
    // camera moves — manifesting as black walls/floors after ~30 seconds of play.
    safe::DepthMask(was_depth_mask);
    safe::DepthFunc(saved_depth_func);
    // Restore blend function — DrawBlobShadow sets GL_ZERO/GL_ONE_MINUS_SRC_ALPHA
    // which blackens all subsequent opaque geometry if blend stays enabled.
    safe::BlendFunc(saved_blend_src, saved_blend_dst);
    safe::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
}

/// A mark on a wall as a texture of its own.  The bullet holes are not a picture but say how much darker
/// the wall gets (rows of the colormap), so OpenGL gets that as alpha.
static GLuint SplatTexture(Material *mat, bool shade)
{
    static SDL_GLContext made_for = NULL;
    static std::map<std::pair<Material *, bool>, GLuint> made;
    if (made_for != SDL_GL_GetCurrentContext())
    {
        made_for = SDL_GL_GetCurrentContext(); // the textures went with the old one
        made.clear();
    }
    const auto key = std::make_pair(mat, shade);
    if (made.count(key))
        return made.at(key);

    GLuint id = 0;
    Texture *t = mat->tex[0].t;
    if (t && t->Masked() && t->width > 0 && t->height > 0)
    {
        std::vector<byte> rgba(size_t(t->width) * t->height * 4);
        for (int x = 0; x < t->width; x++)
            for (const byte *post = reinterpret_cast<const byte *>(t->GetMaskedColumn(x)); post && *post != 0xff;
                 post += post[1] + 4)
                for (int i = 0; i < post[1] && *post + i < t->height; i++)
                {
                    byte *to = &rgba[(size_t(*post + i) * t->width + x) * 4];
                    const byte c = post[3 + i];
                    if (shade)
                        to[3] = byte(min(255, c * 255 / 32));
                    else
                    {
                        to[0] = vid.palette[c].r;
                        to[1] = vid.palette[c].g;
                        to[2] = vid.palette[c].b;
                        to[3] = 255;
                    }
                }
        safe::GenTextures(1, &id);
        safe::BindTexture(GL_TEXTURE_2D, id);
        safe::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, t->width, t->height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, shade ? GL_LINEAR : GL_NEAREST);
        safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    made[key] = id;
    return id;
}

/// Bullet holes, scorch marks and blood on the walls, over the finished level.
void OGLRenderer::DrawAllSplats() const
{
    if (!mp)
        return;

    safe::PushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT | GL_POLYGON_BIT | GL_CURRENT_BIT |
                 GL_TEXTURE_BIT);
    safe::Enable(GL_TEXTURE_2D);
    safe::Enable(GL_BLEND);
    safe::Enable(GL_DEPTH_TEST);
    safe::DepthFunc(GL_LEQUAL);
    safe::DepthMask(GL_FALSE);
    safe::Disable(GL_ALPHA_TEST);
    safe::Disable(GL_CULL_FACE);
    safe::Enable(GL_POLYGON_OFFSET_FILL);
    safe::PolygonOffset(-1.0f, -4.0f); // in front of the wall that they are on

    for (int i = 0; i < MAXLEVELSPLATS; i++)
    {
        const wallsplat_t &s = R_WallSplat(i);
        const line_t *li = s.line;
        if (!li || !s.mat || li < mp->lines || li >= mp->lines + mp->numlines || !li->frontsector)
            continue;

        const float x1 = li->v1->x.Float(), y1 = li->v1->y.Float();
        const float dx = li->v2->x.Float() - x1, dy = li->v2->y.Float() - y1, len = sqrtf(dx * dx + dy * dy);
        const Material::TextureRef &tr = s.mat->tex[0];
        const float w = tr.worldwidth, h = tr.worldheight;
        const float left = s.offset.Float(), from = max(0.0f, left), to = min(len, left + w);
        if (len <= 0 || w <= 0 || h <= 0 || from >= to)
            continue;
        const float top = s.top.Float() + 0.5f * h + (s.yoffset ? s.yoffset->Float() : 0);

        // the side we see
        const bool behind = (x - x1) * dy - (y - y1) * dx < 0;
        const sector_t *sec = behind ? li->backsector : li->frontsector, *other = behind ? li->frontsector : li->backsector;
        if (!sec)
            continue;
        // of a line with an opening only what is above and below it
        const float floor = sec->floorheight.Float(), ceiling = sec->ceilingheight.Float();
        float part[2][2] = {{floor, ceiling}, {0, 0}};
        if (other)
        {
            part[0][1] = min(ceiling, other->floorheight.Float());
            part[1][0] = max(floor, other->ceilingheight.Float());
            part[1][1] = ceiling;
        }

        const int mode = s.flags & SPLATDRAWMODE_MASK;
        const bool shade = mode == SPLATDRAWMODE_SHADE;
        const GLuint tex = SplatTexture(s.mat, shade);
        if (!tex)
            continue;
        safe::BindTexture(GL_TEXTURE_2D, tex);
        if (shade)
        {
            safe::BlendFunc(GL_ZERO, GL_ONE_MINUS_SRC_ALPHA);
            safe::Color4f(1, 1, 1, 1);
        }
        else
        {
            const float light = LightLevelToLum(sec->lightlevel) / 255.0f;
            safe::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            safe::Color4f(light, light, light, mode == SPLATDRAWMODE_TRANS && cv_translucency.value ? 0.5f : 1.0f);
        }

        for (int k = 0; k < (other ? 2 : 1); k++)
        {
            const float low = max(top - h, part[k][0]), high = min(top, part[k][1]);
            if (low >= high)
                continue;
            const float s1 = (from - left) / w, s2 = (to - left) / w, t1 = (top - high) / h, t2 = (top - low) / h;
            const float ax = x1 + dx * from / len, ay = y1 + dy * from / len;
            const float bx = x1 + dx * to / len, by = y1 + dy * to / len;
            safe::Begin(GL_QUADS);
            safe::TexCoord2f(s1, t2); safe::Vertex3f(ax, ay, low);
            safe::TexCoord2f(s2, t2); safe::Vertex3f(bx, by, low);
            safe::TexCoord2f(s2, t1); safe::Vertex3f(bx, by, high);
            safe::TexCoord2f(s1, t1); safe::Vertex3f(ax, ay, high);
            safe::End();
        }
    }
    safe::PopAttrib();
}

/// Draw additive corona halos at each dynamic light position.
/// Matches legacy 1.42 behaviour: Gaussian glow texture, distance-based alpha
/// fade, and per-frame flicker on projectile lights (rockets, plasma, etc.).
/// Camera-aligned billboard quads are built from the modelview matrix.
void OGLRenderer::DrawAllCoronas() const
{
    if (coronalights.empty() || !coronaTex)
        return;

    // Extract camera right and up vectors from the current modelview matrix.
    // In OpenGL's column-major layout the first row of the 3×3 rotation
    // sub-matrix lives at mv[0], mv[4], mv[8] (right) and
    // mv[1], mv[5], mv[9] (up).
    const GLfloat *mv = cached_mv;
    float rx = mv[0], ry = mv[4], rz = mv[8];
    float ux = mv[1], uy = mv[5], uz = mv[9];

    // Corona scale: integer 1–10, where 1 = default size.
    float coronaScale = cv_grcoronasize.Get().Float(); // CV_FLOAT: .value is raw fixed-point
    if (coronaScale <= 0.0f) coronaScale = 1.0f;

    GLboolean c_was_blend = 0, c_was_depth = 0, c_was_tex2d = 0, c_was_alpha = 0, c_was_depth_mask = 0;
    GLint c_saved_depth_func = 0, c_saved_blend_src = 0, c_saved_blend_dst = 0;
    safe::GetBooleanv(GL_BLEND,            &c_was_blend);
    safe::GetBooleanv(GL_DEPTH_TEST,       &c_was_depth);
    safe::GetBooleanv(GL_TEXTURE_2D,       &c_was_tex2d);
    safe::GetBooleanv(GL_ALPHA_TEST,       &c_was_alpha);
    safe::GetBooleanv(GL_DEPTH_WRITEMASK,  &c_was_depth_mask);
    safe::GetIntegerv(GL_DEPTH_FUNC,       &c_saved_depth_func);
    safe::GetIntegerv(GL_BLEND_SRC,        &c_saved_blend_src);
    safe::GetIntegerv(GL_BLEND_DST,        &c_saved_blend_dst);
    safe::Enable(GL_TEXTURE_2D);
    safe::BindTexture(GL_TEXTURE_2D, coronaTex);
    safe::Enable(GL_BLEND);
    safe::BlendFunc(GL_SRC_ALPHA, GL_ONE);   // additive — glow on top of geometry
    safe::DepthMask(GL_FALSE);               // don't write to depth buffer
    const bool corona_vis_known = occ_coronavis.size() == coronalights.size();
    // Depth-test the halo (the visibility pass above still decides which lights glow) so solid
    // geometry in front of a light, such as the opaque parts of a railing, stays dark against
    // it instead of being washed by the additive glow.  DOOMLEGACY_CORONANODEPTH restores the
    // old always-on-top draw.
    static const bool cnodepth = getenv("DOOMLEGACY_CORONANODEPTH") != nullptr;
    if (corona_vis_known && cnodepth) safe::Disable(GL_DEPTH_TEST); else safe::Enable(GL_DEPTH_TEST);
    safe::DepthFunc(GL_LEQUAL);
    safe::Disable(GL_ALPHA_TEST);

    // Distance fade constants from legacy_one (hw_light.c / r_things.c):
    // proportional fade from Z1 to Z2 along the view axis.
    const float Z1 = 250.0f;
    const float Z2 = 255.0f * 8 + 250.0f;

    // Render-only RNG (1.x uses A_Random): never touch the gameplay RNG from the renderer.
    static unsigned rr_state = 0x2545F491u;
    auto RenderRandom = [&]() -> int { rr_state = rr_state * 1664525u + 1013904223u; return (int)((rr_state >> 24) & 0xFF); };
    const unsigned ctic = (unsigned)(SDL_GetTicks() * 35 / 1000); // 1.x gametic equivalent

    // Per-object patterns from legacy_one r_things.c (indexed by objid).
    static signed char fire_pattern[64];
    static unsigned fire_pattern_tic[64];
    static unsigned char rand_cnt[32], rand_state[32];
    static unsigned rand_tic[32];

    for (size_t i = 0; i < coronalights.size(); i++)
    {
        const FrameLight &fl = coronalights[i];
        if (corona_vis_known && !occ_coronavis[i])
            continue;

        // View-space depth of the light (1.x 'cz'); 1.x depth is half our world distance.
        float cz = -0.5f * (cached_mv[2]*fl.x + cached_mv[6]*fl.y + cached_mv[10]*fl.z + cached_mv[14]);
        if (cz <= 0.0f || cz >= Z2)
            continue;

        // Work in 1.x's 0-255 byte alpha scale.
        int type = fl.ownCorona ? fl.ltype : 0;
        int ca = fl.ownCorona ? (int)(fl.calpha * 255.0f + 0.5f) : (int)(0.6f * 255.0f);
        if (ca < 3)
            continue;

        float relsize = 1.0f;
        bool fadeFar = true, fadeNear = true;
        const unsigned idx = fl.objid;
        if (!fl.ownCorona)
            relsize = (cz + 120.0f) / 950.0f;
        else switch (type)
        {
        case SPLT_ROCKET:
            relsize = (cz + 60.0f) / 100.0f;
            ca = 7 + (RenderRandom() >> 1);
            break;
        case SPLT_LAMP:
            relsize = (cz + 120.0f) / 950.0f;
            break;
        case SPLT_FIRE:
        {
            relsize = (cz + 120.0f) / 950.0f;
            unsigned k = idx & 63;
            if (fire_pattern_tic[k] != ctic)
            {
                fire_pattern_tic[k] = ctic;
                if (RenderRandom() > 35)
                {
                    int r = ((RenderRandom() - 128) >> 3) + fire_pattern[k];
                    if (r > 50) r = 40; else if (r < -50) r = -40;
                    fire_pattern[k] = (signed char)r;
                }
            }
            int v = ca + fire_pattern[k];
            if (v > 255) v = 255;
            if (v < 4) v = 4;
            ca = v;
            break;
        }
        case SPLT_LIGHT:
            relsize = (cz + 120.0f) / 950.0f;
            fadeNear = false;
            break;
        case SPLT_FIREFLY:
            if (((ctic + idx) & 0x3F) < 0x20) continue; // blink off
            fadeNear = false;
            break;
        case SPLT_RANDOM:
        {
            unsigned k = idx & 31;
            if (rand_tic[k] != ctic)
            {
                rand_tic[k] = ctic;
                if (rand_cnt[k] == 0) { rand_cnt[k] = (unsigned char)RenderRandom(); rand_state[k]++; }
                rand_cnt[k]--;
            }
            if ((rand_state[k] & 1) == 0) continue; // off
            fadeFar = fadeNear = false;
            break;
        }
        case SPLT_PULSE:
        {
            int pi = (int)((ctic + idx) & 0xFF) - 128;
            float f = 1.0f - (pi * pi) * 0.000055f;
            relsize = f;
            ca = (int)(ca * f);
            fadeFar = fadeNear = false;
            break;
        }
        default: // unk (0): corona only
            relsize = (cz + 60.0f) / 100.0f;
            break;
        }

        if (cz > Z1)
        {
            if (fadeFar) ca = (int)(ca * (Z2 - cz) / (Z2 - Z1));
        }
        else if (fadeNear && getenv("DOOMLEGACY_1X_CORONAFADE"))
            // 1.x dims coronas as you approach them; here they stay at full strength up close
            // and only fade with distance (set DOOMLEGACY_1X_CORONAFADE=1 for the 1.x behaviour).
            ca = (int)(ca * cz / Z1);
        if (ca <= 0)
            continue;
        float alpha = ca * (1.0f / 255.0f);
        if (relsize > 1.0f) relsize = 1.0f;

        // Corona size: proportional to light radius, scaled by the CVar.
        // half-size = radius * relsize * corona size cvar (calibrated against 1.x screenshots).
        float size = (fl.ownCorona ? fl.cradius : fl.radius * 0.15f) * relsize * coronaScale;
        // 1.x draws the corona quad 2*size wide (and 1.33x taller) in its own space where
        // depth is half our world distance; in world units that is 4*size across and
        // 0.83x of that tall (our projection already stretches y by 320/200).
        float size_r = size * 4.0f;
        float size_u = size_r * 0.83f;

        // Pull the quad 8 units toward the camera (as 1.x does) so it does not
        // z-fight with the emitter, and let the depth test hide coronas that are
        // behind walls.
        float lx = fl.x, ly = fl.y, lz = fl.coronaz < 1e8f ? fl.coronaz : fl.z;
        {
            float tx = x - lx, ty = y - ly, tz = z - lz;
            float tl = sqrtf(tx*tx + ty*ty + tz*tz);
            if (tl > 24.0f) { lx += tx / tl * 24.0f; ly += ty / tl * 24.0f; lz += tz / tl * 24.0f; }
        }

        {
            static const bool cdbg = getenv("DOOMLEGACY_CORONADBG") != nullptr;
            if (cdbg)
            {
                float dd = sqrtf((fl.x-x)*(fl.x-x) + (fl.y-y)*(fl.y-y) + (fl.z-z)*(fl.z-z));
                fprintf(stderr, "CORONA sec=%d ord=%d light=(%.0f,%.0f,%.0f) dist=%.0f cz=%.0f own=%d type=%d relsize=%.3f cradius=%.0f size_r=%.1f alpha=%.2f pxradius=%.1f\n",
                        fl.sec, (fl.sec >= 0 && fl.sec < (int)occ_secorder.size()) ? occ_secorder[fl.sec] : -9, fl.x, fl.y, fl.z, dd, cz, (int)fl.ownCorona, type, relsize, fl.cradius, size_r, alpha,
                        dd > 1 ? size_r * cached_proj[0] * 0.5f * 1024.0f / dd : 0.0f);
            }
        }
        // Build a camera-facing quad centered at the light position.
        if (fl.ownCorona) safe::Color4f(fl.cr, fl.cg, fl.cb, alpha);
        else              safe::Color4f(fl.r, fl.g, fl.b, alpha);
        safe::Begin(GL_QUADS);
        safe::TexCoord2f(0,0); safe::Vertex3f(lx - rx*size_r - ux*size_u, ly - ry*size_r - uy*size_u, lz - rz*size_r - uz*size_u);
        safe::TexCoord2f(1,0); safe::Vertex3f(lx + rx*size_r - ux*size_u, ly + ry*size_r - uy*size_u, lz + rz*size_r - uz*size_u);
        safe::TexCoord2f(1,1); safe::Vertex3f(lx + rx*size_r + ux*size_u, ly + ry*size_r + uy*size_u, lz + rz*size_r + uz*size_u);
        safe::TexCoord2f(0,1); safe::Vertex3f(lx - rx*size_r + ux*size_u, ly - ry*size_r + uy*size_u, lz - rz*size_r + uz*size_u);
        safe::End();
    }

    safe::DepthMask(c_was_depth_mask);
    if (c_was_blend)   safe::Enable(GL_BLEND);  else safe::Disable(GL_BLEND);
    if (c_was_depth)   safe::Enable(GL_DEPTH_TEST); else safe::Disable(GL_DEPTH_TEST);
    if (!c_was_tex2d)  safe::Disable(GL_TEXTURE_2D);
    if (c_was_alpha)   safe::Enable(GL_ALPHA_TEST); else safe::Disable(GL_ALPHA_TEST);
    safe::DepthFunc(c_saved_depth_func);
    safe::BlendFunc(c_saved_blend_src, c_saved_blend_dst);
    safe::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
}

// Debug: wireframe mode for diagnosing floor/ceiling issues
static bool r_wireframe = false;

/*!
  \defgroup g_opengl OpenGL renderer

  Definitions:
    s: physical screen dimensions
    p: physical pixel dimensions
    r: screen resolution in pixels
    Screen aspect ratio:     a_s := w_s/h_s
    Pixel aspect ratio:      a_p := w_p/h_p
    Resolution aspect ratio: a_r := w_r/h_r

    Fundamental equalities:  w_s = w_r*w_p, h_s = h_r*h_p

    From these we get   a_s = a_p * a_r


  Doom was originally meant to be rendered on a CRT display with a_s = 4/3 aspect ratio and 320x200
  resolution, which gives a_r = 320/200 = 1.6 = 16/10 and a_p = 5/6. Hence the pixels are not
  supposed to be square, but a little stretched in the vertical direction.

  Modern display equipment almost invariably has square pixels, i.e. a_p = 1. A "standard" display
  still has a_s = 4/3, whereas a widescreen display has a_s = 16/10.

  And herein we have a problem. If we want to draw a 2D Doom graphic on a modern screen, we'll have
  to scale it in the y direction by a factor of 6/5 or it'll look squashed. However, if we want to
  use nearest-pixel sampling for a crisp, sharp image, the scaling factors in both x and y
  directions should be integers to avoid visual artefacts. The lowest resolution where this can be
  perfectly accomplished even for full-screen images is 1600x1200 (sx = 5, sy = 6). For smaller
  images, e.g. menu graphics, we could use the perfect scaling but draw the images closer together
  to fit them on screen? Additionally, with a widescreen display 1/6 of the screen area is unused
  (the sides). NOTE: At the moment we do no such y-scaling, so the 2D images ARE squashed. TODO 3D?

  The 3D view does not cause such problems, because all the textures need to be scaled anyway
  depending on the viewing angle and distance.
*/

OGLRenderer::OGLRenderer()
{
    workinggl = false;
    glversion = 0;
    screen = NULL;
    glCtx = NULL;
    curssec = NULL;
    occ_on = false;
    shadowTex = 0;
    coronaTex = 0;
    matrix_ubo = 0;
    memset(cached_mv,   0, sizeof(cached_mv));
    memset(cached_proj, 0, sizeof(cached_proj));
    shadow_active = false;
    shadow_caster_idx = -1;
    fog_color[0] = fog_color[1] = fog_color[2] = 0.0f;
    fog_start = 0.0f;
    fog_end   = 0.0f;
    // Fog state caching
    last_fog_enabled = GL_FALSE;
    last_fog_lightlevel = -1;
    last_fog_start = 0.0f;
    last_fog_end = 0.0f;
    // Profiling counters
    frame_wall_quads = 0;
    frame_flushes = 0;
    frame_texture_binds = 0;
    frame_sprite_draws = 0;
    frame_sprite_batches = 0;
    last_sprite_mat = nullptr;
    last_sprite_alpha = -1.0f;
    last_sprite_flags = 0;
    current_material = nullptr;
    // Identity matrices for safety
    cached_mv[0]   = cached_mv[5]   = cached_mv[10]  = cached_mv[15]  = 1.0f;
    cached_proj[0] = cached_proj[5] = cached_proj[10] = cached_proj[15] = 1.0f;

    // Own a copy: the lump's cache entry is shared, and Video::LoadPalette frees it after use, so
    // a pointer to it dangled (the automap colours read freed memory, and the destructor's
    // Z_Free() freed it a second time).
    {
        int lump = fc.GetNumForName("PLAYPAL");
        std::vector<uint8_t> copy =
            palettecopy::Copy(fc.CacheLumpNum(lump, PU_STATIC), fc.LumpLength(lump));
        palette = static_cast<RGB_t *>(Z_Malloc(palettecopy::BYTES, PU_STATIC, NULL));
        memcpy(palette, &copy[0], palettecopy::BYTES);
    }

    mp = NULL;

    x = y = z = 0.0;
    theta = phi = 0.0;
    viewportw = viewporth = 0;

    fov = 90.0;

    hudar = 4.0 / 3.0; // Basic DOOM hud takes the full screen.
    screenar = 1.0;    // Pick a default value, any default value.
    viewportar = 1.0;

    // Initially we are at 2D mode.
    consolemode = true;

    InitLumLut();
    MD3_InitNormLookup();

    CONS_Printf("New OpenGL renderer created.\n");
}

OGLRenderer::~OGLRenderer()
{
    CONS_Printf("Closing OpenGL renderer.\n");
    Z_Free(palette);
    if (glCtx)
    {
        SDL_GL_DestroyContext(glCtx);
        glCtx = NULL;
    }
    if (screen)
    {
        SDL_DestroyWindow(screen);
        screen = NULL;
    }
}

void OGLRenderer::LeaveWindow()
{
    if (glCtx)
        SDL_GL_DestroyContext(glCtx);
    glCtx = NULL;
    screen = NULL;
}

/// Sets up those GL states that never change during rendering.
void OGLRenderer::InitGLState()
{
    // One-time command registration
    static bool commands_registered = false;
    if (!commands_registered)
    {
        COM.AddCommand("gr_drawstats", Command_GrDrawStats_f);
        commands_registered = true;
    }

    safe::ShadeModel(GL_SMOOTH);
    safe::Enable(GL_TEXTURE_2D);

    // GL_ALPHA_TEST gets rid of "black boxes" around sprites. Might also speed up rendering a bit?
    safe::AlphaFunc(GL_GEQUAL, 0.5); // 0.5 is an optimal value for linear magfiltering
    safe::Enable(GL_ALPHA_TEST);

    safe::DepthFunc(GL_LESS);

    safe::Enable(GL_BLEND);
    safe::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    safe::Enable(GL_CULL_FACE);

    // Sector lighting: disable hardware lighting and use glColor4f + GL_MODULATE.
    // Each surface sets its own brightness via glColor4f before drawing.
    safe::Disable(GL_LIGHTING);
    safe::TexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    safe::Color4f(1.0, 1.0, 1.0, 1.0);

    // red aiming dot parameters
    safe::Enable(GL_POINT_SMOOTH);
    safe::PointSize(8.0);
    safe::PointParameterf(GL_POINT_SIZE_MIN, 2.0);
    safe::PointParameterf(GL_POINT_SIZE_MAX, 8.0);
    GLfloat point_att[3] = {1, 0, 1e-4};
    safe::PointParameterfv(GL_POINT_DISTANCE_ATTENUATION, point_att);

    // other debugging stuff
    safe::LineWidth(3.0);

    // Register lighting/shadow CVars so they can be toggled via the console.
    // value=1 is already set in the definitions, so features work even before this.
    cv_grdebugwall.Reg();
    cv_grbatchquads.Reg();
    cv_monball_light.Reg();

    // Populate the data-driven light emitter table with hardcoded defaults.
    InitLightDefs();

    // Build the blob shadow and corona glow textures.
    InitShadowTexture();
    InitCoronaTexture();

    // Initialize the quad batcher (VBO/VAO allocation).
    quadbatch.Init();

    // Create and bind the MatrixUBO at binding point 0
    safe::GenBuffers(1, &matrix_ubo);
    safe::BindBuffer(GL_UNIFORM_BUFFER, matrix_ubo);
    safe::BufferData(GL_UNIFORM_BUFFER, 192, NULL, GL_DYNAMIC_DRAW);
    safe::BindBuffer(GL_UNIFORM_BUFFER, 0);
    safe::BindBufferBase(GL_UNIFORM_BUFFER, 0, matrix_ubo);
    // Shadow map is initialised in InitVideoMode() after postfx.Init(),
    // not here — InitGLState() is called from InitVideoMode() before postfx,
    // so doing it here would just create resources that are immediately
    // destroyed and recreated.
}

// Frame counter used for log throttling.  Incremented once per rendered frame.
static int s_ogl_frame = 0;

/// Clean up stuffage so we can start drawing a new frame.
void OGLRenderer::StartFrame()
{
    ++s_ogl_frame;
    // Reset profiling counters
    frame_wall_quads = 0;
    frame_flushes = 0;
    frame_texture_binds = 0;
    frame_sprite_draws = 0;
    frame_sprite_batches = 0;
    last_sprite_mat = nullptr;
    last_sprite_alpha = -1.0f;
    last_sprite_flags = 0;
    current_material = nullptr;
    safe::Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    dbg_ovl_calls = dbg_ovl_floor = dbg_ovl_polys = dbg_ovl_noframe = dbg_ovl_rejd = dbg_flat_draws = dbg_flat_dyn = dbg_flat_shader = 0;
    dbg_rb_occrej = dbg_rb_frustrej = dbg_rb_visrej = dbg_rb_drawn = 0;
    dbg_t_overlay = dbg_t_bsp = dbg_t_occ = dbg_t_shadow = dbg_t_flat = dbg_t_wall = dbg_t_ff = dbg_t_flush = dbg_t_frame = dbg_t_vis = dbg_t_actors = dbg_t_blob = dbg_t_corona = dbg_t_pre = 0;
    ClearDrawColorAndLights();
}

/// Done with drawing. Swap buffers.
void OGLRenderer::FinishFrame()
{
    {
        // statedump harness: save the frame about to be presented (no external screenshot tool on Windows).
        char shotpath[600]{};
        if (SD_ShotRequest(shotpath, sizeof shotpath))
        {
            GLint vp[4]{};
            safe::GetIntegerv(GL_VIEWPORT, vp);
            int w = vp[2], h = vp[3];
            std::vector<unsigned char> px((size_t)w * h * 3);
            safe::BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
            safe::ReadBuffer(GL_BACK);
            safe::PixelStorei(GL_PACK_ALIGNMENT, 1);
            safe::ReadPixels(vp[0], vp[1], w, h, GL_BGR, GL_UNSIGNED_BYTE, px.data());
            if (FILE *f = fopen(shotpath, "wb"))
            {
                unsigned char hd[54] = {'B', 'M'};
                unsigned sz = 54 + (unsigned)px.size();
                memcpy(hd + 2, &sz, 4);
                unsigned off = 54, dib = 40;
                memcpy(hd + 10, &off, 4);
                memcpy(hd + 14, &dib, 4);
                memcpy(hd + 18, &w, 4);
                memcpy(hd + 22, &h, 4);
                hd[26] = 1;
                hd[28] = 24;
                fwrite(hd, 1, 54, f);
                fwrite(px.data(), 1, px.size(), f);
                fclose(f);
            }
            {
                std::string sp = std::string(shotpath) + ".txt";
                if (FILE *tf = fopen(sp.c_str(), "w"))
                {
                    size_t vis = 0;
                    for (size_t i = 0; i < occ_lightvis.size(); i++) vis += occ_lightvis[i] ? 1 : 0;
                    fprintf(tf, "framelights=%zu lightvis=%zu/%zu coronalights=%zu occ_on=%d dynlight=%d static=%d corona=%d deferred=%d\n",
                            framelights.size(), vis, occ_lightvis.size(), coronalights.size(), (int)occ_on,
                            (int)cv_grdynamiclighting.value, (int)cv_grstaticlighting.value, (int)cv_grcoronas.value, (int)cv_grdeferred.value);
                    {
                        int nsec = 0, nff = 0, shown = 0;
                        for (int si = 0; si < mp->numsectors; si++)
                        {
                            sector_t *sc = &mp->sectors[si];
                            if (!sc->ffloors) continue;
                            nsec++;
                            for (ffloor_t *f = sc->ffloors; f; f = f->next)
                            {
                                nff++;
                                if (shown < 8)
                                {
                                    shown++;
                                    fprintf(tf, "FF sec=%d src=%d top=%.1f bot=%.1f flags=%x toppic=%d bottompic=%d alpha=%d nlights=%d lightlist=%d\n", si, f->secnum,
                                            f->topheight ? f->topheight->Float() : -9999.f, f->bottomheight ? f->bottomheight->Float() : -9999.f,
                                            (unsigned)f->flags, (f->toppic && *f->toppic) ? 1 : 0, (f->bottompic && *f->bottompic) ? 1 : 0,
                                            (int)f->alpha, sc->numlights, sc->lightlist ? 1 : 0);
                                }
                            }
                        }
                        fprintf(tf, "ffloor_sectors=%d ffloors=%d numsectors=%d\n", nsec, nff, (int)mp->numsectors);
                    }
                    fprintf(tf, "ms: bsp=%.1f overlay=%.1f occ=%.1f shadow=%.1f flat=%.1f wall=%.1f ffloors=%.1f flush=%.1f vis=%.1f\n", dbg_t_bsp, dbg_t_overlay, dbg_t_occ, dbg_t_shadow, dbg_t_flat, dbg_t_wall, dbg_t_ff, dbg_t_flush, dbg_t_vis);
                    fprintf(tf, "rb_drawn=%d rb_occrej=%d rb_frustrej=%d rb_visrej=%d curssec=%d\n", dbg_rb_drawn, dbg_rb_occrej, dbg_rb_frustrej, dbg_rb_visrej, curssec ? (int)(curssec - mp->subsectors) : -1);
                    fprintf(tf, "flats=%d flats_dyn=%d flats_shader=%d overlay_calls=%d overlay_floor_calls=%d overlay_polys=%d wallquads=%d theta=%.2f\n",
                            dbg_flat_draws, dbg_flat_dyn, dbg_flat_shader, dbg_ovl_calls, dbg_ovl_floor, dbg_ovl_polys, frame_wall_quads, (double)theta);
                    for (size_t i = 0; i < framelights.size() && i < 12; i++)
                        fprintf(tf, "L%zu x=%.0f y=%.0f z=%.0f r=%.0f rgb=%.2f,%.2f,%.2f sec=%d\n", i, framelights[i].x, framelights[i].y, framelights[i].z,
                                framelights[i].radius, framelights[i].r, framelights[i].g, framelights[i].b, framelights[i].sec);
                    fclose(tf);
                }
            }
            SD_ShotDone();
        }
    }
    // -framedump only. One cached check when the flag is absent.
    if (FrameDump_Active())
    {
        unsigned tic = 0;
        if (FrameDump_ConsumeGL(&tic))
        {
            int w = SCREEN_W(screen);
            int h = SCREEN_H(screen);
            if (screen)
                PictureSize(w, h);
            std::vector<unsigned char> px;
            const unsigned char *data = NULL;
            if (w > 0 && h > 0)
            {
                while (safe::GetError() != GL_NO_ERROR)
                    ;
                px.resize((size_t)w * (size_t)h * 3);
                safe::BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
                safe::ReadBuffer(GL_BACK);
                safe::PixelStorei(GL_PACK_ALIGNMENT, 1);
                unsigned char *const to = px.data();
                safe::ReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, to);
                if (safe::GetError() == GL_NO_ERROR)
                    data = to;
            }
            FrameDump_CommitGL(data, w, h, tic);
        }
    }
    {
        float gamma[3]{};
        const bool wanted = I_GetGamma(gamma);
        if (I_PictureStretched())
            DrawStretchPass(gamma, vid.width, vid.height);
        else if (wanted)
            DrawGammaPass(gamma);
    }
    I_StayOnDesktop(screen);
    SDL_GL_SwapWindow(screen); // Double buffered OpenGL goodness.
}

void OGLRenderer::inc_profiling_counters(bool texture_bind)
{
    frame_wall_quads++;
    if (texture_bind)
        frame_texture_binds++;
}

// Set default material colors and lights to bright white with full
// intensity.

void OGLRenderer::ClearDrawColorAndLights()
{
    GLfloat lmodel_ambient[] = {1.0, 1.0, 1.0, 1.0};
    safe::LightModelfv(GL_LIGHT_MODEL_AMBIENT, lmodel_ambient);
    safe::Color4f(1.0, 1.0, 1.0, 1.0);
}

void OGLRenderer::SetGlobalColor(GLfloat *rgba)
{
}

// Writes a screen shot to the specified file. Writing is done in BMP
// format, as SDL has direct support of that. Adds proper file suffix
// when necessary. Returns true on success.
// SDL2 has no SDL surface for the GL window. Read the back buffer (bottom-up
// BGR is BMP order) and write a 24-bit BMP.
bool OGLRenderer::WriteScreenshot(const char *fname)
{
    if (!screen || !fname)
        return false;
    int w = 0, h = 0;
    PictureSize(w, h);
    if (w <= 0 || h <= 0)
        return false;

    std::string finalname = fname;
    if (finalname.size() < 4 ||
        (strcasecmp(finalname.c_str() + finalname.size() - 4, ".bmp") != 0))
        finalname += ".bmp";

    std::vector<unsigned char> px((size_t)w * (size_t)h * 3);
    GLint prev_fbo = 0, prev_read = 0, prev_pack = 4;
    safe::GetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prev_fbo);
    safe::GetIntegerv(GL_READ_BUFFER, &prev_read);
    safe::GetIntegerv(GL_PACK_ALIGNMENT, &prev_pack);
    safe::BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    safe::ReadBuffer(GL_BACK);
    safe::PixelStorei(GL_PACK_ALIGNMENT, 1);
    if (cv_msaa.value > 0)
    {
        GLint old = 0;
        GLuint copy = 0;
        safe::GetIntegerv(GL_TEXTURE_BINDING_2D, &old);
        safe::GenTextures(1, &copy);
        CopyFrame(copy, w, h);
        safe::GetTexImage(GL_TEXTURE_2D, 0, GL_BGR, GL_UNSIGNED_BYTE, px.data());
        safe::BindTexture(GL_TEXTURE_2D, old);
        safe::DeleteTextures(1, &copy);
    }
    else
        safe::ReadPixels(0, 0, w, h, GL_BGR, GL_UNSIGNED_BYTE, px.data());
    GLenum err = safe::GetError();
    safe::PixelStorei(GL_PACK_ALIGNMENT, prev_pack);
    safe::ReadBuffer(prev_read);
    safe::BindFramebuffer(GL_READ_FRAMEBUFFER, prev_fbo);
    if (err != GL_NO_ERROR)
        return false;

    FILE *f = fopen(finalname.c_str(), "wb");
    if (!f)
        return false;
    unsigned char hd[54] = {'B', 'M'};
    unsigned sz = 54 + (unsigned)px.size();
    unsigned off = 54, dib = 40;
    memcpy(hd + 2, &sz, 4);
    memcpy(hd + 10, &off, 4);
    memcpy(hd + 14, &dib, 4);
    memcpy(hd + 18, &w, 4);
    memcpy(hd + 22, &h, 4);
    hd[26] = 1;
    hd[28] = 24;
    bool ok = fwrite(hd, 1, 54, f) == 54 && fwrite(px.data(), 1, px.size(), f) == px.size();
    fclose(f);
    return ok;
}

bool OGLRenderer::InitVideoMode(const int w, const int h, const int displaymode)
{
    Uint32 surfaceflags;
    int mindepth = 16;
    int temp = 0;
    bool first_init;

    first_init = screen ? false : true;

    // Some platfroms silently destroy OpenGL textures when changing
    // resolution. Unload them all, just in case.
    materials.ClearGLTextures();
    canvas::ForgetGL();
    detail::ForgetGL();
    solid::ForgetGL();
    cast::ForgetGL();
    soft::ForgetGL();
    waters.ForgetGL();
    liquids.ForgetGL();
    block::ForgetGL();
    bend::ForgetGL();
    ShaderProg::ForgetPlain();
    if (skygen_tex)
        safe::DeleteTextures(1, &skygen_tex);
    skygen_tex = 0;

    // Destroy shader programs and GL resources while the old context is still current.
    for (int i = 0; i < CubeShadowMap::MAX_INSTANCES; i++)
        cube_shadow_pool[i].Destroy();
    shadowmap.Destroy();
    postfx.Destroy();
    if (g_deferredRenderer)
        g_deferredRenderer->Destroy();
    materials.ClearAllShaders();
    ClearFpShaders();
    DeletePBRNeutralTextures();
    if (normalmap_shaderprog)
    {
        delete normalmap_shaderprog;
        normalmap_shaderprog = NULL;
    }

    workinggl = false;

    // Clean up old context and window if they exist.
    // Context must be deleted BEFORE the window is destroyed.
    if (glCtx)
    {
        SDL_GL_DestroyContext(glCtx);
        glCtx = NULL;
    }
    screen = NULL; // I_OpenWindow finds it

    surfaceflags = SDL_WINDOW_OPENGL;
    if (displaymode == 0)
        surfaceflags |= SDL_WINDOW_RESIZABLE;

    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24); // 8 let Windows drivers pick a 16-bit buffer: z-fighting, lost floors
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    // Color buffer depth from scr_depth (legacy_one behavior)
    {
        int depth = cv_scr_depth.value;
        if (depth <= 16)
        {
            SDL_GL_SetAttribute(SDL_GL_RED_SIZE,   5);
            SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 6);
            SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE,  5);
            SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);
            SDL_GL_SetAttribute(SDL_GL_BUFFER_SIZE, 16);
        }
        else if (depth <= 24)
        {
            SDL_GL_SetAttribute(SDL_GL_RED_SIZE,   8);
            SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
            SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE,  8);
            SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);
            SDL_GL_SetAttribute(SDL_GL_BUFFER_SIZE, 24);
        }
        else
        {
            SDL_GL_SetAttribute(SDL_GL_RED_SIZE,   8);
            SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
            SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE,  8);
            SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
            SDL_GL_SetAttribute(SDL_GL_BUFFER_SIZE, 32);
        }
    }

    // MSAA — must be set before window/context creation
    auto ask_msaa = [](int msaa) {
        if (msaa > 0)
        {
            SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
            SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, msaa);
        }
        else
        {
            SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
            SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
        }
    };

    // Request OpenGL 3.3 compatibility profile (unlocks modern features while
    // keeping legacy fixed-function calls working during the transition)
#ifdef __ANDROID__
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
#endif

    // We just try to create the window, fullscreen is set once it exists.  Some drivers refuse
    // the smoothing with the window, others only with the context: then fewer samples are tried.
    for (int msaa = cv_msaa.value;; msaa = msaa > 2 ? msaa / 2 : 0)
    {
        ask_msaa(msaa);
        int across = w, down = h;
        if (displaymode == 2)
            I_GetDesktopResolution(across, down);
        // the format is what was asked for: a next game asks for the same, and gets the same less
        screen = I_OpenWindow(displaymode, across, down, surfaceflags,
                              cv_scr_depth.value ? "opengl " + std::to_string(cv_scr_depth.value) + " " +
                                                       std::to_string(cv_msaa.value)
                                                 : "opengl"); // the settings are not read yet
        glCtx = screen ? SDL_GL_CreateContext(screen) : NULL;
        if (glCtx)
            break;
        if (!msaa)
        {
            CONS_Printf(screen ? " Could not create OpenGL context: %s\n"
                               : " Could not obtain requested resolution: %s\n", SDL_GetError());
            return false;
        }
        CONS_Printf(" MSAA %dx is not available.\n", msaa);
        if (screen)
            SDL_DestroyWindow(screen);
        screen = NULL;
    }
    I_SetWindowFullscreen(screen, displaymode, w, h);
    I_StayOnDesktop(screen);

    SDL_GL_MakeCurrent(screen, glCtx);

    // VSync
    I_SetGLVSync();

    // Enable MSAA if the driver provided multisampling
    if (cv_msaa.value > 0)
        safe::Enable(GL_MULTISAMPLE);

    // Initialize GLEW
    GLenum glewErr = glewInit();
#ifdef GLEW_ERROR_NO_GLX_DISPLAY
    // A GLX build of GLEW says this of an EGL context (SDL's choice on Wayland), after
    // it has loaded the GL functions.
    if (glewErr == GLEW_ERROR_NO_GLX_DISPLAY)
        glewErr = GLEW_OK;
#endif
    if (glewErr != GLEW_OK)
    {
        CONS_Printf(" GLEW initialization failed: %s\n", glewGetErrorString(glewErr));
        return false;
    }
#ifdef __ANDROID__
    GlesCompatInit();
#endif

    int cbpp = 24; // Assume 24-bit for SDL2

    // Initialize GLEW (if not already initialized in SDL2 path)

    // This is the earlies possible point to print these since GL
    // context is not guaranteed to exist until the call to
    // SDL_SetVideoMode.
    if (first_init)
    {
        CONS_Printf(" OpenGL vendor:   %s\n", safe::GetString(GL_VENDOR));
        CONS_Printf(" OpenGL renderer: %s\n", safe::GetString(GL_RENDERER));
        const char *str = reinterpret_cast<const char *>(safe::GetString(GL_VERSION));
#ifdef __ANDROID__
        const char *digits = str;
        while (digits && *digits && (*digits < '0' || *digits > '9'))
            digits++;
        glversion = digits ? strtof(digits, NULL) : 0;
#else
        glversion = str ? strtof(str, NULL) : 0;
#endif
        CONS_Printf(" OpenGL version:  %s\n", str);
    }
    // Windows without a graphics driver offers 1.1, where the functions called below do not exist
    if (glversion < 2)
    {
        CONS_Printf(" OpenGL 2.0 or newer is needed, and the graphics driver has an older one.\n");
        return false;
    }

    CONS_Printf(" Color depth in bits: ");
    SDL_GL_GetAttribute(SDL_GL_RED_SIZE, &temp);
    CONS_Printf("R%d ", temp);
    SDL_GL_GetAttribute(SDL_GL_GREEN_SIZE, &temp);
    CONS_Printf("G%d ", temp);
    SDL_GL_GetAttribute(SDL_GL_BLUE_SIZE, &temp);
    CONS_Printf("B%d.\n", temp);
    SDL_GL_GetAttribute(SDL_GL_ALPHA_SIZE, &temp);
    CONS_Printf(" Alpha buffer depth %d bits.\n", temp);
    SDL_GL_GetAttribute(SDL_GL_DEPTH_SIZE, &temp);
    CONS_Printf(" Depth buffer depth %d bits.\n", temp);

    SDL_GL_GetAttribute(SDL_GL_DOUBLEBUFFER, &temp);
    if (temp)
        CONS_Printf(" OpenGL mode is double buffered.\n");
    else
        CONS_Printf(" OpenGL mode is NOT double buffered.\n");

    GLint samples = 0;
    safe::GetIntegerv(GL_SAMPLES, &samples);
    if (cv_msaa.value > 0 || samples > 0)
        CONS_Printf(" MSAA: %d samples.\n", samples);

    // Print state and debug info.
    CONS_Printf(" Set OpenGL video mode %dx%dx%d", w, h, cbpp);
    CONS_Printf((displaymode == 1) ? " (fullscreen)\n" : (displaymode == 2) ? " (borderless)\n" : " (windowed)\n");

    // Calculate the screen's aspect ratio. Assumes square pixels.
    if (w == 1280 && h == 1024 && displaymode == 1)
        screenar = 4.0 / 3.0;
    else if (w == 320 && h == 200 && displaymode == 1)
        screenar = 4.0 / 3.0;
    else
        screenar = GLfloat(w) / h;

    CONS_Printf(" Screen aspect ratio %.2f.\n", screenar);
    CONS_Printf(" HUD aspect ratio %.2f.\n", hudar);

    workinggl = true;

    // Reset matrix transformations.
    SetFullScreenViewport();

    InitGLState();

    // Clear any old GL errors.
    while (safe::GetError() != GL_NO_ERROR)
        ;

    // Recompile shaders in the new GL context.
    InitNormalMapShader();
    CompileGLDEFSShaders();  // .fp shaders for GLDEFS materials (before AssignNormalMapShader)
    if (normalmap_shaderprog)
        materials.AssignNormalMapShader(normalmap_shaderprog);

    // Deferred renderer (G-buffer MRT for Phase 2.2+).
    if (!g_deferredRenderer)
        g_deferredRenderer = new DeferredRenderer();
    g_deferredRenderer->Init(w, h);

    // Post-processing framework (bloom, SSAO). InitGBuffer called inside Init().
    postfx.Destroy();
    postfx.Init(w, h);

    // Shadow map — reinit for new GL context / resolution change.
    shadowmap.Destroy();
    shadowmap.Init();

    // Cube shadow pool (Phase 3.2) — one map per potential shadow caster.
    for (int i = 0; i < CubeShadowMap::MAX_INSTANCES; i++)
    {
        cube_shadow_pool[i].Destroy();
        cube_shadow_pool[i].Init();
    }

    // Report any GL errors accumulated during initialization.
    {
        GLenum err;
        int errcnt = 0;
        while ((err = safe::GetError()) != GL_NO_ERROR)
        {
            CONS_Printf(" GL init error 0x%x\n", err);
            errcnt++;
        }
        if (errcnt == 0)
            CONS_Printf(" GL init: no errors.\n");
    }

    if (GLExtAvailable("GL_ARB_multitexture"))
        CONS_Printf(" GL multitexturing supported.\n");
    else
        CONS_Printf(" GL multitexturing not supported. Expect trouble.\n");

    if (GLExtAvailable("GL_ARB_texture_non_power_of_two"))
        CONS_Printf(" Non power of two textures supported.\n");
    else
        CONS_Printf(" Only power of two textures supported.\n");

    return true;
}

/// What is drawn has this many pixels: those of the window, unless the picture is enlarged to fill it.
void OGLRenderer::PictureSize(int &w, int &h) const
{
    if (I_PictureStretched())
    {
        w = vid.width;
        h = vid.height;
    }
    else // pixels, which on a high-density screen are more than the window's size
    {
        SDL_GetWindowSizeInPixels(screen, &w, &h);
        h -= I_RowsOffScreen(screen);
    }
}

// Set up viewport projection matrix, and 2D mode using the new aspect ratio.
void OGLRenderer::SetFullScreenViewport()
{
    PictureSize(viewportw, viewporth);
    viewportar = GLfloat(viewportw) / viewporth;
    safe::Viewport(0, 0, viewportw, viewporth);
    Setup2DMode();
}

void OGLRenderer::SetViewport(unsigned vp)
{
    // Splitscreen.
    unsigned players = min(cv_splitscreen.value + 1, MAX_GLVIEWPORTS);
    int cols = 0, rows = 0;
    SplitGrid(players, cols, rows);

    if (vp >= unsigned(cols * rows)) // cells without a player can be drawn in too
        return;

    int width = 0, height = 0;
    PictureSize(width, height);

    SplitCell c = SplitViewCell(players, vp, width, height);
    viewportw = c.w;
    viewporth = c.h;
    viewportar = GLfloat(viewportw) / viewporth;
    safe::Viewport(c.x, height - c.y - c.h, viewportw, viewporth); // GL counts y from the bottom
}

void OGLRenderer::WindowToMenu(float &x, float &y) const
{
    I_WindowToScreen(x, y); // it may be enlarged, with black bars
    vid.RefreshUIScale();
    x = (x - vid.menu_ofsx) / float(vid.menux > 0 ? vid.menux : 1);
    y = (y - vid.menu_ofsy) / float(vid.menuy > 0 ? vid.menuy : 1);
}

/// Set up the GL matrices so that we can draw 2D stuff like menus.
void OGLRenderer::Setup2DMode()
{
    GLfloat extraoffx, extraoffy, extrascalex, extrascaley;
    consolemode = true;
    ClearDrawColorAndLights();

    safe::Disable(GL_LIGHTING);
    safe::Disable(GL_FOG);
    last_fog_enabled = GL_FALSE; // keep the 3D fog state cache in sync
    safe::Disable(GL_DEPTH_TEST);
    safe::MatrixMode(GL_PROJECTION);
    safe::LoadIdentity();
    gluOrtho2D(0.0, 1.0, 0.0, 1.0);

    if (viewportar > hudar)
    {
        extraoffx = (viewportar - hudar) / (viewportar * 2.0);
        extraoffy = 0.0;
        extrascalex = hudar / viewportar;
        extrascaley = 1.0;
    }
    else if (viewportar < hudar)
    {
        extraoffx = 0.0;
        extraoffy = (hudar - viewportar) / (hudar * 2.0);
        extrascalex = 1.0;
        extrascaley = viewportar / hudar;
    }
    else
    {
        extrascalex = extrascaley = 1.0;
        extraoffx = extraoffy = 0.0;
    }

    safe::Translatef(extraoffx, extraoffy, 0.0);
    safe::Scalef(extrascalex, extrascaley, 1.0);

    safe::GetFloatv(GL_PROJECTION_MATRIX, cached_proj);
    // 2D mode: modelview is identity
    cached_mv[0] = cached_mv[5] = cached_mv[10] = cached_mv[15] = 1.0f;
    cached_mv[1] = cached_mv[2] = cached_mv[3] = cached_mv[4] = 0.0f;
    cached_mv[6] = cached_mv[7] = cached_mv[8] = cached_mv[9] = 0.0f;
    cached_mv[11]= cached_mv[12]= cached_mv[13]= cached_mv[14]= 0.0f;
    UploadMatrixUBO();

    safe::MatrixMode(GL_MODELVIEW);
    safe::LoadIdentity();
}

/// Like Setup2DMode but WITHOUT the HUD aspect-ratio correction.
/// Used for the console so it spans the full screen width rather than being
/// confined to the 4:3 pillarboxed content area.
void OGLRenderer::Setup2DMode_Full()
{
    consolemode = true;
    ClearDrawColorAndLights();

    safe::Disable(GL_LIGHTING);
    safe::Disable(GL_FOG);
    last_fog_enabled = GL_FALSE; // keep the 3D fog state cache in sync
    safe::Disable(GL_DEPTH_TEST);
    safe::MatrixMode(GL_PROJECTION);
    safe::LoadIdentity();
    gluOrtho2D(0.0, 1.0, 0.0, 1.0);
    // No translate/scale — full viewport used (no pillarboxing/letterboxing)

    safe::GetFloatv(GL_PROJECTION_MATRIX, cached_proj);
    cached_mv[0] = cached_mv[5] = cached_mv[10] = cached_mv[15] = 1.0f;
    cached_mv[1] = cached_mv[2] = cached_mv[3] = cached_mv[4] = 0.0f;
    cached_mv[6] = cached_mv[7] = cached_mv[8] = cached_mv[9] = 0.0f;
    cached_mv[11]= cached_mv[12]= cached_mv[13]= cached_mv[14]= 0.0f;
    UploadMatrixUBO();

    safe::MatrixMode(GL_MODELVIEW);
    safe::LoadIdentity();
}

/// Setup GL matrices to render level graphics.
void OGLRenderer::Setup3DMode()
{
    consolemode = false;
    ClearDrawColorAndLights();

    safe::Disable(GL_LIGHTING);  // sector lighting is applied per-surface via glColor4f
    safe::Enable(GL_DEPTH_TEST);
    safe::MatrixMode(GL_PROJECTION);
    safe::LoadIdentity();

    // Read projection information from consvars. Currently only fov.
    fov = max(1.0f, min(GLfloat(cv_fov.value), 180.0f));

    // Load clipping planes from consvars.
    // 1.x parity: 1.x calls gluPerspective(fov, 1.0) and lets the 4:3 viewport
    // stretch the image, so fov is both the horizontal and the vertical angle at
    // 4:3.  Keep the vertical angle fixed and widen horizontally (Hor+) only when
    // the viewport is wider than the HUD aspect.
    gluPerspective(fov,
                   viewportar / hudar,
                   cv_grnearclippingplane.Get().Float(),
                   cv_grfarclippingplane.Get().Float());
    // 1.x parity: 1.x also scales the world vertically by ORIGINAL_ASPECT (320/200) in its
    // default "stretch" mode (vid.fit_height == vid.height), which narrows the effective
    // vertical field of view to ~64 degrees at fov 90.  Without this everything looks
    // vertically squashed compared to 1.x.
    safe::Scalef(1.0f, 320.0f / 200.0f, 1.0f);

    safe::GetFloatv(GL_PROJECTION_MATRIX, cached_proj);

    safe::MatrixMode(GL_MODELVIEW);
    safe::LoadIdentity();

    // Now we can render items using their Doom coordinates directly.
}

// Draws a square defined by the parameters. The square is filled by
// the specified Material.
void OGLRenderer::Draw2DGraphic(GLfloat left,
                                GLfloat bottom,
                                GLfloat right,
                                GLfloat top,
                                Material *mat,
                                GLfloat texleft,
                                GLfloat texbottom,
                                GLfloat texright,
                                GLfloat textop)
{
    //  GLfloat scalex, scaley, offsetx, offsety;
    //  GLfloat texleft, texright, textop, texbottom;

    if (!workinggl)
        return;

    if (!consolemode)
        I_Error("Attempting to draw a 2D HUD graphic while in 3D mode.\n");

    //  printf("Drawing tex %d at (%.2f, %.2f) (%.2f, %.2f).\n", tex, top, left, bottom, right);

    // Enable alpha blending and testing for transparent textures (TTF glyphs need this)
    safe::Enable(GL_BLEND);
    safe::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    safe::Enable(GL_ALPHA_TEST);
    safe::AlphaFunc(GL_GREATER, 0.0f);
    safe::Color4f(draw2d_tint, draw2d_tint, draw2d_tint, 1.0f);  // white (tint 1.0) for proper text rendering

    mat->GLUse();
    const bool is_solid = draw2d_solid && UseSolid(mat, NULL, 0);
    safe::Begin(GL_QUADS);
    const GLfloat turn = is_solid ? draw2d_turn : 0;
    // the far end of a weapon, with its flash, goes to the other side than what is near
    const GLfloat lean = -0.22f * draw2d_turn, hands = 0.16f;
    safe::TexCoord3f(texleft, texbottom, turn);
    safe::Vertex2f(left + lean * (bottom - hands), bottom);
    safe::TexCoord3f(texright, texbottom, turn);
    safe::Vertex2f(right + lean * (bottom - hands), bottom);
    safe::TexCoord3f(texright, textop, turn);
    safe::Vertex2f(right + lean * (top - hands), top);
    safe::TexCoord3f(texleft, textop, turn);
    safe::Vertex2f(left + lean * (top - hands), top);
    safe::End();
    if (is_solid)
        ShaderProg::UsePlain();

    safe::Disable(GL_ALPHA_TEST);
    safe::Disable(GL_BLEND);  // restore — other 2D callers may not want blend
}

// Just like the earlier one, except the coordinates are given in Doom
// units. (screen is 320 wide and 200 high.)

void OGLRenderer::Draw2DGraphic_Doom(GLfloat x, GLfloat y, Material *mat, int flags)
{
    // OpenGL origin is at the bottom left corner. Doom origin is at top left.
    // Texture coordinates follow the Doom convention.

    /*
    if((x+width) > doomscreenw || (y+height) > doomscreenh)
      printf("Tex %d out of bounds: (%.2f, %.2f) (%.2f, %.2f).\n", tex, x, y, x+width, y+height);
    */
    GLfloat l, r, t, b;

    // location scaling
    if (flags & V_SLOC)
    {
        l = x / BASEVIDWIDTH;
        t = y / BASEVIDHEIGHT;
    }
    else
    {
        l = x / SDL_GetWindowWidth(screen);
        t = y / SDL_GetWindowHeight(screen);
    }

    Material::TextureRef &tr = mat->tex[0];

    // size scaling
    // assume offsets in world units
    if (flags & V_SSIZE)
    {
        l -= mat->leftoffs / BASEVIDWIDTH;
        r = l + tr.worldwidth / BASEVIDWIDTH;

        t -= mat->topoffs / BASEVIDHEIGHT;
        b = t + tr.worldheight / BASEVIDHEIGHT;
    }
    else
    {
        l -= mat->leftoffs / SDL_GetWindowWidth(screen);
        r = l + tr.worldwidth / SDL_GetWindowWidth(screen);

        t -= mat->topoffs / SDL_GetWindowHeight(screen);
        b = t + tr.worldheight / SDL_GetWindowHeight(screen);
    }

    // Original call - relies on default/undefined texture coordinates
    // This is the 5-parameter version that compiles due to -fpermissive
    Draw2DGraphic(l, 1 - b, r, 1 - t, mat);
}

/// Draw a semi-transparent console background.
/// Draws within the current Setup2DMode() coordinate space so that it is
/// aligned with text drawn via Material::Draw (both share the same
/// centering/aspect-ratio transform).
void OGLRenderer::DrawConsoleBackground(float height_frac, float alpha)
{
    if (!workinggl || !consolemode)
        return;

    safe::Disable(GL_TEXTURE_2D);
    safe::Enable(GL_BLEND);
    safe::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Dark semi-transparent background (very dark blue-black, classic console look)
    safe::Color4f(0.0f, 0.0f, 0.05f, alpha);

    // GL Y: 0=bottom, 1=top in the Setup2DMode coordinate space.
    // Console covers the top height_frac of the display.
    float y_bottom = 1.0f - height_frac;
    safe::Begin(GL_QUADS);
    safe::Vertex2f(0.0f, y_bottom);
    safe::Vertex2f(1.0f, y_bottom);
    safe::Vertex2f(1.0f, 1.0f);
    safe::Vertex2f(0.0f, 1.0f);
    safe::End();

    safe::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    safe::Disable(GL_BLEND);
    safe::Enable(GL_TEXTURE_2D);
}

void OGLRenderer::DrawTint(float r, float g, float b, float alpha)
{
    if (!workinggl || !consolemode)
        return;

    safe::Disable(GL_TEXTURE_2D);
    safe::Enable(GL_BLEND);
    safe::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    safe::Color4f(r, g, b, alpha);
    safe::Begin(GL_QUADS);
    safe::Vertex2f(0.0f, 0.0f);
    safe::Vertex2f(1.0f, 0.0f);
    safe::Vertex2f(1.0f, 1.0f);
    safe::Vertex2f(0.0f, 1.0f);
    safe::End();
    safe::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    safe::Disable(GL_BLEND);
    safe::Enable(GL_TEXTURE_2D);
}

void OGLRenderer::Draw2DGraphicFill_Doom(
    GLfloat x, GLfloat y, GLfloat width, GLfloat height, Material *mat)
{
    //  CONS_Printf("w: %f, h: %f, texw: %f, texh: %f.\n", width, height, texwidth, texheight);
    //  CONS_Printf("xrepeat %.2f, yrepeat %.2f.\n", width/texwidth, height/texheight);
    // here we may ignore offsets (original Doom behavior)
    Material::TextureRef &tr = mat->tex[0];

    Draw2DGraphic(x / BASEVIDWIDTH,
                  1 - (y + height) / BASEVIDHEIGHT,
                  (x + width) / BASEVIDWIDTH,
                  1 - y / BASEVIDHEIGHT,
                  mat,
                  0.0,
                  height / tr.worldheight,
                  width / tr.worldwidth,
                  0.0);
}

/// Draw a material centered and cropped to the full screen, bypassing the HUD aspect-ratio
/// transform.  The image is placed so that it fills the screen height and is horizontally
/// centered; edges that extend beyond the viewport are naturally clipped by OpenGL.
/// worldwidth/worldheight are the image dimensions in Doom virtual units (e.g. 854×200).
void OGLRenderer::DrawFullscreenGraphic(Material *mat, float worldwidth, float worldheight)
{
    if (!workinggl)
        return;

    // Compute the same aspect-ratio correction that Setup2DMode uses, so we can place
    // the image in raw [0,1] screen space while accounting for the HUD safe area.
    GLfloat extx, exty, scalex, scaley;
    if (viewportar > hudar)
    {
        // Widescreen: HUD 4:3 area is centered, pillarboxed.
        extx   = (viewportar - hudar) / (viewportar * 2.0f);
        exty   = 0.0f;
        scalex = hudar / viewportar;
        scaley = 1.0f;
    }
    else if (viewportar < hudar)
    {
        // Tallscreen: HUD 4:3 area is centered, letterboxed.
        extx   = 0.0f;
        exty   = (hudar - viewportar) / (hudar * 2.0f);
        scalex = 1.0f;
        scaley = viewportar / hudar;
    }
    else
    {
        extx = exty = 0.0f;
        scalex = scaley = 1.0f;
    }

    // Map Doom virtual coords to raw [0,1] screen space.
    // Virtual x=0..BASEVIDWIDTH maps to [extx, extx+scalex].
    // Center the image horizontally; let edges overflow (GL clips them).
    float cx = BASEVIDWIDTH * 0.5f;
    float l  = extx + (cx - worldwidth  * 0.5f) / BASEVIDWIDTH * scalex;
    float r  = extx + (cx + worldwidth  * 0.5f) / BASEVIDWIDTH * scalex;
    // Fill the full screen height (virtual 0..BASEVIDHEIGHT → screen y [exty, exty+scaley]).
    float b  = exty;
    float t  = exty + scaley;

    // Push the current projection matrix and load a raw ortho (no HUD correction).
    safe::MatrixMode(GL_PROJECTION);
    safe::PushMatrix();
    safe::LoadIdentity();
    gluOrtho2D(0.0, 1.0, 0.0, 1.0);

    safe::Enable(GL_BLEND);
    safe::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    safe::Disable(GL_ALPHA_TEST);
    safe::Color4f(1.0f, 1.0f, 1.0f, 1.0f);

    mat->GLUse();
    safe::Begin(GL_QUADS);
    // UV (0,1) = image top-left, (1,0) = image bottom-right (GL V=0 is image bottom).
    safe::TexCoord2f(0.0f, 1.0f); safe::Vertex2f(l, b); // screen bottom-left
    safe::TexCoord2f(1.0f, 1.0f); safe::Vertex2f(r, b); // screen bottom-right
    safe::TexCoord2f(1.0f, 0.0f); safe::Vertex2f(r, t); // screen top-right
    safe::TexCoord2f(0.0f, 0.0f); safe::Vertex2f(l, t); // screen top-left
    safe::End();

    safe::Disable(GL_BLEND);

    safe::PopMatrix();
    safe::MatrixMode(GL_MODELVIEW);
}

/// Currently a no-op. Possibly do something in the future.
void OGLRenderer::BeginHudAtBottom()
{
    // Setup2DMode centres the 4:3 HUD area: the space below it is this much of the view
    GLfloat offset = viewportar < hudar ? (hudar - viewportar) / (hudar * 2.0f) : 0.0f;
    safe::MatrixMode(GL_PROJECTION);
    safe::PushMatrix();
    if (offset > 0)
        safe::Translatef(0.0f, -offset * hudar / viewportar, 0.0f); // in HUD area units
    safe::MatrixMode(GL_MODELVIEW);
}

void OGLRenderer::EndHudAtBottom()
{
    safe::MatrixMode(GL_PROJECTION);
    safe::PopMatrix();
    safe::MatrixMode(GL_MODELVIEW);
}

void OGLRenderer::ClearAutomap()
{
}

/// Draws the specified map line to screen.
void OGLRenderer::DrawAutomapLine(const fline_t *line, const int color)
{
    if (!consolemode)
        I_Error("Trying to draw level map while in 3D mode.\n");

    // Set color.
    safe::Color3f(palette[color].r / 255.0, palette[color].g / 255.0, palette[color].b / 255.0);

    // Do not use a texture.
    safe::BindTexture(GL_TEXTURE_2D, 0);

    safe::Begin(GL_LINES);
    // the automap is drawn in the pixels of whatever it covers
    GLfloat w = automap_width ? automap_width : vid.width;
    GLfloat h = automap_height ? automap_height : vid.height;
    safe::Vertex2f(line->a.x / w, 1.0 - line->a.y / h);
    safe::Vertex2f(line->b.x / w, 1.0 - line->b.y / h);
    safe::End();
}

bool OGLRenderer::WhereOnScreen(float wx, float wy, float wz, float &x, float &y) const
{
    GLdouble sx = 0, sy = 0, sz = 0;
    if (!gluProject(wx, wy, wz, seen_model, seen_proj, seen_port, &sx, &sy, &sz) || sz < 0 || sz > 1)
        return false;
    x = float(sx);
    y = vid.height - float(sy);
    return true;
}

void OGLRenderer::RenderPlayerView(PlayerInfo *player)
{
    validcount++;

    // Reduced noise: only print every 60 frames
    static int framecounter = 0;
    if (devparm && (framecounter++ % 60 == 0))
        CONS_Printf("[RenderPlayerView] player=%p pov=%p mp=%p\n",
                    (void*)player,
                    player ? (void*)player->pov : (void*)0,
                    player ? (void*)player->mp : (void*)0);

    // Set up the Map to be rendered. Needs to be done separately for each viewport, since the
    // engine can run several Maps at once.
    mp = player->mp;

    if (mp->glvertexes == NULL)
        I_Error("Trying to render level but level geometry is not set.\n");

    postfx.BeginView();
    Setup3DMode();

    angle_t yaw = player->pov->yaw, pitch = player->pov->pitch;
    LocalView(player, player->pov, yaw, pitch); // a netgame client does not wait to turn
    phi = Degrees(yaw);
    theta = Degrees(pitch);
    stack_drawn = -1;

    if (!mp->skybox_pov)
    {
        // This simple sky rendering algorithm uses 2D mode. We should
        // probably do something more fancy in the future.
        DrawSimpleSky();

        if (stack_last.count(player->number) && stack_last.at(player->number) >= 0 &&
            stack_last.at(player->number) < int(mp->stacks.size()))
        {
            stack_drawn = stack_last.at(player->number);
            in_stack = true;
            Render3DView(player->pov);
            in_stack = false;
            safe::MatrixMode(GL_MODELVIEW);
            safe::PopMatrix();
            safe::Clear(GL_DEPTH_BUFFER_BIT);
            validcount++;
        }
    }
    else
    {
        // render skybox
        // TODO proper sequental rotation so we can do CTF_Face -style maps!
        phi = Degrees(player->pov->yaw + mp->skybox_pov->yaw);
        theta = Degrees(player->pov->pitch);

        Render3DView(mp->skybox_pov);
        safe::MatrixMode(GL_MODELVIEW);
        safe::PopMatrix();

        safe::Clear(GL_DEPTH_BUFFER_BIT);
        validcount++; // prepare to render same sectors again if necessary
    }

    // render main view
    phi = Degrees(yaw);
    theta = Degrees(pitch);
    stack_seen = -1;
    Render3DView(player->pov);
    stack_last[player->number] = stack_seen;
    safe::GetDoublev(GL_MODELVIEW_MATRIX, seen_model);
    safe::GetDoublev(GL_PROJECTION_MATRIX, seen_proj);
    safe::GetIntegerv(GL_VIEWPORT, seen_port);
    // the effects belong to the world; what follows is drawn over them
    postfx.EndView();
    current_material = NULL;

    // render crosshair
    GLdouble chx = 0, chy = 0, chz = 0; // Last one is a dummy.
    if (player->pawn)
    {
        GLfloat aimsine = 0.0;
        if (player->options.autoaim)
        {
            player->pawn->AimLineAttack(player->pawn->yaw, 3000, aimsine);
        }
        else
        {
            aimsine = Sin(player->pawn->pitch).Float();
        }
        player->pawn->LineTrace(player->pawn->yaw, 30000, aimsine, false);

        vec_t<fixed_t> target = trace.Point(trace.frac);

        // if (!(player->mp->maptic & 0xF))
        //   CONS_Printf("targ: %f, %f, %f, dist %f\n", target.x.Float(), target.y.Float(),
        //   target.z.Float(), trace.frac);

        GLdouble model[16]{};
        GLdouble proj[16]{};
        GLint vp[4]{};
        safe::GetDoublev(GL_MODELVIEW_MATRIX, model);
        safe::GetDoublev(GL_PROJECTION_MATRIX, proj);
        safe::GetIntegerv(GL_VIEWPORT, vp);
        gluProject(target.x.Float(),
                   target.y.Float(),
                   target.z.Float(),
                   model,
                   proj,
                   vp,
                   &chx,
                   &chy,
                   &chz);

        /*
        // Draw a red dot there. Used for testing.
        safe::Disable(GL_DEPTH_TEST);
        safe::Disable(GL_LIGHTING);
        safe::BindTexture(GL_TEXTURE_2D, 0);

        safe::Color3f(0.8, 0.0, 0.0);
        safe::Begin(GL_POINTS);
        safe::Vertex3f(target.x.Float(), target.y.Float(), target.z.Float());
        safe::End();
        */
    }

    // Pretty soon we want to draw HUD graphics and stuff.
    safe::MatrixMode(GL_MODELVIEW);
    safe::PopMatrix();
    Setup2DMode();

    if (int c = R_CrosshairStyle(player))
    {
        extern Material *crosshair[];
        Material *mat = crosshair[c - 1];

        GLfloat top = 0, left = 0, bottom = 0, right = 0;

        left = chx / viewportw - mat->leftoffs / BASEVIDWIDTH;
        right = left + mat->worldwidth / BASEVIDWIDTH;
        top = chy / viewporth + mat->topoffs / BASEVIDHEIGHT;
        bottom = top - mat->worldheight / BASEVIDHEIGHT;

        Draw2DGraphic(left, bottom, right, top, mat);
    }

    // Draw weapon sprites.
    bool drawPsprites = (player->pov == player->pawn);

    if (drawPsprites && cv_psprites.value)
        DrawPSprites(player->pawn);
}

/// Set up state and draw a view of the level from the given viewpoint.
/// It is usually the place where the player is currently located.
/// NOTE: Leaves a modelview matrix on the stack, which _must_ be popped by the caller!
void OGLRenderer::Render3DView(Actor *pov)
{
    // DOOMLEGACY_FPS=1: print real frame statistics to stderr every 2 seconds.
    static double g_render_ms = 0;   // duration of the previous Render3DView call
    static double g_bsp = 0, g_flush = 0, g_shadow = 0, g_vis = 0, g_act = 0, g_blob = 0, g_cor = 0;  // previous call's component times
    struct RenderTimeScope
    {
        double &acc; std::chrono::steady_clock::time_point t0;
        double &b, &f, &s, &v, &ac, &bl, &co; const OGLRenderer *r;
        RenderTimeScope(double &a, double &b_, double &f_, double &s_, double &v_, double &ac_, double &bl_, double &co_, const OGLRenderer *r_)
            : acc(a), t0(std::chrono::steady_clock::now()), b(b_), f(f_), s(s_), v(v_), ac(ac_), bl(bl_), co(co_), r(r_) {}
        ~RenderTimeScope()
        {
            acc = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            b = r->dbg_t_bsp; f = r->dbg_t_flush; s = r->dbg_t_shadow; v = r->dbg_t_vis; ac = r->dbg_t_actors; bl = r->dbg_t_blob; co = r->dbg_t_corona;
        }
    };
    RenderTimeScope _rts(g_render_ms, g_bsp, g_flush, g_shadow, g_vis, g_act, g_blob, g_cor, this);
    {
        static const bool fpsLog = getenv("DOOMLEGACY_FPS") != nullptr;
        if (fpsLog)
        {
            using clk = std::chrono::steady_clock;
            static clk::time_point last = clk::now(), win = last;
            static int frames = 0;
            static double worst = 0, sum = 0, sRender = 0, sBsp = 0, sFlush = 0, sShadow = 0, sVis = 0, sAct = 0, sBlob = 0, sCor = 0;
            clk::time_point now = clk::now();
            double dt = std::chrono::duration<double, std::milli>(now - last).count();
            last = now;
            if (frames > 0 || dt < 1000.0)
            {
                frames++; sum += dt; if (dt > worst) worst = dt;
                sRender += g_render_ms; sBsp += g_bsp; sFlush += g_flush; sShadow += g_shadow; sVis += g_vis; sAct += g_act; sBlob += g_blob; sCor += g_cor;
            }
            if (std::chrono::duration<double>(now - win).count() >= 2.0 && frames > 0)
            {
                double n = frames;
                fprintf(stderr, "FPS: %.1f avg_ms=%.1f worst_ms=%.1f | render=%.1f (bsp=%.1f flush=%.1f shadow=%.1f vis=%.1f actors=%.1f blobs=%.1f coronas=%.1f) other=%.1f pos=%.0f,%.0f\n",
                        frames / std::chrono::duration<double>(now - win).count(), sum / n, worst, sRender / n, sBsp / n,
                        sFlush / n, sShadow / n, sVis / n, sAct / n, sBlob / n, sCor / n, sum / n - sRender / n, x, y);
                win = now; frames = 0; worst = sum = sRender = sBsp = sFlush = sShadow = sVis = sAct = sBlob = sCor = 0;
            }
        }
    }
    safe::MatrixMode(GL_MODELVIEW);
    safe::PushMatrix();

    x = pov->pos.x.Float();
    y = pov->pos.y.Float();
    z = pov->GetViewZ().Float();
    if (in_stack)
    {
        x += mp->stacks[stack_drawn].dx;
        y += mp->stacks[stack_drawn].dy;
    }

    // Set up camera to look through pov's eyes.
    safe::Rotatef(-90.0 - theta, 1.0, 0.0, 0.0);
    safe::Rotatef(90.0 - phi, 0.0, 0.0, 1.0);
    safe::Translatef(-x, -y, -z);

    safe::GetFloatv(GL_MODELVIEW_MATRIX, cached_mv);
    UploadMatrixUBO();

    curssec = in_stack ? NULL : pov->subsector;

    // Collect dynamic lights for this frame (weapon flash + decorative emitters).
    CollectDynamicLights(pov);

    // The shadow passes leave a viewport at the window's corner: in split screen this view is elsewhere.
    GLint view_port[4]{};
    safe::GetIntegerv(GL_VIEWPORT, view_port);

    // --- Shadow pass (Phase 2.3) ---
    shadow_active = false;
    shadow_caster_idx = -1;
    if (cv_grshadows.value && shadowmap.IsReady() && !framelights.empty())
    {
        // Pick the nearest light to the camera as shadow caster
        float bestDist2 = 1e30f;
        for (int li = 0; li < (int)framelights.size(); li++)
        {
            const FrameLight &fl = framelights[li];
            float dx = fl.x - x, dy = fl.y - y;
            if (dx*dx + dy*dy < bestDist2)
            {
                bestDist2 = dx*dx + dy*dy;
                shadow_caster_idx = li;
            }
        }
        if (shadow_caster_idx >= 0)
        {
            const FrameLight &caster = framelights[shadow_caster_idx];
            // Determine the current scene FBO to restore after shadow pass
            GLint cur_fbo = 0;
            safe::GetIntegerv(GL_FRAMEBUFFER_BINDING, &cur_fbo);
            shadowmap.BeginPass(caster.x, caster.y, caster.z + 32.0f,
                                x, y, z,
                                caster.radius);
            // the far plane is flat: in the corners it is up to the square root of 3 farther away
            shadow_reach = {caster.x, caster.y, max(caster.radius, 16.0f) * 1.7321f, -1};
            { DbgTimer _t(dbg_t_shadow); RenderShadowBSPNode(mp->numnodes - 1); }
            shadowmap.EndPass((GLuint)cur_fbo, viewportw, viewporth);
            safe::Viewport(view_port[0], view_port[1], view_port[2], view_port[3]);
            shadow_active = true;
        }
    }

    // --- Cube shadow passes (Phase 3.2) ---
    // Build one omnidirectional R32F cube shadow map per deferred light (nearest N).
    // Rendered BEFORE geometry so depth values are ready for the deferred pass.
    // cv_grcubeshadows controls the shadow caster count; 0 = disabled.
    //
    // framelight_shadow_tex[i]: cube map tex for framelights[i], or 0 if unshadowed.
    std::vector<GLuint> framelight_shadow_tex(framelights.size(), 0);
    if (postfx.GBufferBound() && cv_grshadows.value && cv_grcubeshadows.value
        && !framelights.empty())
    {
        int max_cube = (int)cv_grcubeshadows.value;
        if (max_cube > CubeShadowMap::MAX_INSTANCES)
            max_cube = CubeShadowMap::MAX_INSTANCES;
        if (max_cube > (int)framelights.size())
            max_cube = (int)framelights.size();

        // Find the indices of the nearest max_cube lights (by XY distance).
        struct LightDist { float dist2; int idx; };
        std::vector<LightDist> dists;
        dists.reserve(framelights.size());
        for (int li = 0; li < (int)framelights.size(); li++)
        {
            float dx = framelights[li].x - x, dy = framelights[li].y - y;
            LightDist ld = { dx*dx + dy*dy, li };
            dists.push_back(ld);
        }
        std::partial_sort(dists.begin(), dists.begin() + max_cube, dists.end(),
            [](const LightDist &a, const LightDist &b) { return a.dist2 < b.dist2; });

        GLint cur_fbo = 0;
        safe::GetIntegerv(GL_FRAMEBUFFER_BINDING, &cur_fbo);

        for (int si = 0; si < max_cube; si++)
        {
            const FrameLight &fl = framelights[dists[si].idx];
            CubeShadowMap &csm = cube_shadow_pool[si];
            if (!csm.IsReady()) continue;

            csm.BeginCube(fl.x, fl.y, fl.z + 32.0f, fl.radius);
            for (int f = 0; f < 6; f++)
            {
                csm.BeginFacePass(f);
                shadow_reach = {fl.x, fl.y, max(fl.radius, 1.0f), f};
                RenderShadowBSPNode(mp->numnodes - 1);
            }
            csm.EndCube((GLuint)cur_fbo, viewportw, viewporth);
            safe::Viewport(view_port[0], view_port[1], view_port[2], view_port[3]);

            framelight_shadow_tex[dists[si].idx] = csm.GetCubeTex();
        }
    }

    // Build frustum and we are ready to render.
    CalculateFrustum();
    {
        static int occ_env = -1;
        if (occ_env < 0) occ_env = getenv("DOOMLEGACY_NOOCCLUDE") ? 0 : 1;
        // Column projection assumes a (nearly) level view; skip when looking far up/down.
        cur_sub_order = -1;
        occ_on = occ_env && !in_stack && mp->numnodes > 0 && fabs(theta) <= 8.0f; // (below the floors there)
        occ_coronavis.clear();
        if (occ_on)
        {
            const int N = 1024;
            float half = (float)(atan(tan(fov * (M_PI / 360.0)) * (viewportar / hudar)) * (180.0 / M_PI)) + 4.0f;
            if (half > 80.0f) half = 80.0f;
            occ_fx = cos(phi * (M_PI / 180.0));
            occ_fy = sin(phi * (M_PI / 180.0));
            occ_scale = (N / 2) / (float)tan(half * (M_PI / 180.0));
            occ_margin = (int)(fabs(theta) * 2.5f) + 2;
            occ_cols.assign(N, 0);
            occ_walls.clear();
    occ_midwalls.clear();
            occ_coldepth.assign(N, 0.0f);
            occ_uncovered = N;
            occ_nodevis.assign(mp->numnodes, 0);
            occ_subvis.assign(mp->numglsubsectors, 0);
            occ_suborder.assign(mp->numglsubsectors, -1);
            occ_secorder.assign(mp->numsectors, -1);
            occ_seq = 0;
            occ_nodevis[mp->numnodes - 1] = 1;
            { DbgTimer _t(dbg_t_occ); OccTraverse(mp->numnodes - 1); }
            // 1.x only adds a dynamic light for a sprite it actually projects: the sector
            // must have been reached and the sprite must lie inside the view.
            DbgTimer _tvis(dbg_t_vis);
            // Line of sight from each light to the camera is the costly part.  Lights/coronas share
            // positions, and the result does not depend on where the camera looks, so it is kept
            // across frames: reused for a while when the camera is still (turning), and refreshed
            // staggered every few frames when it moves.  New light positions are traced at once.
            if (blk_map != (const void *)mp || blk_frame > 0xF0000000u)
            {
                blk_persist.clear();
                blk_map = (const void *)mp;
                blk_frame = 0;
            }
            blk_frame++;
            const bool camMoved = blk_cam[0] != x || blk_cam[1] != y || blk_cam[2] != z;
            blk_cam[0] = x; blk_cam[1] = y; blk_cam[2] = z;
            auto LineBlockedCached = [&](float lx, float ly, float lz) -> bool {
                auto key = std::make_tuple(lx, ly, lz);
                if (blk_persist.count(key))
                {
                    BlkEntry &entry = blk_persist.at(key);
                    unsigned age = blk_frame - entry.frame;
                    unsigned h = (unsigned)(lx * 7.0f + ly * 13.0f + lz * 3.0f);
                    unsigned limit = camMoved ? 2 + (h & 3) : 24;
                    if (age < limit)
                        return entry.blocked;
                    entry.blocked = OccLineBlocked(lx, ly, lz);
                    entry.frame = blk_frame;
                    return entry.blocked;
                }
                bool r = OccLineBlocked(lx, ly, lz);
                blk_persist.emplace(key, BlkEntry{r, blk_frame});
                return r;
            };
            occ_lightvis.assign(framelights.size(), 1);
            const float tanHalf = 512.0f / occ_scale;
            for (size_t li = 0; li < framelights.size(); li++)
            {
                const FrameLight &fl = framelights[li];
                if (fl.sec < 0)
                    continue;
                bool vis = occ_secorder[fl.sec] >= 0;
                if (vis)
                {
                    float dx = fl.x - x, dy = fl.y - y;
                    float tz = dx * occ_fx + dy * occ_fy, tx = dx * occ_fy - dy * occ_fx;
                    vis = tz >= 4.0f && fabsf(tx) <= tz * tanHalf + 48.0f && OccPointVisible(tz, tx, 16.0f) &&
                          !LineBlockedCached(fl.x, fl.y, fl.coronaz < 1e8f ? fl.coronaz : fl.z);
                }
                occ_lightvis[li] = vis;
            }
            // Same rule for coronas: 1.x draws one (without depth test) for each sprite it projects.
            occ_coronavis.assign(coronalights.size(), 1);
            for (size_t ci = 0; ci < coronalights.size(); ci++)
            {
                const FrameLight &fl = coronalights[ci];
                if (fl.sec < 0)
                    continue;
                bool vis = occ_secorder[fl.sec] >= 0;
                if (vis)
                {
                    float dx = fl.x - x, dy = fl.y - y;
                    float tz = dx * occ_fx + dy * occ_fy, tx = dx * occ_fy - dy * occ_fx;
                    // A corona is a large soft quad: keep it while any part can reach the screen
                    // (the flame may be just off-screen while its glow is still visible).
                    const float cmargin = 48.0f + (fl.ownCorona ? 4.0f * fl.cradius : 0.0f);
                    vis = tz >= 4.0f && fabsf(tx) <= tz * tanHalf + cmargin && OccPointVisible(tz, tx, 16.0f + cmargin) &&
                          !LineBlockedCached(fl.x, fl.y, fl.coronaz < 1e8f ? fl.coronaz : fl.z) &&
                          !OccMidBlocked(fl.x, fl.y, fl.coronaz < 1e8f ? fl.coronaz : fl.z);
                }
                occ_coronavis[ci] = vis;
            }
        }
        { DbgTimer _t(dbg_t_bsp); static const bool nobatch = getenv("DOOMLEGACY_NOBATCH") != nullptr; static const bool gfin = getenv("DOOMLEGACY_GLFINISH") != nullptr; if (gfin) safe::Finish(); if (!nobatch) { BatchBegin(); FindEyeWater(); FindLiquids(); node_at.assign(mp->numnodes, -1); leaf_at.assign(mp->numglsubsectors, -1); leaf_end = leaf_at; } polyobj_drawn.assign(mp->NumPolyobjs, false); RenderBSPNode(mp->numnodes - 1); RenderPolyobjs(-1); { DbgTimer _tf(dbg_t_flush); BatchFlush(); if (gfin) safe::Finish(); } }
        cur_sub_order = -1;
    }

    if (cv_grshadows.value > 1)
    { DbgTimer _tb(dbg_t_blob); DrawOutlineShadows(); }

    // Draw all actors via thinker list. This is more reliable than
    // per-subsector sector-thinglist traversal, which misses actors in
    // sectors that the BSP renderer doesn't visit (e.g. live moving monsters).
    { DbgTimer _ta(dbg_t_actors);
    static const bool nospritebatch = getenv("DOOMLEGACY_NOSPRITEBATCH") != nullptr;
    sprite_collect = !nospritebatch;
    memcpy(view_mv, cached_mv, sizeof(view_mv));
    sprite_quads.clear();
    for (Thinker *th = mp->thinkercap.Next(); th != &mp->thinkercap; th = th->Next())
    {
        Actor *a = th->Inherits<Actor>();
        if (!a || !a->pres) continue;
        if (a->flags2 & MF2_DONTDRAW) continue;
        safe::Disable(GL_CULL_FACE);
        a->pres->Draw(a);
        safe::Enable(GL_CULL_FACE);
    }
    sprite_collect = false;
    DrawBlockItems();
    SpriteFlush();
    if (std::any_of(trans_quads.begin(), trans_quads.end(), [](const SpriteQuad &q) { return q.soft; }) &&
        !soft::Begin(view_port))
        for (SpriteQuad &q : trans_quads)
            q.soft = false;
    }
    DrawLiquids(view_port);
    waters.Begin(view_port, (mp->maptic + Interp_Behind()) / TICRATE, mp->rings);
    { DbgTimer _tf(dbg_t_flush); BatchFlush(true); trans_quads.clear(); }

    // Shadows and halos are only seen: they have no normals for the light pass.
    ShaderProg::DisableShaders();
    if (postfx.GBufferBound())
    {
        ShaderProg::SetPlain(false);
        const GLenum color_only = GL_COLOR_ATTACHMENT0;
        safe::DrawBuffers(1, &color_only);
    }

    if (cv_splats.value)
        DrawAllSplats();
    if (!mp->fountains.empty() || !mp->jets.empty())
        DrawFountains();

    // Draw all blob shadows in one final pass after all floor geometry is in
    // the framebuffer.  The depth test clips each shadow quad to every floor
    // face it overlaps, so shadows cross subsector boundaries correctly.
    if (cv_grshadows.value || cv_grsoft.value)
    { DbgTimer _tb(dbg_t_blob); DrawAllBlobShadows(); }

    // Draw corona halos at dynamic light positions (additive glow over geometry).
    if (cv_grcoronas.value && cv_grdynamiclighting.value)
    { DbgTimer _tc(dbg_t_corona); DrawAllCoronas(); }

    // --- Phase 3.1: deferred dynamic light accumulation ---
    // After all geometry has been written to the G-buffer, accumulate each
    // dynamic light's contribution via a fullscreen-triangle pass.  The scene
    // FBO (single-attachment) is re-bound so additive blending writes only to
    // the scene color texture, leaving the G-buffer normal attachment intact.
    if (postfx.GBufferBound() && cv_grdynamiclighting.value && !framelights.empty())
    {
        // BeginLightingPass() binds the colour-only deferred_pass_fbo internally,
        // eliminating the scene_depth_tex feedback loop (GL spec §9.3.1).
        // No explicit FBO switch needed here.

        // Projection reconstruction parameters (column-major GL matrix).
        const GLfloat projA  = cached_proj[10]; // (f+n)/(n-f)
        const GLfloat projB  = cached_proj[14]; // 2fn/(n-f)
        const GLfloat projSX = cached_proj[0];  // f/aspect
        const GLfloat projSY = cached_proj[5];  // f

        // Inverse view rotation: for a pure rotation matrix, inv(R) = R^T.
        // cached_mv is column-major, so cached_mv[r*4 + c] = M[r][c].
        // invView is column-major mat3: invView[c*3 + r] = M[r][c] = cached_mv[r*4 + c].
        GLfloat invView[9]{};
        for (int c = 0; c < 3; c++)
            for (int r = 0; r < 3; r++)
                invView[c*3 + r] = cached_mv[r*4 + c];

        GLfloat region[4]{};
        postfx.Region(region);
        g_deferredRenderer->BeginLightingPass(
            postfx.GetSceneDepthTex(),
            g_deferredRenderer->GetNormalTex(),
            projA, projB, projSX, projSY, invView, region);

        // Transform each world-space light to eye space and render.
        const GLfloat *mv = cached_mv;
        for (int li = 0; li < (int)framelights.size(); li++)
        {
            const FrameLight &fl = framelights[li];
            // Column-major MV multiply: eye = MV * [wx wy wz 1]
            float ex = mv[0]*fl.x + mv[4]*fl.y + mv[8] *fl.z + mv[12];
            float ey = mv[1]*fl.x + mv[5]*fl.y + mv[9] *fl.z + mv[13];
            float ez = mv[2]*fl.x + mv[6]*fl.y + mv[10]*fl.z + mv[14];
            GLuint shadow_cube = framelight_shadow_tex[li];
            g_deferredRenderer->RenderLight(ex, ey, ez, fl.radius, fl.r, fl.g, fl.b, shadow_cube);
        }

        g_deferredRenderer->EndLightingPass();
    }

    // --- Deferred pass diagnostics (console spam; opt-in via DOOMLEGACY_GLDEBUG) ---
    static const bool s_gldebug = getenv("DOOMLEGACY_GLDEBUG") != nullptr;
    if (s_gldebug)
    {
        bool pfx_active    = postfx.IsActive();
        bool gbuf_ready    = g_deferredRenderer && g_deferredRenderer->IsGBufferReady();
        bool pass_safe     = g_deferredRenderer && g_deferredRenderer->IsDeferredPassSafe();
        bool pass_ran      = cv_grdeferred.value && cv_grdynamiclighting.value &&
                             pass_safe && !framelights.empty();
        int  nLights       = (int)framelights.size();

        // Detect the first frame the pass stops (or starts) running.
        static bool s_last_pass_ran = false;
        if (pass_ran != s_last_pass_ran)
        {
            CONS_Printf("[frame %05d] deferred pass %s"
                        " (pfx=%d gbuf=%d safe=%d lights=%d"
                        " cv_def=%d cv_dynlit=%d)\n",
                        s_ogl_frame,
                        pass_ran ? "STARTED" : "STOPPED",
                        (int)pfx_active, (int)gbuf_ready, (int)pass_safe, nLights,
                        (int)cv_grdeferred.value, (int)cv_grdynamiclighting.value);
            if (g_deferredRenderer)
                g_deferredRenderer->LogStatus();
            s_last_pass_ran = pass_ran;
        }

        // Periodic one-liner every 300 frames (~5 s at 60 fps).
        static const int LOG_INTERVAL = 300;
        if (s_ogl_frame % LOG_INTERVAL == 0)
        {
            // Check the current FBO binding so we can detect if we're on the
            // wrong FBO at end-of-frame (e.g. stuck on light_accum_fbo).
            GLint cur_fbo = 0;
            safe::GetIntegerv(GL_FRAMEBUFFER_BINDING, &cur_fbo);

            // Drain any GL errors accumulated during this frame.
            GLenum err;
            int nerr = 0;
            char errbuf[64] = "none";
            while ((err = safe::GetError()) != GL_NO_ERROR)
            {
                if (!nerr)
                    snprintf(errbuf, sizeof(errbuf), "0x%04x", err);
                ++nerr;
            }

            CONS_Printf("[frame %05d] pfx=%d gbuf=%d safe=%d"
                        " lights=%d passRan=%d cur_fbo=%d glerr=%s(%d)\n",
                        s_ogl_frame,
                        (int)pfx_active, (int)gbuf_ready, (int)pass_safe,
                        nLights, (int)pass_ran, cur_fbo,
                        errbuf, nerr);
        }
        else
        {
            GLenum err;
            while ((err = safe::GetError()) != GL_NO_ERROR)
                CONS_Printf("[frame %05d] GL error: 0x%04x\n", s_ogl_frame, err);
        }
    }
    else
    {
        // Keep the GL error queue drained silently.
        while (safe::GetError() != GL_NO_ERROR) {}
    }
}

float OGLRenderer::LagOfHands(const PlayerPawn *p)
{
    const float now = game.tic + Interp_Behind(), yaw = p->yaw * float(360 / 4294967296.0);
    HandLag &l = hand_lag[p];
    float behind = remainderf(yaw - l.yaw, 360);
    const float dt = now - l.time;
    if (l.time < 0 || dt < 0 || dt > 20 || fabsf(behind) > 90) // just here, or a teleporter
        behind = 0;
    behind *= expf(-std::max(dt, 0.0f) / 4);
    behind = std::min(std::max(behind, -30.0f), 30.0f);
    l.yaw = yaw - behind;
    l.time = now;
    return behind;
}

void OGLRenderer::DrawPSprites(PlayerPawn *p)
{
    // to the left is more than 0
    const bool swings = cv_grhands.value && cv_grsolid.value;
    const float lag = swings ? LagOfHands(p) : 0;
    // The weapon belongs in the middle of what the status bar leaves free, as in the software
    // renderer.  This view goes on behind the bar, so move it up by half the bar.
    const GLfloat up = cv_viewsize.value > 10 ? 0 : GLfloat(BASEVIDHEIGHT / 2) * hud.stbarheight / vid.height;

    // add all active psprites
    pspdef_t *psp = p->psprites;
    for (int i = 0; i < NUMPSPRITES; i++, psp++)
    {
        if (!psp->state)
            continue; // not active

        // decide which patch to use
        sprite_t *sprdef = sprites.Get(spritenames[psp->state->sprite]);
        if (!sprdef)
            continue; // sprite not loaded (missing WAD resource), skip gracefully
        int frame_idx = psp->state->frame & TFF_FRAMEMASK;
        if (frame_idx >= sprdef->numframes)
            continue; // frame out of range for this sprite, skip gracefully
        spriteframe_t *sprframe = &sprdef->spriteframes[frame_idx];

#ifdef PARANOIA
        if (!sprframe)
            I_Error("sprframes NULL for state %li\n", (long)(psp->state - weaponstates));
#endif

        Material *mat = sprframe->tex[0];

        // added:02-02-98:spriteoffset should be abs coords for psprites, based on 320x200
        GLfloat tx = psp->sx.Float(); // - t->leftoffs;
        if (swings)
        {
            // it turns with the steps and shows its side; when the player turns it comes a little later
            draw2d_turn = std::min(std::max(0.028f * (tx - 1) - 0.02f * lag, -0.5f), 0.5f);
            tx += 0.4f * lag;
        }
        GLfloat ty = psp->sy.Float() - up + GLfloat(PSpriteFullscreenSY(p)); // - t->topoffs;

        // lots of TODOs for psprites
        /*
        if (sprframe->flip[0])

        if (viewplayer->flags & MF_SHADOW)      // invisibility effect
        {
      if (viewplayer->powers[pw_invisibility] > 4*TICRATE
          || viewplayer->powers[pw_invisibility] & 8)
        }
        else if (fixedcolormap)
        else if (psp->state->frame & TFF_FULLBRIGHT)
        else
        // local light
        */
        // Apply psprite lighting: full-bright if fixed colormap (IR visor) or full-bright frame,
        // otherwise scale by sector light + extralight so weapon shading matches the viewport.
        bool fullbright = p->fixedcolormap || (psp->state->frame & TFF_FULLBRIGHT);
        if (fullbright)
        {
            draw2d_tint = 1.0f;
        }
        else
        {
            // Same light curve as walls/flats/sprites (1.x LightLevelToLum + extralight).
            float light = LightLevelToFloat(p->subsector->sector->lightlevel) + p->extralight * 16 / 255.0f;
            if (light > 1.0f) light = 1.0f;
            draw2d_tint = light;
        }
        draw2d_solid = !fullbright;
        Draw2DGraphic_Doom(tx, ty, mat, V_SCALE);
        draw2d_solid = false;
        draw2d_turn = 0;
        draw2d_tint = 1.0f;
        safe::Color4f(1.0f, 1.0f, 1.0f, 1.0f); // restore default colour
    }
}

// Calculates the 2D view frustum of the current player view. Call
// before rendering BSP.

void OGLRenderer::CalculateFrustum()
{
    static const GLfloat fsize = 10000.0; // Depth of frustum, also a hack.

    // Build frustum points suitable for analysis.
    fr_cx = x;
    fr_cy = y;

    // Horizontal half-FOV matching gluPerspective(fov, viewportar / hudar):
    //   H_FOV = 2 * atan(tan(fov/2) * aspect)
    // Culling is a coarse 2D test, so pad the wedge by a few degrees; an exact
    // wedge wrongly rejects boxes hugging the view edge or surrounding the camera.
    float half_h_fov = (float)(atan(tan(fov * (M_PI / 360.0)) * (viewportar / hudar)) * (180.0 / M_PI)) + 8.0f;
    if (half_h_fov > 89.0f) half_h_fov = 89.0f;
    fr_lx = x + fsize * cos((phi + half_h_fov) * (M_PI / 180.0));
    fr_ly = y + fsize * sin((phi + half_h_fov) * (M_PI / 180.0));

    fr_rx = x + fsize * cos((phi - half_h_fov) * (M_PI / 180.0));
    fr_ry = y + fsize * sin((phi - half_h_fov) * (M_PI / 180.0));
}

// Checks BSP node/subtree bounding box.
// Returns true if some part of the bbox might be visible.
bool OGLRenderer::BBoxIntersectsFrustum(const bbox_t &bbox) const
{
    // A box that contains the camera is always visible.
    if (fr_cx >= bbox.box[BOXLEFT] && fr_cx <= bbox.box[BOXRIGHT] &&
        fr_cy >= bbox.box[BOXBOTTOM] && fr_cy <= bbox.box[BOXTOP])
        return true;
    // If we have intersections, bbox area is visible.
    if (bbox.LineCrossesEdge(fr_cx, fr_cy, fr_lx, fr_ly))
        return true;
    if (bbox.LineCrossesEdge(fr_cx, fr_cy, fr_rx, fr_ry))
        return true;
    if (bbox.LineCrossesEdge(fr_lx, fr_ly, fr_rx, fr_ry)) // Is this really necessary?
        return true;

    // At this point the bbox is either entirely outside or entirely
    // inside the frustum. Find out which.
    vertex_t v1, v2;
    line_t l;
    l.v1 = &v1;
    l.v2 = &v2;
    v1.x = fr_cx;
    v1.y = fr_cy;
    v2.x = fr_lx;
    v2.y = fr_ly;
    l.dx = fr_lx - fr_cx;
    l.dy = fr_ly - fr_cy;

    if (P_PointOnLineSide(bbox.box[BOXLEFT], bbox.box[BOXTOP], &l))
        return false;

    v2.x = fr_rx;
    v2.y = fr_ry;
    l.dx = fr_rx - fr_cx;
    l.dy = fr_ry - fr_cy;

    if (!P_PointOnLineSide(bbox.box[BOXLEFT], bbox.box[BOXTOP], &l))
        return false;

    return true;
}

/// Walk through the BSP tree and render the level in back-to-front
/// order. Assumes that the OpenGL state is properly set elsewhere.
bool OGLRenderer::OccProject(float x1, float y1, float x2, float y2, float &c0, float &c1, float *seg) const
{
    const float nearz = 1.0f;
    float ax = x1 - x, ay = y1 - y, bx = x2 - x, by = y2 - y;
    float az = ax * occ_fx + ay * occ_fy, at = ax * occ_fy - ay * occ_fx;
    float bz = bx * occ_fx + by * occ_fy, bt = bx * occ_fy - by * occ_fx;
    if (az < nearz && bz < nearz)
        return false;
    if (az < nearz)
    {
        float t = (nearz - az) / (bz - az);
        at += (bt - at) * t;
        az = nearz;
    }
    else if (bz < nearz)
    {
        float t = (nearz - bz) / (az - bz);
        bt += (at - bt) * t;
        bz = nearz;
    }
    if (seg)
    {
        seg[0] = az; seg[1] = at; seg[2] = bz; seg[3] = bt;
    }
    c0 = 512.0f + at / az * occ_scale;
    c1 = 512.0f + bt / bz * occ_scale;
    if (c0 > c1)
        std::swap(c0, c1);
    return true;
}

bool OGLRenderer::OccRangeOpen(float c0, float c1) const
{
    if (c1 < -1.0f || c0 > 1025.0f)
        return false;
    int lo = c0 < 1.0f ? 0 : (int)floorf(c0) - 1;
    int hi = c1 > 1022.0f ? 1023 : (int)floorf(c1) + 1;
    for (int i = lo; i <= hi; i++)
        if (!occ_cols[i])
            return true;
    return false;
}

void OGLRenderer::OccFill(float c0, float c1, const float *seg)
{
    int lo = c0 < 0 ? 0 : (int)ceilf(c0) + occ_margin;
    int hi = c1 > 1023.0f ? 1023 : (int)floorf(c1) - 1 - occ_margin;
    for (int i = lo; i <= hi; i++)
        if (!occ_cols[i])
        {
            occ_cols[i] = 1;
            occ_uncovered--;
            float depth = 0.0f;
            if (seg)
            {
                // Depth of the wall along this column's ray: A + s(B-A) with t = u*z.
                float u = ((float)i + 0.5f - 512.0f) / occ_scale;
                float dz = seg[2] - seg[0], dt = seg[3] - seg[1];
                float den = dt - u * dz;
                float sp = fabsf(den) > 1e-6f ? (u * seg[0] - seg[1]) / den : 0.0f;
                sp = sp < 0.0f ? 0.0f : (sp > 1.0f ? 1.0f : sp);
                depth = seg[0] + sp * dz;
            }
            occ_coldepth[i] = depth;
        }
}

/// A point (depth tz, lateral tx) with a given half width is visible when at least one of its
/// columns is open or the nearest solid wall there is not in front of it.
/// True if the sight line from the camera to a world point passes through the upper or lower
/// part of a nearer wall (or a solid one), like 1.x clipping a sprite against nearer walls.
bool OGLRenderer::OccLineBlocked(float lx, float ly, float lz) const
{
    const float dx = lx - x, dy = ly - y;
    for (size_t i = 0; i < occ_walls.size(); i++)
    {
        const OccWall &w = occ_walls[i];
        float ex = w.x2 - w.x1, ey = w.y2 - w.y1;
        float den = dx * ey - dy * ex;
        if (fabsf(den) < 1e-6f)
            continue;
        float t = ((w.x1 - x) * ey - (w.y1 - y) * ex) / den;      // along camera -> point
        float u = ((w.x1 - x) * dy - (w.y1 - y) * dx) / den;      // along the wall
        if (t <= 0.0f || t >= 0.98f || u < 0.0f || u > 1.0f)
            continue;
        float hh = z + (lz - z) * t;
        if (hh < w.lo || hh > w.hi)
            return true;
    }
    return false;
}

/// True when a (possibly patch-format) texture has no transparent pixels: every column is one post that
/// starts at the top and covers the full height.  Used to tell an opaque two-sided middle texture (a
/// 'BLACK' wall) from a fence or grate.  Unknown formats count as see-through.
static bool MaterialFullyOpaque(Material *m)
{
    static std::unordered_map<Material *, bool> cache;
    auto it = cache.find(m);
    if (it != cache.end())
        return it->second;
    bool ok = false;
    Texture *t = (m && !m->tex.empty()) ? m->tex[0].t : NULL;
    if (t)
    {
        if (!t->Masked())
            ok = true;
        else
        {
            ok = true;
            for (int col = 0; col < t->width && ok; col++)
            {
                column_t *c = t->GetMaskedColumn(fixed_t(col));
                if (!c) { ok = false; break; }
                // a tall picture has several posts in a column, one right below the other
                int filled = 0, top = 0;
                for (; c->topdelta != 0xff && filled < t->height; c = (post_t *)((byte *)c + c->length + 4))
                {
                    top = filled && c->topdelta <= top ? top + c->topdelta : c->topdelta;
                    if (top > filled)
                        break;
                    filled = top + c->length;
                }
                if (filled < t->height)
                    ok = false;
            }
        }
    }
    cache[m] = ok;
    return ok;
}

/// A wall texture with holes.  Masked() alone is also true for every texture made of one patch, and
/// a solid wall must not be drawn with the see-through ones: they come after the sprites, so a
/// translucent sprite (a puff) in front of it left a hole where the wall should be.
static bool SeeThroughWall(Material *m)
{
    return m->tex.size() && m->tex[0].t && m->tex[0].t->Masked() && !MaterialFullyOpaque(m);
}

bool OGLRenderer::OccMidBlocked(float lx, float ly, float lz) const
{
    const float dx = lx - x, dy = ly - y;
    for (size_t i = 0; i < occ_midwalls.size(); i++)
    {
        const OccWall &w = occ_midwalls[i];
        float ex = w.x2 - w.x1, ey = w.y2 - w.y1;
        float den = dx * ey - dy * ex;
        if (fabsf(den) < 1e-6f)
            continue;
        float t = ((w.x1 - x) * ey - (w.y1 - y) * ex) / den;
        float u = ((w.x1 - x) * dy - (w.y1 - y) * dx) / den;
        if (t <= 0.0f || t >= 0.98f || u < 0.0f || u > 1.0f)
            continue;
        float hh = z + (lz - z) * t;
        if (hh >= w.lo && hh <= w.hi)
            return true;
    }
    return false;
}

bool OGLRenderer::OccPointVisible(float tz, float tx, float halfwidth) const
{
    if (tz < 1.0f)
        return true;
    float hw = halfwidth * occ_scale / tz;
    float cc = 512.0f + tx / tz * occ_scale;
    int lo = (int)floorf(cc - hw), hi = (int)floorf(cc + hw);
    if (hi < 0 || lo > 1023)
        return true; // off screen: the view test decides
    if (lo < 0) lo = 0;
    if (hi > 1023) hi = 1023;
    for (int i = lo; i <= hi; i++)
        if (!occ_cols[i] || occ_coldepth[i] >= tz - 2.0f)
            return true;
    return false;
}

bool OGLRenderer::OccBBoxOpen(const bbox_t &bb) const
{
    float l = bb.box[BOXLEFT].Float(), r = bb.box[BOXRIGHT].Float();
    float b = bb.box[BOXBOTTOM].Float(), t = bb.box[BOXTOP].Float();
    if (x >= l - 1 && x <= r + 1 && y >= b - 1 && y <= t + 1)
        return true;
    float ex[5][2] = {{l, b}, {r, b}, {r, t}, {l, t}, {l, b}};
    float lo = 1e30f, hi = -1e30f;
    bool any = false;
    for (int i = 0; i < 4; i++)
    {
        float c0 = 0, c1 = 0;
        if (OccProject(ex[i][0], ex[i][1], ex[i + 1][0], ex[i + 1][1], c0, c1))
        {
            any = true;
            if (c0 < lo) lo = c0;
            if (c1 > hi) hi = c1;
        }
    }
    return any && OccRangeOpen(lo, hi);
}

void OGLRenderer::OccSubsector(int num)
{
    if (num < 0 || num >= mp->numglsubsectors)
        return;
    subsector_t *ss = &mp->glsubsectors[num];
    if (!ss->sector || ss->num_segs <= 0)
        return;
    bool inside = true; // camera inside this convex subsector?
    float lo = 1e30f, hi = -1e30f;
    bool any = false;
    for (int i = 0; i < ss->num_segs; i++)
    {
        int si = ss->first_seg + i;
        if (si < 0 || si >= mp->numglsegs) { inside = true; break; }
        seg_t *sg = &mp->glsegs[si];
        {
            float ax = sg->v1->x.Float(), ay = sg->v1->y.Float();
            if ((sg->v2->x.Float() - ax) * (y - ay) - (sg->v2->y.Float() - ay) * (x - ax) > 0.01f)
                inside = false;
        }
        float c0 = 0, c1 = 0;
        if (OccProject(sg->v1->x.Float(), sg->v1->y.Float(), sg->v2->x.Float(), sg->v2->y.Float(), c0, c1))
        {
            any = true;
            if (c0 < lo) lo = c0;
            if (c1 > hi) hi = c1;
        }
    }
    if (inside || (any && OccRangeOpen(lo, hi)))
    {
        occ_subvis[num] = 1;
        occ_suborder[num] = occ_seq;
        int sidx = (int)(ss->sector - mp->sectors);
        if (sidx >= 0 && sidx < (int)occ_secorder.size() && occ_secorder[sidx] < 0)
            occ_secorder[sidx] = occ_seq;
        occ_seq++;
    }
    else
    {
        return;
    }

    // Solid walls of this subsector now hide what lies behind them.
    for (int i = 0; i < ss->num_segs; i++)
    {
        seg_t *sg = &mp->glsegs[ss->first_seg + i];
        line_t *ld = sg->linedef;
        if (!ld)
            continue;
        bool solid = false;
        float openlo = -1e9f, openhi = 1e9f;
        if (!ld->backsector || !ld->frontsector)
            solid = true;
        else
        {
            sector_t *fs = sg->side ? ld->backsector : ld->frontsector;
            sector_t *bs = sg->side ? ld->frontsector : ld->backsector;
            if (bs->floorheight >= fs->ceilingheight || bs->ceilingheight <= fs->floorheight ||
                bs->ceilingheight <= bs->floorheight)
                solid = true;
            else
            {
                const bool sky = fs->SkyCeiling() && bs->SkyCeiling();
                openlo = std::max(fs->floorheight.Float(), bs->floorheight.Float());
                if (!sky)
                    openhi = std::min(fs->ceilingheight.Float(), bs->ceilingheight.Float());
                if (fs->floorslope || bs->floorslope || fs->ceilingslope || bs->ceilingslope)
                    for (const vertex_t *v : {sg->v1, sg->v2}) // as wide as it is anywhere
                    {
                        openlo = std::min(openlo, std::max(fs->FloorAt(v->x, v->y), bs->FloorAt(v->x, v->y)).Float());
                        if (!sky)
                            openhi = std::max(openhi, std::min(fs->CeilingAt(v->x, v->y), bs->CeilingAt(v->x, v->y)).Float());
                    }
            }
        }
        float x1 = sg->v1->x.Float(), y1 = sg->v1->y.Float(), x2 = sg->v2->x.Float(), y2 = sg->v2->y.Float();
        if ((x2 - x1) * (y - y1) - (y2 - y1) * (x - x1) >= -0.01f)
            continue; // camera not on the front side
        if (solid)
            occ_walls.push_back({x1, y1, x2, y2, 1e9f, -1e9f});
        else if (openlo > -1e8f || openhi < 1e8f)
            occ_walls.push_back({x1, y1, x2, y2, openlo, openhi});
        if (!solid && sg->sidedef && sg->sidedef->midtexture && MaterialFullyOpaque(sg->sidedef->midtexture) &&
            openhi > openlo)
            occ_midwalls.push_back({x1, y1, x2, y2, openlo, openhi}); // opaque middle texture fills the opening
        if (!solid)
            continue;
        float c0 = 0, c1 = 0, segd[4]{};
        if (OccProject(x1, y1, x2, y2, c0, c1, segd))
            OccFill(c0, c1, segd);
    }
}

void OGLRenderer::OccTraverse(int nodenum)
{
    if (occ_uncovered <= 0)
        return;
    if (nodenum & NF_SUBSECTOR)
    {
        int nt = nodenum & ~NF_SUBSECTOR;
        if (curssec == NULL || CheckVis(curssec - mp->subsectors, nt))
            OccSubsector(nt);
        return;
    }
    node_t *node = &mp->nodes[nodenum];
    int side = node->PointOnSide(x, y);
    for (int k = 0; k < 2; k++)
    {
        int sd = k == 0 ? side : side ^ 1;
        int child = node->children[sd];
        if (!OccBBoxOpen(node->bbox[sd]))
            continue;
        if (!(child & NF_SUBSECTOR))
            occ_nodevis[child] = 1;
        OccTraverse(child);
    }
}

void OGLRenderer::RenderBSPNode(int nodenum)
{
    if (batching) // see SpritePlace
    {
        std::vector<int> &at = (nodenum & NF_SUBSECTOR) ? leaf_at : node_at;
        const size_t n = nodenum & ~NF_SUBSECTOR;
        if (n < at.size())
            at[n] = int(masked_polys.size());
    }
    if (occ_on)
    {
        if (nodenum & NF_SUBSECTOR)
        {
            int nt = nodenum & ~NF_SUBSECTOR;
            if (nt < 0 || nt >= (int)occ_subvis.size() || !occ_subvis[nt])
            { dbg_rb_occrej++; return; }
        }
        else if (!occ_nodevis[nodenum])
        { dbg_rb_occrej++; return; }
    }
    // Found a subsector (leaf node)?
    if (nodenum & NF_SUBSECTOR)
    {
        int nt = nodenum & ~NF_SUBSECTOR;
        if (curssec == NULL || CheckVis(curssec - mp->subsectors, nt))
        {
            dbg_rb_drawn++;
            RenderGLSubsector(nt);
            if (batching && nt < (int)leaf_end.size())
                leaf_end[nt] = int(masked_polys.size());
        }
        else dbg_rb_visrej++;
        return;
    }

    // otherwise keep traversing the tree
    // Use original nodes - they work fine for BSP traversal
    node_t *node = &mp->nodes[nodenum];

    // Decide which side the view point is on.
    int side = node->PointOnSide(x, y);

    // OpenGL requires back-to-front drawing for translucency effects to
    // work properly. Thus we first check the back.
    if (BBoxIntersectsFrustum(node->bbox[side ^ 1])) // sort of frustum culling
        RenderBSPNode(node->children[side ^ 1]);
    else dbg_rb_frustrej++;

    // Now we draw the front side.
    RenderBSPNode(node->children[side]);
}

size_t OGLRenderer::SpritePlace(const SpriteQuad &q) const
{
    int at = 0; // what was collected before the walk came to the part of the map the sprite is in
    int n = mp->numnodes - 1;
    while (n >= 0 && !(n & NF_SUBSECTOR))
    {
        if (n >= (int)node_at.size() || node_at[n] < 0)
            return at; // not looked at: out of sight
        at = node_at[n];
        const node_t *node = &mp->nodes[n];
        n = node->children[node->PointOnSide(q.x, q.y)];
    }
    n &= ~NF_SUBSECTOR;
    if (n >= (int)leaf_at.size() || leaf_at[n] < 0)
        return at;
    // The walls of its own subsector face the viewer, so they are behind it; so are water
    // surfaces, unless the viewer is on the other side of them.
    int p = leaf_at[n];
    for (; p < leaf_end[n]; p++)
        if (masked_polys[p].flat && (masked_polys[p].z > q.z) != (masked_polys[p].z > z))
            break;
    return p;
}

/// Draws one single GL subsector polygon that is either a floor or a ceiling.
void OGLRenderer::RenderGlSsecPolygon(
    subsector_t *ss, GLfloat height, Material *mat, bool isFloor, GLfloat xoff, GLfloat yoff, int lightlevel,
    const slope_t *slope)
{
    int loopstart, loopend, loopinc;

    int firstseg = ss->first_seg;
    int segcount = ss->num_segs;

    // GL subsector polygons are clockwise when viewed from above.
    // OpenGL polygons are defined counterclockwise. Thus we need to go
    // "backwards" when drawing the floor.
    if (isFloor)
    {
        loopstart = firstseg + segcount - 1;
        loopend = firstseg - 1;
        loopinc = -1;
    }
    else
    {
        loopstart = firstseg;
        loopend = firstseg + segcount;
        loopinc = 1;
    }

    GLfloat normal[3] = {0, 0, GLfloat(-loopinc)};
    if (slope)
    {
        const float gx = slope->gx / float(1 << 24), gy = slope->gy / float(1 << 24);
        const float up = -loopinc / sqrtf(1 + gx * gx + gy * gy);
        normal[0] = -gx * up;
        normal[1] = -gy * up;
        normal[2] = up;
    }
    safe::Normal3fv(normal);
    mat->GLUse();
    current_material = mat;  // maintain cache coherence with floor/ceiling draws

    // For normal-mapped flats, supply a world-space tangent along +X.
    // The floor normal is (0,0,±1), so T=(1,0,0) gives B=cross(N,T)=(0,±1,0),
    // correctly orienting the normal map red=+X, green=+Y on the floor plane.
    bool flatShaderActive = (mat->shader != NULL);
    if (flatShaderActive)
    {
        shader_attribs_t flat_sa;
        flat_sa.tangent[0] = 1.0f;
        flat_sa.tangent[1] = 0.0f;
        flat_sa.tangent[2] = 0.0f;
        mat->shader->SetAttributes(&flat_sa);
    }

    // Collect vertices first to build a triangle fan
    // For a convex subsector, this should work better than GL_POLYGON
    GLfloat vertices[512 * 3]{}; // Max 512 vertices
    GLfloat texcoords[512 * 2]{};
    int numverts = 0;

    // Collect vertices - always use v1 for all segs (like GZDoom does)
    // Using v1 for floor caused issues - always use consistent vertex
    for (int curseg = loopstart; curseg != loopend; curseg += loopinc)
    {
        // Use glsegs since we're rendering glsubsectors
        seg_t *seg = &mp->glsegs[curseg];
        GLfloat x, y, tx, ty;
        vertex_t *v = seg->v1;  // Always use v1 for consistency
        x = v->x.Float();
        y = v->y.Float();

        tx = (x + xoff) / mat->worldwidth;
        ty = 1.0 - (y - yoff) / mat->worldheight;

        vertices[numverts * 3 + 0] = x;
        vertices[numverts * 3 + 1] = y;
        vertices[numverts * 3 + 2] = slope ? height + slope->At(v->x, v->y).Float() : height;
        texcoords[numverts * 2 + 0] = tx;
        texcoords[numverts * 2 + 1] = ty;
        numverts++;

        //    printf("(%.2f, %.2f)\n", x, y);
    }

    // Base static light for this sector (same for every vertex).
    float base = cv_grstaticlighting.value ? LightLevelToFloat(lightlevel) : 1.0f;
    // In deferred mode all forward dynamic lights are suppressed (they are
    // accumulated in the screen-space pass instead).  LightLevelToFloat returns
    // exactly 0.0 for lightlevel <= 89 due to its aggressive non-linear curve,
    // so sectors with low light levels go pitch-black between frames when no
    // deferred pass runs (framelights empty).  Apply a minimum ambient floor so
    // geometry remains at least faintly visible while deferred lights add on top.
    bool dynActive = cv_grdynamiclighting.value && !framelights.empty();
    dbg_flat_draws++;
    if (dynActive) dbg_flat_dyn++;
    if (flatShaderActive) dbg_flat_shader++;
    // Shaded flat: upload dynamic lights as uniforms, skip CPU per-vertex accum.
    if (flatShaderActive && dynActive)
        SetShaderDynamicLights(mat->shader);
    if (flatShaderActive)
        mat->shader->SetFog(fog_color, fog_start, fog_end);
    if (flatShaderActive && shadowmap.IsReady())
    {
        // Always bind to unit 8 to keep sampler2DShadow on a comparison texture
        safe::ActiveTexture(GL_TEXTURE8);
        safe::BindTexture(GL_TEXTURE_2D, shadowmap.GetDepthTex());
        safe::ActiveTexture(GL_TEXTURE0);
        mat->shader->SetShadow(8, shadow_active ? shadowmap.GetLightVP() : NULL,
                               shadow_active ? 1 : 0);
    }
    else if (flatShaderActive)
    {
        mat->shader->SetShadow(8, NULL, 0);
    }

    // Sector colormap tint (Boom/Hexen per-sector colored lighting).
    // The rgba field is packed as R+(G<<8)+(B<<16)+(alpha<<24) where alpha
    // is 0-25.  We lerp from white (no tint) toward the tint color.
    float cmr = 1.0f, cmg = 1.0f, cmb = 1.0f;
    {
        // A 3D floor's lightlist band overrides the sector colormap (1.x plane light).
        fadetable_t *ec = GLColormap(mp, ss->sector);
        if (ss->sector->lightlist && ss->sector->numlights > 0)
        {
            int li = R_GetPlaneLight(ss->sector, isFloor ? ss->sector->floorheight : ss->sector->ceilingheight, false);
            if (li >= 0 && li < ss->sector->numlights && ss->sector->lightlist[li].extra_colormap)
                ec = ss->sector->lightlist[li].extra_colormap;
        }
        ColormapTint(ec, cmr, cmg, cmb);
    }

    if (batching && (!flatShaderActive || batch_water >= 0) && !r_wireframe && mat->tex.size() <= 1 && numverts >= 3 && numverts <= 512)
    {
        float fr = std::min(base * cmr, 1.0f), fg = std::min(base * cmg, 1.0f), fb = std::min(base * cmb, 1.0f);
        std::vector<BatchVert> pv(numverts);
        for (int i = 0; i < numverts; i++)
            pv[i] = {vertices[i * 3 + 0], vertices[i * 3 + 1], vertices[i * 3 + 2], fr, fg, fb, 1.0f,
                     texcoords[i * 2 + 0], texcoords[i * 2 + 1]};
        batch_liquid = isFloor && batch_water < 0 && !batch_ordered ? PoolNumber(ss, mat) : -1;
        BatchAddPoly(mat, pv.data(), numverts);
        if (dynActive && (slope || (isFloor ? z > height : z < height)))
            DrawDynLightOverlay(vertices, numverts, normal[0], normal[1], normal[2], false);
        batch_liquid = -1;
        return;
    }

    // Draw as triangle fan or wireframe for debugging
    if (r_wireframe)
    {
        safe::Disable(GL_TEXTURE_2D);
        safe::Color4f(1.0f, 1.0f, 0.0f, 1.0f); // Yellow wireframe
        safe::Begin(GL_LINES);
        for (int i = 0; i < numverts; i++)
        {
            safe::Vertex3f(vertices[0], vertices[1], vertices[2]);
            safe::Vertex3f(vertices[i * 3 + 0], vertices[i * 3 + 1], vertices[i * 3 + 2]);
            if (i < numverts - 1)
            {
                safe::Vertex3f(vertices[i * 3 + 0], vertices[i * 3 + 1], vertices[i * 3 + 2]);
                safe::Vertex3f(vertices[(i + 1) * 3 + 0], vertices[(i + 1) * 3 + 1], vertices[(i + 1) * 3 + 2]);
            }
        }
        safe::End();
        safe::Enable(GL_TEXTURE_2D);
        safe::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    }
    else
    {
        // Per-vertex lighting: GL_SMOOTH interpolates between vertices so dynamic
        // lights fade smoothly across face boundaries instead of snapping.
        safe::Begin(GL_POLYGON);
        for (int i = 0; i < numverts; i++)
        {
            float vx = vertices[i * 3 + 0];
            float vy = vertices[i * 3 + 1];
            float fr = base * cmr, fg = base * cmg, fb = base * cmb;
            if (fr > 1.0f) fr = 1.0f;
            if (fg > 1.0f) fg = 1.0f;
            if (fb > 1.0f) fb = 1.0f;
            safe::Color4f(fr, fg, fb, 1.0f);
            safe::TexCoord2f(texcoords[i * 2 + 0], texcoords[i * 2 + 1]);
            safe::Vertex3f(vx, vy, vertices[i * 3 + 2]);
        }
        safe::End();
        safe::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
        // 1.x only draws (and lights) a floor/ceiling seen from its visible side.
        if (dynActive && !flatShaderActive && (slope || (isFloor ? z > height : z < height)))
        {
            // Floors face up, ceilings face down.
            DrawDynLightOverlay(vertices, numverts, normal[0], normal[1], normal[2], false);
        }
    }

#if 0
  {
    // draw subsector boundaries (for debugging)
    safe::Disable(GL_TEXTURE_2D);

    float c = 0.2+fabs(cos(mp->maptic / 35.0f));
    safe::Color4f(0.7, 0.7, 1.0, c);
    safe::Begin(GL_LINE_LOOP);
    for (int curseg = loopstart; curseg != loopend; curseg += loopinc)
      {
	vertex_t *v = mp->segs[curseg].v1;
	safe::Vertex3f(v->x.Float(), v->y.Float(), height);
      }
    safe::End();

    safe::Color3f(0.8, 0.0, 0.0);
    safe::Begin(GL_POINTS);
    for (int curseg = loopstart; curseg != loopend; curseg += loopinc)
      {
	vertex_t *v = mp->segs[curseg].v1;
	safe::Vertex3f(v->x.Float(), v->y.Float(), height);
      }
    safe::End();

    safe::Enable(GL_TEXTURE_2D);
    safe::Color4f(1.0, 1.0, 1.0, 1.0);
  }
#endif
}

// Draw the floor and ceiling of a single GL subsector. The rendering
// order is flats->wall segs->items, so there is no occlusion. In the
// future render also 3D floors.
void OGLRenderer::RenderGLSubsector(int num)
{
    int curseg;

    ffloor_t *ff = NULL;
    Material *fmat;
    if (num < 0 || num >= mp->numglsubsectors)
        return;

    cur_sub_order = (occ_on && num < (int)occ_suborder.size()) ? occ_suborder[num] : -1;

    // Use GL subsectors for floor/ceiling
    subsector_t *ss = &mp->glsubsectors[num];
    int firstseg = ss->first_seg;
    int segcount = ss->num_segs;
    sector_t *s = ss->sector;

    // Skip degenerate subsectors
    if (!s || segcount <= 0)
        return;

    // Distance fog, 1.x parity: one global exponential fog (GL_EXP) whose
    // density comes from gr_fogdensity (density * 1200 / 500e6, i.e. 0.00024 at the
    // default 100) and whose colour is gr_fogcolor (black by default).  It does
    // not depend on the sector light level.  A sector extra_colormap fade tint,
    // when significant, still overrides the colour (Doom 64-style coloured fade).
    // The shader path receives the exponential density as a negative fog start.
    if (cv_grfog.value || waters.Under())
    {
        unsigned hexcolor = 0;
        sscanf(cv_grfogcolor.str, "%x", &hexcolor);
        water_color_t c;
        c.r = ((hexcolor >> 16) & 0xFF) / 255.0f;
        c.g = ((hexcolor >> 8) & 0xFF) / 255.0f;
        c.b = (hexcolor & 0xFF) / 255.0f;
        if (waters.Under())
            c = waters.EyeDepth(); // everything fades into the water
        GLfloat fogColor[4] = {c.r, c.g, c.b, 1.0f};
        if (!waters.Under())
        {
            fadetable_t *ec = GLColormap(mp, s);
            if (ec && ec->rgba != 0)
            {
                float ta = ((ec->rgba >> 24) & 0xff) / 25.0f;
                if (ta > 0.3f)  // only apply fog tint if tint alpha is significant
                {
                    fogColor[0] = ((ec->rgba      ) & 0xff) / 255.0f;
                    fogColor[1] = ((ec->rgba >> 8 ) & 0xff) / 255.0f;
                    fogColor[2] = ((ec->rgba >> 16) & 0xff) / 255.0f;
                }
            }
        }
        const float density = waters.Under() ? WATER_DENSITY : cv_grfogdensity.value * 1200.0f / (500.0f * 1000000.0f);

        // Cache: only touch GL state when something changed.
        if (last_fog_enabled == GL_FALSE || last_fog_start != -density ||
            fog_color[0] != fogColor[0] || fog_color[1] != fogColor[1] ||
            fog_color[2] != fogColor[2])
        {
            safe::Enable(GL_FOG);
            safe::Fogi(GL_FOG_MODE, GL_EXP);
            safe::Fogfv(GL_FOG_COLOR, fogColor);
            safe::Fogf(GL_FOG_DENSITY, density);
            last_fog_enabled = GL_TRUE;
            last_fog_start = -density;
            last_fog_end = 0.0f;
        }
        fog_color[0] = fogColor[0];
        fog_color[1] = fogColor[1];
        fog_color[2] = fogColor[2];
        fog_start = -density;
        fog_end   = 0.0f;
    }
    else
    {
        if (last_fog_enabled == GL_TRUE)
        {
            safe::Disable(GL_FOG);
            last_fog_enabled = GL_FALSE;
        }
        fog_start = fog_end = 0.0f;  // disable in-shader fog too
    }

    // 3D floors cast light/shadow onto the planes and walls they cover (1.x lightlist).
    // Boom/Legacy floor/ceiling light transfer (floorlightsec): light comes from another sector.
    int ceil_light = s->ceilinglightsec == -1 ? s->lightlevel : mp->sectors[s->ceilinglightsec].lightlevel;
    int floor_light = s->floorlightsec == -1 ? s->lightlevel : mp->sectors[s->floorlightsec].lightlevel;
    if (s->ffloors)
    {
        if (s->moved || !s->lightlist)
        {
            s->numlights = 0;
            R.R_Prep3DFloors(s);
            s->moved = false;
        }
        if (s->lightlist && s->numlights > 0)
        {
            short *fl = s->lightlist[R_GetPlaneLight(s, s->floorheight, false)].lightlevel;
            short *cl = s->lightlist[R_GetPlaneLight(s, s->ceilingheight, false)].lightlevel;
            if (fl && s->floorlightsec == -1) floor_light = *fl;
            if (cl && s->ceilinglightsec == -1) ceil_light = *cl;
        }
    }

    // Draw ceiling texture, skip sky flats.
    DbgTimer *_tf = new DbgTimer(dbg_t_flat);
    fmat = s->ceilingpic;
    if (s->stack >= 0 && !in_stack)
    {
        const vertex_t *v = mp->glsegs[firstseg].v1;
        const float dist = hypotf(v->x.Float() - x, v->y.Float() - y);
        if (stack_seen < 0 || dist < stack_seen_dist)
        {
            stack_seen = s->stack;
            stack_seen_dist = dist;
        }
    }
    if (fmat && !s->SkyCeiling() && !StackOpen(s))
        RenderGlSsecPolygon(ss,
                            s->ceilingheight.Float(),
                            fmat,
                            false,
                            s->ceiling_xoffs.Float(),
                            s->ceiling_yoffs.Float(),
                            ceil_light,
                            s->ceilingslope);

    // Then the floor.
    fmat = s->floorpic;
    if (fmat && !s->SkyFloor() && !(in_stack && s->stack_floor))
        RenderGlSsecPolygon(
            ss, s->floorheight.Float(), fmat, true, s->floor_xoffs.Float(), s->floor_yoffs.Float(), floor_light,
            s->floorslope);

    delete _tf;
    // Draw the walls of this subsector.
    {
        DbgTimer _tw(dbg_t_wall);
        for (curseg = firstseg; curseg < firstseg + segcount; curseg++)
            RenderGLSeg(curseg);
        RenderPolyobjs(num);
    }
    DbgTimer _tff(dbg_t_ff);

    // A quick hack: draw 3D floors here. To do it Right, they (and
    // things in this subsector) need to be depth-sorted.
    // A 3D floor is invisible when another opaque one in the same sector spans at least its height
    // range (same plan extents): all its planes and edges lie behind the other's.  Stacked lava
    // layers (Phobiata) are drawn that way.  Skipped when the viewer is inside the covering floor.
    static const bool noFFCull = getenv("DOOMLEGACY_NOFFCULL") != nullptr;
    auto ffOpaqueSolid = [&](const ffloor_t *f) -> bool {
        if (f->flags & (FF_TRANSLUCENT | FF_SWIMMABLE | FF_FOG))
            return false;
        if (!f->master || !f->master->sideptr[0])
            return false;
        Material *mt = f->master->sideptr[0]->midtexture;
        if (!mt || mt->Masked())
            return false;
        return true;
    };
    for (ff = s->ffloors; ff; ff = ff->next)
    {
        if (!noFFCull)
        {
            bool covered = false;
            const float bt = ff->topheight->Float(), bb = ff->bottomheight->Float();
            for (ffloor_t *o = s->ffloors; o && !covered; o = o->next)
            {
                if (o == ff || !ffOpaqueSolid(o))
                    continue;
                const float ot = o->topheight->Float(), ob = o->bottomheight->Float();
                if (ot >= bt && ob <= bb && (ot > bt || ob < bb || o < ff) && !(z > ob && z < ot))
                    covered = true;
            }
            if (covered)
                continue;
        }
        // Translucent / water / fog 3D floors blend with what is already drawn, so they
        // are collected in draw order (with their light overlays) and drawn after the
        // opaque batches.
        struct BatchOrdered
        {
            OGLRenderer *o;
            ~BatchOrdered() { o->batch_ordered = false; o->batch_water = -1; }
        } _ordered = {this};
        batch_water = batching && (ff->flags & FF_SWIMMABLE) ? WaterNumber(ff) : -1;
        batch_ordered = batching && (ff->flags & (FF_TRANSLUCENT | FF_SWIMMABLE | FF_FOG)) != 0;

        GLfloat textop, texbottom, texleft, texright;
        // legacy_one draws a 3D floor's planes only when its flags ask for them (outer/inner planes).
        // Phobiata's stacked lava has height-only layers (flags just EXISTS|CUTSPRITES) above the
        // visible lava; drawing those anyway raised a dark shelf over the lava and the wall base.
        if (ff->flags & FF_RENDERPLANES)
        {
            fmat = *ff->toppic;
            RenderGlSsecPolygon(ss, ff->topheight->Float(), fmat, true, 0, 0, s->lightlevel);
            // the surface of water, seen by somebody who swims below it
            if ((ff->flags & FF_BOTHPLANES) && z < ff->topheight->Float())
                RenderGlSsecPolygon(ss, ff->topheight->Float(), fmat, false, 0, 0, s->lightlevel);
            fmat = *ff->bottompic;
            RenderGlSsecPolygon(ss, ff->bottomheight->Float(), fmat, false, 0, 0, s->lightlevel);
        }

        // Draw "edges" of 3D floor.

        // Sanity check.
        line_t *mline = ff->master;
        if (mline == NULL)
            continue;
        side_t *mside = mline->sideptr[0];
        if (mside == NULL)
            continue;
        fmat = mside->midtexture;
        if (fmat == NULL)
            continue;

        // Calculate texture offsets. (They are the same for every edge.)
        GLfloat fsheight =
            mside->sector->ceilingheight.Float() - mside->sector->floorheight.Float();
        if (mline->flags & ML_DONTPEGBOTTOM)
        {
            texbottom = mside->rowoffset.Float();
            textop = texbottom - fsheight;
        }
        else
        {
            textop = mside->rowoffset.Float();
            texbottom = textop + fsheight;
        }
        texleft = mside->textureoffset.Float();

        for (curseg = firstseg; curseg < firstseg + segcount; curseg++)
        {

            fixed_t nx, ny;
            seg_t *s = &(mp->segs[curseg]);
            // legacy_one (HWR_ProcessSeg) draws the outer sides of a 3D floor only on a two-sided seg
            // between sectors with different tags, and only where the 3D floor overlaps the opening
            // between the two sectors.  Stacked Phobiata lava layers would otherwise show their edges
            // as stepped ledges inside the lava.
            if (!s->linedef || !s->backsector || !(ff->flags & FF_RENDERSIDES) || !(ff->flags & FF_EXISTS))
                continue;
            if (s->frontsector->tag == s->backsector->tag)
                continue;
            // Where the sector behind the seg has the same 3D floor it goes on, and has no side here (as
            // in software and 1.x).  Nor has water where more water as high meets it, whose control
            // sector is another.  Drawn anyway, walls of water stood around whoever swam in it.
            const sector_t *behind = s->frontsector == ss->sector ? s->backsector : s->frontsector;
            bool goes_on = false;
            for (const ffloor_t *o = behind->ffloors; o && !goes_on; o = o->next)
                goes_on = o->master == ff->master ||
                          ((o->flags & ff->flags & FF_SWIMMABLE) && *o->topheight == *ff->topheight &&
                           (*o->bottomheight <= *ff->bottomheight || o->bottomheight->Float() <= behind->floorheight.Float()));
            if (goes_on)
                continue;
            const float highcut = std::min(s->frontsector->ceilingheight.Float(), s->backsector->ceilingheight.Float());
            const float lowcut = std::max(s->frontsector->floorheight.Float(), s->backsector->floorheight.Float());
            const float fftop = mside->sector->ceilingheight.Float(), ffbot = mside->sector->floorheight.Float();
            if (fftop < lowcut || ffbot > highcut)
                continue;
            const float qtop = std::min(fftop, highcut), qbot = std::max(ffbot, lowcut);
            const float ttop = textop + (fftop - qtop), tbot = ttop + (qtop - qbot);
            texright = texleft + s->length;
            vertex_t *v1 = s->v1;
            vertex_t *v2 = s->v2;

            // Surface normal points to the opposite direction than if we
            // were drawing a wall, so swap endpoints (and texcoords!)
            DrawSingleQuad(fmat,
                           v2,
                           v1,
                           qbot,
                           qtop,
                           texright / fmat->worldwidth,
                           texleft / fmat->worldwidth,
                           ttop / fmat->worldheight,
                           tbot / fmat->worldheight,
                           SectorLightAt(ss->sector, 0.5f * (mside->sector->floorheight.Float() + mside->sector->ceilingheight.Float()),
                                         mside->sector->lightlevel)); // 1.x: face lit by the light list region it lies in
        }
    }

}

/// Calculates the necessary numbers to render upper, middle, and
/// lower wall segments. Any quad whose Material pointer is not NULL
/// after this function is to be rendered.

void OGLRenderer::GetSegQuads(seg_t *s, sector_t *at, quad &u, quad &m, quad &l) const
{
    side_t *lsd;  // Local sidedef.
    side_t *rsd;  // Remote sidedef.
    sector_t *ls; // Local sector.
    sector_t *rs; // Remote sector.

    GLfloat rs_floor, rs_ceil, ls_floor, ls_ceil; // Floor and ceiling heights.
    GLfloat textop, texbottom, texleft, texright;
    GLfloat utexhei = 0, ltexhei = 0;
    GLfloat ls_height, tex_yoff;
    Material *uppertex, *middletex, *lowertex;

    u.m = m.m = l.m = NULL;

    const int num = int(s - mp->segs); // for the messages below
    line_t *ld = s->linedef;

    // Minisegs don't have wall textures so no point in drawing them.
    if (ld == NULL)
        return;

    if (ld->v1->x.Float() == 704 && ld->v1->y.Float() == -3552)
        utexhei = 0;

    // Mark this linedef as visited so it gets drawn on the automap.
    ld->flags |= ML_MAPPED;

    u.v1 = m.v1 = l.v1 = s->v1;
    u.v2 = m.v2 = l.v2 = s->v2;
    // Default: no colormap tint
    u.cmr = u.cmg = u.cmb = 1.0f;
    m.cmr = m.cmg = m.cmb = 1.0f;
    l.cmr = l.cmg = l.cmb = 1.0f;

    if (s->side == 0)
    {
        lsd = ld->sideptr[0];
        rsd = ld->sideptr[1];
    }
    else
    {
        lsd = ld->sideptr[1];
        rsd = ld->sideptr[0];
    }

    // This should never happen, but we are paranoid.
    if (lsd == NULL)
        return;

    ls = at ? at : lsd->sector;
    ls_floor = ls->floorheight.Float();
    ls_ceil = ls->ceilingheight.Float();
    ls_height = ls_ceil - ls_floor;

    // Compute colormap tint from front sector's extra_colormap.
    {
        ColormapTint(GLColormap(mp, ls), u.cmr, u.cmg, u.cmb);
        m.cmr = l.cmr = u.cmr;
        m.cmg = l.cmg = u.cmg;
        m.cmb = l.cmb = u.cmb;
    }

    // Store front sector lightlevel for wall lighting
    int ls_lightlevel = ls->lightlevel;

    // Wall orientation light, as Legacy 1.x (HWR_ProcessSeg): exactly horizontal walls
    // are 16 darker, exactly vertical walls 16 brighter, others unchanged.
    {
        int lightdelta = 0;
        if (s->v1->y == s->v2->y)
            lightdelta = -16;
        else if (s->v1->x == s->v2->x)
            lightdelta = +16;
        int adjusted = ls_lightlevel + lightdelta;
        ls_lightlevel = adjusted < 0 ? 0 : adjusted > 255 ? 255 : adjusted;
    }

    u.lightlevel = m.lightlevel = l.lightlevel = ls_lightlevel;

    if (rsd)
    {
        rs = at ? at : rsd->sector;
        rs_floor = rs->floorheight.Float();
        rs_ceil = rs->ceilingheight.Float();
        utexhei = ls_ceil - rs_ceil;
        ltexhei = rs_floor - ls_floor;
    }
    else
    {
        rs = NULL;
        rs_floor = 0.0;
        rs_ceil = 0.0;
    }

    tex_yoff = lsd->rowoffset.Float();
    uppertex = lsd->toptexture;
    middletex = lsd->midtexture;
    lowertex = lsd->bottomtexture;

    // Texture X offsets.
    // Use the wall's actual length in world units for texture mapping.
    // This is the correct width - the seg length is the physical wall width.
    texleft = lsd->textureoffset.Float() + s->offset.Float();
    texright = texleft + s->length;

    // Debug output - show yscale values to diagnose vertical stretching
    // ONLY prints for middle textures to keep output manageable
    if (middletex && cv_grdebugwall.value > 0 && s_ogl_frame % 300 == 0)
    {
        CONS_Printf("=== YDEBUG seg=%d mid: w=%.0f h=%.0f xs=%.3f ys=%.3f ===\n",
            num, middletex->worldwidth, middletex->worldheight,
            middletex->tex[0].xscale, middletex->tex[0].yscale);
    }

    // Debug for upper/lower textures vertical coords
    if (cv_grdebugwall.value > 0 && s_ogl_frame % 600 == 0)
    {
        if (uppertex)
        {
            utexhei = rs_ceil < ls_ceil ? ls_ceil - rs_ceil : 0;
            if (ld->flags & ML_DONTPEGTOP)
                texbottom = tex_yoff, textop = texbottom - utexhei;
            else
                texbottom = tex_yoff, textop = texbottom - utexhei;
            CONS_Printf("=== UPPER seg=%d utexhei=%.2f tex_yoff=%.2f top=%.2f bot=%.2f wh=%.2f uv_t=%.4f uv_b=%.4f ===\n",
                num, utexhei, tex_yoff, textop, texbottom, uppertex->worldheight,
                textop / uppertex->worldheight, texbottom / uppertex->worldheight);
        }
        if (lowertex)
        {
            ltexhei = rs_floor > ls_floor ? rs_floor - ls_floor : 0;
            if (ld->flags & ML_DONTPEGBOTTOM)
                texbottom = tex_yoff + ls_height - lowertex->worldheight, textop = texbottom - ltexhei;
            else
                textop = tex_yoff, texbottom = textop + ltexhei;
            CONS_Printf("=== LOWER seg=%d ltexhei=%.2f tex_yoff=%.2f top=%.2f bot=%.2f wh=%.2f uv_t=%.4f uv_b=%.4f ===\n",
                num, ltexhei, tex_yoff, textop, texbottom, lowertex->worldheight,
                textop / lowertex->worldheight, texbottom / lowertex->worldheight);
        }
    }

    // Ready to draw textures.
    if (rs != NULL)
    {
        // Upper texture.
        if (rs_ceil < ls_ceil && uppertex)
        {
            if (ld->flags & ML_DONTPEGTOP)
            {
                textop = tex_yoff;
                texbottom = textop + utexhei;
            }
            else
            {
                texbottom = tex_yoff;
                textop = texbottom - utexhei;
            }

            // If the front and back ceilings are sky, do not draw this
            // upper texture.
            if (!ls->SkyCeiling() || !rs->SkyCeiling())
            {
                u.m = uppertex;
                u.bottom = rs_ceil;
                u.top = ls_ceil;
                u.t.l = texleft / uppertex->worldwidth;
                u.t.r = texright / uppertex->worldwidth;
                u.t.t = textop / uppertex->worldheight;
                u.t.b = texbottom / uppertex->worldheight;
                u.lightlevel = ls_lightlevel;
            }
        }

        if (rs_floor > ls_floor && lowertex)
        {
            // Lower textures are a major PITA.
            if (ld->flags & ML_DONTPEGBOTTOM)
            {
                texbottom = tex_yoff + ls_height - lowertex->worldheight;
                textop = texbottom - ltexhei;
            }
            else
            {
                textop = tex_yoff;
                texbottom = textop + ltexhei;
            }
            l.m = lowertex;
            l.bottom = ls_floor;
            l.top = rs_floor;
            l.t.l = texleft / lowertex->worldwidth;
            l.t.r = texright / lowertex->worldwidth;
            l.t.t = textop / lowertex->worldheight;
            l.t.b = texbottom / lowertex->worldheight;
            l.lightlevel = ls_lightlevel;
        }

        // Double sided middle textures do not repeat, so we need some
        // trickery.
        if (middletex != 0 && ls_floor < rs_ceil && ls_ceil > rs_floor)
        {
            // Same placement as Legacy 1.x HWR_ProcessSeg: the texture is pegged to the
            // open area, shifted by the sidedef row offset, then clipped to it unless
            // the two sectors share that plane height.
            GLfloat th = middletex->worldheight;
            GLfloat opentop = ls_ceil < rs_ceil ? ls_ceil : rs_ceil;
            GLfloat openbottom = ls_floor > rs_floor ? ls_floor : rs_floor;
            GLfloat polytop, polybottom;
            if (ld->flags & ML_DONTPEGBOTTOM)
            {
                polybottom = openbottom + tex_yoff;
                polytop = polybottom + th;
            }
            else
            {
                polytop = opentop + tex_yoff;
                polybottom = polytop - th;
            }
            GLfloat top = (ls_ceil == rs_ceil) ? polytop : (polytop < opentop ? polytop : opentop);
            GLfloat bottom = (ls_floor == rs_floor) ? polybottom : (polybottom > openbottom ? polybottom : openbottom);
            if (top > bottom)
            {
                m.m = middletex;
                m.bottom = bottom;
                m.top = top;
                m.t.l = texleft / middletex->worldwidth;
                m.t.r = texright / middletex->worldwidth;
                m.t.t = (polytop - top) / th;
                m.t.b = (polytop - bottom) / th;
                m.lightlevel = ls_lightlevel;
            }
        }
    }
    else if (middletex)
    {
        // Single sided middle texture.
        if (ld->flags & ML_DONTPEGBOTTOM)
        {
            texbottom = tex_yoff;
            textop = texbottom - ls_height;
        }
        else
        {
            textop = tex_yoff;
            texbottom = textop + ls_height;
        }
        m.m = middletex;
        m.bottom = ls_floor;
        m.top = ls_ceil;
        m.t.l = texleft / middletex->worldwidth;
        m.t.r = texright / middletex->worldwidth;
        m.t.t = textop / middletex->worldheight;
        m.t.b = texbottom / middletex->worldheight;
        m.lightlevel = ls_lightlevel;
    }
}

/// Renders one single GL seg. Minisegs and invalid parameters are
/// silently ignored.
void OGLRenderer::RenderGLSeg(int num)
{
    if (num >= 0 && num < mp->numsegs)
        RenderGLSeg(&mp->segs[num]);
}

void OGLRenderer::RenderPolyobjs(int ssec)
{
    for (int i = 0; i < mp->NumPolyobjs && i < int(polyobj_drawn.size()); i++)
    {
        polyobj_t &p = mp->polyobjs[i];
        if (polyobj_drawn[i] || p.bad || !p.segs)
            continue;
        // The link is one polyobj to a subsector, and a door may be in view when its middle is not:
        // what no subsector has drawn comes at the end.
        subsector_t *in = p.subsector ? p.subsector : mp->GetSubsector(p.center.x, p.center.y);
        if (!in || (ssec >= 0 && in - mp->subsectors != ssec))
            continue;
        polyobj_drawn[i] = true;
        for (size_t k = 0; k < p.lines.size(); k++)
            RenderGLSeg(&p.segs[k], in->sector); // as high and as bright as where it stands
    }
}

void OGLRenderer::RenderGLSeg(seg_t *s, sector_t *at)
{

    quad u, m, l;

    GetSegQuads(s, at, u, m, l);

    if (!at && s->linedef && s->frontsector &&
        (s->frontsector->floorslope || s->frontsector->ceilingslope ||
         (s->backsector && (s->backsector->floorslope || s->backsector->ceilingslope))))
    {
        SlopeSegQuads(s, u, m, l);
        for (const quad *q : {&u, &m, &l})
            if (q->m)
                DrawSingleQuad(q);
        return;
    }

    // Split each quad along the sector's 3D floor light list (as 1.x does), so
    // the parts of a wall above/below/inside a 3D floor get that floor's light.
    sector_t *fs = at ? at : s->frontsector;
    auto draw = [&](const quad &q)
    {
        batch_liquid = FallNumber(q.m, q.bottom, q.top, fs);
        if (!fs || !fs->ffloors || !fs->lightlist || fs->numlights < 1 || q.top <= q.bottom)
        {
            DrawSingleQuad(&q);
            return;
        }
        std::vector<float> cuts;
        cuts.push_back(q.top);
        for (int i = 1; i < fs->numlights; i++)
        {
            float h = fs->lightlist[i].height.Float();
            if (h < q.top && h > q.bottom)
                cuts.push_back(h);
        }
        cuts.push_back(q.bottom);
        std::sort(cuts.begin(), cuts.end(), std::greater<float>());
        float span = q.top - q.bottom;
        for (size_t k = 0; k + 1 < cuts.size(); k++)
        {
            quad piece = q;
            piece.top = cuts[k];
            piece.bottom = cuts[k + 1];
            if (piece.top <= piece.bottom)
                continue;
            piece.t.t = q.t.t + (q.top - piece.top) / span * (q.t.b - q.t.t);
            piece.t.b = q.t.t + (q.top - piece.bottom) / span * (q.t.b - q.t.t);
            // Light in effect for this piece (mirrors R_GetPlaneLight on its middle).
            float mid = 0.5f * (piece.top + piece.bottom);
            int idx = fs->numlights - 1;
            for (int i = 1; i < fs->numlights; i++)
                if (fs->lightlist[i].height.Float() <= mid)
                {
                    idx = i - 1;
                    break;
                }
            if (fs->lightlist[idx].lightlevel)
            {
                // 1.x HWR_SplitWall: no orientation offset for walls lit from a lightlist
                piece.lightlevel = *fs->lightlist[idx].lightlevel;
            }
            // The band's colormap is the 3D floor that casts it, not the front sector.
            ColormapTint(fs->lightlist[idx].extra_colormap, piece.cmr, piece.cmg, piece.cmb);
            DrawSingleQuad(&piece);
        }
    };
    if (u.m)
        draw(u);
    if (m.m)
        draw(m);
    if (l.m)
        draw(l);
    batch_liquid = -1;
}

/// Fits the quads of a seg to sectors with slopes.  A wall gets heights of its own at each end; its texture stays
/// where the heights of the sectors put it.  A see-through texture in the middle is left as it is.
void OGLRenderer::SlopeSegQuads(const seg_t *s, quad &u, quad &m, quad &l) const
{
    const line_t *ld = s->linedef;
    const side_t *side = ld->sideptr[s->side];
    const sector_t *fs = s->frontsector, *bs = ld->sideptr[1] ? s->backsector : NULL;
    if (!side)
        return;
    const vertex_t *end[2] = {s->v1, s->v2};
    float ff[2]{}, fc[2]{}, bf[2]{}, bc[2]{};
    for (int i = 0; i < 2; i++)
    {
        ff[i] = fs->FloorAt(end[i]->x, end[i]->y).Float();
        fc[i] = fs->CeilingAt(end[i]->x, end[i]->y).Float();
        bf[i] = bs ? bs->FloorAt(end[i]->x, end[i]->y).Float() : 0;
        bc[i] = bs ? bs->CeilingAt(end[i]->x, end[i]->y).Float() : 0;
    }
    const float yoff = side->rowoffset.Float(), left = side->textureoffset.Float() + s->offset.Float();
    // zero: the height at which the texture begins
    auto fit = [&](quad &q, Material *mat, const float *lo, const float *hi, float zero)
    {
        q.m = NULL;
        if (!mat || (hi[0] <= lo[0] && hi[1] <= lo[1]))
            return;
        q.m = mat;
        q.t.l = left / mat->worldwidth;
        q.t.r = (left + s->length) / mat->worldwidth;
        q.bottom = lo[0];
        q.top = std::max(lo[0], hi[0]);
        q.t.t = (zero - q.top) / mat->worldheight;
        q.t.b = (zero - q.bottom) / mat->worldheight;
        q.bottom2 = lo[1] - q.bottom;
        q.top2 = std::max(lo[1], hi[1]) - q.top;
    };
    const float floor = fs->floorheight.Float(), ceiling = fs->ceilingheight.Float();
    if (!bs)
    {
        fit(m, side->midtexture, ff, fc, yoff + (ld->flags & ML_DONTPEGBOTTOM ? floor : ceiling));
        return;
    }
    if (fs->SkyCeiling() && bs->SkyCeiling())
        u.m = NULL;
    else
        fit(u, side->toptexture || bs->ceilingheight < fs->ceilingheight ? side->toptexture : fs->ceilingpic, bc, fc, yoff + (ld->flags & ML_DONTPEGTOP ? ceiling : bs->ceilingheight.Float()));
    // where two slopes do not quite meet there is no texture for the gap
    Material *low = side->bottomtexture || bs->floorheight > fs->floorheight ? side->bottomtexture : fs->floorpic;
    fit(l, low, ff, bf, yoff + (low && ld->flags & ML_DONTPEGBOTTOM ? ceiling - low->worldheight : bs->floorheight.Float()));
}

void OGLRenderer::DrawSingleQuad(const quad *q) const
{
    if (q->bottom2 || q->top2)
    {
        // the two ends differ: the texture goes with the height
        const float per = q->top > q->bottom ? (q->t.b - q->t.t) / (q->top - q->bottom) : 1 / q->m->worldheight;
        const float ends[4] = {q->bottom2, q->top2, -q->bottom2 * per, -q->top2 * per};
        DrawSingleQuad(q->m, q->v1, q->v2, q->bottom, q->top, q->t.l, q->t.r, q->t.t, q->t.b, q->lightlevel,
                       q->cmr, q->cmg, q->cmb, ends);
        return;
    }
    DrawSingleQuad(q->m, q->v1, q->v2, q->bottom, q->top, q->t.l, q->t.r, q->t.t, q->t.b, q->lightlevel,
                   q->cmr, q->cmg, q->cmb);
}

/// Draw a single textured wall segment.
void OGLRenderer::DrawSingleQuad(Material *m,
                                 vertex_t *v1,
                                 vertex_t *v2,
                                 GLfloat lower,
                                 GLfloat upper,
                                 GLfloat texleft,
                                 GLfloat texright,
                                 GLfloat textop,
                                 GLfloat texbottom,
                                 int lightlevel,
                                 float cmr,
                                 float cmg,
                                 float cmb,
                                 const float *ends) const
{
    // the second end, if it is not as the first
    const GLfloat lower2 = ends ? lower + ends[0] : lower, upper2 = ends ? upper + ends[1] : upper;
    const GLfloat texbottom2 = ends ? texbottom + ends[2] : texbottom, textop2 = ends ? textop + ends[3] : textop;

    // Track wall quad count for profiling.
    frame_wall_quads++;

    if (batching && !m->shader && m->tex.size() <= 1)
    {
        float bs = cv_grstaticlighting.value ? LightLevelToFloat(lightlevel) : 1.0f;
        float br = std::min(bs * cmr, 1.0f), bg = std::min(bs * cmg, 1.0f), bb = std::min(bs * cmb, 1.0f);
        float x1 = v1->x.Float(), y1 = v1->y.Float(), x2 = v2->x.Float(), y2 = v2->y.Float();
        const BatchVert q[4] = {{x1, y1, lower, br, bg, bb, 1.0f, texleft, texbottom},
                                {x2, y2, lower2, br, bg, bb, 1.0f, texright, texbottom2},
                                {x2, y2, upper2, br, bg, bb, 1.0f, texright, textop2},
                                {x1, y1, upper, br, bg, bb, 1.0f, texleft, textop}};
        const bool mskd = SeeThroughWall(m);
        BatchAddPoly(m, q, 4, mskd);
        if (cv_grdynamiclighting.value && !framelights.empty() && !mskd)
        {
            const float wv[12] = {x1, y1, lower, x2, y2, lower2, x2, y2, upper2, x1, y1, upper};
            DrawDynLightOverlay(wv, 4, y2 - y1, -(x2 - x1), 0.0f, true);
        }
        return;
    }
    // Transparent texels (railings, grates, signs) must not write depth, or they hide sprites
    // and coronas behind them.  Earlier passes leave the alpha test disabled, so set it here.
    safe::Enable(GL_ALPHA_TEST);
    safe::AlphaFunc(GL_GREATER, 0.02f);

    // Enable blending for textures that have transparency (alpha channel).
    // This is needed for wall textures that contain transparent pixels.
    safe::Enable(GL_BLEND);
    safe::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Texture bind caching: skip redundant GLUse() when material hasn't changed.
    if (m != current_material)
    {
        m->GLUse();
        current_material = m;
        frame_texture_binds++;
    }

    shader_attribs_t sa;
    sa.tangent[0] = (v2->x - v1->x).Float();
    sa.tangent[1] = (v2->y - v1->y).Float();
    sa.tangent[2] = 0;

    safe::Normal3f(sa.tangent[1], -sa.tangent[0], 0.0);

    if (m->shader)
        m->shader->SetAttributes(&sa);

    // Per-vertex lighting so dynamic lights blend smoothly at face boundaries.
    float base = cv_grstaticlighting.value ? LightLevelToFloat(lightlevel) : 1.0f;
    bool dynActive = cv_grdynamiclighting.value && !framelights.empty();
    // When a GLSL shader is active the dynamic lights are passed as uniforms
    // (per-pixel, normal-map aware).  Skip CPU vertex-color accumulation for
    // those surfaces so lights are not double-counted.
    bool shaderActive = (m->shader != NULL);
    if (shaderActive && dynActive)
        SetShaderDynamicLights(m->shader);
    if (shaderActive)
        m->shader->SetFog(fog_color, fog_start, fog_end);
    if (shaderActive && shadowmap.IsReady())
    {
        // Always bind shadow map depth texture to unit 8 so that the
        // sampler2DShadow uniform always refers to a depth-comparison
        // texture.  Binding a non-comparison texture to the same unit as
        // a sampler2DShadow is undefined behaviour and crashes some
        // Windows drivers even when the shadow branch is not taken.
        safe::ActiveTexture(GL_TEXTURE8);
        safe::BindTexture(GL_TEXTURE_2D, shadowmap.GetDepthTex());
        safe::ActiveTexture(GL_TEXTURE0);
        m->shader->SetShadow(8, shadow_active ? shadowmap.GetLightVP() : NULL,
                             shadow_active ? 1 : 0);
    }
    else if (shaderActive)
    {
        m->shader->SetShadow(8, NULL, 0);
    }
    float x1 = v1->x.Float(), y1 = v1->y.Float();
    float x2 = v2->x.Float(), y2 = v2->y.Float();

    // Helper: compute clamped color at a world point and call glColor4f.
    // cmr/cmg/cmb are sector colormap tint multipliers (1.0 = no tint).
    // Written inline to avoid a lambda (C++11 lambdas can't call non-const member fns easily here).
#define VERT_COLOR(vx, vy, vz) \
    { float fr = base * cmr, fg = base * cmg, fb = base * cmb; \
      if (fr > 1.0f) fr = 1.0f; if (fg > 1.0f) fg = 1.0f; if (fb > 1.0f) fb = 1.0f; \
      safe::Color4f(fr, fg, fb, 1.0f); }

    safe::Begin(GL_QUADS);
    VERT_COLOR(x1, y1, lower); safe::TexCoord2f(texleft,  texbottom); safe::Vertex3f(x1, y1, lower);
    VERT_COLOR(x2, y2, lower2); safe::TexCoord2f(texright, texbottom2); safe::Vertex3f(x2, y2, lower2);
    VERT_COLOR(x2, y2, upper2); safe::TexCoord2f(texright, textop2);    safe::Vertex3f(x2, y2, upper2);
    VERT_COLOR(x1, y1, upper); safe::TexCoord2f(texleft,  textop);    safe::Vertex3f(x1, y1, upper);
    safe::End();

#undef VERT_COLOR
    safe::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    if (dynActive && !shaderActive && !SeeThroughWall(m))
    {
        const float wv[12] = {x1, y1, lower, x2, y2, lower2, x2, y2, upper2, x1, y1, upper};
        DrawDynLightOverlay(wv, 4, sa.tangent[1], -sa.tangent[0], 0.0f, true);
    }
}

static void Command_GrDrawStats_f()
{
    if (!oglrenderer)
    {
        CONS_Printf("gr_drawstats: OpenGL renderer not initialized.\n");
        return;
    }
    CONS_Printf("GL Draw Stats this frame:\n");
    CONS_Printf("  Wall quads:      %d\n", oglrenderer->frame_wall_quads);
    CONS_Printf("  Flushes:         %d\n", oglrenderer->frame_flushes);
    CONS_Printf("  Texture binds:    %d\n", oglrenderer->frame_texture_binds);
    CONS_Printf("  Sprite draws:     %d\n", oglrenderer->frame_sprite_draws);
    CONS_Printf("  Sprite batches:   %d\n", oglrenderer->frame_sprite_batches);
}

// Draws the specified item (weapon, monster, flying rocket etc) in
// the 3D view. Translations and rotations are done with OpenGL
// matrices.

void OGLRenderer::AddBlockItem(const vec_t<fixed_t> &pos, Material *m, angle_t yaw, int lightlevel, int kind)
{
    const float px = pos.x.Float(), py = pos.y.Float(), pz = pos.z.Float();
    const float ex = cached_mv[0] * px + cached_mv[4] * py + cached_mv[8] * pz + cached_mv[12];
    const float ez = cached_mv[2] * px + cached_mv[6] * py + cached_mv[10] * pz + cached_mv[14];
    const float size = m->worldwidth + m->worldheight;
    if (ez > size || (fabsf(ex) - size) * cached_proj[0] > size - ez)
        return; // out of view
    block_items.push_back({m, px, py, pz, float(yaw * (360.0 / 4294967296.0)),
                           lightlevel < 0 ? -1 : !cv_grstaticlighting.value ? 1 : LightLevelToFloat(lightlevel), kind});
}

void OGLRenderer::DrawBlockItems()
{
    if (block_items.empty())
        return;
    safe::MatrixMode(GL_MODELVIEW);
    safe::Disable(GL_ALPHA_TEST);
    for (const BlockItem &b : block_items)
    {
        const GLuint tex = b.m->tex[0].t->GLPrepare();
        const float top = SpriteTop(b.m->topoffs, b.m->worldheight), mid[3] = {b.x, b.y, b.z + top - 0.5f * b.m->worldheight};
        solid::light_t light;
        for (int k = 0; k < 3; k++)
            light.up[k] = view_mv[8 + k];
        if (cv_grdynamiclighting.value)
        {
            static near_t found;
            found.clear();
            for (const FrameLight &fl : framelights)
            {
                const float dx = fl.x - mid[0], dy = fl.y - mid[1], dz = fl.z - mid[2];
                const float d = sqrtf(dx * dx + dy * dy + dz * dz);
                if (d < fl.radius * SPRITE_REACH)
                    found.push_back({d / fl.radius, &fl});
            }
            TakeLamps(found, light);
        }
        safe::PushMatrix();
        safe::Translatef(b.x, b.y, b.z + top - b.m->worldheight);
        // its front is where the thing looks, and its right is on the left then
        safe::Rotatef(b.yaw + 90, 0, 0, 1);
        safe::Scalef(1, -1, 1);
        safe::Translatef(0.5f * b.m->worldwidth - b.m->leftoffs, 0, 0);
        block::Draw(tex, block::kind_t(b.kind), b.m->worldwidth, b.bright, light);
        safe::PopMatrix();
    }
    block_items.clear();
    safe::Enable(GL_ALPHA_TEST);
    current_material = NULL;
    ShaderProg::UsePlain();
}

const bend::field_t *OGLRenderer::FieldBetween(Material *a, Material *b, bool flip) const
{
    for (Material *m : {a, b})
        if (!m || m->mode != TEX_sprite || m->shader || m->tex.empty() || !m->tex[0].t)
            return NULL;
    // where the first picture begins in the second one, when both hang on the same thing
    const float dx = flip ? a->leftoffs - b->leftoffs + b->worldwidth - a->worldwidth : b->leftoffs - a->leftoffs;
    const float dy = SpriteTop(b->topoffs, b->worldheight) - SpriteTop(a->topoffs, a->worldheight);
    return bend::Between(a->tex[0].t->GLPrepare(), b->tex[0].t->GLPrepare(), a->worldwidth, dx, dy);
}

void OGLRenderer::AddBentQuad(std::vector<BatchVert> &v, const SpriteQuad &q) const
{
    // the corners are: left below, right below, right above, left above
    const BatchVert &a = q.v[0], &b = q.v[1], &c = q.v[3];
    const float width = q.m->worldwidth, flip = b.s < a.s ? -1 : 1;
    const float rx = (b.x - a.x) / width * flip, ry = (b.y - a.y) / width * flip; // to the right on the picture
    const int nx = q.field->across - 1, ny = std::max(1, int(ceilf((a.t - c.t) * (q.field->down - 1))));
    std::vector<BatchVert> row[2];
    for (int j = 0; j <= ny; j++)
    {
        row[0].swap(row[1]);
        row[1].clear();
        const float fy = float(j) / ny;
        for (int i = 0; i <= nx; i++)
        {
            const float fx = float(i) / nx;
            BatchVert p = a; // the color and the turn are the same all over
            p.x += fx * (b.x - a.x);
            p.y += fx * (b.y - a.y);
            p.z += fy * (c.z - a.z);
            p.s += fx * (b.s - a.s);
            p.t += fy * (c.t - a.t);
            p.r += fy * (c.r - a.r);
            p.g += fy * (c.g - a.g);
            p.b += fy * (c.b - a.b);
            float right = 0, up = 0;
            q.field->At(p.s, p.t, right, up);
            p.x += q.amount * right * rx;
            p.y += q.amount * right * ry;
            p.z += q.amount * up;
            row[1].push_back(p);
        }
        for (int i = 0; j && i < nx; i++)
        {
            const BatchVert &p0 = row[0][i], &p1 = row[0][i + 1], &p2 = row[1][i + 1], &p3 = row[1][i];
            for (const BatchVert *p : {&p0, &p1, &p2, &p0, &p2, &p3})
                v.push_back(*p);
        }
    }
}

void OGLRenderer::SpriteFlush()
{
    if (sprite_quads.empty())
        return;
    // Opaque sprites (alpha 1) per material in any order; see-through ones wait for BatchFlush(true).
    std::vector<BatchBucket> opaque;
    {
        std::unordered_map<Material *, size_t> idx;
        for (size_t i = 0; i < sprite_quads.size(); i++)
        {
            const SpriteQuad &q = sprite_quads[i];
            if (q.alpha < 0.999f || q.soft) { trans_quads.push_back(q); continue; }
            auto it = idx.find(q.m);
            if (it == idx.end())
            {
                it = idx.emplace(q.m, opaque.size()).first;
                opaque.emplace_back();
                opaque.back().m = q.m;
                for (int k = 0; k < 3; k++) opaque.back().fog[k] = fog_color[k];
            }
            std::vector<BatchVert> &v = opaque[it->second].v;
            if (q.field)
            {
                AddBentQuad(v, q);
                continue;
            }
            v.push_back(q.v[0]); v.push_back(q.v[1]); v.push_back(q.v[2]);
            v.push_back(q.v[0]); v.push_back(q.v[2]); v.push_back(q.v[3]);
        }
    }

    safe::Disable(GL_CULL_FACE);
    safe::MatrixMode(GL_MODELVIEW);
    UploadMatrixUBO();
    safe::ActiveTexture(GL_TEXTURE0);
    safe::Enable(GL_TEXTURE_2D);
    safe::Enable(GL_BLEND);
    safe::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    safe::Enable(GL_ALPHA_TEST);
    safe::AlphaFunc(GL_GREATER, 0.02f);
    safe::TexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    safe::ClientActiveTexture(GL_TEXTURE0);
    safe::EnableClientState(GL_VERTEX_ARRAY);
    safe::EnableClientState(GL_COLOR_ARRAY);
    safe::EnableClientState(GL_TEXTURE_COORD_ARRAY);
    for (auto &b : opaque) { BatchDrawBucket(b); frame_sprite_batches++; }
    safe::DisableClientState(GL_VERTEX_ARRAY);
    safe::DisableClientState(GL_COLOR_ARRAY);
    safe::DisableClientState(GL_TEXTURE_COORD_ARRAY);
    safe::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    safe::Enable(GL_CULL_FACE);
    current_material = NULL;
    last_sprite_mat = NULL;
    sprite_quads.clear();
}

void OGLRenderer::DrawSpriteItem(const vec_t<fixed_t> &pos, Material *mat, int flags, GLfloat alpha, int lightlevel, float turn,
                                 const bend::field_t *field, float amount)
{
    // You can't draw the invisible.
    if (!mat)
        return;

    // Cull sprites outside the view frustum (sphere test in eye space).
    if (!getenv("DOOMLEGACY_NOSPRITECULL"))
    {
        const float *m = cached_mv;
        const float px = pos.x.Float(), py = pos.y.Float(), pz = pos.z.Float();
        float ex = m[0] * px + m[4] * py + m[8] * pz + m[12];
        float ey = m[1] * px + m[5] * py + m[9] * pz + m[13];
        float ez = m[2] * px + m[6] * py + m[10] * pz + m[14];
        float r = mat->worldwidth > mat->worldheight ? mat->worldwidth : mat->worldheight;
        r = r * 1.5f + 16.0f;
        float d = -ez + r;               // distance in front of the camera plus radius
        if (d <= 0.0f) return;
        if (fabsf(ex) * cached_proj[0] - r * cached_proj[0] > -ez + r) return;
        if (fabsf(ey) * cached_proj[5] - r * cached_proj[5] > -ez + r) return;
    }

    if (sprite_collect)
    {
        float l = (lightlevel < 0 || !cv_grstaticlighting.value) ? 1.0f : LightLevelToFloat(lightlevel);
        float left = mat->leftoffs, right = left - mat->worldwidth;
        const float top = SpriteTop(mat->topoffs, mat->worldheight);
        const float bottom = top - mat->worldheight;
        const float a = phi * (float)(M_PI / 180.0), cs = cosf(a), sn = sinf(a);
        const float px = pos.x.Float(), py = pos.y.Float(), pz = pos.z.Float();
        const float tl = (flags & FLIP_X) ? 1.0f : 0.0f, tr = (flags & FLIP_X) ? 0.0f : 1.0f;
        // local (0, ly, lz) -> world: rotate about Z by phi, then translate
        const float ly[4] = {left, right, right, left}, lz[4] = {bottom, bottom, top, top};
        const float ts[4] = {tl, tr, tr, tl}, tt[4] = {1.0f, 1.0f, 0.0f, 0.0f};
        sprite_quads.emplace_back();
        SpriteQuad &q = sprite_quads.back();
        q.m = mat; q.alpha = alpha;
        q.soft = flags & SOFT;
        q.field = field;
        q.amount = amount;
        const float *m = cached_mv;
        float ez = m[2] * px + m[6] * py + m[10] * pz + m[14];
        q.depth = -ez;
        q.x = px; q.y = py; q.z = pz + (top + bottom) / 2;
        for (int i = 0; i < 4; i++)
        {
            BatchVert &bv = q.v[i];
            bv.x = px - sn * ly[i];
            bv.y = py + cs * ly[i];
            bv.z = pz + lz[i];
            bv.r = bv.g = bv.b = l; bv.a = alpha;
            bv.s = ts[i]; bv.t = tt[i];
            bv.turn = q.soft          ? min(16.0f, 0.4f * min(mat->worldwidth, mat->worldheight))
                      : lightlevel < 0 ? 9
                      : cv_grsolid.value > 1 ? turn : 0;
        }
        if (flags & STANDS)
        {
            // little light gets to the lowest part, right above the floor
            const float part = min(14.0f, 0.25f * mat->worldheight) / mat->worldheight;
            SpriteQuad feet = q;
            for (int i = 0; i < 2; i++)
            {
                BatchVert &top = feet.v[3 - i], &low = q.v[i];
                top.z = low.z += part * mat->worldheight;
                top.t = low.t -= part;
                feet.v[i].r = feet.v[i].g = feet.v[i].b = 0.45f * l;
            }
            sprite_quads.push_back(feet);
        }
        frame_sprite_draws++;
        return;
    }

    // Detect material or state change → new sprite batch
    bool new_batch = (mat != last_sprite_mat || alpha != last_sprite_alpha || flags != last_sprite_flags);
    if (new_batch)
    {
        // Restore color before switching materials
        safe::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
        safe::Enable(GL_BLEND);
        safe::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        // Transparent texels must not write depth (they would hide coronas and sprites behind).
        safe::Enable(GL_ALPHA_TEST);
        safe::AlphaFunc(GL_GREATER, 0.02f);
        safe::Color4f(1.0f, 1.0f, 1.0f, alpha);
        last_sprite_alpha = alpha;
        last_sprite_flags = flags;
        last_sprite_mat = mat;
        frame_sprite_batches++;
    }
    // 1.x parity: sprites are shaded by their sector's light (through the same curve
    // as walls and flats) unless the frame is fullbright.
    {
        float l = (lightlevel < 0 || !cv_grstaticlighting.value) ? 1.0f : LightLevelToFloat(lightlevel);
        safe::Color4f(l, l, l, alpha);
    }

    GLfloat top = 0, bottom = 0, left = 0, right = 0;
    GLfloat texleft, texright, textop, texbottom;

    if (flags & FLIP_X)
    {
        texleft = 1.0;
        texright = 0.0;
    }
    else
    {
        texleft = 0.0;
        texright = 1.0;
    }

    // Shouldn't these be the other way around?
    texbottom = 1.0;
    textop = 0.0;

    left = mat->leftoffs;
    right = left - mat->worldwidth;

    top = SpriteTop(mat->topoffs, mat->worldheight);
    bottom = top - mat->worldheight;

    GLfloat saved_mv[16]{};
    memcpy(saved_mv, cached_mv, 64);

    safe::MatrixMode(GL_MODELVIEW);
    safe::PushMatrix();

    safe::Translatef(pos.x.Float(), pos.y.Float(), pos.z.Float());
    safe::Rotatef(phi, 0.0, 0.0, 1.0);
    {
        // Compute the sprite modelview on the CPU: saved_mv * T(pos) * Rz(phi).
        // (glGetFloatv here forced a pipeline sync for every sprite.)
        const float px = pos.x.Float(), py = pos.y.Float(), pz = pos.z.Float();
        const float *m = saved_mv;
        float c0[4] = {m[0], m[1], m[2], m[3]}, c1[4] = {m[4], m[5], m[6], m[7]};
        float c3[4]{};
        for (int r = 0; r < 4; r++)
            c3[r] = m[r] * px + m[4 + r] * py + m[8 + r] * pz + m[12 + r];
        const float a = phi * (float)(M_PI / 180.0), cs = cosf(a), sn = sinf(a);
        for (int r = 0; r < 4; r++)
        {
            cached_mv[r]     = cs * c0[r] + sn * c1[r];
            cached_mv[4 + r] = -sn * c0[r] + cs * c1[r];
            cached_mv[8 + r] = m[8 + r];
            cached_mv[12 + r] = c3[r];
        }
    }
    UploadMatrixUBO();
    safe::Normal3f(-1.0, 0.0, 0.0);

    // Use material bind caching (same as wall quads)
    if (new_batch)
    {
        mat->GLUse();
        current_material = mat;
    }

    // NOTE: Material::GLSetTextureParams now handles clamping for masked textures.
    // This was previously hardcoded here but is now done correctly in r_data.cpp.

    safe::Begin(GL_QUADS);
    safe::TexCoord2f(texleft, texbottom);
    safe::Vertex3f(0.0, left, bottom);
    safe::TexCoord2f(texright, texbottom);
    safe::Vertex3f(0.0, right, bottom);
    safe::TexCoord2f(texright, textop);
    safe::Vertex3f(0.0, right, top);
    safe::TexCoord2f(texleft, textop);
    safe::Vertex3f(0.0, left, top);
    safe::End();

    /* The world famous black triangles look.
    safe::BindTexture(GL_TEXTURE_2D, 0);
    safe::Color4f(0.0, 0.0, 0.0, 1.0);
    safe::Begin(GL_TRIANGLES);
    safe::Vertex3f(0.0, 0.0, 128.0);
    safe::Vertex3f(0.0, 32.0, 0.0);
    safe::Vertex3f(0.0, -32.0, 0.0);
    safe::End();
    */

    // Leave the matrix stack as it was.
    safe::PopMatrix();
    memcpy(cached_mv, saved_mv, 64);
    UploadMatrixUBO();

    frame_sprite_draws++;
}

/// Check for visibility between the given glsubsectors. Returns true
/// if you can see from one to the other and false if not.
bool OGLRenderer::CheckVis(int fromss, int toss)
{
    byte *vis;
    if (mp->glvis == NULL)
        return true;

    vis = mp->glvis + (((mp->numsubsectors + 7) / 8) * fromss);
    if (vis[toss >> 3] & (1 << (toss & 7)))
        return true;
    return false;
}

/// Does what is above show through the ceiling of this sector?
bool OGLRenderer::StackOpen(const sector_t *s) const
{
    if (in_stack || stack_drawn < 0 || s->stack < 0)
        return false;
    // one picture is drawn for all: the others must lie the same way, to a few steps
    const Map::stack_t &a = mp->stacks[stack_drawn], &b = mp->stacks[s->stack];
    return fabsf(a.dx - b.dx) <= 64 && fabsf(a.dy - b.dy) <= 64;
}

/// White particles that rise and fall, as in ZDoom (p_effect.cpp, MakeFountain): one every second tic,
/// for 51 tics.  Where each one is follows from the time alone, so the game need not know them.
void OGLRenderer::DrawFountains() const
{
    static std::vector<spark_t> sparks;
    R_FountainSparks(mp, mp->maptic + Interp_Behind(), sparks);
    const GLfloat *mv = cached_mv; // rows of the rotation: right and up on the screen

    safe::PushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_CURRENT_BIT);
    safe::Disable(GL_TEXTURE_2D);
    safe::Disable(GL_ALPHA_TEST);
    safe::Disable(GL_CULL_FACE);
    safe::Enable(GL_BLEND);
    safe::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    safe::Enable(GL_DEPTH_TEST);
    safe::DepthMask(GL_FALSE);
    safe::Begin(GL_QUADS);
    for (const spark_t &s : sparks)
    {
        safe::Color4f(s.shade, s.shade, s.shade, s.alpha);
        static const signed char corner[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        for (const signed char *c : corner)
        {
            // the projection stretches heights by 1.6
            const float r = c[0] * s.half, u = c[1] * s.half / 1.6f;
            safe::Vertex3f(s.x + mv[0] * r + mv[1] * u, s.y + mv[4] * r + mv[5] * u, s.z + mv[8] * r + mv[9] * u);
        }
    }
    safe::End();
    safe::PopAttrib();
}

/// Binds the sky that r_skygen.cpp made higher, if there is one.
bool OGLRenderer::UseGeneratedSky()
{
    const int height = R_SkyGen_Height();
    if (!height)
        return false;
    if (skygen_tex && skygen_serial == R_SkyGen_Serial())
    {
        safe::BindTexture(GL_TEXTURE_2D, skygen_tex);
        return true;
    }

    const int width = 1024;
    std::vector<RGBA_t> image(width * height);
    const RGB_t *palette = static_cast<RGB_t *>(fc.CacheLumpName("PLAYPAL", PU_DAVE));
    for (int i = 0; i < width; i++)
    {
        const byte *column = R_SkyGen_GetColumn(i);
        for (int j = 0; j < height; j++)
        {
            const RGB_t &c = palette[column[j]];
            RGBA_t &out = image[j * width + i];
            out.red = c.r;
            out.green = c.g;
            out.blue = c.b;
            out.alpha = 255;
        }
    }
    if (!skygen_tex)
        safe::GenTextures(1, &skygen_tex);
    skygen_serial = R_SkyGen_Serial();
    safe::BindTexture(GL_TEXTURE_2D, skygen_tex);
    // round about, but what is above the picture has its uppermost colours
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    safe::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, image.data());
    return true;
}

/// Draws the background sky texture, with its horizon where the software renderer has it.
void OGLRenderer::DrawSimpleSky()
{
    GLfloat textop, texbottom;

    GLboolean isdepth = 0;
    safe::GetBooleanv(GL_DEPTH_TEST, &isdepth);
    if (isdepth)
        safe::Disable(GL_DEPTH_TEST);

    safe::MatrixMode(GL_PROJECTION);
    safe::PushMatrix();
    safe::LoadIdentity();
    gluOrtho2D(0.0, 1.0, 0.0, 1.0);
    safe::MatrixMode(GL_MODELVIEW);
    safe::PushMatrix();
    safe::LoadIdentity();


    current_material = NULL;
    const bool generated = UseGeneratedSky();
    if (!generated)
        mp->skytexture->GLUse();

    ShaderProg::UsePlain(); // no grain on the clouds

    // The view is 200 rows of the picture high, and looking up or down moves them (r_main.cpp, AIMINGTODY).
    const GLfloat rows = generated ? R_SkyGen_Height() : mp->skytexture->tex[0].t->height;
    GLfloat middle = skytexturemid;
    const GLfloat look = theta > 180 ? theta - 360 : theta; // down is 270 to 360 degrees
    if (rows > 128) // the low ones end at the top of a level view
        middle -= 160.0 * tan(max(-60.0f, min(look, 60.0f)) * (M_PI / 180.0)) * skyyscale;
    textop = (middle - 100.0 * skyyscale) / rows;
    texbottom = (middle + 100.0 * skyyscale) / rows;
    // The sky is unlit.  Without this it inherits whatever colour, fog and blend
    // state the previous frame's last draw left behind (e.g. a dark sector's
    // colour), which blackens the sky texture on maps like Phobia.
    GLboolean wasFog = safe::IsEnabled(GL_FOG);
    GLboolean wasBlend = safe::IsEnabled(GL_BLEND);
    GLboolean wasAlpha = safe::IsEnabled(GL_ALPHA_TEST);
    safe::Disable(GL_FOG);
    safe::Disable(GL_BLEND);
    safe::Disable(GL_ALPHA_TEST);
    safe::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    // 1024 columns are the whole circle, as in the software renderer, and each strip of the screen
    // has the direction that the walls have there
    const GLfloat turn = generated ? 1.0 : 1024.0 / mp->skytexture->tex[0].t->width;
    const GLfloat half = tan(min(fov, 170.0f) * (M_PI / 360.0)) * viewportar / hudar;
    const int STRIPS = 32;
    safe::Begin(GL_QUAD_STRIP);
    for (int i = 0; i <= STRIPS; i++)
    {
        const GLfloat at = GLfloat(i) / STRIPS;
        const GLfloat s = (phi / 360.0 - atan((2 * at - 1) * half) / (2 * M_PI)) * turn;
        safe::TexCoord2f(s, textop);
        safe::Vertex2f(at, 1.0);
        safe::TexCoord2f(s, texbottom);
        safe::Vertex2f(at, 0.0);
    }
    safe::End();

    if (wasFog)   safe::Enable(GL_FOG);
    if (wasBlend) safe::Enable(GL_BLEND);
    if (wasAlpha) safe::Enable(GL_ALPHA_TEST);
    if (isdepth)
        safe::Enable(GL_DEPTH_TEST);
    safe::PopMatrix();
    safe::MatrixMode(GL_PROJECTION);
    safe::PopMatrix();
}

/// Shadow BSP traversal: render depth-only geometry for shadow map generation.
/// Traverses the whole BSP without frustum culling (light sees everything within radius).
bool OGLRenderer::ShadowReaches(const bbox_t &box) const
{
    // seen from the light
    const float left = box.box[BOXLEFT].Float() - shadow_reach.x, right = box.box[BOXRIGHT].Float() - shadow_reach.x;
    const float bottom = box.box[BOXBOTTOM].Float() - shadow_reach.y, top = box.box[BOXTOP].Float() - shadow_reach.y;
    const float dx = left > 0 ? left : right < 0 ? -right : 0, dy = bottom > 0 ? bottom : top < 0 ? -top : 0;
    if (dx * dx + dy * dy > shadow_reach.radius * shadow_reach.radius)
        return false;
    // each side of the cube sees a quarter of what is around it; up and down see everything
    const float away = 8; // for vertices that were rounded
    switch (shadow_reach.face)
    {
        case 0: return right + away > 0 && right - bottom + away > 0 && right + top + away > 0;
        case 1: return left - away < 0 && left - top - away < 0 && left + bottom - away < 0;
        case 2: return top + away > 0 && top - left + away > 0 && top + right + away > 0;
        case 3: return bottom - away < 0 && bottom - right - away < 0 && bottom + left - away < 0;
        default: return true;
    }
}

void OGLRenderer::RenderShadowBSPNode(int nodenum)
{
    if (nodenum & NF_SUBSECTOR)
    {
        RenderShadowSubsector(nodenum & ~NF_SUBSECTOR);
        return;
    }
    node_t *node = &mp->nodes[nodenum];
    for (int side = 0; side < 2; side++)
        if (ShadowReaches(node->bbox[side]))
            RenderShadowBSPNode(node->children[side]);
}

/// Render wall geometry for one subsector into the depth buffer.
/// No materials, no textures — only vertex positions.
/// Uses glsegs[] directly so the indices match the subsector's first_seg/num_segs.
void OGLRenderer::RenderShadowSubsector(int num)
{
    if (num < 0 || num >= mp->numglsubsectors)
        return;

    subsector_t *ss = &mp->glsubsectors[num];

    for (int i = ss->first_seg; i < ss->first_seg + ss->num_segs; i++)
    {
        if (i < 0 || i >= mp->numglsegs)
            continue;

        seg_t *seg = &mp->glsegs[i];

        // Skip minisegs (no linedef) and degenerate segs.
        if (!seg->linedef || !seg->v1 || !seg->v2)
            continue;
        if (!seg->frontsector)
            continue;

        float x1 = seg->v1->x.Float(), y1 = seg->v1->y.Float();
        float x2 = seg->v2->x.Float(), y2 = seg->v2->y.Float();
        float floor_z = seg->frontsector->floorheight.Float();
        float ceil_z  = seg->frontsector->ceilingheight.Float();

        if (ceil_z <= floor_z)
            continue;

        safe::Begin(GL_QUADS);
        safe::Vertex3f(x1, y1, floor_z);
        safe::Vertex3f(x2, y2, floor_z);
        safe::Vertex3f(x2, y2, ceil_z);
        safe::Vertex3f(x1, y1, ceil_z);
        safe::End();
    }
}

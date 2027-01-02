// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: r_main.cpp 533 2009-06-11 08:31:10Z smite-meister $
//
// Copyright (C) 1993-1996 by id Software, Inc.
// Copyright (C) 1998-2007 by DooM Legacy Team.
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
/// \brief Rendering main loop and setup, utility functions (BSP, geometry, trigonometry).

#include "crosshair.h"
#include "tiredrun.h"
#include "doomdef.h"

#include "command.h"
#include "cvars.h"
#include "r_splats.h"

#include "g_actor.h"
#include "g_game.h"
#include "g_map.h"
#include "g_pawn.h"
#include "g_player.h"

#include "am_map.h"
#include "hud.h"
#include "p_camera.h"

#include "hardware/oglshaders.h"
#include "i_video.h"
#include "r_bsp.h"
#include "r_data.h"
#include "r_draw.h"
#include "splitlayout.h"
#include "r_plane.h"
#include "r_render.h"
#include "r_segs.h"
#include "r_sky.h"
#include "r_presentation.h"
#include "r_things.h"
#include "v_video.h"

#include "w_wad.h"

/*!
  \defgroup g_sw Software renderer

  The Doom software renderer. This is the Legacy subsystem with probably
  the largest amount of original Doom code.
 */

Rend R;

angle_t G_ClipAimingPitch(angle_t pitch);

int viewangleoffset = 0; // obsolete, for multiscreen setup...

// increment every time a check is made
int validcount = 1;

int centerx;
int centery;
int centerypsp; // added:06-02-98:cf R_DrawPSprite

fixed_t centerxfrac;
fixed_t centeryfrac;
fixed_t projection;
// added:02-02-98:fixing the aspect ration stuff...
fixed_t projectiony;

// just for profiling purposes
int framecount;
int linecount;
int loopcount;

fixed_t viewcos;
fixed_t viewsin;

//
// precalculated math tables
//
angle_t clipangle;

// The viewangletox[viewangle + FINEANGLES/4] lookup
// maps the visible view angles to screen X coordinates,
// flattening the arc to a flat projection plane.
// There will be many angles mapped to the same X.
int viewangletox[FINEANGLES / 2];

// The xtoviewangleangle[] table maps a screen pixel
// to the lowest viewangle that maps back to x ranges
// from clipangle to -clipangle.
angle_t xtoviewangle[MAXVIDWIDTH + 1];

int scalelight[LIGHTLEVELS][MAXLIGHTSCALE];
int scalelightfixed[MAXLIGHTSCALE];
int zlight[LIGHTLEVELS][MAXLIGHTZ];
int fixedcolormap;

// bumped light from gun blasts
int extralight;

//===========================================
//  client consvars
//===========================================

CV_PossibleValue_t viewsize_cons_t[] = {{3, "MIN"}, {12, "MAX"}, {0, NULL}};
consvar_t cv_viewsize = {
    "viewsize", "10", CV_SAVE | CV_CALL, viewsize_cons_t, R_SetViewSize}; // 3-12
// CV_PossibleValue_t detaillevel_cons_t[]={{0,"High"},{1,"Low"},{0,NULL}};
// consvar_t cv_detaillevel    =
// {"detaillevel","0",CV_SAVE|CV_CALL,detaillevel_cons_t,R_SetViewSize}; // UNUSED
// On by default, unlike 1.x: unscaled, the bar is a thumbnail on a large screen.
consvar_t cv_scalestatusbar = {"scalestatusbar", "1", CV_SAVE | CV_CALL, CV_YesNo, R_SetViewSize};
// Off: the bar keeps its 4:3 shape in the middle of a wide screen.
consvar_t cv_stretchstatusbar = {"stretchstatusbar", "1", CV_SAVE | CV_CALL, CV_YesNo, R_SetViewSize};

CV_PossibleValue_t fov_cons_t[] = {{1, "MIN"}, {179, "MAX"}, {0, NULL}};
consvar_t cv_fov = {"fov", "90", CV_SAVE | CV_CALL | CV_NOINIT, fov_cons_t, R_ExecuteSetViewSize};

// gr_fov is the doc-specified alias for fov; setting it forwards to cv_fov.
extern consvar_t cv_gr_fov;
static void GrFov_OnChange() { cv_fov.Set(cv_gr_fov.str); }
consvar_t cv_gr_fov = {"gr_fov", "90", CV_CALL | CV_NOINIT, fov_cons_t, GrFov_OnChange};

void Translucency_OnChange();
void BloodTime_OnChange();
CV_PossibleValue_t bloodtime_cons_t[] = {{1, "MIN"}, {3600, "MAX"}, {0, NULL}};

// 1x p_fab.c:93. Auto exists mostly as the best conversion of the previous Off/On.
CV_PossibleValue_t translucency_cons_t[] = {
    {0, "Off"}, {1, "Auto"}, {2, "Boom"}, {3, "Legacy"}, {4, "All"}, {0, NULL}};
consvar_t cv_translucency = {
    "translucency", "1", CV_CALL | CV_SAVE, translucency_cons_t, Translucency_OnChange};
// how much tics to last for the last (third) frame of blood (S_BLOODx)
consvar_t cv_splats = {"splats", "1", CV_SAVE, CV_OnOff};
// 1x r_splats.c / p_mobj.c: limit the wall splat pool (floor splats still use MAXLEVELSPLATS)
CV_PossibleValue_t maxsplats_cons_t[] = {{1, "MIN"}, {MAXLEVELSPLATS, "MAX"}, {0, NULL}};
consvar_t cv_maxsplats = {"maxsplats", "512", CV_SAVE, maxsplats_cons_t, NULL};

// 1x r_sky.c: sky generation modes. Effect not yet implemented; cvar is accepted and saved.
extern void R_SkyGen_Refresh();
static void SkyGen_OnChange()
{
    R_SkyGen_Refresh();
}
CV_PossibleValue_t skygen_cons_t[] = {
    {0, "auto"}, {1, "subst"}, {10, "bg_stars"}, {11, "extend_stars"},
    {12, "extend_bg"}, {13, "extend_fill"}, {248, "vanilla"}, {250, "stretch"}, {0, NULL}};
consvar_t cv_skygen = {"skygen", "auto", CV_SAVE | CV_CALL, skygen_cons_t, SkyGen_OnChange};

// 1x r_main.c / r_data.c: water and fog visual effects. Tables not yet ported.
extern void R_UpdateFogWater();
static void FogWater_OnChange() { R_UpdateFogWater(); }
CV_PossibleValue_t fogwater_cons_t[] = {
    {0, "Colormap"}, {1, "Clear"},    {2, "Cast"},     {3, "Fog Fluid"}, {4, "Inside"},
    {5, "Fog Lite"}, {6, "Fog Dust"}, {7, "Fog Sheet"}, {0, NULL}};
consvar_t cv_watereffect = {"watereffect", "Clear", CV_SAVE | CV_CALL, fogwater_cons_t, FogWater_OnChange};
consvar_t cv_fogeffect = {"fogeffect", "Fog Dust", CV_SAVE | CV_CALL, fogwater_cons_t, FogWater_OnChange};
consvar_t cv_bloodtime = {
    "bloodtime", "20", CV_CALL | CV_SAVE, bloodtime_cons_t, BloodTime_OnChange};
consvar_t cv_psprites = {"playersprites", "1", 0, CV_OnOff};

CV_PossibleValue_t viewheight_cons_t[] = {{16, "MIN"}, {56, "MAX"}, {0, NULL}};
consvar_t cv_viewheight = {"viewheight", "41", 0, viewheight_cons_t, NULL};

//===========================================

angle_t Rend::R_PointToAngle(fixed_t x, fixed_t y)
{
    return R_PointToAngle2(viewx, viewy, x, y);
}

fixed_t Rend::R_PointToDist(fixed_t x, fixed_t y)
{
    return R_PointToDist2(viewx, viewy, x, y);
}

//
// R_ScaleFromGlobalAngle
// Returns the texture mapping scale
//  for the current line (horizontal span)
//  at the given angle.
// rw_distance must be calculated first.
//
// added:02-02-98:note: THIS IS USED ONLY FOR WALLS!
fixed_t Rend::R_ScaleFromGlobalAngle(angle_t visangle)
{
    // UNUSED
#if 0
  //added:02-02-98:note: I've tried this and it displays weird...
  fixed_t             scale;
  fixed_t             dist;
  fixed_t             z;
  fixed_t             sinv;
  fixed_t             cosv;

  sinv = finesine[(visangle-rw_normalangle)>>ANGLETOFINESHIFT];
  dist = rw_distance / sinv;
  cosv = finecosine[(viewangle-visangle)>>ANGLETOFINESHIFT];
  z = abs(FixedMul(dist, cosv));
  scale = projection / z;
  return scale;

#else
    fixed_t scale;

    // unsigned: a wall seen edge on can round past 180 degrees, and as an int the index went
    // below the start of the table
    angle_t anglea = ANG90 + (visangle - viewangle);
    angle_t angleb = ANG90 + (visangle - rw_normalangle);

    // both sines are allways positive
    fixed_t sinea = finesine[anglea >> ANGLETOFINESHIFT];
    fixed_t sineb = finesine[angleb >> ANGLETOFINESHIFT];
    // added:02-02-98:now uses projectiony instead of projection for
    //                correct aspect ratio!
    fixed_t num = projectiony * sineb;
    fixed_t den = rw_distance * sinea;

    if (den > num >> 16)
    {
        scale = num / den;

        if (scale > 64)
            scale = 64;
        else if (scale.value() < 256)
            scale.setvalue(256);
    }
    else
        scale = 64;

    return scale;
#endif
}

//
// R_InitTextureMapping
//
void R_InitTextureMapping()
{
    int i, t;

    // Use tangent table to generate viewangletox:
    //  viewangletox will give the next greatest x
    //  after the view angle.
    //
    // Calc focallength
    //  so FIELDOFVIEW angles covers SCREENWIDTH.

    int fov = cv_fov.value;
    fixed_t focallength = centerxfrac / Tan(angle_t(0.5 * fov * ANGLE_1));

    for (i = 0; i < FINEANGLES / 2; i++)
    {
        if (finetangent[i] > 2)
            t = -1;
        else if (finetangent[i] < -2)
            t = viewwidth + 1;
        else
        {
            fixed_t temp = 1 - fixed_epsilon;
            temp -= finetangent[i] * focallength;
            t = (centerxfrac + temp).floor();

            if (t < -1)
                t = -1;
            else if (t > viewwidth + 1)
                t = viewwidth + 1;
        }
        viewangletox[i] = t;
    }

    // Scan viewangletox[] to generate xtoviewangle[]:
    //  xtoviewangle will give the smallest view angle
    //  that maps to x.
    for (int x = 0; x <= viewwidth; x++)
    {
        i = 0;
        while (viewangletox[i] > x)
            i++;
        xtoviewangle[x] = (i << ANGLETOFINESHIFT) - ANG90;
    }

    // Take out the fencepost cases from viewangletox.
    for (i = 0; i < FINEANGLES / 2; i++)
    {
        t = (centerx - (finetangent[i] * focallength)).value(); // FIXME not used!?

        if (viewangletox[i] == -1)
            viewangletox[i] = 0;
        else if (viewangletox[i] == viewwidth + 1)
            viewangletox[i] = viewwidth;
    }

    clipangle = xtoviewangle[0];
}

//
// R_InitLightTables
// Only inits the zlight table,
//  because the scalelight table changes with view size.
//
#define DISTMAP 2

void R_InitLightTables()
{
    if (devparm)
        CONS_Printf(" Creating light tables.\n");

    // Calculate the light levels to use
    //  for each level / distance combination.
    for (int i = 0; i < LIGHTLEVELS; i++)
    {
        int startmap = ((LIGHTLEVELS - 1 - i) * 2) * NUMCOLORMAPS / LIGHTLEVELS;
        for (int j = 0; j < MAXLIGHTZ; j++)
        {
            // added:02-02-98:use BASEVIDWIDTH, vid.width is not set already,
            //  and it seems it needs to be calculated only once.
            int scale = (fixed_t(BASEVIDWIDTH / 2) / fixed_t(j + 1)).floor();
            int level = startmap - scale / DISTMAP;

            if (level < 0)
                level = 0;

            if (level >= NUMCOLORMAPS)
                level = NUMCOLORMAPS - 1;

            zlight[i][j] = level * 256;
        }
    }
}

//
// R_SetViewSize
// Do not really change anything here,
//  because it might be in the middle of a refresh.
// The change will take effect next refresh.
//
bool setsizeneeded;

void R_SetViewSize()
{
    setsizeneeded = true;
}

// called from main display loop
static void R_InitScaleLight();

void R_ExecuteSetViewSize()
{
    setsizeneeded = false;

    // no reduced view in splitscreen mode
    if (cv_splitscreen.value && cv_viewsize.value < 10)
        cv_viewsize.Set(10);

    if ((rendermode != render_soft) && (cv_viewsize.value < 6))
        cv_viewsize.Set(6);

    hud.ST_Recalc();

    automap.Resize();

    if (rendermode != render_soft)
        return;

    // every split-screen view is one cell of the layout
    int cols = 0, rows = 0;
    SplitGrid(1 + cv_splitscreen.value, cols, rows);
    int www = vid.width / cols;
    int hhh = vid.height / rows;

    // added 01-01-98: full screen view, without statusbar
    if (cv_viewsize.value > 10) // no statusbar
    {
        viewwidth  = www;
        viewheight = hhh;
    }
    else if (cv_splitscreen.value) // each view stands on its own, shrunk, status bar
    {
        viewwidth = www;
        viewheight = (hhh - hud.stbarheight / SplitShrink(1 + cv_splitscreen.value)) & ~1;
    }
    else
    {
        // added 01-01-98: always a multiple of eight
        viewwidth = (cv_viewsize.value * www / 10) & ~7;
        // added:05-02-98: make viewheight multiple of 2 because sometimes a line is not refreshed
        // by R_DrawViewBorder()
        viewheight = (cv_viewsize.value * (hhh - hud.stbarheight) / 10) & ~1;
    }

    centery = viewheight / 2;
    centerx = viewwidth / 2;
    centerxfrac = centerx;
    centeryfrac = centery;

    // added:01-02-98:aspect ratio is now correct, added an 'projectiony'
    //       since the scale is not always the same between horiz. & vert.
    projection = centerxfrac;
    // projectiony: vertical projection scale. The pixel aspect ratio belongs to the whole
    // screen, however small the view is.
    if (vid.width > 0)
        projectiony = ((vid.height * centerx * BASEVIDWIDTH) / BASEVIDHEIGHT) / vid.width;
    else
        projectiony = 0;

    //
    // no more low detail mode, it used to setup the right drawer routines
    // for either detail mode here
    //

    // First viewport coordinates
    viewwindowx = (vid.width - viewwidth) >> 1;

    if (cv_splitscreen.value)
        viewwindowy = 0;
    else if (cv_viewsize.value > 10) // no statusbar
        viewwindowy = 0;
    else
        viewwindowy = (vid.height - hud.stbarheight - viewheight) >> 1;

    R_FillBackScreen(); // redraw the view window border to backbuffer

    R_InitViewBuffer(viewwidth, viewheight);
    R_InitTextureMapping();

    // psprite scales
    centerypsp = viewheight / 2; // added:06-02-98:psprite pos for freelook

    pspritescale = fixed_t(viewwidth) / BASEVIDWIDTH;
    pspriteiscale = fixed_t(BASEVIDWIDTH) / viewwidth; // x axis scale
    // added:02-02-98:now aspect ratio correct for psprites
    pspriteyscale = fixed_t((vid.height * viewwidth) / vid.width) / BASEVIDHEIGHT;

    // In split screen the weapon is the full-screen one shrunk, standing on the bottom of the view.
    if (cv_splitscreen.value)
    {
        int shrink = SplitShrink(1 + cv_splitscreen.value);
        pspritescale = fixed_t(vid.width / shrink) / BASEVIDWIDTH;
        pspriteiscale = fixed_t(BASEVIDWIDTH) / (vid.width / shrink);
        pspriteyscale = fixed_t(vid.height / shrink) / BASEVIDHEIGHT;
        // as on the full screen, the status bar hides the bottom of the weapon
        int bar = cv_viewsize.value > 10 ? 0 : hud.stbarheight;
        centerypsp = viewheight - (vid.height - bar) / shrink / 2;
    }

    // A screen wider than 4:3 used to stretch weapon sprites across the whole view.
    // Edge sprites, such as the Hexen fighter punch, then start nearer the middle
    // and look too wide. Keep the 320-wide weapon canvas in a centered 4:3 box,
    // which is what the OpenGL weapon drawer already does. A 320x200-shaped
    // buffer keeps the old mapping so the parity frames stay the same.
    if (!cv_splitscreen.value && vid.width > 0 && vid.height > 0
        && vid.width * BASEVIDHEIGHT != vid.height * BASEVIDWIDTH
        && vid.width * 3 > vid.height * 4)
    {
        int box = (vid.height * 4) / 3;
        if (viewwidth < vid.width)
            box = (box * viewwidth) / vid.width;
        if (box > 0 && box < viewwidth)
        {
            pspritescale = fixed_t(box) / BASEVIDWIDTH;
            pspriteiscale = fixed_t(BASEVIDWIDTH) / box;
        }
    }

    int i;

    // thing clipping
    for (i = 0; i < viewwidth; i++)
        screenheightarray[i] = viewheight;

    // planes
    // added:02-02-98:now correct aspect ratio!
    int aspectx = (((vid.height * centerx * BASEVIDWIDTH) / BASEVIDHEIGHT) / vid.width);

    // this is only used for planes rendering in software mode
    int j = viewheight * 4;
    for (i = 0; i < j; i++)
    {
        // added:10-02-98:(i-centery) became (i-centery*2) and centery*2=viewheight
        fixed_t dy = abs(fixed_t(i - viewheight * 2) + 0.5f);
        yslopetab[i] = aspectx / dy;
    }

    for (i = 0; i < viewwidth; i++)
    {
        fixed_t cosadj = abs(Cos(xtoviewangle[i]));
        distscale[i] = 1 / cosadj;
    }

    R_InitScaleLight();
}

// Calculate the light levels to use
//  for each level / scale combination.
static void R_InitScaleLight()
{
    int i, j;
    for (i = 0; i < LIGHTLEVELS; i++)
    {
        int startmap = ((LIGHTLEVELS - 1 - i) * 2) * NUMCOLORMAPS / LIGHTLEVELS;
        for (j = 0; j < MAXLIGHTSCALE; j++)
        {
            int level = startmap - j * vid.width / viewwidth / DISTMAP;

            if (level < 0)
                level = 0;

            if (level >= NUMCOLORMAPS)
                level = NUMCOLORMAPS - 1;

            scalelight[i][j] = level * 256;
        }
    }
}

//
// R_Init
//

static void TestAnims()
{
    // This function can be used to test the integrity of the mobj states (sort of)

    int i, j, k, l, spr;
    mobjinfo_t *info;
    state_t *s, *n;

    state_t *mobjinfo_t::*seqptr[9] = {&mobjinfo_t::spawnstate,
                                       &mobjinfo_t::seestate,
                                       &mobjinfo_t::painstate,
                                       &mobjinfo_t::meleestate,
                                       &mobjinfo_t::missilestate,
                                       &mobjinfo_t::deathstate,
                                       &mobjinfo_t::xdeathstate,
                                       &mobjinfo_t::crashstate,
                                       &mobjinfo_t::raisestate};
    const char *snames[9] = {"spawn  ",
                             "see    ",
                             "pain   ",
                             "melee  ",
                             "missile",
                             "death  ",
                             "xdeath ",
                             "crash  ",
                             "raise  "};

    state_t *seq[9]{};

    for (i = 0; i < NUMMOBJTYPES; i++)
    {
        info = &mobjinfo[i];

        s = info->spawnstate;
        spr = s->sprite;
        printf("\n%d: %s\n", i, spritenames[spr]);

        for (j = 0; j < 9; j++)
            seq[j] = info->*seqptr[j];

        for (j = 0; j < 9; j++)
        {
            s = n = seq[j];
            printf(" %s: ", snames[j]);
            if (!n)
            {
                printf("(none)\n");
                continue;
            }

            for (k = 0; k < 40; k++)
            {
                if (n == &states[S_NULL])
                {
                    printf("S_NULL, %d\n", k);
                    break;
                }

                if (n->sprite != spr)
                {
                    printf("! name: %s: ", spritenames[n->sprite]);
                    spr = n->sprite;
                }

                if (n->tics < 0)
                {
                    printf("hold, %d\n", k + 1);
                    break;
                }

                n = n->nextstate;
                if (n == s)
                {
                    printf("loop, %d\n", k + 1);
                    break;
                }
                else
                    for (l = 0; l < 9; l++)
                        if (n == seq[l] && n != &states[S_NULL])
                            break;

                if (l < 9)
                {
                    printf("6-loop to %s, %d+\n", snames[l], k + 1);
                    break;
                }
            }
            if (k == 40)
                printf("l >= 40 !!!\n");
        }
    }

    I_Error("\n ... done.\n");
}

#define HU_CROSSHAIRS 3
Material *crosshair[HU_CROSSHAIRS]; // crosshair graphics

/// Initializes the essential parts of the renderer
/// (even a dedicated server needs these)
void R_ServerInit()
{
    // server needs to know the texture names and dimensions
    CONS_Printf("Creating textures...\n");
    materials.Clear();
    if (fc.FindNumForName("DEF_TEX") >= 0)
        materials.SetDefaultItem("DEF_TEX");
    else
        CONS_Printf("Warning: DEF_TEX not found (legacy.wad missing?)\n");
    materials.ReadTextures();
    // materials.Inventory();

    // Texture animations, inserted into the cache in place of the originals.  Hexen's random frame
    // lengths roll the game's P_Random, so a dedicated server must run them as a player does.
    if (R_Read_ANIMDEFS(fc.FindNumForName("ANIMDEFS")) < 0)
        R_Read_ANIMATED(fc.FindNumForName("ANIMATED"));

    // set the default items for sprite and model caches
    CONS_Printf("Initializing sprites and models...\n");
    R_InitSprites();
}

/// Initializes the client renderer.
/// The server part has already been initialized in R_ServerInit.
void R_Init()
{
    CONS_Printf("Initializing the renderer...\n");
    // TestAnims();

    // prepare the window border textures
    CONS_Debug(dbg::CAT_VIDEO, "R_Init: R_InitViewBorder\n");
    R_InitViewBorder();

    // setsizeneeded is set true, the viewport params will be recalculated before next rendering.
    CONS_Debug(dbg::CAT_VIDEO, "R_Init: R_SetViewSize\n");
    R_SetViewSize();
    CONS_Debug(dbg::CAT_VIDEO, "R_Init: R_SetViewSize done\n");

    // load lightlevel colormaps and Boom extra colormaps
    CONS_Debug(dbg::CAT_VIDEO, "R_Init: R_InitColormaps\n");
    R_InitColormaps();
    CONS_Debug(dbg::CAT_VIDEO, "R_Init: R_InitColormaps done\n");

    // initialize sw renderer lightlevel tables (colormaps...)
    CONS_Debug(dbg::CAT_VIDEO, "R_Init: R_InitLightTables\n");
    R_InitLightTables();

    // load playercolor translation colormaps
    CONS_Debug(dbg::CAT_VIDEO, "R_Init: R_InitTranslationTables\n");
    R_InitTranslationTables();

    // load or create translucency tables
    CONS_Debug(dbg::CAT_VIDEO, "R_Init: R_InitTranslucencyTables\n");
    R_InitTranslucencyTables();

    CONS_Debug(dbg::CAT_VIDEO, "R_Init: R_InitDrawNodes\n");
    R_InitDrawNodes();

    framecount = 0;

    // load crosshairs
    CONS_Debug(dbg::CAT_VIDEO, "R_Init: loading crosshairs\n");
    int startlump = fc.FindNumForName("CROSHAI1");
    if (startlump >= 0)
    {
        for (int i = 0; i < HU_CROSSHAIRS; i++)
            crosshair[i] = materials.GetLumpnum(startlump + i);
    }
    else
    {
        for (int i = 0; i < HU_CROSSHAIRS; i++)
            crosshair[i] = NULL;
    }
    // Compile normal map GLSL shader and assign to materials that had tex[1] attached
    // in ReadTextures(). GL context is guaranteed to exist at this point.
    // NOTE: InitNormalMapShader() calls GL functions — only call in OpenGL mode.
    if (rendermode == render_opengl)
    {
        CONS_Debug(dbg::CAT_VIDEO, "R_Init: InitNormalMapShader\n");
        InitNormalMapShader();
        if (normalmap_shaderprog)
            materials.AssignNormalMapShader(normalmap_shaderprog);
    }

    CONS_Debug(dbg::CAT_VIDEO, "R_Init: done\n");
}

const WaterFlow &Rend::Flow(int control) const
{
    return m->Flow(control);
}

const std::vector<WaterRing> &Rend::Rings() const
{
    return m->rings;
}

//
// R_SetupFrame
//
void Rend::R_SetupFrame(PlayerInfo *player)
{
    extralight = player->pawn->extralight;

    extralight -= tiredrun::DrownDarkness(player->pawn->drown); // 1x r_main.c:1356

    viewplayer = player->pawn; // for colormap effects due to IR visor etc.
    viewactor = player->pov; // the point of view for this player (usually same as pawn, but may be
                             // a camera too)

    viewx = viewactor->pos.x;
    viewy = viewactor->pos.y;
    viewz = viewactor->GetViewZ(); // bobbing

    drawPsprites = (viewactor == viewplayer);

    int fixedcolormap_setup = player->pawn->fixedcolormap;
    // fixedcolormap_setup = script_camera->fixedcolormap;

    angle_t yaw = viewactor->yaw, pitch = viewactor->pitch;
    LocalView(player, viewactor, yaw, pitch); // a netgame client does not wait to turn
    viewangle = yaw + viewangleoffset;
    aimingangle = pitch;

    viewsin = finesine[viewangle >> ANGLETOFINESHIFT];
    viewcos = finecosine[viewangle >> ANGLETOFINESHIFT];

    if (fixedcolormap_setup)
    {
        fixedcolormap = fixedcolormap_setup * 256 * sizeof(lighttable_t);

        walllights = scalelightfixed;

        for (int i = 0; i < MAXLIGHTSCALE; i++)
            scalelightfixed[i] = fixedcolormap;
    }
    else
        fixedcolormap = 0;

    if (rendermode == render_soft)
    {
        // under water everything fades into the water instead of into the dark
        const bool was_under = water.Under();
        const subsector_t *at = m->GetSubsector(viewx, viewy);
        water.Begin(fixedcolormap ? NULL : WaterAround(at->sector, viewz));
        if (water.Under())
        {
            base_colormap = water.Colormaps();
            R_WaterLightTables();
        }
        else if (was_under)
        {
            R_InitLightTables();
            R_InitScaleLight();
        }
    }

    // added:06-02-98:recalc necessary stuff for mouseaiming
    //                slopes are already calculated for the full
    //                possible view (which is 4*viewheight).

    int dy = 0;

    if (rendermode == render_soft)
    {
        // clip it in the case we are looking a hardware 90� full aiming
        // (lmps, nework and use F12...)
        aimingangle = G_ClipAimingPitch(aimingangle);

        // WARNING : a should be unsigned but to add with 2048, it isn't !
#define AIMINGTODY(a) (finetangent[(2048 + (int(a) >> ANGLETOFINESHIFT)) & FINEMASK] * 160).floor()

        dy = AIMINGTODY(aimingangle) * viewheight / BASEVIDHEIGHT;
        if (cv_splitscreen.value)
        {
            int cols = 0, rows = 0;
            SplitGrid(1 + cv_splitscreen.value, cols, rows);
            dy *= rows; // look up and down as far as a full-height view does
        }

        yslope = &yslopetab[(3 * viewheight / 2) - dy];
    }
    centery = (viewheight / 2) + dy;
    centeryfrac = centery;

    framecount++;
    validcount++;
}

bool Rend::WhereOnScreen(const vec_t<fixed_t> &at, float &x, float &y) const
{
    const float dx = (at.x - viewx).Float(), dy = (at.y - viewy).Float();
    const float s = viewsin.Float(), c = viewcos.Float();
    const float ahead = dx * c + dy * s;
    if (ahead < 4)
        return false;
    x = viewwindowx + centerxfrac.Float() + (dx * s - dy * c) * projection.Float() / ahead;
    y = viewwindowy + centeryfrac.Float() - (at.z - viewz).Float() * projectiony.Float() / ahead;
    return true;
}

void R_SetViewport(int viewport)
{
    ylookup = ylookup1;
    vid.scaledofs = 0;

    if (cv_splitscreen.value == 0) // Single player
    {
        viewwindowx = (vid.width - viewwidth) >> 1;
        viewwindowy = (vid.height - viewheight) >> 1;
        return;
    }

    SplitCell c = SplitViewCell(1 + cv_splitscreen.value, viewport, vid.width, vid.height);
    viewwindowx = c.x + ((c.w - viewwidth) >> 1);
    viewwindowy = c.y; // the status bar is below

    // Each view starts at another place on the screen: rebuild columnofs[] and ylookup[] for it,
    // and the angle-to-x tables (xtoviewangle/viewangletox/clipangle).
    R_InitViewBuffer(viewwidth, viewheight);
    R_InitTextureMapping();
}

// ================
// R_RenderView
// ================

//                     FAB NOTE FOR WIN32 PORT !! I'm not finished already,
// but I suspect network may have problems with the video buffer being locked
// for all duration of rendering, and being released only once at the end..
// I mean, there is a win16lock() or something that lasts all the rendering,
int R_CrosshairStyle(const PlayerInfo *player)
{
    if (demoplayback || !player->pawn || player->pov != player->pawn)
        return 0;

    for (int k = 0; k < NUM_LOCALPLAYERS; k++)
        if (LocalPlayers[k].info == player)
            return LocalPlayers[k].crosshair & 3;

    return 0;
}

// so maybe we should release screen lock before each netupdate below..?

void Rend::R_RenderPlayerView(PlayerInfo *player)
{
    R_ResetSWProfiler();
    SetMap(player->mp);
    R_SetupFrame(player);

    // Clear buffers.
    R_ClearClipSegs();
    R_ClearDrawSegs();
    R_ClearPlanes();
    // R_ClearPortals();
    R_ClearSprites();

#ifdef FLOORSPLATS
    R_ClearVisibleFloorSplats();
#endif

    // check for new console commands.
    // NetUpdate ();

    // The head node is the last node output.

    // profile stuff ---------------------------------------------------------
#ifdef TIMING
    mytotal = 0;
    ProfZeroTimer();
#endif

    R_RenderBSPNode(numnodes - 1);

    // Safety-net pass: project any monsters/items that R_AddSprites may have missed.
    // R_AddSprites is the primary path (called from BSP traversal via R_Subsector) and
    // handles all actors in visible sectors.  This thinker loop is a catch-all for actors
    // whose sectors were not visited by the BSP (e.g. around corners, behind the player).
    // It also re-projects actors in visited sectors in case R_AddSprites skipped them for
    // any reason (pres null at sector visit time, etc.).  Double-projection of an opaque
    // sprite is harmless.
    for (Thinker *th = player->mp->thinkercap.Next(); th != &player->mp->thinkercap; th = th->Next())
    {
        Actor *a = th->Inherits<Actor>();
        if (!a || !a->pres) continue;
        if (a->flags2 & MF2_DONTDRAW) continue;
        // Only process monsters and items (not projectiles, players, etc.)
        if (!(a->flags & (MF_MONSTER | MF_SPECIAL))) continue;

        // Set spritelights from the actor's sector so Project() gets correct lighting.
        // R_AddSprites does this per-sector; we must do the same here.
        sector_t *sec = a->subsector ? a->subsector->sector : NULL;
        if (sec && !sec->numlights)
        {
            int lightlevel = (sec->heightsec == -1) ? sec->lightlevel : sec->lightlevel;
            int lightnum   = (lightlevel >> LIGHTSEGSHIFT) + extralight;
            if (lightnum < 0)
                spritelights = scalelight[0];
            else if (lightnum >= LIGHTLEVELS)
                spritelights = scalelight[LIGHTLEVELS - 1];
            else
                spritelights = scalelight[lightnum];
        }

        // Compute projection globals used by spritepres_t::Project().
        fixed_t tr_x = a->pos.x - viewx;
        fixed_t tr_y = a->pos.y - viewy;
        proj_tz = (tr_x * viewcos) + (tr_y * viewsin);

        if (proj_tz < 4) // MINZ: behind view plane?
            continue;

        proj_tx = (tr_x * viewsin) - (tr_y * viewcos);

        if (abs(proj_tx) > (proj_tz << 2)) // too far off the side?
            continue;

        a->pres->Project(a);
    }

#ifdef TIMING
    RDMSR(0x10, &mycount);
    mytotal += mycount; // 64bit add
    CONS_Printf("RenderBSPNode: 0x%d %d\n", *((int *)&mytotal + 1), (int)mytotal);
#endif
    // profile stuff ---------------------------------------------------------

    // Check for new console commands.
    // NetUpdate ();

    // R_DrawPortals();
    R_AddSparks();
    R_DrawPlanes();

    // Check for new console commands.
    // NetUpdate ();

#ifdef FLOORSPLATS
    // faB(21jan): testing
    R_DrawVisibleFloorSplats();
#endif

    // draw mid texture and sprite
    // SoM: And now 3D floors/sides!
    R_DrawMasked();

    // draw the psprites on top of everything
    //  but does not draw on side views
    if (!viewangleoffset && cv_psprites.value && drawPsprites)
        R_DrawPlayerSprites();

    // Check for new console commands.
    // NetUpdate ();
    player->pawn->flags &= ~MF_NOSECTOR; // don't show self (uninit) clientprediction code

    if (int c = R_CrosshairStyle(player))
    {
        int temp = vid.scaledofs; // ugly HACK
        vid.scaledofs = 0;
        crosshair[c - 1]->Draw(viewwindowx + (viewwidth >> 1), viewwindowy + (viewheight >> 1), V_TL | V_SSIZE);
        vid.scaledofs = temp;
    }
}

// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: screen.cpp 570 2009-11-27 23:57:47Z smite-meister $
//
// Copyright (C) 1998-2009 by DooM Legacy Team.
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
/// \brief Video subsystem. Handles multiple resolutions, 8bpp/16bpp(highcolor) modes,
/// palettes etc.

#include "doomdef.h"

#include "screen.h"
#include "ui_scale.h"
#include "v_video.h"
#include "cvars.h"

#include "am_map.h"
#include "command.h"
#include "console.h"
#include "g_game.h"
#include "hud.h"

#include "i_video.h"
#include "m_argv.h"
#include "r_data.h"
#include "r_draw.h"
#include "r_main.h"

#include "w_wad.h"
#include "z_zone.h"

// ------------------
// global video state
// ------------------
Video vid;

// =========================================================================
// console variables
// =========================================================================

void CV_Fuzzymode_OnChange();
void CV_Fullscreen_OnChange();
void CV_video_gamma_OnChange();
void CV_ScrDepth_OnChange();
extern consvar_t cv_grgammared;
extern consvar_t cv_grgammagreen;
extern consvar_t cv_grgammablue;

static CV_PossibleValue_t scr_depth_cons_t[] = {
    {8, "8 bits"}, {16, "16 bits"}, {24, "24 bits"}, {32, "32 bits"}, {0, NULL}};

// added:03-02-98: default screen mode, as loaded/saved in config
consvar_t cv_scr_width = {"scr_width", "320", CV_SAVE, CV_Unsigned};
consvar_t cv_scr_height = {"scr_height", "200", CV_SAVE, CV_Unsigned};
consvar_t cv_scr_depth = {"scr_depth", "32 bits", CV_SAVE | CV_CALL, scr_depth_cons_t, CV_ScrDepth_OnChange};
// 0=Windowed, 1=Fullscreen, 2=Borderless. Old configs with "Yes"→1 and "No"→0 load correctly.
static CV_PossibleValue_t displaymode_cons_t[] = {
    {0,"Windowed"}, {1,"Fullscreen"}, {2,"Borderless"}, {0,NULL}};
#ifdef __ANDROID__
#define USUAL_DISPLAY_MODE "Borderless"
#else
#define USUAL_DISPLAY_MODE "Fullscreen"
#endif
consvar_t cv_fullscreen = {
    "fullscreen", USUAL_DISPLAY_MODE, CV_SAVE | CV_CALL | CV_NOINIT, displaymode_cons_t, CV_Fullscreen_OnChange};
// 0=Auto (no filtering), else a shape of I_AspectRatioOf().
static CV_PossibleValue_t aspectratio_cons_t[] = {{0, "Auto"},   {4, "4:3"},   {5, "5:4"},   {3, "3:2"},
                                                  {10, "16:10"}, {16, "16:9"}, {21, "21:9"}, {32, "32:9"}, {0, NULL}};
consvar_t cv_aspectratio = {"aspectratio", "Auto", CV_SAVE, aspectratio_cons_t};

// Are invisible things translucent or fuzzy?
consvar_t cv_fuzzymode = {"fuzzymode", "Off", CV_SAVE | CV_CALL, CV_OnOff, CV_Fuzzymode_OnChange};

// gamma correction
static CV_PossibleValue_t gamma_cons_t[] = {{0, "MIN"}, {4, "MAX"}, {0, NULL}};
consvar_t cv_video_gamma = {"gamma", "0", CV_SAVE | CV_CALL, gamma_cons_t, CV_video_gamma_OnChange};

const byte *R_BuildGammaTable()
{
    static byte gammatable[256];

    // Gamma 0 is the palette as stored. The (i+1)/256 curve is not an identity, and 1.48
    // software screenshots match the raw PLAYPAL at the default gamma.
    float gamma = 1 - 0.125 * cv_video_gamma.value;
    for (int i = 0; i < 256; i++)
    {
        if (cv_video_gamma.value == 0)
            gammatable[i] = (byte)i;
        else
            gammatable[i] = (byte)round(255.0 * pow((i + 1) / 256.0, gamma));
    }

    return gammatable;
}

// reload palette when gamma is changed
void CV_video_gamma_OnChange()
{
    // reload palette
    vid.LoadPalette("PLAYPAL");
    vid.SetPalette(0);

    if (rendermode != render_soft)
    {
        int mapped = 10 + cv_video_gamma.value * 2;
        if (mapped < 1)
            mapped = 1;
        if (mapped > 20)
            mapped = 20;
        cv_grgammared.Set(mapped);
        cv_grgammagreen.Set(mapped);
        cv_grgammablue.Set(mapped);
    }
}

// change drawer function when fuzzymode is changed
void CV_Fuzzymode_OnChange()
{
    if (vid.BytesPerPixel == 1)
        fuzzcolfunc = (cv_fuzzymode.value) ? R_DrawFuzzColumn_8 : R_DrawTranslucentColumn_8;
    else if (vid.BytesPerPixel > 1)
        fuzzcolfunc = (cv_fuzzymode.value) ? R_DrawFuzzColumn_16 : R_DrawTranslucentColumn_16;
}

// Change fullscreen on/off when cv_fullscreen is changed
void CV_Fullscreen_OnChange()
{
    vid.setmodeneeded = I_GetVideoModeForSize(cv_scr_width.value, cv_scr_height.value) + 1;
}

void CV_ScrDepth_OnChange()
{
    // Changing color depth requires a mode reset (software and OpenGL).
    vid.setmodeneeded = I_GetVideoModeForSize(cv_scr_width.value, cv_scr_height.value) + 1;
}

// =========================================================================

Video::Video()
{
    buffer = direct = NULL;
    palette = NULL;
    currentpalette = 0;
    hudx = hudy = menux = menuy = 1;
    hud_ofsx = menu_ofsx = menu_ofsy = 0;
}

//  The video mode change is delayed until the start of the next refresh
//  by setting the setmodeneeded to a value >0
void Video::SetMode()
{
    CONS_Debug(dbg::CAT_VIDEO, "Video::SetMode: called, setmodeneeded=%d\n", setmodeneeded);
    if (game.dedicated)
        return;

    if (!setmodeneeded)
    {
        CONS_Debug(dbg::CAT_VIDEO, "Video::SetMode: early return, setmodeneeded=0\n");
        return; // should never happen
    }

    I_SetVideoMode(--setmodeneeded);
    SetPalette(0);

    //  setup the right draw routines for either 8bpp or 16bpp
    // Handle 0 bpp as fallback to 8bpp (SDL initialization quirk)
    if (BytesPerPixel == 0)
    {
        CONS_Printf("warning: SDL returned 0 bpp, defaulting to 8bpp\n");
        BytesPerPixel = 1;
    }

    // Handle 0 width/height (fallback to 320x200)
    if (width == 0 || height == 0)
    {
        CONS_Printf("warning: SDL returned 0x0 resolution, defaulting to 320x200\n");
        width = 320;
        height = 200;
    }

    if (BytesPerPixel == 1)
    {
        colfunc = basecolfunc = R_DrawColumn_8;
        skycolfunc = R_DrawColumn_8;

        fuzzcolfunc = (cv_fuzzymode.value) ? R_DrawFuzzColumn_8 : R_DrawTranslucentColumn_8;
        transcolfunc = R_DrawTranslatedColumn_8;
        shadecolfunc = R_DrawShadeColumn_8; // R_DrawColumn_8;
        spanfunc = basespanfunc = R_DrawSpan_8;
    }
    else if (BytesPerPixel > 1)
    {
        CONS_Printf("using highcolor mode\n");

        colfunc = basecolfunc = R_DrawColumn_16;
        skycolfunc = R_DrawColumn_16;

        fuzzcolfunc = (cv_fuzzymode.value) ? R_DrawFuzzColumn_16 : R_DrawTranslucentColumn_16;
        transcolfunc = R_DrawTranslatedColumn_16;
        shadecolfunc = R_DrawShadeColumn_16;
        spanfunc = basespanfunc = R_DrawSpan_16;
    }
    else
        I_Error("unknown bytes per pixel mode %d\n", BytesPerPixel);

    setmodeneeded = 0;

    CONS_Debug(dbg::CAT_VIDEO, "R_Init: calling Recalc...\n");
    Recalc();
    CONS_Debug(dbg::CAT_VIDEO, "R_Init: done\n");
    CONS_Debug(dbg::CAT_VIDEO, "Video::SetMode: about to return from Recalc\n");
}

void R_Init8to16();

// Starts and initializes the video subsystem
void Video::Startup()
{
    if (game.dedicated)
        return;

    CONS_Printf("Initializing the video module...\n");

    I_StartupGraphics();

    modenum = 0;       // not exactly true, but doesn't matter here.
    // The size of the desktop until the config file is read. The mode list is that of the
    // screen, so no fixed number means a certain size.
    int dw = 0, dh = 0;
    I_GetDesktopResolution(dw, dh);
    setmodeneeded = I_GetVideoModeForSize(dw, dh) + 1;
    resetpaletteneeded = false;

    LoadPalette("PLAYPAL");
    SetPalette(0);

    // fab highcolor maps
    if (BytesPerPixel == 2)
    {
        CONS_Printf("\nInitHighColor...");
        R_Init8to16();
    }

    // create palette conversion colormaps if necessary (palette must be set!)
    materials.InitPaletteConversion();

    buffer = NULL;

    // Recalc();
    // A windowed mode stores its size as the player's choice. This one is not: left there,
    // CheckDefaultMode would take it for a size from the config file.
    const int chosen_width = cv_scr_width.value;
    const int chosen_height = cv_scr_height.value;
    SetMode();
    cv_scr_width.Set(chosen_width);
    cv_scr_height.Set(chosen_height);
    CONS_Debug(dbg::CAT_VIDEO, "Video::Startup: SetMode done\n");
}

// added:27-01-98: tell asm code the new rowbytes value.
void ASMCALL ASM_PatchRowBytes(int rowbytes);

void Video::RefreshUIScale()
{
    ui_scale_t hs = HudScaleCvar()->value > 0
                        ? UI_ScaleFromCvar(std::to_string(HudScaleCvar()->value), width, height, BASEVIDWIDTH, 42)
                        : UI_PickAspectScale(width, height, BASEVIDWIDTH, 42);
    const fixed_t menu_fixed = MenuScaleCvar()->Get();
    ui_scale_t ms = menu_fixed > 0
                        ? UI_ScaleFromCvar(std::to_string(menu_fixed.Float()), width, height, BASEVIDWIDTH, BASEVIDHEIGHT)
                        : UI_PickAspectScale(width, height, BASEVIDWIDTH, BASEVIDHEIGHT);
    hudx = hs.x > 0 ? hs.x : 1;
    hudy = hs.y > 0 ? hs.y : 1;
    menux = ms.x > 0 ? ms.x : 1;
    menuy = ms.y > 0 ? ms.y : 1;
    hud_ofsx = (width - BASEVIDWIDTH * hudx) / 2;
    menu_ofsx = (width - BASEVIDWIDTH * menux) / 2;
    menu_ofsy = (height - BASEVIDHEIGHT * menuy) / 2;
    if (hud_ofsx < 0)
        hud_ofsx = 0;
    if (menu_ofsx < 0)
        menu_ofsx = 0;
    if (menu_ofsy < 0)
        menu_ofsy = 0;
}

// Called after the video mode has changed
void Video::Recalc()
{
    CONS_Debug(dbg::CAT_VIDEO, "Video::Recalc: start\n");
    rowbytes = width * BytesPerPixel;

#ifdef USEASM
    // patch the asm code depending on vid buffer rowbytes
    ASM_PatchRowBytes(rowbytes);
#endif

    // scale 1,2,3 times in x and y the patches for the
    // menus and overlays... calculated once and for all
    // used by routines in v_video.c
    {
        fdupx = (float)width / BASEVIDWIDTH;
        fdupy = (float)height / BASEVIDHEIGHT;
        dupx = (int)fdupx;
        dupy = (int)fdupy;
        // baseratio = FixedDiv(height << FRACBITS, BASEVIDHEIGHT << FRACBITS); //Hurdler: not used
        // anymore
    }

    RefreshUIScale();

    // calculate centering offset for the scaled menu
    scaledofs = 0;
    centerofs = (((height % BASEVIDHEIGHT) / 2) * width) + (width % BASEVIDWIDTH) / 2;

    int i;

    if (rendermode != render_soft)
    {
        // hardware modes do not use screens[] pointers
        buffer = NULL;
        // be sure to cause a NULL read/write error so we detect it, in case of..
        for (i = 0; i < NUMSCREENS; i++)
            screens[i] = NULL;
    }
    else
    {
        // screens[0] points to the actual video surface, other screens to buffers we allocate
        // ourselves.
        screens[0] = direct;

        if (buffer)
            free(buffer);

        int screensize = width * height * BytesPerPixel;
        buffer = static_cast<byte *>(calloc(screensize * (NUMSCREENS - 1), 1));

        for (i = 1; i < NUMSCREENS; i++)
            screens[i] = buffer + (i - 1) * screensize;
    }

    // fuzzoffsets for the 'spectre' effect,... this is a quick hack
    R_RecalcFuzzOffsets();
    CONS_Debug(dbg::CAT_VIDEO, "Video::Recalc: after fuzzoffsets\n");

    // r_plane stuff : visplanes, openings, floorclip, ceilingclip, spanstart,
    //                 spanstop, yslope, distscale, cachedheight, cacheddistance,
    //                 cachedxstep, cachedystep
    //              -> allocated at the maximum vidsize, static.

    // r_main : xtoviewangle, allocated at the maximum size.
    // r_things : negonearray, screenheightarray allocated max. size.

    // scr_viewsize doesn't change, neither detailLevel, but the pixels
    // per screenblock is different now, since we've changed resolution.
    R_SetViewSize();
    CONS_Debug(dbg::CAT_VIDEO, "Video::Recalc: after SetViewSize\n");

    con.recalc = true;

    hud.st_palette = -1;

    // update automap because some screensize-dependent values
    // have to be calculated
    automap.Resize();
}

// Check for screen cmd-line parms : to force a resolution.
// Set the video mode to set at the 1st display loop (setmodeneeded)

void Video::CheckDefaultMode()
{
    // 0 means not set at the cmd-line
    int scr_forcex = 0;
    int scr_forcey = 0;

    int p = M_CheckParm("-width");
    if (p && p < myargc - 1)
        scr_forcex = atoi(myargv[p + 1]);

    p = M_CheckParm("-height");
    if (p && p < myargc - 1)
        scr_forcey = atoi(myargv[p + 1]);

    // Handle uninitialized resolution (when config file not found)
    if (cv_scr_width.value == 0)
        cv_scr_width.value = 320;
    if (cv_scr_height.value == 0)
        cv_scr_height.value = 200;

    // Default to desktop resolution if config is still at the defaults and no overrides are set
    if (!scr_forcex && !scr_forcey &&
        cv_scr_width.value == 320 && cv_scr_height.value == 200)
    {
        int dw = 0, dh = 0;
        I_GetDesktopResolution(dw, dh);
        if (dw > 0 && dh > 0)
        {
            cv_scr_width.value = dw;
            cv_scr_height.value = dh;
        }
    }

    if (scr_forcex && scr_forcey)
    {
        CONS_Debug(dbg::CAT_VIDEO, "Using resolution: %d x %d\n", scr_forcex, scr_forcey);
        // returns -1 if not found, thus will be 0 (no mode change) if not found
        setmodeneeded = I_GetVideoModeForSize(scr_forcex, scr_forcey) + 1;
    }
    else
    {
        CONS_Printf("Default resolution: %d x %d (%d bpp)\n",
                    cv_scr_width.value,
                    cv_scr_height.value,
                    cv_scr_depth.value);
        // see note above
        setmodeneeded = I_GetVideoModeForSize(cv_scr_width.value, cv_scr_height.value) + 1;
    }
}

// Make the current video mode the new default to be saved in the config file.
void Video::SetDefaultMode()
{
    // remember the default screen size
    cv_scr_width.Set(width);
    cv_scr_height.Set(height);
    cv_scr_depth.Set(BitsPerPixel);
    // CV_SetValue (&cv_fullscreen, !windowed); metzgermeister: unnecessary?
}

// keep a copy of the palette so that we can get the RGB
// value for a color index at any time.
void Video::LoadPalette(const char *lumpname)
{
    int i = fc.GetNumForName(lumpname);
    int palsize = fc.LumpLength(i) / 3;
    if (palette)
        Z_Free(palette);
    palette = static_cast<RGB_t *>(Z_Malloc(sizeof(RGB_t) * palsize, PU_STATIC, NULL));

    RGB_t *pal = static_cast<RGB_t *>(fc.CacheLumpNum(i, PU_DAVE));
    const byte *gamma_table = R_BuildGammaTable();
    for (i = 0; i < palsize; i++)
    {
        palette[i].r = gamma_table[pal[i].r];
        palette[i].g = gamma_table[pal[i].g];
        palette[i].b = gamma_table[pal[i].b];
    }

    Z_Free(pal);
}

// Set the current palette to use for palettized graphics
// (that is, most if not all of Doom's original graphics)
void Video::SetPalette(int palettenum)
{
    if (!palette)
        LoadPalette("PLAYPAL");

    currentpalette = palettenum;

    // PLAYPAL lump contains 14 different 256 color RGB palettes (28 for Hexen)

    if (rendermode == render_soft)
        I_SetPalette(&palette[palettenum * 256]);

    resetpaletteneeded = false;
}

// equivalent to LoadPalette(pal); SetPalette(0);
void Video::SetPaletteLump(const char *pal)
{
    LoadPalette(pal);
    currentpalette = 0;
    if (rendermode == render_soft)
        I_SetPalette(palette);
}

// returns the current palette
RGB_t *Video::GetCurrentPalette()
{
    if (!palette)
        return NULL;

    return &palette[currentpalette << 8];
}

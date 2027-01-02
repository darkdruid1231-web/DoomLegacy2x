// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: i_video.cpp 536 2009-06-29 06:46:13Z smite-meister $
//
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
/// \brief SDL video interface

#include "present.h"
#include "headless.h"
#include "m_argv.h"
#include <stdlib.h>
#include <string.h>
#include <vector>
#include <algorithm>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#undef far
#undef near
#endif

#include <limits.h>
#include <math.h>

#include <SDL3/SDL.h>

#include "command.h"
#include "doomdef.h"

#include "i_system.h"
#include "i_handover.h"
#include "i_video.h"
#include "m_menu.h"
#include <string>
#include "swdepth.h"

#include "m_argv.h"
#include "screen.h"
#include "safe/cstr.h"
#include "cvars.h"

#include "m_dll.h"

#include "hardware/oglhelpers.hpp"
#include "hardware/oglrenderer.hpp"

extern consvar_t cv_fullscreen; // for fullscreen support
extern consvar_t cv_aspectratio;

// VSync CVar
static CV_PossibleValue_t vsync_cons_t[] = {{0,"Off"},{1,"On"},{-1,"Adaptive"},{0,NULL}};
static void CV_VSync_OnChange();
consvar_t cv_vsync = {"vsync","On", CV_SAVE|CV_CALL, vsync_cons_t,
    CV_VSync_OnChange
};
static SDL_Renderer *sdlRenderer = NULL; ///< shows the picture of the software renderer

/// The software renderer's picture waits for the screen too.
static void SetRendererVSync()
{
    if (sdlRenderer && !SDL_SetRenderVSync(sdlRenderer, cv_vsync.value) && cv_vsync.value)
        SDL_SetRenderVSync(sdlRenderer, 1); // no adaptive one here
}

void I_SetGLVSync()
{
    if (!SDL_GL_SetSwapInterval(cv_vsync.value) && cv_vsync.value)
        SDL_GL_SetSwapInterval(1); // no adaptive one here
}

static void CV_VSync_OnChange()
{
    I_SetGLVSync();
    SetRendererVSync();
}

// MSAA CVar (applied before GL context creation; changing at runtime requires a vid restart)
static CV_PossibleValue_t msaa_cons_t[] = {{0,"Off"},{2,"2x"},{4,"4x"},{8,"8x"},{0,NULL}};
static void CV_MSAA_OnChange();
consvar_t cv_msaa = {"msaa","0", CV_SAVE|CV_CALL|CV_NOINIT, msaa_cons_t, CV_MSAA_OnChange};
static void CV_MSAA_OnChange()
{
    // the window has to be made anew
    if (rendermode == render_opengl)
        vid.setmodeneeded = I_GetVideoModeForSize(cv_scr_width.value, cv_scr_height.value) + 1;
}

// globals
OGLRenderer *oglrenderer = NULL;
rendermode_t rendermode = render_soft;

bool graphics_started = false;

#ifdef DYNAMIC_LINKAGE
static LegacyDLL OGL_renderer;
#endif

// SDL vars
static SDL_Window *sdlWindow = NULL;
static SDL_Texture *sdlTexture = NULL;
static SDL_Surface *vidSurface = NULL;
static SDL_Color localPalette[256];

// SDL has no display gamma, so the game applies it itself: here for software mode,
// in OGLRenderer::FinishFrame for OpenGL.
static float display_gamma[3] = {1.0f, 1.0f, 1.0f};
static Uint8 gamma_ramp[3][256];
static bool gamma_identity = true;

// Export window pointer for other modules (like i_system.cpp).
// In GL mode the active window is owned by oglrenderer, not sdlWindow.
SDL_Window* GetSDLWindow()
{
    if (rendermode == render_opengl && oglrenderer)
        return oglrenderer->GetScreen();
    return sdlWindow;
}

struct vidmode_t
{
    int w, h;
    char name[16];
};

static std::vector<vidmode_t> fullscreenModes;
static std::vector<vidmode_t> windowedModes;
static SDL_DisplayID modesDisplayIndex = 0;
static int modesAspectRatio = -1;

static SDL_DisplayID GetActiveDisplayIndex()
{
    SDL_Window *w = GetSDLWindow();
    if (w)
    {
        SDL_DisplayID id = SDL_GetDisplayForWindow(w);
        if (id)
            return id;
    }
    return SDL_GetPrimaryDisplay();
}

int I_AspectRatioOf(int w, int h)
{
    static const struct
    {
        int value;
        float ratio;
    } shapes[] = {{4, 4 / 3.0f},   {5, 5 / 4.0f},   {3, 3 / 2.0f},  {10, 16 / 10.0f},
                  {16, 16 / 9.0f}, {21, 21 / 9.0f}, {32, 32 / 9.0f}};
    if (h <= 0)
        return -1;
    for (const auto &s : shapes)
        if (fabsf(float(w) / h - s.ratio) <= 0.03f * s.ratio) // 1366x768 and 3840x1600 have the shape nearly
            return s.value;
    return -1;
}

static bool AspectRatioMatches(int w, int h)
{
    return h > 0 && (cv_aspectratio.value == 0 || I_AspectRatioOf(w, h) == cv_aspectratio.value);
}

static void AddUniqueMode(std::vector<vidmode_t> &list, int w, int h)
{
    if (w <= 0 || h <= 0)
        return;
    for (size_t i = 0; i < list.size(); i++)
    {
        if (list[i].w == w && list[i].h == h)
            return;
    }
    vidmode_t m;
    m.w = w;
    m.h = h;
    sprintf(m.name, "%dx%d", m.w, m.h);
    list.push_back(m);
}

static void BuildDisplayModeLists()
{
    SDL_DisplayID display = GetActiveDisplayIndex();
    if (display == modesDisplayIndex &&
        modesAspectRatio == cv_aspectratio.value &&
        !fullscreenModes.empty())
        return;

    modesDisplayIndex = display;
    modesAspectRatio = cv_aspectratio.value;
    fullscreenModes.clear();
    windowedModes.clear();

    int num = 0;
    SDL_DisplayMode **modes = SDL_GetFullscreenDisplayModes(display, &num);

    std::vector<vidmode_t> raw;
    raw.reserve(num);
    for (int i = 0; modes && i < num; i++)
    {
        vidmode_t m;
        m.w = modes[i]->w;
        m.h = modes[i]->h;
        sprintf(m.name, "%dx%d", m.w, m.h);
        raw.push_back(m);
    }
    SDL_free(modes);

    std::sort(raw.begin(), raw.end(), [](const vidmode_t &a, const vidmode_t &b) {
        if (a.w != b.w) return a.w < b.w;
        return a.h < b.h;
    });

    raw.erase(std::unique(raw.begin(), raw.end(), [](const vidmode_t &a, const vidmode_t &b) {
        return a.w == b.w && a.h == b.h;
    }), raw.end());

    for (size_t i = 0; i < raw.size(); i++)
    {
        if (AspectRatioMatches(raw[i].w, raw[i].h))
            fullscreenModes.push_back(raw[i]);
    }

    int usable_w = 0;
    int usable_h = 0;
    SDL_Rect usable;
    if (SDL_GetDisplayUsableBounds(display, &usable))
    {
        usable_w = usable.w;
        usable_h = usable.h;
    }
    else if (const SDL_DisplayMode *dm = SDL_GetDesktopDisplayMode(display))
    {
        usable_w = dm->w;
        usable_h = dm->h;
    }

    for (size_t i = 0; i < raw.size(); i++)
    {
        if (AspectRatioMatches(raw[i].w, raw[i].h))
        {
            if (usable_w > 0 && usable_h > 0)
            {
                if (raw[i].w <= usable_w && raw[i].h <= usable_h)
                    AddUniqueMode(windowedModes, raw[i].w, raw[i].h);
            }
            else
            {
                AddUniqueMode(windowedModes, raw[i].w, raw[i].h);
            }
        }
    }

    // Always include the desktop resolution for windowed mode if it fits.
    if (const SDL_DisplayMode *dm = SDL_GetDesktopDisplayMode(display))
    {
        if (AspectRatioMatches(dm->w, dm->h) &&
            (usable_w == 0 || (dm->w <= usable_w && dm->h <= usable_h)))
            AddUniqueMode(windowedModes, dm->w, dm->h);
    }

    // Add common windowed sizes so typical resolutions appear even if not in the mode list.
    const int common_modes[][2] = {
        {640, 400},
        {640, 480},
        {800, 600},
        {960, 540},
        {960, 600},
        {1024, 576},
        {1024, 640},
        {1024, 768},
        {1152, 864},
        {1280, 720},
        {1280, 800},
        {1360, 768},
        {1366, 768},
        {1440, 900},
        {1600, 900},
        {1680, 1050},
        {1920, 1080},
        {1920, 1200},
        {2560, 1080},
        {2560, 1440},
        {2560, 1600},
        {3440, 1440},
        {3840, 2160},
    };
    for (size_t i = 0; i < sizeof(common_modes) / sizeof(common_modes[0]); i++)
    {
        int w = common_modes[i][0];
        int h = common_modes[i][1];
        if (!AspectRatioMatches(w, h))
            continue;
        if (usable_w > 0 && usable_h > 0)
        {
            if (w > usable_w || h > usable_h)
                continue;
        }
        AddUniqueMode(windowedModes, w, h);
    }

    std::sort(windowedModes.begin(), windowedModes.end(), [](const vidmode_t &a, const vidmode_t &b) {
        if (a.w != b.w) return a.w < b.w;
        return a.h < b.h;
    });

    // Fallback if no windowed modes fit (shouldn't happen, but be safe).
    if (windowedModes.empty() && !fullscreenModes.empty())
        windowedModes.push_back(fullscreenModes.front());
}

static void ApplySoftwareBpp()
{
    // 8 bits unless highcolor is asked for, see swdepth.h
    vid.BitsPerPixel = swdepth::SoftwareBitsPerPixel(cv_scr_depth.value);
    vid.BytesPerPixel = vid.BitsPerPixel / 8;
}

//
// I_StartFrame
//
void I_StartFrame()
{
    if (render_soft != rendermode)
        oglrenderer->StartFrame();
}

//
// I_OsPolling
//
void I_OsPolling()
{
    if (!graphics_started)
        return;

    I_GetEvent();
}

//
// I_FinishUpdate
//
void I_FinishUpdate()
{
    if (rendermode == render_soft)
    {
        // In SDL2 software mode, convert surface to ARGB and render
        if (vidSurface && sdlRenderer && sdlTexture)
        {
            // We need to convert surface (indexed8 or RGB565) to ARGB8888
            // Create a temporary buffer for conversion if needed
            static Uint32 *convertBuffer = NULL;
            static int convertWidth = 0;
            static int convertHeight = 0;

            int width = vid.width;
            int height = vid.height;

            // The drawers write a packed picture, one row of vid.width pixels. SDL often
            // pads the surface pitch to 4 bytes, so reading with that pitch shears the
            // picture when the width is not a multiple of 4 (Galaxy S22 Ultra Auto sizes
            // 1158 and 1234, and desktop 1366).
            Uint8 *srcPixels = (Uint8 *)vidSurface->pixels;
            const int pitch = width * (vidSurface->format == SDL_PIXELFORMAT_INDEX8 ? 1 : 2);

            // Reallocate buffer if size changed
            if (convertBuffer == NULL || convertWidth != width || convertHeight != height)
            {
                free(convertBuffer);
                convertBuffer = (Uint32 *)malloc(width * height * sizeof(Uint32));
                convertWidth = width;
                convertHeight = height;
            }

            if (vidSurface->format == SDL_PIXELFORMAT_INDEX8)
            {
                // Convert indexed to ARGB using the palette
                for (int y = 0; y < height; y++)
                {
                    Uint8 *srcRow = srcPixels + y * pitch;
                    Uint32 *dstRow = convertBuffer + y * width;
                    for (int x = 0; x < width; x++)
                    {
                        Uint8 index = srcRow[x];
                        SDL_Color col = localPalette[index];
                        dstRow[x] = (col.a << 24) | (col.r << 16) | (col.g << 8) | col.b;
                    }
                }
            }
            else if (SDL_BYTESPERPIXEL(vidSurface->format) == 2) // RGB555: BitsPerPixel is 15
            {
                // Convert RGB555 (5:5:5, the highcolor drawers' format) to ARGB8888
                for (int y = 0; y < height; y++)
                {
                    Uint16 *srcRow = (Uint16 *)(srcPixels + y * pitch);
                    Uint32 *dstRow = convertBuffer + y * width;
                    for (int x = 0; x < width; x++)
                    {
                        Uint16 p = srcRow[x];
                        Uint8 r = (Uint8)((p >> 10) & 0x1F);
                        Uint8 g = (Uint8)((p >> 5) & 0x1F);
                        Uint8 b = (Uint8)(p & 0x1F);
                        // Expand to 8-bit
                        r = (r << 3) | (r >> 2);
                        g = (g << 3) | (g >> 2);
                        b = (b << 3) | (b >> 2);
                        dstRow[x] = 0xFF000000 | (r << 16) | (g << 8) | b;
                    }
                }
            }

            if (!gamma_identity)
            {
                for (int i = 0; i < width * height; i++)
                {
                    const Uint32 p = convertBuffer[i];
                    convertBuffer[i] = 0xFF000000 | (gamma_ramp[0][(p >> 16) & 0xFF] << 16) |
                                       (gamma_ramp[1][(p >> 8) & 0xFF] << 8) | gamma_ramp[2][p & 0xFF];
                }
            }

            SDL_UpdateTexture(sdlTexture, NULL, convertBuffer, width * sizeof(Uint32));
            SDL_RenderClear(sdlRenderer);
            SDL_RenderTexture(sdlRenderer, sdlTexture, NULL, NULL);
            SDL_RenderPresent(sdlRenderer);
        }
    }
    else if (oglrenderer != NULL)
        oglrenderer->FinishFrame();

    I_GetEvent();
}

//
// I_SetPalette
//
void R_Set8to16(const RGB_t *palette); // r_data.cpp

void I_SetPalette(RGB_t *palette)
{
    for (int i = 0; i < 256; i++)
    {
        localPalette[i].r = palette[i].r;
        localPalette[i].g = palette[i].g;
        localPalette[i].b = palette[i].b;
        localPalette[i].a = 255; // Fully opaque
    }

    // highcolor: the 3D and 2D drawers write color8to16[index], so a palette change (pain and
    // pickup flashes, gamma) must be reflected there.  5:5:5, as I_FinishUpdate expects.
    if (vid.BytesPerPixel == 2)
        R_Set8to16(palette);
}

void I_SetGamma(float r, float g, float b)
{
    // 1.0 is identity. Not part of the frame: screenshots do not show it, which is
    // also how 1.48.18's SDL_SetGamma behaves.
    const float gamma[3] = {r, g, b};
    gamma_identity = true;
    for (int c = 0; c < 3; c++)
    {
        display_gamma[c] = gamma[c] > 0.f ? gamma[c] : 1.0f;
        if (display_gamma[c] != 1.0f)
            gamma_identity = false;
        for (int i = 0; i < 256; i++)
            gamma_ramp[c][i] = static_cast<Uint8>(
                std::min(65535.0, pow(i / 256.0, 1.0 / display_gamma[c]) * 65535.0 + 0.5) / 256);
    }
}

bool I_GetGamma(float rgb[3])
{
    for (int c = 0; c < 3; c++)
        rgb[c] = display_gamma[c];
    return !gamma_identity;
}

// All three display modes (Windowed/Fullscreen/Borderless) share the same resolution list.
int I_NumVideoModes()
{
    BuildDisplayModeLists();
    if (cv_fullscreen.value == 1)
        return (int)fullscreenModes.size();
    return (int)windowedModes.size();
}

std::vector<videosize_t> I_VideoSizes(int dispmode)
{
    // the lists are of the shape that the classic menus have chosen
    const int shape = cv_aspectratio.value;
    cv_aspectratio.value = 0;
    BuildDisplayModeLists();
    std::vector<vidmode_t> list = dispmode == 1 ? fullscreenModes : windowedModes;
    if (dispmode == 2)
    {
        // the picture is enlarged there: anything that is not larger than the screen
        for (const vidmode_t &m : fullscreenModes)
            AddUniqueMode(list, m.w, m.h);
        int w = 0, h = 0;
        I_GetDesktopResolution(w, h);
        AddUniqueMode(list, w, h);
#ifdef __ANDROID__
        for (int halves = 3; halves <= 6 && h * 2 / halves >= 400; halves++) // of the screen's own shape
            AddUniqueMode(list, w * 2 / halves & ~1, h * 2 / halves & ~1);
#endif
        list.erase(std::remove_if(list.begin(), list.end(),
                                  [=](const vidmode_t &m) { return m.w > w || m.h > h; }), list.end());
    }
    cv_aspectratio.value = shape;
    std::vector<videosize_t> r;
    for (const vidmode_t &m : list)
        r.push_back({m.w, m.h});
    return r;
}

const char *I_GetVideoModeName(unsigned n)
{
    BuildDisplayModeLists();
    const std::vector<vidmode_t> &list =
        (cv_fullscreen.value == 1) ? fullscreenModes : windowedModes;
    if (n >= list.size())
        return NULL;
    return list[n].name;
}

int I_GetVideoModeForSize(int w, int h)
{
    BuildDisplayModeLists();
    const std::vector<vidmode_t> &list =
        (cv_fullscreen.value == 1) ? fullscreenModes : windowedModes;
    if (list.empty())
        return 0;
    for (size_t i = 0; i < list.size(); i++)
    {
        if (list[i].w == w && list[i].h == h)
            return (int)i;
    }
    // No exact match — return the closest resolution by area
    int best = 0;
    long long bestDiff = LLONG_MAX;
    long long target = (long long)w * h;
    for (size_t i = 0; i < list.size(); i++)
    {
        long long diff = llabs((long long)list[i].w * list[i].h - target);
        if (diff < bestDiff)
        {
            bestDiff = diff;
            best = (int)i;
        }
    }
    return best;
}

void I_GetDesktopResolution(int &w, int &h)
{
    if (const SDL_DisplayMode *dm = SDL_GetDesktopDisplayMode(GetActiveDisplayIndex()))
    {
        w = dm->w;
        h = dm->h;
        return;
    }
    w = 640;
    h = 480;
}

void I_GetDisplayUsableBounds(int &w, int &h)
{
    SDL_Rect r;
    if (SDL_GetDisplayUsableBounds(GetActiveDisplayIndex(), &r))
    {
        w = r.w;
        h = r.h;
        return;
    }
    I_GetDesktopResolution(w, h);
}

// -framedump stays windowed and, when -width/-height are given, uses that size
// even if it is not in the desktop mode list (320x200). Software and OpenGL.
static bool FrameDumpCapture()
{
    return M_CheckParm("-framedump") != 0;
}

// How the window fills the screen: 0 windowed, 1 fullscreen at w x h, 2 borderless
// at the desktop resolution.
void I_SetWindowFullscreen(SDL_Window *win, int dispmode, int w, int h)
{
    if (dispmode != 1 && dispmode != 2)
        return;
    SDL_DisplayMode mode;
    if (dispmode == 1 &&
        SDL_GetClosestFullscreenDisplayMode(SDL_GetDisplayForWindow(win), w, h, 0.0f, false, &mode))
        SDL_SetWindowFullscreenMode(win, &mode);
    else
        SDL_SetWindowFullscreenMode(win, NULL);
    SDL_SetWindowFullscreen(win, true);
    SDL_SyncWindow(win);
}

/// How far the window reaches over the top of its screen, see I_StayOnDesktop().
static const int OVER_THE_TOP = 1;

#ifdef _WIN32
/// The window and the screen it is on, in pixels.  False if it does not fill the screen.
static bool FullscreenRects(SDL_Window *win, HWND &hwnd, RECT &window, RECT &monitor)
{
    const SDL_WindowFlags flags = SDL_GetWindowFlags(win);
    if (!(flags & SDL_WINDOW_FULLSCREEN) || (flags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)))
        return false;
    hwnd = HWND(SDL_GetPointerProperty(SDL_GetWindowProperties(win), SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL));
    MONITORINFO info;
    info.cbSize = sizeof(info);
    if (!hwnd || IsIconic(hwnd) || !GetWindowRect(hwnd, &window) ||
        !GetMonitorInfo(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &info))
        return false;
    monitor = info.rcMonitor;
    return true;
}
#endif

void I_StayOnDesktop(SDL_Window *win)
{
#ifdef _WIN32
    HWND hwnd;
    RECT w{}, m{};
    if (!FullscreenRects(win, hwnd, w, m) || !EqualRect(&w, &m))
        return;
    SetWindowPos(hwnd, NULL, m.left, m.top - OVER_THE_TOP, m.right - m.left, m.bottom - m.top + OVER_THE_TOP,
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
#endif
}

int I_RowsOffScreen(SDL_Window *win)
{
#ifdef _WIN32
    HWND hwnd;
    RECT w{}, m{};
    if (FullscreenRects(win, hwnd, w, m) && w.top == m.top - OVER_THE_TOP && w.bottom == m.bottom)
        return OVER_THE_TOP;
#endif
    return 0;
}

static const int AS_IT_IS = -1; ///< a display mode for I_OpenWindow()
static const char WINDOW_FORMAT[] = "doomlegacy.format";

static videosize_t SizeOf(SDL_Window *win)
{
    videosize_t size = {0, 0};
    SDL_GetWindowSize(win, &size.w, &size.h);
    return size;
}

/// A game that comes after another opens its picture before it has read the settings, which are those of
/// the game before.  Until then the window stays as it is: true, and its size in vid.
static bool WindowOfBefore()
{
    if (!I_HandoverPending() || cv_scr_depth.value)
        return false;
    SDL_Window *w = I_TheWindow();
    if (!w)
        return false;
    const videosize_t size = SizeOf(w);
    vid.width = size.w;
    vid.height = size.h - I_RowsOffScreen(w);
    return true;
}

SDL_Window *I_OpenWindow(int dispmode, int w, int h, uint64_t flags, std::string format)
{
    SDL_Window *win = I_TheWindow();
    if (win)
    {
        const char *has = SDL_GetStringProperty(SDL_GetWindowProperties(win), WINDOW_FORMAT, "");
        if (SDL_strncmp(has, format.c_str(), format.size()) || (SDL_GetWindowFlags(win) & SDL_WINDOW_HIDDEN))
        {
            SDL_DestroyWindow(win); // it was for other settings
            win = NULL;
        }
    }

    if (!win)
    {
        flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY | (I_HandoverHidden() ? SDL_WINDOW_HIDDEN : 0);
        win = SDL_CreateWindow("Doom Legacy", w, h, flags);
        if (!win)
            return NULL;
        SDL_SetStringProperty(SDL_GetWindowProperties(win), WINDOW_FORMAT, format.c_str());
    }
    else if (dispmode == 0)
    {
        SDL_SetWindowFullscreen(win, false);
        SDL_SyncWindow(win);
        SDL_SetWindowResizable(win, (flags & SDL_WINDOW_RESIZABLE) != 0);
        const videosize_t old = SizeOf(win);
        if (old.w == w && old.h == h)
            return win; // and stays where the player has put it
        SDL_SetWindowSize(win, w, h);
    }
    else
        return win;
    SDL_SetWindowPosition(win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    I_HandoverPlace(win);
    SDL_SyncWindow(win);
    return win;
}

// Makes the software mode window and what draws into it, at vid.width x vid.height.
static bool CreateSoftwareWindow(int dispmode, SDL_WindowFlags windowFlags)
{
    int w = vid.width, h = vid.height;
    if (dispmode == 2)
        I_GetDesktopResolution(w, h);
    sdlWindow = I_OpenWindow(dispmode, w, h, windowFlags, "software");
    if (sdlWindow == NULL)
        return false;
    I_SetWindowFullscreen(sdlWindow, dispmode, vid.width, vid.height);

    sdlRenderer = SDL_CreateRenderer(sdlWindow,
        (headless::Active() || FrameDumpCapture()) ? SDL_SOFTWARE_RENDERER : NULL);
    if (sdlRenderer == NULL)
        return false;
    if (!headless::Active() && !FrameDumpCapture())
        SetRendererVSync();

    sdlTexture = SDL_CreateTexture(sdlRenderer, SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING, vid.width, vid.height);
    if (sdlTexture == NULL)
        return false;
    if (!PresentSetup(sdlRenderer, sdlTexture, vid.width, vid.height))
        return false;

    // Surface for direct pixel access: paletted 8-bit for classic mode, 5:5:5 (what the
    // highcolor drawers write) for highcolor. I_FinishUpdate converts it.
    vidSurface = SDL_CreateSurface(vid.width, vid.height,
        vid.BitsPerPixel <= 8 ? SDL_PIXELFORMAT_INDEX8 : SDL_PIXELFORMAT_XRGB1555);
    if (vidSurface == NULL || vidSurface->pixels == NULL)
        return false;

    vid.direct = static_cast<byte *>(vidSurface->pixels);
    // Link screens[0] to direct like Recalc() does for software mode
    // (there is no vid.SetMode() call, so it is set here)
    vid.screens[0] = vid.direct;
    return true;
}

#ifdef __ANDROID__
// Phones have far more pixels than the software renderer can fill: a part of them, enlarged
consvar_t cv_borderless_size = {"borderlesssize", "Auto", CV_SAVE, NULL};
#else
consvar_t cv_borderless_size = {"borderlesssize", "Screen", CV_SAVE, NULL};
#endif

/// The size named by borderlesssize, for a screen of \p sw x \p sh.  False: all of the screen.
static bool BorderlessSize(int sw, int sh, int &w, int &h)
{
    if (!safe::strcasecmp(cv_borderless_size.str, "Auto"))
    {
        const int halves = max(2, (2 * sh + 599) / 600); // no more than 600 rows
        w = sw * 2 / halves & ~1;
        h = sh * 2 / halves & ~1;
        return true;
    }
    return sscanf(cv_borderless_size.str, "%dx%d", &w, &h) == 2;
}
static bool stretched = false;

bool I_PictureStretched() { return stretched; }

int I_SetVideoMode(int modeNum)
{
    vid.modenum = modeNum;

    int dispmode = FrameDumpCapture() ? 0 : cv_fullscreen.value; // 0=Windowed, 1=Fullscreen, 2=Borderless

    BuildDisplayModeLists();

    if (rendermode == render_soft)
        ApplySoftwareBpp();

    int log_bpp = (rendermode == render_soft) ? vid.BitsPerPixel : cv_scr_depth.value;

    stretched = false;
    if (dispmode == 2)
    {
        // Borderless: the window has the desktop resolution, a smaller picture is enlarged to it
        int w = 0, h = 0;
        I_GetDesktopResolution(vid.width, vid.height);
#ifdef __ANDROID__
        // OpenGL fills the phone. Software still draws a part of it and enlarges that.
        const bool shrink = rendermode != render_opengl;
#else
        const bool shrink = true;
#endif
        if (shrink && BorderlessSize(vid.width, vid.height, w, h) && w >= BASEVIDWIDTH && h >= BASEVIDHEIGHT &&
            w <= vid.width && h <= vid.height)
        {
            stretched = w != vid.width || h != vid.height;
            vid.width = w;
            vid.height = h;
        }
        CONS_Debug(dbg::CAT_VIDEO, "I_SetVideoMode: borderless %d x %d (%d bpp)\n",
                    vid.width, vid.height, log_bpp);
    }
    else
    {
        const std::vector<vidmode_t> &list =
            (dispmode == 1) ? fullscreenModes : windowedModes;
        int idx = modeNum;
        if (idx < 0) idx = 0;
        if (list.empty())
        {
            I_GetDesktopResolution(vid.width, vid.height);
        }
        else
        {
            if (idx >= (int)list.size())
                idx = (int)list.size() - 1;
            vid.width  = list[idx].w;
            vid.height = list[idx].h;
        }

        if (dispmode == 0)
        {
            // Windowed: clamp to usable bounds so the title bar stays visible.
            int usable_w = 0, usable_h = 0;
            I_GetDisplayUsableBounds(usable_w, usable_h);
            if (usable_w > 0 && usable_h > 0)
            {
                if (vid.width > usable_w)
                    vid.width = usable_w;
                if (vid.height > usable_h)
                    vid.height = usable_h;
            }

            if (vid.width != cv_scr_width.value || vid.height != cv_scr_height.value)
            {
                cv_scr_width.Set(vid.width);
                cv_scr_height.Set(vid.height);
            }
        }

        const char *tag = (dispmode == 1) ? "fullscreen" : "windowed";
        CONS_Debug(dbg::CAT_VIDEO, "I_SetVideoMode: %s %d x %d (%d bpp)\n",
                    tag, vid.width, vid.height, log_bpp);
    }

    if (WindowOfBefore())
        dispmode = AS_IT_IS;

    if (FrameDumpCapture())
    {
        int pw = M_CheckParm("-width");
        int ph = M_CheckParm("-height");
        if (pw && ph && pw + 1 < myargc && ph + 1 < myargc)
        {
            int w = atoi(myargv[pw + 1]);
            int h = atoi(myargv[ph + 1]);
            if (w >= 32 && h >= 32 && w <= MAXVIDWIDTH && h <= MAXVIDHEIGHT)
            {
                vid.width = w;
                vid.height = h;
                CONS_Debug(dbg::CAT_VIDEO, "I_SetVideoMode: framedump %d x %d\n", vid.width, vid.height);
            }
        }
    }

    if (rendermode == render_soft)
    {
        // Destroy old window, renderer, texture and surface
        if (vidSurface)
        {
            SDL_DestroySurface(vidSurface);
            vidSurface = NULL;
        }
        if (sdlTexture)
        {
            SDL_DestroyTexture(sdlTexture);
            sdlTexture = NULL;
        }
        if (sdlRenderer)
        {
            SDL_DestroyRenderer(sdlRenderer);
            sdlRenderer = NULL;
        }
        sdlWindow = NULL; // I_OpenWindow finds it

        if (!CreateSoftwareWindow(dispmode, dispmode == 0 ? SDL_WINDOW_RESIZABLE : 0))
            I_Error("Could not set vidmode: %s\n", SDL_GetError());
        vid.direct[0] = 1;
    }
    else
    {
        if (!oglrenderer->InitVideoMode(vid.width, vid.height, dispmode))
        {
#ifdef __ANDROID__
            CONS_Printf("OpenGL ES could not start (%s), using the software renderer.\n", SDL_GetError());
            delete oglrenderer;
            oglrenderer = NULL;
            rendermode = render_soft;
            ApplySoftwareBpp();
            sdlWindow = NULL;
            if (!CreateSoftwareWindow(dispmode, 0))
                I_Error("Could not set vidmode: %s\n", SDL_GetError());
            vid.direct[0] = 1;
#else
            I_Error("Could not set OpenGL vidmode.\n");
#endif
        }
    }

    // Flush stale SDL events (resize, focus, etc.) generated during window
    // creation so they don't confuse the input system this frame.
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_JOYSTICK_AXIS_MOTION - 1); // not the devices

    I_StartupMouse(); // grabs mouse and keyboard input if necessary

    return 1;
}

void I_WindowToScreen(float &x, float &y)
{
    if (rendermode == render_opengl)
    {
        if (stretched)
        {
            // as DrawStretchPass() puts it
            int w = 0, h = 0;
            I_GetDesktopResolution(w, h);
            const float scale = std::min(float(w) / vid.width, float(h) / vid.height);
            const float across = vid.width * scale / w, down = vid.height * scale / h;
            x = (x - (1 - across) / 2) / across;
            y = (y - (1 - down) / 2) / down;
        }
        x *= vid.width;
        y *= vid.height;
        return;
    }
    const videosize_t size = SizeOf(sdlWindow);
    SDL_RenderCoordinatesFromWindow(sdlRenderer, x * size.w, y * size.h, &x, &y);
}

void I_WindowToMenu(float &x, float &y)
{
    if (rendermode == render_opengl)
    {
        oglrenderer->WindowToMenu(x, y);
        return;
    }
    I_WindowToScreen(x, y);
    // where Menu::Drawer puts it: the classic menu's aspect-correct scale
    vid.RefreshUIScale();
    x = (x - vid.menu_ofsx) / float(vid.menux > 0 ? vid.menux : 1);
    y = (y - vid.menu_ofsy) / float(vid.menuy > 0 ? vid.menuy : 1);
}

static CV_PossibleValue_t renderer_cons_t[] = {{0, "Default"}, {1, "Software"}, {2, "OpenGL"}, {0, NULL}};
static void Renderer_OnChange();
consvar_t cv_renderer = {"renderer", "Default", CV_CALL | CV_NOINIT, renderer_cons_t, Renderer_OnChange};
static std::string renderer_file;
static int renderer_choice = 0; ///< as in renderer_cons_t

void I_LoadRendererChoice(const char *filename)
{
    renderer_file = filename;
    renderer_choice = 0;
    char word[16] = "";
    if (FILE *f = fopen(filename, "r"))
    {
        if (fscanf(f, "%15s", word) == 1)
            for (int i = 1; i <= 2; i++)
                if (!strcasecmp(word, renderer_cons_t[i].strvalue))
                    renderer_choice = i;
        fclose(f);
    }
}

void I_RegisterRendererVar()
{
    cv_renderer.defaultvalue = renderer_cons_t[renderer_choice].strvalue; // what was chosen earlier
    cv_renderer.Reg();
}

/// What the menu's choice comes to on this computer.
static bool ChosenOpenGL()
{
#ifdef __ANDROID__
    return renderer_choice != 1; // Default and OpenGL; Software is 1
#else
    return renderer_choice ? renderer_choice == 2 : I_OnSteamDeck();
#endif
}

static void Renderer_OnChange()
{
    renderer_choice = cv_renderer.value;
    FILE *f = fopen(renderer_file.c_str(), "w");
    if (!f)
    {
        CONS_Printf("Could not save the renderer in %s.\n", renderer_file.c_str());
        return;
    }
    fprintf(f, "%s\n", cv_renderer.str);
    fclose(f);

    const bool opengl = ChosenOpenGL();
    if (opengl == (rendermode == render_opengl))
        return; // it is what is running
    const char *other = opengl ? "-software" : "-opengl"; // a switch goes before the choice
    std::string text = opengl ? "OpenGL" : "The software renderer";
    if (M_CheckParm(other))
        text += std::string(" will be used when the\ngame is started without ") + other + ".";
    else
        text += " will be used\nthe next time the game starts.";
    CONS_Message("%s\n", text.c_str());
    if (Menu::active)
        M_StartMessage((text + "\n\nPress a key").c_str());
}

bool I_WantOpenGL()
{
    if (M_CheckParm("-opengl"))
        return true;
    // frame dumps have always been of the software renderer unless told otherwise
    if (M_CheckParm("-software") || M_CheckParm("-dedicated") || M_CheckParm("-headless") ||
        FrameDumpCapture())
        return false;
    return ChosenOpenGL();
}

/// Can a window with OpenGL be opened at all?
static bool OpenGLWorks()
{
#ifdef __ANDROID__
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#endif
    SDL_Window *win = SDL_CreateWindow("Doom Legacy", 320, 200, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    SDL_GLContext ctx = win ? SDL_GL_CreateContext(win) : NULL;
    const bool works = ctx != NULL;
    if (ctx)
        SDL_GL_DestroyContext(ctx);
    if (win)
        SDL_DestroyWindow(win);
    return works;
}

bool I_StartupGraphics()
{
    if (graphics_started)
        return true;

    // Get desktop display mode for reference
    if (!SDL_GetDesktopDisplayMode(GetActiveDisplayIndex()))
    {
        CONS_Printf("Could not get desktop display mode: %s\n", SDL_GetError());
        return false;
    }

    BuildDisplayModeLists();

    vid.BytesPerPixel = 1;
    vid.BitsPerPixel = 8;

    // default resolution
    vid.width = BASEVIDWIDTH;
    vid.height = BASEVIDHEIGHT;

    const bool before = WindowOfBefore();

    bool opengl = I_WantOpenGL();
    if (opengl && !M_CheckParm("-opengl") && !OpenGLWorks())
    {
        CONS_Message("OpenGL does not work here (%s), using the software renderer.\n", SDL_GetError());
        opengl = false;
    }

    if (opengl)
    {
        // OpenGL mode
        rendermode = render_opengl;
        oglrenderer = new OGLRenderer;
    }
    else
    {
        // software mode - create window and use software renderer
        rendermode = render_soft;
        ApplySoftwareBpp();
        CONS_Printf("I_StartupGraphics: windowed %d x %d x %d bpp\n",
                    vid.width,
                    vid.height,
                    vid.BitsPerPixel);

        const int dispmode = before ? AS_IT_IS : FrameDumpCapture() ? 0 : cv_fullscreen.value;
        if (!CreateSoftwareWindow(dispmode, 0))
        {
            CONS_Printf("Could not create window: %s\n", SDL_GetError());
            return false;
        }
    }

    SDL_HideCursor();
    I_StartupMouse(); // grab mouse and keyboard input if needed

    graphics_started = true;

    return true;
}

void I_ShutdownGraphics(bool keep_window)
{
    // was graphics initialized anyway?
    if (!graphics_started)
        return;

    if (rendermode == render_soft)
    {
        if (vidSurface)
        {
            SDL_DestroySurface(vidSurface);
            vidSurface = NULL;
        }
        if (sdlTexture)
        {
            SDL_DestroyTexture(sdlTexture);
            sdlTexture = NULL;
        }
        if (sdlRenderer)
        {
            SDL_DestroyRenderer(sdlRenderer);
            sdlRenderer = NULL;
        }
        if (sdlWindow && !keep_window)
            SDL_DestroyWindow(sdlWindow);
        sdlWindow = NULL;
    }
    else
    {
        if (keep_window)
            oglrenderer->LeaveWindow();
        delete oglrenderer;
        oglrenderer = NULL;

#ifdef DYNAMIC_LINKAGE
        if (ogl_handle)
            CloseDLL(ogl_handle);
#endif
    }
    if (!keep_window)
        SDL_Quit();
}

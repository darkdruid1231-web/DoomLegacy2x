// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: i_video.h 498 2007-10-06 21:30:23Z smite-meister $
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
/// \brief Video system interface.

#ifndef i_video_h
#define i_video_h 1

#include <stdint.h>

#include <string>
#include <vector>
#include "doomtype.h"

enum rendermode_t
{
    render_soft = 1,
    render_opengl = 2
};

extern rendermode_t rendermode;

/// Start with OpenGL?  -opengl and -software say so, then the choice made in the menu; without
/// any of them only a Steam Deck does.
bool I_WantOpenGL();
/// The renderer chosen in the menu has a file of its own: it decides which config file is read.
void I_LoadRendererChoice(const char *filename);
bool I_StartupGraphics();
/// \p keep_window: for the next game, see i_engine.h.
void I_ShutdownGraphics(bool keep_window = false);

void I_SetPalette(RGB_t *palette);          // Takes full 8 bit values.
void I_SetGamma(float r, float g, float b); // Set display gamma exponents.
bool I_GetGamma(float rgb[3]); // the same, false while they are all 1.0
/// From a place in the window (0 to 1, down and right) to the pixels of the picture.
void I_WindowToScreen(float &x, float &y);
/// From a place in the window (0 to 1, down and right) to the 320x200 the menu is drawn in.
void I_WindowToMenu(float &x, float &y);
struct SDL_Window;
/// 0 windowed, 1 fullscreen at w x h, 2 borderless at the desktop resolution.
void I_SetWindowFullscreen(SDL_Window *win, int dispmode, int w, int h);
/// A window for the picture: the one that is there, if its format begins with \p format, else a new one
/// with \p flags.  Programs that share or record the window lose it when it is another one.
SDL_Window *I_OpenWindow(int dispmode, int w, int h, uint64_t flags, std::string format);
/// For a window with OpenGL, before each picture is shown.  Windows drivers send the pictures of an OpenGL
/// window that covers a screen exactly straight to the screen, past the desktop.  Programs that share or
/// record the window (Discord, OBS) then see none of them.  So it reaches one row over the top.
void I_StayOnDesktop(SDL_Window *win);
/// How many rows that is now.  They are the last ones for GL, and nothing is drawn there.
int I_RowsOffScreen(SDL_Window *win);

int I_SetVideoMode(int modenum);
void I_SetGLVSync(); ///< as cv_vsync says
int I_NumVideoModes();
const char *I_GetVideoModeName(unsigned modenum);
int I_GetVideoModeForSize(int w, int h);

/// The shape of a picture, as a value of the variable aspectratio: 4 for 4:3, 5 for 5:4, 3 for 3:2, 10 for
/// 16:10, 16 for 16:9, 21 for 21:9, 32 for 32:9.  -1 for any other.
int I_AspectRatioOf(int w, int h);

struct videosize_t
{
    int w, h;
};
/// Every resolution this screen has in a display mode (a value of the variable fullscreen), of all shapes.
std::vector<videosize_t> I_VideoSizes(int dispmode);
/// The size of the picture in a borderless window, "1280x720" or anything else for that of the screen.
extern struct consvar_t cv_borderless_size;
/// Is the picture smaller than the screen it fills?
bool I_PictureStretched();
void I_GetDesktopResolution(int &w, int &h);
void I_GetDisplayUsableBounds(int &w, int &h);

void I_FinishUpdate();

#endif

// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Drawing for the modern menus: boxes, shades, smooth text and pictures at any size.
///
/// Everything is placed on a page 800 units high and at least 1280 wide, the Steam Deck's screen,
/// which is scaled to the real one.  The same calls work in both renderers.

#ifndef v_canvas_h
#define v_canvas_h 1

#include <string>
#include <vector>

#include "doomtype.h"

class Material;

namespace canvas
{

struct Rgb
{
    byte r, g, b;
};

enum Font
{
    BODY, ///< what one reads
    HEAD  ///< the game's own lettering: Doom's, or the big letters of Heretic and Hexen
};

/// The fonts are there and the screen has room for them.
bool Available();

/// Between these two the calls below may be used.
void Begin();
void End();

float Width();  ///< of the page, 1280 or more
float Height(); ///< 800 or more
/// From pixels of the screen to the page.
void ToPage(float &x, float &y);

void Fill(float x, float y, float w, float h, Rgb c, float alpha = 1);
/// From one strength to another, across or (down = true) from top to bottom.
void Shade(float x, float y, float w, float h, Rgb c, float from, float to, bool down = false);
void Frame(float x, float y, float w, float h, float thick, Rgb top_left, Rgb bottom_right);
/// A box with round ends.
void Pill(float x, float y, float w, float h, Rgb c);

/// Text, its capitals centred on \p middle.  Returns its width.
float Text(Font f, float size, float x, float middle, Rgb c, const std::string &s, float alpha = 1);
float TextWidth(Font f, float size, const std::string &s);
/// Breaks text into lines no wider than \p width.
std::vector<std::string> Wrap(Font f, float size, float width, const std::string &s);

/// A picture of the game's, stretched to the box.  \p remap: one of the player colours, or NULL.
void Picture(Material *m, float x, float y, float w, float h, const byte *remap = NULL, bool flip = false);

/// A picture held in memory, 3 bytes a pixel or, with alpha, 4.
struct Bitmap
{
    int w = 0, h = 0;
    std::vector<byte> rgb;
    bool alpha = false;
    unsigned gl = 0;  ///< its OpenGL texture
    int gl_age = -1; ///< the context that is of
};
void Picture(Bitmap &b, float x, float y, float w, float h);
/// Reads a PNG lump, with its alpha.  False: there is none.
bool LoadPng(Bitmap &b, const char *lump);

/// What is on the screen now, kept to be drawn smaller.
void Grab();
void DrawGrab(float x, float y, float w, float h);
/// The screen as a small picture.
void Snapshot(Bitmap &out, int w, int h);

/// One screen giving way to the next in OpenGL, where the last one is gone once it was shown.
/// KeepFrame() copies a frame that is about to be shown.  StartWipe() takes the last of these, or what
/// Grab() took, as the screen that goes; false if there is none.  EndWipe() copies the screen that comes.
/// Wipe() draws the state after so many more tics and says whether it is over.
void KeepFrame();
bool StartWipe(bool grab);
void EndWipe();
bool Wipe(int tics, bool melt);

/// The OpenGL context is about to go, with its textures.
void ForgetGL();

} // namespace canvas

#endif

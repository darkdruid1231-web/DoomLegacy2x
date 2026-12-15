//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Colour depth of the software renderer's framebuffer for a scr_depth setting.

#ifndef SWDEPTH_H
#define SWDEPTH_H

namespace swdepth
{
/// scr_depth defaults to 32 bits for the OpenGL renderer.  The software renderer has 8-bit
/// (palettized, 1x's default) and highcolor (5:5:5) drawing; both cover the 3D view and the 2D
/// path (HUD, patches, flats, fades, automap).  8-bit stays the software default as in 1x, so
/// highcolor is chosen explicitly with 16 bits.
/// Every other depth means the 8-bit framebuffer.
inline int SoftwareBitsPerPixel(int scr_depth)
{
    return scr_depth == 16 ? 16 : 8;
}
} // namespace swdepth

#endif

// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Pixel-size aware helpers for the software 2D drawers (8-bit and highcolor).
///
/// The software framebuffer holds one palette index per pixel at 8 bits per pixel, and a
/// 15-bit RGB value (5:5:5, see color8to16) at 16.  The 2D drawers (patches, flats, fills,
/// the HUD) go through these helpers so one code path serves both.

#ifndef SWPIXEL_H
#define SWPIXEL_H

#include "doomtype.h"
#include "screen.h"

extern short color8to16[256]; ///< palette index -> 5:5:5 colour (r_data.cpp)
extern byte *transtables[];   ///< 8-bit translucency tables, index (src << 8) + dest

namespace swpixel
{
/// Bytes per pixel of the framebuffer.
inline int Bpp()
{
    return vid.BytesPerPixel > 1 ? 2 : 1;
}

/// Address of pixel (x, y) in screen \p scrn, including the split-screen offset.
inline byte *At(int scrn, int x, int y)
{
    return vid.screens[scrn] + (size_t(vid.scaledofs) + size_t(y) * vid.width + x) * Bpp();
}

/// Bytes from one row to the next.
inline int RowBytes()
{
    return vid.width * Bpp();
}

/// Writes palette index \p idx.
inline void Put(byte *dest, byte idx)
{
    if (Bpp() == 1)
        *dest = idx;
    else
        *reinterpret_cast<short *>(dest) = color8to16[idx];
}

/// 50% blend of the 5:5:5 colours \p src and \p dst.
inline short Blend555(short src, short dst)
{
    return short(((src >> 1) & 0x3def) + ((dst >> 1) & 0x3def));
}

/// Writes palette index \p idx translucently over what is there (8-bit: the translucency
/// table, highcolor: an even blend).
inline void PutTranslucent(byte *dest, byte idx)
{
    if (Bpp() == 1)
        *dest = transtables[0][(idx << 8) + *dest];
    else
    {
        short *d = reinterpret_cast<short *>(dest);
        *d = Blend555(color8to16[idx], *d);
    }
}

/// Fills \p count pixels from \p dest with palette index \p idx.
inline void Fill(byte *dest, int count, byte idx)
{
    if (Bpp() == 1)
        memset(dest, idx, count);
    else
    {
        short *d = reinterpret_cast<short *>(dest);
        short v = color8to16[idx];
        for (int i = 0; i < count; i++)
            d[i] = v;
    }
}
} // namespace swpixel

#endif

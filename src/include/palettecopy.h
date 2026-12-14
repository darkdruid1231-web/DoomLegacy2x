//-----------------------------------------------------------------------------
//
// Copyright (C) 2026 by Doom Legacy Team.
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief A private copy of the PLAYPAL lump's first palette.

#ifndef PALETTECOPY_H
#define PALETTECOPY_H

#include <stddef.h>
#include <stdint.h>
#include <vector>

namespace palettecopy
{

const size_t ENTRIES = 256;
const size_t BYTES = ENTRIES * 3; ///< RGB, 8 bits each

/// Copies the first palette of a PLAYPAL lump.  Always BYTES long: a short lump is padded with
/// black, extra palettes are left out.  The result does not depend on `lump` afterwards, which
/// matters because the lump's cache entry is shared and gets freed (Video::LoadPalette).
std::vector<uint8_t> Copy(const void *lump, size_t lump_bytes);

} // namespace palettecopy

#endif

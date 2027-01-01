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
/// \brief See palettecopy.h.

#include "palettecopy.h"

#include "safe/bytes.h"

namespace palettecopy
{

std::vector<uint8_t> Copy(const void *lump, size_t lump_bytes)
{
    std::vector<uint8_t> out(BYTES, 0);
    if (!lump)
        return out;
    const size_t n = lump_bytes < BYTES ? lump_bytes : BYTES;
    for (size_t i = 0; i < n; i++)
    {
        if (i >= out.size())
            break;
        const uint8_t v = safe::load_bytes(lump, lump_bytes, i);
        if (i < out.size())
            out.at(i) = v;
    }
    return out;
}

} // namespace palettecopy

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
/// \brief The client's per-tic input packet (PKT_TICCMD_C2S) as plain data.

#ifndef NETTICCMD_H
#define NETTICCMD_H

#include <stddef.h>
#include <stdint.h>

#include "data/d_ticcmd.h"

namespace lnet
{
class BitStream;
}

namespace netticcmd
{

struct Packet
{
    int32_t pnum = 0;     ///< player number
    uint16_t seq = 0;     ///< sequence number
    uint32_t tic = 0;     ///< sender's tic, for the consistency check
    uint16_t checksum = 0; ///< sender's consistency checksum
    ticcmd_t cmd;         ///< forward, side, yaw and buttons (item and pitch are not sent)
};

/// Writes type byte and the packet.  Returns the number of bytes, 0 if `cap` is too small.
size_t Encode(uint8_t packet_type, const Packet &p, uint8_t *buf, size_t cap);

/// Reads what follows the type byte.
bool Decode(lnet::BitStream &s, Packet &p);

} // namespace netticcmd

#endif

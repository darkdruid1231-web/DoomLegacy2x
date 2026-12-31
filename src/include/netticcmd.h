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
/// \brief The input packets as plain data: a client's own (PKT_TICCMD_C2S) and the server's
/// set for one tic (PKT_TIC_S2C).

#ifndef NETTICCMD_H
#define NETTICCMD_H

#include <stddef.h>
#include <stdint.h>

#include <vector>

#include "data/d_ticcmd.h"

namespace lnet
{
class BitStream;
}

namespace netticcmd
{

/// an input sent again
struct Earlier : ticcmd_t
{
    uint8_t age = 0; ///< how many tics before Packet::tic it was made (255: that or more)

    /// The tic its player saw when making it, in a packet made after `tic`.  0, before any other,
    /// when it is too old to say: such an input must not pass for one made since the level ended.
    uint32_t SeenTic(uint32_t tic) const
    {
        return age < 255 && tic > age ? tic - age : 0;
    }
};

struct Packet
{
    int32_t pnum = 0;     ///< player number
    uint16_t seq = 0;     ///< sequence number
    uint32_t tic = 0;     ///< sender's tic, for the consistency check
    uint16_t checksum = 0; ///< sender's consistency checksum
    ticcmd_t cmd;
    /// the inputs sent before this one, newest first (seq - 1, seq - 2, ...): the packets are
    /// not resent, so each makes good the ones that were lost
    std::vector<Earlier> earlier;
};

/// Writes type byte and the packet.  Returns the number of bytes, 0 if `cap` is too small.
size_t Encode(uint8_t packet_type, const Packet &p, uint8_t *buf, size_t cap);

/// Reads what follows the type byte.
bool Decode(lnet::BitStream &s, Packet &p);

/// One player's input in the server's packet for a tic.
struct PlayerCmd
{
    int32_t pnum = 0;
    ticcmd_t cmd;
};

/// Writes type byte, tic and the inputs.  Returns the number of bytes, 0 if `cap` is too small.
size_t EncodeTic(uint8_t packet_type, uint32_t tic, const std::vector<PlayerCmd> &cmds,
                 uint8_t *buf, size_t cap);

/// Reads what follows the type byte.
bool DecodeTic(lnet::BitStream &s, uint32_t &tic, std::vector<PlayerCmd> &cmds);

} // namespace netticcmd

#endif

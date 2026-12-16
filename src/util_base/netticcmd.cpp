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
/// \brief See netticcmd.h.

#include "netticcmd.h"

#include "lnet.h"

namespace netticcmd
{

// type, pnum, seq, tic, checksum, forward, side, yaw, buttons, ticflags
static const size_t SIZE = 1 + 4 + 2 + 4 + 2 + 1 + 1 + 2 + 2 + 1;

size_t Encode(uint8_t packet_type, const Packet &p, uint8_t *buf, size_t cap)
{
    if (cap < SIZE)
        return 0;

    lnet::BitStream bs(buf, cap);
    bs.write(packet_type);
    bs.write(int32_t(p.pnum));
    bs.write(uint16_t(p.seq));
    bs.write(uint32_t(p.tic));
    bs.write(uint16_t(p.checksum));
    // ticcmd_t's forward and side are plain chars, which write() would promote to int and send
    // as four bytes each, shifting everything after them (the yaw reached the server as 0)
    bs.write(int8_t(p.cmd.forward));
    bs.write(int8_t(p.cmd.side));
    bs.write(int16_t(p.cmd.yaw));
    bs.write(uint16_t(p.cmd.buttons));
    bs.write(uint8_t(p.cmd.ticflags));
    // BitStream(buf, cap) counts the whole buffer as written, so the length is the position
    return (bs.getBitPosition() + 7) / 8;
}

bool Decode(lnet::BitStream &s, Packet &p)
{
    if (s.getRemainingBits() < (SIZE - 1) * 8)
        return false;

    s.read(&p.pnum);
    s.read(&p.seq);
    s.read(&p.tic);
    s.read(&p.checksum);
    p.cmd.forward = s.readInt8();
    p.cmd.side = s.readInt8();
    p.cmd.yaw = s.readInt16();
    p.cmd.buttons = static_cast<short>(s.readUInt16());
    p.cmd.ticflags = s.readUInt8();
    p.cmd.item = 0;
    p.cmd.pitch = 0;
    return true;
}

} // namespace netticcmd

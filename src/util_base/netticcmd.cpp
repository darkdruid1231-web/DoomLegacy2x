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
static const size_t CMD_SIZE = 1 + 1 + 2 + 2 + 2 + 1 + 1; // forward side yaw pitch buttons flags item
static const size_t SIZE = 1 + 4 + 2 + 4 + 2 + CMD_SIZE;
static const size_t ENTRY_SIZE = 2 + CMD_SIZE;

static void WriteCmd(lnet::BitStream &bs, const ticcmd_t &cmd)
{
    // ticcmd_t's forward and side are plain chars, which write() would promote to int and send
    // as four bytes each, shifting everything after them (the yaw reached the server as 0)
    bs.write(int8_t(cmd.forward));
    bs.write(int8_t(cmd.side));
    bs.write(int16_t(cmd.yaw));
    bs.write(int16_t(cmd.pitch));
    bs.write(uint16_t(cmd.buttons));
    bs.write(uint8_t(cmd.ticflags));
    bs.write(uint8_t(cmd.item));
}

static void ReadCmd(lnet::BitStream &s, ticcmd_t &cmd)
{
    int8_t forward = 0, side = 0;
    int16_t yaw = 0, pitch = 0;
    uint16_t buttons = 0;
    uint8_t ticflags = 0, item = 0;
    s.read(&forward);
    s.read(&side);
    s.read(&yaw);
    s.read(&pitch);
    s.read(&buttons);
    s.read(&ticflags);
    s.read(&item);
    cmd.forward = forward;
    cmd.side = side;
    cmd.yaw = yaw;
    cmd.pitch = pitch;
    cmd.buttons = buttons;
    cmd.ticflags = ticflags;
    cmd.item = item;
}

size_t Encode(uint8_t packet_type, const Packet &p, uint8_t *buf, size_t cap)
{
    if (p.earlier.size() > 255 || cap < SIZE + 1 + p.earlier.size() * ENTRY_SIZE)
        return 0;

    lnet::BitStream bs(buf, cap);
    bs.write(packet_type);
    bs.write(int32_t(p.pnum));
    bs.write(uint16_t(p.seq));
    bs.write(uint32_t(p.tic));
    bs.write(uint16_t(p.checksum));
    WriteCmd(bs, p.cmd);
    bs.write(uint8_t(p.earlier.size()));
    for (const Earlier &c : p.earlier)
    {
        WriteCmd(bs, c);
        bs.write(c.age);
    }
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
    ReadCmd(s, p.cmd);
    p.earlier.clear();
    if (s.getRemainingBits() < 8)
        return false;
    uint8_t n = 0;
    s.read(&n);
    // ENTRY_SIZE counts a player number (2), these have an age (1) instead
    if (s.getRemainingBits() < n * (ENTRY_SIZE - 1) * 8)
        return false;
    p.earlier.resize(n);
    for (Earlier &c : p.earlier)
    {
        ReadCmd(s, c);
        s.read(&c.age);
    }
    return true;
}

size_t EncodeTic(uint8_t packet_type, uint32_t tic, const std::vector<PlayerCmd> &cmds,
                 uint8_t *buf, size_t cap)
{
    if (cmds.size() > 255 || cap < 1 + 4 + 1 + cmds.size() * ENTRY_SIZE)
        return 0;

    lnet::BitStream bs(buf, cap);
    bs.write(packet_type);
    bs.write(uint32_t(tic));
    bs.write(uint8_t(cmds.size()));
    for (const PlayerCmd &c : cmds)
    {
        bs.write(uint16_t(c.pnum));
        WriteCmd(bs, c.cmd);
    }
    return (bs.getBitPosition() + 7) / 8;
}

bool DecodeTic(lnet::BitStream &s, uint32_t &tic, std::vector<PlayerCmd> &cmds)
{
    cmds.clear();
    if (s.getRemainingBits() < 8 * 5)
        return false;
    s.read(&tic);
    uint8_t n = 0;
    s.read(&n);
    if (s.getRemainingBits() < n * ENTRY_SIZE * 8)
        return false;

    cmds.resize(n);
    for (PlayerCmd &c : cmds)
    {
        uint16_t pnum = 0;
        s.read(&pnum);
        c.pnum = pnum;
        ReadCmd(s, c.cmd);
    }
    return true;
}

} // namespace netticcmd

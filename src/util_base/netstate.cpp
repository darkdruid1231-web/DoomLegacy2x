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
/// \brief See netstate.h.

#include "netstate.h"

#include "lnet.h"

namespace netstate
{

static const size_t HEADER = 1 + 4 + 1;      // type, tic, count
static const size_t PLAYER_NOMOBJ = 1 + 1;   // number, has_mobj
static const size_t PLAYER_MOBJ = 1 + 1 + 4 + 4 + 4 + 4 + 2 + 2 + 2 * NET_ARMOR + 2 * NET_AMMO + 4 + 1 + 8 + 2 * NET_AMMO;
static const size_t PLAYER_EXT = 2 * NET_POWERS + 1 + 2 * NET_INVSLOTS + 2 + 1;

size_t MaxPlayers(size_t cap)
{
    if (cap < HEADER)
        return 0;
    size_t n = (cap - HEADER) / PLAYER_MOBJ;
    return n > 255 ? 255 : n;
}

size_t Encode(uint8_t packet_type, uint32_t tic, const std::vector<PlayerSnap> &players, uint8_t *buf,
              size_t cap)
{
    if (cap < HEADER)
        return 0;

    // how many fit, in order (a packet without pawn data needs less room per player)
    size_t room = cap - HEADER, count = 0;
    for (size_t i = 0; i < players.size() && count < 255; i++)
    {
        size_t need = players[i].has_mobj ? PLAYER_MOBJ + (players[i].has_ext ? PLAYER_EXT : 0) : PLAYER_NOMOBJ;
        if (need > room)
            break;
        room -= need;
        count++;
    }

    lnet::BitStream bs(buf, cap);
    bs.write(packet_type);
    bs.write(tic);
    bs.write(uint8_t(count));
    for (size_t i = 0; i < count; i++)
    {
        const PlayerSnap &p = players[i];
        bs.write(p.number);
        bs.write(uint8_t(p.has_mobj ? (p.has_ext ? 3 : 1) : 0));
        if (p.has_mobj)
        {
            bs.write(p.x);
            bs.write(p.y);
            bs.write(p.z);
            bs.write(p.yaw);
            bs.write(p.state);
            bs.write(uint16_t(p.health));
            for (int k = 0; k < NET_ARMOR; k++)
                bs.write(uint16_t(p.armor[k]));
            for (int k = 0; k < NET_AMMO; k++)
                bs.write(uint16_t(p.ammo[k]));
            bs.write(p.keycards);
            bs.write(p.readyweapon);
            bs.write(uint32_t(p.weaponowned & 0xffffffffu));
            bs.write(uint32_t(p.weaponowned >> 32));
            for (int k = 0; k < NET_AMMO; k++)
                bs.write(uint16_t(p.maxammo[k]));
            if (p.has_ext)
            {
                for (int k = 0; k < NET_POWERS; k++)
                    bs.write(uint16_t(p.powers[k]));
                uint8_t n = p.inv_n > NET_INVSLOTS ? NET_INVSLOTS : p.inv_n;
                bs.write(n);
                for (int k = 0; k < NET_INVSLOTS; k++)
                {
                    bs.write(p.inv_type[k]);
                    bs.write(p.inv_count[k]);
                }
                bs.write(uint16_t(p.morph_tics));
                bs.write(p.pclass);
            }
        }
    }
    // BitStream(buf, cap) counts the whole buffer as written, so the length is the position
    return (bs.getBitPosition() + 7) / 8;
}

bool Decode(lnet::BitStream &s, uint32_t &tic, std::vector<PlayerSnap> &players)
{
    players.clear();
    if (s.getRemainingBits() < (4 + 1) * 8)
        return false;
    tic = s.readUInt32();
    uint8_t n = s.readUInt8();

    for (int i = 0; i < n; i++)
    {
        if (s.getRemainingBits() < PLAYER_NOMOBJ * 8)
        {
            players.clear();
            return false;
        }
        PlayerSnap p;
        p.number = s.readUInt8();
        uint8_t flags = s.readUInt8();
        p.has_mobj = (flags & 1) != 0;
        p.has_ext = p.has_mobj && (flags & 2) != 0;
        if (p.has_mobj)
        {
            if (s.getRemainingBits() < (PLAYER_MOBJ - PLAYER_NOMOBJ + (p.has_ext ? PLAYER_EXT : 0)) * 8)
            {
                players.clear();
                return false;
            }
            p.x = s.readInt32();
            p.y = s.readInt32();
            p.z = s.readInt32();
            p.yaw = s.readUInt32();
            p.state = s.readUInt16();
            p.health = int16_t(s.readUInt16());
            for (int k = 0; k < NET_ARMOR; k++)
                p.armor[k] = int16_t(s.readUInt16());
            for (int k = 0; k < NET_AMMO; k++)
                p.ammo[k] = int16_t(s.readUInt16());
            p.keycards = s.readUInt32();
            p.readyweapon = s.readUInt8();
            uint32_t lo = s.readUInt32(), hi = s.readUInt32();
            p.weaponowned = (uint64_t(hi) << 32) | lo;
            for (int k = 0; k < NET_AMMO; k++)
                p.maxammo[k] = int16_t(s.readUInt16());
            if (p.has_ext)
            {
                for (int k = 0; k < NET_POWERS; k++)
                    p.powers[k] = int16_t(s.readUInt16());
                p.inv_n = s.readUInt8();
                if (p.inv_n > NET_INVSLOTS)
                    p.inv_n = NET_INVSLOTS;
                for (int k = 0; k < NET_INVSLOTS; k++)
                {
                    p.inv_type[k] = s.readUInt8();
                    p.inv_count[k] = s.readUInt8();
                }
                p.morph_tics = int16_t(s.readUInt16());
                p.pclass = s.readUInt8();
            }
        }
        players.push_back(p);
    }
    return true;
}

} // namespace netstate

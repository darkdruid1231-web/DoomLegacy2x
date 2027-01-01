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
/// \brief Network repair rules (see netrepair.h).

#include "netrepair.h"

#include "safe/bytes.h"

#include <array>

namespace netrepair
{

int ClampLevel(int v)
{
    return v < 0 ? 0 : v > 3 ? 3 : v;
}

int FatalLimit(int level)
{
    static const std::array<int, 4> lim = {{1, 2, 5, 8}};
    const int i = ClampLevel(level);
    if (i < 0 || size_t(i) >= lim.size())
        return lim[0];
    return lim[size_t(i)];
}

bool FaultSuggestsSavegame(int level, int fault_count)
{
    static const std::array<unsigned char, 4> bits = {{0, 0, 0x04, 0x44}};
    if (fault_count < 1 || fault_count > 8)
        return false;
    const int i = ClampLevel(level);
    if (i < 0 || size_t(i) >= bits.size())
        return false;
    return ((bits[size_t(i)] >> (fault_count - 1)) & 1) != 0;
}

int16_t Checksum(const int32_t *x, size_t n, int p_rand_index)
{
    int16_t ret = 0;
    for (size_t i = 0; i < n; i++)
        ret = (int16_t)(ret + safe::load_i32(x, n, i)); // int16_t += fixed_t truncates (1x)
    ret = (int16_t)(ret + p_rand_index);
    return ret;
}

void FaultTracker::Ok()
{
    if (count > 0 && ++good >= FORGIVE_AFTER)
    {
        count--;
        good = 0;
    }
}

Action FaultTracker::Fault(int level, bool sg_allowed, bool intermission)
{
    count++; // 1x: a byte
    good = 0;
    if (intermission)
        return ACT_NONE;
    if (count >= FatalLimit(level))
        return ACT_KICK;
    if (FaultSuggestsSavegame(level, count) && sg_allowed)
        return ACT_SUGGEST_SAVEGAME;
    if (count > 1)
        return ACT_REPAIR_ALL;
    return ACT_REPAIR_PLAYER;
}

//--- repair messages -------------------------------------------------------

size_t EncodeRepairHeader(const RepairHeader &h, uint8_t *out, size_t outsize)
{
    if (outsize < REPAIR_HEADER_SIZE)
        return 0;
    safe::store_u8(out, outsize, 0, h.type);
    for (int i = 0; i < 4; i++)
        safe::store_u8(out, outsize, 1 + size_t(i), uint8_t(h.gametic >> (8 * i)));
    safe::store_u8(out, outsize, 5, h.p_rand_index);
    return REPAIR_HEADER_SIZE;
}

bool DecodeRepairHeader(const uint8_t *b, size_t len, RepairHeader &h)
{
    if (len < REPAIR_HEADER_SIZE)
        return false;
    h.type = safe::load_u8(b, len, 0);
    h.gametic = safe::load_u8(b, len, 1) | (safe::load_u8(b, len, 2) << 8) |
                (safe::load_u8(b, len, 3) << 16) | ((uint32_t)safe::load_u8(b, len, 4) << 24);
    h.p_rand_index = safe::load_u8(b, len, 5);
    return true;
}

RepairType ClientOnSuggestion(bool dl, int level)
{
    if (!dl || level < LEVEL_MEDIUM)
        return RQ_REQ_PLAYER;
    return RQ_REQ_SAVEGAME;
}

ClientNext ClientOnSavegameFailed(int level, uint8_t *error_status)
{
    if (level < LEVEL_AGGRESSIVE)
        return CL_RESET;
    if (safe::load_u8(error_status, 1, 0) > 2)
        return CL_RESET;
    safe::store_u8(error_status, 1, 0, 3); // retry once
    return CL_RETRY;
}

ServerReply ServerOnRequest(uint8_t rq, bool sv_dl, int level, bool level_running)
{
    switch (rq)
    {
        case RQ_REQ_SAVEGAME:
            if (!sv_dl || level < LEVEL_MEDIUM)
                return SR_REJECT_SAVEGAME;
            return level_running ? SR_SEND_SAVEGAME : SR_REJECT_SAVEGAME;
        case RQ_REQ_ALLPLAYER:
            return SR_SEND_ALLPLAYER;
        case RQ_REQ_PLAYER:
            return SR_SEND_PLAYER;
        case RQ_CLOSE_ACK:
            return SR_CLOSE;
        default:
            return SR_IGNORE;
    }
}

//--- player descriptors ----------------------------------------------------

bool RepairHasInventory(int severity, int level)
{
    return severity >= 2 && level >= LEVEL_MEDIUM;
}

namespace
{
void P8(std::vector<uint8_t> &v, unsigned x) { v.push_back(x & 0xFF); }
void P16(std::vector<uint8_t> &v, unsigned x) { P8(v, x); P8(v, x >> 8); }
void P32(std::vector<uint8_t> &v, uint32_t x) { P16(v, x & 0xFFFF); P16(v, x >> 16); }

struct Rd
{
    std::vector<uint8_t> b;
    size_t p = 0;
    bool bad = false;
    uint8_t u8()
    {
        if (p >= b.size())
        {
            bad = true;
            return 0;
        }
        return b.at(p++);
    }
    uint16_t u16() { uint16_t a = u8(); return a | (u8() << 8); }
    uint32_t u32() { uint32_t a = u16(); return a | ((uint32_t)u16() << 16); }
};

uint16_t At16(const std::vector<uint16_t> &v, size_t i)
{
    if (i >= v.size())
        return 0;
    return v[i];
}

uint8_t At8(const std::vector<uint8_t> &v, size_t i)
{
    if (i >= v.size())
        return 0;
    return v[i];
}

void PutEntry(std::vector<uint8_t> &v, const PlayerDesc &d, bool inv)
{
    P8(v, d.pid);
    P8(v, d.playerstate);
    P8(v, d.flags);
    P8(v, d.readyweapon);
    P32(v, d.pos.angle);
    P32(v, d.pos.x); P32(v, d.pos.y); P32(v, d.pos.z);
    P32(v, d.pos.momx); P32(v, d.pos.momy); P32(v, d.pos.momz);
    P16(v, d.health);
    P16(v, d.armor);
    P32(v, d.weaponowned);
    size_t na = d.ammo.size() < MAX_DESC_AMMO ? d.ammo.size() : MAX_DESC_AMMO;
    P8(v, na);
    for (size_t i = 0; i < na; i++) P16(v, At16(d.ammo, i));
    for (size_t i = 0; i < na; i++) P16(v, At16(d.maxammo, i));
    P8(v, d.armortype);
    if (inv)
    {
        size_t ni = d.inv_type.size() < MAX_DESC_INVENTORY ? d.inv_type.size() : MAX_DESC_INVENTORY;
        P8(v, d.inventoryslotnum);
        P8(v, ni);
        for (size_t i = 0; i < ni; i++)
        {
            P8(v, At8(d.inv_type, i));
            P8(v, At8(d.inv_count, i));
        }
    }
}

bool GetEntry(Rd &r, PlayerDesc &d, bool inv)
{
    d.pid = r.u8();
    d.playerstate = r.u8();
    d.flags = r.u8();
    d.readyweapon = r.u8();
    d.pos.angle = r.u32();
    d.pos.x = r.u32(); d.pos.y = r.u32(); d.pos.z = r.u32();
    d.pos.momx = r.u32(); d.pos.momy = r.u32(); d.pos.momz = r.u32();
    d.health = r.u16();
    d.armor = r.u16();
    d.weaponowned = r.u32();
    unsigned na = r.u8();
    if (na > MAX_DESC_AMMO)
        return false;
    d.ammo.assign(na, 0);
    d.maxammo.assign(na, 0);
    for (unsigned i = 0; i < na; i++)
    {
        const uint16_t v = r.u16();
        if (i < d.ammo.size())
            d.ammo.at(i) = v;
    }
    for (unsigned i = 0; i < na; i++)
    {
        const uint16_t v = r.u16();
        if (i < d.maxammo.size())
            d.maxammo.at(i) = v;
    }
    d.armortype = r.u8();
    d.inv_type.clear();
    d.inv_count.clear();
    if (inv)
    {
        d.inventoryslotnum = r.u8();
        unsigned ni = r.u8();
        if (ni > MAX_DESC_INVENTORY)
            return false;
        for (unsigned i = 0; i < ni; i++)
        {
            d.inv_type.push_back(r.u8());
            d.inv_count.push_back(r.u8());
        }
    }
    return !r.bad;
}
} // namespace

std::vector<std::vector<uint8_t> > EncodeDescs(const std::vector<PlayerDesc> &players,
                                               bool inv, size_t max_payload)
{
    std::vector<std::vector<uint8_t> > out;
    size_t i = 0;
    unsigned seq = 0;
    do
    {
        std::vector<uint8_t> pk(2, 0), entry;
        unsigned count = 0;
        while (i < players.size())
        {
            entry.clear();
            if (i >= players.size())
                break;
            PutEntry(entry, players[i], inv);
            if (pk.size() + entry.size() > max_payload && count > 0)
                break; // whole entries only, but at least one per packet
            pk.insert(pk.end(), entry.begin(), entry.end());
            count++;
            i++;
        }
        bool more = i < players.size();
        if (pk.size() < 2)
            return out;
        pk[0] = (seq & PDI_SEQ) | (more ? PDI_MORE : 0) | (inv ? PDI_INVENTORY : 0);
        pk[1] = count;
        out.push_back(pk);
        seq++;
    } while (i < players.size() && seq < 8); // the sequence field is 3 bits
    return out;
}

bool DescReceiver::Add(const uint8_t *b, size_t len)
{
    if (len < 2)
        return false;
    unsigned seq = safe::load_u8(b, len, 0) & PDI_SEQ;
    if (complete || seq != (next_seq & PDI_SEQ))
        return false;
    bool more = (safe::load_u8(b, len, 0) & PDI_MORE) != 0;
    bool inv = (safe::load_u8(b, len, 0) & PDI_INVENTORY) != 0;
    unsigned count = safe::load_u8(b, len, 1);
    Rd r{};
    r.b.assign(len, 0);
    for (size_t i = 0; i < len; i++)
    {
        if (i >= r.b.size())
            return false;
        r.b.at(i) = safe::load_u8(b, len, i);
    }
    r.p = 2;
    r.bad = false;
    std::vector<PlayerDesc> got;
    for (unsigned i = 0; i < count; i++)
    {
        PlayerDesc d{};
        if (!GetEntry(r, d, inv))
            return false;
        got.push_back(d);
    }
    players.insert(players.end(), got.begin(), got.end());
    next_seq++;
    if (!more)
        complete = true;
    return true;
}

} // namespace netrepair

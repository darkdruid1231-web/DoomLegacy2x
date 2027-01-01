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
/// \brief Doom Legacy demo file format (see demo_format.h).

#include "demo_format.h"

#include "safe/bytes.h"

#include <array>

namespace demofmt
{

size_t HeaderSize(int demo_version)
{
    return HEADER_FIXED + MAX_DEMO_PLAYERS + (demo_version < 147 ? OPTION_AREA_OLD : OPTION_AREA);
}

static void Put16(uint8_t *out, size_t cap, size_t &at, unsigned v)
{
    safe::store_u8(out, cap, at++, uint8_t(v >> 8));
    safe::store_u8(out, cap, at++, uint8_t(v & 0xFF));
}

static void Put8(uint8_t *out, size_t cap, size_t &at, unsigned v)
{
    safe::store_u8(out, cap, at++, uint8_t(v));
}

static uint8_t AreaByte(const std::array<uint8_t, OPTION_AREA> &area, size_t i)
{
    if (i >= area.size())
        return 0;
    return area[i];
}

size_t WriteHeader(uint8_t *out, size_t cap, const DemoHeader &h)
{
    size_t need = HeaderSize(h.demo_version);
    if (cap < need)
        return 0;
    size_t at = 0;
    Put8(out, cap, at, DEMO_MAGIC); // 1x g_game.c:3917
    Put8(out, cap, at, 'D');
    Put8(out, cap, at, 'L');
    Put8(out, cap, at, h.format);
    Put8(out, cap, at, h.recorder_version);
    Put8(out, cap, at, h.demo_version);
    Put8(out, cap, at, h.revision);
    Put8(out, cap, at, h.skill);
    Put8(out, cap, at, h.episode);
    Put8(out, cap, at, h.map);
    Put8(out, cap, at, h.deathmatch);
    Put8(out, cap, at, h.respawn);
    Put8(out, cap, at, h.fast);
    Put8(out, cap, at, h.nomonsters);
    Put8(out, cap, at, h.consoleplayer);
    Put8(out, cap, at, h.timelimit);
    Put8(out, cap, at, h.multiplayer);
    for (int i = 0; i < MAX_DEMO_PLAYERS; i++)
    {
        if (i < 0 || i >= MAX_DEMO_PLAYERS)
            return 0;
        Put8(out, cap, at, safe::load_flag(h.player_in_game, MAX_DEMO_PLAYERS, size_t(i)) ? 1 : 0);
    }

    // option area, 1x g_game.c:3874-3960
    const size_t area = at;
    const DemoOptions &o = h.options;
    Put8(out, cap, at, o.solidcorpse);
    Put8(out, cap, at, o.doordelay);
    Put8(out, cap, at, 0x40 + o.voodoo_mode);
    Put8(out, cap, at, o.instadeath);
    Put8(out, cap, at, o.monsterfriction);
    Put8(out, cap, at, o.friction_model);
    Put8(out, cap, at, o.rndsoundpitch);
    Put8(out, cap, at, o.monbehavior);
    Put8(out, cap, at, o.doorstuck);
    Put8(out, cap, at, o.monstergravity);
    Put8(out, cap, at, o.monster_remember);
    Put8(out, cap, at, o.weapon_recoil);
    Put8(out, cap, at, o.invul_skymap);
    Put8(out, cap, at, o.zerotags);
    Put8(out, cap, at, o.dropoff);
    Put8(out, cap, at, o.falloff);
    Put8(out, cap, at, o.pursuit);
    Put8(out, cap, at, o.avoid_hazard);
    Put8(out, cap, at, o.backing);
    Put8(out, cap, at, o.staylift);
    Put8(out, cap, at, o.help_friend);
    Put16(out, cap, at, o.distfriend);
    Put8(out, cap, at, o.monkeys);
    Put8(out, cap, at, o.dogs);
    Put8(out, cap, at, o.dog_jumping);
    Put16(out, cap, at, o.respawnmonsterstime);
    Put16(out, cap, at, o.itemrespawntime);
    Put8(out, cap, at, o.comp_tic >> 24);
    Put8(out, cap, at, o.comp_tic >> 16);
    Put8(out, cap, at, o.comp_tic >> 8);
    Put8(out, cap, at, o.comp_tic & 0xFF);
    Put8(out, cap, at, o.monster_health);
    Put8(out, cap, at, o.health_pickup);
    Put8(out, cap, at, o.armor_pickup);
    Put8(out, cap, at, o.ammo_pickup);
    size_t area_size = (h.demo_version < 147) ? OPTION_AREA_OLD : OPTION_AREA;
    // before 147 only the first 32 bytes exist; the later fields are then not stored
    if (at - area > area_size)
        at = area + area_size;
    while (at - area < area_size)
        Put8(out, cap, at, 0);
    return at;
}

size_t ReadHeader(const uint8_t *in, size_t len, DemoHeader &h)
{
    if (len < HEADER_FIXED || safe::load_u8(in, len, 0) != DEMO_MAGIC ||
        safe::load_u8(in, len, 1) != 'D' || safe::load_u8(in, len, 2) != 'L' ||
        safe::load_u8(in, len, 3) == 0)
        return 0;
    DemoHeader r{};
    r.format = safe::load_u8(in, len, 3);
    r.recorder_version = safe::load_u8(in, len, 4);
    r.demo_version = safe::load_u8(in, len, 5);
    r.revision = safe::load_u8(in, len, 6);
    size_t need = HeaderSize(r.demo_version);
    if (len < need)
        return 0;
    r.skill = safe::load_u8(in, len, 7);
    r.episode = safe::load_u8(in, len, 8);
    r.map = safe::load_u8(in, len, 9);
    r.deathmatch = safe::load_u8(in, len, 10);
    r.respawn = safe::load_u8(in, len, 11);
    r.fast = safe::load_u8(in, len, 12);
    r.nomonsters = safe::load_u8(in, len, 13);
    r.consoleplayer = safe::load_u8(in, len, 14);
    r.timelimit = safe::load_u8(in, len, 15);
    r.multiplayer = safe::load_u8(in, len, 16);
    for (int i = 0; i < MAX_DEMO_PLAYERS; i++)
    {
        if (i < 0 || i >= MAX_DEMO_PLAYERS)
            return 0;
        safe::store_flag(r.player_in_game, MAX_DEMO_PLAYERS, size_t(i),
                         safe::load_u8(in, len, HEADER_FIXED + size_t(i)) != 0);
    }

    // the area is zero filled, so a short (pre-147) area just reads as zeros past its end
    std::array<uint8_t, OPTION_AREA> area{};
    size_t area_size = (r.demo_version < 147) ? OPTION_AREA_OLD : OPTION_AREA;
    const size_t area_at = HEADER_FIXED + MAX_DEMO_PLAYERS;
    for (size_t i = 0; i < area_size; i++)
    {
        if (i >= area.size())
            return 0;
        area[i] = safe::load_u8(in, len, area_at + i);
    }
    size_t at = 0;
    DemoOptions &o = r.options;
    o.solidcorpse = AreaByte(area, at++);
    o.doordelay = AreaByte(area, at++);
    // 1x g_game.c:4500: an old demo has no voodoo byte, the byte is the next option then
    if (AreaByte(area, at) >= 0x40)
        o.voodoo_mode = AreaByte(area, at++) - 0x40;
    else
        o.voodoo_mode = 3; // Auto, the default
    o.instadeath = AreaByte(area, at++);
    o.monsterfriction = AreaByte(area, at++);
    o.friction_model = AreaByte(area, at++);
    o.rndsoundpitch = AreaByte(area, at++);
    o.monbehavior = AreaByte(area, at++);
    o.doorstuck = AreaByte(area, at++);
    o.monstergravity = AreaByte(area, at++);
    o.monster_remember = AreaByte(area, at++);
    o.weapon_recoil = AreaByte(area, at++);
    o.invul_skymap = AreaByte(area, at++);
    o.zerotags = AreaByte(area, at++);
    o.dropoff = AreaByte(area, at++);
    o.falloff = AreaByte(area, at++);
    o.pursuit = AreaByte(area, at++);
    o.avoid_hazard = AreaByte(area, at++);
    o.backing = AreaByte(area, at++);
    o.staylift = AreaByte(area, at++);
    o.help_friend = AreaByte(area, at++);
    o.distfriend = (AreaByte(area, at) << 8) | AreaByte(area, at + 1);
    at += 2;
    o.monkeys = AreaByte(area, at++);
    o.dogs = AreaByte(area, at++);
    o.dog_jumping = AreaByte(area, at++);
    o.respawnmonsterstime = (AreaByte(area, at) << 8) | AreaByte(area, at + 1);
    at += 2;
    o.itemrespawntime = (AreaByte(area, at) << 8) | AreaByte(area, at + 1);
    at += 2;
    o.comp_tic = (uint32_t(AreaByte(area, at)) << 24) | (uint32_t(AreaByte(area, at + 1)) << 16) |
                 (uint32_t(AreaByte(area, at + 2)) << 8) | AreaByte(area, at + 3);
    at += 4;
    o.monster_health = AreaByte(area, at++);
    o.health_pickup = AreaByte(area, at++);
    o.armor_pickup = AreaByte(area, at++);
    o.ammo_pickup = AreaByte(area, at++);
    h = r;
    return need;
}

size_t WriteTic(uint8_t *out, const DemoCmd &cmd, DemoCmd &old, int format)
{
    // The caller supplies room for the bytes this tic writes. The longest tic is 10 bytes.
    const size_t cap = 16;
    size_t at = 0;
    size_t zip = at++;
    uint8_t flags = 0;
    if (cmd.forward != old.forward)
    {
        Put8(out, cap, at, uint8_t(cmd.forward));
        old.forward = cmd.forward;
        flags |= ZT_FWD;
    }
    if (cmd.side != old.side)
    {
        Put8(out, cap, at, uint8_t(cmd.side));
        old.side = cmd.side;
        flags |= ZT_SIDE;
    }
    if (cmd.angle != old.angle)
    {
        Put8(out, cap, at, uint8_t(cmd.angle & 0xFF)); // 1x WRITE16: little endian
        Put8(out, cap, at, uint8_t((cmd.angle >> 8) & 0xFF));
        old.angle = cmd.angle;
        flags |= ZT_ANGLE;
    }
    if (cmd.buttons != old.buttons)
    {
        Put8(out, cap, at, cmd.buttons);
        old.buttons = cmd.buttons;
        flags |= ZT_BUTTONS;
    }
    if (cmd.aiming != old.aiming)
    {
        Put8(out, cap, at, uint8_t(cmd.aiming & 0xFF));
        Put8(out, cap, at, uint8_t((cmd.aiming >> 8) & 0xFF));
        old.aiming = cmd.aiming;
        flags |= ZT_AIMING;
    }
    if (format >= DEMO_FORMAT_2X && (cmd.buttons_hi != old.buttons_hi || cmd.item != old.item))
    {
        Put8(out, cap, at, cmd.buttons_hi);
        Put8(out, cap, at, uint8_t(cmd.item));
        old.buttons_hi = cmd.buttons_hi;
        old.item = cmd.item;
        flags |= ZT_CHAT;
    }
    safe::store_u8(out, cap, zip, flags);
    return at;
}

int ReadTic(const uint8_t *in, size_t len, DemoCmd &old, int demo_version, int format)
{
    if (len < 1)
        return -1;
    if (safe::load_u8(in, len, 0) == DEMOMARKER)
        return 0;
    uint8_t z = safe::load_u8(in, len, 0);
    if (z & ZT_EXTRADATA)
        return -1;
    size_t at = 1;

    if (z & ZT_FWD)
    {
        if (len - at < 1)
            return -1;
        old.forward = int8_t(safe::load_u8(in, len, at++));
    }
    if (z & ZT_SIDE)
    {
        if (len - at < 1)
            return -1;
        old.side = int8_t(safe::load_u8(in, len, at++));
    }
    if (z & ZT_ANGLE)
    {
        if (demo_version < 125)
        {
            if (len - at < 1)
                return -1;
            old.angle = int16_t(safe::load_u8(in, len, at++) << 8);
        }
        else
        {
            if (len - at < 2)
                return -1;
            old.angle = int16_t(safe::load_u8(in, len, at) | (safe::load_u8(in, len, at + 1) << 8));
            at += 2;
        }
    }
    if (z & ZT_BUTTONS)
    {
        if (len - at < 1)
            return -1;
        old.buttons = safe::load_u8(in, len, at++);
    }
    if (z & ZT_AIMING)
    {
        if (demo_version < 128)
        {
            if (len - at < 1)
                return -1;
            old.aiming = int8_t(safe::load_u8(in, len, at++));
        }
        else
        {
            if (len - at < 2)
                return -1;
            old.aiming = int16_t(safe::load_u8(in, len, at) | (safe::load_u8(in, len, at + 1) << 8));
            at += 2;
        }
    }
    if (z & ZT_CHAT)
    {
        if (format >= DEMO_FORMAT_2X)
        {
            if (len - at < 2)
                return -1;
            old.buttons_hi = safe::load_u8(in, len, at++);
            old.item = int8_t(safe::load_u8(in, len, at++));
        }
        else
        {
            if (len - at < 1)
                return -1;
            at++;
        }
    }
    return int(at);
}

bool IsVanillaVersion(int version)
{
    return version == 109 || version == 110;
}

size_t ReadVanillaHeader(const uint8_t *in, size_t len, DemoHeader &h)
{
    if (len < VANILLA_HEADER || !IsVanillaVersion(safe::load_u8(in, len, 0)))
        return 0;
    DemoHeader r{};
    r.format = DEMO_FORMAT_VANILLA;
    r.demo_version = safe::load_u8(in, len, 0);
    r.recorder_version = safe::load_u8(in, len, 0);
    r.skill = safe::load_u8(in, len, 1);
    r.episode = safe::load_u8(in, len, 2);
    r.map = safe::load_u8(in, len, 3);
    r.deathmatch = safe::load_u8(in, len, 4);
    r.respawn = safe::load_u8(in, len, 5);
    r.fast = safe::load_u8(in, len, 6);
    r.nomonsters = safe::load_u8(in, len, 7);
    r.consoleplayer = safe::load_u8(in, len, 8);
    for (int i = 0; i < VANILLA_PLAYERS; i++)
    {
        if (i < 0 || i >= MAX_DEMO_PLAYERS)
            return 0;
        safe::store_flag(r.player_in_game, MAX_DEMO_PLAYERS, size_t(i),
                         safe::load_u8(in, len, 9 + size_t(i)) != 0);
    }
    r.multiplayer = safe::load_flag(r.player_in_game, MAX_DEMO_PLAYERS, 1);
    h = r;
    return VANILLA_HEADER;
}

int ReadVanillaTic(const uint8_t *in, size_t len, DemoCmd &out)
{
    if (len < 1)
        return -1;
    if (safe::load_u8(in, len, 0) == DEMOMARKER)
        return 0;
    if (len < VANILLA_TIC)
        return -1;
    out.forward = int8_t(safe::load_u8(in, len, 0));
    out.side = int8_t(safe::load_u8(in, len, 1));
    out.angle = int16_t(safe::load_u8(in, len, 2) << 8);
    out.aiming = 0;
    out.buttons = safe::load_u8(in, len, 3);
    out.buttons_hi = 0;
    out.item = 0;
    return VANILLA_TIC;
}

size_t ReadRavenHeader(const uint8_t *in, size_t len, bool hexen, DemoHeader &h)
{
    const size_t need = hexen ? RAVEN_HEADER_HEXEN : RAVEN_HEADER_HERETIC;
    if (len < need)
        return 0;
    // Doom versions (109..) and Legacy (144) are not skill levels; there is no map 0
    if (safe::load_u8(in, len, 0) > 4 || safe::load_u8(in, len, 2) == 0)
        return 0;
    DemoHeader r{};
    r.format = DEMO_FORMAT_RAVEN;
    r.skill = safe::load_u8(in, len, 0);
    r.episode = safe::load_u8(in, len, 1);
    r.map = safe::load_u8(in, len, 2);
    if (hexen)
    {
        for (int i = 0; i < RAVEN_PLAYERS_HEXEN; i++)
        {
            if (i < 0 || i >= MAX_DEMO_PLAYERS)
                return 0;
            safe::store_flag(r.player_in_game, MAX_DEMO_PLAYERS, size_t(i),
                             safe::load_u8(in, len, 3 + 2 * size_t(i)) != 0);
            safe::store_u8(r.player_class, MAX_DEMO_PLAYERS, size_t(i),
                           safe::load_u8(in, len, 4 + 2 * size_t(i)));
        }
    }
    else
    {
        for (int i = 0; i < RAVEN_PLAYERS_HERETIC; i++)
        {
            if (i < 0 || i >= MAX_DEMO_PLAYERS)
                return 0;
            safe::store_flag(r.player_in_game, MAX_DEMO_PLAYERS, size_t(i),
                             safe::load_u8(in, len, 3 + size_t(i)) != 0);
        }
    }
    r.multiplayer = safe::load_flag(r.player_in_game, MAX_DEMO_PLAYERS, 1);
    h = r;
    return need;
}

int ReadRavenTic(const uint8_t *in, size_t len, DemoCmd &out)
{
    if (len < 1)
        return -1;
    if (safe::load_u8(in, len, 0) == DEMOMARKER)
        return 0;
    if (len < RAVEN_TIC)
        return -1;
    out.forward = int8_t(safe::load_u8(in, len, 0));
    out.side = int8_t(safe::load_u8(in, len, 1));
    out.angle = int16_t(safe::load_u8(in, len, 2) << 8);
    out.aiming = 0;
    out.buttons = safe::load_u8(in, len, 3);
    out.buttons_hi = 0;
    out.item = 0;
    out.lookfly = safe::load_u8(in, len, 4);
    out.arti = safe::load_u8(in, len, 5);
    return RAVEN_TIC;
}

int RavenLook(uint8_t lookfly)
{
    int look = lookfly & 15;
    return look > 7 ? look - 16 : look;
}

int RavenFly(uint8_t lookfly)
{
    int fly = lookfly >> 4;
    return fly > 7 ? fly - 16 : fly;
}

int VanillaWeaponTo2x(int vanilla_weapon)
{
    // vanilla: fist, pistol, shotgun, chaingun, missile, plasma, bfg, chainsaw, supershotgun
    // 2x d_items.h: fist 0, chainsaw 1, pistol 2, shotgun 3, supershotgun 4, chaingun 5, missile 6,
    //               plasma 7, bfg 8
    static const std::array<int, 9> table = {{0, 2, 3, 5, 6, 7, 8, 1, 4}};
    if (vanilla_weapon < 0 || vanilla_weapon > 8)
        return 0;
    return table[size_t(vanilla_weapon)];
}

unsigned VanillaButtonsTo2x(uint8_t v)
{
    unsigned b = v & (VBT_ATTACK | VBT_USE);
    if (v & VBT_CHANGE)
        b |= unsigned(VanillaWeaponTo2x((v & VBT_WEAPONMASK) >> VBT_WEAPONSHIFT) + 1) << 4;
    return b;
}

} // namespace demofmt

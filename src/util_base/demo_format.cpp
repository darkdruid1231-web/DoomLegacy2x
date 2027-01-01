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

#include "safe/cstr.h"

namespace demofmt
{

size_t HeaderSize(int demo_version)
{
    return HEADER_FIXED + MAX_DEMO_PLAYERS + (demo_version < 147 ? OPTION_AREA_OLD : OPTION_AREA);
}

static void Put16(uint8_t *&p, unsigned v)
{
    *p++ = v >> 8;
    *p++ = v & 0xFF;
}

size_t WriteHeader(uint8_t *out, size_t cap, const DemoHeader &h)
{
    size_t need = HeaderSize(h.demo_version);
    if (cap < need)
        return 0;
    uint8_t *p = out;
    *p++ = DEMO_MAGIC; // 1x g_game.c:3917
    *p++ = 'D';
    *p++ = 'L';
    *p++ = h.format;
    *p++ = h.recorder_version;
    *p++ = h.demo_version;
    *p++ = h.revision;
    *p++ = h.skill;
    *p++ = h.episode;
    *p++ = h.map;
    *p++ = h.deathmatch;
    *p++ = h.respawn;
    *p++ = h.fast;
    *p++ = h.nomonsters;
    *p++ = h.consoleplayer;
    *p++ = h.timelimit;
    *p++ = h.multiplayer;
    for (int i = 0; i < MAX_DEMO_PLAYERS; i++)
        *p++ = h.player_in_game[i] ? 1 : 0;

    // option area, 1x g_game.c:3874-3960
    uint8_t *area = p;
    const DemoOptions &o = h.options;
    *p++ = o.solidcorpse;
    *p++ = o.doordelay;
    *p++ = 0x40 + o.voodoo_mode;
    *p++ = o.instadeath;
    *p++ = o.monsterfriction;
    *p++ = o.friction_model;
    *p++ = o.rndsoundpitch;
    *p++ = o.monbehavior;
    *p++ = o.doorstuck;
    *p++ = o.monstergravity;
    *p++ = o.monster_remember;
    *p++ = o.weapon_recoil;
    *p++ = o.invul_skymap;
    *p++ = o.zerotags;
    *p++ = o.dropoff;
    *p++ = o.falloff;
    *p++ = o.pursuit;
    *p++ = o.avoid_hazard;
    *p++ = o.backing;
    *p++ = o.staylift;
    *p++ = o.help_friend;
    Put16(p, o.distfriend);
    *p++ = o.monkeys;
    *p++ = o.dogs;
    *p++ = o.dog_jumping;
    Put16(p, o.respawnmonsterstime);
    Put16(p, o.itemrespawntime);
    *p++ = o.comp_tic >> 24;
    *p++ = o.comp_tic >> 16;
    *p++ = o.comp_tic >> 8;
    *p++ = o.comp_tic & 0xFF;
    *p++ = o.monster_health;
    *p++ = o.health_pickup;
    *p++ = o.armor_pickup;
    *p++ = o.ammo_pickup;
    size_t area_size = (h.demo_version < 147) ? OPTION_AREA_OLD : OPTION_AREA;
    // before 147 only the first 32 bytes exist; the later fields are then not stored
    if (size_t(p - area) > area_size)
        p = area + area_size;
    while (size_t(p - area) < area_size)
        *p++ = 0;
    return p - out;
}

size_t ReadHeader(const uint8_t *in, size_t len, DemoHeader &h)
{
    if (len < HEADER_FIXED || in[0] != DEMO_MAGIC || in[1] != 'D' || in[2] != 'L' ||
        in[3] == 0)
        return 0;
    DemoHeader r;
    r.format = in[3];
    r.recorder_version = in[4];
    r.demo_version = in[5];
    r.revision = in[6];
    size_t need = HeaderSize(r.demo_version);
    if (len < need)
        return 0;
    r.skill = in[7];
    r.episode = in[8];
    r.map = in[9];
    r.deathmatch = in[10];
    r.respawn = in[11];
    r.fast = in[12];
    r.nomonsters = in[13];
    r.consoleplayer = in[14];
    r.timelimit = in[15];
    r.multiplayer = in[16];
    for (int i = 0; i < MAX_DEMO_PLAYERS; i++)
        r.player_in_game[i] = in[HEADER_FIXED + i] != 0;

    // the area is zero filled, so a short (pre-147) area just reads as zeros past its end
    uint8_t area[OPTION_AREA] = {0};
    size_t area_size = (r.demo_version < 147) ? OPTION_AREA_OLD : OPTION_AREA;
    safe::copy(area, in + HEADER_FIXED + MAX_DEMO_PLAYERS,
               len - (HEADER_FIXED + MAX_DEMO_PLAYERS), area_size);
    const uint8_t *p = area;
    DemoOptions &o = r.options;
    o.solidcorpse = *p++;
    o.doordelay = *p++;
    // 1x g_game.c:4500: an old demo has no voodoo byte, the byte is the next option then
    if (*p >= 0x40)
        o.voodoo_mode = *p++ - 0x40;
    else
        o.voodoo_mode = 3; // Auto, the default
    o.instadeath = *p++;
    o.monsterfriction = *p++;
    o.friction_model = *p++;
    o.rndsoundpitch = *p++;
    o.monbehavior = *p++;
    o.doorstuck = *p++;
    o.monstergravity = *p++;
    o.monster_remember = *p++;
    o.weapon_recoil = *p++;
    o.invul_skymap = *p++;
    o.zerotags = *p++;
    o.dropoff = *p++;
    o.falloff = *p++;
    o.pursuit = *p++;
    o.avoid_hazard = *p++;
    o.backing = *p++;
    o.staylift = *p++;
    o.help_friend = *p++;
    o.distfriend = (p[0] << 8) | p[1];
    p += 2;
    o.monkeys = *p++;
    o.dogs = *p++;
    o.dog_jumping = *p++;
    o.respawnmonsterstime = (p[0] << 8) | p[1];
    p += 2;
    o.itemrespawntime = (p[0] << 8) | p[1];
    p += 2;
    o.comp_tic = (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
    p += 4;
    o.monster_health = *p++;
    o.health_pickup = *p++;
    o.armor_pickup = *p++;
    o.ammo_pickup = *p++;
    h = r;
    return need;
}

size_t WriteTic(uint8_t *out, const DemoCmd &cmd, DemoCmd &old, int format)
{
    uint8_t *p = out;
    uint8_t *zip = p++;
    uint8_t flags = 0;
    if (cmd.forward != old.forward)
    {
        *p++ = uint8_t(cmd.forward);
        old.forward = cmd.forward;
        flags |= ZT_FWD;
    }
    if (cmd.side != old.side)
    {
        *p++ = uint8_t(cmd.side);
        old.side = cmd.side;
        flags |= ZT_SIDE;
    }
    if (cmd.angle != old.angle)
    {
        *p++ = uint8_t(cmd.angle & 0xFF); // 1x WRITE16: little endian
        *p++ = uint8_t((cmd.angle >> 8) & 0xFF);
        old.angle = cmd.angle;
        flags |= ZT_ANGLE;
    }
    if (cmd.buttons != old.buttons)
    {
        *p++ = cmd.buttons;
        old.buttons = cmd.buttons;
        flags |= ZT_BUTTONS;
    }
    if (cmd.aiming != old.aiming)
    {
        *p++ = uint8_t(cmd.aiming & 0xFF);
        *p++ = uint8_t((cmd.aiming >> 8) & 0xFF);
        old.aiming = cmd.aiming;
        flags |= ZT_AIMING;
    }
    if (format >= DEMO_FORMAT_2X && (cmd.buttons_hi != old.buttons_hi || cmd.item != old.item))
    {
        *p++ = cmd.buttons_hi;
        *p++ = uint8_t(cmd.item);
        old.buttons_hi = cmd.buttons_hi;
        old.item = cmd.item;
        flags |= ZT_CHAT;
    }
    *zip = flags;
    return p - out;
}

int ReadTic(const uint8_t *in, size_t len, DemoCmd &old, int demo_version, int format)
{
    if (len < 1)
        return -1;
    if (in[0] == DEMOMARKER)
        return 0;
    uint8_t z = in[0];
    if (z & ZT_EXTRADATA)
        return -1;
    const uint8_t *p = in + 1;
    const uint8_t *end = in + len;
    auto need = [&](size_t n) { return size_t(end - p) >= n; };

    if (z & ZT_FWD)
    {
        if (!need(1))
            return -1;
        old.forward = int8_t(*p++);
    }
    if (z & ZT_SIDE)
    {
        if (!need(1))
            return -1;
        old.side = int8_t(*p++);
    }
    if (z & ZT_ANGLE)
    {
        if (demo_version < 125)
        {
            if (!need(1))
                return -1;
            old.angle = int16_t(*p++ << 8);
        }
        else
        {
            if (!need(2))
                return -1;
            old.angle = int16_t(p[0] | (p[1] << 8));
            p += 2;
        }
    }
    if (z & ZT_BUTTONS)
    {
        if (!need(1))
            return -1;
        old.buttons = *p++;
    }
    if (z & ZT_AIMING)
    {
        if (demo_version < 128)
        {
            if (!need(1))
                return -1;
            old.aiming = int8_t(*p++);
        }
        else
        {
            if (!need(2))
                return -1;
            old.aiming = int16_t(p[0] | (p[1] << 8));
            p += 2;
        }
    }
    if (z & ZT_CHAT)
    {
        if (format >= DEMO_FORMAT_2X)
        {
            if (!need(2))
                return -1;
            old.buttons_hi = *p++;
            old.item = int8_t(*p++);
        }
        else
        {
            if (!need(1))
                return -1;
            p++;
        }
    }
    return int(p - in);
}

bool IsVanillaVersion(int version)
{
    return version == 109 || version == 110;
}

size_t ReadVanillaHeader(const uint8_t *in, size_t len, DemoHeader &h)
{
    if (len < VANILLA_HEADER || !IsVanillaVersion(in[0]))
        return 0;
    DemoHeader r;
    r.format = DEMO_FORMAT_VANILLA;
    r.demo_version = in[0];
    r.recorder_version = in[0];
    r.skill = in[1];
    r.episode = in[2];
    r.map = in[3];
    r.deathmatch = in[4];
    r.respawn = in[5];
    r.fast = in[6];
    r.nomonsters = in[7];
    r.consoleplayer = in[8];
    for (int i = 0; i < VANILLA_PLAYERS; i++)
        r.player_in_game[i] = in[9 + i] != 0;
    r.multiplayer = r.player_in_game[1];
    h = r;
    return VANILLA_HEADER;
}

int ReadVanillaTic(const uint8_t *in, size_t len, DemoCmd &out)
{
    if (len < 1)
        return -1;
    if (in[0] == DEMOMARKER)
        return 0;
    if (len < VANILLA_TIC)
        return -1;
    out.forward = int8_t(in[0]);
    out.side = int8_t(in[1]);
    out.angle = int16_t(in[2] << 8);
    out.aiming = 0;
    out.buttons = in[3];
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
    if (in[0] > 4 || in[2] == 0)
        return 0;
    DemoHeader r;
    r.format = DEMO_FORMAT_RAVEN;
    r.skill = in[0];
    r.episode = in[1];
    r.map = in[2];
    if (hexen)
    {
        for (int i = 0; i < RAVEN_PLAYERS_HEXEN; i++)
        {
            r.player_in_game[i] = in[3 + 2 * i] != 0;
            r.player_class[i] = in[4 + 2 * i];
        }
    }
    else
    {
        for (int i = 0; i < RAVEN_PLAYERS_HERETIC; i++)
            r.player_in_game[i] = in[3 + i] != 0;
    }
    r.multiplayer = r.player_in_game[1];
    h = r;
    return need;
}

int ReadRavenTic(const uint8_t *in, size_t len, DemoCmd &out)
{
    if (len < 1)
        return -1;
    if (in[0] == DEMOMARKER)
        return 0;
    if (len < RAVEN_TIC)
        return -1;
    out.forward = int8_t(in[0]);
    out.side = int8_t(in[1]);
    out.angle = int16_t(in[2] << 8);
    out.aiming = 0;
    out.buttons = in[3];
    out.buttons_hi = 0;
    out.item = 0;
    out.lookfly = in[4];
    out.arti = in[5];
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
    static const int table[] = {0, 2, 3, 5, 6, 7, 8, 1, 4};
    if (vanilla_weapon < 0 || vanilla_weapon > 8)
        return 0;
    return table[vanilla_weapon];
}

unsigned VanillaButtonsTo2x(uint8_t v)
{
    unsigned b = v & (VBT_ATTACK | VBT_USE);
    if (v & VBT_CHANGE)
        b |= unsigned(VanillaWeaponTo2x((v & VBT_WEAPONMASK) >> VBT_WEAPONSHIFT) + 1) << 4;
    return b;
}

} // namespace demofmt

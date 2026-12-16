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
/// \brief Doom Legacy demo ("demo144") file format, as written by 1x 1.48.18
/// (legacy_one/trunk/src/g_game.c:3688-3960, 4395-4530).  Pure byte-level code, no engine state.

#ifndef DEMO_FORMAT_H
#define DEMO_FORMAT_H

#include <stddef.h>
#include <stdint.h>

namespace demofmt
{

enum
{
    DEMO_MAGIC = 144,       ///< first byte of every DoomLegacy demo (1x g_game.c:3917)
    DEMO_FORMAT_VANILLA = 0, ///< Doom 1.9 demos (the IWAD DEMO1..DEMO4): no DL header, 4 byte tics
    DEMO_FORMAT = 1,        ///< 1x "demo144_format"
    DEMO_FORMAT_2X = 2,     ///< 2x: the former ZT_CHAT byte carries the high buttons byte and the item
    DEMOMARKER = 0x80,      ///< ends the tic stream
    MAX_DEMO_PLAYERS = 32,
    OPTION_AREA = 64,       ///< size of the option block (32 before demoversion 147)
    OPTION_AREA_OLD = 32,
    HEADER_FIXED = 17,      ///< bytes before the player flags
};

/// The settings block after the player flags (1x g_game.c:3874-3960).  Bytes that are
/// 16 or 32 bit are big endian.  Fields not given to the game yet simply stay zero.
struct DemoOptions
{
    uint8_t solidcorpse = 0, doordelay = 0;
    uint8_t voodoo_mode = 0; ///< stored as 0x40 + value
    uint8_t instadeath = 0, monsterfriction = 0, friction_model = 0, rndsoundpitch = 0;
    uint8_t monbehavior = 0, doorstuck = 0, monstergravity = 0;
    uint8_t monster_remember = 0, weapon_recoil = 0, invul_skymap = 0, zerotags = 0;
    uint8_t dropoff = 0, falloff = 0, pursuit = 0, avoid_hazard = 0, backing = 0, staylift = 0;
    uint8_t help_friend = 0;
    uint16_t distfriend = 0;
    uint8_t monkeys = 0, dogs = 0, dog_jumping = 0;
    uint16_t respawnmonsterstime = 0, itemrespawntime = 0;
    uint32_t comp_tic = 0; ///< 1x game_comp_tic, the compatibility option bits
    uint8_t monster_health = 0, health_pickup = 0, armor_pickup = 0, ammo_pickup = 0;
};

struct DemoHeader
{
    uint8_t format = DEMO_FORMAT;
    uint8_t recorder_version = 0; ///< VERSION of the engine that recorded it
    uint8_t demo_version = 0;     ///< demoversion recorded
    uint8_t revision = 0;
    uint8_t skill = 0, episode = 1, map = 1;
    uint8_t deathmatch = 0, respawn = 0, fast = 0, nomonsters = 0, consoleplayer = 0;
    uint8_t timelimit = 0, multiplayer = 0;
    bool player_in_game[MAX_DEMO_PLAYERS] = {false};
    DemoOptions options;
};

/// Bytes the header takes, for the given demo version (option area is 32 before 147).
size_t HeaderSize(int demo_version);

/// Writes the header; returns the bytes written, 0 when \p cap is too small.
size_t WriteHeader(uint8_t *out, size_t cap, const DemoHeader &h);

/// Reads a DL header.  Returns bytes used, or 0 when the data is not a (complete) DL header.
size_t ReadHeader(const uint8_t *in, size_t len, DemoHeader &h);

/// The movement of one player in one tic, in the units of the demo file (1x ticcmd_t).
struct DemoCmd
{
    int8_t forward = 0, side = 0;
    int16_t angle = 0;  ///< 1x angleturn
    int16_t aiming = 0;
    uint8_t buttons = 0;
    uint8_t buttons_hi = 0; ///< 2x only (format 2): bits 8-15 of the 2x button word
    int8_t item = 0;        ///< 2x only (format 2): inventory item in use
    bool operator==(const DemoCmd &o) const
    {
        return forward == o.forward && side == o.side && angle == o.angle && aiming == o.aiming &&
               buttons == o.buttons && buttons_hi == o.buttons_hi && item == o.item;
    }
};

enum
{
    ZT_FWD = 0x01,
    ZT_SIDE = 0x02,
    ZT_ANGLE = 0x04,
    ZT_BUTTONS = 0x08,
    ZT_AIMING = 0x10,
    ZT_CHAT = 0x20, ///< 1x: no longer used, one byte follows.  Format 2: ZT_EXT, two bytes
    ZT_EXTRADATA = 0x40
};

/// 1x G_WriteDemoTiccmd (g_game.c:3762): only the fields that changed from \p old are written;
/// \p old is updated.  Returns the bytes written (at least 1).
size_t WriteTic(uint8_t *out, const DemoCmd &cmd, DemoCmd &old, int format = DEMO_FORMAT);

/// 1x G_ReadDemoTiccmd (g_game.c:3689, the Legacy branch): returns bytes consumed, 0 at the
/// demo marker, -1 when the data runs out.  \p old is updated and is the resulting command.
/// ZT_EXTRADATA is not understood and fails the read (1x has the text-command extradata there).
int ReadTic(const uint8_t *in, size_t len, DemoCmd &old, int demo_version,
            int format = DEMO_FORMAT);

//==========================================================================
//  Vanilla Doom demos (1x g_game.c:4042-4300, 3698-3712), the demos inside the IWADs
//==========================================================================

enum
{
    VANILLA_HEADER = 13, ///< version, skill, episode, map, deathmatch, respawn, fast, nomonsters,
                         ///< console player, 4 player flags
    VANILLA_PLAYERS = 4,
    VANILLA_TIC = 4      ///< forward, side, turn (high byte), buttons
};

/// True for the demo versions the vanilla reader accepts (109 = Doom 1.9, 110 = the source release).
bool IsVanillaVersion(int version);

/// Reads a vanilla header: returns the bytes used, 0 when it is not one.  The result has
/// format == DEMO_FORMAT_VANILLA, episode/map as the demo gives them (1-based), and demo_version
/// the demo's own version.  Deliberate difference: 1x reads 8 player flags for version 110;
/// the vanilla source release (MAXPLAYERS 4) wrote 4.
size_t ReadVanillaHeader(const uint8_t *in, size_t len, DemoHeader &h);

/// Reads one vanilla tic: returns bytes used, 0 at the demo marker, -1 when truncated.  The angle
/// is the per-tic turn *delta* (turn byte << 8), unlike the Legacy format's absolute angle;
/// buttons are the raw vanilla byte (see VanillaButtons).
int ReadVanillaTic(const uint8_t *in, size_t len, DemoCmd &out);

/// Vanilla button bits (d_event.h): BT_ATTACK 1, BT_USE 2, BT_CHANGE 4, weapon 3 bits << 3.
enum
{
    VBT_ATTACK = 1,
    VBT_USE = 2,
    VBT_CHANGE = 4,
    VBT_WEAPONMASK = 0x38,
    VBT_WEAPONSHIFT = 3
};

/// Vanilla weapon number -> 2x weapontype_t (the enums are ordered differently).
int VanillaWeaponTo2x(int vanilla_weapon);

/// Converts vanilla buttons to 2x's button word: attack = 1, use = 2, and a weapon change
/// (BT_CHANGE) becomes (weapon + 1) << 4 (ticcmd_t::WEAPONSHIFT); 0 means no change.
unsigned VanillaButtonsTo2x(uint8_t vanilla);

} // namespace demofmt

#endif

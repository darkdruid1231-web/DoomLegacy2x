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
/// \brief The server's per-tic player state packet (PKT_GAME_STATE) as plain data.

#ifndef NETSTATE_H
#define NETSTATE_H

#include <stddef.h>
#include <stdint.h>
#include <vector>
#include "m_fixed.h"

namespace lnet
{
class BitStream;
}

namespace netstate
{

/// Sizes of the arrays in a snapshot; n_interface.cpp checks them against NUMAMMO, NUMARMOR, NUMPOWERS and NUMINVENTORYSLOTS.
enum { NET_AMMO = 12, NET_ARMOR = 5, NET_POWERS = 12, NET_INVSLOTS = 14 };

/// One player in the packet.  Human and bot players look the same on the wire.
struct PlayerSnap
{
    uint8_t number = 0;   ///< player number, 1 based and not necessarily contiguous
    bool has_mobj = false; ///< false while the player has no pawn (dead, between maps)
    int32_t x = 0, y = 0, z = 0;
    uint32_t yaw = 0;
    uint16_t state = 0;
    // Pawn state the HUD and the weapon code read.  2x joined clients run no player thinkers,
    // so nothing else updates it after the join savegame.
    int16_t health = 0;
    int16_t armor[NET_ARMOR] = {};
    int16_t ammo[NET_AMMO] = {};
    uint32_t keycards = 0;
    uint8_t readyweapon = 0;
    uint64_t weaponowned = 0; ///< bit n set: weapon n is owned
    int16_t maxammo[NET_AMMO] = {}; ///< changes with the backpack / bag of holding

    /// Heretic and Hexen state, sent only when has_ext (Doom entries stay small).
    bool has_ext = false;
    int16_t powers[NET_POWERS] = {};   ///< power-up tics left
    uint8_t inv_n = 0;                 ///< artifact inventory slots in use
    uint8_t inv_type[NET_INVSLOTS] = {};
    uint8_t inv_count[NET_INVSLOTS] = {};
    int16_t morph_tics = 0;
    uint8_t pclass = 0;                ///< Hexen player class
};

/// The packet carries a coordinate as the raw 16.16 value.  fixed_t(int) would shift it again,
/// which put a joined client'"'"'s pawn in the wrong place (and so in the wrong blockmap cell).
inline int32_t FixedToWire(fixed_t f) { return int32_t(f.value()); }
inline fixed_t FixedFromWire(int32_t raw) { return fixed_t(raw, true); }

/// Largest number of players one packet can carry in `cap` bytes.
size_t MaxPlayers(size_t cap);

/// Writes type byte, tic, player count and the players.  Players that do not fit are left out
/// (the count is of those written).  Returns the number of bytes, 0 if even the header does not fit.
size_t Encode(uint8_t packet_type, uint32_t tic, const std::vector<PlayerSnap> &players, uint8_t *buf,
              size_t cap);

/// Reads what follows the type byte.  Returns false (and leaves `players` empty) if the
/// packet ends early.
bool Decode(lnet::BitStream &s, uint32_t &tic, std::vector<PlayerSnap> &players);

} // namespace netstate

#endif

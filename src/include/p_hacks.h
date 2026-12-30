// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: p_hacks.h 427 2007-01-31 12:46:04Z smite-meister $
//
// Copyright (C) 2004-2007 by DooM Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief Re-implementation of some original Doom "features"

#ifndef p_hacks_h
#define p_hacks_h 1

#include "g_pawn.h"

/// \brief Voodoo dolls
///
/// Originally a bug in the player spawning code. When there are several player_x
/// playerstarts in a map, the real PlayerPawn is spawned to the last one and the rest
/// spawn Voodoo dolls attached to the player.
///
/// In our implementation the doll is attached to a PlayerPawn (its victim).
/// Basically whatever happens to the doll, happens to the pawn.
/// Exceptions: recoil, sector damage.
/// 1x voodoo_mode, the current voodoo_mode_e (Auto becomes Multispawn when a wad has several
/// starts for a player, so it differs from the cvar).
extern int voodoo_mode;
/// 1x spechit_player: the last real player that tripped a switch or line. Not owned.
extern class PlayerInfo *spechit_player;

class VoodooDoll : public PlayerPawn
{
    DECLARE_CLASS(VoodooDoll)

    PlayerPawn *victim;

  public:
    /// While a game is loaded: the number of spechit_player, as the players come after the maps. 0: none
    static int loaded_trigger;

    VoodooDoll(const PlayerPawn &p);
    virtual ~VoodooDoll();

    virtual void CheckPointers();
    virtual void XYFriction(fixed_t oldx, fixed_t oldy);
    virtual void Think();

    virtual bool Touch(Actor *a);
    virtual bool Damage(Actor *inflictor, Actor *source, int damage, int dtype = dt_normal);

    static void Spawn(PlayerInfo *p, struct mapthing_t *mthing);
};

#endif

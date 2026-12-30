// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: p_enemy.h 504 2007-12-16 17:58:26Z smite-meister $
//
// Copyright (C) 1998-2007 by DooM Legacy Team.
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
/// \brief Common function prototypes for monster AI

#ifndef p_enemy_h
#define p_enemy_h 1

#define HITDICE(a) ((1 + (P_Random() & 7)) * (a))

const int MELEERANGE = 64;

/// MBF: is the Actor on the player side (MF3_FRIEND, or a player when friends are enabled)?
bool P_IsFriend(const class Actor *a);

/// 1x P_IsOnLift / P_IsUnderDamage for any Actor (the bots use them)
bool P_ActorIsOnLift(class Actor *a);
int P_ActorUnderDamage(class Actor *a);

/// MBF AI rules apply (Doom-family games with MBF behaviour on).
bool P_MbfAI();

/// 1x helper_MT: the thing substituted for the helper dogs (BEX [HELPER]), MT_DOGS by default.
int P_HelperType();

/// 1x: MT_DOGS or the substituted helper type (the latter only while a friend).
bool P_IsDogType(int type, bool is_friend);

/// Boom AI rules apply (EN_boom): Doom-family games only until the compat state is per game (#57).
bool P_BoomAI();

/// 1x SENTIENT(mo): alive and has a see state (players are sentient too).
bool P_ActorSentient(const class Actor *a);

/// Thing type for rules that compare types (MT_PLAYER for player pawns).
int P_ActorType(const class Actor *a);
const int AIMRANGE = 16 * 64;
const int MISSILERANGE = 32 * 64;

const float FLOATSPEED = 4;

enum dirtype_t
{
    DI_EAST,
    DI_NORTHEAST,
    DI_NORTH,
    DI_NORTHWEST,
    DI_WEST,
    DI_SOUTHWEST,
    DI_SOUTH,
    DI_SOUTHEAST,
    DI_NODIR,
    NUMDIRS
};

void P_NoiseAlert(class Actor *target, Actor *emitter);
/// MBF21 "Fast speed": remember the normal and fast speed of a thing type (DeHackEd).
void P_SetAltSpeed(int type, float normal, float fast);
void P_SetFastStates(bool fast);
float P_BulletSlope(class PlayerPawn *p);

int P_FaceMobj(Actor *source, Actor *target, angle_t *delta);
void P_MinotaurSlam(Actor *source, Actor *target);
bool P_TouchWhirlwind(Actor *target);

void A_FaceTarget(class DActor *actor);
void A_Chase(DActor *actor);
void A_Fall(DActor *actor);
void DropDoomItems(DActor *actor); ///< 1x P_KillMobj Doom drops
void A_Look(DActor *actor);
void A_Pain(DActor *actor);

#endif

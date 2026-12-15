// Emacs style mode select -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: acbot.h 307 2006-02-11 16:38:54Z jussip $
//
// Copyright (C) 2002-2004 by DooM Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
//
//-----------------------------------------------------------------------------

/// \file
/// \brief ACBot class

#ifndef acbot_h
#define acbot_h 1

#include "b_bot.h"
#include "botcfg.h"
#include "m_fixed.h"
#include <list>

/// \brief ACBot by tonyd, changes by rellik and smite-meister.
class ACBot : public BotAI
{
  protected:
    int skill;     ///< skill level of the bot, 0..4 (the AI's tables)
    int bot_skill; ///< 1x bot skill 0..5, for the speed
    botcfg::Respawn respawn; ///< waits botrespawntime after death

    byte num_weapons; // used to check if got a new weapon

    bool straferight;

    // timers
    int avoidtimer;
    int blockedcount; // if blocked by something like a barrel, will reverse and try to get around
                      // it
    int strafetimer;
    int weaponchangetimer;

    // ---- 1x bot_t (b_bot.h): what the bot has found and its timers ----
    // The Actor pointers are cleared by CheckPointers when the Actor is removed.
  public:
    enum
    {
        ATTN_none = 0,
        ATTN_item = 0x01,
        ATTN_heal = 0x02,
        ATTN_weapon = 0x04,
        ATTN_armor = 0x08,
        ATTN_team = 0x10,
        ATTN_enemy = 0x20
    };

    class Actor *best_item;           ///< best item seen
    class Actor *closest_enemy;       ///< best enemy seen
    class Actor *closest_missile;     ///< a missile to dodge
    class Actor *teammate;            ///< best reachable teammate
    class Actor *best_other_item;     ///< best item on the map, not necessarily seen
    class Actor *closest_other_enemy; ///< goes towards this enemy if there is nothing else to do
    class Actor *closest_other_teammate;
    class Actor *lastMobj;            ///< last enemy, item

    unsigned cannot_reach_sector; ///< sector number, or 0xFFFF
    unsigned cannot_reach_timer;
    unsigned look_timer;
    byte prev_attn;
    byte item_weight, enemy_weight, teammate_weight;
    byte other_item_weight, other_enemy_weight, other_teammate_weight;

    /// 1x B_LookForThings: choose item, enemy, teammate and missile of interest.
    void B_LookForThings(byte attn);
    /// 1x B_Reachable
    bool Reachable(class Actor *a);
    /// 1x B_ReachablePoint
    bool ReachablePoint(fixed_t x, fixed_t y);
    /// Forget the Actors that are about to be deleted.
    virtual void CheckPointers();
    void ClearTargets();
    /// Parity dump of the look result (tests/parity, -lookdump)
    void DumpLook();

  protected:
    class Actor *lastTarget;          // last moving target, either enemy or teammate
    fixed_t lastTargetX, lastTargetY; // where the last target was last seen

    std::list<struct SearchNode_t *> path; // path to the best item on the map
    SearchNode_t *destination;             // the closest node to where wants to go

  public:
    ACBot(int skill);
    int Skill() const { return skill; }         ///< the AI's skill 0..4
    int BotSkill() const { return bot_skill; }  ///< 1x bot skill 0..5
    virtual ~ACBot(){}; // shut up compiler

    virtual void BuildInput(PlayerInfo *p, int elapsed_tics);
    void ClearPath();

    void AvoidMissile(const Actor *missile);
    void ChangeWeapon();
    void TurnTowardsPoint(fixed_t x, fixed_t y);
    void AimWeapon();

    void LookForThings();
    bool LookForSpecialLine(fixed_t *x, fixed_t *y);

    bool QuickReachable(Actor *a);
    bool QuickReachable(fixed_t x, fixed_t y);
};

#endif

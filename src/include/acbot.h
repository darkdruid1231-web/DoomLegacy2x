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
#include "vect.h"
#include <cstddef>
#include <list>

class SearchNode_t;

/// \brief ACBot by tonyd, changes by rellik and smite-meister.
class ACBot : public BotAI
{
  protected:
    int skill = 0; ///< skill level of the bot, 0..4 (the AI's tables)
    int bot_skill = 0; ///< 1x bot skill 0..5, for the speed
    botcfg::Respawn respawn; ///< waits botrespawntime after death

    byte num_weapons = 0; // used to check if got a new weapon

    bool straferight = false;

    // timers
    int avoidtimer = 0;
    int blockedcount = 0; // if blocked by something like a barrel, will reverse and try to get around
                      // it
    int strafetimer = 0;
    int weaponchangetimer = 0;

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

    class Actor *best_item = nullptr; ///< best item seen
    class Actor *closest_enemy = nullptr; ///< best enemy seen
    class Actor *closest_missile = nullptr; ///< a missile to dodge
    class Actor *teammate = nullptr; ///< best reachable teammate
    class Actor *best_other_item = nullptr; ///< best item on the map, not necessarily seen
    class Actor *closest_other_enemy = nullptr; ///< goes towards this enemy if there is nothing else to do
    class Actor *closest_other_teammate = nullptr;
    class Actor *lastMobj = nullptr; ///< last enemy, item

    unsigned cannot_reach_sector = 0xFFFF; ///< sector number, or 0xFFFF
    unsigned cannot_reach_timer = 0;
    unsigned look_timer = 0;
    byte prev_attn = 0;
    byte item_weight = 0, enemy_weight = 0, teammate_weight = 0;
    byte other_item_weight = 0, other_enemy_weight = 0, other_teammate_weight = 0;

    // 1x bot_t task machine (b_game.c B_BuildTiccmd)
    enum botflags_t
    {
        BF_straferight = 0x01,
        BF_backup = 0x02,
        BF_avoid_mobj = 0x04,
        BF_avoid_point = 0x08,
        BF_bump = 0x10
    };
    // 1x bot_task_e: the order matters (comparisons)
    enum bottask_t
    {
        BB_idle, BB_rest, BB_dead, BB_die, BB_search, BB_find_item, BB_find_heal, BB_find_weapon,
        BB_find_armor, BB_find_friend, BB_find_enemy, BB_track, BB_attack, BB_come_here, BB_follow,
        BB_guard, BB_avoid,
        BB_immed_nop = 0x20, BB_run, BB_goto, BB_path, BB_find_door, BB_pass_door, BB_activate,
        BB_ride_lift, BB_exit_lift, BB_cross_line, BB_avoid_obstacle, BB_get_item, BB_turn_away,
        BB_fast_avoid, BB_panic
    };
    // The field types are those of 1x bot_t, so that the timers wrap the same way.
    fixed_t last_x, last_y;      ///< position of door or Actor
    unsigned short flags = 0; ///< BF_*
    unsigned short weapon_mask = 0; ///< to check if got a new weapon
    unsigned short avoid_timer = 0, weapon_change_timer = 0, run_timer = 0, task_timer = 0;
    byte blocked_count = 0, turn_timer = 0, strafe_timer = 0, turn_angle = 0, come_here_count = 0;
    byte prime_task = 0, tic_task = 0, speed_mom = 0;

    /// 1x B_BuildTiccmd: the whole bot AI of one tic (Doom and Heretic)
    void BuildTiccmd(PlayerInfo *p);
    /// Capture the flag, domination and assault: overrides where BuildTiccmd goes (b_flag.cpp).
    void GoForFlags(PlayerInfo *p, const vec_t<fixed_t> &vel);
    bool FlagGoal(const PlayerInfo *p, vec_t<fixed_t> &to, fixed_t &within) const;
    bool PostGoal(const PlayerInfo *p, vec_t<fixed_t> &to) const;
    /// Assault (b_assault.cpp).
    bool AssaultCalls(const PlayerInfo *p) const;
    vec_t<fixed_t> AssaultGoal(const PlayerInfo *p) const;
    vec_t<fixed_t> AssaultWatch(const PlayerInfo *p) const;
    void LookOut(const PlayerInfo *p);
    angle_t Apart(const PlayerInfo *p, angle_t way) const;
    bool DoorMoves(angle_t way) const;
    vec_t<fixed_t> flag_goal; ///< where to, looked up now and then
    vec_t<fixed_t> flag_last; ///< where it was a tic ago
    vec_t<fixed_t> flag_step; ///< on the way there
    bool flag_going = false;
    const void *flag_switch = nullptr; ///< the BotNav::Switch it goes to first, or NULL
    int flag_tries = 0; ///< how many times that was no use
    int flag_post = 0; ///< the post it has chosen
    int flag_seen = 0, flag_look = 0, flag_stuck = 0, flag_rest = 0, flag_items = 0, flag_push = 0; ///< tics
    bool LookForSpecialLine1x(fixed_t *x, fixed_t *y);
    bool FindNextNode();
    int TurnTowardsAngle(angle_t angle, angle_t thresh_angle);
    int TurnTowardsPoint1x(fixed_t x, fixed_t y);
    int TurnAwayPoint(fixed_t x, fixed_t y);
    int RelAngleToMobj(Actor *mo);
    void AimWeapon1x(Actor *enemy, int enemy_i_dist);
    void ChangeWeapon1x();
    /// Rockets are not fired at somebody close by, so it takes something else.
    void PutAwayRockets();
    byte SectorDamage(struct sector_t *sec);

    /// 1x B_LookForThings: choose item, enemy, teammate and missile of interest.
    void B_LookForThings(byte attn);
    /// 1x B_Reachable
    bool Reachable(class Actor *a);
    /// 1x B_ReachablePoint
    bool ReachablePoint(fixed_t x, fixed_t y);
    /// Forget the Actors that are about to be deleted.
    virtual void CheckPointers();
    virtual void ForgetMap();
    void ClearTargets();
    void ReleaseHeldItem();
    /// Parity dump of the look result (tests/parity, -lookdump)
    void DumpLook();

  protected:
    class Actor *lastTarget = nullptr; // last moving target, either enemy or teammate
    fixed_t lastTargetX, lastTargetY; // where the last target was last seen

    std::list<SearchNode_t *> path; // path to the best item on the map
    SearchNode_t *destination = nullptr; // the closest node to where wants to go

  public:
    ACBot(int skill);
    int Skill() const { return skill; }         ///< the AI's skill 0..4
    int BotSkill() const { return bot_skill; }  ///< 1x bot skill 0..5
    virtual ~ACBot(){}; // shut up compiler
    class Actor *held_item = nullptr; ///< removed best_item that is still referenced (1x keeps it alive)

    virtual void BuildInput(PlayerInfo *p, int elapsed_tics);
    void ClearPath();
    void ResetState();      // 1x B_SpawnBot memset
    bool was_dead = false; // the bot has had no live pawn since its last reset

    void AvoidMissile(const Actor *missile);
    void ChangeWeapon();
    void TurnTowardsPoint(fixed_t x, fixed_t y);
    void AimWeapon();

    void LookForThings();
    bool LookForSpecialLine(fixed_t *x, fixed_t *y);

    bool QuickReachable(Actor *a);
    bool QuickReachable(fixed_t x, fixed_t y);
};

// Default member initializers must not move these fields.
static_assert(sizeof(ACBot) == 336 && offsetof(ACBot, was_dead) == 328, "ACBot layout");

#endif

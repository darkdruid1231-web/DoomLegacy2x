// Emacs style mode select -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: b_bot.h 391 2006-11-28 13:50:16Z smite-meister $
//
// Copyright (C) 2004-2006 by DooM Legacy Team.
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
//-----------------------------------------------------------------------------

/// \file
/// \brief Bot players.

#ifndef b_bot_h
#define b_bot_h 1

/// \brief ABC for PlayerInfo AI (a client-side bot)
class BotAI
{
  protected:
    class PlayerInfo *subject; ///< the player the AI is controlling
    class PlayerPawn *pawn;    ///< shorthand for subject->pawn
    class Map *mp;             ///< shorthand for subject->mp
    struct ticcmd_t *cmd;      ///< shorthand for *subject->cmd

  public:
    BotAI();
    virtual ~BotAI()
    {
    }

    virtual void BuildInput(PlayerInfo *p, int elapsed_tics) = 0;

    /// Called when Actors are about to be deleted: forget pointers to them.
    virtual void CheckPointers() {}

    /// A map goes, and everything in it: forget it without looking at it.
    virtual void ForgetMap() {}
    bool In(const Map *m) const { return mp == m; }
};

extern unsigned num_bots;

void Command_AddBot_f(); ///< "addbot": the server adds one bot

struct consvar_t;
/// Bot cvars (1x b_game.c:78, m_menu.c:1334)
extern consvar_t cv_bots;
extern consvar_t cv_bot_skill;
extern consvar_t cv_bot_speed;
extern consvar_t cv_bot_skin;
extern consvar_t cv_bot_respawn_time;
extern consvar_t cv_bot_random;
extern consvar_t cv_bot_randseed;
extern consvar_t cv_bot_gen;
extern consvar_t cv_bot_grab;

void B_Register();

/// Server: add bots until `req` of them are in the game (1x B_Regulate_Bots).
void B_RegulateBots(int req);

/// A new host takes over the bots, which only the old one was running.
void B_AdoptBots();

/// The player has gone: delete its bot AI.
void B_DestroyBot(class LocalPlayerInfo *lp);

/// How fast a bot of the given skill 0..5 moves, 128 = full speed (1x bot_speed_frac).
int B_SpeedFrac(int bot_skill);
/// Tics a bot runs before it gets tired (1x bot_run_tics).
int B_RunTics(int bot_skill);
/// Seconds a dead bot waits before it respawns (1x cv_bot_respawn_time).
int B_RespawnTics();
/// 1x botgrab: does a bot take everything it sees?
bool B_Selfish();

#endif

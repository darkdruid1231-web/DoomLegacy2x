// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: p_tick.cpp 433 2007-02-07 19:06:40Z smite-meister $
//
// Copyright (C) 1993-1996 by id Software, Inc.
// Copyright (C) 1998-2006 by DooM Legacy Team.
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
/// \brief Part of Map class implementation. Thinkers, Map::Ticker().

#include "headless.h"
#include "parity_trace.h"
#include "g_game.h"
#include "m_random.h"
#include "g_map.h"
#include "p_effects.h"
#include "g_mapinfo.h"
#include "g_pawn.h"
#include "m_statedump.h"
#include "g_player.h"
#include "z_zone.h"

#include "r_defs.h"
#include "r_main.h"

// Resets the Thinker list
void Map::InitThinkers()
{
    thinkercap.prev = thinkercap.next = &thinkercap;
}

// Adds a new Thinker at the end of the list.
void Map::AddThinker(Thinker *t)
{
    if (!t)
        return;
    t->mp = this;
    // Vanilla Heretic and Hexen run a thinker added by the thinker that is running in the
    // same tic, even when the runner was the last in the list. 1.48.18 P_RunThinkers
    // captures the successor before the call, so Doom keeps that older order.
    if (game.mode >= gm_heretic && runner_next == &thinkercap)
        runner_next = t;
    thinkercap.prev->next = t;
    t->next = &thinkercap;
    t->prev = thinkercap.prev;
    thinkercap.prev = t;
}

// Removes a Thinker from the Map without deleting it
void Map::DetachThinker(Thinker *t)
{
    if (game.mode >= gm_heretic && runner_next == t)
        runner_next = t->next;
    t->mp = NULL;
    t->next->prev = t->prev;
    t->prev->next = t->next;
    t->prev = t->next = NULL;

    force_pointercheck = true;
}

// Moves a Thinker to the removal list
void Map::RemoveThinker(Thinker *t)
{
    if (game.mode >= gm_heretic && runner_next == t)
        runner_next = t->next;
    t->next->prev = t->prev;
    t->prev->next = t->next;

    // Most Thinkers could be deleted right away (it is assumed that there will be
    // no dangling pointers, or that they have already been taken care of.)
    // This does not work for Actors. Hence...
    DeletionList.push_back(t);
    // TODO perhaps this is needed just for Actors, and other Thinkers can be deleted right away?
}

void Map::RunThinkers()
{
    Thinker *t, *next;

    // 1x p_tick.c:478: every player thinks before the thinker list runs
    if (game.server)
        for (size_t i = 0; i < players.size(); i++)
            if (players[i]->pawn && players[i]->pawn->mp == this)
                players[i]->pawn->PlayerThink();

    for (t = thinkercap.next; t != &thinkercap; t = next)
    {
        // if t is removed while it thinks, its next pointer will no longer be valid.
        // Doom (1.48.18) takes the successor before the call. Heretic and Hexen take it
        // after, so a thinker appended by the last runner still runs in this tic.
        if (game.mode >= gm_heretic)
        {
            runner_next = t->next;
            t->Think();
            next = runner_next;
        }
        else
        {
            next = t->next;
            t->Think();
        }
    }
    runner_next = NULL;
}

void Map::PointerCleanup()
{
    // Removed Actors that a bot pointed at: free them once the bot lets go
    for (size_t i = 0; i < HeldList.size();)
    {
        Actor *a = static_cast<Actor *>(HeldList[i]);
        if (a->bot_holds > 0)
            i++;
        else
        {
            delete a;
            HeldList.erase(HeldList.begin() + i);
        }
    }

    int n = DeletionList.size();
    if (n == 0 && !force_pointercheck)
        return;

    for (Thinker *t = thinkercap.next; t != &thinkercap; t = t->next)
        t->CheckPointers();

    // FIXME unfortunate HACK (the entire sound alert system is unrealistic!)
    for (int i = 0; i < numsectors; i++)
        if (sectors[i].soundtarget && (sectors[i].soundtarget->eflags & MFE_REMOVE))
            sectors[i].soundtarget = NULL;

    force_pointercheck = false;

    for (int i = 0; i < n; i++)
    {
        Actor *a = dynamic_cast<Actor *>(DeletionList[i]);
        if (a && a->bot_holds > 0)
            HeldList.push_back(a);
        else
            delete DeletionList[i];
    }

    DeletionList.clear();
}

// Ticks the map forward in time
void Map::Ticker()
{
    // CONS_Printf("Tic begins..");
    int i = 0;

    if (game.server)
    {
        // The headless dump numbers this tic after maptic increments, so events
        // that happen now are tagged with the number the dump will write.
        ParityTrace_BeginTic(maptic + 1);

        // Apply pending ticcmds from network clients before running thinkers
        ApplyPendingTiccmds();

        // 1x spawns the players, then runs the level script, then ticks (p_setup.c:2640-2693)
        if (FS_levelscript_pending)
        {
            if (!respawnqueue.empty())
                i = RespawnPlayers();
            bool pawn = players.empty(); // nobody to wait for
            for (size_t k = 0; k < players.size(); k++)
                if (players[k]->pawn)
                    pawn = true;
            if (pawn)
                FS_RunLevelScript();
        }

        // 1x has the players spawned before the first tic runs (p_setup.c), so they act in it
        if (maptic == 0 && !respawnqueue.empty() && !FS_levelscript_pending)
            i = RespawnPlayers();

        // vanilla G_Ticker runs G_DoReborn at the start of the tic after the player pressed USE
        const bool raven_demo = demoplayback && game.mode >= gm_heretic;
        if (raven_demo && maptic > 0 && !respawnqueue.empty())
            i = RespawnPlayers();

        RunThinkers();

        // after a player is respawned, its input should be built before it is used in RunThinkers.
        if (!respawnqueue.empty() && !(raven_demo && maptic > 3))
            i = RespawnPlayers();

        UpdateSpecials();
        R_Update(game.tic); // animated textures, hexen p_tick.c P_AnimateSurfaces: its random lengths use P_Random
        // vanilla Hexen runs the lightning at the end of P_AnimateSurfaces, after the animations
        if (info->lightning)
            effects->LightningFlash();
        RespawnSpecials();
        ExtraDogTicker();
        if (teleport_delay)
            teleport_delay--;
        if (come_here)
            come_here--; // 1x p_tick.c:502
        UpdateSoundSequences();
        FS_DelayedScripts();
        HandlePlayers();
    }
    else
    {
        // client tick
        if (players.size() == 0)
        {
            info->state = MapInfo::MAP_FINISHED;
            // info->state = MapInfo::MAP_INSTASIS; // TODO alternative
            return;
        }

        for (Thinker *t = thinkercap.next; t != &thinkercap; t = t->next)
            t->ClientThink();
        R_Update(game.tic);
    }

    PointerCleanup(); // this must be done AFTER players have left the Map, BEFORE they enter
                      // another

    ParityTrace_EndTic();

    // for par times etc.
    maptic++;

    // -clientdump: a netgame client writes the dump too, to compare it with the server's
    if (game.server || headless::ClientDump())
        headless::OnTic(this);
    SD_Tick(this);

    // vanilla Heretic G_Ticker runs SB_Ticker after P_Ticker, and the status bar's life chain
    // wiggle takes a P_Random on odd tics. The roll is part of the game's random stream, so
    // demos only stay in sync if it is made here too (after the state dump, as in vanilla).
    if (game.mode == gm_heretic && game.server && (maptic & 1))
        P_Random();

    // CONS_Printf("tick done\n");
}

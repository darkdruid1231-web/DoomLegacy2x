// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: g_type.cpp 518 2007-12-31 02:54:58Z smite-meister $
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
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief Game types (dm, coop, ctf...)

#include "tnl_stub.h"

#include "core/ISerializer.h"

#include "n_connection.h"
#include "n_interface.h"
#include "n_netfil.h"

#include "command.h"
#include "cvars.h"

#include "g_game.h"
#include "g_map.h"
#include "g_pawn.h"
#include "g_player.h"
#include "g_team.h"
#include "g_type.h"
#include "match_screens.h"

#include "w_wad.h"

TNL_IMPLEMENT_CLASS(GameType);

GameType::GameType()
{
    gt_name = "Coop";
    gt_version = 0;
    e.game = &game;
}

void GameType::WriteServerInfo(BitStream &s)
{
    consvar_t::SaveNetVars(s);
    fc.WriteNetInfo(s);                       // file names, sizes and md5 sums
    s.writeString(game.mapinfo_lump.c_str()); // HACK
    // TODO how long it has been running, how long to go,  gamestate, tick, serverplayer?
}

bool GameType::ReadServerInfo(BitStream &s)
{
    if (!consvar_t::LoadNetVars(s))
        return false;

    // the server's file list; the client downloads what it lacks
    std::vector<netfile::FileListEntry> files;
    if (!netfile::ReadFileList(s, files))
        return false;
    NetFile_ClientSetNeed(files);

    char name[128];
    if (!s.readString(name, sizeof(name)))
        return false;
    game.mapinfo_lump = name;
    return true;
}

// ISerializer overloads - TNL-free serialization
void GameType::WriteServerInfo(DoomLegacy::ISerializer &s)
{
    consvar_t::SaveNetVars(s);
    // TODO: fc.WriteNetInfo() has no ISerializer overload - stub for now
    // fc.WriteNetInfo(s); // file names, sizes and md5 sums
    s.writeString(game.mapinfo_lump.c_str()); // HACK
}

void GameType::ReadServerInfo(DoomLegacy::ISerializer &s)
{
    consvar_t::LoadNetVars(s);

    // void ReadNetInfo(ISerializer &s)
    S32 n;
    s.read(&n, sizeof(S32) * 8); // number of files

    bool dl;
    std::string tmpname; // ISerializer.readString takes std::string&
    S32 size;
    byte md5[16];

    for (int i = 0; i < n; i++)
    {
        s.read(&dl, sizeof(bool) * 8); // downloadable?
        s.readString(tmpname);         // ISerializer.readString takes std::string&
        // copy to char array if needed
        s.read(&size, sizeof(S32) * 8);
        s.read(md5, 16);
    }

    std::string mapname;
    s.readString(mapname); // HACK, mapinfo lump name
    game.mapinfo_lump = mapname;
}

// scope query on server
void GameType::performScopeQuery(GhostConnection *c)
{
    // CONS_Printf("doing scope query\n");

    // first scope the players and their pawns
    for (GameInfo::player_iter_t t = e.game->Players.begin(); t != e.game->Players.end(); t++)
    {
        PlayerInfo *p = t->second;
        bool owner = (p->connection == c); // connection c owns this player

        c->objectInScope(p); // player information is always in scope for everyone

        // pawns and pov's are usually in scope only to their owners
        if (!cv_hiddenplayers.value || owner)
        {
            if (p->pawn)
                c->objectInScope(p->pawn);

            if (p->pov)
                c->objectInScope(p->pov);
        }
    }

    // TODO in mods, here you could scope bases, flags etc.

    LConnection *lc = static_cast<LConnection *>(c);
    // then actors (and thinkers?) in PVSs of the players of this connection
    int n = lc->player.size();
    for (int i = 0; i < n; i++)
    {
        PlayerInfo *p = lc->player[i];
        /*
        if (p->playerstate == PST_RESPAWN ||
        p->playerstate == PST_INMAP ||
        p->playerstate == PST_FINISHEDMAP)
        */
        Map *m = p->mp;
        if (m)
        {
            // player is in a Map, can see something

            // TODO for now, ignore PVS, scope all stuff in Map
            // TODO use IterateThinkers?
            for (Thinker *t = m->thinkercap.next; t != &m->thinkercap; t = t->next)
            {
                Actor *a = t->Inherits<Actor>();
                if (a)
                    c->objectInScope(a);
            }
        }
    }
}

void GameType::Frag(PlayerInfo *killer, PlayerInfo *victim)
{
    killer->Frags[victim->number]++;
    match::Fragged(killer, victim);

    // scoring rule.  With flags or posts, only those count for the side.
    e.game->AssignTeams();
    const bool captures = killer->mp && killer->mp->FragsDoNotScore();
    if (killer->team == 0)
        if (killer != victim)
            killer->score++;
        else
            killer->score--;
    else if (killer->team != victim->team)
    {
        if (!captures)
            e.game->teams[killer->team]->score++;
        killer->score++;
    }
    else
    {
        if (!captures)
            e.game->teams[killer->team]->score--;
        killer->score--;
    }
}

void GameType::ScriptFrag(PlayerInfo *p)
{
    e.game->AssignTeams();
    if (p->team != 0)
        e.game->teams[p->team]->score++;
    p->score++;
}

/*
  // subclass Map, give Map class virtual methods: Setup...

cv_deathmatch functionality::

kept:
 dm mapobject spawning / dm starts?
 giving ammo
 giving weapon pieces
 heretic weapon PL2 ammo use (damn!)
 chaos and banishment device destinations
 some Hexen monster and weapon properties
 hud/stbar look

removed:
 messagesystem changes
 health item autouse (use baby skill if you want it!)

new consvars:
 leaveplacedweapons

gametype hooks:
 setting consvars when starting game
 spawnplayer (dm keys!)
 finale/intermission behavior (handles also teleport_exitmap)


cv_teamplay::

 teamstarts
 scoring, scoreboards
 intermission

*/

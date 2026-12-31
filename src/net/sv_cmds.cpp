// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: sv_cmds.cpp 1109 2014-05-17 17:38:05Z smite-meister $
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
/// \brief Server/client console commands

#include "command.h"
#include "restartlevel.h"
#include "exitlevel.h"
#include "fragtable.h"
#include "playerinfo.h"
#include "g_team.h"
#include "turbo.h"
void G_SetTurbo(int scale); // engine/g_input.cpp
#include "console.h"
#include "cvars.h"
#include "parser.h"

#include "n_interface.h"
#include "t_parse.h"
#include "t_script.h"

#include "g_actor.h"
#include "g_game.h"
#include "g_level.h"
#include "g_map.h"
#include "g_mapinfo.h"
#include "g_pawn.h"
#include "g_player.h"

#include "hud.h"
#include "i_system.h"
#include "m_misc.h"
#include "w_wad.h"

//========================================================================
//    Informational commands
//========================================================================

//  Returns program version.
void Command_Version_f()
{
    CONS_Printf("%s " __TIME__ " " __DATE__ "\n", LEGACY_VERSION_BANNER);
}

// prints info about current game and server
void Command_GameInfo_f() // TODO
{
    CONS_Printf("Server: %d\n", game.server);
    CONS_Printf("Netgame: %d\n", game.netgame);
    CONS_Printf("Multiplayer: %d\n", game.multiplayer);
    CONS_Printf("Network state: %d\n", game.net->netstate);
}

// prints info about a map
void Command_MapInfo_f()
{
    MapInfo *m;
    if (COM.Argc() > 1)
    {
        m = game.FindMapInfo(string_to_upper(COM.Argv(1)).c_str());
        if (!m)
        {
            CONS_Printf("No such map.\n");
            return;
        }
    }
    else
    {
        if (!com_player || !com_player->mp)
            return;
        m = com_player->mp->info;
    }

    CONS_Printf("Map %d: %s (%s)\n", m->mapnumber, m->nicename.c_str(), m->lumpname.c_str());
    if (!m->version.empty())
        CONS_Printf("Version: %s\n", m->version.c_str());
    CONS_Printf("Par: %d s\n", m->partime);
    if (!m->author.empty())
        CONS_Printf("Author: %s\n", m->author.c_str());
    if (!m->description.empty())
        CONS_Printf("%s\n", m->description.c_str());
}

// prints player roster
void Command_Players_f()
{
    CONS_Printf("Num             Name Score Ping\n");
    for (GameInfo::player_iter_t t = game.Players.begin(); t != game.Players.end(); t++)
    {
        PlayerInfo *p = t->second;
        // TODO highlight serverplayers
        CONS_Printf("%3d %16s  %4d %4d\n", p->number, p->name.c_str(), 1, 20);
    }
}

// The players' frag data in the form of fragtable.h
static std::vector<fragtable::Player> FragPlayers()
{
    std::vector<fragtable::Player> v;
    for (GameInfo::player_iter_t t = game.Players.begin(); t != game.Players.end(); t++)
    {
        PlayerInfo *p = t->second;
        fragtable::Player f;
        f.number = p->number;
        f.name = p->name;
        f.team = p->team;
        f.frags = p->Frags;
        v.push_back(f);
    }
    return v;
}

// prints the players with their network node (1x d_clisrv.c:3514 Command_PlayerInfo).  The
// server's own players are node 0 and marked white; clients are nodes 1.. in connection order.
// (A client does not know the nodes of the others: they all show as 0.)
void Command_PlayerInfo_f()
{
    for (GameInfo::player_iter_t t = game.Players.begin(); t != game.Players.end(); t++)
    {
        PlayerInfo *p = t->second;
        int node = 0;
        if (game.net && p->connection)
            for (size_t i = 0; i < game.net->client_con.size(); i++)
                if (game.net->client_con[i] == p->connection)
                    node = int(i) + 1;
        bool serverplayer = (game.server || !game.netgame) && !p->connection && !p->bot;
        CONS_Printf("%s\n", playerinfo::Line(serverplayer, p->number, node, p->name).c_str());
    }
}

// prints the frag table (1x d_netcmd.c:883 Command_Frags_f, hu_stuff.c:1215)
void Command_Frags_f()
{
    if (!fragtable::FragsAllowed(cv_deathmatch.value))
    {
        CONS_Printf("Frags : show the frag table\n");
        CONS_Printf("Only for deathmatch games\n");
        return;
    }

    std::vector<std::string> lines = fragtable::PlayerLines(FragPlayers());
    for (size_t i = 0; i < lines.size(); i++)
        CONS_Printf("%s\n", lines[i].c_str());
}

// changes over in a game of blue against red, or says who is where
void Command_Side_f()
{
    if (cv_teamplay.value != sides::TEAMPLAY)
    {
        CONS_Printf("side blue|red : change sides, in a game with teamplay Sides\n");
        return;
    }
    const std::string to = COM.Argc() > 1 ? COM.Argv(1) : "";
    if (to != "blue" && to != "red")
    {
        for (auto &i : game.Players)
            CONS_Printf("%s: %s\n", i.second->name.c_str(), i.second->team ? sides::Name(i.second->team) : "no side");
        return;
    }
    for (int i = 0; i < NUM_LOCALHUMANS; i++)
        if (com_player && LocalPlayers[i].info == com_player)
        {
            LocalPlayers[i].side = to == "blue" ? sides::BLUE : sides::RED;
            LocalPlayers[i].UpdatePreferences();
        }
}

// prints the frag table of the teams (1x d_netcmd.c:895 Command_TeamFrags_f, hu_stuff.c:1184)
void Command_TeamFrags_f()
{
    if (!fragtable::TeamFragsAllowed(cv_deathmatch.value, cv_teamplay.value))
    {
        CONS_Printf("teamfrags : show the frag table for teams\n");
        CONS_Printf("Only for deathmatch teamplay games\n");
        return;
    }

    std::vector<std::string> names;
    for (size_t i = 0; i < game.teams.size(); i++)
        names.push_back(game.teams[i] ? game.teams[i]->name : std::string());

    std::vector<std::string> lines = fragtable::TeamLines(FragPlayers(), names);
    for (size_t i = 0; i < lines.size(); i++)
        CONS_Printf("%s\n", lines[i].c_str());
}

//========================================================================
//    Utilities
//========================================================================

bool ConvertMapToHexen(int lumpnum);

/// Converts the relevant parts of a Doom/Heretic map to Hexen format,
/// writes the lumps on disk.
void Command_ConvertMap_f()
{
    if (COM.Argc() < 2)
    {
        CONS_Printf("Usage: convertmap <maplumpname>\n");
        return;
    }

    string temp = string_to_upper(COM.Argv(1));
    int lump = fc.FindNumForName(temp.c_str());
    if (lump == -1)
    {
        CONS_Printf("Map %s cannot be found.\n", temp.c_str());
        return;
    }

    ConvertMapToHexen(lump);
}

//========================================================================
//    Chat commands
//========================================================================

// helper function
static void PasteMsg(char *buf, int i)
{
    int j = COM.Argc();

    strcpy(buf, COM.Argv(i++));

    for (; i < j; i++)
    {
        strcat(buf, " ");
        strcat(buf, COM.Argv(i));
    }
}

void Command_Say_f()
{
    char buf[255];

    if (COM.Argc() < 2)
    {
        CONS_Printf("say <message> : send a message\n");
        return;
    }

    if (!com_player)
        return;

    PasteMsg(buf, 1);
    game.net->SendChat(com_player->number, 0, buf);
}

void Command_Sayto_f()
{
    char buf[255];

    if (COM.Argc() < 3)
    {
        CONS_Printf("sayto <playername|playernum> <message> : send a message to a player\n");
        return;
    }

    if (!com_player)
        return;

    PlayerInfo *p = game.FindPlayer(COM.Argv(1));
    if (!p)
        return;

    PasteMsg(buf, 2);
    game.net->SendChat(com_player->number, p->number, buf);
}

void Command_Sayteam_f()
{
    char buf[255];

    if (COM.Argc() < 2)
    {
        CONS_Printf("sayteam <message> : send a message to your team\n");
        return;
    }

    if (!com_player)
        return;

    PasteMsg(buf, 1);
    game.net->SendChat(com_player->number, -com_player->number, buf); // the sender's team
}

//========================================================================
//    Basic game commands
//========================================================================

// temporarily pauses the game, or in netgame, requests pause from server
void Command_Pause_f()
{
    if (!game.server && !cv_allowpause.value)
    {
        CONS_Message("Server allows no pauses.\n");
        return;
    }

    bool on;

    if (COM.Argc() > 1)
        on = atoi(COM.Argv(1));
    else
        on = !game.paused;

    game.net->Pause(0, on);
}

// quit the game immediately
void Command_Quit_f()
{
    I_Quit();
}

// connect to a remote server
void Command_Connect_f()
{
    if (COM.Argc() < 2)
    {
        CONS_Printf("connect <serveraddress> : connect to a server\n"
                    "connect ANY : connect to the first LAN server found\n");
        return;
    }

    if (game.Playing())
    {
        CONS_Printf("End the current game first.\n");
        return;
    }

    CONS_Printf("connecting...\n");

    if (!strcasecmp(COM.Argv(1), "any"))
        game.net->CL_StartPinging(true);
    else
        game.net->CL_Connect(Address(COM.Argv(1)));
}

/// d_netcmd.c:1016 exitgame: quit the netgame (server or client) and go back to the title.
void Command_ExitGame_f()
{
    if (game.netgame && game.net)
        game.net->QuitNetGame();

    // An attract demo still running here would keep its buffer and its cvars (1x
    // Command_ExitGame_f runs after D_DisableDemo, which stops the demo first).
    if (demoplayback)
        game.StopDemo();

    // Resets the client side too (CL_Reset), the players and the game state.
    if (game.net)
        game.net->CL_Reset();
    game.SV_Reset(false);

    if (!game.dedicated)
        game.StartIntro();
}

// shuts down the current game
void Command_Reset_f()
{
    if (demoplayback)
        game.StopDemo();

    game.SV_Reset(false);

    if (!game.dedicated)
        game.StartIntro();
}

//========================================================================
//    Game management (server only)
//========================================================================

// load a game
void Command_Load_f() // TODO
{
    if (COM.Argc() != 2)
    {
        CONS_Printf("load <slot>: load a saved game\n");
        return;
    }

    if (!game.server)
    {
        CONS_Printf("Only the server can load a game.\n");
        return;
    }

    game.LoadGame(atoi(COM.Argv(1)));
}

// save the game
void Command_Save_f()
{
    if (COM.Argc() != 3)
    {
        CONS_Printf("save <slot> <desciption>: save game\n");
        return;
    }

    if (!game.server)
    {
        CONS_Printf("Only server can save a game\n");
        return;
    }

    int slot = atoi(COM.Argv(1));
    string desc = string_to_upper(COM.Argv(2));

    game.SaveGame(slot, desc.c_str());
}

//  play a demo, add .lmp for external demos
//  eg: playdemo demo1 plays the internal game demo
void Command_Playdemo_f()
{
    char name[256];

    if (COM.Argc() != 2)
    {
        CONS_Printf("playdemo <demoname> : playback a demo\n");
        return;
    }

    // disconnect from server here ?
    if (game.netgame)
    {
        CONS_Message("\nYou can't play a demo while in net game\n");
        return;
    }

    // open the demo file
    strcpy(name, COM.Argv(1));
    // dont add .lmp so internal game demos can be played
    // FIL_DefaultExtension (name, ".lmp");

    CONS_Printf("Playing back demo '%s'.\n", name);

    game.PlayDemo(name);
}

//  stop current demo
//
void Command_Stopdemo_f()
{
    game.CheckDemoStatus();
    CONS_Printf("Stopped demo.\n");
}

//  time a demo: play it as fast as possible and report the speed (1x g_game.c G_TimeDemo)
void Command_Timedemo_f()
{
    char name[256];

    if (COM.Argc() != 2)
    {
        CONS_Printf("timedemo <demoname> : time a demo\n");
        return;
    }

    if (game.netgame)
    {
        CONS_Message("\nYou can't time a demo while in net game\n");
        return;
    }

    strncpy(name, COM.Argv(1), sizeof(name) - 1);
    name[sizeof(name) - 1] = 0;
    G_TimeDemo(name);
}

//  record <name> : record the next game started into name.lmp
void Command_Record_f()
{
    if (COM.Argc() != 2)
    {
        CONS_Printf("record <demoname> : record the next game started into <demoname>.lmp\n");
        return;
    }
    if (game.netgame || demoplayback || demorecording)
    {
        CONS_Printf("Cannot start recording now.\n");
        return;
    }
    char name[64];
    strncpy(name, COM.Argv(1), sizeof(name) - 1);
    name[sizeof(name) - 1] = 0;
    G_RecordDemo(name);
    if (game.Playing())
    {
        // the game is already running: the header is written now
        game.BeginRecording();
    }
    else
        CONS_Printf("The demo starts with the next game.\n");
}

//  Add a pwad at run-time
//  Search for sounds, maps, musics, etc..
void Command_Addfile_f() // TODO
{
    // FIXME rewrite the "late adding of wadfiles to the resource list"-system
    if (COM.Argc() != 2)
    {
        CONS_Printf("addfile <wadfile.wad> : load wad file\n");
        return;
    }
    /*
        // here check if file exist !!!</parameter>
        if( !findfile(MAPNAME,NULL,false) )
          {
        CONS_Printf("\2File %s' not found\n",MAPNAME);
        return;
          }
    */

    // P_AddWadFile(COM.Argv(1), NULL);
}

// Autoload command for config files
void Command_Autoload_f()
{
    if (COM.Argc() != 2)
    {
        CONS_Printf("autoload <filename> : add file to autoload list\n");
        return;
    }

    extern void D_AddAutoloadFile(const char *file);
    D_AddAutoloadFile(COM.Argv(1));
}

/// Initialize a new game using a MAPINFO lump
void Command_NewGame_f()
{
    if (COM.Argc() < 3 || COM.Argc() > 5)
    {
        CONS_Printf("Usage: newgame <MAPINFO lump> (local | server) [episode] [skill]\n");
        return;
    }

    if (game.Playing())
    {
        CONS_Printf("First end the current game.\n");
        return;
    }

    int sk = sk_medium;
    int epi = 0;
    if (COM.Argc() >= 4)
    {
        epi = atoi(COM.Argv(3)) - 1;

        if (COM.Argc() >= 5)
        {
            sk = atoi(COM.Argv(4));
            sk = (sk > sk_nightmare) ? sk_nightmare : ((sk < sk_baby) ? sk_baby : sk);
        }
    }

    int lump = fc.FindNumForName(COM.Argv(1));
    if (lump < 0)
    {
        CONS_Printf("MAPINFO lump '%s' not found.\n", COM.Argv(1));
        return;
    }

    bool reread = false;
    if (game.mapinfo_lump != COM.Argv(1))
    {
        game.mapinfo_lump = COM.Argv(1);
        reread = true;
    }

    if (!game.SV_SpawnServer(reread))
        return;

    if (!strcasecmp(COM.Argv(2), "server"))
        game.SV_SetServerState(true);

    const Episode *temp = game.GetEpisode(epi);
    game.SV_StartGame(skill_t(sk), temp->minfo->mapnumber, temp->entrypoint);
}

// starts or restarts the game
void Command_StartGame_f()
{
    if (COM.Argc() > 3)
    {
        CONS_Printf("Usage: startgame [episode] [skill]\n");
        return;
    }

    if (!game.server)
    {
        CONS_Printf("Only the server can restart the game.\n");
        return;
    }

    if (game.mapinfo.empty())
    {
        CONS_Printf("No MAPINFO lump loaded, use newgame instead!\n");
        return;
    }

    int sk = sk_medium;
    int epi = 0;
    if (COM.Argc() >= 2)
    {
        epi = atoi(COM.Argv(1)) - 1;

        if (COM.Argc() >= 3)
        {
            sk = atoi(COM.Argv(2));
            sk = (sk > sk_nightmare) ? sk_nightmare : ((sk < sk_baby) ? sk_baby : sk);
        }
    }

    const Episode *temp = game.GetEpisode(epi);
    game.SV_StartGame(skill_t(sk), temp->minfo->mapnumber, temp->entrypoint);
}

/// Warp to a new map.
/// Called either from map <mapname> console command, or idclev cheat.
// What exitlevel (mapnumber 0) and map do.  Every machine of a netgame runs this (SV_DoMapChange).
void ApplyMapChange(int mapnumber, int entrypoint)
{
    if (!game.currentcluster)
        return;
    if (mapnumber)
    {
        game.currentcluster->Finish(mapnumber, entrypoint);
        return;
    }
    for (MapInfo *m : game.currentcluster->maps)
        if (m->me)
        {
            Map *map = m->me;
            game.exit_map = map->info; // for UMAPINFO, like Map::ExitMap
            game.exit_secret = false;
            game.umi_exit_pending = true;
            size_t n = map->players.size();
            for (size_t i = 0; i < n; i++)
                map->players[i]->ExitLevel(ResolveExitMap(map->info, 0), 0); // save the pawn if needed
            return;
        }
}

void Command_Map_f()
{
    if (COM.Argc() < 2 || COM.Argc() > 7)
    {
        CONS_Printf("Usage: map <number|name> [<entrypoint>]: warp players to a map.\n");
        return;
    }

    if (COM.Argc() > 3)
    {
        CONS_Printf("Warning: Using old syntax for map command.\n");
        // map <mapname[.wad]> [-skill <1..5>] [-monsters <0/1>] [-noresetplayers]
        int i;
        if ((i = COM.CheckParm("-skill")) != 0)
        {
            int temp = atoi(COM.Argv(i + 1)) - 1;
            game.skill = skill_t(max(min(temp, int(sk_nightmare)), int(sk_baby)));
        }

        if ((i = COM.CheckParm("-monsters")) != 0)
            cv_nomonsters.Set(*COM.Argv(i + 1) == '0');

        if (COM.CheckParm("-noresetplayers"))
            ; // TODO
    }

    if (!game.server)
    {
        CONS_Printf("Only the server can change the map.\n");
        return;
    }

    if (!game.currentcluster)
    {
        CONS_Printf("No game running.\n");
        return;
    }

    MapInfo *m = game.FindMapInfo(string_to_upper(COM.Argv(1)).c_str());
    if (!m)
    {
        CONS_Printf("No such map.\n");
        return;
    }

    if (!m->found)
    {
        CONS_Printf("Map %s cannot be found.\n", m->lumpname.c_str());
        return;
    }

    int ep = atoi(COM.Argv(2));

    CONS_Printf("Warping to %s (%s)...\n", m->nicename.c_str(), m->lumpname.c_str());
    game.net->SV_DoMapChange(m->mapnumber, ep);
}

void Command_RestartLevel_f()
{
    // 1x d_netcmd.c:806 Command_Restart_f
    switch (restartlevel::Check(game.netgame, game.state == GameInfo::GS_LEVEL))
    {
    case restartlevel::NOT_IN_NET:
        CONS_Message("Restartlevel don't work in network\n");
        return;
    case restartlevel::NOT_IN_LEVEL:
        CONS_Message("You should be in a level to restart it !\n");
        return;
    default:
        break;
    }

    // G_DoLoadLevel(true): leave the running map for itself, players reborn with everything reset
    // (a forced close resets the players, as 1x resetplayer does).
    if (!game.currentcluster)
        return;
    for (MapInfo *m : game.currentcluster->maps)
        if (m->me)
        {
            game.currentcluster->Finish(m->mapnumber, 0);
            return;
        }
    CONS_Printf("No level is running.\n");
}

void Command_ExitLevel_f()
{
    // 1x d_netcmd.c:922 Command_ExitLevel_f
    exitlevel::Verdict v = exitlevel::Check(game.server, game.state == GameInfo::GS_LEVEL, demoplayback);
    if (v.only_server)
    {
        CONS_Message("Only the server can exit the level\n");
        return;
    }
    if (v.warn)
        CONS_Message("You should be in a level to exit it !\n");

    // G_ExitLevel: a normal exit for everybody, only in a level.  The console command is not
    // subject to allowexitlevel (exitmode), which guards the exit lines and bosses in 1x.
    if (!v.send || !exitlevel::Acts(game.state == GameInfo::GS_LEVEL) || !game.currentcluster)
        return;
    game.net->SV_DoMapChange(0, 0);
}

// turbo <10-255> : scale the player's speed (1x g_game.c:1490 Command_Turbo_f)
void Command_Turbo_f()
{
    switch (turbo::Check(cv_allowturbo.value, game.netgame, COM.Argc()))
    {
    case turbo::REFUSED:
        CONS_Printf("This server don't allow turbo\n");
        return;
    case turbo::USAGE:
        CONS_Printf("turbo <10-255> : set turbo");
        return;
    default:
        break;
    }

    int scale = turbo::ClampScale(atoi(COM.Argv(1)));
    CONS_Printf("turbo scale: %i%%\n", scale);
    G_SetTurbo(scale);
}

// throws out a remote client
void Command_Kick_f()
{
    if (COM.Argc() != 2)
    {
        CONS_Printf("kick <playername> | <playernum> : kick a player from the game.\n");
        return;
    }

    if (game.server)
    {
        PlayerInfo *p = game.FindPlayer(COM.Argv(1));
        if (!p)
            CONS_Printf("there is no player with that name/number\n");
        else
        {
            // 1x Command_Kick: KICK_MSG_GO_AWAY.  Tell the client before the player goes.
            if (p->connection && game.net)
                game.net->Kick(p, "Go away");
            p->playerstate = PST_REMOVE;
        }
    }
    else
        CONS_Printf("You are not the server.\n");
}

// helper function for Command_Kill_f
void Kill_pawn(Actor *v, Actor *k)
{
    if (v && v->health > 0)
    {
        v->flags |= MF_SHOOTABLE;
        v->flags2 &= ~(MF2_NONSHOOTABLE | MF2_INVULNERABLE);
        v->Damage(k, k, 10000, dt_always);
    }
}

void SV_Suicide(PlayerInfo *p)
{
    if (p && p->pawn)
        Kill_pawn(p->pawn, p->pawn);
}

void SV_RunOrder(const ServerOrder &o)
{
    PlayerInfo *p = NULL;
    GameInfo::player_iter_t i = game.Players.find(o.player);
    if (i != game.Players.end())
        p = i->second;
    if (!p)
        return;

    switch (o.op)
    {
        case ServerOrder::KILL:
            Kill_pawn(p->pawn, NULL); // the server does the killing
            break;
        case ServerOrder::MASSACRE:
            if (p->mp)
                CONS_Printf("%d monsters killed.\n", p->mp->Massacre());
            break;
        case ServerOrder::ACS:
            if (p->mp && p->pawn)
            {
                byte args[5];
                for (int k = 0; k < 5; k++)
                    args[k] = o.args[k];
                p->mp->ACS_StartScript(o.script, args, p->pawn, NULL, 0); // no trigger line
            }
            break;
        case ServerOrder::FSSCRIPT:
            if (p->mp && p->pawn && o.script >= 0 && o.script < MAXSCRIPTS && p->mp->FS_levelscript &&
                p->mp->FS_levelscript->children[o.script])
                p->mp->FS_RunScript(o.script, p->pawn);
            break;
    }
}

// Kills just about anything
void Command_Kill_f()
{
    if (COM.Argc() < 2)
    {
        CONS_Printf("Usage: kill me | <playernum> | monsters\n");
        // TODO extend usage: kill team
        return;
    }

    if (!game.server)
    {
        // client players can only commit suicide
        if (COM.Argc() > 2 || strcmp(COM.Argv(1), "me"))
            CONS_Printf("Only the server can kill others thru the console!\n");
        else if (com_player)
            game.net->RequestSuicide(com_player->number);

        return;
    }

    PlayerInfo *p;
    for (int i = 1; i < COM.Argc(); i++)
    {
        const char *s = COM.Argv(i);

        if (!strcasecmp(s, "me") && com_player)
        {
            game.net->SV_DoSuicide(com_player);
        }
        else if (!strcasecmp(s, "monsters"))
        {
            // the map the one asking is on; a dedicated server takes the first player's
            PlayerInfo *who = com_player && com_player->mp ? com_player : NULL;
            for (GameInfo::player_iter_t t = game.Players.begin(); !who && t != game.Players.end(); t++)
                if (t->second->mp)
                    who = t->second;
            if (who)
            {
                ServerOrder o;
                o.op = ServerOrder::MASSACRE;
                o.player = who->number;
                game.net->SV_DoOrder(o);
            }
        }
        else if ((p = game.FindPlayer(s)))
        {
            ServerOrder o; // another player by number or name
            o.op = ServerOrder::KILL;
            o.player = p->number;
            game.net->SV_DoOrder(o);
        }
        else
        {
            CONS_Printf("Player %s is not in the game.\n", s);
        }
    }
}

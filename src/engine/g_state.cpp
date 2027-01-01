// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: g_state.cpp 533 2009-06-11 08:31:10Z smite-meister $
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
/// \brief Part of GameInfo class implementation.
/// Methods related to game state changes.

#include "frame_dump.h"
#include "headless.h"
#include "interp.h"
#include "g_game.h"
#include "screen.h"
#include "v_video.h"
#include "n_netrepair.h"
#include "n_netwait.h"
#include "g_level.h"
#include "g_map.h"
#include "g_mapinfo.h"
#include "g_pawn.h"
#include "g_player.h"
#include "g_team.h"
#include "g_umapinfo.h"

#include "command.h"
#include "cvars.h"

#include "n_connection.h"
#include "n_interface.h"

#include "am_map.h"
#include "f_finale.h"
#include "hud.h"
#include "wi_stuff.h"

#include "console.h"
#include "m_menu.h"
#include "modern.h"

void GameInfo::AssignTeams()
{
    int mode = cv_teamplay.value;
    const bool two = mode == sides::TEAMPLAY;
    size_t n = two ? sides::NUM_SIDES : mode ? TeamInfo::NUM_COLORS + 1 : 0;

    if (teams.size() != n)
    {
        for (size_t i = 0; i < teams.size(); i++)
            delete teams[i];
        teams.clear();
        for (size_t i = 0; i < n; i++)
            teams.push_back(new TeamInfo);
    }
    for (size_t i = 0; i < n; i++)
    {
        if (!teams[i])
            teams[i] = new TeamInfo;
        teams[i]->color = i == 0 ? 0 : two ? sides::Color(int(i)) : int(i) - 1;
        teams[i]->name = i == 0 ? "Unteamed" : TeamInfo::ColorName(teams[i]->color);
    }

    for (player_iter_t it = Players.begin(); it != Players.end(); it++)
    {
        PlayerInfo *p = it->second;
        if (!mode)
            p->team = 0;
        else if (two)
            p->team = sides::Real(p->options.side) ? p->options.side : 0;
        else
            p->team = 1 + max(0, mode == 1 ? p->options.color : p->options.skin) % TeamInfo::NUM_COLORS;
        if (p->pawn)
            p->pawn->team = p->team;
    }
}

void GameInfo::GiveSides()
{
    if (server && cv_teamplay.value == sides::TEAMPLAY && !demoplayback)
    {
        std::vector<sides::Member> all;
        std::vector<PlayerInfo *> who;
        for (auto &i : Players)
            if (i.second && i.second->playerstate != PST_REMOVE && !i.second->spectator)
            {
                all.push_back({i.second->options.side, i.second->bot});
                who.push_back(i.second);
            }
        sides::Fill(all);
        for (size_t i = 0; i < all.size(); i++)
            who[i]->options.side = all[i].side;
    }
    AssignTeams();
    for (auto &i : Players)
        if (i.second)
            i.second->ApplyLook();
}

void GameInfo::ClearTeamScores()
{
    for (TeamInfo *t : teams)
        if (t)
            t->score = 0;
}

// WARNING : check cv_fraglimit>0 before call this function !
bool GameInfo::CheckScoreLimit()
{
    // only checks score, doesn't count it. score must therefore be
    // updated in real time
    if (cv_teamplay.value)
    {
        AssignTeams();
        int i, n = teams.size();
        for (i = 0; i < n; i++)
            if (teams[i]->score >= cv_fraglimit.value)
                return true;
    }
    else
    {
        player_iter_t i;
        for (i = Players.begin(); i != Players.end(); i++)
            if ((*i).second->score >= cv_fraglimit.value)
                return true;
    }
    return false;
}

int GameInfo::GetFrags(fragsort_t **fragtab, int type)
{
    // PlayerInfo class holds a raw frags table for each player.
    // It also holds a cumulative, game type sensitive frag field named score
    // if the game type is changed in the middle of a game, score is NOT zeroed,
    // just the scoring system is different from there on.

    // scoring is done in PlayerPawn::Kill

    int i, j;
    int n = Players.size();

    int ret;
    fragsort_t *ft;

    player_iter_t u, w;

    if (cv_teamplay.value)
    {
        AssignTeams();
        int m = teams.size();
        ft = new fragsort_t[m];

        // const int cm = m;
        std::vector<std::vector<int>> teamfrags(m, std::vector<int>(m));

        for (i = 0; i < m; i++)
        {
            ft[i].num = i; // team 0 are the unteamed
            ft[i].color = teams[i]->color;
            ft[i].name = teams[i]->name.c_str();
        }

        // calculate teamfrags
        for (u = Players.begin(); u != Players.end(); u++)
        {
            int team1 = (*u).second->team;

            for (w = Players.begin(); w != Players.end(); w++)
            {
                int team2 = (*w).second->team;

                teamfrags[team1][team2] += (*u).second->Frags[(*w).first];
            }
        }

        // type is a magic number telling which fragtable we want
        switch (type)
        {
            case 0: // just normal frags
                for (i = 0; i < m; i++)
                    ft[i].count = teams[i]->score;
                break;

            case 1: // buchholtz
                for (i = 0; i < m; i++)
                {
                    ft[i].count = 0;
                    for (j = 0; j < m; j++)
                        if (i != j)
                            ft[i].count += teamfrags[i][j] * teams[j]->score;
                }
                break;

            case 2: // individual
                for (i = 0; i < m; i++)
                {
                    ft[i].count = 0;
                    for (j = 0; j < m; j++)
                        if (i != j)
                        {
                            if (teamfrags[i][j] > teamfrags[j][i])
                                ft[i].count += 3;
                            else if (teamfrags[i][j] == teamfrags[j][i])
                                ft[i].count += 1;
                        }
                }
                break;

            case 3: // deaths
                for (i = 0; i < m; i++)
                {
                    ft[i].count = 0;
                    for (j = 0; j < m; j++)
                        ft[i].count += teamfrags[j][i];
                }
                break;

            default:
                break;
        }

        ret = m;
    }
    else
    {
        // not teamgame
        ft = new fragsort_t[n];
        for (i = 0, u = Players.begin(); u != Players.end(); i++, u++)
        {
            PlayerInfo *p = u->second;
            ft[i].num = p->number;
            ft[i].color = p->Color();
            ft[i].name = p->name.c_str();
        }

        // type is a magic number telling which fragtable we want
        switch (type)
        {
            case 0: // just normal frags
                for (i = 0, u = Players.begin(); u != Players.end(); i++, u++)
                    ft[i].count = (*u).second->score;
                break;

            case 1: // buchholtz
                for (i = 0, u = Players.begin(); u != Players.end(); i++, u++)
                {
                    ft[i].count = 0;
                    for (w = Players.begin(); w != Players.end(); w++)
                        if (u != w)
                        {
                            int k = (*w).first;
                            ft[i].count += (*u).second->Frags[k] *
                                           ((*w).second->score + (*w).second->Frags[k]);
                            // FIXME is this formula correct?
                        }
                }
                break;

            case 2: // individual
                for (i = 0, u = Players.begin(); u != Players.end(); i++, u++)
                {
                    ft[i].count = 0;
                    for (w = Players.begin(); w != Players.end(); w++)
                        if (u != w)
                        {
                            int k = (*u).first;
                            int l = (*w).first;
                            if ((*u).second->Frags[l] > (*w).second->Frags[k])
                                ft[i].count += 3;
                            else if ((*u).second->Frags[l] == (*w).second->Frags[k])
                                ft[i].count += 1;
                        }
                }
                break;

            case 3: // deaths
                for (i = 0, u = Players.begin(); u != Players.end(); i++, u++)
                {
                    ft[i].count = 0;
                    for (w = Players.begin(); w != Players.end(); w++)
                        ft[i].count += (*w).second->Frags[(*u).first];
                }
                break;

            default:
                break;
        }
        ret = n;
    }

    *fragtab = ft;
    return ret;
}

// ticks the game forward in time
/// The eye height and the weapon in hand follow the player's movement, once a tic (1.48.18
/// P_CalcHeight, from P_PlayerThink).  Only where there is a screen.
static void BobViews()
{
    if (game.dedicated || (headless::Active() && !FrameDump_Active()))
        return;
    for (PlayerInfo *p : ViewPlayers)
        if (p && p->mp && p->pov)
            p->CalcViewHeight();
}

void GameInfo::Ticker()
{
    tic++;

    // Lockstep: the server tells the clients what everyone's input for this tic is, before it
    // uses it.  A client gets here only through that packet (LNetInterface::CL_HandleTic).
    const bool level_tic = state == GS_LEVEL;
    if ((level_tic || state == GS_INTERMISSION || state == GS_FINALE) && server && net)
        net->SV_SendTic();

    // demo cmds are read/written when the map is about to tick, see below

    // do main actions
    switch (state)
    {
        case GS_INTRO:
            // 1x D_AdvanceDemo: no new page while a menu or the console is up (but beside the modern
            // title menu the loop goes on).  Otherwise
            // the page under the menu would start the next attract demo behind it.
            if ((!Menu::active || (Menu::ModernShowing() && modern::OnTitle())) && !con.IsOpen() && --pagetic <= 0)
                AdvanceIntro();
            break;

        case GS_LEVEL:
            if (!paused && currentcluster)
            {
                if (RunDemoTic())
                {
                    Interp_BeforeTic();
                    currentcluster->Ticker();
                    BobViews();
                }
            }

            if (!dedicated)
            {
                hud.Ticker();
                automap.Ticker();
            }
            break;

        case GS_WAIT:
            NetWait_Ticker();
            // The clients start with the next tic's packet, so this one does nothing more
            return;

        case GS_INTERMISSION:
            wi.Ticker();
            break;

        case GS_FINALE:
            F_Ticker();
            break;

        case GS_NULL:
        default:
            // do nothing
            break;
    }

    MapInfo *m;
    PlayerInfo *p;

    if (state != GS_LEVEL)
        return;

    // manage players
    for (player_iter_t t = Players.begin(); t != Players.end();)
    {
        p = t->second;
        t++; // because "old t" may be invalidated

        if (p->playerstate == PST_REMOVE)
        {
            // the player is removed from the game (invalidates "old t")
            if (!p->mp)
                RemovePlayer(p->number); // first the maps throw out the removed player, then the
                                         // game proper.

            // TODO purge the removed players from the frag maps of other players?
        }
        else
            p->Ticker();
    }

    for (player_iter_t t = Players.begin(); t != Players.end(); t++)
    {
        p = t->second;

        if (p->playerstate == PST_NEEDMAP)
        {
            // assign the player to a map
            CONS_Debug(dbg::CAT_MAP, "Map request for player %d\n", p->number);

            if (p->requestmap == 0)
            {
                m = initial_map; // first map in game
                p->entrypoint = initial_ep;

                // whoever joins a netgame or a split screen later goes where the others are
                if (netgame || multiplayer)
                    for (player_iter_t o = Players.begin(); o != Players.end(); o++)
                        if (o->second && o->second->mp)
                        {
                            m = o->second->mp->info;
                            break;
                        }
            }
            else
                m = FindMapInfo(p->requestmap);

            if (!m)
            {
                // game ends
                currentcluster->Finish(p->requestmap, p->entrypoint);
                StartFinale(NULL);
                break;
            }
            else if (!m->found)
                m = currentcluster->maps[0]; // TODO or give an error?

            // UMAPINFO: the text after the map is shown, also when the cluster stays the same
            if (umi_exit_pending && cv_deathmatch.value == 0)
            {
                umi_exit_pending = false;
                const umi_map_t *u = exit_map ? UMI_ForMap(exit_map->lumpname) : NULL;
                const umi_str_t *text = u ? (exit_secret ? &u->intertextsecret : &u->intertext) : NULL;
                if (text && text->set)
                {
                    // the text replaces the finale of the cluster, an empty text skips it (1x)
                    if (currentcluster->number != m->cluster)
                        umi_skip_cluster_finale = true;
                    if (F_StartUMAPINFOFinale(currentcluster, u, exit_secret, false))
                    {
                        SetState(GS_FINALE);
                        break;
                    }
                }
            }

            // cluster change?
            if (currentcluster->number != m->cluster)
            {
                // TODO minor thing: if several players exit maps on the same tick,
                // and someone besides the first one causes a cluster change, some
                // maps could be loaded in vain...

                // cluster change!
                currentcluster->Finish(p->requestmap, p->entrypoint);

                MapCluster *next = FindCluster(m->cluster);
                StartFinale(next);
                currentcluster = next;

                break; // this is important! no need to check the other players.
            }

            // the second round of assault goes on with what the first has given
            if (assault_again.map != m->mapnumber)
            {
                p->Reset(!currentcluster->keepstuff, true);

                // normal individual mapchange
                if (m->state == MapInfo::MAP_UNLOADED)
                    ClearTeamScores();
            }
            if (!m->Activate(p))
                I_Error("Darn!\n");
        }
    }

    // for the clients' consistency checks, on the state the tic ends with
    if (level_tic && server && netgame)
        NetRepair_ServerRecordTic(tic);
}

// called as a result of the rpc
void GameInfo::StartIntermission()
{
    SetState(GS_INTERMISSION);
}

//
void GameInfo::EndIntermission()
{
    SetState(GS_LEVEL);

    for (player_iter_t i = Players.begin(); i != Players.end(); i++)
        if (i->second && i->second->playerstate == PST_INTERMISSION)
            i->second->playerstate = PST_NEEDMAP;
}

bool GameInfo::CanSnapshot()
{
    if (state != GS_LEVEL)
        return false;
    bool in_map = false;
    for (player_iter_t i = Players.begin(); i != Players.end(); i++)
    {
        if (!i->second)
            continue;
        if (i->second->playerstate == PST_LEAVINGMAP)
            return false; // about to leave for the intermission
        if (i->second->pawn && i->second->mp && i->second->pawn->mp != i->second->mp)
            return false; // assigned to the map, but not spawned in it yet
        if (i->second->mp)
            in_map = true;
    }
    return in_map;
}

// Pressing fire or use between two levels of a netgame votes to skip.  (1x moves on as soon as
// anybody presses, WI_checkForAccelerate; here it takes everyone, or the intermission's timer.)
bool GameInfo::SkipVote()
{
    int wanted = 0, voters = 0;
    for (player_iter_t i = Players.begin(); i != Players.end(); i++)
    {
        PlayerInfo *p = i->second;
        if (!p || p->bot || p->playerstate == PST_REMOVE)
            continue;
        // whoever joined between the levels has no say yet
        if (state == GS_INTERMISSION ? p->playerstate != PST_INTERMISSION : !p->pawn)
            continue;
        const int now = p->cmd.buttons & (ticcmd_t::BT_ATTACK | ticcmd_t::BT_USE);
        int &held = skip_held[i->first];
        if (now & ~held)
            skip_wanted.insert(i->first);
        held = now;
        voters++;
        wanted += int(skip_wanted.count(i->first));
    }

    if (wanted != skip_for || voters != skip_voters)
        CONS_Debug(dbg::CAT_GAME, "%d of %d want to skip\n", wanted, voters);
    skip_for = wanted;
    skip_voters = voters;
    return voters > 0 && wanted == voters;
}

void GameInfo::ResetSkipVotes()
{
    SkipVote(); // what is held down now does not count
    skip_wanted.clear();
    skip_for = 0;
    skip_since = tic;
    // inputs still waiting were made in the level: they must not turn into votes
    for (player_iter_t i = Players.begin(); i != Players.end(); i++)
        if (i->second)
            i->second->pendingCmds.Clear();
}

void GameInfo::DrawSkipVotes(int seconds) const
{
    if (!netgame || !hud_font)
        return;
    string s = va("%d of %d want to skip", skip_for, skip_voters);
    if (seconds >= 0)
        s += va(" - next level in %d", seconds);
    hud_font->DrawString((BASEVIDWIDTH - hud_font->StringWidth(s.c_str())) / 2,
                         BASEVIDHEIGHT - 10, s.c_str(), V_SCALE);
}

void GameInfo::StartFinale(MapCluster *next)
{
    // check need for finale
    if (cv_deathmatch.value == 0)
    {
        // check winning
        if (!next)
        {
            SetState(GS_FINALE);
            const umi_map_t *u = (umi_exit_pending && exit_map) ? UMI_ForMap(exit_map->lumpname) : NULL;
            umi_exit_pending = false;
            if (u)
            {
                if (!F_StartUMAPINFOFinale(currentcluster, u, exit_secret, true))
                    EndFinale();
            }
            else
                F_StartFinale(currentcluster, false, true); // final piece of story is exittext
            return;
        }

        if (umi_skip_cluster_finale)
        {
            umi_skip_cluster_finale = false; // UMAPINFO has handled the text of this exit
            return;
        }

        int c = currentcluster->number;
        int n = next->number;
        // check "mid-game finale" (story) (requires cluster change)
        if (n != c)
        {
            if (!next->entertext.empty())
            {
                SetState(GS_FINALE);
                F_StartFinale(next, true, false);
                return;
            }
            else if (!(currentcluster->exittext.empty()))
            {
                SetState(GS_FINALE);
                F_StartFinale(currentcluster, false, false);
                return;
            }
        }
    }
    else
    {
        // no finales in deathmatch
        // FIXME end game here, show final frags
        // if (nextcluster == NULL)
        // CL_Reset();
    }
}

void GameInfo::EndFinale()
{
    SetState(GS_LEVEL);
}

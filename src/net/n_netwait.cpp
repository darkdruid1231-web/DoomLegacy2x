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
/// \brief Waiting for players before a netgame starts: engine side.
///
/// 1x d_clisrv.c 2725-2900.  Deviations: 2x clients join a server that is already open and
/// run their own simulation, so a client only shows the server's wait state (PKT_NETWAIT)
/// and drops back to its ordinary state when the server says "start"; 1x clients are held
/// in GS_WAITINGPLAYERS by their own tic loop.

#include "n_netwait.h"

#include <string.h>

#include "command.h"
#include "cvars.h"
#include "d_event.h"
#include "d_main.h"
#include "doomdef.h"
#include "g_game.h"
#include "keys.h"
#include "lnet.h"
#include "m_argv.h"
#include "m_random.h"
#include "n_connection.h"
#include "n_interface.h"
#include "m_menu.h"
#include "modern.h"
#include "netwait.h"
#include "v_video.h"
void M_DrawTextBox(int x, int y, int width, int height); // engine/menu/menu_helpers.h

static CV_PossibleValue_t wait_players_cons_t[] = {{0, "MIN"}, {32, "MAX"}, {0, NULL}};
static CV_PossibleValue_t wait_timeout_cons_t[] = {{0, "MIN"}, {244, "MAX"}, {0, NULL}};

// 1x m_menu.c:1349-1352; CV_HIDEN there means "not saved with the other cvars' menus"
consvar_t cv_wait_players = {"wait_players", "2", CV_SAVE, wait_players_cons_t};
consvar_t cv_wait_timeout = {"wait_timeout", "0", CV_SAVE, wait_timeout_cons_t};

void NetWait_Register()
{
    cv_wait_players.Reg();
    cv_wait_timeout.Reg();
}

static netwait::State wait_state;

//=============================================================================

void NetWait_ParseCommandLine()
{
    // d_net.c:1811.  A value outside the cvar range means "leave the cvar alone".
    int num = -1;
    if (game.dedicated)
        num = 0; // dedicated: no local players, -server can give another value

    if (M_CheckParm("-server"))
    {
        // -server N waits for N players, a plain -server for just the first; 0 lets players
        // join in-game, with the timeout deciding when the game starts.
        if (M_IsNextParm())
            num = netwait::ClampPlayers(atoi(M_GetNextParm()));
        else
            num = 1;
    }

    if (num >= 0)
        cv_wait_players.Set(num);
}

int NetWait_Players()
{
    // those of this screen take their places when the game begins
    const bool coming = game.state == GameInfo::GS_WAIT && game.server && !game.dedicated;
    return int(game.Players.size()) + (coming ? 1 + cv_splitscreen.value : 0);
}

static void CountNodes(int &nodes, int &players)
{
    nodes = players = 0;
    // the local players are a node of their own (unless dedicated)
    if (!game.dedicated)
    {
        nodes = 1;
        players = 1 + cv_splitscreen.value;
    }

    if (game.net)
        for (size_t i = 0; i < game.net->client_con.size(); i++)
        {
            LConnection *c = game.net->client_con[i];
            if (c && !c->player.empty())
            {
                nodes++;
                players += int(c->player.size());
            }
        }
}

static void SendUpdate()
{
    if (!game.net)
        return;
    uint8_t buf[1 + netwait::PACKET_SIZE];
    buf[0] = PKT_NETWAIT;
    netwait::Encode(wait_state, P_GetRandIndex(), buf + 1, sizeof(buf) - 1);
    for (size_t i = 0; i < game.net->client_con.size(); i++)
        if (game.net->client_con[i])
            game.net->client_con[i]->sendPacket(buf, sizeof(buf));
}

//=============================================================================

bool NetWait_Begin()
{
    if (!game.server || !game.netgame)
        return false;

    wait_state = netwait::Begin(true, true, cv_wait_players.value, cv_wait_timeout.value, TICRATE);
    // Nothing to wait for?  Then start at once, as 1x does on its first wait tic.
    if (wait_state.wait_netplayer == 0 && wait_state.wait_tics == 0)
        return false;

    CONS_Message("Waiting for players: %d, timeout %d s.\n", wait_state.wait_netplayer,
                cv_wait_timeout.value);
    game.SetState(GameInfo::GS_WAIT);
    return true;
}

void NetWait_BeginJoiner()
{
    wait_state = netwait::BeginJoinerWait();
}

void NetWait_EndJoiner()
{
    wait_state = netwait::State();
}

void NetWait_Ticker()
{
    int nodes, players;
    netwait::TickResult r;

    if (game.server)
    {
        CountNodes(nodes, players);
        r = netwait::Tick(wait_state, true, nodes, players);
        if (r.send_update)
            SendUpdate();
        if (r.start)
        {
            CONS_Message("Starting the game with %d players.\n", players);
            game.SV_FinishStartGame();
        }
    }
    else
    {
        r = netwait::Tick(wait_state, false, 0, 0);
        if (r.start)
            game.SetState(GameInfo::GS_LEVEL); // see the file comment
    }
}

void NetWait_Drawer()
{
    D_PageDrawer("TITLEPIC"); // a background that is overwritten every frame (1x d_main.c:803)
    if (modern::Wanted())
    {
        if (!Menu::active)
            modern::DrawWaiting(wait_state.num_netplayer, wait_state.wait_netplayer, game.server);
        return;
    }

    netwait::Text t = netwait::Message(wait_state, game.server, TICRATE);
    M_DrawTextBox(8, 16, t.length * 8 + 8, t.lines * 8 + 8);
    font_t::GetMenuFont()->DrawString(12, 28, t.line1.c_str(), V_SCALE | V_WHITEMAP);
    if (!t.line2.empty())
        font_t::GetMenuFont()->DrawString(12, 36, t.line2.c_str(), V_SCALE | V_WHITEMAP);
}

bool NetWait_Responder(event_t *ev)
{
    if (ev->type != ev_keydown)
        return false;

    int key = ev->data1;
    // the pause key and joystick buttons 2..5 mean "start now" (d_clisrv.c:2866)
    bool pause = (key == KEY_PAUSE) || (key >= KEY_JOY0BUT2 && key <= KEY_JOY0BUT5);
    switch (netwait::HandleKey(wait_state, key, game.server, game.dedicated, pause))
    {
        case netwait::RESP_QUIT:
            game.SV_Reset(false);
            game.netgame = game.multiplayer = false;
            game.StartIntro();
            return true;
        case netwait::RESP_START:
            SendUpdate(); // the server starts at its next tic and tells everybody
            return true;
        default:
            return false;
    }
}

void NetWait_ClientPacket(lnet::BitStream *s)
{
    uint8_t buf[netwait::PACKET_SIZE];
    if (s->getRemainingBits() < sizeof(buf) * 8)
        return;
    s->read(buf, int(sizeof(buf)));

    netwait::State st = wait_state;
    int prand;
    if (!netwait::Decode(buf, sizeof(buf), st, prand))
        return;
    if (wait_state.joiner)
    {
        P_SetRandIndex(prand);
        return; // keeps waiting for the game start, whatever the server's timer says
    }
    wait_state.num_netplayer = st.num_netplayer;
    wait_state.wait_netplayer = st.wait_netplayer;
    wait_state.wait_tics = st.wait_tics;
    P_SetRandIndex(prand); // to sync P_Random (d_clisrv.c:2755)

    // a running level is never taken back to waiting
    if (game.state != GameInfo::GS_WAIT && !game.currentcluster)
        game.SetState(GameInfo::GS_WAIT);
}

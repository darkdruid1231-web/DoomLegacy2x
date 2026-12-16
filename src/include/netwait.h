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
/// \brief Waiting for players before a netgame starts (pure rules, no engine state),
/// after Doom Legacy 1.48.18 legacy_one/trunk/src/d_clisrv.c 2725-2900 and
/// wi_stuff.c 1064-1090.

#ifndef NETWAIT_H
#define NETWAIT_H

#include <stddef.h>
#include <stdint.h>
#include <string>

namespace netwait
{

/// cv_wait_players / cv_wait_timeout limits (m_menu.c: 0..32, 0..244 step 5)
int ClampPlayers(int v);
int ClampTimeout(int v);

/// The waiting state shared by the server and the clients (d_clisrv.c:2728-2731).
struct State
{
    int num_netnodes = 0;   ///< nodes with players (server counts, clients are told)
    int num_netplayer = 0;  ///< players on those nodes
    int wait_netplayer = 0; ///< players to wait for; 0 = wait only for the timeout
    int wait_tics = 0;      ///< tics left; counts down to 1, 0 = no timeout
    int update_cnt = 0;     ///< d_clisrv.c:2829 net_update_cnt
    bool joiner = false;    ///< joined a running level without a savegame (1x CLM_wait_game_start)
};

/// D_WaitPlayer_Setup (d_clisrv.c:2776).  Single player: nothing to wait for.
/// A client waits "indefinitely" (99 players) until the server's updates say otherwise.
State Begin(bool netgame, bool server, int cvar_players, int cvar_timeout, int ticrate);

/// A client that joined a level in progress and got no savegame: it waits for the server's
/// game start (PKT_GAME_START_S2C) and never starts by itself.
State BeginJoinerWait();

/// What one D_WaitPlayer_Ticker call decided.
struct TickResult
{
    bool start = false;       ///< start the game
    bool send_update = false; ///< server: send a PT_NETWAIT now (periodic or final)
};

/// D_WaitPlayer_Ticker (d_clisrv.c:2798).  A server passes the counted nodes and players.
TickResult Tick(State &s, bool server, int nodes, int players);

/// Keys (d_clisrv.c:2870).  The pause key and joystick buttons 2..5 arrive as 'p'.
enum Response
{
    RESP_NONE,
    RESP_QUIT,   ///< 'q' or ESC, never on a dedicated server
    RESP_START,  ///< 's', server only: stop waiting now (state is updated, send an update)
};
Response HandleKey(State &s, int key, bool server, bool dedicated, bool is_pause_key);

/// WI_Draw_wait text (wi_stuff.c:1064): line 1, and for a server line 2.  With no player
/// count to wait for the message is the plain start timer.
struct Text
{
    std::string line1;
    std::string line2; ///< empty unless a server waits for players
    int length;        ///< text box width in characters
    int lines;
};
Text Message(const State &s, bool server, int ticrate);

/// PT_NETWAIT payload (d_clisrv.h netwait_pak_t): num_netplayer, wait_netplayer (bytes),
/// wait_tics (16 bit LE), P_Random index.
constexpr size_t PACKET_SIZE = 5;
size_t Encode(const State &s, int p_rand_index, uint8_t *out, size_t cap);
/// Returns false when the packet is too short.  Clients take only the three wait fields.
bool Decode(const uint8_t *in, size_t len, State &s, int &p_rand_index);

} // namespace netwait

#endif

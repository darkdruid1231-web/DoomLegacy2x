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
/// After 1x d_clisrv.c D_WaitPlayer_*.  The rules are in netwait.h.

#ifndef N_NETWAIT_H
#define N_NETWAIT_H

#include <stdint.h>

class LConnection;
struct event_t;
namespace lnet
{
class BitStream;
}

/// Players in our game, with our own when they are still to come.
int NetWait_Players();

extern struct consvar_t cv_wait_players; ///< players to wait for (1x wait_players, 0..32)
extern struct consvar_t cv_wait_timeout; ///< seconds before starting anyway (1x wait_timeout)

void NetWait_Register();

/// Command line: -server [N], -dedicated (1x d_net.c:1811-1852).
void NetWait_ParseCommandLine();

/// Server: a netgame is about to start.  Returns true if the game must wait (state is
/// GS_WAIT, the caller must not start the level; NetWait_Ticker starts it later).
bool NetWait_Begin();

/// Client joined a running level without a savegame: wait (visibly) for the game start.
void NetWait_BeginJoiner();
/// The server started the game: leave the joiner wait.
void NetWait_EndJoiner();

/// Called every tic while the state is GS_WAIT.
void NetWait_Ticker();

/// Draws the wait message (state GS_WAIT).
void NetWait_Drawer();

/// Keys while waiting (1x D_WaitPlayer_Response).  Returns true if the event was used.
bool NetWait_Responder(event_t *ev);

/// Client: PKT_NETWAIT arrived (stream positioned after the packet type).
void NetWait_ClientPacket(lnet::BitStream *s);

#endif

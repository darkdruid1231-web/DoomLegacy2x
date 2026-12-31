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
/// \brief Netgame wait rules, see netwait.h.

#include "netwait.h"

#include <stdio.h>
#include "safe/cstr.h"

namespace netwait
{

int ClampPlayers(int v)
{
    return v < 0 ? 0 : (v > 32 ? 32 : v);
}

int ClampTimeout(int v)
{
    return v < 0 ? 0 : (v > 244 ? 244 : v);
}

State Begin(bool netgame, bool server, int cvar_players, int cvar_timeout, int ticrate)
{
    State s;
    if (netgame)
    {
        if (server)
        {
            s.wait_netplayer = cvar_players;
            s.wait_tics = cvar_timeout * ticrate;
        }
        else
        {
            s.wait_netplayer = 99; // until the server updates it
            s.wait_tics = 0;
        }
    }
    return s;
}

State BeginJoinerWait()
{
    State s;
    s.joiner = true;
    s.wait_netplayer = 99;
    return s;
}

TickResult Tick(State &s, bool server, int nodes, int players)
{
    TickResult r;
    if (!server && s.joiner)
        return r; // only PKT_GAME_START_S2C ends this wait
    if (server)
    {
        s.num_netnodes = nodes;
        s.num_netplayer = players;

        if (s.wait_tics > 0 || s.wait_netplayer > 0)
        {
            if (s.wait_tics > 1)
                s.wait_tics--; // count down to 1

            if (++s.update_cnt > 4)
            {
                s.update_cnt = 0;
                r.send_update = true;
            }
        }
    }

    // clients and server do the same tests
    if (s.wait_netplayer > 0)
    {
        if (s.num_netplayer < s.wait_netplayer)
        {
            if (s.wait_tics != 1) // timeout at 1
                return r;
        }
    }
    else if (s.wait_tics > 1)
        return r; // waiting for the timeout only

    if (server)
        r.send_update = true; // everybody must be told to stop waiting
    r.start = true;
    return r;
}

Response HandleKey(State &s, int key, bool server, bool dedicated, bool is_pause_key)
{
    if (is_pause_key)
        key = 's';

    switch (key)
    {
        case 'q':
        case 27: // KEY_ESCAPE
            if (!dedicated)
                return RESP_QUIT;
            break;
        case 's':
            if (server)
            {
                s.wait_netplayer = 0;
                s.wait_tics = 0;
                return RESP_START;
            }
            break;
    }
    return RESP_NONE;
}

Text Message(const State &s, bool server, int ticrate)
{
    Text t;
    char buf[96];
    t.lines = 1;
    if (s.joiner)
    {
        // "%s" keeps the format a literal with a conversion; a bare literal
        // with no extra argument is reported as SCX0219 inside the wrapper.
        safe::snprintf(buf, sizeof(buf), "%s", "WAIT GAME START");
        t.length = 18;
        t.lines = 2;
        t.line2 = " q = escape";
    }
    else if (s.wait_netplayer)
    {
        safe::snprintf(buf, sizeof(buf), "WAIT PLAYERS %2d/%2d : NODES %2d : TIMEOUT %4d",
                 s.num_netplayer, s.wait_netplayer, s.num_netnodes, s.wait_tics / ticrate);
        t.length = 38;
        if (server)
        {
            t.lines = 2;
            t.line2 = " s = start now,  q = escape";
        }
    }
    else
    {
        safe::snprintf(buf, sizeof(buf), "START IN %4d", s.wait_tics / ticrate);
        t.length = 18;
    }
    t.line1 = buf;
    return t;
}

size_t Encode(const State &s, int p_rand_index, uint8_t *out, size_t cap)
{
    if (cap < PACKET_SIZE)
        return 0;
    out[0] = uint8_t(s.num_netplayer);
    out[1] = uint8_t(s.wait_netplayer);
    out[2] = uint8_t(s.wait_tics & 0xFF);
    out[3] = uint8_t((s.wait_tics >> 8) & 0xFF);
    out[4] = uint8_t(p_rand_index);
    return PACKET_SIZE;
}

bool Decode(const uint8_t *in, size_t len, State &s, int &p_rand_index)
{
    if (len < PACKET_SIZE)
        return false;
    s.num_netplayer = in[0];
    s.wait_netplayer = in[1];
    s.wait_tics = in[2] | (in[3] << 8);
    p_rand_index = in[4];
    return true;
}

} // namespace netwait

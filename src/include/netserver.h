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
/// \brief Server settings rules (pure), after Doom Legacy 1.48.18 d_clisrv.c 1370-1390,
/// 3620-3630, 4440-4470 and mserv.c 240-250, 498-512: sv_name, sv_public,
/// sv_allownewplayers, sv_maxplayers, masterserver.

#ifndef NETSERVER_H
#define NETSERVER_H

#include <string>

namespace netserver
{

/// d_clisrv.h:468 MAXSERVERNAME: the name in the server info is cut to 31 characters.
constexpr int MAX_SERVER_NAME = 32;
std::string NameForInfo(const std::string &name);

/// sv_maxplayers range (d_clisrv.c:3625), also MAX_PLAYERS
constexpr int MIN_MAXPLAYERS = 1;
constexpr int MAX_MAXPLAYERS = 32;

/// Should a join request be accepted?  d_clisrv.c:4454-4470.  The local node is always
/// accepted.  `players` are those in the game now, `requested` those this node brings.  The
/// whole request is refused when it does not fit: there is no partial accept.
bool CheckJoin(bool allow_new, bool is_local, int players, int requested, int maxplayers,
               std::string &refusal);

/// mserv.c:498: an old default master server host is replaced by the current default.
constexpr const char *DEFAULT_MASTER = "doomlegacy.dyndns.org:28910";
std::string FixMasterServer(const std::string &current);

} // namespace netserver

#endif

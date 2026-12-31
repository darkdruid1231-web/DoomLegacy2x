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
/// \brief See netserver.h.

#include "netserver.h"

#include <stdio.h>
#include "safe/cstr.h"

namespace netserver
{

std::string NameForInfo(const std::string &name)
{
    return name.substr(0, MAX_SERVER_NAME - 1);
}

bool CheckJoin(bool allow_new, bool is_local, int players, int requested, int maxplayers,
               std::string &refusal)
{
    if (is_local)
        return true; // nnode == 0 is self, which is always accepted

    if (!allow_new)
    {
        refusal = "The server is not accepting players\nat this time";
        return false;
    }

    if (players + requested > maxplayers)
    {
        char buf[64];
        safe::snprintf(buf, sizeof(buf), "Maximum players reached (max:%d)", maxplayers);
        refusal = buf;
        return false;
    }
    return true;
}

std::string FixMasterServer(const std::string &current)
{
    if (current.find("doomlegacy.dhs.org") != std::string::npos)
        return DEFAULT_MASTER;
    return current;
}

} // namespace netserver

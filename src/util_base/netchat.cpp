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
/// \brief See netchat.h.

#include "netchat.h"

namespace netchat
{

bool ShouldShow(int from, int to, int viewer, int from_team, int viewer_team)
{
    if (viewer == from)
        return true; // your own message comes back to you
    if (to == 0)
        return true; // everybody
    if (to > 0)
        return to == viewer; // a private message
    return from_team == viewer_team; // to the team of the sender
}

std::string Format(const std::string &from_name, int to, const std::string &text)
{
    const char *tostr = "";
    if (to == 0)
        tostr = " All";
    else if (to < 0)
        tostr = " Team";
    return std::string("\3") + from_name + tostr + ": " + text + "\n";
}

std::string Clean(const std::string &text)
{
    std::string t = text.substr(0, MAX_MESSAGE);
    size_t z = t.find('\0');
    if (z != std::string::npos)
        t.resize(z);
    return t;
}

} // namespace netchat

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
/// \brief Chat message routing and format (pure), after Doom Legacy 1.48.18 hu_stuff.c:349
/// Got_NetXCmd_Saycmd.  Addressing: to == 0 everybody, to > 0 that player, to < 0 the team of
/// player -to.

#ifndef NETCHAT_H
#define NETCHAT_H

#include <string>

namespace netchat
{

/// Longest message that goes over the net (the 1x xcmd buffer is 0 terminated by force).
constexpr int MAX_MESSAGE = 255;

/// Must `viewer` see the message `from` -> `to`?  The sender always sees their own message
/// (hu_stuff.c:377-381).  `from_team` and `viewer_team` are the teams of the two players.
bool ShouldShow(int from, int to, int viewer, int from_team, int viewer_team);

/// The line printed: "\3Name All: text", "\3Name Team: text" or "\3Name: text" (hu_stuff.c:383).
std::string Format(const std::string &from_name, int to, const std::string &text);

/// Cut to MAX_MESSAGE characters; a message from a client is never trusted to be short.
std::string Clean(const std::string &text);

} // namespace netchat

#endif

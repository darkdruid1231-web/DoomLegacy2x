/// \file
/// \brief The `playerinfo` console command's line, after Doom Legacy 1.48.18 d_clisrv.c:3514
/// Command_PlayerInfo.

#ifndef PLAYERINFO_H
#define PLAYERINFO_H

#include <stdio.h>
#include <string>

namespace playerinfo
{

/// "num:%2d  node:%2d  %s", the server's player marked in white (the \2 colour character).
inline std::string Line(bool serverplayer, int num, int node, const std::string &name)
{
    char buf[64];
    snprintf(buf, sizeof(buf), "num:%2d  node:%2d  ", num, node);
    return std::string(serverplayer ? "\2" : "") + buf + name;
}

} // namespace playerinfo

#endif

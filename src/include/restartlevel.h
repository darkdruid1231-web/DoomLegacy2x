/// \file
/// \brief Rules for the `restartlevel` console command, after Doom Legacy 1.48.18
/// d_netcmd.c:806 Command_Restart_f.

#ifndef RESTARTLEVEL_H
#define RESTARTLEVEL_H

namespace restartlevel
{

enum Verdict
{
    OK,           ///< restart the level
    NOT_IN_NET,   ///< "Restartlevel don't work in network" (netgame)
    NOT_IN_LEVEL  ///< "You should be in a level to restart it !"
};

/// 1x checks the netgame first, then the game state.
inline Verdict Check(bool netgame, bool in_level)
{
    if (netgame)
        return NOT_IN_NET;
    return in_level ? OK : NOT_IN_LEVEL;
}

} // namespace restartlevel

#endif

/// \file
/// \brief Rules for the `exitlevel` console command, after Doom Legacy 1.48.18
/// d_netcmd.c:922 Command_ExitLevel_f and g_game.c:2554 G_ExitLevel.

#ifndef EXITLEVEL_H
#define EXITLEVEL_H

namespace exitlevel
{

struct Verdict
{
    bool only_server = false; ///< "Only the server can exit the level"; nothing is sent
    bool warn = false;        ///< "You should be in a level to exit it !" (printed, not fatal)
    bool send = false;        ///< XD_EXITLEVEL goes out
};

/// 1x warns when not in a level or playing a demo, but still sends the command.
inline Verdict Check(bool server, bool in_level, bool demoplayback)
{
    Verdict v;
    if (!server)
    {
        v.only_server = true;
        return v;
    }
    v.warn = !in_level || demoplayback;
    v.send = true;
    return v;
}

/// G_ExitLevel only does something in a level.
inline bool Acts(bool in_level)
{
    return in_level;
}

} // namespace exitlevel

#endif

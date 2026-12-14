/// \file
/// \brief Rules for the `turbo` console command and the allowturbo cvar, after Doom Legacy
/// 1.48.18 g_game.c:1473-1519 (AllowTurbo_OnChange, Command_Turbo_f).

#ifndef TURBO_H
#define TURBO_H

namespace turbo
{

/// Player move speeds in ticcmd units: [0] walking, [1] running.  2x counts ticcmd moves twice
/// as fine as 1x (1x 0x19/0x32 and 0x18/0x28), see g_input.cpp.
const int ORIGINAL_FORWARD[2] = {50, 100};
const int ORIGINAL_SIDE[2] = {48, 80};

/// ticcmd forward/side are signed chars on the wire (netticcmd).
const int MAX_MOVE = 127;

struct Speeds
{
    int forward[2];
    int side[2];
};

/// "turbo <10-255>"
inline int ClampScale(int scale)
{
    return scale < 10 ? 10 : (scale > 255 ? 255 : scale);
}

inline int ScaleOne(int original, int scale)
{
    int v = original * scale / 100;
    return v > MAX_MOVE ? MAX_MOVE : v;
}

/// originalmove * scale / 100 for the four speeds (1x g_game.c:1515), kept in a signed char.
inline Speeds Scaled(int scale)
{
    Speeds s;
    for (int i = 0; i < 2; i++)
    {
        s.forward[i] = ScaleOne(ORIGINAL_FORWARD[i], scale);
        s.side[i] = ScaleOne(ORIGINAL_SIDE[i], scale);
    }
    return s;
}

enum Verdict
{
    OK,
    REFUSED, ///< "This server don't allow turbo"
    USAGE    ///< "turbo <10-255> : set turbo"
};

/// 1x tests allowturbo (in a netgame) before the argument count.
inline Verdict Check(bool allowturbo, bool netgame, int argc)
{
    if (!allowturbo && netgame)
        return REFUSED;
    return argc == 2 ? OK : USAGE;
}

/// AllowTurbo_OnChange: when turbo is forbidden in a netgame, go back to turbo 100.
inline bool ResetOnAllowChange(bool allowturbo, bool netgame)
{
    return !allowturbo && netgame;
}

} // namespace turbo

#endif

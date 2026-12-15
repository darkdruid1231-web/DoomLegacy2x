/// \file
/// \brief Movement variables set by FraggleScript playerproperty() (1x p_user.c extramovefactor,
/// jumpgravity, g_game.h GB_locked). Reset at the end of every level (1x g_game.c:1540).
#ifndef fsmove_h
#define fsmove_h 1

#include "m_fixed.h"

struct FSMove
{
    int extramovefactor = 0;      ///< added to the 1x movefactor (2048 on normal ground)
    bool jump_set = false;        ///< script set a jump speed, else the jumpspeed cvar rules
    fixed_t jumpgravity = 0;      ///< the script's jump speed (1x jumpgravity, default 6)
    bool locked = false;          ///< the primary human player can not use the game controls

    void Reset()
    {
        extramovefactor = 0;
        jump_set = false;
        locked = false;
    }
};

inline FSMove &fsmove()
{
    static FSMove s;
    return s;
}

#endif

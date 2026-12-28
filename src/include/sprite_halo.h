/// \file
/// \brief Which built-in sprite lights also draw a halo (corona).

#ifndef sprite_halo_h
#define sprite_halo_h 1

#include "info.h"

/// For the flying and exploding sprites.  1.48.18 p_lights.c sprite_light[]: only the rocket kinds
/// have SPLGT_corona; fireballs, plasma, the BFG ball and every explosion just light what is around
/// them (r_things.c swaps in LT_ROCKETEXP for the rocket and fireball explosion states).
inline bool SpriteHasHalo(spritenum_t sprite, bool exploding)
{
    if (exploding)
        return false;
    return sprite == SPR_MISL || sprite == SPR_FX02 || sprite == SPR_FX04 || sprite == SPR_FX08;
}

#endif

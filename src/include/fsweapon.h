// FraggleScript weapon numbers.
// Scripts in existing WADs use 1x's numbering (1x d_items.h:217-236), which differs from
// 2x's weapontype_t order, so playerweapon/playerselwep translate at the boundary.
#ifndef FSWEAPON_H
#define FSWEAPON_H

namespace fsweapon
{

/// 1x NUM_WEAPONS: the highest script weapon number is 8 for both Doom and Heretic.
const int NUM = 9;

/// Engine weapontype_t of the first Heretic weapon (wp_staff).
const int HERETIC_BASE = 9;

// script number -> engine offset inside its game's weapon block
// Doom: 1x fist pistol shotgun chaingun missile plasma bfg chainsaw supershotgun
static const int doom_to_engine[NUM] = {0, 2, 3, 5, 6, 7, 8, 1, 4};
// Heretic: 1x staff goldwand crossbow blaster skullrod phoenixrod mace gauntlets beak
static const int heretic_to_engine[NUM] = {0, 2, 3, 4, 6, 5, 7, 1, 8};

/// Script weapon number -> engine weapontype_t, or -1 when out of range.
inline int ToEngine(int fs, bool heretic)
{
    if (fs < 0 || fs >= NUM)
        return -1;
    return heretic ? HERETIC_BASE + heretic_to_engine[fs] : doom_to_engine[fs];
}

/// Engine weapontype_t -> script weapon number, or -1 when the script has no number for it.
inline int ToScript(int engine, bool heretic)
{
    for (int fs = 0; fs < NUM; fs++)
        if (ToEngine(fs, heretic) == engine)
            return fs;
    return -1;
}

} // namespace fsweapon

#endif

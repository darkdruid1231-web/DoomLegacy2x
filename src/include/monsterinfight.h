// Monster infight settings: 1x p_enemy.c:205-232, 521-596 (CV_monster_OnChange) and p_local.h:460-478.
// The "monsterbehavior" cvar picks a monster_infight value; a DeHackEd "Monsters" setting may supply
// one too, unless the cvar value is a forced one.
#ifndef MONSTERINFIGHT_H
#define MONSTERINFIGHT_H

namespace monsterinfight
{

/// Values are the same as in Boom demos (1x infight_e), so do not change them.
enum Infight
{
    INFT_none = 0,
    INFT_infight = 1,
    INFT_full_infight = INFT_infight + 4, ///< infight, with missiles too
    INFT_coop = 16,                       ///< monsters do not damage each other
    INFT_force = 0x80                     ///< transient flag: the cvar wins over DeHackEd
};

/// "monsterbehavior" cvar values (saved in demos, do not renumber).
enum Behavior
{
    MB_NORMAL = 0,
    MB_COOP = 1,
    MB_INFIGHT = 2,
    MB_FORCE_COOP = 3,
    MB_FORCE_INFIGHT = 4,
    MB_FORCE_NO_INFIGHT = 5,
    MB_FULL_INFIGHT = 6,
    MB_FORCE_FULL_INFIGHT = 7,
    MB_NO_INFIGHT = 8,
    MB_COUNT = 9
};

/// 1x monbehav_to_infight[] (p_enemy.c:211-223).  Out of range values act as Normal.
inline int FromBehavior(int behavior)
{
    switch (behavior)
    {
        case MB_COOP: return INFT_coop;
        case MB_FORCE_COOP: return INFT_coop | INFT_force;
        case MB_FORCE_INFIGHT: return INFT_infight | INFT_force;
        case MB_FORCE_NO_INFIGHT: return INFT_none | INFT_force;
        case MB_FULL_INFIGHT: return INFT_full_infight;
        case MB_FORCE_FULL_INFIGHT: return INFT_full_infight | INFT_force;
        case MB_NO_INFIGHT: return INFT_none;
        case MB_NORMAL:
        case MB_INFIGHT:
        default: return INFT_infight;
    }
}

/// 1x CV_monster_OnChange (p_enemy.c:588-595): the cvar has precedence when it is forced or when no
/// DeHackEd value was set (INFT_none).  The transient force bit is dropped.
inline int Resolve(int behavior, int deh)
{
    int mbif = FromBehavior(behavior);
    int r = ((mbif & INFT_force) || deh == INFT_none) ? mbif : deh;
    return r & ~INFT_force;
}

/// 1x MONSTER_INFIGHTING: any infighting (plain or full).
inline bool Infighting(int monster_infight)
{
    return (unsigned char)(monster_infight - INFT_infight) < (unsigned char)(INFT_coop - INFT_infight);
}

/// 1x p_map.c:1007: a missile of the same species explodes without damage unless full infight.
inline bool SameSpeciesMissileBlocked(int monster_infight, bool victim_is_player)
{
    return !victim_is_player && monster_infight != INFT_full_infight;
}

/// 1x p_map.c:1013, 1424, 3181, 3511: coop monsters do not damage other monsters.  \p source_is_player:
/// the attacker is a player, \p victim_is_player likewise.
inline bool CoopProtects(int monster_infight, bool source_is_player, bool victim_is_player)
{
    return monster_infight == INFT_coop && !source_is_player && !victim_is_player;
}

} // namespace monsterinfight

#endif

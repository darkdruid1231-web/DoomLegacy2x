// Pure rules of 1x A_Bosstype_Death (p_enemy.c:5992-6267, without UMAPINFO): which death of a
// boss-type monster ends the map or triggers a tagged sector action in the Doom games.
#ifndef bossdeath_h
#define bossdeath_h

namespace bossdeath
{

/// The MBF21 boss flags of 1x (MF3_MAP07_BOSS1 etc.), as set in mobjinfo flags3.
enum Flags3
{
    MAP07_BOSS1 = 0x100,
    MAP07_BOSS2 = 0x200,
    E1M8_BOSS = 0x400,
    E2M8_BOSS = 0x800,
    E3M8_BOSS = 0x1000,
    E4M6_BOSS = 0x2000,
    E4M8_BOSS = 0x4000,
};

enum Kind
{
    OTHER,
    FATSO, ///< MT_FATSO, Mancubus (the effect depends on the type, not the flag)
    BABY,  ///< MT_BABY, Arachnotron
    KEEN,  ///< MT_KEEN, A_KeenDie always uses this
};

enum Action
{
    NONE,
    LOWER_FLOOR_666,  ///< EV_DoFloor lowerFloorToLowest on tag 666
    RAISE_FLOOR_667,  ///< EV_DoFloor raiseToTexture on tag 667
    OPEN_DOOR_666,    ///< EV_DoDoor open on tag 666
    BLAZE_DOOR_666,   ///< EV_DoDoor blazeOpen on tag 666
    EXIT_LEVEL,
};

/// \param commercial Doom 2 (GM_doom2_commercial)
/// \param old_rules  shareware or registered Doom (not Ultimate Doom)
/// \param flags3     flags3 of the dying monster
/// \param kind       what the monster type is for the effect (KEEN for A_KeenDie)
inline Action Decide(bool commercial, bool old_rules, int episode, int map, unsigned flags3,
                     Kind kind)
{
    if (commercial)
    {
        // p_enemy.c:5995: MAP07 bosses by flag, Keen on any map
        if (!(((map == 7) && (flags3 & (MAP07_BOSS1 | MAP07_BOSS2))) || kind == KEEN))
            return NONE;
    }
    else if (old_rules && episode < 4)
    {
        // p_enemy.c:6030: behaviour before Ultimate Doom
        if (map != 8)
            return NONE;
        if (episode != 1 && (flags3 & E1M8_BOSS))
            return NONE;
    }
    else
    {
        switch (episode)
        {
            case 1:
                if (map != 8 || !(flags3 & E1M8_BOSS))
                    return NONE;
                break;
            case 2:
                if (map != 8 || !(flags3 & E2M8_BOSS))
                    return NONE;
                break;
            case 3:
                if (map != 8 || !(flags3 & E3M8_BOSS))
                    return NONE;
                break;
            case 4:
                if (map == 6)
                {
                    if (!(flags3 & E4M6_BOSS))
                        return NONE;
                }
                else if (map == 8)
                {
                    if (!(flags3 & E4M8_BOSS))
                        return NONE;
                }
                else
                    return NONE;
                break;
            default:
                if (map != 8)
                    return NONE;
                break;
        }
    }

    // victory, p_enemy.c:6163
    if (commercial)
    {
        if (kind == FATSO)
            return map == 7 ? LOWER_FLOOR_666 : NONE;
        if (kind == BABY)
            return map == 7 ? RAISE_FLOOR_667 : NONE;
        if (kind == KEEN)
            return OPEN_DOOR_666;
    }
    else
    {
        if (episode == 1)
            return LOWER_FLOOR_666;
        if (episode == 4)
        {
            if (map == 6)
                return BLAZE_DOOR_666;
            if (map == 8)
                return LOWER_FLOOR_666;
        }
    }
    return EXIT_LEVEL;
}

/// p_enemy.c:6118: another boss of the same type counts as dead only when it is a corpse that
/// has reached the last state of its death sequence.
inline bool OtherBossStillAlive(int health, bool corpse, bool in_final_state)
{
    return health > 0 || !corpse || !in_final_state;
}

} // namespace bossdeath

#endif

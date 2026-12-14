// Pure rules of the MBF chase direction logic of 1x (p_enemy.c: P_NewChaseDir 1914-2018,
// P_AvoidDropoff 1651-1706, P_SmartMove 1536-1604).  Distances are 16.16 fixed point integers.
#ifndef monsterai_h
#define monsterai_h

namespace monsterai
{

const int FRACUNIT = 0x10000;
const int MELEERANGE = 64 * FRACUNIT;

/// 1x p_enemy.c:1945: a friend keeps its distance from a friendly target (not on a lift, not under a
/// crusher) so that it does not get in the way.
inline bool KeepsDistanceFromFriend(bool both_friend, int dist, int distfriend, bool target_on_lift,
                                    bool actor_under_damage)
{
    return both_friend && dist < distfriend && !target_on_lift && !actor_under_damage;
}

/// Inputs of the backing away rule, 1x p_enemy.c:1972.
struct BackingInput
{
    bool backing_on;         ///< cv_mbf_monster_backing
    bool actor_has_missile;  ///< the monster has a missile attack
    bool actor_is_skull;     ///< MT_SKULL (lost soul)
    bool target_has_missile; ///< the target has a missile attack
    int dist;                ///< distance to the target
    int target_melee_range;  ///< the target's melee range (MBF21 info->melee_range, else MELEERANGE)
    bool target_is_player;
    bool weapon_flees;       ///< the player's readied weapon has WPF_FLEE_MELEE (fist, chainsaw)
};

/// A monster with a missile attack backs away from a live enemy that has no missile attack and is
/// close, or from a player that holds a melee weapon.
inline bool BacksAway(const BackingInput &i)
{
    if (!i.backing_on || !i.actor_has_missile || i.actor_is_skull)
        return false;
    if (!i.target_has_missile && i.dist < i.target_melee_range * 2)
        return true;
    return i.target_is_player && i.dist < i.target_melee_range * 3 && i.weapon_flees;
}

/// 1x p_enemy.c:2003: how long (tics) the monster backs away, P_Random() & 15.
inline int StrafeCount(int random)
{
    return random & 0x0F;
}

/// 1x p_enemy.c:2013: while strafing, the old Doom movecount logic uses strafecount instead.
inline int MoveCountWhileStrafing(int movecount, int strafecount)
{
    return strafecount ? strafecount : movecount;
}

/// 1x p_enemy.c:1938: dropoff avoidance applies to a monster standing on a floor above its dropoff.
inline bool WantsDropoffAvoidance(bool dropoff_on, int floorz, int dropoffz, int z, bool ignores_dropoff)
{
    return dropoff_on && floorz - dropoffz > 24 * FRACUNIT && z <= floorz && !ignores_dropoff;
}

/// 1x p_enemy.c:1680: which side of a line is a drop. Returns +1 front side drop, -1 back side drop, 0 none.
/// \p z is the floor the monster stands on.
inline int DropSide(int front_floor, int back_floor, int z)
{
    if (back_floor == z && front_floor < z - 24 * FRACUNIT)
        return 1;
    if (front_floor == z && back_floor < z - 24 * FRACUNIT)
        return -1;
    return 0;
}

/// 1x p_enemy.c:1496: reduced momentum when the last move sensed a dropoff (friction 0x6000).
const int FRICTION_DROPOFF = 0x6000;

/// 1x p_enemy.c:1869 backpedal speed constant of the stuck-at-ledge push.
const int BACKPEDAL_CONSTANT = 0x87BB;

/// 1x p_enemy.c:2153: a monster with MFE_IGNOREPLAYER does not look for players at all.
inline bool LooksForPlayers(bool ignore_player)
{
    return !ignore_player;
}

/// 1x p_enemy.c:2231 (Heretic/Hexen only): an invisible (MF_SHADOW) player who is farther than
/// two melee ranges and slower than 5 units per tic is "sneaking" and cannot be detected.
/// \p meleerange is MELEERANGE in fixed point; distance and speed are fixed point too.
inline bool ShadowPlayerSneaking(int xydist, int speed, int meleerange)
{
    return xydist > 2 * meleerange && speed < 5 * FRACUNIT;
}

/// 1x p_enemy.c:2238: otherwise the player is only noticed when the roll is 225 or more.
inline bool ShadowPlayerUnnoticed(int roll)
{
    return roll < 225;
}

/// 1x p_enemy.c:2231: the shadow tests exist only in Heretic and Hexen.
inline bool ShadowTestsApply(bool heretic_or_hexen, bool player_has_shadow)
{
    return heretic_or_hexen && player_has_shadow;
}

/// 1x p_inter.c:3568: in Heretic and Hexen a boss as attacker never makes its victim angry.
inline bool HereticHexenBossNeverAngers(bool heretic_or_hexen, bool source_is_boss)
{
    return heretic_or_hexen && source_is_boss;
}

/// 1x p_inter.c:3585: Hexen creatures that never retaliate against particular attackers: bishops
/// and minotaurs against anyone, centaurs and their leaders against each other.
inline bool HexenNeverRetaliates(bool hexen, bool target_bishop, bool target_minotaur,
                                 bool centaur_hit_by_leader, bool leader_hit_by_centaur)
{
    return hexen && (target_bishop || target_minotaur || centaur_hit_by_leader ||
                     leader_hit_by_centaur);
}

/// Result of the slow_react delay at A_Look "seeyou" (1x p_enemy.c:2553-2572).
struct SlowReact
{
    bool delay;           ///< true: stay in the look state this tic
    unsigned reactiontime; ///< new reactiontime
};

/// 1x ENABLE_SLOW_REACT.  \p level is cv_slow_react (0..15), \p roll a P_Random() byte.
/// The first sighting adds a random delay to reactiontime; later calls count it down.
inline SlowReact SlowReactDelay(int level, unsigned reactiontime, unsigned info_reactiontime,
                                int roll)
{
    SlowReact r = {false, reactiontime};
    if (!level)
        return r;
    if (reactiontime <= info_reactiontime)
    {
        unsigned srt = level * 5; // 5/16 sec each unit, approx.
        r.reactiontime += (srt + ((roll * srt * 3) >> 8)) >> 4;
        r.delay = true;
        return r;
    }
    r.reactiontime = reactiontime - 1;
    r.delay = r.reactiontime > info_reactiontime;
    return r;
}

} // namespace monsterai

#endif

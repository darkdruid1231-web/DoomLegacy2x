/// \file
/// \brief Vanilla Hexen rules that are pure arithmetic, so they can be unit tested.

#ifndef HEXEN_RULES_H
#define HEXEN_RULES_H

namespace hexen
{

/// Vanilla P_FallingDamage (p_inter.c): damage to a player landing at the given downward speed (16.16).
inline int FallingDamage(int speed, int health)
{
    if (speed >= 63 * 65536)
        return 10000; // automatic death

    const long long dist = (static_cast<long long>(speed) * (16 * 65536 / 23)) >> 16;
    const int damage = static_cast<int>((((dist * dist) >> 16) / 10) >> 16) - 24;

    // no-death threshold
    if (speed < 39 * 65536 && damage > health && health != 1)
        return health - 1;

    return damage;
}

/// Vanilla netgame && !deathmatch && thing->player: the aim and the Wraithverge leave fellow players alone.
inline bool CoopSparesPlayer(bool multiplayer, bool deathmatch, bool target_is_player)
{
    return multiplayer && !deathmatch && target_is_player;
}

/// Vanilla P_DamageMobj: whether a killing hit burns a player. \p health_after is what the hit left.
inline bool FlameDeath(bool fire, int health_after, int damage)
{
    return fire && health_after > -50 && damage > 25;
}

enum class WeaponPickup
{
    Refuse,   ///< stays on the floor
    ManaOnly, ///< taken for its mana
    Take
};

/// Vanilla TryPickupWeapon: what a player does with a class weapon.
inline WeaponPickup ClassWeaponPickup(bool own_class, bool multiplayer, bool deathmatch)
{
    if (own_class)
        return WeaponPickup::Take;
    return (multiplayer && !deathmatch) ? WeaponPickup::Refuse : WeaponPickup::ManaOnly;
}

/// Vanilla EV_StartFloorWaggle: the per-tic step of the waggle scale (16.16), from the special's height byte.
inline int WaggleScaleDelta(int target_scale, int height)
{
    return target_scale / (35 + ((3 * 35) * height) / 255);
}

/// Vanilla T_FloorWaggle: FixedMul(FloatBobOffsets[i], scale), all 16.16.
inline int WaggleOffset(int bob, int scale)
{
    return static_cast<int>((static_cast<long long>(bob) * scale) >> 16);
}

/// Vanilla PIT_CheckThing: does the mover pass over or under the thing? Only an MF2_PASSMOBJ mover (never over an
/// item) and a missile have a height test; anything else is blocked at any height.
template <typename T>
inline bool PassesThing(bool passmobj, bool missile, bool thing_special, T feet, T top, T thing_feet, T thing_top)
{
    if (passmobj && !thing_special && (feet >= thing_top || top < thing_feet))
        return true;
    return missile && (feet > thing_top || top < thing_feet);
}

/// Is a thing type blocked by other things at any height? Vanilla Hexen lets only its MF2_PASSMOBJ types pass over
/// or under; that limit is kept for the original games' demos. Otherwise 2.x's own thing table decides.
inline bool TypeBlocksAtAnyHeight(bool vanilla_demo, bool vanilla_passmobj, bool table_blocks)
{
    return vanilla_demo ? !vanilla_passmobj : table_blocks;
}

/// Vanilla TryPickupWeaponPiece: the piece bits (1, 2, 4) that picking up piece 0, 1 or 2 counts as. In a
/// cooperative netgame the piece stays for the others and pieceValueTrans gives the higher ones with it.
inline int PiecesGained(int piece, bool coop)
{
    const int own = 1 << piece;
    return coop ? 7 & ~(own - 1) : own;
}

/// Is the fourth weapon complete?
inline bool WeaponBuilt(int pieces)
{
    return (pieces & 7) == 7;
}

} // namespace hexen

#endif

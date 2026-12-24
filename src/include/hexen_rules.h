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

} // namespace hexen

#endif

// Voodoo doll rules.  1x p_fab.c:70-87 (instadeath, voodoo_mode), p_map.c:255-300 (voodoo
// telefrag), p_inter.c:1027 and 2778 (touch and damage of a doll).
#ifndef voodoo_h
#define voodoo_h 1

namespace voodoo
{

/// 1x voodoo_mode_e.
enum Mode
{
    VANILLA = 0,
    MULTISPAWN = 1,
    TARGET = 2,
    AUTO = 3
};

/// Modes at or above Target redirect the doll's effects to a real player.
inline bool Retargets(int mode)
{
    return mode >= TARGET;
}

/// 1x p_map.c:283: what a doll telefragged by another doll does.
struct Telefrag
{
    int damage; ///< damage to deal
    int stun;   ///< reactiontime the victim gets, 0 for none
};

/// \p instadeath is the cvar: 0 Die, 1 Damage, 2 Zap.
inline Telefrag TelefragEffect(int instadeath, bool deathmatch)
{
    Telefrag t = {10000, 0}; // fatal
    switch (instadeath)
    {
        case 1:
            t.damage = 20;
            t.stun = 36;
            break;
        case 2:
            t.damage = 5;
            t.stun = 72;
            break;
        default:
            // block damage in deathmatch, it would always kill player 1
            if (deathmatch)
                t.damage = 0;
    }
    return t;
}

/// Who a doll's damage goes to, 1x p_inter.c:2778.
enum Route
{
    TO_VICTIM,        ///< the player the doll belongs to
    TO_SOURCE_PLAYER, ///< the real player that caused the damage
    TO_LAST_TRIGGER   ///< the last player that tripped a switch or line
};

inline Route DamageRoute(int mode, bool source_is_real_player, bool have_last_trigger)
{
    if (!Retargets(mode))
        return TO_VICTIM;
    if (source_is_real_player)
        return TO_SOURCE_PLAYER;
    return have_last_trigger ? TO_LAST_TRIGGER : TO_VICTIM;
}

} // namespace voodoo

#endif

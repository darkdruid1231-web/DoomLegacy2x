// Pure rules of the monster friction / momentum of 1x (p_enemy.c: friction_table 534, cv_monsterfriction
// 242, P_MoveActor 1262-1380).  Fixed point values are 16.16 integers.
#ifndef monsterfriction_h
#define monsterfriction_h

namespace monsterfriction
{

/// 1x friction_table + CV_monster_OnChange (p_enemy.c:534,552-583).
struct Mode
{
    bool friction;    ///< EN_monster_friction: walking monsters use the friction model
    bool momentum;    ///< EN_monster_momentum: slow down at dropoffs
    bool enemyfactor; ///< EN_mbf_enemyfactor: MBF style (all into speed, ice into momentum)
};

/// cv_monsterfriction: 0 None, 1 MBF, 2 Momentum (default), 3 Heretic, 20 Normal.
/// A value above 3 follows the friction model: \p mbf_model is "friction_model is MBF or PrBoom".
inline Mode ModeFor(int cv, bool mbf_model)
{
    Mode m = {false, false, false};
    switch (cv)
    {
        case 1:
            m.friction = true;
            m.enemyfactor = true;
            break;
        case 2:
            m.friction = true;
            m.momentum = true;
            break;
        case 0:
        case 3:
            break;
        default:
            m.enemyfactor = mbf_model;
            m.friction = m.enemyfactor;
            break;
    }
    return m;
}

struct Step
{
    int speed;         ///< map units to move this step (1x speed)
    int addx, addy;    ///< fixed point momentum to add
};

/// The speed and the momentum of one walking step, 1x p_enemy.c:1262-1380.
/// \p dirx, \p diry: the 1x xspeed/yspeed of the move direction (fixed point);
/// \p friction, \p movefactor: sector values (normal 0.90625 and 1.0; 1x movefactor/ORIG_FRICTION_FACTOR);
/// \p standstill: momx == 0 && momy == 0; \p ice_ok: P_CheckPosition succeeded for the full step.
inline Step Walk(const Mode &m, int speed, int dirx, int diry, float friction, float movefactor,
                 bool standstill, bool ice_ok)
{
    const float normal = 0.90625f; // FRICTION_NORM 0xE800
    Step r = {speed, 0, 0};

    int dx = speed * dirx;
    int dy = speed * diry;
    float momf = m.enemyfactor ? 0.0f : 0.046875f; // 3/64: R=0.5 of the speed goes to momentum
    float mdiffm = 1.0f;

    if (friction < normal)
    {   // mud
        mdiffm = m.enemyfactor ? 0.5f : 0.64f;
    }
    else if (friction > normal)
    {   // ice
        if (ice_ok)
        {
            if (m.enemyfactor)
            {
                speed = 0;
                momf = 0.25f;
            }
            else
                mdiffm = 0.62f;
        }
        else
            momf = 0.0f; // otherwise they get stuck at walls
    }

    float ratio = (movefactor - 1.0f) * mdiffm + 1.0f;
    speed = int(speed * ratio);

    if (momf > 0.0f)
    {
        if (!standstill)
            speed /= 2; // half of the speed goes to the momentum
        momf *= ratio;
        r.addx = int(dx * momf);
        r.addy = int(dy * momf);
    }
    else if (speed == 0)
        speed = 1;

    r.speed = speed;
    return r;
}

/// 1x p_enemy.c:1458-1475, a monster that activated a line while walking: with cv_doorstuck 1 (MBF) or
/// 2 (Boom) a random number decides whether the move counts as good (a little randomness to get unstuck
/// from a door frame).  The random number is only drawn when this returns true.
inline bool DoorStuckRolls(int cv_doorstuck, bool good)
{
    return good && cv_doorstuck > 0;
}

/// The result of the roll: MBF (1) `(rnd >= 230) ^ hit_block`, Boom (2) `rnd & 3` (25% fail).
inline bool DoorStuckGood(int cv_doorstuck, unsigned char rnd, bool hit_block)
{
    if (cv_doorstuck == 1)
        return (rnd >= 230) != hit_block;
    return (rnd & 3) != 0;
}

} // namespace monsterfriction

#endif

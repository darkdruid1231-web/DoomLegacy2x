// Pure rules of the MBF torque simulation of 1x (p_map.c: PIT_ApplyTorque 2468-2550).  All
// coordinates are 16.16 fixed point integers.  "Torque" pushes an object whose centre of mass is
// above ground but over the lower side of a two-sided line off that ledge.
#ifndef torque_h
#define torque_h

#include <stdint.h>
#include <stdlib.h>
#include <algorithm>

namespace torque
{

const int FRACBITS = 16;
const int TIPSHIFT = 6;       ///< 1x p_mobj.h TIPSHIFT
const int MAX_TIPCOUNT = 22;  ///< 1x p_mobj.h MAX_TIPCOUNT
const int DBITS = 5;          ///< FRACBITS - SLOPEBITS
const unsigned ANG90 = 0x40000000u;

inline int Mul(int a, int b)
{
    return int((int64_t(a) * int64_t(b)) >> FRACBITS);
}

/// 1x FixedDiv: saturates when the quotient would overflow.
inline int Div(int a, int b)
{
    if ((abs(a) >> 14) >= abs(b))
        return ((a ^ b) < 0) ? INT32_MIN : INT32_MAX;
    return int(double(a) / double(b) * 65536.0);
}

struct Input
{
    int ldx, ldy;           ///< line delta
    int v1x, v1y;           ///< line start
    int mox, moy, moz;      ///< the object's position
    int front_floor, back_floor;
    int tipcount;
};

struct Result
{
    bool applies;  ///< the object straddles a pivot line over a dropoff
    int dmomx, dmomy; ///< added to the momentum
    int tipcount;  ///< the tipcount after this line
};

/// \param sine_of_tan  maps a slope index (FixedDiv(y,x) >> DBITS) to the 1x
///        finesine[(tantoangle[index] + ANG90) >> ANGLETOFINESHIFT] table value.
template <class SineOfTan>
Result Apply(const Input &in, SineOfTan sine_of_tan)
{
    Result r = {false, 0, 0, in.tipcount};

    // lever arm (whole map units, as 1x does)
    int dist = (in.ldx >> 16) * (in.moy >> 16) - (in.ldy >> 16) * (in.mox >> 16) -
               (in.ldx >> 16) * (in.v1y >> 16) + (in.ldy >> 16) * (in.v1x >> 16);

    // dropoff direction
    const bool drop = (dist < 0) ? (in.front_floor < in.moz && in.back_floor >= in.moz)
                                 : (in.back_floor < in.moz && in.front_floor >= in.moz);
    if (!drop)
        return r;

    int x = abs(in.ldx), y = abs(in.ldy);
    if (y > x)
        std::swap(x, y);

    y = sine_of_tan(Div(y, x) >> DBITS);

    // momentum is proportional to the distance to the pivot, scaled by 2^(TIPSHIFT - tipcount)
    const int tipping = TIPSHIFT - r.tipcount;
    y = (tipping >= 0) ? (y << tipping) : (y >> -tipping);

    dist = Div(Mul(dist, y), x);

    // momentum away from the pivot line
    x = Mul(in.ldy, dist);
    y = Mul(in.ldx, dist);

    // avoid moving too fast all of a sudden ("overdrive")
    dist = Mul(x, x) + Mul(y, y);
    while (dist > (4 << FRACBITS) && r.tipcount < MAX_TIPCOUNT)
    {
        ++r.tipcount;
        x >>= 1;
        y >>= 1;
        dist >>= 1;
    }

    r.applies = true;
    r.dmomx = -x;
    r.dmomy = y;
    return r;
}

} // namespace torque

#endif

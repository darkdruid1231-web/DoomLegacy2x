/// \file
/// \brief The arithmetic of drawing between two tics: 16.16 coordinates and binary angles.
/// Plain integers, so that it can be tested without the engine.

#ifndef interp_math_h
#define interp_math_h

#include <cstdint>

namespace interp
{
/// further than this in one tic (map units, 16.16) is a teleport, not a movement
const int32_t JUMP = 128 << 16;

/// `frac` (16.16, 0 to 1) of the way from `from` to `to`
inline int32_t Coord(int32_t from, int32_t to, int32_t frac)
{
    const int64_t d = int64_t(to) - from;
    if (d > JUMP || d < -JUMP)
        return to;
    return int32_t(from + ((d * frac) >> 16));
}

/// the same for angles, the short way round
inline uint32_t Angle(uint32_t from, uint32_t to, int32_t frac)
{
    return from + uint32_t((int64_t(int32_t(to - from)) * frac) >> 16);
}
} // namespace interp

#endif

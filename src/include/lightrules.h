// Pure rules of the timed sector lights, as 1x (Doom Legacy 1.48.18 p_lights.c) has them.
#ifndef lightrules_h
#define lightrules_h

namespace lightrules
{

/// One tic of the count down.  1x T_LightFlash/T_FireFlicker/T_StrobeFlash (p_lights.c:60,113,171)
/// do `if (--count) return;`: a count of N acts on the Nth tic.  A count of 0 means a light without
/// a timer (glow, fade), which acts every tic.  Returns true when the light acts this tic.
template <class T> inline bool Due(T &count)
{
    if (count > 0 && --count > 0)
        return false;
    return true;
}

/// New count after a flash.  1x p_lights.c:121,127: `(P_Random() & time) + 1`, with mintime 7 and
/// maxtime 64 for the Doom flash (p_lights.c:153).
inline int FlashCount(unsigned char random, int time)
{
    return (random & time) + 1;
}

/// 1x T_FireFlicker, p_lights.c:67-72.  Note that 1x compares the CURRENT light level (as vanilla
/// Doom does) with the minimum, and subtracts from the maximum.
inline int FireFlickerLevel(int lightlevel, int maxlight, int minlight, unsigned char random)
{
    int amount = (random & 3) * 16;
    if (lightlevel - amount < minlight)
        return minlight;
    return maxlight - amount;
}

} // namespace lightrules

#endif

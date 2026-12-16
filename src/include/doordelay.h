// Door and platform delay control.  1x p_fab.c:49-68 (DOORDELAY_CONTROL), p_doors.c:72.
#ifndef doordelay_h
#define doordelay_h 1

namespace doordelay
{

/// 1x doordelay_table: ticks per "second" for the cvar values 0..5 (35 is normal).
const int TABLE[6] = {32, 35, 42, 56, 70, 105};

const int NORMAL = 35;

/// 1x DoorDelay_OnChange: cvar value to ticks per second.  Out of range gives normal.
inline int TicksPerSec(int cvar_value)
{
    return (cvar_value >= 0 && cvar_value < 6) ? TABLE[cvar_value] : NORMAL;
}

/// 1x p_doors.c:213: a wait given in tics, scaled by the current ticks per second.
inline int Scale(int tics, int ticks_per_sec)
{
    return (tics * ticks_per_sec) / NORMAL;
}

/// 1x g_game.c:4495 demo header: a stored value under 20 means "not set", use normal.
inline int FromDemo(int stored)
{
    return stored < 20 ? NORMAL : stored;
}

} // namespace doordelay

#endif

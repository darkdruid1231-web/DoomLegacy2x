// Tired run and drowning rules.  1x p_user.c:403-424 and 1189-1214 (ENABLE_TIRED_RUN),
// r_main.c:1356.
#ifndef tiredrun_h
#define tiredrun_h 1

namespace tiredrun
{

const int TICS = 35;
const int THRESHOLD = TICS * 4;

/// Movement factor in 1/1024 for the tired value.  \p level is the cvar tiredrun (1..4).
inline int Factor(int tired, int level)
{
    if (tired <= THRESHOLD)
        return 1024;
    int tf = 1024 - ((tired - THRESHOLD) >> 1) * level;
    return tf < 2 ? 2 : tf;
}

/// Tired value reached by moving with the 1x command values (50 is a full run).
inline int Add(int tired, int forward1x, int side1x)
{
    if (tired < THRESHOLD + TICS * 45)
        tired += ((forward1x < 0 ? -forward1x : forward1x) + (side1x < 0 ? -side1x : side1x)) / 24;
    return tired;
}

/// Next drown value, 1x p_user.c:1189.  \p tired is changed through the pointer.
inline int DrownStep(int drown, bool drowning, int *tired)
{
    if (drowning)
    {
        if (drown > TICS * 55 && *tired < 550)
            *tired += 2;
        if (drown < TICS * 300)
            drown++;
    }
    else if (drown)
        drown -= (drown > TICS * 60) ? 7 : 1;
    return drown;
}

/// Amount the extra light is lowered when drowning, 1x r_main.c:1356.
inline int DrownDarkness(int drown)
{
    if (drown <= TICS * 45)
        return 0;
    int d = (drown - TICS * 45) / (TICS * 7);
    if (drown > TICS * 90)
        d += (drown - TICS * 90) / (TICS / 2);
    return d;
}

} // namespace tiredrun

#endif

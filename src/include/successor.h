/// \file
/// \brief Host migration: which player takes over (docs/NETPLAY.md).

#ifndef successor_h
#define successor_h

#include <vector>

namespace successor
{

/// A player who could take over: in the game and able to host.
struct Candidate
{
    int number;     ///< player number
    unsigned ping;  ///< round trip to the present host, ms
    bool preferred; ///< named by sv_nexthost
    unsigned unreached; ///< other players who could not reach this one
};

/// Pings closer than this count as the same, so that their jitter does not move the choice about.
static const unsigned PING_MARGIN = 30;

/// Only those whom the fewest cannot reach are considered.  Of them
/// the preferred one if there is one.  Else `current` as long as nobody's ping is better by the
/// margin, else the lowest number among the best pings.  -1 if there is nobody.
/// `current` is -1 to choose afresh.
inline int Choose(const std::vector<Candidate> &c, int current)
{
    unsigned best = ~0u, unreached = ~0u;
    for (const Candidate &p : c)
        if (p.unreached < unreached)
            unreached = p.unreached;
    for (const Candidate &p : c)
    {
        if (p.unreached > unreached)
            continue;
        if (p.preferred)
            return p.number;
        if (p.ping < best)
            best = p.ping;
    }
    int lowest = -1;
    for (const Candidate &p : c)
    {
        if (p.unreached > unreached || p.ping >= best + PING_MARGIN)
            continue;
        if (p.number == current)
            return current;
        if (lowest < 0 || p.number < lowest)
            lowest = p.number;
    }
    return lowest;
}

} // namespace successor

#endif

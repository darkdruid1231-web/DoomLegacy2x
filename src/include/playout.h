/// \file
/// \brief Netgame client: when to run each tic, so that uneven delivery does not show.
///
/// The server's tics leave it evenly and arrive unevenly.  Run as they arrive, the game stands
/// still and then jumps.  So a client notes how late each one is against an even beat and runs
/// them on that beat, just late enough that nearly all have arrived.  On an even connection that
/// costs next to nothing; on an uneven one as much delay as the unevenness, and no more than
/// MAX_EXTRA.  The delay follows the connection by running the game a little slower or faster.

#ifndef playout_h
#define playout_h 1

#include <stdint.h>

#include <algorithm>
#include <deque>
#include <vector>

class Playout
{
  public:
    static constexpr double TIC = 1000.0 / 35; ///< ms
    static constexpr double MAX_EXTRA = 6 * TIC; ///< on top of the quickest delivery
    static constexpr double SLOWER = 1.5; ///< ms a tic: the game may run 5% slower...
    static constexpr double FASTER = 0.75; ///< ...or 2.5% faster
    static constexpr double LOST = 500; ///< further off than this it starts over
    static constexpr double BUSY = 100; ///< this long without looking
    static constexpr size_t WINDOW = 105; ///< tics it judges by: three seconds
    static constexpr size_t LATE = 2; ///< of these so many may come too late

    /// Call each time before looking for tics.  Tics that waited because this machine was busy
    /// (loading a level) say nothing about the connection.
    void Looked(double now)
    {
        if (now - looked > BUSY)
            was_busy = true;
        looked = now;
    }

    /// Every tic up to `tic` can be run, as far as what has arrived goes.
    void Arrived(uint32_t tic, double now)
    {
        if (tic <= last)
            return;
        if (last == 0 || was_busy || tic - last > WINDOW)
            last = tic - 1; // only the newest is worth measuring
        was_busy = false;
        while (last < tic)
        {
            const double l = now - ++last * TIC;
            // the server or the connection stood still: the beat goes on from here
            if (!late.empty() && l - quickest > LOST)
                late.clear();
            late.push_back(l);
            if (late.size() > WINDOW)
                late.pop_front();
        }
        std::vector<double> v(late.begin(), late.end());
        quickest = *std::min_element(v.begin(), v.end());
        const size_t skip = v.size() * LATE / WINDOW;
        std::nth_element(v.begin(), v.end() - 1 - skip, v.end());
        target = std::min(v[v.size() - 1 - skip], quickest + MAX_EXTRA);
        if (!started || target - offset > LOST || offset - target > LOST)
            offset = target;
        started = true;
    }

    /// when to run this tic
    double Due(uint32_t tic) const
    {
        return started ? tic * TIC + offset : 0;
    }

    /// it has been run
    void Ran()
    {
        // the + makes it a value: C++11 has no address for the constant itself
        offset += std::max(-FASTER, std::min(+SLOWER, target - offset));
    }

    /// ms by which tics wait beyond the quickest delivery of late
    double Extra() const
    {
        return started ? std::max(0.0, offset - quickest) : 0;
    }

  private:
    std::deque<double> late; ///< of the last tics: arrival less its place on the beat
    uint32_t last = 0;       ///< the newest that has arrived
    bool started = false, was_busy = false;
    double offset = 0, target = 0, quickest = 0, looked = 0;
};

#endif

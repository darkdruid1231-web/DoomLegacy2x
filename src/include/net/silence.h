// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
/// \file
/// \brief Notices on time that a server has gone quiet.
///
/// ENet drops a silent peer after 30 s at the latest, but it only looks when a resend is due, and
/// the resends get rarer and rarer: it can take 45 s.  A new host waits 40 s for the others, so
/// they must know well before that.

#ifndef silence_h
#define silence_h

#include <stdint.h>

class SilenceWatch
{
    uint32_t checked = 0, since = 0;
    bool started = false;

  public:
    static const uint32_t LIMIT = 25000; ///< ms without a word
    static const uint32_t BUSY = 1000;   ///< ms between checks that means we were not listening

    /// now and heard (when the other side last answered) are ms on the same clock
    bool Silent(uint32_t now, uint32_t heard)
    {
        // a level load or such: what was not listened for does not count as silence
        if (!started || now - checked > BUSY)
            since = now;
        started = true;
        checked = now;
        const uint32_t quiet = now - heard, listening = now - since;
        return quiet >= LIMIT && listening >= LIMIT;
    }
};

#endif

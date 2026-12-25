/// \file
/// \brief Netgame server: a player's inputs that have arrived but not yet had their tic.

#ifndef cmdqueue_h
#define cmdqueue_h 1

#include <deque>

#include "data/d_ticcmd.h"

/// The server takes one input per player per tic.  Inputs that pile up and differ only in movement
/// and view are skipped over, so that a clump does not add lag; a change of buttons, weapon, item
/// or flags keeps its own tic, so that a quick tap is not lost.
class CmdQueue
{
  public:
    enum
    {
        MAX_WAITING = 4 ///< beyond this the oldest is folded into the next
    };

    void Add(const ticcmd_t &c)
    {
        q.push_back(c);
        while (q.size() > MAX_WAITING)
        {
            ticcmd_t &next = q[1];
            const int mask = ticcmd_t::WEAPONMASK;
            const int weapon = (next.buttons & mask) ? (next.buttons & mask) : (q[0].buttons & mask);
            next.buttons = short(((q[0].buttons | next.buttons) & ~mask) | weapon);
            next.ticflags |= q[0].ticflags;
            if (!next.item)
                next.item = q[0].item;
            q.pop_front();
        }
    }

    /// The input for this tic.  False (and c untouched) if none has arrived.
    bool Take(ticcmd_t &c)
    {
        while (q.size() > 1 && q[0].buttons == q[1].buttons && q[0].item == q[1].item &&
               q[0].ticflags == q[1].ticflags)
            q.pop_front();
        if (q.empty())
            return false;
        c = q.front();
        q.pop_front();
        return true;
    }

    void Clear()
    {
        q.clear();
    }

  private:
    std::deque<ticcmd_t> q;
};

#endif

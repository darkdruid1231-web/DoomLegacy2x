/// \file
/// \brief Controllers on a split screen: whose each one is, and what its sticks ask for.
///
/// No SDL and no engine here, so both can be tested on their own.

#ifndef padcontrol_h
#define padcontrol_h 1

#include <map>
#include <math.h>
#include <string>

enum
{
    PAD_SEATS = 8 ///< local players a controller can belong to
};

/// Which controller drives which player.  Player 1 is seat 0.
class PadSeats
{
    struct Pad
    {
        std::string guid; ///< what kind and which controller, as far as SDL can tell
        int seat;         ///< -1: has not joined
    };

    std::map<int, Pad> pads;    ///< the controllers plugged in, by SDL instance id
    std::string held[PAD_SEATS]; ///< seat whose controller was unplugged: its guid

  public:
    /// A controller was plugged in.  One that comes back gets its player again.
    /// Returns that seat, or -1.
    int Connect(int id, const std::string &guid)
    {
        Pad &p = pads[id];
        p.guid = guid;
        p.seat = -1;
        for (int k = 0; k < PAD_SEATS; k++)
            if (!held[k].empty() && held[k] == guid)
            {
                held[k].clear();
                p.seat = k;
                break;
            }
        return p.seat;
    }

    /// A controller was unplugged.  Its player stays in the game and is kept for it.
    void Disconnect(int id)
    {
        auto i = pads.find(id);
        if (i == pads.end())
            return;
        if (i->second.seat >= 0)
            held[i->second.seat] = i->second.guid;
        pads.erase(i);
    }

    int SeatOf(int id) const
    {
        auto i = pads.find(id);
        return i == pads.end() ? -1 : i->second.seat;
    }

    /// The controller of a seat, or -1.
    int PadOf(int seat) const
    {
        for (const auto &p : pads)
            if (p.second.seat == seat)
                return p.first;
        return -1;
    }

    /// A controller that has not joined asks for a player.  'playing' says which seats have one.
    ///
    /// Normally it takes the first player without a controller (player 1 first), and failing
    /// that a new one.  With 'as_new' it wants a player of its own: a new one if there is room,
    /// else one without a controller other than player 1.
    /// Returns the seat, or -1 if there is none; a seat not yet playing is for the caller to add.
    int Claim(int id, bool as_new, const bool playing[PAD_SEATS])
    {
        auto i = pads.find(id);
        if (i == pads.end() || i->second.seat >= 0)
            return SeatOf(id);

        int orphan = -1, empty = -1;
        for (int k = as_new ? 1 : 0; k < PAD_SEATS && orphan < 0; k++)
            if (playing[k] && PadOf(k) < 0)
                orphan = k;
        for (int k = 1; k < PAD_SEATS && empty < 0; k++)
            if (!playing[k])
                empty = k;

        int seat = as_new ? (empty >= 0 ? empty : orphan) : (orphan >= 0 ? orphan : empty);
        if (seat >= 0)
        {
            i->second.seat = seat;
            held[seat].clear();
        }
        return seat;
    }

    /// The controller is that player's from now on.
    void Seat(int id, int seat)
    {
        auto i = pads.find(id);
        if (i != pads.end())
            i->second.seat = seat;
        if (seat >= 0 && seat < PAD_SEATS)
            held[seat].clear();
    }

    /// A player leaves before the game begins: those behind move up.
    void Leave(int seat)
    {
        for (auto &p : pads)
            if (p.second.seat == seat)
                p.second.seat = -1;
            else if (p.second.seat > seat)
                p.second.seat--;
        for (int k = seat; k < PAD_SEATS; k++)
            held[k] = k + 1 < PAD_SEATS ? held[k + 1] : std::string();
    }

    /// The controller gives up its player.
    void Release(int id)
    {
        auto i = pads.find(id);
        if (i != pads.end())
            i->second.seat = -1;
    }

    /// Players that are gone (a new game with fewer of them) free their controllers.
    /// Seat 0 is kept: there is always a player 1.
    void Prune(const bool playing[PAD_SEATS])
    {
        for (auto &p : pads)
            if (p.second.seat > 0 && !playing[p.second.seat])
                p.second.seat = -1;
        for (int k = 1; k < PAD_SEATS; k++)
            if (!playing[k])
                held[k].clear();
    }
};

/// A stick at (x, y), each -32768 ... 32767, as -1 ... 1 with the middle cut out.
inline void PadStick(int x, int y, float &out_x, float &out_y, int deadzone = 20)
{
    const float dead = deadzone / 100.0f;
    float fx = x / 32767.0f, fy = y / 32767.0f;
    float len = sqrtf(fx * fx + fy * fy);
    if (len <= dead)
    {
        out_x = out_y = 0;
        return;
    }
    float scaled = (len > 1 ? 1 : (len - dead) / (1 - dead)) / len;
    out_x = fx * scaled;
    out_y = fy * scaled;
}

struct PadMove
{
    int forward, side; ///< as a ticcmd has them, forward and right positive
    int yaw, pitch;    ///< change in the view angle, ticcmd units: left and up positive
};

/// What two sticks ask for.  'forward' and 'side' are the running speeds, 'deadzone' the middle
/// of a stick that does nothing and 'turning' how fast the right one turns, both in percent.
inline PadMove PadSticks(int lx, int ly, int rx, int ry, int forward, int side, int deadzone = 20,
                         int turning = 100)
{
    float mx, my, tx, ty;
    PadStick(lx, ly, mx, my, deadzone);
    PadStick(rx, ry, tx, ty, deadzone);

    PadMove m;
    // stick y grows downwards
    m.forward = static_cast<int>(lroundf(-my * forward));
    m.side = static_cast<int>(lroundf(mx * side));
    // squared: fine aim near the middle, a fast turn at the edge
    m.yaw = static_cast<int>(lroundf(-tx * fabsf(tx) * 14 * turning));
    m.pitch = static_cast<int>(lroundf(-ty * fabsf(ty) * 7 * turning));
    return m;
}

#endif

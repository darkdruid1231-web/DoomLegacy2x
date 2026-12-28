/// \file
/// \brief Keyboards and mice on a split screen: whose each one is.
///
/// No SDL and no engine here, so it can be tested on its own.
///
/// Nobody needs a keyboard or mouse of their own.  The first keyboard to be used is player 1's,
/// and drives the game as it always has, as does every mouse.  Another keyboard takes a player by
/// pressing Enter; holding Enter and clicking a mouse then gives that player the mouse.

#ifndef kbmcontrol_h
#define kbmcontrol_h 1

#include <map>

enum
{
    KBM_SEATS = 8 ///< local players a keyboard or mouse can belong to
};

/// Device ids are SDL's; 0 stands for "cannot tell which", and never takes a player.
/// Player 1 is seat 0, and needs no seat here: what is not another's is theirs.
class KbmSeats
{
    std::map<int, int> keyboards, mice; ///< device id -> seat
    int first_keyboard = 0;
    int joined[KBM_SEATS] = {};  ///< when the seat's keyboard joined, 0 for none
    bool lost[KBM_SEATS] = {};   ///< its keyboard was unplugged
    int joins = 0;

    static int Seat(const std::map<int, int> &m, int id)
    {
        auto i = m.find(id);
        return i == m.end() ? -1 : i->second;
    }

    static int Device(const std::map<int, int> &m, int seat)
    {
        for (const auto &d : m)
            if (d.second == seat)
                return d.first;
        return 0;
    }

  public:
    int SeatOfKeyboard(int id) const { return Seat(keyboards, id); }
    int SeatOfMouse(int id) const { return Seat(mice, id); }
    bool HasKeyboard(int seat) const { return Device(keyboards, seat) != 0; }
    bool Anyone() const { return !keyboards.empty(); }

    void KeyboardUsed(int id)
    {
        if (!first_keyboard && !keyboards.count(id))
            first_keyboard = id;
    }

    /// Enter on a keyboard that has no player.  'playing' says which seats have one, 'padded'
    /// which of those a controller drives.  Returns the seat it now has, or -1.  A seat not yet
    /// playing is for the caller to add.
    int JoinKeyboard(int id, const bool playing[KBM_SEATS], const bool padded[KBM_SEATS])
    {
        if (!id || id == first_keyboard || keyboards.count(id))
            return -1;
        int seat = -1;
        // one whose keyboard was pulled, then one with nothing to drive it, then a new one
        for (int k = 1; k < KBM_SEATS && seat < 0; k++)
            if (lost[k] && playing[k])
                seat = k;
        for (int k = 1; k < KBM_SEATS && seat < 0; k++)
            if (playing[k] && !padded[k] && !HasKeyboard(k))
                seat = k;
        for (int k = 1; k < KBM_SEATS && seat < 0; k++)
            if (!playing[k])
                seat = k;
        if (seat < 0)
            return -1;
        keyboards[id] = seat;
        joined[seat] = ++joins;
        lost[seat] = false;
        return seat;
    }

    /// The player of a seat clicked this mouse while holding Enter on their own keyboard:
    /// it is theirs, in place of any they had.
    bool GiveMouse(int id, int seat)
    {
        if (!id || !HasKeyboard(seat))
            return false;
        const int old = Device(mice, seat);
        if (old)
            mice.erase(old);
        mice[id] = seat;
        return true;
    }

    /// The seat gives up its devices.
    void Leave(int seat)
    {
        const int k = Device(keyboards, seat), m = Device(mice, seat);
        if (k)
            keyboards.erase(k);
        if (m)
            mice.erase(m);
        if (seat >= 0 && seat < KBM_SEATS)
        {
            joined[seat] = 0;
            lost[seat] = false;
        }
    }

    /// A keyboard was unplugged.  Its player stays in the game, and keeps their mouse.
    void KeyboardRemoved(int id)
    {
        if (id == first_keyboard)
            first_keyboard = 0;
        auto i = keyboards.find(id);
        if (i == keyboards.end())
            return;
        lost[i->second] = true;
        keyboards.erase(i);
    }

    void MouseRemoved(int id) { mice.erase(id); }

    /// Players that are gone (a new game with fewer of them) free their devices.
    void Prune(const bool playing[KBM_SEATS])
    {
        for (int k = 1; k < KBM_SEATS; k++)
            if (!playing[k])
                Leave(k);
    }
};

#endif

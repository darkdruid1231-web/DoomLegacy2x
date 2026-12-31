// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
/// \file
/// \brief The two sides of a team game: who plays for which.
///
/// No engine here, so it can be tested on its own.

#ifndef sides_h
#define sides_h 1

#include <cstddef>
#include <vector>

namespace sides
{

/// They are also the numbers of the teams, blue first as in the CTF standard (starts 5080 and 5081).
enum Side
{
    EITHER, ///< whichever has fewer players
    BLUE,
    RED,
    NUM_SIDES
};

const int TEAMPLAY = 3; ///< cv_teamplay: blue against red

inline int Color(int side)
{
    return side == RED ? 3 : 8; // skincolors.h
}

inline const char *Name(int side)
{
    return side == BLUE ? "Blue" : side == RED ? "Red" : "Either";
}

struct Member
{
    int side;
    bool bot;
};

inline bool Real(int side)
{
    return side == BLUE || side == RED;
}

/// Everybody gets a side: people keep the one they have, the others go where fewer are, people
/// first.  Then bots change over until the sides are even or no bot is left to move.
inline void Fill(std::vector<Member> &all)
{
    int count[NUM_SIDES] = {};
    for (Member &m : all)
        if (Real(m.side))
            count[m.side]++;
    for (int bots = 0; bots < 2; bots++)
        for (Member &m : all)
            if (!Real(m.side) && m.bot == (bots != 0))
            {
                m.side = count[RED] < count[BLUE] ? RED : BLUE;
                count[m.side]++;
            }
    for (std::size_t i = all.size(); i-- > 0;)
    {
        const int more = count[BLUE] > count[RED] ? BLUE : RED, less = more == BLUE ? RED : BLUE;
        if (count[more] - count[less] < 2)
            break;
        if (!all[i].bot || all[i].side != more)
            continue;
        all[i].side = less;
        count[more]--;
        count[less]++;
    }
}

} // namespace sides

#endif

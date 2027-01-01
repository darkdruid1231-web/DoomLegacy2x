// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Domination: blue against red, for a few posts in the level.
///
/// Stand in the ring of a post for a moment to take it for your side.  Each post scores for whoever has
/// it, all the time.  With both sides in the ring nothing moves, and who has the post goes on scoring.

#ifndef dom_h
#define dom_h 1

#include <algorithm>
#include <utility>
#include <vector>

#include "ctf.h"
#include "m_fixed.h"
#include "vect.h"

class DActor;

namespace dom
{

/// Editor numbers for posts that a level marks itself: A, B, C, D, E.
enum
{
    EN_POST = 5140,
    MOST = 5,
    LAMPS = 20 ///< in the ring around a post
};

enum
{
    RING = 80,   ///< how far from the middle still counts
    LOW = 40,    ///< and how far below
    HIGH = 72,   ///< or above, for who jumps
    STEP = 2,    ///< a tic of one player
    PAY = 5 * 35 ///< tics for one point
};

struct Post
{
    vec_t<fixed_t> pos;
    int owner = sides::EITHER; ///< a side, or EITHER: nobody's
    int taker = sides::EITHER; ///< who has begun to take it
    int work = 0;              ///< and how far they are, see Whole
    int pay = 0;               ///< tics since the last point
    ::DActor *mo = nullptr;    ///< what stands there
    ::DActor *lamp[LAMPS] = {};
};

/// The work for a post that takes one player this many seconds.
inline int Whole(int seconds)
{
    return std::max(1, seconds * 35 * STEP);
}

/// A tic with so many of each side in the ring.  Returns the side that has just taken the post, or EITHER.
inline int Work(Post &p, int blue, int red, int whole)
{
    if (blue && red)
        return sides::EITHER;
    const int here = blue ? sides::BLUE : red ? sides::RED : sides::EITHER;
    // two are half as fast again, three or more twice as fast
    const int speed = STEP + std::min(std::max(blue, red), 3) - 1;
    if (here != sides::EITHER && here != p.owner && (p.taker == here || p.work <= 0))
    {
        p.taker = here;
        p.work += speed;
        if (p.work < whole)
            return sides::EITHER;
        p.owner = here;
        p.taker = sides::EITHER;
        p.work = p.pay = 0;
        return here;
    }
    if (p.work > 0)
    {
        // it falls back by itself, and faster if somebody sees to that
        p.work -= here == sides::EITHER ? int(STEP) : 2 * speed;
        if (p.work > 0)
            return sides::EITHER;
    }
    p.taker = sides::EITHER;
    p.work = 0;
    return sides::EITHER;
}

/// For the end of a level, when its map may be gone.  Not part of the game's state.
struct Story
{
    bool played = false; ///< this level was about posts
    /// For each post who had it from the start, and for how many tics.
    std::vector<std::vector<std::pair<int, int>>> held;
};
extern Story story;

/// The name of the sprites for the game that runs, and the states that show them.
void PrepareSprites();

/// Puts a post and its lamps on the map, and shows who has it: the lamps go over to who is taking it.
void Stand(Map *m, Post &p);
void Paint(const Post &p, int whole);

/// The rules ask for it.  Whether it is played on a map: Map::posts is not empty.
bool On();

inline char Letter(size_t post)
{
    return char('A' + post);
}

} // namespace dom

#endif

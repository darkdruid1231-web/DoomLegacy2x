// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Assault: one side fights its way through the level, the other holds it off.  Then they change places.
///
/// The goals are taken in their order, the last one at the exit, each by standing in its ring.  One that is
/// taken stays taken, and the attackers come back there; the defenders come back behind the next one.

#ifndef assault_h
#define assault_h 1

#include <algorithm>
#include <array>
#include <vector>

#include "dom.h"

struct mapthing_t;
struct sector_t;
struct ffloor_t;

namespace assault
{

/// Editor numbers for what a level marks itself.
enum
{
    EN_GOAL = 5150,     ///< the goals, in their order
    EN_GATE = 5160,     ///< in the sector of a gate: this one opens when the attack begins, the next with goal 1...
    EN_DEFENDERS = 5170, ///< behind goal 1, goal 2...: the defenders come back at the one of the goal that is fought for
    MOST = 6
};

enum
{
    RING = 192,    ///< how far from the middle of a goal still counts, if no wall is between
    ALONE = 18,    ///< a tic of work of one player in the ring
    PARTS = 3,     ///< each third of a goal stays done
    REST = 15 * 35, ///< tics between the rounds
    LAST = 4 * 35, ///< tics until the level ends after the last
    SUPPLY = 30,   ///< seconds until what was taken where a side comes back lies there again
    HEALTH = 20,   ///< seconds until a medikit or stimpack is back
    LEASH = 96     ///< how far attackers get from their start before the attack where there is no gate
};

/// What somebody has who comes back: cv_assaultarms.
enum Arms
{
    CLASSIC,  ///< what everybody begins with
    SUPPLIES, ///< that, and a weapon, ammunition and a medikit lie where each side comes back
    SHOTGUN,  ///< the first good weapon at once
    KEEP      ///< the weapons they have found in this round, with a little ammunition
};

/// 20 seconds alone are 13 with two and 11 with three or more.
inline int Speed(int players)
{
    return players <= 0 ? 0 : players == 1 ? int(ALONE) : players == 2 ? ALONE * 3 / 2 : ALONE * 11 / 6;
}

inline int Whole(int seconds)
{
    return std::max(int(PARTS), seconds * 35 * ALONE);
}

/// What is done for good of <work>.
inline int Kept(int work, int whole)
{
    int kept = 0;
    for (int i = 1; i < PARTS; i++)
        if (work >= whole * i / PARTS)
            kept = whole * i / PARTS;
    return kept;
}

/// A tic with so many of each in the ring.  True when the goal has just been taken.
inline bool Work(int &work, int attackers, int defenders, int whole)
{
    if (attackers && defenders)
        return false;
    if (attackers)
        return (work += Speed(attackers)) >= whole;
    // it falls back by itself, and faster if somebody sees to that
    work = std::max(Kept(work, whole), work - (defenders ? 2 * Speed(defenders) : int(ALONE)));
    return false;
}

/// What a side has done in its round.
struct Done
{
    int goals = 0;
    std::array<int, MOST> at{}; ///< the tics it took to each of them

    /// When the last of them was taken.
    int Last() const { return goals > 0 ? at.at(goals - 1) : 0; }
    void Take(int tics) { at.at(goals++) = tics; }
};

enum Result
{
    OPEN, ///< not decided yet
    FIRST, ///< the side that attacked first
    SECOND,
    DRAW
};

/// Who has won.  <over>: the second side can do no more.  More goals win, and with as many the faster side.
/// To take them all in the time the first side needed is enough, also with the last chance after it.
inline Result Decide(const Done &first, const Done &second, int goals, bool over)
{
    if (second.goals > first.goals || (second.goals == goals && goals))
        return SECOND;
    if (second.goals == first.goals && second.goals && second.Last() < first.Last())
        return SECOND;
    if (!over)
        return OPEN;
    if (second.goals < first.goals)
        return FIRST;
    return second.Last() == first.Last() ? DRAW : FIRST;
}

enum Phase
{
    READY, ///< the gate is shut
    FIGHT,
    CHANGE, ///< the first round is over
    OVER
};

/// Where somebody comes back.
struct Start
{
    int x = 0, y = 0, height = 0, angle = 0;
};

/// What a level marks for it, or where a player starts: <kind> is the number in the editor, or that of the player.
struct Mark
{
    int kind = 0;
    Start at;
};

/// What is known of a player.
struct Man
{
    int back = 0; ///< when they can come back, a tic of the map
    int side = 0; ///< for whom they came in
    int arms = 0; ///< the weapons they found in this round, a bit for each
};

/// The state of a match on a map.  Its goals are Map::posts.
struct Match
{
    int goals = 0;             ///< none when it is not played here
    std::vector<Start> defend; ///< for each goal
    Start begin;
    bool gate = false; ///< the level has one for the start of the attackers
    int phase = READY;
    int round = 0;
    int next = 0;  ///< the goal that is fought for
    int clock = 0; ///< tics left of the phase
    int used = 0;  ///< tics since the gate has opened
    int hold = 0;  ///< tics until the attackers may go on after a goal has fallen; the clocks stand still
    int result = OPEN;
    std::array<Done, 2> done; ///< by round
    std::vector<Man> men;     ///< by player number
    std::vector<vec_t<fixed_t>> places; ///< of the goals, while the map is loaded again for the second round
    int map = 0;                        ///< its number, for that

    bool On() const { return goals > 0; }
    Man Of(int player) const { return player >= 0 && size_t(player) < men.size() ? men.at(player) : Man(); }
    void Set(int player, const Man &m)
    {
        if (player < 0)
            return;
        if (size_t(player) >= men.size())
            men.resize(player + 1);
        men.at(player) = m;
    }
    void Wait(int player, int until)
    {
        Man m = Of(player);
        m.back = until;
        Set(player, m);
    }
    /// Blue begins.
    int Attacker() const { return round ? sides::RED : sides::BLUE; }
    int Defender() const { return round ? sides::BLUE : sides::RED; }
    /// The side that has won, or EITHER.
    int Winner() const { return result == FIRST ? sides::BLUE : result == SECOND ? sides::RED : sides::EITHER; }
    /// Tics until this player can come back.
    int BackIn(int player, int maptic) const { return std::max(0, Of(player).back - maptic); }
    /// The second round needs the map as it was at the beginning.
    bool Again() const { return On() && phase == CHANGE && clock <= 0; }
    /// Nobody can hurt anybody.
    bool Peace() const { return On() && phase != FIGHT; }
};

/// For the end of a level, when its map may be gone: GameInfo::assault_story.  Not part of the game's state.
struct Story
{
    bool played = false;
    int goals = 0;
    int result = OPEN;
    std::array<Done, 2> done;
};

/// What a level marks, without the map's own thing.
Mark MarkOf(int kind, const ::mapthing_t *t);

/// A start on the map, with its height.
vec_t<fixed_t> PlaceOf(class ::Map *m, const Start &s);

/// A gate that one can walk over is the lowest solid 3D floor in its sector: that, or NULL.
const ::ffloor_t *Portcullis(const ::sector_t *s);

/// How much of such a gate still hangs there when it is open.
constexpr int BEAM = 24;

/// The rules ask for it.  Whether it is played on a map: Match::On.
bool On();

} // namespace assault

#endif

// Emacs style mode select -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief The ways through a map for bots that must get to a certain place.
///
/// BotNodes (b_path.h) copies Doom Legacy 1.x, narrow corners that nobody fits through included.
/// This one is only used in capture the flag and domination: it knows how wide and high a player is, which ledges
/// lead down only, and where teleporters lead.

#ifndef b_nav_h
#define b_nav_h 1

#include <list>
#include <set>
#include <vector>

#include "m_fixed.h"
#include "vect.h"

class BotNav
{
  public:
    enum
    {
        GRID = 32,
        NOWHERE = -1,
        FAR_AWAY = 0x7FFFFFFF
    };

    /// Finds everything that can be reached from the starts and the flags.
    explicit BotNav(class Map *m);

    /// The spot closest to a place, or NOWHERE.  With floors above floors the one on the floor at its height.
    int SpotAt(const vec_t<fixed_t> &pos) const;

    /// How far it is from every spot to this one.  Kept for the places asked for last.
    const std::vector<int> &Distances(int to);

    /// Where to walk from here, as far along the way as a straight line goes.  False: no way.
    bool Next(const vec_t<fixed_t> &from, const std::vector<int> &dist, vec_t<fixed_t> &to) const;

    /// Something on the way that a switch elsewhere must move first: its tag, or 0.
    int Closed(const vec_t<fixed_t> &from, const std::vector<int> &dist) const;

    /// A switch somewhere.
    struct Switch
    {
        int tag;
        vec_t<fixed_t> before, at; ///< where to stand, and what to push
        int spot;
    };
    /// The nearest that moves the tag and can be walked to; the next one for each \p tries.  NULL if none.
    const Switch *SwitchFor(int tag, const vec_t<fixed_t> &from, int tries);

    /// How far it is from a spot to all others (\p back: from all others to it).
    /// \p elsewhere: also through what something in another place must move first.
    std::vector<int> Walks(int from, bool back, bool elsewhere) const;

    /// In how many of eight directions somebody can walk this far, on dry and about even ground.
    static int Room(class Map *m, const vec_t<fixed_t> &pos, int reach);

    /// Can somebody walk straight from one place to the other, as the map is now?
    static bool Reaches(class Map *m, const vec_t<fixed_t> &from, const vec_t<fixed_t> &to);

    /// The spots from one to another, both included.  Empty: no way.
    std::vector<int> Way(int from, int to);

    class Map *GetMap() const { return mp; }
    int NumSpots() const { return int(spots.size()); }
    vec_t<fixed_t> Pos(int spot) const; ///< on the floor

    /// The floor under a height, also if it is one in the air.
    static fixed_t FloorUnder(class Map *m, const vec_t<fixed_t> &pos);

  private:
    struct Link
    {
        int to, cost;
        int through; ///< -1, or the direction in which a teleporter lies
        int needs;   ///< the tag of what must move first, or 0
    };
    struct Spot
    {
        int gx, gy;
        fixed_t x, y;
        int z = 0;           ///< of the floor
        int above = NOWHERE; ///< the next one in this cell, or NOWHERE
        std::vector<Link> links;
    };
    struct Field
    {
        int to;
        std::vector<int> dist;
    };

    class Map *mp;
    int left, bottom, columns, rows;
    std::vector<int> grid; ///< the first spot in each cell, or NOWHERE
    bool storeys = false;  ///< there are floors above floors
    std::vector<Spot> spots;
    std::vector<std::vector<std::pair<int, int>>> back; ///< the links the other way: from, cost
    std::list<Field> fields;                            ///< the last used first

    std::vector<Switch> switches;
    std::set<int> opens; ///< tags that somebody can move: a line for them can be walked to

    void FindOpens();
    /// Can somebody walk straight to a spot, or fall there?
    bool Leads(const vec_t<fixed_t> &from, const Spot &to, bool things = false) const;
    int Cell(int gx, int gy) const;
    int Add(int gx, int gy, int z);
    int AddNear(const vec_t<fixed_t> &pos);
    void Explore(size_t from);
    /// Where the way from a place begins, or NOWHERE.
    int First(const vec_t<fixed_t> &from, const std::vector<int> &dist) const;
    const Link *Best(int spot, const std::vector<int> &dist) const;
};

#endif

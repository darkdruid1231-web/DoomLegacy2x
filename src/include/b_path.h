// Emacs style mode select -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: b_path.h 529 2008-09-12 07:15:16Z smite-meister $
//
// Copyright (C) 2002-2008 by DooM Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief Pathfinding system for client-side bots.

#ifndef b_node_h
#define b_node_h 1

#include "m_fixed.h"
#include "vect.h"
#include <cstdio>
#include <list>
#include <vector>

// #define SHOWBOTPATH //show the path the bot is taking in game?

enum botdirtype_t
{
    BDI_EAST,
    BDI_NORTHEAST,
    BDI_NORTH,
    BDI_NORTHWEST,
    BDI_WEST,
    BDI_SOUTHWEST,
    BDI_SOUTH,
    BDI_SOUTHEAST,
    BDI_TELEPORT,
    NUMBOTDIRS
};

/// \brief Pathnode for bots
class SearchNode_t
{
    friend class BotNodes;
    friend class priorityQ_t;

  protected:
    // used only during pathfinding
    // Plain unsigned ints, as in 1x (fixed_t(int) shifts by 16 bits).
    unsigned path_cost;      ///< cumulative cost based on path length and difficulty
    unsigned dest_dist_cost; ///< "distance to destination"
    unsigned total_cost;     ///< path_cost + dest_dist_cost, 0 = not looked at in this search
    SearchNode_t *pprevious; ///< previous node in the path

    SearchNode_t *dir[NUMBOTDIRS]; ///< neighbor nodes
    int costDir[NUMBOTDIRS];        ///< (1x: uint16_t) the cost of going from this node to a neighboring one

  public:
    /// grid coordinates of the node
    int gx, gy;

    /// map coordinates of the node
    fixed_t mx, my;

#ifdef SHOWBOTPATH
    class Actor *marker; ///< visible path marker for debugging
#endif

  public:
    SearchNode_t(int gx, int gy, fixed_t mx, fixed_t my);
    ~SearchNode_t();

    void PushSuccessors(class priorityQ_t *q, SearchNode_t *dest, std::vector<SearchNode_t *> &touched);

    void *operator new(size_t size);
    void operator delete(void *mem);
};

/// \brief BotNode structure for Maps
class BotNodes
{
    class Map *mp;

    // node grid, as in 1x b_node.c: nodes lie on the multiples of GRIDSIZE map units, the array
    // starts at the grid column/row (offsetX, offsetY) of the lowest vertex
    int offsetX, offsetY;
    int xSize, ySize;
    int numbotnodes;

    SearchNode_t ***botNodeArray;

  public:
    enum
    {
        GRIDBITS = 5,
        GRIDSIZE = (1 << GRIDBITS) // 32 units
    };

    BotNodes(Map *m);

    /// Parity dump of the node graph (tests/parity): "C count", "N x y" per node and
    /// "L x y dir tx ty cost" per link, positions in map units.
    void Dump(FILE *out);

    void BuildNodes(SearchNode_t *node);
    void CreateMapNode(int mx, int my);

    bool DirectlyReachable(class Actor *a, fixed_t x, fixed_t y, fixed_t destx, fixed_t desty);

    SearchNode_t *FindClosestNode(fixed_t x, fixed_t y);
    SearchNode_t *GetClosestReachableNode(fixed_t x, fixed_t y);
    SearchNode_t *GetNodeAt(const vec_t<fixed_t> &r);

    bool FindPath(std::list<SearchNode_t *> &path, SearchNode_t *start, SearchNode_t *dest);

    // 1x b_node.c x2PosX: truncate a map coordinate to the grid (float arithmetic, as in 1x)
    inline int x2PosX(fixed_t x) { return int(x.Float() / float(GRIDSIZE)) - offsetX; }
    inline int y2PosY(fixed_t y) { return int(y.Float() / float(GRIDSIZE)) - offsetY; }
    // 1x x2ClosestPosX: round a map coordinate to the grid
    inline int x2ClosestPosX(fixed_t x) { return int(double(x.Float() / float(GRIDSIZE)) + 0.5) - offsetX; }
    inline int y2ClosestPosY(fixed_t y) { return int(double(y.Float() / float(GRIDSIZE)) + 0.5) - offsetY; }
    // 1x Mapx2PosX: map thing coordinate (integer units) to the grid
    inline int Mapx2PosX(int x) { return x / GRIDSIZE - offsetX; }
    inline int Mapy2PosY(int y) { return y / GRIDSIZE - offsetY; }

    // grid coordinates into map coordinates
    inline fixed_t posX2x(int nx) { return fixed_t((nx + offsetX) * GRIDSIZE); }
    inline fixed_t posY2y(int ny) { return fixed_t((ny + offsetY) * GRIDSIZE); }

    /// 1x B_GetNodeCost: the cost of entering the node, by the floor type under it
    int GetNodeCost(SearchNode_t *node);
    /// 1x B_SetNode_TeleDest: link the node a teleporter line leads to
    void SetNodeTeleDest(SearchNode_t *src_node);
    /// 1x B_CheckNodePosition: does a thing of this radius fit at the position
    bool CheckNodePosition(class Actor *mo, fixed_t x, fixed_t y);
};

/// \brief 1x partially sorted priority queue for SearchNodes (best last).
class priorityQ_t
{
  private:
    std::vector<SearchNode_t *> pq; // a priority queue

    size_t maxsize; // 1x allocates one slot per node and drops the worst entry when full

  public:
    priorityQ_t(size_t max) : maxsize(max) {}
    void Push(SearchNode_t *node);
    SearchNode_t *Pop();
    SearchNode_t *RemoveNode(SearchNode_t *node);

    inline bool Empty()
    {
        return pq.empty();
    };
};

#endif

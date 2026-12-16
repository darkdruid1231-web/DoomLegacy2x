// Emacs style mode select -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: b_path.cpp 533 2009-06-11 08:31:10Z smite-meister $
//
// Copyright (C) 2002-2004 by DooM Legacy Team.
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
//
//-----------------------------------------------------------------------------

/// \file
/// \brief Pathing system for client-side bots

#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>

#include "b_bot.h"
#include "b_path.h"

#include "g_actor.h"
#include "g_blockmap.h"
#include "g_game.h"
#include "g_map.h"
#include "g_pawn.h"
#include "g_player.h"
#include "info.h"
#include "tables.h"

#include "m_argv.h"
#include "m_bbox.h"
#include "p_maputl.h"
#include "r_defs.h"

#include "z_zone.h"

//=======================================================
//  Search nodes
//=======================================================

void *SearchNode_t::operator new(size_t size)
{
    return Z_Malloc(size, PU_LEVEL, NULL);
}

void SearchNode_t::operator delete(void *mem)
{
    Z_Free(mem);
}

// create a new search node to the grid coords (nx,ny)
SearchNode_t::SearchNode_t(int nx, int ny, fixed_t x, fixed_t y)
{
    gx = nx;
    gy = ny;
    mx = x;
    my = y;
    path_cost = dest_dist_cost = total_cost = 0;

    pprevious = NULL;

    // CONS_Printf("Created node at x:%d, y:%d.\n", (x>>FRACBITS), (y>>FRACBITS));
    //  newnode->mo = P_SpawnMobj(posX2x(newnode->x), posY2y(newnode->y),
    //  GetSubsector(posX2x(newnode->x), posY2y(newnode->y))->sector->floorheight, MT_MISC49);
}

SearchNode_t::~SearchNode_t()
{
#ifdef SHOWBOTPATH
    if (marker)
        delete marker;
#endif
}

/// 1x P_AproxDistance on grid coordinates.
static unsigned GridDist(int dx, int dy)
{
    dx = dx < 0 ? -dx : dx;
    dy = dy < 0 ? -dy : dy;
    return dx < dy ? dx + dy - (dx >> 1) : dx + dy - (dy >> 1);
}

/// 1x B_NodePushSuccessors.
/// The search state is the 1x one: total_cost != 0 means "already looked at".
void SearchNode_t::PushSuccessors(priorityQ_t *q, SearchNode_t *dest, std::vector<SearchNode_t *> &touched)
{
    for (int angle = 0; angle < NUMBOTDIRS; angle++)
    {
        SearchNode_t *node = dir[angle];
        if (!node)
            continue;

        // The cost along the path accumulates, the distance to the destination decreases.
        // Costs are 2..10 per node, the distance is in grid units * 2, so it dominates.
        unsigned n_path = costDir[angle] + path_cost; // never 0
        unsigned n_dest = GridDist(dest->gx - node->gx, dest->gy - node->gy) * 2;
        unsigned n_total = n_path + n_dest;

        if (node->total_cost)
        {
            // looked at before
            if (node->total_cost <= n_total)
                continue; // and the earlier path was better

            // this way is better: drop the old queue entry (it may be gone already)
            q->RemoveNode(node);
        }
        else
            touched.push_back(node);

        node->path_cost = n_path;
        node->dest_dist_cost = n_dest;
        node->total_cost = n_total;
        node->pprevious = this;
        q->Push(node);
    }
}

//=======================================================
//   Priority queue
//=======================================================

// 1x B_PQInsertNode (PQ_KEPT_SHUFFLE_SORTED): the array is kept partially sorted by
// total_cost, worst first and best last, so removing the best needs no sort. The binary search
// stops PQ_SHUFFLE_SORT_SLOP entries early, so equal and near costs keep 1x's order.
static const int PQ_SHUFFLE_SORT_SLOP = 4;

void priorityQ_t::Push(SearchNode_t *node)
{
    int tc1 = 0;
    int tc2 = pq.size();
    unsigned cost = node->total_cost;

    while (tc2 > tc1 + PQ_SHUFFLE_SORT_SLOP)
    {
        int tc3 = (tc1 + tc2) >> 1;
        if (tc3 <= tc1 + PQ_SHUFFLE_SORT_SLOP)
            break; // insert at tc1

        if (cost < pq[tc3]->total_cost)
            tc1 = tc3; // best is at the end
        else
            tc2 = tc3;
    }

    if (pq.size() >= maxsize)
    {
        // lose the worst entry, move the array down
        if (tc1 > 0)
            memmove(&pq[0], &pq[1], tc1 * sizeof(SearchNode_t *));
    }
    else
    {
        pq.insert(pq.begin() + tc1, node);
        return;
    }
    pq[tc1] = node;
}

// removes and returns the best node, which is the last one
SearchNode_t *priorityQ_t::Pop()
{
    if (pq.empty())
        return NULL;

    SearchNode_t *best = pq.back();
    pq.pop_back();
    return best;
}

// searches and removes the given node from the queue
SearchNode_t *priorityQ_t::RemoveNode(SearchNode_t *node)
{
    for (size_t i = 0; i < pq.size(); i++)
        if (pq[i] == node)
        {
            pq.erase(pq.begin() + i);
            return node;
        }

    return NULL; // not found
}

//====================================================
//   BotNodes class
//====================================================

// Node build state, as in 1x b_node.c
static Map *bot_map = NULL; // the map of the trace in progress
static bool bot_door_found = false;
static int bot_tele_spec = 0; // teleporter dest found, class of teleporter
static fixed_t bot_tele_dest_x, bot_tele_dest_y;
static sector_t *reached_sec = NULL;
static sector_t *adj_sec = NULL; // adjacent sector

/// 1x B_PTRPathTraverse: examines the trace intercept, sees whether the line can be
/// activated/opened/circumvented. Sets the teleporter / door variables above accordingly.
/// The line types are the Doom/Boom ones (2x keeps them in doomspecial).
static bool PTR_BotPath(intercept_t *in)
{
    if (in->isaline)
    {
        line_t *line = in->line;

        if (!(line->flags & ML_TWOSIDED) || (line->flags & ML_BLOCKING))
            return false;

        switch (line->doomspecial)
        {
            case 1:  // Vertical Door
            case 26: // Blue Door/Locked
            case 27: // Yellow Door /Locked
            case 28: // Red Door /Locked

            case 31: // Manual door open
            case 32: // Blue locked door open
            case 33: // Red locked door open
            case 34: // Yellow locked door open

            case 62:  // SR slow lift
            case 123: // SR blazing lift

            case 117: // Blazing door raise
            case 118: // Blazing door open
                // The sector on the other side of the door, lift.
                adj_sec = (line->backsector == reached_sec) ? line->frontsector : line->backsector;
                bot_door_found = true;
                break;

            // case 39: // TELEPORT TRIGGER, useful only once anyway so forget it
            case 97:  // TELEPORT RETRIGGER
            case 208: // boom Silent thing teleporters
            case 207:
            {
                Map *m = bot_map;
                for (int fsecn = -1; (fsecn = m->FindSectorFromTag(line->tag, fsecn)) >= 0;)
                {
                    sector_t *fs_sec = &m->sectors[fsecn];
                    // look for the teleport destination thing of the sector; 1x keeps the last one
                    for (Actor *a = fs_sec->thinglist; a; a = a->snext)
                    {
                        DActor *da = a->Inherits<DActor>();
                        if (da && da->type == MT_TELEPORTMAN)
                        {
                            bot_tele_dest_x = a->pos.x;
                            bot_tele_dest_y = a->pos.y;
                            bot_tele_spec = 97; // this class of teleporters
                        }
                    }
                }
            }
            break;

            // boom linedef types.
            case 243: // Same as below but trigger once.
            case 244: // Silent line to line teleporter
            case 262: // Same as 243 but reversed
            case 263: // Same as 244 but reversed
                if (bot_tele_spec == 0)
                {
                    // Find dest of teleporter
                    int linenum = -1;
                    line_t *ftl;
                    while ((ftl = bot_map->FindLineFromID(line->tag, &linenum)) != NULL)
                    {
                        if (ftl != line)
                        {
                            bot_tele_dest_x = (ftl->v1->x + ftl->v2->x) / 2 -
                                              ((line->v1->x + line->v2->x) / 2 - bot_tele_dest_x);
                            bot_tele_dest_y = (ftl->v1->y + ftl->v2->y) / 2 -
                                              ((line->v1->y + line->v2->y) / 2 - bot_tele_dest_y);
                            bot_tele_spec = 200; // boom class of teleporters
                        }
                        break;
                    }
                }
                break;

            default: // not a special type
            {
                bot_tele_spec = 0;
                // Determine if looking at backsector/frontsector.
                sector_t *s = (line->backsector == reached_sec) ? line->frontsector : line->backsector;
                if (s != adj_sec)
                {
                    fixed_t ceilingheight = s->ceilingheight;
                    fixed_t floorheight = s->floorheight;

                    if ((ceilingheight - floorheight) < fixed_t(56) && !s->tag)
                        return false; // can't fit (mobjinfo[MT_PLAYER].height)

                    if (floorheight > reached_sec->floorheight + fixed_t(45) ||
                        (floorheight > reached_sec->floorheight + fixed_t(37) &&
                         reached_sec->floortype == FLOOR_WATER))
                        return false; // can't jump or reach there
                }
            }
        }

        return true;
    }
    else if ((in->thing->flags & MF_SOLID) && !(in->thing->flags & MF_SHOOTABLE))
        return false;

    return true;
}

bool PIT_BBoxFit(line_t *ld);

/// 1x B_CheckNodePosition: does the thing fit at the position (only the lines are checked)
bool BotNodes::CheckNodePosition(Actor *mo, fixed_t x, fixed_t y)
{
    return mp->blockmap->IterateLinesRadius(x, y, mo->radius, PIT_BBoxFit);
}

/// 1x B_NodeReachable: true if (destx,desty) can be reached from (x,y), by a thing like mo.
/// Without mo only the center line is traced.
bool BotNodes::DirectlyReachable(Actor *mo, fixed_t x, fixed_t y, fixed_t destx, fixed_t desty)
{
    int nx = x2PosX(destx);
    int ny = y2PosY(desty);

    bot_door_found = false;
    bot_tele_spec = 0;
    bot_map = mp;

    if ((nx >= 0) && (nx < xSize) && (ny >= 0) && (ny < ySize))
    {
        bot_tele_dest_x = destx;
        bot_tele_dest_y = desty;
        reached_sec = mp->GetSubsector(x, y)->sector;

        vec_t<fixed_t> start(x, y, 0);
        vec_t<fixed_t> dest(destx, desty, 0);

        if (!mo)
            return mp->blockmap->PathTraverse(start, dest, PT_ADDLINES, PTR_BotPath);

        // calc the offset from the direction of travel, to imitate the width of the thing
        fixed_t radius = mo->radius;
        fixed_t dx = destx - x;
        fixed_t dy = desty - y;
        double radper = double(radius.Float()) / double(P_AproxDistance(dx, dy).Float());
        fixed_t rx = fixed_t(float(radper * double(dy.Float())));
        fixed_t ry = fixed_t(float(radper * double(dx.Float())));

        // Check the center line, then one width to the side, then one width on the other side.
        if (CheckNodePosition(mo, destx, desty) &&
            mp->blockmap->PathTraverse(start, dest, PT_ADDLINES | PT_ADDTHINGS, PTR_BotPath) &&
            mp->blockmap->PathTraverse(vec_t<fixed_t>(x + rx, y + ry, 0),
                                       vec_t<fixed_t>(destx + rx, desty + ry, 0),
                                       PT_ADDLINES | PT_ADDTHINGS, PTR_BotPath) &&
            mp->blockmap->PathTraverse(vec_t<fixed_t>(x - rx, y - ry, 0),
                                       vec_t<fixed_t>(destx - rx, desty - ry, 0),
                                       PT_ADDLINES | PT_ADDTHINGS, PTR_BotPath))
            return true;

        bot_tele_spec = 0;
        return false;
    }

    return false;
}

/// 1x B_FindClosestNode: spirals outwards from the position searching for a node
SearchNode_t *BotNodes::FindClosestNode(fixed_t x, fixed_t y)
{
    int nx1 = x2ClosestPosX(x);
    int ny1 = y2ClosestPosY(y);
    int nx2 = nx1;
    int ny2 = ny1;
    int depth = 0;

    // 1x does not check this (its test can never be true), but then reads outside the array
    if (nx2 < 0 || nx2 >= xSize || ny2 < 0 || ny2 >= ySize)
        return NULL;

    botdirtype_t dir = BDI_SOUTH;
    for (;;)
    {
        if (SearchNode_t *cn = botNodeArray[nx2][ny2])
            return cn; // found existing node

        // Spiral outward from the initial position.
        switch (dir)
        {
            case BDI_EAST:
                nx2++;
                if ((nx2 >= xSize) || (nx2 > (nx1 + depth)))
                {
                    nx2--; // turn left
                    dir = BDI_NORTH;
                    goto case_north;
                }
                break;
            case BDI_NORTH:
            case_north:
                ny2++;
                if ((ny2 >= ySize) || (ny2 > (ny1 + depth)))
                {
                    ny2--; // turn left
                    dir = BDI_WEST;
                    goto case_west;
                }
                break;
            case BDI_WEST:
            case_west:
                nx2--;
                if ((nx2 < 0) || (nx2 < (nx1 - depth)))
                {
                    nx2++; // turn left
                    dir = BDI_SOUTH;
                    goto case_south;
                }
                break;
            case BDI_SOUTH:
            case_south:
                ny2--;
                if ((ny2 < 0) || (ny2 < (ny1 - depth)))
                {
                    ny2++; // turn left
                    dir = BDI_EAST;
                    depth++;
                    if (depth >= 50)
                        return NULL;
                }
                break;
            default: // shouldn't ever happen
                break;
        }
    }
}

/// 1x B_GetClosestReachableNode: the closest reachable node to the coords (x,y).
/// First checks if the node in this cell is reachable.
/// If not, checks the reachability of the surrounding 8 nodes.
/// If still no luck, just returns the closest node to (x,y)
SearchNode_t *BotNodes::GetClosestReachableNode(fixed_t x, fixed_t y)
{
    int nx = x2PosX(x);
    int ny = y2PosY(y);

    if ((nx >= 0) && (nx < xSize) && (ny >= 0) && (ny < ySize))
    {
        SearchNode_t *t = botNodeArray[nx][ny];
        if (t && DirectlyReachable(NULL, x, y, t->mx, t->my))
            return t;
    }

    // Search the neighbors.
    for (int i = nx - 1; i <= nx + 1; i++)
        for (int j = ny - 1; j <= ny + 1; j++)
            if ((i >= 0) && (i < xSize) && (j >= 0) && (j < ySize))
            {
                SearchNode_t *t = botNodeArray[i][j];
                if (t && DirectlyReachable(NULL, x, y, t->mx, t->my))
                    return t;
            }

    return FindClosestNode(x, y);
}

/// 1x B_GetNodeAt: the node for the position, if reachable from it. Checks the path FROM the
/// node TO (x,y). Does not call FindClosestNode.
/// NOTE 1x (b_node.c:184) shares the "reached:" label between success and failure, so when no node
/// is reachable it returns the LAST node it examined (possibly NULL). Reproduced for parity: bot
/// target selection depends on it (b_look.c:1189,1276).
SearchNode_t *BotNodes::GetNodeAt(const vec_t<fixed_t> &r)
{
    int nx = x2PosX(r.x);
    int ny = y2PosY(r.y);
    SearchNode_t *t = NULL;

    if ((nx >= 0) && (nx < xSize) && (ny >= 0) && (ny < ySize))
    {
        t = botNodeArray[nx][ny];
        if (t && DirectlyReachable(NULL, t->mx, t->my, r.x, r.y))
            return t;
    }

    // Look around the target grid position for a reachable node only 1 away.
    int xl = std::max(nx - 1, 0), xh = std::min(nx + 1, xSize - 1);
    int yl = std::max(ny - 1, 0), yh = std::min(ny + 1, ySize - 1);

    for (int i = xl; i <= xh; i++)
        for (int j = yl; j <= yh; j++)
            if (!(i == nx && j == ny))
            {
                t = botNodeArray[i][j];
                if (!t)
                    continue;
                if (DirectlyReachable(NULL, t->mx, t->my, r.x, r.y))
                    return t;
            }

    return t; // 1x: the last examined node, reachable or not
}

/// Main pathfinding routine, 1x B_FindNextNode
bool BotNodes::FindPath(list<SearchNode_t *> &path, SearchNode_t *start, SearchNode_t *dest)
{
    bool found = false;
    SearchNode_t *best = NULL; // if can't reach destination, try heading towards this closest point

    if (start)
    {
        path.clear();

        priorityQ_t pq(numbotnodes);
        // Every node given a total_cost. 1x only resets popped nodes whose total_cost is still 0
        // (never true), so its costs go stale and a repeated search of the same route fails;
        // here all of them are reset after the search.
        vector<SearchNode_t *> touched;

        start->path_cost = 0;
        start->total_cost = start->dest_dist_cost =
            GridDist(start->gx - dest->gx, start->gy - dest->gy) * 2;
        start->pprevious = NULL;
        touched.push_back(start);

        pq.Push(start);

        for (;;)
        {
            SearchNode_t *temp = pq.Pop(); // grab the best node
            if (!temp)
                break;

            if (temp == dest)
            {
                // I have found the sector where I want to get to
                best = temp;
                found = true;
                break;
            }

            if (!best || temp->dest_dist_cost < best->dest_dist_cost)
                best = temp;

            temp->PushSuccessors(&pq, dest, touched);
        }

        // Test hook (-stalecost): keep 1x's stale costs, so a bot can be compared with 1x beyond its first
        // repeated search (see tests/parity/README.md). Off in the game.
        static const bool stale_costs_1x = M_CheckParm("-stalecost") != 0;
        if (!stale_costs_1x)
            for (size_t i = 0; i < touched.size(); i++)
                touched[i]->total_cost = 0;

        if (best && (best != start))
        {
            while (best->pprevious) // backtrack the route, store the nodes in the path list
            {
#ifdef SHOWBOTPATH
                fixed_t x = posX2x(best->gx);
                fixed_t y = posY2y(best->gy);
                best->marker = mp->SpawnDActor(x, y, ONFLOORZ, MT_MISC49);
#endif
                path.push_front(best);
                best = best->pprevious;
            }

            found = true;
        }
    }

    return found;
}

/// 1x floortype_to_cost_table: the cost of entering a node, by floor type
static const int floortype_cost[] = {
    2,  // FLOOR_SOLID
    3,  // FLOOR_ICE
    6,  // FLOOR_LIQUID
    7,  // FLOOR_WATER
    10, // FLOOR_LAVA
    8,  // FLOOR_SLUDGE
};

int BotNodes::GetNodeCost(SearchNode_t *node)
{
    int cost = 2;
    if (node)
    {
        sector_t *sector = mp->GetSubsector(posX2x(node->gx), posY2y(node->gy))->sector;
        cost = floortype_cost[sector->floortype];
    }
    return cost;
}

/// 1x B_SetNode_TeleDest: the node a teleporter leads to, linked from src_node
void BotNodes::SetNodeTeleDest(SearchNode_t *src_node)
{
    // Round the map position to the grid.
    int bx = x2ClosestPosX(bot_tele_dest_x);
    int by = y2ClosestPosY(bot_tele_dest_y);

    // (1x tests by <= ySize here, which can read past the array)
    if ((bx >= 0) && (bx < xSize) && (by >= 0) && (by < ySize))
    {
        SearchNode_t *dest_node = botNodeArray[bx][by];
        if (!dest_node)
        {
            dest_node = botNodeArray[bx][by] = new SearchNode_t(bx, by, posX2x(bx), posY2y(by));
            numbotnodes++;

            src_node->dir[BDI_TELEPORT] = dest_node; // so BuildNodes can see it too
            BuildNodes(dest_node);                    // recursive
        }

        src_node->dir[BDI_TELEPORT] = dest_node;
        src_node->costDir[BDI_TELEPORT] = 20;
    }
    else
        CONS_Printf("Tele node bad pos, x:%d, y:%d\n", bot_tele_dest_x.floor(), bot_tele_dest_y.floor());
}

/// 1x B_Build_Nodes: builds a connected network of nodes starting from "node"
void BotNodes::BuildNodes(SearchNode_t *node)
{
    // Processing this node may involve processing other nodes, so queue them.
    deque<SearchNode_t *> queue;
    queue.push_back(node);

    // 1x checks the reachability with the pawn of players[0], here the first local player
    PlayerPawn *mo = LocalPlayers[0].info ? LocalPlayers[0].info->pawn : NULL;

    // direction offsets (1x botnode_angle_table), the diagonals (odd index) cost extra
    static const int dxs[8] = {1, 1, 0, -1, -1, -1, 0, 1};
    static const int dys[8] = {0, 1, 1, 1, 0, -1, -1, -1};

    while (!queue.empty())
    {
        node = queue.front();
        queue.pop_front();

        fixed_t node_x = posX2x(node->gx);
        fixed_t node_y = posY2y(node->gy);

        node->dir[BDI_TELEPORT] = NULL;

        for (int dir = BDI_EAST; dir <= BDI_SOUTHEAST; dir++)
        {
            int n2x = node->gx + dxs[dir];
            int n2y = node->gy + dys[dir];

            if (DirectlyReachable(mo, node_x, node_y, posX2x(n2x), posY2y(n2y)))
            {
                SearchNode_t *d_node = botNodeArray[n2x][n2y];
                if (!d_node)
                {
                    d_node = botNodeArray[n2x][n2y] =
                        new SearchNode_t(n2x, n2y, posX2x(n2x), posY2y(n2y));
                    numbotnodes++;
                    queue.push_back(d_node);
                }
                node->dir[dir] = d_node;
                int extra_cost = (dir & 1) ? 5 : 0; // diagonal
                node->costDir[dir] = GetNodeCost(d_node) + extra_cost;

                if (bot_tele_spec)
                    SetNodeTeleDest(d_node);
            }
            else
                node->dir[dir] = NULL;
        }
    }
}

/// 1x B_Init_Nodes: builds the bot nodes for the Map
BotNodes::BotNodes(Map *m)
{
    mp = m;

    // find the extent of the map
    fixed_t xMax = fixed_t(-32768), xMin = fixed_t(32767);
    fixed_t yMax = fixed_t(-32768), yMin = fixed_t(32767);
    for (int i = 0; i < m->numvertexes; i++)
    {
        vertex_t *v = &m->vertexes[i];
        if (v->x < xMin)
            xMin = v->x;
        if (v->x > xMax)
            xMax = v->x;
        if (v->y < yMin)
            yMin = v->y;
        if (v->y > yMax)
            yMax = v->y;
    }

    // origin for the node grid (1x truncates the division)
    offsetX = xMin.trunc() / GRIDSIZE;
    offsetY = yMin.trunc() / GRIDSIZE;
    xSize = int(ceil((double(xMax.Float()) - double(xMin.Float())) / double(GRIDSIZE))) + 1;
    ySize = int(ceil((double(yMax.Float()) - double(yMin.Float())) / double(GRIDSIZE))) + 1;

    numbotnodes = 0;
    botNodeArray = (SearchNode_t ***)Z_Malloc(xSize * sizeof(SearchNode_t **), PU_LEVEL, 0);
    for (int i = 0; i < xSize; i++)
    {
        botNodeArray[i] = (SearchNode_t **)Z_Malloc(ySize * sizeof(SearchNode_t *), PU_LEVEL, 0);
        for (int j = 0; j < ySize; j++)
            botNodeArray[i][j] = NULL;
    }

    CONS_Printf("Building nodes for acbot.....\n");

    // Add player start nodes, and nodes reachable from those, then the deathmatch starts.
    multimap<int, mapthing_t *>::iterator t;
    for (t = m->playerstarts.begin(); t != m->playerstarts.end(); t++)
        CreateMapNode(t->second->x, t->second->y);

    int n = m->dmstarts.size();
    for (int i = 0; i < n; i++)
        CreateMapNode(m->dmstarts[i]->x, m->dmstarts[i]->y);

    CONS_Printf("Completed building %d nodes.\n", numbotnodes);
}

/// 1x B_create_map_node: a node at the map position (integer units) and the nodes reachable from it
void BotNodes::CreateMapNode(int mx, int my)
{
    int px = Mapx2PosX(mx);
    int py = Mapy2PosY(my);
    if ((px >= 0) && (px < xSize) && (py >= 0) && (py < ySize) && !botNodeArray[px][py])
    {
        SearchNode_t *tn = botNodeArray[px][py] = new SearchNode_t(px, py, posX2x(px), posY2y(py));
        numbotnodes++;
        BuildNodes(tn);
    }
}

void BotNodes::Dump(FILE *out)
{
    fprintf(out, "C %d\n", numbotnodes);
    for (int i = 0; i < xSize; i++)
        for (int j = 0; j < ySize; j++)
        {
            SearchNode_t *n = botNodeArray[i][j];
            if (!n)
                continue;
            fprintf(out, "N %d %d\n", n->mx.floor(), n->my.floor());
            for (int d = 0; d < NUMBOTDIRS; d++)
                if (n->dir[d])
                    fprintf(out, "L %d %d %d %d %d %d\n", n->mx.floor(), n->my.floor(), d,
                            n->dir[d]->mx.floor(), n->dir[d]->my.floor(), n->costDir[d]);
        }
}

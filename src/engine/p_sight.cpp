// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: p_sight.cpp 476 2007-06-14 18:31:04Z smite-meister $
//
// Copyright (C) 1993-1996 by id Software, Inc.
// Copyright (C) 1998-2007 by DooM Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief LineOfSight/Visibility checks, uses REJECT and BSP

#include <climits>
#include <vector>
#include <algorithm>
#include <cstdlib>

#include "compat.h"
#include "doomdef.h"

#include "g_actor.h"
#include "g_blockmap.h"
#include "g_game.h"
#include "p_polyobj.h"
#include "g_map.h"
#include "p_maputl.h"
#include "r_defs.h"

//
// P_CheckSight
//
// A port of 1x p_sight.c on raw 16.16 integers: the sight trace is a fixed-point computation in 1x, and a
// monster's decision to wake up depends on its borderline results.  (Not ported: fake floors and
// 3D floors, 1x p_sight.c:256, 476-510. Hexen has no such floors, and takes
// its own vanilla path in HexenCheckSight, so nothing is missing there.)
//
static int see_startz;                    // eye z of looker
static int see_topslope, see_bottomslope; // slopes to top and bottom of target

struct sight_div_t
{
    int x, y, dx, dy;
};
static sight_div_t cs_trace; // from t1 to t2
static int cs_t2x, cs_t2y;
static int sightcounts[2];

static inline int SFMul(int a, int b) { return int((long long)a * b >> 16); }
static inline int SFDiv(int a, int b)
{
    if ((abs(a) >> 14) >= abs(b))
        return (a ^ b) < 0 ? INT_MIN : INT_MAX;
    return int(((long long)a << 16) / b);
}
static inline int RV(fixed_t f) { return int(f.value()); }

/// 1x P_DivlineSide: returns side 0 (front), 1 (back), or 2 (on).
static int SightDivlineSide(int x, int y, const sight_div_t &node)
{
    if (!node.dx)
    {
        if (x == node.x)
            return 2;
        if (x <= node.x)
            return node.dy > 0;
        return node.dy < 0;
    }

    if (!node.dy)
    {
        // 1x fixes the "Sleeping Sargeant" bug unless a demo asks for it
        if ((compat::Get().sleeping_sarg_bug ? x : y) == node.y)
            return 2;
        if (y <= node.y)
            return node.dx < 0;
        return node.dx > 0;
    }

    int left = (node.dy >> 16) * ((x - node.x) >> 16);
    int right = ((y - node.y) >> 16) * (node.dx >> 16);

    if (right < left)
        return 0; // front side
    if (left == right)
        return 2;
    return 1; // back side
}

/// 1x P_InterceptVector2: the fractional intercept point along the first divline.
static int SightInterceptVector2(const sight_div_t &v2, const sight_div_t &v1)
{
    int den = SFMul(v1.dy >> 8, v2.dx) - SFMul(v1.dx >> 8, v2.dy);
    if (den == 0)
        return 0; // parallel
    int num = SFMul((v1.x - v2.x) >> 8, v1.dy) + SFMul((v2.y - v1.y) >> 8, v1.dx);
    return SFDiv(num, den);
}


//
// Hexen p_sight.c: a line of sight that walks the blockmap instead of the BSP. The two
// give different answers for borderline cases (a closed sector the line grazes), so Hexen
// demos need Hexen's. Raw 16.16 integers throughout.
//
namespace
{
sight_div_t hx_trace;
std::vector<std::pair<const line_t *, int>> hx_hits; // line and the fraction along the trace
int hx_startz, hx_top, hx_bottom;

int HexSide(int x, int y, const sight_div_t &d)
{
    if (!d.dx)
    {
        if (x <= d.x)
            return d.dy > 0;
        return d.dy < 0;
    }
    if (!d.dy)
    {
        if (y <= d.y)
            return d.dx < 0;
        return d.dx > 0;
    }
    int dx = x - d.x;
    int dy = y - d.y;
    if ((unsigned(d.dy) ^ unsigned(d.dx) ^ unsigned(dx) ^ unsigned(dy)) & 0x80000000u)
    {
        if ((unsigned(d.dy) ^ unsigned(dx)) & 0x80000000u)
            return 1;
        return 0;
    }
    int left = SFMul(d.dy >> 8, dx >> 8);
    int right = SFMul(dy >> 8, d.dx >> 8);
    return right < left ? 0 : 1;
}

sight_div_t HexMakeDiv(const line_t *l)
{
    sight_div_t d;
    d.x = RV(l->v1->x);
    d.y = RV(l->v1->y);
    d.dx = RV(l->dx);
    d.dy = RV(l->dy);
    return d;
}

bool HexSightLine(line_t *ld)
{
    int s1 = HexSide(RV(ld->v1->x), RV(ld->v1->y), hx_trace);
    int s2 = HexSide(RV(ld->v2->x), RV(ld->v2->y), hx_trace);
    if (s1 == s2)
        return true; // line isn't crossed
    sight_div_t dl = HexMakeDiv(ld);
    s1 = HexSide(hx_trace.x, hx_trace.y, dl);
    s2 = HexSide(hx_trace.x + hx_trace.dx, hx_trace.y + hx_trace.dy, dl);
    if (s1 == s2)
        return true;
    if (!ld->backsector)
        return false; // stop checking
    hx_hits.push_back(std::make_pair((const line_t *)ld, 0));
    return true;
}

bool HexTraverseIntercepts()
{
    for (auto &h : hx_hits)
    {
        sight_div_t dl = HexMakeDiv(h.first);
        h.second = SightInterceptVector2(hx_trace, dl);
    }
    size_t count = hx_hits.size();
    while (count--)
    {
        int dist = INT_MAX;
        std::pair<const line_t *, int> *in = NULL;
        for (auto &h : hx_hits)
            if (h.second < dist)
            {
                dist = h.second;
                in = &h;
            }
        if (!in)
            break;
        const line_t *li = in->first;
        const int ffh = RV(li->frontsector->floorheight), bfh = RV(li->backsector->floorheight);
        const int fch = RV(li->frontsector->ceilingheight), bch = RV(li->backsector->ceilingheight);
        int opentop = fch < bch ? fch : bch;
        int openbottom = ffh > bfh ? ffh : bfh;
        if (openbottom >= opentop)
            return false;
        if (ffh != bfh)
        {
            int slope = SFDiv(openbottom - hx_startz, in->second);
            if (slope > hx_bottom)
                hx_bottom = slope;
        }
        if (fch != bch)
        {
            int slope = SFDiv(opentop - hx_startz, in->second);
            if (slope < hx_top)
                hx_top = slope;
        }
        if (hx_top <= hx_bottom)
            return false;
        in->second = INT_MAX;
    }
    return true;
}
} // namespace

static bool HexenCheckSight(Map *m, Actor *t1, Actor *t2)
{
    int orgx, orgy, bw, bh;
    m->blockmap->SightGeometry(orgx, orgy, bw, bh);

    hx_startz = RV(t1->pos.z) + RV(t1->height) - (RV(t1->height) >> 2);
    hx_top = (RV(t2->pos.z) + RV(t2->height)) - hx_startz;
    hx_bottom = RV(t2->pos.z) - hx_startz;

    int x1 = RV(t1->pos.x), y1 = RV(t1->pos.y), x2 = RV(t2->pos.x), y2 = RV(t2->pos.y);

    validcount++;
    hx_hits.clear();

    if (((x1 - orgx) & ((128 << 16) - 1)) == 0)
        x1 += 1 << 16; // don't side exactly on a line
    if (((y1 - orgy) & ((128 << 16) - 1)) == 0)
        y1 += 1 << 16;
    hx_trace.x = x1;
    hx_trace.y = y1;
    hx_trace.dx = x2 - x1;
    hx_trace.dy = y2 - y1;

    x1 -= orgx;
    y1 -= orgy;
    int xt1 = x1 >> 23, yt1 = y1 >> 23;
    x2 -= orgx;
    y2 -= orgy;
    int xt2 = x2 >> 23, yt2 = y2 >> 23;

    if (xt1 < 0 || yt1 < 0 || xt1 >= bw || yt1 >= bh || xt2 < 0 || yt2 < 0 || xt2 >= bw || yt2 >= bh)
        return false;

    const int MAPBTOFRAC = 7;
    int mapxstep, mapystep, partial, xstep, ystep;
    if (xt2 > xt1)
    {
        mapxstep = 1;
        partial = (1 << 16) - ((x1 >> MAPBTOFRAC) & ((1 << 16) - 1));
        ystep = SFDiv(y2 - y1, abs(x2 - x1));
    }
    else if (xt2 < xt1)
    {
        mapxstep = -1;
        partial = (x1 >> MAPBTOFRAC) & ((1 << 16) - 1);
        ystep = SFDiv(y2 - y1, abs(x2 - x1));
    }
    else
    {
        mapxstep = 0;
        partial = 1 << 16;
        ystep = 256 << 16;
    }
    int yintercept = (y1 >> MAPBTOFRAC) + SFMul(partial, ystep);

    if (yt2 > yt1)
    {
        mapystep = 1;
        partial = (1 << 16) - ((y1 >> MAPBTOFRAC) & ((1 << 16) - 1));
        xstep = SFDiv(x2 - x1, abs(y2 - y1));
    }
    else if (yt2 < yt1)
    {
        mapystep = -1;
        partial = (y1 >> MAPBTOFRAC) & ((1 << 16) - 1);
        xstep = SFDiv(x2 - x1, abs(y2 - y1));
    }
    else
    {
        mapystep = 0;
        partial = 1 << 16;
        xstep = 256 << 16;
    }
    int xintercept = (x1 >> MAPBTOFRAC) + SFMul(partial, xstep);

    int mapx = xt1, mapy = yt1;
    for (int count = 0; count < 64; count++)
    {
        if (!m->blockmap->SightBlockLines(mapx, mapy, HexSightLine))
            return false;
        if (mapx == xt2 && mapy == yt2)
            break;
        if ((yintercept >> 16) == mapy)
        {
            yintercept += ystep;
            mapx += mapxstep;
        }
        else if ((xintercept >> 16) == mapx)
        {
            xintercept += xstep;
            mapy += mapystep;
        }
    }
    for (size_t i = 0; i < hx_hits.size(); i++)
        if (hx_hits.at(i).first->barrier && m->Barred(hx_hits.at(i).first, NULL))
            return false;
    return HexTraverseIntercepts();
}

// Returns true if cs_trace crosses the given subsector successfully.
bool Map::CrossSubsector(int num)
{
#ifdef RANGECHECK
    if (num >= numsubsectors)
        I_Error("P_CrossSubsector: ss %i with numss = %i", num, numsubsectors);
#endif

    subsector_t *sub = &subsectors[num];

    // check lines
    int count = sub->num_segs;
    seg_t *seg = &segs[sub->first_seg];

    for (; count; seg++, count--)
    {
        line_t *line = seg->linedef;
        if (!line)
            continue; // miniseg

        // already checked other side?
        if (line->validcount == validcount)
            continue;

        line->validcount = validcount;

        vertex_t *v1 = line->v1;
        vertex_t *v2 = line->v2;
        int s1 = SightDivlineSide(RV(v1->x), RV(v1->y), cs_trace);
        int s2 = SightDivlineSide(RV(v2->x), RV(v2->y), cs_trace);

        // line isn't crossed?
        if (s1 == s2)
            continue;

        sight_div_t divl;
        divl.x = RV(v1->x);
        divl.y = RV(v1->y);
        divl.dx = RV(v2->x) - RV(v1->x);
        divl.dy = RV(v2->y) - RV(v1->y);
        s1 = SightDivlineSide(cs_trace.x, cs_trace.y, divl);
        s2 = SightDivlineSide(cs_t2x, cs_t2y, divl);

        // line isn't crossed?
        if (s1 == s2)
            continue;

        // stop because it is not two sided anyway
        if (!(line->flags & ML_TWOSIDED) || (line->barrier && Barred(line, NULL)))
            return false;

        // crosses a two sided line
        sector_t *front = seg->frontsector;
        sector_t *back = seg->backsector;
        const int ffh = RV(front->floorheight), bfh = RV(back->floorheight);
        const int fch = RV(front->ceilingheight), bch = RV(back->ceilingheight);

        // no wall to block sight with?
        if (ffh == bfh && fch == bch)
            continue;

        // possible occluder: ceiling and floor height differences
        int opentop = fch < bch ? fch : bch;
        int openbottom = ffh > bfh ? ffh : bfh;

        // quick test for totally closed doors
        if (openbottom >= opentop)
            return false; // stop

        // fraction of the sight trace covered
        int frac = SightInterceptVector2(cs_trace, divl);

        if (ffh != bfh)
        {
            int slope = SFDiv(openbottom - see_startz, frac);
            if (slope > see_bottomslope)
                see_bottomslope = slope;
        }

        if (fch != bch)
        {
            int slope = SFDiv(opentop - see_startz, frac);
            if (slope < see_topslope)
                see_topslope = slope;
        }

        if (see_topslope <= see_bottomslope)
            return false; // stop
    }
    // passed the subsector ok
    return true;
}

// Returns true if cs_trace crosses the given node successfully.
bool Map::CrossBSPNode(int bspnum)
{
    while (!(bspnum & NF_SUBSECTOR))
    {
        node_t *bsp = &nodes[bspnum];
        sight_div_t nd = {RV(bsp->x), RV(bsp->y), RV(bsp->dx), RV(bsp->dy)};

        // decide which side the start point is on; an "on" (2) crosses both sides
        int side = SightDivlineSide(cs_trace.x, cs_trace.y, nd) & 1;

        if (side == SightDivlineSide(cs_t2x, cs_t2y, nd))
        {
            // the line doesn't touch the other side
            bspnum = bsp->children[side];
        }
        else
        {
            // the partition plane is crossed here: cross the starting side, then the ending side
            if (!CrossBSPNode(bsp->children[side]))
                return false;
            bspnum = bsp->children[side ^ 1];
        }
    }

    if (bspnum == -1)
        return CrossSubsector(0);
    return CrossSubsector(bspnum & (~NF_SUBSECTOR));
}

/// 1x P_CheckSight's REJECT test: true if the two sectors can't possibly be connected.
static bool Rejected(Map *m, Actor *t1, Actor *t2)
{
    unsigned s1 = unsigned(t1->subsector->sector - m->sectors);
    unsigned s2 = unsigned(t2->subsector->sector - m->sectors);
    if (!m->rejectmatrix || ((s1 | s2) & 0xFFFF0000u) != 0)
        return false; // no REJECT, or unreasonable sector indexes
    unsigned long long pnum = (unsigned long long)s1 * (unsigned long long)m->numsectors + s2;
    unsigned bytenum = unsigned(pnum >> 3);
    unsigned bitnum = 1u << (pnum & 7);
    if (m->rejectmatrix[bytenum] & bitnum)
    {
        sightcounts[0]++;
        return true;
    }
    return false;
}

// Returns true if a straight line between t1 and t2 is unobstructed.
// Uses REJECT.
bool Map::CheckSight(Actor *t1, Actor *t2)
{
    if (!t1 || !t2)
        return false;

    if (t1->mp != this || t2->mp != this)
        return false;

    // First check for trivial rejection.
    if (Rejected(this, t1, t2))
        return false;

    if (game.mode >= gm_heretic) // Heretic and Hexen share the blockmap based sight check
        return HexenCheckSight(this, t1, t2);

    // 1x (EN_mbf), killough 11/98: shortcut for melee situations, same subsector: obviously visible
    if (compat::Get().mbf && t1->subsector == t2->subsector)
        return true;

    // An unobstructed LOS is possible.
    // Now look from eyes of t1 to any part of t2.
    sightcounts[1]++;
    validcount++;

    see_startz = RV(t1->pos.z) + RV(t1->height) - (RV(t1->height) >> 2); // eyes at 3/4
    see_bottomslope = RV(t2->pos.z) - see_startz;                      // feet of target
    see_topslope = see_bottomslope + RV(t2->height);                   // head of target

    cs_trace.x = RV(t1->pos.x);
    cs_trace.y = RV(t1->pos.y);
    cs_t2x = RV(t2->pos.x);
    cs_t2y = RV(t2->pos.y);
    cs_trace.dx = cs_t2x - cs_trace.x;
    cs_trace.dy = cs_t2y - cs_trace.y;

    // the head node is the last node output
    return CrossBSPNode(numnodes - 1);
}

// 1x P_CheckSight2 (added by AC for the bots' missile prediction): is the straight line from t1
// to where t2 is predicted to be, (nx, ny, nz), unobstructed? Uses REJECT.
bool Map::CheckSight2(Actor *t1, Actor *t2, fixed_t nx, fixed_t ny, fixed_t nz)
{
    if (!t1 || !t2)
        return false;

    if (t1->mp != this || t2->mp != this)
        return false;

    if (Rejected(this, t1, t2))
        return false;

    if (compat::Get().mbf && t1->subsector == t2->subsector)
        return true;

    sightcounts[1]++;
    validcount++;

    see_startz = RV(t1->pos.z) + RV(t1->height) - (RV(t1->height) >> 2);
    see_bottomslope = RV(nz) - see_startz;                // feet of the target
    see_topslope = see_bottomslope + RV(t2->height);      // head of the target

    cs_trace.x = RV(t1->pos.x);
    cs_trace.y = RV(t1->pos.y);
    cs_t2x = RV(nx);
    cs_t2y = RV(ny);
    cs_trace.dx = cs_t2x - cs_trace.x;
    cs_trace.dy = cs_t2y - cs_trace.y;

    return CrossBSPNode(numnodes - 1);
}

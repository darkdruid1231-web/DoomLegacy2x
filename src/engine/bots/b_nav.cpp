// Emacs style mode select -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief The ways through a map for bots that must get to a certain place.

#include <algorithm>
#include <cmath>
#include <functional>
#include <queue>
#include <set>

#include "b_nav.h"

#include "command.h"
#include "cvars.h"
#include "g_actor.h"
#include "g_blockmap.h"
#include "g_game.h"
#include "g_map.h"
#include "p_maputl.h"
#include "p_setup.h"
#include "p_spec.h"
#include "r_defs.h"
#include "safe/bytes.h"

static const int DX[8] = {1, 1, 0, -1, -1, -1, 0, 1};
static const int DY[8] = {0, 1, 1, 1, 0, -1, -1, -1};
static const int TALL = 56;
static const float SHOULDER = 16.5f; ///< a gap of just 32 only lets in who stands exactly right

//====================================================
//   Can somebody walk along a line?
//====================================================

/// The tags of the lifts and other moving floors of the map that is being looked at.
static std::set<int> lifts;

/// What moves only when somebody does something elsewhere is the last thing to count on.
static const int ELSEWHERE = 4000;

/// A walk in progress: PathTraverse meets the lines in their order.
static struct Walk
{
    const sector_t *in;    ///< where it is now
    int step;              ///< how high it can go up
    int cost;              ///< for doors and lifts
    const line_t *teleport;
    int needs;             ///< the tag of what must be moved from elsewhere
    bool now;              ///< as it is at the moment, and not as it could be
} walk;

static bool MovesLift(const line_t *l)
{
    return (l->special >= 60 && l->special <= 65) || l->special == 203 || l->special == 206 ||
           (l->special >= GenLiftBase && l->special < GenLockedBase);
}

static bool MovesFloor(const line_t *l)
{
    return MovesLift(l) || (l->special >= 20 && l->special <= 28) || l->special == 35 || l->special == 36 ||
           (l->special >= 66 && l->special <= 68) || l->special == 200 || l->special >= GenFloorBase;
}

static bool IsLift(const sector_t *s)
{
    return s->tag && lifts.count(s->tag);
}

static bool MeetsLine(intercept_t *in)
{
    if (!in->isaline)
    {
        // a column or a torch, not somebody
        const Actor *a = in->thing;
        return !(a->flags & MF_SOLID) || (a->flags & MF_SHOOTABLE);
    }
    const line_t *l = in->line;
    if (!(l->flags & ML_TWOSIDED) || (l->flags & ML_BLOCKING) || !l->frontsector || !l->backsector)
        return false;
    if (l->frontsector == l->backsector && !l->special)
        return true;
    const bool front = walk.in == l->frontsector && (l->frontsector != l->backsector || !P_PointOnLineSide(trace.start.x, trace.start.y, l));
    const sector_t *to = front ? l->backsector : l->frontsector;

    if ((l->special == 70 || l->special == 71) && front && GET_SPAC(l->flags) == SPAC_CROSS)
    {
        walk.teleport = l;
        return false; // the walk ends here
    }
    const int rise = (to->floorheight - walk.in->floorheight).floor();
    if (rise > walk.step)
    {
        if (!IsLift(to) && !IsLift(walk.in))
            return false;
        if (walk.now)
            return false;
        if (MovesLift(l))
            walk.cost += 100;
        else
        {
            walk.cost += ELSEWHERE;
            walk.needs = IsLift(to) ? to->tag : walk.in->tag;
        }
    }
    else if (rise > 24)
        walk.cost += 600; // a jump: they often take several tries, so any other way is better
    const int room = (std::min(to->ceilingheight, walk.in->ceilingheight) - std::max(to->floorheight, walk.in->floorheight)).floor();
    if (room < TALL && !IsLift(to) && !IsLift(walk.in))
    {
        const bool door = (l->special >= 10 && l->special <= 13) || l->special == 202 ||
                          (l->special >= GenLockedBase && l->special < GenCeilingBase);
        if (!door && !to->tag && !walk.in->tag)
        {
            // the inside of a door: its other face opens it
            if (walk.in->ceilingheight > walk.in->floorheight)
                return false;
        }
        if (walk.now && !door && (to->tag || walk.in->tag))
            return false;
        if (!door && (to->tag || walk.in->tag))
            walk.needs = to->tag ? to->tag : walk.in->tag;
        walk.cost += door || !walk.needs ? 10 : ELSEWHERE;
    }
    walk.in = to;
    return true;
}

/// Down the middle and at both shoulders.  \p things: columns too.
static bool CanWalk(Map *m, fixed_t x, fixed_t y, fixed_t tx, fixed_t ty, bool things, int *cost = NULL, bool now = false)
{
    walk.now = now;
    walk.needs = 0;
    const float dx = (tx - x).Float(), dy = (ty - y).Float(), len = sqrtf(dx * dx + dy * dy);
    if (len < 1)
        return true;
    const fixed_t sx = fixed_t(-dy / len * SHOULDER), sy = fixed_t(dx / len * SHOULDER);
    walk.cost = 0;
    walk.teleport = NULL;
    walk.step = cv_allowjump.value ? 40 : 24;
    int most = 0;
    for (int side : {0, 1, -1})
    {
        // the grid lies on the borders of the blockmap, where a trace can miss a line
        const fixed_t ox = 0.3f, oy = 0.2f;
        const vec_t<fixed_t> a(x + sx * side + ox, y + sy * side + oy, 0), b(tx + sx * side + ox, ty + sy * side + oy, 0);
        walk.in = m->GetSubsector(a.x, a.y)->sector;
        walk.cost = 0;
        if (!m->blockmap->PathTraverse(a, b, things ? PT_ADDLINES | PT_ADDTHINGS : PT_ADDLINES, MeetsLine))
            return false;
        most = std::max(most, walk.cost);
    }
    // nothing between the shoulders at the end
    walk.in = m->GetSubsector(tx + sx, ty + sy)->sector;
    if (!m->blockmap->PathTraverse(vec_t<fixed_t>(tx + sx, ty + sy, 0), vec_t<fixed_t>(tx - sx, ty - sy, 0), PT_ADDLINES, MeetsLine) &&
        !walk.teleport)
        return false;
    walk.teleport = NULL;
    if (cost)
        *cost = most;
    return true;
}

//====================================================
//   The spots
//====================================================

int BotNav::Cell(int gx, int gy) const
{
    return gx < 0 || gy < 0 || gx >= columns || gy >= rows ? int(NOWHERE) : gx * rows + gy;
}

int BotNav::Add(int gx, int gy)
{
    const int c = Cell(gx, gy);
    if (c == NOWHERE)
        return NOWHERE;
    if (grid[c] == NOWHERE)
    {
        grid[c] = int(spots.size());
        spots.push_back(Spot{gx, gy, fixed_t(left + gx * GRID), fixed_t(bottom + gy * GRID), {}});
    }
    return grid[c];
}

/// The first spot around a place that can be walked to.
int BotNav::AddNear(fixed_t x, fixed_t y)
{
    const int gx = (x.floor() - left) / GRID, gy = (y.floor() - bottom) / GRID;
    for (int i : {0, 1})
        for (int j : {0, 1})
            if (Cell(gx + i, gy + j) != NOWHERE &&
                CanWalk(mp, x, y, fixed_t(left + (gx + i) * GRID), fixed_t(bottom + (gy + j) * GRID), false))
                return Add(gx + i, gy + j);
    return Add(gx, gy);
}

/// Where a teleporter leads.
static bool Exit(Map *m, const line_t *l, vec_t<fixed_t> &to)
{
    const int tag = l->tag ? l->tag : l->args[0];
    int type = l->special == 71 ? int(TP_toTID) : l->args[1], flags = 0;
    if (l->special == 70 && l->doomspecial)
        UnpackDoomTeleport(l->args[1], type, flags);
    if (type == TP_toTID)
    {
        Map::Iterate_TID iter(m, tag);
        if (iter.Count() <= 0)
            return false;
        if (const Actor *a = iter.Next())
        {
            to = a->pos;
            return true;
        }
        return false;
    }
    if (type == TP_toThingInSector)
    {
        for (int i = -1; (i = m->FindSectorFromTag(tag, i)) >= 0;)
            for (Actor *a = m->sectors[i].thinglist; a; a = a->snext)
            {
                const DActor *d = a->Inherits<DActor>();
                if (d && d->type == MT_TELEPORTMAN)
                {
                    to = a->pos;
                    return true;
                }
            }
        return false;
    }
    int n = -1;
    while (const line_t *o = m->FindLineFromID(tag, &n))
        if (o != l)
        {
            to = vec_t<fixed_t>((o->v1->x + o->v2->x) / 2, (o->v1->y + o->v2->y) / 2, 0);
            return true;
        }
    return false;
}

void BotNav::Explore(size_t from)
{
    for (size_t i = from; i < spots.size(); i++)
        for (int d = 0; d < 8; d++)
        {
            const Spot s = spots[i];
            const int gx = s.gx + DX[d], gy = s.gy + DY[d];
            if (Cell(gx, gy) == NOWHERE)
                continue;
            const fixed_t x = fixed_t(left + gx * GRID), y = fixed_t(bottom + gy * GRID);
            int cost = 0, to = NOWHERE, through = -1, needs = 0;
            if (CanWalk(mp, s.x, s.y, x, y, true, &cost))
            {
                needs = walk.needs;
                to = Add(gx, gy);
                const int hurts = mp->GetSubsector(x, y)->sector->damage & dt_DAMAGEMASK;
                cost += (d & 1 ? 45 : 32) + (hurts ? 100 : 0);
            }
            else if (walk.teleport)
            {
                vec_t<fixed_t> exit;
                if (Exit(mp, walk.teleport, exit))
                {
                    to = AddNear(exit.x, exit.y);
                    cost = 64;
                    through = d;
                }
            }
            if (to != NOWHERE)
                spots[i].links.push_back(Link{to, cost, through, needs});
        }
}

BotNav::BotNav(Map *m)
{
    mp = m;
    int right = -32768, top = -32768;
    left = bottom = 32767;
    for (int i = 0; i < m->numvertexes; i++)
    {
        left = std::min(left, m->vertexes[i].x.floor());
        right = std::max(right, m->vertexes[i].x.floor());
        bottom = std::min(bottom, m->vertexes[i].y.floor());
        top = std::max(top, m->vertexes[i].y.floor());
    }
    // on the multiples of the grid, where the middle of most corridors is
    left = int(std::floor(left / float(GRID))) * GRID;
    bottom = int(std::floor(bottom / float(GRID))) * GRID;
    columns = (right - left) / GRID + 2;
    rows = (top - bottom) / GRID + 2;
    grid.assign(size_t(columns) * rows, int(NOWHERE));

    lifts.clear();
    for (int i = 0; i < m->numlines; i++)
    {
        const line_t &l = m->lines[i];
        if (MovesFloor(&l))
            lifts.insert(l.tag);
    }

    auto start = [&](const mapthing_t *t) {
        const size_t n = spots.size();
        AddNear(fixed_t(t->x), fixed_t(t->y));
        Explore(n);
    };
    for (int side : {sides::BLUE, sides::RED})
    {
        for (const mapthing_t *t : m->teamstarts[side])
            start(t);
        if (m->flagspots[side])
            start(m->flagspots[side]);
    }
    for (const mapthing_t *t : m->dmstarts)
        start(t);
    for (auto &p : m->playerstarts)
        start(p.second);

    for (int i = 0; i < m->numlines; i++)
    {
        const line_t &l = m->lines[i];
        const bool boom = l.special >= GenCrusherBase;
        if (!l.tag || !l.special || (boom ? (l.special & 6) != SwitchOnce : GET_SPAC(l.flags) != SPAC_USE))
            continue;
        const float dx = l.dx.Float(), dy = l.dy.Float(), len = max(1.0f, sqrtf(dx * dx + dy * dy));
        Switch s;
        s.tag = l.tag;
        s.at = vec_t<fixed_t>((l.v1->x + l.v2->x) / 2, (l.v1->y + l.v2->y) / 2, 0);
        // the front is at the right hand
        s.before = vec_t<fixed_t>(s.at.x + fixed_t(dy / len * 28), s.at.y - fixed_t(dx / len * 28), 0);
        s.spot = SpotAt(s.before);
        if (s.spot != NOWHERE)
            switches.push_back(s);
    }

    back.resize(spots.size());
    for (size_t i = 0; i < spots.size(); i++)
        for (const Link &l : spots[i].links)
            back[l.to].push_back(std::make_pair(int(i), l.cost));
    FindOpens();
}

int BotNav::SpotAt(const vec_t<fixed_t> &pos) const
{
    int best = NOWHERE, closest = FAR_AWAY;
    const int px = pos.x.floor(), py = pos.y.floor(), gx = (px - left) / GRID, gy = (py - bottom) / GRID;
    for (int i = gx - 2; i <= gx + 3; i++)
        for (int j = gy - 2; j <= gy + 3; j++)
        {
            const int c = Cell(i, j);
            if (c == NOWHERE || grid[c] == NOWHERE)
                continue;
            const int dx = left + i * GRID - px, dy = bottom + j * GRID - py;
            int away = dx * dx + dy * dy;
            if (away < closest && !CanWalk(mp, spots[grid[c]].x, spots[grid[c]].y, pos.x, pos.y, false))
                away += 1000000; // rather one it can be reached from
            if (away < closest)
            {
                closest = away;
                best = grid[c];
            }
        }
    return best;
}

const std::vector<int> &BotNav::Distances(int to)
{
    for (auto f = fields.begin(); f != fields.end(); ++f)
        if (f->to == to)
        {
            fields.splice(fields.begin(), fields, f);
            return fields.front().dist;
        }
    if (fields.size() >= 24)
        fields.pop_back();
    fields.push_front(Field{to, std::vector<int>(spots.size(), int(FAR_AWAY))});
    std::vector<int> &dist = fields.front().dist;

    typedef std::pair<int, int> Open; // distance, spot
    std::priority_queue<Open, std::vector<Open>, std::greater<Open>> open;
    dist[to] = 0;
    open.push(Open(0, to));
    while (!open.empty())
    {
        const Open o = open.top();
        open.pop();
        if (o.first > dist[o.second])
            continue;
        for (const auto &b : back[o.second])
        {
            const int d = o.first + b.second;
            if (d < dist[b.first])
            {
                dist[b.first] = d;
                open.push(Open(d, b.first));
            }
        }
    }
    return dist;
}

void BotNav::FindOpens()
{
    // each that is opened may lead to the next.  What opens when monsters die does not count
    for (size_t before = 1; !spots.empty() && before != opens.size();)
    {
        before = opens.size();
        const std::vector<int> dist = Walks(0, false, true);
        for (int i = 0; i < mp->numlines; i++)
        {
            const line_t *l = safe::item(mp->lines, mp->numlines, i);
            if (!l->special || !l->tag || opens.count(l->tag))
                continue;
            const int at = SpotAt(vec_t<fixed_t>((l->v1->x + l->v2->x) / 2, (l->v1->y + l->v2->y) / 2, 0));
            if (at == NOWHERE || dist.at(at) != FAR_AWAY)
                opens.insert(l->tag);
        }
    }
}

std::vector<int> BotNav::Walks(int from, bool backwards, bool elsewhere) const
{
    std::vector<std::vector<std::pair<int, int>>> links(spots.size());
    for (size_t i = 0; i < spots.size(); i++)
        for (const Link &l : spots[i].links)
            if (!l.needs || (elsewhere && opens.count(l.needs)) || (elsewhere && game.mode == gm_hexen)) // where scripts do it
                links[backwards ? l.to : int(i)].push_back(std::make_pair(backwards ? int(i) : l.to, l.cost));
    std::vector<int> dist(spots.size(), int(FAR_AWAY));
    typedef std::pair<int, int> Open; // distance, spot
    std::priority_queue<Open, std::vector<Open>, std::greater<Open>> open;
    dist[from] = 0;
    open.push(Open(0, from));
    while (!open.empty())
    {
        const Open o = open.top();
        open.pop();
        if (o.first > dist[o.second])
            continue;
        for (const auto &l : links[o.second])
            if (o.first + l.second < dist[l.first])
            {
                dist[l.first] = o.first + l.second;
                open.push(Open(dist[l.first], l.first));
            }
    }
    return dist;
}

bool BotNav::Reaches(Map *m, const vec_t<fixed_t> &from, const vec_t<fixed_t> &to)
{
    return CanWalk(m, from.x, from.y, to.x, to.y, true, NULL, true);
}

std::vector<int> BotNav::Way(int from, int to)
{
    const std::vector<int> &dist = Distances(to);
    std::vector<int> way;
    if (dist.at(from) == FAR_AWAY)
        return way;
    int at = from;
    way.push_back(at);
    while (at != to && way.size() <= spots.size())
    {
        const Link *l = Best(at, dist);
        if (!l)
            break;
        at = l->to;
        way.push_back(at);
    }
    return way;
}

vec_t<fixed_t> BotNav::Pos(int spot) const
{
    const fixed_t x = spots.at(spot).x, y = spots.at(spot).y;
    return vec_t<fixed_t>(x, y, mp->GetSubsector(x, y)->sector->FloorAt(x, y));
}

int BotNav::Room(Map *m, const vec_t<fixed_t> &pos, int reach)
{
    const sector_t *s = m->GetSubsector(pos.x, pos.y)->sector;
    int n = 0;
    for (int d = 0; d < 8; d++)
    {
        const int away = d & 1 ? reach * 7 / 10 : reach;
        const fixed_t x = pos.x + fixed_t(DX[d] * away), y = pos.y + fixed_t(DY[d] * away);
        const sector_t *t = m->GetSubsector(x, y)->sector;
        const int rise = (t->floorheight - s->floorheight).floor();
        n += rise >= -24 && rise <= 24 && !(t->damage & dt_DAMAGEMASK) && CanWalk(m, pos.x, pos.y, x, y, true, NULL, true);
    }
    return n;
}

int BotNav::First(const vec_t<fixed_t> &from, const std::vector<int> &dist) const
{
    // the best way to begin among the spots around
    int at = NOWHERE, least = FAR_AWAY;
    const int px = from.x.floor(), py = from.y.floor(), gx = (px - left) / GRID, gy = (py - bottom) / GRID;
    for (int i = gx - 1; i <= gx + 2; i++)
        for (int j = gy - 1; j <= gy + 2; j++)
        {
            const int c = Cell(i, j);
            if (c == NOWHERE || grid[c] == NOWHERE || dist[grid[c]] == FAR_AWAY)
                continue;
            const Spot &s = spots[grid[c]];
            int d = dist[grid[c]] + int(hypotf(float(left + i * GRID - px), float(bottom + j * GRID - py)));
            if (d < least && !CanWalk(mp, from.x, from.y, s.x, s.y, false))
                d += 100000; // only if there is nothing better
            if (d < least)
            {
                least = d;
                at = grid[c];
            }
        }
    return at;
}

const BotNav::Link *BotNav::Best(int spot, const std::vector<int> &dist) const
{
    const Link *best = NULL;
    for (const Link &l : spots[spot].links)
        if (dist[l.to] < FAR_AWAY && dist[l.to] + l.cost <= dist[spot] && (!best || dist[l.to] + l.cost < dist[best->to] + best->cost))
            best = &l;
    return best;
}

int BotNav::Closed(const vec_t<fixed_t> &from, const std::vector<int> &dist) const
{
    int at = First(from, dist);
    for (size_t n = 0; at != NOWHERE && dist[at] > 0 && n < spots.size(); n++)
    {
        const Link *l = Best(at, dist);
        if (!l)
            break;
        const Spot &a = spots[at], &b = spots[l->to];
        if (l->needs && !CanWalk(mp, a.x, a.y, b.x, b.y, false, NULL, true))
            return l->needs;
        at = l->to;
    }
    return 0;
}

const BotNav::Switch *BotNav::SwitchFor(int tag, const vec_t<fixed_t> &from, int tries)
{
    std::vector<std::pair<int, const Switch *>> found;
    for (const Switch &s : switches)
        if (s.tag == tag)
        {
            const std::vector<int> &dist = Distances(s.spot);
            const int at = First(from, dist);
            // not one that is behind something closed itself
            if (at != NOWHERE && dist[at] < ELSEWHERE)
                found.push_back(std::make_pair(dist[at], &s));
        }
    if (found.empty())
        return NULL;
    std::sort(found.begin(), found.end());
    return found[tries % found.size()].second;
}

bool BotNav::Next(const vec_t<fixed_t> &from, const std::vector<int> &dist, vec_t<fixed_t> &to) const
{
    int at = First(from, dist);
    if (at == NOWHERE)
        return false;
    to = vec_t<fixed_t>(spots[at].x, spots[at].y, 0);
    for (int n = 0; n < 12; n++)
    {
        const Link *next = Best(at, dist);
        if (!next)
            break;
        const Spot &s = spots[at];
        if (next->through >= 0)
        {
            // stand before it, then go through
            if (P_XYdist(from, to) < 24 || CanWalk(mp, from.x, from.y, s.x, s.y, false))
            {
                const vec_t<fixed_t> in(fixed_t(left + (s.gx + 2 * DX[next->through]) * GRID), fixed_t(bottom + (s.gy + 2 * DY[next->through]) * GRID), 0);
                if (P_XYdist(from, vec_t<fixed_t>(s.x, s.y, 0)) < 40)
                    to = in;
                else
                    to = vec_t<fixed_t>(s.x, s.y, 0);
            }
            break;
        }
        const Spot &e = spots[next->to];
        if (!CanWalk(mp, from.x, from.y, e.x, e.y, true))
        {
            // the link is good, though perhaps not from a step beside the spot
            if (n == 0 && P_XYdist(from, to) < 20)
                to = vec_t<fixed_t>(e.x, e.y, 0);
            break;
        }
        at = next->to;
        to = vec_t<fixed_t>(e.x, e.y, 0);
    }
    return true;
}

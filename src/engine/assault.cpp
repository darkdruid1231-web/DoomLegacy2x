// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Assault: where the goals of a level are, its rounds, and where everybody comes back.
///
/// All of it happens within a tic of the map, from what every machine of a netgame has.

#include "assault.h"

#include <climits>
#include <cstdlib>
#include <string>

#include "doomdef.h"
#include "b_nav.h"
#include "chat.h"
#include "command.h"
#include "cvars.h"
#include "g_actor.h"
#include "g_game.h"
#include "g_map.h"
#include "g_pawn.h"
#include "g_player.h"
#include "g_team.h"
#include "info.h"
#include "p_maputl.h"
#include "p_spec.h"
#include "r_defs.h"
#include "sounds.h"
#include "tables.h"

namespace assault
{

Story story;

bool On()
{
    return cv_deathmatch.value && cv_teamplay.value == sides::TEAMPLAY && cv_assault.value;
}

static vec_t<fixed_t> Floor(Map *m, fixed_t x, fixed_t y)
{
    return vec_t<fixed_t>(x, y, m->GetSubsector(x, y)->sector->FloorAt(x, y));
}

static vec_t<fixed_t> PlaceOf(Map *m, const mapthing_t *t)
{
    vec_t<fixed_t> p = Floor(m, fixed_t(t->x), fixed_t(t->y));
    p.z += fixed_t(int(t->height));
    return p;
}

static Start StartAt(const mapthing_t *t)
{
    Start s;
    s.x = t->x;
    s.y = t->y;
    s.height = t->height;
    s.angle = t->angle;
    return s;
}

/// On dry ground, looking at a place.
static Start StartAt(const vec_t<fixed_t> &pos, const vec_t<fixed_t> &at)
{
    Start s;
    s.x = pos.x.floor();
    s.y = pos.y.floor();
    s.angle = int((R_PointToAngle2(pos.x, pos.y, at.x, at.y) >> 16) * 45 / 8192) / 45 * 45;
    return s;
}

static bool IsExit(const line_t &l)
{
    return l.special == 243 || l.special == 244 || l.special == 74 || l.special == 75;
}

/// The spot where the level is left, or the one farthest away on a level that ends in some other way.
static int Exit(Map *m, const BotNav &nav, const std::vector<int> &away)
{
    int best = BotNav::NOWHERE;
    bool secret = true;
    for (int i = 0; i < m->numlines; i++)
    {
        const line_t &l = m->lines[i];
        if (!IsExit(l) || (best != BotNav::NOWHERE && l.special == 244))
            continue;
        const float dx = l.dx.Float(), dy = l.dy.Float(), len = max(1.0f, sqrtf(dx * dx + dy * dy));
        // the front is at the right hand
        const vec_t<fixed_t> before((l.v1->x + l.v2->x) / 2 + fixed_t(dy / len * 40), (l.v1->y + l.v2->y) / 2 - fixed_t(dx / len * 40), 0);
        const int spot = nav.SpotAt(before);
        if (spot == BotNav::NOWHERE || away[spot] == BotNav::FAR_AWAY)
            continue;
        if (best == BotNav::NOWHERE || (secret && l.special != 244))
        {
            best = spot;
            secret = l.special == 244;
        }
    }
    if (best != BotNav::NOWHERE)
        return best;
    for (int i = 0; i < nav.NumSpots(); i++)
        if (away[i] != BotNav::FAR_AWAY && (best == BotNav::NOWHERE || away[i] > away[best]))
            best = i;
    return best;
}

/// How good a place is for a ring.
static int Room(Map *m, const vec_t<fixed_t> &pos)
{
    return (m->GetSubsector(pos.x, pos.y)->sector->damage & dt_DAMAGEMASK) ? -1 : BotNav::Room(m, pos, 64);
}

/// The goals of a level that does not mark any: along the way to its exit.
static std::vector<vec_t<fixed_t>> FindGoals(Map *m, BotNav &nav, const vec_t<fixed_t> &from)
{
    std::vector<vec_t<fixed_t>> goals;
    const int start = nav.SpotAt(from);
    if (start == BotNav::NOWHERE)
        return goals;
    const std::vector<int> now = nav.Walks(start, false, false);
    std::vector<int> away = now;
    int exit = Exit(m, nav, away);
    // rather the exit, also if something has to be opened first
    const std::vector<int> all = nav.Walks(start, false, true);
    const int real = Exit(m, nav, all);
    if (real != exit && real != BotNav::NOWHERE && all[real] >= away[exit])
    {
        away = all;
        exit = real;
    }
    // the widest place close by, as many exits are in a closet
    const std::vector<int> back = nav.Walks(exit, true, true);
    int last = exit, room = Room(m, nav.Pos(exit)) * 40;
    for (int i = 0; i < nav.NumSpots(); i++)
        if (back[i] <= 200 && away[i] != BotNav::FAR_AWAY && Room(m, nav.Pos(i)) * 40 - back[i] > room)
        {
            last = i;
            room = Room(m, nav.Pos(i)) * 40 - back[i];
        }

    std::vector<int> way = nav.Way(start, last);
    if (int(way.size()) < cv_assaultgoals.value * 14)
    {
        // the exit is next to the start, mostly behind a door that wants a key: around through the level, as end
        // as it goes without opening anything, or else farther
        for (const std::vector<int> &dist : {now, all})
        {
            int end = start;
            for (int i = 0; i < nav.NumSpots(); i++)
                if (dist[i] != BotNav::FAR_AWAY && dist[i] > dist[end] && back[i] != BotNav::FAR_AWAY)
                    end = i;
            const std::vector<int> out = nav.Way(start, end), home = nav.Way(end, last);
            if (out.size() + home.size() <= way.size() || out.empty() || home.empty())
                continue;
            way = out;
            way.insert(way.end(), home.begin() + 1, home.end());
            if (int(way.size()) >= cv_assaultgoals.value * 28)
                break;
        }
    }
    const int steps = way.size();
    const int want = min(cv_assaultgoals.value, max(1, steps / 14));
    int after = 0;
    for (int n = 1; n < want; n++)
    {
        const int mid = steps * n / want, reach = steps / want * 2 / 5;
        int best = -1, most = INT_MIN;
        for (int i = max(after + 7, mid - reach); i <= mid + reach && i < steps; i++)
        {
            const vec_t<fixed_t> pos = nav.Pos(way[i]);
            bool apart = P_XYdist(pos, nav.Pos(last)) >= 4 * dom::RING && P_XYdist(pos, from) >= 4 * dom::RING;
            for (const vec_t<fixed_t> &g : goals)
                apart &= P_XYdist(pos, g) >= 4 * dom::RING;
            const int good = Room(m, pos) * 8 - abs(i - mid);
            if (apart && good > most)
            {
                most = good;
                best = i;
            }
        }
        if (best < 0)
            continue;
        after = best;
        goals.push_back(nav.Pos(way[best]));
    }
    goals.push_back(nav.Pos(last));
    return goals;
}

/// Where the defenders of a goal come back: a run away from it, and not where the attackers come from.
static Start FindDefence(Map *m, BotNav &nav, const vec_t<fixed_t> &from, const vec_t<fixed_t> &goal)
{
    const int there = nav.SpotAt(goal), attack = nav.SpotAt(from);
    if (there == BotNav::NOWHERE || attack == BotNav::NOWHERE)
        return StartAt(goal, from);
    const std::vector<int> to = nav.Walks(there, true, false), away = nav.Walks(attack, false, true);
    int best = there, least = INT_MAX;
    for (int i = 0; i < nav.NumSpots(); i++)
    {
        if (to[i] == BotNav::FAR_AWAY || to[i] > 4000)
            continue;
        // not within reach of it either, unless there is nothing else
        int bad = abs(to[i] - 1400) + max(0, 500 - to[i]) * 6;
        if (away[i] != BotNav::FAR_AWAY && away[i] < away[there])
            bad += 1000 + away[there] - away[i]; // on their way
        if (bad >= least)
            continue;
        const int room = Room(m, nav.Pos(i));
        bad += room < 0 ? 3000 : (8 - room) * 60;
        if (bad < least)
        {
            least = bad;
            best = i;
        }
    }
    return StartAt(nav.Pos(best), goal);
}

/// Shuts or opens what closes the way: the sectors with a mark for <goal>, 0 for the start.
static bool MoveGates(Map *m, int goal, bool open)
{
    bool any = false;
    for (const mapthing_t *t : m->gatespots)
    {
        if (t->tid != goal)
            continue;
        any = true;
        sector_t *s = m->GetSubsector(fixed_t(t->x), fixed_t(t->y))->sector;
        if (s->Active(sector_t::ceiling_special) || (!open && s->ceilingheight <= s->floorheight))
            continue;
        if (open && s->ceilingheight >= s->FindLowestCeilingSurrounding() - 4)
            continue;
        new vdoor_t(m, open ? vdoor_t::Open : vdoor_t::Close, s, fixed_t(open ? 4 : 64), 0);
    }
    return any;
}

static std::string GoalName(int n)
{
    return "goal " + std::to_string(n + 1);
}

} // namespace assault

using namespace assault;

void Map::StartAssault()
{
    story = Story();
    if (!assault::On())
        return;
    Match &a = match;
    a = Match();
    const mapthing_t *first = NULL;
    if (!playerstarts.empty())
        first = playerstarts.begin()->second;
    else if (!dmstarts.empty())
        first = dmstarts.front();
    if (!first)
        return;
    vec_t<fixed_t> from = PlaceOf(this, first);

    std::vector<vec_t<fixed_t>> goals;
    for (const mapthing_t *t : goalspots)
        if (t)
            goals.push_back(PlaceOf(this, t));
    const bool marked = !goals.empty();
    bool starts = marked;
    for (size_t i = 0; i < goals.size(); i++)
        starts &= defendspots[i] != NULL;
    if (!starts)
    {
        BotNav nav(this);
        if (!marked)
        {
            goals = FindGoals(this, nav, from);
            // from a start that is shut in, as in some levels of Hexen, rather begin at another
            std::vector<const mapthing_t *> others(dmstarts.begin(), dmstarts.end());
            for (const auto &i : playerstarts)
                others.push_back(i.second);
            for (size_t i = 0; i < others.size() && goals.size() < size_t(cv_assaultgoals.value); i++)
            {
                const std::vector<vec_t<fixed_t>> g = FindGoals(this, nav, PlaceOf(this, others[i]));
                if (g.size() <= goals.size())
                    continue;
                goals = g;
                first = others[i];
                from = PlaceOf(this, first);
            }
        }
        for (size_t i = 0; i < goals.size(); i++)
            a.defend.push_back(FindDefence(this, nav, i ? goals[i - 1] : from, goals[i]));
    }
    else
        for (size_t i = 0; i < goals.size(); i++)
            a.defend.push_back(StartAt(defendspots[i]));
    if (goals.empty())
    {
        CONS_Printf("There is no way through this level: frags count.\n");
        return;
    }
    a.begin = StartAt(first);
    for (const vec_t<fixed_t> &g : goals)
    {
        a.goals.push_back(dom::Post());
        a.goals.back().pos = g;
        dom::Stand(this, a.goals.back());
    }
    for (const mapthing_t *t : gatespots)
        a.gate |= t->tid == 0;
    AssaultRound(0);
    for (size_t i = 0; i < goals.size(); i++)
        CONS_Printf("Goal %d is at (%d, %d)\n", int(i + 1), goals[i].x.floor(), goals[i].y.floor());
}

/// Everybody to the beginning.
void Map::AssaultRound(int round)
{
    Match &a = match;
    a.round = round;
    a.phase = READY;
    a.next = a.used = 0;
    a.clock = cv_assaultready.value * TICRATE;
    a.back.clear();
    for (dom::Post &g : a.goals)
    {
        g.owner = a.Defender();
        g.taker = sides::EITHER;
        g.work = 0;
    }
    for (size_t i = 0; i <= a.goals.size(); i++)
        MoveGates(this, i, false);
    if (!round)
        return;
    for (PlayerInfo *p : players)
    {
        if (!p->pawn || p->spectator || p->playerstate != PST_INMAP)
            continue;
        if (!(p->pawn->flags & MF_CORPSE))
        {
            // not as a body that lies around
            p->pawn->player = NULL;
            p->pawn->Remove();
            p->pawn = NULL;
        }
        RebornPlayer(p);
    }
    while (!itemrespawnqueue.empty())
    {
        if (mapthing_t *t = itemrespawnqueue.front())
            t->ai->Spawn(this, t, false);
        itemrespawnqueue.pop_front();
        itemrespawntime.pop_front();
    }
}

bool Map::MayComeBack(const PlayerInfo *p) const
{
    if (!match.On())
        return true;
    const auto i = match.back.find(p->number);
    return match.phase != CHANGE && match.phase != OVER && (i == match.back.end() || int(maptic) >= i->second);
}

void Map::AssaultFell(const PlayerInfo *p, PlayerInfo *by)
{
    Match &a = match;
    if (!a.On() || a.phase != FIGHT)
        return;
    a.back[p->number] = maptic + (p->team == a.Attacker() ? int(BACK) : cv_assaultwait.value * TICRATE);
    // an attacker at work is one that has been stopped
    if (by && by->team != p->team && p->team == a.Attacker() && InRing(p, a.goals[a.next]))
        by->returns++;
}

bool Map::InRing(const PlayerInfo *p, const dom::Post &post) const
{
    if (!p->pawn || P_XYdist(p->pawn->pos, post.pos) > dom::RING)
        return false;
    const int up = (p->pawn->pos.z - post.pos.z).floor();
    return up >= -dom::LOW && up <= dom::HIGH;
}

/// At the place of their side, or somewhere around it that they could walk to.
bool Map::AssaultRespawn(PlayerInfo *p)
{
    const Match &a = match;
    if (!sides::Real(p->team))
        return false;
    Start s = a.begin;
    if (p->team == a.Defender())
        s = a.defend[min<size_t>(a.next, a.defend.size() - 1)];
    else if (a.next > 0)
        s = StartAt(a.goals[a.next - 1].pos, a.goals[min<size_t>(a.next, a.goals.size() - 1)].pos);
    mapthing_t base = mapthing_t();
    base.x = s.x;
    base.y = s.y;
    base.height = s.height;
    base.angle = s.angle;
    const vec_t<fixed_t> middle(fixed_t(s.x), fixed_t(s.y), 0);
    const int ground = GetSubsector(middle.x, middle.y)->sector->floorheight.floor();
    for (int i = 0; i < 49; i++)
    {
        // a square that grows, 40 from one to the next
        static const int order[7] = {0, 1, -1, 2, -2, 3, -3};
        int ring = 0;
        while ((2 * ring + 1) * (2 * ring + 1) <= i)
            ring++;
        int n = i - (ring ? (2 * ring - 1) * (2 * ring - 1) : 0), dx = 0, dy = 0;
        for (int gx : order)
            for (int gy : order)
                if (max(abs(gx), abs(gy)) == ring && n-- == 0)
                {
                    dx = gx;
                    dy = gy;
                }
        mapthing_t at = base;
        at.x = base.x + dx * 40;
        at.y = base.y + dy * 40;
        const vec_t<fixed_t> there(fixed_t(at.x), fixed_t(at.y), 0);
        const sector_t *sec = GetSubsector(there.x, there.y)->sector;
        if (i && (abs(sec->floorheight.floor() - ground) > 24 || (sec->damage & dt_DAMAGEMASK) || !BotNav::Reaches(this, middle, there)))
            continue;
        if (!RavenSpotFree(&at, &at))
            continue;
        SpawnPlayer(p, &at);
        p->pawn->spawnpoint = NULL; // not one of the map's starts
        return true;
    }
    SpawnPlayer(p, &base); // probably within someone
    p->pawn->spawnpoint = NULL;
    return true;
}

void Map::AssaultHold(PlayerPawn *w) const
{
    const Match &a = match;
    if (!a.On() || a.phase != READY || a.gate || !w->player || w->player->team != a.Attacker())
        return;
    const vec_t<fixed_t> home(fixed_t(a.begin.x), fixed_t(a.begin.y), 0);
    if (P_XYdist(w->pos, home) < LEASH + 40 * 3)
        return;
    // they can always go back
    const float dx = (w->pos.x - home.x).Float(), dy = (w->pos.y - home.y).Float();
    if (dx * w->vel.x.Float() + dy * w->vel.y.Float() > 0)
        w->vel.x = w->vel.y = 0;
}

void Map::AssaultTicker()
{
    Match &a = match;
    if (!a.On())
        return;
    const int attacker = a.Attacker(), defender = a.Defender();
    auto tell = [](const std::string &s, int sound) { ctf::Tell({{s, -1}}, sound); };
    const std::string attackers = sides::Name(attacker);

    // doors that somebody stood in
    if (a.phase == READY && maptic % TICRATE == 0)
        for (size_t i = 0; i <= a.goals.size(); i++)
            MoveGates(this, i, false);

    if (a.phase == READY && --a.clock <= 0)
    {
        a.phase = FIGHT;
        MoveGates(this, 0, true);
        const int full = cv_assaulttime.value * 60 * TICRATE * int(a.goals.size());
        const Done &first = a.done[0];
        a.clock = a.round && first.goals == int(a.goals.size()) ? first.at[first.goals - 1] : full;
        tell(a.gate ? "The gate is open: " + attackers + " attacks" : attackers + " attacks", sfx_keyup);
    }
    else if (a.phase == FIGHT)
    {
        a.used++;
        a.clock = max(0, a.clock - 1);
        dom::Post &g = a.goals[a.next];
        std::array<std::vector<PlayerInfo *>, sides::NUM_SIDES> in;
        for (PlayerInfo *p : players)
            if (ctf::Alive(p, this) && sides::Real(p->team) && InRing(p, g))
                in[p->team].push_back(p);
        const int whole = Whole(cv_assaulttake.value);
        const bool fresh = g.taker == sides::EITHER;
        const bool taken = Work(g.work, in[attacker].size(), in[defender].size(), whole);
        g.taker = g.work > 0 ? attacker : int(sides::EITHER);
        if (fresh && g.taker != sides::EITHER && !taken)
            tell(attackers + " is taking " + GoalName(a.next), sfx_keyup);
        Done &d = a.done[a.round];
        if (taken)
        {
            g.owner = attacker;
            g.taker = sides::EITHER;
            g.work = 0;
            for (PlayerInfo *p : in[attacker])
                p->captures++;
            d.at[d.goals++] = a.used;
            if (size_t(attacker) < game.teams.size())
                game.teams[attacker]->score = d.goals;
            ctf::Tell({ctf::Name(in[attacker].front()), {" took " + GoalName(a.next), -1}}, sfx_weaponup);
            a.next++;
            MoveGates(this, a.next, true);
        }
        const bool all = a.next >= int(a.goals.size());
        // with somebody in the ring it goes on
        const bool over = all || (!a.clock && in[attacker].empty());
        if (!a.round)
        {
            if (over)
            {
                a.phase = CHANGE;
                a.clock = REST;
                tell(attackers + (all ? " took every goal" : " is stopped") + ": change places", sfx_powerup);
            }
        }
        else if ((a.result = Decide(a.done[0], d, a.goals.size(), over)) != OPEN)
        {
            a.phase = OVER;
            a.clock = LAST;
            const int winner = a.Winner();
            tell(winner == sides::EITHER ? std::string("It is a draw") : std::string(sides::Name(winner)) + " wins", sfx_powerup);
        }
    }
    else if (a.phase == CHANGE && --a.clock <= 0)
        AssaultRound(1);
    else if (a.phase == OVER)
        a.clock = max(0, a.clock - 1);

    const int whole = Whole(cv_assaulttake.value);
    for (const dom::Post &g : a.goals)
        dom::Paint(g, whole);
    story.played = true;
    story.goals = a.goals.size();
    story.result = a.result;
    story.done = a.done;
}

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
#include <cmath>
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
#include "g_mapinfo.h"
#include "g_pawn.h"
#include "g_player.h"
#include "g_team.h"
#include "info.h"
#include "p_maputl.h"
#include "p_spec.h"
#include "r_data.h"
#include "r_defs.h"
#include "safe/bytes.h"
#include "safe/cstr.h"
#include "sounds.h"
#include "tables.h"

namespace assault
{

bool On()
{
    return cv_deathmatch.value && cv_teamplay.value == sides::TEAMPLAY && cv_assault.value;
}

const ffloor_t *Portcullis(const sector_t *s)
{
    int lowest = INT_MAX;
    const ffloor_t *gate = NULL;
    for (const ffloor_t *f = s->ffloors; f; f = f->next)
        if ((f->flags & FF_SOLID) && (f->flags & FF_EXISTS) && f->topheight->floor() < lowest)
        {
            lowest = f->topheight->floor();
            gate = f;
        }
    return gate;
}

static vec_t<fixed_t> Floor(Map *m, fixed_t x, fixed_t y)
{
    return vec_t<fixed_t>(x, y, m->GetSubsector(x, y)->sector->FloorAt(x, y));
}

vec_t<fixed_t> PlaceOf(Map *m, const Start &s)
{
    vec_t<fixed_t> p = Floor(m, fixed_t(s.x), fixed_t(s.y));
    p.z += fixed_t(s.height);
    return p;
}

Mark MarkOf(int kind, const mapthing_t *t)
{
    Mark m;
    m.kind = kind;
    m.at.x = t->x;
    m.at.y = t->y;
    m.at.height = t->height;
    m.at.angle = t->angle;
    return m;
}

/// A place with a floor, looking at another.
static Start StartAt(Map *m, const vec_t<fixed_t> &pos, const vec_t<fixed_t> &at)
{
    Start s;
    s.height = max(0, (pos.z - Floor(m, pos.x, pos.y).z).floor());
    s.x = pos.x.floor();
    s.y = pos.y.floor();
    s.angle = int((R_PointToAngle2(pos.x, pos.y, at.x, at.y) >> 16) * 45 / 8192) / 45 * 45;
    return s;
}

static bool IsExit(int special)
{
    return special == 243 || special == 244 || special == 74 || special == 75;
}

/// The spot where the level is left, or the one farthest away on a level that ends in some other way.
static int Exit(const BotNav *nav, const std::vector<int> &away)
{
    const Map *const m = nav->GetMap();
    int best = BotNav::NOWHERE;
    bool secret = true;
    for (int i = 0; i < m->numlines; i++)
    {
        const line_t *l = safe::item(m->lines, m->numlines, i);
        if (!IsExit(l->special) || (best != BotNav::NOWHERE && l->special == 244))
            continue;
        const float dx = l->dx.Float(), dy = l->dy.Float(), len = max(1.0f, std::hypot(dx, dy));
        // the front is at the right hand
        const vec_t<fixed_t> before((l->v1->x + l->v2->x) / 2 + fixed_t(dy / len * 40), (l->v1->y + l->v2->y) / 2 - fixed_t(dx / len * 40), 0);
        const int spot = nav->SpotAt(before);
        if (spot == BotNav::NOWHERE || away.at(spot) == BotNav::FAR_AWAY)
            continue;
        if (best == BotNav::NOWHERE || (secret && l->special != 244))
        {
            best = spot;
            secret = l->special == 244;
        }
    }
    if (best != BotNav::NOWHERE)
        return best;
    for (int i = 0; i < nav->NumSpots(); i++)
        if (away.at(i) != BotNav::FAR_AWAY && (best == BotNav::NOWHERE || away.at(i) > away.at(best)))
            best = i;
    return best;
}

/// How good a place is for a ring.
static int Room(const BotNav *nav, const vec_t<fixed_t> &pos)
{
    Map *const m = nav->GetMap();
    const sector_t *s = m->GetSubsector(pos.x, pos.y)->sector;
    return (s->damage & dt_DAMAGEMASK) && pos.z < s->floorheight + 8 ? -1 : BotNav::Room(m, pos, 64);
}

/// The goals of a level that does not mark any: along the way to its exit.
static std::vector<vec_t<fixed_t>> FindGoals(BotNav *nav, const vec_t<fixed_t> &from)
{
    std::vector<vec_t<fixed_t>> goals;
    const int start = nav->SpotAt(from);
    if (start == BotNav::NOWHERE)
        return goals;
    const std::vector<int> now = nav->Walks(start, false, false);
    std::vector<int> away = now;
    int exit = Exit(nav, away);
    // rather the exit, also if something has to be opened first
    const std::vector<int> all = nav->Walks(start, false, true);
    const int real = Exit(nav, all);
    if (real != exit && real != BotNav::NOWHERE && all.at(real) >= away.at(exit))
    {
        away = all;
        exit = real;
    }
    // the widest place close by, as many exits are in a closet
    const std::vector<int> back = nav->Walks(exit, true, true);
    int last = exit, room = Room(nav, nav->Pos(exit)) * 40;
    for (int i = 0; i < nav->NumSpots(); i++)
        if (back.at(i) <= 200 && away.at(i) != BotNav::FAR_AWAY && Room(nav, nav->Pos(i)) * 40 - back.at(i) > room)
        {
            last = i;
            room = Room(nav, nav->Pos(i)) * 40 - back.at(i);
        }

    std::vector<int> way = nav->Way(start, last);
    if (int(way.size()) < cv_assaultgoals.value * 14)
    {
        // the exit is next to the start, mostly behind a door that wants a key: around through the level, as far
        // as it goes without opening anything, or else farther
        for (bool any : {false, true})
        {
            const std::vector<int> &dist = any ? all : now;
            int end = start;
            for (int i = 0; i < nav->NumSpots(); i++)
                if (dist.at(i) != BotNav::FAR_AWAY && dist.at(i) > dist.at(end) && back.at(i) != BotNav::FAR_AWAY)
                    end = i;
            const std::vector<int> out = nav->Way(start, end), home = nav->Way(end, last);
            if (out.size() + home.size() <= way.size() || out.empty() || home.empty())
                continue;
            way = out;
            for (size_t i = 1; i < home.size(); i++)
                way.push_back(home.at(i));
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
            const vec_t<fixed_t> pos = nav->Pos(way.at(i));
            bool apart = P_XYdist(pos, nav->Pos(last)) >= 2 * RING + 64 && P_XYdist(pos, from) >= 2 * RING + 64;
            for (const vec_t<fixed_t> &g : goals)
                apart &= P_XYdist(pos, g) >= 2 * RING + 64;
            const int good = Room(nav, pos) * 8 - abs(i - mid);
            if (apart && good > most)
            {
                most = good;
                best = i;
            }
        }
        if (best < 0)
            continue;
        after = best;
        goals.push_back(nav->Pos(way.at(best)));
    }
    goals.push_back(nav->Pos(last));
    return goals;
}

/// Where the defenders of a goal come back: a run away from it, and not where the attackers come from.
static Start FindDefence(BotNav *nav, const vec_t<fixed_t> &from, const vec_t<fixed_t> &goal)
{
    const int there = nav->SpotAt(goal), attack = nav->SpotAt(from);
    if (there == BotNav::NOWHERE || attack == BotNav::NOWHERE)
        return StartAt(nav->GetMap(), goal, from);
    const std::vector<int> to = nav->Walks(there, true, false), away = nav->Walks(attack, false, true);
    int best = there, least = INT_MAX;
    for (int i = 0; i < nav->NumSpots(); i++)
    {
        if (to.at(i) == BotNav::FAR_AWAY || to.at(i) > 4000)
            continue;
        // not within reach of it either, unless there is nothing else
        int bad = abs(to.at(i) - 1400) + max(0, 500 - to.at(i)) * 6;
        if (away.at(i) != BotNav::FAR_AWAY && away.at(i) < away.at(there))
            bad += 1000 + away.at(there) - away.at(i); // on their way
        if (bad >= least)
            continue;
        const int room = Room(nav, nav->Pos(i));
        bad += room < 0 ? 3000 : (8 - room) * 60;
        if (bad < least)
        {
            least = bad;
            best = i;
        }
    }
    return StartAt(nav->GetMap(), nav->Pos(best), goal);
}

/// A weapon, and the thing in a level, which knows how much ammunition comes with it.
typedef std::array<int, 2> Gun;

static constexpr Gun GUNS[] = {
    {{wp_chainsaw, MT_SHAINSAW}},        {{wp_shotgun, MT_SHOTGUN}},          {{wp_supershotgun, MT_SUPERSHOTGUN}},
    {{wp_chaingun, MT_CHAINGUN}},        {{wp_missile, MT_ROCKETLAUNCH}},     {{wp_plasma, MT_PLASMAGUN}},
    {{wp_bfg, MT_BFG9000}},              {{wp_gauntlets, MT_WGAUNTLETS}},     {{wp_crossbow, MT_WCROSSBOW}},
    {{wp_blaster, MT_WBLASTER}},         {{wp_skullrod, MT_WSKULLROD}},       {{wp_phoenixrod, MT_WPHOENIXROD}},
    {{wp_mace, MT_WMACE}},               {{wp_timons_axe, MT_FW_AXE}},        {{wp_serpent_staff, MT_CW_SERPSTAFF}},
    {{wp_cone_of_shards, MT_MW_CONE}},   {{wp_hammer_of_retribution, MT_FW_HAMMER}}, {{wp_firestorm, MT_CW_FLAME}},
    {{wp_arc_of_death, MT_MW_LIGHTNING}}};

/// The first good weapon of whom.
static weapontype_t FirstGun(const PlayerPawn *w)
{
    if (game.mode == gm_heretic)
        return wp_crossbow;
    if (game.mode == gm_hexen)
        return w->pclass == PCLASS_FIGHTER ? wp_timons_axe : w->pclass == PCLASS_CLERIC ? wp_serpent_staff : wp_cone_of_shards;
    return wp_shotgun;
}

/// What lies there for a side.
static std::vector<int> Supplies()
{
    if (game.mode == gm_heretic)
        return {MT_WCROSSBOW, MT_AMCBOWHEFTY, MT_HEALINGBOTTLE};
    if (game.mode == gm_hexen)
        return {MT_FW_AXE, MT_CW_SERPSTAFF, MT_MW_CONE, MT_MANA1, MT_HEALINGBOTTLE};
    return {MT_SHOTGUN, MT_SHELLBOX, MT_MEDI};
}

static std::string GoalName(int n)
{
    return "goal " + std::to_string(n + 1);
}

} // namespace assault

using namespace assault;

/// What was in the hands of whoever falls lies there for a while, with half of its ammunition.  Not the first
/// weapons, which everyone has.
void PlayerPawn::LeaveWeapon()
{
    for (const Gun &g : GUNS)
        if (g.at(0) == readyweapon)
        {
            DActor *lies = mp->SpawnDActor(pos, mobjtype_t(g.at(1)));
            lies->flags |= MF_DROPPED;
            lies->health /= 2;
            lies->special3 = 30 * TICRATE;
        }
}

void Map::StartAssault()
{
    const Match before = game.assault_again;
    game.assault_again = Match();
    match = Match();
    if (assault::On() && before.map == info->mapnumber)
    {
        // the second round, with everything else as it was at the beginning
        match = before;
        match.map = 0;
        match.places.clear();
        posts.clear();
        posts.resize(match.goals);
        for (size_t i = 0; i < posts.size(); i++)
            posts.at(i).pos = before.places.at(i);
        SpawnPosts();
        AssaultRound(1);
        return;
    }
    game.assault_story = Story();
    if (!assault::On())
        return;

    // where the attackers may begin: the first player's start, or one of a deathmatch
    std::vector<Start> starts;
    for (const mapthing_t *t : dmstarts)
        starts.push_back(MarkOf(0, t).at);
    Mark first;
    std::vector<vec_t<fixed_t>> goals;
    std::vector<Start> defend;
    for (const Mark &m : marks)
    {
        if (m.kind < EN_GOAL)
        {
            starts.push_back(m.at);
            if (!first.kind || m.kind < first.kind)
                first = m;
        }
        match.gate |= m.kind == EN_GATE;
    }
    if (starts.empty())
        return;
    Start begin = first.kind ? first.at : starts.at(0);
    vec_t<fixed_t> from = PlaceOf(this, begin);

    for (int i = 0; i < MOST; i++)
        for (size_t k = 0; k < marks.size(); k++)
        {
            const Mark m = marks.at(k);
            if (m.kind == EN_GOAL + i)
                goals.push_back(PlaceOf(this, m.at));
            if (m.kind == EN_DEFENDERS + i)
                defend.push_back(m.at);
        }
    const bool marked = !goals.empty();
    std::vector<vec_t<fixed_t>> places;
    for (const Start &s : starts)
        places.push_back(PlaceOf(this, s));
    BotNav *const nav = Nav();
    if (!marked)
    {
        goals = FindGoals(nav, from);
        // from a start that is shut in, as in some levels of Hexen, rather begin at another
        for (size_t i = 0; i < starts.size(); i++)
        {
            const Start s = starts.at(i);
            if (goals.size() >= size_t(cv_assaultgoals.value))
                break;
            const std::vector<vec_t<fixed_t>> g = FindGoals(nav, places.at(i));
            if (g.size() <= goals.size())
                continue;
            goals = g;
            begin = s;
            from = places.at(i);
        }
    }
    if (goals.empty())
    {
        CONS_Printf("There is no way through this level: frags count.\n");
        return;
    }
    if (!marked || defend.size() != goals.size())
    {
        // a place for each, or else none that is marked
        defend.clear();
        vec_t<fixed_t> before = from;
        for (const vec_t<fixed_t> &g : goals)
        {
            defend.push_back(FindDefence(nav, before, g));
            before = g;
        }
    }
    match.begin = begin;
    match.defend = defend;
    match.goals = goals.size();
    posts.clear();
    posts.resize(goals.size());
    for (size_t i = 0; i < goals.size(); i++)
        posts.at(i).pos = goals.at(i);
    SpawnPosts();
    AssaultRound(0);
    int n = 0;
    for (const vec_t<fixed_t> &g : goals)
        CONS_Printf("Goal %d is at (%d, %d)\n", ++n, g.x.floor(), g.y.floor());
}

/// Shuts or opens what closes the way: the sectors with a mark for <goal>, 0 for the start.
bool Map::MoveGates(int goal, bool open)
{
    bool any = false;
    for (size_t i = 0; i < marks.size(); i++)
    {
        const Mark gate = marks.at(i);
        if (gate.kind != EN_GATE + goal)
            continue;
        any = true;
        sector_t *s = GetSubsector(fixed_t(gate.at.x), fixed_t(gate.at.y))->sector;
        if (const ffloor_t *hangs = Portcullis(s))
        {
            sector_t *p = hangs->master->frontsector;
            const fixed_t to = open ? p->ceilingheight - BEAM : s->floorheight;
            if (!p->Active(sector_t::floor_special) && p->floorheight != to)
                MoveFloor(p, fixed_t(open ? 4 : 64), 0, to);
            continue;
        }
        if (s->Active(sector_t::ceiling_special) || (!open && s->ceilingheight <= s->floorheight))
            continue;
        if (open && s->ceilingheight >= s->FindLowestCeilingSurrounding() - 4)
            continue;
        MoveDoor(s, open ? vdoor_t::Open : vdoor_t::Close, fixed_t(open ? 4 : 64), 0);
    }
    return any;
}

bool Map::Barred(const line_t *l, const PlayerInfo *p) const
{
    return l->barrier && match.hold && l->barrier == match.next && (!p || p->team != match.Defender());
}

void Map::ShowBarriers()
{
    Material *const wall = match.hold ? materials.Get8char("DLFIELD") : NULL;
    for (int i = 0; i < numlines; i++)
    {
        const int goal = safe::item(lines, numlines, i)->barrier;
        for (int k = 0; goal && k < 2; k++)
            if (side_t *s = *safe::item(safe::item(lines, numlines, i)->sideptr, 2, k))
                s->midtexture = goal == match.next ? wall : NULL;
    }
}

/// Everybody to the beginning.
void Map::AssaultRound(int round)
{
    match.round = round;
    match.phase = READY;
    match.next = match.used = match.hold = 0;
    match.clock = cv_assaultready.value * TICRATE;
    for (Man &m : match.men)
        m.back = m.arms = 0;
    for (size_t i = 0; i < posts.size(); i++)
    {
        posts.at(i).owner = match.Defender();
        posts.at(i).taker = sides::EITHER;
        posts.at(i).work = 0;
    }
    for (int i = 0; i <= match.goals; i++)
        MoveGates(i, false);
    ShowBarriers();
    if (cv_assaultarms.value == SUPPLIES)
    {
        for (int side : {int(sides::BLUE), int(sides::RED)})
            AssaultSupplies(AssaultBase(side, 0), true);
    }
}

void Map::AssaultLeave()
{
    match.map = info->mapnumber;
    for (size_t i = 0; i < posts.size(); i++)
        match.places.push_back(posts.at(i).pos);
    game.assault_again = match;
    for (size_t i = 0; i < players.size(); i++)
    {
        PlayerInfo *p = players.at(i);
        if (p->pawn)
            p->pawn->player = NULL; // it goes with the map
        p->pawn = NULL;
        p->pov = NULL;
        p->mp = NULL;
        p->requestmap = info->mapnumber;
        p->playerstate = PST_NEEDMAP;
    }
    players.clear();
}

void Map::AssaultAfresh(PlayerInfo *p)
{
    if (!p->pawn || p->spectator || p->playerstate != PST_INMAP)
        return;
    if (!(p->pawn->flags & MF_CORPSE))
    {
        // not as a body that lies around
        p->pawn->player = NULL;
        p->pawn->Remove();
        p->pawn = NULL;
    }
    RebornPlayer(p);
}

bool Map::MayComeBack(const PlayerInfo *p) const
{
    return !match.On() || (match.phase != CHANGE && match.phase != OVER && !match.BackIn(p->number, maptic));
}

void Map::AssaultFell(const PlayerInfo *p, PlayerInfo *by)
{
    if (!match.On() || match.phase != FIGHT)
        return;
    if (cv_assaultarms.value == KEEP && p->pawn)
    {
        Man m = match.Of(p->number);
        int bit = 1;
        for (const Gun &g : GUNS)
        {
            if (*safe::item(p->pawn->weaponowned, NUMWEAPONS, g.at(0)))
                m.arms |= bit;
            bit <<= 1;
        }
        match.Set(p->number, m);
    }
    match.Wait(p->number, maptic + cv_assaultwait.value * TICRATE);
    // an attacker at work is one that has been stopped
    if (by && by->team != p->team && p->team == match.Attacker() && InRing(p, match.next))
        by->returns++;
}

/// Also of a post of domination.
bool Map::InRing(const PlayerInfo *p, int goal)
{
    const vec_t<fixed_t> middle = posts.at(goal).pos;
    DActor *const mo = posts.at(goal).mo;
    const fixed_t far_off = p->pawn ? P_XYdist(p->pawn->pos, middle) : fixed_t(RING + 1);
    if (far_off > (match.On() ? int(RING) : int(dom::RING)))
        return false;
    const int up = (p->pawn->pos.z - middle.z).floor();
    // not from the next room
    return up >= -dom::LOW && up <= dom::HIGH && (far_off <= dom::RING || !mo || CheckSight(p->pawn, mo));
}

/// The defenders begin at the first goal and come back at the last one.  At the place of their side, or somewhere around it that they could walk to.
Start Map::AssaultBase(int side, int next)
{
    const int ahead = min(next, match.goals - 1);
    if (side == match.Defender())
        return match.defend.at(match.phase == READY ? 0 : match.defend.size() - 1);
    if (next <= 0)
        return match.begin;
    const vec_t<fixed_t> won = posts.at(next - 1).pos, to = posts.at(ahead).pos;
    return StartAt(this, won, to);
}

bool Map::AssaultRespawn(PlayerInfo *p)
{
    if (!sides::Real(p->team))
        return false;
    const Start base = AssaultBase(p->team, match.next);
    const vec_t<fixed_t> middle = PlaceOf(this, base);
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
        Start at = base;
        at.x += dx * 40;
        at.y += dy * 40;
        vec_t<fixed_t> there(fixed_t(at.x), fixed_t(at.y), middle.z);
        there.z = BotNav::FloorUnder(this, there);
        const sector_t *sec = GetSubsector(there.x, there.y)->sector;
        at.height = max(0, (there.z - sec->FloorAt(there.x, there.y)).floor());
        if (i && (abs((there.z - middle.z).floor()) > 24 || ((sec->damage & dt_DAMAGEMASK) && !at.height) || !BotNav::Reaches(this, middle, there)))
            continue;
        if (!SpawnPlayerAt(p, at, false))
            continue;
        AssaultArm(p);
        return true;
    }
    SpawnPlayerAt(p, base, true); // probably within someone
    AssaultArm(p);
    return true;
}

void Map::AssaultArm(PlayerInfo *p)
{
    PlayerPawn *w = p->pawn;
    const int had = match.Of(p->number).arms, arms = cv_assaultarms.value;
    if (arms != SHOTGUN && arms != KEEP)
        return;
    int bit = 1;
    for (const Gun &g : GUNS)
    {
        const int ammo = safe::item(mobjinfo, NUMMOBJTYPES, g.at(1))->spawnhealth;
        if (arms == SHOTGUN ? g.at(0) == FirstGun(w) : (had & bit) != 0)
            w->GiveWeapon(weapontype_t(g.at(0)), arms == SHOTGUN ? 2 * ammo : ammo, true);
        bit <<= 1;
    }
}

/// Number <n> of what lies there, in front of who comes back.
vec_t<fixed_t> Map::SupplyPlace(const Start &base, int n)
{
    const vec_t<fixed_t> middle = PlaceOf(this, base);
    const angle_t a = angle_t(base.angle / 45 + n % 3 - 1) * ANG45;
    const int ahead = n < 3 ? 112 : 152;
    vec_t<fixed_t> at(middle.x + Cos(a) * ahead, middle.y + Sin(a) * ahead, middle.z);
    at.z = BotNav::FloorUnder(this, at);
    return abs((at.z - middle.z).floor()) > 24 || !BotNav::Reaches(this, middle, at) ? middle : at;
}

void Map::AssaultSupplies(const Start &base, bool there)
{
    const std::vector<int> all = Supplies();
    for (size_t i = 0; i < all.size(); i++)
    {
        const vec_t<fixed_t> at = SupplyPlace(base, int(i));
        DActor *lies = DActor::Placed(GetSubsector(at.x, at.y)->sector, at, all.at(i));
        if (lies && !there)
            lies->Remove();
        else if (!lies && there)
            SpawnDActor(at, mobjtype_t(all.at(i)))->flags |= MF_NORESPAWN;
    }
}

/// Does the weapon for whoever has just come back still lie there?
bool Map::AssaultGun(const PlayerInfo *p, vec_t<fixed_t> &at)
{
    const weapontype_t gun = FirstGun(p->pawn);
    if (cv_assaultarms.value != SUPPLIES || *safe::item(p->pawn->weaponowned, NUMWEAPONS, gun))
        return false;
    const Start base = AssaultBase(p->team, match.next);
    if (P_XYdist(p->pawn->pos, PlaceOf(this, base)) > 300)
        return false;
    const std::vector<int> all = Supplies();
    for (size_t i = 0; i < all.size(); i++)
        for (const Gun &g : GUNS)
            if (g.at(0) == gun && g.at(1) == all.at(i))
            {
                at = SupplyPlace(base, int(i));
                const DActor *d = DActor::Placed(GetSubsector(at.x, at.y)->sector, at, g.at(1));
                return d && (d->flags & MF_SPECIAL) && BotNav::Reaches(this, p->pawn->pos, at);
            }
    return false;
}

/// Are they leaving the start of the attackers too early?
bool Map::AssaultHolds(const PlayerPawn *w) const
{
    if (!match.On() || match.phase != READY || match.gate || !w->player || w->player->team != match.Attacker())
        return false;
    const vec_t<fixed_t> home(fixed_t(match.begin.x), fixed_t(match.begin.y), 0);
    if (P_XYdist(w->pos, home) < LEASH + 40 * 3)
        return false;
    // they can always go back
    const float dx = (w->pos.x - home.x).Float(), dy = (w->pos.y - home.y).Float();
    return dx * w->vel.x.Float() + dy * w->vel.y.Float() > 0;
}

void Map::AssaultTicker()
{
    if (!match.On())
        return;
    const int attacker = match.Attacker(), whole = Whole(cv_assaulttake.value);
    auto tell = [](const std::string &s, int sound) { ctf::Tell({{s, -1}}, sound); };
    const std::string attackers = safe::text(sides::Name(attacker));

    // who changes over before the attack does so on the floor of their new side too
    for (size_t i = 0; i < players.size(); i++)
    {
        PlayerInfo *p = players.at(i);
        if (!ctf::Alive(p, this) || !sides::Real(p->team))
            continue;
        Man m = match.Of(p->number);
        const bool changed = m.side && m.side != p->team;
        if (changed)
            m.arms = 0;
        m.side = p->team;
        match.Set(p->number, m);
        if (changed && match.phase == READY)
            AssaultAfresh(p);
    }

    // what they have used up, and what lies at a new place
    if (cv_assaultarms.value == SUPPLIES && match.phase == FIGHT && !match.hold && match.used % (SUPPLY * TICRATE) == 0)
        for (int side : {int(sides::BLUE), int(sides::RED)})
            AssaultSupplies(AssaultBase(side, match.next), true);

    // doors that somebody stood in
    if (match.phase == READY && maptic % TICRATE == 0)
        for (int i = 0; i <= match.goals; i++)
            MoveGates(i, false);

    if (match.phase == READY && --match.clock <= 0)
    {
        match.phase = FIGHT;
        MoveGates(0, true);
        const int first = match.done.at(0).goals;
        match.clock = match.round && first == match.goals ? match.done.at(0).Last() : cv_assaulttime.value * 60 * TICRATE * match.goals;
        tell(match.gate ? "The gate is open: " + attackers + " attacks" : attackers + " attacks", sfx_keyup);
    }
    else if (match.phase == FIGHT && match.hold)
    {
        if (!--match.hold)
        {
            MoveGates(match.next, true);
            ShowBarriers();
            tell(attackers + " attacks " + GoalName(match.next), sfx_keyup);
        }
    }
    else if (match.phase == FIGHT)
    {
        match.used++;
        match.clock = max(0, match.clock - 1);
        const int goal = match.next;
        const PlayerInfo *taking = NULL; // the first of them
        int in = 0, against = 0;
        for (size_t i = 0; i < players.size(); i++)
        {
            const PlayerInfo *p = players.at(i);
            if (!ctf::Alive(p, this) || !sides::Real(p->team) || !InRing(p, goal))
                continue;
            if (p->team != attacker)
                against++;
            else if (!in++)
                taking = p;
        }
        const bool fresh = posts.at(goal).taker == sides::EITHER;
        int work = posts.at(goal).work;
        const bool taken = Work(work, in, against, whole);
        posts.at(goal).work = taken ? 0 : work;
        posts.at(goal).taker = !taken && work > 0 ? attacker : int(sides::EITHER);
        if (fresh && !taken && work > 0)
            tell(attackers + " is taking " + GoalName(goal), sfx_keyup);
        if (taken)
        {
            posts.at(goal).owner = attacker;
            for (size_t i = 0; i < players.size(); i++)
            {
                PlayerInfo *p = players.at(i);
                if (ctf::Alive(p, this) && p->team == attacker && InRing(p, goal))
                    p->captures++;
            }
            match.done.at(match.round).Take(match.used);
            if (size_t(attacker) < game.teams.size())
                game.teams.at(attacker)->score = match.done.at(match.round).goals;
            if (taking)
                ctf::Tell({ctf::Name(taking), {" took " + GoalName(goal), -1}}, sfx_weaponup);
            if (cv_assaultarms.value == SUPPLIES && match.next + 1 < match.goals)
                for (int side : {int(sides::BLUE), int(sides::RED)})
                {
                    AssaultSupplies(AssaultBase(side, match.next), false);
                    AssaultSupplies(AssaultBase(side, match.next + 1), true);
                }
            match.next++;
            // not where it is the last chance: then it is over
            if (match.next < match.goals && match.clock)
                match.hold = cv_assaultregroup.value * TICRATE;
            if (match.hold)
            {
                ShowBarriers();
                tell(safe::text(sides::Name(match.Defender())) + " falls back to " + GoalName(match.next), sfx_keyup);
            }
            else
                MoveGates(match.next, true);
        }
        const bool all = match.next >= match.goals;
        // with somebody in the ring it goes on
        const bool over = all || (!match.clock && !in);
        if (!match.round)
        {
            if (over)
            {
                match.phase = CHANGE;
                match.clock = REST;
                tell(attackers + (all ? " took every goal" : " is stopped") + ": change places", sfx_powerup);
            }
        }
        else
        {
            match.result = Decide(match.done.at(0), match.done.at(1), match.goals, over);
            if (match.result != OPEN)
            {
                match.phase = OVER;
                match.clock = LAST;
                const int winner = match.Winner();
                tell(winner == sides::EITHER ? "It is a draw" : safe::text(sides::Name(winner)) + " wins", sfx_powerup);
            }
        }
    }
    else if (match.phase == CHANGE || match.phase == OVER)
        match.clock = max(0, match.clock - 1);

    for (size_t i = 0; i < posts.size(); i++)
        dom::Paint(posts.at(i), whole);
    Story &story = game.assault_story;
    story.played = true;
    story.goals = match.goals;
    story.result = match.result;
    story.done = match.done;
}

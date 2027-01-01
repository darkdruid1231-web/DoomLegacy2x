// Emacs style mode select -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Bots in assault: who takes the goal, who stands guard around it, and where.
///
/// The attackers go into the ring of the goal that is fought for, three of them at most, as more do not make it
/// faster.  The others stand around it and watch where the defenders come from.  The defenders stand around the
/// goal and watch the way of the attackers, and go into the ring as soon as somebody is at work in it.

#include "acbot.h"
#include "assault.h"
#include "b_nav.h"
#include "command.h"
#include "d_ticcmd.h"
#include "g_game.h"
#include "g_map.h"
#include "g_pawn.h"
#include "g_player.h"
#include "r_defs.h"
#include "tables.h"

namespace assault
{

static vec_t<fixed_t> Ground(const Start &s)
{
    return vec_t<fixed_t>(fixed_t(s.x), fixed_t(s.y), 0);
}

/// One of the places around a goal from which it can be walked to directly, another for each <n>.
static vec_t<fixed_t> Guard(const BotNav *nav, const vec_t<fixed_t> &goal, int n)
{
    std::vector<vec_t<fixed_t>> places;
    for (int reach : {260, 170})
    {
        for (int i = 0; i < 8; i++)
        {
            // one after the other on opposite sides
            const angle_t a = angle_t(i * 3 % 8) * ANG45;
            const vec_t<fixed_t> at(goal.x + Cos(a) * reach, goal.y + Sin(a) * reach, goal.z);
            const int spot = nav->SpotAt(at);
            if (spot != BotNav::NOWHERE && BotNav::Reaches(nav->GetMap(), nav->Pos(spot), goal))
                places.push_back(nav->Pos(spot));
        }
        if (places.size() >= 4)
            break;
    }
    return places.empty() ? goal : places.at(size_t(n) % places.size());
}

} // namespace assault

using namespace assault;

/// Where the other side comes from, as far along the way there as can be seen.
vec_t<fixed_t> ACBot::AssaultWatch(const PlayerInfo *p) const
{
    const Match &m = mp->match;
    vec_t<fixed_t> ahead;
    if (p->team == m.Attacker())
        ahead = Ground(m.defend.at(min(m.next, m.goals - 1)));
    else
        ahead = m.next ? mp->posts.at(m.next - 1).pos : Ground(m.begin);
    BotNav *const nav = mp->Nav();
    const int from = nav->SpotAt(ahead);
    if (from == BotNav::NOWHERE)
        return ahead;
    const std::vector<int> dist = nav->Distances(from);
    nav->Next(pawn->pos, dist, ahead);
    return ahead;
}

/// Is there something to do?  Attackers wait for the start as they like.
bool ACBot::AssaultCalls(const PlayerInfo *p) const
{
    const Match &m = mp->match;
    return m.next < m.goals && (m.phase == FIGHT || (m.phase == READY && p->team == m.Defender()));
}

/// Where to go: into the ring, or to a place around it.
vec_t<fixed_t> ACBot::AssaultGoal(const PlayerInfo *p) const
{
    const int next = mp->match.next, taker = mp->posts.at(next).taker;
    const vec_t<fixed_t> goal = mp->posts.at(next).pos;
    int me = 0, others = 0, foes = 0;
    for (size_t i = 0; i < mp->players.size(); i++)
    {
        const PlayerInfo *o = mp->players.at(i);
        if (o->spectator || !sides::Real(o->team))
            continue;
        if (o->number != p->number && mp->InRing(o, goal))
            (o->team == p->team ? others : foes)++;
        if (o->bot && o->team == p->team && o->number < p->number)
            me++;
    }
    const bool needed = p->team == mp->match.Attacker() ? others < 3 : foes > 0 || taker != sides::EITHER;
    return needed ? goal : Guard(mp->Nav(), goal, me);
}

/// On guard: along the way that they come.
void ACBot::LookOut(const PlayerInfo *p)
{
    const vec_t<fixed_t> ahead = AssaultWatch(p);
    cmd->yaw = short(pawn->yaw >> 16);
    if (game.mode != gm_hexen)
        TurnTowardsPoint1x(ahead.x, ahead.y);
    else if (!(cmd->buttons & ticcmd_t::BT_ATTACK))
        TurnTowardsPoint(ahead.x, ahead.y);
}

/// Is a door ahead on its way already?  Who pushes it again sends it back.
bool ACBot::DoorMoves(angle_t way) const
{
    for (int i : {20, 36, 52})
        if (mp->GetSubsector(pawn->pos.x + Cos(way) * i, pawn->pos.y + Sin(way) * i)->sector->Active(sector_t::ceiling_special))
            return true;
    return false;
}

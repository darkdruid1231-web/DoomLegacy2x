// Emacs style mode select -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Bots in capture the flag, domination and assault (b_assault.cpp): how they get there.
///
/// The old AI goes on looking around, choosing weapons and shooting.  Here only its walking is
/// replaced, when there is a flag to take, bring home, protect or get back, or a post to take or hold.

#include "acbot.h"
#include "assault.h"
#include "b_nav.h"
#include "ctf.h"
#include "cvars.h"
#include "dom.h"
#include "command.h"
#include "d_ticcmd.h"
#include "g_game.h"
#include "g_map.h"
#include "g_pawn.h"
#include "g_player.h"
#include "p_maputl.h"
#include "tables.h"

BotNav *Map::Nav()
{
    if (!botnav)
        botnav = new BotNav(this);
    return botnav;
}

static bool Counts(const PlayerInfo *p)
{
    return p->pawn && !p->spectator && p->pawn->health > 0;
}

/// Which post to go to.  The bots of a side choose one after the other, so that they spread out.
bool ACBot::PostGoal(const PlayerInfo *p, vec_t<fixed_t> &to) const
{
    const int own = p->team;
    std::vector<int> going(mp->posts.size());
    for (const PlayerInfo *o : mp->players)
    {
        if (!o->bot || o->team != own || o->spectator || !o->pawn)
            continue;
        size_t best = 0;
        fixed_t least = fixed_t::FMAX;
        for (size_t i = 0; i < mp->posts.size(); i++)
        {
            const dom::Post &post = mp->posts[i];
            // one that is ours and left alone is only worth a guard
            const bool wanted = post.owner != own || post.taker != sides::EITHER;
            fixed_t cost = P_XYdist(o->pawn->pos, post.pos) + fixed_t((wanted ? 0 : 3000) + 1200 * going[i]);
            // not changing its mind half way
            if (o == p && flag_going && flag_post == int(i))
                cost -= 300;
            if (cost < least)
            {
                least = cost;
                best = i;
            }
        }
        going[best]++;
        if (o == p)
        {
            to = mp->posts[best].pos;
            return true;
        }
    }
    return false;
}

/// Where to go now, and how near is near enough.  False: do as in any game.
bool ACBot::FlagGoal(const PlayerInfo *p, vec_t<fixed_t> &to, fixed_t &within) const
{
    const int own = p->team, other = ctf::Other(own);
    const ctf::Flag &mine = mp->flags[own], &theirs = mp->flags[other];
    const mapthing_t *home = mp->flagspots[own];
    const vec_t<fixed_t> home_pos = assault::PlaceOf(mp, assault::MarkOf(0, home).at);
    within = 0;
    // whoever has it has to bring it there
    const mapthing_t *base = mp->flagspots[other];
    const vec_t<fixed_t> thief = flag_seen > 0 ? mine.mo->pos : assault::PlaceOf(mp, assault::MarkOf(0, base).at);

    // one in three stays at home; people do as they like
    int side = 0, bots = 0, me = 0;
    for (const PlayerInfo *o : mp->players)
        if (o->team == own && !o->spectator)
        {
            side++;
            if (o == p)
                me = bots;
            bots += o->bot;
        }
    const bool keeper = me >= bots - side / 3;
    auto away = [&](const vec_t<fixed_t> &pos) { return P_XYdist(pawn->pos, pos); };

    if (mine.state == ctf::DROPPED && (keeper || side < 3 || away(mine.mo->pos) < 1500))
    {
        to = mine.mo->pos;
        return true;
    }
    if (theirs.state == ctf::CARRIED && theirs.carrier == p->number)
    {
        // with nobody else to get the own flag back
        if (mine.state == ctf::CARRIED && side < 2)
        {
            to = thief;
            return true;
        }
        to = home_pos;
        within = mine.state == ctf::HOME ? 0 : 200;
        return true;
    }
    if (mine.state == ctf::CARRIED && (keeper || theirs.state == ctf::CARRIED || (flag_seen > 0 && away(mine.mo->pos) < 1000)))
    {
        to = thief;
        within = flag_seen > 0 ? 0 : 300;
        return true;
    }
    if (keeper)
    {
        to = home_pos;
        within = 400;
        return true;
    }
    to = theirs.mo->pos;
    within = theirs.state == ctf::CARRIED ? 200 : 0; // goes along with the carrier
    return true;
}

void ACBot::GoForFlags(PlayerInfo *p, const vec_t<fixed_t> &vel)
{
    const bool posts = !mp->posts.empty(), assault = mp->match.On();
    if ((mp->flags.empty() && !posts) || !sides::Real(p->team) || !Counts(p))
        return;

    if (flag_rest > 0)
    {
        flag_rest--; // it was stuck: the old way for a moment
        return;
    }
    // it does not leave the goal of assault for an item either
    const bool carrying = assault ? mp->match.next < mp->match.goals && mp->InRing(p, mp->match.next)
                                  : !posts && mp->CarriedFlag(p) != 0;

    // what lies near the way is worth it, but not for ever
    const Actor *item = tic_task == BB_get_item && best_item ? best_item : NULL;
    if (flag_items < 0)
        flag_items++;
    else if (!carrying && item && P_XYdist(pawn->pos, item->pos) < 350)
    {
        if (++flag_items < 3 * TICRATE)
            return;
        flag_items = -10 * TICRATE;
    }

    if (--flag_look < 0)
    {
        flag_look = 7;
        fixed_t within = 0;
        if (assault)
        {
            flag_going = AssaultCalls(p);
            if (flag_going)
                flag_goal = AssaultGoal(p);
        }
        else if (posts)
        {
            flag_going = PostGoal(p, flag_goal);
            for (size_t i = 0; flag_going && i < mp->posts.size(); i++)
                if (mp->posts[i].pos.x == flag_goal.x && mp->posts[i].pos.y == flag_goal.y)
                    flag_post = int(i);
        }
        else
        {
            // it has to spot who has its flag, and forgets them after three seconds
            const ctf::Flag &mine = mp->flags[p->team];
            const PlayerInfo *thief = mine.state == ctf::CARRIED ? game.FindPlayer(mine.carrier) : NULL;
            if (!thief || !thief->pawn)
                flag_seen = 0;
            else if (mp->CheckSight(pawn, thief->pawn))
                flag_seen = 3 * TICRATE;
            else
                flag_seen = max(0, flag_seen - 8);
            flag_going = FlagGoal(p, flag_goal, within) && P_XYdist(pawn->pos, flag_goal) > within;
        }
        if (flag_going)
        {
            BotNav &nav = *mp->Nav();
            int spot = nav.SpotAt(flag_goal);
            flag_switch = NULL;
            if (const int closed = spot != BotNav::NOWHERE ? nav.Closed(pawn->pos, nav.Distances(spot)) : 0)
                if (const BotNav::Switch *s = nav.SwitchFor(closed, pawn->pos, flag_tries))
                {
                    flag_switch = s;
                    flag_goal = s->before;
                    spot = s->spot;
                }
            flag_going = spot != BotNav::NOWHERE && nav.Next(pawn->pos, nav.Distances(spot), flag_step);
        }
    }
    if (!flag_going)
        return;

    fixed_t x = flag_step.x, y = flag_step.y;
    // the last bit goes to the flag itself
    const vec_t<fixed_t> there(flag_goal.x, flag_goal.y, pawn->floorz);
    if (P_XYdist(pawn->pos, flag_goal) < 64 && BotNav::FloorUnder(mp, flag_goal) <= pawn->floorz + 24 &&
        BotNav::FloorUnder(mp, flag_goal) >= BotNav::FloorUnder(mp, there) - 24)
    {
        x = flag_goal.x;
        y = flag_goal.y;
    }
    else if (P_XYdist(pawn->pos, flag_step) < 24)
        flag_look = 0; // the next one

    const angle_t way = R_PointToAngle2(pawn->pos.x, pawn->pos.y, x, y);
    const bool fights = closest_enemy && closest_enemy->health > 0 && P_XYdist(pawn->pos, closest_enemy->pos) < 1000 &&
                        mp->CheckSight(pawn, closest_enemy);
    const bool near_enemy = fights && P_XYdist(pawn->pos, closest_enemy->pos) < 200; // aiming may give it up
    cmd->buttons &= ~(ticcmd_t::BT_JUMP | ticcmd_t::BT_USE);
    if (game.mode != gm_hexen)
    {
        // the old AI slows down for walls that are not in this way
        cmd->ticflags &= ~ticcmd_t::TC_BRAKE;
        pawn->vel = vel;
        cmd->yaw = short(pawn->yaw >> 16);
        if (fights)
            AimWeapon1x(closest_enemy, P_XYdist(pawn->pos, closest_enemy->pos).floor());
        else
            TurnTowardsPoint1x(x, y);
    }
    else if (!(cmd->buttons & ticcmd_t::BT_ATTACK))
    {
        cmd->yaw = short(pawn->yaw >> 16);
        TurnTowardsPoint(x, y);
    }

    // the switch that opens the way: look at it, push, and see what moves
    if (const BotNav::Switch *s = static_cast<const BotNav::Switch *>(flag_switch))
    {
        if (flag_push > 0)
            flag_push--;
        if (P_XYdist(pawn->pos, s->at) < 50)
        {
            cmd->yaw = short(R_PointToAngle2(pawn->pos.x, pawn->pos.y, s->at.x, s->at.y) >> 16);
            cmd->buttons &= ~ticcmd_t::BT_ATTACK;
            if (flag_push == 0)
            {
                cmd->buttons |= ticcmd_t::BT_USE;
                flag_push = 3 * TICRATE;
                flag_tries++;
            }
            flag_stuck = 0;
        }
    }

    // up, where it can get out of the water
    if ((pawn->eflags & MFE_UNDERWATER) && flag_step.z > pawn->pos.z + 24)
        cmd->buttons |= ticcmd_t::BT_JUMP;

    // doors, ledges, and whatever is in the way
    const fixed_t on = (pawn->pos.x - flag_last.x) * Cos(way) + (pawn->pos.y - flag_last.y) * Sin(way);
    // sliding to and fro along a door is no way through it
    const bool slow = on < 2 || on < P_XYdist(pawn->pos, flag_last) / 2;
    flag_last = pawn->pos;
    flag_stuck = slow ? flag_stuck + 1 : max(0, flag_stuck - 2);
    int aside = 0;
    if (flag_stuck > 5)
    {
        if ((flag_stuck + p->number) % 8 == 0 && !DoorMoves(way))
            cmd->buttons |= ticcmd_t::BT_USE;
        if (cv_allowjump.value && flag_stuck % 16 < 3)
            cmd->buttons |= ticcmd_t::BT_JUMP;
        if (flag_stuck % 60 > 25)
            aside = flag_stuck / 60 % 2 ? 1 : -1;
        if (flag_stuck > 5 * TICRATE)
        {
            flag_stuck = 0;
            flag_rest = 3 * TICRATE;
        }
    }

    // at a post it stays in the ring, and only steps from side to side when somebody is there to hit it
    if (posts && !flag_switch && P_XYdist(pawn->pos, flag_goal) < dom::RING / 2 &&
        abs((pawn->pos.z - flag_goal.z).floor()) <= dom::LOW)
    {
        cmd->forward = 0;
        cmd->side = fights ? ((mp->maptic / 12 + p->number) & 1 ? 25 : -25) : 0;
        cmd->buttons &= ~(ticcmd_t::BT_JUMP | ticcmd_t::BT_USE);
        flag_stuck = 0;
        if (assault && !fights)
            LookOut(p);
        if (near_enemy)
            PutAwayRockets();
        return;
    }

    // walks where it must while it looks at whom it fights
    angle_t turn = way - (angle_t(cmd->yaw) << 16) + (aside > 0 ? angle_t(ANG90) : aside < 0 ? angle_t(0) - angle_t(ANG90) : 0);
    const int speed = 100 * B_SpeedFrac(bot_skill) / 128;
    if (assault && !aside && !flag_stuck)
        turn += Apart(p, way);
    const int f = (finecosine[turn >> ANGLETOFINESHIFT] * speed).floor(), s = (finesine[turn >> ANGLETOFINESHIFT] * speed).floor();
    cmd->forward = char(max(-100, min(100, f)));
    cmd->side = char(max(-80, min(80, -s)));
}

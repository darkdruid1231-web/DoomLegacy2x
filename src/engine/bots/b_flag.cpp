// Emacs style mode select -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Bots in capture the flag: where they go.
///
/// The old AI goes on looking around, choosing weapons and shooting.  Here only its walking is
/// replaced, when there is a flag to take, bring home, protect or get back.

#include "acbot.h"
#include "b_nav.h"
#include "ctf.h"
#include "cvars.h"
#include "command.h"
#include "d_ticcmd.h"
#include "g_game.h"
#include "g_map.h"
#include "g_pawn.h"
#include "g_player.h"
#include "p_maputl.h"
#include "tables.h"

static bool Counts(const PlayerInfo *p)
{
    return p->pawn && !p->spectator && p->pawn->health > 0;
}

/// Where to go now, and how near is near enough.  False: do as in any game.
bool ACBot::FlagGoal(const PlayerInfo *p, vec_t<fixed_t> &to, fixed_t &within) const
{
    const int own = p->team, other = ctf::Other(own);
    const ctf::Flag &mine = mp->flags[own], &theirs = mp->flags[other];
    const mapthing_t *home = mp->flagspots[own];
    const vec_t<fixed_t> home_pos(fixed_t(home->x), fixed_t(home->y), 0);
    within = 0;
    // whoever has it has to bring it there
    const mapthing_t *base = mp->flagspots[other];
    const vec_t<fixed_t> thief = flag_seen > 0 ? mine.mo->pos : vec_t<fixed_t>(fixed_t(base->x), fixed_t(base->y), 0);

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
    if (mp->flags.empty() || !sides::Real(p->team) || !Counts(p))
        return;

    if (flag_rest > 0)
    {
        flag_rest--; // it was stuck: the old way for a moment
        return;
    }
    const bool carrying = mp->CarriedFlag(p) != 0;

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
        // it has to spot who has its flag, and forgets them after three seconds
        const ctf::Flag &mine = mp->flags[p->team];
        const PlayerInfo *thief = mine.state == ctf::CARRIED ? game.FindPlayer(mine.carrier) : NULL;
        if (!thief || !thief->pawn)
            flag_seen = 0;
        else if (mp->CheckSight(pawn, thief->pawn))
            flag_seen = 3 * TICRATE;
        else
            flag_seen = max(0, flag_seen - 8);
        fixed_t within;
        flag_going = FlagGoal(p, flag_goal, within) && P_XYdist(pawn->pos, flag_goal) > within;
        if (flag_going)
        {
            if (!mp->botnav)
                mp->botnav = new BotNav(mp);
            BotNav &nav = *mp->botnav;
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
    if (P_XYdist(pawn->pos, flag_goal) < 64 && mp->GetSubsector(flag_goal.x, flag_goal.y)->sector->floorheight <= pawn->floorz + 24)
    {
        x = flag_goal.x;
        y = flag_goal.y;
    }
    else if (P_XYdist(pawn->pos, flag_step) < 24)
        flag_look = 0; // the next one

    const angle_t way = R_PointToAngle2(pawn->pos.x, pawn->pos.y, x, y);
    const bool fights = closest_enemy && closest_enemy->health > 0 && P_XYdist(pawn->pos, closest_enemy->pos) < 1000 &&
                        mp->CheckSight(pawn, closest_enemy);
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

    // doors, ledges, and whatever is in the way
    const bool slow = P_XYdist(pawn->pos, flag_last) < 2;
    flag_last = pawn->pos;
    flag_stuck = slow ? flag_stuck + 1 : max(0, flag_stuck - 2);
    int aside = 0;
    if (flag_stuck > 5)
    {
        if (flag_stuck % 8 == 0)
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

    // walks where it must while it looks at whom it fights
    const angle_t turn = way - (angle_t(cmd->yaw) << 16) + (aside > 0 ? angle_t(ANG90) : aside < 0 ? angle_t(0) - angle_t(ANG90) : 0);
    const int speed = 100 * B_SpeedFrac(bot_skill) / 128;
    const int f = (finecosine[turn >> ANGLETOFINESHIFT] * speed).floor(), s = (finesine[turn >> ANGLETOFINESHIFT] * speed).floor();
    cmd->forward = char(max(-100, min(100, f)));
    cmd->side = char(max(-80, min(80, -s)));
}

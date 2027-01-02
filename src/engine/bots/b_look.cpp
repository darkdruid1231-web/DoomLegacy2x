// Emacs style mode select -*- C++ -*-
//-----------------------------------------------------------------------------
//
// Copyright (C) 2002-2016 by DooM Legacy Team.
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
/// \brief What a bot looks for and picks: port of 1x b_look.c B_LookForThings and B_Reachable.
///
/// Distances are raw 16.16 ints, as in 1x, so that the comparisons agree to the last bit.

#include <stdio.h>
#include <stdlib.h>

#include "command.h"
#include "acbot.h"
#include "b_bot.h"
#include "b_path.h"
#include "cvars.h"
#include "d_items.h"
#include "dehacked.h"
#include "g_actor.h"
#include "g_blockmap.h"
#include "g_game.h"
#include "g_map.h"
#include "g_pawn.h"
#include "g_player.h"
#include "info.h"
#include "m_argv.h"
#include "m_random.h"
#include "p_enemy.h"
#include "p_maputl.h"
#include "r_defs.h"

#define TICTIME(x) (int((x)*TICRATE))
#define FIXINT(x) ((x) << 16)

/// 1x P_AproxDistance on raw fixed point values
static int AproxDist(int dx, int dy)
{
    dx = abs(dx);
    dy = abs(dy);
    return dx < dy ? dx + dy - (dx >> 1) : dx + dy - (dy >> 1);
}

/// the bot's own limits (1x p_inter.c max_armor, max_soul_health)
static int MaxArmor() { return 200; }
static int MaxSoulHealth() { return DEH.max_soul_health; }

//=================================================================
//   B_Reachable
//=================================================================
static Actor *bot_looker_mobj, *bot_dest_mobj;
static sector_t *bot_last_sector;

/// 1x PTR_QuickReachable
static bool PTR_QuickReachable(intercept_t *in)
{
    if (in->isaline)
    {
        line_t *line = in->line;

        if (!(line->flags & ML_TWOSIDED) || (line->flags & ML_BLOCKING))
            return false; // cannot continue

        // determine if going to use backsector/frontsector
        sector_t *s = (line->backsector == bot_last_sector) ? line->frontsector : line->backsector;
        fixed_t ceilingheight = s->ceilingheight;
        fixed_t floorheight = s->floorheight;

        int sector_height_diff = (floorheight - bot_last_sector->floorheight).floor();
        if (sector_height_diff < -24)
            return false; // cannot get back up

        if (sector_height_diff > 24)
        {
            if (cv_allowjump.value)
                return false; // cannot jump

            if ((sector_height_diff > 45) // highest jump
                || ((sector_height_diff > 37) && (bot_last_sector->floortype != FLOOR_WATER)))
                return false; // too high to jump
        }

        if (((ceilingheight == floorheight) && line->special) ||
            ((ceilingheight - floorheight) >= bot_looker_mobj->height)) // does it fit?
        {
            bot_last_sector = s;
            return true;
        }
        return false;
    }

    Actor *thing = in->thing;
    // care about solid things that can block our path
    if ((thing != bot_looker_mobj) && (thing != bot_dest_mobj) && (thing->flags & MF_SOLID))
        return false;

    return true;
}

bool ACBot::Reachable(Actor *mo)
{
    bot_looker_mobj = pawn;
    bot_last_sector = pawn->subsector->sector;
    bot_dest_mobj = mo;

    // bots shouldn't try to get stuff that's on a 3dfloor they can't get to (SSNTails 06-10-2003)
    if (pawn->subsector == mo->subsector && pawn->subsector->sector->ffloors)
    {
        for (ffloor_t *rover = mo->subsector->sector->ffloors; rover; rover = rover->next)
        {
            if (!(rover->flags & FF_SOLID) || !(rover->flags & FF_EXISTS))
                continue;

            if (*rover->topheight <= pawn->pos.z && mo->pos.z < *rover->topheight)
                return false;

            if (*rover->bottomheight >= pawn->pos.z + pawn->height && mo->pos.z > *rover->bottomheight)
                return false;
        }
    }

    return mp->blockmap->PathTraverse(pawn->pos, mo->pos, PT_ADDLINES | PT_ADDTHINGS, PTR_QuickReachable);
}

bool ACBot::ReachablePoint(fixed_t x, fixed_t y)
{
    bot_looker_mobj = pawn;
    bot_last_sector = pawn->subsector->sector;
    bot_dest_mobj = NULL;

    vec_t<fixed_t> r(x, y, 0);
    return mp->blockmap->PathTraverse(pawn->pos, r, PT_ADDLINES | PT_ADDTHINGS, PTR_QuickReachable);
}

//=================================================================
//   B_LookForThings
//=================================================================

/// 1x player_to_team_bot: the team of a player for the bots
static byte TeamOf(const PlayerInfo *p)
{
    // 1x looks at the skin in a game of teams by color and the other way round, so its bots take
    // everybody with the same skin for a friend.  That is not repeated.
    return cv_teamplay.value ? p->team : 0xFF;
}

/// Periodic value: 0..255, individualized for each id and mobj. 1x uses the address of the mobj
/// there, which no other build can repeat, so the player number stands in for it.
static byte Regulate(const PlayerInfo *p, int tic, int id, int on_time, int period_time)
{
    int pr = (tic + id + (p->number >> 1)) % period_time; // periodic ramp
    if (p->pawn->health < 5)                                 // more desperate
        pr -= TICRATE;                                       // add a second

    return (pr < on_time) ? 255 : 0;
}

enum weapon_bits_e
{
    WB_SHOT = 0x01,   // shotgun
    WB_SSG = 0x02,    // supershotgun
    WB_CHAIN = 0x04,  // chaingun
    WB_ROCKET = 0x08, // rocket launcher
    WB_PLASMA = 0x10, // plasma
    WB_BFG = 0x20     // BFG
};

/// 1x indexes ammo and weapons with the Doom numbers for both games; Heretic aliases them
/// (d_items.h am_goldwand = am_clip ...). These tables give the 2x ones.
struct SlotMap
{
    ammotype_t clip, shell, cell, misl;
    weapontype_t shotgun, supershotgun, chaingun, missile, plasma, bfg;
};
static const SlotMap doom_slots = {am_clip,    am_shell,      am_cell,   am_misl,   wp_shotgun,
                                   wp_supershotgun, wp_chaingun, wp_missile, wp_plasma, wp_bfg};
static const SlotMap heretic_slots = {am_goldwand, am_crossbow, am_blaster,   am_skullrod, wp_crossbow,
                                      wp_beak,     wp_blaster,  wp_skullrod, wp_phoenixrod, wp_mace};

void ACBot::ClearTargets()
{
    ReleaseHeldItem();
    best_item = closest_enemy = closest_missile = teammate = NULL;
    best_other_item = closest_other_enemy = closest_other_teammate = NULL;
    lastMobj = NULL;
}

/// Let go of the removed item that the bot still pointed at
void ACBot::ReleaseHeldItem()
{
    if (held_item)
        held_item->bot_holds--;
    held_item = NULL;
}

/// What the bot looked at went with the map: these pointers must not even be followed to let go of an item.
void ACBot::ForgetMap()
{
    ClearPath();
    held_item = NULL;
    ClearTargets();
    lastTarget = NULL;
    was_dead = true; // ResetState in the next one
}

/// Pointers to Actors that are about to be deleted
void ACBot::CheckPointers()
{
    Actor **refs[] = {&best_item,       &closest_enemy,         &closest_missile, &teammate,
                      &best_other_item, &closest_other_enemy,   &closest_other_teammate,
                      &lastMobj,        &lastTarget};
    // 1x keeps a removed item alive for as long as best_item points at it (reference count), and
    // the bot then sees it with health < 1 ("picked up by someone", b_game.c:2112)
    if (best_item && (best_item->eflags & MFE_REMOVE) && (best_item != held_item))
    {
        ReleaseHeldItem();
        held_item = best_item;
        held_item->bot_holds++;
        held_item->health = -1;
    }
    for (unsigned i = 0; i < sizeof(refs) / sizeof(refs[0]); i++)
        if (*refs[i] && ((*refs[i])->eflags & MFE_REMOVE) && (*refs[i] != held_item))
            *refs[i] = NULL;
    if (held_item && (best_item != held_item))
        ReleaseHeldItem();
}

void ACBot::B_LookForThings(byte attn)
{
    PlayerPawn *pmo = pawn;
    PlayerInfo *p = subject;
    const SlotMap &sm = (game.mode == gm_heretic) ? heretic_slots : doom_slots;
    const bool heretic = (game.mode == gm_heretic);

    Actor *best_item_ = NULL, *best_other_item_ = NULL;
    Actor *closest_enemy_ = NULL, *closest_other_enemy_ = NULL; // other = unseen
    Actor *closest_teammate = NULL, *closest_other_teammate_ = NULL;
    Actor *closest_missile_ = NULL;

    sector_t *cannot_reach = NULL;

    // 0x7C000000 does not overflow when a few units are added; limits the distance to 31700 units
    const int MAX_DISTANCE_INIT = 0x7C000000;
    int best_item_distance = MAX_DISTANCE_INIT;
    int best_other_item_distance = MAX_DISTANCE_INIT;
    int closest_missile_distance = MAX_DISTANCE_INIT;
    int closest_enemy_distance = MAX_DISTANCE_INIT;
    int closest_other_enemy_distance = MAX_DISTANCE_INIT;
    int closest_teammate_distance = MAX_DISTANCE_INIT;
    int closest_other_teammate_distance = MAX_DISTANCE_INIT;
    int thing_distance = 0;

    // item weight is the usefulness of the item, byte 0..10
    byte best_item_weight = 0;
    byte best_other_item_weight = 40; // only items better than this
    byte item_weight_ = 0;
    byte best_teammate_weight = 0;
    byte best_other_teammate_weight = 0;
    byte best_enemy_weight = 0;
    byte best_other_enemy_weight = 0;
    int enemy_weight_ = 0;

    byte health_bonus = 0;
    byte weapon_bonus = 0;
    byte armor_bonus = 0;

    const int deathmatch = (cv_deathmatch.value < 0x0F) ? (cv_deathmatch.value & 0x07) : 0;
    byte item_respawn = cv_itemrespawn.value || (deathmatch == 2);
    byte item_getable;

    byte ammo_weight_base = 1;
    byte ammo_weight[NUMAMMO];

    byte have_weapon = 0, have_ammo = 0, need_ammo = 0, have_weapon_ammo = 0, out_of_ammo = 0;

    weapontype_t weapon = wp_fist;

    // make the actions of the bot friendlier when playing coop with another player
    byte grab_index = cv_bot_grab.value;
    byte friend_concern = 5;
    const bool friend_summon = false; // TODO come here (1x ENABLE_COME_HERE)
    byte bot_team = 0;
    const bool pmo_friend = P_IsFriend(pmo);

    if (deathmatch)
    {
        // friend behavior is to team
        bot_team = TeamOf(p);
        if (bot_team == 0xFF)
        {
            bot_team = 0xF0; // no team, will not match 0xFF
            if (grab_index < 3)
                grab_index++;
        }
        else
            friend_concern = 50; // team
    }
    else if (pmo_friend && (grab_index <= 2))
    {
        friend_concern = 100;
        if (grab_index > 0)
            grab_index--;
    }

    if (cannot_reach_sector < unsigned(mp->numsectors))
        cannot_reach = &mp->sectors[cannot_reach_sector];

    static const byte thresh_soul_health_table[] = {8, 12, 24, 32, 32};
    static const byte thresh_armor_table[] = {8, 10, 16, 32, 32};
    static const int thresh_power_table[] = {0, 0, 15 * TICRATE, 32 * TICRATE, 100 * TICRATE};

    int thresh_soul_health = (MaxSoulHealth() * thresh_soul_health_table[grab_index]) >> 5;
    int thresh_armor = (MaxArmor() * thresh_armor_table[grab_index]) >> 5;
    int thresh_power = thresh_power_table[grab_index];

    static const byte health_index_table[5][5] = {
        {8, 10, 20, 30, 40},  // low
        {10, 25, 40, 50, 60}, // moderate
        {15, 30, 50, 65, 80}, // friend
        {40, 50, 60, 80, 100}, // grabby, previous non-deathmatch, no friends
        {40, 50, 60, 80, 100}, // selfish, previous behavior for comp
    };

    int health_index; // 0..5
    for (health_index = 0; health_index < 5; health_index++)
        if (pmo->health < health_index_table[cv_bot_grab.value][health_index])
            break;

    // old deathmatch behavior
    if (deathmatch && (cv_bot_grab.value == 4))
    {
        friend_concern = 0;
        thresh_soul_health = 200;
        thresh_armor = 200;
        thresh_power = 100 * TICRATE;
    }

    // these get cleared often, so they need not be checked for being dead
    closest_missile = best_item = best_other_item = NULL;
    teammate = closest_other_teammate = closest_enemy = closest_other_enemy = NULL;

    // weapon interests
    memset(ammo_weight, 0, sizeof(ammo_weight));

    // ammo
    if (pmo->ammo[sm.shell] >= 2)
        have_ammo |= WB_SHOT | WB_SSG;
    if (pmo->ammo[sm.clip] >= 4)
        have_ammo |= WB_CHAIN;
    if (pmo->ammo[sm.misl])
        have_ammo |= WB_ROCKET;
    if (pmo->ammo[sm.cell] >= 4)
        have_ammo |= WB_PLASMA | WB_BFG;

    // readyweapon
    int rw_type = wpnlev1info[pmo->readyweapon].ammo;
    byte rw_wgt = 0; // 0 to 64
    ammo_weight_base = 2;
    if (rw_type == am_noammo) // fist or chainsaw
    {
        out_of_ammo = 1;
        ammo_weight_base = 8; // out of ammo
    }
    else
    {
        unsigned rw_ammo = pmo->ammo[rw_type];
        if (rw_ammo == 0)
        {
            rw_wgt = 8;
            ammo_weight_base = 8; // out of ammo
        }
        else
            rw_wgt = 64 / (rw_ammo + 7);
        ammo_weight[rw_type] = rw_wgt;
    }

    // weapons and their ammo
    if (pmo->weaponowned[sm.shotgun])
        have_weapon |= WB_SHOT;
    if (pmo->weaponowned[sm.supershotgun])
        have_weapon |= WB_SSG;
    if (pmo->weaponowned[sm.chaingun])
    {
        have_weapon |= WB_CHAIN;
        ammo_weight[sm.clip] |= ammo_weight_base;
        if (pmo->ammo[sm.clip] < 8)
            ammo_weight[sm.clip] |= 6;
        else if (pmo->ammo[sm.clip] < pmo->maxammo[sm.clip])
            ammo_weight[sm.clip] |= 3;
    }
    if (pmo->weaponowned[sm.missile])
    {
        have_weapon |= WB_ROCKET;
        ammo_weight[sm.misl] |= ammo_weight_base;
        if (!(have_ammo & WB_ROCKET)) // launcher without ammo
            ammo_weight[sm.misl] |= 6;
        else if (pmo->ammo[sm.misl] < pmo->maxammo[sm.misl])
            ammo_weight[sm.misl] |= 3;
    }
    if (pmo->weaponowned[sm.plasma])
        have_weapon |= WB_PLASMA;
    if (pmo->weaponowned[sm.bfg])
        have_weapon |= WB_BFG;

    need_ammo = have_weapon & ~have_ammo;
    have_weapon_ammo = have_weapon & have_ammo;

    if (have_weapon & (WB_SHOT | WB_SSG))
    {
        ammo_weight[sm.shell] |= ammo_weight_base;
        if (need_ammo & (WB_SHOT | WB_SSG)) // shotgun without ammo
            ammo_weight[sm.shell] |= 6;
        else if (pmo->ammo[sm.shell] < pmo->maxammo[sm.shell])
            ammo_weight[sm.shell] |= 3;
    }

    if (have_weapon & (WB_PLASMA | WB_BFG))
    {
        ammo_weight[sm.cell] |= ammo_weight_base;
        if (need_ammo & WB_PLASMA) // plasma without ammo
            ammo_weight[sm.cell] |= 6;
        else if (pmo->ammo[sm.cell] < pmo->maxammo[sm.cell])
            ammo_weight[sm.cell] |= 3;
    }

    // ATTN, pay attention to specific classes of things
    if (attn == 0)
        attn = ATTN_item | ATTN_team | ATTN_enemy;

    if (attn & ATTN_heal)
    {
        health_bonus = 4;
        weapon_bonus = 0;
        armor_bonus = 0;
    }
    if (attn & ATTN_weapon)
    {
        weapon_bonus = 4;
        health_bonus = 0;
        armor_bonus = 0;
        health_index++;
    }
    if (attn & ATTN_armor)
    {
        weapon_bonus = 0;
        health_bonus = 0;
        armor_bonus = 4;
        health_index++;
    }

    const int skill_index = game.skill; // 1x gameskill, sk_baby 0 .. sk_nightmare 4

    // search through the list of all thinkers
    for (Thinker *th = mp->thinkercap.Next(); th != &mp->thinkercap; th = th->Next())
    {
        Actor *mo = th->Inherits<Actor>();
        if (!mo)
            continue;
        DActor *da = mo->Inherits<DActor>();
        mobjtype_t type = da ? da->type : MT_NONE;
        PlayerPawn *moply = mo->Inherits<PlayerPawn>();

        // temporaries that 1x declares at the top of the loop (gotos cannot jump over initializers)
        unsigned thdist;
        int tw, tw2;
        bool reachable;

        if (mo->health <= 0)
            continue;

        if (mo->subsector->sector == cannot_reach)
            continue; // ignore stuff in a sector that we cannot reach

        thing_distance = AproxDist((pmo->pos.x - mo->pos.x).value(), (pmo->pos.y - mo->pos.y).value());

        // the distance compare is limited to FIXINT(31740)
        if (thing_distance > FIXINT(12000))
            continue;

        thdist = thing_distance >> 16; // used in many tests

        // initialize to no weight, best items have greatest weight
        enemy_weight_ = 0;
        item_weight_ = 0;

        // helper dogs and friendly helpers on our side
        if (type == MT_DOGS || (da && int(type) == P_HelperType() && P_IsFriend(mo)))
        {
            if (P_IsFriend(pmo) == P_IsFriend(mo))
                continue;
        }

        if ((mo->flags & MF_MONSTER) || type == MT_SKULL)
        {
            // monsters
            if (friend_summon)
                continue; // don't hunt enemies when called

            if (P_IsFriend(pmo) == P_IsFriend(mo))
                continue; // a friend of this player (fix bots killing dogs)

            enemy_weight_ = 90;
            goto enemy_act;
        }
        else if ((type == MT_BARREL) || (type == MT_POD) || (mo->flags3 & MF3_TOUCHY))
        {
            // shootable things
            if (friend_summon)
                continue; // don't hunt barrels when called

            // lessen the bot fixation with shooting barrels
            if ((thdist > 80) && !out_of_ammo)
            {
                if (Regulate(p, mp->maptic + 2, MT_BARREL, TICTIME(4), TICTIME(15)))
                {
                    enemy_weight_ = 25; // fire 1/4 of the time
                    thdist <<= 1;       // thing distance is less important
                    goto enemy_act;
                }
            }
            continue;
        }
        else if (moply)
        {
            if (pmo == mo)
                continue; // ignore this bot

            {
                byte mo_team = TeamOf(moply->player);
                bool same_team;
                if (deathmatch)
                    same_team = (bot_team == mo_team);
                else
                    same_team = (P_IsFriend(pmo) == P_IsFriend(mo));

                if (same_team)
                {
                    if (friend_concern && thdist < 280)
                        friend_concern = 200; // leave items for the friend

                    goto teammate_act; // player as teammate
                }

                if (deathmatch) // not the same team
                {
                    enemy_weight_ = 110; // going to add some bonus and distance
                    if (moply->player && moply->player->bot)
                        enemy_weight_ = 90;
                    goto enemy_act; // player as enemy
                }
            }
            continue;
        }
        else if (mo->flags & MF_MISSILE) // is it a threatening missile
        {
            if ((mo->owner != pmo) // if it is an enemy's missile I had better avoid it
                && (thdist <= 300) && (thing_distance > 100) // too late
                && (thing_distance < closest_missile_distance))
            {
                // a missile's "target" is actually its owner: see if the missile is heading my
                // way, if it will be closer to me next tick it is heading at least somewhat towards
                // me, so better dodge it
                if (AproxDist((pmo->pos.x + pmo->vel.x - (mo->pos.x + mo->vel.x)).value(),
                              (pmo->pos.y + pmo->vel.y - (mo->pos.y + mo->vel.y)).value()) < thing_distance)
                {
                    closest_missile_distance = thing_distance;
                    closest_missile_ = mo;
                }
            }
            continue;
        }
        else if ((mo->flags & MF_SPECIAL) || (mo->flags & MF_DROPPED)) // most likely a pickup
        {
            if (friend_summon)
                continue; // don't hunt items when called

            item_getable = (mo->flags & MF_DROPPED) || item_respawn;
            if (heretic)
            {
                switch (type)
                {
                case MT_ARTIINVULNERABILITY: // invulnerability, always run to get it
                    if (pmo->powers[pw_invulnerability] < thresh_power)
                    {
                        item_weight_ = 10;
                        goto special_act;
                    }
                    break;
                case MT_ARTIINVISIBILITY:
                    if (pmo->powers[pw_invisibility] < thresh_power)
                    {
                        item_weight_ = 9;
                        goto special_act;
                    }
                    break;
                case MT_ARTISUPERHEAL: // soul sphere
                    if (pmo->health < thresh_soul_health)
                    {
                        item_weight_ = 8;
                        goto health_act2;
                    }
                    break;
                case MT_ITEMSHIELD2: // blue armor
                    if ((pmo->armorpoints[0] < thresh_armor) && (friend_concern < 60))
                    {
                        item_weight_ = 8;
                        goto armor_act;
                    }
                    break;
                case MT_ITEMSHIELD1: // green armor
                    if (pmo->armorpoints[0] < (thresh_armor >> 1))
                    {
                        item_weight_ = 5;
                        goto armor_act;
                    }
                    break;
                case MT_HEALTHFLASK: // medication (1x MT_STIM)
                    if (health_index < 5)
                    {
                        static const byte stim_weight[5] = {7, 6, 5, 4, 3};
                        item_weight_ += stim_weight[health_index];
                        goto health_act1;
                    }
                    break;
                case MT_HEALINGBOTTLE: // health potion (1x MT_BON1)
                    if (pmo->health < thresh_soul_health)
                    {
                        item_weight_ = 1;
                        goto health_act1;
                    }
                    break;

                    // weapons
                case MT_WCROSSBOW:
                    weapon = wp_crossbow;
                    if (!pmo->weaponowned[wp_crossbow])
                    {
                        item_weight_ = (have_weapon_ammo & (WB_SSG | WB_CHAIN | WB_ROCKET | WB_PLASMA)) ? 4 : 6;
                        goto weapon_act;
                    }
                    else if (pmo->ammo[am_crossbow] < pmo->maxammo[am_crossbow])
                        goto weapon_act_re3;
                    break;
                case MT_WBLASTER:
                    weapon = wp_blaster;
                    if (!pmo->weaponowned[wp_blaster])
                    {
                        item_weight_ = (have_weapon_ammo & (WB_SSG | WB_ROCKET | WB_PLASMA)) ? 5 : 6;
                        goto weapon_act;
                    }
                    else if (pmo->ammo[am_blaster] < pmo->maxammo[am_blaster])
                        goto weapon_act_re3;
                    break;
                case MT_WSKULLROD:
                    weapon = wp_skullrod;
                    if (!pmo->weaponowned[wp_skullrod])
                    {
                        item_weight_ = (have_weapon_ammo & (WB_SSG | WB_CHAIN | WB_PLASMA)) ? 5 : 7;
                        goto weapon_act;
                    }
                    else if (pmo->ammo[am_skullrod] < pmo->maxammo[am_skullrod])
                        goto weapon_act_re3;
                    break;
                case MT_WPHOENIXROD:
                    weapon = wp_phoenixrod;
                    if (!pmo->weaponowned[wp_phoenixrod])
                    {
                        item_weight_ = (have_weapon_ammo & (WB_SSG | WB_CHAIN | WB_ROCKET)) ? 5 : 7;
                        goto weapon_act;
                    }
                    else if (pmo->ammo[am_phoenixrod] < pmo->maxammo[am_phoenixrod])
                        goto weapon_act_re3;
                    break;
                case MT_WMACE:
                    weapon = wp_mace;
                    if (!pmo->weaponowned[wp_mace])
                    {
                        item_weight_ = (have_weapon_ammo & (WB_SSG | WB_CHAIN | WB_ROCKET | WB_PLASMA)) ? 5 : 7;
                        goto weapon_act;
                    }
                    else if (pmo->ammo[am_phoenixrod] < pmo->maxammo[am_phoenixrod])
                        goto weapon_act_re3; // 1x tests the same ammo as for the phoenix rod
                    break;

                    // ammo
                case MT_AMGWNDWIMPY:
                case MT_AMGWNDHEFTY:
                    item_weight_ = ammo_weight[am_goldwand];
                    goto ammo_act;
                case MT_AMCBOWWIMPY:
                case MT_AMCBOWHEFTY:
                    item_weight_ = ammo_weight[am_crossbow];
                    goto ammo_act;
                case MT_AMBLSRWIMPY:
                case MT_AMBLSRHEFTY:
                    item_weight_ = ammo_weight[am_blaster];
                    goto ammo_act;
                case MT_AMSKRDWIMPY:
                case MT_AMSKRDHEFTY:
                    item_weight_ = ammo_weight[am_skullrod];
                    goto ammo_act;
                case MT_AMPHRDWIMPY:
                case MT_AMPHRDHEFTY:
                    item_weight_ = ammo_weight[am_phoenixrod];
                    goto ammo_act;
                case MT_AMMACEWIMPY:
                case MT_AMMACEHEFTY:
                    item_weight_ = ammo_weight[am_mace];
                    goto ammo_act;
                default:
                    goto common_item;
                }
            }
            else
                switch (type)
                {
                case MT_INV: // invulnerability, always run to get it
                    if (pmo->powers[pw_invulnerability] < thresh_power)
                    {
                        static const byte pinv_weight[5] = {2, 5, 6, 8, 10};
                        item_weight_ = pinv_weight[skill_index];
                        goto special_act;
                    }
                    break;
                case MT_MEGA:
                    if ((pmo->health < thresh_soul_health || pmo->armorpoints[0] < thresh_armor) &&
                        (friend_concern < 35))
                    {
                        static const byte mega_weight[5] = {2, 4, 5, 7, 9};
                        item_weight_ = mega_weight[skill_index];
                        goto health_act2;
                    }
                    break;
                case MT_INS: // invisibility
                    if (pmo->powers[pw_invisibility] < thresh_power)
                    {
                        static const byte pins_weight[5] = {2, 3, 5, 7, 9};
                        item_weight_ = pins_weight[skill_index];
                        goto special_act;
                    }
                    break;
                case MT_SOULSPHERE:
                    if ((pmo->health < thresh_soul_health) && (friend_concern < 40))
                    {
                        static const byte soul_weight[5] = {1, 2, 4, 6, 9};
                        item_weight_ = soul_weight[skill_index];
                        goto health_act2;
                    }
                    break;
                case MT_BLUEARMOR: // if we have >= max armor, it is impossible to get
                    if ((pmo->armorpoints[0] < thresh_armor) && (friend_concern < 60))
                    {
                        static const byte arm2_weight[5] = {1, 2, 4, 6, 8};
                        item_weight_ = arm2_weight[skill_index];
                        goto armor_act;
                    }
                    break;
                case MT_BERSERKPACK:
                    if (health_index < 5)
                    {
                        static const byte pstr_weight[5][5] = {
                            {9, 9, 9, 8, 7}, // sk_baby
                            {9, 9, 8, 7, 6}, // sk_easy
                            {9, 8, 7, 6, 5}, // sk_medium
                            {9, 8, 7, 5, 4}, // sk_hard
                            {7, 6, 5, 4, 3}  // sk_nightmare
                        };
                        item_weight_ = pstr_weight[skill_index][health_index];
                        goto health_act2;
                    }
                    else if ((pmo->powers[pw_strength] < thresh_power) && (friend_concern < 40))
                    {
                        item_weight_ = 2;
                        goto health_act1;
                    }
                    break;
                case MT_GREENARMOR:
                    if (pmo->armorpoints[0] < thresh_armor / 2)
                    {
                        static const byte arm1_weight[5] = {1, 2, 3, 4, 5};
                        item_weight_ = arm1_weight[skill_index];
                        goto armor_act;
                    }
                    break;
                case MT_MEDI:
                    item_weight_ = health_bonus; // total health_bonus*2
                    // fallthrough
                case MT_STIM:
                    if (health_index < 5)
                    {
                        static const byte medi_weight[5][5] = {
                            {2, 2, 1, 1, 1}, // sk_baby
                            {3, 3, 2, 1, 1}, // sk_easy
                            {4, 4, 3, 2, 1}, // sk_medium
                            {5, 5, 4, 3, 2}, // sk_hard
                            {6, 6, 5, 4, 3}  // sk_nightmare
                        };
                        item_weight_ += medi_weight[skill_index][health_index];
                        goto health_act1;
                    }
                    break;
                case MT_HEALTHBONUS:
                    if (pmo->health < thresh_soul_health)
                    {
                        item_weight_ = 1;
                        goto health_act1;
                    }
                    break;
                case MT_ARMORBONUS:
                    if (pmo->armorpoints[0] < thresh_armor)
                    {
                        item_weight_ = 1;
                        goto armor_act;
                    }
                    break;

                    // weapons
                case MT_SHOTGUN:
                    weapon = wp_shotgun;
                    if (!pmo->weaponowned[wp_shotgun])
                    {
                        item_weight_ = (have_weapon_ammo & (WB_SSG | WB_CHAIN | WB_ROCKET | WB_PLASMA)) ? 4 : 6;
                        goto weapon_act;
                    }
                    else if (ammo_weight[am_shell] >= 3)
                        goto weapon_act_re3;
                    break;
                case MT_CHAINGUN:
                    weapon = wp_chaingun;
                    if (!pmo->weaponowned[wp_chaingun])
                    {
                        item_weight_ = (have_weapon_ammo & (WB_SSG | WB_ROCKET | WB_PLASMA)) ? 5 : 6;
                        goto weapon_act;
                    }
                    else if (ammo_weight[am_clip] >= 3)
                        goto weapon_act_re3;
                    break;
                case MT_ROCKETLAUNCH:
                    weapon = wp_missile;
                    if (!pmo->weaponowned[wp_missile])
                    {
                        item_weight_ = (have_weapon_ammo & (WB_SSG | WB_CHAIN | WB_PLASMA)) ? 5 : 7;
                        goto weapon_act;
                    }
                    else if (ammo_weight[am_misl] >= 3)
                        goto weapon_act_re3;
                    break;
                case MT_PLASMAGUN:
                    weapon = wp_plasma;
                    if (!pmo->weaponowned[wp_plasma])
                    {
                        item_weight_ = (have_weapon_ammo & (WB_SSG | WB_CHAIN | WB_ROCKET)) ? 5 : 7;
                        goto weapon_act;
                    }
                    else if (ammo_weight[am_cell] >= 3)
                        goto weapon_act_re3;
                    break;
                case MT_BFG9000:
                    weapon = wp_bfg;
                    if (!pmo->weaponowned[wp_bfg])
                    {
                        item_weight_ = (have_weapon_ammo & (WB_SSG | WB_CHAIN | WB_ROCKET | WB_PLASMA)) ? 5 : 7;
                        goto weapon_act;
                    }
                    else if (ammo_weight[am_cell] >= 3)
                        goto weapon_act_re3;
                    break;
                case MT_SUPERSHOTGUN:
                    weapon = wp_supershotgun;
                    if (!pmo->weaponowned[wp_supershotgun])
                    {
                        item_weight_ = (have_weapon_ammo & (WB_CHAIN | WB_ROCKET | WB_PLASMA)) ? 5 : 7;
                        goto weapon_act;
                    }
                    else if (ammo_weight[am_shell] >= 3)
                        goto weapon_act_re3;
                    break;

                    // ammo
                case MT_CLIP:
                case MT_AMMOBOX:
                    item_weight_ = ammo_weight[am_clip];
                    goto ammo_act;
                case MT_SHELL:
                case MT_SHELLBOX:
                    item_weight_ = ammo_weight[am_shell];
                    goto ammo_act;
                case MT_ROCKETAMMO:
                case MT_ROCKETBOX:
                    item_weight_ = ammo_weight[am_misl];
                    goto ammo_act;
                case MT_CELL:
                case MT_CELLPACK:
                    item_weight_ = ammo_weight[am_cell];
                    goto ammo_act;

                default:
                    goto common_item; // items common to Heretic and Doom
                }
            continue;

        common_item:
            if (friend_concern < 10)
            {
                // items that are only taken if not a friend
                int key_card = 0;
                switch (type)
                {
                case MT_BLUECARD:
                    key_card = it_bluecard;
                    goto test_key_card;
                case MT_BLUESKULL:
                    key_card = it_blueskull;
                    goto test_key_card;
                case MT_REDCARD:
                    key_card = it_redcard;
                    goto test_key_card;
                case MT_REDSKULL:
                    key_card = it_redskull;
                    goto test_key_card;
                case MT_YELLOWCARD:
                    key_card = it_yellowcard;
                    goto test_key_card;
                case MT_YELLOWSKULL:
                    key_card = it_yellowskull;
                test_key_card:
                    if (!(pmo->keycards & key_card))
                        goto key_act;
                    break;
                default:
                    break;
                }
            }

            continue;

        special_act:
            goto item_check;

        health_act2: // + 2 * health_bonus
            item_weight_ += health_bonus;
        health_act1: // + 1 * health_bonus
            item_weight_ += health_bonus;
            goto item_check;

        armor_act:
            item_weight_ += armor_bonus;
            goto item_check;

        weapon_act_re3: // only if item_getable
            if (!item_getable)
                continue;

            item_weight_ = 3;
            goto weapon_multiplayer_check;

        weapon_act:
            item_weight_ += weapon_bonus;

        weapon_multiplayer_check:
            // multiplayer pickup logic of P_GiveWeapon will prevent the bot from picking this up
            if (game.multiplayer && (cv_deathmatch.value != 2) && !(mo->flags & MF_DROPPED))
            {
                if (pmo->weaponowned[weapon])
                    continue; // cannot pick it up again
            }
            goto item_check;

        ammo_act:
            item_weight_ += weapon_bonus;
            goto item_check;

        key_act:
            item_weight_ = 5;

        item_check:
            item_weight_ *= 8;                                // 0..80
            item_weight_ += (20 * 100) / (thdist + 100);      // + 0..20

            if (((item_weight_ > best_item_weight) && ((thing_distance - FIXINT(200)) < best_item_distance)) ||
                (((item_weight_ + 20) > best_item_weight) && (thing_distance < best_item_distance)))
            {
                if (mp->CheckSight(pmo, mo) && Reachable(mo))
                {
                    // pass the best to _other_
                    if (((best_item_weight > best_other_item_weight) &&
                         ((best_item_distance - FIXINT(200)) < best_other_item_distance)) ||
                        (((best_item_weight + 20) > best_other_item_weight) &&
                         (best_item_distance < best_other_item_distance)))
                    {
                        // does not need a reachable test, as the best was already tested
                        best_other_item_ = best_item_;
                        best_other_item_distance = best_item_distance;
                        best_other_item_weight = best_item_weight;
                    }

                    // select this item
                    best_item_ = mo;
                    best_item_distance = thing_distance;
                    best_item_weight = item_weight_;
                    continue;
                }
            }

            if (((item_weight_ > best_other_item_weight) &&
                 ((thing_distance - FIXINT(200)) < best_other_item_distance)) ||
                (((item_weight_ + 20) > best_other_item_weight) && (thing_distance < best_other_item_distance)))
            {
                // if this item is not getable now, may use a search later to find a path to it.
                // Do all possible tests before investing in this expensive node search.
                SearchNode_t *tempNode = mp->botnodes->GetNodeAt(mo->pos);
                if (tempNode) // is reachable node
                {
                    best_other_item_ = mo;
                    best_other_item_distance = thing_distance;
                    best_other_item_weight = item_weight_;
                    continue;
                }
            }
            continue;
            // END item_act
        }
        continue;

    enemy_act:
        // reduce constant firing; handles monsters and deathmatch players
        if (enemy_weight_)
        {
            // enemy_weight 25..110, but 110 is important
            tw = enemy_weight_ * 80 / 100; // 80%

            // distance 40%
            tw += (40 * 100) / (thdist + 100); // distance into weight
            if (mo->health < 50)
                tw += (50 - mo->health) / 5; // reduce their numbers priority

            tw += (B_Random() & 0x0F); // random 0 to 16, to alternate between equals

            if (tw < 50)
                continue;

            if (tw > 250)
                tw = 250;

            // preliminary check, to avoid the costly CheckSight when possible
            if (((tw > best_enemy_weight) && ((thing_distance - FIXINT(200)) < closest_enemy_distance)) ||
                (((tw + 20) > best_enemy_weight) && (thing_distance < closest_enemy_distance)))
            {
                byte seen = mp->CheckSight(pmo, mo);
                // if it is deathmatch, players have priority, so the closest player is targeted,
                // otherwise the closest monster
                if (seen)
                {
                    // consider the old as _other_ best
                    if (((best_enemy_weight > best_other_enemy_weight) &&
                         ((closest_enemy_distance - FIXINT(200)) < closest_other_enemy_distance)) ||
                        (((best_enemy_weight + 40) > best_other_enemy_weight) &&
                         (closest_enemy_distance < closest_other_enemy_distance)))
                    {
                        best_other_enemy_weight = best_enemy_weight;
                        closest_other_enemy_distance = closest_enemy_distance;
                        closest_other_enemy_ = closest_enemy_;
                    }

                    best_enemy_weight = tw;
                    closest_enemy_distance = thing_distance;
                    closest_enemy_ = mo;
                    continue;
                }
                else
                {
                    // an unseen enemy must be an important or very close enemy to be considered
                    tw >>= 1;
                    if (tw > 100)
                        tw = 100;
                }
            }

            // _other_ enemy
            if (((tw > best_other_enemy_weight) && ((thing_distance - FIXINT(200)) < closest_other_enemy_distance)) ||
                (((tw + 40) > best_other_enemy_weight) && (thing_distance < closest_other_enemy_distance)))
            {
                SearchNode_t *tempNode = mp->botnodes->GetNodeAt(mo->pos);
                if (tempNode) // can be reached
                {
                    best_other_enemy_weight = tw;
                    closest_other_enemy_distance = thing_distance;
                    closest_other_enemy_ = mo;
                    continue;
                }
            }
            continue;
        }
        continue;
        // END enemy_act

    teammate_act:
        // player as teammate: reject when too close, or too far, will run too much
        tw = 50 + ((100 - mo->health) >> 2); // an injured friend has precedence

        if (moply->player && moply->player->bot)
            tw >>= 1; // bots have half weight

        reachable = Reachable(mo); // can reach this teammate
        if (reachable)
        {
            tw2 = tw + ((40 * 100) / (abs(int(thdist) - 1000) + 100)); // closest to 1000 away
            if (tw2 > 250)
                tw2 = 250;

            if (((tw2 + 10) > best_teammate_weight) && (thing_distance < closest_teammate_distance))
            {
                // consider the old best for _other_
                if (((best_teammate_weight + 10) > best_other_teammate_weight) &&
                    (closest_teammate_distance < closest_other_teammate_distance))
                {
                    // already known to be reachable
                    best_other_teammate_weight = best_teammate_weight;
                    closest_other_teammate_distance = closest_teammate_distance;
                    closest_other_teammate_ = closest_teammate;
                }

                // new closest teammate
                best_teammate_weight = tw2;
                closest_teammate_distance = thing_distance;
                closest_teammate = mo;
                continue;
            }
        }

        // unreachable, or not the best
        tw += (40 * 100) / (abs(int(thdist) - 300) + 100); // closest
        if (tw > 250)
            tw = 250;

        if (((tw + 10) > best_other_teammate_weight) && (thing_distance < closest_other_teammate_distance))
        {
            if (!reachable)
            {
                // do not invest in this node search unless this teammate passes the weight tests first
                SearchNode_t *tempNode = mp->botnodes->GetNodeAt(mo->pos);
                if (!tempNode)
                    continue; // not a reachable node

                tw >>= 1; // unseen have half weight
            }

            best_other_teammate_weight = tw;
            closest_other_teammate_distance = closest_teammate_distance; // as in 1x
            closest_other_teammate_ = closest_teammate;                  // as in 1x
        }
        continue;
        // END teammate_act
    } // thinker

    // if an item has a good weight, get it no matter what, else only if we have no target/enemy
    if ((best_item_weight > 5) || (best_item_weight && !closest_enemy_))
    {
        best_item = best_item_;
        item_weight = best_item_weight;
    }

    if (best_other_item_ && (best_other_item_weight > 5))
    {
        best_other_item = best_other_item_;
        other_item_weight = best_other_item_weight;
    }

    if (closest_enemy_ && (best_enemy_weight > 5))
    {
        closest_enemy = closest_enemy_;
        enemy_weight = best_enemy_weight;
    }

    if (closest_other_enemy_ && (best_other_enemy_weight > 5))
    {
        closest_other_enemy = closest_other_enemy_;
        other_enemy_weight = best_other_enemy_weight;
    }

    if (closest_teammate && (best_teammate_weight > 5))
    {
        teammate = closest_teammate;
        teammate_weight = best_teammate_weight;
        if (best_teammate_weight > 180)
        {
            best_item = NULL;
            closest_enemy = NULL;
        }
    }

    if (closest_other_teammate_ && (best_other_teammate_weight > 5))
    {
        closest_other_teammate = closest_other_teammate_;
        other_teammate_weight = best_other_teammate_weight;
    }

    if (closest_missile_)
        closest_missile = closest_missile_;
}

//=================================================================
//   Parity dump
//=================================================================

static void DumpActor(FILE *f, const Actor *a, int weight)
{
    if (a)
        fprintf(f, " %d,%d,%d", a->pos.x.floor(), a->pos.y.floor(), weight);
    else
        fprintf(f, " -");
}

/// -lookdump FILE: one line per look, as the 1x reference patch (DL_LOOKDUMP):
/// "K tic bestitem otheritem enemy otherenemy teammate otherteammate missile", "x,y,weight" each
void ACBot::DumpLook()
{
    static FILE *f = NULL;
    static bool init = false;
    if (!init)
    {
        init = true;
        if (M_CheckParm("-lookdump") && M_IsNextParm())
            f = fopen(M_GetNextParm(), "w");
    }
    if (!f)
        return;
    fprintf(f, "K %u", unsigned(mp->maptic) + 1);
    DumpActor(f, best_item, item_weight);
    DumpActor(f, best_other_item, other_item_weight);
    DumpActor(f, closest_enemy, enemy_weight);
    DumpActor(f, closest_other_enemy, other_enemy_weight);
    DumpActor(f, teammate, teammate_weight);
    DumpActor(f, closest_other_teammate, other_teammate_weight);
    DumpActor(f, closest_missile, 0);
    fprintf(f, "\n");
    fflush(f);
}

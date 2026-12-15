// Emacs style mode select -*- C++ -*-
//-----------------------------------------------------------------------------
//
// Copyright (C) 2002-2026 by DooM Legacy Team.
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
/// \brief Port of the Doom Legacy 1.48 bot AI (b_game.c B_BuildTiccmd and its helpers).
///
/// The structure of the 1x code (a task machine written with gotos) is kept on purpose, so that
/// the two can be compared line by line. Computations that depend on the 16.16 representation are
/// done on raw ints, as in 1x. 1x cmd.forwardmove 25/50 is walk/run, 2x cmd->forward is 50/100.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "acbot.h"
#include "b_bot.h"
#include "b_path.h"
#include "command.h"
#include "compat.h"
#include "cvars.h"
#include "d_items.h"
#include "d_ticcmd.h"
#include "g_actor.h"
#include "g_game.h"
#include "g_map.h"
#include "g_pawn.h"
#include "g_player.h"
#include "info.h"
#include "m_random.h"
#include "p_enemy.h"
#include "p_maputl.h"
#include "r_defs.h"
#include "tables.h"

extern consvar_t cv_mbf_distfriend;

#define DL_LBL(n) do{ if(getenv("DL_DBGCMD")){FILE*df=fopen(getenv("DL_DBGCMD"),"a");fprintf(df,"L%s\n",n);fclose(df);} }while(0)
#define TICTIME(x) (int((x)*TICRATE))
#define FIXINT(x) ((x) << 16)
// x in percent of full speed
#define BOTSPEEDPER(x) ((int)((x)*128 / 100))
#define ANG(d) ((angle_t)((d) * (ANG45 / 45)))

static inline int R(fixed_t f) { return int(f.value()); }
static inline fixed_t Fx(int v) { return fixed_t(v, true); }

/// 1x FixedMul on raw ints
static inline int FMul(int a, int b) { return int(((long long)a * b) >> 16); }

static int AproxDist(int dx, int dy)
{
    dx = abs(dx);
    dy = abs(dy);
    return dx < dy ? dx + dy - (dx >> 1) : dx + dy - (dy >> 1);
}

static int AproxDistMobj(const Actor *a, const Actor *b)
{
    return AproxDist(R(a->pos.x) - R(b->pos.x), R(a->pos.y) - R(b->pos.y));
}

//=================================================================
//   Weapon tables (b_game.c:394), indexed by the 1x weapon slot
//=================================================================
enum
{
    BWF_hand = 0x01,
    BWF_linescan = 0x02,
    BWF_missile_speed = 0x04,
    BWF_explode = 0x08,
    BWF_ground = 0x10,
    BWF_adv_area = 0x20
};

struct bot_weapon_t
{
    weapontype_t wp; ///< the 2x weapon of the 1x slot
    int ammo;        ///< ammotype_t, am_noammo = -1
    short range;
    byte flags;
    mobjtype_t missile;
};

static const bot_weapon_t doom_weapons[9] = {
    {wp_fist, am_noammo, 20, BWF_hand, MT_NONE},
    {wp_pistol, am_clip, 512, BWF_linescan, MT_NONE},
    {wp_shotgun, am_shell, 512, BWF_linescan, MT_NONE},
    {wp_chaingun, am_clip, 512, BWF_linescan, MT_NONE},
    {wp_missile, am_misl, 1024, BWF_missile_speed | BWF_explode, MT_ROCKET},
    {wp_plasma, am_cell, 1024, BWF_missile_speed, MT_PLASMA},
    {wp_bfg, am_cell, 1024, BWF_missile_speed | BWF_explode, MT_BFG},
    {wp_chainsaw, am_noammo, 20, BWF_hand, MT_NONE},
    {wp_supershotgun, am_shell, 400, BWF_linescan, MT_NONE},
};

static const bot_weapon_t heretic_weapons[9] = {
    {wp_staff, am_noammo, 20, BWF_hand, MT_NONE},
    {wp_goldwand, am_goldwand, 350, BWF_linescan, MT_NONE},
    {wp_crossbow, am_crossbow, 360, BWF_missile_speed | BWF_linescan, MT_CRBOWFX1},
    {wp_blaster, am_blaster, 600, BWF_missile_speed | BWF_linescan, MT_BLASTERFX1},
    {wp_skullrod, am_skullrod, 1024, BWF_missile_speed | BWF_explode, MT_HORNRODFX1},
    {wp_phoenixrod, am_phoenixrod, 800, BWF_missile_speed | BWF_adv_area, MT_PHOENIXFX1},
    {wp_mace, am_mace, 1000, BWF_missile_speed | BWF_ground | BWF_explode, MT_MACEFX4},
    {wp_gauntlets, am_noammo, 25, BWF_hand, MT_NONE},
    {wp_beak, am_noammo, 20, BWF_hand, MT_NONE},
};

static const bot_weapon_t *Weapons()
{
    return (game.mode == gm_heretic) ? heretic_weapons : doom_weapons;
}

/// The 1x slot of a 2x weapon (0 if the game has none such, e.g. Hexen)
static int WeaponSlot(weapontype_t w)
{
    const bot_weapon_t *t = Weapons();
    for (int i = 0; i < 9; i++)
        if (t[i].wp == w)
            return i;
    return 0;
}

// b_game.c:660 error multiplier by bot skill
static const byte bot_angle_error_table[] = {63, 50, 39, 28, 17, 9};
// b_game.c:~190, turning 180 degrees needs to be slower than 90
static const int bot_angle_turn_speed[9] = {300, 500, 750, 1000, 1500, 2000, 2400, 2700, 2900};
// b_game.c:1225
static const short bot_strafe_dist[6] = {20, 32, 150, 150, 350, 650};
// b_game.c:1238, indexed by the upper 4 bits of abs(angle)
static const byte turn_forwspeed[] = {BOTSPEEDPER(99), BOTSPEEDPER(50), BOTSPEEDPER(15), BOTSPEEDPER(8),
                                      0, 0, 0, 0};
// b_game.c:~188, same as 1x with NEWTICRATERATIO 1
static const int botforwardmove1x[2] = {25, 50};
static const int botsidemove1x[2] = {24, 40};

// b_game.c:~1075 missile prediction multiplier * 8, by bot skill
static const byte bot_skill_to_missile_mult[6] = {0, 17, 14, 3, 11, 6};

// Hold a signed value in a bot's 16 bit angle
static inline int Turn16(int v) { return int(short(v)); }

//=================================================================
//   Turning (b_game.c:685)
//=================================================================

/// 1x B_turn_towards_angle: returns the angle left to turn, 0 when within thresh_angle
int ACBot::TurnTowardsAngle(angle_t angle, angle_t thresh_angle)
{
    int delta = int(angle - pawn->yaw);
    angle_t abs_delta = angle_t(delta < 0 ? -delta : delta);

    if (abs_delta <= thresh_angle)
    {
        int re = 128 - int(B_Random());
        angle += angle_t(re * bot_angle_error_table[bot_skill]) << 12;
        turn_timer = 0;
        cmd->yaw = short(int(angle) >> 16);
        return 0;
    }

    int ts_index = abs_delta >> 28;
    int turnspeed = bot_angle_turn_speed[ts_index];
    if (delta < 0)
        cmd->yaw = short(cmd->yaw - turnspeed);
    else
        cmd->yaw = short(cmd->yaw + turnspeed);
    return delta;
}

/// 1x B_turn_towards_point
int ACBot::TurnTowardsPoint1x(fixed_t x, fixed_t y)
{
    angle_t angle = R_PointToAngle2(pawn->pos.x, pawn->pos.y, x, y);
    turn_angle = byte(angle >> 24);
    return TurnTowardsAngle(angle, ANG(5));
}

/// 1x B_turn_away_point
int ACBot::TurnAwayPoint(fixed_t x, fixed_t y)
{
    angle_t angle = R_PointToAngle2(pawn->pos.x, pawn->pos.y, x, y);
    int delta = int(angle - pawn->yaw);
    angle_t abs_delta = angle_t(delta < 0 ? -delta : delta);

    if (abs_delta < ANG(135))
    {
        int ts_index = abs_delta >> 28;
        int turnspeed = bot_angle_turn_speed[ts_index];
        if (delta < 0)
            cmd->yaw = short(cmd->yaw + turnspeed);
        else
            cmd->yaw = short(cmd->yaw - turnspeed);
        turn_angle = byte((angle + ANG180) >> 24);
        return delta;
    }

    turn_timer = 0;
    return 0;
}

/// 1x B_rel_angle_to_mobj
int ACBot::RelAngleToMobj(Actor *mo)
{
    angle_t angle = R_PointToAngle2(pawn->pos.x, pawn->pos.y, mo->pos.x, mo->pos.y);
    return int(angle - pawn->yaw);
}

//=================================================================
//   Sector damage (b_game.c:1157)
//=================================================================
struct sector_damage_entry_t
{
    byte sector_type;
    byte sector_damage;
};

static const sector_damage_entry_t sector_damage_table[] = {
    // Doom
    {5, 10}, {7, 5}, {11, 20}, {16, 20},
    // Heretic
    {4, 5}, {5, 5}, {7, 4}, {16, 8},
    // Boom
    {1, 5}, {2, 10}, {3, 20},
};

/// 1x bot_sector_damage: possible damage in one tic of entering the sector, 0 to 200
byte ACBot::SectorDamage(sector_t *sec)
{
    if (!sec->special)
        return 0;

    bool ironfeet = pawn->powers[pw_ironfeet] > 0;
    bool invul = pawn->powers[pw_invulnerability] > 0;

    unsigned spec16 = unsigned(sec->special) & 0xFFFF;
    int spec = 0, indx = 0, indx_cnt = 4;

    if (!(ironfeet || invul))
    {
        if (spec16 < 32)
        {
            spec = spec16;
            indx = (game.mode == gm_heretic) ? 4 : 0;
            indx_cnt = 4;
        }
        else
        {
            // Boom generalized sector
            spec = (spec16 & 0x60) >> 5;
            if (spec >= 4)
                return 0;
            indx = 7;
            indx_cnt = 3;
        }

        while (indx_cnt--)
        {
            if (sector_damage_table[indx].sector_type == spec)
                return sector_damage_table[indx].sector_damage;
            indx++;
        }
    }
    return 0;
}

//=================================================================
//   Weapons (b_game.c:807, 965, 1115)
//=================================================================

/// 1x B_AimWeapon: aim at the enemy and fire
void ACBot::AimWeapon1x(Actor *enemy, int enemy_i_dist)
{
    Actor *bmo = pawn;
    const int rslot = WeaponSlot(pawn->readyweapon); // 1x slot of readyweapon
    const bot_weapon_t &bw = Weapons()[rslot];
    int botskill = bot_skill;

    int missile_speed = 0;
    int weapon_range = bw.range;
    byte weapon_flags = bw.flags;

    if (weapon_flags & BWF_missile_speed)
        missile_speed = R(fixed_t(mobjinfo[bw.missile].speed));

    if (missile_speed && botskill < 6)
        missile_speed = (missile_speed * bot_skill_to_missile_mult[botskill]) >> 3;

    if (enemy_i_dist < 2)
        enemy_i_dist = 2;

    DActor *eda = enemy->Inherits<DActor>();
    mobjtype_t etype = eda ? eda->type : MT_NONE;
    if (etype == MT_BARREL || etype == MT_POD || (enemy->flags3 & MF3_TOUCHY))
    {
        // Do not attack exploding things with fists.
        if (weapon_range < 100)
            goto reject_enemy;
        if (enemy_i_dist < 200)
            goto reject_enemy;
    }

    if (enemy_i_dist > weapon_range)
    {
        if (B_Random() < 240)
            return; // wait till in range, most of the time
    }

    if (rslot == 4 && enemy_i_dist < 150) // 1x wp_missile (Heretic aliases the skullrod)
        return; // too close, do not fire

    {
        // default attack position
        int px = R(enemy->pos.x), py = R(enemy->pos.y), pz = R(enemy->pos.z);

        if (enemy_i_dist > 100)
        {
            int enemy_f_dist = enemy_i_dist << 16;

            if (missile_speed)
            {
                // Aim ahead of the target using its movement.
                int mtime = enemy_f_dist / missile_speed;
                int est_dist2 = AproxDist(R(enemy->pos.x) + R(enemy->vel.x) * mtime - R(bmo->pos.x),
                                          R(enemy->pos.y) + R(enemy->vel.y) * mtime - R(bmo->pos.y));
                mtime = est_dist2 / missile_speed;

                int t;
                bool seen = false;
                for (t = mtime; t > 0; t -= 4)
                {
                    px += R(enemy->vel.x) * t;
                    py += R(enemy->vel.y) * t;
                    pz += R(enemy->vel.z) * t;
                    if (mp->CheckSight2(bmo, enemy, Fx(px), Fx(py), Fx(pz)))
                    {
                        seen = true;
                        break;
                    }
                }
                if (!seen)
                    goto reject_enemy;

                subsector_t *sec = mp->GetSubsector(Fx(px), Fx(py));
                if (!sec)
                    sec = enemy->subsector;

                if (pz < R(sec->sector->floorheight))
                    pz = R(sec->sector->floorheight);
                else if (pz > R(sec->sector->ceilingheight))
                    pz = R(sec->sector->ceilingheight) - R(enemy->height);
            }

            double ddist = (double)enemy_f_dist;
            double angv = atan((pz - R(bmo->pos.z) + (R(enemy->height) - R(bmo->height)) / 2) / ddist);
            cmd->pitch = short(int(angv * ANG180 / M_PI) >> 16);
        }

        // fire_at_enemy
        {
            angle_t perfect_angle = R_PointToAngle2(bmo->pos.x, bmo->pos.y, Fx(px), Fx(py));

            // Random aiming imperfections.
            byte angle_err_shift = 12;
            if (enemy->flags & MF_SHADOW)
                angle_err_shift = 14;
            else if (missile_speed == 0)
                angle_err_shift = 13;
            if (AproxDist(R(enemy->vel.x), R(enemy->vel.y)) > FIXINT(8))
                angle_err_shift++;

            int re = 128 - int(B_Random());
            int angle_err = (re * bot_angle_error_table[botskill]) << angle_err_shift;
            angle_t angle = perfect_angle + angle_t(angle_err);
            int delta = int(angle - bmo->yaw);
            angle_t abs_delta = angle_t(delta < 0 ? -delta : delta);

            if (abs_delta < ANG45)
            {
                // Fire the weapon when the aim is best.
                if (abs_delta <= ANG(5))
                {
                    cmd->yaw = short(int(angle) >> 16);
                    cmd->buttons |= ticcmd_t::BT_ATTACK;
                    return;
                }

                // Fire some weapons when the aim is just close.
                if (rslot == 3 || rslot == 5 || (rslot == 1 && abs_delta < ANG(15))) // chaingun, plasma, pistol
                    cmd->buttons |= ticcmd_t::BT_ATTACK;
            }

            if (abs_delta)
            {
                int ts_index = abs_delta >> 28;
                int bta = bot_angle_turn_speed[ts_index];
                if (delta < 0)
                    cmd->yaw = short(cmd->yaw - bta);
                else
                    cmd->yaw = short(cmd->yaw + bta);
            }
        }
    }
    return;

reject_enemy:
    closest_enemy = NULL;
}

/// 1x B_ChangeWeapon: pick a weapon now and then
void ACBot::ChangeWeapon1x()
{
    const bot_weapon_t *wt = Weapons();
    unsigned short usable_weapon_bit = 0;
    const int rslot = WeaponSlot(pawn->readyweapon);
    unsigned short readyweapon_bit = 1 << rslot;
    byte usable_readyweapon;

#define USABLE_WEAPON(x) (usable_weapon_bit & (1 << (x)))

    // Quick check of the available weapons. 1x slots: 0 fist, 1 pistol .. 8 supershotgun.
    for (int i = 1; i < 9; i++)
    {
        if (pawn->weaponowned[wt[i].wp])
        {
            if (wt[i].ammo != am_noammo)
            {
                int req_ammo = 1;
                if (i == 6) // wp_bfg
                    req_ammo = 40;
                else if (i == 8) // wp_supershotgun
                    req_ammo = 2;
                if (pawn->ammo[wt[i].ammo] < req_ammo)
                    continue;
            }
            usable_weapon_bit |= 1 << i;
        }
    }

    usable_readyweapon = 1;
    if (rslot > 0 && (~usable_weapon_bit & readyweapon_bit))
    {
        // The readyweapon is out of ammo.
        usable_readyweapon = 0;
        weapon_change_timer = 0;
    }

    // Check for new weapons, or new ammo.
    if (weapon_mask != usable_weapon_bit)
    {
        weapon_mask = usable_weapon_bit;
        cmd->buttons &= ~ticcmd_t::BT_ATTACK; // stop the rocket from jamming
        weapon_change_timer = 0;
    }

    // This must be after the weapon_mask test, so it has all weapons.
    usable_weapon_bit &= ~readyweapon_bit;

    if (!weapon_change_timer)
    {
        int newweapon = -1; // 2x weapon to change to
        cmd->buttons &= ~(ticcmd_t::BT_ATTACK | ticcmd_t::WEAPONMASK);

        weapon_change_timer = (B_Random() << 6) + TICTIME(140);

        if (usable_weapon_bit & ((1 << 2) | (1 << 3) | (1 << 4) | (1 << 5) | (1 << 6) | (1 << 8)))
        {
            byte weapon_chance = B_Random();
            do
            {
                if (USABLE_WEAPON(2) && weapon_chance < 30)
                {
                    newweapon = wt[2].wp;
                    goto change_weapon;
                }
                if (USABLE_WEAPON(3) && weapon_chance < 80)
                {
                    newweapon = wt[3].wp;
                    goto change_weapon;
                }
                if (USABLE_WEAPON(4) && weapon_chance < 130)
                {
                    newweapon = wt[4].wp;
                    goto change_weapon;
                }
                if (USABLE_WEAPON(5) && weapon_chance < 180)
                {
                    newweapon = wt[5].wp;
                    goto change_weapon;
                }
                if (USABLE_WEAPON(6) && weapon_chance < 200)
                {
                    newweapon = wt[6].wp;
                    goto change_weapon;
                }
                if (USABLE_WEAPON(8))
                {
                    newweapon = wt[8].wp; // 1x: BT_EXTRAWEAPON | shotgun
                    goto change_weapon;
                }
                weapon_chance >>= 1; // better and better chance, limit to 8 loops
            } while (weapon_chance > 20);
        }

        if (!usable_readyweapon)
        {
            if (USABLE_WEAPON(1))
            {
                newweapon = wt[1].wp;
                goto change_weapon;
            }
            if (USABLE_WEAPON(7) && !pawn->powers[pw_strength])
            {
                newweapon = wt[7].wp; // chainsaw, 1x: BT_EXTRAWEAPON | fist
                goto change_weapon;
            }
            // resort to fists
            newweapon = wt[0].wp;
        }

    change_weapon:
        if (newweapon >= 0)
            cmd->buttons |= (newweapon + 1) << ticcmd_t::WEAPONSHIFT;
        else
            weapon_change_timer = (unsigned short)(weapon_change_timer * 0.60f); // shorter wait when no new weapon
    }
#undef USABLE_WEAPON
}

//=================================================================
//   B_BuildTiccmd (b_game.c:1259)
//=================================================================

// randomizer : byte
#define RANDOMIZER_STIR(x) (randomizer += (x))
// x : percent, 1..99
#define RANDOMIZER_PER(x) (randomizer < (((unsigned)(x)) * 255 / 100))

static bool Usable1xSpecialLine(int doomspecial)
{
    return doomspecial == 31   // Door
           || doomspecial == 23  // SW: Lower floor to lowest
           || doomspecial == 102 // SW: Lower floor to surrounding floor height
           || doomspecial == 103 // SW: Open Door
           || doomspecial == 71; // SW: Turbo lower floor
}

/// 1x B_LookForSpecialLine: a door or switch in this sector or one level out
bool ACBot::LookForSpecialLine1x(fixed_t *x, fixed_t *y)
{
    line_t *edge = NULL;
    for (msecnode_t *n = pawn->touching_sectorlist; n; n = n->m_tnext)
    {
        sector_t *in_sector = n->m_sector;
        for (int li = 0; li < in_sector->linecount; li++)
        {
            edge = in_sector->lines[li];
            if (Usable1xSpecialLine(edge->doomspecial))
                goto ret_edge_center;

            if (edge->sideptr[1]) // a double sided linedef
            {
                sector_t *sector2 = (edge->frontsector == in_sector) ? edge->backsector : edge->frontsector;
                for (int lj = 0; lj < sector2->linecount; lj++)
                {
                    edge = sector2->lines[lj];
                    if (Usable1xSpecialLine(edge->doomspecial))
                        goto ret_edge_center;
                }
            }
        }
    }
    return false;

ret_edge_center:
    *x = Fx((R(edge->v1->x) + R(edge->v2->x)) / 2);
    *y = Fx((R(edge->v1->y) + R(edge->v2->y)) / 2);
    return true;
}

/// 1x B_FindNextNode: search a path from the bot's node to the destination
bool ACBot::FindNextNode()
{
    if (!destination)
        return false;
    return mp->botnodes->FindPath(path, mp->botnodes->GetNodeAt(pawn->pos), destination);
}

void ACBot::BuildTiccmd(PlayerInfo *p)
{
    PlayerPawn *pmo = pawn;

    Actor *avoid_mobj = NULL;
    Actor *goto_mobj = NULL;

    int forwardmove = 0, sidemove = 0;
    int x = 0, y = 0;
    int friend_dist;

    int tic_task_ = 0, prime_task_ = 0;
    unsigned task_timer_ = 0;
    byte forwspeed = 128; // normal run
    byte sidespeed = 0;
    int move_angle = 0;    // angle relative to forward, ideally goes to 0
    int tm_move_angle = 0; // towards teammate

    short enemy_i_dist = 0x7FFF; // only set when closest_enemy

    byte friend_lev;
    byte weapon_good;
    byte can_use_button;
    byte attn = 0;
    unsigned look_stale = 0;
    byte randomizer = 0;
    byte attempts = 0;
    const bool friendly = P_IsFriend(pmo); // 1x MF_FRIEND
    const int distfriend = int(cv_mbf_distfriend.value) << 16; // 1x EV_mbf_distfriend
    const bot_weapon_t *wt = Weapons();
    const bool come_here = mp->come_here != 0;
    PlayerPawn *come_here_player = mp->ComeHerePlayer();

    // needed so the bot does not hold down use before reaching the switch
    can_use_button = (~cmd->buttons) & ticcmd_t::BT_USE;

    cmd->Clear();
    cmd->yaw = short(pmo->yaw >> 16);
    cmd->pitch = 0;

    prime_task_ = prime_task;

    // Live bot
    {
        randomizer = B_Random();

        if (look_timer)
        {
            look_timer--;
        }
        else
        {
            look_timer = TICTIME(1.5);
            B_LookForThings(ATTN_item | ATTN_team | ATTN_enemy);
            DumpLook();
            prev_attn = ATTN_item | ATTN_team | ATTN_enemy;
        }

        task_timer_ = task_timer;
        if (task_timer_)
        {
            task_timer_--;
            tic_task_ = tic_task;
        }
        else
        {
            tic_task_ = BB_idle;
            prime_task_ = BB_search;
        }

        if (cannot_reach_timer)
        {
            cannot_reach_timer--;
            if (cannot_reach_timer == 0)
                cannot_reach_sector = 0xFFFF; // disable it
        }
    }

    {
        // Weapon
        weapon_good = 1; // fist
        const int rslot = WeaponSlot(pmo->readyweapon);
        if (rslot > 0)
        {
            int wtype = wt[rslot].ammo;
            if (wtype != am_noammo)
            {
                unsigned cur_ammo = pmo->ammo[wtype];
                if (cur_ammo == 0)
                {
                    weapon_change_timer = 0;
                    weapon_good = 0; // no weapon during the change
                }
                else if (rslot == 4) // missile (Heretic: skullrod)
                {
                    weapon_good = (cur_ammo < 32) ? (cur_ammo / 2) + 3 : 20;
                }
                else
                {
                    weapon_good = (cur_ammo < 32) ? (cur_ammo / 4) + 2 : 11;
                }
            }
        }

        if (weapon_change_timer)
            weapon_change_timer--;

        // Check for new weapons approx. every 32 tics
        if ((weapon_change_timer & 0x1F) == 0)
            ChangeWeapon1x();
    }

    // ENABLE_COME_HERE
    if (come_here && friendly && come_here_player && come_here_player->health > 0)
    {
        // The come_here lasts 3*TICRATE
        byte chc = come_here_count;
        if (prime_task_ != BB_come_here)
        {
            prime_task_ = BB_come_here;
            tic_task_ = BB_idle;
            teammate = come_here_player;
            teammate_weight = 250;
            task_timer_ = TICTIME(5);
            chc = 4;
        }
        else if (((mp->maptic & 0x0F) == 1) && chc < 0xFE)
        {
            chc += 4; // count up whenever come_here is issued
            {
                unsigned chtm = ((unsigned)chc) * TICTIME(15.0 / 3 / 4);
                if (chtm < (unsigned)TICTIME(5))
                    chtm = TICTIME(5);
                if (chtm > (unsigned)TICTIME(30))
                    chtm = TICTIME(30);
                task_timer_ = chtm; // try to remember for 15 sec
            }
        }
        come_here_count = chc;
    }
    else if (come_here_count)
    {
        if ((mp->maptic & 0x0F) == 2) // 1 of 16 tics
            come_here_count--;
    }
    else if (prime_task_ == BB_come_here)
    {
        prime_task_ = BB_search; // come_here timed out
    }

    // Friend setup
    {
        friend_lev = 0;
        friend_dist = 0x70000000;
        if (friendly)
        {
            friend_lev = (9 - int(cv_bot_grab.value)); // 5 to 9
            friend_dist = 0x1000000;                    // default
        }
    }

    // Validate the closest teammate, for bump.
    if (teammate)
    {
        Actor *tmate = teammate;
        if (tmate->health <= 0) // teammate has died
        {
            teammate = NULL;
            if (prime_task_ == BB_follow)
                prime_task_ = BB_search;
            look_stale = TICTIME(1.5);
        }
        else if (tmate->Inherits<PlayerPawn>())
        {
            // Check for bump, independent of prime_task.
            int teammate_dist = AproxDistMobj(pmo, tmate);
            int between = teammate_dist - R(pmo->radius) - R(tmate->radius);
            randomizer = B_Random();

            if ((teammate_weight > 10) && (friend_lev > 0))
                friend_dist = teammate_dist;

            // These moves are going to be relative to the teammate.
            tm_move_angle = RelAngleToMobj(tmate);

            // Allowed to bump the bot away, even in a crusher.
            if (between < FIXINT(14)) // bump
            {
                move_angle = int(unsigned(tm_move_angle) + ANG180); // sidle away from the teammate, no turning
                flags &= ~BF_backup;
                flags |= BF_bump;
                forwspeed = BOTSPEEDPER(18);

                // If really too close
                if (between < FIXINT(10))
                    forwspeed = BOTSPEEDPER(24);

                goto bot_try_move;
            }
            else if (P_ActorUnderDamage(pmo) && RANDOMIZER_PER(88))
            {
                move_angle = int(unsigned(tm_move_angle) + ANG180);
                flags &= ~BF_backup;
                TurnAwayPoint(tmate->pos.x, tmate->pos.y);
                forwspeed = BOTSPEEDPER(40);
                goto bot_try_move;
            }
            else if (come_here && (between > FIXINT(100)) && RANDOMIZER_PER(25))
            {
                move_angle = tm_move_angle;
                forwspeed = BOTSPEEDPER(8); // toward the teammate
                goto bot_try_move;
            }
            else if (P_ActorIsOnLift(tmate) && (between > FIXINT(20)) && (between < FIXINT(80)) &&
                     RANDOMIZER_PER(65))
            {
                tic_task_ = BB_ride_lift;
                move_angle = tm_move_angle;
                forwspeed = BOTSPEEDPER(10); // move slow toward the teammate
                goto bot_try_move;
            }
            else if (tic_task_ == BB_ride_lift)
            {
                move_angle = tm_move_angle;
                forwspeed = BOTSPEEDPER(40); // follow the teammate off the lift
            }
            else if (tic_task_ == BB_exit_lift)
            {
                move_angle = tm_move_angle;
                forwspeed = BOTSPEEDPER(60); // follow the teammate off the lift
            }
        }
    }

    {
        // Avoid
        if (flags & BF_avoid_mobj)
            avoid_mobj = lastMobj; // avoid it

        // Avoid point or mobj
        if (avoid_timer)
        {
            avoid_timer--;

            forwspeed = BOTSPEEDPER(75);
            sidespeed = BOTSPEEDPER(30);

            // Being underwater does not affect the rest of the avoid.
            RANDOMIZER_STIR(97);
            if ((pmo->eflags & MFE_UNDERWATER) && RANDOMIZER_PER(80))
                cmd->buttons |= ticcmd_t::BT_JUMP;

            forwspeed = BOTSPEEDPER(48); // move slow
            if (tic_task_ == BB_fast_avoid)
                forwspeed = BOTSPEEDPER(70);
            else if (tic_task_ == BB_panic)
                forwspeed = BOTSPEEDPER(100);

            // Avoidance, the actual turning is handled by turn_timer
            if (turn_timer)
            {
                if (avoid_mobj)
                {
                    // Move away from the mobj, while turning.
                    if (flags & BF_backup)
                        move_angle = int(unsigned(TurnTowardsPoint1x(avoid_mobj->pos.x, avoid_mobj->pos.y)) + ANG180);
                    else
                        move_angle = int(unsigned(TurnAwayPoint(avoid_mobj->pos.x, avoid_mobj->pos.y)) + ANG180);
                }
                else if (flags & BF_avoid_point)
                {
                    // Move away from the point, while turning.
                    move_angle = TurnAwayPoint(last_x, last_y);
                    if (flags & BF_backup)
                        move_angle = int(unsigned(move_angle) + ANG180);
                }
                else
                {
                    avoid_timer = 0;
                }
            }

            if ((flags & BF_backup) && (unsigned(move_angle) < ANG45))
                forwspeed = -forwspeed; // move slow, backing

            if (avoid_timer == 0)
            {
                lastMobj = NULL;
                flags &= ~(BF_avoid_mobj | BF_avoid_point);
            }

            goto bot_try_move; // execute the avoid
        }
    }

    // Enemy override
    if (closest_enemy && closest_enemy->health > 0)
    {
        // Monster's attack from 0 to 350 distance.
        int enemy_f_dist = AproxDistMobj(pmo, closest_enemy);
        enemy_i_dist = short(enemy_f_dist >> 16);

        // Overriding need to defend.
        if ((enemy_i_dist < 300) && (enemy_weight > 80) && (weapon_good > 1))
        {
            if (come_here_count < 5) // any come_here was a while ago
            {
                prime_task_ = BB_attack;
                goto bot_fight_enemy;
            }
        }
    }

    if (tic_task_ && task_timer_)
    {
        switch (tic_task_)
        {
        case BB_path:
            goto continue_node_walk;
        case BB_run:
            goto bot_try_move;
        case BB_rest:
            // rest during prime_task
            if (task_timer_ < 3) // cannot wait until 0
                goto bot_end_task;
            goto bot_rest;
        case BB_get_item:
            goto bot_get_item;
        case BB_find_door:
            goto bot_find_door;
        case BB_pass_door:
            goto bot_spec_line_act;
        case BB_activate:
            goto bot_spec_line_act;
        case BB_guard:
            goto bot_guard;
        case BB_turn_away:
            if (turn_timer)
            {
                forwspeed = BOTSPEEDPER(95);
                goto bot_try_move;
            }
            break;
        case BB_ride_lift:
            // Means that the teammate was on the lift
            move_angle = tm_move_angle;
            forwspeed = BOTSPEEDPER(5); // stand still
            tic_task_ = P_ActorIsOnLift(pmo) ? BB_exit_lift : BB_idle;
            break;
        case BB_exit_lift:
            // Means that the teammate is no longer on the lift
            forwspeed = BOTSPEEDPER(60); // follow the teammate off the lift
            move_angle = tm_move_angle;
            break;
        default:
            break;
        }
    }

do_prime_task: DL_LBL("do_prime_task");
    switch (prime_task_)
    {
    case BB_track:
    case BB_attack:
        if (weapon_good < 3)
        {
            attn = ATTN_weapon | ATTN_item; // ammo
            goto bot_look_attn;
        }
        if (enemy_i_dist < 4000)
            goto bot_fight_enemy;
        break;

    case BB_find_heal:
        attn = ATTN_heal | ATTN_item;
        goto bot_look_attn;

    case BB_find_weapon:
        attn = ATTN_weapon | ATTN_item;
        goto bot_look_attn;

    case BB_find_armor:
        attn = ATTN_armor | ATTN_item;
        goto bot_look_attn;

    case BB_find_item:
        attn = ATTN_item;
        goto bot_find_attn;
    case BB_find_friend:
        attn = ATTN_team;
        goto bot_find_attn;
    case BB_find_enemy:
        attn = ATTN_enemy;
        goto bot_find_attn;

    case BB_come_here:
        goto bot_follow; // obey the come_here

    case BB_guard:
        if (task_timer_)
            goto bot_guard;

        task_timer_ = TICTIME(2.0); // intermittant guard default
        break;
    case BB_follow:
        if (come_here_count == 1)
            prime_task_ = BB_search;

        if (task_timer_)
            goto bot_follow;

        prime_task_ = BB_search;
        goto bot_nothing_else;

    case BB_search:
        goto bot_search;

    case BB_rest:
        // when task_timer == 0, will goto BB_search
        if (task_timer_)
            goto bot_rest;
        break;

    case BB_die:
    case BB_dead:
        goto bot_try_move; // 1x: bot_dead, the player is not dead here

    default:
        break;
    }

    // General search chain.
bot_search: DL_LBL("bot_search");

    attempts++;
    if (attempts > 3)
        goto bot_try_move;

    randomizer = B_Random();

    if ((enemy_i_dist < 400) && (enemy_weight > 10) && (weapon_good > 1) && RANDOMIZER_PER(80))
    {
        prime_task_ = BB_track;
        goto bot_fight_enemy;
    }

    RANDOMIZER_STIR(101);
    if (best_item && (best_item != avoid_mobj) && RANDOMIZER_PER(70))
    {
        prime_task_ = BB_find_item;
        tic_task_ = BB_get_item;
        goto bot_get_item;
    }

    // Look for an unactivated switch/door
    RANDOMIZER_STIR(89);
    if (RANDOMIZER_PER(60)) // not every time, so it does not obsess
    {
    bot_find_door: DL_LBL("bot_find_door");
        {
            fixed_t sx, sy;
            if (LookForSpecialLine1x(&sx, &sy) && ReachablePoint(sx, sy))
            {
                x = R(sx);
                y = R(sy);
                if (tic_task_ <= BB_rest)
                {
                    task_timer_ = TICTIME(4.0);
                    tic_task_ = BB_pass_door;
                }

                last_x = sx; // where the door was seen
                last_y = sy;
                lastMobj = NULL;
                flags &= ~(BF_avoid_mobj | BF_avoid_point);
                goto bot_spec_line_act2;
            }
        }
    }

    RANDOMIZER_STIR(61);
    if (RANDOMIZER_PER(66) // looking for trouble
        && teammate && (teammate_weight > 100))
        goto bot_follow_short;

    if ((friend_dist < FIXINT(900)) && teammate)
        goto bot_follow_short; // follow this teammate

    goto bot_nothing_else;

// ---- Actions

bot_end_task: DL_LBL("bot_end_task");
    tic_task_ = BB_idle;
    goto bot_search;

bot_rest: DL_LBL("bot_rest");
    forwspeed = 0;
    goto bot_try_move;

bot_guard: DL_LBL("bot_guard");
    // On guard, but do not engage
    {
        if ((task_timer_ & 0x03) == 1)
            goto bot_follow; // keep close

        // Intercept enemies, monster's attack from 0 to 350 distance.
        if ((enemy_i_dist < 400) && (enemy_weight > 40))
            goto bot_fight_enemy;

        // Pick up items while guarding.
        if (best_item && (item_weight > 40))
        {
            int target_dist = AproxDistMobj(pmo, best_item);
            if (target_dist < FIXINT(280))
            {
                // Requires enough fixation to be a side task.
                tic_task_ = BB_get_item;
                task_timer_ = TICTIME(4);
                goto bot_get_item;
            }
        }

        // rest during prime_task
        if (task_timer_ < 3) // cannot wait until 0
            goto bot_end_task;

        if (prime_task_ != BB_guard)
            goto do_prime_task; // was invoked from tic_task, so do prime_task too
    }
    goto bot_rest;

bot_fight_enemy: DL_LBL("bot_fight_enemy");
    {
        attempts++;
        if (attempts > 3)
            goto bot_try_move;

        if (closest_enemy)
        {
            // Prepare to attack the enemy.
            Actor *enemy_mo = closest_enemy;
            PlayerPawn *enemy_player = enemy_mo->Inherits<PlayerPawn>();
            const int my_slot = WeaponSlot(pmo->readyweapon);
            byte my_weapon_flags = wt[my_slot].flags;
            int readyweapon_range = wt[my_slot].range;

            if (enemy_mo->health <= 0)
                goto detach_from_enemy; // target is dead

            // Target exists and is still alive.
            int enemy_slot = -1; // 1x wp_nochange: matches nothing
            int enemy_weapon_flags = 0;
            int enemy_linescan_weapon = 0;
            int enemy_range = 0;

            if (enemy_player)
            {
                enemy_slot = WeaponSlot(enemy_player->readyweapon);
            }
            else
            {
                // Try to detect the monster's weapon capability, there is no weapon field.
                DActor *eda = enemy_mo->Inherits<DActor>();
                enemy_slot = 0; // wp_fist
                if (eda && eda->info->missilestate && (enemy_i_dist > 20))
                    enemy_slot = (eda->type == MT_SHOTGUY || eda->type == MT_CHAINGUY) ? 2 : 4; // shotgun : missile
                else if (eda && eda->info->meleestate && (enemy_i_dist < 60))
                    enemy_slot = 7; // chainsaw, claws etc.
            }
            enemy_range = wt[enemy_slot].range;
            enemy_weapon_flags = wt[enemy_slot].flags;
            enemy_linescan_weapon = enemy_weapon_flags & BWF_linescan;

            // how far away is the enemy
            if ((my_weapon_flags & BWF_explode) && (enemy_i_dist < 400))
            {
                flags |= BF_backup;
                forwspeed = -BOTSPEEDPER(62);
            }
            else if (enemy_i_dist > readyweapon_range)
            {
                if (my_weapon_flags & BWF_hand)
                    forwspeed = BOTSPEEDPER(100);
                else
                    forwspeed = BOTSPEEDPER(60);
            }
            else if (enemy_i_dist < enemy_range)
            {
                if (enemy_weapon_flags & BWF_hand)
                    forwspeed = -BOTSPEEDPER(60);
                else
                    forwspeed = -BOTSPEEDPER(40);
            }
            else if (enemy_i_dist < 200)
            {
                forwspeed = BOTSPEEDPER(40);
            }
            else if (enemy_i_dist > 300)
            {
                forwspeed = BOTSPEEDPER(99);
            }

            // bot skill setting determines the likelyhood the bot will start strafing
            if ((enemy_i_dist <= bot_strafe_dist[bot_skill]) || (enemy_linescan_weapon && (bot_skill >= 3)))
                sidespeed = BOTSPEEDPER(100); // full sidemove

            flags &= ~BF_bump;

            // Cannot fire if it cannot see them.
            byte seen = 0;
            if ((mp->maptic & 0x03) == 0x02) // periodic check
            {
                if (!mp->CheckSight(pmo, enemy_mo))
                    goto lost_sight;
                seen = 1;
            }

            if (prime_task_ == BB_track)
            {
                // Returns the error angle while turning, 0 when within 5 degrees.
                int d = TurnTowardsPoint1x(enemy_mo->pos.x, enemy_mo->pos.y);
                if (abs(d) < int(ANG(5)))
                {
                    if (!seen) // try not to repeat the same test again
                        if (!mp->CheckSight(pmo, enemy_mo))
                            goto lost_sight;

                    prime_task_ = BB_attack;
                    task_timer_ = TICTIME(3.0);
                }
            }

            // BB_guard or BB_attack
            if ((prime_task_ != BB_track) && (enemy_i_dist < readyweapon_range))
            {
                AimWeapon1x(enemy_mo, enemy_i_dist);
                forwspeed <<= 1; // if close enough to fire, do not rush closer
            }

            if ((enemy_mo != avoid_mobj) && ((prime_task_ != BB_come_here) && (come_here_count < 0x12)))
            {
                lastMobj = enemy_mo;
                last_x = enemy_mo->pos.x;
                last_y = enemy_mo->pos.y;
                flags &= ~(BF_avoid_mobj | BF_avoid_point);
                forwspeed = BOTSPEEDPER(99);
                tic_task_ = BB_attack;
                goto bot_try_move;
            }

            // failed to attack
        } // closest enemy

        if (come_here) // fighting while doing come here
        {
            // prevent loops, avoid going back to bot_follow
            goto bot_try_move;
        }
        goto bot_nothing_else;

    lost_sight: DL_LBL("lost_sight");
    {
        // Lost sight
        prime_task_ = BB_track;
        if (task_timer_ > 20)
            task_timer_ = 20;
        else if (task_timer_ == 0) // lost sight of them
            goto detach_from_enemy;

        forwspeed = BOTSPEEDPER(10);
    }
        goto bot_try_move;

    detach_from_enemy: DL_LBL("detach_from_enemy");
    {
        closest_enemy = NULL;
        prime_task_ = BB_search;
        tic_task_ = BB_idle;
        task_timer_ = 0;
        look_stale = TICTIME(0.5);
    }
        goto bot_nothing_else;

    } // fight enemy

bot_get_item: DL_LBL("bot_get_item");
    // Look for an item
    if (best_item)
    {
        // how far away is the item
        int target_dist = AproxDistMobj(pmo, best_item);

        if (best_item->health < 1)
        {
            // picked up by someone
            tic_task_ = BB_idle;
            goto bot_try_move; // allow going back to the prime task
        }

        // Move towards the item.
        forwspeed = (target_dist > FIXINT(64)) ? BOTSPEEDPER(70) : BOTSPEEDPER(20);
        TurnTowardsPoint1x(best_item->pos.x, best_item->pos.y);
        if (tic_task_ != BB_get_item)
        {
            tic_task_ = BB_get_item;
            flags &= ~BF_bump;
            forwspeed = BOTSPEEDPER(14);
        }
        sidespeed = 0;

        if (((R(best_item->floorz) - R(pmo->pos.z)) > FIXINT(24)) && (target_dist <= FIXINT(100)))
        {
            if (cv_allowjump.value)
                cmd->buttons |= ticcmd_t::BT_JUMP;
        }

        goto bot_try_move;
    } // Best item
    goto bot_nothing_else;

bot_spec_line_act: DL_LBL("bot_spec_line_act");
    x = R(last_x); // where the door was seen
    y = R(last_y);
    flags &= ~(BF_avoid_mobj | BF_avoid_point);

bot_spec_line_act2: DL_LBL("bot_spec_line_act2");
    // Enter with the door x,y.
    {
        if (AproxDist(R(pmo->pos.x) - x, R(pmo->pos.y) - y) <= R(fixed_t(USERANGE)))
        {
            forwspeed = BOTSPEEDPER(40);
            if (can_use_button)
            {
                cmd->buttons |= ticcmd_t::BT_USE;
                if (tic_task_ != BB_activate)
                {
                    tic_task_ = BB_activate;
                    task_timer_ = TICTIME(1.0);
                }
                else if (task_timer_ < 2)
                {
                    tic_task_ = BB_run;
                    task_timer_ = TICTIME(2.5);
                }
            }
        }
        else
        {
            tic_task_ = BB_pass_door;
            forwspeed = BOTSPEEDPER(90);
        }

        TurnTowardsPoint1x(Fx(x), Fx(y));
        goto bot_try_move;
    } // switch/door

bot_follow_long: DL_LBL("bot_follow_long");
    prime_task_ = BB_follow;
    task_timer_ = TICTIME(8.0);
    turn_timer = TICTIME(0.85);
    goto bot_follow;

bot_follow_short: DL_LBL("bot_follow_short");
    prime_task_ = BB_follow;
    task_timer_ = TICTIME(3.0);
    turn_timer = TICTIME(0.60);
    goto bot_follow;

bot_follow: DL_LBL("bot_follow");
    // no commitment
    if (teammate)
    {
        Actor *tmate = teammate;
        // How far away is the teammate.
        int teammate_dist = AproxDistMobj(pmo, tmate);
        int between = teammate_dist - R(pmo->radius) - R(tmate->radius);

        // Like MBF, move away from friends when too close, except in certain situations.
        if (teammate_dist < distfriend)
        {
            forwspeed = BOTSPEEDPER(25); // move slow

            if (come_here)
            {
                if (prime_task_ == BB_come_here)
                {
                    // So that the bot can fight the enemy after come_here
                    if (come_here_count)
                        come_here_count--;

                    if (closest_enemy && (enemy_weight > 60))
                        goto bot_fight_enemy;

                    if (come_here_count < 10)
                        prime_task_ = BB_search;
                }

                forwspeed = BOTSPEEDPER(20);
            }
            if (between < (distfriend >> 1)) // almost near the friend
            {
                // too close
                forwspeed = BOTSPEEDPER(14);
                move_angle = int(unsigned(RelAngleToMobj(tmate)) + ANG180);
                flags &= ~BF_backup;
            }

            // got close, now prepare to terminate or modify follow
            if (task_timer_ < 6)
            {
                if (prime_task_ == BB_follow)
                {
                    task_timer_ = TICTIME(6);
                    prime_task_ = BB_guard;
                    tic_task_ = BB_immed_nop;
                }
            }
            else
            {
                tic_task_ = BB_guard;
            }
        }
        else if (teammate_dist > (distfriend + FIXINT(8)))
        {
            TurnTowardsPoint1x(tmate->pos.x, tmate->pos.y);
            flags &= ~BF_bump;
            forwspeed = BOTSPEEDPER(80); // follow normal
        }

        lastMobj = tmate;
        last_x = tmate->pos.x;
        last_y = tmate->pos.y;
        flags &= ~(BF_backup | BF_avoid_mobj | BF_avoid_point);
        goto bot_try_move;
    } // teammate
    goto bot_nothing_else;

bot_nothing_else: DL_LBL("bot_nothing_else");
    {
        attempts++;
        if (attempts > 3)
            goto bot_try_move;

        if (closest_enemy && (closest_enemy->health <= 0))
        {
            // enemy is dead
            closest_enemy = NULL;
            if (prime_task_ == BB_attack)
                prime_task_ = BB_find_enemy;
            look_stale = TICTIME(0.25);
        }

        if (lastMobj && (lastMobj->health <= 0))
        {
            // target is dead
            lastMobj = NULL;
            prime_task_ = BB_idle;
            look_stale = TICTIME(1.0);
        }

        // Since there is nothing else to do, go where the last enemy/teammate was seen.
        // This allows following through a teleport.
        RANDOMIZER_STIR(17);
        if (lastMobj && !(flags & BF_avoid_mobj) && RANDOMIZER_PER(62))
        {
            prime_task_ = (friend_lev > 0) ? BB_find_friend : BB_find_enemy;

            if ((R(pmo->vel.x) == 0 && R(pmo->vel.y) == 0) ||
                !mp->botnodes->DirectlyReachable(NULL, pmo->pos.x, pmo->pos.y, last_x, last_y))
            {
                lastMobj = NULL; // just went through a teleporter
            }
            else if (!(flags & BF_avoid_point))
            {
                TurnTowardsPoint1x(last_x, last_y);
                if (tic_task_ != BB_goto)
                {
                    tic_task_ = BB_goto;
                    turn_timer = TICTIME(0.50); // no decisions until it has turned
                }
                forwspeed = BOTSPEEDPER(98);
                goto bot_try_move;
            }
        }

        if (pmo->armorpoints[0] < 20) // 1x p->armorpoints
        {
            RANDOMIZER_STIR(61);
            if (RANDOMIZER_PER(60))
            {
                attn |= ATTN_armor;
                goto bot_find_attn;
            }
        }

        attn = B_Random() & (ATTN_item | ATTN_team | ATTN_enemy);
        if (attempts < 2)
            goto bot_find_attn;

        if (!closest_enemy && closest_other_enemy && (closest_other_enemy->health > 0) && (other_enemy_weight > 5))
        {
            closest_enemy = closest_other_enemy;
            enemy_weight = other_enemy_weight;
            attn |= ATTN_enemy;
        }
        else if (!best_item && best_other_item && other_item_weight > 11)
        {
            best_item = best_other_item;
            item_weight = other_item_weight;
            attn |= ATTN_item;
        }

        if (!teammate && closest_other_teammate && other_teammate_weight > 3)
        {
            teammate = closest_other_teammate;
            teammate_weight = other_teammate_weight;
            attn |= ATTN_team;
        }

        goto bot_find_attn;
    } // nothing else

    // attn : set attn to the needed item
bot_look_attn: DL_LBL("bot_look_attn");
{
    if ((prev_attn != attn) || (look_timer > (unsigned)TICTIME(1)))
    {
        // Need to refresh Look now, cannot wait for the timer.
        B_LookForThings(attn);
        DumpLook();
        prev_attn = attn;
        look_timer = TICTIME(1.2);
    }

    if ((attn & (ATTN_heal | ATTN_weapon | ATTN_armor)) && !best_item)
        goto bot_nothing_else; // did not find any special ATTN item
}
    goto bot_find_attn;

    // Random actions
bot_find_attn: DL_LBL("bot_find_attn");
{
    byte med_weight = (enemy_weight + teammate_weight + item_weight + 2) / 4;
    lastMobj = NULL;
    flags &= ~(BF_avoid_mobj | BF_avoid_point);

    // do not obsess if it cannot get to it
    if (attn == 0)
        attn = B_Random() & (ATTN_item | ATTN_team | ATTN_enemy);
    if (friend_lev)
        attn |= ATTN_team; // last test

    if ((attn & ATTN_enemy) && closest_enemy && (enemy_weight > med_weight))
    {
        goto_mobj = closest_enemy;
        prime_task_ = BB_find_enemy;
        goto start_node_walk;
    }
    else if ((attn & (ATTN_item | ATTN_heal | ATTN_weapon | ATTN_armor)) && best_item && (item_weight > med_weight))
    {
        goto_mobj = best_item;
        prime_task_ = BB_find_item;
        goto start_node_walk;
    }
    else if ((attn & ATTN_team) && teammate && (teammate_weight > med_weight))
    {
        goto_mobj = teammate;
        prime_task_ = BB_find_friend;
        goto start_node_walk;
    }
    else if (friend_lev && teammate && (teammate_weight > 8))
    {
        goto_mobj = teammate;
        prime_task_ = BB_find_friend;
        goto start_node_walk;
    }

    destination = NULL; // path dest
    goto bot_try_move;  // on the same path
}

    // goto_mobj : dest of the walk path
start_node_walk: DL_LBL("start_node_walk");
{
    {
        // The dest location.
        SearchNode_t *sn9 = mp->botnodes->GetNodeAt(goto_mobj->pos);
        flags &= ~BF_bump;
        if (destination != sn9)
        {
            ClearPath(); // unlink and deallocate the path
            destination = sn9;
        }
        if (sn9)
        {
            // new path dest
            task_timer_ = TICTIME(3.0);
            tic_task_ = BB_path;

            if (!path.empty())
                goto continue_node_walk;

            if (FindNextNode()) // search the path
                goto continue_node_walk; // use it now
            goto exit_path; // no path
        }
    }
    goto bot_try_move;
}

    // continue BB_path
continue_node_walk: DL_LBL("continue_node_walk");
{
    // Node walk
    if (!destination)
        goto exit_path;

    {
        if (path.empty())
            goto next_path;

        SearchNode_t *sn1 = path.front();

        fixed_t path_x = sn1->mx, path_y = sn1->my;
        if (AproxDist(R(pmo->pos.x) - R(path_x), R(pmo->pos.y) - R(path_y)) < (BotNodes::GRIDSIZE << 1) << 16)
        {
            // Have reached the node.
            path.pop_front();

            if (path.empty())
                goto next_path; // end of path

            sn1 = path.front();

            // update to the new node
            path_x = sn1->mx;
            path_y = sn1->my;
        }

        // Have a path node.
        if (mp->botnodes->DirectlyReachable(NULL, pmo->pos.x, pmo->pos.y, path_x, path_y))
        {
            // Execute follow the path.
            int delta = TurnTowardsPoint1x(path_x, path_y);
            forwspeed = turn_forwspeed[unsigned(abs(delta)) >> 28];

            if (tic_task_ != BB_path)
            {
                tic_task_ = BB_path;
                turn_timer = TICTIME(0.88); // no decisions until it has turned
            }
            goto bot_try_move;
        }
        // not reachable
    }

next_path: DL_LBL("next_path");
    if (prime_task_ == BB_find_friend)
    {
        // As close as we need to get.
        goto exit_path;
    }

    // This is an expensive determination.
    if (FindNextNode()) // search for the next node
        goto bot_try_move; // use it next tic

exit_path: DL_LBL("exit_path");
    destination = NULL; // can't get to it
    ClearPath();

    if (tic_task_ == BB_path)
        turn_timer = 0;
    tic_task_ = BB_idle; // let prime_task continue

    // What to do after following the path.
    switch (prime_task_)
    {
    case BB_find_item:
    case BB_find_heal:
    case BB_find_weapon:
    case BB_find_armor:
        prime_task_ = BB_get_item; // cannot leave at find, or it will loop
        task_timer_ = TICTIME(1.0);
        goto bot_get_item; // will set tic_task = BB_get_item
    case BB_find_friend:
        goto bot_follow_long;
    case BB_find_enemy:
        prime_task_ = BB_track;
        task_timer_ = TICTIME(5.0);
        goto bot_fight_enemy;
    default:
        break;
    }

    randomizer = B_Random();
    if (RANDOMIZER_PER(50))
        goto bot_nothing_else;
} // random actions
    goto bot_try_move;

bot_try_move: DL_LBL("bot_try_move");
{
    // Turn until the timer is canceled, or runs out.
    if (turn_timer)
    {
        // Auto-turn, does not require constant capture of the logic.
        turn_timer--;
        // if it was not already set by some task
        if (cmd->yaw == short(pmo->yaw >> 16))
        {
            angle_t tang = ((unsigned)turn_angle) << 24;
            TurnTowardsAngle(tang, ANG(45)); // continue the turn
        }
    }

    forwspeed = byte((((unsigned)forwspeed) + (3 * speed_mom)) >> 2);
    speed_mom = forwspeed;

    if (move_angle)
    {
        // This is always, and only, at slow speeds.
        int fmove1 = (botforwardmove1x[0] * forwspeed) >> (7 - 1);
        // Move at an angle to the facing.
        unsigned fine = unsigned(move_angle) >> ANGLETOFINESHIFT;
        sidemove = FMul(fmove1, R(finesine[fine]));
        forwardmove = FMul(fmove1, R(finecosine[fine]));
        strafe_timer = 0; // so it does not mess with sidemove
    }
    else if (forwspeed > 64)
    {
        // run
        forwardmove = (botforwardmove1x[1] * forwspeed) >> 7;
        sidemove = (botsidemove1x[1] * sidespeed) >> 7;
    }
    else
    {
        // walk
        forwardmove = (botforwardmove1x[0] * forwspeed) >> (7 - 1);
        sidemove = (botsidemove1x[0] * sidespeed) >> (7 - 1);
    }

    // Check for being blocked, or a cliff edge. This is NOT the actual movement.
    unsigned forward_angf = unsigned(pmo->yaw) >> ANGLETOFINESHIFT;
    unsigned side_angf = unsigned(pmo->yaw - ANG90) >> ANGLETOFINESHIFT;
    // Number of steps ahead to check. This has a strong effect.
    const int STEP_SIZE = 2 * 2048;
    int forwardmove_step = forwardmove * STEP_SIZE;
    int sidemove_tst = sidemove * STEP_SIZE;
    int cmomx = FMul(forwardmove_step, R(finecosine[forward_angf])) + FMul(sidemove_tst, R(finecosine[side_angf]));
    int cmomy = FMul(forwardmove_step, R(finesine[forward_angf])) + FMul(sidemove_tst, R(finesine[side_angf]));
    // coord of where the bot will be next tick
    int px = R(pmo->pos.x) + R(pmo->vel.x) + cmomx;
    int py = R(pmo->pos.y) + R(pmo->vel.y) + cmomy;

    vec_t<fixed_t> npos(Fx(px), Fx(py), pmo->pos.z);
    position_check_t *ccc = pmo->CheckPosition(npos, Actor::PC_MOVE);
    int tmr_floorz = R(ccc->op.bottom), tmr_ceilingz = R(ccc->op.top);
    subsector_t *tmr_ss = mp->GetSubsector(Fx(px), Fx(py));
    sector_t *tmr_sector = tmr_ss ? tmr_ss->sector : pmo->subsector->sector;
    // 1x PIT_CheckThing (p_map.c:1262) with EN_boom: a solid thing blocks, but it is not recorded
    // in tmr_blocking_mobj (only the non-Boom path goes to ret_blocked).
    Actor *tmr_blocking_mobj = compat::Get().boom ? NULL : ccc->block_thing;
    bool blocked = !ccc->xy_move_ok || ((tmr_ceilingz - tmr_floorz) < R(pmo->height));

    if (getenv("DL_DBGCMD")) { FILE *df = fopen(getenv("DL_DBGCMD"), "a"); fprintf(df, "B%d fm=%d sm=%d px=%d py=%d x=%d y=%d xyok=%d fl=%d ce=%d h=%d blk=%p\n", mp->maptic, forwardmove, sidemove, px>>16, py>>16, R(pmo->pos.x)>>16, R(pmo->pos.y)>>16, int(ccc->xy_move_ok), tmr_floorz>>16, tmr_ceilingz>>16, R(pmo->height)>>16, (void*)tmr_blocking_mobj); fclose(df); }
    // It must be one of (MF_SOLID|MF_SPECIAL|MF_SHOOTABLE|MF_TOUCHY).
    if (tmr_blocking_mobj && !(tmr_blocking_mobj->flags & MF_SOLID))
        tmr_blocking_mobj = NULL;

    int sector_height_diff = (tmr_floorz - R(pmo->pos.z)) >> 16; // + is higher wall, - is cliff edge

    // if it is time to change strafe directions
    if (sidemove && ((pmo->eflags & MFE_JUSTHIT) || blocked))
    {
        flags ^= BF_straferight; // reverse the strafe direction
        pmo->eflags &= ~MFE_JUSTHIT;
    }

    // Consider blocked paths, walls, and cliffs.
    sector_t *bot_sector = pmo->subsector->sector;
    byte bot_dam = SectorDamage(tmr_sector); // the blocking sector is a damaging sector
    byte bot_dam_entry = ((bot_dam > 4) && (tmr_sector != bot_sector)); // entering a damaging sector
    if (blocked || bot_dam_entry || (abs(sector_height_diff) > 24)) // wall and cliffs
    {
        int mom_dist = AproxDist(R(pmo->vel.x), R(pmo->vel.y)); // momentum
        byte full_stop = bot_dam_entry; // do not enter a damaging sector

        if (blocked_count < TICTIME(5.0))
            blocked_count++;

        if (sector_height_diff > 24) // too high
        {
            int jump_height = (bot_sector->floortype == FLOOR_WATER) ? 37 : 45;
            if (cv_allowjump.value && (sector_height_diff <= jump_height)) // jumpable
            {
                if (!full_stop) // like a damaging sector
                    cmd->buttons |= ticcmd_t::BT_JUMP;
            }
            else
            {
                full_stop = 20;
            }
        }
        else if (sector_height_diff < -24) // negative, cliff
        {
            int drop_thresh = -24;

            // but sometimes it has to jump over a dropoff
            if (cv_allowjump.value)
            {
                int jump_height = (bot_sector->floortype == FLOOR_WATER) ? 37 : 45;
                drop_thresh = -jump_height; // can get back up
            }
            if (friend_lev && (prime_task_ == BB_follow) && (bot_dam < 4))
                drop_thresh = -64;
            if (friend_lev && (flags & BF_bump))
                drop_thresh = -128;
            if (friend_dist < FIXINT(200)) // close friend
                drop_thresh = -200;
            if ((blocked_count > TICTIME(4.0)) && (bot_dam < 4))
                drop_thresh = -140;
            if ((friend_dist < FIXINT(500)) && come_here) // close friend
                drop_thresh = -250;

            if (sector_height_diff < drop_thresh) // too much negative, cliff
                full_stop += 3;
        }

        if (tmr_blocking_mobj)
            full_stop += 10;

        if (blocked_count > TICTIME(4.0))
        {
            // Blocked for too long, take more drastic measures.
            DActor *bda = tmr_blocking_mobj ? tmr_blocking_mobj->Inherits<DActor>() : NULL;
            const bool bl_is_player = tmr_blocking_mobj && tmr_blocking_mobj->Inherits<PlayerPawn>();
            (void)bda;
            if (tmr_blocking_mobj && (!bl_is_player || friend_lev == 0))
            {
                // avoid the mobj
                avoid_timer = TICTIME(2.28);
                turn_timer = TICTIME(1.20);
                lastMobj = tmr_blocking_mobj; // to avoid it
                flags |= (BF_avoid_mobj | BF_backup);
            }
            else if (bot_dam_entry || (mom_dist < FIXINT(4)))
            {
                // avoid the location
                turn_timer = TICTIME(1.80);
                flags &= ~(BF_avoid_mobj | BF_backup);
                if (RANDOMIZER_PER(50))
                {
                    tic_task_ = BB_turn_away;
                }
                else
                {
                    last_x = Fx(px);
                    last_y = Fx(py);
                    avoid_timer = TICTIME(2.5);
                    flags |= BF_avoid_point;
                }
                TurnAwayPoint(Fx(px), Fx(py));
            }
            else
            {
                // All the full stops have not worked
                look_stale = TICTIME(0.2); // look for something else
                cannot_reach_sector = unsigned(bot_sector - mp->sectors); // avoid this sector
                cannot_reach_timer = TICTIME(180);                       // 180 seconds
                // Force a turn away from the blockage.
                turn_angle = byte((pmo->yaw + ANG180 + angle_t(((int(B_Random())) - 128) >> 2)) >> 24);
                turn_timer = TICTIME(1.50);
            }
        }
        else if (full_stop)
        {
            // Stop
            if (goto_mobj)
            {
                // stop trying to reach this sector
                cannot_reach_sector = unsigned(goto_mobj->subsector->sector - mp->sectors);
                cannot_reach_timer = TICTIME(180); // 180 seconds
                look_stale = TICTIME(2);           // look for something else
            }

            TurnAwayPoint(Fx(px), Fx(py));
            if (tic_task_ != BB_turn_away)
            {
                tic_task_ = BB_turn_away;
                turn_timer = TICTIME(0.90);
            }

            if (blocked_count < 10)
            {
                // The forwardmove_step is in the direction we test stepped, that was blocked.
                flags |= BF_backup;
                // backup uses a negative move, not BF_backup
                forwardmove = (mom_dist > FIXINT(10)) ? -forwardmove_step : -forwardmove_step / 4;
            }
            else
            {
                forwardmove = 0;
                sidemove = 0; // cannot tell which way the edge might be
                flags &= ~BF_backup;
            }

            if (tmr_blocking_mobj && !(flags & (BF_bump | BF_avoid_mobj)))
            {
                avoid_timer = TICTIME(3.34);
                turn_timer = TICTIME(0.70);
                lastMobj = tmr_blocking_mobj; // to avoid it
                flags |= BF_avoid_mobj;
            }

            // necessary to slow them down, because the detection is so late
            pmo->vel.x = Fx(R(pmo->vel.x) >> 3);
            pmo->vel.y = Fx(R(pmo->vel.y) >> 3);
            speed_mom >>= 2;
            if (forwardmove > 64)
                forwardmove = 64; // slow
        } // full stop

        for (unsigned i = 0; i < ccc->spechit.size(); i++)
        {
            line_t *specline = ccc->spechit[i];
            if (specline->backsector)
            {
                if (!specline->backsector->ceilingdata && !specline->backsector->floordata &&
                    (specline->doomspecial != 11)) // not the exit switch
                    cmd->buttons |= ticcmd_t::BT_USE;
            }
        }
    } // wall and cliffs
    else
    {
        blocked_count = 0;
    }

    // Carry out the bot movement.
    if (sidemove)
    {
        if (strafe_timer)
        {
            strafe_timer--;
        }
        else
        {
            strafe_timer = byte(((unsigned)B_Random()) / 3);
            flags ^= BF_straferight; // reverse the strafe direction
        }
    }

    // [WDJ] Limit the running.
    if (abs(forwardmove) > botforwardmove1x[0])
    {
        // Running
        if (run_timer < B_RunTics(bot_skill))
        {
            run_timer++;
            goto cmd_move;
        }

        // Tired, must walk.
        forwardmove = forwardmove >> 1; // walk
        if (run_timer == B_RunTics(bot_skill))
        {
            run_timer += TICTIME(10.0); // rest time
            goto cmd_move;
        }
    }

    // walk, tired cooldown
    if (run_timer > 0)
    {
        run_timer--;
        // Run time needs to be proportional to bot_run_tics, so reset to a constant value.
        if (run_timer == B_RunTics(bot_skill))
            run_timer = TICTIME(4.0) - 2; // reset hysterisis
    }
} // bot_try_move

cmd_move:
{
    // bot_speed_frac is the bot's speed capability, which limits the forward and side speed.
    const int speed_frac = B_SpeedFrac(bot_skill);
    if (getenv("DL_DBGCMD")) { FILE *df = fopen(getenv("DL_DBGCMD"), "a"); fprintf(df, "R%d\nT%d fm=%d sm=%d fs=%d mom=%d move_angle=%d prime=%d tic=%d blocked=%d frac=%d\n", int(B_GetRandIndex()), mp->maptic, forwardmove, sidemove, forwspeed, speed_mom, move_angle, prime_task_, tic_task_, blocked_count, speed_frac); fclose(df); }
    int fwd = (forwardmove * speed_frac) >> 7;
    int sid = (sidemove * speed_frac) >> 7;
    cmd->forward = char(2 * fwd); // 2x scale is twice that of 1x
    sid = (flags & BF_straferight) ? sid : -sid;
    cmd->side = char(2 * sid);

    if (closest_missile)
    {
        // 1x B_AvoidMissile
        int bspeed = 2 * ((botsidemove1x[1] * speed_frac) >> 7);
        angle_t missile_angle =
            R_PointToAngle2(pmo->pos.x, pmo->pos.y, closest_missile->pos.x, closest_missile->pos.y);
        int delta = int(pmo->yaw - missile_angle);
        cmd->side = char(delta >= 0 ? -bspeed : bspeed);
    }

    // Every path that uses tic_task will exit through here.
    if (look_stale)
    {
        if (look_timer > look_stale)
            look_timer = look_stale;
    }

    tic_task = byte(tic_task_);
    prime_task = byte(prime_task_);
    task_timer = (unsigned short)task_timer_;
}
}

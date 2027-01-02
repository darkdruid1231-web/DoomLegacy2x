// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: p_enemy.cpp 531 2008-11-02 09:03:56Z smite-meister $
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
/// \brief Enemy thinking, AI.
/// Action Functions that are associated with states/frames.

#include "chex.h"
#include "monsterai.h"
#include "monsterinfight.h"
#include "monsterfriction.h"
#include "nodepatrol.h"
#include "command.h"
#include "cvars.h"
#include "doomdef.h"
#include "doomtype.h"

#include "p_enemy.h"
#include "compat.h"
#include "dehacked.h"
#include "p_spec.h"

#include "g_actor.h"
#include "g_blockmap.h"
#include "g_decorate.h"
#include "g_game.h"
#include "g_map.h"
#include "g_pawn.h"
#include "g_player.h"

#include "m_random.h"
#include "p_maputl.h"
#include "r_presentation.h"
#include "sounds.h"
#include "tables.h"

//
// P_NewChaseDir related LUT.
//
static dirtype_t opposite[] = {DI_WEST,
                               DI_SOUTHWEST,
                               DI_SOUTH,
                               DI_SOUTHEAST,
                               DI_EAST,
                               DI_NORTHEAST,
                               DI_NORTH,
                               DI_NORTHWEST,
                               DI_NODIR};

static dirtype_t diags[] = {DI_NORTHWEST, DI_NORTHEAST, DI_SOUTHWEST, DI_SOUTHEAST};

/// MBF21 "Fast speed" of things: {type, normal speed, fast speed} (1x apply_alt_info_speed).
static struct AltSpeed
{
    mobjtype_t type;
    float speed[2];
} alt_speeds[256];
static int num_alt_speeds = 0;

static void ApplyAltSpeeds(int select)
{
    for (int i = 0; i < num_alt_speeds; i++)
        mobjinfo[alt_speeds[i].type].speed = alt_speeds[i].speed[select];
}

void P_SetAltSpeed(int type, float normal, float fast)
{
    int i;
    for (i = 0; i < num_alt_speeds && alt_speeds[i].type != type; i++)
        ;
    if (i == num_alt_speeds)
    {
        if (i >= 256)
            return;
        num_alt_speeds++;
    }
    alt_speeds[i].type = mobjtype_t(type);
    alt_speeds[i].speed[0] = normal;
    alt_speeds[i].speed[1] = fast;
    mobjinfo[type].speed = alt_speeds[i].speed[cv_fastmonsters.value ? 1 : 0];
}

/// 1x p_enemy.c:419: the frames flagged SKILL5FAST (the Demon's by default, or from DeHackEd
/// "MBF21 Bits") run at half the tics.  The tics are restored exactly (the odd bit is saved).
void P_SetFastStates(bool fast)
{
    for (int i = 0, n = G_NumStates(); i < n; i++)
    {
        state_t *st = G_StateFromNumber(i);
        if (!(st->frflags & SFF_SKILL5_FAST))
            continue;

        if (fast && !(st->frflags & SFF_SKILL5_APPLIED))
        {
            if (st->tics >= 2)
            {
                st->frflags &= ~SFF_SKILL5_LSB;
                if (st->tics & 1)
                    st->frflags |= SFF_SKILL5_LSB;
                st->tics >>= 1;
                st->frflags |= SFF_SKILL5_APPLIED;
            }
        }
        else if (!fast && (st->frflags & SFF_SKILL5_APPLIED))
        {
            st->tics <<= 1;
            if (st->frflags & SFF_SKILL5_LSB)
                st->tics |= 1;
            st->frflags &= ~(SFF_SKILL5_APPLIED | SFF_SKILL5_LSB);
        }
    }
}

void FastMonster_OnChange()
{
    static const struct
    {
        mobjtype_t type;
        float speed[2];
    } MonsterMissileInfo[] = {
        // doom
        {MT_BRUISERSHOT, {15, 20}},
        {MT_HEADSHOT, {10, 20}},
        {MT_TROOPSHOT, {10, 20}},

        // heretic
        {MT_IMPBALL, {10, 20}},
        {MT_MUMMYFX1, {9, 18}},
        {MT_KNIGHTAXE, {9, 18}},
        {MT_REDAXE, {9, 18}},
        {MT_BEASTBALL, {12, 20}},
        {MT_WIZFX1, {18, 24}},
        {MT_SNAKEPRO_A, {14, 20}},
        {MT_SNAKEPRO_B, {14, 20}},
        {MT_HEADFX1, {13, 20}},
        {MT_HEADFX3, {10, 18}},
        {MT_MNTRFX1, {20, 26}},
        {MT_MNTRFX2, {14, 20}},
        {MT_SRCRFX1, {20, 28}},
        {MT_SOR2FX1, {20, 28}},

        {mobjtype_t(-1), {-1, -1}} // Terminator
    };

    P_SetFastStates(cv_fastmonsters.value);

    int i;
    for (i = 0; MonsterMissileInfo[i].type != -1; i++)
    {
        mobjinfo[MonsterMissileInfo[i].type].speed =
            MonsterMissileInfo[i].speed[cv_fastmonsters.value];
        // the spawned things read the speed from their ActorInfo, a copy made when the game was loaded
        if (ActorInfo *ai = aid[MonsterMissileInfo[i].type])
            ai->speed = MonsterMissileInfo[i].speed[cv_fastmonsters.value];
    }

    ApplyAltSpeeds(cv_fastmonsters.value ? 1 : 0); // DeHackEd "Fast speed" overrides the above
    G_DecorateSpeeds(cv_fastmonsters.value);
}

bool P_CheckSpecialDeath(DActor *m, int dtype)
{
    bool ret = false;

    // Check for flame death
    if ((dtype & dt_TYPEMASK) == dt_heat)
    {
        ret = true;
        switch (m->type)
        {
            case MT_FIGHTER_BOSS:
                S_StartSound(m, SFX_PLAYER_FIGHTER_BURN_DEATH);
                m->SetState(S_PLAY_F_FDTH1);
                break;
            case MT_CLERIC_BOSS:
                S_StartSound(m, SFX_PLAYER_CLERIC_BURN_DEATH);
                m->SetState(S_PLAY_C_FDTH1);
                break;
            case MT_MAGE_BOSS:
                S_StartSound(m, SFX_PLAYER_MAGE_BURN_DEATH);
                m->SetState(S_PLAY_M_FDTH1);
                break;
            case MT_TREEDESTRUCTIBLE:
                m->SetState(S_ZTREEDES_X1);
                m->height = 24;
                S_StartSound(m, SFX_TREE_EXPLODE);
                break;
            default:
                ret = false;
                break;
        }

        if (ret)
            return true;
    }

    if ((dtype & dt_TYPEMASK) == dt_cold)
    {
        ret = true;
        m->flags |= MF_ICECORPSE; // frozen corpse: shatter on impact, skip corpse-queue rotation
        switch (m->type)
        {
            case MT_BISHOP:
                m->SetState(S_BISHOP_ICE);
                break;
            case MT_CENTAUR:
            case MT_CENTAURLEADER:
                m->SetState(S_CENTAUR_ICE);
                break;
            case MT_DEMON:
            case MT_DEMON2:
                m->SetState(S_DEMON_ICE);
                break;
            case MT_SERPENT:
            case MT_SERPENTLEADER:
                m->SetState(S_SERPENT_ICE);
                break;
            case MT_WRAITH:
            case MT_WRAITHB:
                m->SetState(S_WRAITH_ICE);
                break;
            case MT_ETTIN:
                m->SetState(S_ETTIN_ICE1);
                break;
            case MT_FIREDEMON:
                m->SetState(S_FIRED_ICE1);
                break;
            case MT_FIGHTER_BOSS:
                m->SetState(S_FIGHTER_ICE);
                break;
            case MT_CLERIC_BOSS:
                m->SetState(S_CLERIC_ICE);
                break;
            case MT_MAGE_BOSS:
                m->SetState(S_MAGE_ICE);
                break;
            case MT_PIG:
                m->SetState(S_PIG_ICE);
                break;
            default:
                // flags &= ~MF_ICECORPSE;
                ret = false;
                break;
        }
    }

    return ret;
}

//
// ENEMY THINKING
// Enemies are always spawned
// with targetplayer = -1, threshold = 0
// Most monsters are spawned unaware of all players,
// but some can be made preaware
//

//
// Called by P_NoiseAlert.
// Recursively traverse adjacent sectors,
// sound blocking lines cut off traversal.
//

static Actor *soundtarget;

static void P_RecursiveSound(sector_t *sec, int soundblocks)
{
    // wake up all monsters in this sector
    if (sec->validcount == validcount && sec->soundtraversed <= soundblocks)
        return; // already flooded with louder sound

    sec->validcount = validcount;
    sec->soundtraversed = soundblocks;
    sec->soundtarget = soundtarget;

    for (int i = 0; i < sec->linecount; i++)
    {
        line_t *check = sec->lines[i];
        if (!(check->flags & ML_TWOSIDED))
            continue;

        if (game.mode >= gm_heretic)
        {
            // Heretic/Hexen P_LineOpening: just the two sectors' heights, no mover involved
            sector_t *a = check->sideptr[0]->sector, *b = check->sideptr[1]->sector;
            fixed_t top = a->ceilingheight < b->ceilingheight ? a->ceilingheight : b->ceilingheight;
            fixed_t bottom = a->floorheight > b->floorheight ? a->floorheight : b->floorheight;
            if (top - bottom <= 0)
                continue; // closed door
        }
        else
        {
            line_opening_t *open = line_opening_t::Get(check, soundtarget); // TODO not accurate, but...

            if (open->Range() <= 0)
                continue; // closed door
        }

        sector_t *other;

        if (check->sideptr[0]->sector == sec)
            other = check->sideptr[1]->sector;
        else
            other = check->sideptr[0]->sector;

        // sound can cross one ML_SOUNDBLOCK line, but no more
        if (check->flags & ML_SOUNDBLOCK)
        {
            if (soundblocks <= 0)
                P_RecursiveSound(other, soundblocks + 1);
        }
        else
            P_RecursiveSound(other, soundblocks);
    }
}

// If a monster yells at a player,
// it will alert other monsters to the player.
void P_NoiseAlert(Actor *target, Actor *emitter)
{
    soundtarget = target;
    validcount++;
    P_RecursiveSound(emitter->subsector->sector, 0);
}

/// The monster's own melee reach (1x info->melee_range): MBF21 "Melee range", else 64 (128 LONGMELEE).
fixed_t DActor::MeleeRange() const
{
    if (info->meleerange > 0)
        return fixed_t(info->meleerange);
    return fixed_t((flags3 & MF3_LONGMELEE) ? (MELEERANGE * 2) : MELEERANGE);
}

bool DActor::CheckMeleeRange()
{
    Actor *pl = target;

    if (pl == NULL)
        return false;

    if (game.mode >= gm_heretic) // Heretic and Hexen P_CheckMeleeRange: the plain range, no -20 + target radius
        return CheckMeleeRangeAt(MeleeRange());

    return CheckMeleeRangeAt(MeleeRange() - 20 + pl->radius);
}

/// 1x P_CheckMeleeRange_at (p_enemy.c:749): \p req_range is the distance that allows the attack.
bool DActor::CheckMeleeRangeAt(fixed_t req_range)
{
    Actor *pl = target;

    if (pl == NULL)
        return false;

    // MBF: friends do not attack other friends
    if (compat::BothFriend(P_IsFriend(this), P_IsFriend(pl)))
        return false;

    fixed_t dist = P_XYdist(pl->pos, pos);

    if (dist >= req_range)
        return false;

    // added:19-03-98: check height now, so that damn imps cant attack
    //                 you if you stand on a higher ledge.
    // 1x p_enemy.c:664: Doom applies that ledge test only when EV_legacy > 111.
    // A vanilla demo leaves EV_legacy at 0, so an imp below the player still
    // starts its melee instead of walking closer.
    if ((game.mode >= gm_heretic || game.demoversion > 111) &&
        (pl->Feet() > Top() || Feet() > pl->Top()))
        return false;

    if (!mp->CheckSight(this, target))
        return false;

    return true;
}

//
// was P_CheckMissileRange
//
bool DActor::CheckMissileRange()
{
    if (!mp->CheckSight(this, target))
        return false;

    if (eflags & MFE_JUSTHIT)
    {
        // the target just hit the enemy, so fight back!
        eflags &= ~MFE_JUSTHIT;
        // MBF: friends do not shoot corpses, and fight on only with some probability
        if (flags3 & MF3_FRIEND)
        {
            Actor *tg = target;
            const bool tg_player = tg->Inherits<PlayerPawn>() != NULL;
            const bool tg_justhit = (tg->eflags & MFE_JUSTHIT) != 0;
            const bool infight = monsterinfight::Infighting(monster_infight);
            // 1x p_enemy.c:898 draws pr_defect only when its && / || chain gets that far
            int roll = 0;
            if (tg->health > 0 && P_IsFriend(tg) && (tg_player ? !infight : !tg_justhit))
                roll = P_Random();
            return compat::MissileRangeAfterHit(true, tg->health, P_IsFriend(tg), tg_player,
                                                tg_justhit, infight, roll);
        }
        return true;
    }

    // MBF: friendly monsters don't attack other friendly monsters or players
    if (compat::MissileRangeBlockedByFriendship(P_IsFriend(this), P_IsFriend(target)))
        return false;

    if (reactiontime)
        return false; // do not attack yet

    Actor *t = target;

    // OPTIMIZE: get this from a global checksight
    int dist = P_XYdist(pos, t->pos).floor() - 64;

    if (!info->meleestate)
        dist -= 128; // no melee attack, so fire more

    // 1x p_enemy.c:926-985, flag driven (MBF21), the flags default on MT_VILE, MT_UNDEAD, ...
    if (flags3 & MF3_SHORTMRANGE)
    {
        if (dist > 14 * 64)
            return false; // too far away
    }

    if (flags3 & MF3_LONGMELEE)
    {
        if (dist < 196)
            return false; // close for fist attack
    }

    if (flags3 & MF3_RANGEHALF)
        dist >>= 1;

    if (dist > 200)
        dist = 200;

    if ((flags3 & MF3_HIGHERMPROB) && dist > 160)
        dist = 160;

    if (P_Random() < dist)
        return false;

    // MBF: do not fire if a friend is in the way
    if ((flags3 & MF3_FRIEND) && HitFriend())
        return false;

    return true;
}

//
// P_Move
// Move non-player  in the current direction,
// returns false if the move is blocked.
//
static const float fff = 47000.0 / 65536.0; // roughly 1/sqrt(2)
static const fixed_t xspeed[8] = {1, fff, 0, -fff, -1, -fff, 0, fff};
static const fixed_t yspeed[8] = {0, fff, 1, fff, 0, -fff, -1, -fff};

extern float normal_friction;

/// 1x tmr_dropoffline: the dropoff edge line of the last monster move, read by P_TryWalk.
static line_t *tmr_dropoffline = NULL;
/// 1x trywalk_dropoffline: the dropoff line of a failed walk during the current P_NewChaseDir.
static line_t *trywalk_dropoffline = NULL;

bool DActor::P_Move(int dropoff_kind)
{
    if (eflags & MFE_BLASTED)
        return true;
    if (movedir == DI_NODIR)
        return false;

#ifdef PARANOIA
    if (movedir >= 8)
        I_Error("Weird movedir!");
#endif

    int speed = info->speed;
    const vec_t<fixed_t> old_vel = vel;

    // 1x p_enemy.c:1262-1380: monsters keep momentum, and are slowed by mud and sped by ice
    const monsterfriction::Mode fmode =
        monsterfriction::ModeFor(cv_monsterfriction.value, compat::Get().mbf && compat::Get().variable_friction);
    if (fmode.friction && pos.z <= floorz && !(eflags & MFE_FLY))
    {
        // 1x P_GetFriction / P_GetMoveFactor (p_map.c:316,399) for monsters: MBF only
        float friction = normal_friction;
        float mf = 1.0f;
        if (compat::Get().mbf && compat::Get().variable_friction && !(flags & (MF_NOCLIPLINE | MF_NOGRAVITY)))
        {
            bool found = false;
            for (msecnode_t *node = touching_sectorlist; node; node = node->m_tnext)
            {
                sector_t *sec = node->m_sector;
                if (pos.z <= sec->FloorAt(pos.x, pos.y) && (!found || sec->friction < friction))
                {
                    friction = sec->friction;
                    mf = sec->movefactor;
                    found = true;
                }
            }
            if (friction < normal_friction && mf < 0.25f)
            {   // phares 3/11/98: you start off slowly, then increase as you get better footing
                const float M = 15000.0f / 65536.0f;
                float momentum = P_AproxDistance(vel.x, vel.y).Float();
                if (momentum > M * 4)
                    mf *= 8;
                else if (momentum > M * 2)
                    mf *= 4;
                else if (momentum > M)
                    mf *= 2;
            }
        }

        const fixed_t dirx = xspeed[movedir], diry = yspeed[movedir];
        bool ice_ok = true;
        if (friction > normal_friction)
        {
            vec_t<fixed_t> np(pos.x + speed * dirx, pos.y + speed * diry, pos.z);
            ice_ok = CheckPosition(np, PC_FIT)->xy_move_ok;
        }

        monsterfriction::Step st = monsterfriction::Walk(
            fmode, speed, dirx.value(), diry.value(), friction, mf, vel.x == 0 && vel.y == 0, ice_ok);
        speed = st.speed;
        vel.x += fixed_t(st.addx, true);
        vel.y += fixed_t(st.addy, true);
    }

    // cppcheck-suppress arrayIndexOutOfBoundsCond -- movedir == DI_NODIR(8) already returned above
    fixed_t tryx = pos.x + speed * xspeed[movedir];
    fixed_t tryy = pos.y + speed * yspeed[movedir];

    pair<bool, position_check_t *> ppp = TryMove(tryx, tryy, false, dropoff_kind);
    position_check_t *ccc = ppp.second;
    tmr_dropoffline = ccc->dropoffline; // 1x tmr_dropoffline, read by P_TryWalk

    if (!ppp.first)
    {
        vel.x = old_vel.x; // cancel any momentum changes for the next try
        vel.y = old_vel.y;

        // open any specials
        if (flags & MF_FLOAT && ccc->floatok)
        {
            // must adjust height
            if (pos.z < ccc->op.bottom)
                pos.z += FLOATSPEED;
            else
                pos.z -= FLOATSPEED;

            eflags |= MFE_INFLOAT;
            return true;
        }

        if (!ccc->spechit.size())
            return false;

        movedir = DI_NODIR;

        bool good = false;
        line_t *hit_block_line = NULL;
        while (ccc->spechit.size())
        {
            line_t *ld = ccc->spechit.back();
            // 1x p_enemy.c:1118: good when P_UseSpecialLine returns true, which is a door (or
            // switch) the monster actually operated. A special it cannot use stays blocked, so
            // the chase picks another direction instead of standing on the line.
            if (mp->ActivateLine(ld, this, 0, SPAC_USE))
            {
                good = true;
                if (ld == ccc->block_line)
                    hit_block_line = ld; // 1x hit_block
            }
            // Old version before use/cross/impact specials were combined
            // if (mp->UseSpecialLine(this, ld, 0))
            ccc->spechit.pop_back();
        }

        // 1x p_enemy.c:1458-1475: a little randomness to get unstuck from a door frame
        if (monsterfriction::DoorStuckRolls(cv_doorstuck.value, good))
        {
            const bool hit_block = cv_doorstuck.value == 1 && ccc->block_line && hit_block_line == ccc->block_line;
            good = monsterfriction::DoorStuckGood(cv_doorstuck.value, P_Random(), hit_block);
        }
        return good;
    }
    else
    {
        // 1x p_enemy.c:1496: the last move sensed a dropoff, reduce the momentum (friction 0x6000).
        // 1x scales momy by the already reduced momx, a typo kept for the same behaviour.
        if (fmode.momentum && tmr_dropoffline)
        {
            vel.x = fixed_t(Sint32((Sint64(vel.x.value()) * monsterai::FRICTION_DROPOFF) >> 16), true);
            vel.y = fixed_t(Sint32((Sint64(vel.x.value()) * monsterai::FRICTION_DROPOFF) >> 16), true);
        }
        eflags &= ~MFE_INFLOAT;
    }

    if (!(flags & MF_FLOAT))
    {
        // 1x p_enemy.c:1510: with monstergravity On the fall is left to ZMovement
        if (!(cv_monstergravity.value == 2 || (cv_monstergravity.value == 1 && ccc->felldown)))
        {
            if (pos.z > floorz)
                HitFloor();
            pos.z = floorz;
        }
    }
    return true;
}

// 1x P_IsOnLift (MBF): is the actor on an active lift, or in a sector a line can start as a lift?
static bool IsOnLift(Actor *a)
{
    sector_t *sec = a->subsector->sector;

    if (sec->floordata && sec->floordata->Inherits<plat_t>())
        return true;

    if (!sec->tag)
        return false;

    for (int i = 0; i < a->mp->numlines; i++)
    {
        const line_t &l = a->mp->lines[i];
        if (l.tag == sec->tag && compat::IsLiftSpecial(l.doomspecial))
            return true;
    }
    return false;
}

bool DActor::P_IsOnLift()
{
    return IsOnLift(this);
}

/// 1x P_IsUnderDamage (MBF): 1 when a ceiling above moves up, -1 when it crushes, 0 otherwise.
static int IsUnderDamage(Actor *a)
{
    int dir = 0;
    for (msecnode_t *ts = a->touching_sectorlist; ts; ts = ts->m_tnext)
    {
        Thinker *cl = ts->m_sector->ceilingdata;
        ceiling_t *c = cl ? cl->Inherits<ceiling_t>() : NULL;
        if (c)
            dir |= c->Direction();
    }
    return dir;
}

bool P_ActorIsOnLift(Actor *a)
{
    return IsOnLift(a);
}

int P_ActorUnderDamage(Actor *a)
{
    return IsUnderDamage(a);
}

// 1x P_SmartMove (MBF): P_Move, but stay on a lift when the target is on one too.
bool DActor::P_SmartMove()
{
    const compat::State &cs = compat::Get();
    bool on_lift = compat::StayOnLift(cs, target != NULL, target ? target->health : 0,
                                      target && target->subsector->sector->tag == subsector->sector->tag,
                                      cs.mbf_staylift && target && P_IsOnLift());
    // 1x p_enemy.c:1552
    int under_damage = 0;
    const bool avoid_hazard = P_MbfAI() && cv_mbf_monster_avoid_hazard.value;
    if (avoid_hazard)
        under_damage = IsUnderDamage(this);

    // MBF dogs: step down small ledges, jump down big ones towards a friendly target
    const bool is_dog = P_IsDogType(type, (flags3 & MF3_FRIEND) != 0);
    const bool same_side = target && P_IsFriend(target) == P_IsFriend(this);
    const float tdist = target ? P_XYdist(pos, target->pos).Float() : 0.0f;
    int roll = 0;
    // 1x p_enemy.c:1572: dogs jump further while the player called them
    const float jump_range = mp->come_here ? 250.0f : 144.0f;
    if (is_dog && cv_mbf_dog_jumping.value && same_side && tdist < jump_range)
        roll = P_Random(); // only consumed when 1x consumes it
    compat::DropoffKind dk = compat::MonsterDropoffKind(
        is_dog, cv_mbf_dog_jumping.value, target != NULL, same_side, tdist, roll, jump_range);

    if (!P_Move(dk))
        return false;

    // Stay on the lift (most of the time) rather than walking off it.
    if (on_lift && compat::StayOnLiftVeto(P_Random()) && !P_IsOnLift())
    {
        movedir = DI_NODIR;
        return true;
    }

    // 1x p_enemy.c:1593: get away from damaging areas (crushers), the avoid roll only when under one
    if (avoid_hazard && under_damage == 0)
    {
        under_damage = IsUnderDamage(this);
        if (under_damage && (under_damage < 0 || P_Random() < 200))
            movedir = DI_NODIR;
    }
    return true;
}

//
// Attempts to move actor on
// in its current (ob->moveangle) direction.
// If blocked by either a wall or an actor
// returns FALSE
// If move is either clear or blocked only by a door,
// returns TRUE and sets...
// If a door is in the way,
// an OpenDoor call is made to start it opening.
//
bool DActor::P_TryWalk()
{
    if (!P_SmartMove())
    {
        // record if failing due to dropoff (1x p_enemy.c:1630)
        if (tmr_dropoffline)
            trywalk_dropoffline = tmr_dropoffline;
        return false;
    }

    movecount = P_Random() & 15;
    return true;
}

// 1x P_AvoidDropoff (p_enemy.c:1651-1706): monsters try to move away from tall dropoffs.
static bbox_t ad_bbox;
static fixed_t ad_floorz, ad_dx, ad_dy;

static bool PIT_AvoidDropoff(line_t *line)
{
    if (line->backsector && ad_bbox.BoxTouchBox(line->bbox) && ad_bbox.BoxOnLineSide(line) == -1)
    {
        // touching the line, the monster must contact one of the two floors and the other must
        // be a tall dropoff
        angle_t angle;
        int side = monsterai::DropSide(line->frontsector->floorheight.value(),
                                       line->backsector->floorheight.value(), ad_floorz.value());
        if (side > 0)
            angle = R_PointToAngle2(0, 0, line->dx, line->dy); // front side dropoff
        else if (side < 0)
            angle = R_PointToAngle2(line->dx, line->dy, 0, 0); // back side dropoff
        else
            return true; // not a dropoff

        // move away from the dropoff at a standard speed, contacted lines are cumulative
        ad_dx = fixed_t(ad_dx.value() - finesine[angle >> ANGLETOFINESHIFT].value() * 32, true);
        ad_dy = fixed_t(ad_dy.value() + finecosine[angle >> ANGLETOFINESHIFT].value() * 32, true);
    }
    return true;
}

/// Returns true (and the delta) when movement away from a dropoff is prescribed.
bool DActor::AvoidDropoff(fixed_t &dx, fixed_t &dy)
{
    ad_bbox.Set(pos.x, pos.y, radius);
    ad_floorz = pos.z; // remember floor height
    ad_dx = ad_dy = fixed_t(0);

    mp->blockmap->IterateLinesRadius(pos.x, pos.y, radius, PIT_AvoidDropoff);

    dx = ad_dx;
    dy = ad_dy;
    return ad_dx.value() | ad_dy.value();
}

/// 1x P_NewChaseDir (p_enemy.c:1914): the MBF additions before the old Doom logic.
void DActor::P_NewChaseDir()
{
    if (!target)
        I_Error("P_NewChaseDir: called with no target");

    // cppcheck-suppress nullPointerRedundantCheck -- I_Error does not return
    fixed_t deltax = target->pos.x - pos.x;
    fixed_t deltay = target->pos.y - pos.y;

    // killough 8/8/98: sometimes move away from the target, keeping distance
    strafecount = 0;

    if (P_MbfAI())
    {
        fixed_t dx, dy;
        if (monsterai::WantsDropoffAvoidance(cv_mbf_dropoff.value != 0, floorz.value(), dropoffz.value(),
                                             pos.z.value(), (flags & (MF_DROPOFF | MF_FLOAT)) != 0) &&
            AvoidDropoff(dx, dy))
        {
            P_NewChaseDir_P2(dx, dy);

            // if moving away from a dropoff, small steps get the monster away from it
            movecount = 1;
            return;
        }

        const int dist = P_AproxDistance(deltax, deltay).value();

        // move away from friends when too close, except in certain situations (a crowded lift)
        const bool both_friend = P_IsFriend(this) && P_IsFriend(target);
        if (monsterai::KeepsDistanceFromFriend(both_friend, dist, cv_mbf_distfriend.value * 0x10000,
                                               both_friend && IsOnLift(target),
                                               both_friend && IsUnderDamage(this) != 0))
        {
            deltax = -deltax;
            deltay = -deltay;
        }
        else if (target->health > 0 && P_IsFriend(target) != P_IsFriend(this))
        {
            // live enemy target
            monsterai::BackingInput bi;
            bi.backing_on = cv_mbf_monster_backing.value != 0;
            bi.actor_has_missile = info->missilestate != NULL;
            bi.actor_is_skull = type == MT_SKULL;
            DActor *td = target->Inherits<DActor>();
            PlayerPawn *tp = target->Inherits<PlayerPawn>();
            bi.target_has_missile = td ? td->info->missilestate != NULL
                                       : (tp && tp->info->missilestate != NULL);
            bi.dist = dist;
            bi.target_melee_range = td ? td->MeleeRange().value() : monsterai::MELEERANGE;
            bi.target_is_player = tp != NULL;
            bi.weapon_flees =
                tp && (tp->weaponinfo[tp->readyweapon].flags & WPF_FLEE_MELEE) != 0;
            if (monsterai::BacksAway(bi))
            {
                // back away from a melee attacker
                strafecount = monsterai::StrafeCount(P_Random());
                deltax = -deltax;
                deltay = -deltay;
            }
        }
    }

    P_NewChaseDir_P2(deltax, deltay);

    // if strafing, set movecount to strafecount so that old Doom logic still works the same
    movecount = monsterai::MoveCountWhileStrafing(movecount, strafecount);
}

/// 1x P_NewChaseDir_P2 (p_enemy.c:1745): the old Doom chase direction logic towards a delta.
void DActor::P_NewChaseDir_P2(fixed_t deltax, fixed_t deltay)
{
    dirtype_t d[3];

    trywalk_dropoffline = NULL; // clear the dropoff record

    int olddir = movedir;
    dirtype_t turnaround = opposite[olddir];

    if (deltax > 10)
        d[1] = DI_EAST;
    else if (deltax < -10)
        d[1] = DI_WEST;
    else
        d[1] = DI_NODIR;

    if (deltay < -10)
        d[2] = DI_SOUTH;
    else if (deltay > 10)
        d[2] = DI_NORTH;
    else
        d[2] = DI_NODIR;

    // try direct route
    if (d[1] != DI_NODIR && d[2] != DI_NODIR)
    {
        movedir = diags[((deltay < 0) << 1) + (deltax > 0)];
        if (movedir != turnaround && P_TryWalk())
            return;
    }

    // try other directions
    if (P_Random() > 200 || abs(deltay) > abs(deltax))
    {
        dirtype_t temp = d[1];
        d[1] = d[2];
        d[2] = temp;
    }

    if (d[1] == turnaround)
        d[1] = DI_NODIR;
    if (d[2] == turnaround)
        d[2] = DI_NODIR;

    if (d[1] != DI_NODIR)
    {
        movedir = d[1];
        if (P_TryWalk())
        {
            // either moved forward or attacked
            return;
        }
    }

    if (d[2] != DI_NODIR)
    {
        movedir = d[2];
        if (P_TryWalk())
            return;
    }

    // there is no direct path to the player,
    // so pick another direction.
    if (olddir != DI_NODIR)
    {
        movedir = olddir;

        if (P_TryWalk())
            return;
    }

    int tdir;
    // randomly determine direction of search
    if (P_Random() & 1)
    {
        for (tdir = DI_EAST; tdir <= DI_SOUTHEAST; tdir++)
        {
            if (tdir != turnaround)
            {
                movedir = tdir;

                if (P_TryWalk())
                    return;
            }
        }
    }
    else
    {
        for (tdir = DI_SOUTHEAST; tdir >= DI_EAST; tdir--)
        {
            if (tdir != turnaround)
            {
                movedir = tdir;

                if (P_TryWalk())
                    return;
            }
        }
    }

    if (turnaround != DI_NODIR)
    {
        movedir = turnaround;
        if (P_TryWalk())
            return;
        movedir = DI_NODIR;
    }

    // 1x p_enemy.c:1852: do not glide off ledges. Momentum got the monster stuck on an edge, so move
    // perpendicular to the dropoff line to get unstuck.
    if (monsterfriction::ModeFor(cv_monsterfriction.value, compat::Get().mbf && compat::Get().variable_friction)
            .momentum &&
        trywalk_dropoffline)
    {
        line_t *dl = trywalk_dropoffline;
        bool stuck = true;
        fixed_t dax, day;
        if (subsector->sector == dl->frontsector)
        {
            dax = dl->dy; // vector to the front sector
            day = -dl->dx;
        }
        else if (subsector->sector == dl->backsector)
        {
            dax = -dl->dy; // vector to the back sector
            day = dl->dx;
        }
        else
        {
            vel.x = vel.y = fixed_t(0);
            stuck = false;
        }

        if (stuck)
        {
            // observe monsters on a ledge, tuned backpedal speed constant
            Sint64 backpedal = Sint64(info->speed) * monsterai::BACKPEDAL_CONSTANT;
            Sint64 dal = Sint64(P_AproxDistance(dax, day).value()) * 65536 / (backpedal ? backpedal : 1);
            if (dal > 1)
            {
                dax = fixed_t(Sint32(Sint64(dax.value()) * 65536 / dal), true);
                day = fixed_t(Sint32(Sint64(day.value()) * 65536 / dal), true);
            }
            if (TryMove(pos.x + dax, pos.y + day, true).first)
                return; // moved, movedir stays DI_NODIR as in 1x accept_move
        }

        // must fall off the conveyor end, but not off high ledges; 1x scales momy by the
        // reduced momx (typo, same behaviour)
        vel.x = fixed_t(Sint32((Sint64(vel.x.value()) * 0xA000) >> 16), true);
        vel.y = fixed_t(Sint32((Sint64(vel.x.value()) * 0xA000) >> 16), true);
    }

    movedir = DI_NODIR; // can not move
}

/// 1x MF_FRIEND test. Players are friends whenever friends are enabled and it is not deathmatch
/// (1x p_mobj.c:2699-2712).
bool P_IsFriend(const Actor *a)
{
    if (a->flags3 & MF3_FRIEND)
        return true;
    return compat::Get().friend_enabled && !cv_deathmatch.value &&
           const_cast<Actor *>(a)->Inherits<PlayerPawn>() != NULL;
}

/// MBF AI applies to Doom-family games only until the compat state is set per game family (#57).
bool P_MbfAI()
{
    return compat::Get().mbf && game.mode != gm_heretic && game.mode != gm_hexen;
}

bool P_ActorSentient(const Actor *a)
{
    const DActor *d = const_cast<Actor *>(a)->Inherits<DActor>();
    if (d)
        return compat::Sentient(a->health, d->info && d->info->seestate);
    return a->health > 0; // player pawns
}

int P_ActorType(const Actor *a)
{
    const DActor *d = const_cast<Actor *>(a)->Inherits<DActor>();
    return d ? (int)d->type : (int)MT_PLAYER;
}

bool P_BoomAI()
{
    return compat::Get().boom && game.mode != gm_heretic && game.mode != gm_hexen;
}

/// 1x P_IsVisible: sight check, and in front of the looker unless \p allaround.
static bool IsVisible(Actor *actor, Actor *mo, bool allaround)
{
    if (!allaround)
    {
        angle_t an = R_PointToAngle2(actor->pos, mo->pos) - actor->yaw;
        if (an > ANG90 && an < ANG270 && P_XYdist(mo->pos, actor->pos) > MELEERANGE)
            return false; // behind back
    }
    return actor->mp->CheckSight(actor, mo);
}

static Actor *looker;
static int search_count;

// PERF: linear scan over all thinkers. A spatial improvement would use
// P_BlockThingsIterator (blockmap API) to limit the search radius instead.
static bool IT_FindEnemies(Thinker *th)
{
    const int MONS_LOOK_RANGE = 20 * 64;
    const int MONS_LOOK_LIMIT = 64;

    Actor *a = th->Inherits<Actor>();

    if (!a)
        return true; // not an Actor

    if (!(a->flags & MF_VALIDTARGET) || !(a->flags & MF_SHOOTABLE) || (a->flags & MF_CORPSE))
    {
        return true; // not a valid target
    }

    if (P_XYdist(looker->pos, a->pos) > MONS_LOOK_RANGE)
        return true; // out of range

    if (P_Random() < 16)
        return true; // skip on a whim

    if (search_count++ > MONS_LOOK_LIMIT)
        return false; // stop searching

    if ((looker->team && looker->team == a->team) || // I pity the foo' who's not on my team!
        a == looker || a == looker->owner)
        return true;

    if (!looker->mp->CheckSight(looker, a))
        return true; // out of sight

    looker->target = a; // found a target
    return false;
}

// If allaround is false, only look 180 degrees in front.
// Returns true if a new target is found
//
// First looks for enemy players, then for any Actor who does not belong to the same team!
// Armies of monsters fighting against each other!
// Hexen P_LookForMonsters: with the only player dead, monsters pick fights with each other.
static DActor *lfm_self = NULL;
static Actor *lfm_found = NULL;
static int lfm_count = 0;
static bool lfm_giveup = false;

static bool IT_LookForMonsters(Actor *mo)
{
    DActor *self = lfm_self;
    if (!(mo->flags & MF_COUNTKILL) || mo == self || mo->health <= 0)
        return true;
    if (P_XYdist(self->pos, mo->pos) > (game.mode == gm_heretic ? 20 : 16) * 64)
        return true; // out of range
    if (P_Random() < 16)
        return true; // skip
    if (lfm_count++ > 64)
    {
        lfm_giveup = true;
        return false; // stop searching
    }
    if (!self->mp->CheckSight(self, mo))
        return true;
    lfm_found = mo;
    return false;
}

static bool HexenLookForMonsters(DActor *self, PlayerPawn *player)
{
    if (!self->mp->CheckSight(player, self))
        return false; // the player cannot see this monster
    lfm_self = self;
    lfm_found = NULL;
    lfm_count = 0;
    lfm_giveup = false;
    self->mp->IterateActors(IT_LookForMonsters);
    if (lfm_found && !lfm_giveup)
    {
        self->target = lfm_found;
        return true;
    }
    return false;
}

bool DActor::LookForEnemies(bool allaround)
{
    int n = mp->players.size();

    if ((game.mode == gm_hexen || game.mode == gm_heretic) && !game.netgame && !game.multiplayer && n >= 1 && mp->players[0]->pawn && mp->players[0]->pawn->health <= 0)
        return HexenLookForMonsters(this, mp->players[0]->pawn);
    if ((game.mode == gm_hexen || game.mode == gm_heretic) && !game.netgame && !game.multiplayer && n == 0 && mp->reborn_corpse)
        return HexenLookForMonsters(this, mp->reborn_corpse); // the player just pressed use: still dead for this tic
    if (n == 0)
        goto noplayerfound;

    // MBF: friendly monsters go back to a player, visible or not (1x P_LookForPlayers)
    if (flags3 & MF3_FRIEND)
    {
        for (int anyone = 0; anyone <= 1; anyone++)
            for (int c = 0; c < n; c++)
            {
                PlayerInfo *k = mp->players[c];
                if (!k->pawn || k->pawn->health <= 0 || (k->pawn->flags & MF_CORPSE) ||
                    k->spectator)
                    continue;
                if (anyone || IsVisible(this, k->pawn, allaround))
                {
                    RememberNode();
                    target = k->pawn;
                    // get out of the refiring loop, to avoid hitting the player accidentally
                    if (info->missilestate)
                    {
                        SetState(info->seestate);
                        eflags &= ~MFE_JUSTHIT;
                    }
                    return true;
                }
            }
        return false;
    }

    // 1x p_enemy.c:2153: a monster told to ignore players does not look for them
    if (!monsterai::LooksForPlayers(eflags & MFE_IGNOREPLAYER))
        return false;

    // 1x p_enemy.c:2171-2211: lastlook is a player slot 0..MAX_PLAYERS-1, initialised with a P_Random
    // roll; the walk ends at the slot before the start, or after two players in the game (all of them for
    // Boom monsters that remember).
    // Heretic and Hexen (p_enemy.c P_LookForPlayers): lastlook is rolled at spawn, the walk uses only
    // slots 0..3, and the "back at the start" test only counts for players that are in the game.
// Vanilla Doom looks the same way, so its demos do too.
#define raven (game.mode == gm_heretic || game.mode == gm_hexen || VanillaDoomDemo())
#define MAX_SLOTS (raven ? 4 : 32) // 1x MAX_PLAYERS
    if (lastlook < 0)
        lastlook = P_Random() % MAX_SLOTS;

    {
        int stop = (lastlook - 1) & (MAX_SLOTS - 1);
        int stopc = (!P_MbfAI() && P_BoomAI() && cv_monster_remember.value != 0) ? MAX_SLOTS : 2;
        int missing = 0;

        for (;; lastlook = (lastlook + 1) & (MAX_SLOTS - 1))
        {
            // 1x p_enemy.c:1845: the early stop is only for EV_legacy >= 147. A vanilla
            // demo leaves EV_legacy at 0, so the search keeps going until two in-game
            // players have been examined. Stopping early skips player 0 whenever lastlook
            // is not 0, and a sergeant that can see the player never wakes.
            if (!raven && game.demoversion >= 147 && lastlook == stop)
                goto noplayerfound; // done looking

            PlayerInfo *k = mp->FindPlayer(lastlook + 1);
            if (!k)
            {
                if (++missing > MAX_SLOTS)
                    goto noplayerfound; // nobody at all
                continue; // not in the game
            }
            missing = 0;

            if (--stopc < 0 || (raven && lastlook == stop))
                goto noplayerfound;
            // 1x p_enemy.c:1853: older demos still stop when the start slot is in the game
            if (!raven && game.demoversion < 147 && lastlook == stop)
                goto noplayerfound;

            if (!k->pawn || k->pawn->health <= 0 || (k->pawn->flags & MF_CORPSE) || k->spectator)
                continue; // dead

        PlayerPawn *p = k->pawn;

        if (!mp->CheckSight(this, p))
            continue; // out of sight

        if ((team && team == p->team) || p == owner)
            continue; // don't target master or teammate

        if (!allaround)
        {
            angle_t an = R_PointToAngle2(pos, p->pos) - yaw;

            if (an > ANG90 && an < ANG270)
            {
                fixed_t dist = P_XYdist(p->pos, pos);
                // if real close, react anyway
                if (dist > MELEERANGE)
                    continue; // behind back
            }
        }

        // 1x p_enemy.c:2231: only Heretic/Hexen have the sneaking test (Doom spectres are not special)
        if (monsterai::ShadowTestsApply(game.mode == gm_heretic || game.mode == gm_hexen,
                                        p->flags & MF_SHADOW))
        {
            // Player is invisible
            if (monsterai::ShadowPlayerSneaking(P_XYdist(p->pos, pos).value(),
                                                P_AproxDistance(p->vel.x, p->vel.y).value(),
                                                fixed_t(MELEERANGE).value()))
                goto noplayerfound; // Player is sneaking - can't detect (vanilla gives up, it does not try the next player)

            if (monsterai::ShadowPlayerUnnoticed(P_Random()))
                goto noplayerfound; // Player isn't sneaking, but still didn't detect
        }

        RememberNode();
        target = p;
        // MBF pursuit: stick to a newly found player for a while (1x p_enemy.c:2251)
        int th = compat::PursuitThresholdOnPlayerTarget(compat::Get());
        if (th > 0)
            threshold = th;
        return true;
        }
    }

#undef raven
#undef MAX_SLOTS
noplayerfound:
    // 1x done_looking (p_enemy.c:2264): Boom monsters without MBF go back to their last enemy
    if (lastenemy && compat::LastEnemyAfterPlayers(P_MbfAI(), P_BoomAI(), cv_monster_remember.value != 0,
                                                   true, lastenemy->health))
    {
        target = lastenemy;
        lastenemy = NULL;
        return true;
    }
    return false;
}

static const int BASETHRESHOLD_ENEMY = 100; // as in p_inter.cpp

/// 1x PIT_FindTarget on one candidate: accept it as the new target if it is a valid, visible
/// enemy of this monster.
bool DActor::AcceptTarget(Actor *mo, bool allaround)
{
    if (mo == this)
        return false;

    DActor *dm = mo->Inherits<DActor>();
    if (!dm && !mo->Inherits<PlayerPawn>())
        return false;

    if (!compat::FindTargetCandidate(P_IsFriend(this), P_IsFriend(mo), mo->health,
                                     (mo->flags & MF_COUNTKILL) != 0,
                                     dm && dm->type == MT_SKULL))
        return false;

    // already in a one-on-one fight with a healthy friend: look for someone else (mostly)
    Actor *t2 = mo->target;
    if (t2 && t2->target == mo)
    {
        DActor *dt2 = t2->Inherits<DActor>();
        int sh = dt2 ? dt2->info->spawnhealth : 100;
        if (compat::FindTargetSkipEngaged(true, P_IsFriend(t2) == P_IsFriend(mo), t2->health, sh,
                                          P_Random()))
            return false;
    }

    if (!IsVisible(this, mo, allaround))
        return false;

    // 1x: remember the previous target, then take the new one
    RememberNode();
    lastenemy = target;
    target = mo;

    // 1x p_enemy.c:2092: move the selected monster to the end of its class list, so that it gets
    // searched last next time
    mp->ClassMove(mo, false);
    return true;
}

// 1x p_enemy.c:2240: remember the old target node for later
static bool IsNode(Actor *a)
{
    DActor *d = a ? a->Inherits<DActor>() : NULL;
    return d && d->type == MT_NODE;
}

void DActor::RememberNode()
{
    if (target && IsNode(target))
        targetnode = target->Inherits<DActor>();
}

static DActor *ft_actor;
static bool ft_allaround;

// 1x P_LookForMonsters (MBF): friends look for monsters, monsters look for friends.
bool DActor::LookForMonsters(bool allaround)
{
    if (!P_BoomAI())
        return false;

    // Boom: no player in sight, go back to the last known enemy (1x p_enemy.c:2308)
    if (lastenemy && compat::LastEnemyInMonsterSearch(true, cv_monster_remember.value != 0, true,
                                                      lastenemy->health,
                                                      compat::BothFriend(P_IsFriend(lastenemy),
                                                                         P_IsFriend(this))))
    {
        target = lastenemy;
        lastenemy = NULL;
        return true;
    }

    if (!P_MbfAI())
        return false;

    // 1x p_enemy.c:2336: dogs and bots answer a "come here" of a player on their side
    if (mp->come_here && (flags3 & MF3_FRIEND))
    {
        PlayerPawn *cp = mp->ComeHerePlayer();
        if (cp && P_IsFriend(cp) == P_IsFriend(this))
        {
            target = cp;
            lastenemy = NULL;
            return true;
        }
    }

    // 1x p_enemy.c:2361: search the class list of the potential targets, bail out when it is empty
    std::list<Actor *> &cap = mp->classlist[(flags3 & MF3_FRIEND) ? Map::CL_ENEMIES : Map::CL_FRIENDS];
    if (cap.empty())
        return false;

    ft_actor = this;
    ft_allaround = allaround;

    const int x = mp->blockmap->CellX(pos.x);
    const int y = mp->blockmap->CellY(pos.y);

    // Search first in the immediate vicinity, then in rings around the actor (1x p_enemy.c:2371)
    if (!BlockSearch(x, y))
        return true;

    for (int d = 1; d < 5; d++)
    {
        int i = 1 - d;
        do
        {
            if (!BlockSearch(x + i, y - d) || !BlockSearch(x + i, y + d))
                return true;
        } while (++i < d);

        do
        {
            if (!BlockSearch(x - d, y + i) || !BlockSearch(x + d, y + i))
                return true;
        } while (--i + d >= 0);
    }

    // Random number of monsters, to prevent patterns from forming (1x p_enemy.c:2396)
    int n = (P_Random() & 31) + 15;
    for (std::list<Actor *>::iterator it = cap.begin(); it != cap.end(); ++it)
    {
        if (--n < 0)
        {
            // Only a subset of the monsters were searched. Move all of the ones which were
            // searched so far to the end of the list.
            cap.splice(cap.end(), cap, cap.begin(), it);
            break;
        }

        if (AcceptTarget(*it, ft_allaround))
            return true; // target sighted
    }
    return false; // no monster found
}

/// 1x P_BlockThingsIterator with PIT_FindTarget: false when a target was taken
bool DActor::BlockSearch(int x, int y)
{
    // the target is taken (and its class list changed) on a hit, so the cell is not walked on
    for (Actor *a = mp->blockmap->CellActors(x, y); a; a = a->bnext)
        if (AcceptTarget(a, ft_allaround))
            return false;
    return true;
}

// 1x P_LookForTargets: friends go after monsters first, others after players first.
bool DActor::LookForTargets(bool allaround)
{
    if (flags3 & MF3_FRIEND)
        return LookForMonsters(allaround) || LookForEnemies(allaround);
    return LookForEnemies(allaround) || LookForMonsters(allaround);
}

// 1x P_HitFriend: tries to prevent shooting at friends. Only meaningful for friends.
bool DActor::HitFriend()
{
    if (!target)
        return false;
    float sine;
    angle_t ang = R_PointToAngle2(pos, target->pos);
    Actor *hit = AimLineAttack(ang, P_XYdist(pos, target->pos).Float(), sine);
    return hit && hit != target && P_IsFriend(hit) && (hit->flags3 & MF3_FRIEND || hit->Inherits<PlayerPawn>());
}


// 1x P_HelpFriend: possibly help a friend under 50% health, unless itself in danger.
bool DActor::HelpFriend()
{
    if (compat::HelpFriendSelfPreservation(health, info->spawnhealth))
        return false;

    // 1x p_enemy.c:2461: walk the class list of its own side (friends or enemies).  The list holds
    // live monsters, and (a hurt player) things 1x moved into it, and it does not skip this monster.
    std::list<Actor *> &cap = mp->classlist[(flags3 & MF3_FRIEND) ? Map::CL_FRIENDS : Map::CL_ENEMIES];
    for (std::list<Actor *>::iterator it = cap.begin(); it != cap.end(); ++it)
    {
        Actor *mo = *it;
        DActor *dm = mo->Inherits<DActor>();
        const int spawnhealth = dm ? dm->info->spawnhealth : 100; // MT_PLAYER spawnhealth

        if (mo->health * 2 >= spawnhealth)
        {
            if (compat::HelpFriendStopSearch(mo->health, spawnhealth, P_Random()))
                break; // give up, nobody needs help
        }
        else if ((mo->eflags & MFE_JUSTHIT) && mo->target && mo->target != target &&
                 AcceptTarget(mo->target, true))
        {
            // ignore any attacking monsters while helping the friend
            threshold = BASETHRESHOLD_ENEMY;
            return true;
        }
    }
    return false;
}

//=========================================
//  COMMON ACTION ROUTINES
//=========================================

//
// A_Look
// Stay in state until a player is sighted.
//
void A_Look(DActor *actor)
{
    // Is there a node we must follow? (1x p_enemy.c:2503)
    if (actor->targetnode)
    {
        actor->target = actor->targetnode;
        actor->SetState(actor->info->seestate);
        return;
    }

    actor->threshold = 0; // any shot will wake up
    actor->pursuecount = 0; // 1x p_enemy.c:2516 (MBF)
    Actor *targ = actor->subsector->sector->soundtarget;

    // MBF: friendly monsters go after monsters first (1x A_Look)
    if ((actor->flags3 & MF3_FRIEND) && actor->LookForTargets(false))
        goto seeyou;

    if (targ && (targ->flags & MF_SHOOTABLE))
    {
        actor->target = targ;

        if (actor->flags & MF_AMBUSH)
        {
            if (actor->mp->CheckSight(actor, actor->target))
                goto seeyou;
        }
        else
            goto seeyou;
    }

    // friends do not look for players here, they already tried above
    if ((actor->flags3 & MF3_FRIEND) || !actor->LookForTargets(false))
        return;

    // go into chase state
seeyou:
    if (cv_slow_react.value)
    {
        // 1x p_enemy.c:2553 ENABLE_SLOW_REACT
        int roll = (actor->reactiontime <= (unsigned)actor->info->reactiontime) ? P_Random() : 0;
        monsterai::SlowReact sr = monsterai::SlowReactDelay(
            cv_slow_react.value, actor->reactiontime, actor->info->reactiontime, roll);
        actor->reactiontime = sr.reactiontime;
        if (sr.delay)
            return;
    }

    if (actor->info->seesound)
    {
        int sound;

        switch (actor->info->seesound)
        {
            case sfx_posit1:
            case sfx_posit2:
            case sfx_posit3:
                sound = sfx_posit1 + P_Random() % 3;
                break;

            case sfx_bgsit1:
            case sfx_bgsit2:
                sound = sfx_bgsit1 + P_Random() % 2;
                break;

            default:
                sound = actor->info->seesound;
                break;
        }

        if ((actor->flags2 & MF2_BOSS) || (actor->flags3 & MF3_FULLVOLSOUNDS))
        {
            // full volume
            S_StartAmbSound(NULL, sound);
        }
        else
            S_StartScreamSound(actor, sound);
    }

    actor->SetState(actor->info->seestate);
    actor->pres->SetAnim(presentation_t::Run);
}

//
// A_Chase
// Actor has a melee attack,
// so it tries to close as fast as possible
//
void A_Chase(DActor *actor)
{
    int delta;

    // 1x p_enemy.c:2671: while called, a friend looks for monsters unless already going to the caller
    if (actor->mp->come_here && (actor->flags3 & MF3_FRIEND))
    {
        PlayerPawn *cp = actor->mp->ComeHerePlayer();
        if (cp && P_IsFriend(cp) == P_IsFriend(actor) && actor->target != cp)
            actor->LookForMonsters(false);
    }

    if (actor->reactiontime)
    {
        actor->reactiontime--;

        // We are pausing at a node, just look for players (1x p_enemy.c:2703)
        if (actor->target && IsNode(actor->target))
        {
            actor->LookForEnemies(false);
            return;
        }
    }

    // modify target threshold
    if (actor->threshold)
    {
        // FIXME is the heretic (and hexen) special behavior necessary?
        if (game.mode < gm_heretic &&
            (!actor->target || actor->target->health <= 0 || (actor->target->flags & MF_CORPSE)))
        {
            actor->threshold = 0;
        }
        else
            actor->threshold--;
    }

    // vanilla Heretic and Hexen test gameskill == sk_nightmare here (a Raven demo header has no fast flag)
    const bool fast_chase = cv_fastmonsters.value || (game.mode >= gm_heretic && game.skill == sk_nightmare);
    if (fast_chase && (game.mode == gm_heretic || game.mode == gm_hexen))
    { // Monsters move faster in nightmare mode
        actor->tics -= actor->tics / 2;
        if (actor->tics < 3)
            actor->tics = 3;
    }

    // turn towards movement direction if not there yet
    // killough 9/7/98: keep facing towards the target if strafing or backing out
    if (actor->strafecount)
        A_FaceTarget(actor);
    else if (actor->movedir < 8)
    {
        actor->yaw &= (7 << 29);
        delta = actor->yaw - (actor->movedir << 29);

        if (delta > 0)
            actor->yaw -= ANG90 / 2;
        else if (delta < 0)
            actor->yaw += ANG90 / 2;
    }

    // do not mess with walking nodes (1x p_enemy.c:2765)
    if (!actor->target ||
        (!(actor->target->flags & MF_SHOOTABLE) && !IsNode(actor->target)))
    {
        // look for a new target (1x p_enemy.c:2814: MBF looks for monsters too)
        if (actor->LookForTargets(true))
            return; // got a new target

        actor->SetState(actor->info->spawnstate);
        actor->pres->SetAnim(presentation_t::Idle);
        return;
    }

    // do not attack twice in a row
    if (actor->eflags & MFE_JUSTATTACKED)
    {
        actor->eflags &= ~MFE_JUSTATTACKED;
        if (!fast_chase)
            actor->P_NewChaseDir();
        return;
    }

    // a node is not attackable (1x p_enemy.c:2841)
    if (IsNode(actor->target))
        goto nomissile;

    // check for melee attack
    if (actor->info->meleestate && actor->CheckMeleeRange())
    {
        if (actor->info->attacksound)
            S_StartAttackSound(actor, actor->info->attacksound);

        actor->SetState(actor->info->meleestate);
        actor->pres->SetAnim(presentation_t::Melee);

        // MBF: remember an attack, a missile-less friend keeps fighting (1x p_enemy.c:2860)
        if (P_MbfAI() && !actor->info->missilestate)
            actor->eflags |= MFE_JUSTHIT;

        return;
    }

    // check for missile attack
    if (actor->info->missilestate)
    {
        if (!fast_chase && actor->movecount)
            goto nomissile;

        if (!actor->CheckMissileRange())
            goto nomissile;

        actor->SetState(actor->info->missilestate);
        actor->pres->SetAnim(presentation_t::Shoot);
        actor->eflags |= MFE_JUSTATTACKED;
        return;
    }

nomissile:
    // possibly choose another target (1x p_enemy.c:2892)
    if (!actor->threshold)
    {
        const compat::State &cs = compat::Get();
        if (!P_MbfAI())
        {
            // Doom, Boom: 1x only reconsiders in multiplayer
            // (1x p_enemy.c:2901: not while walking nodes)
            if (game.multiplayer && actor->target && !IsNode(actor->target) &&
                !actor->mp->CheckSight(actor, actor->target))
            {
                if (actor->LookForEnemies(true))
                    return; // got a new target
            }
        }
        // MBF (1x p_enemy.c:2917-2960)
        else if (compat::HelpFriendEnabled(cs) && actor->HelpFriend())
            return; // help friends in need
        else if (actor->pursuecount > 0)
            actor->pursuecount--;
        else
        {
            actor->pursuecount = 100; // BASETHRESHOLD

            Actor *t = actor->target;
            const bool actor_friend = P_IsFriend(actor);
            if (compat::ReconsiderTarget(cs, game.multiplayer, t != NULL, t && t->health > 0,
                                         t && P_IsFriend(t) == actor_friend, actor_friend,
                                         monsterinfight::Infighting(monster_infight),
                                         t && actor->mp->CheckSight(actor, t)))
            {
                if (actor->LookForTargets(true))
                    return;
            }

            // A missile-less friend gives up pursuit and returns to the player
            // if no attacks have occurred recently.
            if (actor_friend && !actor->info->missilestate)
            {
                if (actor->eflags & MFE_JUSTHIT)
                    actor->eflags &= ~MFE_JUSTHIT;
                else if (actor->LookForEnemies(true))
                    return;
            }
        }
    }

    if (actor->strafecount)
        actor->strafecount--; // 1x p_enemy.c:2963

    // Patrolling nodes (1x p_enemy.c:2967)
    if (actor->target && IsNode(actor->target))
    {
        // Check if a player is near
        if (actor->LookForEnemies(false))
        {
            // We found one, let him know we saw him!
            S_StartScreamSound(actor, actor->info->seesound);
            return;
        }

        // Did we touch a node as target?
        DActor *node = actor->target->Inherits<DActor>();
        if (node &&
            nodepatrol::Reached(R_PointToDist2(actor->pos.x, actor->pos.y, node->pos.x, node->pos.y),
                                node->info->radius)) // 1x: R_PointToDist2, not the approximation
        {
            nodepatrol::Result r = nodepatrol::OnTouch(node->nodescript, node->nodewait,
                                                       node->nextnode != NULL);
            if (r.run_script >= 0)
                actor->mp->FS_RunScript(r.run_script, actor);
            if (r.wait)
                actor->reactiontime = r.wait;
            if (r.advance)
            {
                actor->target = node->nextnode;
                actor->targetnode = node->nextnode;
            }
            else
            {
                actor->target = NULL;
                actor->targetnode = NULL;
            }
            return;
        }
    }

    // chase towards player
    if (--actor->movecount < 0 || !actor->P_SmartMove())
        actor->P_NewChaseDir();

    // make active sound
    if (actor->info->activesound && P_Random() < 3)
    {
        if ((actor->type == MT_WIZARD || actor->type == MT_BISHOP) && P_Random() < 128)
            S_StartScreamSound(actor, actor->info->seesound);
        else if ((actor->flags2 & MF2_BOSS) || (actor->flags3 & MF3_FULLVOLSOUNDS))
            S_StartAmbSound(NULL, actor->info->activesound);
        else if (actor->type == MT_PIG)
            S_StartScreamSound(actor, SFX_PIG_ACTIVE1 + (P_Random() & 1));
        else
            S_StartScreamSound(actor, actor->info->activesound);
    }
}

//
// A_FaceTarget
//
void A_FaceTarget(DActor *actor)
{
    if (!actor->target)
        return;

    Actor *t = actor->target;

    actor->flags &= ~MF_AMBUSH;

    actor->yaw = R_PointToAngle2(actor->pos.x, actor->pos.y, t->pos.x, t->pos.y);

    if (t->flags & MF_SHADOW)
        actor->yaw += P_SignedRandom() << 21;
}

//
// A_Pain
//
void A_Pain(DActor *actor)
{
    if (actor->info->painsound)
        S_StartScreamSound(actor, actor->info->painsound);
}

static void P_DropItem(Actor *source, mobjtype_t type, int amount, int chance, bool onfloor = false)
{
    // a chance of 255 always succeeds; 1x draws no random number for the Doom drops
    // (p_inter.c:2447-2475)
    if (chance < 255 && P_Random() > chance)
        return;

    fixed_t z = source->pos.z;

    if (!onfloor)
        z += source->height >> 1;
    else if (VanillaDoomDemo())
        z = ONFLOORZ; // which is lower than the source if that stood half over an edge

    DActor *item = source->mp->SpawnDActor(source->pos.x, source->pos.y, z, type);

    // add a little bounce
    if (!onfloor)
    {
        if (game.mode >= gm_heretic)
        {
            // vanilla Raven: x, y, then z, one roll each pair
            item->vel.x = P_SubRandomUnits(8);
            item->vel.y = P_SubRandomUnits(8);
            item->vel.z = P_RandomUnits(-320, 10);
        }
        else
            item->vel = vec_t<fixed_t>(RandomS(), RandomS(), Random(5, 9));
    }

    item->flags |= MF_DROPPED;
    item->health = amount;
}

/// 1x P_KillMobj (p_inter.c:2447-2482): the Doom drops are spawned when the monster dies, at its
/// death position, not later when the corpse has slid on (A_NoBlocking).
void DropDoomItems(DActor *actor)
{
    // 1x p_inter.c:2447: no monster drops in Chex Quest
    if (D_IsChexQuest())
        return;

    // DEHEXTRA "Dropped item" (1x p_inter.c:2453): replaces the built-in Doom drops.
    if (actor->info->dropitem && game.mode < gm_heretic)
    {
        if (actor->info->dropitem > 0)
        {
            mobjtype_t item = mobjtype_t(actor->info->dropitem - 1);
            P_DropItem(actor, item, mobjinfo[item].spawnhealth / 2, 255, true);
        }
        return;
    }

    switch (actor->type)
    {
        case MT_WOLFSS:
        case MT_POSSESSED:
            P_DropItem(actor, MT_CLIP, mobjinfo[MT_CLIP].spawnhealth / 2, 255, true); // half a clip
            break;
        case MT_SHOTGUY:
            P_DropItem(actor, MT_SHOTGUN, mobjinfo[MT_SHOTGUN].spawnhealth / 2, 255, true);
            break;
        case MT_CHAINGUY:
            P_DropItem(actor, MT_CHAINGUN, mobjinfo[MT_CHAINGUN].spawnhealth / 2, 255, true);
            break;

        default:
            return;
    }
}

/// First A_Fall, the drop something.
void A_NoBlocking(DActor *actor)
{
    if (game.mode < gm_heretic)
    {
        A_Fall(actor);
        return; // Doom drops happen when the thing dies (DropDoomItems)
    }

    // Heretic and Hexen p_enemy.c A_NoBlocking: only the solid flag goes (the corpse already shrank in
    // P_KillMobj; A_Fall's health and radius changes are Doom's). Hexen's drop list is commented out.
    actor->flags &= ~MF_SOLID;
    if (game.mode == gm_hexen)
        return;

    // Check for monsters dropping things.
    // NOTE: hardcoded switch; ZDoom uses a drop_type/drop_chance pair in ActorInfo so DECORATE can
    // override drops without code changes. That approach should replace this switch eventually.
    switch (actor->type)
    {
            // Heretic
        case MT_MUMMY:
        case MT_MUMMYLEADER:
        case MT_MUMMYGHOST:
        case MT_MUMMYLEADERGHOST:
            P_DropItem(actor, MT_AMGWNDWIMPY, 3, 84);
            break;
        case MT_HKNIGHT:
        case MT_KNIGHTGHOST:
            P_DropItem(actor, MT_AMCBOWWIMPY, 5, 84);
            break;
        case MT_WIZARD:
            P_DropItem(actor, MT_AMBLSRWIMPY, 10, 84);
            P_DropItem(actor, MT_ARTITOMEOFPOWER, 0, 4);
            break;
        case MT_HHEAD:
            P_DropItem(actor, MT_AMBLSRWIMPY, 10, 84);
            P_DropItem(actor, MT_ARTIEGG, 0, 51);
            break;
        case MT_BEAST:
            P_DropItem(actor, MT_AMCBOWWIMPY, 10, 84);
            break;
        case MT_CLINK:
            P_DropItem(actor, MT_AMSKRDWIMPY, 20, 84);
            break;
        case MT_SNAKE:
            P_DropItem(actor, MT_AMPHRDWIMPY, 5, 84);
            break;
        case MT_MINOTAUR:
            P_DropItem(actor, MT_ARTISUPERHEAL, 0, 51);
            P_DropItem(actor, MT_AMPHRDWIMPY, 10, 84);
            break;

        default:
            return;
    }
}

/// A dying thing falls to the ground (monster deaths)
void A_Fall(DActor *actor)
{
    // actor is on ground, it can be walked over
    if (!cv_solidcorpse.value)
        actor->flags &= ~MF_SOLID;

    // So change this if corpse objects
    // are meant to be obstacles.
    if (game.demoversion < 131)
        return; // 1x p_enemy.c:4225: old versions did the rest in P_KillMobj
    actor->flags |= MF_DROPOFF;
    actor->height *= 0.25;
    actor->radius *= 0.9375; // TODO huh?
    // 1x p_enemy.c:4231: corpse health must be < 0 (too many health checks all over the place);
    // a corpse that is not gibbed yet keeps some of the damage
    if (actor->health >= 0)
        actor->health = -1;
    if (actor->health > -actor->info->spawnhealth)
        actor->health = (actor->health - actor->info->spawnhealth) / 2;

    if (cv_bodyqueue_monsters.value)
        actor->mp->QueueBody(actor);
}

//=========================================
//  DOOM ACTION ROUTINES
//=========================================

//
// A_PosAttack
//
void A_PosAttack(DActor *actor)
{
    if (!actor->target)
        return;

    A_FaceTarget(actor);
    angle_t angle = actor->yaw;
    float sine;
    actor->AimLineAttack(angle, MISSILERANGE, sine);
    S_StartAttackSound(actor, sfx_pistol);
    angle += P_SignedRandom() << 20;
    int damage = ((P_Random() % 5) + 1) * 3;
    PuffType = MT_PUFF;
    actor->LineAttack(angle, MISSILERANGE, sine, damage);
}

void A_SPosAttack(DActor *actor)
{
    if (!actor->target)
        return;

    S_StartAttackSound(actor, sfx_shotgn);
    A_FaceTarget(actor);
    angle_t bangle = actor->yaw;
    float sine;
    actor->AimLineAttack(bangle, MISSILERANGE, sine);

    PuffType = MT_PUFF;

    for (int i = 0; i < 3; i++)
    {
        angle_t angle = (P_SignedRandom() << 20) + bangle;
        int damage = ((P_Random() % 5) + 1) * 3;
        actor->LineAttack(angle, MISSILERANGE, sine, damage);
    }
}

void A_CPosAttack(DActor *actor)
{
    if (!actor->target)
        return;

    S_StartAttackSound(actor, sfx_shotgn);
    A_FaceTarget(actor);
    angle_t bangle = actor->yaw;
    float sine;
    actor->AimLineAttack(bangle, MISSILERANGE, sine);

    angle_t angle = (P_SignedRandom() << 20) + bangle;

    int damage = ((P_Random() % 5) + 1) * 3;
    PuffType = MT_PUFF;
    actor->LineAttack(angle, MISSILERANGE, sine, damage);
}

void A_CPosRefire(DActor *actor)
{
    // keep firing unless target got out of sight
    A_FaceTarget(actor);

    // MBF: stop firing if a friend has gotten in the way
    if ((actor->flags3 & MF3_FRIEND) && actor->HitFriend())
    {
        actor->SetState(actor->info->seestate);
        return;
    }

    if (P_Random() < 40)
        return;

    if (!actor->target || actor->target->health <= 0 || actor->target->flags & MF_CORPSE ||
        !actor->mp->CheckSight(actor, actor->target))
    {
        actor->SetState(actor->info->seestate);
    }
}

void A_SpidRefire(DActor *actor)
{
    // keep firing unless target got out of sight
    A_FaceTarget(actor);

    // MBF: stop firing if a friend has gotten in the way
    if ((actor->flags3 & MF3_FRIEND) && actor->HitFriend())
    {
        actor->SetState(actor->info->seestate);
        return;
    }

    if (P_Random() < 10)
        return;

    if (!actor->target || actor->target->health <= 0 || actor->target->flags & MF_CORPSE ||
        !actor->mp->CheckSight(actor, actor->target))
    {
        actor->SetState(actor->info->seestate);
    }
}

void A_BspiAttack(DActor *actor)
{
    if (!actor->target)
        return;

    A_FaceTarget(actor);

    // launch a missile
    actor->SpawnMissile(actor->target, MT_ARACHPLAZ);
}

//
// A_TroopAttack
//
void A_TroopAttack(DActor *actor)
{
    int damage;

    if (!actor->target)
        return;

    A_FaceTarget(actor);
    if (actor->CheckMeleeRange())
    {
        S_StartAttackSound(actor, sfx_claw);
        damage = (P_Random() % 8 + 1) * 3;
        actor->target->Damage(actor, actor, damage);
        return;
    }

    // launch a missile
    actor->SpawnMissile(actor->target, MT_TROOPSHOT);
}

void A_SargAttack(DActor *actor)
{
    int damage;

    if (!actor->target)
        return;

    A_FaceTarget(actor);
    if (actor->CheckMeleeRange())
    {
        damage = ((P_Random() % 10) + 1) * 4;
        actor->target->Damage(actor, actor, damage);
    }
}

void A_HeadAttack(DActor *actor)
{
    int damage;

    if (!actor->target)
        return;

    A_FaceTarget(actor);
    if (actor->CheckMeleeRange())
    {
        damage = (P_Random() % 6 + 1) * 10;
        actor->target->Damage(actor, actor, damage);
        return;
    }

    // launch a missile
    actor->SpawnMissile(actor->target, MT_HEADSHOT);
}

void A_CyberAttack(DActor *actor)
{
    if (!actor->target)
        return;

    A_FaceTarget(actor);
    actor->SpawnMissile(actor->target, MT_ROCKET);
}

void A_BruisAttack(DActor *actor)
{
    int damage;

    if (!actor->target)
        return;

    if (actor->CheckMeleeRange())
    {
        S_StartAttackSound(actor, sfx_claw);
        damage = (P_Random() % 8 + 1) * 10;
        actor->target->Damage(actor, actor, damage);
        return;
    }

    // launch a missile
    actor->SpawnMissile(actor->target, MT_BRUISERSHOT);
}

//
// A_SkelMissile
//
void A_SkelMissile(DActor *actor)
{
    DActor *mo;

    if (!actor->target)
        return;

    A_FaceTarget(actor);
    actor->pos.z += 16; // so missile spawns higher
    mo = actor->SpawnMissile(actor->target, MT_TRACER);
    actor->pos.z -= 16; // back to normal

    if (mo)
    {
        mo->pos.x += mo->vel.x;
        mo->pos.y += mo->vel.y;
        mo->target = actor->target;
    }
}

// guide a guiding missile
void A_Tracer(DActor *actor)
{
    Map *m = actor->mp;

    if (m->maptic % 4)
        return;

    // spawn a puff of smoke behind the rocket
    m->SpawnPuff(actor->pos, MT_PUFF, false);

    DActor *th = m->SpawnDActor(
        actor->pos.x - actor->vel.x, actor->pos.y - actor->vel.y, actor->pos.z, MT_SMOKE);

    th->vel.z = 1;
    th->tics -= P_Random() & 3;
    if (th->tics < 1)
        th->tics = 1;

    // adjust direction
    Actor *dest = actor->target;

    if (!dest || dest->health <= 0)
        return;

    // change angle
    const int TRACEANGLE = 0xc000000;
    angle_t exact = R_PointToAngle2(actor->pos.x, actor->pos.y, dest->pos.x, dest->pos.y);

    if (exact != actor->yaw)
    {
        if (exact - actor->yaw > ANG180)
        {
            actor->yaw -= TRACEANGLE;
            if (exact - actor->yaw < ANG180)
                actor->yaw = exact;
        }
        else
        {
            actor->yaw += TRACEANGLE;
            if (exact - actor->yaw > ANG180)
                actor->yaw = exact;
        }
    }

    exact = actor->yaw >> ANGLETOFINESHIFT;
    actor->vel.x = actor->info->speed * finecosine[exact];
    actor->vel.y = actor->info->speed * finesine[exact];

    // change slope
    int dist = (P_XYdist(dest->pos, actor->pos) / actor->info->speed).floor();

    if (dist < 1)
        dist = 1;
    fixed_t slope = (dest->pos.z + 40 - actor->pos.z) / dist;

    if (slope < actor->vel.z)
        actor->vel.z -= 0.125f;
    else
        actor->vel.z += 0.125f;
}

void A_SkelWhoosh(DActor *actor)
{
    if (!actor->target)
        return;

    A_FaceTarget(actor);
    S_StartAttackSound(actor, sfx_skeswg);
}

void A_SkelFist(DActor *actor)
{
    if (!actor->target)
        return;

    A_FaceTarget(actor);

    if (actor->CheckMeleeRange())
    {
        int damage = ((P_Random() % 10) + 1) * 6;
        S_StartAttackSound(actor, sfx_skepch);
        actor->target->Damage(actor, actor, damage);
    }
}

//
// PIT_VileCheck
// Detect a corpse that could be raised.
//
static DActor *corpsehit, *vileobj;
static fixed_t viletryx, viletryy;
static fixed_t vile_radius, vile_height; ///< reach of the raiser (1x vilecheck_actor_info)

bool PIT_VileCheck(Actor *th)
{
    if (!(th->flags & MF_CORPSE))
        return true; // not a monster

    DActor *thing = th->Inherits<DActor>();

    if (!thing)
        return true;

    if (thing->tics != -1)
        return true; // not lying still yet

    if (!thing->info->raisestate)
        return true; // monster doesn't have a raise state

    fixed_t maxdist = thing->info->radius + vile_radius;

    if (abs(thing->pos.x - viletryx) > maxdist || abs(thing->pos.y - viletryy) > maxdist)
        return true; // not actually touching

    // 1x: prevent a raise of a corpse on another 3d floor; only the raiser's reach counts
    if (thing->pos.z > vileobj->pos.z + vile_height || thing->pos.z < vileobj->pos.z - 20)
        return true;

    corpsehit = thing;
    corpsehit->vel.x = corpsehit->vel.y = 0;

    bool check;
    if (compat::Get().vile_revive_bug)
    {
        // the original code, corpse heights are not this simple
        corpsehit->height <<= 2;
        check = corpsehit->TestLocation();
        corpsehit->height >>= 2;
    }
    else
    {
        // 1x: test with the revived sizes, so monsters do not get stuck together
        fixed_t h = corpsehit->height, r = corpsehit->radius;
        int fl = corpsehit->flags;
        corpsehit->height = corpsehit->info->height;
        corpsehit->radius = corpsehit->info->radius;
        corpsehit->flags |= MF_SOLID; // revived it would be solid
        check = corpsehit->TestLocation();
        corpsehit->height = h;
        corpsehit->radius = r;
        corpsehit->flags = fl;
    }

    if (!check)
        return true; // doesn't fit here

    return false; // got one, so stop checking
}

/// 1x P_HealCorpse (p_enemy.c:3571), shared by A_VileChase and A_HealChase.
/// \p healer_radius/height: reach of the raiser. Returns true when a corpse was raised.
static bool P_HealCorpse(DActor *actor, fixed_t healer_radius, fixed_t healer_height,
                         const state_t *healstate, int healsound)
{
    Map *m = actor->mp;

    if (actor->movedir == DI_NODIR)
        return false;

    // check for corpses to raise
    viletryx = actor->pos.x + actor->info->speed * xspeed[actor->movedir];
    viletryy = actor->pos.y + actor->info->speed * yspeed[actor->movedir];

    vileobj = actor;
    vile_radius = healer_radius;
    vile_height = healer_height;
    // Call PIT_VileCheck to check whether object is a corpse that can be raised.
    if (m->blockmap->IterateThingsRadius(viletryx, viletryy, MAXRADIUS * 2, PIT_VileCheck))
        return false;

    // got one!
    Actor *temp = actor->target;
    actor->target = corpsehit;
    A_FaceTarget(actor);
    actor->target = temp;

    actor->SetState(healstate);
    S_StartSound(corpsehit, healsound);
    const ActorInfo *info = corpsehit->info;

    corpsehit->SetState(info->raisestate);
    corpsehit->pres->SetAnim(presentation_t::Raise);

    corpsehit->height = info->height;
    corpsehit->radius = info->radius;

    corpsehit->flags = info->flags;
    if (P_MbfAI())
    {
        // friendliness is transferred from the vile to the raised corpse (1x)
        corpsehit->flags3 = (corpsehit->flags3 & ~MF3_FRIEND) | (actor->flags3 & MF3_FRIEND);
        corpsehit->eflags &= ~MFE_JUSTHIT;
    }
    corpsehit->health = info->spawnhealth;
    corpsehit->target = NULL;
    corpsehit->lastenemy = NULL; // 1x p_enemy.c:3476
    m->ClassUpdate(corpsehit); // 1x p_enemy.c:3479: back into its class list
    return true;
}

//
// A_VileChase
// Check for ressurecting a body
//
void A_VileChase(DActor *actor)
{
    if (!P_HealCorpse(actor, fixed_t(mobjinfo[MT_VILE].radius), fixed_t(mobjinfo[MT_VILE].height),
                      &states[S_VILE_HEAL1], sfx_gib))
        A_Chase(actor); // Return to normal attack.
}

//
// A_VileStart
//
void A_VileStart(DActor *actor)
{
    S_StartAttackSound(actor, sfx_vilatk);
}

//
// A_Fire
// Keep fire in front of player unless out of sight
//
void A_Fire(DActor *actor);

void A_StartFire(DActor *actor)
{
    S_StartSound(actor, sfx_flamst);
    A_Fire(actor);
}

void A_FireCrackle(DActor *actor)
{
    S_StartSound(actor, sfx_flame);
    A_Fire(actor);
}

void A_Fire(DActor *actor)
{
    unsigned an;

    Actor *dest = actor->target;
    if (!dest)
        return;

    // don't move it if the vile lost sight
    if (!actor->mp->CheckSight(actor->owner, dest))
        return;

    an = dest->yaw >> ANGLETOFINESHIFT;

    actor->UnsetPosition();
    actor->pos = dest->pos + vec_t<fixed_t>(24 * finecosine[an], 24 * finesine[an], 0);
    actor->SetPosition();
}

//
// A_VileTarget
// Spawn the hellfire
//
void A_VileTarget(DActor *actor)
{
    if (!actor->target)
        return;

    A_FaceTarget(actor);

    DActor *fire = actor->mp->SpawnDActor(actor->target->pos, MT_FIRE); // was x,x,z
    actor->owner = fire; // NOTE: owner repurposed to track the Arch-Vile's fire actor.
                         // ZDoom uses a separate 'tracer' pointer for secondary targets; adding
                         // that to Actor would require save/load/net changes.
    fire->owner = actor;
    fire->target = actor->target;
    A_Fire(fire);
}

//
// A_VileAttack
//
void A_VileAttack(DActor *actor)
{
    int an;

    if (!actor->target)
        return;

    A_FaceTarget(actor);

    if (!actor->mp->CheckSight(actor, actor->target))
        return;

    S_StartSound(actor, sfx_barexp);
    actor->target->Damage(actor, actor, 20);
    actor->target->vel.z = 1000 / actor->target->mass;

    an = actor->yaw >> ANGLETOFINESHIFT;

    Actor *fire = actor->owner; // NOTE: owner holds the fire actor (see A_VileChase)

    if (!fire)
        return;

    // move the fire between the vile and the player
    fire->pos.x = actor->target->pos.x - 24 * finecosine[an];
    fire->pos.y = actor->target->pos.y - 24 * finesine[an];
    fire->RadiusAttack(actor, 70);
}

//
// Mancubus attack,
// firing three missiles (bruisers)
// in three different directions?
// Doesn't look like it.
//
#define FATSPREAD (ANG90 / 8)

void A_FatRaise(DActor *actor)
{
    A_FaceTarget(actor);
    S_StartAttackSound(actor, sfx_manatk);
}

void A_FatAttack1(DActor *actor)
{
    DActor *mo;
    int an;

    A_FaceTarget(actor);
    // Change direction  to ...
    actor->yaw += FATSPREAD;
    actor->SpawnMissile(actor->target, MT_FATSHOT);

    mo = actor->SpawnMissile(actor->target, MT_FATSHOT);
    if (mo)
    {
        mo->yaw += FATSPREAD;
        an = mo->yaw >> ANGLETOFINESHIFT;
        mo->vel.x = mo->info->speed * finecosine[an];
        mo->vel.y = mo->info->speed * finesine[an];
    }
}

void A_FatAttack2(DActor *actor)
{
    DActor *mo;
    int an;

    A_FaceTarget(actor);
    // Now here choose opposite deviation.
    actor->yaw -= FATSPREAD;
    actor->SpawnMissile(actor->target, MT_FATSHOT);

    mo = actor->SpawnMissile(actor->target, MT_FATSHOT);
    if (mo)
    {
        mo->yaw -= FATSPREAD * 2;
        an = mo->yaw >> ANGLETOFINESHIFT;
        mo->vel.x = mo->info->speed * finecosine[an];
        mo->vel.y = mo->info->speed * finesine[an];
    }
}

void A_FatAttack3(DActor *actor)
{
    DActor *mo;
    int an;

    A_FaceTarget(actor);

    mo = actor->SpawnMissile(actor->target, MT_FATSHOT);
    if (mo)
    {
        mo->yaw -= FATSPREAD / 2;
        an = mo->yaw >> ANGLETOFINESHIFT;
        mo->vel.x = mo->info->speed * finecosine[an];
        mo->vel.y = mo->info->speed * finesine[an];
    }

    mo = actor->SpawnMissile(actor->target, MT_FATSHOT);
    if (mo)
    {
        mo->yaw += FATSPREAD / 2;
        an = mo->yaw >> ANGLETOFINESHIFT;
        mo->vel.x = mo->info->speed * finecosine[an];
        mo->vel.y = mo->info->speed * finesine[an];
    }
}

//
// SkullAttack
// Fly at the player like a missile.
//
#define SKULLSPEED (20)

void A_SkullAttack(DActor *actor)
{
    if (!actor->target)
        return;

    // 1x p_enemy.c:3567: a lost soul does not charge a target that already died.
    if (actor->target->health <= 0)
    {
        actor->target = NULL;
        return;
    }

    Actor *dest = actor->target;
    actor->eflags |= MFE_SKULLFLY;
    S_StartScreamSound(actor, actor->info->attacksound);
    A_FaceTarget(actor);
    angle_t an = actor->yaw >> ANGLETOFINESHIFT;
    actor->vel.x = SKULLSPEED * finecosine[an];
    actor->vel.y = SKULLSPEED * finesine[an];
    int dist = (P_XYdist(dest->pos, actor->pos) / SKULLSPEED).floor();

    if (dist < 1)
        dist = 1;
    actor->vel.z = (dest->Center() - actor->pos.z) / dist;
}

//
// A_PainShootSkull
// Spawn a lost soul and launch it at the target
//
void A_PainShootSkull(DActor *actor, angle_t angle)
{
    fixed_t x;
    fixed_t y;
    fixed_t z;

    DActor *newmobj;
    angle_t an;

    /*  --------------- SKULL LIMITE CODE -----------------
        int         count;
        thinker_t*  currentthinker;

        // count total number of skull currently on the level
        count = 0;

        currentthinker = thinkercap.next;
        while (currentthinker != &thinkercap)
        {
        if (   (currentthinker->function.acp1 == (actionf_p1)P_MobjThinker)
        && ((Actor *)currentthinker)->type == MT_SKULL)
        count++;
        currentthinker = currentthinker->next;
        }

        // if there are allready 20 skulls on the level,
        // don't spit another one
        if (count > 20)
        return;
        ---------------------------------------------------
    */

    // okay, there's place for another one
    an = angle >> ANGLETOFINESHIFT;

    fixed_t prestep = 4 + 3 * (actor->info->radius + mobjinfo[MT_SKULL].radius) / 2;

    x = actor->pos.x + prestep * finecosine[an];
    y = actor->pos.y + prestep * finesine[an];
    z = actor->pos.z + 8;

    newmobj = actor->mp->SpawnDActor(x, y, z, MT_SKULL);

    // MBF: pain elementals shoot lost souls with the same friendliness
    newmobj->flags3 = (newmobj->flags3 & ~MF3_FRIEND) | (actor->flags3 & MF3_FRIEND);
    actor->mp->ClassUpdate(newmobj); // 1x p_enemy.c:4079

    // Check for movements.
    if (!newmobj->TryMove(newmobj->pos.x, newmobj->pos.y, false).first)
    {
        // kill it immediately
        newmobj->Damage(actor, actor, 10000);
        return;
    }

    newmobj->target = actor->target;
    A_SkullAttack(newmobj);
}

//
// A_PainAttack
// Spawn a lost soul and launch it at the target
//
void A_PainAttack(DActor *actor)
{
    if (!actor->target)
        return;

    A_FaceTarget(actor);
    A_PainShootSkull(actor, actor->yaw);
}

void A_PainDie(DActor *actor)
{
    A_Fall(actor);
    A_PainShootSkull(actor, actor->yaw + ANG90);
    A_PainShootSkull(actor, actor->yaw + ANG180);
    A_PainShootSkull(actor, actor->yaw + ANG270);
}

void A_Scream(DActor *actor)
{
    int sound;

    switch (actor->info->deathsound)
    {
        case 0:
            return;

        case sfx_podth1:
        case sfx_podth2:
        case sfx_podth3:
            sound = sfx_podth1 + P_Random() % 3;
            break;

        case sfx_bgdth1:
        case sfx_bgdth2:
            sound = sfx_bgdth1 + P_Random() % 2;
            break;

        default:
            sound = actor->info->deathsound;
            break;
    }

    // Check for bosses.
    if ((actor->flags2 & MF2_BOSS) || (actor->flags3 & MF3_FULLVOLSOUNDS))
        S_StartAmbSound(NULL, sound); // full volume
    else
        S_StartScreamSound(actor, sound);
}

void A_XScream(DActor *actor)
{
    S_StartScreamSound(actor, sfx_gib);
}

//
// A_Explode
//
void A_Explode(DActor *actor)
{

    int damage = 128;
    int dtype = dt_normal;
    int distance = 128;
    bool damageSelf = !actor->info->donthurtshooter;

    switch (actor->type)
    {
        case MT_SOR2FX1: // D'Sparil missile
            damage = 80 + (P_Random() & 31);
            break;
        case MT_FIREBOMB: // Time Bombs
            actor->pos.z += 32;
            actor->flags &= ~MF_SHADOW;
            break;
        case MT_MNTRFX2: // Minotaur floor fire
            damage = 24;
            break;
        case MT_BISHOP: // Bishop radius death
            damage = 25 + (P_Random() & 15);
            break;
        case MT_HAMMER_MISSILE: // Fighter Hammer
            damage = 128;
            damageSelf = false;
            break;
        case MT_FSWORD_MISSILE: // Fighter Runesword
            damage = 64;
            damageSelf = false;
            break;
        case MT_CIRCLEFLAME: // Cleric Flame secondary flames
            damage = 20;
            damageSelf = false;
            break;
        case MT_SORCBALL1: // Sorcerer balls
        case MT_SORCBALL2:
        case MT_SORCBALL3:
            distance = 255;
            damage = 255;
            actor->args[0] = 1; // don't play bounce
            break;
        case MT_SORCFX1: // Sorcerer spell 1
            damage = 30;
            break;
        case MT_SORCFX4: // Sorcerer spell 4
            damage = 20;
            break;
        case MT_TREEDESTRUCTIBLE:
            damage = 10;
            break;
        case MT_DRAGON_FX2:
            damage = 80;
            damageSelf = false;
            break;
        case MT_MSTAFF_FX:
            damage = 64;
            distance = 192;
            damageSelf = false;
            break;
        case MT_MSTAFF_FX2:
            damage = 80;
            distance = 192;
            damageSelf = false;
            break;
        case MT_POISONCLOUD:
            damage = 4;
            dtype = dt_poison;
            distance = 40;
            break;
        case MT_ZXMAS_TREE:
        case MT_ZSHRUB2:
            damage = 30;
            distance = 64;
            break;
        default:
            break;
    }

    actor->RadiusAttack(actor->owner, damage, distance, dtype, damageSelf);

    // vanilla Heretic A_Explode calls P_HitFloor whatever the height
    if ((game.mode == gm_heretic || actor->pos.z <= actor->floorz + distance) && actor->type != MT_POISONCLOUD)
        actor->HitFloor();
}

//
// A_BossDeath
// Possibly trigger special effects
// if on first boss level
//
void A_BossDeath(DActor *mo)
{
    mo->mp->BossDeath(mo);
}

//
// A_KeenDie
// DOOM II special, map 32.
// Uses special tag 666.
//
void A_KeenDie(DActor *mo)
{
    A_Fall(mo);

    mo->mp->BossDeath(mo, true); // 1x p_enemy.c:6275: always the Keen rules
}

void A_Hoof(DActor *mo)
{
    S_StartSound(mo, sfx_hoof);
    A_Chase(mo);
}

void A_Metal(DActor *mo)
{
    S_StartSound(mo, sfx_metal);
    A_Chase(mo);
}

void A_BabyMetal(DActor *mo)
{
    S_StartSound(mo, sfx_bspwlk);
    A_Chase(mo);
}

void A_BrainAwake(DActor *mo)
{
    S_StartAmbSound(NULL, sfx_bossit);
}

void A_BrainPain(DActor *mo)
{
    S_StartAmbSound(NULL, sfx_bospn);
}

void A_BrainScream(DActor *mo)
{
    fixed_t y = mo->pos.y - 320;
    for (fixed_t x = mo->pos.x - 196; x < mo->pos.x + 320; x += 8)
    {
        DActor *th = mo->mp->SpawnDActor(x, y, Random(128, 640), MT_ROCKET);
        th->vel.z = Random(0, 2);

        th->SetState(S_BRAINEXPLODE1);

        th->tics -= P_Random() & 7;
        if (th->tics < 1)
            th->tics = 1;
    }

    S_StartAmbSound(NULL, sfx_bosdth);
}

void A_BrainExplode(DActor *mo)
{
    DActor *th =
        mo->mp->SpawnDActor(mo->pos.x + 8 * RandomS(), mo->pos.y, Random(128, 640), MT_ROCKET);
    th->vel.z = Random(0, 2);

    th->SetState(S_BRAINEXPLODE1);

    th->tics -= P_Random() & 7;
    if (th->tics < 1)
        th->tics = 1;
}

void A_BrainDie(DActor *mo)
{
    mo->mp->BossDeath(mo);
}

void A_BrainSpit(DActor *mo)
{
    Map *m = mo->mp;

    static int easy = 0;

    easy ^= 1;
    if (game.skill <= sk_easy && (!easy))
        return;

    int n = m->braintargets.size();
    if (n > 0)
    {
        // shoot a cube at current target
        Actor *targ = m->braintargets[m->braintargeton]->mobj;
        m->braintargeton = (m->braintargeton + 1) % n;

        // spawn brain missile
        DActor *newmobj = mo->SpawnMissile(targ, MT_SPAWNSHOT);
        if (newmobj)
        {
            newmobj->target = targ;
            newmobj->reactiontime =
                ((targ->pos.y - mo->pos.y) / newmobj->vel.y).floor() / newmobj->state->tics;

            // 1x p_enemy.c:6497, killough 7/18/98: brain friendliness is transferred
            newmobj->flags3 = (newmobj->flags3 & ~MF3_FRIEND) | (mo->flags3 & MF3_FRIEND);
            m->ClassUpdate(newmobj);
        }

        S_StartAmbSound(NULL, sfx_bospit);
    }
}

void A_SpawnFly(DActor *mo);

// travelling cube sound
void A_SpawnSound(DActor *mo)
{
    S_StartSound(mo, sfx_boscub);
    A_SpawnFly(mo);
}

void A_SpawnFly(DActor *mo)
{
    mobjtype_t type;

    if (--mo->reactiontime)
        return; // still flying

    Actor *targ = mo->target;

    // First spawn teleport fog.
    DActor *fog = mo->mp->SpawnDActor(targ->pos, MT_SPAWNFIRE);
    S_StartSound(fog, sfx_teleport);

    // Randomly select monster to spawn.
    int r = P_Random();

    // Probability distribution (kind of :),
    // decreasing likelihood.
    if (r < 50)
        type = MT_TROOP;
    else if (r < 90)
        type = MT_SERGEANT;
    else if (r < 120)
        type = MT_SHADOWS;
    else if (r < 130)
        type = MT_PAIN;
    else if (r < 160)
        type = MT_HEAD;
    else if (r < 162)
        type = MT_VILE;
    else if (r < 172)
        type = MT_UNDEAD;
    else if (r < 192)
        type = MT_BABY;
    else if (r < 222)
        type = MT_FATSO;
    else if (r < 246)
        type = MT_KNIGHT;
    else
        type = MT_BRUISER;

    DActor *newmobj = mo->mp->SpawnDActor(targ->pos, type);

    // 1x p_enemy.c:6571, killough 7/18/98: brain friendliness is transferred
    newmobj->flags3 = (newmobj->flags3 & ~MF3_FRIEND) | (mo->flags3 & MF3_FRIEND);
    mo->mp->ClassUpdate(newmobj);

    if (newmobj->LookForTargets(true))
    {
        newmobj->SetState(newmobj->info->seestate);
        newmobj->pres->SetAnim(presentation_t::Run);
    }

    // telefrag anything in this spot
    newmobj->flags2 |= MF2_TELESTOMP;
    newmobj->TeleportMove(newmobj->pos);
    newmobj->flags2 &= ~MF2_TELESTOMP;

    // remove self (i.e., cube).
    mo->Remove();
}

void A_PlayerScream(DActor *actor)
{
    // Default death sound.
    int sound = 0, i = 0;

    // Handle the different player death screams
    /*
    if (actor->vel.z <= -39)
      sound = SFX_PLAYER_FALLING_SPLAT; // TODO Falling splat
    */

    if (actor->type == MT_PLAYER_FIGHTER || actor->type == MT_PLAYER_CLERIC ||
        actor->type == MT_PLAYER_MAGE)
    {
        if (actor->health > -50)
            i = 0;
        else if (actor->health > -100)
            i = 1; // Crazy death sound
        else
            i = 2 + P_Random() % 3; // Three different extreme deaths
    }

    switch (actor->type)
    {
        case MT_PLAYER:
            if (actor->health > -50)
                sound = sfx_pldeth;
            else
                sound = sfx_pdiehi;
            break;
        case MT_PLAYER_FIGHTER:
            sound = SFX_PLAYER_FIGHTER_NORMAL_DEATH + i;
            break;
        case MT_PLAYER_CLERIC:
            sound = SFX_PLAYER_CLERIC_NORMAL_DEATH + i;
            break;
        case MT_PLAYER_MAGE:
            sound = SFX_PLAYER_MAGE_NORMAL_DEATH + i;
            break;
        default:
            sound = actor->info->deathsound;
    }

    S_StartScreamSound(actor, sound);
}


//==========================================================================
//  MBF action functions (1x p_enemy.c:6631-6830, A_KeepChasing at 2632).
//  Their parameters are the "Unknown 1/2" fields of the state that called them.
//==========================================================================

void ConvertLineDef(line_t *ld); // p_setup.cpp

/// A_Die: kill the object.
void A_Die(DActor *actor)
{
    actor->Damage(NULL, NULL, actor->health);
}

/// A_Detonate: radius attack with the thing's damage value as both damage and radius.
void A_Detonate(DActor *actor)
{
    int damage = actor->info->damage & 0xFFFF;
    actor->RadiusAttack(actor->target, damage, damage, dt_normal, true);
}

/// A_Mushroom: explosion followed by a ring of falling fatshots.
void A_Mushroom(DActor *actor)
{
    int n = actor->info->damage & 0xFFFF;
    int m1, m2;
    compat::MushroomParams(actor->state->parm1, actor->state->parm2, m1, m2);
    fixed_t scale(m2, true);

    A_Explode(actor); // first make the normal explosion

    for (int i = -n; i <= n; i += 8)
        for (int j = -n; j <= n; j += 8)
        {
            // aim in many directions from the source, up fairly high
            vec_t<fixed_t> target = actor->pos;
            target.x += fixed_t(i);
            target.y += fixed_t(j);
            target.z += fixed_t(compat::MushroomAimZ(i, j, m1), true);

            DActor *mo =
                actor->SpawnMissileToPoint(target, (actor->flags & MF_SHADOW) != 0, MT_FATSHOT);
            if (!mo)
                continue; // 1x would dereference NULL when the shot explodes at once

            mo->vel.x = mo->vel.x * scale;
            mo->vel.y = mo->vel.y * scale; // slow down a bit
            mo->vel.z = mo->vel.z * scale;
            mo->flags &= ~MF_NOGRAVITY; // make the debris fall under gravity
        }
}

/// A_Spawn: spawn thing parm1 (DeHackEd number) parm2 units above this one.
void A_Spawn(DActor *actor)
{
    if (!actor->state->parm1)
        return;

    int type = DEH_ThingToType(actor->state->parm1);
    // 1x: "CPhipps - no friendlyness (yet)", the new thing does not copy the FRIEND flag
    actor->mp->SpawnDActor(actor->pos.x, actor->pos.y, actor->pos.z + fixed_t(actor->state->parm2),
                           mobjtype_t(type));
}

/// A_Turn: turn by parm1 degrees.
void A_Turn(DActor *actor)
{
    actor->yaw += compat::DegreesToAngle(actor->state->parm1);
}

/// A_Face: face the absolute direction parm1 degrees.
void A_Face(DActor *actor)
{
    actor->yaw = compat::DegreesToAngle(actor->state->parm1);
}

/// A_Scratch: melee attack of parm1 damage, parm2 is the sound.
void A_Scratch(DActor *actor)
{
    if (!actor->target)
        return;

    A_FaceTarget(actor);
    if (!compat::ScratchHits(true, actor->CheckMeleeRange()))
        return;

    if (actor->state->parm2)
        S_StartSound(actor, DEH_SoundToSfx(actor->state->parm2));

    actor->target->Damage(actor, actor, actor->state->parm1);
}

/// A_PlaySound: sound parm1, attached to the object unless parm2 is non-zero.
void A_PlaySound(DActor *actor)
{
    int sfx = DEH_SoundToSfx(actor->state->parm1);
    if (compat::PlaySoundIsGlobal(actor->state->parm2))
        S_StartLocalAmbSound(sfx);
    else
        S_StartSound(actor, sfx);
}

/// A_RandomJump: jump to frame parm1 with a probability of parm2/256.
void A_RandomJump(DActor *actor)
{
    const state_t *st = DEH_FrameToState(actor->state->parm1);
    if (st == &states[S_NULL])
        return; // as in Eternity, test the state first, then roll

    if (compat::RandomJumpTaken(P_Random(), actor->state->parm2))
        actor->SetState(st);
}

/// A_LineEffect: trigger a linedef of type parm1 with tag parm2 on behalf of the actor.
void A_LineEffect(DActor *actor)
{
    // 1x makes the fake line static since it may be referred to after the call returns
    static line_t fake;

    if (!actor->state->parm1)
        return;

    fake = actor->mp->lines[0];
    fake.special = actor->state->parm1;
    ConvertLineDef(&fake); // Doom/Boom type -> our Hexen-style linedef
    fake.tag = short(actor->state->parm2);

    // 1x tries the line as a switch first, then as a walkover
    int act = GET_SPAC(fake.flags);
    if (act == SPAC_USE || act == SPAC_PASSUSE || act == SPAC_CROSS || act == SPAC_MCROSS)
        actor->mp->ActivateLine(&fake, actor, 0, act, true); // 1x: with a fake living player

    // feedback so that one-shot lines are used up
    if (!fake.special)
        const_cast<state_t *>(actor->state)->parm1 = 0;
}

/// A_KeepChasing: keep moving while attacking (Eternity/MBF).
void A_KeepChasing(DActor *actor)
{
    if (compat::KeepChasingMoves(actor->movecount))
    {
        actor->movecount--;
        if (actor->strafecount)
            actor->strafecount--;
        actor->P_SmartMove();
    }
}


//==========================================================================
//  MBF21 monster attack actions (1x p_enemy.c:6916-7060, after DSDA-Doom).
//  Arguments are the "Args1-8" of the calling state; unset ones take 1x's defaults.
//==========================================================================

static inline bool StateArgSet(const state_t *st, int i)
{
    return (st->args_set >> i) & 1;
}

/// A_MonsterProjectile: fire a missile with adjustable angle, pitch and spawn offsets.
///   args[0] thing type (DeHackEd number), [1] angle, [2] pitch (fixed degrees),
///   [3] x/y spawn offset, [4] z spawn offset.
void A_MonsterProjectile(DActor *actor)
{
    if (!compat::Get().mbf21_action || !actor->state)
        return;

    if (!actor->target)
        return;

    const state_t *st = actor->state;
    if (st->args[0] <= 0)
        return; // no type

    mobjtype_t type = mobjtype_t(DEH_ThingToType(st->args[0]));

    A_FaceTarget(actor);
    DActor *mo = actor->SpawnMissile(actor->target, type);
    if (!mo)
        return;

    // adjust angle
    mo->yaw += compat::ProjectileAngle(st->args[1]);
    fixed_t speed = mo->info->speed;
    mo->vel.x = speed * Cos(mo->yaw);
    mo->vel.y = speed * Sin(mo->yaw);

    // adjust pitch, approximated using the finetangent table like autoaim
    mo->vel.z += speed * fixed_t(compat::FixedDegreesToSlope(st->args[2]), true);

    // adjust the position to not be exactly on the monster
    angle_t pan = actor->yaw - ANG90;
    fixed_t ofs_xy(st->args[3], true);
    mo->pos.x += ofs_xy * Cos(pan);
    mo->pos.y += ofs_xy * Sin(pan);
    mo->pos.z += fixed_t(st->args[4], true);

    // set the tracer, so it can be used to fire seeker missiles at will
    mo->tracer = actor->target;
}

/// A_MonsterBulletAttack: hitscan volley.
///   args[0] horizontal spread, [1] vertical spread (fixed degrees), [2] bullets (default 1),
///   [3] damage base (default 3), [4] damage modulus (default 5).
void A_MonsterBulletAttack(DActor *actor)
{
    if (!compat::Get().mbf21_action || !actor->state)
        return;

    if (!actor->target)
        return;

    const state_t *st = actor->state;
    int hspread = st->args[0];
    int vspread = st->args[1];
    int numbullets = compat::ArgOrDefault(StateArgSet(st, 2), st->args[2], 1);
    int damagebase = compat::ArgOrDefault(StateArgSet(st, 3), st->args[3], 3);
    int damagemod = compat::ArgOrDefault(StateArgSet(st, 4), st->args[4], 5);

    A_FaceTarget(actor);
    S_StartAttackSound(actor, actor->info->attacksound);

    float sine;
    actor->AimLineAttack(actor->yaw, MISSILERANGE, sine);
    // 2x aims with the sine of the pitch, MBF21 adds slopes
    float aimslope = sine / sqrtf(1.0f - sine * sine);

    for (int i = 0; i < numbullets; i++)
    {
        int damage = compat::MonsterAttackDamage(damagebase, damagemod, P_Random());
        angle_t angle = actor->yaw + compat::HitscanSpreadAngle(hspread, P_SignedRandom());
        float slope =
            aimslope +
            compat::AngleToSlope(compat::HitscanSpreadAngle(vspread, P_SignedRandom())) / 65536.0f;
        PuffType = MT_PUFF;
        actor->LineAttack(angle, MISSILERANGE, slope / sqrtf(1.0f + slope * slope), damage);
    }
}

/// A_MonsterMeleeAttack: melee hit.
///   args[0] damage base (default 3), [1] modulus (default 8), [2] hit sound, [3] range.
void A_MonsterMeleeAttack(DActor *actor)
{
    if (!compat::Get().mbf21_action || !actor->state)
        return;

    if (!actor->target)
        return;

    const state_t *st = actor->state;
    int damagebase = compat::ArgOrDefault(StateArgSet(st, 0), st->args[0], 3);
    int damagemod = compat::ArgOrDefault(StateArgSet(st, 1), st->args[1], 8);
    int hitsound = st->args[2];

    // specified range (or the monster's own), with the target radius applied
    fixed_t range = st->args[3] ? fixed_t(st->args[3], true) : actor->MeleeRange();
    range += actor->target->radius - 20;

    A_FaceTarget(actor);
    if (!actor->CheckMeleeRangeAt(range))
        return;

    if (hitsound)
        S_StartSound(actor, DEH_SoundToSfx(hitsound));

    int damage = compat::MonsterAttackDamage(damagebase, damagemod, P_Random());
    actor->target->Damage(actor, actor, damage);
}


//==========================================================================
//  MBF21 jump actions (1x p_enemy.c:7183-7350).  args[0] is the DeHackEd frame to jump to.
//==========================================================================

/// The jump actions need their arguments; 1x ignores a state that has none at all.
static inline bool HasJumpArgs(const state_t *st)
{
    return st->args_set != 0;
}

static inline void JumpTo(DActor *actor)
{
    actor->SetState(DEH_FrameToState(actor->state->args[0]));
}

/// Is \p other inside \p fov (fixed degrees; 0 = all directions) as seen from \p actor?
static bool InSightFov(DActor *actor, Actor *other, int fov_fixed_degrees)
{
    angle_t fov = compat::FixedDegreesToAngle(fov_fixed_degrees);
    // check the field of view first since it is faster
    if (fov > 0 &&
        !compat::InFieldOfView(R_PointToAngle2(actor->pos, other->pos), actor->yaw, fov))
        return false;

    return actor->mp->CheckSight(actor, other);
}

/// 1x P_AproxDistance_mobj: the octagonal distance approximation, in x and y only.
static fixed_t ApproxActorDistance(Actor *a, Actor *b)
{
    return P_AproxDistance(a->pos.x - b->pos.x, a->pos.y - b->pos.y);
}

/// Jump when the (fixed point) threshold argument is greater than the distance.
static bool ThresholdBeyond(int threshold_arg, fixed_t distance)
{
    return fixed_t(threshold_arg, true) > distance;
}

/// A_JumpIfHealthBelow: args[0] state, args[1] health threshold.
void A_JumpIfHealthBelow(DActor *actor)
{
    if (!compat::Get().mbf21_action || !actor->state || !HasJumpArgs(actor->state))
        return;

    if (compat::JumpIfHealthBelow(actor->health, actor->state->args[1]))
        JumpTo(actor);
}

/// A_JumpIfTargetInSight: args[0] state, args[1] field of view (fixed degrees, 0 = all around).
void A_JumpIfTargetInSight(DActor *actor)
{
    if (!compat::Get().mbf21_action || !actor->state || !actor->target ||
        !HasJumpArgs(actor->state))
        return;

    if (InSightFov(actor, actor->target, actor->state->args[1]))
        JumpTo(actor);
}

/// A_JumpIfTargetCloser: args[0] state, args[1] distance (fixed point).
void A_JumpIfTargetCloser(DActor *actor)
{
    if (!compat::Get().mbf21_action || !actor->state || !actor->target ||
        !HasJumpArgs(actor->state))
        return;

    if (ThresholdBeyond(actor->state->args[1], ApproxActorDistance(actor, actor->target)))
        JumpTo(actor);
}

/// A_JumpIfTracerInSight: like TargetInSight but for the tracer.
/// (1x checks the target for NULL here, which is a copy-paste slip; the tracer is checked.)
void A_JumpIfTracerInSight(DActor *actor)
{
    if (!compat::Get().mbf21_action || !actor->state || !actor->tracer ||
        !HasJumpArgs(actor->state))
        return;

    if (InSightFov(actor, actor->tracer, actor->state->args[1]))
        JumpTo(actor);
}

/// A_JumpIfTracerCloser: like TargetCloser but for the tracer.
void A_JumpIfTracerCloser(DActor *actor)
{
    if (!compat::Get().mbf21_action || !actor->state || !actor->tracer ||
        !HasJumpArgs(actor->state))
        return;

    if (ThresholdBeyond(actor->state->args[1], ApproxActorDistance(actor, actor->tracer)))
        JumpTo(actor);
}

/// A_JumpIfFlagsSet: args[0] state, args[1] standard flags, args[2] MBF21 flags; jump when the
/// actor has all of them.
void A_JumpIfFlagsSet(DActor *actor)
{
    if (!compat::Get().mbf21_action || !actor->state || !HasJumpArgs(actor->state))
        return;

    unsigned f1, f2, f3;
    DEH_ConvertActionFlags(actor->state->args[1], actor->state->args[2], f1, f2, f3);
    if (compat::AllFlagsSet(actor->flags, actor->flags2, actor->flags3, f1, f2, f3))
        JumpTo(actor);
}

// ---- MBF21 tracer, flag and spawn actions (1x p_enemy.c:6856-7380) ----------------------

/// 1x P_SeekerMissile_MBF21 (p_heretic.c:130) for a Doom thing: steer \p actor towards
/// \p seek_target, aiming at its centre when \p seek_center.
static bool SeekerMissileMbf21(DActor *actor, Actor *&seek_target, angle_t thresh, angle_t turnMax,
                               bool seek_center)
{
    Actor *t = seek_target;
    if (!t)
        return false;

    if (!(t->flags & MF_SHOOTABLE))
    { // Target died
        seek_target = NULL;
        return false;
    }

    angle_t delta;
    int dir = P_FaceMobj(actor, t, &delta);
    if (delta > thresh)
    {
        delta >>= 1;
        if (delta > turnMax)
            delta = turnMax;
    }

    if (dir) // turn clockwise
        actor->yaw += delta;
    else // turn counter clockwise
        actor->yaw -= delta;

    actor->vel.x = actor->info->speed * Cos(actor->yaw);
    actor->vel.y = actor->info->speed * Sin(actor->yaw);

    if (actor->Top() < t->Feet() || t->Top() < actor->Feet() || seek_center)
    { // Need to seek vertically
        int dist = (ApproxActorDistance(t, actor) / actor->info->speed).floor();
        if (dist < 1)
            dist = 1;
        fixed_t height_adj = seek_center ? t->height / 2 : fixed_t(0);
        actor->vel.z = (t->pos.z - actor->pos.z + height_adj) / dist;
    }
    return true;
}

/// A_SeekTracer: args[0] direct-homing threshold angle, args[1] maximum turn angle (fixed degrees).
void A_SeekTracer(DActor *actor)
{
    if (!compat::Get().mbf21_action || !actor->state)
        return;

    angle_t threshold = compat::FixedDegreesToAngle(actor->state->args[0]);
    angle_t maxturn = compat::FixedDegreesToAngle(actor->state->args[1]);
    SeekerMissileMbf21(actor, actor->tracer, threshold, maxturn, true);
}

// P_RoughTargetSearch (1x p_maputl.c:1280): blockmap ring search for a target for "mo".
static DActor *rough_mo;
static angle_t rough_fov;
static Actor *rough_found;

/// 1x RoughBlockCheck (p_maputl.c:1199) for one thing; returns false to stop the search.
static bool PIT_RoughTarget(Actor *th)
{
    // skip non-shootable actors
    if (!(th->flags & MF_SHOOTABLE))
        return true;

    Actor *owner = rough_mo->target;

    // skip the projectile owner
    if (th == owner)
        return true;

    // skip actors on the same team, unless infighting or deathmatching
    if (owner && compat::SameFriend(P_IsFriend(th), P_IsFriend(owner)) && owner->target != th &&
        !(cv_deathmatch.value && th->Inherits<PlayerPawn>() && owner->Inherits<PlayerPawn>()))
        return true;

    // skip actors outside of the specified FOV
    if (rough_fov > 0 &&
        !compat::InFieldOfView(R_PointToAngle2(rough_mo->pos, th->pos), rough_mo->yaw, rough_fov))
        return true;

    // find actor in line of sight
    if (rough_mo->mp->CheckSight(rough_mo, th))
    {
        rough_found = th;
        return false;
    }
    return true;
}

static Actor *P_RoughTargetSearch(DActor *mo, angle_t fov, int distance)
{
    rough_mo = mo;
    rough_fov = fov;
    rough_found = NULL;
    mo->mp->blockmap->RoughBlockSearch(mo, distance, PIT_RoughTarget);
    return rough_found;
}

/// A_FindTracer: args[0] field of view (fixed degrees, 0 = all around), args[1] distance in blocks.
/// 1x does not keep an existing tracer (despite its comment), the search result replaces it.
void A_FindTracer(DActor *actor)
{
    if (!compat::Get().mbf21_action || !actor->state)
        return;

    angle_t fov = compat::FixedDegreesToAngle(actor->state->args[0]);
    actor->tracer = P_RoughTargetSearch(actor, fov, actor->state->args[1]);
}

/// A_ClearTracer
void A_ClearTracer(DActor *actor)
{
    if (!compat::Get().mbf21_action)
        return;
    actor->tracer = NULL;
}

/// A_AddFlags: args[0] standard flags, args[1] MBF21 flags to add.
void A_AddFlags(DActor *actor)
{
    if (!compat::Get().mbf21_action || !actor->state || !HasJumpArgs(actor->state))
        return;

    unsigned f1, f2, f3;
    DEH_ConvertActionFlags(actor->state->args[0], actor->state->args[1], f1, f2, f3);
    actor->flags |= f1;
    actor->flags2 |= f2;
    actor->flags3 |= f3;
}

/// A_RemoveFlags: args[0] standard flags, args[1] MBF21 flags to remove.
void A_RemoveFlags(DActor *actor)
{
    if (!compat::Get().mbf21_action || !actor->state || !HasJumpArgs(actor->state))
        return;

    unsigned f1, f2, f3;
    DEH_ConvertActionFlags(actor->state->args[0], actor->state->args[1], f1, f2, f3);
    actor->flags &= ~f1;
    actor->flags2 &= ~f2;
    actor->flags3 &= ~f3;
}

/// A_SpawnObject: args[0] type, [1] angle (fixed degrees, relative), [2..4] x/y/z offset
/// (relative to the actor's angle for x/y), [5..7] x/y/z velocity (fixed point).
void A_SpawnObject(DActor *actor)
{
    if (!compat::Get().mbf21_action || !actor->state)
        return;

    const state_t *st = actor->state;
    if (st->args[0] <= 0)
        return; // 1x: p_type < 0

    mobjtype_t type = mobjtype_t(DEH_ThingToType(st->args[0]));

    // 1x: (int64_t)args[1] << 16 / 360, a signed angle
    angle_t angle = compat::FixedDegreesToAngle(st->args[1]);
    angle_t an = actor->yaw + angle;
    fixed_t cosan = Cos(an), sinan = Sin(an);

    fixed_t ox(st->args[2], true), oy(st->args[3], true), oz(st->args[4], true);
    fixed_t vx(st->args[5], true), vy(st->args[6], true), vz(st->args[7], true);

    DActor *mo = actor->mp->SpawnDActor(actor->pos.x + ox * cosan - oy * sinan,
                                        actor->pos.y + ox * sinan + oy * cosan,
                                        actor->pos.z + oz, type);
    if (!mo)
        return;

    mo->yaw = an;
    mo->vel.x = vx * cosan - vy * sinan;
    mo->vel.y = vx * sinan + vy * cosan;
    mo->vel.z = vz;

    // for a missile or bouncer, set target and tracer
    if ((mo->flags & MF_MISSILE) || (mo->flags3 & MF3_BOUNCES))
    {
        Actor *target = actor;
        Actor *tracer = actor->target;

        // if the actor is also a missile, copy its target and tracer
        if ((actor->flags & MF_MISSILE) || (actor->flags3 & MF3_BOUNCES))
        {
            target = actor->target;
            tracer = actor->tracer;
        }
        mo->target = target;
        mo->tracer = tracer;
    }
}

/// A_RadiusDamage: args[0] damage, args[1] radius (plain ints), can damage the source.
void A_RadiusDamage(DActor *actor)
{
    if (!compat::Get().mbf21_action || !actor->state)
        return;

    actor->RadiusAttack(actor->target, actor->state->args[0], fixed_t(actor->state->args[1]),
                        dt_normal, true);
}

/// A_NoiseAlert: wake monsters near the target.
void A_NoiseAlert(DActor *actor)
{
    if (!compat::Get().mbf21_action || !actor->target)
        return;
    P_NoiseAlert(actor->target, actor);
}

/// A_HealChase: args[0] state to jump to, args[1] sound, like A_VileChase for any actor.
void A_HealChase(DActor *actor)
{
    if (!compat::Get().mbf21_action || !actor->state || !HasJumpArgs(actor->state))
        return;

    const state_t *healstate = DEH_FrameToState(actor->state->args[0]);
    int sound = DEH_SoundToSfx(actor->state->args[1]);

    if (!P_HealCorpse(actor, fixed_t(actor->info->radius), fixed_t(actor->info->height), healstate,
                      sound))
        A_Chase(actor);
}


//=========================================
//  HOSTAGES (1x ENABLE_HOSTAGE, p_enemy.c:4260-4650)
//=========================================
//
// Deliberate deviation from 1x: every 1x hostage action starts with a test of actor->tics
// ("once per state step": A_HostageLook tics != 1, A_HostageFlee (tics & 0x0F) == 1 and
// (tics & 0x1F) == 2, A_HostageFree (tics & 0x1F) != 1, A_Panic (tics & 0x1F) == 2).  Legacy calls
// an action only on entering a state, when tics still holds the full state duration (10, 5, 6),
// so those tests never pass and the 1x hostages never react.  They are left out here, which gives
// the "once per state step" the tests were written for.

uint16_t hostages_rescued = 0; ///< 1x hostages_rescued (counted, never displayed)

static const int RESCUE_DISTANCE = 8; // 1x, unused by the actions
static const int FOLLOW_DISTANCE = 6;
static const int FORGET_DISTANCE = 16;
static const int SCARE_DISTANCE = 5;
static const int PANIC_DISTANCE = 3;

/// 1x P_AproxDistance_mobj
static int HostageDist(const Actor *a, const Actor *b)
{
    return compat::ApproxDistance((a->pos.x - b->pos.x).value(), (a->pos.y - b->pos.y).value());
}

/// 1x close_player_target (p_enemy.c:4264): take a live, visible player closer than within_dist as
/// the target.  1x walks at most 4 slots; a shadow (invisible) player is only seen from close by
/// when it moves.
static bool close_player_target(DActor *actor, int within_dist)
{
    if (actor->eflags & MFE_IGNOREPLAYER)
        return false;

    const int n = actor->mp->players.size();
    int looked = 0;
    for (int c = 0; c < n && looked < 3; c++, looked++) // 1x: --look_count == 0 ends at the 4th slot
    {
        PlayerInfo *k = actor->mp->players[c];
        if (!k->pawn || k->pawn->health <= 0 || (k->pawn->flags & MF_CORPSE) || k->spectator)
            continue;

        PlayerPawn *pmo = k->pawn;
        const int playdist = HostageDist(pmo, actor);
        if (playdist > within_dist)
            continue;
        if (!IsVisible(actor, pmo, false))
            continue;

        if (pmo->flags & MF_SHADOW)
        {
            if (playdist > 2 * monsterai::MELEERANGE)
                continue;
            if (P_AproxDistance(pmo->vel.x, pmo->vel.y).value() < 5 * monsterai::FRACUNIT)
                continue; // sneaking
            if (P_Random() < 225)
                continue; // still hard to see
        }

        actor->RememberNode();
        if (!(actor->flags3 & MF3_FRIEND))
        {
            int th = compat::PursuitThresholdOnPlayerTarget(compat::Get());
            if (th > 0)
                actor->threshold = th;
        }
        actor->target = pmo;
        actor->eflags &= ~MFE_JUSTHIT;
        return true;
    }
    return false;
}

static int look_na_range;
static bool look_na_allaround;
static DActor *look_na_actor;

/// 1x PIT_Find_monster_NA (p_enemy.c:4412): a dangerous (damage != 0) visible monster of the
/// other side, taken without touching the class lists or the last enemy.
static bool Find_monster_NA(Actor *mo)
{
    DActor *dm = mo->Inherits<DActor>();
    if (!dm || mo->health <= 0 || !((mo->flags & MF_COUNTKILL) || dm->type == MT_SKULL) ||
        P_IsFriend(mo) == P_IsFriend(look_na_actor))
        return false;
    if (!IsVisible(look_na_actor, mo, look_na_allaround))
        return false;
    if (dm->info->damage == 0)
        return false;
    look_na_actor->target = mo;
    return true;
}

static bool BlockFind_NA(DActor *actor, int x, int y)
{
    for (Actor *a = actor->mp->blockmap->CellActors(x, y); a; a = a->bnext)
        if (Find_monster_NA(a))
            return true;
    return false;
}

/// 1x P_LookForMonsters_NA (p_enemy.c:4453): find a monster without attacking it.
static bool P_LookForMonsters_NA(DActor *actor, int range, bool allaround)
{
    Actor *le = actor->lastenemy;
    if (le && le->health > 0 && !compat::BothFriend(P_IsFriend(le), P_IsFriend(actor)) &&
        HostageDist(actor, le) < range)
    {
        actor->target = le;
        actor->lastenemy = NULL;
        return true;
    }

    // 1x: "come here" is answered by P_LookForMonsters_NA for friends
    if (actor->mp->come_here && (actor->flags3 & MF3_FRIEND))
    {
        PlayerPawn *cp = actor->mp->ComeHerePlayer();
        if (cp && P_IsFriend(cp) == P_IsFriend(actor))
        {
            actor->target = cp;
            actor->lastenemy = NULL;
            return true;
        }
    }

    look_na_actor = actor;
    look_na_allaround = allaround;
    look_na_range = range;

    const int bx = actor->mp->blockmap->CellX(actor->pos.x);
    const int by = actor->mp->blockmap->CellY(actor->pos.y);

    if (BlockFind_NA(actor, bx, by))
        return true;

    int brange = range >> (MAPBLOCKBITS + 16);
    if (brange < 1)
        brange = 1;
    for (int d = 1; d < brange; d++)
    {
        int i = 1 - d;
        do
        {
            if (BlockFind_NA(actor, bx + i, by - d) || BlockFind_NA(actor, bx + i, by + d))
                return true;
        } while (++i < d);

        do
        {
            if (BlockFind_NA(actor, bx - d, by + i) || BlockFind_NA(actor, bx + d, by + i))
                return true;
        } while (--i + d >= 0);
    }
    return false;
}

/// 1x A_Panic (p_enemy.c:4630): pick a random direction to run in
static void A_Panic(DActor *actor)
{
    actor->movedir = P_Random() & 0x07;
    actor->movecount = 2;
}

/// 1x A_HostageLook (p_enemy.c:4542): wait for a rescuer (seestate) or a danger (meleestate).
void A_HostageLook(DActor *actor)
{
    const int action = cv_hostage_action.value;
    const int r = actor->radius.value();

    if (action >= 2 && close_player_target(actor, r * FOLLOW_DISTANCE))
    {
        actor->SetState(actor->info->seestate); // follow
        return;
    }

    if (action >= 1 && P_LookForMonsters_NA(actor, r * SCARE_DISTANCE, false))
    {
        actor->SetState(actor->info->meleestate); // scared
        return;
    }

    if (actor->mp->come_here && close_player_target(actor, r * 2 * FOLLOW_DISTANCE))
        actor->SetState(actor->info->seestate); // follow
}

/// 1x A_HostageFlee (p_enemy.c:4580): used in the meleestate (panic)
void A_HostageFlee(DActor *actor)
{
    const int r = actor->radius.value();

    if (cv_hostage_action.value >= 2 && close_player_target(actor, r * FOLLOW_DISTANCE))
    {
        actor->SetState(actor->info->seestate); // flee towards the rescuer
        return;
    }

    if (P_LookForMonsters_NA(actor, r * SCARE_DISTANCE, false))
    {
        if (actor->target && HostageDist(actor, actor->target) < r * PANIC_DISTANCE)
        {
            A_Panic(actor);
            return;
        }
        actor->SetState(actor->info->meleestate); // panic
    }
}

/// 1x A_HostageFree (p_enemy.c:4610): rescued, the hostage leaves the level (action 2)
void A_HostageFree(DActor *actor)
{
    if (cv_hostage_action.value == 2)
    {
        actor->Remove();
        if (hostages_rescued < 10000)
            hostages_rescued++;
    }
}

/// 1x A_Follow (p_enemy.c:4650): follow the rescuing player, forget it when it is far away
void A_Follow(DActor *actor)
{
    if (cv_hostage_action.value < 2)
        return;

    Actor *pmo = actor->target;
    if (!pmo || !pmo->Inherits<PlayerPawn>() || pmo->health <= 0)
        return;

    const int playdist = HostageDist(pmo, actor);
    const int forget_mult = actor->mp->come_here ? 6 * FORGET_DISTANCE : FORGET_DISTANCE;
    if (playdist > actor->radius.value() * forget_mult)
    {
        actor->SetState(actor->info->spawnstate); // idle
        return;
    }

    A_FaceTarget(actor);

    if (actor->movecount)
    {
        if (--actor->movecount == 0 || !actor->P_SmartMove())
            actor->P_NewChaseDir();
    }

    const int distfriend = cv_mbf_distfriend.value * 0x10000;
    if (actor->mp->come_here && playdist > distfriend / 2)
    {
        actor->movecount = 2;
        return;
    }

    actor->movecount = playdist > distfriend ? 1 : 0;
}

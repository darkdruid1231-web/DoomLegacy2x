// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: p_inter.cpp 522 2008-01-20 22:42:23Z smite-meister $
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
/// \brief Actor interactions (collisions, damage, death).

#include "hexen_rules.h"
#include "monsterai.h"
#include "monsterinfight.h"
#include <math.h>

#include "command.h"
#include "cvars.h"
#include "doomdef.h"

#include "dstrings.h"
#include "g_damage.h"
#include "m_random.h"
#include "match_screens.h"
#include "parity_trace_game.h"

#include "g_actor.h"
#include "g_decorate.h"
#include "g_game.h"
#include "g_map.h"
#include "g_pawn.h"
#include "g_player.h"
#include "g_type.h"

#include "compat.h"
#include "torque.h"
#include "p_enemy.h"
#include "p_maputl.h"
#include "p_spec.h"
#include "r_presentation.h"
#include "sounds.h"
#include "tables.h"

#define BASETHRESHOLD 100

extern int ArmorIncrement[NUMCLASSES][NUMARMOR];

void P_TeleportOther(Actor *v);
bool P_AutoUseChaosDevice(PlayerPawn *p);
void P_AutoUseHealth(PlayerPawn *p, int saveHealth);

// TODO owner chains, must not be looped!
Actor *FindOwner(Actor *a)
{
    int count = 0;
    while (a->owner)
    {
        a = a->owner;
        if (++count > 10)
            I_Error("Actor::owner loop detected!\n");
    }

    return a;
}

//======================================================
//   Killing a PlayerPawn
//======================================================

// XXX::Killed is called when a class XXX member kills a PlayerPawn.
// It returns the proper death message and updates the score.

void Actor::Killed(PlayerPawn *victim, Actor *inflictor)
{
    CONS_Message("%s is killed by an inanimate carbon rod.\n", victim->player->name.c_str());
}

void DActor::Killed(PlayerPawn *victim, Actor *inflictor)
{
    // monster killer

    const char *str = NULL;
    if (!inflictor && !info->hitobituary.empty())
        str = info->hitobituary.c_str();
    else if (!info->obituary.empty())
        str = info->obituary.c_str();
    else
        str = text[TXT_DEATHMSG_DEAD];

    const std::string line = va(str, victim->player->name.c_str());
    match::Fell(victim->player, line);
    victim->player->SetMessage(line.c_str());
}

void PlayerPawn::Killed(PlayerPawn *victim, Actor *inflictor)
{
    // player killer
    if (!player)
    {
        // the body a player left behind on respawning: what it had fired is nobody's (vanilla
        // P_KillMobj counts a frag only for a source with a player)
        victim->player->SetMessage(va(text[TXT_DEATHMSG_DEAD], victim->player->name.c_str()));
        return;
    }
    game.gtype->Frag(player, victim->player);

    S_StartAmbSound(player, sfx_frag);

    if (game.mode == gm_heretic)
    {
        // Make a super chicken
        if (morphTics)
            GivePower(pw_weaponlevel2);
    }

    const char *str = NULL;

    if (player == victim->player)
    {
        player->SetMessage(va(text[TXT_DEATHMSG_SUICIDE], player->name.c_str()));
        return;
    }

    if (victim->health < -9000) // telefrag !
        str = text[TXT_DEATHMSG_TELEFRAG];
    else
    {
        int w = -1;
        DActor *inf;
        if (inflictor && (inf = inflictor->Inherits<DActor>()))
        {
            switch (inf->type)
            {
                case MT_BARREL:
                    w = wp_barrel;
                    break;
                case MT_ROCKET:
                    w = wp_missile;
                    break;
                case MT_PLASMA:
                    w = wp_plasma;
                    break;
                case MT_EXTRABFG:
                case MT_BFG:
                    w = wp_bfg;
                    break;
                default:
                    w = readyweapon;
                    break;
            }
        }

        switch (w)
        {
            case wp_fist:
                str = text[TXT_DEATHMSG_FIST];
                break;
            case wp_pistol:
                str = text[TXT_DEATHMSG_GUN];
                break;
            case wp_shotgun:
                str = text[TXT_DEATHMSG_SHOTGUN];
                break;
            case wp_chaingun:
                str = text[TXT_DEATHMSG_MACHGUN];
                break;
            case wp_missile:
                str = text[TXT_DEATHMSG_ROCKET];
                if (victim->health < -victim->maxhealth)
                    str = text[TXT_DEATHMSG_GIBROCKET];
                break;
            case wp_plasma:
                str = text[TXT_DEATHMSG_PLASMA];
                break;
            case wp_bfg:
                str = text[TXT_DEATHMSG_BFGBALL];
                break;
            case wp_chainsaw:
                str = text[TXT_DEATHMSG_CHAINSAW];
                break;
            case wp_supershotgun:
                str = text[TXT_DEATHMSG_SUPSHOTGUN];
                break;
            case wp_barrel:
                str = text[TXT_DEATHMSG_BARRELFRAG];
                break;
            default:
                str = text[TXT_DEATHMSG_PLAYUNKNOW];
                break;
        }
    }

    // send message to both parties
    str = va(str, victim->player->name.c_str(), player->name.c_str());
    player->SetMessage(str);
    victim->player->SetMessage(str);
}

//======================================================
//    Touching another Actor
//======================================================

// Called when two actors touch one another
// Returns true if any interaction takes place.

/// The tail of 1x PIT_CheckThing (p_map.c:1209-1230): a solid thing blocks. Under Boom rules a
/// non-solid mover (e.g. a corpse) is not blocked by it, and a NOCLIPTHING thing is skipped earlier.
bool Actor::TouchSolid(Actor *p) const
{
    if (!(p->flags & MF_SOLID))
        return false;
    if (!compat::Get().boom || game.mode == gm_heretic) // vanilla Heretic: any mover is blocked by a solid thing
        return true;
    return (flags & MF_SOLID) != 0; // (NOCLIPTHING things were already skipped)
}

bool Actor::Touch(Actor *p)
{

    // missiles can hit other things
    if (flags & MF_MISSILE)
    {
        // Check for passing through a ghost (heretic)
        if ((p->flags & MF_SHADOW) && (flags2 & MF2_THRUGHOST))
            return false;

        if (!(p->flags & MF_SHOOTABLE))
        {
            // didn't do any damage
            return (p->flags & MF_SOLID);
        }

        // don't traverse any more
        return true;
    }

    return (flags & MF_SOLID) && (p->flags & MF_SOLID);
}

/// DActor physically touching an Actor. Returns true if an interaction takes place.
bool DActor::Touch(Actor *p)
{
    int damage = missile_damage >= 0 ? missile_damage : (info->damage & dt_DAMAGEMASK);
    int dtype = info->damage & dt_TYPEMASK;

    // check for skulls slamming into things
    if (eflags & MFE_SKULLFLY)
    {
        if (flags & MF_TOUCHFUNC)
        {
            int temp = info->touchf(this, p);
            if (temp >= 0)
                return temp;
        }

        // Slamming monsters shouldn't move non-creatures (Heretic/Hexen). 1x p_map.c:768 (Doom): a skull
        // slamming into an item or other non-shootable thing still rolls the damage and stops.
        // Vanilla Heretic PIT_CheckThing has no such exception: the roll, the damage call and the
        // stop all happen against any solid thing.
        if (game.mode == gm_hexen && !(p->flags & MF_SHOOTABLE))
            return true;

        damage = ((P_Random() % 8) + 1) * damage;

        p->Damage(this, this, damage, dtype);

        // Vanilla Heretic PIT_CheckThing goes on with the global tmthing, and the damage may have woken
        // the victim, whose chase ran its own P_CheckPosition: the skull flag, the momentum and the
        // state change then hit that other thing and the charging one keeps charging.
        Actor *tm = this;
        if (game.mode == gm_heretic && P_GetTmThing())
            tm = P_GetTmThing();
        tm->eflags &= ~MFE_SKULLFLY;
        tm->vel.Set(0, 0, 0);
        // 1x p_map.c:797: the slam changes state here, before z movement. Doom uses the spawn state,
        // whose look can retarget the skull before it floats. Heretic and Hexen use the see state.
        {
            DActor *tmd = tm->Inherits<DActor>();
            if (tmd)
                tmd->SetState(game.mode >= gm_heretic ? tmd->info->seestate : tmd->info->spawnstate);
        }
        return true; // stop moving
    }

    // Check for blasted thing running into another
    if (eflags & MFE_BLASTED && p->flags & MF_SHOOTABLE && p->flags & MF_MONSTER &&
        !(p->flags2 & MF2_BOSS))
    {
        // what a mockery of physics :)
        p->vel.x += vel.x;
        p->vel.y += vel.y;
        if ((p->vel.x + p->vel.y) > 3)
        {
            p->Damage(this, this, int(mass / 100) + 1);
            Damage(p, p, int(((p->mass / 100) + 1) / 4));
        }
        return true;
    }

    // missiles can hit other things
    if (flags & MF_MISSILE)
    {
        // nonshootables are transparent to missiles
        if (p->flags2 & MF2_NONSHOOTABLE)
            return false;

        // Check for passing through a ghost (heretic)
        if ((p->flags & MF_SHADOW) && (flags2 & MF2_THRUGHOST))
            return false;

        // Don't hit the originator.
        if (p == owner)
            return false;

        // superbouncy missiles
        if (flags2 & MF2_FULLBOUNCE)
        {
            if (!(p->flags & MF_SOLID))
                return false;

            if ((p->flags2 & MF2_REFLECTIVE) ||
                !(p->flags & MF_VALIDTARGET)) // TODO why? isn't MF_SHOOTABLE enough?
            {
                yaw = R_PointToAngle2(p->pos, pos) + ANGLE_1 * ((P_Random() % 16) - 8);
                fixed_t speed = 0.75 * P_AproxDistance(vel.x, vel.y);

                vel.x = speed * Cos(yaw);
                vel.y = speed * Sin(yaw);
                if (info->seesound)
                    S_StartSound(this, info->seesound);

                return true; // block but do not explode missile
            }

            if (game.mode == gm_hexen)
            {
                // Hexen: P_XYMovement just explodes a bouncing missile that hits a creature, with no damage roll
                ExplodeMissile();
                return true;
            }

            goto explode; // Struck a player/creature
        }
        // vanilla Hexen reflects only a missile whose move was blocked (p_mobj.c P_XYMovement), and a ripper is
        // never blocked (PIT_CheckThing lets it through), so a shield does not turn it
        // Nor does a shield turn a Bloodscourge missile, which passes through any monster short of a boss
        // (MT_MSTAFF_FX2_touchfunc).
        else if ((p->flags2 & MF2_REFLECTIVE) && !(game.mode == gm_hexen && (flags2 & MF2_RIP)) &&
                 !(game.mode == gm_hexen && type == MT_MSTAFF_FX2 && !p->Inherits<PlayerPawn>() &&
                   !(p->flags2 & MF2_BOSS)))
        {
            yaw = R_PointToAngle2(p->pos, pos);

            DActor *t = p->Inherits<DActor>();
            mobjtype_t temp = t ? t->type : MT_NONE;

            if ((temp == MT_CENTAUR || temp == MT_CENTAURLEADER) &&
                ((Abs(yaw - p->yaw) >> 24) > 45 || type == MT_HOLY_FX)) // flank shot or wraithverge
                goto explode;

            // vanilla Hexen: PIT_CheckThing rolls and deals the damage first (an invulnerable shield ignores it),
            // then P_XYMovement reflects the blocked missile
            if (game.mode == gm_hexen)
            {
                const int hit = ((P_Random() % 8) + 1) * damage;
                if (hit)
                    p->Damage(this, owner, hit, dtype);
            }

            // Change angle for deflection/reflection
            switch (temp)
            {
                case MT_CENTAUR:
                case MT_CENTAURLEADER:
                case MT_SORCBOSS:
                    // Deflection
                    if (P_Random() < 128)
                        yaw += ANG45;
                    else
                        yaw -= ANG45;
                    break;

                default:
                    // Reflection
                    yaw += ANGLE_1 * ((P_Random() % 16) - 8);
                    break;
            }

            // Reflect the missile along angle
            // vanilla Hexen P_XYMovement: half the missile's own speed, not the reflector's
            float speed = 0.5 * info->speed;
            vel.x = speed * Cos(yaw);
            vel.y = speed * Sin(yaw);
            // vel.z = -vel.z;

            // exchange target and owner
            if (flags2 & MF2_SEEKERMISSILE)
                target = owner;

            owner = p;
            return true; // block but do not explode missile
        }

    explode:
        // vanilla Raven missiles keep their seek target (special1) and shooter; only Doom-family code retargets on touch
        if (game.mode < gm_heretic)
            target = p;

        // vanilla Hexen: a wraithverge spirit has its own touch rule only while it is after a target
        // (MF_SKULLFLY, above). Otherwise it is an ordinary ripper missile, which a solid thing stops.
        if ((flags & MF_TOUCHFUNC) && type != MT_HOLY_FX)
        {
            int temp = info->touchf(this, p);
            if (temp >= 0)
                return temp; // fixme explode?
        }

        // Don't damage the same species as the originator.
        if (game.mode >= gm_heretic && owner)
        {
            // Heretic and Hexen p_map.c PIT_CheckThing: same type as the shooter (not the shooter itself, not a player)
            // explodes without damage
            DActor *ow = owner->Inherits<DActor>();
            DActor *t = p->Inherits<DActor>();
            if (ow && t && ow->type == t->type && !p->Inherits<PlayerPawn>())
            {
                ExplodeMissile();
                return true;
            }
        }
        else if (owner)
        {
            DActor *ow = owner->Inherits<DActor>();
            DActor *t = p->Inherits<DActor>();

            if (ow && t)
                // 1x mbf21_projectile_immune: vanilla same species and Baron/Knight, by group
                if (compat::ProjectileImmune(t->info->projectile_group, ow->info->projectile_group,
                                             ow->type == t->type, ow == t) &&
                    monsterinfight::SameSpeciesMissileBlocked(monster_infight, false))
                {
                    // 1x p_map.c:1007: with full infight (PrBoom, Legacy) the missile does damage
                    ExplodeMissile();
                    return true; // Explode, but do no damage.
                }
        }

        // 1x p_map.c:1013: DarkWolf95, coop monsters do not damage other monsters
        if (owner && monsterinfight::CoopProtects(monster_infight, owner->Inherits<PlayerPawn>() != NULL,
                                                  p->Inherits<PlayerPawn>() != NULL))
        {
            ExplodeMissile();
            return true;
        }

        if (!(p->flags & MF_SHOOTABLE))
        {
            // didn't do any damage
            if (p->flags & MF_SOLID)
            {
                ExplodeMissile();
                return true;
            }

            return false;
        }

        // ripping projectiles
        if (flags2 & MF2_RIP)
        {
            if (game.mode >= gm_heretic) // Heretic (and Hexen) P_RipperBlood, then the damage roll
            {
                // Hexen p_map.c PIT_CheckThing: the blood (P_RipperBlood) comes first, then the damage roll
                if (!(p->flags & MF_NOBLOOD) &&
                    (game.mode == gm_heretic || !(p->flags2 & (MF2_REFLECTIVE | MF2_INVULNERABLE))))
                {
                    fixed_t bx = pos.x + P_SubRandomUnits(12);
                    fixed_t by = pos.y + P_SubRandomUnits(12);
                    fixed_t bz = pos.z + P_SubRandomUnits(12);
                    DActor *th = mp->SpawnDActor(bx, by, bz, MT_BLOOD);
                    if (th)
                    {
                        th->vel.x = vel.x >> 1;
                        th->vel.y = vel.y >> 1;
                        th->tics += P_Random() & 3;
                    }
                }
                if (game.mode == gm_heretic)
                    S_StartSound(this, sfx_ripslop);
                damage = ((P_Random() & 3) + 2) * damage;
                p->Damage(this, owner, damage, dtype);
                if ((p->flags2 & MF2_PUSHABLE) && !(flags2 & MF2_CANNOTPUSH))
                {
                    p->vel.x += vel.x >> 2;
                    p->vel.y += vel.y >> 2;
                }
                return false;
            }
            damage = ((P_Random() & 3) + 2) * damage;
            // 1x p_map.c:1066: MBF21 content brings its own rip sound
            S_StartSound(this, compat::Get().mbf21 ? info->ripsound : int(sfx_ripslop));
            if (p->Damage(this, owner, damage, dtype))
            {
                if (!(p->flags & MF_NOBLOOD))
                    mp->SpawnBlood(pos, damage);
            }

            if ((p->flags2 & MF2_PUSHABLE) && !(flags2 & MF2_CANNOTPUSH))
            { // Push thing
                p->vel.x += vel.x >> 2;
                p->vel.y += vel.y >> 2;
            }
            // NOTE: ripping projectiles should clear ClipContext::spechit here to avoid
            // re-activating the same crossed lines on subsequent steps, but spechit is not
            // accessible from DActor::Touch — this needs a ClipContext* parameter.
            return false;
        }

        // damage / explode
        damage = ((P_Random() % 8) + 1) * damage;
        if (game.mode == gm_heretic)
        {
            // Heretic p_map.c PIT_CheckThing: the splatter roll comes before the damage
            if (damage)
            {
                if (!(p->flags & MF_NOBLOOD) && P_Random() < 192)
                {
                    DActor *bs = mp->SpawnDActor(pos.x, pos.y, pos.z, MT_BLOODSPLATTER);
                    if (bs)
                    {
                        bs->owner = p;
                        bs->vel.x = P_SubRandomUnits(9);
                        bs->vel.y = P_SubRandomUnits(9);
                        bs->vel.z = fixed_t(2);
                    }
                }
                p->Damage(this, owner, damage, dtype);
            }
            ExplodeMissile();
            return true;
        }
        if (game.mode == gm_hexen)
        {
            // Hexen p_map.c PIT_CheckThing: the splatter roll comes before the damage
            if (damage)
            {
                if (!(p->flags & MF_NOBLOOD) && !(p->flags2 & (MF2_REFLECTIVE | MF2_INVULNERABLE)) &&
                    P_Random() < 192)
                {
                    DActor *bs = mp->SpawnDActor(pos.x, pos.y, pos.z, MT_XBLOODSPLATTER);
                    if (bs)
                    {
                        bs->owner = p; // vanilla's target: the splatter ignores the thing it came from
                        bs->vel.x = P_SubRandomUnits(10);
                        bs->vel.y = P_SubRandomUnits(10);
                        bs->vel.z = fixed_t(3);
                    }
                }
                p->Damage(this, owner, damage, dtype);
            }
            ExplodeMissile();
            return true;
        }
        if (damage && p->Damage(this, owner, damage, dtype) && !(p->flags & MF_NOBLOOD) &&
            game.demoversion >= 129) // 1x p_map.c:1167: older versions spray no blood from missiles
        {
            /* Hexen:
            if (P_Random() < 192)
              P_BloodSplatter(tmthing->x, tmthing->y, tmthing->z, thing);
            */
            mp->SpawnBloodSplats(pos, damage, p->vel.x, p->vel.y);
        }

        // don't traverse any more
        ExplodeMissile();
        return true;
    }

    if ((p->flags2 & MF2_PUSHABLE) && !(flags2 & MF2_CANNOTPUSH))
    {
        // Push thing
        p->vel.x += vel.x >> 2;
        p->vel.y += vel.y >> 2;
    }

    // check for special pickup
    if (p->flags & MF_SPECIAL)
    {
        if (flags & MF_PICKUP)
        {
            // can remove thing
            // TODO: some beneficial effects for DActors too?
            // vanilla Heretic/Hexen: a mobj that is not a player (such as the G_CheckSpot probe) leaves items alone
            if (game.mode < gm_heretic)
                p->Remove();
        }
        return p->flags & MF_SOLID; // most specials are not solid...
    }

    return TouchSolid(p);
}

bool PlayerPawn::Touch(Actor *p)
{
    if ((p->flags2 & MF2_PUSHABLE) && !(flags2 & MF2_CANNOTPUSH))
    {
        // Push thing
        p->vel.x += vel.x >> 2;
        p->vel.y += vel.y >> 2;
    }

    // check for special pickup
    if (p->flags & MF_SPECIAL)
    {
        if (flags & MF_PICKUP)
        {
            // can remove thing
            DActor *dp = p->Inherits<DActor>();
            if (dp)
                TouchSpecialThing(dp); // this also Removes() the item

            return false; // no collision, just possible pickup
        }
    }

    return TouchSolid(p);
}

//======================================================
//    Giving damage
//======================================================

// Gives damage to the Actor. If the damage is "stopped" (absorbed), returns true.
// Inflictor is the thing that caused the damage
// (creature or missile, can also be NULL (slime, etc.))
// Source is the thing responsible for the damage (the one to get angry at).
// It may also be NULL. Source and inflictor are the same for melee attacks.

// 1x p_inter.c:3095 applies this thrust before the god-mode and invulnerability check.
static void ApplyDamageThrust(Actor *target, Actor *inflictor, Actor *source, int tdmg, int dtype)
{
    // old recoil code
    // Some close combat weapons do not inflict thrust and push the victim out of reach
    // 1x p_inter.c:3103: a weapon with WPF_NO_THRUST (the chainsaw) does not thrust either
    PlayerPawn *source_pawn = source ? source->Inherits<PlayerPawn>() : NULL;
    if (inflictor && !(target->flags & MF_NOCLIPTHING) && !(dtype & dt_norecoil) &&
        !(inflictor->flags2 & MF2_NODMGTHRUST) &&
        !(game.mode == gm_hexen && source_pawn) && // Hexen: a player's hits never push the target
        !(game.mode == gm_heretic && source_pawn && source_pawn->readyweapon == wp_gauntlets) && // Heretic
        !(source_pawn && (source_pawn->weaponinfo[source_pawn->readyweapon].flags & WPF_NO_THRUST)))
    {
        fixed_t apx, apy, apz = 0;
        fixed_t thrust;

        angle_t ang = R_PointToAngle2(inflictor->pos, target->pos);

        // 1x p_inter.c:3130: integer thrust, (100<<16>>3) * damage / mass (150 for Heretic). 1x thrusts before
        // the armor takes its share, so a player passes the damage it got.
        {
            const unsigned int factor = ((game.mode >= gm_heretic) ? (150u << 16) : (100u << 16)) >> 3;
            const unsigned int m = (target->mass >= 1.0f) ? (unsigned int)target->mass : 1u;
            thrust = fixed_t(int(factor * (unsigned int)tdmg / m), true);
        }

        // sometimes a target shot down might fall off a ledge forwards
        if (tdmg < 40 && tdmg > target->health && (target->pos.z - inflictor->pos.z) > 64 && (P_Random() & 1))
        {
            ang += ANG180;
            thrust *= 4;
        }

        ang >>= ANGLETOFINESHIFT;

        apx = thrust * finecosine[ang];
        apy = thrust * finesine[ang];
        target->vel.x += apx;
        target->vel.y += apy;

        // pz (do it better for explosions)
        if (game.demoversion < 124 || game.mode >= gm_heretic)
        {
            // 1x p_inter.c:3172: no vertical thrust in old demos; Heretic and Hexen P_DamageMobj never have any
        }
        else if (!cv_allowrocketjump.value || game.demoversion < 129)
        {
            // 1x p_inter.c:3171: vertical thrust from the angle between the source (the inflictor for
            // a suicide) and the target; with no source there is none.  finesine[0] is not zero.
            if (source)
            {
                Actor *from = (source == target) ? inflictor : source;
                const fixed_t dist = R_PointToDist2(from->pos.x, from->pos.y, target->pos.x, target->pos.y);

                ang = R_PointToAngle2(0, from->pos.z, dist, target->pos.z);
                ang >>= ANGLETOFINESHIFT;
                apz = thrust * finesine[ang];
            }
        }
        else
        {
            // rocket jump code
            fixed_t delta1 = abs(inflictor->pos.z - target->pos.z);
            fixed_t delta2 = abs(inflictor->Feet() - target->Top());
            apz = (abs(apx) + abs(apy)) >> 1;

            if (delta1 >= delta2 && inflictor->vel.z < 0)
                apz = -apz;
        }
        target->vel.z += apz;

        // MBF: thrust objects hanging off ledges (1x p_inter.c:3220)
        if ((target->eflags & MFE_FALLING) && target->tipcount >= torque::MAX_TIPCOUNT)
            target->tipcount = 0;
    }
}

bool Actor::Damage(Actor *inflictor, Actor *source, int damage, int dtype)
{
    // MBF: bouncers may take damage too (1x p_inter.c:2832)
    if (!(flags & MF_SHOOTABLE) && !(flags3 & MF3_BOUNCES))
        return false;

    if ((dtype & dt_TYPEMASK) >= dt_LIVING && (flags & MF_NOBLOOD))
        return false; // only damage living things with poison

    const int tdmg = (thrust_damage >= 0) ? thrust_damage : damage;
    thrust_damage = -1;

    ApplyDamageThrust(this, inflictor, source, tdmg, dtype);

    // who did how much, for the end of the level
    const int felt = min(damage, health);
    if (felt > 0)
    {
        PlayerPawn *by = source ? source->Inherits<PlayerPawn>() : NULL, *of = Inherits<PlayerPawn>();
        if (by && by->player && (flags & MF_MONSTER))
            by->player->feats.dealt += felt;
        if (of && of->player)
            of->player->feats.taken += felt;
    }

    // do the damage
    health -= damage;
    if (health <= 0)
    {
        if (PlayerPawn *pp = Inherits<PlayerPawn>())
        {
            pp->die_damage = damage;
            pp->die_health = health;
        }
        // vanilla Hexen P_DamageMobj: a fire or ice object gives its death by splash damage too
        if (game.mode == gm_hexen && inflictor)
            if (DActor *hit = inflictor->Inherits<DActor>())
            {
                const int element = hit->info->damage & dt_TYPEMASK;
                if (element == dt_heat || element == dt_cold)
                    dtype = (dtype & ~dt_TYPEMASK) | element;
            }
        // vanilla Hexen: whatever a player holding a fourth weapon kills dies the extreme death
        if (game.mode == gm_hexen && source)
            if (PlayerPawn *killer = source->Inherits<PlayerPawn>())
                if (killer->readyweapon == wp_quietus || killer->readyweapon == wp_wraithverge ||
                    killer->readyweapon == wp_bloodscourge)
                    health = -5000;
        Die(inflictor, source, dtype);
    }

    if (PARITY_UNLIKELY(parity_trace_hot))
        PT_Damage(this, inflictor, source, damage, health);

    return true;
}

// 1x: the pain "fight back" flag. Under MBF a friend does not turn on a friend unless that one hit it.
void DActor::SetFightBack(Actor *source)
{
    const bool mbf = P_MbfAI();
    const bool has_target = target != NULL;
    const bool tt_is_source = target == source;
    const bool both_friends = target && P_IsFriend(this) && P_IsFriend(target);
    if (compat::JustHitAllowed(mbf, has_target, tt_is_source, both_friends))
        eflags |= MFE_JUSTHIT;
}

bool DActor::Damage(Actor *inflictor, Actor *source, int damage, int dtype)
{
    if (!(flags & MF_SHOOTABLE) && !(flags3 & MF3_BOUNCES))
        return false; // shouldn't happen...

    if (dtype & dt_always)
        return Actor::Damage(inflictor, source, damage, dtype);

    if (health <= 0)
    {
        // Hexen p_inter.c P_DamageMobj: a dead thing is left alone, except that anything that is
        // not ice damage (dt_cold stands in for the MF2_ICEDAMAGE flag) shatters a frozen corpse
        if (game.mode == gm_hexen && (dtype & dt_TYPEMASK) != dt_cold &&
            (flags & MF_ICECORPSE))
        {
            tics = 1;
            vel.x = vel.y = 0;
        }
        return false;
    }

    if (game.mode == gm_hexen && (flags2 & MF2_INVULNERABLE) && damage < 10000)
    {
        // Hexen: an invulnerable mobj takes no damage, except from these inflictors
        if (!inflictor)
            return false;
        switch (inflictor->Inherits<DActor>() ? inflictor->Inherits<DActor>()->type : MT_NONE)
        {
            case MT_HOLY_FX:
            case MT_POISONCLOUD:
            case MT_FIREBOMB:
                break;
            default:
                return false;
        }
    }

    if (DActor *missile = inflictor ? inflictor->Inherits<DActor>() : NULL)
    {
        // DECORATE: some things take less of the missile's kind of damage, or none
        const int part = G_DamageOfType(this, damage, missile->info->damagetype);
        if (damage > 0 && part <= 0)
            return false;
        damage = part;
    }

    if (eflags & MFE_SKULLFLY)
    {
        // Minotaur is invulnerable during charge attack
        if (type == MT_MINOTAUR)
            return false;
        vel.Set(0, 0, 0);
    }

    if (flags2 & MF2_DORMANT)
    {
        // Invulnerable, and won't wake up
        return false;
    }

    // Special damage types
    DActor *inf;
    if (inflictor && (inf = inflictor->Inherits<DActor>()))
    {
        switch (inf->type)
        {
            case MT_EGGFX:
                Morph(MT_CHICKEN);
                return false; // Always return

            case MT_XEGGFX:
                Morph(MT_PIG);
                return false;

            case MT_WHIRLWIND:
                return P_TouchWhirlwind(this);

            case MT_MINOTAUR:
                if (inflictor->eflags & MFE_SKULLFLY)
                { // Slam only when in charge mode
                    P_MinotaurSlam(inflictor, this);
                    return true;
                }
                break;
            case MT_MACEFX4: // Death ball
                if ((flags2 & MF2_BOSS) || type == MT_HHEAD)
                    // Don't allow cheap boss kills
                    break;
                damage = 10000; // Something's gonna die
                break;
            case MT_RAINPLR1: // Rain missiles
            case MT_RAINPLR2:
            case MT_RAINPLR3:
            case MT_RAINPLR4:
                if (flags2 & MF2_BOSS)
                { // Decrease damage for bosses
                    damage = (P_Random() & 7) + 1;
                }
                break;
            case MT_HORNRODFX2:
            case MT_PHOENIXFX1:
                if (type == MT_SORCERER2 && P_Random() < 96)
                { // D'Sparil teleports away
                    DSparilTeleport();
                    return false;
                }
                break;
            case MT_BLASTERFX1:
            case MT_RIPPER:
                if (type == MT_HHEAD)
                { // Less damage to Ironlich bosses
                    damage = P_Random() & 1;
                    if (!damage)
                        return false;
                }
                break;

                // Hexen
            case MT_TELOTHER_FX1:
            case MT_TELOTHER_FX2:
            case MT_TELOTHER_FX3:
            case MT_TELOTHER_FX4:
            case MT_TELOTHER_FX5:
                P_TeleportOther(this);
                return true;
            case MT_SHARDFX1:
                damage <<= inf->special2; // shard damage depends on spermcount
                break;

            default:
                break;
        }
    }

    revived = false;
    if (!Actor::Damage(inflictor, source, damage, dtype))
        return false; // not hurt after all

    // vanilla P_DamageMobj is done after P_KillMobj, even when the death state stood the thing up again
    if (revived)
        return true;

    if (health <= 0)
    {
        // special1 = damage; // wtf?
        return true;
    }

    // 1x p_inter.c:3494, killough 9/7/98: keep track of targets so that friends can help friends.
    // A monster under 50% health goes to the front of its list: it slightly increases the chance
    // that enemies "finish it off", but its main purpose is to alert friends of danger.
    if (P_MbfAI() && health * 2 < info->spawnhealth)
        mp->ClassMove(this, true);

    // Hurt but not dead. Should we go into painstate?
    if ((P_Random() < info->painchance) && !(eflags & MFE_SKULLFLY || flags & MF_CORPSE))
    {
        if ((dtype & dt_TYPEMASK) == dt_shock)
        {
            if (P_Random() < 96)
            {
                SetFightBack(source);
                SetState(info->painstate);
                pres->SetAnim(presentation_t::Pain);
            }
            else
            { // "electrocute" the target
                /* TODO fullbright
                frame |= FF_FULLBRIGHT;
                if (flags & MF_MONSTER && P_Random() < 128)
              Howl();
                */
            }
        }
        else
        {
            SetFightBack(source);
            SetState(info->painstate);
            pres->SetAnim(presentation_t::Pain);

            // Hexen: monsters in a poison cloud sometimes howl
            if (game.mode == gm_hexen && inflictor && inflictor->Inherits<DActor>() &&
                inflictor->Inherits<DActor>()->type == MT_POISONCLOUD)
            {
                if ((flags & MF_COUNTKILL) && P_Random() < 128)
                    Howl();
            }
        }
    }

    // we're awake now...
    reactiontime = 0;

    // vanilla Heretic: damage from a missile whose shooter is already removed still angers the victim
    // (the stale mobj is not shootable, so it ends up looking for a new target)
    if (game.mode == gm_heretic && !source && inflictor && inflictor->owner_removed && !threshold)
    {
        target = NULL;
        stale_target = true;
        stale_target_pos = inflictor->stale_owner_pos;
        stale_target_height = inflictor->stale_owner_height;
        threshold = BASETHRESHOLD;
        if (state == info->spawnstate && info->seestate)
        {
            SetState(info->seestate);
            pres->SetAnim(presentation_t::Run);
        }
    }

    // get angry
    // 1x p_inter.c:3566: MBF21 DMGIGNORED (MT_VILE) attackers never anger, NOTHRESHOLD (MT_VILE)
    // targets always retaliate
    const bool heretic_or_hexen = game.mode == gm_heretic || game.mode == gm_hexen;
    if ((!threshold || (flags2 & MF2_QUICKTORETALIATE) || (flags3 & MF3_NOTHRESHOLD)) && source &&
        (source != this || game.mode == gm_heretic) && // vanilla Heretic P_DamageMobj has no source != target test
        !(source->flags3 & MF3_DMGIGNORED) && // 1x p_inter.c:3560 (source != target = the damaged thing)
        !monsterai::HereticHexenBossNeverAngers(heretic_or_hexen, (source->flags2 & MF2_BOSS) != 0) &&
        !(source->Inherits<DActor>() &&
          compat::InfightImmune(info->infight_group,
                                source->Inherits<DActor>()->info->infight_group)) &&
        compat::InfightingAllowsRetaliation(monsterinfight::Infighting(monster_infight), P_MbfAI(),
                                            P_IsFriend(source) == P_IsFriend(this)))
    {
        // (vanilla Heretic has no teams: whatever hurt it, even a missile that cannot be targeted, angers it)
        if (game.mode != gm_heretic && source != this && source->team == team &&
            (!monsterinfight::Infighting(monster_infight) || source->flags2 & MF2_NOTARGET))
            return true;

        DActor *ds = source->Inherits<DActor>();
        if (ds && monsterai::HexenNeverRetaliates(game.mode == gm_hexen, type == MT_BISHOP,
                                                  type == MT_XMINOTAUR,
                                                  type == MT_CENTAUR && ds->type == MT_CENTAURLEADER,
                                                  type == MT_CENTAURLEADER && ds->type == MT_CENTAUR))
            return true;
        if (ds)
        {
            // let's not get angry, after all
            if ((ds->type == MT_WIZARD && type == MT_SORCERER2) ||
                (ds->type == MT_MINOTAUR && type == MT_MINOTAUR))
                //|| (target->type == MT_BISHOP) || (target->type == MT_XMINOTAUR))
                return true;

            /*
              if((target->type == MT_CENTAUR && source->type == MT_CENTAURLEADER)
                  || (target->type == MT_CENTAURLEADER
                      && source->type == MT_CENTAUR))
            */
        }

        // 1x killough 2/15/98: remember the last enemy, to prevent sleeping early
        if (compat::RemembersLastEnemy(P_MbfAI(), lastenemy != NULL, lastenemy ? lastenemy->health : 0,
                                       lastenemy && lastenemy->Inherits<PlayerPawn>(),
                                       target != source,
                                       lastenemy && P_IsFriend(this) == P_IsFriend(lastenemy)))
            lastenemy = target;

        // if not intent on another player,
        // chase after this one
        target = source;
        threshold = BASETHRESHOLD;
        if (state == info->spawnstate && info->seestate)
        {
            SetState(info->seestate);
            pres->SetAnim(presentation_t::Run);
        }
    }

    return true;
}

void PlayerPawn::PoisonDamage(Actor *poisoner, int damage)
{
    if (health <= 0 || (flags2 & MF2_INVULNERABLE))
        return;
    if (game.skill == sk_baby)
        damage >>= 1;
    if ((cheats & CF_GODMODE) || powers[pw_invulnerability])
        return;
    if (damage >= health && (game.skill == sk_baby || cv_deathmatch.value) && !morphTics)
        P_AutoUseHealth(this, damage - health + 1);

    attacker = poisoner;
    health -= damage;
    if (health <= 0)
    {
        health = 0;
        die_damage = damage;
        Die(poisoner, poisoner, dt_poison);
    }
    else if (!(mp->maptic & 63))
        pres->SetAnim(presentation_t::Pain);

    if (PARITY_UNLIKELY(parity_trace_hot))
        PT_Damage(this, poisoner, poisoner, damage, health);
}

bool PlayerPawn::Damage(Actor *inflictor, Actor *source, int damage, int dtype)
{
    // assault, while the sides get ready or change places
    if (mp->match.Peace() && source && (source->flags & MF_PLAYER))
        return false;

    if (dtype & dt_always)
    {
        // unavoidable damage
        // pain flash
        player->damagecount += damage;
        return Actor::Damage(inflictor, source, damage, dtype);
    }

    // TODO this is nastily duplicated in DActor::Damage, but...
    DActor *d;
    if (lava_hit && P_Random() < 128) // Heretic's lava inflictor is a flame thrower missile
        reactiontime += 4;
    if (inflictor && (d = inflictor->Inherits<DActor>()))
    {
        switch (d->type)
        {
            case MT_MACEFX4: // Death ball
                if (powers[pw_invulnerability])
                    // Can't hurt invulnerable players
                    damage = 0;
                break;
                if (P_AutoUseChaosDevice(this))
                    // Player was saved using chaos device
                    return false;
                damage = 10000; // Something's gonna die
                break;
            case MT_PHOENIXFX2: // Flame thrower
                if (P_Random() < 128)
                { // Freeze player for a bit
                    reactiontime += 4;
                }
                break;

            case MT_EGGFX:
                Morph(MT_CHICPLAYER); // player chicken, not the monster
                return false;         // Always return
            case MT_XEGGFX:
                Morph(MT_PIGPLAYER);
                return false;
            case MT_WHIRLWIND:
                return P_TouchWhirlwind(this);
            case MT_MINOTAUR:
                if (d->eflags & MFE_SKULLFLY)
                { // Heretic: slam only when in charge mode
                    P_MinotaurSlam(d, this);
                    return true;
                }
                break;

                // Hexen
            case MT_TELOTHER_FX1:
            case MT_TELOTHER_FX2:
            case MT_TELOTHER_FX3:
            case MT_TELOTHER_FX4:
            case MT_TELOTHER_FX5:
                P_TeleportOther(this);
                return true;
            case MT_SHARDFX1:
                damage <<= d->special2; // shard damage depends on spermcount
                break;

                // Hexen, p_inter.c P_DamageMobj (player targets only: other targets take the
                // full damage)
            case MT_BISH_FX:
                damage >>= 1; // bishops are just too nasty
                break;
            case MT_ICEGUY_FX2:
                damage >>= 1; // same here
                break;
            case MT_CSTAFF_MISSILE:
                // the cleric's serpent staff poisons
                Poison(source, 20);
                damage >>= 1;
                break;
            case MT_POISONDART:
                Poison(source, 20);
                damage >>= 1;
                break;
            case MT_POISONCLOUD:
                if (poisoncount < 4)
                {
                    // no pain sound for the damage itself, the cough is the sound
                    Damage(source, source, 15 + (P_Random() & 15), dt_poison | dt_always);
                    Poison(source, 50);
                    S_StartSound(this, SFX_PLAYER_POISONCOUGH);
                }
                return false;
            case MT_FSWORD_MISSILE:
                damage -= damage >> 2;
                break;

            default:
                break;
        }
    }

    if (game.skill == sk_baby)
        damage >>= 1; // take half damage in trainer mode

    thrust_damage = damage; // 1x: the thrust is computed here, before the armor

    int i, temp;
    // player specific
    if (!(flags & MF_CORPSE))
    {
        // end of game hellslime hack
        if (subsector->sector->special == SS_EndLevelHurt && damage >= health)
            damage = health - 1;

        // 1x p_inter.c:3095 and 3293: thrust is applied first. God mode and
        // invulnerability then ignore damage below 1000, and Boom god mode ignores all of it.
        if ((cheats & CF_GODMODE) || powers[pw_invulnerability])
        {
            if (((cheats & CF_GODMODE) && compat::Get().invul_god) || damage < 1000)
            {
                // Actor::Damage is not reached, so clear the saved thrust damage here.
                ApplyDamageThrust(this, inflictor, source, thrust_damage, dtype);
                thrust_damage = -1;
                return false;
            }
        }

        // doom armor
        temp = armorpoints[armor_field];
        if (temp > 0)
        {
            int saved = int(damage * armorfactor[armor_field] + 0.1f); // 1x: damage/3 and damage/2; the factor 0.333 is a bit short
            if (game.mode == gm_heretic)
            {
                // vanilla Heretic P_DamageMobj: silver shield damage>>1, enchanted shield (damage>>1)+(damage>>2)
                if (armorfactor[armor_field] > 0.6f)
                    saved = (damage >> 1) + (damage >> 2);
                else
                    saved = damage >> 1;
            }

            if (temp <= saved)
            {
                // armor is used up
                saved = temp;
                armorfactor[armor_field] = 0;
            }
            armorpoints[armor_field] -= saved;
            damage -= saved;
        }

        // hexen armor
        float save = toughness;
        for (i = armor_armor; i < NUMARMOR; i++)
            save += float(armorpoints[i]) / 100;
        if (save > 0)
        {
            // armor absorbed some damage
            if (save > 1)
                save = 1;

            // armor deteriorates
            for (i = armor_armor; i < NUMARMOR; i++)
                if (armorpoints[i])
                {
                    armorpoints[i] -=
                        int(damage * ArmorIncrement[pclass][i] / (100 * armorfactor[i]));
                    if (armorpoints[i] <= 2)
                        armorpoints[i] = 0;
                }

            int saved = int(damage * save);
            if (damage > 200)
                saved = int(200 * save);
            damage -= saved;
        }

        PlayerPawn *s = source ? source->Inherits<PlayerPawn>() : NULL;

        // added teamplay and teamdamage
        // (a vanilla demo plays by vanilla rules: players in a cooperative game hurt each other)
        // in a deathmatch without teams everybody has team 0, and is on their own
        if (s && s->player && (s->player->team == player->team) && (player->team || !cv_deathmatch.value) &&
            !cv_teamdamage.value && (s != this) &&
            !(demoplayback && game.mode >= gm_heretic) && !VanillaDoomDemo())
            return false;

        // autosavers
        if (damage >= health && (game.skill == sk_baby || (game.mode == gm_heretic && cv_deathmatch.value)) && !morphTics)
        { // Try to use some inventory health
            P_AutoUseHealth(this, damage - health + 1);
        }

        // pain flash
        player->damagecount += damage;

        pres->SetAnim(presentation_t::Pain);
    }

    if (!Actor::Damage(inflictor, source, damage, dtype))
        return false;
    if (game.mode == gm_heretic && health > 0)
        reactiontime = 0; // vanilla P_DamageMobj: "we're awake now", which also cancels the flame thrower freeze

    // 1x p_inter.c:3494: the player's target is set to the attacker, so that a friend can tell who is
    // hurting the player, and a player under 50% health goes to the front of the friends list
    // (this is also what puts a player into the list at all)
    if (health > 0 && P_MbfAI())
    {
        target = source;
        if (health * 2 < 100) // MT_PLAYER spawnhealth
            mp->ClassMove(this, true);
    }

    // 1x p_inter.c:3512: every hurt-but-alive target rolls its pain chance, the player too.
    // The roll consumes a random number even though the pain animation is shown above.
    if (health > 0 && !(flags & MF_CORPSE))
    {
        const int PLAYER_PAINCHANCE = 255; // MT_PLAYER
        const bool pain = P_Random() < PLAYER_PAINCHANCE && !(eflags & MFE_SKULLFLY);
        // 1x p_inter.c:3536,3625: the "fight back" flag (a bot reads it to reverse its strafe)
        if (pain)
        {
            const bool mbf = P_MbfAI();
            const bool both_friends = target && P_IsFriend(this) && P_IsFriend(target);
            if (compat::JustHitAllowed(mbf, target != NULL, target == source, both_friends))
                eflags |= MFE_JUSTHIT;
        }
    }

    return true;
}

bool Actor::FallingDamage(float v)
{
    v = fabs(v);

    if (!cv_fallingdamage.value || v <= cv_fallingdamage.value)
        return false; // no damage

    int damage = 10000; // automatic death

    if (v <= 35)
        damage = int(6 * (v - cv_fallingdamage.value));

    // damage = 10000;	// always kill 'em
    return Damage(NULL, NULL, damage, dt_crushing);
}

bool PlayerPawn::FallingDamage(float v)
{
    void P_NoiseAlert(Actor * target, Actor * emitter);

    v = fabs(v);

    if (!cv_fallingdamage.value || v <= cv_fallingdamage.value)
        return false; // no damage

    P_NoiseAlert(this, this); // monsters hear the thump

    if (game.mode == gm_hexen)
        return Damage(NULL, NULL, hexen::FallingDamage(fixed_t(v).value(), health), dt_crushing);

    if (v >= 63)
    {
        // automatic death
        return Damage(NULL, NULL, 10000, dt_crushing);
    }

    float dist = v * 16.0f / cv_fallingdamage.value;
    int damage = int((dist * dist) / 10.0 - 24);

    if (v < 39 && damage > health && health != 1)
    { // No-death threshold
        damage = health - 1;
    }

    return Damage(NULL, NULL, damage, dt_crushing);
}

//======================================================
//   Dying
//======================================================

// inflictor is the bullet, source is the one who pulled the trigger ;)
void Actor::Die(Actor *inflictor, Actor *source, int dtype)
{
    // switch physics to inanimate object mode
    eflags &= ~(MFE_INFLOAT | MFE_SKULLFLY | MFE_SWIMMING | MFE_FLY);

    // cream a corpse :)
    if (flags & MF_CORPSE)
    {
        flags &= ~(MF_SOLID | MF_SHOOTABLE);
        height = 0;
        radius = 0;
        return;
    }

    flags |= (MF_CORPSE | MF_DROPOFF); // it's dead now.
    flags &= ~MF_PICKUP;
    // 1x p_inter.c:2173: a dead thing stops floating and chasing in the air. A Doom
    // cacodemon corpse that kept MF_FLOAT still stepped toward its target's height,
    // so it fell 4 units short of the 1.48.18 corpse on the next tic.
    flags &= ~MF_FLOAT;

    // dead target is no more shootable (Heretic and Hexen always, as their P_KillMobj)
    if (!cv_solidcorpse.value || game.mode >= gm_heretic)
        flags &= ~MF_SHOOTABLE;

    // thing death actions
    if (special) // formerly also demanded MF_MONSTER (MT_ZBELL!)
    {
        mp->ExecuteLineSpecial(special, args, NULL, 0, this);
        special = 0;
    }

    // if a player killed a monster, update kills
    if (flags & MF_COUNTKILL)
    {
        PlayerPawn *s;
        if (source && (s = source->Inherits<PlayerPawn>()) && s->player)
        {
            // count for intermission
            s->player->kills++;
        }
        else if (!game.multiplayer)
        {
            // In single-player, attribute the kill to the first (only) player.
            // Monster-vs-monster infighting kills are intentionally counted here so the
            // intermission tally is complete regardless of who delivered the killing blow.
            game.Players.begin()->second->kills++;
        }

        // flags &= ~MF_COUNTKILL; // messes up some ACS scripts
    }
}

bool P_CheckSpecialDeath(DActor *m, int dtype);

void DActor::Die(Actor *inflictor, Actor *source, int dtype)
{
    bool gib_corpse = flags & MF_CORPSE;
    Actor::Die(inflictor, source, dtype);
    // 1x p_inter.c:2231: MBF21 takes the dead monster out of its class list (EN_remove_dead_thinker);
    // before that it stays in, and keeps getting searched
    if (compat::Get().mbf21)
        mp->ClassUpdate(this);

    // 1x p_inter.c:2180: coop helper dogs are replaced after a while
    if (type == MT_DOGS || type == P_HelperType())
        mp->ExtraDogKilled(this);

    // 1x p_inter.c:2209: before version 131 the corpse shrinks here (A_Fall does it from 131 on)
    if (game.mode >= gm_heretic)
    {
        // Heretic and Hexen p_inter.c P_KillMobj: the corpse is a quarter as tall at once, same radius
        // (a gibbed one as well)
        height *= 0.25;
    }
    else if (!gib_corpse && game.demoversion < 131)
    {
        height *= 0.25;
        if (game.demoversion >= 112)
            radius *= 0.9375;
    }

    // Hexen: A_TreeDeath asks whether fire killed the tree (vanilla MF2_FIREDAMAGE on the corpse)
    if (game.mode == gm_hexen && (dtype & dt_TYPEMASK) == dt_heat &&
        (type == MT_ZXMAS_TREE || type == MT_ZSHRUB1 || type == MT_ZSHRUB2))
        special1 = 1;

    // Hexen P_KillMobj: a destructible tree is 24 high from the moment it dies
    if (game.mode == gm_hexen && type == MT_TREEDESTRUCTIBLE && !gib_corpse)
        height = fixed_t(24);

    if (gib_corpse)
    {
        if (flags & MF_NOBLOOD)
            Remove();
        else
        {
            SetState(S_GIBS);
            pres->SetAnim(presentation_t::Death3);
            S_StartSound(this, sfx_gib); // lets have a neat 'crunch' sound!
        }

        return;
    }

    if (type != MT_SKULL)
        flags &= ~MF_NOGRAVITY;

    // added:22-02-98: remember who exploded the barrel, so that the guy who
    //                 shot the barrel which killed another guy, gets the frag!
    //                 (source is passed from barrel to barrel also!)
    // Vanilla Doom knows only who hit the barrel earlier: a barrel blown up at once angers nobody.
    if ((type == MT_BARREL || type == MT_POD) && source)
        owner = VanillaDoomDemo() ? target : source;

    // special deaths based on damage type (burning, freezing...)
    if (dtype)
    {
        if (P_CheckSpecialDeath(this, dtype))
            return;
    }

    if (((game.mode < gm_heretic && health < -info->spawnhealth) ||
         (game.mode >= gm_heretic && health < -(info->spawnhealth >> 1))) &&
        info->xdeathstate)
    {
        SetState(info->xdeathstate);
        pres->SetAnim(presentation_t::Death2);
    }
    else if (game.mode == gm_hexen && type == MT_FIREDEMON && pos.z <= floorz + 2 && info->xdeathstate)
    {
        // Hexen P_KillMobj: a fire demon that dies on the ground takes its xdeath (it would stay in its fall state)
        SetState(info->xdeathstate);
        pres->SetAnim(presentation_t::Death2);
    }
    else
    {
        SetState(info->deathstate);
        pres->SetAnim(presentation_t::Death1);
    }
    // Normally, A_Fall or A_NoBlocking follow the deathstate and make the thing a nonsolid corpse

    tics -= P_Random() & 3;

    if (tics < 1)
        tics = 1;

    // 1x P_KillMobj spawns the Doom drops here, at the death position
    if (game.mode < gm_heretic)
        DropDoomItems(this);
}

void PlayerPawn::Die(Actor *inflictor, Actor *source, int dtype)
{
    attacker = source;

    // start playing death anim. sequence
    const bool doom_family = game.mode != gm_heretic && game.mode != gm_hexen;
    // 1x p_inter.c:2351: the gib death needs health below -spawnhealth (MT_PLAYER: 100)
    if (doom_family ? health < -100 : health < -maxhealth >> 1)
        pres->SetAnim(presentation_t::Death2);
    else
        pres->SetAnim(presentation_t::Death1);

    // TODO the player death sounds!

    if (!source && (flags & MF_CORPSE))
    {
        // a corpse crushed to giblets: no death message, and the body may no longer have a player
    }
    else if (!source)
    {
        // environment kills
        int w = specialsector;
        const char *str = text[TXT_DEATHMSG_SPECUNKNOW];

        // A trick-constructed pawn leaves subsector null. A voodoo doll copies
        // specialsector and then drops the link. Either one segfaults here.
        if ((w & SS_DAMAGEMASK) && subsector && subsector->sector)
        {
            sector_t *sec = subsector->sector;
            if (sec->damage <= 5)
                str = text[TXT_DEATHMSG_NUKE];
            else if (sec->damage <= 10)
                str = text[TXT_DEATHMSG_HELLSLIME];
            else
                str = text[TXT_DEATHMSG_SUPHELLSLIME];
        }

        player->SetMessage(va(str, player->name.c_str()));

        // count environment kills against you (you fragged yourself!)
        game.gtype->Frag(player, player);
    }
    else if (!(flags & MF_CORPSE))
        source->Killed(this, inflictor); // you can kill 'em only once!

    const bool was_corpse = flags & MF_CORPSE;
    if (!was_corpse && player)
        player->feats.died++;
    Actor::Die(inflictor, source, dtype);
    if (!was_corpse && player && player->mp == mp)
    {
        const PlayerPawn *by = source ? source->Inherits<PlayerPawn>() : NULL;
        mp->AssaultFell(player, by ? by->player : NULL);
    }

    // 1x p_inter.c:2365: P_KillMobj randomises the death state tics for every victim, the player
    // included. The player's death animation is not state driven here, but the roll stays.
    // (Heretic's lava inflictor gives a flame death, which returns before the roll.)
    // Heretic p_inter.c P_DamageMobj: a fire inflictor, or a Phoenix rod blast that did over 25 and left the
    // health above -50, burns the player; P_KillMobj starts the flame death and returns before the roll.
    bool flame_death = false;
    if (game.mode == gm_heretic && inflictor && morphTics == 0)
    {
        DActor *id = inflictor->Inherits<DActor>();
        const mobjtype_t it = id ? id->type : MT_NONE;
        // the vanilla mobjinfo entries with MF2_FIREDAMAGE
        flame_death = it == MT_VOLCANOBLAST || it == MT_VOLCANOTBLAST || it == MT_PHOENIXFX2 ||
                      it == MT_SRCRFX1 || it == MT_MNTRFX1 || it == MT_MNTRFX2 || it == MT_MNTRFX3 ||
                      (it == MT_PHOENIXFX1 && health > -50 && die_damage > 25);
    }
    // Hexen P_DamageMobj: a fire inflictor kills the player in a flame death when it leaves the health above -50 after
    // a hit over 25; P_KillMobj starts the burn death and returns before the roll
    if (game.mode == gm_hexen && morphTics == 0 && hexen::FlameDeath((dtype & dt_TYPEMASK) == dt_heat, die_health, die_damage))
        flame_death = true;
    // vanilla Hexen burning death: S_PLAY_?_FDTH1, 2 and 3 take 14 tics, then A_Scream. Only a fourth weapon leaves
    // the health at -100 or less here, where A_Scream draws one of three screams.
    if (!was_corpse && game.mode == gm_hexen && flame_death && health <= -100)
        scream_tics = 14;
    if (!was_corpse && game.mode == gm_heretic && (lava_hit || flame_death) && morphTics == 0)
    {
        burn_phase = 1; // S_PLAY_FDTH1..18
        burn_tics = 81;
    }
    if (!was_corpse && !(game.mode == gm_heretic && (lava_hit || flame_death) && morphTics == 0) &&
        !(game.mode == gm_hexen && flame_death))
    {
        // vanilla Hexen P_KillMobj: the extreme death of a player below -50 starts with A_Scream, which draws one of
        // three screams when the health is -100 or less (a falling splat draws nothing)
        const bool hexen_xdeath = game.mode == gm_hexen && morphTics == 0 && health < -50;
        if (hexen_xdeath && health <= -100 && vel.z > -39)
            P_Random();
        const int roll = P_Random() & 3;
        // only the fighter's extreme death states pop the skull
        if (hexen_xdeath && pclass == PCLASS_FIGHTER)
            skullpop_tics = 5 - roll < 1 ? 1 : 5 - roll;
        if (game.mode == gm_heretic && health < -(info->spawnhealth >> 1) && info->xdeathstate)
        {
            // vanilla P_KillMobj runs the extreme death states: XDIE1 lasts 5 - roll tics, then
            // A_SkullPop (which uses P_Random) pops the head. The pawn is not state driven here.
            skullpop_tics = 5 - roll < 1 ? 1 : 5 - roll;
        }
        if (doom_family)
        {
            // 1x A_Fall (p_enemy.c:4231) runs when the death animation reaches its third state:
            // after (first state tics - roll) + second state tics.  Doom player death states are
            // 10, 10 (gib 5, 5), the first state's tics at least 1.
            const int base = (health < -100) ? 5 : 10;
            falltics = (base - roll < 1 ? 1 : base - roll) + base;
        }
    }

    // dead guy attributes
    powers[pw_flight] = 0;
    powers[pw_weaponlevel2] = 0;
    if (!was_corpse && cv_deathmatch.value && cv_fragsweaponfalling.value)
        LeaveWeapon();
    DropWeapon(); // put weapon away

    // A corpse stays in the morphed body. Freezing the timer stops UndoMorph from
    // giving the corpse its old health and weapon when the chicken timer runs out.
    if (morphTics > 0)
        morphTics = -morphTics;

    // (since A_Fall is not called for PlayerPawns)
    // actor is on ground, it can be walked over
    if (!cv_solidcorpse.value)
    {
        flags &= ~MF_SOLID;
        // vanilla Heretic and Hexen P_KillMobj: every corpse, the player's too, is a quarter as tall at once
        if (!was_corpse && game.mode >= gm_heretic)
            height >>= 2;
    }
    else
    {
        height >>= 2;
        radius -= (radius >> 4);
        health = maxhealth >> 1;
    }

    // 1x p_inter.c P_KillMobj: before v1.31 the corpse is shrunk here, the player
    // included. Height is quartered; from v1.12 the radius loses a sixteenth too.
    // A tall corpse is blocked by a two-sided step that the short one slides along.
    if (!was_corpse && !cv_solidcorpse.value && doom_family && game.demoversion < 131)
    {
        height >>= 2;
        if (game.demoversion >= 112)
            radius -= (radius >> 4);
    }

    // So change this if corpse objects
    // are meant to be obstacles.

    // TODO Player flame and ice death, use DECORATE

    if ((dtype & dt_TYPEMASK) == dt_heat)
    {
        // Player flame death
        S_StartSound(this, info->burndeathsound);
        // pres->SetAnim(presentation_t::Burn);
        //  SetState(S_PLAY_FDTH1);
        //  SetState(S_PLAY_F_FDTH1);
        //  SetState(S_PLAY_C_FDTH1);
        //  SetState(S_PLAY_M_FDTH1);
        return;
    }
    else if ((dtype & dt_TYPEMASK) == dt_cold)
    {
        // Player ice death
        // TODO flags |= MF_ICECORPSE;
        // pres->SetAnim(presentation_t::Ice);
        // SetState(S_FPLAY_ICE);
        // SetState(S_CPLAY_ICE);
        // SetState(S_MPLAY_ICE);
        // SetState(S_PIG_ICE);
    }
}

/// set up a poisoning
void PlayerPawn::Poison(Actor *culprit, int poison)
{
    if ((cheats & CF_GODMODE) || powers[pw_invulnerability])
        return;

    poisoncount += poison;
    attacker = culprit;
    if (poisoncount > 100)
        poisoncount = 100;
}

/*
#ifdef thatsbuggycode
//
//  Tell each supported thing to check again its position,
//  because the 'base' thing has vanished or diminished,
//  the supported things might fall.
//
//added:28-02-98:
void P_CheckSupportThings (Actor* mobj)
{
  fixed_t   supportz = mobj->z + mobj->height;

  while ((mobj = mobj->supportthings))
    {
      // only for things above support thing
      if (mobj->z > supportz)
    mobj->eflags |= MF_CHECKPOS;
    }
}


//
//  If a thing moves and supportthings,
//  move the supported things along.
//
//added:28-02-98:
void P_MoveSupportThings (Actor* mobj, fixed_t xmove, fixed_t ymove, fixed_t zmove)
{
  fixed_t   supportz = mobj->z + mobj->height;
  Actor    *mo = mobj->supportthings;

  while (mo)
    {
      //added:28-02-98:debug
      if (mo==mobj)
        {
      mobj->supportthings = NULL;
      break;
        }

      // only for things above support thing
      if (mobj->z > supportz)
        {
      mobj->eflags |= MF_CHECKPOS;
      mobj->px += xmove;
      mobj->py += ymove;
      mobj->pz += zmove;
        }

      mo = mo->supportthings;
    }
}


//
//  Link a thing to it's 'base' (supporting) thing.
//  When the supporting thing will move or change size,
//  the supported will then be aware.
//
//added:28-02-98:
void P_LinkFloorThing(Actor*   mobj)
{
    Actor*     mo;
    Actor*     nmo;

    // no supporting thing
    if (!(mo = mobj->floorthing))
        return;

    // link mobj 'above' the lower mobjs, so that lower supporting
    // mobjs act upon this mobj
    while ( (nmo = mo->supportthings) &&
            (nmo->z<=mobj->z) )
    {
        // dont link multiple times
        if (nmo==mobj)
            return;

        mo = nmo;
    }
    mo->supportthings = mobj;
    mobj->supportthings = nmo;
}


//
//  Unlink a thing from it's support,
//  when it's 'floorthing' has changed,
//  before linking with the new 'floorthing'.
//
//added:28-02-98:
void P_UnlinkFloorThing(Actor*   mobj)
{
  Actor*     mo;

  if (!(mo = mobj->floorthing))      // just to be sure (may happen)
    return;

  while (mo->supportthings)
    {
      if (mo->supportthings == mobj)
        {
      mo->supportthings = NULL;
      break;
        }
      mo = mo->supportthings;
    }
}
#endif
*/


// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: g_actor.cpp 526 2008-01-22 23:28:24Z smite-meister $
//
// Copyright (C) 1993-1996 by id Software, Inc.
// Copyright (C) 1998-2008 by DooM Legacy Team.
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
/// \brief Actor class implementation.

#include "friction.h"
#include "g_actor.h"
#include "parity_trace.h"

#include "command.h"
#include "cvars.h"
#include "doomdef.h"

#include "g_decorate.h"
#include "g_game.h"
#include "p_pspr.h"
#include "g_input.h"
#include "g_map.h"
#include "g_mapinfo.h"
#include "g_pawn.h"
#include "g_player.h"
#include "g_team.h"
#include "p_enemy.h"
#include "compat.h" // #defines

#include "p_maputl.h"
#include "p_spec.h"

#include "hardware/md3.h"
#include "r_sprite.h"

#include "r_splats.h"
#include "s_sound.h"
#include "sounds.h"

#include "m_random.h"
#include "tables.h"

/*!
  \defgroup g_thing The Doom mapthing system

  These data structures are used to define the Doom mapthing system,
  including the monster AI.
*/

/*!
  \defgroup g_actor Common types of Actors

  Certain types of Actors appear throughout the code.
*/

/*!
  \page actor_monster Monster
  \ingroup g_actor
  Basic monster, e.g. a Doom imp.
  Has typically the flags MF_SOLID | MF_SHOOTABLE | MF_COUNTKILL and the flags2 MF2_PUSHWALL |
  MF2_MCROSS.
*/

/*!
  \page actor_floater Floater
  \ingroup g_actor
  Floating monster, e.g. a cacodemon.
  Has the flags MF_FLOAT | MF_DROPOFF | MF_NOGRAVITY in addition to the normal @ref actor_monster
  flags. In DActor::P_Move, if it encounters a wall with an opening during its move, it will try to
  float vertically towards the opening and set the flag MFE_INFLOAT. If it has a target, during
  ZMovement it will float towards it in the vertical direction unless MFE_INFLOAT is on.
*/

/*!
  \page actor_missile Missile
  \ingroup g_actor
  Moving projectile, e.g. a rocket. Often does damage. Definition: has the flag MF_MISSILE.<br/>
  Usually also has the flags MF_DROPOFF | MF_NOBLOCKMAP | MF_NOGRAVITY<br/>
  and the flags2 MF2_NOTELEPORT | MF2_IMPACT | MF2_PCROSS.<br/>
  Many flags only make sense if they are combined with MF_MISSILE... TODO explain

  MF2_SEEKERMISSILE homes towards its target. If reflected from a MF2_REFLECTIVE target, owner
  becomes target and v.v.

  When a missile Touch:es an Actor and explodes, the Actor is stored in its target field.
  Since missiles use different action functions than monsters, they also use their sounds a little
  differently. seesound: launch, painsound: floor/wall bounce, deathsound: explosion/hit,
  activesound: may be used through A_ActiveSound (since missiles rarely A_Chase)
*/

/*!
  \page actor_item Pickup
  \ingroup g_actor
  Item that can be picked up by the players, e.g. a health bonus. Definition: has the flag
  MF_SPECIAL. Often also has the flags MF_COUNTITEM and MF2_FLOATBOB.
*/

/*!
  \page actor_floatbob Floatbob
  \ingroup g_actor
  MF2_FLOATBOB makes the item smoothly bob up and down: pos.z = floorz + special1 + 8*sin(2pi *
  reactiontime / 64), where reactiontime is incremented each tic.
*/

//===========================================================
//             Actor class implementation
//===========================================================

IMPLEMENT_CLASS(Actor, Thinker);

Actor::~Actor()
{
    if (parity_trace_armed)
        ParityTrace_Forget(this);
    if (cclass >= 0 && mp)
        mp->ClassRemove(this);
    if (pres)
        delete pres; // delete the presentation object too
}

/// trick constructor
Actor::Actor()
{
    // CONS_Printf("actor trick-constr. called\n");
    mp = NULL;

    pres = NULL;
    snext = sprev = bnext = bprev = NULL;
    subsector = NULL;

    floorz = ceilingz = dropoffz = 0;
    tipcount = 0;
    is_drowning = false;
    touching_sectorlist = NULL;
    spawnpoint = NULL;

    yaw = pitch = 0;

    flags = flags2 = flags3 = eflags = 0;
    bot_holds = 0;

    special = tid = 0;
    args[0] = args[1] = args[2] = args[3] = args[4] = 0;

    owner = target = lastenemy = tracer = NULL;

    reactiontime = 0;
    floorclip = 0;
    team = 0;

    // net stuff
    mNetFlags.set(Ghostable);
}

///  Normal constructor
Actor::Actor(fixed_t nx, fixed_t ny, fixed_t nz) : Thinker(), pos(nx, ny, nz)
{
    // NOTE Map *mp is not yet set! This means you can't call functions which use it!
    pres = NULL;
    snext = sprev = bnext = bprev = NULL;
    subsector = NULL;
    floorz = ceilingz = dropoffz = 0;
    tipcount = 0;
    is_drowning = false;
    touching_sectorlist = NULL;
    spawnpoint = NULL;

    yaw = pitch = 0;

    // NOTE some attributes left uninitialized here!
    flags = flags2 = flags3 = eflags = 0;
    bot_holds = 0;

    special = tid = 0;
    args[0] = args[1] = args[2] = args[3] = args[4] = 0;

    owner = target = lastenemy = tracer = NULL;

    reactiontime = 0;
    floorclip = 0;
    team = 0;

    // net stuff
    mNetFlags.set(Ghostable);
}

//===========================================================
//                     Actor netcode
//===========================================================

TNL_IMPLEMENT_NETOBJECT(Actor);
TNL_IMPLEMENT_NETOBJECT(DActor);

#define ACTOR_AR 8 // angle resolution for netcode (in bits)

/// This is called on clients when a new Actor comes into scope
bool Actor::onGhostAdd(class GhostConnection *c)
{
    CONS_Printf("Adding a %s.\n", Type()->name);
    return true;
}

/// This is called on clients when an Actor leaves scope
void Actor::onGhostRemove()
{
    CONS_Printf("Removing a %s.\n", Type()->name);
    // NOTE: The Actor is automatically deleted after this func by TNL, not by Map::PointerCleanup.
    // This is why ghosts cannot have pointers to other ghosts
}

// packUpdate / unpackUpdate are the TNL ghost-sync methods.  They use
// TNL::BitStream* directly and are never invoked in stub builds.  Guard them
// so stub compilation succeeds; the ISerializer-based serialize() below is
// the build-agnostic equivalent.
#ifndef TNL_STUB_BUILD

/// This is the function the server uses to ghost Actor data to clients.
U32 Actor::packUpdate(GhostConnection *c, U32 mask, class BitStream *stream)
{
    if (isInitialUpdate())
    {
        mask = M_EVERYTHING;
    }

    // check which states need to be updated, and write updates
    if (stream->writeFlag(mask & M_MOVE))
    {
        // as often as possible
        pos.Pack(stream);
        vel.Pack(stream);
        stream->writeInt(yaw >> (32 - ACTOR_AR), ACTOR_AR); // we do not need full resolution
        stream->writeInt(pitch >> (32 - ACTOR_AR), ACTOR_AR);
    }

    // Force animation updates for animating player pawns
    if (dynamic_cast<PlayerPawn*>(this) && pres && dynamic_cast<spritepres_t*>(pres) &&
        static_cast<spritepres_t*>(pres)->GetAnim() != presentation_t::Idle)
        mask |= M_ANIM;

    // NOTE: here we are in fact transferring presentation_t data.
    // Decided not to make presentation_t a NetObject of its own, since
    // it is always associated with an Actor and this is simpler.

    if (stream->writeFlag(mask & M_PRES))
    {
        // very rarely
        // send over model/sprite info (mobjinfo/modeltype, color, drawing flags)
        pres->Pack(*stream);
        mask &= ~M_ANIM; // it's already included here
    }

    if (stream->writeFlag(mask & M_ANIM))
    {
        // often
        // send over animation sequence and interpolation / state
        pres->PackAnim(*stream);
    }

    if (isInitialUpdate())
    {
        // map number (only needed on initial update)
        stream->write(mp->info->mapnumber);
    }

    // TODO floorclip, team

    // the return value from packUpdate can set which states still
    // need to be updated for this object.
    return 0;
}

/// the clientside pair of packUpdate
void Actor::unpackUpdate(GhostConnection *connection, BitStream *stream)
{
    // NOTE: the unpackUpdate function must be symmetrical to packUpdate
    if (stream->readFlag()) // M_MOVE
    {
        // movement data
        apos.Unpack(stream); // NOTE: unpacked to apos, not pos! then we interpolate...
        avel.Unpack(stream);
        yaw = stream->readInt(ACTOR_AR); // we do not need full resolution
        pitch = stream->readInt(ACTOR_AR);
    }

    if (stream->readFlag()) // M_PRES
    {
        // get model/sprite info (mobjinfo/modeltype, color)
        // TODO read presentation type, create it
        if (pres)
            delete pres;
        pres = new spritepres_t(*stream);
    }

    if (stream->readFlag()) // M_ANIM
    {
        // get animation sequence and interpolation
        pres->UnpackAnim(*stream);
    }

    if (isInitialUpdate())
    {
        PlayerPawn *p = Inherits<PlayerPawn>();

        if (p)
            CONS_Printf("ssss");

        // map number (only needed on initial update)
        int temp;
        stream->read(&temp);
        MapInfo *m = game.FindMapInfo(temp);
        if (!m)
            I_Error("Got a ghosted Actor for an unknown map %d!", temp);

        // if (!m->me) I_Error("Got a ghosted Actor for an inactive map %d!", temp);

        // cppcheck-suppress nullPointerRedundantCheck -- I_Error does not return
        if (!m->me)
            if (!m->Activate(NULL)) // clientside map activation
                I_Error("Crap!\n");

        pos = apos;
        vel = avel;
        m->me->SpawnActor(this, 0); // link the ghost to the correct Map
    }
}

#else
U32 Actor::packUpdate(GhostConnection *c, U32 mask, BitStream *stream)
{
    return 0;
}
void Actor::unpackUpdate(GhostConnection *c, BitStream *stream)
{
}
#endif

/// ISerializer-based serialization (TNL-independent)
void Actor::serialize(DoomLegacy::ISerializer &s, Uint32 mask)
{
    if (s.isWriting())
    {
        // Writing: pack data using ISerializer
        if (mask & M_MOVE)
        {
            // as often as possible
            pos.Pack(s);
            vel.Pack(s);
            // Write only the high ACTOR_AR bits of yaw/pitch
            // ISerializer doesn't have writeInt, so we write full 32 bits
            // (less efficient than BitStream but compatible)
            s.write(static_cast<uint32_t>(yaw >> (32 - ACTOR_AR)));
            s.write(static_cast<uint32_t>(pitch >> (32 - ACTOR_AR)));
        }

        // TODO: M_PRES and M_ANIM would need presentation serialization
        // For now, just handle M_MOVE which is the most critical

        // TODO: floorclip, team, etc.
    }
    else
    {
        // Reading: unpack data using ISerializer
        if (mask & M_MOVE)
        {
            // movement data
            apos.Unpack(s);
            avel.Unpack(s);
            // Read the value and shift back to full angle
            // BitStream reads only ACTOR_AR bits, ISerializer reads 32 bits
            yaw = static_cast<angle_t>(s.readUInt32() << (32 - ACTOR_AR));
            pitch = static_cast<angle_t>(s.readUInt32() << (32 - ACTOR_AR));
        }
    }
}

/// ISerializer-based deserialization (TNL-independent)
void Actor::deserialize(DoomLegacy::ISerializer &s)
{
    // Deserialize with full mask (M_EVERYTHING)
    serialize(s, M_MOVE);
    // TODO: handle M_PRES and M_ANIM when presentation serialization is added
}

/// Interpolate movement
//===========================================================
//              Rest of Actor implementation
//===========================================================

// NULLs pointers to objects that will be deleted soon
void Actor::CheckPointers()
{
    if (owner && (owner->eflags & MFE_REMOVE))
    {
        stale_owner_pos = owner->pos;
        stale_owner_height = owner->height;
        owner = NULL;
        owner_removed = true;
    }

    if (target && (target->eflags & MFE_REMOVE))
        target = NULL;

    if (lastenemy && (lastenemy->eflags & MFE_REMOVE))
        lastenemy = NULL;

    if (tracer && (tracer->eflags & MFE_REMOVE))
        tracer = NULL;
}

// detaches the Actor from the Map
void Actor::Detach()
{
    if (tid)
    {
        mp->RemoveFromTIDmap(this);
        tid = 0;
    }

    UnsetPosition(true); // blockmap and sector links

    // free up the spawnpoint
    if (spawnpoint && spawnpoint->mobj == this)
    {
        spawnpoint->mobj = NULL;
        spawnpoint = NULL;
    }

    owner = target = lastenemy = tracer = NULL;

    // stop any playing sound
    S.Stop3DSound(this);

    mp->ClassRemove(this);
    eflags |= MFE_REMOVE; // so that pointers to it will be NULLed
    mp->DetachThinker(this);
}

// Lazy delete: Memory freed only after pointers to this object
// have been NULLed in Map::RunThinkers()
void Actor::Remove()
{
    if (P_LineTarget == this)
        P_LineTarget = NULL;

    if (mp == NULL)
    {
        // should not happen
        delete this;
        return;
    }

    if (eflags & MFE_REMOVE)
        return; // already marked for removal

    mp->ClassRemove(this); // 1x P_RemoveThinker: out of the class list at once

    if (tid)
        mp->RemoveFromTIDmap(this);

    // unlink from sector and block lists
    UnsetPosition(true);

    // free up the spawnpoint
    if (spawnpoint && spawnpoint->mobj == this)
        spawnpoint->mobj = NULL;

    // stop any playing sound
    S.Stop3DSound(this);

    // remove it from active Thinker list, add it to the removal list
    eflags |= MFE_REMOVE;
    mp->RemoveThinker(this);
}

void Actor::Think()
{
    // check possible sector water content, set water eflags, cause splashes on ffloors
    CheckWater();

    // XY movement
    xy_blocked_by_thing = false;
    if (vel.x != 0 || vel.y != 0)
    {
        XYMovement();
    }
    else
    {
        // MBF: a touchy thing that has come to rest arms itself (1x p_mobj.c:2560)
        if ((flags3 & MF3_TOUCHY) && P_MbfAI() &&
            compat::ArmsAtRest(0, 0, P_ActorSentient(this)))
            eflags |= MFE_ARMED;

        if (eflags & MFE_BLASTED)
        {
            // Reset to not blasted when xy-speed is gone
            eflags &= ~MFE_BLASTED;
            // if (!(flags & MF_ICECORPSE)) TODO ICECORPSE?
            //   flags2 &= ~MF2_SLIDE;
        }

        if (eflags & MFE_SKULLFLY)
        {
            // the actor slammed into something
            eflags &= ~MFE_SKULLFLY;
            vel.z = 0;
            // 1x p_mobj.c:642: Doom returns to the spawn state here, before z movement.
            if (DActor *da = Inherits<DActor>())
                da->SetState(game.mode >= gm_heretic ? da->info->seestate : da->info->spawnstate);
        }
    }

    eflags &= ~(MFE_JUSTHITFLOOR | MFE_JUSTHITCEILING);

    if (flags2 & MF2_FLOATBOB)
    {
        // Floating item bobbing motion (maybe move to DActor::Think ?)
        pos.z = floorz + FloatBobOffsets[(reactiontime++) & 63]; // floating height is added later
    }
    else if ((game.mode < gm_heretic && !(eflags & MFE_ONGROUND)) || (pos.z != floorz) || vel.z != 0 ||
             (game.mode == gm_hexen && xy_blocked_by_thing)) // vanilla Hexen: BlockingMobj
    {
        // Heretic and Hexen run z movement only off the floor or with z momentum, so a floating
        // monster standing on the floor does not drift towards its target
        // time to fall...
        // 1x p_mobj.c:2450: Doom players (MF2_PASSMOBJ) check for a thing they stand on first.
        // Vanilla Heretic: any MF2_PASSMOBJ mover checks for a thing under its fake z movement and
        // simply skips its z movement then (it does not snap onto the thing).
        bool h_onmo = false;
        if (game.mode == gm_heretic && (!(flags & MF_CORPSE) || heretic_corpse_passmobj)) // P_KillMobj clears MF2_PASSMOBJ, G_CheckSpot sets it again on a corpse that was replaced
        {
            if (Inherits<PlayerPawn>())
                h_onmo = true;
            else if (DActor *da = Inherits<DActor>())
            {
                // the vanilla Heretic MF2_PASSMOBJ things (no missile has it)
                switch (da->type)
                {
                    case MT_POD: case MT_CHICKEN: case MT_MUMMY: case MT_MUMMYLEADER:
                    case MT_MUMMYGHOST: case MT_MUMMYLEADERGHOST: case MT_BEAST: case MT_SNAKE:
                    case MT_HHEAD: case MT_CLINK: case MT_WIZARD: case MT_IMP: case MT_IMPLEADER:
                    case MT_HKNIGHT: case MT_KNIGHTGHOST: case MT_SORCERER1: case MT_SORCERER2:
                    case MT_MINOTAUR:
                        h_onmo = true;
                        break;
                    default:
                        break;
                }
            }
        }
        // 1x p_mobj.c:1939: before EV_legacy 131 a Doom player does not look for a
        // thing to stand on. A vanilla demo leaves EV_legacy at 0, so the player
        // falls past a monster on the floor below instead of landing on its head.
        const bool doom_stand_on_thing = game.mode < gm_heretic && game.demoversion >= 131;
        Actor *onmo = ((((doom_stand_on_thing || game.mode == gm_hexen) &&
                         (game.mode != gm_hexen || !(flags & MF_CORPSE))) && Inherits<PlayerPawn>()) || h_onmo) // Hexen P_KillMobj clears MF2_PASSMOBJ
                          ? CheckOnMobj()
                          : NULL;
        if (onmo && h_onmo)
        {
            PlayerPawn *pp = Inherits<PlayerPawn>();
            if (pp && vel.z < 0)
            {
                eflags |= MFE_ONMOBJ;
                h_onmobj = true;
                vel.z = 0;
            }
            if (pp && (onmo->Inherits<PlayerPawn>() ||
                       (onmo->Inherits<DActor>() && onmo->Inherits<DActor>()->type == MT_POD)))
            {
                vel.x = onmo->vel.x;
                vel.y = onmo->vel.y;
                if (onmo->pos.z < onmo->floorz)
                {
                    pos.z += onmo->floorz - onmo->pos.z;
                    onmo->pos.z = onmo->floorz;
                }
            }
        }
        else if (onmo)
        {
            fixed_t head = onmo->Top();
            if (head - pos.z <= fixed_t(24))
            {
                PlayerPawn *pp = Inherits<PlayerPawn>();
                if (pp->player)
                {
                    pp->player->viewheight -= head - pos.z;
                    pp->player->deltaviewheight =
                        (cv_viewheight.value - pp->player->viewheight) >> 3;
                }
                pos.z = head;
                eflags |= MFE_ONMOBJ;
            }
            vel.z = 0;
        }
        else
        {
            // Hexen: a dead player no longer has MF2_PASSMOBJ, so the thinker never clears the MF2_ONMOBJ it
            // got standing on a thing, and the corpse keeps its friction while it falls
            const bool stale_onmobj = game.mode == gm_hexen && (flags & MF_CORPSE) && Inherits<PlayerPawn>() &&
                                      (eflags & MFE_ONMOBJ);
            eflags &= ~MFE_ONMOBJ;
            // vanilla Doom moves nothing that rests on the floor, so a lost soul there does not rise to its target
            if (!VanillaDoomDemo() || pos.z != floorz || vel.z != 0)
                ZMovement();
            if (stale_onmobj)
                eflags |= MFE_ONMOBJ;
            // vanilla Heretic and Hexen enter the crash state on any z movement at the floor, falling or not
            // (a frozen Hexen corpse does not)
            if (game.mode >= gm_heretic && (flags & MF_CORPSE) && !(flags & MF_ICECORPSE) && Feet() <= floorz)
                eflags |= MFE_JUSTHITFLOOR;
        }
    }

    // MBF: objects at rest hanging halfway off a ledge slide off it (1x p_mobj.c:2556-2578).
    // 1x does this only when the thing needs no z movement (z == floorz, no z momentum).
    if (P_MbfAI() && !(flags2 & MF2_FLOATBOB) && pos.z == floorz && vel.z == 0 && vel.x == 0 &&
        vel.y == 0 && !P_ActorSentient(this))
    {
        if (cv_mbf_falloff.value && pos.z > dropoffz && !(flags & MF_NOGRAVITY))
            ApplyTorque();
        else
        {
            eflags &= ~MFE_FALLING;
            tipcount = 0;
        }
    }
}

/// 1x P_GetFriction (p_map.c:316): the stickiest friction of the sectors and 3D floors whose floor
/// the thing is on (high value = ice) and the move factor of that sector.  \p mf gets the factor.
float Actor::GetSectorFriction(float &mf) const
{
    extern int variable_friction;
    extern float normal_friction;
    mf = 1.0f;

    if (!friction::VariesWithSector(variable_friction != 0, compat::Get().mbf, compat::Get().boom,
                                    const_cast<Actor *>(this)->Inherits<PlayerPawn>() != NULL,
                                    (flags & (MF_NOCLIPLINE | MF_NOGRAVITY)) != 0))
        return normal_friction;

    const float NONE = 1e30f;
    float best = NONE;
    fixed_t top = pos.z + height;

    for (msecnode_t *node = touching_sectorlist; node; node = node->m_tnext)
    {
        sector_t *sec = node->m_sector;
        bool water = sec->heightsec >= 0;
        fixed_t modelfloor = water ? mp->sectors[sec->heightsec].floorheight : fixed_t(0);

        if (friction::OnSectorFloor(pos.z.value(), sec->FloorAt(pos.x, pos.y).value(), compat::Get().mbf,
                                    water, modelfloor.value()) &&
            sec->friction < best)
        {
            best = sec->friction;
            mf = sec->movefactor;
        }

        // also check if any 3D floor has friction
        for (ffloor_t *ff = sec->ffloors; ff; ff = ff->next)
            if (friction::OnFFloor(pos.z.value(), ff->topheight->value(), top.value(),
                                   ff->bottomheight->value()))
            {
                sector_t *fs = &mp->sectors[ff->secnum];
                if (fs->friction < best)
                {
                    best = fs->friction;
                    mf = fs->movefactor;
                }
            }
    }

    return best == NONE ? friction::AIR_FRICTION : best; // not touching a floor: air friction
}

float Actor::SectorFriction() const
{
    float mf;
    return GetSectorFriction(mf);
}

// returns the value by which the x,y
// movements are multiplied to add to player movement.
float normal_friction = 0.90625f; // 0xE800

float Actor::GetMoveFactor()
{
    extern int variable_friction;
    float mf = 1.0f;

    // less control if not onground.
    bool onground = (pos.z <= floorz) || (eflags & (MFE_ONMOBJ | MFE_FLY)) || h_onmobj;

    if (game.mode < gm_heretic && compat::Get().boom && variable_friction && onground &&
        !(flags & (MF_NOGRAVITY | MF_NOCLIPLINE))) // vanilla Heretic and Hexen have no variable floor friction
    {
        float frict = GetSectorFriction(mf);

        // If the floor is icy or muddy, it's harder to get moving. This is where
        // the different friction factors are applied to 'trying to move'. In
        // Actor::XYFriction, the friction factors are applied as you coast and slow down.

        if (frict < normal_friction) // sludge
        {
            // phares 3/11/98: you start off slowly, then increase as
            // you get better footing
            const float MORE_FRICTION_MOMENTUM = 0.22888f; // 15000  // mud factor based on momentum

            float momentum = P_AproxDistance(vel.x, vel.y).Float();

            if (momentum < MORE_FRICTION_MOMENTUM)
                mf *= 0.125;
            else if (momentum < 2 * MORE_FRICTION_MOMENTUM)
                mf *= 0.25;
            else if (momentum < 4 * MORE_FRICTION_MOMENTUM)
                mf *= 0.5;
        }
    }

    if (eflags & MFE_UNDERWATER)
    {
        // half forward speed when waist under water
        // a little better grip if feet touch the ground
        if (onground)
            mf = 0.5 * (mf + 0.5);
        else
            mf = 0.5; // swimming
    }
    else if (!onground)
    {
        // allow very small movement while in air for playability
        mf = 0.125;
    }

    return mf;
}

/// Handles horizontal movement
void Actor::XYMovement()
{
    extern int variable_friction;
    const fixed_t MAXMOVE = 30;

    // vanilla Heretic reads the sector special once, before the moves, for both the wind and the friction
    xy_lowfriction = (game.mode == gm_heretic) && subsector && (subsector->sector->special & SS_friction);

    // vanilla Heretic p_mobj.c P_XYMovement: wind pushes before the speed limit
    if (game.mode == gm_heretic && (flags2 & MF2_WINDTHRUST) && subsector &&
        (vel.x != 0 || vel.y != 0))
    {
        vel.x += subsector->sector->wind_x;
        vel.y += subsector->sector->wind_y;
    }

    if (vel.x > MAXMOVE)
        vel.x = MAXMOVE;
    else if (vel.x < -MAXMOVE)
        vel.x = -MAXMOVE;

    if (vel.y > MAXMOVE)
        vel.y = MAXMOVE;
    else if (vel.y < -MAXMOVE)
        vel.y = -MAXMOVE;

    fixed_t xmove =
        vel.x; // this is so that we can change velocity in the collision code during the move
    fixed_t ymove = vel.y;

    fixed_t oldx = pos.x;
    fixed_t oldy = pos.y;

    fixed_t ptryx, ptryy;

    // 1x p_mobj.c:714-748. From v1.45 the momentum is cut into equal steps before the
    // loop, and a thing faster than twice its radius (mancubus fireballs) into twice
    // as many. Older demos keep the original in-loop test, which ignores a large
    // negative step while doom_movestep_bug is set (vanilla comp_moveblock).
    const bool doom_family = (game.mode < gm_heretic);
    const bool equal_steps = doom_family && game.demoversion >= 145;
    int numsteps = 1;
    fixed_t xmove_rep = xmove, ymove_rep = ymove;
    if (equal_steps)
    {
        if (xmove > MAXMOVE / 2 || xmove < -MAXMOVE / 2 || ymove > MAXMOVE / 2 ||
            ymove < -MAXMOVE / 2)
        {
            xmove >>= 1;
            ymove >>= 1;
            numsteps = 2;
        }
        DActor *dthis = Inherits<DActor>();
        if (dthis && dthis->info->speed > (radius * 2).Float())
        {
            xmove >>= 1;
            ymove >>= 1;
            numsteps *= 2;
        }
        xmove_rep = xmove;
        ymove_rep = ymove;
        // 1x p_mobj.c:742: the odd-momentum remainder is only applied from v1.47
        if (game.demoversion >= 147 && numsteps > 1)
        {
            xmove = vel.x - xmove_rep * (numsteps - 1);
            ymove = vel.y - ymove_rep * (numsteps - 1);
        }
    }

    do
    {
        if (equal_steps)
        {
            ptryx = pos.x + xmove;
            ptryy = pos.y + ymove;
            xmove = xmove_rep;
            ymove = ymove_rep;
        }
        else if (doom_family)
        {
            // 1x p_mobj.c:779. xmove/2 truncates toward 0; the shift used on the
            // leftover rounds toward -infinity, and a large negative step is not
            // split while the vanilla moveblock bug is on.
            const bool split_negative = !compat::Get().doom_movestep_bug &&
                                        (xmove < -MAXMOVE / 2 || ymove < -MAXMOVE / 2);
            if (xmove > MAXMOVE / 2 || ymove > MAXMOVE / 2 || split_negative)
            {
                ptryx = pos.x + xmove / 2;
                ptryy = pos.y + ymove / 2;
                xmove >>= 1;
                ymove >>= 1;
                numsteps += numsteps;
            }
            else
            {
                ptryx = pos.x + xmove;
                ptryy = pos.y + ymove;
                numsteps = 1;
            }
        }
        // TODO try size should depend on mobj radius
        // Heretic and Hexen p_mobj.c P_XYMovement only split a positive step (the Doom bug), so a fast move
        // towards negative x or y goes the whole way in one try
        else if (game.mode >= gm_heretic ? (xmove > MAXMOVE / 2 || ymove > MAXMOVE / 2)
                                       : (abs(xmove) > MAXMOVE / 2 || abs(ymove) > MAXMOVE / 2))
        {
            ptryx = pos.x + xmove / 2;
            ptryy = pos.y + ymove / 2;
            xmove >>= 1;
            ymove >>= 1;
        }
        else
        {
            ptryx = pos.x + xmove;
            ptryy = pos.y + ymove;
            xmove = ymove = 0;
        }

        const bool was_missile = (flags & MF_MISSILE) != 0;
        pair<bool, position_check_t *> check = TryMove(
            ptryx, ptryy, game.mode < gm_heretic && !VanillaDoomDemo()); // vanilla: momentum stops at a ledge too
        if (!check.first)
        {
            // blocked move
            position_check_t *ccc = check.second;

            if (flags2 & MF2_SLIDE)
            {
                // try to slide along whatever blocked us
                // 1x p_mobj.c:962: only Hexen has the special slide against a thing (EN_hexen);
                // otherwise P_SlideMove also handles a thing, and keeps the momentum.
                if (!ccc->block_thing || game.mode != gm_hexen)
                {
                    SlideMove(); // Slide against wall (alters vel, calls TryMove)
                }
                else
                {
                    // Slide against an Actor
                    if (TryMove(pos.x, ptryy, true).first)
                        vel.x = 0;
                    else if (TryMove(ptryx, pos.y, true).first)
                        vel.y = 0;
                    else
                        vel.x = vel.y = 0;
                }
            }
            else if (was_missile)
            {
                // vanilla Hexen P_XYMovement carries on after the explosion, with what is left of the move and
                // then friction. It shows when the death state pushes the thing again (a falling leaf).
                const bool carry_on = game.mode == gm_hexen;
                if (ccc->block_thing || !(flags & MF_MISSILE))
                {
                    // explosions already handled at Actor::Touch(), or while the move was tried
                    if (carry_on && !(flags & MF_MISSILE) && !(eflags & (MFE_REMOVE | MFE_SKULLFLY)))
                        continue;
                    return;
                }

                // must have been blocked by a line

                if (flags2 & MF2_FULLBOUNCE)
                {
                    // Struck a wall
                    BounceWall(ptryx, ptryy);
                    DActor *t = Inherits<DActor>();
                    if (t && t->info->painsound)
                        S_StartSound(t, t->info->painsound); // for missiles, this is the wall/floor
                                                             // bounce sound

                    return; // no explosion
                }

                // explode a missile, but not against a sky wall
                // Vanilla Doom and Hexen ask only whether the line that lowered the ceiling has a sky behind it,
                // wherever the missile was stopped.
                // (a Wraithverge spirit explodes there instead)
                const DActor *self = Inherits<DActor>();
                const bool spirit = self && self->type == MT_HOLY_FX;
                const line_t *cl = ccc->ceilingline;
                const bool sky_behind = cl && cl->backsector && cl->backsector->SkyCeiling();
                if (VanillaDoomDemo() ? sky_behind
                                      : (ccc->skyimpact || (game.mode == gm_hexen && !spirit && sky_behind)))
                {
                    // Hack to prevent missiles exploding against the sky.
                    // if (type == MT_HOLY_FX) ExplodeMissile(); // TODO some things do explode
                    // against sky
                    Remove();
                    return;
                }

                // draw damage on wall
                if (ccc->block_line && !(flags & MF_NOSCORCH))
                {
                    divline_t misl(this);
                    float frac = divline_t(ccc->block_line).InterceptVector(&misl);
                    ccc->block_line->AddWallSplat("A_DMG3",
                                                  P_PointOnLineSide(pos.x, pos.y, ccc->block_line),
                                                  pos.z,
                                                  frac,
                                                  SPLATDRAWMODE_SHADE);
                }

                if (game.mode >= gm_heretic)
                {
                    // vanilla Heretic and Hexen P_XYMovement explode at once, before the z move of the same tic
                    if (DActor *d = Inherits<DActor>())
                    {
                        d->ExplodeMissile();
                        if (carry_on && !(eflags & MFE_REMOVE))
                            continue;
                        return;
                    }
                }
                flags &= ~MF_MISSILE;
                return;
            }
            else if (P_MbfAI() && !ccc->block_thing &&
                     compat::BouncesOffWall(true, (flags3 & MF3_BOUNCES) != 0, variable_friction != 0,
                                            ccc->block_line != NULL, const_cast<Actor *>(this)->Inherits<PlayerPawn>() != NULL,
                                            pos.z <= floorz, SectorFriction(), normal_friction) &&
                     ccc->block_line)
            {
                // MBF bounce off the wall (1x p_mobj.c:993-1040)
                float mx = vel.x.Float(), my = vel.y.Float();
                compat::BounceOffWall(ccc->block_line->dx.Float(), ccc->block_line->dy.Float(), mx,
                                      my, (flags & MF_NOGRAVITY) != 0);
                vel.x = mx;
                vel.y = my;
                // like 1x ("continue"), the remaining steps of this tic use the old step vector
            }
            else
            {
                vel.x = vel.y = 0;
                if (doom_family)
                    break; // 1x zero_mom: the remaining steps are not taken
            }
        }
    } while (doom_family ? (--numsteps > 0) : (xmove != 0 || ymove != 0));

    // here some code was moved to PlayerPawn::XYMovement

    // Friction.

    // no friction for missiles ever
    if (flags & MF_MISSILE || eflags & MFE_SKULLFLY)
        return;

    XYFriction(oldx, oldy);
}

const float friction_underwater = 0.75 * normal_friction;

/// Friction on the xy plane
void Actor::XYFriction(fixed_t oldx, fixed_t oldy)
{
    const fixed_t STOPSPEED = 0.0625f; // 0x1000
    const fixed_t SLIDESPEED = 0.25f;
    const float friction_fly = 0.918f; // 0xeb00

    // slow down in water, not too much for playability issues
    if (eflags & MFE_UNDERWATER)
    {
        // swimming takes time, but not too much of it
        const bool swims = game.demoversion >= LEGACY_VERSION && subsector->sector->ffloors && Inherits<PlayerPawn>();
        const float slower = swims ? 0.83f : friction_underwater;
        vel.x *= slower;
        vel.y *= slower;
        return;
    }

    // no friction when airborne
    if (pos.z > floorz && !(eflags & (MFE_FLY | MFE_ONMOBJ)) && !h_onmobj)
    {
        return;
    }

    if ((flags & MF_CORPSE) || (P_MbfAI() && (eflags & MFE_FALLING)) ||
        (P_MbfAI() && compat::HangingBouncer((flags3 & MF3_BOUNCES) != 0, pos.z.Float(),
                                             dropoffz.Float()))) // 1x p_mobj.c:1092
    {
        // do not stop sliding if halfway off a step with some momentum
        if (vel.x > SLIDESPEED || vel.x < -SLIDESPEED || vel.y > SLIDESPEED || vel.y < -SLIDESPEED)
        {
            if (floorz != subsector->sector->FloorAt(pos.x, pos.y))
                return;
        }
    }

    // 1x p_mobj.c:658: a player that is still giving commands is not stopped here, it is slowed by
    // the friction like any other moving thing (PlayerPawn::XYFriction did the stop test already)
    const bool cmd_player = Inherits<PlayerPawn>() && Inherits<PlayerPawn>()->player;
    if (!cmd_player && vel.x > -STOPSPEED && vel.x < STOPSPEED && vel.y > -STOPSPEED && vel.y < STOPSPEED)
    {
        vel.x = vel.y = 0;
        return;
    }

    sector_t *sec;
    float fri = normal_friction;

    if (game.mode != gm_heretic && (flags & (MF_NOGRAVITY | MF_NOCLIPLINE)))
        // if (thing->Type() != Thinker::tt_ppawn)
        ;
    else if (game.mode == gm_heretic)
    {
        // vanilla P_XYMovement: flying friction in the air, else Friction_Low (0xf900) from the sector the
        // move started in, else normal; no 'did you go anywhere' test and no other touched sectors
        if ((eflags & MFE_FLY) && (pos.z > floorz) && !(eflags & MFE_ONMOBJ) && !h_onmobj)
            fri = friction_fly;
        else if (xy_lowfriction)
            fri = 0xf900 / 65536.0f;
    }
    else if ((oldx == pos.x) && (oldy == pos.y)) // Did you go anywhere?
        ;
    else if ((eflags & MFE_FLY) && (pos.z > floorz) && !(eflags & MFE_ONMOBJ))
        fri = friction_fly;
    else
    {
        msecnode_t *node = touching_sectorlist;
        while (node)
        {
            sec = node->m_sector;

            if ((sec->special & SS_friction) && (pos.z <= sec->FloorAt(pos.x, pos.y)))
                if (fri == normal_friction || fri > sec->friction)
                {
                    fri = sec->friction;
                    // thing->movefactor = movefactor;
                }
            node = node->m_tnext;
        }
    }

    // 1x p_mobj.c:730 FixedMul(momx, friction): exact 64 bit product, shifted down (rounds toward -inf)
    const Sint64 fr = Sint64(fri * 65536.0f + 0.5f);
    vel.x = fixed_t(Sint32((Sint64(vel.x.value()) * fr) >> 16), true);
    vel.y = fixed_t(Sint32((Sint64(vel.y.value()) * fr) >> 16), true);
}

void Actor::LandOnThing(Actor *onmobj)
{
    // conservation of momentum
    float nv =
        (onmobj->eflags & MFE_ONGROUND)
            ? 0
            : (mass * vel.z.Float() + onmobj->mass * onmobj->vel.z.Float()) / (mass + onmobj->mass);

    // FIXME head hurts more than feet... kill imps in super mario fashion!

    if (cv_fallingdamage.value)
    {
        float dv = fabs(nv - vel.z.Float());
        if (dv > 8 && dv > cv_fallingdamage.value)
            FallingDamage(dv);

        dv = fabs(nv - onmobj->vel.z.Float());
        if (dv > 8 && dv > cv_fallingdamage.value)
            onmobj->FallingDamage(dv);
    }

    vel.z = onmobj->vel.z = nv;
}

void PlayerPawn::LandOnThing(Actor *onmobj)
{
    float dv = -vel.z.Float();
    Actor::LandOnThing(onmobj);
    dv += vel.z.Float();

    if (fabs(dv) <= 8)
        return;

    player->deltaviewheight += dv / 8.0;

    if (dv < -8 && mass > 60)
        S_StartSound(this, sfx_land);

    if (dv < -12)
        S_StartSound(this, info->gruntsound);
}

void Actor::LandOnFloor(bool floor)
{
    float v = vel.z.Float();

    // vanilla Hexen P_ZMovement: a player landing in water or lava takes the full falling damage, and a flying
    // player takes none
    const bool hexen_player = game.mode == gm_hexen && Inherits<PlayerPawn>();
    if (hexen_player && (eflags & MFE_FLY))
        v = 0;

    if (!hexen_player && subsector->sector->floortype >= FLOOR_LIQUID)
        v *= 0.5; // less falling damage

    if (cv_fallingdamage.value && v < -cv_fallingdamage.value)
        FallingDamage(v); // NOTE: for moving floors the relative velocity (v - floor_vel) should
                          // be used, but sector motion velocity is not readily available here.

    vel.z = 0;
}

void PlayerPawn::LandOnFloor(bool floor)
{
    if (!floor)
    {
        // player avatar hits his head on the ceiling, ouch!
        if (!(cheats & CF_FLYAROUND) && !(eflags & MFE_FLY) && vel.z > 8)
            S_StartSound(this, sfx_grunt);

        return;
    }

    jumpdown = 7; // delay any jumping for a short time
    if (game.mode == gm_hexen)
        jump_tics = 7; // Hexen p_mobj.c P_ZMovement: the same delay, counted down in tics

    if (vel.z < -8 && !(eflags & MFE_FLY))
    {
        // Squat down.
        // Decrease viewheight for a moment
        // after hitting the ground (hard),
        // and utter appropriate sound.
        player->deltaviewheight = vel.z >> 3;

        if (vel.z < -12)
        {
            S_StartSound(this, sfx_land);
            S_StartSound(this, info->gruntsound);
        }
        else if (subsector->sector->floortype < FLOOR_LIQUID)
        {
            S_StartSound(this, sfx_land);
        }
    }

    Actor::LandOnFloor(floor);
}

// vertical movement
/// MBF bouncers: reflect off floor and ceiling (1x p_mobj.c:1703-1850).
bool Actor::BouncerZMovement()
{
    const bool nograv = (flags & MF_NOGRAVITY) != 0;
    const float g1 = cv_gravity.Get().Float();

    pos.z += vel.z;

    if (pos.z <= floorz)
    {
        pos.z = floorz;
        if (vel.z < 0)
        {
            vel.z = compat::BouncerFloorMomz(
                vel.z.Float(), nograv, (eflags & MFE_UNDERWATER) != 0, (flags & MF_FLOAT) != 0,
                (flags & MF_DROPOFF) != 0, mass, g1,
                compat::GravityAdd(g1, true, (eflags & MFE_SWIMMING) != 0, false));
            // touchy things explode on impact
            if ((flags3 & MF3_TOUCHY) && (eflags & MFE_ARMED) && health > 0)
            {
                Damage(NULL, NULL, health);
                return false; // 1x returns here even if it survived (easy skill)
            }
            return true;
        }
    }
    else if (Top() > ceilingz)
    {
        pos.z = ceilingz - height;
        if (vel.z > 0)
        {
            sector_t *sec = subsector->sector;
            if (!sec->SkyCeiling())
                vel.z = -vel.z;
            else if (flags & MF_MISSILE)
            {
                Remove(); // missiles do not bounce off skies
                return false;
            }
            else if (nograv)
                vel.z = -vel.z;

            // 1x: still going up means stuck on a sky, let gravity pull it out
            if (vel.z > 0)
                vel.z -= mass * g1 / 256;
            return true;
        }
    }
    else
    {
        if (!nograv)
            vel.z -= mass * g1 / 256; // MBF: bouncer gravity varies with mass
        return true;
    }

    // it came to a stop
    vel.z = 0;
    if (flags & MF_MISSILE)
    {
        DActor *d = Inherits<DActor>();
        if (d)
            d->ExplodeMissile();
        else
            Remove();
        return false;
    }
    return true;
}

void Actor::ZMovement()
{
    if ((flags3 & MF3_BOUNCES) && vel.z != 0 && P_MbfAI())
    {
        // 1x goto zmove_floater: sentient floaters then run the normal checks without a second z step
        if (BouncerZMovement() && (flags & MF_FLOAT) && P_ActorSentient(this))
            { zstep_oldz = pos.z; ZMovementAfterStep(); }
        return;
    }

    // 3D floors: as in legacy_one, stop a thing that is above (or below) a solid 3D floor on it,
    // even if it has not moved horizontally since floorz/ceilingz were last computed.
    if (subsector && subsector->sector->ffloors)
    {
        fixed_t thingtop = pos.z + height;
        for (ffloor_t *rover = subsector->sector->ffloors; rover; rover = rover->next)
        {
            if (!(rover->flags & FF_SOLID) || !(rover->flags & FF_EXISTS))
                continue;

            fixed_t midfloor = *rover->bottomheight + ((*rover->topheight - *rover->bottomheight) >> 1);
            fixed_t dfeet = pos.z - midfloor;
            if (dfeet < fixed_t(0))
                dfeet = fixed_t(0) - dfeet;
            fixed_t dhead = thingtop - midfloor;
            if (dhead < fixed_t(0))
                dhead = fixed_t(0) - dhead;
            if (dfeet < dhead)
            {
                // closer to feet: the 3D floor top is the floor
                if (*rover->topheight > floorz)
                    floorz = *rover->topheight;
            }
            else
            {
                // closer to head: the 3D floor bottom is the ceiling
                if (*rover->bottomheight < ceilingz)
                    ceilingz = *rover->bottomheight;
            }
        }
    }

    // adjust z position
    zstep_oldz = pos.z;
    pos.z += vel.z;
    ZMovementAfterStep();
}

void Actor::ZMovementAfterStep()
{

    if (target)
        stale_target = false;
    if ((flags & MF_FLOAT) && (target || stale_target) && !(eflags & (MFE_SKULLFLY | MFE_INFLOAT)))
    {
        // float down towards target if too close (vanilla Heretic also steers by a removed target's last place)
        const vec_t<fixed_t> &tp = target ? target->pos : stale_target_pos;
        fixed_t dist = P_AproxDistance(pos.x - tp.x, pos.y - tp.y);
        fixed_t delta = tp.z + (height >> 1) -
                        pos.z; // assumed to be taller than target so this looks good...

        if (delta < 0 && dist < -(delta * 3))
            pos.z -= FLOATSPEED;
        else if (delta > 0 && dist < (delta * 3))
            pos.z += FLOATSPEED;
    }

    // was only for PlayerPawns, but why?
    if ((eflags & MFE_FLY) && (pos.z > floorz) && (mp->maptic & 2))
    {
        pos.z += finesine[(FINEANGLES / 20 * mp->maptic >> 2) & FINEMASK];
    }

    // clip z movement with things
    eflags &= ~MFE_ONMOBJ;

    // check if new z position makes us hit things
    // As in legacy_one (MF2_PASSMOBJ), only players and Heretic/Hexen things land on top of other
    // things.  Doom monsters, items and decorations overlap as in vanilla Doom, so maps that
    // spawn them on top of each other (e.g. Phobiata's scripts) behave as intended.
    bool zclip = false;
    // 1x p_mobj.c:1939: Doom players stand on things only from EV_legacy 131.
    if (Inherits<PlayerPawn>() && (game.mode >= gm_heretic || game.demoversion >= 131))
        zclip = true;
    else if (DActor *da = Inherits<DActor>())
        zclip = (da->type >= MT_HERETIC);

    // vanilla Hexen: only MF2_PASSMOBJ movers (players, monsters) check for things under them; debris such as
    // the fire demon's rocks pass through
    if (game.mode == gm_hexen && !Inherits<PlayerPawn>() && !(flags & MF_SHOOTABLE))
        zclip = false;
    // vanilla Hexen: a player looks for a thing under it only before the z move (P_MobjThinker, CheckOnMobj above).
    // A second look after the move would leave MF2_ONMOBJ set, and with it friction in mid-air
    if (game.mode == gm_hexen && Inherits<PlayerPawn>())
        zclip = false;
    if (!zclip || game.mode == gm_heretic || (flags2 & MF2_NOPASSMOBJ) || (game.mode == gm_hexen && (flags & MF_CORPSE)) || (flags & MF_NOCLIPTHING) ||
        (flags & MF_MISSILE)) // missiles explode at next XYMovement
        ;
    else
    {
        // vanilla Hexen P_CheckOnmobj tests the fake-moved position, which P_FakeZMovement clamps to floor and ceiling
        vec_t<fixed_t> checkpos = pos;
        // PIT_CheckOnmobjZ passes a thing only when the mover's feet are strictly above its top, but
        // PIT_CheckThing (which CheckPosition follows) passes it at equality: look one unit lower
        if (game.mode == gm_hexen)
            checkpos.z = checkpos.z - fixed_t(1, true);
        if (game.mode == gm_hexen && !Inherits<PlayerPawn>())
        {
            if (checkpos.z <= floorz)
                checkpos.z = floorz;
            if (checkpos.z + height > ceilingz)
                checkpos.z = ceilingz - height;
        }
        position_check_t *ccc = CheckPosition(checkpos, PC_THINGS);
        Actor *thing = ccc->block_thing;

        if (thing && game.mode == gm_hexen && !Inherits<PlayerPawn>() && (flags & (MF_SHOOTABLE | MF_NOGRAVITY)) && (thing->flags & MF_SOLID) &&
            !(checkpos.z > thing->Top()) && !(checkpos.z + height < thing->Feet()))
        {
            // vanilla Hexen P_Thinker: a MF2_PASSMOBJ monster that would end up inside a solid thing skips
            // its whole P_ZMovement for the tic: z and momz stay as they were (no landing transfer)
            pos.z = zstep_oldz;
            return;
        }
        if (thing)
        {
            extern const fixed_t MAXSTEP;

            // did we actually hit the thing from above or below?
            if (thing->Top() < Feet() - vel.z)
            {
                // from above
                // if (!(eflags & MFE_FLY))
                LandOnThing(thing);
                pos.z = thing->Top();

                eflags &= ~MFE_ONGROUND;
                eflags |= MFE_ONMOBJ;
            }
            else if (thing->Feet() > Top() - vel.z)
            {
                // from below
                LandOnThing(thing);
                pos.z = thing->Feet() - height;
            }
            else if ((flags & MF_PLAYER) && // only players climb voluntarily on other things
                     thing->Top() <= Feet() + MAXSTEP)
            {
                // stepped on it - smooth step up onto the thing
                PlayerPawn *pp = Inherits<PlayerPawn>();
                if (pp && pp->player)
                {
                    pp->player->viewheight -= thing->Top() - Feet();
                    pp->player->deltaviewheight =
                        (cv_viewheight.value - pp->player->viewheight) >> 3;
                }
                pos.z = thing->Top();
                vel.z = thing->vel.z;

                eflags &= ~MFE_ONGROUND;
                eflags |= MFE_ONMOBJ;
            }
        }
    }

    // now ceilings and floors

    // vanilla Heretic P_ZMovement applies gravity before it tests the ceiling, so a rising thing that
    // reaches the ceiling is left at zero (or at a small downward speed), not at gravity's first push
    bool heretic_gravity_done = false;
    const auto gravity_step = [&]()
    {
        fixed_t gravityadd = -cv_gravity.Get();

        if (flags2 & MF2_LOGRAV)
            gravityadd >>= 3; // feels just one-eight gravity

        // if waist under water, slow down the fall
        if (eflags & MFE_UNDERWATER)
        {
            if (eflags & MFE_SWIMMING)
                gravityadd = 0; // gameplay: no gravity while swimming
            else
                gravityadd >>= 2;
        }
        else if (vel.z == 0)
            // mobj at stop, no floor, so feel the push of gravity!
            gravityadd <<= 1;

        vel.z += gravityadd;
    };
    if (game.mode == gm_heretic && Top() > ceilingz && Feet() > floorz && !(flags & MF_NOGRAVITY) &&
        !(eflags & MFE_ONMOBJ))
    {
        gravity_step();
        heretic_gravity_done = true;
    }

    if (Top() > ceilingz)
    {
        // hit the ceiling
        // vanilla Heretic P_ZMovement: any upward momentum is lost at the ceiling (a missile keeps none)
        if (game.mode == gm_heretic && vel.z > 0)
            vel.z = 0;
        // Did we actually hit the ceiling?
        if ((flags & MF_MISSILE) || Top() - vel.z <= ceilingz)
        {
            eflags |= MFE_JUSTHITCEILING;

            if (eflags & MFE_SKULLFLY)
            {
                // vanilla Heretic zeroes upward momentum first, so a skull does not bounce off the ceiling
                vel.z = (game.mode >= gm_heretic && vel.z > 0) ? fixed_t(0) : -vel.z; // skull slammed into ceiling
            }
            else if (flags & MF_SHOOTABLE) // usually player jumping
            {
                LandOnFloor(false);
            }
            else if (!(flags & MF_MISSILE))
                vel.z = 0;
        }
        else if (game.mode != gm_heretic) // vanilla Heretic only drops upward momentum at the ceiling
            vel.z = 0;

        pos.z = ceilingz - height;
    }

    if (Feet() <= floorz)
    {
        // hit the floor
        // vanilla Hexen P_ZMovement: a clay pot coming down on the floor takes 25 damage and breaks
        if (game.mode == gm_hexen && vel.z < 0)
        {
            DActor *pot = Inherits<DActor>();
            if (pot && pot->type >= MT_POTTERY1 && pot->type <= MT_POTTERY3)
            {
                pos.z = floorz; // set down first: the shards start from here
                Damage(NULL, NULL, 25);
            }
        }

        // Did we actually fall to the ground?
        if ((flags & MF_MISSILE) || pos.z - vel.z > floorz)
        {
            eflags |= MFE_JUSTHITFLOOR;
            // vanilla Heretic: a missile just explodes on the floor, no splash (and no rolls)
            if (!(game.mode == gm_heretic && (flags & MF_MISSILE)))
                HitFloor();

            if (eflags & MFE_SKULLFLY)
            {
                // the skull slammed into floor. Vanilla Heretic and Hexen zero downward momentum first, so it does not
                // bounce
                vel.z = (game.mode >= gm_heretic && vel.z < 0) ? fixed_t(0) : -vel.z;
            }
            else if (flags & MF_SHOOTABLE) // usually player or blasted mobj falling
            {
                LandOnFloor(true);
            }
            else if (!(flags & MF_MISSILE))
                vel.z = 0; // if other things than missiles can bounce, we need to do it here!!!TODO
        }
        else if (game.mode == gm_hexen && vel.z < 0 && (flags & MF_SHOOTABLE) && Inherits<PlayerPawn>())
            LandOnFloor(true); // vanilla Hexen: any downward momentum on the floor lands the player (jump delay)
        else if (game.mode == gm_heretic || (game.mode == gm_hexen && (eflags & MFE_SKULLFLY)))
        {
            // vanilla Heretic (and Hexen for what is charging) P_ZMovement: only downward momentum stops at the
            // floor, a charging skull reverses whatever it has; a floater below a rising floor keeps its upward momentum
            if (vel.z < 0)
                vel.z = 0;
            if (eflags & MFE_SKULLFLY)
                vel.z = -vel.z;
        }
        else if (!(game.mode >= gm_heretic && vel.z > 0 && !(flags & MF_FLOAT))) // vanilla Hexen keeps a rising thing's momentum (floaters steer differently in 2x)
            vel.z = 0;

        pos.z = floorz;

        // vanilla Hexen P_ZMovement clips to the floor first and to the ceiling second, so where a thing does not
        // fit between them it ends up against the ceiling (a spirit passing through a closed door)
        if (game.mode == gm_hexen && Top() > ceilingz)
        {
            eflags |= MFE_JUSTHITCEILING;
            if (vel.z > 0)
                vel.z = 0;
            if (eflags & MFE_SKULLFLY)
                vel.z = -vel.z;
            pos.z = ceilingz - height;
        }
    }
    else if (!(flags & MF_NOGRAVITY) && !(eflags & MFE_ONMOBJ) && !heretic_gravity_done) // Gravity!
    {
        // TODO per-sector gravity
        gravity_step();
    }

    // z friction in water
    // vanilla Heretic and Hexen have no water drag on z momentum (debris spawned over a liquid floor flew too short)
    if (game.mode < gm_heretic && !(flags & MF_MISSILE || eflags & MFE_SKULLFLY) && // no z friction for missiles and skulls
        (eflags & (MFE_TOUCHWATER | MFE_UNDERWATER)))
        vel.z *= friction_underwater;
}

// Gives the actor a velocity impulse along a given angle.
void Actor::Thrust(angle_t angle, fixed_t move)
{
    vel.x += move * Cos(angle);
    vel.y += move * Sin(angle);
}

// check for water in the sector, set MFE_TOUCHWATER and MFE_UNDERWATER
void Actor::CheckWater()
{
    if (flags & MF_NOSPLASH)
        return;

    // see if we are in water, and set some flags for later
    sector_t *sector = subsector->sector;
    fixed_t fz = sector->FloorAt(pos.x, pos.y);
    int oldeflags = eflags;

    is_drowning = false;

    // 1x p_mobj.c:1960 detect_water_model: with drown set to Boom, deep water Boom sectors count
    // as water too.
    bool legacy_water = sector->heightsec > -1 && sector->heightsec_type == sector_t::CS_water;
    bool boom_water = cv_drown.value == 2 && sector->heightsec > -1 &&
                      sector->heightsec_type == sector_t::CS_boom &&
                      (sector->floortype == FLOOR_WATER || sector->floortype == FLOOR_SLUDGE);

    // SoM: 3/28/2000: Only use 280 water type of water. Some boom levels get messed up.
    if (legacy_water || boom_water || (sector->heightsec == -1 && sector->floortype == FLOOR_WATER))
    {
        if (sector->heightsec > -1) // swimmable Boom water
        {
            fz = mp->sectors[sector->heightsec].floorheight;
            if (Top() < fz)
                is_drowning = true; // 1x p_mobj.c:2042
        }
        else
            fz = sector->FloorAt(pos.x, pos.y) + 0.25f; // water texture

        if (Feet() <= fz && Top() > fz)
            eflags |= MFE_TOUCHWATER;
        else
            eflags &= ~MFE_TOUCHWATER;

        if (Center() <= fz)
            eflags |= MFE_UNDERWATER;
        else
            eflags &= ~MFE_UNDERWATER;
    }
    else if (sector->ffloors)
    {
        eflags &= ~(MFE_UNDERWATER | MFE_TOUCHWATER);

        for (ffloor_t *rover = sector->ffloors; rover; rover = rover->next)
        {
            if (!(rover->flags & FF_SWIMMABLE) || rover->flags & FF_SOLID)
                continue;
            // 1x p_mobj.c:2064 (ENABLE_TIRED_RUN): a little more careful, the whole body counts
            if (*rover->topheight <= Feet() || *rover->bottomheight > Top())
                continue;

            if (Top() > *rover->topheight)
                eflags |= MFE_TOUCHWATER;
            else
                eflags &= ~MFE_TOUCHWATER;

            if (Center() < *rover->topheight)
            {
                eflags |= MFE_UNDERWATER;
                if (Top() < *rover->topheight)
                    is_drowning = true; // 1x p_mobj.c:2082
            }
            else
                eflags &= ~MFE_UNDERWATER;

            if (!(oldeflags & (MFE_TOUCHWATER | MFE_UNDERWATER)) &&
                (eflags & (MFE_TOUCHWATER | MFE_UNDERWATER))) // && game.mode != gm_heretic
            {
                mp->SpawnSplash(pos, *rover->topheight, sfx_splash, MT_SPLASH);
                mp->Ripple(pos, 1);
            }
            else if ((eflags & MFE_TOUCHWATER) && mp->maptic % 9 == 0 && abs(vel.x) + abs(vel.y) > 1)
                mp->Ripple(pos, 0.5f); // somebody wades
        }
        return;
    }
    else
    {
        eflags &= ~(MFE_UNDERWATER | MFE_TOUCHWATER);
        if (abs(vel.x) + abs(vel.y) > 1)
        {
            // it may wade through a liquid on the floor
            if (mp->maptic % 9 == 0)
                mp->Ripple(pos, 0.5f);
            mp->Wade(pos);
        }
    }

    /*
      if ((eflags ^ oldeflags) & MFE_TOUCHWATER)
      CONS_Printf("touchewater %d\n",eflags & MFE_TOUCHWATER ? 1 : 0);
      if ((eflags ^ oldeflags) & MFE_UNDERWATER)
      CONS_Printf("underwater %d\n",eflags & MFE_UNDERWATER ? 1 : 0);
    */
}

/// Creates a splash if needed and returns the floor type
int Actor::HitFloor()
{
    if (floorz != subsector->sector->FloorAt(pos.x, pos.y))
    { // don't splash if landing on the edge above water/lava/etc....
        return FLOOR_SOLID;
    }

    // need to touch the surface because the splashes only appear at surface
    // if (pos.z > z || pos.z + mo->height < z)  return;

    // vanilla Hexen P_GetThingFloorType: the flat the thing last recorded (thing->floorpic), not its sector's
    int floortype = game.mode == gm_hexen && floor_pic ? sector_t::FlatFloorType(floor_pic)
                                                       : subsector->sector->floortype;

    // some things do not cause a splash
    if (flags & MF_NOSPLASH)
        return floortype;

    // get rough idea of speed
    /*
      thrust = (mo->px + mo->py) >> FRACBITS+1;

      if (thrust >= 2 && thrust<=3)
      th->SetState(S_SPLASH2);
      else
      if (thrust < 2)
      th->SetState(S_SPLASH3);
    */

    DActor *p;

    if (game.mode == gm_hexen)
    {
        const fixed_t SMALLSPLASHCLIP = 12;
        int smallsplash = false;

        // Small splash for small masses
        if (mass < 10)
            smallsplash = true;

        // Vanilla Hexen spawns the chunk first (with its momentum rolls), then the base splash.
        auto big_splash = [&](mobjtype_t chunk, mobjtype_t base, int sound, int zbias, int zshift,
                              bool xy) -> DActor *
        {
            DActor *c = mp->SpawnDActor(pos.x, pos.y, floorz, chunk);
            if (c)
            {
                if (xy)
                {
                    c->owner = this; // water and sludge chunks must not hit what splashed
                    c->vel.x = P_SubRandomUnits(8);
                    c->vel.y = P_SubRandomUnits(8);
                }
                c->vel.z = P_RandomUnits(zbias, zshift);
            }
            DActor *b = mp->SpawnDActor(pos.x, pos.y, floorz, base);
            S_StartSound(b, sound);
            return b;
        };

        switch (floortype)
        {
            case FLOOR_WATER:
                if (smallsplash)
                {
                    p = mp->SpawnSplash(pos, floorz, SFX_AMBIENT10, MT_XSPLASHBASE, MT_NONE, false);
                    if (p)
                        p->floorclip += SMALLSPLASHCLIP;
                }
                else
                {
                    p = big_splash(MT_XSPLASH, MT_XSPLASHBASE, sfx_splash, -512, 8, true);
                }
                break;

            case FLOOR_LAVA:
                if (smallsplash)
                {
                    p = mp->SpawnSplash(
                        pos, floorz, SFX_LAVA_SIZZLE, MT_XLAVASPLASH, MT_NONE, false);
                    if (p)
                        p->floorclip += SMALLSPLASHCLIP;
                }
                else
                {
                    p = big_splash(MT_XLAVASMOKE, MT_XLAVASPLASH, SFX_LAVA_SIZZLE, -512, 7, false);
                }

                // Hexen lava damage: 5 heat damage on a player landing, except on every 32nd tic (vanilla tests leveltime & 31 the other way round from the floor damage)
                if (Inherits<PlayerPawn>() && (mp->maptic & 31))
                    Damage(NULL, NULL, 5, dt_heat);
                break;

            case FLOOR_SLUDGE:
                if (smallsplash)
                {
                    p = mp->SpawnSplash(
                        pos, floorz, SFX_SLUDGE_GLOOP, MT_XSLUDGESPLASH, MT_NONE, false);
                    if (p)
                        p->floorclip += SMALLSPLASHCLIP;
                }
                else
                {
                    p = big_splash(MT_XSLUDGECHUNK, MT_XSLUDGESPLASH, SFX_SLUDGE_GLOOP, -256, 8, true);
                }
                break;
        }

        // vanilla Hexen P_HitFloor: monsters hear a player's big splash, in water, lava or sludge
        if (!smallsplash && Inherits<PlayerPawn>() &&
            (floortype == FLOOR_WATER || floortype == FLOOR_LAVA || floortype == FLOOR_SLUDGE))
            P_NoiseAlert(this, this);
    }
    else if (game.mode == gm_heretic)
    {
        switch (floortype)
        {
            // vanilla Heretic P_HitFloor: the momentum rolls, in this order (x, y, z)
            case FLOOR_WATER:
                p = mp->SpawnSplash(pos, floorz, sfx_splash, MT_SPLASHBASE, MT_HSPLASH, false);
                if (p)
                {
                    p->owner = this; // vanilla mo->target = thing
                    p->vel.x = P_SubRandomUnits(8);
                    p->vel.y = P_SubRandomUnits(8);
                    p->vel.z = P_RandomUnits(-512, 8);
                }
                break;

            case FLOOR_LAVA:
                p = mp->SpawnSplash(pos, floorz, sfx_burn, MT_LAVASPLASH, MT_LAVASMOKE, false);
                if (p)
                    p->vel.z = P_RandomUnits(-512, 7);
                break;

            case FLOOR_SLUDGE:
                p = mp->SpawnSplash(
                    pos, floorz, sfx_splash, MT_SLUDGESPLASH, MT_SLUDGECHUNK, false);
                if (p)
                {
                    p->owner = this;
                    p->vel.x = P_SubRandomUnits(8);
                    p->vel.y = P_SubRandomUnits(8);
                    p->vel.z = P_RandomUnits(-256, 8);
                }
                break;
        }
    }
    else if (floortype == FLOOR_WATER)
        mp->SpawnSplash(pos, floorz, sfx_splash, MT_SPLASH);

    return floortype;
}

//==============================================================
//              DActor class implementation
//==============================================================

IMPLEMENT_CLASS(DActor, Actor);

// trick constructor
DActor::DActor() : Actor()
{
    type = MT_NONE;
    info = NULL;
    state = NULL;
    tics = movedir = movecount = threshold = 0;
    lastlook = -1;
    pursuecount = 0;
    strafecount = 0;
    tipcount = 0;
    is_drowning = false;
    exploded = false;
    nextnode = targetnode = NULL;
    nodescript = nodewait = 0;
    special1 = special2 = special3 = 0;
}

// normal constructor
DActor *DActor::Placed(const sector_t *s, const vec_t<fixed_t> &at, int type)
{
    for (Actor *a = s->thinglist; a; a = a->NextHere())
    {
        DActor *d = a->Inherits<DActor>();
        if (d && d->type == type && d->SpawnedByGame() && P_XYdist(d->pos, at) < 8)
            return d;
    }
    return NULL;
}

DActor::DActor(fixed_t nx, fixed_t ny, fixed_t nz, const ActorInfo *ai) : Actor(nx, ny, nz)
{
    info = ai;
    type = ai->GetMobjType();

    // TEST monster teams
    if (info->game <= gm_doom2)
        team = TeamInfo::TEAM_Doom;
    else if (info->game == gm_heretic)
        team = TeamInfo::TEAM_Heretic;
    else
        team = TeamInfo::TEAM_Hexen;

    mass = info->mass;
    radius = info->radius;
    height = info->height;
    health = info->spawnhealth;

    flags = info->flags;
    flags2 = info->flags2;
    flags3 = info->flags3;

    if (game.skill != sk_nightmare)
        reactiontime = info->reactiontime;

    movedir = movecount = threshold = 0;
    exploded = false;

    // vanilla Hexen P_MobjThinker counts a bobbing thing's phase up from its health, so one spawned in play starts
    // at its spawn health (1000; mana 10 or 20). 2.x keeps item amounts in health. A map thing gets a random phase
    if (game.mode == gm_hexen && (flags2 & MF2_FLOATBOB))
        reactiontime = (type == MT_MANA1 || type == MT_MANA2) ? 10 : (type == MT_MANA3) ? 20 : 1000;
    // 1x p_mobj.c:2727: from version 129 the first look picks the slot (P_LookForPlayers); older
    // demos (vanilla 1.9 has 4 players) pick it here, which uses one P_Random per monster
    if (game.mode == gm_hexen && type != MT_CHASECAM)
        lastlook = P_Random() % 8; // Hexen p_mobj.c:1194, MAXPLAYERS is 8
    else if (game.mode == gm_heretic && type != MT_CHASECAM)
        lastlook = P_Random() % 4;
    else if (game.demoversion >= 129 || type == MT_CHASECAM)
        lastlook = -1;
    else
        lastlook = P_Random() % (game.demoversion == 109 ? 4 : 32);
    pursuecount = 0;
    strafecount = 0; // 1x p_enemy.c:4890 (respawn)
    tipcount = 0;
    nextnode = targetnode = NULL;
    nodescript = nodewait = 0;
    special1 = special2 = special3 = 0;

    // do not set the state with SetState,
    // because action routines can not be called yet
    if (info->spawnstate)
    {
        state = info->spawnstate;
        tics = state->tics;
    }
    else
        I_Error("Actor class %s is missing a spawnstate!\n", info->GetName());

    // Try to load 3D model, fall back to sprites if not found
    if (!info->modelname.empty())
    {
        modelpres_t *model = new modelpres_t(info->modelname.c_str());
        if (model->IsModelLoaded())
            pres = model;
        else
        {
            // Model files not found, fall back to sprites
            delete model;
            pres = new spritepres_t(info);
        }
    }
    else
        pres = new spritepres_t(info);
}

void BlasterMissileThink();

void DActor::Think()
{
    if (type == MT_BLASTERFX1 || type == MT_MWAND_MISSILE || type == MT_CFLAME_MISSILE)
    {
        BlasterMissileThink();
        return;
    }

    /*
      - is it a ppawn
      - checkwater
      - if pxy or MF_SKULLFLY, xymovement
      - floatbob
      - z movement, 3 codes, MF_ONGROUND, MF2_PASSMOBJ, MF2_ONMOBJ
      - state update
      - nightmare respawn
     */
    int oldflags = flags;
    int oldeflags = eflags;
    exploded = false;

    Actor::Think();

    if (eflags & MFE_REMOVE)
        return; // was removed

    // the weapon of a fragged player (LeaveWeapon) does not lie there forever
    if ((flags & MF_DROPPED) && (flags & MF_SPECIAL) && special3 > 0 && --special3 == 0)
    {
        Remove();
        return;
    }

    // must have hit something
    // The slam already entered the spawn or see state in Touch, before z movement.

    // must have exploded
    // (not if Touch or ZMovement already did: 1x P_ExplodeMissile consumes P_Random once)
    if ((oldflags & MF_MISSILE) && !(flags & MF_MISSILE) && !exploded)
        ExplodeMissile();

    // missiles hitting the floor
    if ((flags & MF_MISSILE) && (eflags & (MFE_JUSTHITFLOOR | MFE_JUSTHITCEILING)))
    {
        // Don't explode on the sky!
        if (((eflags & MFE_JUSTHITCEILING) && subsector->sector->SkyCeiling()) ||
            ((eflags & MFE_JUSTHITFLOOR) && subsector->sector->SkyFloor()))
            // (vanilla Hexen: a Wraithverge spirit explodes against a sky ceiling instead of vanishing)
            if (!(flags2 & MF2_FULLBOUNCE) && !(type == MT_HOLY_FX && (eflags & MFE_JUSTHITCEILING)))
            {
                Remove();
                return;
            }

        if ((flags2 & MF2_CEILINGHUGGER) || (flags2 & MF2_FLOORHUGGER))
            goto after_missile_floor;

        if (flags2 & (MF2_FULLBOUNCE | MF2_FLOORBOUNCE))
        {
            // NOTE: originally ceilingbounce zeroed vz, now it reflects it
            FloorBounceMissile();
            goto after_missile_floor;
        }

        if (type == MT_HOLY_FX && !(eflags & MFE_JUSTHITCEILING))
        { // The spirit struck the ground; at the ceiling it explodes like any missile
            vel.z = 0;
            goto after_missile_floor;
        }

        if (!(flags & MF_NOCLIPLINE))
        {
            ExplodeMissile();
        }

        goto after_missile_floor;
    }
    else if (flags2 & MF2_FLOATBOB)
    {
        pos.z += special1; // floating height
    }

    // crashing to ground
    if (info->crashstate && (flags & MF_CORPSE) && (eflags & MFE_JUSTHITFLOOR))
        SetState(info->crashstate);

    goto skip_missile_floor;

after_missile_floor:
    // Vanilla Raven games go on to the state cycle (tics--) after a missile hit the floor
    // or ceiling; the older engine returned here.
    if (game.mode < gm_heretic || (eflags & MFE_REMOVE))
        return;
    goto cycle_states;

skip_missile_floor:
cycle_states:
    // cycle through states,
    // calling action functions at transitions
    if (tics != -1)
    {
        // you can cycle through multiple states in a tic
        if (--tics == 0)
            if (!SetState(state->nextstate))
                return; // freed itself
    }
    else
    {
        // check for nightmare respawn
        if (!cv_respawnmonsters.value)
            return;

        if (!(flags & MF_COUNTKILL))
            return;

        // use reactiontime as a respawn counter
        if (reactiontime < cv_respawnmonsterstime.value * TICRATE)
        {
            reactiontime++;
            return;
        }

        if (mp->maptic & 31)
            return;

        if (P_Random() > 4)
            return;

        NightmareRespawn();
    }
}

/*
// Returns true if the mobj is still present.
bool DActor::SetState(statenum_t ns, bool call)
{
  //remember states seen, to detect cycles:
  static statenum_t seenstate_tab[NUMSTATES]; // fast transition table
  static int recursion;                       // detects recursion

  statenum_t *seenstate = seenstate_tab;      // pointer to table

  statenum_t i = ns;                       // initial state
  bool ret = true;                         // return value
  statenum_t tempstate[NUMSTATES];            // for use with recursion

  if (recursion++)                            // if recursion detected,
    memset(seenstate = tempstate, 0, sizeof(tempstate)); // clear state table

  do {
    if (ns == S_NULL)
      {
    state = &states[S_NULL]; // was state = NULL;
    Remove();
    ret = false;
    break;                 // killough 4/9/98
      }

    state = &states[ns];
    tics = state->tics;

    // Modified handling.
    // Call action functions when the state is set
    if (call == true && state->action)
      state->action(this);

    seenstate[ns] = statenum_t(1 + state->nextstate);   // killough 4/9/98

    ns = state->nextstate;
  } while (!tics && !seenstate[ns]);   // killough 4/9/98

  if (state != &states[S_NULL])
    pres->SetFrame(state); // set the sprite frame (if pres is not a sprite, do nothing)

  if (ret && !tics)  // killough 4/9/98: detect state cycles
    CONS_Printf("Warning: State Cycle Detected");

  if (!--recursion)
    for ( ; (ns = seenstate[i]) ; i = statenum_t(ns-1))
      seenstate[i] = statenum_t(0);  // killough 4/9/98: erase memory of states

  return ret;
}
*/

// DActors are basically finite state machines. This changes the state.
// Returns true if the mobj is still present.
bool DActor::SetState(const state_t *ns, bool call)
{
    do
    {
        if (!ns || ns == &states[S_NULL])
        {
            state = &states[S_NULL]; // was state = NULL;
            Remove();                // does not Think after this
            return false;
        }

        state = ns;
        tics = state->tics;

        // Call action functions when the state is set
        if (call && state->action)
            state->action(this); // NOTE that the action function can in turn call SetState...

        ns = state->nextstate;
    } while (!tics);

    if (state == &states[S_NULL])
        return false;

    pres->SetFrame(state); // set the sprite frame (if pres is not a sprite, do nothing)
    return true;
}

// The old corpse is removed, a new monster appears at the old one's spawnpoint
void DActor::NightmareRespawn()
{
    mapthing_t *mt = spawnpoint;
    if (!mt)
        return; // no spawnpoint, no respawn

    Actor *a = info->Spawn(mp, mt, false);

    // something is occupying it's position?
    if (!a->TestLocation())
    {
        a->Remove(); // didn't fit
        return;      // no respawn (will try again later!)
    }

    a->reactiontime = 18;

    fixed_t fh = game.mode >= gm_heretic ? TELEFOGHEIGHT : 0;

    // spawn a teleport fog at old spot (body vanishes)
    DActor *fog = mp->SpawnDActor(pos.x, pos.y, pos.z + fh, MT_TFOG);
    S_StartSound(fog, sfx_teleport);
    /*
    // spawn a teleport fog at the new spot
    fog = mp->SpawnDActor(a->pos.x, a->pos.y, a->pos.z + fh, MT_TFOG);
    S_StartSound(fog, sfx_teleport);
    */

    // remove the old monster,
    Remove();
}

/// Send a missile towards another Actor
DActor *DActor::SpawnMissile(Actor *dest, mobjtype_t type, fixed_t h)
{
#ifdef PARANOIA
    if (!dest)
        I_Error("DActor::SpawnMissile : no dest");
#endif

    return SpawnMissileToPoint(dest->pos, (dest->flags & MF_SHADOW) != 0, type, h);
}

/// Like SpawnMissile, but aimed at a bare point (1x P_SpawnMissile with a dummy target copy).
DActor *DActor::SpawnMissileToPoint(const vec_t<fixed_t> &dest_pos, bool fuzzy, mobjtype_t type,
                                    fixed_t h)
{
    h += Feet() - floorclip;

    DActor *th = mp->SpawnDActor(pos.x, pos.y, h, type);

    if (th->info->seesound)
        S_StartSound(th, th->info->seesound);

    th->owner = this; // where it came from

    angle_t an = R_PointToAngle2(pos, dest_pos);

    // fuzzy player
    if (fuzzy)
    {
        if (game.mode >= gm_heretic)
            an += P_SignedRandom() << 21;
        else
            an += P_SignedRandom() << 20;
    }

    th->yaw = an;
    th->Thrust(an, th->info->speed);

    int dist =
        int(P_AproxDistance(dest_pos.x - pos.x, dest_pos.y - pos.y).Float() / th->info->speed);

    if (dist < 1)
        dist = 1;

    th->vel.z = (dest_pos.z - pos.z) / dist;

    return (th->CheckMissileSpawn()) ? th : NULL;
}

/// Send a missile towards the given angle
DActor *Actor::SpawnMissileAngle(mobjtype_t t, angle_t angle, fixed_t h, fixed_t vz, int speed)
{
    h += Feet() - floorclip;

    DActor *mo = mp->SpawnDActor(pos.x, pos.y, h, t);
    if (mo->info->seesound)
        S_StartSound(mo, mo->info->seesound);

    mo->owner = this; // Originator
    mo->yaw = angle;
    mo->vel.x = mo->info->speed * Cos(angle);
    mo->vel.y = mo->info->speed * Sin(angle);
    if (speed)
    { // vanilla P_SpawnMissileAngleSpeed: the spawn nudge goes by this speed too
        mo->vel.x = speed * finecosine[angle >> ANGLETOFINESHIFT];
        mo->vel.y = speed * finesine[angle >> ANGLETOFINESHIFT];
    }
    mo->vel.z = vz;
    return mo->CheckMissileSpawn() ? mo : NULL;
}

/// Moves the missile forward a bit and possibly explodes it right there.
bool DActor::CheckMissileSpawn()
{
    if (game.mode < gm_heretic)
    {
        tics -= P_Random() & 3;
        if (tics < 1)
            tics = 1;
    }

    // TODO if very fast, move forward less (ideally just one radius...)
    // move a little forward so an angle can
    // be computed if it immediately explodes
    // Raven's ultra-fast ripper missiles (mage wand, cleric flame) are nudged by an eighth of a tic's
    // move, not half (Hexen and Heretic p_mobj.c P_SpawnPlayerMissile); everything else by half
    const bool fast_ripper =
        owner && ((game.mode == gm_hexen && (type == MT_MWAND_MISSILE || type == MT_CFLAME_MISSILE)) ||
                  (game.mode == gm_heretic && type == MT_BLASTERFX1));
    pos += fast_ripper ? (vel >> 3) : (vel >> 1);

    if (!TryMove(pos.x, pos.y, true).first)
    {
        // 1x P_CheckMissileSpawn explodes once when the spawn nudge is blocked.
        // PIT_CheckThing only damages; the explosion is this call. Touch already
        // ran ExplodeMissile when a thing was hit, and a second call runs
        // A_Explode again (P_Random once, splash twice).
        if (!exploded)
            ExplodeMissile();
        return false;
    }
    return true;
}

/// Guides a seeker missile towards its target. Returns true if succesful, false if not.
bool DActor::SeekerMissile(angle_t thresh, angle_t turnMax)
{
    Actor *t = target;

    if (t == NULL)
        return false;

    if (!(t->flags & MF_SHOOTABLE))
    { // Target died
        target = NULL;
        return false;
    }

    angle_t delta;
    int dir = P_FaceMobj(this, t, &delta);
    if (delta > thresh)
    {
        delta >>= 1;
        if (delta > turnMax)
            delta = turnMax;
    }

    if (dir) // positive direction
        yaw += delta;
    else // negative direction
        yaw -= delta;

    vel.x = info->speed * Cos(yaw);
    vel.y = info->speed * Sin(yaw);

    if (Top() < t->Feet() || t->Top() < Feet())
    { // Need to seek vertically
        int dist = (P_XYdist(t->pos, pos) / info->speed).floor();
        if (dist < 1)
            dist = 1;
        // vanilla Heretic aims feet to feet, Hexen centre to centre
        vel.z = (game.mode == gm_heretic ? (t->Feet() - Feet()) : (t->Center() - Center())) / dist;
    }

    return true;
}

/// the missile making a sideways weave step, which may hurt but never explodes it
static const DActor *weaving_missile = NULL;

void DActor::WeaveMove(fixed_t nx, fixed_t ny)
{
    // vanilla A_CStaffMissileSlither and the other weaves ignore a failed P_TryMove: only the thing hit is
    // damaged, and the missile flies on until a momentum move is blocked
    const DActor *outer = weaving_missile;
    weaving_missile = this;
    TryMove(nx, ny, true);
    weaving_missile = outer;
}

// kaboom.
void DActor::ExplodeMissile()
{
    if (this == weaving_missile)
        return;

    // vanilla explodes a missile once per blocked move; a whirlwind that only counts the bump has still been
    // through P_ExplodeMissile, and a second call from CheckMissileSpawn would count it twice
    exploded = true;
    if (type == MT_WHIRLWIND)
        if (++special2 < 60)
            return;
    vel.Set(0, 0, 0);
    SetState(info->deathstate);

    if (game.mode < gm_heretic)
    {
        tics -= P_Random() & 3;

        if (tics < 1)
            tics = 1;
    }

    flags &= ~MF_MISSILE;

    if (info->deathsound)
        S_StartSound(this, info->deathsound); // missile hitting target -sound (e.g. an explosion)
}

/// MF2_FLOORBOUNCE missiles bounce once from floor and immediately explode.
void DActor::FloorBounceMissile()
{
    if (!(flags2 & MF2_FULLBOUNCE))
    {
        vel.z = -vel.z;
        SetState(info->deathstate);
        return;
    }

    // most missiles sink TODO into flag
    if (subsector->sector->floortype >= FLOOR_LIQUID)
    {
        switch (type)
        {
            case MT_SORCFX1:
            case MT_SORCBALL1:
            case MT_SORCBALL2:
            case MT_SORCBALL3:
                break;
            default:
                Remove();
                return;
        }
    }

    // lose energy TODO store the Q factor in mobjinfo....
    switch (type)
    {
        case MT_SORCFX1:
            vel.z = -vel.z; // no energy absorbed
            break;
        case MT_SGSHARD1:
        case MT_SGSHARD2:
        case MT_SGSHARD3:
        case MT_SGSHARD4:
        case MT_SGSHARD5:
        case MT_SGSHARD6:
        case MT_SGSHARD7:
        case MT_SGSHARD8:
        case MT_SGSHARD9:
        case MT_SGSHARD0:
            vel.z *= -0.3f;
            if (abs(vel.z) < 0.5f) // TODO into action func
            {
                SetState(S_NULL);
                return;
            }
            break;
        default:
            vel.z *= -0.7f;
            break;
    }

    vel.x *= 2.0f / 3;
    vel.y *= 2.0f / 3;

    if (info->painsound)
        S_StartSound(this, info->painsound); // for missiles, this is the wall/floor bounce sound
}

// NULLs pointers to objects that will be deleted soon
void DActor::CheckPointers()
{
    Actor::CheckPointers();
    if (nextnode && (nextnode->eflags & MFE_REMOVE))
        nextnode = NULL;
    if (targetnode && (targetnode->eflags & MFE_REMOVE))
        targetnode = NULL;
}

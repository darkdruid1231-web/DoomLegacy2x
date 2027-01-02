// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: p_map.cpp 531 2008-11-02 09:03:56Z smite-meister $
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
/// \brief Movement, collision handling. Shooting and aiming.

/*!
  \defgroup g_physics Physics engine

  The physics engine of Doom Legacy.
 */

/*!
  \defgroup g_collision Collision detection
  \ingroup g_physics

  Stuff used for collision detection and
  interactions between multiple Actors, and Actors and line_t's.
 */

/*!
  \defgroup g_iterators Map geometry iterator functions
  \ingroup g_physics

  Functions and methods used to iterate through Map geometry.
 */

/*!
  \defgroup g_pit Iterator functions for Actors and line_t's
  \ingroup g_iterators

  The PIT functions: Unary functors for Actors and line_t's.
  Return false to stop iteration, true to continue.
 */

/*!
  \defgroup g_trace Trace functions
  \ingroup g_physics

  A trace is a line segment drawn through the Map geometry
  from point A to point B. It may be intercepted by linedefs and Actors.
  These intercept events are recorded using intercept_t.
  Afterwards, the intercepts may be processed using a traverser function.

  The trace system has been modified. Now 'slope' always means tan(angle),
  for sin(angle) we use 'sine'.
 */

/*!
  \defgroup g_ptr Traverser functions for intercept_t's
  \ingroup g_trace

  The PTR functions: Unary functors for intercept_t
  Return false to stop traversal, true to continue.
 */

#include "chex.h"
#include "compat.h"
#include "cvars.h"
#include "g_player.h"
#include "p_hacks.h"
#include "voodoo.h"
#include "monsterinfight.h"
#include "doomdef.h"
#include <math.h>

#include "g_actor.h"
#include "g_blockmap.h"
#include "g_decorate.h"
#include "g_game.h"
#include "g_map.h"
#include "g_pawn.h"
#include "hexen_rules.h"

#include "command.h"
#include "g_damage.h"
#include "m_bbox.h"
#include "m_random.h"
#include "p_maputl.h"
#include "parity_trace_game.h"

#include "p_enemy.h"

#include "r_sky.h"
#include "r_splats.h"

#include "sounds.h"
#include "tables.h"
#include "torque.h"
#include "z_zone.h"


//===========================================
//  Radius iteration
//===========================================

static Actor *tmthing; // initiator for iteration, used by some PIT_* functions
static Actor *vtmthing; // vanilla P_CheckPosition's tmthing: only CheckPosition changes it
Actor *P_GetTmThing() { return vtmthing; }
void P_SetTmThing(Actor *a) { vtmthing = a; }
static bbox_t tmb;     // bounding box, used by line PIT_* functions

/// 1x FixedMul on raw fixed point values.
static inline int SlideFixedMul(int a, int b)
{
    return int((Sint64(a) * Sint64(b)) >> 16);
}


// iterates lines around (x,y) using func
bool blockmap_t::IterateLinesRadius(fixed_t x, fixed_t y, fixed_t radius, line_iterator_t func)
{
    validcount++; // used by LinesIterator to make sure we only process a line once
    tmb.Set(x, y, radius);

    // check lines within box
    int xl = max(0, BlockX(tmb[BOXLEFT]));
    int xh = min(BlockX(tmb[BOXRIGHT]), width - 1);
    int yl = max(0, BlockY(tmb[BOXBOTTOM]));
    int yh = min(BlockY(tmb[BOXTOP]), height - 1);

    for (int bx = xl; bx <= xh; bx++)
        for (int by = yl; by <= yh; by++)
            if (!LinesIterator(bx, by, func))
                return false;

    return true;
}

static fixed_t tmx, tmy; // temporary tmthing position, used by some thing PIT_* functions

bool blockmap_t::IterateThingsBox(fixed_t left, fixed_t bottom, fixed_t right, fixed_t top, fixed_t grow,
                                  thing_iterator_t func)
{
    int xl = max(0, BlockX(left - grow));
    int xh = min(BlockX(right + grow), width - 1);
    int yl = max(0, BlockY(bottom - grow));
    int yh = min(BlockY(top + grow), height - 1);

    for (int bx = xl; bx <= xh; bx++)
        for (int by = yl; by <= yh; by++)
            if (!ThingsIterator(bx, by, func))
                return false;
    return true;
}

// iterates things around (x,y) using func
/// yfirst: walk the blocks row by row (1x P_RadiusAttack); otherwise column by column (P_CheckPosition)
// Vanilla Hexen keeps the mover in globals (tmthing, tmx, tmy). If a hit inside the walk makes something
// else check its position (a monster woken by a Wraithverge spirit steps at once), the rest of the walk is
// done for that one, and the spirit touches nothing more. Only its demos need that. Kept to the spirits,
// where it was seen.
static unsigned check_serial = 0; ///< position checks made so far
static unsigned walk_serial = 0;  ///< the check the current walk of things belongs to
static bool walk_spirit = false;  ///< the current walk is a Wraithverge spirit's

static bool WalkClobbered()
{
    return walk_spirit && walk_serial != check_serial && demoplayback && demo_raven && game.mode == gm_hexen;
}

bool blockmap_t::IterateThingsRadius(fixed_t x, fixed_t y, fixed_t radius, thing_iterator_t func, bool yfirst)
{
    tmx = x;
    tmy = y;

    int xl = max(0, BlockX(x - radius));
    int xh = min(BlockX(x + radius), width - 1);
    int yl = max(0, BlockY(y - radius));
    int yh = min(BlockY(y + radius), height - 1);

    if (yfirst)
    {
        for (int by = yl; by <= yh; by++)
            for (int bx = xl; bx <= xh; bx++)
                if (!ThingsIterator(bx, by, func))
                    return false;
        return true;
    }

    for (int bx = xl; bx <= xh; bx++)
        for (int by = yl; by <= yh; by++)
            if (!ThingsIterator(bx, by, func))
                return false;

    return true;
}

//===========================================
//  Movement
//===========================================

const float SHOOTFRAC = 36.0 / 56; ///< fraction of Actor height where shots start
extern const fixed_t MAXSTEP = 24; ///< Max Z move up or down without jumping. Above this, a height
                                   ///< difference is considered a 'dropoff'.
const fixed_t MAXWATERSTEP = 37;   ///< Same, but in water.

/*!
  Attempt to move to a new position, crossing special lines in the way.
  \return An std::pair where first member is true if move succeeded, and the second a
  position_check_t* for the new position.
 */
pair<bool, position_check_t *> Actor::TryMove(fixed_t nx, fixed_t ny, bool allowdropoff, int dropoff_kind)
{
    // Snapshots the move only when a trace window is hot. Destructor logs the result
    // of whichever return fires, so a disabled trace does not format anything.
    struct TryTr
    {
        Actor *self;
        fixed_t x0, y0, nx, ny;
        bool on;
        bool have;
        bool ok;
        position_check_t *ccc;
        TryTr(Actor *a, fixed_t nx_, fixed_t ny_)
            : self(a), x0(0), y0(0), nx(nx_), ny(ny_), on(false), have(false), ok(false), ccc(NULL)
        {
            if (!parity_trace_hot || !PT_WantMove(a))
                return;
            on = true;
            x0 = a->pos.x;
            y0 = a->pos.y;
        }
        void mark(bool ok_, position_check_t *c)
        {
            if (!on)
                return;
            have = true;
            ok = ok_;
            ccc = c;
        }
        ~TryTr()
        {
            if (have)
                PT_TryMove(self, x0, y0, nx, ny, ok, ccc);
        }
    } tr(this, nx, ny);
#define TRY_RETURN(okv)                                          \
    do                                                           \
    {                                                            \
        tr.mark((okv), ccc);                                     \
        return pair<bool, position_check_t *>((okv), ccc);       \
    } while (0)

    vec_t<fixed_t> newpos(nx, ny, pos.z);

    // TODO the problems with the collision check code are
    // No traces are used, rather blockmapcells are iterated one by one by PIT_CheckLine, and we
    // stop when the first blocking thing/line is found => 1) there might be others we actually hit
    // first. If the iteration is stopped by a line we have immediate collision damage and impact
    // activation. z fit is only checked later, possible z-blocking lines are pushed to spechit.
    // Here, when we notice that move is not OK due to failed CheckPosition or z-blocking,
    // 2) we AGAIN give collision damage and do impact activation for entire spechit.
    // If z fit ok, all crossings in spechit are processed.

    Actor *floor_thing = NULL;
    position_check_t *ccc = CheckPosition(newpos, PC_MOVE);
    ccc->floatok = false;
    if (ccc->block_thing)
        xy_blocked_by_thing = true;

    if (!ccc->xy_move_ok)
    {
        // blocked by an unpassable line or an Actor
        if (ccc->block_thing)
        {
            // try to climb on top of it
            // 1x (Doom): only a player (MF2_PASSMOBJ, P_CheckOnmobj) climbs onto a blocking thing
            // a vanilla demo (version < 111) never climbs onto a thing (1x p_map.c:1226)
            // Heretic and Hexen: only a player, and not onto another player (p_map.c P_TryMove)
            if (((game.mode == gm_hexen && Inherits<PlayerPawn>() && !ccc->block_thing->Inherits<PlayerPawn>()) ||
                 (game.mode < gm_heretic && Inherits<PlayerPawn>() && game.demoversion >= 111)) &&
                ccc->block_thing->Top() - Feet() <= MAXSTEP &&
                // ccc->block_thing->subsector->sector->ceilingheight - ccc->block_thing->Top() >=
                // height &&
                ccc->op.top - ccc->block_thing->Top() >= height)
                floor_thing = ccc->block_thing;
            else
                TRY_RETURN(false);
        }
        else
        {
            // must be a blocking line
            CheckLineImpact(ccc->spechit);
            TRY_RETURN(false);
        }
    }

    // xy move is OK, or at least we may climb on top of the blocking Actor
    // handle z-lineclip and spechit
    if (!(flags & MF_NOCLIPLINE))
    {
        // do we fit in the z direction?
        if (ccc->op.Range() < height)
        {
            CheckLineImpact(ccc->spechit);
            // Heretic P_XYMovement removes a missile (no explosion) when ceilingline's
            // backsector has a sky ceiling, whatever the opening was.
            // (ceilingline is only set when the line's opening top is below the
            // ceiling of the sector at the destination point.)
            if (game.mode == gm_heretic && ccc->block_line && ccc->block_line->backsector &&
                ccc->block_line->backsector->SkyCeiling())
            {
                const line_t *bl = ccc->block_line;
                fixed_t optop = bl->frontsector->ceilingheight < bl->backsector->ceilingheight
                                    ? bl->frontsector->ceilingheight
                                    : bl->backsector->ceilingheight;
                if (optop < mp->GetSubsector(newpos.x, newpos.y)->sector->ceilingheight)
                    ccc->skyimpact = true;
            }
            TRY_RETURN(false);
        }

        ccc->floatok = true; // if we float to the correct height first, we will fit

        // When flying, we have a slight z-directional autopilot for convenience
        if (eflags & MFE_FLY)
        {
            if (Top() > ccc->op.top)
            {
                vel.z = -8;
                TRY_RETURN(false);
            }
            else if (Feet() < ccc->op.bottom && ccc->op.Drop() > MAXSTEP)
            {
                vel.z = 8;
                TRY_RETURN(false);
            }
        }

        // do we hit the upper texture?
        // (written as a difference: vanilla Heretic's floor fire spawns at a z whose Top() would wrap)
        if (ccc->op.top - Feet() < height &&
            !(flags2 & MF2_CEILINGHUGGER)) // ceilinghuggers step down any amount
        {
            CheckLineImpact(ccc->spechit);
            ccc->skyimpact = ccc->op.top_sky;
            TRY_RETURN(false); // must lower itself to fit
        }

        // do we hit the lower texture without being able to climb the step?
        if (ccc->op.bottom > Feet() &&
            !(flags2 & MF2_FLOORHUGGER)) // floorhuggers step up any amount
        {
            // easier to move in water / climb out of water
            fixed_t maxstep = (eflags & MFE_UNDERWATER) ? MAXWATERSTEP : MAXSTEP;
            if ((eflags & MFE_UNDERWATER) && (eflags & MFE_TOUCHWATER) && subsector->sector->ffloors &&
                game.demoversion >= LEGACY_VERSION && Inherits<PlayerPawn>())
                maxstep = 76; // at the surface of deep water players pull themselves out

            // 1x p_map.c:1478 and 1807: before Legacy 144 a missile is not stopped by a
            // low step. TryMove only rejects a step taller than 24, and ZMovement then
            // explodes the missile if it is still at or below the floor. From version 144
            // the line check stops a missile whose feet are under the opening.
            if ((flags & MF_MISSILE && game.mode < gm_heretic && game.demoversion >= 144) ||
                ccc->op.bottom - Feet() > maxstep)
            {
                CheckLineImpact(ccc->spechit);
                ccc->skyimpact = ccc->op.bottom_sky;
                TRY_RETURN(false); // too big a step up
            }
        }

        // MBF: bouncers under gravity do not step up more than 16 (1x p_map.c:2343)
        if (P_MbfAI() &&
            compat::BouncerStepTooHigh((flags3 & MF3_BOUNCES) != 0,
                                       (flags & (MF_MISSILE | MF_NOGRAVITY)) != 0,
                                       P_ActorSentient(this), (ccc->op.bottom - pos.z).Float()))
            TRY_RETURN(false);

        // MBF: falling objects do not go up too many steps (1x p_map.c:2349)
        if (P_MbfAI() && (eflags & MFE_FALLING) &&
            (ccc->op.bottom - pos.z).value() >
                SlideFixedMul(vel.x.value(), vel.x.value()) + SlideFixedMul(vel.y.value(), vel.y.value()))
            TRY_RETURN(false);

        // 1x p_map.c:2210-2337: the dropoff line only stays noted for a move over a real dropoff
        if (ccc->dropoffline &&
            ((flags & (MF_DROPOFF | MF_FLOAT)) || ccc->op.Drop() <= MAXSTEP))
            ccc->dropoffline = NULL;

        // are we afraid of the dropoff?
        // 1x P_TryMove only applies this when a contacted line lowered tmr_dropoffz
        // (tmr_dropoffline). A higher neighbor that raises the floor opening is not a ledge.
        // Vanilla Heretic and Hexen apply it for any ledge under the new position (tmfloorz -
        // tmdropoffz > 24), not only when a contacted line is a dropoff line.  So does vanilla Doom,
        // whose demos go out of step when a monster climbs two steps at once.
        const bool any_ledge = game.mode >= gm_heretic || VanillaDoomDemo();
        if ((ccc->dropoffline || any_ledge) && !allowdropoff && !(flags & MF_DROPOFF) &&
            !(eflags & MFE_BLASTED))
            if (ccc->op.Drop() > MAXSTEP)
            {
                compat::State &cs = compat::Get();
                compat::DropoffSetup setup =
                    compat::SetupDropoff(cs, cv_mbf_dropoff.value, cv_mbf_dog_jumping.value, 148);
                compat::DropoffInput in;
                in.kind = compat::DropoffKind(dropoff_kind);
                in.floorz = ccc->op.bottom.Float();
                in.dropoffz = ccc->op.lowfloor.Float();
                in.thing_z = pos.z.Float();
                in.thing_floorz = floorz.Float();
                in.thing_dropoffz = dropoffz.Float();
                in.has_target = (target != NULL);
                in.target_z = target ? target->pos.z.Float() : 0.0f;
                // 1x p_map.c:2210: things with MF_DROPOFF or MF_FLOAT ignore dropoffs
                in.ignores_dropoff = (flags & (MF_DROPOFF | MF_FLOAT)) != 0;
                in.no_gravity = (flags & MF_NOGRAVITY) != 0;
                in.standing_on_thing = (floor_thing != NULL);
                in.scrolling = false;
                in.demoversion = 0;
                compat::DropoffResult dr = compat::DecideDropoff(cs, setup, in);
                ccc->felldown = dr.felldown;
                if (dr.result == compat::DROPOFF_RESULT_BLOCK)
                    TRY_RETURN(false); // don't go over a dropoff (unless blasted)
            }

        // are we unable to leave the floor texture? (water monsters)
        if (flags2 & MF2_CANTLEAVEFLOORPIC &&
            (ccc->op.bottompic != subsector->sector->floorpic || ccc->op.bottom != Feet()))
            TRY_RETURN(false);
    }

    // the move is ok, so link the thing into its new position
    UnsetPosition();

    fixed_t oldx = pos.x;
    fixed_t oldy = pos.y;
    // What walks on a slope stays on it, up and down.  Where two do not quite meet, the way up is a step, which
    // the view of a player goes over smoothly.
    const fixed_t climb = ccc->op.bottom - pos.z, went = abs(newpos.x - oldx) + abs(newpos.y - oldy);
    if (pos.z == floorz && vel.z <= 0 && !floor_thing && !(flags & (MF_NOGRAVITY | MF_NOCLIPLINE | MF_MISSILE)) &&
        !(eflags & MFE_FLY) &&
        (subsector->sector->floorslope || mp->GetSubsector(newpos.x, newpos.y)->sector->floorslope) &&
        climb <= went / 2 && -climb <= went)
        newpos.z = ccc->op.bottom;
    pos = newpos;

    // added:28-02-98:
    if (floor_thing)
        eflags &= ~MFE_ONGROUND; // not on real floor
    else
        eflags |= MFE_ONGROUND;

    floorz = ccc->op.bottom;
    floor_pic = ccc->floor_pic;
    dropoffz = ccc->op.lowfloor;
    ceilingz = ccc->op.top;
    SetPosition();

    // Heretic fake water...
    // (vanilla Heretic P_TryMove clips the feet of anything over a liquid floor, airborne or not)
    if ((flags2 & MF2_FOOTCLIP) && (subsector->sector->floortype >= FLOOR_LIQUID) &&
        (game.mode == gm_heretic || Feet() == subsector->sector->FloorAt(pos.x, pos.y)))
        floorclip = FOOTCLIPSIZE;
    else
        floorclip = 0;

    // if any special lines were hit, do the effect
    if (!(flags & MF_NOCLIPLINE))
    {
        while (ccc->spechit.size())
        {
            // see if the line was crossed
            line_t *ld = ccc->spechit.back();
            ccc->spechit.pop_back();

            int side = P_PointOnLineSide(pos.x, pos.y, ld);
            int oldside = P_PointOnLineSide(oldx, oldy, ld);
            if (side != oldside && ld->special)
            {
                if (flags2 & MF2_MCROSS && mp->ActivateLine(ld, this, oldside, SPAC_MCROSS))
                    continue;

                if (flags2 & MF2_PCROSS && mp->ActivateLine(ld, this, oldside, SPAC_PCROSS))
                    continue;

                // vanilla Heretic P_CrossSpecialLine lets every thing cross; the lines allow the non players
                if ((flags & (MF_PLAYER | MF_MONSTER)) || game.mode == gm_heretic)
                    mp->ActivateLine(ld, this, oldside, SPAC_CROSS);
            }
        }
    }

    TRY_RETURN(true);
}
#undef TRY_RETURN

//=====================================================================
//              Actor position checking and setting
//=====================================================================

/// \brief Unlinks an Actor from all blockmap and sector lists
/*!
  On each position change, BLOCKMAP and other lookups maintaining lists of things inside
  these structures need to be updated.
  This function should _only_ be called in an unset/set sequence, or when
  an Actor is completely removed from a Map.
*/
void Actor::UnsetPosition(bool clear_touching_sectorlist)
{
    // Free touching_sectorlist.
    // Must be done before Actor is deleted or removed, otherwise optional.
    // In SetPosition(), we'll keep any nodes that represent
    // sectors the Thing still touches. We'll add new ones then, and
    // delete any nodes for sectors the Thing has vacated. Then we'll
    // put it back into touching_sectorlist. It's done this way to
    // avoid a lot of deleting/creating for nodes, when most of the
    // time you just get back what you deleted anyway.
    if (clear_touching_sectorlist && touching_sectorlist)
    {
        msecnode_t::DeleteSectorlist(touching_sectorlist);
        touching_sectorlist = NULL;
    }

    if (!(flags & MF_NOSECTOR))
    {
        // inert things don't need to be in blockmap?
        // unlink from sector
        if (snext)
            snext->sprev = sprev;

        if (sprev)
            sprev->snext = snext;
        else
            subsector->sector->thinglist = snext;

        sprev = snext = NULL;
    }

    if (!(flags & MF_NOBLOCKMAP))
    {
        // inert things don't need to be in blockmap
        // unlink from blockmap
        if (bnext)
            bnext->bprev = bprev;

        if (bprev)
            bprev->bnext = bnext;
        else
            mp->blockmap->Replace(pos.x, pos.y, bnext);

        bprev = bnext = NULL;
    }
}

/// \brief Links an Actor into blockmap and a sector lists
/*!
  Tries to link the Actor to its current position.
  Does NOT check whether it actually fits there.
*/
void Actor::SetPosition()
{
    // link into subsector
    subsector_t *ss = mp->GetSubsector(pos.x, pos.y);
    subsector = ss;

    if (!(flags & MF_NOSECTOR))
    {
        // some things don't go into the sector links
        sector_t *sec = ss->sector;
#ifdef PARANOIA
        if (sprev != NULL || snext != NULL)
            I_Error("Actor::SetPosition: thing at (%d, %d) is already linked",
                    pos.x.floor(),
                    pos.y.floor());
#endif

        sprev = NULL;
        snext = sec->thinglist;

        if (sec->thinglist)
            sec->thinglist->sprev = this;

        sec->thinglist = this;

        // SoM: 4/6/2000
        //
        //  Collect the sectors the object will live in by looking at
        //  the existing touching_sectorlist and adding new nodes and deleting
        //  obsolete ones.
        //  When a node is deleted, its sector links (the links starting
        //  at sector_t->touching_thinglist) are broken. When a node is
        //  added, new sector links are created.
        mp->CreateSecNodeList(this, pos.x, pos.y);
    }

    // Link into blockmap. Inert things don't need to be in the blockmap.
    if (!(flags & MF_NOBLOCKMAP))
    {
        bprev = NULL;
        bnext = mp->blockmap->Replace(pos.x, pos.y, this);
        if (bnext)
            bnext->bprev = this;
    }
}

//===========================================
//           MOVEMENT ITERATORS
//===========================================

static void CheckForPushSpecial(line_t *line, int side, Actor *thing)
{
    if (line->special)
    {
        if (thing->flags2 & MF2_PUSHWALL)
            thing->mp->ActivateLine(line, thing, side, SPAC_PUSH);
        else if (thing->flags2 & MF2_IMPACT)
            thing->mp->ActivateLine(line, thing, side, SPAC_IMPACT);
    }
}

//
// Checks if a colliding actor triggers shootable or pushable linedefs
//
void Actor::CheckLineImpact(vector<line_t *> &spechit)
{
    int n = spechit.size();
    if (game.mode == gm_hexen)
    {
        // vanilla pushline: a blasted thing is hurt whenever its move fails, with or without special lines
        if (!(flags & MF_NOCLIPLINE) && (eflags & MFE_BLASTED))
            Damage(NULL, NULL, int(mass / 32.0f));
    }
    if (!n || (flags & MF_NOCLIPLINE))
        return;

    // monsters don't shoot triggers (wrong) TODO
    if (owner && !(owner->flags & MF_PLAYER))
        return;

    if (game.mode != gm_hexen && (eflags & MFE_BLASTED))
    {
        Damage(NULL, NULL, int(mass / 32.0f));
    }

    for (int i = n - 1; i >= 0; i--)
    {
        line_t *ld = spechit[i];
        int side = P_PointOnLineSide(pos.x, pos.y, ld);
        CheckForPushSpecial(ld, side, this);
    }
}

/// Data for PIT_CheckThing and PIT_CheckLine, also holds the return value of last call to
/// Actor::CheckPosition()
static position_check_t PC_data;

/// \brief Checks if an Actor is physically collided by another.
/// \ingroup g_collision
/// \ingroup g_pit
/*!
  Iterator function for Actor->Actor collision checks. tmthing collides, thing gets collided.
  Sets PC_data.block_thing, calls Actor::Touch.
*/
static bool PIT_CheckThing(Actor *thing)
{
    if (WalkClobbered())
        return true;

    // early out: unless thing has one of these qualifiers, it's immaterial to us
    if (PC_data.mode & Actor::PC_TOUCH_THINGS)
    {
        if (!(thing->flags & (MF_SOLID | MF_SPECIAL | MF_SHOOTABLE)) &&
            !(P_MbfAI() && (thing->flags3 & MF3_TOUCHY)))
            return true;
    }
    else
    {
        if (!(thing->flags & MF_SOLID))
            return true;
    }

    // don't clip against self
    if (thing == tmthing)
        return true;

    if (thing->flags & MF_NOCLIPTHING)
        return true;

    // outside XY reach?
    fixed_t blockdist = thing->radius + tmthing->radius;
    if (abs(thing->pos.x - tmx) >= blockdist || abs(thing->pos.y - tmy) >= blockdist)
        return true; // didn't hit it

    // no Z checking for teleportation yet
    if (PC_data.mode & Actor::PC_TELEFRAG)
    {
        PC_data.thingshit.push_back(thing);
        return true;
    }

    // semi-hack to handle Heretic and Hexen monsters which cannot pass over each other.
    // 1x p_map.c:1344-1392 (Doom): only players (they have MF2_PASSMOBJ), missiles and non-solid bouncers
    // test the height of another thing. A skull or monster collides with a thing at any height.
    bool heretic_passmobj = false;
    if (game.mode == gm_heretic)
    {
        // vanilla Heretic: only these movers have MF2_PASSMOBJ; items and corpses are blocked at any height
        if (tmthing->Inherits<PlayerPawn>() && (!(tmthing->flags & MF_CORPSE) || tmthing->heretic_corpse_passmobj))
            heretic_passmobj = true;
        else if (DActor *da = tmthing->Inherits<DActor>())
        {
            if (!(tmthing->flags & MF_CORPSE))
                switch (da->type)
                {
                    case MT_POD: case MT_CHICKEN: case MT_MUMMY: case MT_MUMMYLEADER:
                    case MT_MUMMYGHOST: case MT_MUMMYLEADERGHOST: case MT_BEAST: case MT_SNAKE:
                    case MT_HHEAD: case MT_CLINK: case MT_WIZARD: case MT_IMP: case MT_IMPLEADER:
                    case MT_HKNIGHT: case MT_KNIGHTGHOST: case MT_SORCERER1: case MT_SORCERER2:
                    case MT_MINOTAUR:
                        heretic_passmobj = true;
                        break;
                    default:
                        break;
                }
        }
    }
    const bool z_reach_check = (game.mode == gm_heretic) ? (heretic_passmobj || (tmthing->flags & MF_MISSILE))
                               : (game.mode >= gm_heretic) ? false // Hexen has its own test below
                               : VanillaDoomDemo() ? (tmthing->flags & MF_MISSILE) != 0 // things are endlessly tall
                               : (tmthing->Inherits<PlayerPawn>() || (tmthing->flags & MF_MISSILE) ||
                                  ((tmthing->flags3 & MF3_BOUNCES) && !(tmthing->flags & MF_SOLID)));
    // 1x p_map.c:1183: before v1.12 a solid thing blocks a monster at any height.
    // A player has MF2_PASSMOBJ, so the height test still lets the player walk
    // over a monster standing on a lower floor. Missiles use that test too.
    const bool solid_any_height = game.demoversion < 111 && game.mode < gm_heretic &&
                                  !(tmthing->flags & MF_MISSILE) &&
                                  !tmthing->Inherits<PlayerPawn>();
    // Heretic PIT_CheckThing: imps and wizards never fly over each other
    if (game.mode == gm_heretic && z_reach_check)
    {
        const int a = P_ActorType(tmthing), b = P_ActorType(thing);
        if ((a == MT_IMP || a == MT_WIZARD) && (b == MT_IMP || b == MT_WIZARD))
            return false;
    }

    if (game.mode == gm_hexen)
    {
        // only the mover's MF2_PASSMOBJ counts, which P_KillMobj clears
        // (a missile has only its own strict height test, except the bat, which vanilla flags too)
        const bool passmobj = !(tmthing->flags2 & MF2_NOPASSMOBJ) && !(tmthing->flags & MF_CORPSE) &&
                              (!(tmthing->flags & MF_MISSILE) || P_ActorType(tmthing) == MT_BAT);
        if (passmobj && P_ActorType(tmthing) == MT_BISHOP && P_ActorType(thing) == MT_BISHOP)
            return false; // bishops don't fly over each other
        if (hexen::PassesThing(passmobj, (tmthing->flags & MF_MISSILE) != 0, (thing->flags & MF_SPECIAL) != 0,
                               tmthing->Feet(), tmthing->Top(), thing->Feet(), thing->Top()))
            return true;
    }
    else if (z_reach_check && !solid_any_height)
    {
        // 1x p_map.c PIT_CheckThing: overhead and under are strict. A missile
        // whose feet are exactly on a barrel's top still hits it.
        if (game.mode >= gm_heretic)
        {
            // Heretic PIT_CheckThing: items are exempt (P_TouchSpecialThing has its own reach test)
            if (!(thing->flags & MF_SPECIAL))
            {
                if (tmthing->Feet() > thing->Top())
                    return true; // over
                if (tmthing->Top() < thing->Feet())
                    return true; // under
            }
        }
        else
        {
            if (tmthing->Feet() > thing->Top())
                return true; // over
            if (tmthing->Top() < thing->Feet())
                return true; // under
        }
    }

    // things overlap geometrically

    // two players who are in one another, or one on top of the other, could never get away again (1x and its demos,
    // vanilla Heretic and Hexen and theirs)
    if (game.demoversion >= LEGACY_VERSION && !(demoplayback && demo_raven) &&
        tmthing->Inherits<PlayerPawn>() && thing->Inherits<PlayerPawn>())
    {
        const fixed_t had = max(abs(thing->pos.x - tmthing->pos.x), abs(thing->pos.y - tmthing->pos.y));
        if (had < blockdist && max(abs(thing->pos.x - tmx), abs(thing->pos.y - tmy)) > had)
            return true;
    }

    // MBF: a touchy thing dies when something solid touches it (1x p_map.c:740-765)
    if ((PC_data.mode & Actor::PC_TOUCH_THINGS) && P_MbfAI() && (thing->flags3 & MF3_TOUCHY))
    {
        compat::TouchyTouch tt;
        tt.thing_touchy = true;
        tt.thing_alive = thing->health > 0;
        tt.thing_armed = (thing->eflags & MFE_ARMED) != 0;
        tt.thing_sentient = P_ActorSentient(thing);
        tt.toucher_solid = (tmthing->flags & MF_SOLID) != 0;
        tt.same_type = P_ActorType(thing) == P_ActorType(tmthing);
        tt.players = P_ActorType(thing) == MT_PLAYER;
        int a = P_ActorType(thing), b = P_ActorType(tmthing);
        tt.pain_skull_pair = (a == MT_PAIN && b == MT_SKULL) || (a == MT_SKULL && b == MT_PAIN);
        tt.thing_top = thing->Top().Float();
        tt.thing_z = thing->Feet().Float();
        tt.toucher_top = tmthing->Top().Float();
        tt.toucher_z = tmthing->Feet().Float();
        if (compat::TouchyKills(tt))
        {
            thing->Damage(NULL, NULL, thing->health); // kill it, then carry on
            return true;
        }
    }

    if (PC_data.mode & Actor::PC_TOUCH_THINGS)
    {
        // Touch may spawn or damage things, and spawning calls CheckPosition again. Vanilla
        // P_SpawnMobj does not touch the P_CheckPosition globals, so keep this iteration's.
        Actor *saved_tmthing = tmthing;
        const bbox_t saved_tmb = tmb;
        const fixed_t saved_tmx = tmx, saved_tmy = tmy;
        const position_check_t saved_pc = PC_data;
        const bool touched = tmthing->Touch(thing);
        tmthing = saved_tmthing;
        tmb = saved_tmb;
        tmx = saved_tmx;
        tmy = saved_tmy;
        PC_data = saved_pc;
        if (touched)
        {
            PC_data.block_thing = thing;
            return false;
        }
        else
            return true;
    }
    else
    {
        // first solid thing hit stops the iteration
        PC_data.block_thing = thing;
        return false;
    }
}

/// \brief Checks if a line_t is hit by an Actor.
/// \ingroup g_collision
/// \ingroup g_pit
/*!
  Iterator for Actor->Line collision checking.
  Adjusts PC_data.op.bottom and PC_data.op.top as lines are contacted.
  Sets PC_data.block_line, pushes lines, adds them to spechit vector.
*/
/// The player whose body that is, or NULL.
static const PlayerInfo *Moves(Actor *a)
{
    const PlayerPawn *w = a->Inherits<PlayerPawn>();
    return w ? w->player : NULL;
}

/// The thing is in this railing where it is now, and would not get to the other side of it.
static bool InRail(const line_t *ld)
{
    bbox_t now;
    now.Set(tmthing->pos.x, tmthing->pos.y, tmthing->radius);
    return now.BoxTouchBox(ld->bbox) && now.BoxOnLineSide(ld) == -1 &&
           P_PointOnLineSide(tmthing->pos.x, tmthing->pos.y, ld) == P_PointOnLineSide(PC_data.x, PC_data.y, ld);
}

static bool PIT_CheckLine(line_t *ld)
{
    if (!tmb.BoxTouchBox(ld->bbox))
        return true;

    if (tmb.BoxOnLineSide(ld) != -1)
        return true;

    // A line has been hit.

    // The moving thing's destination position will cross the given line.
    // If this should not be allowed, return false.
    // If the line is special, keep track of it to process later if the move is proven ok.
    // NOTE: specials are NOT sorted by order, so two special lines that are only 8 pixels apart
    // could be crossed in either order.

    PC_data.block_line = ld;

    // some XY lines cannot be crossed no matter what
    if (!ld->backsector || // one-sided line
        (!(tmthing->flags &
           MF_MISSILE) && // missile and Camera can cross uncrossable lines with a backsector
         (ld->flags & ML_BLOCKING ||                                       // block everything
          (ld->flags & ML_BLOCKMONSTERS &&
           (game.mode == gm_hexen ? !tmthing->Inherits<PlayerPawn>() // Hexen: everything but a player
                                  : (tmthing->flags & MF_MONSTER && !(tmthing->flags3 & MF3_FRIEND))))))) // block monsters only, but not friends (MBF)
    {
        // stopped
        if ((PC_data.mode & Actor::PC_TOUCH_LINES) && !(PC_data.mode & Actor::PC_LOOK_ONLY))
        {
            // take damage from impact
            if (tmthing->eflags & MFE_BLASTED)
                tmthing->Damage(NULL, NULL, int(tmthing->mass / 32.0f));

            CheckForPushSpecial(ld, 0, tmthing); // TODO correct side?
        }

        return false;
    }

    // who stands in a barrier when it goes up may get out
    if (ld->barrier && tmthing->mp->Barred(ld, Moves(tmthing)) && !InRail(ld))
        return false;

    // vanilla Hexen P_LineOpening writes tmfloorpic as a side effect: every two-sided line contacted leaves the
    // flat of its higher side there, whether or not it raises the floor
    PC_data.floor_pic = ld->frontsector->floorheight > ld->backsector->floorheight ? ld->frontsector->floorpic
                                                                                  : ld->backsector->floorpic;

    // We need just one check per sector, but a sector can be bordered by
    // several line_t's and hence can appear here more than once.

    const fixed_t old_lowfloor = PC_data.op.lowfloor;
    const fixed_t old_top = PC_data.op.top;
    sector_t *s = ld->frontsector;
    if (s->validcount != validcount)
    {
        s->validcount = validcount;
        PC_data.op.SubtractFromOpening(tmthing, s, PC_data.x, PC_data.y);
    }

    s = ld->backsector;
    if (s->validcount != validcount)
    {
        s->validcount = validcount;
        PC_data.op.SubtractFromOpening(tmthing, s, PC_data.x, PC_data.y);
    }

    // a railing, unless the thing is in it already: then it may get out
    if (ld->rail && !InRail(ld))
        PC_data.op.SubtractRail(tmthing, ld);

    if (PC_data.op.top < old_top)
        PC_data.ceilingline = ld;

    // 1x p_map.c:1699: remember the line that lowers the dropoff
    if (PC_data.op.lowfloor < old_lowfloor)
        PC_data.dropoffline = ld;

    /*
      // No early out, checked at Actor::TryMove
    if (PC_data.op.Range() < tmthing->height)
      return false; // collision? push? TODO
    */

    // crossing the line is possible during this move
    // if contacted a special line, add it to the list
    if (ld->special && PC_data.mode & Actor::PC_TOUCH_LINES)
        PC_data.spechit.push_back(ld);

    return true;
}

//=========================================================================
//                         MOVEMENT CLIPPING
//=========================================================================

/// \brief Actor collision checking
/// \ingroup g_collision
/*!
  Does full Actor->Actor collision checking, XY Actor-line_t collisions.
  Actor does not need to be valid during check. Its z-coordinate will be used in
  finding openings between sectors.
  Crossed special lines are stored into spechit.
  \param[in] mode Should we generate collisions or just check fit?
  \return A position_check_t* describing possible collisions.
 */
static bool WalkThings(blockmap_t *bm, const vec_t<fixed_t> &p, fixed_t radius, bool spirit)
{
    const unsigned outer = walk_serial;
    const bool outer_spirit = walk_spirit;
    walk_spirit = spirit;
    walk_serial = check_serial;
    const bool clear = bm->IterateThingsRadius(p.x, p.y, radius, PIT_CheckThing);
    walk_serial = outer;
    walk_spirit = outer_spirit;
    return clear;
}

position_check_t *Actor::CheckPosition(const vec_t<fixed_t> &p, poscheck_e mode)
{
    // only a monster looking at what is in its way counts, as for the step a woken one takes
    if ((flags & MF_COUNTKILL) && (mode & PC_THINGS))
        check_serial++;
    PC_data.mode = mode; // should we touch or just look?
    tmthing = this;
    vtmthing = this;

    // HACK: for convenience change z temporarily
    fixed_t oldz = pos.z;
    pos.z = p.z;

    bool ret = true;

    // 1x P_CheckPosition (p_map.c:1907-1943) checks the things first and the lines after that: a missile
    // that is blocked by both a thing and a wall hits the thing, and it is never blocked by a line
    // before the things have been touched.
    if (mode & Actor::PC_LINES)
    {
        // The base floor / ceiling is from the subsector that contains the point.
        // Any contacted lines will adjust them closer together.
        subsector_t *ss = mp->GetSubsector(p.x, p.y);

        PC_data.spechit.clear();
        PC_data.block_line = NULL;
        PC_data.dropoffline = NULL;
        PC_data.felldown = false;
        PC_data.skyimpact = false;
        PC_data.ceilingline = NULL;
        PC_data.op.Reset();
        PC_data.x = p.x;
        PC_data.y = p.y;
        PC_data.op.SubtractFromOpening(this, ss->sector, p.x, p.y); // NOTE: uses the Actor z coordinate!
        PC_data.floor_pic = ss->sector->floorpic;
        PC_data.op.lowfloor = PC_data.op.bottom; // necessary if no lines are encountered...
    }

    if (mode & Actor::PC_THINGS)
    {
        tmx = p.x;
        tmy = p.y;

        PC_data.thingshit.clear();
        PC_data.block_thing = NULL;

        // Check things, possibly picking things up.
        // The bounding box is extended by MAXRADIUS because Actors are grouped into mapblocks
        // based on their origin point, and can overlap into adjacent blocks by up to MAXRADIUS
        // units.
        // 1x p_map.c:1919 (DarkWolf95): a thing that is neither solid nor a missile (a falling
        // corpse) is not checked against other things.  In vanilla a solid thing stops a sliding corpse.
        if (!(flags & MF_NOCLIPTHING) &&
            (game.mode >= gm_heretic || (flags & (MF_SOLID | MF_MISSILE)) || VanillaDoomDemo()) &&
            !WalkThings(mp->blockmap, p, radius + MAXRADIUS,
                        Inherits<DActor>() && Inherits<DActor>()->type == MT_HOLY_FX))
            ret = false;
    }

    if ((mode & Actor::PC_LINES) && ret)
    {
        // check lines
        if (!(flags & MF_NOCLIPLINE) &&
            !mp->blockmap->IterateLinesRadius(p.x, p.y, radius, PIT_CheckLine))
            ret = false;
    }

    // a touch can act on this actor (e.g. a charging monster switches state and adjusts its height):
    // keep such a change, as vanilla's PIT_CheckThing does
    if (pos.z == p.z)
        pos.z = oldz;

    PC_data.xy_move_ok = ret;
    return &PC_data;
}

static Actor *onmo_self, *onmo_found;
static fixed_t onmo_x, onmo_y, onmo_z;

/// 1x PIT_CheckOnmobjZ (p_map.c:4794): finds a solid thing overlapping onmo_self at the fake z.
static bool PIT_CheckOnmobjZ(Actor *thing)
{
    if (!(thing->flags & (MF_SOLID | MF_SPECIAL | MF_SHOOTABLE)))
        return true;
    fixed_t blockdist = thing->radius + onmo_self->radius;
    if (abs((thing->pos.x - onmo_x).value()) >= blockdist.value() ||
        abs((thing->pos.y - onmo_y).value()) >= blockdist.value())
        return true;
    if (thing == onmo_self)
        return true;
    if (onmo_z > thing->Top())
        return true;
    if (onmo_z + onmo_self->height < thing->pos.z)
        return true;
    if (thing->flags & MF_SOLID)
        onmo_found = thing;
    return !(thing->flags & MF_SOLID);
}

/// 1x P_CheckOnmobj (p_map.c:4913): fake the z movement of this actor and return the solid
/// thing it would overlap there, if any.
Actor *Actor::CheckOnMobj()
{
    fixed_t z = pos.z + vel.z;
    if (game.mode == gm_heretic && (flags & MF_FLOAT) && target &&
        !(eflags & (MFE_SKULLFLY | MFE_INFLOAT)))
    {
        // vanilla P_FakeZMovement also floats towards the target
        fixed_t dist = P_AproxDistance(pos.x - target->pos.x, pos.y - target->pos.y);
        fixed_t delta = target->pos.z + (height >> 1) - z;
        if (delta < 0 && dist < -(delta * 3))
            z -= FLOATSPEED;
        else if (delta > 0 && dist < (delta * 3))
            z += FLOATSPEED;
    }
    if (z <= floorz)
        z = floorz;
    if (z + height > ceilingz)
        z = ceilingz - height;

    onmo_self = this;
    onmo_found = NULL;
    onmo_x = pos.x;
    onmo_y = pos.y;
    onmo_z = z;
    if (flags & MF_NOCLIPLINE && flags & MF_NOCLIPTHING)
        return NULL;
    mp->blockmap->IterateThingsRadius(pos.x, pos.y, radius + MAXRADIUS, PIT_CheckOnmobjZ);
    return onmo_found;
}

// Returns true if the mobj is not blocked by anything at p, otherwise returns false.
bool Actor::TestLocation(const vec_t<fixed_t> &p)
{
    position_check_t *ccc = CheckPosition(p, PC_FIT);

    return ccc->xy_move_ok && (p.z >= ccc->op.bottom) && (p.z + height <= ccc->op.top);
}

//==========================================================================
// MBF torque: things hanging over a ledge slide off it
//==========================================================================

/// 1x PIT_ApplyTorque (p_map.c:2468): torque from one two-sided line the thing straddles.
static bool PIT_ApplyTorque(line_t *ld)
{
    if (!ld->backsector || !tmb.BoxTouchBox(ld->bbox) || tmb.BoxOnLineSide(ld) != -1)
        return true;

    Actor *mo = tmthing;
    torque::Input in;
    in.ldx = ld->dx.value();
    in.ldy = ld->dy.value();
    in.v1x = ld->v1->x.value();
    in.v1y = ld->v1->y.value();
    in.mox = mo->pos.x.value();
    in.moy = mo->pos.y.value();
    in.moz = mo->pos.z.value();
    in.front_floor = ld->frontsector->floorheight.value();
    in.back_floor = ld->backsector->floorheight.value();
    in.tipcount = mo->tipcount;

    extern angle_t tantoangle[SLOPERANGE + 1];
    torque::Result r = torque::Apply(in, [](int index) {
        return finesine[(tantoangle[index] + ANG90) >> ANGLETOFINESHIFT].value();
    });
    if (r.applies)
    {
        mo->tipcount = r.tipcount;
        mo->vel.x = fixed_t(mo->vel.x.value() + r.dmomx, true);
        mo->vel.y = fixed_t(mo->vel.y.value() + r.dmomy, true);
    }
    return true;
}

/// 1x P_ApplyTorque (p_map.c:2557): torque from every contacted line; marks the thing as falling.
void Actor::ApplyTorque()
{
    const uint32_t oldeflags = eflags;

    tmthing = this;
    mp->blockmap->IterateLinesRadius(pos.x, pos.y, radius, PIT_ApplyTorque);

    // any momentum marks the object as falling
    if (vel.x.value() | vel.y.value())
        eflags |= MFE_FALLING;
    else
        eflags &= ~MFE_FALLING;

    // a thing that has been moving steps up its tipcount to reach equilibrium
    if (!((eflags | oldeflags) & MFE_FALLING))
        tipcount = 0;
    else if (tipcount < torque::MAX_TIPCOUNT)
        tipcount++;
}

//==========================================================================
// Sliding moves
// Allows the player to slide along any angled walls.
//==========================================================================

static float bestslidefrac;
static line_t *bestslideline;
static Actor *slidemo;

// 1x tsm_* (p_map.c:2690): the slide works on the raw fixed point momentum, as 1x does.
static int tsm_bestslidefrac; // fixed point, FRACUNIT+1 = nothing hit
static line_t *tsm_bestslideline;
static int tsm_xmove, tsm_ymove; // raw fixed point, the slide's remaining move

/// \brief Tries sliding along the intercept_t
/// \ingroup g_ptr
/*!
  1x PTR_SlideTraverse (p_map.c:2833).  When a move is blocked by an unpassable line, try
  sliding along it.
*/
static bool PTR_SlideTraverse(intercept_t *in)
{
    line_t *li = in->line;

    if (!(li->flags & ML_TWOSIDED))
    {
        if (P_PointOnLineSide(slidemo->pos.x, slidemo->pos.y, li))
        {
            // don't hit the back side
            return true;
        }
    }
    else
    {
        line_opening_t *open = line_opening_t::Get(li, slidemo);

        if (!(li->barrier && slidemo->mp->Barred(li, Moves(slidemo))) && !(open->Range() < slidemo->height || open->top < slidemo->Top() ||
              open->bottom > slidemo->Feet() + MAXSTEP))
            return true; // this line doesn't block movement
    }

    // the line does block movement,
    // see if it is closer than best so far
    const int frac = int(in->frac * 65536.0f);
    if (frac < tsm_bestslidefrac)
    {
        tsm_bestslidefrac = frac;
        tsm_bestslideline = li;
    }

    return false; // stop
}

/// 1x P_HitSlideLine (p_map.c:2709): adjusts tsm_xmove / tsm_ymove so that the next move will
/// slide along the wall.  On an icy floor a hard hit bounces and loses half the momentum.
static void P_HitSlideLine(line_t *ld)
{
    extern int variable_friction;
    extern float normal_friction;
    const compat::State &cs = compat::Get();

    bool icyfloor = false;
    if (variable_friction)
    {
        if (cs.mbf)
        {
            icyfloor = compat::ApproxDistance(tsm_xmove, tsm_ymove) > (4 << 16) &&
                       slidemo->pos.z <= slidemo->floorz && slidemo->SectorFriction() > normal_friction;
        }
        else if (cs.boom)
        {
            icyfloor = slidemo->pos.z <= slidemo->floorz && slidemo->Inherits<PlayerPawn>() &&
                       slidemo->SectorFriction() > normal_friction;
        }
    }

    if (ld->slopetype == ST_HORIZONTAL)
    {
        if (icyfloor && (abs(tsm_ymove) > abs(tsm_xmove)))
        {
            // bounce, and absorb half the momentum
            tsm_xmove /= 2;
            tsm_ymove = -tsm_ymove / 2;
            S_StartSound(slidemo, sfx_grunt); // 1x sfx_oof
            return;
        }

        tsm_ymove = 0;
        return;
    }

    if (ld->slopetype == ST_VERTICAL)
    {
        if (icyfloor && (abs(tsm_xmove) > abs(tsm_ymove)))
        {
            tsm_xmove = -tsm_xmove / 2;
            tsm_ymove /= 2;
            S_StartSound(slidemo, sfx_grunt);
            return;
        }

        tsm_xmove = 0;
        return;
    }

    // The wall is angled.  Bounce if the angle of approach is less than 45 degrees.
    int side = P_PointOnLineSide(slidemo->pos.x, slidemo->pos.y, ld);

    angle_t lineangle = R_PointToAngle2(0, 0, ld->dx, ld->dy);
    if (side == 1)
        lineangle += ANG180;

    if (game.mode >= gm_heretic)
    {
        // vanilla Heretic and Hexen P_HitSlideLine: truncated fine-angle table lookups, no boom fudge
        angle_t mva = R_PointToAngle2(0, 0, fixed_t(tsm_xmove, true), fixed_t(tsm_ymove, true));
        angle_t dlt = mva - lineangle;
        if (dlt > ANG180)
            dlt += ANG180;
        int la = lineangle >> ANGLETOFINESHIFT;
        int da = dlt >> ANGLETOFINESHIFT;
        int ml = compat::ApproxDistance(tsm_xmove, tsm_ymove);
        int nl = SlideFixedMul(ml, finecosine[da].value());
        tsm_xmove = SlideFixedMul(nl, finecosine[la].value());
        tsm_ymove = SlideFixedMul(nl, finesine[la].value());
        return;
    }

    int movelen = compat::ApproxDistance(tsm_xmove, tsm_ymove);
    angle_t moveangle = R_PointToAngle2(0, 0, fixed_t(tsm_xmove, true), fixed_t(tsm_ymove, true));

    // prevents sudden path reversal due to rounding error
    if (cs.boom)
        moveangle += 10;

    angle_t deltaangle = moveangle - lineangle;
    if (icyfloor && (deltaangle > ANG45) && (deltaangle < (ANG90 + ANG45)))
    {
        // Icy bounce
        moveangle = lineangle - deltaangle;
        movelen /= 2;
        tsm_xmove = SlideFixedMul(movelen, Cos(moveangle).value());
        tsm_ymove = SlideFixedMul(movelen, Sin(moveangle).value());
        S_StartSound(slidemo, sfx_grunt);
        return;
    }

    // Original slide
    if (deltaangle > ANG180)
        deltaangle += ANG180;

    int newlen = SlideFixedMul(movelen, Cos(deltaangle).value());
    tsm_xmove = SlideFixedMul(newlen, Cos(lineangle).value());
    tsm_ymove = SlideFixedMul(newlen, Sin(lineangle).value());
}

// The momentum move is bad, so try to slide along a wall.
// Find the first line hit, move flush to it, and slide along it.
// 1x P_SlideMove (p_map.c:2895), raw fixed point and on the momentum like 1x: the part of the
// momentum that is left after hitting the wall becomes the new momentum.
//
// This is a kludgy mess.
void Actor::SlideMove()
{
    // One line for the whole slide, including the stairstep fallback. Built only
    // when the trace window is hot and this actor is one we were asked to follow.
    struct SlideTr
    {
        Actor *self;
        fixed_t x0, y0, tx, ty;
        bool on;
        bool ok;
        line_t *line;
        SlideTr(Actor *a) : self(a), x0(0), y0(0), tx(0), ty(0), on(false), ok(false), line(NULL)
        {
            if (!parity_trace_hot || !PT_WantMove(a))
                return;
            on = true;
            x0 = a->pos.x;
            y0 = a->pos.y;
            tx = x0 + a->vel.x;
            ty = y0 + a->vel.y;
        }
        ~SlideTr()
        {
            if (on)
                PT_Slide(self, x0, y0, tx, ty, ok, line);
        }
    } slide_tr(this);

    slidemo = this;
    int hitcount = 0;

retry:
    if (++hitcount == 3)
        goto stairstep; // don't loop forever

    {
        int momx = vel.x.value(), momy = vel.y.value();
        fixed_t leadx, leady, trailx, traily;

        // trace along the three leading corners
        if (momx > 0)
        {
            leadx = pos.x + radius;
            trailx = pos.x - radius;
        }
        else
        {
            leadx = pos.x - radius;
            trailx = pos.x + radius;
        }

        if (momy > 0)
        {
            leady = pos.y + radius;
            traily = pos.y - radius;
        }
        else
        {
            leady = pos.y - radius;
            traily = pos.y + radius;
        }

        vec_t<fixed_t> delta(fixed_t(momx, true), fixed_t(momy, true), 0);
        vec_t<fixed_t> corner;

        tsm_bestslidefrac = 65536 + 1;

        corner.x = leadx;
        corner.y = leady;
        mp->blockmap->PathTraverse(corner, corner + delta, PT_ADDLINES, PTR_SlideTraverse);

        corner.x = trailx;
        corner.y = leady;
        mp->blockmap->PathTraverse(corner, corner + delta, PT_ADDLINES, PTR_SlideTraverse);

        corner.x = leadx;
        corner.y = traily;
        mp->blockmap->PathTraverse(corner, corner + delta, PT_ADDLINES, PTR_SlideTraverse);

        // move up to the wall
        if (tsm_bestslidefrac == 65536 + 1)
            goto stairstep; // the move must have hit the middle, so stairstep

        // fudge a bit to make sure it doesn't hit
        tsm_bestslidefrac -= 0x800;
        if (tsm_bestslidefrac > 0)
        {
            const int newx = SlideFixedMul(momx, tsm_bestslidefrac);
            const int newy = SlideFixedMul(momy, tsm_bestslidefrac);

            if (!TryMove(pos.x + fixed_t(newx, true), pos.y + fixed_t(newy, true), true).first)
                goto stairstep;
        }

        // Now continue along the wall.  First calculate the remainder.
        tsm_bestslidefrac = 65536 - (tsm_bestslidefrac + 0x800);

        if (tsm_bestslidefrac > 65536)
            tsm_bestslidefrac = 65536;

        if (tsm_bestslidefrac <= 0)
        {
            slide_tr.ok = true;
            slide_tr.line = tsm_bestslideline;
            return;
        }

        // vanilla reads the momentum again here: a teleport during the first move has zeroed it
        momx = vel.x.value();
        momy = vel.y.value();
        tsm_xmove = SlideFixedMul(momx, tsm_bestslidefrac);
        tsm_ymove = SlideFixedMul(momy, tsm_bestslidefrac);

        P_HitSlideLine(tsm_bestslideline); // clip the moves

        vel.x = fixed_t(tsm_xmove, true);
        vel.y = fixed_t(tsm_ymove, true);

        // 1x p_map.c:2990 (killough): the bob momentum may not exceed the slid world momentum
        if (PlayerPawn *pp = Inherits<PlayerPawn>())
            if (pp->player && pp->player->pawn == pp && game.mode != gm_heretic && game.mode != gm_hexen)
            {
                if (abs(pp->bob_momx) > abs(tsm_xmove))
                    pp->bob_momx = tsm_xmove;
                if (abs(pp->bob_momy) > abs(tsm_ymove))
                    pp->bob_momy = tsm_ymove;
            }

        if (!TryMove(pos.x + vel.x, pos.y + vel.y, true).first)
            goto retry;
        slide_tr.ok = true;
        slide_tr.line = tsm_bestslideline;
        return;
    }

stairstep:
    slide_tr.ok = false;
    slide_tr.line = tsm_bestslideline;
    // Allow things to drop off.
    if (!TryMove(pos.x, pos.y + vel.y, true).first)
        TryMove(pos.x + vel.x, pos.y, true);
}

//============================================================================
// Bouncing from walls
//============================================================================

/// \brief Checks if an Actor will bounce from the intercept
/// \ingroup g_ptr
/*!
  Uses the slidemove static variables.
*/
static bool PTR_BounceTraverse(intercept_t *in)
{
    line_t *li = in->line;

    if (!(li->flags & ML_TWOSIDED))
    {
        if (P_PointOnLineSide(slidemo->pos.x, slidemo->pos.y, li))
            return true; // don't hit the back side
    }
    else
    {
        line_opening_t *open = line_opening_t::Get(li, slidemo);

        // will it fit through?
        if (game.mode == gm_hexen)
        {
            // Raven PTR_BounceTraverse: the opening must be as tall as the mover and clear its head
            if (open->top - open->bottom >= slidemo->height && open->top - slidemo->pos.z >= slidemo->height)
                return true;
        }
        else if (open->top >= slidemo->Top() && open->bottom <= slidemo->Feet())
            return true; // this line doesn't block movement
    }

    // the line does block movement, see if it is closer than best so far
    if (in->frac < bestslidefrac)
    {
        bestslidefrac = in->frac;
        bestslideline = li;
    }

    return false; // stop
}

///
void Actor::BounceWall(fixed_t nx, fixed_t ny)
{
    // Raven p_map.c P_BounceWall: the lead corner and the trace follow the momentum, and the result is
    // written back to the momentum
    (void)nx;
    (void)ny;
    vec_t<fixed_t> delta(vel.x, vel.y, 0);
    vec_t<fixed_t> corner;

    fixed_t leadx, leady;

    slidemo = this;

    // trace from leading corner
    if (delta.x > 0)
        leadx = pos.x + radius;
    else
        leadx = pos.x - radius;

    if (delta.y > 0)
        leady = pos.y + radius;
    else
        leady = pos.y - radius;

    bestslidefrac = 2;
    bestslideline = NULL;

    corner.x = leadx;
    corner.y = leady;
    mp->blockmap->PathTraverse(corner, corner + delta, PT_ADDLINES, PTR_BounceTraverse);

    if (!bestslideline)
        return;

    int side = P_PointOnLineSide(pos.x, pos.y, bestslideline);
    angle_t lineangle = R_PointToAngle2(0, 0, bestslideline->dx, bestslideline->dy);
    if (side == 1)
        lineangle += ANG180;

    angle_t moveangle = R_PointToAngle2(0, 0, delta.x, delta.y);
    angle_t newangle = 2 * lineangle - moveangle;

    newangle >>= ANGLETOFINESHIFT;

    fixed_t movelen = 0.75 * P_AproxDistance(delta.x, delta.y); // lose energy in the bounce

    if (movelen < 1)
        movelen = 2;

    vel.x = movelen * finecosine[newangle];
    vel.y = movelen * finesine[newangle];
}

//==========================================================================
//   Line traces, autoaim, shooting with instahit weapons
//==========================================================================

/// i/o variables
static Actor *shootthing; ///< Instigator of the trace.
static bool interact;     ///< shoot or just trace?

static bool hitsky;         ///< Did we hit a sky plane or wall?
static Actor *target_actor; ///< Actor that got hit (or NULL)
line_t *target_line;        ///< line_t that got hit (or NULL)

static float bottomsine, topsine; // vertical aiming range

mobjtype_t PuffType = MT_PUFF; ///< for Actor::LineAttack

/// \brief Aiming up and down for missile attacks.
/// \ingroup g_ptr
/*!
  Seeks targets along the trace between bottomsine and topsine.
  Sets target_actor when a target is found.
  Returns true if the thing is not shootable, else continue through..
*/
static bool aim_reject_friends = false; ///< 1x la_reject_flags
int doom_aimslope = 0;

/// 1x FixedDiv for aim slopes. a and b are 16.16.
static int DoomFixedDiv(int a, int b)
{
    if (b == 0)
        return (a < 0) ? INT32_MIN : INT32_MAX;
    if ((abs(a) >> 14) >= abs(b))
        return ((a ^ b) < 0) ? INT32_MIN : INT32_MAX;
    return int(double(a) / double(b) * 65536.0);
}

static bool PTR_AimTraverse(intercept_t *in)
{
    float dist = trace.length * in->frac; // 3D distance

    if (in->isaline)
    {
        line_t *li = in->line;

        if (!(li->flags & ML_TWOSIDED) || (li->barrier && shootthing->mp->Barred(li, NULL)))
            return false; // stop

        // Crosses a two sided line.
        // A two sided line will restrict the possible target ranges.
        line_opening_t *open = line_opening_t::Get(li, shootthing); // TODO wrong, but...

        if (open->Range() <= 0)
            return false; // stop

        float temp;

        if (li->frontsector->floorheight != li->backsector->floorheight)
        {
            temp = (open->bottom - trace.start.z).Float() / dist;
            if (temp > bottomsine)
                bottomsine = temp;
        }

        if (li->frontsector->ceilingheight != li->backsector->ceilingheight)
        {
            temp = (open->top - trace.start.z).Float() / dist;
            if (temp < topsine)
                topsine = temp;
        }

        if (topsine <= bottomsine)
            return false; // stop

        // trace.sin_pitch is the sine of the pitch from the hitscan origin to the target midpoint
        // (set in P_AimLineAttack as (toptarget+bottomtarget)/2 / dist). It IS the correct
        // vertical-aim component for clipping hitscan rays against 3D floors.
        if (li->frontsector->ffloors || li->backsector->ffloors)
        {
            int frontflag = P_PointOnLineSide(trace.start.x, trace.start.y, li);

            // SoM: Check 3D FLOORS!
            for (ffloor_t *rover = li->frontsector->ffloors; rover; rover = rover->next)
            {
                if (!(rover->flags & FF_SOLID) || !(rover->flags & FF_EXISTS))
                    continue;

                float highsine = (*rover->topheight - trace.start.z).Float() / dist;
                float lowsine = (*rover->bottomheight - trace.start.z).Float() / dist;
                if ((trace.sin_pitch >= lowsine && trace.sin_pitch <= highsine))
                    return false; // hit the side of the floor

                if (trace.lastz > *rover->topheight && trace.sin_pitch < 0 &&
                    trace.sin_pitch < highsine)
                    frontflag |= 0x2;

                if (trace.lastz < *rover->bottomheight && trace.sin_pitch > 0 &&
                    trace.sin_pitch > lowsine)
                    frontflag |= 0x2;
            }

            for (ffloor_t *rover = li->backsector->ffloors; rover; rover = rover->next)
            {
                if (!(rover->flags & FF_SOLID) || !(rover->flags & FF_EXISTS))
                    continue;

                float highsine = (*rover->topheight - trace.start.z).Float() / dist;
                float lowsine = (*rover->bottomheight - trace.start.z).Float() / dist;
                if ((trace.sin_pitch >= lowsine && trace.sin_pitch <= highsine))
                    return false; // hit the side of the floor

                if (trace.lastz > *rover->topheight && trace.sin_pitch < 0 &&
                    trace.sin_pitch < highsine)
                    frontflag |= 0x4;

                if (trace.lastz < *rover->bottomheight && trace.sin_pitch > 0 &&
                    trace.sin_pitch > lowsine)
                    frontflag |= 0x4;
            }

            if ((!(frontflag & 0x1) && frontflag & 0x2) || (frontflag & 0x1 && frontflag & 0x4))
                return false;
        }

        trace.lastz = trace.start.z +
                      fixed_t(trace.sin_pitch * dist); // TODO trace.sin_pitch is not well-defined

        return true; // shot continues
    }

    // shoot a thing
    Actor *th = in->thing;
    if (th == shootthing)
        return true; // can't shoot self

    // vanilla Hexen PTR_AimTraverse: don't aim at fellow co-op players
    if (game.mode == gm_hexen &&
        hexen::CoopSparesPlayer(game.multiplayer, cv_deathmatch.value, th->Inherits<PlayerPawn>() != NULL))
        return true;

    // 1x p_map.c:3181: DarkWolf95, coop monsters do not shoot at each other
    if (monsterinfight::CoopProtects(monster_infight, shootthing->Inherits<PlayerPawn>() != NULL,
                                     th->Inherits<PlayerPawn>() != NULL))
        return true;

    // 1x p_map.c:2801: any shootable thing can be aimed at, including barrels. MF_VALIDTARGET is
    // only monsters and players, so requiring it made autoaim look past a barrel and the flat
    // shot then went over it.
    DActor *aimed = th->Inherits<DActor>();
    // Vanilla Hexen asks only whether it can be shot, so a frozen corpse is aimed at too.
    if (!(th->flags & MF_SHOOTABLE) || ((th->flags & MF_CORPSE) && game.mode != gm_hexen) ||
        (aimed && aimed->type == MT_POD))
        return true; // corpse or something

    // 1x p_map.c:3194: friends do not aim at friends (except players), at least not first
    if (aim_reject_friends && P_IsFriend(th) && !th->Inherits<PlayerPawn>())
        return true;
    // NOTE since top- and bottomsines are not adjusted, we may try to shoot through the thing!

    // check angles to see if the thing can be aimed at
    float thingtopsine;
    float thingbottomsine;
    int thingtopslope = 0;
    int thingbottomslope = 0;
    const bool doom_aim = game.mode < gm_heretic;
    if (doom_aim)
    {
        // 1x PTR_AimTraverse: slopes are FixedDiv(dz, dist), dist = attackrange * frac.
        const int dist_fx = fixed_t(dist).value();
        thingtopslope = DoomFixedDiv((th->Top() - trace.start.z).value(), dist_fx);
        thingbottomslope = DoomFixedDiv((th->Feet() - trace.start.z).value(), dist_fx);
        thingtopsine = float(thingtopslope) / 65536.0f;
        thingbottomsine = float(thingbottomslope) / 65536.0f;
    }
    else
    {
        thingtopsine = (th->Top() - trace.start.z).Float() / dist;
        thingbottomsine = (th->Feet() - trace.start.z).Float() / dist;
        // vanilla Hexen's aim slope is the same fixed-point one; only player missiles take it (SPMAngle)
        if (game.mode == gm_hexen)
        {
            const int dist_fx = fixed_t(dist).value();
            thingtopslope = DoomFixedDiv((th->Top() - trace.start.z).value(), dist_fx);
            thingbottomslope = DoomFixedDiv((th->Feet() - trace.start.z).value(), dist_fx);
        }
    }
    const bool fixed_slope = doom_aim || game.mode == gm_hexen;

    if (thingtopsine < bottomsine)
        return true; // shot over the thing

    if (thingbottomsine > topsine)
        return true; // shot under the thing

    // this thing can be hit! take aim!
    if (thingtopsine > topsine)
    {
        thingtopsine = topsine;
        if (fixed_slope)
            thingtopslope = int(topsine * 65536.0f);
    }

    if (thingbottomsine < bottomsine)
    {
        thingbottomsine = bottomsine;
        if (fixed_slope)
            thingbottomslope = int(bottomsine * 65536.0f);
    }

    // added:15-02-98: find the sine just in the middle(y) of the thing!
    trace.sin_pitch = (thingtopsine + thingbottomsine) / 2;
    if (fixed_slope)
        doom_aimslope = (thingtopslope + thingbottomslope) / 2;
    target_actor = th;

    return false; // don't seek any farther
}

/// \brief Actor tries to find a target for an attack
/// \ingroup g_trace
/*!
  The function performs a trace starting from (roughly) the center of the Actor.
  It returns the nearest suitable target that can be hit by varying the pitch of the trace.
  \param[in] ang yaw angle for the attack
  \param[in] distance range of the attack (including z direction!)
  \param[out] sinpitch sine of the pitch angle towards target
  \return pointer to the target or NULL if none was found
*/
Actor *P_LineTarget = NULL;

Actor *Actor::AimLineAttack(angle_t ang, float distance, float &sinpitch, bool friend_protect)
{
    shootthing = this;
    // 1x p_map.c:3688: la_reject_flags, only for friends of the player side with friends enabled
    aim_reject_friends = friend_protect && compat::Get().friend_enabled && P_MbfAI() &&
                         P_IsFriend(this);

    target_actor = NULL;

    // Hexen p_map.c P_AimLineAttack: the aim window ignores the look pitch and starts at half height + 8
    const bool hexen_aim = (game.mode >= gm_heretic); // Heretic's aim code is the same
    float aimsine = hexen_aim ? 0.0f : Sin(pitch).Float(); // initial try, TODO bad heuristics for ffloors...

    // added:15-02-98: Fab comments...
    //  Doom's base engine says that at a distance of 160,
    //  the 2d graphics on the plane x,y correspond 1/1 with plane units
    const float ds = 10.0f / 16; // tan of half the vertical fov

    topsine = aimsine + ds; // TODO not correct... should add the angles and do some clipping
    bottomsine = aimsine - ds;
    // can't shoot outside view angles

    // start point
    vec_t<fixed_t> s(pos);
    s.z = Feet() + SHOOTFRAC * height - floorclip;
    if (hexen_aim)
        s.z = Feet() + height / 2 + 8;

    // Since monsters shouldn't change their "pitch" angle, why not use the same routine for them
    // also?
    fixed_t temp = distance * (hexen_aim ? 1.0f : Cos(pitch).Float()); // XY length
    vec_t<fixed_t> delta(temp * Cos(ang), temp * Sin(ang), distance * aimsine);

    mp->blockmap->PathTraverse(s, s + delta, PT_ADDLINES | PT_ADDTHINGS, PTR_AimTraverse);

    // found a target?
    sinpitch = trace.sin_pitch; // unchanged if no target was found
    // PTR_AimTraverse stores dz/(ray length). On the flat traces monsters and
    // unpitched players use, that ray length is the XY distance, so the value is the
    // slope 1.x returns from P_AimLineAttack (finesine[0] is 25, not 0, so the trace
    // is not exactly horizontal). LineAttack treats the value as sin(pitch) and the
    // shot then climbs by tan(asin(slope)) and flies over the target. Recover the
    // XY slope and hand back the sine of that pitch.
    float slope = 0.f;
    if (target_actor)
    {
        float c = sqrtf(1.0f - aimsine * aimsine);
        if (c < 1.0e-4f)
            c = 1.0e-4f;
        if (game.mode < gm_heretic && aimsine == 0.0f)
            slope = float(doom_aimslope) / 65536.0f;
        else
            slope = sinpitch / c;
        sinpitch = slope / sqrtf(1.0f + slope * slope);
    }
    if (PARITY_UNLIKELY(parity_trace_hot))
        PT_Aim(this, slope, sinpitch, target_actor);
    P_LineTarget = target_actor;
    return target_actor;
}

/// Does the trace go through a leaning floor or ceiling of s before it is at height z, at frac?
bool trace_t::HitSlope(sector_t *s, bool floor, float z)
{
    const vec_t<fixed_t> p = Point(frac);
    const slope_t &sl = floor ? *s->floorslope : *s->ceilingslope;
    const float below = (floor ? s->FloorAt(p.x, p.y) : s->CeilingAt(p.x, p.y)).Float() - z;
    if (floor ? below <= 0 : below >= 0)
        return false;
    // the plane rises along the trace too, so go back by how fast the two come together
    const float rise = (delta.x.Float() * sl.gx + delta.y.Float() * sl.gy) / (1 << 24);
    const float closing = rise - sin_pitch * length;
    if (closing != 0 && below / closing > 0 && below / closing < frac)
        frac -= below / closing;
    lastz = start.z + sin_pitch * length * frac;
    hitsky = floor ? s->SkyFloor() : s->SkyCeiling();
    return true;
}

/// helper function for traces, updates lastz
/// \param[in] s sector to check
/// \return true if we hit a Z-plane (and thus modified frac)
bool trace_t::HitZPlane(sector_t *s)
{
    range_t r = s->FindZRange(lastz);

    float dz = sin_pitch * length * frac;
    lastz = start.z + dz; // z at intercept

    // a slope: the height counts where the trace meets it
    if (s->floorslope && r.low == s->floorheight)
    {
        if (HitSlope(s, true, lastz.Float()))
            return true;
        r.low = lastz;
    }
    if (s->ceilingslope && r.high == s->ceilingheight)
    {
        if (HitSlope(s, false, lastz.Float()))
            return true;
        r.high = lastz;
    }

    if (lastz > r.high) // hit ceiling
    {
        frac = (frac * (r.high - start.z).Float()) / dz;
        lastz = r.high;
        hitsky = (s->SkyCeiling() && r.high == s->ceilingheight);
        return true;
    }
    else if (lastz < r.low) // hit floor
    {
        frac = (frac * (r.low - start.z).Float()) / dz;
        lastz = r.low;
        hitsky = (s->SkyFloor() && r.low == s->floorheight);
        return true;
    }

    return false;
}

/// \brief Checks if a line trace is stopped by an intercept.
/// \ingroup g_ptr
/*!
  Sets target_actor or target_line if an actor or wall is hit.
  \return true if the trace continues after this intercept
*/
static bool trace_hit_zplane = false; ///< the last LineTrace ended on a floor or ceiling
static float trace_range = 1;         ///< the weapon range of the last LineTrace (vanilla attackrange)

static sector_t::zcheck_t CheckBehind(const sector_t *s)
{
    const vec_t<fixed_t> p = trace.Point(trace.frac);
    return s->CheckZ(trace.lastz, s->FloorAt(p.x, p.y), s->CeilingAt(p.x, p.y));
}

static bool PTR_LineTrace(intercept_t *in)
{
    // we need the right Map * from somewhere.
    Map *m = trace.mp;

    // NOTE: The blockmap_t::PathTraverse tracing system works strictly in the XY plane.
    // Hence a Z-plane (floor, ceiling, fake floor) may actually intercept the trace
    // BEFORE it reaches its next designated intercept_t.

    trace.frac = in->frac; // actual intercept fraction (trace may hit horizontal planes too)

    if (in->isaline)
    {
        line_t *li = in->line;

        // crosses a two sided line, find front sector
        int side = P_PointOnLineSide(trace.start.x, trace.start.y, li);

        if (!li->sideptr[side]) // one-sided line, we must have noclipped to the wrong side
            return false;       // stop here, hit nothing

        sector_t *front = li->sideptr[side]->sector;

        // vanilla PTR_ShootTraverse only knows lines: a two sided line is hit only if its floors
        // differ and the ray is below the higher floor, or its ceilings differ and the ray is above the
        // lower ceiling (a ray above two equal ceilings flies on)
        bool forced_line = false;
        const float frac0 = trace.frac;
        bool zhit = false;
        if (game.mode == gm_heretic || VanillaDoomDemo())
        {
            trace.lastz = trace.start.z + trace.sin_pitch * trace.length * frac0;
            hitsky = false;
            bool hit = true;
            if ((li->flags & ML_TWOSIDED) && li->sideptr[0] && li->sideptr[1])
            {
                sector_t *fs = li->sideptr[0]->sector, *bs = li->sideptr[1]->sector;
                fixed_t openbottom = fs->floorheight > bs->floorheight ? fs->floorheight : bs->floorheight;
                fixed_t opentop = fs->ceilingheight < bs->ceilingheight ? fs->ceilingheight : bs->ceilingheight;
                hit = (fs->floorheight != bs->floorheight && trace.lastz < openbottom) ||
                      (fs->ceilingheight != bs->ceilingheight && trace.lastz > opentop);
            }
            if (!hit)
            {
                if (li->special && interact)
                    m->ActivateLine(li, shootthing, 0, SPAC_IMPACT);
                return true; // shot continues
            }
            forced_line = true;
        }
        else
            zhit = trace.HitZPlane(front);

        if (zhit)
            trace_hit_zplane = true;
        else
        {
            // we did hit the line
            if (li->special && interact)
                m->ActivateLine(
                    li,
                    shootthing,
                    0,
                    SPAC_IMPACT); // your documentation no longer confuses me, old version

            if ((li->flags & ML_TWOSIDED) && !forced_line && !(li->barrier && m->Barred(li, NULL)))
            {
                // HitZPlane updated trace.lastz
                // Let's see what happens with backsector geometry:
                switch (CheckBehind(li->sideptr[!side]->sector))
                {
                    case sector_t::z_Open: // went thru, shot continues
                        return true;

                    case sector_t::z_Sky: // hit a skywall (no puffs or scorchmarks!)
                        hitsky = true;
                        break;

                    default:
                        break;
                        // hit a solid wall
                }
            }

            target_line = li; // we impacted a wall
            // vanilla / 1x demoversion < 112: a hit on a two-sided line whose both
            // ceilings are sky ends the shot with no puff (the old sky hack).
            if (game.mode < gm_heretic && game.demoversion < 112 &&
                li->sideptr[0] && li->sideptr[1] &&
                li->sideptr[0]->sector->SkyCeiling() &&
                li->sideptr[1]->sector->SkyCeiling())
                hitsky = true;
            if ((game.mode >= gm_heretic || VanillaDoomDemo()) && li->sideptr[0])
            {
                // vanilla PTR_ShootTraverse: no puff when the line's front sector has a sky
                // ceiling and the hit is above it, or when the back sector has a sky ceiling too
                sector_t *fs = li->sideptr[0]->sector;
                sector_t *bs = li->sideptr[1] ? li->sideptr[1]->sector : NULL;
                if (fs->SkyCeiling() &&
                    (trace.Point(trace.frac - 4.0 / (game.mode == gm_hexen ? trace_range : trace.length)).z > fs->ceilingheight || (bs && bs->SkyCeiling())))
                    hitsky = true;
            }
        }
    }
    else
    {
        // intercepted by a thing
        Actor *th = in->thing;
        if (th == shootthing)
            return true; // can't shoot self

        if (!(th->flags & MF_SHOOTABLE))
            return true; // nonshootable

        // vanilla Heretic PTR_ShootTraverse: the staff cannot physically hit a ghost
        if (game.mode == gm_heretic && (th->flags & MF_SHADOW))
        {
            PlayerPawn *sp = shootthing->Inherits<PlayerPawn>();
            if (sp && sp->readyweapon == wp_staff)
                return true;
        }

        // 1x p_map.c:3511: coop monsters do not damage other monsters
        if (monsterinfight::CoopProtects(monster_infight, shootthing->Inherits<PlayerPawn>() != NULL,
                                         th->Inherits<PlayerPawn>() != NULL))
            return true;

        // an Actor can be in several sectors at once, so we need the exact impact point and its
        // sector
        vec_t<fixed_t> impact_point(trace.Point(trace.frac));

        if (impact_point.z > th->Top())
            return true; // over

        if (impact_point.z < th->Feet())
            return true; // under

        sector_t *sec = m->GetSubsector(impact_point.x, impact_point.y)->sector;

        if (!VanillaDoomDemo() && trace.HitZPlane(sec))
            ; // Z-plane shielded Actor, trace hit the plane
        else
            target_actor = th; // we hit a thing
    }

    // don't go any farther
    return false;
}

/// \brief Shoots an insta-hit projectile from Actor to the direction determined by (yaw, pitch)
/// \ingroup g_trace
/*!
  The function performs a trace starting from (roughly) the center of the actor.
  Contacted target will be damaged.
  \param ang yaw angle for the attack
  \param distance max range for the projectile (including z direction!)
  \param sine sin(pitch) for the attack
  \param damage damage amount, if negative, cause no interactions
  \param dtype damage type
  \return pointer to the target or NULL if none was hit
*/
Actor *Actor::LineAttack(angle_t ang, float distance, float sine, int damage, int dtype)
{
    // do the trace
    LineTrace(ang, distance, sine, damage >= 0);

    // Reads the trace globals at the return, so every exit logs the same way.
    auto traced = [&](Actor *ret) -> Actor * {
        if (PARITY_UNLIKELY(parity_trace_hot))
            PT_LineAttack(this, sine, target_actor, target_line, hitsky, damage);
        return ret;
    };

    if (hitsky)
        return traced(NULL);

    if (damage < 0)
        return traced(target_actor);

    vec_t<fixed_t> ipoint;

    // vanilla Hexen backs a puff off along the ground (FixedDiv by attackrange), not along the sloped 3D line
    const float backoff_length = game.mode == gm_hexen ? float(int(distance)) : trace.length;

    // do the damage, puffs and splats

    if (target_line)
    {
        // hit wall, make a wall splat
        float frac = divline_t(target_line).InterceptVector(&trace.dl);
        int side = P_PointOnLineSide(trace.start.x, trace.start.y, target_line);
        target_line->AddWallSplat("A_DMG1", side, trace.lastz, frac, SPLATDRAWMODE_SHADE);

        // position a bit closer
        ipoint = trace.Point(trace.frac - 4.0 / backoff_length);
    }
    else if (target_actor)
    {
        // traces should continue through ghosts
        // check for physical attacks on a ghost FIXME this is stupid. We should use some sort of
        // damage type system. (if damagetype != dt_ethereal ...)
        /*
      if (game.mode == gm_heretic && (th->flags & MF_SHADOW))
      if (shootthing->Type() == Thinker::tt_ppawn)
      if (shootthing->readyweapon == wp_staff)
      return true;
        */

        if (game.mode == gm_hexen)
        {
            // Vanilla Hexen PTR_ShootTraverse: puff, then the blood splatters, then the damage.
            ipoint = trace.Point(trace.frac - 10.0 / backoff_length);
            if (PuffType != MT_NONE)
                mp->SpawnPuff(ipoint, PuffType, true);

            if (damage && !(target_actor->flags & MF_NOBLOOD) &&
                !(target_actor->flags2 & MF2_INVULNERABLE))
            {
                if (PuffType == MT_AXEPUFF || PuffType == MT_AXEPUFF_GLOW)
                {
                    float r1 = P_RandomUnits(128, 11); // y is rolled first
                    float r2 = P_RandomUnits(128, 11);
                    DActor *mo = mp->SpawnDActor(ipoint.x + r2, ipoint.y + r1, ipoint.z, MT_AXEBLOOD);
                    if (mo)
                        mo->owner = target_actor;
                }
                if (P_Random() < 192)
                {
                    DActor *mo = mp->SpawnDActor(ipoint, MT_XBLOODSPLATTER);
                    if (mo)
                    {
                        mo->owner = target_actor;
                        mo->vel.x = P_SubRandomUnits(10);
                        mo->vel.y = P_SubRandomUnits(10);
                        mo->vel.z = 3;
                    }
                }
            }
            target_actor->Damage(this, this, damage, dtype);
            return traced(target_actor);
        }

        if (game.mode == gm_heretic)
        {
            // Vanilla Heretic PTR_ShootTraverse: puff (a big one for the blaster), a blood
            // splatter 3 times in 4, then the damage.
            // vanilla backs off 10 units in the XY plane: 10 / attackrange, not 10 / the 3D length
            ipoint = trace.Point(trace.frac - 10.0 / int(distance));
            if (PuffType == MT_BLASTERPUFF1)
            {
                DActor *mo = mp->SpawnDActor(ipoint, MT_BLASTERPUFF2);
                if (mo)
                    S_StartSound(mo, sfx_blshit);
            }
            else if (PuffType != MT_NONE)
                mp->SpawnPuff(ipoint, PuffType, false);

            if (damage && !(target_actor->flags & MF_NOBLOOD) && P_Random() < 192)
            {
                DActor *mo = mp->SpawnDActor(ipoint, MT_BLOODSPLATTER);
                if (mo)
                {
                    mo->owner = target_actor;
                    mo->vel.x = P_SubRandomUnits(9);
                    mo->vel.y = P_SubRandomUnits(9);
                    mo->vel.z = 2;
                }
            }
            target_actor->Damage(this, this, damage, dtype);
            return traced(target_actor);
        }

        // 1x p_map.c:3571: before version 125 the blood comes first, without wall splats
        const bool old_blood = game.demoversion < 125 && !(target_actor->flags & MF_NOBLOOD);
        if (old_blood)
            mp->SpawnBlood(trace.Point(trace.frac - 10.0 / trace.length), damage);
        else if (game.demoversion < 125 && game.mode < gm_heretic)
            mp->SpawnPuff(trace.Point(trace.frac - 10.0 / trace.length), PuffType, true); // NOBLOOD target

        // hit thing, do damage
        target_actor->Damage(this, this, damage, dtype);

        // position a bit closer
        ipoint = trace.Point(trace.frac - 10.0 / trace.length);

        if (!old_blood && !(target_actor->flags & MF_NOBLOOD || target_actor->flags2 & MF2_INVULNERABLE))
        {

            /* TODO heretic blood splatter
               if(PuffType == MT_AXEPUFF || PuffType == MT_AXEPUFF_GLOW)
               {
               P_BloodSplatter2(x, y, z, in->d.thing);
               }
               if(P_Random() < 192)
               {
               P_BloodSplatter(x, y, z, in->d.thing);
               }
            */

            mp->SpawnBloodSplats(ipoint, damage, trace.delta.x, trace.delta.y);
        }

        if (game.mode < gm_heretic)
            return traced(target_actor);

        if (PuffType == MT_BLASTERPUFF1)
            PuffType = MT_BLASTERPUFF2; // Make blaster big puff
    }
    else if (game.mode == gm_hexen && PuffType == MT_FLAMEPUFF)
        // Hexen: a cleric flame that hits no line or thing burns out at the end of its range
        ipoint = trace.Point(1);
    else
        // hit Z-plane or nothing
        // position a bit closer
        ipoint = trace.Point(trace.frac - 4.0 / backoff_length);

    // vanilla Hexen puffs only on a wall, a floor or ceiling, a thing, or the end of a flame's range
    const bool hexen_no_puff = game.mode == gm_hexen && !target_actor && !target_line && !trace_hit_zplane &&
                               PuffType != MT_FLAMEPUFF;
    // vanilla Doom and Heretic puff only on a wall or a thing, never on a floor, a ceiling or at the end of the range
    const bool heretic_no_puff = (game.mode == gm_heretic || VanillaDoomDemo()) && !target_actor && !target_line;
    if (PuffType != MT_NONE && !hexen_no_puff && !heretic_no_puff)
        mp->SpawnPuff(ipoint, PuffType, target_actor != NULL);

    return traced(target_actor);

}

/// \brief Sends a trace from Actor to the direction determined by (yaw, pitch)
/// \ingroup g_trace
/*!
  The function performs a trace starting from (roughly) the center of the actor.
  \param ang yaw angle for the attack
  \param distance max range for the projectile (including z direction!)
  \param sine sin(pitch) for the attack
  \param inter does the trace cause interactions in the Map?
  \return pointer to the target Actor or NULL if something else (line, plane, nothing) was hit
*/
Actor *Actor::LineTrace(angle_t ang, float distance, float sine, bool inter)
{
    shootthing = this;
    interact = inter;

    target_line = NULL;
    target_actor = NULL;
    hitsky = false;
    trace_hit_zplane = false;

    // start point
    vec_t<fixed_t> s(pos);
    s.z = Feet() + SHOOTFRAC * height - floorclip;
    if (game.mode >= gm_heretic)
        s.z = Feet() + height / 2 + 8 - floorclip; // p_map.c P_LineAttack

    trace_range = float(int(distance));
    float temp = sqrt(1 - sine * sine) * distance; // XY length
    float dz = sine * distance;
    if (game.mode >= gm_heretic)
    {
        // vanilla P_LineAttack: the direction comes from the fine tables (angle >> 19) and the XY
        // length is the plain range, whatever the slope
        ang = (ang >> ANGLETOFINESHIFT) << ANGLETOFINESHIFT;
        temp = float(int(distance));
        // the vertical rise over that XY range is slope * range, and sine is sin(atan(slope))
        dz = sine / sqrt(1 - sine * sine) * temp;
    }
    else
    {
        // 1x P_LineAttack (p_map.c:3382): the XY trace is the weapon range. A player shot
        // is shortened by the look pitch only (engine version >= 128). The autoaim slope
        // does not shorten it. Treating distance as a 3D length ended a melee swing early,
        // so a glancing punch that 1.48.18 still reached missed.
        temp = float(int(distance));
        if (Inherits<PlayerPawn>())
            temp *= Cos(pitch).Float();
        float c = sqrtf(1.0f - sine * sine);
        if (c < 1.0e-4f)
            c = 1.0e-4f;
        dz = sine / c * temp;
    }

    // end point
    vec_t<fixed_t> delta(temp * Cos(ang), temp * Sin(ang), fixed_t(dz));

    trace.mp = mp; // HACK: PTR_LineTrace needs a Map reference
    mp->blockmap->PathTraverse(s, s + delta, PT_ADDLINES | PT_ADDTHINGS, PTR_LineTrace);

    return target_actor;
}

//==========================================================================
//   Blood spawning
//==========================================================================

static Actor *bloodthing;
static fixed_t blood_x, blood_y;

/// \brief Spray blood splats on walls.
/// \ingroup g_ptr
/*!
  Adds a wall splat on the first solid wall encountered.
*/
static bool PTR_BloodTraverse(intercept_t *in)
{
    if (in->isaline)
    {
        line_t *li = in->line;
        // 1x p_mobj.c:4261: N_Random keeps the play RNG untouched
        fixed_t z = bloodthing->pos.z + fixed_t(int(N_Random()) << 13, true);
        if (li->flags & ML_TWOSIDED)
        {
            line_opening_t *open = line_opening_t::Get(li, bloodthing);

            // hit lower or upper texture?
            if ((li->frontsector->floorheight == li->backsector->floorheight ||
                 open->bottom <= z) &&
                (li->frontsector->ceilingheight == li->backsector->ceilingheight || open->top >= z))
                return true; // nope
        }

        float frac = divline_t(li).InterceptVector(&trace.dl);
        li->AddWallSplat((game.mode >= gm_heretic) ? "BLODC0" : "BLUDC0",
                         P_PointOnLineSide(blood_x, blood_y, li),
                         z,
                         frac,
                         SPLATDRAWMODE_TRANS);
        return false;
    }

    // continue
    return true;
}

// First calls SpawnBlood for the usual blood sprites, then spawns blood splats around on walls.
void Map::SpawnBloodSplats(const vec_t<fixed_t> &r, int damage, fixed_t px, fixed_t py)
{
    // spawn the usual falling blood sprites at location
    bloodthing = SpawnBlood(r, damage);

    angle_t angle;
    angle_t anglemul = 1;

    // traverse all linedefs and mobjs from the blockmap containing t1,
    // to the blockmap containing the dest. point.
    // Call the function for each mobj/line on the way,
    // starting with the mobj/linedef at the shortest distance...

    if (!px && !py)
    {
        // from inside
        angle = 0;
        anglemul = 2;
    }
    else
    {
        // get direction of damage
        angle = R_PointToAngle2(0, 0, px, py);
    }

    int distance = damage * 6;
    int numsplats = damage / 3 + 1;

    if (numsplats > 20)
        numsplats = 20; // BFG is funy without this check

    if (D_IsChexQuest())
        distance /= 8; // 1x p_mobj.c:4385 less violence to splats

    // CONS_Printf ("spawning %d bloodsplats at distance of %d\n", numsplats, distance);
    // CONS_Printf ("damage %d\n", damage);
    blood_x = r.x;
    blood_y = r.y;

    for (int i = 0; i < numsplats; i++)
    {
        // find random angle between 0-180deg centered on damage angle
        angle_t anglesplat = angle + (N_Random() - 128) * (ANG90 / 128 * anglemul);

        vec_t<fixed_t> delta(distance * Cos(anglesplat), distance * Sin(anglesplat), 0);

        blockmap->PathTraverse(r, r + delta, PT_ADDLINES, PTR_BloodTraverse);
    }

#ifdef FLOORSPLATS
    // add a test floor splat
    R_AddFloorSplat(
        bloodthing->subsector, "STEP2", r.x, r.y, bloodthing->floorz, SPLATDRAWMODE_SHADE);
#endif
}

//==========================================================================
//  Using linedefs
//==========================================================================

static PlayerPawn *usething;

/// \brief Using special line_t's
/// \ingroup g_ptr
/*!
  Called when a player has pushed USE.
*/
static bool PTR_UseTraverse(intercept_t *in)
{
    line_t *line = in->line;
    if (dbg::Enabled(dbg::CAT_SPECIAL))
        CONS_Debug(dbg::CAT_SPECIAL, "Line %li: s = %d, tag = %d, flags = %x\n",
                    (long)(line - usething->mp->lines),
                    line->special,
                    line->tag,
                    line->flags);
    if (!line->special)
    {
        line_opening_t *open = line_opening_t::Get(line, usething);
        // TEST: use through a hole only if you can reach it
        if (open->Range() <= 0 || open->top < usething->Feet() || open->bottom > usething->Top())
        {
            S_StartSound(usething, sfx_usefail);

            // can't use through a wall
            return false;
        }

        // not a special line, but keep checking
        return true;
    }

    // can't use backsides of lines
    int side = P_PointOnLineSide(usething->pos.x, usething->pos.y, line);
    if (side != 0)
        return false;

    int act = GET_SPAC(line->flags);

    // can't use for than one special line in a row
    // SoM: USE MORE THAN ONE!
    if (compat::Get().boom && act == SPAC_PASSUSE)
    {
        usething->mp->ActivateLine(line, usething, side, SPAC_PASSUSE);
        return true;
    }

    if (act == SPAC_USE || line->flags & ML_BOOM_GENERALIZED)
    {
        if (usething->mp->ActivateLine(line, usething, side, SPAC_USE) &&
            voodoo::Retargets(voodoo_mode))
        {
            // 1x p_map.c:3946 a real player pushed a switch
            PlayerPawn *up = usething->Inherits<PlayerPawn>();
            if (up && up->player && up->player->pawn == up)
                spechit_player = up->player;
        }
    }

    return false;
}

/// Looks for special lines in front of the player to activate.
void PlayerPawn::UseLines()
{
    usething = this;

    vec_t<fixed_t> delta(USERANGE * Cos(yaw), USERANGE * Sin(yaw), 0);

    mp->blockmap->PathTraverse(pos, pos + delta, PT_ADDLINES, PTR_UseTraverse);
}

//==========================================================================
//  Puzzle item usage
//==========================================================================

static PlayerPawn *PuzzleItemUser;
static int PuzzleItemType;
static bool PuzzleActivated;

/// \brief Using Hexen puzzle items.
/// \ingroup g_ptr
/*!
  Called when a player activates a puzzle item.
*/
static bool PTR_PuzzleItemTraverse(intercept_t *in)
{
    const int USE_PUZZLE_ITEM_SPECIAL = 129;

    if (in->isaline)
    { // Check line
        line_t *line = in->line;
        if (line->special != USE_PUZZLE_ITEM_SPECIAL)
        {
            line_opening_t *open = line_opening_t::Get(line, PuzzleItemUser);
            if (open->Range() <= 0)
            {
                S_StartSound(PuzzleItemUser, PuzzleItemUser->info->puzzfailsound);
                return false; // can't use through a wall
            }
            return true; // Continue searching
        }

        if (P_PointOnLineSide(PuzzleItemUser->pos.x, PuzzleItemUser->pos.y, line) == 1)
            return false; // Don't use back sides

        if (PuzzleItemType != line->args[0])
            return false; // Item type doesn't match

        PuzzleItemUser->mp->ACS_StartScript(line->args[1], &line->args[2], PuzzleItemUser, line, 0);
        line->special = 0;
        PuzzleActivated = true;
        return false; // Stop searching
    }

    // Check thing
    Actor *p = in->thing;
    if (p->special != USE_PUZZLE_ITEM_SPECIAL)
        return true; // Wrong special

    if (PuzzleItemType != p->args[0])
        return true; // Item type doesn't match

    PuzzleItemUser->mp->ACS_StartScript(p->args[1], &p->args[2], PuzzleItemUser, NULL, 0);
    p->special = 0;
    PuzzleActivated = true;
    return false; // Stop searching
}

//
// Returns true if the puzzle item was used on a line or a thing.
//
bool PlayerPawn::UsePuzzleItem(int type)
{
    PuzzleItemUser = this;
    PuzzleItemType = type;
    PuzzleActivated = false;

    vec_t<fixed_t> delta(USERANGE * Cos(yaw), USERANGE * Sin(yaw), 0);

    mp->blockmap->PathTraverse(
        pos, pos + delta, PT_ADDLINES | PT_ADDTHINGS, PTR_PuzzleItemTraverse);
    return PuzzleActivated;
}

//==========================================================================
// RADIUS ATTACK
//==========================================================================

static struct
{
    Actor *owner; // the creature that caused the explosion at b
    Actor *b;

    int damage;
    int dtype;
    fixed_t radius;
    bool damage_owner;
} Bomb;

/// \brief Checks if an Actor is damaged by a radius attack.
/// \ingroup g_pit
/*!
  Explosions etc. Uses the struct Bomb to hold data.
*/
static bool PIT_RadiusAttack(Actor *thing)
{
    if (!(thing->flags & MF_SHOOTABLE))
        return true;

    if (game.mode == gm_heretic)
    {
        // Heretic p_map.c PIT_RadiusAttack: the Episode 2 and 3 bosses are immune, the distance is horizontal only
        // (L-infinity, whole units, no height), nobody is excluded (the owner is hurt too), no wall test
        const mobjtype_t tt = mobjtype_t(P_ActorType(thing));
        if (tt == MT_MINOTAUR || tt == MT_SORCERER1 || tt == MT_SORCERER2)
            return true;
        fixed_t hdx = abs(thing->pos.x - Bomb.b->pos.x);
        fixed_t hdy = abs(thing->pos.y - Bomb.b->pos.y);
        int hdist = ((hdx > hdy ? hdx : hdy) - thing->radius).floor();
        if (hdist < 0)
            hdist = 0;
        if (hdist >= Bomb.damage)
            return true;
        if (thing->mp->CheckSight(thing, Bomb.b))
            thing->Damage(Bomb.b, Bomb.owner, Bomb.damage - hdist, Bomb.dtype);
        return true;
    }

    if (!Bomb.damage_owner && thing == Bomb.owner)
        return true;

    // 1x p_map.c:4111: same non default splash group
    {
        DActor *td = thing->Inherits<DActor>(), *bd = Bomb.b->Inherits<DActor>();
        if (td && bd && compat::SplashImmune(td->info->splash_group, bd->info->splash_group))
            return true;
    }

    // Bosses take no damage from concussion.
    // if (thing->flags2 & MF2_BOSS) return true;

    if (game.mode == gm_hexen)
    {
        // Hexen p_map.c PIT_RadiusAttack: horizontal distance only (L-infinity, whole units), a height
        // window of twice the distance, no wall test, a quarter of the damage for players, no blood
        const int idistance = Bomb.radius.floor();
        if (abs(int((thing->pos.z - Bomb.b->pos.z).floor())) > 2 * idistance)
            return true;
        fixed_t hdx = abs(thing->pos.x - Bomb.b->pos.x);
        fixed_t hdy = abs(thing->pos.y - Bomb.b->pos.y);
        int hdist = ((hdx > hdy ? hdx : hdy) - thing->radius).floor();
        if (hdist < 0)
            hdist = 0;
        if (hdist >= idistance)
            return true;
        if (thing->mp->CheckSight(thing, Bomb.b))
        {
            int hdamage = (Bomb.damage * (idistance - hdist) / idistance) + 1;
            if (thing->Inherits<PlayerPawn>())
                hdamage >>= 2;
            thing->Damage(Bomb.b, Bomb.owner, hdamage, Bomb.dtype);
        }
        return true;
    }

    // TODO uses a weird L-infinity norm, dist = max(dx,dy,dz), L2-norm would be better
    fixed_t dx = abs(thing->pos.x - Bomb.b->pos.x);
    fixed_t dy = abs(thing->pos.y - Bomb.b->pos.y);

    fixed_t temp = dx > dy ? dx : dy;
    temp -= thing->radius;

    // added:22-02-98: now checks also z dist for rockets exploding
    //                 above yer head...
    fixed_t dz = abs(thing->Center() - Bomb.b->pos.z);
    // 1x p_map.c:4163: the z distance counts from version 112 on
    fixed_t dist = temp;
    if (game.demoversion >= 112 && dz > temp)
        dist = dz;

    if (dist < 0)
        dist = 0;

    if (dist >= Bomb.radius)
        return true; // out of range

    // geometry blocks the blast?
    if (thing->floorz > Bomb.b->pos.z && Bomb.b->ceilingz < thing->pos.z)
        return true;
    if (thing->ceilingz < Bomb.b->pos.z && Bomb.b->floorz > thing->pos.z)
        return true;

    if (thing->mp->CheckSight(thing, Bomb.b))
    {
        // MBF21 NORADIUSDMG: some monsters don't take radius damage
        // 1x p_map.c:4143: bosses (spider, cyberdemon) are immune, unless the blast is forced
        if ((thing->flags2 & MF2_BOSS) && (thing->flags3 & MF3_NORADIUSDMG) &&
            !(Bomb.b->flags3 & MF3_FORCERADIUSDMG))
            return true;

        // 1x p_map.c:4071,4162: the distance is truncated to whole units and the old splash
        // damage is simply damage - distance
        const int idist = dist.floor();
        const int irad = Bomb.radius.floor();
        int damage = (Bomb.damage != irad && irad > 0) ? (Bomb.damage * (Bomb.damage - idist) / irad) + 1 // MBF21
                                                      : Bomb.damage - idist;

        // Hexen p_map.c PIT_RadiusAttack: players take a quarter of the blast
        if (game.mode == gm_hexen && thing->Inherits<PlayerPawn>())
            damage >>= 2;

        fixed_t apx = 0, apy = 0;
        if (temp != 0)
        {
            apx = (thing->pos.x - Bomb.b->pos.x) / (dist + 1);
            apy = (thing->pos.y - Bomb.b->pos.y) / (dist + 1);
        }
        // must be in direct path
        if (thing->Damage(Bomb.b, Bomb.owner, damage, Bomb.dtype) && !(thing->flags & MF_NOBLOOD) &&
            (Bomb.dtype & dt_TYPEMASK) < dt_LIVING && game.demoversion >= 129) // 1x p_map.c:4205
            thing->mp->SpawnBloodSplats(thing->pos, damage, apx, apy);
    }

    return true;
}

/// \brief Effects a radius attack.
/*!
  culprit is the creature that caused the explosion.
  Iterates through blockmap for targets.
*/
void Actor::RadiusAttack(Actor *culprit, int damage, fixed_t rad, int dtype, bool downer)
{
    if (rad < 0)
        Bomb.radius = damage;
    else
        Bomb.radius = rad;

    Bomb.b = this;
    Bomb.owner = culprit;
    Bomb.damage = damage;
    Bomb.dtype = dtype;
    Bomb.damage_owner = downer;

    // Heretic: MAXRADIUS is 32*FRACUNIT, so ((damage + MAXRADIUS) << FRACBITS) wraps
    // in 32 bits and the block search range is just the damage in map units.
    fixed_t search = (game.mode == gm_heretic) ? fixed_t(damage) // the block range is the damage, whatever the distance
                     : (game.mode >= gm_heretic) ? Bomb.radius : Bomb.radius + MAXRADIUS;
    mp->blockmap->IterateThingsRadius(pos.x, pos.y, search, PIT_RadiusAttack, true);
}

//==========================================================================
// SECTOR HEIGHT CHANGING
//==========================================================================

// Takes a valid thing and adjusts the thing->floorz,
// thing->ceilingz, and possibly thing->z.
// This is called for all nearby monsters
// whenever a sector changes height.
// If the thing doesn't fit,
// the z will be set to the lowest value
// and false will be returned.
static bool P_ThingHeightClip(Actor *thing)
{
#warning TODO check this
    // vanilla P_ThingHeightClip: z == floorz, and a floater standing on the floor rides it too
    const bool vanilla = game.mode >= gm_heretic || VanillaDoomDemo();
    bool onfloor = vanilla ? (thing->pos.z == thing->floorz) : (thing->Feet() <= thing->floorz);

    position_check_t *ccc = thing->CheckPosition(thing->pos, Actor::PC_MOVE);

    // what about stranding a monster partially off an edge?

    thing->floorz = ccc->op.bottom;
    thing->floor_pic = ccc->floor_pic;
    thing->dropoffz = ccc->op.lowfloor;
    thing->ceilingz = ccc->op.top;

    if (onfloor && (vanilla || !(thing->flags & MF_NOGRAVITY)))
    {
        // walking monsters rise and fall with the floor; Hexen only follows a floor that drops
        // less than 9 units, anything further falls (p_map.c P_ThingHeightClip)
        if (game.mode != gm_hexen || thing->pos.z - thing->floorz < fixed_t(9) || (thing->flags & MF_NOGRAVITY))
            thing->pos.z = thing->floorz;
    }
    else
    {
        // don't adjust a floating monster unless forced to
        // added:18-04-98:test onfloor
        if (!onfloor) // was tmsectorceilingz
            if (thing->Top() > ccc->op.top)
                thing->pos.z = thing->ceilingz - thing->height;

        // thing->eflags &= ~MFE_ONGROUND;
    }

    // debug : be sure it falls to the floor
    thing->eflags &= ~MFE_ONGROUND;

    // added:28-02-98:
    //  test sector bouding top & bottom, not things

    // if (tmsectorceilingz - tmsectorfloorz < thing->height)
    //     return false;

    if (thing->ceilingz - thing->floorz < thing->height
        // BP: i know that this code cause many trouble but this fix alos
        // lot of problem, mainly this is implementation of the stepping
        // for mobj (walk on solid corpse without jumping or fake 3d bridge)
        // problem is imp into imp at map01 and monster going at top of others
        && (VanillaDoomDemo() || thing->pos.z >= thing->floorz))
        return false;

    return true;
}

static int crushdamage;
static bool nofit;

/// \brief Checks if an Actor is affected by a sector_t height change.
/// \ingroup g_pit
/*!
  Updates Actor height clipping data, deals crush damage, crunches items.
*/
static bool PIT_ChangeSector(Actor *thing)
{
    if (P_ThingHeightClip(thing))
    {
        // keep checking
        return true;
    }

    // vanilla Heretic P_ChangeSector has the giblet state commented out: the body only shrinks to nothing
    if (game.mode == gm_heretic && thing->health <= 0)
    {
        thing->height = 0;
        thing->radius = 0;
        return true;
    }

    // crunch nonsolid corpses to giblets
    if ((thing->flags & MF_CORPSE) && (thing->health <= 0))
    {
        // crunch it even if not MF_SHOOTABLE
        thing->Die(NULL, NULL, dt_crushing);
        return true; // keep checking
    }

    // crunch dropped items
    if (thing->flags & MF_DROPPED)
    {
        thing->Remove();

        // keep checking
        return true;
    }

    // MBF: touchy things that are armed or sentient die immediately (1x p_map.c:4357)
    if (P_MbfAI() &&
        compat::TouchyDiesWhenCrushed((thing->flags3 & MF3_TOUCHY) != 0,
                                      (thing->eflags & MFE_ARMED) != 0, P_ActorSentient(thing)))
    {
        thing->Damage(NULL, NULL, thing->health);
        return true;
    }

    if (!(thing->flags & MF_SHOOTABLE) || !(thing->flags & MF_SOLID))
    {
        // assume it is bloody gibs or something
        return true;
    }

    nofit = true;

    if (crushdamage && !(thing->mp->maptic % 4))
    {
        thing->Damage(NULL, NULL, crushdamage, dt_crushing); // was 10

        // Heretic and Hexen spray blood on every crush hit. 1.48.18 Doom does the same
        // through demo version 131; later versions spray only every 16th tic, and skip
        // things with MF_NOBLOOD. The momentum is two gameplay rolls either way
        // (1.48.18 PIT_ChangeSector: P_SignedRandom() << 12).
        bool spray_blood;
        if (game.mode >= gm_heretic)
            spray_blood = !(thing->flags & MF_NOBLOOD) && !(thing->flags2 & MF2_INVULNERABLE);
        else if (game.demoversion <= 131)
            spray_blood = true;
        else
            spray_blood = !(thing->mp->maptic % 16) && !(thing->flags & MF_NOBLOOD) &&
                          !(thing->flags2 & MF2_INVULNERABLE);
        if (spray_blood)
        {
            // spray blood in a random direction
            DActor *mo =
                thing->mp->SpawnDActor(thing->pos.x, thing->pos.y, thing->Center(), MT_BLOOD);

            mo->vel.x = P_SubRandomUnits(12);
            mo->vel.y = P_SubRandomUnits(12);
        }
    }

    // keep checking (crush other things)
    return true;
}

// changes sector height, crushes things
// 1x P_ChangeSector: old demos walk the blockmap, not the Boom touching list.
bool Map::ChangeSector(sector_t *sector, int crunch)
{
    nofit = false;
    crushdamage = crunch;

    bbox_t bb;
    bb.Clear();
    for (int i = 0; i < sector->linecount; i++)
    {
        bb.Add(sector->lines[i]->v1->x, sector->lines[i]->v1->y);
        bb.Add(sector->lines[i]->v2->x, sector->lines[i]->v2->y);
    }
    blockmap->IterateThingsBox(bb[BOXLEFT], bb[BOXBOTTOM], bb[BOXRIGHT], bb[BOXTOP], MAXRADIUS,
                               PIT_ChangeSector);

    return nofit;
}

/// \brief Handles sector_t height changes.
/// \ingroup g_iterators
/*!
  After modifying a sectors floor or ceiling height, call this routine to adjust the positions
  of all things that touch the sector (touching_thinglist).
   If anything doesn't fit anymore, true will be returned.
  If crunch is true, they will take damage as they are being crushed.
  If crunch is false, you should set the sector height back
  the way it was and call P_ChangeSector again to undo the changes.
*/
bool Map::CheckSector(sector_t *sector, int crunch)
{
    if (game.mode == gm_heretic)
    {
        // vanilla Heretic P_ChangeSector: every thing in the blocks around the sector is re-clipped, in block
        // order (a thing next to the sector rises with its floor), not just the things the sector touches
        nofit = false;
        crushdamage = crunch;
        bbox_t bb;
        bb.Clear();
        for (int i = 0; i < sector->linecount; i++)
        {
            bb.Add(sector->lines[i]->v1->x, sector->lines[i]->v1->y);
            bb.Add(sector->lines[i]->v2->x, sector->lines[i]->v2->y);
        }
        blockmap->IterateThingsBox(bb[BOXLEFT], bb[BOXBOTTOM], bb[BOXRIGHT], bb[BOXTOP], MAXRADIUS,
                                   PIT_ChangeSector);
        return nofit;
    }

    // SoM: 3/15/2000: New function. Much faster.
    // 1x P_CheckSector: old demos use the blockmap walk.
    if (!compat::Get().boom)
        return ChangeSector(sector, crunch);

    nofit = false;
    crushdamage = crunch;

    // killough 4/4/98: scan list front-to-back until empty or exhausted,
    // restarting from beginning after each thing is processed. Avoids
    // crashes, and is sure to examine all things in the sector, and only
    // the things which are in the sector, until a steady-state is reached.
    // Things can arbitrarily be inserted and removed and it won't mess up.
    //
    // killough 4/7/98: simplified to avoid using complicated counter

    msecnode_t *n;

    if (sector->numattached)
    {
        for (int i = 0; i < sector->numattached; i++)
        {
            sector_t *sec = &sectors[sector->attached[i]];
            for (n = sec->touching_thinglist; n; n = n->m_snext)
                n->visited = false;

            sec->moved = true;

            do
            {
                for (n = sec->touching_thinglist; n; n = n->m_snext)
                    if (!n->visited)
                    {
                        n->visited = true;
                        if (!(n->m_thing->flags & MF_NOBLOCKMAP))
                            PIT_ChangeSector(n->m_thing);
                        break;
                    }
            } while (n);
        }
    }
    // Mark all things invalid
    sector->moved = true;

    for (n = sector->touching_thinglist; n; n = n->m_snext)
        n->visited = false;

    do
    {
        for (n = sector->touching_thinglist; n; n = n->m_snext) // go through list
            if (!n->visited)                                    // unprocessed thing found
            {
                n->visited = true;                        // mark thing as processed
                if (!(n->m_thing->flags & MF_NOBLOCKMAP)) // jff 4/7/98 don't do these
                    PIT_ChangeSector(n->m_thing);         // process it
                break;                                    // exit and start over
            }
    } while (n); // repeat from scratch until all things left are marked valid

    return nofit;
}

//==========================================================================
//  Sector lists
//==========================================================================

static msecnode_t *sector_list = NULL;

/// \brief Adds sectors to the touching_sectorlist of an Actor.
/// \ingroup g_pit
/*!
  Locates all the sectors the object is in by looking at the lines that
  cross through it. You have already decided that the object is allowed
  at this location, so don't bother with checking impassable or
  blocking lines.
*/
static bool PIT_GetSectors(line_t *ld)
{
    if (!tmb.BoxTouchBox(ld->bbox))
        return true;

    if (tmb.BoxOnLineSide(ld) != -1)
        return true;

    // This line crosses through the object.

    // Collect the sector(s) from the line and add to the
    // sector_list you're examining. If the Thing ends up being
    // allowed to move to this position, then the sector_list
    // will be attached to the Thing's Actor at touching_sectorlist.

    sector_list = msecnode_t::AddToSectorlist(ld->frontsector, tmthing, sector_list);

    // Don't assume all lines are 2-sided, since some Things
    // like MT_TFOG are allowed regardless of whether their radius takes
    // them beyond an impassable linedef.

    // Use sidedefs instead of 2s flag to determine two-sidedness.

    if (ld->backsector)
        sector_list = msecnode_t::AddToSectorlist(ld->backsector, tmthing, sector_list);

    return true;
}

/// \brief Builds the touching_sectorlist of an Actor.
/// \ingroup g_iterators
/*!
  Alters/creates the sector_list that shows what sectors the object resides in.
*/
void Map::CreateSecNodeList(Actor *thing, fixed_t x, fixed_t y)
{
    // First, clear out the existing m_thing fields. As each node is
    // added or verified as needed, m_thing will be set properly. When
    // finished, delete all nodes where m_thing is still NULL. These
    // represent the sectors the Thing has vacated.

    msecnode_t *node = sector_list = thing->touching_sectorlist;
    while (node)
    {
        node->m_thing = NULL;
        node = node->m_tnext;
    }

    tmthing = thing;

    blockmap->IterateLinesRadius(x, y, tmthing->radius, PIT_GetSectors);

    // Add the sector of the (x,y) point to sector_list.

    sector_list = msecnode_t::AddToSectorlist(thing->subsector->sector, thing, sector_list);

    // Now delete any nodes that won't be used. These are the ones where
    // m_thing is still NULL.

    thing->touching_sectorlist = msecnode_t::CleanSectorlist(sector_list);
    sector_list = NULL; // just to be sure

    /*
    for (msecnode_t *p = thing->touching_sectorlist; p; p = p->m_tnext)
      if (!p->m_thing || !p->m_sector)
        I_Error("xxsdfsd");
    */
}

//===========================================
//    Teleportation
//===========================================

bool Actor::TeleportMove(const vec_t<fixed_t> &p)
{
    // check if we can teleport there
    position_check_t *ccc = CheckPosition(p, PC_TELEPORT);
    if (!ccc->xy_move_ok)
        return false;

    // NOTE: teleportation will fudge with destination z coord if necessary
    if (ccc->op.Range() < height)
        return false;

    vec_t<fixed_t> np(p);

    if (np.z < ccc->op.bottom)
        np.z = ccc->op.bottom;

    if (np.z + height > ccc->op.top)
        np.z = ccc->op.top - height;

    // now that we have geometrically enough space, telefrag the contacted things
    for (int i = ccc->thingshit.size() - 1; i >= 0; i--)
    {
        Actor *a = ccc->thingshit[i];

        // vanilla Heretic PIT_StompThing has no height test: whatever shootable thing overlaps in x and y counts
        if (game.mode == gm_heretic)
        {
            if (!(a->flags & MF_SHOOTABLE))
                ccc->thingshit[i] = NULL; // vanilla leaves such things alone
            else if (!(flags2 & MF2_TELESTOMP))
                return false;
            continue;
        }
        // outside Z reach?
        else if (np.z >= a->Top())
        {
            // over, ignore
            ccc->thingshit[i] = NULL;
            continue;
        }
        else if (np.z + height <= a->Feet())
        {
            // under, ignore
            ccc->thingshit[i] = NULL;
            continue;
        }

        // Monsters don't stomp things unless they come from a bossbrain shooter.
        if (!(flags2 & MF2_TELESTOMP))
            return false;

        if (!(a->flags & MF_SHOOTABLE))
            return false; // cannot be stomped
    }

    // if there are no obstacles, do the teleportation
    for (int i = ccc->thingshit.size() - 1; i >= 0; i--)
    {
        Actor *a = ccc->thingshit[i];
        if (!a)
            continue;

        int dmg = 10000;
        Actor *victim_a = a;
        if (Inherits<VoodooDoll>() && a->Inherits<VoodooDoll>())
        {
            // 1x p_map.c:255 insta-death by teleporting a voodoo doll onto another one, used by
            // some wads. Redirect and tame it according to voodoo_mode and instadeath.
            if (voodoo_mode != voodoo::VANILLA)
            {
                if (voodoo::Retargets(voodoo_mode) && spechit_player && spechit_player->pawn)
                    victim_a = spechit_player->pawn;
                // knock the player back
                victim_a->vel.x = victim_a->vel.x * -32;
                victim_a->vel.y = victim_a->vel.y * -32;
                victim_a->vel.z = victim_a->vel.z - 8;
            }
            voodoo::Telefrag t = voodoo::TelefragEffect(cv_instadeath.value, cv_deathmatch.value);
            dmg = t.damage;
            if (t.stun)
                victim_a->reactiontime = t.stun;
        }
        victim_a->Damage(this, this, dmg, dt_telefrag | (dmg >= 10000 ? dt_always : 0)); // 'frag it
    }

    // the move is ok, so link the thing into its new position
    UnsetPosition();
    pos = np;
    floorz = ccc->op.bottom;
    dropoffz = ccc->op.lowfloor;
    ceilingz = ccc->op.top;
    SetPosition();

    return true;
}

//===========================================
//  Spikes
//===========================================

/// \brief Checks if an Actor is hit by a Hexen spike.
/// \ingroup g_pit
/*!
  Well.
*/
static bool PIT_ThrustStompThing(Actor *thing)
{
    if (!(thing->flags & MF_SHOOTABLE))
        return true;

    fixed_t blockdist = thing->radius + tmthing->radius;
    if (abs(thing->pos.x - tmthing->pos.x) >= blockdist ||
        abs(thing->pos.y - tmthing->pos.y) >= blockdist || thing->Feet() > tmthing->Top())
        return true; // didn't hit it

    if (thing == tmthing)
        return true; // don't clip against self

    thing->Damage(tmthing, tmthing, 10001, dt_crushing);
    tmthing->args[1] = 1; // Mark thrust thing as bloody

    return true;
}

void P_ThrustSpike(Actor *actor)
{
    tmthing = actor;
    // stomp on any things contacted
    actor->mp->blockmap->IterateThingsRadius(
        actor->pos.x, actor->pos.y, actor->radius + MAXRADIUS, PIT_ThrustStompThing);
}

// ok if line does not touch the box (or is not blocking)
bool PIT_BBoxFit(line_t *ld)
{
    if (!tmb.BoxTouchBox(ld->bbox))
        return true;

    if (tmb.BoxOnLineSide(ld) != -1)
        return true;

    if (ld->flags & ML_BLOCKING)
        return false;

    return true;
}

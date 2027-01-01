// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: p_saveg.cpp 522 2008-01-20 22:42:23Z smite-meister $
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
/// \brief Archiving: SaveGame I/O.

#include "doomdata.h"
#include "doomdef.h"
#include "p_hacks.h"

#include "command.h"
#include "console.h"

#include "m_archive.h"

#include "compat.h"
#include "g_actor.h"
#include "g_decorate.h"
#include "g_game.h"
#include "p_effects.h"
#include "r_main.h"
#include "g_level.h"
#include "g_blockmap.h"
#include "g_map.h"
#include "g_mapinfo.h"
#include "g_umapinfo.h"
#include "g_pawn.h"
#include "g_player.h"
#include "g_team.h"

#include "g_input.h"
#include "am_map.h"
#include "n_connection.h"
#include "n_interface.h"

#include "p_polyobj.h"
#include "p_spec.h"

#include "hardware/md3.h"
#include "m_menu.h"
#include "m_misc.h"
#include "save_info.h"
#include "m_random.h"
#include "m_swap.h"
#include "r_data.h"
#include "r_sprite.h"
#include "t_acs.h"
#include "t_parse.h"
#include "t_script.h"
#include "t_vari.h"

#include "s_sound.h"
#include "tables.h"
#include "w_wad.h"
#include "z_zone.h"

#include "hud.h"

/*
  Rough saving order:
  Game: mapinfo, clustermap, episodes, teams, players, rest.
  MapInfo: Map
  Map: sectors, lines/sides, polyobjs, scripts, Thinkers, rest.
  Thinker: stuff, pointers to other Thinkers.
  PlayerInfo: stuff, pawn, pov, hubsavepawn.

  Extraction of Thinkers requires active_map, which is only set at Map::Unserialize.
  Ergo, if a Thinker needs a Map during unserialization, its Map must be Unserialized first,
  or must save the Map reference as well.
*/

enum consistency_marker_t
{
    // consistency markers in the savegame
    MARK_GROUP = 0x71717171,
    MARK_MAP = 0x8ae51d73,
    MARK_POLYOBJ = 0x3c3c3c3c,
    MARK_SCRIPT = 0x37c4fe01,
    MARK_THINK = 0x1c02fa39,
    MARK_MISC = 0xabababab,

    // this special marker is used to denote the end of a collection of objects
    MARK_END = 0xffffffff,
};

// assumes a is the LArchive
#define ST_PTR(p, array)                                                                           \
    {                                                                                              \
        int temp;                                                                                  \
        a << (temp = p ? (p - array) : -1);                                                        \
    }
#define RE_PTR(p, array)                                                                           \
    {                                                                                              \
        int temp = 0;                                                                              \
        a << temp;                                                                                 \
        p = (temp == -1) ? NULL : &array[temp];                                                    \
    }

//==============================================
// Marshalling functions for various Thinkers
//==============================================

int acs_t::Marshal(LArchive &a)
{
    int temp = 0;
    if (a.IsStoring())
    {
        a << def->number;
        a << (temp = (reinterpret_cast<byte *>(ip) - mp->ACS_base)); // byte offset
        a.Write((byte *)stack, sizeof(stack));
        a.Write((byte *)vars, sizeof(vars));
        Thinker::Serialize(triggerer, a);
        ST_PTR(line, mp->lines);
    }
    else
    {
        a << temp;
        def = mp->ACS_FindScript(temp);
        if (!def)
            I_Error("Saved game runs ACS script %d, which this map does not have!\n", temp);
        def->instance = this;
        a << temp;
        ip = reinterpret_cast<Sint32 *>(&mp->ACS_base[temp]);
        a.Read((byte *)stack, sizeof(stack));
        a.Read((byte *)vars, sizeof(vars));
        triggerer = reinterpret_cast<Actor *>(Thinker::Unserialize(a));
        RE_PTR(line, mp->lines);
    }

    a << sp << side << delay;
    return 0;
}

int sectoreffect_t::Marshal(LArchive &a)
{
    int temp = 0;
    if (a.IsStoring())
    {
        if (!sector)
            I_Error("Sectoreffect with no sector!\n");
        a << (temp = sector - mp->sectors);
    }
    else
    {
        a << temp;
        if (temp >= mp->numsectors)
            I_Error("Invalid sector for a Sectoreffect!\n");
        sector = &mp->sectors[temp];
    }

    return 0;
}

int lightfx_t::Marshal(LArchive &a)
{
    sectoreffect_t::Marshal(a);
    if (!a.IsStoring())
        sector->lightingdata = this;

    a << type << count << maxlight << minlight << maxtime << mintime;
    return 0;
}

int phasedlight_t::Marshal(LArchive &a)
{
    sectoreffect_t::Marshal(a);
    if (!a.IsStoring())
        sector->lightingdata = this;

    a << base << index;
    return 0;
}

int floor_t::Marshal(LArchive &a)
{
    sectoreffect_t::Marshal(a);
    if (!a.IsStoring())
        sector->floordata = this;

    a << type << crush << speed << modelsec << texture << destheight;
    return 0;
}

int stair_t::Marshal(LArchive &a)
{
    sectoreffect_t::Marshal(a);
    if (!a.IsStoring())
        sector->floordata = this;

    a << state << resetcount << wait << stepdelay << speed << destheight << originalheight
      << delayheight << stepdelta;
    return 0;
}

int elevator_t::Marshal(LArchive &a)
{
    sectoreffect_t::Marshal(a);
    if (!a.IsStoring())
        sector->floordata = sector->ceilingdata = this;

    a << type << crush << floordest << ceilingdest << floorspeed << ceilingspeed;
    return 0;
}

int floorwaggle_t::Marshal(LArchive &a)
{
    sectoreffect_t::Marshal(a);
    if (!a.IsStoring())
        sector->floordata = this;

    a << state << phase << freq << baseheight << amp << maxamp << ampdelta << wait;
    return 0;
}

int plat_t::Marshal(LArchive &a)
{
    sectoreffect_t::Marshal(a);
    if (!a.IsStoring())
    {
        sector->floordata = this;
        mp->AddActivePlat(this);
    }

    a << type << status;
    a << speed << low << high << wait << count;

    return 0;
}

int ceiling_t::Marshal(LArchive &a)
{
    sectoreffect_t::Marshal(a);
    if (!a.IsStoring())
    {
        sector->ceilingdata = this;
        mp->AddActiveCeiling(this);
    }

    a << type << crush << speed << destheight << modelsec << texture;

    return 0;
}

int crusher_t::Marshal(LArchive &a)
{
    ceiling_t::Marshal(a);
    a << downspeed << upspeed << bottomheight << topheight;
    return 0;
}

int vdoor_t::Marshal(LArchive &a)
{
    sectoreffect_t::Marshal(a);
    if (!a.IsStoring())
        sector->ceilingdata = this;

    a << type << direction << topheight << speed << topwait << topcount << boomlighttag;
    return 0;
}

int button_t::Marshal(LArchive &a)
{
    if (a.IsStoring())
    {
        ST_PTR(line, mp->lines);
    }
    else
    {
        RE_PTR(line, mp->lines);
        soundorg = &line->frontsector->soundorg;
    }

    a << texture << timer << where;
    return 0;
}

int scroll_t::Marshal(LArchive &a)
{
    a << type << affectee << vx << vy;
    a << last_height << accel << vdx << vdy;

    if (a.IsStoring())
    {
        ST_PTR(control, mp->sectors);
    }
    else
    {
        RE_PTR(control, mp->sectors);
    }
    return 0;
}

int pusher_t::Marshal(LArchive &a)
{
    sectoreffect_t::Marshal(a);

    a << type << x_mag << y_mag << magnitude << radius;
    a << x << y;
    if (a.IsStoring())
        Thinker::Serialize(source, a);
    else
        source = reinterpret_cast<DActor *>(Thinker::Unserialize(a));
    return 0;
}

int polyobject_t::Marshal(LArchive &a)
{
    unsigned id = a.IsStoring() ? poly->id : 0;
    a << id;
    if (!a.IsStoring())
    {
        // the map has built its polyobjs already, mover and polyobj point at each other
        poly = mp->PO_FindPolyobj(id);
        if (!poly)
            I_Error("A saved mover has an unknown polyobj %u.\n", id);
        poly->thinker = this;
    }
    return 0;
}

int polyrotator_t::Marshal(LArchive &a)
{
    polyobject_t::Marshal(a);
    a << ang_vel << dist;
    return 0;
}

int polymover_t::Marshal(LArchive &a)
{
    polyobject_t::Marshal(a);
    a << speed << dist << angle << xs << ys;
    return 0;
}

int polydoor_swing_t::Marshal(LArchive &a)
{
    polyrotator_t::Marshal(a);
    a << closing << open_delay << delay << initial_dist;
    return 0;
}

int polydoor_slide_t::Marshal(LArchive &a)
{
    polymover_t::Marshal(a);
    a << closing << open_delay << delay << initial_dist;
    return 0;
}

enum presentation_id_t
{
    PID_NONE = 0,
    PID_SPRITE,
    PID_MODEL
};

int presentation_t::Serialize(presentation_t *p, LArchive &a)
{
    // much simpler than the Thinker serialization.
    int temp;

    if (p)
        p->Marshal(a); // handles the type id as well.
    else
        a << (temp = PID_NONE);
    return 0;
}

presentation_t *presentation_t::Unserialize(LArchive &a)
{
    presentation_t *p;
    int temp = 0;
    a << temp; // read the type id

    switch (temp)
    {
        case PID_NONE:
            return NULL;

        case PID_SPRITE:
            p = new spritepres_t();
            break;

        case PID_MODEL:
            p = new modelpres_t();
            break;

        default:
            I_Error("Unknown presentation id %d!\n", temp);
            break;
    }

    p->Marshal(a);
    return p;
}

int spritepres_t::Marshal(LArchive &a)
{
    int temp = 0;
    if (a.IsStoring())
    {
        a << (temp = PID_SPRITE); // type id
        a << (temp = info->GetMobjType());
        a << (temp = G_StateNumber(state));
        a << (temp = animseq);
    }
    else
    {
        a << temp;
        info = aid[static_cast<mobjtype_t>(temp)];
        a << temp;
        state_t *st = G_StateFromNumber(temp);
        spr = NULL;
        SetFrame(st);
        a << temp;
        animseq = static_cast<animseq_e>(temp);
    }

    a << color;
    return 0;
}

int modelpres_t::Marshal(LArchive &a)
{
    int temp = 0;
    if (a.IsStoring())
    {
        a << (temp = PID_MODEL); // type id
        a.Write(reinterpret_cast<const byte *>(mdl->GetName()), 64);
        // TODO animseq. necessary?
    }
    else
    {
        char str[64];
        a.Read(reinterpret_cast<byte *>(str), 64);
        mdl = models.Get(str);
        lastupdate = 0;
        animseq = animseq_e(0);
    }

    for (int k = 0; k < 3; k++)
        a << st[k].seq << st[k].frame << st[k].nextframe << st[k].interp;

    a << color << flags;
    return 0;
}

int Actor::Marshal(LArchive &a)
{
    a << pos << vel;
    a << yaw << pitch;
    a << mass << radius << height;
    a << health;

    a << flags << flags2 << eflags;

    a << tid << special;
    for (int i = 0; i < 5; i++)
        a << args[i];

    a << reactiontime << floorclip;
    a << team;

    if (a.IsStoring())
    {
        presentation_t::Serialize(pres, a);
        ST_PTR(spawnpoint, mp->mapthings);
        Thinker::Serialize(owner, a);
        Thinker::Serialize(target, a);
    }
    else
    {
        pres = presentation_t::Unserialize(a);
        RE_PTR(spawnpoint, mp->mapthings);
        owner = reinterpret_cast<Actor *>(Thinker::Unserialize(a));
        target = reinterpret_cast<Actor *>(Thinker::Unserialize(a));

        if (mp)
        {
            if (spawnpoint)
                spawnpoint->mobj = this;
            // set links to map geometry
            floorz = ceilingz = 0; // TEST
            SetPosition();
        }
    }

    return 0;
}

int DActor::Marshal(LArchive &a)
{
    // NOTE is it really worth the effort to do this delta-coding?

    enum dactor_diff_e
    {
        MD_SPAWNPOINT = 0x000001,
        MD_TYPE = 0x000002,
        MD_XY = 0x000004,
        MD_Z = 0x000008,
        MD_MOM = 0x000010,
        MD_MASS = 0x000020,
        MD_RADIUS = 0x000040,
        MD_HEIGHT = 0x000080,
        MD_HEALTH = 0x000100,

        MD_FLAGS = 0x000200,
        MD_FLAGS2 = 0x000400,
        MD_EFLAGS = 0x000800,

        MD_TID = 0x001000,
        MD_SPECIAL = 0x002000,
        MD_RTIME = 0x004000,
        MD_FLOORCLIP = 0x008000,
        MD_TEAM = 0x010000,

        MD_STATE = 0x020000,
        MD_TICS = 0x040000,
        MD_MOVEDIR = 0x080000,
        MD_MOVECOUNT = 0x100000,
        MD_THRESHOLD = 0x200000,
        MD_LASTLOOK = 0x400000,
        MD_SPECIAL1 = 0x800000,
        MD_SPECIAL2 = 0x1000000,
        MD_SPECIAL3 = 0x2000000,

        MD_TARGET = 0x4000000,
        MD_OWNER = 0x8000000,
        MD_FLAGS3 = 0x10000000,
        MD_LASTENEMY = 0x20000000,
        MD_TRACER = 0x40000000,
        MD_MBFCOUNT = 0x80000000, // pursuecount, strafecount and tipcount (1x p_saveg.c:2092)
    };

    int temp = 0;
    short stemp = 0;
    int i;

    unsigned diff = 0;

    if (a.IsStoring())
    {
        // find the differences
        if (spawnpoint)
        {
            diff = MD_SPAWNPOINT;

            if ((pos.x != spawnpoint->x) || (pos.y != spawnpoint->y) ||
                (yaw != unsigned(ANG45 * (spawnpoint->angle / 45))) || pitch)
                diff |= MD_XY;

            if (type != spawnpoint->ai->GetMobjType())
                diff |= MD_TYPE;
        }
        else
        {
            // not a map spawned thing so make it from scratch
            diff = MD_XY | MD_TYPE;
        }

        // not the default but the most probable
        if (pos.z != floorz)
            diff |= MD_Z;
        if (vel != vec_t<fixed_t>(0, 0, 0))
            diff |= MD_MOM;

        if (mass != info->mass)
            diff |= MD_MASS;
        if (radius != info->radius)
            diff |= MD_RADIUS;
        if (height != info->height)
            diff |= MD_HEIGHT;

        if (health != info->spawnhealth)
            diff |= MD_HEALTH;
        if (flags != info->flags)
            diff |= MD_FLAGS;
        if (flags2 != info->flags2)
            diff |= MD_FLAGS2;
        if (flags3 != info->flags3)
            diff |= MD_FLAGS3;
        if (eflags)
            diff |= MD_EFLAGS;

        if (tid)
            diff |= MD_TID;
        // args are also a thing's own working values (a Wraithverge spirit's turn speed)
        if (special || args[0] || args[1] || args[2] || args[3] || args[4])
            diff |= MD_SPECIAL;
        if (reactiontime != info->reactiontime)
            diff |= MD_RTIME;
        if (floorclip != 0)
            diff |= MD_FLOORCLIP;
        if (team)
            diff |= MD_TEAM;

        if (state != info->spawnstate)
            diff |= MD_STATE;
        if (tics != state->tics)
            diff |= MD_TICS;

        if (movedir)
            diff |= MD_MOVEDIR;
        if (movecount)
            diff |= MD_MOVECOUNT;
        if (threshold)
            diff |= MD_THRESHOLD;
        if (lastlook != -1)
            diff |= MD_LASTLOOK;
        if (special1)
            diff |= MD_SPECIAL1;
        if (special2)
            diff |= MD_SPECIAL2;
        if (special3)
            diff |= MD_SPECIAL3;

        if (owner)
            diff |= MD_OWNER;
        if (target)
            diff |= MD_TARGET;
        if (lastenemy)
            diff |= MD_LASTENEMY;
        if (tracer)
            diff |= MD_TRACER;
        if (pursuecount || strafecount || tipcount)
            diff |= MD_MBFCOUNT;

        a << diff; // store the bit field

        if (diff & MD_SPAWNPOINT)
        {
            stemp = spawnpoint - mp->mapthings;
            a << stemp;
        }

        if (diff & MD_TYPE)
            a << (stemp = type);

        if (diff & MD_XY)
            a << pos.x << pos.y << yaw << pitch;
        if (diff & MD_Z)
            a << pos.z;
        if (diff & MD_MOM)
            a << vel;

        if (diff & MD_MASS)
            a << mass;
        if (diff & MD_RADIUS)
            a << radius;
        if (diff & MD_HEIGHT)
            a << height;
        if (diff & MD_HEALTH)
            a << health;

        if (diff & MD_FLAGS)
            a << flags;
        if (diff & MD_FLAGS2)
            a << flags2;
        if (diff & MD_FLAGS3)
            a << flags3; // includes MF3_FRIEND, as 1x saves the whole flags word
        if (diff & MD_EFLAGS)
            a << eflags;

        if (diff & MD_TID)
            a << tid;
        if (diff & MD_SPECIAL)
        {
            a << special;
            for (i = 0; i < 5; i++)
                a << args[i];
        }
        if (diff & MD_RTIME)
            a << reactiontime;
        if (diff & MD_FLOORCLIP)
            a << floorclip;
        if (diff & MD_TEAM)
            a << team;

        if (diff & MD_STATE)
        {
            temp = G_StateNumber(state);
            a << temp;
        }
        if (diff & MD_TICS)
            a << tics;

        if (diff & MD_MOVEDIR)
            a << movedir;
        if (diff & MD_MOVECOUNT)
            a << movecount;
        if (diff & MD_THRESHOLD)
            a << threshold;
        if (diff & MD_LASTLOOK)
            a << lastlook;
        if (diff & MD_MBFCOUNT)
        {
            a << pursuecount;
            a << strafecount;
            a << tipcount;
        }

        if (diff & MD_SPECIAL1)
            a << special1;
        if (diff & MD_SPECIAL2)
            a << special2;
        if (diff & MD_SPECIAL3)
            a << special3;

        if (diff & MD_OWNER)
            Thinker::Serialize(owner, a);
        if (diff & MD_TARGET)
            Thinker::Serialize(target, a);
        if (diff & MD_LASTENEMY)
            Thinker::Serialize(lastenemy, a);
        if (diff & MD_TRACER)
            Thinker::Serialize(tracer, a);
    }
    else
    {
        // retrieving
        a << diff;

        if (diff & MD_SPAWNPOINT)
        {
            a << stemp;
            spawnpoint = mp->mapthings + stemp;
            spawnpoint->mobj = this;
        }

        if (diff & MD_TYPE)
        {
            a << stemp;
            type = mobjtype_t(stemp);
        }
        else
            type = spawnpoint->ai->GetMobjType();

        info = aid[type];
        {
            // use info for init, correct later
            mass = info->mass;
            radius = info->radius;
            height = info->height;
            health = info->spawnhealth;
            flags = info->flags;
            flags2 = info->flags2;
            flags3 = info->flags3;
            reactiontime = info->reactiontime;
            state = info->spawnstate;
        }

        if (diff & MD_XY)
            a << pos.x << pos.y << yaw << pitch;
        else
        {
            pos.x = spawnpoint->x;
            pos.y = spawnpoint->y;
            yaw = ANG45 * (spawnpoint->angle / 45);
            pitch = 0;
        }

        if (diff & MD_Z)
            a << pos.z;
        if (diff & MD_MOM)
            a << vel; // else zero (by constructor)

        if (diff & MD_MASS)
            a << mass;
        if (diff & MD_RADIUS)
            a << radius;
        if (diff & MD_HEIGHT)
            a << height;
        if (diff & MD_HEALTH)
            a << health;

        if (diff & MD_FLAGS)
            a << flags;
        if (diff & MD_FLAGS2)
            a << flags2;
        if (diff & MD_FLAGS3)
            a << flags3; // includes MF3_FRIEND, as 1x saves the whole flags word
        if (diff & MD_EFLAGS)
            a << eflags;

        if (diff & MD_TID)
            a << tid;
        if (diff & MD_SPECIAL)
        {
            a << special;
            for (i = 0; i < 5; i++)
                a << args[i];
        }
        if (diff & MD_RTIME)
            a << reactiontime;
        if (diff & MD_FLOORCLIP)
            a << floorclip;
        if (diff & MD_TEAM)
            a << team;

        if (diff & MD_STATE)
        {
            a << temp;
            state = G_StateFromNumber(temp);
        }
        if (diff & MD_TICS)
            a << tics;
        else
            tics = state->tics;

        if (diff & MD_MOVEDIR)
            a << movedir;
        if (diff & MD_MOVECOUNT)
            a << movecount;
        if (diff & MD_THRESHOLD)
            a << threshold;
        if (diff & MD_LASTLOOK)
            a << lastlook;
        if (diff & MD_MBFCOUNT)
        {
            a << pursuecount;
            a << strafecount;
            a << tipcount;
        }

        if (diff & MD_SPECIAL1)
            a << special1;
        if (diff & MD_SPECIAL2)
            a << special2;
        if (diff & MD_SPECIAL3)
            a << special3;

        if (diff & MD_OWNER)
            owner = reinterpret_cast<Actor *>(Thinker::Unserialize(a));
        if (diff & MD_TARGET)
            target = reinterpret_cast<Actor *>(Thinker::Unserialize(a));
        if (diff & MD_LASTENEMY)
            lastenemy = reinterpret_cast<Actor *>(Thinker::Unserialize(a));
        if (diff & MD_TRACER)
            tracer = reinterpret_cast<Actor *>(Thinker::Unserialize(a));

        // set sprev, snext, bprev, bnext, subsector
        if (mp)
        {
            floorz = ceilingz = 0; // TEST
            SetPosition();
        }

        if (!(diff & MD_Z))
            pos.z = floorz;

        // Try to load 3D model, fall back to sprites if not found
        if (!info->modelname.empty())
        {
            modelpres_t *model = new modelpres_t(info->modelname.c_str());
            if (model->IsModelLoaded())
                pres = model;
            else
            {
                delete model;
                pres = new spritepres_t(info, 0);
            }
        }
        else
            pres = new spritepres_t(info, 0);

        pres->SetFrame(state);
    }

    return 0;
}

int Pawn::Marshal(LArchive &a)
{
    Actor::Marshal(a);
    a << pclass << maxhealth << speed << toughness << attackphase;
    // NOTE info is handled at PlayerInfo::Unserialize()

    if (a.IsStoring())
    {
        Thinker::Serialize(attacker, a);
    }
    else
    {
        attacker = (Actor *)Thinker::Unserialize(a);
    }

    return 0;
}

int PlayerPawn::Marshal(LArchive &a)
{
    Pawn::Marshal(a);

    int i, temp;

    // player pointer doesn't need to be stored
    a << attackdown << usedown << jumpdown;
    a << refire << morphTics << fly_zspeed;

    a << keycards;

    for (i = 0; i < NUMAMMO; i++)
        a << ammo[i] << maxammo[i];

    for (i = 0; i < NUMARMOR; i++)
        a << armorfactor[i] << armorpoints[i];

    for (i = 0; i < NUMPOWERS; i++)
        a << powers[i];

    a << poisoncount << cheats << falltics << tired << drown;
    a << specialsector << extralight << fixedcolormap;

    if (a.IsStoring())
    {
        for (i = 0; i < NUMPSPRITES; i++)
        {
            ST_PTR(psprites[i].state, weaponstates);
            a << psprites[i].tics << psprites[i].sx << psprites[i].sy;
        }

        // inventory is closed.
        a << (temp = inventory.size());
        for (i = 0; i < temp; i++)
            a << inventory[i].type << inventory[i].count;

        a << (temp = pendingweapon);
        a << (temp = readyweapon);
        a << (temp = premorph_weapon);

        // NOTE: NUMWEAPONS better be <= 32
        temp = 0;
        for (i = 0; i < NUMWEAPONS; i++)
            if (weaponowned[i])
                temp |= (1 << i);
        a << temp; // we have already 32 weapon types. whew!
    }
    else
    {
        // loading
        for (i = 0; i < NUMPSPRITES; i++)
        {
            RE_PTR(psprites[i].state, weaponstates);
            a << psprites[i].tics << psprites[i].sx << psprites[i].sy;
        }

        a << temp;
        inventory.resize(temp);
        for (i = 0; i < temp; i++)
            a << inventory[i].type << inventory[i].count;

        a << temp;
        pendingweapon = weapontype_t(temp);
        a << temp;
        readyweapon = weapontype_t(temp);
        a << temp;
        premorph_weapon = weapontype_t(temp);

        a << temp;
        for (i = 0; i < NUMWEAPONS; i++)
            weaponowned[i] = (temp & (1 << i));

        weaponinfo = powers[pw_weaponlevel2] ? wpnlev2info : wpnlev1info;
    }

    return 0;
}

int VoodooDoll::Marshal(LArchive &a)
{
    PlayerPawn::Marshal(a);

    // who gets hurt for it, which goes with the dolls
    int trigger = spechit_player ? spechit_player->number : 0;
    a << voodoo_mode << trigger;

    if (a.IsStoring())
        Thinker::Serialize(victim, a);
    else
    {
        loaded_trigger = trigger;
        Thinker *t = Thinker::Unserialize(a);
        victim = t ? t->Inherits<PlayerPawn>() : NULL;
        // it has the looks of its victim, not its own
        delete pres;
        pres = victim ? victim->pres : NULL;
    }
    return 0;
}

//==============================================
//   Script serialization stuff
//==============================================

int svariable_t::Serialize(LArchive &a)
{
    a << name;
    a << type;
    switch (type)
    {
        case svt_string:
            a << value.s;
            break;
        case svt_int:
        case svt_fixed:
            a << value.i;
            break;
        case svt_actor:
            Thinker::Serialize(value.mobj, a);
            break;
    }

    return 0;
}

int svariable_t::Unserialize(LArchive &a)
{
    a << name;
    a << type;
    switch (type)
    {
        case svt_string:
            a << value.s;
            break;
        case svt_int:
        case svt_fixed:
            a << value.i;
            break;
        case svt_actor:
            value.mobj = (Actor *)Thinker::Unserialize(a);
            break;
    }

    return 0;
}

int script_t::Serialize(LArchive &a)
{
    // count number of variables
    int i, n = 0;
    for (i = 0; i < VARIABLESLOTS; i++)
    {
        svariable_t *sv = variables[i];
        while (sv && sv->type != svt_label)
        {
            n++;
            sv = sv->next;
        }
    }
    a << n;

    // go thru hash chains, store each variable
    for (i = 0; i < VARIABLESLOTS; i++)
    {
        // go thru this hashchain
        svariable_t *sv = variables[i];

        // once we get to a label there can be no more actual
        // variables in the list to store
        while (sv && sv->type != svt_label)
        {
            sv->Serialize(a);
            sv = sv->next;
        }
    }

    return 0;
}

int script_t::Unserialize(LArchive &a)
{
    int i, n = 0;

    // free all the variables in the script first
    for (i = 0; i < VARIABLESLOTS; i++)
    {
        svariable_t *sv = variables[i];

        while (sv && sv->type != svt_label)
        {
            svariable_t *next = sv->next;
            Z_Free(sv);
            sv = next;
        }
        variables[i] = sv; // null or label
    }

    // now read the number of variables from the savegame file
    a << n;
    for (i = 0; i < n; i++)
    {
        svariable_t *sv = (svariable_t *)Z_Malloc(sizeof(svariable_t), PU_LEVEL, 0);
        sv->Unserialize(a);

        // link in the new variable
        int hashkey = script_t::variable_hash(sv->name);
        sv->next = variables[hashkey];
        variables[hashkey] = sv;
    }

    return 0;
}

//==============================================
//  Map serialization
//==============================================

enum mapdiff_e
{
    // sectors
    // diff
    SD_FLOORHT = 0x01,
    SD_CEILHT = 0x02,
    SD_FLOORPIC = 0x04,
    SD_CEILPIC = 0x08,
    SD_LIGHT = 0x10,
    SD_SPECIAL = 0x20,
    SD_TAG = 0x40,
    SD_DIFF2 = 0x80,

    // diff2
    SD_FXOFFS = 0x01,
    SD_FYOFFS = 0x02,
    SD_CXOFFS = 0x04,
    SD_CYOFFS = 0x08,
    SD_STAIRLOCK = 0x10,
    SD_PREVSEC = 0x20,
    SD_NEXTSEC = 0x40,
    SD_SEQTYPE = 0x80,

    // line- and sidedefs
    // diff
    LD_FLAG = 0x01,
    LD_SPECIAL = 0x02,
    LD_ARGS = 0x04,
    LD_S1TEXOFF = 0x08,
    LD_S1TOPTEX = 0x10,
    LD_S1BOTTEX = 0x20,
    LD_S1MIDTEX = 0x40,
    LD_DIFF2 = 0x80,

    // diff2
    LD_S2TEXOFF = 0x01,
    LD_S2TOPTEX = 0x02,
    LD_S2BOTTEX = 0x04,
    LD_S2MIDTEX = 0x08,
};

int Map::Serialize(LArchive &a)
{
    unsigned temp;
    short stemp;
    int i, j, n;

    a.Marker(MARK_MAP);

    a << lumpname;
    // TODO save map md5 checksum, to make sure the correct map is loaded
    a << starttic << maptic;
    a << kills << items << secrets; // conceivably scripts could change these

    //----------------------------------------------
    {
        // record the changes in static geometry (as compared to wad)
        // "reload" the map to check for differences
        // TODO helluvalot of unneeded stuff is saved because of linedef/sector special mappings...
        // Perhaps we should really fake-setup the comparison map... or perhaps we'll just live with
        // it.

        int statsec = 0, statline = 0;
        byte diff = 0, diff2 = 0;

        struct
        {
            mapsector_t *sectors;
            mapsidedef_t *sides;
            union
            {
                doom_maplinedef_t *dlines;
                hex_maplinedef_t *hlines;
            };
        } comp;

        mapsector_t *ms = comp.sectors =
            static_cast<mapsector_t *>(fc.CacheLumpNum(lumpnum + LUMP_SECTORS, PU_DAVE));
        sector_t *ss = sectors;
        for (i = 0; i < numsectors; i++, ss++, ms++)
        {
            diff = diff2 = 0;
            if (ss->floorheight != SHORT(ms->floorheight))
                diff |= SD_FLOORHT;
            if (ss->ceilingheight != SHORT(ms->ceilingheight))
                diff |= SD_CEILHT;

            if (ss->floorpic && strncmp(ss->floorpic->GetName(), ms->floorpic, 8))
                diff |= SD_FLOORPIC;
            if (ss->ceilingpic && strncmp(ss->ceilingpic->GetName(), ms->ceilingpic, 8))
                diff |= SD_CEILPIC;

            if (ss->lightlevel != SHORT(ms->lightlevel))
                diff |= SD_LIGHT;
            if (ss->special != SHORT(ms->special))
                diff |= SD_SPECIAL;
            if (ss->tag != SHORT(ms->tag))
                diff |= SD_TAG;
            // floortype?
            if (ss->floor_xoffs != 0)
                diff2 |= SD_FXOFFS;
            if (ss->floor_yoffs != 0)
                diff2 |= SD_FYOFFS;
            if (ss->ceiling_xoffs != 0)
                diff2 |= SD_CXOFFS;
            if (ss->ceiling_yoffs != 0)
                diff2 |= SD_CYOFFS;
            if (ss->stairlock < 0)
                diff2 |= SD_STAIRLOCK;
            if (ss->nextsec != -1)
                diff2 |= SD_NEXTSEC;
            if (ss->prevsec != -1)
                diff2 |= SD_PREVSEC;
            if (ss->seqType)
                diff2 |= SD_SEQTYPE;

            if (diff2)
                diff |= SD_DIFF2;

            if (diff)
            {
                statsec++;

                a << i;
                a << diff;

                if (diff & SD_DIFF2)
                    a << diff2;
                if (diff & SD_FLOORHT)
                    a << ss->floorheight;
                if (diff & SD_CEILHT)
                    a << ss->ceilingheight;

                if (diff & SD_FLOORPIC)
                    a.Write((byte *)ss->floorpic->GetName(), 8);
                if (diff & SD_CEILPIC)
                    a.Write((byte *)ss->ceilingpic->GetName(), 8);

                if (diff & SD_LIGHT)
                    a << ss->lightlevel;
                if (diff & SD_SPECIAL)
                    a << ss->special;
                if (diff & SD_TAG)
                    a << ss->tag;

                if (diff2 & SD_FXOFFS)
                    a << ss->floor_xoffs;
                if (diff2 & SD_FYOFFS)
                    a << ss->floor_yoffs;
                if (diff2 & SD_CXOFFS)
                    a << ss->ceiling_xoffs;
                if (diff2 & SD_CYOFFS)
                    a << ss->ceiling_yoffs;
                if (diff2 & SD_STAIRLOCK)
                    a << ss->stairlock;
                if (diff2 & SD_NEXTSEC)
                    a << ss->nextsec;
                if (diff2 & SD_PREVSEC)
                    a << ss->prevsec;
                if (diff2 & SD_SEQTYPE)
                    a << ss->seqType;
            }
        }
        a << (temp = MARK_END);
        Z_Free(comp.sectors);

        doom_maplinedef_t *mld = comp.dlines =
            static_cast<doom_maplinedef_t *>(fc.CacheLumpNum(lumpnum + LUMP_LINEDEFS, PU_DAVE));
        hex_maplinedef_t *hld = comp.hlines;
        line_t *li = lines;

        mapsidedef_t *msd = comp.sides =
            static_cast<mapsidedef_t *>(fc.CacheLumpNum(lumpnum + LUMP_SIDEDEFS, PU_DAVE));
        side_t *si;

        // do lines
        for (i = 0; i < numlines; i++, li++)
        {
            diff = diff2 = 0;

            if (hexen_format)
            {
                if (li->flags != SHORT(hld->flags))
                    diff |= LD_FLAG;
                if (li->special != SHORT(hld->special))
                    diff |= LD_SPECIAL;
                for (j = 0; j < 5; j++)
                    if (li->args[j] != hld->args[j])
                        diff |= LD_ARGS;
                hld++;
            }
            else
            {
                if (li->flags != SHORT(mld->flags))
                    diff |= LD_FLAG;
                if (li->special != SHORT(mld->special))
                    diff |= LD_SPECIAL;
                // TODO save tag?
                mld++;
            }

            if (li->sideptr[0])
            {
                si = li->sideptr[0];
                temp = si - sides; // sidedef number

                if (si->textureoffset != SHORT(msd[temp].textureoffset))
                    diff |= LD_S1TEXOFF;

                // do texture diffing by comparing names to be sure
                if (si->toptexture && strncmp(si->toptexture->GetName(), msd[temp].toptexture, 8))
                    diff |= LD_S1TOPTEX;
                if (si->bottomtexture &&
                    strncmp(si->bottomtexture->GetName(), msd[temp].bottomtexture, 8))
                    diff |= LD_S1BOTTEX;
                if (si->midtexture && strncmp(si->midtexture->GetName(), msd[temp].midtexture, 8))
                    diff |= LD_S1MIDTEX;
            }
            if (li->sideptr[1])
            {
                si = li->sideptr[1];
                temp = si - sides; // sidedef number

                if (si->textureoffset != SHORT(msd[temp].textureoffset))
                    diff2 |= LD_S2TEXOFF;

                if (si->toptexture && strncmp(si->toptexture->GetName(), msd[temp].toptexture, 8))
                    diff2 |= LD_S2TOPTEX;
                if (si->bottomtexture &&
                    strncmp(si->bottomtexture->GetName(), msd[temp].bottomtexture, 8))
                    diff2 |= LD_S2BOTTEX;
                if (si->midtexture && strncmp(si->midtexture->GetName(), msd[temp].midtexture, 8))
                    diff2 |= LD_S2MIDTEX;

                if (diff2)
                    diff |= LD_DIFF2;
            }

            if (diff)
            {
                statline++;

                a << i;
                a << diff;
                if (diff & LD_DIFF2)
                    a << diff2;
                if (diff & LD_FLAG)
                    a << li->flags;
                if (diff & LD_SPECIAL)
                    a << li->special;
                if (diff & LD_ARGS)
                    for (j = 0; j < 5; j++)
                        a << li->args[j];

                si = li->sideptr[0];
                if (diff & LD_S1TEXOFF)
                    a << si->textureoffset;

                if (diff & LD_S1TOPTEX)
                    a << si->toptexture;
                if (diff & LD_S1BOTTEX)
                    a << si->bottomtexture;
                if (diff & LD_S1MIDTEX)
                    a << si->midtexture;

                si = li->sideptr[1];
                if (diff2 & LD_S2TEXOFF)
                    a << si->textureoffset;

                if (diff2 & LD_S2TOPTEX)
                    a << si->toptexture;
                if (diff2 & LD_S2BOTTEX)
                    a << si->bottomtexture;
                if (diff2 & LD_S2MIDTEX)
                    a << si->midtexture;
            }
        }
        a << (temp = MARK_END);
        Z_Free(comp.dlines);
        Z_Free(comp.sides);
        CONS_Printf("%d/%d sectors, %d/%d lines saved\n", statsec, numsectors, statline, numlines);
    }
    //----------------------------------------------
    // polyobjs
    a.Marker(MARK_POLYOBJ);

    for (i = 0; i < NumPolyobjs; i++)
    {
        // turns are whole fine angles, so the lowest bit is free to say that it has turned
        angle_t ang = polyobjs[i].angle | angle_t(polyobjs[i].turned ? 1 : 0);
        a << polyobjs[i].id << ang << polyobjs[i].origin.x << polyobjs[i].origin.y;
    }

    //----------------------------------------------
    // scripts
    a.Marker(MARK_SCRIPT);

    for (acs_script_iter_t i = ACS_scripts.begin(); i != ACS_scripts.end(); i++)
    {
        acs_script_t &s = i->second;
        a << (int &)s.state;
        a << s.wait_data;
    }

    a.Write(reinterpret_cast<byte *>(ACS_map_vars), sizeof(ACS_map_vars));

    // FS: levelscript contains the map global variables (everything else can be loaded from the
    // WAD)
    FS_levelscript->Serialize(a);

    // runningscripts (scripts currently suspended)
    runningscript_t *rs;

    // count runningscripts
    n = 0;
    for (rs = FS_runningscripts; rs; rs = rs->next)
        n++;
    a << n;

    // now archive them
    for (rs = FS_runningscripts; rs; rs = rs->next)
    {
        a << rs->script->scriptnum;
        a << (n = (rs->savepoint - rs->script->data)); // offset
        a << (int &)rs->wait_type;
        a << rs->wait_data;

        Thinker::Serialize(rs->trigger, a);

        // count number of variables
        n = 0;
        for (i = 0; i < VARIABLESLOTS; i++)
        {
            svariable_t *sv = rs->variables[i];
            while (sv && sv->type != svt_label)
            {
                n++;
                sv = sv->next;
            }
        }
        a << n;

        // go thru hash chains, store each variable
        for (i = 0; i < VARIABLESLOTS; i++)
        {
            svariable_t *sv = rs->variables[i];
            while (sv && sv->type != svt_label)
            {
                sv->Serialize(a);
                sv = sv->next;
            }
        }
    }

    // TODO Archive the script camera.

    //----------------------------------------------
    // Thinkers (including map objects aka Actors)
    a.Marker(MARK_THINK);

    Thinker *th;
    // Now we use a one-pass recursive iteration of thinkers.
    //   Another possible way to do this:
    //   First do a recursive iteration of the thinkers, ONLY to create the pointer->id map.
    //   Then iterate the map serializing each element in turn (first writing the ID, of course).

    i = 0;
    // only the stuff in the thinker ring is checked
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
    {
        th->CheckPointers(); // clear pointers to deleted items
        i++;
    }

    a << i; // store the number of thinkers in ring

    for (th = thinkercap.next; th != &thinkercap; th = th->next)
    {
        Thinker::Serialize(th, a);
    }

    a.Marker(MARK_MISC);
    //----------------------------------------------
    // respawnqueue
    n = itemrespawnqueue.size();
    a << n;
    for (i = 0; i < n; i++)
    {
        temp = itemrespawnqueue[i] - mapthings;
        a << temp;
        a << itemrespawntime[i];
    }

    //----------------------------------------------
    // the rest

    n = TID_map.size();
    a << n;
    for (TID_map_iter_t t = TID_map.begin(); t != TID_map.end(); t++)
    {
        stemp = t->first;
        a << stemp;
        if (a.HasStored(t->second, temp))
            a << temp;
        else
            I_Error("Crap in TIDmap!\n");
    }

    if (game.mode == gm_heretic)
        ArchiveHereticAmbient(a);
    if (game.mode == gm_hexen && effects)
        effects->Archive(a);

    // TODO Sound sequences

    return 0;
}

int Map::Unserialize(LArchive &a)
{
    unsigned temp = 0;
    short stemp = 0;
    int i, n = 0;

    if (!a.Marker(MARK_MAP))
        return -1;

    a.active_map = this; // so the Thinkers can be extracted OK

    // first we load and setup the map, but without spawning any Thinkers if possible
    a << lumpname;
    // TODO load map md5 checksum, make sure the correct map is loaded
    Setup(0, false);
    // remove all the current thinkers (could be done more elegantly by not spawning them
    // in the first place, but... well, at least the Actors are not spawned.)
    Thinker *th, *next;
    for (th = thinkercap.next; th != &thinkercap; th = next)
    {
        next = th->next;
        delete th;
    }
    InitThinkers();
    // the running scripts went with the thinkers; the loaded ones claim theirs again
    for (acs_script_iter_t i = ACS_scripts.begin(); i != ACS_scripts.end(); i++)
        i->second.instance = NULL;

    a << starttic << maptic;
    a << kills << items << secrets;

    line_t *li;
    side_t *si;
    byte diff = 0, diff2 = 0;

    // load changes in geometry
    while (1)
    {
        a << temp;
        if (temp == MARK_END)
            break;
        i = temp; // sector number

        a << diff;
        if (diff & SD_DIFF2)
            a << diff2;
        else
            diff2 = 0;

        char picname[8];

        if (diff & SD_FLOORHT)
            a << sectors[i].floorheight;
        if (diff & SD_CEILHT)
            a << sectors[i].ceilingheight;
        if (diff & SD_FLOORPIC)
        {
            a.Read((byte *)picname, 8);
            sectors[i].floorpic = materials.Get8char(picname, TEX_floor);
        }
        if (diff & SD_CEILPIC)
        {
            a.Read((byte *)picname, 8);
            sectors[i].ceilingpic = materials.Get8char(picname, TEX_floor);
        }
        if (diff & SD_LIGHT)
            a << sectors[i].lightlevel;
        if (diff & SD_SPECIAL)
            a << sectors[i].special;
        if (diff & SD_TAG)
            a << sectors[i].tag;

        if (diff2 & SD_FXOFFS)
            a << sectors[i].floor_xoffs;
        if (diff2 & SD_FYOFFS)
            a << sectors[i].floor_yoffs;
        if (diff2 & SD_CXOFFS)
            a << sectors[i].ceiling_xoffs;
        if (diff2 & SD_CYOFFS)
            a << sectors[i].ceiling_yoffs;

        if (diff2 & SD_STAIRLOCK)
            a << sectors[i].stairlock;
        else
            sectors[i].stairlock = 0;
        if (diff2 & SD_NEXTSEC)
            a << sectors[i].nextsec;
        else
            sectors[i].nextsec = -1;
        if (diff2 & SD_PREVSEC)
            a << sectors[i].prevsec;
        else
            sectors[i].prevsec = -1;

        if (diff2 & SD_SEQTYPE)
            a << sectors[i].seqType;
    }

    while (1)
    {
        a << temp; // line number
        if (temp == MARK_END)
            break;
        li = &lines[temp];

        a << diff;

        if (diff & LD_DIFF2)
            a << diff2;
        else
            diff2 = 0;
        if (diff & LD_FLAG)
            a << li->flags;
        if (diff & LD_SPECIAL)
            a << li->special;
        if (diff & LD_ARGS)
            for (i = 0; i < 5; i++)
                a << li->args[i];

        si = li->sideptr[0];
        if (diff & LD_S1TEXOFF)
            a << si->textureoffset;

        if (diff & LD_S1TOPTEX)
            a << si->toptexture;
        if (diff & LD_S1BOTTEX)
            a << si->bottomtexture;
        if (diff & LD_S1MIDTEX)
            a << si->midtexture;

        si = li->sideptr[1];
        if (diff2 & LD_S2TEXOFF)
            a << si->textureoffset;

        if (diff2 & LD_S2TOPTEX)
            a << si->toptexture;
        if (diff2 & LD_S2BOTTEX)
            a << si->bottomtexture;
        if (diff2 & LD_S2MIDTEX)
            a << si->midtexture;
    }

    //----------------------------------------------
    if (!a.Marker(MARK_POLYOBJ))
        return -2;

    for (i = 0; i < NumPolyobjs; i++)
    {
        a << n;
        if (n != polyobjs[i].id)
            I_Error("Invalid polyobj tag!\n");

        angle_t ang = 0;
        a << ang;
        // "turning" one that never turned would move its walls by a hair, and a player against
        // them would end up elsewhere than on the machines that did not load
        if (ang)
            polyobjs[i].Rotate(ang & ~angle_t(1));
        fixed_t x, y;
        a << x << y;
        polyobjs[i].Move(x - polyobjs[i].origin.x, y - polyobjs[i].origin.y);
    }

    //----------------------------------------------
    // scripts
    if (!a.Marker(MARK_SCRIPT))
        return -3;

    for (acs_script_iter_t i = ACS_scripts.begin(); i != ACS_scripts.end(); i++)
    {
        acs_script_t &s = i->second;
        a << (int &)s.state;
        // a << n; ACSInfo[i].state = acs_state_t(n);
        a << s.wait_data;
    }

    a.Read((byte *)ACS_map_vars, sizeof(ACS_map_vars));

    // FS: restore levelscript
    FS_levelscript->Unserialize(a);

    // restore runningscripts
    // remove all runningscripts first: levelscript may have started them
    FS_ClearRunningScripts();

    a << n;
    for (i = 0; i < n; i++)
    {
        // create a new runningscript
        runningscript_t *rs = new runningscript_t();

        int scriptnum = 0;
        a << scriptnum;

        // levelscript?
        if (scriptnum == -1)
            rs->script = FS_levelscript;
        else
            rs->script = FS_levelscript->children[scriptnum];

        a << n; // read out offset from save
        rs->savepoint = rs->script->data + n;
        a << n;
        rs->wait_type = fs_wait_e(n);
        a << rs->wait_data;
        rs->trigger = (Actor *)Thinker::Unserialize(a);

        // read out the variables now (fun!)
        // start with basic script slots/labels

        for (i = 0; i < VARIABLESLOTS; i++)
            rs->variables[i] = rs->script->variables[i];

        // get number of variables
        a << n;
        for (i = 0; i < n; i++)
        {
            svariable_t *sv = (svariable_t *)Z_Malloc(sizeof(svariable_t), PU_LEVEL, 0);
            sv->Unserialize(a);

            // link in the new variable
            int hashkey = script_t::variable_hash(sv->name);
            sv->next = rs->variables[hashkey];
            rs->variables[hashkey] = sv;
        }

        // hook into chain
        FS_AddRunningScript(rs);
    }

    // TODO Unarchive the script camera

    //----------------------------------------------
    // Thinkers
    if (!a.Marker(MARK_THINK))
        return -4;

    a << n;
    for (i = 0; i < n; i++)
    {
        Thinker *th = Thinker::Unserialize(a);
        AddThinker(th);
        // 1x P_UnArchiveThinkers: P_AddThinker classifies each live monster again
        if (Actor *ac = th->Inherits<Actor>())
            ClassUpdate(ac);
    }

    if (!a.Marker(MARK_MISC))
        return -5;
    //----------------------------------------------
    // respawnqueue
    a << n;
    for (i = 0; i < n; i++)
    {
        a << temp;
        itemrespawnqueue.push_back(&mapthings[temp]);
        a << temp;
        itemrespawntime.push_back(temp);
    }

    //----------------------------------------------
    // the rest
    TID_map.clear();
    a << n;
    for (i = 0; i < n; i++)
    {
        Actor *p = NULL;
        a << stemp << temp;
        if (a.GetPtr((int &)temp, (void *&)p))
            TID_map.insert(pair<const short, Actor *>(stemp, p));
        else
            I_Error("Crap in TIDmap!\n");
    }

    if (game.mode == gm_heretic)
        ArchiveHereticAmbient(a);
    if (game.mode == gm_hexen && effects)
        effects->Archive(a);

    return 0;
}

int Episode::Serialize(LArchive &a)
{
    int n;
    a << name << namepic << maplump;
    a << entrypoint << active;
    a << (n = minfo ? minfo->mapnumber : 0);
    return 0;
}

int Episode::Unserialize(LArchive &a)
{
    int n = 0;
    a << name << namepic << maplump;
    a << entrypoint << active;
    a << n;
    minfo = game.FindMapInfo(n);
    return 0;
}

int MapCluster::Serialize(LArchive &a)
{
    a << number;
    a << clustername;
    a << hub << keepstuff;

    a << time << partime;
    a << entertext << exittext << finalepic << finalemusic << episode;

    int n;
    a << (n = maps.size());
    for (int i = 0; i < n; i++)
        a << maps[i]->mapnumber;
    return 0;
}

int MapCluster::Unserialize(LArchive &a)
{
    a << number;
    a << clustername;
    a << hub << keepstuff;

    a << time << partime;
    a << entertext << exittext << finalepic << finalemusic << episode;

    int n = 0, temp = 0;
    a << n;
    for (int i = 0; i < n; i++)
    {
        a << temp;
        maps.push_back(game.FindMapInfo(temp));
    }
    return 0;
}

int MapInfo::Serialize(LArchive &a)
{
    int temp;
    a << (temp = state);
    a << found;

    a << lumpname << nicename;
    a << cluster << mapnumber << hub;

    a << version << author << description;
    a << namepic;

    // only save those items that cannot be found in the MapInfo separator lump for sure!
    // note that MAPINFO is not read when loading a game!
    a << partime << gravity;
    // TODO thing number mappings?
    a << musiclump;
    // the warp* numbers are not used and hence need not be stored
    a << nextlevel << secretlevel;
    byte flags = lightning | noinfighting << 1 | nointermission << 2 | own_flags << 3;
    a << doublesky << flags;

    a << sky1 << sky1sp << sky2 << sky2sp;
    a << cdtrack << fadetablelump;
    a << BossDeathKey;

    a << interpic << intermusic;

    // what is left of the map from the last visit in this hub
    int length = hubsave.size();
    a << length;
    if (length)
        a.Write(hubsave.data(), length);

    if (state == MAP_SAVED)
        a << (temp = 2);
    else if (me)
    {
        a << (temp = 1);
        me->Serialize(a);
    }
    else
        a << (temp = 0);

    // deferred scripts
    a << (temp = ACS_deferred.size());
    for (int i = 0; i < temp; i++)
        a.Write((byte *)&ACS_deferred[i], sizeof(acs_deferred_t));

    return 0;
}

int MapInfo::Unserialize(LArchive &a)
{
    int temp = 0;
    a << temp;
    state = mapstate_e(temp);
    a << found;

    a << lumpname << nicename;
    a << cluster << mapnumber << hub;

    a << version << author << description;
    a << namepic;

    // only save those items that cannot be found in the MapInfo separator lump for sure!
    // note that MAPINFO is not read when loading a game!
    a << partime << gravity;
    a << musiclump;

    a << nextlevel << secretlevel;
    byte flags = 0; // older saved games have only the first
    a << doublesky << flags;
    lightning = flags & 1;
    noinfighting = flags & 2;
    nointermission = flags & 4;
    own_flags = flags & 8;

    a << sky1 << sky1sp << sky2 << sky2sp;
    a << cdtrack << fadetablelump;
    a << BossDeathKey;

    a << interpic << intermusic;

    int length = 0;
    a << length;
    if (length < 0 || length > 0x4000000) // the server sends this to joining players
    {
        I_Error("Map archive corrupted!\n");
        return -1;
    }
    hubsave.resize(length);
    if (length)
        a.Read(hubsave.data(), length);

    a << temp; // 2: not running, HubLoad brings it back when somebody goes there
    if (temp == 1)
    {
        me = new Map(this);
        if (me->Unserialize(a))
        {
            I_Error("Map archive corrupted!\n");
            return -1;
        }
        a.active_map = NULL; // this map is done
    }
    else
        me = NULL;

    a << temp;
    for (int i = 0; i < temp; i++)
    {
        acs_deferred_t d;
        a.Read((byte *)&d, sizeof(acs_deferred_t));
        ACS_deferred.push_back(d);
    }

    return 0;
}

//==============================================
//  Player serialization
//==============================================

int PlayerInfo::Serialize(LArchive &a)
{
    int n;
    a << number << team << name;
    a << client_hash;

    a << (n = playerstate);
    a << spectator;
    a << bot;

    a << requestmap << entrypoint;

    // cmd can be ignored

    // scoring
    a << (n = Frags.size());
    map<int, int>::iterator t;
    for (t = Frags.begin(); t != Frags.end(); t++)
    {
        int m = t->first;
        int n = t->second;
        a << m << n;
    }
    a << score << kills << items << secrets << time;

    options.Serialize(a);

    // current feedback is lost

    // players are serialized after maps, so pawn may already be stored
    Thinker::Serialize(pawn, a);
    Thinker::Serialize(pov, a);
    Thinker::Serialize(hubsavepawn, a);

    // TEST, save current map number
    a << (n = mp ? mp->info->mapnumber : 0);

    return 0;
}

int PlayerInfo::Unserialize(LArchive &a)
{
    int i, n = 0;
    a << number << team << name;
    a << client_hash; // so we can recognize the clients after loading

    a << n;
    playerstate = playerstate_t(n);
    a << spectator;
    a << bot;

    a << requestmap << entrypoint;

    a << n;
    for (i = 0; i < n; i++)
    {
        int t1 = 0, t2 = 0;
        a << t1 << t2;
        Frags.insert(pair<int, int>(t1, t2));
    }
    a << score << kills << items << secrets << time;

    options.Unserialize(a);
    // the side is not saved by itself: it is the team
    options.side = game.teams.size() == sides::NUM_SIDES ? team : int(sides::EITHER);

    pawn = static_cast<PlayerPawn *>(Thinker::Unserialize(a));
    pov = static_cast<Actor *>(Thinker::Unserialize(a));
    hubsavepawn = static_cast<PlayerPawn *>(Thinker::Unserialize(a));

    // TEST, get current map and link PI to it
    a << n;
    mp = n ? game.FindMapInfo(n)->me : NULL;
    if (mp)
    {
        mp->players.push_back(this);
    }

    if (pawn)
    {
        if (mp != pawn->mp)
            I_Error("LoadGame: corrupted PlayerInfo\n");

        pawn->player = this;
        pawn->info = pawn_aid[PawnTypeOrDefault(options.ptype)];
    }

    return 0;
}

int PlayerOptions::Serialize(LArchive &a)
{
    a << ptype << color << skin;

    a << autoaim << originalweaponswitch;
    for (int i = 0; i < NUMWEAPONS; i++)
        a << weaponpref[i];

    a << messagefilter;
    return 0;
}

int PlayerOptions::Unserialize(LArchive &a)
{
    a << ptype << color << skin;

    a << autoaim << originalweaponswitch;
    for (int i = 0; i < NUMWEAPONS; i++)
        a << weaponpref[i];

    a << messagefilter;
    return 0;
}

//==============================================
//  Game serialization
//==============================================

int TeamInfo::Serialize(LArchive &a)
{
    a << name << color << score << resources;
    return 0;
}

int TeamInfo::Unserialize(LArchive &a)
{
    a << name << color << score << resources;
    return 0;
}

//==============================================
//  Exact simulation state
//==============================================
//
// A netgame client that joins by savegame must go on exactly as the machines that never stopped
// (docs/NETPLAY.md).  The rest of the archive restores a playable game, which is not the same:
// it recomputes floor heights, links actors in another order and leaves out many counters.

/// A pointer to a thinker (or NULL).
template <class T> static void Ptr(LArchive &a, T *&p)
{
    if (a.IsStoring())
        Thinker::Serialize(p, a);
    else
        p = static_cast<T *>(Thinker::Unserialize(a));
}

/// A post of domination or a goal of assault.
static void PostExact(LArchive &a, dom::Post &p)
{
    a << p.pos.x << p.pos.y << p.pos.z << p.owner << p.taker << p.work << p.pay;
    Ptr(a, p.mo);
    for (DActor *&l : p.lamp)
        Ptr(a, l);
}

/// The match of assault on a map.
static void AssaultExact(LArchive &a, Map &m)
{
    assault::Match &s = m.match;
    auto start = [&a](assault::Start &t) { a << t.x << t.y << t.height << t.angle; };
    int goals = s.goals.size(), back = s.back.size();
    a << goals << back;
    s.goals.resize(goals);
    s.defend.resize(goals);
    for (dom::Post &p : s.goals)
        PostExact(a, p);
    for (assault::Start &t : s.defend)
        start(t);
    start(s.begin);
    a << s.gate << s.phase << s.round << s.next << s.clock << s.used << s.result;
    for (assault::Done &d : s.done)
    {
        a << d.goals;
        for (int &t : d.at)
            a << t;
    }
    std::vector<std::pair<int, int>> waits(s.back.begin(), s.back.end());
    waits.resize(back);
    for (auto &w : waits)
        a << w.first << w.second;
    s.back = std::map<int, int>(waits.begin(), waits.end());
    for (auto &i : game.Players)
        a << i.second->captures << i.second->returns;
}

/// A list of actors, in order.
static void ActorList(LArchive &a, std::vector<Actor *> &v)
{
    int n = v.size();
    a << n;
    v.resize(n);
    for (int i = 0; i < n; i++)
        Ptr(a, v[i]);
}

static void ActorExact(Actor *t, LArchive &a)
{
    a << t->pos << t->vel << t->floorz << t->ceilingz << t->dropoffz;
    a << t->health << t->radius << t->height << t->flags << t->flags2 << t->flags3 << t->eflags;
    a << t->tipcount << t->is_drowning << t->bot_holds << t->thrust_damage;
    a << t->xy_blocked_by_thing << t->xy_lowfriction;
    a << t->h_onmobj << t->heretic_corpse_passmobj;
    a << t->owner_removed << t->stale_owner_pos << t->stale_owner_height;
    a << t->stale_target << t->stale_target_pos << t->stale_target_height;
    Ptr(a, t->owner);
    Ptr(a, t->target);
    Ptr(a, t->tracer);
    Ptr(a, t->lastenemy);

    if (DActor *d = t->Inherits<DActor>())
    {
        a << d->tics << d->movecount << d->threshold << d->lastlook << d->exploded << d->revived;
        a << d->nodescript << d->nodewait << d->missile_damage;
        Ptr(a, d->nextnode);
        Ptr(a, d->targetnode);
    }
    if (PlayerPawn *p = t->Inherits<PlayerPawn>())
    {
        a << p->jump_tics << p->die_damage << p->die_health << p->scream_tics << p->lava_hit;
        a << p->player_thought << p->skullpop_tics << p->reborn_tic;
        a << p->burn_phase << p->burn_tics << p->burn_reborn;
        a << p->bob_momx << p->bob_momy << p->bob;
        Ptr(a, p->skull);
    }
}

void Map::SerializeExact(LArchive &a)
{
    const bool storing = a.IsStoring();

    // every actor in the thinker list
    std::vector<Actor *> actors;
    if (storing)
        for (Thinker *th = thinkercap.next; th != &thinkercap; th = th->next)
            if (th->Inherits<Actor>())
                actors.push_back(static_cast<Actor *>(th));
    ActorList(a, actors);
    for (size_t i = 0; i < actors.size(); i++)
        ActorExact(actors[i], a);

    // The sector and blockmap lists.  Collisions and searches walk them, so their order shows.
    std::vector<Actor *> v;
    for (int i = 0; i < numsectors; i++)
    {
        v.clear();
        if (storing)
            for (Actor *t = sectors[i].thinglist; t; t = t->snext)
                v.push_back(t);
        ActorList(a, v);
        if (!storing)
        {
            sectors[i].thinglist = v.empty() ? NULL : v[0];
            for (size_t k = 0; k < v.size(); k++)
            {
                v[k]->sprev = k ? v[k - 1] : NULL;
                v[k]->snext = k + 1 < v.size() ? v[k + 1] : NULL;
            }
        }
        a << sectors[i].soundtraversed;
        Ptr(a, sectors[i].soundtarget);
    }
    for (int i = 0; i < blockmap->Cells(); i++)
    {
        v.clear();
        if (storing)
            for (Actor *t = blockmap->CellHead(i); t; t = t->bnext)
                v.push_back(t);
        ActorList(a, v);
        if (!storing)
        {
            blockmap->CellHead(i) = v.empty() ? NULL : v[0];
            for (size_t k = 0; k < v.size(); k++)
            {
                v[k]->bprev = k ? v[k - 1] : NULL;
                v[k]->bnext = k + 1 < v.size() ? v[k + 1] : NULL;
            }
        }
    }

    // Which sectors each actor touches, and in which order both ways (moving floors walk these)
    for (size_t i = 0; i < actors.size(); i++)
    {
        Actor *t = actors[i];
        std::vector<int> secs;
        if (storing)
            for (msecnode_t *m = t->touching_sectorlist; m; m = m->m_tnext)
                secs.push_back(m->m_sector - sectors);
        int n = secs.size();
        a << n;
        secs.resize(n);
        for (int k = 0; k < n; k++)
            a << secs[k];
        if (!storing)
        {
            msecnode_t::DeleteSectorlist(t->touching_sectorlist);
            t->touching_sectorlist = NULL;
            for (int k = n - 1; k >= 0; k--) // nodes are added at the head
                t->touching_sectorlist =
                    msecnode_t::AddToSectorlist(&sectors[secs[k]], t, t->touching_sectorlist);
        }
    }
    for (int i = 0; i < numsectors; i++)
    {
        v.clear();
        if (storing)
            for (msecnode_t *m = sectors[i].touching_thinglist; m; m = m->m_snext)
                v.push_back(m->m_thing);
        ActorList(a, v);
        if (!storing)
        {
            msecnode_t *head = NULL, *last = NULL;
            for (size_t k = 0; k < v.size(); k++)
            {
                msecnode_t *m = v[k]->touching_sectorlist;
                while (m && m->m_sector != &sectors[i])
                    m = m->m_tnext;
                if (!m)
                    I_Error("LoadGame: corrupted touching list\n");
                m->m_sprev = last;
                m->m_snext = NULL;
                (last ? last->m_snext : head) = m;
                last = m;
            }
            sectors[i].touching_thinglist = head;
        }
    }

    // MBF class lists: the monster target search walks them in order
    for (int c = 0; c < CL_COUNT; c++)
    {
        v.assign(classlist[c].begin(), classlist[c].end());
        if (!storing)
            v.clear();
        ActorList(a, v);
        if (!storing)
        {
            while (!classlist[c].empty())
                ClassRemove(classlist[c].front());
            for (size_t k = 0; k < v.size(); k++)
            {
                ClassRemove(v[k]);
                classlist[c].push_back(v[k]);
                v[k]->cclass = c;
                v[k]->citer = --classlist[c].end();
            }
        }
    }

    // players, in the order they think
    for (int q = 0; q < 2; q++)
    {
        std::vector<int> nums;
        if (storing)
        {
            if (q == 0)
                for (size_t k = 0; k < players.size(); k++)
                    nums.push_back(players[k]->number);
            else
                for (size_t k = 0; k < respawnqueue.size(); k++)
                    nums.push_back(respawnqueue[k] ? respawnqueue[k]->number : -1);
        }
        int n = nums.size();
        a << n;
        nums.resize(n);
        for (int k = 0; k < n; k++)
            a << nums[k];
        if (!storing)
        {
            if (q == 0)
                players.clear();
            else
                respawnqueue.clear();
            for (int k = 0; k < n; k++)
            {
                PlayerInfo *p = nums[k] < 0 ? NULL : game.FindPlayer(nums[k]);
                if (p)
                    p->mp = this;
                if (q == 0 && p)
                    players.push_back(p);
                else if (q == 1)
                    respawnqueue.push_back(p);
            }
        }
    }

    v.assign(bodyqueue.begin(), bodyqueue.end());
    ActorList(a, v);
    if (!storing)
        bodyqueue.assign(v.begin(), v.end());

    // how many posts there are for domination hides above the dogs, so that older savegames have none
    int dogs = extra_dog_count | int(posts.size()) << 16 | (match.On() ? 1 << 24 : 0);
    a << come_here << come_here_pnum << teleport_delay << dogs << extra_dog_respawn;
    extra_dog_count = dogs & 0xffff;
    posts.resize(dogs >> 16 & 0xff);
    for (dom::Post &p : posts)
        PostExact(a, p);
    if (!posts.empty())
        for (auto &i : game.Players)
            a << i.second->captures;
    if (dogs >> 24 & 1)
        AssaultExact(a, *this);
    a << braintargeton;
    for (int k = 0; k < 4; k++)
    {
        // the anchor may be the list head itself
        bool head = storing && player_think_anchor[k] == &thinkercap;
        a << head;
        Thinker *t = head ? NULL : player_think_anchor[k];
        Ptr(a, t);
        if (!storing)
            player_think_anchor[k] = head ? &thinkercap : t;
        a << player_start_order[k];
        Ptr(a, player_pulled[k]);

        int spot = storing && dm_spot[k] ? int(dm_spot[k] - mapthings) : -1;
        a << spot;
        if (!storing)
            dm_spot[k] = spot < 0 ? NULL : &mapthings[spot];
    }

    // a map without flags has nothing here, as in older savegames
    if (flagspots[sides::BLUE] && flagspots[sides::RED])
    {
        bool on = !flags.empty();
        a << on;
        flags.resize(on ? sides::NUM_SIDES : 0);
        for (ctf::Flag &f : flags)
        {
            a << f.state << f.carrier << f.tics << f.dropper << f.may_drop;
            Ptr(a, f.mo);
        }
        for (auto &i : game.Players)
            if (on)
                a << i.second->captures << i.second->returns;
    }
}

/// The parts of a player that PlayerInfo::Serialize leaves out and the game logic reads.
static void PlayerExact(PlayerInfo *p, LArchive &a)
{
    a << p->viewz << p->viewheight << p->deltaviewheight;
    a << p->damagecount << p->bonuscount << p->itemuse << p->invTics << p->invSlot << p->invPos;
}

/// A map of the game, by number (0: none).
static void MapRef(GameInfo &g, LArchive &a, MapInfo *&m)
{
    int n = a.IsStoring() && m ? m->mapnumber : 0;
    a << n;
    if (!a.IsStoring())
        m = n ? g.FindMapInfo(n) : NULL;
}

/// Every map in memory and every player.
static void SerializeExactState(GameInfo &g, LArchive &a)
{
    // where a player who joins is put, and what the last exit still has to do
    MapRef(g, a, g.initial_map);
    a << g.initial_ep;
    MapRef(g, a, g.exit_map);
    a << g.exit_secret << g.umi_exit_pending << g.umi_skip_cluster_finale;

    uint32_t lo = 0, hi = 0;
    if (a.IsStoring())
        P_GetFloatState(lo, hi);
    a << lo << hi;
    if (!a.IsStoring())
        P_SetFloatState(lo, hi);

    for (GameInfo::mapinfo_iter_t m = g.mapinfo.begin(); m != g.mapinfo.end(); ++m)
        if (m->second->me)
        {
            if (!a.IsStoring())
                m->second->me->SyncActorsAfterLoad();
            m->second->me->SerializeExact(a);
        }
    for (GameInfo::player_iter_t p = g.Players.begin(); p != g.Players.end(); ++p)
        PlayerExact(p->second, a);
}

// takes a snapshot of the entire game state and stores it in the archive
int GameInfo::Serialize(LArchive &a)
{
    int i, n;

    // treat all enums as ints
    a << demoversion;
    a << (n = mode);
    a << (n = state);
    a << (n = skill);

    // flags
    a << netgame << multiplayer << modified << paused << inventory;

    a << maxteams;
    a << maxplayers;

    a.Marker(MARK_GROUP);

    // mapinfo (and maps)
    a << (n = mapinfo.size());
    mapinfo_iter_t k;
    for (k = mapinfo.begin(); k != mapinfo.end(); k++)
        k->second->Serialize(a);

    a.Marker(MARK_GROUP);

    // clustermap
    a << (n = clustermap.size());
    cluster_iter_t l;
    for (l = clustermap.begin(); l != clustermap.end(); l++)
        l->second->Serialize(a);

    a << currentcluster->number;

    a.Marker(MARK_GROUP);

    // episodes
    a << (n = episodes.size());
    for (i = 0; i < n; i++)
        episodes[i]->Serialize(a);

    a.Marker(MARK_GROUP);

    // teams
    a << (n = teams.size());
    for (i = 0; i < n; i++)
        teams[i]->Serialize(a);

    a.Marker(MARK_GROUP);

    // players
    a << (n = Players.size());
    player_iter_t j;
    for (j = Players.begin(); j != Players.end(); j++)
        j->second->Serialize(a);

    a.Marker(MARK_GROUP);

    // global script data
    a.Write((byte *)ACS_world_vars, sizeof(ACS_world_vars));
    // TODO FS hub_script, global_script...

    a.Marker(MARK_GROUP);
    {
        // client stuff
        int temp = NUM_LOCALPLAYERS;
        a << temp;
        for (i = 0; i < temp; i++)
            a << (n = LocalPlayers[i].info ? LocalPlayers[i].info->number : -1);

        // TODO how to save net info???
    }

    a.Marker(MARK_GROUP);
    {
        a << (n = P_GetRandIndex());
        if (game.mode == gm_hexen)
            R_ArchiveAnimations(a);

        const char *temp = S.GetMusic();
        string mus;
        if (temp)
            mus = temp;
        else
            mus = "";
        a << mus;
    }

    a.Marker(MARK_GROUP);
    SerializeExactState(*this, a);

    // CV_SaveNetVars((char**)&save_p);
    // CV_LoadNetVars((char**)&save_p);

    // TODO
    // client info and other net stuff (player authentication?)
    // consvars
    // check if required resource files are to be found / can be downloaded

    return 0;
}

int GameInfo::Unserialize(LArchive &a)
{
    int i, n = 0;
    VoodooDoll::loaded_trigger = 0;
    // treat all enums as ints
    a << demoversion;
    a << n;
    mode = gamemode_t(n);
    a << n;
    state = gamestate_t(n);
    a << n;
    skill = skill_t(n);

    // flags
    a << netgame << multiplayer << modified << paused << inventory;

    a << maxteams;
    a << maxplayers;

    if (!a.Marker(MARK_GROUP))
        return -1;

    // mapinfo (and maps)
    a << n;
    for (i = 0; i < n; i++)
    {
        MapInfo *m = new MapInfo;
        if (m->Unserialize(a))
            return -2;
        mapinfo[m->mapnumber] = m;
    }

    if (!a.Marker(MARK_GROUP))
        return -1;

    // clustermap
    a << n;
    for (i = 0; i < n; i++)
    {
        MapCluster *c = new MapCluster;
        if (c->Unserialize(a))
            return -3;
        clustermap[c->number] = c;
    }

    a << n;
    currentcluster = clustermap[n];

    if (!a.Marker(MARK_GROUP))
        return -1;

    // episodes
    a << n;
    episodes.resize(n);
    for (i = 0; i < n; i++)
    {
        episodes[i] = new Episode;
        if (episodes[i]->Unserialize(a))
            return -666;
    }

    // the UMAPINFO data is not saved, it comes from the loaded files
    UMI_LoadAll();

    if (!a.Marker(MARK_GROUP))
        return -1;

    // teams
    a << n;
    teams.resize(n);
    for (i = 0; i < n; i++)
    {
        teams[i] = new TeamInfo;
        if (teams[i]->Unserialize(a))
            return -4;
    }

    if (!a.Marker(MARK_GROUP))
        return -1;

    // players
    a << n;
    for (i = 0; i < n; i++)
    {
        PlayerInfo *p = new PlayerInfo;
        if (p->Unserialize(a))
            return -5;
        Players[p->number] = p;
    }
    spechit_player = VoodooDoll::loaded_trigger ? FindPlayer(VoodooDoll::loaded_trigger) : NULL;

    if (!a.Marker(MARK_GROUP))
        return -1;

    // global script data
    a.Read((byte *)ACS_world_vars, sizeof(ACS_world_vars));

    if (!a.Marker(MARK_GROUP))
        return -1;

    // client stuff
    a << n;
    for (i = 0; i < n; i++)
    {
        int num = 0;
        a << num;
        if (num == -1)
            LocalPlayers[i].info = NULL;
        else
            LocalPlayers[i].info = FindPlayer(num);
    }

    if (!a.Marker(MARK_GROUP))
        return -1;
    // misc shit

    a << n;
    P_SetRandIndex(n);
    if (game.mode == gm_hexen)
        R_ArchiveAnimations(a);

    string mus;
    a << mus;
    S.StartMusic(mus.c_str(), true);

    if (!a.Marker(MARK_GROUP))
        return -1;
    SerializeExactState(*this, a);

    return 0;
}

void GameInfo::LoadGame(int slot)
{
    CONS_Printf("Loading a game...\n");
    char savename[255];
    byte *savebuffer;

    snprintf(savename, sizeof(savename), "%s%d.sav", savegamename, slot);

    int length = FIL_ReadFile(savename, &savebuffer);
    if (!length)
    {
        CONS_Message("Couldn't open save file %s\n", savename);
        return;
    }

    LArchive a;
    if (!a.Open(savebuffer, length))
        return;

    Z_Free(savebuffer); // the compressed buffer is no longer needed

    // A demo that is still playing holds the buffer and the cvars it overwrote, and its
    // ticcmds would drive the loaded game: end it first (1x Command_Load_f: D_DisableDemo).
    if (demoplayback)
        StopDemo();

    Downgrade(LEGACY_VERSION); // reset the game version
    SV_Reset();
    ReadResourceLumps();

    // dearchive all the modifications
    if (Unserialize(a))
    {
        CONS_Printf("\aSavegame file corrupted!\n\n");
        SV_Reset();
        return;
    }

    SetState(GS_LEVEL);

    if (netgame)
        net->SV_Open(true); // let the remote players in

    paused = false;

    // view the local human players by default
    for (int i = 0; i < NUM_LOCALHUMANS; i++)
        if (LocalPlayers[i].info)
            ViewPlayers.push_back(LocalPlayers[i].info);

    // Preserve remote player slots so clients can rejoin
    if (netgame)
    {
        for (player_iter_t i = Players.begin(); i != Players.end(); i++)
        {
            PlayerInfo *p = i->second;
            if (p && !p->connection && p->playerstate != PST_REMOVE)
            {
                // Still in the game, waiting for the client to reconnect. 2x has no
                // PST_LIVE: PST_INMAP keeps the slot (PST_REMOVE would delete it,
                // PST_NEEDMAP would spawn them with no connection).
                p->playerstate = PST_INMAP;
                CONS_Message("Player %d waiting to rejoin\n", p->number);
            }
        }
    }
    if (ViewPlayers.size())
        hud.ST_Start();
    // done
    /*
    if (setsizeneeded)
      R_ExecuteSetViewSize();

    R_FillBackScreen();  // draw the pattern into the back screen
    */
    con.Toggle(true);
    CONS_Printf("...done.\n");
}

bool GameInfo::SV_MakeSavegame(std::vector<unsigned char> &out)
{
    LArchive a;
    a.Create("netgame");
    Serialize(a);
    byte *buffer = NULL;
    unsigned length = a.Compress(&buffer, 1);
    if (!buffer || !length)
        return false;
    out.assign(buffer, buffer + length);
    Z_Free(buffer);
    return true;
}

bool GameInfo::CL_LoadSavegame(const unsigned char *data, size_t length)
{
    if (!data || !length)
        return false;

    // LArchive::Open wants a Z_Malloc'ed buffer it can read from
    byte *buf = (byte *)Z_Malloc(length, PU_STATIC, NULL);
    memcpy(buf, data, length);
    LArchive a;
    bool ok = a.Open(buf, length);
    Z_Free(buf);
    if (!ok)
        return false;

    // Like LoadGame, but we stay a client: SV_Reset() would drop the connection and make
    // this machine a server.
    Downgrade(LEGACY_VERSION);
    ClearPlayers();
    Clear_mapinfo_clustermap();
    SV_ResetScripting();
    SetState(GS_NULL);
    ReadResourceLumps();

    if (Unserialize(a))
    {
        CONS_Printf("\aSavegame from the server is corrupted!\n");
        ClearPlayers();
        Clear_mapinfo_clustermap();
        SetState(GS_NULL);
        return false;
    }

    // the archive holds the server's idea of these
    server = false;
    netgame = true;
    multiplayer = true;

    // our own players are the ones the server made for us when we connected
    for (int i = 0; i < NUM_LOCALPLAYERS; i++)
        LocalPlayers[i].info = NULL;
    for (std::list<LocalPlayerInfo *>::iterator it = LConnection::joining_players.begin();
         it != LConnection::joining_players.end(); ++it)
        (*it)->info = FindPlayer((*it)->pnumber);

    SetState(GS_LEVEL);

    ViewPlayers.clear();
    for (int i = 0; i < NUM_LOCALHUMANS; i++)
        if (LocalPlayers[i].info)
            ViewPlayers.push_back(LocalPlayers[i].info);
    if (ViewPlayers.size())
        hud.ST_Start();

    G_ReleaseKeys();
    con.ClearHUD();
    automap.Close();
    CONS_Message("Joined the running game.\n");
    return true;
}

void GameInfo::SaveGame(int savegameslot, const char *description)
{
    CONS_Printf("Saving the game...\n");

    LArchive a;
    a.Create(description); // create a new save archive
    Serialize(a);          // store the game state into it

    byte *buffer;
    unsigned length = a.Compress(&buffer, 1); // take out the compressed data

    char filename[256];
    snprintf(filename, sizeof(filename), "%s%d.sav", savegamename, savegameslot);

    CONS_Printf("Savegame: %d bytes\n", length);
    FIL_WriteFile(filename, buffer, length);
    SaveInfo_Saved(savegameslot);

    Z_Free(buffer);

    CONS_Printf("...done.\n");
    // R_FillBackScreen();  // draw the pattern into the back screen
}

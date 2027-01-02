// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: g_map.cpp 536 2009-06-29 06:46:13Z smite-meister $
//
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
/// \brief Map class implementation

#include "am_map.h"
#include "bossdeath.h"
#include "chex.h"
#include "g_map.h"
#include "r_presentation.h"
#include "p_enemy.h"
#include "compat.h"
#include "dehacked.h"
#include "g_actor.h"
#include "g_blockmap.h"
#include "g_decorate.h"
#include "g_game.h"
#include "g_mapinfo.h"
#include "g_umapinfo.h"
#include "g_pawn.h"
#include "b_bot.h"
#include "safe/bytes.h"
#include "g_player.h"

#include "command.h"
#include "cvars.h"

#include "b_nav.h"
#include "b_path.h"

#include "p_effects.h"
#include "p_hacks.h"
#include "voodoo.h"
#include "p_maputl.h"
#include "p_polyobj.h"
#include "p_spec.h"

#include "r_splats.h"

#include "hud.h"
#include "match_screens.h"
#include "m_random.h"
#include "wi_stuff.h"

#include "t_acs.h"

#include "s_sound.h"
#include "sounds.h"
#include "tables.h"
#include "z_zone.h"

const fixed_t FLOATRANDZ = fixed_t::FMAX - 1;

#define PLAYERSPAWN_HALF_DELAY 10 // 0.5 * min. tics to wait between player spawns

// can handle also -32768 properly
static inline unsigned short Abs(short x)
{
    return (x < 0) ? -x : x;
}

// Map class constructor
Map::Map(MapInfo *i)
{
    info = i;
    lumpname = i->lumpname;
    hexen_format = false;

    vertexes = NULL;
    lines = NULL;
    sides = NULL;
    sectors = NULL;
    subsectors = NULL;
    nodes = NULL;
    segs = NULL;
    polyobjs = NULL;
    linebuffer = NULL;
    glvertexes = NULL;
    glvis = NULL;

    blockmap = NULL;
    rejectmatrix = NULL;

    fadetable = NULL;
    skytexture = NULL;
    skybox_pov = NULL;

    FS_levelscript = NULL;
    FS_levelscript_pending = false;
    FS_runningscripts = NULL;

    ACS_base = NULL;

    mapthings = NULL;
    force_pointercheck = false;

    ActiveAmbientSeq = NULL;

    braintargeton = 0;

    effects = NULL;
    botnodes = NULL;
};

// destructor
Map::~Map()
{
    automap.Forget(this);

    // The next map may be running before the bots think again (the second round of assault).
    for (int i = 0; i < NUM_LOCALPLAYERS; i++)
        if (safe::item(LocalPlayers, NUM_LOCALPLAYERS, i)->ai && safe::item(LocalPlayers, NUM_LOCALPLAYERS, i)->ai->In(this))
            safe::item(LocalPlayers, NUM_LOCALPLAYERS, i)->ai->ForgetMap();

    // actors that outlive the map (player pawns) must not keep iterators into the lists
    for (int c = 0; c < CL_COUNT; c++)
        for (Actor *a : classlist[c])
            a->cclass = -1;

    if (vertexes) // geometry loaded
    {
        Z_Free(vertexes);
        Z_Free(lines);
        Z_Free(sides);
        Z_Free(sectors);
        Z_Free(subsectors);
        Z_Free(nodes);
        Z_Free(segs);
        if (polyobjs)
        {
            for (int i = 0; i < NumPolyobjs; i++)
            {
                if (polyobjs[i].segs)
                    Z_Free(polyobjs[i].segs);

                if (polyobjs[i].base_points)
                    Z_Free(polyobjs[i].base_points);

                if (polyobjs[i].current_points)
                    Z_Free(polyobjs[i].current_points);
            }

            Z_Free(polyobjs);
        }
        Z_Free(linebuffer);

        // Remove GL nodes if they exist.  When the nodes were built here (and not read from the
        // WAD) the renderer's vertexes ARE glvertexes (p_setup.cpp), already freed above.
        if (glvertexes && glvertexes != vertexes)
            Z_Free(glvertexes);
        if (glvis)
            Z_Free(glvis);

        delete blockmap;
        Z_Free(rejectmatrix);

        FS_ClearScripts();

        if (ACS_base)
            Z_Free(ACS_base);

        Z_Free(mapthings);
    }

    if (effects)
        delete effects;

    if (botnodes)
        delete botnodes;
    delete botnav;

    Thinker *t, *next;
    for (t = thinkercap.next; t != &thinkercap; t = next)
    {
        next = t->next;
        delete t;
    }

    int n = DeletionList.size();
    for (int i = 0; i < n; i++)
        delete DeletionList[i];
    for (size_t i = 0; i < HeldList.size(); i++)
        delete HeldList[i];

    // TODO sound sequences?

    // clear the splats from deleted map
    R_ClearLevelSplats(); // TODO: move into renderer's UnsetMap() teardown path
    // 3D sounds must be stopped when their sources are deleted...
    S.Stop3DSounds(); // TODO not correct, since several maps may run simultaneously.
}

//===================================================
//             GAME SPAWN FUNCTIONS
//===================================================

/// Prepares the actors of a map loaded from a savegame for a client, which runs no physics:
/// they are linked afresh into the blockmap and sectors,
/// floorz, dropoffz and ceilingz come from the geometry as in SpawnActor (the archive leaves them
/// at 0), and the authoritative position/velocity apos/avel that ClientThink copies into pos/vel
/// every tick are set from the loaded ones (otherwise every actor is moved to the origin).
void Map::SyncActorsAfterLoad()
{
    // Link the actors afresh.  Unserialize links each actor as it is read; a server's physics
    // unlink and link them again on the first tick, which hides any mistake, but a client has
    // none, and a circular blockmap chain made the first trace through it run out of memory.
    int broken = 0;
    for (Thinker *th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->Inherits<Actor>())
        {
            Actor *a = static_cast<Actor *>(th);
            if (a->bnext == a || a->snext == a)
                broken++;
        }
    if (broken)
        CONS_Printf("Savegame: %d actors had circular links, relinking all\n", broken);

    // pass 1: empty the lists the actors are in
    for (Thinker *th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->Inherits<Actor>())
        {
            Actor *a = static_cast<Actor *>(th);
            if (!a->subsector)
                continue;
            blockmap->Replace(a->pos.x, a->pos.y, NULL);
            a->subsector->sector->thinglist = NULL;
            a->bprev = a->bnext = a->sprev = a->snext = NULL;
        }

    // pass 2: link them, then the heights and authoritative state
    for (Thinker *th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->Inherits<Actor>())
        {
            Actor *a = static_cast<Actor *>(th);
            if (!a->subsector)
                continue;
            a->SetPosition();
            position_check_t *ccc = a->CheckPosition(a->pos, Actor::PC_LINES);
            a->floorz = ccc->op.bottom;
            a->dropoffz = ccc->op.lowfloor;
            a->ceilingz = ccc->op.top;
            a->apos = a->pos;
            a->avel = a->vel;
        }
}

Actor *Map::SpawnActor(Actor *a, fixed_t spawnheight)
{
    AddThinker(a);    // AddThinker sets Map *mp
    a->SetPosition(); // set subsector and/or block links

    sector_t *s = a->subsector->sector;
    fixed_t nz = a->pos.z;

    // NOTE: We need a proper z coordinate for CheckPosition (due to fake floors!)
    if (nz == ONFLOORZ || nz == FLOATRANDZ)
        a->pos.z = s->FloorAt(a->pos.x, a->pos.y) + spawnheight; // from floor up
    else if (nz == ONCEILINGZ)
        a->pos.z = s->CeilingAt(a->pos.x, a->pos.y) - a->height - spawnheight; // from ceiling down

    Actor *saved_tmthing = P_GetTmThing(); // vanilla P_SpawnMobj leaves the P_CheckPosition globals alone
    position_check_t *ccc =
        a->CheckPosition(a->pos, Actor::PC_LINES); // for missiles owner is not yet set => collides,
                                                   // so we only check geometry
    P_SetTmThing(saved_tmthing);
    a->floorz = ccc->op.bottom;
    a->dropoffz = ccc->op.lowfloor;
    a->ceilingz = ccc->op.top;

    // As in vanilla Doom / legacy_one, a freshly spawned actor uses only its own sector's floor and
    // ceiling: it is not lifted onto (or pushed down by) neighbouring sectors that its bounding box
    // merely touches.  Real movement later recomputes floorz/ceilingz from the full position check.
    if (!s->ffloors)
    {
        a->floorz = s->FloorAt(a->pos.x, a->pos.y);
        a->ceilingz = s->CeilingAt(a->pos.x, a->pos.y);
    }
    else
    {
        // With 3D floors keep the position check result, but never let neighbours raise the floor
        // above (or lower the ceiling below) where the actor was explicitly placed.
        fixed_t own_floor = s->floorheight > a->pos.z ? s->floorheight : a->pos.z;
        if (a->floorz > own_floor)
            a->floorz = own_floor;
        fixed_t own_ceil = s->ceilingheight < a->Top() ? s->ceilingheight : a->Top();
        if (a->ceilingz < own_ceil)
            a->ceilingz = own_ceil;
    }

    if (nz == FLOATRANDZ)
    {
        fixed_t space = a->ceilingz - a->height - a->floorz;
        if (game.mode >= gm_heretic)
        {
            // vanilla Heretic and Hexen: ((space - 40) * P_Random()) >> 8 is computed in 32 bit fixed point
            // and wraps, so a tall room often puts the thing below the floor (it settles on it)
            if (space > 48)
            {
                const int32_t prod = (int32_t)((uint32_t)(space - 40).value() * (uint32_t)P_Random());
                a->pos.z = a->floorz + 40 + fixed_t(prod >> 8, true);
            }
            else
                a->pos.z = a->floorz;
        }
        else
            a->pos.z = (space > 48) ? a->floorz + 40 + (((space - 40) * P_Random()) >> 8) : a->floorz;
    }

    if ((a->flags2 & MF2_FOOTCLIP) && (a->subsector->sector->floortype >= FLOOR_LIQUID) &&
        (a->floorz == a->subsector->sector->FloorAt(a->pos.x, a->pos.y)))
        a->floorclip = FOOTCLIPSIZE;
    else
        a->floorclip = 0;

    // 1x p_tick.c:111: P_AddThinker puts a live monster into its class list
    ClassUpdate(a);
    return a;
}

DActor *Map::SpawnDActor(fixed_t nx, fixed_t ny, fixed_t nz, mobjtype_t t)
{
    return SpawnDActor(nx, ny, nz, aid[t]);
}

// 1x P_UpdateClassThink (p_tick.c:184).  cls: CL_FRIENDS / CL_ENEMIES / -1 (none) / -2 (classify).
// A thing is classified as a live monster (COUNTKILL or a lost soul), friend or enemy by its flag.
void Map::ClassUpdate(Actor *a, int cls)
{
    if (cls == -2)
    {
        cls = -1;
        DActor *d = a->Inherits<DActor>();
        if (d && d->health > 0 && ((d->flags & MF_COUNTKILL) || d->type == MT_SKULL))
            cls = (d->flags3 & MF3_FRIEND) ? CL_FRIENDS : CL_ENEMIES;
    }

    ClassRemove(a);
    if (cls < 0 || (a->eflags & MFE_REMOVE))
        return;

    classlist[cls].push_back(a);
    a->cclass = cls;
    a->citer = --classlist[cls].end();
}

void Map::ClassRemove(Actor *a)
{
    if (a->cclass < 0)
        return;
    classlist[a->cclass].erase(a->citer);
    a->cclass = -1;
}

// 1x P_MoveClassThink (p_tick.c:234): move to the front or back of the list of its side.
// Like 1x this also puts a thing that was in no list (a hurt player) into its side's list.
void Map::ClassMove(Actor *a, bool first)
{
    if (a->eflags & MFE_REMOVE)
        return;

    ClassRemove(a);
    int cls = P_IsFriend(a) ? CL_FRIENDS : CL_ENEMIES;
    std::list<Actor *> &l = classlist[cls];
    a->citer = first ? l.insert(l.begin(), a) : l.insert(l.end(), a);
    a->cclass = cls;
}

/// Spawns and adds a DActor to a Map.
DActor *Map::SpawnDActor(fixed_t nx, fixed_t ny, fixed_t nz, const ActorInfo *ai)
{
    // NOTE: nz may have the values ONFLOORZ, ONCEILINGZ and FLOATRANDZ in addition to real z
    // coords...
    DActor *a = new DActor(nx, ny, nz, ai);
    SpawnActor(a, 0);
    return a;
}

// Called when a player is spawned on the level.
// Most of the player structure stays unchanged
//  between levels.
void Map::SpawnPlayer(PlayerInfo *pi, mapthing_t *mthing)
{
    vec_t<fixed_t> loc(mthing->x, mthing->y, ONFLOORZ);

    PlayerPawn *p;

    game.AssignTeams();

    // the player may have his old pawn from the previous level
    if (!pi->pawn)
    {
        p = new PlayerPawn(loc.x, loc.y, loc.z, pi->options.ptype);
        p->player = pi;
        p->team = pi->team;
        pi->pawn = p;
    }
    else
    {
        p = pi->pawn;
        p->pos = loc;
        p->vel.Set(0, 0, 0);
    }

    SpawnActor(p, mthing->height); // spawn the pawn
    // 1x P_SpawnMobj rolls lastlook for every mobj before version 129. Coop players
    // take that roll in the thing list (Map::Setup). Deathmatch players spawn after
    // the things, so the roll belongs here. From version 129 the first look rolls instead.
    if (game.mode < gm_heretic && game.demoversion < 129 && cv_deathmatch.value)
        P_Random();
    // vanilla P_SpawnPlayer does not telefrag: a player who has no free start is
    // put inside whatever is there ("Too bad", G_DoReborn)
    if (!(demoplayback && game.mode >= gm_heretic) && !(VanillaDoomDemo() && !cv_deathmatch.value))
        p->TeleportMove(p->pos); // teleport to current location to telefrag bothersome obstacles (read:
                                 // other players)

    // Boris stuff
    if (!pi->options.originalweaponswitch)
        p->UseFavoriteWeapon();

    // TODO: apply skin sprite via SetSkin/spritepres_t here at spawn time
    pi->ApplyLook();

    p->yaw = ANG45 * (mthing->angle / 45);
    // The pawn takes its yaw from the player's ticcmd every tic (PlayerPawn::Move), and the view
    // of a player the server does not control builds that from the pawn.  Start both from the
    // spawn angle, as 1x does with localangle, or a remote player would face 0 until it turns.
    // (A bot builds its ticcmd from the pawn each tic and, as in 1x, its last ticcmd is left alone.)
    // pi->bot, not whether this machine runs the bot's AI: every machine has to do the same.
    if (!pi->bot)
    {
        pi->cmd.yaw = (p->yaw >> 16) + pi->demo_spawn_turn;
        pi->demo_spawn_turn = 0;
        pi->cmd.pitch = 0;
    }

    // setup gun psprite
    p->SetupPsprites();

    // give all cards in death match mode
    if (cv_deathmatch.value)
        p->keycards = it_allkeys;

    p->spawnpoint = mthing;
    mthing->mobj = p;
    mthing->tid = static_cast<short>(maptic) + PLAYERSPAWN_HALF_DELAY; // set the timer

    // TODO spawn a teleport fog?
    /*
      unsigned an = ( ANG45 * (mthing->angle/45) ) >> ANGLETOFINESHIFT;
      Actor *fog = SpawnDActor(nx+20*finecosine[an], ny+20*finesine[an], nz, MT_TFOG);
      S_StartSound(fog, sfx_telept); // don't start sound on first frame?
    */

    pi->pov = p;
    pi->viewheight = cv_viewheight.value;
    pi->viewz = p->pos.z + pi->viewheight;
    pi->playerstate = PST_INMAP;
    pi->setMaskBits(PlayerInfo::M_PAWN); // notify network system
}

//
// Returns false if the player p cannot be respawned
// at the given mapthing_t spot
// because something is occupying it
//
bool Map::CheckRespawnSpot(PlayerInfo *p, mapthing_t *mthing)
{
    if (!p || !mthing)
        return false;

    if (mthing->args[0] != p->entrypoint)
        return false;

    // has the spawn spot been used just recently? (less stupid telefrag this way!)
    if (Abs(static_cast<short>(maptic - mthing->tid)) <= PLAYERSPAWN_HALF_DELAY)
        return false;

    fixed_t x = mthing->x;
    fixed_t y = mthing->y;
    subsector_t *ss = GetSubsector(x, y);

    // check for respawn in team-sector
    if (ss->sector->teamstartsec)
        if (cv_teamplay.value)
            if (p->team != ss->sector->teamstartsec)
                return false; // start is meant for another team

    // will it fit there?
    // FIXME! at this point p has no longer a pawn, besides,
    // if the new pawn is larger than the previous, it wouldn't help anyway
    // no size checking right now.
    // if (!p->pawn->TestLocation(x, y)) return false;

    return true;
}

// vanilla G_CheckSpot: the teleport fog 20 units in front of a player start that is about to be used
void Map::RavenSpawnFog(mapthing_t *m)
{
    const unsigned an = (unsigned(ANG45) * unsigned(m->angle / 45)) >> ANGLETOFINESHIFT;
    subsector_t *ss = GetSubsector(fixed_t(m->x), fixed_t(m->y));
    SpawnDActor(fixed_t(m->x) + fixed_t(20) * finecosine[an], fixed_t(m->y) + fixed_t(20) * finesine[an],
                ss->sector->floorheight + fixed_t(game.mode >= gm_heretic ? 32 : 0), MT_TFOG);
}

// vanilla G_CheckSpot's P_CheckPosition: a player-sized mobj, without MF2_PASSMOBJ, probes the spot. The probe is a
// temporary mobj at 'from' (a player's corpse or start); its spawn roll is taken back, vanilla makes no probe.
bool Map::RavenSpotFree(mapthing_t *m, mapthing_t *from)
{
    const byte saved = P_GetRandomIndex();
    DActor *temp = SpawnDActor(fixed_t(from->x), fixed_t(from->y), fixed_t(0), MT_PLAYER);
    P_SetRandomIndex(saved);
    temp->flags2 |= MF2_NOPASSMOBJ; // vanilla G_CheckSpot clears MF2_PASSMOBJ: blocked at any height
    // vanilla A_SkullPop hands the player to the MT_BLOODYSKULL (radius 4, height 4), which is then players[n].mo,
    // the mobj G_CheckSpot probes with (a crushed corpse has radius and height 0)
    if (raven_probe_set)
    {
        temp->radius = raven_probe_radius;
        temp->height = raven_probe_height;
    }
    position_check_t *ccc = temp->CheckPosition(vec_t<fixed_t>(fixed_t(m->x), fixed_t(m->y), temp->pos.z), Actor::PC_MOVE);
    const bool ok = ccc->xy_move_ok;
    temp->Remove();
    return ok;
}

// Heretic and Hexen P_SetupLevel in deathmatch: after the things, every player in the game gets a spot
// (G_DeathMatchSpawnPlayer: a temporary mobj, then up to 20 random starts, a teleport fog and the pawn's
// mobj). The random numbers and the fog are drawn here, in that order; the pawn is made when the player
// comes out of the respawn queue.
void Map::RavenDMSetup()
{
    const int n = dmstarts.size();
    if (n == 0)
        return;
    for (std::map<int, PlayerInfo *>::iterator it = game.Players.begin(); it != game.Players.end(); ++it)
    {
        const int k = it->first - 1;
        if (k < 0 || k > 3)
            continue;
        // vanilla: a temporary player mobj at the player's own start (its P_SpawnMobj roll), which
        // G_CheckSpot checks every candidate with (solid things, such as earlier players, and walls block)
        multimap<int, mapthing_t *>::iterator own = playerstarts.lower_bound(it->first);
        if (own == playerstarts.end() || own->first != it->first)
            continue;
        DActor *temp = SpawnDActor(fixed_t(own->second->x), fixed_t(own->second->y), fixed_t(0), MT_PLAYER);
        mapthing_t *chosen = NULL;
        for (int tries = 0; tries < 20 && !chosen; tries++)
        {
            mapthing_t *m = dmstarts[P_Random() % n];
            position_check_t *ccc =
                temp->CheckPosition(vec_t<fixed_t>(fixed_t(m->x), fixed_t(m->y), temp->pos.z), Actor::PC_MOVE);
            bool free_spot = ccc->xy_move_ok;
            // the earlier players' pawns are not made yet here; they stand on their chosen spots
            for (int j = 0; j < 4; j++)
                if (j != k && dm_spot[j] && dm_spot[j]->x - m->x > -32 && dm_spot[j]->x - m->x < 32 &&
                    dm_spot[j]->y - m->y > -32 && dm_spot[j]->y - m->y < 32)
                    free_spot = false;
            if (free_spot)
            {
                RavenSpawnFog(m);
                chosen = m;
            }
        }
        temp->Remove();
        if (!chosen)
            chosen = own->second;
        P_Random(); // P_SpawnPlayer's mobj
        dm_spot[k] = chosen;
        player_think_anchor[k] = thinkercap.prev;
        player_start_order[k] = 100000 + k;
    }
}

// Spawns a player at one of the random death match spots
// called at level load and each death
bool Map::DeathMatchRespawn(PlayerInfo *p)
{
    // blue and red have their own starts in maps for capture the flag
    const bool own_side = cv_teamplay.value == sides::TEAMPLAY && sides::Real(p->team) && !teamstarts[p->team].empty();
    const vector<mapthing_t *> &starts = own_side ? teamstarts[p->team] : dmstarts;
    int n = starts.size();
    if (n == 0)
        I_Error("No deathmatch start in this map !");

    int i, j;

    if (game.mode >= gm_heretic)
    {
        // a spot chosen when the level was set up (RavenDMSetup)
        const int pk = p->number - 1;
        if (!own_side && !p->pawn && pk >= 0 && pk < 4 && dm_spot[pk])
        {
            mapthing_t *m = dm_spot[pk];
            dm_spot[pk] = NULL;
            SpawnPlayer(p, m);
            return true;
        }
        // vanilla G_DeathMatchSpawnPlayer for a respawn (Heretic and Hexen): up to 20 random starts, each
        // tried with a position check (a teleport fog is spawned at the one that is free), else the
        // player's own start (the player "will probably get stuck")
        for (int tries = 0; tries < 20; tries++)
        {
            mapthing_t *m = starts[P_Random() % n];
            multimap<int, mapthing_t *>::iterator own0 = playerstarts.lower_bound(p->number);
            bool free_spot = (own0 == playerstarts.end() || own0->first != p->number) ? true : RavenSpotFree(m, own0->second);
            if (free_spot)
            {
                RavenSpawnFog(m);
                P_Random(); // P_SpawnPlayer's mobj: its lastlook roll (a pawn is not given one when it is made)
                SpawnPlayer(p, m);
                return true;
            }
        }
        multimap<int, mapthing_t *>::iterator own = playerstarts.lower_bound(p->number);
        if (own != playerstarts.end() && own->first == p->number)
        {
            P_Random(); // P_SpawnPlayer's lastlook roll
            SpawnPlayer(p, own->second);
            return true;
        }
        return false;
    }

    // TODO  create a random n-permutation and use it!
    // cppcheck-suppress zerodivcond -- I_Error does not return
    j = i = P_Random() % n;
    do
    {
        if (CheckRespawnSpot(p, starts[j]) && StartEmpty(starts[j]))
        {
            SpawnPlayer(p, starts[j]);
            return true;
        }
        j++;
        if (j == n)
            j = 0;
    } while (j != i);

    return false;
}

// Voodoo dolls for the extra starts of every player number that has no player in this map
// (voodoo_mode Target), attached to \p p. The last start of a number is the player's own.
void Map::SpawnTargetVoodoos(PlayerInfo *p)
{
    multimap<int, mapthing_t *>::iterator s = playerstarts.begin();
    while (s != playerstarts.end())
    {
        int n = s->first;
        multimap<int, mapthing_t *>::iterator e = playerstarts.upper_bound(n);
        if (n != p->number && !FindPlayer(n))
        {
            multimap<int, mapthing_t *>::iterator last = e;
            --last; // the start the player would spawn at
            for (; s != last; ++s)
            {
                mapthing_t *m = s->second;
                if (!m->mobj && CheckRespawnSpot(p, m))
                    VoodooDoll::Spawn(p, m);
            }
        }
        s = e;
    }
}

// 1x G_Player_SpawnSpot (g_game.c:2268): test_spot_unoccupied, so that nobody is put on top of
// a player or anything else solid, and telefrags or gets stuck.  A demo recorded before 128
// spawns as vanilla did and keeps its old course.
bool Map::StartEmpty(mapthing_t *m)
{
    return game.demoversion < 128 || RavenSpotFree(m, m);
}

bool Map::CoopRespawn(PlayerInfo *p)
{
    int i = p->number;

    if ((game.mode >= gm_heretic || VanillaDoomDemo()) && game.multiplayer && !cv_deathmatch.value && maptic > 3 &&
        i >= 1 && i <= 4)
    {
        // vanilla G_DoReborn in a cooperative netgame: the player's own start, then the other starts in
        // order. A free one gets a teleport fog (G_CheckSpot) and the pawn's mobj roll (P_SpawnPlayer); a
        // player with no free start is put on its own start without a fog.
        // vanilla playerstarts[RebornPosition][n]: only the starts of the entrance the map was entered by count,
        // and of several the last one
        auto start_of = [&](int n)
        {
            mapthing_t *found = NULL;
            auto range = playerstarts.equal_range(n);
            for (auto it = range.first; it != range.second; ++it)
                if (it->second->args[0] == p->entrypoint)
                    found = it->second;
            return found;
        };
        if (mapthing_t *own_m = start_of(i))
        {
            mapthing_t *cand[5] = {own_m, NULL, NULL, NULL, NULL};
            for (int k = 1; k <= 4; k++)
                cand[k] = start_of(k);
            for (int k = 0; k <= 4; k++)
            {
                mapthing_t *m = cand[k];
                if (!m || !RavenSpotFree(m, own_m))
                    continue;
                RavenSpawnFog(m);
                P_Random(); // P_SpawnPlayer's mobj
                SpawnPlayer(p, m);
                return true;
            }
            P_Random();
            SpawnPlayer(p, own_m);
            return true;
        }
    }

    multimap<int, mapthing_t *>::iterator s, t;

    // let's check his own start first
    s = playerstarts.lower_bound(i);
    t = playerstarts.upper_bound(i);
    for (; s != t--;)
    {
        mapthing_t *m = t->second;
        // the pawn is spawned at the last playerstart
        if (CheckRespawnSpot(p, m) && StartEmpty(m))
        {
            SpawnPlayer(p, m);

            // spawn voodoo dolls in all other playerstarts
            // (1x p_mobj.c:247: vanilla Doom has none in deathmatch)
            if (cv_voodoodolls.value && !(voodoo_mode == voodoo::VANILLA && cv_deathmatch.value))
            {
                for (; s != t; s++)
                {
                    m = s->second;
                    // 1x p_mobj.c:3563: only the spots that have no doll yet
                    if (m->mobj && !(m->mobj->eflags & MFE_REMOVE) && m->mobj->Inherits<VoodooDoll>())
                        continue;
                    if (CheckRespawnSpot(p, m))
                        VoodooDoll::Spawn(p, m);
                }

                // 1x p_mobj.c:257: in Target mode the starts of players that are not in the game
                // get dolls too, attached to the first player, who then takes their effects
                if (voodoo_mode == voodoo::TARGET && i == 0)
                    SpawnTargetVoodoos(p);
            }

            return true;
        }
    }

    // try to spawn at one of the other players' spots, then
    s = playerstarts.begin();
    t = playerstarts.end();
    for (; s != t; s++)
    {
        mapthing_t *m = s->second;
        if (CheckRespawnSpot(p, m) && StartEmpty(m))
        {
            SpawnPlayer(p, m);
            return true;
        }
    }

    return CrowdRespawn(p);
}

// tries to respawn the players waiting in respawnqueue
/// vanilla Hexen G_DoReborn in a cooperative netgame: keys, weapons and weapon pieces survive the death,
/// both manas start at 25 and the best weapon is brought up
void Map::RestoreKeptItems(PlayerInfo *p)
{
    std::map<PlayerInfo *, raven_kept_t>::iterator it = raven_kept.find(p);
    if (it == raven_kept.end() || !p->pawn)
        return;

    PlayerPawn *pawn = p->pawn;
    pawn->keycards = it->second.keycards;
    for (int type : it->second.pieces)
        pawn->inventory.push_back(inventory_t(artitype_t(type), 1));
    for (int w : it->second.weapons)
        pawn->weaponowned[w] = true;
    pawn->ammo[am_mana1] = 25;
    pawn->ammo[am_mana2] = 25;
    // vanilla switches only to something better than the class's first weapon, which is already coming up
    if (!it->second.weapons.empty() && it->second.weapons.back() != pawn->readyweapon)
        pawn->pendingweapon = weapontype_t(it->second.weapons.back());
    raven_kept.erase(it);
}

int Map::RespawnPlayers()
{
    // Let's try to empty the respawnqueue!
    // players in respawnqueue may or may not have pawns

    int count = 0;
    PlayerInfo *p;

    bool ok;
    do
    {
        // CONS_Printf("RespawnPlayers: %d, count = %d\n", respawnqueue.size(), count);
        p = respawnqueue.front();
        if (p == NULL)
        {
            // player has been removed while in respawn queue
            respawnqueue.pop_front();
            ok = true;
            continue;
        }

        ok = false;

        // vanilla Heretic G_CheckSpot probes with the player's old mobj and then sets MF2_PASSMOBJ on it
        {
            std::map<PlayerInfo *, PlayerPawn *>::iterator oc = raven_old_corpse.find(p);
            if (oc != raven_old_corpse.end())
            {
                raven_probe_set = true;
                raven_probe_radius = oc->second->skull ? fixed_t(4) : oc->second->radius; // A_SkullPop: players[n].mo is the skull
                raven_probe_height = oc->second->skull ? fixed_t(4) : oc->second->height;
                oc->second->heretic_corpse_passmobj = true;
                raven_old_corpse.erase(oc);
            }
        }

        // spawn at random spot if in death match
        if (match.On() && AssaultRespawn(p))
            ok = true;
        else if (cv_deathmatch.value)
        {
            if (DeathMatchRespawn(p))
                ok = true;
            else
                ok = CoopRespawn(p);
        }
        else
            ok = CoopRespawn(p);

        raven_probe_set = false;
        if (ok)
        {
            RestoreKeptItems(p);
            respawnqueue.pop_front();
            count++;
            // A demo's monsters must see the player after it has moved, which is what
            // 1x does when the player start is the first thing. Pull the pawn to the
            // front only while a demo plays. In a normal game the pawn is spawned
            // after the map things, so a monster's hit thrusts it before its own
            // move and the slide shows up the same tic (1x P_Ticker).
            // Doom before version 129 spawns the player in thing-list order, and not
            // in deathmatch. From version 129, and in deathmatch, 1.48.18 spawns the
            // player after the map things, so the pawn stays where RespawnPlayers put it.
            const bool place_demo_player =
                demoplayback && p->pawn && p->pawn->mp == this && p->pawn->prev && maptic <= 3 &&
                (game.mode >= gm_heretic || (game.demoversion < 129 && !cv_deathmatch.value));
            if (place_demo_player)
            {
                Thinker *t = p->pawn;
                const int an = p->number >= 1 && p->number <= 4 ? p->number - 1 : 0;
                Thinker *a = player_think_anchor[an] ? player_think_anchor[an] : &thinkercap;
                // players whose starts come earlier in the thing list, after the same thinker, sit before this one
                int best = -1;
                for (int k = 0; k < 4; k++)
                    if (k != an && player_pulled[k] && player_think_anchor[k] == player_think_anchor[an] &&
                        player_start_order[k] < player_start_order[an] && player_start_order[k] > best)
                    {
                        best = player_start_order[k];
                        a = player_pulled[k];
                    }
                if (a != t)
                {
                    t->next->prev = t->prev;
                    t->prev->next = t->next;
                    t->next = a->next;
                    t->prev = a;
                    a->next->prev = t;
                    a->next = t;
                    player_pulled[an] = t;
                }
            }
        }
        else
        {
            // check that the requested entrypoint even exists
            multimap<int, mapthing_t *>::iterator s, t;
            s = playerstarts.begin();
            t = playerstarts.end();
            for (; s != t; s++)
            {
                mapthing_t *m = s->second;
                if (m->args[0] == p->entrypoint)
                    break;
            }

            if (s == t)
            {
                CONS_Printf("Nonexistant entrypoint (%d) requested!\n", p->entrypoint);
                p->entrypoint = 0;
            }

            if (p->time++ > 10)
            {
                // this player has already waited for respawn for 10 ticks!
                I_Error("Could not respawn player %d to entrypoint %d\n", p->number, p->entrypoint);
            }
        }
    } while (ok && !respawnqueue.empty());

    return count;
}

// called when a dead player pushes USE
void Map::RebornPlayer(PlayerInfo *p)
{
    // at this point p->playerstate should be PST_INMAP or PST_FINISHEDMAP
    // and p->pawn not NULL

    // first dissociate the corpse
    if (p->pawn)
    {
        if (!game.multiplayer)
            reborn_corpse = p->pawn;
        else if (game.mode == gm_heretic)
            raven_old_corpse[p] = p->pawn;
        else if (game.mode == gm_hexen && !cv_deathmatch.value)
        {
            raven_kept_t &k = raven_kept[p];
            k.keycards = p->pawn->keycards;
            k.weapons.clear();
            k.pieces.clear();
            for (int w = 0; w < NUMWEAPONS; w++)
                if (p->pawn->weaponowned[w])
                    k.weapons.push_back(w);
            for (const inventory_t &item : p->pawn->inventory)
                if (item.type >= arti_fsword1 && item.type <= arti_mstaff3)
                    k.pieces.push_back(item.type);
        }
        p->pawn->reborn_tic = int(maptic);
        p->pawn->player = NULL;
        QueueBody(p->pawn);
        p->pawn = NULL;
    }

    p->pov = NULL;

    if (!game.multiplayer)
    {
        // in single player games, the map is reset after death
        info->state = MapInfo::MAP_RESET;
        RemovePlayer(p);
        p->requestmap = info->mapnumber; // get back here after the reset...
        p->playerstate = PST_NEEDMAP;
    }
    else
    {
        respawnqueue.push_back(p);
        p->time = 0; // respawn delay counter
        p->playerstate = PST_RESPAWN;
    }

    // should we load a saved playerpawn?
    if (info->hub)
        p->LoadPawn();

    p->setMaskBits(PlayerInfo::M_PAWN); // notify network system
}

// Adds a player to a Map. The player is immediately queued for respawn.
// Only called from MapInfo.
void Map::AddPlayer(PlayerInfo *p)
{
    // At this point the player may or may not have a pawn.
    p->mp = this;
    players.push_back(p);

    respawnqueue.push_back(p);
    p->time = 0; // respawn delay counter
    p->playerstate = PST_RESPAWN;
    p->requestmap = 0;

    // TODO if (p->spectator) spawn PST_SPECTATOR

    if (p->pawn)
    {
        p->pawn->eflags &= ~MFE_REMOVE;

        // save the playerpawns as they enter the map
        if (info->hub)
            p->SavePawn();
    }
}

// A player who leaves may still wait to come in, and may be deleted next.
void Map::LeaveRespawnQueue(const PlayerInfo *p)
{
    const int n = respawnqueue.size();
    for (int i = 0; i < n; i++)
        if (respawnqueue[i] == p)
            respawnqueue[i] = NULL;
}

// removes a player from map (but does not remove the pawn!)
// used by server in sp games, and by client
bool Map::RemovePlayer(PlayerInfo *p)
{
    LeaveRespawnQueue(p);

    vector<PlayerInfo *>::iterator i;
    for (i = players.begin(); i != players.end(); i++)
        if (*i == p)
        {
            p->mp = NULL;
            players.erase(i);
            return true;
        }
    return false;
}

// post-tick:
// Check if any players are leaving, handle the pawns properly, remove the players from the map.
int Map::HandlePlayers()
{
    if (info->state == MapInfo::MAP_RESET)
        return 0; // single player, special case

    unsigned fin = 0;
    int r = 0;

    // we iterate the vector in reversed order since we may have to delete some items on the way
    vector<PlayerInfo *>::iterator t;
    for (t = players.end(); t != players.begin();)
    {
        --t; // since t was not equal to begin(), this must be valid

        PlayerInfo *p = *t;

        if (p->playerstate == PST_LEAVINGMAP || p->playerstate == PST_REMOVE)
        {
            // with -debug game, on every machine: two of them that part can be compared
            if (p->playerstate == PST_REMOVE)
            {
                LeaveRespawnQueue(p);
                CONS_Debug(dbg::CAT_GAME, "Player %d left the map at tic %u.\n", p->number, unsigned(maptic));
            }
            r++;
            players.erase(t);
            p->mp = NULL;

            // handle the pawn
            PlayerPawn *w = p->pawn;
            if (w)
                switch (p->playerstate)
                {
                    case PST_LEAVINGMAP:
                        if (w->flags & MF_CORPSE)
                        {
                            // drop the dead pawn
                            w->player = NULL;
                            QueueBody(w);
                            p->pawn = NULL;
                        }
                        else
                        {
                            // save pawn for next level
                            w->Detach();
                        }

                        // intermission?
                        {
                        // Starts an intermission for the player if appropriate.
                        MapInfo *next =
                            game.FindMapInfo(p->requestmap); // do we need an intermission?

                        // The maps of a Hexen hub are one place: the original walks straight through
                        // its portals, and only leaving the hub is the end of something.
                        const bool in_hub = next && game.mode == gm_hexen && info->hub &&
                                            next->cluster == info->cluster && !cv_deathmatch.value;
                        if (in_hub)
                            match::LevelDone(info, next, maptic / TICRATE, kills, secrets);

                        // only use intermissions if mapchanges are synchronous.  Every machine of a
                        // netgame runs the same one, so it cannot be had while others play on.
                        if (next && !in_hub && !info->nointermission && cv_intermission.value &&
                            !(game.multiplayer && cv_exitmode.value == 2))
                        {
                            wi.Start(info, next, maptic, kills, items, secrets); // once
                            game.StartIntermission();
                            p->playerstate = PST_INTERMISSION; // EndIntermission resets this
                        }
                        else
                            p->playerstate = PST_NEEDMAP;
                        }
                        break;

                    case PST_REMOVE:
                        w->Remove();
                        p->pawn = NULL;
                        break;

                    default:
                        // not possible
                        break;
                }
        }
        else if (p->playerstate == PST_FINISHEDMAP)
            fin++;
    }

    if (players.size() != fin)
        return r;

    // TODO handle spectators...

    // all the remaining players are finished, so let's finish the Map.
    info->state = MapInfo::MAP_FINISHED;

    return r;
}

// returns player 'number' if he is in the map, otherwise NULL
PlayerPawn *Map::ComeHerePlayer()
{
    if (!come_here || come_here_pnum < 0)
        return NULL;
    PlayerInfo *p = FindPlayer(come_here_pnum);
    return (p && p->pawn && p->pawn->health > 0) ? p->pawn : NULL;
}

PlayerInfo *Map::FindPlayer(int num)
{
    int i, n = players.size();
    for (i = 0; i < n; i++)
        if (players[i]->number == num)
            return players[i];

    return NULL;
}

void Map::QueueBody(Actor *p)
{
    p->flags2 &= ~MF2_DONTDRAW;
    bodyqueue.push_back(p);

    // flush an old corpse if needed
    while (bodyqueue.size() > cv_bodyqueue_size.value)
    {
        bodyqueue.front()->Remove();
        bodyqueue.pop_front();
    }
}

/// Kills all monsters.
int Map::Massacre()
{
    int count = 0;

    for (Thinker *th = thinkercap.next; th != &thinkercap; th = th->next)
    {
        Actor *a = th->Inherits<Actor>();
        if (!a)
            continue; // Not an actor

        if ((a->flags & MF_MONSTER) && (a->health > 0))
        {
            a->flags2 &= ~(MF2_NONSHOOTABLE + MF2_INVULNERABLE);
            a->flags |= MF_SHOOTABLE;
            a->Damage(NULL, NULL, 10000, dt_always);
            count++;
        }
    }
    return count;
}

// helper function for Map::BossDeath
static const state_t *P_FinalState(const state_t *state)
{
    while (state->tics != -1)
        state = state->nextstate;

    return state;
}

/// Episode and map numbers of a Doom map lump name ("E2M8", "MAP07"); episode is 1 for Doom 2.
static void P_DoomMapNumbers(const string &lump, int &episode, int &map)
{
    episode = 1;
    map = 0;
    if (sscanf(lump.c_str(), "E%dM%d", &episode, &map) == 2)
        return;
    episode = 1;
    if (sscanf(lump.c_str(), "MAP%d", &map) != 1)
        map = 0;
}

void ConvertLineDef(line_t *ld); // p_setup.cpp

/// The thing numbers of UMAPINFO are the mobjtype numbers of 1x. The monsters, which are the only
/// bosses, come first in the enum and have the same order in 2x (the later types are shifted).
static_assert(MT_FATSO == MT_DOOM + 8 && MT_BRUISER == MT_DOOM + 15 && MT_SPIDER == MT_DOOM + 19 &&
                  MT_BABY == MT_DOOM + 20 && MT_CYBORG == MT_DOOM + 21 && MT_KEEN == MT_DOOM + 24,
              "the monsters must keep the order of the UMAPINFO thing list");

static bool UMI_ThingIs(unsigned thing, mobjtype_t type)
{
    return thing < 50 && type == mobjtype_t(MT_DOOM + thing);
}

/// 1x runs the line special of each matching bossaction as a line crossed or used by a player.
static void RunUMAPINFOBossActions(Map *m, DActor *boss, mobjtype_t boss_type,
                                   const std::vector<umi_bossaction_t> &actions)
{
    static line_t fake; // 1x keeps it static too

    for (const umi_bossaction_t &a : actions)
    {
        if (!UMI_ThingIs(a.thing, boss_type))
            continue;
        if (a.special > unsigned(SHRT_MAX) || a.tag > 65535u)
            continue; // 1x skips values that do not fit

        fake = m->lines[0];
        fake.special = a.special;
        ConvertLineDef(&fake);
        fake.tag = a.tag;

        // 1x calls both the use and the cross handler, the line reacts to the one it is made for
        int act = GET_SPAC(fake.flags);
        if (act == SPAC_USE || act == SPAC_PASSUSE || act == SPAC_CROSS || act == SPAC_MCROSS)
            m->ActivateLine(&fake, boss, 0, act, true);
    }
}

extern bool D_OldDoomBossRules(); // d_main.cpp: shareware or registered Doom

/// The Doom games: 1x A_Bosstype_Death (p_enemy.c:5992), decided by the MBF21 boss flags of the
/// monster, the game mode, episode and map. \p keen is set by A_KeenDie.
void Map::DoomBossDeath(const DActor *mo, bool keen)
{
    using namespace bossdeath;

    int episode, map;
    P_DoomMapNumbers(info->lumpname, episode, map);

    Kind kind = OTHER;
    if (keen)
        kind = KEEN;
    else if (mo->type == MT_FATSO)
        kind = FATSO;
    else if (mo->type == MT_BABY)
        kind = BABY;
    else if (mo->type == MT_KEEN)
        kind = KEEN;

    // UMAPINFO bossactions replace the rules of the game (1x p_enemy.c A_Bosstype_Death)
    const umi_map_t *umi = UMI_ForMap(info->lumpname);
    const bool umi_actions = umi && !umi->bossactions.empty();
    if (umi && !umi_actions && (umi->flags & UMA_bossactions_clear))
        return; // the default is blocked by UMAPINFO

    Action act = NONE;
    if (!umi_actions)
    {
        act = Decide(game.mode == gm_doom2, D_OldDoomBossRules(), episode, map, mo->flags3, kind);
        if (act == NONE)
            return;
    }

    int i, n = players.size();

    // make sure there is a player alive for victory
    for (i = 0; i < n; i++)
        if ((players[i]->playerstate == PST_INMAP || players[i]->playerstate == PST_FINISHEDMAP) &&
            players[i]->pawn && !(players[i]->pawn->flags & MF_CORPSE))
            break;

    if (i == n)
        return; // no one left alive, so do not end game

    // scan the remaining thinkers to see if all bosses of this type are dead
    mobjtype_t boss_type = (kind == KEEN) ? MT_KEEN : mo->type;
    for (Thinker *th = thinkercap.next; th != &thinkercap; th = th->next)
    {
        DActor *a = th->Inherits<DActor>();
        if (!a || a == mo || a->type != boss_type)
            continue;

        // a thing becomes MF_CORPSE while still falling down, we want to see the deaths completely
        if (OtherBossStillAlive(a->health, (a->flags & MF_CORPSE) != 0,
                                a->state == P_FinalState(a->info->deathstate)))
            return; // other boss not dead
    }

    if (umi_actions)
    {
        RunUMAPINFOBossActions(this, const_cast<DActor *>(mo), boss_type, umi->bossactions);
        return;
    }

    // victory!
    switch (act)
    {
        case LOWER_FLOOR_666:
            EV_DoFloor(666, NULL, floor_t::LnF, -FLOORSPEED, 0, 0);
            return;
        case RAISE_FLOOR_667:
            EV_DoFloor(667, NULL, floor_t::UpSLT, FLOORSPEED, 0, 0);
            return;
        case OPEN_DOOR_666:
            EV_DoDoor(666, NULL, NULL, vdoor_t::Open, VDOORSPEED, VDOORWAIT);
            return;
        case BLAZE_DOOR_666:
            EV_DoDoor(666, NULL, NULL, vdoor_t::Open | vdoor_t::Blazing, 4 * VDOORSPEED, VDOORWAIT);
            return;
        default:
            break;
    }
    if (cv_allowexitlevel.value) // 1x p_enemy.c:6259
        ExitMap(NULL, 0); // to the next level
}

void Map::BossDeath(const DActor *mo, bool keen)
{
    if (game.mode == gm_doom1 || game.mode == gm_doom2)
    {
        DoomBossDeath(mo, keen);
        return;
    }

    // Heretic and Hexen: the bosses are chosen by the "bossdeath" key of the MAPINFO

    // TODO! This is how it is supposed to work:
    // A map knows what it should do when, say, the last monster of type X dies.

    // It may be doing something to tags 666 or 667, or maybe even exiting the
    // map (but not necessarily the cluster!)
    // But how to code it generally and efficiently?
    // Maybe just copy existing Doom/Doom2/Heretic 666 and 667 tricks and do everything else by FS?

    // Ways to end level:
    // Baron of Hell, Cyberdemon, Spider Mastermind,
    // Mancubus, Arachnotron, Keen, Brain

    int key = info->BossDeathKey;
    if (key == 0)
        return; // no action taken

    int b = 0;

    // cyborgs, spiders and ironliches have two different ways of acting
    switch (mo->type)
    {
        case MT_BRUISER:
            b = 1;
            break;
        case MT_CYBORG:
            b = 2 + 4;
            break;
        case MT_SPIDER:
            b = 8 + 16;
            break;
        case MT_FATSO:
            b = 32;
            break;
        case MT_BABY:
            b = 64;
            break;
        case MT_KEEN:
            b = 128;
            break;
        case MT_BOSSBRAIN:
            b = 256;
            break;
        case MT_HHEAD:
            b = 0x200 + 0x400;
            break;
        case MT_MINOTAUR:
            b = 0x800;
            break;
        case MT_SORCERER2:
            b = 0x1000;
            break;
        default:
            return;
    }

    if ((key & b) == 0)
        // wrong boss type for this level
        return;

    int i, n = players.size();

    // make sure there is a player alive for victory
    for (i = 0; i < n; i++)
        if ((players[i]->playerstate == PST_INMAP || players[i]->playerstate == PST_FINISHEDMAP) &&
            players[i]->pawn && !(players[i]->pawn->flags & MF_CORPSE))
            break;

    if (i == n)
        return; // no one left alive, so do not end game

    const state_t *finalst = P_FinalState(mo->info->deathstate);

    // scan the remaining thinkers to see
    // if all bosses are dead
    for (Thinker *th = thinkercap.next; th != &thinkercap; th = th->next)
    {
        DActor *a = th->Inherits<DActor>();
        if (!a)
            continue;

        if (a != mo &&
            a->type == mo->type
            // && a->health > 0           // the old one (doom original 1.9)
            // && !(a->flags & MF_CORPSE) // the Heretic one
            && a->state != finalst)
        // this is better because a thing becomes MF_CORPSE while still falling down.
        // We want to see the deaths completely.
        {
            // other boss not dead
            return;
        }
    }

    // victory!

    switch (mo->type)
    {
        case MT_BRUISER:
            EV_DoFloor(666, NULL, floor_t::LnF, -FLOORSPEED, 0, 0);
            return;

        case MT_CYBORG:
            if ((key & 2) != 0)
                break;
            else
            {
                // used in ult. Doom, map 6
                EV_DoDoor(
                    666, NULL, NULL, vdoor_t::Open | vdoor_t::Blazing, 4 * VDOORSPEED, VDOORWAIT);
                return;
            }

        case MT_SPIDER:
            if ((key & 8) != 0)
                break;
            else
            {
                // ult. Doom, map 8
                EV_DoFloor(666, NULL, floor_t::LnF, -FLOORSPEED, 0, 0);
                return;
            }

        case MT_FATSO:
            EV_DoFloor(666, NULL, floor_t::LnF, -FLOORSPEED, 0, 0);
            return;

        case MT_BABY:
            EV_DoFloor(667, NULL, floor_t::UpSLT, FLOORSPEED, 0, 0); // correct
            return;

        case MT_KEEN:
            EV_DoDoor(666, NULL, NULL, vdoor_t::Open, VDOORSPEED, VDOORWAIT);
            return;

        case MT_BOSSBRAIN:
            break;

        case MT_HHEAD:
            if ((key & 0x400) == 0)
                goto nomassacre;
        case MT_MINOTAUR:
        case MT_SORCERER2:
            // if (gameepisode > 1)
            // Kill any remaining monsters
            Massacre();
        nomassacre:
            EV_DoFloor(666, NULL, floor_t::LnF, -FLOORSPEED, 0, 0);
            return;

        default:
            // no action taken
            return;
    }

    if (cv_allowexitlevel.value) // 1x p_heretic.c:765
        ExitMap(NULL, 0); // to the next level
}

// The fields of the mapthing are already in host byte order.
Actor *ActorInfo::Spawn(Map *m, mapthing_t *mt, bool initial) const
{
    // don't spawn keycards in deathmatch
    if (cv_deathmatch.value && (flags & MF_NOTDMATCH))
        return NULL;

    // don't spawn any monsters if -nomonsters
    if (cv_nomonsters.value && (flags & MF_MONSTER))
        return NULL;

    // spawn it
    fixed_t nx = mt->x;
    fixed_t ny = mt->y;
    fixed_t nz;

    if (flags & MF_SPAWNCEILING)
        nz = ONCEILINGZ;
    else if (flags & MF_SPAWNFLOAT)
        nz = FLOATRANDZ;
    else
        nz = ONFLOORZ;

    DActor *p = new DActor(nx, ny, nz, this);
    m->SpawnActor(p, mt->height); // set pos.z and floorz, among other things...

    // Seed random starting index for bobbing motion
    if (flags2 & MF2_FLOATBOB)
    {
        p->reactiontime = P_Random(); // randomize phase
        p->special1 =
            (p->pos.z - p->floorz).floor(); // floating height above floor (integer, NOT fixed_t)
    }

    mt->mobj = p;
    p->spawnpoint = mt;
    p->special = mt->special;
    p->args[0] = mt->args[0];
    p->args[1] = mt->args[1];
    p->args[2] = mt->args[2];
    p->args[3] = mt->args[3];
    p->args[4] = mt->args[4];

    // yaw
    if (flags & MF_MONSTER)
        p->yaw = ANG45 * (mt->angle / 45);
    else
        p->yaw = ((mt->angle << 8) / 360) << 24; // full angle resolution

    // do the flags
    if (mt->flags & MTF_AMBUSH)
        p->flags |= MF_AMBUSH;

    // MBF: map thing option 0x80 makes a monster a friend of the player (1x p_mobj.c:4025)
    const bool friendly = !m->hexen_format && (mt->flags & MTF_FRIEND) &&
                          compat::Get().friend_enabled;
    if (friendly)
    {
        p->flags3 |= MF3_FRIEND;
        m->ClassUpdate(p, Map::CL_FRIENDS); // 1x p_mobj.c:4031: transfer the friendliness flag
    }

    // randomize initial tics (Hexen does this before it makes dormant things stand still)
    if (p->tics > 0)
        p->tics = 1 + (P_Random() % p->tics);

    if (m->hexen_format && (mt->flags & MTF_DORMANT))
    {
        p->flags2 |= MF2_DORMANT;
        if (GetMobjType() == MT_ICEGUY)
            p->SetState(S_ICEGUY_DORMANT, true);
        p->tics = -1;
    }

    // the rest could be done within Map
    if (initial)
    {
        // NOTE: To make Hexen maps with TID counting scripts playable, respawned monsters get no
        // TID.
        p->tid = mt->tid;
        if (p->tid)
            m->InsertIntoTIDmap(p, p->tid);

        if ((flags & MF_COUNTKILL) && !friendly)
            m->kills++; // friends are not counted (1x totalkills)
        if (flags & MF_COUNTITEM)
            m->items++;
    }
    else
    {
        // spawn teleport fog (not in Heretic?)
        Actor *fog =
            m->SpawnDActor(nx, ny, p->pos.z + (game >= gm_heretic ? TELEFOGHEIGHT : 0), MT_IFOG);
        S_StartSound(fog, sfx_itemrespawn);
    }

    return p;
}

// 1x helper_MT: the thing that replaces the dogs (BEX [HELPER]), MT_DOGS by default.
int P_HelperType()
{
    return DEH.helper_MT >= 0 ? DEH.helper_MT : int(MT_DOGS);
}

bool P_IsDogType(int type, bool is_friend)
{
    return type == MT_DOGS || (type == P_HelperType() && is_friend && DEH.helper_MT >= 0);
}

// 1x PIT_CrossLine / P_CheckCrossLine (p_map.c:1514, 1741): does a move from (x1,y1) to (x2,y2)
// cross a line that blocks (one-sided, or ML_BLOCKING / ML_BLOCKMONSTERS)? Like 1x it looks at
// every line near the move whose two ends of the move are on different sides.
static fixed_t cl_x1, cl_y1, cl_x2, cl_y2;
static bool PIT_CrossLine(line_t *ld)
{
    if ((ld->flags & ML_TWOSIDED) && !(ld->flags & (ML_BLOCKING | ML_BLOCKMONSTERS)))
        return true;

    fixed_t lx1 = ld->v1->x, lx2 = ld->v2->x, ly1 = ld->v1->y, ly2 = ld->v2->y;
    fixed_t left = lx1 < lx2 ? lx1 : lx2, right = lx1 < lx2 ? lx2 : lx1;
    fixed_t bottom = ly1 < ly2 ? ly1 : ly2, top = ly1 < ly2 ? ly2 : ly1;
    fixed_t mleft = cl_x1 < cl_x2 ? cl_x1 : cl_x2, mright = cl_x1 < cl_x2 ? cl_x2 : cl_x1;
    fixed_t mbottom = cl_y1 < cl_y2 ? cl_y1 : cl_y2, mtop = cl_y1 < cl_y2 ? cl_y2 : cl_y1;
    if (mleft > right || mright < left || mtop < bottom || mbottom > top)
        return true;

    if (P_PointOnLineSide(cl_x1, cl_y1, ld) != P_PointOnLineSide(cl_x2, cl_y2, ld))
        return false; // blocked
    return true;
}

static bool CrossesBlockingLine(Map *mp, fixed_t x1, fixed_t y1, fixed_t x2, fixed_t y2)
{
    cl_x1 = x1;
    cl_y1 = y1;
    cl_x2 = x2;
    cl_y2 = y2;
    fixed_t r = abs(x2 - x1) > abs(y2 - y1) ? abs(x2 - x1) : abs(y2 - y1);
    return !mp->blockmap->IterateLinesRadius((x1 + x2) / 2, (y1 + y2) / 2, r, PIT_CrossLine);
}

// 1x G_Player_SpawnSpot (g_game.c:2268): is anything standing there, and may this team use it?
bool Map::StartUsable(PlayerInfo *p, mapthing_t *spot)
{
    subsector_t *ss = GetSubsector(fixed_t(spot->x), fixed_t(spot->y));
    if (cv_teamplay.value && !match.On() && ss->sector->teamstartsec && p->team != ss->sector->teamstartsec)
        return false;
    return RavenSpotFree(spot, spot);
}

bool Map::SpawnPlayerAt(PlayerInfo *p, const assault::Start &at, bool anyhow)
{
    mapthing_t spot;
    spot.x = at.x;
    spot.y = at.y;
    spot.height = at.height;
    spot.angle = at.angle;
    if (!anyhow && !StartUsable(p, &spot))
        return false;
    SpawnPlayer(p, &spot);
    p->pawn->spawnpoint = NULL; // not one of the map's starts
    return true;
}

// 1x G_CoopSpawnPlayer (g_game.c:2429): a free start, else a free place near the player's own start
// (or the first one), else a deathmatch start, else on top of whoever is at the own start.
bool Map::CrowdRespawn(PlayerInfo *p)
{
    mapthing_t *own = NULL, *first = NULL;
    for (auto it = playerstarts.begin(); it != playerstarts.end(); ++it)
    {
        mapthing_t *m = it->second;
        if (m->args[0] != p->entrypoint)
            continue;
        if (!first)
            first = m;
        if (it->first == p->number)
            own = m;
    }
    mapthing_t *base = own ? own : first;
    if (!base)
        return false;

    // 1x demos from before version 113 have only the free starts, then the own one
    if (!(demoplayback && game.demoversion < 113))
    {
        if (own && StartUsable(p, own))
        {
            SpawnPlayer(p, own);
            return true;
        }
        for (auto it = playerstarts.begin(); it != playerstarts.end(); ++it)
            if (it->second->args[0] == p->entrypoint && StartUsable(p, it->second))
            {
                SpawnPlayer(p, it->second);
                return true;
            }

        // 1x scatter_spawn (g_game.c:1950).  1x keeps a counter from one search to the next; a
        // machine that joins later would not have it, so the pattern starts from the level time
        // and the player number, which all machines share.
        int spind = 1 + 83 * int(maptic + p->number);
        for (int i = 255; i > 0; i--)
        {
            spind += 83;
            assault::Start at;
            at.x = base->x + (((spind & 0x0F) - 8) * 18);
            at.y = base->y + ((((spind >> 4) & 0x0F) - 8) * 18);
            at.height = base->height;
            at.angle = base->angle;
            if (!CrossesBlockingLine(this, base->x, base->y, at.x, at.y) && SpawnPlayerAt(p, at, false))
                return true;
        }

        if (!cv_deathmatch.value)
            for (mapthing_t *m : dmstarts)
                if (StartUsable(p, m))
                {
                    SpawnPlayer(p, m);
                    return true;
                }
    }

    SpawnPlayer(p, base); // probably within someone
    return true;
}

// 1x G_SpawnExtraDog (g_game.c:1989): spawn a friendly helper at a player start that no player
// uses, up to dogs_cnt. A NULL spot means the start does not exist: scatter around the others
// (1x scatter_spawn, g_game.c:1950). Not in deathmatch.
bool Map::SpawnExtraDog(mapthing_t *spot)
{
    static int spind = 1; // 1x: static, so the pattern does not repeat for every spawn

    if (extra_dog_count >= cv_mbf_dogs.value || cv_deathmatch.value)
        return false;

    if (!spot)
    {
        // out of start spots: try near each player start in turn
        for (multimap<int, mapthing_t *>::iterator it = playerstarts.begin(); it != playerstarts.end();
             ++it)
        {
            mapthing_t *base = it->second;
            for (int i = 255; i > 0; i--)
            {
                spind += 83; // scatter the pattern with prime 83
                mapthing_t cand = *base;
                cand.x = base->x + (((spind & 0x0F) - 8) * 18);
                cand.y = base->y + ((((spind >> 4) & 0x0F) - 8) * 18);

                // not allowed to cross any blocking lines, to keep it out of the void
                if (CrossesBlockingLine(this, base->x, base->y, cand.x, cand.y))
                    continue;
                if (SpawnExtraDog(&cand))
                    return true;
            }
        }
        return false;
    }

    mapthing_t mt = *spot; // do not modify the level's map thing
    // 1x: force a friend, and make sure the spot is not excluded by skill/mode flags
    mt.flags |= MTF_FRIEND | 0x07;
    mt.flags &= ~(MTF_MULTIPLAYER | MTF_NOT_IN_DM | MTF_NOT_IN_COOP);
    mt.mobj = NULL;

    // haleyjd 9/22/99: deh, bex substitution
    const ActorInfo *ai = aid[mobjtype_t(P_HelperType())];
    // 1x tests the spot before spawning, so a refused spot draws no random numbers; spawning
    // first does, so put the generator back when the dog is refused
    const byte rnd_before = P_GetRandIndex();
    Actor *dog = ai->Spawn(this, &mt, true);
    if (!dog)
    {
        P_SetRandIndex(rnd_before);
        return false;
    }

    // 1x tests the spot first (test_spot_unoccupied); a spawn that landed inside something solid
    // is refused here and removed again
    position_check_t *ccc = dog->CheckPosition(dog->pos, Actor::PC_MOVE);
    if (!ccc->xy_move_ok)
    {
        dog->Remove();
        P_SetRandIndex(rnd_before);
        return false;
    }

    dog->spawnpoint = NULL; // mt is a temporary
    if (!(dog->flags3 & MF3_FRIEND))
    {
        dog->flags3 |= MF3_FRIEND; // friend_enabled was off: helpers are friends anyway
        ClassUpdate(dog);
        kills--;
    }
    extra_dog_count++;
    return true;
}

// MBF: spawn helper dogs for every player start that no player uses (1x p_setup.c:2640),
// not only the ones with a number above 1.
void Map::SpawnExtraDogs()
{
    if (cv_mbf_dogs.value <= 0 || cv_deathmatch.value || hexen_format)
        return;

    extra_dog_count = 0;
    for (int pn = 1; pn <= 32 && extra_dog_count < cv_mbf_dogs.value; pn++)
    {
        bool taken = (pn == 1); // the first player always joins
        for (size_t k = 0; k < players.size(); k++)
            if (players[k]->number == pn)
                taken = true;
        if (taken)
            continue;

        multimap<int, mapthing_t *>::iterator it = playerstarts.find(pn);
        SpawnExtraDog(it == playerstarts.end() ? NULL : it->second);
    }
}

// 1x spawn_in_sector (p_mobj.c:2198, SPW_random): put a hostage on the floor at a random point
// between two vertices of the sector.  Unlike 1x (which spawns after 10 failed tries anyway, possibly
// inside a wall) a position that is not free spawns nothing.  The vertex blend is computed in 64 bits.
static DActor *SpawnInSector(Map *mp, mobjtype_t type, sector_t *sec)
{
    const unsigned linecount = sec->linecount;
    if (linecount == 0)
        return NULL;

    for (int tries = 10; tries > 0; tries--)
    {
        const line_t *l1 = sec->lines[(P_Random() * linecount) >> 8];
        const line_t *l2 = sec->lines[(P_Random() * linecount) >> 8];
        const int p1 = (P_Random() & 0x7F) + 32;
        const int p2 = 255 - p1;
        const vertex_t *v1 = l1->v1, *v2 = l2->v2;
        const fixed_t x = fixed_t(int(((long long)v1->x.value() * p1 + (long long)v2->x.value() * p2) >> 8), true);
        const fixed_t y = fixed_t(int(((long long)v1->y.value() * p1 + (long long)v2->y.value() * p2) >> 8), true);

        DActor *mo = mp->SpawnDActor(x, y, sec->floorheight, aid[type]);
        if (mo->CheckPosition(mo->pos, Actor::PC_MOVE)->xy_move_ok)
            return mo;
        mo->Remove();
    }
    return NULL;
}

// 1x P_Spawn_add_monsters (p_setup.c:2262) with the hostage table: add_hostage percent of the
// monsters get a hostage in their sector (workers in rooms, other hostages in offices, in turn).
void Map::SpawnHostages()
{
    if (cv_add_hostage.value < 1 || classlist[CL_ENEMIES].empty())
        return;

    static const mobjtype_t table[] = {MT_WORKERM, MT_WORKERF, MT_HOSTAGEA, MT_HOSTAGEB, MT_HOSTAGEV};
    const int ntable = sizeof(table) / sizeof(table[0]);

    unsigned num = (cv_add_hostage.value * (500 + P_Random())) >> 8;
    int index = 0;

    // spawning adds to the friends list only, but work on a copy anyway
    std::vector<Actor *> monsters(classlist[CL_ENEMIES].begin(), classlist[CL_ENEMIES].end());
    for (size_t i = 0; i < monsters.size(); i++)
    {
        DActor *mo = monsters[i]->Inherits<DActor>();
        if (!mo || mo->info->speed < 2) // only mobile monsters
            continue;
        sector_t *sec = mo->subsector->sector;
        if (sec->special || sec->floortype != FLOOR_SOLID || sec->ffloors)
            continue; // not in special sectors, only on solid ground

        SpawnInSector(this, table[index], sec);
        index = (index + 1) % ntable;
        if (--num < 1)
            break;
    }
}

// 1x G_KillDog (g_game.c:2063): in coop a dead helper is replaced after a while, unless the
// monsters respawn anyway.
void Map::ExtraDogKilled(DActor *dog)
{
    if (dog->spawnpoint || !(dog->flags3 & MF3_FRIEND))
        return;
    if (game.multiplayer && !cv_deathmatch.value && !cv_respawnmonsters.value)
    {
        extra_dog_count--;
        if (extra_dog_respawn == 0)
            extra_dog_respawn = 5 * TICRATE; // EXTRA_DOG_RESPAWN_TIME
    }
}

// 1x G_Ticker, g_game.c:1759
void Map::ExtraDogTicker()
{
    if (extra_dog_respawn && --extra_dog_respawn == 0)
    {
        SpawnExtraDog(NULL);
        if (extra_dog_count < cv_mbf_dogs.value)
            extra_dog_respawn = 5 * TICRATE;
    }
}

// try respawning items from the itemrespawnqueue
void Map::RespawnSpecials()
{
    // nothing left to respawn?
    if (itemrespawnqueue.empty())
        return;
    if (match.On() && !cv_itemrespawn.value)
    {
        // only what heals: it lies in rooms of its own, and that is where people go for it
        for (size_t i = 0; i < itemrespawnqueue.size(); i++)
        {
            mapthing_t *t = itemrespawnqueue.at(i);
            const int kind = t ? int(t->ai->GetMobjType()) : 0;
            if ((kind != MT_STIM && kind != MT_MEDI) || maptic - itemrespawntime.at(i) < tic_t(assault::HEALTH) * TICRATE)
                continue;
            itemrespawnqueue.at(i) = NULL;
            t->ai->Spawn(this, t, false);
        }
        return;
    }

    // the first item in the queue is the first to respawn
    if (maptic - itemrespawntime.front() < tic_t(cv_itemrespawntime.value) * TICRATE)
        return;

    mapthing_t *mthing = itemrespawnqueue.front();
    if (mthing != NULL)
        mthing->ai->Spawn(this, mthing, false);

    // pull it from the queue anyway
    itemrespawnqueue.pop_front();
    itemrespawntime.pop_front();
}

// used when we are going from deathmatch 2 to deathmatch 1
// picks out all weapons from itemrespawnqueue and respawns them
void Map::RespawnWeapons()
{
    deque<mapthing_t *>::iterator i = itemrespawnqueue.begin();

    for (; i != itemrespawnqueue.end(); i++)
    {
        mapthing_t *mthing = *i;
        if (!mthing)
            continue;

        switch (mthing->ai->GetMobjType())
        {
            case MT_SHAINSAW:
            case MT_SHOTGUN:
            case MT_SUPERSHOTGUN:
            case MT_CHAINGUN:
            case MT_ROCKETLAUNCH:
            case MT_PLASMAGUN:
            case MT_BFG9000:
            case MT_WGAUNTLETS:
            case MT_WCROSSBOW:
            case MT_WBLASTER:
            case MT_WPHOENIXROD:
            case MT_WSKULLROD:
            case MT_WMACE:
            case MT_FW_AXE:
            case MT_CW_SERPSTAFF:
            case MT_MW_CONE:
            case MT_FW_HAMMER:
            case MT_CW_FLAME:
            case MT_MW_LIGHTNING:
            case MT_FW_SWORD1:
            case MT_FW_SWORD2:
            case MT_FW_SWORD3:
            case MT_CW_HOLY1:
            case MT_CW_HOLY2:
            case MT_CW_HOLY3:
            case MT_MW_STAFF1:
            case MT_MW_STAFF2:
            case MT_MW_STAFF3:
                // it's a weapon, remove it from queue and respawn it!
                *i = NULL; // stays in sync with itemrespawntime...
                mthing->ai->Spawn(this, mthing, false);
                break;

            default:
                // not a weapon, continue search
                break;
        }
    }
}

// Called when a Map exit method is activated, such as:
// exit teleporter, endgame teleporter, E1M8 sectordamage, bossdeath, timelimit
/// The map that an exit leads to. next: 0 normal exit, 100 secret exit, else the map number.
int ResolveExitMap(const MapInfo *info, int next)
{
    if (next == 0)
        next = info->nextlevel; // zero means "normal exit"

    if (next == 100)
        next = info->secretlevel; // 100 means "secret exit"

    // 1x g_game.c:2708: the original Chex Quest ends at E1M5, but not in deathmatch (1x sets
    // lev_next there, and G_DoCompleted overwrites it at once)
    if (D_IsChexQuest() && !D_ModifiedGame() && info->nextmaplump.empty() && info->mapnumber == 15 && !cv_deathmatch.value)
        next = -1;

    if (cv_deathmatch.value && !demoplayback)
    {
        // the levels go round: a pack of them need not say what comes next
        const MapInfo *m = game.FindMapInfo(next);
        if (!m || !m->found || (ctf::On() && !ctf::HasFlags(m)))
            next = ctf::NextLevel(info, ctf::On(), next);
    }
    return next;
}

void Map::ExitMap(Actor *activator, int next, int ep)
{
    // CONS_Printf("ExitMap => %d, %d\n", next, ep);

    if (!cv_exitmode.value || match.On() || !flags.empty() || !posts.empty())
        return; // exit not allowed, or blue against red: the rounds end the level

    // UMAPINFO texts and the end of the game depend on the exit that was used
    game.exit_map = info;
    game.exit_secret = (next == 100);
    game.umi_exit_pending = true;

    next = ResolveExitMap(info, next);

    // HACK...

    PlayerPawn *p;
    PlayerInfo *quitter = (activator && (p = activator->Inherits<PlayerPawn>())) ? p->player : NULL;

    int mode = quitter ? cv_exitmode.value : 1; // timed exit, bossdeath => everyone leaves at once.

    // laitetaan joko m_fin tai p_leavmap, aina reqmap

    switch (mode)
    {
        case 1: // first: all players exit the map when someone activates an exit
        {
            int n = players.size();
            for (int i = 0; i < n; i++)
                players[i]->ExitLevel(next, ep); // save the pawn if needed
        }
        break;

        case 2: // ind: players may exit individually
            // the new maps are launched immediately, the old map keeps running until it is empty.
            quitter->ExitLevel(next, ep);
            break;

        case 3: // last: all players need to reach the exit, others have to wait for the last one
            quitter->playerstate = PST_FINISHEDMAP;
            quitter->requestmap = next;
            quitter->entrypoint = ep;

        default:
            break;
    }
}

void Map::UpdateSpecials()
{
    //  LEVEL TIMER
    if (cv_timelimit.value && maptic > unsigned(cv_timelimit.value) * 60 * TICRATE) // minutes
    {
        // also when there is no exit, as with a frag limit
        const int next = ResolveExitMap(info, 0);
        for (PlayerInfo *p : players)
            p->ExitLevel(next, 0);
    }
}

//==========================================================================
// TID system (Hexen)
//==========================================================================

void Map::InsertIntoTIDmap(Actor *p, int tid)
{
    if (TID_map.size() >= 300)
        I_Error("Map::InsertIntoTIDmap: MAX_TID_COUNT (%d) exceeded.", 300);

    // TODO multiple inserts possible
    TID_map.insert(pair<const short, Actor *>(tid, p));
}

void Map::RemoveFromTIDmap(Actor *p)
{
    if (p->tid == 0)
        return;

    int tid = p->tid;
    p->tid = 0;

    multimap<short, Actor *>::iterator i, j;
    i = TID_map.lower_bound(tid);
    if (i == TID_map.end())
        return; // not found (early out)

    j = TID_map.upper_bound(tid);

    for (; i != j; ++i)
        if (i->second == p)
        {
            TID_map.erase(i);
            return;
        }
    // not found
}

// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id:$
//
// Copyright (C) 2006-2007 by DooM Legacy Team.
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
/// \brief ActorInfo class implementation, ActorInfo dictionary.

#include <set>
#include "g_decorate.h"
#include "compat.h"
#include "ctf.h"
#include "dom.h"
#include "doomdef.h"
#include "dstrings.h"
#include "g_actor.h"
#include "g_game.h"
#include "g_map.h"
#include "info.h"
#include "mnemonics.h" // flags are shared with BEX
#include "p_setup.h"
#include "sounds.h"
#include "w_wad.h"
#include "z_zone.h"
#include <stdarg.h>

#include "command.h"
#include "cvars.h"

ActorInfoDictionary aid;

extern char orig_sprnames[NUMSPRITES][5]; // Four chars plus terminating NUL.
vector<const char *> spritenames;

// Label names for standard state sequences
static const char *StandardLabels[] = {
    "spawn", "see", "melee", "missile", "pain", "death", "xdeath", "crash", "raise"};

ActorInfo::~ActorInfo()
{
    CONS_Debug(dbg::CAT_GAME, "DECORATE: deleting %s\n", classname);
}

// fill fields with default values
ActorInfo::ActorInfo(const string &n, int en)
{
    strncpy(classname, n.c_str(), CLASSNAME_LEN);
    classname[CLASSNAME_LEN] = '\0';

    mobjtype = MT_NONE;

    game = gm_doom2;
    obituary = string("%s got killed by an instance of ") + classname;
    spawn_always = false;

    doomednum = en;
    spawnhealth = 1000;
    reactiontime = 8;
    painchance = 0;
    speed = 0;
    radius = 20;
    height = 16;
    mass = 100;
    damage = 0;

    flags = 0;
    flags2 = 0;
    flags3 = 0;
    meleerange = 0;
    infight_group = projectile_group = splash_group = 0;
    ripsound = 0;
    dropitem = 0;

    seesound = sfx_None;
    attacksound = sfx_None;
    painsound = sfx_None;
    deathsound = sfx_None;
    activesound = sfx_None;

    spawnstate = &states[S_NULL];
    seestate = NULL;
    meleestate = NULL;
    missilestate = NULL;
    painstate = NULL;
    deathstate = NULL;
    xdeathstate = NULL;
    crashstate = NULL;
    raisestate = NULL;

    touchf = NULL;
}

// copy values from mobjinfo_t
ActorInfo::ActorInfo(const mobjinfo_t &m, int gm)
{
    mobjtype = mobjtype_t(&m - mobjinfo);

    if (m.classname)
        strncpy(classname, m.classname, CLASSNAME_LEN);
    else
        sprintf(classname, "class_%d", mobjtype);
    classname[CLASSNAME_LEN] = '\0';

    game = gm;
    obituary = string("%s got killed by an instance of ") + classname;
    spawn_always = false;

    doomednum = m.doomednum;
    spawnhealth = m.spawnhealth;
    reactiontime = m.reactiontime;
    painchance = m.painchance;
    speed = m.speed;
    radius = m.radius;
    height = m.height;
    mass = m.mass;
    damage = m.damage;

    flags = m.flags;
    flags2 = m.flags2;
    flags3 = m.flags3;
    meleerange = m.meleerange;
    infight_group = m.infight_group;
    projectile_group = m.projectile_group;
    splash_group = m.splash_group;
    ripsound = m.ripsound;
    dropitem = m.dropitem;

    seesound = m.seesound;
    attacksound = m.attacksound;
    painsound = m.painsound;
    deathsound = m.deathsound;
    activesound = m.activesound;

    spawnstate = m.spawnstate;
    seestate = m.seestate;
    meleestate = m.meleestate;
    missilestate = m.missilestate;
    painstate = m.painstate;
    deathstate = m.deathstate;
    xdeathstate = m.xdeathstate;
    crashstate = m.crashstate;
    raisestate = m.raisestate;

    touchf = m.touchf;

    // create labels
    for (int i = 0; i < 9; i++)
    {
        if ((&spawnstate)[i]) // HACK, works if struct is packed...
            labels[StandardLabels[i]] = (&spawnstate)[i];
    }
}

void ActorInfo::SetName(const char *n)
{
    strncpy(classname, n, CLASSNAME_LEN);
    classname[CLASSNAME_LEN] = '\0';
}

bool ActorInfo::SetFlag(const char *flagname, bool on)
{
    flag_mnemonic_t *p = BEX_FlagMnemonics;

    for (; p->name; p++)
        if (!strcasecmp(flagname, p->name))
        {
            switch (p->flagword)
            {
                case 1:
                    on ? (flags |= p->flag) : (flags &= ~p->flag);
                    break;

                case 2:
                    on ? (flags2 |= p->flag) : (flags2 &= ~p->flag);
                    break;

                case 3:
                    on ? (flags3 |= p->flag) : (flags3 &= ~p->flag);
                    break;

                default:
                    return false;
            }

            break;
        }

    if (!p->name)
    {
        if (!strcasecmp(flagname, "MONSTER"))
        {
            int f1 = MF_MONSTER | MF_SOLID | MF_SHOOTABLE | MF_COUNTKILL;
            int f2 = MF2_PUSHWALL | MF2_MCROSS;
            on ? (flags |= f1, flags2 |= f2) : (flags &= ~f1, flags2 &= ~f2);
            // CANPASS is handled by the standalone flag block below via MF_NOCLIPTHING
        }
        else if (!strcasecmp(flagname, "PROJECTILE"))
        {
            int f1 = MF_MISSILE | MF_DROPOFF | MF_NOBLOCKMAP | MF_NOGRAVITY;
            int f2 = MF2_NOTELEPORT | MF2_IMPACT | MF2_PCROSS;
            on ? (flags |= f1, flags2 |= f2) : (flags &= ~f1, flags2 &= ~f2);
        }
        else if (!strcasecmp(flagname, "CANPASS"))
        {
            // ZDoom CANPASS: actor can move over/under other actors (Hexen ghost monsters).
            // Implemented via MF_NOCLIPTHING — not blocked by other Actors.
            on ? (flags |= MF_NOCLIPTHING) : (flags &= ~MF_NOCLIPTHING);
        }
        else
            return false;
    }
    return true;
}

state_t *ActorInfo::LabelState(const string &label) const
{
    map<string, state_t *>::const_iterator i = labels.find(label);
    return i == labels.end() ? NULL : i->second;
}

void ActorInfo::SetLabel(const string &label, state_t *st)
{
    labels[label] = st;
    for (int j = 0; j < 9; j++)
        if (label == StandardLabels[j])
            (&spawnstate)[j] = (st == &states[S_NULL] && j > 0) ? NULL : st; // HACK
}

void ActorInfo::Error(const char *format, ...)
{
    va_list p;

    va_start(p, format);
    fprintf(stderr, "DECORATE: ");
    vfprintf(stderr, format, p);
    va_end(p);
}

void ActorInfo::PrintDECORATEclass()
{
    printf("actor %s %d\n{\n", classname, doomednum);
    if (!obituary.empty())
        printf("  obituary \"%s\"\n", obituary.c_str());
    if (!hitobituary.empty())
        printf("  hitobituary \"%s\"\n", hitobituary.c_str());
    if (!modelname.empty())
        printf("  model \"%s\"\n", modelname.c_str());

    printf("  health %d\n", spawnhealth);
    printf("  reactiontime %d\n", reactiontime);
    printf("  painchance %d\n", painchance);
    printf("  speed %g\n", speed);
    printf("  damage %u\n", damage);
    printf("  radius %g\n", radius.Float());
    printf("  height %g\n", height.Float());
    printf("  mass %g\n", mass);

    // TODO flags

    if (seesound != sfx_None)
        printf("  seesound \"%s\"\n", S_GetSoundTag(seesound));
    if (attacksound != sfx_None)
        printf("  attacksound \"%s\"\n", S_GetSoundTag(attacksound));
    if (painsound != sfx_None)
        printf("  painsound \"%s\"\n", S_GetSoundTag(painsound));
    if (deathsound != sfx_None)
        printf("  deathsound \"%s\"\n", S_GetSoundTag(deathsound));
    if (activesound != sfx_None)
        printf("  activesound \"%s\"\n", S_GetSoundTag(activesound));

    // TODO states
    /*
    printf("  states\n  {\n");
    char temp[64];
    if (spawnstate)
      {
        printf("  Spawn:\n");
        printf("    %s %s %d %s\n", spritenames[s->sprite], temp, s->tics,
    BEX_DActorMnemonics[i].name);
      }
    printf("  }\n");
    */
    printf("}\n\n");
}

class SkyboxCameraAI : public ActorInfo
{
  public:
    SkyboxCameraAI(const string &n, int en) : ActorInfo(n, en)
    {
        spawn_always = true;
        flags |= MF_NOGRAVITY | MF_NOSECTOR | MF_NOBLOCKMAP;
        flags2 |= MF2_DONTDRAW;
    }

    virtual Actor *Spawn(Map *m, mapthing_t *mt, bool initial = true)
    {
        Actor *a = ActorInfo::Spawn(m, mt, initial);
        m->skybox_pov = a;
        return a;
    }
};

class TeamStartSecAI : public ActorInfo
{
  public:
    TeamStartSecAI(const string &n, int en) : ActorInfo(n, en)
    {
    }

    virtual Actor *Spawn(Map *m, mapthing_t *mt, bool initial = true)
    {
        subsector_t *ss = m->GetSubsector(mt->x, mt->y);
        if (ss)
            ss->sector->teamstartsec = mt->angle & 0xff; // high byte is free

        return NULL; // not spawned
    }
};

static void DoomPatchEngine()
{
    cv_jumpspeed.Set("6.0");
    cv_fallingdamage.Set("0");

    // hacks: teleport fog, blood, gibs
    mobjinfo[MT_TFOG].spawnstate = &states[S_TFOG];
    mobjinfo[MT_IFOG].spawnstate = &states[S_IFOG];
    strcpy(orig_sprnames[SPR_BLUD], "BLUD");
    states[S_GIBS].sprite = SPR_POL5;

    // linedef conversions
    int lump = fc.GetNumForName("XDOOM");
    linedef_xtable = (xtable_t *)fc.CacheLumpNum(lump, PU_STATIC);
    linedef_xtable_size = fc.LumpLength(lump) / sizeof(xtable_t);
}

static void HereticPatchEngine()
{
    cv_jumpspeed.Set("6.0");
    cv_fallingdamage.Set("0");

    // hacks
    mobjinfo[MT_TFOG].spawnstate = &states[S_HTFOG1];
    mobjinfo[MT_IFOG].spawnstate = &states[S_HTFOG1];
    strcpy(orig_sprnames[SPR_BLUD], "BLOD");
    states[S_GIBS].sprite = SPR_BLOD;

    int lump = fc.GetNumForName("XHERETIC");
    linedef_xtable = (xtable_t *)fc.CacheLumpNum(lump, PU_STATIC);
    linedef_xtable_size = fc.LumpLength(lump) / sizeof(xtable_t);

    // Above, good. Below, bad.
    text[TXT_PD_REDK] = "YOU NEED A GREEN KEY TO OPEN THIS DOOR";

    text[TXT_GOTBLUECARD] = "BLUE KEY";
    text[TXT_GOTYELWCARD] = "YELLOW KEY";
    text[TXT_GOTREDCARD] = "GREEN KEY";
}

static void HexenPatchEngine()
{
    cv_jumpspeed.Set("9.0");
    cv_fallingdamage.Set("23");

    // hacks
    mobjinfo[MT_TFOG].spawnstate = &states[S_XTFOG1];
    mobjinfo[MT_IFOG].spawnstate = &states[S_XTFOG1];
    strcpy(orig_sprnames[SPR_BLUD], "BLOD");
    states[S_GIBS].sprite = SPR_GIBS;
}

/// Convert static game data structures into dynamic ones. DECORATE scripts are processed after the
/// conversion.
void PrepareGameData()
{
    // 1x SetGamemode: Heretic/Hexen run without the Boom and MBF enables.
    compat::SetFamily(game.mode == gm_hexen ? compat::FAMILY_HEXEN
                      : game.mode == gm_heretic ? compat::FAMILY_HERETIC
                                                : compat::FAMILY_DOOM);

    switch (game.mode)
    {
        case gm_hexen:
            HexenPatchEngine();
            break;
        case gm_heretic:
            HereticPatchEngine();
            break;
        default:
            DoomPatchEngine();
    }

    int i;
    ActorInfo *ai;

    ctf::PrepareSprites();
    dom::PrepareSprites();
    // prepare spritename mapping
    spritenames.resize(NUMSPRITES);
    for (i = 0; i < NUMSPRITES; i++)
        spritenames[i] = orig_sprnames[i];

    if (devparm)
    {
        printf("Named DECORATE classes:\n");
        for (i = 0; i < NUMMOBJTYPES; i++)
        {
            if (mobjinfo[i].classname)
                printf(" %s\n", mobjinfo[i].classname);
        }
    }

    // convert mobjinfo table to DECORATE class dictionary
    // TODO: after this mobjinfo should not be used at all! fix

    for (i = MT_LEGACY; i <= MT_LEGACY_S_END; i++)
    {
        ai = new ActorInfo(mobjinfo[i], gm_none);
        aid.Insert(ai);
        aid.InsertDoomEd(ai, true);

        if (i >= MT_LEGACY_S && i <= MT_LEGACY_S_END)
            ai->spawn_always = true;
    }

    for (i = MT_DOOM; i <= MT_DOOM_END; i++)
    {
        ai = new ActorInfo(mobjinfo[i], gm_doom2);
        aid.Insert(ai);
        aid.InsertDoomEd(ai, game.mode <= gm_doom2);
    }

    for (i = MT_HERETIC; i <= MT_HERETIC_END; i++)
    {
        ai = new ActorInfo(mobjinfo[i], gm_heretic);
        aid.Insert(ai);
        aid.InsertDoomEd(ai, game.mode == gm_heretic);
    }

    // vanilla P_SpawnMapThing takes the first mobjtype with a doomednum, so of the Hexen types that share one
    // (9: MT_MISC3 before MT_MINOTAUR, 41: MT_MISC17 before MT_SOUNDWATERFALL) the earlier one is spawned
    std::set<int> hexen_ednums;
    for (i = MT_HEXEN; i <= MT_HEXEN_END; i++)
    {
        ai = new ActorInfo(mobjinfo[i], gm_hexen);
        aid.Insert(ai);
        const bool first = ai->doomednum < 0 || hexen_ednums.insert(ai->doomednum).second;
        aid.InsertDoomEd(ai, game.mode == gm_hexen && first);
    }

    // 1x hostages (ENABLE_HOSTAGE), available in every game
    for (i = MT_WORKERM; i <= MT_HOSTAGEV; i++)
    {
        ai = new ActorInfo(mobjinfo[i], gm_doom2);
        aid.Insert(ai);
        aid.InsertDoomEd(ai, true);
    }

    for (i = MT_BLUEFLAG; i <= MT_REDFLAG; i++)
        aid.Insert(new ActorInfo(mobjinfo[i], gm_none));
    aid.Insert(new ActorInfo(mobjinfo[MT_DOMPOST], gm_none));

    static ActorInfo *NativeAIs[3] = {
        new SkyboxCameraAI("SkyViewpoint", 9080),
        new ActorInfo("SkyPicker", 9081),
        new TeamStartSecAI("TeamStartSec", 5005), // TEST teamstartsec thing
    };

    for (i = 0; i < 3; i++)
    {
        ai = NativeAIs[i];
        aid.Insert(ai);
        aid.InsertDoomEd(ai, true);
    }

    CONS_Debug(dbg::CAT_GAME, "Reading DECORATE definitions...\n");

    int n = fc.Size();
    for (int i = 0; i < n; i++)
    {
        // cumulative reading
        int lump = -1;
        while ((lump = fc.FindNumForNameFile("DECORATE", i, lump + 1)) >= 0)
            Read_DECORATE(lump);
    }
    G_FinishDecorate();

    CONS_Debug(dbg::CAT_GAME, "%d Actor types defined.\n", aid.Size());

    extern void MakePawnAIs();
    MakePawnAIs();
}

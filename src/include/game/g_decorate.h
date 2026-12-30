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
/// \brief ActorInfo class definition.

#ifndef g_decorate_h
#define g_decorate_h

#include "dictionary.h"
#include "info.h"
#include <map>
#include <string>

using namespace std;

/// \brief Actor type definition. Each instant defines a DECORATE class.
/// \ingroup g_thing
/*!
  Stores static data that is shared between all Actor instances of the same type.

  The only reason we still have mobjinfo_t is the mobjinfo table, which is converted into
  a pair of std::maps at program start. Later it could (along with the state table) be replaced
  using DECORATE files, but it is a huge effort and I have better things to do.
 */
class ActorInfo
{
    enum
    {
        CLASSNAME_LEN = 63
    };

  protected:
    char classname[CLASSNAME_LEN + 1]; ///< NUL-terminated name of the DECORATE class, identical to
                                       ///< the ZDoom equivalents if possible.
    mobjtype_t mobjtype; ///< Old mobjtype_t number, TODO maybe remove it eventually and use only
                         ///< classname.

  public:
    int game;        ///< To which game does it belong? Uses the gamemode_t enum.
    string obituary; ///< Obituary message for players killed by "instances" of this DECORATE class.
    string hitobituary; ///< Same, but for melee attacks.
    string modelname;   ///< Name of MD3 model to be used to represent this class.
    string skinname;    ///< Name of skin to use (either sprite skin or model skin).
    bool spawn_always;  ///< Do not care about mapthing "when-to-spawn" flags.

  public:
    // Actor part of mobjinfo_t members. ActorInfo must be semantically equivalent to mobjinfo_t so
    // it can replace it.
    int doomednum;    ///< Editor number for this thing type or -1 if none.
    int spawnhealth;  ///< Initial health.
    int reactiontime; ///< How soon (in tics) will the thing do something again.
    fixed_t radius;   ///< Thing radius.
    fixed_t height;   ///< Thing height.
    float mass;       ///< Just take a guess.
    Uint32 flags;     ///< mobjflag_t flags.
    Uint32 flags2;    ///< mobjflag2_t flags.
    Uint32 flags3;    ///< mobjflag3_t flags (MBF21/Hexen).
    float meleerange; ///< MBF21 melee range in map units, 0 = default.
    Uint8 infight_group;    ///< MBF21 infighting group (compat::IG_*).
    Uint8 projectile_group; ///< MBF21 projectile group (compat::PG_*).
    Uint8 splash_group;     ///< MBF21 splash group (compat::SG_*).
    Sint32 ripsound;        ///< MBF21 rip sound (sfx id).
    Sint32 dropitem;        ///< DEHEXTRA dropped item: 0 = built-in, -1 = none, else mobjtype+1.

    // DActor part of mobjinfo_t members.
    int painchance; ///< Probability of going into painstate when hurt.
    float speed;    ///< Max. movement speed.
    Uint32 damage;  ///< Low 16 bits: damage for missiles, high 16 bits: see damage_t.

    int seesound;    ///< Played when thing sees an enemy.
    int attacksound; ///< Played when attacking.
    int painsound;   ///< Played when hurt.
    int deathsound;  ///< Played when thing dies.
    int activesound; ///< Occasionally played when active.

    state_t *spawnstate;   ///< Initial state.
    state_t *seestate;     ///< Used when thing sees an enemy. Active.
    state_t *meleestate;   ///< Used when thing executes a melee attack.
    state_t *missilestate; ///< Same, but for missile attacks.
    state_t *painstate;    ///< Used when thing is hurt.
    state_t *deathstate;   ///< Used when thing is killed.
    state_t *xdeathstate;  ///< Used when thing is killed in a messy way, e.g. exploded.
    state_t *crashstate;   ///< Used when a flying thing has died and crashed on the ground.
    state_t *raisestate;   ///< Used when thing is being raised from dead.

    touchfunc_t touchf; ///< If MF_TOUCHFUNC is set, this function is to be called when touching
                        ///< another Actor.

    // what only DECORATE can give
    enum
    {
        NUM_SOUNDS = 5
    };
    std::string soundnames[NUM_SOUNDS];     ///< see, attack, pain, death, active: looked up when the
    bool soundname_set[NUM_SOUNDS] = {};    ///< sound list has been read (G_DecorateSounds)
    std::string pickupmessage;              ///< instead of the usual one of the item
    std::string damagetype;                 ///< ZDoom's name for the damage of this missile
    std::map<std::string, float> damagefactor; ///< how much of such damage gets through
    bool donthurtshooter = false;           ///< its explosion spares the one who fired it
    float normalspeed = 0, fastspeed = -1;  ///< fastspeed: with fast monsters, -1 = the same

  protected:
    std::map<std::string, state_t *> labels; ///< first states, by the name in small letters

  public:
    /// constructors
    ActorInfo(const string &n, int en = -1);
    /// Convert mobjinfo_t into an ActorInfo
    ActorInfo(const mobjinfo_t &m, int game);

    /// destructor
    virtual ~ActorInfo();

    /// Creates an Actor of the type described by this ActorInfo instance.
    virtual class Actor *Spawn(class Map *m, struct mapthing_t *mt, bool initial = true) const;

    /// Sets the DECORATE class name.
    void SetName(const char *n);
    /// Returns the DECORATE class name.
    inline const char *GetName() const
    {
        return classname;
    }

    /// Sets the mobjtype.
    inline void SetMobjType(mobjtype_t t)
    {
        mobjtype = t;
    }
    /// Returns the mobjtype number.
    inline mobjtype_t GetMobjType() const
    {
        return mobjtype;
    }

    /// Sets or resets one or more Actor flags depending on the mnemonic 'flag'.
    /// Returns false if there is no such flag.
    bool SetFlag(const char *flag, bool on);

    /// The first state of a label, NULL if there is no such label.
    state_t *LabelState(const std::string &label) const;
    /// Sets the first state of a label. The standard ones are also set in spawnstate etc.
    void SetLabel(const std::string &label, state_t *st);

    /// Prints the DECORATE definition for this class to stdout.
    void PrintDECORATEclass();

    /// Utility for printing error messages during DECORATE parsing.
    static void Error(const char *format, ...);
};

/// \brief Stores all known DActor type definitions.
/// \ingroup g_thing
/*!
  The stored ActorInfo records are stored in three maps according to three different keys:
  - DECORATE class name (primary mapping)
  - mobjtype_t number
  - DoomEd number (not every class has one)
 */
class ActorInfoDictionary : public HashDictionary<ActorInfo>
{
  protected:
    typedef HashDictionary<ActorInfo> parent;

    typedef map<mobjtype_t, ActorInfo *> mt_map_t;
    typedef mt_map_t::iterator mt_iter_t;
    mt_map_t mt_map;

    typedef map<int, ActorInfo *> doomed_map_t;
    typedef doomed_map_t::iterator doomed_iter_t;
    doomed_map_t doomed_map;

  public:
    /// The safe way of inserting stuff into the dictionary.
    /// The main point is that 'classname' is stored within the ActorInfo structure itself.
    inline bool Insert(ActorInfo *p)
    {
        if (parent::Insert(p))
        {
            // do not replace possible original in mt_map (should not make any difference)
            mt_map.insert(mt_map_t::value_type(p->GetMobjType(), p));
            return true;
        }
        else
            return false;
    }

    /// Lets p be the one that is found by its mobjtype.
    inline void Replace(ActorInfo *p)
    {
        mt_map[p->GetMobjType()] = p;
    }

    /// Returns the first unused mobjtype_t number.
    inline mobjtype_t GetFreeMT() const
    {
        // Map is ordered according to key.
        return static_cast<mobjtype_t>(mt_map.rbegin()->first + 1);
    }

    /// Find the ActorInfo corresponding to mobjtype mt.
    ActorInfo *operator[](mobjtype_t mt)
    {
        mt_iter_t t = mt_map.find(mt);
        return (t == mt_map.end()) ? NULL : t->second;
    }

    /// Inserts p into DoomEd map, possibly replacing original.
    inline bool InsertDoomEd(ActorInfo *p, bool replace)
    {
        if (p->doomednum >= 0)
        {
            if (replace)
                doomed_map.erase(p->doomednum);

            return doomed_map.insert(doomed_map_t::value_type(p->doomednum, p)).second;
        }
        return false;
    }

    /// Find the ActorInfo corresponding to doomednum n.
    ActorInfo *FindDoomEdNum(int n)
    {
        doomed_iter_t t = doomed_map.find(n);
        if (t == doomed_map.end())
            return NULL;
        else
            return t->second;
    }

    int Clear();
};

extern ActorInfoDictionary aid;

/// The monsters, items and missiles that DECORATE defined: see g_decorate_read.cpp
void Read_DECORATE(int lump);
void G_FinishDecorate();            ///< after the last DECORATE lump
void G_DecorateSounds();            ///< after the sound list was read
void G_DecorateSpeeds(bool fast);   ///< for "fast monsters"
mobjtype_t G_SpawnNumberToType(int n); ///< the type with this SpawnID, or MT_NONE
int G_DamageOfType(class Actor *p, int damage, const std::string &type);

#endif

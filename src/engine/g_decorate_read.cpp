//-----------------------------------------------------------------------------
//
// $Id$
//
// Copyright (C) 2026 by Doom Legacy Team.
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
/// \brief Reader of the DECORATE lumps: ZDoom's language for new kinds of things.
///
/// What it does not know (properties, flags, actions) is left out and named once on the console;
/// one bad actor does not stop the ones after it.

#include <deque>
#include <map>
#include <set>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <strings.h>
#include <vector>

#include "command.h"
#include "cvars.h"
#include "doomdef.h"
#include "g_actor.h"
#include "g_decorate.h"
#include "g_game.h"
#include "g_map.h"
#include "g_mapinfo.h"
#include "m_random.h"
#include "mnemonics.h"
#include "p_enemy.h"
#include "parser.h"
#include "r_defs.h"
#include "sounds.h"
#include "tables.h"
#include "w_wad.h"
#include "z_zone.h"

using namespace std;

bool D_IsChexQuest();
void A_FaceTarget(DActor *actor);

//==============================================================
//   What the lumps defined
//==============================================================

/// All states made here, numbered after the ones of the built-in table. A block never moves.
static deque<vector<state_t>> blocks;
static vector<ActorInfo *> decorated;         ///< actors defined here
static map<int, mobjtype_t> spawn_numbers;    ///< SpawnID
static set<string> unsupported;               ///< for one line on the console

struct soundname_t
{
    string name;
    int sfx;
};
static vector<soundname_t> action_sounds; ///< sounds and damage types named in the arguments of actions
static vector<string> action_words;

int G_NumStates()
{
    int n = NUMSTATES;
    for (const vector<state_t> &b : blocks)
        n += b.size();
    return n;
}

int G_StateNumber(const state_t *st)
{
    if (!st)
        return -1;
    const less<const state_t *> before; // the pointers may belong to different arrays
    if (!before(st, states) && before(st, states + NUMSTATES))
        return st - states;
    int n = NUMSTATES;
    for (const vector<state_t> &b : blocks)
    {
        if (!before(st, b.data()) && before(st, b.data() + b.size()))
            return n + (st - b.data());
        n += b.size();
    }
    return S_NULL;
}

state_t *G_StateFromNumber(int n)
{
    if (n < 0)
        return NULL;
    if (n < NUMSTATES)
        return &states[n];
    n -= NUMSTATES;
    for (vector<state_t> &b : blocks)
    {
        if (n < int(b.size()))
            return &b[n];
        n -= b.size();
    }
    return &states[S_NULL];
}

mobjtype_t G_SpawnNumberToType(int n)
{
    map<int, mobjtype_t>::const_iterator i = spawn_numbers.find(n);
    return i == spawn_numbers.end() ? MT_NONE : i->second;
}

void G_DecorateSpeeds(bool fast)
{
    for (ActorInfo *ai : decorated)
        if (ai->fastspeed >= 0)
            ai->speed = fast ? ai->fastspeed : ai->normalspeed;
}

/// ZDoom's names of the sounds of Doom, for the ones that no SNDINFO lump defines.
static int DefaultSound(const string &name)
{
    static const struct
    {
        const char *name;
        int sfx;
    } sounds[] = {
        {"grunt/sight", sfx_posit1},     {"grunt/active", sfx_posact},   {"grunt/pain", sfx_popain},
        {"grunt/death", sfx_podth1},     {"grunt/attack", sfx_pistol},   {"shotguy/sight", sfx_posit1},
        {"shotguy/active", sfx_posact},  {"shotguy/pain", sfx_popain},   {"shotguy/death", sfx_podth1},
        {"shotguy/attack", sfx_shotgn},  {"imp/sight", sfx_bgsit1},      {"imp/active", sfx_bgact},
        {"imp/pain", sfx_popain},        {"imp/melee", sfx_claw},        {"imp/death", sfx_bgdth1},
        {"imp/attack", sfx_firsht},      {"imp/shotx", sfx_firxpl},      {"demon/sight", sfx_sgtsit},
        {"demon/active", sfx_dmact},     {"demon/pain", sfx_dmpain},     {"demon/melee", sfx_sgtatk},
        {"demon/death", sfx_sgtdth},     {"spectre/sight", sfx_sgtsit},  {"spectre/active", sfx_dmact},
        {"spectre/pain", sfx_dmpain},    {"spectre/melee", sfx_sgtatk},  {"spectre/death", sfx_sgtdth},
        {"caco/sight", sfx_cacsit},      {"caco/active", sfx_dmact},     {"caco/pain", sfx_dmpain},
        {"caco/death", sfx_cacdth},      {"caco/attack", sfx_firsht},    {"caco/shotx", sfx_firxpl},
        {"baron/sight", sfx_brssit},     {"baron/active", sfx_dmact},    {"baron/pain", sfx_dmpain},
        {"baron/melee", sfx_claw},       {"baron/death", sfx_brsdth},    {"baron/attack", sfx_firsht},
        {"baron/shotx", sfx_firxpl},     {"skull/active", sfx_dmact},    {"skull/pain", sfx_dmpain},
        {"skull/melee", sfx_sklatk},     {"skull/death", sfx_firxpl},    {"spider/sight", sfx_spisit},
        {"spider/active", sfx_dmact},    {"spider/pain", sfx_dmpain},    {"spider/attack", sfx_shotgn},
        {"spider/death", sfx_spidth},    {"cyber/sight", sfx_cybsit},    {"cyber/active", sfx_dmact},
        {"cyber/pain", sfx_dmpain},      {"cyber/death", sfx_cybdth},    {"weapons/rocklx", sfx_barexp},
        {"weapons/rocklf", sfx_rlaunc},
    };
    for (const auto &s : sounds)
        if (!strcasecmp(s.name, name.c_str()))
            return s.sfx;
    return sfx_None;
}

static int FindSound(const string &name)
{
    if (name.empty())
        return sfx_None;
    const int n = S_FindSoundID(name.c_str());
    if (n > 0)
        return n;
    const int d = DefaultSound(name);
    if (d == sfx_None)
        CONS_Printf("DECORATE: there is no sound '%s'.\n", name.c_str());
    return d;
}

void G_DecorateSounds()
{
    static int ActorInfo::*const field[ActorInfo::NUM_SOUNDS] = {&ActorInfo::seesound, &ActorInfo::attacksound,
                                                           &ActorInfo::painsound, &ActorInfo::deathsound,
                                                           &ActorInfo::activesound};
    for (ActorInfo *ai : decorated)
        for (int i = 0; i < ActorInfo::NUM_SOUNDS; i++)
            if (ai->soundname_set[i])
                ai->*field[i] = FindSound(ai->soundnames[i]);
    for (soundname_t &s : action_sounds)
        s.sfx = FindSound(s.name);
}

//==============================================================
//   Actions with arguments
//==============================================================

/// How the arguments are kept in state_t::args
enum
{
    ARG_LOW,    ///< damage: a random number from low...
    ARG_HIGH,   ///< to high,
    ARG_FACTOR, ///< times this
    ARG_HIT,    ///< index of the sound of a hit
    ARG_MISS,   ///< index of the sound of a miss
    ARG_KIND,   ///< index of the damage type
    ARG_MISSILE = 6, ///< index of the class name, replaced by its mobjtype after reading
    ARG_HEIGHT = 7   ///< where the missile starts
};

static void StartActionSound(DActor *actor, int n)
{
    if (action_sounds[n].sfx > 0)
        S_StartSound(actor, action_sounds[n].sfx);
}

/// Damage to p after what it says of this kind of damage (DamageFactor).
int G_DamageOfType(Actor *p, int damage, const string &type)
{
    DActor *d = type.empty() ? NULL : p->Inherits<DActor>();
    if (!d)
        return damage;
    map<string, float>::const_iterator i = d->info->damagefactor.find(type);
    return i == d->info->damagefactor.end() ? damage : int(damage * i->second);
}

/// Hits the target if it is near enough.
static bool MeleeHit(DActor *actor, const Sint32 *args)
{
    if (!actor->CheckMeleeRange())
        return false;
    StartActionSound(actor, args[ARG_HIT]);
    const int low = args[ARG_LOW], high = max(low, args[ARG_HIGH]);
    const int damage = (low + (high > low ? P_Random() % (high - low + 1) : 0)) * args[ARG_FACTOR];
    const int hurt = G_DamageOfType(actor->target, damage, action_words[args[ARG_KIND]]);
    if (hurt > 0)
        actor->target->Damage(actor, actor, hurt);
    return true;
}

static void A_CustomMeleeAttack(DActor *actor)
{
    if (!actor->target)
        return;
    const Sint32 *args = actor->state->args;
    A_FaceTarget(actor);
    if (!MeleeHit(actor, args))
        StartActionSound(actor, args[ARG_MISS]);
}

static void A_CustomMissile(DActor *actor)
{
    if (!actor->target)
        return;
    const Sint32 *args = actor->state->args;
    A_FaceTarget(actor);
    if (args[ARG_MISSILE] != MT_NONE)
        actor->SpawnMissile(actor->target, mobjtype_t(args[ARG_MISSILE]), args[ARG_HEIGHT]);
}

static void A_CustomComboAttack(DActor *actor)
{
    if (!actor->target)
        return;
    const Sint32 *args = actor->state->args;
    A_FaceTarget(actor);
    if (!MeleeHit(actor, args) && args[ARG_MISSILE] != MT_NONE)
        actor->SpawnMissile(actor->target, mobjtype_t(args[ARG_MISSILE]), args[ARG_HEIGHT]);
}

static void A_BarrelDestroy(DActor *actor)
{
    actor->Remove();
}

static void A_SetFloorClip(DActor *actor)
{
    actor->flags2 |= MF2_FOOTCLIP;
}

static void A_UnSetFloorClip(DActor *actor)
{
    actor->flags2 &= ~MF2_FOOTCLIP;
    actor->floorclip = 0;
}

static const struct
{
    const char *name;
    actionf_p1 action;
    const char *args; ///< d damage, h sound of a hit, m of a miss, k damage type, c class, z height
} actions[] = {
    {"A_CustomMeleeAttack", A_CustomMeleeAttack, "dhmk"},
    {"A_CustomComboAttack", A_CustomComboAttack, "czdhk"},
    {"A_CustomMissile", A_CustomMissile, "cz"},
    {"A_BarrelDestroy", A_BarrelDestroy, ""},
    {"A_SetFloorClip", A_SetFloorClip, ""},
    {"A_UnSetFloorClip", A_UnSetFloorClip, ""},
};

//==============================================================
//   Names of ZDoom
//==============================================================

/// ZDoom's names of classes that have no name in our own table
static const struct
{
    const char *name;
    mobjtype_t type;
} class_names[] = {
    {"Infrared", MT_IRVISOR},
    {"PropulsorMissile", MT_ROCKET},
};

/// and of the ones that are easier told by the editor number
static const struct
{
    const char *name;
    int doomednum;
} class_numbers[] = {
    {"BlueSkull", 40},
    {"YellowSkull", 39},
    {"RedSkull", 38},
    {"ExplosiveBarrel", 2035},
    {"DeadCacodemon", 22},
    {"DeadLostSoul", 23},
    // Chex Quest
    {"FlemoidusCommonus", 3004},
    {"FlemoidusBipedicus", 9},
    {"ArmoredFlemoidusBipedicus", 3001},
    {"FlemoidusCycloptisCommonus", 3002},
    {"Flembrane", 3003},
    {"ChexSoul", 3006},
    {"ChexTallFlower2", 25},
    {"ChexTallFlower", 28},
    {"ChexCavernStalagmite", 30},
    {"ChexSubmergedPlant", 31},
    {"ChexCavernColumn", 32},
    {"ChexMineCart", 33},
    {"ChexChemicalFlask", 34},
    {"ChexGasTank", 35},
    {"ChexFlagOnPole", 37},
    {"ChexChemicalBurner", 41},
    {"ChexOrangeTree", 43},
    {"ChexSlimeFountain", 44},
    {"ChexCivilian1", 45},
    {"ChexAppleTree", 47},
    {"ChexSpaceship", 48},
    {"ChexBananaTree", 54},
    {"ChexLightColumn", 55},
    {"ChexCivilian2", 56},
    {"ChexCivilian3", 57},
};

static ActorInfo *FindClass(const string &name)
{
    for (ActorInfo *ai : decorated)
        if (!strcasecmp(ai->GetName(), name.c_str()))
            return ai;
    if (ActorInfo *ai = aid.Find(name.c_str()))
        return ai;
    for (const auto &c : class_names)
        if (!strcasecmp(c.name, name.c_str()))
            return aid[c.type];
    for (const auto &c : class_numbers)
        if (!strcasecmp(c.name, name.c_str()))
            return aid.FindDoomEdNum(c.doomednum);
    return NULL;
}

/// Is this one of the things of the game that is played?
static bool OfThisGame(const ActorInfo *ai)
{
    const mobjtype_t t = ai->GetMobjType();
    switch (game.mode)
    {
        case gm_heretic:
            return t >= MT_HERETIC && t <= MT_HERETIC_END;
        case gm_hexen:
            return t >= MT_HEXEN && t <= MT_HEXEN_END;
        default:
            return t >= MT_DOOM && t <= MT_DOOM_END;
    }
}

/// The argument of the Game property
static bool GameIs(const string &name)
{
    const char *n = name.c_str();
    if (!strcasecmp(n, "Any"))
        return true;
    if (!strcasecmp(n, "Heretic"))
        return game.mode == gm_heretic;
    if (!strcasecmp(n, "Hexen"))
        return game.mode == gm_hexen;
    if (!strcasecmp(n, "Raven"))
        return game.mode == gm_heretic || game.mode == gm_hexen;
    const bool doom = game.mode != gm_heretic && game.mode != gm_hexen;
    if (!strcasecmp(n, "Chex"))
        return doom && D_IsChexQuest();
    if (!strcasecmp(n, "Doom"))
        return doom && !D_IsChexQuest();
    if (!strcasecmp(n, "DoomChex"))
        return doom;
    return false;
}

/// A message: "$NAME" stands for a text of the LANGUAGE lumps.
static string Message(const string &s)
{
    if (s.empty() || s[0] != '$')
        return s;
    const string name = s.substr(1), given = G_LookupText(name);
    if (given != name)
        return given;

    // Chex Quest 3 counts on ZDoom for these
    static const char *const texts[][2] = {
        {"OB_COMMONUS", "%o was slimed by a flemoid."},
        {"OB_BIPEDICUS", "%o was slimed by a bipedicus."},
        {"OB_BIPEDICUS2", "%o was slimed by an armored bipedicus."},
        {"OB_CYCLOPTIS", "%o was slimed by a cycloptis."},
        {"OB_FLEMBRANE", "%o was defeated by the Flembrane."},
    };
    for (const auto &t : texts)
        if (!strcasecmp(t[0], name.c_str()))
            return t[1];
    return name;
}

/// An obituary becomes a format with one %s, the player. ZDoom writes %o for it.
static string Obituary(const string &s)
{
    const string m = Message(s);
    string result;
    bool named = false;
    for (size_t i = 0; i < m.size(); i++)
    {
        if (m[i] != '%' || i + 1 >= m.size())
        {
            result += m[i] == '%' ? "%%" : string(1, m[i]);
            continue;
        }
        switch (m[++i])
        {
            case 'o':
            case 's':
                result += named ? "someone" : "%s";
                named = true;
                break;
            case 'g':
                result += "they";
                break;
            case 'h':
                result += "them";
                break;
            case 'p':
                result += "their";
                break;
            case 'k':
                result += "someone";
                break;
            default:
                result += "%%";
                i--;
        }
    }
    return result;
}

//==============================================================
//   The reader
//==============================================================

static string Lower(string s)
{
    for (char &c : s)
        c = tolower((unsigned char)c);
    return s;
}

class DecorateReader
{
    string b;     ///< the text, without comments
    size_t i = 0; ///< where we are

    struct label_t
    {
        int state;   ///< index of its first state, -1: jumps elsewhere at once
        string to;   ///< then the label, "" for the end
        int offset;
    };
    struct jump_t
    {
        int state;
        string to;
        int offset;
    };

    void RemoveComments();
    /// Skips blanks. With line: stops at the end of the line.
    void Blanks(bool line = false)
    {
        while (i < b.size() && isspace((unsigned char)b[i]) && !(line && b[i] == '\n'))
            i++;
    }
    bool End()
    {
        Blanks();
        return i >= b.size();
    }
    bool EndOfLine()
    {
        Blanks(true);
        return i >= b.size() || b[i] == '\n' || b[i] == '}';
    }
    char Peek()
    {
        Blanks();
        return i < b.size() ? b[i] : '\0';
    }
    bool Accept(char c)
    {
        const size_t before = i;
        if (Peek() != c)
        {
            i = before; // the end of the line still counts
            return false;
        }
        i++;
        return true;
    }
    void SkipLine()
    {
        while (!EndOfLine())
            if (b[i] == '"')
                Word();
            else
                i++;
    }
    string Word(bool dots = true);
    string Frames();
    string Arguments();
    void SkipBraces();
    /// A word on this line
    string Value()
    {
        return EndOfLine() ? "" : Word();
    }
    int Int()
    {
        return atoi(Value().c_str());
    }
    float Float()
    {
        return atof(Value().c_str());
    }

    void Actor();
    void Property(ActorInfo *t, const string &name);
    void Sound(ActorInfo *t, int n)
    {
        t->soundnames[n] = Value();
        t->soundname_set[n] = true;
    }
    void Flag(ActorInfo *t, bool on);
    void States(ActorInfo *t);
    void Action(ActorInfo *t, state_t &s, const string &name, const string &args);

    bool this_game = true;  ///< of the actor that is read now
    bool faster = false, fastmelee = false;
    int spawnid = -1;
    vector<label_t> labels;

  public:
    explicit DecorateReader(const string &text) : b(text)
    {
        RemoveComments();
    }
    void Read();
};

void DecorateReader::RemoveComments()
{
    string r;
    bool quoted = false;
    for (size_t k = 0; k < b.size(); k++)
    {
        if (b[k] == '"' && !(quoted && b[k - 1] == '\\'))
            quoted = !quoted;
        if (!quoted && !b.compare(k, 2, "//"))
        {
            k = b.find('\n', k);
            if (k == string::npos)
                break;
        }
        else if (!quoted && !b.compare(k, 2, "/*"))
        {
            k = b.find("*/", k + 2);
            if (k == string::npos)
                break;
            r += ' ';
            k++;
            continue;
        }
        if (b[k] != '\0')
            r += b[k];
    }
    b.swap(r);
}

/// A name, number or "string"; empty at anything else.
string DecorateReader::Word(bool dots)
{
    Blanks();
    string w;
    if (i < b.size() && b[i] == '"')
    {
        for (i++; i < b.size() && b[i] != '"'; i++)
        {
            if (b[i] == '\\' && i + 1 < b.size())
                w += (b[++i] == 'n') ? '\n' : b[i];
            else
                w += b[i];
        }
        i++;
        return w;
    }
    if (i < b.size() && b[i] == '-')
        w += b[i++];
    while (i < b.size() && (isalnum((unsigned char)b[i]) || b[i] == '_' || (dots && b[i] == '.')))
        w += b[i++];
    return w;
}

/// The frames of a state: letters up to ], or a "string".
string DecorateReader::Frames()
{
    Blanks(true);
    if (i < b.size() && b[i] == '"')
        return Word();
    string w;
    while (i < b.size() && !isspace((unsigned char)b[i]))
        w += b[i++];
    return w;
}

/// The text between ( and its ), if there is one here.
string DecorateReader::Arguments()
{
    Blanks(true);
    if (i >= b.size() || b[i] != '(')
        return "";
    const size_t start = ++i;
    bool quoted = false;
    for (int depth = 1; i < b.size(); i++)
    {
        if (b[i] == '"')
            quoted = !quoted;
        else if (!quoted && b[i] == '(')
            depth++;
        else if (!quoted && b[i] == ')' && !--depth)
            break;
    }
    const string r = b.substr(start, i - start);
    if (i < b.size())
        i++;
    return r;
}

/// Goes behind the } that belongs to an { already read.
void DecorateReader::SkipBraces()
{
    for (int depth = 1; i < b.size() && depth; i++)
        depth += (b[i] == '{') - (b[i] == '}');
}

void DecorateReader::Flag(ActorInfo *t, bool on)
{
    /// flags with no meaning in this engine
    static const char *const nothing[] = {"DONTGIB",     "NOICEDEATH",   "DONTMORPH", "RANDOMIZE",
                                          "OLDRADIUSDMG", "DONTFALL",    "BOSSDEATH", "NOBLOODDECALS",
                                          "CANUSEWALLS",  "NOEXTREMEDEATH"};
    const string name = Word();
    if (!strcasecmp(name.c_str(), "FASTER"))
        faster = on;
    else if (!strcasecmp(name.c_str(), "FASTMELEE"))
        fastmelee = on;
    else if (!strcasecmp(name.c_str(), "MISSILEMORE"))
        t->SetFlag("RANGEHALF", on);
    else
    {
        for (const char *n : nothing)
            if (!strcasecmp(name.c_str(), n))
                return;
        if (!t->SetFlag(name.c_str(), on))
            unsupported.insert((on ? "+" : "-") + name);
    }
}

void DecorateReader::Property(ActorInfo *t, const string &given)
{
    string name = Lower(given);
    if (!name.compare(0, 10, "inventory."))
        name.erase(0, 10);

    if (name == "game")
        this_game = GameIs(Value());
    else if (name == "spawnid")
        spawnid = Int();
    else if (name == "obituary")
        t->obituary = Obituary(Value());
    else if (name == "hitobituary")
        t->hitobituary = Obituary(Value());
    else if (name == "pickupmessage")
        t->pickupmessage = Message(Value());
    else if (name == "model")
        t->modelname = Value();
    else if (name == "health")
        t->spawnhealth = Int();
    else if (name == "reactiontime")
        t->reactiontime = Int();
    else if (name == "painchance")
    {
        const string w = Value();
        if (Accept(',')) // for one kind of damage only
        {
            unsupported.insert("PainChance of a damage type");
            Value();
        }
        else
            t->painchance = atoi(w.c_str());
    }
    else if (name == "speed")
        t->speed = t->normalspeed = Float();
    else if (name == "fastspeed")
        t->fastspeed = Float();
    else if (name == "damage")
    {
        Blanks(true);
        const string expression = Arguments(); // "(8)" is always 8 in ZDoom, which we cannot do
        t->damage = (t->damage & ~dt_DAMAGEMASK) |
                    ((expression.empty() ? Int() : atoi(expression.c_str())) & dt_DAMAGEMASK);
    }
    else if (name == "damagetype")
        t->damagetype = Lower(Value());
    else if (name == "damagefactor")
    {
        const string kind = Lower(Value());
        if (Accept(','))
            t->damagefactor[kind] = Float();
        else
            unsupported.insert("DamageFactor of all damage");
    }
    else if (name == "donthurtshooter")
        t->donthurtshooter = true;
    else if (name == "minmissilechance")
        t->SetFlag("HIGHERMPROB", Int() <= 160);
    else if (name == "meleerange")
        t->meleerange = Float();
    else if (name == "radius")
        t->radius = Float();
    else if (name == "height")
        t->height = Float();
    else if (name == "mass")
        t->mass = Float();
    else if (name == "seesound")
        Sound(t, 0);
    else if (name == "attacksound")
        Sound(t, 1);
    else if (name == "painsound")
        Sound(t, 2);
    else if (name == "deathsound")
        Sound(t, 3);
    else if (name == "activesound")
        Sound(t, 4);
    else if (name == "clearflags")
        t->flags = t->flags2 = t->flags3 = 0;
    else if (name == "monster" || name == "projectile")
        t->SetFlag(name.c_str(), true);
    else if (name == "states")
        States(t);
    else
    {
        unsupported.insert(given);
        SkipLine();
    }
}

/// One entry of an argument list, without quotes and blanks around it.
static vector<string> SplitArguments(const string &s)
{
    vector<string> r;
    string w;
    int depth = 0;
    bool quoted = false, was_quoted = false;
    for (size_t k = 0; k <= s.size(); k++)
    {
        if (k == s.size() || (!quoted && !depth && s[k] == ','))
        {
            if (k < s.size() || !w.empty() || was_quoted)
                r.push_back(w);
            w.clear();
            was_quoted = false;
        }
        else if (s[k] == '"')
        {
            quoted = !quoted;
            was_quoted = true;
        }
        else if (quoted || !isspace((unsigned char)s[k]))
        {
            depth += quoted ? 0 : (s[k] == '(' || s[k] == '[') - (s[k] == ')' || s[k] == ']');
            w += s[k];
        }
    }
    return r;
}

/// Damage: "6", "random(1,8)", "random[name](1,8)*3"
static bool ReadDamage(string s, Sint32 *args)
{
    s = Lower(s);
    args[ARG_FACTOR] = 1;
    if (!s.compare(0, 6, "random"))
    {
        const size_t open = s.find('(');
        return open != string::npos &&
               (sscanf(s.c_str() + open, "(%d,%d)*%d", &args[ARG_LOW], &args[ARG_HIGH], &args[ARG_FACTOR]) >= 2);
    }
    args[ARG_LOW] = args[ARG_HIGH] = atoi(s.c_str());
    return s.empty() || s.find_first_not_of("0123456789") == string::npos;
}

static int SoundIndex(const string &name)
{
    for (size_t k = 0; k < action_sounds.size(); k++)
        if (action_sounds[k].name == name)
            return k;
    action_sounds.push_back({name, 0});
    return action_sounds.size() - 1;
}

static int WordIndex(const string &w)
{
    for (size_t k = 0; k < action_words.size(); k++)
        if (action_words[k] == w)
            return k;
    action_words.push_back(w);
    return action_words.size() - 1;
}

void DecorateReader::Action(ActorInfo *t, state_t &s, const string &name, const string &text)
{
    for (const auto &a : actions)
    {
        if (strcasecmp(a.name, name.c_str()))
            continue;
        s.action = a.action;
        const vector<string> given = SplitArguments(text);
        s.args[ARG_HIT] = s.args[ARG_MISS] = SoundIndex("");
        s.args[ARG_KIND] = WordIndex("");
        s.args[ARG_MISSILE] = WordIndex("");
        s.args[ARG_HEIGHT] = 32;
        s.args[ARG_FACTOR] = 1;
        for (size_t k = 0; k < given.size(); k++)
            switch (k < strlen(a.args) ? a.args[k] : ' ')
            {
                case 'd':
                    if (!ReadDamage(given[k], s.args))
                        ActorInfo::Error("%s: cannot read the damage '%s'.\n", t->GetName(), given[k].c_str());
                    break;
                case 'h':
                    s.args[ARG_HIT] = SoundIndex(given[k]);
                    break;
                case 'm':
                    s.args[ARG_MISS] = SoundIndex(given[k]);
                    break;
                case 'k':
                    s.args[ARG_KIND] = WordIndex(Lower(given[k]));
                    break;
                case 'c':
                    s.args[ARG_MISSILE] = WordIndex(given[k]);
                    break;
                case 'z':
                    s.args[ARG_HEIGHT] = atoi(given[k].c_str());
                    break;
                default:
                    unsupported.insert(string("more arguments of ") + a.name);
            }
        return;
    }

    for (const dactor_mnemonic_t *m = BEX_DActorMnemonics; m->name; m++)
        if (name.size() > 2 && !strcasecmp(name.c_str() + 2, m->name))
        {
            s.action = m->ptr;
            if (text.find_first_not_of(" \t") != string::npos)
                unsupported.insert("arguments of " + name);
            return;
        }
    unsupported.insert(name);
}

static int SpriteNumber(const string &name)
{
    for (size_t k = 0; k < spritenames.size(); k++)
        if (!strcasecmp(spritenames[k], name.c_str()))
            return k;
    char *s = strdup(name.c_str()); // lives as long as the game
    strupr(s);
    spritenames.push_back(s);
    return spritenames.size() - 1;
}

static bool IsJump(const string &w)
{
    return w == "loop" || w == "stop" || w == "goto" || w == "wait" || w == "fail";
}

void DecorateReader::States(ActorInfo *t)
{
    if (!Accept('{'))
    {
        ActorInfo::Error("%s: States without {.\n", t->GetName());
        return;
    }

    vector<state_t> seq;
    map<string, label_t> found;
    vector<string> open; // labels waiting for their first state
    vector<jump_t> jumps;
    string last;         // for Loop
    bool running = false; // does the last state go on to the next one?

    while (!End() && !Accept('}'))
    {
        const size_t line = i;
        string w = Word();
        if (w.empty() && b[line] != '"')
        {
            ActorInfo::Error("%s: cannot read its states at '%.20s'.\n", t->GetName(), b.substr(i, 20).c_str());
            SkipBraces();
            break;
        }

        if (Accept(':') && !(i < b.size() && b[i] == ':'))
        {
            last = Lower(w);
            open.push_back(last);
            found[last] = {-1, "", 0};
            continue;
        }

        const string lw = Lower(w);
        if (IsJump(lw))
        {
            jump_t j = {int(seq.size()) - 1, "", 0};
            if (lw == "loop")
                j.to = last;
            else if (lw == "wait" || lw == "fail")
                j.state = -2; // the last state stays as it is
            else if (lw == "goto")
            {
                j.to = Lower(Word());
                while (Accept(':')) // Super::Label
                    if (Peek() != ':')
                        j.to = Lower(Word());
                if (Accept('+'))
                    j.offset = Int();
            }
            if (j.state == -2)
            {
                if (running)
                    seq.back().nextstate = &seq.back(); // marks it, see below
            }
            else if (running)
                jumps.push_back(j);
            for (const string &o : open)
                found[o] = {-1, j.to, j.offset};
            open.clear();
            running = false;
            continue;
        }

        // SPRT FRAMES tics [words] [action[(arguments)]]
        const string frames = Frames();
        state_t s = {};
        s.sprite = spritenum_t(SpriteNumber(w));
        const string tics = Value();
        s.tics = atoi(Lower(tics) == "random" ? Arguments().c_str() : tics.c_str());
        if (w.size() != 4 || frames.empty() || tics.empty())
        {
            ActorInfo::Error("%s: '%s %s %s' is no state.\n", t->GetName(), w.c_str(), frames.c_str(), tics.c_str());
            SkipLine();
            continue;
        }
        while (!EndOfLine())
        {
            const size_t before = i;
            const string word = Word();
            if (IsJump(Lower(word)))
            {
                i = before;
                break;
            }
            if (word.empty())
            {
                if (b[i] != ';')
                    unsupported.insert("'" + string(1, b[i]) + "' in a state");
                i++;
                continue;
            }
            const string text = Arguments();
            if (!strcasecmp(word.c_str(), "bright"))
                s.frame |= TFF_FULLBRIGHT;
            else if (Lower(word.substr(0, 2)) == "a_")
                Action(t, s, word, text);
            else
                unsupported.insert(word + " in a state");
        }
        for (const char c : frames)
        {
            const int f = toupper((unsigned char)c) - 'A';
            if (f < 0 || f > ']' - 'A')
            {
                ActorInfo::Error("%s: '%s' are no frames.\n", t->GetName(), frames.c_str());
                break;
            }
            s.frame = (s.frame & ~TFF_FRAMEMASK) | f;
            for (const string &o : open)
                found[o] = {int(seq.size()), "", 0};
            open.clear();
            seq.push_back(s);
            running = true;
        }
    }

    // from here on the states do not move
    blocks.push_back(vector<state_t>());
    vector<state_t> &st = blocks.back();
    vector<bool> waits;
    for (const state_t &s : seq)
        waits.push_back(s.nextstate != NULL);
    st.swap(seq);
    const int n = st.size();
    for (int k = 0; k < n; k++)
        st[k].nextstate = waits[k] ? &st[k] : k + 1 < n ? &st[k + 1] : &states[S_NULL];

    // where a label leads: into this block, or to the states of the parent
    auto target = [&](string to, int offset) -> state_t *
    {
        for (int redirects = 0; redirects < 10; redirects++)
        {
            if (to.empty())
                return &states[S_NULL];
            map<string, label_t>::const_iterator f = found.find(to);
            if (f == found.end())
            {
                state_t *old = t->LabelState(to);
                if (!old)
                    break;
                for (; offset > 0 && old->nextstate; offset--)
                    old = old->nextstate;
                return old;
            }
            if (f->second.state >= 0)
            {
                if (f->second.state + offset < 0 || f->second.state + offset >= n)
                    break;
                return &st[f->second.state + offset];
            }
            offset = f->second.offset;
            to = f->second.to;
        }
        ActorInfo::Error("%s: no state at label '%s'+%d.\n", t->GetName(), to.c_str(), offset);
        return &states[S_NULL];
    };
    for (const jump_t &j : jumps)
        st[j.state].nextstate = target(j.to, j.offset);

    // first all, as one may lead to a label of the parent that is replaced here
    map<string, state_t *> now;
    for (const auto &f : found)
        now[f.first] = target(f.first, 0);
    for (const auto &l : now)
        t->SetLabel(l.first, l.second);
}

/// ACTOR Name [: Parent] [replaces Other] [editor number] { ... }
void DecorateReader::Actor()
{
    const string name = Word();
    string parent, replaces;
    int doomednum = -1;
    if (Accept(':'))
        parent = Word();
    while (Peek() != '{' && !End())
    {
        const string w = Word();
        if (!strcasecmp(w.c_str(), "replaces"))
            replaces = Word();
        else if (!w.empty() && (isdigit((unsigned char)w[0]) || w[0] == '-'))
            doomednum = atoi(w.c_str());
        else if (strcasecmp(w.c_str(), "native"))
        {
            ActorInfo::Error("cannot read the beginning of actor '%s'.\n", name.c_str());
            i = min(b.find('{', i), b.size());
        }
    }
    if (!Accept('{') || name.empty())
        return;

    this_game = true;
    faster = fastmelee = false;
    spawnid = -1;

    // a class that exists is changed, as our own legacy.wad does for the obituaries
    ActorInfo *t = aid.Find(name.c_str());
    const bool is_new = !t;
    if (!is_new && !parent.empty())
        ActorInfo::Error("Class '%s' already exists, and thus cannot inherit.\n", name.c_str());
    else if (is_new)
    {
        ActorInfo *p = parent.empty() ? NULL : FindClass(parent);
        if (p)
        {
            t = new ActorInfo(*p);
            t->SetName(name.c_str());
            t->doomednum = -1;
        }
        else
        {
            if (!parent.empty() && strcasecmp(parent.c_str(), "Actor"))
                ActorInfo::Error("Parent class '%s' is unknown.\n", parent.c_str());
            t = new ActorInfo(name);
            t->dropitem = -1; // not what the built-in thing with its number drops
        }
    }

    while (!End() && !Accept('}'))
    {
        if (Accept('+'))
            Flag(t, true);
        else if (Accept('-'))
            Flag(t, false);
        else
        {
            const string w = Word();
            if (w.empty())
            {
                if (b[i] == '{') // of something unknown
                {
                    i++;
                    SkipBraces();
                }
                else
                    i++;
            }
            else
                Property(t, w);
        }
    }

    // nightmare and "fast monsters"
    if (faster || fastmelee)
        for (vector<state_t> &block : blocks)
            for (const char *l : {"see", "melee"})
            {
                if (block.empty() || !(*l == 's' ? faster : fastmelee))
                    continue;
                state_t *s = t->LabelState(l);
                // as far as the states follow each other
                while (s && s >= &block.front() && s <= &block.back())
                {
                    s->frflags |= SFF_SKILL5_FAST;
                    if (s->nextstate != s + 1)
                        break;
                    s++;
                }
            }

    if (!is_new)
    {
        if (doomednum >= 0 && this_game)
        {
            t->doomednum = doomednum;
            aid.InsertDoomEd(t, true);
        }
        for (bool named : t->soundname_set)
            if (named)
            {
                decorated.push_back(t);
                break;
            }
        return;
    }

    // Where the game knows the thing by its type (the last boss of a level, scripts, bots), the new
    // actor stands in for the one it replaces or whose editor number it takes.
    mobjtype_t type = aid.GetFreeMT();
    if (this_game)
    {
        if (!replaces.empty())
        {
            if (const ActorInfo *old = FindClass(replaces))
            {
                type = old->GetMobjType();
                if (doomednum < 0)
                    doomednum = old->doomednum;
            }
            else
                ActorInfo::Error("%s replaces '%s', which is unknown.\n", name.c_str(), replaces.c_str());
        }
        else if (doomednum >= 0)
        {
            const ActorInfo *old = aid.FindDoomEdNum(doomednum);
            if (old && OfThisGame(old))
                type = old->GetMobjType();
        }
        t->doomednum = doomednum;
        if (spawnid >= 0)
            spawn_numbers[spawnid] = type;
    }
    t->SetMobjType(type);
    aid.Insert(t);
    aid.Replace(t);
    if (this_game)
        aid.InsertDoomEd(t, true);
    decorated.push_back(t);
}

void DecorateReader::Read()
{
    while (!End())
    {
        const string w = Word();
        if (!strcasecmp(w.c_str(), "actor"))
            Actor();
        else if (Accept('{'))
            SkipBraces();
        else if (w.empty())
            i++;
        else
        {
            unsupported.insert(w);
            while (i < b.size() && b[i] != '\n' && b[i] != '{')
                i++;
        }
    }
}

void Read_DECORATE(int lump)
{
    const int len = fc.LumpLength(lump);
    if (len <= 0)
        return;
    string text(len, '\0');
    fc.ReadLump(lump, &text[0]);
    DecorateReader(text).Read();
}

void G_FinishDecorate()
{
    // the classes of the missiles, which may be defined after the actor that uses them
    for (vector<state_t> &block : blocks)
        for (state_t &s : block)
            if (s.action == A_CustomMissile || s.action == A_CustomComboAttack)
            {
                const string &name = action_words[s.args[ARG_MISSILE]];
                const ActorInfo *ai = FindClass(name);
                if (!ai)
                    ActorInfo::Error("There is no missile '%s'.\n", name.c_str());
                s.args[ARG_MISSILE] = ai ? ai->GetMobjType() : MT_NONE;
            }

    if (!unsupported.empty())
    {
        string list;
        for (const string &u : unsupported)
            list += (list.empty() ? "" : ", ") + u;
        CONS_Printf("DECORATE: not supported: %s\n", list.c_str());
        unsupported.clear();
    }

    if (!decorated.empty())
    {
        P_SetFastStates(cv_fastmonsters.value);
        G_DecorateSpeeds(cv_fastmonsters.value);
    }
}

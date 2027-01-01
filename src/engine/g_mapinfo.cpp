// Emacs style mode select -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: g_mapinfo.cpp 505 2007-12-18 02:57:12Z smite-meister $
//
// Copyright (C) 2002-2007 by Doom Legacy Team
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program; if not, write to the Free Software
// Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
//
//-----------------------------------------------------------------------------

/// \file
/// \brief Implementation of MapInfo class.
/// MapInfo lump parser. Hexen/ZDoom MAPINFO lump parser.

#include <stdio.h>
#include <unistd.h>

#include "command.h"
#include "cvars.h"
#include "doomdef.h"
#include "parser.h"

#include "g_level.h"
#include "g_mapinfo.h"
#include "chex.h"
#include "g_umapinfo.h"

#include "g_game.h"
#include "g_map.h"
#include "g_pawn.h"
#include "g_player.h"

#include "m_archive.h"
#include "m_misc.h"

#include "w_wad.h"
#include "z_zone.h"

#include "dehacked.h"

//=================================
//    MapInfo class methods
//=================================

/// default constructor
MapInfo::MapInfo()
{
    state = MAP_UNLOADED;
    me = NULL;
    found = own_flags = false;
    nicename = "Unnamed Map";

    mapnumber = 0;
    cluster = 100; // this is so that maps with no cluster are placed in a cluster of their own
    hub = false;

    scripts = 0;
    partime = 0;
    gravity = 1.0f;

    warptrans = warpnext = nextlevel = secretlevel = -1;
    // nextmaplump[0] = secretmaplump[0] = '\0';

    doublesky = lightning = noinfighting = nointermission = false;
    sky1 = "SKY1";
    sky1sp = sky2sp = 0;

    cdtrack = 1;
    BossDeathKey = 0;

    fadetablelump = "COLORMAP";

    interpic = "INTERPIC"; // fallback for lazy map authors
    intermusic = "-";
}

/// destructor
MapInfo::~MapInfo()
{
    Close(-1);
}

/// ticks the map forward
void MapInfo::Ticker()
{
    if (me && state != MAP_INSTASIS)
    {
        me->Ticker();

        // check fraglimit cvar TODO how does this work? when are the scores (or teamscores) zeroed?
        if (me->FragsDoNotScore() ? me->CaptureLimitReached() : cv_fraglimit.value && game.CheckScoreLimit())
        {
            // go on to the next map
            Close(-1);
        }

        if (me && me->match.Again())
        {
            me->AssaultLeave();
            Close(mapnumber);
        }
        else if (state == MAP_FINISHED)
        {
            // TODO spectators have no destinations set, they should perhaps follow the last exiting
            // player...
            if (hub)
                HubSave();
            else
                Close(-1);
        }
        else if (state == MAP_RESET)
        {
            if (!hubsave.empty())
            {
                delete me; // the current map goes
                state = MAP_SAVED;
                HubLoad(); // revert to last hubsave
            }
            else
                Close(-1);
        }
    }
}

/// if this returns true, "me" must be valid
bool MapInfo::Activate(PlayerInfo *p)
{
    const char *temp;
    // CONS_Printf("Activating map %d\n", mapnumber);

    switch (state)
    {
        case MAP_UNLOADED:
            temp = lumpname.c_str();
            if (fc.FindNumForName(temp) == -1)
            {
                CONS_Printf("\2Map '%s' not found!\n", temp);
                return false;
            }

            me = new Map(this);
            if (me->Setup(game.tic))
                state = MAP_RUNNING;
            else
            {
                delete me;
                me = NULL;
                I_Error("Error during map setup.\n");
                return false;
            }

            me->ACS_StartDeferredScripts(); // execute waiting scripts
            break;

        case MAP_RUNNING:
        case MAP_RESET:
        case MAP_FINISHED:
            break;

        case MAP_INSTASIS:
            state = MAP_RUNNING;
            break;

        case MAP_SAVED:
            if (!HubLoad())
                return false;
    }

    if (!p)
        return true; // map activated without players

    me->AddPlayer(p);
    return true;
}

/// throws out all the players from the map
int MapInfo::EvictPlayers(int next, int ep, bool force)
{
    if (!me)
        return 0; // not active, no players

    if (next < 0)
        next = cv_deathmatch.value ? ResolveExitMap(this, 0) : nextlevel;

    int n = me->players.size();
    for (int i = 0; i < n; i++)
    {
        PlayerInfo *p = me->players[i];
        if (force)
        {
            p->requestmap = 0;
            p->Reset(true, true); // and everything goes.
        }

        p->ExitLevel(next, ep); // puts them in the PST_LEAVINGMAP state
    }

    me->HandlePlayers(); // kicks them out, starts intermissions

    return n;
}

/// shuts the map down
void MapInfo::Close(int next, int ep, bool force)
{
    hubsave.clear();

    if (me)
    {
        EvictPlayers(next, ep, force);
        delete me; // and then the map goes
        me = NULL;
    }
    state = MAP_UNLOADED;
}

/// for making hub saves
bool MapInfo::HubSave()
{
    if (!me)
        return false;

    EvictPlayers(-1);
    CONS_Printf("Making a hubsave...");

    LArchive a;
    a.Create("Hubsave");
    me->Serialize(a);

    byte *buffer = NULL;
    int length = a.Compress(&buffer, 1);
    if (length < 0 || buffer == NULL)
    {
        CONS_Printf("failed.\n");
        I_Error("Could not compress hubsave!\n");
        return false;
    }

    hubsave.assign(buffer, buffer + length);
    CONS_Printf("done. %d bytes written.\n", length);
    Z_Free(buffer);

    delete me;
    me = NULL;

    state = MAP_SAVED;
    return true;
}

/// well, loading the hub saves
bool MapInfo::HubLoad()
{
    if (state != MAP_SAVED)
        return false;

    CONS_Printf("Loading a hubsave...");

    LArchive a;
    if (hubsave.empty() || !a.Open(hubsave.data(), hubsave.size()))
        I_Error("\nCouldn't uncompress hubsave!\n");

    // dearchive the map
    me = new Map(this);
    if (me->Unserialize(a))
        I_Error("\nHubsave corrupted!\n");

    CONS_Printf("done.");

    state = MAP_RUNNING;
    return true;
}

//==================================================================
//   Legacy MapInfo parser
//==================================================================

//  Level vars: level variables in the [level info] section.
//
//  Takes the form:
//     [variable name] = [value]
//
//  '=' sign is optional: all equals signs are internally turned to spaces
//

// FIXME NOTE:
// We need offsets of data fields inside the MapInfo, MapCluster and Episode classes.
// These structs contain std::string members (non-POD), so standard offsetof() is UB.
// Use __builtin_offsetof (GCC/Clang extension) which works on non-POD types.
#define MI_offset(field) __builtin_offsetof(MapInfo, field)
#define CD_offset(field) __builtin_offsetof(MapCluster, field)
#define EP_offset(field) __builtin_offsetof(Episode, field)

// #define MI_offset(field) ((char*)&(((MapInfo*)0)->field) - (char*)0)
// #define MI_offset(field) (size_t(&((MapInfo *)0)->field))

static parsercmd_t MapInfo_commands[] = {
    {P_ITEM_STR, "levelname", MI_offset(nicename)},
    {P_ITEM_STR, "name", MI_offset(nicename)},
    {P_ITEM_STR, "version", MI_offset(version)},
    {P_ITEM_STR, "creator", MI_offset(author)},
    {P_ITEM_STR, "author", MI_offset(author)},
    {P_ITEM_STR, "description", MI_offset(description)},
    {P_ITEM_INT, "partime", MI_offset(partime)},
    {P_ITEM_STR, "music", MI_offset(musiclump)},

    {P_ITEM_PERCENT_FLOAT, "gravity", MI_offset(gravity)},
    {P_ITEM_STR, "skyname", MI_offset(sky1)},

    //{P_ITEM_STR, "nextlevel",  MI_offset(nextlevel)},
    //{P_ITEM_STR, "nextsecret", MI_offset(nextsecret)},

    {P_ITEM_STR, "interpic", MI_offset(interpic)},
    {P_ITEM_STR, "intermusic", MI_offset(intermusic)},
    /*
      {P_ITEM_STR,    "levelpic",     &info_levelpic},
      {P_ITEM_STR,    "inter-backdrop",&info_backdrop},
      {P_ITEM_STR,    "defaultweapons",&info_weapons},
    */
    {P_ITEM_IGNORE, "consolecmd", 0}, // TODO at least for now
    {P_ITEM_IGNORE, NULL, 0}          // terminator
};

/// Reads a MapInfo lump for a map.
char *MapInfo::Read(int lump)
{
    Parser p;
    string scriptblock;

    if (p.Open(lump))
    {
        CONS_Debug(dbg::CAT_MAP, "Reading MapInfo...\n");

        enum
        {
            PS_CLEAR,
            PS_SCRIPT,
            PS_INTERTEXT,
            PS_MAPINFO
        } parsestate = PS_CLEAR;
        char line[40];

        p.RemoveComments('/'); // TODO can we also remove other types of comments?
        p.DeleteChars('\r');
        while (p.NewLine())
        {
            if (parsestate != PS_SCRIPT) // not for scripts
                p.LineReplaceChars('=', ' ');
            // unprintable chars to whitespace?

            if (p.Peek() == '[') // a new section seperator
            {
                p.GetStringN(line, 12);
                if (!strncasecmp(line, "[level info]", 12))
                    parsestate = PS_MAPINFO;
                else if (!strncasecmp(line, "[scripts]", 9))
                {
                    parsestate = PS_SCRIPT;
                    scripts++; // has scripts
                }
                else if (!strncasecmp(line, "[intertext]", 11))
                    parsestate = PS_INTERTEXT;
            }
            else
                switch (parsestate)
                {
                    case PS_MAPINFO:
                        p.ParseCmd(MapInfo_commands, (char *)this);
                        break;

                    case PS_SCRIPT:
                        scriptblock +=
                            p.Pointer(); // add the new (NUL-terminated!) line to the current data
                        scriptblock += '\n'; // 1x p_info.c:394, lines must stay separate
                        break;

                    case PS_INTERTEXT: // TODO
                        // intertext += '\n';
                        // intertext += s;
                        break;

                    case PS_CLEAR:
                        break;
                }
        }
    }

    // FS script data
    return (scriptblock.size() > 0) ? Z_Strdup(scriptblock.c_str(), PU_LEVEL, NULL) : NULL;
}

//==============================================
//   Hexen/ZDoom MAPINFO parser.
//==============================================

/// MAPINFO map commands
static parsercmd_t MAPINFO_MAP_commands[] = {
    {P_ITEM_INT, "cluster", MI_offset(cluster)},

    {P_ITEM_INT, "warptrans", MI_offset(warptrans)}, // Damnation!
    {P_ITEM_INT,
     "next",
     MI_offset(warpnext)}, // Hexen 'next' refers to warptrans numbers, not levelnums!

    // ZDoom: "next" and "secretnext" with the name of a map are read in ReadZDoomMapLine

    // our own solution (because the Hexen way SUCKS and ZDoom is not much better :)
    {P_ITEM_INT_INT,
     "nextlevel",
     MI_offset(nextlevel),
     MI_offset(secretlevel)}, // refers to levelnums

    {P_ITEM_BOOL, "doublesky", MI_offset(doublesky)},
    {P_ITEM_STR16_FLOAT, "sky1", MI_offset(sky1), MI_offset(sky1sp)},
    {P_ITEM_STR16_FLOAT, "sky2", MI_offset(sky2), MI_offset(sky2sp)},
    {P_ITEM_BOOL, "lightning", MI_offset(lightning)},
    {P_ITEM_STR, "fadetable", MI_offset(fadetablelump)},
    {P_ITEM_INT, "cdtrack", MI_offset(cdtrack)},
    {P_ITEM_STR, "music", MI_offset(musiclump)},
    {P_ITEM_INT, "par", MI_offset(partime)},
    {P_ITEM_INT, "bossdeath", MI_offset(BossDeathKey)},

    {P_ITEM_STR, "interpic", MI_offset(interpic)},
    {P_ITEM_STR, "intermusic", MI_offset(intermusic)},

    {P_ITEM_STR, "picname", MI_offset(namepic)},
    {P_ITEM_STR, "titlepatch", MI_offset(namepic)}, // ZDoom

    // ZDoom, without a counterpart here
    {P_ITEM_BOOL, "nointermission", MI_offset(nointermission)},
    {P_ITEM_BOOL, "noinfighting", MI_offset(noinfighting)},

    {P_ITEM_IGNORE, "nosoundclipping", 0},
    {P_ITEM_IGNORE, "sucktime", 0},
    {P_ITEM_IGNORE, "specialaction_exitlevel", 0},
    {P_ITEM_IGNORE, "specialaction_lowerfloor", 0},

    {P_ITEM_IGNORE, "cd_start_track", 0},
    {P_ITEM_IGNORE, "cd_end1_track", 0},
    {P_ITEM_IGNORE, "cd_end2_track", 0},
    {P_ITEM_IGNORE, "cd_end3_track", 0},
    {P_ITEM_IGNORE, "cd_intermission_track", 0},
    {P_ITEM_IGNORE, "cd_title_track", 0},
    {P_ITEM_IGNORE, NULL, 0}};
#undef MI_offset

/// ZDoom clusterdef commands
static parsercmd_t MAPINFO_CLUSTERDEF_commands[] = {{P_ITEM_INT, "finale", CD_offset(episode)},
                                                    {P_ITEM_STR, "entertext", CD_offset(entertext)},
                                                    {P_ITEM_STR, "exittext", CD_offset(exittext)},
                                                    {P_ITEM_STR, "flat", CD_offset(finalepic)},
                                                    {P_ITEM_STR, "music", CD_offset(finalemusic)},

                                                    {P_ITEM_BOOL, "hub", CD_offset(hub)},
                                                    {P_ITEM_IGNORE, NULL, 0}};
#undef CD_offset

/// MAPINFO episode commands
static parsercmd_t MAPINFO_EPISODE_commands[] = {
    {P_ITEM_STR, "picname", EP_offset(namepic)},
    {P_ITEM_STR, "name", EP_offset(name)}, // ZDoom support
    {P_ITEM_IGNORE, NULL, 0}};
#undef EP_offset

//==============================================================
//   UMAPINFO
//==============================================================

// 1x P_LevelName: the label (default "MAPnn: " or "ExMy: ") followed by the level name
static string UMI_LevelName(const umi_map_t &e)
{
    char buf[40];
    string label;
    if (e.label.set)
        label = e.label.s;
    else
    {
        if (e.episode)
            snprintf(buf, sizeof(buf), "E%uM%u: ", e.episode, e.map);
        else
            snprintf(buf, sizeof(buf), "MAP%u: ", e.map);
        label = buf;
    }
    if (label.size() > 25) // 1x allows half of its 50 character buffer
        label.resize(25);

    string name = label + e.levelname.s;
    if (name.size() > 49)
        name.resize(49);
    return name;
}

// the number a map name has in the MAPINFO tables (E2M3 is 23, MAP07 is 7)
static int UMI_MapNumber(const string &name)
{
    int e, m;
    if (!UMI_ParseMapname(name.c_str(), &e, &m))
        return -1;
    return e ? e * 10 + m : m;
}

/// Loads every UMAPINFO lump of every open file, in load order.
void UMI_LoadAll()
{
    umapinfo.Clear();
    if (game.mode >= gm_heretic)
        return; // UMAPINFO is for Doom

    for (unsigned f = 0; f < fc.Size(); f++)
    {
        int lump = -1;
        int start = 0;
        while ((lump = fc.FindNumForNameFile("UMAPINFO", f, start)) != -1)
        {
            start = (lump & 0xFFFF) + 1;
            int len = fc.LumpLength(lump);
            if (len <= 0)
                continue;
            CONS_Printf("Loading UMAPINFO from %s\n", fc.Name(f));
            byte *buf = new byte[len + 1];
            fc.ReadLump(lump, buf);
            buf[len] = 0;
            umapinfo.Parse(buf, len);
            delete[] buf; // the strings are copied
        }
    }
}

/// The capture the flag levels of legacy.wad (tools/ctf_maps) and those for assault (tools/assault_maps), after those of the game and of other files.
static void AddOwnLevels(map<int, MapInfo *> &mapinfo, map<int, MapCluster *> &clustermap)
{
    if (game.mode > gm_doom2 || mapinfo.empty())
        return;
    struct OwnLevel
    {
        int number, next, goals;
        string lump, name, music, music2, sky;
    };
    const vector<OwnLevel> levels = {{901, 902, 0, "CTF1", "Crossfire", "D_E1M4", "D_RUNNIN", "SKY1"},
                                     {902, 903, 0, "CTF2", "Poison Canal", "D_E1M6", "D_SHAWN", "SKY1"},
                                     {903, 901, 0, "CTF3", "Two Keeps", "D_E1M7", "D_COUNTD", "SKY1"},
                                     {911, 911, 5, "DAM", "The Dam", "D_E1M2", "D_STALKS", "SKYDAM"}};
    const int first = 901, count = int(levels.size());
    const MapInfo *like = mapinfo.begin()->second;
    for (int i = 0; i < count; i++)
    {
        const OwnLevel l = levels.at(i);
        if (fc.FindNumForName(l.lump.c_str()) < 0 || mapinfo.count(l.number))
            continue;
        MapInfo *m = new MapInfo;
        m->lumpname = l.lump;
        m->nicename = l.name;
        m->mapnumber = l.number;
        m->nextlevel = l.next;
        m->sky1 = l.sky;
        m->cluster = first;
        m->musiclump = fc.FindNumForName(l.music.c_str()) >= 0 ? l.music : l.music2;
        m->interpic = like->interpic;
        m->intermusic = like->intermusic;
        m->found = true;
        m->own_goals = l.goals;
        m->own_flags = !m->own_goals;
        mapinfo[m->mapnumber] = m;
        if (!clustermap.count(first))
            clustermap[first] = new MapCluster(first);
    }
}

/// Puts the UMAPINFO lumps of the loaded files over the maps and episodes of MAPINFO.
/// 1x reads the same data for the current map when it starts a level (UMI_Load_LevelInfo),
/// here the MapInfo of each map is changed once.
// Chex Quest (1x Chex1_PatchEngine HUSTR_E1M*, E1TEXT, finale, m_menu.c GM_chexquest1,
// g_game.c: the original game ends at E1M5)
static void ApplyChexQuest(map<int, MapInfo *> &mapinfo, map<int, MapCluster *> &clustermap,
                           vector<Episode *> &episodes)
{
    // Chex Quest 3 has a MAPINFO with its own names, texts and episodes
    if (!D_IsChexQuest() || !strcasecmp(game.mapinfo_lump.c_str(), "MAPINFO"))
        return;

    static const char *levelnames[5] = {"E1M1: Landing Zone", "E1M2: Storage Facility",
                                        "E1M3: Experimental Lab", "E1M4: Arboretum",
                                        "E1M5: Caverns of Bazoik"};
    for (int i = 0; i < 5; i++)
    {
        map<int, MapInfo *>::iterator it = mapinfo.find(11 + i);
        if (it != mapinfo.end())
            it->second->nicename = levelnames[i];
    }

    // the end text and the backdrop of the finale
    map<int, MapCluster *>::iterator c = clustermap.find(1);
    if (c != clustermap.end())
    {
        c->second->exittext = "mission accomplished.\n\nare you prepared for the next mission?\n\n\n\n\n\n\npress "
                              "the escape key to continue...\n";
        c->second->finalepic = "FLOOR0_6";
        c->second->finalemusic = "D_VICTOR";
    }

    // the Doom titles of the episodes are in chex.wad, use text instead
    if (!Chex_SafePicture("M_EPI1"))
    {
        static const char *epnames[4] = {"Rescue on Baziok", "Terror in Chex-City", "Invasion",
                                         "Episode 4"};
        for (size_t i = 0; i < episodes.size() && i < 4; i++)
        {
            episodes[i]->name = epnames[i];
            episodes[i]->namepic.clear();
        }
    }

    // the original Chex Quest is one episode of 5 maps, its end is in ResolveExitMap (g_map.cpp)
    if (!D_ModifiedGame() && episodes.size() > 1)
        episodes.resize(1);
}

// UMAPINFO wins over DeHackEd (the IWAD's own, as Freedoom has one, or a patch): put back the
// level names, par times and episode names that DEH.ApplyPars() has just overwritten.
static void ReapplyUMAPINFONames(map<int, MapInfo *> &mapinfo, vector<Episode *> &episodes)
{
    // ApplyUMAPINFO() added its episodes at the end
    const size_t added = umapinfo.episodes.size();
    for (size_t i = 0; i < added && added <= episodes.size(); i++)
        episodes[episodes.size() - added + i]->name = umapinfo.episodes[i].name;

    const bool doom2 = (game.mode == gm_doom2);
    for (const umi_map_t &e : umapinfo.maps)
    {
        if ((e.episode == 0) != doom2)
            continue;
        map<int, MapInfo *>::iterator it = mapinfo.find(e.episode ? e.episode * 10 + e.map : e.map);
        if (it == mapinfo.end())
            continue;
        if (e.levelname.set)
            it->second->nicename = UMI_LevelName(e);
        if (e.partime)
            it->second->partime = e.partime > 24 * 60 * 60 ? 24 * 60 * 60 : e.partime;
    }
}

static void ApplyUMAPINFO(map<int, MapInfo *> &mapinfo, vector<Episode *> &episodes)
{
    UMI_LoadAll();
    if (umapinfo.Empty())
        return;

    const bool doom2 = (game.mode == gm_doom2);

    for (const umi_map_t &e : umapinfo.maps)
    {
        // 1x looks up Doom 2 maps with episode 0 and the others with their episode
        if ((e.episode == 0) != doom2)
            continue;

        const int number = e.episode ? e.episode * 10 + e.map : e.map;
        char lump[16];
        if (e.episode)
            snprintf(lump, sizeof(lump), "E%dM%d", e.episode, e.map);
        else
            snprintf(lump, sizeof(lump), "MAP%02d", e.map);

        MapInfo *info;
        map<int, MapInfo *>::iterator it = mapinfo.find(number);
        if (it != mapinfo.end())
            info = it->second;
        else
        {
            if (fc.FindNumForName(lump) == -1)
                continue; // a map that is not there
            info = new MapInfo;
            info->lumpname = lump;
            info->mapnumber = number;
            info->found = true;
            if (!mapinfo.empty())
            {
                // like the others, to get the intermission and the end of the game right
                MapInfo *t = mapinfo.rbegin()->second;
                info->interpic = t->interpic;
                info->intermusic = t->intermusic;
            }
            mapinfo[number] = info;
        }

        // 1x: the key author is the level creator, music, skytexture, partime
        if (e.author.set)
            info->author = e.author.s;
        if (e.levelname.set)
            info->nicename = UMI_LevelName(e);
        if (e.music.set)
            info->musiclump = e.music.s; // 1x cuts the "D_", 2x names the whole lump
        if (e.skytexture.set)
            info->sky1 = e.skytexture.s;
        if (e.exitpic.set)
            info->interpic = e.exitpic.s;
        // 1x draws the levelpic, else the level name as text, else the usual picture of the name
        if (e.levelpic.set)
            info->namepic = e.levelpic.s;
        else if (e.levelname.set)
            info->namepic.clear();
        if (e.partime)
            info->partime = e.partime > 24 * 60 * 60 ? 24 * 60 * 60 : e.partime; // 1x limit

        // the exits
        if (e.nextmap.set)
        {
            int n = UMI_MapNumber(e.nextmap.s);
            if (n >= 0)
                info->nextlevel = n;
        }
        if (e.nextsecret.set)
        {
            int n = UMI_MapNumber(e.nextsecret.s);
            if (n >= 0)
                info->secretlevel = n;
        }
        // 1x gives the end of the game priority over the next map
        if (e.flags & (UMA_endgame_enabled | UMA_endbunny | UMA_endcast))
            info->nextlevel = info->secretlevel = -1;
    }

    // the episode menu
    if (umapinfo.episodes_clear)
    {
        for (unsigned i = 0; i < episodes.size(); i++)
            delete episodes[i];
        episodes.clear();
    }
    for (const umi_episode_t &e : umapinfo.episodes)
    {
        // the episodes start at the first map, 1x has no other way to name it either
        char first[16];
        snprintf(first, sizeof(first), doom2 ? "MAP01" : "E%uM1", unsigned(episodes.size()) + 1);
        Episode *ep = new Episode(first, e.name.c_str());
        ep->namepic = e.patch;
        episodes.push_back(ep);
    }
}

//==============================================================
//   ZDoom: texts of the LANGUAGE lumps, maps given by name
//==============================================================

typedef map<string, string> texts_t;

static string Upper(string s)
{
    for (char &c : s)
        c = toupper((unsigned char)c);
    return s;
}

/// Adds the texts of one LANGUAGE lump: [enu default] NAME = "text" "more text";
/// Sections of other languages than English are passed over.
static void ReadLanguage(int lump, texts_t &texts)
{
    const int len = fc.LumpLength(lump);
    if (len <= 0)
        return;
    string b(len, '\0');
    fc.ReadLump(lump, &b[0]);

    string name, value;
    bool ours = true, in_value = false;
    for (size_t i = 0; i < b.size();)
    {
        const char c = b[i];
        if (!b.compare(i, 2, "//"))
            i = min(b.find('\n', i), b.size());
        else if (!b.compare(i, 2, "/*"))
        {
            const size_t end = b.find("*/", i + 2);
            i = (end == string::npos) ? b.size() : end + 2;
        }
        else if (c == '[')
        {
            const size_t end = min(b.find(']', i), b.size());
            const string langs = Upper(b.substr(i, end - i));
            ours = langs.find("ENU") != string::npos || langs.find("DEFAULT") != string::npos;
            i = end + 1;
        }
        else if (c == '"')
        {
            for (i++; i < b.size() && b[i] != '"'; i++)
            {
                if (b[i] != '\\' || i + 1 >= b.size())
                    value += b[i];
                else if (b[++i] == 'n')
                    value += '\n';
                else
                    value += b[i];
            }
            i++;
        }
        else if (c == '=')
        {
            in_value = true;
            value.clear();
            i++;
        }
        else if (c == ';')
        {
            if (ours && in_value && !name.empty())
                texts[Upper(name)] = value;
            in_value = false;
            name.clear();
            i++;
        }
        else if (!in_value && (isalnum((unsigned char)c) || c == '_'))
        {
            name.clear();
            while (i < b.size() && (isalnum((unsigned char)b[i]) || b[i] == '_'))
                name += b[i++];
        }
        else
            i++;
    }
}

/// The text of a name, or the name if there is none.
static string LookupText(const texts_t &texts, const string &name)
{
    texts_t::const_iterator i = texts.find(Upper(name));
    return i == texts.end() ? name : i->second;
}

/// All texts of the LANGUAGE lumps.
static texts_t ReadLanguages()
{
    texts_t texts;
    for (unsigned f = 0; f < fc.Size(); f++)
        for (int k = -1; (k = fc.FindNumForNameFile("LANGUAGE", f, k < 0 ? 0 : (k & 0xFFFF) + 1)) != -1;)
            ReadLanguage(k, texts);
    return texts;
}

string G_LookupText(const string &name)
{
    static const texts_t texts = ReadLanguages();
    return LookupText(texts, name);
}

/// Is this the start of 'lookup NAME'?  Then the text goes into result.
static bool ReadLookup(const char *s, const texts_t &texts, string &result)
{
    char word[17], name[61];
    if (sscanf(s, "%16s \"%60[^\"]\"", word, name) != 2 && sscanf(s, "%16s %60s", word, name) != 2)
        return false;
    if (strcasecmp(word, "lookup"))
        return false;
    result = LookupText(texts, name);
    return true;
}

/// The number of a map that has none in its MAPINFO entry: 23 for E2M3, 7 for MAP07, else 0.
static int NumberOfMap(const char *lumpname)
{
    int e, m, end = 0;
    if (sscanf(lumpname, "%*1[eE]%1d%*1[mM]%1d%n", &e, &m, &end) == 2 && end && !lumpname[end])
        return e * 10 + m;
    if (sscanf(lumpname, "%*1[mM]%*1[aA]%*1[pP]%2d", &m) == 1)
        return m;
    return 0;
}

/// The lines of a map block that hold names of maps where Hexen has numbers.
/// \return false if it is not such a line
static bool ReadZDoomMapLine(const char *line, MapInfo *info)
{
    char cmd[31], value[61];
    if (sscanf(line, "%30s \"%60[^\"]\"", cmd, value) != 2 && sscanf(line, "%30s %60s", cmd, value) != 2)
        return false;

    if (!strcasecmp(cmd, "secretnext"))
        info->secretmaplump = value;
    else if (!strcasecmp(cmd, "next") && !isdigit((unsigned char)value[0]))
        info->nextmaplump = value;
    else if (!strcasecmp(cmd, "levelnum"))
    {
        // the maps of the episodes keep the numbers they have everywhere here, 11 for E1M1
        const int n = atoi(value);
        if (n > 0 && toupper((unsigned char)info->lumpname[0]) != 'E')
            info->mapnumber = n;
    }
    else
        return false;
    return true;
}

/// Reads the MAPINFO lump, filling mapinfo and clustermap with data
int GameInfo::Read_MAPINFO()
{
    int lump = fc.FindNumForName(mapinfo_lump.c_str());
    if (lump < 0)
    {
        I_Error("MAPINFO lump '%s' not found.\n", mapinfo_lump.c_str());
        return -1;
    }

    CONS_Debug(dbg::CAT_MAP, "Reading MAPINFO...\n");

    Parser p;
    if (!p.Open(lump))
        return -1;

    Clear_mapinfo_clustermap();

    enum
    {
        PS_CLEAR,
        PS_MAP,
        PS_CLUSTERDEF,
        PS_EPISODE
    } parsestate = PS_CLEAR;
    int i, n;
    vector<MapInfo *> tempinfo;

    Episode *ep = NULL;
    MapCluster *cl = NULL;
    MapInfo *info = NULL;
    MapInfo def; // default map

    const texts_t texts = ReadLanguages();

    p.RemoveComments(';');
    p.DeleteChars('\r');
    while (p.NewLine())
    {
        char line[61], ln[17];     // read in max. 60 (16) character strings
        char *start = p.Pointer(); // small hack, store location
        i = p.GetString(line, 30); // pass whitespace, read first word

        if (!strncmp(line, "//", 2))
            continue; // a comment

        // block starters?
        if (!strcasecmp(line, "CLEAREPISODES"))
        {
            for (Episode *e : episodes)
                delete e;
            episodes.clear();
            parsestate = PS_CLEAR;
        }
        else if (!strcasecmp(line, "DEFAULTMAP"))
        {
            // default map definition block begins
            parsestate = PS_MAP;
            info = &def;
        }
        else if (!strcasecmp(line, "MAP"))
        {
            parsestate = PS_MAP;
            // map definition block begins. accepted formats:

            // standard:  map xxx   nicename 2
            // shorthand: map MAP02 nicename
            // old Hexen: map 2     nicename
            // ZDoom:     map E1M1  lookup NAME

            i = sscanf(p.Pointer(), "%16s \"%60[^\"]\" %d", ln, line, &n);
            if (i == 1) // nicename not quoted
                i = sscanf(p.Pointer(), "%16s %60s %d", ln, line, &n);

            info = new MapInfo(def); // copy construction
            tempinfo.push_back(info);

            if (i == 3)
            {
                info->lumpname = ln;
                if (n >= 0 && n <= 99)
                    info->mapnumber = n;
            }
            else if (i == 2)
            {
                // no mapnumber given, deduce it
                if (IsNumeric(ln))
                {
                    // assume deprecated Hexen format
                    n = atoi(ln);
                    char temp[10];
                    if (n >= 0 && n <= 99)
                    {
                        sprintf(temp, "MAP%02d", n);
                        info->lumpname = temp;
                        info->mapnumber = n;
                    }
                }
                else
                {
                    // MAPxx or ExMy; ZDoom may give any other a number with 'levelnum'
                    info->lumpname = ln;
                    info->mapnumber = NumberOfMap(ln);
                }
            }
            else
                CONS_Printf(" Bad map definition at char %d!\n", p.Location());

            info->nicename = line;
            const char *after = strstr(p.Pointer(), ln); // the rest of the line, without the lump name
            if (after)
                ReadLookup(after + strlen(ln), texts, info->nicename);

            // check that the map can be found
            const char *temp = info->lumpname.c_str();
            if (fc.FindNumForName(temp) == -1)
            {
                CONS_Debug(dbg::CAT_MAP, "Map '%s' not present!\n", temp);
            }
            else
                info->found = true;
        }
        else if (!strcasecmp(line, "CLUSTERDEF"))
        {
            // cluster definition block begins (ZDoom)
            parsestate = PS_CLUSTERDEF;

            n = p.GetInt();

            if (clustermap.count(n))
            {
                CONS_Printf(" Cluster number %d defined more than once!\n", n);
                cl = clustermap[n]; // already there, update the existing cluster
            }
            else
                clustermap[n] = cl = new MapCluster(n);

            if (sscanf(p.Pointer(), " \"%60[^\"]\"", line) == 1)
                cl->clustername = line;
        }
        else if (!strcasecmp(line, "EPISODE"))
        {
            // game entrypoint definition
            i = sscanf(p.Pointer(), "%16s \"%60[^\"]\" %d", ln, line, &n);

            if (i >= 1)
            {
                parsestate = PS_EPISODE;

                if (i == 1)
                    line[0] = '\0'; // ZDoom support, get episode name later

                ep = new Episode(ln, line);
                if (i == 3)
                    ep->entrypoint = n;

                episodes.push_back(ep);
            }
            else
                CONS_Printf("Bad episode definition at char %d!\n", p.Location());
        }
        else
            switch (parsestate)
            {
                case PS_CLEAR:
                    CONS_Printf(" Unknown MAPINFO block at char %d!\n", p.Location());
                    break;

                case PS_MAP:
                    if (ReadZDoomMapLine(start, info))
                        break;
                    p.SetPointer(start);
                    p.ParseCmd(MAPINFO_MAP_commands, (char *)info);
                    break;

                case PS_CLUSTERDEF:
                    if (!strcasecmp(line, "exittext") && ReadLookup(p.Pointer(), texts, cl->exittext))
                        break;
                    if (!strcasecmp(line, "entertext") && ReadLookup(p.Pointer(), texts, cl->entertext))
                        break;
                    p.SetPointer(start);
                    p.ParseCmd(MAPINFO_CLUSTERDEF_commands, (char *)cl);
                    break;

                case PS_EPISODE:
                    p.SetPointer(start);
                    p.ParseCmd(MAPINFO_EPISODE_commands, (char *)ep);
                    break;
            }
    }

    // now "remap" tempinfo into mapinfo
    n = tempinfo.size();
    for (i = 0; i < n; i++)
    {
        info = tempinfo[i];
        if (info->mapnumber <= 0 && NumberOfMap(info->lumpname.c_str()) == 0 && !IsNumeric(info->lumpname.c_str()))
            info->mapnumber = 1000 + i; // a name without a number and no 'levelnum', as TITLEMAP
        int j = info->mapnumber;

        if (mapinfo.count(j)) // already there
        {
            CONS_Printf(" Map number %d found more than once!\n", j);
            delete mapinfo[j]; // later one takes precedence
        }

        mapinfo[j] = info;
    }

    ApplyChexQuest(mapinfo, clustermap, episodes);
    ApplyUMAPINFO(mapinfo, episodes);
    AddOwnLevels(mapinfo, clustermap);

    mapinfo_iter_t r;

    // generate the missing clusters and fill them all with maps
    for (r = mapinfo.begin(); r != mapinfo.end(); r++)
    {
        info = r->second;
        if (info->mapnumber <= 0)
            I_Error("Map numbers must be positive (%s)!\n", info->lumpname.c_str());

        if (!info->found)
            continue; // non-present maps are not assigned to clusters

        n = info->cluster;
        if (!clustermap.count(n))
        {
            CONS_Debug(dbg::CAT_MAP, "New cluster %d (map %d)\n", n, info->mapnumber);
            // create the cluster
            cl = clustermap[n] = new MapCluster(n);
            cl->hub = cl->keepstuff = true; // for original Hexen
        }
        else
            cl = clustermap[n];

        cl->maps.push_back(info);
        info->hub = cl->hub; // TEST copy the hub info to MapInfos
    }

    // and then check that all clusters have at least one map
    cluster_iter_t t, s;
    for (s = clustermap.begin(); s != clustermap.end();)
    {
        t = s++; // erase will invalidate t

        cl = t->second;
        if (cl->maps.empty())
        {
            CONS_Debug(dbg::CAT_MAP, "Cluster %d has no maps!\n", cl->number);
            clustermap.erase(t);
            delete cl;
        }
    }

    // ZDoom: the next maps by name. What is no map (EndGame1, endbunny) ends the game.
    for (r = mapinfo.begin(); r != mapinfo.end(); r++)
    {
        info = r->second;
        for (mapinfo_iter_t k = mapinfo.begin(); k != mapinfo.end(); k++)
        {
            if (!k->second->found)
                continue;
            if (!strcasecmp(k->second->lumpname.c_str(), info->nextmaplump.c_str()))
                info->nextlevel = k->first;
            if (!strcasecmp(k->second->lumpname.c_str(), info->secretmaplump.c_str()))
                info->secretlevel = k->first;
        }
        if (!info->secretmaplump.empty() && info->secretlevel < 0)
            info->secretlevel = info->nextlevel;

        // the tally of a Doom game, unless the list says something else
        if (!info->nextmaplump.empty() && game.mode <= gm_doom2)
        {
            const int e = NumberOfMap(info->lumpname.c_str()) / 10;
            const bool of_episode = toupper((unsigned char)info->lumpname[0]) == 'E' && e >= 1;
            const string pic = va("WIMAP%d", e - 1);
            if (of_episode && info->interpic == "INTERPIC" && fc.FindNumForName(pic.c_str()) >= 0)
                info->interpic = pic;
            if (info->intermusic == "-")
                info->intermusic = of_episode ? "D_INTER" : "D_DM2INT";
        }
    }

    // time to unravel the warptrans numbering.
    map<int, MapInfo *> warptransmap;
    for (r = mapinfo.begin(); r != mapinfo.end(); r++)
    {
        info = r->second;
        warptransmap[info->warptrans] = info;
    }

    // now just put the correct exit data in the MapInfos
    for (r = mapinfo.begin(); r != mapinfo.end(); r++)
    {
        info = r->second;

        // set normal and secret exits
        // 'nextlevel' overrides 'next'
        if (info->nextlevel < 0 && info->warpnext > 0)
            info->nextlevel = warptransmap[info->warpnext]->mapnumber;
    }

    // backwards compatibility
    if (episodes.empty() && !mapinfo.empty())
    {
        info = mapinfo.begin()->second;
        episodes.push_back(new Episode(info->lumpname.c_str(), "Episode"));
    }

    // find direct pointers for convenience
    n = episodes.size();
    for (i = 0; i < n; i++)
    {
        ep = episodes[i];
        ep->minfo = FindMapInfo(ep->maplump.c_str());
        if (ep->minfo)
            ep->active = ep->minfo->found;
    }

    n = mapinfo.size();
    CONS_Debug(dbg::CAT_MAP, "%d maps found.\n", n);

    // Apply any BEX [PARS] overrides now that MapInfo is populated
    DEH.ApplyPars();
    ReapplyUMAPINFONames(mapinfo, episodes);

    return n;
}

//==============================================================
//   GameInfo utilities related to MapInfo and MapCluster
//==============================================================

void GameInfo::Clear_mapinfo_clustermap()
{
    // delete old mapinfo and clusterdef
    // closing a map looks up the one after it, so close them while all of them are still there
    for (bool closed : {false, true})
        for (mapinfo_iter_t s = mapinfo.begin(); s != mapinfo.end(); s++)
        {
            MapInfo *m = s->second;
            if (closed)
                delete m;
            else
                m->Close(-1);
        }
    mapinfo.clear();

    cluster_iter_t t;
    for (t = clustermap.begin(); t != clustermap.end(); t++)
        delete t->second;
    clustermap.clear();

    currentcluster = NULL;

    for (unsigned i = 0; i < episodes.size(); i++)
        delete episodes[i];
    episodes.clear();
}

MapCluster *GameInfo::FindCluster(int c)
{
    cluster_iter_t i = clustermap.find(c);
    if (i == clustermap.end())
        return NULL;

    return i->second;
}

MapInfo *GameInfo::FindMapInfo(int c)
{
    mapinfo_iter_t i = mapinfo.find(c);

    if (i == mapinfo.end())
        return NULL;

    return i->second;
}

MapInfo *GameInfo::FindMapInfo(const char *name)
{
    char *tail;
    int n = strtol(name, &tail, 10);

    if (tail != name)
        return FindMapInfo(n); // by number

    for (mapinfo_iter_t i = mapinfo.begin(); i != mapinfo.end(); i++)
        if (i->second->lumpname == name)
            return i->second;

    return NULL;
}

MapInfo *GameInfo::FindNextMap(int mapnum, int incr)
{
    mapinfo_iter_t i = mapinfo.find(mapnum);
    if (i == mapinfo.end())
        i = mapinfo.begin();

    if (incr == -1)
    {
        if (i != mapinfo.begin())
            i--;
        else
            return mapinfo.rbegin()->second;
    }
    else if (incr == 1)
    {
        i++;
        if (i == mapinfo.end())
            i = mapinfo.begin();
    }

    return i->second;
}

const Episode *GameInfo::GetEpisode(int n)
{
    int num = episodes.size();
    if (!num)
        return NULL;
    n = (n >= num) ? num - 1 : ((n < 0) ? 0 : n);
    return episodes[n];
}

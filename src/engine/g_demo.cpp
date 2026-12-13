// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// Copyright (C) 1993-1996 by id Software, Inc.
// Copyright (C) 1998-2006 by DooM Legacy Team.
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
/// \brief GameInfo class implementation:
/// Demo recording and playback related part

#include "compat.h"
#include "demo_format.h"
#include "command.h"
#include "cvars.h"
#include "d_ticcmd.h"
#include "doomdef.h"
#include "g_actor.h"
#include "g_pawn.h"

#include "i_system.h"

#include "r_main.h"

#include "g_game.h"
#include "g_level.h"
#include "g_map.h" // Map
#include "g_mapinfo.h"
#include "g_player.h"

#include "m_argv.h"
#include "m_misc.h"
#include "p_fab.h"

#include "w_wad.h"
#include "z_zone.h"

extern bool singletics;

bool timingdemo;     // if true, exit with report on completion
tic_t demostarttime; // for comparative timing purposes

char demoname[32];
bool demorecording;
bool demoplayback;
byte *demobuffer;
byte *demo_p;
byte *demoend;
bool singledemo; // quit after playing a demo from cmdline

bool precache = true; // if true, load all graphics at start

// added:03-02-98:
//
//  was G_Downgrade
//   'Downgrade' the game engine so that it is compatible with older demo
//    versions. This will probably get harder and harder with each new
//    'feature' that we add to the game. This will stay until it cannot
//    be done a 'clean' way, then we'll have to forget about old demos..
//    NOTE! The downgrading only affects players that already are in the game.
//
bool GameInfo::Downgrade(int version)
{
    extern int allow_pushers;
    extern int variable_friction;

    if (version < 120)
        return false;

    if (version < 130)
    {
        mobjinfo[MT_BLOOD].radius = 20;
        mobjinfo[MT_BLOOD].height = 16;
        mobjinfo[MT_BLOOD].flags = MF_NOBLOCKMAP;
    }
    else
    {
        mobjinfo[MT_BLOOD].radius = 3;
        mobjinfo[MT_BLOOD].height = 0;
        mobjinfo[MT_BLOOD].flags = 0;
    }

    // smoke trails for skull head attack since v1.25
    if (version < 125)
    {
        states[S_ROCKET].action = NULL;

        states[S_SKULL_ATK3].action = NULL;
        states[S_SKULL_ATK4].action = NULL;
    }
    else
    {
        // activate rocket trails by default
        states[S_ROCKET].action = A_SmokeTrailer;

        // smoke trails behind the skull heads
        states[S_SKULL_ATK3].action = A_SmokeTrailer;
        states[S_SKULL_ATK4].action = A_SmokeTrailer;
    }

    // SoM: 3/17/2000: Demo compatability
    // boom (and mbf) from the demo version, see compat::SetFromLegacyDemoVersion
    compat::SetFromLegacyDemoVersion(compat::Get(), version);
    if (version < 129)
    {
        allow_pushers = 0;
        variable_friction = 0;
    }
    else
    {
        allow_pushers = 1;
        variable_friction = 1;
    }

    // always true now, might be false in the future, if couldn't
    // go backward and disable all the features...
    demoversion = version;
    return true;
}

void G_DoneLevelLoad()
{
    CONS_Printf("Load Level in %f sec\n", (float)(I_GetTics() - demostarttime) / TICRATE);
    framecount = 0;
    demostarttime = I_GetTics();
}

//
// DEMO RECORDING AND PLAYBACK
//
// The file format is Doom Legacy's "demo144" (see demo_format.h, 1x g_game.c).  2x writes
// format 2: the former ZT_CHAT byte carries the high byte of the button word and the item.
//

static int demo_len;                   ///< bytes in demobuffer when playing
static bool demo_started;              ///< the header of the demo being recorded was written
static demofmt::DemoHeader demo_header; ///< header of the demo being played
static vector<demofmt::DemoCmd> demo_old; ///< previous cmd of each demo player (by player number)

static demofmt::DemoCmd ToDemoCmd(const ticcmd_t &c)
{
    demofmt::DemoCmd d;
    d.forward = c.forward;
    d.side = c.side;
    d.angle = c.yaw;
    d.aiming = c.pitch;
    d.buttons = c.buttons & 0xFF;
    d.buttons_hi = (c.buttons >> 8) & 0xFF;
    d.item = c.item;
    return d;
}

static void FromDemoCmd(const demofmt::DemoCmd &d, ticcmd_t &c)
{
    c.forward = d.forward;
    c.side = d.side;
    c.yaw = d.angle;
    c.pitch = d.aiming;
    c.buttons = short(d.buttons | (d.buttons_hi << 8));
    c.item = d.item;
}

/// The game settings that affect playback (1x g_game.c:3874-3960), as far as 2x has them.
static void FillDemoOptions(demofmt::DemoOptions &o)
{
    o.solidcorpse = cv_solidcorpse.value;
    o.weapon_recoil = cv_weapon_recoil.value;
    o.monster_remember = cv_monster_remember.value;
    o.zerotags = cv_zerotag.value;
    o.dropoff = cv_mbf_dropoff.value;
    o.pursuit = cv_mbf_pursuit.value;
    o.staylift = cv_mbf_staylift.value;
    o.help_friend = cv_mbf_help_friend.value;
    o.distfriend = cv_mbf_distfriend.value & 0xFFFF;
    o.monkeys = cv_mbf_monkeys.value;
    o.dogs = cv_mbf_dogs.value;
    o.dog_jumping = cv_mbf_dog_jumping.value;
    o.respawnmonsterstime = cv_respawnmonsterstime.value & 0xFFFF;
    o.itemrespawntime = cv_itemrespawntime.value & 0xFFFF;

    unsigned char comp[compat::COMP_TOTAL];
    compat::CompVectorFromState(compat::Get(), comp);
    o.comp_tic = compat::PackCompBits(comp);
}

static void ApplyDemoOptions(const demofmt::DemoOptions &o, int demo_version)
{
    cv_solidcorpse.Set(o.solidcorpse);
    cv_weapon_recoil.Set(o.weapon_recoil);
    cv_monster_remember.Set(o.monster_remember);
    cv_zerotag.Set(o.zerotags);
    cv_mbf_dropoff.Set(o.dropoff);
    cv_mbf_pursuit.Set(o.pursuit);
    cv_mbf_staylift.Set(o.staylift);
    cv_mbf_help_friend.Set(o.help_friend);
    cv_mbf_distfriend.Set(o.distfriend);
    cv_mbf_monkeys.Set(o.monkeys);
    cv_mbf_dogs.Set(o.dogs);
    cv_mbf_dog_jumping.Set(o.dog_jumping);
    cv_respawnmonsterstime.Set(o.respawnmonsterstime);
    cv_itemrespawntime.Set(o.itemrespawntime);

    // the comp[] bits go last: they override the cvar driven state (1x g_game.c:4396-4425)
    unsigned char comp[compat::COMP_TOTAL];
    compat::UnpackCompBits(o.comp_tic, comp);
    compat::ApplyCompVector(compat::Get(), comp, demo_version);
}

// was G_RecordDemo
void G_RecordDemo(char *name)
{
    int maxsize = 0x20000;

    strncpy(demoname, name, sizeof(demoname) - 5);
    demoname[sizeof(demoname) - 5] = 0;
    strcat(demoname, ".lmp");
    int i = M_CheckParm("-maxdemo");
    if (i && i < myargc - 1)
        maxsize = atoi(myargv[i + 1]) * 1024;
    demobuffer = (byte *)Z_Malloc(maxsize, PU_STATIC, NULL);
    demoend = demobuffer + maxsize;
    demo_started = false;
    demorecording = true;
}

// Writes the header, called when the game starts.
void GameInfo::BeginRecording()
{
    demofmt::DemoHeader h;
    h.format = demofmt::DEMO_FORMAT_2X;
    h.recorder_version = LEGACY_VERSION & 0xFF;
    h.demo_version = demoversion & 0xFF;
    h.revision = 0;
    h.skill = skill;
    h.episode = initial_ep;
    h.map = initial_map ? initial_map->mapnumber : 1;
    h.deathmatch = cv_deathmatch.value;
    h.respawn = cv_respawnmonsters.value;
    h.fast = cv_fastmonsters.value;
    h.nomonsters = cv_nomonsters.value;
    h.consoleplayer = 0;
    h.timelimit = cv_timelimit.value;
    h.multiplayer = multiplayer;
    for (player_iter_t i = Players.begin(); i != Players.end(); i++)
        if (i->first >= 0 && i->first < demofmt::MAX_DEMO_PLAYERS)
            h.player_in_game[i->first] = true;
    FillDemoOptions(h.options);

    demo_p = demobuffer;
    size_t n = demofmt::WriteHeader(demo_p, demoend - demo_p, h);
    if (!n)
    {
        CONS_Printf("\2Demo buffer too small for the header.\n");
        demorecording = false;
        Z_Free(demobuffer);
        demobuffer = NULL;
        return;
    }
    demo_p += n;
    demo_old.clear();
    demo_old.resize(demofmt::MAX_DEMO_PLAYERS);
    demo_started = true;
    CONS_Printf("Recording demo %s\n", demoname);
}

// was G_WriteDemoTiccmd
void GameInfo::WriteDemoTiccmd(ticcmd_t *cmd, int playernum)
{
    if (demoend - demo_p < 16) // the largest tic is 10 bytes, and the marker needs one
    {
        CheckDemoStatus(); // no more space
        return;
    }
    demo_p += demofmt::WriteTic(demo_p, ToDemoCmd(*cmd), demo_old[playernum], demofmt::DEMO_FORMAT_2X);
}

// was G_ReadDemoTiccmd.  Returns false at the end of the demo.
void GameInfo::ReadDemoTiccmd(ticcmd_t *cmd, int playernum)
{
    int n = demofmt::ReadTic(demo_p, demobuffer + demo_len - demo_p, demo_old[playernum],
                             demoversion, demo_header.format);
    if (n <= 0)
    {
        // marker, or a broken demo
        CheckDemoStatus();
        return;
    }
    demo_p += n;
    FromDemoCmd(demo_old[playernum], *cmd);
}

/// Called every game tic from GameInfo::Ticker: feeds the demo into / out of the players' cmds.
void GameInfo::RunDemoTic()
{
    if (!demoplayback && !(demorecording && demo_started))
        return;

    for (int n = 0; n < demofmt::MAX_DEMO_PLAYERS; n++)
    {
        if (demoplayback)
        {
            if (!demo_header.player_in_game[n])
                continue;
            ticcmd_t c;
            ReadDemoTiccmd(&c, n);
            if (!demoplayback) // ended
                return;
            player_iter_t it = Players.find(n);
            if (it != Players.end())
                it->second->cmd = c;
        }
        else
        {
            player_iter_t it = Players.find(n);
            if (it == Players.end())
                continue;
            WriteDemoTiccmd(&it->second->cmd, n);
            if (!demorecording) // ran out of space
                return;
        }
    }
}

//
// G_PlayDemo
//

void G_DeferedPlayDemo(char *name)
{
    COM.AppendText("playdemo \"");
    COM.AppendText(name);
    COM.AppendText("\"\n");
}

// was G_DoPlayDemo
//  Start a demo from a .LMP file or from a wad resource (eg: DEMO1)
//
void GameInfo::PlayDemo(char *defdemoname)
{
    if (Playing())
    {
        CONS_Printf("First end the current game.\n");
        return;
    }
    if (mapinfo_lump.empty())
    {
        CONS_Printf("\2ERROR: no game data (MAPINFO) loaded, cannot start the demo.\n");
        return;
    }

    // load demo file / resource
    byte *buf = NULL;
    int len = 0;
    int lump = fc.FindNumForName(defdemoname);
    if (lump != -1)
    {
        len = fc.LumpLength(lump);
        buf = (byte *)Z_Malloc(len, PU_STATIC, NULL);
        fc.ReadLump(lump, buf);
    }
    else
    {
        char filename[256];
        strncpy(filename, defdemoname, sizeof(filename) - 5);
        filename[sizeof(filename) - 5] = 0;
        FIL_DefaultExtension(filename, ".lmp");
        len = FIL_ReadFile(filename, &buf);
        if (len <= 0 || !buf)
        {
            CONS_Printf("\2ERROR: couldn't open file '%s'.\n", filename);
            return;
        }
    }

    demofmt::DemoHeader h;
    size_t hn = demofmt::ReadHeader(buf, len, h);
    if (!hn)
    {
        CONS_Printf("\2ERROR: '%s' is not a Doom Legacy demo (or it is truncated).\n", defdemoname);
        Z_Free(buf);
        return;
    }
    if (h.demo_version < 120 || h.demo_version > LEGACY_VERSION)
    {
        CONS_Printf("\2ERROR: demo version %d is not supported.\n", int(h.demo_version));
        Z_Free(buf);
        return;
    }
    if (h.demo_version < LEGACY_VERSION)
        CONS_Printf("\2Demo is from an older game version\n");

    demobuffer = buf;
    demo_len = len;
    demo_p = buf + hn;
    demo_header = h;
    demo_old.clear();
    demo_old.resize(demofmt::MAX_DEMO_PLAYERS);

    // start the game the demo was recorded in
    if (!SV_SpawnServer(false))
    {
        Z_Free(demobuffer);
        demobuffer = NULL;
        return;
    }

    Downgrade(h.demo_version);
    ApplyDemoOptions(h.options, h.demo_version);
    cv_deathmatch.Set(h.deathmatch);
    cv_respawnmonsters.Set(h.respawn);
    cv_fastmonsters.Set(h.fast);
    cv_nomonsters.Set(h.nomonsters);

    demoplayback = true; // before the start, so the first tic is already read from the demo
    if (!SV_StartGame(skill_t(h.skill), h.map, h.episode))
    {
        demoplayback = false;
        Z_Free(demobuffer);
        demobuffer = NULL;
        return;
    }

    // the settings above are changed by SV_StartGame for the skill level, restore the recorded ones
    cv_respawnmonsters.Set(h.respawn);
    cv_fastmonsters.Set(h.fast);
    cv_deathmatch.Set(h.deathmatch);
    cv_nomonsters.Set(h.nomonsters);
}

//
// G_TimeDemo
//             NOTE: name is a full filename for external demos
//

void G_TimeDemo(char *name)
{
    extern bool nodrawers;
    nodrawers = M_CheckParm("-nodraw");
    timingdemo = true;
    singletics = true;
    framecount = 0;
    demostarttime = I_GetTics();
    G_DeferedPlayDemo(name);
}

// reset engine variable set for the demos
// called from stopdemo command, map command, and g_checkdemoStatus.
void GameInfo::StopDemo()
{
    if (demobuffer)
        Z_Free(demobuffer);
    demobuffer = NULL;
    demoplayback = false;
    timingdemo = false;
    singletics = false;

    Downgrade(LEGACY_VERSION);

    state = GS_NULL;
    // SV_StopServer();
    //     SV_StartServer();
    // SV_ResetServer();
}

//===================
// was G_CheckDemoStatus
// Called after a death or level completion to allow demos to be cleaned up
// Returns true if a new demo loop action will take place

bool GameInfo::CheckDemoStatus()
{
    if (timingdemo)
    {
        int time;
        float f1, f2;
        time = I_GetTics() - demostarttime;
        if (!time)
            time = 1; // avoid dividing by zero for a demo shorter than one real tic
        int gametics = tic;
        StopDemo();
        timingdemo = false;
        f1 = time;
        f2 = framecount * TICRATE;
        CONS_Printf("timed %i gametics in %i realtics\n%f seconds, %f avg fps\n",
                    gametics,
                    time,
                    f1 / TICRATE,
                    f2 / f1);

        pagetic = 0;
        return true;
    }

    if (demoplayback)
    {
        bool quit = singledemo;
        StopDemo();
        pagetic = 0;
        if (quit)
            I_Quit();
        return true;
    }

    if (demorecording)
    {
        demorecording = false;
        if (demo_started)
        {
            *demo_p++ = demofmt::DEMOMARKER;
            if (FIL_WriteFile(demoname, demobuffer, demo_p - demobuffer))
                CONS_Printf("\2Demo %s recorded\n", demoname);
            else
                CONS_Printf("\2Could not write demo %s\n", demoname);
        }
        Z_Free(demobuffer);
        demobuffer = NULL;
        demo_started = false;
        return true;
        // I_Quit ();
    }

    return false;
}

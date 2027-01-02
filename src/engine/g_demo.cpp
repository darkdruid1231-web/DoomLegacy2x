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
#include "p_hacks.h"
#include "doordelay.h"
#include "p_spec.h"
#include "d_ticcmd.h"
#include "doomdef.h"
#include "g_actor.h"
#include "g_pawn.h"
#include "d_items.h"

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

static int demo_saved_split = -1; // split screen setting before a multiplayer demo

extern bool singletics;

bool timingdemo;     // if true, exit with report on completion
tic_t demostarttime; // for comparative timing purposes

char demoname[32];
bool demorecording;
bool demoplayback;
bool demo_raven; ///< the demo playing is one of the Heretic or Hexen IWAD ones (vanilla format)
byte *demobuffer;
byte *demo_p;
byte *demoend;
bool singledemo; // quit after playing a demo from cmdline


/// A demo of this version is played as vanilla Doom did.  Legacy 1.x used its own rules, and so does -legacydemo, for
/// the tests that compare with it.
static bool VanillaDoomVersion(int version)
{
    static const bool legacy_rules = M_CheckParm("-legacydemo") != 0;
    return game.mode < gm_heretic && version <= 109 && !legacy_rules;
}

bool VanillaDoomDemo()
{
    return demoplayback && VanillaDoomVersion(game.demoversion);
}

/// Lamps, pillars, trees and the like are only 16 high in vanilla Doom, and a barrel is 42.  Doom Legacy gave them the
/// heights they show.  A shot has to fly over them, or hit them, as it did when an old demo was recorded.
static void SetVanillaHeights(bool on)
{
    struct changed_t
    {
        mobjtype_t type = MT_NONE;
        fixed_t own = 0, vanilla = 0; // the height to go back to, and the one it got here
    };
    static std::vector<changed_t> changed;
    for (const changed_t &c : changed)
    {
        ActorInfo *ai = aid[c.type];
        if (ai && ai->height == c.vanilla) // otherwise another game has been loaded
            ai->height = c.own;
    }
    changed.clear();
    if (!on)
        return;

    for (int i = MT_DOOM; i <= MT_DOOM_END; i++)
    {
        ActorInfo *ai = aid[mobjtype_t(i)];
        if (!ai)
            continue;
        const bool scenery = (ai->flags & MF_SOLID) && !(ai->flags & (MF_SHOOTABLE | MF_SPAWNCEILING));
        const fixed_t own = ai->height;
        fixed_t height = own;
        if (i == MT_BARREL)
            height = 42;
        else if (scenery || i == MT_BOSSBRAIN)
            height = 16;
        if (height == own)
            continue;
        changed_t c;
        c.type = mobjtype_t(i);
        c.own = own;
        c.vanilla = height;
        changed.push_back(c);
        ai->height = height;
    }
}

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

    if (version < 109)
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

    SetVanillaHeights(VanillaDoomVersion(version));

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
    // Old-demo bug compatibility (1x G_demo_defaults: sleeping sergeant, move step bug, ...) applies
    // only while an old demo plays; the state before it is restored afterwards.
    {
        static compat::State saved;
        static bool have_saved = false;
        if (version < 129)
        {
            if (!have_saved)
            {
                saved = compat::Get();
                have_saved = true;
            }
            compat::SetFromLegacyDemoVersion(compat::Get(), version);
            compat::SetDemoDefaults(compat::Get(), version);
        }
        else if (have_saved)
        {
            compat::Get() = saved;
            have_saved = false;
        }
        // Heretic and Hexen run without Boom and MBF (compat::SetFamily).  Loading a game asks
        // for the current version, which must not switch them on.
        else if (!(compat::Get().heretic_hexen && version >= LEGACY_VERSION))
            compat::SetFromLegacyDemoVersion(compat::Get(), version);
    }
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
static demofmt::DemoOptions demo_saved_opts; ///< the user's settings, back after the demo
static compat::State demo_saved_compat;
static bool demo_saved;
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
    o.voodoo_mode = voodoo_mode; // 1x g_game.c:3903
    o.instadeath = cv_instadeath.value;
    o.doordelay = delay_ticks_per_sec; // 1x g_game.c:3899 stores the tics per second
    o.monbehavior = cv_monbehavior.value;
    o.monstergravity = cv_monstergravity.value;
    o.weapon_recoil = cv_weapon_recoil.value;
    o.monster_remember = cv_monster_remember.value;
    o.zerotags = cv_zerotag.value;
    o.dropoff = cv_mbf_dropoff.value;
    o.falloff = cv_mbf_falloff.value;
    o.pursuit = cv_mbf_pursuit.value;
    o.staylift = cv_mbf_staylift.value;
    o.avoid_hazard = cv_mbf_monster_avoid_hazard.value;
    o.backing = cv_mbf_monster_backing.value;
    o.help_friend = cv_mbf_help_friend.value;
    o.distfriend = cv_mbf_distfriend.value & 0xFFFF;
    o.monkeys = cv_mbf_monkeys.value;
    o.dogs = cv_mbf_dogs.value;
    o.dog_jumping = cv_mbf_dog_jumping.value;
    o.monsterfriction = cv_monsterfriction.value;
    o.doorstuck = cv_doorstuck.value;
    o.respawnmonsterstime = cv_respawnmonsterstime.value & 0xFFFF;
    o.itemrespawntime = cv_itemrespawntime.value & 0xFFFF;

    unsigned char comp[compat::COMP_TOTAL];
    compat::CompVectorFromState(compat::Get(), comp);
    o.comp_tic = compat::PackCompBits(comp);
}

static void ApplyDemoOptions(const demofmt::DemoOptions &o, int demo_version, bool apply_comp = true)
{
    cv_solidcorpse.Set(o.solidcorpse);
    voodoo_mode = o.voodoo_mode;
    cv_instadeath.Set(o.instadeath);
    delay_ticks_per_sec = doordelay::FromDemo(o.doordelay); // 1x g_game.c:4495
    cv_monbehavior.Set(o.monbehavior);
    cv_monstergravity.Set(o.monstergravity);
    cv_weapon_recoil.Set(o.weapon_recoil);
    cv_monster_remember.Set(o.monster_remember);
    cv_zerotag.Set(o.zerotags);
    cv_mbf_dropoff.Set(o.dropoff);
    cv_mbf_falloff.Set(o.falloff);
    cv_mbf_pursuit.Set(o.pursuit);
    cv_mbf_staylift.Set(o.staylift);
    cv_mbf_monster_avoid_hazard.Set(o.avoid_hazard);
    cv_mbf_monster_backing.Set(o.backing);
    cv_mbf_help_friend.Set(o.help_friend);
    cv_mbf_distfriend.Set(o.distfriend);
    cv_mbf_monkeys.Set(o.monkeys);
    cv_mbf_dogs.Set(o.dogs);
    cv_mbf_dog_jumping.Set(o.dog_jumping);
    cv_monsterfriction.Set(o.monsterfriction);
    cv_doorstuck.Set(o.doorstuck);
    cv_respawnmonsterstime.Set(o.respawnmonsterstime);
    cv_itemrespawntime.Set(o.itemrespawntime);

    if (apply_comp)
    {
        // Boom/MBF compatibility bits. A Legacy demo stores 0 here; applying that
        // vector turns pursuit back on even when the option byte says off.
        unsigned char comp[compat::COMP_TOTAL];
        compat::UnpackCompBits(o.comp_tic, comp);
        compat::ApplyCompVector(compat::Get(), comp, demo_version);
    }

    // 1.48.18 takes these MBF switches from the Legacy demo option bytes. Keep them
    // after the compatibility vector so a zero vector cannot override the recording.
    // Pursuit left on gives the monster a 60-tic threshold when it sees the player,
    // and A_Chase then skips the help-friend roll.
    compat::State &s = compat::Get();
    s.mbf_falloff = o.falloff;
    s.mbf_pursuit = o.pursuit;
    s.mbf_staylift = o.staylift;
    s.mbf_help_friend = o.help_friend;
    s.mbf_monkeys = o.monkeys;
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
        CONS_Message("\2Demo buffer too small for the header.\n");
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
    if (demo_header.format != demofmt::DEMO_FORMAT_2X)
    {
        // 1x walks in half the units of 2x (see tests/parity/README.md, bot ticcmds)
        cmd->forward *= 2;
        cmd->side *= 2;
    }
}

/// A vanilla demo cmd, turned into a 2x ticcmd for the pawn of this player.  The vanilla turn is a
/// delta per tic, 2x wants the absolute angle.
static void VanillaToTiccmd(const demofmt::DemoCmd &d, PlayerInfo *p, ticcmd_t &c)
{
    PlayerPawn *pawn = p ? p->pawn : NULL;
    c.forward = d.forward * 2; // 2x walks with twice the units of 1x
    c.side = d.side * 2;
    c.yaw = short((pawn ? (pawn->yaw >> 16) : 0) + d.angle);
    c.pitch = pawn ? (pawn->pitch >> 16) : 0;
    c.buttons = d.buttons & (demofmt::VBT_ATTACK | demofmt::VBT_USE);
    if (d.buttons & demofmt::VBT_CHANGE)
    {
        int w = demofmt::VanillaWeaponTo2x((d.buttons & demofmt::VBT_WEAPONMASK) >>
                                           demofmt::VBT_WEAPONSHIFT);
        // vanilla P_PlayerThink: fist selects the chainsaw, shotgun the super shotgun (Doom II)
        if (pawn)
        {
            if (w == wp_fist && pawn->weaponowned[wp_chainsaw] &&
                !(pawn->readyweapon == wp_chainsaw && pawn->powers[pw_strength]))
                w = wp_chainsaw;
            if (game.mode == gm_doom2 && w == wp_shotgun && pawn->weaponowned[wp_supershotgun] &&
                pawn->readyweapon != wp_supershotgun)
                w = wp_supershotgun;
        }
        c.buttons |= (w + 1) << ticcmd_t::WEAPONSHIFT;
    }
}

/// Hexen's MaxPlayerMove per class (hexen g_game.c): a full run, forward and sideways alike.
/// 2x takes 100 for a full run, whatever the class (see PlayerPawn::Move).
static const int hexen_run_forward[3] = {60, 50, 45};

static int ScaleToFullRun(int v, int run)
{
    int r = (v * 200 + (v >= 0 ? run : -run)) / (2 * run); // v * 100 / run, rounded
    return r > 100 ? 100 : (r < -100 ? -100 : r);
}

/// Hexen artifact numbers (hexen h2def.h artitype_t) in the 2x item enum.
static int HexenArtifactTo2x(int a)
{
    static const int table[16] = {arti_none,         arti_invulnerability, arti_health,    arti_superhealth,
                                  arti_healingradius, arti_summon,         arti_torch,     arti_pork,
                                  arti_fly,           arti_blastradius,    arti_poisonbag, arti_teleportother,
                                  arti_speed,         arti_boostmana,      arti_boostarmor, arti_teleport};
    if (a < 16)
        return table[a];
    if (a <= 32) // the puzzle items follow in the same order
        return arti_puzzskull + (a - 16);
    return arti_none;
}

void RavenDemoToTiccmd(const demofmt::DemoCmd &d, gamemode_t mode, int pclass, RavenDemoState &st,
                       short facing, ticcmd_t &c)
{
    const bool hexen = (mode == gm_hexen);
    if (pclass < 0 || pclass > 2)
        pclass = 0;

    c = ticcmd_t();
    if (hexen)
    {
        c.forward = ScaleToFullRun(d.forward, hexen_run_forward[pclass]);
        c.side = ScaleToFullRun(d.side, hexen_run_forward[pclass]); // sidemove is thrust like forwardmove
    }
    else
    {
        c.forward = d.forward * 2; // 2x walks with twice the units of 1x, as for Doom
        c.side = d.side * 2;
    }
    c.yaw = short(facing + d.angle);

    // buttons: the same bits as Doom
    c.buttons = d.buttons & (demofmt::VBT_ATTACK | demofmt::VBT_USE);
    if (d.buttons & demofmt::VBT_CHANGE)
    {
        int slot = (d.buttons & demofmt::VBT_WEAPONMASK) >> demofmt::VBT_WEAPONSHIFT;
        int w;
        if (hexen)
            w = wp_hexen + pclass + 3 * (slot & 3); // fighter 0,3,6,9, cleric 1,4,7,10, mage 2,5,8,11
        else
        {
            // heretic: staff, goldwand, crossbow, blaster, skullrod, phoenixrod, mace, gauntlets, beak
            static const int table[9] = {wp_staff,    wp_goldwand, wp_crossbow, wp_blaster, wp_skullrod,
                                         wp_phoenixrod, wp_mace,   wp_gauntlets, wp_beak};
            w = table[slot > 8 ? 0 : slot];
        }
        c.buttons |= (w + 1) << ticcmd_t::WEAPONSHIFT;
    }

    // fly up / down
    int fly = demofmt::RavenFly(d.lookfly);
    if (fly > 0)
        c.buttons |= ticcmd_t::BT_JUMP;
    else if (fly < 0 && fly != demofmt::RAVEN_TOCENTER)
        c.buttons |= ticcmd_t::BT_FLYDOWN;

    // arti: the artifact to use, and Hexen's jump
    if (hexen && (d.arti & demofmt::RAVEN_AFLAG_JUMP))
        c.buttons |= ticcmd_t::BT_JUMP;
    if (!(d.arti & demofmt::RAVEN_AFLAG_SUICIDE))
    {
        int a = d.arti & demofmt::RAVEN_AFLAG_MASK;
        int t = a ? (hexen ? HexenArtifactTo2x(a) : a) : 0; // Heretic's order is the 2x order
        c.item = t ? t + 1 : 0; // ticcmd item is the artifact type + 1 (see PlayerPawn::Think)
    }

    // look: P_PlayerThink of Hexen and Heretic
    int look = demofmt::RavenLook(d.lookfly);
    if (look)
    {
        if (look == demofmt::RAVEN_TOCENTER)
            st.centering = true;
        else
        {
            // a step past +90 or -110 is not taken (p_user.c), it does not stop at the limit
            int next = st.lookdir + 5 * look;
            if (next <= 90 && next >= -110)
                st.lookdir = next;
        }
    }
    if (st.centering)
    {
        if (st.lookdir > 0)
            st.lookdir -= 8;
        else if (st.lookdir < 0)
            st.lookdir += 8;
        if (abs(st.lookdir) < 8)
        {
            st.lookdir = 0;
            st.centering = false;
        }
    }
    // 110 original units are about 33 degrees
    c.pitch = short(angle_t(int(st.lookdir * 0.3 * (double(ANG45) / 45.0))) >> 16);
}

/// Called every game tic from GameInfo::Ticker: feeds the demo into / out of the players' cmds.
/// Returns false when the demo ended (the game was torn down, the map must not tick).
bool GameInfo::RunDemoTic()
{
    if (!demoplayback && !(demorecording && demo_started))
        return true;

    for (int n = 0; n < demofmt::MAX_DEMO_PLAYERS; n++)
    {
        if (demoplayback)
        {
            if (!demo_header.player_in_game[n])
                continue;
            ticcmd_t c;
            if (demo_header.format == demofmt::DEMO_FORMAT_VANILLA)
            {
                demofmt::DemoCmd d;
                // the first tic of the demo: 13 header bytes plus the cmds of the players before this one
                int before = 0;
                for (int m = 0; m < n; m++)
                    if (demo_header.player_in_game[m])
                        before++;
                const bool first_tic = (demo_p - demobuffer) == 13 + 4 * before;
                int r = demofmt::ReadVanillaTic(demo_p, demobuffer + demo_len - demo_p, d);
                if (r <= 0)
                {
                    CheckDemoStatus();
                    return false;
                }
                demo_p += r;
                player_iter_t it = Players.find(n + 1); // player numbers start at 1
                if (it != Players.end())
                {
                    PlayerInfo *who = it->second;
                    VanillaToTiccmd(d, who, c);
                    // 1x builds each demo cmd one tic before it is run: delay it by one tic.
                    static ticcmd_t pending[demofmt::MAX_DEMO_PLAYERS];
                    static short pending_turn[demofmt::MAX_DEMO_PLAYERS];
                    static bool have_pending[demofmt::MAX_DEMO_PLAYERS];
                    if (!have_pending[n] || first_tic)
                    {
                        pending[n] = ticcmd_t();
                        pending_turn[n] = 0;
                        have_pending[n] = true;
                    }
                    const short turn = pending_turn[n];
                    // the delayed cmd keeps the turn relative to the facing now
                    short facing = who->pawn ? short(who->pawn->yaw >> 16) : short(c.yaw - d.angle);
                    ticcmd_t cur = pending[n];
                    cur.yaw = short(facing + turn);
                    if (!who->pawn)
                        who->demo_spawn_turn = turn; // the spawn sets the yaw: turn it then
                    cur.pitch = c.pitch;
                    who->cmd = cur;
                    who->demo_raw_forward = who->demo_raw_side = 0;
                    who->demo_raw_turn = turn;
                    who->demo_raw_turn_valid = true;
                    pending[n] = c;
                    pending_turn[n] = d.angle;
                }
                continue;
            }
            if (demo_header.format == demofmt::DEMO_FORMAT_RAVEN)
            {
                demofmt::DemoCmd d;
                int r = demofmt::ReadRavenTic(demo_p, demobuffer + demo_len - demo_p, d);
                if (r <= 0)
                {
                    CheckDemoStatus();
                    return false;
                }
                demo_p += r;
                player_iter_t it = Players.find(n + 1);
                if (it != Players.end())
                {
                    static RavenDemoState rstate[demofmt::MAX_DEMO_PLAYERS];
                    const bool first_tic =
                        demo_p - demobuffer == (ptrdiff_t)(r + (mode == gm_hexen ? demofmt::RAVEN_HEADER_HEXEN
                                                                                 : demofmt::RAVEN_HEADER_HERETIC));
                    if (first_tic)
                        rstate[n] = RavenDemoState(); // the first tic
                    // Like the Doom path above, the cmd read for a tic is run one tic later (found by
                    // comparing with chocolate-hexen: the player otherwise acts a tic ahead of the world)
                    static demofmt::DemoCmd prev[demofmt::MAX_DEMO_PLAYERS];
                    static bool have_prev[demofmt::MAX_DEMO_PLAYERS];
                    if (!have_prev[n] || first_tic)
                    {
                        prev[n] = demofmt::DemoCmd();
                        have_prev[n] = true;
                    }
                    const demofmt::DemoCmd run = prev[n];
                    prev[n] = d;
                    PlayerPawn *pw = it->second->pawn;
                    short facing = pw ? short(pw->yaw >> 16) : 0;
                    if (!pw)
                        it->second->demo_spawn_turn = run.angle;
                    RavenDemoToTiccmd(run, mode, demo_header.player_class[n], rstate[n], facing, c);
                    it->second->cmd = c;
                    // the exact values, a cmd cannot hold them (Heretic's are exact doubled)
                    it->second->demo_raw_forward = (mode == gm_hexen) ? run.forward : 0;
                    it->second->demo_raw_side = (mode == gm_hexen) ? run.side : 0;
                    it->second->demo_raw_turn = run.angle;
                    it->second->demo_raw_turn_valid = true;
                }
                continue;
            }
            ReadDemoTiccmd(&c, n);
            if (!demoplayback) // ended
                return false;
            player_iter_t it = Players.find(n + 1); // player numbers start at 1
            if (it != Players.end())
            {
                PlayerInfo *who = it->second;
                who->cmd = c;
                who->demo_raw_turn_valid = false;
            }
        }
        else
        {
            player_iter_t it = Players.find(n + 1); // player numbers start at 1
            if (it == Players.end())
                continue;
            WriteDemoTiccmd(&it->second->cmd, n);
            if (!demorecording) // ran out of space
                return true;
        }
    }
    return true;
}

//
// G_PlayDemo
//

void G_DeferedPlayDemo(const char *name)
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
    // when the attract loop asked for the demo, a failure must not leave it waiting forever
    auto fail = [this]() { if (state == GS_INTRO) pagetic = 0; };
    if (Playing())
    {
        CONS_Message("First end the current game.\n");
        fail();
        return;
    }
    if (mapinfo_lump.empty())
    {
        CONS_Message("\2ERROR: no game data (MAPINFO) loaded, cannot start the demo.\n");
        fail();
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
            CONS_Message("\2ERROR: couldn't open file '%s'.\n", filename);
            fail();
            return;
        }
    }

    demofmt::DemoHeader h;
    size_t hn = demofmt::ReadHeader(buf, len, h);
    bool vanilla = false, raven = false;
    if (!hn && mode >= gm_heretic)
    {
        // the demos in the Heretic and Hexen IWADs
        hn = demofmt::ReadRavenHeader(buf, len, mode == gm_hexen, h);
        raven = (hn != 0);
        // the Raven demo header has no such flag: vanilla G_InitNew gives the monster missiles their fast
        // speeds (and A_Chase its fast chase) for the nightmare skill; monsters do not respawn
        if (raven && h.skill == sk_nightmare)
            h.fast = 1;
        // the Raven demo header has no deathmatch flag either: the command line sets it, as it does in vanilla
        if (raven && M_CheckParm("-deathmatch"))
            h.deathmatch = 1;
    }
    if (!hn)
    {
        // the demos in the IWADs are vanilla Doom 1.9 demos
        hn = demofmt::ReadVanillaHeader(buf, len, h);
        vanilla = (hn != 0);
    }
    if (!hn)
    {
        CONS_Message("\2ERROR: '%s' is not a Doom Legacy or vanilla Doom demo (or it is truncated).\n",
                    defdemoname);
        Z_Free(buf);
        fail();
        return;
    }
    if (!vanilla && !raven)
    {
        if (h.demo_version < 120 || h.demo_version > LEGACY_VERSION)
        {
            CONS_Message("\2ERROR: demo version %d is not supported.\n", int(h.demo_version));
            Z_Free(buf);
            fail();
            return;
        }
        if (h.demo_version < LEGACY_VERSION)
            CONS_Message("\2Demo is from an older game version\n");
    }

    // find the map: vanilla demos give a 1-based episode and map, Legacy ones the map number
    int startmap = h.map, startep = h.episode;
    if (vanilla || raven)
    {
        char mapname[16];
        if (mode == gm_doom2 || mode == gm_hexen)
            snprintf(mapname, sizeof(mapname), "MAP%02d", h.map);
        else
            snprintf(mapname, sizeof(mapname), "E%dM%d", h.episode, h.map);
        // -playdemo on the command line runs before any game was started: no map list yet
        if (mapinfo.empty() && Read_MAPINFO() <= 0)
        {
            CONS_Message("\2ERROR: bad MAPINFO lump, cannot start the demo.\n");
            Z_Free(buf);
            fail();
            return;
        }
        MapInfo *mi = FindMapInfo(mapname);
        if (!mi || !mi->found)
        {
            CONS_Message("\2ERROR: the demo needs map %s, which is not available.\n", mapname);
            Z_Free(buf);
            fail();
            return;
        }
        startmap = mi->mapnumber;
        startep = 0;
    }

    // A demo still playing from before would be torn down by SV_SpawnServer/SV_StartGame
    // below, which would free the buffer just loaded: end it first (1x Command_Playdemo_f).
    if (demoplayback)
    {
        // G_TimeDemo() has already set these for the demo being started; 1x stops the old
        // demo in Command_Timedemo_f before it does that.
        const bool timing = timingdemo, single = singletics;
        StopDemo();
        timingdemo = timing;
        singletics = single;
    }

    demobuffer = buf;
    demo_len = len;
    demo_p = buf + hn;
    demo_header = h;
    demo_old.clear();
    demo_old.resize(demofmt::MAX_DEMO_PLAYERS);

    // a demo with several players is played by that many local players (split screen)
    int demo_np = 0;
    for (int i = 0; i < demofmt::MAX_DEMO_PLAYERS; i++)
        if (h.player_in_game[i])
            demo_np++;
    if ((vanilla || raven) && demo_np > 1)
    {
        demo_saved_split = cv_splitscreen.value;
        cv_splitscreen.Set(demo_np - 1);
    }

    // start the game the demo was recorded in
    demo_starting = true;
    bool started = SV_SpawnServer(false);
    if (started)
    {
        // keep the user's settings, the demo sets its own (1x playdemo_save_settings)
        FillDemoOptions(demo_saved_opts);
        demo_saved_compat = compat::Get();
        demo_saved = true;

        Downgrade(h.demo_version);
        if (vanilla || raven)
        {
            // vanilla rules: no Boom/MBF behaviour, and none of the settings 1x added later
            demofmt::DemoOptions vo;
            vo.respawnmonsterstime = demo_saved_opts.respawnmonsterstime;
            vo.itemrespawntime = demo_saved_opts.itemrespawntime;
            ApplyDemoOptions(vo, h.demo_version, false);
        }
        else
            ApplyDemoOptions(h.options, h.demo_version);
        cv_deathmatch.Set(h.deathmatch);
        cv_respawnmonsters.Set(h.respawn);
        cv_fastmonsters.Set(h.fast);
        cv_nomonsters.Set(h.nomonsters);

        if (raven && mode == gm_hexen)
        {
            // every recorded player has a class of its own; the n'th one in the game is the n'th local player
            int n = 0;
            for (int i = 0; i < demofmt::MAX_DEMO_PLAYERS && n < NUM_LOCALPLAYERS; i++)
                if (h.player_in_game[i])
                    LocalPlayers[n++].ptype = 37 + (h.player_class[i] <= 2 ? h.player_class[i] : 0); // fighter, cleric, mage
        }
        demoplayback = true; // before the start, so the first tic is already read from the demo
        demo_raven = raven;
        started = SV_StartGame(skill_t(h.skill), startmap, startep);
    }
    demo_starting = false;

    if (!started)
    {
        demoplayback = false;
        Z_Free(demobuffer);
        demobuffer = NULL;
        fail();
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

// A demo replaces the user's cvars for playback. Put them back so a quit
// does not write the demo's settings into config.cfg.
void GameInfo::RestoreDemoSettings()
{
    // (changing the split screen count removes players: only once the game that has them is gone)
    if (demo_saved_split >= 0 && Players.empty())
    {
        cv_splitscreen.Set(demo_saved_split);
        demo_saved_split = -1;
    }
    if (!demo_saved)
        return;
    ApplyDemoOptions(demo_saved_opts, LEGACY_VERSION, false);
    compat::Get() = demo_saved_compat;
    demo_saved = false;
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

    // give the user their settings back (also before a quit saves config.cfg)
    RestoreDemoSettings();

    // end the demo's game and go back to the intro loop, which continues with the next page
    // (1x G_CheckDemoStatus -> D_AdvanceDemo).  The loop may be held on this page by an open
    // menu, so it must be a page that can be drawn.
    if (currentcluster)
        currentcluster->Finish(0);
    SV_Reset(false);
    if (demo_saved_split >= 0)
    {
        cv_splitscreen.Set(demo_saved_split);
        demo_saved_split = -1;
    }
    SetState(GS_INTRO);
    if (!pagename)
        pagename = "TITLEPIC";
    pagetic = 0;
    paused = false;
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
                CONS_Message("\2Demo %s recorded\n", demoname);
            else
                CONS_Message("\2Could not write demo %s\n", demoname);
        }
        Z_Free(demobuffer);
        demobuffer = NULL;
        demo_started = false;
        return true;
        // I_Quit ();
    }

    return false;
}

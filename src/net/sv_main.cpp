// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: sv_main.cpp 525 2008-01-21 01:07:44Z smite-meister $
//
// Copyright (C) 2004-2007 by DooM Legacy Team.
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
/// \brief Main server code
///
/// Uses OpenTNL

/*
  Masterserver
    -matchmaker between public servers and clients looking for them

  Server (may include local clients)
    -local, no network traffic whatsoever
    -private/LAN, does not announce its existence, just answers to connecting clients
    -public, announces itself to masterserver, keeps sending heartbeat

  Client
    -can look for a server in a specific IP (private), on LAN,
     or ask public server lists from masterserver


legacy -server [-dedicated] [-port XXX]
 startup
 create netint, passwords, set them up
 open console
 read/create levelgraph
 setup first map(s)
 open server, notify master
 before starting game: send heartbeat, don't tick maps
 1: when client joins, send info to all clients, create scope object
 when start condition fulfilled, (lock game), start ticking maps
 when server is closed: make one of the clients new server? / kick clients
 when client disconnects: send info to others, remove pawn/pov, drop relevant items on ground?


legacy -connect IP/LAN [-port XXX]
 startup
 create netint, passwords, set them up
 4: open console/menu, start pinging (several LAN servers? browser like with masterserver)
 2: get server info, connect
 find resources, download if necessary
 send server ping, # of local players, names, teams, colors...
 1: server validates these (all may change)
 setup map, partial spawn
 start ghosting, scopeobj can be either pov (rider, fixed) or the actual pawn (free spectator)
 game starts, spawn the pawn
 when connection is lost: try to renegotiate using the same IP/signatures...
 3: if unable to renegotiate, open menu (destroy old game data)


legacy [no autostart]
 setup, netint, console, menu
 3: multiplayer menu
  client: search LAN 4:, connect masterserver, connect ip
  server: start server, load game, stop server

 singleplayer menu: server with local players, not a netgame



Net tasks: (ghost, rpc, netevent, info packet, raw packet)
 - player info (ghost?, rpc) name color skin autoaim?
 - add/drop player?
 - server info (ghost?, rpc)
 - game object data (ghost)
 - player input (?)
 - hud messages
 - score
 - file transfer (?)


In future, do dll mods like this:
polymorph Map, PlayerInfo? (and Actor descendants, of course)
Have polymorphed class GameType which creates these into GameInfo containers
 */

#include "i_pad.h"
#include "headless.h"
#include "m_random.h"
#include <vector>

#include "command.h"
#include "console.h"
#include "cvars.h"
#include "doordelay.h"
#include "p_hacks.h"
#include "p_spec.h"
#include "doomdef.h"
#include "turbo.h"
void G_SetTurbo(int scale); // engine/g_input.cpp

#include "d_event.h"

#include "g_game.h"
#include "g_level.h"
#include "g_map.h"
#include "g_mapinfo.h"
#include "g_pawn.h"
#include "g_player.h"
#include "g_type.h"

#include "n_interface.h"
#include "n_mserv.h"
#include "n_netfil.h"
#include "n_netrepair.h"
#include "n_netwait.h"
#include "netserver.h"
#include "b_bot.h"

#include "m_menu.h"

#include "i_system.h"
#include "m_argv.h"
#include "r_data.h"
#include "sounds.h"

#include "w_wad.h"
#include "compat.h"
#include "monsterinfight.h"
#include "z_zone.h"

// using namespace TNL;  // Removed to avoid std conflicts

#define DEFAULT_PORT 5029;

//========================================================================
//        Server consvars
//========================================================================


#define MS_PORT "28910"
consvar_t cv_masterserver = {"masterserver", netserver::DEFAULT_MASTER, CV_SAVE, NULL}; // mserv.c:245
// 1.x has these, and here they do nothing
static std::array<consvar_t, 2> cv_idle = {
    {{"playdemospeed", "0", 0, CV_Unsigned}, {"netstat", "0", 0, CV_OnOff}}};

// server info, under the names 1x uses (mserv.c:244, d_clisrv.c:3627); the 2x names that were
// used before are kept as commands that set the new variables, so old config files still work
// d_clisrv.c:391
std::array<consvar_t, 3> cv_servers = {
    {{"server1", "192.168.1.255", CV_SAVE, NULL}, {"server2", "", CV_SAVE, NULL}, {"server3", "", CV_SAVE, NULL}}};
consvar_t cv_publicserver = {"sv_public", "No", CV_SAVE, CV_YesNo};
consvar_t cv_servername = {"sv_name", "Doom Legacy server", CV_SAVE, NULL};
consvar_t cv_allownewplayers = {"sv_allownewplayers", "1", 0, CV_OnOff};
static const CV_PossibleValue_t maxplayers_cons_t[] = {
    {netserver::MIN_MAXPLAYERS, "MIN"}, {netserver::MAX_MAXPLAYERS, "MAX"}, {0, NULL}};

/// The game's own limit follows the cvar.  Players already in the game stay: like in 1x the
/// limit only decides who may join (d_clisrv.c:4466).
static void MaxPlayers_OnChange()
{
    game.maxplayers = cv_maxplayers.value;
}
consvar_t cv_maxplayers = {"sv_maxplayers", "32", CV_NETVAR | CV_CALL, maxplayers_cons_t,
                           MaxPlayers_OnChange};

static void Legacy_Set(consvar_t &cv)
{
    if (COM.Argc() < 2)
        CONS_Printf("%s is %s (old name of %s)\n", COM.Argv(0), cv.str, cv.name);
    else
        cv.Set(COM.Argv(1));
}
static void Legacy_servername() { Legacy_Set(cv_servername); }
static void Legacy_publicserver() { Legacy_Set(cv_publicserver); }
static void Legacy_allownewplayers() { Legacy_Set(cv_allownewplayers); }
static void Legacy_maxplayers() { Legacy_Set(cv_maxplayers); }

// game rules
static const CV_PossibleValue_t teamplay_cons_t[] = {{0, "Off"}, {1, "Color"}, {2, "Skin"}, {3, "Sides"}, {4, NULL}};
static const CV_PossibleValue_t deathmatch_cons_t[] = {{0, "Coop"}, {1, "1"}, {2, "2"}, {3, "3"}, {0, NULL}};
static const CV_PossibleValue_t fraglimit_cons_t[] = {{0, "MIN"}, {1000, "MAX"}, {0, NULL}};
static const CV_PossibleValue_t exitmode_cons_t[] = {
    {0, "no"}, {1, "any"}, {2, "personal"}, {3, "all"}, {4, NULL}};

void TeamPlay_OnChange();
void Deathmatch_OnChange();
void FragLimit_OnChange();
void TimeLimit_OnChange();
void FastMonster_OnChange();
void MonBehavior_OnChange();
void ExitMode_OnChange();
static void AllowTurbo_OnChange();
static void ZeroTag_OnChange();
static void MBF_OnChange();
static void Friend_OnChange();

consvar_t cv_deathmatch = {
    "deathmatch", "0", CV_NETVAR | CV_NOINIT | CV_CALL, deathmatch_cons_t, Deathmatch_OnChange};
consvar_t cv_teamplay = {"teamplay", "0", CV_NETVAR | CV_CALL, teamplay_cons_t, TeamPlay_OnChange};
consvar_t cv_teamdamage = {"teamdamage", "0", CV_NETVAR, CV_OnOff};
consvar_t cv_hiddenplayers = {"hiddenplayers", "0", CV_NETVAR, CV_YesNo};
consvar_t cv_exitmode = {"exitmode", "1", CV_NETVAR | CV_CALL, exitmode_cons_t, ExitMode_OnChange};
// 1x p_fab.c:54: door and platform delay control.
static const CV_PossibleValue_t doordelay_cons_t[] = {{0, "0.9x Fast"}, {1, "Normal"},   {2, "1.2x Slow"},
                                         {3, "1.6x Slow"}, {4, "2x Slow"}, {5, "3x Slow"},
                                         {0, NULL}};
static void DoorDelay_OnChange()
{
    delay_ticks_per_sec = doordelay::TicksPerSec(cv_doordelay.value);
}
consvar_t cv_doordelay = {"doordelay", "1", CV_NETVAR | CV_CALL | CV_SAVE, doordelay_cons_t,
                          DoorDelay_OnChange};
// 1x g_game.c:583: jumping is allowed, default on.
consvar_t cv_allowjump = {"allowjump", "1", CV_NETVAR, CV_YesNo};
// 1x g_game.c:554: pickup flash of the screen palette.
static const CV_PossibleValue_t pickupflash_cons_t[] = {{0, "Off"}, {1, "Status"}, {2, "Half"}, {3, "Vanilla"}, {0, NULL}};
consvar_t cv_pickupflash = {"pickupflash", "1", CV_SAVE, pickupflash_cons_t};
// 1x g_game.c:619: tired run and drown (ENABLE_TIRED_RUN).
static const CV_PossibleValue_t tired_cons_t[] = {{0, "Off"}, {1, "easy"}, {2, "half"}, {3, "med"}, {4, "heavy"}, {0, NULL}};
static const CV_PossibleValue_t drown_cons_t[] = {{0, "Off"}, {1, "Legacy"}, {2, "Boom"}, {0, NULL}};
consvar_t cv_tired_run = {"tiredrun", "0", CV_SAVE | CV_NETVAR, tired_cons_t};
consvar_t cv_drown = {"drown", "0", CV_SAVE | CV_NETVAR, drown_cons_t};
// 1x r_main.c:300: invulnerability colormap on the sky, Vanilla keeps the sky unchanged.
static const CV_PossibleValue_t invul_skymap_cons_t[] = {{0, "Vanilla"}, {1, "Boom"}, {0, NULL}};
static void InvulSkymap_OnChange()
{
    compat::Get().invul_skymap = cv_invul_skymap.value;
}
consvar_t cv_invul_skymap = {"invul_skymap", "1", CV_SAVE | CV_CALL, invul_skymap_cons_t,
                             InvulSkymap_OnChange};
// 1x r_main.c:271 boomcolormap: how the colormaps of Boom deep water (linedef 242) are shown.
static const CV_PossibleValue_t boom_colormap_cons_t[] = {{0, "Sector visible"}, {1, "Boom visible"},
                                             {2, "Boom normal"}, {3, "Boom detect"}, {0, NULL}};
consvar_t cv_boom_colormap = {"boomcolormap", "1", CV_SAVE, boom_colormap_cons_t};
// 1x g_game.c:588: exit lines, boss deaths and the E1M8 damage floor only end the level when set.
// 1x p_fab.c:70: voodoo doll insta-death and voodoo mode.
static const CV_PossibleValue_t instadeath_cons_t[] = {{0, "Die"}, {1, "Damage"}, {2, "Zap"}, {0, NULL}};
consvar_t cv_instadeath = {"instadeath", "0", CV_SAVE | CV_NETVAR, instadeath_cons_t};
static const CV_PossibleValue_t voodoo_mode_cons_t[] = {
    {0, "Vanilla"}, {1, "Multispawn"}, {2, "Target"}, {3, "Auto"}, {0, NULL}};
static void VoodooMode_OnChange()
{
    voodoo_mode = cv_voodoo_mode.value;
}
consvar_t cv_voodoo_mode = {"voodoo_mode", "3", CV_CALL | CV_SAVE | CV_NETVAR, voodoo_mode_cons_t,
                            VoodooMode_OnChange};
consvar_t cv_allowexitlevel = {"allowexitlevel", "1", CV_NETVAR, CV_YesNo};
consvar_t cv_allowturbo = {"allowturbo", "0", CV_NETVAR | CV_CALL, CV_YesNo, AllowTurbo_OnChange};
consvar_t cv_intermission = {"intermission", "1", CV_NETVAR, CV_OnOff};
// netgames: seconds until the next level comes without everyone's vote (0: wait for everyone)
consvar_t cv_intermissiontime = {"intermissiontime", "15", CV_NETVAR, CV_Unsigned};
consvar_t cv_fraglimit = {
    "fraglimit", "0", CV_NETVAR | CV_CALL | CV_NOINIT, fraglimit_cons_t, FragLimit_OnChange};
// capture the flag, in a deathmatch of blue against red on a map with flags
consvar_t cv_ctf = {"ctf", "0", CV_NETVAR, CV_OnOff};
consvar_t cv_capturelimit = {"capturelimit", "5", CV_NETVAR, CV_Unsigned}; // 0: no limit
consvar_t cv_flagreturn = {"flagreturn", "20", CV_NETVAR, CV_Unsigned};    // seconds on the floor
// domination: posts instead of flags, on any map
static const CV_PossibleValue_t domposts_cons_t[] = {{2, "MIN"}, {dom::MOST, "MAX"}, {0, NULL}};
static const CV_PossibleValue_t domtake_cons_t[] = {{0, "MIN"}, {30, "MAX"}, {0, NULL}};
consvar_t cv_domination = {"domination", "0", CV_NETVAR, CV_OnOff};
consvar_t cv_domscore = {"domscore", "100", CV_NETVAR, CV_Unsigned}; // 0: no limit
consvar_t cv_domposts = {"domposts", "3", CV_NETVAR, domposts_cons_t};
consvar_t cv_domtake = {"domtake", "2", CV_NETVAR, domtake_cons_t}; // seconds in the ring
// assault: goals on the way to the exit, for one side after the other
static const CV_PossibleValue_t assaultgoals_cons_t[] = {{1, "MIN"}, {assault::MOST, "MAX"}, {0, NULL}};
static const CV_PossibleValue_t assaulttake_cons_t[] = {{1, "MIN"}, {60, "MAX"}, {0, NULL}};
static const CV_PossibleValue_t assaultready_cons_t[] = {{1, "MIN"}, {120, "MAX"}, {0, NULL}};
static const CV_PossibleValue_t assaultregroup_cons_t[] = {{0, "MIN"}, {60, "MAX"}, {0, NULL}};
static const CV_PossibleValue_t assaulttime_cons_t[] = {{1, "MIN"}, {10, "MAX"}, {0, NULL}};
static const CV_PossibleValue_t assaultwait_cons_t[] = {{0, "MIN"}, {30, "MAX"}, {0, NULL}};
static const CV_PossibleValue_t assaultarms_cons_t[] = {{assault::CLASSIC, "Classic"}, {assault::SUPPLIES, "Supplies"},
                                                        {assault::SHOTGUN, "Shotgun"}, {assault::KEEP, "Keep"}, {0, NULL}};
consvar_t cv_assault = {"assault", "0", CV_NETVAR, CV_OnOff};
consvar_t cv_assaultgoals = {"assaultgoals", "3", CV_NETVAR, assaultgoals_cons_t}; // where the level marks none
consvar_t cv_assaulttake = {"assaulttake", "20", CV_NETVAR, assaulttake_cons_t};   // seconds in the ring, alone
consvar_t cv_assaultready = {"assaultready", "20", CV_NETVAR, assaultready_cons_t}; // seconds behind the gate
consvar_t cv_assaultregroup = {"assaultregroup", "20", CV_NETVAR, assaultregroup_cons_t}; // seconds between a goal and the next
consvar_t cv_assaulttime = {"assaulttime", "2", CV_NETVAR, assaulttime_cons_t};    // minutes for each goal
consvar_t cv_assaultwait = {"assaultwait", "12", CV_NETVAR, assaultwait_cons_t};   // seconds until who fell comes back
consvar_t cv_assaultarms = {"assaultarms", "0", CV_NETVAR, assaultarms_cons_t};    // what one comes back with
consvar_t cv_timelimit = {
    "timelimit", "0", CV_NETVAR | CV_CALL | CV_NOINIT, CV_Unsigned, TimeLimit_OnChange};

consvar_t cv_jumpspeed = {"jumpspeed", "6", CV_NETVAR | CV_FLOAT};
consvar_t cv_fallingdamage = {"fallingdamage", "0", CV_NETVAR, CV_Unsigned};
consvar_t cv_allowrocketjump = {"allowrocketjump", "0", CV_NETVAR, CV_YesNo};
consvar_t cv_allowautoaim = {"allowautoaim", "1", CV_NETVAR, CV_YesNo};
consvar_t cv_allowmlook = {"allowfreelook", "1", CV_NETVAR, CV_YesNo};
consvar_t cv_allowpause = {"allowpause", "1", CV_NETVAR, CV_YesNo};

consvar_t cv_itemrespawn = {"respawnitem", "0", CV_NETVAR, CV_OnOff};
consvar_t cv_itemrespawntime = {"respawnitemtime", "30", CV_NETVAR, CV_Unsigned};
consvar_t cv_respawnmonsters = {"respawnmonsters", "0", CV_NETVAR, CV_OnOff};
consvar_t cv_respawnmonsterstime = {"respawnmonsterstime", "12", CV_NETVAR, CV_Unsigned};
consvar_t cv_fragsweaponfalling = {"fragsweaponfalling", "0", CV_NETVAR, CV_OnOff};
consvar_t cv_bodyqueue_size = {"bodyqueue_size", "32", CV_NETVAR, CV_Unsigned};
consvar_t cv_bodyqueue_monsters = {"bodyqueue_monsters", "0", CV_NETVAR, CV_YesNo};

consvar_t cv_gravity = {"gravity", "1", CV_NETVAR | CV_FLOAT | CV_ANNOUNCE};
consvar_t cv_nomonsters = {"nomonsters", "0", CV_NETVAR, CV_OnOff};
consvar_t cv_fastmonsters = {
    "fastmonsters", "0", CV_NETVAR | CV_CALL, CV_OnOff, FastMonster_OnChange};
consvar_t cv_solidcorpse = {"solidcorpse", "0", CV_NETVAR, CV_OnOff};
consvar_t cv_voodoodolls = {"voodoodolls", "1", CV_NETVAR, CV_OnOff};
// DarkWolf95: Monster Behavior (1x p_enemy.c:205-232).  Values are saved in demos, do not renumber.
static const CV_PossibleValue_t monbehavior_cons_t[] = {
    {0, "Normal"},      {1, "Coop"},        {8, "No Infight"},         {2, "Infight"},
    {6, "Full Infight"}, {3, "Force Coop"}, {5, "Force No Infight"}, {4, "Force Infight"},
    {7, "Force Full Infight"}, {0, NULL}};
consvar_t cv_monbehavior = {
    "monsterbehavior", "0", CV_NETVAR | CV_SAVE | CV_CALL, monbehavior_cons_t, MonBehavior_OnChange};
// Infight settings as monsterinfight::Infight values; the DeHackEd input is kept apart.
unsigned char monster_infight = monsterinfight::INFT_infight;
unsigned char monster_infight_deh = monsterinfight::INFT_none;

/// 1x CV_monster_OnChange (p_enemy.c:588): resolve the cvar and DeHackEd settings.
void MonBehavior_OnChange()
{
    monster_infight = monsterinfight::Resolve(cv_monbehavior.value, monster_infight_deh);
}

/// The level may ask for peace among its monsters.  What the player or a DeHackEd patch says goes first.
void P_LevelInfighting(const MapInfo *info)
{
    MonBehavior_OnChange();
    if (info->noinfighting && cv_monbehavior.value == monsterinfight::MB_NORMAL &&
        monster_infight_deh == monsterinfight::INFT_none)
        monster_infight = monsterinfight::INFT_coop;
}

// 1x p_enemy.c:475: Boom monsters_remember, default on, netvar+saved.
// 1x g_game.c:625: DoomLegacy telecontrol, monster behaviour at teleporters.
static const CV_PossibleValue_t tele_control_cons_t[] = {
    {0, "Norm"},     {1, "easy2"},    {2, "easy1"},    {3, "any"},      {4, "hard1"},
    {5, "hard2"},    {6, "stun2"},    {7, "stun4"},    {8, "stun6"},    {9, "rate2"},
    {10, "rate4"},   {11, "rate6"},   {12, "scatter1"}, {13, "scatter2"}, {14, "scatter3"},
    {15, "scatter4"}, {16, "dup25"},  {17, "dup40"},   {18, "dup60"},   {0, NULL}};
consvar_t cv_tele_control = {"telecontrol", "0", CV_NETVAR | CV_SAVE, tele_control_cons_t};
// 1x g_game.c:580: Boom weapon recoil, default off, saved + netvar.
consvar_t cv_weapon_recoil = {"weaponrecoil", "0", CV_NETVAR | CV_SAVE, CV_OnOff};
consvar_t cv_monster_remember = {"mon_remember", "1", CV_NETVAR | CV_SAVE, CV_OnOff};
// 1x p_spec.c: zerotag 0/1, default 1, netvar+saved.
consvar_t cv_zerotag = {"zerotag", "1", CV_NETVAR | CV_SAVE | CV_CALL, CV_OnOff, ZeroTag_OnChange};

static void ZeroTag_OnChange()
{
    compat::Get().zerotags = cv_zerotag.value;
}

// MBF controls (1x p_enemy.c:479-507). The cvars feed compat::Get().
static const CV_PossibleValue_t dropoff_cons_t[] = {{0, "Off"}, {1, "On"}, {2, "Auto"}, {0, NULL}};
consvar_t cv_mbf_dropoff = {
    "dropoff", "1", CV_NETVAR | CV_SAVE | CV_CALL, dropoff_cons_t, MBF_OnChange};
consvar_t cv_mbf_falloff = {"falloff", "1", CV_NETVAR | CV_SAVE | CV_CALL, CV_OnOff, MBF_OnChange};
consvar_t cv_mbf_pursuit = {"pursuit", "0", CV_NETVAR | CV_SAVE | CV_CALL, CV_OnOff, MBF_OnChange};
consvar_t cv_mbf_staylift = {"staylift", "1", CV_NETVAR | CV_SAVE | CV_CALL, CV_OnOff, MBF_OnChange};
static const CV_PossibleValue_t mongravity_cons_t[] = {{0, "Off"}, {1, "MBF"}, {2, "On"}, {0, NULL}};
consvar_t cv_monstergravity = {"monstergravity", "2", CV_NETVAR | CV_SAVE, mongravity_cons_t};
consvar_t cv_mbf_monster_avoid_hazard = {"mon_avoidhazard", "1", CV_NETVAR | CV_SAVE, CV_OnOff};
consvar_t cv_mbf_monster_backing = {"mon_backing", "0", CV_NETVAR | CV_SAVE, CV_OnOff};
consvar_t cv_mbf_help_friend = {
    "helpfriend", "1", CV_NETVAR | CV_SAVE | CV_CALL, CV_OnOff, MBF_OnChange};
consvar_t cv_mbf_monkeys = {"monkeys", "0", CV_NETVAR | CV_SAVE | CV_CALL, CV_OnOff, MBF_OnChange};
static const CV_PossibleValue_t dogs_cons_t[] = {{0, "MIN"}, {9, "MAX"}, {0, NULL}};
static const CV_PossibleValue_t slow_react_cons_t[] = {{0, "MIN"}, {15, "MAX"}, {0, NULL}};
// 1x p_enemy.c:164: slow_react, idle monster reaction delay.
consvar_t cv_slow_react = {"slow_react", "0", CV_NETVAR | CV_SAVE, slow_react_cons_t};
// 1x p_enemy.c ENABLE_HOSTAGE: hostages added per map (percent of the monsters) and their behaviour.
static const CV_PossibleValue_t add_hostage_cons_t[] = {{0, "MIN"}, {10, "MAX"}, {0, NULL}};
consvar_t cv_add_hostage = {"add_hostage", "0", CV_NETVAR | CV_SAVE, add_hostage_cons_t};
static const CV_PossibleValue_t hostage_action_cons_t[] = {
    {0, "Bystander"}, {1, "Work"}, {2, "Escape"}, {3, "Rescue"}, {0, NULL}};
consvar_t cv_hostage_action = {"hostage_action", "0", CV_NETVAR | CV_SAVE, hostage_action_cons_t};
consvar_t cv_mbf_dogs = {"dogs_cnt", "0", CV_NETVAR | CV_SAVE, dogs_cons_t};
static const CV_PossibleValue_t dogjump_cons_t[] = {{0, "Off"}, {1, "On"}, {4, "Extra"}, {0, NULL}};
consvar_t cv_mbf_dog_jumping = {"dogjump", "1", CV_NETVAR | CV_SAVE, dogjump_cons_t};
static const CV_PossibleValue_t monsterfriction_cons_t[] = {
    {0, "None"}, {1, "MBF"}, {2, "Momentum"}, {3, "Heretic"}, {20, "Normal"}, {0, NULL}};
consvar_t cv_monsterfriction = {"monsterfriction", "2", CV_NETVAR | CV_SAVE, monsterfriction_cons_t};
static const CV_PossibleValue_t doorstuck_cons_t[] = {{0, "None"}, {1, "MBF"}, {2, "Boom"}, {0, NULL}};
consvar_t cv_doorstuck = {"doorstuck", "2", CV_NETVAR | CV_SAVE, doorstuck_cons_t};
consvar_t cv_mbf_distfriend = {"distfriend", "128", CV_NETVAR | CV_SAVE, CV_Unsigned};

static const CV_PossibleValue_t enable_friend_cons_t[] = {
    {0, "Off"}, {1, "On"}, {2, "MBF"}, {3, "Auto"}, {0, NULL}};
consvar_t cv_enable_friend = {
    "enable_friend", "2", CV_NETVAR | CV_SAVE | CV_CALL, enable_friend_cons_t, Friend_OnChange};

// 1x g_game.c friend_OnChange
static void Friend_OnChange()
{
    compat::State &s = compat::Get();
    s.enable_friend = cv_enable_friend.value;
    switch (cv_enable_friend.value)
    {
        case 0: s.friend_enabled = 0; break;
        case 2: s.friend_enabled = s.mbf; break;
        default: s.friend_enabled = 1; break; // On, Auto
    }
}

static void MBF_OnChange()
{
    compat::State &s = compat::Get();
    s.mbf_falloff = cv_mbf_falloff.value;
    s.mbf_pursuit = cv_mbf_pursuit.value;
    s.mbf_staylift = cv_mbf_staylift.value;
    s.mbf_help_friend = cv_mbf_help_friend.value;
    s.mbf_monkeys = cv_mbf_monkeys.value;
}

void TeamPlay_OnChange()
{
    // 1x d_netcmd.c TeamPlay_OnChange: the team names follow the mode (color or skin).
    if (game.server && game.netgame && game.net)
        game.net->SV_SendRoster(); // everybody learns who plays for which side
    else
        game.GiveSides();
}

void Deathmatch_OnChange()
{
    int value = cv_deathmatch.value;

    // dm 1: original weapons are respawned at start, stay when picked up, yield 2.5*ammo (because
    // ammo does not respawn...) dm 2: items respawn, also original weapons are removed when picked
    // up dm 3: items respawn, original weapons are respawned at start, stay when picked up

    // give all keys to all players
    if (value)
    {
        GameInfo::player_iter_t t = game.Players.begin();
        for (; t != game.Players.end(); t++)
        {
            PlayerInfo *p = t->second;
            if (p && p->pawn)
                p->pawn->keycards = it_allkeys;
        }
    }

    if (value >= 2)
        cv_itemrespawn.Set(1);
    else
        cv_itemrespawn.Set(0);

    if (value == 1 || value == 3)
    {
        GameInfo::mapinfo_iter_t t = game.mapinfo.begin();
        for (; t != game.mapinfo.end(); t++)
        {
            MapInfo *p = t->second;
            if (p && p->me)
                p->me->RespawnWeapons();
        }
    }
}

void FragLimit_OnChange()
{
    if (cv_fraglimit.value > 0)
    {
        cv_exitmode.Set(0); // no exit
    }
}

void TimeLimit_OnChange()
{
    if (cv_timelimit.value)
        CONS_Message("Levels will end after %d minute(s).\n", cv_timelimit.value);
    else
        CONS_Message("Time limit disabled\n");
}

// 1x g_game.c:1476: turbo off in a netgame means turbo 100 again
static void AllowTurbo_OnChange()
{
    if (turbo::ResetOnAllowChange(cv_allowturbo.value, game.netgame))
        G_SetTurbo(100);
}

void ExitMode_OnChange()
{
    if (cv_exitmode.value == 3)
        cv_intermission.Set(0);
    else
        cv_intermission.Set(1);
}

//========================================================================
//    Main server code
//========================================================================

// defined in cl_main.cpp
void CL_SendTiccmds();

void GameInfo::TryRunTics(tic_t elapsed)
{
    extern bool singletics;

    // max time step
    if (elapsed > TICRATE / 7)
    {
        if (server)
            elapsed = 1;
        else
            elapsed = TICRATE / 7;
    }

    if (singletics)
        elapsed = 1;

    if (elapsed >= 1)
        COM.BufExecute(); // process command buffer

    I_GetEvent();

    if (!dedicated)
    {
        Menu::Ticker();
        con.Ticker();

        // translate inputs (keyboard/mouse/joystick) into a ticcmd
        for (int i = 0; i < NUM_LOCALPLAYERS; i++)
        {
            LocalPlayers[i].GetInput(elapsed);
        }

        headless::StampNetMove();

        // Between two levels of a netgame fire and use vote to skip (GameInfo::SkipVote).  A
        // button still held from the level does not count until it has been let go.
        for (int i = 0; i < NUM_LOCALPLAYERS; i++)
        {
            LocalPlayerInfo &lp = LocalPlayers[i];
            if (!lp.info)
                continue;
            const int vote = ticcmd_t::BT_ATTACK | ticcmd_t::BT_USE;
            if (!netgame || (state != GS_INTERMISSION && state != GS_FINALE))
                lp.wait_release = true;
            else if (!(lp.info->cmd.buttons & vote))
                lp.wait_release = false;
            else if (lp.wait_release)
                lp.info->cmd.buttons &= ~vote;
        }

        // Send ticcmds to server (client only)
        if (!server)
            CL_SendTiccmds();
    }

    else
    {
        headless::StampNetMove(); // paces a headless server between two levels

        // a dedicated server has no human players, but its bots must still think
        for (int i = NUM_LOCALHUMANS; i < NUM_LOCALPLAYERS; i++)
            LocalPlayers[i].GetInput(elapsed);
    }

    headless::PostKeys();
    if (!dedicated)
        I_PadTicker(elapsed);

    D_ProcessEvents(); // read control events, feed them to responders

    // get packets? (maybe connection is lost...)

    // queue ticcmds to server_con equipped with delta_t's (elapsed)
    // try resending them a few times until we get confirmation of arrival from server

    // run client simulation/server simulation

    net->Update();

    // Lockstep: a client runs a level tic only when the server's packet for it arrives
    // (CL_HandleTic, from net->Update above).
    while (elapsed-- > 0)
        if ((server && !(net && net->MigrationWaiting())) ||
            (!server && state != GS_LEVEL && !(netgame && (state == GS_INTERMISSION || state == GS_FINALE))))
            Ticker();
}

/// is there a game running?
bool GameInfo::Playing()
{
    // A demo plays in GS_LEVEL like a real game, but it is not one: the menu must not answer
    // "already playing" for it, and a new game may replace it (1x: Game_Playing() is
    // serverrunning/connected, which a demo never sets).
    return (state > GS_INTRO) && !demoplayback;
    // return (net->netstate == LNetInterface::CL_Connected);
}

/// Close net connections, delete players, clear game status.
/// After this you are not Playing().
void GameInfo::SV_Reset(bool clear_mapinfo)
{
    // net does not exist yet when I_Quit runs because SDL failed to start
    if (net)
        net->SV_Reset(); // disconnect clients etc.

    ClearPlayers();

    if (clear_mapinfo)
        Clear_mapinfo_clustermap();

    // clear teams?
    SV_ResetScripting();

    // reset gamestate?
    SetState(GS_NULL);
    server = true;
    netgame = false;
    multiplayer = cv_splitscreen.value;

    CONS_Debug(dbg::CAT_NET, "--- Server reset ---\n");
}

/// Resets and initializes the server.
/// Sets up the game if given a valid MAPINFO lump.
/// If given a negative lump number, does not read any MAPINFO (for loading games).
bool GameInfo::SV_SpawnServer(bool force_mapinfo)
{
    // A demo that is still playing runs in GS_LEVEL: the new server replaces it instead of
    // letting it feed its ticcmds into the new game (1x SV_SpawnServer calls D_DisableDemo).
    // PlayDemo() stops an earlier demo before it gets here and sets demo_starting, so
    // starting a demo is not affected.
    if (demoplayback && !demo_starting)
        StopDemo();

    if (Playing())
    {
        I_Error("Tried to spawn a server while playing.\n");
        return false;
    }

    CONS_Debug(dbg::CAT_NET, "Starting a server.\n");

    if (force_mapinfo || mapinfo.empty())
    {
        SV_Reset(true);
        if (Read_MAPINFO() <= 0)
        {
            CONS_Printf(" Bad MAPINFO lump.\n");
            return false;
        }
    }
    else
        SV_Reset(false); // keep current MAPINFO data

    ReadResourceLumps(); // SNDINFO etc.
    return true;
}

void P_InitSwitchList();

/// reads some lumps affecting the game behavior
void GameInfo::ReadResourceLumps()
{
    // read these lumps _after_ MAPINFO but not separately for each map
    // The sound list is read with sound off too, as the game still starts sounds by number.
    // The sound sequences are only played, so they are left out.
    extern bool nosound;
    S_ClearSounds();
    int n = fc.Size();
    for (int i = 0; i < n; i++)
    {
        // cumulative reading
        S_Read_SNDINFO(fc.FindNumForNameFile("SNDINFO", i));
        if (!nosound)
            S_Read_SNDSEQ(fc.FindNumForNameFile("SNDSEQ", i));
    }

    G_DecorateSounds();

    if (!nosound && cv_precachesound.value)
        S_PrecacheSounds();

    // set switch texture names/numbers, read "SWITCHES" lump
    P_InitSwitchList();
}

void GameInfo::SV_SetServerState(bool open)
{
    if (open)
    {
        net->SV_Open(false);
        netgame = multiplayer = true;
    }
    else
    {
        net->SV_Close();
        netgame = multiplayer = false;
    }
}

/// starts or restarts the game. assumes that we have set up the clustermap.
bool GameInfo::SV_StartGame(skill_t sk, int mapnumber, int ep)
{
    if (clustermap.empty() || mapinfo.empty())
        return false;

    // A demo drives its own game start (PlayDemo sets demo_starting).  Any other start is a
    // real game replacing a demo that is still playing: end it, or its ticcmds would keep
    // driving the new game (1x G_DeferedInitNew: D_DisableDemo before the new game).
    if (demoplayback && !demo_starting)
        StopDemo();

    CONS_Debug(dbg::CAT_GAME, "Starting a game\n");

    // close and reset open maps, if any, release and reset players
    if (currentcluster)
        currentcluster->Finish(0);

    for (player_iter_t i = Players.begin(); i != Players.end(); i++)
        i->second->Reset(true, true);
    ClearTeamScores();
    // TODO need we nuke pawns too?

    initial_map = FindMapInfo(mapnumber);
    initial_ep = ep;
    if (!initial_map)
        initial_map = episodes[0]->minfo;

    if (initial_map)
        currentcluster = FindCluster(initial_map->cluster);
    else
        currentcluster = NULL;

    skill = sk;

    // set cvars
    if (skill == sk_nightmare)
    {
        cv_respawnmonsters.Set(1);
        cv_fastmonsters.Set(1);
    }
    else
    {
        cv_respawnmonsters.Set(0);
        cv_fastmonsters.Set(0);
    }

    cv_deathmatch.Set(0);
    cv_timelimit.Set(0);
    cv_fraglimit.Set(0);
    cv_ctf.Set(0);
    cv_domination.Set(0);
    cv_assault.Set(0);

    SV_ResetScripting();

    // 1x g_game.c:3181 G_InitNew: every new game starts the RNG at index 0
    M_ClearRandom();
    headless::OnGameStart();

    // 1x D_WaitPlayer_Setup: a netgame waits for its players before it starts
    if (NetWait_Begin())
        return true;

    SV_FinishStartGame();
    return true;
}

void GameInfo::SV_FinishStartGame()
{
    if (!dedicated)
        CL_StartGame();

    paused = false;
    SetState(GS_LEVEL);

    // the clients start the same game
    if (server && net)
        net->SV_SendGameStart();

    // 1x g_game.c:1595: the server adds the bots when the players have taken their slots
    if (server)
        B_RegulateBots(cv_bots.value);

    // a demo requested with -record/record starts with the game
    if (demorecording && !demoplayback && !netgame)
        BeginRecording();
}

//=========================================================================
//                           SERVER INIT
//=========================================================================

/// Sets up network interface
void InitNetwork()
{
    CONS_Printf("Initializing the network interface.\n");

    bool ipx = M_CheckParm("-ipx");
    TransportProtocol ptc = ipx ? IPXProtocol : IPProtocol;

    S32 port = DEFAULT_PORT;
    if (M_CheckParm("-port"))
        port = atoi(M_GetNextParm());

    // set up the interface
    LNetInterface *n = new LNetInterface(Address(ptc, Address::Any, port));
    game.net = n;

    n->ping_address = Address(ptc, Address::Broadcast, port);

    // misc. commandline parameters
    n->game_port = uint16_t(port);
    n->nodownload = M_CheckParm("-nodownload");

    NetWait_ParseCommandLine(); // -server N, -dedicated (1x d_net.c:1811)

    // parse network game options,
    if (M_CheckParm("-server") || game.dedicated)
    {
        // Number of clients to wait for before starting ( -server N )
        // NetWait_ParseCommandLine already sets cv_wait_players from the argument.
    }
    else if (M_CheckParm("-connect"))
    {
        char server_hostname[255];

        if (M_IsNextParm())
            strcpy(server_hostname, M_GetNextParm());
        else
            server_hostname[0] = '\0'; // LAN server, use broadcast to detect it

        // server address only in ip
        if (server_hostname[0] && !ipx)
        {
            COM.AppendText("connect \"");
            COM.AppendText(server_hostname);
            COM.AppendText("\"\n");
        }
        else
        {
            // so we're on a LAN
            COM.AppendText("connect any\n");
        }
    }
}

// ------
// protos
// ------

// mserv.c:349 Command_Listserv_f
void Command_Listserv_f()
{
    if (Master().State() == MSCS_WAITING)
    {
        CONS_Printf("Not yet registered to the master server.\n");
        return;
    }

    CONS_Printf("Retrieving server list ...\n");
    Master().SetMaster(netserver::FixMasterServer(cv_masterserver.str));
    std::vector<std::string> lines;
    int e = Master().ListServers(lines);
    for (const std::string &l : lines)
        CONS_Printf("%s", l.c_str());
    if (e == mserv::MS_NO_ERROR)
    {
        if (lines.empty())
            CONS_Printf("No server currently running.\n");
    }
    else if (e == mserv::MS_GETHOSTBYNAME_ERROR)
        CONS_Printf("Master server host not found.\n");
    else if (e == mserv::MS_CONNECT_ERROR)
        CONS_Printf("Cannot connect to the master server.\n");
    else
        CONS_Printf("Master server communication error (%d).\n", e);
}

void Command_Clear_f();
void Command_Bind_f();
void Command_Debug_f();
void Command_Autoload_f();

void Command_SaveConfig_f();
void Command_LoadConfig_f();
void Command_ChangeConfig_f();

void Command_Version_f();
void Command_GameInfo_f();
void Command_MapInfo_f();
void Command_Players_f();
void Command_Frags_f();
void Command_TeamFrags_f();
void Command_Side_f();
void Command_PlayerInfo_f();

void Command_Pause_f();
void Command_Quit_f();
void Command_Connect_f();
void Command_Reset_f();
void Command_ExitGame_f();
extern consvar_t cv_sv_hostmigration;
static void Command_Migrate_f()
{
    if (game.net)
        game.net->CL_Migrate();
}
void Command_RestartLevel_f();
void Command_ExitLevel_f();
void Command_Turbo_f();

void Command_Kick_f();
void Command_Kill_f();
void Command_Addfile_f();

void Command_NewGame_f();
void Command_StartGame_f();
void Command_Map_f();

void Command_Save_f();
void Command_Load_f();
void Command_Playdemo_f();
void Command_Timedemo_f();
void Command_Record_f();
void Command_Stopdemo_f();

void Command_Say_f();
void Command_Sayto_f();
void Command_Sayteam_f();
void Command_Chatmacro_f();

void Command_CheatNoClip_f();
void Command_CheatGod_f();
void Command_CheatGimme_f();

void Command_Meminfo_f();

void Command_RunACS_f();

void COM_FS_DumpScript_f();
void COM_FS_RunScript_f();
void COM_FS_Running_f();
void FS_Init();


void Command_ConvertMap_f();

// set chatmacros cvars point the original or dehacked texts, before config.cfg is executed !!
void HU_HackChatmacros();

/// This is needed by both servers and clients
void SV_Init()
{
    CONS_Printf("\n============ SV_Init ============\n");

    // register commands

    // Ideas for new commands from Quake2
    // COM_AddCommand("status", Command_Status_f);
    // COM_AddCommand("heartbeat", SV_Heartbeat_f);
    // COM_AddCommand("killserver", SV_KillServer_f);

    /* ideas from Quake
      "notarget"
      "fly"
      "reconnect"
      "tell"
      "spawn"
      "begin"
      "prespawn"
      "ping"
      "demos"
    */

    // console
    COM.AddCommand("cls", Command_Clear_f);
    COM.AddCommand("bind", Command_Bind_f);
    COM.AddCommand("debug", Command_Debug_f);

    // config file management
    COM.AddCommand("saveconfig", Command_SaveConfig_f);
    COM.AddCommand("loadconfig", Command_LoadConfig_f);
    COM.AddCommand("changeconfig", Command_ChangeConfig_f);

    // informational commands
    COM.AddCommand("version", Command_Version_f);
    COM.AddCommand("meminfo", Command_Meminfo_f);
    COM.AddCommand("gameinfo", Command_GameInfo_f);
    COM.AddCommand("mapinfo", Command_MapInfo_f);
    COM.AddCommand("players", Command_Players_f);
    COM.AddCommand("frags", Command_Frags_f);

    // chat commands
    COM.AddCommand("say", Command_Say_f);
    COM.AddCommand("sayto", Command_Sayto_f);
    COM.AddCommand("sayteam", Command_Sayteam_f);
    COM.AddCommand("chatmacro", Command_Chatmacro_f);

    // basic commands for controlling the game
    COM.AddCommand("pause", Command_Pause_f);
    COM.AddCommand("quit", Command_Quit_f);
    COM.AddCommand("connect", Command_Connect_f);
    COM.AddCommand("reset", Command_Reset_f);
    COM.AddCommand("exitgame", Command_ExitGame_f);
    COM.AddCommand("migrate", Command_Migrate_f);
    COM.AddCommand("restartlevel", Command_RestartLevel_f);
    COM.AddCommand("exitlevel", Command_ExitLevel_f);
    COM.AddCommand("turbo", Command_Turbo_f);
    COM.AddCommand("teamfrags", Command_TeamFrags_f);
    COM.AddCommand("side", Command_Side_f);
    COM.AddCommand("playerinfo", Command_PlayerInfo_f);

    // game management (server only)
    COM.AddCommand("save", Command_Save_f);
    COM.AddCommand("load", Command_Load_f);
    COM.AddCommand("playdemo", Command_Playdemo_f);
    COM.AddCommand("stopdemo", Command_Stopdemo_f);
    COM.AddCommand("timedemo", Command_Timedemo_f);
    COM.AddCommand("record", Command_Record_f);
    COM.AddCommand("addfile", Command_Addfile_f);
    COM.AddCommand("autoload", Command_Autoload_f);
    COM.AddCommand("kick", Command_Kick_f);
    COM.AddCommand("kill", Command_Kill_f);

    COM.AddCommand("newgame", Command_NewGame_f);
    COM.AddCommand("startgame", Command_StartGame_f);
    COM.AddCommand("map", Command_Map_f);

    COM.AddCommand("runacs", Command_RunACS_f);
    FS_Init();
    COM.AddCommand("fs_dumpscript", COM_FS_DumpScript_f);
    COM.AddCommand("fs_runscript", COM_FS_RunScript_f);
    COM.AddCommand("fs_running", COM_FS_Running_f);
    // for old wads with bind keys (1x t_script.c:784, e.g. Chex newmaps)
    COM.AddCommand("t_runscript", COM_FS_RunScript_f);
    COM.AddCommand("t_running", COM_FS_Running_f);

    // bots

    // cheat commands, I'm bored of deh patches renaming the idclev ! :-)
    COM.AddCommand("noclip", Command_CheatNoClip_f);
    COM.AddCommand("god", Command_CheatGod_f);
    COM.AddCommand("gimme", Command_CheatGimme_f);

    // Added by Hurdler for master server connection
    cv_masterserver.Reg();
    COM.AddCommand("listserv", Command_Listserv_f);

    // misc
    COM.AddCommand("convertmap", Command_ConvertMap_f);

    // register console variables
    cv_publicserver.Reg();
    cv_servers.at(0).Reg();
    cv_servers.at(1).Reg();
    cv_servers.at(2).Reg();
    cv_servername.Reg();
    cv_allownewplayers.Reg();
    cv_sv_hostmigration.Reg();
    cv_sv_nexthost.Reg();
    cv_smoothnet.Reg();
    NetFile_Register();
    NetRepair_Register();
    NetWait_Register();
    B_Register(); // bot cvars and the addbot command
    cv_maxplayers.Reg();
    COM.AddCommand("servername", Legacy_servername);
    COM.AddCommand("publicserver", Legacy_publicserver);
    COM.AddCommand("allownewplayers", Legacy_allownewplayers);
    COM.AddCommand("maxplayers", Legacy_maxplayers);
    // mserv.c:505: a config may still hold the old default master server
    {
        std::string ms = netserver::FixMasterServer(cv_masterserver.str);
        if (ms != cv_masterserver.str)
            cv_masterserver.Set(ms.c_str());
    }

    cv_deathmatch.Reg();
    cv_teamplay.Reg();
    cv_teamdamage.Reg();
    cv_hiddenplayers.Reg();
    cv_intermission.Reg();
    cv_intermissiontime.Reg();
    cv_exitmode.Reg();
    cv_allowturbo.Reg();
    cv_allowexitlevel.Reg();
    cv_instadeath.Reg();
    cv_voodoo_mode.Reg();
    cv_invul_skymap.Reg();
    cv_boom_colormap.Reg();
    cv_tired_run.Reg();
    cv_drown.Reg();
    cv_pickupflash.Reg();
    cv_allowjump.Reg();
    cv_doordelay.Reg();
    cv_fraglimit.Reg();
    cv_ctf.Reg();
    cv_capturelimit.Reg();
    cv_flagreturn.Reg();
    cv_domination.Reg();
    cv_domscore.Reg();
    cv_domposts.Reg();
    cv_domtake.Reg();
    cv_assault.Reg();
    cv_assaultgoals.Reg();
    cv_assaulttake.Reg();
    cv_assaultready.Reg();
    cv_assaultregroup.Reg();
    cv_assaulttime.Reg();
    cv_assaultwait.Reg();
    cv_assaultarms.Reg();
    cv_timelimit.Reg();

    cv_jumpspeed.Reg();
    cv_fallingdamage.Reg();
    cv_allowrocketjump.Reg();
    cv_allowautoaim.Reg();
    cv_allowmlook.Reg();
    cv_allowpause.Reg();

    cv_itemrespawn.Reg();
    cv_itemrespawntime.Reg();
    cv_respawnmonsters.Reg();
    cv_respawnmonsterstime.Reg();
    cv_fragsweaponfalling.Reg();
    cv_bodyqueue_size.Reg();
    cv_bodyqueue_monsters.Reg();

    cv_gravity.Reg();
    cv_nomonsters.Reg();
    cv_fastmonsters.Reg();
    cv_solidcorpse.Reg();
    cv_voodoodolls.Reg();
    cv_monbehavior.Reg();
    cv_monster_remember.Reg();
    cv_weapon_recoil.Reg();
    cv_tele_control.Reg();
    cv_slow_react.Reg();
    cv_add_hostage.Reg();
    cv_hostage_action.Reg();
    cv_zerotag.Reg();
    cv_enable_friend.Reg();
    cv_mbf_dropoff.Reg();
    cv_mbf_falloff.Reg();
    cv_mbf_pursuit.Reg();
    cv_mbf_staylift.Reg();
    cv_monstergravity.Reg();
    cv_mbf_monster_avoid_hazard.Reg();
    cv_mbf_monster_backing.Reg();
    cv_mbf_help_friend.Reg();
    cv_mbf_monkeys.Reg();
    cv_mbf_distfriend.Reg();
    cv_mbf_dogs.Reg();
    cv_mbf_dog_jumping.Reg();
    cv_monsterfriction.Reg();
    cv_doorstuck.Reg();

    cv_idle.at(0).Reg();
    cv_idle.at(1).Reg();

    // add chat macro consvars
    HU_HackChatmacros();

    InitNetwork();
}

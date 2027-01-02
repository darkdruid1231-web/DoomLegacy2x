// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: cl_main.cpp 570 2009-11-27 23:57:47Z smite-meister $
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
/// \brief Main client code
///
/// Uses OpenTNL

#include "interp.h"
#include "r_sprite.h"
#include "cl_splitscreen.h"
#include "chat.h"
#include "command.h"
#include "cvars.h"
#include "doomdef.h"

#include "n_interface.h"
#include "n_connection.h"

#include "g_game.h"
#include "g_mapinfo.h"
#include "g_input.h"
#include "g_pawn.h"
#include "g_player.h"
#include "b_bot.h"

#include "am_map.h"
#include "console.h"
#include "hud.h"
#include "m_menu.h"
#include "m_misc.h"
#include "p_camera.h"
#include "r_main.h"
#include "s_sound.h"
#include "screen.h"
#include "safe/cstr.h"
#include "sounds.h"
#include "v_video.h"
#include "w_wad.h"

#include "i_system.h"
#include "i_video.h"

//=========================================================================
//        Client consvars
//=========================================================================

/// Which seats have a player, for the next game; bit 0 is player 1.
static unsigned local_seats = 1;
/// cv_splitscreen is being set to match players who joined or left.
static bool seats_changing = false;

/// The seats of the local players in the game, in order.
static vector<int> ActiveSeats()
{
    vector<int> seats;
    for (int k = 0; k < NUM_LOCALHUMANS; k++)
        if (LocalPlayers[k].info && LocalPlayers[k].info->playerstate != PST_REMOVE)
            seats.push_back(k);
    return seats;
}

void SplitScreen_OnChange()
{
    // recompute screen size
    R_ExecuteSetViewSize();

    // change the menu
    M_SwitchSplitscreen();

    if (seats_changing)
        return; // the players and views are already as they should be

    if (game.state < GameInfo::GS_LEVEL)
        return;

    int n = 1 + cv_splitscreen.value; // this many viewports

    // Remove local players beyond the split screen count, the last seats first
    vector<int> seats = ActiveSeats();
    while (static_cast<int>(seats.size()) > n)
    {
        int k = seats.back();
        seats.pop_back();
        game.RemovePlayer(LocalPlayers[k].info->number);
        LocalPlayers[k].info = NULL;
        local_seats &= ~(1u << k);
    }

    ViewPlayers.clear();
    for (int k : seats)
        ViewPlayers.push_back(LocalPlayers[k].info);
    while (static_cast<int>(ViewPlayers.size()) < n)
        ViewPlayers.push_back(LocalPlayers[0].info);

    // Demo: open another viewport for additional local players
    if (demoplayback && n > 1)
        CONS_Printf("Splitscreen demo: %d viewports\n", n);
}

static CV_PossibleValue_t CV_Splitscreen[] = {{0, "MIN"}, {NUM_LOCALHUMANS - 1, "MAX"}, {0, NULL}};
consvar_t cv_splitscreen = {"splitscreen", "0", CV_CALL, CV_Splitscreen, SplitScreen_OnChange};

/// A new player for a seat, not yet in the game.
static PlayerInfo *NewLocalPlayer(int seat, int players)
{
    PlayerInfo *p = new PlayerInfo(&LocalPlayers[seat]);
    // split-screen players who would look alike get a colour of their own for this game
    // (not in team play, where the colour is the team, and not saved)
    if (players > 1 && !cv_teamplay.value)
    {
        bool taken[MAXSKINCOLORS] = {};
        for (int k = 0; k < NUM_LOCALHUMANS; k++)
            if (k != seat && LocalPlayers[k].info)
                taken[LocalPlayers[k].info->options.color % MAXSKINCOLORS] = true;
        int c = p->options.color % MAXSKINCOLORS;
        for (int k = 0; k < MAXSKINCOLORS && taken[c]; k++)
            c = k;
        p->options.color = c;
    }
    return p;
}

/// Gives every local player a view, and nobody else.
static void ShowActiveSeats()
{
    ViewPlayers.clear();
    local_seats = 1;
    for (int k : ActiveSeats())
    {
        ViewPlayers.push_back(LocalPlayers[k].info);
        local_seats |= 1u << k;
    }
    seats_changing = true;
    cv_splitscreen.Set(va("%d", max<int>(ViewPlayers.size(), 1) - 1));
    seats_changing = false;
}

bool CL_AddLocalPlayer(int seat)
{
    if (seat < 0 || seat >= NUM_LOCALHUMANS || game.state != GameInfo::GS_LEVEL || !game.server ||
        game.netgame || demoplayback)
    {
        if (game.netgame)
            CONS_Message("Players can't join in the middle of a network game yet.\n");
        return false;
    }
    if (LocalPlayers[seat].info)
        return LocalPlayers[seat].info->playerstate != PST_REMOVE;

    PlayerInfo *p = NewLocalPlayer(seat, ActiveSeats().size() + 1);
    if (!game.AddPlayer(p))
    {
        CONS_Message("The game is full.\n");
        delete p;
        return false;
    }
    LocalPlayers[seat].info = p;
    ShowActiveSeats();
    chat::Notice(p->name + " joined the game.");
    return true;
}

bool CL_RemoveLocalPlayer(int seat)
{
    if (seat <= 0 || seat >= NUM_LOCALHUMANS || game.state != GameInfo::GS_LEVEL || !game.server ||
        game.netgame || demoplayback || !LocalPlayers[seat].info)
        return false;

    chat::Notice(LocalPlayers[seat].info->name + " left the game.");
    // the game takes the player out on its next tic
    LocalPlayers[seat].info->playerstate = PST_REMOVE;
    automap.ClearMark(seat); // not for the next who sits here
    ShowActiveSeats();
    return true;
}

//=========================================================================
//        Client commands
//=========================================================================

void Command_Setcontrol_f();
void Command_ViewMap_f();
void Command_BindJoyaxis_f();
void Command_UnbindJoyaxis_f();

/// Used for setting player properties.
void Command_Player_f()
{
    if (COM.Argc() != 4)
    {
        CONS_Printf("player <number> <attribute> <value>\n");
        return;
    }

    int n = atoi(COM.Argv(1));
    if (n >= NUM_LOCALHUMANS)
    {
        CONS_Printf("Only %d local players supported.\n", NUM_LOCALHUMANS);
        return;
    }
    LocalPlayerInfo *p = &LocalPlayers[n];

    const char *attr = COM.Argv(2);
    const char *val = COM.Argv(3);
    int ival = atoi(val);

    if (!strcasecmp(attr, "name"))
        p->name = val;
    else if (!strcasecmp(attr, "color"))
        p->color = ival;
    else if (!strcasecmp(attr, "skin"))
    {
        int k = R_FindSkin(val);
        if (k >= 0)
            p->skin = k;
        else
            CONS_Printf("No skin called '%s'.\n", val);
    }
    else if (!strcasecmp(attr, "species"))
    {
        // one saved while playing another game does not fit this one
        for (int t : M_PawnTypes())
            if (t == ival)
                p->ptype = ival;
    }
    else if (!strcasecmp(attr, "rumble"))
        p->pad_rumble = ival != 0;
    else if (!strcasecmp(attr, "turnspeed"))
        p->pad_turning = max(25, min(ival, 200));
    else if (!strcasecmp(attr, "deadzone"))
        p->pad_deadzone = max(5, min(ival, 40));
    else if (!strcasecmp(attr, "gyro"))
        p->pad_gyro = ival != 0;
    else if (!strcasecmp(attr, "gyroturn"))
        p->pad_gyroturn = max(25, min(ival, 600));
    else if (!strcasecmp(attr, "gyrolook"))
        p->pad_gyrolook = max(25, min(ival, 600));
    else if (!safe::strcasecmp(attr, "touch"))
        p->touch.show = max(0, min(ival, 2));
    else if (!safe::strcasecmp(attr, "touchturn"))
        p->touch.turning = max(25, min(ival, 300));
    else if (!safe::strcasecmp(attr, "touchlook"))
        p->touch.look = ival != 0;
    else if (!strncasecmp(attr, "button_", 7))
    {
        if (!p->pad_buttons.Set(attr + 7, val))
            CONS_Printf("No button '%s', or nothing called '%s' for it to do.\n", attr + 7, val);
    }
    else if (!strcasecmp(attr, "autoaim"))
        p->autoaim = ival;
    else if (!strcasecmp(attr, "messages"))
        p->messagefilter = ival;
    else if (!strcasecmp(attr, "autorun"))
        p->autorun = ival;
    else if (!strcasecmp(attr, "crosshair"))
        p->crosshair = ival;
    else if (!strcasecmp(attr, "chasecam"))
    {
        PlayerInfo *s = p->info; // FIXME... delayed attribute
        if (!ival)
        {
            // pov back to first person
            s->pov = s->pawn;
            // Fixed cams are never deleted (they're part of the Map), chasecam deletes itself.
        }
        else if (s->pov == s->pawn)
        {
            // pov to chasecam
            s->pov = new Camera(s->pawn, s->pawn);
        }
    }
    else
        CONS_Printf("Unknown player attribute '%s'.\n", attr);
}

//=========================================================================
//                           CLIENT INIT
//=========================================================================

void CL_Init()
{
    // contains only stuff that a _dedicated_ server does _not_ need
    CONS_Printf("\n============ CL_Init ============\n");

    // set the video mode, graphics scaling properties, load palette
    vid.Startup();

    // init renderer
    R_Init();

    font_t::Init();

    // we need the HUD font for the console
    // HUD font, crosshairs, say commands
    hud.Startup();

    // startup console
    con.Init(); //-------------------------------------- CONSOLE is on

    // setup menu
    Menu::Startup();

    automap.Startup();

    // set up sound and music
    S.Startup();

    // read the basic legacy.wad sound script lumps
    S_Read_SNDINFO(fc.FindNumForNameFile("SNDINFO", 0));
    S_Read_SNDSEQ(fc.FindNumForNameFile("SNDSEQ", 0));

    COM.AddCommand("player", Command_Player_f);
    COM.AddCommand("setcontrol", Command_Setcontrol_f);
    COM.AddCommand("viewmap", Command_ViewMap_f);
    COM.AddCommand("setcontrol2", Command_Setcontrol2_f);
    COM.AddCommand("bindjoyaxis", Command_BindJoyaxis_f);
    COM.AddCommand("unbindjoyaxis", Command_UnbindJoyaxis_f);

    COM.AddCommand("screenshot", M_ScreenShot);

    // client info
    char *temp = I_GetUserName();
    if (temp)
        LocalPlayers[0].name = temp;

    // chasecam properties
    cv_cam_dist.Reg();
    cv_cam_height.Reg();
    cv_cam_speed.Reg();

    // client input
    cv_grabinput.Reg();
    cv_controlperkey.Reg();

    // WARNING : the order is important when initing mouse2, we need the mouse2port
    cv_mouse2port.Reg();
#ifdef LMOUSE2
    cv_mouse2opt.Reg();
#endif

    // we currently support two mice
    for (int i = 0; i < 2; i++)
    {
        cv_usemouse[i].Reg();
        cv_mousesensx[i].Reg();
        cv_mousesensy[i].Reg();
        cv_automlook[i].Reg();
        cv_mousemove[i].Reg();
        cv_invertmouse[i].Reg();
    }

    // client renderer
    cv_viewheight.Reg();

    cv_scr_width.Reg();
    cv_scr_height.Reg();
    cv_scr_depth.Reg();
    cv_fullscreen.Reg();
    cv_aspectratio.Reg();
    cv_borderless_size.Reg();
    cv_video_gamma.Reg();
    cv_darkback.Reg();
    cv_vsync.Reg();
    cv_fpslimit.Reg();
    I_RegisterRendererVar();
    Interp_Register();
    cv_msaa.Reg();

    cv_viewsize.Reg();
    cv_scalestatusbar.Reg();
    cv_stretchstatusbar.Reg();
    cv_fov.Reg();
    cv_gr_fov.Reg();
    cv_splitscreen.Reg();

    cv_screenslink.Reg();
    cv_translucency.Reg();
    cv_fuzzymode.Reg();
    cv_splats.Reg();
    cv_maxsplats.Reg();
    cv_skygen.Reg();
    cv_watereffect.Reg();
    cv_fogeffect.Reg();
    cv_bloodtime.Reg();
    cv_psprites.Reg();

    /// Register OpenGL-specific consvars and commands.
    extern void OGL_AddCommands();
    OGL_AddCommands(); // in software mode too: the menus show them

    CONS_Printf("\n");
}

// =========================================================================
//                            CLIENT STUFF
// =========================================================================

//  name, color, or skin has changed
//
void SendNameAndColor()
{
    // game.net->server_con->c2sSendClientInfo(number, name, color, skin)
    // better yet, clientinfo struct...
    /*
    struct playerinfo_t
    {
      name, color, skin, autoaim, weaponpref (what if ammo runs out on current weapon...)
    }
    */
}

// splitscreen
void SendNameAndColor2()
{
    // game.net->server_con->c2sSendClientInfo(2)
}

void Got_NameAndcolor(char **cp, int playernum)
{
    /*
    PlayerInfo *p = game.FindPlayer(playernum);

    // color
    p->color=READBYTE(*cp) % MAXSKINCOLORS;

    // a copy of color
    if(p->pawn)
      p->pawn->color = p->color;

    const char *oldname = p->name.c_str();
    char newname[50];
    // name
    if (strcasecmp(oldname, *cp))
      CONS_Message("%s renamed to %s\n", oldname, *cp);
    READSTRING(*cp, newname);
    p->name = newname;

    // skin
    SetPlayerSkin(playernum,*cp);
    SKIPSTRING(*cp);


    PlayerInfo *p = game.FindPlayer(playernum);
    p->originalweaponswitch = *(*cp)++;
    memcpy(p->favoriteweapon,*cp,NUMWEAPONS);
    *cp+=NUMWEAPONS;
    p->autoaim = *(*cp)++;
    */
}

void GameInfo::CL_Reset()
{
    CONS_Printf("Client reset\n");

    net->CL_Reset();
}

bool GameInfo::CL_SpawnClient()
{
    CONS_Printf("Setting up client...\n");

    if (Read_MAPINFO() <= 0)
    {
        CONS_Printf(" Bad MAPINFO lump.\n");
        return false;
    }

    ReadResourceLumps(); // SNDINFO etc.
    return true;
}

bool GameInfo::CL_StartGame()
{
    CONS_Debug(dbg::CAT_NET, "starting client game...\n");

    // add local players: in the seats of the last game if their number still fits
    int n = 1 + cv_splitscreen.value;
    vector<int> seats;
    for (int k = 0; k < NUM_LOCALHUMANS; k++)
        if (local_seats & (1u << k))
            seats.push_back(k);
    if (static_cast<int>(seats.size()) != n)
    {
        seats.clear();
        for (int k = 0; k < n; k++)
            seats.push_back(k);
    }
    for (int i : seats)
        if (!LocalPlayers[i].info)
        {
            PlayerInfo *p = NewLocalPlayer(i, n);
            // a client plays under the number the server gave it
            if (!server && LocalPlayers[i].pnumber > 0)
                p->number = LocalPlayers[i].pnumber;
            LocalPlayers[i].info = game.AddPlayer(p);
        }

    // Add bots if the cvar requests them (server regulates; client mirrors count)
    if (server)
        B_RegulateBots(cv_bots.value);
    ViewPlayers.clear();
    for (int i : seats)
        ViewPlayers.push_back(LocalPlayers[i].info);

    hud.ST_Start();

    if (paused)
    {
        paused = false;
        S.ResumeMusic();
    }

    G_ReleaseKeys();

    // clear hud messages remains (usually from game startup)
    con.ClearHUD();
    automap.Close();

    // The game-start packet already stored the map we were sent. Do not guess map 1.
    if (currentcluster == NULL && initial_map)
        currentcluster = FindCluster(initial_map->cluster);

    SetState(GS_LEVEL);
    return true;
}

// Send ticcmds to server (client-side only)
void CL_SendTiccmds()
{
    if (!game.server && game.net && game.net->server_con)
    {
        // Send ticcmd for each local player
        for (int i = 0; i < NUM_LOCALPLAYERS; i++)
        {
            // not before the pawn exists: there is no view angle to send yet
            if (LocalPlayers[i].info &&
                (LocalPlayers[i].info->pawn || game.state != GameInfo::GS_LEVEL))
            {
                LocalPlayers[i].view_valid = true;
                LocalPlayers[i].view_yaw = LocalPlayers[i].info->cmd.yaw;
                LocalPlayers[i].view_pitch = LocalPlayers[i].info->cmd.pitch;
                uint16_t seq = LocalPlayers[i].NextTiccmdSeq();
                game.net->server_con->rpcTiccmd_c2s(LocalPlayers[i].pnumber, &LocalPlayers[i].info->cmd, seq);
            }
        }
    }
}

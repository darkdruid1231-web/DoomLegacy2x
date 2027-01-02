// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: g_game.cpp 507 2007-12-18 19:45:35Z jussip $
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
/// \brief Part of GameInfo class implementation.

#include <map>
#include <string>
#include "command.h"
#include "console.h"
#include "cvars.h"
#include "v_canvas.h"
#include "doomdef.h"

#include "dstrings.h"
#include "interp.h"
#include "g_game.h"
#include "hardware/ogl_speed.h"
#include "chat.h"
#include "cl_splitscreen.h"
#include "splitlayout.h"
#include "i_pad.h"
#include "i_touch.h"
#include "g_input.h"
#include "g_map.h"
#include "g_pawn.h"
#include "g_player.h"
#include "p_hacks.h"
#include "g_type.h"

#include <algorithm>
#include <vector>
#include "n_connection.h"
#include "n_interface.h"

#include "d_event.h"
#include "d_items.h"

#include "p_saveg.h"

#include "i_system.h"
#include "m_random.h"

#include "r_data.h"
#include "t_parse.h"
#include "r_draw.h"
#include "r_main.h"
#include "r_render.h"
#include "v_video.h"

#include "s_sound.h"
#include "sounds.h"

#include "am_map.h"
#include "f_finale.h"
#include "hud.h"
#include "m_menu.h"
#include "match_screens.h"
#include "modern.h"
#include "wi_stuff.h"
#include "n_netwait.h"

#include "keys.h"
#include "w_wad.h"
#include "z_zone.h"

#include "i_video.h" // rendermode! fix!
#include "frame_dump.h"
#include "scenery.h"

#include "interfaces/i_game.h"

#include "hardware/oglrenderer.hpp"

/*!
  \defgroup g_central The most central classes of Doom Legacy

  If you want to understand the code or become a developer, study these first!
 */

bool nodrawers; // for comparative timing purposes

GameInfo game; ///< The single global instance of GameInfo.

//====================================================================
// IGameStateProvider adapter - delegates to the global game state
//====================================================================

/// \brief Adapter that implements IGameStateProvider by delegating to globals.
/// \details This allows production code to use IGameStateProvider pointers while
///         still accessing the real game state. In tests, MockGameStateProvider
///         can be injected instead.
class GameStateProviderAdapter : public IGameStateProvider {
public:
    int getGameState() const override {
        return static_cast<int>(game.state);
    }

    unsigned int getGameTic() const override {
        return game.tic;
    }

    bool isPaused() const override {
        return game.paused;
    }

    bool isNetworkGame() const override {
        return game.netgame;
    }

    bool isMultiplayer() const override {
        return game.multiplayer;
    }

    Map* getCurrentMap() const override {
        return current_map;
    }

    int getCurrentMapLump() const override {
        return current_map ? current_map->lumpnum : -1;
    }

    PlayerInfo* findPlayer(int playernum) const override {
        return game.FindPlayer(playernum);
    }

    int getPlayerCount() const override {
        return current_map ? current_map->players.size() : 0;
    }

    bool isPlayerAlive(const PlayerInfo* p) const override {
        if (!p)
            return false;
        if (p->playerstate != PST_INMAP)
            return false;
        if (!p->pawn)
            return false;
        return p->pawn->health > 0;
    }

    int getPlayerHealth(const PlayerInfo* p) const override {
        if (!p || !p->pawn)
            return 0;
        return p->pawn->health;
    }

    void getPlayerPosition(const PlayerInfo* p, int& x, int& y, int& z) const override {
        if (p && p->pawn) {
            x = static_cast<int>(p->pawn->pos.x.value() >> 16);
            y = static_cast<int>(p->pawn->pos.y.value() >> 16);
            z = static_cast<int>(p->pawn->pos.z.value() >> 16);
        } else {
            x = y = z = 0;
        }
    }

    PlayerInfo* getLocalPlayer(int index) const override {
        if (index < 0 || index >= NUM_LOCALPLAYERS)
            return nullptr;
        return LocalPlayers[index].info;
    }

    bool pollEvent(event_t& ev) override {
        if (eventhead != eventtail) {
            ev = events[eventtail];
            eventtail = (eventtail + 1) & (MAXEVENTS - 1);
            return true;
        }
        return false;
    }
};

// Global adapter instance
static GameStateProviderAdapter s_gameAdapter;

/// \brief Get the global IGameStateProvider instance.
/// \details Returns an adapter pointing to the global game state.
///         Production code should use this instead of directly accessing globals.
IGameStateProvider* GetGlobalGameStateProvider() {
    return &s_gameAdapter;
}

GameInfo::GameInfo()
{
    demoversion = LEGACY_VERSION;
    mode = gm_none;
    state = GS_NULL;
    skill = sk_medium;
    maxplayers = 32;
    maxteams = 4;

    initial_map = NULL;
    initial_ep = 0;
    currentcluster = NULL;

    server = true;
    netgame = multiplayer = false;
    modified = paused = inventory = false;
    net = NULL;

    screenwipe = 0;
    refresh_viewborder = false;
    time = tic = 0;
    demo_starting = false;
    // the intro loop can be held on the current page (menu open), so the first page must
    // already be drawable before AdvanceIntro() has run
    demosequence = -1;
    pagetic = 0;
    pagename = "TITLEPIC";

    gtype = new GameType(); // TEST
};

GameInfo::~GameInfo(){
    // ClearPlayers();
};

//================
//  INTRO LOOP
//================

/// The title page of the current game. Heretic and Hexen ship it as TITLE; TITLEPIC is only
/// Doom's, and legacy.wad carries a Doom-palette TITLEPIC that is garbage under their palette.
static const char *TitlePageName(gamemode_t mode)
{
    return (mode == gm_hexen || mode == gm_heretic) ? "TITLE" : "TITLEPIC";
}

/// starts the intro sequence
void GameInfo::StartIntro()
{
    SetState(GS_INTRO);

    demosequence = -1;
    pagetic = 0;
    pagename = TitlePageName(mode); // drawn while the loop waits on an open menu
    paused = false;
    con.Toggle(true);
}

/// draws a fullscreen picture ("page"), fills the borders with a background
/// pattern (a flat) if the page doesn't fill all the screen.
void D_PageDrawer(const char *lumpname)
{
    // software mode which uses generally lower resolutions doesn't look
    // good when the pic is scaled, so it fills space around with a pattern,
    // and the pic is only scaled to integer multiples (x2, x3...)
    const bool whole_screen = rendermode == render_soft && modern::Wanted();
    if (whole_screen)
        memset(vid.screens[0], 0, size_t(vid.width) * vid.height * vid.BytesPerPixel); // black
    else if (rendermode == render_soft)
    {
        if (window_background && ((vid.width > BASEVIDWIDTH) || (vid.height > BASEVIDHEIGHT)))
        {
            for (float y = 0; y < vid.height; y += window_background->worldheight)
                for (float x = 0; x < vid.width; x += window_background->worldwidth)
                    window_background->Draw(x, y, 0);
        }
    }

    vid.scaledofs = vid.centerofs; // centering the scaled picture
    Material *t = NULL;
    if (game.mode >= gm_heretic)
    {
        // legacy.wad carries Doom-palette pages (CREDIT, HELP1, ...) with the names of the Raven
        // ones. The cached Material of that name can be the Doom one, so build the page from the
        // winning lump itself (the last loaded file's, as for every lump).
        static std::map<std::string, Material *> raven_pages;
        Material *&m = raven_pages[lumpname];
        if (!m)
        {
            int lump = fc.FindNumForName(lumpname);
            Texture *tex = (lump >= 0) ? textures.LoadLump(lumpname, lump) : NULL;
            if (tex)
            {
                tex->AddRef();
                m = new Material((std::string("IWAD_") + lumpname).c_str(), tex, 1.0f, 1.0f, TEX_lod);
            }
        }
        t = m;
    }
    if (!t)
        t = materials.Get(lumpname);
    if (t)
    {
        // In OGL mode: fill the full screen bypassing the HUD 4:3 correction.
        // In SW mode: keep V_SCALE (integer-scaled, centered) as before.
        if (rendermode == render_opengl)
            t->DrawFullscreen();
        else if (whole_screen)
        {
            // behind the modern menus as large as it goes, 8:5 or (on a narrower screen) all of it
            const float w = min(float(vid.width), vid.height * 1.6f);
            vid.scaledofs = 0;
            t->DrawStretched((vid.width - w) / 2, 0, w, vid.height);
        }
        else
            t->Draw(0, 0, V_SCALE);
    }

    if (game.mode >= gm_heretic && game.demosequence == 0 && game.pagetic <= 140)
    {
        t = materials.Get("ADVISOR");
        if (t)
            t->Draw(4, 160, V_SCALE);
    }
    vid.scaledofs = 0;
}

/// Vanilla Heretic tells its shareware version the same way, by the second episode.
bool G_HereticShareware()
{
    return game.mode == gm_heretic && fc.FindNumForName("E2M1") == -1;
}

/// Starts one of the demos in the IWAD, or, if it is not there, shows the title for a while.
void GameInfo::PlayAttractDemo(const char *lumpname)
{
    if (fc.FindNumForName(lumpname) != -1)
    {
        char name[16];
        strncpy(name, lumpname, sizeof(name) - 1);
        name[sizeof(name) - 1] = 0;
        G_DeferedPlayDemo(name);
        pagetic = 9999999; // the demo's end moves the loop on (StopDemo sets pagetic = 0)
    }
    else
    {
        pagename = TitlePageName(mode);
        pagetic = 200;
    }
}

/// This cycles through the demo sequences.
void GameInfo::AdvanceIntro()
{
    // 1x D_DoAdvanceDemo: the Ultimate Doom (and its DEMO4) has a seventh step
    bool has_demo4 = (mode == gm_doom1) && fc.FindNumForName("DEMO4") != -1;
    demosequence = (demosequence + 1) % (has_demo4 ? 7 : 6);

    switch (demosequence)
    {
        case 0:
            pagename = "TITLEPIC";
            switch (mode)
            {
                case gm_hexen:
                    pagetic = 280;
                    pagename = "TITLE";
                    S.StartMusic("HEXEN", true);
                    break;
                case gm_heretic:
                    pagetic = 210 + 140;
                    pagename = "TITLE";
                    S_StartMusic(mus_htitl);
                    break;
                case gm_doom2:
                    pagetic = TICRATE * 11;
                    S_StartMusic(mus_dm2ttl);
                    break;
                default:
                    pagetic = 170;
                    S_StartMusic(mus_intro);
                    break;
            }
            break;
        case 1:
            PlayAttractDemo("DEMO1");
            break;
        case 2:
            pagetic = 200;
            pagename = "CREDIT";
            break;
        case 3:
            PlayAttractDemo("DEMO2");
            break;
        case 4:
            pagetic = 200;
            switch (mode)
            {
                case gm_doom2:
                    pagetic = TICRATE * 11;
                    pagename = "TITLEPIC";
                    S_StartMusic(mus_dm2ttl);
                    break;
                case gm_heretic:
                    if (G_HereticShareware())
                        pagename = "ORDER";
                    else
                        pagename = "CREDIT";
                    break;
                case gm_hexen:
                    pagename = "CREDIT";
                    break;
                case gm_doom1:
                default:
                    if (fc.FindNumForName("E4M1") == -1)
                        pagename = "HELP2";
                    else
                        pagename = "CREDIT";
                    break;
            }
            break;
        case 5:
            PlayAttractDemo("DEMO3");
            break;
            // THE DEFINITIVE DOOM Special Edition demo
        case 6:
            PlayAttractDemo("DEMO4");
            break;
    }
}

void GameInfo::SetState(gamestate_t s)
{
    // see if a screenwipe + border redraw is needed
    if (s == GS_LEVEL)
        screenwipe = 1;

    vid.resetpaletteneeded = true;
    state = s;
}

//======================================================================
// D_Display
//  draw current display, possibly wiping it from the previous
//======================================================================

void GameInfo::Display()
{
    if (nodrawers)
        return;

    // frame syncronous IO operations
    // in SDL locks screen if necessary
    I_StartFrame();

    if (screenwipe <= 1)
    {
        // check for change of screen size (video mode)
        if (vid.setmodeneeded)
            vid.SetMode(); // change video mode, set setsizeneeded

        // change the view size if needed
        if (setsizeneeded)
        {
            R_ExecuteSetViewSize();
            refresh_viewborder = true;
        }

        if (vid.resetpaletteneeded)
            vid.SetPalette(0);

        if (screenwipe == 1)
        {
        }
    }

    // do buffered drawing
    switch (state)
    {
        case GS_LEVEL:
            // draw either automap or game
            if (automap.active)
            {
                automap.Drawer();
                if (ViewPlayers.size())
                {
                    hud.RefreshStatusbar();
                    hud.Draw(ViewPlayers[0], 0); // draw hud on top anyway
                    I_PadDrawPanel(ViewPlayers[0], 0);
                }
            }
            else
            {
                if (Menu::active) { hud.RefreshStatusbar(); R_DrawViewBorder(); refresh_viewborder = false; }

                // see if the border needs to be updated to the screen
                if (viewwidth != vid.width)
                {
                    // the menu may draw over parts out of the view window,
                    // which are refreshed only when needed
                    if (refresh_viewborder || Menu::active)
                    {
                        R_DrawViewBorder();
                        refresh_viewborder = false;
                    }
                    else
                        hud.HU_Erase();
                }

                speed::Step();
                Interp_Begin();
                Drawer(); // render 3D view
                Interp_End();
            }
            if (devparm && rendermode == render_opengl) {
                GLenum err;
                while ((err = glGetError()) != GL_NO_ERROR)
                    CONS_Printf("GL error after Drawer(): 0x%04x\n", err);
            }
            hud.DrawCommon();
            if (devparm && rendermode == render_opengl) {
                GLenum err;
                while ((err = glGetError()) != GL_NO_ERROR)
                    CONS_Printf("GL error after hud.DrawCommon(): 0x%04x\n", err);
            }
            break;

        case GS_WAIT:
            NetWait_Drawer();
            break;

        case GS_INTERMISSION:
            wi.Drawer();
            chat::Draw(26);
            break;

        case GS_FINALE:
            F_Drawer();
            break;

        case GS_INTRO:
            D_PageDrawer(pagename);

        case GS_NULL:
        default:
            break;
    }

    if (state == GS_LEVEL)
    {
        V_DrawFSFade(); // FraggleScript setfade, under the menu
        I_TouchDraw();
    }
    // The title pictures and demos are seen small beside the modern title menu, and melt there:
    // then the melt is of the picture alone, and the menu goes on top of it.
    const bool melts_beside_menu = screenwipe && Menu::ModernShowing() && modern::ShowsPicture();
    if (!melts_beside_menu)
        Menu::Drawer(); // menu (or console) is drawn on top of everything else
    if (devparm && rendermode == render_opengl) {
        GLenum err;
        while ((err = glGetError()) != GL_NO_ERROR)
            CONS_Printf("GL error after Menu::Drawer(): 0x%04x\n", err);
    }

    switch (screenwipe)
    {
        case 0:               // normal update
            if (FrameDump_Active())
                FrameDump_AfterFrame(state == GS_LEVEL);
            // OpenGL has to keep a screen that may melt later.  While one plays that would only cost time:
            // the way to another level leads over the menu, the title or the statistics.
            if (rendermode == render_opengl && cv_screenslink.value && (state != GS_LEVEL || Menu::active))
                canvas::KeepFrame();
            I_FinishUpdate(); // page flip or blit buffer
            break;

        case 1:                 // start a wipe
            R_FillBackScreen(); // draw the view borders to screen 1 anyway (wipes only accompany
                                // game state changes)
            refresh_viewborder = true;
            hud.RefreshStatusbar();
            // The software renderer melts the screen in place.  The menu makes it small in place too, and would
            // put each step of the melt, menu and all, in its picture again: there the picture just changes.
            if (melts_beside_menu && rendermode != render_opengl)
                screenwipe = 0;
            else // save "before" view, if not succesful, cancel wipe
                screenwipe = wipe_StartScreen(melts_beside_menu) ? 2 : 0;
            break;

        default:                   // the "after" screen was just rendered
            if (!wipe_EndScreen()) // save "after" view
            {
                screenwipe = 0;
                return;
            }

            bool done;
            tic_t wipestart = I_GetTics() - 1;
            tic_t wipe_end = wipestart + 2 * TICRATE; // init a timeout
            do
            {
                tic_t nowtime, tics;

                do
                {
                    I_Sleep(1);
                    nowtime = I_GetTics();
                    tics = nowtime - wipestart;
                    // wait until time has passed
                } while (!tics);
                wipestart = nowtime;

                if (nowtime < wipe_end)
                    done = wipe_ScreenWipe(tics); // we still have time for the wipe
                else
                    done = wipe_ScreenWipe(-1); // note the wipe algorithm that time's out.

                I_OsPolling();
                Menu::Drawer();   // menu is drawn even on top of wipes
                I_FinishUpdate(); // page flip or blit buffer
            } while (!done);
            // A wipe that ran out of time stops half way, and the screen then holds the melt's
            // intermediate columns.  The 3D view is redrawn every frame but the status bar and
            // border only when asked, so ask.
            R_FillBackScreen();
            refresh_viewborder = true;
            hud.RefreshStatusbar();
            screenwipe = 0;
            break;
    }
}

void R_SetViewport(int i);

/// Split screen: whose view shows their map instead of the world, by seat.
static bool split_map[NUM_LOCALHUMANS];
static MapLook split_look[NUM_LOCALHUMANS];

/// The seat of a local player, or -1.
static int SeatOfPlayer(const PlayerInfo *p)
{
    for (int k = 0; k < NUM_LOCALHUMANS; k++)
        if (p && LocalPlayers[k].info == p)
            return k;
    return -1;
}

void G_ToggleMapOfPlayer(int seat)
{
    if (seat < 0 || seat >= NUM_LOCALHUMANS)
        return;
    if (cv_splitscreen.value)
    {
        split_map[seat] = !split_map[seat];
        split_look[seat] = MapLook();
    }
    else if (seat == 0)
    {
        if (!automap.active)
            automap.Follow();
        // the whole screen: as the map key does
        event_t ev = {ev_keydown, KEY_TAB, 0, 0};
        D_PostEvent(&ev);
        ev.type = ev_keyup;
        D_PostEvent(&ev);
    }
}

bool G_MapOfPlayer(int seat)
{
    if (seat < 0 || seat >= NUM_LOCALHUMANS || game.state != GameInfo::GS_LEVEL)
        return false;
    return cv_splitscreen.value ? split_map[seat] : seat == 0 && automap.active;
}

void G_LookAtMap(int seat, float zoom, float x, float y)
{
    if (!G_MapOfPlayer(seat))
        return;
    if (!cv_splitscreen.value)
    {
        automap.Look(zoom, x, y);
        return;
    }
    MapLook &l = split_look[seat];
    l.zoom *= PadZoom(zoom);
    if (x || y)
    {
        l.follow = false;
        l.centre.x += l.width * fixed_t(x);
        l.centre.y += l.width * fixed_t(y);
    }
}

void G_FollowOnMap(int seat)
{
    if (!G_MapOfPlayer(seat))
        return;
    if (cv_splitscreen.value)
        split_look[seat].follow = true;
    else
        automap.Follow();
}

void G_MarkMap(int seat)
{
    if (!G_MapOfPlayer(seat))
        return;
    if (!cv_splitscreen.value)
        automap.Mark();
    else if (LocalPlayers[seat].info && split_look[seat].width > 0) // else never seen yet
        automap.Mark(seat, LocalPlayers[seat].info->mp, split_look[seat].centre);
}

bool G_MapMarked(int seat)
{
    const PlayerInfo *p = seat >= 0 && seat < NUM_LOCALHUMANS ? LocalPlayers[seat].info : NULL;
    return p && automap.MarkOf(seat, p->mp);
}

std::string G_DescribeMaps()
{
    std::string all;
    for (int k = 0; k < NUM_LOCALHUMANS; k++)
        if (G_MapOfPlayer(k))
        {
            const MapLook l = cv_splitscreen.value ? split_look[k] : automap.Looking();
            char line[100];
            snprintf(line, sizeof(line), " map %d at %.0f %.0f, %.0f wide%s", k, l.centre.x.Float(),
                     l.centre.y.Float(), l.width.Float(), l.follow ? ", following" : "");
            all += line;
            if (G_MapMarked(k))
            {
                const mpoint_t at = *automap.MarkOf(k, LocalPlayers[k].info->mp);
                snprintf(line, sizeof(line), ", marked %.0f %.0f", at.x.Float(), at.y.Float());
                all += line;
            }
        }
    // and what player 1 carries, a star for the one chosen
    const PlayerInfo *p = game.inventory ? LocalPlayers[0].info : NULL;
    if (p && p->pawn)
        for (size_t i = 0; i < p->pawn->inventory.size(); i++)
            all += " " + std::to_string(p->pawn->inventory[i].count) + (int(i) == p->invSlot ? "*" : "") + " of item " +
                   std::to_string(p->pawn->inventory[i].type);
    return all;
}

void Command_ViewMap_f()
{
    int n = COM.Argc() > 1 ? atoi(COM.Argv(1)) : 1;
    if (n >= 1 && n <= NUM_LOCALHUMANS)
        split_map[n - 1] = !split_map[n - 1];
}

/// Renders the game view
void GameInfo::Drawer()
{
    // draw the player views

    int n = ViewPlayers.size();
    n = min(n, cv_splitscreen.value + 1);

    // (animated textures advance in Map::Ticker: Hexen picks random frame lengths with P_Random, which
    // must not depend on how often the screen is drawn)

    for (int i = 0; i < n; i++)
    {
        // select correct viewport
        if (rendermode == render_opengl)
            oglrenderer->SetViewport(i);
        else
            R_SetViewport(i);

        PlayerInfo *p = ViewPlayers[i];
        int seat = SeatOfPlayer(p);
        bool show_map = cv_splitscreen.value && seat >= 0 && split_map[seat];

        // Skip rendering for players that haven't been added to a map yet
        // This can happen during split screen game startup when not all players
        // have been spawned into the map
        if (!p || !p->mp)
            continue;

        if (p->pov)
        {
            // the tic does this; a view not looked at since the player appeared still needs it
            if (!paused && p->viewz == fixed_t(1))
                p->CalcViewHeight();

            if (show_map)
            {
                // above the status bar, like the view it replaces
                SplitCell c = SplitViewCell(n, i, vid.width, vid.height);
                int bar = cv_viewsize.value > 10 ? 0 : hud.stbarheight / SplitShrink(n);
                automap.DrawView(seat, p->pawn, split_look[seat], c.x, c.y, c.w, c.h - bar);
            }
            else if (rendermode == render_opengl)
                oglrenderer->RenderPlayerView(p);
            else if (Scenery_Making())
            {
                Scenery_Look(p);
                R.R_RenderPlayerView(p);
                FrameDump_AfterFrame(state == GS_LEVEL); // before the messages and all that
            }
            else
                R.R_RenderPlayerView(p);
            if (!show_map)
            {
                match::LookForFriends(p);
                match::LookForFlags(p);
            }
        }

        if (rendermode == render_soft && cv_splitscreen.value)
            R_DrawSplitBarBack(SplitViewCell(1 + cv_splitscreen.value, i, vid.width, vid.height));
        if (rendermode == render_soft && n > 1)
            V_SetSplitHud(n, i);
        hud.Draw(p, i); // draw hud on top anyway (uses Texture::Draw funcs)
        I_PadDrawPanel(p, i);
        V_ResetSplitHud();
        if (devparm && rendermode == render_opengl) {
            GLenum err;
            while ((err = glGetError()) != GL_NO_ERROR)
                CONS_Printf("GL error after hud.Draw(%d): 0x%04x\n", i, err);
        }
    }

    // back to fullscreen rendering for menu, automap, console etc.
    if (rendermode == render_opengl)
    {
        oglrenderer->SetFullScreenViewport();
        if (devparm) {
            GLenum err;
            while ((err = glGetError()) != GL_NO_ERROR)
                CONS_Printf("GL error after SetFullScreenViewport(): 0x%04x\n", err);
        }
    }

    if (cv_splitscreen.value && n > 0)
    {
        // a cell that nobody has (3, 5 or 7 players) shows the scores
        int players = cv_splitscreen.value + 1;
        int cols, rows;
        SplitGrid(players, cols, rows);
        for (int i = players; i < cols * rows; i++)
        {
            SplitCell c = SplitViewCell(players, i, vid.width, vid.height);
            if (rendermode == render_opengl)
                oglrenderer->SetViewport(i);
            V_FillScreenBox(c.x, c.y, c.w, c.h, 0, 0, 0);
            hud.DrawSplitScores(i);
        }
        if (rendermode == render_opengl)
            oglrenderer->SetFullScreenViewport();
        V_DrawSplitFrame(players);
    }
    else
        vid.scaledofs = 0;

    // CONS_Printf("GI::Draw done\n");
}

//
// Distribute input events to the game subsystems
//
bool GameInfo::Responder(event_t *ev)
{
    // TODO allow spy mode changes even during the demo
    /*
    if (state == GS_LEVEL && ev->type == ev_keydown
        && ev->data1 == KEY_F12 && !cv_hiddenplayers.value)
      {
        Consoleplayer[0]->connection->rpcRequestPOVchange_c2s(-1);
        return true;
      }
    */

    // any key stops a demo and opens the menu, except while timing it (1x).
    // Menu::Open() ends the demo too: the menu is normally opened from Menu::Responder,
    // which runs first and never reaches this.
    if (demoplayback && !timingdemo && ev->type == ev_keydown)
    {
        CheckDemoStatus();
        Menu::Open();
        return true;
    }

    switch (state)
    {
        case GS_LEVEL:
            if (cht_Responder(ev))
                return true;
            if (hud.Responder(ev))
                return true; // HUD ate the event
            // Split screen: Tab turns player 1's view into their map and back.  The others
            // play on; "viewmap <player>" does the same for them.
            if (cv_splitscreen.value && ev->type == ev_keydown && ev->data1 == KEY_TAB)
            {
                split_map[0] = !split_map[0];
                return true;
            }
            if (automap.Responder(ev))
                return true; // automap ate it
            break;

        case GS_WAIT:
            if (NetWait_Responder(ev))
                return true;
            break;

        case GS_INTERMISSION:
            if (wi.Responder(ev))
                return true;
            break;

        case GS_FINALE:
            if (F_Responder(ev))
                return true; // finale ate the event
            break;

        case GS_DEMOPLAYBACK:           // any other key pops up menu if in demos
            if (ev->type == ev_keydown) // TODO rewrite "global keys" part
            {
                Menu::Open();
                return true;
            }
            return false;
            break;

        default:
            break;
    }

    // update current controlkey state
    if (G_MapEventsToControls(ev))
        return true;

    switch (ev->type)
    {
        case ev_keyup:
            return false; // always let key up events filter down

        case ev_keydown:
            switch (ev->data1)
            {
                case '-': // Screen size down
                    cv_viewsize.Set(cv_viewsize.value - 1);
                    S_StartLocalAmbSound(sfx_menu_adjust);
                    return true;

                case '+': // Screen size up
                    cv_viewsize.Set(cv_viewsize.value + 1);
                    S_StartLocalAmbSound(sfx_menu_adjust);
                    return true;

                default:
                    break;
            }
            return true;

        case ev_mouse:
            return true; // eat events

        default:
            break;
    }

    return false;
}

//==========================================================
//    Player manipulation
//==========================================================

/// returns player number 'num' if he is in the game, otherwise NULL
PlayerInfo *GameInfo::FindPlayer(int num)
{
    player_iter_t i = Players.find(num);
    if (i != Players.end())
        return i->second;

    return NULL;
}

/// returns player named 'name' or NULL
PlayerInfo *GameInfo::FindPlayer(const char *name)
{
    char *tail;
    int n = strtol(name, &tail, 10);

    if (tail != name)
        return FindPlayer(n); // by number

    for (player_iter_t i = Players.begin(); i != Players.end(); i++)
        if (i->second->name == name)
            return i->second;

    return NULL;
}

/// Tries to add a player into the game.
/// Returns NULL if unsuccesful.
PlayerInfo *GameInfo::AddPlayer(PlayerInfo *p)
{
    int n = Players.size();
    if (n >= maxplayers || !p)
        return NULL; // no room in game or no player given

    // NOTE: if maxplayers was just reduced below the current player count, excess players are
    // not automatically kicked here.  The cv_maxplayers action function (or a dedicated
    // SV_KickExcessPlayers pass) should handle that case.

    // player numbers range from 1 to maxplayers
    int pnum = p->number;
    if (pnum > maxplayers)
        pnum = 0; // pnum too high

    // check if pnum is free
    if (pnum > 0 && Players.count(pnum))
        pnum = 0; // pnum already taken

    // find first free player number, if necessary
    if (pnum <= 0)
    {
        for (int j = 1; j <= maxplayers; j++)
            if (Players.count(j) == 0)
            {
                pnum = j;
                break;
            }
    }

    // pnum is valid and free!
    p->number = pnum;
    Players[pnum] = p;
    multiplayer = (Players.size() > 1);
    if (server)
        GiveSides();

    return p;
}

/// Removes a player from game.
/// This and ClearPlayers are the ONLY ways a player should be removed.
bool GameInfo::RemovePlayer(int num)
{
    player_iter_t i = Players.find(num);

    if (i == Players.end())
        return false; // not found

    PlayerInfo *p = i->second;

    // remove avatar of player
    if (p->pawn)
    {
        p->pawn->player = NULL;
        p->pawn->Remove();
    }

    // NOTE the player has already been removed from any Maps

    if (p->connection)
        net->Kick(p);
    else
    {
        // must be local
        vector<PlayerInfo *>::iterator j;
        for (j = ViewPlayers.begin(); j != ViewPlayers.end(); j++)
            if (*j == p)
            {
                ViewPlayers.erase(j);
                break;
            }

        G_RemoveLocalPlayer(p);
    }

    if (spechit_player == p)
        spechit_player = NULL;
    delete p; // NOTE! because PI's are deleted, even local PI's must be dynamically allocated.
    Players.erase(i);
    return true;
}

/// Removes all players from a game.
void GameInfo::ClearPlayers()
{
    for (player_iter_t i = Players.begin(); i != Players.end(); i++)
    {
        PlayerInfo *p = i->second;

        // remove the player from the map
        if (p->mp)
            p->mp->RemovePlayer(p);

        // remove the player's avatar
        if (p->pawn)
        {
            p->pawn->player = NULL;
            p->pawn->Remove();
        }

        // a connection that outlives the player must not keep a pointer to it
        if (p->connection)
        {
            std::vector<PlayerInfo *> &cp = p->connection->player;
            cp.erase(std::remove(cp.begin(), cp.end(), p), cp.end());
        }
        delete p;
    }

    G_RemoveLocalPlayer(NULL);
    Players.clear();
    ViewPlayers.clear();
    hud.ST_Stop();
}

void GameInfo::Pause(bool on)
{
    paused = on;
    if (!paused && !Menu::active)
        I_GrabMouse();
    else
        I_UngrabMouse();
}



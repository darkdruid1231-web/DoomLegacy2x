// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: hu_stuff.cpp 504 2007-12-16 17:58:26Z smite-meister $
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
/// \brief Heads Up Display (everything that is rendered on the 3D view)

#include <ctype.h>

#include "chex.h"
#include "command.h"
#include "console.h"
#include "cvars.h"
#include "doomdef.h"

#include "d_event.h"
#include "chat.h"
#include "match_screens.h"
#include "modern.h"
#include "hud.h"
#include "splitlayout.h"

#include "g_game.h"
#include "g_input.h"
#include "g_pawn.h"
#include "g_player.h"

#include "keys.h"
#include "m_random.h"

#include "i_video.h"
#include "r_data.h"
#include "r_draw.h"
#include "r_main.h"
#include "screen.h"
#include "v_video.h"

#include "dstrings.h"
#include "w_wad.h"

#include "am_map.h"

#include "hardware/oglrenderer.hpp"

//======================================================================
//        HUD-related consvars
//======================================================================

void ST_Overlay_OnChange()
{
    hud.CreateOverlayWidgets();
}

static void HUD_Scale_OnChange()
{
    vid.RefreshUIScale();
    R_SetViewSize();
}

static const CV_PossibleValue_t hud_style_cons_t[] = {{0, "Bar"}, {1, "Minimal"}, {0, NULL}};

consvar_t cv_stbaroverlay = {"hud_overlay", "kahmf", CV_SAVE | CV_CALL, NULL, ST_Overlay_OnChange};
consvar_t cv_framerate    = {"framerate", "0", CV_SAVE, CV_OnOff};
// Size-1 arrays decay to pointers, including during static initialization.
// One table: three console variables, one pointer-holding global.
static consvar_t hud_ui_cvars[3] = {
    {"hud_scale", "auto", CV_SAVE | CV_CALL, NULL, HUD_Scale_OnChange},
    {"menu_scale", "auto", CV_SAVE | CV_FLOAT | CV_CALL, NULL, HUD_Scale_OnChange},
    {"hud_style", "Bar", CV_SAVE | CV_CALL, const_cast<CV_PossibleValue_t *>(hud_style_cons_t), HUD_Scale_OnChange},
};

// The table exists before main, so menu rows can take these addresses during
// static initialization. Registration happens later, in HUD::Startup.
consvar_t *HudScaleCvar() { return hud_ui_cvars; }
consvar_t *MenuScaleCvar() { return &hud_ui_cvars[1]; }
consvar_t *HudStyleCvar() { return &hud_ui_cvars[2]; }

static consvar_t *ChatMacro(int i)
{
    switch (i)
    {
        case 1: return consvar_t::FindVar("_chatmacro1");
        case 2: return consvar_t::FindVar("_chatmacro2");
        case 3: return consvar_t::FindVar("_chatmacro3");
        case 4: return consvar_t::FindVar("_chatmacro4");
        case 5: return consvar_t::FindVar("_chatmacro5");
        case 6: return consvar_t::FindVar("_chatmacro6");
        case 7: return consvar_t::FindVar("_chatmacro7");
        case 8: return consvar_t::FindVar("_chatmacro8");
        case 9: return consvar_t::FindVar("_chatmacro9");
        default: return consvar_t::FindVar("_chatmacro0");
    }
}

//======================================================================
//                          HEADS UP DISPLAY
//======================================================================

HUD hud;

class HudTip
{
    string tip;

  public:
    int lines;
    int time;

  public:
    HudTip(string &tip, int time);
    void Draw(int x, int y);
};


HUD::HUD()
{
    st_x = 0;
    st_y = BASEVIDHEIGHT;
    stbarheight = 0;
    st_palette = 0;
    st_active = false;
};

void HUD::Startup()
{
    CONS_Debug(dbg::CAT_GAME, "Starting up the Heads Up Display.\n");

    // client hud
    cv_stbaroverlay.Reg();
    cv_framerate.Reg();
    hud_ui_cvars[0].Reg();
    hud_ui_cvars[1].Reg();
    hud_ui_cvars[2].Reg();

    // first initialization
    Init();
}

void ST_LoadHexenData();
void ST_LoadHereticData();
void ST_LoadDoomData();

//  Initializes the HUD
//  sets the defaults border patch for the window borders.
void HUD::Init()
{
    //----------- cache all legacy.wad stuff here

    //----------- legacy.wad stuff ends

    switch (game.mode)
    {
        case gm_hexen:
            ST_LoadHexenData();
            break;
        case gm_heretic:
            ST_LoadHereticData();
            break;
        case gm_doom1:
        case gm_doom2:
            ST_LoadDoomData();
            break;
        default:
            break;
    }

    st_refresh = true;
}

bool HUD::Responder(event_t *ev)
{
    bool eatkey = false;

    if (ev->type != ev_keydown)
        return false;

    // only KeyDown events now...

    if (!chat_on)
    {
        // enter chat mode
        if (!modern::Wanted() && (ev->data1 == commoncontrols[gk_talk][0] || ev->data1 == commoncontrols[gk_talk][1]))
        {
            chat_on = true;
            return true;
        }
    }
    else
    {
        int k = ev->data1;

        // send a macro
        if (altdown)
        {
            k = k - '0';
            if (k > 9 || k < 0)
                return false;

            // kill (and send) the last message
            SendChat();

            // send the macro message
            chat_msg = ChatMacro(k)->str;
            SendChat();
            return true;
        }
        else
        {
            // chat input
            int c = ev->data2;

            if (c >= ' ' && c <= '_')
            {
                if (chat_msg.length() < 80)
                    chat_msg.push_back(c);
                return true;
            }
            else if (k == KEY_BACKSPACE)
            {
                if (!chat_msg.empty())
                    chat_msg.erase(--chat_msg.end());
                return true;
            }
            else if (k == KEY_ENTER)
            {
                SendChat();
                return true;
            }
            else if (k == KEY_ESCAPE)
            {
                chat_on = false;
                return true;
            }
        }
    }

    return eatkey;
}

void HUD::AddViewMessage(int player, const string &text, int tics)
{
    // at most three lines of them per view: the oldest goes first
    int count = 0;
    for (const view_message_t &m : view_messages)
        count += m.player == player;

    for (list<view_message_t>::iterator i = view_messages.begin(); count >= 3 && i != view_messages.end();)
        if (i->player == player)
        {
            i = view_messages.erase(i);
            count--;
        }
        else
            ++i;

    view_messages.push_back({player, tics, text});
}

/// Whose view this is, and what has just been told to them.
/// Size of split-screen text: it follows the screen, not the number of views.
static float SplitTextScale()
{
    return max(1.0f, vid.height / 320.0f);
}

void HUD::DrawViewInfo(PlayerInfo *p, int vp)
{
    SplitCell c = SplitViewCell(1 + cv_splitscreen.value, vp, vid.width, vid.height);
    float scale = SplitTextScale();

    // a string that would not fit across the view is made smaller
    auto line = [&](const char *str, bool centre, float y)
    {
        float w = max(1.0f, font_t::GetMenuFont()->StringWidth(str));
        float s = min(scale, (c.w - 4 * scale) / w);
        V_BeginTextBox(s, c.x + (centre ? (c.w - w * s) / 2 : 2 * scale), c.y + y * scale);
        font_t::GetMenuFont()->DrawString(0, 0, str, 0);
        V_EndTextBox(vp);
    };

    line((p->name + match::PlaceAfterName(p)).c_str(), true, 2);

    float y = 12;
    for (const view_message_t &m : view_messages)
        if (m.player == p->number)
        {
            line(m.text.c_str(), false, y);
            y += 10;
        }
}

int HUD::ViewHintHeight(int lines)
{
    return int(((font_t::GetMenuFont()->Height() + 1) * lines + 4) * SplitTextScale());
}

void HUD::DrawViewHint(int vp, const std::vector<std::string> &lines)
{
    const int views = 1 + cv_splitscreen.value;
    SplitCell c = SplitViewCell(views, vp, vid.width, vid.height);
    font_t *font = font_t::GetMenuFont();
    const float lh = font->Height() + 1;

    float wide = 1;
    for (const std::string &l : lines)
        wide = max(wide, font->StringWidth(l.c_str()));
    const float s = min(SplitTextScale(), 0.9f * c.w / wide);
    // above the status bar, which the map always has on the whole screen
    const float bar = views == 1 ? stbarheight : cv_viewsize.value > 10 ? 0 : stbarheight / SplitShrink(views);
    V_BeginTextBox(s, c.x + (c.w - wide * s) / 2, c.y + c.h - bar - (lh * lines.size() + 2) * s);
    for (size_t i = 0; i < lines.size(); i++)
        font->DrawString((wide - font->StringWidth(lines[i].c_str())) / 2, i * lh, lines[i].c_str(), V_WHITEMAP);
    V_EndTextBox(vp);
}

void HUD::DrawViewPanel(int vp, const std::vector<std::string> &lines, int cursor)
{
    SplitCell c = SplitViewCell(1 + cv_splitscreen.value, vp, vid.width, vid.height);
    font_t *font = font_t::GetMenuFont();
    const float lh = font->Height() + 1;

    float wide = 1;
    for (const std::string &l : lines)
        wide = max(wide, font->StringWidth(l.c_str()));
    const float high = lh * lines.size();
    const float s = min(SplitTextScale(), min(0.9f * c.w / wide, 0.62f * c.h / high));
    V_BeginTextBox(s, c.x + (c.w - wide * s) / 2, c.y + 0.2f * c.h);
    for (size_t i = 0; i < lines.size(); i++)
        font->DrawString(0, i * lh, lines[i].c_str(), int(i) == cursor ? 0 : V_WHITEMAP);
    V_EndTextBox(vp);
}

void HUD::DrawSplitScores(int cell)
{
    if (match::Active())
        return; // match::DrawInGame has them
    SplitCell c = SplitViewCell(1 + cv_splitscreen.value, cell, vid.width, vid.height);
    bool dm = cv_deathmatch.value;
    const char *score = dm ? "Frags" : "Kills";
    int rows = game.Players.size();
    float lh = font_t::GetMenuFont()->Height() + 2;

    // one line per player: name, health and score in columns
    float namew = font_t::GetMenuFont()->StringWidth("Player");
    for (GameInfo::player_iter_t i = game.Players.begin(); i != game.Players.end(); i++)
        namew = max(namew, font_t::GetMenuFont()->StringWidth(i->second->name.c_str()));
    float healthx = namew + 12;
    float scorex = healthx + font_t::GetMenuFont()->StringWidth("Health") + 12;
    float wide_w = scorex + font_t::GetMenuFont()->StringWidth(score);
    float wide_h = (rows + 1) * lh;

    // two lines per player, for a narrow cell
    float tall_w = max(namew, font_t::GetMenuFont()->StringWidth(va("100 HP   000 %s", score)));
    float tall_h = rows * (2 * lh + 2);

    // as large as the cell allows
    float wide = min(0.9f * c.w / wide_w, 0.9f * c.h / wide_h);
    float tall = min(0.9f * c.w / tall_w, 0.9f * c.h / tall_h);
    bool two = tall > wide;
    float s = min(two ? tall : wide, 2 * SplitTextScale());
    float w = two ? tall_w : wide_w;
    float h = two ? tall_h : wide_h;

    V_BeginTextBox(s, c.x + (c.w - w * s) / 2, c.y + (c.h - h * s) / 2);
    float y = 0;
    if (!two)
    {
        font_t::GetMenuFont()->DrawString(0, y, "Player", V_WHITEMAP);
        font_t::GetMenuFont()->DrawString(healthx, y, "Health", V_WHITEMAP);
        font_t::GetMenuFont()->DrawString(scorex, y, score, V_WHITEMAP);
        y += lh;
    }
    for (GameInfo::player_iter_t i = game.Players.begin(); i != game.Players.end(); i++)
    {
        PlayerInfo *p = i->second;
        int health = p->pawn ? max(0, p->pawn->health) : 0;
        int points = dm ? p->score : p->kills;
        font_t::GetMenuFont()->DrawString(0, y, p->name.c_str(), 0);
        if (two)
        {
            y += lh;
            font_t::GetMenuFont()->DrawString(0, y, va("%d HP   %d %s", health, points, score), V_WHITEMAP);
            y += lh + 2;
        }
        else
        {
            font_t::GetMenuFont()->DrawString(healthx, y, va("%d", health), 0);
            font_t::GetMenuFont()->DrawString(scorex, y, va("%d", points), 0);
            y += lh;
        }
    }
    V_EndTextBox(cell);
}

void HUD::Ticker()
{
    for (list<view_message_t>::iterator i = view_messages.begin(); i != view_messages.end();)
        if (--i->tics <= 0)
            i = view_messages.erase(i);
        else
            ++i;

    hud.hu_tick++;
    hud.hu_tick &= 7; // currently only to blink chat input cursor

    /*
    if ((game.mode == gm_heretic) && (gametic & 1))
      ChainWiggle = M_Random()&1;
    */

    int n = ViewPlayers.size();
    for (int i = 0; i < n; i++)
    {
        PlayerInfo *pl = ViewPlayers[i];

        // display player messages
        while (!pl->messages.empty())
        {
            PlayerInfo::message_t &m = pl->messages.front();
            match::Heard(pl, m.msg);
            // Message priority handled by replacement order in the message queue

            // in split screen a message belongs to its player's view, not to the whole screen
            if (cv_splitscreen.value && (m.type == PlayerInfo::M_CONSOLE || m.type == PlayerInfo::M_HUD))
            {
                int tics = m.type == PlayerInfo::M_HUD ? m.extradata : cons_msgtimeout.value * TICRATE;
                printf("%s: %s\n", pl->name.c_str(), m.msg.c_str());
                AddViewMessage(pl->number, m.msg, tics);
                pl->messages.pop_front();
                continue;
            }

            switch (m.type)
            {
                case PlayerInfo::M_CONSOLE:
                    if (match::AboutDeath(m.msg))
                        CONS_Printf("%s\n", m.msg.c_str());
                    else
                        CONS_Message("%s\n", m.msg.c_str());
                    break;
                case PlayerInfo::M_HUD:
                    tips.push_back(new HudTip(m.msg, m.extradata));
                    break;
            }

            pl->messages.pop_front();
        }

        // dead players see the frag roster
        if (cv_deathmatch.value)
            drawscore = (!pl->pawn || (pl->pawn->flags & MF_CORPSE));
    }

    // deathmatch rankings overlay if press key or while in death view
    if (cv_deathmatch.value || match::Active())
    {
        if (G_GetKeyState(commoncontrols[gk_scores][0]) || G_GetKeyState(commoncontrols[gk_scores][1]))
            drawscore = !chat_on;
        else if (!cv_deathmatch.value)
            drawscore = false;
    }
    else
        drawscore = false;
}

//======================================================================
//                             CHAT
//======================================================================

void HUD::SendChat()
{
    // send the message, get out of chat mode
    if (chat_msg.length() > 3)
        COM.PrependText(va("say %s", chat_msg.c_str()));

    chat_msg.clear();
    chat_on = false;
}

//======================================================================
//                         HEADS UP DRAWING
//======================================================================

// Draw a column of rankings stored in fragtable
//  Quick-patch for the Cave party 19-04-1998 !!
void HU_DrawRanking(
    const char *title, int x, int y, fragsort_t *fragtable, int scorelines, bool large, int white)
{
    int colornum;

    if (game.mode == gm_heretic)
        colornum = 230;
    else
        colornum = 0x78;

    if (title)
        font_t::GetMenuFont()->DrawString(x, y - 14, title, V_SCALE);

    // draw rankings
    for (int i = 0; i < scorelines; i++)
    {
        // draw color background
        int color = translationtables[fragtable[i].color][colornum];
        V_DrawFill(x - 1, y - 1, large ? 40 : 26, 9, color);

        // draw frags count
        char num[12];
        sprintf(num, "%3i", fragtable[i].count);
        font_t::GetMenuFont()->DrawString(x + (large ? 32 : 24) - font_t::GetMenuFont()->StringWidth(num), y, num, V_SCALE);

        // draw name
        font_t::GetMenuFont()->DrawString(x + (large ? 64 : 29),
                             y,
                             fragtable[i].name,
                             ((fragtable[i].num == white) ? V_WHITEMAP : 0) | V_SCALE);

        y += 12;
        if (y >= BASEVIDHEIGHT)
            break; // dont draw past bottom of screen
    }
}

//  draw Deathmatch Rankings
void HU_drawDeathmatchRankings()
{
    fragsort_t *fragtab;

    // draw the ranking title panel
    Material *rankings = materials.Get("RANKINGS");
    if (rankings)
        rankings->Draw((BASEVIDWIDTH - rankings->worldwidth) / 2, 5, V_SCALE);

    // GetFrags allocates fragtab; caller frees it below
    int scorelines = game.GetFrags(&fragtab, 0);
    if (!fragtab)
        return;

    // Fab:25-04-98: when you play, you quickly see your frags because your
    //   name is displayed white, when playback demo, you quicly see who's the
    //   view.
    PlayerInfo *whiteplayer = ViewPlayers[0];

    if (scorelines > 9)
        scorelines = 9; // dont draw past bottom of screen, show the best only

    if (cv_teamplay.value == 0)
        HU_DrawRanking(NULL, 80, 70, fragtab, scorelines, true, whiteplayer->number);
    else
    {
        // draw the frag to the right
        //        HU_drawRanking("Individual",170,70,fragtab,scorelines,true,whiteplayer);

        // and the team frag to the left
        HU_DrawRanking("Teams", 80, 70, fragtab, scorelines, true, whiteplayer->team);
    }
    delete[] fragtab;
}

void HUD::Draw(PlayerInfo *p, int vp)
{
    if (!st_active || !p)
        return;

    // update widget data
    UpdateWidgets(p, vp);

    // Do red-/gold-shifts from damage/items
    if (!cv_splitscreen.value)
    {
        if (vp == 0)
            PaletteFlash(p);
        ST_Drawer(vp);
        return;
    }

    // Split screen: the screen keeps its normal palette, and each view is tinted by itself.
    if (st_palette != 0)
    {
        vid.SetPalette(0);
        st_palette = 0;
    }
    int palette = FlashPalette(p); // before ST_Drawer: it uses what UpdateWidgets just set
    ST_Drawer(vp);
    DrawViewInfo(p, vp);
    if (palette)
        V_TintView(1 + cv_splitscreen.value, vp, palette);
}

//
//  Heads up display drawer, called each frame
//
void HUD::DrawCommon()
{
#define HU_INPUTX 0
#define HU_INPUTY 0

    // draw chat string plus cursor
    if (chat_on)
    {
        float cx = HU_INPUTX;
        cx += font_t::GetMenuFont()->DrawString(cx, HU_INPUTY, chat_msg.c_str(), V_SCALE | V_WHITEMAP);
        if (hud.hu_tick < 4)
            font_t::GetMenuFont()->DrawCharacter(cx, HU_INPUTY, '_', V_WHITEMAP | V_SCALE);
    }

    float top = 26;
    if (match::Active())
        top = match::DrawInGame(drawscore);
    else if (drawscore) // draw deathmatch rankings
        HU_drawDeathmatchRankings();

    chat::Draw(top);

    DrawTips();
    DrawPics();
    st_refresh = false;
}

//======================================================================
//                          PLAYER TIPS
//======================================================================

HudTip::HudTip(string &text, int tiptime)
{
    // x = (BASEVIDWIDTH - largestline) / 2
    // y = ((BASEVIDHEIGHT - (numlines * 8)) / 2

    tip = text;
    const char *t = tip.c_str();
    time = tiptime;
    lines = 1;
    int n = tip.length();
    int last_space = -1;
    int cline = 0;

    // Word wrap: respects explicit newlines; further wrapping is a refinement
    // crappy word wrap
    for (int i = 0; i < n; i++)
    {
        if (tip[i] == '\n')
        {
            lines++;
            cline = i + 1;
            last_space = -1;
            continue;
        }

        if (isspace(tip[i]))
            last_space = i;

        int clen = i - cline;
        if (clen >= 128 || font_t::GetMenuFont()->StringWidth(&t[cline], clen) + 16 >= BASEVIDWIDTH)
        {
            if (last_space == -1 || i - last_space > 32)
            {
                tip[i] = '\n'; // mangle really long words...
                i--;
            }
            else
            {
                tip[last_space] = '\n';
                i = last_space - 1;
            }
            continue;
        }
    }
}

void HudTip::Draw(int x, int y)
{
    time--;
    font_t::GetMenuFont()->DrawString(x, y, tip.c_str(), V_SCALE);
}

void HUD::DrawTips()
{
    int cy = 32; // cursor y
    list<HudTip *>::iterator i, j;
    for (i = tips.begin(); i != tips.end();)
    {
        j = i; // because erase invalidates the iterator, we must use a copy
        HudTip *h = *i;
        i++;

        if (h->time > 0)
        {
            h->Draw(8, cy);
            cy += h->lines * 8;
        }
        else
        {
            delete h;
            tips.erase(j);
        }
    }
}

//======================================================================
//                           FS HUD Grapics!
//======================================================================

class HudPic
{
  protected:
    int xpos, ypos;
    Material *data;

  public:
    bool draw;

  public:
    void Set(int lump, int x, int y)
    {
        xpos = x;
        ypos = y;
        data = materials.GetLumpnum(lump);
        draw = true;
    };

    void Draw()
    {
        if (!draw)
            return;
        if (xpos >= vid.width || ypos >= vid.height)
            return;
        if ((xpos + data->worldwidth) < 0 || (ypos + data->worldheight) < 0)
            return;

        if (D_IsChexQuest() && ypos == -1)
        {
            // 1x v_video.c:1696: Chex Quest newmaps black bars and crosshairs
            // (FraggleScript pics drawn at y == -1) are drawn from (0,0),
            // stretched across the full screen width.
            data->DrawStretched(0, 0, vid.width, data->worldheight * vid.fdupy);
            return;
        }

        data->Draw(xpos, ypos, V_SCALE);
    };
};

// creates a new HUD picture, returns a handle
int HUD::GetFSPic(int lumpnum, int x, int y)
{
    int n = pics.size();

    // find the first free slot
    for (int i = 0; i < n; i++)
    {
        if (pics[i])
            continue;

        pics[i] = new HudPic;
        pics[i]->Set(lumpnum, x, y);
        return i;
    }

    // no free slots, add a new one
    pics.push_back(new HudPic);
    pics[n]->Set(lumpnum, x, y);
    return n;
}

// deletes a HUD picture
// returns true if there was some problem
bool HUD::DeleteFSPic(int handle)
{
    if (handle < 0 || handle >= int(pics.size()) || pics[handle] == NULL)
        return true;

    delete pics[handle];
    pics[handle] = NULL;
    return false;
}

// modifies an existing HUD picture
bool HUD::ModifyFSPic(int handle, int lump, int x, int y)
{
    if (handle < 0 || handle >= int(pics.size()) || pics[handle] == NULL)
        return true;

    pics[handle]->Set(lump, x, y);
    return false;
}

bool HUD::DisplayFSPic(int handle, bool newval)
{
    if (handle < 0 || handle >= int(pics.size()) || pics[handle] == NULL)
        return true;

    pics[handle]->draw = newval;
    return false;
}

void HUD::DrawPics()
{
    int n = pics.size();
    for (int i = 0; i < n; i++)
        if (pics[i])
            pics[i]->Draw();
}

//======================================================================
//                 HUD MESSAGES CLEARING FROM SCREEN
//======================================================================

//  Clear old messages from the borders around the view window
//  (only for reduced view, refresh the borders when needed)
//
//  startline  : y coord to start clear,
//  clearlines : how many lines to clear.
//

void HUD::HU_Erase()
{
    int y, yoffset;

    if (con_clearlines == hud.oldclearlines && !con_hudupdate && !chat_on)
        return;

    // clear the other frame in double-buffer modes
    bool secondframe = (con_clearlines != hud.oldclearlines);

    // clear the message lines that go away, so use _hud.oldclearlines_
    int bottomline = hud.oldclearlines;
    hud.oldclearlines = con_clearlines;
    if (chat_on && bottomline < 8)
        bottomline = 8;

    if (automap.active || viewwindowx == 0) // hud msgs don't need to be cleared
        return;

    if (rendermode == render_opengl)
    {
        // refresh just what is needed from the view borders
        OGLRenderer::DrawViewBorder();
        con_hudupdate = secondframe;
    }
    else
    { // software mode copies view border pattern & beveled edges from the backbuffer
        int topline = 0;
        for (y = topline, yoffset = y * vid.width; y < bottomline; y++, yoffset += vid.width)
        {
            if (y < viewwindowy || y >= viewwindowy + viewheight)
                R_VideoErase(yoffset, vid.width); // erase entire line
            else
            {
                R_VideoErase(yoffset, viewwindowx); // erase left border
                // erase right border
                R_VideoErase(yoffset + viewwindowx + viewwidth, viewwindowx);
            }
        }
        con_hudupdate = false; // if it was set..
    }
}

//======================================================================
//                    CHAT MACROS COMMAND & VARS
//======================================================================

// better do HackChatmacros() because the strings are NULL !!

consvar_t cv_chatmacro1 = {"_chatmacro1", NULL, CV_SAVE, NULL};
consvar_t cv_chatmacro2 = {"_chatmacro2", NULL, CV_SAVE, NULL};
consvar_t cv_chatmacro3 = {"_chatmacro3", NULL, CV_SAVE, NULL};
consvar_t cv_chatmacro4 = {"_chatmacro4", NULL, CV_SAVE, NULL};
consvar_t cv_chatmacro5 = {"_chatmacro5", NULL, CV_SAVE, NULL};
consvar_t cv_chatmacro6 = {"_chatmacro6", NULL, CV_SAVE, NULL};
consvar_t cv_chatmacro7 = {"_chatmacro7", NULL, CV_SAVE, NULL};
consvar_t cv_chatmacro8 = {"_chatmacro8", NULL, CV_SAVE, NULL};
consvar_t cv_chatmacro9 = {"_chatmacro9", NULL, CV_SAVE, NULL};
consvar_t cv_chatmacro0 = {"_chatmacro0", NULL, CV_SAVE, NULL};

// set the chatmacros original text, before config is executed
// if a dehacked patch was loaded, it will set the hacked texts,
// but the config.cfg will override it.
//
void HU_HackChatmacros()
{
    // this is either the original text, or dehacked ones
    cv_chatmacro0.defaultvalue = HUSTR_CHATMACRO0;
    cv_chatmacro1.defaultvalue = HUSTR_CHATMACRO1;
    cv_chatmacro2.defaultvalue = HUSTR_CHATMACRO2;
    cv_chatmacro3.defaultvalue = HUSTR_CHATMACRO3;
    cv_chatmacro4.defaultvalue = HUSTR_CHATMACRO4;
    cv_chatmacro5.defaultvalue = HUSTR_CHATMACRO5;
    cv_chatmacro6.defaultvalue = HUSTR_CHATMACRO6;
    cv_chatmacro7.defaultvalue = HUSTR_CHATMACRO7;
    cv_chatmacro8.defaultvalue = HUSTR_CHATMACRO8;
    cv_chatmacro9.defaultvalue = HUSTR_CHATMACRO9;

    // register chatmacro vars ready for config.cfg
    cv_chatmacro0.Reg();
    cv_chatmacro1.Reg();
    cv_chatmacro2.Reg();
    cv_chatmacro3.Reg();
    cv_chatmacro4.Reg();
    cv_chatmacro5.Reg();
    cv_chatmacro6.Reg();
    cv_chatmacro7.Reg();
    cv_chatmacro8.Reg();
    cv_chatmacro9.Reg();
}

//  chatmacro <0-9> "chat message"
//
void Command_Chatmacro_f()
{
    if (COM.Argc() < 2)
    {
        CONS_Printf("chatmacro <0-9> : view chatmacro\n"
                    "chatmacro <0-9> \"chat message\" : change chatmacro\n");
        return;
    }

    int i = atoi(COM.Argv(1)) % 10;

    if (COM.Argc() == 2)
    {
        CONS_Printf("chatmacro %d is \"%s\"\n", i, ChatMacro(i)->str);
        return;
    }

    // change a chatmacro
    ChatMacro(i)->Set(COM.Argv(2));
}

// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: menu.cpp 570 2009-11-27 23:57:47Z smite-meister $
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
/// \brief Legacy menu. Sliders and icons. Kinda widget stuff.
///
/// NOTE:
///  The menu is scaled to the screen size. In software mode the scaling is always an
///  integer multiple of the original size, so that the graphics look good.

#include <ctype.h>
#include <fcntl.h>
#include <unistd.h>
#include <array>

#include "interp.h"
#include "command.h"
#include "console.h"
#include "cvars.h"
#include "n_netwait.h"
#include "b_bot.h"
#include "doomdef.h"

#include "m_menu.h"
#include "modern.h"
#include "save_info.h"
#include "m_misc.h"
#include "menu_scroll.h"
#include "widget.h"
#include "backends/SoftwareRenderBackend.h"
#include "backends/IMenuBackend.h"
#include "backends/ProductionMenuBackend.h"
#include "menudef.h"

#include "d_event.h"
#include "dstrings.h"

#include "r_data.h"
#include "r_draw.h"
#include "r_main.h"
#include "r_sprite.h"

#include "g_decorate.h"
#include "g_game.h"
#include "g_input.h"
#include "g_level.h"
#include "g_mapinfo.h"
#include "g_pawn.h"
#include "g_player.h"

#include "i_pad.h"
#include "i_system.h"
#include "sounds.h"

#include "hud.h"
#include "i_video.h"
#include "v_video.h"

#include "keys.h"
#include "m_archive.h"
#include "w_wad.h"
#include "z_zone.h"

#include "n_interface.h"
#include "menu_helpers.h"  // M_DrawSlider, M_DrawTextBox, M_DrawThermo

/// This is a shorthand macro for constructing menus.
#define ITEMS(x) (sizeof(x) / sizeof(menuitem_t)), (x)

#define LINEHEIGHT 16
#define FONTBHEIGHT 20
#define SMALLLINEHEIGHT 8
#define STRINGHEIGHT 10
#define OPTIONHEIGHT 10 // one of the choices of an open setting
#define TEXTBOXHEIGHT 34
// the player preview on the player setup screen, in pixels
#define PLBOXX 228
#define PLBOXW 64
#define PLBOXH (game.mode >= gm_heretic ? 80 : 72) // whole border tiles
#define PLAYER_VALUES_END 216 // the values end left of it
#define SLIDER_RANGE 10
#define SLIDER_WIDTH (8 * SLIDER_RANGE + 6)
#define MAXSTRINGLENGTH 32

// forward references
extern Menu MainMenuDef, SinglePlayerDef, MultiPlayerDef, SetupPlayerDef, EpiDef, ClassDef,
    SkillDef, OptionsDef, VidModeDef, ControlDef, SoundDef, ReadDef2, ReadDef1, SaveDef, LoadDef,
    ControlDef2, GameOptionDef, NetOptionDef, VideoOptionsDef, OpenGLOptionDef, MouseOptionsDef,
    Mouse2OptionsDef, ServerOptionsDef, QualitySettingsDef, InputSettingsDef,
    LocalPlayDef, OnlinePlayDef, PlayerSetupDef, HostGameDef,
    OGL_PostFXDef, OGL_DeferredDef;

static short (*setup_gc)[2] =
    commoncontrols; // pointer to the gamecontrols of the player being edited
static int controltochange;

static Material *paused_tex = NULL;

static bool menu_use_newui = true;
static bool menu_dropdown_open = false;
static int menu_dropdown_index = 0;
static int menu_dropdown_item = -1;

/// What a finger or the mouse can hit, as it was last drawn.  The last one is on top.
struct Spot
{
    enum kind_t { ROW, SLIDER, OPTION, MODE, KEY, SCROLL, YESNO } kind;
    float x, y, w, h;
    int value; ///< row, choice or key
};
static std::vector<Spot> spots;
static bool pointer_used = false; ///< by finger or mouse, so it needs a way back

static const Spot *SpotAt(float x, float y)
{
    for (size_t i = spots.size(); i-- > 0;)
        if (x >= spots[i].x && x < spots[i].x + spots[i].w && y >= spots[i].y && y < spots[i].y + spots[i].h)
            return &spots[i];
    return NULL;
}

static Material *menu_panel = NULL;
static Material *menu_header = NULL;
static Material *menu_focus = NULL;

// Per-menu WidgetPanel cache. Built lazily on first DrawMenuModern() call for
// each Menu object and freed when the menu system shuts down.
#include <map>
#include <functional>
static std::map<Menu *, WidgetPanel *> s_widget_panels;

// Optional widget factory overrides: when MenuToWidgetPanel() encounters a
// consvar pointer that has a registered factory, it calls the factory instead
// of creating a plain OptionWidget.  Populated during menu system startup.
static std::map<consvar_t *, std::function<Widget *()>> s_cvar_widget_factories;

struct MenuStyle
{
    int panel_margin;
    int panel_padding;
    int row_height;
    int header_height;
    int value_box_w;
    int value_box_h;
    int footer_gap;
};

extern consvar_t cv_menustyle; // modern.cpp

static const MenuStyle menu_style = {
    18, // panel_margin
    10, // panel_padding
    16, // row_height
    18, // header_height
    120, // value_box_w
    14, // value_box_h
    10 // footer_gap
};

//===========================================================================
//  Menu item class
//===========================================================================
// menuitem_t and its validating constructors are now defined in m_menu.h.

//==========================================================================
//        Message box
//==========================================================================

/// The font menu text is written in.
static inline font_t *MenuText()
{
    return font_t::GetMenuFont();
}

#define YESNO_BUTTONS "\n[ YES ]          [ NO ]"

/// \brief Message box used in the menu
class MsgBox
{
    friend class Menu;
    typedef bool (*eventhandler_t)(struct event_t *ev);

  public:
    enum msgbox_t
    {
        NOTHING = 0, ///< Text is displayed until the user does something.
        YESNO,       ///< routine is called with 'y' or 'n' as parameter
        EVENTHANDLER ///< Full event handler.
    };

  private:
    bool active;
    int x, y, width, height; // in screen coordinates (320x200)
    char *text;
    bool buttons = false; ///< its last line is a yes and a no to touch
    msgbox_t type;
    union
    {
        menufunc_t routine;
        eventhandler_t handler;
    } func;

  public:
    MsgBox()
    {
        active = false;
    };

    // shows a message in a box
    void Set(const char *str, menufunc_t routine = NULL, msgbox_t btype = NOTHING);
    void SetHandler(const char *str, eventhandler_t routine);
    void SetText(const char *str);
    void Draw();
    void Input(event_t *ev);
    void Close();
    bool Active() const
    {
        return active;
    };
    /// Yes and no to touch, for a question that came before the finger.
    void AddButtons()
    {
        if (!active || type != YESNO || buttons)
            return;
        buttons = true;
        SetText((std::string(text) + "\n" + YESNO_BUTTONS).c_str());
    }
};

/// message box used by the menu
static MsgBox mbox;

/// Set by Menu::Init: before that (and in the engine tests) there is nowhere to show a message.
static bool menus_ready = false;


void M_StartMessage(const char *str)
{
    if (!menus_ready)
        return;
    Menu::Open(); // open menu
    mbox.Set(str, NULL, MsgBox::NOTHING);
}

void MsgBox::Set(const char *str, menufunc_t f, msgbox_t boxtype)
{
    type = boxtype;
    if (type != EVENTHANDLER)
        func.routine = f;
    else
        I_Error("MsgBox: Wrong messagebox type\n");
    buttons = type == YESNO && pointer_used && !modern::Wanted();
    const std::string answers = buttons                                     ? YESNO_BUTTONS
                                : type == YESNO && !modern::Wanted() ? I_PadYesNo()
                                                                     : "";
    SetText(answers.empty() ? str : (std::string(str) + "\n" + answers).c_str());
}

void MsgBox::SetHandler(const char *str, eventhandler_t f)
{
    type = EVENTHANDLER;
    func.handler = f;
    SetText(str);
}

#define MAXMSGLINELEN 256
void MsgBox::SetText(const char *str)
{
    if (text)
        Z_Free(text);

    text = Z_StrDup(str);
    active = true;

    // draw a textbox around the message
    // compute max rowlength and the number of lines

    int rows = 1;
    int columns = 0;  // of the longest line
    float widest = 0; // of the widest, in the font it is drawn in

    int rowlength = 0;
    for (char *p = text;; p++)
    {
        if (*p && *p != '\n')
        {
            rowlength++;
            continue;
        }
        columns = max(columns, rowlength);
        widest = max(widest, MenuText()->StringWidth(p - rowlength, rowlength));
        rowlength = 0;
        if (!*p)
            break;
        rows++;
    }

    if (columns > MAXMSGLINELEN)
    {
        CONS_Printf("MsgBox::SetText: too long segment in %s\n", text);
        active = false;
        return;
    }

    height = 16 * ceil(rows * MenuText()->Height() / 16);
    width = 16 * ceil(widest / 16);

    x = (BASEVIDWIDTH - width) / 2;
    y = (BASEVIDHEIGHT - height) / 2;
}

void MsgBox::Draw()
{
    if (modern::Wanted())
    {
        modern::DrawMessage(text, type == YESNO ? 1 : type == EVENTHANDLER ? 2 : 0);
        return;
    }
    char *p;
    char *s = text;
    int slength;
    float ytemp = y;

    M_DrawTextBox(x, y, width, height);

    for (p = text; *p; p++)
    {
        if (*p == '\n')
        {
            slength = p - s;

            *p = '\0';
            MenuText()->DrawString(
                (BASEVIDWIDTH - MenuText()->StringWidth(s, slength)) / 2, ytemp, s, V_SCALE);
            ytemp += MenuText()->Height();
            s = p + 1;
            *p = '\n';
        }
    }

    // last line
    slength = p - s;
    const float w = MenuText()->StringWidth(s, slength);
    MenuText()->DrawString((BASEVIDWIDTH - w) / 2, ytemp, s, V_SCALE);
    if (buttons)
    {
        spots.push_back({Spot::YESNO, BASEVIDWIDTH / 2 - w / 2 - 8, ytemp - 6, w / 2 + 8, 24, 'y'});
        spots.push_back({Spot::YESNO, BASEVIDWIDTH / 2.0f, ytemp - 6, w / 2 + 8, 24, 'n'});
    }
}

// Messagebox receives input (basically a keydown event)
void MsgBox::Input(event_t *ev)
{
    switch (type)
    {
        case YESNO:
        {
            if (ev->type != ev_keydown)
                return;

            char ch = ev->data1;
            if (ch == ' ' || ch == 'n' || ch == 'y' || ch == KEY_ESCAPE)
            {
                func.routine(ch);
                S_StartLocalAmbSound(sfx_menu_close);
                Close();
            }
        }
        break;

        case EVENTHANDLER:
            // an event handler mbox
            if (func.handler(ev))
                Close();
            break;

        default:
            if (ev->type == ev_keydown)
                Close();
    }
}

void MsgBox::Close()
{
    active = false;
}

// default message handler
void M_StopMessage(int choice)
{
    // Menu::SetupNextMenu(MessageDef.parent);
    mbox.Close();
    S_StartLocalAmbSound(sfx_menu_close);
}

//===========================================================================
//       Textbox
//===========================================================================

/// \brief For text input in the menu
class TextBox
{
    friend class Menu;

    bool active;
    menuitem_t *item;
    consvar_t *cv;
    string text;
    menufunc_t callback;
    int parameter;

  public:
    TextBox()
    {
        active = false;
    };
    bool Active() const
    {
        return active;
    };

    void Show(const menuitem_t *m); ///< the on-screen keyboard

    void Open(menuitem_t *m)
    {
        active = true;
        item = m;
        item->flags |= IT_TEXTBOX_IN_USE;
        cv = item->GetCV();
        text = cv->str;
        callback = NULL;
        Show(m);
    };

    // perhaps not as nice as it could be...
    void OpenCallback(menuitem_t *m, const char *str, menufunc_t cb, int param)
    {
        active = true;
        item = m;
        item->flags |= IT_TEXTBOX_IN_USE;
        cv = NULL;
        text = str;
        callback = cb;
        parameter = param;
        Show(m);
    }

    void Input(unsigned char ch);
    inline const char *GetText() const
    {
        return text.c_str();
    };
};

/// Textbox for the menu
static TextBox textbox;

/*
// TODO HexBox
void M_HandleFogColor(char key)
{
  int      i, l;
  char temp[8]{};

  switch (key)
    {
    case KEY_BACKSPACE:
      S_StartLocalAmbSound(sfx_menu_adjust);
      strcpy(temp, cv_grfogcolor.str);
      strcpy(cv_grfogcolor.str, "000000");
      l = strlen(temp)-1;
      for (i=0; i<l; i++)
        cv_grfogcolor.str[i+6-l] = temp[i];
      break;

    default:
      if ((key >= '0' && key <= '9') ||
          (key >= 'a' && key <= 'f') ||
          (key >= 'A' && key <= 'F'))
        {
          S_StartLocalAmbSound(sfx_menu_adjust);
          strcpy(temp, cv_grfogcolor.str);
          strcpy(cv_grfogcolor.str, "000000");
          l = strlen(temp);
          for (i=0; i<l; i++)
            cv_grfogcolor.str[5-i] = temp[l-i];
          cv_grfogcolor.str[5] = key;
        }
      break;
    }
}
*/

void TextBox::Show(const menuitem_t *m)
{
    const int row = m - Menu::currentMenu->items;
    for (const Spot &s : spots)
        if (s.kind == Spot::ROW && s.value == row)
        {
            I_StartTyping(s.x, s.y, s.w, s.h);
            return;
        }
    I_StartTyping(0, 0, BASEVIDWIDTH, STRINGHEIGHT); // not drawn yet
}

void TextBox::Input(unsigned char ch)
{
    int n = text.length();
    switch (ch)
    {
        case KEY_BACKSPACE:
            if (n > 0)
                text.resize(n - 1);
            break;

        case KEY_ENTER:
            if (callback)
            {
                callback(parameter);
                callback = NULL;
            }
            else
                cv->Set(text.c_str());
            S_StartLocalAmbSound(sfx_menu_choose);
            // fallthru

        case KEY_ESCAPE:
            text.clear();
            item->flags &= ~IT_TEXTBOX_IN_USE;
            I_StopTyping();
            item = NULL;
            cv = NULL;
            active = false;
            break;

        default:
            if (ch >= 32 && ch <= 127 && n < MAXSTRINGLENGTH - 1)
            {
                text += ch;
                S_StartLocalAmbSound(sfx_menu_adjust);
            }
            break;
    }
}

//===========================================================================
//  Misc. crap
//===========================================================================

void BeginGame(int episode, int skill, bool public_server);

static vector<int> allowed_pawntypes;

int M_WalkTics()
{
    return int(I_GetTics() / 2);
}

const vector<int> &M_PawnTypes()
{
    return allowed_pawntypes;
}

// shhh... what am I doing... nooooo!
static int vidm_testingmode;
static int vidm_previousmode;
static int vidm_current;
static int vidm_nummodes;
static int vidm_column_size;

//===========================================================================
//  Drawing routines
//===========================================================================

/// Draws a menu slider (thermometer? thermostat?)
void M_DrawThermo(int x, int y, consvar_t *cv)
{
    const char *leftlump = NULL, *rightlump = NULL, *centerlump[2]{}, *cursorlump = NULL;
    bool raven = (game.mode >= gm_heretic);
    int xx = x;

    if (raven)
    {
        xx -= 32 - 8;
        leftlump = "M_SLDLT";
        rightlump = "M_SLDRT";
        centerlump[0] = "M_SLDMD1";
        centerlump[1] = "M_SLDMD2";
        cursorlump = "M_SLDKB";
    }
    else
    {
        leftlump = "M_THERML";
        rightlump = "M_THERMR";
        centerlump[0] = "M_THERMM";
        centerlump[1] = "M_THERMM";
        cursorlump = "M_THERMO";
    }
    Material *p = materials.Get(leftlump);
    p->Draw(xx, y, V_SCALE);

    xx += int(p->worldwidth - p->leftoffs);
    for (int i = 0; i < 16; i++)
    {
        materials.Get(centerlump[i & 1])->Draw(xx, y, V_SCALE);
        xx += 8;
    }
    materials.Get(rightlump)->Draw(xx, y, 0 | V_SCALE);

    xx = (cv->value - cv->PossibleValue[0].value) * (15 * 8) /
         (cv->PossibleValue[1].value - cv->PossibleValue[0].value);

    materials.Get(cursorlump)->Draw((x + 8) + xx, raven ? y + 7 : y, V_SCALE);
}

///  A smaller 'Thermo', with range given as percents (0-100)
void M_DrawSlider(int x, int y, int range)
{
    if (range < 0)
        range = 0;
    if (range > 100)
        range = 100;

    materials.Get("M_SLIDEL")->Draw(x - 8, y, 0 | V_SCALE);

    for (int i = 0; i < SLIDER_RANGE; i++)
        materials.Get("M_SLIDEM")->Draw(x + i * 8, y, 0 | V_SCALE);

    materials.Get("M_SLIDER")->Draw(x + SLIDER_RANGE * 8, y, 0 | V_SCALE);

    // draw the slider cursor
    current_colormap = whitemap;
    materials.Get("M_SLIDEC")->Draw(x + ((SLIDER_RANGE - 1) * 8 * range) / 100, y, V_SCALE | V_MAP);
}

/*
void M_DrawEmptyCell(Menu *menu, int item)
{
  materials.Get("M_CELL1")->Draw(menu->x - 10, menu->y+item*LINEHEIGHT - 1, 0 | V_SCALE);
}

void M_DrawSelCell(Menu *menu, int item)
{
  materials.Get("M_CELL2")->Draw(menu->x - 10, menu->y+item*LINEHEIGHT - 1, 0 | V_SCALE);
}
*/

///  Draw a textbox, like Quake does, because sometimes it's difficult
///  to read the text with all the stuff in the background...
void M_DrawTextBox(int x, int y, int width, int height)
{
    // the parameters give the position and size of the text area, the borders are drawn around it
    int step, boff;

    if (game.mode >= gm_heretic)
    {
        step = 16;
        boff = 4; // borderoffset
    }
    else
    {
        step = 8;
        boff = 8;
    }

    // draw left side
    int cx = x - boff;
    int cy = y - boff;
    window_border[BRDR_TL]->Draw(cx, cy, V_SCALE);
    for (cy = y; cy < y + height; cy += step)
        window_border[BRDR_L]->Draw(cx, cy, V_SCALE);
    window_border[BRDR_BL]->Draw(cx, cy, V_SCALE);

    // draw middle
    window_background->DrawFill(x, y, width, height);
    for (cx = x; cx < x + width; cx += step)
    {
        window_border[BRDR_T]->Draw(cx, y - boff, V_SCALE);
        window_border[BRDR_B]->Draw(cx, cy, V_SCALE);
    }

    // draw right side
    window_border[BRDR_TR]->Draw(cx, y - boff, V_SCALE);
    for (cy = y; cy < y + height; cy += step)
        window_border[BRDR_R]->Draw(cx, cy, V_SCALE);
    window_border[BRDR_BR]->Draw(cx, cy, V_SCALE);
}

/// Write a string centered using the hud_font
static void M_CenterText(int y, const char *str)
{
    float x = (BASEVIDWIDTH - MenuText()->StringWidth(str)) / 2;
    MenuText()->DrawString(x, y, str, V_SCALE);
}

static Material *MenuGetMaterial(const char *name, Material *fallback)
{
    if (name && fc.FindNumForName(name) >= 0)
        return materials.Get(name);
    return fallback;
}

static bool MenuIsSubMenu(const Menu *menu)
{
    return menu && menu != &MainMenuDef;
}

static bool MenuIsSoftwareOnly(const consvar_t *cv)
{
    return cv == &cv_screenslink;
}

static const char *MenuDisabledReason(const menuitem_t &item)
{
    const consvar_t *cv = item.GetCV();
    if (cv && MenuIsSoftwareOnly(cv) && rendermode != render_soft)
        return "Software renderer only";
    return NULL;
}

static bool MenuItemDisabled(const menuitem_t &item)
{
    if (item.flags & IT_DISABLED)
        return true;
    return MenuDisabledReason(item) != NULL;
}

static int MenuPossibleValueCount(const consvar_t *cv)
{
    if (!cv || !cv->PossibleValue)
        return 0;
    int n = 0;
    while (cv->PossibleValue[n].strvalue)
        n++;
    return n;
}

static int MenuPossibleValueIndex(const consvar_t *cv)
{
    if (!cv || !cv->PossibleValue)
        return 0;
    int n = 0;
    int idx = 0;
    while (cv->PossibleValue[n].strvalue)
    {
        if (cv->PossibleValue[n].value == cv->value)
            idx = n;
        n++;
    }
    return idx;
}

void Menu::DrawTitle()
{
    if (font && title && font == hud_font)
    {
        // no big font for this game: written as the menu text is
        const float w = s_menuBackend->HudFontStringWidth(title);
        const int h = static_cast<int>(MenuText()->Height());
        s_menuBackend->DrawHudFontString(
            max(0, static_cast<int>((BASEVIDWIDTH - w) / 2)), max(0, (y - h) / 2), title, V_SCALE);
    }
    else if (font && title)
    {
        float w = s_menuBackend->MenuFontStringWidth(title);
        int   h = s_menuBackend->MenuFontHeight();
        float xtitle = (BASEVIDWIDTH - w) / 2;
        float ytitle = (y - h) / 2;
        if (xtitle < 0)
            xtitle = 0;
        if (ytitle < 0)
            ytitle = 0;

        s_menuBackend->DrawMenuFontString(static_cast<int>(xtitle), static_cast<int>(ytitle), title, V_SCALE);
    }
    else if (titlepic)
    {
        Material *p = materials.Get(titlepic);
        if (!p || p->tex.empty() || !p->tex[0].t)
            return;
        int xtitle = int((BASEVIDWIDTH - p->worldwidth) / 2);
        int ytitle = int((y - p->worldheight) / 2);

        if (xtitle < 0)
            xtitle = 0;
        if (ytitle < 0)
            ytitle = 0;
        s_menuBackend->DrawPatch(titlepic, xtitle, ytitle, V_SCALE);
    }
}

/// Pixels from this item to the next one, as DrawMenu lays them out.
static int ItemHeight(const menuitem_t &item, bool big_font_loaded)
{
    int h = LINEHEIGHT;
    switch (item.flags & IT_DISPLAY_MASK)
    {
        case IT_PATCH:
            if ((item.pic && item.pic[0] && game.mode < gm_heretic) || (big_font_loaded && item.text))
                h = FONTBHEIGHT;
            break;
        case IT_STRING:
            h = STRINGHEIGHT;
            break;
        case IT_CSTRING:
            h = SMALLLINEHEIGHT;
            break;
    }
    if (item.GetCV())
    {
        if ((item.flags & IT_TYPE_MASK) == IT_CV_TEXTBOX)
            h = TEXTBOXHEIGHT;
        else if ((item.flags & IT_TYPE_MASK) == IT_CV_BIGSLIDER)
            h += LINEHEIGHT;
    }
    return h;
}

void Menu::DrawMenu()
{
    if (menu_use_newui && MenuIsSubMenu(this))
    {
        DrawMenuModern();
        return;
    }

    int cursory = 0;
    int dy = y; // y for drawing
    // where the right-hand column ends: the player screen keeps its right side for the preview
    const int right = drawroutine == &Menu::DrawSetupPlayer ? PLAYER_VALUES_END : BASEVIDWIDTH - x;

    DrawTitle();

    // a menu taller than the screen scrolls to keep the cursor in sight
    int total = 0, top = 0;
    for (int i = 0; i < numitems; i++)
    {
        if (items[i].flags & IT_DY)
            total += items[i].alphaKey;
        if (i == itemOn)
            top = total;
        total += ItemHeight(items[i], font != NULL);
    }
    const int view = BASEVIDHEIGHT - y;
    scroll = menuscroll::Follow(scroll, top, ItemHeight(items[itemOn], font != NULL), total, view);
    dy -= scroll;

    for (int i = 0; i < numitems; i++)
    {
        // extra y spacing in alphakey (HACK)
        if (items[i].flags & IT_DY)
            dy += items[i].alphaKey;

        // scrolled off the top, or past the bottom
        if (total > view && (dy < y || dy + ItemHeight(items[i], font != NULL) > BASEVIDHEIGHT))
        {
            dy += ItemHeight(items[i], font != NULL);
            continue;
        }

        bool disabled = MenuItemDisabled(items[i]);
        // colormap?
        int flags = V_SCALE;
        if ((items[i].flags & IT_COLORMAP_MASK) || disabled)
            flags |= V_MAP;
        if (disabled)
            s_menuBackend->SetColormap(2);  // gray
        else if (items[i].flags & IT_WHITE)
            s_menuBackend->SetColormap(1);  // white
        else if (items[i].flags & IT_GRAY)
            s_menuBackend->SetColormap(2);  // gray
        else
            s_menuBackend->SetColormap(0); // none

        if (i == itemOn)
            cursory = dy;

        const int h = ItemHeight(items[i], font != NULL); // delta dy

        if (!disabled && (items[i].flags & IT_TYPE_MASK) != IT_NONE)
            spots.push_back({Spot::ROW, 0, float(dy) - 1, BASEVIDWIDTH, float(h), i});

        switch (items[i].flags & IT_DISPLAY_MASK)
        {
                // first the "tall menuitems":
            case IT_SPACE:
                break;

            case IT_PATCH:
                // The menu patches come from legacy.wad and are drawn in the Doom palette; Heretic
                // and Hexen have no such lumps in their IWADs and use a palette of their own, so
                // there the entries are written in the menu font like the original does.
                if (items[i].pic && items[i].pic[0] && game.mode < gm_heretic)
                {
                    Material *m = materials.Get(items[i].pic);
                    if (!m || m->tex.empty() || !m->tex[0].t)
                    {
                        // Material invalid, skip drawing
                    }
                    else
                        s_menuBackend->DrawPatch(items[i].pic, x, dy, flags);
                }
                else if (font && items[i].text)
                {
                    s_menuBackend->DrawMenuFontString(x, dy, items[i].text, flags);
                }
                break;

                // then the "short" ones:
            case IT_STRING:
                s_menuBackend->DrawHudFontString(x, dy, items[i].text, flags);
                break;

            case IT_CSTRING:
                s_menuBackend->DrawHudFontString(x, dy, items[i].text, flags);
                break;
        }

        // CVar item handling (also draw the value)
        if (consvar_t *cv = items[i].GetCV())
        {
            switch (items[i].flags & IT_TYPE_MASK)
            {
                case IT_CV_SLIDER:
                    s_menuBackend->DrawSlider(right - SLIDER_WIDTH,
                                              dy,
                                              ((cv->value - cv->PossibleValue[0].value) * 100 /
                                               (cv->PossibleValue[1].value - cv->PossibleValue[0].value)));
                    if (!disabled)
                        spots.push_back({Spot::SLIDER, float(right - SLIDER_WIDTH - 8), float(dy) - 1,
                                         SLIDER_WIDTH + 16, float(h), i});
                    break;

                case IT_CV_TEXTBOX:
                    // under the label, and clear of it and the next row; DrawTextBox takes
                    // pixels.  Heretic and Hexen border tiles are 16 high, and 4 outside.
                    if (game.mode >= gm_heretic)
                        s_menuBackend->DrawTextBox(x + 8, dy + 14, MAXSTRINGLENGTH * 8, 16);
                    else
                        s_menuBackend->DrawTextBox(x + 8, dy + 18, MAXSTRINGLENGTH * 8, 8);
                    if (items[i].flags & IT_TEXTBOX_IN_USE)
                    {
                        const char *t = textbox.GetText();
                        s_menuBackend->DrawHudFontString(x + 8, dy + 18, t, V_SCALE);
                        if (AnimCount < 4)
                        {
                            float tw = s_menuBackend->HudFontStringWidth(t);
                            s_menuBackend->DrawHudFontCharacter(
                                static_cast<int>(x + 8 + tw), dy + 18, '_', V_WHITEMAP | V_SCALE);
                        }
                    }
                    else
                        s_menuBackend->DrawHudFontString(x + 8, dy + 18, cv->str, V_SCALE);
                    break;

                case IT_CV_BIGSLIDER:
                    s_menuBackend->DrawThermo(x, dy + h - LINEHEIGHT, items[i].GetCV());
                    if (!disabled)
                        spots.push_back({Spot::SLIDER, float(x), float(dy + h - LINEHEIGHT), 17 * 8, LINEHEIGHT, i});
                    break;

                default:
                {
                    float strw = s_menuBackend->HudFontStringWidth(cv->str);
                    s_menuBackend->DrawHudFontString(
                        right - static_cast<int>(strw), dy, cv->str, V_WHITEMAP | V_SCALE);
                    break;
                }
            }
        }
        else if ((items[i].flags & IT_TYPE_MASK) == IT_CONTROL)
        {
            // control setup: draw the current control keys to the right
            int keys[2]{};
            keys[0] = setup_gc[items[i].alphaKey][0];
            keys[1] = setup_gc[items[i].alphaKey][1];

            char tmp[50]{};
            tmp[0] = '\0';
            if (keys[0] == KEY_NULL && keys[1] == KEY_NULL)
                strcpy(tmp, "---");
            else
            {
                if (keys[0] != KEY_NULL)
                    strcat(tmp, G_KeynumToString(keys[0]));

                if (keys[0] != KEY_NULL && keys[1] != KEY_NULL)
                    strcat(tmp, " or ");

                if (keys[1] != KEY_NULL)
                    strcat(tmp, G_KeynumToString(keys[1]));
            }
            const int strw = static_cast<int>(s_menuBackend->HudFontStringWidth(tmp));
            const int after =
                x + static_cast<int>(s_menuBackend->HudFontStringWidth(items[i].text)) + 8;
            // the right-hand column, unless the keys' names would run into the label
            int kx = right - strw;
            if (kx < after)
                kx = min(after, BASEVIDWIDTH - 4 - strw);
            s_menuBackend->DrawHudFontString(kx, dy, tmp, V_WHITEMAP | V_SCALE);
        }

        dy += h;
    }

    // draw the skull cursor (or a blinking star)
    if ((items[itemOn].flags & IT_DISPLAY_MASK) < IT_STRING)
        s_menuBackend->DrawCursor(x - 32, cursory - 5, which_pointer);
    else if (AnimCount < 4) // blink cursor
        s_menuBackend->DrawHudFontCharacter(x - 10, cursory, '*', V_WHITEMAP | V_SCALE);

    // there is more this way
    if (scroll > 0)
    {
        s_menuBackend->DrawHudFontString(BASEVIDWIDTH - 12, y, "^", V_WHITEMAP | V_SCALE);
        spots.push_back({Spot::SCROLL, BASEVIDWIDTH - 28, float(y) - 14, 48, 32, -view / 2});
    }
    if (total - scroll > view)
    {
        s_menuBackend->DrawHudFontString(
            BASEVIDWIDTH - 12, BASEVIDHEIGHT - STRINGHEIGHT, "v", V_WHITEMAP | V_SCALE);
        spots.push_back({Spot::SCROLL, BASEVIDWIDTH - 28, BASEVIDHEIGHT - 28, 48, 28, view / 2});
    }

    // the choices of an open setting, over everything else
    if (menu_dropdown_open && menu_dropdown_item == itemOn)
    {
        consvar_t *cv = items[itemOn].GetCV();
        const int n = MenuPossibleValueCount(cv);
        float widest = 0;
        for (int i = 0; i < n; i++)
            widest = max(widest, s_menuBackend->HudFontStringWidth(cv->PossibleValue[i].strvalue));
        const int step = game.mode >= gm_heretic ? 16 : 8; // the box is made of tiles
        const int bw = (static_cast<int>(widest) / step + 1) * step;
        const int bh = (n * OPTIONHEIGHT + step - 1) / step * step;
        const int bx = right - bw;
        const int by = max(8, min(cursory + STRINGHEIGHT + 8, BASEVIDHEIGHT - 8 - bh));
        s_menuBackend->DrawTextBox(bx, by, bw, bh);
        for (int i = 0; i < n; i++)
        {
            const char *name = cv->PossibleValue[i].strvalue;
            const int oy = by + i * OPTIONHEIGHT;
            s_menuBackend->DrawHudFontString(right - static_cast<int>(s_menuBackend->HudFontStringWidth(name)), oy + 2,
                                             name, (i == menu_dropdown_index ? V_WHITEMAP : 0) | V_SCALE);
            spots.push_back({Spot::OPTION, float(bx - 8), float(oy), float(bw + 16), OPTIONHEIGHT, i});
        }
    }
}

void Menu::ScrollBy(int pixels)
{
    int total = 0;
    std::vector<int> top(numitems);
    for (int i = 0; i < numitems; i++)
    {
        if (items[i].flags & IT_DY)
            total += items[i].alphaKey;
        top[i] = total;
        total += ItemHeight(items[i], font != NULL);
    }
    const int view = BASEVIDHEIGHT - y;
    if (total <= view)
        return;
    scroll = max(0, min(scroll + pixels, total - view));

    // DrawMenu keeps the cursor in sight: take it along, no further than needed
    int best = itemOn, best_off = -1;
    for (int i = 0; i < numitems; i++)
    {
        if ((items[i].flags & IT_TYPE_MASK) == IT_NONE || MenuItemDisabled(items[i]))
            continue;
        const int s = menuscroll::Follow(scroll, top[i], ItemHeight(items[i], font != NULL), total, view);
        const int off = abs(s - scroll) * 1000 + abs(i - itemOn);
        if (best_off < 0 || off < best_off)
        {
            best = i;
            best_off = off;
        }
    }
    itemOn = best;
}

/// Build a WidgetPanel from this menu's item array.
/// Each menuitem_t maps to exactly one Widget subclass.
/// IT_DY items add their extra offset via Widget::extra_top_margin.
static WidgetPanel *MenuToWidgetPanel(menuitem_t *items, int numitems)
{
    WidgetPanel *panel = new WidgetPanel();

    for (int i = 0; i < numitems; i++)
    {
        menuitem_t &item = items[i];

        int display = item.flags & IT_DISPLAY_MASK;
        int type    = item.flags & IT_TYPE_MASK;
        int utype   = item.flags & IT_UNION_MASK;
        bool dis    = MenuItemDisabled(item);

        // Extra top-margin (IT_DY) is stored on the widget so
        // WidgetPanel::Draw() can apply it before rendering the row.
        int extra_y = (item.flags & IT_DY) ? item.alphaKey : 0;

        Widget *w = nullptr;

        // --- section header -------------------------------------------------
        if (item.flags & IT_HEADER_FLAG)
        {
            w = new LabelWidget(item.text, /*hdr=*/true, /*white=*/false);
        }
        // --- vertical spacer ------------------------------------------------
        else if (display == IT_SPACE)
        {
            w = new SpaceWidget();
        }
        // --- consvar types --------------------------------------------------
        else if (utype == IT_CV)
        {
            consvar_t *cv = item.GetCV();
            // Check for a registered widget factory override first.
            if (s_cvar_widget_factories.count(cv))
            {
                w = s_cvar_widget_factories.at(cv)();
            }
            else if (type == IT_CV_SLIDER || type == IT_CV_BIGSLIDER)
            {
                w = new SliderWidget(item.text, cv, dis);
            }
            else if (type == IT_CV_TEXTBOX)
            {
                w = new TextInputWidget(item.text, cv, &item.flags);
            }
            else
            {
                w = new OptionWidget(item.text, cv, item.flags, dis);
            }
        }
        // --- submenu / action button ----------------------------------------
        else if (type == IT_SUBMENU || type == IT_FUNC ||
                 type == IT_CONTROL || type == IT_KEYHANDLER ||
                 type == IT_FULL_KEYHANDLER)
        {
            w = new ButtonWidget(item.text, dis);
        }
        // --- non-interactive label (IT_NONE + display, or IT_DISABLED) ------
        else
        {
            bool white = (item.flags & IT_WHITE) != 0;
            w = new LabelWidget(item.text, /*hdr=*/false, white);
        }

        w->extra_top_margin = extra_y;
        panel->Add(w);
    }

    return panel;
}

void Menu::DrawMenuModern()
{
    font_t *mf = font_t::GetConsoleFont();
    if (!mf)
        mf = hud_font;

    static SoftwareRenderBackend sw_backend;
    sw_backend.SetFont(mf);

    DrawTitle();

    if (!menu_panel)
        menu_panel = MenuGetMaterial("menu/panel.png", window_background);
    if (!menu_header)
        menu_header = MenuGetMaterial("menu/header.png", window_background);
    if (!menu_focus)
        menu_focus = MenuGetMaterial("menu/focus.png", window_background);

    int panel_x = menu_style.panel_margin;
    int panel_w = BASEVIDWIDTH - (menu_style.panel_margin * 2);
    int panel_y = max(menu_style.panel_margin,
                      y - menu_style.panel_padding - menu_style.header_height);

    // Build / fetch the cached WidgetPanel before computing content_h so that
    // variable-height widgets (e.g. ListWidget) are reflected in the panel size.
    // A MENUDEF-declared panel takes priority over the C++ adapter.
    WidgetPanel *&cached = s_widget_panels[this];
    if (!cached)
    {
        if (title)
            cached = MenuDef_FindPanel(title);
        if (!cached)
            cached = MenuToWidgetPanel(items, numitems);
    }

    int content_h = cached->ContentHeight(menu_style.row_height, menu_style.header_height);

    int panel_h = content_h + menu_style.panel_padding * 2 + menu_style.footer_gap + 8;
    if (panel_y + panel_h > BASEVIDHEIGHT - menu_style.panel_margin)
        panel_h = BASEVIDHEIGHT - menu_style.panel_margin - panel_y;

    // Determine the disabled-reason tooltip for the focused item.
    const char *disabled_reason = NULL;
    if (MenuItemDisabled(items[itemOn]))
        disabled_reason = MenuDisabledReason(items[itemOn]);

    // Build the rendering context.
    MenuDrawCtx ctx;
    ctx.backend        = &sw_backend;
    ctx.font            = mf;
    ctx.mat_panel       = menu_panel;
    ctx.mat_header      = menu_header;
    ctx.mat_focus       = menu_focus;
    ctx.panel_x         = panel_x;
    ctx.panel_y         = panel_y;
    ctx.panel_w         = panel_w;
    ctx.panel_h         = panel_h;
    ctx.panel_padding   = menu_style.panel_padding;
    ctx.row_height      = menu_style.row_height;
    ctx.header_height   = menu_style.header_height;
    ctx.value_box_w     = menu_style.value_box_w;
    ctx.slider_width    = SLIDER_WIDTH;
    ctx.itemOn          = itemOn;
    ctx.AnimCount       = AnimCount;
    ctx.dropdown_open   = menu_dropdown_open;
    ctx.dropdown_item   = menu_dropdown_item;
    ctx.dropdown_index  = menu_dropdown_index;
    ctx.textbox_active  = textbox.Active();
    ctx.textbox_text    = textbox.Active() ? textbox.GetText() : NULL;
    ctx.disabled_reason = disabled_reason;

    cached->Draw(ctx);
}

//===========================================================================
//                               Quitting
//===========================================================================

int quitsounds[8] = {
    sfx_pldeth, sfx_dmpain, sfx_popain, sfx_gib, sfx_teleport, sfx_posit1, sfx_posit3, sfx_sgtatk};

int quitsounds2[8] = {
    sfx_vilact, sfx_powerup, sfx_boscub, sfx_gib, sfx_skeswg, sfx_kntdth, sfx_bspact, sfx_sgtatk};

void M_QuitResponse(int ch)
{
    if (ch != 'y')
        return;

    if (!game.netgame)
    {
        // added:12-02-98: quitsounds are much more fun than quisounds2
        // if (game.mode == gm_doom2)
        //     S_StartLocalAmbSound(quitsounds2[(gametic>>2)&7]);
        // else
        S_StartLocalAmbSound(quitsounds[(game.tic >> 2) & 7]);

        tic_t time = I_GetTics() + TICRATE * 2;
        while (time > I_GetTics())
            ;
    }
    I_Quit();
}

void M_QuitDOOM(int choice)
{
    // We pick index 0 which is language sensitive,
    //  or one at random, between 1 and maximum number.
    static char s[200]{};
    sprintf(s, text[TXT_QUIT_OS_Y], text[TXT_QUITMSG + 5]); // FIXME(game.tic % NUM_QUITMESSAGES)]);
    mbox.Set(s, M_QuitResponse, MsgBox::YESNO);
}

//===========================================================================
//                                MAIN MENU
//===========================================================================

static menuitem_t Main_MI[] = {
    menuitem_t(IT_SUBMENU | IT_PATCH, "M_SINGLE", "SINGLE PLAYER", &SinglePlayerDef, 's'),
    menuitem_t(IT_SUBMENU | IT_PATCH, "M_MULTI", "MULTIPLAYER", &MultiPlayerDef, 'm'),
    menuitem_t(IT_SUBMENU | IT_PATCH, "M_OPTION", "OPTIONS", &OptionsDef, 'o'),
    menuitem_t(IT_SUBMENU | IT_PATCH, "M_RDTHIS", "INFO", &ReadDef1, 'r'),
    menuitem_t(IT_ACT, "M_QUITG", "QUIT GAME", M_QuitDOOM, 'q')};

// The main menu.
Menu MainMenuDef("M_DOOM", "Main menu", NULL, ITEMS(Main_MI), 97, 64);

void Menu::HereticMainMenuDrawer()
{
    int frame = (NowTic / 3) % 18;

    materials.GetLumpnum(SkullBaseLump + (17 - frame))->Draw(40, 10, 0 | V_SCALE);
    materials.GetLumpnum(SkullBaseLump + frame)->Draw(232, 10, 0 | V_SCALE);

    DrawMenu();
}

void Menu::HexenMainMenuDrawer()
{
    int frame = (NowTic / 5) % 7;

    materials.GetLumpnum(SkullBaseLump + (frame + 2) % 7)->Draw(37, 80, 0 | V_SCALE);
    materials.GetLumpnum(SkullBaseLump + frame)->Draw(278, 80, 0 | V_SCALE);

    DrawMenu();
}

//===========================================================================
//                              END GAME
//===========================================================================

void M_EndGameResponse(int ch)
{
    if (ch != 'y')
        return;

    // currentMenu->lastOn = itemOn;
    Menu::Close(true);
    COM.AppendText("exitgame\n"); // m_menu.c:1062, also leaves a netgame
}

void M_EndGame(int choice)
{
    choice = 0;
    /*
    if (demorecording)
      {
        S_StartLocalAmbSound(sfx_menu_fail);
        return;
      }

      if (game.netgame)
      {
      mbox.Set(NETEND,NULL,MsgBox::NOTHING);
      return;
      }
    */
    mbox.Set(ENDGAME, M_EndGameResponse, MsgBox::YESNO);
}

//===========================================================================
//                        SINGLE PLAYER MENU
//===========================================================================

void M_NewGame(int choice);
void M_LoadGame(int choice);
void M_SaveGame(int choice);

static menuitem_t SinglePlayer_MI[] = {menuitem_t(IT_ACT, "M_NGAME", "NEW GAME", M_NewGame, 'n'),
                                       menuitem_t(IT_ACT, "M_LOADG", "LOAD GAME", M_LoadGame, 'l'),
                                       menuitem_t(IT_ACT, "M_SAVEG", "SAVE GAME", M_SaveGame, 's'),
                                       menuitem_t(IT_ACT, "M_ENDGAM", "END GAME", M_EndGame, 'e')};

Menu SinglePlayerDef("M_SINGLE", "Single Player", &MainMenuDef, ITEMS(SinglePlayer_MI), 97, 64);

const char *ALREADYPLAYING = "You are already playing\n\nLeave this game first\n";

static int epi;

void M_NewGame(int choice)
{
    if (game.Playing())
    {
        mbox.Set(ALREADYPLAYING, NULL, MsgBox::NOTHING);
        return;
    }

    // Menu order: main -> singleplayer -> (episode) -> (class) -> skill

    if (EpiDef.GetNumitems() == 1)
    {
        // no episode choice to make
        epi = 0;

        if (game.mode == gm_hexen) // episode/class/skill
            Menu::SetupNextMenu(&ClassDef);
        else
            Menu::SetupNextMenu(&SkillDef); // episode/skill
    }
    else
    {
        Menu::SetupNextMenu(&EpiDef);
    }
}

//===========================================================================
//                       EPISODE SELECTION MENU
//===========================================================================

void M_Episode(int choice)
{
    epi = choice;

    if (game.mode == gm_hexen) // episode/class/skill
        Menu::SetupNextMenu(&ClassDef);
    else
        Menu::SetupNextMenu(&SkillDef); // episode/skill
}

static const size_t MAX_EPISODES = 10;      // should be enough...
static menuitem_t Episode_MI[MAX_EPISODES]; // filled using MAPINFO

Menu EpiDef("M_EPISOD", "Which Episode?", &SinglePlayerDef, ITEMS(Episode_MI), 48, 63);

//===========================================================================
//                        CLASS SELECTION MENU
//===========================================================================

extern menuitem_t Skill_MI[];

void M_Class(int choice)
{
    switch (choice)
    {
        case 0:
            // SkillDef.x = 120;
            Skill_MI[0].text = "SQUIRE";
            Skill_MI[1].text = "KNIGHT";
            Skill_MI[2].text = "WARRIOR";
            Skill_MI[3].text = "BERSERKER";
            Skill_MI[4].text = "TITAN";
            break;
        case 1:
            // SkillDef.x = 116;
            Skill_MI[0].text = "ALTAR BOY";
            Skill_MI[1].text = "ACOLYTE";
            Skill_MI[2].text = "PRIEST";
            Skill_MI[3].text = "CARDINAL";
            Skill_MI[4].text = "POPE";
            break;
        case 2:
            // SkillDef.x = 112;
            Skill_MI[0].text = "APPRENTICE";
            Skill_MI[1].text = "ENCHANTER";
            Skill_MI[2].text = "SORCERER";
            Skill_MI[3].text = "WARLOCK";
            Skill_MI[4].text = "ARCHIMAGE";
            break;
    }

    LocalPlayers[0].ptype = choice + 37;
    Menu::SetupNextMenu(&SkillDef);
}

static menuitem_t Class_MI[] = {menuitem_t(IT_ACT, NULL, "FIGHTER", M_Class, 'f'),
                                menuitem_t(IT_ACT, NULL, "CLERIC", M_Class, 'c'),
                                menuitem_t(IT_ACT, NULL, "MAGE", M_Class, 'm')};

Menu
    ClassDef(NULL, "Choose class:", &SinglePlayerDef, ITEMS(Class_MI), 66, 66, 0, &Menu::DrawClass);

void Menu::DrawClass()
{
    static const char *boxLumpName[3] = {"M_FBOX", "M_CBOX", "M_MBOX"};
    static const char *walkLumpName[3] = {"M_FWALK1", "M_CWALK1", "M_MWALK1"};

    int cl = itemOn;
    int p = fc.GetNumForName(walkLumpName[cl]) + ((NowTic / 5) & 3);

    materials.Get(boxLumpName[cl])->Draw(174, 50, 0 | V_SCALE);
    materials.GetLumpnum(p)->Draw(174 + 24, 50 + 12, 0 | V_SCALE);

    DrawMenu();
}

//===========================================================================
//                             SKILL MENU
//===========================================================================

void M_ChooseSkill(int choice);

enum newgame_e
{
    MI_skill_nightmare = 4,
};

menuitem_t Skill_MI[] = {menuitem_t(IT_ACT, "M_JKILL", "I'm too young to die.", M_ChooseSkill, 'i'),
                         menuitem_t(IT_ACT, "M_ROUGH", "Hey, not too rough.", M_ChooseSkill, 'h'),
                         menuitem_t(IT_ACT, "M_HURT", "Hurt me plenty.", M_ChooseSkill, 'h'),
                         menuitem_t(IT_ACT, "M_ULTRA", "Ultra-Violence", M_ChooseSkill, 'u'),
                         menuitem_t(IT_ACT, "M_NMARE", "Nightmare!", M_ChooseSkill, 'n')};

static menuitem_t HereticSkill_MI[] = {
    menuitem_t(IT_ACT, "M_JKILL", "Thou needeth a wet-nurse", M_ChooseSkill, 't'),
    menuitem_t(IT_ACT, "M_ROUGH", "Yellowbellies-R-us", M_ChooseSkill, 'y'),
    menuitem_t(IT_ACT, "M_HURT", "Bringest them oneth", M_ChooseSkill, 'b'),
    menuitem_t(IT_ACT, "M_ULTRA", "Thou art a smite-meister", M_ChooseSkill, 't'),
    menuitem_t(IT_ACT, "M_NMARE", "Black plague possesses thee", M_ChooseSkill, 'b')};

Menu SkillDef("M_SKILL", //"M_NEWG"
              "Choose skill",
              &SinglePlayerDef,
              ITEMS(Skill_MI),
              48,
              63,
              3);

void M_VerifyNightmare(int ch)
{
    if (ch != 'y')
        return;

    BeginGame(epi + 1, sk_nightmare, false);
    Menu::Close(true);
}

void M_ChooseSkill(int choice)
{
    for (int i = 0; i < NUM_LOCALHUMANS; i++)
        if (LocalPlayers[i].ptype < 0)
            LocalPlayers[i].ptype = allowed_pawntypes[0];

    if (choice == MI_skill_nightmare)
    {
        mbox.Set(NIGHTMARE, M_VerifyNightmare, MsgBox::YESNO);
        return;
    }

    BeginGame(epi + 1, choice, false);
    Menu::Close(true);
}

//===========================================================================
//                            LOAD GAME MENU
//===========================================================================

/// User wants to load this game
void M_LoadSelect(int choice)
{
    game.LoadGame(choice);
    Menu::Close(true);
}

static menuitem_t LoadGame_MI[] = {menuitem_t(IT_FUNC | IT_SPACE, NULL, "", M_LoadSelect, '1'),
                                   menuitem_t(IT_FUNC | IT_SPACE, NULL, "", M_LoadSelect, '2'),
                                   menuitem_t(IT_FUNC | IT_SPACE, NULL, "", M_LoadSelect, '3'),
                                   menuitem_t(IT_FUNC | IT_SPACE, NULL, "", M_LoadSelect, '4'),
                                   menuitem_t(IT_FUNC | IT_SPACE, NULL, "", M_LoadSelect, '5'),
                                   menuitem_t(IT_FUNC | IT_SPACE, NULL, "", M_LoadSelect, '6')};

Menu LoadDef("M_LOADG", "Load Game", &MainMenuDef, ITEMS(LoadGame_MI), 80, 54, 0, &Menu::DrawLoad);

/// Draw border for the savegame description
static void M_DrawSaveLoadBorder(int x, int y)
{
    if (game.mode >= gm_heretic)
        materials.Get("M_FSLOT")->Draw(x - 8, y - 4, 0 | V_SCALE);
    else
    {
        materials.Get("M_LSLEFT")->Draw(x - 8, y + 7, 0 | V_SCALE);

        for (int i = 0; i < 24; i++)
        {
            materials.Get("M_LSCNTR")->Draw(x, y + 7, 0 | V_SCALE);
            x += 8;
        }

        materials.Get("M_LSRGHT")->Draw(x, y + 7, 0 | V_SCALE);
    }
}

static char savegamestrings[10][SAVEGAME_DESC_SIZE];

void Menu::DrawLoad()
{
    DrawMenu();

    for (int i = 0; i < 6; i++)
    {
        M_DrawSaveLoadBorder(x, y + LINEHEIGHT * i);
        MenuText()->DrawString(x, y + LINEHEIGHT * i, savegamestrings[i], V_SCALE);
    }
}

//  read the strings from the savegame files
//  and put it in savegamestrings global variable
void M_ReadSaveStrings()
{
    char name[256]{};

    for (int i = 0; i < 6; i++)
    {
        snprintf(name, sizeof(name), "%s%d.sav", savegamename, i);

        int handle = open(name, O_RDONLY | 0, 0666);
        if (handle == -1)
        {
            strcpy(&savegamestrings[i][0], EMPTYSTRING);
            LoadGame_MI[i].flags = IT_NONE | IT_SPACE;
            continue;
        }

        lseek(handle, offsetof(savegame_header_t, description), SEEK_SET);
        // lseek(handle, size_t(&savegame_header_t::description), SEEK_SET);

        read(handle, &savegamestrings[i], SAVEGAME_DESC_SIZE);
        close(handle);
        LoadGame_MI[i].flags = IT_FUNC | IT_SPACE;
    }
}

/// Selected from DOOM menu
void M_LoadGame(int choice)
{
    if (!game.server)
    {
        mbox.Set("You are not the server");
        return;
    }

    Menu::SetupNextMenu(&LoadDef);
    M_ReadSaveStrings();
}

//===========================================================================
//                            SAVE GAME MENU
//===========================================================================

static int quickSaveSlot = -1; // -1 = no quicksave slot picked!

/// also used by quicksave
static void M_DoSave(int slot)
{
    game.SaveGame(slot, savegamestrings[slot]);
    Menu::Close(true);

    // PICK QUICKSAVE SLOT YET?
    if (quickSaveSlot < 0)
        quickSaveSlot = slot;
}

/// callback for the textbox, hackish
static void M_SaveCallback(int slot)
{
    strncpy(savegamestrings[slot], textbox.GetText(), SAVEGAME_DESC_SIZE);
    M_DoSave(slot);
}

void M_SaveTo(int slot, const char *description)
{
    strncpy(savegamestrings[slot], description, SAVEGAME_DESC_SIZE - 1);
    savegamestrings[slot][SAVEGAME_DESC_SIZE - 1] = '\0';
    M_DoSave(slot);
}

static void M_SaveSelect(int choice);

static menuitem_t Save_MI[] = {menuitem_t(IT_FUNC | IT_SPACE, NULL, "", M_SaveSelect, '1'),
                               menuitem_t(IT_FUNC | IT_SPACE, NULL, "", M_SaveSelect, '2'),
                               menuitem_t(IT_FUNC | IT_SPACE, NULL, "", M_SaveSelect, '3'),
                               menuitem_t(IT_FUNC | IT_SPACE, NULL, "", M_SaveSelect, '4'),
                               menuitem_t(IT_FUNC | IT_SPACE, NULL, "", M_SaveSelect, '5'),
                               menuitem_t(IT_FUNC | IT_SPACE, NULL, "", M_SaveSelect, '6')};

Menu SaveDef("M_SAVEG", "Save Game", &MainMenuDef, ITEMS(Save_MI), 80, 54, 0, &Menu::DrawSave);

/// User wants to save. Open a textbox for the save description string.
static void M_SaveSelect(int choice)
{
    const char *p = savegamestrings[choice];
    if (!strcmp(p, text[TXT_EMPTYSTRING]))
        p = "";

    // we are going to be intercepting all chars
    textbox.OpenCallback(&Save_MI[choice], p, M_SaveCallback, choice);
}

void Menu::DrawSave()
{
    DrawMenu();

    for (int i = 0; i < 6; i++)
    {
        M_DrawSaveLoadBorder(x, y + LINEHEIGHT * i);

        if (items[i].flags & IT_TEXTBOX_IN_USE)
        {
            const char *p = textbox.GetText();
            MenuText()->DrawString(x, y + LINEHEIGHT * i, p, V_SCALE);
            MenuText()->DrawString(x + MenuText()->StringWidth(p), y + LINEHEIGHT * i, "_", V_SCALE);
        }
        else
            MenuText()->DrawString(x, y + LINEHEIGHT * i, savegamestrings[i], V_SCALE);
    }
}

/// Selected from DOOM menu
void M_SaveGame(int choice)
{
    /*
    if (demorecording)
      {
        mbox.Set("You can't save while recording demos\n\nPress a key\n",NULL,MsgBox::NOTHING);
        return;
      }

    if (demoplayback)
      {
        mbox.Set(SAVEDEAD,NULL,MsgBox::NOTHING);
        return;
      }
    */

    if (game.state != GameInfo::GS_LEVEL)
        return;

    if (!game.server)
    {
        mbox.Set("You are not the server");
        return;
    }

    Menu::SetupNextMenu(&SaveDef);
    M_ReadSaveStrings();
}

//===========================================================================
//                           MULTIPLAYER MENU
//===========================================================================

void M_StartServerMenu(int choice);
void M_ConnectMenu(int choice);
void M_SetupPlayer(int choice);
void M_SetupPlayerDirect(int choice);
void M_NetOption(int choice);

// New modern menu functions
void M_StartLocalGame(int players);
void M_StartHostGame(int local_players);
void M_JoinGame(int choice);

// IT_LINK = IT_SUBMENU | IT_STRING | IT_WHITE (uses hud_font, no WAD patch needed)
// IT_CALL = IT_FUNC   | IT_STRING             (uses hud_font, no WAD patch needed)
static menuitem_t MultiPlayer_MI[] = {
    menuitem_t(IT_LINK,            NULL, "Local Play",   &LocalPlayDef,   'l'),
    menuitem_t(IT_LINK,            NULL, "Online Play",  &OnlinePlayDef,  'o'),
    menuitem_t(IT_LINK,            NULL, "Player Setup", &PlayerSetupDef, 'p'),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "Options",      M_NetOption,     't'),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "End Game",     M_EndGame,       'e')};

static menuitem_t LocalPlay_MI[] = {
    menuitem_t(IT_CALL | IT_WHITE, NULL, "2 Players", M_StartLocalGame, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "3 Players", M_StartLocalGame, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "4 Players", M_StartLocalGame, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "5 Players", M_StartLocalGame, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "6 Players", M_StartLocalGame, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "7 Players", M_StartLocalGame, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "8 Players", M_StartLocalGame, 0)};

Menu LocalPlayDef(NULL, "Local Play", &MultiPlayerDef, ITEMS(LocalPlay_MI), 85, 40);

static menuitem_t HostGame_MI[] = {
    menuitem_t(IT_CALL | IT_WHITE, NULL, "1 Player (Host Only)", M_StartHostGame, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "2 Players",            M_StartHostGame, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "3 Players",            M_StartHostGame, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "4 Players",            M_StartHostGame, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "5 Players",            M_StartHostGame, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "6 Players",            M_StartHostGame, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "7 Players",            M_StartHostGame, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "8 Players",            M_StartHostGame, 0)};

Menu HostGameDef(NULL, "Host Game", &OnlinePlayDef, ITEMS(HostGame_MI), 85, 40);

static menuitem_t OnlinePlay_MI[] = {
    menuitem_t(IT_LINK,            NULL, "Host Game", &HostGameDef, 'h'),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "Join Game", M_JoinGame,  'j')};

Menu OnlinePlayDef(NULL, "Online Play", &MultiPlayerDef, ITEMS(OnlinePlay_MI), 85, 40);

static menuitem_t PlayerSetup_MI[] = {
    menuitem_t(IT_CALL | IT_WHITE, NULL, "Setup Player 1", M_SetupPlayerDirect, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "Setup Player 2", M_SetupPlayerDirect, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "Setup Player 3", M_SetupPlayerDirect, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "Setup Player 4", M_SetupPlayerDirect, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "Setup Player 5", M_SetupPlayerDirect, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "Setup Player 6", M_SetupPlayerDirect, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "Setup Player 7", M_SetupPlayerDirect, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "Setup Player 8", M_SetupPlayerDirect, 0)};

Menu PlayerSetupDef(NULL, "Player Setup", &MultiPlayerDef, ITEMS(PlayerSetup_MI), 85, 40);

Menu MultiPlayerDef("M_MULTI", "Multiplayer", &MainMenuDef, ITEMS(MultiPlayer_MI), 85, 40);

// called at splitscreen changes
void M_SwitchSplitscreen()
{
    // Player setup options are always available via the Player Setup submenu.
    // No items in MultiPlayer_MI need to be toggled.
}

//===========================================================================
//                             OPTIONS MENU
//===========================================================================

static void M_GameOption(int choice)
{
    if (!game.server)
    {
        mbox.Set("You are not the server\nYou can't change the options\n");
        return;
    }
    Menu::SetupNextMenu(&GameOptionDef);
}

static menuitem_t Options_MI[] = {
    menuitem_t(IT_CALL | IT_WHITE, NULL, "Setup Players...", M_SetupPlayer, 0),

    menuitem_t(IT_LINK | IT_DY, NULL, "Input Settings...", &InputSettingsDef, 4),
    menuitem_t(IT_LINK | IT_DY, NULL, "Server Options...", &ServerOptionsDef, 4),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "Game Options...", M_GameOption, 0),
    menuitem_t(IT_LINK, NULL, "Sound Options...", &SoundDef, 0),
    menuitem_t(IT_LINK, NULL, "Video Options...", &VideoOptionsDef, 0),
    menuitem_t(IT_CVAR, NULL, "Dark back", &cv_darkback, 0),
    menuitem_t(IT_CVAR, NULL, "Menu style", &cv_menustyle, 0),
    menuitem_t(IT_CVAR, NULL, "Console key", &cons_key, 0),

    menuitem_t(IT_CVAR, NULL, "Controls per key", &cv_controlperkey, 0),
    menuitem_t(IT_NONE | IT_STRING | IT_DISABLED | IT_WHITE | IT_DY, NULL, "Shared controls:", 4),
    menuitem_t(IT_CONTROLSTR, NULL, "Console", gk_console),
    menuitem_t(IT_CONTROLSTR, NULL, "Talk key", gk_talk),
    menuitem_t(IT_CONTROLSTR, NULL, "Rankings/Score", gk_scores),
};

enum mainmenu_e
{
    MI_options_setup_p1 = 0,
    MI_options_style = 7
};

Menu OptionsDef("M_OPTTTL", "OPTIONS", &MainMenuDef, ITEMS(Options_MI), 60, 30);

//===========================================================================
//                        Start Server Menu
//===========================================================================

CV_PossibleValue_t skill_cons_t[] = {{sk_baby, "I'm too young to die"},
                                     {sk_easy, "Hey, not too rough"},
                                     {sk_medium, "Hurt me plenty"},
                                     {sk_hard, "Ultra-Violence"},
                                     {sk_nightmare, "Nightmare!"},
                                     {0, NULL}};

static void Startmap_Handler(consvar_t *cv, int incr)
{
    int n = cv->value;
    MapInfo *m = game.FindNextMap(n, incr);
    if (incr)
        for (; !m->found; m = game.FindNextMap(m->mapnumber, incr))
            ;

    cv->value = m->mapnumber;
    strncpy(cv->str, m->nicename.c_str(), consvar_t::CV_STRLEN);
}

static consvar_t cv_menu_skill = {"skill", "3", CV_HIDDEN, skill_cons_t};
static consvar_t cv_menu_startmap = {
    "starting map",
    "1",
    CV_HIDDEN | CV_HANDLER,
    NULL,
    reinterpret_cast<void (*)()>(
        Startmap_Handler)}; // shameful HACK using a cvar, a dedicated menu widget would be better.

/// Scrollable map-list replacement for the cv_menu_startmap cvar-handler HACK.
/// Populated from game.mapinfo (found==true entries only).
/// On selection writes directly to cv_menu_startmap.value and .str.
class MapListWidget : public ListWidget
{
  public:
    MapListWidget() : ListWidget(5)
    {
        Populate();
    }

    void Populate()
    {
        ClearEntries();
        for (auto &kv : game.mapinfo)
        {
            MapInfo *mi = kv.second;
            if (mi && mi->found && (!mi->own_flags || cv_ctf.value || cv_domination.value) && (!mi->own_goals || cv_assault.value))
                AppendEntry(mi->nicename.c_str(), mi->mapnumber);
        }
        SelectByValue(cv_menu_startmap.value);
        SetCallback(MapListWidget::OnSelect, nullptr);
    }

  private:
    static void OnSelect(int mapnum, void * /*ud*/)
    {
        if (!game.mapinfo.count(mapnum) || !game.mapinfo.at(mapnum))
            return;
        cv_menu_startmap.value = mapnum;
        strncpy(cv_menu_startmap.str, game.mapinfo.at(mapnum)->nicename.c_str(),
                consvar_t::CV_STRLEN - 1);
        cv_menu_startmap.str[consvar_t::CV_STRLEN - 1] = '\0';
    }
};

void M_StartServer(int choice)
{
    game.SV_SpawnServer(false);   // keep mapinfo
    game.SV_SetServerState(true); // open server
    game.SV_StartGame(
        static_cast<skill_t>(cv_menu_skill.value), cv_menu_startmap.value, 0); // launch game
    Menu::Close(true);
}

static menuitem_t Server_MI[] = {
    menuitem_t(IT_CVAR, NULL, "Map", &cv_menu_startmap, 0),
    menuitem_t(IT_CVAR, NULL, "Skill", &cv_menu_skill, 0),
    menuitem_t(IT_CVAR, NULL, "Bots", &cv_bots, 0),
    menuitem_t(IT_CVAR, NULL, "Public Server", &cv_publicserver, 0),
    menuitem_t(IT_TEXTBOX, NULL, "Server Name", &cv_servername, 0),
    menuitem_t(IT_LINK, NULL, "Server Options...", &ServerOptionsDef, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "Game Options...", M_GameOption, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "Start", M_StartServer, 120)};

Menu Serverdef("M_STSERV", "Start Server", &MultiPlayerDef, ITEMS(Server_MI), 27, 40);

void M_StartServerMenu(int choice)
{
    if (game.Playing())
    {
        mbox.Set(ALREADYPLAYING, NULL, MsgBox::NOTHING);
        return;
    }

    // cv_splitscreen is set by M_StartLocalGame/M_StartHostGame before reaching here.

    // Invalidate the Serverdef panel so MapListWidget is rebuilt with current
    // game.mapinfo (WAD may have changed since last time).
    s_widget_panels.erase(&Serverdef);
    // Ensure cv_menu_startmap.value points to a valid found map.
    Startmap_Handler(&cv_menu_startmap, 0);

    Menu::SetupNextMenu(&Serverdef);
}

//===========================================================================
//                             Connect Menu
//===========================================================================

CV_PossibleValue_t serversearch_cons_t[] = {{0, "LAN"}, {1, "Internet"}, {0, NULL}};
static consvar_t cv_menu_serversearch = {"serversearch", "0", CV_HIDDEN, serversearch_cons_t};
// where a friend is, for a game no search finds: "host" or "host:port"
static consvar_t cv_menu_joinaddress = {"joinaddress", "", CV_SAVE, NULL};
// the rows of the Connect menu before the first server
static const int CONNECT_ROWS = 5;

void M_Connect(int choice)
{
    const int row = choice - CONNECT_ROWS;
    if (row < 0 || size_t(row) >= game.net->serverlist.size())
        return; // the row was emptied by a new search
    // do not call menuexitfunc
    Menu::Close(false);
    game.net->CL_Connect(game.net->serverlist[row]->addr);
}

// m_menu.c:1202: search the LAN, or the Internet through the master server
void M_Refresh(int choice)
{
    game.net->CL_StartPinging(false, cv_menu_serversearch.value == 1);
}

void M_LookForGames(bool internet)
{
    cv_menu_serversearch.Set(internet);
    M_Refresh(0);
}

void M_StopLooking()
{
    game.CL_Reset();
}

std::string M_JoinAddress()
{
    return cv_menu_joinaddress.str;
}

void M_SetJoinAddress(const std::string &s)
{
    cv_menu_joinaddress.Set(s.c_str());
}

bool M_JoinGameAt(const std::string &address)
{
    Address a(address, game.net->game_port);
    if (!a.valid)
    {
        mbox.Set("That address was not found\n");
        return false;
    }
    game.net->CL_Connect(a);
    return true;
}

static void M_ConnectAddress(int choice)
{
    if (!cv_menu_joinaddress.str[0])
        mbox.Set("Enter the server's address first\n");
    else if (M_JoinGameAt(cv_menu_joinaddress.str))
        Menu::Close(false);
}

static menuitem_t Connect_MI[] = {
    menuitem_t(IT_CVAR, NULL, "Search the", &cv_menu_serversearch, 0),
    menuitem_t(IT_CALL, NULL, "Refresh", M_Refresh, 0),
    menuitem_t(IT_TEXTBOX, NULL, "Address", &cv_menu_joinaddress, 0),
    menuitem_t(IT_CALL, NULL, "Join this address", M_ConnectAddress, 0),
    menuitem_t(
        IT_NONE | IT_STRING | IT_WHITE, NULL, "Server Name"),
    menuitem_t(IT_NONE | IT_STRING, NULL, "", M_Connect, 0),
    menuitem_t(IT_NONE | IT_STRING, NULL, "", M_Connect, 0),
    menuitem_t(IT_NONE | IT_STRING, NULL, "", M_Connect, 0),
    menuitem_t(IT_NONE | IT_STRING, NULL, "", M_Connect, 0),
    menuitem_t(IT_NONE | IT_STRING, NULL, "", M_Connect, 0),
    menuitem_t(IT_NONE | IT_STRING, NULL, "", M_Connect, 0),
    menuitem_t(IT_NONE | IT_STRING, NULL, "", M_Connect, 0),
    menuitem_t(IT_NONE | IT_STRING, NULL, "", M_Connect, 0),
};

void serverinfo_t::Draw(int x, int y)
{
    MenuText()->DrawString(x, y, va("%.18s", name.c_str()), V_SCALE); // clear of the ping
    char *p = va("%d", ping);
    MenuText()->DrawString(x + 184 - MenuText()->StringWidth(p), y, p, V_SCALE);
    p = va("%d/%d", players, maxplayers);
    MenuText()->DrawString(x + 240 - MenuText()->StringWidth(p), y, p, V_SCALE);
    p = va("%s", gt_name.c_str());
    MenuText()->DrawString(x + 248, y, p, V_SCALE); // after the count, whatever its width
}

// Only rows with a server behind them can be chosen.  Kept up to date by the ticker as well as
// by the drawer: a search empties the list at once.
static void UpdateServerRows()
{
    const size_t n = game.net ? game.net->serverlist.size() : 0;
    for (size_t i = CONNECT_ROWS; i < sizeof(Connect_MI) / sizeof(Connect_MI[0]); i++)
        Connect_MI[i].flags = (i - CONNECT_ROWS < n) ? IT_CALL : IT_NONE | IT_STRING;
}

void Menu::DrawConnect()
{
    int i = 0, n = game.net->serverlist.size();
    // below the rows before it: CONNECT_ROWS of them, one the taller address box
    int cy = y + (CONNECT_ROWS - 1) * STRINGHEIGHT + TEXTBOXHEIGHT;
    int m = numitems - CONNECT_ROWS;

    n = min(n, m);

    UpdateServerRows();
    DrawMenu();
    const int hy = cy - STRINGHEIGHT;
    // each over its column: ping and players end where their numbers do
    MenuText()->DrawString(x + 184 - MenuText()->StringWidth("ping"), hy, "ping",
                           V_WHITEMAP | V_SCALE);
    MenuText()->DrawString(x + 240 - MenuText()->StringWidth("plys"), hy, "plys",
                           V_WHITEMAP | V_SCALE);
    MenuText()->DrawString(x + 248, hy, "type", V_WHITEMAP | V_SCALE);
    if (n <= 0)
        MenuText()->DrawString(x, cy, "No servers found", V_SCALE);
    else
        for (; i < n; i++)
            game.net->serverlist[i]->Draw(x, cy + i * STRINGHEIGHT);
}

bool M_CancelConnect()
{
    game.CL_Reset();
    return true;
}

Menu Connectdef("M_CONNEC",
                "Connect Server",
                &MultiPlayerDef,
                ITEMS(Connect_MI),
                27,
                40,
                0,
                &Menu::DrawConnect,
                M_CancelConnect);

void M_ConnectMenu(int choice)
{
    if (game.Playing())
    {
        mbox.Set(ALREADYPLAYING, NULL, MsgBox::NOTHING);
        return;
    }

    Menu::SetupNextMenu(&Connectdef);
    M_Refresh(0);
}

//===========================================================================
//                          PLAYER SETUP MENUS
//===========================================================================

static int current_setup = -1; // HACK
static spritepres_t *multi_pres = NULL;

static void SetupPlayer_OnChange();

// Hidden menu consvars for player options.
CV_PossibleValue_t setupplayer_cons_t[] = {{0, "MIN"}, {NUM_LOCALHUMANS - 1, "MAX"}, {0, NULL}};
static consvar_t cv_menu_setupplayer = {"setupplayer",
                                        "0",
                                        CV_HIDDEN | CV_CALL,
                                        setupplayer_cons_t,
                                        SetupPlayer_OnChange}; // TODO always call func when Set
static consvar_t cv_menu_playername = {"name", "gorak", 0, NULL};
// static consvar_t cv_menu_pawntype    = {"pawntype", "0",  CV_HIDDEN, CV_Unsigned};
static CV_PossibleValue_t Color_cons_t[MAXSKINCOLORS + 1]; // filled in by Menu::Startup
static consvar_t cv_menu_playercolor = {"color", "0", 0, Color_cons_t};
// the skins there are, filled in by Menu::Startup
static CV_PossibleValue_t skin_menu_cons_t[64];
static consvar_t cv_menu_skin = {"skin", "0", 0, skin_menu_cons_t};
static consvar_t cv_menu_autoaim = {"autoaim", "1", 0, CV_OnOff};

static consvar_t cv_menu_owswitch = {"originalweaponswitch", "0", CV_HIDDEN, CV_OnOff};
static consvar_t cv_menu_weaponpref = {
    "weaponpref", "1567392481457839602224446660000", CV_HIDDEN, NULL};
CV_PossibleValue_t showmessages_cons_t[] = {{0, "None"}, {1, "Important"}, {2, "All"}, {0, NULL}};
static consvar_t cv_menu_showmessages = {"showmessages", "1", CV_HIDDEN, showmessages_cons_t};

static consvar_t cv_menu_autorun = {"autorun", "0", CV_HIDDEN, CV_OnOff};
CV_PossibleValue_t crosshair_cons_t[] = {
    {0, "Off"}, {1, "Cross"}, {2, "Angle"}, {3, "Point"}, {0, NULL}};
static consvar_t cv_menu_crosshair = {"crosshair", "0", CV_HIDDEN, crosshair_cons_t};
/*
static consvar_t cv_menu_chasecam   = {"chasecam", "0",     CV_HIDDEN, CV_OnOff};
static consvar_t cv_menu_cam_dist   = {"cam_dist", "128",   CV_HIDDEN | CV_FLOAT, NULL};
static consvar_t cv_menu_cam_height = {"cam_height", "20",  CV_HIDDEN | CV_FLOAT, NULL};
static consvar_t cv_menu_cam_speed  = {"cam_speed", "0.25", CV_HIDDEN | CV_FLOAT, NULL};
*/

static void M_HandleSetupPlayerClass(int val)
{
    S_StartLocalAmbSound(sfx_menu_adjust);

    static int i = 0;
    int n = allowed_pawntypes.size();

    if (val == KEY_LEFTARROW)
    {
        if (--i < 0)
            i = n - 1;
    }
    else
    {
        if (++i >= n)
            i = 0;
    }

    int ptype = allowed_pawntypes[i];
    LocalPlayers[cv_menu_setupplayer.value].ptype = ptype;
    if (multi_pres)
    {
        delete multi_pres;
        multi_pres = NULL;
    }
}

/*
static void M_HandleSetupPlayerSkin(int val)
{
  S_StartLocalAmbSound(sfx_menu_adjust);
  int myskin  = setupm_cvskin->value;

  if (val == KEY_LEFTARROW)
    myskin--;
  else
    myskin++;

  // check skin
  if (myskin < 0)
    myskin = numskins-1;
  if (myskin > numskins-1)
    myskin = 0;

  // check skin change
  if (myskin != setupm_player->skin)
    COM.AppendText(va("%s \"%s\"",setupm_cvskin->name ,skins[myskin].name));
}
*/

static void StorePlayerPrefs(LocalPlayerInfo &p)
{
    p.name = cv_menu_playername.str;
    p.color = cv_menu_playercolor.value;
    p.skin = cv_menu_skin.value;
    p.autoaim = cv_menu_autoaim.value;
    p.originalweaponswitch = cv_menu_owswitch.value;
    int n = min(int(strlen(cv_menu_weaponpref.str)), int(NUMWEAPONS));
    for (int i = 0; i < n; i++)
        p.weaponpref[i] = cv_menu_weaponpref.str[i];

    p.messagefilter = cv_menu_showmessages.value;

    p.autorun = cv_menu_autorun.value;
    p.crosshair = cv_menu_crosshair.value;

    p.UpdatePreferences();
}

static bool M_QuitSetupPlayerMenu()
{
    StorePlayerPrefs(LocalPlayers[current_setup]);
    current_setup = -1;

    if (multi_pres)
    {
        // delete the animated guy
        delete multi_pres;
        multi_pres = NULL;
    }

    return true;
}

void M_SetupControls(int choice)
{
    setup_gc = gamecontrol[current_setup];
    Menu::SetupNextMenu(&ControlDef);
}

static menuitem_t SetupPlayer_MI[] = {
    menuitem_t(IT_CVAR | IT_WHITE | IT_DY, NULL, "Setup player", &cv_menu_setupplayer, 5),
    menuitem_t(IT_TEXTBOX, NULL, "Name", &cv_menu_playername, 0),
    menuitem_t(IT_KEYHANDLER | IT_STRING, NULL, "Species", M_HandleSetupPlayerClass, 0),
    menuitem_t(IT_CVAR, NULL, "Color", &cv_menu_playercolor, 0),
    menuitem_t(IT_CVAR, NULL, "Skin", &cv_menu_skin, 0),
    // menuitem_t(IT_KEYHANDLER | IT_STRING, NULL, "Your skin" , M_HandleSetupPlayerSkin, 0},
    menuitem_t(IT_CVAR, NULL, "Autoaim", &cv_menu_autoaim, 0),
    menuitem_t(IT_CVAR, NULL, "Orig. weapon switch", &cv_menu_owswitch, 0),
    // menuitem_t(IT_TEXTBOX, NULL, "Weapon preference", &cv_menu_weaponpref, 0),
    menuitem_t(IT_CVAR, NULL, "Messages:", &cv_menu_showmessages, 0),
    menuitem_t(IT_CVAR, NULL, "Always Run", &cv_menu_autorun, 0),
    menuitem_t(IT_CVAR, NULL, "Crosshair", &cv_menu_crosshair, 0),
    // menuitem_t(IT_CVAR, NULL, "Crosshair scale" ,&cv_crosshairscale, 0),
    //  TODO chasecam
    menuitem_t(IT_CALL | IT_WHITE, NULL, "Setup Controls...", M_SetupControls, 0),
    menuitem_t(IT_LINK, NULL, "Mouse config...", &MouseOptionsDef, 0)};

Menu SetupPlayerDef("M_MULTI",
                    "Multiplayer",
                    &OptionsDef,
                    ITEMS(SetupPlayer_MI),
                    20,
                    30,
                    0,
                    &Menu::DrawSetupPlayer,
                    M_QuitSetupPlayerMenu);

enum setupplayer_e
{
    MI_setupp_mousecfg = 11
};

static void SetupPlayer_OnChange()
{
    unsigned xxx = cv_menu_setupplayer.value;

    if (current_setup >= 0)
        StorePlayerPrefs(
            LocalPlayers[current_setup]); // save the current setup before re-using the consvars

    current_setup = xxx;

    if (xxx == 0)
        SetupPlayer_MI[MI_setupp_mousecfg].SetMenu(&MouseOptionsDef);
    else
        SetupPlayer_MI[MI_setupp_mousecfg].SetMenu(&Mouse2OptionsDef);

    if (multi_pres)
    {
        // delete the animated guy
        delete multi_pres;
        multi_pres = NULL;
    }

    LocalPlayerInfo &p = LocalPlayers[xxx];

    cv_menu_playername.Set(p.name.c_str());
    cv_menu_playercolor.Set(p.color);
    cv_menu_skin.Set(p.skin);
    cv_menu_autoaim.Set(p.autoaim);
    cv_menu_owswitch.Set(p.originalweaponswitch);
    char temp[40]{};
    for (int i = 0; i < NUMWEAPONS; i++)
        temp[i] = p.weaponpref[i] + '0';
    temp[NUMWEAPONS] = '\0';
    cv_menu_weaponpref.Set(temp);
    cv_menu_showmessages.Set(p.messagefilter);

    cv_menu_autorun.Set(p.autorun);
    cv_menu_crosshair.Set(p.crosshair);

    if (p.ptype < 0)
        p.ptype = allowed_pawntypes[0];
}

// New modern menu functions

// M_StartLocalGame: called with itemOn (0=2p, 1=3p, 2=4p).
// cv_splitscreen = choice + 1 → 1, 2, 3 (= 2, 3, 4 players).
void M_StartLocalGame(int players)
{
    if (game.Playing())
    {
        mbox.Set(ALREADYPLAYING, NULL, MsgBox::NOTHING);
        return;
    }

    cv_splitscreen.Set(va("%d", players + 1)); // index 0=2p→sc=1, 1=3p→sc=2, 2=4p→sc=3
    cv_publicserver.Set("0"); // Local only, no network

    // Start the server setup menu
    Menu::SetupNextMenu(&Serverdef);
}

void M_StartOnThisScreen(int players, int map, int skill, bool others)
{
    cv_splitscreen.Set(va("%d", players - 1));
    game.SV_SpawnServer(false);
    game.SV_SetServerState(others);
    // without others from elsewhere it is no network game: the menu stops it, and more can join
    game.multiplayer = true;
    game.SV_StartGame(static_cast<skill_t>(skill), map, 0);
    Menu::Close(true);
}

// M_StartHostGame: called with itemOn (0=1p, 1=2p, 2=3p, 3=4p).
// cv_splitscreen = choice → 0, 1, 2, 3 (= 1, 2, 3, 4 players).
void M_StartHostGame(int local_players)
{
    if (game.Playing())
    {
        mbox.Set(ALREADYPLAYING, NULL, MsgBox::NOTHING);
        return;
    }

    cv_splitscreen.Set(va("%d", local_players)); // index 0=1p→sc=0, 1=2p→sc=1, etc.

    // Start the server setup menu
    Menu::SetupNextMenu(&Serverdef);
}

void M_JoinGame(int choice)
{
    // Go to connect menu
    Menu::SetupNextMenu(&Connectdef);
    M_Refresh(0);
}

// setup the local player(s) — called from the old options-path with MI_options_setup_p1
void M_SetupPlayer(int choice)
{
    if (choice == MI_options_setup_p1) // First local player (from Options menu)
        cv_menu_setupplayer.Set(0);

    current_setup = cv_menu_setupplayer.value;
    Menu::SetupNextMenu(&SetupPlayerDef);
}

// M_SetupPlayerDirect: called from PlayerSetup_MI with itemOn (0-3 = player 1-4).
void M_SetupPlayerDirect(int choice)
{
    cv_menu_setupplayer.Set(choice);
    current_setup = choice;
    Menu::SetupNextMenu(&SetupPlayerDef);
}

//  Draw the multi player setup menu, had some fun with player anim
void Menu::DrawSetupPlayer()
{
    LocalPlayerInfo &p = LocalPlayers[cv_menu_setupplayer.value];
    // TODO team selection, draw a team symbol...

    // draw name string
    // M_DrawTextBox(x+90,y-8,MAXPLAYERNAME,1);
    // hud_font->DrawString(x+98, y, setupm_player->name.c_str());

    // draw text cursor for name
    // if (itemOn == 0 && AnimCount < 4)   //blink cursor
    //  hud_font->DrawCharacter(x+98+hud_font->StringWidth(setupm_player->name.c_str()), y, '_',
    //  V_WHITEMAP | V_SCALE);

    // draw box around guy (1x m_menu.c:1875, 8 by 9 tiles; M_DrawTextBox here takes pixels)
    const int boxy = y + 58;
    M_DrawTextBox(PLBOXX, boxy, PLBOXW, PLBOXH);

    // draw skin string
    // TODO draw pawntype name? draw pawntype stats like Hexen?
    // hud_font->DrawString(20, y+120, setupm_cvskin->str);

    if (!multi_pres)
    {
        // if the presentation does not exist (or needed to be changed), create it anew
        multi_pres = new spritepres_t(pawn_aid[p.ptype]);
        multi_pres->color = cv_menu_playercolor.value;
        multi_pres->SetAnim(presentation_t::Run);
    }

    // animate the player in the box, by the clock: a frame can take any time
    static int walked = 0;
    const int now = M_WalkTics();
    for (int n = min(8, now - walked); n > 0; n--)
        multi_pres->Update(1);
    walked = now;

    // skin 0 is default player sprite
    // spritedef_t *sprdef = &skins[R_SkinAvailable(setupm_cvskin->str)].spritedef;
    spriteframe_t *sprframe = multi_pres->GetFrame();
    if (!sprframe)
        return;

    int color = cv_menu_playercolor.value;
    const byte *remap = R_PlayerTranslation(color, pawn_aid[p.ptype]->pclass, false, multi_pres->SpriteName());
    current_colormap = remap ? const_cast<byte *>(remap) : translationtables[0];

    // the player, standing near the bottom of the box (1x m_menu.c:1883)
    sprframe->tex[0]->Draw(PLBOXX + PLBOXW / 2, boxy + PLBOXH - 8, V_SCALE | V_MAP);

    // TODO it would be easier to draw menus if menuitems had an optional x coord as well...
    // use generic drawer for cursor, items and title
    DrawMenu();
}

//===========================================================================
//                        Server OPTIONS MENU
//===========================================================================

static menuitem_t ServerOptions_MI[] = {
    menuitem_t(IT_CVAR, NULL, "Public server", &cv_publicserver, 0),
    menuitem_t(IT_TEXTBOX, NULL, "Server name", &cv_servername, 0),
    menuitem_t(IT_TEXTBOX, NULL, "Master server", &cv_masterserver, 0),
    // 1x m_menu.c:2759 LAN search addresses
    menuitem_t(IT_TEXTBOX, NULL, "Search address 1", &cv_servers[0], 0),
    menuitem_t(IT_TEXTBOX, NULL, "Search address 2", &cv_servers[1], 0),
    menuitem_t(IT_TEXTBOX, NULL, "Search address 3", &cv_servers[2], 0),
    // who takes over if we leave: a player's name or number (n_migrate.cpp)
    menuitem_t(IT_TEXTBOX, NULL, "Next host", &cv_sv_nexthost, 0),
};

Menu ServerOptionsDef("M_OPTTTL", "OPTIONS", &OptionsDef, ITEMS(ServerOptions_MI), 28, 40);

//===========================================================================
//                        Network OPTIONS MENU
//===========================================================================

static menuitem_t NetOptions_MI[] = {
    menuitem_t(IT_CVAR, NULL, "Allow joining", &cv_allownewplayers, 0),
    menuitem_t(IT_CVAR, NULL, "Max players", &cv_maxplayers, 0),
    menuitem_t(IT_CVAR, NULL, "Wait players", &cv_wait_players, 0), // 1x m_menu.c:1422
    menuitem_t(IT_CVAR, NULL, "Wait timeout", &cv_wait_timeout, 0),
    menuitem_t(IT_CVAR, NULL, "Deathmatch type", &cv_deathmatch, 0),
    menuitem_t(IT_CVAR, NULL, "Teamplay", &cv_teamplay, 0),
    menuitem_t(IT_CVAR, NULL, "Team damage", &cv_teamdamage, 0),
    menuitem_t(IT_CVAR, NULL, "Hidden players", &cv_hiddenplayers, 0),
    menuitem_t(IT_CVAR, NULL, "Level exit mode", &cv_exitmode, 0),
    menuitem_t(IT_CVAR, NULL, "Allow exitlevel", &cv_allowexitlevel, 0),
    menuitem_t(IT_CVAR, NULL, "Fraglimit", &cv_fraglimit, 0),
    menuitem_t(IT_CVAR, NULL, "Timelimit", &cv_timelimit, 0),
    menuitem_t(IT_CVAR, NULL, "Allow autoaim", &cv_allowautoaim, 0),
    menuitem_t(IT_CVAR, NULL, "Allow freelook", &cv_allowmlook, 0),
    menuitem_t(IT_CVAR, NULL, "Allow pause", &cv_allowpause, 0),
    menuitem_t(IT_CVAR, NULL, "Allow turbo", &cv_allowturbo, 0),
    menuitem_t(IT_CVAR, NULL, "Frag's Weapon Falling", &cv_fragsweaponfalling, 0),

    menuitem_t(IT_CALL | IT_WHITE, NULL, "Game Options...", M_GameOption, 0),
};

Menu NetOptionDef("M_OPTTTL", "OPTIONS", &MultiPlayerDef, ITEMS(NetOptions_MI), 60, 40);

void M_NetOption(int choice)
{
    if (!game.server)
    {
        mbox.Set("You are not the server\nYou can't change the options\n");
        return;
    }
    Menu::SetupNextMenu(&NetOptionDef);
}

//===========================================================================
//                        Game OPTIONS MENU
//===========================================================================

// The Game Options menu tree follows 1x m_menu.c: a short page (GameOptionsMenu) with links to
// Adv Options 1 and 2, Bot Options and Network Options. The 2x only options are on Adv Options 3.
extern Menu GameOptionDef, AdvOption1Def, AdvOption2Def, AdvOption3Def, BotOptionDef;

static menuitem_t GameOptions_MI[] = {
    menuitem_t(IT_CVAR, NULL, "Item respawn", &cv_itemrespawn, 0),
    menuitem_t(IT_CVAR, NULL, "Item respawn time", &cv_itemrespawntime, 0),
    menuitem_t(IT_CVAR, NULL, "Monster respawn", &cv_respawnmonsters, 0),
    menuitem_t(IT_CVAR, NULL, "Monster respawn time", &cv_respawnmonsterstime, 0),
    menuitem_t(IT_CVAR, NULL, "Monster behavior", &cv_monbehavior, 0),
    menuitem_t(IT_CVAR, NULL, "Fast monsters", &cv_fastmonsters, 0),
    menuitem_t(IT_CVAR, NULL, "Solid corpses", &cv_solidcorpse, 0),
    menuitem_t(IT_CVAR, NULL, "Tired Run", &cv_tired_run, 0),
    menuitem_t(IT_CVAR, NULL, "Drown", &cv_drown, 0),
    menuitem_t(IT_LINK, NULL, "Adv Options >>", &AdvOption1Def, 0),
    menuitem_t(IT_LINK, NULL, "Bot Options >>", &BotOptionDef, 0),
    menuitem_t(IT_CALL | IT_WHITE, NULL, "Network Options >>", M_NetOption, 0)};

Menu GameOptionDef("M_OPTTTL", "OPTIONS", &OptionsDef, ITEMS(GameOptions_MI), 60, 40);

// 1x AdvOption1Menu
static menuitem_t AdvOption1_MI[] = {
    menuitem_t(IT_CVAR, NULL, "Gravity", &cv_gravity, 0),
    menuitem_t(IT_CVAR, NULL, "Monster gravity", &cv_monstergravity, 0),
    menuitem_t(IT_CVAR, NULL, "Monster friction", &cv_monsterfriction, 0),
    menuitem_t(IT_CVAR, NULL, "Monster door stuck", &cv_doorstuck, 0),
    menuitem_t(IT_CVAR, NULL, "Monster remember", &cv_monster_remember, 0),
    menuitem_t(IT_CVAR, NULL, "Mon avoid hazard", &cv_mbf_monster_avoid_hazard, 0),
    menuitem_t(IT_CVAR, NULL, "Monster backing", &cv_mbf_monster_backing, 0),
    menuitem_t(IT_CVAR, NULL, "Monster pursuit", &cv_mbf_pursuit, 0),
    menuitem_t(IT_CVAR, NULL, "Monster dropoff", &cv_mbf_dropoff, 0),
    menuitem_t(IT_CVAR, NULL, "Monster staylift", &cv_mbf_staylift, 0),
    menuitem_t(IT_LINK, NULL, "Next", &AdvOption2Def, 0)};

Menu AdvOption1Def("M_OPTTTL", "ADV1 OPTIONS", &GameOptionDef, ITEMS(AdvOption1_MI), 60, 40);

// 1x AdvOption2Menu
static menuitem_t AdvOption2_MI[] = {
    menuitem_t(IT_CVAR, NULL, "Enable friend", &cv_enable_friend, 0),
    menuitem_t(IT_CVAR, NULL, "Distance friend", &cv_mbf_distfriend, 0),
    menuitem_t(IT_CVAR, NULL, "Help friend", &cv_mbf_help_friend, 0),
    menuitem_t(IT_CVAR, NULL, "Dogs", &cv_mbf_dogs, 0),
    menuitem_t(IT_CVAR, NULL, "Dog jumping", &cv_mbf_dog_jumping, 0),
    menuitem_t(IT_CVAR, NULL, "Monkeys", &cv_mbf_monkeys, 0),
    menuitem_t(IT_CVAR, NULL, "Falloff", &cv_mbf_falloff, 0),
    menuitem_t(IT_CVAR, NULL, "Voodoo mode", &cv_voodoo_mode, 0),
    menuitem_t(IT_CVAR, NULL, "Insta-death", &cv_instadeath, 0),
    menuitem_t(IT_CVAR, NULL, "Zero tags", &cv_zerotag, 0),
    menuitem_t(IT_LINK, NULL, "Next", &AdvOption3Def, 0),
    menuitem_t(IT_LINK, NULL, "Game Options >>", &GameOptionDef, 0)};

Menu AdvOption2Def("M_OPTTTL", "ADV2 OPTIONS", &AdvOption1Def, ITEMS(AdvOption2_MI), 60, 40);

// Options that only 2x has.
static menuitem_t AdvOption3_MI[] = {
    menuitem_t(IT_CVAR, NULL, "Allow Jump", &cv_allowjump, 0),
    menuitem_t(IT_CVAR, NULL, "Jumpspeed", &cv_jumpspeed, 0),
    menuitem_t(IT_CVAR, NULL, "Allow rocket jump", &cv_allowrocketjump, 0),
    menuitem_t(IT_CVAR, NULL, "Voodoo dolls", &cv_voodoodolls, 0),
    menuitem_t(IT_CVAR, NULL, "Weapon recoil", &cv_weapon_recoil, 0),
    menuitem_t(IT_CVAR, NULL, "Teleport mons", &cv_tele_control, 0),
    menuitem_t(IT_CVAR, NULL, "Slow react", &cv_slow_react, 0),
    menuitem_t(IT_CVAR, NULL, "Add hostage", &cv_add_hostage, 0),
    menuitem_t(IT_CVAR, NULL, "Hostage action", &cv_hostage_action, 0),
    menuitem_t(IT_CVAR, NULL, "Door Delay", &cv_doordelay, 0),
    menuitem_t(IT_LINK, NULL, "Game Options >>", &GameOptionDef, 0)};

Menu AdvOption3Def("M_OPTTTL", "ADV3 OPTIONS", &AdvOption2Def, ITEMS(AdvOption3_MI), 60, 40);

// 1x BotOptionMenu
static menuitem_t BotOption_MI[] = {
    menuitem_t(IT_CVAR, NULL, "Bot skill", &cv_bot_skill, 0),
    menuitem_t(IT_CVAR, NULL, "Bot speed", &cv_bot_speed, 0),
    menuitem_t(IT_CVAR, NULL, "Bot skin", &cv_bot_skin, 0),
    menuitem_t(IT_CVAR, NULL, "Bot respawn", &cv_bot_respawn_time, 0),
    menuitem_t(IT_CVAR, NULL, "Bot seed", &cv_bot_randseed, 0),
    menuitem_t(IT_CVAR, NULL, "Bot gen", &cv_bot_gen, 0),
    menuitem_t(IT_CVAR, NULL, "Bot grab", &cv_bot_grab, 0),
    menuitem_t(IT_CVAR, NULL, "Bots", &cv_bots, 0)};

Menu BotOptionDef("M_OPTTTL", "BOT OPTIONS", &GameOptionDef, ITEMS(BotOption_MI), 60, 40);


//===========================================================================
//                        SOUND VOLUME MENU
//===========================================================================

void M_SfxVol(int choice);
void M_MusicVol(int choice);
void M_CDAudioVol(int choice);

enum sound_e
{
    MI_sfx_vol = 0,
};

static menuitem_t Sound_MI[] = {
    menuitem_t(IT_CV_BIGSLIDER | IT_PATCH, "M_SFXVOL", "Sound Volume", &cv_soundvolume, 's'),
    menuitem_t(IT_CV_BIGSLIDER | IT_PATCH, "M_MUSVOL", "Music Volume", &cv_musicvolume, 'm'),
    menuitem_t(IT_CV_BIGSLIDER | IT_PATCH, "M_CDVOL", "CD Volume", &cd_volume, 'c'),
};

Menu SoundDef("M_SVOL", "Sound Volume", &OptionsDef, ITEMS(Sound_MI), 80, 50);

//===========================================================================
//                        Video OPTIONS MENU
//===========================================================================

static void M_OpenGLOption(int choice)
{
    if (rendermode != render_soft)
        Menu::SetupNextMenu(&OpenGLOptionDef);
    else
        mbox.Set("You are in software mode.\n", NULL, MsgBox::NOTHING);
}

static std::array<menuitem_t, 26> VideoOptions_MI{{
    menuitem_t(IT_HEADER, NULL, "DISPLAY"),
    menuitem_t(IT_CVAR_DROPDOWN, NULL, "Renderer", &cv_renderer, 0),
    menuitem_t(IT_LINK, NULL, "Video modes...", &VidModeDef, 0),
    menuitem_t(IT_CVAR_DROPDOWN, NULL, "Display Mode", &cv_fullscreen, 0),
    menuitem_t(IT_CVAR_DROPDOWN, NULL, "Aspect Ratio", &cv_aspectratio, 0),
    menuitem_t(IT_CVAR_DROPDOWN, NULL, "VSync", &cv_vsync, 0),
    menuitem_t(IT_CVAR_DROPDOWN, NULL, "FPS Limit", &cv_fpslimit, 0),
    menuitem_t(IT_CVAR_DROPDOWN, NULL, "Smooth Motion", &cv_interpolate, 0),
    menuitem_t(IT_HEADER, NULL, "IMAGE"),
    menuitem_t(IT_CV_SLIDER | IT_STRING, NULL, "Brightness", &cv_video_gamma, 0),
    menuitem_t(IT_CV_SLIDER | IT_STRING, NULL, "Screen size", &cv_viewsize, 0),
    menuitem_t(IT_CVAR, NULL, "Scale status bar", &cv_scalestatusbar, 0),
    menuitem_t(IT_CVAR, NULL, "Stretch status bar", &cv_stretchstatusbar, 0),
    menuitem_t(IT_CVAR, NULL, "HUD style", HudStyleCvar(), 0),
    menuitem_t(IT_CVAR | IT_STRING, NULL, "HUD scale", HudScaleCvar(), 0),
    menuitem_t(IT_CVAR | IT_STRING, NULL, "Menu scale", MenuScaleCvar(), 0),
    menuitem_t(IT_HEADER, NULL, "EFFECTS"),
    menuitem_t(IT_CVAR, NULL, "Translucency", &cv_translucency, 0),
    menuitem_t(IT_CVAR, NULL, "Splats", &cv_splats, 0),
    menuitem_t(IT_CVAR, NULL, "Bloodtime", &cv_bloodtime, 0),
    menuitem_t(IT_CVAR, NULL, "Pickup Flash", &cv_pickupflash, 0),
    menuitem_t(IT_CVAR, NULL, "Invul skymap", &cv_invul_skymap, 0),
    menuitem_t(IT_CVAR, NULL, "Boom colormap", &cv_boom_colormap, 0),
    menuitem_t(IT_CVAR, NULL, "Screenslink effect", &cv_screenslink, 0),
    menuitem_t(IT_LINK | IT_DY, NULL, "Quality Settings...", &QualitySettingsDef, 10),
    menuitem_t(IT_CALL | IT_WHITE | IT_DY, NULL, "Advanced GL...", M_OpenGLOption, 10),
}};

Menu VideoOptionsDef("M_OPTTTL", "OPTIONS", &OptionsDef, int(VideoOptions_MI.size()), &VideoOptions_MI[0], 60, 40);

//===========================================================================
//                           VIDEO MODE MENU
//===========================================================================

void M_HandleVideoMode(int ch);

static menuitem_t VideoMode_MI[] = {
    menuitem_t(IT_FULL_KEYHANDLER | IT_SPACE,
               NULL,
               "",
               M_HandleVideoMode,
               0), // dummy menuitem for the control func
};

Menu VidModeDef(
    "M_VIDEO", "Video Mode", &OptionsDef, ITEMS(VideoMode_MI), 48, 36, 0, &Menu::DrawVideoMode);

// added:30-01-98:
#define MAXCOLUMNMODES 10 // max modes displayed in one column
#define MAXMODEDESCS (MAXCOLUMNMODES * 3)

struct modedesc_t
{
    int modenum;      // video mode number in the vidmodes list
    const char *desc; // XXXxYYY
    int iscur;        // 1 if it is the current active mode
};

static modedesc_t modedescs[MAXMODEDESCS];

// Draw the video modes list, a-la-Quake
void Menu::DrawVideoMode()
{
    int i, j, dup, row, col, nummodes;
    const char *desc;
    char temp[80]{};

    DrawTitle();

    vidm_nummodes = 0;
    nummodes = I_NumVideoModes();

    for (i = 0; i < nummodes && vidm_nummodes < MAXMODEDESCS; i++)
    {
        desc = I_GetVideoModeName(i);
        if (desc)
        {
            modedescs[vidm_nummodes].modenum = i;
            modedescs[vidm_nummodes].desc    = desc;
            modedescs[vidm_nummodes].iscur   = (i == vid.modenum) ? 1 : 0;
            vidm_nummodes++;
        }
    }

    vidm_column_size = (vidm_nummodes + 2) / 3;

    // Sync cursor to the active mode the first time this menu is drawn per session.
    // Consecutive tics with NowTic == prev+1 mean the user is already navigating.
    static tic_t vidm_prev_tic = (tic_t)-2;
    if (NowTic != vidm_prev_tic + 1)
    {
        // Menu was just (re-)opened — place cursor on the current active mode.
        vidm_current = 0;
        for (j = 0; j < vidm_nummodes; j++)
        {
            if (modedescs[j].modenum == vid.modenum)
            {
                vidm_current = j;
                break;
            }
        }
    }
    vidm_prev_tic = NowTic;

    // Clamp in case the list shrank (e.g. display mode switch).
    if (vidm_current >= vidm_nummodes)
        vidm_current = vidm_nummodes - 1;

    row = 16;
    col = y;
    for (i = 0; i < vidm_nummodes; i++)
    {
        hud_font->DrawString(
            row, col, modedescs[i].desc, (modedescs[i].iscur ? V_WHITEMAP : 0) | V_SCALE);
        spots.push_back({Spot::MODE, float(row) - 10, float(col), 8 * 13, 8, i});

        col += 8;
        if ((i % vidm_column_size) == (vidm_column_size - 1))
        {
            row += 8 * 13;
            col = 36;
        }
    }

    if (vidm_testingmode > 0)
    {
        sprintf(temp, "TESTING MODE %s", modedescs[vidm_current].desc);
        M_CenterText(y + 80 + 24, temp);
        M_CenterText(y + 90 + 24, "Please wait 5 seconds...");
    }
    else
    {
        M_CenterText(y + 60 + 24, "Press ENTER to set mode");

        M_CenterText(y + 70 + 24, "T to test mode for 5 seconds");

        sprintf(temp, "D to make %s the default", I_GetVideoModeName(vid.modenum));
        M_CenterText(y + 80 + 24, temp);

        sprintf(temp,
                "Current default is %dx%d (%d bits)",
                cv_scr_width.value,
                cv_scr_height.value,
                cv_scr_depth.value);
        M_CenterText(y + 90 + 24, temp);

        M_CenterText(y + 100 + 24, "Press ESC to exit");
    }

    // Draw the cursor for the VidMode menu
    if (AnimCount < 4) // use the Skull anim counter to blink the cursor
    {
        i = 16 - 10 + ((vidm_current / vidm_column_size) * 8 * 13);
        j = y + ((vidm_current % vidm_column_size) * 8);
        hud_font->DrawCharacter(i, j, '*', V_WHITEMAP | V_SCALE);
    }
}

// added:30-01-98: special menuitem key handler for video mode list
void M_HandleVideoMode(int key)
{
    switch (key)
    {
        case KEY_DOWNARROW:
            S_StartLocalAmbSound(sfx_menu_move);
            vidm_current++;
            if (vidm_current >= vidm_nummodes)
                vidm_current = 0;
            break;

        case KEY_UPARROW:
            S_StartLocalAmbSound(sfx_menu_move);
            vidm_current--;
            if (vidm_current < 0)
                vidm_current = vidm_nummodes - 1;
            break;

        case KEY_LEFTARROW:
            S_StartLocalAmbSound(sfx_menu_move);
            vidm_current -= vidm_column_size;
            if (vidm_current < 0)
                vidm_current = (vidm_column_size * 3) + vidm_current;
            if (vidm_current >= vidm_nummodes)
                vidm_current = vidm_nummodes - 1;
            break;

        case KEY_RIGHTARROW:
            S_StartLocalAmbSound(sfx_menu_move);
            vidm_current += vidm_column_size;
            if (vidm_current >= (vidm_column_size * 3))
                vidm_current %= vidm_column_size;
            if (vidm_current >= vidm_nummodes)
                vidm_current = vidm_nummodes - 1;
            break;

        case KEY_ENTER:
            S_StartLocalAmbSound(sfx_menu_move);
            if (!vid.setmodeneeded) // in case the previous setmode was not finished
                vid.setmodeneeded = modedescs[vidm_current].modenum + 1;
            break;

        case 'T':
        case 't':
            S_StartLocalAmbSound(sfx_menu_close);
            vidm_testingmode = TICRATE * 5;
            vidm_previousmode = vid.modenum;
            if (!vid.setmodeneeded) // in case the previous setmode was not finished
                vid.setmodeneeded = modedescs[vidm_current].modenum + 1;
            return;

        case 'D':
        case 'd':
            // current active mode becomes the default mode.
            S_StartLocalAmbSound(sfx_menu_close);
            vid.SetDefaultMode();
            return;

        default:
            break;
    }
}

//===========================================================================
//                        INPUT SETTINGS MENU
//===========================================================================

static menuitem_t InputSettings_MI[] = {
    menuitem_t(IT_CVAR, NULL, "Use Mouse", &cv_usemouse[0], 0),
    menuitem_t(IT_CVAR, NULL, "Always MouseLook", &cv_automlook[0], 0),
    menuitem_t(IT_CVAR, NULL, "Mouse Move", &cv_mousemove[0], 0),
    menuitem_t(IT_CVAR, NULL, "Invert Mouse", &cv_invertmouse[0], 0),
    menuitem_t(IT_CV_SLIDER | IT_STRING, NULL, "Mouse x-speed", &cv_mousesensx[0], 0),
    menuitem_t(IT_CV_SLIDER | IT_STRING, NULL, "Mouse y-speed", &cv_mousesensy[0], 0)
};

Menu InputSettingsDef("M_OPTTTL", "INPUT SETTINGS", &OptionsDef, ITEMS(InputSettings_MI), 50, 40);

//===========================================================================
//                        Mouse OPTIONS MENU
//===========================================================================

// added:24-03-00: note: alphaKey member is the y offset
static menuitem_t MouseOptions_MI[] = {
    menuitem_t(IT_CVAR, NULL, "Use Mouse", &cv_usemouse[0], 0),
    menuitem_t(IT_CVAR, NULL, "Always MouseLook", &cv_automlook[0], 0),
    menuitem_t(IT_CVAR, NULL, "Mouse Move", &cv_mousemove[0], 0),
    menuitem_t(IT_CVAR, NULL, "Invert Mouse", &cv_invertmouse[0], 0),
    menuitem_t(IT_CV_SLIDER | IT_STRING, NULL, "Mouse x-speed", &cv_mousesensx[0], 0),
    menuitem_t(IT_CV_SLIDER | IT_STRING, NULL, "Mouse y-speed", &cv_mousesensy[0], 0)
    // #ifdef __MACOS__
    //  ,menuitem_t(IT_CALL | IT_WHITE, NULL, "Configure Input Sprocket..."  , macConfigureInput},
    //  60)
    // #endif
};

Menu MouseOptionsDef("M_OPTTTL", "OPTIONS", &SetupPlayerDef, ITEMS(MouseOptions_MI), 50, 40);

//===========================================================================
// Second mouse config for the splitscreen player
//===========================================================================

static menuitem_t Mouse2Options_MI[] = {
    menuitem_t(IT_CVAR, NULL, "Second Mouse Serial Port", &cv_mouse2port, 0),
    menuitem_t(IT_CVAR, NULL, "Use Mouse 2", &cv_usemouse[1], 0),
    menuitem_t(IT_CVAR, NULL, "Always MouseLook", &cv_automlook[1], 0),
    menuitem_t(IT_CVAR, NULL, "Mouse Move", &cv_mousemove[1], 0),
    menuitem_t(IT_CVAR, NULL, "Invert Mouse", &cv_invertmouse[1], 0),
    menuitem_t(IT_CV_SLIDER | IT_STRING, NULL, "Mouse x-speed", &cv_mousesensx[1], 0),
    menuitem_t(IT_CV_SLIDER | IT_STRING, NULL, "Mouse y-speed", &cv_mousesensy[1], 0)};

Menu Mouse2OptionsDef("M_OPTTTL", "OPTIONS", &SetupPlayerDef, ITEMS(Mouse2Options_MI), 60, 40);

//===========================================================================
//                          CONTROLS MENU
//===========================================================================

/// returns the "control focus" to the shared controls
static bool M_QuitControlsMenu()
{
    setup_gc = commoncontrols;
    return true;
}

static menuitem_t Control_MI[] = {menuitem_t(IT_CONTROLSTR, NULL, "Fire", gc_fire),
                                  menuitem_t(IT_CONTROLSTR, NULL, "Use/Open", gc_use),
                                  menuitem_t(IT_CONTROLSTR, NULL, "Jump", gc_jump),
                                  menuitem_t(IT_CONTROLSTR, NULL, "Come Here", gc_comehere),
                                  menuitem_t(IT_CONTROLSTR, NULL, "Forward", gc_forward),
                                  menuitem_t(IT_CONTROLSTR, NULL, "Backpedal", gc_backward),
                                  menuitem_t(IT_CONTROLSTR, NULL, "Turn Left", gc_turnleft),
                                  menuitem_t(IT_CONTROLSTR, NULL, "Turn Right", gc_turnright),
                                  menuitem_t(IT_CONTROLSTR, NULL, "Run", gc_speed),
                                  menuitem_t(IT_CONTROLSTR, NULL, "Strafe On", gc_strafe),
                                  menuitem_t(IT_CONTROLSTR, NULL, "Strafe Left", gc_strafeleft),
                                  menuitem_t(IT_CONTROLSTR, NULL, "Strafe Right", gc_straferight),
                                  menuitem_t(IT_CONTROLSTR, NULL, "Look Up", gc_lookup),
                                  menuitem_t(IT_CONTROLSTR, NULL, "Look Down", gc_lookdown),
                                  menuitem_t(IT_CONTROLSTR, NULL, "Center View", gc_centerview),
                                  menuitem_t(IT_CONTROLSTR, NULL, "Mouselook", gc_mouseaiming),
                                  menuitem_t(IT_LINK | IT_DY, NULL, "more", &ControlDef2, 20)};

Menu ControlDef("M_CONTRO",
                "Setup Controls",
                &SetupPlayerDef,
                ITEMS(Control_MI),
                40,
                40,
                0,
                &Menu::DrawControl,
                &M_QuitControlsMenu);

static menuitem_t Control2_MI[] = {
    menuitem_t(IT_CONTROLSTR, NULL, "Fist/Chainsaw", gc_weapon1),
    menuitem_t(IT_CONTROLSTR, NULL, "Pistol", gc_weapon2),
    menuitem_t(IT_CONTROLSTR, NULL, "Shotgun/Double", gc_weapon3),
    menuitem_t(IT_CONTROLSTR, NULL, "Chaingun", gc_weapon4),
    menuitem_t(IT_CONTROLSTR, NULL, "Rocket Launcher", gc_weapon5),
    menuitem_t(IT_CONTROLSTR, NULL, "Plasma rifle", gc_weapon6),
    menuitem_t(IT_CONTROLSTR, NULL, "BFG", gc_weapon7),
    menuitem_t(IT_CONTROLSTR, NULL, "Chainsaw", gc_weapon8),
    menuitem_t(IT_CONTROLSTR, NULL, "Previous Weapon", gc_prevweapon),
    menuitem_t(IT_CONTROLSTR, NULL, "Next Weapon", gc_nextweapon),
    menuitem_t(IT_CONTROLSTR, NULL, "Best Weapon", gc_bestweapon),
    menuitem_t(IT_CONTROLSTR, NULL, "Inventory Left", gc_invprev),
    menuitem_t(IT_CONTROLSTR, NULL, "Inventory Right", gc_invnext),
    menuitem_t(IT_CONTROLSTR, NULL, "Inventory Use", gc_invuse),
    menuitem_t(IT_CONTROLSTR, NULL, "Fly down/Drop flag", gc_flydown),
    menuitem_t(IT_LINK | IT_DY, NULL, "more", &ControlDef, 20)};

Menu ControlDef2("M_CONTRO",
                 "Setup Controls",
                 &SetupPlayerDef,
                 ITEMS(Control2_MI),
                 40,
                 40,
                 0,
                 &Menu::DrawControl,
                 &M_QuitControlsMenu);

//  Draws the Customise Controls menu
void Menu::DrawControl()
{
    // draw title, strings and submenu
    DrawMenu();

    M_CenterText(y - 12,
                 (cv_menu_setupplayer.value ? "SET CONTROLS FOR SECONDARY PLAYER"
                                            : "ENTER TO CHANGE, BACKSPACE TO CLEAR"));
}

// returns true when finished
static bool M_ChangecontrolResponse(event_t *ev)
{
    if (ev->type != ev_keydown)
        return false; // ignore mouse movements, just get buttons

    int ch = ev->data1;

    if (ch == KEY_ESCAPE || ch == KEY_PAUSE)
        return true; // ESCAPE cancels

    int control = controltochange;

    // check if we already use this key here
    int found = -1;
    if (setup_gc[control][0] == ch)
        found = 0;
    else if (setup_gc[control][1] == ch)
        found = 1;

    if (found >= 0)
    {
        // key already used here
        // replace mouse and joy clicks by double clicks
        if (ch >= KEY_MOUSE1 && ch <= KEY_MOUSE1 + MOUSEBUTTONS)
        {
            ch = ch - KEY_MOUSE1 + KEY_DBLMOUSE1;
            G_CheckDoubleUsage(ch);
            setup_gc[control][found] = ch;
            return true;
        }

        /* FIXME new joystick code ignores double clicks for now.
       else
       if (ch>=KEY_JOY1 && ch<=KEY_JOY1+JOYBUTTONS)
       setup_gc[control][found] = ch-KEY_JOY1+KEY_DBLJOY1;
        */

        // not a double click, exchange primary and secondary
        setup_gc[control][found] = setup_gc[control][!found];
        setup_gc[control][!found] = ch;
        return true;
    }

    // key not used here
    G_CheckDoubleUsage(ch);

    if (setup_gc[control][0] == KEY_NULL)
        found = 0;
    else if (setup_gc[control][1] == KEY_NULL)
        found = 1;
    else
    {
        // shift
        setup_gc[control][0] = setup_gc[control][1];
        found = 1;
    }

    setup_gc[control][found] = ch;
    return true;
}

static void M_ChangeControl(const char *str, int key)
{
    static char tmp[55]{};

    controltochange = key;
    sprintf(tmp, "Hit the new key for\n%s\nESC to cancel", str);

    mbox.SetHandler(tmp, M_ChangecontrolResponse);
}

//===========================================================================
//                          Read This! MENU 1
//===========================================================================

static menuitem_t Read1_MI[] = {menuitem_t(IT_SUBMENU | IT_SPACE, NULL, "", &ReadDef2, 0)};

Menu ReadDef1(NULL, "Readme1", &MainMenuDef, ITEMS(Read1_MI), 280, 185, 0, &Menu::DrawReadThis1);

//
// Read This Menus
// Had a "quick hack to fix romero bug"
//
void Menu::DrawReadThis1()
{
    Material *m = NULL;
    switch (game.mode)
    {
        case gm_doom2:      m = materials.Get("HELP");  break;
        case gm_doom1:
        case gm_heretic:
        case gm_hexen:      m = materials.Get("HELP1"); break;
        default:            break;
    }
    if (m)
    {
        if (rendermode == render_opengl)
            m->DrawFullscreen();
        else
            m->Draw(0, 0, V_SCALE);
    }
    return;
}

//===========================================================================
//                          Read This! MENU 2
//===========================================================================

static menuitem_t Read2_MI[] = {menuitem_t(IT_SUBMENU | IT_SPACE, NULL, "", &MainMenuDef, 0)};

Menu ReadDef2(NULL, "Readme2", &ReadDef1, ITEMS(Read2_MI), 330, 175, 0, &Menu::DrawReadThis2);

// Read This Menus - optional second page.
void Menu::DrawReadThis2()
{
    Material *m = NULL;
    switch (game.mode)
    {
        case gm_doom2:
            // This hack keeps us from having to change menus.
            m = materials.Get("CREDIT");
            break;
        case gm_doom1:
        case gm_heretic:
        case gm_hexen:
            m = materials.Get("HELP2");
            break;
        default:
            break;
    }
    if (m)
    {
        if (rendermode == render_opengl)
            m->DrawFullscreen();
        else
            m->Draw(0, 0, V_SCALE);
    }
    return;
}

//===========================================================================
//                        QuickSAVE & QuickLOAD
//===========================================================================

char tempstring[80];

void M_QuickSaveResponse(int ch)
{
    if (ch == 'y')
    {
        M_DoSave(quickSaveSlot);
        S_StartLocalAmbSound(sfx_menu_close);
    }
}

void M_QuickSave()
{
    /*
    if (demorecording)
      {
        S_StartLocalAmbSound(sfx_menu_fail);
        return;
      }
    */

    if (game.state != GameInfo::GS_LEVEL)
        return;

    if (quickSaveSlot < 0)
    {
        Menu::Open();
        M_ReadSaveStrings();
        Menu::SetupNextMenu(&SaveDef);
        return;
    }
    sprintf(tempstring, QSPROMPT, savegamestrings[quickSaveSlot]);
    mbox.Set(tempstring, M_QuickSaveResponse, MsgBox::YESNO);
}

void M_QuickLoadResponse(int ch)
{
    if (ch == 'y')
    {
        M_LoadSelect(quickSaveSlot);
        S_StartLocalAmbSound(sfx_menu_close);
    }
}

void M_QuickLoad()
{
    if (game.netgame)
    {
        mbox.Set(QLOADNET, NULL, MsgBox::NOTHING);
        return;
    }

    if (quickSaveSlot < 0)
    {
        mbox.Set(QSAVESPOT, NULL, MsgBox::NOTHING);
        return;
    }
    sprintf(tempstring, QLPROMPT, savegamestrings[quickSaveSlot]);
    mbox.Set(tempstring, M_QuickLoadResponse, MsgBox::YESNO);
}

//==========================================================================
//                       Menu class implementation
//==========================================================================

// static class members
font_t *Menu::font;
short Menu::AnimCount;
Material *Menu::pointer[2];
int Menu::which_pointer;
int Menu::SkullBaseLump;
tic_t Menu::NowTic;
Menu *Menu::currentMenu;
short Menu::itemOn;
bool Menu::active;
bool Menu::modern_on;
Menu *Menu::classic_root;
IMenuBackend *Menu::s_menuBackend;

/// Static production backend instance (lifetime: whole program).
static ProductionMenuBackend s_productionBackend;

/// constructor
Menu::Menu(const char *tpic,
           const char *t,
           Menu *up,
           int nitems,
           menuitem_t *it,
           short mx,
           short my,
           short on,
           drawfunc_t df,
           quitfunc_t qf)
{
    titlepic = tpic;
    title = t;
    parent = up;
    numitems = nitems;
    items = it;
    x = mx;
    y = my;
    lastOn = on;
    drawroutine = df;
    quitroutine = qf;
}

/// Updates pointer animation, implements vidmode testing
void Menu::Ticker()
{
    if (active && currentMenu == &Connectdef)
        UpdateServerRows();

    if (--AnimCount <= 0)
    {
        AnimCount = 8;
        which_pointer ^= 1;
    }

    modern::Ticker();

    // test mode for five seconds
    if (vidm_testingmode > 0)
    {
        // restore the previous video mode
        if (--vidm_testingmode == 0)
            vid.setmodeneeded = vidm_previousmode + 1;
    }
}

/// Open menu eats all events. Closed menu only eats F-keys and esc.
std::string Menu::Describe()
{
    if (mbox.Active())
    {
        std::string s = mbox.text ? mbox.text : "";
        return "message: " + s.substr(0, s.find('\n'));
    }
    if (!active || !currentMenu)
        return "closed";
    if (modern_on)
        return modern::Describe();
    if (menu_dropdown_open && currentMenu->items[itemOn].GetCV())
        return std::string("choose: ") +
               currentMenu->items[itemOn].GetCV()->PossibleValue[menu_dropdown_index].strvalue;
    std::string s = currentMenu->title ? currentMenu->title : "?";
    const menuitem_t &item = currentMenu->items[itemOn];
    s += " / ";
    const int row = itemOn - CONNECT_ROWS;
    if (currentMenu == &Connectdef && row >= 0 && size_t(row) < game.net->serverlist.size())
        s += "server " + game.net->serverlist[row]->name;
    else
        s += item.text ? item.text : item.pic ? item.pic : "";
    return s;
}

bool Menu::AsksYesNo()
{
    return mbox.Active() && mbox.type == MsgBox::YESNO;
}

bool Menu::Asks()
{
    return mbox.Active();
}

bool Menu::TakesArrows()
{
    return active && !mbox.Active() && !textbox.Active();
}

bool Menu::TakesPointer()
{
    return mbox.Active() ? mbox.type != MsgBox::EVENTHANDLER : active;
}

/// Sets a slider to where it was touched.
static void SetSlider(const Spot &s, consvar_t *cv, float x)
{
    // the knob goes from 8 pixels in to as many before the end (M_DrawSlider, M_DrawThermo)
    float at = (x - (s.x + 12)) / (s.w - 30);
    at = max(0.0f, min(at, 1.0f));
    const float from = cv->PossibleValue[0].value, to = cv->PossibleValue[1].value;
    const float value = from + at * (to - from);
    if (cv->flags & CV_FLOAT)
        cv->Set(va("%.4f", value / 65536));
    else
        cv->Set(int(floorf(value + 0.5f)));
}

void Menu::Pointer(pointer_t what, float px, float py)
{
    if (mbox.Active() ? modern::Wanted() && mbox.type != MsgBox::EVENTHANDLER : active && modern_on)
    {
        pointer_used = true;
        I_WindowToScreen(px, py);
        const bool chosen = modern::Pointer(what, px, py);
        if (!chosen)
            return;
        event_t ev = {ev_keydown, KEY_MOUSE1, 0, 0};
        if (!mbox.Active())
            modern::Key(KEY_MOUSE1);
        else
        {
            const bool question = mbox.type == MsgBox::YESNO;
            ev.data1 = modern::MessageKey(KEY_MOUSE1, question ? 1 : 0);
            if (ev.data1 >= 0)
                mbox.Input(&ev);
            else if (!question)
                mbox.Close();
        }
        return;
    }
    I_WindowToMenu(px, py);

    static bool pressed = false, dragged = false;
    static Spot from = {Spot::KEY, 0, 0, 0, 0, 0}; ///< what was pressed
    static Spot *slider = NULL;
    static float last_y = 0;

    pointer_used = true;

    if (what == POINTER_GONE)
    {
        pressed = false;
        slider = NULL;
        return;
    }

    if (mbox.Active())
    {
        if (what == POINTER_DOWN)
            pressed = true;
        if (what != POINTER_UP || !pressed)
            return;
        pressed = false;
        if (mbox.type == MsgBox::YESNO)
        {
            const Spot *s = SpotAt(px, py);
            if (!mbox.buttons)
                mbox.AddButtons();
            else if (s && s->kind == Spot::YESNO)
            {
                event_t ev = {ev_keydown, s->value, 0, 0};
                mbox.Input(&ev);
            }
        }
        else if (mbox.type == MsgBox::EVENTHANDLER)
        {
            event_t ev = {ev_keydown, KEY_ESCAPE, 0, 0}; // a finger cannot be bound
            mbox.Input(&ev);
        }
        else
            mbox.Close();
        return;
    }
    if (!active)
        return;

    if (textbox.Active())
    {
        if (what == POINTER_UP && pressed)
            textbox.Input(KEY_ENTER); // done with it
        pressed = what == POINTER_DOWN;
        return;
    }

    Menu *m = currentMenu;
    if (menu_use_newui && MenuIsSubMenu(m))
    {
        // those menus do not say where things are
        if (what == POINTER_DOWN)
            m->MenuResponder(KEY_ENTER);
        return;
    }

    if (slider)
    {
        if (what == POINTER_UP)
        {
            slider = NULL;
            pressed = false;
        }
        else if (from.value < m->numitems && m->items[from.value].GetCV())
            SetSlider(from, m->items[from.value].GetCV(), px);
        return;
    }

    const Spot *s = SpotAt(px, py);

    // what is under it lights up
    if (s && !dragged && what != POINTER_UP)
    {
        const short was = itemOn;
        if (s->kind == Spot::OPTION)
            menu_dropdown_index = s->value;
        else if (s->kind == Spot::MODE)
            vidm_current = s->value;
        else if (!menu_dropdown_open && (s->kind == Spot::ROW || s->kind == Spot::SLIDER))
            itemOn = s->value;
        if (itemOn != was)
            S_StartLocalAmbSound(sfx_menu_move);
    }

    switch (what)
    {
        case POINTER_DOWN:
            pressed = true;
            dragged = false;
            last_y = py;
            from.kind = Spot::KEY;
            from.value = 0;
            if (s)
                from = *s;
            if (s && s->kind == Spot::SLIDER && !menu_dropdown_open)
            {
                slider = &from;
                S_StartLocalAmbSound(sfx_menu_adjust);
                SetSlider(from, m->items[from.value].GetCV(), px);
            }
            return;

        case POINTER_DRAG:
            if (!pressed || menu_dropdown_open)
                return;
            if (!dragged && fabsf(py - last_y) < 6)
                return; // a finger is never quite still
            if (!dragged)
                last_y = py; // no jump
            dragged = true;
            m->ScrollBy(int(last_y - py));
            last_y -= int(last_y - py);
            return;

        case POINTER_UP:
            break;

        default:
            return;
    }

    const bool tap = pressed && !dragged;
    pressed = dragged = false;
    if (!tap)
        return;
    if (menu_dropdown_open)
    {
        // beside the list: leave it as it was
        m->MenuResponder(s && s->kind == Spot::OPTION ? KEY_ENTER : KEY_BACKSPACE);
        return;
    }
    if (!s || s->kind != from.kind || s->value != from.value)
        return;
    switch (s->kind)
    {
        case Spot::ROW:
            itemOn = s->value;
            m->MenuResponder((m->items[itemOn].flags & IT_TYPE_MASK) == IT_KEYHANDLER ? KEY_RIGHTARROW : KEY_ENTER);
            break;
        case Spot::MODE:
            m->MenuResponder(KEY_ENTER);
            break;
        case Spot::KEY:
            m->MenuResponder(s->value);
            break;
        case Spot::SCROLL:
            m->ScrollBy(s->value);
            break;
        default:
            break;
    }
}

bool Menu::Responder(event_t *ev)
{
    NowTic = I_GetTics();

    // Menu uses only keydown events; the mouse and fingers come to Pointer()
    int ch = -1;
    if (ev->type == ev_keydown)
    {
        ch = ev->data1;
        if (ch < KEY_MOUSE1 || ch >= KEY_MOUSE1 + MOUSEBUTTONS)
            pointer_used = false;
    }

    // quick dev screenshot hack...
    if (devparm && ch == KEY_F1)
    {
        COM.AppendText("screenshot\n");
        return true;
    }

    // the names of the buttons shown follow what is used
    if (ev->type == ev_keydown && ch != KEY_F1)
    {
        // the Back of a phone is Esc, and its keyboard on the screen types letters
        const bool pad = ev->data3 == KEY_FROM_PAD;
        if (pad || !modern::TouchNames() || (ch >= KEY_UPARROW && ch <= KEY_LEFTARROW))
            modern::UsedPad(pad);
    }

    // active message box swallows all input.
    if (mbox.Active())
    {
        if (modern::Wanted() && ev->type == ev_keydown)
        {
            const int kind = mbox.type == MsgBox::YESNO ? 1 : mbox.type == MsgBox::EVENTHANDLER ? 2 : 0;
            event_t e = *ev;
            e.data1 = modern::MessageKey(ch, kind);
            if (e.data1 >= 0)
                mbox.Input(&e);
            return true;
        }
        mbox.Input(ev);
        return true;
    }

    // F-keys etc. (these cannot be used as controls!)
    if (!active)
    {
        switch (ch)
        {
            case KEY_F1: // Help key
                Open();
                OpenClassic(&ReadDef1);
                break;

            case KEY_F2: // Save
                Open();
                S_StartLocalAmbSound(sfx_menu_open);
                M_SaveGame(0);
                return true;

            case KEY_F3: // Load
                Open();
                S_StartLocalAmbSound(sfx_menu_open);
                M_LoadGame(0);
                return true;

            case KEY_F4: // Sound Volume
                Open();
                SetupNextMenu(&SoundDef);
                break;

            case KEY_F5: // Video Menu
                Open();
                Menu::SetupNextMenu(&VidModeDef);
                // M_ChangeDetail(0);
                break;

            case KEY_F6: // Quicksave
                S_StartLocalAmbSound(sfx_menu_open);
                M_QuickSave();
                return true;

            case KEY_F7: // Options menu
                Open();
                Menu::SetupNextMenu(&OptionsDef);
                // M_EndGame(0);
                break;

            case KEY_F8: // Toggle messages
                         // cv_showmessages.AddValue(1); TODO replace
                break;

            case KEY_F9: // Quickload
                S_StartLocalAmbSound(sfx_menu_open);
                M_QuickLoad();
                return true;

            case KEY_F10: // Quit DOOM
                S_StartLocalAmbSound(sfx_menu_open);
                M_QuitDOOM(0);
                return true;

            case KEY_F11: // Toggle gamma correction
                cv_video_gamma.AddValue(1);
                break;

            case KEY_ESCAPE: // Open the main menu
                Open();
                break;

            case KEY_PAUSE:
                COM.AppendText("pause\n");
                return true;

            default: // not a recognized keydown event
                // the title and the demos wait for any key
                if (ch < 0 || !modern::Wanted() || !modern::Attract() || con.IsOpen() ||
                    (ch >= KEY_NUMLOCK && ch <= KEY_MODE) || ch == KEY_PRINT || ch == KEY_F12)
                    return false;
                Open();
                break;
        }

        S_StartLocalAmbSound(sfx_menu_open);
        return true;
    }

    // the menu is active!
    if (modern_on)
    {
        if (ch != -1)
            modern::Key(ch, ev->data2);
        return true;
    }

    // remap virtual keys (mouse & joystick buttons)
    switch (ch)
    {
        case KEY_MOUSE1:
        case KEY_JOY0BUT0:
            ch = KEY_ENTER;
            break;
        case KEY_MOUSE1 + 1:
        case KEY_JOY0BUT1:
            ch = KEY_BACKSPACE;
            break;
        case KEY_MOUSEWHEELUP:
            ch = KEY_UPARROW;
            break;
        case KEY_MOUSEWHEELDOWN:
            ch = KEY_DOWNARROW;
            break;
    }

    if (ch == -1)
        return true; // Not a keydown event, but eat it anyway.

    // textbox...
    if (textbox.Active())
    {
        // what was typed, with Shift: a name has capitals and an address a colon
        textbox.Input(ev->data2 >= 32 && ev->data2 < 127 ? ev->data2 : ch);
        return true;
    }

    // FIXME check
    return currentMenu->MenuResponder(ch);
}

bool Menu::MenuResponder(int key)
{
    // esc exits menu
    if (key == KEY_ESCAPE)
    {
        if (menu_dropdown_open)
        {
            // only the list of choices
            menu_dropdown_open = false;
            S_StartLocalAmbSound(sfx_menu_close);
            return true;
        }
        if (vidm_testingmode > 0)
        {
            // change back to the previous mode quickly
            vid.setmodeneeded = vidm_previousmode + 1;
            vidm_testingmode = 0;
            return true;
        }
        lastOn = itemOn;

        if (parent)
        {
            if (quitroutine)
            {
                if (!quitroutine())
                    return true; // we can't quit this menu (also used to set parameter from the
                                 // menu)
            }

            GoUp();
            S_StartLocalAmbSound(sfx_menu_close); // it's a matter of taste which sound to choose
        }
        else
        {
            S_StartLocalAmbSound(sfx_menu_close);
            Close(true);
        }
        return true;
    }

    if (menu_dropdown_open)
    {
        if (menu_dropdown_item < 0 || menu_dropdown_item >= numitems ||
            menu_dropdown_item != itemOn)
        {
            menu_dropdown_open = false;
        }
        else
        {
            menuitem_t &item = items[menu_dropdown_item];
            consvar_t *cv = item.GetCV();
            int count = MenuPossibleValueCount(cv);
            if (count <= 0)
            {
                menu_dropdown_open = false;
            }
            else
            {
                switch (key)
                {
                    case KEY_UPARROW:
                        menu_dropdown_index = (menu_dropdown_index - 1 + count) % count;
                        S_StartLocalAmbSound(sfx_menu_move);
                        return true;
                    case KEY_DOWNARROW:
                        menu_dropdown_index = (menu_dropdown_index + 1) % count;
                        S_StartLocalAmbSound(sfx_menu_move);
                        return true;
                    case KEY_LEFTARROW:
                        menu_dropdown_index = (menu_dropdown_index - 1 + count) % count;
                        S_StartLocalAmbSound(sfx_menu_move);
                        return true;
                    case KEY_RIGHTARROW:
                        menu_dropdown_index = (menu_dropdown_index + 1) % count;
                        S_StartLocalAmbSound(sfx_menu_move);
                        return true;
                    case KEY_ENTER:
                        if (cv && cv->PossibleValue)
                            cv->Set(cv->PossibleValue[menu_dropdown_index].strvalue);
                        menu_dropdown_open = false;
                        S_StartLocalAmbSound(sfx_menu_choose);
                        return true;
                    case KEY_BACKSPACE:
                        menu_dropdown_open = false;
                        S_StartLocalAmbSound(sfx_menu_close);
                        return true;
                    default:
                        return true;
                }
            }
        }
    }

    int type = items[itemOn].flags & IT_TYPE_MASK;

    // full keyhandler (eats anything but esc)
    if (type == IT_FULL_KEYHANDLER)
    {
        items[itemOn].GetFunc()(key);
        return true;
    }

    // menu item movement
    // In newui mode, delegate UP/DOWN to the focused widget (if it handles its
    // own navigation, e.g. ListWidget) or to the WidgetPanel (focus skip logic).
    if (menu_use_newui && MenuIsSubMenu(this))
    {
        // Use (or build) the cached panel.
        WidgetPanel *&wpanel_ref = s_widget_panels[this];
        if (!wpanel_ref)
            wpanel_ref = MenuToWidgetPanel(items, numitems);

        Widget *focused_w = wpanel_ref->At(itemOn);

        // Widgets that manage their own UP/DOWN (e.g. ListWidget) get first crack.
        if (focused_w && focused_w->HandlesNavKeys())
        {
            bool consumed = focused_w->HandleKey(key);
            if (consumed)
            {
                S_StartLocalAmbSound(sfx_menu_move);
                return true;
            }
            // Widget returned false (e.g. at list boundary) — fall through
            // to HandleNavKey so focus moves to the next widget.
        }

        if (wpanel_ref->HandleNavKey(key, itemOn, numitems))
        {
            S_StartLocalAmbSound(sfx_menu_move);
            return true;
        }
    }

    switch (key)
    {
        case KEY_DOWNARROW:
            do
            {
                if (++itemOn >= numitems)
                    itemOn = 0;
            } while ((items[itemOn].flags & IT_TYPE_MASK) == IT_NONE ||
                     MenuItemDisabled(items[itemOn]));
            S_StartLocalAmbSound(sfx_menu_move);
            return true;

        case KEY_UPARROW:
            do
            {
                if (!itemOn)
                    itemOn = numitems - 1;
                else
                    itemOn--;
            } while ((items[itemOn].flags & IT_TYPE_MASK) == IT_NONE ||
                     MenuItemDisabled(items[itemOn]));
            S_StartLocalAmbSound(sfx_menu_move);
            return true;

        default:
            break;
    }

    // response to keypress depends on menuitem type
    if (MenuItemDisabled(items[itemOn]))
        return true;

    switch (type)
    {
        case IT_CONTROL:
            if (key == KEY_ENTER)
            {
                S_StartLocalAmbSound(sfx_menu_choose);
                M_ChangeControl(items[itemOn].text, items[itemOn].alphaKey);
                return true;
            }
            else if (key == KEY_BACKSPACE)
            {
                S_StartLocalAmbSound(sfx_menu_adjust);
                // detach any keys associated to the game control
                G_ClearControlKeys(setup_gc, items[itemOn].alphaKey);
                return true;
            }
            break;

        case IT_SUBMENU:
            if (key == KEY_ENTER)
            {
                lastOn = itemOn;
                SetupNextMenu(items[itemOn].GetMenu());
                S_StartLocalAmbSound(sfx_menu_choose);
                return true;
            }
            break;

        case IT_FUNC:
            if (key == KEY_ENTER)
            {
                lastOn = itemOn;
                items[itemOn].GetFunc()(itemOn);
                S_StartLocalAmbSound(sfx_menu_choose);
                return true;
            }
            break;

        case IT_KEYHANDLER:
            items[itemOn].GetFunc()(key);
            return true;

        case IT_CV:
        case IT_CV_BIGSLIDER:
        case IT_CV_SLIDER:
        {
            // If a custom widget (e.g. MapListWidget) owns this item in newui mode,
            // skip the cvar-level key handling — the widget already handled it above.
            if (menu_use_newui && MenuIsSubMenu(this))
            {
                WidgetPanel *wp = s_widget_panels.count(this) ? s_widget_panels[this] : nullptr;
                Widget *fw = wp ? wp->At(itemOn) : nullptr;
                if (fw && fw->HandlesNavKeys())
                    break; // widget handled; don't also mutate the cvar
            }

            char change = 0;
            switch (key)
            {
                case KEY_LEFTARROW:
                    change = -1;
                    break;
                case KEY_RIGHTARROW:
                case KEY_ENTER:
                    change = 1;
                    break;
            }
            if (change != 0)
            {
                S_StartLocalAmbSound(sfx_menu_adjust);
                consvar_t *cv = items[itemOn].GetCV();
                if ((items[itemOn].flags & IT_DROPDOWN) && key == KEY_ENTER)
                {
                    menu_dropdown_open = true;
                    menu_dropdown_item = itemOn;
                    menu_dropdown_index = MenuPossibleValueIndex(cv);
                    S_StartLocalAmbSound(sfx_menu_choose);
                    return true;
                }
                if (cv->flags & CV_FLOAT)
                {
                    char s[20]{};
                    sprintf(s, "%.4f", cv->Get().Float() + change * (1.0f / 16.0f));
                    cv->Set(s);
                }
                else
                    cv->AddValue(change);
                return true;
            }
        }
        break;

        case IT_CV_TEXTBOX:
            if (key == KEY_ENTER)
            {
                textbox.Open(&items[itemOn]);
                return true;
            }
            break;

        default:
            break;
    }

    // finally, rest of menu navigation
    switch (key)
    {
        case KEY_BACKSPACE:
            lastOn = itemOn;
            if (parent)
            {
                GoUp();
                S_StartLocalAmbSound(sfx_menu_close);
            }
            return true;

        default:
            for (int i = itemOn + 1; i < numitems; i++)
                if (items[i].alphaKey == key)
                {
                    itemOn = i;
                    S_StartLocalAmbSound(sfx_menu_move);
                    return true;
                }
            for (int i = 0; i <= itemOn; i++)
                if (items[i].alphaKey == key)
                {
                    itemOn = i;
                    S_StartLocalAmbSound(sfx_menu_move);
                    return true;
                }
            break;
    }

    return true;
}

/// Called after the view has been rendered, but before it has been blitted.
void Menu::Drawer()
{
    spots.clear();
    SaveInfo_Frame(active);

    if (active && modern_on && !modern::Wanted())
        StyleChanged(); // the screen has become too small for them

    if (active && modern_on)
    {
        NowTic = I_GetTics();
        modern::Draw();
        if (con.IsOpen())
            con.Drawer();
    }
    else if (active)
    {
        NowTic = I_GetTics();

        // added:18-02-98:
        //  center the scaled graphics for the menu,
        //   set it 0 again before return!!!
        vid.RefreshUIScale();
        vid.scaledofs = vid.centerofs;
        V_BeginUIScale(vid.menux, vid.menuy, vid.menu_ofsx, vid.menu_ofsy);

        // now that's more readable with a faded background (yeah like Quake...)
        V_DrawFadeScreen();

        if (currentMenu->drawroutine)
            (currentMenu->*(currentMenu->drawroutine))(); // call current menu Draw routine
        else
            currentMenu->DrawMenu();

        if (currentMenu == &ReadDef1 || currentMenu == &ReadDef2)
            spots.push_back({Spot::KEY, 0, 0, BASEVIDWIDTH, BASEVIDHEIGHT, KEY_ENTER}); // turn the page
        if (pointer_used)
        {
            // a finger has no Escape key
            MenuText()->DrawString(4, 4, "< BACK", V_WHITEMAP | V_SCALE);
            spots.push_back({Spot::KEY, -60, -20, 60 + 4 + MenuText()->StringWidth("< BACK") + 6, 20 + 20, KEY_ESCAPE});
        }

        // added:18-02-98: it should always be 0 for non-menu scaled graphics.
        V_EndUIScale();
        vid.scaledofs = 0;

        if (con.IsOpen())
            con.Drawer(); // only overlay the console panel when it is actually visible
    }
    else
    {
        if (modern::Attract() && modern::Wanted() && !con.IsOpen() && !mbox.Active())
            modern::DrawAttract();

        con.Drawer(); // no menu open — draw console (or HUD notify lines)

        // draw pause pic
        if (game.paused)
            paused_tex->Draw(game.mode < gm_heretic ? (BASEVIDWIDTH - paused_tex->worldwidth) / 2
                                                    : BASEVIDWIDTH / 2,
                             4, // top of the screen, as in Legacy 1.x
                             V_SCALE);
    }

    if (mbox.Active())
        mbox.Draw();
}

void Menu::Open()
{
    // intro might call this repeatedly
    if (active)
        return;

    // The menu is opened from Menu::Responder, which runs before game.Responder: an attract
    // demo must end here, or it would keep playing (and block New Game) under the menu.
    // StopDemo() leaves the intro loop to draw the title behind the menu (1x
    // M_StartControlPanel -> G_StopDemo).  CheckDemoStatus() would I_Quit() a -playdemo run.
    // The modern menu has the demo go on beside it.
    const bool demo_goes_on = modern::Wanted() && modern::Attract();
    if (demoplayback && !timingdemo && !singledemo && !demo_goes_on)
        game.StopDemo();

    active = true;
    I_UngrabMouse();

    // pause the game if possible
    if (!game.netgame && game.state != GameInfo::GS_DEMOPLAYBACK && !demo_goes_on)
        game.paused = true;

    currentMenu = &MainMenuDef;
    itemOn = currentMenu->lastOn;
    classic_root = NULL;
    modern_on = modern::Wanted();
    if (modern_on)
        modern::Reset();

    con.Toggle(true); // dirty hack : move away console

    // episodes
    if (game.episodes.empty())
        game.Read_MAPINFO();

    int n = min(game.episodes.size(), MAX_EPISODES);
    EpiDef.numitems = n;
    for (int i = 0; i < n; i++)
    {
        Episode_MI[i].pic = game.episodes[i]->namepic.empty()
                                ? NULL
                                : game.episodes[i]->namepic.c_str(); // FIXME dangerous?
        Episode_MI[i].text = game.episodes[i]->name.c_str();         // this too?
        Episode_MI[i].SetFunc(M_Episode);
        Episode_MI[i].alphaKey = Episode_MI[i].text[0];
        Episode_MI[i].flags = game.episodes[i]->active ? IT_ACT : (IT_SPACE | IT_DISABLED);
    }
}

void Menu::Close(bool callexitmenufunc)
{
    if (!active)
        return;

    menu_dropdown_open = false;

    if (currentMenu->quitroutine && callexitmenufunc)
    {
        if (!currentMenu->quitroutine())
            return; // we can't quit this menu (also used to set parameter from the menu)
    }

    I_GrabMouse();
    active = false;
    modern_on = false;
    classic_root = NULL;
    // unpause the game if necessary
    if (!game.netgame)
        game.paused = false;

    hud.RefreshStatusbar();
    game.refresh_viewborder = true;
}

/// Pages of the classic menus that the modern ones have their own of.
static modern::Page ModernPage(const Menu *m, int &tab)
{
    tab = -1;
    if (m == &MainMenuDef || m == &SinglePlayerDef)
        return modern::HOME;
    if (m == &EpiDef)
        return modern::EPISODE;
    if (m == &ClassDef)
        return modern::CLASS;
    if (m == &SkillDef)
        return modern::SKILL;
    if (m == &LoadDef)
        return modern::LOAD;
    if (m == &SaveDef)
        return modern::SAVE;
    if (m == &MultiPlayerDef)
        return modern::MULTI;
    if (m == &OptionsDef)
        return modern::OPTIONS;
    if (m == &SoundDef)
    {
        tab = modern::TAB_SOUND;
        return modern::OPTIONS;
    }
    return modern::NONE;
}

bool Menu::ModernShowing()
{
    return active && modern_on;
}

void Menu::OpenClassic(Menu *m)
{
    classic_root = m;
    SetupNextMenu(m);
}

void Menu::GoUp()
{
    // the key bindings belong to the player pages, which were not opened if they were not the root
    const bool foreign = classic_root && classic_root != &SetupPlayerDef && parent == &SetupPlayerDef;
    if ((this == classic_root || foreign) && modern::Wanted())
    {
        classic_root = NULL;
        currentMenu = &MainMenuDef;
        modern_on = true; // where we left
        return;
    }
    SetupNextMenu(parent);
}

void Menu::StyleChanged()
{
    if (!active)
        return;
    if (modern_on == modern::Wanted())
        return;
    if (modern_on)
    {
        // no demo can go on behind the classic menus
        if (demoplayback && !timingdemo && !singledemo)
            game.StopDemo();
        if (!game.netgame)
            game.paused = true;
        modern_on = false;
        classic_root = NULL;
        currentMenu = &OptionsDef;
        itemOn = MI_options_style;
        return;
    }
    if (currentMenu == &OptionsDef)
    {
        OptionsDef.lastOn = itemOn;
        classic_root = NULL;
        SetupNextMenu(&OptionsDef);
        modern::Go(modern::OPTIONS, modern::TAB_MENUS);
    }
}

void Menu::SetupNextMenu(Menu *m)
{
    menu_dropdown_open = false;
    if (m != classic_root && modern::Wanted())
    {
        int tab = 0;
        const modern::Page p = ModernPage(m, tab);
        if (p != modern::NONE)
        {
            classic_root = NULL;
            currentMenu = &MainMenuDef;
            modern_on = true;
            modern::Go(p, tab);
            return;
        }
    }
    modern_on = false;
    currentMenu = m;
    itemOn = currentMenu->lastOn;

    int n = currentMenu->numitems;
    // in case of...
    if (itemOn >= n)
        itemOn = n - 1;

    if (!MenuItemDisabled(currentMenu->items[itemOn]))
        return;

    // the current item can be disabled,
    // this code finds an enabled item
    int startitem = itemOn;
    do
    {
        itemOn = (itemOn + 1) % n;
    } while (MenuItemDisabled(currentMenu->items[itemOn]) && itemOn != startitem);
}

void Menu::Startup()
{
    for (int i = 0; i < MAXSKINCOLORS; i++)
    {
        Color_cons_t[i].value = i;
        Color_cons_t[i].strvalue = GetSkinColor(i).name;
    }
    if (devparm)
        CONS_Printf("Starting up the menu system.\n");

    modern::Register();

    // "menu only"-consvars
    cv_menu_skill.Reg();
    cv_menu_startmap.Reg();
    cv_menu_serversearch.Reg();
    cv_menu_joinaddress.Reg();

    cv_menu_playername.Reg();
    cv_menu_playercolor.Reg();
    cv_menu_autoaim.Reg();
    cv_menu_owswitch.Reg();
    cv_menu_weaponpref.Reg();
    cv_menu_showmessages.Reg();
    cv_menu_autorun.Reg();
    cv_menu_crosshair.Reg();

    active = false;
    AnimCount = 10;
    which_pointer = 0;

    Menu::Init();
}

void Menu::SetNewUI(bool enabled)
{
    menu_use_newui = enabled;
}

bool Menu::UsingNewUI()
{
    return menu_use_newui;
}

void Menu::SetMenuBackend(IMenuBackend *backend)
{
    s_menuBackend = backend;
}

void Menu::SetFontForTesting(font_t *f)
{
    // No-op when passed nullptr: preserves whatever font is currently set.
    // This allows DrawMenuWithBackend to call SetFontForTesting(nullptr) without
    // overriding a font value that a specific test has set.
    if (f)
        font = f;
}

void Menu::SetNewUIForTesting(bool enabled)
{
    menu_use_newui = enabled;
}

void Menu::SetAnimCountForTesting(short ac)
{
    AnimCount = ac;
}

void Menu::DrawMenuForTesting()
{
    // Override state so DrawMenu() exercises the classic path without crashing.
    // Note: font is intentionally NOT set to null here — DrawTitle() is already a
    // no-op when title/titlepic are null (the test passes both as nullptr), and
    // IT_PATCH items with text need font != nullptr to reach DrawMenuFontString.
    menu_use_newui = false;
    AnimCount = 0;  // ensures cursor blink is off (AnimCount < 4)
    DrawMenu();
}

// resets the menu system according to current game.mode
// changes menu font, structure etc.
void Menu::Init()
{
    menus_ready = true;
    int i;
    // which pawn types can be played?
    int minpawn, maxpawn;
    switch (game.mode)
    {
        case gm_hexen:
            minpawn = 37;
            maxpawn = 40;
            break;
        case gm_heretic:
            minpawn = 19;
            maxpawn = 36;
            break;
        case gm_doom2:
            minpawn = 0;
            maxpawn = 18;
            break;
        default:
            minpawn = 0;
            maxpawn = 10;
    }

    for (i = 0; i < R_NumSkins() && i < 63; i++)
    {
        skin_menu_cons_t[i].value = i;
        skin_menu_cons_t[i].strvalue = R_SkinName(i);
    }
    skin_menu_cons_t[i].value = 0;
    skin_menu_cons_t[i].strvalue = NULL;

    allowed_pawntypes.clear();
    for (i = minpawn; i <= maxpawn; i++)
        allowed_pawntypes.push_back(i);

    currentMenu = &MainMenuDef;
    itemOn = currentMenu->lastOn;

    // Choose font based on resolution to improve text quality in higher resolutions
    if (game.mode >= gm_heretic && big_font)
        font = big_font; // FONTB, the Raven menu font
    else if (BASEVIDWIDTH >= 1280 || BASEVIDHEIGHT >= 720)
        font = big_font;
    else
        font = hud_font;

    // Use the production backend for classic menu rendering.
    s_menuBackend = &s_productionBackend;

    // Register MapListWidget as the widget for cv_menu_startmap, replacing the
    // cvar-with-handler HACK with a proper scrollable map list.
    s_cvar_widget_factories[&cv_menu_startmap] = []() { return new MapListWidget(); };
    // Invalidate any cached panel for Serverdef so the factory is used.
    s_widget_panels.erase(&Serverdef);

    // Here we could catch other version dependencies,
    //  like HELP1/2, and four episodes.

    if (!game.inventory)
    {
        // remove the inventory keys from the menu !
        for (i = 0; i < ControlDef2.numitems; i++)
            if (Control2_MI[i].alphaKey == gc_invprev || Control2_MI[i].alphaKey == gc_invnext ||
                Control2_MI[i].alphaKey == gc_invuse)
                Control2_MI[i].flags = IT_OFF;
    }
    else
    {
        for (i = 0; i < ControlDef2.numitems; i++)
            if (Control2_MI[i].alphaKey == gc_invprev || Control2_MI[i].alphaKey == gc_invnext ||
                Control2_MI[i].alphaKey == gc_invuse)
                Control2_MI[i].flags = IT_CONTROLSTR;
    }

    if (game.mode < gm_heretic)
    {
        // remove the fly down key from the menu !
        for (i = 0; i < ControlDef2.numitems; i++)
            if (Control2_MI[i].alphaKey == gc_flydown)
                Control2_MI[i].flags = IT_OFF;
    }
    else
    {
        for (i = 0; i < ControlDef2.numitems; i++)
            if (Control2_MI[i].alphaKey == gc_flydown)
                Control2_MI[i].flags = IT_CONTROLSTR;
    }

    switch (game.mode)
    {
        case gm_doom1:
        case gm_doom2:
            pointer[0] = materials.Get("M_SKULL1");
            pointer[1] = materials.Get("M_SKULL2");
            MainMenuDef.drawroutine = &Menu::DrawMenu;
            SkillDef.items = Skill_MI;
            break;

        case gm_heretic:
            MainMenuDef.title = NULL; // show the M_HTIC logo, not the text title
            MainMenuDef.titlepic = "M_HTIC";
            MainMenuDef.drawroutine = &Menu::HereticMainMenuDrawer;
            SkullBaseLump = fc.GetNumForName("M_SKL00");
            pointer[0] = materials.Get("M_SLCTR1");
            pointer[1] = materials.Get("M_SLCTR2");
            SkillDef.items = HereticSkill_MI;
            break;

        case gm_hexen:
            MainMenuDef.title = NULL; // show the M_HTIC logo, not the text title
            MainMenuDef.titlepic = "M_HTIC";
            MainMenuDef.drawroutine = &Menu::HexenMainMenuDrawer;
            SkullBaseLump = fc.GetNumForName("FBULA0");
            pointer[0] = materials.Get("M_SLCTR1");
            pointer[1] = materials.Get("M_SLCTR2");
            break;

        default: // use legacy.wad menu graphics
            // TODO
            break;
    }

    paused_tex = materials.Get(game.mode < gm_heretic ? "M_PAUSE" : "PAUSED");
}

//======================================================================
// Quality Settings submenu
//======================================================================

static menuitem_t QualitySettings_MI[] = {
    menuitem_t(IT_CVAR_DROPDOWN, NULL, "Quality Preset",     &cv_glquality,         0),
    menuitem_t(IT_CVAR_DROPDOWN, NULL, "Anti-Aliasing (MSAA)", &cv_msaa,            10),
    menuitem_t(IT_NONE | IT_CSTRING | IT_DISABLED | IT_GRAY | IT_DY, NULL,
               "(MSAA change requires restart)", 2),
    menuitem_t(IT_CVAR_DROPDOWN, NULL, "Texture Filter",     &cv_grfiltermode,      20),
    menuitem_t(IT_CV_SLIDER | IT_STRING, NULL, "Anisotropic Filter", &cv_granisotropy, 30),
    menuitem_t(IT_CVAR, NULL, "Dynamic Lighting",   &cv_grdynamiclighting, 40),
    menuitem_t(IT_CVAR, NULL, "Shadows",            &cv_grshadows,         50),
    menuitem_t(IT_CVAR, NULL, "Coronas",            &cv_grcoronas,         60),
    menuitem_t(IT_CVAR, NULL, "Field of View",      &cv_fov,               70),
};

Menu QualitySettingsDef("M_OPTTTL", "OPTIONS", &VideoOptionsDef, ITEMS(QualitySettings_MI), 60, 40);

//======================================================================
// OpenGL specific options
//======================================================================

extern Menu OGL_LightingDef, OGL_FogDef, OGL_ColorDef, OGL_DevDef, OGL_NormalMapDef;

static menuitem_t OpenGLOptions_MI[] = {
    // menuitem_t(IT_CVAR, NULL, "Mouse look"          , &cv_grcrappymlook     ,  0),
    menuitem_t(IT_CVAR, NULL, "Field of view", &cv_fov, 10),
    menuitem_t(IT_CVAR_DROPDOWN, NULL, "Quality", &cv_scr_depth, 20),
    menuitem_t(IT_CVAR_DROPDOWN, NULL, "Texture Filter", &cv_grfiltermode, 30),
    menuitem_t(IT_CV_SLIDER | IT_STRING, NULL, "Anisotropy", &cv_granisotropy, 40),

    menuitem_t(IT_LINK, NULL, "Lighting...", &OGL_LightingDef, 60),
    menuitem_t(IT_LINK, NULL, "Fog...", &OGL_FogDef, 70),
    menuitem_t(IT_LINK, NULL, "Gamma...", &OGL_ColorDef, 80),
    menuitem_t(IT_LINK, NULL, "Normal maps...", &OGL_NormalMapDef, 90),
    menuitem_t(IT_LINK, NULL, "Post-Processing...", &OGL_PostFXDef, 100),
    menuitem_t(IT_LINK, NULL, "Deferred Rendering...", &OGL_DeferredDef, 110),
    // menuitem_t(IT_LINK, NULL, "Development..."    , &OGL_DevDef        , 120),
};

static menuitem_t OGL_Lighting_MI[] = {
    menuitem_t(IT_CVAR, NULL, "Coronas", &cv_grcoronas, 0),
    menuitem_t(IT_CVAR, NULL, "Corona size", &cv_grcoronasize, 10),
    menuitem_t(IT_CVAR, NULL, "Dynamic lighting", &cv_grdynamiclighting, 20),
    // menuitem_t(IT_CVAR, NULL, "Static lighting"         , &cv_grstaticlighting  , 30),
    // menuitem_t(IT_CVAR, NULL, "Monsters' balls lighting", &cv_grmblighting      , 40),
};

static menuitem_t OGL_Fog_MI[] = {
    menuitem_t(IT_CVAR, NULL, "Fog", &cv_grfog, 0),
    menuitem_t(IT_TEXTBOX, NULL, "Fog color", &cv_grfogcolor, 10),
    menuitem_t(IT_CVAR, NULL, "Fog density", &cv_grfogdensity, 20),
};

static menuitem_t OGL_NormalMap_MI[] = {
    menuitem_t(IT_CVAR | IT_CV_SLIDER, NULL, "Normal map strength", &cv_grnormalmapstrength, 0),
};

static menuitem_t OGL_Color_MI[] = {
    // menuitem_t(IT_STRING | NOTHING, "Gamma correction", NULL                   ,  0),
    menuitem_t(IT_CVAR | IT_CV_SLIDER, NULL, "red", &cv_grgammared, 10),
    menuitem_t(IT_CVAR | IT_CV_SLIDER, NULL, "green", &cv_grgammagreen, 20),
    menuitem_t(IT_CVAR | IT_CV_SLIDER, NULL, "blue", &cv_grgammablue, 30),
    // menuitem_t(IT_CVAR | IT_CV_SLIDER, "Constrast", &cv_grcontrast , 50),
};

static menuitem_t OGL_Dev_MI[] = {
    // menuitem_t(IT_CVAR, "Polygon smooth"  , &cv_grpolygonsmooth ,  0),
    // menuitem_t(IT_CVAR, NULL, "MD2 models"      , &cv_grmd2              , 10),
    // menuitem_t(IT_CVAR, NULL, "Translucent walls", &cv_grtranswall       , 20),
};

// Post-processing sub-menu (newui: MENUDEF panel overrides with enabled_if graying;
// legacy: simple IT_CVAR list shown without graying).
// Widget indices must match MENUDEF "OGL_PostFX" panel 1:1 (IT_HEADER → LabelWidget,
// IT_NONE/IT_SPACE → SpaceWidget, IT_CVAR → OptionWidget / SliderWidget).
static menuitem_t OGL_PostFX_MI[] = {
    menuitem_t(IT_HEADER, NULL, "ANTI-ALIASING"),
    menuitem_t(IT_CVAR, NULL, "FXAA", &cv_grfxaa, 0),
    menuitem_t(0, NULL, NULL),                                               // Separator
    menuitem_t(IT_HEADER, NULL, "BLOOM"),
    menuitem_t(IT_CVAR, NULL, "Bloom", &cv_grbloom, 0),
    menuitem_t(IT_CVAR, NULL, "Bloom threshold", &cv_grbloomthreshold, 0),
    menuitem_t(IT_CVAR, NULL, "Bloom strength", &cv_grbloomstrength, 0),
    menuitem_t(0, NULL, NULL),                                               // Separator
    menuitem_t(IT_HEADER, NULL, "AMBIENT OCCLUSION"),
    menuitem_t(IT_CVAR, NULL, "SSAO", &cv_grssao, 0),
    menuitem_t(IT_CVAR, NULL, "SSAO strength", &cv_grssaostrength, 0),
    menuitem_t(0, NULL, NULL),                                               // Separator
    menuitem_t(IT_HEADER, NULL, "VOLUMETRIC FOG"),
    menuitem_t(IT_CVAR, NULL, "Volumetric fog", &cv_grvolfog, 0),
    menuitem_t(0, NULL, NULL),                                               // Separator
    menuitem_t(IT_HEADER, NULL, "GOD RAYS"),
    menuitem_t(IT_CVAR, NULL, "God rays", &cv_grgodrays, 0),
    menuitem_t(IT_CVAR, NULL, "God rays strength", &cv_grgodraysstrength, 0),
    menuitem_t(IT_CVAR | IT_CV_SLIDER, NULL, "Sun azimuth (0-359)", &cv_grsunazimuth, 0),
    menuitem_t(IT_CVAR | IT_CV_SLIDER, NULL, "Sun altitude (0-89)", &cv_grsunaltitude, 0),
};

// Deferred rendering sub-menu.
// Widget indices must match MENUDEF "OGL_Deferred" panel 1:1.
static menuitem_t OGL_Deferred_MI[] = {
    menuitem_t(IT_HEADER, NULL, "DEFERRED RENDERING"),
    menuitem_t(IT_CVAR, NULL, "Deferred rendering", &cv_grdeferred, 0),
    menuitem_t(IT_CVAR | IT_CV_SLIDER, NULL, "Cube shadow maps", &cv_grcubeshadows, 0),
    menuitem_t(0, NULL, NULL),                                               // Separator
    menuitem_t(IT_HEADER, NULL, "SCREEN-SPACE REFLECTIONS"),
    menuitem_t(IT_CVAR, NULL, "Screen-space reflections", &cv_grssr, 0),
    menuitem_t(IT_CVAR | IT_CV_SLIDER, NULL, "SSR strength (0-100)", &cv_grssrstrength, 0),
    menuitem_t(0, NULL, NULL),                                               // Separator
    menuitem_t(IT_HEADER, NULL, "SPECULAR LIGHTING"),
    menuitem_t(IT_CVAR, NULL, "Specular strength", &cv_grspecular, 0),
    menuitem_t(IT_CVAR | IT_CV_SLIDER, NULL, "Specular sharpness", &cv_grspecularexp, 0),
};

Menu OpenGLOptionDef("M_OPTTTL", "OPENGL OPTIONS", &VideoOptionsDef, ITEMS(OpenGLOptions_MI), 60, 40);
Menu OGL_LightingDef("M_OPTTTL", "OPTIONS", &OpenGLOptionDef, ITEMS(OGL_Lighting_MI), 60, 40);
Menu OGL_FogDef("M_OPTTTL", "OPTIONS", &OpenGLOptionDef, ITEMS(OGL_Fog_MI), 60, 40);
Menu OGL_ColorDef("M_OPTTTL", "OPTIONS", &OpenGLOptionDef, ITEMS(OGL_Color_MI), 60, 40);
Menu OGL_DevDef("M_OPTTTL", "OPTIONS", &OpenGLOptionDef, ITEMS(OGL_Dev_MI), 60, 40);
Menu OGL_NormalMapDef("M_OPTTTL", "OPTIONS", &OpenGLOptionDef, ITEMS(OGL_NormalMap_MI), 60, 40);
Menu OGL_PostFXDef("M_OPTTTL", "OGL_PostFX", &OpenGLOptionDef, ITEMS(OGL_PostFX_MI), 60, 40);
Menu OGL_DeferredDef("M_OPTTTL", "OGL_Deferred", &OpenGLOptionDef, ITEMS(OGL_Deferred_MI), 60, 40);

//===========================================================================
//  menuitem_t validating constructors (out-of-line, access I_Error)
//===========================================================================

menuitem_t::menuitem_t(short f, const char *p, const char *t, byte a)
    : flags(f), pic(p), text(t), alphaKey(a), submenu(NULL)
{
}

menuitem_t::menuitem_t(short f, const char *p, const char *t, Menu *sm, byte a)
    : flags(f), pic(p), text(t), alphaKey(a), submenu(sm)
{
    if ((flags & IT_UNION_MASK) != IT_SUBMENU || !submenu)
        I_Error("Bad submenu: %s!\n", text);
}

// cppcheck-suppress nullPointerRedundantCheck -- func is a function pointer; !func guards against null callback
menuitem_t::menuitem_t(short f, const char *p, const char *t, menufunc_t r, byte a)
    : flags(f), pic(p), text(t), alphaKey(a), func(r)
{
    int x = (flags & IT_UNION_MASK);
    if ((x != IT_FUNC && x != IT_NONE) || !func)
        I_Error("Bad menufunc: %s!\n", text);
}

menuitem_t::menuitem_t(short f, const char *p, const char *t, consvar_t *cv, byte a)
    : flags(f), pic(p), text(t), alphaKey(a), cvar(cv)
{
    if ((flags & IT_UNION_MASK) != IT_CV || !cvar)
        I_Error("Bad menu cvar: %s!\n", text);
}

/*
void Menu::DrawOpenGLMenu()
{
  DrawMenu(); // use generic drawer for cursor, items and title
  hud_font->DrawString(BASEVIDWIDTH-x-hud_font->StringWidth(cv_scr_depth.str),
    y+currentMenu->items[2].alphaKey, cv_scr_depth.str, V_WHITEMAP | V_SCALE);
}

void Menu::OGL_DrawColor()
{
  DrawMenu(); // use generic drawer for cursor, items and title
  hud_font->DrawString(x, y+currentMenu->items[0].alphaKey-10, "Gamma correction", V_WHITEMAP |
V_SCALE);
}
*/

//======================================================================
//  For the modern menus (modern.h)
//======================================================================

void M_Ask(const char *question, menufunc_t answer)
{
    mbox.Set(question, answer, MsgBox::YESNO);
}

void M_Say(const char *str)
{
    mbox.Set(str, NULL, MsgBox::NOTHING);
}

const char *M_SkillText(int skill)
{
    if (game.mode == gm_hexen)
    {
        // before a class is chosen: everybody has their own
        static const char *const hexen[] = {"Very easy", "Easy", "Normal", "Hard", "Nightmare"};
        if (std::string(Skill_MI[0].text) == "I'm too young to die.")
            return hexen[skill];
    }
    return (game.mode == gm_heretic ? HereticSkill_MI : Skill_MI)[skill].text;
}

void M_ClassicPage(ClassicPage p, int player)
{
    switch (p)
    {
        case CP_KEYS:
            setup_gc = gamecontrol[player];
            Menu::OpenClassic(&ControlDef);
            break;
        case CP_OPTIONS: Menu::OpenClassic(&OptionsDef); break;
        case CP_SERVER: Menu::OpenClassic(&ServerOptionsDef); break;
        case CP_BOTS: Menu::OpenClassic(&BotOptionDef); break;
        case CP_NETWORK:
        case CP_RULES:
            if (!game.server)
            {
                M_Say("You are not the server\nYou can't change the options\n");
                break;
            }
            Menu::OpenClassic(p == CP_RULES ? &AdvOption1Def : &NetOptionDef);
            break;
        case CP_VIDEO: Menu::OpenClassic(&VideoOptionsDef); break;
        case CP_VIDMODE: Menu::OpenClassic(&VidModeDef); break;
        case CP_OPENGL:
            if (rendermode == render_soft)
                M_Say("These are for the OpenGL renderer.\nThe game runs in software mode now.");
            else
                Menu::OpenClassic(&OpenGLOptionDef);
            break;
        case CP_LOCALPLAY: Menu::OpenClassic(&LocalPlayDef); break;
        case CP_HOST: Menu::OpenClassic(&HostGameDef); break;
        case CP_JOIN:
            Menu::OpenClassic(&Connectdef);
            M_Refresh(0);
            break;
        case CP_PLAYER:
            cv_menu_setupplayer.Set(player);
            current_setup = player;
            Menu::OpenClassic(&SetupPlayerDef);
            break;
        case CP_HELP: Menu::OpenClassic(&ReadDef1); break;
    }
}

// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief The modern menus, see modern.h.
///
/// A page is a list of Items, made anew whenever it is needed, so they always say how things stand.
/// Drawing a page notes where everything is ("spots") for the mouse.

#include "modern.h"
#include "modern_draw.h"

#include <algorithm>
#include <ctype.h>
#include <functional>
#include <map>
#include <memory>
#include <stdlib.h>
#include <string.h>
#include <vector>

#include "doomdef.h"
#include "chat.h"
#include "chex.h"
#include "command.h"
#include "console.h"
#include "cvars.h"
#include "g_decorate.h"
#include "g_game.h"
#include "hardware/ogl_speed.h"
#include "g_input.h"
#include "g_level.h"
#include "g_map.h"
#include "g_mapinfo.h"
#include "g_pawn.h"
#include "g_player.h"
#include "ctf.h"
#include "dom.h"
#include "assault.h"
#include "d_event.h"
#include "i_pad.h"
#include "i_touch.h"
#ifdef __ANDROID__
#include "i_android.h"
#endif
#include "i_system.h"
#include "i_video.h"
#include "hardware/oglrenderer.hpp"
#include "info.h"
#include "interp.h"
#include "keys.h"
#include "m_argv.h"
#include "m_menu.h"
#include "m_misc.h"
#include "n_interface.h"
#include "n_netwait.h"
#include "padbind.h"
#include "padextras.h"
#include "r_data.h"
#include "r_sprite.h"
#include "game_list.h"
#include "b_bot.h"
#include "save_info.h"
#include "scenery.h"
#include "splitlayout.h"
#include "screen.h"
#include "sounds.h"
#include "v_canvas.h"
#include "v_video.h"
#include "w_wad.h"

extern char orig_sprnames[NUMSPRITES][5];

extern consvar_t cv_fpslimit;

using canvas::Rgb;

namespace modern
{

//===========================================================================
//  Settings of the menus themselves
//===========================================================================

static void Style_OnChange();
static CV_PossibleValue_t style_cons_t[] = {{0, "Modern"}, {1, "Classic"}, {0, NULL}};
static CV_PossibleValue_t behind_cons_t[] = {{0, "Title and demos"}, {1, "Title only"}, {0, NULL}};
static CV_PossibleValue_t names_cons_t[] = {{0, "Automatic"}, {1, "Controller"}, {2, "Keyboard"}, {3, "Touchscreen"}, {0, NULL}};

} // namespace modern

consvar_t cv_menustyle = {"menustyle", "Modern", CV_SAVE | CV_CALL | CV_NOINIT, modern::style_cons_t,
                          modern::Style_OnChange};
static consvar_t cv_menubehind = {"menubehind", "0", CV_SAVE, modern::behind_cons_t};
static consvar_t cv_menubuttons = {"menubuttons", "0", CV_SAVE, modern::names_cons_t};

namespace modern
{

void Register()
{
    cv_menustyle.Reg();
    cv_menubehind.Reg();
    cv_menubuttons.Reg();
    chat::Register();
}

bool Wanted()
{
    return cv_menustyle.value == 0 && canvas::Available();
}

static void Style_OnChange()
{
    Menu::StyleChanged();
}

//===========================================================================
//  The look of each game
//===========================================================================

const Theme &Look()
{
    static const Theme doom = {{192, 28, 12}, {93, 17, 7}, {255, 106, 69}, {74, 8, 3}, {255, 74, 44}, {240, 52, 29},
                               {255, 208, 90}, {16, 3, 1}, {24, 13, 9}, {100, 94, 88}, "Your marine"};
    static const Theme heretic = {{47, 116, 32}, {33, 58, 21}, {166, 224, 96}, {14, 42, 8}, {240, 189, 72},
                                  {224, 172, 64}, {255, 224, 138}, {10, 12, 4}, {24, 22, 10}, {96, 82, 56},
                                  "Your heretic"};
    static const Theme hexen = {{39, 86, 124}, {26, 48, 64}, {143, 198, 238}, {8, 27, 41}, {219, 164, 104},
                                {207, 152, 96}, {243, 217, 162}, {3, 8, 16}, {10, 17, 26}, {68, 80, 95}, "Your hero"};
    static const Theme chex = {{23, 99, 198}, {20, 60, 120}, {143, 208, 255}, {6, 36, 78}, {255, 214, 46},
                               {255, 214, 46}, {156, 245, 106}, {4, 18, 52}, {8, 26, 62}, {95, 112, 140},
                               "Your warrior"};
    if (game.mode == gm_heretic)
        return heretic;
    if (game.mode == gm_hexen)
        return hexen;
    return D_IsChexQuest() ? chex : doom;
}


//===========================================================================
//  Where we are
//===========================================================================

struct Place
{
    Page page;
    int row, tab;
};

static std::vector<Place> path;

static Place &Top()
{
    if (path.empty())
        path.push_back(Place{HOME, 0, 0});
    return path.back();
}

static bool InGame()
{
    return game.Playing();
}

static bool settings_changed = false;
static bool spelling = false;     ///< something is being typed in the current row

static void StopSpelling()
{
    if (spelling)
        I_StopTyping();
    spelling = false;
}
static std::string spelled;
static size_t spell_max = 15;
static std::function<void(const std::string &)> spell_done;

/// The current row is typed.  \p y: where it is, for the keyboard of Steam
static void StartSpelling(const std::string &now, size_t most, float y, std::function<void(const std::string &)> done)
{
    spelling = true;
    spelled = now;
    spell_max = most;
    spell_done = done;
    I_StartTyping(0, int(y * BASEVIDHEIGHT / canvas::Height()), BASEVIDWIDTH, 62 * BASEVIDHEIGHT / canvas::Height());
}
static std::vector<SaveInfo> saves; ///< as they were when the page was opened

static void ReadSaves()
{
    saves.clear();
    for (int i = 0; i < SAVE_SLOTS; i++)
        saves.push_back(ReadSaveInfo(i));
}

static int Newest()
{
    int best = -1;
    for (size_t i = 0; i < saves.size(); i++)
        if (saves[i].used && (!saves[i].details || saves[i].mode == game.mode) &&
            (best < 0 || saves[i].when > saves[best].when))
            best = int(i);
    return best;
}

bool Attract()
{
    return demoplayback ? !timingdemo && !singledemo : game.state == GameInfo::GS_INTRO;
}

bool OnTitle()
{
    return !path.empty() && path.back().page == HOME && Attract() && cv_menubehind.value == 0;
}

bool ShowsPicture()
{
    return !path.empty() && path.back().page == HOME && Attract();
}

/// Ends a demo that plays beside the menu: it has the game's settings changed to its own.  The
/// loop starts over from the title.
static void StillTitle()
{
    if (demoplayback && !timingdemo && !singledemo)
        game.StopDemo();
    if (game.state == GameInfo::GS_INTRO && game.demosequence > 0)
        game.StartIntro();
}

void Reset()
{
    path.clear();
    Top();
    StopSpelling();
    ReadSaves();
    if (cv_menubehind.value)
        StillTitle();
    // the first time, when there is a choice
    static bool asked = false;
    if (!asked && Attract() && !M_CheckParm("-iwad") && GameList_Chosen().empty())
    {
        int games = 0;
        for (const GameFile &g : GameList_Find())
            games += g.runs;
        if (games > 1)
            Go(GAMES);
    }
    asked = true;
}

static void SaveSettings()
{
    if (settings_changed)
        M_SaveConfig(NULL);
    settings_changed = false;
}

void Go(Page p, int tab)
{
    StopSpelling();
    if (p == HOME)
    {
        SaveSettings();
        const int row = path.empty() ? 0 : path[0].row;
        path.clear();
        Top().row = row;
        ReadSaves();
        return;
    }
    StillTitle();
    Top();
    if (p == LOAD || p == SAVE)
        ReadSaves();
    for (size_t i = 0; i < path.size(); i++)
        if (path[i].page == p)
        {
            path.resize(i + 1);
            if (tab >= 0 && path[i].tab != tab)
            {
                path[i].tab = tab;
                path[i].row = 0;
            }
            return;
        }
    // the usual skill to begin with
    path.push_back(Place{p, p == SKILL ? 2 : 0, max(0, tab)});
}

//===========================================================================
//  Rows
//===========================================================================

struct Item
{
    std::string name;
    std::string help;
    std::string console;            ///< the console's name for it
    std::string standard;           ///< its default
    std::function<void()> go;       ///< A
    std::function<void(int)> step;  ///< left and right
    std::function<void()> reset;    ///< X
    std::string value;
    float part = -1; ///< 0 ... 1: a bar
    int swatch = -1; ///< a player colour
    bool off = false;
    const char *verb = NULL; ///< what A does, where it is not the usual

    Item(const std::string &n = "", const std::string &h = "") : name(n), help(h) {}
};

static Item Link(const char *name, const char *help, std::function<void()> go)
{
    Item i(name, help);
    i.go = go;
    return i;
}

static Item Classic(const char *name, const char *help, ClassicPage p, int player = 0)
{
    return Link(name, help, [p, player] {
        StillTitle();
        SaveSettings();
        M_ClassicPage(p, player);
    });
}

/// The name a value has in a list, or the value itself.
static std::string ValueName(const CV_PossibleValue_t *list, const char *value)
{
    if (list)
        for (; list->strvalue; list++)
            if (!strcasecmp(value, list->strvalue) || (isdigit(value[0]) && atoi(value) == list->value))
                if (strcasecmp(list->strvalue, "MIN") && strcasecmp(list->strvalue, "MAX"))
                    return list->strvalue;
    return value;
}

/// A row that is typed.  \p row: which one it is
static Item Typed(const char *name, const char *help, const std::string &now, size_t most, int row,
                  std::function<void(const std::string &)> done)
{
    Item i(name, help);
    i.value = spelling && Top().row == row ? spelled + "_" : now;
    i.verb = "Type";
    i.go = [=] { StartSpelling(now, most, 176 + row * 62, done); };
    return i;
}

static bool HasRange(const consvar_t &cv)
{
    return cv.PossibleValue && cv.PossibleValue[0].strvalue && !strcasecmp(cv.PossibleValue[0].strvalue, "MIN");
}

/// A row for a console variable.  \p by: how far one step goes, where it is a number.
static Item Var(const char *name, consvar_t &cv, const char *help, int by = 1, const char *unit = "")
{
    Item i(name, help);
    consvar_t *v = &cv;
    i.console = cv.name;
    i.standard = ValueName(cv.PossibleValue, cv.defaultvalue) + unit;
    i.reset = [v] { v->Set(v->defaultvalue); };
    i.value = std::string(cv.str) + unit;
    if (HasRange(cv))
    {
        const int lo = cv.PossibleValue[0].value;
        int hi = lo + 1;
        for (const CV_PossibleValue_t *p = cv.PossibleValue; p->strvalue; p++)
            if (!strcasecmp(p->strvalue, "MAX"))
                hi = p->value;
        i.part = float(cv.value - lo) / max(1, hi - lo);
        i.step = [v, by, lo, hi](int d) { v->Set(max(lo, min(hi, v->value + d * by))); };
    }
    else
        i.step = [v](int d) { v->AddValue(d); };
    // settings of the game are the host's to change
    if ((cv.flags & CV_NETVAR) && game.netgame && !game.server)
    {
        i.off = true;
        i.help += "\nOnly the host of this game can change it.";
    }
    return i;
}

/// A row for something else, a number from lo to hi.
static Item Number(const char *name, const char *help, int now, int lo, int hi, int by, int standard,
                   std::function<void(int)> set, const char *unit = "")
{
    Item i(name, help);
    i.value = std::to_string(now) + unit;
    i.standard = std::to_string(standard) + unit;
    i.part = float(now - lo) / (hi - lo);
    i.step = [=](int d) { set(max(lo, min(hi, now + d * by))); };
    i.reset = [=] { set(standard); };
    return i;
}

/// Rows that are mostly numbers, or off and on.
struct ManyRows : std::vector<Item>
{
    void Add(const char *name, const char *help, int now, int lo, int hi, int by, int standard, std::function<void(int)> set)
    {
        push_back(Number(name, help, now, lo, hi, by, standard, set));
    }
    void AddOffOn(const char *name, const char *help, int now, int standard, std::function<void(int)> set);
};

/// ... one of a few words.
static Item Choice(const char *name, const char *help, int now, const std::vector<std::string> &words, int standard,
                   std::function<void(int)> set)
{
    Item i(name, help);
    const int n = int(words.size());
    i.value = now >= 0 && now < n ? words[now] : "";
    if (standard >= 0 && standard < n)
        i.standard = words[standard];
    i.step = [=](int d) { set(((max(0, now) + d) % n + n) % n); };
    i.reset = [=] { set(max(0, standard)); };
    return i;
}

void ManyRows::AddOffOn(const char *name, const char *help, int now, int standard, std::function<void(int)> set)
{
    push_back(Choice(name, help, now, {"Off", "On"}, standard, set));
}

static Item SoundChannels()
{
    static const std::vector<std::string> counts = {"16", "32", "64"};
    int now = 0;
    while (now < 2 && atoi(counts[now].c_str()) < cv_numChannels.value)
        now++;
    Item i = Choice("Sound channels", "How many sounds you can hear at once. When there are more, the quietest of the "
                                      "least important ones give way.",
                    now, counts, 2, [](int v) { cv_numChannels.Set(counts[v].c_str()); });
    i.console = cv_numChannels.name;
    i.value = cv_numChannels.str; // the console takes other numbers too
    return i;
}

static const std::vector<std::string> OFF_ON = {"Off", "On"};

/// A setting of a player's; the game is told of it.
template <class T> static std::function<void(int)> Setter(int player, T LocalPlayerInfo::*field)
{
    return [=](int v) {
        LocalPlayers[player].*field = T(v);
        LocalPlayers[player].UpdatePreferences();
    };
}

static Item CrosshairOf(int n)
{
    return Choice("Crosshair", "Drawn in the middle of your own view.", LocalPlayers[n].crosshair,
                  {"Off", "Cross", "Angle", "Point"}, 0, Setter(n, &LocalPlayerInfo::crosshair));
}

static Item MessagesOf(int n)
{
    return Choice("Messages", "Which lines appear in your view.", LocalPlayers[n].messagefilter,
                  {"None", "Important", "All"}, 1, [n](int v) {
                      LocalPlayers[n].messagefilter = v;
                      LocalPlayers[n].UpdatePreferences();
                  });
}

/// What the buttons of player 1's controller do, a tab for each part of it.
static std::vector<Item> ButtonItems(int tab)
{
    using namespace padbind;
    static const int from[] = {A, L3, L4, NUM_INPUTS};
    const Layout &now = LocalPlayers[0].pad_buttons;
    std::vector<std::string> names;
    for (int a = 0; a < NUM_ACTIONS; a++)
        names.push_back(ActionName(a));

    std::string missing;
    for (int a : {FIRE, USE})
        if (now.Find(a) < 0)
            missing += a == FIRE ? "\nNo button fires now!" : "\nNo button opens doors now!";

    std::vector<Item> r;
    for (int k = from[tab]; k < from[tab + 1]; k++)
    {
        std::string help = "Left and right choose what it does in the game. Several buttons may do the same.";
        if (k >= L4)
            help = "Behind the controller. With Steam Input they do what Steam has them do.";
        else if (k == X || k == L2 || k == R2 || k == R3)
            help += " While the map is open it works the map.";
        r.push_back(Choice("", (help + missing).c_str(), now.action[k], names, Layout::Usual(k),
                           [k](int v) { LocalPlayers[0].pad_buttons.action[k] = byte(v); }));
        r.back().name = I_PadInputName(k);
    }
    r.push_back(Link("Reset all buttons", ("Every button goes back to what it did at first." + missing).c_str(), [] {
        LocalPlayers[0].pad_buttons = Layout();
        settings_changed = true;
    }));
    return r;
}

//===========================================================================
//  All about the picture
//===========================================================================

enum GraphicsTab
{
    GFX_SCREEN,
    GFX_CLASSIC,
    GFX_TEXTURES,
    GFX_LIGHTS,
    GFX_FOG,
    NUM_GFX_TABS
};

static const char *const GFX_NAMES[NUM_GFX_TABS] = {"Screen", "Classic", "Textures", "Lights", "Fog and sun"};

/// A row that needs something else first.
static Item Needs(Item i, bool have, const char *why)
{
    if (!have && !i.off)
    {
        i.off = true;
        i.help += std::string("\n") + why;
    }
    return i;
}

static Item OpenGLOnly(Item i)
{
    return Needs(i, rendermode == render_opengl, "The software renderer has no such effects.");
}

static Item SoftwareOnly(Item i)
{
    return Needs(i, rendermode != render_opengl, "The OpenGL renderer does not have this.");
}

/// Plainer words for the values of a console variable.
static Item Words(Item i, const std::vector<std::pair<std::string, std::string>> &words)
{
    const std::string value = i.value, standard = i.standard;
    for (const auto &w : words)
    {
        if (value == w.first)
            i.value = w.second;
        if (standard == w.first)
            i.standard = w.second;
    }
    return i;
}

/// A row for a variable with a fraction, shown in percent.
static Item Percent(const char *name, consvar_t &cv, const char *help, int hi = 100, int by = 5)
{
    consvar_t *v = &cv;
    Item i = Number(name, help, int(floorf(cv.Get().Float() * 100 + 0.5f)), 0, hi, by,
                    int(atof(cv.defaultvalue) * 100 + 0.5),
                    [v](int to) {
                        char s[16]{};
                        snprintf(s, sizeof s, "%d.%02d", to / 100, to % 100);
                        v->Set(s);
                    },
                    "%");
    i.part = max(0.0f, min(1.0f, i.part));
    i.console = cv.name;
    return i;
}

/// What is chosen but not in use yet.  A new size or window comes only with A: it is a step
/// that may leave the screen black.
static int picked_window = -1;
static videosize_t picked_size = {0, 0};

static void ForgetPicks()
{
    picked_window = -1;
    picked_size = {0, 0};
}

/// The picture before the change, which comes back when nobody says that the new one is good.
static struct
{
    int width, height, window;
    tic_t until;
    int shown; ///< the seconds that are left
} trial;

static bool on_trial = false;

static void UseMode(int width, int height, int window)
{
    if (cv_fullscreen.value != window)
        cv_fullscreen.Set(window);
    if (window == 2)
    {
        int w = 0, h = 0;
        I_GetDesktopResolution(w, h);
        if (w == width && h == height)
            cv_borderless_size.Set("Screen");
        else
            cv_borderless_size.Set((std::to_string(width) + "x" + std::to_string(height)).c_str());
        vid.setmodeneeded = 1; // any
        return;
    }
    cv_scr_width.Set(width);
    cv_scr_height.Set(height);
    cv_aspectratio.Set(0); // the classic menus must not leave this one out
    vid.setmodeneeded = I_GetVideoModeForSize(width, height) + 1;
}

static void TrialAnswer(int key)
{
    if (!on_trial)
        return;
    on_trial = false;
    if (key == 'y')
    {
        settings_changed = true;
        SaveSettings();
    }
    else
        UseMode(trial.width, trial.height, trial.window);
}

static void AskTrial(int seconds)
{
    trial.shown = seconds;
    M_Ask(("Keep this picture?\nThe old one comes back in " + std::to_string(seconds) + " seconds.").c_str(),
          TrialAnswer);
}

static void TryMode(int width, int height, int window)
{
    trial.width = vid.width;
    trial.height = vid.height;
    trial.window = cv_fullscreen.value;
    trial.until = I_GetTics() + 15 * TICRATE;
    on_trial = true;
    ForgetPicks();
    UseMode(width, height, window);
    AskTrial(15);
}

static void Back();

void Ticker()
{
    // in, or not: whoever said so has told the player
    if (Menu::ModernShowing() && Top().page == JOINING)
    {
        if (InGame())
            Menu::Close(true);
        else if (game.net->netstate != LNetInterface::CL_Connecting && game.net->netstate != LNetInterface::CL_Connected)
            Back();
    }
    if (!on_trial)
        return;
    const int left = int(trial.until) - int(I_GetTics());
    if (left <= 0)
    {
        M_StopMessage(0);
        TrialAnswer(0);
    }
    else if ((left + TICRATE - 1) / TICRATE < trial.shown)
        AskTrial((left + TICRATE - 1) / TICRATE);
}

/// The picture as chosen on the page, in use or not.
static int WindowNow() { return max(0, min(2, cv_fullscreen.value)); }
static int WindowPicked() { return picked_window < 0 ? WindowNow() : picked_window; }

static videosize_t SizePicked()
{
    videosize_t now = {vid.width, vid.height};
    return picked_size.w ? picked_size : now;
}

/// The one of these sizes that is nearest to another.
static videosize_t Nearest(const std::vector<videosize_t> &sizes, videosize_t to)
{
    videosize_t best = to;
    long least = -1;
    for (const videosize_t &s : sizes)
    {
        const long d = labs(long(s.w) - to.w) + labs(long(s.h) - to.h);
        if (least < 0 || d < least)
        {
            least = d;
            best = s;
        }
    }
    return best;
}

static std::string ShapeName(int shape)
{
    switch (shape)
    {
        case 3: return "3:2";
        case 4: return "4:3";
        case 5: return "5:4";
        case 10: return "16:10";
        case 16: return "16:9";
        case 21: return "21:9";
        case 32: return "32:9";
        default: return "Other";
    }
}

static std::string SizeName(videosize_t s) { return std::to_string(s.w) + " x " + std::to_string(s.h); }

/// A of a row that has something new to use.
static Item Offer(Item i, bool changed)
{
    if (changed)
    {
        i.verb = "Use it";
        i.value += " ?";
        i.help += "\nNot in use yet.";
    }
    if (picked_window >= 0 || picked_size.w)
        i.go = [] { TryMode(SizePicked().w, SizePicked().h, WindowPicked()); };
    return i;
}

static Item WindowItem()
{
    static const std::vector<std::string> words = {"Windowed", "Full Screen", "Borderless"};
    const int at = WindowPicked();
    Item i("Display mode", "Borderless fills the screen too, and lets you switch to other programs at once.");
    i.console = cv_fullscreen.name;
    i.standard = words[1];
    i.value = words[at];
    i.step = [at](int d) {
        picked_window = (at + d + 3) % 3; // Full Screen, Borderless, Windowed
        if (picked_window == WindowNow())
            picked_window = -1;
        picked_size = {0, 0};
        const std::vector<videosize_t> sizes = I_VideoSizes(WindowPicked());
        const videosize_t now = {vid.width, vid.height}, closest = Nearest(sizes, now);
        if (closest.w != now.w || closest.h != now.h)
            picked_size = closest; // the screen does not have the size of now in that mode
    };
    return Offer(i, at != WindowNow());
}

static Item ShapeItem()
{
    const videosize_t at = SizePicked();
    const int shape = I_AspectRatioOf(at.w, at.h);
    int w = 0, h = 0;
    I_GetDesktopResolution(w, h);
    Item i("Aspect ratio", ("The shape of the picture. Your screen is " + ShapeName(I_AspectRatioOf(w, h)) +
                            ". Only shapes that it can show are here.").c_str());
    if (I_AspectRatioOf(w, h) < 0)
        i.help = "The shape of the picture. Only shapes that your screen can show are here.";
    i.value = ShapeName(shape);
    i.step = [at, shape](int d) {
        const std::vector<videosize_t> sizes = I_VideoSizes(WindowPicked());
        std::vector<int> shapes;
        for (int s : {5, 4, 3, 10, 16, 21, 32, -1})
            for (const videosize_t &z : sizes)
                if (I_AspectRatioOf(z.w, z.h) == s)
                {
                    shapes.push_back(s);
                    break;
                }
        if (shapes.empty())
            return;
        const int n = int(shapes.size());
        int k = int(std::find(shapes.begin(), shapes.end(), shape) - shapes.begin());
        k = k == n ? 0 : (k + d + n) % n;
        std::vector<videosize_t> fit;
        for (const videosize_t &z : sizes)
            if (I_AspectRatioOf(z.w, z.h) == shapes[k])
                fit.push_back(z);
        const videosize_t now = {vid.width, vid.height};
        // back at the shape of now: what is in use, else what is nearest to it
        picked_size = shapes[k] == I_AspectRatioOf(now.w, now.h) ? videosize_t{0, 0} : Nearest(fit, now);
    };
    return Offer(i, shape != I_AspectRatioOf(vid.width, vid.height));
}

static Item SizeItem()
{
    const videosize_t at = SizePicked();
    int w = 0, h = 0;
    I_GetDesktopResolution(w, h);
    Item i("Resolution", ("The size of the picture. Your screen has " + SizeName({w, h}) +
                          ". Smaller ones run faster and look coarser.").c_str());
    i.value = SizeName(at);
    i.step = [at](int d) {
        std::vector<videosize_t> fit;
        for (const videosize_t &z : I_VideoSizes(WindowPicked()))
            if (I_AspectRatioOf(z.w, z.h) == I_AspectRatioOf(at.w, at.h))
                fit.push_back(z);
        if (fit.empty())
            return;
        std::sort(fit.begin(), fit.end(), [](const videosize_t &a, const videosize_t &b) {
            return a.w != b.w ? a.w < b.w : a.h < b.h;
        });
        int k = 0;
        while (k < int(fit.size()) && (fit[k].w < at.w || (fit[k].w == at.w && fit[k].h < at.h)))
            k++;
        const bool exact = k < int(fit.size()) && fit[k].w == at.w && fit[k].h == at.h;
        k = max(0, min(int(fit.size()) - 1, k + (d > 0 && !exact ? 0 : d)));
        picked_size = fit[k];
        if (fit[k].w == vid.width && fit[k].h == vid.height)
            picked_size = {0, 0};
    };
    return Offer(i, at.w != vid.width || at.h != vid.height);
}

static Item ViewItem()
{
    if (rendermode != render_opengl)
        return Var("View", cv_viewsize, "At 11 the status bar gives way to a few numbers, at 12 there is nothing at "
                                        "all. Less than 10 leaves a border, as it did in 1993.");
    Item i = Choice("View", "What there is around your view of the level.",
                    max(0, min(2, cv_viewsize.value - 10)), {"Status bar", "A few numbers", "Nothing"}, 0,
                    [](int v) { cv_viewsize.Set(10 + v); });
    i.console = cv_viewsize.name;
    return i;
}

static Item FogColorItem()
{
    static const struct
    {
        const char *name;
        unsigned rgb;
    } colors[] = {{"Black", 0},          {"Gray", 0x606060},   {"White", 0xc0c0c0}, {"Brown", 0x403020},
                  {"Green", 0x203818}, {"Blue", 0x202c48}, {"Red", 0x481010}};
    unsigned now = 0;
    sscanf(cv_grfogcolor.str, "%x", &now);
    int at = -1;
    std::vector<std::string> words;
    for (const auto &c : colors)
    {
        if (c.rgb == now)
            at = int(words.size());
        words.push_back(c.name);
    }
    Item i = Choice("Fog color", "Both kinds of fog have it. The console takes any color, such as gr_fogcolor 203818.",
                    at, words, 0, [](int v) {
                        char s[8]{};
                        snprintf(s, sizeof s, "%06x", colors[v].rgb);
                        cv_grfogcolor.Set(s);
                    });
    if (at < 0)
        i.value = cv_grfogcolor.str;
    i.console = cv_grfogcolor.name;
    return i;
}

static std::vector<Item> GraphicsItems(int tab)
{
    std::vector<Item> r;
    const char *const deferred = "Switch on Deferred lighting first.";
    switch (tab)
    {
        case GFX_SCREEN:
        {
            r.push_back(WindowItem());
            r.push_back(ShapeItem());
            r.push_back(SizeItem());
            r.push_back(Var("VSync", cv_vsync, "Without it the picture can tear. Adaptive waits only when the game is "
                                               "fast enough."));
            r.push_back(Var("Smooth motion", cv_interpolate, "Draws frames between the game's 35 steps a second."));
            r.push_back(Var("Colors", cv_scr_depth, "8 bits are the 256 colors of 1993. 16 bits and more blend "
                                                    "see-through things better."));
            r.push_back(OpenGLOnly(Var("Smooth edges (MSAA)", cv_msaa,
                                       "Smooths the edges of walls. It needs a fast graphics chip at 8x.")));
            const bool effects = cv_grbloom.value || cv_grssao.value || cv_grvolfog.value || cv_grfxaa.value ||
                                 cv_grgodrays.value || cv_grdeferred.value;
            if (rendermode == render_opengl && effects)
                r.back().help += "\nIt does nothing together with the effects you have on (FXAA, bloom, dark corners, "
                                 "thick fog, sun rays or deferred lighting). FXAA goes with all of them.";
            r.push_back(OpenGLOnly(Var("Smooth edges (FXAA)", cv_grfxaa,
                                       "A light way to smooth every edge. The picture gets a little softer.")));
            break;
        }

        case GFX_CLASSIC:
            r.push_back(ViewItem());
            r.push_back(Var("Large status bar", cv_scalestatusbar, "Off, it has the size in pixels that it had in 1993."));
            r.push_back(Needs(Var("Wide status bar", cv_stretchstatusbar,
                                  "On a wide screen the bar goes from edge to edge. Off, it keeps its shape."),
                              cv_scalestatusbar.value, "Switch on Large status bar first."));
            r.push_back(Var("See-through things", cv_translucency, "Plasma, fireballs and ghosts let the level shine "
                                                                   "through."));
            r.push_back(Var("Bullet holes and blood", cv_splats, "Shots leave marks on the walls."));
            r.push_back(Number("Blood stays for", "How long blood lies on the floor.", cv_bloodtime.value, 5, 300, 5, 20,
                               [](int v) { cv_bloodtime.Set(v); }, " s"));
            r.back().part = min(1.0f, r.back().part);
            r.push_back(Words(Var("Flash at a pickup", cv_pickupflash,
                                  "The whole screen lights up when you take something, as in 1993, or half as much, "
                                  "or only the status bar does."),
                              {{"Status", "Status bar"}, {"Vanilla", "As in 1993"}}));
            r.push_back(Words(Var("Between levels", cv_screenslink, "How one screen gives way to the next."),
                              {{"none", "Nothing"}, {"color", "Fade"}, {"melt", "Melt"}}));
            r.push_back(Words(Var("Sky when invulnerable", cv_invul_skymap,
                                  "Vanilla leaves the sky as it is, Boom turns it white like everything else."),
                              {{"Vanilla", "As in 1993"}}));
            r.push_back(SoftwareOnly(Var("Colors under water", cv_boom_colormap,
                                         "For levels made with Boom: where the colors of its deep water show.")));
            break;

        case GFX_TEXTURES:
        {
            r.push_back(OpenGLOnly(Words(Var("Texture filter", cv_grfiltermode,
                                             "Sharp shows the pixels of 1993, smooth blurs them up close. The second "
                                             "word is for walls far away."),
                                         {{"NN", "Sharp, sharp"}, {"LN", "Smooth, sharp"}, {"NL", "Sharp, smooth"},
                                          {"LL", "Smooth, smooth"}})));
            r.push_back(OpenGLOnly(Var("Sharp floors", cv_granisotropy, "Keeps floors clear far away. Also known as "
                                                                        "anisotropic filtering. Some graphics drivers "
                                                                        "smooth sharp textures too with it: then 1x is "
                                                                        "for you.", 1, "x")));
            r.push_back(OpenGLOnly(Words(Var("Redraw textures", cv_grredraw,
                                             "Draws the textures of 1993 again, four times as fine, when they are "
                                             "loaded. Up close the outlines are clear instead of blocks. "
                                             "Everything means monsters, items, your weapon, the "
                                             "status bar and the title screens too."),
                                         {{"Walls", "Walls and floors"}, {"All", "Everything"}})));
            r.push_back(OpenGLOnly(Words(Var("Solid monsters", cv_grsolid,
                                             "Light and shade show the shape of monsters, items and your weapon, and "
                                             "torches light them from their side or shine past "
                                             "their edge. With Turning, monsters also turn "
                                             "smoothly as you walk around them."),
                                         {{"Light", "Light and shade"}, {"Turn", "Turning too"}})));
            r.push_back(Needs(OpenGLOnly(Var("Weapon turns", cv_grhands,
                                             "Your weapon swings in your hands as you walk, and follows a little late when "
                                             "you turn.")),
                              cv_grsolid.value, "Switch on Solid monsters first."));
            const size_t first = r.size();
            r.push_back(Var("In-between frames", cv_grbetween,
                            "Monsters bend from one picture to the next, so they walk and attack more "
                            "smoothly. Best with Smooth motion."));
            r.push_back(Var("Items made of blocks", cv_grblocks,
                            "Barrels, keys, ammo and other items are models that you can walk around, "
                            "built of small blocks from their pictures."));
            r.push_back(Var("Fine grain", cv_grgrain, "Walls and floors get a fine grain when you stand right "
                                                      "in front of them. 20% looks like stone.", 5, "%"));
            r.push_back(Var("Relief", cv_grnormalmapstrength,
                            "How deep the bumps of textures look, where a texture pack has them."));
            r.push_back(Var("Moving liquids", cv_grliquids,
                            "Water, blood, lava and acid on floors move as they would: lakes roll, rivers run, "
                            "ponds mirror, lava glows. Off: the pictures of the original games."));
            for (size_t i = first; i < r.size(); i++)
                r.at(i) = OpenGLOnly(r.at(i));
            r.push_back(Var("Red", cv_grgammared, "How bright the red in the picture is. Brightness sets all three."));
            r.push_back(Var("Green", cv_grgammagreen, "How bright the green in the picture is."));
            r.push_back(Var("Blue", cv_grgammablue, "How bright the blue in the picture is."));
            if (rendermode != render_opengl)
                r.resize(r.size() - 3); // it has Brightness alone
            break;
        }

        case GFX_LIGHTS:
            r.push_back(OpenGLOnly(Var("Dynamic lights", cv_grdynamiclighting,
                                       "Torches and shots light the walls around them.")));
            r.push_back(OpenGLOnly(Words(Var("Shadows", cv_grshadows,
                                             "Round spots are under monsters only. Outlines fall from monsters and "
                                             "things on floors, stairs and walls, away from the nearest torch or "
                                             "the sun."),
                                         {{"On", "Round spots"}, {"Outline", "Outlines"}})));
            r.push_back(OpenGLOnly(Var("Soft contact", cv_grsoft,
                                       "Smoke, fireballs and explosions fade where they touch a wall instead of "
                                       "ending in a line, and feet are darker on the floor.")));
            r.push_back(OpenGLOnly(Var("Glow around lights", cv_grcoronas, "A soft halo around lamps and fireballs.")));
            r.push_back(Needs(OpenGLOnly(Percent("Glow size", cv_grcoronasize, "How large the halo is.", 300, 25)),
                              cv_grcoronas.value, "Switch on Glow around lights first."));
            r.push_back(OpenGLOnly(Var("Bloom", cv_grbloom, "Bright spots shine over their edges.")));
            r.push_back(Needs(OpenGLOnly(Percent("Bloom strength", cv_grbloomstrength, "How strongly bright spots shine.")),
                              cv_grbloom.value, "Switch on Bloom first."));
            r.push_back(Needs(OpenGLOnly(Percent("Bloom from", cv_grbloomthreshold,
                                                 "How bright a spot must be to shine. Lower makes more of them.")),
                              cv_grbloom.value, "Switch on Bloom first."));
            r.push_back(OpenGLOnly(Var("Dark corners", cv_grssao, "Shade where walls and floors meet. Also known as "
                                                                  "ambient occlusion.")));
            r.push_back(Needs(OpenGLOnly(Percent("Corner strength", cv_grssaostrength, "How dark the corners are.")),
                              cv_grssao.value, "Switch on Dark corners first."));
            r.push_back(OpenGLOnly(Link("Deferred lighting", "Light that is worked out for every pixel, with shadows from "
                                                             "lamps and with reflections. For fast graphics chips.",
                                        [] { Go(DEFERRED); })));
            break;

        case GFX_FOG:
            r.push_back(OpenGLOnly(Var("Fog", cv_grfog, "Dark rooms get darker with distance.")));
            r.push_back(Needs(OpenGLOnly(Number("Fog density", "How soon you see it.", cv_grfogdensity.value, 0, 1000,
                                                25, 100, [](int v) { cv_grfogdensity.Set(v); }, "%")),
                              cv_grfog.value || cv_grvolfog.value, "Switch on a fog first."));
            r.push_back(OpenGLOnly(FogColorItem()));
            r.push_back(OpenGLOnly(Var("Thick fog", cv_grvolfog, "Fog that fills the air and catches the light.")));
            r.push_back(OpenGLOnly(Var("Sun rays", cv_grgodrays, "Rays of light from the sky, when you look towards "
                                                                 "the sun outdoors.")));
            r.push_back(Needs(OpenGLOnly(Percent("Ray strength", cv_grgodraysstrength, "How bright the rays are.")),
                              cv_grgodrays.value, "Switch on Sun rays first."));
            r.push_back(OpenGLOnly(Var("Sun direction", cv_grsunazimuth, "Where the sun stands on the map: 0 is north, 90 is east.", 15,
                                       "\xc2\xb0")));
            r.push_back(OpenGLOnly(Var("Sun height", cv_grsunaltitude, "How high the sun stands: 0 at the horizon.", 5,
                                       "\xc2\xb0")));
            break;
    }
    if (tab == NUM_GFX_TABS) // a page of its own
    {
        const bool on = cv_grdeferred.value;
        r.push_back(OpenGLOnly(Var("Deferred lighting", cv_grdeferred, "Light that is worked out for every pixel. The "
                                                                       "rows below need it.")));
        r.push_back(Needs(OpenGLOnly(Var("Lamps with shadows", cv_grcubeshadows,
                                         "How many of the nearest lights throw shadows. Each one takes time.")),
                          on, deferred));
        r.push_back(Needs(OpenGLOnly(Var("Shine", cv_grspecularexp, "Small numbers give wide, soft highlights, large "
                                                                    "ones small, sharp highlights.", 4)),
                          on, deferred));
        r.push_back(Needs(OpenGLOnly(Percent("Shine strength", cv_grspecular, "How much walls and floors shine.")), on,
                          deferred));
        r.push_back(Needs(OpenGLOnly(Var("Reflections", cv_grssr, "Floors mirror what stands on them.")), on,
                          deferred));
        r.push_back(Needs(OpenGLOnly(Var("Reflection strength", cv_grssrstrength, "How clear the mirror is.", 5, "%")),
                          on && cv_grssr.value, on ? "Switch on Reflections first." : deferred));
    }
    return r;
}

/// How the controls on the touchscreen are.
static void AddTouchItems(std::vector<Item> &r)
{
    const LocalPlayerInfo &p = LocalPlayers[0];
    r.push_back(Choice("Touch controls",
                       "A stick and buttons on the touchscreen, for one player. Automatic puts them away "
                       "while you play with a controller or keyboard.",
                       p.touch.show, {"Off", "Automatic", "On"}, touch::Pad().show,
                       [](int v) { I_Touch().show = v; }));
    r.push_back(Number("Touch turn speed", "How far dragging a finger turns you.", p.touch.turning, 25, 300,
                       25, 100, [](int v) { I_Touch().turning = v; }, "%"));
    r.push_back(Choice("Touch look up and down", "Dragging up and down tilts the view too.", p.touch.look,
                       OFF_ON, 0, [](int v) { I_Touch().look = v != 0; }));
}

static Item AutoAim()
{
    return Choice("Autoaim", "Shots find targets above and below you.", LocalPlayers[0].autoaim, OFF_ON, 1, [](int v) {
        LocalPlayers[0].autoaim = v != 0;
        LocalPlayers[0].UpdatePreferences();
    });
}

static std::vector<Item> OptionItems(int tab)
{
    const LocalPlayerInfo &p = LocalPlayers[0];
    std::vector<Item> r;
    switch (tab)
    {
        case TAB_CONTROLLER:
            if (I_HasTouch() && !TouchNames())
                AddTouchItems(r);
            r.push_back(Choice("Rumble", "The controller shakes when you fire, and harder when you are hit.",
                               p.pad_rumble, OFF_ON, 1, Setter(0, &LocalPlayerInfo::pad_rumble)));
            r.push_back(Number("Turn speed", "How fast the right stick turns you.", p.pad_turning, 25, 200, 25, 100,
                               Setter(0, &LocalPlayerInfo::pad_turning), "%"));
            r.push_back(Number("Deadzone",
                               "How far a stick moves before anything happens. Raise it if a worn stick drifts.",
                               p.pad_deadzone, 5, 40, 5, 20, Setter(0, &LocalPlayerInfo::pad_deadzone), "%"));
            r.push_back(Choice("Gyro aim",
                               "Turning the controller itself turns the view, on top of the right stick. For "
                               "controllers that can feel it, the Steam Deck among them.",
                               p.pad_gyro, OFF_ON, 0, Setter(0, &LocalPlayerInfo::pad_gyro)));
            if (!I_PadFeelsTurning())
            {
                r.back().off = true;
                r.back().help = "This controller does not tell the game when it is turned. On a Steam Deck, switch Steam "
                                "Input off for the game: Properties, Controller.";
            }
            else if (p.pad_gyro)
            {
                for (bool up : {false, true})
                    r.push_back(Number(up ? "Gyro, up and down" : "Gyro, left and right",
                                       up ? "At 100% the view tilts as far as the controller."
                                          : "At 100% the view turns as far as the controller.",
                                       up ? p.pad_gyrolook : p.pad_gyroturn, 25, 600, 25,
                                       up ? padsetup::GYRO_LOOK_SPEED : padsetup::GYRO_TURN_SPEED,
                                       Setter(0, up ? &LocalPlayerInfo::pad_gyrolook : &LocalPlayerInfo::pad_gyroturn),
                                       "%"));
            }
            r.push_back(AutoAim());
            r.push_back(Choice("Always run", "You move at running speed without holding a button.", p.autorun, OFF_ON,
                               0, Setter(0, &LocalPlayerInfo::autorun)));
            r.push_back(Link("Change buttons", "Choose what each button does.", [] { Go(BUTTONS, 0); }));
            r.push_back(Link("Button layout", "What every button does in the game.", [] { Go(INFO, 0); }));
            break;

        case TAB_MOUSE:
            if (TouchNames())
            {
                AddTouchItems(r);
                r.push_back(AutoAim());
                r.push_back(Choice("Always run", "The stick goes up to running speed.", p.autorun, OFF_ON, 0,
                                   Setter(0, &LocalPlayerInfo::autorun)));
                r.push_back(Link("Touch layout", "What every button on the screen does.", [] { Go(INFO, 1); }));
                break;
            }
            r.push_back(Var("Use mouse", cv_usemouse[0],
                            "The mouse turns you and fires. Player 1 has the keyboard and mouse."));
            r.push_back(Var("Mouse look", cv_automlook[0], "Moving the mouse up and down looks up and down."));
            for (bool invert : {false, true})
                r.push_back(Var(invert ? "Invert mouse" : "Mouse move", invert ? cv_invertmouse[0] : cv_mousemove[0],
                                invert ? "Up looks down." : "Moving the mouse forward walks, as in 1993."));
            for (bool up : {false, true})
                r.push_back(Var(up ? "Speed, up and down" : "Speed, left and right",
                                up ? cv_mousesensy[0] : cv_mousesensx[0],
                                up ? "How far a push of the hand tilts the view."
                                   : "How far a turn of the hand turns you."));
            r.push_back(Classic("Keyboard bindings", "Choose the keys and mouse buttons for everything you do.",
                                CP_KEYS));
            break;

        case TAB_VIDEO:
            r.push_back(Var("Renderer", cv_renderer, "OpenGL has lights and smooth textures, software looks like 1993. "
                                                     "Takes effect at the next start."));
            r.back().reset = nullptr; // its default is what was chosen earlier
            r.back().standard.clear();
            r.push_back(OpenGLOnly(Var("Quality", cv_glquality,
                                       "Texture filtering, lights, shadows and fog in one step. The pages below "
                                       "have them one by one.")));
            if (rendermode == render_opengl && !OGL_QualityFits())
                r.back().value += " (changed)";
            r.push_back(Var("Brightness", cv_video_gamma, "The picture behind this menu changes as you move it."));
            r.push_back(Var("Field of view", cv_fov, "How much of the level you see at once. 90 is the classic view.",
                            5, "\xc2\xb0"));
            r.push_back(Var("FPS limit", cv_fpslimit, "Lower saves battery. 40 and 90 suit the screens of the Steam Deck."));
            r.push_back(Link("Screen and resolution", "Resolution, full screen, smooth edges and smooth motion.",
                             [] { Go(GRAPHICS, GFX_SCREEN); }));
            r.push_back(Link("Classic look", "The status bar, bullet holes, see-through things and the melt between levels.",
                             [] { Go(GRAPHICS, GFX_CLASSIC); }));
            r.push_back(Link("Textures and colors", "Sharp or smooth walls, and the colors of the picture.",
                             [] { Go(GRAPHICS, GFX_TEXTURES); }));
            r.push_back(Link("Lights and shadows", "Shadows, glow, reflections and dark corners.",
                             [] { Go(GRAPHICS, GFX_LIGHTS); }));
            r.push_back(Link("Fog and sun", "Haze in the distance and rays of light from the sky.",
                             [] { Go(GRAPHICS, GFX_FOG); }));
            r.push_back(OpenGLOnly(Link("What effects cost", "Measures how long each effect takes on this device, and can "
                                                             "choose those that fit.",
                                        [] { Go(SPEED); })));
            break;

        case TAB_SOUND:
            r.push_back(Var("Sound volume", cv_soundvolume, "You hear the new volume with each step."));
            r.push_back(Var("Music volume", cv_musicvolume, "The music plays on while you set it."));
            r.push_back(SoundChannels());
            break;

        case TAB_GAME:
            r.push_back(CrosshairOf(0));
            r.push_back(Var("Allow jumping", cv_allowjump, "There is a button for it."));
            r.push_back(Var("Allow rocket jump", cv_allowrocketjump, "Your own rockets can throw you upwards."));
            r.push_back(Var("Weapon recoil", cv_weapon_recoil, "Firing pushes you back."));
            r.push_back(Var("Fast monsters", cv_fastmonsters,
                            "Monsters move and shoot at the speed of the hardest skill on any skill."));
            r.push_back(Var("Monster respawn", cv_respawnmonsters, "Dead monsters come back after a while."));
            r.push_back(Var("Item respawn", cv_itemrespawn, "Things that were picked up come back."));
            r.push_back(Var("Solid corpses", cv_solidcorpse, "Dead monsters block the way."));
            r.push_back(Var("Monster behavior", cv_monbehavior,
                            "Whether monsters turn on each other when they are hit by mistake."));
            break;

        case TAB_MENUS:
            r.push_back(Var("Menu style", cv_menustyle,
                            "Classic brings back the old menus, at any time, even during a game. The same line in "
                            "the classic Options menu brings you back here."));
            r.push_back(Var("Behind the menu", cv_menubehind,
                            "The title pictures and recorded demos of the game go on beside the main menu. Or the "
                            "title picture stands still."));
            r.push_back(MessagesOf(0));
            r.push_back(Var("Chat", chat::Setting(),
                            "What the others write in a game on your network or online. Off: you see nothing of it."));
            r.push_back(Var("Button names", cv_menubuttons,
                            "Automatic follows what you touched last. The names in the bar at the bottom change "
                            "with it."));
            if (!TouchNames())
                r.push_back(Var("Console key", cons_key,
                            "Whether the key below Esc opens the console, where commands are typed. Automatic: not on "
                            "a Steam Deck. Any button of a controller closes the console."));
            break;

        case TAB_MORE:
            r.push_back(Classic("Keyboard bindings", "Choose the keys and mouse buttons for everything you do.",
                                CP_KEYS));
            r.push_back(Classic("Server options", "Server name, master server and search addresses.", CP_SERVER));
            r.push_back(Classic("Bots", "Skill, speed, skin and respawn.", CP_BOTS));
            r.push_back(Classic("Network rules", "Deathmatch, teams, limits and what players may do.", CP_NETWORK));
            r.push_back(Classic("Advanced game rules", "Three pages of monster, friend and physics options.",
                                CP_RULES));
            r.push_back(Classic("Classic options", "The options as the classic menus have them, with the keys all "
                                                   "players share: console, talk and scores.",
                                CP_OPTIONS));
            break;
    }
    return r;
}


static std::vector<Item> PlayerItems(int n)
{
    LocalPlayerInfo &p = LocalPlayers[n];
    std::vector<Item> r;

    static const char *const ready_made[] = {"Doomguy", "Ranger", "Sarge", "Phobos",
                                             "Deimos",  "Reaper", "Slayer", "Daisy"};
    std::vector<std::string> names(ready_made, ready_made + 8);
    int now = int(std::find(names.begin(), names.end(), p.name) - names.begin());
    if (now == 8)
    {
        names.insert(names.begin(), p.name);
        now = 0;
    }
    Item name = Choice("Name", "Left and right step through ready-made names. Choose it to type your own.", now, names,
                       -1, [n, names](int v) {
                           LocalPlayers[n].name = names[v];
                           LocalPlayers[n].UpdatePreferences();
                       });
    name.reset = nullptr;
    name.go = [n] {
        StartSpelling(LocalPlayers[n].name, 15, 176, [n](const std::string &s) {
            if (s.empty())
                return;
            LocalPlayers[n].name = s;
            LocalPlayers[n].UpdatePreferences();
        });
    };
    if (spelling)
        name.value = spelled + "_";
    r.push_back(name);

    std::vector<std::string> colours;
    for (int i = 0; i < MAXSKINCOLORS; i++)
        colours.push_back(GetSkinColor(i).name);
    auto set = [n](int PlayerOptions::*field, int v) {
        LocalPlayers[n].*field = v;
        LocalPlayers[n].UpdatePreferences();
    };
    Item colour = Choice("Color", "What everyone sees, on you and in every score list.", p.color, colours, 0,
                         [=](int v) { set(&PlayerOptions::color, v); });
    colour.swatch = p.color;
    if (p.color == 0 && p.ptype >= 0 && R_IsSpecies(spritenames[pawn_aid[p.ptype]->spawnstate->sprite]))
        colour.help = "Green in the score lists. As a monster you keep your own colors with it.";
    else
        colour.help = colour.value + ". " + colour.help;
    r.push_back(colour);
    if (p.info && cv_teamplay.value == sides::TEAMPLAY)
        r.push_back(Choice("Side", "Which side you are on in this game. While it lasts you wear its color.",
                           p.info->team == sides::RED, {"Blue", "Red"}, -1,
                           [=](int v) { set(&PlayerOptions::side, v ? sides::RED : sides::BLUE); }));

    if (R_NumSkins() > 1)
    {
        std::vector<std::string> skins;
        for (int i = 0; i < R_NumSkins(); i++)
            skins.push_back(R_SkinName(i));
        r.push_back(Choice("Skin", "The skins that are installed.", p.skin, skins, 0,
                           [=](int v) { set(&PlayerOptions::skin, v); }));
    }

    const std::vector<int> &types = M_PawnTypes();
    if (types.size() > 1)
    {
        std::vector<std::string> words;
        int at = 0;
        for (size_t i = 0; i < types.size(); i++)
        {
            words.push_back(pawn_aid[types[i]]->GetName());
            if (types[i] == p.ptype)
                at = int(i);
        }
        const bool hexen = game.mode == gm_hexen;
        r.push_back(Choice(hexen ? "Class" : "Species",
                           hexen ? "It decides your weapons, speed and armour. It counts from the next game."
                                 : "You need not be a human. It counts from the next time you start.",
                           at, words, 0, [=](int v) { set(&PlayerOptions::ptype, types[v]); }));
    }

    r.push_back(CrosshairOf(n));
    r.push_back(Choice("Autoaim", "Shots find targets above and below you.", p.autoaim, OFF_ON, 1, [n](int v) {
        LocalPlayers[n].autoaim = v != 0;
        LocalPlayers[n].UpdatePreferences();
    }));
    r.push_back(MessagesOf(n));
    if (!TouchNames())
        r.push_back(Classic("Keys and mouse", "Everything there is for this player, with their own key bindings.",
                        CP_PLAYER, n));
    return r;
}

static void PlayAt(int where);

enum Where
{
    HERE,
    LAN,
    ONLINE
};
static const char *const WHERE[] = {"Play on this screen", "Host on your network", "Host online"};
static bool on_internet = false; ///< where games are looked for

static void LookForGames()
{
    M_LookForGames(on_internet);
}

static std::vector<Item> MultiItems()
{
    std::vector<Item> r;
    r.push_back(Link("Play on this screen", "2 to 8 players share this screen.", [] { PlayAt(HERE); }));
    r.push_back(Link("Host on your network", "Others at home join you, each on their own computer or Steam Deck. Up to 8 "
                                             "can still share this screen.", [] { PlayAt(LAN); }));
    r.push_back(Link("Host online", "Others join you over the internet. Up to 8 can still share this screen.",
                     [] { PlayAt(ONLINE); }));
    r.push_back(Link("Join a game", "Find a game on your network or on the internet, or type an address. Everybody on "
                                    "this screen comes along.", [] { Go(JOIN); LookForGames(); }));
    r.push_back(Link(Look().hero, "How the others see you: name, color and more, for each player.", [] { Go(PLAYER); }));
    for (int i = 0; i < 4; i++)
        if (InGame())
        {
            r[i].off = true;
            r[i].help = "End the game you are playing first.";
        }
    return r;
}

/// Co-op or deathmatch: how you look is for others to see.
static bool WithOthers()
{
    return game.netgame || cv_splitscreen.value > 0 || cv_deathmatch.value;
}

//---------------------------------------------------------------------------
//  A game on this screen: its rules, and who is playing
//---------------------------------------------------------------------------


static struct
{
    int kind = 0, map = 0, skill = 2, frags = 0, minutes = 0, bots = 0;
    int items = 1;         ///< the kind of deathmatch
    bool flags = false;    ///< a deathmatch between the sides, for the flags
    int captures = 5, floor = 20;
    bool posts = false;    ///< or for posts: domination
    int score = 100, num_posts = 3, take = 2;
    bool goals = false;    ///< or for the way to the exit: assault
    int num_goals = 3, work = 20, ready = 20, regroup = 20, time = 2, back = 12, arms = 0;
    int flag_items = 3;    ///< as <items>, for those three
    int where = HERE;
    int teams = 0;         ///< cv_teamplay
    bool hurt = false;     ///< friends, or the own team
    bool monsters = false; ///< in a deathmatch
    // what the three modes of blue against red have their own of
    int round = 10;        ///< minutes, for flags and posts
    int rocketjump = 1, autoaim = 0, drop = 1;
    int room = 8;          ///< players
    int wait = 1;          ///< for so many from elsewhere
} match;

/// The game somebody else has, which we are about to join.
static struct
{
    bool there = false;
    std::string address, name, about, map;
    int room = NUM_LOCALHUMANS; ///< for so many more
} target;

static int lobby = 1; ///< players
static bool ready[NUM_LOCALHUMANS];

/// Blue against red for flags, posts or goals: frags do not count.
static bool Objective()
{
    return match.flags || match.posts || match.goals;
}

/// The minutes until the level ends, 0: no limit.  Assault has a clock of its own.
static int Minutes()
{
    return !match.kind || match.goals ? 0 : Objective() ? match.round : match.minutes;
}

static bool Monsters()
{
    return !match.kind || (match.monsters && !Objective());
}

static int Teams()
{
    return Objective() ? sides::TEAMPLAY : match.teams;
}

static const char *KindName()
{
    static const char *const items[] = {"Co-op", "Deathmatch", "Deathmatch, items return", "Deathmatch, all returns"};
    return match.flags ? "Capture the flag" : match.posts ? "Domination" : match.goals ? "Assault" : items[match.kind];
}

/// The game that is being set up has a blue and a red side.
static bool Sided()
{
    return !target.there && match.kind && Teams() == sides::TEAMPLAY;
}

int LobbyColor(int seat)
{
    const LocalPlayerInfo &p = LocalPlayers[seat];
    return Sided() && sides::Real(p.side) ? sides::Color(p.side) : p.color;
}

/// How many can play on this screen, in the game that is being set up.
static int Seats()
{
    return max(1, min(int(NUM_LOCALHUMANS), target.there ? target.room : match.where == HERE ? int(NUM_LOCALHUMANS) : match.room));
}

/// What a game on this screen changed, to be put back for a game alone.
static struct
{
    bool there = false;
    std::vector<std::pair<consvar_t *, std::string>> before;
} changed;

static void Change(consvar_t &cv, int v)
{
    changed.before.push_back(std::make_pair(&cv, std::string(cv.str)));
    cv.Set(std::to_string(v).c_str());
}

static void PlayAt(int where)
{
    match.where = where;
    target.there = false;
    Go(KIND);
}

static void PlayAlone()
{
    if (changed.there)
        for (size_t i = changed.before.size(); i-- > 0;)
            changed.before[i].first->Set(changed.before[i].second.c_str());
    changed.before.clear();
    changed.there = false;
}

/// The level is there, and fits the kind of game.
static bool Playable(const MapInfo *m)
{
    // posts go on any level, those made for flags too
    return m && m->found && (match.flags ? ctf::HasFlags(m) : match.posts || !m->own_flags) && (match.goals || !m->own_goals);
}

static MapInfo *MatchMap()
{
    if (game.mapinfo.count(match.map) && Playable(game.mapinfo.at(match.map)))
        return game.mapinfo.at(match.map);
    for (auto &m : game.mapinfo)
        if (Playable(m.second))
        {
            match.map = m.first;
            return m.second;
        }
    return NULL;
}

static int NumGoals()
{
    const MapInfo *m = MatchMap();
    return m && m->own_goals ? m->own_goals : match.num_goals;
}

static void OpenLobby()
{
    lobby = min(I_PadLobby(PadNames()), Seats());
    for (bool &b : ready)
        b = false;
    Go(LOBBY);
}

static std::vector<Item> KindItems()
{
    std::vector<Item> r;
    r.push_back(Link("Co-op", "Together against the monsters, level after level.", [] {
        match.kind = 0;
        match.flags = match.posts = match.goals = false;
        Go(MATCH, 0);
    }));
    r.push_back(Link("Deathmatch", "Against each other, alone or in teams. Whoever has the most frags wins.", [] {
        match.kind = match.items;
        match.flags = match.posts = match.goals = false;
        Go(MATCH, 0);
    }));
    bool any = false;
    int made = 0; // a level that is made for assault
    for (auto &m : game.mapinfo)
    {
        any |= ctf::HasFlags(m.second);
        if (m.second->own_goals && !made)
            made = m.first;
    }
    r.push_back(Needs(Link("Capture the flag", "Take their flag and bring it to your own.", [] {
        match.kind = match.flag_items;
        match.flags = true;
        match.posts = match.goals = false;
        Go(MATCH, 0);
    }), any, "None of the levels here has flags. Add a WAD that is made for it."));
    r.push_back(Link("Domination", "Hold the posts: each one scores for your side, all the time.", [] {
        match.kind = match.flag_items;
        match.posts = true;
        match.flags = match.goals = false;
        Go(MATCH, 0);
    }));
    r.push_back(Link("Assault", "One side fights its way to the exit, the other holds it off. Then you change places.", [made] {
        match.kind = match.flag_items;
        if (made && !match.goals)
            match.map = made;
        match.goals = true;
        match.flags = match.posts = false;
        Go(MATCH, 0);
    }));
    return r;
}

/// The rules: only those that count in this kind of game.
static std::vector<Item> MatchItems(int tab)
{
    ManyRows r;
    r.push_back(Link("Who is playing?", "The last step. Everyone on this screen joins there with a controller, and sees "
                                        "which part of it will be theirs.", [] { OpenLobby(); }));
    if (tab == 1)
    {
        r.push_back(Typed("Name", "What the others see when they look for a game.", cv_servername.str, 30, 1,
                          [](const std::string &s) {
                              if (!s.empty())
                                  cv_servername.Set(s.c_str());
                          }));
        r.Add("Room for", "This many can play, bots and everybody on this screen included.", match.room, 2, 32, 1, 8,
              [](int v) { match.room = v; });
        std::vector<std::string> words = {"Nobody"};
        for (int i = 1; i <= 7; i++)
            words.push_back(std::to_string(i) + (i == 1 ? " player" : " players"));
        r.push_back(Choice("Wait for", match.wait ? "The game begins when so many have joined from elsewhere, or when you say "
                                                    "so. Others can still join later."
                                                  : "The game begins at once. Others can join while you play.",
                           match.wait, words, 1, [](int v) { match.wait = v; }));
        return r;
    }
    if (match.kind)
    {
        static const char *const about[] = {
            "Weapons stay for everyone, other things are gone once taken.",
            "What is taken comes back after a while, weapons too.",
            "Weapons stay for everyone, and other things come back."};
        r.push_back(Choice("Items", about[match.kind - 1], match.kind - 1, {"Weapons stay", "All come back", "Stay and come back"},
                           Objective() ? 2 : 0, [](int v) { (Objective() ? match.flag_items : match.items) = match.kind = v + 1; }));
    }
    std::vector<std::string> names;
    std::vector<int> maps;
    int at = 0;
    MatchMap();
    // those made for assault first
    for (int own = 1; own >= 0; own--)
        for (auto &m : game.mapinfo)
            if (Playable(m.second) && int(m.second->own_goals > 0) == own)
            {
                if (m.first == match.map)
                    at = int(maps.size());
                maps.push_back(m.first);
                names.push_back(MapTitle(m.second));
            }
    r.push_back(Choice("Level", match.flags ? "Where the game begins. Only levels with a flag for each side are in this list."
                                            : "Where the game begins.", at, names, 0, [maps](int v) { match.map = maps[v]; }));
    if (match.flags)
    {
        r.Add("Captures to win", "The level ends when a side has brought home so many flags. 0: no limit.",
                           match.captures, 0, 20, 1, 5, [](int v) { match.captures = v; });
        r.Add("A dropped flag", "Seconds that it waits on the floor before it goes home by itself. Its own side "
                                             "can touch it to send it home at once.",
                           match.floor, 5, 60, 5, 20, [](int v) { match.floor = v; });
    }
    if (match.posts)
    {
        r.Add("Score to win", "The level ends when a side has so many points. Each post it holds gives one every "
                                           "5 seconds. 0: no limit.",
                           match.score, 0, 500, 25, 100, [](int v) { match.score = v; });
        r.Add("Posts", "How many there are. Where a level marks none, the game picks places far from each other.",
                           match.num_posts, 2, dom::MOST, 1, 3, [](int v) { match.num_posts = v; });
        r.Add("Taking a post", "Seconds in its ring until it is yours, for one player; more are faster. 0: a touch "
                                            "in passing.",
                           match.take, 0, 10, 1, 2, [](int v) { match.take = v; });
    }
    if (match.goals)
    {
        const MapInfo *m = MatchMap();
        if (!m || !m->own_goals)
            r.Add("Goals on the way", "How many the attackers have to take, the last one at the exit. Where a level marks none, "
                                               "the game puts them along the way. Big levels play best.",
                           match.num_goals, 1, assault::MOST, 1, 3, [](int v) { match.num_goals = v; });
        r.Add("Taking a goal", "Seconds in its ring, for one player; more are faster. Each third that is done stays done.",
                           match.work, 5, 60, 5, 20, [](int v) { match.work = v; });
        r.Add("Defenders get ready", "For so many seconds the attackers cannot leave their start.",
                           match.ready, 5, 60, 5, 20, [](int v) { match.ready = v; });
        r.Add("Time to regroup", "Seconds after a goal falls until the attackers can go on to the next one. The clock waits too.",
                           match.regroup, 0, 60, 5, 20, [](int v) { match.regroup = v; });
        r.Add("Minutes for each goal", "How long the first side has. If it takes every goal, the second has the time the first needed.",
                           match.time, 1, 10, 1, 2, [](int v) { match.time = v; });
        r.Add("Respawn time", "Seconds a fallen player waits. Attackers come back at the last goal they took, defenders behind the one they defend.",
                           match.back, 2, 30, 1, 12, [](int v) { match.back = v; });
        const std::vector<std::string> arms = {"What a player has after dying: only the first weapon. All others have to be found again.",
                                           "What a player has after dying: the first weapon. A shotgun, shells and a medikit lie next to them.",
                                           "What a player has after dying: a shotgun and shells.",
                                           "What a player has after dying: the weapons found in this round, and a little ammunition."};
        r.push_back(Choice("Respawn with", arms.at(match.arms).c_str(), match.arms, {"First weapon", "Supplies nearby", "Shotgun", "Found weapons"}, 0,
                           [](int v) { match.arms = v; }));
    }
    if (match.kind && !Objective())
        r.AddOffOn("Monsters", "They are in the way of everyone.", match.monsters, 0, [](int v) { match.monsters = v != 0; });
    if (Monsters())
    {
        names.clear();
        for (int i = 0; i < 5; i++)
            names.push_back(SkillName(i));
        r.push_back(Choice("Skill", "How many monsters there are, and how hard they hit.", match.skill, names, 2,
                           [](int v) { match.skill = v; }));
    }
    if (match.kind)
    {
        if (!Objective())
            r.Add("Frag limit", "The level ends when somebody has this many. 0: no limit.", match.frags, 0, 50, 5, 0,
                           [](int v) { match.frags = v; });
        if (match.flags || match.posts)
            r.Add("Time limit", "The level ends after this many minutes, or as soon as a side has won.", match.round, 5, 60, 5, 10,
                           [](int v) { match.round = v; });
        else if (!match.goals)
            r.Add("Time limit", "The level ends after this many minutes. 0: no limit.", match.minutes, 0, 60, 5, 0,
                           [](int v) { match.minutes = v; });
    }
    if (match.kind && !Objective())
    {
        static const int kinds[] = {0, sides::TEAMPLAY, 1, 2};
        static const char *const tell[] = {"Everyone for themselves.",
                                           "Two sides. Everyone picks one on the next page, and bots even them out.",
                                           "Those who chose the same color play together.", "Those who chose the same skin play together."};
        const int now = int(std::find(kinds, kinds + 3, match.teams) - kinds);
        r.push_back(Choice("Teams", tell[now], now, {"Off", "Blue against red", "Same color", "Same skin"}, 0,
                           [](int v) { match.teams = kinds[v]; }));
    }
    if (!match.kind || Teams())
        r.AddOffOn("Friendly fire", match.kind ? "Your shots hurt your own team too." : "Your shots hurt the others too.",
                   match.hurt, 0, [](int v) { match.hurt = v != 0; });
    r.Add("Bots", "Computer players who take part.", match.bots, 0, 16, 1, 0, [](int v) { match.bots = v; });
    r.push_back(Link("More rules", Objective() ? "What comes back, what players may do, and how well the bots play."
                                               : "Exits, what comes back, what players may do, and how well the bots play.", [] { Go(RULES); }));
    return r;
}

static int aim_fps = 60;

/// What the effects cost on this device.
static std::vector<Item> SpeedItems()
{
    std::vector<Item> r;
    const bool there = speed::Done();
    Item go = Link(there ? "Measure again" : "Measure", "Draws what you see right now many times, with one effect after the "
                   "other, and takes the time. It takes a few seconds. Stand where there is a lot to see.", speed::Start);
    r.push_back(OpenGLOnly(Needs(go, game.Playing() && game.state == GameInfo::GS_LEVEL,
                                 "Start a game first, and come back here from its menu.")));
    if (speed::Busy())
    {
        r[0].name = "Measuring ... " + std::to_string(int(speed::Progress() * 100)) + "%";
        r[0].off = true;
    }
    if (!there)
        return r;
    static const int rates[] = {30, 40, 60, 90, 120};
    int now = 2;
    std::vector<std::string> words;
    for (int i = 0; i < 5; i++)
    {
        words.push_back(std::to_string(rates[i]) + " FPS");
        if (rates[i] == aim_fps)
            now = i;
    }
    r.push_back(Choice("Aim for", "60 suits most screens, and 90 the Steam Deck OLED. 40 saves battery.", now, words, 2,
                       [](int i) { aim_fps = rates[i]; }));
    r.push_back(Link("Choose for me", "Switches on what this device can show that fast, with something to spare for busy "
                     "places. The fogs stay as you have them.", [] { speed::Choose(aim_fps); }));
    for (const speed::Row &row : speed::Rows())
    {
        Item i = Var(row.name, *row.cv, "What it costs here stands beside it, in thousandths of a second for each picture. "
                         "Some share a part of it: two of them together cost less than their sum.");
        char cost[32]{};
        snprintf(cost, sizeof(cost), "  +%.1f ms", row.ms);
        i.value += cost;
        i.part = -1;
        if (row.light)
            i = Needs(i, cv_grdeferred.value, "Switch on Deferred lighting first.");
        r.push_back(i);
    }
    return r;
}

/// They stay as they are for the next game.
static std::vector<Item> RuleItems()
{
    ManyRows r;
    if (match.bots)
    {
        r.push_back(Words(Var("Bot skill", cv_bot_skill, "How well computer players aim and think."),
                            {{"crippled", "Harmless"}, {"baby", "Very easy"}, {"easy", "Easy"}, {"medium", "Medium"},
                             {"hard", "Hard"}, {"nightmare", "Nightmare"}, {"randmed", "Mixed, easier"},
                             {"randgame", "Mixed"}, {"gamemed", "Easier than the game"},
                             {"gameskill", "Like the game"}}));
        r.push_back(Words(Var("Bot speed", cv_bot_speed, "How fast they run."),
                            {{"walk", "Walking"}, {"trainer", "Very slow"}, {"slow", "Slow"}, {"medium", "Medium"},
                             {"fast", "Fast"}, {"run", "Running"}, {"manic", "Manic"},
                             {"gamemed", "Easier than the game"}, {"gameskill", "Like the game"},
                             {"botskill", "By their skill"}}));
    }
    // for flags, posts and goals the exits are shut: the end of the rounds ends the level
    if (!Objective())
        r.push_back(Words(Var("Who ends the level", cv_exitmode,
                            "Whether the first one at an exit takes everybody along, or each goes on alone, or all have to "
                            "get there."),
                        {{"no", "Nobody"}, {"any", "The first"}, {"personal", "Each alone"}, {"all", "All together"}}));
    if (match.kind > 1)
        r.push_back(Var("Things come back after", cv_itemrespawntime, "Seconds until what was taken is there again.", 5));
    const char *const drop = "Whoever is fragged leaves the weapon behind. It lies there for half a minute.";
    const char *const aim = "Players may have their shots find targets above and below.";
    const char *const rocket = "An explosion throws the one who fired it, as in Quake.";
    if (Objective())
    {
        r.AddOffOn("Drop the weapon", drop, match.drop, 1, [](int v) { match.drop = v; });
        r.AddOffOn("Autoaim allowed", aim, match.autoaim, 0, [](int v) { match.autoaim = v; });
    }
    else
    {
        if (match.kind)
            r.push_back(Var("Drop the weapon", cv_fragsweaponfalling, drop));
        r.push_back(Var("Autoaim allowed", cv_allowautoaim, aim));
    }
    r.push_back(Var("Looking up and down", cv_allowmlook, "Players may look and aim up and down."));
    r.push_back(Var("Jumping", cv_allowjump, "Doom's levels are made without it: it opens ways that were not meant."));
    if (Objective())
        r.AddOffOn("Rocket jumps", rocket, match.rocketjump, 1, [](int v) { match.rocketjump = v; });
    else
        r.push_back(Var("Rocket jumps", cv_allowrocketjump, rocket));
    if (match.where != HERE)
    {
        r.push_back(Var("Pausing", cv_allowpause, "Anybody may pause the game for all."));
        r.push_back(Var("Hidden players", cv_hiddenplayers, "Nobody may look through the eyes of the others with F12."));
    }
    return r;
}

//---------------------------------------------------------------------------
//  Somebody else's game
//---------------------------------------------------------------------------

static const int JOIN_ROWS = 3; ///< those before the games

/// Shows who plays on this screen before we go to that game.
static void ChooseGame(const std::string &address, const std::string &name, const std::string &about,
                       const std::string &map, int room)
{
    target.there = true;
    target.address = address;
    target.name = name;
    target.about = about;
    target.map = map;
    target.room = room;
    OpenLobby();
}

static std::string AboutGame(const serverinfo_t &s)
{
    return s.kind < 0 ? "" : s.kind == serverinfo_t::CTF ? "Capture the flag" : s.kind == serverinfo_t::DOMINATION ? "Domination"
           : s.kind == serverinfo_t::ASSAULT ? "Assault" : s.kind ? "Deathmatch" : "Co-op";
}

static std::vector<Item> JoinItems()
{
    std::vector<Item> r;
    r.push_back(Choice("Look on", on_internet ? "Games that their hosts have put on the public list."
                                              : "Games on your home network.",
                       on_internet, {"This network", "The internet"}, 0, [](int v) {
                           on_internet = v != 0;
                           LookForGames();
                       }));
    r.push_back(Link("Look again", "Games that begin later show up by themselves on your network. On the internet, look again.",
                     [] { LookForGames(); }));
    r.push_back(Typed("Type an address", "Of a friend's game that is not in the list, like 192.168.0.12 or play.example.org:5029.",
                      M_JoinAddress(), 60, 2, [](const std::string &s) {
                          M_SetJoinAddress(s);
                          if (!s.empty())
                              ChooseGame(s, s, "", "", NUM_LOCALHUMANS);
                      }));
    for (const serverinfo_t *s : game.net->serverlist)
    {
        if (r.size() >= size_t(JOIN_ROWS + 6))
            break;
        const bool answered = s->maxplayers > 0;
        const int room = s->maxplayers - s->players;
        Item i = Link(answered ? s->name.c_str() : s->addr.toString().c_str(), "", [s, room] {
            if (s->mode >= 0 && s->mode != int(game.mode))
                M_Say(("That is a game of " + s->gamename + ".\nChoose it under \"Change game\" first.").c_str());
            else if (s->maxplayers > 0 && room < 1)
                M_Say("That game is full.");
            else
                ChooseGame(s->addr.hostString() + ":" + std::to_string(s->addr.port), s->name, AboutGame(*s), s->map, room);
        });
        i.verb = "Join";
        i.value = answered ? std::to_string(s->players) + " of " + std::to_string(s->maxplayers) : "...";
        r.push_back(i);
    }
    return r;
}

/// What is known about the game in the current row.
static const serverinfo_t *GameInRow()
{
    const size_t n = Top().row - JOIN_ROWS;
    return Top().row >= JOIN_ROWS && n < game.net->serverlist.size() ? game.net->serverlist[n] : NULL;
}

bool Lobby()
{
    return Menu::ModernShowing() && !Menu::Asks() && !spelling && Top().page == LOBBY;
}

int LobbyPlayers()
{
    return lobby;
}

/// The next color that nobody else has.
static void NextColor(int seat, int by)
{
    int &c = LocalPlayers[seat].color;
    for (int tries = 0; tries < MAXSKINCOLORS; tries++)
    {
        c = (c + by + MAXSKINCOLORS) % MAXSKINCOLORS;
        bool taken = false;
        for (int k = 0; k < lobby; k++)
            taken |= k != seat && LocalPlayers[k].color == c;
        if (!taken)
            break;
    }
    settings_changed = true;
}

int LobbyAdd()
{
    if (lobby >= Seats())
        return -1;
    const int seat = lobby++;
    ready[seat] = false;
    for (int k = 0; k < seat; k++)
        if (LocalPlayers[k].color == LocalPlayers[seat].color)
        {
            NextColor(seat, 1);
            break;
        }
    S_StartLocalAmbSound(sfx_menu_choose);
    return seat;
}

/// Player 1 stays, the others behind move up with all that is theirs.
static void LobbyRemove(int seat)
{
    if (seat < 1 || seat >= lobby)
        return;
    I_PadLeave(seat);
    lobby--;
    for (int k = seat; k < lobby; k++)
    {
        LocalPlayerInfo &a = LocalPlayers[k], &b = LocalPlayers[k + 1];
        std::swap(static_cast<PlayerOptions &>(a), static_cast<PlayerOptions &>(b));
        std::swap(a.crosshair, b.crosshair);
        std::swap(a.autorun, b.autorun);
        std::swap(a.pad_rumble, b.pad_rumble);
        std::swap(a.pad_gyro, b.pad_gyro);
        std::swap(a.pad_gyroturn, b.pad_gyroturn);
        std::swap(a.pad_gyrolook, b.pad_gyrolook);
        std::swap(a.pad_buttons, b.pad_buttons);
        std::swap(a.pad_turning, b.pad_turning);
        std::swap(a.pad_deadzone, b.pad_deadzone);
        ready[k] = ready[k + 1];
    }
    Top().row = min(Top().row, lobby - 1);
    settings_changed = true;
    S_StartLocalAmbSound(sfx_menu_close);
}

static void Launch()
{
    if (target.there)
    {
        SaveSettings();
        StillTitle();
        PlayAlone();
        Change(cv_splitscreen, lobby - 1);
        changed.there = true;
        if (M_JoinGameAt(target.address))
            Go(JOINING);
        return;
    }
    const MapInfo *m = MatchMap();
    if (!m)
        return;
    SaveSettings();
    StillTitle();
    PlayAlone();
    Change(cv_splitscreen, lobby - 1);
    Change(cv_bots, match.bots);
    const bool alone = match.where == HERE;
    Change(cv_publicserver, match.where == ONLINE);
    if (!alone)
    {
        Change(cv_allownewplayers, 1);
        Change(cv_maxplayers, match.room);
    }
    Change(cv_wait_players, alone || !match.wait ? 0 : lobby + match.wait);
    Change(cv_wait_timeout, 0);
    M_StartOnThisScreen(lobby, m->mapnumber, Monsters() ? match.skill : 2, !alone);
    // starting a game clears these; the level is loaded in its first tic
    Change(cv_itemrespawn, cv_itemrespawn.value);
    Change(cv_deathmatch, match.kind);
    Change(cv_exitmode, Objective() ? 1 : cv_exitmode.value); // a frag limit changes it too: put it back with the rest
    Change(cv_fraglimit, match.kind && !Objective() ? match.frags : 0);
    Change(cv_ctf, match.flags);
    Change(cv_domination, match.posts);
    Change(cv_assault, match.goals);
    if (match.goals)
    {
        Change(cv_assaultgoals, match.num_goals);
        Change(cv_assaulttake, match.work);
        Change(cv_assaultready, match.ready);
        Change(cv_assaultregroup, match.regroup);
        Change(cv_assaulttime, match.time);
        Change(cv_assaultwait, match.back);
        Change(cv_assaultarms, match.arms);
    }
    if (match.posts)
    {
        Change(cv_domscore, match.score);
        Change(cv_domposts, match.num_posts);
        Change(cv_domtake, match.take);
    }
    if (match.flags)
    {
        Change(cv_capturelimit, match.captures);
        Change(cv_flagreturn, match.floor);
    }
    Change(cv_timelimit, Minutes());
    Change(cv_teamplay, match.kind ? Teams() : 0);
    Change(cv_teamdamage, match.hurt);
    if (match.kind)
        Change(cv_nomonsters, !Monsters());
    if (Objective())
    {
        Change(cv_allowrocketjump, match.rocketjump);
        Change(cv_allowautoaim, match.autoaim);
        Change(cv_fragsweaponfalling, match.drop);
    }
    changed.there = true;
}

static void LobbyStart()
{
    int waiting = -1;
    for (int k = lobby; k-- > 0;)
        if (!ready[k])
            waiting = k;
    const bool alone = lobby < 2 && match.where == HERE && !target.there && !match.bots;
    if (waiting < 0 && !alone)
    {
        Launch();
        return;
    }
    M_Ask(alone ? "Nobody else has joined.\nStart alone?"
                    : (LocalPlayers[waiting].name + " is not ready.\nStart anyway?").c_str(),
          [](int c) {
              if (c == 'y')
                  Launch();
          });
}

static void Back();

void LobbyPress(int seat, LobbyKey key)
{
    if (seat < 0 || seat >= lobby)
        return;
    switch (key)
    {
        case LOBBY_READY:
            ready[seat] = !ready[seat];
            S_StartLocalAmbSound(sfx_menu_choose);
            break;
        case LOBBY_BACK:
            if (ready[seat])
            {
                ready[seat] = false;
                S_StartLocalAmbSound(sfx_menu_close);
            }
            else if (seat)
                LobbyRemove(seat);
            else
                Back();
            break;
        case LOBBY_START:
            // whoever starts the game is ready
            if (!ready[seat])
            {
                ready[seat] = true;
                S_StartLocalAmbSound(sfx_menu_choose);
                if (seat)
                    break;
            }
            LobbyStart();
            break;
        case LOBBY_LEFT:
        case LOBBY_RIGHT:
            if (Sided())
            {
                // as they stand on the screen: blue, either, red
                int &side = LocalPlayers[seat].side;
                const int at = side == sides::BLUE ? 0 : side == sides::RED ? 2 : 1;
                static const int order[] = {sides::BLUE, sides::EITHER, sides::RED};
                side = order[max(0, min(2, at + (key == LOBBY_LEFT ? -1 : 1)))];
            }
            else
                NextColor(seat, key == LOBBY_LEFT ? -1 : 1);
            S_StartLocalAmbSound(sfx_menu_adjust);
            break;
    }
}

static std::vector<Item> LobbyItems()
{
    std::vector<Item> r;
    for (int i = 0; i < lobby; i++)
        r.push_back(Link(LocalPlayers[i].name.c_str(), "", [i] { LobbyPress(i, LOBBY_READY); }));
    return r;
}

static std::vector<Item> HomeItems()
{
    std::vector<Item> r;
    if (InGame())
    {
        r.push_back(Link("Resume", "", [] { Menu::Close(true); }));
        Item save = Link("Save game", "", [] { Go(SAVE); }), load = Link("Load game", "", [] { Go(LOAD); });
        save.off = game.state != GameInfo::GS_LEVEL || !game.server;
        load.off = !game.server;
        r.push_back(save);
        r.push_back(load);
        if (WithOthers())
            r.push_back(Link(Look().hero, "", [] { Go(PLAYER); }));
        r.push_back(Link("Options", "", [] { Go(OPTIONS, TouchNames() ? TAB_MOUSE : -1); }));
        r.push_back(Link("Info", "", [] { Go(INFO, TouchNames() ? 1 : -1); }));
        r.push_back(Link("End game", "", [] { M_EndGame(0); }));
        r.push_back(Link("Quit game", "", [] { M_QuitDOOM(0); }));
        return r;
    }
    if (Newest() >= 0)
        r.push_back(Link("Continue", "", [] {
            const int slot = Newest();
            StillTitle();
            M_LoadSelect(slot);
        }));
    r.push_back(Link("New game",
                     game.mode == gm_hexen          ? "Pick a class, pick a skill, play."
                     : game.episodes.size() > 1 ? "Pick an episode, pick a skill, play."
                                                    : "Pick a skill and play.",
                     [] {
                         StillTitle();
                         PlayAlone();
                         M_NewGame(0);
                     }));
    r.push_back(Link("Load game", "Each with a picture of where you stopped.", [] { Go(LOAD); }));
    r.push_back(Link("Multiplayer", "Up to 8 on this screen, or join and host a network game.", [] { Go(MULTI); }));
    r.push_back(Link("Options", TouchNames() ? "Touch controls, video, sound and game." : "Controller, mouse, video, sound and game.", [] { Go(OPTIONS, TouchNames() ? TAB_MOUSE : -1); }));
    r.push_back(Link("Change game", "The game starts again with the one you choose.", [] { Go(GAMES); }));
    r.push_back(Link("Quit game", I_OnSteamDeck() ? "Back to SteamOS." : TouchNames() ? "Close the app." : "Back to the desktop.",
                     [] { M_QuitDOOM(0); }));
    return r;
}

static int overwrite_slot = 0;

static void SaveHere(int slot)
{
    const std::string map = LocalPlayers[0].info && LocalPlayers[0].info->mp ? MapTitle(LocalPlayers[0].info->mp->info)
                                                                            : "Saved game";
    M_SaveTo(slot, map.c_str());
}

static std::vector<Item> SaveItems(bool saving)
{
    std::vector<Item> r;
    for (int i = 0; i < int(saves.size()); i++)
    {
        const SaveInfo &s = saves[i];
        Item it(s.used ? s.details ? s.map : s.name : saving ? "Save here" : "Empty slot");
        if (saving)
            it.go = [i] {
                if (!saves[i].used)
                {
                    SaveHere(i);
                    return;
                }
                overwrite_slot = i;
                M_Ask(("Save over " + (saves[i].details ? saves[i].map : saves[i].name) + "?").c_str(), [](int c) {
                    if (c == 'y')
                        SaveHere(overwrite_slot);
                });
            };
        else if (!s.used)
            it.off = true;
        else if (s.details && s.mode != game.mode)
            it.go = [] { M_Say("This was saved in another game.\nStart that game to go on with it."); };
        else
            it.go = [i] {
                StillTitle();
                M_LoadSelect(i);
            };
        r.push_back(it);
    }
    return r;
}

static std::vector<Item> GameItems()
{
    std::vector<Item> r;
    for (const GameFile &g : GameList_Find())
    {
        Item i(g.name, g.info);
        i.off = !g.runs;
        i.go = [g] {
            if (g.id != GameList_RunningId())
            {
                SaveSettings();
                GameList_Switch(g.file);
                return;
            }
            GameList_Choose(g.file);
            Go(HOME);
        };
        r.push_back(i);
    }
#ifdef __ANDROID__
    r.push_back(Link("Add games", "Choose WAD files on this device.", [] {
        SaveSettings();
        I_AndroidAddGames();
    }));
    return r;
#endif
    r.push_back(Link("Add games", "Where to put them.", [] {
        M_Say("Games from Steam are found by themselves.\nPut other IWAD files, doom2.wad for example, in the folder of "
              "Doom Legacy. They show here the next time it starts.");
    }));
    return r;
}

static int NumTabs(Page p);

static std::vector<Item> Items()
{
    const Place &t = Top();
    std::vector<Item> r;
    switch (t.page)
    {
        case HOME: return HomeItems();
        case LOAD: return SaveItems(false);
        case SAVE: return SaveItems(true);
        case GAMES: return GameItems();
        case OPTIONS: return OptionItems(t.tab);
        case BUTTONS: return ButtonItems(t.tab);
        case GRAPHICS: return GraphicsItems(t.tab);
        case DEFERRED: return GraphicsItems(NUM_GFX_TABS);
        case PLAYER: return PlayerItems(t.tab);
        case MULTI: return MultiItems();
        case KIND: return KindItems();
        case MATCH: return MatchItems(t.tab);
        case JOIN: return JoinItems();
        case RULES: return RuleItems();
        case SPEED: return SpeedItems();
        case JOINING: return {Link("Cancel", "", [] { Back(); })};
        case LOBBY: return LobbyItems();
        case EPISODE:
            for (int i = 0; i < int(game.episodes.size()) && i < 10; i++)
            {
                Item e = Link(game.episodes[i]->name.c_str(), "", [i] { M_Episode(i); });
                e.off = !game.episodes[i]->active;
                r.push_back(e);
            }
            break;
        case CLASS:
            r.push_back(Link("Fighter", "Strong and fast, best up close.", [] { M_Class(0); }));
            r.push_back(Link("Cleric", "A bit of steel, a bit of magic.", [] { M_Class(1); }));
            r.push_back(Link("Mage", "Weak armour, and spells from far away.", [] { M_Class(2); }));
            break;
        case SKILL:
            for (int i = 0; i < 5; i++)
                r.push_back(Link(SkillName(i).c_str(), "", [i] { M_ChooseSkill(i); }));
            break;
        case INFO:
            r.push_back(Classic("Original help", "", CP_HELP));
            break;
        default:
            break;
    }
    return r;
}

/// Cards stand in rows of this many; 1 is a list.
static int Columns()
{
    switch (Top().page)
    {
        case LOAD:
        case SAVE:
        case CLASS: return 3;
        case KIND: return 3; // below the first two
        case GAMES: return GameList_Find().size() < 10 ? 5 : 6; // and one to add more
        case LOBBY:
        {
            int cols = 0, rows = 0;
            SplitGrid(lobby, cols, rows);
            return cols;
        }
        case EPISODE: return game.episodes.size() <= 5 ? max<int>(1, game.episodes.size()) : 5;
        default: return 1;
    }
}

static int NumTabs(Page p)
{
    switch (p)
    {
        case OPTIONS: return NUM_TABS;
        case PLAYER:
            for (const Place &p : path)
                if (p.page == LOBBY)
                    return lobby;
            return InGame() ? cv_splitscreen.value + 1 : int(NUM_LOCALHUMANS);
        case INFO:
        case BUTTONS: return 3;
        case GRAPHICS: return NUM_GFX_TABS;
        case MATCH: return match.where == HERE ? 1 : 2;
        default: return 1;
    }
}

//===========================================================================
//  Names
//===========================================================================

std::string MapTitle(const MapInfo *m)
{
    if (!m)
        return "";
    if (m->own_flags || m->own_goals)
        return m->nicename;
    std::string name = m->nicename, lump = m->lumpname;
    // Doom II says "level 1: entryway"
    const std::string level = "level ";
    size_t at = 0;
    while (at < level.size() && at < name.size() && tolower(byte(name[at])) == level[at])
        at++;
    const size_t number = at;
    if (at == level.size())
        while (at < name.size() && isdigit(byte(name[at])))
            at++;
    if (at > number && !name.compare(at, 2, ": "))
    {
        name.erase(0, at + 2);
        for (size_t i = 0; i < name.size(); i++)
            if (!i || name[i - 1] == ' ')
                name[i] = char(toupper(byte(name[i])));
    }
    for (char &c : lump)
        c = char(toupper(byte(c)));
    // many are called "E1M1: Hangar" already
    if (name.empty() || !strncasecmp(name.c_str(), lump.c_str(), lump.size()))
        return name.empty() ? lump : name;
    return lump.empty() ? name : lump + ": " + name;
}

/// Words in capitals are for the old lettering.
static std::string Plain(std::string s)
{
    bool lower = false;
    for (char c : s)
        lower = lower || islower(byte(c));
    if (!lower)
        for (size_t i = 1; i < s.size(); i++)
            if (isalpha(byte(s[i - 1])) || s[i - 1] == '\'')
                s[i] = char(tolower(byte(s[i])));
    return s;
}

std::string SkillName(int skill)
{
    const char *s = M_SkillText(max(0, min(4, skill)));
    return s ? Plain(s) : "";
}

/// What the names of the buttons are for, as in the values of menubuttons.
enum Hands
{
    UNKNOWN,
    PAD,
    KEYS,
    FINGERS
};
static Hands used = UNKNOWN;

void UsedPad(bool pad)
{
    used = pad ? PAD : KEYS;
}

void UsedTouch()
{
    used = FINGERS;
}

static Hands Using()
{
    if (cv_menubuttons.value)
        return Hands(cv_menubuttons.value);
    if (used != UNKNOWN)
        return used;
#ifdef __ANDROID__
    return FINGERS;
#else
    return I_OnSteamDeck() ? PAD : KEYS;
#endif
}

bool PadNames()
{
    return Using() == PAD;
}

bool TouchNames()
{
    return Using() == FINGERS;
}

/// The names of the pages of Options.  Fingers get a page in the place of the mouse's.
static std::vector<std::string> OptionTabs()
{
    return {"Controller", TouchNames() ? "Touch" : "Mouse", "Video", "Sound", "Game", "Menus", "More"};
}

std::string AnyButton()
{
    return TouchNames() ? "Tap the screen" : PadNames() ? "Press any button" : "Press any key";
}

std::string Describe()
{
    static const char *const names[] = {"", "Home", "Which episode?", "Choose your class", "Choose your skill",
                                        "Load game", "Save game", "Options", "Multiplayer", "Player", "Info", "Which game?",
                                        "Play on this screen", "Who is playing?", "Change buttons",
                                        "Video", "Deferred lighting", "What will you play?", "Join a game", "Joining", "More rules", "What effects cost"};
    const Place &t = Top();
    std::string s = t.page == HOME ? InGame() ? "Paused" : "Main menu" : names[t.page];
    if (t.page == OPTIONS)
        s += ": " + OptionTabs().at(t.tab);
    else if (t.page == MATCH)
        s = std::string(WHERE[match.where]) +
            (t.tab ? ": Network" : match.flags ? ": Capture the flag" : match.posts ? ": Domination" : match.goals ? ": Assault" : match.kind ? ": Deathmatch" : ": Co-op");
    else if (t.page == GRAPHICS)
        s += std::string(": ") + GFX_NAMES[t.tab];
    else if (t.page == PLAYER || t.page == BUTTONS)
        s += " " + std::to_string(t.tab + 1);
    const std::vector<Item> items = Items();
    if (t.page == LOBBY)
        for (int i = 0; i < lobby; i++)
            s += " " + std::to_string(i + 1) + (Sided() && LocalPlayers[i].side ? LocalPlayers[i].side == sides::BLUE ? "b" : "r" : "") +
                 (ready[i] ? "+" : "-");
    if (t.row < int(items.size()))
    {
        s += " / " + items[t.row].name;
        if (!items[t.row].value.empty())
            s += " = " + items[t.row].value;
    }
    return s;
}

//===========================================================================
//  Drawing
//===========================================================================

struct Hint
{
    std::string button, what;
    int key;
};
static void HintBar(const std::vector<Hint> &hints);

/// Something the mouse can point at.
struct Spot
{
    float x, y, w, h;
    int row; ///< makes this row the current one, -1 none
    int key; ///< what a click does
};

static std::vector<Spot> spots;
static float left_edge = 0; ///< of a 1280 wide page in the middle of the screen
static float mouse_x = -1, mouse_y = -1;

static void AddSpot(float x, float y, float w, float h, int row, int key)
{
    spots.push_back(Spot{x, y, w, h, row, key});
}

static int Tics()
{
    return int(I_GetTics());
}

/// Canvas units of the bar at the bottom.  A finger needs more room than a mouse.
static float HintH()
{
    return TouchNames() ? 84 : 56;
}

static float AtX(float x)
{
    // The old pages were laid out on a 1280-wide card.  Stretch that card across the screen.
    return left_edge + x * canvas::Width() / 1280.0f;
}

static float PageX(float x)
{
    return x * canvas::Width() / 1280.0f;
}

void Panel(float x, float y, float w, float h, float alpha)
{
    const Theme &t = Look();
    canvas::Fill(x, y, w, h, t.panel, alpha);
    canvas::Frame(x, y, w, h, 3, Rgb{95, 80, 70}, Rgb{20, 12, 9});
}

/// The bar behind the current row.
void Chosen(float x, float y, float w, float h, bool fade)
{
    const Theme &t = Look();
    if (fade)
    {
        canvas::Shade(x, y, w, h, t.a, 1, 0.1f);
        canvas::Shade(x, y, w, 2, t.hi, 1, 0);
        canvas::Shade(x, y + h - 2, w, 2, t.dk, 1, 0);
    }
    else
    {
        canvas::Fill(x, y, w, h, t.b);
        canvas::Shade(x, y, w, h, t.a, 1, 0.55f);
        canvas::Fill(x, y, w, 2, t.hi);
        canvas::Fill(x, y + h - 2, w, 2, t.dk);
    }
}

static void Bright(Rgb &c)
{
    c.r = byte(min(255, c.r + 40));
    c.g = byte(min(255, c.g + 40));
    c.b = byte(min(255, c.b + 40));
}

/// Text cut off at a width.
void Fit(canvas::Font f, float size, float x, float y, float w, Rgb c, std::string s)
{
    if (canvas::TextWidth(f, size, s) > w)
    {
        while (s.size() > 1 && canvas::TextWidth(f, size, s + "...") > w)
            s.resize(s.size() - 1);
        s += "...";
    }
    canvas::Text(f, size, x, y, c, s);
}

void Centred(canvas::Font f, float size, float mid, float y, Rgb c, const std::string &s)
{
    canvas::Text(f, size, mid - canvas::TextWidth(f, size, s) / 2, y, c, s);
}

static float Paragraph(float size, float x, float y, float w, Rgb c, const std::string &s)
{
    for (const std::string &line : canvas::Wrap(BODY, size, w, s))
    {
        canvas::Text(BODY, size, x, y, c, line);
        y += size * 1.35f;
    }
    return y;
}

static void Title(const std::string &s)
{
    const float W = canvas::Width();
    canvas::Fill(0, 0, W, 60, Look().panel, 0.92f);
    canvas::Fill(0, 59, W, 1, Rgb{110, 91, 77});
    canvas::Text(HEAD, 34, 40, 30, Look().title, s);
}

static Material *Find(const char *name)
{
    return fc.FindNumForName(name) >= 0 ? materials.Get(name) : NULL;
}

/// The skull, or the arrow of Heretic and Hexen.
static void Pointer(float x, float y)
{
    const bool raven = game.mode >= gm_heretic;
    const bool lit = (Tics() / 8) & 1;
    Material *m = Find(raven ? (lit ? "M_SLCTR1" : "M_SLCTR2") : (lit ? "M_SKULL1" : "M_SKULL2"));
    if (!m)
        return;
    const float k = 40 / m->worldheight;
    canvas::Picture(m, x + 24 - m->worldwidth * k / 2, y - 20, m->worldwidth * k, 40);
}

/// The big list of the title and pause menus.
static void BigList(const std::vector<Item> &items, float y, float pitch, float size, float w)
{
    const Theme &t = Look();
    const int row = Top().row;
    for (int i = 0; i < int(items.size()); i++, y += pitch)
    {
        const bool on = i == row;
        if (on)
        {
            Chosen(AtX(56), y, w, pitch - 8, true);
            Pointer(AtX(62), y + (pitch - 8) / 2);
        }
        Rgb c = on ? WHITE : t.list;
        if (items.at(std::size_t(i)).off)
            c = Rgb{110, 92, 84};
        canvas::Text(HEAD, size, AtX(132), y + (pitch - 8) / 2, c, items.at(std::size_t(i)).name);
        AddSpot(AtX(56), y, w, pitch - 8, i, KEY_ENTER);
    }
}

static void Bars(float x, float y, float part, int steps, float w = 9)
{
    const Theme &t = Look();
    for (int k = 0; k < steps; k++)
        canvas::Fill(x + k * (w + 3), y - 11, w, 22, t.accent, k < int(part * steps + 0.5f) ? 1 : 0.2f);
}

static void Meter(float x, float y, float w, const std::string &name, float part)
{
    canvas::Text(BODY, 23, x, y, PAPER, name);
    Bars(x + w - 12 * 15, y, part, 12, 12);
}

/// Tabs along the top, the shoulder buttons at their ends.
static void Tabs(const std::vector<std::string> &names)
{
    const Theme &t = Look();
    const int now = Top().tab;
    const bool pad = PadNames();
    const bool touch = TouchNames();
    const std::string l = pad ? I_PadButtonName(padextras::L1) : touch ? "\xe2\x80\xb9" : "Q",
                      r = pad ? I_PadButtonName(padextras::R1) : touch ? "\xe2\x80\xba" : "E";
    const float left = 40, right = canvas::Width() - 40;
    for (int i = 0; i < 2; i++)
    {
        const float x = i ? right - 50 : left;
        canvas::Fill(x, 108, 50, 44, Rgb{14, 10, 9});
        canvas::Frame(x, 108, 50, 44, 2, Rgb{95, 80, 70}, Rgb{60, 48, 42});
        Centred(BODY, 22, x + 25, 130, WHITE, i ? r : l);
        AddSpot(x, 108, 50, 44, -1, i ? KEY_PGDN : KEY_PGUP);
    }
    const float tab0 = left + 56;
    const float w = (right - 56 - tab0) / names.size();
    for (int i = 0; i < int(names.size()); i++)
    {
        const float x = tab0 + i * w;
        if (i == now)
            Chosen(x, 102, w - 4, 56, false);
        else
            canvas::Fill(x, 102, w - 4, 56, t.panel, 0.8f);
        std::string s = names[i];
        while (s.size() > 3 && canvas::TextWidth(BODY, 25, s) > w - 16)
            s.resize(s.size() - 1);
        Centred(BODY, 25, x + (w - 4) / 2, 130, i == now ? WHITE : PAPER, s);
        AddSpot(x, 102, w - 4, 56, -1, -1 - i); // a tab of its own
    }
}

/// Rows with a name on the left and a value between two arrows on the right.
static void Rows(const std::vector<Item> &items)
{
    const Theme &t = Look();
    const float x = AtX(56), w = AtX(756) - x, room = canvas::Height() - HintH() - 176;
    const int n = int(items.size());
    const float pitch = min(66.0f, room / max(1, n)), h = pitch - 4; // nine rows are a little lower
    float y = 176;
    for (int i = 0; i < n; i++, y += pitch)
    {
        const Item &it = items[i];
        const bool on = i == Top().row;
        if (on)
            Chosen(x, y, w, h, false);
        else
            canvas::Fill(x, y, w, h, t.panel, 0.8f);
        AddSpot(x, y, w, h, i, KEY_ENTER);
        const float mid = y + h / 2;
        const Rgb name = it.off ? Rgb{130, 112, 100} : on ? WHITE : PAPER;
        Fit(BODY, 26, x + 20, mid, it.step || !it.value.empty() ? 330 : 620, name, it.name);
        if (!it.step)
        {
            canvas::Text(BODY, 26, x + w - 38, mid, t.accent, "\xe2\x80\xba");
            if (!it.value.empty())
                Fit(BODY, 26, x + max(372.0f, 650 - canvas::TextWidth(BODY, 26, it.value)), mid, 278,
                    it.off ? Rgb{130, 112, 100} : on ? WHITE : t.accent, it.value);
            continue;
        }
        const Rgb arrow = on ? WHITE : t.list, value = it.off ? Rgb{130, 112, 100} : on ? WHITE : t.accent;
        const float vx = x + 372, vw = 328;
        if (!it.off)
        {
            canvas::Text(BODY, 34, vx + 14, mid - 3, arrow, "\xe2\x80\xb9");
            canvas::Text(BODY, 34, vx + vw - 30, mid - 3, arrow, "\xe2\x80\xba");
            AddSpot(vx, y, 60, h, i, KEY_LEFTARROW);
            AddSpot(vx + vw - 60, y, 60, h, i, KEY_RIGHTARROW);
        }
        const float middle = vx + vw / 2;
        if (it.swatch >= 0)
        {
            const int in_row = (MAXSKINCOLORS + 1) / 2; // two rows
            for (int k = 0; k < MAXSKINCOLORS; k++)
            {
                const padextras::Rgb c = padextras::Light(k);
                const float sx = middle - in_row * 11 + k % in_row * 22, sy = mid - 18 + k / in_row * 19;
                if (k == it.swatch)
                    canvas::Fill(sx - 3, sy - 3, 24, 23, WHITE);
                canvas::Fill(sx, sy, 18, 17, Rgb{c.r, c.g, c.b});
            }
        }
        else if (it.part >= 0)
        {
            Bars(vx + 58, mid, it.part, 12);
            canvas::Text(BODY, 26, vx + vw - 48 - canvas::TextWidth(BODY, 26, it.value), mid, value, it.value);
        }
        else
        {
            std::string s = it.value;
            while (s.size() > 3 && canvas::TextWidth(BODY, 26, s) > vw - 90)
                s.resize(s.size() - 1);
            Centred(BODY, 26, middle, mid, value, s);
        }
    }
}

/// What the current row is about.
static void HelpBox(const std::vector<Item> &items, float y, float h)
{
    if (Top().row >= int(items.size()))
        return;
    const Item &it = items[Top().row];
    const float w = canvas::Width() - AtX(780) - 40, x = canvas::Width() - 40 - w;
    Panel(x, y, w, h);
    Fit(HEAD, 28, x + 24, y + 38, w - 48, Look().title, it.name);
    float at = Paragraph(24, x + 24, y + 82, w - 48, PAPER, it.help);
    at += 8;
    if (!it.console.empty())
    {
        canvas::Text(BODY, 20, x + 24, at, DIM, "Console: " + it.console);
        at += 27;
    }
    if (!it.standard.empty())
        canvas::Text(BODY, 20, x + 24, at, DIM, "Default: " + it.standard);
}

static void SideBox(const std::vector<Item> &items)
{
    HelpBox(items, 176, 262);
}

static void DrawSpeed(const std::vector<Item> &items)
{
    Title("What effects cost");
    Rows(items);
    SideBox(items);
    if (!speed::Done())
        return;
    const float x = AtX(780), y = 470, w = 444, ms = speed::Current();
    Panel(x, y, w, 176);
    const bool fits = ms <= 1000.0f / aim_fps;
    char line[80]{};
    snprintf(line, sizeof(line), "About %d FPS", int(1000 / max(ms, 0.1f)));
    Fit(HEAD, 28, x + 24, y + 38, w - 48, fits ? Look().title : Look().accent, line);
    snprintf(line, sizeof(line), "%.1f ms for a picture as it is set now,", ms);
    canvas::Text(BODY, 24, x + 24, y + 82, PAPER, line);
    snprintf(line, sizeof(line), "%.1f ms without any effect.", speed::Plain());
    canvas::Text(BODY, 24, x + 24, y + 112, PAPER, line);
    canvas::Text(BODY, 20, x + 24, y + 146, DIM, "Measured where you stand.");
}

/// The player, walking on the spot.
static void DrawHero(int player, float x, float y, float w, float h)
{
    const LocalPlayerInfo &p = LocalPlayers[player];
    DrawMarine(p.ptype, p.info ? p.info->Color() : Lobby() ? LobbyColor(player) : p.color, x, y, w, h);
}

void DrawMarine(int ptype, int color, float x, float y, float w, float h, int turn)
{
    // each kind walks by itself: there can be several on one page
    struct Walker
    {
        std::unique_ptr<spritepres_t> pres;
        int last;
        float wide, high; // room for its largest picture, so that its size does not change as it walks
    };
    static std::map<int, Walker> walkers;
    const std::vector<int> &types = M_PawnTypes();
    const int type = ptype >= 0 ? ptype : types.empty() ? 0 : types[0];
    Walker &walker = walkers[type];
    const int now = M_WalkTics();
    if (!walker.pres)
    {
        walker.pres.reset(new spritepres_t(pawn_aid[type]));
        walker.pres->SetAnim(presentation_t::Run);
        walker.last = now;
        walker.wide = 60, walker.high = 1; // the size of the marine, unless it is larger
        for (int n = 0; n < 40; n++, walker.pres->Update(1))
        {
            const spriteframe_t *f = walker.pres->GetFrame();
            if (!f || !f->tex[0])
                continue;
            const Material *m = f->tex[0];
            walker.wide = max(walker.wide, 2 * max(float(m->leftoffs), m->worldwidth - m->leftoffs));
            walker.high = max(walker.high, m->worldheight);
        }
    }
    spritepres_t *const pres = walker.pres.get();
    for (int n = min(8, now - walker.last); n > 0; n--)
        pres->Update(1);
    walker.last = now;
    spriteframe_t *f = pres->GetFrame();
    if (!f || !f->tex[turn])
        return;
    Material *m = f->tex[turn];
    // feet on one line, whatever the frame
    const float k = min(min(h / 74, w / walker.wide), (h - 14) / walker.high);
    const byte *remap = R_PlayerTranslation(color, pawn_aid[type]->pclass, false, pres->SpriteName());
    canvas::Picture(m, x + w / 2 - m->leftoffs * k, y + h - 14 - m->worldheight * k, m->worldwidth * k,
                    m->worldheight * k, remap, f->flip[turn]);
}

static void Card(float x, float y, float w, float h, bool on)
{
    if (on)
    {
        canvas::Fill(x - 4, y - 4, w + 8, h + 8, MARK);
        Chosen(x, y, w, h, false);
    }
    else
        Panel(x, y, w, h);
}

static std::vector<byte> LumpBytes(const char *name)
{
    const int lump = fc.FindNumForName(name);
    std::vector<byte> r(lump < 0 ? 0 : fc.LumpLength(lump));
    if (!r.empty())
        fc.ReadLumpHeader(lump, r.data(), unsigned(r.size()));
    return r;
}

/// The middle of a picture, in the shape of a box.
static canvas::Bitmap Cut(const canvas::Bitmap &b, float shape)
{
    canvas::Bitmap r;
    r.w = max(1, min(b.w, int(b.h * shape)));
    r.h = max(1, min(b.h, int(b.w / shape)));
    const int left = (b.w - r.w) / 2, top = (b.h - r.h) / 2;
    for (int y = 0; y < r.h; y++)
    {
        const byte *s = &b.rgb[(size_t(top + y) * b.w + left) * 3];
        r.rgb.insert(r.rgb.end(), s, s + r.w * 3);
    }
    return r;
}

/// The map that is shown between the levels of an episode, unless others have the same picture
/// (Freedoom has a plain wall there): that says nothing about the episode.
static bool OwnMap(int episode, canvas::Bitmap &b)
{
    const MapInfo *m = game.episodes[episode]->minfo;
    if (!m || m->interpic.empty() || !strcasecmp(m->interpic.c_str(), "INTERPIC"))
        return false;
    const std::vector<byte> mine = LumpBytes(m->interpic.c_str());
    int same = 0;
    for (int i = 0; i < int(game.episodes.size()); i++)
        if (i != episode && game.episodes[i]->minfo && mine == LumpBytes(game.episodes[i]->minfo->interpic.c_str()))
        {
            same++;
            if (i < episode)
                return false; // The Ultimate Doom names the map of its first episode for the fourth too
        }
    if (same && same + 1 == int(game.episodes.size()))
        return false;
    return GameList_Decode(mine, LumpBytes("PLAYPAL"), b.w, b.h, b.rgb);
}

/// An episode without a map in a game where others have one, such as the fourth of Doom: its levels
/// from above, in the order they are played, with a road from one to the next.
static bool DrawnMap(int episode, canvas::Bitmap &b)
{
    const MapInfo *first = game.episodes[episode]->minfo;
    if (!first || first->lumpname.size() != 4 || first->lumpname[2] != 'M')
        return false;
    bool others = false;
    for (int i = 0; i < int(game.episodes.size()) && !others; i++)
    {
        canvas::Bitmap map;
        others = i != episode && OwnMap(i, map);
    }
    if (!others)
        return false;

    b.w = 400; // about the shape of a card
    b.h = 400;
    b.rgb.assign(size_t(b.w) * b.h * 3, 0);
    const std::vector<byte> palette = LumpBytes("PLAYPAL");
    std::vector<byte> ground;
    for (const char *flat : {"FLOOR6_1", "FLAT516", "FLOOR04"}) // red rock of Doom, stone of Heretic
        if (ground.size() < 64 * 64)
            ground = LumpBytes(flat);
    if (ground.size() >= 64 * 64 && palette.size() >= 768)
        for (int y = 0; y < b.h; y++)
            for (int x = 0; x < b.w; x++)
                for (int k = 0; k < 3; k++)
                    b.rgb[(size_t(y) * b.w + x) * 3 + k] =
                        byte(palette[ground[(y / 2 & 63) * 64 + (x / 2 & 63)] * 3 + k] * 2 / 5);

    auto line = [&b](float x0, float y0, float x1, float y1, int thick, int red, int green, int blue) {
        const int n = int(max(fabsf(x1 - x0), fabsf(y1 - y0))) + 1;
        for (int i = 0; i <= n; i++)
            for (int dy = 0; dy < thick; dy++)
                for (int dx = 0; dx < thick; dx++)
                {
                    const int x = int(x0 + (x1 - x0) * i / n) + dx, y = int(y0 + (y1 - y0) * i / n) + dy;
                    if (x < 0 || y < 0 || x >= b.w || y >= b.h)
                        continue;
                    byte *p = &b.rgb[(size_t(y) * b.w + x) * 3];
                    p[0] = byte(red);
                    p[1] = byte(green);
                    p[2] = byte(blue);
                }
    };

    // the first eight on a road that winds from the bottom to the top, the secret one beside it
    static const float place[9][2] = {{70, 332},  {198, 336}, {328, 328}, {332, 200}, {202, 204},
                                      {72, 196},  {70, 68},   {200, 64},  {330, 70}};
    std::string name = first->lumpname;
    bool there[9]{};
    for (int m = 0; m < 9; m++)
    {
        name[3] = char('1' + m);
        there[m] = fc.FindNumForName(name.c_str()) >= 0;
    }
    for (int m = 0; m < 7; m++)
        if (there[m] && there[m + 1])
            line(place[m][0], place[m][1], place[m + 1][0], place[m + 1][1], 4, 90, 30, 20);
    for (int m = 0; m < 9; m++)
    {
        if (!there[m])
            continue;
        name[3] = char('1' + m);
        const int lump = fc.FindNumForName(name.c_str());
        auto bytes = [lump](int k) {
            std::vector<byte> r(fc.LumpLength(lump + k));
            if (!r.empty())
                fc.ReadLumpHeader(lump + k, r.data(), unsigned(r.size()));
            return r;
        };
        const std::vector<byte> lines = bytes(2), points = bytes(4); // LINEDEFS, VERTEXES
        auto number = [](const std::vector<byte> &v, size_t i) { return int16_t(v[i] | v[i + 1] << 8); };
        const size_t np = points.size() / 4, nl = lines.size() / 14;
        if (!np || !nl)
            continue;
        int lo[2] = {32767, 32767}, hi[2] = {-32768, -32768};
        for (size_t i = 0; i < np; i++)
            for (int k = 0; k < 2; k++)
            {
                lo[k] = min(lo[k], int(number(points, i * 4 + k * 2)));
                hi[k] = max(hi[k], int(number(points, i * 4 + k * 2)));
            }
        const float scale = min(112.0f / max(1, hi[0] - lo[0]), 112.0f / max(1, hi[1] - lo[1]));
        for (int walls = 0; walls < 2; walls++) // the outer walls over the steps
            for (size_t i = 0; i < nl; i++)
            {
                const size_t from = uint16_t(number(lines, i * 14)), to = uint16_t(number(lines, i * 14 + 2));
                if (from >= np || to >= np || walls == (number(lines, i * 14 + 4) >> 2 & 1))
                    continue; // bit 2: there is something behind it
                float at[4]{};
                for (int e = 0; e < 2; e++)
                {
                    const size_t p = (e ? to : from) * 4;
                    at[e * 2] = place[m][0] + (number(points, p) - (lo[0] + hi[0]) / 2) * scale;
                    at[e * 2 + 1] = place[m][1] - (number(points, p + 2) - (lo[1] + hi[1]) / 2) * scale;
                }
                if (walls)
                    line(at[0], at[1], at[2], at[3], 2, 235, 180, 110);
                else
                    line(at[0], at[1], at[2], at[3], 1, 130, 80, 50);
            }
    }
    return true;
}

/// The picture on the card of an episode: that map, or one drawn from the levels, or else a view of
/// where the episode starts.
static void EpisodePicture(int episode, bool there, float x, float y, float w, float h)
{
    struct Card
    {
        bool looked = false;
        canvas::Bitmap whole, cut;
    };
    static std::vector<Card> cards;
    if (int(cards.size()) != int(game.episodes.size()))
        cards.resize(game.episodes.size());
    Card &c = cards[episode];
    if (!c.looked)
    {
        c.looked = true;
        if (!OwnMap(episode, c.whole) && there)
            DrawnMap(episode, c.whole);
    }
    bool failed = !there;
    if (!c.whole.w && there)
        if (const canvas::Bitmap *view = Scenery_Picture(game.episodes[episode]->minfo, failed))
            c.whole = *view;
    if (c.whole.w && !c.cut.w)
        c.cut = Cut(c.whole, w / h);
    if (c.cut.w)
        canvas::Picture(c.cut, x, y, w, h);
    else if (failed)
        canvas::Picture(Find(game.mode >= gm_heretic ? "TITLE" : "TITLEPIC"), x, y, w, h);
    else
        canvas::Fill(x, y, w, h, BLACK, 0.6f); // it is there in a moment
}

static void DrawEpisodes(const std::vector<Item> &items)
{
    Title("Which episode?");
    const int n = int(items.size()), cols = Columns(), lines = (n + cols - 1) / cols;
    const float w = (1168 - 20 * (cols - 1)) / float(cols), h = lines > 1 ? 270 : 500;
    const float ph = lines > 1 ? 130 : 300;
    for (int i = 0; i < n; i++)
    {
        const bool on = i == Top().row;
        const float cw = min(w, 380.0f), x = AtX(56) + i % cols * (cw + 20), y = 130 + i / cols * (h + 20);
        Card(x, y, cw, h, on);
        const MapInfo *m = game.episodes[i]->minfo;
        EpisodePicture(i, !items[i].off, x + 3, y + 3, cw - 6, ph);
        if (!on)
            canvas::Fill(x + 3, y + 3, cw - 6, ph, BLACK, 0.35f);
        float at = y + ph + 34;
        for (const std::string &line : canvas::Wrap(HEAD, 25, cw - 32, game.episodes[i]->name))
        {
            canvas::Text(HEAD, 25, x + 16, at, on ? WHITE : items[i].off ? DIM : Look().title, line);
            at += 30;
        }
        if (lines == 1)
            Paragraph(21, x + 16, at + 6, cw - 32, on ? WHITE : PAPER,
                      items[i].off ? "Not in your copy of the game." : "Starts in " + MapTitle(m) + ".");
        AddSpot(x, y, cw, h, i, KEY_ENTER);
    }
}

static void DrawGames(const std::vector<Item> &items)
{
    struct Cover
    {
        bool there = false;
        canvas::Bitmap picture;
    };
    static std::vector<Cover> covers;
    const std::vector<GameFile> &games = GameList_Find();
    if (covers.empty())
    {
        covers.resize(games.size());
        for (size_t i = 0; i < games.size(); i++)
        {
            canvas::Bitmap &b = covers[i].picture;
            covers[i].there = GameList_TitlePicture(games[i].file, b.w, b.h, b.rgb);
        }
    }

    Title("Which game?");
    const int cols = Columns();
    const float w = (1168 - 16 * (cols - 1)) / float(cols), ph = (w - 6) * 0.625f, h = 284;
    for (int i = 0; i < int(items.size()); i++)
    {
        const bool on = i == Top().row, game_card = i < int(games.size());
        const float x = AtX(56) + i % cols * (w + 16), y = 118 + i / cols * (h + 16);
        Card(x, y, w, h, on);
        if (game_card && covers[i].there)
            canvas::Picture(covers[i].picture, x + 3, y + 3, w - 6, ph);
        else
            canvas::Fill(x + 3, y + 3, w - 6, ph, BLACK, 0.5f);
        if (!game_card)
        {
            canvas::Fill(x + w / 2 - 30, y + ph / 2 - 2, 60, 10, Look().accent);
            canvas::Fill(x + w / 2 - 5, y + ph / 2 - 27, 10, 60, Look().accent);
        }
        if (!on)
            canvas::Fill(x + 3, y + 3, w - 6, ph, BLACK, items[i].off ? 0.7f : 0.25f);
        float at = y + ph + 28;
        for (const std::string &line : canvas::Wrap(HEAD, 23, w - 28, items[i].name))
        {
            canvas::Text(HEAD, 23, x + 14, at, on ? WHITE : items[i].off ? DIM : Look().title, line);
            at += 27;
        }
        Paragraph(20, x + 14, at + 2, w - 28, on ? WHITE : PAPER, items[i].help);
        if (game_card && games[i].id == GameList_RunningId())
        {
            const float tw = canvas::TextWidth(BODY, 20, "Playing") + 20;
            canvas::Fill(x + w - tw - 8, y + 8, tw, 32, Look().hi);
            Centred(BODY, 20, x + w - tw / 2 - 8, y + 24, WHITE, "Playing");
        }
        AddSpot(x, y, w, h, i, KEY_ENTER);
    }
}

static void DrawClasses(const std::vector<Item> &items)
{
    static const char *const box[3] = {"M_FBOX", "M_CBOX", "M_MBOX"}, *const walk[3] = {"M_FWALK1", "M_CWALK1",
                                                                                        "M_MWALK1"};
    Title("Choose your class");
    for (int i = 0; i < 3; i++)
    {
        const bool on = i == Top().row;
        const float w = 376, x = AtX(56) + i * (w + 20), y = 130;
        Card(x, y, w, 540, on);
        const float k = 3.1f; // the box is 112 by 136
        if (Material *m = Find(box[i]))
            canvas::Picture(m, x + (w - m->worldwidth * k) / 2, y + 12, m->worldwidth * k, m->worldheight * k - 20);
        const int lump = fc.FindNumForName(walk[i]);
        if (lump >= 0)
        {
            Material *m = materials.GetLumpnum(lump + (on ? (Tics() / 8) & 3 : 0));
            canvas::Picture(m, x + (w - m->worldwidth * k) / 2, y + 12 + 12 * k, m->worldwidth * k,
                            m->worldheight * k - 12);
        }
        canvas::Text(HEAD, 32, x + 20, y + 446, on ? WHITE : Look().title, items[i].name);
        Paragraph(23, x + 20, y + 486, w - 40, on ? WHITE : PAPER, items[i].help);
        AddSpot(x, y, w, 540, i, KEY_ENTER);
    }
}

static void DrawSkills(const std::vector<Item> &items)
{
    Title("Choose your skill");
    BigList(items, 170, 70, game.mode >= gm_heretic ? 26 : 31, 690);
    static const struct
    {
        const char *text;
        int monsters, damage, ammo;
    } info[5] = {{"The fewest monsters. You take half damage and find twice the ammunition.", 2, 1, 4},
                 {"The fewest monsters, with normal damage and ammunition.", 2, 2, 2},
                 {"The game as it is meant to be played the first time.", 3, 2, 2},
                 {"Every monster the level has.", 5, 2, 2},
                 {"Every monster, faster, and they come back from the dead. Twice the ammunition.", 6, 2, 4}};
    const int s = max(0, min(4, Top().row));
    const float x = AtX(776), y = 170, w = 448;
    Panel(x, y, w, 330);
    Fit(HEAD, 26, x + 24, y + 38, w - 48, Look().title, items[s].name);
    Paragraph(24, x + 24, y + 82, w - 48, PAPER, info[s].text);
    const char *const names[3] = {"Monsters", "Damage", "Ammunition"};
    const int values[3] = {info[s].monsters, info[s].damage, info[s].ammo};
    for (int i = 0; i < 3; i++)
    {
        canvas::Text(BODY, 24, x + 24, y + 216 + i * 40, PAPER, names[i]);
        Bars(x + 220, y + 216 + i * 40, values[i] / 6.0f, 6, 28);
    }
}

std::string Clock(int seconds)
{
    char s[32]{};
    if (seconds >= 3600)
        snprintf(s, sizeof(s), "%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
    else
        snprintf(s, sizeof(s), "%d:%02d", seconds / 60, seconds % 60);
    return s;
}

static void DrawSaves(const std::vector<Item> &items, bool saving)
{
    Title(saving ? "Save game" : "Load game");
    for (int i = 0; i < int(items.size()); i++)
    {
        const bool on = i == Top().row;
        SaveInfo &s = saves[i];
        const float w = 376, h = 288, x = AtX(56) + i % 3 * (w + 20), y = 108 + i / 3 * (h + 20);
        Card(x, y, w, h, on);
        AddSpot(x, y, w, h, i, KEY_ENTER);
        if (!s.used)
        {
            Centred(BODY, 25, x + w / 2, y + h / 2, on ? WHITE : DIM, items[i].name);
            continue;
        }
        if (s.picture.w)
            canvas::Picture(s.picture, x + 3, y + 3, w - 6, 168);
        else
            canvas::Fill(x + 3, y + 3, w - 6, 168, BLACK, 0.5f);
        Fit(HEAD, 22, x + 16, y + 194, w - 32, on ? WHITE : Look().title, items[i].name);
        if (!s.details)
        {
            canvas::Text(BODY, 21, x + 16, y + 226, on ? WHITE : PAPER, "Saved without a picture");
            continue;
        }
        Fit(BODY, 22, x + 16, y + 226, w - 32, on ? WHITE : PAPER, s.skill);
        if (TouchNames())
        {
            // the bar can only name the one that is chosen, and a tap on it loads it
            canvas::Fill(x + w - 112, y + 3, 109, 60, BLACK, 0.7f);
            Centred(BODY, 24, x + w - 57, y + 33, WHITE, "Delete");
            AddSpot(x + w - 124, y, 124, 72, i, 'y');
        }
        canvas::Text(BODY, 21, x + 16, y + 256, on ? WHITE : DIM,
                     s.mode != game.mode ? std::string("From another game")
                                         : Clock(s.seconds) + " on this level, health " + std::to_string(s.health) + "%");
    }
}

static void DrawOptions(const std::vector<Item> &items)
{
    Title("Options");
    Tabs(OptionTabs());
    Rows(items);
    SideBox(items);
}

static void DrawPlayer(const std::vector<Item> &items)
{
    const int n = Top().tab;
    Title(Look().hero);
    std::vector<std::string> names;
    for (int i = 0; i < NumTabs(PLAYER); i++)
        names.push_back("P" + std::to_string(i + 1) + " " + LocalPlayers[i].name);
    Tabs(names);
    Rows(items);
    const float w = canvas::Width() - AtX(780) - 40, x = canvas::Width() - 40 - w;
    Panel(x, 176, w, 310, 0.75f);
    const padextras::Rgb c = padextras::Light(LocalPlayers[n].color);
    canvas::Shade(x + 3, 366, w - 6, 117, Rgb{c.r, c.g, c.b}, 0, 0.35f, true);
    DrawHero(n, x, 200, w, 282);
    Fit(HEAD, 28, x + 20, 206, w - 40, WHITE, LocalPlayers[n].name);
    HelpBox(items, 494, 210);
}

static void DrawMulti(const std::vector<Item> &items)
{
    Title("Multiplayer");
    Rows(items);
    SideBox(items);
}

/// A flag, waving.  <y> is the floor.
static void DrawFlag(int side, float x, float y, float h)
{
    const std::string name = std::string(orig_sprnames[side == sides::RED ? SPR_REDFLAG : SPR_BLUEFLAG]) + char('A' + M_WalkTics() / 6 % 4) + "0";
    if (Material *m = materials.Get(name.c_str()))
    {
        const float k = h / m->worldheight;
        canvas::Picture(m, x, y - h, m->worldwidth * k, h);
    }
}

/// Co-op: together against monsters.  Deathmatch: face to face.  Below them blue against red: what it is about.
static void DrawKinds(const std::vector<Item> &items)
{
    Title("What will you play?");
    canvas::Text(BODY, 24, AtX(56), 104, Look().accent, WHERE[match.where]);
    canvas::Text(BODY, 24, AtX(56), 404, Look().accent, "Blue against red");
    for (int i = 0; i < int(items.size()); i++)
    {
        const bool on = i == Top().row, below = i > 1;
        const float w = below ? 376 : 574, x = AtX(56) + (below ? i - 2 : i) * (w + 20), y = below ? 424 : 126, h = below ? 264 : 254;
        const float ph = below ? 110 : 148; // the picture
        Card(x, y, w, h, on);
        canvas::Fill(x + 4, y + 4, w - 8, ph, BLACK, 0.45f);
        if (i == 2)
        {
            DrawFlag(sides::BLUE, x + w / 2 - 70, y + 100, 88);
            DrawFlag(sides::RED, x + w / 2 + 26, y + 100, 88);
        }
        if (i == 3)
        {
            static const int has[] = {sides::BLUE, sides::EITHER, sides::RED};
            for (int k = 0; k < 3; k++)
                match::DrawPost(x + w / 2 - 110 + k * 78, y + 27, 64, k, has[k], sides::EITHER, 0);
        }
        if (i == 4)
        {
            match::DrawRole(true, x + w / 2 - 156, y + 29, 60);
            match::DrawSign(x + w / 2 - 70, y + 29, 60, "1", sides::RED, sides::BLUE, 0.55f);
            match::DrawSign(x + w / 2 + 10, y + 29, 60, "2", sides::RED, sides::EITHER, 0);
            match::DrawRole(false, x + w / 2 + 96, y + 29, 60);
        }
        if (!below)
        {
            // friends side by side against monsters, or face to face with each other
            const int mine = LocalPlayers[0].color, other = mine == 3 ? 0 : 3, type = LocalPlayers[0].ptype;
            // two monsters of this game, see pawndata
            const int foe = game.mode == gm_hexen ? 41 : game.mode == gm_heretic ? 21 : 3, other_foe = game.mode == gm_heretic ? 25 : foe + 1;
            const float side = 120, mid = x + w / 2 - side / 2, top = y + 12;
            DrawMarine(type, mine, mid - (i ? 110 : 190), top, side, 138, 6);
            if (i)
                DrawMarine(type, other, mid + 110, top, side, 138, 2);
            else
            {
                DrawMarine(type, other, mid - 100, top, side, 138, 6);
                DrawMarine(foe, 0, mid + 90, top, side, 138, 2);
                DrawMarine(other_foe, 0, mid + 190, top, side, 138, 2);
            }
        }
        Fit(HEAD, 24, x + 18, y + ph + 28, w - 36, items[i].off ? DIM : on ? WHITE : Look().title, items[i].name);
        Paragraph(21, x + 18, y + ph + 60, w - 36, items[i].off ? DIM : on ? WHITE : PAPER, items[i].help);
        AddSpot(x, y, w, h, i, KEY_ENTER);
    }
}

static void DrawMatch(const std::vector<Item> &items)
{
    const bool tabs = match.where != HERE;
    Title(std::string(match.flags ? "Capture the flag" : match.posts ? "Domination" : match.goals ? "Assault" : match.kind ? "Deathmatch" : "Co-op") + (match.where == HERE ? " on this screen"
                                                              : match.where == LAN ? " on your network" : " online"));
    if (tabs)
        Tabs({"Rules", "Network"});
    Rows(items);
    if (Top().tab == 1)
    {
        SideBox(items);
        const float x = AtX(780);
        Panel(x, 452, 444, 252);
        Fit(HEAD, 26, x + 24, 488, 396, Look().title, "How they join");
        Paragraph(22, x + 24, 528, 396, PAPER,
                  match.where == LAN
                      ? "They choose Multiplayer, Join a game. Yours shows up in their list."
                      : "They choose Multiplayer, Join a game, The internet. Your router has to send UDP port " +
                            std::to_string(game.net->game_port) + " to this computer.");
        return;
    }
    const float x = AtX(780), w = 444, top = tabs ? 176 : 126, view_h = tabs ? 224 : 260;
    Panel(x, top, w, view_h + 70);
    const MapInfo *m = MatchMap();
    bool failed = false;
    static canvas::Bitmap view;
    static const MapInfo *of = NULL;
    static float shape = 0;
    const canvas::Bitmap *made = Scenery_Picture(m, failed);
    if (made && (of != m || shape != view_h))
    {
        of = m;
        shape = view_h;
        view = Cut(*made, (w - 6) / view_h);
    }
    if (made)
        canvas::Picture(view, x + 3, top + 3, w - 6, view_h);
    else
        canvas::Fill(x + 3, top + 3, w - 6, view_h, BLACK, 0.6f);
    if (m)
        Fit(HEAD, 25, x + 20, top + view_h + 37, w - 40, Look().title, MapTitle(m));
    HelpBox(items, 484, 220);
}

static void DrawJoin(const std::vector<Item> &items)
{
    Title("Join a game");
    Rows(items);
    const float w = canvas::Width() - AtX(780) - 40, x = canvas::Width() - 40 - w;
    const serverinfo_t *s = GameInRow();
    if (!s)
    {
        SideBox(items);
        const size_t n = game.net->serverlist.size();
        Panel(x, 452, w, 110);
        Fit(HEAD, 26, x + 24, 488, w - 48, Look().title,
            n ? std::to_string(n) + (n == 1 ? " game found" : " games found") : "Looking" + std::string(1 + Tics() / 12 % 3, '.'));
        Fit(BODY, 22, x + 24, 526, w - 48, PAPER, n ? "Choose one in the list." : "Nothing found yet.");
        return;
    }
    Panel(x, 176, w, 300);
    Fit(HEAD, 28, x + 24, 214, w - 48, Look().title, s->name.empty() ? s->addr.toString() : s->name);
    std::vector<std::pair<std::string, std::string>> rows = {
        {"Game", s->gamename}, {"Kind", AboutGame(*s)}, {"Level", s->map},
        {"Players", s->maxplayers ? std::to_string(s->players) + " of " + std::to_string(s->maxplayers) : ""},
        {"Answers in", std::to_string(s->ping) + " ms"}};
    float y = 262;
    for (auto &r : rows)
        if (!r.second.empty())
        {
            canvas::Text(BODY, 23, x + 24, y, DIM, r.first);
            Fit(BODY, 23, x + 150, y, w - 174, PAPER, r.second);
            y += 38;
        }
}

static void DrawJoining()
{
    const float W = canvas::Width(), x = W / 2 - 320, y = 250;
    Panel(x, y, 640, 220);
    Centred(HEAD, 34, W / 2, y + 52, Look().title, "Joining");
    Fit(BODY, 27, max(x + 24, W / 2 - canvas::TextWidth(BODY, 27, target.name) / 2), y + 104, 592, WHITE, target.name);
    Centred(BODY, 24, W / 2, y + 158, PAPER,
            (game.net->netstate == LNetInterface::CL_Connected ? "Getting the game" : "Waiting for an answer") +
                std::string(1 + Tics() / 12 % 3, '.'));
    AddSpot(x, y, 640, 220, 0, KEY_ESCAPE);
}

/// Before a game with others from elsewhere begins.
void DrawWaiting(int here, int wanted, bool host)
{
    canvas::Begin();
    spots.clear();
    const float W = canvas::Width(), H = canvas::Height();
    left_edge = 0;
    canvas::Fill(0, 0, W, H, Look().shade, 0.78f);
    Title("Waiting for players");
    canvas::Text(BODY, 26, AtX(56), 116, PAPER,
                 !host          ? "The host starts the game."
                 : wanted > here ? "It begins when " + std::to_string(wanted - here) + " more " + (wanted - here == 1 ? "has" : "have") + " joined."
                                 : "It begins now.");
    std::vector<std::pair<std::string, int>> all;
    const int own = cv_splitscreen.value + 1;
    // the players of this screen are not in the game yet
    if (host)
        for (int i = 0; i < own; i++)
            all.push_back({LocalPlayers[i].name, LocalPlayers[i].color});
    for (auto &p : game.Players)
        if (p.second && p.second->playerstate != PST_REMOVE)
            all.push_back({p.second->name, p.second->Color()});
    const int places = min(16, max(int(all.size()), host ? wanted : 0));
    const float w = 574, h = min(68.0f, 540.0f / max(1, (places + 1) / 2));
    for (int i = 0; i < places; i++)
    {
        const float x = AtX(56) + i % 2 * (w + 20), y = 160 + i / 2 * h;
        const bool there = i < int(all.size());
        canvas::Fill(x, y, w, h - 6, Look().panel, there ? 0.9f : 0.5f);
        if (there)
        {
            const padextras::Rgb c = padextras::Light(all[i].second);
            canvas::Fill(x, y, 8, h - 6, Rgb{c.r, c.g, c.b});
            Fit(BODY, 27, x + 26, y + (h - 6) / 2, w - 200, WHITE, all[i].first);
            if (host && i < own)
                canvas::Text(BODY, 21, x + w - 130, y + (h - 6) / 2, DIM, "This screen");
        }
        else
            canvas::Text(BODY, 24, x + 26, y + (h - 6) / 2, DIM, "Free");
    }
    std::vector<Hint> hints;
    if (host)
        hints.push_back({PadNames() ? I_PadButtonName(padextras::A) : "S", "Start now", 's'});
    hints.push_back({PadNames() ? I_PadButtonName(padextras::START) : "Esc", "Menu", KEY_ESCAPE});
    HintBar(hints);
    canvas::End();
}

/// Everyone in the part of the screen that will be theirs.
static void DrawLobby()
{
    Title("Who is playing?");
    const bool pad = PadNames();
    const float X = AtX(56), Y = 126, W = 764, H = 578;
    canvas::Fill(X - 4, Y - 4, W + 8, H + 8, Rgb{70, 58, 50});
    canvas::Fill(X, Y, W, H, BLACK);
    int cols = 0, rows = 0;
    SplitGrid(lobby, cols, rows);
    const float w = W / cols, h = H / rows;
    for (int i = 0; i < cols * rows; i++)
    {
        const float x = X + i % cols * w + 2, y = Y + i / cols * h + 2, cw = w - 4, ch = h - 4;
        if (i >= lobby)
        {
            canvas::Fill(x, y, cw, ch, Rgb{20, 15, 13});
            Centred(BODY, 23, x + cw / 2, y + ch / 2 - 16, DIM, "One more fits here.");
            Centred(BODY, 20, x + cw / 2, y + ch / 2 + 16, DIM, "Until then: the scores.");
            continue;
        }
        const LocalPlayerInfo &p = LocalPlayers[i];
        const padextras::Rgb l = padextras::Light(LobbyColor(i));
        const Rgb c = Sided() && !p.side ? Rgb{120, 110, 100} : Rgb{l.r, l.g, l.b};
        // the keyboard and mouse go from one to the other
        if (!pad && i == Top().row && lobby > 1)
            canvas::Fill(x - 2, y - 2, cw + 4, ch + 4, MARK);
        canvas::Fill(x, y, cw, ch, Rgb{22, 16, 14});
        canvas::Shade(x, y, cw, ch, c, 0.05f, 0.4f, true);
        canvas::Fill(x, y, cw, 6, c);
        AddSpot(x, y, cw, ch, i, KEY_ENTER);
        const std::string number = "P" + std::to_string(i + 1);
        canvas::Text(HEAD, 26, x + cw - 14 - canvas::TextWidth(HEAD, 26, number), y + 32, WHITE, number, 0.7f);

        if (Sided())
        {
            const std::string word = p.side ? std::string(sides::Name(p.side)) + " side" : "Either side";
            const float bw = canvas::TextWidth(BODY, 22, word) + 28;
            canvas::Pill(x + 12, y + 17, bw, 32, p.side ? c : Rgb{70, 62, 56});
            Centred(BODY, 22, x + 12 + bw / 2, y + 33, WHITE, word);
            AddSpot(x + 12, y + 17, bw, 32, i, 's');
        }
        const bool wide = cw > 500;
        const float body = wide ? 190 : cw, tx = wide ? x + body + 10 : x + 14, tw = wide ? cw - body - 80 : cw - 28;
        std::vector<std::string> lines;
        int cursor = 0;
        if (I_PadPanel(i, lines, cursor))
        {
            // setting up their player, in their own part
            const float pitch = 28;
            const int fit = max(1, int((ch - 60) / pitch));
            const int first = max(0, min(cursor - fit / 2, int(lines.size()) - fit));
            if (wide)
                DrawHero(i, x, y + 20, body, ch - 24);
            Fit(HEAD, 24, tx, y + 32, tw - 40, WHITE, p.name);
            for (int k = first; k < int(lines.size()) && k < first + fit; k++)
            {
                const float ly = y + 70 + (k - first) * pitch;
                if (k == cursor)
                    canvas::Fill(tx - 6, ly - 14, tw + 12, 28, Look().a);
                Fit(BODY, 22, tx, ly, tw, k == cursor ? WHITE : PAPER, lines[k]);
            }
            continue;
        }
        const float foot = y + ch - (wide ? 0 : 98);
        DrawHero(i, x, y + 20, body, foot - y - 20);
        const float ty = wide ? y + ch / 2 - 42 : foot + 14;
        Fit(HEAD, wide ? 32 : 24, tx, ty, tw, WHITE, p.name);
        const std::string own = I_PadOf(i);
        Fit(BODY, 20, tx, ty + (wide ? 38 : 30), tw, PAPER,
            i == 0 ? own.empty() ? TouchNames() ? "Touchscreen" : "Keyboard and mouse" : own : own.empty() ? "No controller yet" : own);
        const float ry = ty + (wide ? 78 : 60);
        if (ready[i])
        {
            canvas::Fill(tx, ry - 14, 100, 28, Rgb{40, 120, 40});
            Centred(BODY, 21, tx + 50, ry, WHITE, "Ready");
        }
        else
            canvas::Text(BODY, 21, tx, ry, MARK,
                         !own.empty()     ? "A when ready"
                         : i              ? "Press Start on one"
                         : TouchNames() ? "Tap when ready"
                                          : "Enter when ready");
    }

    const float x = AtX(848), pw = 376;
    Panel(x, 122, pw, 484);
    float y = 160;
    Fit(HEAD, 28, x + 22, y, pw - 44, Look().title,
        lobby == 1 ? Seats() > 1 ? "Room for " + std::to_string(Seats() - 1) : "One can play"
                   : std::to_string(lobby) + " players");
    y += 42;
    if (lobby < Seats())
    {
        y = Paragraph(23, x + 22, y, pw - 44, WHITE, "To join, press Start on another controller.");
        y = Paragraph(20, x + 22, y + 8, pw - 44, DIM, "Without a controller:");
        Chosen(x + 22, y - 4, 200, 42, false);
        Centred(BODY, 22, x + 122, y + 17, WHITE, "+ Add a player");
        AddSpot(x + 22, y - 4, 200, 42, -1, '+');
        y += 60;
    }
    else
        y = Paragraph(23, x + 22, y, pw - 44, WHITE, "Every place is taken.");
    y = Paragraph(20, x + 22, y, pw - 44, DIM, "The picture on the left is how the screen will be shared.") + 14;
    const bool elsewhere = target.there || match.where != HERE;
    if (target.there)
    {
        Fit(BODY, 24, x + 22, y, pw - 44, Look().accent, target.name);
        Fit(BODY, 21, x + 22, y + 32, pw - 44, PAPER, target.map);
        Fit(BODY, 21, x + 22, y + 60, pw - 44, PAPER, target.about);
    }
    else
    {
        Fit(BODY, 24, x + 22, y, pw - 44, Look().accent, KindName());
        if (const MapInfo *m = MatchMap())
            Fit(BODY, 21, x + 22, y + 32, pw - 44, PAPER, MapTitle(m));
        std::string rules = match.flags ? match.captures ? "First side to " + std::to_string(match.captures) + (match.captures == 1 ? " flag" : " flags")
                                                         : "No limit"
                            : match.posts ? match.score ? "First side to " + std::to_string(match.score) + " points" : "No limit"
                            : match.goals ? std::to_string(NumGoals()) + (NumGoals() == 1 ? " goal, " : " goals, ") + std::to_string(NumGoals() * match.time) + " minutes"
                            : match.kind && match.frags ? std::string(Sided() ? "First side to " : "First to ") + std::to_string(match.frags) + " frags"
                                                       : !Monsters() ? "No frag limit" : SkillName(match.skill);
        if (Minutes())
            rules += ", " + std::to_string(Minutes()) + " minutes";
        if (match.bots)
            rules += ", " + std::to_string(match.bots) + (match.bots == 1 ? " bot" : " bots");
        Fit(BODY, 21, x + 22, y + 60, pw - 44, PAPER, rules);
        if (elsewhere)
            Fit(BODY, 21, x + 22, y + 88, pw - 44, PAPER,
                std::string(match.where == LAN ? "On your network" : "Online") +
                    (match.wait ? ", waits for " + std::to_string(match.wait) + " more" : ""));
        if (Sided())
        {
            int count[sides::NUM_SIDES] = {};
            for (int i = 0; i < lobby; i++)
                count[LocalPlayers[i].side]++;
            Fit(BODY, 21, x + 22, y + (elsewhere ? 116 : 88), pw - 44, PAPER,
                "Blue " + std::to_string(count[sides::BLUE]) + ", red " + std::to_string(count[sides::RED]) +
                    (count[sides::EITHER] ? ", either " + std::to_string(count[sides::EITHER]) : ""));
        }
    }

    int count = 0;
    for (int i = 0; i < lobby; i++)
        count += ready[i];
    const bool all = count == lobby && (lobby > 1 || elsewhere);
    if (all)
        Chosen(x, 622, pw, 82, false);
    else
        Panel(x, 622, pw, 82);
    Centred(HEAD, 25, x + pw / 2, 650, WHITE, target.there ? "Join the game" : "Start the game");
    Centred(BODY, 20, x + pw / 2, 681, all ? WHITE : DIM,
            all ? "Everyone is ready" : std::to_string(count) + " of " + std::to_string(lobby) + " ready");
    AddSpot(x, 622, pw, 82, -1, 'p');
}

std::string KeyNames(short (&gc)[2])
{
    std::string s{};
    for (int k : gc)
        if (k)
            s += (s.empty() ? "" : " or ") + std::string(G_KeynumToString(k));
    return s.empty() ? "not set" : s;
}

static void DrawInfo()
{
    Title("Controls");
    Tabs({"Controller", TouchNames() ? "Touchscreen" : "Keyboard and mouse", "On the map"});
    std::vector<std::pair<std::string, std::string>> r;
    if (Top().tab == 0)
    {
        using namespace padextras;
        auto b = [](Button k) { return I_PadButtonName(k); };
        r = {{"Left stick", "Move"}, {"Right stick", "Turn and look"}};
        for (int k = 0; k < padbind::NUM_INPUTS; k++)
        {
            const int a = LocalPlayers[0].pad_buttons.action[k];
            // Doom has nothing to carry along
            if (a != padbind::NOTHING && (a < padbind::ITEMPREV || a == padbind::CHAT || game.inventory))
                r.push_back({I_PadInputName(k), padbind::ActionName(a)});
        }
        r.push_back({b(START), "This menu"});
        r.push_back({b(BACK), "Your name and color"});
    }
    else if (TouchNames())
    {
        if (Top().tab == 2)
            r = {{"Drag", "Move the map"}, {"Two fingers", "Larger and smaller"}, {"MAP", "Close the map"}};
        else
        {
            r = {{"Left side", "Walk, further is faster"},
                 {"Right side", "Drag to turn"},
                 {"FIRE", "Fire, drag to aim"},
                 {"USE", "Open doors, switches"},
                 {"PREV, NEXT", "Another weapon"},
                 {"MAP", "The map"},
                 {"MENU", "This menu"}};
            if (cv_allowjump.value)
                r.push_back({"JUMP", "Jump"});
            if (game.inventory)
                r.push_back({"<, ITEM, >", "Choose and use an item"});
            r.push_back({"CHAT", "With players elsewhere"});
        }
    }
    else if (Top().tab == 2)
    {
        const int map = LocalPlayers[0].pad_buttons.Find(padbind::MAP);
        r = {{I_PadInputName(padbind::R2), "Zoom in"},
             {I_PadInputName(padbind::L2), "Zoom out"},
             {"Right stick", "Move the map"},
             {I_PadInputName(padbind::R3), "Back to you"},
             {I_PadInputName(padbind::X), "Set or clear your mark"},
             {"Left stick", "Walk"}};
        if (map >= 0)
            r.push_back({I_PadInputName(map), "Open and close the map"});
    }
    else
    {
        static const struct
        {
            int control;
            const char *what;
        } keys[] = {{gc_forward, "Forward"},      {gc_backward, "Back"},          {gc_strafeleft, "Step left"},
                    {gc_straferight, "Step right"}, {gc_turnleft, "Turn left"},    {gc_turnright, "Turn right"},
                    {gc_fire, "Fire"},            {gc_use, "Use, open doors"},    {gc_jump, "Jump"},
                    {gc_speed, "Run"},            {gc_prevweapon, "Previous weapon"}, {gc_nextweapon, "Next weapon"}};
        for (const auto &k : keys)
            r.push_back({KeyNames(gamecontrol[0][k.control]), k.what});
        r.push_back({KeyNames(commoncontrols[gk_talk]), "Chat"});
        r.push_back({KeyNames(commoncontrols[gk_scores]), "Scores"});
    }
    // closer together when there are many
    const float pitch = min(66.0f, (canvas::Height() - HintH() - 184) / ((r.size() + 1) / 2));
    for (int i = 0; i < int(r.size()); i++)
    {
        const float x = AtX(56) + i % 2 * 594, y = 184 + i / 2 * pitch;
        canvas::Fill(x, y, 574, pitch - 8, Look().panel, 0.8f);
        Fit(BODY, 25, x + 20, y + 29, 230, Look().accent, r[i].first);
        Fit(BODY, 25, x + 260, y + 29, 300, PAPER, r[i].second);
    }
}

static void DrawTitle(const std::vector<Item> &items)
{
    const Theme &t = Look();
    const float W = canvas::Width(), H = canvas::Height();
    // the title picture or the demo, whole, beside the list
    const float w = 880 * W / 1280, h = w * H / W;
    canvas::Grab();
    const Rgb back = {byte(t.shade.r * 3 / 4), byte(t.shade.g * 3 / 4), byte(t.shade.b * 3 / 4)};
    canvas::Fill(0, 0, W, H, back);
    // on a wide screen a software title page has a bar on each side: the right one goes off the
    // screen, so that the picture meets the edge
    const bool page = rendermode != render_opengl && !demoplayback && game.state == GameInfo::GS_INTRO;
    const float bar = page ? max(0.0f, (W - 1.6f * H) / 2) * w / W : 0;
    canvas::DrawGrab(W - w + bar, 0, w, h);
    canvas::Fill(W - w + bar, 0, bar, h, back);
    canvas::Shade(W - w + 2 * bar, 0, 130, h, back, 1, 0);
    canvas::Shade(W - w, h - 110, w, 110, back, 0, 1, true);

    static canvas::Bitmap logo; // that of the console, cut out
    static const bool has_logo = canvas::LoadPng(logo, "MENULOGO");
    if (has_logo)
        canvas::Picture(logo, AtX(34), 8, 392, 392.0f * logo.h / logo.w);
    BigList(items, 172, items.size() > 7 ? 62 : 66, 36, 440);

    const int row = Top().row;
    if (row >= int(items.size()))
        return;
    const float x = AtX(528), y = 582, bw = 696;
    Panel(x, y, bw, 124);
    const int newest = Newest();
    if (items[row].name == "Continue" && newest >= 0)
    {
        SaveInfo &s = saves[newest];
        float at = x + 24;
        if (s.picture.w)
        {
            canvas::Picture(s.picture, x + 3, y + 3, 190, 118);
            at += 190;
        }
        Fit(HEAD, 26, at, y + 34, x + bw - 16 - at, t.title, s.details ? s.map : s.name);
        if (s.details)
        {
            canvas::Text(BODY, 23, at, y + 68, PAPER, s.skill);
            canvas::Text(BODY, 21, at, y + 97, DIM,
                         Clock(s.seconds) + " on this level, health " + std::to_string(s.health) + "%");
        }
        return;
    }
    canvas::Text(HEAD, 26, x + 24, y + 38, t.title, items[row].name);
    Paragraph(24, x + 24, y + 76, bw - 48, PAPER, items[row].help);
}

static void DrawPause(const std::vector<Item> &items)
{
    const Theme &t = Look();
    const float W = canvas::Width(), H = canvas::Height();
    const float pad = 40;
    PlayerInfo *p = LocalPlayers[0].info;
    const bool level = p && p->mp && game.state == GameInfo::GS_LEVEL;

    Title(game.netgame ? "Menu" : "Paused");
    if (level)
    {
        std::string map = MapTitle(p->mp->info);
        canvas::Text(BODY, 22, W - pad - canvas::TextWidth(BODY, 22, map), 30, PAPER, map);
    }

    const float pitch = TouchNames() ? 62 : 50;
    const float total = items.size() * pitch + 28;
    const float start = (H - HintH() - total) / 2;
    canvas::Fill(0, start, W, total, t.panel, 0.72f);
    canvas::Fill(0, start, W, 1, Rgb{110, 91, 77});
    canvas::Fill(0, start + total - 1, W, 1, Rgb{110, 91, 77});
    const float split = W * 0.52f;
    canvas::Fill(split, start + 20, 1, total - 40, Rgb{110, 91, 77}, 0.8f);

    for (int i = 0; i < int(items.size()); i++)
    {
        const float y = start + 14 + i * pitch;
        const bool on = i == Top().row;
        if (on)
        {
            Chosen(0, y, split - 24, pitch - 4, true);
            Pointer(pad - 4, y + (pitch - 4) / 2);
        }
        Rgb col = on ? WHITE : t.list;
        if (items[i].off)
            col = Rgb{110, 92, 84};
        canvas::Text(HEAD, 32, pad + 68, y + (pitch - 4) / 2, col, items[i].name);
        AddSpot(0, y, split - 24, pitch - 4, i, KEY_ENTER);
    }

    if (!level)
        return;
    const Map *mp = p->mp;
    const float x = split + 48, w = W - pad - x;
    Fit(HEAD, 30, x, start + 52, w, t.title, MapTitle(mp->info));
    canvas::Text(BODY, 23, x, start + 94, PAPER, SkillName(game.skill) + ", " + Clock(mp->maptic / TICRATE));
    canvas::Fill(x, start + 126, w, 1, Rgb{110, 91, 77}, 0.7f);
    const char *names[3] = {"Kills", "Items", "Secrets"};
    const int have[3] = {p->kills, p->items, p->secrets};
    const int all[3] = {mp->kills, mp->items, mp->secrets};
    for (int i = 0; i < 3; i++)
    {
        const float mid = start + 174 + i * 72;
        canvas::Text(BODY, 23, x, mid, PAPER, names[i]);
        std::string count = std::to_string(have[i]) + "/" + std::to_string(all[i]);
        canvas::Text(BODY, 23, x + w - canvas::TextWidth(BODY, 23, count), mid, PAPER, count);
        const float bx = x + 140, bw = w - 250;
        const float seg = (bw - 11 * 5) / 12;
        const float part = all[i] > 0 ? min(1.0f, float(have[i]) / all[i]) : 1;
        for (int k = 0; k < 12; k++)
            canvas::Fill(bx + k * (seg + 5), mid - 7, seg, 14, t.accent, k < int(part * 12 + 0.5f) ? 1 : 0.22f);
    }
}

static std::vector<Hint> Hints(const std::vector<Item> &items)
{
    using namespace padextras;
    const bool pad = PadNames();
    auto name = [pad](Button b, const char *key) { return pad ? I_PadButtonName(b) : std::string(key); };
    const Place &t = Top();
    std::vector<Hint> h;
    if (spelling)
        return {{"Enter", "Done", KEY_ENTER}, {"Esc", "Cancel", KEY_ESCAPE}};
    if (t.page == LOBBY)
    {
        if (pad)
            return {{I_PadButtonName(A), "Ready", 0}, {"\xe2\x80\xb9 \xe2\x80\xba", Sided() ? "Side" : "Color", 0},
                    {I_PadButtonName(padextras::Y), "Your look", 0}, {I_PadButtonName(B), "Leave", 0},
                    {I_PadButtonName(START), target.there ? "Join" : "Start the game", 'p'}};
        h = {{"Enter", "Ready", KEY_ENTER}, {"Y", "Name, color, skin", 'y'}, {"+", "Add a player", '+'}};
        if (Sided())
            h.push_back({"S", "Side", 's'});
        if (t.row > 0)
            h.push_back({"X", "Remove", 'x'});
        h.push_back({"P", target.there ? "Join" : "Start", 'p'});
        h.push_back({"Esc", "Back", KEY_ESCAPE});
        return h;
    }
    const Item *it = t.row < int(items.size()) ? &items[t.row] : NULL;
    if (it && it->step && !it->off)
        h.push_back({"\xe2\x80\xb9 \xe2\x80\xba", "Change", KEY_RIGHTARROW});
    if (it && it->go && !it->off)
        h.push_back({name(A, "Enter"),
                     t.page == SAVE ? "Save"
                     : t.page == LOAD ? "Load"
                     : t.page == INFO ? "Original help"
                     : t.page == GAMES ? "Play"
                     : it->verb       ? it->verb
                     : it->step       ? "Type"
                                      : "Select",
                     KEY_ENTER});
    h.push_back({name(B, "Esc"), t.page != HOME ? "Back" : InGame() ? "Resume" : "Quit", KEY_ESCAPE});
    if (t.page == HOME && !InGame())
        h.push_back({name(padextras::X, "X"), "Hide menu", 'x'});
    if (it && it->reset && !it->off)
        h.push_back({name(padextras::X, "X"), "Default", 'x'});
    if ((t.page == LOAD || t.page == SAVE) && t.row < int(saves.size()) && saves[t.row].used)
        if (!TouchNames())
            h.push_back({name(padextras::Y, "Y"), "Delete", 'y'});
    if (InGame() && t.page != HOME)
        h.push_back({name(START, "P"), "Back to the game", 'p'});
    return h;
}

/// The bar at the bottom: what the buttons do here.
static void HintBar(const std::vector<Hint> &hints)
{
    static canvas::Bitmap stone;
    static const Theme *of = NULL;
    const Theme &t = Look();
    if (of != &t)
    {
        of = &t;
        stone.w = 320;
        stone.h = 19;
        stone.gl_age = -1;
        stone.rgb.clear();
        unsigned n = 12345;
        for (int y = 0; y < stone.h; y++)
            for (int x = 0; x < stone.w; x++)
            {
                n = n * 1103515245 + 12345;
                const unsigned lump = ((x / 5 * 7919u) ^ (y / 3 * 104729u)) * 2654435761u >> 28;
                const int v = y == 0 ? 170 : 78 + int((n >> 16) % 34) + int(lump) * 2 - y;
                for (int c = 0; c < 3; c++)
                    stone.rgb.push_back(byte(max(0, min(255, v * t.stone[c] / 100))));
            }
    }
    const float W = canvas::Width(), top = canvas::Height() - HintH();
    canvas::Fill(0, top, W, HintH(), t.panel, 0.94f);
    canvas::Fill(0, top, W, 1, Rgb{125, 104, 88});
    float x = 40;
    const float mid = top + HintH() / 2;
    const bool touch = TouchNames();
    // buttons for a finger: the way back first, and not what a tap on a row does anyway
    for (bool back : {true, false})
        for (const Hint &h : hints)
        {
            if (!touch || (h.key == KEY_ESCAPE) != back || h.key == KEY_RIGHTARROW || !h.key ||
                (h.key == KEY_ENTER && !spelling) || (back && OnTitle())) // the list has Quit
                continue;
            const float w = max(150.0f, canvas::TextWidth(BODY, 28, h.what) + 48), bh = HintH() - 16;
            Chosen(x, top + 8, w, bh, false);
            Centred(BODY, 28, x + w / 2, mid, WHITE, h.what);
            AddSpot(x - 7, top, w + 14, HintH(), -1, h.key);
            x += w + 14;
        }
    for (const Hint &h : hints)
    {
        if (touch)
            break;
        const float start = x, bw = canvas::TextWidth(BODY, 21, h.button);
        const float pw = max(38.0f, bw + 22);
        canvas::Pill(x, mid - 19, pw, 38, canvas::Rgb{18, 14, 13});
        Centred(BODY, 21, x + pw / 2, mid, WHITE, h.button);
        x += pw + 10;
        canvas::Text(BODY, 25, x + 1, mid + 1, BLACK, h.what, 0.8f);
        x += canvas::Text(BODY, 25, x, mid, WHITE, h.what) + 18;
        canvas::Fill(x, mid - 14, 1, 28, Rgb{125, 104, 88}, 0.8f);
        AddSpot(start, top, x - start, HintH(), -1, h.key);
        x += 16;
    }
    // who plays on this screen
    const int players = Top().page == LOBBY ? 0 : min(cv_splitscreen.value + 1, int(NUM_LOCALHUMANS));
    float px = W - 36 - players * 58;
    for (int i = 0; i < players; i++, px += 62)
    {
        const padextras::Rgb c = padextras::Light(LocalPlayers[i].color);
        canvas::Fill(px, mid - 11, 20, 22, BLACK);
        canvas::Fill(px + 2, mid - 9, 16, 18, Rgb{c.r, c.g, c.b});
        canvas::Text(BODY, 22, px + 26, mid, WHITE, "P" + std::to_string(i + 1));
    }
}

void Draw()
{
    canvas::Begin();
    spots.clear();
    const float W = canvas::Width(), H = canvas::Height();
    left_edge = 0;
    const Theme &t = Look();
    Place &at = Top();
    at.tab = min(at.tab, NumTabs(at.page) - 1);
    const std::vector<Item> items = Items();
    if (at.row >= int(items.size()))
        at.row = max(0, int(items.size()) - 1);
    // not on a row that is out of reach
    for (size_t n = 0; n < items.size() && items[at.row].off && Columns() == 1 && !items[at.row].step; n++)
        at.row = (at.row + 1) % int(items.size());

    if (at.page == HOME && !InGame() && Attract())
        DrawTitle(items);
    else
    {
        // the game or the title, held and shaded
        canvas::Fill(0, 0, W, H, t.shade, 0.65f);
        switch (at.page)
        {
            case HOME: DrawPause(items); break;
            case EPISODE: DrawEpisodes(items); break;
            case CLASS: DrawClasses(items); break;
            case GAMES: DrawGames(items); break;
            case SKILL: DrawSkills(items); break;
            case LOAD: DrawSaves(items, false); break;
            case SAVE: DrawSaves(items, true); break;
            case OPTIONS: DrawOptions(items); break;
            case MULTI: DrawMulti(items); break;
            case PLAYER: DrawPlayer(items); break;
            case KIND: DrawKinds(items); break;
            case MATCH: DrawMatch(items); break;
            case JOIN: DrawJoin(items); break;
            case RULES:
                Title("More rules");
                Rows(items);
                SideBox(items);
                break;
            case SPEED: DrawSpeed(items); break;
            case JOINING: DrawJoining(); break;
            case LOBBY: DrawLobby(); break;
            case INFO: DrawInfo(); break;
            case GRAPHICS:
                Title("Video");
                Tabs(std::vector<std::string>(GFX_NAMES, GFX_NAMES + NUM_GFX_TABS));
                Rows(items);
                HelpBox(items, 176, 340);
                break;
            case DEFERRED:
                Title("Deferred lighting");
                Rows(items);
                HelpBox(items, 176, 340);
                break;
            case BUTTONS:
                Title("Change buttons");
                Tabs({"Buttons", "Sticks and d-pad", "Back buttons"});
                Rows(items);
                SideBox(items);
                break;
            default: break;
        }
    }
    HintBar(Hints(items));
    canvas::End();
}

static canvas::Bitmap loading_picture;
static std::string loading_name;
static bool loading_there = false;

void StartLoading(const std::string &iwad)
{
    canvas::Bitmap &b = loading_picture;
    loading_there = GameList_TitlePicture(iwad, b.w, b.h, b.rgb);
    loading_name = "the game";
    for (const GameFile &g : GameList_Find())
        if (g.file == iwad)
            loading_name = g.name;
}

void DrawLoading(unsigned ms)
{
    if (!canvas::Available())
        return; // the last picture stays
    if (rendermode == render_opengl)
        oglrenderer->StartFrame();
    canvas::Begin();
    const float W = canvas::Width(), H = canvas::Height(), w = min(W, H * 4 / 3), k = min(1.0f, ms / 350.0f);
    canvas::Fill(0, 0, W, H, BLACK);
    if (loading_there)
        canvas::Picture(loading_picture, (W - w) / 2, 0, w, H);
    if (k < 1)
        canvas::Fill(0, 0, W, H, BLACK, 1 - k); // it comes up out of the dark
    canvas::Shade((W - w) / 2, H - 190, w, 190, BLACK, 0, 0.85f, true);
    Centred(HEAD, 38, W / 2, H - 82, WHITE, "Loading " + loading_name);
    // it cannot say how far it is, only that it goes on
    const float bar = 360, piece = 90, x = (W - bar) / 2, y = H - 44;
    const float at = (1 - cosf(ms / 500.0f)) / 2 * (bar - piece);
    canvas::Fill(x, y, bar, 6, Rgb{50, 38, 34});
    canvas::Fill(x + at, y, piece, 6, Look().hi);
    canvas::End();
    I_FinishUpdate();
}

void DrawAttract()
{
    if ((Tics() / 18) % 3 == 2)
        return; // it blinks
    canvas::Begin();
    const std::string s = AnyButton();
    const float y = canvas::Height() - 60, mid = canvas::Width() / 2, w = canvas::TextWidth(HEAD, 38, s);
    canvas::Shade(mid - w / 2 - 120, y - 32, w / 2 + 120, 64, BLACK, 0, 0.6f);
    canvas::Shade(mid, y - 32, w / 2 + 120, 64, BLACK, 0.6f, 0);
    Centred(HEAD, 38, mid, y, WHITE, s);
    canvas::End();
}

void DrawMessage(const char *text, int kind)
{
    // the buttons are named below: not the lines that tell of keys
    std::vector<std::string> lines;
    for (const std::string &line : canvas::Wrap(BODY, 27, 640, text))
    {
        std::string low = line;
        for (char &c : low)
            c = char(tolower(byte(c)));
        if (kind != 2 && (low.find("press ") != std::string::npos || low.find("(y/n)") != std::string::npos))
            continue;
        if (line.empty() && (lines.empty() || lines.back().empty()))
            continue;
        lines.push_back(line);
    }
    while (!lines.empty() && lines.back().empty())
        lines.pop_back();
    if (lines.empty())
        lines.push_back(kind == 1 ? "Leave the game?" : text); // a quit message of no words

    canvas::Begin();
    spots.clear();
    const float W = canvas::Width(), H = canvas::Height();
    const float w = 740, h = 70 + lines.size() * 38 + (kind == 2 ? 0 : HintH()), x = (W - w) / 2, y = (H - HintH() - h) / 2;
    canvas::Fill(0, 0, W, H, BLACK, 0.5f);
    Panel(x, y, w, h, 1);
    canvas::Fill(x, y, w, 4, Look().hi);
    float at = y + 52;
    for (const std::string &line : lines)
    {
        Centred(BODY, 27, W / 2, at, PAPER, line);
        at += 38;
    }
    if (kind != 2)
    {
        using namespace padextras;
        const bool pad = PadNames();
        const bool touch = TouchNames();
        const std::string names[2] = {pad ? I_PadButtonName(A) : "Enter", pad ? I_PadButtonName(B) : "Esc"};
        const char *const what[2] = {kind == 1 ? "Yes" : "OK", "No"};
        const int buttons = kind == 1 ? 2 : 1;
        for (int i = 0; i < buttons; i++)
        {
            const float bw = touch ? 280 : 220, bh = touch ? 72 : 58,
                        bx = W / 2 - buttons * (bw + 20) / 2 + 10 + i * (bw + 20), by = y + h - bh - 26;
            Chosen(bx, by, bw, bh, false);
            AddSpot(bx, by, bw, bh, -1, i ? KEY_ESCAPE : kind == 1 ? 'y' : KEY_ENTER);
            if (touch)
            {
                Centred(BODY, 30, bx + bw / 2, by + bh / 2, WHITE, what[i]);
                continue;
            }
            const float pw = max(38.0f, canvas::TextWidth(BODY, 21, names[i]) + 22),
                        tw = canvas::TextWidth(BODY, 26, what[i]), start = bx + (bw - pw - 12 - tw) / 2;
            canvas::Pill(start, by + 10, pw, 38, canvas::Rgb{18, 14, 13});
            Centred(BODY, 21, start + pw / 2, by + 29, WHITE, names[i]);
            canvas::Text(BODY, 26, start + pw + 12, by + 29, WHITE, what[i]);
        }
    }
    canvas::End();
}

//===========================================================================
//  Keys and mouse
//===========================================================================

static const Spot *Under(float x, float y)
{
    // the last drawn is on top
    for (size_t i = spots.size(); i-- > 0;)
    {
        const Spot &s = spots[i];
        if (x >= s.x && x < s.x + s.w && y >= s.y && y < s.y + s.h)
            return &s;
    }
    return NULL;
}

int MessageKey(int key, int kind)
{
    if (kind == 2)
        return key;
    if (key == KEY_MOUSE1)
    {
        const Spot *s = Under(mouse_x, mouse_y);
        return s ? s->key : -1;
    }
    if (kind == 1 && key == KEY_ENTER)
        return 'y';
    if (key == KEY_MOUSE1 + 1 || key == KEY_BACKSPACE)
        return KEY_ESCAPE;
    return key;
}

/// The pointer is at this pixel of the screen: what is under it lights up.
static void Point(float x, float y)
{
    canvas::ToPage(x, y);
    mouse_x = x;
    mouse_y = y;
    if (spelling)
        return;
    const Spot *s = Under(x, y);
    if (s && s->row >= 0 && s->row != Top().row)
    {
        const std::vector<Item> items = Items();
        if (s->row < int(items.size()) && (!items[s->row].off || items[s->row].step || Columns() > 1))
        {
            ForgetPicks();
            Top().row = s->row;
            S_StartLocalAmbSound(sfx_menu_move);
        }
    }
}

bool Pointer(Menu::pointer_t what, float x, float y)
{
    static bool pressed = false;
    static float from_x = 0, from_y = 0;
    if (what == Menu::POINTER_GONE)
    {
        pressed = false;
        return false;
    }
    // a mouse that lies still does not take the row from the keys, whatever windows come and go
    static float last_x = -1, last_y = -1;
    const bool still = what == Menu::POINTER_MOVE && x == last_x && y == last_y;
    last_x = x;
    last_y = y;
    if (still)
        return false;
    Point(x, y);
    if (what == Menu::POINTER_DOWN)
    {
        pressed = true;
        from_x = mouse_x;
        from_y = mouse_y;
    }
    if (what != Menu::POINTER_UP || !pressed)
        return false;
    pressed = false;
    // let go where it was pressed
    return Under(from_x, from_y) == Under(mouse_x, mouse_y);
}

static void Back()
{
    ForgetPicks();
    if (Top().page == JOINING)
        M_StopLooking();
    if (path.size() > 1)
    {
        const Page left = Top().page;
        path.pop_back();
        if (left == JOIN)
            M_StopLooking();
        else if (left == JOINING)
            LookForGames(); // that game went off the list too
        S_StartLocalAmbSound(sfx_menu_close);
        if (path.size() == 1)
        {
            SaveSettings();
            ReadSaves();
        }
        return;
    }
    if (InGame())
    {
        S_StartLocalAmbSound(sfx_menu_close);
        Menu::Close(true);
    }
    else
        M_QuitDOOM(0);
}

static void Step(int by)
{
    const std::vector<Item> items = Items();
    const int n = int(items.size()), cols = Columns();
    Place &t = Top();
    if (n < 2)
        return;
    int to = t.row;
    if (cols > 1)
    {
        if (t.page == KIND && abs(by) > 1)
            // two above three
            to = by > 0 ? t.row > 1 ? n : t.row ? 4 : 2 : t.row < 2 ? -1 : t.row > 2;
        else
            to += by;
        if (to < 0 || to >= n)
            return;
        // from one with nothing behind it to the next that has
        if (t.page == EPISODE && items[to].off)
            return;
    }
    else
        do
            to = (to + by + n) % n;
        while (items[to].off && !items[to].step && to != t.row);
    if (to == t.row)
        return;
    t.row = to;
    S_StartLocalAmbSound(sfx_menu_move);
}

static void SwitchTab(int to)
{
    Place &t = Top();
    const int n = NumTabs(t.page);
    if (n < 2)
        return;
    t.tab = (to + n) % n;
    ForgetPicks();
    t.row = 0;
    S_StartLocalAmbSound(sfx_menu_move);
}

static void Spell(int key, int typed)
{
    if (key == KEY_ENTER)
    {
        S_StartLocalAmbSound(sfx_menu_choose);
        settings_changed = true;
        StopSpelling();
        // a copy: what it does may leave this page
        const std::function<void(const std::string &)> done = spell_done;
        done(spelled);
    }
    else if (key == KEY_ESCAPE)
        StopSpelling();
    else if (key == KEY_BACKSPACE)
    {
        if (!spelled.empty())
            spelled.resize(spelled.size() - 1);
    }
    else if (spelled.size() < spell_max && ((typed >= 32 && typed < 127) || (key >= 32 && key < 127)))
        spelled += char(typed >= 32 && typed < 127 ? typed : key);
}

static int delete_slot = 0;

void Key(int key, int typed)
{
    if (key == KEY_MOUSE1)
    {
        const Spot *s = Under(mouse_x, mouse_y);
        if (!s)
            return;
        if (s->row >= 0)
        {
            const std::vector<Item> items = Items();
            if (s->row >= int(items.size()) || (items[s->row].off && !items[s->row].step))
                return;
            Top().row = s->row;
        }
        if (s->key < 0)
        {
            SwitchTab(-1 - s->key);
            return;
        }
        key = s->key;
    }
    else if (key == KEY_MOUSE1 + 1)
        key = KEY_ESCAPE;
    else if (key == KEY_MOUSEWHEELUP)
        key = KEY_UPARROW;
    else if (key == KEY_MOUSEWHEELDOWN)
        key = KEY_DOWNARROW;
    else if (key == KEY_JOY0BUT0)
        key = KEY_ENTER;
    else if (key == KEY_JOY0BUT1)
        key = KEY_ESCAPE;

    if (spelling)
    {
        Spell(key, typed);
        return;
    }
    if (key > 0 && key < 128)
        key = tolower(key);

    const std::vector<Item> items = Items();
    const Item *it = Top().row < int(items.size()) ? &items[Top().row] : NULL;
    const int cols = Columns();
    if (Top().page == LOBBY)
        switch (key)
        {
            case KEY_LEFTARROW: Step(-1); return;
            case KEY_RIGHTARROW: Step(1); return;
            case '+':
            case '=': LobbyAdd(); return;
            case 'x':
            case KEY_DELETE: LobbyRemove(Top().row); return;
            case 'p': LobbyPress(0, LOBBY_START); return;
            case 's':
                if (Sided())
                {
                    int &side = LocalPlayers[Top().row].side;
                    side = (side + 1) % sides::NUM_SIDES;
                    S_StartLocalAmbSound(sfx_menu_adjust);
                }
                return;
            case 'y':
                S_StartLocalAmbSound(sfx_menu_choose);
                Go(PLAYER, Top().row);
                return;
            default: break;
        }
    switch (key)
    {
        case KEY_UPARROW: Step(-cols); break;
        case KEY_DOWNARROW: Step(cols); break;
        case KEY_LEFTARROW:
        case KEY_RIGHTARROW:
        {
            const int d = key == KEY_LEFTARROW ? -1 : 1;
            if (cols > 1)
                Step(d);
            else if (it && it->step && !it->off)
            {
                it->step(d);
                settings_changed = true;
                S_StartLocalAmbSound(sfx_menu_adjust);
            }
            break;
        }
        case KEY_ENTER:
        case KEY_KPADENTER:
        case KEY_SPACE:
            if (!it || it->off)
                break;
            S_StartLocalAmbSound(sfx_menu_choose);
            if (it->go)
            {
                // a copy: what it does may leave this page
                const std::function<void()> go = it->go;
                go();
            }
            else if (it->step)
            {
                it->step(1);
                settings_changed = true;
            }
            break;
        case KEY_ESCAPE:
        case KEY_BACKSPACE: Back(); break;
        case KEY_PGUP:
        case 'q': SwitchTab(Top().tab - 1); break;
        case KEY_PGDN:
        case KEY_TAB:
        case 'e': SwitchTab(Top().tab + 1); break;
        case 'x':
            if (Top().page == HOME && !InGame())
            {
                S_StartLocalAmbSound(sfx_menu_close);
                Menu::Close(true);
            }
            else if (it && it->reset && !it->off)
            {
                it->reset();
                settings_changed = true;
                S_StartLocalAmbSound(sfx_menu_adjust);
            }
            break;
        case 'y':
        case KEY_DELETE:
            if ((Top().page == LOAD || Top().page == SAVE) && Top().row < int(saves.size()) && saves[Top().row].used)
            {
                delete_slot = Top().row;
                M_Ask(("Delete " + items[delete_slot].name + "?\nIt can't be brought back.").c_str(), [](int c) {
                    if (c != 'y')
                        return;
                    const bool had = !InGame() && Newest() >= 0;
                    DeleteSave(delete_slot);
                    ReadSaves();
                    if (had && Newest() < 0 && path[0].row > 0)
                        path[0].row--; // "Continue" is gone from the title menu
                });
            }
            break;
        case 'p':
            if (InGame())
            {
                SaveSettings();
                Menu::Close(true);
            }
            break;
        default: break;
    }
}

} // namespace modern

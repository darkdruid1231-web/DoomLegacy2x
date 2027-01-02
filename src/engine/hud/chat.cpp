// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief The chat window at the bottom left, and what happens to the others at the top right.

#include "chat.h"

#include <algorithm>
#include <deque>

#include "command.h"
#include "console.h"
#include "cvars.h"
#include "d_event.h"
#include "doomdef.h"
#include "g_game.h"
#include "g_input.h"
#include "g_player.h"
#include "hud.h"
#include "i_pad.h"
#include "i_system.h"
#include "keys.h"
#include "m_menu.h"
#include "match_screens.h"
#include "modern.h"
#include "modern_draw.h"
#include "n_interface.h"
#include "padextras.h"
#include "s_sound.h"
#include "screen.h"
#include "sounds.h"
#include "splitlayout.h"
#include "v_canvas.h"
#include "v_video.h"

using namespace modern;

static CV_PossibleValue_t showchat_cons_t[] = {{0, "Off"}, {1, "On"}, {0, NULL}};
static consvar_t cv_showchat = {"showchat", "1", CV_SAVE, showchat_cons_t};

namespace chat
{

consvar_t &Setting()
{
    return cv_showchat;
}

void Register()
{
    cv_showchat.Reg();
}

struct Said
{
    std::string name, text;
    int color;
    bool team;
    tic_t when;
};
static std::deque<Said> said;

struct Told
{
    std::vector<Part> parts;
    tic_t when;
};
static std::deque<Told> told;

static const size_t KEPT = 60, LONGEST = 120;
static const tic_t SHOWN = 9 * TICRATE, FADES = TICRATE, TOLD = 6 * TICRATE;

static bool open = false, to_team = false;
static int speaker = 0; ///< seat
static int back = 0;    ///< lines scrolled up
static std::string typed;

static bool Elsewhere()
{
    return game.netgame && (!game.server || cv_allownewplayers.value || (game.net && !game.net->client_con.empty()));
}

static bool Place()
{
    return game.state == GameInfo::GS_LEVEL || game.state == GameInfo::GS_INTERMISSION;
}

bool Available()
{
    return modern::Wanted() && cv_showchat.value && !demoplayback && Elsewhere();
}

static const PlayerInfo *Speaker()
{
    return speaker >= 0 && speaker < NUM_LOCALHUMANS ? LocalPlayers[speaker].info : NULL;
}

static bool Teams()
{
    return cv_deathmatch.value && cv_teamplay.value;
}

bool Open()
{
    // the game may have ended meanwhile
    if (open && (!Available() || !Place() || !Speaker()))
        Close();
    return open;
}

void Start(int seat)
{
    speaker = seat;
    if (open || !Available() || !Place() || !Speaker())
        return;
    open = true;
    back = 0;
    typed.clear();
    to_team = to_team && Teams();
    I_StartTyping(0, 120, BASEVIDWIDTH / 2, 40);
}

void Close()
{
    if (open)
        I_StopTyping();
    open = false;
}

static void Send()
{
    const PlayerInfo *p = Speaker();
    const size_t from = typed.find_first_not_of(' ');
    if (p && from != std::string::npos)
        game.net->SendChat(p->number, to_team ? -p->number : 0, typed.substr(from).c_str());
    Close();
}

void Press(Button b)
{
    if (!Open())
        return;
    switch (b)
    {
        case SEND: Send(); break;
        case CLOSE: Close(); break;
        case ERASE:
            if (!typed.empty())
                typed.resize(typed.size() - 1);
            break;
        case TEAM: to_team = !to_team && Teams(); break;
    }
}

bool Responder(const event_t *ev)
{
    // a key that was held when the window opened is let go as ever
    if (ev->type != ev_keydown || Menu::active || con.IsOpen())
        return false;
    const int key = ev->data1;
    if (!Open())
    {
        if ((key != commoncontrols[gk_talk][0] && key != commoncontrols[gk_talk][1]) || !Available() || !Place())
            return false;
        Start(0);
        return open;
    }
    const int c = ev->data2;
    if (key == KEY_ENTER || key == KEY_KPADENTER)
        Press(SEND);
    else if (key == KEY_ESCAPE)
        Press(CLOSE);
    else if (key == KEY_BACKSPACE)
        Press(ERASE);
    else if (key == KEY_TAB)
        Press(TEAM);
    else if (key == KEY_PGUP || key == KEY_MOUSEWHEELUP)
        back++; // Draw knows how far
    else if (key == KEY_PGDN || key == KEY_MOUSEWHEELDOWN)
        back = std::max(0, back - 1);
    else if (key >= KEY_MOUSE1)
        return false; // shooting is no writing
    else if (((c >= ' ' && c < 127) || (key >= ' ' && key < 127)) && typed.size() < LONGEST)
        typed += char(c >= ' ' && c < 127 ? c : key);
    return true;
}

/// Nobody sends us colors, or beeps.
static std::string Plain(const std::string &s)
{
    std::string r;
    for (char c : s)
        if (byte(c) >= ' ')
            r += c;
    return r;
}

bool Heard(const std::string &name, int color, bool team, const std::string &text)
{
    if (!modern::Wanted() || !Elsewhere())
        return false;
    // in the console as ever
    CONS_Printf("%s%s: %s\n", team ? "[Team] " : "", name.c_str(), Plain(text).c_str());
    if (!cv_showchat.value)
        return true;
    said.push_back(Said{name, Plain(text), color, team, tic_t(I_GetTics())});
    while (said.size() > KEPT)
        said.pop_front();
    if (back)
        back++; // the lines being read stay where they are
    S_StartLocalAmbSound(sfx_message);
    return true;
}

void Tell(const std::vector<Part> &line)
{
    told.push_back(Told{line, tic_t(I_GetTics())});
    while (told.size() > 5)
        told.pop_front();
}

void Notice(const std::string &text)
{
    if (!modern::Wanted())
    {
        CONS_Message("%s\n", text.c_str());
        return;
    }
    CONS_Printf("%s\n", text.c_str());
    for (auto &p : game.Players)
        if (p.second && !p.second->name.empty() && text.compare(0, p.second->name.size() + 1, p.second->name + " ") == 0)
        {
            // the number is for the console
            const std::string what = text.substr(0, text.find(" (player "));
            Tell({{p.second->name, p.second->Color()}, {Plain(what.substr(min(what.size(), p.second->name.size()))), -1}});
            return;
        }
    Tell({{Plain(text), -1}});
}

//===========================================================================
//  Drawing
//===========================================================================

/// One line of the window: the name only on the first of a message.
struct Line
{
    std::string name, text;
    int color;
    float alpha;
};

static const float SIZE = 23, PITCH = 29;

static std::vector<Line> Lines(float w)
{
    std::vector<Line> r;
    const tic_t now = I_GetTics();
    for (const Said &s : said)
    {
        const tic_t age = now - s.when;
        if (!open && age > SHOWN)
            continue;
        const float alpha = open || age + FADES < SHOWN ? 1 : float(SHOWN - age) / FADES;
        const std::string name = (s.team ? "[Team] " : "") + s.name + ": ";
        // the first line begins after the name
        const float indent = canvas::TextWidth(BODY, SIZE, name), blank = canvas::TextWidth(BODY, SIZE, " ");
        const std::string gap(size_t(indent / max(1.0f, blank)), ' ');
        std::string first = s.text, rest;
        while (canvas::TextWidth(BODY, SIZE, first) > w - indent)
        {
            size_t cut = first.rfind(' ');
            if (cut == std::string::npos || cut == 0)
                cut = first.size() - 1; // one long word
            first.resize(cut);
        }
        rest = s.text.substr(first.size());
        r.push_back(Line{name, first, s.color, alpha});
        if (!rest.empty())
            for (const std::string &l : canvas::Wrap(BODY, SIZE, w, rest.substr(rest[0] == ' ')))
                r.push_back(Line{"", l, -1, alpha});
    }
    return r;
}

static void DrawWindow()
{
    const bool typing = Open();
    const float w = 470, x = 18;
    // over the status bar of whoever is at the bottom left
    float none = 0, bar = 0;
    if (game.state == GameInfo::GS_LEVEL)
    {
        int cols = 1, rows = 1;
        SplitGrid(1 + cv_splitscreen.value, cols, rows);
        bar = float(hud.stbarheight) / SplitShrink(1 + cv_splitscreen.value);
        canvas::ToPage(none, bar);
        float zero = 0;
        none = 0;
        canvas::ToPage(none, zero);
        bar -= zero;
    }
    else
        bar = 56; // the last line there tells what comes next
    const float foot = canvas::Height() - bar - 16;
    std::vector<Line> lines = Lines(w - 28);
    const int room = typing ? 8 : 5, n = int(lines.size());
    back = typing ? max(0, min(back, n - room)) : 0;
    const int last = n - back, first = max(0, last - room);

    float y = foot;
    if (typing)
    {
        const float h = (last - first) * PITCH + 92;
        y = foot - h;
        Panel(x, y, w, h, 0.8f);
        y += 10 + PITCH / 2;
    }
    else
    {
        if (!n)
            return;
        y -= (last - first) * PITCH - PITCH / 2;
        canvas::Shade(x, y - PITCH / 2 - 4, w, (last - first) * PITCH + 8, BLACK, 0.55f * lines[last - 1].alpha, 0.1f);
    }
    for (int i = first; i < last; i++, y += PITCH)
    {
        const Line &l = lines[i];
        float at = x + 14;
        canvas::Text(BODY, SIZE, at + 1.5f, y + 1.5f, BLACK, l.name + l.text, l.alpha * 0.8f);
        if (!l.name.empty())
            at += canvas::Text(BODY, SIZE, at, y, match::Lettering(l.color), l.name, l.alpha);
        canvas::Text(BODY, SIZE, at, y, WHITE, l.text, l.alpha);
    }
    if (!typing)
        return;

    y += 6;
    canvas::Fill(x + 8, y - 17, w - 16, 36, Look().b, 0.8f);
    std::string to = to_team ? "To the team: " : "To all: ";
    if (cv_splitscreen.value)
        to = Speaker()->name + (to_team ? " to the team: " : " to all: ");
    float at = x + 14 + canvas::Text(BODY, SIZE, x + 14, y, Look().accent, to);
    std::string shown = typed + (I_GetTics() / 12 & 1 ? "_" : "");
    // the end of what is typed stays in sight
    while (canvas::TextWidth(BODY, SIZE, typed + "_") > x + w - 14 - at && !shown.empty() &&
           canvas::TextWidth(BODY, SIZE, shown) > x + w - 30 - at)
        shown.erase(0, 1);
    canvas::Text(BODY, SIZE, at, y, WHITE, shown);
    y += 38;
    const bool pad = PadNames();
    std::vector<std::pair<std::string, std::string>> hints;
    if (Teams() && !TouchNames())
        hints.push_back({std::string(pad ? I_PadButtonName(padextras::Y) : "Tab"), std::string(to_team ? "to all" : "to the team")});
    hints.push_back({std::string(pad ? I_PadButtonName(padextras::A) : "Enter"), std::string("send")});
    hints.push_back({TouchNames() ? "Tap the game" : pad ? I_PadButtonName(padextras::B) : "Esc", std::string("close")});
    if (n > room)
        hints.push_back({std::string(pad ? "Up, down" : "PgUp"), std::string("older")});
    at = x + 14;
    for (auto &h : hints)
    {
        at += canvas::Text(BODY, 19, at, y, WHITE, h.first) + 7;
        at += canvas::Text(BODY, 19, at, y, DIM, h.second) + 22;
    }
}

static float Width(const Told &t)
{
    float w = 0;
    for (const Part &p : t.parts)
        w += canvas::TextWidth(BODY, 21, p.text);
    return w;
}

float Under(float x, float top)
{
    float y = top, end = top;
    for (const Told &t : told)
    {
        y += 32;
        if (I_GetTics() - t.when <= TOLD && canvas::Width() - 34 - Width(t) < x)
            end = y;
    }
    return end;
}

static void DrawTold(float y)
{
    const tic_t now = I_GetTics();
    while (!told.empty() && now - told.front().when > TOLD)
        told.pop_front();
    for (const Told &t : told)
    {
        const tic_t age = now - t.when;
        const float alpha = age + FADES < TOLD ? 1 : float(TOLD - age) / FADES;
        const float w = Width(t);
        float x = canvas::Width() - 24 - w;
        canvas::Fill(x - 10, y - 14, w + 22, 28, BLACK, 0.5f * alpha);
        for (const Part &p : t.parts)
            x += canvas::Text(BODY, 21, x, y, p.color < 0 ? PAPER : match::Lettering(p.color), p.text, alpha);
        y += 32;
    }
}

void Draw(float top)
{
    if (!modern::Wanted() || Menu::active || !Place())
        return;
    const bool lines = Available() && (open || !said.empty());
    if (!lines && told.empty())
        return;
    canvas::Begin();
    if (game.state == GameInfo::GS_LEVEL)
        DrawTold(top);
    if (lines)
        DrawWindow();
    canvas::End();
}

std::string Describe()
{
    return Open() ? std::string(", chat to ") + (to_team ? "the team: " : "all: ") + typed : "";
}

} // namespace chat

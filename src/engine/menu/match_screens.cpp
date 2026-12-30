// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief What a co-op or deathmatch game shows over the view and at the end of a level.
///
/// All of it is read from the game when it is drawn and changes nothing there: every machine of a
/// netgame has the same players, frags and counts.

#include <algorithm>
#include <deque>
#include <map>

#include "match_screens.h"

#include "doomdef.h"
#include "command.h"
#include "cvars.h"
#include "g_game.h"
#include "g_map.h"
#include "g_pawn.h"
#include "g_player.h"
#include "g_team.h"
#include "g_input.h"
#include "hardware/oglrenderer.hpp"
#include "i_video.h"
#include "keys.h"
#include "i_pad.h"
#include "m_menu.h"
#include "modern.h"
#include "modern_draw.h"
#include "padextras.h"
#include "r_render.h"
#include "screen.h"
#include "skincolors.h"
#include "splitlayout.h"
#include "v_canvas.h"

extern vector<PlayerInfo *> ViewPlayers;

using namespace modern;

namespace match
{

static const Rgb GOOD = {70, 160, 60}, LOW = {214, 60, 40};

static Rgb ColorOf(int color)
{
    const padextras::Rgb c = padextras::Light(color);
    return {c.r, c.g, c.b};
}

/// For names: a dark color is hard to read over the game.
static Rgb Lettering(int color)
{
    Rgb c = ColorOf(color);
    const int light = max(c.r, max(c.g, c.b)), more = max(0, 200 - light) * 2 / 3 + (c.r + c.g < 120 ? 90 : 0);
    c.r = byte(min(255, c.r + more));
    c.g = byte(min(255, c.g + more));
    c.b = byte(min(255, c.b + more));
    return c;
}

static Rgb ColorOf(const PlayerInfo *p)
{
    return ColorOf(p->options.color);
}

/// Those who play, not those who only watch.
static std::vector<const PlayerInfo *> Playing()
{
    std::vector<const PlayerInfo *> v;
    for (auto &i : game.Players)
        if (!i.second->spectator)
            v.push_back(i.second);
    return v;
}

bool Active()
{
    return modern::Wanted() && game.multiplayer && game.Players.size() > 1;
}

/// How often this player was fragged, by themselves too.
static int Deaths(const PlayerInfo *p)
{
    int n = 0;
    for (auto &i : game.Players)
    {
        auto f = i.second->Frags.find(p->number);
        if (f != i.second->Frags.end())
            n += f->second;
    }
    return n;
}

static int TeamScore(const PlayerInfo *p)
{
    return cv_teamplay.value && p->team > 0 && p->team < int(game.teams.size()) ? game.teams[p->team]->score : 0;
}

/// The best first.
static std::vector<const PlayerInfo *> Order(bool dm)
{
    std::vector<const PlayerInfo *> v = Playing();
    std::stable_sort(v.begin(), v.end(), [dm](const PlayerInfo *a, const PlayerInfo *b) {
        if (!dm)
            return a->kills > b->kills;
        if (TeamScore(a) != TeamScore(b))
            return TeamScore(a) > TeamScore(b);
        if (a->team != b->team && cv_teamplay.value)
            return a->team < b->team;
        if (a->score != b->score)
            return a->score > b->score;
        return Deaths(a) < Deaths(b);
    });
    return v;
}

static std::string Nth(int n)
{
    return std::to_string(n) + (n == 1 ? "st" : n == 2 ? "nd" : n == 3 ? "rd" : "th");
}

/// Equal frags share a place.
static int Place(const PlayerInfo *p)
{
    int n = 1;
    for (const PlayerInfo *o : Playing())
        n += o->score > p->score;
    return n;
}

std::string PlaceAfterName(const PlayerInfo *p)
{
    return Active() && cv_deathmatch.value && !p->spectator ? ", " + Nth(Place(p)) : "";
}

static bool Dead(const PlayerInfo *p)
{
    return p->mp && !p->spectator && (!p->pawn || (p->pawn->flags & MF_CORPSE));
}

//===========================================================================
//  What the game tells
//===========================================================================

struct Kill
{
    std::string killer, victim;
    int killer_color, victim_color;
    bool self;
    tic_t when;
};
static std::deque<Kill> kills;

struct Death
{
    std::string by, how;
};
static std::map<int, Death> deaths; ///< of players on this screen, until they are back

void Fragged(const PlayerInfo *killer, const PlayerInfo *victim)
{
    Kill k = {killer->name, victim->name, killer->options.color, victim->options.color, killer == victim, game.tic};
    kills.push_back(k);
    while (kills.size() > 5)
        kills.pop_front();
    if (std::find(ViewPlayers.begin(), ViewPlayers.end(), victim) != ViewPlayers.end())
        deaths[victim->number].by = killer == victim ? "" : killer->name;
}

void Heard(const PlayerInfo *p, const std::string &msg)
{
    // every line about a death begins with whose it is
    if (!Dead(p) || msg.compare(0, p->name.size(), p->name) != 0)
        return;
    std::string s;
    for (char c : msg)
        if (byte(c) >= ' ')
            s += c;
    if (deaths[p->number].how.empty())
        deaths[p->number].how = s;
}

//===========================================================================
//  Friends
//===========================================================================

struct Friend
{
    std::string name;
    int color, health;
    float x, y; ///< pixels
    float size;
    SplitCell cell;
};
static std::vector<Friend> friends;

static bool OnScreen(const vec_t<fixed_t> &at, float &x, float &y)
{
    if (rendermode == render_opengl)
        return oglrenderer->WhereOnScreen(at.x.Float(), at.y.Float(), at.z.Float(), x, y);
    return R.WhereOnScreen(at, x, y);
}

void LookForFriends(const PlayerInfo *p)
{
    if (!Active() || !p->mp || !p->pov || !p->pawn)
        return;
    const bool dm = cv_deathmatch.value;
    if (dm && !cv_teamplay.value)
        return;
    const int views = min(int(ViewPlayers.size()), cv_splitscreen.value + 1);
    SplitCell cell = {0, 0, vid.width, vid.height};
    if (cv_splitscreen.value)
        for (int i = 0; i < views; i++)
            if (ViewPlayers[i] == p)
                cell = SplitViewCell(1 + cv_splitscreen.value, i, vid.width, vid.height);
    for (const PlayerInfo *o : Playing())
    {
        if (o == p || o->mp != p->mp || !o->pawn || Dead(o) || o->pawn == p->pov || (dm && o->team != p->team))
            continue;
        vec_t<fixed_t> head = o->pawn->pos;
        const float dx = (head.x - p->pov->pos.x).Float(), dy = (head.y - p->pov->pos.y).Float();
        const float far_off = sqrtf(dx * dx + dy * dy);
        if (far_off > 3000)
            continue;
        head.z += o->pawn->height + 8;
        Friend f;
        if (!OnScreen(head, f.x, f.y) || f.x < cell.x || f.x >= cell.x + cell.w || f.y < cell.y ||
            f.y >= cell.y + cell.h || !p->mp->CheckSight(p->pov, o->pawn))
            continue;
        f.name = o->name;
        f.color = o->options.color;
        f.health = max(0, o->pawn->health);
        f.size = far_off < 400 ? 24 : far_off > 1500 ? 18 : 24 - 6 * (far_off - 400) / 1100;
        f.cell = cell;
        friends.push_back(f);
    }
}

static void HealthBar(float x, float y, float w, float h, int health)
{
    canvas::Fill(x, y, w, h, BLACK, 0.7f);
    canvas::Fill(x + 1, y + 1, (w - 2) * min(health, 100) / 100.0f, h - 2, health < 35 ? LOW : GOOD);
}

static void DrawFriends()
{
    for (Friend &f : friends)
    {
        float left = f.cell.x, right = f.cell.x + f.cell.w, x = f.x, y = f.y, none = 0;
        canvas::ToPage(left, none);
        canvas::ToPage(right, none);
        canvas::ToPage(x, y);
        const float w = canvas::TextWidth(BODY, f.size, f.name);
        x = max(left + w / 2 + 4, min(x, right - w / 2 - 4));
        canvas::Text(BODY, f.size, x - w / 2 + 1.5f, y - 18 + 1.5f, BLACK, f.name, 0.9f);
        canvas::Text(BODY, f.size, x - w / 2, y - 18, Lettering(f.color), f.name);
        HealthBar(x - 27, y - 5, 54, 6, f.health);
    }
    friends.clear();
}

/// The others, at the top right.
static void DrawTeam(const PlayerInfo *me)
{
    const float w = 268, x = canvas::Width() - w - 12;
    float y = 12;
    for (const PlayerInfo *p : Playing())
    {
        if (p == me)
            continue;
        if (y > 12 + 34 * 7)
            break;
        const int health = p->pawn ? max(0, p->pawn->health) : 0;
        canvas::Fill(x, y, w, 32, BLACK, 0.5f);
        canvas::Fill(x, y, 6, 32, ColorOf(p));
        Fit(BODY, 21, x + 14, y + 16, 118, PAPER, p->name);
        if (Dead(p))
            canvas::Text(BODY, 20, x + 142, y + 16, LOW, "down");
        else
        {
            HealthBar(x + 142, y + 10, 70, 12, health);
            const std::string s = std::to_string(health);
            canvas::Text(BODY, 21, x + w - 10 - canvas::TextWidth(BODY, 21, s), y + 16, health < 35 ? LOW : WHITE, s);
        }
        y += 34;
    }
}

//===========================================================================
//  The race
//===========================================================================

static std::string TimeLeft(const PlayerInfo *p)
{
    if (!cv_timelimit.value || !p || !p->mp)
        return "";
    const int left = cv_timelimit.value * 60 - int(p->mp->maptic / TICRATE);
    return modern::Clock(max(0, left)) + " left";
}

static std::string Limits(const PlayerInfo *p)
{
    std::string s = cv_fraglimit.value > 0 ? "First to " + std::to_string(cv_fraglimit.value) : "";
    const std::string t = TimeLeft(p);
    return s + (s.empty() || t.empty() ? "" : ", ") + t;
}

static std::string Leader(const PlayerInfo *me)
{
    if (cv_teamplay.value)
    {
        const TeamInfo *best = NULL;
        bool even = false;
        for (size_t i = 1; i < game.teams.size(); i++)
        {
            even = best && game.teams[i]->score == best->score ? true : even;
            if (!best || game.teams[i]->score > best->score)
            {
                best = game.teams[i];
                even = false;
            }
        }
        if (best)
            return even ? "The teams are even" : best->name + " leads with " + std::to_string(best->score);
    }
    const std::vector<const PlayerInfo *> v = Order(true);
    const PlayerInfo *best = v[0];
    if (v.size() > 1 && v[1]->score == best->score)
        return "Even at " + std::to_string(best->score);
    if (best == me)
        return "You lead with " + std::to_string(best->score);
    return best->name + " leads with " + std::to_string(best->score);
}

static void DrawRace(const PlayerInfo *me)
{
    std::vector<std::string> parts;
    if (!me->spectator)
        parts.push_back(Nth(Place(me)) + " of " + std::to_string(Playing().size()));
    parts.push_back(Leader(me));
    if (cv_fraglimit.value > 0)
        parts.push_back("First to " + std::to_string(cv_fraglimit.value));
    if (cv_timelimit.value)
        parts.push_back(TimeLeft(me));
    float w = 0;
    for (const std::string &s : parts)
        w += canvas::TextWidth(BODY, 22, s) + 28;
    float x = canvas::Width() - w - 12;
    canvas::Fill(x, 12, w, 38, BLACK, 0.6f);
    canvas::Fill(x, 12, w, 3, ColorOf(me));
    for (size_t i = 0; i < parts.size(); i++)
    {
        if (i)
            canvas::Fill(x, 20, 1, 24, PAPER, 0.3f);
        x += 14;
        x += canvas::Text(BODY, 22, x, 32, i ? PAPER : WHITE, parts[i]) + 14;
    }

    // who got whom, in their colors
    float y = 72;
    while (!kills.empty() && (game.tic < kills.front().when || game.tic - kills.front().when > 6 * TICRATE))
        kills.pop_front();
    for (const Kill &k : kills)
    {
        const std::string mid = k.self ? " got themselves" : " got ";
        const std::string victim = k.self ? "" : k.victim;
        const float a = canvas::TextWidth(BODY, 21, k.killer), b = canvas::TextWidth(BODY, 21, mid),
                    c = canvas::TextWidth(BODY, 21, victim);
        x = canvas::Width() - 24 - a - b - c;
        canvas::Fill(x - 10, y - 14, a + b + c + 22, 28, BLACK, 0.5f);
        canvas::Text(BODY, 21, x, y, Lettering(k.killer_color), k.killer);
        canvas::Text(BODY, 21, x + a, y, PAPER, mid);
        canvas::Text(BODY, 21, x + a + b, y, Lettering(k.victim_color), victim);
        y += 32;
    }
}

//===========================================================================
//  The list
//===========================================================================

struct Row
{
    std::string name;
    Rgb color;
    bool mine;
    std::vector<std::string> cells;
};

static bool OnThisScreen(const PlayerInfo *p)
{
    return std::find(ViewPlayers.begin(), ViewPlayers.end(), p) != ViewPlayers.end();
}

static std::vector<Row> Rows(bool dm, std::vector<std::string> &heads)
{
    heads = dm ? std::vector<std::string>{"Frags", "Deaths"} : std::vector<std::string>{"Health", "Kills", "Items"};
    std::vector<Row> rows;
    for (const PlayerInfo *p : Order(dm))
    {
        Row r = {p->name, ColorOf(p), OnThisScreen(p), {}};
        if (dm)
            r.cells = {std::to_string(p->score), std::to_string(Deaths(p))};
        else
            r.cells = {Dead(p) ? "down" : std::to_string(p->pawn ? max(0, p->pawn->health) : 0),
                       std::to_string(p->kills), std::to_string(p->items)};
        rows.push_back(r);
    }
    return rows;
}

/// Returns where it ends.
static float Table(float x, float y, float w, float pitch, const std::vector<std::string> &heads,
                   const std::vector<Row> &rows)
{
    const float size = min(25.0f, pitch * 0.62f), column = min(96.0f, w * (heads.size() > 2 ? 0.18f : 0.22f));
    auto right = [&](size_t i, float at, Rgb c, float s, const std::string &t) {
        const float edge = x + w - 12 - (heads.size() - 1 - i) * column;
        canvas::Text(BODY, s, edge - canvas::TextWidth(BODY, s, t), at, c, t);
    };
    canvas::Text(BODY, size * 0.85f, x + 12, y + pitch / 2, DIM, "Player");
    for (size_t i = 0; i < heads.size(); i++)
        right(i, y + pitch / 2, DIM, size * 0.85f, heads[i]);
    y += pitch;
    for (const Row &r : rows)
    {
        if (r.mine)
            canvas::Fill(x, y, w, pitch - 2, Look().a, 0.55f);
        canvas::Fill(x + 12, y + pitch / 2 - size * 0.4f, size * 0.7f, size * 0.75f, r.color);
        Fit(BODY, size, x + 20 + size * 0.8f, y + pitch / 2, w - 32 - size - heads.size() * column, r.mine ? WHITE : PAPER, r.name);
        for (size_t i = 0; i < r.cells.size() && i < heads.size(); i++)
            right(i, y + pitch / 2, r.mine ? WHITE : PAPER, size, r.cells[i]);
        y += pitch;
    }
    return y;
}

/// Which button brings this player back.
static std::string UseButton(const PlayerInfo *p)
{
    for (int i = 0; i < NUM_LOCALHUMANS; i++)
        if (LocalPlayers[i].info == p)
        {
            if (i > 0 ? !I_PadOf(i).empty() : PadNames())
                return I_PadButtonName(padextras::A);
            return KeyNames(gamecontrol[LocalPlayers[i].controlkeyset][gc_use]);
        }
    return "Use";
}

/// Who did it, and how to go on.  In a box of the page.
static void DrawDied(const PlayerInfo *p, float x, float y, float w, float h, bool line)
{
    const Death d = deaths.count(p->number) ? deaths[p->number] : Death();
    const std::string head = d.by.empty() ? "You died" : d.by + " got you";
    const float size = max(20.0f, min(46.0f, min(w * 0.075f, h * 0.27f)));
    const float mid = x + w / 2;
    float fit = size;
    while (fit > 14 && canvas::TextWidth(HEAD, fit, head) > w - 24)
        fit -= 1;
    canvas::Shade(x, y, w / 2, h, BLACK, 0, 0.65f);
    canvas::Shade(mid, y, w / 2, h, BLACK, 0.65f, 0);
    Centred(HEAD, fit, mid, y + h * 0.3f, Look().title, head);
    if (line && !d.how.empty())
        Centred(BODY, 24, mid, y + h * 0.3f + size * 0.95f, PAPER, d.how);
    const std::string button = UseButton(p), what = "Back into the game";
    const float bs = max(16.0f, size * 0.5f), pw = max(bs * 1.8f, canvas::TextWidth(BODY, bs, button) + bs),
                tw = canvas::TextWidth(BODY, bs * 1.15f, what), by = y + h - bs * 1.4f;
    const float bx = mid - (pw + 10 + tw) / 2;
    canvas::Pill(bx, by - bs * 0.9f, pw, bs * 1.8f, Rgb{18, 14, 13});
    Centred(BODY, bs, bx + pw / 2, by, WHITE, button);
    canvas::Text(BODY, bs * 1.15f, bx + pw + 10, by, WHITE, what);
}

/// A cell of the split screen, in the page.
static void CellBox(int cell, float &x, float &y, float &w, float &h)
{
    const SplitCell c = SplitViewCell(1 + cv_splitscreen.value, cell, vid.width, vid.height);
    x = c.x;
    y = c.y;
    w = c.w;
    h = c.h;
    canvas::ToPage(x, y);
    canvas::ToPage(w, h);
}

static void DrawList(float x, float y, float w, float h, const std::string &title, const std::string &under)
{
    std::vector<std::string> heads;
    const std::vector<Row> rows = Rows(cv_deathmatch.value, heads);
    const float top = min(64.0f, h * 0.16f);
    const float pitch = min(40.0f, (h - top - 14) / (rows.size() + 1));
    if (pitch < 14)
        return;
    Fit(HEAD, top * 0.5f, x + 16, y + top * 0.55f, w * 0.5f, Look().title, title);
    if (!under.empty())
        canvas::Text(BODY, top * 0.36f, x + w - 16 - canvas::TextWidth(BODY, top * 0.36f, under), y + top * 0.55f, PAPER, under);
    Table(x + 8, y + top, w - 16, pitch, heads, rows);
}

void DrawInGame(bool scores)
{
    for (const PlayerInfo *p : ViewPlayers)
        if (!Dead(p))
            deaths.erase(p->number);
    if (Menu::active || ViewPlayers.empty())
    {
        friends.clear();
        return;
    }
    const PlayerInfo *me = ViewPlayers[0];
    const bool dm = cv_deathmatch.value;
    const std::string title = dm ? "Scores" : "Together";
    canvas::Begin();
    const float W = canvas::Width(), H = canvas::Height();
    DrawFriends();
    float x, y, w, h;
    if (cv_splitscreen.value)
    {
        const int players = 1 + cv_splitscreen.value;
        int cols, rows;
        SplitGrid(players, cols, rows);
        for (int i = 0; i < players && i < int(ViewPlayers.size()); i++)
            if (Dead(ViewPlayers[i]))
            {
                CellBox(i, x, y, w, h);
                DrawDied(ViewPlayers[i], x, y + h * 0.2f, w, h * 0.45f, false);
            }
        const std::string limits = dm ? Limits(me) : "";
        for (int i = players; i < cols * rows; i++)
        {
            CellBox(i, x, y, w, h);
            canvas::Fill(x + 2, y + 2, w - 4, h - 4, Look().panel);
            DrawList(x, y, w, h, title, limits);
        }
        if (cols * rows == players && !limits.empty())
        {
            // where the views meet
            const float tw = canvas::TextWidth(BODY, 20, limits) + 28;
            canvas::Pill(W / 2 - tw / 2, H / 2 - 15, tw, 30, Rgb{18, 14, 13});
            Centred(BODY, 20, W / 2, H / 2, WHITE, limits);
        }
        if (scores && cols * rows == players && !Dead(me))
        {
            h = 90 + 40 * (Playing().size() + 1);
            Panel(W / 2 - 320, (H - h) / 2, 640, h, 0.92f);
            DrawList(W / 2 - 320, (H - h) / 2, 640, h, title, limits);
        }
        canvas::End();
        return;
    }
    if (dm)
        DrawRace(me);
    else
        DrawTeam(me);
    const bool dead = Dead(me);
    if (dead)
        DrawDied(me, W / 2 - 420, 126, 840, dm ? 170 : 200, true);
    if (scores)
    {
        // above the status bar
        const float room = H - 310 - 130;
        h = min(room, 74.0f + 40 * (Playing().size() + 1));
        Panel(W / 2 - 320, 306, 640, h, 0.85f);
        DrawList(W / 2 - 320, 306, 640, h, title, "");
    }
    canvas::End();
}

//===========================================================================
//  The end of a level
//===========================================================================

/// The three best, in their own colors.
static void Podium(const std::vector<const PlayerInfo *> &order, float x, float y, float w, float h)
{
    static const int AT[3] = {1, 0, 2};
    static const float HIGH[3] = {150, 108, 76};
    const float each = w / 3;
    for (int i = 0; i < 3; i++)
    {
        const int n = AT[i];
        if (n >= int(order.size()))
            continue;
        const PlayerInfo *p = order[n];
        const Rgb c = ColorOf(p);
        const int place = cv_deathmatch.value && !cv_teamplay.value ? min(3, Place(p)) : n + 1;
        const float high = HIGH[place - 1], px = x + i * each, top = y + h - high;
        DrawMarine(p->options.ptype, p->options.color, px, top - 200, each, 214);
        canvas::Fill(px + 3, top, each - 6, high, Rgb{30, 24, 22});
        canvas::Shade(px + 3, top, each - 6, high, c, 0.75f, 0.15f, true);
        canvas::Fill(px + 3, top, each - 6, 5, c);
        Centred(HEAD, 44, px + each / 2, top + 38, WHITE, std::to_string(place));
        Fit(BODY, 21, px + max(8.0f, (each - canvas::TextWidth(BODY, 21, p->name)) / 2), y + h + 20, each - 14, PAPER, p->name);
    }
}

/// Who was after whom.
static std::string Rivals(const std::vector<const PlayerInfo *> &v)
{
    const PlayerInfo *by = NULL, *of = NULL;
    int most = 1; // once is no story
    for (const PlayerInfo *a : v)
        for (const PlayerInfo *b : v)
        {
            auto f = a->Frags.find(b->number);
            if (a != b && f != a->Frags.end() && f->second > most)
            {
                most = f->second;
                by = a;
                of = b;
            }
        }
    return by ? by->name + " got " + of->name + " " + std::to_string(most) + " times." : "";
}

void DrawTally(const Tally &t)
{
    const bool dm = cv_deathmatch.value;
    std::vector<const PlayerInfo *> order = Order(dm);
    if (order.empty())
        return;
    canvas::Begin();
    const float W = canvas::Width(), H = canvas::Height(), X = (W - 1280) / 2;
    canvas::Fill(0, 0, W, H, Look().shade, 0.6f);

    std::string title = t.map + " finished";
    if (dm)
    {
        const bool even = order.size() > 1 && (cv_teamplay.value ? TeamScore(order[0]) == TeamScore(order[1]) && order[0]->team != order[1]->team
                                                                  : order[0]->score == order[1]->score);
        const int team = cv_teamplay.value ? order[0]->team : 0;
        title = even ? "It is a draw" : (team > 0 && team < int(game.teams.size()) ? game.teams[team]->name : order[0]->name) + " wins";
    }
    float size = 54;
    while (size > 24 && canvas::TextWidth(HEAD, size, title) > 1160)
        size -= 2;
    Centred(HEAD, size, W / 2, 62, Look().title, title);

    Podium(order, X + 50, 210, 500, 400);

    const float x = X + 590, w = 640;
    std::vector<std::string> heads;
    std::vector<Row> rows;
    std::string head = t.map, note;
    if (dm)
    {
        rows = Rows(true, heads);
        note = Rivals(order);
    }
    else
    {
        heads = {"Kills", "Items", "Secrets"};
        int kills = 0;
        const PlayerInfo *finder = NULL;
        for (const PlayerInfo *p : order)
        {
            kills += p->kills;
            if (p->items > (finder ? finder->items : 0))
                finder = p;
            Row r = {p->name, ColorOf(p), OnThisScreen(p), {}};
            for (const Tally::Counted &c : t.players)
                if (c.player == p)
                    r.cells = {std::to_string(c.kills) + "%", std::to_string(c.items) + "%", std::to_string(c.secrets) + "%"};
            rows.push_back(r);
        }
        if (t.counted)
        {
            head = "Together: " + std::to_string(min(100, kills * 100 / max(1, t.kills))) + "% kills";
            note = "Time " + modern::Clock(t.seconds) + (t.par > 0 ? ", par " + modern::Clock(t.par) : "") + ".";
            if (finder)
                note += " " + finder->name + " found the most items.";
        }
    }
    const float pitch = min(46.0f, 400.0f / (rows.size() + 1));
    const float h = 66 + pitch * (rows.size() + 1) + 66;
    const float y = 120 + max(0.0f, (520 - h) / 2);
    Panel(x, y, w, h, 0.9f);
    Fit(HEAD, 27, x + 22, y + 38, w - 44, Look().accent, head);
    const float end = Table(x + 10, y + 66, w - 20, pitch, heads, rows);
    Fit(BODY, 22, x + 22, end + 32, w - 44, DIM, note);

    // what comes next
    canvas::Fill(0, H - 76, W, 76, BLACK, 0.75f);
    Fit(BODY, 25, X + 56, H - 38, 640, PAPER, "Next: " + t.next);
    std::string go;
    if (game.netgame)
        go = std::to_string(game.skip_for) + " of " + std::to_string(game.skip_voters) + " want to go on";
    else if (!dm)
        go = t.counted ? PadNames() ? "Press any button" : "Press any key" : "";
    if (t.left >= 0)
        go += (go.empty() ? "In " : ", in ") + std::to_string(t.left) + (t.left == 1 ? " second" : " seconds");
    canvas::Text(BODY, 25, X + 1224 - canvas::TextWidth(BODY, 25, go), H - 38, WHITE, go);
    canvas::End();
}

} // namespace match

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
#include "g_mapinfo.h"
#include "g_level.h"
#include "g_pawn.h"
#include "g_player.h"
#include "g_team.h"
#include "g_input.h"
#include "hardware/oglrenderer.hpp"
#include "hud.h"
#include "i_system.h"
#include "i_video.h"
#include "keys.h"
#include "i_pad.h"
#include "chat.h"
#include "m_menu.h"
#include "modern.h"
#include "modern_draw.h"
#include "padextras.h"
#include "r_data.h"
#include "r_render.h"
#include "screen.h"
#include "skincolors.h"
#include "splitlayout.h"
#include "v_canvas.h"

extern vector<PlayerInfo *> ViewPlayers;

using namespace modern;

namespace match
{

static int Tics()
{
    return I_GetTics();
}

static const Rgb GOOD = {70, 160, 60}, LOW = {214, 60, 40};

Rgb ColorOf(int color)
{
    const padextras::Rgb c = padextras::Light(color);
    return {c.r, c.g, c.b};
}

Rgb Lettering(int color)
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
    return ColorOf(p->Color());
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
        if (i.second->Frags.count(p->number))
            n += i.second->Frags.at(p->number);
    }
    return n;
}

/// Blue against red.
static bool Sides()
{
    return cv_deathmatch.value && cv_teamplay.value == sides::TEAMPLAY && game.teams.size() == sides::NUM_SIDES;
}

static int TeamScore(const PlayerInfo *p)
{
    return cv_teamplay.value && p->team > 0 && p->team < int(game.teams.size()) ? game.teams[p->team]->score : 0;
}

/// It is about flags: captures and returns count, not frags.
static bool ForFlags()
{
    return Sides() && ctf::story.played;
}

/// Or about posts.
static bool ForPosts()
{
    return Sides() && dom::story.played;
}

/// Or about the goals of assault.
static bool ForGoals()
{
    return Sides() && game.assault_story.played;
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
        if ((ForFlags() || ForPosts() || ForGoals()) && a->captures != b->captures)
            return a->captures > b->captures;
        if ((ForFlags() || ForGoals()) && a->returns != b->returns)
            return a->returns > b->returns;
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
    return Active() && cv_deathmatch.value && !ForFlags() && !Posts(p) && !Goals(p) && !p->spectator ? ", " + Nth(Place(p)) : "";
}

bool Dead(const PlayerInfo *p)
{
    return p->mp && !p->spectator && (!p->pawn || (p->pawn->flags & MF_CORPSE));
}

//===========================================================================
//  What the game tells
//===========================================================================

struct Death
{
    std::string by, how;
};
static std::map<int, Death> deaths; ///< of players on this screen, until they are back

void Fragged(const PlayerInfo *killer, const PlayerInfo *victim)
{
    if (killer == victim)
        chat::Tell({{killer->name, killer->Color()}, {" got themselves", -1}});
    else
        chat::Tell({{killer->name, killer->Color()}, {" got ", -1}, {victim->name, victim->Color()}});
    if (std::find(ViewPlayers.begin(), ViewPlayers.end(), victim) != ViewPlayers.end())
        deaths[victim->number].by = killer == victim ? "" : killer->name;
}

static std::string Printable(const std::string &msg)
{
    std::string s;
    for (char c : msg)
        if (byte(c) >= ' ')
            s += c;
    return s;
}

void Fell(const PlayerInfo *victim, const std::string &how)
{
    const std::string s = Printable(how);
    if (!Active())
        return;
    if (s.compare(0, victim->name.size(), victim->name) == 0)
        chat::Tell({{victim->name, victim->Color()}, {s.substr(victim->name.size()), -1}});
    else
        chat::Tell({{s, -1}});
}

bool AboutDeath(const std::string &line)
{
    if (!Active())
        return false;
    const std::string s = Printable(line);
    for (const PlayerInfo *o : Playing())
        if (Dead(o) && s.compare(0, o->name.size(), o->name) == 0)
            return true;
    return false;
}

void Heard(const PlayerInfo *p, const std::string &msg)
{
    // every line about a death begins with whose it is
    if (!Dead(p) || msg.compare(0, p->name.size(), p->name) != 0)
        return;
    const std::string s = Printable(msg);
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

Spot InView(const PlayerInfo *p, const vec_t<fixed_t> &at)
{
    Spot s = {false, 0, 0, {0, 0, vid.width, vid.height}};
    if (cv_splitscreen.value)
        for (int i = 0; i < min(int(ViewPlayers.size()), cv_splitscreen.value + 1); i++)
            if (ViewPlayers[i] == p)
                s.cell = SplitViewCell(1 + cv_splitscreen.value, i, vid.width, vid.height);
    if (cv_viewsize.value < 11)
        s.cell.h -= int(hud.stbarheight / SplitShrink(1 + cv_splitscreen.value)); // not over the status bar
    s.shown = OnScreen(at, s.x, s.y) && s.x >= s.cell.x && s.x < s.cell.x + s.cell.w && s.y >= s.cell.y && s.y < s.cell.y + s.cell.h;
    return s;
}

void LookForFriends(const PlayerInfo *p)
{
    if (!Active() || !p->mp || !p->pov || !p->pawn)
        return;
    const bool dm = cv_deathmatch.value;
    if (dm && !cv_teamplay.value)
        return;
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
        const Spot s = InView(p, head);
        if (!s.shown || !p->mp->CheckSight(p->pov, o->pawn))
            continue;
        f.x = s.x;
        f.y = s.y;
        f.name = o->name;
        f.color = o->Color();
        f.health = max(0, o->pawn->health);
        f.size = far_off < 400 ? 24 : far_off > 1500 ? 18 : 24 - 6 * (far_off - 400) / 1100;
        f.cell = s.cell;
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
static float DrawTeam(const PlayerInfo *me)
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
    return y;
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

void DrawFlag(float x, float y, bool home, float k)
{
    canvas::Fill(x, y + k, 3 * k, 30 * k, PAPER);
    canvas::Fill(x - 2 * k, y + 29 * k, 7 * k, 3 * k, DIM);
    if (home)
    {
        canvas::Fill(x + 4 * k, y + 2 * k, 20 * k, 14 * k, WHITE);
        canvas::Fill(x + 4 * k, y + 13 * k, 20 * k, 3 * k, Rgb{185, 178, 198});
        return;
    }
    for (int i = 0; i < 4; i++)
    {
        canvas::Fill(x + (4 + i * 5.5f) * k, y + 2 * k, 3.5f * k, 2 * k, WHITE);
        canvas::Fill(x + (4 + i * 5.5f) * k, y + 14 * k, 3.5f * k, 2 * k, WHITE);
    }
    canvas::Fill(x + 22 * k, y + 6 * k, 2 * k, 5 * k, WHITE);
}

/// "At home", and what else can happen to the flag of a side.
static std::string WhereIsFlag(const Map *m, int side, const PlayerInfo *me)
{
    const ctf::Flag &f = m->flags[side];
    if (f.state == ctf::HOME)
        return "At home";
    if (f.state == ctf::DROPPED)
        return "On the floor, " + std::to_string((f.tics + TICRATE - 1) / TICRATE);
    if (me && f.carrier == me->number)
        return "You have it";
    const PlayerInfo *p = game.FindPlayer(f.carrier);
    return (p ? p->name : std::string("Somebody")) + " has it";
}

bool Flags(const PlayerInfo *p)
{
    return Sides() && p && p->mp && !p->mp->flags.empty();
}

bool Posts(const PlayerInfo *p)
{
    return Sides() && p && p->mp && !p->mp->match.On() && !p->mp->posts.empty();
}

bool Goals(const PlayerInfo *p)
{
    return Sides() && p && p->mp && p->mp->match.On();
}

static const float FLAG_BOX = 50;

static float FlagBoxWidth(const std::string &score, const std::string &where)
{
    return max(110.0f, 56 + max(canvas::TextWidth(BODY, 23, score), canvas::TextWidth(BODY, 17, where)));
}

/// Both scores with the flags under them, ending at \p right or around \p middle.  \p me: who looks,
/// NULL when several do.
static void DrawFlagScores(const PlayerInfo *me, const PlayerInfo *any, float right, float middle, float y)
{
    std::string score[2], where[2];
    std::vector<std::string> limits;
    if (cv_capturelimit.value > 0)
        limits.push_back("First to " + std::to_string(cv_capturelimit.value));
    if (cv_timelimit.value)
        limits.push_back(TimeLeft(any));
    float lw = 0, w = 0;
    for (const std::string &s : limits)
        lw = max(lw, canvas::TextWidth(BODY, 18, s) + 24);
    for (int i = 0; i < 2; i++)
    {
        score[i] = std::string(sides::Name(i + 1)) + " " + std::to_string(game.teams[i + 1]->score);
        where[i] = WhereIsFlag(any->mp, i + 1, me);
        w += FlagBoxWidth(score[i], where[i]);
    }
    w += lw;
    float x = me ? right - w : middle - w / 2;
    canvas::Fill(x, y, w, FLAG_BOX, BLACK, 0.85f);
    for (int i = 0; i < 2; i++)
    {
        const float bw = FlagBoxWidth(score[i], where[i]);
        canvas::Fill(x, y, bw, FLAG_BOX, ColorOf(sides::Color(i + 1)), 0.75f);
        if (me && me->team == i + 1)
            canvas::Fill(x, y, bw, 3, WHITE); // the own side
        DrawFlag(x + 12, y + 10, any->mp->flags[i + 1].state == ctf::HOME);
        canvas::Text(BODY, 23, x + 44, y + 18, WHITE, score[i]);
        canvas::Text(BODY, 17, x + 44, y + 37, WHITE, where[i]);
        x += bw;
    }
    for (size_t i = 0; i < limits.size(); i++)
        canvas::Text(BODY, 18, x + 12, y + (limits.size() == 1 ? FLAG_BOX / 2 : i ? 36 : 15), PAPER, limits[i]);
}

/// "Holds A and B": what a side has.
static std::string HeldBy(const Map *m, int side)
{
    std::string letters;
    size_t n = 0, of = 0;
    for (const dom::Post &p : m->posts)
        n += p.owner == side;
    if (!n)
        return "Holds nothing";
    if (n == m->posts.size() && n > 2)
        return "Holds them all";
    for (size_t i = 0; i < m->posts.size(); i++)
        if (m->posts[i].owner == side)
        {
            if (of)
                letters += of + 1 == n ? " and " : ", ";
            letters += dom::Letter(i);
            of++;
        }
    return "Holds " + letters;
}

/// Both scores with what they hold, and the posts, ending at \p right or around \p middle.
static void DrawPostScores(const PlayerInfo *me, const PlayerInfo *any, float right, float middle, float y)
{
    const Map *m = any->mp;
    std::string score[2], holds[2];
    std::vector<std::string> limits;
    if (cv_domscore.value > 0)
        limits.push_back("First to " + std::to_string(cv_domscore.value));
    if (cv_timelimit.value)
        limits.push_back(TimeLeft(any));
    float lw = 0, bw[2];
    for (const std::string &s : limits)
        lw = max(lw, canvas::TextWidth(BODY, 18, s) + 24);
    const float tile = 34, tiles = m->posts.size() * (tile + 6) + 14;
    for (int i = 0; i < 2; i++)
    {
        score[i] = std::string(sides::Name(i + 1)) + " " + std::to_string(game.teams[i + 1]->score);
        holds[i] = HeldBy(m, i + 1);
        bw[i] = max(100.0f, 22 + max(canvas::TextWidth(BODY, 23, score[i]), canvas::TextWidth(BODY, 17, holds[i])));
    }
    const float w = bw[0] + bw[1] + tiles + lw;
    float x = me ? right - w : middle - w / 2;
    canvas::Fill(x, y, w, FLAG_BOX, BLACK, 0.85f);
    for (int i = 0; i < 2; i++)
    {
        canvas::Fill(x, y, bw[i], FLAG_BOX, ColorOf(sides::Color(i + 1)), 0.75f);
        if (me && me->team == i + 1)
            canvas::Fill(x, y, bw[i], 3, WHITE);
        canvas::Text(BODY, 23, x + 11, y + 18, WHITE, score[i]);
        canvas::Text(BODY, 17, x + 11, y + 37, WHITE, holds[i]);
        x += bw[i];
    }
    for (size_t i = 0; i < m->posts.size(); i++)
    {
        const dom::Post &p = m->posts[i];
        DrawPost(x + 10 + i * (tile + 6), y + (FLAG_BOX - tile) / 2, tile, i, p.owner, p.taker,
                 p.taker == sides::EITHER ? 0 : min(1.0f, float(p.work) / dom::Whole(cv_domtake.value)));
    }
    x += tiles;
    for (size_t i = 0; i < limits.size(); i++)
        canvas::Text(BODY, 18, x + 8, y + (limits.size() == 1 ? FLAG_BOX / 2 : i ? 36 : 15), PAPER, limits[i]);
}

static void DrawRace(const PlayerInfo *me)
{
    if (Flags(me))
    {
        DrawFlagScores(me, me, canvas::Width() - 12, 0, 12);
        return;
    }
    if (Posts(me))
    {
        DrawPostScores(me, me, canvas::Width() - 12, 0, 12);
        return;
    }
    if (Goals(me))
    {
        DrawGoalScores(me, me, canvas::Width() - 12, 0, 12);
        return;
    }
    std::vector<std::string> parts;
    const bool two = Sides();
    if (two)
        for (int side : {sides::BLUE, sides::RED})
            parts.push_back(std::string(sides::Name(side)) + " " + std::to_string(game.teams[side]->score));
    else if (!me->spectator)
        parts.push_back(Nth(Place(me)) + " of " + std::to_string(Playing().size()));
    if (!two)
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
        if (two && i < 2)
            // the own side stands out
            canvas::Fill(x, 12, canvas::TextWidth(BODY, 22, parts[i]) + 28, 38, ColorOf(sides::Color(i + 1)),
                         me->team == int(i) + 1 ? 0.75f : 0.35f);
        else if (i)
            canvas::Fill(x, 20, 1, 24, PAPER, 0.3f);
        x += 14;
        x += canvas::Text(BODY, 22, x, 32, i && !(two && i < 2) ? PAPER : WHITE, parts[i]) + 14;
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
    bool team; ///< the score of a side, those who play for it follow
};

static bool OnThisScreen(const PlayerInfo *p)
{
    return std::find(ViewPlayers.begin(), ViewPlayers.end(), p) != ViewPlayers.end();
}

static std::vector<Row> Rows(bool dm, std::vector<std::string> &heads)
{
    heads = dm ? std::vector<std::string>{"Frags", "Deaths"} : std::vector<std::string>{"Health", "Kills", "Items"};
    const bool goals = dm && ForGoals(), flags = dm && (ForFlags() || goals); // returns: an attacker stopped in a ring
    const bool posts = dm && ForPosts();
    if (flags)
        heads.insert(heads.begin(), {goals ? "Goals" : "Captures", goals ? "Stopped" : "Returns"});
    if (posts)
        heads.insert(heads.begin(), "Posts taken");
    std::vector<Row> rows;
    int side = 0;
    for (const PlayerInfo *p : Order(dm))
    {
        if (dm && Sides() && sides::Real(p->team) && p->team != side)
        {
            side = p->team;
            rows.push_back({std::string(sides::Name(side)) + " side", ColorOf(p), false, {std::to_string(TeamScore(p)), ""}, true});
            if (flags)
            {
                int returns = 0, frags = 0, died = 0;
                for (const PlayerInfo *o : Playing())
                    if (o->team == side)
                    {
                        returns += o->returns;
                        frags += o->score;
                        died += Deaths(o);
                    }
                rows.back().cells = {std::to_string(TeamScore(p)), std::to_string(returns), std::to_string(frags), std::to_string(died)};
            }
            if (posts)
            {
                int taken = 0, frags = 0, died = 0;
                for (const PlayerInfo *o : Playing())
                    if (o->team == side)
                    {
                        taken += o->captures;
                        frags += o->score;
                        died += Deaths(o);
                    }
                rows.back().cells = {std::to_string(taken), std::to_string(frags), std::to_string(died)};
            }
        }
        Row r = {p->name, ColorOf(p), OnThisScreen(p), {}, false};
        if (dm)
            r.cells = {std::to_string(p->score), std::to_string(Deaths(p))};
        else
            r.cells = {Dead(p) ? "down" : std::to_string(p->pawn ? max(0, p->pawn->health) : 0),
                       std::to_string(p->kills), std::to_string(p->items)};
        if (flags)
            r.cells.insert(r.cells.begin(), {std::to_string(p->captures), std::to_string(p->returns)});
        if (posts)
            r.cells.insert(r.cells.begin(), std::to_string(p->captures));
        rows.push_back(r);
    }
    return rows;
}

/// Returns where it ends.
static float Table(float x, float y, float w, float pitch, const std::vector<std::string> &heads,
                   const std::vector<Row> &rows)
{
    const float size = min(25.0f, pitch * 0.62f), column = min(96.0f, w * (heads.size() > 3 ? 0.145f : heads.size() > 2 ? 0.18f : 0.22f));
    auto right = [&](size_t i, float at, Rgb c, float s, const std::string &t) {
        const float edge = x + w - 12 - (heads.size() - 1 - i) * column;
        canvas::Text(BODY, s, edge - canvas::TextWidth(BODY, s, t), at, c, t);
    };
    canvas::Text(BODY, size * 0.85f, x + 12, y + pitch / 2, DIM, "Player");
    for (size_t i = 0; i < heads.size(); i++)
        right(i, y + pitch / 2, DIM, size * 0.85f, heads[i]);
    y += pitch;
    const bool two = std::any_of(rows.begin(), rows.end(), [](const Row &r) { return r.team; });
    for (const Row &r : rows)
    {
        if (r.team)
            canvas::Fill(x, y, w, pitch - 2, r.color, 0.45f);
        else if (r.mine) // red would be taken for the red side
            canvas::Fill(x, y, w, pitch - 2, two ? PAPER : Look().a, two ? 0.2f : 0.55f);
        if (r.team && ForFlags())
            DrawFlag(x + 12, y + pitch / 2 - size * 0.4f, true, size * 0.75f / 32);
        else
            canvas::Fill(x + 12, y + pitch / 2 - size * 0.4f, size * 0.7f, size * 0.75f, r.color);
        Fit(BODY, size, x + 20 + size * 0.8f, y + pitch / 2, w - 32 - size - heads.size() * column, r.mine || r.team ? WHITE : PAPER, r.name);
        for (size_t i = 0; i < r.cells.size() && i < heads.size(); i++)
            right(i, y + pitch / 2, r.mine || r.team ? WHITE : PAPER, size, r.cells[i]);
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
            if (i == 0 && TouchNames())
                return "USE";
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
    const int wait = p->mp && !p->mp->MayComeBack(p) ? p->mp->match.BackIn(p->number, p->mp->maptic) : 0;
    const std::string button = UseButton(p), what = "Back into the game";
    if (wait)
    {
        Centred(BODY, max(18.0f, size * 0.55f), mid, y + h - size * 0.75f, WHITE, "Back in " + std::to_string((wait + TICRATE - 1) / TICRATE));
        return;
    }
    const float bs = max(16.0f, size * 0.5f), pw = max(bs * 1.8f, canvas::TextWidth(BODY, bs, button) + bs),
                tw = canvas::TextWidth(BODY, bs * 1.15f, what), by = y + h - bs * 1.4f;
    const float bx = mid - (pw + 10 + tw) / 2;
    canvas::Pill(bx, by - bs * 0.9f, pw, bs * 1.8f, Rgb{18, 14, 13});
    Centred(BODY, bs, bx + pw / 2, by, WHITE, button);
    canvas::Text(BODY, bs * 1.15f, bx + pw + 10, by, WHITE, what);
}

static const float SIDE_WIDTH = 92;

/// What both sides have, for everybody on this screen.  Returns where it ends.
static float DrawSideScores(float x, float y, float h)
{
    for (int side : {sides::BLUE, sides::RED})
    {
        const std::string s = std::string(sides::Name(side)) + " " + std::to_string(game.teams[side]->score);
        canvas::Fill(x, y, SIDE_WIDTH, h, BLACK);
        canvas::Fill(x, y, SIDE_WIDTH, h, ColorOf(sides::Color(side)), 0.75f);
        Centred(BODY, 20, x + SIDE_WIDTH / 2, y + h / 2, WHITE, s);
        x += SIDE_WIDTH;
    }
    return x;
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

float DrawInGame(bool scores)
{
    for (const PlayerInfo *p : ViewPlayers)
        if (!Dead(p))
            deaths.erase(p->number);
    if (Menu::active || ViewPlayers.empty())
    {
        friends.clear();
        ForgetFlagMarks();
        return 26;
    }
    const PlayerInfo *me = ViewPlayers[0];
    const bool dm = cv_deathmatch.value;
    const std::string title = dm ? "Scores" : "Together";
    canvas::Begin();
    const float W = canvas::Width(), H = canvas::Height();
    DrawFriends();
    DrawFlagMarks();
    float x = 0, y = 0, w = 0, h = 0;
    if (cv_splitscreen.value)
    {
        const int players = 1 + cv_splitscreen.value;
        int cols = 0, rows = 0;
        SplitGrid(players, cols, rows);
        for (int i = 0; i < players && i < int(ViewPlayers.size()); i++)
            if (Dead(ViewPlayers[i]) && !(Goals(me) && me->mp->match.phase == assault::CHANGE))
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
        // where the views meet
        const bool two = dm && Sides();
        if (Flags(me))
            DrawFlagScores(NULL, me, 0, W / 2, cols * rows == players ? H / 2 - FLAG_BOX / 2 : 4);
        else if (Posts(me))
            DrawPostScores(NULL, me, 0, W / 2, cols * rows == players ? H / 2 - FLAG_BOX / 2 : 4);
        else if (Goals(me))
            DrawGoalScores(NULL, me, 0, W / 2, cols * rows == players ? H / 2 - FLAG_BOX / 2 : 4);
        else if (cols * rows == players && (two || !limits.empty()))
        {
            const float lw = limits.empty() ? 0 : canvas::TextWidth(BODY, 20, limits) + 28;
            float at = W / 2 - (lw + (two ? 2 * SIDE_WIDTH : 0)) / 2;
            if (two)
                at = DrawSideScores(at, H / 2 - 15, 30);
            if (lw > 0)
            {
                canvas::Pill(at, H / 2 - 15, lw, 30, Rgb{18, 14, 13});
                Centred(BODY, 20, at + lw / 2, H / 2, WHITE, limits);
            }
        }
        DrawFlagNews();
        if (Goals(me) && !scores)
            DrawChange(NULL, me->mp, W / 2, H / 2 + FLAG_BOX / 2);
        if (scores && cols * rows == players && !Dead(me))
        {
            h = 90 + 40 * (Playing().size() + 1 + (dm && Sides() ? 2 : 0));
            Panel(W / 2 - 320, (H - h) / 2, 640, h, 0.92f);
            DrawList(W / 2 - 320, (H - h) / 2, 640, h, title, limits);
        }
        canvas::End();
        return 26;
    }
    float under = Flags(me) || Posts(me) || Goals(me) ? 84 : 72;
    if (dm)
        DrawRace(me);
    else
        under = DrawTeam(me) + 22;
    const bool change = Goals(me) && me->mp->match.phase == assault::CHANGE; // everybody comes back after it
    const bool dead = Dead(me) && !change;
    if (!scores)
        DrawFlagNews();
    if (change && !scores)
        DrawChange(me, me->mp, W / 2, 126);
    if (dead)
        DrawDied(me, W / 2 - 420, 126, 840, dm ? 170 : 200, true);
    if (scores)
    {
        // above the status bar
        const float room = H - 310 - 130;
        h = min(room, 74.0f + 40 * (Playing().size() + 1 + (dm && Sides() ? 2 : 0)));
        Panel(W / 2 - 320, 306, 640, h, 0.85f);
        DrawList(W / 2 - 320, 306, 640, h, title, "");
    }
    canvas::End();
    return under;
}

//===========================================================================
//  The end of a level
//===========================================================================

/// The three best, in their own colors.
/// Who held which post, from start to end.
static void Strips(float x, float y, float w)
{
    canvas::Text(BODY, 20, x, y + 8, DIM, "Who held which post, from start to end");
    y += 28;
    for (size_t i = 0; i < dom::story.held.size(); i++, y += 26)
    {
        int tics = 0;
        for (const auto &span : dom::story.held[i])
            tics += span.second;
        canvas::Text(BODY, 22, x, y + 9, WHITE, std::string(1, dom::Letter(i)));
        const float left = x + 24, wide = w - 24;
        float at = left;
        for (const auto &span : dom::story.held[i])
        {
            const float part = wide * span.second / max(1, tics);
            canvas::Fill(at, y, part, 18, span.first == sides::EITHER ? Rgb{96, 90, 84} : ColorOf(sides::Color(span.first)));
            // red is striped, so that it is not told by the color alone
            if (span.first == sides::RED)
                for (float s = 3; s + 3 < part; s += 10)
                    canvas::Fill(at + s, y, 3, 18, WHITE, 0.2f);
            at += part;
        }
    }
}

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
        DrawMarine(p->options.ptype, p->Color(), px, top - 200, each, 214);
        canvas::Fill(px + 3, top, each - 6, high, Rgb{30, 24, 22});
        canvas::Shade(px + 3, top, each - 6, high, c, 0.75f, 0.15f, true);
        canvas::Fill(px + 3, top, each - 6, 5, c);
        Centred(HEAD, 44, px + each / 2, top + 38, WHITE, std::to_string(place));
        Fit(BODY, 21, px + max(8.0f, (each - canvas::TextWidth(BODY, 21, p->name)) / 2), y + h + 20, each - 14, PAPER, p->name);
        if (ForGoals())
        {
            const bool stopped = p->returns > p->captures;
            const int count = stopped ? p->returns : p->captures ? p->captures : p->score;
            const std::string what = stopped ? std::to_string(count) + " stopped" : std::to_string(count) + (p->captures ? " goal" : " frag") + (count == 1 ? "" : "s");
            Centred(BODY, 18, px + each / 2, y + h + 46, DIM, what);
        }
        if (ForPosts())
        {
            const std::string what = std::to_string(p->captures) + (p->captures == 1 ? " post" : " posts");
            Centred(BODY, 18, px + each / 2, y + h + 46, DIM, what);
        }
        if (!ForFlags())
            continue;
        const int count = p->captures ? p->captures : p->returns ? p->returns : p->score;
        const std::string what = std::to_string(count) + (p->captures ? " capture" : p->returns ? " return" : " frag") + (count == 1 ? "" : "s");
        Centred(BODY, 18, px + each / 2, y + h + 46, DIM, what);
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
            if (a != b && a->Frags.count(b->number) && a->Frags.at(b->number) > most)
            {
                most = a->Frags.at(b->number);
                by = a;
                of = b;
            }
        }
    return by ? by->name + " got " + of->name + " " + std::to_string(most) + " times." : "";
}

//===========================================================================
//  The end of a level in co-op: the way so far, and what the team did
//===========================================================================

/// A level they finished.
struct Leg
{
    int map, to; ///< MapInfo::mapnumber
    int episode;
    std::string name, next;
    int seconds, kills, secrets, all_kills;
    int cluster;
    struct By
    {
        int kills = 0;
        PlayerInfo::Feats feats;
        void operator+=(const By &o)
        {
            kills += o.kills;
            feats.fired += o.feats.fired;
            feats.dealt += o.feats.dealt;
            feats.taken += o.feats.taken;
            feats.picked += o.feats.picked;
            feats.died += o.feats.died;
        }
    };
    std::map<int, By> by; ///< player number: what they did in this visit
};
static std::vector<Leg> legs;

/// "E1M2: Nuclear Plant" and "level 2: underhalls" without what comes before the name.
static std::string ShortName(const std::string &s)
{
    const size_t i = s.find(": ");
    return i != std::string::npos && i < 10 ? s.substr(i + 2) : s;
}

void LevelDone(const MapInfo *done, const MapInfo *next, int seconds, int all_kills, int all_secrets)
{
    static tic_t noted = 0;
    if (!legs.empty() && noted == game.tic && legs.back().map == done->mapnumber && legs.back().to == next->mapnumber)
        return; // everybody leaves at once, and each of them tells it
    noted = game.tic;
    // another way led here: a new game, a loaded one, or somebody chose the level
    if (!legs.empty() && legs.back().to != done->mapnumber)
        legs.clear();
    Leg l = {done->mapnumber, next->mapnumber, 0, ShortName(done->nicename), ShortName(next->nicename), seconds, 0, 0, all_kills,
             done->cluster, {}};
    const MapCluster *c = game.FindCluster(done->cluster);
    l.episode = c ? c->episode : 0;
    for (const PlayerInfo *p : Playing())
    {
        l.kills += p->kills;
        l.secrets += p->secrets;
        l.by[p->number].kills = p->kills;
        l.by[p->number].feats = p->feats;
    }
    l.kills = min(l.kills, all_kills);
    l.secrets = min(l.secrets, all_secrets);
    legs.push_back(l);
}

/// The levels of the hub they leave, each once, with all visits together.  Empty where there are none.
static std::vector<Leg> Hub()
{
    std::vector<Leg> v;
    if (game.mode != gm_hexen || legs.empty())
        return v;
    size_t first = legs.size() - 1;
    while (first > 0 && legs[first - 1].cluster == legs.back().cluster)
        first--;
    for (size_t i = first; i < legs.size(); i++)
    {
        const Leg &l = legs[i];
        auto same = std::find_if(v.begin(), v.end(), [&](const Leg &o) { return o.map == l.map; });
        if (same == v.end())
        {
            v.push_back(l);
            continue;
        }
        // the level goes on where it was left: its clock and its monsters are those of the last visit
        same->seconds = max(same->seconds, l.seconds);
        same->all_kills = max(same->all_kills, l.all_kills);
        for (auto &b : l.by)
            same->by[b.first] += b.second;
        same->kills = min(same->all_kills, same->kills + l.kills);
    }
    return v;
}

/// Dots from here to there; \p part of them, 0 to 1.
static void Way(float x1, float y1, float x2, float y2, Rgb c, float part)
{
    const float dx = x2 - x1, dy = y2 - y1, len = sqrtf(dx * dx + dy * dy);
    const int n = int(len / 15);
    for (int i = 1; i < n && i <= n * part; i++)
    {
        const float x = x1 + dx * i / n, y = y1 + dy * i / n;
        canvas::Pill(x - 5, y - 5, 10, 10, BLACK);
        canvas::Pill(x - 3, y - 3, 6, 6, c);
    }
}

/// A name near a place, inside the box.
static void Label(float x, float y, float left, float right, Rgb c, const std::string &s)
{
    const float w = canvas::TextWidth(BODY, 20, s) + 16;
    x = max(left + 4, min(right - w - 4, x - w / 2));
    canvas::Fill(x, y - 14, w, 28, BLACK, 0.75f);
    canvas::Text(BODY, 20, x + 8, y, c, s);
}

/// The original's map of the episode, with the way they went.
static void DrawEpisodeMap(const EpisodeMap &m, float x, float y, float w, float h, float part)
{
    const float kx = w / 320, ky = h / 200;
    auto piece = [&](Material *p, float px, float py) {
        if (p)
            canvas::Picture(p, x + (px - p->leftoffs) * kx, y + (py - p->topoffs) * ky, p->worldwidth * kx,
                            p->worldheight * ky);
    };
    canvas::Picture(m.picture, x, y, w, h);
    for (const EpisodeMap::Piece &p : m.moving)
        piece(p.m, p.x, p.y);

    if (m.scene)
        return;
    auto spot = [&](int map) { return m.spots[(map - 1) % 10]; };
    const Leg &last = legs.back();
    size_t first = legs.size() - 1;
    while (first > 0 && legs[first - 1].episode == last.episode)
        first--;
    // a game that was loaded: they came by the levels before, as in the original
    const int from = (legs[first].map - 1) % 10;
    for (int i = 0; from < 8 && i < from; i++)
        piece(m.been, m.spots[i][0], m.spots[i][1]);
    for (size_t i = first; i < legs.size(); i++)
        piece(m.been, spot(legs[i].map)[0], spot(legs[i].map)[1]);
    for (size_t i = first; i < legs.size(); i++)
    {
        const bool now = i + 1 == legs.size();
        if (now && !m.next_too)
            break;
        const int *a = spot(legs[i].map), *b = spot(legs[i].to);
        Way(x + a[0] * kx, y + a[1] * ky, x + b[0] * kx, y + b[1] * ky, now ? Look().accent : PAPER, now ? part : 1);
    }
    const int *here = spot(last.map);
    // names go under their places, or over them at the bottom and where the other one is; the arrow
    // of Doom stands above its place
    auto label = [&](const int *at, bool over, Rgb c, const std::string &s) {
        const float dy = over || at[1] > 172 ? -26 : 32;
        Label(x + at[0] * kx, y + at[1] * ky + dy, x, x + w, c, s);
    };
    if (m.next_too)
    {
        const int *next = spot(last.to);
        if (part >= 1 && Tics() % 32 < 20)
            piece(m.here, next[0], next[1]);
        label(here, here[1] < next[1] && next[1] <= 172, PAPER, last.name);
        label(next, game.mode == gm_heretic && next[1] <= here[1] && next[1] > 20, Look().accent, last.next);
    }
    else
        label(here, false, PAPER, last.name);
}

/// Games without such a map get the way as a road with a stop for each level.
static void DrawRoad(const std::vector<Leg> &legs, Material *back, float x, float y, float w, float h, float part)
{
    if (back)
        canvas::Picture(back, x, y, w, h);
    canvas::Fill(x, y, w, h, BLACK, 0.62f);
    const int PAST = 6, past = min(PAST, int(legs.size())), stops = past + 2; // the next, and what nobody knows yet
    const size_t first = legs.size() - past;
    const float step = w / max(4, stops);
    const float start = x + (w - step * (stops - 1)) / 2;
    auto at = [&](int i, float &px, float &py) {
        px = start + i * step;
        py = y + h * (i % 2 ? 0.36f : 0.62f);
    };
    float px = 0, py = 0, qx = 0, qy = 0;
    if (first > 0)
    {
        at(0, px, py);
        Way(x, py - 40, px, py, DIM, 1);
    }
    for (int i = 0; i + 1 < stops; i++)
    {
        at(i, px, py);
        at(i + 1, qx, qy);
        Way(px, py, qx, qy, i + 1 < past ? PAPER : i + 1 == past ? Look().accent : DIM, i + 1 == past ? part : i < past ? 1 : 0.6f);
    }
    for (int i = 0; i < stops; i++)
    {
        at(i, px, py);
        const bool next = i == past, been = i < past;
        const float r = next || i + 1 == past ? 27 : been ? 23 : 14;
        const bool lit = !next || part < 1 || Tics() % 32 < 20;
        canvas::Pill(px - r - 3, py - r - 3, 2 * r + 6, 2 * r + 6, BLACK);
        canvas::Pill(px - r, py - r, 2 * r, 2 * r, been ? Look().a : next && lit ? Look().accent : Rgb{70, 66, 62});
        if (i > past)
            continue;
        const int map = been ? legs[first + i].map : legs.back().to;
        Centred(HEAD, 24, px, py, been ? WHITE : BLACK, std::to_string(map % 100));
        const std::string &name = been ? legs[first + i].name : legs.back().next;
        float ly = i % 2 ? py - r - 18 : py + r + 20;
        std::vector<std::string> lines = canvas::Wrap(BODY, 20, step * 1.5f, name);
        if (i % 2)
            ly -= 22 * (lines.size() - 1.0f);
        for (const std::string &l : lines)
        {
            const float half = canvas::TextWidth(BODY, 20, l) / 2 + 8; // stays inside
            Centred(BODY, 20, max(x + half, min(x + w - half, px)), ly, next ? Look().accent : PAPER, l);
            ly += 22;
        }
    }
}

/// One of the three counts: the team's, made of what each of them did.
static void TeamBar(float x, float y, float w, const std::string &what, const std::vector<std::pair<Rgb, float>> &parts, int all)
{
    float sum = 0;
    for (auto &p : parts)
        sum += p.second;
    const int count = min(all, int(sum + 0.5f));
    canvas::Text(BODY, 23, x, y, PAPER, what);
    const std::string s = all > 0 ? std::to_string(count) + " of " + std::to_string(all) : "none here";
    canvas::Text(BODY, 23, x + w - canvas::TextWidth(BODY, 23, s), y, all > 0 && count >= all ? Look().accent : WHITE, s);
    canvas::Fill(x, y + 18, w, 20, BLACK, 0.8f);
    if (all <= 0)
        return;
    const float each = (w - 4) / max(float(all), sum);
    float px = x + 2;
    for (auto &p : parts)
    {
        const float pw = p.second * each;
        if (pw >= 1)
        {
            canvas::Fill(px, y + 20, max(1.0f, pw - 1), 16, p.first);
            canvas::Shade(px, y + 20, max(1.0f, pw - 1), 16, BLACK, 0, 0.35f, true);
        }
        px += pw;
    }
}

/// Which one is alone at the top, or -1.
template <class T, class F> static int Best(const std::vector<T> &v, F what)
{
    int best = -1;
    bool alone = false;
    for (size_t i = 0; i < v.size(); i++)
        if (best < 0 || what(v[i]) > what(v[best]))
        {
            best = int(i);
            alone = true;
        }
        else if (what(v[i]) == what(v[best]))
            alone = false;
    return alone && what(v[best]) > 0 ? best : -1;
}

struct Did
{
    int n[3]; ///< kills, items, secrets; in a hub of Hexen kills, pickups, deaths
};

/// What each of them is known for: a title goes to whoever is alone at the top.
static std::vector<std::string> Titles(const std::vector<const PlayerInfo *> &order, const std::vector<Did> &did,
                                       std::map<int, Leg::By> &all_of, bool hub)
{
    struct Known
    {
        int kills, dealt, secrets, picked, fired, died, taken;
    };
    std::vector<Known> v;
    int deaths = 0;
    for (size_t i = 0; i < order.size(); i++)
    {
        const PlayerInfo::Feats &f = all_of[order[i]->number].feats;
        v.push_back({did[i].n[0], f.dealt, hub ? 0 : did[i].n[2], f.picked, f.fired, f.died, f.taken});
        deaths += f.died;
    }
    static const struct
    {
        int Known::*what;
        const char *title;
    } TITLES[] = {{&Known::kills, "kills"},          {&Known::dealt, "damage done"}, {&Known::secrets, "secrets"},
                  {&Known::picked, "things picked up"}, {&Known::fired, "shots"},       {&Known::died, "deaths"},
                  {&Known::taken, "damage taken"}};
    std::vector<std::string> notes(order.size());
    for (auto &t : TITLES)
    {
        const int i = Best(v, [&](const Known &k) { return k.*t.what; });
        if (i >= 0 && std::count(notes[i].begin(), notes[i].end(), ',') < 2) // three each at most
            notes[i] += (notes[i].empty() ? "Most " : ", most ") + std::string(t.title);
    }
    for (size_t i = 0; i < order.size(); i++)
        if (notes[i].empty() && deaths > 0 && v[i].died == 0)
            notes[i] = "Never died";
    return notes;
}

static void DrawTogether(const Tally &t, std::vector<const PlayerInfo *> order, float X)
{
    static int since = 0;
    if (!t.counted)
        since = Tics();
    const float part = min(1.0f, (Tics() - since) / 45.0f); // the way to the next level is drawn when all is counted

    const std::vector<Leg> hub = Hub();
    std::map<int, Leg::By> all_of; ///< by player number: this level, or the hub
    if (hub.empty() && !legs.empty())
        all_of = legs.back().by;
    for (const Leg &l : hub)
        for (auto &b : l.by)
            all_of[b.first] += b.second;
    if (!hub.empty())
        std::stable_sort(order.begin(), order.end(), [&](const PlayerInfo *a, const PlayerInfo *b) {
            return all_of[a->number].kills > all_of[b->number].kills;
        });

    // where they have been, and where they go
    const float mx = X + 46, my = 116, mw = 640, mh = 480;
    canvas::Fill(mx - 4, my - 4, mw + 8, mh + 8, BLACK, 0.9f);
    if (!legs.empty())
    {
        if (t.map_of.spots || t.map_of.scene)
            DrawEpisodeMap(t.map_of, mx, my, mw, mh, part);
        else
            DrawRoad(hub.empty() ? legs : hub, t.map_of.picture, mx, my, mw, mh, part);
    }
    canvas::Frame(mx - 4, my - 4, mw + 8, mh + 8, 3, Look().accent, DIM);

    int hub_time = 0;
    for (const Leg &l : hub)
        hub_time += l.seconds;
    std::string line = "Time " + modern::Clock(hub.empty() ? t.seconds : hub_time) + (t.par > 0 ? ", par " + modern::Clock(t.par) : "");
    Fit(BODY, 23, mx, my + mh + 28, mw, PAPER, line);
    int levels = 0, seconds = 0, kills = 0, secrets = 0;
    for (const Leg &l : legs)
        if (l.episode == legs.back().episode)
        {
            levels++;
            seconds += l.seconds;
            kills += l.kills;
            secrets += l.secrets;
        }
    if (levels > 1 && t.counted && hub.empty())
        Fit(BODY, 23, mx, my + mh + 58, mw, Look().accent,
            "Together so far: " + std::to_string(levels) + " levels in " + modern::Clock(seconds) + ", " + std::to_string(kills) +
                (kills == 1 ? " kill, " : " kills, ") + std::to_string(secrets) + (secrets == 1 ? " secret" : " secrets"));

    // what the team did
    const float x = X + 716, w = 520;
    Panel(x, my - 4, w, 236, 0.9f);
    Fit(HEAD, 27, x + 20, my + 26, w - 40, Look().accent, "As a team");
    std::vector<Did> did;
    const int COUNTS = 3;
    // Hexen marks none of its things as counted items and has no counted secrets
    const char *const WHAT[3] = {"Kills", hub.empty() ? "Items" : "Pickups", hub.empty() ? "Secrets" : "Deaths"};
    for (const PlayerInfo *p : order)
    {
        Did d = {{p->kills, p->items, p->secrets}};
        if (!hub.empty())
        {
            const Leg::By &b = all_of[p->number];
            d = {{b.kills, b.feats.picked, b.feats.died}};
        }
        did.push_back(d);
    }
    if (hub.empty())
    {
        const int all[3] = {t.kills, t.items, t.secrets};
        for (int i = 0; i < 3; i++)
        {
            std::vector<std::pair<Rgb, float>> parts;
            for (size_t k = 0; k < order.size(); k++)
                for (const Tally::Counted &c : t.players)
                    if (c.player == order[k])
                    {
                        const int shown[3] = {c.kills, c.items, c.secrets};
                        parts.push_back({ColorOf(order[k]), t.counted ? did[k].n[i] : min(float(did[k].n[i]), shown[i] * all[i] / 100.0f)});
                    }
            TeamBar(x + 20, my + 64 + i * 56, w - 40, WHAT[i], parts, all[i]);
        }
    }
    else
    {
        // all of the hub, and the levels where most was done
        Leg total = hub[0];
        total.name = hub.size() > 1 ? "Kills in all " + std::to_string(hub.size()) + " levels" : "Kills";
        for (size_t i = 1; i < hub.size(); i++)
        {
            total.all_kills += hub[i].all_kills;
            for (auto &b : hub[i].by)
                total.by[b.first] += b.second;
        }
        std::vector<Leg> bars = hub;
        std::stable_sort(bars.begin(), bars.end(), [](const Leg &a, const Leg &b) { return a.kills > b.kills; });
        if (bars.size() == 1)
            bars.clear();
        bars.insert(bars.begin(), total);
        for (size_t i = 0; i < bars.size() && i < 3; i++)
        {
            std::vector<std::pair<Rgb, float>> parts;
            for (const PlayerInfo *p : order)
                parts.push_back({ColorOf(p), t.counted ? float(bars[i].by[p->number].kills) : 0.0f});
            TeamBar(x + 20, my + 64 + i * 56, w - 40, bars[i].name, parts, bars[i].all_kills);
        }
    }

    // and who did how much of it
    int sum = 0;
    for (const Did &d : did)
        sum += d.n[0];
    const std::vector<std::string> notes = Titles(order, did, all_of, !hub.empty());
    const float top = my + 244, room = 332;
    const float pitch = min(74.0f, (room - 34) / order.size());
    const bool tall = pitch >= 56;
    Panel(x, top, w, 34 + pitch * order.size() + 4, 0.9f);
    auto cell = [&](int i, float y, float size, Rgb c, const std::string &s) {
        canvas::Text(BODY, size, x + w - 20 - (2 - i) * 82 - canvas::TextWidth(BODY, size, s), y, c, s);
    };
    for (int i = 0; i < COUNTS; i++)
        cell(i, top + 19, 19, DIM, WHAT[i]);
    float y = top + 34;
    for (int k = 0; k < int(order.size()); k++)
    {
        const PlayerInfo *p = order[k];
        const int *done = did[k].n;
        const float mid = y + pitch / 2, size = min(25.0f, pitch * 0.62f);
        if (OnThisScreen(p))
            canvas::Fill(x + 8, y, w - 16, pitch - 2, Look().a, 0.45f);
        canvas::Fill(x + 8, y, 6, pitch - 2, ColorOf(p));
        if (pitch >= 40)
            DrawMarine(p->options.ptype, p->Color(), x + 14, y - 2, 56, pitch);
        std::string note = t.counted ? notes[k] : "";
        if (t.counted && note.empty() && done[0] > 0)
            note = std::to_string(done[0] * 100 / sum) + "% of the kills";
        const bool two = tall && !note.empty();
        const float nx = x + (pitch >= 40 ? 74 : 24), nw = x + w - 20 - COUNTS * 82 - nx, line = two ? mid - 13 : mid;
        if (two)
        {
            Fit(BODY, size, nx, line, nw, WHITE, p->name);
            Fit(BODY, 19, nx, mid + 15, x + w - 16 - nx, Look().accent, note);
        }
        else
        {
            // many players: the first title goes beside the name
            const float name = note.empty() ? nw : nw * 0.5f;
            Fit(BODY, size, nx, mid, name - 6, WHITE, p->name);
            Fit(BODY, 17, nx + name, mid + 1, nw - name, Look().accent, note.substr(0, note.find(", ")));
        }
        for (int i = 0; i < COUNTS; i++)
            cell(i, line, size, t.counted ? WHITE : DIM, t.counted ? std::to_string(done[i]) : "-");
        y += pitch;
    }
}

void DrawTally(const Tally &t)
{
    const bool dm = cv_deathmatch.value;
    std::vector<const PlayerInfo *> order = Order(dm);
    if (order.empty())
        return;
    canvas::Begin();
    const float W = canvas::Width(), H = canvas::Height(), X = (W - 1280) / 2;
    canvas::Fill(0, 0, W, H, Look().shade, dm ? 0.6f : 0.82f);

    int won = sides::EITHER;
    std::string title = t.going ? "Entering " + t.next : (!dm && Hub().size() > 1 ? "Hub" : t.map) + " finished";
    if (dm)
    {
        // the best of the others
        const PlayerInfo *second = NULL;
        for (const PlayerInfo *p : order)
            if (!second && p != order[0] && (!cv_teamplay.value || p->team != order[0]->team))
                second = p;
        const bool even = second && (cv_teamplay.value ? TeamScore(order[0]) == TeamScore(second) : order[0]->score == second->score);
        const int team = cv_teamplay.value ? order[0]->team : 0;
        title = even ? "It is a draw" : (team > 0 && team < int(game.teams.size()) ? game.teams[team]->name : order[0]->name) + " wins";
        if (ForFlags() || ForPosts())
        {
            const int blue = game.teams[sides::BLUE]->score, red = game.teams[sides::RED]->score;
            title = (blue == red ? "It is a draw, " : std::string(sides::Name(blue > red ? sides::BLUE : sides::RED)) + " wins ") +
                    std::to_string(max(blue, red)) + " to " + std::to_string(min(blue, red));
        }
        won = Sides() && !even && sides::Real(team) ? team : sides::EITHER;
        if (ForGoals() && game.assault_story.result != assault::OPEN)
        {
            // as many goals in less time win too
            const assault::Story &s = game.assault_story;
            const int blue = s.done.at(0).goals, red = s.done.at(1).goals;
            won = s.result == assault::FIRST ? sides::BLUE : s.result == assault::SECOND ? sides::RED : sides::EITHER;
            title = !won ? "It is a draw" : SideName(won) + (blue == red ? " was faster" : " wins " + std::to_string(max(blue, red)) + " to " + std::to_string(min(blue, red)));
        }
    }
    float size = 54;
    while (size > 24 && canvas::TextWidth(HEAD, size, title) > 1160)
        size -= 2;
    Centred(HEAD, size, W / 2, 62, won ? Lettering(sides::Color(won)) : Look().title, title);

    if (dm)
    {
        Podium(order, X + 50, 210, 500, 400);
        std::vector<std::string> heads;
        const std::vector<Row> rows = Rows(true, heads);
        // with posts there is a strip for each, who had it when
        const float strips = ForPosts() ? 26.0f * dom::story.held.size() + 2 : ForGoals() ? 120.0f : 0;
        const float x = X + 590, w = 640, pitch = min(46.0f, (400.0f - strips) / (rows.size() + 1));
        const float h = 66 + pitch * (rows.size() + 1) + 66 + strips;
        const float y = 120 + max(0.0f, (520 - h) / 2);
        Panel(x, y, w, h, 0.9f);
        Fit(HEAD, 27, x + 22, y + 38, w - 44, Look().accent, t.map);
        const float end = Table(x + 10, y + 66, w - 20, pitch, heads, rows);
        if (ForPosts())
            Strips(x + 22, end + 20, w - 44);
        else if (ForGoals())
            DrawRounds(x + 22, end + 14, w - 44);
        else
            Fit(BODY, 22, x + 22, end + 32, w - 44, DIM, ForFlags() && !ctf::story.last.empty()
                ? ctf::story.last + " brought the last flag home with " + std::to_string(ctf::story.health) + " health left." : Rivals(order));
    }
    else
        DrawTogether(t, order, X);

    // what comes next
    canvas::Fill(0, H - 76, W, 76, BLACK, 0.75f);
    Fit(BODY, 25, X + 56, H - 38, 640, PAPER, "Next: " + t.next);
    std::string go;
    if (t.going)
        go = "";
    else if (game.netgame)
        go = std::to_string(game.skip_for) + " of " + std::to_string(game.skip_voters) + " want to go on";
    else if (!dm)
        go = t.counted ? modern::AnyButton() : "";
    if (t.left >= 0 && !t.going)
        go += (go.empty() ? "In " : ", in ") + std::to_string(t.left) + (t.left == 1 ? " second" : " seconds");
    canvas::Text(BODY, 25, X + 1224 - canvas::TextWidth(BODY, 25, go), H - 38, WHITE, go);
    canvas::End();
}

} // namespace match

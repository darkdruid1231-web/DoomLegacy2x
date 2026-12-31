// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Capture the flag: where the flags are, and what just happened to them.
///
/// Read off the flags of the map whenever a view is drawn; the rules (ctf.cpp) know nothing of it.

#include "match_screens.h"

#include <cmath>
#include <map>

#include "doomdef.h"
#include "chat.h"
#include "ctf.h"
#include "command.h"
#include "cvars.h"
#include "g_game.h"
#include "g_input.h"
#include "g_map.h"
#include "g_pawn.h"
#include "g_player.h"
#include "g_team.h"
#include "i_pad.h"
#include "modern_draw.h"
#include "padbind.h"
#include "padextras.h"
#include "screen.h"

extern vector<PlayerInfo *> ViewPlayers;

using namespace modern;

namespace match
{

/// A sign in a view, at the place or at the edge towards it.
struct Mark
{
    SplitCell cell;
    float x, y; ///< pixels
    int edge;   ///< -1 left, 1 right, 0 it is in the view
    int side;
    std::string text;
};
static std::vector<Mark> marks;

/// What one player saw of the flags last, and what they are told about it.
struct News
{
    const Map *map = NULL;
    int state[sides::NUM_SIDES] = {}, carrier[sides::NUM_SIDES] = {}, score[sides::NUM_SIDES] = {};
    int captures = 0;
    int side = 0; ///< whose color it has
    std::string head, sub;
    int until = 0, hint = 0; ///< maptic
};
static std::map<int, News> news;

static int Seconds(int tics)
{
    return (tics + TICRATE - 1) / TICRATE;
}

static void Watch(const PlayerInfo *p)
{
    const Map *m = p->mp;
    News &n = news[p->number];
    const int now = m->maptic, own = p->team, other = ctf::Other(own);
    // the first look, also after loading a game
    const bool first = n.map != m || n.until > now + 10 * TICRATE;
    if (first)
        n = News();
    auto tell = [&](int side, const std::string &head, const std::string &sub) {
        n.side = side;
        n.head = head;
        n.sub = sub;
        n.until = now + 4 * TICRATE;
    };
    if (!first)
    {
        const ctf::Flag &mine = m->flags[own], &theirs = m->flags[other];
        if (theirs.state == ctf::CARRIED && theirs.carrier == p->number && n.carrier[other] != p->number)
        {
            tell(other, std::string("You have the ") + (other == sides::RED ? "red" : "blue") + " flag",
                 mine.state == ctf::HOME ? "Bring it to your own flag" : "Your own flag is away: it must be home before you can score");
            n.hint = now + 8 * TICRATE;
        }
        else if (n.carrier[other] == p->number && theirs.carrier != p->number)
            n.until = now; // put down
        if (mine.state == ctf::CARRIED && mine.carrier != n.carrier[own])
        {
            const PlayerInfo *c = game.FindPlayer(mine.carrier);
            tell(own, "Your flag is gone", (c ? c->name : std::string("Somebody")) + " has it");
        }
        if (mine.state == ctf::DROPPED && n.state[own] != ctf::DROPPED)
            tell(own, "Your flag is on the floor",
                 "Touch it to send it home. By itself it goes in " + std::to_string(Seconds(mine.tics)) + " seconds.");
        if (mine.state == ctf::HOME && n.state[own] != ctf::HOME)
            tell(own, "Your flag is home again", "");
        const std::string score = std::string(sides::Name(sides::BLUE)) + " " + std::to_string(game.teams[sides::BLUE]->score) + ", " +
                                  sides::Name(sides::RED) + " " + std::to_string(game.teams[sides::RED]->score);
        for (int s : {sides::BLUE, sides::RED})
            if (game.teams[s]->score > n.score[s])
                tell(s, p->captures > n.captures ? "You brought it home" : std::string(sides::Name(s)) + " scores", score);
    }
    n.map = m;
    n.captures = p->captures;
    for (int s : {sides::BLUE, sides::RED})
    {
        n.state[s] = m->flags[s].state;
        n.carrier[s] = m->flags[s].carrier;
        n.score[s] = game.teams[s]->score;
    }
}

void LookForFlags(const PlayerInfo *p)
{
    if (!Active() || !Flags(p) || !p->pov || !p->pawn || !sides::Real(p->team))
        return;
    Watch(p);
    if (Dead(p))
        return;
    const bool carrying = p->mp->CarriedFlag(p) != 0;
    for (int side : {sides::BLUE, sides::RED})
    {
        const ctf::Flag &f = p->mp->flags[side];
        const bool own = side == p->team;
        const float dx = (f.mo->pos.x - p->pov->pos.x).Float(), dy = (f.mo->pos.y - p->pov->pos.y).Float();
        const float away = sqrtf(dx * dx + dy * dy);
        const std::string meters = std::to_string(int(away / 32)) + " m";
        vec_t<fixed_t> at = f.mo->pos;
        std::string text;
        Actor *seen = NULL; // only while this is in sight
        if (f.state == ctf::HOME)
        {
            if (own && !carrying)
                continue;
            text = own ? "Home, " + meters : "Take it";
            if (!own)
            {
                if (away > 1500)
                    continue;
                seen = f.mo;
            }
            at.z += 64;
        }
        else if (f.state == ctf::DROPPED)
        {
            text = (own ? "Touch it, " : "Take it, ") + std::to_string(Seconds(f.tics)) + " s";
            at.z += 24;
        }
        else
        {
            const PlayerInfo *c = game.FindPlayer(f.carrier);
            if (!c || !c->pawn || c == p)
                continue;
            text = c->name + ", " + (c->team == p->team ? std::to_string(max(0, c->pawn->health)) + " health" : meters);
            at = c->pawn->pos;
            at.z += c->pawn->height + 8;
            // a side knows where its own carrier is; the others have to spot them
            if (c->team != p->team)
                seen = c->pawn;
        }
        const Spot s = InView(p, at);
        if (seen && (!s.shown || !p->mp->CheckSight(p->pov, seen)))
            continue;
        Mark k = {s.cell, s.x, s.y, 0, side, text};
        if (!s.shown)
        {
            // which way to turn
            const float yaw = float(p->pov->yaw) * float(M_PI / 2147483648.0);
            k.edge = dx * sinf(yaw) - dy * cosf(yaw) < 0 ? -1 : 1;
        }
        else if (f.state == ctf::CARRIED && game.FindPlayer(f.carrier)->team == p->team)
            k.y -= 26.0f * vid.height / canvas::Height(); // the name of a friend is there
        marks.push_back(k);
    }
}

void ForgetFlagMarks()
{
    marks.clear();
}

/// A view in the page.
static void Box(const SplitCell &c, float &x, float &y, float &w, float &h)
{
    x = c.x;
    y = c.y;
    w = c.w;
    h = c.h;
    canvas::ToPage(x, y);
    canvas::ToPage(w, h);
}

void DrawFlagMarks()
{
    for (const Mark &m : marks)
    {
        float left, top, w, h;
        Box(m.cell, left, top, w, h);
        const bool small = cv_splitscreen.value > 0;
        const float size = small ? 17 : 20, bh = size * 1.5f, k = bh / 48;
        const float bw = canvas::TextWidth(BODY, size, m.text) + 34 * k + 22;
        float x = m.x, y = m.y;
        canvas::ToPage(x, y);
        if (m.edge)
        {
            x = m.edge < 0 ? left + 10 : left + w - bw - 10;
            y = top + h * (m.side == sides::BLUE ? 0.52f : 0.6f);
        }
        else
        {
            x = max(left + 4, min(left + w - bw - 4, x - bw / 2));
            y = max(top + 4, y - bh - 8);
        }
        const Rgb c = ColorOf(sides::Color(m.side));
        canvas::Fill(x, y, bw, bh, BLACK, 0.8f);
        canvas::Fill(x, y, bw, bh, c, 0.75f);
        for (int i = 0; i < 4; i++) // the tip
            if (m.edge)
                canvas::Fill(m.edge < 0 ? x - 2 * (i + 1) : x + bw + 2 * i, y + bh / 2 - (8 - 2 * i), 2, 2 * (8 - 2 * i), c, 0.9f);
            else
                canvas::Fill(x + bw / 2 - (8 - 2 * i), y + bh + 2 * i, 2 * (8 - 2 * i), 2, c, 0.9f);
        DrawFlag(x + 9, y + bh / 2 - 16 * k, true, k);
        canvas::Text(BODY, size, x + 34 * k + 12, y + bh / 2, WHITE, m.text);
    }
    marks.clear();
}

/// The button or key that puts the flag down.
static std::string DropButton(const PlayerInfo *p)
{
    for (int i = 0; i < NUM_LOCALHUMANS; i++)
        if (LocalPlayers[i].info == p)
        {
            if (i > 0 ? I_PadOf(i).empty() : !PadNames())
                return KeyNames(gamecontrol[LocalPlayers[i].controlkeyset][gc_flydown]);
            const int input = LocalPlayers[i].pad_buttons.Find(padbind::FLYDOWN);
            if (input < 0)
                return "";
            // Start and Back are not among those that can be chosen
            return input < 8 ? I_PadButtonName(padextras::Button(input < 2 ? input : input + 2)) : padbind::InputWord(input);
        }
    return "";
}

static bool HasTeamMate(const PlayerInfo *p)
{
    for (auto &i : game.Players)
        if (i.second != p && i.second->team == p->team && !i.second->spectator)
            return true;
    return false;
}

void DrawFlagNews()
{
    const bool split = cv_splitscreen.value > 0;
    for (const PlayerInfo *p : ViewPlayers)
    {
        if (!Active() || !Flags(p) || Dead(p))
            continue;
        const News &n = news[p->number];
        float x, y, w, h;
        Box(InView(p, p->pawn ? p->pawn->pos : vec_t<fixed_t>(0, 0, 0)).cell, x, y, w, h);
        const int now = p->mp->maptic;
        if (const int side = p->mp->CarriedFlag(p))
        {
            const float t = split ? 4 : 7;
            const Rgb c = ColorOf(sides::Color(side));
            canvas::Fill(x, y, w, t, c);
            canvas::Fill(x, y + h - t, w, t, c);
            canvas::Fill(x, y + t, t, h - 2 * t, c);
            canvas::Fill(x + w - t, y + t, t, h - 2 * t, c);
            const std::string button = now < n.hint && HasTeamMate(p) ? DropButton(p) : "";
            if (!button.empty())
            {
                const std::string what = "Drop the flag for a team mate";
                const float size = split ? 17 : 21, bh = size * 1.9f;
                const float pw = max(size * 1.7f, canvas::TextWidth(BODY, size, button) + size), tw = canvas::TextWidth(BODY, size, what);
                const float bx = x + (w - pw - tw - 34) / 2, by = y + h - bh - (split ? 8 : 16);
                canvas::Fill(bx, by, pw + tw + 34, bh, BLACK, 0.8f);
                canvas::Pill(bx + 8, by + 4, pw, bh - 8, Rgb{58, 46, 42});
                Centred(BODY, size, bx + 8 + pw / 2, by + bh / 2, WHITE, button);
                canvas::Text(BODY, size, bx + pw + 20, by + bh / 2, WHITE, what);
            }
        }
        if (now >= n.until || n.head.empty())
            continue;
        const float big = split ? 20 : 30, small = split ? 15 : 21, pad = big * 0.6f, k = split ? 0.9f : 1.5f;
        const std::string sub = split && canvas::TextWidth(BODY, small, n.sub) > w - 90 ? "" : n.sub;
        const float bw = max(canvas::TextWidth(HEAD, big, n.head), canvas::TextWidth(BODY, small, sub)) + 34 * k + 2 * pad + 6;
        const float bh = sub.empty() ? big * 1.8f : big * 1.2f + small * 1.9f, bx = x + (w - bw) / 2;
        float by = y + (split ? 34 : 112);
        if (split && y < 1) // the lines at the top right are over this view
            by = min(y + h * 0.55f, max(by, chat::Under(bx + bw, 26) - 8));
        const float gone = min(1.0f, (n.until - now) / 12.0f); // fades at the end
        canvas::Fill(bx, by, bw, bh, BLACK, 0.8f * gone);
        canvas::Fill(bx, by, bw, 3, ColorOf(sides::Color(n.side)), gone);
        if (gone < 0.5f)
            continue;
        canvas::Fill(bx + pad - 5, by + bh / 2 - 19 * k, 34 * k, 38 * k, ColorOf(sides::Color(n.side)), 0.75f);
        DrawFlag(bx + pad, by + bh / 2 - 16 * k, p->mp->flags[n.side].state == ctf::HOME, k);
        const float tx = bx + pad + 34 * k + 6;
        canvas::Text(HEAD, big, tx, by + (sub.empty() ? bh / 2 : big * 0.95f), WHITE, n.head);
        if (!sub.empty())
            canvas::Text(BODY, small, tx, by + bh - small * 0.95f, PAPER, sub);
    }
}

} // namespace match

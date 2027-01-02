// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Assault: the goals and the clock at the top, the wait for the gate, and changing places.

#include <cmath>

#include "doomdef.h"
#include "assault.h"
#include "command.h"
#include "cvars.h"
#include "g_game.h"
#include "g_map.h"
#include "g_player.h"
#include "modern_draw.h"

using namespace modern;

namespace match
{

static int Seconds(int tics)
{
    return (tics + TICRATE - 1) / TICRATE;
}

/// A sword for who attacks, a shield for who defends.
void DrawRole(bool attacks, float x, float y, float s)
{
    const int rows = 24;
    const float h = s / rows;
    for (int i = 0; i < rows; i++)
    {
        const float at = (i + 0.5f) / rows, top = y + i * h;
        if (!attacks)
        {
            const float half = s * 0.42f * (at < 0.12f ? 1 : at < 0.5f ? 0.97f : std::sqrt(max(0.0f, 1 - (at - 0.5f) * (at - 0.5f) * 4)));
            canvas::Fill(x + s / 2 - half, top, 2 * half, h + 0.3f, WHITE);
            continue;
        }
        // upright: the blade, the guard, the grip
        const float half = s * (at < 0.1f ? at * 0.8f : at < 0.66f ? 0.08f : at < 0.76f ? 0.27f : at < 0.94f ? 0.05f : 0.09f);
        canvas::Fill(x + s / 2 - half, top, 2 * half, h + 0.3f, WHITE);
    }
}

void DrawGoal(float x, float y, float s, const Map *m, int i)
{
    const int next = m->match.next, owner = m->posts.at(i).owner;
    const std::string name = std::to_string(i + 1);
    if (i == next && !m->match.hold)
        DrawSign(x, y, s, name, owner, m->posts.at(i).taker, GoalPart(m, i));
    else if (i >= next)
        DrawSign(x + s * 0.08f, y + s * 0.08f, s * 0.84f, name, owner, sides::EITHER, 0, true);
    else
    {
        DrawSign(x, y, s, "", owner, sides::EITHER, 0);
        for (int k = 0; k < 12; k++) // a check mark
        {
            const float at = k / 11.0f, t = s * 0.11f;
            const float cx = at < 0.35f ? 0.3f + at * 0.43f : 0.45f + (at - 0.35f) * 0.42f, cy = at < 0.35f ? 0.5f + at * 0.45f : 0.66f - (at - 0.35f) * 0.5f;
            canvas::Fill(x + s * cx - t / 2, y + s * cy - t / 2, t, t, WHITE);
        }
    }
}

float GoalPart(const Map *m, int i)
{
    return m->posts.at(i).taker == sides::EITHER ? 0 : min(1.0f, float(m->posts.at(i).work) / assault::Whole(cv_assaulttake.value));
}

static std::string OfGoals(int n, int of)
{
    return std::to_string(n) + " of " + std::to_string(of) + (of == 1 ? " goal" : " goals");
}

/// Who attacks and who defends, the goals and the clock, ending at \p right or around \p middle.
void DrawGoalScores(const PlayerInfo *me, const PlayerInfo *any, float right, float middle, float y)
{
    const float HIGH = 50, tile = 34;
    const Map *m = any->mp;
    const assault::Match &a = m->match;
    const int goals = a.goals;
    struct Half
    {
        std::string what, sub;
        float w = 0;
    };
    std::array<Half, 2> halves;
    float both = 0;
    int side = 0;
    for (Half &half : halves)
    {
        const bool attacks = a.Attacker() == ++side;
        half.what = SideName(side) + (attacks ? " attacks" : " defends");
        half.sub = attacks ? OfGoals(a.done.at(a.round).goals, goals) : "Hold them off";
        half.w = 50 + max(canvas::TextWidth(BODY, 23, half.what), canvas::TextWidth(BODY, 17, half.sub));
        both += half.w;
    }
    const int full = cv_assaulttime.value * 60 * goals;
    const assault::Done &first = a.done.at(0);
    std::string time = modern::Clock(Seconds(a.clock)), note = a.round ? "Second round" : "First round";
    if (a.phase == assault::READY)
    {
        time = modern::Clock(a.round && first.goals == goals ? first.Last() / TICRATE : full);
        note = a.gate ? "Starts with the gate" : "Not started yet";
    }
    else if (a.phase != assault::FIGHT)
    {
        time = modern::Clock(a.used / TICRATE);
        note = a.phase == assault::OVER ? "It is over" : "Change places";
    }
    else if (a.hold)
        note = "The clock waits";
    else if (!a.clock)
        note = "Last chance";
    else if (a.round && first.goals)
        note = SideName(sides::BLUE) + ": " + (first.goals < goals ? std::to_string(first.goals) + " in " : "") + modern::Clock(first.Last() / TICRATE);
    const float tiles = goals * (tile + 6) + 14, tw = max(canvas::TextWidth(BODY, 25, time), canvas::TextWidth(BODY, 17, note)) + 18;
    const float w = both + tiles + tw;
    float x = me ? right - w : middle - w / 2;
    canvas::Fill(x, y, w, HIGH, BLACK, 0.85f);
    side = 0;
    for (const Half &half : halves)
    {
        ++side;
        canvas::Fill(x, y, half.w, HIGH, ColorOf(sides::Color(side)), 0.75f);
        if (me && me->team == side)
            canvas::Fill(x, y, half.w, 3, WHITE); // the own side
        DrawRole(a.Attacker() == side, x + 7, y + 11, 29);
        canvas::Text(BODY, 23, x + 40, y + 18, WHITE, half.what);
        canvas::Text(BODY, 17, x + 40, y + 37, WHITE, half.sub);
        x += half.w;
    }
    for (int i = 0; i < goals; i++)
        DrawGoal(x + 10 + i * (tile + 6), y + (HIGH - tile) / 2, tile, m, i);
    x += tiles;
    canvas::Text(BODY, 25, x + 4, y + 18, a.phase == assault::FIGHT && a.clock < 30 * TICRATE ? MARK : WHITE, time);
    canvas::Text(BODY, 17, x + 4, y + 38, PAPER, note);
}

/// How long it is until the attack begins, in a view.
void DrawWait(const PlayerInfo *p, float x, float y, float w, bool split)
{
    const assault::Match &a = p->mp->match;
    if ((a.phase != assault::READY && !a.hold) || !sides::Real(p->team))
        return;
    const bool attacks = p->team == a.Attacker();
    const std::string other = SideName(attacks ? a.Defender() : a.Attacker());
    const std::string now = "goal " + std::to_string(a.next + 1);
    const std::string head = a.hold ? attacks ? "Wait for " + now : "Fall back to " + now : !attacks ? "Get ready" : a.gate ? "The gate is shut" : "Wait for the start";
    const std::string sub = split     ? ""
                            : a.hold  ? attacks ? other + " is getting ready there. The way is open again after this."
                                                : other + " has to wait. You can walk through the barriers."
                            : attacks ? other + " is getting ready at goal 1. Take it by standing in its ring."
                            : a.gate  ? other + " is still behind the gate. Keep them out of the ring of goal 1."
                                      : other + " cannot leave its start yet. Keep them out of the ring of goal 1.";
    const std::string left = std::to_string(Seconds(a.hold ? a.hold : a.clock));
    const float big = split ? 20 : 30, small = 21, num = split ? 32 : 60, pad = split ? 10 : 18;
    const float nw = canvas::TextWidth(HEAD, num, "20");
    const float bw = nw + 3 * pad + max(canvas::TextWidth(HEAD, big, head), canvas::TextWidth(BODY, small, sub)), bh = split ? 44 : 88;
    const float bx = x + (w - bw) / 2;
    canvas::Fill(bx, y, bw, bh, BLACK, 0.85f);
    canvas::Fill(bx, y, bw, 4, ColorOf(sides::Color(p->team)));
    Centred(HEAD, num, bx + pad + nw / 2, y + bh / 2 + 2, MARK, left);
    canvas::Text(HEAD, big, bx + nw + 2 * pad, y + (split ? bh / 2 + 2 : 32), WHITE, head);
    if (!sub.empty())
        canvas::Text(BODY, small, bx + nw + 2 * pad, y + 63, PAPER, sub);
}

/// Between the rounds: what the first brought, and what comes now.  \p me: NULL when several look.
void DrawChange(const PlayerInfo *me, const Map *m, float middle, float y)
{
    const assault::Match &a = m->match;
    if (a.phase != assault::CHANGE)
        return;
    const int goals = a.goals;
    const assault::Done d = a.done.at(0);
    const std::string blue = SideName(sides::BLUE), red = SideName(sides::RED);
    const float w = 860, h = 366, x = middle - w / 2;
    Panel(x, y, w, h, 0.93f);
    Centred(HEAD, 36, middle, y + 36, ColorOf(sides::Color(sides::BLUE)).b > 0 ? Lettering(sides::Color(sides::BLUE)) : WHITE,
            d.goals == goals ? blue + " took every goal" : d.goals ? blue + " took " + OfGoals(d.goals, goals) : blue + " is stopped");
    const float step = min(150.0f, (w - 80) / goals), s = 46;
    for (int i = 0; i < goals; i++)
    {
        const float mid = middle + (i - (goals - 1) / 2.0f) * step;
        DrawGoal(mid - s / 2, y + 68, s, m, i);
        Centred(BODY, 21, mid, y + 131, i < d.goals ? WHITE : DIM, i < d.goals ? modern::Clock(d.at.at(i) / TICRATE) : "Not taken");
    }
    canvas::Fill(x + 24, y + 154, w - 48, 2, DIM, 0.5f);
    const bool attack = me && me->team == sides::RED;
    const std::string now = me && sides::Real(me->team) ? (attack ? "Now you attack" : "Now you defend") : "Now " + red + " attacks";
    DrawRole(attack || !me, x + 36, y + 178, 58);
    canvas::Text(BODY, 21, x + 114, y + 182, MARK, "Second round: change places");
    canvas::Text(HEAD, 38, x + 114, y + 216, WHITE, now);
    std::string one, two;
    if (d.goals == goals)
    {
        one = red + " has as long as " + blue + " needed: " + modern::Clock(d.Last() / TICRATE) + ".";
        two = "With every goal in that time " + red + " wins, or else " + blue + " does.";
    }
    else
    {
        one = red + " has " + modern::Clock(cv_assaulttime.value * 60 * goals) + ".";
        two = d.goals ? red + " wins with more goals, or with as many in less than " + modern::Clock(d.Last() / TICRATE) + "."
                      : "The first goal is enough for " + red + " to win.";
    }
    canvas::Text(BODY, 24, x + 36, y + 264, PAPER, one);
    canvas::Text(BODY, 24, x + 36, y + 294, PAPER, two);
    Centred(BODY, 24, middle, y + h - 26, WHITE, "It goes on in " + std::to_string(Seconds(a.clock)));
}

void DrawRounds(float x, float y, float w)
{
    const assault::Story &s = game.assault_story;
    int longest = 1;
    for (const assault::Done &d : s.done)
        longest = max(longest, d.Last());
    canvas::Text(BODY, 20, x, y + 8, DIM, "What each side took, and when");
    y += 30;
    for (int r = 0; r < 2; r++, y += 58)
    {
        const assault::Done &d = s.done.at(r);
        const int side = r ? sides::RED : sides::BLUE;
        const float left = x + 62, wide = w - 62 - 24, size = 30;
        canvas::Text(BODY, 22, x, y + 15, WHITE, SideName(side));
        canvas::Fill(left, y + 12, wide, 6, Rgb{72, 64, 58});
        canvas::Fill(left, y + 12, wide * d.Last() / longest, 6, ColorOf(sides::Color(side)));
        if (!d.goals)
            canvas::Text(BODY, 20, left, y + 38, DIM, "No goal");
        float clear = 0; // where the last time ends
        for (int i = 0; i < d.goals; i++)
        {
            const float at = left + wide * d.at.at(i) / longest;
            DrawSign(at - size / 2, y, size, std::to_string(i + 1), side, sides::EITHER, 0);
            const std::string t = modern::Clock(d.at.at(i) / TICRATE);
            const float tw = canvas::TextWidth(BODY, 18, t), from = min(at - tw / 2, x + w - tw);
            if (from < clear)
                continue;
            canvas::Text(BODY, 18, from, y + 41, PAPER, t);
            clear = from + tw + 6;
        }
    }
}

} // namespace match

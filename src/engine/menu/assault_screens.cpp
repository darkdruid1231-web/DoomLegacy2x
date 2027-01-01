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
static void Role(bool attacks, float x, float y, float s)
{
    const int rows = 24;
    const float h = s / rows;
    for (int i = 0; i < rows; i++)
    {
        const float at = (i + 0.5f) / rows, top = y + i * h;
        if (!attacks)
        {
            const float half = s * 0.42f * (at < 0.12f ? 1 : at < 0.5f ? 0.97f : sqrtf(max(0.0f, 1 - (at - 0.5f) * (at - 0.5f) * 4)));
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
    const assault::Match &a = m->match;
    const dom::Post &g = a.goals[i];
    const std::string name = std::to_string(i + 1);
    if (i == a.next)
        DrawSign(x, y, s, name, g.owner, g.taker, GoalPart(m, i));
    else if (i > a.next)
        DrawSign(x + s * 0.08f, y + s * 0.08f, s * 0.84f, name, g.owner, sides::EITHER, 0, true);
    else
    {
        DrawSign(x, y, s, "", g.owner, sides::EITHER, 0);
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
    const dom::Post &g = m->match.goals[i];
    return g.taker == sides::EITHER ? 0 : min(1.0f, float(g.work) / assault::Whole(cv_assaulttake.value));
}

static std::string OfGoals(int n, int of)
{
    return std::to_string(n) + " of " + std::to_string(of) + (of == 1 ? " goal" : " goals");
}

/// The time of a side: of its last goal.
static int Took(const assault::Done &d)
{
    return d.goals ? d.at[d.goals - 1] : 0;
}

/// Who attacks and who defends, the goals and the clock, ending at \p right or around \p middle.
void DrawGoalScores(const PlayerInfo *me, const PlayerInfo *any, float right, float middle, float y)
{
    const float HIGH = 50, tile = 34;
    const Map *m = any->mp;
    const assault::Match &a = m->match;
    const int goals = a.goals.size();
    std::string what[2], sub[2];
    float bw[2];
    for (int i = 0; i < 2; i++)
    {
        const bool attacks = a.Attacker() == i + 1;
        what[i] = std::string(sides::Name(i + 1)) + (attacks ? " attacks" : " defends");
        sub[i] = attacks ? OfGoals(a.done[a.round].goals, goals) : "Hold them off";
        bw[i] = 50 + max(canvas::TextWidth(BODY, 23, what[i]), canvas::TextWidth(BODY, 17, sub[i]));
    }
    const int full = cv_assaulttime.value * 60 * goals;
    const assault::Done &first = a.done[0];
    std::string time = modern::Clock(Seconds(a.clock)), note = a.round ? "Second round" : "First round";
    if (a.phase == assault::READY)
    {
        time = modern::Clock(a.round && first.goals == goals ? Took(first) / TICRATE : full);
        note = a.gate ? "Starts with the gate" : "Not started yet";
    }
    else if (a.phase != assault::FIGHT)
    {
        time = modern::Clock(a.used / TICRATE);
        note = a.phase == assault::OVER ? "It is over" : "Change places";
    }
    else if (!a.clock)
        note = "Last chance";
    else if (a.round && first.goals)
        note = std::string(sides::Name(sides::BLUE)) + ": " + (first.goals < goals ? std::to_string(first.goals) + " in " : "") + modern::Clock(Took(first) / TICRATE);
    const float tiles = goals * (tile + 6) + 14, tw = max(canvas::TextWidth(BODY, 25, time), canvas::TextWidth(BODY, 17, note)) + 18;
    const float w = bw[0] + bw[1] + tiles + tw;
    float x = me ? right - w : middle - w / 2;
    canvas::Fill(x, y, w, HIGH, BLACK, 0.85f);
    for (int i = 0; i < 2; i++)
    {
        canvas::Fill(x, y, bw[i], HIGH, ColorOf(sides::Color(i + 1)), 0.75f);
        if (me && me->team == i + 1)
            canvas::Fill(x, y, bw[i], 3, WHITE); // the own side
        Role(a.Attacker() == i + 1, x + 7, y + 11, 29);
        canvas::Text(BODY, 23, x + 40, y + 18, WHITE, what[i]);
        canvas::Text(BODY, 17, x + 40, y + 37, WHITE, sub[i]);
        x += bw[i];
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
    if (a.phase != assault::READY || !sides::Real(p->team))
        return;
    const bool attacks = p->team == a.Attacker();
    const std::string other = sides::Name(attacks ? a.Defender() : a.Attacker());
    const std::string head = !attacks ? "Get ready" : a.gate ? "The gate is shut" : "Wait for the start";
    const std::string sub = split     ? ""
                            : attacks ? other + " is getting ready at goal 1. Take it by standing in its ring."
                            : a.gate  ? other + " is still behind the gate. Keep them out of the ring of goal 1."
                                      : other + " cannot leave its start yet. Keep them out of the ring of goal 1.";
    const std::string left = std::to_string(Seconds(a.clock));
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
    const int goals = a.goals.size();
    const assault::Done &d = a.done[0];
    const std::string blue = sides::Name(sides::BLUE), red = sides::Name(sides::RED);
    const float w = 860, h = 366, x = middle - w / 2;
    Panel(x, y, w, h, 0.93f);
    Centred(HEAD, 36, middle, y + 36, ColorOf(sides::Color(sides::BLUE)).b > 0 ? Lettering(sides::Color(sides::BLUE)) : WHITE,
            d.goals == goals ? blue + " took every goal" : d.goals ? blue + " took " + OfGoals(d.goals, goals) : blue + " is stopped");
    const float step = min(150.0f, (w - 80) / goals), s = 46;
    for (int i = 0; i < goals; i++)
    {
        const float mid = middle + (i - (goals - 1) / 2.0f) * step;
        DrawGoal(mid - s / 2, y + 68, s, m, i);
        Centred(BODY, 21, mid, y + 131, i < d.goals ? WHITE : DIM, i < d.goals ? modern::Clock(d.at[i] / TICRATE) : "Not taken");
    }
    canvas::Fill(x + 24, y + 154, w - 48, 2, DIM, 0.5f);
    const bool attack = me && me->team == sides::RED;
    const std::string now = me && sides::Real(me->team) ? (attack ? "Now you attack" : "Now you defend") : "Now " + red + " attacks";
    Role(attack || !me, x + 36, y + 178, 58);
    canvas::Text(BODY, 21, x + 114, y + 182, MARK, "Second round: change places");
    canvas::Text(HEAD, 38, x + 114, y + 216, WHITE, now);
    std::string one, two;
    if (d.goals == goals)
    {
        one = red + " has as long as " + blue + " needed: " + modern::Clock(Took(d) / TICRATE) + ".";
        two = "With every goal in that time " + red + " wins, or else " + blue + " does.";
    }
    else
    {
        one = red + " has " + modern::Clock(cv_assaulttime.value * 60 * goals) + ".";
        two = d.goals ? red + " wins with more goals, or with as many in less than " + modern::Clock(Took(d) / TICRATE) + "."
                      : "The first goal is enough for " + red + " to win.";
    }
    canvas::Text(BODY, 24, x + 36, y + 264, PAPER, one);
    canvas::Text(BODY, 24, x + 36, y + 294, PAPER, two);
    Centred(BODY, 24, middle, y + h - 26, WHITE, "It goes on in " + std::to_string(Seconds(a.clock)));
}

} // namespace match

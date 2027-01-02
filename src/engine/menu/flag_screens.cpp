// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Capture the flag, domination and assault: where the flags, posts and goals are, and what just happened to them.
///
/// Read off the map whenever a view is drawn; the rules (ctf.cpp, dom.cpp, assault.cpp) know nothing of it.

#include "match_screens.h"

#include <cmath>
#include <map>

#include "doomdef.h"
#include "chat.h"
#include "ctf.h"
#include "dom.h"
#include "command.h"
#include "cvars.h"
#include "g_game.h"
#include "g_input.h"
#include "g_map.h"
#include "g_mapinfo.h"
#include "g_pawn.h"
#include "g_player.h"
#include "g_team.h"
#include "i_pad.h"
#include "p_maputl.h"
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
    int post;   ///< -1, or a post of domination or a goal, which <side> has
    int taker;  ///< who is taking that
    float part; ///< and how far they are
    std::string name; ///< of the post
};
static std::vector<Mark> marks;

/// What one player saw of the flags last, and what they are told about it.
struct News
{
    int map = -1, seen = 0; ///< the number of the level, and the last maptic
    int state[sides::NUM_SIDES] = {}, carrier[sides::NUM_SIDES] = {}, score[sides::NUM_SIDES] = {};
    int captures = 0;
    int owner[dom::MOST] = {};
    int all = sides::EITHER; ///< who has every post
    int post = -1;           ///< the one it is about
    int phase = 0, next = 0, hold = 0; ///< assault
    bool last = false;       ///< the time is up
    int side = 0;            ///< whose color it has
    std::string head, sub;
    int until = 0, hint = 0; ///< maptic
};
static std::map<int, News> news;

static int Seconds(int tics)
{
    return (tics + TICRATE - 1) / TICRATE;
}

/// How far the one who takes a post is.
static float Part(const dom::Post &p)
{
    return p.taker == sides::EITHER ? 0 : min(1.0f, float(p.work) / dom::Whole(cv_domtake.value));
}

static const char *Count(size_t n)
{
    static const char *const words[] = {"both", "three", "four", "five"};
    return words[max(size_t(2), min(n, size_t(dom::MOST))) - 2];
}

/// Something new in large letters, for one player.
static void Announce(int player, int now, int side, int post, const std::string &head, const std::string &sub)
{
    News n = news[player];
    n.side = side;
    n.post = post;
    n.head = head;
    n.sub = sub;
    n.until = now + 4 * TICRATE;
    news[player] = n;
}

static void WatchPosts(const PlayerInfo *p)
{
    const Map *m = p->mp;
    News &n = news[p->number];
    const int now = m->maptic, own = p->team;
    const bool first = n.map != m->info->mapnumber || now < n.seen || now > n.seen + TICRATE;
    if (first)
        n = News();
    int all = m->posts.front().owner;
    for (size_t i = 0; i < m->posts.size(); i++)
    {
        const int owner = m->posts[i].owner;
        if (owner != all)
            all = sides::EITHER;
        if (!first && owner != n.owner[i])
        {
            const std::string name = std::string("post ") + dom::Letter(i);
            if (owner == own && p->captures > n.captures)
                Announce(p->number, now, own, i, "You took " + name, "It scores for your side as long as you hold it");
            else if (n.owner[i] == own)
                Announce(p->number, now, owner, i, "You lost " + name, std::string(sides::Name(owner)) + " has it now");
        }
        n.owner[i] = owner;
    }
    if (!first && all != n.all && all != sides::EITHER)
    {
        const std::string posts = std::string("all ") + Count(m->posts.size()) + " posts";
        if (all == own)
            Announce(p->number, now, all, 0, "Your side holds " + posts, "Keep them");
        else
            Announce(p->number, now, all, 0, std::string(sides::Name(all)) + " holds " + posts, "Take one back");
    }
    n.all = all;
    n.map = m->info->mapnumber;
    n.seen = now;
    n.captures = p->captures;
}

/// Puts a sign where a post is, or at the edge towards it.  \p text: what it says if it is in the view or not.
static void PointTo(const PlayerInfo *p, const vec_t<fixed_t> &place, int owner, int taker, int number, const std::string &name, float part,
                    const std::string &seen, const std::string &unseen)
{
    const float dx = (place.x - p->pov->pos.x).Float(), dy = (place.y - p->pov->pos.y).Float();
    vec_t<fixed_t> at = place;
    at.z += 72;
    const Spot s = InView(p, at);
    Mark k = {s.cell, s.x, s.y, 0, owner, s.shown ? seen : unseen, number, taker, part, name};
    if (!s.shown)
    {
        const float yaw = float(p->pov->yaw) * float(M_PI / 2147483648.0);
        k.edge = dx * sinf(yaw) - dy * cosf(yaw) < 0 ? -1 : 1;
    }
    marks.push_back(k);
}

static std::string Meters(const PlayerInfo *p, const vec_t<fixed_t> &place)
{
    const float dx = (place.x - p->pov->pos.x).Float(), dy = (place.y - p->pov->pos.y).Float();
    return std::to_string(int(std::sqrt(dx * dx + dy * dy) / 32)) + " m";
}

/// The signs to the posts: a place is no secret, so both sides see them through walls.
static void LookForPosts(const PlayerInfo *p)
{
    WatchPosts(p);
    if (Dead(p))
        return;
    for (size_t i = 0; i < p->mp->posts.size(); i++)
    {
        const dom::Post &post = p->mp->posts[i];
        if (p->mp->InRing(p, int(i)))
            continue;
        const std::string meters = Meters(p, post.pos);
        std::string text;
        if (post.taker != sides::EITHER)
            text = std::string(sides::Name(post.taker)) + " is taking it";
        else if (post.owner == p->team)
            text = "Yours, " + meters;
        else if (post.owner != sides::EITHER)
            text = std::string(sides::Name(post.owner)) + ", " + meters;
        else
            text = "Nobody's, " + meters;
        PointTo(p, post.pos, post.owner, post.taker, i, std::string(1, dom::Letter(i)), Part(post), post.owner == sides::EITHER && post.taker == sides::EITHER ? "Take it" : text, text);
    }
}

static void WatchGoals(const PlayerInfo *p)
{
    const Map *m = p->mp;
    const assault::Match &a = m->match;
    News &n = news[p->number];
    const int now = m->maptic;
    const bool first = n.map != m->info->mapnumber || now < n.seen || now > n.seen + TICRATE, attacks = p->team == a.Attacker();
    if (first)
        n = News();
    const std::string attacker = SideName(a.Attacker());
    const int goals = a.goals, next = min(a.next, goals - 1);
    const std::string on = "goal " + std::to_string(next + 1);
    const bool last = a.phase == assault::FIGHT && !a.clock;
    const std::string soon = std::to_string(Seconds(a.hold)) + " seconds";
    if (!first)
    {
        if (a.phase == assault::FIGHT && n.phase == assault::READY)
            Announce(p->number, now, a.Attacker(), next, attacks ? "Attack!" : attacker + " attacks", attacks ? "Take " + on + ": stand in its ring" : "Keep them out of the ring of " + on);
        else if (a.phase == assault::FIGHT && a.next > n.next)
        {
            const std::string fell = "oal " + std::to_string(a.next);
            Announce(p->number, now, a.Attacker(), a.next - 1, !attacks ? "G" + fell + " is lost" : p->captures > n.captures ? "You took g" + fell : "G" + fell + " is done",
                 attacks ? a.hold ? "The way to " + on + " opens in " + soon : "On to " + on + ". Your side comes back here now" : "Fall back to " + on + (a.next == goals - 1 ? ", the last one" : ""));
        }
        else if (n.hold && !a.hold)
            Announce(p->number, now, a.Attacker(), next, attacks ? "Attack!" : attacker + " attacks", attacks ? "On to " + on : "Keep them out of the ring of " + on);
        else if (last && !n.last)
            Announce(p->number, now, a.Defender(), next, attacks ? "Time is up" : attacker + " is in the ring",
                 attacks ? "Stay in the ring: it goes on until it is empty" : "Time is up, but it goes on until the ring is empty");
        if (a.phase == assault::OVER && n.phase != assault::OVER)
        {
            const assault::Done d = a.done.at(0), e = a.done.at(1);
            const std::string score = SideName(sides::BLUE) + " " + std::to_string(d.goals) + ", " + SideName(sides::RED) + " " +
                                      std::to_string(e.goals);
            const int won = a.Winner();
            Announce(p->number, now, won, max(0, a.next - 1), won == sides::EITHER ? std::string("It is a draw") : won == p->team ? std::string("Your side wins")
                                                                                                          : SideName(won) + " wins",
                 d.goals == e.goals && won != sides::EITHER ? "As many goals, but faster" : "Goals: " + score);
        }
    }
    n.map = m->info->mapnumber;
    n.seen = now;
    n.phase = a.phase;
    n.next = a.next;
    n.hold = a.hold;
    n.last = last;
    n.captures = p->captures;
}

/// The sign to the goal that is fought for, through walls for both sides.
static void LookForGoals(const PlayerInfo *p)
{
    WatchGoals(p);
    const assault::Match &a = p->mp->match;
    if (Dead(p) || a.phase > assault::FIGHT)
        return;
    const vec_t<fixed_t> place = p->mp->posts.at(a.next).pos;
    const int taker = p->mp->posts.at(a.next).taker;
    if (p->mp->InRing(p, a.next))
        return;
    const std::string meters = Meters(p, place);
    const std::string text = taker != sides::EITHER          ? SideName(taker) + " is taking it, " + meters
                             : a.phase == assault::READY       ? "First goal, " + meters
                             : a.hold                          ? "Next goal, " + meters
                             : p->team == a.Attacker()         ? "Take it, " + meters
                                                               : "Defend it, " + meters;
    PointTo(p, place, p->mp->posts.at(a.next).owner, taker, a.next, std::to_string(a.next + 1), GoalPart(p->mp, a.next), text, text);
}

static void Watch(const PlayerInfo *p)
{
    const Map *m = p->mp;
    News &n = news[p->number];
    const int now = m->maptic, own = p->team, other = ctf::Other(own);
    // the first look, also after loading a game
    const bool first = n.map != m->info->mapnumber || now < n.seen || now > n.seen + TICRATE;
    if (first)
        n = News();
    if (!first)
    {
        const ctf::Flag &mine = m->flags[own], &theirs = m->flags[other];
        if (theirs.state == ctf::CARRIED && theirs.carrier == p->number && n.carrier[other] != p->number)
        {
            Announce(p->number, now, other, -1, std::string("You have the ") + (other == sides::RED ? "red" : "blue") + " flag",
                 mine.state == ctf::HOME ? "Bring it to your own flag" : "Your own flag is away: it must be home before you can score");
            n.hint = now + 8 * TICRATE;
        }
        else if (n.carrier[other] == p->number && theirs.carrier != p->number)
            n.until = now; // put down
        if (mine.state == ctf::CARRIED && mine.carrier != n.carrier[own])
        {
            const PlayerInfo *c = game.FindPlayer(mine.carrier);
            Announce(p->number, now, own, -1, "Your flag is gone", (c ? c->name : std::string("Somebody")) + " has it");
        }
        if (mine.state == ctf::DROPPED && n.state[own] != ctf::DROPPED)
            Announce(p->number, now, own, -1, "Your flag is on the floor",
                 "Touch it to send it home. By itself it goes in " + std::to_string(Seconds(mine.tics)) + " seconds.");
        if (mine.state == ctf::HOME && n.state[own] != ctf::HOME)
            Announce(p->number, now, own, -1, "Your flag is home again", "");
        const std::string score = SideName(sides::BLUE) + " " + std::to_string(game.teams[sides::BLUE]->score) + ", " +
                                  sides::Name(sides::RED) + " " + std::to_string(game.teams[sides::RED]->score);
        for (int s : {sides::BLUE, sides::RED})
            if (game.teams[s]->score > n.score[s])
                Announce(p->number, now, s, -1, p->captures > n.captures ? "You brought it home" : std::string(sides::Name(s)) + " scores", score);
    }
    n.map = m->info->mapnumber;
    n.seen = now;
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
    if (!Active() || !(Flags(p) || Posts(p) || Goals(p)) || !p->pov || !p->pawn || !sides::Real(p->team))
        return;
    if (Posts(p))
    {
        LookForPosts(p);
        return;
    }
    if (Goals(p))
    {
        LookForGoals(p);
        return;
    }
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
        Mark k = {s.cell, s.x, s.y, 0, side, text, -1, sides::EITHER, 0, ""};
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

/// A square, a diamond or a disc, <s> high; below <level> in <fill> and above it in <back>.
static void Shape(int side, float x, float y, float s, float level, Rgb back, Rgb fill)
{
    if (side == sides::BLUE)
    {
        const float in = s * 0.06f, top = y + in, high = s - 2 * in, split = max(top, min(top + high, level));
        canvas::Fill(x + in, top, high, split - top, back);
        canvas::Fill(x + in, split, high, top + high - split, fill);
        return;
    }
    const int rows = max(12, int(s / 1.5f));
    for (int i = 0; i < rows; i++)
    {
        const float h = s / rows, at = (i + 0.5f) * h - s / 2;
        const float half = side == sides::RED ? s / 2 - fabsf(at) : sqrtf(max(0.0f, s * s * 0.22f - at * at));
        canvas::Fill(x + s / 2 - half, y + i * h, 2 * half, h + 0.3f, y + (i + 0.5f) * h < level ? back : fill);
    }
}

/// The sign of a post: blue is a square, red a diamond, nobody's a dashed circle, so that the color
/// is not all that tells them apart.  It fills from below in the color of who is taking it.
void DrawPost(float x, float y, float s, int post, int owner, int taker, float part)
{
    DrawSign(x, y, s, std::string(1, dom::Letter(post)), owner, taker, part);
}

void DrawSign(float x, float y, float s, const std::string &name, int owner, int taker, float part, bool later)
{
    const Rgb none = {52, 44, 38};
    const Rgb back = owner == sides::EITHER || later ? none : ColorOf(sides::Color(owner));
    const Rgb fill = taker == sides::EITHER ? back : ColorOf(sides::Color(taker));
    const float level = y + s * (1 - (taker == sides::EITHER ? 0 : part));
    if (owner != sides::EITHER)
        Shape(owner, x, y, s, y + s, later ? DIM : WHITE, later ? DIM : WHITE); // the rim
    const float rim = owner == sides::EITHER ? 0 : max(1.5f, s * 0.06f);
    Shape(owner, x + rim, y + rim, s - 2 * rim, level, back, fill);
    if (owner == sides::EITHER)
        for (int i = 0; i < 12; i++)
        {
            const float a = i * float(M_PI) / 6, d = max(2.0f, s * 0.09f);
            canvas::Fill(x + s / 2 + cosf(a) * s * 0.46f - d / 2, y + s / 2 + sinf(a) * s * 0.46f - d / 2, d, d, WHITE);
        }
    Centred(BODY, s * 0.56f, x + s / 2, y + s / 2, later ? DIM : WHITE, name);
}

void DrawFlagMarks()
{
    for (const Mark &m : marks)
    {
        float left = 0, top = 0, w = 0, h = 0;
        Box(m.cell, left, top, w, h);
        const bool small = cv_splitscreen.value > 0;
        const float size = small ? 17 : 20, bh = size * (m.post < 0 ? 1.5f : 1.8f), k = bh / 48;
        const float bw = canvas::TextWidth(BODY, size, m.text) + (m.post < 0 ? 34 * k + 22 : bh + 18);
        float x = m.x, y = m.y;
        canvas::ToPage(x, y);
        if (m.edge)
        {
            x = m.edge < 0 ? left + 10 : left + w - bw - 10;
            y = top + h * (m.post >= 0 ? 0.4f : m.side == sides::BLUE ? 0.52f : 0.6f);
            if (m.post >= 0)
                y += m.post * (bh + 4);
        }
        else
        {
            x = max(left + 4, min(left + w - bw - 4, x - bw / 2));
            y = max(top + 4, y - bh - 8);
        }
        const int of = m.taker == sides::EITHER ? m.side : m.taker;
        const Rgb c = of == sides::EITHER ? PAPER : ColorOf(sides::Color(of));
        canvas::Fill(x, y, bw, bh, BLACK, 0.8f);
        if (m.post < 0)
            canvas::Fill(x, y, bw, bh, c, 0.75f);
        else
            canvas::Fill(x, y + bh - 4, bw, 4, c);
        for (int i = 0; i < 4; i++) // the tip
            if (m.edge)
                canvas::Fill(m.edge < 0 ? x - 2 * (i + 1) : x + bw + 2 * i, y + bh / 2 - (8 - 2 * i), 2, 2 * (8 - 2 * i), c, 0.9f);
            else
                canvas::Fill(x + bw / 2 - (8 - 2 * i), y + bh + 2 * i, 2 * (8 - 2 * i), 2, c, 0.9f);
        if (m.post < 0)
            DrawFlag(x + 9, y + bh / 2 - 16 * k, true, k);
        else
            DrawSign(x + 6, y + 3, bh - 10, m.name, m.side, m.taker, m.part);
        canvas::Text(BODY, size, x + (m.post < 0 ? 34 * k + 12 : bh + 6), y + bh / 2, WHITE, m.text);
    }
    marks.clear();
}

/// The post one stands at while it changes hands, or while the others are there.
static void DrawTaking(const PlayerInfo *p, float x, float y, float w, float h, bool split)
{
    const assault::Match &a = p->mp->match;
    const bool goals = a.On();
    if (goals && a.phase != assault::FIGHT)
        return;
    const std::vector<dom::Post> &posts = p->mp->posts;
    for (size_t i = goals ? a.next : 0; i < (goals ? size_t(a.next + 1) : posts.size()); i++)
    {
        const dom::Post &post = posts[i];
        if (!p->mp->InRing(p, int(i)))
            continue;
        const std::string letter = goals ? std::to_string(i + 1) : std::string(1, dom::Letter(i)), name = (goals ? "goal " : "post ") + letter;
        const PlayerInfo *other = NULL;
        for (const PlayerInfo *o : p->mp->players)
            if (ctf::Alive(o, p->mp) && sides::Real(o->team) && o->team != p->team && p->mp->InRing(o, int(i)))
                other = o;
        if (!other && post.owner == p->team && post.taker == sides::EITHER)
            return;
        const std::string head = other ? other->name + " is here too"
                                 : post.taker == p->team ? "Taking " + name
                                                         : (goals ? "Goal " : "Post ") + letter;
        const std::string sub = other ? (goals ? "It stands still" : "Nobody gets it") : "Stay in the ring";
        const float size = split ? 17 : 22, s = size * 2.4f, pad = 12;
        const float bw = min(w - 16, max(split ? 280.0f : 440.0f, s + 3 * pad + canvas::TextWidth(BODY, size, head) +
                                                                      canvas::TextWidth(BODY, size, sub) + 24));
        const float bh = s + 2 * pad, bx = x + (w - bw) / 2, by = y + h - bh - (split ? 8 : 24);
        canvas::Fill(bx, by, bw, bh, BLACK, 0.85f);
        const float part = goals ? GoalPart(p->mp, i) : Part(post);
        DrawSign(bx + pad, by + pad, s, letter, post.owner, post.taker, part);
        const float tx = bx + s + 2 * pad, tw = bw - s - 3 * pad;
        canvas::Text(BODY, size, tx, by + pad + size * 0.6f, WHITE, head);
        canvas::Text(BODY, size, tx + tw - canvas::TextWidth(BODY, size, sub), by + pad + size * 0.6f, PAPER, sub);
        const float bar = by + bh - pad - size * 0.7f;
        canvas::Fill(tx, bar, tw, size * 0.6f, Rgb{58, 50, 45});
        if (goals) // where it stays
            for (int k = 1; k < assault::PARTS; k++)
                canvas::Fill(tx + tw * k / assault::PARTS - 1, bar - 4, 2, size * 0.6f + 8, DIM);
        if (post.taker != sides::EITHER)
        {
            const Rgb c = ColorOf(sides::Color(post.taker));
            canvas::Fill(tx, bar, tw * part, size * 0.6f, c);
            if (other) // held up
                for (float at = 0; at + 6 < tw * part; at += 16)
                    canvas::Fill(tx + at, bar, 6, size * 0.6f, BLACK, 0.5f);
        }
        return;
    }
}

/// The button or key that puts the flag down.
static std::string DropButton(const PlayerInfo *p)
{
    for (int i = 0; i < NUM_LOCALHUMANS; i++)
        if (LocalPlayers[i].info == p)
        {
            if (i == 0 && TouchNames())
                return ""; // there is no button for it on the screen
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
        if (!Active() || !(Flags(p) || Posts(p) || Goals(p)) || Dead(p))
            continue;
        const News &n = news[p->number];
        float x = 0, y = 0, w = 0, h = 0;
        Box(InView(p, p->pawn ? p->pawn->pos : vec_t<fixed_t>(0, 0, 0)).cell, x, y, w, h);
        const int now = p->mp->maptic;
        const bool posts = Posts(p), goals = Goals(p);
        if (posts || goals)
            DrawTaking(p, x, y, w, h, split);
        if (goals && (now >= n.until || !p->mp->match.hold)) // the news that a goal fell come first
            DrawWait(p, x, y + (split ? 34 : 112), w, split);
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
        if (now >= n.until || n.head.empty() || (goals && p->mp->match.phase == assault::CHANGE))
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
        if (posts)
        {
            const dom::Post &post = p->mp->posts[n.post];
            DrawPost(bx + pad - 5, by + bh / 2 - 17 * k, 34 * k, n.post, post.owner, post.taker, Part(post));
        }
        else if (goals)
            DrawGoal(bx + pad - 5, by + bh / 2 - 17 * k, 34 * k, p->mp, n.post);
        else
        {
            canvas::Fill(bx + pad - 5, by + bh / 2 - 19 * k, 34 * k, 38 * k, ColorOf(sides::Color(n.side)), 0.75f);
            DrawFlag(bx + pad, by + bh / 2 - 16 * k, p->mp->flags[n.side].state == ctf::HOME, k);
        }
        const float tx = bx + pad + 34 * k + 6;
        canvas::Text(HEAD, big, tx, by + (sub.empty() ? bh / 2 : big * 0.95f), WHITE, n.head);
        if (!sub.empty())
            canvas::Text(BODY, small, tx, by + bh - small * 0.95f, PAPER, sub);
    }
}

} // namespace match

// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief What the modern menus and the screens of a game with others are drawn with.

#ifndef modern_draw_h
#define modern_draw_h 1

#include <string>

#include "m_fixed.h"
#include "safe/cstr.h"
#include "sides.h"
#include "vect.h"

#include "splitlayout.h"
#include "v_canvas.h"

class PlayerInfo;

namespace modern
{
using canvas::Rgb;

struct Theme
{
    Rgb a, b;    ///< the chosen row, left and right
    Rgb hi, dk;  ///< its edges
    Rgb title;   ///< headings
    Rgb list;    ///< the large rows
    Rgb accent;  ///< values
    Rgb shade;   ///< over what is behind the menu
    Rgb panel;   ///< boxes
    int stone[3]; ///< the bar at the bottom, percent
    const char *hero;
};

const Theme &Look();

static const Rgb PAPER = {244, 230, 216}, DIM = {178, 158, 142}, WHITE = {255, 255, 255}, BLACK = {0, 0, 0},
                 MARK = {255, 176, 46};
static const canvas::Font BODY = canvas::BODY, HEAD = canvas::HEAD;

void Panel(float x, float y, float w, float h, float alpha = 0.88f);
/// The bar behind the current row.
void Chosen(float x, float y, float w, float h, bool fade);
/// Text cut off at a width.
void Fit(canvas::Font f, float size, float x, float y, float w, Rgb c, std::string s);
void Centred(canvas::Font f, float size, float mid, float y, Rgb c, const std::string &s);
/// A player, running on the spot.
void DrawMarine(int ptype, int color, float x, float y, float w, float h, int turn = 0);
/// The buttons of a controller are named, not keys.
bool PadNames();
/// ... or there are no names, because fingers do it all.
bool TouchNames();
/// "Press any key", or what there is to press.
std::string AnyButton();
std::string KeyNames(short (&gc)[2]);
/// "2:05"
std::string Clock(int seconds);

} // namespace modern

namespace match
{
/// The color of a player, for names: a dark one is hard to read over the game.
modern::Rgb Lettering(int color);

// between match_screens.cpp and flag_screens.cpp
struct Spot
{
    bool shown;      ///< inside the view
    float x, y;      ///< pixels
    SplitCell cell;  ///< the view, without its status bar
};
/// Where a place in the level is in the view of this player that was just drawn.
Spot InView(const PlayerInfo *p, const vec_t<fixed_t> &at);
bool Flags(const PlayerInfo *p); ///< plays for them now
bool Posts(const PlayerInfo *p); ///< and for those of domination
bool Goals(const PlayerInfo *p); ///< and for the goals of assault
bool Dead(const PlayerInfo *p);
modern::Rgb ColorOf(int color);
/// A flag of 26 x 32: in white when it stands in its base, else only its outline.
void DrawFlag(float x, float y, bool home, float size = 1);
/// Over the views.
/// The sign of a post of domination, <s> high.
void DrawPost(float x, float y, float s, int post, int owner, int taker, float part);
/// The same with any name on it.  \p later: it does not count yet.
void DrawSign(float x, float y, float s, const std::string &name, int owner, int taker, float part, bool later = false);
/// A goal of assault: done, fought for, or later.
void DrawGoal(float x, float y, float s, const class Map *m, int goal);
/// How much of it is done.
float GoalPart(const class Map *m, int goal);
void DrawGoalScores(const PlayerInfo *me, const PlayerInfo *any, float right, float middle, float y);
/// The name of a side.
inline std::string SideName(int side)
{
    return safe::text(sides::Name(side));
}
/// A sword for who attacks, a shield for who defends.
void DrawRole(bool attacks, float x, float y, float s);
/// At the end: both rounds, 146 high.
void DrawRounds(float x, float y, float w);
void DrawWait(const PlayerInfo *p, float x, float y, float w, bool split);
void DrawChange(const PlayerInfo *me, const class Map *m, float middle, float y);
void DrawFlagMarks();
void DrawFlagNews();
void ForgetFlagMarks();
} // namespace match

#endif

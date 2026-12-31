// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief The chat window at the bottom left, and what happens to the others at the top right.
///
/// With the modern menus only.  The classic ones keep their line at the top of the screen.

#ifndef chat_h
#define chat_h 1

#include <string>
#include <vector>

struct consvar_t;
struct event_t;

namespace chat
{

void Register();
consvar_t &Setting(); ///< showchat

/// There is somebody elsewhere to talk to, or could be.
bool Available();

/// The window is open, and what is typed goes there.
bool Open();
/// \p seat: who of this screen speaks.
void Start(int seat);
void Close();
/// Eats the keys while it is open, before the menu and the console see them.
bool Responder(const event_t *ev);

enum Button
{
    SEND,
    CLOSE,
    ERASE,
    TEAM ///< to the team, or to all
};
void Press(Button b);

/// Somebody said something that a player of this screen may read.
/// \p team: not everybody did.  False if it goes to the classic place.
bool Heard(const std::string &name, int color, bool team, const std::string &text);

/// A line for the top right.  A color is a player's, or -1.
struct Part
{
    std::string text;
    int color;
};
void Tell(const std::vector<Part> &line);
/// "Romero entered the game": the name in its color.  To the classic place without the modern menus.
void Notice(const std::string &text);

/// Over the game.  \p top: what is above the lines at the right.
void Draw(float top);

/// Where the lines at the right end that reach further left than \p x; \p top if none does.  In the page.
float Under(float x, float top);

/// For -keys: ", chat to all: hello", or nothing.
std::string Describe();

} // namespace chat

#endif

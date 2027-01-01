// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief From one game to another without the window going away.
///
/// The engine loads one game and keeps it, so another game needs another start of the program.  The
/// running program starts it, keeps its window with a loading picture, and leaves when the new one,
/// which has loaded behind it, shows its first pictures.

#ifndef i_handover_h
#define i_handover_h 1

#include <string>
#include <vector>

struct SDL_Window;

/// The window of the game, or NULL.
SDL_Window *I_TheWindow();

/// Starts the program with these arguments and calls \p draw (with the milliseconds since) until it is
/// there; then this program ends, and I_HandOver does not return.  False: the new one did not come up,
/// and nothing of it is left.  The game that was running is over in both cases.
bool I_HandOver(const std::vector<std::string> &args, void (*draw)(unsigned ms));

/// \name In the program that comes
//@{
/// It has come from another game, and its first pictures are not there yet.
bool I_HandoverPending();
/// Another program waits for it: until the first pictures are there its windows are not to be seen.
bool I_HandoverHidden();
/// Puts a new window where the one of the other program is.
void I_HandoverPlace(SDL_Window *window);
/// A picture of the game loop has been drawn.  True once, when it is time to open the menu.
bool I_HandoverFrame();
//@}

/// \name The game is a library (i_engine.h)
/// Then there is one program and one window for all games.  "-samewindow IWAD" says that another game
/// was there, and which one: that comes back if the new one does not load.
//@{
/// Thrown through the whole game, up to its start.
struct NextGame
{
    std::vector<std::string> arguments;
};
bool &I_InLibrary();
/// From \p before to the game of \p args.  Does not return.
[[noreturn]] void I_NextGame(std::vector<std::string> args, const std::string &before, void (*draw)(unsigned ms));
/// An error while the new game loads: back to the one before, or return if that is not the case.
void I_BackToGameBefore();
/// Goes on with the picture of "Loading", instead of the text of the start.  False: there is none to show.
bool I_HandoverLoading();
//@}

/// "-waitfor PID", all that is left of a program that handed over: it ends when that one does, since
/// Steam and AppImage take the end of the first program for the end of the game.  -1: not asked for.
int I_HandoverWait(int argc, char **argv);

#endif

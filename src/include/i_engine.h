// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief The game as a library, which the program loads anew for each game (DL_ENGINE_LIBRARY).
///
/// The engine loads one game and keeps it.  For another one the library is closed and opened again, which
/// makes every variable new, while the program and its window stay.  Discord, OBS and the like follow a
/// window: with a new one their picture would end.

#ifndef i_engine_h
#define i_engine_h 1

/// What the program gives the library, and the library calls: one argument for the next start.
typedef void (*engine_argument_t)(const char *argument);

/// Plays.  True: once more, with the arguments that \p argument was called with; nothing of the library
/// is in use then, and SDL has the window.  False: the end, with \p code for the system.
typedef bool (*engine_play_t)(int argc, char **argv, engine_argument_t argument, int *code);

#define ENGINE_PLAY "DoomLegacy_Play"

#endif

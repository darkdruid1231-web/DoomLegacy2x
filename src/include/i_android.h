// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2027 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief What the game needs of Android itself.  Only there (interface/sdl/i_android.cpp).

#ifndef i_android_h
#define i_android_h 1

#include <string>
#include <vector>

/// Before anything else: unpacks the files that come with the app, and says where things are.
void I_AndroidStart();

/// The app starts again with these arguments.  Does not return.
void I_AndroidRestart(const std::vector<std::string> &args);

/// The app goes away.  Does not return.
void I_AndroidQuit();

/// The player picks game files, which are copied to the app.
void I_AndroidAddGames();

#endif

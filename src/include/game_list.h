// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief The games on this computer: finding their IWADs, choosing one, and a folder for the
/// saved games of each.
///
/// The engine loads one game and keeps it.  To play another a new start takes over (I_HandOver).

#ifndef game_list_h
#define game_list_h 1

#include <string>
#include <vector>

struct GameFile
{
    std::string id;   ///< "doom2": also the folder of its saved games
    std::string name; ///< "Doom II"
    std::string file; ///< the IWAD, with its path
    std::string info; ///< "32 levels"
    bool runs = true; ///< false: we know what it is but cannot play it
};

/// \p home: the folder for config files and saved games.
void GameList_Init(const std::string &home);

/// The game that was chosen in the menu, its IWAD, or "" if none was or it is gone.
std::string GameList_Chosen();
void GameList_Choose(const std::string &file);

/// All that can be found: where the game looks for its files, beside it, and in Steam.
/// They are looked for once.
const std::vector<GameFile> &GameList_Find();
/// The first of them that runs, "" if there is none.
std::string GameList_First();

/// The game that is running.  Sets where its saved games are.
void GameList_Running(const std::string &file);
const std::string &GameList_RunningId();
const std::string &GameList_RunningFile();
/// The folder for config files and saved games.
const std::string &GameList_Home();
/// Games saved before each had its own folder: takes over those of this game, once.  Call when
/// the files are open.
void GameList_AdoptSaves();

/// Starts the program again with that IWAD; this one shows its title picture until it is there.
/// If it does not load, the game that was running starts again.
void GameList_Switch(const std::string &file);

/// The command line, without the name of the program.
std::vector<std::string> GameList_Words();

/// The arguments for starting again with another IWAD: those that belong to one game are left out.
std::vector<std::string> GameList_Arguments(const std::vector<std::string> &args, const std::string &iwad);

/// The title picture in an IWAD, as red, green and blue.
bool GameList_TitlePicture(const std::string &file, int &w, int &h, std::vector<unsigned char> &rgb);
/// The same from a picture lump and a palette: a patch, or 320 by 200 as it is.
bool GameList_Decode(const std::vector<unsigned char> &pic, const std::vector<unsigned char> &pal, int &w, int &h,
                     std::vector<unsigned char> &rgb);

#endif

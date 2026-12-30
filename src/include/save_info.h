/// \file
/// \brief What the menu shows of a saved game: where it was, how it stood, and a picture.
///
/// The picture and the numbers are in a file of their own next to the savegame ("...0.pic"), so
/// the savegames themselves stay as they are and one without that file can still be loaded.

#ifndef save_info_h
#define save_info_h 1

#include <string>
#include <time.h>

#include "v_canvas.h"

const int SAVE_SLOTS = 6;

struct SaveInfo
{
    bool used = false;
    std::string name; ///< what the player called it
    time_t when = 0;

    bool details = false; ///< the rest is known
    std::string map, skill;
    int seconds = 0; ///< played on this map
    int health = 0;
    int mode = 0; ///< the game it is of (gamemode_t)
    canvas::Bitmap picture;
};

SaveInfo ReadSaveInfo(int slot);
/// Called when a game has been saved.
void SaveInfo_Saved(int slot);
void DeleteSave(int slot);

/// Call once a frame when the scene is drawn and the menu is not: keeps the picture for a save.
void SaveInfo_Frame(bool menu_open);

#endif

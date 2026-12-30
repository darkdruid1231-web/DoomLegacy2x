// Doom Legacy: choosing between the games that were found, before the game itself starts.

#ifndef i_picker_h
#define i_picker_h 1

#include <string>
#include <vector>

struct PickerGame
{
    std::string name; ///< "Doom II"
    std::string file; ///< "doom2.wad"
};

/// Shows the games, starting at one of them.  Returns the one chosen, or -1 to quit.
int I_PickGame(const std::vector<PickerGame> &games, int current);

#endif

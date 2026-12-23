/// \file
/// \brief Debug output categories.
///
/// Debug messages belong to a category.  Nothing is shown on the screen for a category unless it is
/// switched on (console "debug <list>", command line "-debug <list>" or the DL_DEBUG variable, with
/// "-devparm" meaning all of them).  Debug messages always go to stdout and the log file.

#ifndef debug_cats_h
#define debug_cats_h 1

#include <string>

namespace dbg
{
enum Cat
{
    CAT_VIDEO,   ///< video mode, renderer set-up and sizes
    CAT_MAP,     ///< map loading: lumps, nodes, polyobjs, things
    CAT_ACS,     ///< ACS scripts starting, running and ending
    CAT_SPECIAL, ///< line specials and use traces (ExeSpecial, PTR_UseTraverse)
    CAT_TEXTURE, ///< texture, patch and sprite generation and the sky
    CAT_SOUND,   ///< sound and music
    CAT_NET,     ///< networking
    CAT_DEMO,    ///< demo recording and playback
    CAT_AI,      ///< monsters and bots
    CAT_GAME,    ///< anything else of the game that is only of interest to a developer
    NUM_CATS
};

const char *Name(Cat c);     ///< lowercase name, as used on the command line
const char *Describe(Cat c); ///< one line saying what is in the category
Cat Find(const char *name);  ///< case insensitive; NUM_CATS if there is no such category

bool Enabled(Cat c);
bool AnyEnabled();
void DisableAll();

/// Switches categories on or off from a list: names separated by commas or spaces, "all", "none",
/// and "-name" to switch one off.  A list with an unknown name changes nothing, returns false and
/// puts the reason in \p err (when not NULL).
bool Parse(const char *list, std::string *err);

/// "none", "all" or the enabled names (in category order) separated by commas.
std::string Status();
} // namespace dbg

#endif

// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Capture the flag: blue against red, each with a flag in its base.
///
/// Touch their flag to take it, bring it to yours while that is at home to score.  Who dies drops the
/// flag; its own side sends it home by touching it, or it goes by itself after a while.

#ifndef ctf_h
#define ctf_h 1

#include <string>
#include <vector>

#include "sides.h"

class DActor;
class Map;
class MapInfo;
class PlayerInfo;

namespace chat
{
struct Part;
}

namespace ctf
{

/// Editor numbers of ZDoom, which most maps for capture the flag use
enum
{
    EN_BLUE_START = 5080,
    EN_RED_START = 5081,
    EN_BLUE_FLAG = 5130,
    EN_RED_FLAG = 5131
};

/// The dropper can take it again after this long.
enum
{
    DROPPER_WAITS = 2 * 35
};

enum
{
    HOME,
    CARRIED,
    DROPPED
};

struct Flag
{
    int state = HOME;
    int carrier = 0; ///< player number
    int tics = 0;    ///< until it goes home from the floor
    int dropper = 0; ///< who put it down for a team mate: not for them at first
    bool may_drop = false; ///< the carrier has let go of the button since taking it
    ::DActor *mo = nullptr;
};

/// For the scores, also those at the end of a level, when its map may be gone.  Not part of the game's state.
struct Story
{
    bool played = false; ///< this level is about flags
    std::string last;    ///< who brought home the last flag, or nothing
    int health = 0;      ///< and with how much
};
extern Story story;

/// What happens when somebody touches a flag that nobody carries.
enum Touch
{
    NOTHING,
    TAKE,
    RETURN
};

inline Touch Touched(int state, int flag_side, int player_side)
{
    if (!sides::Real(player_side) || state == CARRIED)
        return NOTHING;
    if (player_side != flag_side)
        return TAKE;
    return state == DROPPED ? RETURN : NOTHING;
}

inline int Other(int side)
{
    return side == sides::BLUE ? sides::RED : sides::BLUE;
}

/// The rules ask for it.  Whether it is played on a map: Map::flags is not empty.
bool On();

/// Has the level a flag for each side?  Looks into the WAD.
bool HasFlags(const MapInfo *m);

/// The level after <from> by number, starting over after the last one; <none> if there is no other.
/// <flags>: only those that have them, and this one again if it is the only one.
int NextLevel(const MapInfo *from, bool flags, int none);

/// \name Shared with domination (dom.h)
//@{
/// A line at the top for everybody, with a sound.
void Tell(const std::vector<chat::Part> &line, int sound);
chat::Part Name(const PlayerInfo *p);
/// In this map and on their feet.
bool Alive(const PlayerInfo *p, const Map *m);
//@}

/// The names of the sprites for the game that runs, and the states that show them.
void PrepareSprites();

} // namespace ctf

#endif

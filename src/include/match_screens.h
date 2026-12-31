// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief What a co-op or deathmatch game shows over the view and at the end of a level.
///
/// They come with the modern menus.  With the classic ones, or in a game alone, everything is as it
/// always was.

#ifndef match_screens_h
#define match_screens_h 1

#include <string>
#include <vector>

class PlayerInfo;
class MapInfo;
class Material;

namespace match
{

/// More than one player, and the modern look.
bool Active();

/// From the game: who got whom.
void Fragged(const PlayerInfo *killer, const PlayerInfo *victim);
/// Somebody died, and how: "Crimper was burnt by an imp".
void Fell(const PlayerInfo *victim, const std::string &how);
/// A message to a player of this screen; one of them says how they died.
void Heard(const PlayerInfo *p, const std::string &msg);

/// Notes where the friends of this player are in the view just drawn, for their names.
void LookForFriends(const PlayerInfo *p);
/// The same for the flags, and what this player should know about them.
void LookForFlags(const PlayerInfo *p);
/// ", 2nd" in a deathmatch, or nothing.
std::string PlaceAfterName(const PlayerInfo *p);

/// Over the views.  \p scores: the list of all is asked for, or due.
/// Returns what is free below it at the top right.
float DrawInGame(bool scores);
/// A line about somebody who just died: the top right has those already.
bool AboutDeath(const std::string &line);

/// Co-op: a level is done, or left for another of its hub, and this is the next.  Keeps the way the
/// players went and what they did there.
void LevelDone(const MapInfo *done, const MapInfo *next, int seconds, int kills, int secrets);

/// The game's own map of the episode, in units of its 320x200 picture.
struct EpisodeMap
{
    struct Piece
    {
        Material *m;
        float x, y;
    };
    Material *picture = NULL, *been = NULL, *here = NULL; ///< here: the arrow of the original
    std::vector<Piece> moving;                            ///< what lives on it
    const int (*spots)[2] = NULL;                         ///< of its nine levels, or NULL: it has none
    bool scene = false;                                   ///< the picture is no map: nothing is put on it
    bool next_too = false;                                ///< the next level is on it
};

/// The end of a level.
struct Tally
{
    std::string map, next;
    int seconds, par, kills, items, secrets;
    int left;     ///< seconds until it goes on, or -1
    bool counted; ///< all the numbers are there
    struct Counted
    {
        const PlayerInfo *player;
        int kills, items, secrets; ///< percent, as far as counted
    };
    std::vector<Counted> players; ///< co-op
    bool going = false;           ///< co-op: on the way to the next level
    EpisodeMap map_of;            ///< co-op
};
void DrawTally(const Tally &t);

} // namespace match

#endif

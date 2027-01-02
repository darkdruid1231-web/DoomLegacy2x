// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: g_game.h 508 2007-12-18 21:00:41Z jussip $
//
// Copyright (C) 1993-1996 by id Software, Inc.
// Copyright (C) 1998-2007 by DooM Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief GameInfo class definition

#ifndef g_game_h
#define g_game_h 1

#include <map>
#include <set>
#include <string>
#include <vector>

#include "assault.h"
#include "doomtype.h"
#include "demo_format.h"

class GameType;
class LNetInterface;

using namespace std;

/// skill levels
enum skill_t
{
    sk_baby,
    sk_easy,
    sk_medium,
    sk_hard,
    sk_nightmare
};

/// Game mode. For game-specific rules, IWAD dependent animations etc.
enum gamemode_t
{
    gm_none,
    gm_doom1, // DOOM 1 shareware (E1M9), registered (E3M27), retail (Ultimate DOOM) (E4M36)
    gm_doom2, // DOOM 2 retail (commercial), E1 M34
    gm_heretic,
    gm_hexen
};

/// \brief Game info common to all players.
/// \ingroup g_central
/*!
  There is only one instance in existence, called 'game'.
  It stores all relevant data concerning one game,
  including game state, flags, players, teams, maps etc.
*/
class GameInfo
{
    friend class Intermission;
    friend class PlayerInfo;
    friend class LNetInterface;
    friend class LConnection;
    friend class GameType;

  public:
    /// current state of the game
    enum gamestate_t
    {
        GS_NULL = 0, ///< only used during game startup
        GS_INTRO,    ///< no game running, playing intro loop
        GS_WAIT,
        GS_LEVEL,        ///< we are playing
        GS_INTERMISSION, ///< gazing at the intermission screen
        GS_FINALE,       ///< game final animation
        GS_DEMOPLAYBACK  ///< watching a demo
    };

    gamestate_t state; ///< gamestate

    // demoversion is the 'dynamic' version number, this should be == game VERSION.
    // When playing back demos, 'demoversion' receives the version number of the
    // demo. At each change to the game play, demoversion is compared to
    // the game version, if it's older, the changes are not done, and the older
    // code is used for compatibility.
    unsigned demoversion;

    gamemode_t mode; ///< Which game? Doom? Heretic? Hexen?
    skill_t skill;   ///< skill level

    bool server;    ///< are we the game authority?
    bool dedicated; ///< if so, do we allow local players?

    bool netgame;     ///< only true in a netgame (nonlocal players possible)
    bool multiplayer; ///< only true if >1 players. netgame => multiplayer but not (multiplayer =>
                      ///< netgame)
    bool modified;    ///< an external modification-dll is in use
    bool paused;      ///< is the game currently paused?

    bool inventory; ///< PlayerPawns have an inventory

    // Intro sequences
    int pagetic; ///< how many tics left until demo is changed?
    int demosequence;
    const char *pagename;

    int screenwipe; ///< screen wipe progress: 0: inactive, 1: needed, 2: ongoing
    bool refresh_viewborder;

    unsigned time; ///< how long (in ms) has the game been running?
    unsigned tic;  ///< how many times has the game been ticked?

  public:
    int maxplayers; ///< max # of players allowed
    int maxteams;   ///< max # of teams

    typedef map<int, class PlayerInfo *>::iterator player_iter_t;
    map<int, PlayerInfo *> Players; ///< mapping from player number to PlayerInfo

    vector<class TeamInfo *> teams; ///< the teams in the game
    assault::Story assault_story;   ///< of the level, also after its end
    assault::Match assault_again; ///< what goes on in the second round, between the map and the new one

    /// \name MAPINFO data
    //@{
    typedef map<int, class MapInfo *>::iterator mapinfo_iter_t;
    typedef map<int, class MapCluster *>::iterator cluster_iter_t;

    string mapinfo_lump;               ///< MAPINFO lump used
    map<int, MapInfo *> mapinfo;       ///< all the maps of the current game
    map<int, MapCluster *> clustermap; ///< map clusters or hubs of the current game
    vector<class Episode *> episodes;  ///< game entrypoints
    //@}

    MapInfo *initial_map;       ///< New players will go into this Map,
    int initial_ep;             ///< entering through this entrypoint.
    MapCluster *currentcluster; ///< currently active MapCluster (contains active Maps)

    GameType *gtype;    ///< TEST
    LNetInterface *net; ///< our network interface (netstate and connections)

  public:
    // in g_game.cpp
    GameInfo();
    ~GameInfo();

    void SetState(gamestate_t s);
    void StartIntro();
    void AdvanceIntro();
    void PlayAttractDemo(const char *lumpname);

    void Display();
    void Drawer();
    bool Responder(struct event_t *ev);

    /// returns the player if he is in the game, otherwise NULL
    PlayerInfo *FindPlayer(int number);
    PlayerInfo *FindPlayer(const char *name);

    PlayerInfo *AddPlayer(PlayerInfo *p); ///< tries to add a player to the game
    bool RemovePlayer(int number);        ///< erases player from game
    void ClearPlayers();                  ///< erases all players

    void Pause(bool on); ///< pauses or unpauses the game

    // in sv_main.cpp
  public:
    bool Playing();
    void SV_Reset(bool clear_mapinfo = true);
    bool SV_SpawnServer(bool force_mapinfo);
    void SV_SetServerState(bool open);
    bool SV_StartGame(skill_t skill, int mapnumber, int ep = 0);
    /// the second half of SV_StartGame: runs at once, or when the wait for players is over
    void SV_FinishStartGame();
    void TryRunTics(tic_t realtics);

  private:
    void ReadResourceLumps();
    void SV_ResetScripting();

    // in cl_main.cpp
  public:
    void CL_Reset();
    bool CL_SpawnClient();
    bool CL_StartGame();

    int Serialize(class LArchive &a);
    int Unserialize(LArchive &a);
    void LoadGame(int slot);
    /// Server: serialize the running game into a compressed savegame block for a joining client.
    bool SV_MakeSavegame(std::vector<unsigned char> &out);
    /// Client: replace the local game with the server's savegame and start playing it.
    bool CL_LoadSavegame(const unsigned char *data, size_t length);
    void SaveGame(int slot, const char *description);

    int GetFrags(struct fragsort_t **fs, int type);
    bool CheckScoreLimit();
    /// Builds the team table for the teamplay mode and puts each player in his team (team 0 =
    /// unteamed). 1x derives the team from the player color (teamplay 1) or skin (2).
    void AssignTeams();
    /// In a game of blue against red the server gives a side to everyone without one and lets bots
    /// even them out.  Puts all in their teams at once: every machine calls it for the same tic.
    void GiveSides();
    /// A new level or game begins, for the teams too.
    void ClearTeamScores();

    // in g_mapinfo.cpp
    int Read_MAPINFO();
    void Clear_mapinfo_clustermap();
    MapCluster *FindCluster(int number);
    MapInfo *FindMapInfo(int number);
    MapInfo *FindMapInfo(const char *name);
    MapInfo *FindNextMap(int mapnum, int incr = 1);
    const Episode *GetEpisode(int n);

    // in g_state.cpp
    void Ticker(); ///< ticks the game forward in time
    void StartIntermission();
    void EndIntermission();
    /// Netgames, between two levels: pressing fire or use is a vote to skip ahead.  Call every
    /// tic; true once every player in it has voted.
    bool SkipVote();
    unsigned skip_since = 0; ///< the tic the running vote began
    void ResetSkipVotes();
    /// The vote so far, with the seconds left if a timer runs (else negative).
    void DrawSkipVotes(int seconds) const;
    /// Is there a level running that a savegame for a joining client can be made of?
    bool CanSnapshot();
    std::map<int, int> skip_held; ///< player number -> the buttons SkipVote saw last
    std::set<int> skip_wanted;    ///< players who have voted
    int skip_for = 0, skip_voters = 0;
    void StartFinale(MapCluster *next);

    /// \name UMAPINFO: the map that was left and how, for the text and the end of the game
    //@{
    MapInfo *exit_map = NULL; ///< the map that was left (set by Map::ExitMap)
    bool exit_secret = false; ///< through the secret exit
    bool umi_exit_pending = false; ///< the exit is not yet handled by StartFinale
    bool umi_skip_cluster_finale = false; ///< UMAPINFO has decided what to show
    //@}
    void EndFinale();

    // in g_demo.cpp
    bool Downgrade(int version);
    void BeginRecording();
    void PlayDemo(char *defdemoname);
    void ReadDemoTiccmd(struct ticcmd_t *cmd, int playernum);
    void WriteDemoTiccmd(ticcmd_t *cmd, int playernum);
    bool RunDemoTic(); ///< feeds the demo cmds into (playback) or out of (recording) the players;
                       ///< false when the demo ended and the game was torn down
    void StopDemo();
    /// true while PlayDemo starts the game the demo was recorded in: that start must not
    /// be mistaken for a real game replacing the demo.
    bool demo_starting;
    /// Put back the cvars a demo overwrote, before a quit saves config.cfg.
    void RestoreDemoSettings();
    bool CheckDemoStatus();
};

extern GameInfo game;

/// What a Heretic or Hexen demo keeps between tics for a player (the view angle is built up
/// from the look nibbles of the tics, like the original P_PlayerThink does).
struct RavenDemoState
{
    int lookdir = 0;        ///< original lookdir units, +-110
    bool centering = false; ///< a TOCENTER look is bringing the view back
};

/// Turns one Heretic or Hexen demo cmd into a 2x ticcmd (g_demo.cpp).  \p pclass is the Hexen class
/// (0 fighter, 1 cleric, 2 mage), \p facing the player's current yaw (angle >> 16).
void RavenDemoToTiccmd(const demofmt::DemoCmd &d, gamemode_t mode, int pclass, RavenDemoState &st,
                       short facing, ticcmd_t &c);

/// The game is the shareware Heretic, which leaves out some weapons and items (g_game.cpp).
bool G_HereticShareware();

// demos, in g_demo.cpp
extern bool demorecording;
extern bool demoplayback;
/// Plays a demo of vanilla Doom (1.9 or older), which has to be followed in every detail.
bool VanillaDoomDemo();
extern bool demo_raven; ///< meaningful while demoplayback is set
extern bool timingdemo;
extern bool singledemo;
void G_RecordDemo(char *name);
void G_DeferedPlayDemo(const char *name);
void G_TimeDemo(char *name);

#endif

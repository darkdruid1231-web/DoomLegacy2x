// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief The modern menus: large pages for a controller, the keyboard or the mouse.
///
/// Menu (menu.cpp) decides which kind of menu is showing and hands the modern one its keys and its
/// turn to draw.  Pages that only the classic menus have are opened from here and lead back here.

#ifndef modern_h
#define modern_h 1

#include <string>

#include "m_menu.h"

class MapInfo;

/// data3 of a key event that comes from a controller.
const int KEY_FROM_PAD = 0x504144;

namespace modern
{

enum Page
{
    NONE,
    HOME, ///< the title menu, or the pause menu during a game
    EPISODE,
    CLASS,
    SKILL,
    LOAD,
    SAVE,
    OPTIONS,
    MULTI,
    PLAYER, ///< name, colour, skin ...
    INFO,
    GAMES, ///< which game?
    MATCH, ///< the rules of a game with others
    LOBBY, ///< who is playing?
    BUTTONS, ///< what the buttons of the controller do
    GRAPHICS, ///< everything about the picture
    DEFERRED, ///< ... and one part of it
    KIND,     ///< co-op or deathmatch?
    JOIN,     ///< the games of others
    JOINING,  ///< on the way there
    RULES,    ///< the less usual rules
    SPEED     ///< what the effects cost on this device
};

enum OptionTab
{
    TAB_CONTROLLER,
    TAB_MOUSE,
    TAB_VIDEO,
    TAB_SOUND,
    TAB_GAME,
    TAB_MENUS,
    TAB_MORE,
    NUM_TABS
};

void Register();

/// The player wants the modern menus and the screen and fonts can show them.
bool Wanted();

/// Starts at the title or pause menu.
void Reset();
/// Shows a page: goes back to it if it is one we came through.
void Go(Page p, int tab = -1);

/// The title menu is showing, beside the title pictures and demos, which go on.
bool OnTitle();
/// ... and they are to be drawn small, beside the menu.
bool ShowsPicture();
/// The title pictures and demos run by themselves, no game and no -playdemo.
bool Attract();

void Draw();
void DrawAttract();
/// \p kind: 0 any key, 1 yes or no, 2 waits for a key of its own
void DrawMessage(const char *text, int kind);
/// The key a message takes for this one, -1 if none.
int MessageKey(int key, int kind);

/// \p typed: the letter it stands for, with Shift, or 0.
void Key(int key, int typed = 0);
/// The mouse or a finger, at this pixel of the screen.  True when it was a click: Key(KEY_MOUSE1)
/// or MessageKey(KEY_MOUSE1) then does what is there.
bool Pointer(Menu::pointer_t what, float x, float y);
/// What was used last decides which button names are shown.
void UsedPad(bool pad);
void UsedTouch();
bool TouchNames();

/// \name "Who is playing?"
//@{
enum LobbyKey
{
    LOBBY_READY,
    LOBBY_BACK, ///< not ready after all, or leaves
    LOBBY_START,
    LOBBY_LEFT, ///< another color, or side
    LOBBY_RIGHT
};
/// It is on the screen, and no question over it.
bool Lobby();
int LobbyPlayers();
/// One more player.  Returns their number from 0, or -1 when it is full.
int LobbyAdd();
void LobbyPress(int seat, LobbyKey key);
/// Which color the player of a seat will have in the game that is being set up.
int LobbyColor(int seat);
//@}

std::string Describe();
void Ticker();

/// A game with others from elsewhere waits until \p wanted players are there.  \p host: ours
void DrawWaiting(int here, int wanted, bool host);

/// What there is to see while another game loads: its title picture.
void StartLoading(const std::string &iwad);
void DrawLoading(unsigned ms);

/// "E1M3: Toxin Refinery", or whatever the map is called.
std::string MapTitle(const MapInfo *m);
std::string SkillName(int skill);

} // namespace modern

/// \name What menu.cpp does for the modern menus
//@{
void M_Ask(const char *question, menufunc_t answer); ///< called with 'y' or something else
void M_Say(const char *text);
void M_StopMessage(int choice); ///< closes the question, without an answer
const char *M_SkillText(int skill);
void M_SaveTo(int slot, const char *description);
void M_NewGame(int choice);
void M_Episode(int choice);
void M_Class(int choice);
void M_ChooseSkill(int choice);
void M_LoadSelect(int choice);
void M_EndGame(int choice);
void M_QuitDOOM(int choice);
void M_JoinGame(int choice);
/// Fills game.net->serverlist, until M_StopLooking.
void M_LookForGames(bool internet);
void M_StopLooking(); ///< or stops joining one
std::string M_JoinAddress(); ///< the one typed last
void M_SetJoinAddress(const std::string &s);
/// Goes there, with all of this screen.  False if there is no such place; the player is told.
bool M_JoinGameAt(const std::string &address);
/// Opens a game for the players of this screen.  \p others: and for others, as sv_public and the rest say.
void M_StartOnThisScreen(int players, int map, int skill, bool others);
/// The pages of the classic menus that are used as they are.
enum ClassicPage
{
    CP_KEYS,
    CP_OPTIONS,
    CP_SERVER,
    CP_BOTS,
    CP_NETWORK,
    CP_RULES,
    CP_VIDEO,
    CP_VIDMODE,
    CP_OPENGL,
    CP_LOCALPLAY,
    CP_HOST,
    CP_JOIN,
    CP_PLAYER,
    CP_HELP
};
void M_ClassicPage(ClassicPage p, int player = 0);
//@}

#endif

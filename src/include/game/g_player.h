// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: g_player.h 500 2007-11-09 00:37:13Z smite-meister $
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
/// \brief PlayerInfo class definition.

#ifndef g_player_h
#define g_player_h 1

#include "sides.h"
#include "padbind.h"
#include "padsetup.h"
#include "touchpad.h"
#include "cmdqueue.h"
#include "core/ISerializer.h"
#include "d_items.h"
#include "d_ticcmd.h"
#include "doomtype.h"
#include "tnl_stub.h"
#include <cstddef>
#include <deque>
#include <map>
#include <string>
#include <vector>

using namespace std;
// using namespace TNL;  // Removed - conflicts with std

/// \brief Player states.
///
/// The asterisk means that in this state the player is always associated with a Map.
enum playerstate_t
{
    PST_NEEDMAP,      ///< waiting to be assigned to a Map respawn queue (by GameInfo)
    PST_RESPAWN,      ///< *waiting in the respawn queue of a certain Map
    PST_INMAP,        ///< *playing, camping, spectating or, well, dead on the ground
    PST_FINISHEDMAP,  ///< *like PST_INMAP, but waiting for others to finish too
    PST_LEAVINGMAP,   ///< *still in a Map, waiting to be thrown out
    PST_INTERMISSION, ///< viewing an intermission
    PST_REMOVE        ///< waiting to be removed from the game
};

/// \brief Network player options and preferences.
/// \ingroup g_central
///
/// Things about your avatar that can be changed locally,
/// and which you can setup _before_ entering a game.
/// The server may override any of these when you join a game.
/// Also, you may be given new choices (team etc.) after joining.
class PlayerOptions
{
  public:
    /// requested playername
    string name;

    // Pawn preferences. Can be changed during the game, take effect at next respawn.
    int ptype = -1; ///< what kind of pawn are we playing?
    int color = 0; ///< skin color to be copied to each pawn
    int skin = 0; ///< skin to be copied to each pawn
    int side = 0; ///< blue or red (sides.h), where a game has the two; the server settles "either"

    // Weapon preferences
    bool autoaim = true; ///< using autoaim?
    bool originalweaponswitch = true; ///<
    unsigned char weaponpref[NUMWEAPONS] = {}; ///<

    // Message preferences
    int messagefilter = 2; ///< minimum message priority the player wants to receive

    // TODO chasecam prefs

  public:
    PlayerOptions(const string &n = "");

    int Serialize(class LArchive &a);
    int Unserialize(LArchive &a);

    void Write(class BitStream *stream);
    /// False when the packet ends early or the name does not fit (32 characters plus a NUL).
    bool Read(class BitStream *stream);

    // ISerializer-based methods (TNL-independent)
    void Write(DoomLegacy::ISerializer &s);
    void Read(DoomLegacy::ISerializer &s);
};

/// \brief Player options and preferences.
/// \ingroup g_central
///
/// This class adds the purely local options which are never sent to server.
class LocalPlayerInfo : public PlayerOptions
{
  public:
    bool wait_release = false; ///< netgame, between levels: fire or use still held from the level
    int controlkeyset = 0;
    bool autorun = false;
    int crosshair = 0; // TODO problem

    /// @name This player's controller
    //@{
    bool pad_rumble = true;
    bool pad_gyro = false;
    int pad_gyroturn = padsetup::GYRO_TURN_SPEED; ///< left and right, percent
    int pad_gyrolook = padsetup::GYRO_LOOK_SPEED; ///< up and down, percent
    int pad_turning = 100; ///< percent
    int pad_deadzone = 20; ///< percent
    padbind::Layout pad_buttons;
    //@}

    /// @name Playing on a touchscreen, player 1 only
    //@{
#ifdef __ANDROID__
    int touch_show = touch::AUTO;
#else
    int touch_show = touch::NEVER;
#endif
    int touch_turning = 100; ///< percent
    bool touch_look = false; ///< up and down too
    touch::Pad touch;
    //@}

    int pnumber = 0; ///< player number the server sent during joining
    class PlayerInfo *info = nullptr; ///< Pointer to the corresponding (ghosted) PlayerInfo object.
    class BotAI *ai = nullptr; ///< possible bot AI controlling the player

    /// Netgame client: the view angles last asked for, ahead of the simulated pawn.
    bool view_valid = false;
    short view_yaw = 0, view_pitch = 0;

    // Ticcmd sequence numbers for reliable delivery
    uint16_t ticcmd_seq = 0; ///< Current ticcmd sequence number
    uint16_t last_acked_seq = 0; ///< Last sequence number acked by server

  public:
    LocalPlayerInfo(const string &n = "bot", int keyset = 0);
    void GetInput(int elapsed);

    void UpdatePreferences(); ///< Propagates the preferences to the PlayerInfo or sends them to the
                              ///< server.

    /// Get and increment the sequence number for next ticcmd
    uint16_t NextTiccmdSeq();
};

/// The angle to draw player p's screen at when it is not the body's: a netgame client looking
/// through its own living body sees where it has asked to look, a round trip before the body does.
bool LocalView(const class PlayerInfo *p, const class Actor *viewer, angle_t &yaw, angle_t &pitch);

/// \brief Describes a single player, either human or AI.
/// \ingroup g_central
/*!
  Created when a player joins the game, deleted when he leaves.
  Ghosted over the network.
*/
/// 1x p_inter.c:104: duration of the status bar flash of a pickup.
const int PICKUP_FLASH_TICS = 10;

class PlayerInfo : public NetConnection
{
    friend class GameInfo;
    typedef NetObject Parent;
    TNL_DECLARE_CLASS(PlayerInfo);

    // Stub networking members
    struct NetFlags { void set(int) {} } mNetFlags;
    enum { Ghostable = 1 };
    bool isInitialUpdate() { return false; }

    virtual bool onGhostAdd(class GhostConnection *c);
    virtual void onGhostRemove();
    virtual U32 packUpdate(GhostConnection *c, U32 updateMask, class BitStream *s);
    virtual void unpackUpdate(GhostConnection *c, BitStream *s);

  public:
    /// Ghosting flags
    enum mask_e
    {
        M_IDENTITY = BIT(1),
        M_PAWN = BIT(2),
        M_SCORE = BIT(3),
        M_PALETTE = BIT(4),
        M_HUDFLASH = BIT(5)
    };

  public:
    string name; ///< name of the player
    int number = 0; ///< player number
    int team = 0; ///< player's team

    class LConnection *connection = nullptr; ///< network connection
    unsigned client_hash = 0; ///< hash of the client network address

    playerstate_t playerstate = PST_NEEDMAP; ///< current state of the player
    bool spectator = false; ///< TEST incorporeal, invisible spectator in a map?
    bool bot = false; ///< a computer player; the server runs its AI, clients only know it exists

    int requestmap = 0; ///< the map which we wish to enter
    int entrypoint = 0; ///< which spawning point to use

    class Map *mp = nullptr; ///< the map with which the player is currently associated
    class PlayerPawn
        *pawn = nullptr; ///< the thing that is being controlled by this player (marine, imp, whatever)
    class Actor
        *pov = nullptr; ///< the POV of the player. usually same as pawn, but can also be a chasecam etc...

    PlayerPawn *hubsavepawn = nullptr; ///< copy of the pawn made when entering a map within a hub

    /// \name Scoring
    //@{
    map<int, int> Frags; ///< mapping from player number to how many times you have fragged him
    int score = 0; ///< game-type dependent scoring based on frags, updated in real time
    int kills = 0, items = 0, secrets = 0, time = 0; ///< accomplishments in the current Map
    int captures = 0, returns = 0;   ///< flags brought home: theirs, and the own one
    struct Feats
    {
        int fired = 0, dealt = 0, taken = 0, picked = 0, died = 0;
    } feats; ///< the same, for the titles at the end of a co-op level.  Not saved: they change nothing.
    //@}

    /// \name Message system
    //@{
    enum messagetype_t
    {
        M_CONSOLE = 0, ///< print message on console (echoed briefly on HUD)
        M_HUD          ///< glue message to HUD for a number of seconds
    };

    struct message_t
    {
        string msg;
        int priority = 0;
        int type = 0;
        int extradata = 0;
    };

    deque<message_t> messages; ///< local message queue
    //@}

    /// \name Player feedback
    //@{
    // POV height and bobbing during movement.
    fixed_t viewz;           ///< absolute viewpoint z coordinate
    fixed_t viewheight;      ///< distance from feet to eyes
    fixed_t deltaviewheight; ///< bob/squat speed.

    // HUD flashes
    int palette = -1;
    int shots = 0; ///< shots fired so far, for the rumble of their controller
    int damagecount = 0;
    int bonuscount = 0;
    /// 1x d_player.h:216: status bar pickup flash timers (cvar pickupflash), counted down in Ticker.
    Uint8 key_pickup = 0, health_pickup = 0, armor_pickup = 0, ammo_pickup = 0, weapon_pickup = 0;
    int itemuse = 0;
    int item_wanted = 0; ///< artifact type + 1 to use in the next ticcmd, 0 none
    //@}

    PlayerOptions options; ///< Player preferences.

    /// \name Controls
    //@{
    ticcmd_t cmd; ///< current state of the player's controls
    /// Hexen demos only: the demo's own forward / side values, which a cmd (a char, 100 per run)
    /// cannot hold exactly; 0 when not playing such a demo.  See HexenThrust().
    int demo_raw_forward = 0, demo_raw_side = 0;
    int demo_raw_turn = 0;       ///< Hexen demo angleturn, added to the full-precision yaw
    bool demo_raw_turn_valid = false;
    int invTics = 0; ///< When >0, show inventory in HUD
    int invSlot = 0; ///< Active inventory slot is pawn->inventory[invSlot]
    int invPos = 0; ///< Position of the active slot on HUD, always 0-6
                  //@}

    /// \name Network controls (for multiplayer)
    //@{
    CmdQueue pendingCmds;    ///< netgame server: received from the network, not yet used
    uint16_t last_seq = 0; ///< Last ticcmd sequence number received from client

    //@}

  public:
    PlayerInfo(const LocalPlayerInfo *p = NULL);

    int Serialize(class LArchive &a);
    int Unserialize(LArchive &a);

    // ISerializer-based methods (TNL-independent)
    void Serialize(DoomLegacy::ISerializer &s);
    void Unserialize(DoomLegacy::ISerializer &s);

    void SavePawn();
    void LoadPawn();
    int Color() const; ///< the one they are seen in: that of their side, or their own
    void SetOptions(const PlayerOptions &o);
    void ApplyLook(); ///< the pawn takes on the colour and skin of the options

    // Stub method for networking disabled builds
    void setMaskBits(U32 mask) {}

    void Ticker(); ///< called once a tic for each player


    bool InventoryResponder(short (*gc)[2], struct event_t *ev);

    void
    ExitLevel(int nextmap,
              int ep); ///< sets requestmap and ep if not already set, goes to PST_LEAVINGMAP state
    void Reset(bool resetpawn,
               bool resetfrags); // resets the player (when starting a new level, for example)

    virtual void
    SetMessage(const char *msg, int priority = 0, int type = M_CONSOLE, int extradata = 0);

    /// Client: Calculate the walking / running viewpoint bobbing and weapon swing
    void CalcViewHeight();

    //=============== Some RPCs ===============
    /// The player has entered a new map (owning client should set it up!)
    TNL_DECLARE_RPC(s2cEnterMap, (U8 mapnum));

    /// Server tells the player to start the intermission.
    TNL_DECLARE_RPC(s2cStartIntermission,
                    (U8 finished, U8 next, U32 maptic, U32 kills, U32 items, U32 secrets));

    /// Client tells server that player has finished the intermission.
    TNL_DECLARE_RPC(c2sIntermissionDone, ());

    /// Shorthand for the RPC implementation macro
#define PLAYERINFO_RPC_S2C(methodName, args, argNames)                                             \
    TNL_IMPLEMENT_NETOBJECT_RPC(PlayerInfo,                                                        \
                                methodName,                                                        \
                                args,                                                              \
                                argNames,                                                          \
                                NetClassGroupGameMask,                                             \
                                RPCGuaranteedOrdered,                                              \
                                RPCToGhost,                                                        \
                                0)

#define PLAYERINFO_RPC_C2S(methodName, args, argNames)                                             \
    TNL_IMPLEMENT_NETOBJECT_RPC(PlayerInfo,                                                        \
                                methodName,                                                        \
                                args,                                                              \
                                argNames,                                                          \
                                NetClassGroupGameMask,                                             \
                                RPCGuaranteedOrdered,                                              \
                                RPCToGhostParent,                                                  \
                                0)
};

/// Local human players, then local bot players
extern LocalPlayerInfo LocalPlayers[NUM_LOCALPLAYERS];

/// Observed players (multiple viewports...)
extern vector<PlayerInfo *> ViewPlayers;

bool G_RemoveLocalPlayer(PlayerInfo *p);

// These types hold library strings and containers, whose size differs between
// the production library and the Safe C++ checker. Field order is the layout check.
static_assert(offsetof(PlayerOptions, color) > offsetof(PlayerOptions, ptype), "PlayerOptions field order");
static_assert(offsetof(PlayerOptions, messagefilter) > offsetof(PlayerOptions, weaponpref), "PlayerOptions field order");
static_assert(offsetof(LocalPlayerInfo, last_acked_seq) > offsetof(LocalPlayerInfo, pnumber), "LocalPlayerInfo field order");
static_assert(offsetof(PlayerInfo, last_seq) > offsetof(PlayerInfo, number), "PlayerInfo field order");
static_assert(offsetof(PlayerInfo::message_t, extradata) > offsetof(PlayerInfo::message_t, priority), "message_t field order");

#endif

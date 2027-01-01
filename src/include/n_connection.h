// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: n_connection.h 342 2006-07-13 19:48:06Z smite-meister $
//
// Copyright (C) 2004-2005 by DooM Legacy Team.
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
//
// Description:
//   Network connections using ENet
//
//-----------------------------------------------------------------------------

#ifndef n_connection_h
#define n_connection_h 1

#include "doomdef.h"
#include "tnl_stub.h"
#include "data/d_ticcmd.h"
#include "playout.h"
#include "ticstream.h"
#include <string>
#include <deque>
#include <map>
#include <set>
#include "data/d_ticcmd.h"
#include <list>
#include <vector>

// Forward declarations
class LNetInterface;

// Packet types for direct packet communication
enum PacketType
{
    PKT_CONNECT_REQUEST = 1,
    PKT_CONNECT_ACCEPT,
    PKT_CONNECT_REJECT,
    PKT_DISCONNECT,
    PKT_CHAT,
    PKT_PAUSE,
    PKT_MESSAGE_S2C,
    PKT_NETVAR_S2C,
    PKT_KICK_S2C,
    PKT_OPTIONS_C2S,
    PKT_SUICIDE_C2S,
    PKT_POV_CHANGE_C2S,
    PKT_TICCMD_C2S,
    PKT_TIC_S2C, ///< the server's inputs for one tic (lockstep, netticcmd::EncodeTic)
    PKT_FULL_STATE,
    PKT_FILE_REQUEST_C2S, ///< client asks for files (1x PT_REQUESTFILE)
    PKT_FILE_FRAGMENT_S2C, ///< server sends a piece of a file (1x PT_FILEFRAGMENT)
    PKT_SAVEGAME_REQUEST_C2S, ///< client, files done, asks for the savegame (1x: server pushes it)
    PKT_REPAIR, ///< network repair, both directions (1x PT_REPAIR)
    PKT_NETWAIT, ///< server tells the clients how the wait for players goes (1x PT_NETWAIT)
    PKT_GAME_START_S2C, ///< the server starts a game: skill, map, entry point
    PKT_ROSTER_S2C,     ///< the server lists the players in the game (number, name)
    PKT_SUICIDE_S2C,    ///< a player commits suicide, before the next tic
    PKT_SNAPSHOT_S2C,   ///< the savegame on its way was made here: hold what follows until it has loaded
    PKT_MAPCHANGE_S2C,  ///< the server ends the level: exitlevel or map
    PKT_NOTICE_S2C,     ///< a line for the players to read
    PKT_STREAM_S2C,     ///< the tic stream starts after the tic numbered here (ticstream.h)
    PKT_AFTER_S2C,      ///< an event, with the number of the tic it comes after
    PKT_TICACK_C2S,     ///< the client has every tic up to this number
    PKT_ORDER_S2C,      ///< a ServerOrder
    PKT_SUCCESSOR_S2C,  ///< who hosts if this server is lost (n_migrate.cpp)
    PKT_PROBE_S2C,      ///< try whether you can reach these players
    PKT_PROBE_C2S,      ///< whether one of them answered
    PKT_HEIR_C2S,       ///< the player named to host next has got the word
    PKT_TEST = 0xFF
};

/// Flags of a roster entry.
enum { ROSTER_BOT = 0x01 };

/// What both ends of a connection must agree on besides the game version.  Raise the number with
/// every change to the packets: builds that differ refuse each other instead of misbehaving.
/// An older build sends the bare version string, so it is refused too.
#define NET_PROTOCOL "14"
std::string NetVersionString(); ///< game version and network format

/// \brief Connection between a server and a client using ENet
///
/// Simplified connection class that replaces the TNL GhostConnection.
/// Uses direct packet-based communication via ENet.
/// Maintains GhostConnection inheritance for compatibility with existing code.
class LConnection : public GhostConnection
{
    typedef GhostConnection Parent;

  public:
    std::vector<class PlayerInfo *> player; ///< Serverside: Players on this connection.

    /// Clientside: Local players that wish to join a remote game.
    static std::list<class LocalPlayerInfo *> joining_players;

  public:
    LConnection();
    ~LConnection();

    // Stub methods for ghost replication compatibility
    void postNetEvent(class NetEvent *e) { (void)e; }

    /// Get the network interface
    LNetInterface *getNetInterface() const { return netInterface; }
    void setNetInterface(LNetInterface *n) { netInterface = n; }

    /// Client side of a connection to `server`.
    void initClientSide(LNetInterface *n, const Address &server)
    {
        netInterface = n;
        remoteAddress = server;
        isServer = false;
        initiator = true;
    }
    /// Server side of a connection from the client at `from`, ENet peer `p`.
    void initServerSide(LNetInterface *n, const Address &from, struct _ENetPeer *p)
    {
        netInterface = n;
        remoteAddress = from;
        isServer = true;
        initiator = false;
        peer = p;
    }

    /// Get connection state
    int getConnectionState() const { return connectionState; }

    /// Get network address as string
    const char *getNetAddressString() const;

    /// Get network address
    Address getNetAddress() const;

    /// Check if this is a connection to server (client-side)
    bool isConnectionToServer() const { return !isServer; }

    /// Check if this is the initiator of the connection
    bool isInitiator() const { return initiator; }

    //============================================================
    // Connection management
    //============================================================

    /// Send a packet to this connection
    void sendPacket(const void *data, size_t size);
    size_t last_sent_size = 0; ///< bytes of the last packet handed to sendPacket (diagnostics, tests)

    /// Handle incoming packet
    void handlePacket(PacketType type, lnet::BitStream *stream);

    //============================================================
    // Connect/Disconnect
    //============================================================

    /// client sends info to server and requests a connection
    void writeConnectRequest(lnet::BitStream *stream);

    /// server decides whether to accept the connection
    bool readConnectRequest(lnet::BitStream *stream, const char **errorString);

    /// server sends info to client
    void writeConnectAccept(lnet::BitStream *stream);

    /// client decides whether to accept the connection
    bool readConnectAccept(lnet::BitStream *stream, const char **errorString);

    /// Called when a pending connection is terminated
    void onConnectTerminated(int reason, const char *reasonStr);

    /// Called when an established connection is terminated
    void onConnectionTerminated(int reason, const char *error);

    /// called on both ends of a connection when the connection is established.
    void onConnectionEstablished();

    /// called when a connection or connection attempt is terminated
    void ConnectionTerminated(bool established);

    //============================================================
    // Simplified RPC-like methods (packet-based)
    //============================================================

    void rpcTest(U8 num);
    void rpcChat(S8 from, S8 to, const char *msg);
    void rpcPause(U8 pnum, bool on);
    void rpcMessage_s2c(S8 pnum, const char *msg, S8 priority, S8 type);
    void rpcSendNetVar_s2c(U16 netid, const char *str);
    void rpcKick_s2c(U8 pnum, const char *str);
    void rpcSendOptions_c2s(U8 pnum, lnet::BitStream *buf);
    void rpcSuicide_c2s(U8 pnum);
    void rpcRequestPOVchange_c2s(S32 pnum);
    void rpcTiccmd_c2s(S32 pnum, const struct ticcmd_t *cmd, uint16_t seq = 0);

    /// Server: tell this client the value of every netvar (1x: sent with the join).
    void SendAllNetVars();

    /// Server side: is this one of the players of this connection?
    bool OwnsPlayer(int pnum) const;

    /// Client: files are ready; get the savegame if the server wants us to, else start.
    void clientFilesReady();
    /// Client: give up on the connection (back to the title).
    void resetClient();
    /// Server: build and queue the savegame for this client.
    void SendSavegameToClient();
    /// Client: start playing from what we have.
    void clientStartGame();

  public:
    ticstream::Receiver stream_in; ///< client: the server's tics and events
    Playout playout;               ///< client: when to run them
    ticstream::Barriers stream_events; ///< server: events sent to the client, for the tics
    uint32_t stream_ack = 0;       ///< server: the client has every tic up to this one
    bool playing = false;          ///< server: the client has said it is in the game
    unsigned stream_heard = 0;     ///< server: when stream_ack last moved (I_GetTics)
    unsigned stream_sent = 0;      ///< server: when the client was last sent tics
    bool unheard = false;          ///< server: was named to host next and did not say so
    bool probe_told = false;       ///< server: it has been asked to listen
    std::set<int> probe_asked;     ///< server: players it was asked to reach
    std::map<int, bool> reaches;   ///< server: whether it could, by player number
    bool awaiting_game() const { return awaiting_savegame; } ///< client: still to get the game
    std::map<int, std::deque<std::pair<ticcmd_t, uint32_t>>> sent_cmds; ///< client: per player, newest first, with the tic

  private:
    LNetInterface *netInterface;
    int connectionState;
    bool isServer;
    bool initiator;
    Address remoteAddress;

  public:
    // Peer index for ENet routing (server only)
    int peerIndex;
    /// Server: flags the client sent with its join request (JOINFLAG_*).
    uint8_t join_flags = 0;
    /// What the server told this client to do (netfile::JoinCommand).  Client: from the accept
    /// packet; server: what it decided.
    uint8_t join_command = 0;
    /// Client: what has arrived since the server made the savegame that is still downloading.
    /// It changes the game, so it must be applied to the loaded savegame, in order.
    uint32_t resume_token = 0; ///< server: the client's key to its players after a migration
    uint16_t listen_port = 0;  ///< server: where the client would host
    const Address &getRemoteAddress() const
    {
        return remoteAddress;
    }
    bool savegame_wanted = false; ///< server: waits for a level that can be sent
    /// Client: apply what the tic stream has ready and is due, in the server's order; with
    /// `at_once`, all that is ready.
    void Drain(bool at_once = false);

    /// Client: waiting for the savegame after the files are done.
    bool awaiting_savegame = false;
    /// Client: the savegame being awaited is a repair, not the join.
    bool repairing = false;
    /// Server only: the ENet peer of this client.  (The index above shifts when an earlier
    /// client leaves, the pointer does not.)
    struct _ENetPeer *peer = nullptr;

    /// Per-connection rate-limit cursors (game tic of the last accepted packet).
    int rate_chat_tic = -1000000;
    int rate_suicide_tic = -1000000;
    int rate_options_tic = -1000000;
    /// Set by handlePacket when chat, suicide or options was dropped for rate.
    bool last_action_limited = false;
    /// Set when a variable-length packet ended early or a string did not fit. The packet is ignored.
    bool last_decode_failed = false;
    /// Server: this connection has been taken out of the interface and must be deleted by the caller.
    bool severed = false;
};

/// Flags in the join request (1x d_clisrv.c:1325 join_flags_e, NF_download_savegame).
enum { JOINFLAG_DOWNLOAD_SAVEGAME = 0x10 };

// Termination reasons
enum TerminationReason
{
    ReasonNone = 0,
    ReasonSelfDisconnect,
    ReasonConnectionLost,
    ReasonConnectionRejected
};

#endif

// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: n_interface.h 343 2006-07-14 19:17:10Z smite-meister $
//
// Copyright (C) 2004-2006 by DooM Legacy Team.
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
//   Legacy Network Interface using ENet
//
//-----------------------------------------------------------------------------

#ifndef n_interface_h
#define n_interface_h 1

#include "successor.h"
#include "netprobe.h"
#include "ticstream.h"
#include "tnl_stub.h"
#include "doomdef.h"
#include "net/EnetNetworkAdapter.h"
#include "data/d_ticcmd.h"
#include <map>
#include <functional>
#include <string>
#include <vector>

using namespace std;

// Forward declarations
class LConnection;
class serverinfo_t;

///
/// \brief LNetInterface - Network interface for Legacy using ENet
///
/// Handles server pinging, server lists, connections, and basic network housekeeping.
/// Replaces the TNL-based NetInterface with ENet-based networking.
///
/// Kill a player's pawn as the player's own doing (the console command "kill me").
void SV_Suicide(class PlayerInfo *p);

/// A console command of the server's that changes the game.  Every machine carries it out,
/// between the same two tics (docs/NETPLAY.md).
struct ServerOrder
{
    enum Op : uint8_t
    {
        KILL,     ///< the player dies ("kill <player>")
        MASSACRE, ///< the monsters on the player's map die ("kill monsters")
        ACS,      ///< start an ACS script for the player ("runacs")
        FSSCRIPT  ///< run a FraggleScript script for the player ("fs_runscript")
    };
    uint8_t op = KILL;
    uint8_t player = 0; ///< player number
    int32_t script = 0;
    uint8_t args[5] = {0, 0, 0, 0, 0};
};
/// Carry an order out on this machine (sv_cmds.cpp).
void SV_RunOrder(const ServerOrder &o);

void ApplyMapChange(int mapnumber, int entrypoint); // net/sv_cmds.cpp

/// What a client needs to carry on when its host is lost (net/n_migrate.cpp).
struct MigrationPlan
{
    bool valid = false;
    bool me = false;   ///< we are the next host
    Address host;      ///< else: where to find it
    /// Valid while the next host is being changed.  If me: the one who may be taking our place,
    /// to be tried before we host.  Else: a second place to look.
    Address alt;
    uint32_t token = 0; ///< our key to our players there
    std::vector<int> old_host; ///< the players who leave with the host
    std::map<uint32_t, std::vector<int>> others; ///< next host: everyone's keys and players
};

/// A new private key for a client's players, never 0.
uint32_t NewResumeToken();

class LNetInterface
{
    friend class LConnection;

  public:
    enum netstate_t
    {
        SV_Unconnected,    ///< uninitialized or no network connections
        SV_WaitingClients, ///< server ready and waiting for players to join in
        SV_Running,        ///< server running the game
        CL_PingingServers, ///< client looking for servers
        CL_Connecting,     ///< client trying to connect to a server
        CL_Connected,      ///< client connected to a server
    };

    /// network state
    netstate_t netstate;

  protected:
    /// local constants
    enum
    {
        PingDelay = 3 * TICRATE,  ///< tics to wait between sending server pings
        QueryDelay = 8 * TICRATE, ///< tics to wait between sending server queries

        /// Different types of info packets
        PT_ServerPing = 1,
        PT_PingResponse,
        PT_ServerQuery,
        PT_QueryResponse
    };

    U32 nowtime; ///< time of current/last update in tics

    /// server pinging
    U32 nextpingtime;
    Nonce pingnonce;

  public:
    Address ping_address; ///< Host or a LAN broadcast address used in server search
    bool autoconnect;
    uint16_t game_port = 5029; ///< UDP port of the game server (-port)

    /// Servers to ping besides the LAN broadcast: the server1..3 addresses and, for an Internet
    /// search, the servers the master server listed (1x CL_Update_ServerList).
    vector<Address> extra_pings;

    /// information about currently known servers
    vector<serverinfo_t *> serverlist;

  protected:
    /// server list manipulation
    serverinfo_t *SL_FindServer(const Address &a);
    serverinfo_t *SL_AddServer(const Address &a);
    void SL_Update();
    void SL_Clear();

    /// Handle ping and info packets
    void handleInfoPacket(const Address &a, U8 packetType, BitStream *stream);

    /// Sends out a server ping
    void SendPing(const Address &a, const Nonce &cn);

    /// Pings the LAN broadcast address and every extra address
    void SendPings();

    /// Sends out a server query
    void SendQuery(serverinfo_t *s);

  public:
    // active connections
    class MasterConnection *master_con; ///< connection to master server
    LConnection *server_con;      ///< Current connection to the server, if this is a client.
    std::vector<LConnection *> client_con; ///< Current client connections, if this is a server.

    bool nodownload; ///< CheckParm of -nodownload

    /// ENet network adapter
    EnetNetworkAdapter *adapter;

  public:
    /// The constructor initializes and binds the network interface
    LNetInterface(const Address &bind);

    /// Destructor
    ~LNetInterface();

    /// Checks for incoming packets, sends out packets if needed, processes connections.
    void Update();

    /// Starts searching for LAN servers
    /// \param internet also ask the master server for servers (1x CL_Update_ServerList)
    void CL_StartPinging(bool connectany = false, bool internet = false);

    /// Tries to connect to a server
    void CL_Connect(const Address &a);

    /// Closes server connection
    void CL_Reset();

    // --- Join flow (1x d_clisrv.c CL_ConnectToServer / SV_ConnectRequest) ---

    /// Client: the server accepted us and the files are done (default: wait for the game start).
    /// Replaceable so tests can run without a WAD.
    std::function<void()> on_joined;
    /// Client: the server started a game (default: GameInfo::CL_StartGame).
    std::function<void()> on_game_start;

    /// Every chat line that is shown here goes to this as well (tests listen to it).
    std::function<void(const std::string &)> chat_hook;
    /// Server: a client's suicide request is carried out by this when set (tests).
    std::function<void(class PlayerInfo *)> on_suicide;

    bool server_con_established = false; ///< client: the server accepted the connection
    bool request_sent = false;           ///< client: the connect request is on its way
    unsigned connect_started = 0;        ///< client: when the connection attempt began (tics)
    unsigned last_update = 0;            ///< when Update last ran (tics)

    /// Server: a datagram from a peer without a connection asked to join.
    void SV_HandleConnectRequest(struct _ENetPeer *peer, BitStream *stream);
    /// Server: tell the clients the game has started (skill, map) and who plays.
    void SV_SendGameStart();
    /// Server: tell the clients (one or all) who is in the game.
    void SV_SendRoster(LConnection *only = nullptr);
    /// Handle every packet that is waiting; a client then runs the tics that are due.
    void Receive(const std::function<void()> &reap_disconnects);
    /// Client: as Update, but only that, for the time between two of its own tics.  True if it
    /// has run any.
    bool CL_RunDue();
    /// Client: the inputs of one tic.  We run the tic with them.
    void CL_HandleTic(BitStream *stream);
    uint32_t last_server_tic = 0; ///< client: the last tic run, 0 before the first
    int16_t last_checksum = 0; ///< client: the world as that tic ended
    /// Client: the server started a game / told who is playing.
    void CL_HandleGameStart(BitStream *stream);
    void CL_HandleRoster(BitStream *stream);

    /// Opens a server to the world
    void SV_Open(bool waitforplayers = false);
    void SV_Close();

    /// Removes the given connection from the client_con vector
    bool SV_RemoveConnection(LConnection *c);

    /// Closes all connections, disallows new connections
    void SV_Reset();

    /// 1x D_Quit_NetGame: leave a netgame without leaving the others hanging.  A server tells
    /// all clients that it is shutting down, a client tells the server that it is leaving.
    void QuitNetGame();

    //================================================
    //  RPC callers (simplified - direct packet sending)
    //================================================

    void SendChat(int from, int to, const char *msg);
    void Pause(int pnum, bool on);
    void SendNetVar(U16 netid, const char *str);
    void SendPlayerOptions(int pnum, class LocalPlayerInfo &p);
    void RequestSuicide(int pnum);
    /// Tell the player's client why it is removed (1x: "Go away" for the kick command).
    void Kick(class PlayerInfo *p, const char *reason = "Removed from the game by the server");
    std::string last_kick_reason; ///< client: what the server said when it kicked us

    /// True when this interface is the server's (waiting for or running a game).
    bool isServerSide() const { return netstate == SV_WaitingClients || netstate == SV_Running; }

    /// Show a chat message to the local players it is meant for and, on the server, pass it on
    /// to the clients it is meant for (1x Got_NetXCmd_Saycmd).
    void DeliverChat(int from, int to, const std::string &msg);
    /// Pause or unpause the game here and, on the server, tell the clients (1x Got_NetXCmd_Pause).
    void ApplyPause(int by, bool on);
    /// Server: a client changed its player options (name, colour...). The options are already decoded.
    void SV_GotOptions(LConnection *c, int pnum, const class PlayerOptions &o);
    /// Server: a player's suicide, here and on the clients.
    void SV_DoSuicide(class PlayerInfo *p);
    /// Server: tell the clients the order, then carry it out.
    void SV_DoOrder(const ServerOrder &o);
    /// Server: end the level here and on the clients (ApplyMapChange).
    void SV_DoMapChange(int mapnumber, int entrypoint);
    /// Server: show a line here and on every client but `except`.
    void SV_Notice(const std::string &text, const class LConnection *except = nullptr);
    /// Server: a client wants its pawn killed.
    void SV_GotSuicide(LConnection *c, int pnum);
    /// Server: a client wants to look through another player's eyes.
    void SV_GotPOVChange(LConnection *c, int pnum);
    /// Client: the server removed one of our players.
    void CL_GotKick(int pnum, const char *reason);

    // Send packet to all clients (server)
    void broadcastPacket(const void *data, size_t size);

    // Send packet to specific client
    void sendUnreliableTo(LConnection *conn, const void *data, size_t size);
    ticstream::Sender tic_stream; ///< server: the tics sent lately
    void CL_SendTicAck();
    uint32_t acked = 0;    ///< client: the last acknowledgement sent
    uint32_t acked_at = 0; ///< and when, in tics
    void sendPacketTo(LConnection *conn, const void *data, size_t size);

    //================================================
    //  Ticcmd and Game State networking
    //================================================

    /// Called when server receives a ticcmd from a client
    /// \param seen_tic the last server tic the client had run when it made the command
    void OnReceiveTiccmd(LConnection *conn, S32 pnum, const ticcmd_t *cmd, uint16_t seq = 0,
                         uint32_t seen_tic = 0);

    // --- Host migration (net/n_migrate.cpp) ---
    MigrationPlan plan;        ///< client: from the server, kept in case it is lost
    uint32_t resume_token = 0; ///< client: rejoining after a migration with this key
    Address rejoin_address;       ///< client: the new host, to try again
    unsigned rejoin_deadline = 0; ///< and until when, in tics
    std::map<uint32_t, std::vector<int>> expected; ///< new host: who has yet to come back
    unsigned migrate_deadline = 0; ///< new host: when to stop waiting for them, in tics

    /// Server: name who takes over if we go (`next`, or choose).  That player is told first, and
    /// the others only once it has answered: they must never call on one who does not know.
    void SV_SendSuccessor(LConnection *next = nullptr);
    /// server: tell one of the players; 'alt' while a change is under way
    void SV_ClientPlaying(LConnection *c); ///< it has the level: no longer loading
    void SV_SendPlan(LConnection *to, LConnection *next, LConnection *alt = nullptr,
                     bool hosts = false);
    std::vector<int> SV_Players();            ///< server: the players of the clients, one each
    void SV_Say(const successor::Handover::Words &words); ///< server: send those messages
    LConnection *SV_Find(int number);         ///< server: the client with that player
    void SV_HeirHeard(LConnection *c, uint8_t serial);    ///< server: it answered
    LConnection *SV_ChooseSuccessor(int current);
    void SV_CheckSuccessor(); ///< server: now and then, has the best choice changed?
    void SV_AskProbes();      ///< server: have the players try to reach each other
    unsigned SV_Unreached(int number); ///< server: how many could not reach that player
    void CL_HandleProbe(BitStream *stream);
    void CL_TickProbe();
    NetProbe probe; ///< client: whether we and the others can be reached
    successor::Handover handover;     ///< server: who is next, and who knows it
    MigrationPlan fallback;           ///< client: host after all if the one we try does not
    Address rejoin_other;             ///< client: the other place to look
    unsigned successor_checked = 0;   ///< server: when that was last looked at, in tics
    unsigned plan_sent = 0;           ///< server: waiting for that player's answer since (0: not)
    void CL_HandleSuccessor(BitStream *stream);
    bool CL_HostLost(bool awaiting_game); ///< client: can the game go on without the host?
    static bool InGame(); ///< is a game under way here?
    void CL_Migrate();  ///< then go on: become the host, or find the new one
    void CL_BecomeHost(const MigrationPlan &p);
    bool MigrationWaiting(); ///< new host: true while the game waits for the others
    /// server: who is next, once everybody knows it (-1: nobody, or a change is under way)
    int SettledSuccessor() const
    {
        return handover.Settled();
    }

    /// Server: called at the start of a level tic.  Takes the inputs that have arrived and
    /// sends the set this tic will use to all clients.
    void SV_SendTic();
};

///
/// \brief Vital server properties visible to prospective clients
///
/// A client makes one of these for each server found during server search.
class serverinfo_t
{
  public:
    Address addr;       ///< server address
    Nonce cn;           ///< client nonce sent to server
    U32 token;          ///< id token the server returned
    unsigned nextquery; ///< when should the next server query be sent?

    unsigned ping; ///< computed ping

    int version;          ///< server version
    string versionstring; ///< take a guess
    string name;          ///< server name
    int players;          ///< current # of players
    int maxplayers;       ///< maximum # of players
    string gt_name;       ///< name of the gametype DLL
    U32 gt_version;       ///< DLL version

    // more for the menu, from a server that has it
    enum { CTF = 16, DOMINATION = 17, ASSAULT = 18 }; ///< kinds; older games take them for a deathmatch
    int kind = -1;     ///< deathmatch, 0 co-op
    int mode = -1; ///< gamemode_t
    string gamename; ///< "Doom II"
    string map;      ///< "MAP01: Entryway"

    serverinfo_t(const Address &a);
    void Draw(int x, int y);
    /// False when a string or a fixed field is missing. Leaves the previous fields that did fit.
    bool Read(BitStream &s);
    static void Write(BitStream &s);
    /// What comes after that in the answer to a query, not when joining.
    void ReadMore(BitStream &s);
    static void WriteMore(BitStream &s);
};

#endif

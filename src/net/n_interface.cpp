// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: n_interface.cpp 516 2007-12-22 15:57:58Z jussip $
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

#include <set>
#include "command.h"
#include "ctf.h"
#include "cvars.h"
#include "doomdef.h"

#include "g_pawn.h"
#include "g_map.h"
#include "g_mapinfo.h"  // For PlayerPawn full definition (before other headers that include info.h)

#include "n_connection.h"
#include "n_interface.h"
#include "n_netrepair.h"
#include "n_netwait.h"
#include "netticcmd.h"
#include "netserver.h"
#include "n_netfil.h"
#include "n_mserv.h"
#include "netchat.h"
#include "s_sound.h"

#include "g_game.h"
#include "chat.h"
#include "game_list.h"
#include "modern.h"
#include "g_level.h"
#include "g_mapinfo.h"
#include "g_type.h"
#include "g_player.h"

#include "i_system.h"
#include "headless.h"
#include "m_random.h"

#include "m_misc.h"
#include "vfile.h"
#include "w_wad.h"

//===================================================================
//    Server lists
//===================================================================

serverinfo_t::serverinfo_t(const Address &a)
{
    addr = a;
    nextquery = 0;
    version = 0;
    players = maxplayers = 0;
    gt_version = 0;
}

/// reads server information from a packet
bool serverinfo_t::Read(BitStream &s)
{
    char temp[256];

    if (s.getRemainingBits() < 32)
        return false;
    s.read(&version);
    if (!s.readString(temp, sizeof(temp)))
        return false;
    versionstring = temp;

    if (!s.readString(temp, sizeof(temp)))
        return false;
    name = temp;

    if (s.getRemainingBits() < 64)
        return false;
    s.read(&players);
    s.read(&maxplayers);

    if (!s.readString(temp, sizeof(temp)))
        return false;
    gt_name = temp;
    if (s.getRemainingBits() < 32)
        return false;
    s.read(&gt_version);
    return true;
}

/// writes the current server information from to a packet
void serverinfo_t::Write(BitStream &s)
{
    s.write(game.demoversion);
    s.writeString(LEGACY_VERSIONSTRING);
    s.writeString(netserver::NameForInfo(cv_servername.str).c_str()); // d_clisrv.c:1383
    s.write(static_cast<unsigned int>(NetWait_Players()));
    s.write(cv_maxplayers.value); // d_clisrv.c:1380
    // no gametype is loaded until a game has been started
    s.writeString(game.gtype ? game.gtype->gt_name.c_str() : "");
    s.write(game.gtype ? game.gtype->gt_version : U32(0));
    // TODO more basic info? current mapname? server load?
}

void serverinfo_t::ReadMore(BitStream &s)
{
    char temp[2][64];
    if (s.getRemainingBits() < 16)
        return; // an older one
    const int k = s.readUInt8(), m = s.readUInt8();
    if (!s.readString(temp[0], sizeof(temp[0])) || !s.readString(temp[1], sizeof(temp[1])))
        return;
    kind = k;
    mode = m;
    gamename = temp[0];
    map = temp[1];
}

void serverinfo_t::WriteMore(BitStream &s)
{
    std::string name;
    for (const GameFile &g : GameList_Find())
        if (g.id == GameList_RunningId())
            name = g.name;
    const MapInfo *m = game.initial_map;
    for (auto &p : game.Players)
        if (p.second && p.second->mp)
            m = p.second->mp->info; // where they are now
    s.write(U8(assault::On() ? ASSAULT : dom::On() ? DOMINATION : ctf::On() ? CTF : cv_deathmatch.value));
    s.write(U8(game.mode));
    s.writeString(name.substr(0, 60).c_str());
    s.writeString(modern::MapTitle(m).substr(0, 60).c_str());
}

serverinfo_t *LNetInterface::SL_FindServer(const Address &a)
{
    int n = serverlist.size();
    for (int i = 0; i < n; i++)
        if (serverlist[i]->addr == a)
            return serverlist[i];

    return NULL;
}

serverinfo_t *LNetInterface::SL_AddServer(const Address &a)
{
    if (serverlist.size() >= 50)
        return NULL; // no more room

    serverinfo_t *s = new serverinfo_t(a);
    serverlist.push_back(s);
    return s;
}

void LNetInterface::SL_Clear()
{
    int n = serverlist.size();
    for (int i = 0; i < n; i++)
        delete serverlist[i];

    serverlist.clear();
}

void LNetInterface::SL_Update()
{
    int n = serverlist.size();
    for (int i = 0; i < n; i++)
        if (serverlist[i]->nextquery <= nowtime)
            SendQuery(serverlist[i]);
}

//===================================================================
//     Network Interface
//===================================================================

static const char *ConnectionState[] = {
    "Not connected",
    "Awaiting challenge response",
    "Sending punch packets",
    "Computing puzzle solution",
    "Awaiting connect response",
    "Connect timeout",
    "Connection rejected",
    "Connected.",
    "Disconnected",
    "Connection timed out"
};

LNetInterface::LNetInterface(const Address &bind)
    : adapter(nullptr)
    , master_con(nullptr)
    , server_con(nullptr)
    , netstate(SV_Unconnected)
    , nowtime(0)
    , nextpingtime(0)
    , autoconnect(false)
    , nodownload(false)
{
    (void)bind; // unused for now

    // Create ENet adapter for client mode initially
    adapter = new EnetNetworkAdapter();
}

LNetInterface::~LNetInterface()
{
    // the connections are owned by the interface (SV_Reset and CL_Reset delete them the same way)
    for (size_t i = 0; i < client_con.size(); i++)
        delete client_con[i];
    client_con.clear();
    delete server_con;
    server_con = nullptr;
    delete master_con;
    master_con = nullptr;
    SL_Clear();

    if (adapter)
    {
        adapter->reset();
        delete adapter;
        adapter = nullptr;
    }
}

/// Send an info packet written to `bs` to the address.
static void SendInfo(EnetNetworkAdapter *adapter, const Address &to, lnet::BitStream &bs,
                     const uint8_t *buffer)
{
    if (adapter && to.valid)
        adapter->sendInfoPacket(to.host, to.port, buffer, (bs.getBitPosition() + 7) / 8);
}

void LNetInterface::CL_StartPinging(bool connectany, bool internet)
{
    autoconnect = connectany;
    nowtime = I_GetTics();
    nextpingtime = nowtime;
    pingnonce.getRandom();
    SL_Clear();

    // d_clisrv.c:3042: the broadcast addresses server1..3 are searched as well as the LAN
    extra_pings.clear();
    consvar_t *servers[] = {&cv_server1, &cv_server2, &cv_server3};
    for (consvar_t *cv : servers)
        if (cv->str[0])
        {
            Address a(std::string(cv->str), game_port);
            if (a.valid)
                extra_pings.push_back(a);
        }

    // d_clisrv.c:3046: an Internet search polls the servers the master server lists
    if (internet)
    {
        CONS_Printf("Retrieving server list ...\n");
        std::vector<mserv::ServerEntry> list;
        Master().SetMaster(netserver::FixMasterServer(cv_masterserver.str));
        int e = Master().GetShortList(list);
        if (e != mserv::MS_NO_ERROR)
            CONS_Printf("Cannot get the server list from the master server (%d)\n", e);
        for (const mserv::ServerEntry &s : list)
        {
            Address a(s.ip + ":" + s.port, game_port);
            if (a.valid)
                extra_pings.push_back(a);
        }
    }

    // Initialize as client if not already
    if (!adapter->initializeClient())
    {
        CONS_Printf("Failed to initialize ENet client\n");
        return;
    }

    netstate = CL_PingingServers;
}

/// send out a server ping
void LNetInterface::SendPing(const Address &a, const Nonce &cn)
{
    if (devparm)
        CONS_Printf("Sending out server ping to %s...\n", a.toString().c_str());

    uint8_t buffer[256];
    lnet::BitStream bs(buffer, sizeof(buffer));
    bs.write(U8(PT_ServerPing));
    cn.write(&bs);
    bs.write(LEGACY_VERSION);
    bs.writeString(LEGACY_VERSIONSTRING);
    bs.write(nowtime);

    SendInfo(adapter, a, bs, buffer);
}

/// The LAN broadcast and every extra address
void LNetInterface::SendPings()
{
    SendPing(ping_address, pingnonce);
    for (const Address &a : extra_pings)
        SendPing(a, pingnonce);
    nextpingtime = nowtime + PingDelay;
}

// send out server query
void LNetInterface::SendQuery(serverinfo_t *s)
{
    if (devparm)
        CONS_Printf("Querying server %s...\n", s->addr.toString().c_str());

    uint8_t buffer[256];
    lnet::BitStream bs(buffer, sizeof(buffer));
    bs.write(U8(PT_ServerQuery));
    s->cn.write(&bs);
    bs.write(s->token);

    SendInfo(adapter, s->addr, bs, buffer);

    s->nextquery = nowtime + QueryDelay;
}

/// Handles received info packets
void LNetInterface::handleInfoPacket(const Address &address, U8 packetType, BitStream *stream)
{
    // first 8 bits denote the packet type
    switch (packetType)
    {
        case PT_ServerPing:
            if (game.server && netstate != SV_Unconnected && stream->getRemainingBits() >= 8 * 13)
            {
                if (devparm)
                    CONS_Printf("received ping from %s\n", address.toString().c_str());

                Nonce cn;
                cn.read(stream);

                int version;
                stream->read(&version);
                if (version != LEGACY_VERSION)
                {
                    CONS_Printf("Wrong version (%d.%d)\n", version / 100, version % 100);
                    break;
                }
                char temp[256];
                if (!stream->readString(temp, sizeof(temp)))
                    break;
                if (devparm)
                    CONS_Printf(" versionstring '%s'\n", temp);

                unsigned time;
                stream->read(&time);

                U32 token = computeClientIdentityToken(address, cn);

                uint8_t outbuf[256];
                lnet::BitStream outbs(outbuf, sizeof(outbuf));
                outbs.write(U8(PT_PingResponse));
                cn.write(&outbs);
                outbs.write(token);
                outbs.write(time);

                SendInfo(adapter, address, outbs, outbuf);
            }
            break;

        case PT_PingResponse:
            if (netstate == CL_PingingServers && stream->getRemainingBits() >= 8 * 12)
            {
                if (devparm)
                    CONS_Printf("received ping response from %s\n", address.toString().c_str());

                Nonce cn;
                cn.read(stream);

                if (cn != pingnonce)
                    return; // wrong nonce

                if (SL_FindServer(address))
                    return; // already known

                serverinfo_t *s = SL_AddServer(address);
                if (!s)
                    return;

                s->cn = cn;
                stream->read(&s->token);

                unsigned time;
                stream->read(&time);
                s->ping = (nowtime - time) * 1000 / TICRATE; // ms
                if (devparm)
                    CONS_Printf("ping: %d ms\n", s->ping);

                SendQuery(s);
            }
            break;

        case PT_ServerQuery:
            if (game.server && netstate != SV_Unconnected && stream->getRemainingBits() >= 8 * 8)
            {
                if (devparm)
                    CONS_Printf("Got server query from %s\n", address.toString().c_str());

                Nonce cn;
                cn.read(stream);

                U32 token;
                stream->read(&token);

                if (token == computeClientIdentityToken(address, cn))
                {
                    uint8_t outbuf[512];
                    lnet::BitStream outbs(outbuf, sizeof(outbuf));
                    outbs.write(U8(PT_QueryResponse));
                    cn.write(&outbs);

                    serverinfo_t::Write(outbs);
                    serverinfo_t::WriteMore(outbs);

                    SendInfo(adapter, address, outbs, outbuf);
                }
            }
            break;

        case PT_QueryResponse:
            if (netstate == CL_PingingServers)
            {
                if (devparm)
                    CONS_Printf("Got query response from %s\n", address.toString().c_str());

                serverinfo_t *s = SL_FindServer(address);
                if (!s)
                    return;

                Nonce cn;
                cn.read(stream);
                if (cn != s->cn)
                    return;

                if (!s->Read(*stream))
                    return;
                s->ReadMore(*stream);

                if (autoconnect)
                    CL_Connect(address);
            }
            break;

        default:
            if (devparm)
                CONS_Printf("unknown packet %d from %s", packetType, address.toString().c_str());
            break;
    }
}

// client making a connection
void LNetInterface::CL_Connect(const Address &addr)
{
    Address a = addr; // may refer to a serverlist entry
    if (!a.valid)
    {
        CONS_Printf("Cannot find the server address.\n");
        return;
    }

    // An attract demo still playing would keep ticking its own level behind the connection
    // and hold the cvars it overwrote: end it before joining (1x SV_SpawnServer/CL_Reset do
    // the same through D_DisableDemo).
    if (demoplayback)
        game.StopDemo();

    game.server = false;
    game.netgame = true;
    game.multiplayer = true;
    plan = MigrationPlan(); // this server will give its own
    fallback = MigrationPlan();
    rejoin_other = Address();
    resume_token = 0;
    migrate_deadline = 0;
    expected.clear();

    // Close client adapter and create connection to server
    if (adapter)
    {
        adapter->reset();
        delete adapter;
    }

    adapter = new EnetNetworkAdapter();
    if (!adapter->initializeClient())
    {
        CONS_Printf("Failed to initialize ENet client\n");
        delete adapter;
        adapter = nullptr;
        return;
    }

    adapter->connect(a.hostString().c_str(), a.port);

    server_con = new LConnection();
    server_con->initClientSide(this, a);
    server_con_established = false;
    request_sent = false;
    connect_started = I_GetTics();
    netstate = CL_Connecting;
}

void LNetInterface::CL_Reset()
{
    probe.Close();
    if (server_con)
    {
        // TODO: proper disconnect
        delete server_con;
        server_con = nullptr;
    }

    if (adapter)
    {
        adapter->disconnect();
    }

    netstate = SV_Unconnected;
}

MasterClient &Master()
{
    static MasterClient m;
    static bool init = false;
    if (!init)
    {
        init = true;
        m.log = [](const std::string &s) { CONS_Printf("%s", s.c_str()); };
    }
    return m;
}

void LNetInterface::SV_Open(bool wait)
{
    handover = successor::Handover();
    plan_sent = 0;
    // Close client adapter and create server
    if (adapter)
    {
        adapter->reset();
        delete adapter;
    }

    adapter = new EnetNetworkAdapter();
    uint16_t port = game_port;
    // sv_maxplayers goes up to 32. The old cap of 16 dropped every client after the 16th.
    if (!adapter->initializeServer(port, netserver::MAX_MAXPLAYERS))
    {
        CONS_Printf("Failed to initialize ENet server\n");
        delete adapter;
        adapter = nullptr;
        return;
    }

    if (wait)
        netstate = SV_WaitingClients;
    else
        netstate = SV_Running;

    // d_clisrv.c:4353: register with the master server when the netgame opens
    if (cv_publicserver.value)
    {
        CONS_Printf("Registering this server to the master server ...\n");
        Master().SetMaster(netserver::FixMasterServer(cv_masterserver.str));
        Master().Register(netserver::NameForInfo(cv_servername.str), port, LEGACY_VERSION,
                          LEGACY_REVISION);
    }
}

void LNetInterface::SV_Close()
{
    // Release server port and connections
    if (adapter)
    {
        adapter->reset();
        delete adapter;
        adapter = nullptr;
    }
    client_con.clear();
    netstate = SV_Unconnected;
    CONS_Printf("Server closed\n");
}

bool LNetInterface::SV_RemoveConnection(LConnection *c)
{
    vector<LConnection *>::iterator t = client_con.begin();
    for (; t != client_con.end(); t++)
        if (*t == c)
        {
            client_con.erase(t);
            return true;
        }

    return false;
}

void LNetInterface::QuitNetGame()
{
    if (!adapter)
        return;

    uint8_t buf[4];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_DISCONNECT));
    size_t n = (bs.getBitPosition() + 7) / 8;

    if (game.server)
    {
        // d_clisrv.c:3780 PT_SERVERSHUTDOWN to everybody
        broadcastPacket(buf, n);
    }
    else if (server_con) // d_clisrv.c:3790 PT_CLIENTQUIT
        server_con->sendPacket(buf, n);

    // The packet must leave before the connection is torn down; the ENet level disconnect
    // covers a lost packet.
    adapter->flush();
    adapter->disconnect();
    adapter->flush();
}

void LNetInterface::SV_Reset()
{
    // d_clisrv.c:3784: close the registration with the master server
    Master().Unregister();

    vector<LConnection *>::iterator t = client_con.begin();
    for (; t != client_con.end(); t++)
    {
        // TODO: proper disconnect
        delete *t;
    }
    client_con.clear();

    if (master_con)
    {
        delete master_con;
        master_con = nullptr;
    }

    if (adapter)
    {
        adapter->disconnect(); // say goodbye first, so that nobody has to time us out
        adapter->reset();
    }

    CL_Reset();
}

void LNetInterface::Update()
{
    nowtime = I_GetTics();
    unsigned prev_update = last_update;
    last_update = nowtime;

    NetFile_ServerTick(); // no-op unless a client asked for files
    if (netstate == SV_WaitingClients || netstate == SV_Running)
        SV_CheckSuccessor();
    if (netstate == CL_Connected)
        CL_TickProbe();

    // d_clisrv.c:5969: the server acks the master server every 2 seconds
    if (cv_publicserver.value && (netstate == SV_WaitingClients || netstate == SV_Running))
        Master().Tick(unsigned(uint64_t(nowtime) * 1000 / TICRATE));

    switch (netstate)
    {
        case CL_PingingServers:
            if (nextpingtime <= nowtime)
                SendPings();

            SL_Update();
            break;

        case CL_Connecting:
            // The program may have been busy (video, WADs) since the last call; that is not the
            // server's silence.
            if (!prev_update || nowtime - prev_update > TICRATE)
                connect_started = nowtime;
            // ENet link is up: now ask the server to let us in (1x CL_Send_Join).  The state
            // becomes CL_Connected when the server accepts (PKT_CONNECT_ACCEPT).
            if (server_con && adapter && adapter->isConnected() && !request_sent)
            {
                uint8_t buf[4096];
                lnet::BitStream bs(buf, sizeof(buf));
                bs.write(U8(PKT_CONNECT_REQUEST));
                server_con->writeConnectRequest(&bs);
                // getBuffer(): a long request grows off the stack buffer
                adapter->sendPacket(bs.getBuffer(), (bs.getBitPosition() + 7) / 8);
                request_sent = true;
                // The wait for the answer starts now: a client that was busy starting up (video,
                // WADs) has already used up the time it had to bring the link up.
                connect_started = nowtime;
            }
            // the next host may not have noticed the loss yet: keep trying
            else if (resume_token && nowtime < rejoin_deadline)
            {
                if (nowtime - connect_started > 6 * TICRATE)
                {
                    const uint32_t token = resume_token;
                    const MigrationPlan back = fallback;
                    Address other = rejoin_other;
                    if (other.valid)
                        std::swap(other, rejoin_address);
                    CL_Connect(rejoin_address);
                    resume_token = token;
                    fallback = back;
                    rejoin_other = other;
                    return;
                }
            }
            // nobody took our place after all
            else if (fallback.valid)
            {
                const MigrationPlan p = fallback;
                fallback = MigrationPlan();
                resume_token = 0;
                CL_Reset();
                CL_BecomeHost(p);
                return;
            }
            else if (nowtime - connect_started > 20 * TICRATE)
            {
                CONS_Message("The server does not answer.\n");
                if (server_con)
                    server_con->onConnectTerminated(ReasonConnectionLost, "timeout");
                return;
            }
            break;

        default:
            break;
    }

    // The connection to the server was lost (the server shut down or timed out)
    if (netstate == CL_Connected && server_con && adapter &&
        (!adapter->isConnected() || adapter->ServerSilent()))
    {
        server_con->Drain(true); // what is still waiting for its time may say why
        if (netstate != CL_Connected || !server_con)
            return;
        server_con->onConnectionTerminated(ReasonConnectionLost, "Connection lost");
        return;
    }

    // Clients whose ENet connection went away (the packet does not always arrive first).
    // receivePacket also reports disconnects, so this runs again inside the packet drain.
    auto reap_disconnects = [this]() {
        if (!adapter || (netstate != SV_Running && netstate != SV_WaitingClients))
            return;
        ENetPeer *gone;
        while (adapter->popDisconnectedPeer(gone))
            for (size_t i = 0; i < client_con.size(); i++)
                if (client_con[i]->peer == gone)
                {
                    LConnection *c = client_con[i];
                    c->onConnectionTerminated(ReasonConnectionLost, "Connection lost");
                    delete c;
                    break;
                }
    };
    reap_disconnects();

    // Server discovery packets that came in on the game port
    if (adapter)
    {
        std::string payload;
        uint32_t host;
        uint16_t port;
        while (adapter->popInfoPacket(payload, host, port))
        {
            if (payload.empty())
                continue;
            lnet::BitStream bs(reinterpret_cast<uint8_t *>(&payload[0]), payload.size());
            U8 type = bs.readUInt8();
            handleInfoPacket(Address(host, port), type, &bs);
        }
    }

    Receive(reap_disconnects);
    CL_SendTicAck();
}

bool LNetInterface::CL_RunDue()
{
    if (netstate != CL_Connected || !server_con || !adapter)
        return false;
    const tic_t before = game.tic;
    Receive([]() {});
    return game.tic != before;
}

void LNetInterface::Receive(const std::function<void()> &reap_disconnects)
{
    if (netstate == CL_Connected && server_con)
        server_con->playout.Looked(I_GetTime());

    // Every datagram waiting on the socket. One packet per Update left two of three clients'
    // ticcmds sitting in ENet until later tics, and the single pending-cmd slot kept only the
    // one that was read. 8192 covers a full 32-player game-state packet (ENet reassembles it).
    if (adapter)
    {
        uint8_t buffer[8192];
        for (int budget = 0; budget < 256; budget++)
        {
            size_t len = adapter->receivePacket(buffer, sizeof(buffer));
            // A disconnect event is swallowed inside receivePacket. Reap it before the next packet,
            // and also when this call returned no packet (the disconnect was the last event).
            reap_disconnects();
            if (len == 0)
                break;
            if (buffer[0] == 0)
                continue;

            uint8_t packetType = buffer[0];

            if (netstate == CL_Connecting && server_con &&
                (packetType == PKT_CONNECT_ACCEPT || packetType == PKT_CONNECT_REJECT))
            {
                lnet::BitStream bs(buffer, len);
                bs.readUInt8();
                server_con->handlePacket(static_cast<PacketType>(packetType), &bs);
                if (!server_con)
                    break; // the accept or the reject deleted this connection
            }
            else if (netstate == CL_Connected && server_con)
            {
                // Client: all game packets go to server connection
                if (packetType >= PKT_CHAT || packetType == PKT_DISCONNECT)
                {
                    lnet::BitStream bs(buffer, len);
                    bs.readUInt8(); // consume packet type
                    server_con->handlePacket(static_cast<PacketType>(packetType), &bs);
                    if (!server_con)
                        break;
                }
            }
            else if (netstate == SV_Running || netstate == SV_WaitingClients)
            {
                ENetPeer *peer = adapter->getLastReceivedPeer();
                if (peer)
                {
                    bool known = false;
                    for (size_t i = 0; i < client_con.size(); i++)
                    {
                        // compare peers, not indices: the adapter's index shifts when an
                        // earlier client disconnects
                        if (client_con[i]->peer == peer)
                        {
                            LConnection *c = client_con[i];
                            lnet::BitStream bs(buffer, len);
                            bs.readUInt8(); // consume packet type
                            c->handlePacket(static_cast<PacketType>(packetType), &bs);
                            if (c->severed)
                                delete c;
                            known = true;
                            break;
                        }
                    }
                    if (!known && packetType == PKT_CONNECT_REQUEST)
                    {
                        lnet::BitStream bs(buffer, len);
                        bs.readUInt8();
                        SV_HandleConnectRequest(peer, &bs);
                    }
                }
            }
        }
    }

    // tics that arrived earlier and whose time has come
    if (netstate == CL_Connected && server_con)
        server_con->Drain();
}

// Client: tell the server which tics it need not send again.  Inputs cannot carry this, as none
// are sent while we have no body in the level.
void LNetInterface::CL_SendTicAck()
{
    if (netstate != CL_Connected || !server_con || !server_con->stream_in.Active())
        return;
    const uint32_t got = server_con->stream_in.Received();
    if (got == acked && nowtime - acked_at < 4) // said again now and then, in case it was lost
        return;
    acked = got;
    acked_at = nowtime;
    // whether we have the game, so that we could take it over
    const bool playing = !server_con->awaiting_game() && InGame();
    uint8_t buf[6] = {PKT_TICACK_C2S,     uint8_t(got),        uint8_t(got >> 8),
                      uint8_t(got >> 16), uint8_t(got >> 24), uint8_t(playing)};
    sendUnreliableTo(server_con, buf, sizeof(buf));
}

void LNetInterface::broadcastPacket(const void *data, size_t size)
{
    // the server's go through the connections, which stamp what belongs between two tics
    if (netstate == SV_Running || netstate == SV_WaitingClients)
        for (size_t k = 0; k < client_con.size(); k++)
            client_con[k]->sendPacket(data, size);
    else if (adapter)
        adapter->broadcast(data, size);
}

void LNetInterface::sendPacketTo(LConnection *conn, const void *data, size_t size)
{
    if (!adapter || !conn)
        return;

    if (conn->peer)
    {
        // Server: send to the peer of this connection only.  (This used to send the packet
        // to every connected peer, which is wrong for per-client data like file transfers.)
        EnetNetworkAdapter::sendToPeer(conn->peer, data, size);
    }
    else
    {
        // Client: the only peer is the server.  (getPeer() only knows server side peers,
        // so client packets were never sent through this path.)
        adapter->sendPacket(data, size);
    }
}

void LNetInterface::sendUnreliableTo(LConnection *conn, const void *data, size_t size)
{
    if (!adapter || !conn)
        return;
    ENetPeer *to = conn->peer ? conn->peer : adapter->serverPeer();
    EnetNetworkAdapter::sendUnreliable(to, data, size);
}

// RPC stubs - simplified packet-based implementations
void LNetInterface::SendChat(int from, int to, const char *msg)
{
    if (isServerSide() || !server_con)
    {
        DeliverChat(from, to, msg);
        return;
    }

    // a client asks the server, which sends it back to everybody it concerns
    uint8_t buf[512];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_CHAT));
    bs.write(int8_t(from));
    bs.write(int8_t(to));
    bs.writeString(netchat::Clean(msg).c_str());
    server_con->sendPacket(buf, (bs.getBitPosition() + 7) / 8);
}

static int TeamOf(int pnum)
{
    GameInfo::player_iter_t i = game.Players.find(pnum);
    return i != game.Players.end() && i->second ? i->second->team : 0;
}

void LNetInterface::DeliverChat(int from, int to, const std::string &msg)
{
    GameInfo::player_iter_t f = game.Players.find(from);
    if (f == game.Players.end() || !f->second)
        return; // 1x hu_stuff.c:359: not a player
    std::string text = netchat::Clean(msg);
    int from_team = f->second->team;
    // a team message names the sender: to == -from (the team is looked up here, 1x did the same)
    int target = to;

    // the local players
    bool shown = false;
    for (int j = 0; j < NUM_LOCALPLAYERS && !shown; j++)
        if (LocalPlayers[j].info &&
            netchat::ShouldShow(from, target, LocalPlayers[j].info->number, from_team,
                                TeamOf(LocalPlayers[j].info->number)))
        {
            std::string line = netchat::Format(f->second->name, target, text);
            if (!chat::Heard(f->second->name, f->second->Color(), target != 0, text))
                CONS_Message("%s", line.c_str());
            if (chat_hook)
                chat_hook(line);
            shown = true;
        }
    if (!shown && game.dedicated && target == 0)
        CONS_Message("%s", netchat::Format(f->second->name, target, text).c_str());

    if (!isServerSide())
        return;

    // the clients: every connection with a player who should see it
    uint8_t buf[512];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_CHAT));
    bs.write(int8_t(from));
    bs.write(int8_t(target));
    bs.writeString(text.c_str());
    size_t len = (bs.getBitPosition() + 7) / 8;
    for (size_t k = 0; k < client_con.size(); k++)
    {
        LConnection *c = client_con[k];
        bool wanted = false;
        for (size_t i = 0; i < c->player.size(); i++)
            if (netchat::ShouldShow(from, target, c->player[i]->number, from_team,
                                    c->player[i]->team))
                wanted = true;
        if (wanted)
            c->sendPacket(buf, len);
    }
}

void LNetInterface::ApplyPause(int by, bool on)
{
    if (game.paused == on)
        return;
    game.Pause(on);
    if (on)
        S.PauseMusic();
    else
        S.ResumeMusic();

    // d_netcmd.c:841: in a netgame everybody is told who did it
    if (game.netgame && !demoplayback)
    {
        GameInfo::player_iter_t i = game.Players.find(by);
        const char *name = (i != game.Players.end() && i->second) ? i->second->name.c_str() : "the server";
        CONS_Message("Game %s by %s\n", on ? "paused" : "unpaused", name);
    }

    if (isServerSide())
    {
        uint8_t buf[16];
        lnet::BitStream bs(buf, sizeof(buf));
        bs.write(U8(PKT_PAUSE));
        bs.write(U8(by));
        bs.writeFlag(on);
        broadcastPacket(buf, (bs.getBitPosition() + 7) / 8);
    }
}

void LNetInterface::Pause(int pnum, bool on)
{
    if (isServerSide() || !server_con)
    {
        ApplyPause(pnum, on);
        return;
    }

    uint8_t buf[16];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_PAUSE));
    bs.write(U8(pnum));
    bs.writeFlag(on);
    server_con->sendPacket(buf, (bs.getBitPosition() + 7) / 8);
}

//========================================================
//   Join flow
//========================================================

// Server: 1x SV_ConnectRequest (d_clisrv.c:4440)
void LNetInterface::SV_HandleConnectRequest(ENetPeer *peer, BitStream *stream)
{
    Address from(ntohl(peer->address.host), peer->address.port);
    LConnection *c = new LConnection();
    c->initServerSide(this, from, peer);

    const char *err = "";
    if (!c->readConnectRequest(stream, &err))
    {
        CONS_Message("Refusing the connection from %s: %s\n", from.toString().c_str(), err);
        uint8_t buf[300];
        lnet::BitStream bs(buf, sizeof(buf));
        bs.write(U8(PKT_CONNECT_REJECT));
        bs.writeString(err);
        EnetNetworkAdapter::sendToPeer(peer, buf, (bs.getBitPosition() + 7) / 8);
        adapter->disconnectPeer(peer); // after the reason has gone out
        delete c;
        return;
    }

    uint8_t buf[4096];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_CONNECT_ACCEPT));
    c->writeConnectAccept(&bs);
    // Netvars and the file list can grow past the stack buffer; send the stream's own bytes.
    EnetNetworkAdapter::sendToPeer(peer, bs.getBuffer(), (bs.getBitPosition() + 7) / 8);

    c->resume_token = NewResumeToken();
    c->onConnectionEstablished(); // adds it to client_con
    adapter->setLoading(peer, true); // until it says it is in the game
    c->stream_ack = tic_stream.Head();
    c->stream_heard = I_GetTics();
    uint8_t start[5] = {PKT_STREAM_S2C, uint8_t(c->stream_ack), uint8_t(c->stream_ack >> 8),
                        uint8_t(c->stream_ack >> 16), uint8_t(c->stream_ack >> 24)};
    c->sendPacket(start, sizeof(start));
    c->SendAllNetVars();
    SV_SendRoster(); // everybody needs to know about the new players
    if (game.state == GameInfo::GS_LEVEL || game.state == GameInfo::GS_WAIT)
        ; // a running game comes to the client as a savegame, it asks for it itself
}

void LNetInterface::SV_SendRoster(LConnection *only)
{
    game.GiveSides(); // everyone learns the same teams
    uint8_t buf[4096];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_ROSTER_S2C));
    uint8_t n = 0;
    for (GameInfo::player_iter_t i = game.Players.begin(); i != game.Players.end(); i++)
        if (i->second && i->second->playerstate != PST_REMOVE)
            n++;
    bs.write(n);
    for (GameInfo::player_iter_t i = game.Players.begin(); i != game.Players.end(); i++)
    {
        if (!i->second || i->second->playerstate == PST_REMOVE)
            continue;
        bs.write(uint8_t(i->second->number));
        bs.writeString(i->second->name.c_str());
        bs.write(uint8_t(i->second->bot ? ROSTER_BOT : 0));
        i->second->options.Write(&bs);
    }
    size_t len = (bs.getBitPosition() + 7) / 8;
    const uint8_t *raw = bs.getBuffer();
    if (only)
        only->sendPacket(raw, len);
    else
        for (size_t k = 0; k < client_con.size(); k++)
            client_con[k]->sendPacket(raw, len);
    if (!only)
        SV_SendSuccessor(); // who is here has changed
}

void LNetInterface::SV_SendGameStart()
{
    if (client_con.empty())
        return;
    uint8_t buf[64];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_GAME_START_S2C));
    bs.write(uint8_t(game.skill));
    bs.write(int32_t(game.initial_map ? game.initial_map->mapnumber : 0));
    bs.write(int32_t(game.initial_ep));
    size_t len = (bs.getBitPosition() + 7) / 8;
    for (size_t k = 0; k < client_con.size(); k++)
        client_con[k]->sendPacket(buf, len);
    SV_SendRoster();
}

void LNetInterface::CL_HandleGameStart(BitStream *stream)
{
    if (stream->getRemainingBits() < 8 * 9)
        return;
    uint8_t skill = stream->readUInt8();
    int32_t mapnumber, ep;
    stream->read(&mapnumber);
    stream->read(&ep);

    game.skill = skill_t(skill);
    game.initial_map = game.FindMapInfo(mapnumber);
    game.initial_ep = ep;
    game.currentcluster = game.initial_map ? game.FindCluster(game.initial_map->cluster) : NULL;
    CONS_Message("The server starts a game (skill %d, map %d)\n", skill, mapnumber);

    last_server_tic = 0;
    for (GameInfo::player_iter_t i = game.Players.begin(); i != game.Players.end(); i++)
        if (i->second)
            i->second->Reset(true, true);
    game.ClearTeamScores();
    for (int j = 0; j < NUM_LOCALPLAYERS; j++)
        LocalPlayers[j].view_valid = false;
    game.SV_ResetScripting();
    M_ClearRandom(); // 1x g_game.c:3181: every new game starts the RNG at index 0
    headless::OnGameStart();

    NetWait_EndJoiner();
    if (on_game_start)
        on_game_start();
    else
        game.CL_StartGame();
}

void LNetInterface::CL_HandleRoster(BitStream *stream)
{
    if (stream->getRemainingBits() < 8)
        return;
    uint8_t n = stream->readUInt8();
    struct RosterEntry
    {
        int number;
        std::string name;
        uint8_t flags;
        PlayerOptions options;
    };
    std::vector<RosterEntry> entries;
    entries.reserve(n);
    for (unsigned i = 0; i < n; i++)
    {
        if (stream->getRemainingBits() < 8)
            return; // a short roster must not mark everyone else as gone
        int number = stream->readUInt8();
        char name[64];
        if (!stream->readString(name, sizeof(name)))
            return;
        if (stream->getRemainingBits() < 8)
            return;
        RosterEntry e;
        e.number = number;
        e.name = name;
        e.flags = stream->readUInt8();
        if (!e.options.Read(stream))
            return;
        entries.push_back(e);
    }
    std::set<int> listed;
    for (size_t i = 0; i < entries.size(); i++)
    {
        int number = entries[i].number;
        const char *name = entries[i].name.c_str();
        uint8_t flags = entries[i].flags;
        const PlayerOptions &options = entries[i].options;
        listed.insert(number);

        bool mine = false;
        for (int j = 0; j < NUM_LOCALPLAYERS; j++)
            if (LocalPlayers[j].pnumber == number)
                mine = true;

        GameInfo::player_iter_t it = game.Players.find(number);
        if (it != game.Players.end())
        {
            // ours too: every machine has to use what the server uses
            it->second->options = options;
            it->second->ApplyLook();
            if (!mine)
            {
                it->second->name = name;
                it->second->bot = (flags & ROSTER_BOT) != 0;
            }
        }
        else if (!mine) // our own players are made by CL_StartGame
        {
            PlayerInfo *p = new PlayerInfo();
            p->number = number;
            p->name = name;
            // A bot is only a player here: the server runs its AI and sends what it does.
            p->bot = (flags & ROSTER_BOT) != 0;
            p->options = options;
            if (!game.AddPlayer(p))
                delete p;
        }
    }

    // players who left
    for (GameInfo::player_iter_t it = game.Players.begin(); it != game.Players.end(); it++)
    {
        bool mine = false;
        for (int j = 0; j < NUM_LOCALPLAYERS; j++)
            if (LocalPlayers[j].pnumber == it->first)
                mine = true;
        if (!mine && !listed.count(it->first) && it->second && it->second->playerstate != PST_REMOVE)
        {
            const unsigned at = it->second->mp ? unsigned(it->second->mp->maptic) : 0;
            CONS_Debug(dbg::CAT_GAME, "The host says player %d has left, at tic %u.\n", it->first, at);
            it->second->playerstate = PST_REMOVE;
        }
    }
    game.GiveSides();
}

void LNetInterface::SendNetVar(U16 netid, const char *str)
{
    uint8_t buf[512];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_NETVAR_S2C));
    bs.write(netid);
    bs.writeString(str);

    if (game.server)
        broadcastPacket(buf, (bs.getBitPosition() + 7) / 8);
}

void LNetInterface::SendPlayerOptions(int pnum, class LocalPlayerInfo &p)
{
    if (!server_con)
        return;
    uint8_t buf[512];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_OPTIONS_C2S));
    bs.write(U8(pnum));
    p.Write(&bs);
    server_con->sendPacket(buf, (bs.getBitPosition() + 7) / 8);
}

// Server: d_netcmd.c Got_NetXCmd_NameAndColor. The caller has already decoded `o`.
void LNetInterface::SV_GotOptions(LConnection *c, int pnum, const PlayerOptions &o)
{
    PlayerInfo *p = nullptr;
    for (size_t i = 0; i < c->player.size(); i++)
        if (c->player[i]->number == pnum)
            p = c->player[i];
    if (!p)
        return; // not the client's player: ignore

    // Basic sanity: reject empty or overly long names
    if (o.name.empty() || o.name.size() > 32)
        return;
    std::string oldname = p->name;
    p->SetOptions(o);
    p->name = o.name;
    p->ApplyLook();
    if (oldname != p->name)
        CONS_Message("%s renamed to %s\n", oldname.c_str(), p->name.c_str());
    SV_SendRoster(); // everybody learns the new name
}

void LNetInterface::RequestSuicide(int pnum)
{
    if (isServerSide() || !server_con)
    {
        GameInfo::player_iter_t i = game.Players.find(pnum);
        if (i != game.Players.end() && i->second)
            SV_DoSuicide(i->second);
        return;
    }
    uint8_t buf[8];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_SUICIDE_C2S));
    bs.write(U8(pnum));
    server_con->sendPacket(buf, (bs.getBitPosition() + 7) / 8);
}

void LNetInterface::SV_GotSuicide(LConnection *c, int pnum)
{
    for (size_t i = 0; i < c->player.size(); i++)
        if (c->player[i]->number == pnum)
        {
            if (on_suicide)
                on_suicide(c->player[i]);
            else
                SV_DoSuicide(c->player[i]);
            return;
        }
}

void LNetInterface::SV_DoMapChange(int mapnumber, int entrypoint)
{
    uint8_t buf[64];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_MAPCHANGE_S2C));
    bs.write(int32_t(mapnumber));
    bs.write(int32_t(entrypoint));
    bs.write(uint8_t(game.skill)); // "map -skill"
    for (size_t k = 0; k < client_con.size(); k++)
        client_con[k]->sendPacket(buf, (bs.getBitPosition() + 7) / 8);
    ApplyMapChange(mapnumber, entrypoint);
}

void LNetInterface::SV_Notice(const std::string &text, const LConnection *except)
{
    chat::Notice(text);
    uint8_t buf[512];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_NOTICE_S2C));
    bs.writeString(text.c_str());
    for (size_t k = 0; k < client_con.size(); k++)
        if (client_con[k] != except)
            client_con[k]->sendPacket(buf, (bs.getBitPosition() + 7) / 8);
}

void LNetInterface::SV_DoSuicide(PlayerInfo *p)
{
    // Whatever changes the game reaches the clients in order with the tics (docs/NETPLAY.md)
    uint8_t buf[2] = {PKT_SUICIDE_S2C, uint8_t(p->number)};
    for (size_t k = 0; k < client_con.size(); k++)
        client_con[k]->sendPacket(buf, sizeof(buf));
    SV_Suicide(p);
}

void LNetInterface::SV_DoOrder(const ServerOrder &o)
{
    uint8_t buf[12];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_ORDER_S2C));
    bs.write(U8(o.op));
    bs.write(U8(o.player));
    bs.write(uint32_t(o.script));
    for (int i = 0; i < 5; i++)
        bs.write(U8(o.args[i]));
    for (size_t k = 0; k < client_con.size(); k++)
        client_con[k]->sendPacket(buf, (bs.getBitPosition() + 7) / 8);
    SV_RunOrder(o);
}

// Server: the client picks whose eyes it looks through.  -1 means the next player.  This only
// records the choice: the client's own view is local, as in 1x (displayplayer).
void LNetInterface::SV_GotPOVChange(LConnection *c, int pnum)
{
    if (c->player.empty())
        return;
    PlayerInfo *me = c->player[0];
    PlayerInfo *target = nullptr;
    if (pnum >= 0)
    {
        GameInfo::player_iter_t i = game.Players.find(pnum);
        if (i != game.Players.end())
            target = i->second;
    }
    else
    {
        // the next one with a pawn after the current point of view
        GameInfo::player_iter_t i = game.Players.begin();
        for (; i != game.Players.end(); i++)
            if (i->second && i->second->pov == me->pov && i->second != me)
                break;
        for (int k = 0; k < (int)game.Players.size() && !target; k++)
        {
            if (i == game.Players.end())
                i = game.Players.begin();
            else
                ++i;
            if (i == game.Players.end())
                i = game.Players.begin();
            if (i->second && i->second->pawn)
                target = i->second;
        }
    }
    if (!target || !target->pawn)
        return;
    // Ownership: requester may only view themselves unless spying is allowed
    bool owns_target = false;
    for (size_t i = 0; i < c->player.size(); i++)
        if (c->player[i] == target)
            owns_target = true;
    if (!owns_target && cv_hiddenplayers.value)
        return; // spying disabled
    if (target != me && !owns_target && cv_hiddenplayers.value)
        return;
    me->pov = target->pawn;
}

// A player is removed by the server.  If it came over a connection, that client is told.
void LNetInterface::Kick(class PlayerInfo *p, const char *reason)
{
    LConnection *c = p ? p->connection : nullptr;
    if (!c)
        return;

    bool known = false;
    for (size_t i = 0; i < client_con.size(); i++)
        if (client_con[i] == c)
            known = true;
    if (!known)
    {
        p->connection = nullptr; // the connection is gone already
        return;
    }

    c->rpcKick_s2c(p->number, reason);
    SV_Notice(p->name + " has been kicked (" + reason + ")", c); // as 1x words it
    for (size_t i = 0; i < c->player.size(); i++)
        if (c->player[i] == p)
        {
            c->player.erase(c->player.begin() + i);
            break;
        }
    p->connection = nullptr;

    if (c->player.empty()) // nothing left to play: let the client go
    {
        adapter->flush();
        adapter->disconnectPeer(c->peer);
    }
}

// Client: 1x Got_KickCmd.  A kick names one player; the connection ends with its last one.
void LNetInterface::CL_GotKick(int pnum, const char *reason)
{
    plan = MigrationPlan(); // being removed is not losing the host
    last_kick_reason = reason;
    CONS_Message("You have been kicked: %s\n", reason);
    int left = 0;
    for (int j = 0; j < NUM_LOCALPLAYERS; j++)
    {
        if (!LocalPlayers[j].info)
            continue;
        if (LocalPlayers[j].info->number == pnum)
            LocalPlayers[j].info->playerstate = PST_REMOVE;
        else if (LocalPlayers[j].info->playerstate != PST_REMOVE)
            left++;
    }
    if (left == 0 && server_con)
        server_con->onConnectionTerminated(ReasonSelfDisconnect, reason);
}

void LNetInterface::OnReceiveTiccmd(LConnection *conn, S32 pnum, const ticcmd_t *cmd, uint16_t seq,
                                    uint32_t seen_tic)
{
    // Store ticcmd in the correct player's pending slot
    if (conn && !conn->isConnectionToServer())
    {
        // Find the player with matching number in this connection
        for (size_t i = 0; i < conn->player.size(); i++)
        {
            PlayerInfo *p = conn->player[i];
            if (p && p->number == pnum)
            {
                // inputs come repeated (and the numbers wrap): take only what is new
                if (seq != 0 && p->last_seq != 0 && int16_t(seq - p->last_seq) <= 0)
                    return;
                p->last_seq = seq;

                // Store ticcmd for this player - server will apply it during Ticker
                ticcmd_t in = *cmd;
                // made while the player still saw the level: shooting, not a vote to skip
                if ((game.state == GameInfo::GS_INTERMISSION ||
                     game.state == GameInfo::GS_FINALE) &&
                    seen_tic < game.skip_since)
                    in.buttons &= ~(ticcmd_t::BT_ATTACK | ticcmd_t::BT_USE);
                p->pendingCmds.Add(in);
                return;
            }
        }
    }
}

// ENet splits a packet larger than the link takes; past this the backlog goes in the next one
static const size_t TIC_PACKET_MAX = 8192;
static const size_t TIC_PACKET_QUIET = 1200; // for one who is not answering

void LNetInterface::SV_SendTic()
{
    std::vector<netticcmd::PlayerCmd> cmds;
    for (GameInfo::player_iter_t i = game.Players.begin(); i != game.Players.end(); i++)
    {
        PlayerInfo *p = i->second;
        if (!p)
            continue;
        p->pendingCmds.Take(p->cmd); // if nothing new arrived the last one stays
        netticcmd::PlayerCmd c;
        c.pnum = p->number;
        c.cmd = p->cmd;
        cmds.push_back(c);
    }

    if (client_con.empty())
        return;

    // joiners who asked between two levels get the game as it is before this tic
    for (size_t k = 0; k < client_con.size(); k++)
        if (client_con[k]->savegame_wanted && game.CanSnapshot())
            client_con[k]->SendSavegameToClient();

    // Players removed since the last tic (kicked, dropped) have to be gone on the clients too
    // before they run this one.
    for (GameInfo::player_iter_t i = game.Players.begin(); i != game.Players.end(); i++)
        if (i->second && i->second->playerstate == PST_REMOVE)
        {
            SV_SendRoster();
            break;
        }

    uint8_t buf[2048]; // the server's 32 players and as many bots are under 800 bytes
    size_t len = netticcmd::EncodeTic(PKT_TIC_S2C, uint32_t(game.tic), cmds, buf, sizeof(buf));
    if (!len)
        return;
    tic_stream.Push(ticstream::Bytes(buf + 1, buf + len));

    // each client gets every tic it has not acknowledged, so a lost packet costs nothing
    ticstream::Bytes body;
    for (size_t k = 0; k < client_con.size(); k++)
    {
        LConnection *c = client_con[k];
        if (tic_stream.Gone(c->stream_ack))
        {
            CONS_Message("Player %d is too far behind.\n",
                        c->player.empty() ? -1 : c->player[0]->number);
            adapter->disconnectPeer(c->peer);
            c->stream_ack = tic_stream.Head(); // once
        }
        else
        {
            // One who has stopped answering is most likely loading, and reads nothing: repeats at
            // the full rate would fill its socket buffer within seconds, and everything sent after
            // that is lost, the word on who hosts next included.  Once a second will do, in one
            // datagram.
            const unsigned now = I_GetTics();
            const bool quiet = now - c->stream_heard > TICRATE;
            if (quiet && now - c->stream_sent < TICRATE)
                continue;
            if (!tic_stream.Packet(c->stream_ack, c->stream_events,
                                   quiet ? TIC_PACKET_QUIET : TIC_PACKET_MAX, body))
                continue;
            c->stream_sent = now;
            body.insert(body.begin(), uint8_t(PKT_TIC_S2C));
            sendUnreliableTo(c, body.data(), body.size());
        }
    }
}

void LNetInterface::CL_HandleTic(BitStream *stream)
{
    uint32_t tic;
    std::vector<netticcmd::PlayerCmd> cmds;
    if (!netticcmd::DecodeTic(*stream, tic, cmds))
        return;
    if (game.state != GameInfo::GS_LEVEL && game.state != GameInfo::GS_INTERMISSION &&
        game.state != GameInfo::GS_FINALE)
        return;
    // Looking for a new host, we still have the old world: the new one's tics are not for it.
    // Its savegame replaces the world and says where the stream starts.
    if (resume_token)
        return;

    for (const netticcmd::PlayerCmd &c : cmds)
    {
        GameInfo::player_iter_t i = game.Players.find(c.pnum);
        if (i != game.Players.end() && i->second)
            i->second->cmd = c.cmd;
    }

    game.tic = tic - 1; // Ticker() counts it
    game.Ticker();
    last_server_tic = tic;
    // taken now, as the server takes its own: a message that arrives before the next input is
    // sent (a suicide, a kick) has already changed the world
    last_checksum = NetRepair_Checksum();

    // something other than our own input turned a pawn (a teleport, death): follow it
    for (int j = 0; j < NUM_LOCALPLAYERS; j++)
    {
        LocalPlayerInfo &lp = LocalPlayers[j];
        PlayerInfo *p = lp.info;
        if (p && p->pawn && short(p->pawn->yaw >> 16) != p->cmd.yaw)
            lp.view_valid = false;
    }
}

bool FileCache::NetInfo(unsigned i, std::string &path, int *size, unsigned char *md5)
{
    if (i >= vfiles.size())
        return false;
    path = vfiles[i]->filename;
    return vfiles[i]->GetNetworkInfo(size, md5);
}

void FileCache::WriteNetInfo(BitStream &s)
{
    std::vector<netfile::FileListEntry> files;
    for (unsigned i = 0; i < vfiles.size(); i++)
    {
        netfile::FileListEntry e;
        int size = 0;
        e.downloadable = vfiles[i]->GetNetworkInfo(&size, e.md5);
        e.name = FIL_StripPath(vfiles[i]->filename.c_str());
        e.size = size;
        files.push_back(e);
    }
    netfile::WriteFileList(s, files);
}

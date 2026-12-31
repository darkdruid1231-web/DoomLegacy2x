// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: n_connection.cpp 500 2007-11-09 00:37:13Z smite-meister $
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

#include "command.h"
#include "cvars.h"
#include "doomdef.h"

#include "n_connection.h"
#include "chat.h"

#include "netticcmd.h"
#include "n_interface.h"
#include "n_netfil.h"
#include "n_netrepair.h"
#include "n_netwait.h"
#include "netserver.h"
#include "netfile.h"

#include "g_game.h"
#include "i_system.h"
#include "interp.h"
#include "m_argv.h"
#include "g_pawn.h"
#include "g_player.h"
#include "g_type.h"
#include "m_menu.h"

#include "w_wad.h"

// Per-connection rate limit (tics). Returns true if the action is allowed.
static bool RateAllow(int &last_tic, int min_interval)
{
    int now = (int)game.tic;
    if (now - last_tic < min_interval)
        return false;
    last_tic = now;
    return true;
}

#ifndef min
#define min(x, y) (((x) < (y)) ? (x) : (y))
#endif

extern unsigned num_bots;

list<class LocalPlayerInfo *> LConnection::joining_players;

LConnection::LConnection()
    : netInterface(nullptr)
    , connectionState(StateNotConnected)
    , isServer(false)
    , initiator(false)
    , peerIndex(-1)
{
}

LConnection::~LConnection()
{
    // the players outlive their connection: they must not point to it
    for (size_t i = 0; i < player.size(); i++)
        if (player[i] && player[i]->connection == this)
            player[i]->connection = nullptr;
}

const char *LConnection::getNetAddressString() const
{
    static char buf[64];
    // Simple implementation - would need proper ENet address conversion
    sprintf(buf, "%08x:%d", remoteAddress.hash(), 0);
    return buf;
}

Address LConnection::getNetAddress() const
{
    return remoteAddress;
}

void LConnection::sendPacket(const void *data, size_t size)
{
    last_sent_size = size;
    if (!netInterface || !netInterface->adapter || !size)
        return;

    // What changes the game reaches a client between the same two tics as on the server: it
    // carries the number of the last tic sent (the tics themselves travel unreliably), and the
    // tics that follow wait for it (ticstream.h).
    if (peer)
        switch (static_cast<const uint8_t *>(data)[0])
        {
            case PKT_ROSTER_S2C:
            case PKT_NETVAR_S2C:
            case PKT_PAUSE:
            case PKT_SUICIDE_S2C:
            case PKT_ORDER_S2C:
            case PKT_MAPCHANGE_S2C:
            case PKT_KICK_S2C:
            case PKT_GAME_START_S2C:
            case PKT_REPAIR:
            {
                std::vector<uint8_t> out(1, uint8_t(PKT_AFTER_S2C));
                const uint32_t after = netInterface->tic_stream.Head();
                stream_events.Add(after);
                for (int i = 0; i < 4; i++)
                    out.push_back(uint8_t(after >> (8 * i)));
                out.insert(out.end(), static_cast<const uint8_t *>(data),
                           static_cast<const uint8_t *>(data) + size);
                netInterface->sendPacketTo(this, out.data(), out.size());
                return;
            }
            // these say themselves where in the stream they belong
            case PKT_STREAM_S2C:
            case PKT_SNAPSHOT_S2C:
                stream_events.Add(netInterface->tic_stream.Head());
                break;
            default:
                break;
        }
    netInterface->sendPacketTo(this, data, size);
}

/// Client: run the server's tics on an even beat (playout.h), not as they happen to arrive.
consvar_t cv_smoothnet = {"smoothnet", "On", CV_SAVE, CV_OnOff};

void LConnection::Drain(bool at_once)
{
    LNetInterface *net = netInterface;
    ticstream::Item item;
    // what is applied may end the connection (a kick), which deletes it
    while (net && net->server_con == this)
    {
        const bool on_the_beat = cv_smoothnet.value && !at_once;
        const double due = playout.Due(stream_in.Applied() + 1), now = I_GetTime();
        if (!stream_in.Next(item, !on_the_beat || due <= now))
            return;
        lnet::BitStream bs(item.data.data(), item.data.size());
        if (item.is_tic)
        {
            playout.Ran();
            net->CL_HandleTic(&bs);
            if (on_the_beat)
                Interp_TicWasDue(now - due);
        }
        else
            handlePacket(PacketType(item.type), &bs);
    }
}

std::string NetVersionString()
{
    return std::string(LEGACY_VERSIONSTRING) + " net" NET_PROTOCOL;
}

// client
void LConnection::writeConnectRequest(lnet::BitStream *stream)
{
    stream->write(LEGACY_VERSION);
    stream->writeString(NetVersionString().c_str());

    joining_players.clear();

    // send local player data
    unsigned n = 1 + cv_splitscreen.value; // number of local human players
    stream->write(n + num_bots);

    LocalPlayerInfo *p;
    // first humans
    for (unsigned i = 0; i < n; i++)
    {
        p = &LocalPlayers[i];
        p->Write(stream);
        joining_players.push_back(p);
    }

    // then bots
    for (unsigned i = 0; i < num_bots; i++)
    {
        p = &LocalPlayers[NUM_LOCALHUMANS + i];
        p->Write(stream);
        joining_players.push_back(p);
    }

    // 1x CL_Send_Join: what this client allows
    const uint32_t token = netInterface ? netInterface->resume_token : 0; // tests write one unattached
    uint8_t flags = cv_download_savegame.value || token ? JOINFLAG_DOWNLOAD_SAVEGAME : 0;
    stream->write(flags);
    stream->write(uint16_t(netInterface ? netInterface->game_port : 0)); // where we would host
    stream->write(uint32_t(token));
}

/// A saved remote player with no connection is waiting for that client to come back.
/// The address hash includes the UDP port, which is new on every connect, so the name is what
/// matches. Local players and bots are not slots a remote client may take.
static bool SlotWaitingForRejoin(const PlayerInfo *p)
{
    if (!p || p->connection || p->bot || p->playerstate == PST_REMOVE)
        return false;
    for (int i = 0; i < NUM_LOCALPLAYERS; i++)
        if (LocalPlayers[i].info == p)
            return false;
    return true;
}

// server
bool LConnection::readConnectRequest(lnet::BitStream *stream, const char **errorString)
{
    static char temp[256];
    *errorString = temp;

    // Decode the whole request before creating anyone. A short packet used to add the players
    // whose options happened to parse and leave the rest as zeros.
    if (stream->getRemainingBits() < 32)
    {
        snprintf(temp, sizeof(temp), "truncated join");
        return false;
    }
    int version;
    stream->read(&version);
    if (!stream->readString(temp, sizeof(temp)))
    {
        snprintf(temp, sizeof(temp), "truncated join");
        return false;
    }

    if (version != LEGACY_VERSION || NetVersionString() != temp)
    {
        sprintf(temp,
                "Both ends need the same build to play a net game! (Server version %d.%d%s)",
                LEGACY_VERSION / 100,
                LEGACY_VERSION % 100,
                LEGACY_VERSIONSTRING);
        return false;
    }

    if (stream->getRemainingBits() < 32)
    {
        snprintf(temp, sizeof(temp), "truncated join");
        return false;
    }
    unsigned n;
    stream->read(&n);
    if (n == 0 || n > 32)
    {
        snprintf(temp, sizeof(temp), "Bad player count in the join request");
        return false;
    }

    std::vector<PlayerOptions> opts(n);
    for (unsigned i = 0; i < n; i++)
    {
        if (!opts[i].Read(stream))
        {
            snprintf(temp, sizeof(temp), "truncated join");
            return false;
        }
    }
    if (stream->getRemainingBits() < 8)
    {
        snprintf(temp, sizeof(temp), "truncated join");
        return false;
    }
    uint8_t flags = 0;
    stream->read(&flags);
    if (stream->getRemainingBits() < 48)
    {
        snprintf(temp, sizeof(temp), "truncated join");
        return false;
    }
    listen_port = stream->readUInt16();
    const uint32_t token = stream->readUInt32();

    // Players already in the save, waiting with no connection, keep their numbers.
    std::vector<PlayerInfo *> waiting;
    for (GameInfo::player_iter_t it = game.Players.begin(); it != game.Players.end(); ++it)
        if (SlotWaitingForRejoin(it->second))
            waiting.push_back(it->second);
    std::vector<PlayerInfo *> slot(n, nullptr);
    std::vector<bool> taken(waiting.size(), false);
    int fresh = 0;

    // back after a host migration: the key says which players are theirs
    std::vector<int> theirs;
    if (token)
    {
        std::map<uint32_t, std::vector<int>>::iterator e = netInterface->expected.find(token);
        if (e != netInterface->expected.end())
            theirs = e->second;
    }

    for (unsigned i = 0; i < n; i++)
    {
        if (i < theirs.size())
        {
            GameInfo::player_iter_t it = game.Players.find(theirs[i]);
            if (it != game.Players.end() && SlotWaitingForRejoin(it->second))
            {
                slot[i] = it->second;
                it->second->last_seq = 0; // their input numbers go on from the old host's
                continue;
            }
        }
        if (opts[i].name.empty())
        {
            fresh++;
            continue;
        }
        bool found = false;
        for (size_t j = 0; j < waiting.size(); j++)
        {
            if (!taken[j] && waiting[j]->name == opts[i].name)
            {
                slot[i] = waiting[j];
                taken[j] = true;
                found = true;
                break;
            }
        }
        if (!found)
            fresh++;
    }

    // d_clisrv.c:4454-4470: closed, or no room for the new ones: the whole request is refused.
    // A pure rejoin adds nobody, so a full server still takes its own players back.
    if (fresh > 0)
    {
        std::string refusal;
        if (!netserver::CheckJoin(cv_allownewplayers.value != 0, false, NetWait_Players(),
                                  fresh, cv_maxplayers.value, refusal))
        {
            snprintf(temp, sizeof(temp), "%s", refusal.c_str());
            return false;
        }
    }

    // The joining players take their slots at once, also while the server waits for players:
    // the accept packet tells the client its player numbers (d_clisrv.c:4470 SV_AddNode).
    for (unsigned i = 0; i < n; i++)
    {
        PlayerInfo *p = slot[i];
        if (p)
        {
            p->SetOptions(opts[i]);
            p->name = opts[i].name;
            p->connection = this;
            p->client_hash = remoteAddress.hash();
            player.push_back(p);
            CONS_Message("Player %d rejoined (%s)\n", p->number, p->name.c_str());
            continue;
        }
        p = new PlayerInfo();
        p->options = opts[i];
        p->connection = this;
        p->client_hash = remoteAddress.hash();
        p->name = p->options.name;
        player.push_back(p);
        if (!game.AddPlayer(p))
            I_Error("shouldn't happen! rotten!\n");
    }

    join_flags = flags;
    if (!theirs.empty())
        netInterface->expected.erase(token);
    return true;
}

// server
void LConnection::writeConnectAccept(lnet::BitStream *stream)
{
    unsigned n = player.size();
    stream->write(n);

    for (unsigned i = 0; i < n; i++)
        stream->write(player[i]->number);

    serverinfo_t::Write(*stream);
    game.gtype->WriteServerInfo(*stream);

    // 1x d_clisrv.c:4475: a level is running -> savegame download, or wait for the next game
    join_command = netfile::ChooseJoinCommand(game.state == GameInfo::GS_LEVEL ||
                                                   game.state == GameInfo::GS_INTERMISSION ||
                                                   game.state == GameInfo::GS_FINALE,
                                              (join_flags & JOINFLAG_DOWNLOAD_SAVEGAME) != 0,
                                              cv_sv_download_savegame.value != 0);
    stream->write(join_command);
}

// client
bool LConnection::readConnectAccept(lnet::BitStream *stream, const char **errorString)
{
    (void)errorString;
    if (stream->getRemainingBits() < 32)
        return false;
    unsigned n;
    stream->read(&n);
    if (n == 0 || n > joining_players.size())
        return false;
    if (stream->getRemainingBits() < n * 32)
        return false;

    CONS_Printf("Server accepts %d players.\n", n);
    joining_players.resize(n);

    list<class LocalPlayerInfo *>::iterator t = joining_players.begin();
    for (; t != joining_players.end(); t++)
        stream->read(&(*t)->pnumber);

    // read server properties
    serverinfo_t s(remoteAddress);
    if (!s.Read(*stream))
        return false;

    // TODO check if we have the correct gametype DLL!
    if (!game.gtype || !game.gtype->ReadServerInfo(*stream))
        return false;

    if (stream->getRemainingBits() < 8)
        return false;
    stream->read(&join_command);
    if (join_command == netfile::JOIN_WAIT_GAME_START)
        CONS_Message("The server is in a level and will not send it: joining without it.\n");

    return true;
}

void LConnection::onConnectTerminated(int reason, const char *reasonStr)
{
    CONS_Message("Connect terminated (%d), %s\n", reason, reasonStr);
    // a player back at the title screen has to be told why (the console is not showing)
    if (isConnectionToServer() && !game.dedicated)
        M_StartMessage(reason == ReasonConnectionRejected
                           ? va("The server refused the connection:\n%.60s\n", reasonStr)
                           : "No answer from the server\n");
    ConnectionTerminated(false);
}

void LConnection::onConnectionEstablished()
{
    if (isInitiator())
    {
        // client side
        netInterface->server_con = this;
        netInterface->netstate = LNetInterface::CL_Connected;
        CONS_Printf("Connected to server at %s.\n", getNetAddressString());

        rpcTest(7467);

        // get the files the server uses, download what is missing (1x CLM_download_files)
        std::string err;
        switch (NetFile_ClientCheck(this, err))
        {
            case NETFILE_WAIT:
                return; // continues when the last file has arrived
            case NETFILE_FAILED:
                CONS_Printf("%s", err.c_str());
                netInterface->CL_Reset();
                return;
            default:
                break;
        }
        clientFilesReady();
    }
    else
    {
        // server side - this is a new client connection
        // (peer was set when the connection was created from the connect request)
        netInterface->client_con.push_back(this);

        int k = player.size();
        for (int i = 0; i < k; i++)
        {
            // the others are told; the newcomer is not
            netInterface->SV_Notice(va("%s entered the game (player %d)", player[i]->name.c_str(),
                                       player[i]->number),
                                    this);
        }
    }
}

// server: a client wants the savegame (1x SV_Send_SaveGame, d_clisrv.c:2350)
void LConnection::SendSavegameToClient()
{
    savegame_wanted = false;
    if (!cv_sv_download_savegame.value)
    {
        CONS_Printf("Send savegame not allowed\n");
        return;
    }
    if (!game.CanSnapshot())
    {
        savegame_wanted = true; // between two levels: SV_SendTic sends it once the next one runs
        CONS_Message("The savegame follows when the next level has started.\n");
        return;
    }
    std::vector<uint8_t> data;
    bool made = game.SV_MakeSavegame(data);
    if (made)
    {
        // the savegame holds everything up to this tic: what follows is news to the client
        const uint32_t head = netInterface->tic_stream.Head();
        stream_ack = head;
        uint8_t marker[5] = {PKT_SNAPSHOT_S2C, uint8_t(head), uint8_t(head >> 8),
                             uint8_t(head >> 16), uint8_t(head >> 24)};
        sendPacket(marker, sizeof(marker));
    }
    if (!made || !NetFile_ServerSendSavegame(this, data))
    {
        CONS_Printf("Send_savegame: cannot make a savegame small enough\n");
        return;
    }
    CONS_Printf("Send savegame (%u bytes)\n", (unsigned)data.size());
}

/// Is this player one of the players of this (server side) connection?
bool LConnection::OwnsPlayer(int pnum) const
{
    for (size_t i = 0; i < player.size(); i++)
        if (player[i]->number == pnum)
            return true;
    return false;
}

void LConnection::SendAllNetVars()
{
    for (consvar_t *cv = consvar_t::cvar_list; cv; cv = cv->next)
        if (cv->flags & CV_NETVAR)
            rpcSendNetVar_s2c(cv->netid, cv->str);
}

void LConnection::resetClient()
{
    awaiting_savegame = false;
    repairing = false;
    netInterface->CL_Reset();
}

void LConnection::clientFilesReady()
{
    std::string err;
    if (!NetFile_ClientLoad(err))
    {
        CONS_Printf("%s", err.c_str());
        netInterface->CL_Reset();
        return;
    }

    if (join_command == netfile::JOIN_DOWNLOAD_SAVEGAME && cv_download_savegame.value)
    {
        // 1x CLM_download_savegame.  The request goes out only now so that the server's
        // snapshot is not made while we are still busy with files.
        NetFile_ClientBeginSavegame();
        awaiting_savegame = true;
        uint8_t req = PKT_SAVEGAME_REQUEST_C2S;
        sendPacket(&req, 1);
        CONS_Message("Downloading savegame from the server...\n");
        return;
    }

    clientStartGame();
}

void LConnection::clientStartGame()
{
    // tests: -joinstall S stands for a machine that takes S seconds to load
    if (M_CheckParm("-joinstall") && M_IsNextParm())
        I_Sleep(1000 * atoi(M_GetNextParm()));

    // Joined, with whatever files the server needs.  The level starts when the server says so
    // (PKT_GAME_START_S2C), or has come with the savegame.
    if (netInterface->on_joined)
    {
        netInterface->on_joined();
        return;
    }
    game.CL_SpawnClient();
    if (!game.currentcluster)
    {
        NetWait_BeginJoiner(); // visible "Wait Game Start" until PKT_GAME_START_S2C
        game.SetState(GameInfo::GS_WAIT);
    }
}

void LConnection::onConnectionTerminated(int reason, const char *error)
{
    CONS_Printf("%s - connection to %s: %s\n",
                getNetAddressString(),
                isConnectionToServer() ? "server" : "client",
                error);
    ConnectionTerminated(true);
}

void LConnection::ConnectionTerminated(bool established)
{
    if (severed)
        return;
    NetFile_ServerAbort(this);
    NetRepair_ServerForget(this);
    if (isConnectionToServer())
    {
        // the one who is to take over needs the game; the others get it from him
        const bool go_on = established && netInterface->CL_HostLost(awaiting_savegame);
        NetFile_ClientAbort();
        NetFile_ClientCancelSavegame(); // 1x CL_Cancel_download_savegame
        awaiting_savegame = false;
        stream_in.Stop();
        netInterface->CL_Reset();
        if (established && !go_on && !game.dedicated)
            M_StartMessage("The connection to the server was lost\n");
        // d_clisrv.c Net_Packet_Handler: server shutdown or timeout sends the client back to the
        // title.  Queued as a command: this connection is deleted by CL_Reset above.
        // the game goes on under another host if this one gave us the means
        COM.AppendText(go_on ? "migrate\n" : "exitgame\n"); // exitgame also when refused
    }
    else
    {
        if (established)
        {
            int n = player.size();
            for (int i = 0; i < n; i++)
            {
                player[i]->playerstate = PST_REMOVE;
                player[i]->connection = nullptr; // this connection is about to go
            }
            netInterface->SV_RemoveConnection(this);
            for (int i = 0; i < n; i++)
                netInterface->SV_Notice(player[i]->name + " left the game");
            netInterface->SV_SendRoster(); // the others learn who left
        }
        else
        {
            CONS_Printf("Unsuccesful connect attempt\n");
        }
        severed = true; // the caller deletes this; it is no longer in client_con
    }
}

//========================================================
//            Remote Procedure Calls (Packet-based)
//
// Functions that are called at one end of the
// connection and executed at the other.
//========================================================

void LConnection::rpcTest(U8 num)
{
    uint8_t buf[16];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_TEST));
    bs.write(num);
    sendPacket(buf, (bs.getBitPosition() + 7) / 8); // getNumBytes() is the whole buffer
}

void LConnection::rpcChat(S8 from, S8 to, const char *msg)
{
    uint8_t buf[512];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_CHAT));
    bs.write(from);
    bs.write(to);
    bs.writeString(msg);
    sendPacket(buf, (bs.getBitPosition() + 7) / 8); // getNumBytes() is the whole buffer
}

void LConnection::rpcPause(U8 pnum, bool on)
{
    uint8_t buf[16];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_PAUSE));
    bs.write(pnum);
    bs.writeFlag(on);
    sendPacket(buf, (bs.getBitPosition() + 7) / 8); // getNumBytes() is the whole buffer
}

void LConnection::rpcMessage_s2c(S8 pnum, const char *msg, S8 priority, S8 type)
{
    uint8_t buf[512];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_MESSAGE_S2C));
    bs.write(pnum);
    bs.writeString(msg);
    bs.write(priority);
    bs.write(type);
    sendPacket(buf, (bs.getBitPosition() + 7) / 8); // getNumBytes() is the whole buffer
}

void LConnection::rpcSendNetVar_s2c(U16 netid, const char *str)
{
    uint8_t buf[512];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_NETVAR_S2C));
    bs.write(netid);
    bs.writeString(str);
    sendPacket(buf, (bs.getBitPosition() + 7) / 8); // getNumBytes() is the whole buffer
}

void LConnection::rpcKick_s2c(U8 pnum, const char *str)
{
    uint8_t buf[512];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_KICK_S2C));
    bs.write(pnum);
    bs.writeString(str);
    sendPacket(buf, (bs.getBitPosition() + 7) / 8); // getNumBytes() is the whole buffer
}

void LConnection::rpcSendOptions_c2s(U8 pnum, lnet::BitStream *buf)
{
    if (!buf || !buf->getBuffer())
        return;
    // The payload is what the caller wrote, from the start of the buffer.
    // getBitPosition() is only the cursor: a stream left in the middle would
    // send a prefix, and one left at the end of a write would send nothing
    // if we copied "from here".
    size_t nbytes = (buf->getWrittenBits() + 7) / 8;
    if (nbytes > 512)
        nbytes = 512;
    uint8_t out[1024];
    lnet::BitStream bs(out, sizeof(out));
    bs.write(U8(PKT_OPTIONS_C2S));
    bs.write(pnum);
    const uint8_t *src = buf->getBuffer();
    for (size_t i = 0; i < nbytes; i++)
        bs.write(src[i]);
    sendPacket(out, (bs.getBitPosition() + 7) / 8);
}

void LConnection::rpcSuicide_c2s(U8 pnum)
{
    uint8_t buf[8];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_SUICIDE_C2S));
    bs.write(pnum);
    sendPacket(buf, (bs.getBitPosition() + 7) / 8); // getNumBytes() is the whole buffer
}

void LConnection::rpcRequestPOVchange_c2s(S32 pnum)
{
    uint8_t buf[16];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_POV_CHANGE_C2S));
    bs.write(pnum);
    sendPacket(buf, (bs.getBitPosition() + 7) / 8); // getNumBytes() is the whole buffer
}

void LConnection::rpcTiccmd_c2s(S32 pnum, const ticcmd_t *cmd, uint16_t seq)
{
    netticcmd::Packet p;
    p.pnum = pnum;
    p.seq = seq;
    // for the consistency check (1x clientpak.consistency): the last tic we ran, if any
    p.tic = netInterface ? netInterface->last_server_tic : 0;
    p.checksum = uint16_t(netInterface ? netInterface->last_checksum : 0);
    p.cmd = *cmd;
    std::deque<std::pair<ticcmd_t, uint32_t>> &sent = sent_cmds[pnum];
    p.earlier.resize(sent.size());
    for (size_t k = 0; k < sent.size(); k++)
    {
        static_cast<ticcmd_t &>(p.earlier[k]) = sent[k].first;
        const uint32_t age = p.tic > sent[k].second ? p.tic - sent[k].second : 0;
        p.earlier[k].age = uint8_t(age < 255 ? age : 255);
    }
    sent.push_front(std::make_pair(*cmd, p.tic));
    if (sent.size() > 6) // a fifth of a second
        sent.pop_back();

    uint8_t buf[256];
    size_t n = netticcmd::Encode(PKT_TICCMD_C2S, p, buf, sizeof(buf));
    if (n && netInterface)
        netInterface->sendUnreliableTo(this, buf, n);
}

void LConnection::handlePacket(PacketType type, lnet::BitStream *stream)
{
    last_decode_failed = false;

    switch (type)
    {
        case PKT_TEST:
        {
            if (stream->getRemainingBits() < 8)
            {
                last_decode_failed = true;
                break;
            }
            U8 num = stream->readUInt8();
            CONS_Printf("rpcTest received: %d\n", num);
        }
        break;

        case PKT_CHAT:
        {
            // from, to, then a NUL-terminated message. A cut-off message is not delivered and
            // does not use up the rate limit.
            if (stream->getRemainingBits() < 16)
            {
                last_decode_failed = true;
                break;
            }
            S8 from = stream->readInt8();
            S8 to = stream->readInt8();
            char msg[256];
            if (!stream->readString(msg, sizeof(msg)))
            {
                last_decode_failed = true;
                break;
            }
            if (!isConnectionToServer() && !OwnsPlayer(from))
                break;
            if (!RateAllow(rate_chat_tic, 8))
            {
                last_action_limited = true;
                break; // chat rate limit
            }
            last_action_limited = false;
            if (netInterface)
                netInterface->DeliverChat(from, to, msg);
        }
        break;

        case PKT_PAUSE:
        {
            // player number plus the on/off flag bit
            if (stream->getRemainingBits() < 9)
            {
                last_decode_failed = true;
                break;
            }
            U8 pnum = stream->readUInt8();
            bool on = stream->readFlag();
            if (!isConnectionToServer())
            {
                // from a client: the server decides (allowpause)
                if (!cv_allowpause.value)
                    break;
                if (!OwnsPlayer(pnum))
                    pnum = player.empty() ? 0 : player[0]->number;
            }
            if (netInterface)
                netInterface->ApplyPause(pnum, on);
        }
        break;

        case PKT_OPTIONS_C2S:
            if (isConnectionToServer())
                break;
            if (stream->getRemainingBits() < 8)
            {
                last_decode_failed = true;
                break;
            }
            {
                U8 pnum = stream->readUInt8();
                // Decode before the rate limit, so a short packet is not charged as a change.
                PlayerOptions opts;
                if (!opts.Read(stream))
                {
                    last_decode_failed = true;
                    break;
                }
                if (!RateAllow(rate_options_tic, 10))
                {
                    last_action_limited = true;
                    break;
                }
                last_action_limited = false;
                if (netInterface)
                    netInterface->SV_GotOptions(this, pnum, opts);
            }
            break;

        case PKT_SUICIDE_C2S:
            if (!isConnectionToServer() && stream->getRemainingBits() >= 8)
            {
                if (!RateAllow(rate_suicide_tic, 35))
                {
                    last_action_limited = true;
                    break;
                }
                last_action_limited = false;
                netInterface->SV_GotSuicide(this, stream->readUInt8());
            }
            else if (!isConnectionToServer())
                last_decode_failed = true;
            break;

        case PKT_POV_CHANGE_C2S:
            if (!isConnectionToServer() && stream->getRemainingBits() >= 32)
            {
                S32 pnum;
                stream->read(&pnum);
                netInterface->SV_GotPOVChange(this, pnum);
            }
            else if (!isConnectionToServer())
                last_decode_failed = true;
            break;

        case PKT_TICCMD_C2S:
        {
            // Read ticcmd from client (with player number and sequence)
            netticcmd::Packet pk;
            if (!netticcmd::Decode(*stream, pk))
            {
                last_decode_failed = true;
                break; // truncated packet
            }
            NetRepair_ServerCheck(this, pk.tic, (int16_t)pk.checksum);

            // Forward to server for processing (includes player number and sequence)
            if (netInterface)
                {
                // the ones that may not have arrived first, oldest first
                for (size_t k = pk.earlier.size(); k-- > 0;)
                    netInterface->OnReceiveTiccmd(this, pk.pnum, &pk.earlier[k],
                                                  uint16_t(pk.seq - (k + 1)),
                                                  pk.earlier[k].SeenTic(pk.tic));
                netInterface->OnReceiveTiccmd(this, pk.pnum, &pk.cmd, pk.seq, pk.tic);
            }
        }
        break;

        case PKT_TIC_S2C:
            if (stream->getRemainingBits() < 8 * 5)
                last_decode_failed = true;
            else if (isConnectionToServer())
            {
                if (!stream_in.Add(stream->getBuffer() + stream->getBitPosition() / 8,
                                   stream->getRemainingBits() / 8))
                    last_decode_failed = true;
                else
                    playout.Arrived(stream_in.Received(), I_GetTime());
                Drain();
            }
            break;

        case PKT_STREAM_S2C:
            if (isConnectionToServer() && stream->getRemainingBits() >= 32)
            {
                stream_in.Arrived();
                stream_in.Start(stream->readUInt32());
                Drain();
            }
            break;

        case PKT_AFTER_S2C:
            if (isConnectionToServer() && stream->getRemainingBits() >= 40)
            {
                const uint32_t after = stream->readUInt32();
                const int inner = stream->readUInt8();
                const uint8_t *from = stream->getBuffer() + stream->getBitPosition() / 8;
                if (inner == PKT_AFTER_S2C)
                    break; // never nested
                stream_in.Arrived();
                if (!stream_in.Hold(after, inner,
                                    ticstream::Bytes(from, from + stream->getRemainingBits() / 8)))
                    handlePacket(PacketType(inner), stream);
                else
                    Drain();
            }
            break;

        case PKT_TICACK_C2S:
            if (!isConnectionToServer() && stream->getRemainingBits() >= 32)
            {
                const uint32_t ack = stream->readUInt32();
                if (ack > stream_ack && ack <= netInterface->tic_stream.Head())
                {
                    stream_ack = ack; // they can arrive out of order
                    stream_heard = I_GetTics();
                }
                if (stream->getRemainingBits() >= 8 && stream->readUInt8() && !playing)
                {
                    playing = true;
                    netInterface->SV_ClientPlaying(this);
                }
            }
            break;

        case PKT_HEIR_C2S:
            if (!isConnectionToServer() && stream->getRemainingBits() >= 8)
                netInterface->SV_HeirHeard(this, stream->readUInt8());
            break;

        case PKT_ORDER_S2C:
            if (isConnectionToServer() && stream->getRemainingBits() >= 88)
            {
                ServerOrder o;
                o.op = stream->readUInt8();
                o.player = stream->readUInt8();
                o.script = int32_t(stream->readUInt32());
                for (int i = 0; i < 5; i++)
                    o.args[i] = stream->readUInt8();
                SV_RunOrder(o);
            }
            break;

        case PKT_PROBE_S2C:
            if (isConnectionToServer())
                netInterface->CL_HandleProbe(stream);
            break;

        case PKT_PROBE_C2S:
            if (!isConnectionToServer() && stream->getRemainingBits() >= 16)
            {
                const int number = stream->readUInt8();
                const bool reached = stream->readUInt8() != 0;
                if (probe_asked.count(number))
                    reaches[number] = reached;
            }
            break;

        case PKT_SUCCESSOR_S2C:
            if (isConnectionToServer())
                netInterface->CL_HandleSuccessor(stream);
            break;

        case PKT_SUICIDE_S2C:
            if (isConnectionToServer() && stream->getRemainingBits() >= 8)
            {
                GameInfo::player_iter_t i = game.Players.find(stream->readUInt8());
                if (i != game.Players.end() && i->second)
                    SV_Suicide(i->second);
            }
            break;

        case PKT_MAPCHANGE_S2C:
            if (isConnectionToServer() && stream->getRemainingBits() >= 72)
            {
                int32_t mapnumber, entrypoint;
                stream->read(&mapnumber);
                stream->read(&entrypoint);
                game.skill = skill_t(stream->readUInt8());
                ApplyMapChange(mapnumber, entrypoint);
            }
            break;

        case PKT_NOTICE_S2C:
            if (isConnectionToServer())
            {
                char msg[256];
                if (!stream->readString(msg, sizeof(msg)))
                {
                    last_decode_failed = true;
                    break;
                }
                chat::Notice(msg);
            }
            break;

        case PKT_SNAPSHOT_S2C:
            if (isConnectionToServer() && stream->getRemainingBits() >= 32)
            {
                stream_in.Arrived(); // counted by the server whether awaited or not
                if (awaiting_savegame)
                {
                    stream_in.Start(stream->readUInt32());
                    stream_in.Pause(true);
                }
                else
                    Drain();
            }
            break;

        case PKT_FILE_REQUEST_C2S:
            if (!isConnectionToServer())
                NetFile_ServerRequest(this, stream);
            break;

        case PKT_FILE_FRAGMENT_S2C:
            if (isConnectionToServer())
            {
                std::string err;
                switch (NetFile_ClientFragment(stream, err))
                {
                    case NETFILE_READY:
                        if (awaiting_savegame)
                        {
                            // the savegame is complete: become part of the running game
                            awaiting_savegame = false;
                            std::vector<uint8_t> sg = NetFile_ClientTakeSavegame();
                            bool ok = !sg.empty() && game.CL_LoadSavegame(&sg[0], sg.size());
                            if (!ok)
                                stream_in.Stop();
                            if (repairing)
                            {
                                repairing = false;
                                NetRepair_ClientSavegameDone(this, ok); // 1x close_repair / retry
                            }
                            else if (ok)
                                netInterface->resume_token = 0; // back in the game
                            else if (!ok)
                            {
                                CONS_Printf("Cannot load the savegame sent by the server.\n");
                                netInterface->CL_Reset();
                                break;
                            }
                            stream_in.Pause(false);
                            Drain(); // catch up with the server
                        }
                        else
                            clientFilesReady();
                        break;
                    case NETFILE_FAILED:
                        CONS_Printf("%s", err.c_str());
                        awaiting_savegame = false;
                        netInterface->CL_Reset();
                        break;
                    default:
                        break;
                }
            }
            break;

        case PKT_REPAIR:
            NetRepair_Handle(this, stream);
            break;

        case PKT_NETWAIT:
            if (isConnectionToServer())
                NetWait_ClientPacket(stream);
            break;

        case PKT_SAVEGAME_REQUEST_C2S:
            if (!isConnectionToServer())
                SendSavegameToClient();
            break;

        case PKT_DISCONNECT:
        {
            // A client receiving this is deleted inside onConnectionTerminated. Do not touch
            // the connection after that call.
            bool client = isConnectionToServer();
            for (size_t i = 0; i < player.size(); i++)
            {
                if (player[i])
                {
                    player[i]->playerstate = PST_REMOVE;
                    player[i]->connection = nullptr;
                }
            }
            onConnectionTerminated(ReasonSelfDisconnect, "Received disconnect");
            if (!client)
                player.clear();
            break;
        }

        case PKT_CONNECT_ACCEPT:
            if (isConnectionToServer() && !netInterface->server_con_established)
            {
                const char *err = "";
                if (!readConnectAccept(stream, &err))
                {
                    CONS_Printf("The server's answer was not understood.\n");
                    onConnectTerminated(ReasonConnectionRejected, "bad accept");
                    break;
                }
                netInterface->server_con_established = true;
                onConnectionEstablished();
            }
            break;

        case PKT_CONNECT_REJECT:
            if (isConnectionToServer())
            {
                char msg[256];
                if (!stream->readString(msg, sizeof(msg)))
                {
                    last_decode_failed = true;
                    snprintf(msg, sizeof(msg), "connection rejected");
                }
                CONS_Message("The server refused the connection: %s\n", msg);
                onConnectTerminated(ReasonConnectionRejected, msg); // deletes this on the client
            }
            break;

        case PKT_NETVAR_S2C:
            if (isConnectionToServer())
            {
                if (stream->getRemainingBits() < 16)
                {
                    last_decode_failed = true;
                    break;
                }
                U16 id = stream->readUInt16();
                char str[256];
                if (!stream->readString(str, sizeof(str)))
                {
                    last_decode_failed = true;
                    break;
                }
                consvar_t::GotNetVar(id, str);
            }
            break;

        case PKT_MESSAGE_S2C:
            if (isConnectionToServer())
            {
                if (stream->getRemainingBits() < 16)
                {
                    last_decode_failed = true;
                    break;
                }
                S8 pnum = stream->readInt8();
                char msg[256];
                if (!stream->readString(msg, sizeof(msg)))
                {
                    last_decode_failed = true;
                    break;
                }
                if (stream->getRemainingBits() < 16)
                {
                    last_decode_failed = true;
                    break;
                }
                S8 priority = stream->readInt8();
                S8 mtype = stream->readInt8();
                GameInfo::player_iter_t pi = game.Players.find(pnum);
                if (pi != game.Players.end() && pi->second && !pi->second->connection)
                    pi->second->SetMessage(msg, priority, mtype); // a local player's own queue
                else
                    CONS_Printf("%s\n", msg);
            }
            break;

        case PKT_KICK_S2C:
            if (isConnectionToServer())
            {
                if (stream->getRemainingBits() < 8)
                {
                    last_decode_failed = true;
                    break;
                }
                U8 pnum = stream->readUInt8();
                char msg[256];
                if (!stream->readString(msg, sizeof(msg)))
                {
                    last_decode_failed = true;
                    break;
                }
                if (netInterface)
                    netInterface->CL_GotKick(pnum, msg);
            }
            break;

        case PKT_GAME_START_S2C:
            if (isConnectionToServer())
                netInterface->CL_HandleGameStart(stream);
            break;

        case PKT_ROSTER_S2C:
            if (isConnectionToServer())
                netInterface->CL_HandleRoster(stream);
            break;

        default:
            CONS_Printf("Unknown packet type: %d\n", type);
            break;
    }
}

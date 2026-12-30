// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: EnetNetworkAdapter.cpp 247 2006-04-08 13:16:08Z jussip $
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
//   ENet-based implementation of INetworkAdapter
//
//-----------------------------------------------------------------------------

#include "net/EnetNetworkAdapter.h"

#include <enet/time.h>
#include "i_system.h"
#include "doomdef.h"
#include <algorithm>
#include <utility>
#include <vector>

const char EnetNetworkAdapter::INFO_MAGIC[4] = {'D', 'L', 'I', 'P'};

/// ENet's callback has no user pointer, so hosts are mapped to their adapters here.
struct InfoRegistry
{
    static std::vector<std::pair<ENetHost *, EnetNetworkAdapter *>> &List()
    {
        static std::vector<std::pair<ENetHost *, EnetNetworkAdapter *>> l;
        return l;
    }
    static EnetNetworkAdapter *Find(ENetHost *h)
    {
        for (auto &p : List())
            if (p.first == h)
                return p.second;
        return nullptr;
    }
    static void Remove(ENetHost *h)
    {
        auto &l = List();
        for (size_t i = 0; i < l.size(); i++)
            if (l[i].first == h)
            {
                l.erase(l.begin() + i);
                return;
            }
    }
};

int EnetNetworkAdapter::InterceptCallback(ENetHost *host, ENetEvent *)
{
    EnetNetworkAdapter *a = InfoRegistry::Find(host);
    if (a && host->receivedDataLength > sizeof(INFO_MAGIC) &&
        memcmp(host->receivedData, INFO_MAGIC, sizeof(INFO_MAGIC)) == 0)
    {
        if (a->m_info.size() < 64) // a flood must not grow without bound
        {
            InfoPacket p;
            p.payload.assign(reinterpret_cast<char *>(host->receivedData) + sizeof(INFO_MAGIC),
                             host->receivedDataLength - sizeof(INFO_MAGIC));
            p.host = ENET_NET_TO_HOST_32(host->receivedAddress.host);
            p.port = host->receivedAddress.port;
            a->m_info.push_back(p);
        }
        return 1; // handled; ENet need not look at it
    }
    return 0;
}

bool EnetNetworkAdapter::sendInfoPacket(uint32_t host, uint16_t port, const void *data,
                                        size_t size)
{
    if (!m_host || size + sizeof(INFO_MAGIC) > 1400)
        return false;
    uint8_t buf[1400];
    memcpy(buf, INFO_MAGIC, sizeof(INFO_MAGIC));
    if (size)
        memcpy(buf + sizeof(INFO_MAGIC), data, size);
    ENetAddress a;
    a.host = ENET_HOST_TO_NET_32(host);
    a.port = port;
    ENetBuffer b;
    b.data = buf;
    b.dataLength = size + sizeof(INFO_MAGIC);
    return enet_socket_send(m_host->socket, &a, &b, 1) > 0;
}

bool EnetNetworkAdapter::popDisconnectedPeer(ENetPeer *&peer)
{
    if (m_gone.empty())
        return false;
    peer = m_gone.front();
    m_gone.pop_front();
    return true;
}

void EnetNetworkAdapter::disconnectPeer(ENetPeer *peer)
{
    if (peer)
        enet_peer_disconnect_later(peer, 0);
}

bool EnetNetworkAdapter::popInfoPacket(std::string &payload, uint32_t &host, uint16_t &port)
{
    if (m_info.empty())
        return false;
    payload = m_info.front().payload;
    host = m_info.front().host;
    port = m_info.front().port;
    m_info.pop_front();
    return true;
}

EnetNetworkAdapter::EnetNetworkAdapter()
    : m_host(nullptr)
    , m_serverPeer(nullptr)
    , m_lastReceivedPeer(nullptr)
    , m_lastConnectedPeerIndex(-1)
    , m_clientCount(0)
    , m_isServer(false)
{
    memset(m_clientPeers, 0, sizeof(m_clientPeers));
    memset(m_receiveBuffer, 0, sizeof(m_receiveBuffer));
}

EnetNetworkAdapter::~EnetNetworkAdapter()
{
    reset();
}

/// Windows opens no socket before ENet has started Winsock; elsewhere this does nothing.
static bool StartENet()
{
    static const bool up = enet_initialize() == 0;
    if (!up)
        CONS_Printf("Failed to initialize ENet\n");
    return up;
}

bool EnetNetworkAdapter::initializeServer(uint16_t port, size_t maxClients)
{
    reset();
    if (!StartENet())
        return false;
    // m_clientPeers is a fixed table. A larger host would accept peers we then forget.
    if (maxClients < 1)
        maxClients = 1;
    if (maxClients > 32)
        maxClients = 32;

    ENetAddress address;
    address.host = ENET_HOST_ANY;
    address.port = port;

    m_host = enet_host_create(&address, static_cast<size_t>(maxClients), 2, 0, 0);
    if (!m_host)
    {
        CONS_Printf("Failed to create ENet server on port %d\n", port);
        return false;
    }

    m_host->intercept = InterceptCallback;
    InfoRegistry::List().push_back(std::make_pair(m_host, this));
    m_isServer = true;
    m_clientCount = 0;
    memset(m_clientPeers, 0, sizeof(m_clientPeers));

    CONS_Printf("ENet server initialized on port %d\n", port);
    return true;
}

bool EnetNetworkAdapter::initializeClient()
{
    reset();
    if (!StartENet())
        return false;

    m_host = enet_host_create(nullptr, 1, 2, 0, 0);
    if (!m_host)
    {
        CONS_Printf("Failed to create ENet client host\n");
        return false;
    }

    m_host->intercept = InterceptCallback;
    InfoRegistry::List().push_back(std::make_pair(m_host, this));
    m_isServer = false;
    m_serverPeer = nullptr;

    return true;
}

void EnetNetworkAdapter::connect(const char *host, uint16_t port)
{
    if (!m_host || m_isServer)
        return;

    ENetAddress address;
    if (enet_address_set_host(&address, host) < 0)
    {
        CONS_Printf("Failed to resolve host: %s\n", host);
        return;
    }
    address.port = port;

    m_serverPeer = enet_host_connect(m_host, &address, 2, 0);
    if (!m_serverPeer)
    {
        CONS_Printf("Failed to connect to %s:%d\n", host, port);
        return;
    }

    CONS_Printf("Connecting to %s:%d...\n", host, port);
}

void EnetNetworkAdapter::disconnect()
{
    if (m_isServer)
    {
        LingerAndDisconnect();
    }
    else if (m_serverPeer)
    {
        enet_peer_disconnect(m_serverPeer, 0);
        m_serverPeer = nullptr;
    }
    flush(); // we may be quitting: without this the other side waits for a timeout
}

/// ENet waits twice as long before each new resend, after a silence of 15 s another 16 s or so.
/// Keep that wait to `ms` for what is on its way to this peer.
static void ResendWithin(ENetPeer *peer, uint32_t ms)
{
    for (ENetListIterator i = enet_list_begin(&peer->sentReliableCommands);
         i != enet_list_end(&peer->sentReliableCommands); i = enet_list_next(i))
    {
        ENetOutgoingCommand *c = reinterpret_cast<ENetOutgoingCommand *>(i);
        if (c->roundTripTimeout <= ms)
            continue;
        c->roundTripTimeout = ms;
        // ENet looks for what to resend no sooner than this
        if (ENET_TIME_GREATER(peer->nextTimeout, c->sentTime + ms))
            peer->nextTimeout = c->sentTime + ms;
    }
}

/// A plain disconnect throws away what has not been acknowledged yet, such as a late word about
/// who is to host next.  So a server that is leaving first sees it all delivered, for a little
/// while.
void EnetNetworkAdapter::LingerAndDisconnect()
{
    static const uint32_t LINGER_MS = 3000; // somebody who has crashed never answers
    // but one loading a level answers only when it is done, and needs what was lost resent
    static const uint32_t LINGER_LOADING_MS = 25000;

    if (!m_host)
        return;
    for (size_t i = 0; i < m_host->peerCount; i++)
        if (m_host->peers[i].state != ENET_PEER_STATE_DISCONNECTED)
            enet_peer_disconnect_later(&m_host->peers[i], 0);

    const uint32_t start = enet_time_get();
    bool said = false;
    for (;;)
    {
        bool waiting = false, loading = false;
        for (size_t i = 0; i < m_host->peerCount; i++)
        {
            ENetPeer *p = &m_host->peers[i];
            if (p->state == ENET_PEER_STATE_DISCONNECTED || p->state == ENET_PEER_STATE_ZOMBIE)
                continue;
            waiting = true;
            if (m_loading.count(p))
            {
                loading = true;
                ResendWithin(p, 1000); // it reads again at any moment, with little time left
            }
        }
        const uint32_t waited = enet_time_get() - start;
        if (!waiting || waited >= (loading ? LINGER_LOADING_MS : LINGER_MS))
            break;
        if (loading && waited >= LINGER_MS && !said)
        {
            CONS_Message("Waiting for a player who is still loading...\n");
            said = true;
        }
        ENetEvent event;
        if (enet_host_service(m_host, &event, 10) > 0 && event.type == ENET_EVENT_TYPE_RECEIVE)
            enet_packet_destroy(event.packet);
    }
    // Whoever still has not got it all is told nothing more.  A goodbye would make ENet throw away
    // what has arrived there and not been read yet, the plan of who hosts next among it (a
    // machine busy loading a level).  It notices the silence by itself (net/silence.h).
    for (size_t i = 0; i < 32; i++)
        m_clientPeers[i] = nullptr;
    m_clientCount = 0;
}

// How long a peer may be silent before it is taken to be gone, in ms.  ENet's own limits give up
// after five lost resends in a row, which a link with a few percent loss reaches within minutes
// at 35 packets a second.  One loading a level says nothing at all meanwhile.
static void SetSilenceLimit(ENetPeer *peer, bool loading)
{
    if (loading)
        enet_peer_timeout(peer, 128, 30000, 60000);
    else
        enet_peer_timeout(peer, 128, 10000, 30000);
}

void EnetNetworkAdapter::setLoading(ENetPeer *peer, bool loading)
{
    if (!peer)
        return;
    SetSilenceLimit(peer, loading);
    if (loading)
        m_loading.insert(peer);
    else
        m_loading.erase(peer);
}

bool EnetNetworkAdapter::ServerSilent()
{
    if (!m_serverPeer || m_serverPeer->state != ENET_PEER_STATE_CONNECTED)
        return false;
    return m_silence.Silent(enet_time_get(), m_serverPeer->lastReceiveTime);
}

void EnetNetworkAdapter::flush()
{
    if (m_host)
    {
        enet_host_flush(m_host);
    }
}

void EnetNetworkAdapter::sendPacket(const void *data, size_t size)
{
    if (!data || size == 0 || !m_host)
        return;

    if (m_isServer)
    {
        broadcast(data, size);
    }
    else if (m_serverPeer)
    {
        ENetPacket *packet = enet_packet_create(data, size, ENET_PACKET_FLAG_RELIABLE);
        if (packet)
        {
            enet_peer_send(m_serverPeer, 0, packet);
        }
    }
}

void EnetNetworkAdapter::broadcast(const void *data, size_t size)
{
    if (!data || size == 0 || !m_host || !m_isServer)
        return;

    ENetPacket *packet = enet_packet_create(data, size, ENET_PACKET_FLAG_RELIABLE);
    if (packet)
    {
        enet_host_broadcast(m_host, 0, packet);
    }
}

void EnetNetworkAdapter::sendToPeer(ENetPeer *peer, const void *data, size_t size)
{
    if (!peer || !data || size == 0)
        return;
    ENetPacket *packet = enet_packet_create(data, size, ENET_PACKET_FLAG_RELIABLE);
    if (packet && enet_peer_send(peer, 0, packet) < 0)
        enet_packet_destroy(packet);
}

void EnetNetworkAdapter::sendUnreliable(ENetPeer *peer, const void *data, size_t size)
{
    // Channel 1: ENet holds back whatever follows a lost reliable packet on the same channel
    // until it has been resent, and the reliable ones are on channel 0.
    if (!peer || !data || size == 0)
        return;
    ENetPacket *packet = enet_packet_create(data, size, ENET_PACKET_FLAG_UNRELIABLE_FRAGMENT);
    if (packet && enet_peer_send(peer, 1, packet) < 0)
        enet_packet_destroy(packet);
}

size_t EnetNetworkAdapter::receivePacket(void *buffer, size_t size)
{
    if (!buffer || size == 0 || !m_host)
        return 0;

    for (;;) // connect and disconnect events are handled here, a packet is returned
    {
    ENetEvent event;
    int result = enet_host_service(m_host, &event, 0);

    if (result < 0)
    {
        // Error
        return 0;
    }

    if (result == 0)
    {
        // No event
        return 0;
    }

    switch (event.type)
    {
        case ENET_EVENT_TYPE_CONNECT:
            SetSilenceLimit(event.peer, false);
            m_loading.erase(event.peer); // ENet reuses them
            // ENet thins out unreliable packets when the delay rises, which is when the
            // repeats in them are wanted most.
            enet_peer_throttle_configure(event.peer, ENET_PEER_PACKET_THROTTLE_INTERVAL,
                                         ENET_PEER_PACKET_THROTTLE_SCALE, 0);
            if (m_isServer)
            {
                // Find empty slot for client
                if (m_clientCount < 32)
                {
                    m_clientPeers[m_clientCount] = event.peer;
                    m_lastConnectedPeerIndex = static_cast<int>(m_clientCount);
                    m_clientCount++;
                    CONS_Printf("Client connected from %x:%u (index %d)\n",
                               event.peer->address.host,
                               event.peer->address.port,
                               m_lastConnectedPeerIndex);
                }
                else
                    enet_peer_disconnect_later(event.peer, 0);
            }
            else
            {
                // Connected to server
                m_serverPeer = event.peer;
                CONS_Message("Connected to server\n");
            }
            continue;

        case ENET_EVENT_TYPE_DISCONNECT:
            if (m_isServer)
            {
                // Find and remove client
                m_gone.push_back(event.peer);
                for (size_t i = 0; i < m_clientCount; i++)
                {
                    if (m_clientPeers[i] == event.peer)
                    {
                        CONS_Printf("Client disconnected\n");
                        // Shift remaining clients
                        for (size_t j = i; j < m_clientCount - 1; j++)
                        {
                            m_clientPeers[j] = m_clientPeers[j + 1];
                        }
                        m_clientPeers[m_clientCount - 1] = nullptr;
                        m_clientCount--;
                        break;
                    }
                }
            }
            else
            {
                m_serverPeer = nullptr;
                CONS_Message("Disconnected from server\n");
            }
            continue;

        case ENET_EVENT_TYPE_RECEIVE:
            if (event.packet && event.packet->data && event.packet->dataLength > 0)
            {
                size_t copySize = std::min(static_cast<size_t>(event.packet->dataLength), size);
                memcpy(buffer, event.packet->data, copySize);

                // Store sender address and peer for routing
                m_lastReceivedFrom = event.peer->address;
                m_lastReceivedPeer = event.peer;

                // Don't destroy packet immediately - the caller might need to process it
                // Note: caller is responsible for destroying or we use a temporary copy
                enet_packet_destroy(event.packet);

                return copySize;
            }
            return 0;

        case ENET_EVENT_TYPE_NONE:
        default:
            return 0;
    }

    }
}

bool EnetNetworkAdapter::isConnected() const
{
    if (m_isServer)
    {
        return m_clientCount > 0;
    }
    else
    {
        return m_serverPeer && m_serverPeer->state == ENET_PEER_STATE_CONNECTED;
    }
}

size_t EnetNetworkAdapter::getConnectedPeersCount() const
{
    if (m_isServer)
    {
        return m_clientCount;
    }
    return m_serverPeer && m_serverPeer->state == ENET_PEER_STATE_CONNECTED ? 1 : 0;
}

ENetPeer *EnetNetworkAdapter::getPeer(size_t index)
{
    if (m_isServer && index < m_clientCount)
    {
        return m_clientPeers[index];
    }
    return nullptr;
}

bool EnetNetworkAdapter::acceptConnection()
{
    // For server: check if there are incoming connection requests
    // This is handled in receivePacket via ENET_EVENT_TYPE_CONNECT
    return false;
}

ENetAddress EnetNetworkAdapter::getLastReceivedFrom() const
{
    return m_lastReceivedFrom;
}

ENetPeer *EnetNetworkAdapter::getLastReceivedPeer() const
{
    return m_lastReceivedPeer;
}

int EnetNetworkAdapter::findPeerByUserData(void *userData) const
{
    for (size_t i = 0; i < m_clientCount; i++)
    {
        if (m_clientPeers[i] && m_clientPeers[i]->data == userData)
            return static_cast<int>(i);
    }
    return -1;
}

void EnetNetworkAdapter::setPeerUserData(ENetPeer *peer, void *userData)
{
    if (peer)
    {
        peer->data = userData;
    }
}

void *EnetNetworkAdapter::getPeerUserData(ENetPeer *peer)
{
    if (peer)
    {
        return peer->data;
    }
    return nullptr;
}

ENetPeerState EnetNetworkAdapter::getPeerState() const
{
    if (m_serverPeer)
    {
        return m_serverPeer->state;
    }
    return ENET_PEER_STATE_DISCONNECTED;
}

void EnetNetworkAdapter::reset()
{
    if (m_host)
    {
        InfoRegistry::Remove(m_host);
        enet_host_destroy(m_host);
        m_host = nullptr;
    }
    m_info.clear();
    m_gone.clear();
    m_serverPeer = nullptr;
    m_clientCount = 0;
    memset(m_clientPeers, 0, sizeof(m_clientPeers));
    m_isServer = false;
}

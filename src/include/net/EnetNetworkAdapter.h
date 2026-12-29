// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: EnetNetworkAdapter.h 247 2006-04-08 13:16:08Z jussip $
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

#ifndef ENETNETWORKADAPTER_H
#define ENETNETWORKADAPTER_H

#include "net/silence.h"
#include "INetworkAdapter.h"
#include <enet/enet.h>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <set>
#include <string>

/**
 * EnetNetworkAdapter - ENet implementation of INetworkAdapter
 *
 * Provides network connectivity using ENet library.
 * Supports both client and server modes.
 */
class EnetNetworkAdapter : public INetworkAdapter
{
  public:
    EnetNetworkAdapter();
    virtual ~EnetNetworkAdapter();

    // INetworkAdapter interface
    virtual void sendPacket(const void *data, size_t size) override;
    virtual size_t receivePacket(void *buffer, size_t size) override;
    virtual bool isConnected() const override;

    // ENet-specific initialization
    bool initializeServer(uint16_t port, size_t maxClients);
    bool initializeClient();

    // Connection management
    void connect(const char *host, uint16_t port);
    void disconnect();
    void flush();
    /// server: disconnect everybody once what was sent to them has arrived
    void LingerAndDisconnect();
    /// server: this client is still loading.  It may be silent for longer before it is taken to
    /// be gone, and a server that is leaving waits longer for it.
    void setLoading(ENetPeer *peer, bool loading);
    /// client: the server has not answered for too long
    bool ServerSilent();

    // Server operations
    void broadcast(const void *data, size_t size);
    /// Reliable send to one peer only.
    static void sendToPeer(ENetPeer *peer, const void *data, size_t size);
    /// not resent if lost, and not held back by a reliable packet that was: it may overtake one
    static void sendUnreliable(ENetPeer *peer, const void *data, size_t size);
    /// the ENet host, for tests that lose datagrams on purpose
    ENetHost *host() const
    {
        return m_host;
    }
    ENetPeer *serverPeer() const
    {
        return m_serverPeer;
    }
    size_t getConnectedPeersCount() const;
    ENetPeer *getPeer(size_t index);

    // Check for incoming connection requests (server)
    bool acceptConnection();

    // Get last received from address (for server)
    ENetAddress getLastReceivedFrom() const;

    // Get the peer that sent the last received packet (for routing)
    ENetPeer *getLastReceivedPeer() const;

    // Find client peer by user data (returns index or -1)
    int findPeerByUserData(void *userData) const;

    // Get the index of the most recently connected peer (for LConnection assignment)
    int getLastConnectedPeerIndex() const { return m_lastConnectedPeerIndex; }

    // Set user data on peer
    void setPeerUserData(ENetPeer *peer, void *userData);
    void *getPeerUserData(ENetPeer *peer);

    // Check connection state
    ENetPeerState getPeerState() const;

    // Reset the host
    void reset();

    /// A peer that went away (disconnect event or timeout) since the last call; false if none.
    /// The pointer is only good for comparing: ENet has freed or reused the peer.
    bool popDisconnectedPeer(ENetPeer *&peer);

    /// Ask one peer to disconnect (after what was sent to it has gone out).
    void disconnectPeer(ENetPeer *peer);

    // --- Server discovery: raw UDP "info packets" outside the ENet connection protocol ---
    // They share the game port: ENet's intercept callback hands every datagram to us first, and
    // anything starting with INFO_MAGIC is kept for the discovery code (ENet drops the rest of
    // such datagrams as malformed, so they are harmless to it).
    static const char INFO_MAGIC[4]; ///< "DLIP"

    /// Send an info packet (the magic is added) to host:port, host in host byte order.
    /// A broadcast address (255.255.255.255 or a subnet broadcast) needs no special treatment.
    bool sendInfoPacket(uint32_t host, uint16_t port, const void *data, size_t size);

    /// Next received info packet (magic stripped) and the address it came from; false if none.
    bool popInfoPacket(std::string &payload, uint32_t &host, uint16_t &port);

  private:
    SilenceWatch m_silence;
    ENetHost *m_host;
    ENetPeer *m_serverPeer;  // For clients: connection to server
    ENetPeer *m_clientPeers[32];  // For servers: connections to clients
    ENetPeer *m_lastReceivedPeer;  // Peer that sent the last received packet
    int m_lastConnectedPeerIndex;  // Index of most recently connected client peer
    size_t m_clientCount;
    bool m_isServer;
    uint8_t m_receiveBuffer[1450];  // MAXPACKETLENGTH
    ENetAddress m_lastReceivedFrom;

    struct InfoPacket
    {
        std::string payload;
        uint32_t host;
        uint16_t port;
    };
    std::deque<InfoPacket> m_info;
    std::deque<ENetPeer *> m_gone;
    std::set<ENetPeer *> m_loading; ///< server: see setLoading()

    static int InterceptCallback(ENetHost *host, ENetEvent *event);
    friend struct InfoRegistry;
};

#endif // ENETNETWORKADAPTER_H

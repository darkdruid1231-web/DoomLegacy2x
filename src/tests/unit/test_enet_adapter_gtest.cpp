//-----------------------------------------------------------------------------
//
// Copyright (C) 2026 by Doom Legacy Team.
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief EnetNetworkAdapter between real ENet hosts on the loopback interface: one server and
/// two clients.  Checks the targeted send that per-client data (file transfers) relies on, and
/// the client-to-server direction, which LNetInterface::sendPacketTo used to drop.

#include <gtest/gtest.h>

#include <stdarg.h>
#include <string.h>
#include <string>
#include <vector>

#include "net/EnetNetworkAdapter.h"

// EnetNetworkAdapter.cpp prints through the console
void CONS_Printf(const char *, ...) {}

namespace
{
const uint16_t PORT = 47631;

/// Poll the adapters until every one has had its say.
void Service(std::vector<EnetNetworkAdapter *> &all, int rounds = 60)
{
    for (int i = 0; i < rounds; i++)
        for (size_t k = 0; k < all.size(); k++)
        {
            uint8_t b[1500];
            // receivePacket also drives the ENet events (connect/disconnect)
            while (all[k]->receivePacket(b, sizeof(b)) > 0)
                ;
        }
}

/// Drain one adapter and return the packets it got.
std::vector<std::string> Drain(EnetNetworkAdapter &a, std::vector<EnetNetworkAdapter *> &all)
{
    std::vector<std::string> got;
    for (int i = 0; i < 80; i++)
    {
        for (size_t k = 0; k < all.size(); k++)
        {
            uint8_t b[1500];
            size_t n;
            while ((n = all[k]->receivePacket(b, sizeof(b))) > 0)
                if (all[k] == &a)
                    got.push_back(std::string((char *)b, n));
        }
    }
    return got;
}
} // namespace

struct EnetPeers : public ::testing::Test
{
    EnetNetworkAdapter server, c1, c2;
    std::vector<EnetNetworkAdapter *> all;
    ENetPeer *peer1 = nullptr, *peer2 = nullptr;

    void SetUp()
    {
        ASSERT_EQ(0, enet_initialize());
        ASSERT_TRUE(server.initializeServer(PORT, 8));
        ASSERT_TRUE(c1.initializeClient());
        ASSERT_TRUE(c2.initializeClient());
        all.push_back(&server);
        all.push_back(&c1);
        all.push_back(&c2);
        c1.connect("127.0.0.1", PORT);
        Service(all);
        peer1 = server.getPeer(server.getLastConnectedPeerIndex());
        c2.connect("127.0.0.1", PORT);
        Service(all);
        peer2 = server.getPeer(server.getLastConnectedPeerIndex());
        ASSERT_EQ(2u, server.getConnectedPeersCount());
        ASSERT_TRUE(c1.isConnected());
        ASSERT_TRUE(c2.isConnected());
        ASSERT_TRUE(peer1 && peer2 && peer1 != peer2);
    }

    void TearDown()
    {
        c1.reset();
        c2.reset();
        server.reset();
        enet_deinitialize();
    }
};

TEST_F(EnetPeers, ServerSendsToOneClientOnly)
{
    EnetNetworkAdapter::sendToPeer(peer2, "for-two", 7);
    EXPECT_TRUE(Drain(c1, all).empty());
    // the first Drain consumed c2's packet too; send again and look at c2
    EnetNetworkAdapter::sendToPeer(peer2, "for-two", 7);
    std::vector<std::string> g = Drain(c2, all);
    ASSERT_EQ(1u, g.size());
    EXPECT_EQ("for-two", g[0]);
}

TEST_F(EnetPeers, BroadcastStillReachesEveryone)
{
    server.broadcast("all", 3);
    // read both clients in the same pass
    std::vector<std::string> g1, g2;
    for (int i = 0; i < 80; i++)
        for (size_t k = 0; k < all.size(); k++)
        {
            uint8_t b[1500];
            size_t n;
            while ((n = all[k]->receivePacket(b, sizeof(b))) > 0)
            {
                if (all[k] == &c1)
                    g1.push_back(std::string((char *)b, n));
                if (all[k] == &c2)
                    g2.push_back(std::string((char *)b, n));
            }
        }
    EXPECT_EQ(1u, g1.size());
    EXPECT_EQ(1u, g2.size());
}

TEST_F(EnetPeers, ClientPacketsReachTheServerFromTheRightPeer)
{
    c1.sendPacket("from-one", 8);
    c2.sendPacket("from-two", 8);
    std::vector<std::pair<ENetPeer *, std::string> > got;
    for (int i = 0; i < 80; i++)
        for (size_t k = 0; k < all.size(); k++)
        {
            uint8_t b[1500];
            size_t n;
            while ((n = all[k]->receivePacket(b, sizeof(b))) > 0)
                if (all[k] == &server)
                    got.push_back(std::make_pair(server.getLastReceivedPeer(), std::string((char *)b, n)));
        }
    ASSERT_EQ(2u, got.size());
    for (size_t i = 0; i < got.size(); i++)
    {
        if (got[i].second == "from-one")
            EXPECT_EQ(peer1, got[i].first);
        else
        {
            EXPECT_EQ("from-two", got[i].second);
            EXPECT_EQ(peer2, got[i].first);
        }
    }
}

TEST_F(EnetPeers, StoredPeerSurvivesAnEarlierClientLeaving)
{
    // The adapter's index of client 2 changes from 1 to 0 when client 1 leaves, so an index
    // kept by the connection would now point at the wrong (or no) peer.
    int old_index = server.getLastConnectedPeerIndex();
    EXPECT_EQ(1, old_index);
    c1.disconnect();
    c1.flush();
    Service(all);
    ASSERT_EQ(1u, server.getConnectedPeersCount());
    EXPECT_EQ(nullptr, server.getPeer(old_index)); // the stale index is dead
    EnetNetworkAdapter::sendToPeer(peer2, "still-two", 9);
    std::vector<std::string> g = Drain(c2, all);
    ASSERT_EQ(1u, g.size());
    EXPECT_EQ("still-two", g[0]);
}

TEST(EnetSend, NullPeerAndEmptyPacketAreIgnored)
{
    EnetNetworkAdapter::sendToPeer(nullptr, "x", 1);
    EnetNetworkAdapter::sendToPeer(nullptr, nullptr, 0);
    SUCCEED();
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

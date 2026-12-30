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

#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

#include "net/EnetNetworkAdapter.h"

// EnetNetworkAdapter.cpp prints through the console
void CONS_Printf(const char *, ...) {}
void CONS_Message(const char *, ...) {}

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

namespace
{
/// loses every datagram
int ENET_CALLBACK LoseAll(ENetHost *, ENetEvent *)
{
    return 1;
}

/// Milliseconds the server takes to leave while client 1 reads nothing for the first `busy` ms.
/// `got` is what client 1 had been sent by the time it was done.  With `lost`, whatever was sent
/// to it meanwhile is lost, as when its socket buffer is full.
unsigned LeaveWhileBusy(EnetPeers &t, unsigned busy, std::vector<std::string> &got,
                        bool lost = false)
{
    EnetNetworkAdapter::sendToPeer(t.peer1, "plan", 4);
    std::atomic<bool> left(false);
    std::thread clients([&] {
        const auto start = std::chrono::steady_clock::now();
        uint8_t b[1500];
        size_t n;
        if (lost)
        {
            t.c1.host()->intercept = LoseAll;
            t.c1.setLoading(t.c1.serverPeer(), true); // it must not give up on the server
        }
        for (int after = 0; after < 100;)
        {
            if (lost && std::chrono::steady_clock::now() - start < std::chrono::milliseconds(busy))
                while (t.c1.receivePacket(b, sizeof(b)) > 0)
                    ;
            else
                t.c1.host()->intercept = nullptr;
            while (t.c2.receivePacket(b, sizeof(b)) > 0)
                ;
            if (std::chrono::steady_clock::now() - start >= std::chrono::milliseconds(busy))
                while ((n = t.c1.receivePacket(b, sizeof(b))) > 0)
                    got.push_back(std::string((char *)b, n));
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            if (left && std::chrono::steady_clock::now() - start >= std::chrono::milliseconds(busy))
                after++;
        }
    });
    const auto start = std::chrono::steady_clock::now();
    t.server.disconnect();
    const auto took = std::chrono::steady_clock::now() - start;
    left = true;
    clients.join();
    return unsigned(std::chrono::duration_cast<std::chrono::milliseconds>(took).count());
}
} // namespace

// A client busy loading a level cannot say what it has got.  A host that is leaving must not
// give up on it as soon as on one that has crashed: whatever was lost on the way has to be resent.
TEST_F(EnetPeers, ALeavingServerWaitsForAClientThatIsLoading)
{
    server.setLoading(peer1, true);
    std::vector<std::string> got;
    EXPECT_GE(LeaveWhileBusy(*this, 5000, got), 5000u);
    ASSERT_EQ(1u, got.size());
    EXPECT_EQ("plan", got[0]);
}

// ENet doubles the time between resends, so after a long silence the next one can be further off
// than the server is prepared to wait.  It must try again soon after the client is back.
TEST_F(EnetPeers, ALeavingServerResendsSoonToAClientThatHasFinishedLoading)
{
    server.setLoading(peer1, true);
    std::vector<std::string> got;
    EXPECT_LT(LeaveWhileBusy(*this, 18000, got, true), 20000u);
    ASSERT_EQ(1u, got.size());
    EXPECT_EQ("plan", got[0]);
}

TEST_F(EnetPeers, ALeavingServerDoesNotWaitLongForOneThatIsNotLoading)
{
    server.setLoading(peer1, true);
    server.setLoading(peer1, false);
    std::vector<std::string> got;
    EXPECT_LT(LeaveWhileBusy(*this, 5000, got), 4500u);
}

// ENet drops a silent peer after 10 s, which loading a level on a slow machine can take.
TEST_F(EnetPeers, AClientThatIsLoadingIsNotDroppedSoSoon)
{
    server.setLoading(peer1, true);
    EnetNetworkAdapter::sendToPeer(peer1, "news", 4);
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(14);
    uint8_t b[1500];
    while (std::chrono::steady_clock::now() < until)
    {
        while (server.receivePacket(b, sizeof(b)) > 0)
            ;
        while (c2.receivePacket(b, sizeof(b)) > 0)
            ;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    EXPECT_EQ(2u, server.getConnectedPeersCount());
}

namespace
{
bool losing = false;

/// Loses every datagram that carries the word "vital", as a bad line would.
int ENET_CALLBACK LoseVital(ENetHost *h, ENetEvent *)
{
    const std::string d((const char *)h->receivedData, h->receivedDataLength);
    return losing && d.find("vital") != std::string::npos ? 1 : 0;
}
} // namespace

// Game events are sent reliably, tics and acknowledgements not.  While a lost event is waiting to
// be resent, those must keep coming: the player would otherwise see the game stop.
TEST_F(EnetPeers, ALostReliableMessageDoesNotHoldBackUnreliableOnes)
{
    c1.host()->intercept = LoseVital;
    server.host()->intercept = LoseVital;
    losing = true;
    EnetNetworkAdapter::sendToPeer(peer1, "vital", 5);
    c2.sendPacket("vital", 5);
    Service(all, 5); // they leave, and are lost
    EnetNetworkAdapter::sendUnreliable(peer1, "tic", 3);
    EnetNetworkAdapter::sendUnreliable(c2.serverPeer(), "ack", 3);
    std::vector<std::string> down, up;
    for (int i = 0; i < 80; i++)
        for (size_t k = 0; k < all.size(); k++)
        {
            uint8_t b[1500];
            size_t n;
            while ((n = all[k]->receivePacket(b, sizeof(b))) > 0)
                (all[k] == &server ? up : down).push_back(std::string((char *)b, n));
        }
    losing = false;
    EXPECT_EQ(std::vector<std::string>(1, "tic"), down);
    EXPECT_EQ(std::vector<std::string>(1, "ack"), up);
}

// ENet numbers unreliable packets in 16 bits: at 35 tics a second that is half an hour's play.
TEST_F(EnetPeers, UnreliablePacketsKeepArrivingPast65536)
{
    uint8_t b[1500];
    unsigned got = 0, last = 0;
    for (unsigned i = 0; i < 70000; i++)
    {
        EnetNetworkAdapter::sendUnreliable(peer1, &i, sizeof(i));
        if (i % 16)
            continue;
        for (size_t k = 0; k < all.size(); k++)
            while (all[k]->receivePacket(b, sizeof(b)) > 0)
                if (all[k] == &c1)
                {
                    memcpy(&last, b, sizeof(last));
                    got++;
                }
    }
    for (int i = 0; i < 40; i++)
        while (c1.receivePacket(b, sizeof(b)) > 0)
        {
            memcpy(&last, b, sizeof(last));
            got++;
        }
    EXPECT_GT(last, 69000u) << got << " arrived";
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

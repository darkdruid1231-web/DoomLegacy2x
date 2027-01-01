// Server discovery between two real LNetInterface instances on the loopback interface: the
// client pings, the server answers, the client queries and fills its server list.  Also a
// connect through the address in the list.
#include <gtest/gtest.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <chrono>
#include <thread>

#include "mserv.h"

#include "command.h"
#include "cvars.h"
#include "doomdef.h"
#include "g_game.h"
#include "n_interface.h"

namespace
{
const uint16_t PORT = 47725;

void Pump(LNetInterface &a, LNetInterface &b, int ms)
{
    for (int i = 0; i < ms / 10; i++)
    {
        a.Update();
        b.Update();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

class Discovery : public ::testing::Test
{
  protected:
    LNetInterface *server = nullptr, *client = nullptr;
    void SetUp() override
    {
        game.server = true;
        game.netgame = false;
        game.ClearPlayers();
        game.maxplayers = 32;
        cv_allownewplayers.Set(1);
        cv_maxplayers.Set(32);
        cv_servername.Set("Loopback test server");
        cv_servers[0].Set("127.0.0.1");
        cv_servers[1].Set("");
        cv_servers[2].Set("");
        server = new LNetInterface(Address(IPProtocol, Address::Any, PORT));
        server->game_port = PORT;
        server->SV_Open(false);
        client = new LNetInterface(Address(IPProtocol, Address::Any, 0));
        client->game_port = PORT;
        client->on_joined = [] {}; // the join itself is tested in test_join_engine_gtest
        client->ping_address = Address("127.0.0.1", PORT);
    }
    void TearDown() override
    {
        delete client;
        delete server;
    }
};
} // namespace

TEST_F(Discovery, ClientFindsTheServerAndItsInfo)
{
    client->CL_StartPinging(false);
    for (int i = 0; i < 300 && (client->serverlist.empty() || client->serverlist[0]->name.empty()); i++)
        Pump(*server, *client, 10);

    ASSERT_EQ(1u, client->serverlist.size()) << "the same server is reached by two addresses";
    serverinfo_t *s = client->serverlist[0];
    EXPECT_EQ("Loopback test server", s->name);
    EXPECT_EQ(LEGACY_VERSIONSTRING, s->versionstring);
    EXPECT_EQ(cv_maxplayers.value, s->maxplayers);
    EXPECT_EQ(Address("127.0.0.1", PORT), s->addr);
}

TEST_F(Discovery, NothingFoundWhenNoServerIsThere)
{
    delete server;
    server = new LNetInterface(Address(IPProtocol, Address::Any, 0)); // not open
    client->CL_StartPinging(false);
    Pump(*server, *client, 500);
    EXPECT_TRUE(client->serverlist.empty());
}

TEST_F(Discovery, GarbageOnThePortIsIgnored)
{
    // A ping whose version differs is ignored (n_interface.cpp PT_ServerPing)
    // -> reuse the normal client: make the server think the game version differs is not possible
    // here, so instead check that garbage on the port changes nothing.
    EnetNetworkAdapter *ad = client->adapter;
    ASSERT_NE(nullptr, ad);
    ASSERT_TRUE(ad->initializeClient());
    uint8_t junk[3] = {99, 1, 2};
    ad->sendInfoPacket(0x7F000001, PORT, junk, 3);
    ad->sendInfoPacket(0x7F000001, PORT, junk, 0);
    Pump(*server, *client, 100);
    EXPECT_TRUE(client->serverlist.empty());
}

TEST_F(Discovery, ListedServerCanBeConnectedTo)
{
    client->CL_StartPinging(false);
    for (int i = 0; i < 300 && (client->serverlist.empty() || client->serverlist[0]->name.empty()); i++)
        Pump(*server, *client, 10);
    ASSERT_FALSE(client->serverlist.empty());

    client->CL_Connect(client->serverlist[0]->addr);
    for (int i = 0; i < 300 && client->netstate != LNetInterface::CL_Connected; i++)
        Pump(*server, *client, 10);
    EXPECT_EQ(LNetInterface::CL_Connected, client->netstate);
}

// Internet search: the master server lists the server, nothing is found by LAN broadcast.
TEST_F(Discovery, InternetSearchPingsTheServersTheMasterLists)
{
    int ls = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    // any free port: a fixed one may be in use, not least by another test's connection
    a.sin_port = 0;
    ASSERT_EQ(0, bind(ls, (sockaddr *)&a, sizeof(a)));
    socklen_t length = sizeof(a);
    ASSERT_EQ(0, getsockname(ls, (sockaddr *)&a, &length));
    const std::string master_address = "127.0.0.1:" + std::to_string(ntohs(a.sin_port));
    listen(ls, 1);
    std::thread master([ls] {
        int c = accept(ls, nullptr, nullptr);
        uint8_t req[12];
        recv(c, req, sizeof(req), MSG_WAITALL);
        mserv::ServerEntry e = mserv::MakeRegistration("listed", PORT, 148, 18);
        e.header = "\x01";
        e.ip = "127.0.0.1";
        auto m = mserv::EncodeMsg(0, mserv::GET_SHORT_SERVER, mserv::EncodeServerEntry(e),
                                  mserv::SERVER_ENTRY_SIZE);
        send(c, m.data(), m.size(), 0);
        auto end = mserv::EncodeMsg(0, mserv::GET_SHORT_SERVER, std::vector<uint8_t>(), 0);
        send(c, end.data(), end.size(), 0);
        close(c);
    });
    cv_servers[0].Set(""); // no LAN search address
    cv_masterserver.Set(master_address.c_str());
    client->ping_address = Address("127.0.0.1", 47799); // nobody there

    client->CL_StartPinging(false, true);
    master.join();
    close(ls);
    for (int i = 0; i < 300 && (client->serverlist.empty() || client->serverlist[0]->name.empty()); i++)
        Pump(*server, *client, 10);
    ASSERT_EQ(1u, client->serverlist.size());
    EXPECT_EQ("Loopback test server", client->serverlist[0]->name);
}

// ---- exitgame (1x d_netcmd.c:1016 -> D_Quit_NetGame) ----
void Command_ExitGame_f();

TEST_F(Discovery, ExitGameOnAClientTellsTheServerAndGoesToTitle)
{
    client->CL_StartPinging(false);
    for (int i = 0; i < 300 && (client->serverlist.empty() || client->serverlist[0]->name.empty()); i++)
        Pump(*server, *client, 10);
    ASSERT_FALSE(client->serverlist.empty());
    client->CL_Connect(client->serverlist[0]->addr);
    for (int i = 0; i < 300 && (client->netstate != LNetInterface::CL_Connected || !server->adapter->getConnectedPeersCount()); i++)
        Pump(*server, *client, 10);
    ASSERT_EQ(LNetInterface::CL_Connected, client->netstate);
    ASSERT_EQ(1u, server->adapter->getConnectedPeersCount());

    game.net = client;
    game.netgame = true;
    game.server = false;
    game.state = GameInfo::GS_LEVEL;
    Command_ExitGame_f();

    EXPECT_EQ(GameInfo::GS_INTRO, game.state);
    EXPECT_TRUE(game.server) << "back to a stand-alone server";
    EXPECT_FALSE(game.netgame);
    EXPECT_EQ(nullptr, client->server_con);
    Pump(*server, *client, 300);
    EXPECT_EQ(0u, server->adapter->getConnectedPeersCount()) << "the server noticed the client leaving";
    game.net = nullptr;
}

TEST_F(Discovery, ExitGameOnTheServerSendsTheClientsHome)
{
    client->CL_StartPinging(false);
    for (int i = 0; i < 300 && (client->serverlist.empty() || client->serverlist[0]->name.empty()); i++)
        Pump(*server, *client, 10);
    ASSERT_FALSE(client->serverlist.empty());
    client->CL_Connect(client->serverlist[0]->addr);
    for (int i = 0; i < 300 && (client->netstate != LNetInterface::CL_Connected || !server->adapter->getConnectedPeersCount()); i++)
        Pump(*server, *client, 10);
    ASSERT_EQ(LNetInterface::CL_Connected, client->netstate);

    game.net = server;
    game.netgame = true;
    game.server = true;
    game.state = GameInfo::GS_LEVEL;
    Command_ExitGame_f();
    EXPECT_EQ(GameInfo::GS_INTRO, game.state);
    game.net = nullptr;

    for (int i = 0; i < 100 && client->server_con; i++)
        Pump(*server, *client, 10);
    EXPECT_EQ(nullptr, client->server_con) << "the client was told the server is shutting down";
    EXPECT_EQ(LNetInterface::SV_Unconnected, client->netstate);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

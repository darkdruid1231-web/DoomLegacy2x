// The join flow between a real server and a real client LNetInterface on the loopback
// interface: connect request, accept or refusal, per-client connections on the server,
// leaving, and the start of the game.  Server and client share the process's `game`, so the
// checks are on what each side's own state says.
#include <gtest/gtest.h>

#include <chrono>
#include <thread>

#include "command.h"
#include "cvars.h"
#include "doomdef.h"
#include "g_game.h"
#include "g_player.h"
#include "n_connection.h"
#include "n_interface.h"

void Command_ExitGame_f();

namespace
{
const uint16_t PORT = 47741;

class Join : public ::testing::Test
{
  protected:
    LNetInterface *server = nullptr, *client = nullptr;
    int joined = 0, started = 0;

    void Pump(int ms)
    {
        for (int i = 0; i < ms / 10; i++)
        {
            server->Update();
            client->Update();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    template <class F> bool Until(F f, int ms = 3000)
    {
        for (int i = 0; i < ms / 10 && !f(); i++)
            Pump(10);
        return f();
    }

    void SetUp() override
    {
        game.ClearPlayers();
        game.server = true;
        game.maxplayers = 32;
        game.netgame = false;
        game.state = GameInfo::GS_NULL;
        for (int i = 0; i < NUM_LOCALPLAYERS; i++)
        {
            LocalPlayers[i].info = NULL;
            LocalPlayers[i].pnumber = 0;
        }
        cv_allownewplayers.Set(1);
        cv_maxplayers.Set(32);
        LocalPlayers[0].name = "Joiner";

        server = new LNetInterface(Address(IPProtocol, Address::Any, PORT));
        server->game_port = PORT;
        server->SV_Open(true);
        client = new LNetInterface(Address(IPProtocol, Address::Any, 0));
        client->on_joined = [this] { joined++; };
        client->on_game_start = [this] { started++; };
    }
    void TearDown() override
    {
        delete client;
        delete server;
        game.ClearPlayers();
        game.net = nullptr;
    }
    void Connect()
    {
        client->CL_Connect(Address("127.0.0.1", PORT));
        game.server = true; // CL_Connect made it a client; both live here
    }
};
} // namespace

TEST_F(Join, ClientIsAcceptedAndGetsItsPlayerNumber)
{
    Connect();
    ASSERT_TRUE(Until([&] { return joined == 1; }));
    EXPECT_EQ(LNetInterface::CL_Connected, client->netstate);
    ASSERT_EQ(1u, server->client_con.size()) << "the server made a connection for the new peer";
    LConnection *c = server->client_con[0];
    ASSERT_EQ(1u, c->player.size());
    EXPECT_EQ("Joiner", c->player[0]->name);
    EXPECT_GT(c->player[0]->number, 0);
    EXPECT_EQ(c->player[0]->number, LocalPlayers[0].pnumber) << "the client learned its number";
    EXPECT_EQ(c, c->player[0]->connection);
}

TEST_F(Join, ClosedServerRefusesAndTheClientIsSentHome)
{
    cv_allownewplayers.Set(0);
    Connect();
    ASSERT_TRUE(Until([&] { return client->netstate == LNetInterface::SV_Unconnected; }));
    EXPECT_EQ(0, joined);
    EXPECT_TRUE(server->client_con.empty());
    EXPECT_EQ(nullptr, client->server_con);
    EXPECT_EQ(0u, game.Players.size()) << "a refused request leaves no players behind";
}

TEST_F(Join, FullServerRefuses)
{
    cv_maxplayers.Set(1);
    game.maxplayers = 1;
    game.AddPlayer(new PlayerInfo()); // somebody is already there
    Connect();
    ASSERT_TRUE(Until([&] { return client->netstate == LNetInterface::SV_Unconnected; }));
    EXPECT_EQ(0, joined);
    EXPECT_EQ(1u, game.Players.size());
}

TEST_F(Join, ClientLeavingFreesItsPlayers)
{
    Connect();
    ASSERT_TRUE(Until([&] { return joined == 1; }));
    int number = server->client_con[0]->player[0]->number;

    client->QuitNetGame(); // what exitgame does first, then the client forgets the server
    client->CL_Reset();
    ASSERT_TRUE(Until([&] { return server->client_con.empty(); }));
    ASSERT_EQ(1u, game.Players.count(number)) << "the game proper removes it at the next tic";
    EXPECT_EQ(PST_REMOVE, game.Players[number]->playerstate);
}

TEST_F(Join, ServerStartingAGameTellsTheClient)
{
    Connect();
    ASSERT_TRUE(Until([&] { return joined == 1; }));
    server->SV_SendGameStart();
    ASSERT_TRUE(Until([&] { return started == 1; }));
}

TEST_F(Join, TwoClientsBothGetIn)
{
    LNetInterface *c2 = new LNetInterface(Address(IPProtocol, Address::Any, 0));
    int joined2 = 0;
    c2->on_joined = [&] { joined2++; };
    Connect();
    c2->CL_Connect(Address("127.0.0.1", PORT));
    game.server = true;
    ASSERT_TRUE(Until([&] {
        c2->Update();
        return joined == 1 && joined2 == 1;
    }));
    EXPECT_EQ(2u, server->client_con.size());
    EXPECT_NE(server->client_con[0]->player[0]->number, server->client_con[1]->player[0]->number);
    delete c2;
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

// The join flow between a real server and a real client LNetInterface on the loopback
// interface: connect request, accept or refusal, per-client connections on the server,
// leaving, and the start of the game.  Server and client share the process's `game`, so the
// checks are on what each side's own state says.
#include <gtest/gtest.h>

#include <enet/enet.h>
#include <chrono>
#include <thread>

#include "command.h"
#include "cvars.h"
#include "doomdef.h"
#include "g_game.h"
#include "g_player.h"
#include "n_connection.h"
#include "i_system.h"
#include "n_interface.h"
#include "lnet.h"
#include <cstring>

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

        enet_initialize(); // Winsock start-up on Windows, a no-op elsewhere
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
        enet_deinitialize();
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

TEST_F(Join, ABusyStartupIsNotTheServersSilence)
{ // found with a real client: video and WAD start-up took longer than the 20 s connect timeout,
  // so the first Update gave up before it had serviced the link at all
    Connect();
    client->connect_started = unsigned(I_GetTime() - 30 * TICRATE); // began 30 s ago
    client->last_update = 0; // and Update was not called since
    ASSERT_TRUE(Until([&] { return joined == 1; }));
    EXPECT_EQ(LNetInterface::CL_Connected, client->netstate);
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

// The tests below run with the joined client's player known to both sides.
namespace
{
class Talk : public Join
{
  protected:
    std::vector<std::string> server_lines, client_lines;
    int number = 0;

    void SetUp() override
    {
        Join::SetUp();
        server->chat_hook = [this](const std::string &l) { server_lines.push_back(l); };
        client->chat_hook = [this](const std::string &l) { client_lines.push_back(l); };
        Connect();
        ASSERT_TRUE(Until([&] { return joined == 1; }));
        number = server->client_con[0]->player[0]->number;
        LocalPlayers[0].info = game.Players[number]; // the client's own player
    }
    void TearDown() override
    {
        LocalPlayers[0].info = NULL;
        Join::TearDown();
    }
};
} // namespace

TEST_F(Talk, ChatGoesThroughTheServerAndBackToTheSender)
{
    client->SendChat(number, 0, "hello");
    ASSERT_TRUE(Until([&] { return !client_lines.empty() && !server_lines.empty(); }));
    EXPECT_EQ("\3Joiner All: hello\n", client_lines[0]);
    EXPECT_EQ("\3Joiner All: hello\n", server_lines[0]);
}

TEST_F(Talk, AClientCannotSpeakForSomeoneElse)
{
    game.AddPlayer(new PlayerInfo()); // another player, number 2
    client->SendChat(2, 0, "forged");
    Pump(300);
    EXPECT_TRUE(server_lines.empty());
    EXPECT_TRUE(client_lines.empty());
}

TEST_F(Talk, ChatTooLongIsCut)
{
    client->SendChat(number, 0, std::string(1000, 'x').c_str());
    ASSERT_TRUE(Until([&] { return !server_lines.empty(); }));
    EXPECT_LT(server_lines[0].size(), 300u);
}

TEST_F(Talk, TheServerChatReachesTheClient)
{
    server->SendChat(number, 0, "from the host");
    ASSERT_TRUE(Until([&] { return !client_lines.empty(); }));
    EXPECT_EQ("\3Joiner All: from the host\n", client_lines[0]);
}

TEST_F(Talk, OptionsChangeTheNameOnTheServer)
{
    LocalPlayers[0].name = "Renamed";
    client->SendPlayerOptions(number, LocalPlayers[0]);
    ASSERT_TRUE(Until([&] { return game.Players[number]->name == "Renamed"; }));
}

TEST_F(Talk, OptionsForSomeoneElsesPlayerAreIgnored)
{
    PlayerInfo *other = new PlayerInfo();
    other->name = "Other";
    game.AddPlayer(other);
    LocalPlayers[0].name = "Hijack";
    client->SendPlayerOptions(other->number, LocalPlayers[0]);
    Pump(300);
    EXPECT_EQ("Other", other->name);
}

TEST_F(Talk, SuicideRequestIsCarriedOutForOwnPlayersOnly)
{
    std::vector<int> killed;
    server->on_suicide = [&](PlayerInfo *p) { killed.push_back(p->number); };
    client->RequestSuicide(number);
    client->RequestSuicide(number + 5);
    ASSERT_TRUE(Until([&] { return !killed.empty(); }));
    Pump(200);
    ASSERT_EQ(1u, killed.size());
    EXPECT_EQ(number, killed[0]);
}

TEST_F(Talk, KickEndsTheClientsConnection)
{
    PlayerInfo *p = server->client_con[0]->player[0];
    server->Kick(p);
    ASSERT_TRUE(Until([&] { return client->server_con == nullptr; }));
    ASSERT_TRUE(Until([&] { return server->client_con.empty(); }));
    EXPECT_EQ(nullptr, p->connection);
}

// The rpc encoders must send what they wrote, not the whole scratch buffer
// (BitStream::getNumBytes() counts the buffer's capacity).
TEST_F(Talk, RpcPacketsAreAsLongAsTheirContent)
{
    LConnection *c = server->client_con[0];
    c->rpcKick_s2c(1, "Go away");
    EXPECT_EQ(1u + 1u + 8u, c->last_sent_size); // type, pnum, string with its terminator
    c->rpcChat(0, 1, "hi");
    EXPECT_LT(c->last_sent_size, 16u);
    c->rpcMessage_s2c(0, "hello", 0, 0);
    EXPECT_LT(c->last_sent_size, 24u);
    c->rpcSendNetVar_s2c(3, "1");
    EXPECT_LT(c->last_sent_size, 16u);
    c->rpcPause(0, true);
    EXPECT_LE(c->last_sent_size, 3u);
}

// 1x Command_Kick sends KICK_MSG_GO_AWAY ("Go away", d_clisrv.c:3569, 3600): the kicked
// client must be told the reason the server gives.
TEST_F(Talk, KickTellsTheClientTheReason)
{
    PlayerInfo *p = server->client_con[0]->player[0];
    server->Kick(p, "Go away");
    ASSERT_TRUE(Until([&] { return client->server_con == nullptr; }));
    EXPECT_EQ("Go away", client->last_kick_reason);
}

TEST_F(Talk, KickWithoutReasonStillExplains)
{
    PlayerInfo *p = server->client_con[0]->player[0];
    server->Kick(p);
    ASSERT_TRUE(Until([&] { return client->server_con == nullptr; }));
    EXPECT_FALSE(client->last_kick_reason.empty());
}

TEST_F(Talk, PovRequestsDoNoHarmWithoutPawns)
{
    client->server_con->rpcRequestPOVchange_c2s(-1);
    client->server_con->rpcRequestPOVchange_c2s(99);
    Pump(200);
    EXPECT_EQ(1u, server->client_con.size());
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

// Joining a game that is already running: the server puts the new player into the map and tells
// the owner (there are no ghosts to wait for, 1x had the map already on the other side).
TEST_F(Talk, ServerTellsTheOwnerWhichMapItsPlayerEntered)
{
    std::vector<std::pair<int, int>> got;
    client->on_enter_map = [&](int p, int m) { got.push_back({p, m}); };
    game.state = GameInfo::GS_LEVEL; // the client is in the game
    server->SV_SendEnterMap(game.Players[number], 7);
    ASSERT_TRUE(Until([&] { return !got.empty(); }));
    EXPECT_EQ(number, got[0].first);
    EXPECT_EQ(7, got[0].second);
}

TEST_F(Talk, ClientNotYetInTheGameIgnoresEnterMap)
{ // a savegame on its way holds the player in its map already
    int calls = 0;
    client->on_enter_map = [&](int, int) { calls++; };
    game.state = GameInfo::GS_NULL;
    server->SV_SendEnterMap(game.Players[number], 7);
    Pump(300);
    EXPECT_EQ(0, calls);
}

TEST_F(Talk, EnterMapOnlyGoesToTheOwner)
{
    PlayerInfo *other = new PlayerInfo(); // a server side player without a connection
    game.AddPlayer(other);
    int calls = 0;
    client->on_enter_map = [&](int, int) { calls++; };
    game.state = GameInfo::GS_LEVEL;
    server->SV_SendEnterMap(other, 7);
    Pump(300);
    EXPECT_EQ(0, calls);
}

// Bots: the server makes them, the clients only hear about them through the roster.
TEST_F(Talk, BotsComeToTheClientThroughTheRoster)
{
    PlayerInfo *bot = new PlayerInfo();
    bot->name = "Robo";
    bot->bot = true;
    bot->options.color = 5;
    bot->options.skin = 1;
    ASSERT_TRUE(game.AddPlayer(bot));
    int n = bot->number;

    server->SV_SendRoster();
    game.Players.erase(n); // so that the client has to make its own player for it
    ASSERT_TRUE(Until([&] { return game.Players.count(n) != 0; }));

    PlayerInfo *seen = game.Players[n];
    EXPECT_NE(bot, seen);
    EXPECT_TRUE(seen->bot);
    EXPECT_EQ("Robo", seen->name);
    EXPECT_EQ(5, seen->options.color);
    EXPECT_EQ(1, seen->options.skin);
    EXPECT_FALSE(game.Players[number]->bot) << "a human is not a bot";
    delete bot;
}

TEST_F(Talk, ABotNeedsNoLocalPlayerOnTheClient)
{
    PlayerInfo *bot = new PlayerInfo();
    bot->bot = true;
    ASSERT_TRUE(game.AddPlayer(bot));
    int n = bot->number;
    server->SV_SendRoster();
    game.Players.erase(n);
    ASSERT_TRUE(Until([&] { return game.Players.count(n) != 0; }));
    for (int i = 0; i < NUM_LOCALPLAYERS; i++)
        EXPECT_NE(game.Players[n], LocalPlayers[i].info);
    delete bot;
}

namespace
{
void SendChat(LConnection &c, const char *msg)
{
    uint8_t raw[128];
    lnet::BitStream w(raw, sizeof(raw));
    w.write(int8_t(1));
    w.write(int8_t(0));
    w.writeString(msg);
    size_t n = (w.getWrittenBits() + 7) / 8;
    lnet::BitStream r(raw, n);
    c.handlePacket(PKT_CHAT, &r);
}
} // namespace

TEST(RateLimit, ChatIsPerConnection)
{
    game.tic = 5000;
    LConnection a, b;

    SendChat(a, "one");
    EXPECT_FALSE(a.last_action_limited);
    SendChat(a, "two");
    EXPECT_TRUE(a.last_action_limited);
    SendChat(b, "other");
    EXPECT_FALSE(b.last_action_limited);

    game.tic = 5000 + 8;
    SendChat(a, "later");
    EXPECT_FALSE(a.last_action_limited);
}

TEST(OptionsPacket, CopiesWrittenPayloadNotTheCursor)
{
    LConnection c;
    uint8_t raw[64];
    memset(raw, 0xAB, sizeof(raw));
    lnet::BitStream bs(raw, sizeof(raw));
    bs.write(uint32_t(0x11223344));
    bs.setBitPosition(8); // old code used this cursor as the payload length
    c.rpcSendOptions_c2s(3, &bs);
    EXPECT_EQ(size_t(6), c.last_sent_size);
    EXPECT_EQ(size_t(8), bs.getBitPosition()); // the caller's cursor is left alone
}

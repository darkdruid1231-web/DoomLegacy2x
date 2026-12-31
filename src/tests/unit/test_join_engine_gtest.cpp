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
#include "g_pawn.h"
#include <cstring>
#include <functional>
#include <set>

void Command_ExitGame_f();

void Command_CheatGod_f();
void Command_CheatNoClip_f();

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

TEST(RateLimit, TruncatedChatIsNotDeliveredOrCharged)
{
    game.tic = 8000;
    LConnection a;
    uint8_t raw[4] = {1, 0, 'h', 'i'}; // from, to, "hi" with no NUL
    lnet::BitStream cut(raw, sizeof(raw));
    a.handlePacket(PKT_CHAT, &cut);
    EXPECT_TRUE(a.last_decode_failed);
    EXPECT_FALSE(a.last_action_limited);

    uint8_t ok[16];
    lnet::BitStream w(ok, sizeof(ok));
    w.write(int8_t(1));
    w.write(int8_t(0));
    w.writeString("hi");
    lnet::BitStream whole(ok, (w.getBitPosition() + 7) / 8);
    a.handlePacket(PKT_CHAT, &whole);
    EXPECT_FALSE(a.last_decode_failed);
    EXPECT_FALSE(a.last_action_limited);
}

TEST(RpcDecode, ShortPacketsAreRejected)
{
    LConnection c; // client side: kick, message and netvar are read here
    uint8_t one[1] = {3};
    lnet::BitStream kick(one, 1);
    c.handlePacket(PKT_KICK_S2C, &kick);
    EXPECT_TRUE(c.last_decode_failed);

    uint8_t id[2] = {1, 0}; // netvar id, no string
    lnet::BitStream nv(id, 2);
    c.handlePacket(PKT_NETVAR_S2C, &nv);
    EXPECT_TRUE(c.last_decode_failed);

    lnet::BitStream msg(one, 1);
    c.handlePacket(PKT_MESSAGE_S2C, &msg);
    EXPECT_TRUE(c.last_decode_failed);

    uint8_t few[4] = {};
    lnet::BitStream tic(few, sizeof(few));
    c.handlePacket(PKT_TICCMD_C2S, &tic);
    EXPECT_TRUE(c.last_decode_failed);

    lnet::BitStream server_tic(few, 2);
    c.handlePacket(PKT_TIC_S2C, &server_tic);
    EXPECT_TRUE(c.last_decode_failed);

    lnet::BitStream pause(one, 1); // player number, no flag bit
    c.handlePacket(PKT_PAUSE, &pause);
    EXPECT_TRUE(c.last_decode_failed);
}

TEST(PlayerOptionsWire, RoundTripAndACutOffTail)
{
    PlayerOptions a("Alpha");
    a.color = 4;
    a.skin = 2;
    a.side = sides::RED;
    a.messagefilter = 1;
    uint8_t buf[256];
    lnet::BitStream w(buf, sizeof(buf));
    a.Write(&w);
    lnet::BitStream r(buf, (w.getBitPosition() + 7) / 8);
    PlayerOptions b;
    ASSERT_TRUE(b.Read(&r));
    EXPECT_EQ("Alpha", b.name);
    EXPECT_EQ(4, b.color);
    EXPECT_EQ(2, b.skin);
    EXPECT_EQ(int(sides::RED), b.side);
    EXPECT_EQ(1, b.messagefilter);

    uint8_t shortb[4] = {'A', 0}; // name only
    lnet::BitStream bad(shortb, 2);
    PlayerOptions d;
    EXPECT_FALSE(d.Read(&bad));

    PlayerOptions longname(std::string(40, 'Z'));
    lnet::BitStream w2(buf, sizeof(buf));
    longname.Write(&w2);
    lnet::BitStream r2(buf, (w2.getBitPosition() + 7) / 8);
    EXPECT_FALSE(d.Read(&r2));
}

// A lockstep client's body turns a round trip after the mouse does.  Its own screen must not wait.
TEST(NetView, TheScreenTurnsAtOnceOnlyThroughOurOwnLivingBody)
{
    PlayerInfo pi;
    PlayerPawn body, other;
    pi.pawn = &body;
    body.health = 100;
    LocalPlayerInfo &lp = LocalPlayers[0];
    PlayerInfo *old = lp.info;
    lp.info = &pi;
    lp.view_valid = true;
    lp.view_yaw = short(0x8000); // a half turn
    lp.view_pitch = -256;

    angle_t yaw = 1, pitch = 1;
    ASSERT_TRUE(LocalView(&pi, &body, yaw, pitch));
    EXPECT_EQ(angle_t(0x80000000u), yaw);
    EXPECT_EQ(angle_t(0xff000000u), pitch);

    EXPECT_FALSE(LocalView(&pi, &other, yaw, pitch)) << "a camera";
    body.health = 0;
    EXPECT_FALSE(LocalView(&pi, &body, yaw, pitch)) << "dead: the game turns us to the killer";
    body.health = 100;
    lp.view_valid = false;
    EXPECT_FALSE(LocalView(&pi, &body, yaw, pitch)) << "teleported, or not a client";
    lp.view_valid = true;
    lp.info = NULL;
    EXPECT_FALSE(LocalView(&pi, &body, yaw, pitch)) << "someone else's screen";

    lp.info = old;
    lp.view_valid = false;
    pi.pawn = NULL;
}

// 1x refuses cheats once there is anyone else (m_cheat.c:491,505,575).  Here they would also
// change this machine's game only.
TEST(NetCheats, AreRefusedInANetGame)
{
    PlayerInfo pi;
    PlayerPawn body;
    pi.pawn = &body;
    body.health = 100;
    body.cheats = 0;
    PlayerInfo *old = com_player;
    const bool server = game.server, netgame = game.netgame;
    com_player = &pi;
    game.server = true;

    game.netgame = true;
    Command_CheatGod_f();
    Command_CheatNoClip_f();
    EXPECT_EQ(0, body.cheats);

    game.netgame = false;
    Command_CheatGod_f();
    EXPECT_NE(0, body.cheats) << "playing alone they still work";

    pi.pawn = NULL;
    com_player = old;
    game.server = server;
    game.netgame = netgame;
}

TEST(JoinDecode, AShortRequestAddsNobody)
{
    game.ClearPlayers();
    cv_allownewplayers.Set(1);
    cv_maxplayers.Set(32);
    game.maxplayers = 32;

    LConnection c;
    uint8_t buf[128];
    lnet::BitStream w(buf, sizeof(buf));
    w.write(LEGACY_VERSION);
    w.writeString(NetVersionString().c_str());
    w.write(unsigned(1)); // one player, and then the packet ends
    lnet::BitStream r(buf, (w.getBitPosition() + 7) / 8);
    const char *err = "";
    EXPECT_FALSE(c.readConnectRequest(&r, &err));
    EXPECT_TRUE(game.Players.empty());
    EXPECT_TRUE(c.player.empty());
}

// a build from before the tic stream has the same game version, but cannot follow it
TEST(JoinDecode, ABuildWithAnotherNetworkFormatIsRefused)
{
    game.ClearPlayers();
    LConnection c;
    uint8_t buf[128];
    lnet::BitStream w(buf, sizeof(buf));
    w.write(LEGACY_VERSION);
    w.writeString(LEGACY_VERSIONSTRING);
    w.write(unsigned(1));
    lnet::BitStream r(buf, (w.getBitPosition() + 7) / 8);
    const char *err = "";
    EXPECT_FALSE(c.readConnectRequest(&r, &err));
    EXPECT_NE(nullptr, strstr(err, "same build")) << err;
    EXPECT_TRUE(game.Players.empty());
}

TEST_F(Join, AShortRosterDoesNotDropTheOtherPlayers)
{
    PlayerInfo *keep = new PlayerInfo();
    keep->name = "Keep";
    ASSERT_TRUE(game.AddPlayer(keep));
    keep->playerstate = PST_INMAP;
    uint8_t raw[3] = {1, 9, 'Z'}; // one entry, player 9, name with no NUL
    lnet::BitStream s(raw, sizeof(raw));
    client->CL_HandleRoster(&s);
    EXPECT_EQ(PST_INMAP, keep->playerstate);
    EXPECT_EQ("Keep", keep->name);
    EXPECT_EQ(1u, game.Players.size());
}

// One server and three clients on loopback. One server Update has to take a ticcmd from
// each of them; chat, options, suicide and a viewpoint change follow. Disconnecting the
// third and putting that slot back the way a savegame load does (no connection, still in
// the map) lets the same player number come back even when the server is full.
TEST(ThreeClients, JoinPlayAndRejoinOverENet)
{
    const uint16_t port = 47751;
    const char *names[3] = {"Alpha", "Bravo", "Charlie"};
    game.ClearPlayers();
    game.server = true;
    game.maxplayers = 32;
    game.netgame = false;
    game.state = GameInfo::GS_NULL;
    game.tic = 10000;
    for (int i = 0; i < NUM_LOCALPLAYERS; i++)
    {
        LocalPlayers[i].info = NULL;
        LocalPlayers[i].pnumber = 0;
    }
    cv_allownewplayers.Set(1);
    cv_maxplayers.Set(32);
    cv_hiddenplayers.Set(0);

    ASSERT_EQ(0, enet_initialize());
    LNetInterface *server = new LNetInterface(Address(IPProtocol, Address::Any, port));
    server->game_port = port;
    server->SV_Open(true);

    struct Cl
    {
        LNetInterface *net = nullptr;
        int joined = 0;
        int number = 0;
        PlayerInfo *pi = nullptr;
    } cl[3];

    auto pump = [&](int ms) {
        for (int i = 0; i < ms / 10; i++)
        {
            server->Update();
            for (int k = 0; k < 3; k++)
                if (cl[k].net)
                    cl[k].net->Update();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    };
    auto until = [&](const std::function<bool()> &pred, int ms) {
        for (int i = 0; i < ms / 10 && !pred(); i++)
            pump(10);
        return pred();
    };

    for (int k = 0; k < 3; k++)
    {
        cl[k].net = new LNetInterface(Address(IPProtocol, Address::Any, 0));
        cl[k].net->on_joined = [&cl, k] { cl[k].joined++; };
        LocalPlayers[0].name = names[k];
        cl[k].net->CL_Connect(Address("127.0.0.1", port));
        game.server = true;
        ASSERT_TRUE(until([&] { return cl[k].joined == 1; }, 4000)) << names[k];
        ASSERT_EQ(size_t(k + 1), server->client_con.size());
        cl[k].pi = server->client_con[k]->player[0];
        cl[k].number = cl[k].pi->number;
        EXPECT_EQ(names[k], cl[k].pi->name);
    }
    EXPECT_NE(cl[0].number, cl[1].number);
    EXPECT_NE(cl[1].number, cl[2].number);
    EXPECT_EQ(3u, game.Players.size());

    // Three ticcmds are queued, then the server reads the socket once.
    for (int k = 0; k < 3; k++)
        cl[k].pi->pendingCmds.Clear();
    for (int k = 0; k < 3; k++)
    {
        ticcmd_t cmd;
        cmd.Clear();
        cmd.forward = char(10 + k);
        cl[k].net->server_con->rpcTiccmd_c2s(cl[k].number, &cmd, 1);
        cl[k].net->adapter->flush();
    }
    for (int k = 0; k < 3; k++)
        cl[k].net->Update();
    server->Update();
    for (int k = 0; k < 3; k++)
    {
        ticcmd_t got;
        EXPECT_TRUE(cl[k].pi->pendingCmds.Take(got)) << names[k];
        EXPECT_EQ(char(10 + k), got.forward);
    }

    std::vector<std::string> said;
    server->chat_hook = [&](const std::string &l) { said.push_back(l); };
    LocalPlayers[0].info = cl[0].pi; // the host has to be someone, or the line is not shown
    for (int k = 0; k < 3; k++)
        cl[k].net->SendChat(cl[k].number, 0, names[k]);
    ASSERT_TRUE(until([&] { return said.size() >= 3; }, 3000));
    std::set<std::string> got(said.begin(), said.end());
    EXPECT_TRUE(got.count("\3Alpha All: Alpha\n"));
    EXPECT_TRUE(got.count("\3Bravo All: Bravo\n"));
    EXPECT_TRUE(got.count("\3Charlie All: Charlie\n"));

    for (int k = 0; k < 3; k++)
    {
        PlayerOptions o(std::string(names[k]) + "2");
        uint8_t raw[256];
        lnet::BitStream bs(raw, sizeof(raw));
        o.Write(&bs);
        cl[k].net->server_con->rpcSendOptions_c2s(cl[k].number, &bs);
        cl[k].net->adapter->flush();
    }
    ASSERT_TRUE(until(
        [&] {
            return cl[0].pi->name == "Alpha2" && cl[1].pi->name == "Bravo2" && cl[2].pi->name == "Charlie2";
        },
        3000));

    std::vector<int> killed;
    server->on_suicide = [&](PlayerInfo *p) { killed.push_back(p->number); };
    for (int k = 0; k < 3; k++)
    {
        cl[k].net->RequestSuicide(cl[k].number);
        cl[k].net->adapter->flush();
    }
    ASSERT_TRUE(until([&] { return killed.size() >= 3; }, 3000));
    EXPECT_EQ(3u, std::set<int>(killed.begin(), killed.end()).size());

    PlayerPawn *body[3];
    for (int k = 0; k < 3; k++)
    {
        body[k] = new PlayerPawn();
        cl[k].pi->pawn = body[k];
        cl[k].pi->pov = body[k];
        body[k]->player = cl[k].pi;
    }
    cl[0].net->server_con->rpcRequestPOVchange_c2s(cl[1].number);
    cl[0].net->adapter->flush();
    ASSERT_TRUE(until([&] { return cl[0].pi->pov == body[1]; }, 3000));

    // Charlie leaves. The slot stays allocated (PST_REMOVE) until a tic removes it.
    PlayerInfo *charlie = cl[2].pi;
    int charlie_num = cl[2].number;
    cl[2].net->QuitNetGame();
    cl[2].net->CL_Reset();
    ASSERT_TRUE(until([&] { return server->client_con.size() == 2; }, 3000));
    EXPECT_EQ(PST_REMOVE, charlie->playerstate);
    EXPECT_EQ(nullptr, charlie->connection);

    // A loaded save keeps that player in the map with no connection. The server is full
    // (three names, max three), so a new player would be refused. The same name comes back
    // into the same slot.
    charlie->playerstate = PST_INMAP;
    LocalPlayers[0].info = NULL;
    // CheckJoin reads the cvar. Set() would also try to broadcast it, and this test's server
    // is not game.net.
    game.maxplayers = 3;
    cv_maxplayers.value = 3;
    LocalPlayers[0].name = charlie->name;
    int rejoined = 0;
    cl[2].net->on_joined = [&] { rejoined++; };
    cl[2].net->CL_Connect(Address("127.0.0.1", port));
    game.server = true;
    ASSERT_TRUE(until([&] { return rejoined == 1; }, 4000));
    ASSERT_EQ(3u, server->client_con.size());
    EXPECT_EQ(3u, game.Players.size());
    PlayerInfo *back = nullptr;
    for (size_t i = 0; i < server->client_con.size(); i++)
        for (size_t j = 0; j < server->client_con[i]->player.size(); j++)
            if (server->client_con[i]->player[j]->number == charlie_num)
                back = server->client_con[i]->player[j];
    EXPECT_EQ(charlie, back);
    EXPECT_EQ(charlie_num, charlie->number);
    EXPECT_EQ("Charlie2", charlie->name);

    LocalPlayers[0].info = NULL;
    for (int k = 0; k < 3; k++)
        delete cl[k].net;
    delete server;
    enet_deinitialize();
    game.ClearPlayers();
    game.net = nullptr;
}

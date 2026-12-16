// Tests for netwait: the rules of 1x D_WaitPlayer_* (d_clisrv.c 2725-2900) and WI_Draw_wait
// (wi_stuff.c 1064).
#include <gtest/gtest.h>
#include "netwait.h"

using namespace netwait;
static const int TIC = 35;

TEST(NetWaitBegin, ServerTakesTheCvars)
{ // d_clisrv.c:2782
    State s = Begin(true, true, 3, 10, TIC);
    EXPECT_EQ(3, s.wait_netplayer);
    EXPECT_EQ(350, s.wait_tics);
}

TEST(NetWaitBegin, ClientWaitsUntilTold)
{ // d_clisrv.c:2788
    State s = Begin(true, false, 3, 10, TIC);
    EXPECT_EQ(99, s.wait_netplayer);
    EXPECT_EQ(0, s.wait_tics);
}

TEST(NetWaitBegin, SinglePlayerDoesNotWait)
{ // d_clisrv.c:2796
    State s = Begin(false, true, 3, 10, TIC);
    EXPECT_EQ(0, s.wait_netplayer);
    EXPECT_EQ(0, s.wait_tics);
    EXPECT_TRUE(Tick(s, true, 0, 0).start);
}

TEST(NetWaitCvars, Limits)
{ // m_menu.c: 0..32 and 0..244
    EXPECT_EQ(0, ClampPlayers(-1));
    EXPECT_EQ(32, ClampPlayers(33));
    EXPECT_EQ(0, ClampTimeout(-5));
    EXPECT_EQ(244, ClampTimeout(300));
}

TEST(NetWaitTick, WaitsForPlayerCount)
{
    State s = Begin(true, true, 2, 0, TIC);
    EXPECT_FALSE(Tick(s, true, 1, 1).start);
    EXPECT_FALSE(Tick(s, true, 1, 1).start);
    TickResult r = Tick(s, true, 2, 2);
    EXPECT_TRUE(r.start);
    EXPECT_TRUE(r.send_update) << "everybody must be told to stop (d_clisrv.c:2860)";
}

TEST(NetWaitTick, PlayersNotNodesDecide)
{ // a node may carry two (split-screen) players: d_clisrv.c:2813
    State s = Begin(true, true, 2, 0, TIC);
    EXPECT_TRUE(Tick(s, true, 1, 2).start);
}

TEST(NetWaitTick, NoTimeoutWaitsForever)
{
    State s = Begin(true, true, 2, 0, TIC);
    for (int i = 0; i < 100000; i++)
        ASSERT_FALSE(Tick(s, true, 1, 1).start);
    EXPECT_EQ(0, s.wait_tics);
}

TEST(NetWaitTick, TimeoutCountsDownToOneThenStarts)
{ // d_clisrv.c:2822 and 2845: timeout at 1
    State s = Begin(true, true, 2, 1, TIC); // 35 tics
    int n = 0;
    while (!Tick(s, true, 1, 1).start)
    {
        ASSERT_LT(++n, 100);
    }
    EXPECT_EQ(1, s.wait_tics);
    EXPECT_EQ(33, n) << "35 -> 1 takes 34 decrements; the call that reaches 1 already starts (2822+2845)";
}

TEST(NetWaitTick, TimeoutOnlyWhenNoPlayersWanted)
{ // wait_players 0: d_clisrv.c:2851, start when the timer has run out
    State s = Begin(true, true, 0, 1, TIC);
    EXPECT_FALSE(Tick(s, true, 5, 5).start) << "players present do not end a timeout-only wait";
    int n = 1;
    while (!Tick(s, true, 0, 0).start)
        ASSERT_LT(++n, 100);
    EXPECT_EQ(33, n);
}

TEST(NetWaitTick, UpdatesEveryFifthTic)
{ // d_clisrv.c:2829
    State s = Begin(true, true, 4, 0, TIC);
    int sent = 0;
    for (int i = 1; i <= 20; i++)
        if (Tick(s, true, 1, 1).send_update)
        {
            sent++;
            EXPECT_EQ(0, i % 5);
        }
    EXPECT_EQ(4, sent);
}

TEST(NetWaitTick, ClientStartsFromServerUpdate)
{ // clients run the same tests on what the server told them (d_clisrv.c:2844)
    State s = Begin(true, false, 2, 0, TIC);
    EXPECT_FALSE(Tick(s, false, 0, 0).start);
    uint8_t buf[PACKET_SIZE];
    State srv;
    srv.num_netplayer = 2;
    srv.wait_netplayer = 2;
    Encode(srv, 0, buf, sizeof(buf));
    int pr;
    ASSERT_TRUE(Decode(buf, sizeof(buf), s, pr));
    TickResult r = Tick(s, false, 0, 0);
    EXPECT_TRUE(r.start);
    EXPECT_FALSE(r.send_update) << "clients never send";
}

TEST(NetWaitTick, ClientStartsWhenServerPressedStart)
{ // 's' on the server zeroes wait_netplayer and the tics: 2866
    State srv = Begin(true, true, 4, 0, TIC);
    EXPECT_EQ(RESP_START, HandleKey(srv, 's', true, false, false));
    uint8_t buf[PACKET_SIZE];
    Encode(srv, 7, buf, sizeof(buf));
    State cl = Begin(true, false, 4, 0, TIC);
    int pr = 0;
    ASSERT_TRUE(Decode(buf, sizeof(buf), cl, pr));
    EXPECT_EQ(7, pr);
    EXPECT_TRUE(Tick(cl, false, 0, 0).start);
}

TEST(NetWaitKeys, StartIsServerOnly)
{
    State s = Begin(true, false, 2, 0, TIC);
    EXPECT_EQ(RESP_NONE, HandleKey(s, 's', false, false, false));
    EXPECT_EQ(99, s.wait_netplayer);
}

TEST(NetWaitKeys, PauseKeyCountsAsStart)
{ // d_clisrv.c:2866
    State s = Begin(true, true, 4, 9, TIC);
    EXPECT_EQ(RESP_START, HandleKey(s, 12345, true, false, true));
    EXPECT_EQ(0, s.wait_netplayer);
    EXPECT_EQ(0, s.wait_tics);
}

TEST(NetWaitKeys, QuitNotOnDedicated)
{ // d_clisrv.c:2880
    State s = Begin(true, true, 2, 0, TIC);
    EXPECT_EQ(RESP_QUIT, HandleKey(s, 'q', true, false, false));
    EXPECT_EQ(RESP_QUIT, HandleKey(s, 27, true, false, false));
    EXPECT_EQ(RESP_NONE, HandleKey(s, 'q', true, true, false));
}

TEST(NetWaitKeys, EnterDoesNotStart)
{ // the comment at d_clisrv.c:2866: users press ENTER often
    State s = Begin(true, true, 2, 0, TIC);
    EXPECT_EQ(RESP_NONE, HandleKey(s, 13, true, false, false));
    EXPECT_EQ(2, s.wait_netplayer);
}

TEST(NetWaitMessage, ServerWaitingForPlayers)
{ // wi_stuff.c:1073
    State s;
    s.num_netplayer = 1;
    s.wait_netplayer = 2;
    s.num_netnodes = 1;
    s.wait_tics = 350;
    Text t = Message(s, true, TIC);
    EXPECT_EQ("WAIT PLAYERS  1/ 2 : NODES  1 : TIMEOUT   10", t.line1);
    EXPECT_EQ(" s = start now,  q = escape", t.line2);
    EXPECT_EQ(38, t.length);
    EXPECT_EQ(2, t.lines);
}

TEST(NetWaitMessage, ClientHasNoKeysLine)
{
    State s;
    s.wait_netplayer = 2;
    Text t = Message(s, false, TIC);
    EXPECT_TRUE(t.line2.empty());
    EXPECT_EQ(1, t.lines);
}

TEST(NetWaitMessage, TimerOnly)
{ // wi_stuff.c:1082
    State s;
    s.wait_tics = 350;
    Text t = Message(s, true, TIC);
    EXPECT_EQ("START IN   10", t.line1);
    EXPECT_EQ(18, t.length);
    EXPECT_TRUE(t.line2.empty());
}

TEST(NetWaitPacket, RoundTrip)
{
    State s;
    s.num_netplayer = 3;
    s.wait_netplayer = 8;
    s.wait_tics = 8540;
    uint8_t buf[PACKET_SIZE];
    ASSERT_EQ(PACKET_SIZE, Encode(s, 200, buf, sizeof(buf)));
    State d;
    int pr = 0;
    ASSERT_TRUE(Decode(buf, sizeof(buf), d, pr));
    EXPECT_EQ(3, d.num_netplayer);
    EXPECT_EQ(8, d.wait_netplayer);
    EXPECT_EQ(8540, d.wait_tics);
    EXPECT_EQ(200, pr);
}

TEST(NetWaitPacket, ShortPacketsAreRejected)
{
    uint8_t buf[PACKET_SIZE] = {};
    State d;
    int pr;
    for (size_t n = 0; n < PACKET_SIZE; n++)
        EXPECT_FALSE(Decode(buf, n, d, pr));
    EXPECT_EQ(0u, Encode(d, 0, buf, PACKET_SIZE - 1));
}


// A joiner that gets no savegame waits for the server's PKT_GAME_START (1x CLM_wait_game_start,
// d_clisrv.c, box "Wait Game Start"); it must never start by itself.
TEST(NetWaitJoiner, NeverStartsByItself)
{
    State s = BeginJoinerWait();
    for (int i = 0; i < 1000; i++)
        EXPECT_FALSE(Tick(s, false, 0, 0).start);
}

TEST(NetWaitJoiner, DefaultClientStateWouldStartAtOnce)
{
    // documents why the joiner state is needed: an untouched State starts on the first tic
    State s;
    EXPECT_TRUE(Tick(s, false, 0, 0).start);
}

TEST(NetWaitJoiner, ShowsAVisibleMessageAndCanBeEscaped)
{
    State s = BeginJoinerWait();
    Text t = Message(s, false, 35);
    EXPECT_NE(std::string::npos, t.line1.find("WAIT"));
    EXPECT_NE(std::string::npos, t.line1.find("GAME"));
    EXPECT_EQ(RESP_QUIT, HandleKey(s, 27, false, false, false));
}

TEST(NetWaitJoiner, ServerUpdatesDoNotMakeItStart)
{
    State s = BeginJoinerWait();
    s.wait_netplayer = 0; // a PKT_NETWAIT from a server that already stopped waiting
    s.wait_tics = 0;
    EXPECT_FALSE(Tick(s, false, 0, 0).start);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

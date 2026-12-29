// The server's tics travel unreliably, each packet repeating all the client has not yet had, so
// that a lost packet costs nothing.  Events stay reliable and say which tic they come after.
#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "ticstream.h"

using namespace ticstream;

static Bytes B(const std::string &s)
{
    return Bytes(s.begin(), s.end());
}

/// everything the client can do now, as "t:<tic>" and "e:<event>"
static std::string Drained(Receiver &r)
{
    std::string out;
    Item i;
    while (r.Next(i))
        out += (i.is_tic ? "t:" : "e:") + std::string(i.data.begin(), i.data.end()) + " ";
    return out;
}

static Bytes Send(const Sender &s, uint32_t ack, size_t max = 8192,
                  const Barriers &events = Barriers())
{
    Bytes out;
    EXPECT_TRUE(s.Packet(ack, events, max, out));
    return out;
}

static bool Add(Receiver &r, const Bytes &p)
{
    return r.Add(p.data(), p.size());
}

TEST(TicStream, TicsRunInOrderAndOnce)
{
    Sender s;
    Receiver r;
    r.Start(0);
    s.Push(B("a"));
    Bytes first = Send(s, 0);
    s.Push(B("b"));
    Bytes both = Send(s, 0);
    EXPECT_TRUE(Add(r, first));
    EXPECT_EQ("t:a ", Drained(r));
    EXPECT_TRUE(Add(r, both));
    EXPECT_EQ("t:b ", Drained(r));
    EXPECT_TRUE(Add(r, both));
    EXPECT_EQ("", Drained(r));
    EXPECT_EQ(2u, r.Received());
}

TEST(TicStream, ALostPacketIsMadeGoodByTheNext)
{
    Sender s;
    Receiver r;
    r.Start(0);
    s.Push(B("a"));
    Send(s, 0); // lost
    s.Push(B("b"));
    Add(r, Send(s, 0));
    EXPECT_EQ("t:a t:b ", Drained(r));
}

TEST(TicStream, WhatIsAcknowledgedIsNotSentAgain)
{
    Sender s;
    s.Push(B("a"));
    s.Push(B("b"));
    Receiver r;
    r.Start(1);
    Add(r, Send(s, 1));
    EXPECT_EQ("t:b ", Drained(r));
    Bytes out;
    EXPECT_FALSE(s.Packet(2, Barriers(), 8192, out)) << "nothing left";
}

TEST(TicStream, ABigBacklogGoesOldestFirst)
{
    Sender s;
    for (int i = 0; i < 10; i++)
        s.Push(Bytes(100, uint8_t('0' + i)));
    Receiver r;
    r.Start(0);
    Add(r, Send(s, 0, 350));
    EXPECT_EQ(3u, r.Received());
    Add(r, Send(s, 3, 50)); // always at least one
    EXPECT_EQ(4u, r.Received());
}

TEST(TicStream, AnEventWaitsForItsTic)
{
    Sender s;
    Receiver r;
    r.Start(0);
    s.Push(B("a"));
    Send(s, 0); // lost
    EXPECT_TRUE(r.Hold(1, 7, B("kick"))) << "it arrives before tic 1 does";
    EXPECT_EQ("", Drained(r));
    s.Push(B("b"));
    Add(r, Send(s, 0));
    EXPECT_EQ("t:a e:kick t:b ", Drained(r));
}

TEST(TicStream, AnEventThatIsDueIsNotHeld)
{
    Receiver r;
    EXPECT_FALSE(r.Hold(5, 7, B("x"))) << "no stream yet";
    r.Start(5);
    EXPECT_FALSE(r.Hold(5, 7, B("x")));
}

TEST(TicStream, EventsKeepTheirOrder)
{
    Sender s;
    Receiver r;
    r.Start(0);
    r.Hold(1, 1, B("x"));
    r.Hold(1, 2, B("y"));
    s.Push(B("a"));
    Add(r, Send(s, 0));
    EXPECT_EQ("t:a e:x e:y ", Drained(r));
}

// joining: what comes after the savegame's marker waits until it has loaded
TEST(TicStream, PausedKeepsEverything)
{
    Sender s;
    s.Push(B("a"));
    Receiver r;
    r.Start(1);
    r.Pause(true);
    EXPECT_TRUE(r.Hold(1, 7, B("roster")));
    s.Push(B("b"));
    Add(r, Send(s, 1));
    EXPECT_EQ("", Drained(r));
    EXPECT_EQ(2u, r.Received()) << "had, so not to be sent again";
    r.Pause(false);
    EXPECT_EQ("e:roster t:b ", Drained(r));
}

TEST(TicStream, StartingAgainForgetsWhatWasWaiting)
{
    Sender s;
    s.Push(B("a"));
    Receiver r;
    r.Start(0);
    r.Hold(9, 7, B("old"));
    Add(r, Send(s, 0));
    r.Start(1);
    EXPECT_EQ("", Drained(r));
}

TEST(TicStream, ADamagedPacketIsRefused)
{
    Sender s;
    s.Push(B("abcdef"));
    Bytes p = Send(s, 0);
    Receiver r;
    r.Start(0);
    for (size_t n = 0; n < p.size(); n++)
        EXPECT_FALSE(r.Add(p.data(), n)) << n;
    EXPECT_EQ("", Drained(r));
}

/// the server sends an event now, between the last tic and the next
static void Event(const Sender &s, Barriers &sent)
{
    sent.Add(s.Head());
}

/// an event arrives
static void Arrive(Receiver &r, uint32_t after, const std::string &what)
{
    r.Arrived();
    if (!r.Hold(after, 7, B(what)))
        ADD_FAILURE() << what << " was not held";
}

// tics travel on their own and can overtake an event that had to be resent
TEST(TicStream, ATicWaitsForAnEventStillOnItsWay)
{
    Sender s;
    Barriers sent;
    Receiver r;
    r.Start(0);
    s.Push(B("a"));
    Event(s, sent); // lost for now
    s.Push(B("b"));
    s.Push(B("c"));
    Add(r, Send(s, 0, 8192, sent));
    EXPECT_EQ("t:a ", Drained(r)) << "tic b comes after the event";
    EXPECT_EQ(3u, r.Received()) << "had, so not to be sent again";
    Arrive(r, 1, "join");
    EXPECT_EQ("e:join t:b t:c ", Drained(r));
}

TEST(TicStream, EveryEventOnTheWayIsWaitedFor)
{
    Sender s;
    Barriers sent;
    Receiver r;
    r.Start(0);
    s.Push(B("a"));
    Event(s, sent);
    s.Push(B("b"));
    Event(s, sent);
    s.Push(B("c"));
    Add(r, Send(s, 0, 8192, sent));
    Arrive(r, 1, "x");
    EXPECT_EQ("t:a e:x t:b ", Drained(r));
    Arrive(r, 2, "y");
    EXPECT_EQ("e:y t:c ", Drained(r));
}

TEST(TicStream, AnEventAlreadyAppliedHoldsNothingBack)
{
    Sender s;
    Barriers sent;
    Receiver r;
    r.Start(0);
    Event(s, sent);
    r.Arrived(); // due at once, so not held
    EXPECT_FALSE(r.Hold(0, 7, B("x")));
    s.Push(B("a"));
    Add(r, Send(s, 0, 8192, sent));
    EXPECT_EQ("t:a ", Drained(r));
}

// far more events than the byte per tic can count: those tics wait for more than they need
TEST(TicStream, HundredsOfEventsAreStillWaitedFor)
{
    Sender s;
    Barriers sent;
    Receiver r;
    r.Start(0);
    s.Push(B("a"));
    for (int i = 0; i < 600; i++)
        Event(s, sent);
    s.Push(B("b"));
    Add(r, Send(s, 0, 8192, sent));
    for (int i = 0; i < 599; i++)
        r.Arrived();
    EXPECT_EQ("t:a ", Drained(r));
    r.Arrived();
    EXPECT_EQ("t:b ", Drained(r));
}

// a repair: the savegame's marker restarts the stream, and tics sent after it may be here already
TEST(TicStream, TicsThatOvertookARestartAreKept)
{
    Sender s;
    Barriers sent;
    Receiver r;
    r.Start(0);
    s.Push(B("a"));
    Add(r, Send(s, 0, 8192, sent));
    EXPECT_EQ("t:a ", Drained(r));
    Event(s, sent); // the marker
    s.Push(B("b"));
    Add(r, Send(s, 1, 8192, sent));
    EXPECT_EQ("", Drained(r));
    EXPECT_EQ(2u, r.Received());
    r.Arrived();
    r.Start(1);
    EXPECT_EQ("t:b ", Drained(r)) << "it was acknowledged: it will not come again";
}

/// a tic as netticcmd::EncodeTic writes it: number, count, then 12 bytes for each player, of
/// which `turning` players have changed their view since the tic before
static Bytes Players(uint32_t tic, int players, int turning)
{
    Bytes b;
    for (int i = 0; i < 4; i++)
        b.push_back(uint8_t(tic >> (8 * i)));
    b.push_back(uint8_t(players));
    for (int p = 0; p < players; p++)
    {
        const uint16_t yaw = uint16_t(p * 1777 + (p < turning ? tic * 313 : 0));
        const uint8_t e[12] = {uint8_t(p + 1), 0, 50, 0, uint8_t(yaw), uint8_t(yaw >> 8),
                               0, 0, 0, 0, 0, 0};
        b.insert(b.end(), e, e + 12);
    }
    return b;
}

// every packet repeats the tics not yet acknowledged: the repeats must cost little
TEST(TicStream, ATicLikeTheOneBeforeCostsAFewBytes)
{
    Sender s;
    for (uint32_t t = 1; t <= 10; t++)
        s.Push(Players(t, 32, 0));
    const size_t whole = Players(1, 32, 0).size();
    EXPECT_LT(Send(s, 0).size(), whole + 9 * 16);
    Receiver r;
    r.Start(0);
    Add(r, Send(s, 0));
    for (uint32_t t = 1; t <= 10; t++)
    {
        Item i;
        ASSERT_TRUE(r.Next(i));
        EXPECT_EQ(Players(t, 32, 0), i.data) << t;
    }
}

TEST(TicStream, PlayersWhoTurnAreSentAsTheyAre)
{
    Sender s;
    for (uint32_t t = 1; t <= 10; t++)
        s.Push(Players(t, 32, 8));
    const Bytes p = Send(s, 0);
    EXPECT_LT(p.size(), Players(1, 32, 8).size() + 9 * 60);
    Receiver r;
    r.Start(0);
    Add(r, p);
    for (uint32_t t = 1; t <= 10; t++)
    {
        Item i;
        ASSERT_TRUE(r.Next(i));
        EXPECT_EQ(Players(t, 32, 8), i.data) << t;
    }
}

// whatever the bytes, and however the length changes, they come out as they went in
TEST(TicStream, AnyTicSurvivesThePacking)
{
    unsigned seed = 1;
    const auto random = [&seed](unsigned n) {
        seed = seed * 1103515245 + 12345;
        return (seed >> 16) % n;
    };
    for (int round = 0; round < 2000; round++)
    {
        Sender s;
        std::vector<Bytes> sent;
        Bytes last;
        for (int t = 0; t < 8; t++)
        {
            Bytes b = last;
            b.resize(random(4) ? b.size() : random(700));
            for (unsigned n = random(3) ? random(8) : random(700); n && !b.empty(); n--)
                b[random(unsigned(b.size()))] = uint8_t(random(5) ? random(256) : 0);
            s.Push(b);
            sent.push_back(b);
            last = b;
        }
        Receiver r;
        r.Start(0);
        ASSERT_TRUE(Add(r, Send(s, 0, 100000)));
        for (size_t t = 0; t < sent.size(); t++)
        {
            Item i;
            ASSERT_TRUE(r.Next(i)) << round;
            ASSERT_EQ(sent[t], i.data) << round << " " << t;
        }
    }
}

// a packet full of nonsense is refused or taken, never read past its end
TEST(TicStream, ASpoiltPacketDoesNoHarm)
{
    Sender s;
    for (uint32_t t = 1; t <= 4; t++)
        s.Push(Players(t, 8, 3));
    const Bytes good = Send(s, 0);
    for (size_t at = 0; at < good.size(); at++)
        for (int v = 0; v < 256; v += 17)
        {
            Bytes b = good;
            b[at] = uint8_t(v);
            b.shrink_to_fit();
            Receiver r;
            r.Start(0);
            Add(r, b);
            Drained(r);
        }
}

TEST(TicStream, TooFarBehindToCatchUp)
{
    Sender s;
    for (int i = 0; i < Sender::HISTORY + 5; i++)
        s.Push(B("a"));
    EXPECT_TRUE(s.Gone(0));
    EXPECT_FALSE(s.Gone(10));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

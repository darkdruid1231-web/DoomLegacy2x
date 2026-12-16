// Tests for the PKT_GAME_STATE codec.  What matters here is that bots, which are players with
// no connection and sparse numbers, reach the clients in the same way as humans.
#include <gtest/gtest.h>
#include <string.h>
#include "lnet.h"
#include "netstate.h"

using namespace netstate;

static const uint8_t TYPE = 14;
/// bytes of one player with a pawn and no Heretic/Hexen block
static const size_t PER_PLAYER = 20 + 2 + 2 * NET_ARMOR + 2 * NET_AMMO + 4 + 1 + 8 + 2 * NET_AMMO;
static const size_t EXT_BYTES = 2 * NET_POWERS + 1 + 2 * NET_INVSLOTS + 2 + 1;

static PlayerSnap Snap(int number, bool mobj, int x = 0)
{
    PlayerSnap p;
    p.number = uint8_t(number);
    p.has_mobj = mobj;
    if (mobj)
    {
        p.x = x;
        p.y = -x;
        p.z = 7 * x;
        p.yaw = 0x40000000u + x;
        p.state = uint16_t(x);
    }
    return p;
}

/// What the client does: the packet switch reads the type byte, the decoder gets the rest.
static bool Receive(const uint8_t *buf, size_t n, uint32_t &tic, std::vector<PlayerSnap> &out)
{
    uint8_t copy[4096];
    memcpy(copy, buf + 1, n - 1);
    lnet::BitStream s(copy, n - 1);
    return Decode(s, tic, out);
}

TEST(NetState, HumansAndBotsRoundTrip)
{ // numbers 1 and 2 are humans on this server, 3..5 are bots; 4 has no pawn (dead)
    std::vector<PlayerSnap> in = {Snap(1, true, 100), Snap(2, true, 200), Snap(3, true, 300),
                                  Snap(4, false), Snap(5, true, 500)};
    uint8_t buf[2048];
    size_t n = Encode(TYPE, 777, in, buf, sizeof(buf));
    ASSERT_GT(n, 0u);
    EXPECT_EQ(TYPE, buf[0]);

    uint32_t tic = 0;
    std::vector<PlayerSnap> out;
    ASSERT_TRUE(Receive(buf, n, tic, out));
    EXPECT_EQ(777u, tic);
    ASSERT_EQ(in.size(), out.size());
    for (size_t i = 0; i < in.size(); i++)
    {
        EXPECT_EQ(in[i].number, out[i].number) << i;
        EXPECT_EQ(in[i].has_mobj, out[i].has_mobj) << i;
        EXPECT_EQ(in[i].x, out[i].x) << i;
        EXPECT_EQ(in[i].y, out[i].y) << i;
        EXPECT_EQ(in[i].z, out[i].z) << i;
        EXPECT_EQ(in[i].yaw, out[i].yaw) << i;
        EXPECT_EQ(in[i].state, out[i].state) << i;
    }
}

TEST(NetState, PawnStateRoundTrips)
{
    PlayerSnap p = Snap(1, true, 5);
    p.health = -37;
    p.armor[1] = 200;
    p.ammo[0] = 50;
    p.ammo[NET_AMMO - 1] = 999;
    p.keycards = 0x1ffff;
    p.readyweapon = 7;
    p.weaponowned = (uint64_t(1) << 40) | 0x5;
    uint8_t buf[256];
    size_t n = Encode(TYPE, 0, {p}, buf, sizeof(buf));
    uint32_t tic;
    std::vector<PlayerSnap> out;
    ASSERT_TRUE(Receive(buf, n, tic, out));
    EXPECT_EQ(-37, out[0].health);
    EXPECT_EQ(200, out[0].armor[1]);
    EXPECT_EQ(50, out[0].ammo[0]);
    EXPECT_EQ(999, out[0].ammo[NET_AMMO - 1]);
    EXPECT_EQ(0x1ffffu, out[0].keycards);
    EXPECT_EQ(7, out[0].readyweapon);
    EXPECT_EQ(p.weaponowned, out[0].weaponowned);
}

TEST(NetState, HereticHexenBlockRoundTrips)
{
    PlayerSnap p = Snap(1, true, 5);
    p.has_ext = true;
    p.powers[7] = 1050;   // flight
    p.powers[11] = 400;
    p.inv_n = 2;
    p.inv_type[0] = 3; p.inv_count[0] = 16;
    p.inv_type[1] = 9; p.inv_count[1] = 1;
    p.morph_tics = 90;
    p.pclass = 2;
    p.maxammo[3] = 200;
    PlayerSnap d = Snap(2, true, 6); // a Doom-style entry next to it stays small
    uint8_t buf[512];
    size_t n = Encode(TYPE, 0, {p, d}, buf, sizeof(buf));
    EXPECT_EQ(6u + 2 * PER_PLAYER + EXT_BYTES, n);
    uint32_t tic;
    std::vector<PlayerSnap> out;
    ASSERT_TRUE(Receive(buf, n, tic, out));
    ASSERT_EQ(2u, out.size());
    EXPECT_TRUE(out[0].has_ext);
    EXPECT_FALSE(out[1].has_ext);
    EXPECT_EQ(1050, out[0].powers[7]);
    EXPECT_EQ(400, out[0].powers[11]);
    EXPECT_EQ(2, out[0].inv_n);
    EXPECT_EQ(16, out[0].inv_count[0]);
    EXPECT_EQ(9, out[0].inv_type[1]);
    EXPECT_EQ(90, out[0].morph_tics);
    EXPECT_EQ(2, out[0].pclass);
    EXPECT_EQ(200, out[0].maxammo[3]);
    EXPECT_EQ(2, out[1].number);
}

TEST(NetState, SparsePlayerNumbersAreKept)
{ // a map keyed by number has gaps when players leave; the packet must carry the numbers, not
  // the positions (the old code indexed the map by position and dereferenced null entries)
    std::vector<PlayerSnap> in = {Snap(2, true, 1), Snap(7, true, 2), Snap(31, true, 3)};
    uint8_t buf[2048];
    size_t n = Encode(TYPE, 1, in, buf, sizeof(buf));
    uint32_t tic;
    std::vector<PlayerSnap> out;
    ASSERT_TRUE(Receive(buf, n, tic, out));
    ASSERT_EQ(3u, out.size());
    EXPECT_EQ(2, out[0].number);
    EXPECT_EQ(7, out[1].number);
    EXPECT_EQ(31, out[2].number);
}

TEST(NetState, NegativePositionsSurvive)
{
    PlayerSnap p = Snap(1, true, 5);
    p.x = -123456789;
    p.z = -1;
    uint8_t buf[256];
    size_t n = Encode(TYPE, 0, {p}, buf, sizeof(buf));
    uint32_t tic;
    std::vector<PlayerSnap> out;
    ASSERT_TRUE(Receive(buf, n, tic, out));
    EXPECT_EQ(-123456789, out[0].x);
    EXPECT_EQ(-1, out[0].z);
}

TEST(NetState, NoPlayersIsAValidPacket)
{
    uint8_t buf[64];
    size_t n = Encode(TYPE, 9, {}, buf, sizeof(buf));
    EXPECT_EQ(6u, n);
    uint32_t tic = 0;
    std::vector<PlayerSnap> out;
    ASSERT_TRUE(Receive(buf, n, tic, out));
    EXPECT_EQ(9u, tic);
    EXPECT_TRUE(out.empty());
}

TEST(NetState, LengthIsWhatWasWrittenNotTheBuffer)
{ // BitStream(buf, cap) counts the whole buffer as written; sending cap bytes every tic (as the
  // old BroadcastGameState did) would put 2 KB of stale memory on the wire for one player
    uint8_t buf[2048];
    memset(buf, 0xAA, sizeof(buf));
    size_t n = Encode(TYPE, 1, {Snap(1, true, 1)}, buf, sizeof(buf));
    EXPECT_EQ(6u + PER_PLAYER, n);
}

TEST(NetState, PlayersThatDoNotFitAreDroppedAndCounted)
{
    std::vector<PlayerSnap> in;
    for (int i = 1; i <= 10; i++)
        in.push_back(Snap(i, true, i));
        uint8_t buf[6 + 3 * PER_PLAYER + 5]; // room for three players with pawns
    size_t n = Encode(TYPE, 1, in, buf, sizeof(buf));
    uint32_t tic;
    std::vector<PlayerSnap> out;
    ASSERT_TRUE(Receive(buf, n, tic, out));
    ASSERT_EQ(3u, out.size());
    EXPECT_EQ(3, out[2].number) << "the first ones are kept, in order";
    EXPECT_EQ(3u, MaxPlayers(sizeof(buf)));
}

TEST(NetState, TooSmallABufferWritesNothing)
{
    uint8_t buf[5];
    EXPECT_EQ(0u, Encode(TYPE, 1, {Snap(1, true)}, buf, sizeof(buf)));
}

TEST(NetState, TruncatedPacketsAreRejected)
{ // the count says three players but the data stops: no half-read players
    std::vector<PlayerSnap> in = {Snap(1, true, 1), Snap(2, true, 2), Snap(3, true, 3)};
    uint8_t buf[256];
    size_t n = Encode(TYPE, 1, in, buf, sizeof(buf));
    for (size_t cut = 1; cut < n; cut++)
    {
        uint32_t tic;
        std::vector<PlayerSnap> out;
        EXPECT_FALSE(Receive(buf, cut, tic, out)) << "cut at " << cut;
        EXPECT_TRUE(out.empty()) << "cut at " << cut;
    }
}

TEST(NetState, BotsAreNotSpecial)
{ // a server with 2 humans and 3 bots sends 5 identical-looking entries
    std::vector<PlayerSnap> in;
    for (int i = 1; i <= 5; i++)
        in.push_back(Snap(i, true, i));
    uint8_t buf[2048];
    size_t n = Encode(TYPE, 1, in, buf, sizeof(buf));
    EXPECT_EQ(6u + 5u * PER_PLAYER, n);
}


// A coordinate has to come out of the packet as it went in: the client once rebuilt it with the
// shifting fixed_t(int) constructor and the pawn of a joined player ended up far from the server's.
TEST(NetState, CoordinatesSurviveTheWire)
{
    const fixed_t xs[] = {fixed_t(1056), fixed_t(-3616), fixed_t(0), fixed_t(1056) + fixed_t(0.5)};
    for (size_t i = 0; i < sizeof(xs) / sizeof(xs[0]); i++)
    {
        PlayerSnap p = Snap(1, true);
        p.x = FixedToWire(xs[i]);
        uint8_t buf[256];
        size_t n = Encode(TYPE, 1, {p}, buf, sizeof(buf));
        uint32_t tic;
        std::vector<PlayerSnap> out;
        ASSERT_TRUE(Receive(buf, n, tic, out));
        ASSERT_EQ(1u, out.size());
        EXPECT_TRUE(FixedFromWire(out[0].x) == xs[i]);
    }
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

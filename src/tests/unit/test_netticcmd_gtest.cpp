// Tests for the PKT_TICCMD_C2S codec.  A joined client's turning never reached the server: the
// chars forward and side went on the wire as four bytes each and the yaw was read from the wrong place.
#include <gtest/gtest.h>
#include <string.h>
#include "lnet.h"
#include "netticcmd.h"

using namespace netticcmd;

static const uint8_t TYPE = 15;

static bool RoundTrip(const Packet &in, Packet &out)
{
    uint8_t buf[64];
    size_t n = Encode(TYPE, in, buf, sizeof(buf));
    if (!n)
        return false;
    uint8_t copy[64];
    memcpy(copy, buf + 1, n - 1); // the packet switch has read the type byte
    lnet::BitStream s(copy, n - 1);
    return Decode(s, out);
}

TEST(NetTiccmd, EveryFieldSurvives)
{
    Packet in;
    in.pnum = 3;
    in.seq = 4242;
    in.tic = 123456;
    in.checksum = 0xBEEF;
    in.cmd.forward = 50;
    in.cmd.side = -40;
    in.cmd.yaw = 16384; // facing north
    in.cmd.buttons = 0x1234;
    in.cmd.ticflags = ticcmd_t::TC_COMEHERE;
    in.cmd.item = 7;
    in.cmd.pitch = -1234;

    Packet out;
    ASSERT_TRUE(RoundTrip(in, out));
    EXPECT_EQ(ticcmd_t::TC_COMEHERE, out.cmd.ticflags); // 1x TC_comehere
    EXPECT_EQ(3, out.pnum);
    EXPECT_EQ(4242, out.seq);
    EXPECT_EQ(123456u, out.tic);
    EXPECT_EQ(0xBEEF, out.checksum);
    EXPECT_EQ(50, out.cmd.forward);
    EXPECT_EQ(-40, out.cmd.side);
    EXPECT_EQ(16384, out.cmd.yaw);
    EXPECT_EQ(0x1234, out.cmd.buttons);
    EXPECT_EQ(7, out.cmd.item); // lockstep: every machine uses the item
    EXPECT_EQ(-1234, out.cmd.pitch);
}

TEST(NetTiccmd, NegativeAndExtremeValues)
{
    Packet in;
    in.cmd.forward = -128;
    in.cmd.side = 127;
    in.cmd.yaw = -32768;
    in.cmd.buttons = -1;
    Packet out;
    ASSERT_TRUE(RoundTrip(in, out));
    EXPECT_EQ(-128, out.cmd.forward);
    EXPECT_EQ(127, out.cmd.side);
    EXPECT_EQ(-32768, out.cmd.yaw);
    EXPECT_EQ(-1, out.cmd.buttons);
}

TEST(NetTiccmd, EarlierInputsRideAlong)
{
    Packet in;
    in.seq = 9;
    in.cmd.forward = 1;
    in.earlier.resize(2);
    in.earlier[0].forward = 2; // seq 8
    in.earlier[1].buttons = 2; // seq 7
    in.earlier[1].age = 40;    // made that many tics before the newest
    Packet out;
    uint8_t buf[256];
    size_t n = Encode(TYPE, in, buf, sizeof(buf));
    ASSERT_GT(n, 0u);
    lnet::BitStream bs(buf + 1, n - 1);
    ASSERT_TRUE(Decode(bs, out));
    ASSERT_EQ(2u, out.earlier.size());
    EXPECT_EQ(2, out.earlier[0].forward);
    EXPECT_EQ(2, out.earlier[1].buttons);
    EXPECT_EQ(0, out.earlier[0].age);
    EXPECT_EQ(40, out.earlier[1].age);
    lnet::BitStream cut(buf + 1, n - 3);
    EXPECT_FALSE(Decode(cut, out));
}

TEST(NetTiccmd, AnInputTooOldToDateIsOlderThanAnyTic)
{
    netticcmd::Earlier e;
    e.age = 3;
    EXPECT_EQ(e.SeenTic(1000), 997u);
    EXPECT_EQ(e.SeenTic(2), 0u);
    e.age = 254;
    EXPECT_EQ(e.SeenTic(1000), 746u);
    e.age = 255; // that or more: it may have been made long before tic 745
    EXPECT_EQ(e.SeenTic(1000), 0u);
}

TEST(NetTiccmd, TruncatedPacketIsRejected)
{
    Packet in;
    uint8_t buf[64];
    size_t n = Encode(TYPE, in, buf, sizeof(buf));
    ASSERT_GT(n, 2u);
    uint8_t copy[64];
    memcpy(copy, buf + 1, n - 2);
    lnet::BitStream s(copy, n - 2);
    Packet out;
    EXPECT_FALSE(Decode(s, out));
}

TEST(NetTiccmd, NoRoomEncodesNothing)
{
    Packet in;
    uint8_t buf[4];
    EXPECT_EQ(0u, Encode(TYPE, in, buf, sizeof(buf)));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

// PKT_TIC_S2C: every player's input for one tic, which is all a lockstep client needs.
TEST(NetTic, AllPlayersSurvive)
{
    std::vector<PlayerCmd> in(2);
    in[0].pnum = 1;
    in[0].cmd.forward = 50;
    in[0].cmd.pitch = 300;
    in[1].pnum = 300;
    in[1].cmd.side = -40;
    in[1].cmd.yaw = -5;
    in[1].cmd.item = 3;
    in[1].cmd.buttons = 0x1234;
    in[1].cmd.ticflags = ticcmd_t::TC_COMEHERE;

    uint8_t buf[256];
    size_t n = EncodeTic(TYPE, 98765, in, buf, sizeof(buf));
    ASSERT_GT(n, 0u);
    lnet::BitStream s(buf + 1, n - 1);
    uint32_t tic = 0;
    std::vector<PlayerCmd> out;
    ASSERT_TRUE(DecodeTic(s, tic, out));
    EXPECT_EQ(98765u, tic);
    ASSERT_EQ(2u, out.size());
    EXPECT_EQ(1, out[0].pnum);
    EXPECT_EQ(50, out[0].cmd.forward);
    EXPECT_EQ(300, out[0].cmd.pitch);
    EXPECT_EQ(300, out[1].pnum);
    EXPECT_EQ(-40, out[1].cmd.side);
    EXPECT_EQ(-5, out[1].cmd.yaw);
    EXPECT_EQ(3, out[1].cmd.item);
    EXPECT_EQ(0x1234, out[1].cmd.buttons);
    EXPECT_EQ(ticcmd_t::TC_COMEHERE, out[1].cmd.ticflags);
}

TEST(NetTic, CutOffAndOversizeAreRefused)
{
    std::vector<PlayerCmd> in(2);
    uint8_t buf[256];
    EXPECT_EQ(0u, EncodeTic(TYPE, 1, in, buf, 8)); // does not fit
    size_t n = EncodeTic(TYPE, 1, in, buf, sizeof(buf));
    ASSERT_GT(n, 0u);
    lnet::BitStream s(buf + 1, n - 2); // last byte lost
    uint32_t tic;
    std::vector<PlayerCmd> out;
    EXPECT_FALSE(DecodeTic(s, tic, out));
}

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

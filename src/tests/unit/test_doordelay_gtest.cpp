// Tests for door/platform delay control.  1x p_fab.c:49-68 (doordelay_table), p_doors.c:213.
#include <gtest/gtest.h>
#include "doordelay.h"

using namespace doordelay;

TEST(DoorDelay, TableMatches1x)
{
    EXPECT_EQ(32, TicksPerSec(0)); // "0.9x Fast"
    EXPECT_EQ(35, TicksPerSec(1)); // Normal
    EXPECT_EQ(42, TicksPerSec(2));
    EXPECT_EQ(56, TicksPerSec(3));
    EXPECT_EQ(70, TicksPerSec(4));
    EXPECT_EQ(105, TicksPerSec(5)); // "3x Slow"
    EXPECT_EQ(35, TicksPerSec(9));
}

TEST(DoorDelay, ScaleIsIdentityAtNormal)
{
    EXPECT_EQ(150, Scale(150, 35));
    EXPECT_EQ(105, Scale(3 * 35, 35));
}

TEST(DoorDelay, ScaleTruncatesLike1x)
{
    EXPECT_EQ(137, Scale(150, 32)); // 4800 / 35
    EXPECT_EQ(450, Scale(150, 105));
    // 1x plat wait: PLATWAIT * delay_ticks_per_sec
    EXPECT_EQ(3 * 56, Scale(3 * 35, 56));
}

TEST(DoorDelay, DemoValueBelowTwentyMeansNormal)
{
    EXPECT_EQ(35, FromDemo(0));
    EXPECT_EQ(35, FromDemo(19));
    EXPECT_EQ(42, FromDemo(42));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

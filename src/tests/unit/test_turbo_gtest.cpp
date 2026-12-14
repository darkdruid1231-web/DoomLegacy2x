// Tests for the turbo rules (1x g_game.c:1473-1519 AllowTurbo_OnChange, Command_Turbo_f).
#include <gtest/gtest.h>
#include "turbo.h"

using namespace turbo;

TEST(Turbo, ScaleIsClampedTo10To255)
{
    EXPECT_EQ(10, ClampScale(-5));
    EXPECT_EQ(10, ClampScale(0));
    EXPECT_EQ(10, ClampScale(9));
    EXPECT_EQ(10, ClampScale(10));
    EXPECT_EQ(200, ClampScale(200));
    EXPECT_EQ(255, ClampScale(255));
    EXPECT_EQ(255, ClampScale(1000));
}

TEST(Turbo, ScaleHundredIsTheOriginalSpeeds)
{
    Speeds s = Scaled(100);
    EXPECT_EQ(50, s.forward[0]);
    EXPECT_EQ(100, s.forward[1]);
    EXPECT_EQ(48, s.side[0]);
    EXPECT_EQ(80, s.side[1]);
}

TEST(Turbo, ScalesEachSpeedAsAPercentage)
{
    Speeds s = Scaled(50);
    EXPECT_EQ(25, s.forward[0]);
    EXPECT_EQ(50, s.forward[1]);
    EXPECT_EQ(24, s.side[0]);
    EXPECT_EQ(40, s.side[1]);
    s = Scaled(10);
    EXPECT_EQ(5, s.forward[0]);
    EXPECT_EQ(8, s.side[1]);
}

TEST(Turbo, SpeedsStayInASignedChar)
{
    // 1x kept them in a signed char too (ticcmd forward/side); 255% of 100 would wrap to -1.
    Speeds s = Scaled(255);
    EXPECT_EQ(127, s.forward[1]);
    EXPECT_EQ(127, s.side[1]);
    EXPECT_EQ(127, s.forward[0]); // 50 * 2.55 = 127
    for (int i = 0; i < 2; i++)
    {
        EXPECT_LE(s.forward[i], 127);
        EXPECT_LE(s.side[i], 127);
        EXPECT_GT(s.forward[i], 0);
        EXPECT_GT(s.side[i], 0);
    }
    EXPECT_EQ(127, Scaled(200).forward[1]); // 100 * 2 = 200 -> 127
}

TEST(Turbo, CommandIsRefusedInANetgameWhenNotAllowed)
{
    EXPECT_EQ(REFUSED, Check(false, true, 2));
    EXPECT_EQ(USAGE, Check(true, true, 1));  // allowed, wrong argument count
    EXPECT_EQ(USAGE, Check(true, false, 3));
    EXPECT_EQ(OK, Check(true, true, 2));
}

TEST(Turbo, NotAllowedButSingleplayerIsFine)
{
    EXPECT_EQ(OK, Check(false, false, 2));
}

TEST(Turbo, RefusalComesBeforeTheUsageCheck)
{
    EXPECT_EQ(REFUSED, Check(false, true, 1)); // 1x tests allowturbo first
}

TEST(Turbo, DisallowingInANetgameResetsTheSpeeds)
{
    EXPECT_TRUE(ResetOnAllowChange(false, true));
    EXPECT_FALSE(ResetOnAllowChange(true, true));
    EXPECT_FALSE(ResetOnAllowChange(false, false));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

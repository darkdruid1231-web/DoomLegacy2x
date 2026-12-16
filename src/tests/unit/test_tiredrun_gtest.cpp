// Tests for tired run and drowning.  1x p_user.c:403-424, 1189-1214, r_main.c:1356.
#include <gtest/gtest.h>
#include "tiredrun.h"

using namespace tiredrun;

TEST(TiredRun, NoEffectBelowThreshold)
{
    EXPECT_EQ(1024, Factor(0, 4));
    EXPECT_EQ(1024, Factor(THRESHOLD, 4));
}

TEST(TiredRun, FactorFalls)
{
    // tired 240: (240-140)>>1 = 50, level 2 -> 1024 - 100
    EXPECT_EQ(924, Factor(240, 2));
    EXPECT_EQ(2, Factor(1000, 4)); // never below 2
}

TEST(TiredRun, AddsWhileRunningAndStopsAtTheLimit)
{
    EXPECT_EQ(2, Add(0, 50, 0));   // 50/24
    EXPECT_EQ(3, Add(0, 50, -40)); // 90/24 = 3
    EXPECT_EQ(THRESHOLD + TICS * 45, Add(THRESHOLD + TICS * 45, 50, 40));
}

TEST(Drown, CountsUpAndRecovers)
{
    int tired = 0;
    EXPECT_EQ(1, DrownStep(0, true, &tired));
    EXPECT_EQ(0, tired);
    EXPECT_EQ(300 * TICS, DrownStep(300 * TICS, true, &tired));
    EXPECT_EQ(99, DrownStep(100, false, &tired));
    EXPECT_EQ(TICS * 70 - 7, DrownStep(TICS * 70, false, &tired));
    EXPECT_EQ(0, DrownStep(0, false, &tired));
}

TEST(Drown, TiresAfterFiftyFiveSeconds)
{
    int tired = 10;
    DrownStep(TICS * 55 + 1, true, &tired);
    EXPECT_EQ(12, tired);
    tired = 550;
    DrownStep(TICS * 56, true, &tired);
    EXPECT_EQ(550, tired);
}

TEST(Drown, DarknessGrows)
{
    EXPECT_EQ(0, DrownDarkness(TICS * 45));
    EXPECT_EQ(1, DrownDarkness(TICS * 52));
    // 90 s: (45*35)/(7*35) = 6, no second term yet
    EXPECT_EQ(6, DrownDarkness(TICS * 90));
    // 100 s: 55/7 = 7, plus 10*35/17 = 20
    EXPECT_EQ(7 + 20, DrownDarkness(TICS * 100));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

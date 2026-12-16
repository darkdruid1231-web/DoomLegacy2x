// Sector light rules of 1x p_lights.c.
#include <gtest/gtest.h>
#include "lightrules.h"

using namespace lightrules;

TEST(LightRules, CountOfNActsOnTheNthTic)  // 1x: if (--count) return;
{
    int c = 3;
    EXPECT_FALSE(Due(c));
    EXPECT_FALSE(Due(c));
    EXPECT_TRUE(Due(c)); // third tic
    EXPECT_EQ(c, 0);
}

TEST(LightRules, CountOfOneActsOnTheFirstTic)
{
    int c = 1;
    EXPECT_TRUE(Due(c));
}

TEST(LightRules, NoTimerActsEveryTic)
{
    int c = 0;
    EXPECT_TRUE(Due(c));
    EXPECT_TRUE(Due(c));
}

TEST(LightRules, FlashCountMasksNotModulo)  // 1x p_lights.c:121,127
{
    EXPECT_EQ(FlashCount(8, 7), 1);   // 8 & 7 = 0
    EXPECT_EQ(FlashCount(255, 7), 8); // 7 + 1, never 7 (a modulo 7 could not reach it)
    EXPECT_EQ(FlashCount(64, 64), 65);
    EXPECT_EQ(FlashCount(63, 64), 1);
}

TEST(LightRules, FireFlickerComparesCurrentLevel)  // 1x p_lights.c:67
{
    // current level 100, max 160, min 120: 100-16 < 120 -> min, although 160-16 > 120
    EXPECT_EQ(FireFlickerLevel(100, 160, 120, 1), 120);
    EXPECT_EQ(FireFlickerLevel(160, 160, 120, 1), 144);
    EXPECT_EQ(FireFlickerLevel(160, 160, 120, 0), 160);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

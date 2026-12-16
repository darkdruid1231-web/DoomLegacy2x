// Headless state-dump format; shared with the 1x reference patch (tests/parity/ref1x.patch).
#include <gtest/gtest.h>
#include "headless.h"

TEST(Headless, TicLine)
{
    EXPECT_EQ(headless::FormatTicLine(35, 7), "T 35 7");
}

TEST(Headless, ActorLine)
{
    EXPECT_EQ(headless::FormatActorLine(3004, 3056.0, -3584.5, 0.0, 20), "M 3004 3056.0000 -3584.5000 0.0000 20");
    EXPECT_EQ(headless::FormatActorLine(1, 1056.125, -3616, 0, 100), "M 1 1056.1250 -3616.0000 0.0000 100");
}

TEST(Headless, ShouldQuit)
{
    EXPECT_FALSE(headless::ShouldQuit(0, 1000000)); // unlimited
    EXPECT_FALSE(headless::ShouldQuit(10, 9));
    EXPECT_TRUE(headless::ShouldQuit(10, 10));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

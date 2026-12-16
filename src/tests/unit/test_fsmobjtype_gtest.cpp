// FraggleScript mobj type numbers (1x order). 1x info.h:3022.
#include <gtest/gtest.h>

#include "fsmobjtype.h"

TEST(FsMobjType, DoomRangeIsUnchanged)
{
    for (int i = 0; i < fsmobjtype::FIRST_SHIFTED; i++)
    {
        EXPECT_EQ(i, fsmobjtype::ToEngine(i));
        EXPECT_EQ(i, fsmobjtype::ToScript(i));
    }
}

TEST(FsMobjType, LegacyTypesShiftByOne)
{
    // 1x MT_CHASECAM 137 .. MT_NODE 147 are 138 .. 148 in 2x
    EXPECT_EQ(138, fsmobjtype::ToEngine(137));
    EXPECT_EQ(144, fsmobjtype::ToEngine(143)); // MT_DOGS
    EXPECT_EQ(148, fsmobjtype::ToEngine(147)); // MT_NODE
}

TEST(FsMobjType, RoundTrip)
{
    for (int i = 0; i <= fsmobjtype::LAST_SHIFTED; i++)
        EXPECT_EQ(i, fsmobjtype::ToScript(fsmobjtype::ToEngine(i)));
}

TEST(FsMobjType, PlaceholderHasNoScriptNumber)
{
    EXPECT_EQ(-1, fsmobjtype::ToScript(137));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

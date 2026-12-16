// finetangent lookups for the software renderer's wall columns.  #68: a nearly edge-on wall gave
// the fine angle 8190 and the lookup read 16 KB past the 4096-entry table, which produced a
// garbage texture column and a crash in the column drawer.
#include <gtest/gtest.h>
#include "tables.h"

TEST(WallFineTangent, InRangeIsTheTableEntry)
{
    for (int i = 0; i < FINEANGLES / 2; i += 37)
        EXPECT_EQ(finetangent[i].value(), WallFineTangent(i).value());
    EXPECT_EQ(finetangent[0].value(), WallFineTangent(0).value());
    EXPECT_EQ(finetangent[4095].value(), WallFineTangent(4095).value());
}

TEST(WallFineTangent, SlightlyNegativeAngleGivesTheNegativeEnd)
{
    EXPECT_EQ(finetangent[0].value(), WallFineTangent(8190).value());
    EXPECT_EQ(finetangent[0].value(), WallFineTangent(-2).value());
}

TEST(WallFineTangent, SlightlyPast180GivesThePositiveEnd)
{
    EXPECT_EQ(finetangent[4095].value(), WallFineTangent(4096).value());
    EXPECT_EQ(finetangent[4095].value(), WallFineTangent(4100).value());
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

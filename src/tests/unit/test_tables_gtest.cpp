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

// The Raven and MBF float bob is an integer table (1x p_mobj.c FloatBobOffsets, the same in vanilla Heretic and
// Hexen), not 8*sin() evaluated in floating point: a unit of drift changes where a bobbing thing floats.
void GenerateTables(); // util_base/tables.cpp

TEST(FloatBob, ExactVanillaTable)
{
    GenerateTables();
    EXPECT_EQ(0, FloatBobOffsets[0].value());
    EXPECT_EQ(51389, FloatBobOffsets[1].value());
    EXPECT_EQ(524287, FloatBobOffsets[16].value());
    EXPECT_EQ(-1, FloatBobOffsets[32].value());
    EXPECT_EQ(-524288, FloatBobOffsets[48].value());
    EXPECT_EQ(-51389, FloatBobOffsets[63].value());

    // a full cycle from any even phase, as A_FiredChase walks it, returns to vanilla's height
    long long sum = 0;
    for (int i = 0; i < 64; i += 2)
        sum += FloatBobOffsets[i].value();
    EXPECT_EQ(-18, sum);
}

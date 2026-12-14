// Translucency state ranges, 1x p_fab.c:230-300.
#include <gtest/gtest.h>

#include "translucency.h"

using namespace translucency;

TEST(Translucency, SettingToEnable)
{
    EXPECT_EQ(TE_off, EnableFor(OFF));
    EXPECT_EQ(TE_ext, EnableFor(AUTO));
    EXPECT_EQ(TE_boom, EnableFor(BOOM));
    EXPECT_EQ(TE_ext, EnableFor(LEGACY));
    EXPECT_EQ(TE_all, EnableFor(ALL));
}

TEST(Translucency, OffClearsEverything)
{
    EXPECT_FALSE(RangeTranslucent(TE_off, false, true, true));
}

TEST(Translucency, AllIgnoresTheFlag)
{
    EXPECT_TRUE(RangeTranslucent(TE_all, false, false, false));
}

TEST(Translucency, FlagDecidesInAuto)
{
    EXPECT_TRUE(RangeTranslucent(TE_ext, false, false, true));
    EXPECT_FALSE(RangeTranslucent(TE_ext, false, false, false)); // DeHackEd cleared the flag
    EXPECT_TRUE(RangeTranslucent(TE_ext, false, true, false));   // ranges with no flag always
}

TEST(Translucency, BoomLeavesTheLegacyExtensionsOut)
{
    EXPECT_FALSE(RangeTranslucent(TE_boom, true, false, true));  // revenant fireball, lost soul
    EXPECT_TRUE(RangeTranslucent(TE_boom, false, false, true));
    EXPECT_TRUE(RangeTranslucent(TE_ext, true, false, true));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

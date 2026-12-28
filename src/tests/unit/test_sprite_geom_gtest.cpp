#include <gtest/gtest.h>

#include "sprite_geom.h"

// 1.48.18 hw_main.c HWR_ProjectSprite, FEET_IN_GROUND_TOPOFFSET_FIX
TEST(SpriteTop, FeetUnderTheFloorAreRaisedByFourUnitsAtMost)
{
    EXPECT_EQ(SpriteTop(50, 60), 54);
    EXPECT_EQ(SpriteTop(30, 60), 34); // a big splash in the air stays where it is
}

TEST(SpriteTop, NeverRaisedAboveItsOwnHeight)
{
    EXPECT_EQ(SpriteTop(58, 60), 60);
}

TEST(SpriteTop, OthersAreLeftAlone)
{
    EXPECT_EQ(SpriteTop(60, 60), 60); // stands on its origin
    EXPECT_EQ(SpriteTop(80, 60), 80); // hangs above it
    EXPECT_EQ(SpriteTop(0, 60), 0);
    EXPECT_EQ(SpriteTop(-5, 60), -5);
}

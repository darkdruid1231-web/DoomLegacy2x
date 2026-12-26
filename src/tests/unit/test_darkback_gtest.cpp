/// The fade behind the menus, held to Doom Legacy 1.48.18 (v_video.c).
#include <gtest/gtest.h>

#include "darkback.h"

// v_video.c:493-498: Half, Med, Dark; the default is Med
TEST(Darkback, ColormapLevelsAs1x)
{
    // v_video.c:2669-2674 fadescreen_draw8
    EXPECT_EQ(16, darkback::ColormapLevel(0));
    EXPECT_EQ(20, darkback::ColormapLevel(1));
    EXPECT_EQ(24, darkback::ColormapLevel(2));
}

TEST(Darkback, RgbFactorsAs1x)
{
    // v_video.c:2677-2682 fadescreen_alpha: what is left of each colour, out of 256
    EXPECT_EQ(0x70, darkback::Alpha(0));
    EXPECT_EQ(0x44, darkback::Alpha(1));
    EXPECT_EQ(0x2C, darkback::Alpha(2));
}

TEST(Darkback, HighcolorScalesEachComponent)
{
    // 5:5:5 white at Med: 31 * 0x44 >> 8 = 8 in every component
    EXPECT_EQ((8 << 10) | (8 << 5) | 8, darkback::Dim555(0x7fff, 0x44));
    EXPECT_EQ(8 << 10, darkback::Dim555(31 << 10, 0x44));
    EXPECT_EQ(0, darkback::Dim555(0, 0x44));
}

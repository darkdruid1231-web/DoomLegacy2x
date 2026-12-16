// A plain software-rendered game used the 16-bit path because scr_depth defaults to "32 bits"
// (made for OpenGL); the 16-bit path does not draw the 2D parts, so the frame was black (#68).
#include <gtest/gtest.h>
#include "swdepth.h"

TEST(SoftwareDepth, DefaultAndOpenGlDepthsGiveThe8BitFramebuffer)
{
    EXPECT_EQ(8, swdepth::SoftwareBitsPerPixel(32)); // the cvar's default
    EXPECT_EQ(8, swdepth::SoftwareBitsPerPixel(24));
    EXPECT_EQ(8, swdepth::SoftwareBitsPerPixel(8));
    EXPECT_EQ(8, swdepth::SoftwareBitsPerPixel(0));
}

TEST(SoftwareDepth, HighcolorOnlyWhenAskedFor)
{
    EXPECT_EQ(16, swdepth::SoftwareBitsPerPixel(16));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

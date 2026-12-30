// In-between frames (hw_bend.cpp).
#include <gtest/gtest.h>

#include "hardware/hw_bend.h"

/// A body with a limb that is \p out texels to the right.
static bend::picture_t Figure(int out)
{
    bend::picture_t p;
    p.width = 40;
    p.height = 48;
    p.rgba.resize(4 * 40 * 48);
    auto box = [&p](int x0, int y0, int x1, int y1, int r, int g) {
        for (int y = y0; y < y1; y++)
            for (int x = x0; x < x1; x++)
            {
                unsigned char *t = &p.rgba[4 * (y * 40 + x)];
                t[0] = (unsigned char)r;
                t[1] = (unsigned char)g;
                t[3] = 255;
            }
    };
    box(12, 2, 24, 26, 200, 60);
    box(14 + out, 28, 20 + out, 46, 40, 220);
    return p;
}

TEST(Bend, SamePictureStaysAsItIs)
{
    const bend::field_t f = bend::Compare(Figure(0), Figure(0), 0, 0);
    ASSERT_GT(f.across, 1);
    for (float v : f.move)
        EXPECT_NEAR(v, 0, 0.7f);
}

TEST(Bend, LimbMovesWithoutStretching)
{
    const bend::field_t f = bend::Compare(Figure(0), Figure(8), 0, 0);
    float right, up, wide, body;
    f.At(15 / 40.0f, 44 / 48.0f, right, up);
    f.At(19 / 40.0f, 44 / 48.0f, wide, up);
    EXPECT_GT(right, 3);
    EXPECT_NEAR(right, wide, 0.5f); // it stays as wide as it is
    f.At(18 / 40.0f, 4 / 48.0f, body, up);
    EXPECT_LT(body, right / 2);
}

TEST(Bend, BothPicturesAgree)
{
    const bend::field_t there = bend::Compare(Figure(0), Figure(6), 0, 0), back = bend::Compare(Figure(6), Figure(0), 0, 0);
    for (float t : {0.2f, 0.5f, 0.9f})
    {
        float right, up, other, other_up;
        there.At(18 / 40.0f, t, right, up);
        back.At((18 + right) / 40.0f, t, other, other_up);
        EXPECT_NEAR(right, -other, 0.6f);
        EXPECT_NEAR(up, -other_up, 0.6f);
    }
}

TEST(Bend, WholePictureThatHangsElsewhere)
{
    // the second picture begins 4 texels further left and 2 higher, so all of it is that far away
    const bend::field_t f = bend::Compare(Figure(0), Figure(0), 4, 2);
    float right, up;
    f.At(18 / 40.0f, 14 / 48.0f, right, up);
    EXPECT_NEAR(right / up, -2, 0.3f);
    EXPECT_NEAR(right, -2.2f, 0.4f); // half of so far, as it should not seem to float
    f.At(18 / 40.0f, 46 / 48.0f, right, up);
    EXPECT_NEAR(up, 0, 0.3f); // the feet stay on the floor
}

TEST(Bend, HalfOfTheWayAtTheChange)
{
    EXPECT_FLOAT_EQ(bend::Amount(0, 6), -0.5f); // it just came
    EXPECT_FLOAT_EQ(bend::Amount(3, 3), 0);     // as it was drawn
    EXPECT_FLOAT_EQ(bend::Amount(6, 0), 0.5f);  // it is about to go
    EXPECT_FLOAT_EQ(bend::Amount(20, 20), 0);   // one that stays long does so
    EXPECT_FLOAT_EQ(bend::Amount(100, -1), 0);  // nothing comes after it
}

// Where a shadow with an outline can be (hw_cast.cpp).
#include <gtest/gtest.h>

#include "hardware/hw_cast.h"

static cast::card_t Card()
{
    cast::card_t c;
    c.foot[0] = 100, c.foot[1] = 0, c.foot[2] = 8;
    c.left = 20, c.top = 56, c.width = 40, c.height = 56;
    c.light[0] = 0, c.light[1] = 0, c.light[2] = 108;
    c.strength = 1, c.soft = 0, c.length = 200, c.end = 1000;
    return c;
}

TEST(Cast, SpaceGoesFromThePictureAwayFromTheLight)
{
    float p[8][3];
    ASSERT_TRUE(cast::Space(Card(), p));
    for (int i = 0; i < 4; i++)
        EXPECT_NEAR(p[i][0], 100, 1e-3); // it stands across the way of the light
    EXPECT_NEAR(p[0][1], 21, 1e-3);      // seen from the light, its left is where y grows
    EXPECT_NEAR(p[1][1], -21, 1e-3);
    for (int i = 4; i < 8; i++)
        EXPECT_NEAR(p[i][0], 300, 1e-2);
    EXPECT_NEAR(p[4][1], 63, 1e-2); // three times as far, three times as wide
    EXPECT_LT(p[7][2], p[3][2]);    // the light is above, so it goes down
}

TEST(Cast, NoShadowWhereTheLightIs)
{
    cast::card_t c = Card();
    c.light[0] = 100;
    float p[8][3];
    EXPECT_FALSE(cast::Space(c, p));
}

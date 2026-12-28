#include <gtest/gtest.h>

#include "sprite_halo.h"

// 1.48.18 p_lights.c sprite_light[] / sprite_light_ind[]
TEST(SpriteHalo, RocketsHaveOne)
{
    EXPECT_TRUE(SpriteHasHalo(SPR_MISL, false));
    EXPECT_TRUE(SpriteHasHalo(SPR_FX02, false));
    EXPECT_TRUE(SpriteHasHalo(SPR_FX04, false));
    EXPECT_TRUE(SpriteHasHalo(SPR_FX08, false));
}

TEST(SpriteHalo, ExplosionsDoNot)
{
    EXPECT_FALSE(SpriteHasHalo(SPR_MISL, true));
}

TEST(SpriteHalo, FireballsPlasmaAndTheBfgOnlyLightTheirSurroundings)
{
    for (spritenum_t s : {SPR_BAL1, SPR_BAL2, SPR_BAL7, SPR_FATB, SPR_PLSS, SPR_PLSE, SPR_APLS,
                          SPR_BFS1, SPR_BFE1, SPR_FX00, SPR_FX03, SPR_FX17})
        EXPECT_FALSE(SpriteHasHalo(s, false)) << s;
}

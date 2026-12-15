// Sprite light table and setcorona semantics.  1x t_func.c:4386, p_lights.c:511.
#include <gtest/gtest.h>
#include "hardware/hw_spritelight.h"

class SpriteLight : public ::testing::Test { protected: void SetUp() { SpriteLight_Reset(); } };

TEST_F(SpriteLight, Defaults)
{
  EXPECT_EQ(SPLGT_rocket, sprite_light[LT_ROCKET].splgt_flags);
  EXPECT_FLOAT_EQ(120.0f, sprite_light[LT_ROCKET].dynamic_radius);
  EXPECT_FLOAT_EQ(14400.0f, sprite_light[LT_ROCKET].dynamic_sqrradius);
  EXPECT_EQ(0xf7, sprite_light[LT_ROCKET].dynamic_color.red);
  EXPECT_EQ(0x40, sprite_light[LT_ROCKET].dynamic_color.alpha);
  EXPECT_FLOAT_EQ(27.0f, sprite_light[LT_BLUETALL].light_yoffset);
  EXPECT_FLOAT_EQ(-8.0f, sprite_light[LT_CHDL].light_yoffset);
  EXPECT_EQ(0, sprite_light[LT_KFR1 + 0].impl_flags);
}

TEST_F(SpriteLight, SpriteMap)
{
  EXPECT_EQ(LT_ROCKET, SpriteLight_ForSprite(SPR_MISL));
  EXPECT_EQ(LT_GREENBALL, SpriteLight_ForSprite(SPR_TFOG));
  EXPECT_EQ(LT_CANDLEABRE, SpriteLight_ForSprite(SPR_CBRA));
  EXPECT_EQ(LT_FX17, SpriteLight_ForSprite(SPR_FX17));
  EXPECT_EQ(LT_KFR1, SpriteLight_ForSprite(SPR_KFR1));
  EXPECT_EQ(LT_NOLIGHT, SpriteLight_ForSprite(SPR_PLAY));
}

TEST_F(SpriteLight, ColorSetsDefaultAlphaAndFlags)
{
  sprite_light[LT_PLASMA].splgt_flags = 0;
  SpriteLight_SetField(LT_PLASMA, 3, 0, 0, true, "00ff8000");
  EXPECT_EQ(0xff, sprite_light[LT_PLASMA].corona_color.alpha);       // Phobiata fix
  EXPECT_EQ(0xff, sprite_light[LT_PLASMA].corona_color.red);
  EXPECT_EQ(SPLGT_dynamic | SPLGT_corona | SPLT_light, sprite_light[LT_PLASMA].splgt_flags);  // Chex fix
  EXPECT_TRUE(sprite_light[LT_PLASMA].impl_flags & SLI_changed);
}

TEST_F(SpriteLight, RadiusAndOutOfRange)
{
  SpriteLight_SetField(LT_BFG, 6, 0, 50.0, false, 0);
  EXPECT_FLOAT_EQ(2500.0f, sprite_light[LT_BFG].dynamic_sqrradius);
  SpriteLight_SetField(NUM_LIGHTS, 6, 0, 50.0, false, 0);  // ignored, no crash
  EXPECT_FALSE(SpriteLight_SetField(LT_BFG, 9, 0, 0, false, 0));
}

TEST_F(SpriteLight, SetAll)
{
  SpriteLight_SetAll(LT_COLUMN, SPLGT_light, 1, 2, 0x00112233, 30, 0x44556677, 40);
  EXPECT_EQ(0xff, sprite_light[LT_COLUMN].corona_color.alpha);
  EXPECT_EQ(0x11, sprite_light[LT_COLUMN].corona_color.red);
  EXPECT_EQ(0x44, sprite_light[LT_COLUMN].dynamic_color.alpha);
  EXPECT_FLOAT_EQ(1600.0f, sprite_light[LT_COLUMN].dynamic_sqrradius);
  EXPECT_TRUE(sprite_light[LT_COLUMN].impl_flags & SLI_type_set);
}

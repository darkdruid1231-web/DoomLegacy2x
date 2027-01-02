/// What the liquids of a level are and where their banks are (include/p_liquid.h).
#include "p_liquid.h"

#include <cmath>

#include <gtest/gtest.h>

/// A rectangle of lava, sector 1, in a room, sector 0
static LiquidMap Pool(float wide, float high)
{
    std::vector<LiquidMap::line_t> lines;
    const float x[5] = {0, wide, wide, 0, 0}, y[5] = {0, 0, high, high, 0};
    for (int i = 0; i < 4; i++)
    {
        LiquidMap::line_t l;
        l.x1 = x[i];
        l.y1 = y[i];
        l.x2 = x[i + 1];
        l.y2 = y[i + 1];
        l.front = 1;
        l.back = 0;
        lines.push_back(l);
    }
    LiquidMap m;
    EXPECT_TRUE(m.Begin(lines, {LIQUID_NONE, LIQUID_LAVA}));
    std::vector<int> at;
    for (int i = 0; i < m.Spots(); i++)
        at.push_back(m.X(i) > 0 && m.X(i) < wide && m.Y(i) > 0 && m.Y(i) < high);
    m.Finish(at);
    return m;
}

TEST(Liquid, KnowsThePictures)
{
    EXPECT_EQ(LIQUID_LAVA, LiquidOfFlat("LAVA3"));
    EXPECT_EQ(LIQUID_LAVA, LiquidOfFlat("X_001"));
    EXPECT_EQ(LIQUID_ACID, LiquidOfFlat("NUKAGE1"));
    EXPECT_EQ(LIQUID_NONE, LiquidOfFlat("FLOOR7_1"));
    EXPECT_EQ(LIQUID_NONE, LiquidOfFlat("LAVA"));
    EXPECT_EQ(LIQUID_NONE, LiquidOfFlat(""));
}

TEST(Liquid, KnowsHowFarTheBankIs)
{
    const LiquidMap m = Pool(1000, 600);
    EXPECT_NEAR(0, m.Shore(0, 300), 0.5f);
    EXPECT_NEAR(100, m.Shore(100, 300), 0.5f);
    EXPECT_NEAR(300, m.Shore(500, 300), 8);
    EXPECT_NEAR(-20, m.Shore(-20, 300), 0.5f);
}

TEST(Liquid, KnowsThePlace)
{
    const LiquidMap pond = Pool(300, 300), lake = Pool(2000, 1500), river = Pool(200, 3000);
    EXPECT_EQ(-1, pond.PoolOf(0));
    EXPECT_EQ(LiquidMap::POND, pond.Pool(pond.PoolOf(1)).place);
    EXPECT_EQ(LiquidMap::LAKE, lake.Pool(lake.PoolOf(1)).place);
    const LiquidMap::pool_t r = river.Pool(river.PoolOf(1));
    EXPECT_EQ(LiquidMap::RIVER, r.place);
    EXPECT_NEAR(1, std::fabs(r.way_y), 0.01f);
    EXPECT_NEAR(200, r.width, 16);
}

TEST(Liquid, IsNotThere)
{
    LiquidMap m;
    EXPECT_FALSE(m.Begin({LiquidMap::line_t()}, {LIQUID_NONE}));
    EXPECT_EQ(-1, m.PoolOf(0));
}

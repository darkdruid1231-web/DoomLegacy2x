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
    m.Finish(at, {});
    return m;
}

TEST(Liquid, KnowsThePictures)
{
    EXPECT_EQ(LIQUID_LAVA, LiquidOfFlat("LAVA3"));
    EXPECT_EQ(LIQUID_LAVA, LiquidOfFlat("X_001"));
    EXPECT_EQ(LIQUID_ACID, LiquidOfFlat("NUKAGE1"));
    EXPECT_EQ(LIQUID_BLUE, LiquidOfFlat("FWATER1"));
    EXPECT_EQ(LIQUID_BLUE, LiquidOfFlat("X_005"));
    EXPECT_EQ(LIQUID_WATER, LiquidOfFlat("FLTWAWA2"));
    EXPECT_EQ(LIQUID_BLOOD, LiquidOfFlat("BLOOD3"));
    EXPECT_EQ(LIQUID_SILT, LiquidOfFlat("SLIME08"));
    EXPECT_EQ(LIQUID_NONE, LiquidOfFlat("SLIME09"));
    EXPECT_EQ(LIQUID_SWAMP, LiquidOfFlat("FLTSLUD2"));
    EXPECT_EQ(LIQUID_SWAMP, LiquidOfFlat("X_009"));
    EXPECT_EQ(LIQUID_SWAMP, LiquidOfFlat("X_010"));
    EXPECT_EQ(LIQUID_BLOOD, LiquidOfFlat("X_012"));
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

/// First east and then north.  The current says the other way round.
TEST(Liquid, RunsAroundTheBend)
{
    const float x[7] = {0, 2000, 2000, 1800, 1800, 0, 0}, y[7] = {0, 0, 2000, 2000, 200, 200, 0};
    std::vector<LiquidMap::line_t> lines;
    for (int i = 0; i < 6; i++)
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
    ASSERT_TRUE(m.Begin(lines, {LIQUID_NONE, LIQUID_WATER}));
    std::vector<int> at;
    for (int i = 0; i < m.Spots(); i++)
        at.push_back(m.X(i) > 0 && m.X(i) < 2000 && m.Y(i) > 0 && m.Y(i) < 2000 && (m.Y(i) < 200 || m.X(i) > 1800));
    LiquidMap::current_t south;
    south.sector = 1;
    south.y = -1;
    m.Finish(at, {south});
    EXPECT_EQ(LiquidMap::RIVER, m.Pool(0).place);
    const WaterFlow::spot_t low = m.spots.at(int((100 - m.low) / m.cell) * m.columns + int((900 - m.left) / m.cell));
    const WaterFlow::spot_t high = m.spots.at(int((1000 - m.low) / m.cell) * m.columns + int((1900 - m.left) / m.cell));
    EXPECT_LT(low.x, -0.2f);
    EXPECT_NEAR(0, low.y, 0.03f);
    EXPECT_LT(high.y, -0.2f);
    EXPECT_NEAR(0, high.x, 0.03f);
}

/// A pool in a room, and behind a wall another room that its light does not reach.
TEST(Liquid, LightStaysInTheRoom)
{
    const float x[3][5] = {{0, 200, 200, 0, 0}, {-200, 260, 260, -200, -200}, {276, 700, 700, 276, 276}};
    const float y[3][5] = {{0, 0, 200, 200, 0}, {-200, -200, 400, 400, -200}, {-200, -200, 400, 400, -200}};
    std::vector<LiquidMap::line_t> lines;
    for (int k = 0; k < 3; k++)
        for (int i = 0; i < 4; i++)
        {
            LiquidMap::line_t l;
            l.x1 = x[k][i];
            l.y1 = y[k][i];
            l.x2 = x[k][i + 1];
            l.y2 = y[k][i + 1];
            l.front = k == 0 ? 1 : k == 1 ? 0 : 2;
            l.back = k == 0 ? 0 : -1;
            lines.push_back(l);
        }
    LiquidMap m;
    ASSERT_TRUE(m.Begin(lines, {LIQUID_NONE, LIQUID_LAVA, LIQUID_NONE}));
    std::vector<int> at;
    for (int i = 0; i < m.Spots(); i++)
        at.push_back(m.X(i) > 268 ? 2 : m.X(i) > 0 && m.X(i) < 200 && m.Y(i) > 0 && m.Y(i) < 200 ? 1 : 0);
    m.Finish(at, {});
    std::vector<LiquidMap::place_of_t> sectors(3);
    sectors.at(1).floor = -32;
    m.Shine(lines, at, sectors);
    ASSERT_FALSE(m.lights.empty());
    EXPECT_GT(m.X(m.Spots() - 1), 600); // the other room is there, and dark
    for (int i = 0; i < m.Spots(); i++)
    {
        const LiquidMap::light_t l = m.lights.at(i);
        if (m.X(i) > 276)
            EXPECT_EQ(LiquidMap::NO_LIGHT + 0, l.far_off);
        else if (m.X(i) > 0 && m.X(i) < 200 && m.Y(i) > 0 && m.Y(i) < 200)
            EXPECT_EQ(0, l.far_off);
        else if (m.X(i) > -190 && m.X(i) < 250 && m.Y(i) > -190 && m.Y(i) < 390)
        {
            EXPECT_LT(l.far_off, 300);
            EXPECT_EQ(-32, l.height);
        }
    }
}

TEST(Liquid, RunsDownWalls)
{
    EXPECT_EQ(LIQUID_ACID, LiquidOfWall("SFALL4").liquid);
    EXPECT_EQ("SFALL4", LiquidOfWall("SFALL4").patch);
    EXPECT_EQ(LIQUID_WATER, LiquidOfWall("WATRWAL2").liquid);
    EXPECT_EQ("WLLWTFL2", LiquidOfWall("WATRWAL2").patch);
    EXPECT_EQ(LIQUID_LAVA, LiquidOfWall("X_FIRE04").liquid);
    EXPECT_EQ("W_248", LiquidOfWall("X_FIRE04").patch);
    EXPECT_EQ(LIQUID_BLUE, LiquidOfWall("WFALL1").liquid);
    EXPECT_EQ(LIQUID_NONE, LiquidOfWall("GSTFONT1").liquid); // a face
    EXPECT_EQ(LIQUID_NONE, LiquidOfWall("SFALL5").liquid);
    EXPECT_EQ(LIQUID_NONE, LiquidOfWall("").liquid);
}

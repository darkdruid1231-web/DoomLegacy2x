/// How water finds its way around what stands in it (include/p_flow.h).
#include "p_flow.h"

#include <cmath>

#include <gtest/gtest.h>

/// A river 60 by 24 squares with a round rock in the middle, and a jet in a corner.
static WaterFlow River(float to_x)
{
    WaterFlow f;
    f.kind = WATER_RIVER;
    f.wind_x = to_x;
    f.wind_y = 0;
    f.columns = 60;
    f.rows = 24;
    f.cell = 40;
    std::vector<char> wet, jets;
    for (int i = 0; i < f.columns * f.rows; i++)
    {
        const int c = i % f.columns, r = i / f.columns;
        wet.push_back(c > 0 && r > 0 && c < 59 && r < 23 && std::hypot(c - 30, r - 12) > 4);
        jets.push_back(c > 45 && c < 49 && r > 18 && r < 22);
    }
    f.Run(wet, jets);
    return f;
}

TEST(Flow, GoesWhereTheLevelSays)
{
    EXPECT_LT(River(-1).At(600, 480).x, -0.5f);
    EXPECT_GT(River(1).At(600, 480).x, 0.5f);
    EXPECT_NEAR(0, River(-1).At(600, 480).y, 0.1f);
}

TEST(Flow, IsFasterBesideARockAndTurnsAroundIt)
{
    const WaterFlow f = River(-1);
    EXPECT_GT(-f.At(1200, 740).x, 1.1f * -f.At(400, 740).x);
    EXPECT_LT(-f.At(1420, 500).x, 0.5f * -f.At(400, 500).x);
    EXPECT_GT(f.At(1400, 620).y, 0.1f);  // upstream of it, away from the middle
    EXPECT_LT(f.At(1000, 620).y, -0.1f); // and back behind it
}

TEST(Flow, IsSlowAtTheBank)
{
    const WaterFlow f = River(-1);
    EXPECT_LT(-f.At(400, 60).x, 0.6f * -f.At(400, 480).x);
    EXPECT_LT(f.At(400, 60).shore, 60);
    EXPECT_GT(f.At(400, 480).shore, 300);
}

TEST(Flow, CarriesFoamDownstream)
{
    const WaterFlow f = River(-1);
    EXPECT_GT(f.At(1880, 800).foam, 0.9f);
    EXPECT_GT(f.At(1600, 800).foam, f.At(2100, 800).foam + 0.3f);
}

TEST(Flow, APondStandsStill)
{
    WaterFlow f;
    f.kind = WATER_POND;
    f.columns = f.rows = 5;
    f.cell = 10;
    std::vector<char> wet(25, 1);
    f.Run(wet, std::vector<char>(25, 0));
    EXPECT_EQ(0, f.At(25, 25).x);
    EXPECT_EQ(0, f.At(25, 25).foam);
    EXPECT_EQ(WATER_ANY, WaterFlow().kind);
    EXPECT_EQ(0, WaterFlow().At(1, 2).x);
}

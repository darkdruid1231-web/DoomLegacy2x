// Sector friction selection rules of 1x P_GetFriction (p_map.c:316-400).
#include <gtest/gtest.h>

#include "friction.h"

using namespace friction;

TEST(Friction, OnlyMbfAndBoomPlayersVary)
{
    EXPECT_TRUE(VariesWithSector(true, true, true, false, false));   // MBF monster
    EXPECT_TRUE(VariesWithSector(true, false, true, true, false));   // Boom player
    EXPECT_FALSE(VariesWithSector(true, false, true, false, false)); // Boom monster
    EXPECT_FALSE(VariesWithSector(true, false, false, true, false)); // vanilla
    EXPECT_FALSE(VariesWithSector(false, true, true, true, false));  // variable friction off
    EXPECT_FALSE(VariesWithSector(true, true, true, true, true));    // noclip / no gravity
}

TEST(Friction, SectorFloor)
{
    EXPECT_TRUE(OnSectorFloor(0, 0, false, false, 0));
    EXPECT_FALSE(OnSectorFloor(1, 0, false, false, 0)); // above the floor
}

TEST(Friction, WaterModelFloorCountsOnlyInMbf)
{
    // on the real floor of a Boom deep water sector: 100 above the floor 0, but on the model floor 100
    EXPECT_TRUE(OnSectorFloor(100, 0, true, true, 100));
    EXPECT_FALSE(OnSectorFloor(100, 0, false, true, 100)); // Boom only: no
    EXPECT_FALSE(OnSectorFloor(100, 0, true, false, 100)); // no model sector
}

TEST(Friction, ThreeDFloor)
{
    // floor slab 64..80, thing 56 high
    EXPECT_TRUE(OnFFloor(80, 80, 136, 64));  // standing on top
    EXPECT_TRUE(OnFFloor(70, 80, 126, 64));  // embedded
    EXPECT_FALSE(OnFFloor(81, 80, 137, 64)); // above
    EXPECT_FALSE(OnFFloor(0, 80, 56, 64));   // below (head under the bottom)
}

TEST(Friction, AirFriction)
{
    EXPECT_FLOAT_EQ(0xFFF0 / 65536.0f, AIR_FRICTION);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

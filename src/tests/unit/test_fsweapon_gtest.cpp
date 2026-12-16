// FraggleScript weapon numbers are 1x's (d_items.h:217), not 2x's weapontype_t order.
#include <gtest/gtest.h>

#include "fsweapon.h"

// 1x d_items.h:217-226 (Doom): fist pistol shotgun chaingun missile plasma bfg chainsaw supershotgun
TEST(FsWeapon, DoomNumbersMapToEngineOrder)
{
    // 2x: fist=0 chainsaw=1 pistol=2 shotgun=3 supershotgun=4 chaingun=5 missile=6 plasma=7 bfg=8
    const int want[9] = {0, 2, 3, 5, 6, 7, 8, 1, 4};
    for (int fs = 0; fs < 9; fs++)
        EXPECT_EQ(want[fs], fsweapon::ToEngine(fs, false)) << "fs weapon " << fs;
}

// 1x d_items.h:228-236 (Heretic): staff goldwand crossbow blaster skullrod phoenixrod mace gauntlets beak
TEST(FsWeapon, HereticNumbersMapToEngineOrder)
{
    // 2x heretic block starts at 9: staff gauntlets goldwand crossbow blaster phoenixrod skullrod mace beak
    const int want[9] = {9, 11, 12, 13, 15, 14, 16, 10, 17};
    for (int fs = 0; fs < 9; fs++)
        EXPECT_EQ(want[fs], fsweapon::ToEngine(fs, true)) << "fs weapon " << fs;
}

TEST(FsWeapon, OutOfRangeIsRejected)
{
    EXPECT_EQ(-1, fsweapon::ToEngine(-1, false));
    EXPECT_EQ(-1, fsweapon::ToEngine(9, false));
    EXPECT_EQ(-1, fsweapon::ToEngine(9, true));
}

TEST(FsWeapon, RoundTrips)
{
    for (int h = 0; h < 2; h++)
        for (int fs = 0; fs < 9; fs++)
            EXPECT_EQ(fs, fsweapon::ToScript(fsweapon::ToEngine(fs, h != 0), h != 0));
}

TEST(FsWeapon, EngineWeaponWithoutScriptNumberReturnsMinusOne)
{
    EXPECT_EQ(-1, fsweapon::ToScript(-1, false));
    EXPECT_EQ(-1, fsweapon::ToScript(100, false));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

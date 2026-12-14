// Monster infight settings, 1x p_enemy.c:205-232, 521-596, p_local.h:460-478, p_map.c:1007-1013.
#include <gtest/gtest.h>

#include "monsterinfight.h"

using namespace monsterinfight;

TEST(MonsterInfight, BehaviorTable)
{
    EXPECT_EQ(INFT_infight, FromBehavior(MB_NORMAL));
    EXPECT_EQ(INFT_coop, FromBehavior(MB_COOP));
    EXPECT_EQ(INFT_infight, FromBehavior(MB_INFIGHT));
    EXPECT_EQ(INFT_coop | INFT_force, FromBehavior(MB_FORCE_COOP));
    EXPECT_EQ(INFT_infight | INFT_force, FromBehavior(MB_FORCE_INFIGHT));
    EXPECT_EQ(INFT_none | INFT_force, FromBehavior(MB_FORCE_NO_INFIGHT));
    EXPECT_EQ(INFT_full_infight, FromBehavior(MB_FULL_INFIGHT));
    EXPECT_EQ(INFT_full_infight | INFT_force, FromBehavior(MB_FORCE_FULL_INFIGHT));
    EXPECT_EQ(INFT_none, FromBehavior(MB_NO_INFIGHT));
}

TEST(MonsterInfight, DehackedYieldsUnlessForced)
{
    // no DEH value: the cvar rules
    EXPECT_EQ(INFT_infight, Resolve(MB_NORMAL, INFT_none));
    EXPECT_EQ(INFT_none, Resolve(MB_NO_INFIGHT, INFT_none));
    // DEH value beats a plain cvar value
    EXPECT_EQ(INFT_coop, Resolve(MB_NORMAL, INFT_coop));
    EXPECT_EQ(INFT_full_infight, Resolve(MB_NO_INFIGHT, INFT_full_infight));
    // but not a forced one; the force bit never survives
    EXPECT_EQ(INFT_none, Resolve(MB_FORCE_NO_INFIGHT, INFT_full_infight));
    EXPECT_EQ(INFT_coop, Resolve(MB_FORCE_COOP, INFT_infight));
}

TEST(MonsterInfight, AnyInfighting)
{
    EXPECT_FALSE(Infighting(INFT_none));
    EXPECT_TRUE(Infighting(INFT_infight));
    EXPECT_TRUE(Infighting(INFT_full_infight));
    EXPECT_FALSE(Infighting(INFT_coop));
}

TEST(MonsterInfight, SameSpeciesMissile)
{
    EXPECT_TRUE(SameSpeciesMissileBlocked(INFT_infight, false));
    EXPECT_TRUE(SameSpeciesMissileBlocked(INFT_coop, false));
    EXPECT_FALSE(SameSpeciesMissileBlocked(INFT_full_infight, false));
    EXPECT_FALSE(SameSpeciesMissileBlocked(INFT_infight, true));
}

TEST(MonsterInfight, CoopProtectsMonstersOnly)
{
    EXPECT_TRUE(CoopProtects(INFT_coop, false, false));
    EXPECT_FALSE(CoopProtects(INFT_coop, true, false));
    EXPECT_FALSE(CoopProtects(INFT_coop, false, true));
    EXPECT_FALSE(CoopProtects(INFT_infight, false, false));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

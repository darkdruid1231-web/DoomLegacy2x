// Tests for the voodoo doll rules.  1x p_map.c:255-300, p_inter.c:1027, 2765.
#include <gtest/gtest.h>
#include "voodoo.h"

using namespace voodoo;

TEST(Voodoo, OnlyTargetAndAutoRetarget)
{
    EXPECT_FALSE(Retargets(VANILLA));
    EXPECT_FALSE(Retargets(MULTISPAWN));
    EXPECT_TRUE(Retargets(TARGET));
    EXPECT_TRUE(Retargets(AUTO));
}

TEST(Voodoo, InstadeathEffects)
{
    Telefrag die = TelefragEffect(0, false);
    EXPECT_EQ(10000, die.damage);
    EXPECT_EQ(0, die.stun);
    Telefrag dmg = TelefragEffect(1, false);
    EXPECT_EQ(20, dmg.damage);
    EXPECT_EQ(36, dmg.stun);
    Telefrag zap = TelefragEffect(2, true); // not blocked in deathmatch, only Die is
    EXPECT_EQ(5, zap.damage);
    EXPECT_EQ(72, zap.stun);
}

TEST(Voodoo, DeathmatchBlocksTheFatalDamage)
{
    EXPECT_EQ(0, TelefragEffect(0, true).damage);
    EXPECT_EQ(0, TelefragEffect(7, true).damage); // unknown values behave as Die
}

TEST(Voodoo, DamageRoute)
{
    EXPECT_EQ(TO_VICTIM, DamageRoute(VANILLA, true, true));
    EXPECT_EQ(TO_VICTIM, DamageRoute(MULTISPAWN, true, true));
    EXPECT_EQ(TO_SOURCE_PLAYER, DamageRoute(TARGET, true, true));
    EXPECT_EQ(TO_LAST_TRIGGER, DamageRoute(TARGET, false, true));
    EXPECT_EQ(TO_VICTIM, DamageRoute(AUTO, false, false));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

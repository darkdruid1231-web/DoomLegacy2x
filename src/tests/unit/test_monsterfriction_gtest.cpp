// Monster friction of 1x p_enemy.c (friction_table:534, P_MoveActor:1262-1380).
#include <gtest/gtest.h>
#include "monsterfriction.h"

using namespace monsterfriction;

static const int NE = 47000;

TEST(MonsterFriction, ModesFollowTheTable)  // p_enemy.c:534
{
    EXPECT_FALSE(ModeFor(0, false).friction);
    Mode mbf = ModeFor(1, false);
    EXPECT_TRUE(mbf.friction);
    EXPECT_TRUE(mbf.enemyfactor);
    EXPECT_FALSE(mbf.momentum);
    Mode mom = ModeFor(2, false); // the 1x default
    EXPECT_TRUE(mom.friction);
    EXPECT_TRUE(mom.momentum);
    EXPECT_FALSE(mom.enemyfactor);
    EXPECT_FALSE(ModeFor(3, false).friction);
    EXPECT_TRUE(ModeFor(20, true).friction);
    EXPECT_FALSE(ModeFor(20, false).friction);
}

TEST(MonsterFriction, DefaultFirstStepFullSpeedAndAMomentumShare)
{
    Step s = Walk(ModeFor(2, false), 8, NE, NE, 0.90625f, 1.0f, true, true);
    EXPECT_EQ(s.speed, 8);
    EXPECT_EQ(s.addx, int(8 * NE * 0.046875f)); // 17625: the slide seen in 1x (0.27 units)
    EXPECT_EQ(s.addy, s.addx);
}

TEST(MonsterFriction, MovingMonsterWalksHalfSpeedAndKeepsSliding)
{
    Step s = Walk(ModeFor(2, false), 8, NE, NE, 0.90625f, 1.0f, false, true);
    EXPECT_EQ(s.speed, 4);
    EXPECT_GT(s.addx, 0);
}

TEST(MonsterFriction, MbfModelPutsMudIntoSpeed)
{
    Step s = Walk(ModeFor(1, false), 8, NE, NE, 0.5f, 0.25f, true, true);
    EXPECT_EQ(s.speed, 5); // (0.25-1)*0.5+1 = 0.625
    EXPECT_EQ(s.addx, 0);
}

TEST(MonsterFriction, MbfModelPutsIceIntoMomentum)
{
    Step s = Walk(ModeFor(1, false), 8, NE, 0, 0.98f, 1.0f, true, true);
    EXPECT_EQ(s.speed, 0); // momf 0.25 > 0: all of it goes into momentum (1x sets speed 0)
    EXPECT_GT(s.addx, 0);
}

TEST(MonsterFriction, IceAtAWallGivesNoMomentum)
{
    Step s = Walk(ModeFor(2, false), 8, NE, NE, 0.98f, 1.0f, true, false);
    EXPECT_EQ(s.addx, 0);
    EXPECT_EQ(s.speed, 8);
}

TEST(MonsterFriction, NoneKeepsTheVanillaStep)
{
    // friction disabled: the caller does not call Walk
    EXPECT_FALSE(ModeFor(0, true).friction);
}

TEST(DoorStuck, RollsOnlyWhenGoodAndEnabled)  // p_enemy.c:1458
{
    EXPECT_FALSE(DoorStuckRolls(2, false));
    EXPECT_FALSE(DoorStuckRolls(0, true));
    EXPECT_TRUE(DoorStuckRolls(1, true));
    EXPECT_TRUE(DoorStuckRolls(2, true));
}

TEST(DoorStuck, BoomFailsOneInFour)  // p_enemy.c:1472
{
    EXPECT_FALSE(DoorStuckGood(2, 4, false));
    EXPECT_TRUE(DoorStuckGood(2, 5, false));
}

TEST(DoorStuck, MbfXorsTheBlockingLine)  // p_enemy.c:1468
{
    EXPECT_TRUE(DoorStuckGood(1, 230, false));
    EXPECT_FALSE(DoorStuckGood(1, 229, false));
    EXPECT_FALSE(DoorStuckGood(1, 230, true));
    EXPECT_TRUE(DoorStuckGood(1, 229, true));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

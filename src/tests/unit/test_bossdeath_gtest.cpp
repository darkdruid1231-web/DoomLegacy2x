// A_BossDeath rules of 1x (p_enemy.c:5992-6267).
#include <gtest/gtest.h>

#include "bossdeath.h"

using namespace bossdeath;

// Ultimate Doom rules (episode 4 exists), 1x p_enemy.c:6063
TEST(BossDeath, DoomEpisodeBosses)
{
    EXPECT_EQ(LOWER_FLOOR_666, Decide(false, false, 1, 8, E1M8_BOSS, OTHER));  // Barons
    EXPECT_EQ(EXIT_LEVEL, Decide(false, false, 2, 8, E2M8_BOSS, OTHER));       // Cyberdemon
    EXPECT_EQ(EXIT_LEVEL, Decide(false, false, 3, 8, E3M8_BOSS, OTHER));       // Spider Mastermind
    EXPECT_EQ(BLAZE_DOOR_666, Decide(false, false, 4, 6, E4M6_BOSS, OTHER));   // E4M6 Cyberdemon
    EXPECT_EQ(LOWER_FLOOR_666, Decide(false, false, 4, 8, E4M8_BOSS, OTHER));  // E4M8 Spider
}

TEST(BossDeath, WrongBossOrMapDoesNothing)
{
    EXPECT_EQ(NONE, Decide(false, false, 1, 8, E2M8_BOSS, OTHER)); // a Cyberdemon does not end E1M8
    EXPECT_EQ(NONE, Decide(false, false, 1, 7, E1M8_BOSS, OTHER)); // wrong map
    EXPECT_EQ(NONE, Decide(false, false, 4, 7, E4M8_BOSS, OTHER));
    EXPECT_EQ(NONE, Decide(false, false, 2, 8, 0, OTHER));         // no boss flag
    // episodes beyond 4: every boss on map 8 ends the map
    EXPECT_EQ(EXIT_LEVEL, Decide(false, false, 5, 8, 0, OTHER));
    EXPECT_EQ(NONE, Decide(false, false, 5, 7, 0, OTHER));
}

// p_enemy.c:6030: shareware/registered Doom do not look at the boss flags except to keep the
// Baron from ending E2 and E3 ("Doomsday of UAC" bug)
TEST(BossDeath, OldRulesAcceptAnyBossOnMap8)
{
    EXPECT_EQ(LOWER_FLOOR_666, Decide(false, true, 1, 8, 0, OTHER));
    EXPECT_EQ(LOWER_FLOOR_666, Decide(false, true, 1, 8, E1M8_BOSS, OTHER));
    EXPECT_EQ(EXIT_LEVEL, Decide(false, true, 2, 8, E2M8_BOSS, OTHER));
    EXPECT_EQ(NONE, Decide(false, true, 2, 8, E1M8_BOSS, OTHER)); // Baron on E2M8
    EXPECT_EQ(NONE, Decide(false, true, 3, 7, E3M8_BOSS, OTHER));
}

// p_enemy.c:5995, 6163
TEST(BossDeath, Doom2Map07)
{
    EXPECT_EQ(LOWER_FLOOR_666, Decide(true, false, 1, 7, MAP07_BOSS1, FATSO));
    EXPECT_EQ(RAISE_FLOOR_667, Decide(true, false, 1, 7, MAP07_BOSS2, BABY));
    EXPECT_EQ(NONE, Decide(true, false, 1, 8, MAP07_BOSS1, FATSO));
    EXPECT_EQ(NONE, Decide(true, false, 1, 7, 0, OTHER)); // no flag
}

TEST(BossDeath, FlagWithoutMatchingTypeEndsTheMap)
{
    // a dehacked monster with the MAP07 flag but another type falls through to the exit
    EXPECT_EQ(EXIT_LEVEL, Decide(true, false, 1, 7, MAP07_BOSS1, OTHER));
}

TEST(BossDeath, KeenWorksOnAnyDoom2Map)
{
    EXPECT_EQ(OPEN_DOOR_666, Decide(true, false, 1, 32, 0, KEEN));
    EXPECT_EQ(OPEN_DOOR_666, Decide(true, false, 1, 5, 0, KEEN)); // "not limited to MAP32" (p_enemy.c:5987)
    EXPECT_EQ(NONE, Decide(false, false, 1, 8, 0, KEEN));         // not in Doom 1 without E1M8 flag
}

// p_enemy.c:6118
TEST(BossDeath, OtherBossMustFinishItsDeath)
{
    EXPECT_FALSE(OtherBossStillAlive(-10, true, true));
    EXPECT_TRUE(OtherBossStillAlive(5, true, true));
    EXPECT_TRUE(OtherBossStillAlive(-10, false, true)); // dying, not yet a corpse
    EXPECT_TRUE(OtherBossStillAlive(-10, true, false)); // still in its death frames
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

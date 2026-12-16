// Characterises 1x's MBF chase direction rules (p_enemy.c:1651-2018).
#include <gtest/gtest.h>

#include "monsterai.h"

using namespace monsterai;

// p_enemy.c:1945
TEST(MonsterAi, FriendKeepsDistance)
{
    EXPECT_TRUE(KeepsDistanceFromFriend(true, 100 * FRACUNIT, 128 * FRACUNIT, false, false));
    EXPECT_FALSE(KeepsDistanceFromFriend(true, 128 * FRACUNIT, 128 * FRACUNIT, false, false));
    EXPECT_FALSE(KeepsDistanceFromFriend(false, 10 * FRACUNIT, 128 * FRACUNIT, false, false));
    EXPECT_FALSE(KeepsDistanceFromFriend(true, 10 * FRACUNIT, 128 * FRACUNIT, true, false)); // crowded lift
    EXPECT_FALSE(KeepsDistanceFromFriend(true, 10 * FRACUNIT, 128 * FRACUNIT, false, true)); // crusher
}

// p_enemy.c:1972
TEST(MonsterAi, BacksAwayFromMelee)
{
    BackingInput i = {true, true, false, false, 100 * FRACUNIT, MELEERANGE, false, false};
    EXPECT_TRUE(BacksAway(i)); // 100 < 128: target without missile, close
    i.dist = 128 * FRACUNIT;
    EXPECT_FALSE(BacksAway(i)); // exactly 2 * melee range
    i.target_has_missile = true;
    i.dist = 10 * FRACUNIT;
    EXPECT_FALSE(BacksAway(i)); // a shooter is not feared
}

TEST(MonsterAi, BacksAwayFromFistOrChainsaw)
{
    BackingInput i = {true, true, false, true, 150 * FRACUNIT, MELEERANGE, true, true};
    EXPECT_TRUE(BacksAway(i)); // 150 < 192
    i.weapon_flees = false;
    EXPECT_FALSE(BacksAway(i));
    i.weapon_flees = true;
    i.dist = 192 * FRACUNIT;
    EXPECT_FALSE(BacksAway(i));
}

TEST(MonsterAi, BackingNeedsOptionMissileAndNotSkull)
{
    BackingInput i = {true, true, false, false, 10 * FRACUNIT, MELEERANGE, false, false};
    i.backing_on = false;
    EXPECT_FALSE(BacksAway(i));
    i.backing_on = true;
    i.actor_has_missile = false;
    EXPECT_FALSE(BacksAway(i));
    i.actor_has_missile = true;
    i.actor_is_skull = true;
    EXPECT_FALSE(BacksAway(i));
}

TEST(MonsterAi, StrafeCountAndMoveCount)
{
    EXPECT_EQ(5, StrafeCount(0x35));
    EXPECT_EQ(0, StrafeCount(0xF0));
    EXPECT_EQ(7, MoveCountWhileStrafing(3, 7));
    EXPECT_EQ(3, MoveCountWhileStrafing(3, 0));
}

// p_enemy.c:1938
TEST(MonsterAi, DropoffAvoidance)
{
    const int h = FRACUNIT;
    EXPECT_TRUE(WantsDropoffAvoidance(true, 100 * h, 50 * h, 100 * h, false));
    EXPECT_FALSE(WantsDropoffAvoidance(true, 100 * h, 76 * h, 100 * h, false)); // only 24 high
    EXPECT_FALSE(WantsDropoffAvoidance(true, 100 * h, 50 * h, 101 * h, false)); // in the air
    EXPECT_FALSE(WantsDropoffAvoidance(true, 100 * h, 50 * h, 100 * h, true));  // flyer
    EXPECT_FALSE(WantsDropoffAvoidance(false, 100 * h, 50 * h, 100 * h, false));
}

// p_enemy.c:1680
TEST(MonsterAi, DropSide)
{
    const int h = FRACUNIT;
    EXPECT_EQ(1, DropSide(0, 100 * h, 100 * h));   // front lower, monster on the back floor
    EXPECT_EQ(-1, DropSide(100 * h, 0, 100 * h));  // back lower
    EXPECT_EQ(0, DropSide(80 * h, 100 * h, 100 * h)); // step of 20, not a dropoff
    EXPECT_EQ(0, DropSide(0, 50 * h, 100 * h));    // monster touches neither floor
}

// p_enemy.c:2153
TEST(MonsterAi, IgnorePlayerStopsTheSearch)
{
    EXPECT_FALSE(LooksForPlayers(true));
    EXPECT_TRUE(LooksForPlayers(false));
}

// p_enemy.c:2231-2240
TEST(MonsterAi, ShadowSneaking)
{
    const int melee = 64 * FRACUNIT;
    EXPECT_TRUE(ShadowPlayerSneaking(2 * melee + 1, 4 * FRACUNIT, melee));
    EXPECT_FALSE(ShadowPlayerSneaking(2 * melee, 4 * FRACUNIT, melee));      // not farther than 2 melee ranges
    EXPECT_FALSE(ShadowPlayerSneaking(3 * melee, 5 * FRACUNIT, melee));      // fast enough to be noticed
}

TEST(MonsterAi, ShadowRoll)
{
    EXPECT_TRUE(ShadowPlayerUnnoticed(224));
    EXPECT_FALSE(ShadowPlayerUnnoticed(225));
}

TEST(MonsterAi, ShadowTestsOnlyInHereticHexen)
{
    EXPECT_FALSE(ShadowTestsApply(false, true)); // Doom spectre/partial invisibility is not special
    EXPECT_TRUE(ShadowTestsApply(true, true));
    EXPECT_FALSE(ShadowTestsApply(true, false));
}

// p_inter.c:3568-3590
TEST(MonsterAi, DamageAngerExceptions)
{
    EXPECT_TRUE(HereticHexenBossNeverAngers(true, true));
    EXPECT_FALSE(HereticHexenBossNeverAngers(true, false));
    EXPECT_FALSE(HereticHexenBossNeverAngers(false, true)); // Doom bosses do make monsters angry

    EXPECT_TRUE(HexenNeverRetaliates(true, true, false, false, false));  // bishop
    EXPECT_TRUE(HexenNeverRetaliates(true, false, true, false, false));  // minotaur
    EXPECT_TRUE(HexenNeverRetaliates(true, false, false, true, false));  // centaur hit by a leader
    EXPECT_TRUE(HexenNeverRetaliates(true, false, false, false, true));  // leader hit by a centaur
    EXPECT_FALSE(HexenNeverRetaliates(true, false, false, false, false));
    EXPECT_FALSE(HexenNeverRetaliates(false, true, true, true, true));   // not in Heretic or Doom
}

// 1x p_enemy.c:2553-2572 slow_react.
TEST(SlowReact, OffDoesNothing)
{
    monsterai::SlowReact r = monsterai::SlowReactDelay(0, 8, 8, 255);
    EXPECT_FALSE(r.delay);
    EXPECT_EQ(8u, r.reactiontime);
}

TEST(SlowReact, FirstSightingAddsRandomDelay)
{
    // level 3: srt = 15; roll 0 -> 15>>4 = 0; roll 255 -> (15 + 255*45/256)>>4 = (15+44)>>4 = 3
    monsterai::SlowReact r = monsterai::SlowReactDelay(3, 8, 8, 0);
    EXPECT_TRUE(r.delay);
    EXPECT_EQ(8u, r.reactiontime);
    r = monsterai::SlowReactDelay(3, 8, 8, 255);
    EXPECT_TRUE(r.delay);
    EXPECT_EQ(11u, r.reactiontime);
    // level 15: srt = 75; roll 255 -> (75 + (255*225>>8)) >> 4 = (75+224)>>4 = 18
    r = monsterai::SlowReactDelay(15, 8, 8, 255);
    EXPECT_EQ(26u, r.reactiontime);
}

TEST(SlowReact, CountsDownThenReleases)
{
    monsterai::SlowReact r = monsterai::SlowReactDelay(3, 11, 8, 0);
    EXPECT_TRUE(r.delay);
    EXPECT_EQ(10u, r.reactiontime);
    r = monsterai::SlowReactDelay(3, 10, 8, 0);
    EXPECT_TRUE(r.delay);
    EXPECT_EQ(9u, r.reactiontime);
    r = monsterai::SlowReactDelay(3, 9, 8, 0);
    EXPECT_FALSE(r.delay); // reached info reactiontime: proceed to chase
    EXPECT_EQ(8u, r.reactiontime);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

// The frag tables of the `frags` and `teamfrags` commands (1x hu_stuff.c:1184-1230).
#include <gtest/gtest.h>
#include "fragtable.h"

using namespace fragtable;

static Player P(int num, const char *name, int team, std::map<int, int> frags)
{
    Player p;
    p.number = num;
    p.name = name;
    p.team = team;
    p.frags = frags;
    return p;
}

TEST(FragTable, CommandsAreRefusedOutsideDeathmatch)
{
    EXPECT_FALSE(FragsAllowed(false));
    EXPECT_TRUE(FragsAllowed(true));
    EXPECT_FALSE(TeamFragsAllowed(false, true));
    EXPECT_FALSE(TeamFragsAllowed(true, false));
    EXPECT_TRUE(TeamFragsAllowed(true, true));
}

TEST(FragTable, PlayerLinesExactFormat)
{
    std::vector<Player> p = {P(1, "Ann", 0, {{1, -2}, {2, 5}}), P(2, "Bob", 0, {{1, 12}})};
    std::vector<std::string> l = PlayerLines(p);
    // printf("%-16s", name) then printf(" %3d", n) per player
    EXPECT_EQ("Ann" + std::string(13, ' ') + "  -2" + "   5", l[0]);
    EXPECT_EQ("Bob" + std::string(13, ' ') + "  12" + "   0", l[1]);
}

TEST(FragTable, LongNamesAreNotCut)
{
    std::vector<Player> p = {P(1, "AVeryLongPlayerNameIndeed", 0, {})};
    EXPECT_EQ("AVeryLongPlayerNameIndeed   0", PlayerLines(p)[0]);
}

TEST(FragTable, TeamLinesSumTheFragsBetweenTeams)
{
    // team 1: Ann, Cy; team 2: Bob.  Ann fragged Bob 3, Cy fragged Bob 4, Bob fragged Ann 2.
    std::vector<Player> p = {P(1, "Ann", 1, {{2, 3}}), P(2, "Bob", 2, {{1, 2}}), P(3, "Cy", 1, {{2, 4}})};
    std::vector<std::string> names = {"none", "red", "blue"};
    std::vector<std::string> l = TeamLines(p, names);
    ASSERT_EQ(2u, l.size());
    EXPECT_EQ("red        0   7", l[0]);
    EXPECT_EQ("blue       2   0", l[1]);
}

TEST(FragTable, OnlyTeamsWithPlayersAppearAndUnknownNamesGetANumber)
{
    std::vector<Player> p = {P(1, "Ann", 5, {{1, 1}})};
    std::vector<std::string> l = TeamLines(p, {"a", "b"});
    ASSERT_EQ(1u, l.size());
    EXPECT_EQ("team 5     1", l[0]);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

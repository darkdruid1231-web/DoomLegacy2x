/// Assault: how a goal is taken and who wins (include/assault.h).
#include "assault.h"

#include <gtest/gtest.h>

using namespace assault;

/// Tics until the goal is taken, or -1.
static int Until(int players, int whole)
{
    int work = 0;
    for (int i = 1; i < 2000; i++)
        if (Work(work, players, 0, whole))
            return i;
    return -1;
}

static Done Took(std::initializer_list<int> at)
{
    Done d;
    for (int t : at)
        d.at[d.goals++] = t;
    return d;
}

TEST(Assault, MoreAreFasterUpToThree)
{
    const int whole = Whole(20);
    EXPECT_EQ(700, Until(1, whole));
    EXPECT_EQ(467, Until(2, whole)); // 13 seconds
    EXPECT_EQ(382, Until(3, whole)); // 11
    EXPECT_EQ(382, Until(6, whole));
    EXPECT_EQ(-1, Until(0, whole));
}

TEST(Assault, NothingMovesWhileBothAreThere)
{
    int work = 100;
    EXPECT_FALSE(Work(work, 3, 1, Whole(20)));
    EXPECT_EQ(100, work);
}

TEST(Assault, ThirdsStay)
{
    const int whole = Whole(3);
    int work = whole / 3 + 20;
    for (int i = 0; i < 50; i++)
        Work(work, 0, 0, whole);
    EXPECT_EQ(whole / 3, work);
    work = whole * 2 / 3 + 30;
    Work(work, 0, 2, whole);
    EXPECT_EQ(whole * 2 / 3, work);
    work = whole / 3 - 1;
    for (int i = 0; i < 50; i++)
        Work(work, 0, 1, whole);
    EXPECT_EQ(0, work);
}

TEST(Assault, MoreGoalsWin)
{
    EXPECT_EQ(OPEN, Decide(Took({10, 20}), Took({5}), 3, false));
    EXPECT_EQ(FIRST, Decide(Took({10, 20}), Took({5}), 3, true));
    EXPECT_EQ(SECOND, Decide(Took({10}), Took({50, 60}), 3, false));
}

TEST(Assault, AsManyGoalsTheFasterSideWins)
{
    EXPECT_EQ(SECOND, Decide(Took({10, 20}), Took({15, 19}), 3, false));
    EXPECT_EQ(OPEN, Decide(Took({10, 20}), Took({15, 21}), 3, false)); // one more would do
    EXPECT_EQ(FIRST, Decide(Took({10, 20}), Took({15, 21}), 3, true));
    EXPECT_EQ(DRAW, Decide(Took({10, 20}), Took({15, 20}), 3, true));
    EXPECT_EQ(DRAW, Decide(Took({}), Took({}), 3, true));
}

TEST(Assault, TakingAllWithTheLastChanceWins)
{
    EXPECT_EQ(SECOND, Decide(Took({10, 20, 30}), Took({10, 20, 34}), 3, true));
}

TEST(Assault, BlueBegins)
{
    Match m;
    EXPECT_EQ(sides::BLUE, m.Attacker());
    EXPECT_EQ(sides::RED, m.Defender());
    m.round = 1;
    EXPECT_EQ(sides::RED, m.Attacker());
    m.result = SECOND;
    EXPECT_EQ(sides::RED, m.Winner());
    EXPECT_FALSE(m.Peace()); // not played here
}

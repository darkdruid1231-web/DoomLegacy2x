/// Domination: how a post changes hands (include/dom.h).
#include "dom.h"

#include <gtest/gtest.h>

using namespace dom;
using sides::BLUE;
using sides::EITHER;
using sides::RED;

/// Tics until somebody has the post, or -1.
static int Until(Post &p, int blue, int red, int whole, int most = 1000)
{
    for (int i = 1; i <= most; i++)
        if (Work(p, blue, red, whole) != EITHER)
            return i;
    return -1;
}

TEST(Dom, OnePlayerNeedsTheTimeAndMoreAreFaster)
{
    const int whole = Whole(2);
    Post one, two, three, five;
    EXPECT_EQ(70, Until(one, 1, 0, whole));
    EXPECT_EQ(BLUE, one.owner);
    EXPECT_EQ(47, Until(two, 0, 2, whole));
    EXPECT_EQ(RED, two.owner);
    EXPECT_EQ(35, Until(three, 3, 0, whole));
    EXPECT_EQ(35, Until(five, 5, 0, whole));
}

TEST(Dom, AtOnce)
{
    Post p;
    EXPECT_EQ(RED, Work(p, 0, 1, Whole(0)));
    EXPECT_EQ(BLUE, Work(p, 1, 0, Whole(0)));
}

TEST(Dom, NothingMovesWhileBothAreThere)
{
    const int whole = Whole(2);
    Post p;
    p.owner = RED;
    Until(p, 1, 0, whole, 30);
    const int work = p.work;
    EXPECT_EQ(-1, Until(p, 2, 1, whole));
    EXPECT_EQ(work, p.work);
    EXPECT_EQ(RED, p.owner);
    EXPECT_EQ(BLUE, p.taker);
    EXPECT_EQ(40, Until(p, 1, 0, whole));
}

TEST(Dom, ItFallsBackWhenTheyLeaveAndFasterWithItsOwner)
{
    const int whole = Whole(2);
    Post p;
    p.owner = RED;
    Until(p, 1, 0, whole, 40);
    EXPECT_EQ(-1, Until(p, 0, 0, whole, 39));
    EXPECT_EQ(BLUE, p.taker);
    EXPECT_EQ(EITHER, Work(p, 0, 0, whole));
    EXPECT_EQ(EITHER, p.taker);
    Until(p, 1, 0, whole, 40);
    EXPECT_EQ(-1, Until(p, 0, 1, whole, 20));
    EXPECT_EQ(EITHER, p.taker);
    EXPECT_EQ(0, p.work);
    EXPECT_EQ(RED, p.owner);
}

TEST(Dom, TheOtherSideUndoesTheWorkFirst)
{
    const int whole = Whole(2);
    Post p;
    Until(p, 1, 0, whole, 40);
    EXPECT_EQ(90, Until(p, 0, 1, whole)); // 20 and 70
    EXPECT_EQ(RED, p.owner);
}

TEST(Dom, TheOwnerStandingThereChangesNothing)
{
    Post p;
    p.owner = BLUE;
    EXPECT_EQ(-1, Until(p, 1, 0, Whole(2)));
    EXPECT_EQ(BLUE, p.owner);
}

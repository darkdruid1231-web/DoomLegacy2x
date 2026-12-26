// Which player takes over when the host leaves (include/successor.h).
#include <gtest/gtest.h>

#include "successor.h"

using successor::Choose;

TEST(Successor, NobodyToChoose)
{
    EXPECT_EQ(-1, Choose({}, -1));
}

TEST(Successor, LowestPingWins)
{
    EXPECT_EQ(3, Choose({{2, 120, false}, {3, 40, false}}, -1));
}

TEST(Successor, SimilarPingsGoByNumber)
{
    EXPECT_EQ(2, Choose({{3, 20, false}, {2, 45, false}}, -1));
}

TEST(Successor, SmallChangesKeepTheChoice)
{
    EXPECT_EQ(3, Choose({{2, 20, false}, {3, 45, false}}, 3));
}

TEST(Successor, AClearlyBetterPingTakesItsPlace)
{
    EXPECT_EQ(2, Choose({{2, 20, false}, {3, 50, false}}, 3));
}

TEST(Successor, ThePreferredOneWinsWhateverThePing)
{
    EXPECT_EQ(4, Choose({{2, 10, false}, {4, 300, true}}, 2));
}

TEST(Successor, OneWhomOthersCannotReachIsPassedOver)
{
    EXPECT_EQ(3, Choose({{2, 10, true, 1}, {3, 200, false, 0}}, 2));
}

TEST(Successor, IfNobodyCanBeReachedByAllTheFewestFailuresWin)
{
    EXPECT_EQ(3, Choose({{2, 10, false, 2}, {3, 200, false, 1}}, -1));
}

TEST(Successor, AChoiceWhoHasGoneIsReplaced)
{
    EXPECT_EQ(2, Choose({{2, 50, false}}, 3));
}

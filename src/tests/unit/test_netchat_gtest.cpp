// Tests for netchat: who sees a chat message, and how it is printed (1x hu_stuff.c:349).
#include <gtest/gtest.h>
#include "netchat.h"

using namespace netchat;

TEST(Chat, BroadcastIsSeenByEverybody)
{ // hu_stuff.c:379 to==255
    EXPECT_TRUE(ShouldShow(1, 0, 2, 0, 1));
    EXPECT_TRUE(ShouldShow(1, 0, 7, 0, 0));
}

TEST(Chat, PrivateGoesToTheTargetAndTheSenderOnly)
{ // hu_stuff.c:377-379
    EXPECT_TRUE(ShouldShow(1, 3, 3, 0, 0));
    EXPECT_TRUE(ShouldShow(1, 3, 1, 0, 0)) << "the sender sees it too";
    EXPECT_FALSE(ShouldShow(1, 3, 2, 0, 0));
}

TEST(Chat, TeamMessageGoesToTheSendersTeam)
{ // hu_stuff.c:380 ST_SameTeam
    EXPECT_TRUE(ShouldShow(1, -1, 2, 4, 4));
    EXPECT_FALSE(ShouldShow(1, -1, 2, 4, 5));
    EXPECT_TRUE(ShouldShow(1, -1, 1, 4, 4));
}

TEST(Chat, FormatMatches1x)
{ // hu_stuff.c:365-383
    EXPECT_EQ("\3Bob All: hi\n", Format("Bob", 0, "hi"));
    EXPECT_EQ("\3Bob Team: hi\n", Format("Bob", -2, "hi"));
    EXPECT_EQ("\3Bob: hi\n", Format("Bob", 3, "hi"));
}

TEST(Chat, LongMessagesAreCut)
{
    EXPECT_EQ(255u, Clean(std::string(1000, 'x')).size());
    EXPECT_EQ("ab", Clean(std::string("ab\0cd", 5)));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

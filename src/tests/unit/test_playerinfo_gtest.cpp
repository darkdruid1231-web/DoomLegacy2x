// The line printed by `playerinfo` (1x d_clisrv.c:3523).
#include <gtest/gtest.h>
#include "playerinfo.h"

TEST(PlayerInfoLine, FormatsNumberAndNodeInTwoColumns)
{
    EXPECT_EQ("num: 1  node: 0  Bruce", playerinfo::Line(false, 1, 0, "Bruce"));
    EXPECT_EQ("num:12  node:31  A B", playerinfo::Line(false, 12, 31, "A B"));
}

TEST(PlayerInfoLine, ServerPlayerIsMarkedWhite)
{
    EXPECT_EQ("\2num: 2  node: 0  Host", playerinfo::Line(true, 2, 0, "Host"));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

// Tests for the restartlevel rules (1x d_netcmd.c:806 Command_Restart_f).
#include <gtest/gtest.h>
#include "restartlevel.h"

using namespace restartlevel;

TEST(RestartLevel, WorksInASingleplayerLevel) { EXPECT_EQ(OK, Check(false, true)); }
TEST(RestartLevel, RefusedInANetgame)
{ // 1x checks netgame before the state
    EXPECT_EQ(NOT_IN_NET, Check(true, true));
    EXPECT_EQ(NOT_IN_NET, Check(true, false));
}
TEST(RestartLevel, RefusedOutsideALevel) { EXPECT_EQ(NOT_IN_LEVEL, Check(false, false)); }
int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

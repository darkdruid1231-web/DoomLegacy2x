// Tests for the exitlevel rules (1x d_netcmd.c:922 Command_ExitLevel_f, g_game.c:2554 G_ExitLevel).
#include <gtest/gtest.h>
#include "exitlevel.h"

using namespace exitlevel;

TEST(ExitLevel, OnlyTheServerMayExit)
{
    Verdict v = Check(false, true, false);
    EXPECT_FALSE(v.send);
    EXPECT_TRUE(v.only_server);
}

TEST(ExitLevel, ServerInALevelExitsSilently)
{
    Verdict v = Check(true, true, false);
    EXPECT_TRUE(v.send);
    EXPECT_FALSE(v.warn);
    EXPECT_TRUE(Acts(true));
}

TEST(ExitLevel, WarnsOutsideALevelButStillSendsTheCommand)
{
    // 1x prints "You should be in a level to exit it !" and carries on; G_ExitLevel then
    // does nothing because the game state is not GS_LEVEL.
    Verdict v = Check(true, false, false);
    EXPECT_TRUE(v.warn);
    EXPECT_TRUE(v.send);
    EXPECT_FALSE(Acts(false));
}

TEST(ExitLevel, DemoPlaybackWarnsToo)
{
    Verdict v = Check(true, true, true);
    EXPECT_TRUE(v.warn);
    EXPECT_TRUE(v.send); // 1x quirk: the exit still happens in a level
    EXPECT_TRUE(Acts(true));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

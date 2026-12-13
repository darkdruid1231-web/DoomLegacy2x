// Tests for netserver: 1x server settings rules (d_clisrv.c, mserv.c).
#include <gtest/gtest.h>
#include "netserver.h"

using namespace netserver;

TEST(ServerName, CutToTheInfoFieldSize)
{ // d_clisrv.c:1383 dl_strncpy(servername, ..., MAXSERVERNAME)
    EXPECT_EQ("Doom Legacy server", NameForInfo("Doom Legacy server"));
    std::string longname(100, 'x');
    EXPECT_EQ(31u, NameForInfo(longname).size());
    EXPECT_EQ(std::string(31, 'x'), NameForInfo(longname));
    EXPECT_EQ(std::string(31, 'y'), NameForInfo(std::string(31, 'y')));
    EXPECT_EQ("", NameForInfo(""));
}

TEST(Join, AcceptedWhenThereIsRoom)
{
    std::string why;
    EXPECT_TRUE(CheckJoin(true, false, 3, 1, 32, why));
    EXPECT_TRUE(CheckJoin(true, false, 31, 1, 32, why)) << "the last free slot";
}

TEST(Join, RefusedWhenClosed)
{ // d_clisrv.c:4454
    std::string why;
    EXPECT_FALSE(CheckJoin(false, false, 0, 1, 32, why));
    EXPECT_EQ("The server is not accepting players\nat this time", why);
}

TEST(Join, TheLocalNodeIsAlwaysAccepted)
{ // "nnode==0 is self, which is always accepted"
    std::string why;
    EXPECT_TRUE(CheckJoin(false, true, 32, 4, 32, why));
}

TEST(Join, WholeRequestRefusedWhenItDoesNotFit)
{ // d_clisrv.c:4466: players in game + players joining > max, no partial accept
    std::string why;
    EXPECT_FALSE(CheckJoin(true, false, 31, 2, 32, why));
    EXPECT_EQ("Maximum players reached (max:32)", why);
    EXPECT_FALSE(CheckJoin(true, false, 32, 1, 32, why));
    EXPECT_FALSE(CheckJoin(true, false, 0, 5, 4, why));
    EXPECT_EQ("Maximum players reached (max:4)", why);
    EXPECT_TRUE(CheckJoin(true, false, 2, 2, 4, why));
}

TEST(Join, ClosedIsCheckedBeforeFull)
{
    std::string why;
    EXPECT_FALSE(CheckJoin(false, false, 32, 1, 32, why));
    EXPECT_EQ("The server is not accepting players\nat this time", why);
}

TEST(MasterServer, OldDefaultHostIsReplaced)
{ // mserv.c:505
    EXPECT_EQ(DEFAULT_MASTER, FixMasterServer("doomlegacy.dhs.org:28910"));
    EXPECT_EQ(DEFAULT_MASTER, FixMasterServer("doomlegacy.dhs.org"));
    EXPECT_EQ("my.server.net:1234", FixMasterServer("my.server.net:1234"));
    EXPECT_EQ(DEFAULT_MASTER, FixMasterServer(DEFAULT_MASTER));
}

TEST(Limits, MaxPlayersRange)
{ // d_clisrv.c:3625 {1,"MIN"},{32,"MAX"}
    EXPECT_EQ(1, MIN_MAXPLAYERS);
    EXPECT_EQ(32, MAX_MAXPLAYERS);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

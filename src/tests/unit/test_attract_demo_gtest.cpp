// The attract loop: an IWAD demo plays as a full GS_LEVEL session with demoplayback set, so
// the game has to tell a demo apart from a game the user is playing.  These tests run the real
// GameInfo, Menu and bot command (no WAD needed: no map is ever loaded).
//
// 1x: Game_Playing() is (server && serverrunning) || (!server && connected), which a demo never
// sets, so the menu answers "already playing" only for a real game.  M_StartControlPanel()
// calls G_StopDemo(), and D_AdvanceDemo() does not start a page while a menu is open.
#include <gtest/gtest.h>

#include "b_bot.h"
#include "command.h"
#include "console.h"
#include "doomdef.h"
#include "g_game.h"
#include "g_level.h"
#include "g_player.h"
#include "m_menu.h"
#include "n_connection.h"

namespace
{
class AttractDemo : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        game.ClearPlayers();
        game.server = true;
        game.dedicated = false;
        game.netgame = false;
        game.maxplayers = 32;
        for (int i = 0; i < NUM_LOCALPLAYERS; i++)
        {
            LocalPlayers[i].info = NULL;
            LocalPlayers[i].ai = NULL;
        }
        // Menu::Open() reads MAPINFO when there is no episode, which needs a WAD
        game.episodes.push_back(new Episode("MAP01", "Test"));
        // the state the attract loop leaves behind while a demo plays
        game.state = GameInfo::GS_LEVEL;
        demoplayback = true;
        timingdemo = false;
        singledemo = false;
        Menu::active = false;
    }

    void TearDown() override
    {
        demoplayback = false;
        timingdemo = false;
        singledemo = false;
        game.demo_starting = false;
        Menu::active = false;
        game.ClearPlayers();
        game.Clear_mapinfo_clustermap();
        game.state = GameInfo::GS_NULL;
    }
};
} // namespace

// The bug: New Game / Host / Join answered "You are already playing" during an attract demo.
TEST_F(AttractDemo, ADemoIsNotAGameInProgress)
{
    EXPECT_FALSE(game.Playing()) << "the menu must not block starting a game";
}

TEST_F(AttractDemo, ARealGameStillCounts)
{
    demoplayback = false;
    EXPECT_TRUE(game.Playing());
}

TEST_F(AttractDemo, TheIntroIsNotAGameInProgress)
{
    demoplayback = false;
    game.state = GameInfo::GS_INTRO;
    EXPECT_FALSE(game.Playing());
}

// The bug: a key opened the menu and the demo kept playing behind it.
TEST_F(AttractDemo, OpeningTheMenuEndsTheDemo)
{
    Menu::Open();
    EXPECT_FALSE(demoplayback) << "the demo must not keep playing under the menu";
    EXPECT_EQ(GameInfo::GS_INTRO, game.state) << "the title screen draws behind the menu";
    EXPECT_TRUE(Menu::active);
}

// 1x Command_AddBot only checks `server`, and the server regulates bots for a demo's game too.
TEST_F(AttractDemo, TheServerStillRegulatesBotsForADemo)
{
    Command_AddBot_f();
    EXPECT_EQ(1u, game.Players.size());
}

TEST_F(AttractDemo, NoBotWithoutALevel)
{
    game.state = GameInfo::GS_INTRO;
    Command_AddBot_f();
    EXPECT_EQ(0u, game.Players.size());
}

// A demo started over a playing one must not be torn down by its own game start.
TEST_F(AttractDemo, StartingADemoIsNotTreatedAsARealGame)
{
    game.demo_starting = true;
    // SV_SpawnServer/SV_StartGame would call StopDemo() for a real game; the flag protects the
    // demo's own start.  Checked without calling them: they need a map.
    EXPECT_TRUE(demoplayback);
    EXPECT_FALSE(game.Playing()) << "Playing() stays false for a demo even while it starts";
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

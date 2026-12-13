// Engine-level tests of the server's bots: addbot, the bots cvar, removal, the AI's input when
// it has no pawn, and the join request of a client that brings its own bots.  They run the real
// GameInfo, PlayerInfo, LocalPlayers and ACBot (no WAD needed: no map is ever loaded).
#include <gtest/gtest.h>
#include <set>
#include <string>

#include "acbot.h"
#include "b_bot.h"
#include "botcfg.h"
#include "command.h"
#include "doomdef.h"
#include "g_game.h"
#include "g_player.h"
#include "lnet.h"
#include "n_connection.h"

extern unsigned num_bots;

namespace
{
class BotEngine : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        game.ClearPlayers();
        game.server = true;
        game.dedicated = false;
        game.maxplayers = 32;
        game.state = GameInfo::GS_LEVEL;
        game.netgame = false;
        for (int i = 0; i < NUM_LOCALPLAYERS; i++)
        {
            LocalPlayers[i].info = NULL;
            LocalPlayers[i].ai = NULL;
        }
        num_bots = 0;
        cv_bot_skill.Set("gamemed");
        cv_bot_respawn_time.Set(8);
        game.skill = sk_medium;
    }

    void TearDown() override
    {
        game.ClearPlayers();
        game.state = GameInfo::GS_NULL;
    }

    static int Bots()
    {
        int n = 0;
        for (int i = NUM_LOCALHUMANS; i < NUM_LOCALPLAYERS; i++)
            if (LocalPlayers[i].info)
                n++;
        return n;
    }

    /// A human player, as a client or the host would have it.
    static PlayerInfo *AddHuman(int slot)
    {
        PlayerInfo *p = game.AddPlayer(new PlayerInfo(&LocalPlayers[slot]));
        LocalPlayers[slot].info = p;
        return p;
    }
};
} // namespace

TEST_F(BotEngine, AddBotCreatesAnAiControlledPlayer)
{
    Command_AddBot_f();
    ASSERT_EQ(1u, game.Players.size());
    PlayerInfo *p = game.Players.begin()->second;

    LocalPlayerInfo &lp = LocalPlayers[NUM_LOCALHUMANS];
    EXPECT_EQ(p, lp.info);
    EXPECT_EQ(p->number, lp.pnumber);
    ASSERT_TRUE(lp.ai != NULL);
    EXPECT_TRUE(dynamic_cast<ACBot *>(lp.ai) != NULL);
    EXPECT_EQ(NULL, p->connection) << "a bot is local to the server";

    bool in_list = false;
    for (int i = 0; i < botcfg::NUM_NAMES; i++)
        in_list |= (lp.name == botcfg::names[i]);
    EXPECT_TRUE(in_list) << lp.name;
    EXPECT_EQ(lp.name, p->name);
}

TEST_F(BotEngine, BotsKeepTheirPlayerNumbersWhenOthersLeave)
{ // the numbers are what the state packet carries
    AddHuman(0);
    Command_AddBot_f();
    Command_AddBot_f();
    ASSERT_EQ(3u, game.Players.size());
    int first_bot = LocalPlayers[NUM_LOCALHUMANS].info->number;
    int second_bot = LocalPlayers[NUM_LOCALHUMANS + 1].info->number;
    EXPECT_NE(first_bot, second_bot);

    game.RemovePlayer(first_bot);
    EXPECT_EQ(2u, game.Players.size());
    EXPECT_EQ(second_bot, LocalPlayers[NUM_LOCALHUMANS + 1].info->number);
    Command_AddBot_f();
    EXPECT_EQ(first_bot, LocalPlayers[NUM_LOCALHUMANS].info->number) << "the free number is reused";
}

TEST_F(BotEngine, OnlyTheServerAddsBots)
{ // 1x b_game.c:604
    game.server = false;
    Command_AddBot_f();
    EXPECT_EQ(0u, game.Players.size());
    EXPECT_EQ(0, Bots());
}

TEST_F(BotEngine, NoBotWithoutAGame)
{
    game.state = GameInfo::GS_INTRO;
    Command_AddBot_f();
    EXPECT_EQ(0u, game.Players.size());
}

TEST_F(BotEngine, BotNamesAreUnique)
{ // b_game.c:316
    for (int i = 0; i < NUM_LOCALBOTS; i++)
        Command_AddBot_f();
    ASSERT_EQ(NUM_LOCALBOTS, Bots());
    std::set<std::string> names;
    for (int i = 0; i < NUM_LOCALBOTS; i++)
        names.insert(LocalPlayers[NUM_LOCALHUMANS + i].name);
    EXPECT_EQ(size_t(NUM_LOCALBOTS), names.size());
}

TEST_F(BotEngine, NoMoreBotsThanSlots)
{
    for (int i = 0; i < NUM_LOCALBOTS + 3; i++)
        Command_AddBot_f();
    EXPECT_EQ(NUM_LOCALBOTS, Bots());
    EXPECT_EQ(size_t(NUM_LOCALBOTS), game.Players.size());
}

TEST_F(BotEngine, NoMoreBotsThanPlayerSlots)
{ // the bots use player slots (m_menu.c:1332)
    game.maxplayers = 3;
    AddHuman(0);
    for (int i = 0; i < 5; i++)
        Command_AddBot_f();
    EXPECT_EQ(3u, game.Players.size());
    EXPECT_EQ(2, Bots());
}

TEST_F(BotEngine, BotsCvarFillsUpToTheRequest)
{ // g_game.c:1595 B_Regulate_Bots at game start
    AddHuman(0);
    B_RegulateBots(3);
    EXPECT_EQ(3, Bots());
    B_RegulateBots(3);
    EXPECT_EQ(3, Bots()) << "bots already there count";
    B_RegulateBots(5);
    EXPECT_EQ(5, Bots());
    B_RegulateBots(0);
    EXPECT_EQ(5, Bots()) << "the cvar only adds, it never removes bots";
}

TEST_F(BotEngine, BotSkillCvarChoosesTheBotsSkill)
{ // b_game.c:3094
    cv_bot_skill.Set("easy");
    Command_AddBot_f();
    ACBot *a = dynamic_cast<ACBot *>(LocalPlayers[NUM_LOCALHUMANS].ai);
    ASSERT_TRUE(a != NULL);
    EXPECT_EQ(2, a->BotSkill());
    EXPECT_EQ(2, a->Skill());

    cv_bot_skill.Set("nightmare");
    Command_AddBot_f();
    a = dynamic_cast<ACBot *>(LocalPlayers[NUM_LOCALHUMANS + 1].ai);
    EXPECT_EQ(5, a->BotSkill());
    EXPECT_EQ(4, a->Skill()) << "the 2x AI has five levels: the tables must not be overrun";
}

TEST_F(BotEngine, GameMedSkillFollowsTheGameSkill)
{
    cv_bot_skill.Set("gamemed");
    game.skill = sk_hard;
    Command_AddBot_f();
    EXPECT_EQ(int(sk_hard), dynamic_cast<ACBot *>(LocalPlayers[NUM_LOCALHUMANS].ai)->BotSkill());
}

TEST_F(BotEngine, ABotWithoutAPawnPressesUseAtOnce)
{ // the first spawn: it does not wait botrespawntime
    Command_AddBot_f();
    LocalPlayerInfo &lp = LocalPlayers[NUM_LOCALHUMANS];
    ASSERT_TRUE(lp.info->pawn == NULL);
    lp.GetInput(1);
    EXPECT_TRUE(lp.info->cmd.buttons & ticcmd_t::BT_USE);
    EXPECT_EQ(0, lp.info->cmd.forward);
    EXPECT_EQ(0, lp.info->cmd.side);
}

TEST_F(BotEngine, RemovingTheBotFreesItsSlotAndAi)
{
    Command_AddBot_f();
    int pn = LocalPlayers[NUM_LOCALHUMANS].info->number;
    ASSERT_TRUE(game.RemovePlayer(pn));
    EXPECT_TRUE(LocalPlayers[NUM_LOCALHUMANS].info == NULL);
    EXPECT_TRUE(LocalPlayers[NUM_LOCALHUMANS].ai == NULL);
    EXPECT_EQ(0u, game.Players.size());
    Command_AddBot_f();
    EXPECT_EQ(1, Bots()) << "the slot can be used again";
}

TEST_F(BotEngine, ClearingThePlayersRemovesTheAis)
{
    Command_AddBot_f();
    Command_AddBot_f();
    game.ClearPlayers();
    EXPECT_EQ(0, Bots());
    EXPECT_TRUE(LocalPlayers[NUM_LOCALHUMANS].ai == NULL);
    EXPECT_TRUE(LocalPlayers[NUM_LOCALHUMANS + 1].ai == NULL);
}

//=============================================================================
// A client that brings bots when it joins (LConnection::writeConnectRequest, num_bots)
//=============================================================================

TEST_F(BotEngine, JoinRequestCarriesTheClientsBots)
{
    for (int i = 0; i < 2; i++)
    {
        LocalPlayers[NUM_LOCALHUMANS + i].name = i ? "Second" : "First";
        LocalPlayers[NUM_LOCALHUMANS + i].color = 3 + i;
    }
    num_bots = 2;

    LConnection c;
    uint8_t buf[2048];
    lnet::BitStream bs(buf, sizeof(buf));
    c.writeConnectRequest(&bs);

    // read it back the way the server does: version string, count, then the players
    lnet::BitStream in(buf, sizeof(buf));
    int version_num = 0;
    in.read(&version_num);
    char version[64];
    in.readString(version);
    unsigned n = 0;
    in.read(&n);
    EXPECT_EQ(1u + 2u, n) << "the human, then the bots";

    PlayerOptions o;
    o.Read(&in); // the human
    EXPECT_EQ(LocalPlayers[0].name, o.name);
    o.Read(&in);
    EXPECT_EQ("First", o.name);
    EXPECT_EQ(3, o.color);
    o.Read(&in);
    EXPECT_EQ("Second", o.name);
    EXPECT_EQ(4, o.color);

    EXPECT_EQ(3u, c.joining_players.size());

    // after the players come the client's join flags: one byte, still in step
    uint8_t flags = 0xEE;
    in.read(&flags);
    EXPECT_EQ(0, flags & ~JOINFLAG_DOWNLOAD_SAVEGAME) << "only known flag bits are set";
}

TEST_F(BotEngine, JoinRequestWithoutBotsIsJustTheHumans)
{
    num_bots = 0;
    LConnection c;
    uint8_t buf[2048];
    lnet::BitStream bs(buf, sizeof(buf));
    c.writeConnectRequest(&bs);
    lnet::BitStream in(buf, sizeof(buf));
    int version_num = 0;
    in.read(&version_num);
    char version[64];
    in.readString(version);
    unsigned n = 0;
    in.read(&n);
    EXPECT_EQ(1u, n);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

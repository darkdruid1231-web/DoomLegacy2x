// setcontrol2 (1x g_input.c:797 Command_Setcontrol2_f): the same as setcontrol for the second
// local player, without a player number argument.  1x config files contain these lines.
#include <gtest/gtest.h>

#include "command.h"
#include "doomdef.h"
#include "g_game.h"
#include "g_input.h"

void Command_Setcontrol2_f();

class Setcontrol2 : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        COM.Init();
        COM.AddCommand("setcontrol", Command_Setcontrol_f);
        COM.AddCommand("setcontrol2", Command_Setcontrol2_f);
        for (int p = 0; p < NUM_LOCALHUMANS; p++)
            for (int c = 0; c < num_gamecontrols; c++)
                gamecontrol[p][c][0] = gamecontrol[p][c][1] = 0;
    }
    void Run(const char *line)
    {
        COM.AppendText(line);
        COM.AppendText("\n");
        COM.BufExecute();
    }
};

TEST_F(Setcontrol2, BindsTheSecondPlayersControl)
{
    Run("setcontrol2 fire x");
    EXPECT_EQ(G_KeyStringtoNum("x"), gamecontrol[1][gc_fire][0]);
    EXPECT_EQ(0, gamecontrol[1][gc_fire][1]);
    EXPECT_EQ(0, gamecontrol[0][gc_fire][0]); // player 1 untouched
}

TEST_F(Setcontrol2, TakesASecondKey)
{
    Run("setcontrol2 use y z");
    EXPECT_EQ(G_KeyStringtoNum("y"), gamecontrol[1][gc_use][0]);
    EXPECT_EQ(G_KeyStringtoNum("z"), gamecontrol[1][gc_use][1]);
}

TEST_F(Setcontrol2, ControlNamesAreCaseInsensitive)
{
    Run("setcontrol2 FIRE x");
    EXPECT_EQ(G_KeyStringtoNum("x"), gamecontrol[1][gc_fire][0]);
}

TEST_F(Setcontrol2, UnknownControlOrWrongArgumentCountChangesNothing)
{
    Run("setcontrol2 nosuchcontrol x");
    Run("setcontrol2 fire");
    Run("setcontrol2 fire x y z");
    for (int c = 0; c < num_gamecontrols; c++)
    {
        EXPECT_EQ(0, gamecontrol[1][c][0]);
        EXPECT_EQ(0, gamecontrol[1][c][1]);
    }
}

TEST_F(Setcontrol2, SetcontrolStillTakesAPlayerNumber)
{
    Run("setcontrol 1 fire x"); // 2x's form: player number first
    EXPECT_EQ(G_KeyStringtoNum("x"), gamecontrol[1][gc_fire][0]);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

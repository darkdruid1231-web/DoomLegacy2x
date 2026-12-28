// Controllers on a split screen: whose each one is, and what its sticks ask for.

#include <gtest/gtest.h>

#include "padcontrol.h"

namespace
{
struct Game
{
    PadSeats pads;
    bool playing[PAD_SEATS] = {true};

    int Press(int id, bool as_new = false)
    {
        int seat = pads.Claim(id, as_new, playing);
        if (seat >= 0)
            playing[seat] = true;
        return seat;
    }
};
} // namespace

TEST(PadSeats, FirstControllerDrivesPlayerOneAndTheNextOnesJoin)
{
    Game g;
    for (int i = 0; i < PAD_SEATS; i++)
    {
        g.pads.Connect(10 + i, "pad");
        EXPECT_EQ(g.Press(10 + i), i);
    }
    g.pads.Connect(99, "ninth");
    EXPECT_EQ(g.Press(99), -1);
}

TEST(PadSeats, StartJoinsAsANewPlayerBesideTheKeyboard)
{
    Game g;
    g.pads.Connect(1, "pad");
    EXPECT_EQ(g.Press(1, true), 1);
    EXPECT_EQ(g.pads.PadOf(0), -1);
}

TEST(PadSeats, AJoinedControllerKeepsItsPlayer)
{
    Game g;
    g.pads.Connect(1, "pad");
    EXPECT_EQ(g.Press(1), 0);
    EXPECT_EQ(g.Press(1, true), 0);
}

TEST(PadSeats, TakesAPlayerWithoutAControllerBeforeAddingOne)
{
    Game g;
    g.playing[1] = g.playing[2] = true; // started with -splitscreen 3
    g.pads.Connect(1, "a");
    g.pads.Connect(2, "b");
    EXPECT_EQ(g.Press(1), 0);
    EXPECT_EQ(g.Press(2), 1);
}

TEST(PadSeats, UnpluggedControllerGetsItsPlayerBack)
{
    Game g;
    g.pads.Connect(1, "a");
    g.pads.Connect(2, "b");
    g.Press(1);
    g.Press(2);
    g.pads.Disconnect(2);
    EXPECT_EQ(g.pads.PadOf(1), -1);
    EXPECT_EQ(g.pads.Connect(7, "b"), 1); // SDL gives it a new id
    EXPECT_EQ(g.pads.SeatOf(7), 1);
}

TEST(PadSeats, AnotherControllerCanTakeOverAnUnpluggedPlayer)
{
    Game g;
    g.pads.Connect(1, "a");
    g.pads.Connect(2, "b");
    g.Press(1);
    g.Press(2);
    g.pads.Disconnect(2);
    g.pads.Connect(3, "c");
    EXPECT_EQ(g.Press(3), 1);
    EXPECT_EQ(g.pads.Connect(4, "b"), -1); // the player is taken now
}

TEST(PadSeats, AFullGameStillTakesInAControllerForAnOrphan)
{
    Game g;
    for (bool &p : g.playing)
        p = true;
    g.pads.Connect(1, "a");
    EXPECT_EQ(g.Press(1, true), 1); // not player 1, who has the keyboard
}

TEST(PadSeats, LeavingFreesTheSeatAndPruningForgetsGonePlayers)
{
    Game g;
    g.pads.Connect(1, "a");
    g.pads.Connect(2, "b");
    g.Press(1);
    g.Press(2);
    g.pads.Release(2);
    g.playing[1] = false;
    EXPECT_EQ(g.pads.SeatOf(2), -1);
    EXPECT_EQ(g.Press(2), 1);

    g.playing[1] = false; // a new game without them
    g.pads.Prune(g.playing);
    EXPECT_EQ(g.pads.SeatOf(2), -1);
    EXPECT_EQ(g.pads.SeatOf(1), 0);
}

TEST(PadSticks, MiddleIsDeadAndFullIsRunning)
{
    PadMove still = PadSticks(3000, -3000, 2000, 2000, 100, 80);
    EXPECT_EQ(still.forward, 0);
    EXPECT_EQ(still.side, 0);
    EXPECT_EQ(still.yaw, 0);
    EXPECT_EQ(still.pitch, 0);

    PadMove run = PadSticks(0, -32767, 0, 0, 100, 80);
    EXPECT_EQ(run.forward, 100);
    EXPECT_EQ(run.side, 0);

    PadMove strafe = PadSticks(32767, 0, 0, 0, 100, 80);
    EXPECT_EQ(strafe.side, 80);
}

TEST(PadSticks, RightTurnsRightAndUpLooksUp)
{
    PadMove right = PadSticks(0, 0, 32767, 0, 100, 80);
    EXPECT_LT(right.yaw, 0); // angles grow to the left
    PadMove up = PadSticks(0, 0, 0, -32767, 100, 80);
    EXPECT_GT(up.pitch, 0);
    PadMove half = PadSticks(0, 0, 19660, 0, 100, 80); // 0.6 of the way: 0.5 past the middle
    EXPECT_NEAR(half.yaw, right.yaw / 4, 4);
}

TEST(PadSticks, TheDeadzoneIsThePlayersChoice)
{
    // a stick a tenth over
    EXPECT_EQ(PadSticks(3277, 0, 0, 0, 0x32, 0x28).side, 0);
    EXPECT_GT(PadSticks(3277, 0, 0, 0, 0x32, 0x28, 5).side, 0);
    EXPECT_EQ(PadSticks(11000, 0, 0, 0, 0x32, 0x28, 40).side, 0);
}

TEST(PadSticks, SoIsHowFastTheyTurn)
{
    PadMove normal = PadSticks(0, 0, 32767, -32767, 0x32, 0x28);
    PadMove fast = PadSticks(0, 0, 32767, -32767, 0x32, 0x28, 20, 150);
    EXPECT_EQ(fast.yaw, normal.yaw * 3 / 2);
    EXPECT_EQ(fast.pitch, normal.pitch * 3 / 2);
}

TEST(PadSeats, APlayerWithAKeyboardOfTheirOwnIsNotTakenOver)
{
    PadSeats pads;
    pads.Connect(1, "a");
    const bool two[PAD_SEATS] = {true, true};
    const bool keyboard[PAD_SEATS] = {true, true}; // both seats are spoken for
    EXPECT_EQ(pads.Claim(1, false, two, keyboard), 2);
}

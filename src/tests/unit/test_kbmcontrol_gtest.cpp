// Which keyboard and mouse belong to which split screen player.
#include <gtest/gtest.h>

#include "kbmcontrol.h"

namespace
{
const bool NOBODY[KBM_SEATS] = {};
const bool ALONE[KBM_SEATS] = {true};
const bool TWO[KBM_SEATS] = {true, true};
} // namespace

TEST(KbmSeats, OneKeyboardNeverJoins)
{
    KbmSeats s;
    s.KeyboardUsed(5);
    EXPECT_EQ(s.JoinKeyboard(5, ALONE, NOBODY), -1); // it is player 1's
    EXPECT_EQ(s.SeatOfKeyboard(5), -1);
}

TEST(KbmSeats, ASystemThatCannotTellKeyboardsApartNeverJoins)
{
    KbmSeats s;
    s.KeyboardUsed(0);
    EXPECT_EQ(s.JoinKeyboard(0, ALONE, NOBODY), -1);
}

TEST(KbmSeats, ASecondKeyboardGetsAPlayerOfItsOwn)
{
    KbmSeats s;
    s.KeyboardUsed(5);
    EXPECT_EQ(s.JoinKeyboard(6, ALONE, NOBODY), 1);
    EXPECT_EQ(s.SeatOfKeyboard(6), 1);
    EXPECT_TRUE(s.HasKeyboard(1));
    EXPECT_EQ(s.JoinKeyboard(6, TWO, NOBODY), -1); // once is enough
    EXPECT_EQ(s.JoinKeyboard(7, TWO, NOBODY), 2);
}

TEST(KbmSeats, APlayerWithoutADeviceIsTakenBeforeANewOneIsAdded)
{
    KbmSeats s;
    s.KeyboardUsed(5);
    EXPECT_EQ(s.JoinKeyboard(6, TWO, NOBODY), 1); // player 2, added from the menu
}

TEST(KbmSeats, APlayerWithAControllerIsLeftAlone)
{
    KbmSeats s;
    s.KeyboardUsed(5);
    const bool padded[KBM_SEATS] = {false, true};
    EXPECT_EQ(s.JoinKeyboard(6, TWO, padded), 2);
}

TEST(KbmSeats, NoRoom)
{
    KbmSeats s;
    s.KeyboardUsed(1);
    bool playing[KBM_SEATS], padded[KBM_SEATS];
    for (int k = 0; k < KBM_SEATS; k++)
        playing[k] = padded[k] = true;
    EXPECT_EQ(s.JoinKeyboard(2, playing, padded), -1);
}

TEST(KbmSeats, AKeyboardPlayerTakesTheMouseTheyClick)
{
    KbmSeats s;
    s.KeyboardUsed(5);
    s.JoinKeyboard(6, ALONE, NOBODY);
    EXPECT_TRUE(s.GiveMouse(11, 1));
    EXPECT_EQ(s.SeatOfMouse(11), 1);
}

TEST(KbmSeats, OnlyAPlayerWithAKeyboardOfTheirOwnTakesAMouse)
{
    KbmSeats s;
    EXPECT_FALSE(s.GiveMouse(11, 0));
    EXPECT_FALSE(s.GiveMouse(11, 1));
    s.KeyboardUsed(5);
    s.JoinKeyboard(6, ALONE, NOBODY);
    EXPECT_FALSE(s.GiveMouse(0, 1)); // cannot tell which mouse
}

TEST(KbmSeats, APlayerHasOneMouseAndAMouseOnePlayer)
{
    KbmSeats s;
    s.KeyboardUsed(5);
    s.JoinKeyboard(6, ALONE, NOBODY);
    s.JoinKeyboard(7, TWO, NOBODY);
    s.GiveMouse(11, 1);
    s.GiveMouse(12, 1);
    EXPECT_EQ(s.SeatOfMouse(11), -1); // swapped for the other
    s.GiveMouse(12, 2);
    EXPECT_EQ(s.SeatOfMouse(12), 2);
}

TEST(KbmSeats, APulledKeyboardKeepsItsPlayer)
{
    KbmSeats s;
    s.KeyboardUsed(5);
    s.JoinKeyboard(6, ALONE, NOBODY);
    s.KeyboardRemoved(6);
    EXPECT_FALSE(s.HasKeyboard(1));
    const bool three[KBM_SEATS] = {true, true, true};
    EXPECT_EQ(s.JoinKeyboard(9, three, NOBODY), 1); // plugged in again, under a new id
}

TEST(KbmSeats, LeavingFreesBothDevices)
{
    KbmSeats s;
    s.KeyboardUsed(5);
    s.JoinKeyboard(6, ALONE, NOBODY);
    s.GiveMouse(11, 1);
    s.Leave(1);
    EXPECT_EQ(s.SeatOfKeyboard(6), -1);
    EXPECT_EQ(s.SeatOfMouse(11), -1);
    EXPECT_EQ(s.JoinKeyboard(6, ALONE, NOBODY), 1);
}

TEST(KbmSeats, PlayersWhoAreGoneFreeTheirDevices)
{
    KbmSeats s;
    s.KeyboardUsed(5);
    s.JoinKeyboard(6, ALONE, NOBODY);
    s.Prune(ALONE);
    EXPECT_EQ(s.SeatOfKeyboard(6), -1);
}

TEST(KbmSeats, WhetherAnyoneHasADevice)
{
    KbmSeats s;
    s.KeyboardUsed(5);
    EXPECT_FALSE(s.Anyone());
    s.JoinKeyboard(6, ALONE, NOBODY);
    EXPECT_TRUE(s.Anyone());
}

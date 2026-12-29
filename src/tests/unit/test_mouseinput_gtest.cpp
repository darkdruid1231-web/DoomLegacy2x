/// \file
/// \brief The mouse: which key each button is, and whole steps out of fractional movement.

#include <gtest/gtest.h>

#include "mouseinput.h"

// Offsets from KEY_MOUSE1, numbered as in 1.48.18: 1-3 the buttons, 4 and 5 the wheel, 6 and 7
// the side buttons.  SDL numbers the side buttons 4 and 5.
TEST(MouseButtons, TheThreeButtonsKeepTheirPlaces)
{
    EXPECT_EQ(0, MouseButtonOffset(1));
    EXPECT_EQ(1, MouseButtonOffset(2));
    EXPECT_EQ(2, MouseButtonOffset(3));
}

TEST(MouseButtons, SideButtonsAreNotTheWheel)
{
    EXPECT_EQ(5, MouseButtonOffset(4));
    EXPECT_EQ(6, MouseButtonOffset(5));
    EXPECT_EQ(7, MouseButtonOffset(6));
}

TEST(MouseButtons, ButtonsThereIsNoKeyFor)
{
    EXPECT_EQ(-1, MouseButtonOffset(0));
    EXPECT_EQ(-1, MouseButtonOffset(7));
}

TEST(MouseSteps, AWheelNotchIsOneStepEitherWay)
{
    MouseSteps s;
    EXPECT_EQ(1, s.Take(1.0f));
    EXPECT_EQ(-1, s.Take(-1.0f));
}

// a trackpad, or a fine wheel, sends a notch in pieces
TEST(MouseSteps, PiecesAddUp)
{
    MouseSteps s;
    EXPECT_EQ(0, s.Take(0.4f));
    EXPECT_EQ(0, s.Take(0.4f));
    EXPECT_EQ(1, s.Take(0.4f));
    EXPECT_EQ(0, s.Take(0.4f));
}

TEST(MouseSteps, SlowMovementIsNotLost)
{
    MouseSteps s;
    int total = 0;
    for (int i = 0; i < 100; i++)
        total += s.Take(-0.25f);
    EXPECT_EQ(-25, total);
}

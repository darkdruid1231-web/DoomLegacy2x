#include <gtest/gtest.h>

#include "padsetup.h"

using padsetup::Profile;
using padsetup::Panel;

static Panel Open(int skins = 1, int classes = 1, const char *name = "Ranger")
{
    Profile p;
    p.name = name;
    return Panel(p, skins, classes);
}

static void Down(Panel &s, int row)
{
    while (s.Row() != row)
        s.Press(Panel::DOWN);
}

TEST(PadSetup, RowsThatOfferNoChoiceAreLeftOut)
{
    Panel s = Open(1, 1);
    EXPECT_EQ((std::vector<int>{Panel::NAME, Panel::COLOUR, Panel::CROSSHAIR, Panel::AUTOAIM, Panel::RUMBLE,
                                Panel::TURNING, Panel::DEADZONE, Panel::DONE}),
              s.Rows());
    Panel all = Open(3, 3);
    EXPECT_EQ(10u, all.Rows().size());
    Profile p;
    Panel gyro(p, 1, 1, true);
    EXPECT_EQ(11u, gyro.Rows().size());
    EXPECT_FALSE(p.gyro); // only when asked for
}

TEST(PadSetup, UpAndDownGoRound)
{
    Panel s = Open();
    EXPECT_EQ(Panel::NAME, s.Row());
    s.Press(Panel::UP);
    EXPECT_EQ(Panel::DONE, s.Row());
    s.Press(Panel::DOWN);
    EXPECT_EQ(Panel::NAME, s.Row());
}

TEST(PadSetup, LeftAndRightChangeTheRowAndGoRound)
{
    Panel s = Open(3, 3);
    Down(s, Panel::COLOUR);
    s.Press(Panel::LEFT);
    EXPECT_EQ(padsetup::COLOURS - 1, s.Get().colour);
    s.Press(Panel::RIGHT);
    s.Press(Panel::RIGHT);
    EXPECT_EQ(1, s.Get().colour);
    Down(s, Panel::SKIN);
    s.Press(Panel::LEFT);
    EXPECT_EQ(2, s.Get().skin);
    Down(s, Panel::CLASS);
    s.Press(Panel::RIGHT);
    EXPECT_EQ(1, s.Get().pclass);
    Down(s, Panel::AUTOAIM);
    const bool was = s.Get().autoaim;
    s.Press(Panel::RIGHT);
    EXPECT_NE(was, s.Get().autoaim);
}

TEST(PadSetup, NameFromTheList)
{
    Panel s = Open();
    s.Press(Panel::RIGHT);
    EXPECT_EQ("Sarge", s.Get().name);
    s.Press(Panel::LEFT);
    s.Press(Panel::LEFT);
    EXPECT_EQ("Doomguy", s.Get().name);
}

TEST(PadSetup, ANameOfTheirOwnStaysInTheList)
{
    Panel s = Open(1, 1, "Zed");
    s.Press(Panel::RIGHT);
    EXPECT_EQ("Doomguy", s.Get().name);
    s.Press(Panel::LEFT);
    EXPECT_EQ("Zed", s.Get().name);
}

TEST(PadSetup, SpellingAName)
{
    Panel s = Open(1, 1, "Ab");
    s.Press(Panel::ACCEPT);
    ASSERT_TRUE(s.Spelling());
    EXPECT_EQ(0, s.Cursor());
    s.Press(Panel::UP); // A -> B
    s.Press(Panel::RIGHT);
    s.Press(Panel::RIGHT); // one past the end: a new letter
    s.Press(Panel::UP);    // from a space to A
    s.Press(Panel::ACCEPT);
    EXPECT_FALSE(s.Spelling());
    EXPECT_EQ("BbA", s.Get().name);
}

TEST(PadSetup, SpellingCanBeCalledOff)
{
    Panel s = Open(1, 1, "Ab");
    s.Press(Panel::ACCEPT);
    s.Press(Panel::UP);
    s.Press(Panel::BACK);
    EXPECT_FALSE(s.Spelling());
    EXPECT_FALSE(s.Closed());
    EXPECT_EQ("Ab", s.Get().name);
}

TEST(PadSetup, ANameIsNeverEmptyOrTooLong)
{
    Panel s = Open(1, 1, "A");
    s.Press(Panel::ACCEPT);
    s.Press(Panel::DOWN); // A -> space
    s.Press(Panel::ACCEPT);
    EXPECT_EQ("A", s.Get().name);
    s.Press(Panel::ACCEPT);
    for (int i = 0; i < 40; i++)
    {
        s.Press(Panel::RIGHT);
        s.Press(Panel::UP);
    }
    s.Press(Panel::ACCEPT);
    EXPECT_EQ(size_t(padsetup::NAME_LIMIT), s.Get().name.size());
}

TEST(PadSetup, DoneAndBackClose)
{
    Panel s = Open();
    s.Press(Panel::BACK);
    EXPECT_TRUE(s.Closed());
    Panel t = Open();
    Down(t, Panel::DONE);
    t.Press(Panel::ACCEPT);
    EXPECT_TRUE(t.Closed());
}

TEST(PadSetup, SticksAndRumble)
{
    Profile p;
    Panel s(p, 1, 1, true);
    Down(s, Panel::RUMBLE);
    s.Press(Panel::RIGHT);
    EXPECT_FALSE(s.Get().rumble);
    Down(s, Panel::TURNING);
    s.Press(Panel::RIGHT);
    EXPECT_EQ(125, s.Get().turning);
    for (int i = 0; i < 20; i++)
        s.Press(Panel::RIGHT);
    EXPECT_EQ(200, s.Get().turning); // stops at the ends
    for (int i = 0; i < 20; i++)
        s.Press(Panel::LEFT);
    EXPECT_EQ(25, s.Get().turning);
    Down(s, Panel::DEADZONE);
    s.Press(Panel::LEFT);
    EXPECT_EQ(15, s.Get().deadzone);
    for (int i = 0; i < 20; i++)
        s.Press(Panel::LEFT);
    EXPECT_EQ(5, s.Get().deadzone);
    for (int i = 0; i < 20; i++)
        s.Press(Panel::RIGHT);
    EXPECT_EQ(40, s.Get().deadzone);
    Down(s, Panel::GYRO);
    s.Press(Panel::RIGHT);
    EXPECT_TRUE(s.Get().gyro);
    Down(s, Panel::GYRO_TURN);
    s.Press(Panel::RIGHT);
    EXPECT_EQ(500, s.Get().gyro_turn);
    for (int i = 0; i < 30; i++)
        s.Press(Panel::RIGHT);
    EXPECT_EQ(600, s.Get().gyro_turn);
    for (int i = 0; i < 30; i++)
        s.Press(Panel::LEFT);
    EXPECT_EQ(25, s.Get().gyro_turn);
    EXPECT_EQ(300, s.Get().gyro_look); // on its own
    Down(s, Panel::GYRO_LOOK);
    s.Press(Panel::RIGHT);
    EXPECT_EQ(325, s.Get().gyro_look);
    EXPECT_EQ(25, s.Get().gyro_turn);
}

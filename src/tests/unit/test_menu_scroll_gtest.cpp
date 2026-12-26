/// Scrolling of menus taller than the screen (2x's own: 1.48.18 keeps each menu on one screen).
#include <gtest/gtest.h>

#include "menu_scroll.h"

using menuscroll::Follow;

TEST(MenuScroll, AShortMenuNeverScrolls)
{
    EXPECT_EQ(0, Follow(0, 90, 10, 100, 160));
    EXPECT_EQ(0, Follow(50, 90, 10, 100, 160));
}

TEST(MenuScroll, FollowsTheCursorDownWithAMargin)
{
    // item at 170..180 of 300, 160 visible: show it and the margin under it
    EXPECT_EQ(170 + 10 + menuscroll::MARGIN - 160, Follow(0, 170, 10, 300, 160));
}

TEST(MenuScroll, StaysWhileTheCursorIsInView)
{
    EXPECT_EQ(30, Follow(30, 100, 10, 300, 160));
}

TEST(MenuScroll, FollowsTheCursorBackUpToTheHeadings)
{
    EXPECT_EQ(100 - menuscroll::MARGIN, Follow(140, 100, 10, 300, 160));
    EXPECT_EQ(0, Follow(140, 10, 10, 300, 160)); // the first item, under its heading
}

TEST(MenuScroll, StopsAtTheEnd)
{
    EXPECT_EQ(140, Follow(0, 290, 10, 300, 160));
}

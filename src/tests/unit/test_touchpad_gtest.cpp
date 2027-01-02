// Where the controls of a touchscreen are, and what fingers on them ask for.

#include <gtest/gtest.h>

#include "touchpad.h"

using namespace touch;

namespace
{
Button Of(const Pad &p, What what)
{
    for (const Button &b : p.Buttons())
        if (b.what == what)
            return b;
    return Button();
}

Pad Phone(bool all = false)
{
    Pad p;
    Needs n;
    n.jump = n.items = n.chat = all;
    p.Layout(1778, 800, n);
    return p;
}
} // namespace

TEST(TouchPad, ButtonsAreOnTheScreenAndApart)
{
    for (float width : {1280.0f, 1778.0f, 1867.0f})
    {
        Pad p;
        Needs n;
        n.jump = n.items = n.chat = true;
        p.Layout(width, 800, n);
        const std::vector<Button> &b = p.Buttons();
        for (size_t i = 0; i < b.size(); i++)
        {
            EXPECT_GE(b[i].x - b[i].r, 0);
            EXPECT_LE(b[i].x + b[i].r, width);
            EXPECT_GE(b[i].y - b[i].r, 0);
            EXPECT_LE(b[i].y + b[i].r, 800);
            EXPECT_EQ(b[i].what, p.At(b[i].x, b[i].y));
            for (size_t k = 0; k < i; k++)
                EXPECT_GT(hypotf(b[i].x - b[k].x, b[i].y - b[k].y), b[i].r + b[k].r) << b[i].what << " " << b[k].what;
        }
    }
}

TEST(TouchPad, OnlyTheButtonsTheGameNeeds)
{
    const Pad p = Phone();
    EXPECT_EQ(NOTHING, Of(p, JUMP).what);
    EXPECT_EQ(NOTHING, Of(p, ITEMUSE).what);
    EXPECT_EQ(JUMP, Of(Phone(true), JUMP).what);
}

TEST(TouchPad, WalksWhileLookingAndFiring)
{
    Pad p = Phone();
    p.Down(1, 300, 500);
    p.Move(1, 300, 500 - STICK_R);
    p.Down(2, 1000, 400);
    p.Move(2, 1050, 390);
    const Button fire = Of(p, FIRE);
    p.Down(3, fire.x, fire.y);
    Asked a = p.Take();
    EXPECT_FLOAT_EQ(-1, a.walk_y);
    EXPECT_FLOAT_EQ(0, a.walk_x);
    EXPECT_FLOAT_EQ(50, a.turn_x);
    EXPECT_FLOAT_EQ(-10, a.turn_y);
    EXPECT_TRUE(a.fire);

    a = p.Take(); // held, but not dragged any more
    EXPECT_TRUE(a.fire);
    EXPECT_FLOAT_EQ(-1, a.walk_y);
    EXPECT_FLOAT_EQ(0, a.turn_x);

    p.Up(1);
    p.Up(3);
    a = p.Take();
    EXPECT_FALSE(a.fire);
    EXPECT_FLOAT_EQ(0, a.walk_y);
}

TEST(TouchPad, TheFireThumbAimsToo)
{
    Pad p = Phone();
    const Button fire = Of(p, FIRE);
    p.Down(1, fire.x, fire.y);
    p.Move(1, fire.x - 200, fire.y); // off the button: it still fires
    const Asked a = p.Take();
    EXPECT_TRUE(a.fire);
    EXPECT_FLOAT_EQ(-200, a.turn_x);
}

TEST(TouchPad, AShortTapCountsOnce)
{
    Pad p = Phone();
    const Button use = Of(p, USE), map = Of(p, MAP), next = Of(p, NEXTWEAPON);
    for (const Button &b : {use, map, next})
    {
        p.Down(1, b.x, b.y);
        p.Up(1);
    }
    Asked a = p.Take();
    EXPECT_TRUE(a.use);
    EXPECT_EQ(1, a.weapon_step);
    ASSERT_EQ(1u, a.pressed.size());
    EXPECT_EQ(MAP, a.pressed[0]);
    a = p.Take();
    EXPECT_FALSE(a.use);
    EXPECT_EQ(0, a.weapon_step);
    EXPECT_TRUE(a.pressed.empty());
}

TEST(TouchPad, TheStickFollowsAThumbThatGoesFar)
{
    Pad p = Phone();
    p.Down(1, 200, 500);
    p.Move(1, 600, 500);
    EXPECT_FLOAT_EQ(1, p.Take().walk_x);
    p.Move(1, 400, 500); // turning round takes a short way, not all of it
    EXPECT_LT(p.Take().walk_x, 0);
}

TEST(TouchPad, AThumbAtRestStandsStill)
{
    Pad p = Phone();
    p.Down(1, 200, 500);
    p.Move(1, 210, 505);
    const Asked a = p.Take();
    EXPECT_FLOAT_EQ(0, a.walk_x);
    EXPECT_FLOAT_EQ(0, a.walk_y);
}

TEST(TouchPad, TwoFingersPinchAndDoNotTurn)
{
    Pad p = Phone();
    p.Down(1, 900, 400);
    p.Down(2, 1100, 400);
    p.Move(2, 1160, 400);
    Asked a = p.Take();
    EXPECT_FLOAT_EQ(60, a.pinch);
    EXPECT_FLOAT_EQ(0, a.turn_x);
    p.Up(2);
    p.Move(1, 880, 400);
    a = p.Take();
    EXPECT_FLOAT_EQ(0, a.pinch);
    EXPECT_FLOAT_EQ(-20, a.turn_x);
}

TEST(TouchPad, ClearLetsEverythingGo)
{
    Pad p = Phone();
    const Button fire = Of(p, FIRE);
    p.Down(1, fire.x, fire.y);
    p.Clear();
    EXPECT_FALSE(p.Holds(1));
    EXPECT_FALSE(p.Take().fire);
}

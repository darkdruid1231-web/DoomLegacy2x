// Controller extras: what buttons are called, what colour its light is, when it shakes, gyro aim.

#include <gtest/gtest.h>

#include "padextras.h"

using namespace padextras;

TEST(PadButtons, AreCalledWhatIsPrintedOnThem)
{
    EXPECT_STREQ("Start", ButtonName(XBOX, START));
    EXPECT_STREQ("Options", ButtonName(PLAYSTATION, START));
    EXPECT_STREQ("+", ButtonName(SWITCH, START));
    EXPECT_STREQ("Back", ButtonName(XBOX, BACK));
    EXPECT_STREQ("Share", ButtonName(PLAYSTATION, BACK));
    EXPECT_STREQ("-", ButtonName(SWITCH, BACK));
    EXPECT_STREQ("A", ButtonName(XBOX, A));
    EXPECT_STREQ("Cross", ButtonName(PLAYSTATION, A));
    EXPECT_STREQ("A", ButtonName(SWITCH, A));
    EXPECT_STREQ("B", ButtonName(XBOX, B));
    EXPECT_STREQ("Circle", ButtonName(PLAYSTATION, B));
    EXPECT_STREQ("LB", ButtonName(XBOX, L1));
    EXPECT_STREQ("L1", ButtonName(DECK, L1));
    EXPECT_STREQ("R2", ButtonName(DECK, R2));
    EXPECT_STREQ("LT", ButtonName(XBOX, L2));
    EXPECT_STREQ("ZR", ButtonName(SWITCH, R2));
    EXPECT_STREQ("R", ButtonName(SWITCH, R1));
    EXPECT_STREQ("Triangle", ButtonName(PLAYSTATION, Y));
}

TEST(PadLight, EveryPlayerColourHasItsOwn)
{
    for (int i = 0; i < MAXSKINCOLORS; i++)
        for (int j = i + 1; j < MAXSKINCOLORS; j++)
        {
            Rgb a = Light(i), b = Light(j);
            EXPECT_TRUE(a.r != b.r || a.g != b.g || a.b != b.b) << i << " and " << j;
        }
    EXPECT_GT(Light(0).g, Light(0).r); // green
    EXPECT_GT(Light(3).r, Light(3).g); // red
    EXPECT_EQ(Light(0).g, Light(99).g); // nonsense is green
}

TEST(PadShake, ShakesForAShotAndHarderForAHit)
{
    Shake s;
    EXPECT_EQ(0, s.Next(0, 0).strength); // nothing has happened
    Rumble shot = s.Next(1, 0);
    EXPECT_GT(shot.strength, 0);
    EXPECT_GT(shot.ms, 0);
    EXPECT_EQ(0, s.Next(1, 0).strength);
    Rumble hit = s.Next(1, 20);
    EXPECT_GT(hit.strength, shot.strength);
    EXPECT_EQ(0, s.Next(1, 19).strength); // the red fading is not another hit
    EXPECT_GT(s.Next(1, 40).strength, 0);
}

TEST(PadShake, AHarderHitShakesHarder)
{
    Shake a, b;
    EXPECT_LT(a.Next(0, 5).strength, b.Next(0, 80).strength);
    Shake c;
    EXPECT_LE(c.Next(0, 1000).strength, 0xFFFF);
}

TEST(PadShake, ANewPlayerDoesNotShake)
{
    Shake s;
    s.Next(50, 60);
    s.Reset(3, 30);
    EXPECT_EQ(0, s.Next(3, 29).strength);
}

TEST(PadGyro, TurningTheControllerTurnsTheView)
{
    // a quarter turn a second to the left, over a second of tics
    int yaw = 0;
    for (int i = 0; i < 35; i++)
        yaw += Gyro(0, 1.5708f).yaw;
    EXPECT_NEAR(16384, yaw, 300); // 65536 is all the way round
    EXPECT_GT(Gyro(1, 0).pitch, 0); // tipped up: look up
    EXPECT_LT(Gyro(0, -1).yaw, 0);
}

TEST(SteamDeck, KnowsItsOwnControls)
{
    EXPECT_TRUE(IsSteamDeck(0x28de, 0x1205, false));
    EXPECT_TRUE(IsSteamDeck(0x28de, 0x11ff, true));
    EXPECT_FALSE(IsSteamDeck(0x28de, 0x11ff, false)); // Steam on another machine
    EXPECT_FALSE(IsSteamDeck(0x045e, 0x028e, true));  // a controller plugged into a Deck
}

TEST(PadGyro, AHandIsNotQuiteStill)
{
    EXPECT_EQ(0, Gyro(0.02f, -0.02f).yaw);
    EXPECT_EQ(0, Gyro(0.02f, -0.02f).pitch);
    EXPECT_EQ(0, Gyro(0.02f, -0.02f, 600).yaw); // nor is it at a high speed
}

TEST(PadGyro, Speed)
{
    const float rates[] = {1, 1, 0}, up[] = {0, 9.8f, 0};
    const Turn one = GyroAim().Tic(rates, up), two = GyroAim().Tic(rates, up, 200, 300), half = GyroAim().Tic(rates, NULL, 50);
    EXPECT_NEAR(2 * one.yaw, two.yaw, 1);
    EXPECT_NEAR(3 * one.pitch, two.pitch, 2);
    EXPECT_EQ(one.pitch, half.pitch);
    EXPECT_NEAR(one.yaw / 2, half.yaw, 1);
}

TEST(PadGyro, UprightIsWhereGravitySays)
{
    const float left = 1.5708f, s = 0.7071f, g = 9.8f;
    const int want = Gyro(0, left).yaw;

    // flat on the hands, tipped half up, upright: turning left is the same turn
    const float flat[] = {0, left, 0}, flat_up[] = {0, g, 0};
    const float half[] = {0, left * s, left * s}, half_up[] = {0, g * s, g * s};
    const float stood[] = {0, 0, left}, stood_up[] = {0, 0, g};
    EXPECT_NEAR(want, GyroAim().Tic(flat, flat_up).yaw, 3);
    EXPECT_NEAR(want, GyroAim().Tic(half, half_up).yaw, 3);
    EXPECT_NEAR(want, GyroAim().Tic(stood, stood_up).yaw, 3);
    const float right[] = {0, 0, -left};
    EXPECT_NEAR(-want, GyroAim().Tic(right, stood_up).yaw, 3);

    EXPECT_EQ(0, GyroAim().Tic(stood, flat_up).yaw); // steering with it is not turning
    EXPECT_NEAR(want, GyroAim().Tic(flat, NULL).yaw, 3); // no accelerometer
    const float off[] = {0, 0, 0}, nod[] = {1, 0, 0};
    EXPECT_NEAR(want, GyroAim().Tic(flat, off).yaw, 3);
    EXPECT_EQ(Gyro(1, 0).pitch, GyroAim().Tic(nod, stood_up).pitch);
}

TEST(MenuStick, PressesOnceAndRepeatsWhenHeld)
{
    MenuStick s;
    EXPECT_EQ(s.Tic(0, 0, 1, true), MenuStick::NONE);
    EXPECT_EQ(s.Tic(0, 1, 1, true), MenuStick::DOWN);
    int presses = 0;
    for (int i = 0; i < 13; i++)
        presses += s.Tic(0, 1, 1, true) != MenuStick::NONE;
    EXPECT_EQ(presses, 0); // a push is one step
    for (int i = 0; i < 35; i++)
        presses += s.Tic(0, 1, 1, true) == MenuStick::DOWN;
    EXPECT_EQ(presses, 9);
    EXPECT_EQ(s.Tic(0, 0, 1, true), MenuStick::NONE);
    EXPECT_EQ(s.Tic(0, -1, 1, true), MenuStick::UP);
    EXPECT_EQ(s.Tic(-1, 0, 1, true), MenuStick::LEFT);
    EXPECT_EQ(s.Tic(1, 0, 1, true), MenuStick::RIGHT);
}

TEST(MenuStick, HasToBeLetGoWhenTheMenuOpens)
{
    MenuStick s;
    EXPECT_EQ(s.Tic(0, -1, 1, false), MenuStick::NONE); // the player walks
    for (int i = 0; i < 40; i++)
        EXPECT_EQ(s.Tic(0, -1, 1, true), MenuStick::NONE);
    s.Tic(0, 0, 1, true);
    EXPECT_EQ(s.Tic(0, -1, 1, true), MenuStick::UP);
}

TEST(MenuStick, DoesNotFlutter)
{
    MenuStick s;
    s.Tic(0, 0, 1, true);
    EXPECT_EQ(s.Tic(0, 0.51f, 1, true), MenuStick::DOWN);
    EXPECT_EQ(s.Tic(0, 0.45f, 1, true), MenuStick::NONE);
    EXPECT_EQ(s.Tic(0, 0.51f, 1, true), MenuStick::NONE);
    EXPECT_EQ(s.Tic(0.6f, 0.51f, 1, true), MenuStick::NONE); // still mostly down
}

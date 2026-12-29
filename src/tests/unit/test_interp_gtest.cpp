/// \file
/// \brief The arithmetic of drawing between two tics (include/interp_math.h).

#include <gtest/gtest.h>

#include "interp_math.h"

using interp::Angle;
using interp::Coord;

static const int32_t UNIT = 1 << 16; // one map unit, 16.16

TEST(Interp, AHalfWayPositionIsHalfWay)
{
    EXPECT_EQ(15 * UNIT, Coord(10 * UNIT, 20 * UNIT, UNIT / 2));
    EXPECT_EQ(-15 * UNIT, Coord(-10 * UNIT, -20 * UNIT, UNIT / 2));
}

TEST(Interp, TheEndsAreExact)
{
    EXPECT_EQ(12345, Coord(12345, 99999, 0));
    EXPECT_EQ(99999, Coord(12345, 99999, UNIT));
}

TEST(Interp, SomethingThatJumpsIsNotDrawnOnTheWay)
{
    // a teleport: nothing moves 200 units in a tic
    EXPECT_EQ(200 * UNIT, Coord(0, 200 * UNIT, UNIT / 2));
    EXPECT_EQ(-30000 * UNIT, Coord(30000 * UNIT, -30000 * UNIT, UNIT / 2));
}

TEST(Interp, AnglesTurnTheShortWay)
{
    const uint32_t deg = 0x100000000ull / 360;
    EXPECT_NEAR(0.0, double(int32_t(Angle(uint32_t(0u - 10 * deg), 10 * deg, UNIT / 2))), 2.0);
    EXPECT_NEAR(double(10 * deg), double(Angle(0, 20 * deg, UNIT / 2)), 2.0);
}

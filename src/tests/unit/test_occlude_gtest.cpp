// GL renderer angular occlusion (#60): the solidsegs list of r_bsp.cpp R_ClipSolidWallSegment
// kept in angle space.
#include <gtest/gtest.h>

#include <cmath>

#include "hardware/hw_occlude.h"

using namespace hwocclude;

static const double H = 0.9; // half field of view

TEST(Occluder, EmptyListSeesEverythingInTheCone)
{
    Occluder o;
    o.Reset(H);
    EXPECT_TRUE(o.IsVisible(-0.1, 0.1));
    EXPECT_FALSE(o.Full());
}

TEST(Occluder, SolidRangeHidesWhatIsBehindItButNotItsNeighbours)
{
    Occluder o;
    o.Reset(H);
    o.AddSolid(-0.2, 0.3);
    EXPECT_FALSE(o.IsVisible(-0.1, 0.2));
    EXPECT_TRUE(o.IsVisible(0.2, 0.4));
    EXPECT_TRUE(o.IsVisible(-0.5, -0.1));
    EXPECT_TRUE(o.IsVisible(-0.5, 0.5)); // sticks out on both sides
}

TEST(Occluder, TouchingSolidsMergeSoNoSlitRemains)
{
    Occluder o;
    o.Reset(H);
    o.AddSolid(0.0, 0.2);
    o.AddSolid(0.2 + 1e-9, 0.5); // shared vertex, rounding
    EXPECT_EQ(1, o.Count());
    EXPECT_FALSE(o.IsVisible(0.1, 0.4));
}

TEST(Occluder, AGapBetweenTwoSolidsLetsTheViewThrough)
{
    Occluder o;
    o.Reset(H);
    o.AddSolid(-0.5, -0.1);
    o.AddSolid(0.1, 0.5);
    EXPECT_EQ(2, o.Count());
    EXPECT_TRUE(o.IsVisible(-0.05, 0.05));
    EXPECT_FALSE(o.IsVisible(-0.4, -0.2));
}

TEST(Occluder, CoveringTheWholeConeIsFull)
{
    Occluder o;
    o.Reset(H);
    o.AddSolid(-1.0, 0.0);
    EXPECT_FALSE(o.Full());
    o.AddSolid(0.0, 1.0);
    EXPECT_TRUE(o.Full());
}

TEST(Occluder, InsertionOrderDoesNotMatter)
{
    Occluder a, b;
    a.Reset(H);
    b.Reset(H);
    a.AddSolid(0.3, 0.5);
    a.AddSolid(-0.5, -0.3);
    a.AddSolid(-0.35, 0.35);
    b.AddSolid(-0.35, 0.35);
    b.AddSolid(-0.5, -0.3);
    b.AddSolid(0.3, 0.5);
    EXPECT_EQ(1, a.Count());
    EXPECT_EQ(1, b.Count());
    EXPECT_FALSE(a.IsVisible(-0.5, 0.5));
    EXPECT_FALSE(b.IsVisible(-0.5, 0.5));
}

TEST(ClipSeg, SegAheadSpansItsAngles)
{
    // viewer at origin looking along +x; wall at x=10 from y=+5 (left) to y=-5 (right)
    SegSpan s = ClipSegToView(10, 5, 10, -5, 0, 0, 0, H);
    ASSERT_TRUE(s.facing);
    ASSERT_EQ(1, s.n);
    EXPECT_NEAR(-std::atan2(5, 10), s.iv[0].lo, 1e-9);
    EXPECT_NEAR(std::atan2(5, 10), s.iv[0].hi, 1e-9);
}

TEST(ClipSeg, BackFacingSegIsIgnored)
{
    SegSpan s = ClipSegToView(10, -5, 10, 5, 0, 0, 0, H); // right to left: seen from behind
    EXPECT_FALSE(s.facing);
}

TEST(ClipSeg, SegBehindTheViewerIsOutsideTheCone)
{
    SegSpan s = ClipSegToView(-10, -5, -10, 5, 0, 0, 3.14159265358979, H);
    EXPECT_TRUE(s.facing);
    EXPECT_EQ(1, s.n);
    // looking along -x, the same wall is ahead; looking along +x it is behind:
    s = ClipSegToView(-10, -5, -10, 5, 0, 0, 0, H);
    EXPECT_EQ(0, s.n);
}

TEST(ClipSeg, LongSegIsClippedToTheCone)
{
    SegSpan s = ClipSegToView(1, 100, 1, -100, 0, 0, 0, H);
    ASSERT_TRUE(s.facing);
    ASSERT_EQ(1, s.n);
    EXPECT_DOUBLE_EQ(-H, s.iv[0].lo);
    EXPECT_DOUBLE_EQ(H, s.iv[0].hi);
}

TEST(ClipSeg, NearerWallHidesAFartherOne)
{
    Occluder o;
    o.Reset(H);
    SegSpan near = ClipSegToView(5, 4, 5, -4, 0, 0, 0, H);
    SegSpan far = ClipSegToView(20, 6, 20, -6, 0, 0, 0, H);
    ASSERT_EQ(1, near.n);
    o.AddSolid(near.iv[0].lo, near.iv[0].hi);
    // the far wall (|angle| up to atan(0.3)=0.29) is inside the near wall's atan(0.8)=0.67
    EXPECT_FALSE(o.IsVisible(far.iv[0].lo, far.iv[0].hi));
}

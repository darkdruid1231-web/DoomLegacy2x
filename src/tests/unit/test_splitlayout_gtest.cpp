#include "splitlayout.h"
#include <gtest/gtest.h>

TEST(SplitLayout, Grid)
{
    const int cols[] = {1, 1, 2, 2, 3, 3, 4, 4};
    for (int n = 1; n <= 8; n++)
    {
        int c, r;
        SplitGrid(n, c, r);
        EXPECT_EQ(c, cols[n - 1]) << n << " players";
        EXPECT_EQ(r, n == 1 ? 1 : 2) << n << " players";
    }
}

// The status info at the bottom of the screen ends up at the bottom of each view, messages at
// the top stay at the top, and the middle stays in the middle.
TEST(SplitLayout, HudStaysInItsView)
{
    const int W = 1280, H = 720;
    for (int n = 2; n <= 8; n++)
        for (int i = 0; i < n; i++)
        {
            SplitCell c = SplitViewCell(n, i, W, H);
            const float pts[][2] = {{0, 0}, {W / 2, H / 2}, {W, H}};
            float out[3][2];
            for (int k = 0; k < 3; k++)
            {
                out[k][0] = pts[k][0];
                out[k][1] = pts[k][1];
                SplitMapPoint(c, SplitShrink(n), W, H, out[k][0], out[k][1]);
                EXPECT_GE(out[k][0], c.x - 1); // a cell is a whole number of pixels
                EXPECT_LE(out[k][0], c.x + c.w + 1);
                EXPECT_GE(out[k][1], c.y - 1);
                EXPECT_LE(out[k][1], c.y + c.h + 1);
            }
            EXPECT_NEAR(out[0][1], c.y, 1);
            EXPECT_NEAR(out[1][0], c.x + c.w / 2.0f, 1);
            EXPECT_NEAR(out[1][1], c.y + c.h / 2.0f, 1);
            EXPECT_NEAR(out[2][1], c.y + c.h, 1);
        }
}

// Every view lies on the screen and no two overlap, also at sizes that do not divide evenly.
TEST(SplitLayout, CellsFitAndDoNotOverlap)
{
    const int sizes[][2] = {{320, 200}, {640, 400}, {1366, 768}, {1920, 1080}};
    for (const auto &s : sizes)
        for (int n = 1; n <= 8; n++)
            for (int i = 0; i < n; i++)
            {
                SplitCell a = SplitViewCell(n, i, s[0], s[1]);
                EXPECT_GE(a.x, 0);
                EXPECT_GE(a.y, 0);
                EXPECT_LE(a.x + a.w, s[0]);
                EXPECT_LE(a.y + a.h, s[1]);
                for (int j = 0; j < i; j++)
                {
                    SplitCell b = SplitViewCell(n, j, s[0], s[1]);
                    EXPECT_TRUE(a.x >= b.x + b.w || b.x >= a.x + a.w || a.y >= b.y + b.h ||
                                b.y >= a.y + a.h)
                        << n << " players, views " << i << " and " << j;
                }
            }
}

// The shapes that are made up for sprites (hw_solid.cpp): round where the outline is round, and the
// normals point away from the middle.
#include <gtest/gtest.h>

#include <cmath>
#include <vector>

#include "hardware/hw_solid.h"

/// A gray disc in the middle of an empty picture.
static std::vector<unsigned char> Disc(int size, float radius)
{
    std::vector<unsigned char> v(size_t(4) * size * size);
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++)
            if (std::hypot(x - (size - 1) / 2.0f, y - (size - 1) / 2.0f) < radius)
                for (int k = 0; k < 4; k++)
                    v[4 * (y * size + x) + k] = k < 3 ? 128 : 255;
    return v;
}

TEST(Solid, DiscBecomesABall)
{
    const int N = 41;
    const solid::shape_t s = solid::MakeShape(Disc(N, 16).data(), N, N, false);
    ASSERT_EQ(s.rgba.size(), size_t(4) * N * N);
    EXPECT_GT(s.depth, 9);
    EXPECT_LT(s.depth, 17);
    auto at = [&](int x, int y, int k) { return int(s.rgba[4 * (y * N + x) + k]); };
    EXPECT_GT(at(20, 20, 2), 245);              // thickest in the middle,
    EXPECT_LT(at(6, 20, 2), at(12, 20, 2));     // thinner to the rim
    EXPECT_EQ(at(0, 0, 2), 0);                  // and nothing around it
    EXPECT_NEAR(at(20, 20, 0), 127, 2);
    EXPECT_NEAR(at(20, 20, 1), 127, 2);
    EXPECT_LT(at(6, 20, 0), 90);                // to the left,
    EXPECT_GT(at(34, 20, 0), 165);              // to the right,
    EXPECT_GT(at(20, 6, 1), 165);               // up
    EXPECT_LT(at(20, 34, 1), 90);               // and down
}

TEST(Solid, WeaponGoesOnBelowThePicture)
{
    const int N = 24;
    std::vector<unsigned char> v(size_t(4) * N * N, 255);
    const solid::shape_t item = solid::MakeShape(v.data(), N, N, false), held = solid::MakeShape(v.data(), N, N, true);
    const int below = 4 * ((N - 1) * N + N / 2) + 1;
    EXPECT_LT(item.rgba[below], 100);
    EXPECT_NEAR(held.rgba[below], 127, 6);
}

TEST(Solid, NothingToSee)
{
    std::vector<unsigned char> v(4);
    const solid::shape_t s = solid::MakeShape(v.data(), 1, 1, true);
    EXPECT_EQ(s.depth, 0);
    EXPECT_EQ(s.rgba[2], 0);
}

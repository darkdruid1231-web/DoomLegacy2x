// Items as models of small blocks (hw_block.cpp).
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "hardware/hw_block.h"

static std::vector<block::vert_t> Box(int w, int h, bool round)
{
    return block::MakeModel(std::vector<unsigned char>(size_t(4) * w * h, 255).data(), w, h, round ? block::ROUND : block::SLAB);
}

TEST(Block, NothingFromAnEmptyPicture)
{
    EXPECT_TRUE(block::MakeModel(std::vector<unsigned char>(4 * 8 * 8).data(), 8, 8, block::SLAB).empty());
}

TEST(Block, ModelIsClosedAndFacesOutside)
{
    for (bool round : {false, true})
    {
        const std::vector<block::vert_t> v = Box(20, 12, round);
        ASSERT_EQ(v.size() % 4, 0u);
        // the volume from the sides alone: right only if they are all there and none is turned around
        double volume = 0;
        for (size_t i = 0; i < v.size(); i += 4)
            for (int t : {1, 2})
            {
                const float *a = v[i].at, *b = v[i + t].at, *c = v[i + t + 1].at;
                volume += (a[0] * (b[1] * c[2] - b[2] * c[1]) - a[1] * (b[0] * c[2] - b[2] * c[0]) +
                           a[2] * (b[0] * c[1] - b[1] * c[0])) / 6;
            }
        if (round)
            EXPECT_NEAR(std::fabs(volume), 3.1416 * 10 * 10 * 12, 300);
        else // a slab with 6 blocks of depth, 4 at the edges
            EXPECT_NEAR(std::fabs(volume), 20 * 12 * 4 + 18 * 10 * 2, 1e-2);
    }
}

TEST(Block, RoundIsAsDeepAsWide)
{
    float wide = 0, deep = 0;
    for (const block::vert_t &v : Box(20, 12, true))
    {
        wide = std::max(wide, v.at[0]);
        deep = std::max(deep, v.at[1]);
    }
    EXPECT_EQ(wide, 10);
    EXPECT_EQ(deep, 10);
    EXPECT_EQ(block::KindOf("BAR1"), block::BARREL);
    EXPECT_EQ(block::KindOf("BON1"), block::ROUND);
    EXPECT_EQ(block::KindOf("MEDI"), block::SLAB);
    EXPECT_EQ(block::KindOf("BKEY"), block::THIN);
}

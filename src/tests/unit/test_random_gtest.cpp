// The play simulation's fractional random numbers (RandomS, Random) must be part of the game
// state: a netgame client that joins by savegame has to draw what everyone else draws.
#include <gtest/gtest.h>

#include <vector>

#include "m_random.h"
#include "parity_trace.h"

// what m_random.cpp needs of the engine's tracer
bool parity_trace_hot = false;
void ParityTrace_Random(unsigned, unsigned, void *) {}

static std::vector<float> Draw(int n)
{
    std::vector<float> v;
    for (int i = 0; i < n; i++)
    {
        v.push_back(RandomS());
        v.push_back(Random());
        v.push_back(RandomGauss());
    }
    return v;
}

TEST(SimRandom, ContinuesFromASavedState)
{
    M_ClearRandom();
    Draw(7);
    uint32_t lo, hi;
    P_GetFloatState(lo, hi);
    std::vector<float> first = Draw(20);
    Draw(100); // a machine with another history
    P_SetFloatState(lo, hi);
    EXPECT_EQ(first, Draw(20));
}

TEST(SimRandom, ANewGameStartsItOver)
{
    M_ClearRandom();
    std::vector<float> first = Draw(20);
    M_ClearRandom();
    EXPECT_EQ(first, Draw(20));
}

TEST(SimRandom, BotsDrawFromTheirOwnStream)
{
    // only the server runs bots, so their rolls must not move the shared stream
    M_ClearRandom();
    std::vector<float> first = Draw(20);
    M_ClearRandom();
    for (int i = 0; i < 50; i++)
    {
        B_Uniform();
        B_UniformS();
    }
    EXPECT_EQ(first, Draw(20));
}

TEST(SimRandom, Ranges)
{
    M_ClearRandom();
    float lowest = 0, highest = 0;
    for (int i = 0; i < 10000; i++)
    {
        float u = Random(), s = RandomS();
        ASSERT_GE(u, 0.0f);
        ASSERT_LT(u, 1.0f);
        ASSERT_GT(s, -1.0f);
        ASSERT_LT(s, 1.0f);
        lowest = s < lowest ? s : lowest;
        highest = s > highest ? s : highest;
    }
    EXPECT_LT(lowest, -0.9f);
    EXPECT_GT(highest, 0.9f);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

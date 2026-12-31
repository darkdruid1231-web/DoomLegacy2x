// A client runs the server's tics on an even beat, however unevenly they arrive, and no later
// than that takes.
#include <gtest/gtest.h>

#include <cmath>
#include <random>
#include <vector>

#include "playout.h"

struct Link
{
    double delay = 40, jitter = 0, loss = 0;
};

/// when each of `n` tics can be had: each packet repeats the tics before it, as in ticstream.h
static std::vector<double> Arrivals(int n, const Link &link, double period = Playout::TIC)
{
    std::mt19937 rng(1);
    std::uniform_real_distribution<double> any(0, 1);
    std::vector<double> at(n + 1, 1e9);
    at[0] = 0;
    for (int i = 1; i <= n; i++)
    {
        const bool lost = any(rng) < link.loss;
        const double t = i * period + link.delay + any(rng) * link.jitter;
        for (int k = i; !lost && k > 0 && k > i - 30; k--)
            at[k] = std::min(at[k], t);
    }
    for (int i = 1; i <= n; i++)
        at[i] = std::max(at[i], at[i - 1]);
    return at;
}

/// Looks every 4 ms.  When each tic was run.
static std::vector<double> Play(Playout &p, const std::vector<double> &at, double busy_from = 1e9,
                                double busy_to = 1e9)
{
    std::vector<double> ran;
    size_t have = 0;
    for (double now = 0; ran.size() + 1 < at.size() && now < 1e7; now += 4)
    {
        if (now >= busy_from && now < busy_to)
            continue;
        p.Looked(now);
        while (have + 1 < at.size() && at[have + 1] <= now)
            have++;
        if (have)
            p.Arrived(uint32_t(have), now);
        while (ran.size() < have && p.Due(uint32_t(ran.size() + 1)) <= now)
        {
            ran.push_back(now);
            p.Ran();
        }
    }
    return ran;
}

/// tics a good deal too early or too late after the one before, from tic `from`
static int Stutters(const std::vector<double> &ran, size_t from)
{
    int n = 0;
    for (size_t i = from; i < ran.size(); i++)
        n += std::fabs(ran[i] - ran[i - 1] - Playout::TIC) > 14;
    return n;
}

TEST(Playout, AnEvenConnectionCostsNothing)
{
    Playout p;
    const std::vector<double> at = Arrivals(1000, Link());
    const std::vector<double> ran = Play(p, at);
    ASSERT_EQ(ran.size(), 1000u);
    for (size_t i = 0; i < ran.size(); i++)
        ASSERT_LE(ran[i] - at[i + 1], 9) << i; // it looks every 4 ms
    EXPECT_EQ(Stutters(ran, 1), 0);
}

TEST(Playout, UnevenDeliveryDoesNotShow)
{
    Playout p;
    Link link;
    link.jitter = 60;
    link.loss = 0.02;
    const std::vector<double> at = Arrivals(3000, link);
    std::vector<double> as_they_come(at.begin() + 1, at.end());
    const std::vector<double> ran = Play(p, at);
    ASSERT_EQ(ran.size(), 3000u);
    EXPECT_GT(Stutters(as_they_come, 100), 1000);
    EXPECT_LT(Stutters(ran, 100), 60);
    EXPECT_LT(p.Extra(), 75); // hardly more than the jitter
}

TEST(Playout, TheDelayGoesWhenTheConnectionIsGoodAgain)
{
    Playout p;
    Link bad;
    bad.jitter = 100;
    std::vector<double> at = Arrivals(1000, bad);
    const std::vector<double> good = Arrivals(2000, Link());
    at.insert(at.end(), good.begin() + 1001, good.end());
    for (size_t i = 1; i < at.size(); i++)
        at[i] = std::max(at[i], at[i - 1]);
    const std::vector<double> ran = Play(p, at);
    ASSERT_EQ(ran.size(), 2000u);
    EXPECT_LT(p.Extra(), 6);
    EXPECT_EQ(Stutters(ran, 1010), 0); // and nobody sees it go
}

TEST(Playout, TheDelayHasALimit)
{
    Playout p;
    Link link;
    link.jitter = 1500;
    Play(p, Arrivals(1000, link));
    EXPECT_LE(p.Extra(), Playout::MAX_EXTRA + 1);
}

TEST(Playout, ASlowerServerIsFollowed)
{
    Playout p;
    const std::vector<double> at = Arrivals(3000, Link(), Playout::TIC * 1.02);
    const std::vector<double> ran = Play(p, at);
    ASSERT_EQ(ran.size(), 3000u);
    EXPECT_LT(ran.back() - at.back(), 50);
}

TEST(Playout, AHaltOfTheServerIsNoDelay)
{
    Playout p;
    std::vector<double> at = Arrivals(1000, Link());
    for (size_t i = 501; i < at.size(); i++)
        at[i] += 5000;
    const std::vector<double> ran = Play(p, at);
    ASSERT_EQ(ran.size(), 1000u);
    EXPECT_LT(ran.back() - at.back(), 9);
    EXPECT_EQ(Stutters(ran, 502), 0);
}

TEST(Playout, WhatWaitedForABusyMachineRunsAtOnce)
{
    Playout p;
    const std::vector<double> at = Arrivals(1000, Link());
    const std::vector<double> ran = Play(p, at, 10000, 12000);
    ASSERT_EQ(ran.size(), 1000u);
    EXPECT_LT(ran[440] - at[441], 9); // caught up
    EXPECT_EQ(Stutters(ran, 440), 0);
    EXPECT_LT(p.Extra(), 6);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

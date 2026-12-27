#include <gtest/gtest.h>

#include "net/silence.h"

// check every 100 ms from "from" to "to" with a server last heard at "heard"
static uint32_t FirstSilent(SilenceWatch &w, uint32_t from, uint32_t to, uint32_t heard)
{
    for (uint32_t t = from; t != to; t += 100)
        if (w.Silent(t, heard))
            return t;
    return 0;
}

TEST(SilenceWatch, TwentyFiveSecondsWithoutAWord)
{
    SilenceWatch w;
    EXPECT_EQ(26000u, FirstSilent(w, 1000, 50000, 1000));
}

TEST(SilenceWatch, AServerThatAnswersIsNeverSilent)
{
    SilenceWatch w;
    for (uint32_t t = 0; t < 100000; t += 100)
        EXPECT_FALSE(w.Silent(t, t - t % 500));
}

TEST(SilenceWatch, OurOwnLongLoadDoesNotCount)
{
    SilenceWatch w;
    EXPECT_FALSE(w.Silent(1000, 1000));
    // forty seconds busy loading, and the answers not read yet
    EXPECT_FALSE(w.Silent(41000, 1000));
    EXPECT_EQ(66000u, FirstSilent(w, 41100, 90000, 1000));
}

TEST(SilenceWatch, TheClockMayWrap)
{
    SilenceWatch w;
    const uint32_t start = 0xFFFFF000u;
    EXPECT_EQ(uint32_t(start + 25000), FirstSilent(w, start, start + 50000, start));
}

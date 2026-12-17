// Window gate for the parity trace. The hot flag stays false outside the
// requested tics, and P_Random logging is a no-op there.
#include <cstdio>
#include <string>

#include <gtest/gtest.h>

#include "parity_trace.h"

static std::string ReadFile(const char *path)
{
    std::string s;
    FILE *f = fopen(path, "r");
    if (!f)
        return s;
    char buf[256];
    while (fgets(buf, sizeof buf, f))
        s += buf;
    fclose(f);
    return s;
}

TEST(TraceWindow, Parse)
{
    int lo = -1, hi = -1;
    EXPECT_TRUE(ParityTrace_ParseWindow("4:9", &lo, &hi));
    EXPECT_EQ(lo, 4);
    EXPECT_EQ(hi, 9);
    EXPECT_TRUE(ParityTrace_ParseWindow("4", &lo, &hi));
    EXPECT_EQ(lo, 4);
    EXPECT_EQ(hi, 4);
    EXPECT_TRUE(ParityTrace_ParseWindow("0:0", &lo, &hi));
    EXPECT_FALSE(ParityTrace_ParseWindow("9:4", &lo, &hi));
    EXPECT_FALSE(ParityTrace_ParseWindow("x:1", &lo, &hi));
    EXPECT_FALSE(ParityTrace_ParseWindow("", &lo, &hi));
    EXPECT_FALSE(ParityTrace_ParseWindow("4:9z", &lo, &hi));
    EXPECT_FALSE(ParityTrace_ParseWindow(NULL, &lo, &hi));
}

TEST(TraceWindow, HotOnlyInsideTheWindow)
{
    EXPECT_FALSE(parity_trace_hot);
    EXPECT_FALSE(parity_trace_armed);
    ParityTrace_Random(1, 2, NULL); // disabled: must not touch a file
    ParityTrace_BeginTic(4);
    EXPECT_FALSE(parity_trace_hot);

    const char *path = "trace-window-test.txt";
    remove(path);
    FILE *f = fopen(path, "w");
    ASSERT_TRUE(f != NULL);
    ParityTrace_Arm(4, 9, f, true);
    EXPECT_TRUE(parity_trace_armed);
    EXPECT_TRUE(parity_trace_monsters);
    EXPECT_FALSE(parity_trace_hot);

    ParityTrace_BeginTic(3);
    EXPECT_FALSE(parity_trace_hot);
    ParityTrace_Random(1, 2, NULL);

    ParityTrace_BeginTic(4);
    EXPECT_TRUE(parity_trace_hot);
    ParityTrace_Random(3, 17, NULL);
    ParityTrace_EndTic();
    EXPECT_FALSE(parity_trace_hot);
    ParityTrace_Random(9, 9, NULL);

    ParityTrace_BeginTic(9);
    EXPECT_TRUE(parity_trace_hot);
    ParityTrace_Random(8, 4, NULL);
    ParityTrace_BeginTic(10);
    EXPECT_FALSE(parity_trace_hot);
    fflush(f);
    fclose(f);

    const std::string body = ReadFile(path);
    EXPECT_EQ(body, "RNG 4 3 17 ?\nRNG 9 8 4 ?\n");
    remove(path);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

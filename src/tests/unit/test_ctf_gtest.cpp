/// Capture the flag: who takes a flag and who returns it (include/ctf.h).
#include "ctf.h"

#include <gtest/gtest.h>

using namespace ctf;
using sides::BLUE;
using sides::RED;

TEST(Ctf, TheOtherSideTakesAFlagAndItsOwnReturnsIt)
{
    EXPECT_EQ(TAKE, Touched(HOME, BLUE, RED));
    EXPECT_EQ(TAKE, Touched(DROPPED, RED, BLUE));
    EXPECT_EQ(RETURN, Touched(DROPPED, RED, RED));
    EXPECT_EQ(NOTHING, Touched(HOME, RED, RED));
}

TEST(Ctf, NobodyTakesACarriedFlagOrPlaysWithoutASide)
{
    EXPECT_EQ(NOTHING, Touched(CARRIED, BLUE, RED));
    EXPECT_EQ(NOTHING, Touched(CARRIED, BLUE, BLUE));
    EXPECT_EQ(NOTHING, Touched(HOME, BLUE, sides::EITHER));
    EXPECT_EQ(NOTHING, Touched(DROPPED, BLUE, sides::EITHER));
}

TEST(Ctf, Other)
{
    EXPECT_EQ(RED, Other(BLUE));
    EXPECT_EQ(BLUE, Other(RED));
}

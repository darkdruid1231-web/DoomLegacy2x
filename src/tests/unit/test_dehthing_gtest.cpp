// DeHackEd thing number translation, 1x dehacked.c:1160-1262 (lookup_thing_type).
#include <gtest/gtest.h>

#include "dehthing.h"

using namespace dehthing;

TEST(DehThing, PrBoomNumbers)
{
    EXPECT_EQ(MT_PUSH, Lookup(TTC_PRBOOM, false, false, 137, 0));
    EXPECT_EQ(MT_PULL, Lookup(TTC_PRBOOM, false, false, 138, 0));
    EXPECT_EQ(MT_DOGS, Lookup(TTC_PRBOOM, false, false, 139, 0));
    EXPECT_EQ(-1, Lookup(TTC_PRBOOM, false, false, 140, 0));
}

TEST(DehThing, BoomNumbersOnlyUpTo139)
{
    EXPECT_EQ(MT_DOGS, Lookup(TTC_BOOM, false, false, 139, 0));
    EXPECT_EQ(-1, Lookup(TTC_BOOM, false, false, 140, 0)); // Eternity's dog is not Boom's
    // detection stands in for the command line
    EXPECT_EQ(MT_PUSH, Lookup(TTC_UNK, false, true, 137, 0));
}

TEST(DehThing, EternityNumbers)
{
    EXPECT_EQ(MT_DOGS, Lookup(TTC_EE, false, false, 140, 0));
    EXPECT_EQ(MT_CAMERA, Lookup(TTC_EE, false, false, 143, 0));
    EXPECT_EQ(-1, Lookup(TTC_EE, false, false, 137, 0));
}

TEST(DehThing, LegacyKeepsNumbersButReadsDescriptions)
{
    EXPECT_EQ(-1, Lookup(TTC_UNK, true, true, 139, 0)); // Legacy wins over Boom
    bool dog = false;
    EXPECT_EQ(MT_DOGS, Lookup(TTC_UNK, false, false, 139, "(Dog)", &dog));
    EXPECT_TRUE(dog);
    bool leg = false;
    EXPECT_EQ(MT_SMOK, Lookup(TTC_UNK, true, false, 150, "(SMOKE)", &dog, &leg));
    EXPECT_FALSE(dog);
    EXPECT_TRUE(leg);
    EXPECT_EQ(-1, Lookup(TTC_UNK, false, false, 5, "(Zombieman)"));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

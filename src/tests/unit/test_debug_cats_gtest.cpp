// Tests for the debug categories: debug output stays off the screen unless a category is switched on.
#include <gtest/gtest.h>
#include <string>
#include "debug_cats.h"

using namespace dbg;

class DebugCats : public ::testing::Test
{
  protected:
    void SetUp() override { DisableAll(); }
};

TEST_F(DebugCats, EverythingIsOffByDefault)
{
    for (int i = 0; i < NUM_CATS; i++)
        EXPECT_FALSE(Enabled(Cat(i))) << Name(Cat(i));
    EXPECT_FALSE(AnyEnabled());
}

TEST_F(DebugCats, EveryCategoryHasAUniqueLowercaseName)
{
    for (int i = 0; i < NUM_CATS; i++)
    {
        std::string n = Name(Cat(i));
        EXPECT_FALSE(n.empty());
        EXPECT_EQ(Cat(i), Find(n.c_str())) << n;
        for (char ch : n)
            EXPECT_TRUE(ch >= 'a' && ch <= 'z') << n;
        EXPECT_FALSE(std::string(Describe(Cat(i))).empty()) << n;
    }
}

TEST_F(DebugCats, OneCategoryAtATime)
{
    EXPECT_TRUE(Parse("acs", NULL));
    EXPECT_TRUE(Enabled(CAT_ACS));
    EXPECT_FALSE(Enabled(CAT_VIDEO));
    EXPECT_TRUE(AnyEnabled());
}

TEST_F(DebugCats, ListSwitchesSeveralOn)
{
    EXPECT_TRUE(Parse("acs,video, map", NULL));
    EXPECT_TRUE(Enabled(CAT_ACS));
    EXPECT_TRUE(Enabled(CAT_VIDEO));
    EXPECT_TRUE(Enabled(CAT_MAP));
    EXPECT_FALSE(Enabled(CAT_NET));
}

TEST_F(DebugCats, AllAndNone)
{
    EXPECT_TRUE(Parse("all", NULL));
    for (int i = 0; i < NUM_CATS; i++)
        EXPECT_TRUE(Enabled(Cat(i)));
    EXPECT_TRUE(Parse("none", NULL));
    EXPECT_FALSE(AnyEnabled());
}

TEST_F(DebugCats, MinusSwitchesOneOffAfterAll)
{
    EXPECT_TRUE(Parse("all,-video", NULL));
    EXPECT_FALSE(Enabled(CAT_VIDEO));
    EXPECT_TRUE(Enabled(CAT_ACS));
}

TEST_F(DebugCats, UnknownNameIsRejectedAndChangesNothing)
{
    std::string err;
    EXPECT_FALSE(Parse("acs,bogus", &err));
    EXPECT_NE(std::string::npos, err.find("bogus"));
    EXPECT_FALSE(Enabled(CAT_ACS)) << "a bad list must not half apply";
}

TEST_F(DebugCats, NamesAreCaseInsensitive)
{
    EXPECT_TRUE(Parse("ACS", NULL));
    EXPECT_TRUE(Enabled(CAT_ACS));
}

TEST_F(DebugCats, StatusListsTheEnabledOnes)
{
    EXPECT_EQ("none", Status());
    Parse("acs,map", NULL);
    EXPECT_EQ("map,acs", Status()); // in category order
    Parse("all", NULL);
    EXPECT_EQ("all", Status());
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

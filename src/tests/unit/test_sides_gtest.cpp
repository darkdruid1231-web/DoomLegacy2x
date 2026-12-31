/// Who plays for blue and who for red (include/sides.h).
#include "sides.h"

#include <gtest/gtest.h>

using namespace sides;

static std::vector<int> Filled(std::vector<Member> all)
{
    Fill(all);
    std::vector<int> r;
    for (const Member &m : all)
        r.push_back(m.side);
    return r;
}

TEST(Sides, PeopleKeepTheirsAndTheRestGoWhereFewerAre)
{
    EXPECT_EQ((std::vector<int>{BLUE, RED, BLUE, RED}), Filled({{0, false}, {0, false}, {0, false}, {0, false}}));
    // friends may all stand together: nobody is moved who chose
    EXPECT_EQ((std::vector<int>{RED, RED, BLUE}), Filled({{RED, false}, {RED, false}, {0, false}}));
    EXPECT_EQ((std::vector<int>{RED, RED, RED}), Filled({{RED, false}, {RED, false}, {RED, false}}));
}

TEST(Sides, BotsComeLastAndEvenItOut)
{
    // the bot stands first in the list, and still waits for the player
    EXPECT_EQ((std::vector<int>{RED, BLUE}), Filled({{0, true}, {0, false}}));
    EXPECT_EQ((std::vector<int>{RED, RED, BLUE, BLUE}), Filled({{RED, false}, {RED, false}, {0, true}, {0, true}}));
    // two players changed over: bots follow the other way, as few as it takes
    EXPECT_EQ((std::vector<int>{RED, RED, BLUE, BLUE}), Filled({{RED, false}, {RED, false}, {RED, true}, {BLUE, true}}));
    EXPECT_EQ((std::vector<int>{RED, RED, BLUE}), Filled({{RED, false}, {RED, true}, {BLUE, true}})); // one more is even enough
}

TEST(Sides, NonsenseIsNoSide)
{
    EXPECT_EQ((std::vector<int>{BLUE, RED}), Filled({{77, false}, {-1, false}}));
}

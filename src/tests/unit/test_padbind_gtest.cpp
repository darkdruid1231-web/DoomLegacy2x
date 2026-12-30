// What each button of a controller does, and how that is written down.

#include <gtest/gtest.h>

#include "padbind.h"

using namespace padbind;

TEST(PadBind, StartsWithTheUsualButtons)
{
    Layout l;
    EXPECT_EQ(FIRE, l.action[R2]);
    EXPECT_EQ(USE, l.action[A]);
    EXPECT_EQ(MAP, l.action[Y]);
    EXPECT_EQ(NOTHING, l.action[L4]);
    EXPECT_EQ(Y, l.Find(MAP));
}

TEST(PadBind, EveryButtonAndActionHasAWordOfItsOwn)
{
    for (int i = 0; i < NUM_INPUTS; i++)
        for (int a = 0; a < NUM_ACTIONS; a++)
        {
            Layout l;
            ASSERT_TRUE(l.Set(InputWord(i), ActionWord(a))) << i << " " << a;
            EXPECT_EQ(a, l.action[i]);
            EXPECT_STRNE("", ActionName(a));
            // and nothing else changed
            for (int k = 0; k < NUM_INPUTS; k++)
                if (k != i)
                    EXPECT_EQ(Layout::Usual(k), l.action[k]);
        }
}

TEST(PadBind, UnknownWordsChangeNothing)
{
    Layout l;
    EXPECT_FALSE(l.Set("l9", "fire"));
    EXPECT_FALSE(l.Set("a", "dance"));
    EXPECT_FALSE(l.Set("", ""));
    EXPECT_EQ(USE, l.action[A]);
}

TEST(PadBind, SeveralButtonsMayDoTheSame)
{
    Layout l; // B and L2 both jump
    EXPECT_TRUE(l.Held(JUMP, 1u << B));
    EXPECT_TRUE(l.Held(JUMP, 1u << L2));
    EXPECT_FALSE(l.Held(JUMP, 1u << A | 1u << R5));
    l.Set("b", "none");
    l.Set("l2", "none");
    EXPECT_FALSE(l.Held(JUMP, ~0u));
    EXPECT_EQ(-1, l.Find(JUMP));
}

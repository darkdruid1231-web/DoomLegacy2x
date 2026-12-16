// Characterises 1x node patrolling (p_enemy.c:2967-3003, t_func.c SF_SetNode*).
#include <gtest/gtest.h>

#include "nodepatrol.h"

// 1x p_enemy.c:2975: "<= actor->target->info->radius"
TEST(NodePatrol, ReachedWhenWithinRadius)
{
    EXPECT_TRUE(nodepatrol::Reached(8, 8));
    EXPECT_TRUE(nodepatrol::Reached(0, 8));
    EXPECT_FALSE(nodepatrol::Reached(9, 8));
}

// p_enemy.c:2983: nodescript is stored +1 (0 = none); the script run is nodescript-1.
TEST(NodePatrol, ScriptIsStoredPlusOne)
{
    EXPECT_EQ(-1, nodepatrol::OnTouch(0, 0, false).run_script);
    EXPECT_EQ(0, nodepatrol::OnTouch(1, 0, false).run_script);
    EXPECT_EQ(6, nodepatrol::OnTouch(7, 0, false).run_script);
    EXPECT_EQ(1, nodepatrol::StoredScript(0));
    EXPECT_EQ(8, nodepatrol::StoredScript(7));
}

// p_enemy.c:2989: reactiontime is set only when nodewait is non-zero.
TEST(NodePatrol, WaitOnlyWhenNonZero)
{
    EXPECT_EQ(0, nodepatrol::OnTouch(0, 0, false).wait);
    EXPECT_EQ(35, nodepatrol::OnTouch(0, 35, false).wait);
}

// p_enemy.c:2993-3003: with a next node, advance to it; otherwise drop the target.
TEST(NodePatrol, AdvancesOrEnds)
{
    EXPECT_TRUE(nodepatrol::OnTouch(0, 0, true).advance);
    EXPECT_FALSE(nodepatrol::OnTouch(0, 0, false).advance);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

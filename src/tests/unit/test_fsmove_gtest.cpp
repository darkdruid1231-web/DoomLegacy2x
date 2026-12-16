// FraggleScript playerproperty() state (1x extramovefactor, jumpgravity, GB_locked) is cleared per level.
#include <gtest/gtest.h>

#include "fsmove.h"

TEST(FsMove, DefaultsAndReset)
{
    FSMove &m = fsmove();
    m.Reset();
    EXPECT_EQ(0, m.extramovefactor);
    EXPECT_FALSE(m.jump_set);
    EXPECT_FALSE(m.locked);

    m.extramovefactor = 500;
    m.jump_set = true;
    m.jumpgravity = fixed_t(9);
    m.locked = true;
    m.Reset(); // what the end of a level does (1x g_game.c:1540)
    EXPECT_EQ(0, m.extramovefactor);
    EXPECT_FALSE(m.jump_set);
    EXPECT_FALSE(m.locked);
}

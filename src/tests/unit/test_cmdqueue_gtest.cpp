// A netgame server applies one input per player per tic, but inputs arrive unevenly: none for a
// while, then several at once.  A quick tap must not vanish in such a clump.
#include <gtest/gtest.h>

#include <vector>

#include "cmdqueue.h"

static ticcmd_t Cmd(int buttons, int forward = 0)
{
    ticcmd_t c;
    c.buttons = short(buttons);
    c.forward = char(forward);
    return c;
}

/// what the server gets on each of the following tics
static std::vector<ticcmd_t> Drain(CmdQueue &q)
{
    std::vector<ticcmd_t> out;
    ticcmd_t c;
    while (q.Take(c))
        out.push_back(c);
    return out;
}

TEST(CmdQueue, NothingArrivedNothingToTake)
{
    CmdQueue q;
    ticcmd_t c = Cmd(ticcmd_t::BT_USE);
    EXPECT_FALSE(q.Take(c));
    EXPECT_EQ(ticcmd_t::BT_USE, c.buttons) << "the last input stays in force";
}

TEST(CmdQueue, ClumpOfMovementOnlyUsesTheNewest)
{
    CmdQueue q;
    q.Add(Cmd(0, 10));
    q.Add(Cmd(0, 20));
    q.Add(Cmd(0, 30));
    std::vector<ticcmd_t> got = Drain(q);
    ASSERT_EQ(1u, got.size()) << "no added lag when no button changed";
    EXPECT_EQ(30, got[0].forward);
}

TEST(CmdQueue, ATapInAClumpSurvives)
{
    CmdQueue q;
    q.Add(Cmd(0));
    q.Add(Cmd(ticcmd_t::BT_USE));
    q.Add(Cmd(0));
    std::vector<ticcmd_t> got = Drain(q);
    ASSERT_EQ(3u, got.size());
    EXPECT_EQ(0, got[0].buttons);
    EXPECT_EQ(ticcmd_t::BT_USE, got[1].buttons);
    EXPECT_EQ(0, got[2].buttons);
}

TEST(CmdQueue, AHeldButtonIsNotStretched)
{
    CmdQueue q;
    for (int i = 0; i < 6; i++)
        q.Add(Cmd(ticcmd_t::BT_ATTACK, i));
    std::vector<ticcmd_t> got = Drain(q);
    ASSERT_EQ(1u, got.size());
    EXPECT_EQ(5, got[0].forward);
}

TEST(CmdQueue, ItemUseAndWeaponChangeSurvive)
{
    CmdQueue q;
    ticcmd_t item;
    item.item = 3;
    q.Add(item);
    q.Add(Cmd(2 << ticcmd_t::WEAPONSHIFT));
    q.Add(Cmd(0));
    std::vector<ticcmd_t> got = Drain(q);
    ASSERT_EQ(3u, got.size());
    EXPECT_EQ(3, got[0].item);
    EXPECT_EQ(2 << ticcmd_t::WEAPONSHIFT, got[1].buttons);
}

TEST(CmdQueue, LagStaysBoundedAndKeepsThePresses)
{
    CmdQueue q;
    for (int i = 0; i < 20; i++) // ten taps of fire in one clump
        q.Add(Cmd(i % 2 ? 0 : ticcmd_t::BT_ATTACK));
    std::vector<ticcmd_t> got = Drain(q);
    EXPECT_LE(got.size(), size_t(CmdQueue::MAX_WAITING));
    int fired = 0;
    for (const ticcmd_t &c : got)
        fired |= c.buttons & ticcmd_t::BT_ATTACK;
    EXPECT_TRUE(fired);
}

TEST(CmdQueue, Clear)
{
    CmdQueue q;
    q.Add(Cmd(ticcmd_t::BT_USE));
    q.Clear();
    EXPECT_TRUE(Drain(q).empty());
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

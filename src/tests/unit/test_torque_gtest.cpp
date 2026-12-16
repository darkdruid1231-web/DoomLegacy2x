// Characterises 1x's MBF torque (p_map.c PIT_ApplyTorque 2468-2550).  The expected values were
// produced by running 1x's own formula, compiled against 1x's m_fixed.c and tables.c, on the
// inputs below.
#include <gtest/gtest.h>

#include "tables.h"
#include "torque.h"

extern angle_t tantoangle[SLOPERANGE + 1];

namespace
{
struct Case
{
    torque::Input in;
    torque::Result want;
};

const Case cases[] = {
    {{0, 6291456, 90177536, -220200960, 90439680, -214958080, 524288, -3670016, 524288, 0}, {true, 24576, 0, 0}},
    {{0, 6291456, 90177536, -220200960, 90439680, -214958080, 524288, -3670016, 524288, 5}, {true, 768, 0, 5}},
    {{0, 6291456, 90177536, -220200960, 90439680, -214958080, 524288, -3670016, 524288, 22}, {true, 0, 0, 22}},
    {{0, 6291456, 90177536, -220200960, 90046464, -214958080, 524288, -3670016, 524288, 0}, {false, 0, 0, 0}},
    {{0, -6291456, 88080384, -213909504, 87818240, -216268800, 524288, -1048576, 524288, 0}, {true, -24576, 0, 0}},
    {{4194304, 4194304, 6553600, 6553600, 9175040, 9830400, 1572864, 1572864, 0, 0}, {true, -28928, 28928, 0}},
    {{4194304, 4194304, 6553600, 6553600, 9830400, 8519680, 1572864, 0, 1572864, 3}, {true, 7232, -7232, 3}},
    {{-3145728, 5242880, 0, 0, -655360, 3932160, 1048576, 0, 1048576, 10}, {true, 80, 48, 10}},
    {{0, 8388608, 0, 0, 13107200, 3276800, 4194304, 0, 4194304, 0}, {true, 6400, 0, 8}},
};

int SineOfTan(int index)
{
    return finesine[(tantoangle[index] + torque::ANG90) >> ANGLETOFINESHIFT].value();
}
} // namespace

TEST(Torque, MatchesOneX)
{
    int n = 0;
    for (const Case &c : cases)
    {
        torque::Result r = torque::Apply(c.in, SineOfTan);
        EXPECT_EQ(c.want.applies, r.applies) << "case " << n;
        EXPECT_EQ(c.want.dmomx, r.dmomx) << "case " << n;
        EXPECT_EQ(c.want.dmomy, r.dmomy) << "case " << n;
        EXPECT_EQ(c.want.tipcount, r.tipcount) << "case " << n;
        n++;
    }
}

// A fully tipped object (tipcount at the maximum) gets no more momentum from the same ledge.
TEST(Torque, GearReducesMomentum)
{
    torque::Input in = cases[0].in;
    int last = 1 << 30;
    for (int tip = 0; tip <= torque::MAX_TIPCOUNT; tip += 4)
    {
        in.tipcount = tip;
        torque::Result r = torque::Apply(in, SineOfTan);
        EXPECT_LE(abs(r.dmomx), last);
        last = abs(r.dmomx);
    }
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

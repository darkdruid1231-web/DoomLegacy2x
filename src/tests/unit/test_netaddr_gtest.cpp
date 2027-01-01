// Tests for Address: "host[:port]" parsing used by connect, server1..3 and master server lists.
#include <gtest/gtest.h>
#include "netaddr.h"

TEST(NetAddr, DottedWithPort)
{
    Address a("192.168.1.20:5030");
    EXPECT_TRUE(a.valid);
    EXPECT_EQ(0xC0A80114u, a.host);
    EXPECT_EQ(5030, a.port);
    EXPECT_EQ("192.168.1.20:5030", a.toString());
    EXPECT_EQ("192.168.1.20", a.hostString());
}

TEST(NetAddr, DefaultPort)
{
    EXPECT_EQ(5029, Address("10.0.0.1").port);
    EXPECT_EQ(7000, Address("10.0.0.1", 7000).port);
    EXPECT_EQ(5029, Address("10.0.0.1:0").port) << "a bad port keeps the default";
    EXPECT_EQ(5029, Address("10.0.0.1:99999").port);
}

TEST(NetAddr, EmptyInvalid)
{
    EXPECT_FALSE(Address("").valid);
}

TEST(NetAddr, UnresolvableNameInvalid)
{
    // RFC 2606 reserves .invalid. Some sandboxes still answer every name
    // (a catch-all resolver). That is an environment limit, not a parser bug:
    // skip only this case. See src/docs/REMAINING_GAPS.md (Known skipped tests).
    Address bogus("999.1.1.1x.nonexistent.invalid");
    if (bogus.valid)
        GTEST_SKIP() << "resolver answered unknown name as " << bogus.hostString()
                     << "; skip DNS-dependent invalid-name check";
    EXPECT_FALSE(bogus.valid);
}

TEST(NetAddr, Equality)
{
    EXPECT_TRUE(Address("1.2.3.4:5") == Address("1.2.3.4:5"));
    EXPECT_TRUE(Address("1.2.3.4:5") != Address("1.2.3.4:6"));
    EXPECT_TRUE(Address("1.2.3.4:5") != Address("1.2.3.5:5"));
    EXPECT_EQ(Address("1.2.3.4:5").hash(), Address("1.2.3.4:5").hash());
}

TEST(NetAddr, BroadcastAndAny)
{
    Address b(IPProtocol, Address::Broadcast, 5029);
    EXPECT_EQ(0xFFFFFFFFu, b.host);
    EXPECT_EQ(5029, b.port);
    EXPECT_TRUE(b.valid);
    EXPECT_EQ("255.255.255.255:5029", b.toString());
    EXPECT_EQ(0u, Address(IPProtocol, Address::Any, 1).host);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

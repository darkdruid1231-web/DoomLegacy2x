// Variable-length packet text. A short buffer used to decode as a shorter string of zeros,
// so the next field was read from nothing. readString fails instead.
#include <gtest/gtest.h>

#include <cstring>
#include <string>

#include "lnet.h"

namespace
{
size_t Written(const lnet::BitStream &s)
{
    return (s.getBitPosition() + 7) / 8;
}
} // namespace

TEST(RpcString, RoundTripAndEmpty)
{
    uint8_t buf[64];
    lnet::BitStream w(buf, sizeof(buf));
    w.writeString("hello");
    w.writeString("");
    w.write(uint8_t(9));
    lnet::BitStream r(buf, Written(w));
    char a[16], b[16];
    EXPECT_TRUE(r.readString(a, sizeof(a)));
    EXPECT_STREQ("hello", a);
    EXPECT_TRUE(r.readString(b, sizeof(b)));
    EXPECT_STREQ("", b);
    EXPECT_EQ(9, r.readUInt8());
}

TEST(RpcString, CutOffBeforeTheNulFails)
{
    uint8_t buf[8] = {'h', 'e', 'l'}; // no NUL
    lnet::BitStream r(buf, 3);
    char out[16];
    std::memset(out, 0x5a, sizeof(out));
    EXPECT_FALSE(r.readString(out, sizeof(out)));
    EXPECT_EQ('\0', out[3]);
    // nothing follows, and a second read does not invent an empty string
    EXPECT_FALSE(r.readString(out, sizeof(out)));
}

TEST(RpcString, TextThatDoesNotFitFails)
{
    uint8_t buf[16];
    lnet::BitStream w(buf, sizeof(buf));
    w.writeString("abcdef"); // 6 chars + NUL, does not fit in 4 bytes of destination
    lnet::BitStream r(buf, Written(w));
    char out[4];
    EXPECT_FALSE(r.readString(out, sizeof(out)));
    EXPECT_EQ('\0', out[3]);
}

TEST(RpcString, ExactFitIncludingTheNulSucceeds)
{
    uint8_t buf[16];
    lnet::BitStream w(buf, sizeof(buf));
    w.writeString("abc"); // 3 chars + NUL into a 4-byte buffer
    w.write(uint8_t(7));
    lnet::BitStream r(buf, Written(w));
    char out[4];
    EXPECT_TRUE(r.readString(out, sizeof(out)));
    EXPECT_STREQ("abc", out);
    EXPECT_EQ(7, r.readUInt8());
}

TEST(RpcString, NullDestinationAndEmptyBufferFail)
{
    uint8_t buf[4] = {0};
    lnet::BitStream r(buf, sizeof(buf));
    EXPECT_FALSE(r.readString(nullptr, 8));
    char out[4];
    EXPECT_FALSE(r.readString(out, 0));
}

TEST(RpcString, OnlyAnEmptyStringFitsInOneByte)
{
    uint8_t ok[1] = {0};
    uint8_t bad[1] = {'A'};
    lnet::BitStream a(ok, 1), b(bad, 1);
    char out[1];
    EXPECT_TRUE(a.readString(out, 1));
    EXPECT_EQ('\0', out[0]);
    EXPECT_FALSE(b.readString(out, 1));
}

TEST(RpcString, DefaultCapIs256)
{
    std::string big(255, 'Q');
    uint8_t buf[300];
    lnet::BitStream w(buf, sizeof(buf));
    w.writeString(big.c_str());
    lnet::BitStream r(buf, Written(w));
    char out[256];
    EXPECT_TRUE(r.readString(out)); // 255 chars + NUL is the default cap
    EXPECT_EQ(big, out);

    std::string bigger(256, 'Q');
    lnet::BitStream w2(buf, sizeof(buf));
    w2.writeString(bigger.c_str());
    lnet::BitStream r2(buf, Written(w2));
    EXPECT_FALSE(r2.readString(out));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

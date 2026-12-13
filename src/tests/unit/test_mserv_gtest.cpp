// Tests for mserv: 1x master server wire format (mserv.c / mserv.h).
#include <gtest/gtest.h>
#include <string.h>
#include "mserv.h"

using namespace mserv;

TEST(MservMsg, HeaderIsTwelveBytesTypeAndLengthBigEndian)
{ // mserv.c:166-175 MS_Write: htonl(type), htonl(length), id unconverted
    auto b = EncodeMsg(0, ADD_SERVER, std::vector<uint8_t>(80, 7), 80);
    ASSERT_EQ(12u + 80u, b.size());
    EXPECT_EQ(0, b[6]);
    EXPECT_EQ(101, b[7]);
    EXPECT_EQ(0, b[10]);
    EXPECT_EQ(80, b[11]);
}

TEST(MservMsg, NegativeLengthMeansStrlen)
{ // mserv.c:166 "if (length < 0) length = strlen(buffer)"
    auto b = EncodeMsg(5, GET_SERVER, "abc");
    ASSERT_EQ(15u, b.size());
    EXPECT_EQ(3, b[11]);
    EXPECT_EQ('a', b[12]);
}

TEST(MservMsg, RoundTripThroughReader)
{
    auto b = EncodeMsg(9, GET_SHORT_SERVER, std::vector<uint8_t>(), 0);
    Reader r;
    r.Feed(b.data(), b.size());
    Msg m;
    ASSERT_TRUE(r.Next(m));
    EXPECT_EQ(9, m.id);
    EXPECT_EQ(205, m.type);
    EXPECT_EQ(0, m.length);
    EXPECT_FALSE(r.Next(m));
}

TEST(MservMsg, ReaderWaitsForWholeMessageAcrossChunks)
{
    auto b = EncodeMsg(1, 200, "hello world");
    Reader r;
    Msg m;
    for (size_t i = 0; i + 1 < b.size(); i++)
    {
        r.Feed(&b[i], 1);
        EXPECT_FALSE(r.Next(m)) << i;
    }
    r.Feed(&b[b.size() - 1], 1);
    ASSERT_TRUE(r.Next(m));
    EXPECT_EQ("hello world", std::string(m.data.begin(), m.data.end()));
}

TEST(MservMsg, BodyIsClampedTo1024)
{ // mserv.c:187 anti-attacker clamp
    EXPECT_EQ(1024, BodyBytes(5000));
    EXPECT_EQ(1024, BodyBytes(1024));
    EXPECT_EQ(10, BodyBytes(10));
    EXPECT_EQ(0, BodyBytes(0));
    EXPECT_EQ(0, BodyBytes(-5));
}

TEST(MservMsg, ShortHeaderIsRejected)
{
    uint8_t b[11] = {0};
    Msg m;
    EXPECT_FALSE(DecodeHeader(b, sizeof(b), m));
}

TEST(MservServer, EntryIs80Bytes)
{
    ServerEntry s = MakeRegistration("srv", 5029, 148, 18);
    EXPECT_EQ(size_t(SERVER_ENTRY_SIZE), EncodeServerEntry(s).size());
}

TEST(MservServer, EntryRoundTrip)
{
    ServerEntry s = MakeRegistration("My server", 5029, 148, 18);
    auto b = EncodeServerEntry(s);
    ServerEntry t;
    ASSERT_TRUE(DecodeServerEntry(b.data(), b.size(), t));
    EXPECT_EQ("My server", t.name);
    EXPECT_EQ("5029", t.port);
    EXPECT_EQ("1.48.18", t.version);
    EXPECT_EQ("", t.header);
    EXPECT_EQ("", t.ip);
}

TEST(MservServer, NameCutTo31)
{ // mserv.c: name truncated to 31 chars
    ServerEntry s = MakeRegistration(std::string(100, 'n'), 1, 148, 18);
    EXPECT_EQ(31u, s.name.size());
    auto b = EncodeServerEntry(s);
    EXPECT_EQ(0, b[40 + 31]);
}

TEST(MservServer, VersionString)
{ // "%1d.%2d.%2d" cut at 7 chars
    EXPECT_EQ("1.48.18", VersionString(148, 18));
    EXPECT_EQ("1. 9. 3", VersionString(109, 3));
}

TEST(MservServer, ShortEntryRejected)
{
    uint8_t b[79] = {0};
    ServerEntry s;
    EXPECT_FALSE(DecodeServerEntry(b, sizeof(b), s));
}

TEST(MservAddr, HostPort)
{ // MS_Get_MasterServerIP: "host:port", default port 28910
    std::string h, p;
    SplitHostPort("example.org:1234", h, p);
    EXPECT_EQ("example.org", h);
    EXPECT_EQ("1234", p);
    SplitHostPort("example.org", h, p);
    EXPECT_EQ("example.org", h);
    EXPECT_EQ("28910", p);
    SplitHostPort("example.org:", h, p);
    EXPECT_EQ("28910", p);
}

static Msg EntryMsg(const std::string &name)
{
    ServerEntry s = MakeRegistration(name, 5029, 148, 18);
    s.header = "\x01";
    Msg m;
    m.data = EncodeServerEntry(s);
    m.length = m.data.size();
    return m;
}

TEST(MservList, StopsAtZeroLengthMessage)
{
    std::vector<Msg> v = {EntryMsg("a"), EntryMsg("b"), Msg(), EntryMsg("c")};
    auto l = ParseShortList(v);
    ASSERT_EQ(2u, l.size());
    EXPECT_EQ("b", l[1].name);
}

TEST(MservList, CappedAtTen)
{
    std::vector<Msg> v;
    for (int i = 0; i < 15; i++)
        v.push_back(EntryMsg("s"));
    EXPECT_EQ(10u, ParseShortList(v).size());
}

TEST(MservList, MalformedEntryEndsList)
{
    Msg bad;
    bad.length = 20;
    bad.data.assign(20, 1);
    std::vector<Msg> v = {EntryMsg("a"), bad, EntryMsg("c")};
    EXPECT_EQ(1u, ParseShortList(v).size());
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

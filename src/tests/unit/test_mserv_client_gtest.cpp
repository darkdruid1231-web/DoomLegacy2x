// Loopback tests for the master server client against a fake master server (1x mserv.c).
#include <gtest/gtest.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <atomic>
#include <thread>
#include "n_mserv.h"

using namespace mserv;

namespace
{
// A fake master: TCP listener on port P, UDP receiver on P+1.
struct FakeMaster
{
    int lsock = -1, usock = -1;
    int port = 0;
    std::thread th;
    std::atomic<bool> stop{false};
    std::vector<Msg> received;
    std::vector<ServerEntry> list;
    std::atomic<int> udp_count{0};
    std::atomic<int> tcp_count{0}; ///< how many are in received
    std::vector<std::string> text_lines;

    FakeMaster()
    {
        for (int p = 20000 + (getpid() % 2000) * 10; p < 60000; p += 2)
        {
            lsock = socket(AF_INET, SOCK_STREAM, 0);
            usock = socket(AF_INET, SOCK_DGRAM, 0);
            int one = 1;
            setsockopt(lsock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
            sockaddr_in a = {};
            a.sin_family = AF_INET;
            a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            a.sin_port = htons(p);
            sockaddr_in b = a;
            b.sin_port = htons(p + 1);
            if (bind(lsock, (sockaddr *)&a, sizeof(a)) == 0 && bind(usock, (sockaddr *)&b, sizeof(b)) == 0)
            {
                port = p;
                break;
            }
            close(lsock);
            close(usock);
        }
        listen(lsock, 4);
        struct timeval tv = {0, 50000};
        setsockopt(usock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        th = std::thread([this] { Run(); });
    }
    ~FakeMaster()
    {
        stop = true;
        th.join();
        close(lsock);
        close(usock);
    }
    void Run()
    {
        while (!stop)
        {
            uint8_t d[16];
            if (recv(usock, d, sizeof(d), 0) == 4)
                udp_count++;
            // poll tcp
            fd_set r;
            FD_ZERO(&r);
            FD_SET(lsock, &r);
            timeval tv = {0, 1000};
            if (select(lsock + 1, &r, nullptr, nullptr, &tv) > 0)
                Serve(accept(lsock, nullptr, nullptr));
        }
    }
    void Serve(int c)
    {
        timeval tv = {2, 0};
        setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        Reader rd;
        Msg m;
        uint8_t tmp[512];
        while (!rd.Next(m))
        {
            int n = recv(c, tmp, sizeof(tmp), 0);
            if (n <= 0)
            {
                close(c);
                return;
            }
            rd.Feed(tmp, n);
        }
        received.push_back(m);
        tcp_count++;
        auto send_msg = [&](const std::vector<uint8_t> &b) { send(c, b.data(), b.size(), MSG_NOSIGNAL); };
        if (m.type == GET_SHORT_SERVER)
        {
            for (auto &e : list)
                send_msg(EncodeMsg(0, GET_SHORT_SERVER, EncodeServerEntry(e), SERVER_ENTRY_SIZE));
            send_msg(EncodeMsg(0, GET_SHORT_SERVER, std::vector<uint8_t>(), 0));
        }
        else if (m.type == GET_SERVER)
        {
            for (auto &l : text_lines)
                send_msg(EncodeMsg(0, GET_SERVER, l));
            send_msg(EncodeMsg(0, GET_SERVER, std::vector<uint8_t>(), 0));
        }
        close(c);
    }
};

/// A busy machine may take a while to get there.
void WaitFor(const std::atomic<int> &count, int n)
{
    for (int i = 0; i < 500 && count < n; i++)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
}

void Pump(MasterClient &c, int ms_total)
{
    for (unsigned t = 0; t < unsigned(ms_total); t += 2000)
        c.Tick(1 + t);
}
} // namespace

TEST(MasterClient, RegistersAndSendsKeepalives)
{
    FakeMaster fm;
    MasterClient c;
    std::vector<std::string> logs;
    c.log = [&](const std::string &s) { logs.push_back(s); };
    c.SetMaster("127.0.0.1:" + std::to_string(fm.port));
    ASSERT_TRUE(c.Register("Test server", 5029, 148, 18));
    EXPECT_EQ(MSCS_WAITING, c.State());

    unsigned t = 1;
    for (int i = 0; i < 20 && c.State() == MSCS_WAITING; i++, t += 2000)
    {
        c.Tick(t);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    ASSERT_EQ(MSCS_REGISTERED, c.State());
    ASSERT_FALSE(logs.empty());
    EXPECT_NE(std::string::npos, logs[0].find("registered"));

    WaitFor(fm.tcp_count, 1);
    ASSERT_EQ(1u, fm.received.size());
    EXPECT_EQ(ADD_SERVER, fm.received[0].type);
    ServerEntry e;
    ASSERT_TRUE(DecodeServerEntry(fm.received[0].data.data(), fm.received[0].data.size(), e));
    EXPECT_EQ("Test server", e.name);
    EXPECT_EQ("5029", e.port);
    EXPECT_EQ("1.48.18", e.version);

    // keepalive: one datagram per 2 s tick, none when called too early
    c.Tick(t);
    c.Tick(t + 500);
    c.Tick(t + 2000);
    WaitFor(fm.udp_count, 2);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    EXPECT_EQ(2, fm.udp_count.load());
}

TEST(MasterClient, UnregisterSendsRemove)
{
    FakeMaster fm;
    MasterClient c;
    c.SetMaster("127.0.0.1:" + std::to_string(fm.port));
    ASSERT_TRUE(c.Register("Gone soon", 5029, 148, 18));
    unsigned t = 1;
    for (int i = 0; i < 20 && c.State() == MSCS_WAITING; i++, t += 2000)
    {
        c.Tick(t);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    ASSERT_EQ(MSCS_REGISTERED, c.State());
    c.Unregister();
    EXPECT_EQ(MSCS_NONE, c.State());
    WaitFor(fm.tcp_count, 2);
    ASSERT_EQ(2u, fm.received.size());
    EXPECT_EQ(REMOVE_SERVER, fm.received[1].type);
}

TEST(MasterClient, UnregisterBeforeRegisteredSendsNothing)
{ // mserv.c: if not registered, only close the socket
    FakeMaster fm;
    MasterClient c;
    c.SetMaster("127.0.0.1:" + std::to_string(fm.port));
    ASSERT_TRUE(c.Register("x", 5029, 148, 18));
    c.Unregister();
    EXPECT_EQ(MSCS_NONE, c.State());
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    EXPECT_TRUE(fm.received.empty());
}

TEST(MasterClient, ConnectFailureEndsInFailed)
{
    int port;
    {
        FakeMaster fm; // grab a port, then free it
        port = fm.port;
    }
    MasterClient c;
    c.SetMaster("127.0.0.1:" + std::to_string(port));
    c.Register("x", 5029, 148, 18);
    unsigned t = 1;
    for (int i = 0; i < 5; i++, t += 2000)
    {
        c.Tick(t);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    EXPECT_EQ(MSCS_FAILED, c.State());
}

TEST(MasterClient, ShortListIsRead)
{
    FakeMaster fm;
    for (int i = 0; i < 3; i++)
    {
        ServerEntry e = MakeRegistration("srv" + std::to_string(i), 5029, 148, 18);
        e.header = "\x01";
        e.ip = "10.0.0." + std::to_string(i);
        fm.list.push_back(e);
    }
    MasterClient c;
    c.SetMaster("127.0.0.1:" + std::to_string(fm.port));
    std::vector<ServerEntry> out;
    EXPECT_EQ(MS_NO_ERROR, c.GetShortList(out));
    ASSERT_EQ(3u, out.size());
    EXPECT_EQ("srv2", out[2].name);
    EXPECT_EQ("10.0.0.1", out[1].ip);
}

TEST(MasterClient, ShortListCapsAtTen)
{
    FakeMaster fm;
    for (int i = 0; i < 14; i++)
        fm.list.push_back(MakeRegistration("s", 1, 148, 18));
    MasterClient c;
    c.SetMaster("127.0.0.1:" + std::to_string(fm.port));
    std::vector<ServerEntry> out;
    c.GetShortList(out);
    EXPECT_EQ(10u, out.size());
}

TEST(MasterClient, ListServersReturnsTextLines)
{
    FakeMaster fm;
    fm.text_lines = {"a 1.2.3.4 5029", "b 5.6.7.8 5029"};
    MasterClient c;
    c.SetMaster("127.0.0.1:" + std::to_string(fm.port));
    std::vector<std::string> lines;
    EXPECT_EQ(MS_NO_ERROR, c.ListServers(lines));
    ASSERT_EQ(2u, lines.size());
    EXPECT_EQ("b 5.6.7.8 5029", lines[1]);
}

TEST(MasterClient, ConnectErrorReported)
{
    int port;
    {
        FakeMaster fm;
        port = fm.port;
    }
    MasterClient c;
    c.SetMaster("127.0.0.1:" + std::to_string(port));
    std::vector<std::string> lines;
    EXPECT_EQ(MS_CONNECT_ERROR, c.ListServers(lines));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

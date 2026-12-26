// Can a player be reached?  (include/netprobe.h), over loopback.
#include <gtest/gtest.h>

#include "netprobe.h"

static const uint32_t LOOPBACK = 0x7F000001;

/// Listens on any port that is free.
static uint16_t ListenSomewhere(NetProbe &p)
{
    for (uint16_t port = 21000; port < 22000; port += 7)
        if (p.Listen(port))
            return port;
    return 0;
}

/// Runs both until the asker has a result, on a clock of its own.
static NetProbe::Result Settle(NetProbe &asker, NetProbe &other)
{
    for (unsigned now = 1000; now < 10000; now += 50)
    {
        other.Tick(now);
        for (const NetProbe::Result &r : asker.Tick(now))
            return r;
        enet_uint32 wait = ENET_SOCKET_WAIT_RECEIVE;
        enet_socket_wait(ENET_SOCKET_NULL, &wait, 0);
        enet_time_get();
    }
    return {-1, false};
}

TEST(NetProbe, OneWhoListensIsReached)
{
    NetProbe asker, other;
    const uint16_t port = ListenSomewhere(other);
    ASSERT_NE(0, port);
    asker.Ask(3, LOOPBACK, port);
    const NetProbe::Result r = Settle(asker, other);
    EXPECT_EQ(3, r.number);
    EXPECT_TRUE(r.reached);
}

TEST(NetProbe, OneWhoDoesNotAnswerIsNot)
{
    NetProbe asker, other;
    const uint16_t port = ListenSomewhere(other);
    ASSERT_NE(0, port);
    other.deaf = true;
    asker.Ask(4, LOOPBACK, port);
    const NetProbe::Result r = Settle(asker, other);
    EXPECT_EQ(4, r.number);
    EXPECT_FALSE(r.reached);
}

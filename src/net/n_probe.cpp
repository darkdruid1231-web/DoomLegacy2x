/// \file
/// \brief Can a player be reached? (netprobe.h).  ENet's sockets, so that it runs where ENet does.

#include <cstring>

#include "netprobe.h"

// "DLP?" or "DLP!" and a number that the answer repeats
static const size_t DATAGRAM = 8;

static ENetSocket Open(uint16_t port)
{
    ENetSocket s = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
    if (s == ENET_SOCKET_NULL)
        return s;
    ENetAddress a;
    a.host = ENET_HOST_ANY;
    a.port = port;
    if (enet_socket_bind(s, &a) < 0 || enet_socket_set_option(s, ENET_SOCKOPT_NONBLOCK, 1) < 0)
    {
        enet_socket_destroy(s);
        return ENET_SOCKET_NULL;
    }
    return s;
}

/// One datagram of ours, if there is one.
static bool Read(ENetSocket s, ENetAddress &from, uint8_t (&data)[DATAGRAM], char kind)
{
    for (int i = 0; i < 16; i++)
    {
        uint8_t in[DATAGRAM + 1];
        ENetBuffer b;
        b.data = in;
        b.dataLength = sizeof(in);
        const int n = enet_socket_receive(s, &from, &b, 1);
        if (n == 0)
            return false;
        if (n != int(DATAGRAM) || memcmp(in, "DLP", 3) || in[3] != uint8_t(kind))
            continue; // not ours, or an error from an earlier send (Windows)
        memcpy(data, in, DATAGRAM);
        return true;
    }
    return false;
}

static void Send(ENetSocket s, const ENetAddress &to, uint8_t *data)
{
    ENetBuffer b;
    b.data = data;
    b.dataLength = DATAGRAM;
    enet_socket_send(s, &to, &b, 1);
}

bool NetProbe::Listen(uint16_t port)
{
    if (listener == ENET_SOCKET_NULL && !enet_initialize())
        listener = Open(port);
    return listener != ENET_SOCKET_NULL;
}

void NetProbe::Close()
{
    if (listener != ENET_SOCKET_NULL)
        enet_socket_destroy(listener);
    if (asker != ENET_SOCKET_NULL)
        enet_socket_destroy(asker);
    listener = asker = ENET_SOCKET_NULL;
    pending.clear();
}

void NetProbe::Ask(int number, uint32_t host, uint16_t port)
{
    if (asker == ENET_SOCKET_NULL && !enet_initialize())
        asker = Open(0);
    if (asker == ENET_SOCKET_NULL)
        return;
    Pending p;
    p.number = number;
    p.to.host = ENET_HOST_TO_NET_32(host);
    p.to.port = port;
    p.nonce = ++next_nonce;
    p.sent = p.tries = 0;
    pending.push_back(p);
}

std::vector<NetProbe::Result> NetProbe::Tick(unsigned now)
{
    std::vector<Result> done;
    ENetAddress from;
    uint8_t data[DATAGRAM];

    while (listener != ENET_SOCKET_NULL && Read(listener, from, data, '?'))
        if (!deaf)
        {
            data[3] = '!';
            Send(listener, from, data);
        }

    while (asker != ENET_SOCKET_NULL && Read(asker, from, data, '!'))
        for (size_t i = 0; i < pending.size(); i++)
            if (!memcmp(data + 4, &pending[i].nonce, 4))
            {
                done.push_back({pending[i].number, true});
                pending.erase(pending.begin() + i);
                break;
            }

    for (size_t i = 0; i < pending.size();)
    {
        Pending &p = pending[i];
        if (p.tries && now - p.sent < RETRY_MS)
        {
            i++;
            continue;
        }
        if (p.tries == TRIES)
        {
            done.push_back({p.number, false});
            pending.erase(pending.begin() + i);
            continue;
        }
        uint8_t ask[DATAGRAM] = {'D', 'L', 'P', '?'};
        memcpy(ask + 4, &p.nonce, 4);
        Send(asker, p.to, ask);
        p.sent = now;
        p.tries++;
        i++;
    }
    return done;
}

//-----------------------------------------------------------------------------
//
// Copyright (C) 2026 by Doom Legacy Team.
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief Master server client, after Doom Legacy 1.48.18 mserv.c.

#include "n_mserv.h"

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef int socklen_t_;
#define CLOSESOCK closesocket
static bool SockInit()
{
    static bool done = false;
    if (!done)
    {
        WSADATA d;
        done = WSAStartup(MAKEWORD(2, 2), &d) == 0;
    }
    return done;
}
static bool WouldBlock() { int e = WSAGetLastError(); return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS; }
static void SetNonBlocking(int s) { u_long m = 1; ioctlsocket(s, FIONBIO, &m); }
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#define CLOSESOCK close
static bool SockInit() { return true; }
static bool WouldBlock() { return errno == EINPROGRESS || errno == EWOULDBLOCK || errno == EINTR; }
static void SetNonBlocking(int s) { fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK); }
#endif

/// mserv.c:~330: retry limit while the connect is pending, 2 s apart (about a minute).
static const int MAX_RETRIES = 30;
static const unsigned PING_INTERVAL_MS = 2000;
/// How long the blocking operations wait for the master server (1x blocks indefinitely).
static const int BLOCKING_TIMEOUT_S = 5;

MasterClient::MasterClient() { SetMaster(std::string("localhost:") + mserv::DEFAULT_PORT); }

MasterClient::~MasterClient()
{
    CloseTcp();
    CloseUdp();
}

void MasterClient::SetMaster(const std::string &hostport)
{
    mserv::SplitHostPort(hostport, host, port);
}

void MasterClient::CloseTcp()
{
    if (tcp >= 0)
        CLOSESOCK(tcp);
    tcp = -1;
}

void MasterClient::CloseUdp()
{
    if (udp >= 0)
        CLOSESOCK(udp);
    udp = -1;
}

void MasterClient::Fail(const char *why)
{
    Say(std::string("Master server: ") + why + "\n");
    CloseTcp();
    CloseUdp();
    state = MSCS_FAILED;
}

bool MasterClient::Resolve()
{
    if (!SockInit())
        return false;
    struct addrinfo hints, *res = nullptr;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host.c_str(), port.c_str(), &hints, &res) != 0 || !res)
        return false;
    addr_storage.assign((uint8_t *)res->ai_addr, (uint8_t *)res->ai_addr + res->ai_addrlen);
    addr_len = res->ai_addrlen;
    // The ping goes to port + 1 (mserv.c MS_RegisterServer).
    udp_addr = addr_storage;
    udp_addr_len = addr_len;
    sockaddr_in *u = reinterpret_cast<sockaddr_in *>(udp_addr.data());
    u->sin_port = htons(uint16_t(ntohs(u->sin_port) + 1));
    freeaddrinfo(res);
    return true;
}

int MasterClient::Connect(bool nonblocking)
{
    if (!Resolve())
        return mserv::MS_GETHOSTBYNAME_ERROR;
    CloseTcp();
    tcp = int(socket(AF_INET, SOCK_STREAM, 0));
    if (tcp < 0)
        return mserv::MS_SOCKET_ERROR;
    if (nonblocking)
        SetNonBlocking(tcp);
    else
    {
        struct timeval tv = {BLOCKING_TIMEOUT_S, 0};
        setsockopt(tcp, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof(tv));
        setsockopt(tcp, SOL_SOCKET, SO_SNDTIMEO, (const char *)&tv, sizeof(tv));
    }
    if (connect(tcp, reinterpret_cast<sockaddr *>(addr_storage.data()), addr_len) < 0 &&
        !(nonblocking && WouldBlock()))
    {
        CloseTcp();
        return mserv::MS_CONNECT_ERROR;
    }
    return mserv::MS_NO_ERROR;
}

static bool SendAll(int s, const std::vector<uint8_t> &b)
{
    size_t off = 0;
    while (off < b.size())
    {
#ifdef MSG_NOSIGNAL
        const int send_flags = MSG_NOSIGNAL; // a master that closed the link must not kill the game with SIGPIPE
#else
        const int send_flags = 0;
#endif
        int n = int(send(s, (const char *)&b[off], int(b.size() - off), send_flags));
        if (n <= 0)
            return false;
        off += n;
    }
    return true;
}

/// Read until one whole message is available.
static bool ReadMsg(int s, mserv::Reader &r, mserv::Msg &m)
{
    uint8_t tmp[1500];
    while (!r.Next(m))
    {
        int n = int(recv(s, (char *)tmp, sizeof(tmp), 0));
        if (n <= 0)
            return false;
        r.Feed(tmp, n);
    }
    return true;
}

bool MasterClient::Register(const std::string &name, int gport, int version, int revision)
{
    reg_name = name;
    game_port = gport;
    reg_version = version;
    reg_revision = revision;
    retries = 0;
    next_tick = 0;

    int e = Connect(true);
    if (e != mserv::MS_NO_ERROR)
    {
        Fail(e == mserv::MS_GETHOSTBYNAME_ERROR ? "cannot find the master server host"
                                                  : "cannot connect to the master server");
        return false;
    }
    CloseUdp();
    udp = int(socket(AF_INET, SOCK_DGRAM, 0));
    state = MSCS_WAITING;
    return true;
}

void MasterClient::Tick(unsigned now_ms)
{
    if (state != MSCS_WAITING && state != MSCS_REGISTERED)
        return;
    if (int(now_ms - next_tick) < 0 && next_tick != 0)
        return;
    next_tick = now_ms + PING_INTERVAL_MS;
    if (next_tick == 0)
        next_tick = 1;

    if (state == MSCS_WAITING)
    {
        // RegisterInfo_on_MasterServer: is the connect complete?
        fd_set w;
        FD_ZERO(&w);
        FD_SET(tcp, &w);
        struct timeval tv = {0, 0};
        int r = select(tcp + 1, nullptr, &w, nullptr, &tv);
        if (r == 0)
        {
            if (++retries > MAX_RETRIES)
                Fail("timed out connecting to the master server");
            return;
        }
        int err = 0;
        socklen_t len = sizeof(err);
        if (r < 0 || getsockopt(tcp, SOL_SOCKET, SO_ERROR, (char *)&err, &len) < 0 || err)
        {
            Fail("cannot connect to the master server");
            return;
        }
        mserv::ServerEntry s = mserv::MakeRegistration(reg_name, game_port, reg_version, reg_revision);
        auto msg = mserv::EncodeMsg(0, mserv::ADD_SERVER, mserv::EncodeServerEntry(s),
                                    mserv::SERVER_ENTRY_SIZE);
        if (!SendAll(tcp, msg))
        {
            Fail("cannot write to the master server");
            return;
        }
        reg_port_str = s.port;
        reg_name = s.name; // what the master knows us as, used for the removal
        Say("This server has been registered on the master server.\n");
        CloseTcp();
        state = MSCS_REGISTERED;
    }
    else if (udp >= 0)
    {
        // Keepalive: a four byte datagram (mserv.c MS_SendPing_MasterServer).
        uint32_t t = htonl(ping_counter++);
        sendto(udp, (const char *)&t, 4, 0, reinterpret_cast<sockaddr *>(udp_addr.data()),
               udp_addr_len);
    }
}

void MasterClient::Unregister()
{
    if (state != MSCS_REGISTERED)
    {
        CloseTcp();
        CloseUdp();
        state = MSCS_NONE;
        return;
    }
    if (Connect(false) == mserv::MS_NO_ERROR)
    {
        mserv::ServerEntry s = mserv::MakeRegistration(reg_name, game_port, reg_version, reg_revision);
        SendAll(tcp, mserv::EncodeMsg(0, mserv::REMOVE_SERVER, mserv::EncodeServerEntry(s),
                                      mserv::SERVER_ENTRY_SIZE));
    }
    CloseTcp();
    CloseUdp();
    state = MSCS_NONE;
}

int MasterClient::GetShortList(std::vector<mserv::ServerEntry> &out)
{
    out.clear();
    int e = Connect(false);
    if (e != mserv::MS_NO_ERROR)
        return e;
    if (!SendAll(tcp, mserv::EncodeMsg(0, mserv::GET_SHORT_SERVER, std::vector<uint8_t>(), 0)))
    {
        CloseTcp();
        return mserv::MS_WRITE_ERROR;
    }
    mserv::Reader r;
    std::vector<mserv::Msg> msgs;
    int result = mserv::MS_NO_ERROR;
    for (;;)
    {
        mserv::Msg m;
        if (!ReadMsg(tcp, r, m))
        {
            result = mserv::MS_READ_ERROR;
            break;
        }
        msgs.push_back(m);
        if (m.length <= 0 || msgs.size() >= size_t(mserv::MAX_SHORT_SERVERS) + 1)
            break;
    }
    CloseTcp();
    out = mserv::ParseShortList(msgs);
    return result;
}

int MasterClient::ListServers(std::vector<std::string> &lines)
{
    lines.clear();
    int e = Connect(false);
    if (e != mserv::MS_NO_ERROR)
        return e;
    if (!SendAll(tcp, mserv::EncodeMsg(0, mserv::GET_SERVER, std::vector<uint8_t>(), 0)))
    {
        CloseTcp();
        return mserv::MS_WRITE_ERROR;
    }
    mserv::Reader r;
    int result = mserv::MS_NO_ERROR;
    for (;;)
    {
        mserv::Msg m;
        if (!ReadMsg(tcp, r, m))
        {
            result = mserv::MS_READ_ERROR;
            break;
        }
        if (m.length <= 0)
            break;
        lines.push_back(std::string(m.data.begin(), m.data.end()));
    }
    CloseTcp();
    return result;
}

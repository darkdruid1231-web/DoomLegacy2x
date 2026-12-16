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
/// \brief IPv4 network address ("host[:port]"), for server discovery and connecting.
/// 1x equivalent: I_NetMakeNode / Bind_Node_str (i_tcp.c): a name or dotted address with an
/// optional ":port"; the default game port applies when none is given.

#ifndef NETADDR_H
#define NETADDR_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#endif

enum TransportProtocol
{
    IPProtocol,
    IPXProtocol
};

class Address
{
  public:
    static constexpr uint16_t DEFAULT_PORT = 5029; ///< d_clisrv.c DEFAULT_PORT of the game

    uint32_t host = 0;  ///< IPv4 address, host byte order; 0 = unresolved/any
    uint16_t port = 0;
    bool valid = false; ///< set when the address was resolved

    Address() {}

    /// "host", "host:port", "a.b.c.d" or "a.b.c.d:port".  A name is resolved here.
    Address(const char *str, uint16_t defport = DEFAULT_PORT) { Set(str ? str : "", defport); }
    Address(const std::string &str, uint16_t defport = DEFAULT_PORT) { Set(str, defport); }

    /// Matches the existing call style Address(IPProtocol, Address::Any, port)
    Address(TransportProtocol, Address (*func)(), int32_t p)
    {
        *this = func();
        port = uint16_t(p);
    }

    Address(uint32_t h, uint16_t p) : host(h), port(p), valid(true) {}

    void Set(const std::string &str, uint16_t defport)
    {
        std::string h = str;
        port = defport;
        valid = false;
        host = 0;
        size_t c = h.rfind(':');
        if (c != std::string::npos)
        {
            int p = atoi(h.c_str() + c + 1);
            if (p > 0 && p < 65536)
                port = uint16_t(p);
            h = h.substr(0, c);
        }
        if (h.empty())
            return;
        // A dotted address is parsed without the resolver (AI_NUMERICHOST), a name is looked up.
        // inet_pton is not used: MinGW only declares it for _WIN32_WINNT >= 0x0600.
#ifdef _WIN32
        // Winsock must be started before getaddrinfo (a function-local static runs once).
        static const bool winsock_up = [] { WSADATA d; return WSAStartup(MAKEWORD(2, 2), &d) == 0; }();
        (void)winsock_up;
#endif
        struct addrinfo hints, *res = nullptr;
        memset(&hints, 0, sizeof(hints));
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_DGRAM;
        hints.ai_flags = AI_NUMERICHOST;
        if (getaddrinfo(h.c_str(), nullptr, &hints, &res) != 0)
        {
            res = nullptr;
            hints.ai_flags = 0;
            if (getaddrinfo(h.c_str(), nullptr, &hints, &res) != 0)
                res = nullptr;
        }
        if (res)
        {
            host = ntohl(reinterpret_cast<sockaddr_in *>(res->ai_addr)->sin_addr.s_addr);
            valid = true;
            freeaddrinfo(res);
        }
    }

    /// "a.b.c.d"
    std::string hostString() const
    {
        char b[32];
        snprintf(b, sizeof(b), "%u.%u.%u.%u", (host >> 24) & 255, (host >> 16) & 255,
                 (host >> 8) & 255, host & 255);
        return b;
    }

    /// "a.b.c.d:port"
    std::string toString() const { return hostString() + ":" + std::to_string(port); }

    bool isEqualAddress(const Address &o) const { return host == o.host && port == o.port; }
    bool operator==(const Address &o) const { return isEqualAddress(o); }
    bool operator!=(const Address &o) const { return !isEqualAddress(o); }
    uint32_t hash() const { return host * 2654435761u ^ (uint32_t(port) << 16 | port); }

    static Address Any() { return Address(uint32_t(0), uint16_t(0)); }
    static Address Broadcast() { return Address(uint32_t(0xFFFFFFFF), uint16_t(0)); }
};

#endif

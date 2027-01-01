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
/// \brief See mserv.h.

#include "mserv.h"

#include "safe/cstr.h"

namespace mserv
{

static void PutBE(uint8_t *p, int32_t v)
{
    uint32_t u = uint32_t(v);
    p[0] = u >> 24;
    p[1] = u >> 16;
    p[2] = u >> 8;
    p[3] = u;
}

static int32_t GetBE(const uint8_t *p)
{
    return int32_t((uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]);
}

std::vector<uint8_t> EncodeMsg(int32_t id, int32_t type, const std::vector<uint8_t> &payload,
                               int32_t length)
{
    if (length < 0)
    {
        // strlen: up to the first NUL
        length = 0;
        while (size_t(length) < payload.size() && payload[length])
            length++;
    }
    std::vector<uint8_t> out(HEADER_SIZE, 0);
    safe::copy(&out[0], out.size(), &id, sizeof(id), 4); // id is not converted (mserv.c:171)
    PutBE(&out[4], type);
    PutBE(&out[8], length);
    for (int i = 0; i < length; i++)
        out.push_back(size_t(i) < payload.size() ? payload[i] : 0);
    return out;
}

std::vector<uint8_t> EncodeMsg(int32_t id, int32_t type, const std::string &text)
{
    return EncodeMsg(id, type, std::vector<uint8_t>(text.begin(), text.end()), -1);
}

bool DecodeHeader(const uint8_t *p, size_t n, Msg &m)
{
    if (n < size_t(HEADER_SIZE))
        return false;
    safe::copy(&m.id, sizeof(m.id), p, n, 4);
    m.type = GetBE(p + 4);
    m.length = GetBE(p + 8);
    return true;
}

int BodyBytes(int32_t length)
{
    if (length <= 0)
        return 0;
    return length > BUFFER_SIZE ? BUFFER_SIZE : length;
}

void Reader::Feed(const uint8_t *p, size_t n)
{
    buf.insert(buf.end(), p, p + n);
}

bool Reader::Next(Msg &m)
{
    Msg t;
    if (!DecodeHeader(buf.data(), buf.size(), t))
        return false;
    size_t body = BodyBytes(t.length);
    if (buf.size() < HEADER_SIZE + body)
        return false;
    t.data.assign(buf.begin() + HEADER_SIZE, buf.begin() + HEADER_SIZE + body);
    // 1x reads only min(length,1024) bytes, so the rest of an oversized message would be
    // misread as the next header; we do the same.
    buf.erase(buf.begin(), buf.begin() + HEADER_SIZE + body);
    m = t;
    return true;
}

static void PutField(std::vector<uint8_t> &out, const std::string &s, size_t size)
{
    size_t start = out.size();
    out.resize(start + size, 0);
    safe::copy(&out[start], out.size() - start, s.data(), s.size(),
               s.size() < size - 1 ? s.size() : size - 1);
}

static std::string GetField(const uint8_t *p, size_t size)
{
    size_t n = 0;
    while (n < size && p[n])
        n++;
    return std::string(reinterpret_cast<const char *>(p), n);
}

std::vector<uint8_t> EncodeServerEntry(const ServerEntry &s)
{
    std::vector<uint8_t> out;
    PutField(out, s.header, 16);
    PutField(out, s.ip, 16);
    PutField(out, s.port, 8);
    PutField(out, s.name, 32);
    PutField(out, s.version, 8);
    return out;
}

bool DecodeServerEntry(const uint8_t *p, size_t n, ServerEntry &s)
{
    if (n < size_t(SERVER_ENTRY_SIZE))
        return false;
    s.header = GetField(p, 16);
    s.ip = GetField(p + 16, 16);
    s.port = GetField(p + 32, 8);
    s.name = GetField(p + 40, 32);
    s.version = GetField(p + 72, 8);
    return true;
}

std::string VersionString(int version, int revision)
{
    char buf[32];
    safe::snprintf(buf, "%1d.%2d.%2d", version / 100, version % 100, revision);
    return std::string(buf).substr(0, 7);
}

ServerEntry MakeRegistration(const std::string &name, int game_port, int version, int revision)
{
    ServerEntry s;
    s.port = std::to_string(game_port);
    s.name = name.substr(0, 31);
    s.version = VersionString(version, revision);
    return s;
}

void SplitHostPort(const std::string &s, std::string &host, std::string &port)
{
    size_t c = s.find(':');
    if (c == std::string::npos)
    {
        host = s;
        port = DEFAULT_PORT;
    }
    else
    {
        host = s.substr(0, c);
        port = s.substr(c + 1);
        if (port.empty())
            port = DEFAULT_PORT;
    }
}

std::vector<ServerEntry> ParseShortList(const std::vector<Msg> &msgs)
{
    std::vector<ServerEntry> out;
    for (const Msg &m : msgs)
    {
        if (m.length <= 0)
            break; // terminator
        ServerEntry e;
        if (out.size() >= size_t(MAX_SHORT_SERVERS) || !DecodeServerEntry(m.data.data(), m.data.size(), e))
            break;
        out.push_back(e);
    }
    return out;
}

} // namespace mserv

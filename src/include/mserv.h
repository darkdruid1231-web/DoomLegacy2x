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
/// \brief Master server wire format (pure), after Doom Legacy 1.48.18 mserv.c / mserv.h:
/// msg_t framing, msg_server_t, version string, "host:port" parsing, short server list.

#ifndef MSERV_H
#define MSERV_H

#include <stdint.h>
#include <string>
#include <vector>

namespace mserv
{

/// mserv.h message types
enum MsgType
{
    ADD_SERVER = 101,
    REMOVE_SERVER = 103,
    GET_SERVER = 200,
    GET_SHORT_SERVER = 205
};

/// mserv.c error codes
enum Error
{
    MS_NO_ERROR = 0,
    MS_SOCKET_ERROR = -201,
    MS_CONNECT_ERROR = -203,
    MS_WRITE_ERROR = -210,
    MS_READ_ERROR = -211,
    MS_GETHOSTBYNAME_ERROR = -220,
    MS_TIMEOUT_ERROR = -231
};

constexpr int HEADER_SIZE = 12;   ///< id, type, length (three int32)
constexpr int BUFFER_SIZE = 1024; ///< msg_t::buffer
constexpr int SERVER_ENTRY_SIZE = 80;
constexpr int MAX_SHORT_SERVERS = 10;
constexpr const char *DEFAULT_PORT = "28910";

/// A decoded message.  `length` is the value on the wire; `data` holds at most BUFFER_SIZE bytes.
struct Msg
{
    int32_t id = 0;
    int32_t type = 0;
    int32_t length = 0;
    std::vector<uint8_t> data;
};

/// MS_Write: the 12-byte header (type and length in network byte order, id as is) followed by
/// `length` bytes.  A negative length means strlen of the payload (mserv.c:166).
std::vector<uint8_t> EncodeMsg(int32_t id, int32_t type, const std::vector<uint8_t> &payload,
                               int32_t length);
/// Convenience: payload is a C string, length -1 -> strlen
std::vector<uint8_t> EncodeMsg(int32_t id, int32_t type, const std::string &text);

/// MS_Read, the header half.  Returns false when `n` < HEADER_SIZE.
bool DecodeHeader(const uint8_t *p, size_t n, Msg &m);
/// Body bytes MS_Read will read after the header: min(length, 1024), zero when length <= 0
/// (anti-attacker clamp, mserv.c:187).
int BodyBytes(int32_t length);

/// Incremental reader for a byte stream of messages (TCP delivers arbitrary chunks).
class Reader
{
  public:
    void Feed(const uint8_t *p, size_t n);
    /// Next complete message, or false when more bytes are needed.
    bool Next(Msg &m);

  private:
    std::vector<uint8_t> buf;
};

/// msg_server_t
struct ServerEntry
{
    std::string header; ///< 16 bytes: password etc.; in the short list, [0]==1 marks a valid one
    std::string ip;     ///< 16
    std::string port;   ///< 8
    std::string name;   ///< 32
    std::string version; ///< 8
};

/// Pack to the fixed 80-byte layout (each field zero padded, truncated to leave a NUL).
std::vector<uint8_t> EncodeServerEntry(const ServerEntry &s);
bool DecodeServerEntry(const uint8_t *p, size_t n, ServerEntry &s);

/// send_master_server (mserv.c:240): the ADD/REMOVE payload.  header and ip are empty, the name is
/// cut to 31 characters.
ServerEntry MakeRegistration(const std::string &name, int game_port, int version, int revision);

/// mserv.c:~250: sprintf("%1d.%2d.%2d", version/100, version%100, revision), cut to 7 chars.
std::string VersionString(int version, int revision);

/// MS_Get_MasterServerIP: split "host:port"; the port defaults to DEFAULT_PORT.
void SplitHostPort(const std::string &s, std::string &host, std::string &port);

/// MS_GetShortServersList: parse messages as the list reply does: entries until a zero-length
/// message, at most MAX_SHORT_SERVERS, only well-formed entries.
std::vector<ServerEntry> ParseShortList(const std::vector<Msg> &msgs);

} // namespace mserv

#endif

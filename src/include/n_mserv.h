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

#ifndef N_MSERV_H
#define N_MSERV_H

#include <functional>
#include <string>
#include <vector>

#include "mserv.h"

/// mserv.c MSCS_*
enum MasterState
{
    MSCS_NONE,
    MSCS_WAITING,    ///< TCP connect in progress
    MSCS_REGISTERED, ///< the master knows us, keepalives go out
    MSCS_FAILED
};

class MasterClient
{
  public:
    /// All messages for the console go here (CONS_Printf in the engine).
    std::function<void(const std::string &)> log;

    MasterClient();
    ~MasterClient();

    MasterState State() const { return state; }

    /// "host:port" (cv_masterserver); the port defaults to 28910.
    void SetMaster(const std::string &hostport);

    /// MS_RegisterServer: start a non-blocking connect to the master server.
    bool Register(const std::string &name, int game_port, int version, int revision);

    /// MS_SendPing_MasterServer: call often with a millisecond clock; acts every 2 seconds.
    void Tick(unsigned now_ms);

    /// MS_UnregisterServer
    void Unregister();

    /// MS_GetShortServersList: blocking, at most 10 servers; fills `out`.
    int GetShortList(std::vector<mserv::ServerEntry> &out);

    /// The listserv command: the text lines the master sends.  Returns an mserv::Error.
    int ListServers(std::vector<std::string> &lines);

  private:
    void Say(const std::string &s) const { if (log) log(s); }
    int Connect(bool nonblocking);
    void CloseTcp();
    void CloseUdp();
    void Fail(const char *why);
    bool Resolve();

    std::string host, port;
    std::string reg_name, reg_port_str;
    int reg_version = 0, reg_revision = 0;
    int game_port = 0;
    MasterState state = MSCS_NONE;
    int tcp = -1;
    int udp = -1;
    unsigned next_tick = 0;
    int retries = 0;
    unsigned ping_counter = 0;
    std::vector<uint8_t> addr_storage; ///< resolved sockaddr, TCP
    int addr_len = 0;
    std::vector<uint8_t> udp_addr;
    int udp_addr_len = 0;
};

/// The game's master server client (one per process).
MasterClient &Master();

#endif

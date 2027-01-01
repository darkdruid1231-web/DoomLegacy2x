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
/// \brief Network file transfer client and server state machines.  They reach the engine
/// only through NetFileEnv, so they can be tested against a real file system with a
/// loopback "network".  1x: d_netfil.c.

#ifndef NETFILE_CORE_H
#define NETFILE_CORE_H

#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <map>
#include <string>
#include <vector>

#include "netfile.h"
#include "safe/cstr.h"

namespace lnet
{
class BitStream;
}

namespace netfile
{

#define NETFILE_DOWNLOAD_DIR "DOWNLOAD"

/// One entry of the file list in the server info (1x Put_Server_FileNeed).
struct FileListEntry
{
    std::string name;
    uint32_t size;
    uint8_t md5[16];
    bool downloadable;
    FileListEntry() : size(0), downloadable(false) { safe::fill(md5, 0, 16); }
};

/// Wire format: S32 count, then per file u8 downloadable, string name, S32 size, 16 md5 bytes.
void WriteFileList(lnet::BitStream &s, const std::vector<FileListEntry> &files);
/// Bounds checked: count and names are limited, never trusts the sender.
/// False (and `files` empty) when the list is cut off or the count is not plausible.
bool ReadFileList(lnet::BitStream &s, std::vector<FileListEntry> &files);

/// Everything the transfer code needs from the rest of the program.
struct NetFileEnv
{
    virtual ~NetFileEnv() {}
    virtual size_t LoadedCount() = 0;
    virtual bool LoadedInfo(size_t i, std::string &path, uint32_t *size, uint8_t md5[16]) = 0;
    /// Search the data path (FileCache::Access); NULL if not found.
    virtual const char *Locate(const std::string &name) = 0;
    virtual bool Md5(const std::string &path, uint8_t md5[16]) = 0;
    virtual int64_t FreeSpace() = 0;
    virtual void MakeDir(const char *dir) = 0;
    virtual bool AddFile(const std::string &path) = 0;
    /// Send a packet (first byte = packet type) to the given connection.
    virtual void Send(void *conn, const uint8_t *data, size_t len) = 0;
    virtual void Print(const std::string &s) = 0;
};

enum Result
{
    NF_READY,  ///< everything is present
    NF_WAIT,   ///< downloads under way
    NF_FAILED, ///< cannot play, see err
};

class Client
{
  public:
    Client(NetFileEnv *e, uint8_t request_type) : env(e), reqtype(request_type) {}

    void Clear();
    void SetNeed(const std::vector<FileListEntry> &files);
    /// download_allowed: -nodownload absent and download_files on.
    Result Check(void *server, bool download_allowed, std::string &err);
    /// payload = packet without the type byte
    Result Fragment(const uint8_t *payload, size_t len, std::string &err);

    /// Expect a savegame (1x CL_Prepare_download_savegame).  Its fragments use SAVEGAME_FILEID
    /// and are handled by Fragment() too; they never touch the file system.
    void BeginSavegame();
    void CancelSavegame();
    bool SavegameWanted() const { return want_save; }
    bool SavegameReady() const { return save_done; }
    /// The received savegame (valid when SavegameReady()).
    const std::vector<uint8_t> &Savegame() const { return savedata; }
    bool Load(std::string &err);
    void Abort();
    bool Downloading() const { return downloading; }
    size_t Count() const { return need.size(); }
    FileStatus Status(size_t i) const { return need[i].status; }

  private:
    struct Need
    {
        FileListEntry f;
        FileStatus status;
        std::string path;
        FILE *fp;
        Receiver rx;
        Need() : status(FS_NOTFOUND), fp(NULL) {}
    };
    NetFileEnv *env;
    uint8_t reqtype;
    std::vector<Need> need;
    bool downloading = false;
    bool want_save = false, save_done = false;
    std::vector<uint8_t> savedata;
    Receiver save_rx{MAX_SAVEGAME_BYTES};
    Result SaveFragment(const netfile::Fragment &f, std::string &err);
    bool AlreadyLoaded(const Need &n);
    Result AllDone();
};

class Server
{
  public:
    Server(NetFileEnv *e, uint8_t fragment_type) : env(e), fragtype(fragment_type) {}
    ~Server();

    /// payload = packet without the type byte
    void Request(void *conn, bool allowed, const uint8_t *payload, size_t len);
    /// Send a few fragments to each client with a queue.
    void Tick();
    void Abort(void *conn);
    /// Send a block of memory (a savegame) instead of a file (1x SV_SendData).
    bool QueueData(void *conn, uint8_t fileid, const std::vector<uint8_t> &data);
    size_t Queued(void *conn) const;

    unsigned fragment_data = 1000;
    unsigned fragments_per_tick = 4;

  private:
    struct Tx
    {
        uint8_t fileid;
        std::string path;
        FILE *fp;
        uint32_t size, pos;
        bool memory = false;
        std::vector<uint8_t> data;
    };
    NetFileEnv *env;
    uint8_t fragtype;
    std::map<void *, std::vector<Tx> > txq;
    bool Find(const std::string &name, std::string &path);
};

} // namespace netfile

#endif

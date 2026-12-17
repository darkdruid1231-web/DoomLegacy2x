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
/// \brief Engine glue for the network file transfer (see n_netfil.h, netfile_core.h).

#include <stdio.h>
#include <string>
#include <vector>

#include "n_netfil.h"

#include "command.h"
#include "doomdef.h"
#include "i_system.h"
#include "lnet.h"
#include "m_argv.h"
#include "md5.h"
#include "n_connection.h"
#include "n_interface.h"
#include "netfile_core.h"
#include "w_wad.h"

extern FileCache fc;

consvar_t cv_download_files = {"download_files", "1", CV_SAVE, CV_OnOff};
consvar_t cv_sv_download_files = {"sv_download_files", "1", CV_SAVE, CV_OnOff};
consvar_t cv_download_savegame = {"download_savegame", "1", CV_SAVE, CV_OnOff};
consvar_t cv_sv_download_savegame = {"sv_download_savegame", "1", CV_SAVE, CV_OnOff};

void NetFile_Register()
{
    cv_download_files.Reg();
    cv_sv_download_files.Reg();
    cv_download_savegame.Reg();
    cv_sv_download_savegame.Reg();
}

namespace
{
struct EngineEnv : public netfile::NetFileEnv
{
    size_t LoadedCount() { return fc.Size(); }
    bool LoadedInfo(size_t i, std::string &path, uint32_t *size, uint8_t md5[16])
    {
        int s;
        if (!fc.NetInfo(i, path, &s, md5))
            return false;
        *size = s;
        return true;
    }
    const char *Locate(const std::string &name) { return fc.Access(name.c_str()); }
    bool Md5(const std::string &path, uint8_t md5[16])
    {
        FILE *f = fopen(path.c_str(), "rb");
        if (!f)
            return false;
        md5_stream(f, md5);
        fclose(f);
        return true;
    }
    int64_t FreeSpace()
    {
        Sint64 n = 0;
        I_GetDiskFreeSpace(&n);
        return n;
    }
    void MakeDir(const char *d) { I_mkdir(d, 0755); }
    bool AddFile(const std::string &path) { return fc.AddFile(path.c_str()) != -1; }
    void Send(void *conn, const uint8_t *data, size_t len)
    {
        static_cast<LConnection *>(conn)->sendPacket(data, len);
    }
    void Print(const std::string &s) { CONS_Printf("%s", s.c_str()); }
};

EngineEnv env;
netfile::Client client(&env, PKT_FILE_REQUEST_C2S);
netfile::Server server(&env, PKT_FILE_FRAGMENT_S2C);

netfile_result_e Conv(netfile::Result r)
{
    return r == netfile::NF_READY ? NETFILE_READY : r == netfile::NF_WAIT ? NETFILE_WAIT : NETFILE_FAILED;
}
} // namespace

void NetFile_ClientClear() { client.Clear(); }

void NetFile_ClientSetNeed(const std::vector<netfile::FileListEntry> &files)
{
    client.SetNeed(files);
}

bool NetFile_ClientDownloading() { return client.Downloading(); }

netfile_result_e NetFile_ClientCheck(LConnection *srv, std::string &err)
{
    bool allowed = !M_CheckParm("-nodownload") && !M_CheckParm("-nofiles") && cv_download_files.value;
    return Conv(client.Check(srv, allowed, err));
}

netfile_result_e NetFile_ClientFragment(lnet::BitStream *s, std::string &err)
{
    size_t n = s->getNumBytes() - 1; // after the type byte
    if (n > 1500)
        return NETFILE_WAIT;
    uint8_t buf[1500];
    s->read(buf, (int)n);
    return Conv(client.Fragment(buf, n, err));
}

bool NetFile_ClientLoad(std::string &err) { return client.Load(err); }
void NetFile_ClientAbort() { client.Abort(); }

void NetFile_ServerRequest(LConnection *c, lnet::BitStream *s)
{
    size_t n = s->getNumBytes() - 1;
    uint8_t buf[netfile::MAX_NETBYTE_LEN + 8];
    if (n > sizeof(buf))
    {
        CONS_Printf("RequestFile: oversize request ignored\n");
        return;
    }
    s->read(buf, (int)n);
    server.Request(c, cv_sv_download_files.value != 0, buf, n);
}

void NetFile_ServerTick() { server.Tick(); }
void NetFile_ServerAbort(LConnection *c) { server.Abort(c); }

void NetFile_ClientBeginSavegame() { client.BeginSavegame(); }
void NetFile_ClientCancelSavegame() { client.CancelSavegame(); }

std::vector<uint8_t> NetFile_ClientTakeSavegame()
{
    std::vector<uint8_t> v;
    if (client.SavegameReady())
        v = client.Savegame();
    client.CancelSavegame();
    return v;
}

bool NetFile_ServerSendSavegame(LConnection *c, const std::vector<uint8_t> &data)
{
    return server.QueueData(c, netfile::SAVEGAME_FILEID, data);
}

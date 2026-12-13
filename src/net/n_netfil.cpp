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
/// \brief Network file transfer (see n_netfil.h).  1x: d_netfil.c.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>
#include <string>
#include <vector>

#include "n_netfil.h"

#include "command.h"
#include "doomdef.h"
#include "i_system.h"
#include "lnet.h"
#include "m_argv.h"
#include "m_misc.h"
#include "md5.h"
#include "n_connection.h"
#include "n_interface.h"
#include "netfile.h"
#include "w_wad.h"

extern FileCache fc;

consvar_t cv_download_files = {"download_files", "1", CV_SAVE, CV_OnOff};
consvar_t cv_sv_download_files = {"sv_download_files", "1", CV_SAVE, CV_OnOff};

void NetFile_Register()
{
    cv_download_files.Reg();
    cv_sv_download_files.Reg();
}

/// bytes of file data per fragment, and fragments sent per client per update
static const unsigned FRAGMENT_DATA = 1000;
static const unsigned FRAGMENTS_PER_TICK = 4;

static bool Md5OfFile(const std::string &path, uint8_t md5[16])
{
    FILE *f = fopen(path.c_str(), "rb");
    if (!f)
        return false;
    md5_stream(f, md5);
    fclose(f);
    return true;
}

//=============================================================================
// client
//=============================================================================

struct need_t
{
    std::string name;
    uint32_t size;
    uint8_t md5[16];
    bool downloadable;
    netfile::FileStatus status;
    std::string path;       ///< where the file is (found) or goes (download)
    FILE *fp;
    netfile::Receiver rx;
    need_t() : size(0), downloadable(false), status(netfile::FS_NOTFOUND), fp(NULL) {}
};

static std::vector<need_t> need;
static bool downloading = false;

void NetFile_ClientClear()
{
    NetFile_ClientAbort();
    need.clear();
}

void NetFile_ClientAddNeed(const char *name, uint32_t size, const uint8_t md5[16], bool dl)
{
    if (need.size() > netfile::MAX_FILEID)
        return;
    need_t n;
    n.name = netfile::NameOnly(name); // never trust the server's idea of a directory
    n.size = size;
    memcpy(n.md5, md5, 16);
    n.downloadable = dl;
    need.push_back(n);
}

bool NetFile_ClientDownloading()
{
    return downloading;
}

/// Is a file with this name and md5 already loaded? (d_netfil.c CL_CheckFiles)
static bool AlreadyLoaded(const need_t &n)
{
    for (unsigned i = 0; i < fc.Size(); i++)
    {
        std::string path;
        int size;
        uint8_t md5[16];
        if (!fc.NetInfo(i, path, &size, md5))
            continue;
        if (!strcasecmp(netfile::NameOnly(path).c_str(), n.name.c_str()) &&
            !memcmp(md5, n.md5, 16))
            return true;
    }
    return false;
}

netfile_result_e NetFile_ClientCheck(LConnection *server, std::string &err)
{
    using namespace netfile;
    downloading = false;

    std::vector<std::string> names, hex;
    std::vector<FileStatus> status;

    for (size_t i = 0; i < need.size(); i++)
    {
        need_t &n = need[i];
        if (AlreadyLoaded(n))
        {
            n.status = FS_OPEN;
        }
        else
        {
            // look for it in the data path, then in the download directory
            const char *found = fc.Access(n.name.c_str());
            std::string dl = std::string(NETFILE_DOWNLOAD_DIR) + "/" + n.name;
            if (!found && !access(dl.c_str(), F_OK))
                found = dl.c_str();
            uint8_t md5[16];
            bool ok = found && Md5OfFile(found, md5);
            n.status = StatusFromSearch(ok, true, ok && !memcmp(md5, n.md5, 16));
            if (n.status == FS_FOUND)
                n.path = found;
        }
        names.push_back(n.name);
        status.push_back(n.status);
        hex.push_back(Md5Hex(n.md5));
    }

    bool missing = false;
    for (size_t i = 0; i < need.size(); i++)
        if (need[i].status == FS_NOTFOUND || need[i].status == FS_MD5SUMBAD)
            missing = true;

    if (!missing)
        return NETFILE_READY;

    // d_netfil.c:366: -nodownload or download_files 0
    if (M_CheckParm("-nodownload") || !cv_download_files.value)
    {
        err = "To play with this server you should have these files:\n" +
              MissingFilesMessage(names, status, hex) +
              "Remove -nodownload and set download_files to get them from the server!\n";
        return NETFILE_FAILED;
    }

    // enough disk space?  (d_netfil.c:464)
    Sint64 freespace = 0;
    I_GetDiskFreeSpace(&freespace);
    uint64_t total = 0;
    for (size_t i = 0; i < need.size(); i++)
        if (need[i].status == FS_NOTFOUND || need[i].status == FS_MD5SUMBAD)
        {
            if (need[i].size > MAX_FILE_BYTES || !need[i].downloadable)
            {
                err = "The server cannot send \"" + need[i].name + "\".\n";
                return NETFILE_FAILED;
            }
            total += need[i].size;
        }
    if (total > (uint64_t)freespace)
    {
        err = "Not enough disk space to download the server's files.\n";
        return NETFILE_FAILED;
    }

    I_mkdir(NETFILE_DOWNLOAD_DIR, 0755);

    std::vector<bool> wanted(need.size());
    for (size_t i = 0; i < need.size(); i++)
        wanted[i] = need[i].status == FS_NOTFOUND || need[i].status == FS_MD5SUMBAD;

    size_t next = 0;
    while (next < need.size())
    {
        uint8_t pkt[1 + MAX_NETBYTE_LEN + 2];
        pkt[0] = PKT_FILE_REQUEST_C2S;
        size_t first = next;
        size_t len = EncodeRequests(names, wanted, &next, pkt + 1, sizeof(pkt) - 1);
        if (next == first)
        {
            err = "Cannot form a file request.\n";
            return NETFILE_FAILED;
        }
        for (size_t i = first; i < next; i++)
            if (wanted[i])
            {
                need[i].status = FS_REQUESTED;
                need[i].path = std::string(NETFILE_DOWNLOAD_DIR) + "/" + need[i].name;
            }
        server->sendPacket(pkt, 1 + len);
    }

    downloading = true;
    CONS_Printf("Downloading files from the server...\n");
    return NETFILE_WAIT;
}

static netfile_result_e CheckAllDone(std::string &err)
{
    for (size_t i = 0; i < need.size(); i++)
        if (need[i].status == netfile::FS_REQUESTED || need[i].status == netfile::FS_DOWNLOADING)
            return NETFILE_WAIT;
    downloading = false;
    (void)err;
    return NETFILE_READY;
}

netfile_result_e NetFile_ClientFragment(lnet::BitStream *s, std::string &err)
{
    using namespace netfile;
    if (!downloading)
        return NETFILE_WAIT; // stray fragment, ignore (1x: "Received a file not requested")

    // the stream is positioned after the packet type byte
    size_t n = s->getNumBytes() - 1;
    if (n > 1500)
        return NETFILE_WAIT;
    uint8_t buf[1500];
    s->read(buf, (int)n);

    Fragment f;
    if (!DecodeFragment(buf, n, f))
    {
        err = "Bad file fragment from the server.\n";
        NetFile_ClientAbort();
        return NETFILE_FAILED;
    }
    if (f.fileid >= need.size())
    {
        err = "File fragment for an unknown file.\n";
        NetFile_ClientAbort();
        return NETFILE_FAILED;
    }
    need_t &d = need[f.fileid];

    if (d.status == FS_REQUESTED)
    {
        d.fp = fopen(d.path.c_str(), "wb");
        if (!d.fp)
        {
            err = "File create error: " + d.path + "\n";
            NetFile_ClientAbort();
            return NETFILE_FAILED;
        }
        d.rx = Receiver();
        d.status = FS_DOWNLOADING;
    }
    else if (d.status != FS_DOWNLOADING)
    {
        return NETFILE_WAIT; // already complete: ignore
    }

    bool done;
    if (!d.rx.Add(f, &done))
    {
        err = "Bad file fragment for " + d.name + "\n";
        NetFile_ClientAbort();
        return NETFILE_FAILED;
    }
    if (fseek(d.fp, f.position, SEEK_SET) || (f.size && fwrite(f.data, f.size, 1, d.fp) != 1))
    {
        err = "File write error: " + d.path + "\n";
        NetFile_ClientAbort();
        return NETFILE_FAILED;
    }

    if (done)
    {
        fclose(d.fp);
        d.fp = NULL;
        uint8_t md5[16];
        if (!Md5OfFile(d.path, md5) || memcmp(md5, d.md5, 16))
        {
            // The server sent something other than it advertised.
            remove(d.path.c_str());
            err = "Downloaded " + d.name + " has the wrong md5sum.\n";
            d.status = FS_MD5SUMBAD;
            NetFile_ClientAbort();
            return NETFILE_FAILED;
        }
        d.status = FS_FOUND;
        CONS_Printf("Downloading %s ... (done)\n", d.name.c_str());
    }
    return CheckAllDone(err);
}

bool NetFile_ClientLoad(std::string &err)
{
    // 1x CL_Load_ServerFiles: files that are not loaded yet are added in server order
    for (size_t i = 0; i < need.size(); i++)
    {
        need_t &n = need[i];
        if (n.status == netfile::FS_OPEN)
            continue;
        if (n.status != netfile::FS_FOUND || fc.AddFile(n.path.c_str()) == -1)
        {
            err = "Cannot load " + n.name + "\n";
            return false;
        }
        n.status = netfile::FS_OPEN;
    }
    return true;
}

void NetFile_ClientAbort()
{
    for (size_t i = 0; i < need.size(); i++)
    {
        if (need[i].status == netfile::FS_DOWNLOADING && need[i].fp)
        {
            fclose(need[i].fp);
            need[i].fp = NULL;
            remove(need[i].path.c_str());
        }
    }
    downloading = false;
}

//=============================================================================
// server
//=============================================================================

struct txfile_t
{
    uint8_t fileid;
    std::string path;
    FILE *fp;
    uint32_t size, pos;
};

static std::map<LConnection *, std::vector<txfile_t> > txq;

/// Which file may the client have?  1x: loaded wad files by name first, then the
/// "net security" search (d_netfil.c Got_RequestFilePak).
static bool ServerFindFile(const std::string &name, std::string &path)
{
    for (unsigned i = 0; i < fc.Size(); i++)
    {
        std::string p;
        int size;
        uint8_t md5[16];
        if (fc.NetInfo(i, p, &size, md5) &&
            !strcasecmp(netfile::NameOnly(p).c_str(), name.c_str()))
        {
            path = p;
            return true;
        }
    }
    if (!netfile::NetSecureAllowed(name))
        return false;
    const char *f = fc.Access(name.c_str());
    if (!f)
        return false;
    path = f;
    return true;
}

void NetFile_ServerRequest(LConnection *c, lnet::BitStream *s)
{
    size_t len = s->getNumBytes() - 1;
    uint8_t data[netfile::MAX_NETBYTE_LEN + 8];
    if (len > sizeof(data))
    {
        CONS_Printf("RequestFile: oversize request ignored\n");
        return;
    }
    s->read(data, (int)len);

    if (!cv_sv_download_files.value)
    {
        CONS_Printf("RequestFile: Blocked, Not Allowed\n"); // d_clisrv.c:5504
        return;
    }
    std::vector<netfile::Request> req;
    if (!netfile::DecodeRequests(data, len, req))
    {
        CONS_Printf("RequestFile: malformed request ignored\n");
        return;
    }
    for (size_t i = 0; i < req.size(); i++)
    {
        std::string path;
        if (!ServerFindFile(req[i].name, path))
            continue; // 1x is silent when the file is not found or not allowed
        txfile_t t;
        t.fileid = req[i].fileid;
        t.path = path;
        t.fp = NULL;
        t.size = t.pos = 0;
        txq[c].push_back(t);
    }
}

void NetFile_ServerAbort(LConnection *c)
{
    std::map<LConnection *, std::vector<txfile_t> >::iterator it = txq.find(c);
    if (it == txq.end())
        return;
    for (size_t i = 0; i < it->second.size(); i++)
        if (it->second[i].fp)
            fclose(it->second[i].fp);
    txq.erase(it);
}

void NetFile_ServerTick()
{
    using namespace netfile;
    for (std::map<LConnection *, std::vector<txfile_t> >::iterator it = txq.begin();
         it != txq.end();)
    {
        LConnection *c = it->first;
        std::vector<txfile_t> &q = it->second;

        for (unsigned k = 0; k < FRAGMENTS_PER_TICK && !q.empty(); k++)
        {
            txfile_t &t = q.front();
            if (!t.fp)
            {
                t.fp = fopen(t.path.c_str(), "rb");
                long sz = -1;
                if (t.fp && !fseek(t.fp, 0, SEEK_END))
                    sz = ftell(t.fp);
                if (sz < 0 || (uint64_t)sz > MAX_FILE_BYTES || fseek(t.fp, 0, SEEK_SET))
                {
                    CONS_Printf("FileTx: cannot send %s\n", t.path.c_str());
                    if (t.fp)
                        fclose(t.fp);
                    q.erase(q.begin());
                    continue;
                }
                t.size = sz;
                t.pos = 0;
            }
            uint8_t data[FRAGMENT_DATA];
            unsigned n = t.size - t.pos;
            if (n > FRAGMENT_DATA)
                n = FRAGMENT_DATA;
            if (n && fread(data, n, 1, t.fp) != 1)
            {
                CONS_Printf("FileTx: read error on %s\n", t.path.c_str());
                fclose(t.fp);
                q.erase(q.begin());
                continue;
            }
            bool last = t.pos + n >= t.size;
            uint8_t pkt[1 + FRAGMENT_HEADER + FRAGMENT_DATA];
            pkt[0] = PKT_FILE_FRAGMENT_S2C;
            size_t len = EncodeFragment(t.fileid, t.pos, last, data, n, pkt + 1, sizeof(pkt) - 1);
            c->sendPacket(pkt, 1 + len);
            t.pos += n;
            if (last)
            {
                fclose(t.fp);
                q.erase(q.begin());
            }
        }

        if (q.empty())
            txq.erase(it++);
        else
            ++it;
    }
}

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
/// \brief Network file transfer state machines (see netfile_core.h).  1x: d_netfil.c.

#include "netfile_core.h"

#include <string.h>
#include <unistd.h>

#include "safe/cstr.h"

#include "lnet.h"

namespace netfile
{

enum { MAX_LIST_FILES = 255, MAX_NAME = 128 };

void WriteFileList(lnet::BitStream &s, const std::vector<FileListEntry> &files)
{
    s.write((int32_t)files.size());
    for (size_t i = 0; i < files.size(); i++)
    {
        s.write((uint8_t)(files[i].downloadable ? 1 : 0)); // one byte, not a bool (32 bit overload)
        s.writeString(files[i].name.c_str());
        s.write((int32_t)files[i].size);
        s.write(16, files[i].md5);
    }
}

bool ReadFileList(lnet::BitStream &s, std::vector<FileListEntry> &files)
{
    files.clear();
    if (s.getRemainingBits() < 32)
        return false;
    int32_t n = 0;
    s.read(&n);
    if (n < 0 || n > MAX_LIST_FILES)
        return false; // not a plausible list
    for (int i = 0; i < n; i++)
    {
        FileListEntry e;
        uint8_t dl = 0;
        char name[MAX_NAME];
        int32_t size = 0;
        if (s.getRemainingBits() < 8)
            return false;
        s.read(&dl);
        if (!s.readString(name, sizeof(name)))
        {
            files.clear();
            return false;
        }
        // size plus the 16 md5 bytes
        if (s.getRemainingBits() < (4 + 16) * 8)
        {
            files.clear();
            return false;
        }
        s.read(&size);
        s.read(e.md5, 16);
        e.downloadable = dl != 0;
        e.name = NameOnly(name); // never trust a directory from the server
        e.size = size < 0 ? 0 : size;
        files.push_back(e);
    }
    return true;
}

//=============================================================================
// client
//=============================================================================

void Client::Clear()
{
    Abort();
    need.clear();
}

void Client::SetNeed(const std::vector<FileListEntry> &files)
{
    Clear();
    for (size_t i = 0; i < files.size() && i <= MAX_FILEID; i++)
    {
        Need n;
        n.f = files[i];
        n.f.name = NameOnly(n.f.name);
        need.push_back(n);
    }
}

bool Client::AlreadyLoaded(const Need &n)
{
    for (size_t i = 0; i < env->LoadedCount(); i++)
    {
        std::string path;
        uint32_t size;
        uint8_t md5[16];
        if (!env->LoadedInfo(i, path, &size, md5))
            continue;
        if (!safe::strcasecmp(NameOnly(path).c_str(), n.f.name.c_str()) && !memcmp(md5, n.f.md5, 16))
            return true;
    }
    return false;
}

Result Client::Check(void *server, bool download_allowed, std::string &err)
{
    downloading = false;
    std::vector<std::string> names, hex;
    std::vector<FileStatus> status;

    for (size_t i = 0; i < need.size(); i++)
    {
        Need &n = need[i];
        if (AlreadyLoaded(n))
            n.status = FS_OPEN;
        else
        {
            std::string found;
            const char *f = env->Locate(n.f.name);
            if (f)
                found = f;
            else
            {
                std::string dl = std::string(NETFILE_DOWNLOAD_DIR) + "/" + n.f.name;
                if (!access(dl.c_str(), F_OK))
                    found = dl;
            }
            uint8_t md5[16];
            bool ok = !found.empty() && env->Md5(found, md5);
            n.status = StatusFromSearch(ok, true, ok && !memcmp(md5, n.f.md5, 16));
            if (n.status == FS_FOUND)
                n.path = found;
        }
        names.push_back(n.f.name);
        status.push_back(n.status);
        hex.push_back(Md5Hex(n.f.md5));
    }

    bool missing = false;
    for (size_t i = 0; i < need.size(); i++)
        if (need[i].status == FS_NOTFOUND || need[i].status == FS_MD5SUMBAD)
            missing = true;
    if (!missing)
        return NF_READY;

    if (!download_allowed) // d_netfil.c:366
    {
        err = "To play with this server you should have these files:\n" +
              MissingFilesMessage(names, status, hex) +
              "Remove -nodownload and set download_files to get them from the server!\n";
        return NF_FAILED;
    }

    uint64_t total = 0;
    for (size_t i = 0; i < need.size(); i++)
        if (need[i].status == FS_NOTFOUND || need[i].status == FS_MD5SUMBAD)
        {
            if (need[i].f.size > MAX_FILE_BYTES || !need[i].f.downloadable)
            {
                err = "The server cannot send \"" + need[i].f.name + "\".\n";
                return NF_FAILED;
            }
            total += need[i].f.size;
        }
    if ((int64_t)total > env->FreeSpace()) // d_netfil.c:464
    {
        err = "Not enough disk space to download the server's files.\n";
        return NF_FAILED;
    }

    env->MakeDir(NETFILE_DOWNLOAD_DIR);

    std::vector<bool> wanted(need.size());
    for (size_t i = 0; i < need.size(); i++)
        wanted[i] = need[i].status == FS_NOTFOUND || need[i].status == FS_MD5SUMBAD;

    size_t next = 0;
    while (next < need.size())
    {
        uint8_t pkt[1 + MAX_NETBYTE_LEN + 2];
        pkt[0] = reqtype;
        size_t first = next;
        size_t len = EncodeRequests(names, wanted, &next, pkt + 1, sizeof(pkt) - 1);
        if (len == 1 && next >= need.size())
            break; // nothing left to ask for
        if (next == first)
        {
            err = "Cannot form a file request.\n";
            return NF_FAILED;
        }
        for (size_t i = first; i < next; i++)
            if (wanted[i])
            {
                need[i].status = FS_REQUESTED;
                need[i].path = std::string(NETFILE_DOWNLOAD_DIR) + "/" + need[i].f.name;
            }
        env->Send(server, pkt, 1 + len);
    }

    downloading = true;
    env->Print("Downloading files from the server...\n");
    return NF_WAIT;
}

Result Client::AllDone()
{
    for (size_t i = 0; i < need.size(); i++)
        if (need[i].status == FS_REQUESTED || need[i].status == FS_DOWNLOADING)
            return NF_WAIT;
    downloading = false;
    return want_save ? NF_WAIT : NF_READY; // a savegame may still be coming
}

void Client::BeginSavegame()
{
    want_save = true;
    save_done = false;
    savedata.clear();
    save_rx = Receiver(MAX_SAVEGAME_BYTES);
}

void Client::CancelSavegame()
{
    want_save = save_done = false;
    savedata.clear();
}

Result Client::SaveFragment(const netfile::Fragment &f, std::string &err)
{
    bool done;
    if (!save_rx.Add(f, &done))
    {
        err = "Bad savegame fragment from the server.\n";
        CancelSavegame();
        return NF_FAILED;
    }
    if (savedata.size() < (size_t)f.position + f.size)
        savedata.resize((size_t)f.position + f.size);
    if (f.size)
        safe::copy(&savedata[f.position], savedata.size() - f.position, f.data, f.size, f.size);
    if (done)
    {
        want_save = false;
        save_done = true;
        env->Print("Downloading savegame ... (done)\n");
        return NF_READY;
    }
    return NF_WAIT;
}

Result Client::Fragment(const uint8_t *payload, size_t n, std::string &err)
{
    netfile::Fragment f;
    if (n >= FRAGMENT_HEADER && payload[0] == SAVEGAME_FILEID)
    {
        if (!want_save)
            return NF_WAIT; // not asked for: ignore
        if (!DecodeFragment(payload, n, f))
        {
            err = "Bad savegame fragment from the server.\n";
            CancelSavegame();
            return NF_FAILED;
        }
        Result r = SaveFragment(f, err);
        if (r == NF_READY && downloading)
            return NF_WAIT; // files are still coming
        return r;
    }

    if (!downloading)
        return NF_WAIT; // stray fragment (1x "Received a file not requested")

    if (!DecodeFragment(payload, n, f))
    {
        err = "Bad file fragment from the server.\n";
        Abort();
        return NF_FAILED;
    }
    if (f.fileid >= need.size())
    {
        err = "File fragment for an unknown file.\n";
        Abort();
        return NF_FAILED;
    }
    Need &d = need[f.fileid];

    if (d.status == FS_REQUESTED)
    {
        d.fp = fopen(d.path.c_str(), "wb");
        if (!d.fp)
        {
            err = "File create error: " + d.path + "\n";
            Abort();
            return NF_FAILED;
        }
        d.rx = Receiver();
        d.status = FS_DOWNLOADING;
    }
    else if (d.status != FS_DOWNLOADING)
        return NF_WAIT; // already complete: ignore

    bool done;
    if (!d.rx.Add(f, &done))
    {
        err = "Bad file fragment for " + d.f.name + "\n";
        Abort();
        return NF_FAILED;
    }
    if (fseek(d.fp, f.position, SEEK_SET) || (f.size && fwrite(f.data, f.size, 1, d.fp) != 1))
    {
        err = "File write error: " + d.path + "\n";
        Abort();
        return NF_FAILED;
    }

    if (done)
    {
        fclose(d.fp);
        d.fp = NULL;
        uint8_t md5[16];
        if (!env->Md5(d.path, md5) || memcmp(md5, d.f.md5, 16))
        {
            remove(d.path.c_str()); // the server sent something other than it advertised
            err = "Downloaded " + d.f.name + " has the wrong md5sum.\n";
            d.status = FS_MD5SUMBAD;
            Abort();
            return NF_FAILED;
        }
        d.status = FS_FOUND;
        env->Print("Downloading " + d.f.name + " ... (done)\n");
    }
    return AllDone();
}

bool Client::Load(std::string &err)
{
    for (size_t i = 0; i < need.size(); i++) // 1x CL_Load_ServerFiles: server order
    {
        Need &n = need[i];
        if (n.status == FS_OPEN)
            continue;
        if (n.status != FS_FOUND || !env->AddFile(n.path))
        {
            err = "Cannot load " + n.f.name + "\n";
            return false;
        }
        n.status = FS_OPEN;
    }
    return true;
}

void Client::Abort()
{
    for (size_t i = 0; i < need.size(); i++)
        if (need[i].status == FS_DOWNLOADING && need[i].fp)
        {
            fclose(need[i].fp);
            need[i].fp = NULL;
            remove(need[i].path.c_str());
        }
    downloading = false;
}

//=============================================================================
// server
//=============================================================================

Server::~Server()
{
    while (!txq.empty())
        Abort(txq.begin()->first);
}

bool Server::Find(const std::string &name, std::string &path)
{
    for (size_t i = 0; i < env->LoadedCount(); i++)
    {
        std::string p;
        uint32_t size;
        uint8_t md5[16];
        if (env->LoadedInfo(i, p, &size, md5) && !safe::strcasecmp(NameOnly(p).c_str(), name.c_str()))
        {
            path = p;
            return true;
        }
    }
    if (!NetSecureAllowed(name))
        return false;
    const char *f = env->Locate(name);
    if (!f)
        return false;
    path = f;
    return true;
}

void Server::Request(void *conn, bool allowed, const uint8_t *data, size_t len)
{
    if (!allowed)
    {
        env->Print("RequestFile: Blocked, Not Allowed\n"); // d_clisrv.c:5504
        return;
    }
    std::vector<netfile::Request> req;
    if (!DecodeRequests(data, len, req))
    {
        env->Print("RequestFile: malformed request ignored\n");
        return;
    }
    for (size_t i = 0; i < req.size(); i++)
    {
        std::string path;
        if (!Find(req[i].name, path))
            continue; // 1x is silent when the file is not found or not allowed
        Tx t;
        t.fileid = req[i].fileid;
        t.path = path;
        t.fp = NULL;
        t.size = t.pos = 0;
        txq[conn].push_back(t);
    }
}

bool Server::QueueData(void *conn, uint8_t fileid, const std::vector<uint8_t> &data)
{
    if (data.size() > MAX_SAVEGAME_BYTES)
        return false;
    Tx t;
    t.fileid = fileid;
    t.fp = NULL;
    t.size = data.size();
    t.pos = 0;
    t.memory = true;
    t.data = data;
    txq[conn].push_back(t);
    return true;
}

size_t Server::Queued(void *conn) const
{
    std::map<void *, std::vector<Tx> >::const_iterator it = txq.find(conn);
    return it == txq.end() ? 0 : it->second.size();
}

void Server::Abort(void *conn)
{
    std::map<void *, std::vector<Tx> >::iterator it = txq.find(conn);
    if (it == txq.end())
        return;
    for (size_t i = 0; i < it->second.size(); i++)
        if (it->second[i].fp)
            fclose(it->second[i].fp);
    txq.erase(it);
}

void Server::Tick()
{
    for (std::map<void *, std::vector<Tx> >::iterator it = txq.begin(); it != txq.end();)
    {
        void *c = it->first;
        std::vector<Tx> &q = it->second;

        for (unsigned k = 0; k < fragments_per_tick && !q.empty(); k++)
        {
            Tx &t = q.front();
            if (!t.fp && !t.memory)
            {
                t.fp = fopen(t.path.c_str(), "rb");
                long sz = -1;
                if (t.fp && !fseek(t.fp, 0, SEEK_END))
                    sz = ftell(t.fp);
                if (sz < 0 || (uint64_t)sz > MAX_FILE_BYTES || fseek(t.fp, 0, SEEK_SET))
                {
                    env->Print("FileTx: cannot send " + t.path + "\n");
                    if (t.fp)
                        fclose(t.fp);
                    q.erase(q.begin());
                    continue;
                }
                t.size = sz;
                t.pos = 0;
            }
            std::vector<uint8_t> data(fragment_data), pkt(1 + FRAGMENT_HEADER + fragment_data);
            unsigned n = t.size - t.pos;
            if (n > fragment_data)
                n = fragment_data;
            if (t.memory)
                safe::copy(&data[0], data.size(), &t.data[t.pos], t.data.size() - t.pos, n);
            else if (n && fread(&data[0], n, 1, t.fp) != 1)
            {
                env->Print("FileTx: read error on " + t.path + "\n");
                fclose(t.fp);
                q.erase(q.begin());
                continue;
            }
            bool last = t.pos + n >= t.size;
            pkt[0] = fragtype;
            size_t len = EncodeFragment(t.fileid, t.pos, last, &data[0], n, &pkt[1], pkt.size() - 1);
            env->Send(c, &pkt[0], 1 + len);
            t.pos += n;
            if (last)
            {
                if (t.fp)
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

} // namespace netfile

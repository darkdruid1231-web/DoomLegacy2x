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
/// \brief Network file transfer through the real client and server state machines, with real
/// files in a temporary directory and an in-memory "network".  1x: d_netfil.c
/// (Send_RequestFile 360-500, SV_SendFile/Filetx_Ticker 700-900, Got_Filetxpak 920-1000).

#include <gtest/gtest.h>

#include <dirent.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir(p, m) _mkdir(p)
// MinGW has no mkdtemp: make a unique directory under the temp folder instead.
static char *mkdtemp(char *tmpl)
{
    static int n = 0;
    const char *base = getenv("TEMP");
    static char path[600];
    snprintf(path, sizeof(path), "%s/nftest%d_%d", base ? base : ".", (int)getpid(), n++);
    if (_mkdir(path) != 0)
        return NULL;
    strcpy(tmpl, path);
    return tmpl;
}
#endif
#include <deque>

#include "lnet.h"
#include "md5.h"
#include "netfile_core.h"

using namespace netfile;

enum { PKT_REQ = 40, PKT_FRAG = 41 };

namespace
{
std::string Slurp(const std::string &p)
{
    FILE *f = fopen(p.c_str(), "rb");
    std::string s;
    if (!f)
        return s;
    char b[4096];
    size_t n;
    while ((n = fread(b, 1, sizeof(b), f)) > 0)
        s.append(b, n);
    fclose(f);
    return s;
}

void Spit(const std::string &p, const std::string &d)
{
    FILE *f = fopen(p.c_str(), "wb");
    ASSERT_TRUE(f != NULL);
    fwrite(d.data(), 1, d.size(), f);
    fclose(f);
}

std::string Blob(size_t n, unsigned seed)
{
    std::string s(n, 0);
    for (size_t i = 0; i < n; i++)
        s[i] = (char)((i * 31 + seed * 17 + (i >> 8)) & 0xFF);
    return s;
}

void Md5Of(const std::string &d, uint8_t out[16])
{
    md5_buffer(d.data(), d.size(), out);
}

/// One side of the test: its own loaded files and data directory.
struct TestEnv : public NetFileEnv
{
    struct Loaded
    {
        std::string path;
        uint32_t size;
        uint8_t md5[16];
    };
    std::vector<Loaded> loaded;
    std::string datadir;
    std::deque<std::vector<uint8_t> > out; ///< packets this side sent
    std::vector<std::string> added, printed;
    int64_t freespace = 1 << 30;
    std::string located;

    size_t LoadedCount() { return loaded.size(); }
    bool LoadedInfo(size_t i, std::string &p, uint32_t *s, uint8_t m[16])
    {
        p = loaded[i].path;
        *s = loaded[i].size;
        memcpy(m, loaded[i].md5, 16);
        return true;
    }
    const char *Locate(const std::string &n)
    {
        located = datadir + "/" + n;
        return access(located.c_str(), F_OK) ? NULL : located.c_str();
    }
    bool Md5(const std::string &p, uint8_t m[16])
    {
        FILE *f = fopen(p.c_str(), "rb");
        if (!f)
            return false;
        md5_stream(f, m);
        fclose(f);
        return true;
    }
    int64_t FreeSpace() { return freespace; }
    void MakeDir(const char *d) { mkdir(d, 0755); }
    bool AddFile(const std::string &p)
    {
        added.push_back(p);
        return true;
    }
    void Send(void *, const uint8_t *d, size_t n) { out.push_back(std::vector<uint8_t>(d, d + n)); }
    void Print(const std::string &s) { printed.push_back(s); }

    void Load(const std::string &path, const std::string &data)
    {
        Loaded l;
        l.path = path;
        l.size = data.size();
        Md5Of(data, l.md5);
        loaded.push_back(l);
    }
};

FileListEntry Entry(const std::string &name, const std::string &data, bool dl = true)
{
    FileListEntry e;
    e.name = name;
    e.size = data.size();
    Md5Of(data, e.md5);
    e.downloadable = dl;
    return e;
}

struct NetFileTransfer : public ::testing::Test
{
    std::string root, oldcwd;
    TestEnv senv, cenv;
    Server *server;
    Client *client;
    int conn;

    void SetUp()
    {
        char t[640] = "/tmp/nftestXXXXXX";
        ASSERT_TRUE(mkdtemp(t) != NULL);
        root = t;
        char cwd[1024];
        ASSERT_TRUE(getcwd(cwd, sizeof(cwd)) != NULL);
        oldcwd = cwd;
        mkdir((root + "/server").c_str(), 0755);
        mkdir((root + "/clientdata").c_str(), 0755);
        mkdir((root + "/run").c_str(), 0755);
        ASSERT_EQ(0, chdir((root + "/run").c_str())); // DOWNLOAD/ is created here
        senv.datadir = root + "/server";
        cenv.datadir = root + "/clientdata";
        server = new Server(&senv, PKT_FRAG);
        client = new Client(&cenv, PKT_REQ);
        conn = 0;
    }

    void TearDown()
    {
        delete client;
        delete server;
        ASSERT_EQ(0, chdir(oldcwd.c_str()));
#ifdef _WIN32
        std::string win = root;
        for (char &c : win)
            if (c == '/')
                c = '\\';
        std::string cmd = "rmdir /s /q \"" + win + "\"";
#else
        std::string cmd = "rm -rf " + root;
#endif
        ASSERT_EQ(0, system(cmd.c_str()));
    }

    /// Move packets between the two sides until nothing is left.  Returns the client's last result.
    Result Pump(std::string &err, bool server_allows = true)
    {
        Result r = NF_WAIT;
        for (int guard = 0; guard < 100000; guard++)
        {
            bool moved = false;
            while (!cenv.out.empty())
            {
                std::vector<uint8_t> p = cenv.out.front();
                cenv.out.pop_front();
                moved = true;
                if (p[0] == PKT_REQ)
                    server->Request(&conn, server_allows, &p[1], p.size() - 1);
            }
            server->Tick();
            while (!senv.out.empty())
            {
                std::vector<uint8_t> p = senv.out.front();
                senv.out.pop_front();
                moved = true;
                if (p[0] == PKT_FRAG)
                {
                    r = client->Fragment(&p[1], p.size() - 1, err);
                    if (r == NF_FAILED)
                        return r;
                }
            }
            if (!moved && server->Queued(&conn) == 0)
                break;
        }
        return r;
    }
};
} // namespace

TEST(NetFileList, RoundTrip)
{
    std::vector<FileListEntry> a;
    a.push_back(Entry("doom2.wad", Blob(100, 1)));
    a.push_back(Entry("mod.wad", Blob(7, 2), false));
    uint8_t buf[4096] = {};
    lnet::BitStream w(buf, sizeof(buf));
    WriteFileList(w, a);
    lnet::BitStream r(buf, w.getNumBytes());
    std::vector<FileListEntry> b;
    ReadFileList(r, b);
    ASSERT_EQ(2u, b.size());
    EXPECT_EQ("doom2.wad", b[0].name);
    EXPECT_EQ(100u, b[0].size);
    EXPECT_TRUE(b[0].downloadable);
    EXPECT_EQ(0, memcmp(a[0].md5, b[0].md5, 16));
    EXPECT_EQ("mod.wad", b[1].name);
    EXPECT_FALSE(b[1].downloadable);
    EXPECT_EQ(0, memcmp(a[1].md5, b[1].md5, 16));
}

TEST(NetFileList, ReaderFollowsWriterExactly)
{
    // the data after the list must still line up (the old code wrote a 32 bit flag
    // and read an 8 bit one, shifting everything after it)
    std::vector<FileListEntry> a;
    a.push_back(Entry("a.wad", Blob(10, 1)));
    a.push_back(Entry("b.wad", Blob(20, 2)));
    uint8_t buf[4096] = {};
    lnet::BitStream w(buf, sizeof(buf));
    WriteFileList(w, a);
    w.writeString("MAP01");
    lnet::BitStream r(buf, w.getNumBytes());
    std::vector<FileListEntry> b;
    ReadFileList(r, b);
    char tail[64];
    r.readString(tail, sizeof(tail));
    EXPECT_STREQ("MAP01", tail);
}

TEST(NetFileList, HostileListsAreHarmless)
{
    uint8_t buf[256] = {};
    lnet::BitStream w(buf, sizeof(buf));
    w.write((int32_t)0x7FFFFFF0); // absurd count
    lnet::BitStream r(buf, sizeof(buf));
    std::vector<FileListEntry> b;
    ReadFileList(r, b);
    EXPECT_TRUE(b.empty());

    uint8_t buf2[256] = {};
    lnet::BitStream w2(buf2, sizeof(buf2));
    w2.write((int32_t)1);
    w2.write((uint8_t)1);
    w2.writeString("../../etc/evil.wad");
    w2.write((int32_t)-5);
    uint8_t m[16] = {};
    w2.write(16, m);
    lnet::BitStream r2(buf2, w2.getNumBytes());
    ReadFileList(r2, b);
    ASSERT_EQ(1u, b.size());
    EXPECT_EQ("evil.wad", b[0].name); // directory stripped
    EXPECT_EQ(0u, b[0].size);         // negative size clamped
}

TEST(NetFileList, ACutOffListIsRejected)
{
    uint8_t buf[64] = {};
    lnet::BitStream w(buf, sizeof(buf));
    w.write((int32_t)1);
    w.write((uint8_t)1);
    w.write((uint8_t)'a'); // name with no NUL, and no size or md5
    size_t n = (w.getBitPosition() + 7) / 8;
    lnet::BitStream r(buf, n);
    std::vector<FileListEntry> b;
    b.push_back(FileListEntry());
    EXPECT_FALSE(ReadFileList(r, b));
    EXPECT_TRUE(b.empty());

    lnet::BitStream w2(buf, sizeof(buf));
    w2.write((int32_t)1);
    w2.write((uint8_t)1);
    w2.writeString("a.wad"); // size and md5 never arrive
    n = (w2.getBitPosition() + 7) / 8;
    lnet::BitStream r2(buf, n);
    EXPECT_FALSE(ReadFileList(r2, b));
    EXPECT_TRUE(b.empty());
}

TEST_F(NetFileTransfer, DownloadsAMissingWad)
{
    std::string iwad = Blob(3000, 1), mod = Blob(12345, 2);
    senv.Load(root + "/server/doom2.wad", iwad);
    senv.Load(root + "/server/mod.wad", mod);
    Spit(root + "/server/mod.wad", mod);
    cenv.Load(root + "/clientdata/doom2.wad", iwad); // the client has the IWAD

    std::vector<FileListEntry> list;
    list.push_back(Entry("doom2.wad", iwad));
    list.push_back(Entry("mod.wad", mod));
    client->SetNeed(list);

    std::string err;
    ASSERT_EQ(NF_WAIT, client->Check(&conn, true, err)) << err;
    EXPECT_TRUE(client->Downloading());
    EXPECT_EQ(FS_OPEN, client->Status(0));
    EXPECT_EQ(FS_REQUESTED, client->Status(1));

    ASSERT_EQ(NF_READY, Pump(err)) << err;
    EXPECT_FALSE(client->Downloading());
    EXPECT_EQ(mod, Slurp("DOWNLOAD/mod.wad")); // byte for byte
    ASSERT_TRUE(client->Load(err)) << err;
    ASSERT_EQ(1u, cenv.added.size());          // only the file we lacked
    EXPECT_EQ("DOWNLOAD/mod.wad", cenv.added[0]);
}

TEST_F(NetFileTransfer, NothingToDoWhenEverythingIsLoaded)
{
    std::string iwad = Blob(500, 1);
    cenv.Load("/x/DOOM2.WAD", iwad); // name compare ignores case and directory
    std::vector<FileListEntry> list;
    list.push_back(Entry("doom2.wad", iwad));
    client->SetNeed(list);
    std::string err;
    EXPECT_EQ(NF_READY, client->Check(&conn, true, err));
    EXPECT_TRUE(cenv.out.empty());
}

TEST_F(NetFileTransfer, SameNameDifferentMd5IsNotTheSameFile)
{
    std::string mine = Blob(500, 1), theirs = Blob(500, 9);
    cenv.Load("/x/mod.wad", mine);
    std::vector<FileListEntry> list;
    list.push_back(Entry("mod.wad", theirs));
    client->SetNeed(list);
    std::string err;
    EXPECT_EQ(NF_FAILED, client->Check(&conn, false, err)); // 1x: FS_MD5SUMBAD, no download
    EXPECT_NE(std::string::npos, err.find("not found"));
}

TEST_F(NetFileTransfer, RefusesWhenDownloadsAreOff)
{
    std::string mod = Blob(500, 3);
    std::vector<FileListEntry> list;
    list.push_back(Entry("mod.wad", mod));
    client->SetNeed(list);
    std::string err;
    EXPECT_EQ(NF_FAILED, client->Check(&conn, false, err));
    EXPECT_NE(std::string::npos, err.find("you should have these files"));
    EXPECT_NE(std::string::npos, err.find("\"mod.wad\" not found"));
    EXPECT_TRUE(cenv.out.empty());     // nothing was asked for
    EXPECT_FALSE(client->Downloading());
}

TEST_F(NetFileTransfer, ServerCanRefuse)
{
    std::string mod = Blob(500, 3);
    Spit(root + "/server/mod.wad", mod);
    std::vector<FileListEntry> list;
    list.push_back(Entry("mod.wad", mod));
    client->SetNeed(list);
    std::string err;
    ASSERT_EQ(NF_WAIT, client->Check(&conn, true, err));
    EXPECT_EQ(NF_WAIT, Pump(err, false)); // sv_download_files 0: nothing comes
    EXPECT_EQ(0u, server->Queued(&conn));
    EXPECT_NE(std::string::npos, senv.printed.back().find("Blocked"));
    EXPECT_FALSE(client->Load(err)); // and the client cannot load a file it never got
}

TEST_F(NetFileTransfer, ServerOnlySendsAllowedFiles)
{
    Spit(root + "/server/secret.exe", "MZ");
    Spit(root + "/server/ok.wad", "WAD");
    mkdir((root + "/server/sub").c_str(), 0755);
    Spit(root + "/server/sub/hidden.wad", "WAD");
    Spit(root + "/outside.wad", "WAD");

    const char *names[] = {"secret.exe", "../outside.wad", "/etc/passwd", "sub/hidden.wad",
                           "missing.wad", "ok.wad"};
    std::vector<std::string> n(names, names + 6);
    std::vector<bool> want(6, true);
    // build the packet by hand: the encoder would strip the paths (what a good client does)
    std::vector<uint8_t> raw;
    for (size_t i = 0; i < n.size(); i++)
    {
        raw.push_back((uint8_t)i);
        raw.insert(raw.end(), n[i].begin(), n[i].end());
        raw.push_back(0);
    }
    raw.push_back(REQUEST_END);
    server->Request(&conn, true, &raw[0], raw.size());
    // paths are reduced to their names, so "../outside.wad" asks for "outside.wad" in the
    // data dir (not there), "sub/hidden.wad" for "hidden.wad" (not there); .exe is refused
    EXPECT_EQ(1u, server->Queued(&conn)); // only ok.wad
}

TEST_F(NetFileTransfer, ServerServesLoadedFilesByName)
{
    // a loaded file outside the data directory (e.g. the IWAD) may be sent
    std::string data = Blob(2500, 4);
    Spit(root + "/elsewhere.wad", data);
    senv.Load(root + "/elsewhere.wad", data);
    std::vector<FileListEntry> list;
    list.push_back(Entry("elsewhere.wad", data));
    client->SetNeed(list);
    std::string err;
    ASSERT_EQ(NF_WAIT, client->Check(&conn, true, err));
    EXPECT_EQ(NF_READY, Pump(err)) << err;
    EXPECT_EQ(data, Slurp("DOWNLOAD/elsewhere.wad"));
}

TEST_F(NetFileTransfer, WrongContentIsDetectedAndRemoved)
{
    std::string advertised = Blob(3000, 1), actual = Blob(3000, 2);
    Spit(root + "/server/mod.wad", actual);
    std::vector<FileListEntry> list;
    list.push_back(Entry("mod.wad", advertised));
    client->SetNeed(list);
    std::string err;
    ASSERT_EQ(NF_WAIT, client->Check(&conn, true, err));
    EXPECT_EQ(NF_FAILED, Pump(err));
    EXPECT_NE(std::string::npos, err.find("wrong md5sum"));
    EXPECT_NE(0, access("DOWNLOAD/mod.wad", F_OK)); // bad file deleted
}

TEST_F(NetFileTransfer, AbortDeletesPartialDownload)
{
    std::string mod = Blob(10000, 5);
    Spit(root + "/server/mod.wad", mod);
    std::vector<FileListEntry> list;
    list.push_back(Entry("mod.wad", mod));
    client->SetNeed(list);
    std::string err;
    ASSERT_EQ(NF_WAIT, client->Check(&conn, true, err));
    // deliver the request, send only the first batch of fragments
    std::vector<uint8_t> p = cenv.out.front();
    cenv.out.pop_front();
    server->Request(&conn, true, &p[1], p.size() - 1);
    server->fragments_per_tick = 2;
    server->Tick();
    while (!senv.out.empty())
    {
        std::vector<uint8_t> f = senv.out.front();
        senv.out.pop_front();
        EXPECT_EQ(NF_WAIT, client->Fragment(&f[1], f.size() - 1, err));
    }
    EXPECT_EQ(0, access("DOWNLOAD/mod.wad", F_OK)); // partial file exists...
    client->Abort();                                // ...connection lost
    EXPECT_NE(0, access("DOWNLOAD/mod.wad", F_OK));
    server->Abort(&conn);
    EXPECT_EQ(0u, server->Queued(&conn));
}

TEST_F(NetFileTransfer, DiskSpaceAndSizeLimits)
{
    std::string mod = Blob(4000, 5);
    std::vector<FileListEntry> list;
    list.push_back(Entry("mod.wad", mod));
    client->SetNeed(list);
    std::string err;
    cenv.freespace = 100;
    EXPECT_EQ(NF_FAILED, client->Check(&conn, true, err));
    EXPECT_NE(std::string::npos, err.find("disk space"));

    list[0].downloadable = false;
    client->SetNeed(list);
    cenv.freespace = 1 << 30;
    EXPECT_EQ(NF_FAILED, client->Check(&conn, true, err));
    EXPECT_NE(std::string::npos, err.find("cannot send"));

    list[0].downloadable = true;
    list[0].size = MAX_FILE_BYTES + 1;
    client->SetNeed(list);
    EXPECT_EQ(NF_FAILED, client->Check(&conn, true, err));
}

TEST_F(NetFileTransfer, ManyFilesNeedSeveralRequestPackets)
{
    std::vector<FileListEntry> list;
    std::vector<std::string> data;
    for (int i = 0; i < 12; i++)
    {
        std::string name = std::string(30, 'a' + i) + ".wad"; // long names: > 1 request packet
        data.push_back(Blob(1500 + i, i));
        Spit(root + "/server/" + name, data.back());
        list.push_back(Entry(name, data.back()));
    }
    client->SetNeed(list);
    std::string err;
    ASSERT_EQ(NF_WAIT, client->Check(&conn, true, err));
    EXPECT_GT(cenv.out.size(), 1u);
    ASSERT_EQ(NF_READY, Pump(err)) << err;
    ASSERT_TRUE(client->Load(err)) << err;
    ASSERT_EQ(12u, cenv.added.size());
    for (int i = 0; i < 12; i++)
        EXPECT_EQ(data[i], Slurp(cenv.added[i])); // loaded in server order, all intact
}

TEST_F(NetFileTransfer, HostileFragmentsAreRejected)
{
    std::string mod = Blob(3000, 5);
    std::vector<FileListEntry> list;
    list.push_back(Entry("mod.wad", mod));
    client->SetNeed(list);
    std::string err;
    ASSERT_EQ(NF_WAIT, client->Check(&conn, true, err));

    uint8_t d[8] = {1, 2, 3, 4, 5, 6, 7, 8}, b[64];
    size_t n = EncodeFragment(5, 0, false, d, 8, b, sizeof(b)); // file id 5 does not exist
    EXPECT_EQ(NF_FAILED, client->Fragment(b, n, err));

    ASSERT_EQ(NF_WAIT, client->Check(&conn, true, err));
    n = EncodeFragment(0, 0, true, d, 8, b, sizeof(b)); // claims the whole file is 8 bytes
    EXPECT_EQ(NF_READY == client->Fragment(b, n, err), false);
    EXPECT_NE(0, access("DOWNLOAD/mod.wad", F_OK)); // md5 mismatch removed it

    EXPECT_EQ(NF_WAIT, client->Fragment(b, 3, err)); // not downloading any more: ignored
}

TEST_F(NetFileTransfer, StrayFragmentWhenNotDownloadingIsIgnored)
{
    uint8_t d[4] = {1, 2, 3, 4}, b[64];
    size_t n = EncodeFragment(0, 0, true, d, 4, b, sizeof(b));
    std::string err;
    EXPECT_EQ(NF_WAIT, client->Fragment(b, n, err)); // 1x "Received a file not requested"
    EXPECT_NE(0, access("DOWNLOAD", F_OK));
}

TEST_F(NetFileTransfer, TwoClientsGetTheirOwnFiles)
{
    std::string a = Blob(3000, 1), b = Blob(3000, 2);
    Spit(root + "/server/a.wad", a);
    Spit(root + "/server/b.wad", b);
    int c1, c2;
    std::vector<FileListEntry> la, lb;
    la.push_back(Entry("a.wad", a));
    lb.push_back(Entry("b.wad", b));
    uint8_t ra[64], rb[64];
    std::vector<bool> w(1, true);
    size_t next = 0, na, nb;
    std::vector<std::string> na_(1, "a.wad"), nb_(1, "b.wad");
    na = EncodeRequests(na_, w, &next, ra, sizeof(ra));
    next = 0;
    nb = EncodeRequests(nb_, w, &next, rb, sizeof(rb));
    server->Request(&c1, true, ra, na);
    server->Request(&c2, true, rb, nb);
    EXPECT_EQ(1u, server->Queued(&c1));
    EXPECT_EQ(1u, server->Queued(&c2));
    server->Abort(&c1);
    EXPECT_EQ(0u, server->Queued(&c1));
    EXPECT_EQ(1u, server->Queued(&c2));
}


//---------------------------------------------------------------------------
// Savegame download (task #19).  1x: d_clisrv.c:4470-4540 (join decision), 2338-2376
// (SV_Send_SaveGame), d_netfil.c:329-352 (CL_Prepare_download_savegame).
//---------------------------------------------------------------------------
TEST(JoinDecision, MatchesOneX)
{
    // not in a level: everybody just joins
    EXPECT_EQ(JOIN_NORMAL, ChooseJoinCommand(false, true, true));
    EXPECT_EQ(JOIN_NORMAL, ChooseJoinCommand(false, false, false));
    // level running: download only when both sides allow it, else wait for the next game
    EXPECT_EQ(JOIN_DOWNLOAD_SAVEGAME, ChooseJoinCommand(true, true, true));
    EXPECT_EQ(JOIN_WAIT_GAME_START, ChooseJoinCommand(true, false, true));
    EXPECT_EQ(JOIN_WAIT_GAME_START, ChooseJoinCommand(true, true, false));
    EXPECT_EQ(JOIN_WAIT_GAME_START, ChooseJoinCommand(true, false, false));
}

TEST_F(NetFileTransfer, SavegameArrivesIntact)
{
    std::vector<uint8_t> save(250000);
    for (size_t i = 0; i < save.size(); i++)
        save[i] = (uint8_t)(i * 13 + (i >> 9));
    client->BeginSavegame();
    EXPECT_TRUE(client->SavegameWanted());
    ASSERT_TRUE(server->QueueData(&conn, SAVEGAME_FILEID, save));
    std::string err;
    EXPECT_EQ(NF_READY, Pump(err)) << err;
    EXPECT_TRUE(client->SavegameReady());
    EXPECT_FALSE(client->SavegameWanted());
    EXPECT_EQ(save, client->Savegame());
    EXPECT_TRUE(cenv.added.empty()); // nothing written to disk or loaded as a file
    EXPECT_NE(0, access("DOWNLOAD", F_OK));
}

TEST_F(NetFileTransfer, SavegameAndFilesTogether)
{
    std::string mod = Blob(9000, 7);
    Spit(root + "/server/mod.wad", mod);
    std::vector<FileListEntry> list;
    list.push_back(Entry("mod.wad", mod));
    client->SetNeed(list);
    std::vector<uint8_t> save(30000, 0x5A);
    for (size_t i = 0; i < save.size(); i += 7)
        save[i] = (uint8_t)i;
    client->BeginSavegame();
    std::string err;
    ASSERT_EQ(NF_WAIT, client->Check(&conn, true, err));
    // the savegame is queued before the file request is even read
    ASSERT_TRUE(server->QueueData(&conn, SAVEGAME_FILEID, save));
    EXPECT_EQ(NF_READY, Pump(err)) << err;
    EXPECT_EQ(save, client->Savegame());
    EXPECT_EQ(mod, Slurp("DOWNLOAD/mod.wad"));
    ASSERT_TRUE(client->Load(err)) << err;
    EXPECT_EQ(1u, cenv.added.size());
}

TEST_F(NetFileTransfer, FilesFinishingFirstStillWaitForTheSavegame)
{
    std::string mod = Blob(2500, 7);
    Spit(root + "/server/mod.wad", mod);
    std::vector<FileListEntry> list;
    list.push_back(Entry("mod.wad", mod));
    client->SetNeed(list);
    client->BeginSavegame();
    std::string err;
    ASSERT_EQ(NF_WAIT, client->Check(&conn, true, err));
    EXPECT_EQ(NF_WAIT, Pump(err)); // file done, savegame never queued
    EXPECT_FALSE(client->SavegameReady());
    EXPECT_TRUE(client->SavegameWanted());
    std::vector<uint8_t> save(10, 1);
    ASSERT_TRUE(server->QueueData(&conn, SAVEGAME_FILEID, save));
    EXPECT_EQ(NF_READY, Pump(err));
    EXPECT_TRUE(client->SavegameReady());
}

TEST_F(NetFileTransfer, UnrequestedSavegameIsIgnored)
{
    std::vector<uint8_t> save(5000, 3);
    ASSERT_TRUE(server->QueueData(&conn, SAVEGAME_FILEID, save));
    std::string err;
    EXPECT_EQ(NF_WAIT, Pump(err));
    EXPECT_FALSE(client->SavegameReady());
    EXPECT_TRUE(client->Savegame().empty());
}

TEST_F(NetFileTransfer, SavegameLimitsAndCancel)
{
    std::vector<uint8_t> huge(MAX_SAVEGAME_BYTES + 1);
    EXPECT_FALSE(server->QueueData(&conn, SAVEGAME_FILEID, huge)); // server refuses to send it

    client->BeginSavegame();
    uint8_t d[8] = {}, b[64];
    std::string err;
    size_t n = EncodeFragment(SAVEGAME_FILEID, MAX_SAVEGAME_BYTES, true, d, 8, b, sizeof(b));
    EXPECT_EQ(NF_FAILED, client->Fragment(b, n, err)); // a hostile server cannot make us allocate
    EXPECT_FALSE(client->SavegameWanted());

    client->BeginSavegame();
    n = EncodeFragment(SAVEGAME_FILEID, 0, false, d, 8, b, sizeof(b));
    EXPECT_EQ(NF_WAIT, client->Fragment(b, n, err));
    client->CancelSavegame();                          // 1x CL_Cancel_download_savegame
    EXPECT_FALSE(client->SavegameWanted());
    EXPECT_TRUE(client->Savegame().empty());
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

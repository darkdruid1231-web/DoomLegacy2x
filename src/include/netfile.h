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
/// \brief Network file transfer rules (pure, no engine state), after Doom Legacy 1.48.18
/// legacy_one/trunk/src/d_netfil.c and d_clisrv.h (PT_REQUESTFILE, PT_FILEFRAGMENT).

#ifndef NETFILE_H
#define NETFILE_H

#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>

namespace netfile
{

enum
{
    MAX_NETBYTE_LEN = 256,       ///< request packet payload (d_clisrv.h:522)
    FRAGMENT_END = 0x80000000u,  ///< flag in position of the last fragment (d_netfil.c:875)
    FRAGMENT_HEADER = 7,         ///< fileid(1) + position(4) + size(2) on our wire
    REQUEST_END = 0xFF,          ///< terminates a request list (d_netfil.c:466)
    MAX_FILEID = 0xFE,
    MAX_FILE_BYTES = 256u * 1024u * 1024u, ///< 2x: refuse files above this (1x has no limit)
    SAVEGAME_FILEID = 0xFF,      ///< fragment file id of a savegame (1x SAVEGAME_FILEID is 0)
    MAX_SAVEGAME_BYTES = 64u * 1024u * 1024u, ///< 2x limit (1x SAVEBUF_OVERFLOW_LENGTH)
};

/// What a server tells a newly connected client to do (1x d_clisrv.c:4470-4505).
enum JoinCommand
{
    JOIN_NORMAL,            ///< the game is not running: just join
    JOIN_DOWNLOAD_SAVEGAME, ///< join a running level by loading the server's savegame
    JOIN_WAIT_GAME_START,   ///< a level is running and no savegame: wait for the next game
};

/// level_running: the server is in a level.  1x also requires the byte order of both machines
/// to match (savegames are native endian there); 2x archives are always little endian, so
/// that test is gone.
JoinCommand ChooseJoinCommand(bool level_running, bool client_accepts_savegame,
                              bool server_allows_savegame);

/// Status of a file the server says we need (1x filestatus_e).
enum FileStatus
{
    FS_NOTFOUND,
    FS_FOUND,
    FS_MD5SUMBAD,
    FS_REQUESTED,
    FS_DOWNLOADING,
    FS_OPEN,
    FS_SECURITY,
};

/// Strip everything up to the last '\\', ':' or '/' (d_netfil.c nameonly).
std::string NameOnly(const std::string &s);

/// How a name is searched (d_netfil.c file_searchpath).
enum PathKind
{
    PATH_SIMPLE,           ///< plain file name, searched in the wad dirs
    PATH_ABSOLUTE,         ///< starts with / \ or has "x:"
    PATH_RELATIVE_BLANK,   ///< starts with ".."
    PATH_RELATIVE_DEFAULT, ///< contains : / \ ~ or ".."
};
PathKind ClassifyPath(const std::string &filename);

/// A server may only send simple names with extension wad, deh, bex, zip or pk3
/// (1x findfile net_secure; 1x checks the last three characters only, 2x requires the dot,
/// and adds pk3 which 2x can load).
bool NetSecureAllowed(const std::string &filename);

/// Client side status of one wanted file: loaded/found with same md5, found with other md5, absent.
FileStatus StatusFromSearch(bool found, bool md5_known, bool md5_equal);

/// One-line text per missing file, 1x Send_RequestFile -nodownload message.
std::string MissingFilesMessage(const std::vector<std::string> &names,
                                const std::vector<FileStatus> &status,
                                const std::vector<std::string> &md5hex);

/// Hex form of a 16 byte sum.
std::string Md5Hex(const uint8_t md5[16]);

//--- PT_REQUESTFILE ---------------------------------------------------------

struct Request
{
    uint8_t fileid;
    std::string name; ///< name only
};

/// Encode requests starting at index *next; stops when the packet would overflow
/// (d_netfil.c:441).  Names are reduced with NameOnly.  Returns bytes written and advances
/// *next.  Always writes the terminator.
size_t EncodeRequests(const std::vector<std::string> &names, const std::vector<bool> &wanted,
                      size_t *next, uint8_t *out, size_t outsize);

/// Decode a request list.  Bounds checked: a missing 0-terminator or missing end marker
/// makes it fail.  Names are reduced with NameOnly.
bool DecodeRequests(const uint8_t *data, size_t len, std::vector<Request> &out);

//--- PT_FILEFRAGMENT --------------------------------------------------------

struct Fragment
{
    uint8_t fileid;
    uint32_t position;
    bool last;
    uint16_t size;
    const uint8_t *data; ///< points into the decoded buffer
};

size_t EncodeFragment(uint8_t fileid, uint32_t position, bool last, const uint8_t *data,
                      uint16_t size, uint8_t *out, size_t outsize);
bool DecodeFragment(const uint8_t *buf, size_t len, Fragment &f);

/// Tracks one incoming file (d_netfil.c Got_Filetxpak).
class Receiver
{
  public:
    Receiver(uint32_t maxbytes = MAX_FILE_BYTES) : max(maxbytes) {}

    /// Accept a fragment.  Returns false (reject) if it lies outside the size limit or
    /// contradicts a known total size.  *done is set once everything has arrived.
    bool Add(const Fragment &f, bool *done);

    uint32_t received = 0;
    uint32_t totalsize = 0;
    bool total_known = false;

  private:
    uint32_t max;
};

} // namespace netfile

#endif

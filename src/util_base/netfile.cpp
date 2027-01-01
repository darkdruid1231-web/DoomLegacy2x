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
/// \brief Network file transfer rules (see netfile.h).

#include "netfile.h"

#include <string.h>

#include "safe/cstr.h"

namespace netfile
{

std::string NameOnly(const std::string &s)
{
    size_t p = s.find_last_of("\\:/");
    return p == std::string::npos ? s : s.substr(p + 1);
}

PathKind ClassifyPath(const std::string &f)
{
    // d_netfil.c file_searchpath
    if (!f.empty() && (f[0] == '/' || f[0] == '\\'))
        return PATH_ABSOLUTE;
    if (f.size() > 1 && f[1] == ':')
        return PATH_ABSOLUTE;
    if (f.size() > 1 && f[0] == '.' && f[1] == '.')
        return PATH_RELATIVE_BLANK;
    if (f.find_first_of(":/\\~") != std::string::npos)
        return PATH_RELATIVE_DEFAULT;
    if (f.find("..") != std::string::npos)
        return PATH_RELATIVE_DEFAULT;
    return PATH_SIMPLE;
}

bool NetSecureAllowed(const std::string &f)
{
    if (f.empty() || ClassifyPath(f) != PATH_SIMPLE)
        return false;
    size_t dot = f.rfind('.');
    if (dot == std::string::npos || dot == 0)
        return false;
    const char *e = f.c_str() + dot + 1;
    return !safe::strcasecmp(e, "wad") || !safe::strcasecmp(e, "deh") || !safe::strcasecmp(e, "bex") ||
           !safe::strcasecmp(e, "zip") || !safe::strcasecmp(e, "pk3");
}

JoinCommand ChooseJoinCommand(bool level_running, bool client_ok, bool server_ok)
{
    if (!level_running)
        return JOIN_NORMAL;
    return (client_ok && server_ok) ? JOIN_DOWNLOAD_SAVEGAME : JOIN_WAIT_GAME_START;
}

FileStatus StatusFromSearch(bool found, bool md5_known, bool md5_equal)
{
    if (!found)
        return FS_NOTFOUND;
    if (md5_known && !md5_equal)
        return FS_MD5SUMBAD;
    return FS_FOUND;
}

std::string Md5Hex(const uint8_t md5[16])
{
    static const char *hx = "0123456789abcdef";
    std::string s;
    for (int i = 0; i < 16; i++)
    {
        s += hx[md5[i] >> 4];
        s += hx[md5[i] & 15];
    }
    return s;
}

std::string MissingFilesMessage(const std::vector<std::string> &names,
                                const std::vector<FileStatus> &status,
                                const std::vector<std::string> &md5hex)
{
    std::string s;
    for (size_t i = 0; i < names.size() && i < status.size(); i++)
    {
        if (status[i] == FS_FOUND)
            continue;
        if (s.size() > 1024 - 80) // d_netfil.c:386
            break;
        s += "  \"" + names[i] + "\"";
        switch (status[i])
        {
        case FS_NOTFOUND:
            s += " not found";
            break;
        case FS_MD5SUMBAD:
            s += " has wrong md5sum, needs: ";
            if (i < md5hex.size())
                s += md5hex[i];
            break;
        case FS_OPEN:
            s += " found, ok";
            break;
        default:
            s += " unknown reason";
            break;
        }
        s += "\n";
    }
    return s;
}

size_t EncodeRequests(const std::vector<std::string> &names, const std::vector<bool> &wanted,
                      size_t *next, uint8_t *out, size_t outsize)
{
    size_t n = 0, bcnt = 0;
    if (outsize < 1)
        return 0;
    for (; *next < names.size(); (*next)++)
    {
        size_t i = *next;
        if (i >= wanted.size() || !wanted[i] || i > MAX_FILEID)
            continue;
        std::string nm = NameOnly(names[i]);
        // d_netfil.c:441 nxt_bcnt > MAX_NETBYTE_LEN-1
        size_t nxt = bcnt + nm.size() + 1;
        if (nxt > MAX_NETBYTE_LEN - 1 || n + 2 + nm.size() + 1 > outsize)
            break;
        bcnt = nxt;
        out[n++] = (uint8_t)i;
        safe::copy(out + n, outsize - n, nm.c_str(), nm.size() + 1, nm.size() + 1);
        n += nm.size() + 1;
    }
    out[n++] = REQUEST_END;
    return n;
}

bool DecodeRequests(const uint8_t *d, size_t len, std::vector<Request> &out)
{
    size_t p = 0;
    out.clear();
    while (p < len)
    {
        uint8_t id = d[p++];
        if (id == REQUEST_END)
            return true;
        const uint8_t *z = (const uint8_t *)memchr(d + p, 0, len - p);
        if (!z)
            return false; // no 0 terminator inside the packet
        Request r;
        r.fileid = id;
        r.name = NameOnly(std::string((const char *)d + p, z - (d + p)));
        p = z - d + 1;
        out.push_back(r);
        if (out.size() > MAX_FILEID + 1u)
            return false;
    }
    return false; // end marker missing
}

size_t EncodeFragment(uint8_t fileid, uint32_t position, bool last, const uint8_t *data,
                      uint16_t size, uint8_t *out, size_t outsize)
{
    if (outsize < FRAGMENT_HEADER + (size_t)size || position & FRAGMENT_END)
        return 0;
    uint32_t pos = position | (last ? FRAGMENT_END : 0);
    out[0] = fileid;
    for (int i = 0; i < 4; i++)
        out[1 + i] = pos >> (8 * i);
    out[5] = size & 0xFF;
    out[6] = size >> 8;
    if (size)
        safe::copy(out + FRAGMENT_HEADER, outsize - FRAGMENT_HEADER, data, size, size);
    return FRAGMENT_HEADER + size;
}

bool DecodeFragment(const uint8_t *b, size_t len, Fragment &f)
{
    if (len < FRAGMENT_HEADER)
        return false;
    uint32_t pos = b[1] | (b[2] << 8) | (b[3] << 16) | ((uint32_t)b[4] << 24);
    unsigned size = b[5] | (b[6] << 8);
    if (len - FRAGMENT_HEADER < size)
        return false; // claims more data than the packet holds
    f.fileid = b[0];
    f.last = (pos & FRAGMENT_END) != 0;
    f.position = pos & ~FRAGMENT_END;
    f.size = size;
    f.data = b + FRAGMENT_HEADER;
    return true;
}

bool Receiver::Add(const Fragment &f, bool *done)
{
    *done = false;
    uint64_t end = (uint64_t)f.position + f.size;
    if (end > max)
        return false;
    if (f.last)
    {
        // 1x: the end fragment fixes totalsize (d_netfil.c:966)
        if (total_known && totalsize != end)
            return false;
        totalsize = (uint32_t)end;
        total_known = true;
    }
    else if (total_known && end > totalsize)
        return false;
    received += f.size;
    *done = total_known && received == totalsize;
    return true;
}

} // namespace netfile

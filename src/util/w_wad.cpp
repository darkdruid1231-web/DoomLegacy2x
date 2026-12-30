// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: w_wad.cpp 504 2007-12-16 17:58:26Z smite-meister $
//
// Copyright (C) 1993-1996 by id Software, Inc.
// Copyright (C) 1998-2007 by DooM Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief FileCache: Container of VFiles

#include <string>
#include <vector>

#ifndef __WIN32__
#include <dirent.h>
#include <strings.h>
#include <unistd.h>
#endif

#include "doomdef.h"

#include "m_misc.h"
#include "vfile.h" // VFile class
#include "w_wad.h"
#include "wad.h"
#include "z_zone.h"
#include "interfaces/i_wad.h"

//====================================================================
// IWadRepository adapter - delegates to the global FileCache
//====================================================================

/// \brief Adapter that implements IWadRepository by delegating to the global fc.
/// \details This allows production code to use IWadRepository pointers while
///         still accessing the real FileCache. In tests, MockWadRepository
///         can be injected instead.
class WadRepositoryAdapter : public IWadRepository {
public:
    int findLump(const char* name) const override {
        return fc.FindNumForName(name);
    }

    bool readLump(int lumpnum, void* dest) const override {
        return fc.ReadLump(lumpnum, dest) > 0;
    }

    int getLumpSize(int lumpnum) const override {
        return fc.LumpLength(lumpnum);
    }

    bool lumpExists(const char* name) const override {
        return fc.FindNumForName(name) != -1;
    }
};

// Global adapter instance
static WadRepositoryAdapter s_wadAdapter;

/// \brief Get the global IWadRepository instance.
/// \details Returns an adapter pointing to the global FileCache.
///         Production code should use this instead of directly accessing fc.
IWadRepository* GetGlobalWadRepository() {
    return &s_wadAdapter;
}

//====================================================================
// FileCache class implementation
//
// this replaces all W_* functions of old Doom code. W_* -> fc.*
//====================================================================

FileCache fc;

// destroys (closes) all open VFiles
// If not done on a Mac then open wad files
// can prevent removable media they are on from
// being ejected
bool FileCache::closed = false;

FileCache::~FileCache()
{
    closed = true;
    for (int i = vfiles.size() - 1; i >= 0; i--)
    {
        delete vfiles[i];
    }
    vfiles.clear();
    return;
}

//======================
// opening wad files
//======================

void FileCache::SetPath(const char *p)
{
    datapath = p;
}

void FileCache::AddSearchPath(const char *p)
{
    morepaths.push_back(p);
}

// Not like libc access(). If file exists, returns the path+filename where it was found, otherwise
// NULL.
const char *FileCache::Access(const char *f)
{
    if (!access(f, F_OK))
        return f; // first try the current dir

    static string n; // needs to be static so that our return value stays valid
    n.assign(datapath);
    n.push_back('/');
    n.append(f);

    if (!access(n.c_str(), F_OK))
        return n.c_str();

    for (size_t i = 0; i < morepaths.size(); i++)
    {
        n = morepaths[i] + "/" + f;
        if (!access(n.c_str(), F_OK))
            return n.c_str();
    }

    return NULL;
}

string FileCache::FindAnyCase(const char *f)
{
    if (const char *found = Access(f))
        return found;

    std::vector<string> dirs(1, datapath);
    dirs.insert(dirs.end(), morepaths.begin(), morepaths.end());
    for (const string &dir : dirs)
        if (DIR *d = opendir(dir.c_str()))
        {
            string found;
            while (struct dirent *e = readdir(d))
                if (!strcasecmp(e->d_name, f))
                    found = dir + "/" + e->d_name;
            closedir(d);
            if (!found.empty())
                return found;
        }
    return "";
}

// Pass a null terminated list of files to use.
// All files are optional, but at least one file must be found.
// The name searcher looks backwards, so a later file does override all earlier ones.
// Also adds GWA files if they exist.
bool FileCache::InitMultipleFiles(const char *const *filenames)
{
    CONS_Printf("Loading resource files...\n");
    bool result = true;

    for (; *filenames != NULL; filenames++)
    {
        const char *curfile = *filenames;
        if (AddFile(curfile) == -1)
            result = false;

        // try finding corresponding GWA file (GL-nodes data)
        string gwafile(curfile);
        // Try lower case.
        gwafile.replace(gwafile.length() - 3, 3, "gwa");
        if (AddFile(gwafile.c_str(), true) == -1)
        {
            // not found, try upper case
            gwafile.replace(gwafile.length() - 3, 3, "GWA");
            if (AddFile(gwafile.c_str(), true) == -1)
            {
                // CONS_Printf(" No GL information for file %s.\n", curfile);
                continue; // not found
            }
        }

        if (devparm)
            CONS_Printf(" Added GL information from file %s.\n", gwafile.c_str());
    }

    if (vfiles.size() == 0)
        I_Error("FileCache::InitMultipleFiles: no files found");

    // result = false : at least one file was missing
    return result;
}

// Loads a wad file into memory, adds it into vfiles vector.
// returns the number of the wadfile (0 is the first one)
// or -1 in the case of error
// Files with a .wad extension are idlink files with multiple lumps.
// Other files are single lumps with the base filename for the lump name.
// Lump names can appear multiple times.
int FileCache::AddFile(const char *fname, bool silent)
{
    int nfiles = vfiles.size();

    if (nfiles >= MAX_WADFILES)
    {
        CONS_Printf(" Maximum number of resource files reached\n");
        return -1;
    }

    const char *name = Access(fname);

    if (!name && !silent)
    {
        CONS_Printf(
            " FileCache::AddFile: Can't access file %s (path %s)\n", fname, datapath.c_str());
        return -1;
    }

    VFile *vf = NULL;
    int len = strlen(fname);
    bool ok = false;

    if (len >= 4)
    {
        if (!strcasecmp(&fname[len - 4], ".deh"))
        {
            // detect dehacked file with the "deh" extension
            vf = new Wad();
            ok = vf->Create(name, "DEHACKED");
            goto done;
        }
        else if (!strcasecmp(&fname[len - 4], ".lmp"))
        {
            // a single lump file
            const char *lname = FIL_StripPath(fname);
            char lumpname[9];
            strncpy(lumpname, lname, 8);
            lumpname[min(int(strlen(lname)) - 4, 8)] = '\0';
            vf = new Wad();
            ok = vf->Create(name, lumpname);
            goto done;
        }
    }

    if (fname[len - 1] == '/')
    {
        // directory
        vf = new VDir();
        ok = vf->Open(name);
    }
    else
    {
        union
        {
            char magic[5];
            int imagic;
        };
        // open the file to read the magic number
        FILE *str = fopen(name, "rb");
        if (!str)
            return -1;

        fread(magic, 4, 1, str);
        magic[4] = 0;

        // check file type
        if (imagic == *reinterpret_cast<const int *>("IWAD") ||
            imagic == *reinterpret_cast<const int *>("PWAD"))
        {
            vf = new Wad();
        }
        else if (imagic == *reinterpret_cast<const int *>("WAD2") ||
                 imagic == *reinterpret_cast<const int *>("WAD3"))
        {
            vf = new Wad3();
        }
        else if (imagic == *reinterpret_cast<const int *>("PACK"))
        {
            vf = new Pak();
        }
        else if (imagic == *reinterpret_cast<const int *>("PK\3\4"))
        {
            vf = new ZipFile(); // ZIP/PK3 file
        }
        else
        {
            CONS_Printf(" FileCache::AddFile: Unknown file signature '%.4s'\n", magic);
            fclose(str);
            return -1;
        }
        fclose(str);
        ok = vf->Open(name);
    }

done:

    if (ok)
    {
        vfiles.push_back(vf);
        // DEHACKED lumps are addressed by global lump number, so they can only be
        // loaded once the file is registered at index nfiles.
        if (Wad *w = dynamic_cast<Wad *>(vf))
            w->LoadDehackedLumps(nfiles);
        return nfiles;
    }

    delete vf;
    return -1;
}

//=============================
// basic info on open wadfiles
//=============================

const char *FileCache::Name(int i)
{
    return vfiles[i]->filename.c_str();
}

unsigned int FileCache::GetNumLumps(int filenum)
{
    return vfiles[filenum]->numitems;
}

//==============
//  searching
//==============

// Returns -1 if name not found.
// scanforward: this is normally always false, so external pwads take precedence.
int FileCache::FindNumForName(const char *name, bool scanforward)
{
    int i, n = vfiles.size();
    int res;

    if (!scanforward)
    {
        // scan wad files backwards so patch lump files take precedence
        for (i = n - 1; i >= 0; i--)
        {
            res = vfiles[i]->FindNumForName(name);
            // high word is the wad file number, low word the lump number
            if (res != -1)
                return ((i << 16) + res);
        }
    }
    else
    {
        // scan wad files forward, when original wad resources
        //  must take precedence
        for (i = 0; i < n; i++)
        {
            res = vfiles[i]->FindNumForName(name);
            if (res != -1)
                return ((i << 16) + res);
        }
    }
    // not found.
    return -1;
}

// Calls FindNumForName, but bombs out if not found.
int FileCache::GetNumForName(const char *name, bool scanforward)
{
    int i = FindNumForName(name, scanforward);
    if (i == -1)
        I_Error("FileCache::GetNumForName: %s not found!\n", name);

    return i;
}

// Same as the original, but checks in one wad only
// 'filenum' is a wad number (Used for sprites loading)
// 'startlump' is the lump number to start the search
int FileCache::FindNumForNameFile(const char *name, unsigned filenum, int startlump)
{
    // start at 'startlump', useful parameter when there are multiple
    // resources with the same name

    if (filenum >= vfiles.size())
        I_Error("FileCache::FindNumForNamePwad: %i >= numvfiles(%zu)\n", filenum, vfiles.size());

    int res = vfiles[filenum]->FindNumForName(name, startlump);

    if (res != -1)
        return ((filenum << 16) + res);

    // not found.
    return -1;
}

// Return the first lump in a file whose name starts with the given four bytes, also returns the
// full name of the lump.
int FileCache::FindPartialName(Uint32 iname, unsigned filenum, int startlump, const char **fullname)
{
    if (filenum >= vfiles.size())
        I_Error("FileCache::FindNumForNamePwad: %i >= numvfiles(%zu)\n", filenum, vfiles.size());

    return vfiles[filenum]->FindPartialName(iname, startlump, fullname);
}

//====================
// retrieve lump info
//====================

const char *FileCache::FindNameForNum(int lump)
{
    unsigned int file = lump >> 16;
    int item = lump & 0xffff;

    if (file >= vfiles.size())
        I_Error("FileCache::FindNameForNum: %i >= numvfiles(%zu)\n", file, vfiles.size());
    // cppcheck-suppress containerOutOfBounds -- I_Error does not return
    if (item >= vfiles[file]->numitems)
        // I_Error("FileCache::FindNameForNum: %i >= numitems", item);
        return NULL;

    return vfiles[file]->GetItemName(item);
}

// Returns the buffer size needed to load the given lump.
int FileCache::LumpLength(int lump)
{
    int item = lump & 0xffff;
    unsigned int file = lump >> 16;

    if (file >= vfiles.size())
        I_Error("FileCache::LumpLength: %i >= numvfiles(%zu)\n", file, vfiles.size());
    // cppcheck-suppress containerOutOfBounds -- I_Error does not return
    if (item >= vfiles[file]->numitems)
        I_Error("FileCache::LumpLength: %i >= numitems", item);

    // cppcheck-suppress containerOutOfBounds -- I_Error does not return
    return vfiles[file]->GetItemSize(item);
}

//================================
//    reading and caching
//================================

// read 'size' bytes of lump. If size == 0, read the entire lump
// sometimes just the header is needed
int FileCache::ReadLumpHeader(int lump, void *dest, unsigned size, unsigned offset)
{
    int item = lump & 0xffff;
    unsigned int file = lump >> 16;

    if (file >= vfiles.size())
        I_Error("FileCache::ReadLumpHeader: %i >= numvfiles(%zu)\n", file, vfiles.size());
    // cppcheck-suppress containerOutOfBounds -- I_Error does not return
    if (item >= vfiles[file]->numitems)
        I_Error("FileCache::ReadLumpHeader: %i >= numitems", item);

    // cppcheck-suppress containerOutOfBounds -- I_Error does not return
    return vfiles[file]->ReadItem(item, dest, size, offset);
}

// caches the given lump
void *FileCache::CacheLumpNum(int lump, int tag, bool add_NUL)
{
    int item = lump & 0xffff;
    unsigned int file = lump >> 16;

    if (file >= vfiles.size())
        I_Error("FileCache::CacheLumpNum: %i >= numvfiles(%zu)\n", file, vfiles.size());
    // cppcheck-suppress containerOutOfBounds -- I_Error does not return
    if (item >= vfiles[file]->numitems)
        I_Error("FileCache::CacheLumpNum: %i >= numitems", item);

    if (add_NUL)
    {
        int size = vfiles[file]->GetItemSize(item);
        char *p = (char *)Z_Malloc(size + 1, tag, NULL);
        vfiles[file]->ReadItem(item, p, size);
        p[size] = '\0';
        return p;
    }
    else
        return vfiles[file]->CacheItem(item, tag);
}

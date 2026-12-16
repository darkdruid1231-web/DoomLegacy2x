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
/// \brief Network file transfer: the client downloads missing files from the server.
/// After 1x d_netfil.c.  The rules live in netfile.h; this file does the file and packet work.

#ifndef N_NETFIL_H
#define N_NETFIL_H

#include <string>
#include <vector>
#include "netfile_core.h"
#include "doomtype.h"

class LConnection;
namespace lnet
{
class BitStream;
}

extern struct consvar_t cv_download_files;    ///< client: allowed to download (1x download_files)
extern struct consvar_t cv_sv_download_files; ///< server: serves files (1x sv_download_files)
extern struct consvar_t cv_download_savegame;    ///< client: accepts a savegame when joining a level
extern struct consvar_t cv_sv_download_savegame; ///< server: sends savegames to joining clients

void NetFile_Register();

//--- client ----------------------------------------------------------------

void NetFile_ClientClear();
/// Called when the server info has been read.
void NetFile_ClientSetNeed(const std::vector<netfile::FileListEntry> &files);

enum netfile_result_e
{
    NETFILE_READY,    ///< everything is present and loaded
    NETFILE_WAIT,     ///< requested, wait for NetFile_ClientFragment to finish them
    NETFILE_FAILED,   ///< cannot play: message in err
};

/// Check the server's file list against what we have (1x CL_CheckFiles + Send_RequestFile).
netfile_result_e NetFile_ClientCheck(LConnection *server, std::string &err);
/// A PT_FILEFRAGMENT arrived.  Returns NETFILE_READY after the last file, FAILED on error.
netfile_result_e NetFile_ClientFragment(lnet::BitStream *s, std::string &err);
/// Load the downloaded files into the file cache, in server order (1x CL_Load_ServerFiles).
bool NetFile_ClientLoad(std::string &err);
/// Connection lost: close and delete the partial files (1x Close_NetFile).
void NetFile_ClientAbort();
bool NetFile_ClientDownloading();

/// Expect a savegame from the server (1x CL_Prepare_download_savegame).
void NetFile_ClientBeginSavegame();
void NetFile_ClientCancelSavegame();
/// Copy of the received savegame, empty if there is none.
std::vector<uint8_t> NetFile_ClientTakeSavegame();

//--- server ----------------------------------------------------------------

/// A PT_REQUESTFILE arrived from this client.
void NetFile_ServerRequest(LConnection *c, lnet::BitStream *s);
/// Send some fragments to every client with a queue (call once per network update).
void NetFile_ServerTick();
/// Send a savegame (1x SV_Send_SaveGame).  False if refused (too big).
bool NetFile_ServerSendSavegame(LConnection *c, const std::vector<uint8_t> &data);
/// The connection went away.
void NetFile_ServerAbort(LConnection *c);

#endif

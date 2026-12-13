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
/// \brief Network repair: the server notices that a client's world differs and repairs it.
/// After 1x d_clisrv.c (consistency check, PT_REPAIR).  The rules are in netrepair.h.

#ifndef N_NETREPAIR_H
#define N_NETREPAIR_H

#include <stdint.h>
#include <stddef.h>

class LConnection;
namespace lnet
{
class BitStream;
}

extern struct consvar_t cv_netrepair;            ///< client: what repairs it accepts (1x netrepair)
extern struct consvar_t cv_sv_netrepair;         ///< server: how hard it tries (1x sv_netrepair)
extern struct consvar_t cv_sv_netrepair_enforce; ///< 2x: act on faults (see n_netrepair.cpp)

void NetRepair_Register();

/// World checksum of the local game (1x Consistency()).
int16_t NetRepair_Checksum();

/// Server: remember the checksum of the tic that has just run.
void NetRepair_ServerRecordTic(uint32_t tic);
/// Server: a client reported its checksum for a tic.
void NetRepair_ServerCheck(LConnection *c, uint32_t tic, int16_t checksum);
/// Server: forget a node (connection gone).
void NetRepair_ServerForget(LConnection *c);

/// A PKT_REPAIR arrived (stream is positioned after the packet type).
void NetRepair_Handle(LConnection *c, lnet::BitStream *s);

/// Client: the savegame requested for a repair has been loaded (or not).
void NetRepair_ClientSavegameDone(LConnection *c, bool ok);

#endif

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
/// \brief Network repair rules (pure, no engine state), after Doom Legacy 1.48.18
/// legacy_one/trunk/src/d_clisrv.c: consistency check (5615), fault escalation (4771),
/// repair messages (2436-2720) and player descriptors (1905-2330, d_clisrv.h:296-390).

#ifndef NETREPAIR_H
#define NETREPAIR_H

#include <stddef.h>
#include <stdint.h>
#include <vector>

namespace netrepair
{

/// cv_netrepair / cv_SV_netrepair values (d_clisrv.c:401)
enum Level
{
    LEVEL_NONE = 0,
    LEVEL_MINIMAL = 1,
    LEVEL_MEDIUM = 2,
    LEVEL_AGGRESSIVE = 3,
};
int ClampLevel(int v);

/// Faults a node may have before it is kicked (d_clisrv.c:406), by level.
int FatalLimit(int level);
/// Does the n-th fault (1 based) suggest a savegame?  (d_clisrv.c:407 consistency_sg_bit)
bool FaultSuggestsSavegame(int level, int fault_count);

/// The 16 bit world checksum sent with every client tic (d_clisrv.c:5615): the sum of the
/// players' mobj x (16.16 raw) plus the P_Random index, truncated to 16 bits each step.
int16_t Checksum(const int32_t *player_x, size_t count, int p_rand_index);

enum Action
{
    ACT_NONE,              ///< no action (intermission)
    ACT_REPAIR_PLAYER,     ///< cheap: this node's player, severity 2
    ACT_REPAIR_ALL,        ///< all players, severity 3
    ACT_SUGGEST_SAVEGAME,  ///< RQ_SUG_SAVEGAME
    ACT_KICK,              ///< too many faults
};

/// One node's fault counter (d_clisrv.c:294 consistency_faults, 4771, 4956).
class FaultTracker
{
  public:
    enum
    {
        FORGIVE_AFTER = 175 ///< matching tics in a row that forgive one fault (5 s)
    };
    /// A tic from this node matched the server: after enough of them the count falls.
    void Ok();
    /// A tic did not match (4771).  intermission: no repair then, joining players have no
    /// position yet, but the fault is still counted.
    Action Fault(int level, bool savegame_download_allowed, bool intermission);
    int count = 0;

    /// A repair went to the node at tic now.  Its reports are not looked at until it says it is
    /// done (Closed), or for limit tics if it never does.
    void RepairSent(uint32_t now, uint32_t limit)
    {
        busy_until = now + limit;
    }
    void Closed()
    {
        busy_until = 0;
    }
    bool Repairing(uint32_t now) const
    {
        return now < busy_until;
    }

  private:
    uint32_t busy_until = 0;
    int good = 0; ///< matching tics since the last fault
};

//--- repair messages -------------------------------------------------------

enum RepairType
{
    RQ_NULL = 0,
    RQ_PLAYER = 1,        ///< to client: repair of player(s)
    RQ_SUG_SAVEGAME = 2,  ///< to client: server suggests a savegame
    RQ_REQ_TO_SERVER = 32,
    RQ_REQ_SAVEGAME = 33,  ///< to server
    RQ_REQ_PLAYER = 34,
    RQ_REQ_ALLPLAYER = 35,
    RQ_CLOSE_ACK = 64,     ///< client repair done
    RQ_CLOSE_NACK = 65,
    RQ_SAVEGAME_REJ = 66,  ///< server rejects the savegame request
};

struct RepairHeader
{
    uint8_t type = RQ_NULL;
    uint32_t gametic = 0;
    uint8_t p_rand_index = 0;
};

enum { REPAIR_HEADER_SIZE = 6 };

size_t EncodeRepairHeader(const RepairHeader &h, uint8_t *out, size_t outsize);
bool DecodeRepairHeader(const uint8_t *b, size_t len, RepairHeader &h);

/// Client: what to ask for when the server suggests a savegame (d_clisrv.c:2572).
RepairType ClientOnSuggestion(bool download_savegame_cvar, int netrepair_level);

enum ClientNext
{
    CL_CLOSE,  ///< repaired, send RQ_CLOSE_ACK
    CL_RETRY,  ///< ask for the savegame once more (aggressive only)
    CL_RESET,  ///< give up and go back to the title
};
/// Client: the savegame from the server could not be loaded (d_clisrv.c:2618).
/// *error_status is the client's retry counter (1x cl_error_status).
ClientNext ClientOnSavegameFailed(int netrepair_level, uint8_t *error_status);

enum ServerReply
{
    SR_SEND_SAVEGAME,
    SR_REJECT_SAVEGAME,
    SR_SEND_PLAYER,      ///< severity 3, player id in the request (255 = all)
    SR_SEND_ALLPLAYER,
    SR_CLOSE,
    SR_IGNORE,
};
/// Server: answer to a client request (d_clisrv.c:2673).
ServerReply ServerOnRequest(uint8_t rq_type, bool sv_download_savegame, int sv_netrepair_level,
                            bool level_running);

//--- player descriptors ----------------------------------------------------

enum
{
    PDI_SEQ = 0x07,
    PDI_MORE = 0x08,
    PDI_INVENTORY = 0x40,
    MAX_DESC_AMMO = 16,
    MAX_DESC_INVENTORY = 32,
    ALL_PLAYERS = 255,
};

/// Does a repair of this severity carry the inventory?  (d_clisrv.c:2459-2463)
bool RepairHasInventory(int severity, int sv_netrepair_level);

struct MobjPos
{
    uint32_t angle = 0;
    int32_t x = 0, y = 0, z = 0, momx = 0, momy = 0, momz = 0;
};

struct PlayerDesc
{
    uint8_t pid = 0;
    uint8_t playerstate = 0;
    uint8_t flags = 0;
    uint8_t readyweapon = 0;
    MobjPos pos;
    uint16_t health = 0, armor = 0;
    uint32_t weaponowned = 0;
    std::vector<uint16_t> ammo, maxammo;
    uint8_t armortype = 0;
    // optional (PDI_INVENTORY)
    uint8_t inventoryslotnum = 0;
    std::vector<uint8_t> inv_type, inv_count;
};

/// Encode players into packets of at most max_payload bytes each.  Every packet has the
/// header (desc_flags with sequence number and "more" bit, entry count) and whole entries.
std::vector<std::vector<uint8_t> > EncodeDescs(const std::vector<PlayerDesc> &players,
                                               bool inventory, size_t max_payload);

/// Receives the packets of one repair, in order (d_clisrv.c playerdesc_seq).
class DescReceiver
{
  public:
    void Begin() { next_seq = 0; complete = false; players.clear(); }
    /// False if the packet is malformed or out of sequence.
    bool Add(const uint8_t *b, size_t len);
    bool Complete() const { return complete; }
    std::vector<PlayerDesc> players;

  private:
    unsigned next_seq = 0;
    bool complete = false;
};

} // namespace netrepair

#endif

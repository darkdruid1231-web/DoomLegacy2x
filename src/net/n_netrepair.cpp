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
/// \brief Network repair engine glue (see n_netrepair.h).  1x: d_clisrv.c.
///
/// 2x plays in lockstep as 1x does (docs/NETPLAY.md), so a client whose checksum differs from
/// the server's for the same tic has diverged.  The server repairs it, and kicks a client that
/// stays different, as 1x does (with the differences noted in netrepair.h).  With
/// sv_netrepair_enforce 0 faults are only counted and logged.

#include <map>
#include <string>
#include <vector>

#include "n_netrepair.h"

#include "command.h"
#include "doomdef.h"
#include "g_game.h"
#include "g_pawn.h"
#include "g_player.h"
#include "lnet.h"
#include "m_random.h"
#include "n_connection.h"
#include "n_interface.h"
#include "n_netfil.h"
#include "netrepair.h"

using namespace netrepair;

static CV_PossibleValue_t netrepair_cons_t[] = {
    {0, "None"}, {1, "Minimal"}, {2, "Medium"}, {3, "Aggressive"}, {0, NULL}};

consvar_t cv_netrepair = {"netrepair", "2", CV_SAVE, netrepair_cons_t};
consvar_t cv_sv_netrepair = {"sv_netrepair", "2", CV_SAVE, netrepair_cons_t};
consvar_t cv_sv_netrepair_enforce = {"sv_netrepair_enforce", "1", CV_SAVE, CV_OnOff};

void NetRepair_Register()
{
    cv_netrepair.Reg();
    cv_sv_netrepair.Reg();
    cv_sv_netrepair_enforce.Reg();
}

//=============================================================================

int16_t NetRepair_Checksum()
{
    std::vector<int32_t> x;
    for (GameInfo::player_iter_t i = game.Players.begin(); i != game.Players.end(); ++i)
    {
        PlayerInfo *p = i->second;
        if (p && p->pawn)
            x.push_back(p->pawn->pos.x.value());
    }
    return Checksum(x.empty() ? NULL : &x[0], x.size(), P_GetRandIndex());
}

//=============================================================================
// descriptors

static PlayerDesc BuildDesc(PlayerInfo *p, bool inventory)
{
    PlayerDesc d;
    d.pid = p->number;
    d.playerstate = p->playerstate;
    PlayerPawn *m = p->pawn;
    if (!m)
        return d;
    d.pos.angle = m->yaw;
    d.pos.x = m->pos.x.value();
    d.pos.y = m->pos.y.value();
    d.pos.z = m->pos.z.value();
    d.pos.momx = m->vel.x.value();
    d.pos.momy = m->vel.y.value();
    d.pos.momz = m->vel.z.value();
    d.health = m->health < 0 ? 0 : m->health;
    d.readyweapon = m->readyweapon;
    for (int i = 0; i < NUMWEAPONS && i < 32; i++)
        if (m->weaponowned[i])
            d.weaponowned |= 1u << i;
    // 1x has one armor value and a type: use the first armor slot that holds points
    d.armortype = 0;
    d.armor = 0;
    for (int i = 0; i < NUMARMOR; i++)
        if (m->armorpoints[i] > 0)
        {
            d.armortype = i;
            d.armor = m->armorpoints[i] > 0xFFFF ? 0xFFFF : m->armorpoints[i];
            break;
        }
    for (int i = 0; i < NUMAMMO && i < MAX_DESC_AMMO; i++)
    {
        d.ammo.push_back(m->ammo[i]);
        d.maxammo.push_back(m->maxammo[i]);
    }
    if (inventory)
    {
        d.inventoryslotnum = 0;
        for (size_t i = 0; i < m->inventory.size() && i < MAX_DESC_INVENTORY; i++)
        {
            d.inv_type.push_back(m->inventory[i].type);
            d.inv_count.push_back(m->inventory[i].count);
        }
    }
    return d;
}

/// 1x CL_set_mobj + CL_player_desc_handler: set the player to what the server says, and
/// report what differed.
static void ApplyDesc(const PlayerDesc &d, bool inventory)
{
    PlayerInfo *p = game.FindPlayer(d.pid);
    if (!p || !p->pawn)
    {
        CONS_Printf("Client player_repair: player %d has no body\n", d.pid);
        return;
    }
    PlayerPawn *m = p->pawn;

    if (m->pos.x.value() != d.pos.x || m->pos.y.value() != d.pos.y || m->pos.z.value() != d.pos.z)
        CONS_Printf("Client player_repair: POS client (%x, %x, %x)  server (%x, %x, %x)\n",
                    (unsigned)m->pos.x.value(), (unsigned)m->pos.y.value(),
                    (unsigned)m->pos.z.value(), (unsigned)d.pos.x, (unsigned)d.pos.y,
                    (unsigned)d.pos.z);
    if (m->yaw != d.pos.angle)
        CONS_Printf("Client player_repair: ANGLE client %x  server %x\n", (unsigned)m->yaw,
                    (unsigned)d.pos.angle);

    m->UnsetPosition();
    m->pos.x = fixed_t(d.pos.x, true);
    m->pos.y = fixed_t(d.pos.y, true);
    m->pos.z = fixed_t(d.pos.z, true);
    m->vel.x = fixed_t(d.pos.momx, true);
    m->vel.y = fixed_t(d.pos.momy, true);
    m->vel.z = fixed_t(d.pos.momz, true);
    m->yaw = d.pos.angle;
    m->SetPosition();

    m->health = d.health;
    p->playerstate = playerstate_t(d.playerstate);
    m->readyweapon = weapontype_t(d.readyweapon);
    for (int i = 0; i < NUMWEAPONS && i < 32; i++)
        m->weaponowned[i] = (d.weaponowned >> i) & 1;
    for (int i = 0; i < NUMARMOR; i++)
        m->armorpoints[i] = 0;
    if (d.armortype < NUMARMOR)
        m->armorpoints[d.armortype] = d.armor;
    for (size_t i = 0; i < d.ammo.size() && i < (size_t)NUMAMMO; i++)
    {
        m->ammo[i] = d.ammo[i];
        m->maxammo[i] = i < d.maxammo.size() ? d.maxammo[i] : m->maxammo[i];
    }
    if (inventory)
    {
        m->inventory.clear();
        for (size_t i = 0; i < d.inv_type.size(); i++)
            m->inventory.push_back(inventory_t(d.inv_type[i], d.inv_count[i]));
    }
}

//=============================================================================
// sending

static void SendHeader(LConnection *c, uint8_t type, const uint8_t *payload, size_t plen)
{
    uint8_t buf[1500];
    RepairHeader h;
    h.type = type;
    h.gametic = game.tic;
    h.p_rand_index = P_GetRandIndex();
    buf[0] = PKT_REPAIR;
    size_t n = EncodeRepairHeader(h, buf + 1, sizeof(buf) - 1);
    if (plen && n + plen < sizeof(buf) - 1)
    {
        memcpy(buf + 1 + n, payload, plen);
        n += plen;
    }
    c->sendPacket(buf, 1 + n);
}

/// 1x SV_Send_player_repair.  pn: player number, ALL_PLAYERS for everybody.
static void SendPlayerRepair(LConnection *c, int pn, int severity)
{
    std::vector<PlayerDesc> list;
    bool inv = RepairHasInventory(severity, cv_sv_netrepair.value);
    if (pn == ALL_PLAYERS)
    {
        CONS_Printf("Server Send_player_repair: ALL player\n");
        for (GameInfo::player_iter_t i = game.Players.begin(); i != game.Players.end(); ++i)
            if (i->second && i->second->pawn)
                list.push_back(BuildDesc(i->second, inv));
    }
    else
    {
        PlayerInfo *p = game.FindPlayer(pn);
        if (!p)
        {
            CONS_Printf("Server Send_player_repair: player %d, not in game\n", pn);
            return;
        }
        if (!p->pawn)
        {
            CONS_Printf("Server Send_player_repair: player %d, no mobj\n", pn);
            return;
        }
        CONS_Printf("Server Send_player_repair: player %d\n", pn);
        list.push_back(BuildDesc(p, inv));
    }
    std::vector<std::vector<uint8_t> > pk = EncodeDescs(list, inv, 1000);
    for (size_t i = 0; i < pk.size(); i++)
        SendHeader(c, RQ_PLAYER, &pk[i][0], pk[i].size());
}

//=============================================================================
// server: checking

namespace
{
struct hist_t
{
    uint32_t tic;
    int16_t checksum;
    bool valid;
};
hist_t history[256];
std::map<LConnection *, FaultTracker> trackers;
// how long a node has to finish a repair, savegame download included (tics)
const uint32_t REPAIR_PATIENCE = 60 * TICRATE;
} // namespace

void NetRepair_ServerRecordTic(uint32_t tic)
{
    hist_t &h = history[tic & 255];
    h.tic = tic;
    h.checksum = NetRepair_Checksum();
    h.valid = true;
}

void NetRepair_ServerForget(LConnection *c)
{
    trackers.erase(c);
}

void NetRepair_ServerCheck(LConnection *c, uint32_t tic, int16_t cs)
{
    const hist_t &h = history[tic & 255];
    if (!h.valid || h.tic != tic)
        return; // too old or not yet run (1x BACKUPTICS window)
    FaultTracker &t = trackers[c];
    if (t.Repairing(game.tic))
        return;
    if (h.checksum == cs)
    {
        t.Ok();
        return;
    }

    bool inter = game.state == GameInfo::GS_INTERMISSION;
    Action a = t.Fault(cv_sv_netrepair.value, cv_sv_download_savegame.value != 0, inter);
    if (inter)
        return;
    CONS_Printf("Consistency failure tic %u: consistency( server=%X client=%X ) fault %d\n",
                (unsigned)tic, (unsigned)(uint16_t)h.checksum, (unsigned)(uint16_t)cs, t.count);

    if (!cv_sv_netrepair_enforce.value)
        return; // report only, see the file comment

    int pn = c->player.empty() ? -1 : c->player[0]->number;
    if (a == ACT_SUGGEST_SAVEGAME || a == ACT_REPAIR_ALL || a == ACT_REPAIR_PLAYER)
        t.RepairSent(game.tic, REPAIR_PATIENCE);
    switch (a)
    {
        case ACT_KICK:
            CONS_Printf("Kick node, too many consistency failures\n");
            for (size_t i = 0; i < c->player.size(); i++)
            {
                c->rpcKick_s2c(c->player[i]->number, "Consistency failure");
                c->player[i]->playerstate = PST_REMOVE;
            }
            break;
        case ACT_SUGGEST_SAVEGAME:
            SendHeader(c, RQ_SUG_SAVEGAME, NULL, 0);
            break;
        case ACT_REPAIR_ALL:
            SendPlayerRepair(c, ALL_PLAYERS, 3);
            break;
        case ACT_REPAIR_PLAYER:
            if (pn >= 0)
                SendPlayerRepair(c, pn, 2);
            break;
        default:
            break;
    }
}

//=============================================================================
// both: PKT_REPAIR

static DescReceiver receiver;
static uint8_t error_status = 0; // 1x cl_error_status

void NetRepair_ClientSavegameDone(LConnection *c, bool ok)
{
    if (ok)
    {
        if (c->getNetInterface())
        {
            c->getNetInterface()->last_server_tic = game.tic;
            c->getNetInterface()->last_checksum = NetRepair_Checksum(); // d_clisrv.c:2416
        }
        error_status = 1;
        SendHeader(c, RQ_CLOSE_ACK, NULL, 0); // 1x close_repair
        return;
    }
    CONS_Printf("Client player_repair: savegame failed\n");
    switch (ClientOnSavegameFailed(cv_netrepair.value, &error_status))
    {
        case CL_RETRY:
            NetFile_ClientBeginSavegame();
            c->awaiting_savegame = true;
            c->repairing = true;
            SendHeader(c, RQ_REQ_SAVEGAME, NULL, 0);
            break;
        default:
            c->resetClient(); // 1x reset_to_title_exit
            break;
    }
}

void NetRepair_Handle(LConnection *c, lnet::BitStream *s)
{
    size_t n = s->getRemainingBits() / 8; // what follows the type byte, wherever that is
    uint8_t buf[1500];
    if (n > sizeof(buf))
        return;
    s->read(buf, (int)n);
    RepairHeader h;
    if (!DecodeRepairHeader(buf, n, h))
    {
        CONS_Printf("Repair: short packet ignored\n");
        return;
    }
    const uint8_t *payload = buf + REPAIR_HEADER_SIZE;
    size_t plen = n - REPAIR_HEADER_SIZE;

    if (c->isConnectionToServer())
    {
        if (game.server)
            return; // "Ignore attempts to corrupt server."
        if (h.type >= RQ_REQ_TO_SERVER)
            return;
        // the server repairs us: take its tic and random state (d_clisrv.c:2558-2564)
        if ((uint32_t)game.tic != h.gametic)
        {
            CONS_Printf("Client repair: gametic client %u  server %u\n", (unsigned)game.tic,
                        (unsigned)h.gametic);
            game.tic = h.gametic;
        }
        P_SetRandIndex(h.p_rand_index);

        switch (h.type)
        {
            case RQ_SUG_SAVEGAME:
                if (ClientOnSuggestion(cv_download_savegame.value != 0, cv_netrepair.value) ==
                    RQ_REQ_SAVEGAME)
                {
                    NetFile_ClientBeginSavegame();
                    c->awaiting_savegame = true;
                    c->repairing = true;
                    SendHeader(c, RQ_REQ_SAVEGAME, NULL, 0);
                }
                else
                {
                    uint8_t id = LocalPlayers[0].info ? LocalPlayers[0].info->number : ALL_PLAYERS;
                    SendHeader(c, RQ_REQ_PLAYER, &id, 1);
                }
                break;

            case RQ_SAVEGAME_REJ:
            {
                uint8_t id = LocalPlayers[0].info ? LocalPlayers[0].info->number : ALL_PLAYERS;
                SendHeader(c, RQ_REQ_PLAYER, &id, 1);
                break;
            }

            case RQ_PLAYER:
                if (plen >= 1 && (payload[0] & PDI_SEQ) == 0)
                    receiver.Begin();
                if (!receiver.Add(payload, plen))
                {
                    CONS_Printf("Client player_repair: bad player description\n");
                    break;
                }
                if (receiver.Complete())
                {
                    bool inv = plen >= 1 && (payload[0] & PDI_INVENTORY);
                    for (size_t i = 0; i < receiver.players.size(); i++)
                        ApplyDesc(receiver.players[i], inv);
                    // the next report must be of the world as repaired (d_clisrv.c:2643)
                    if (c->getNetInterface())
                        c->getNetInterface()->last_checksum = NetRepair_Checksum();
                    SendHeader(c, RQ_CLOSE_ACK, NULL, 0);
                }
                break;

            default:
                break;
        }
        return;
    }

    // server side: a request from a client
    switch (ServerOnRequest(h.type, cv_sv_download_savegame.value != 0, cv_sv_netrepair.value,
                            game.state == GameInfo::GS_LEVEL))
    {
        case SR_SEND_SAVEGAME:
            CONS_Printf("Repair: Send savegame\n");
            c->SendSavegameToClient();
            break;
        case SR_REJECT_SAVEGAME:
            CONS_Printf("Repair: Send savegame not allowed\n");
            SendHeader(c, RQ_SAVEGAME_REJ, NULL, 0);
            break;
        case SR_SEND_ALLPLAYER:
            SendPlayerRepair(c, ALL_PLAYERS, 3);
            break;
        case SR_SEND_PLAYER:
            SendPlayerRepair(c, plen >= 1 ? payload[0] : (int)ALL_PLAYERS, 3);
            break;
        case SR_CLOSE:
            trackers[c].Closed();
            CONS_Printf("Repair: closed.\n");
            break;
        default:
            break;
    }
}

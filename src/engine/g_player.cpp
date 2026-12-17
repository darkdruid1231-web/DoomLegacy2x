// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
//  $Id: g_player.cpp 527 2008-01-27 02:25:14Z smite-meister $
//
// Copyright (C) 2002-2007 by DooM Legacy Team.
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
/// \brief PlayerInfo class implementation

#include "command.h"
#include "core/ISerializer.h"
#include "cvars.h"
#include "doomdef.h"
#include "tnl/tnlNetObject.h"

#include "b_bot.h"
#include "g_actor.h"
#include "g_decorate.h"
#include "g_game.h"
#include "g_map.h"
#include "g_mapinfo.h"
#include "g_pawn.h"
#include "g_player.h"

#include "a_functions.h"

#include "n_connection.h"
#include "n_interface.h"

#include "hardware/md3.h"
#include "r_sprite.h"

#include "hud.h"
#include "tables.h"
#include "wi_stuff.h"
#include "z_zone.h"

//============================================================
//           Global (nonstatic) client data
//============================================================

/// Local human players, then local bot player
LocalPlayerInfo LocalPlayers[NUM_LOCALPLAYERS] = {
    // these constructors are required only define correct control key sets for the human players,
    // otherwise the default constructor is enough
    LocalPlayerInfo("Bruce", 0),
    LocalPlayerInfo("Dick", 1),
    LocalPlayerInfo("Alfred", 2),
    LocalPlayerInfo("Barbara", 3)};

/// Locally observed players (multiple viewports...)
vector<PlayerInfo *> ViewPlayers;

bool G_RemoveLocalPlayer(PlayerInfo *p)
{
    if (p)
    {
        // remove the given player
        for (int k = 0; k < NUM_LOCALPLAYERS; k++)
            if (LocalPlayers[k].info == p)
            {
                LocalPlayers[k].info = NULL;
                if (k >= NUM_LOCALHUMANS)
                    B_DestroyBot(&LocalPlayers[k]); // a bot leaves with its player
                return true;
            }

        return false;
    }

    // remove all players
    for (int k = 0; k < NUM_LOCALPLAYERS; k++)
    {
        LocalPlayers[k].info = NULL;
        if (k >= NUM_LOCALHUMANS)
            B_DestroyBot(&LocalPlayers[k]);
    }

    return true;
}

//============================================================
//   PlayerOptions class
//============================================================

static char default_weaponpref[NUMWEAPONS] = {
    1, 4, 5, 6, 8, 7, 3, 9, 2,            // Doom
    1, 4, 5, 7, 8, 3, 9, 6, 0,            // Heretic
    2, 2, 2, 4, 4, 4, 6, 6, 6, 0, 0, 0, 0 // Hexen
};

PlayerOptions::PlayerOptions(const string &n)
{
    name = n;

    ptype = -1;
    color = 0;
    skin = 0; // "marine"?

    autoaim = true;
    originalweaponswitch = true;
    for (int i = 0; i < NUMWEAPONS; i++)
        weaponpref[i] = default_weaponpref[i];

    messagefilter = 2;
}

/// Sends the player preferences to the server.
void PlayerOptions::Write(BitStream *stream)
{
    stream->writeString(name.c_str());
    stream->write(ptype);
    stream->write(color);
    stream->write(skin);

    // bool would be widened to a 32 bit int by write() while Read() takes one byte
    stream->write(uint8_t(autoaim));
    stream->write(uint8_t(originalweaponswitch));
    for (int i = 0; i < NUMWEAPONS; i++)
        stream->write(weaponpref[i]);

    stream->write(messagefilter);
}

/// server reads remote player preferences sent by client.
/// The name is at most 32 characters. A longer name, or a packet that ends before the fixed
/// tail, is a failed decode: truncating in place would still have consumed the rest of the
/// string, but cutting the tail off used to leave color and weapons read as zeros.
bool PlayerOptions::Read(BitStream *stream)
{
    static_assert(sizeof(int) == 4, "player options are written as 32-bit ints");
    char temp[33];
    if (!stream->readString(temp, sizeof(temp)))
        return false;
    name = temp;

    // ptype, color, skin, autoaim, weapon switch, one byte per weapon, message filter
    const size_t tail = (4 + 4 + 4 + 1 + 1 + NUMWEAPONS + 4) * 8;
    if (stream->getRemainingBits() < tail)
        return false;

    stream->read(&ptype);
    stream->read(&color);
    stream->read(&skin);

    stream->read(&autoaim);
    stream->read(&originalweaponswitch);
    for (int i = 0; i < NUMWEAPONS; i++)
        stream->read(&weaponpref[i]);

    stream->read(&messagefilter);
    return true;
}

/// Write player preferences to ISerializer (TNL-independent)
void PlayerOptions::Write(DoomLegacy::ISerializer &s)
{
    s.writeString(name.c_str());
    s.write(static_cast<int32_t>(ptype));
    s.write(static_cast<int32_t>(color));
    s.write(static_cast<int32_t>(skin));

    s.writeBool(autoaim);
    s.writeBool(originalweaponswitch);
    for (int i = 0; i < NUMWEAPONS; i++)
        s.write(static_cast<int32_t>(weaponpref[i]));

    s.write(static_cast<int32_t>(messagefilter));
}

/// Read player preferences from ISerializer (TNL-independent)
void PlayerOptions::Read(DoomLegacy::ISerializer &s)
{
    std::string temp;
    s.readString(temp);
    if (temp.length() > 31)
        temp[31] = '\0'; // limit name length
    name = temp;

    ptype = static_cast<int>(s.readInt32());
    color = static_cast<int>(s.readInt32());
    skin = static_cast<int>(s.readInt32());

    autoaim = s.readBool();
    originalweaponswitch = s.readBool();
    for (int i = 0; i < NUMWEAPONS; i++)
        weaponpref[i] = static_cast<unsigned char>(s.readInt32());

    messagefilter = static_cast<int>(s.readInt32());
}

//============================================================
//   LocalPlayerInfo class
//============================================================

LocalPlayerInfo::LocalPlayerInfo(const string &n, int keyset) : PlayerOptions(n)
{
    controlkeyset = keyset;
    autorun = false;
    crosshair = 0;

    info = NULL;
    ai = NULL;

    // Prediction state
    predicted_x = predicted_y = predicted_z = 0;
    predicted_angle = 0;
    predicted_valid = false;

    // Sequence numbers for reliable ticcmd delivery
    ticcmd_seq = 0;
    last_acked_seq = 0;
}

/// Builds the control struct (ticcmd) based on human input or AI decisions
void LocalPlayerInfo::GetInput(int elapsed)
{
    if (!info)
        return;

    // inventory timer (TODO does it belong here?)
    if (info->invTics)
        info->invTics--;

    if (ai)
        ai->BuildInput(info, elapsed);
    else
        info->cmd.Build(this, elapsed);
}

/// Apply ticcmd locally to generate predicted position
/// This is a simple kinematic prediction - does not handle collision, friction, etc.
void LocalPlayerInfo::ApplyPrediction(const ticcmd_t *cmd)
{
    if (!info || !info->pawn)
        return;

    // Get current position as starting point
    if (!predicted_valid)
    {
        predicted_x = info->pawn->pos.x;
        predicted_y = info->pawn->pos.y;
        predicted_z = info->pawn->pos.z;
        predicted_angle = info->pawn->yaw;
    }

    // Update angle from cmd
    predicted_angle = (cmd->yaw << 16);

    // Simple movement prediction (ignores friction, collision, etc.)
    // cmd->forward and cmd->side are int8_t representing direction:
    //   forward > 0 = forward, forward < 0 = backward
    //   side > 0 = left strafe, side < 0 = right strafe
    // Scale: each unit of cmd value = this many FRACUNIT of movement per tic
    const int MOVE_SCALE = fixed_t::UNIT / 16; // ~0.06 FRACUNIT per unit

    if (cmd->forward)
    {
        // Forward/backward movement
        fixed_t move = cmd->forward * MOVE_SCALE;
        predicted_x += (Cos(predicted_angle) >> 1) * move / (fixed_t::UNIT >> 1);
        predicted_y += (Sin(predicted_angle) >> 1) * move / (fixed_t::UNIT >> 1);
    }

    if (cmd->side)
    {
        // Strafe movement (perpendicular to facing)
        fixed_t move = cmd->side * MOVE_SCALE;
        predicted_x += (Cos(predicted_angle - ANG90) >> 1) * move / (fixed_t::UNIT >> 1);
        predicted_y += (Sin(predicted_angle - ANG90) >> 1) * move / (fixed_t::UNIT >> 1);
    }

    predicted_valid = true;
}

/// Get and increment the sequence number for next ticcmd
uint16_t LocalPlayerInfo::NextTiccmdSeq()
{
    ticcmd_seq++;
    return ticcmd_seq;
}

// Propagates the preferences to the PlayerInfo or sends them to the server.
void LocalPlayerInfo::UpdatePreferences()
{
    if (!info)
        return; // nothing else to do if we have no PlayerInfo yet

    if (game.server)
    {
        info->options = *this;
        info->name = name;
        info->setMaskBits(PlayerInfo::M_IDENTITY);
    }
    else
        game.net->SendPlayerOptions(info->number, *this);
}

//============================================================
//   PlayerInfo class
//============================================================

TNL_IMPLEMENT_NETOBJECT(PlayerInfo);

PlayerInfo::PlayerInfo(const LocalPlayerInfo *p)
{
    if (p)
    {
        options = *p;
        name = options.name;
    }

    number = 0;
    team = 0;

    connection = NULL;
    client_hash = 0;

    playerstate = PST_NEEDMAP;
    spectator = false;
    bot = false;

    requestmap = entrypoint = 0;

    mp = NULL;
    pawn = NULL;
    pov = NULL;
    hubsavepawn = NULL;

    viewz = viewheight = deltaviewheight = 0;
    palette = -1;
    damagecount = bonuscount = 0;
    key_pickup = health_pickup = armor_pickup = ammo_pickup = weapon_pickup = 0;
    itemuse = 0;

    Reset(false, true); // clear score, frags...

    cmd.Clear();
    invTics = invSlot = invPos = 0;
    // not interpolating: these were left uninitialised, so a joined client's own pawn was snapped
    // to a target of 0 (yaw 0, position 0,0) once the garbage interp_tics ran out
    interp_x = interp_y = interp_z = target_x = target_y = target_z = 0;
    interp_angle = target_angle = 0;
    interp_frac = 0;
    interp_tics = interp_elapsed = 0;
    hasPendingCmd = false;
    last_seq = 0;

    // net stuff
    mNetFlags.set(Ghostable);
};

/// This is called on clients when a new player joins
bool PlayerInfo::onGhostAdd(class GhostConnection *c)
{
    CONS_Printf("%s has joined the game (player %d)\n", name.c_str(), number);
    game.AddPlayer(this);

    if (!LConnection::joining_players.empty())
    {
        list<LocalPlayerInfo *>::iterator t = LConnection::joining_players.begin();
        for (; t != LConnection::joining_players.end(); t++)
        {
            LocalPlayerInfo *p = *t;
            if (p->pnumber == number)
            {
                if (p->info)
                    I_Error("Multiple ghostadds!\n");

                p->info = this;
                LConnection::joining_players.erase(t); // the PlayerInfo found its owner

                ViewPlayers.push_back(this); // let's see it too!
                // hud.ST_Start(this); // TODO
                break;
            }
        }
    }
    // NOTE playerstate should not mean anything to the client...yet?

    return true;
}

/// This is called on clients when a player leaves
void PlayerInfo::onGhostRemove()
{
    CONS_Printf("%s has left the game.\n", name.c_str());
    // game.RemovePlayer(number);
    playerstate = PST_REMOVE;
}

/// This is the function the server uses to ghost PlayerInfo data to clients.
U32 PlayerInfo::packUpdate(GhostConnection *c, U32 mask, class BitStream *stream)
{
    if (isInitialUpdate())
        mask = M_IDENTITY; // everything else is at default value at this point

    int ret = 0;
    // check which states need to be updated, and write updates

    if (stream->writeFlag(mask & M_IDENTITY))
    {
        // very rarely
        CONS_Printf("---PI: sent identity\n");
        stream->writeString(name.c_str());
        stream->write(number);
        stream->write(team);
    }

    if (mask & M_PAWN)
    {
        // rarely
        S32 idx = c->getGhostIndex(pawn); // these indices replace pointers to other ghosts!
        S32 idx2 = c->getGhostIndex(pov);

        if (stream->writeFlag(idx != -1 && idx2 != -1))
        {
            stream->write(idx);
            stream->write(idx2);
            CONS_Printf("---PI: sent pawn\n");
        }
        else
        {
            ret |= M_PAWN; // try again later
            CONS_Printf("---PI: postponed pawn send\n");
        }
    }
    else
        stream->writeFlag(false);

    if (stream->writeFlag(mask & M_SCORE))
    {
        CONS_Printf("---PI: sent score\n");
        // occasionally
        stream->write(score);
        // kills, items, secrets?
    }

    // feedback (goes only to the owner)
    if (c != connection)
    {
        stream->writeFlag(false); // nothing further for others
        return 0;
    }
    else
        stream->writeFlag(true);

    if (stream->writeFlag(mask & M_PALETTE))
    {
        // often
        stream->write(palette);
        palette = -1;
    }

    if (stream->writeFlag(mask & M_HUDFLASH))
    {
        // often
        // palette change overrides flashes
        if (stream->writeFlag(damagecount))
            stream->write(damagecount);
        if (stream->writeFlag(bonuscount))
            stream->write(bonuscount);

        stream->writeFlag(itemuse);
    }

    // the return value from packUpdate can set which states still
    // need to be updated for this object.
    return ret;
}

///
void PlayerInfo::unpackUpdate(GhostConnection *c, BitStream *stream)
{
    char temp[256];

    // NOTE: the unpackUpdate function must be symmetrical to packUpdate
    if (stream->readFlag()) // M_IDENTITY
    {
        CONS_Printf("---PI: got identity\n");
        stream->readString(temp);
        name = temp;
        stream->read(&number);
        stream->read(&team);
    }

    if (stream->readFlag()) // M_PAWN
    {
        CONS_Printf("---PI: got pawn\n");
        S32 idx;
        stream->read(&idx);
        pawn = reinterpret_cast<PlayerPawn *>(
            c->resolveGhost(idx)); // these indices replace pointers to other ghosts!

        stream->read(&idx);
        pov = reinterpret_cast<Actor *>(c->resolveGhost(idx));
    }

    if (stream->readFlag()) // M_SCORE
    {
        CONS_Printf("---PI: got score\n");
        stream->read(&score);
    }

    if (!stream->readFlag())
        return; // nothing more

    // feedback

    if (stream->readFlag()) // M_PALETTE
        stream->read(&palette);

    if (stream->readFlag()) // M_HUDFLASH
    {
        // palette change overrides flashes
        if (stream->readFlag())
            stream->read(&damagecount);
        if (stream->readFlag())
            stream->read(&bonuscount);

        itemuse = stream->readFlag();
    }
}

/// Serialize PlayerInfo to ISerializer (TNL-independent)
void PlayerInfo::Serialize(DoomLegacy::ISerializer &s)
{
    // Identity (name, number, team)
    s.writeString(name.c_str());
    s.write(static_cast<int32_t>(number));
    s.write(static_cast<int32_t>(team));

    // Player state
    s.write(static_cast<int32_t>(playerstate));
    s.writeBool(spectator);

    // Score data
    s.write(static_cast<int32_t>(score));
    s.write(static_cast<int32_t>(kills));
    s.write(static_cast<int32_t>(items));
    s.write(static_cast<int32_t>(secrets));
    s.write(static_cast<int32_t>(time));

    // View data
    // Note: fixed_t has no implicit float conversion; use .Float()
    s.writeFloat(viewz.Float());
    s.writeFloat(viewheight.Float());
    s.writeFloat(deltaviewheight.Float());

    // HUD/feedback data
    s.write(static_cast<int32_t>(palette));
    s.write(static_cast<int32_t>(damagecount));
    s.write(static_cast<int32_t>(bonuscount));
    s.write(static_cast<int32_t>(itemuse));

    // Options (delegate to PlayerOptions)
    options.Write(s);
}

/// Deserialize PlayerInfo from ISerializer (TNL-independent)
void PlayerInfo::Unserialize(DoomLegacy::ISerializer &s)
{
    std::string temp;

    // Identity
    s.readString(temp);
    name = temp;
    number = static_cast<int>(s.readInt32());
    team = static_cast<int>(s.readInt32());

    // Player state
    playerstate = static_cast<playerstate_t>(s.readInt32());
    spectator = s.readBool();

    // Score data
    score = static_cast<int>(s.readInt32());
    kills = static_cast<int>(s.readInt32());
    items = static_cast<int>(s.readInt32());
    secrets = static_cast<int>(s.readInt32());
    time = static_cast<int>(s.readInt32());

    // View data
    viewz = static_cast<fixed_t>(s.readFloat());
    viewheight = static_cast<fixed_t>(s.readFloat());
    deltaviewheight = static_cast<fixed_t>(s.readFloat());

    // HUD/feedback data
    palette = static_cast<int>(s.readInt32());
    damagecount = static_cast<int>(s.readInt32());
    bonuscount = static_cast<int>(s.readInt32());
    itemuse = static_cast<int>(s.readInt32());

    // Options (delegate to PlayerOptions)
    options.Read(s);
}

// In stub builds, these RPC methods are already defined as inline no-ops via
// TNL_DECLARE_RPC in the class body.  The real implementations below are only
// compiled when the actual TNL library is present.
#ifndef TNL_STUB_BUILD

/// server notifies the client that this player has entered a new map
PLAYERINFO_RPC_S2C(s2cEnterMap, (U8 mapnum), (mapnum))
{
    CONS_Printf("player sent to map %d\n", mapnum);

    MapInfo *m = game.FindMapInfo(mapnum);
    if (!m)
        I_Error("Server sent a player to an unknown map %d!", mapnum);

    // requestmap = mapnum;
    /*
    if (mp)
      playerstate = PST_LEAVINGMAP;
    else
      playerstate = PST_NEEDMAP;
    */

    if (mp)
        mp->RemovePlayer(this);

    if (!m->Activate(this)) // clientside map activation
        I_Error("Crap!\n");

    // TEST FIXME
    game.currentcluster = game.FindCluster(m->cluster);
}

PLAYERINFO_RPC_S2C(s2cStartIntermission,
                   (U8 finished, U8 next, U32 maptic, U32 kills, U32 items, U32 secrets),
                   (finished, next, maptic, kills, items, secrets))
{
    CONS_Printf("server ordered intermission for player %d\n", number);

    MapInfo *f = game.FindMapInfo(finished);
    MapInfo *n = game.FindMapInfo(next);

    if (f && n)
    {
        wi.Start(f, n, maptic, kills, items, secrets);
        game.StartIntermission();
    }
    else
        game.EndIntermission();
}

PLAYERINFO_RPC_C2S(c2sIntermissionDone, (), ())
{
    CONS_Printf("client player %d has finished intermission\n", number);
    playerstate = PST_NEEDMAP;
}

#endif // TNL_STUB_BUILD

void PlayerInfo::Ticker()
{
    if (bonuscount > 0)
        bonuscount--;

    // 1x p_user.c:1436
    if (key_pickup)
        key_pickup--;
    if (health_pickup)
        health_pickup--;
    if (armor_pickup)
        armor_pickup--;
    if (ammo_pickup)
        ammo_pickup--;
    if (weapon_pickup)
        weapon_pickup--;

    if (damagecount > 100)
        damagecount = 100; // teleport stomp does 10k points...
    else if (damagecount > 0)
        damagecount--;

    // inventory
    if (itemuse > 0)
        itemuse--;
}

/// Advance interpolation toward target position (for remote players on client)
void PlayerInfo::AdvanceInterpolation()
{
    // Check if interpolation is needed
    if (interp_tics <= 0)
        return;
    if (!pawn)
        return;

    // Increment elapsed tics
    interp_elapsed++;

    // Calculate interpolation fraction (0 to 1)
    if (interp_elapsed >= interp_tics)
    {
        // Interpolation complete - snap to target
        pawn->apos.x = target_x;
        pawn->apos.y = target_y;
        pawn->apos.z = target_z;
        pawn->yaw = target_angle;
        interp_tics = 0; // Disable further interpolation
    }
    else
    {
        // Linear interpolation
        fixed_t f = (fixed_t::UNIT * interp_elapsed) / interp_tics;
        pawn->apos.x = interp_x + (target_x - interp_x) * f;
        pawn->apos.y = interp_y + (target_y - interp_y) * f;
        pawn->apos.z = interp_z + (target_z - interp_z) * f;
        // Angle interpolation needs special handling for wrapping
        angle_t delta = target_angle - interp_angle;
        if (delta > ANG180)
            delta -= ANGLE_MAX;
        else if (delta < -ANG180)
            delta += ANGLE_MAX;
        pawn->yaw = static_cast<angle_t>((fixed_t(static_cast<int>(interp_angle)) + fixed_t(static_cast<int>(delta)) * f / fixed_t::UNIT).value());
    }
}

// send a message to the player
void PlayerInfo::SetMessage(const char *msg, int priority, int type, int extradata)
{
    if (priority > options.messagefilter)
        return; // not interested (lesser is more important!)

    if (connection)
        connection->rpcMessage_s2c(
            number, msg, priority, type); // send it over network (usually server does this)
    else if (messages.size() < 20)
    {
        // the player is local and has room in her message queue
        // TODO high priority overrides low priority messages?
        message_t temp;
        temp.msg = msg; // makes a copy of msg, so we can use va() etc.
        temp.priority = priority;
        temp.type = type;
        temp.extradata = extradata;

        messages.push_back(temp);
    }
}

// Sets the new destination Map for the player. Does _not_ finish the current Map.
void PlayerInfo::ExitLevel(int nextmap, int ep)
{
    // if a player is already going somewhere, let him keep his destination:
    if (!requestmap)
    {
        requestmap = nextmap;
        entrypoint = ep;
    }

    playerstate = PST_LEAVINGMAP;
}

// Reset players between levels
void PlayerInfo::Reset(bool rpawn, bool rfrags)
{
    kills = items = secrets = time = 0;

    if (pawn)
    {
        if (rpawn)
            pawn->Reset();
        pawn->powers[pw_allmap] = 0; // automap never carries over to the next map
    }

    pov = NULL;
    setMaskBits(PlayerInfo::M_PAWN);

    // Initial height of PointOfView
    // will be set by player think.
    viewz = 1;

    if (rfrags)
    {
        score = 0;
        Frags.clear();
        setMaskBits(PlayerInfo::M_SCORE);
    }

    return;
}

/// Client: Calculate the walking / running viewpoint bobbing and weapon swing
void PlayerInfo::CalcViewHeight()
{
    if (!pawn)
        return;

    bool onground = (pawn->Feet() <= pawn->floorz);

    const fixed_t MAXBOB = 16; // 16 pixels of bob
    const fixed_t FLYBOB = 0.5f;

    // Regular movement bobbing
    // basically pawn speed squared, affects weapon swing
    fixed_t bob_amplitude;

    if ((pawn->eflags & MFE_FLY) && !onground)
        bob_amplitude = FLYBOB;
    else
    {
        bob_amplitude = pawn->vel.XYNorm2() >> 2;

        if (bob_amplitude > MAXBOB)
            bob_amplitude = MAXBOB;
    }

    fixed_t eyes = (pawn->height * cv_viewheight.value) / 56; // default eye view height

    if ((pawn->cheats & CF_NOMOMENTUM) || !onground)
    {
        viewheight = eyes;
        viewz = pawn->Feet() + eyes;
    }
    else
    {
        int phase = (FINEANGLES / 20 * game.tic) & FINEMASK;
        fixed_t bob = (bob_amplitude / 2) * finesine[phase];

        if (!(pawn->flags & MF_CORPSE))
        {
            viewheight += deltaviewheight;

            if (viewheight > eyes)
            {
                viewheight = eyes;
                deltaviewheight = 0;
            }

            if (viewheight < eyes / 2)
            {
                viewheight = eyes / 2;
                if (deltaviewheight <= 0)
                    deltaviewheight = 1;
            }

            if (deltaviewheight != 0)
            {
                deltaviewheight += 0.25f;
                if (!deltaviewheight)
                    deltaviewheight = 1;
            }
        }

        viewz = pawn->Feet() + viewheight + bob - pawn->floorclip;

        if (viewz < pawn->floorz + 4)
            viewz = pawn->floorz + 4;
    }

    if (viewz > pawn->ceilingz - 4)
        viewz = pawn->ceilingz - 4;

    // server decides the rising/lowering of weapons (sy coord),
    // but client does the bobbing independently

    pspdef_t *psp = pawn->psprites;

    if (psp[ps_weapon].state && psp[ps_weapon].state->action == A_WeaponReady)
    {
        // bob the weapon based on movement speed
        int angle = (128 * game.tic) & FINEMASK;
        psp[ps_weapon].sx = 1 + bob_amplitude * finecosine[angle];
        angle &= FINEANGLES / 2 - 1;
        psp[ps_weapon].sy = WEAPONTOP + bob_amplitude * finesine[angle];

        psp[ps_flash].sx = psp[ps_weapon].sx;
        psp[ps_flash].sy = psp[ps_weapon].sy;
    }
}

/// Makes a copy of the pawn (when the player enters a map)
void PlayerInfo::SavePawn()
{
    if (hubsavepawn)
        delete hubsavepawn;

    if (pawn)
    {
        hubsavepawn = new PlayerPawn(*pawn);
        hubsavepawn->player =
            NULL; // to avoid conflicts with the real pawn... ok, it's bad design:)
        hubsavepawn->pres = NULL;
    }
    else
        hubsavepawn = NULL;
}

/// Copies the saved pawn as the actual pawn
void PlayerInfo::LoadPawn()
{
    if (!hubsavepawn)
        return;

    pawn = new PlayerPawn(*hubsavepawn);
    pawn->player = this;

    // and a new presentation - try 3D model, fall back to sprites if not found
    if (!pawn->info->modelname.empty())
    {
        modelpres_t *model = new modelpres_t(pawn->info->modelname.c_str());
        if (model->IsModelLoaded())
            pawn->pres = model;
        else
        {
            delete model;
            pawn->pres = new spritepres_t(pawn->info, 0);
        }
    }
    else
        pawn->pres = new spritepres_t(pawn->info, 0);
}

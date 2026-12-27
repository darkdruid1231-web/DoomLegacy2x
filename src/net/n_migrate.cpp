/// \file
/// \brief Host migration: when the player hosting leaves, another takes over (docs/NETPLAY.md).
///
/// While all is well the server names a successor, the client with the lowest player number, and tells every
/// client how to reach it.  Each gets a private key for its own players; the successor gets all of
/// them.  Lockstep means the successor already has the whole game: it opens a server, waits for the
/// others to come back with their keys, and sends each the game the way it does to a joiner.

#include <cstdlib>
#include <random>

#include <enet/enet.h>

#include "command.h"
#include "m_argv.h"
#include "cvars.h"
#include "g_game.h"
#include "g_player.h"
#include "b_bot.h"

#include "i_system.h"
#include "lnet.h"
#include "n_connection.h"
#include "n_interface.h"
#include "n_netwait.h"
#include "successor.h"
#include "ticstream.h"

// Machines notice a lost host up to 30 s apart (the ENet peer timeout).
/// seconds the new host waits for the others
static const unsigned MIGRATE_WAIT = 40;
/// seconds a client keeps trying to reach the new host
static const unsigned REJOIN_FOR = 60;

static CV_PossibleValue_t hostmigration_cons_t[] = {{0, "Off"}, {1, "On"}, {2, "Auto"}, {0, NULL}};
/// Auto: a game hosted by a player goes on without them, a dedicated server's game ends with it.
consvar_t cv_sv_hostmigration = {"sv_hostmigration", "2", CV_SAVE, hostmigration_cons_t};

/// A player name or number: who should host next, whatever the pings say.
consvar_t cv_sv_nexthost = {"sv_nexthost", "", CV_SAVE, NULL};

static bool MigrationOn()
{
    return cv_sv_hostmigration.value == 1 || (cv_sv_hostmigration.value == 2 && !game.dedicated);
}

static bool IsLocal(const PlayerInfo *p)
{
    for (int i = 0; i < NUM_LOCALPLAYERS; i++)
        if (LocalPlayers[i].info == p)
            return true;
    return false;
}

uint32_t NewResumeToken()
{
    static std::random_device rd;
    uint32_t t = 0;
    while (!t) // 0 means none
        t = uint32_t(rd());
    return t;
}

static bool IsPreferred(const PlayerInfo *p)
{
    const char *want = cv_sv_nexthost.str;
    return *want && (!strcasecmp(want, p->name.c_str()) || atoi(want) == p->number);
}

LConnection *LNetInterface::SV_ChooseSuccessor(int current)
{
    // Only one who is in the game can take it over: one still loading has nothing to go on with.
    std::vector<successor::Candidate> who;
    for (LConnection *c : client_con)
        if (!c->player.empty() && c->listen_port && c->playing && c->peer && !c->unheard)
            who.push_back({c->player[0]->number, c->peer->roundTripTime, IsPreferred(c->player[0]),
                           SV_Unreached(c->player[0]->number)});

    const int number = successor::Choose(who, current);
    for (LConnection *c : client_con)
        if (!c->player.empty() && c->player[0]->number == number)
            return c;
    return nullptr;
}

void LNetInterface::SV_AskProbes()
{
    if (client_con.size() < 2)
        return; // nobody would have to reach a new host
    for (LConnection *asker : client_con)
    {
        if (!asker->playing)
            continue;
        std::vector<LConnection *> targets;
        for (LConnection *c : client_con)
            if (c != asker && c->playing && c->listen_port && !c->player.empty() &&
                !asker->probe_asked.count(c->player[0]->number))
                targets.push_back(c);
        // the first message also tells it to listen for the others
        if (targets.empty() && asker->probe_told)
            continue;
        asker->probe_told = true;
        uint8_t buf[512];
        lnet::BitStream bs(buf, sizeof(buf));
        bs.write(U8(PKT_PROBE_S2C));
        bs.write(U8(targets.size()));
        for (LConnection *c : targets)
        {
            const int number = c->player[0]->number;
            asker->probe_asked.insert(number);
            bs.write(U8(number));
            bs.write(uint32_t(c->getRemoteAddress().host));
            bs.write(uint16_t(c->listen_port));
        }
        asker->sendPacket(bs.getBuffer(), (bs.getBitPosition() + 7) / 8);
    }
}

unsigned LNetInterface::SV_Unreached(int number)
{
    unsigned n = 0;
    for (LConnection *c : client_con)
    {
        const std::map<int, bool>::const_iterator i = c->reaches.find(number);
        n += i != c->reaches.end() && !i->second;
    }
    return n;
}

void LNetInterface::CL_HandleProbe(lnet::BitStream *s)
{
    if (s->getRemainingBits() < 8)
        return;
    probe.deaf = M_CheckParm("-deafprobe"); // tests: a player behind a closed port
    probe.Listen(uint16_t(game_port));      // where we would host
    for (unsigned n = s->readUInt8(); n > 0 && s->getRemainingBits() >= 56; n--)
    {
        const int number = s->readUInt8();
        const uint32_t host = s->readUInt32();
        probe.Ask(number, host, s->readUInt16());
    }
}

void LNetInterface::CL_TickProbe()
{
    const unsigned now = unsigned(uint64_t(I_GetTics()) * 1000 / TICRATE);
    for (const NetProbe::Result &r : probe.Tick(now))
    {
        uint8_t buf[3] = {PKT_PROBE_C2S, uint8_t(r.number), uint8_t(r.reached)};
        if (server_con)
            server_con->sendPacket(buf, sizeof(buf));
    }
}

void LNetInterface::SV_CheckSuccessor()
{
    // pings and the preference change while the game runs
    // one who does not answer would be no use as a host: name somebody else
    if (plan_sent && nowtime - plan_sent > 2 * TICRATE && MigrationOn())
    {
        for (LConnection *c : client_con)
            if (!c->player.empty() && c->player[0]->number == successor_number)
                c->unheard = true;
        plan_sent = 0;
        successor_number = -1;
        SV_SendSuccessor();
    }
    if (nowtime - successor_checked < 2 * TICRATE || !MigrationOn())
        return;
    successor_checked = nowtime;
    SV_AskProbes();
    LConnection *next = SV_ChooseSuccessor(successor_number);
    if (next && next->player[0]->number != successor_number)
        SV_SendSuccessor(next);
}

void LNetInterface::SV_SendSuccessor(LConnection *next)
{
    if (!MigrationOn())
        return;

    if (!next)
        next = SV_ChooseSuccessor(-1); // who is here has changed
    const int number = next ? next->player[0]->number : -1;
    if (next && number != successor_number && SV_Unreached(number))
        CONS_Printf("Warning: not everybody can reach %s, who would host if you left.\n",
                    next->player[0]->name.c_str());
    if (!next)
    {
        successor_number = -1;
        plan_sent = 0;
        return;
    }
    // a name already on its way keeps its time limit
    if (number != successor_number || !plan_sent)
        plan_sent = nowtime ? nowtime : 1;
    successor_number = number;
    plan_serial++;
    SV_SendPlan(next, next);
}

void LNetInterface::SV_HeirHeard(LConnection *heir, uint8_t serial)
{
    heir->unheard = false; // however late
    if (!plan_sent || serial != plan_serial || heir->player.empty() ||
        heir->player[0]->number != successor_number)
        return;
    plan_sent = 0;
    for (LConnection *c : client_con)
        if (c != heir)
            SV_SendPlan(c, heir);
}

void LNetInterface::SV_SendPlan(LConnection *c, LConnection *next)
{
    std::vector<uint8_t> mine; // the host's own players leave with it
    for (GameInfo::player_iter_t i = game.Players.begin(); i != game.Players.end(); i++)
        if (i->second && !i->second->bot && IsLocal(i->second))
            mine.push_back(uint8_t(i->second->number));

    const Address &to = next->getRemoteAddress();
    uint8_t buf[2048];
    lnet::BitStream bs(buf, sizeof(buf));
    bs.write(U8(PKT_SUCCESSOR_S2C));
    bs.write(U8(c == next));
    bs.write(uint32_t(to.host));
    bs.write(uint16_t(next->listen_port));
    bs.write(uint32_t(c->resume_token));
    bs.write(U8(mine.size()));
    for (uint8_t n : mine)
        bs.write(U8(n));
    if (c == next)
    {
        bs.write(U8(plan_serial));
        bs.write(U8(client_con.size() - 1));
        for (LConnection *other : client_con)
        {
            if (other == next)
                continue;
            bs.write(uint32_t(other->resume_token));
            bs.write(U8(other->player.size()));
            for (PlayerInfo *p : other->player)
                bs.write(U8(p->number));
        }
    }
    c->sendPacket(bs.getBuffer(), (bs.getBitPosition() + 7) / 8);
}

void LNetInterface::CL_HandleSuccessor(lnet::BitStream *s)
{
    MigrationPlan p;
    if (s->getRemainingBits() < 8 * 12)
        return;
    p.me = s->readUInt8() != 0;
    uint32_t host = s->readUInt32();
    uint16_t port = s->readUInt16();
    p.host = Address(host, port);
    p.token = s->readUInt32();
    for (unsigned n = s->readUInt8(); n > 0; n--)
    {
        if (s->getRemainingBits() < 8)
            return;
        p.old_host.push_back(s->readUInt8());
    }
    uint8_t serial = 0;
    if (p.me)
    {
        if (s->getRemainingBits() < 16)
            return;
        serial = s->readUInt8();
        for (unsigned n = s->readUInt8(); n > 0; n--)
        {
            if (s->getRemainingBits() < 40)
                return;
            uint32_t token = s->readUInt32();
            std::vector<int> &players = p.others[token];
            for (unsigned m = s->readUInt8(); m > 0; m--)
            {
                if (s->getRemainingBits() < 8)
                    return;
                players.push_back(s->readUInt8());
            }
        }
    }
    if (p.me && M_CheckParm("-deafplan"))
        return; // tests: a player whom the word that it is next never reaches
    p.valid = true;
    plan = p;
    if (p.me && server_con)
    {
        const uint8_t got[2] = {PKT_HEIR_C2S, serial};
        server_con->sendPacket(got, sizeof(got));
    }
}

bool LNetInterface::InGame()
{
    return game.state == GameInfo::GS_LEVEL || game.state == GameInfo::GS_INTERMISSION ||
           game.state == GameInfo::GS_FINALE;
}

bool LNetInterface::CL_HostLost(bool awaiting_game)
{
    // following another is possible from anywhere, being followed only with the game
    return plan.valid && (!plan.me || (!awaiting_game && InGame()));
}

void LNetInterface::CL_Migrate()
{
    if (!plan.valid)
        return;
    probe.Close(); // we may want its port
    const MigrationPlan p = plan;
    plan = MigrationPlan(); // one go

    if (!p.me)
    {
        CONS_Printf("The host has left. Looking for the new one...\n");
        NetWait_EndJoiner(); // we may have been waiting for the game to start
        CL_Connect(p.host);
        last_server_tic = 0; // the old host's numbering ends here
        resume_token = p.token;
        rejoin_address = p.host;
        rejoin_deadline = I_GetTics() + REJOIN_FOR * TICRATE;
        return;
    }

    game.server = true;
    SV_Open(false);
    if (!adapter)
    {
        CONS_Printf("Cannot host the game.\n");
        COM.AppendText("exitgame\n");
        return;
    }
    client_con.clear();
    tic_stream = ticstream::Sender();
    successor_number = -1;
    plan_sent = 0;
    server_con_established = false;

    // the others have no connection until they come back, and stand still meanwhile
    for (GameInfo::player_iter_t i = game.Players.begin(); i != game.Players.end(); i++)
    {
        PlayerInfo *q = i->second;
        if (!q)
            continue;
        q->connection = nullptr;
        q->pendingCmds = CmdQueue();
        if (!IsLocal(q))
            q->cmd.forward = q->cmd.side = q->cmd.buttons = 0;
    }
    for (int n : p.old_host)
    {
        GameInfo::player_iter_t i = game.Players.find(n);
        if (i != game.Players.end() && i->second && !IsLocal(i->second))
            i->second->playerstate = PST_REMOVE;
    }
    for (int i = 0; i < NUM_LOCALPLAYERS; i++)
        LocalPlayers[i].view_valid = false;
    B_AdoptBots();

    expected = p.others;
    migrate_deadline = I_GetTics() + MIGRATE_WAIT * TICRATE;
    CONS_Printf("The host has left. You are the host now.\n");
}

bool LNetInterface::MigrationWaiting()
{
    if (!migrate_deadline)
        return false;
    if (!expected.empty() && I_GetTics() < migrate_deadline)
        return true;

    // whoever has not come back has gone
    for (std::map<uint32_t, std::vector<int>>::iterator t = expected.begin(); t != expected.end(); ++t)
        for (int n : t->second)
        {
            GameInfo::player_iter_t i = game.Players.find(n);
            if (i != game.Players.end() && i->second && !i->second->connection)
            {
                i->second->playerstate = PST_REMOVE;
                SV_Notice(i->second->name + " left the game");
            }
        }
    expected.clear();
    migrate_deadline = 0;
    int left = 0;
    for (GameInfo::player_iter_t i = game.Players.begin(); i != game.Players.end(); i++)
        if (i->second && i->second->playerstate != PST_REMOVE)
            left++;
    CONS_Printf("The game goes on with %d players.\n", left);
    SV_SendRoster();
    return false;
}

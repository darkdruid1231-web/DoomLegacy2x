// Headless scenario mode, see include/headless.h.
//
//   -headless            SDL dummy video/audio, virtual clock, no rendering
//   -maxtics N           quit after N map tics (default: run forever)
//   -netmove             local players walk forward (multi-client tests)
//   -netpace MS          sleep MS milliseconds at the end of each map tic (and, on a server,
//                        each tic of an intermission or finale)
//   -interwait MS        -netfight players press nothing until a map has been over for MS
//   -attic N CMD         run the console command CMD at map tic N
//   -desync N HOW        at map tic N change the game on this machine only (nudge, massacre)
//   -statedump FILE      write the per-tic state lines (default: stdout)
//   -tictimes FILE       write when each map tic was run (ms)
//   -botnodes FILE       write the bot node graph on the first tic
//   -botpath FILE -botpathq "qsx,sy,dx,dy;..."  write the FindPath results on the first tic
//   -mapinfodump FILE    write what MAPINFO and UMAPINFO say about the first map and the episodes
//   -rndindex N          start the play RNG at index N when the game starts
#include "headless.h"
#include "chat.h"
#include "n_interface.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <list>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include "cl_splitscreen.h"
#include "command.h"
#include "console.h"
#include "d_event.h"
#include "i_pad.h"
#include "keys.h"
#include "m_menu.h"
#include "g_actor.h"
#include "g_game.h"
#include "g_level.h"
#include "g_mapinfo.h"
#include "g_map.h"
#include "g_player.h"
#include "g_team.h"
#include "b_path.h"
#include "g_pawn.h"
#include "p_polyobj.h"
#include "i_system.h"
#include "info.h"
#include "m_argv.h"
#include "m_random.h"
#include "safe/bytes.h"

namespace headless
{

static bool active = false;
static bool client_dump = false;
static int maxtics = 0;
static unsigned tics_run = 0;
static FILE *out = NULL;
static FILE *tictimes = NULL;

bool Active()
{
    return active;
}

bool ClientDump()
{
    return client_dump;
}

void Init()
{
    if (!M_CheckParm("-headless"))
        return;
    active = true;
    client_dump = M_CheckParm("-clientdump") != 0;

    // -pclass N: play as Hexen's fighter (0), cleric (1) or mage (2), as the class menu would
    if (M_CheckParm("-pclass") && M_IsNextParm())
        LocalPlayers[0].ptype = 37 + atoi(M_GetNextParm()) % 3;

    if (M_CheckParm("-maxtics") && M_IsNextParm())
        maxtics = atoi(M_GetNextParm());

    if (M_CheckParm("-tictimes") && M_IsNextParm())
        tictimes = fopen(M_GetNextParm(), "w");

    out = stdout;
    if (M_CheckParm("-statedump") && M_IsNextParm())
    {
        FILE *f = fopen(M_GetNextParm(), "w");
        if (f)
            out = f;
    }
}

struct Line
{
    int doomednum;
    double x, y, z;
    int health;
    bool operator<(const Line &o) const
    {
        return std::tie(doomednum, x, y, z, health) < std::tie(o.doomednum, o.x, o.y, o.z, o.health);
    }
};

static std::vector<Line> lines;

static bool Collect(Thinker *t)
{
    Actor *a = t->Inherits<Actor>();
    if (!a)
        return true;

    int num;
    if (PlayerPawn *p = a->Inherits<PlayerPawn>())
        num = 1; // player 1 start; 1x dumps mobj->info->doomednum, which is 1 for MT_PLAYER
    else if (DActor *d = a->Inherits<DActor>())
    {
        // DL_DUMP_SHOOTABLE=1 also lists barrels, pods and other shootable things (the vanilla
        // reference dump has no COUNTKILL filter), to find what a player collided with
        static const bool all_shootable = getenv("DL_DUMP_SHOOTABLE") != NULL;
        const bool left_behind = (d->flags & MF_DROPPED) && d->special3 > 0; // the weapon of a fragged player
        if (!left_behind && !(d->flags & (all_shootable ? MF_SHOOTABLE : MF_COUNTKILL)))
            return true;
        num = d->info->doomednum;
    }
    else
        return true;

    // the vanilla dump prints player_t::health, which stops at 0 while the mobj's goes negative
    int hp = a->health;
    if (game.mode >= gm_heretic && num == 1 && a->Inherits<PlayerPawn>() && hp < 0)
        hp = 0;
    // vanilla A_SkullPop moves the player's mobj to the flying head
    const Actor *at = a;
    if (PlayerPawn *pp = a->Inherits<PlayerPawn>())
        if (pp->skull)
            at = pp->skull;
    Line l = {num, at->pos.x.Float(), at->pos.y.Float(), at->pos.z.Float(), hp};
    lines.push_back(l);
    return true;
}

void OnGameStart()
{
    if (M_CheckParm("-rndindex") && M_IsNextParm())
        P_SetRandIndex(byte(atoi(M_GetNextParm())));
}

// -botnodes FILE: write the bot node graph once, as the 1x reference patch does (DL_BOTNODES)
static void DumpBotNodes(Map *m)
{
    static bool done = false;
    if (done || !M_CheckParm("-botnodes") || !M_IsNextParm())
        return;
    done = true;
    if (!m->botnodes)
        m->botnodes = new BotNodes(m);
    if (FILE *f = fopen(M_GetNextParm(), "w"))
    {
        m->botnodes->Dump(f);
        fclose(f);
    }
}

// -mapinfodump FILE: the MapInfo of the first map and the episodes, to check MAPINFO and UMAPINFO
static void DumpMapInfo(Map *m)
{
    static bool done = false;
    if (done || !M_CheckParm("-mapinfodump") || !M_IsNextParm())
        return;
    done = true;
    FILE *f = fopen(M_GetNextParm(), "w");
    if (!f)
        return;
    const MapInfo *i = m->info;
    fprintf(f, "lumpname %s\nmapnumber %d\nnicename %s\nauthor %s\npartime %d\n", i->lumpname.c_str(),
            i->mapnumber, i->nicename.c_str(), i->author.c_str(), i->partime);
    fprintf(f, "sky1 %s\nmusic %s\ninterpic %s\nnamepic %s\nnextlevel %d\nsecretlevel %d\n",
            i->sky1.c_str(), i->musiclump.c_str(), i->interpic.c_str(), i->namepic.c_str(),
            i->nextlevel, i->secretlevel);
    // where the normal and the secret exit lead (-1: the end of the game)
    fprintf(f, "exitnormal %d\nexitsecret %d\n", ResolveExitMap(i, 0), ResolveExitMap(i, 100));
    for (unsigned n = 0; n < game.episodes.size(); n++)
    {
        const Episode *e = game.episodes[n];
        fprintf(f, "episode %u %s | %s | %s\n", n + 1, e->maplump.c_str(), e->name.c_str(),
                e->namepic.c_str());
    }
    fclose(f);
}

// -botpath FILE -botpathq "qsx,sy,dx,dy;...": FindPath for each query (map units), as the 1x reference
// patch does (DL_BOTPATH, DL_BOTPATHQ): "Q i found" and one "P x y" per path node
static void DumpBotPaths(Map *m)
{
    static bool done = false;
    if (done || !M_CheckParm("-botpath") || !M_IsNextParm())
        return;
    const char *file = M_GetNextParm();
    if (!M_CheckParm("-botpathq") || !M_IsNextParm())
        return;
    const char *q = M_GetNextParm();
    if (*q == 'q') // the leading 'q' keeps a negative first number from looking like an option
        q++;
    done = true;
    if (!m->botnodes)
        m->botnodes = new BotNodes(m);
    FILE *f = fopen(file, "w");
    if (!f)
        return;

    int i = 0, sx, sy, dx, dy, n;
    while (sscanf(q, "%d,%d,%d,%d%n", &sx, &sy, &dx, &dy, &n) == 4)
    {
        SearchNode_t *start =
            m->botnodes->GetNodeAt(vec_t<fixed_t>(fixed_t(sx), fixed_t(sy), fixed_t(0)));
        SearchNode_t *dest =
            m->botnodes->GetNodeAt(vec_t<fixed_t>(fixed_t(dx), fixed_t(dy), fixed_t(0)));
        std::list<SearchNode_t *> path;
        int found = dest ? m->botnodes->FindPath(path, start, dest) : -1;
        fprintf(f, "Q %d %d\n", i++, found);
        for (std::list<SearchNode_t *>::iterator it = path.begin(); it != path.end(); ++it)
            fprintf(f, "P %d %d\n", (*it)->mx.floor(), (*it)->my.floor());
        q += n;
        if (*q != ';')
            break;
        q++;
    }
    fclose(f);
}

// -cmddump FILE: the ticcmd of every bot each tic, as the 1x reference patch does (DL_CMDDUMP):
// "C tic player forward side yaw pitch buttons ticflags angle"
static void DumpBotCmds(Map *m)
{
    static FILE *f = NULL;
    static bool init = false;
    if (!init)
    {
        init = true;
        if (M_CheckParm("-cmddump") && M_IsNextParm())
            f = fopen(M_GetNextParm(), "w");
    }
    if (!f)
        return;
    for (int i = 0; i < NUM_LOCALPLAYERS; i++)
    {
        LocalPlayerInfo &lp = LocalPlayers[i];
        if (!lp.ai || !lp.info)
            continue;
        const ticcmd_t &c = lp.info->cmd;
        fprintf(f, "C %u %d %d %d %d %d %d %d %d\n", unsigned(m->maptic), lp.info->number, int(c.forward),
                int(c.side), int(c.yaw), int(c.pitch), int(c.buttons), int(c.ticflags),
                lp.info->pawn ? int(lp.info->pawn->yaw >> 16) : -1);
    }
    fflush(f);
}

// -addbottic N: "addbot" at map tic N, once the human player has its slot (as DL_ADDBOT_TIC in 1x)
static void AddBotAtTic(Map *m)
{
    static int when = -2;
    if (when == -2)
        when = (M_CheckParm("-addbottic") && M_IsNextParm()) ? atoi(M_GetNextParm()) : -1;
    if (when >= 0 && int(m->maptic) == when)
        COM.AppendText("addbot\n");
}

// -attic N CMD: a server or client command in the middle of a game (kick, suicide); may be repeated.
// -atcarry N CMD: the command once, at map tic N or later, when somebody carries a flag
static void CommandAtTic(Map *m)
{
    struct Order
    {
        int tic = -1;
        string command;
        bool carry = false;
    };
    static std::vector<Order> orders;
    static bool read = false;
    if (!read)
    {
        read = true;
        Order o;
        int word = 0; // of "-attic N CMD"
        for (int i = 1; i < myargc; i++)
        {
            const string arg = myargv[i];
            if (word == 0 && (arg == "-attic" || arg == "-atcarry"))
            {
                o.carry = arg == "-atcarry";
                word = 1;
            }
            else if (word == 1)
            {
                o.tic = atoi(arg.c_str());
                word = 2;
            }
            else if (word == 2)
            {
                o.command = arg + "\n";
                orders.push_back(o);
                word = 0;
            }
        }
    }
    // not once more in the second round of assault, for which the map is loaded again
    if (m->match.round)
        return;
    const int now = m->maptic;
    bool carried = false;
    for (const ctf::Flag &f : m->flags)
        if (f.state == ctf::CARRIED)
            carried = true;
    for (Order &o : orders)
    {
        const bool due = o.carry ? carried && now >= o.tic : now == o.tic;
        if (due)
            COM.AppendText(o.command.c_str());
        // -attic comes again on the next level, -atcarry does not
        if (due && o.carry)
            o = Order();
    }
}

static int Arg(const char *name);

// -atheir P N CMD: the command once, at map tic N or later, when everybody knows that player P is
// the next host.  A host that leaves before that leaves the game to whoever was next until then.
static void CommandWhenNext(Map *m)
{
    static bool done = false;
    if (done || !game.server || !game.net)
        return;
    for (int i = 1; i + 3 < myargc; i++)
        if (!strcasecmp(myargv[i], "-atheir") && int(m->maptic) >= atoi(myargv[i + 2]) &&
            game.net->SettledSuccessor() == atoi(myargv[i + 1]))
        {
            done = true;
            COM.AppendText(va("%s\n", myargv[i + 3]));
        }
}

// -desync N nudge|massacre: at map tic N spoil this machine's game, to try out the repair
static void DesyncAtTic(Map *m)
{
    static bool done = false;
    if (done || !M_CheckParm("-desync") || !M_IsNextParm())
        return;
    if (int(m->maptic) != atoi(M_GetNextParm()) || !M_IsNextParm())
        return;
    const string how = M_GetNextParm();
    done = true;
    if (how == "massacre")
        CONS_Printf("desync: %d monsters killed here only\n", m->Massacre());
    else if (LocalPlayers[0].info && LocalPlayers[0].info->pawn)
    {
        PlayerPawn *p = LocalPlayers[0].info->pawn;
        p->UnsetPosition();
        p->pos.x += 8;
        p->SetPosition();
        CONS_Printf("desync: own player moved here only\n");
    }
}

static int Arg(const char *name)
{
    return (M_CheckParm(name) && M_IsNextParm()) ? atoi(M_GetNextParm()) : 0;
}

/// Between two levels: how long it has been, and keep a server from racing through.
static int MsBetweenLevels()
{
    using std::chrono::steady_clock;
    static steady_clock::time_point since;
    static bool between = false;
    if (game.state != GameInfo::GS_INTERMISSION && game.state != GameInfo::GS_FINALE)
    {
        between = false;
        return -1;
    }
    if (!between)
        since = steady_clock::now();
    between = true;
    if (game.server && Arg("-netpace") > 0)
        I_Sleep(unsigned(Arg("-netpace")));
    return int(std::chrono::duration_cast<std::chrono::milliseconds>(steady_clock::now() - since).count());
}

void StampNetMove()
{
    if (!active)
        return;
    const int waited = MsBetweenLevels();
    if (!M_CheckParm("-netmove"))
        return;
    // fire and use for a quarter second in every half, once -interwait has passed
    const bool hold_fire = waited >= 0 && (waited < Arg("-interwait") || (waited / 250) % 2);
    for (int i = 0; i < NUM_LOCALPLAYERS; i++)
        if (LocalPlayers[i].info)
        {
            ticcmd_t &cmd = LocalPlayers[i].info->cmd;
            cmd.forward = 40;
            // -netfight: also wander and shoot, so that the game has something to disagree about
            if (M_CheckParm("-netfight"))
            {
                static unsigned n = 0;
                unsigned phase = (n++ / 20 + LocalPlayers[i].pnumber) % 4;
                cmd.yaw += (phase == 1) ? 700 : (phase == 3) ? -400 : 0;
                if (phase != 0)
                    cmd.buttons |= ticcmd_t::BT_ATTACK;
                if (phase == 2)
                    cmd.buttons |= ticcmd_t::BT_USE;
                if (waited >= 0)
                    cmd.buttons = hold_fire ? 0 : ticcmd_t::BT_ATTACK;
            }
        }
}

/// -keys "esc down enter wait:70 type:hello look": one key press every few tics, posted like the
/// keyboard's.  After each, a "KEY" line says which menu and item are showing; "look" only says.
/// "tap:X:Y" and "click:X:Y" are a finger and the mouse, in thousandths of the window, and
/// "swipe:X:Y:X:Y" a finger that moves.  "pad:N:..." works a virtual controller (see I_PadScript),
/// "do:fraglimit=5" is a console command, and "quit" ends the run.
void PostKeys()
{
    static std::vector<std::string> script;
    static size_t next = 0;
    static unsigned due = 0;
    static std::string last;
    if (due == 0)
    {
        due = 1;
        if (M_CheckParm("-keys") && M_IsNextParm())
        {
            std::istringstream in(M_GetNextParm());
            for (std::string word; in >> word;)
                script.push_back(word);
        }
    }
    // without a script, leave the clock alone: a headless run counts the calls of I_GetTics
    if (script.empty() || (next >= script.size() && last.empty()))
        return;
    if (I_GetTics() < due)
        return;
    // the screen as the last key left it
    if (!last.empty())
    {
        printf("KEY %s -> %s\n", last.c_str(),
               (Menu::Describe() + G_DescribeMaps() + chat::Describe() + (con.Typing() ? " console" : "")).c_str());
        fflush(stdout);
        last.clear();
    }
    if (next >= script.size())
        return;

    const std::string word = script[next++];
    due = I_GetTics() + 5;
    if (word == "quit")
        I_Quit();
    if (word.compare(0, 5, "wait:") == 0)
    {
        due = I_GetTics() + atoi(word.c_str() + 5);
        return;
    }

    std::vector<int> keys;
    if (word == "look")
        ;
    else if (word.compare(0, 3, "do:") == 0)
    {
        std::string command = word.substr(3);
        std::replace(command.begin(), command.end(), '=', ' ');
        COM.AppendText(va("%s\n", command.c_str()));
    }
    else if (word == "shot")
        keys.push_back(KEY_F1);
    else if (word.compare(0, 5, "type:") == 0)
        for (size_t i = 5; i < word.size(); i++)
        {
            // like a keyboard: the key, and what it means with Shift
            const int c = static_cast<unsigned char>(word[i]);
            event_t ev = {ev_keydown, tolower(c), c, 0};
            D_PostEvent(&ev);
            ev.type = ev_keyup;
            D_PostEvent(&ev);
        }
    else if (word == "esc")
        keys.push_back(KEY_ESCAPE);
    else if (word == "enter")
        keys.push_back(KEY_ENTER);
    else if (word == "tab")
        keys.push_back(KEY_TAB);
    else if (word == "up")
        keys.push_back(KEY_UPARROW);
    else if (word == "down")
        keys.push_back(KEY_DOWNARROW);
    else if (word == "left")
        keys.push_back(KEY_LEFTARROW);
    else if (word == "right")
        keys.push_back(KEY_RIGHTARROW);
    else if (word.compare(0, 4, "pad:") == 0)
    {
        if (!I_PadScript(word.substr(4)))
            I_Error("-keys: bad controller command '%s'\n", word.c_str());
    }
    else if (word == "pgup")
        keys.push_back(KEY_PGUP);
    else if (word == "pgdn")
        keys.push_back(KEY_PGDN);
    else if (word == "f5")
        keys.push_back(KEY_F5);
    else if (word == "f6")
        keys.push_back(KEY_F6);
    else if (word.compare(0, 4, "tap:") == 0 || word.compare(0, 6, "click:") == 0 || word.compare(0, 6, "swipe:") == 0)
    {
        if (!I_PointerScript(word))
            I_Error("-keys: bad pointer command '%s'\n", word.c_str());
    }
    else if (word == "console")
        keys.push_back(KEY_CONSOLE);
    else if (word == "bs")
        keys.push_back(KEY_BACKSPACE);
    else
        I_Error("-keys: unknown key '%s'\n", word.c_str());

    for (int k : keys)
    {
        event_t ev = {ev_keydown, k, 0, 0};
        D_PostEvent(&ev);
        ev.type = ev_keyup;
        D_PostEvent(&ev);
    }
    last = word;
}

/// -netpace MS sleeps that many milliseconds at the end of each map tic, so a headless
/// server does not finish its -maxtics before the clients have sent any input.
static void Pace()
{
    static int ms = -1;
    if (ms < 0)
        ms = (M_CheckParm("-netpace") && M_IsNextParm()) ? atoi(M_GetNextParm()) : 0;
    if (ms > 0)
        I_Sleep(unsigned(ms));
}

/// -movepolys TIC: at that map tic every polyobj starts a movement, perpetual rotators, long moves
/// and doors by turns.  Netgame tests give it to the server and every client.
static void MovePolys(Map *m)
{
    const int at = Arg("-movepolys");
    if (at <= 0 || int(m->maptic) != at)
        return;
    for (int i = 0; i < m->NumPolyobjs; i++)
    {
        const auto type = polyobject_t::po_type_e(i % 4);
        const angle_t turn = (type == polyobject_t::po_rotate) ? 0xff000000u : 0x40000000u;
        m->EV_ActivatePolyobj(m->polyobjs[i].id, type, 1 << 21, turn, 2000, 70, false);
    }
}

/// -hubtravel N: every N map tics the players leave by an exit for the other one of maps 1 and 2,
/// which in a Hexen hub is stored away and brought back.  Given to the server and every client.
static void HubTravel(Map *m)
{
    const int every = Arg("-hubtravel");
    if (every > 0 && m->maptic && m->maptic % every == 0)
        m->ExitMap(NULL, m->info->mapnumber == 1 ? 2 : 1, 0);
}

/// -arm N: at map tic N every player gets the weapons and ammunition of the game (of their class in
/// Hexen), and every N tics changes to the next one.  Given to the server and every client.
static void Arm(Map *m)
{
    const int every = Arg("-arm");
    if (every <= 0 || !m->maptic || m->maptic % every)
        return;
    const int turn = m->maptic / every;
    for (PlayerInfo *player : m->players)
    {
        PlayerPawn *p = player->pawn;
        if (!p || p->health <= 0)
            continue;
        int first = wp_heretic, step = 1, count = wp_beak - wp_heretic;
        if (game.mode == gm_hexen)
        {
            first = wp_hexen + max(p->pclass - 1, 0);
            step = 3; // fighter, cleric, mage take turns in the list
            count = 4;
        }
        for (int i = 0; i < count; i++)
            p->weaponowned[first + i * step] = true;
        for (int i = 0; i < NUMAMMO; i++)
            p->ammo[i] = p->maxammo[i];
        p->pendingweapon = weapontype_t(first + (turn % count) * step);
    }
}

static int SideScore(int side)
{
    return size_t(side) < game.teams.size() ? game.teams.at(side)->score : 0;
}

void OnTic(Map *m)
{
    if (!active)
        return;

    AddBotAtTic(m);
    CommandAtTic(m);
    CommandWhenNext(m);
    DesyncAtTic(m);
    MovePolys(m);
    HubTravel(m);
    Arm(m);

    DumpBotCmds(m);

    DumpBotNodes(m);
    DumpMapInfo(m);
    DumpBotPaths(m);

    lines.clear();
    m->IterateThinkers(Collect);
    std::sort(lines.begin(), lines.end());

    fprintf(out, "%s\n", FormatTicLine(m->maptic, P_GetRandIndex()).c_str());
    for (size_t i = 0; i < lines.size(); i++)
        fprintf(out, "%s\n",
                FormatActorLine(lines[i].doomednum, lines[i].x, lines[i].y, lines[i].z, lines[i].health).c_str());
    for (size_t i = 1; i < m->flags.size(); i++)
    {
        // and what the side has scored
        const ctf::Flag &f = m->flags[i];
        fprintf(out, "M flag %u %d %d %d %d %d %d\n", unsigned(i), f.state, f.carrier, f.tics,
                int(f.mo->pos.x.value()), int(f.mo->pos.y.value()), i < game.teams.size() ? game.teams[i]->score : 0);
    }
    std::string said;
    for (size_t i = 0; i < m->posts.size(); i++)
    {
        const vec_t<fixed_t> at = m->posts.at(i).pos;
        said += std::string("M post ") + dom::Letter(i);
        for (int v : {m->posts.at(i).owner, m->posts.at(i).taker, m->posts.at(i).work, at.x.floor(), at.y.floor(), at.z.floor(),
                      SideScore(sides::BLUE), SideScore(sides::RED)})
            said += " " + std::to_string(v);
        said += "\n";
    }
    if (m->match.On())
    {
        // the phase, the round, the goal that is fought for, the clocks, the result, how many goals, and where the defenders come back
        said += "M assault";
        for (int v : {m->match.phase, m->match.round, m->match.next, m->match.clock, m->match.used, m->match.result, m->match.goals})
            said += " " + std::to_string(v);
        for (const assault::Start &s : m->match.defend)
            said += " " + std::to_string(s.x) + " " + std::to_string(s.y);
        said += "\n";
        // who is in it: the player, the side, the health, the weapon, its ammunition, all they have
        for (size_t i = 0; i < m->players.size(); i++)
        {
            const PlayerInfo *p = m->players.at(i);
            const PlayerPawn *w = p->pawn;
            if (!w)
                continue;
            const int kind = safe::item(wpnlev1info, NUMWEAPONS, w->readyweapon)->ammo;
            int all = 0;
            for (int k = 0; k < NUMWEAPONS; k++)
                all |= int(*safe::item(w->weaponowned, NUMWEAPONS, k)) << k;
            said += "M arms";
            for (int v : {p->number, p->team, w->health, int(w->readyweapon), kind < 0 ? 0 : *safe::item(w->ammo, NUMAMMO, kind), all})
                said += " " + std::to_string(v);
            said += "\n";
        }
    }
    fputs(said.c_str(), out);
    // where the polyobjs are, for the tests that move them
    if (Arg("-movepolys") > 0)
        for (int i = 0; i < m->NumPolyobjs; i++)
        {
            // and a corner of each: its walls are what things run into
            const polyobj_t &p = m->polyobjs[i];
            const vertex_t *v = p.num_points ? p.current_points[0] : NULL;
            fprintf(out, "M poly %u %d %d %u %d %d\n", p.id, int(p.origin.x.value()), int(p.origin.y.value()),
                    unsigned(p.angle), v ? int(v->x.value()) : 0, v ? int(v->y.value()) : 0);
        }
    // Flush every tic so a parity bisect can stop the process at the first mismatch
    // instead of waiting for the whole demo to exit.
    fflush(out);

    if (tictimes)
        fprintf(tictimes, "%u\n", I_GetTime());

    Pace();

    if (ShouldQuit(maxtics, ++tics_run))
    {
        fflush(out);
        if (out != stdout)
            fclose(out);
        if (tictimes)
            fclose(tictimes);
        tictimes = NULL;
        I_Quit();
    }
}

} // namespace headless

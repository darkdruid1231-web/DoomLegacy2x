// Headless scenario mode, see include/headless.h.
//
//   -headless            SDL dummy video/audio, virtual clock, no rendering
//   -maxtics N           quit after N map tics (default: run forever)
//   -statedump FILE      write the per-tic state lines (default: stdout)
//   -botnodes FILE       write the bot node graph on the first tic
//   -botpath FILE -botpathq "qsx,sy,dx,dy;..."  write the FindPath results on the first tic
//   -rndindex N          start the play RNG at index N when the game starts
#include "headless.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <list>
#include <tuple>
#include <vector>

#include "command.h"
#include "g_actor.h"
#include "g_map.h"
#include "g_player.h"
#include "b_path.h"
#include "g_pawn.h"
#include "i_system.h"
#include "info.h"
#include "m_argv.h"
#include "m_random.h"

namespace headless
{

static bool active = false;
static int maxtics = 0;
static unsigned tics_run = 0;
static FILE *out = NULL;

bool Active()
{
    return active;
}

void Init()
{
    if (!M_CheckParm("-headless"))
        return;
    active = true;

    if (M_CheckParm("-maxtics") && M_IsNextParm())
        maxtics = atoi(M_GetNextParm());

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
        if (!(d->flags & MF_COUNTKILL))
            return true;
        num = d->info->doomednum;
    }
    else
        return true;

    Line l = {num, a->pos.x.Float(), a->pos.y.Float(), a->pos.z.Float(), a->health};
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

void OnTic(Map *m)
{
    if (!active)
        return;

    DumpBotNodes(m);
    DumpBotPaths(m);

    lines.clear();
    m->IterateThinkers(Collect);
    std::sort(lines.begin(), lines.end());

    fprintf(out, "%s\n", FormatTicLine(m->maptic, P_GetRandIndex()).c_str());
    for (size_t i = 0; i < lines.size(); i++)
        fprintf(out, "%s\n",
                FormatActorLine(lines[i].doomednum, lines[i].x, lines[i].y, lines[i].z, lines[i].health).c_str());

    if (ShouldQuit(maxtics, ++tics_run))
    {
        fflush(out);
        if (out != stdout)
            fclose(out);
        I_Quit();
    }
}

} // namespace headless

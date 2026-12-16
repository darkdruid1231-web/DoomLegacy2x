// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// Deterministic game-state dump / trace facility. See include/m_statedump.h.
//
// Log line formats (space separated, one record per line):
//   T <maptic> <nactors> <actorhash> <sectorhash>       every tic
//   A <maptic> <kind> <type> <x> <y> <z> <yaw> <hp> <flags> <sprite> <frame>
//   S <maptic> <index> <floor> <ceiling> <light> <special>
//   E <maptic> <event text...>                           spawns, teleports, script errors
//   D state <i> <sprite> <frame> <tics> <next>           with -dumptables
//   D mobj <type> <doomednum> <health> <radius> <height> <speed*1000> <flags> <flags2>
//      <spawn> <see> <melee> <missile> <pain> <death> <xdeath> <raise>   (state indices)
//
// Actors in the full snapshot are sorted so the output does not depend on the
// order of the engine's thinker list.
//
//-----------------------------------------------------------------------------

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <thread>
#include <atomic>
#include <chrono>

#include "doomdef.h"
#include "g_actor.h"
#include "g_decorate.h"
#include "g_game.h"
#include "g_map.h"
#include "g_pawn.h"
#include "g_player.h"
#include "i_system.h"
#include "info.h"
#include "m_argv.h"
#include "m_statedump.h"
#include "parity_trace.h"
#include "r_data.h"
#include "r_defs.h"

static FILE *sd_file = NULL;
static int sd_every = 35;
static int sd_maxtic = -1;
static bool sd_tables = false;
static bool sd_tables_done = false;
static Map *sd_map = NULL;

static inline Uint32 Fnv(Uint32 h, Uint32 v)
{
    for (int i = 0; i < 4; i++)
    {
        h ^= (v >> (i * 8)) & 0xFF;
        h *= 16777619u;
    }
    return h;
}

void SD_Init()
{
    // Independent of -statedump / -headless: a no-op unless -tracedemo or DL_TRACEDDEMO is set.
    ParityTrace_Init();

    // -headless has its own per-tic state dump (engine/headless.cpp) under the same -statedump
    // option, with a different format; the two must not write the same file.
    if (M_CheckParm("-headless"))
        return;

    int p = M_CheckParm("-statedump");
    if (!p || !M_IsNextParm())
        return;

    const char *name = M_GetNextParm();
    sd_file = fopen(name, "w");
    if (!sd_file)
    {
        fprintf(stderr, "statedump: cannot open %s\n", name);
        return;
    }

    if (M_CheckParm("-dumpevery") && M_IsNextParm())
        sd_every = atoi(M_GetNextParm());
    if (M_CheckParm("-dumpmaxtic") && M_IsNextParm())
        sd_maxtic = atoi(M_GetNextParm());
    sd_tables = M_CheckParm("-dumptables") != 0;

    // The point of the dump is to look at game state, not pixels: skip all rendering
    // (and the renderer crashes/slowness that come with it) unless -dumpdraw is given.
    extern bool nodrawers;
    nodrawers = (M_CheckParm("-dumpdraw") == 0);

    fprintf(sd_file, "# statedump v1 every=%d maxtic=%d\n", sd_every, sd_maxtic);
}

bool SD_Enabled()
{
    return sd_file != NULL;
}

void SD_SetMap(Map *m)
{
    sd_map = m;
    if (sd_file)
    {
        SD_DumpTables();
        if (m)
            SD_Tick(m); // snapshot of the freshly set up map, tag "tic 0"
    }
}

static int CurTic()
{
    return sd_map ? int(sd_map->maptic) : -1;
}

void SD_Event(const char *fmt, ...)
{
    if (!sd_file)
        return;

    fprintf(sd_file, "E %d ", CurTic());
    va_list ap;
    va_start(ap, fmt);
    vfprintf(sd_file, fmt, ap);
    va_end(ap);
    fputc('\n', sd_file);
}

void SD_Spawn(const char *source, int type, int x, int y, int z)
{
    SD_Event("spawn %s type=%d x=%d y=%d z=%d", source, type, x, y, z);
}

namespace
{
struct ActorRec
{
    int kind; // 0 = DActor, 1 = other (pawn etc.)
    int type;
    int x, y, z;
    int yaw, hp;
    unsigned flags;
    int sprite, frame;
    int sec; // index of the sector the actor is in (-1 if none)

    bool operator<(const ActorRec &o) const
    {
        if (kind != o.kind)
            return kind < o.kind;
        if (type != o.type)
            return type < o.type;
        if (x != o.x)
            return x < o.x;
        if (y != o.y)
            return y < o.y;
        if (z != o.z)
            return z < o.z;
        return hp < o.hp;
    }
};

std::vector<ActorRec> sd_actors;

bool CollectActor(Actor *a)
{
    ActorRec r;
    DActor *d = a->Inherits<DActor>();
    r.kind = d ? 0 : 1;
    r.type = d ? int(d->type) : -1;
    r.x = SD_Raw(a->pos.x);
    r.y = SD_Raw(a->pos.y);
    r.z = SD_Raw(a->pos.z);
    r.yaw = int(a->yaw);
    r.hp = a->health;
    r.flags = a->flags;
    r.sprite = (d && d->state) ? int(d->state->sprite) : -1;
    r.frame = (d && d->state) ? int(d->state->frame) : -1;
    r.sec = (a->subsector && sd_map) ? int(a->subsector->sector - sd_map->sectors) : -1;
    sd_actors.push_back(r);
    return true;
}
} // namespace

/// Engine-neutral description of a sector colormap/fog: colour, alpha (0..255),
/// fade range and fog flag.  1.x produces the same format.
static void SD_DescribeColormap(const fadetable_t *f, char *out, size_t n)
{
    if (!f)
    {
        snprintf(out, n, "-");
        return;
    }
    unsigned rgba = (unsigned)f->rgba;
    // 2.x stores the 0..25 alpha letter in the top byte; 1.x stores 0..255.
    snprintf(out, n, "rgb=%06x,a=%d,fade=%d-%d,fog=%d", rgba & 0xFFFFFF,
             (int)(((rgba >> 24) & 0xFF) * 255 / 25), (int)f->fadestart, (int)f->fadeend, f->fog);
}

// Forced walk window: -dumpwalk <tic> starts it; with -dumpperiod P -dumpactive A the
// player walks for A tics out of every P and stands still otherwise.
// -dumpshotdir <dir> grabs the screen (via ImageMagick "import") on the last tic of
// every period, i.e. while the player is standing still, so both engines can be
// compared frame for frame.
static int sd_walk_from = -2, sd_period = 0, sd_active = 0;
static const char *sd_shotdir = NULL;
static void SD_InitWalk()
{
    if (sd_walk_from != -2)
        return;
    int p = M_CheckParm("-dumpwalk");
    sd_walk_from = (p && p + 1 < myargc) ? atoi(myargv[p + 1]) : -1;
    p = M_CheckParm("-dumpperiod");
    sd_period = (p && p + 1 < myargc) ? atoi(myargv[p + 1]) : 0;
    p = M_CheckParm("-dumpactive");
    sd_active = (p && p + 1 < myargc) ? atoi(myargv[p + 1]) : 0;
    p = M_CheckParm("-dumpshotdir");
    sd_shotdir = (p && p + 1 < myargc) ? myargv[p + 1] : NULL;
}

bool SD_ForcedWalk(int *fw)
{
    SD_InitWalk();
    if (sd_walk_from < 0 || !sd_file || !sd_map || int(sd_map->maptic) < sd_walk_from)
        return false;
    if (sd_period > 0 && ((int(sd_map->maptic) - sd_walk_from) % sd_period) >= sd_active)
        return false; // standing still
    static int fwd = -1;
    if (fwd < 0)
    {
        int q = M_CheckParm("-dumpfwd");
        fwd = (q && q + 1 < myargc) ? atoi(myargv[q + 1]) : 50;
    }
    *fw = fwd * 2; // argument in 1.x units (50 = full run); 2.x ticcmd uses 100
    return true;
}

// -dumpviews "x,y,z,yawdeg;x,y,yawdeg;..." -dumpviewtic T -dumpshotdir D:
// at tic T + 30*i, teleport the player to the i-th viewpoint, hold the game still and
// grab the screen (identical camera in both engines => frame-by-frame comparable).

// Screenshot hand-off to the render thread (used where ImageMagick's "import" is unavailable).
static std::atomic<bool> sd_shot_ready(false);
static char sd_shot_path[600];
bool SD_ShotRequest(char *path, size_t n)
{
    if (!sd_shot_ready.load())
        return false;
    snprintf(path, n, "%s", sd_shot_path);
    return true;
}
void SD_ShotDone() { sd_shot_ready = false; }
static void SD_GrabScreen(const char *tag, int num, char tc)
{
    bool ingame = getenv("SD_INGAME") != NULL;
#ifdef _WIN32
    ingame = true;
#endif
    if (ingame)
    {
    snprintf(sd_shot_path, sizeof(sd_shot_path), "%s/%c%s%02d.bmp", sd_shotdir, tc, tag, num);
    game.paused = true;
    std::thread([]() {
        std::this_thread::sleep_for(std::chrono::seconds(4));
        sd_shot_ready = true;
        for (int i = 0; i < 100 && sd_shot_ready.load(); i++)
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        sd_shot_ready = false;
        game.paused = false;
    }).detach();
    return;
    }
    static char cmd[512];
    if (tc == 'v')
        snprintf(cmd, sizeof(cmd), "import -window root %s/v%02d.png 2>/dev/null", sd_shotdir, num);
    else
        snprintf(cmd, sizeof(cmd), "import -window root %s/t%04d.png 2>/dev/null", sd_shotdir, num);
    game.paused = true;
    std::thread([]() {
        std::this_thread::sleep_for(std::chrono::seconds(4));
        if (system(cmd)) {}
        game.paused = false;
    }).detach();
}

static void SD_MaybeView(int tic, Map *m)
{
    static std::vector<float> vw;
    static int t0 = -2;
    SD_InitWalk();
    if (t0 == -2)
    {
        int q = M_CheckParm("-dumpviewtic");
        t0 = (q && q + 1 < myargc) ? atoi(myargv[q + 1]) : -1;
        q = M_CheckParm("-dumpviews");
        if (q && q + 1 < myargc)
        {
            const char *c = myargv[q + 1];
            float v[4];
            int n = 0;
            while (*c)
            {
                char *e;
                v[n++] = strtof(c, &e);
                if (e == c) break;
                c = e;
                if (*c == ',' || *c == ';') c++;
                if (n == 4) { vw.insert(vw.end(), v, v + 4); n = 0; }
            }
        }
    }
    if (t0 < 0 || !sd_shotdir || vw.empty() || tic < t0 || ((tic - t0) % 30) != 0)
        return;
    size_t i = (tic - t0) / 30;
    if (i >= vw.size() / 4)
        return;
    struct F { Actor *p; } f = { NULL };
    static Actor *player = NULL;
    player = NULL;
    m->IterateActors([](Actor *a) { if (!a->Inherits<DActor>()) player = a; return true; });
    if (!player)
        return;
    player->vel = vec_t<fixed_t>(fixed_t(0), fixed_t(0), fixed_t(0));
    bool tpok = player->TeleportMove(vec_t<fixed_t>(fixed_t(vw[i * 4]), fixed_t(vw[i * 4 + 1]), fixed_t(vw[i * 4 + 2])));
    {
        // Report what actually happened: TeleportMove refuses (and leaves the player
        // where he was) when the destination does not fit, and clamps z to the opening.
        char path[600];
        snprintf(path, sizeof(path), "%s/views.txt", sd_shotdir);
        if (FILE *lf = fopen(path, "a"))
        {
            fprintf(lf, "view %zu want %.0f,%.0f,%.0f ok=%d now %.1f,%.1f,%.1f\n", i, vw[i * 4], vw[i * 4 + 1],
                    vw[i * 4 + 2], (int)tpok, player->pos.x.Float(), player->pos.y.Float(), player->pos.z.Float());
            fclose(lf);
        }
    }
    if (PlayerPawn *pp = dynamic_cast<PlayerPawn *>(player))
        if (pp->player) // the player thinker recomputes viewz; we hold the game paused, so do it here
            pp->player->viewz = pp->pos.z + pp->player->viewheight;
    player->yaw = (angle_t)((double)vw[i * 4 + 3] / 360.0 * 4294967296.0);
    player->pitch = 0;
    SD_GrabScreen("", (int)i, 'v');
}

static void SD_MaybeShot(int tic)
{
    SD_InitWalk();
    if (!sd_shotdir || sd_walk_from < 0 || sd_period <= 0 || tic < sd_walk_from + 1)
        return;
    // Shoot one tic after the last tic of the period: the frame on screen is then
    // the one rendered after tic (period-1), with the player standing still.
    if (((tic - 1 - sd_walk_from) % sd_period) == sd_period - 1)
    {
        // The engine runs game tics in bursts, so the screen only reflects this tic if
        // we hold the game still: pause, let the renderer draw a few frames, grab the
        // screen from a helper thread, then resume.
        SD_GrabScreen("", tic - 1, 't');
    }
}

bool SD_ForcedSide(int *sd)
{
    static int side = -9999;
    if (side == -9999)
    {
        int p = M_CheckParm("-dumpside");
        side = (p && p + 1 < myargc) ? atoi(myargv[p + 1]) : 0;
    }
    int dummy = 0;
    if (!side || !SD_ForcedWalk(&dummy))
        return false;
    *sd = side * 2; // argument is in 1.x units (50 = full); 2.x uses 100
    return true;
}

void SD_Tick(Map *m)
{
    if (!sd_file || !m)
        return;

    sd_map = m;
    int tic = int(m->maptic);
    SD_MaybeShot(tic);
    SD_MaybeView(tic, m);

    sd_actors.clear();
    m->IterateActors(CollectActor);
    std::sort(sd_actors.begin(), sd_actors.end());

    Uint32 ah = 2166136261u;
    for (size_t i = 0; i < sd_actors.size(); i++)
    {
        const ActorRec &r = sd_actors[i];
        ah = Fnv(ah, r.kind);
        ah = Fnv(ah, r.type);
        ah = Fnv(ah, r.x);
        ah = Fnv(ah, r.y);
        ah = Fnv(ah, r.z);
        ah = Fnv(ah, r.hp);
    }

    if (tic == 1)
    {
        // geometry parity: linedef endpoints and point->sector lookups on a grid
        Uint32 lh = 2166136261u, ph = 2166136261u;
        for (int i = 0; i < m->numlines; i++)
        {
            lh = Fnv(lh, Uint32(SD_Raw(m->lines[i].v1->x)));
            lh = Fnv(lh, Uint32(SD_Raw(m->lines[i].v1->y)));
            lh = Fnv(lh, Uint32(SD_Raw(m->lines[i].v2->x)));
            lh = Fnv(lh, Uint32(SD_Raw(m->lines[i].v2->y)));
        }
        for (int gx = -1024; gx < 4096; gx += 8)
            for (int gy = -1024; gy < 4096; gy += 8)
            {
                subsector_t *ss = m->GetSubsector(fixed_t(gx), fixed_t(gy));
                int sn = (ss && ss->sector) ? int(ss->sector - m->sectors) : -1;
                if (gy == 32 && gx >= 0 && gx < 2100)
                    SD_Event("pt %d %d sec=%d", gx, gy, sn);
                ph = Fnv(ph, sn);
            }
        SD_Event("geom linehash=%08x pointhash=%08x", lh, ph);
    }

    Uint32 sh = 2166136261u;
    for (int i = 0; i < m->numsectors; i++)
    {
        const sector_t &s = m->sectors[i];
        sh = Fnv(sh, SD_Raw(s.floorheight));
        sh = Fnv(sh, SD_Raw(s.ceilingheight));
        sh = Fnv(sh, s.lightlevel);
        sh = Fnv(sh, s.special);
    }

    fprintf(sd_file, "T %d %d %08x %08x\n", tic, int(sd_actors.size()), ah, sh);

    if (sd_every > 0 && (tic % sd_every) == 0)
    {
        for (size_t i = 0; i < sd_actors.size(); i++)
        {
            const ActorRec &r = sd_actors[i];
            fprintf(sd_file, "A %d %d %d %d %d %d %d %d %x %d %d %d\n", tic, r.kind, r.type, r.x, r.y,
                    r.z, r.yaw, r.hp, r.flags, r.sprite, r.frame, r.sec);
        }
        for (int i = 0; i < m->numsectors; i++)
        {
            const sector_t &s = m->sectors[i];
            fprintf(sd_file, "S %d %d %d %d %d %d\n", tic, i, int(SD_Raw(s.floorheight)),
                    int(SD_Raw(s.ceilingheight)), int(s.lightlevel), int(s.special));
            for (const ffloor_t *ff = s.ffloors; ff; ff = ff->next)
                fprintf(sd_file, "F %d %d %d %d %d solid=%d swim=%d trans=%d fog=%d\n", tic, i,
                        int(SD_Raw(*ff->topheight)), int(SD_Raw(*ff->bottomheight)), ff->secnum,
                        !!(ff->flags & FF_SOLID), !!(ff->flags & FF_SWIMMABLE),
                        !!(ff->flags & FF_TRANSLUCENT), !!(ff->flags & FF_FOG));
            if (s.extra_colormap || s.topmap || s.midmap || s.bottommap)
            {
                char e[96], t[96], m[96], b[96];
                SD_DescribeColormap(s.extra_colormap, e, sizeof e);
                SD_DescribeColormap(s.topmap, t, sizeof t);
                SD_DescribeColormap(s.midmap, m, sizeof m);
                SD_DescribeColormap(s.bottommap, b, sizeof b);
                fprintf(sd_file, "C %d %d extra=%s top=%s mid=%s bot=%s\n", tic, i, e, t, m, b);
            }
        }
    }

    fflush(sd_file);

    if (sd_maxtic >= 0 && tic >= sd_maxtic)
    {
        fprintf(sd_file, "# reached maxtic %d\n", sd_maxtic);
        fclose(sd_file);
        sd_file = NULL;
        I_Quit();
    }
}

static int StateIdx(const state_t *s)
{
    return s ? int(s - states) : -1;
}

void SD_DumpTables()
{
    if (!sd_file || !sd_tables || sd_tables_done)
        return;
    sd_tables_done = true;

    for (int i = 0; i < NUMSTATES; i++)
    {
        const state_t &s = states[i];
        fprintf(sd_file, "D state %d %d %d %d %d\n", i, int(s.sprite), int(s.frame), int(s.tics),
                StateIdx(s.nextstate));
    }

    for (int t = 0; t < NUMMOBJTYPES; t++)
    {
        ActorInfo *ai = aid[mobjtype_t(t)];
        if (!ai)
            continue;
        fprintf(sd_file, "D mobj %d %d %d %d %d %d %x %x %d %d %d %d %d %d %d %d\n", t,
                ai->doomednum, ai->spawnhealth, int(SD_Raw(ai->radius)), int(SD_Raw(ai->height)),
                int(ai->speed * 1000), ai->flags, ai->flags2, StateIdx(ai->spawnstate),
                StateIdx(ai->seestate), StateIdx(ai->meleestate), StateIdx(ai->missilestate),
                StateIdx(ai->painstate), StateIdx(ai->deathstate), StateIdx(ai->xdeathstate),
                StateIdx(ai->raisestate));
    }
    fflush(sd_file);
}

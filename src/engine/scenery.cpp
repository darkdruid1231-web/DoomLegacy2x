/// \file
/// \brief Pictures of levels, see scenery.h.

#include "scenery.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <stdio.h>
#include <string>
#include <sys/stat.h>
#include <vector>

#include <SDL3/SDL.h>

#include "doomdef.h"
#include "g_game.h"
#include "g_map.h"
#include "g_mapinfo.h"
#include "g_pawn.h"
#include "g_player.h"
#include "game_list.h"
#include "i_system.h"
#include "m_argv.h"
#include "r_defs.h"
#include "w_wad.h"

//===========================================================================
//  The copy that makes a picture
//===========================================================================

bool Scenery_Making()
{
    static const bool on = M_CheckParm("-scenery") != 0;
    return on;
}

/// How far one sees from there, with steps and windows open and doors closed.
static float Distance(const Map *m, float x, float y, float eye, float angle, float limit)
{
    const float dx = cosf(angle), dy = sinf(angle);
    float best = limit;
    for (int i = 0; i < m->numlines; i++)
    {
        const line_t &l = m->lines[i];
        if (l.sideptr[1] && l.frontsector && l.backsector)
        {
            const float floor = max(l.frontsector->floorheight, l.backsector->floorheight).Float();
            const float ceiling = min(l.frontsector->ceilingheight, l.backsector->ceilingheight).Float();
            if (floor < eye && ceiling > eye)
                continue;
        }
        const float ax = l.v1->x.Float() - x, ay = l.v1->y.Float() - y, lx = l.dx.Float(), ly = l.dy.Float();
        const float cross = dx * ly - dy * lx;
        if (fabsf(cross) < 1e-6f)
            continue;
        const float along = (ax * ly - ay * lx) / cross, at = (ax * dy - ay * dx) / cross;
        if (along > 0 && along < best && at >= 0 && at <= 1)
            best = along;
    }
    return best;
}

void Scenery_Look(PlayerInfo *p)
{
    if (!p->pawn || !p->mp)
        return;
    const float x = p->pawn->pos.x.Float(), y = p->pawn->pos.y.Float(), eye = p->pawn->pos.z.Float() + 41;
    // the way the player faces is what the author wanted seen first: another must be much better
    const int TURNS = 16;
    float best = 0;
    angle_t way = p->pawn->yaw;
    for (int i = 0; i < TURNS; i++)
    {
        const angle_t yaw = p->pawn->yaw + angle_t(i) * (0xffffffffu / TURNS + 1);
        const float a = float(yaw * (2 * 3.14159265 / 4294967296.0));
        float sum = 0;
        for (int k = -4; k <= 4; k++)
            sum += Distance(p->mp, x, y, eye, a + k * 0.17f, 1200);
        if (!i)
            sum *= 1.8f;
        if (sum > best)
        {
            best = sum;
            way = yaw;
        }
    }
    p->pawn->yaw = way;
}

//===========================================================================
//  The one that wants it
//===========================================================================

namespace
{
struct Wanted
{
    enum
    {
        WAITING,
        MAKING,
        READY,
        FAILED
    } state = WAITING;
    std::string file;
    int map = 0;
    SDL_Process *process = NULL;
    Uint64 since = 0;
    canvas::Bitmap picture;
};
} // namespace

static bool Read(const std::string &name, canvas::Bitmap &b)
{
    FILE *f = fopen(name.c_str(), "rb");
    if (!f)
        return false;
    int w = 0, h = 0;
    bool ok = fscanf(f, "P6 %d %d 255", &w, &h) == 2 && fgetc(f) == '\n' && w > 0 && h > 0 && w <= 4096 && h <= 4096;
    if (ok)
    {
        b.rgb.resize(size_t(w) * h * 3);
        ok = fread(b.rgb.data(), 1, b.rgb.size(), f) == b.rgb.size();
    }
    fclose(f);
    if (ok)
    {
        b.w = w;
        b.h = h;
    }
    return ok;
}

/// Tells the loaded files from other ones, so that an add-on has pictures of its own.
static std::string FilesMark()
{
    Uint64 h = 14695981039346656037ull;
    auto add = [&h](const std::string &s) {
        for (unsigned char c : s)
            h = (h ^ c) * 1099511628211ull;
    };
    for (unsigned i = 0; i < fc.Size(); i++)
    {
        const std::string p = fc.Name(i);
        struct stat st;
        add(p);
        if (!stat(p.c_str(), &st))
            add(std::to_string((long long)st.st_size) + "/" + std::to_string((long long)st.st_mtime));
    }
    char buf[20];
    snprintf(buf, sizeof(buf), "%016llx", (unsigned long long)h);
    return buf;
}

static bool Start(Wanted &w)
{
    const std::string home = GameList_Home() + "/pictures/maker";
    I_mkdir((GameList_Home() + "/pictures").c_str(), 0755);
    I_mkdir(home.c_str(), 0755);

    std::vector<std::string> args = {I_ProgramName(), "-headless", "-scenery", "-software", "-nosound", "-nomusic",
                                     "-home", home, "-width", "640", "-height", "400", "-framedump", w.file + ".new",
                                     "-frametic", "3", "-warp", std::to_string(w.map)};
    // the same game with the same add-ons
    static const char *const keep[] = {"-iwad", "-file", "-deh", "-bex"};
    bool keeping = false, iwad = false;
    for (int i = 1; i < myargc; i++)
    {
        const char *a = myargv[i];
        if (a[0] == '-' || a[0] == '+')
        {
            keeping = std::any_of(std::begin(keep), std::end(keep), [a](const char *k) { return !strcasecmp(a, k); });
            iwad |= !strcasecmp(a, "-iwad");
        }
        if (keeping)
            args.push_back(a);
    }
    if (!iwad)
    {
        args.push_back("-iwad");
        args.push_back(GameList_RunningFile());
    }
    for (const char *a : {"+viewsize", "12", "+playersprites", "0"})
        args.push_back(a);

    std::vector<const char *> argv;
    for (const std::string &a : args)
        argv.push_back(a.c_str());
    argv.push_back(NULL);

    SDL_Environment *env = SDL_CreateEnvironment(true);
    SDL_UnsetEnvironmentVariable(env, "LEGACY_LOGDIR"); // its log goes to its own folder
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, argv.data());
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, env);
    for (const char *io : {SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER,
                           SDL_PROP_PROCESS_CREATE_STDERR_NUMBER})
        SDL_SetNumberProperty(props, io, SDL_PROCESS_STDIO_NULL);
    w.process = SDL_CreateProcessWithProperties(props);
    if (!w.process)
        CONS_Printf("No picture of map %d: %s\n", w.map, SDL_GetError());
    SDL_DestroyProperties(props);
    SDL_DestroyEnvironment(env);
    w.since = SDL_GetTicks();
    return w.process != NULL;
}

/// One at a time, so that the menu stays smooth.
static void Work(std::map<std::string, std::unique_ptr<Wanted>> &all)
{
    for (auto &i : all)
    {
        Wanted &w = *i.second;
        if (w.state != Wanted::MAKING)
            continue;
        int code = 0;
        if (!SDL_WaitProcess(w.process, false, &code))
        {
            if (SDL_GetTicks() - w.since < 20000)
                return;
            SDL_KillProcess(w.process, true);
            code = 1;
        }
        SDL_DestroyProcess(w.process);
        w.process = NULL;
        const std::string made = w.file + ".new";
        remove((made + ".meta").c_str());
        const bool ok = !code && Read(made, w.picture);
        w.state = ok ? Wanted::READY : Wanted::FAILED;
        if (ok)
            rename(made.c_str(), w.file.c_str());
        else
        {
            remove(made.c_str());
            CONS_Printf("No picture of map %d: it could not be drawn (%d)\n", w.map, code);
        }
    }
    for (auto &i : all)
        if (i.second->state == Wanted::WAITING)
        {
            i.second->state = Start(*i.second) ? Wanted::MAKING : Wanted::FAILED;
            return;
        }
}

const canvas::Bitmap *Scenery_Picture(const MapInfo *m, bool &failed)
{
    static std::map<std::string, std::unique_ptr<Wanted>> all;
    failed = !m || !m->found || Scenery_Making();
    if (failed)
        return NULL;
    std::unique_ptr<Wanted> &w = all[m->lumpname];
    if (!w)
    {
        static const std::string mark = FilesMark();
        w.reset(new Wanted);
        w->map = m->mapnumber;
        w->file = GameList_Home() + "/pictures/" + mark + "-" + std::to_string(m->mapnumber) + ".ppm";
        if (Read(w->file, w->picture))
            w->state = Wanted::READY;
    }
    Work(all);
    failed = w->state == Wanted::FAILED;
    return w->state == Wanted::READY ? &w->picture : NULL;
}

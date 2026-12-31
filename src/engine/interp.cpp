/// \file
/// \brief Drawing between tics, see include/interp.h.

#include <algorithm>
#include <unordered_map>
#include <vector>

#include <string.h>

#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>

#include "cvars.h"
#include "doomdef.h"
#include "g_actor.h"
#include "g_game.h"
#include "g_map.h"
#include "g_pawn.h"
#include "g_player.h"
#include "r_defs.h"

#include "frame_dump.h"
#include "headless.h"
#include "interp.h"
#include "interp_math.h"
#include "m_argv.h"

consvar_t cv_interpolate = {"smoothmotion", "On", CV_SAVE, CV_OnOff};
// On once a saved "smoothmotion Off" is known to be a choice, not the old default
static consvar_t cv_interpolate_upgraded = {"smoothmotion_upgraded", "Off", CV_SAVE, CV_OnOff};

extern bool singletics; // d_main.cpp: -timedemo

namespace
{
struct Pose
{
    int32_t x, y, z;
    uint32_t yaw, pitch;
};

struct Heights
{
    int32_t floor, ceiling;
};

struct Weapon
{
    int32_t sx[NUMPSPRITES], sy[NUMPSPRITES];
};

struct View
{
    PlayerInfo *player;
    int32_t viewz;
    Weapon weapon;
};

struct MapState
{
    Map *map;
    std::unordered_map<Actor *, Pose> actors;
    std::vector<Heights> sectors;
};

std::vector<MapState> before, drawn; // as noted before the tic, and as it really is
std::vector<View> views_before, views_drawn;
Uint64 tic_time = 0;
bool applied = false;

/// -interpfrac P: tests draw a fixed part of the way, in percent
int FixedFrac()
{
    static int frac = -2;
    if (frac == -2)
    {
        frac = -1;
        if (M_CheckParm("-interpfrac") && M_IsNextParm())
            frac = atoi(M_GetNextParm()) * 65536 / 100;
    }
    return frac;
}

int32_t Raw(const fixed_t &v)
{
    return int32_t(v.value());
}

Pose PoseOf(const Actor *a)
{
    return {Raw(a->pos.x), Raw(a->pos.y), Raw(a->pos.z), uint32_t(a->yaw), uint32_t(a->pitch)};
}

void SetPose(Actor *a, const Pose &p)
{
    a->pos.x.setvalue(p.x);
    a->pos.y.setvalue(p.y);
    a->pos.z.setvalue(p.z);
    a->yaw = angle_t(p.yaw);
    a->pitch = angle_t(p.pitch);
}

View ViewOf(PlayerInfo *p)
{
    View v = {p, Raw(p->viewz), {}};
    if (p->pawn)
        for (int i = 0; i < NUMPSPRITES; i++)
        {
            v.weapon.sx[i] = Raw(p->pawn->psprites[i].sx);
            v.weapon.sy[i] = Raw(p->pawn->psprites[i].sy);
        }
    return v;
}

void SetView(const View &v)
{
    v.player->viewz.setvalue(v.viewz);
    if (v.player->pawn)
        for (int i = 0; i < NUMPSPRITES; i++)
        {
            v.player->pawn->psprites[i].sx.setvalue(v.weapon.sx[i]);
            v.player->pawn->psprites[i].sy.setvalue(v.weapon.sy[i]);
        }
}

/// every map that somebody here is looking at
void Note(std::vector<MapState> &maps, std::vector<View> &views)
{
    maps.clear();
    views.clear();
    for (PlayerInfo *p : ViewPlayers)
    {
        if (!p || !p->mp)
            continue;
        views.push_back(ViewOf(p));
        if (std::any_of(maps.begin(), maps.end(), [p](const MapState &s) { return s.map == p->mp; }))
            continue;
        maps.push_back(MapState{p->mp, {}, {}});
        MapState &s = maps.back();
        p->mp->ForEachActor([&s](Actor *a) { s.actors[a] = PoseOf(a); });
        s.sectors.reserve(p->mp->numsectors);
        for (int i = 0; i < p->mp->numsectors; i++)
            s.sectors.push_back({Raw(p->mp->sectors[i].floorheight), Raw(p->mp->sectors[i].ceilingheight)});
    }
}

/// 16.16: how far into the present tic we are
int32_t Fraction()
{
    if (FixedFrac() >= 0)
        return std::min(FixedFrac(), 65536);
    const Uint64 since = SDL_GetTicksNS() - tic_time;
    return int32_t(std::min<Uint64>(since * TICRATE * 65536 / SDL_NS_PER_SECOND, 65536));
}

/// SDL's drivers without a screen: nobody watches, and nothing there limits the frame rate
bool NoScreen()
{
    const char *driver = SDL_GetCurrentVideoDriver();
    return driver && (!strcmp(driver, "dummy") || !strcmp(driver, "offscreen"));
}
} // namespace

void Interp_Register()
{
    cv_interpolate.Reg();
    cv_interpolate_upgraded.Reg();
}

void Interp_UpgradeSettings()
{
    if (cv_interpolate_upgraded.value)
        return;
    cv_interpolate.Set(1);
    cv_interpolate_upgraded.Set(1);
}

bool Interp_Active()
{
    if (game.dedicated || headless::Active())
        return FixedFrac() >= 0 && !game.dedicated;
    if (FrameDump_Active())
        return FixedFrac() >= 0;
    return cv_interpolate.value && !singletics && !NoScreen();
}

float Interp_Behind()
{
    return applied ? Fraction() / 65536.0f - 1 : 0;
}

void Interp_BeforeTic()
{
    if (!Interp_Active())
    {
        before.clear();
        views_before.clear();
        return;
    }
    Note(before, views_before);
    tic_time = SDL_GetTicksNS();
}

void Interp_TicWasDue(double ms)
{
    if (tic_time)
        tic_time -= Uint64(std::max(0.0, std::min(ms, 1000.0 / TICRATE)) * SDL_NS_PER_MS);
}

void Interp_Begin()
{
    if (!Interp_Active() || before.empty())
        return;
    const int32_t f = Fraction();
    if (f >= 65536)
        return;

    Note(drawn, views_drawn);
    applied = true;
    for (const MapState &old : before)
    {
        // a map that is gone is not in `drawn`: never touch it
        const auto now =
            std::find_if(drawn.begin(), drawn.end(), [&old](const MapState &s) { return s.map == old.map; });
        if (now == drawn.end())
            continue;
        for (const auto &it : now->actors)
        {
            const auto was = old.actors.find(it.first);
            if (was == old.actors.end())
                continue;
            const Pose &a = was->second, &b = it.second;
            SetPose(it.first, {interp::Coord(a.x, b.x, f), interp::Coord(a.y, b.y, f), interp::Coord(a.z, b.z, f),
                               interp::Angle(a.yaw, b.yaw, f), interp::Angle(a.pitch, b.pitch, f)});
        }
        for (size_t i = 0; i < old.sectors.size() && i < now->sectors.size(); i++)
        {
            old.map->sectors[i].floorheight.setvalue(
                interp::Coord(old.sectors[i].floor, now->sectors[i].floor, f));
            old.map->sectors[i].ceilingheight.setvalue(
                interp::Coord(old.sectors[i].ceiling, now->sectors[i].ceiling, f));
        }
    }
    for (const View &old : views_before)
        for (const View &now : views_drawn)
            if (now.player == old.player)
            {
                View v = {now.player, interp::Coord(old.viewz, now.viewz, f), {}};
                for (int i = 0; i < NUMPSPRITES; i++)
                {
                    v.weapon.sx[i] = interp::Coord(old.weapon.sx[i], now.weapon.sx[i], f);
                    v.weapon.sy[i] = interp::Coord(old.weapon.sy[i], now.weapon.sy[i], f);
                }
                SetView(v);
            }
}

void Interp_End()
{
    if (!applied)
        return;
    applied = false;
    for (const MapState &s : drawn)
    {
        for (const auto &it : s.actors)
            SetPose(it.first, it.second);
        for (size_t i = 0; i < s.sectors.size(); i++)
        {
            s.map->sectors[i].floorheight.setvalue(s.sectors[i].floor);
            s.map->sectors[i].ceilingheight.setvalue(s.sectors[i].ceiling);
        }
    }
    for (const View &v : views_drawn)
        SetView(v);
}

// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Capture the flag: what the flags of a map do.
///
/// All of it happens within a tic of the map, from what every machine of a netgame has.

#include "ctf.h"

#include "doomdef.h"
#include "command.h"
#include "cvars.h"
#include "chat.h"
#include "g_actor.h"
#include "g_game.h"
#include "g_map.h"
#include "g_mapinfo.h"
#include "g_pawn.h"
#include "g_player.h"
#include "g_team.h"
#include "info.h"
#include "sounds.h"
#include "tables.h"
#include "w_wad.h"

extern char orig_sprnames[NUMSPRITES][5];

namespace ctf
{

Story story;

bool On()
{
    return cv_deathmatch.value && cv_teamplay.value == sides::TEAMPLAY && cv_ctf.value && !cv_domination.value && !cv_assault.value;
}

/// "flags" once for each side
static bool LumpHasFlags(const std::string &map)
{
    const int lump = fc.FindNumForName(map.c_str());
    const char *first = lump < 0 ? NULL : fc.FindNameForNum(lump + 1);
    if (!first || strncmp(first, "THINGS", 8))
        return false;
    const char *last = fc.FindNameForNum(lump + 11);
    const bool hexen = last && !strncmp(last, "BEHAVIOR", 8);
    const size_t size = hexen ? 20 : 10, type = hexen ? 10 : 6;
    std::vector<byte> things(fc.LumpLength(lump + 1));
    if (things.empty())
        return false;
    fc.ReadLumpHeader(lump + 1, things.data(), unsigned(things.size()));
    bool blue = false, red = false;
    for (size_t at = 0; at + size <= things.size(); at += size)
    {
        const int n = things[at + type] | things[at + type + 1] << 8;
        blue |= n == EN_BLUE_FLAG;
        red |= n == EN_RED_FLAG;
    }
    return blue && red;
}

bool HasFlags(const MapInfo *m)
{
    // a WAD can be added while the game runs
    static std::map<std::string, bool> known;
    static unsigned files = 0;
    if (files != fc.Size())
    {
        known.clear();
        files = fc.Size();
    }
    if (!m || !m->found)
        return false;
    const auto i = known.find(m->lumpname);
    return i != known.end() ? i->second : known[m->lumpname] = LumpHasFlags(m->lumpname);
}

int NextLevel(const MapInfo *from, bool flags, int none)
{
    int first = none;
    for (const auto &m : game.mapinfo)
        if (m.second && m.second->own_flags == from->own_flags && m.second->own_goals == from->own_goals &&
            (flags ? HasFlags(m.second) : m.second->found))
        {
            if (m.first > from->mapnumber)
                return m.first;
            if (first == none)
                first = m.first;
        }
    return first;
}

void PrepareSprites()
{
    // the palettes differ, so each game has its own
    const char game_letter = game.mode == gm_hexen ? 'X' : game.mode == gm_heretic ? 'H' : 'L';
    for (int red = 0; red < 2; red++)
    {
        const int sprite = red ? SPR_REDFLAG : SPR_BLUEFLAG, first = red ? S_REDFLAG : S_BLUEFLAG;
        sprintf(orig_sprnames[sprite], "F%c%cG", game_letter, red ? 'R' : 'B');
        for (int i = 0; i < 6; i++)
        {
            state_t &s = states[first + i];
            s.sprite = spritenum_t(sprite);
            s.frame = i;
            s.tics = i < 4 ? 6 : -1;
            s.action = NULL;
            s.nextstate = &states[i < 4 ? first + (i + 1) % 4 : int(S_NULL)];
        }
    }
}

static state_t *StateOf(int side, int state)
{
    const int first = side == sides::RED ? S_REDFLAG : S_BLUEFLAG;
    return &states[first + (state == HOME ? 0 : state == CARRIED ? 4 : 5)];
}

static chat::Part Name(int side)
{
    return {side == sides::RED ? "red flag" : "blue flag", sides::Color(side)};
}

chat::Part Name(const PlayerInfo *p)
{
    return {p->name, p->Color()};
}

void Tell(const std::vector<chat::Part> &line, int sound)
{
    chat::Tell(line);
    std::string s;
    for (const chat::Part &p : line)
        s += p.text;
    CONS_Printf("%s\n", s.c_str());
    S_StartAmbSound(NULL, sound);
}

bool Alive(const PlayerInfo *p, const Map *m)
{
    return p && p->mp == m && !p->spectator && p->pawn && p->pawn->health > 0 && !(p->pawn->flags & MF_CORPSE);
}

static bool Touches(const Actor *a, const Actor *b)
{
    const fixed_t reach = a->radius + b->radius;
    fixed_t dx = a->pos.x - b->pos.x, dy = a->pos.y - b->pos.y;
    if (dx < 0)
        dx = -dx;
    if (dy < 0)
        dy = -dy;
    return dx < reach && dy < reach && a->pos.z < b->pos.z + b->height && b->pos.z < a->pos.z + a->height;
}

} // namespace ctf

using namespace ctf;

void Map::SpawnFlags()
{
    if (!On())
        return;
    if (!flagspots[sides::BLUE] || !flagspots[sides::RED])
    {
        CONS_Printf("This level has no flags: frags count.\n");
        return;
    }
    flags.assign(sides::NUM_SIDES, Flag());
    for (int side : {sides::BLUE, sides::RED})
    {
        const mapthing_t *t = flagspots[side];
        const fixed_t x = t->x, y = t->y;
        flags[side].mo = SpawnDActor(x, y, GetSubsector(x, y)->sector->FloorAt(x, y) + fixed_t(int(t->height)),
                                     side == sides::RED ? MT_REDFLAG : MT_BLUEFLAG);
    }
}

void Map::FlagSetPosition(DActor *mo, const vec_t<fixed_t> &to)
{
    mo->UnsetPosition();
    mo->pos = to;
    mo->SetPosition();
    mo->vel.Set(0, 0, 0);
}

void Map::FlagHome(int side)
{
    Flag &f = flags[side];
    const mapthing_t *t = flagspots[side];
    const fixed_t x = t->x, y = t->y;
    f.state = HOME;
    f.carrier = f.tics = f.dropper = 0;
    f.mo->flags &= ~(MF_NOGRAVITY | MF_NOCLIPLINE | MF_NOCLIPTHING);
    f.mo->SetState(StateOf(side, HOME));
    FlagSetPosition(f.mo, vec_t<fixed_t>(x, y, GetSubsector(x, y)->sector->FloorAt(x, y) + fixed_t(int(t->height))));
    f.mo->floorz = GetSubsector(x, y)->sector->FloorAt(x, y);
}

void Map::FlagDrop(int side, const Actor *where)
{
    Flag &f = flags[side];
    f.state = DROPPED;
    f.carrier = f.dropper = 0;
    f.tics = max(1, cv_flagreturn.value * TICRATE);
    f.mo->flags &= ~(MF_NOGRAVITY | MF_NOCLIPLINE | MF_NOCLIPTHING);
    f.mo->SetState(StateOf(side, DROPPED));
    if (where)
    {
        FlagSetPosition(f.mo, where->pos);
        f.mo->floorz = where->floorz;
        f.mo->ceilingz = where->ceilingz;
    }
}

int Map::CarriedFlag(const PlayerInfo *p) const
{
    for (size_t side = 1; side < flags.size(); side++)
        if (flags[side].state == CARRIED && flags[side].carrier == p->number)
            return side;
    return sides::EITHER;
}

bool Map::CaptureLimitReached() const
{
    if (match.On())
        return match.phase == assault::OVER && !match.clock;
    const int limit = posts.empty() ? cv_capturelimit.value : cv_domscore.value;
    if (limit > 0)
        for (int side : {sides::BLUE, sides::RED})
            if (size_t(side) < game.teams.size() && game.teams[side]->score >= limit)
                return true;
    return false;
}

void Map::FlagTicker()
{
    if (maptic <= 1)
        story = Story();
    story.played = !flags.empty();
    if (flags.empty())
        return;
    for (int side : {sides::BLUE, sides::RED})
    {
        Flag &f = flags[side];
        if (f.state == CARRIED)
        {
            PlayerInfo *p = game.FindPlayer(f.carrier);
            if (!Alive(p, this) || p->team != Other(side))
            {
                const bool here = p && p->mp == this && p->pawn;
                FlagDrop(side, here ? p->pawn : NULL);
                Tell({p ? Name(p) : chat::Part{"Somebody", -1}, {" dropped the ", -1}, Name(side)}, sfx_keyup);
                continue;
            }
            // put down for a team mate, with the button that also flies down
            const bool pressed = p->cmd.buttons & ticcmd_t::BT_FLYDOWN;
            if (pressed && f.may_drop && !(p->pawn->eflags & MFE_FLY))
            {
                FlagDrop(side, p->pawn);
                f.dropper = p->number;
                f.mo->vel.x = 8 * Cos(p->pawn->yaw);
                f.mo->vel.y = 8 * Sin(p->pawn->yaw);
                f.mo->vel.z = 5;
                Tell({Name(p), {" put down the ", -1}, Name(side)}, sfx_keyup);
                continue;
            }
            f.may_drop |= !pressed;
            // on the back
            const PlayerPawn *w = p->pawn;
            vec_t<fixed_t> to = w->pos;
            to.x -= 14 * Cos(w->yaw);
            to.y -= 14 * Sin(w->yaw);
            FlagSetPosition(f.mo, to);
            f.mo->yaw = w->yaw;
            f.mo->floorz = w->floorz;
            f.mo->ceilingz = w->ceilingz;

            const Flag &own = flags[Other(side)];
            if (own.state == HOME && Touches(w, own.mo))
            {
                p->captures++;
                story.last = p->name;
                story.health = w->health;
                if (size_t(p->team) < game.teams.size())
                    game.teams[p->team]->score++;
                FlagHome(side);
                Tell({Name(p), {" brought the ", -1}, Name(side), {" home", -1}}, sfx_powerup);
            }
            continue;
        }
        if (f.state == DROPPED && --f.tics <= 0)
        {
            FlagHome(side);
            Tell({{"The ", -1}, Name(side), {" is back", -1}}, sfx_itemrespawn);
            continue;
        }
        for (PlayerInfo *p : players)
        {
            if (!Alive(p, this) || !Touches(p->pawn, f.mo))
                continue;
            if (f.dropper == p->number && f.tics > cv_flagreturn.value * TICRATE - DROPPER_WAITS)
                continue;
            const Touch what = Touched(f.state, side, p->team);
            if (what == TAKE)
            {
                f.state = CARRIED;
                f.carrier = p->number;
                f.tics = f.dropper = 0;
                f.may_drop = false;
                f.mo->flags |= MF_NOGRAVITY | MF_NOCLIPLINE | MF_NOCLIPTHING;
                f.mo->SetState(StateOf(side, CARRIED));
                Tell({Name(p), {" took the ", -1}, Name(side)}, sfx_weaponup);
            }
            else if (what == RETURN)
            {
                p->returns++;
                FlagHome(side);
                Tell({Name(p), {" returned the ", -1}, Name(side)}, sfx_itemrespawn);
            }
            if (what != NOTHING)
                break;
        }
    }
}

// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id:$
//
// Copyright (C) 2007-2008 by DooM Legacy Team.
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
/// \brief Map environmental effects.

#include "g_game.h"
#include "chex.h"
#include "p_effects.h"
#include "m_archive.h"
#include "g_actor.h"
#include "g_decorate.h"
#include "g_map.h"
#include "g_mapinfo.h"
#include "p_spec.h"

#include "m_random.h"
#include "r_data.h"
#include "sounds.h"

/// When something disturbs a liquid surface, we get a splash.
DActor *Map::SpawnSplash(const vec_t<fixed_t> &pos,
                         fixed_t z,
                         int sound,
                         mobjtype_t base,
                         mobjtype_t chunk,
                         bool randtics)
{
    // spawn a base splash
    DActor *p = SpawnDActor(pos.x, pos.y, z, base);
    S_StartSound(p, sound);

    if (randtics)
    {
        p->tics -= P_Random() & 3;

        if (p->tics < 1)
            p->tics = 1;
    }

    if (chunk == MT_NONE)
        return p;

    // and possibly an additional chunk
    p = SpawnDActor(pos.x, pos.y, z, chunk);
    return p;
}

/*!
  Spawn a blood sprite with falling z movement, at given location.
  The duration and first sprite frame depends on the damage level.
  The more damage, the longer is the sprite animation
*/
DActor *Map::SpawnBlood(const vec_t<fixed_t> &r, int damage)
{
    // 1x p_mobj.c:4412: the exact P_Random sequence matters for sync with 1x
    // (z offset, then xy momentum with EV_legacy >= 128, then the tic count).
    DActor *th = SpawnDActor(r.x, r.y, r.z + fixed_t(P_SignedRandom() << 10, true), MT_BLOOD);

    {
        // 1x p_mobj.c:4420: the random xy momentum exists from version 128
        int rx = (game.demoversion >= 128) ? P_SignedRandom() : 0;
        int ry = (game.demoversion >= 128) ? P_SignedRandom() : 0;
        fixed_t mx(rx << 12, true);
        fixed_t my(ry << 12, true);
        th->vel.Set(mx, my, fixed_t(2));
        // 1x P_SpawnBlood: less violence in Chex Quest
        if (D_IsChexQuest())
            th->vel.Set(mx / 8, my / 8, fixed_t(2) / 4);
    }
    th->tics -= P_Random() & 3;

    if (th->tics < 1)
        th->tics = 1;

    if (damage <= 12 && damage >= 9)
        th->SetState(S_BLOOD2);
    else if (damage < 9)
        th->SetState(S_BLOOD3);

    return th;
}

/// When player gets hurt by lava/slime, spawn at feet.
void Map::SpawnSmoke(const vec_t<fixed_t> &r)
{
    // 1x p_mobj.c:3248: feet smoke starts at legacy 1.25. A vanilla demo never
    // spawns it, and the four PP_Random calls are the gameplay stream.
    if (game.demoversion < 125)
        return;

    vec_t<fixed_t> p = r;
    p.x -= fixed_t(int(P_Random() & 8) + 4);
    p.y -= fixed_t(int(P_Random() & 8) + 4);
    p.z += fixed_t(int(P_Random() & 3));

    DActor *th = SpawnDActor(p, MT_SMOK);
    th->vel.z = 1;
    th->tics -= P_Random() & 3;

    if (th->tics < 1)
        th->tics = 1;
}

/// Spawn a "puff" sprite denoting a weapon hitting a thing/wall.
void Map::SpawnPuff(const vec_t<fixed_t> &r, mobjtype_t pufftype, bool hit_thing)
{
    Ripple(r, 0.7f); // a shot into shallow water
    vec_t<fixed_t> p = r;
    // 1x p_mobj.c:4173: z += PP_SignedRandom(pr_spawnpuff) << 10 (play RNG, +-4 units)
    p.z += P_SignedRandom() / 64.0f;

    DActor *puff = SpawnDActor(p, pufftype);

    if (hit_thing && puff->info->seesound)
        S_StartSound(puff, puff->info->seesound); // Hit thing sound
    else if (puff->info->attacksound)
        S_StartSound(puff, puff->info->attacksound);

    switch (pufftype)
    {
        case MT_PUFF:
            puff->tics -= P_Random() & 3;
            if (puff->tics < 1)
                puff->tics = 1;

            // TODO Doom fist puffs used this (smaller puff, avoid sparks): puff->SetState(S_PUFF3);
            // fallthru
        case MT_PUNCHPUFF:
        case MT_BEAKPUFF:
        case MT_STAFFPUFF:
            puff->vel.z = 1;
            break;
        case MT_HAMMERPUFF:
        case MT_GAUNTLETPUFF1:
        case MT_GAUNTLETPUFF2:
            puff->vel.z = 0.8f;
            break;
        default:
            break;
    }
}

//========================================================
//  Hexen lightning effect
//========================================================

MapEffect::MapEffect(Map *m)
{
    mp = m;

    if (!m->info->lightning)
        return;

    sector_t *s = m->sectors;
    sectorflash_t f = {NULL, 0};
    for (int i = 0; i < m->numsectors; i++)
    {
        if (s[i].SkyCeiling() || s[i].special == SS_IndoorLightning1 ||
            s[i].special == SS_IndoorLightning2)
        {
            f.sec = &s[i];
            flash_sectors.push_back(f);
        }
    }

    if (flash_sectors.empty())
    {
        m->info->lightning = false; // no way to see the flashes
        return;
    }

    flash_duration = 0;
    flash_delay = ((P_Random() & 15) + 5) * TICRATE; // first flash
}

void MapEffect::Archive(LArchive &a)
{
    a << flash_duration << flash_delay;
    // the same map makes the same list of sectors
    for (sectorflash_t &f : flash_sectors)
        a << f.orig_light;

    if (!a.IsStoring() && flash_duration > 0)
        mp->skytexture = materials.Get(mp->info->sky2.c_str(), TEX_wall); // in mid flash
}

bool MapEffect::Force()
{
    flash_delay = 0;
    return true;
}

void MapEffect::LightningFlash()
{
    // Same state machine as vanilla Hexen's P_UpdateSpecials/P_LightningFlash: the delay only
    // counts down while no flash is showing, and the next delay is rolled right after a flash starts.
    // The order and number of P_Random calls must match for demos to stay in sync.
    if (flash_delay && flash_duration <= 0)
    {
        flash_delay--;
        return;
    }

    if (flash_duration > 0)
    {
        flash_duration--;
        int n = flash_sectors.size();
        if (flash_duration > 0)
        {
            // flash is fading
            for (int i = 0; i < n; i++)
            {
                sector_t *s = flash_sectors[i].sec;
                if (flash_sectors[i].orig_light < s->lightlevel - 4)
                    s->lightlevel -= 4;
            }
        }
        else
        {
            // flash is over, return pre-flash light levels
            for (int i = 0; i < n; i++)
                flash_sectors[i].sec->lightlevel = flash_sectors[i].orig_light;

            mp->skytexture = materials.Get(mp->info->sky1.c_str(), TEX_wall); // set default sky
        }
        return;
    }

    // new flash
    flash_duration = (P_Random() & 7) + 8;
    short flash = 200 + (P_Random() & 31);

    int n = flash_sectors.size();
    for (int i = 0; i < n; i++)
    {
        sector_t *s = flash_sectors[i].sec;
        flash_sectors[i].orig_light = s->lightlevel; // record current lightlevel

        // add more light
        if (s->special == SS_IndoorLightning1)
            s->lightlevel += 64;
        else if (s->special == SS_IndoorLightning2)
            s->lightlevel += 32;
        else
            s->lightlevel = flash;

        // clamp between original light level and flash level
        s->lightlevel = max(min(s->lightlevel, flash), flash_sectors[i].orig_light);
    }

    mp->skytexture = materials.Get(mp->info->sky2.c_str(), TEX_wall); // set alternate sky
    S_StartAmbSound(NULL, SFX_THUNDER_CRASH);

    // how soon will we get the next flash?
    if (!flash_delay)
    {
        if (P_Random() < 50)
            flash_delay = (P_Random() & 15) + 16; // rapid second flash
        else
        {
            if (P_Random() < 128 && !(mp->maptic & 32))
                flash_delay = ((P_Random() & 7) + 2) * TICRATE;
            else
                flash_delay = ((P_Random() & 15) + 5) * TICRATE;
        }
    }
}

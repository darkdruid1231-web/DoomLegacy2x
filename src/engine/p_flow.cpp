// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// Copyright (C) 2026 by DooM Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief The waters of a level whose kind it says: where they are wet, and where other water falls into them.

#include <algorithm>
#include <cmath>

#include "g_map.h"
#include "p_flow.h"
#include "r_defs.h"
#include "safe/bytes.h"

/// The water of this control sector in a sector, as it stands above the floor.
static const ffloor_t *WaterOf(const sector_t *sector, int control)
{
    if (sector)
        for (const ffloor_t *f = sector->ffloors; f; f = f->next)
            if (f->secnum == control && *f->topheight > sector->floorheight)
                return f;
    return nullptr;
}

/// Other water comes down through the surface of this one.
static bool FallsInto(const sector_t *sector, const ffloor_t *water)
{
    for (const ffloor_t *f = sector->ffloors; f; f = f->next)
        if ((f->flags & FF_SWIMMABLE) && *f->topheight > *water->topheight && *f->bottomheight < *water->topheight)
            return true;
    return false;
}

const WaterFlow &Map::Flow(int control) const
{
    for (size_t i = 0; i < flows.size(); i++)
        if (flows.at(i).sector == control)
            return flows.at(i);
    return unsaid;
}

/// When all the water of the level is there, it finds its way.
void Map::SpawnWaterFlows()
{
    flows.clear();
    rings.clear();
    for (int i = 0; i < numsectors; i++)
        for (const ffloor_t *f = safe::item(sectors, numsectors, i)->ffloors; f; f = f->next)
            if (f->flags & FF_SWIMMABLE)
                AddWaterFlow(f->secnum, safe::load_u8(f->master->args, 5, 2));
}

void Map::AddWaterFlow(int control, int said)
{
    if (!(said & 15) || (said & 15) == WATER_FALL || Flow(control).kind != WATER_ANY)
        return;
    WaterFlow f;
    f.sector = control;
    f.kind = said & 15;
    const float to = (said >> 4) * float(M_PI) / 8;
    f.wind_x = std::cos(to);
    f.wind_y = std::sin(to);

    float right = -1e9f, high = -1e9f;
    f.left = f.low = 1e9f;
    for (int i = 0; i < numlines; i++)
    {
        const line_t *l = safe::item(lines, numlines, i);
        if (!WaterOf(l->frontsector, control) && !WaterOf(l->backsector, control))
            continue;
        const float x1 = l->v1->x.Float(), y1 = l->v1->y.Float(), x2 = l->v2->x.Float(), y2 = l->v2->y.Float();
        f.left = std::min(f.left, std::min(x1, x2));
        f.low = std::min(f.low, std::min(y1, y2));
        right = std::max(right, std::max(x1, x2));
        high = std::max(high, std::max(y1, y2));
    }
    if (right < f.left)
        return; // it is nowhere
    f.cell = std::max(20.0f, std::max(right - f.left, high - f.low) / 160);
    f.left -= f.cell;
    f.low -= f.cell;
    f.columns = int((right - f.left) / f.cell) + 2;
    f.rows = int((high - f.low) / f.cell) + 2;
    const int size = f.columns * f.rows;
    std::vector<char> wet(size, 0), jets(size, 0);
    for (int i = 0; i < size; i++)
    {
        const int c = i % f.columns, r = i / f.columns;
        if (c == 0 || r == 0 || c == f.columns - 1 || r == f.rows - 1)
            continue;
        const fixed_t x(f.left + (c + 0.5f) * f.cell), y(f.low + (r + 0.5f) * f.cell);
        const sector_t *s = GetSubsector(x, y)->sector;
        if (const ffloor_t *w = WaterOf(s, control))
        {
            wet.at(i) = 1;
            jets.at(i) = FallsInto(s, w);
        }
    }
    f.Run(wet, jets);
    flows.push_back(f);
}

void Map::Ripple(const vec_t<fixed_t> &pos, float strength)
{
    if (flows.empty())
        return;
    for (const ffloor_t *f = GetSubsector(pos.x, pos.y)->sector->ffloors; f; f = f->next)
    {
        const int kind = Flow(f->secnum).kind;
        if ((kind != WATER_POND && kind != WATER_LAKE) || pos.z > *f->topheight || pos.z < *f->bottomheight)
            continue;
        WaterRing r;
        r.sector = f->secnum;
        r.x = pos.x.Float();
        r.y = pos.y.Float();
        r.strength = strength;
        r.born = maptic;
        for (size_t i = 0; i < rings.size(); i++)
            if (rings.at(i).born == r.born && rings.at(i).x == r.x && rings.at(i).y == r.y)
                return; // the same one, seen twice in a tic
        if (rings.size() >= size_t(WaterRing::MOST))
            rings.erase(rings.begin());
        rings.push_back(r);
        return;
    }
}

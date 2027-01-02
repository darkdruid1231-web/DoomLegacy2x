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
/// \brief The liquids on the floors of a level (p_liquid.h).

#include <algorithm>
#include <cmath>

#include "p_liquid.h"

int LiquidOfFlat(const std::string &name)
{
    if (name.size() < 2)
        return LIQUID_NONE;
    // the last figure counts the pictures of the animation
    const std::string stem = name.substr(0, name.size() - 1);
    const char last = name.back();
    if (last < '1' || last > '9')
        return LIQUID_NONE;
    if (stem == "NUKAGE")
        return LIQUID_ACID;
    if (stem == "LAVA" || stem == "FLATHUH" || stem == "FLTLAVA") // Doom, and two of Heretic
        return LIQUID_LAVA;
    if (stem == "X_00" && last <= '4') // Hexen
        return LIQUID_LAVA;
    return LIQUID_NONE;
}

bool LiquidMap::Begin(const std::vector<line_t> &lines, const std::vector<int> &liquids)
{
    liquid_of = liquids;
    pool_of.assign(liquids.size(), -1);
    pools.clear();
    shore.clear();
    columns = rows = 0;
    float right = -1e9f, high = -1e9f;
    left = low = 1e9f;
    std::vector<line_t> banks;
    for (const line_t &l : lines)
    {
        const int a = LiquidAt(l.front), b = LiquidAt(l.back);
        if (!a && !b)
            continue;
        left = std::min(left, std::min(l.x1, l.x2));
        low = std::min(low, std::min(l.y1, l.y2));
        right = std::max(right, std::max(l.x1, l.x2));
        high = std::max(high, std::max(l.y1, l.y2));
        if (a != b)
            banks.push_back(l);
    }
    if (right < left)
        return false;
    cell = std::max(16.0f, std::max(right - left, high - low) / 500);
    left -= cell * 2;
    low -= cell * 2;
    columns = int((right - left) / cell) + 3;
    rows = int((high - low) / cell) + 3;
    shore.assign(Spots(), +REACH);

    // each bank tells the spots near it
    for (const line_t &l : banks)
    {
        const float dx = l.x2 - l.x1, dy = l.y2 - l.y1, length = std::max(dx * dx + dy * dy, 0.01f);
        const int c0 = std::max(0, int((std::min(l.x1, l.x2) - REACH - left) / cell));
        const int c1 = std::min(columns - 1, int((std::max(l.x1, l.x2) + REACH - left) / cell));
        const int r0 = std::max(0, int((std::min(l.y1, l.y2) - REACH - low) / cell));
        const int r1 = std::min(rows - 1, int((std::max(l.y1, l.y2) + REACH - low) / cell));
        for (int r = r0; r <= r1; r++)
            for (int c = c0; c <= c1; c++)
            {
                const int i = r * columns + c;
                const float x = X(i) - l.x1, y = Y(i) - l.y1;
                const float along = std::min(1.0f, std::max(0.0f, (x * dx + y * dy) / length));
                shore.at(i) = std::min(shore.at(i), std::hypot(x - along * dx, y - along * dy));
            }
    }
    return true;
}

/// Everything that hangs together with this spot is one pool.
void LiquidMap::Gather(int spot, const std::vector<int> &sector_at, std::vector<int> &pool_at)
{
    const int number = int(pools.size()), liquid = LiquidAt(sector_at.at(spot));
    std::vector<int> open(1, spot);
    pool_at.at(spot) = number;
    double n = 0, x = 0, y = 0, xx = 0, xy = 0, yy = 0;
    float deep = 0;
    while (!open.empty())
    {
        const int i = open.back(), c = i % columns, r = i / columns;
        open.pop_back();
        n += 1;
        x += c;
        y += r;
        xx += double(c) * c;
        xy += double(c) * r;
        yy += double(r) * r;
        deep = std::max(deep, shore.at(i));
        for (const int next : {c > 0 ? i - 1 : i, c + 1 < columns ? i + 1 : i, r > 0 ? i - columns : i,
                               r + 1 < rows ? i + columns : i})
            if (pool_at.at(next) < 0 && LiquidAt(sector_at.at(next)) == liquid)
            {
                pool_at.at(next) = number;
                open.push_back(next);
            }
    }
    pool_t p;
    p.liquid = liquid;
    p.area = float(n) * cell * cell;
    p.width = std::max(2 * deep, cell);
    // as long as this if it were straight and as wide everywhere
    const float length = p.area / p.width;
    if (length >= 5 * p.width && p.width <= 420)
        p.place = RIVER;
    else if (p.area >= 700 * 700)
        p.place = LAKE;
    xx -= x * x / n;
    xy -= x * y / n;
    yy -= y * y / n;
    const double turn = 0.5 * std::atan2(2 * xy, xx - yy);
    p.way_x = float(std::cos(turn));
    p.way_y = float(std::sin(turn));
    pools.push_back(p);
}

void LiquidMap::Finish(const std::vector<int> &sector_at)
{
    std::vector<int> pool_at(Spots(), -1), most(liquid_of.size(), 0);
    for (int i = 0; i < Spots(); i++)
        if (LiquidAt(sector_at.at(i)) && pool_at.at(i) < 0)
            Gather(i, sector_at, pool_at);

    // a sector can have parts in several pools: the one with most of it counts
    std::vector<std::vector<int>> parts(liquid_of.size());
    for (int i = 0; i < Spots(); i++)
        if (pool_at.at(i) >= 0)
            parts.at(sector_at.at(i)).push_back(pool_at.at(i));
    for (size_t s = 0; s < parts.size(); s++)
    {
        std::vector<int> in = parts.at(s);
        std::sort(in.begin(), in.end());
        int run = 0;
        for (size_t k = 0; k < in.size(); k++)
        {
            run = k > 0 && in.at(k) == in.at(k - 1) ? run + 1 : 1;
            if (run > most.at(s))
            {
                most.at(s) = run;
                pool_of.at(s) = in.at(k);
            }
        }
        // too narrow for the spots
        if (pool_of.at(s) < 0 && liquid_of.at(s))
        {
            pool_t p;
            p.liquid = liquid_of.at(s);
            pool_of.at(s) = int(pools.size());
            pools.push_back(p);
        }
    }

    // the other side of a bank counts down, so that the line between is where it should be
    for (int i = 0; i < Spots(); i++)
        if (!LiquidAt(sector_at.at(i)))
            shore.at(i) = -shore.at(i);
}

int LiquidMap::PoolOf(int sector) const
{
    return sector < 0 || size_t(sector) >= pool_of.size() ? -1 : pool_of.at(sector);
}

float LiquidMap::Shore(float x, float y) const
{
    if (shore.empty())
        return 0;
    const float u = std::min(columns - 1.001f, std::max(0.0f, (x - left) / cell - 0.5f));
    const float v = std::min(rows - 1.001f, std::max(0.0f, (y - low) / cell - 0.5f));
    const int i = int(v) * columns + int(u);
    const float right = u - int(u), up = v - int(v);
    return (shore.at(i) * (1 - right) + shore.at(i + 1) * right) * (1 - up) +
           (shore.at(i + columns) * (1 - right) + shore.at(i + columns + 1) * right) * up;
}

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
    if (name == "X_009" || name == "X_010" || name == "X_011")
        return LIQUID_SWAMP;
    if (last < '1' || last > '9')
        return LIQUID_NONE;
    if (stem == "NUKAGE")
        return LIQUID_ACID;
    if (stem == "LAVA" || stem == "FLATHUH" || stem == "FLTLAVA") // Doom, and two of Heretic
        return LIQUID_LAVA;
    if (stem == "FWATER")
        return LIQUID_BLUE;
    if (stem == "FLTWAWA" || stem == "FLTFLWW" || stem == "SWATER")
        return LIQUID_WATER;
    if (stem == "FLTSLUD")
        return LIQUID_SWAMP;
    if (stem == "BLOOD")
        return LIQUID_BLOOD;
    if (stem == "RROCK0" && last >= '5' && last <= '8')
        return LIQUID_ROCK;
    if (stem == "SLIME0" && last <= '8') // four higher it is rock that glows
        return LIQUID_SILT;
    if (stem == "X_00") // Hexen
        return last <= '4' ? LIQUID_LAVA : last <= '8' ? LIQUID_BLUE : LIQUID_NONE;
    if (stem == "X_01" && last >= '2' && last <= '6')
        return LIQUID_BLOOD;
    if (stem == "F_08" && last >= '4' && last <= '8')
        return LIQUID_BLUE;
    return LIQUID_NONE;
}

/// \param first number of the first patch
static fall_art_t FallArt(int liquid, const std::string &patch, int first, int number, int pictures)
{
    fall_art_t art;
    if (number < 1 || number > pictures)
        return art;
    art.liquid = liquid;
    art.patch = patch + std::to_string(first + number - 1);
    return art;
}

fall_art_t LiquidOfWall(const std::string &name)
{
    if (name.empty())
        return fall_art_t();
    const std::string stem = name.substr(0, name.size() - 1);
    const int number = name.at(name.size() - 1) - '0';
    if (stem == "SFALL")
        return FallArt(LIQUID_ACID, stem, 1, number, 4);
    if (stem == "BFALL")
        return FallArt(LIQUID_BLOOD, stem, 1, number, 4);
    if (stem == "WFALL") // Freedoom
        return FallArt(LIQUID_BLUE, stem, 1, number, 4);
    if (stem == "CRACKLE") // Doom II
        return FallArt(LIQUID_CRACKS, "RW44_", 1, number, 4);
    if (stem == "WATRWAL") // Heretic
        return FallArt(LIQUID_WATER, "WLLWTFL", 1, number, 3);
    if (stem == "LAVAFL")
        return FallArt(LIQUID_LAVA, "WLLLVFL", 1, number, 3);
    if (stem == "X_WATER") // Hexen
        return FallArt(LIQUID_BLUE, "W_", 241, number, 4);
    if (stem == "X_FIRE0")
        return FallArt(LIQUID_LAVA, "W_", 245, number, 4);
    if (stem == "X_SWMP")
        return FallArt(LIQUID_SWAMP, "W_", 249, number, 3);
    if (stem == "X_SWR")
        return FallArt(LIQUID_SWAMP, "W_", 252, number, 3);
    return fall_art_t();
}

bool LiquidMap::Begin(const std::vector<line_t> &lines, const std::vector<int> &liquids)
{
    liquid_of = liquids;
    pool_of.assign(liquids.size(), -1);
    swamp = std::find(liquids.begin(), liquids.end(), int(LIQUID_SWAMP)) != liquids.end();
    pools.clear();
    spots.clear();
    lights.clear();
    lit.clear();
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
    // their light goes farther, up to where the level ends
    lit_t level_box;
    for (const line_t &l : lines)
    {
        level_box.x1 = std::min(level_box.x1, std::min(l.x1, l.x2));
        level_box.y1 = std::min(level_box.y1, std::min(l.y1, l.y2));
        level_box.x2 = std::max(level_box.x2, std::max(l.x1, l.x2));
        level_box.y2 = std::max(level_box.y2, std::max(l.y1, l.y2));
    }
    left = std::max(left - LIGHT, level_box.x1);
    low = std::max(low - LIGHT, level_box.y1);
    right = std::min(right + LIGHT, level_box.x2);
    high = std::min(high + LIGHT, level_box.y2);
    cell = std::max(16.0f, std::max(right - left, high - low) / 500);
    left -= cell * 2;
    low -= cell * 2;
    columns = int((right - left) / cell) + 3;
    rows = int((high - low) / cell) + 3;
    WaterFlow::spot_t open;
    open.shore = REACH;
    spots.assign(Spots(), open);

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
                spots.at(i).shore = std::min(spots.at(i).shore, std::hypot(x - along * dx, y - along * dy));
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
        deep = std::max(deep, spots.at(i).shore);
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

/// The eight spots next to this one, and it again for those beyond the edge.
std::vector<int> LiquidMap::Around(int spot) const
{
    const int c = spot % columns, r = spot / columns;
    std::vector<int> next;
    for (int y = -1; y <= 1; y++)
        for (int x = -1; x <= 1; x++)
            if (x || y)
                next.push_back(c + x < 0 || c + x >= columns || r + y < 0 || r + y >= rows ? spot : spot + y * columns + x);
    return next;
}

/// How far it is from one spot to the others of its pool, through it.
/// \param[out] last the farthest
std::vector<float> LiquidMap::Along(int from, const std::vector<int> &pool_at, int &last) const
{
    const int pool = pool_at.at(from);
    std::vector<float> way(Spots(), 1e9f);
    std::vector<std::vector<int>> wave(1, std::vector<int>(1, from)); // by distance, in half cells
    way.at(from) = 0;
    last = from;
    for (size_t k = 0; k < wave.size(); k++)
        for (size_t n = 0; n < wave.at(k).size(); n++)
        {
            const int i = wave.at(k).at(n);
            const float here = way.at(i);
            if (size_t(here * 2) != k)
                continue; // it was reached on a shorter way since
            last = i;
            const std::vector<int> next = Around(i);
            for (size_t d = 0; d < next.size(); d++)
            {
                const int j = next.at(d);
                const float there = here + (d == 1 || d == 3 || d == 4 || d == 6 ? 1.0f : 1.41f);
                if (pool_at.at(j) != pool || way.at(j) <= there)
                    continue;
                way.at(j) = there;
                if (wave.size() <= size_t(there * 2))
                    wave.resize(size_t(there * 2) + 1);
                wave.at(size_t(there * 2)).push_back(j);
            }
        }
    return way;
}

/// A river flows from one of its ends to the other, around every bend.  Which way, its currents say.
void LiquidMap::Flow(int pool, const std::vector<int> &in, const std::vector<int> &pool_at,
                     const std::vector<int> &sector_at, const std::vector<current_t> &currents)
{
    int end = 0, other = 0;
    Along(in.at(0), pool_at, end);
    const std::vector<float> way = Along(end, pool_at, other);
    // who is next to whom, eight for each, -1 for what is not in the pool
    std::vector<int> place(Spots(), -1), next;
    std::vector<float> far_off;
    for (size_t n = 0; n < in.size(); n++)
    {
        place.at(in.at(n)) = int(n);
        far_off.push_back(way.at(in.at(n)));
    }
    for (const int i : in)
        for (const int j : Around(i))
            next.push_back(j == i ? -1 : place.at(j));
    // the same across the river: then it runs along its banks
    const float across = pools.at(pool).width / cell;
    for (int pass = int(std::min(160.0f, 10 + across * across / 2)); pass > 0; pass--)
    {
        std::vector<float> even;
        for (size_t n = 0; n < in.size(); n++)
        {
            float sum = far_off.at(n), many = 1;
            for (size_t d = 0; d < 8; d++)
                if (next.at(n * 8 + d) >= 0)
                {
                    sum += far_off.at(next.at(n * 8 + d));
                    many++;
                }
            even.push_back(sum / many);
        }
        far_off.swap(even);
    }
    float agree = 0;
    for (size_t n = 0; n < in.size(); n++)
    {
        float x = 0, y = 0;
        for (size_t d = 0; d < 8; d++)
        {
            const int j = next.at(n * 8 + d), k = int(d) + (d > 3); // the middle of the nine is left out
            if (j < 0)
                continue;
            x += (far_off.at(j) - far_off.at(n)) * (k % 3 - 1);
            y += (far_off.at(j) - far_off.at(n)) * (k / 3 - 1);
        }
        const float length = std::max(0.0001f, std::hypot(x, y));
        spots.at(in.at(n)).x = x / length;
        spots.at(in.at(n)).y = y / length;
    }
    for (const current_t &c : currents)
        for (const int i : in)
            if (sector_at.at(i) == c.sector)
                agree += spots.at(i).x * c.x + spots.at(i).y * c.y;
    pool_t p = pools.at(pool);
    float x = 0, y = 0;
    for (const int i : in)
    {
        WaterFlow::spot_t s = spots.at(i);
        // slower at the banks
        const float speed = SLOW * (agree < 0 ? -1 : 1) * (0.35f + 0.65f * std::min(1.0f, s.shore / (0.3f * p.width)));
        s.x *= speed;
        s.y *= speed;
        s.foam = 0.35f + 0.15f * std::max(0.0f, 1 - s.shore / 60);
        x += s.x;
        y += s.y;
        spots.at(i) = s;
    }
    const float length = std::hypot(x, y);
    if (length > 0.001f)
    {
        p.way_x = x / length;
        p.way_y = y / length;
    }
    pools.at(pool) = p;
}

void LiquidMap::Finish(const std::vector<int> &sector_at, const std::vector<current_t> &currents)
{
    std::vector<int> pool_at(Spots(), -1), most(liquid_of.size(), 0);
    for (int i = 0; i < Spots(); i++)
        if (LiquidAt(sector_at.at(i)) && pool_at.at(i) < 0)
            Gather(i, sector_at, pool_at);
    std::vector<std::vector<int>> spots_in(pools.size());
    for (int i = 0; i < Spots(); i++)
        if (pool_at.at(i) >= 0)
            spots_in.at(pool_at.at(i)).push_back(i);
    for (size_t k = 0; k < pools.size(); k++)
        if (pools.at(k).place == RIVER)
            Flow(int(k), spots_in.at(k), pool_at, sector_at, currents);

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
            spots.at(i).shore = -spots.at(i).shore;
}

/// True if the way between two spots goes through one of these lines.
bool LiquidMap::Crosses(int a, int b, const std::vector<int> &walls, const std::vector<line_t> &lines) const
{
    const float ax = X(a), ay = Y(a), bx = X(b), by = Y(b);
    for (const int w : walls)
    {
        const line_t l = lines.at(w);
        const float s1 = (l.x2 - l.x1) * (ay - l.y1) - (l.y2 - l.y1) * (ax - l.x1);
        const float s2 = (l.x2 - l.x1) * (by - l.y1) - (l.y2 - l.y1) * (bx - l.x1);
        const float t1 = (bx - ax) * (l.y1 - ay) - (by - ay) * (l.x1 - ax);
        const float t2 = (bx - ax) * (l.y2 - ay) - (by - ay) * (l.x2 - ax);
        if ((s1 > 0) != (s2 > 0) && (t1 > 0) != (t2 > 0))
            return true;
    }
    return false;
}

void LiquidMap::Shine(const std::vector<line_t> &lines, const std::vector<int> &sector_at, const std::vector<place_of_t> &sectors)
{
    // which pools do: lava, acid and water.  A whole lake of it in the open is lost in the light of the sky.
    std::vector<float> dark(pools.size(), 0), all(pools.size(), 0);
    for (int i = 0; i < Spots(); i++)
    {
        const int s = sector_at.at(i), pool = PoolOf(s);
        if (pool < 0)
            continue;
        all.at(pool) += 1;
        dark.at(pool) += !sectors.at(s).sky;
    }
    bool any = false;
    for (size_t k = 0; k < pools.size(); k++)
    {
        pool_t p = pools.at(k);
        p.lights = p.liquid != LIQUID_BLOOD && p.liquid != LIQUID_SILT && p.liquid != LIQUID_SWAMP && all.at(k) > 0 &&
                   (p.place != LAKE || p.liquid == LIQUID_ACID || dark.at(k) > all.at(k) / 2);
        any = any || p.lights;
        pools.at(k) = p;
    }
    if (!any)
        return;

    // the walls near each spot
    std::vector<std::vector<int>> walls(Spots());
    std::vector<int> newest(Spots(), -1);
    for (size_t n = 0; n < lines.size(); n++)
    {
        const line_t l = lines.at(n);
        if (l.front >= 0 && l.back >= 0 && l.open)
            continue;
        const int steps = int(std::hypot(l.x2 - l.x1, l.y2 - l.y1) / (cell * 0.5f)) + 1;
        int last = -1;
        for (int k = 0; k <= steps; k++)
        {
            const float x = l.x1 + (l.x2 - l.x1) * k / steps, y = l.y1 + (l.y2 - l.y1) * k / steps;
            const int c = int(std::floor((x - left) / cell)), r = int(std::floor((y - low) / cell));
            if (c < 0 || c >= columns || r < 0 || r >= rows || r * columns + c == last)
                continue;
            last = r * columns + c;
            if (newest.at(last) != int(n))
                walls.at(last).push_back(int(n));
            newest.at(last) = int(n);
            for (const int i : Around(last))
                if (i != last && newest.at(i) != int(n))
                {
                    walls.at(i).push_back(int(n));
                    newest.at(i) = int(n);
                }
        }
    }

    lights.assign(Spots(), light_t());
    lit.assign(pools.size(), lit_t());
    std::vector<int> from(Spots(), -1);
    std::vector<std::vector<int>> wave(size_t(LIGHT / cell * 2) + 4); // by distance, in half cells
    for (int i = 0; i < Spots(); i++)
    {
        const int pool = PoolOf(sector_at.at(i));
        if (pool < 0 || !pools.at(pool).lights || spots.at(i).shore < 0)
            continue;
        light_t l;
        l.far_off = 0;
        l.height = sectors.at(sector_at.at(i)).floor;
        l.liquid = float(pools.at(pool).liquid);
        l.place = float(pools.at(pool).place);
        lights.at(i) = l;
        from.at(i) = pool;
        wave.at(0).push_back(i);
    }
    for (size_t k = 0; k < wave.size(); k++)
        for (size_t n = 0; n < wave.at(k).size(); n++)
        {
            const int i = wave.at(k).at(n);
            const light_t here = lights.at(i);
            if (size_t(here.far_off / cell * 2) != k)
                continue; // it was reached on a shorter way since
            lit_t box = lit.at(from.at(i));
            box.x1 = std::min(box.x1, X(i) - cell);
            box.y1 = std::min(box.y1, Y(i) - cell);
            box.x2 = std::max(box.x2, X(i) + cell);
            box.y2 = std::max(box.y2, Y(i) + cell);
            lit.at(from.at(i)) = box;
            const std::vector<int> next = Around(i);
            for (size_t d = 0; d < next.size(); d++)
            {
                const int j = next.at(d);
                light_t there = here;
                there.far_off += cell * (d == 1 || d == 3 || d == 4 || d == 6 ? 1.0f : 1.41f);
                if (there.far_off > LIGHT || lights.at(j).far_off <= there.far_off || Crosses(i, j, walls.at(i), lines))
                    continue;
                lights.at(j) = there;
                from.at(j) = from.at(i);
                wave.at(size_t(there.far_off / cell * 2)).push_back(j);
            }
        }
}

int LiquidMap::PoolOf(int sector) const
{
    return sector < 0 || size_t(sector) >= pool_of.size() ? -1 : pool_of.at(sector);
}

std::vector<int> LiquidMap::SectorsOf(int pool) const
{
    std::vector<int> in;
    for (size_t i = 0; i < pool_of.size(); i++)
        if (pool_of.at(i) == pool)
            in.push_back(int(i));
    return in;
}

float LiquidMap::Shore(float x, float y) const
{
    if (spots.empty())
        return 0;
    const float u = std::min(columns - 1.001f, std::max(0.0f, (x - left) / cell - 0.5f));
    const float v = std::min(rows - 1.001f, std::max(0.0f, (y - low) / cell - 0.5f));
    const int i = int(v) * columns + int(u);
    const float right = u - int(u), up = v - int(v);
    return (spots.at(i).shore * (1 - right) + spots.at(i + 1).shore * right) * (1 - up) +
           (spots.at(i + columns).shore * (1 - right) + spots.at(i + columns + 1).shore * right) * up;
}

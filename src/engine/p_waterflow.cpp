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
/// \brief How water flows between its banks: faster where it is narrow, around rocks, with foam behind them.
///
/// Made once when a level begins, only for waters whose kind the level says.  Nothing in the game depends on it.

#include <algorithm>
#include <cmath>

#include "p_flow.h"

WaterFlow::spot_t WaterFlow::At(float x, float y) const
{
    if (spots.empty())
        return spot_t();
    const float u = std::min(columns - 1.001f, std::max(0.0f, (x - left) / cell - 0.5f));
    const float v = std::min(rows - 1.001f, std::max(0.0f, (y - low) / cell - 0.5f));
    const int c = int(u), r = int(v);
    const float right = u - c, up = v - r;
    spot_t s;
    for (int i = 0; i < 4; i++)
    {
        const float part = (i & 1 ? right : 1 - right) * (i & 2 ? up : 1 - up);
        const spot_t o = spots.at(Square(c + (i & 1), r + i / 2));
        s.x += o.x * part;
        s.y += o.y * part;
        s.foam += o.foam * part;
        s.shore += o.shore * part;
    }
    return s;
}

/// The distance to dry land, there and back over the grid.
void WaterFlow::Shore(const std::vector<char> &wet)
{
    const int last = columns * rows - 1;
    for (int i = 0; i <= last; i++)
        spots.at(i).shore = wet.at(i) ? 1e6f : 0;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i <= last; i++)
        {
            const int at = pass ? last - i : i, step = pass ? 1 : -1, c = at % columns, r = at / columns;
            if (c == 0 || r == 0 || c == columns - 1 || r == rows - 1)
                continue;
            float d = spots.at(at).shore;
            d = std::min(d, spots.at(at + step).shore + cell);
            d = std::min(d, spots.at(at + step * columns).shore + cell);
            d = std::min(d, spots.at(at + step * (columns + 1)).shore + cell * 1.41f);
            d = std::min(d, spots.at(at + step * (columns - 1)).shore + cell * 1.41f);
            spots.at(at).shore = d;
        }
}

/// Water that is pushed in at one end and runs out at the other: a potential that has no slope at the banks.
void WaterFlow::Current(const std::vector<char> &wet)
{
    const int size = columns * rows;
    std::vector<float> push(size, 0.0f), along(size, 0.0f);
    float from = 1e9f, to = -1e9f;
    for (int i = 0; i < size; i++)
    {
        along.at(i) = (i % columns) * wind_x + (i / columns) * wind_y;
        if (wet.at(i))
        {
            from = std::min(from, along.at(i));
            to = std::max(to, along.at(i));
        }
    }
    const float length = std::max(1.0f, to - from), ends = length * 0.03f + 1;
    for (int i = 0; i < size; i++)
        push.at(i) = (along.at(i) - from) / length;
    for (int pass = 0; pass < 600; pass++)
        for (int i = columns; i < size - columns; i++)
        {
            if (!wet.at(i) || along.at(i) < from + ends || along.at(i) > to - ends)
                continue;
            float sum = 0, n = 0;
            for (const int o : {i - 1, i + 1, i - columns, i + columns})
                if (wet.at(o))
                {
                    sum += push.at(o);
                    n++;
                }
            if (n > 0)
                push.at(i) += (sum / n - push.at(i)) * (n == 4 ? 1.8f : 1.0f);
        }

    float all = 0, n = 0;
    for (int i = columns; i < size - columns; i++)
    {
        if (!wet.at(i))
            continue;
        const float here = push.at(i);
        const float e = wet.at(i + 1) ? push.at(i + 1) : here, w = wet.at(i - 1) ? push.at(i - 1) : here;
        const float no = wet.at(i + columns) ? push.at(i + columns) : here;
        const float so = wet.at(i - columns) ? push.at(i - columns) : here;
        spot_t &s = spots.at(i);
        s.x = e - w;
        s.y = no - so;
        all += std::hypot(s.x, s.y);
        n++;
    }
    const float usual = std::max(1e-6f, all / std::max(1.0f, n));
    for (spot_t &s : spots)
    {
        // the banks hold it back
        const float speed = std::hypot(s.x, s.y) / usual;
        const float want = std::min(2.0f, speed) * (0.35f + 0.85f * std::min(1.0f, s.shore / 260));
        const float scale = speed > 0.01f ? want / (speed * usual) : 0;
        s.x *= scale;
        s.y *= scale;
    }
}

/// White water where other water falls in and where it runs against something, carried along from there.
void WaterFlow::Foam(const std::vector<char> &wet, const std::vector<char> &jets)
{
    const size_t size = spots.size();
    std::vector<float> source(size, 0.0f), next(size, 0.0f);
    for (size_t i = 0; i < size; i++)
    {
        const spot_t s = spots.at(i);
        if (jets.at(i))
            source.at(i) = 1;
        else if (wet.at(i) && s.shore < cell * 1.6f)
            source.at(i) = std::min(0.9f, 1.3f * std::hypot(s.x, s.y));
    }
    for (int pass = 0; pass < 40; pass++)
    {
        for (size_t i = 0; i < size; i++)
        {
            const spot_t s = spots.at(i);
            const float speed = std::max(0.05f, std::hypot(s.x, s.y));
            const float x = left + (int(i) % columns + 0.5f - s.x / speed) * cell;
            const float y = low + (int(i) / columns + 0.5f - s.y / speed) * cell;
            next.at(i) = wet.at(i) ? std::max(source.at(i), At(x, y).foam * 0.955f) : 0;
        }
        for (size_t i = 0; i < size; i++)
            spots.at(i).foam = next.at(i);
    }
    // dry squares take what is beside them, so that nothing fades towards the bank
    for (int i = columns + 1; i < int(size) - columns - 1; i++)
        if (!wet.at(i))
            for (const int o : {i - 1, i + 1, i - columns, i + columns})
                if (wet.at(o))
                {
                    spots.at(i).x = spots.at(o).x;
                    spots.at(i).y = spots.at(o).y;
                    spots.at(i).foam = spots.at(o).foam;
                }
}

void WaterFlow::Run(const std::vector<char> &wet, const std::vector<char> &jets)
{
    spots.assign(wet.size(), spot_t());
    Shore(wet);
    if (kind != WATER_RIVER)
        return;
    Current(wet);
    Foam(wet, jets);
}

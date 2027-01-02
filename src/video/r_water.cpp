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
/// \brief Water that people swim in: what both renderers have to know about it.

#include <algorithm>
#include <cmath>

#include "doomdef.h"
#include "g_game.h"
#include "r_data.h"
#include "r_defs.h"
#include "r_draw.h"
#include "r_main.h"
#include "r_plane.h"
#include "r_render.h"
#include "r_water.h"
#include "safe/bytes.h"
#include "safe/cstr.h"
#include "screen.h"

float WaterClearness(float distance)
{
    return std::exp(-std::max(distance, 0.0f) * WATER_DENSITY);
}

const ffloor_t *WaterAround(const sector_t *sector, fixed_t z)
{
    if (!sector)
        return nullptr;
    for (const ffloor_t *f = sector->ffloors; f; f = f->next)
        if ((f->flags & FF_EXISTS) && (f->flags & FF_SWIMMABLE) && *f->bottomheight <= z && z < *f->topheight)
            return f;
    return nullptr;
}

int WaterLight(const ffloor_t *water)
{
    return water && water->toplightlevel ? std::min(255, std::max(0, int(*water->toplightlevel))) : 255;
}

bool WaterToTheFloor(const ffloor_t *water, const sector_t *sector)
{
    return water && sector && (water->flags & FF_SWIMMABLE) && *water->bottomheight <= sector->floorheight;
}

water_color_t WaterDepths(float r, float g, float b)
{
    // A picture of water is darker than a depth full of light, and its blue has hardly any other color in it.
    const float most = std::max(std::max(r, g), std::max(b, 0.01f));
    const float up = std::max(1.0f, 0.42f / most);
    const float pale = most * up * 0.3f;
    water_color_t c;
    c.r = std::min(1.0f, r * up * 0.7f + pale * 0.5f);
    c.g = std::min(1.0f, g * up * 0.7f + pale * 1.2f);
    c.b = std::min(1.0f, b * up * 0.7f + pale);
    return c;
}

//==================================================================
//    Software renderer
//==================================================================

static byte Mix(float from, float to, float part)
{
    return byte(std::min(255.0f, std::max(0.0f, from + (to - from) * part)));
}

/// The palette has no pale blues and greens, only grays: a mix of a wall and the water would turn gray, and
/// then blue all at once.  So each color keeps its own, darker, until it takes that of the water, and not all of
/// them do that at the same distance: the grain of a wall is in blue and brown before it is all blue.
/// \param when 0 to 1, whether this color is early or late
/// \param part how much of the water is in front of it
static byte InWater(float r, float g, float b, const water_color_t &water, float lit, float when, float part)
{
    const float most = std::max(std::max(water.r, water.g), water.b);
    const float bright = std::max(std::max(r, g), b) * 1.35f * (1 - part) + most * lit * 300 * part;
    if (part < 0.08f + 0.72f * when)
    {
        const float dim = 1 - 0.45f * part;
        return NearestColor(Mix(0, r, dim), Mix(0, g, dim), Mix(0, b, dim));
    }
    const float red = water.r / most, green = water.g / most, blue = water.b / most;
    return NearestColor(Mix(0, bright, red * red), Mix(0, bright, green * green), Mix(0, bright, blue * blue));
}

/// The number of this water's picture among the known ones.
size_t WaterView::Know(const ffloor_t *water)
{
    Material *pic = *water->toppic;
    const std::string name = safe::text(pic->GetName());
    for (size_t i = 0; i < known.size(); i++)
        if (known.at(i).name == name)
            return i;
    Texture *t = pic->tex.at(0).t;
    const size_t n = size_t(t->width) * size_t(t->height);
    const byte *px = t->GetData();
    float r = 0, g = 0, b = 0;
    for (size_t i = 0; i < n; i++)
    {
        const RGB_t c = *safe::item(vid.palette, 256, safe::load_u8(px, n, i));
        r += c.r;
        g += c.g;
        b += c.b;
    }
    const float full = std::max<size_t>(n, 1) * 255.0f;
    known_t k;
    k.name = name;
    k.color = WaterDepths(r / full, g / full, b / full);
    k.deep = InWater(0, 0, 0, k.color, 0.5f, 0, 1);
    known.push_back(k);
    return known.size() - 1;
}

void WaterView::MakeFog(const water_color_t &color, int light)
{
    const float lit = light / 255.0f, near_lit = 0.4f + 0.6f * lit;
    size_t n = 0;
    for (byte &to : sky)
    {
        const RGB_t c = *safe::item(vid.palette, 256, n++);
        to = InWater(c.r, c.g, c.b, color, lit, 0, 0.85f);
    }
    size_t i = 0;
    for (byte &to : fog)
    {
        const float part = (i / 256) / float(NUMCOLORMAPS - 1);
        const RGB_t c = *safe::item(vid.palette, 256, i % 256);
        to = InWater(c.r * near_lit, c.g * near_lit, c.b * near_lit, color, lit, ((i % 256) * 7 % 16) / 15.0f, part);
        i++;
    }
}

void WaterView::Begin(const ffloor_t *around)
{
    shores.clear();
    under = around != nullptr;
    if (!around)
        return;
    const known_t k = known.at(Know(around));
    const int light = WaterLight(around) & ~15; // a lamp that flickers does not make them anew each time
    if (fog_of == k.name && fog_light == light)
        return;
    fog_of = k.name;
    fog_light = light;
    MakeFog(k.color, light);
}

static int FogLevel(float distance)
{
    distance -= 170; // the weapon in the hands stays clear
    return std::min(NUMCOLORMAPS - 1, int(NUMCOLORMAPS * (1 - WaterClearness(distance)))) * 256;
}

void R_WaterLightTables()
{
    for (auto &row : zlight)
    {
        float at = 0.5f;
        for (int &v : row)
        {
            v = FogLevel(at * (1 << LIGHTZSHIFT));
            at += 1;
        }
    }
    const float unit = projection.Float() * (1 << LIGHTSCALESHIFT);
    for (auto &row : scalelight)
    {
        float at = 0.5f;
        for (int &v : row)
        {
            v = FogLevel(unit / at);
            at += 1;
        }
    }
}

int WaterView::Surface(const ffloor_t *water, fixed_t height, bool above, int x1, int x2, const unsigned short *top,
                       const unsigned short *bottom)
{
    if (vid.BytesPerPixel != 1 || !*safe::item(transtables, MAXTRANSTABLES, tr_transmed - 1) ||
        !*safe::item(transtables, MAXTRANSTABLES, tr_transmor - 1))
        return -1;
    mirror = above;
    deep = known.at(Know(water)).deep;
    const float depth = (*water->topheight - *water->bottomheight).Float();
    murk = !above || depth < 48 ? 0 : depth < 200 ? 1 : 2;

    // Where this water begins in each column: what is there is mirrored from there on.
    shore = 0;
    while (shore < shores.size() && shores.at(shore).height != height.value())
        shore++;
    if (shore == shores.size())
    {
        shore_t s;
        s.height = height.value();
        s.row.assign(vid.width, vid.height);
        shores.push_back(s);
    }
    int first = vid.height;
    for (int x = x1; x <= x2; x++)
    {
        const int a = *safe::item(top, MAXVIDWIDTH, x), b = *safe::item(bottom, MAXVIDWIDTH, x);
        if (a > b)
            continue;
        int &row = shores.at(shore).row.at(x);
        row = std::min(row, a);
        first = std::min(first, std::min(a - 2, mirror ? 2 * row - b - 6 : a));
    }
    return std::max(0, first);
}

/// One color over another, half of each or a fifth of the upper one.
static size_t Blend(int table, size_t over, size_t under)
{
    return safe::load_u8(*safe::item(transtables, MAXTRANSTABLES, table - 1), 256 * 256, over * 256 + under);
}

void WaterView::DrawSpan(float distance, float height, const byte *picture) const
{
    const size_t size = size_t(vid.width) * size_t(vid.height);
    const size_t texels = size_t(1) << (ds_xbits + ds_ybits);
    const int count = ds_x2 - ds_x1 + 1, y = ds_y;
    if (count <= 0 || ds_x1 < 0 || ds_x2 >= vid.width || y < 0 || y >= viewheight)
        return;

    // how much it mirrors: a lot far away, little straight below
    const float steep = height / std::sqrt(height * height + distance * distance + 1);
    const float shine = 3.2f * (1 - steep) * (1 - steep);
    // waves, by the distance and over time
    const float time = game.tic * 0.11f;
    const float wave = std::sin(distance * 0.06f + time) + std::sin(distance * 0.023f - time * 0.7f);
    const float close = std::min(1.0f, 500 / (distance + 1));
    const int bed_row = std::min(viewheight - 1, std::max(0, y + int(std::lround(wave * close))));
    const int sway = int(std::lround(wave * (0.7f + 1.8f * close)));

    const size_t columns = MAXVIDWIDTH;
    byte *row = *safe::item(ylookup, MAXVIDHEIGHT, y);
    const std::vector<int> &edge = shores.at(shore).row;
    const unsigned xmask = ((1u << ds_xbits) - 1u) << 16, ymask = (1u << ds_ybits) - 1u;
    const int xshift = 16 - ds_ybits;
    fixed_t xfrac = ds_xfrac, yfrac = ds_yfrac;
    for (int x = ds_x1; x <= ds_x2; x++)
    {
        const size_t at = *safe::item(columnofs, columns, x);
        const size_t spot = ((unsigned(xfrac.value()) & xmask) >> xshift) | (unsigned(yfrac.floor()) & ymask);
        const size_t flat = safe::load_u8(ds_source, texels, spot);
        size_t c = safe::load_u8(picture, size, size_t(bed_row) * vid.width + at);
        if (murk == 2)
            c = Blend(tr_transmed, deep, c);
        else if (murk == 1)
            c = Blend(tr_transmor, deep, c);
        c = Blend(tr_transmor, flat, c);
        if (mirror)
        {
            // three strengths, with a pattern of pixels between them
            const int grain = ((x & 1) * 2 + (y & 1) * 3) & 3;
            const int level = std::min(3, int(shine + grain * 0.25f));
            const int up = std::min(y, 2 * edge.at(x) - y + sway);
            const size_t seen = level ? safe::load_u8(picture, size, size_t(std::max(0, up)) * vid.width + at) : 0;
            if (level == 1)
                c = Blend(tr_transmor, seen, c);
            else if (level == 2)
                c = Blend(tr_transmed, seen, c);
            else if (level == 3)
                c = Blend(tr_transmor, c, seen);
        }
        safe::store_u8(row, vid.width, at, safe::load_u8(ds_colormap, 256, c));
        xfrac += ds_xstep;
        yfrac += ds_ystep;
    }
}

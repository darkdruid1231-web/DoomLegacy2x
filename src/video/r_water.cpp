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
#include "interp.h"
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

water_color_t RiverDepths(const water_color_t &still)
{
    water_color_t c;
    c.r = still.r + still.b * 0.08f;
    c.g = still.g * 1.1f + still.b * 0.3f;
    c.b = still.b * 0.6f;
    return c;
}

std::vector<byte> WaterRipples()
{
    const int WAVES = 44;
    std::vector<float> dx(RIPPLES * RIPPLES, 0.0f), dy(RIPPLES * RIPPLES, 0.0f), h(RIPPLES * RIPPLES, 0.0f);
    unsigned dice = 12345;
    for (int k = 0; k < WAVES; k++)
    {
        dice = dice * 1103515245u + 12345u;
        const float turn = ((dice >> 16) & 1023) * 2 * float(M_PI) / 1024;
        dice = dice * 1103515245u + 12345u;
        const float start = ((dice >> 16) & 1023) * 2 * float(M_PI) / 1024;
        const float many = 3 + 13 * float(k) / WAVES;
        const int u = int(std::lround(many * std::cos(turn))), v = int(std::lround(many * std::sin(turn)));
        const float steep = 1 / std::sqrt(float(WAVES));
        for (int i = 0; i < RIPPLES * RIPPLES; i++)
        {
            const float at = 2 * float(M_PI) * (u * (i % RIPPLES) + v * (i / RIPPLES)) / RIPPLES + start;
            const float c = std::cos(at) * steep;
            dx.at(i) += c * std::cos(turn);
            dy.at(i) += c * std::sin(turn);
            h.at(i) += std::sin(at) * steep;
        }
    }
    const auto eight = [](float v) { return byte(std::min(255.0f, std::max(0.0f, v * 255))); };
    std::vector<byte> px;
    for (int i = 0; i < RIPPLES * RIPPLES; i++)
    {
        px.push_back(eight(0.5f + 0.3f * dx.at(i)));
        px.push_back(eight(0.5f + 0.3f * dy.at(i)));
        px.push_back(eight(0.5f + 0.4f * h.at(i)));
        px.push_back(255);
    }
    return px;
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

/// The farthest that waves move what is mirrored, in pixels
const int MOST_PUSH = 24;

int WaterView::Surface(const ffloor_t *water, fixed_t height, bool above, int x1, int x2, const unsigned short *top,
                       const unsigned short *bottom)
{
    if (vid.BytesPerPixel != 1 || !*safe::item(transtables, MAXTRANSTABLES, tr_transmed - 1) ||
        !*safe::item(transtables, MAXTRANSTABLES, tr_transmor - 1))
        return -1;
    mirror = above;
    for (size_t i = size_t(images_first) * vid.width; i < std::min(images.size(), size_t(images_last + 1) * vid.width); i++)
        images.at(i) = 0;
    images_first = 0;
    images_last = -1;
    deep = known.at(Know(water)).deep;
    const float depth = (*water->topheight - *water->bottomheight).Float();
    if (ripples.empty())
    {
        ripples = WaterRipples();
        white = NearestColor(206, 210, 214);
    }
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
        first = std::min(first, mirror ? std::min(a, 2 * row - b) - MOST_PUSH : a - 2);
    }
    return std::max(0, first);
}

int WaterView::BankHides(const mirrored_t &thing, int x, float eye) const
{
    // The water begins at its bank.  Seen from below, as the mirror does, the edge of that hides what is behind it.
    const int edge = shores.at(shore).row.at(x);
    const float from_middle = edge - centery;
    if (thing.ground <= 0 || thing.scale * eye >= from_middle)
        return thing.first;
    return std::max(thing.first, int(edge + thing.ground * from_middle / eye));
}

bool WaterView::Mirror(mirrored_t &thing, const byte *picture, float eye)
{
    const size_t size = size_t(vid.width) * size_t(vid.height), columns = MAXVIDWIDTH;
    if (images.size() != size)
        images.assign(size, 0);
    // only what is on the screen can be drawn
    thing.first = std::max(std::max(thing.first, 0), thing.line - viewheight + 1);
    thing.last = std::min(std::min(thing.last, viewheight - 1), thing.line);
    thing.top = std::max(0, thing.top);
    thing.bottom = std::min(viewheight - 1, thing.bottom);
    if (thing.first > thing.last || thing.x1 > thing.x2 || eye <= 0)
        return false;
    eye_over = eye;
    kept.clear();
    for (int y = thing.top; y <= thing.bottom; y++)
    {
        const byte *row = *safe::item(ylookup, MAXVIDHEIGHT, y);
        for (int x = thing.x1; x <= thing.x2; x++)
            kept.push_back(safe::load_u8(row, vid.width, *safe::item(columnofs, columns, x)));
    }
    // behind it is what the water mirrors there anyway: some things can be seen through
    const std::vector<int> &edge = shores.at(shore).row;
    for (int y = thing.first; y <= thing.last; y++)
    {
        byte *row = *safe::item(ylookup, MAXVIDHEIGHT, thing.line - y);
        for (int x = thing.x1; x <= thing.x2; x++)
        {
            const size_t at = *safe::item(columnofs, columns, x);
            const int image = images.at(size_t(y) * vid.width + at);
            const int up = std::max(0, std::min(y, 2 * edge.at(x) - y));
            safe::store_u8(row, vid.width, at, image ? byte(image) : safe::load_u8(picture, size, size_t(up) * vid.width + at));
        }
    }
    return true;
}

void WaterView::Mirrored(const mirrored_t &thing)
{
    const size_t columns = MAXVIDWIDTH;
    for (int y = thing.first; y <= thing.last; y++)
    {
        const byte *row = *safe::item(ylookup, MAXVIDHEIGHT, thing.line - y);
        for (int x = thing.x1; x <= thing.x2; x++)
        {
            const size_t at = *safe::item(columnofs, columns, x);
            if (y >= BankHides(thing, x, eye_over))
                images.at(size_t(y) * vid.width + at) = 256 + safe::load_u8(row, vid.width, at);
        }
    }
    images_first = images_last < 0 ? thing.first : std::min(images_first, thing.first);
    images_last = std::max(images_last, thing.last);
    size_t n = 0;
    for (int y = thing.top; y <= thing.bottom; y++)
    {
        byte *row = *safe::item(ylookup, MAXVIDHEIGHT, y);
        for (int x = thing.x1; x <= thing.x2; x++)
            safe::store_u8(row, vid.width, *safe::item(columnofs, columns, x), kept.at(n++));
    }
}

/// One color over another, half of each or a fifth of the upper one.
static size_t Blend(int table, size_t over, size_t under)
{
    return safe::load_u8(*safe::item(transtables, MAXTRANSTABLES, table - 1), 256 * 256, over * 256 + under);
}

/// A ring on the water, as a span sees it.
struct seen_ring_t
{
    float x = 0, y = 0, wide = 0, high = 0;
};
const float RING_EDGE = 26; ///< its waves end so far from its middle

/// Where a span is read from, and how far it goes with each pixel, in the numbers of fixed_t.
struct walk_t
{
    int x = 0, y = 0, go_x = 0, go_y = 0;

    /// From one place to another in so many steps
    void Begin(float x1, float y1, float x2, float y2, int steps)
    {
        x = int(x1 * 65536);
        y = int(y1 * 65536);
        go_x = int((x2 - x1) * 65536 / steps);
        go_y = int((y2 - y1) * 65536 / steps);
    }
    void Go()
    {
        x += go_x;
        y += go_y;
    }
};

void WaterView::DrawSpan(float distance, float height, const byte *picture, const WaterFlow &flow,
                         const std::vector<WaterRing> &rings, float scale_x, float scale_y) const
{
    const size_t size = size_t(vid.width) * size_t(vid.height);
    const size_t texels = size_t(1) << (ds_xbits + ds_ybits);
    const int count = ds_x2 - ds_x1 + 1, y = ds_y;
    if (count <= 0 || ds_x1 < 0 || ds_x2 >= vid.width || y < 0 || y >= viewheight)
        return;
    const int kind = mirror ? flow.kind : WATER_ANY; // from below they are all the same
    const float time = (game.tic + Interp_Behind()) / TICRATE;

    // how much it mirrors: a lot far away, little straight below
    const float steep = height / std::sqrt(height * height + distance * distance + 1);
    const float strong = kind == WATER_POND ? 4.2f : kind == WATER_RIVER ? 2.0f : 3.2f;
    const float shine = strong * (1 - steep) * (1 - steep);
    const int hides = kind == WATER_POND ? std::max(0, murk - 1) : murk;
    const float close = std::min(1.0f, 500 / (distance + 1));

    // waves, by the distance and over time
    float wave = std::sin(distance * 0.06f + time * 3.85f) + std::sin(distance * 0.023f - time * 2.7f);
    if (kind == WATER_POND)
        wave = 0;
    else if (kind == WATER_LAKE)
        wave = 1.6f * std::sin(distance * 0.0115f + time * 0.9f);
    const int bed_row = std::min(viewheight - 1, std::max(0, y + int(std::lround(wave * close))));
    const int sway = int(std::lround(wave * (0.7f + 1.8f * close)));
    const int shines = int(4 * std::min(shine, 3.0f));

    // the small ones lie in the world.  Those of a river go along with it: two sets by turns, as the picture
    // would be torn apart where it runs faster than beside it, each unseen while it starts anew
    const int small = int(128 * (kind == WATER_LAKE ? 3 + 3 * close : kind == WATER_RIVER ? 5 + 6 * close : 0));
    const float turn = time * 0.28f, first = turn - std::floor(turn), second = first < 0.5f ? first + 0.5f : first - 0.5f;
    const int share = int(16 * (1 - std::fabs(2 * first - 1)));
    const float wx = ds_xfrac.Float() / scale_x, wy = -ds_yfrac.Float() / scale_y;
    const float step_x = ds_xstep.Float() / scale_x, step_y = -ds_ystep.Float() / scale_y;
    const int STEPS = 16;
    const float calm = std::min(45.0f, distance / 55); // far away foam would only flicker
    const float age_1 = (first - 0.5f) * 430, age_2 = (second - 0.5f) * 430;
    const float wind_x = flow.wind_x * time * 24, wind_y = flow.wind_y * time * 24;
    WaterFlow::spot_t here, there;
    if (kind == WATER_RIVER)
        there = flow.At(wx, wy);
    walk_t one, other;
    int dry = 999; // less than this in the pattern is no foam

    // the rings that this span meets
    std::vector<seen_ring_t> meets;
    for (const WaterRing &r : rings)
    {
        const float age = time - r.born / float(TICRATE);
        if (!mirror || r.sector != flow.sector || age < 0 || age > WaterRing::SECONDS)
            continue;
        const float along = ((r.x - wx) * step_x + (r.y - wy) * step_y) / (step_x * step_x + step_y * step_y + 1e-9f);
        const float nearest = std::min(float(count), std::max(0.0f, along));
        seen_ring_t s;
        s.x = r.x;
        s.y = r.y;
        s.wide = age * WaterRing::SPEED;
        s.high = 11 * close * r.strength * (1 - age / WaterRing::SECONDS);
        if (std::hypot(wx + nearest * step_x - r.x, wy + nearest * step_y - r.y) < s.wide + RING_EDGE)
            meets.push_back(s);
    }

    const bool images_here = mirror && y + MOST_PUSH >= images_first && y - MOST_PUSH <= images_last;
    const size_t columns = MAXVIDWIDTH;
    byte *row = *safe::item(ylookup, MAXVIDHEIGHT, y);
    const std::vector<int> &edge = shores.at(shore).row;
    const unsigned xmask = ((1u << ds_xbits) - 1u) << 16, ymask = (1u << ds_ybits) - 1u;
    const int xshift = 16 - ds_ybits;
    fixed_t xfrac = ds_xfrac, yfrac = ds_yfrac;
    for (int x = ds_x1; x <= ds_x2; x++)
    {
        const size_t at = *safe::item(columnofs, columns, x);
        const int grain = ((x & 1) * 2 + (y & 1) * 3) & 3;
        int push = sway, foam = 0; // 1 a little, 2 all white
        walk_t from;
        if (small)
        {
            if ((x - ds_x1) % STEPS == 0)
            {
                const float x1 = wx + (x - ds_x1) * step_x, y1 = wy + (x - ds_x1) * step_y;
                const float x2 = x1 + STEPS * step_x, y2 = y1 + STEPS * step_y;
                if (kind == WATER_RIVER)
                {
                    here = there;
                    there = flow.At(x2, y2);
                    dry = int(285 - 115 * (here.foam + there.foam) + calm);
                    one.Begin(x1 - here.x * age_1, y1 - here.y * age_1, x2 - there.x * age_1, y2 - there.y * age_1, STEPS);
                    other.Begin(x1 - here.x * age_2, y1 - here.y * age_2 - 91, x2 - there.x * age_2,
                                y2 - there.y * age_2 - 91, STEPS);
                }
                else
                    one.Begin(x1 - wind_x, y1 - wind_y, x2 - wind_x, y2 - wind_y, STEPS);
            }
            const int dot = grain * 4 + ((((x >> 1) & 1) * 2 + ((y >> 1) & 1) * 3) & 3);
            from = kind == WATER_LAKE || dot < share ? one : other;
            one.Go();
            other.Go();
            // a ripple is two units wide
            const size_t spot = (size_t((from.y >> 17) & (RIPPLES - 1)) * RIPPLES + ((from.x >> 17) & (RIPPLES - 1))) * 4;
            push += (ripples.at(spot + 1) - 128) * small / 8192;
            const int over = ripples.at(spot + 2) - dry;
            foam = over > 22 ? 2 : over > 0 ? 1 : 0;
        }
        for (const seen_ring_t &r : meets)
        {
            const float dx = wx + (x - ds_x1) * step_x - r.x, dy = wy + (x - ds_x1) * step_y - r.y, d = dx * dx + dy * dy;
            const float in = std::max(0.0f, r.wide - RING_EDGE), out = r.wide + RING_EDGE;
            if (d < in * in || d > out * out)
                continue;
            const float off = std::sqrt(d) - r.wide;
            const float wave = r.high * std::cos(off * 0.24f) * (1 - std::fabs(off) / RING_EDGE);
            push += int(std::lround(wave));
            if (wave * 4 > 9 + grain * 3)
                foam = 1; // the light on it
        }
        size_t c = white;
        if (foam < 2)
        {
            c = safe::load_u8(picture, size, size_t(bed_row) * vid.width + at);
            if (hides == 2)
                c = Blend(tr_transmed, deep, c);
            else if (hides == 1)
                c = Blend(tr_transmor, deep, c);
            if (kind != WATER_POND) // so clear that it has no picture of its own
            {
                const unsigned px = kind == WATER_RIVER ? from.x : xfrac.value();
                const int py = kind == WATER_RIVER ? -(from.y >> 16) : yfrac.floor();
                const size_t spot = ((px & xmask) >> xshift) | (unsigned(py) & ymask);
                c = Blend(tr_transmor, safe::load_u8(ds_source, texels, spot), c);
            }
            if (mirror)
            {
                // three strengths, with a pattern of pixels between them
                const int level = (shines + grain) >> 2;
                const int up = std::min(y, 2 * edge.at(x) - y + push);
                size_t seen = level ? safe::load_u8(picture, size, size_t(std::max(0, up)) * vid.width + at) : 0;
                if (images_here)
                {
                    const int image = images.at(size_t(std::min(viewheight - 1, std::max(0, y - push))) * vid.width + at);
                    if (image)
                        seen = image & 255;
                }
                if (level == 1)
                    c = Blend(tr_transmor, seen, c);
                else if (level == 2)
                    c = Blend(tr_transmed, seen, c);
                else if (level == 3)
                    c = Blend(tr_transmor, c, seen);
            }
            if (foam)
                c = Blend(tr_transmor, white, c);
        }
        safe::store_u8(row, vid.width, at, safe::load_u8(ds_colormap, 256, c));
        xfrac += ds_xstep;
        yfrac += ds_ystep;
    }
}

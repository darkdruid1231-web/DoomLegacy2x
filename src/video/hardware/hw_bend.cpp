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
/// \brief In-between frames of monsters: each picture bends towards the next one.
///
/// A walk has only four pictures.  For each one this finds where its parts are in the next picture, and
/// the sprite is drawn as a mesh whose nodes go part of the way there.  Parts shift and tilt, but do not
/// stretch.  Half of the way the pictures change over.  It never mixes two pictures, so there are no ghosts and no missing limbs.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <future>
#include <map>
#include <tuple>

#include <GL/glew.h>

#include "m_argv.h"

#include "hardware/hw_bend.h"
#include "hardware/hw_solid.h"

namespace bend
{

typedef std::vector<float> plane_t;

static plane_t Blur(const plane_t &in, int w, int h, float sigma)
{
    const int r = int(std::ceil(2.5f * sigma));
    std::vector<float> k(2 * r + 1);
    float all = 0;
    for (int i = -r; i <= r; i++)
        all += k[i + r] = std::exp(-0.5f * i * i / (sigma * sigma));
    plane_t mid(in.size()), out(in.size());
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
        {
            float v = 0;
            for (int i = std::max(-r, -x); i <= std::min(r, w - 1 - x); i++)
                v += k[i + r] * in[y * w + x + i];
            mid[y * w + x] = v / all;
        }
    for (int y = 0; y < h; y++)
        for (int i = std::max(-r, -y); i <= std::min(r, h - 1 - y); i++)
        {
            const float f = k[i + r] / all;
            for (int x = 0; x < w; x++)
                out[y * w + x] += f * mid[(y + i) * w + x];
        }
    return out;
}

enum
{
    PARTS = 8, // red, green, blue and outline, and all of them blurred
    FAR_X = 6, // how far a part can move, in cells
    FAR_Y = 4,
    MOVES = (2 * FAR_X + 1) * (2 * FAR_Y + 1)
};

/// A picture at half its size, moved by \p dx, \p dy texels: what the cells of the other one see there.
static std::vector<plane_t> Cells(const picture_t &p, int w, int h, float dx, float dy)
{
    std::vector<plane_t> c(PARTS, plane_t(size_t(w) * h));
    const int ox = int(std::floor(dx + 0.5f)), oy = int(std::floor(dy + 0.5f));
    for (int y = 0; y < 2 * h; y++)
        for (int x = 0; x < 2 * w; x++)
        {
            const int px = x + ox, py = y + oy;
            if (px < 0 || py < 0 || px >= p.width || py >= p.height)
                continue;
            const unsigned char *t = &p.rgba[4 * (size_t(py) * p.width + px)];
            if (t[3] < 128)
                continue;
            const size_t at = size_t(y / 2) * w + x / 2;
            for (int k = 0; k < 3; k++)
                c[k][at] += t[k] / 1020.0f;
            c[3][at] += 0.25f;
        }
    for (int k = 0; k < 4; k++)
    {
        c[4 + k] = Blur(c[k], w, h, 1.5f);
        for (float &v : c[4 + k])
            v *= 1.5f;
    }
    for (float &v : c[3])
        v *= 1.2f;
    return c;
}

/// How each part of the first picture finds its place in the second one, whatever the second one says.
static field_t OneWay(const picture_t &pa, const picture_t &pb, float dx, float dy)
{
    field_t out;
    const int w = (pa.width + 1) / 2, h = (pa.height + 1) / 2;
    const size_t area = size_t(w) * h;
    // the second picture has a margin, as parts move out of the first
    const int bw = w + 2 * FAR_X, bh = h + 2 * FAR_Y;
    const std::vector<plane_t> a = Cells(pa, w, h, 0, 0), b = Cells(pb, bw, bh, dx - 2 * FAR_X, dy - 2 * FAR_Y);
    plane_t inside(area);
    for (size_t i = 0; i < area; i++)
        inside[i] = a[3][i] / 1.2f;
    const plane_t near_in = Blur(inside, w, h, 1.1f);

    // how badly each move fits, for the surroundings of each cell
    std::vector<float> cost(MOVES * area), least(area, 1e9f), mean(area);
    std::vector<int> best(area);
    plane_t diff(area);
    for (int m = 0; m < MOVES; m++)
    {
        const int mx = m % (2 * FAR_X + 1) - FAR_X, my = m / (2 * FAR_X + 1) - FAR_Y;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
            {
                const size_t i = size_t(y) * w + x, j = size_t(y + my + FAR_Y) * bw + x + mx + FAR_X;
                float d = 0;
                if (inside[i] > 0)
                    for (int k = 0; k < PARTS; k++)
                        d += std::fabs(a[k][i] - b[k][j]);
                diff[i] = inside[i] * std::min(d, 3.0f);
            }
        diff = Blur(diff, w, h, 1.1f);
        const float length = 0.006f * std::sqrt(float(mx * mx + my * my));
        for (size_t i = 0; i < area; i++)
        {
            const float c = diff[i] / std::max(near_in[i], 1e-3f) + length;
            cost[i * MOVES + m] = c;
            mean[i] += c / MOVES;
            if (c < least[i])
            {
                least[i] = c;
                best[i] = m;
            }
        }
    }

    // edges and details know best where they go; the rest follows them
    plane_t sure(area), go[2] = {plane_t(area), plane_t(area)};
    for (size_t i = 0; i < area; i++)
    {
        sure[i] = inside[i] * std::min(std::max(mean[i] - least[i], 0.02f), 1.0f) + 1e-7f;
        go[0][i] = best[i] % (2 * FAR_X + 1) - FAR_X;
        go[1][i] = best[i] / (2 * FAR_X + 1) - FAR_Y;
    }
    auto smooth = [&](const plane_t &v, float sigma) {
        plane_t s(area);
        for (size_t i = 0; i < area; i++)
            s[i] = v[i] * sure[i];
        s = Blur(s, w, h, sigma);
        const plane_t n = Blur(sure, w, h, sigma);
        for (size_t i = 0; i < area; i++)
            s[i] /= std::max(n[i], 1e-12f);
        return s;
    };
    const int ROUNDS = 5;
    for (int round = 1; round <= ROUNDS; round++)
    {
        const plane_t sx = smooth(go[0], 1.6f), sy = smooth(go[1], 1.6f);
        const float pull = 0.125f * round / ROUNDS;
        for (size_t i = 0; i < area; i++)
        {
            if (inside[i] <= 0)
                continue;
            float c[MOVES]{}, low = 1e9f;
            for (int m = 0; m < MOVES; m++)
            {
                const float off = std::fabs(m % (2 * FAR_X + 1) - FAR_X - sx[i]) + std::fabs(m / (2 * FAR_X + 1) - FAR_Y - sy[i]);
                c[m] = cost[i * MOVES + m] + pull * std::min(off, 8.0f);
                low = std::min(low, c[m]);
            }
            float all = 0, x = 0, y = 0;
            for (int m = 0; m < MOVES; m++)
            {
                if (c[m] > low + 0.25f)
                    continue;
                const float p = std::exp((low - c[m]) / 0.04f);
                all += p;
                x += p * (m % (2 * FAR_X + 1) - FAR_X);
                y += p * (m / (2 * FAR_X + 1) - FAR_Y);
            }
            go[0][i] = x / all;
            go[1][i] = y / all;
        }
    }

    // a node for every other cell; outside the outline they go along with what is near
    out.across = (w + 1) / 2 + 1;
    out.down = (h + 1) / 2 + 1;
    out.move.resize(size_t(2) * out.across * out.down);
    // Following every texel looks like rubber.  So each place takes the shift and the tilt of all that is
    // around it, and nothing is stretched.
    const float PART = 4.5f; // cells, about the size of a head or a thigh
    auto mean_of = [&](const std::function<float(size_t, float, float)> &value) {
        plane_t s(area), n(area);
        for (size_t i = 0; i < area; i++)
        {
            n[i] = inside[i] + 1e-6f;
            s[i] = n[i] * value(i, float(i % w), float(i / w));
        }
        s = Blur(s, w, h, PART);
        n = Blur(n, w, h, PART);
        for (size_t i = 0; i < area; i++)
            s[i] /= std::max(n[i], 1e-12f);
        return s;
    };
    const plane_t cx = mean_of([](size_t, float x, float) { return x; }), cy = mean_of([](size_t, float, float y) { return y; });
    const plane_t mx = mean_of([&](size_t i, float, float) { return go[0][i]; });
    const plane_t my = mean_of([&](size_t i, float, float) { return go[1][i]; });
    const plane_t along = mean_of([&](size_t i, float x, float y) { return x * (x + go[0][i]) + y * (y + go[1][i]); });
    const plane_t across = mean_of([&](size_t i, float x, float y) { return x * (y + go[1][i]) - y * (x + go[0][i]); });
    for (int y = 0; y < out.down; y++)
        for (int x = 0; x < out.across; x++)
        {
            const int px = std::min(2 * x, w - 1), py = std::min(2 * y, h - 1);
            const size_t i = size_t(py) * w + px;
            const float c = along[i] - cx[i] * (cx[i] + mx[i]) - cy[i] * (cy[i] + my[i]);
            const float s = across[i] - cx[i] * (cy[i] + my[i]) + cy[i] * (cx[i] + mx[i]);
            const float tilt = std::min(std::max(std::atan2(s, c), -0.35f), 0.35f);
            float *move = &out.move[2 * (y * out.across + x)];
            move[0] = 2 * (mx[i] - tilt * (2 * y - 0.5f - cy[i]));
            move[1] = -2 * (my[i] + tilt * (2 * x - 0.5f - cx[i]));
        }
    // the nodes are 4 texels apart, also the last ones, which can be outside the picture
    out.cells_x = pa.width / 4.0f;
    out.cells_y = pa.height / 4.0f;
    return out;
}

field_t Compare(const picture_t &pa, const picture_t &pb, float dx, float dy)
{
    field_t there = OneWay(pa, pb, dx, dy);
    const field_t back = OneWay(pb, pa, -dx, -dy);
    // Both pictures have to agree on where a part goes, or it would jump back when they change over.
    for (int y = 0; y < there.down; y++)
        for (int x = 0; x < there.across; x++)
        {
            float *move = &there.move[2 * (y * there.across + x)], right, up;
            back.At((4 * x + move[0] + dx) / pb.width, (4 * y - move[1] + dy) / pb.height, right, up);
            move[0] = 0.5f * (move[0] - right);
            move[1] = 0.5f * (move[1] - up);
        }

    // Pictures that are far apart bend less, or the monster would seem to float.
    float moved = 0;
    int count = 0, first = pa.height, last = 0;
    for (int y = 0; y < pa.height; y++)
        for (int x = 0; x < pa.width; x++)
            if (pa.rgba[4 * (size_t(y) * pa.width + x) + 3] > 127)
            {
                float right = 0, up = 0;
                there.At(float(x) / pa.width, float(y) / pa.height, right, up);
                moved += std::sqrt(right * right + up * up);
                count++;
                first = std::min(first, y);
                last = y + 1;
            }
    const float less = std::min(1.0f, 2.5f * count / std::max(moved, 1e-3f));
    for (int y = 0; y < there.down; y++)
        for (int x = 0; x < there.across; x++)
        {
            float *move = &there.move[2 * (y * there.across + x)];
            // what stands on the floor stays there
            const float feet = std::min(std::max((last - 4 * y) / (0.3f * std::max(last - first, 1)), 0.0f), 1.0f);
            move[0] *= less;
            move[1] *= less * feet;
        }
    return there;
}

void field_t::At(float s, float t, float &right, float &up) const
{
    const float x = std::min(std::max(s, 0.0f), 1.0f) * cells_x, y = std::min(std::max(t, 0.0f), 1.0f) * cells_y;
    const int i = std::min(std::max(int(x), 0), across - 2), j = std::min(std::max(int(y), 0), down - 2);
    const float fx = x - i, fy = y - j;
    float v[2]{};
    for (int k = 0; k < 2; k++)
    {
        const float *a = &move[2 * (j * across + i) + k], *b = a + 2 * across;
        v[k] = scale * ((1 - fy) * ((1 - fx) * a[0] + fx * a[2]) + fy * ((1 - fx) * b[0] + fx * b[2]));
    }
    right = v[0];
    up = v[1];
}

float Amount(float since, float left)
{
    const float most = 4; // a picture that stays for long bends only at its ends
    const float half = std::min(left < 0 ? most : 0.5f * (since + left), most);
    if (half <= 0)
        return 0;
    if (left >= 0 && left < half)
        return 0.5f * (1 - left / half);
    return since < half ? -0.5f * (1 - std::max(since, 0.0f) / half) : 0;
}

typedef std::tuple<unsigned, unsigned, int, int> pair_t; // and the distance

static std::map<pair_t, field_t> fields;
static std::map<unsigned, picture_t> pictures;
static std::future<field_t> work; // one at a time
static pair_t work_on;
static float work_scale;

static bool Take(bool wait)
{
    if (!work.valid())
        return true;
    if (!wait && work.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return false;
    field_t f = work.get();
    f.scale = work_scale;
    fields[work_on] = f;
    return true;
}

static const picture_t &Picture(unsigned tex)
{
    picture_t &p = pictures[tex];
    if (!p.width)
        p.rgba = solid::ReadTexture(tex, p.width, p.height);
    return p;
}

const field_t *Between(unsigned a, unsigned b, float width, float dx, float dy)
{
    const pair_t key(a, b, int(std::floor(4 * dx + 0.5f)), int(std::floor(4 * dy + 0.5f)));
    if (fields.count(key))
        return fields.at(key).across ? &fields.at(key) : NULL;
    static const bool test = M_CheckParm("-framedump"); // the same picture each time
    if (!Take(test))
        return NULL;
    const picture_t pa = Picture(a), pb = Picture(b);
    if (pa.rgba.empty() || pb.rgba.empty())
    {
        fields[key] = field_t();
        return NULL;
    }
    work_on = key;
    work_scale = width / pa.width;
    const float x = dx / work_scale, y = dy / work_scale;
    work = std::async(std::launch::async, [pa, pb, x, y] { return Compare(pa, pb, x, y); });
    if (!test)
        return NULL;
    Take(true);
    return &fields[key];
}

void Forget(unsigned tex)
{
    if (!pictures.erase(tex))
        return;
    Take(true);
    std::vector<pair_t> drop;
    for (const auto &kv : fields)
        if (std::get<0>(kv.first) == tex || std::get<1>(kv.first) == tex)
            drop.push_back(kv.first);
    for (const pair_t &key : drop)
        fields.erase(key);
}

void ForgetGL()
{
    Take(true);
    fields.clear();
    pictures.clear();
}

} // namespace bend

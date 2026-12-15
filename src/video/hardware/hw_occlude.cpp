// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Angular occlusion for the GL renderer's BSP traversal, see hw_occlude.h.

#include "hardware/hw_occlude.h"

#include <algorithm>
#include <cmath>

namespace hwocclude
{
static const double PI = 3.14159265358979323846;
/// Gaps and overlaps smaller than this are rounding at a shared vertex, not a visible slit.
static const double EPS = 1e-6;

static double Norm(double a)
{
    while (a > PI)
        a -= 2 * PI;
    while (a <= -PI)
        a += 2 * PI;
    return a;
}

SegSpan ClipSegToView(double x1, double y1, double x2, double y2, double ox, double oy, double view,
                      double half)
{
    SegSpan s;
    s.facing = false;
    s.n = 0;

    double a1 = Norm(std::atan2(y1 - oy, x1 - ox) - view); // left end
    double a2 = Norm(std::atan2(y2 - oy, x2 - ox) - view); // right end
    double span = a1 - a2;                                  // > 0 when seen from the front
    if (span < 0)
        span += 2 * PI;
    if (span <= 0 || span >= PI)
        return s;
    s.facing = true;

    double lo, hi;
    if (a2 <= a1)
    {
        // does not cross the direction straight behind the view
        lo = a2;
        hi = a1;
        lo = std::max(lo, -half);
        hi = std::min(hi, half);
        if (lo < hi)
            s.iv[s.n++] = {lo, hi};
    }
    else
    {
        // crosses the direction behind: [a2, pi] and [-pi, a1]
        lo = std::max(a2, -half);
        hi = half;
        if (a2 < half && lo < hi)
            s.iv[s.n++] = {lo, hi};
        lo = -half;
        hi = std::min(a1, half);
        if (a1 > -half && lo < hi)
            s.iv[s.n++] = {lo, hi};
    }
    return s;
}

void Occluder::Reset(double h)
{
    half = h;
    solid.clear();
}

void Occluder::AddSolid(double lo, double hi)
{
    if (hi <= lo)
        return;
    // insert in order and merge everything that touches
    std::vector<Interval> out;
    out.reserve(solid.size() + 1);
    Interval cur = {lo, hi};
    bool placed = false;
    for (const Interval &i : solid)
    {
        if (i.hi < cur.lo - EPS)
            out.push_back(i);
        else if (i.lo > cur.hi + EPS)
        {
            if (!placed)
            {
                out.push_back(cur);
                placed = true;
            }
            out.push_back(i);
        }
        else
        {
            cur.lo = std::min(cur.lo, i.lo);
            cur.hi = std::max(cur.hi, i.hi);
        }
    }
    if (!placed)
        out.push_back(cur);
    solid.swap(out);
}

bool Occluder::IsVisible(double lo, double hi) const
{
    if (hi <= lo)
        return false;
    double pos = lo; // everything left of pos is known covered
    for (const Interval &i : solid)
    {
        if (i.hi <= pos)
            continue;
        if (i.lo > pos + EPS)
            return true; // a gap before this interval
        pos = i.hi;
        if (pos >= hi - EPS)
            return false;
    }
    return pos < hi - EPS;
}

bool Occluder::Full() const
{
    return !IsVisible(-half, half);
}
} // namespace hwocclude

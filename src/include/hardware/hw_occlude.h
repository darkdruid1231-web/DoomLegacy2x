// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Angular occlusion for the GL renderer's BSP traversal.
///
/// The software renderer clips walls against "solidsegs", the screen columns that already
/// hold a solid wall (r_bsp.cpp R_ClipSolidWallSegment).  The GL renderer has no screen
/// columns while walking the BSP, so the same list is kept in angle space: the horizontal
/// angle relative to the view direction.  A solid wall covers an angular interval for good;
/// a seg is visible only if some part of its interval is not covered yet.  Since solid
/// walls block the view at every pitch, this is exact for the horizontal direction.

#ifndef HW_OCCLUDE_H
#define HW_OCCLUDE_H

#include <vector>

namespace hwocclude
{
/// An angular interval [lo, hi], radians relative to the view direction, lo <= hi.
struct Interval
{
    double lo, hi;
};

/// The part of a seg that lies inside the view cone.
struct SegSpan
{
    bool facing;      ///< false: back-facing (or degenerate); ignore it
    int n;            ///< number of intervals in iv (0..2), clipped to the view cone
    Interval iv[2];
};

/// Angular extent of the seg (x1,y1)-(x2,y2) as seen from (ox,oy) looking along
/// \p view (radians), clipped to +-half.  Doom segs run left to right as seen from the front.
SegSpan ClipSegToView(double x1, double y1, double x2, double y2, double ox, double oy, double view,
                      double half);

/// Sorted, merged list of covered angular intervals.
class Occluder
{
  public:
    /// Starts a frame with the view cone [-half, half] open.
    void Reset(double half);

    /// Marks [lo, hi] as blocked by a solid wall.
    void AddSolid(double lo, double hi);

    /// True if some part of [lo, hi] is not covered.
    bool IsVisible(double lo, double hi) const;

    /// True when the whole view cone is covered.
    bool Full() const;

    int Count() const { return int(solid.size()); }

  private:
    double half = 0;
    std::vector<Interval> solid;
};
} // namespace hwocclude

#endif

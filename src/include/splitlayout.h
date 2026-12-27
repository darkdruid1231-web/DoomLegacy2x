/// \file
/// \brief Where each player's view goes on a split screen.
///
/// Every view has the same size, because the software renderer builds one set of projection
/// tables for all of them.

#ifndef splitlayout_h
#define splitlayout_h 1

/// The screen is cut into cols x rows equal cells, filled left to right, top to bottom.
inline void SplitGrid(int players, int &cols, int &rows)
{
    cols = players <= 2 ? 1 : players <= 4 ? 2 : players <= 6 ? 3 : 4;
    rows = players <= 1 ? 1 : 2;
}

struct SplitCell
{
    int x, y, w, h; ///< pixels, y growing downwards
};

/// Cell of view number i (from 0) on a width x height screen.
inline SplitCell SplitViewCell(int players, int i, int width, int height)
{
    int cols, rows;
    SplitGrid(players, cols, rows);
    SplitCell c;
    c.w = width / cols;
    c.h = height / rows;
    c.x = (i % cols) * c.w;
    c.y = (i / cols) * c.h;
    return c;
}

/// Views and their on-screen info are drawn at 1/this of their full-screen size.
inline int SplitShrink(int players)
{
    int cols, rows;
    SplitGrid(players, cols, rows);
    return cols > rows ? cols : rows;
}

/// Where a point of the full width x height screen goes when the whole screen's 2D graphics are
/// shrunk into one cell. Things in the top third stay against the top of the cell, things in the
/// bottom third against the bottom, and the rest around its middle.
inline void SplitMapPoint(const SplitCell &c, int shrink, int width, int height, float &x, float &y)
{
    int band = y * 3 < height ? 0 : y * 3 < 2 * height ? 1 : 2;
    x = c.x + (c.w - float(width) / shrink) / 2 + x / shrink;
    y = c.y + band * (c.h - float(height) / shrink) / 2 + y / shrink;
}

#endif

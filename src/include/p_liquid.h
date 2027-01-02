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
/// \brief The liquids on the floors of a level: what they are, and in what kind of place.

#ifndef p_liquid_h
#define p_liquid_h 1

#include <string>
#include <vector>

enum liquid_t
{
    LIQUID_NONE = 0,
    LIQUID_LAVA = 1,
    LIQUID_ACID = 2,
};

/// What the picture of a floor shows.
int LiquidOfFlat(const std::string &name);

/// Where the liquids of a level are.
class LiquidMap
{
  public:
    enum place_t
    {
        POND = 0,
        LAKE = 1,
        RIVER = 2, ///< or a channel: long and narrow
    };

    /// One liquid that hangs together, over as many sectors as it has
    struct pool_t
    {
        int liquid = LIQUID_NONE;
        int place = POND;
        float way_x = 1, way_y = 0; ///< along it
        float area = 0, width = 0;
    };

    struct line_t
    {
        float x1 = 0, y1 = 0, x2 = 0, y2 = 0;
        int front = -1, back = -1; ///< sectors
    };

    static constexpr float REACH = 400; ///< farther from the bank is all the same

    /// Begins with the lines of a level and the liquid of each sector.  Returns false if there is none.
    bool Begin(const std::vector<line_t> &lines, const std::vector<int> &liquids);

    /// A place that Finish wants to know the sector of.
    float X(int spot) const { return left + (spot % columns + 0.5f) * cell; }
    float Y(int spot) const { return low + (spot / columns + 0.5f) * cell; }
    int Spots() const { return columns * rows; }

    /// \param sector_at for each spot, -1 outside the level
    void Finish(const std::vector<int> &sector_at);

    /// The number of the pool on this sector, -1 if there is none.
    int PoolOf(int sector) const;
    const pool_t &Pool(int number) const { return pools.at(number); }

    /// How far it is to the bank, less than 0 on dry land.
    float Shore(float x, float y) const;

    unsigned level = 0; ///< a number of the renderer's own for it, 0 if nobody has looked for liquids here
    float left = 0, low = 0, cell = 16;
    int columns = 0, rows = 0;
    std::vector<float> shore; ///< at each spot

  private:
    int LiquidAt(int sector) const { return sector < 0 || size_t(sector) >= liquid_of.size() ? 0 : liquid_of.at(sector); }
    void Gather(int spot, const std::vector<int> &sector_at, std::vector<int> &pool_at);

    std::vector<int> liquid_of, pool_of; ///< by sector
    std::vector<pool_t> pools;
};

#endif

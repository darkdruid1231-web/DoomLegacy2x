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

#include "p_flow.h"

enum liquid_t
{
    LIQUID_NONE = 0,
    LIQUID_LAVA = 1,
    LIQUID_ACID = 2,
    LIQUID_WATER = 3, ///< clear, in Heretic
    LIQUID_BLUE = 4,  ///< water again, the darker one of Doom and Hexen
    LIQUID_BLOOD = 5,
    LIQUID_SILT = 6, ///< brown water
    LIQUID_ROCK = 7, ///< none, but rock with something red in its cracks: blood where blood drips from above
    LIQUID_SWAMP = 8,  ///< stagnant, under a skin of algae
    LIQUID_CRACKS = 9, ///< a wall of dark rock that glows in its cracks
};

/// What the picture of a floor shows.
int LiquidOfFlat(const std::string &name);

/// A wall on which a liquid runs down.
struct fall_art_t
{
    int liquid = LIQUID_NONE;
    std::string patch; ///< the picture that the original game has there
};

/// What the texture of a wall shows.  Faces that spit blood stay pictures.
fall_art_t LiquidOfWall(const std::string &name);

/// True if this lump is in the first file that has one of its name.
bool OriginalArt(const std::string &name, int lump);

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
        float way_x = 1, way_y = 0; ///< along it, the way it flows
        float area = 0, width = 0;
        bool lights = false; ///< it throws light on what is around it
    };

    struct line_t
    {
        float x1 = 0, y1 = 0, x2 = 0, y2 = 0;
        int front = -1, back = -1; ///< sectors
        bool open = true;          ///< light goes through, if there is a sector on both sides
    };

    /// How a sector begins
    struct place_of_t
    {
        float floor = 0;
        bool sky = false; ///< above it
    };

    /// The light of a pool at a spot
    struct light_t
    {
        float far_off = NO_LIGHT; ///< how far it is to the pool, around the corners
        float height = 0;         ///< of its surface
        float liquid = LIQUID_NONE, place = POND;
    };

    /// A rectangle that the light of a pool does not leave
    struct lit_t
    {
        float x1 = 1e9f, y1 = 1e9f, x2 = -1e9f, y2 = -1e9f;
    };

    static constexpr float NO_LIGHT = 9999;
    static constexpr size_t STEPS = 600; ///< through algae, that are remembered
    static constexpr unsigned TRAIL = 17; ///< seconds until the algae have closed again
    static constexpr float LIGHT = 480; ///< no light goes farther
    /// Where a sector carries what is in it, for those that do
    struct current_t
    {
        int sector = -1;
        float x = 0, y = 0;
    };

    static constexpr float SLOW = 0.25f;  ///< how fast a river flows where nothing says it, 1 is that of The Dam
    static constexpr float REACH = 400; ///< farther from the bank is all the same

    /// Begins with the lines of a level and the liquid of each sector.  Returns false if there is none.
    bool Begin(const std::vector<line_t> &lines, const std::vector<int> &liquids);

    /// A place that Finish wants to know the sector of.
    float X(int spot) const { return left + (spot % columns + 0.5f) * cell; }
    float Y(int spot) const { return low + (spot / columns + 0.5f) * cell; }
    int Spots() const { return columns * rows; }

    /// \param sector_at for each spot, -1 outside the level
    void Finish(const std::vector<int> &sector_at, const std::vector<current_t> &currents);

    /// Spreads the light of the pools, after Finish.
    void Shine(const std::vector<line_t> &lines, const std::vector<int> &sector_at, const std::vector<place_of_t> &sectors);

    /// The number of the pool on this sector, -1 if there is none.
    int PoolOf(int sector) const;
    const pool_t &Pool(int number) const { return pools.at(number); }
    std::vector<int> SectorsOf(int pool) const;

    /// How far it is to the bank, less than 0 on dry land.
    float Shore(float x, float y) const;

    unsigned level = 0; ///< a number of the renderer's own for it, 0 if nobody has looked for liquids here
    float left = 0, low = 0, cell = 16;
    int columns = 0, rows = 0;
    bool swamp = false; ///< there is one
    std::vector<WaterFlow::spot_t> spots; ///< where it flows, its foam, and how far the bank is
    std::vector<light_t> lights;          ///< at each spot, empty if there is none at all
    std::vector<lit_t> lit;

  private:
    int LiquidAt(int sector) const { return sector < 0 || size_t(sector) >= liquid_of.size() ? 0 : liquid_of.at(sector); }
    void Gather(int spot, const std::vector<int> &sector_at, std::vector<int> &pool_at);

    std::vector<int> liquid_of, pool_of; ///< by sector
    std::vector<pool_t> pools;

    std::vector<int> Around(int spot) const;
    std::vector<float> Along(int from, const std::vector<int> &pool_at, int &last) const;
    bool Crosses(int a, int b, const std::vector<int> &walls, const std::vector<line_t> &lines) const;
    void Flow(int pool, const std::vector<int> &in, const std::vector<int> &pool_at,
              const std::vector<int> &sector_at, const std::vector<current_t> &currents);
};

#endif

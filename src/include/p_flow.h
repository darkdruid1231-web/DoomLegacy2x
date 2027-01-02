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
/// \brief What kind a water is, and how it flows between its banks.

#ifndef p_flow_h
#define p_flow_h 1

#include <vector>

/// What a level says about a water in args[2] of the line that makes it.  The upper four bits are where it
/// flows, or the wind blows: 0 is east, 4 north, 8 west, 12 south.
enum waterkind_t
{
    WATER_ANY = 0,   ///< nothing said
    WATER_POND = 1,  ///< nearly still
    WATER_LAKE = 2,  ///< long waves, and the wind on them
    WATER_RIVER = 3, ///< flows
    WATER_FALL = 4,  ///< falls: its sides run down
};

/// Water that shoots out of a wall and comes down as drops: thing 5180.
struct WaterJet
{
    enum
    {
        EDITOR = 5180
    };
    float x = 0, y = 0, z = 0; ///< the middle of the opening
    float ahead_x = 0, ahead_y = 0; ///< where it goes
    float fall = 0;            ///< how deep the water is below it that it falls into
    float down = 0;            ///< how many tics that takes
    float half = 60;           ///< half its width

    static constexpr float SPEED = 4.3f, GRAVITY = 0.6f; ///< units and tics
};

/// A ring that spreads on still water from where something touched it.
struct WaterRing
{
    int sector = -1; ///< the water's control sector
    float x = 0, y = 0;
    float strength = 0; ///< 1 is somebody who jumps in
    unsigned born = 0;  ///< the tic of the level

    static constexpr int MOST = 12;   ///< in a level at a time
    static constexpr int SPEED = 75;  ///< units a second
    static constexpr int SECONDS = 4; ///< until it is gone
};

/// One water of a level: a grid over it that says where it flows.
struct WaterFlow
{
    /// What is known at one place
    struct spot_t
    {
        float x = 0, y = 0;  ///< where it flows; 1 is the usual speed
        float foam = 0;      ///< 0 to 1
        float shore = 0;     ///< units to the nearest dry land
    };

    int sector = -1; ///< its control sector
    int kind = WATER_ANY;
    float wind_x = 1, wind_y = 0; ///< where it goes on the whole
    float left = 0, low = 0;      ///< a corner of the grid
    float cell = 1;               ///< the size of its squares
    int columns = 0, rows = 0;
    std::vector<spot_t> spots;

    spot_t At(float x, float y) const; ///< at a place in the level

    /// Lets it run around what stands in it.
    /// \param wet one for each square
    /// \param jets where other water falls into it
    void Run(const std::vector<char> &wet, const std::vector<char> &jets);

  private:
    int Square(int column, int row) const { return row * columns + column; }
    void Shore(const std::vector<char> &wet);
    void Current(const std::vector<char> &wet);
    void Foam(const std::vector<char> &wet, const std::vector<char> &jets);
};

#endif

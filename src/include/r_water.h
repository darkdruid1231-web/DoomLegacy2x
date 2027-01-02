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

#ifndef r_water_h
#define r_water_h 1

#include <string>
#include <vector>

#include "doomtype.h"
#include "m_fixed.h"
#include "p_flow.h"

struct sector_t;
struct ffloor_t;

/// How much of what is this many units away is still seen under water: 1 near the eye, 0 far away.
float WaterClearness(float distance);

/// One over the distance at which only a third is seen.
constexpr float WATER_DENSITY = 1 / 850.0f;

/// The water around a point of a sector, NULL if it is dry there.
const ffloor_t *WaterAround(const sector_t *sector, fixed_t z);

/// The light in the water, 0 to 255.
int WaterLight(const ffloor_t *water);

/// The color of deep water, 0 to 1.
struct water_color_t
{
    float r = 0, g = 0, b = 0;
};

/// The color of deep water whose surface has this color on average.
water_color_t WaterDepths(float r, float g, float b);

/// The same of a river: what it carries makes it greener.
water_color_t RiverDepths(const water_color_t &still);

/// Small waves in a square whose edges fit together: for each spot its slope to the east and to the north and
/// a pattern for foam, with 128 (the slopes) in the middle, and 255.
constexpr int RIPPLES = 128; ///< spots in a row
std::vector<byte> WaterRipples();

/// Water in the software renderer: what it looks like from inside, and its surface.
class WaterView
{
  public:
    /// A new view begins, whose eye is in this water, or in none.
    void Begin(const ffloor_t *around);

    /// The eye is under water now.
    bool Under() const { return under; }

    /// The colormaps then: 32 steps from clear to all water, instead of from light to dark.
    byte *Colormaps() { return fog; }
    byte *SkyColormap() { return sky; } ///< for the sky above the surface

    /// Begins the surface of a water.
    /// \param above it is seen from above
    /// \param top,bottom the first and last row of each column from \p x1 to \p x2
    /// \return the highest row that is needed of the picture so far, below 0 if this water is drawn as before
    int Surface(const ffloor_t *water, fixed_t height, bool above, int x1, int x2, const unsigned short *top,
                const unsigned short *bottom);

    /// What a thing over the water looks like in it, for the surface begun last.  Mirror() for each of them,
    /// the farthest first, then it is to be drawn to the view as usual, and Mirrored() puts the view back as it was.
    struct mirrored_t
    {
        int x1 = 0, x2 = 0;    ///< columns
        int first = 0, last = 0; ///< rows of its image in the water
        int top = 0, bottom = 0; ///< rows of it in the view
        int line = 0;          ///< twice the row where the water is, at its distance
        float scale = 0;       ///< pixels for each unit there
        float ground = 0;      ///< what it stands on, over the water
    };
    bool Mirror(mirrored_t &thing, const byte *picture, float eye);
    void Mirrored(const mirrored_t &thing);

    /// Draws the span that R_MapPlane() has set up, at this distance.
    /// \param picture a copy of the view so far
    /// \param flow what the level says about this water
    /// \param rings on the waters of the level
    /// \param scale_x,scale_y from the world to the water's picture
    void DrawSpan(float distance, float height, const byte *picture, const WaterFlow &flow,
                  const std::vector<WaterRing> &rings, float scale_x, float scale_y) const;

  private:
    struct known_t
    {
        std::string name; ///< of the picture
        water_color_t color;
        byte deep = 0; ///< the palette's number for that color
    };
    struct shore_t
    {
        int height = 0;
        std::vector<int> row; ///< where the water begins in each column
    };
    size_t Know(const ffloor_t *water);
    void MakeFog(const water_color_t &deep, int light);

    bool under = false;
    std::string fog_of;    ///< the picture that \p fog was made for
    int fog_light = -1;    ///< and its light
    byte fog[32 * 256] = {}; ///< 32 colormaps
    byte sky[256] = {};
    std::vector<known_t> known;
    std::vector<shore_t> shores; ///< one for each height of water in this view
    size_t shore = 0;            ///< of the surface being drawn
    byte deep = 0;
    byte white = 0;             ///< the color of foam
    std::vector<byte> ripples;
    int murk = 0;                ///< how much the depth hides: 0 nothing, 1 some, 2 half
    bool mirror = false;
    std::vector<byte> kept;               ///< the part of the view where a thing to be mirrored is drawn
    std::vector<unsigned short> images;   ///< them upside down: 256 and the color, 0 where there is none
    int images_first = 0, images_last = -1; ///< the rows that have any

    /// What of a thing is hidden by the bank that it stands on: the first row that is seen in this column
    int BankHides(const mirrored_t &thing, int x, float eye) const;
    float eye_over = 0;
};

/// The light tables of the software renderer as they are under water: only the distance counts.
void R_WaterLightTables();

#endif

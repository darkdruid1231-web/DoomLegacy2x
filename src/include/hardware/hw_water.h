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
/// \brief OpenGL: the surface of water, which is seen through and reflects.

#ifndef hw_water_h
#define hw_water_h 1

#include <string>
#include <vector>

#include "p_flow.h"
#include "r_water.h"

/// The waters in one view, and how OpenGL draws them.
class WaterSurfaces
{
  public:
    /// One water, as it is drawn
    struct body_t
    {
        int sector = -1;           ///< its control sector
        water_color_t depth;       ///< the color of its depth, in its light
        float cover = 0.5f;        ///< how much its picture covers, 0 to 1
        bool below = false;        ///< the eye is lower than its surface
        int kind = WATER_ANY;
        float wind_x = 1, wind_y = 0; ///< where it goes
        int flow = -1;             ///< the number of its flow texture
        float wide = 64, high = 64; ///< the size of its picture
    };

    /// A new view begins.
    void Clear();

    /// The number of this water in this view, -1 if it is not known yet.
    int Find(int sector) const;
    int Add(const body_t &body);

    /// The eye is in this one.
    void EyeIn(int number) { eye = number; }
    bool Under() const { return eye >= 0; }
    const water_color_t &EyeDepth() const { return bodies.at(eye).depth; }

    /// The color below a picture of water, if it is known.
    bool Known(const std::string &picture, water_color_t &color) const;
    void Learn(const std::string &picture, const water_color_t &color);

    /// The number of the texture that says where this one flows.  Made when it is new.
    int FlowTexture(const WaterFlow &flow);

    /// Begins them: everything opaque has been drawn.  If the chip cannot, they are drawn as any picture.
    /// \param port x, y, width and height of the view in the framebuffer
    /// \param time in seconds
    /// \param rings on the waters of this level
    void Begin(const int (&port)[4], float time, const std::vector<WaterRing> &rings);

    /// Makes OpenGL draw the surface of this one.  The picture is on unit 0.  Returns false if it is none.
    bool Use(int number) const;
    void Done() const;

    /// GLSL that looks for what a ray from a surface meets, for other shaders.
    static std::string Mirror();
    /// GLSL for the waves of ponds, lakes and rivers, and the rings on them.
    static std::string Waves();
    /// The rings on these sectors, four numbers each: where, how wide, how strong.
    static std::vector<float> RingsOn(const std::vector<WaterRing> &all, float time, const std::vector<int> &sectors);
    /// The texture of small waves.  Bound to the unit in use when it is made.
    unsigned Ripples();

    /// The OpenGL context is about to go.
    void ForgetGL();

  private:
    struct picture_t
    {
        std::string name;
        water_color_t color;
    };
    struct flow_t
    {
        unsigned tex = 0;
        int sector = -1, columns = 0, rows = 0;
        float left = 0, low = 0, cell = 1;
    };
    bool Ready();

    std::vector<body_t> bodies;
    std::vector<picture_t> pictures;
    std::vector<flow_t> flows;
    std::vector<WaterRing> rings;
    float now = 0;
    int eye = -1;

    unsigned prog = 0; ///< the GLSL program
    bool tried = false, drawing = false;
    unsigned depth_tex = 0, scene_tex = 0, ripple_tex = 0;
    int scene_w = 0, scene_h = 0;
    int at_port = -1, at_fog = -1, at_time = -1, at_deep = -1, at_below = -1;
    int at_kind = -1, at_wind = -1, at_grid = -1, at_picture = -1, at_rings = -1, at_many = -1;
};

#endif

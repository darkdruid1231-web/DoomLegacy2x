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

    /// Begins them: everything opaque has been drawn.  If the chip cannot, they are drawn as any picture.
    /// \param port x, y, width and height of the view in the framebuffer
    /// \param time in seconds
    void Begin(const int (&port)[4], float time);

    /// Makes OpenGL draw the surface of this one.  The picture is on unit 0.  Returns false if it is none.
    bool Use(int number) const;
    void Done() const;

    /// The OpenGL context is about to go.
    void ForgetGL();

  private:
    struct picture_t
    {
        std::string name;
        water_color_t color;
    };
    bool Ready();

    std::vector<body_t> bodies;
    std::vector<picture_t> pictures;
    int eye = -1;

    unsigned prog = 0; ///< the GLSL program
    bool tried = false, drawing = false;
    unsigned depth_tex = 0, scene_tex = 0;
    int scene_w = 0, scene_h = 0;
    int at_port = -1, at_fog = -1, at_time = -1, at_deep = -1, at_below = -1;
};

#endif

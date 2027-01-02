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
/// \brief OpenGL: liquids on the floor of a level that move, instead of an animated picture.

#ifndef hw_liquid_h
#define hw_liquid_h 1

#include <string>
#include <vector>

#include "p_liquid.h"

class LiquidSurfaces
{
  public:
    /// What a picture shows: twice its number for one on a floor, and one more for one on a wall.
    /// Less than 0: not asked yet.
    int Known(int picture) const { return size_t(picture) < pictures.size() ? pictures.at(picture) : -1; }
    void Learn(int picture, int liquid);

    /// Another level begins.
    void NewLevel();

    /// Throws the light of the pools on what has been drawn.
    /// \param color_only the framebuffer has normals and albedo too: they stay as they are
    void Light(const int (&port)[4], float time, const LiquidMap &map, bool color_only);

    /// Where somebody waded through algae, for Begin.
    void Trail(const std::vector<WaterRing> &steps, float time, float eye_x, float eye_y);

    /// Begins them: everything else that is opaque has been drawn.  Returns false if the chip cannot.
    /// \param port x, y, width and height of the view in the framebuffer
    /// \param time in seconds
    /// \param ripples the texture of small waves, WaterSurfaces::Ripples
    bool Begin(const int (&port)[4], float time, const LiquidMap &map, unsigned ripples);

    /// Makes OpenGL draw the surface of this pool.
    /// \param rings on it, WaterSurfaces::RingsOn
    void Use(const LiquidMap::pool_t &p, const std::vector<float> &rings) const;
    void Done() const;

    /// A liquid that runs down a wall
    struct fall_t
    {
        int liquid = 0;
        float foot = 0, top = 0;
        float wide = 64; ///< the picture of the game
        float foam = 0;  ///< where it lands, 0 to 1
    };
    static constexpr int FALLS = 1000000; ///< numbers from here on are falls, those below pools

    /// The number of this fall in this picture.
    int Fall(const fall_t &f);
    void NoFalls() { falls.clear(); }

    /// Begins them.  They come before the pools, which mirror them.  Returns false if the chip cannot.
    bool BeginFalls(float time);
    void UseFall(int number) const;

    /// The OpenGL context is about to go.
    void ForgetGL();

  private:
    bool Ready();
    void BindNoise();
    void CopyScene(const int (&port)[4]);

    std::vector<fall_t> falls;
    std::vector<int> pictures; ///< the liquid on each
    unsigned prog = 0, glow_prog = 0; ///< the GLSL programs
    bool tried = false, new_shore = false, new_light = false;
    unsigned depth_tex = 0, scene_tex = 0, noise_tex = 0, shore_tex = 0, light_tex = 0, step_tex = 0;
    int glow_grid = -1, glow_port = -1, glow_fog = -1, glow_time = -1;
    int scene_w = 0, scene_h = 0;
    int at_fog = -1, at_time = -1, at_grid = -1, at_liquid = -1, at_place = -1, at_way = -1, at_rings = -1, at_many = -1, at_fall = -1, at_trail = -1;
};

#endif

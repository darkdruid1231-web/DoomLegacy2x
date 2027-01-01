// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Whole-pixel scales for Doom HUD art and for the menus.
///
/// Doom pictures were drawn for a 4:3 screen, where each pixel is 1.2 times as
/// tall as it is wide.  A scale pair keeps that shape with whole pixels.

#ifndef ui_scale_h
#define ui_scale_h 1

#include <string>

struct ui_scale_t
{
    int x = 1; ///< screen pixels across one Doom pixel
    int y = 1; ///< screen pixels down one Doom pixel
};

/// Largest whole-pixel pair that keeps the 1.2 shape and fits \p virt_w by \p virt_h
/// inside the screen.  Prefers an exact 6:5 pair (5 by 6, 10 by 12, ...).
ui_scale_t UI_PickAspectScale(int scr_w, int scr_h, int virt_w, int virt_h);

/// "auto" (or empty) picks UI_PickAspectScale.  A number is the horizontal factor;
/// the vertical factor is the nearest whole 1.2 times that, shrunk if it would not fit.
ui_scale_t UI_ScaleFromCvar(const std::string &str, int scr_w, int scr_h, int virt_w, int virt_h);

/// Modern-menu canvas scale.  "auto" is the fitting scale min(w/1280, h/800), capped at 2.
/// A number is that scale, never larger than the fitting scale.
float UI_ModernMenuScale(const std::string &str, int scr_w, int scr_h);

#endif

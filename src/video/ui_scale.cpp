// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Whole-pixel scales for Doom HUD art and for the menus.

#include "ui_scale.h"

static int FitVertical(int sx, int scr_h, int virt_h)
{
    int sy = int(sx * 1.2f + 0.5f);
    if (sy < 1)
        sy = 1;
    while (sy > 1 && sy * virt_h > scr_h)
        sy--;
    return sy;
}

ui_scale_t UI_PickAspectScale(int scr_w, int scr_h, int virt_w, int virt_h)
{
    ui_scale_t s;
    s.x = 1;
    s.y = 1;
    if (scr_w < 1 || scr_h < 1 || virt_w < 1 || virt_h < 1)
        return s;

    const int max_x = scr_w / virt_w;
    if (max_x < 1)
        return s;

    // Exact 1.2: horizontal multiple of 5, vertical 6/5 of that.
    for (int x = (max_x / 5) * 5; x >= 5; x -= 5)
    {
        const int y = x * 6 / 5;
        if (y * virt_h <= scr_h)
        {
            s.x = x;
            s.y = y;
            return s;
        }
    }

    // Keep y close to 1.2x even when an exact 6:5 pair does not fit: drop x
    // rather than squash y.
    for (int x = max_x; x >= 1; x--)
    {
        int y = int(x * 1.2f + 0.5f);
        if (y < 1)
            y = 1;
        if (y * virt_h <= scr_h)
        {
            s.x = x;
            s.y = y;
            return s;
        }
    }
    return s;
}

static bool IsAuto(const std::string &str)
{
    if (str.empty())
        return true;
    if (str.size() != 4)
        return false;
    char c0 = str[0], c1 = str[1], c2 = str[2], c3 = str[3];
    if (c0 >= 'A' && c0 <= 'Z') c0 = char(c0 - 'A' + 'a');
    if (c1 >= 'A' && c1 <= 'Z') c1 = char(c1 - 'A' + 'a');
    if (c2 >= 'A' && c2 <= 'Z') c2 = char(c2 - 'A' + 'a');
    if (c3 >= 'A' && c3 <= 'Z') c3 = char(c3 - 'A' + 'a');
    return c0 == 'a' && c1 == 'u' && c2 == 't' && c3 == 'o';
}

static float ParseScale(const std::string &str)
{
    float value = 0;
    float frac = 0;
    float place = 1;
    bool seen = false;
    bool dot = false;
    for (char c : str)
    {
        if (c == '.' && !dot)
        {
            dot = true;
            continue;
        }
        if (c < '0' || c > '9')
            break;
        seen = true;
        if (!dot)
            value = value * 10 + float(c - '0');
        else
        {
            place *= 10;
            frac = frac * 10 + float(c - '0');
        }
    }
    if (!seen)
        return 0;
    return value + frac / place;
}

ui_scale_t UI_ScaleFromCvar(const std::string &str, int scr_w, int scr_h, int virt_w, int virt_h)
{
    if (IsAuto(str))
        return UI_PickAspectScale(scr_w, scr_h, virt_w, virt_h);

    ui_scale_t s = UI_PickAspectScale(scr_w, scr_h, virt_w, virt_h);
    const float wanted = ParseScale(str);
    if (wanted <= 0)
        return s;

    int x = int(wanted + 0.5f);
    if (x < 1)
        x = 1;
    const int max_x = virt_w > 0 ? scr_w / virt_w : 1;
    if (max_x >= 1 && x > max_x)
        x = max_x;
    s.x = x;
    s.y = FitVertical(x, scr_h, virt_h);
    if (virt_h > 0 && s.y * virt_h > scr_h)
        s.y = scr_h / virt_h > 0 ? scr_h / virt_h : 1;
    return s;
}

float UI_ModernMenuScale(const std::string &str, int scr_w, int scr_h)
{
    float fit = 1;
    if (scr_w > 0 && scr_h > 0)
        fit = scr_w / 1280.0f < scr_h / 800.0f ? scr_w / 1280.0f : scr_h / 800.0f;
    if (fit <= 0)
        fit = 1;

    if (IsAuto(str))
        return fit < 2.0f ? fit : 2.0f;

    float wanted = ParseScale(str);
    if (wanted <= 0)
        return fit < 2.0f ? fit : 2.0f;
    if (wanted > fit)
        wanted = fit;
    return wanted;
}

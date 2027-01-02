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
/// \brief What each video effect costs on this device.

#include "safe/gl.h"
#include <algorithm>
#include <chrono>

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include "command.h"
#include "console.h"
#include "cvars.h"
#include "doomdef.h"
#include "g_game.h"
#include "g_player.h"
#include "i_video.h"
#include "screen.h"

#include "hardware/ogl_speed.h"
#include "hardware/oglrenderer.hpp"

namespace speed
{

static std::vector<Row> rows;
static int step = -1; ///< 0: without any, 1..: the rows, then all of them, then the settings of now
static float plain = 0, deferred = 0, shared = 0, current = 0; ///< current: measured, as a check

static std::vector<Row> All()
{
    return {{"Dynamic lights", &cv_grdynamiclighting, 1, false, -1},
            {"Shadows", &cv_grshadows, 2, false, -1},
            {"Glow around lights", &cv_grcoronas, 1, false, -1},
            {"Fog", &cv_grfog, 1, false, -1},
            {"Fine grain", &cv_grgrain, 20, false, -1},
            {"Solid monsters", &cv_grsolid, 2, false, -1},
            {"Soft contact", &cv_grsoft, 1, false, -1},
            {"Liquids", &cv_grliquids, 1, false, -1},
            {"In-between frames", &cv_grbetween, 1, false, -1},
            {"Items made of blocks", &cv_grblocks, 1, false, -1},
            {"Smooth edges (FXAA)", &cv_grfxaa, 1, false, -1},
            {"Bloom", &cv_grbloom, 1, false, -1},
            {"Dark corners", &cv_grssao, 1, false, -1},
            {"Thick fog", &cv_grvolfog, 1, false, -1},
            {"Sun rays", &cv_grgodrays, 1, false, -1},
            {"Deferred lighting", &cv_grdeferred, 1, false, -1},
            {"Lamps with shadows", &cv_grcubeshadows, 1, true, -1},
            {"Reflections", &cv_grssr, 1, true, -1}};
}

/// As at the start of each picture.
static void Clear()
{
    safe::DepthMask(GL_TRUE);
    safe::Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

/// One picture of all views, in milliseconds.  The median: now and then something else wants the chip.
static float Measure()
{
    typedef std::chrono::steady_clock clock;
    std::vector<float> ms;
    const clock::time_point begin = clock::now();
    float all = 0;
    // The first ones wake the chip up and fill its memory.  Slow devices get fewer pictures.
    for (int i = 0; i < 63 && (i < 5 || all < 250); i++)
    {
        const clock::time_point t = clock::now();
        Clear();
        for (int v = 0; v < int(ViewPlayers.size()) && v <= cv_splitscreen.value; v++)
        {
            const PlayerInfo *p = ViewPlayers[v];
            if (!p || !p->mp || !p->pov)
                continue;
            oglrenderer->SetViewport(v);
            oglrenderer->RenderPlayerView(ViewPlayers[v]);
        }
        safe::Finish();
        if (i > 1)
            ms.push_back(std::chrono::duration<float, std::milli>(clock::now() - t).count());
        all = std::chrono::duration<float, std::milli>(clock::now() - begin).count();
    }
    std::nth_element(ms.begin(), ms.begin() + ms.size() / 2, ms.end());
    return ms[ms.size() / 2];
}

/// These draw the view into a buffer first and that onto the screen in the end.  It is in the time of
/// each of them, but several do it together.
static bool Shares(const Row &r)
{
    return r.cv == &cv_grfxaa || r.cv == &cv_grbloom || r.cv == &cv_grssao || r.cv == &cv_grvolfog ||
           r.cv == &cv_grgodrays || r.cv == &cv_grdeferred;
}

/// With only \p r, or nothing at all, or everything.
static float MeasureWith(const Row *r, bool everything = false)
{
    std::vector<int> before;
    for (const Row &a : rows)
    {
        before.push_back(a.cv->value);
        a.cv->Set(everything ? a.on : 0);
    }
    if (r)
    {
        // a shadow is thrown by a light, and so is a glow
        if (r->light || r->cv == &cv_grshadows || r->cv == &cv_grcoronas || r->cv == &cv_grdeferred)
            cv_grdynamiclighting.Set(1);
        if (r->light)
            cv_grdeferred.Set(1);
        if (r->cv == &cv_grcubeshadows)
            cv_grshadows.Set(1);
        r->cv->Set(r->on);
    }
    const float ms = Measure();
    for (size_t i = 0; i < rows.size(); i++)
        rows[i].cv->Set(before[i]);
    Clear(); // for the picture that will be seen
    return ms;
}

static bool Possible()
{
    return rendermode == render_opengl && oglrenderer && game.state == GameInfo::GS_LEVEL && !ViewPlayers.empty() &&
           ViewPlayers[0]->mp && ViewPlayers[0]->pov;
}

void Start()
{
    if (!Possible())
    {
        CONS_Printf("This needs OpenGL and a game to look at.\n");
        return;
    }
    rows = All();
    plain = current = 0;
    step = 0;
}

void Stop()
{
    step = -1;
}

bool Busy()
{
    return step >= 0;
}

bool Done()
{
    return step < 0 && current > 0;
}

float Progress()
{
    return step < 0 ? 1 : float(step) / (rows.size() + 3);
}

void Step()
{
    if (step < 0)
        return;
    if (!Possible())
    {
        Stop();
        return;
    }
    if (step == 0)
        plain = MeasureWith(NULL);
    else if (step <= int(rows.size()))
    {
        Row &r = rows[step - 1];
        const float ms = MeasureWith(&r);
        float without = plain;
        if (r.light)
            without = deferred;
        else if (r.cv == &cv_grshadows || r.cv == &cv_grcoronas || r.cv == &cv_grdeferred)
            without += rows[0].ms; // the lights that these come with
        if (r.cv == &cv_grdeferred)
            deferred = ms;
        if (r.cv == &cv_grcubeshadows)
            without += rows[1].ms;
        r.ms = std::max(0.0f, ms - without);
    }
    else if (step == int(rows.size()) + 1)
    {
        float sum = plain;
        int n = 0;
        float least = 1e9f;
        for (const Row &r : rows)
        {
            sum += r.ms;
            if (!Shares(r))
                continue;
            n++;
            least = std::min(least, r.ms);
        }
        shared = std::min(least, std::max(0.0f, sum - MeasureWith(NULL, true)) / (n - 1));
    }
    else
    {
        current = Measure();
        Clear();
        step = -1;
        Print();
        return;
    }
    step++;
}

float Plain()
{
    return plain;
}

float Current()
{
    float ms = plain;
    int n = 0;
    for (const Row &r : rows)
        if (r.cv->value && (!r.light || cv_grdeferred.value))
        {
            ms += std::max(0.0f, r.ms);
            n += Shares(r);
        }
    return ms - std::max(0, n - 1) * shared;
}

void Choose(int fps)
{
    if (!Done())
        return;
    // Something is left over for the rest of the game, and for places with more to see than this one.
    const float budget = 0.7f * 1000 / fps;
    float ms = plain;
    bool sharing = false;
    // what one sees most comes first
    consvar_t *const order[] = {&cv_grdynamiclighting, &cv_grcoronas, &cv_grshadows, &cv_grfxaa, &cv_grssao, &cv_grbloom,
                                &cv_grgodrays, &cv_grdeferred, &cv_grssr, &cv_grcubeshadows};
    // The others, such as fog, grain and liquids, change how a level looks: they stay as they are.
    for (const Row &r : rows)
    {
        bool chosen = !r.cv->value;
        for (const consvar_t *cv : order)
            chosen = chosen || r.cv == cv;
        if (chosen)
            continue;
        ms += r.ms;
        sharing |= Shares(r);
    }
    for (consvar_t *cv : order)
        for (const Row &r : rows)
            if (r.cv == cv)
            {
                const float more = r.ms - (sharing && Shares(r) ? shared : 0);
                const bool fits = ms + more <= budget && (!r.light || cv_grdeferred.value);
                cv->Set(fits ? r.on : 0);
                if (fits)
                {
                    ms += more;
                    sharing |= Shares(r);
                }
            }
}

const std::vector<Row> &Rows()
{
    return rows;
}

void Print()
{
    CONS_Printf("One picture at %dx%d without effects: %.2f ms\n", vid.width, vid.height, plain);
    for (const Row &r : rows)
        CONS_Printf(" %-20s +%.2f ms\n", r.name, r.ms);
    CONS_Printf(" shared by those that go together: %.2f ms\n", shared);
    CONS_Printf("With the settings of now: %.2f ms, and %.2f by the sum\n", current, Current());
}

} // namespace speed

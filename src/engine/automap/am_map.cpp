// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: am_map.cpp 527 2008-01-27 02:25:14Z smite-meister $
//
// Copyright (C) 1993-1996 by id Software, Inc.
// Copyright (C) 1998-2006 by DooM Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief The automap code

#include "safe/gl.h"

#include "am_map.h"

#include "d_event.h"
#include "doomdef.h"

#include "g_blockmap.h"
#include "g_game.h"
#include "g_input.h"
#include "g_map.h"
#include "g_mapinfo.h"
#include "g_pawn.h"
#include "g_player.h"

#include "dstrings.h"
#include "hud.h"
#include "i_pad.h"
#include "keys.h"
#include "padextras.h"

#include "r_data.h"
#include "r_defs.h"
#include "r_draw.h"
#include "r_presentation.h"
#include "v_video.h"

#include "m_bbox.h"

#include "w_wad.h"
#include "z_zone.h"

#include "i_system.h"
#include "i_video.h"
#include "tables.h"
#include "swpixel.h"

#include "hardware/oglrenderer.hpp"

extern OGLRenderer *oglrenderer;

// the only AutoMap instance in the game
AutoMap automap;

struct mline_t
{
    mpoint_t a, b;
};

byte *fb; // pseudo-frame buffer

// player radius used only in am_map.c
#define PLAYERRADIUS 16

// For use if I do walls with outsides/insides
static byte REDS = 256 - 5 * 16;
static byte REDRANGE = 16;
static byte BLUES = 256 - 4 * 16 + 8;
static byte BLUERANGE = 8;
static byte GREENS = 7 * 16;
static byte GREENRANGE = 16;
static byte GRAYS = 6 * 16;
static byte GRAYSRANGE = 16;
static byte BROWNS = 4 * 16;
static byte BROWNRANGE = 16;
static byte YELLOWS = 256 - 32 + 7;
static byte YELLOWRANGE = 1;
static byte DBLACK = 0;
static byte DWHITE = 256 - 47;
static byte PARCH = 0;

// Automap colors
#define BACKGROUND DBLACK
#define YOURCOLORS DWHITE
#define YOURRANGE 0
#define WALLCOLORS REDS
#define WALLRANGE REDRANGE
#define TSWALLCOLORS GRAYS
#define TSWALLRANGE GRAYSRANGE
#define FDWALLCOLORS BROWNS
#define FDWALLRANGE BROWNRANGE
#define CDWALLCOLORS YELLOWS
#define CDWALLRANGE YELLOWRANGE
#define THINGCOLORS GREENS
#define THINGRANGE GREENRANGE
#define SECRETWALLCOLORS WALLCOLORS
#define SECRETWALLRANGE WALLRANGE
#define GRIDCOLORS (GRAYS + GRAYSRANGE / 2)
#define GRIDRANGE 0
#define XHAIRCOLORS GRAYS

enum AMcolor_e
{
    c_bluekey = 0,
    c_yellowkey,
    c_redkey, // or green
    c_teleport,
    c_exit,
    NUM_AMCOLORS
};

static byte AMcolors[3][NUM_AMCOLORS] = {
    // Doom
    {200, 231, 176, 184, 176},
    // Heretic
    {197, 144, 220, 197, 150},
    // Hexen
    {157, 137, 198, 157, 177}};

static byte *AMcolor = NULL;

// keys
#define AM_PANDOWNKEY KEY_DOWNARROW
#define AM_PANUPKEY KEY_UPARROW
#define AM_PANRIGHTKEY KEY_RIGHTARROW
#define AM_PANLEFTKEY KEY_LEFTARROW
#define AM_ZOOMINKEY '='
#define AM_ZOOMOUTKEY '-'
#define AM_STARTKEY KEY_TAB
#define AM_ENDKEY KEY_TAB
#define AM_GOBIGKEY '0'
#define AM_FOLLOWKEY 'f'
#define AM_GRIDKEY 'g'
#define AM_MARKKEY 'm'
#define AM_CLEARMARKKEY 'c'

// how much the automap moves window per tic in frame-buffer coordinates
// moves 140 pixels in 1 second
#define F_PANINC 4
// how much zoom-in per tic
// goes to 2x in 1 second
#define M_ZOOMIN 1.02f
// how much zoom-out per tic
// pulls out to 0.5x in 1 second
#define M_ZOOMOUT (1 / 1.02f)

//
// The vector graphics for the automap.
//  A line drawing of the player pointing right,
//   starting from the middle.
//
#define R ((8.0f * PLAYERRADIUS) / 7)
mline_t player_arrow[] = {{{-R + R / 8, 0}, {R, 0}},    // -----
                          {{R, 0}, {R - R / 2, R / 4}}, // ----->
                          {{R, 0}, {R - R / 2, -R / 4}},
                          {{-R + R / 8, 0}, {-R - R / 8, R / 4}}, // >---->
                          {{-R + R / 8, 0}, {-R - R / 8, -R / 4}},
                          {{-R + 3 * R / 8, 0}, {-R + R / 8, R / 4}}, // >>--->
                          {{-R + 3 * R / 8, 0}, {-R + R / 8, -R / 4}}};
static const int NUMPLYRLINES = sizeof(player_arrow) / sizeof(mline_t);

mline_t cheat_player_arrow[] = {{{-R + R / 8, 0}, {R, 0}},    // -----
                                {{R, 0}, {R - R / 2, R / 6}}, // ----->
                                {{R, 0}, {R - R / 2, -R / 6}},
                                {{-R + R / 8, 0}, {-R - R / 8, R / 6}}, // >----->
                                {{-R + R / 8, 0}, {-R - R / 8, -R / 6}},
                                {{-R + 3 * R / 8, 0}, {-R + R / 8, R / 6}}, // >>----->
                                {{-R + 3 * R / 8, 0}, {-R + R / 8, -R / 6}},
                                {{-R / 2, 0}, {-R / 2, -R / 6}}, // >>-d--->
                                {{-R / 2, -R / 6}, {-R / 2 + R / 6, -R / 6}},
                                {{-R / 2 + R / 6, -R / 6}, {-R / 2 + R / 6, R / 4}},
                                {{-R / 6, 0}, {-R / 6, -R / 6}}, // >>-dd-->
                                {{-R / 6, -R / 6}, {0, -R / 6}},
                                {{0, -R / 6}, {0, R / 4}},
                                {{R / 6, R / 4}, {R / 6, -R / 7}}, // >>-ddt->
                                {{R / 6, -R / 7}, {R / 6 + R / 32, -R / 7 - R / 32}},
                                {{R / 6 + R / 32, -R / 7 - R / 32}, {R / 6 + R / 10, -R / 7}}};
#undef R
static const int NUMCHEATPLYRLINES = sizeof(cheat_player_arrow) / sizeof(mline_t);

#define R 1.0f
mline_t triangle_guy[] = {{{-.867f * R, -.5f * R}, {.867f * R, -.5f * R}},
                          {{.867f * R, -.5f * R}, {0, R}},
                          {{0, R}, {-.867f * R, -.5f * R}}};
#undef R
static const int NUMTRIANGLEGUYLINES = sizeof(triangle_guy) / sizeof(mline_t);

#define R 1.0f
mline_t thintriangle_guy[] = {{{-.5f * R, -.7f * R}, {R, 0}},
                              {{R, 0}, {-.5f * R, .7f * R}},
                              {{-.5f * R, .7f * R}, {-.5f * R, -.7f * R}}};
#undef R
static const int NUMTHINTRIANGLEGUYLINES = sizeof(thintriangle_guy) / sizeof(mline_t);

// location of window on screen
static int f_x;
static int f_y;

// size of window on screen
static int f_w;
static int f_h;

static int lightlev; // used for funky strobing effect

static mpoint_t m_paninc;    // how far the window pans each tic (map coords)
static fixed_t mtof_zoommul; // how far the window zooms in each tic (map coords)
static fixed_t ftom_zoommul; // how far the window zooms in each tic (fb coords)

// width/height of window on map (map coords)
static fixed_t m_w;
static fixed_t m_h;

static fixed_t m_x, m_y;   // LL x,y where the window is on the map (map coords)
static fixed_t m_x2, m_y2; // UR x,y where the window is on the map (map coords)

// zoom
static fixed_t min_scale_mtof; // used to tell when to stop zooming out
static fixed_t max_scale_mtof; // used to tell when to stop zooming in
static fixed_t scale_mtof;     // used by MTOF to scale from map-to-frame-buffer coords
static fixed_t scale_ftom; // used by FTOM to scale from frame-buffer-to-map coords (=1/scale_mtof)

// translates between frame-buffer and map distances
inline fixed_t FTOM(int x)
{
    return x * scale_ftom;
}
inline int MTOF(fixed_t x)
{
    return (x * scale_mtof).floor();
}
// translates between frame-buffer and map coordinates
#define CXMTOF(x) (f_x + MTOF((x) - m_x))
#define CYMTOF(y) (f_y + (f_h - MTOF((y) - m_y)))

// old stuff for recovery later
static fixed_t old_m_w, old_m_h;
static fixed_t old_m_x, old_m_y;

// old location used by the Follower routine
static mpoint_t f_oldloc;

// Calculates the slope and slope according to the x-axis of a line
// segment in map coordinates (with the upright y-axis n' all) so
// that it can be used with the brain-dead drawing stuff.
/*
struct islope_t
{
  fixed_t slp, islp;
};

TODO
static void AM_getIslope(mline_t *ml, islope_t *is)
{
  int dx, dy;

  dy = ml->a.y - ml->b.y;
  dx = ml->b.x - ml->a.x;
  if (!dy) is->islp = (dx<0?-MAXINT:MAXINT);
  else is->islp = FixedDiv(dx, dy);
  if (!dx) is->slp = (dy<0?-MAXINT:MAXINT);
  else is->slp = FixedDiv(dy, dx);

}
*/

AutoMap::AutoMap()
{
    mp = NULL;
    mpawn = NULL;

    followplayer = true;
    grid = false;
    for (int k = 0; k < NUM_LOCALHUMANS; k++)
        ClearMark(k);

    mapback = NULL;

    active = false;
    translucent = false;
    am_recalc = true;
    am_cheating = 0;
}

void AutoMap::Startup()
{
    if (devparm)
        CONS_Printf("Starting up the automap.\n");

    mapback = (fc.FindNumForName("AUTOPAGE") >= 0) ? materials.Get("AUTOPAGE") : NULL;
}

// opens the automap, centered on p
void AutoMap::Open(const PlayerPawn *p)
{
    if (active)
        return;

    mpawn = p;
    mp = p->mp;

    // just in case...
    if (mp == NULL)
        return;

    // if AutoMap is active(open), it MUST have a valid mp and mpawn
    active = true;
    bigstate = false;

    // FIXME Reset() must also be called if a new map is loaded
    if (am_recalc) // screen size changed
    {
        am_recalc = false;
        Resize();
    }

    InitVariables();

}

// shuts down the automap
void AutoMap::Close()
{
    if (!active)
        return;

    mp = NULL;
    mpawn = NULL;
    active = false;
    hud.RefreshStatusbar();
    R_DrawViewBorder();
}

// should be called after a new map is started
/*
void AutoMap::Reset(const PlayerPawn *p)
{
  CONS_Printf("AM::Reset\n");
  mpawn = p;
  mp = p->mp;
  if (mp == NULL)
    return;

  Resize();
}
*/

// should be called after any vidmode change
void AutoMap::Resize()
{
    if (!active)
    {
        // delay it until opened
        am_recalc = true;
        return;
    }

    // CONS_Printf("AM::Resize\n");

    fb = vid.screens[0];

    f_x = f_y = 0;
    f_w = vid.width;
    f_h = vid.height - hud.stbarheight;

    // sets global variables controlling zoom range.
    fixed_t w = f_w / (mp->root_bbox.box[BOXRIGHT] - mp->root_bbox.box[BOXLEFT]);
    fixed_t h = f_h / (mp->root_bbox.box[BOXTOP] - mp->root_bbox.box[BOXBOTTOM]);

    min_scale_mtof = w < h ? w : h; // min zoom
    max_scale_mtof = fixed_t(f_h) / (2 * PLAYERRADIUS);

    scale_mtof = min_scale_mtof / 0.7f;
    if (scale_mtof > max_scale_mtof)
        scale_mtof = min_scale_mtof;
    scale_ftom = 1 / scale_mtof;
}

// initializes the map window location, panning, zoom, colors etc.
void AutoMap::InitVariables()
{
    f_oldloc.x = fixed_t::FMAX;
    amclock = 0;
    lightlev = 0;

    m_paninc.x = m_paninc.y = 0;
    ftom_zoommul = 1;
    mtof_zoommul = 1;

    // which part of the map is visible?
    m_w = FTOM(f_w);
    m_h = FTOM(f_h);

    m_x = mpawn->pos.x - m_w / 2;
    m_y = mpawn->pos.y - m_h / 2;
    changeWindowLoc();

    // for saving & restoring
    old_m_x = m_x;
    old_m_y = m_y;
    old_m_w = m_w;
    old_m_h = m_h;

    if (game.mode >= gm_heretic)
    {
        // different palette
        /*
        REDS       = 12*8;
        REDRANGE   = 1;
        BLUES      = (256-4*16+8);
        BLUERANGE  = 1;
        GREENS     = 33*8; //224;
        GREENRANGE = 1;
        GRAYS      = (5*8);
        GRAYSRANGE = 1;
        BROWNS     = (14*8);
        BROWNRANGE = 1;
        YELLOWS    = 10*8;
        YELLOWRANGE= 1;
        DBLACK      = 0;
        DWHITE      = 4*8;
        PARCH	  = 13*8-1;
        */
        REDS = 9 * 16 + 1;
        REDRANGE = 16;
        BLUES = 12 * 16;
        BLUERANGE = 16;
        GREENS = 13 * 16 + 1;
        GREENRANGE = 16;
        GRAYS = 0;
        GRAYSRANGE = 16;
        BROWNS = 7 * 16 + 8;
        BROWNRANGE = 8;
        YELLOWS = 9 * 16;
        YELLOWRANGE = 1;
        DBLACK = 0;
        DWHITE = 255;
        PARCH = 13 * 8 - 1;

        if (game.mode == gm_heretic)
            AMcolor = AMcolors[1];
        else
            AMcolor = AMcolors[2]; // hexen
    }
    else
        AMcolor = AMcolors[0]; // doom

    // inform the status bar of the change
    hud.RefreshStatusbar();
}

// pans and clips the "map window" location on the actual Map
void AutoMap::changeWindowLoc()
{
    if (m_paninc.x != 0 || m_paninc.y != 0)
    {
        followplayer = false;
        f_oldloc.x = fixed_t::FMAX;
    }

    m_x += m_paninc.x;
    m_y += m_paninc.y;

    if (m_x + m_w / 2 > mp->root_bbox.box[BOXRIGHT])
        m_x = mp->root_bbox.box[BOXRIGHT] - m_w / 2;
    else if (m_x + m_w / 2 < mp->root_bbox.box[BOXLEFT])
        m_x = mp->root_bbox.box[BOXLEFT] - m_w / 2;

    if (m_y + m_h / 2 > mp->root_bbox.box[BOXTOP])
        m_y = mp->root_bbox.box[BOXTOP] - m_h / 2;
    else if (m_y + m_h / 2 < mp->root_bbox.box[BOXBOTTOM])
        m_y = mp->root_bbox.box[BOXBOTTOM] - m_h / 2;

    m_x2 = m_x + m_w;
    m_y2 = m_y + m_h;
}

// zooms the map window to a new scale
static void AM_activateNewScale()
{
    m_x += m_w / 2;
    m_y += m_h / 2;
    m_w = FTOM(f_w);
    m_h = FTOM(f_h);
    m_x -= m_w / 2;
    m_y -= m_h / 2;
    m_x2 = m_x + m_w;
    m_y2 = m_y + m_h;
}

void AM_saveScaleAndLoc()
{
    old_m_x = m_x;
    old_m_y = m_y;
    old_m_w = m_w;
    old_m_h = m_h;
}

void AutoMap::restoreScaleAndLoc()
{
    m_w = old_m_w;
    m_h = old_m_h;
    if (!followplayer)
    {
        m_x = old_m_x;
        m_y = old_m_y;
    }
    else
    {
        m_x = mpawn->pos.x - m_w / 2;
        m_y = mpawn->pos.y - m_h / 2;
    }
    m_x2 = m_x + m_w;
    m_y2 = m_y + m_h;

    // Change the scaling multipliers
    scale_mtof = f_w / m_w;
    scale_ftom = 1 / scale_mtof;
}

void AutoMap::ClearMark(int seat)
{
    marks[seat].mp = NULL;
}

void AutoMap::Mark(int seat, const Map *m, const mpoint_t &at)
{
    if (MarkOf(seat, m))
    {
        ClearMark(seat);
        return;
    }
    marks[seat].mp = m;
    marks[seat].at = at;
}

const mpoint_t *AutoMap::MarkOf(int seat, const Map *m) const
{
    return m && marks[seat].mp == m ? &marks[seat].at : NULL;
}

void AutoMap::Forget(const Map *m)
{
    for (int k = 0; k < NUM_LOCALHUMANS; k++)
        if (marks[k].mp == m)
            ClearMark(k);
}

//
// set the window scale to the maximum size
//
void AM_minOutWindowScale()
{
    scale_mtof = min_scale_mtof;
    scale_ftom = 1 / scale_mtof;
    AM_activateNewScale();
}

//
// set the window scale to the minimum size
//
void AM_maxOutWindowScale()
{
    scale_mtof = max_scale_mtof;
    scale_ftom = 1 / scale_mtof;
    AM_activateNewScale();
}

void AutoMap::Mark()
{
    if (!active)
        return;
    Mark(0, mp, Looking().centre);
    CONS_Message("%s\n", MarkOf(0, mp) ? AMSTR_MARKEDSPOT : AMSTR_MARKSCLEARED);
}

// Handle events (user inputs) in automap mode
bool AutoMap::Responder(event_t *ev)
{
    static int cheatstate = 0;

    bool rc = false;

    if (!active)
    {
        if (ev->type == ev_keydown && ev->data1 == AM_STARTKEY && !altdown)
        {
            // faB: prevent alt-tab in win32 version to activate automap just before minimizing the
            // app
            //      doesn't do any harm to the DOS version
            if (ViewPlayers.size() && ViewPlayers[0]->pawn)
                Open(ViewPlayers[0]->pawn);
            rc = true;
        }
    }
    else if (ev->type == ev_keydown)
    {
        rc = true;
        switch (ev->data1)
        {
            case AM_PANRIGHTKEY: // pan right
                if (!followplayer)
                    m_paninc.x = FTOM(F_PANINC);
                else
                    rc = false;
                break;
            case AM_PANLEFTKEY: // pan left
                if (!followplayer)
                    m_paninc.x = -FTOM(F_PANINC);
                else
                    rc = false;
                break;
            case AM_PANUPKEY: // pan up
                if (!followplayer)
                    m_paninc.y = FTOM(F_PANINC);
                else
                    rc = false;
                break;
            case AM_PANDOWNKEY: // pan down
                if (!followplayer)
                    m_paninc.y = -FTOM(F_PANINC);
                else
                    rc = false;
                break;
            case AM_ZOOMOUTKEY: // zoom out
                mtof_zoommul = M_ZOOMOUT;
                ftom_zoommul = M_ZOOMIN;
                break;
            case AM_ZOOMINKEY: // zoom in
                mtof_zoommul = M_ZOOMIN;
                ftom_zoommul = M_ZOOMOUT;
                break;
            case AM_ENDKEY:
                Close();
                break;
            case AM_GOBIGKEY:
                bigstate = !bigstate;
                if (bigstate)
                {
                    AM_saveScaleAndLoc();
                    AM_minOutWindowScale();
                }
                else
                    restoreScaleAndLoc();
                break;

                // messages are printed on local console
            case AM_FOLLOWKEY:
                followplayer = !followplayer;
                f_oldloc.x = fixed_t::FMAX;
                CONS_Message(followplayer ? AMSTR_FOLLOWON : AMSTR_FOLLOWOFF);
                break;
            case AM_GRIDKEY:
                grid = !grid;
                CONS_Message(grid ? AMSTR_GRIDON : AMSTR_GRIDOFF);
                break;
            case AM_MARKKEY:
                Mark();
                break;
            case AM_CLEARMARKKEY:
                ClearMark(0);
                CONS_Message(AMSTR_MARKSCLEARED);
                break;
            default:
                cheatstate = 0;
                rc = false;
        }
    }
    else if (ev->type == ev_keyup)
    {
        rc = false;
        switch (ev->data1)
        {
            case AM_PANRIGHTKEY:
                if (!followplayer)
                    m_paninc.x = 0;
                break;
            case AM_PANLEFTKEY:
                if (!followplayer)
                    m_paninc.x = 0;
                break;
            case AM_PANUPKEY:
                if (!followplayer)
                    m_paninc.y = 0;
                break;
            case AM_PANDOWNKEY:
                if (!followplayer)
                    m_paninc.y = 0;
                break;
            case AM_ZOOMOUTKEY:
            case AM_ZOOMINKEY:
                mtof_zoommul = 1;
                ftom_zoommul = 1;
                break;
        }
    }

    return rc;
}

//
// Zooming
//
void AM_changeWindowScale()
{

    // Change the scaling multipliers
    scale_mtof = scale_mtof * mtof_zoommul;
    scale_ftom = 1 / scale_mtof;

    if (scale_mtof < min_scale_mtof)
        AM_minOutWindowScale();
    else if (scale_mtof > max_scale_mtof)
        AM_maxOutWindowScale();
    else
        AM_activateNewScale();
}

void AutoMap::Look(float zoom, float x, float y)
{
    if (!active)
        return;
    if (zoom)
    {
        const fixed_t keys = mtof_zoommul;
        mtof_zoommul = PadZoom(zoom);
        AM_changeWindowScale();
        mtof_zoommul = keys;
    }
    if (x || y)
    {
        const mpoint_t keys = m_paninc;
        m_paninc.x = m_w * fixed_t(x);
        m_paninc.y = m_w * fixed_t(y);
        changeWindowLoc();
        m_paninc = keys;
    }
}

void AutoMap::Follow()
{
    followplayer = true;
    f_oldloc.x = fixed_t::FMAX; // the next tic puts them in the middle
}

MapLook AutoMap::Looking() const
{
    MapLook l;
    l.follow = followplayer;
    l.centre.x = m_x + m_w / 2;
    l.centre.y = m_y + m_h / 2;
    l.width = m_w;
    return l;
}

// Updates on Game Tick
void AutoMap::Ticker()
{
    if (!active)
        return;

    if (mpawn->flags & MF_CORPSE)
    {
        // don't die in auto map, switch view prior to dying
        Close();
        return;
    }

    if (followplayer && (f_oldloc.x != mpawn->pos.x || f_oldloc.y != mpawn->pos.y))
    {
        m_x = FTOM(MTOF(mpawn->pos.x)) - m_w / 2;
        m_y = FTOM(MTOF(mpawn->pos.y)) - m_h / 2;
        m_x2 = m_x + m_w;
        m_y2 = m_y + m_h;
        f_oldloc.x = mpawn->pos.x;
        f_oldloc.y = mpawn->pos.y;

        //  m_x = FTOM(MTOF(mpawn->pos.x - m_w/2));
        //  m_y = FTOM(MTOF(mpawn->pos.y - m_h/2));
        //  m_x = mpawn->pos.x - m_w/2;
        //  m_y = mpawn->pos.y - m_h/2;
    }

    // Change the zoom if necessary
    if (ftom_zoommul != 1)
        AM_changeWindowScale();

    // Change x,y location
    if (m_paninc.x != 0 || m_paninc.y != 0)
        changeWindowLoc();

    // Update light level
    /*
    static int nexttic = 0;
    const int litelevels[] = { 0, 4, 7, 10, 12, 14, 15, 15 };
    static int index = 0;

    // Change light level
    if (++amclock > nexttic)
      {
        lightlev = litelevels[index++];
        if (index == sizeof(litelevels)/sizeof(int))
      index = 0;
        nexttic = amclock + 6 - (amclock % 6);
      }
    */
}

// Clear automap frame buffer.
void AutoMap::clearFB(int color)
{
    if (!mapback)
    {
        if (rendermode == render_opengl)
            oglrenderer->ClearAutomap();
        else
            swpixel::Fill(fb, f_w * f_h, byte(color));
    }
    else
    {
        /*
        static int mapxstart;
        static int mapystart;
        int MAPLUMPHEIGHT = f_h;

        if (followplayer)
          {
            static vertex_t oldplr;

            int dmapx = (MTOF(mpawn->pos.x)-MTOF(oldplr.x)); //fixed point
            int dmapy = (MTOF(oldplr.y)-MTOF(mpawn->pos.y));

            oldplr.x = mpawn->pos.x;
            oldplr.y = mpawn->pos.y;
            mapxstart += dmapx>>1;
            mapystart += dmapy>>1;

            while(mapxstart >= 320)
              mapxstart -= 320;
            while(mapxstart < 0)
              mapxstart += 320;
            while(mapystart >= MAPLUMPHEIGHT)
              mapystart -= MAPLUMPHEIGHT;
            while(mapystart < 0)
              mapystart += MAPLUMPHEIGHT;
          }
        else
          {
            mapxstart += (MTOF(m_paninc.x)>>1);
            mapystart -= (MTOF(m_paninc.y)>>1);
            if( mapxstart >= 320 )
              mapxstart -= 320;
            if( mapxstart < 0 )
              mapxstart += 320;
            if( mapystart >= MAPLUMPHEIGHT )
              mapystart -= MAPLUMPHEIGHT;
            if( mapystart < 0 )
              mapystart += MAPLUMPHEIGHT;
          }

        fixed_t colfrac = FixedDiv(FRACUNIT, vid.dupx << FRACBITS);
        fixed_t rowfrac = FixedDiv(FRACUNIT, vid.dupy << FRACBITS);

        //blit the automap background to the screen.
        byte *dest = vid.screens[0];
        int orig = mapxstart + mapystart*320;
        fixed_t row = 0;
        for (int y=0; y < f_h; y++)
          {
        fixed_t col = 0;
        int base = orig + (row >> FRACBITS)*320;
            for (int x=0; x < f_w; x++)
              {
            int i = base + (col >> FRACBITS);
                *dest++ = mapback[i % (320*(200-65))];
            col += colfrac;
              }
        row += rowfrac;
          }
        */

        mapback->DrawFill(0, 0, f_w, f_h);
    }
}

//
// Automap clipping of lines.
//
// Based on Cohen-Sutherland clipping algorithm but with a slightly
// faster reject and precalculated slopes.  If the speed is needed,
// use a hash algorithm to handle  the common cases.
//
static bool AM_clipMline(mline_t *ml, fline_t *fl)
{
    enum
    {
        LEFT = 1,
        RIGHT = 2,
        BOTTOM = 4,
        TOP = 8
    };

    register int outcode1 = 0;
    register int outcode2 = 0;
    register int outside;

    fpoint_t tmp;
    int dx;
    int dy;

#define DOOUTCODE(oc, mx, my)                                                                      \
    (oc) = 0;                                                                                      \
    if ((my) < 0)                                                                                  \
        (oc) |= TOP;                                                                               \
    else if ((my) >= f_h)                                                                          \
        (oc) |= BOTTOM;                                                                            \
    if ((mx) < 0)                                                                                  \
        (oc) |= LEFT;                                                                              \
    else if ((mx) >= f_w)                                                                          \
        (oc) |= RIGHT;

    // do trivial rejects and outcodes
    if (ml->a.y > m_y2)
        outcode1 = TOP;
    else if (ml->a.y < m_y)
        outcode1 = BOTTOM;

    if (ml->b.y > m_y2)
        outcode2 = TOP;
    else if (ml->b.y < m_y)
        outcode2 = BOTTOM;

    if (outcode1 & outcode2)
        return false; // trivially outside

    if (ml->a.x < m_x)
        outcode1 |= LEFT;
    else if (ml->a.x > m_x2)
        outcode1 |= RIGHT;

    if (ml->b.x < m_x)
        outcode2 |= LEFT;
    else if (ml->b.x > m_x2)
        outcode2 |= RIGHT;

    if (outcode1 & outcode2)
        return false; // trivially outside

    // transform to frame-buffer coordinates.
    fl->a.x = CXMTOF(ml->a.x);
    fl->a.y = CYMTOF(ml->a.y);
    fl->b.x = CXMTOF(ml->b.x);
    fl->b.y = CYMTOF(ml->b.y);

    DOOUTCODE(outcode1, fl->a.x, fl->a.y);
    DOOUTCODE(outcode2, fl->b.x, fl->b.y);

    if (outcode1 & outcode2)
        return false;

    while (outcode1 | outcode2)
    {
        // may be partially inside box
        // find an outside point
        if (outcode1)
            outside = outcode1;
        else
            outside = outcode2;

        // clip to each side
        if (outside & TOP)
        {
            dy = fl->a.y - fl->b.y;
            dx = fl->b.x - fl->a.x;
            tmp.x = fl->a.x + (dx * (fl->a.y)) / dy;
            tmp.y = 0;
        }
        else if (outside & BOTTOM)
        {
            dy = fl->a.y - fl->b.y;
            dx = fl->b.x - fl->a.x;
            tmp.x = fl->a.x + (dx * (fl->a.y - f_h)) / dy;
            tmp.y = f_h - 1;
        }
        else if (outside & RIGHT)
        {
            dy = fl->b.y - fl->a.y;
            dx = fl->b.x - fl->a.x;
            tmp.y = fl->a.y + (dy * (f_w - 1 - fl->a.x)) / dx;
            tmp.x = f_w - 1;
        }
        else if (outside & LEFT)
        {
            dy = fl->b.y - fl->a.y;
            dx = fl->b.x - fl->a.x;
            tmp.y = fl->a.y + (dy * (-fl->a.x)) / dx;
            tmp.x = 0;
        }

        if (outside == outcode1)
        {
            fl->a = tmp;
            DOOUTCODE(outcode1, fl->a.x, fl->a.y);
        }
        else
        {
            fl->b = tmp;
            DOOUTCODE(outcode2, fl->b.x, fl->b.y);
        }

        if (outcode1 & outcode2)
            return false; // trivially outside
    }

    return true;
}
#undef DOOUTCODE

//
// Classic Bresenham w/ whatever optimizations needed for speed
//
static void AM_drawFline_soft(fline_t *fl, int color)
{
    register int x;
    register int y;
    register int dx;
    register int dy;
    register int sx;
    register int sy;
    register int ax;
    register int ay;
    register int d;

#ifdef PARANOIA
    static int fuck = 0;

    // For debugging only
    if (fl->a.x < 0 || fl->a.x >= f_w || fl->a.y < 0 || fl->a.y >= f_h || fl->b.x < 0 ||
        fl->b.x >= f_w || fl->b.y < 0 || fl->b.y >= f_h)
    {
        CONS_Printf("line clipping problem %d \r", fuck++);
        return;
    }
#endif

#define PUTDOT(xx, yy, cc) swpixel::Put(fb + size_t((yy) * vid.width + (xx)) * swpixel::Bpp(), (cc))

    dx = fl->b.x - fl->a.x;
    ax = 2 * (dx < 0 ? -dx : dx);
    sx = dx < 0 ? -1 : 1;

    dy = fl->b.y - fl->a.y;
    ay = 2 * (dy < 0 ? -dy : dy);
    sy = dy < 0 ? -1 : 1;

    x = fl->a.x;
    y = fl->a.y;

    if (ax > ay)
    {
        d = ay - ax / 2;
        while (1)
        {
            PUTDOT(x, y, color);
            if (x == fl->b.x)
                return;
            if (d >= 0)
            {
                y += sy;
                d -= ax;
            }
            x += sx;
            d += ay;
        }
    }
    else
    {
        d = ax - ay / 2;
        while (1)
        {
            PUTDOT(x, y, color);
            if (y == fl->b.y)
                return;
            if (d >= 0)
            {
                x += sx;
                d -= ay;
            }
            y += sy;
            d += ax;
        }
    }
}

//
// Clip lines, draw visible parts of lines.
//
static void AM_drawMline(mline_t *ml, int color)
{
    static fline_t fl;

    if (AM_clipMline(ml, &fl))
    {
        if (rendermode == render_opengl)
            oglrenderer->DrawAutomapLine(&fl, color); //, color);
        else
            AM_drawFline_soft(&fl, color); // draws it on frame buffer using fb coords
    }
}

/// Draws flat (floor/ceiling tile) aligned grid lines.
void AutoMap::drawGrid(int color)
{
    fixed_t x, y;
    fixed_t start, end;
    mline_t ml;

    // Figure out start of vertical gridlines
    start = m_x;
    fixed_t temp = mp->blockmap->FracX(start);
    if (temp != 0)
        start += MAPBLOCKUNITS - temp;
    end = m_x + m_w;

    // draw vertical gridlines
    ml.a.y = m_y;
    ml.b.y = m_y + m_h;
    for (x = start; x < end; x += MAPBLOCKUNITS)
    {
        ml.a.x = x;
        ml.b.x = x;
        AM_drawMline(&ml, color);
    }

    // Figure out start of horizontal gridlines
    start = m_y;
    temp = mp->blockmap->FracY(start);
    if (temp != 0)
        start += MAPBLOCKUNITS - temp;
    end = m_y + m_h;

    // draw horizontal gridlines
    ml.a.x = m_x;
    ml.b.x = m_x + m_w;
    for (y = start; y < end; y += MAPBLOCKUNITS)
    {
        ml.a.y = y;
        ml.b.y = y;
        AM_drawMline(&ml, color);
    }
}

// Determines visible lines, draws them.
// This is LineDef based, not LineSeg based.
void AutoMap::drawWalls()
{
    int i;
    static mline_t l;
    // TODO polyobjs

    for (i = 0; i < mp->numlines; i++)
    {
        l.a.x = mp->lines[i].v1->x;
        l.a.y = mp->lines[i].v1->y;
        l.b.x = mp->lines[i].v2->x;
        l.b.y = mp->lines[i].v2->y;
        if (am_cheating || (mp->lines[i].flags & ML_MAPPED))
        {
            if ((mp->lines[i].flags & ML_DONTDRAW) && !am_cheating)
                continue;
            if (!mp->lines[i].backsector)
            {
                AM_drawMline(&l, WALLCOLORS + lightlev);
            }
            else
            {
                switch (mp->lines[i].special)
                {
                    case 13: // locked doors
                    case 83: // ACS_Locked_Execute
                        // mp->lines[i].args[3] = lock type
                        // AM_drawMline(&l, AMcolor[c_bluekey]);
                        // AM_drawMline(&l, AMcolor[c_yellowkey]);
                        AM_drawMline(&l, AMcolor[c_redkey]); // red/green
                        break;

                    case 70: // teleporters
                    case 71:
                        AM_drawMline(&l, AMcolor[c_teleport]);
                        break;

                    case 74: // level teleporters
                    case 75:
                        AM_drawMline(&l, AMcolor[c_exit]);
                        break;

                    default:
                        if (mp->lines[i].flags & ML_SECRET) // secret door
                        {
                            if (am_cheating)
                                AM_drawMline(&l, SECRETWALLCOLORS + lightlev);
                            else
                                AM_drawMline(&l, WALLCOLORS + lightlev);
                        }
                        else if (mp->lines[i].backsector->floorheight !=
                                 mp->lines[i].frontsector->floorheight)
                        {
                            AM_drawMline(&l, FDWALLCOLORS + lightlev); // floor level change
                        }
                        else if (mp->lines[i].backsector->ceilingheight !=
                                 mp->lines[i].frontsector->ceilingheight)
                        {
                            AM_drawMline(&l, CDWALLCOLORS + lightlev); // ceiling level change
                        }
                        else if (am_cheating)
                        {
                            AM_drawMline(&l, TSWALLCOLORS + lightlev);
                        }
                }
            }
        }
        else if (mpawn->powers[pw_allmap])
        {
            if (!(mp->lines[i].flags & ML_DONTDRAW))
                AM_drawMline(&l, GRAYS + 3);
        }
    }
}

//
// Rotation in 2D.
// Used to rotate player arrow line character.
//
void AM_rotate(fixed_t *x, fixed_t *y, angle_t a)
{
    fixed_t tmpx = *x * Cos(a) - *y * Sin(a);
    *y = *x * Sin(a) + *y * Cos(a);
    *x = tmpx;
}

static void AM_drawLineCharacter(mline_t *lineguy,
                                 int lineguylines,
                                 fixed_t scale,
                                 angle_t angle,
                                 int color,
                                 fixed_t x,
                                 fixed_t y)
{
    int i;
    mline_t l;

    for (i = 0; i < lineguylines; i++)
    {
        l.a.x = lineguy[i].a.x;
        l.a.y = lineguy[i].a.y;

        if (scale != 0)
        {
            l.a.x = scale * l.a.x;
            l.a.y = scale * l.a.y;
        }

        if (angle)
            AM_rotate(&l.a.x, &l.a.y, angle);

        l.a.x += x;
        l.a.y += y;

        l.b.x = lineguy[i].b.x;
        l.b.y = lineguy[i].b.y;

        if (scale != 0)
        {
            l.b.x = scale * l.b.x;
            l.b.y = scale * l.b.y;
        }

        if (angle)
            AM_rotate(&l.b.x, &l.b.y, angle);

        l.b.x += x;
        l.b.y += y;

        AM_drawMline(&l, color);
    }
}

/// The colour of a player's arrow, as bright as the light of their controller.
static int ArrowColour(const PlayerPawn *p)
{
    const padextras::Rgb c = padextras::Light(p->pres->color);
    return NearestColor(c.r, c.g, c.b);
}

void AutoMap::drawPlayers()
{
    int n = mp->players.size();
    // alone your arrow is white, as it always was
    const int own = n > 1 && mpawn->pres ? ArrowColour(mpawn) : DWHITE;

    for (int i = 0; i < n; i++)
    {
        PlayerPawn *p = mp->players[i]->pawn;
        if (p == NULL)
            continue;

        if (p == mpawn)
        {
            if (am_cheating)
                AM_drawLineCharacter(
                    cheat_player_arrow, NUMCHEATPLYRLINES, 0, p->yaw, own, p->pos.x, p->pos.y);
            else
                AM_drawLineCharacter(
                    player_arrow, NUMPLYRLINES, 0, p->yaw, own, p->pos.x, p->pos.y);
        }
        else
        {
            int color;

            if (p->powers[pw_invisibility])
                color = 246; // *close* to black
            else
                color = ArrowColour(p);

            AM_drawLineCharacter(player_arrow, NUMPLYRLINES, 0, p->yaw, color, p->pos.x, p->pos.y);
        }
    }
}

void AutoMap::drawThings(int colors, int colorrange)
{
    for (int i = 0; i < mp->numsectors; i++)
    {
        Actor *t = mp->sectors[i].thinglist;
        while (t)
        {
            AM_drawLineCharacter(thintriangle_guy,
                                 NUMTHINTRIANGLEGUYLINES,
                                 16,
                                 t->yaw,
                                 colors + lightlev,
                                 t->pos.x,
                                 t->pos.y);
            t = t->snext;
        }
    }
}

/// The mark of a player, a white cross of the same size at any zoom.
void AutoMap::drawMark(int seat)
{
    const mpoint_t *at = MarkOf(seat, mp);
    if (!at)
        return;
    const int white = NearestColor(255, 255, 255);
    const int size = max(5, f_h / 60);
    const fixed_t r = FTOM(size);
    for (int i = -1; i <= 1; i++) // three lines thick
    {
        const fixed_t x = at->x + FTOM(i);
        mline_t down = {{x - r, at->y + r}, {x + r, at->y - r}};
        mline_t up = {{x - r, at->y - r}, {x + r, at->y + r}};
        AM_drawMline(&down, white);
        AM_drawMline(&up, white);
    }
}

void AM_drawCrosshair(int color)
{
    if (rendermode != render_soft)
    {
        // BP: should be putpixel here
        return;
    }

    if (vid.BytesPerPixel == 1)
        fb[(f_w * (f_h + 1)) / 2] = color; // single point for now
    else
        *((short *)fb + (f_w * (f_h + 1)) / 2) = color8to16[color & 255];
}

void AutoMap::DrawView(int seat, const PlayerPawn *p, MapLook &look, int x, int y, int w, int h)
{
    if (active || !p || !p->mp)
        return;

    mpawn = p;
    mp = p->mp;
    fb = vid.screens[0] + (size_t(y) * vid.width + x) * swpixel::Bpp();
    f_x = f_y = 0;
    f_w = w;
    f_h = h;

    fixed_t sw = f_w / (mp->root_bbox.box[BOXRIGHT] - mp->root_bbox.box[BOXLEFT]);
    fixed_t sh = f_h / (mp->root_bbox.box[BOXTOP] - mp->root_bbox.box[BOXBOTTOM]);
    min_scale_mtof = sw < sh ? sw : sh;
    max_scale_mtof = fixed_t(f_h) / (2 * PLAYERRADIUS);
    scale_mtof = min_scale_mtof / 0.7f;
    if (scale_mtof > max_scale_mtof)
        scale_mtof = min_scale_mtof;

    // as far as the player has zoomed, and no farther than there is anything to see
    const float whole = scale_mtof.Float();
    const float zoomed = whole * look.zoom;
    if (zoomed < min_scale_mtof.Float())
        scale_mtof = min_scale_mtof;
    else if (zoomed > max_scale_mtof.Float())
        scale_mtof = max_scale_mtof;
    else
        scale_mtof = zoomed;
    look.zoom = scale_mtof.Float() / whole;
    scale_ftom = 1 / scale_mtof;
    InitVariables(); // centred on the pawn
    if (!look.follow)
    {
        m_x = look.centre.x - m_w / 2;
        m_y = look.centre.y - m_h / 2;
        changeWindowLoc(); // not off the map
    }
    look.centre.x = m_x + m_w / 2;
    look.centre.y = m_y + m_h / 2;
    look.width = m_w;

    V_FillScreenBox(x, y, w, h, 0, 0, 0);
    if (rendermode == render_opengl)
    {
        // the viewport is the player's whole cell: lines are placed as parts of that
        oglrenderer->automap_width = w;
        oglrenderer->automap_height = vid.height / 2;
        safe::MatrixMode(GL_PROJECTION);
        safe::PushMatrix();
        safe::LoadIdentity();
        safe::Ortho(0, 1, 0, 1, -1, 1);
        safe::MatrixMode(GL_MODELVIEW);
        safe::PushMatrix();
        safe::LoadIdentity();
    }

    drawWalls();
    drawMark(seat);
    drawPlayers();

    if (rendermode == render_opengl)
    {
        safe::MatrixMode(GL_PROJECTION);
        safe::PopMatrix();
        safe::MatrixMode(GL_MODELVIEW);
        safe::PopMatrix();
        oglrenderer->automap_width = oglrenderer->automap_height = 0;
        oglrenderer->ClearDrawColorAndLights();
    }

    mp = NULL;
    mpawn = NULL;
    am_recalc = true; // the full screen map has to work out its own window again
}

// draws the Automap
void AutoMap::Drawer()
{
    if (!active)
        return;

    // CONS_Printf("AM::Drawer\n");
    //  Map *mp and PlayerPawn *mpawn must now be set!

    if (rendermode == render_opengl)
        oglrenderer->Setup2DMode_Full(); // over the whole screen, wider than 4:3 too
    clearFB(BACKGROUND);
    if (grid)
        drawGrid(GRIDCOLORS);
    drawWalls();
    drawMark(0);
    drawPlayers();
    if (am_cheating == 2)
        drawThings(THINGCOLORS, THINGRANGE);

    AM_drawCrosshair(XHAIRCOLORS);

    if (rendermode == render_opengl)
    {
        oglrenderer->ClearDrawColorAndLights();
        oglrenderer->Setup2DMode();
    }

    // mapname
    {
        const char *mapname = mp->info->nicename.c_str();
        // above what a controller's buttons do
        int y = vid.height - hud.stbarheight - max(30, I_PadMapHelpHeight());
        font_t *font = font_t::GetMenuFont();
        font->DrawString(22 * vid.dupx, y - font->Height() * vid.dupy, mapname, V_SSIZE);
    }

    // CONS_Printf("AM::Drawer n\n");
    // V_MarkRect(f_x, f_y, f_w, f_h);
}

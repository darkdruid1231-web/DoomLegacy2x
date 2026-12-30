// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: wi_stuff.cpp 527 2008-01-27 02:25:14Z smite-meister $
//
// Copyright (C) 1993-1996 by id Software, Inc.
// Copyright (C) 1998-2007 by DooM Legacy Team.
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
/// \brief Intermission screens.

#include <vector>

#include "command.h"
#include "console.h"
#include "cvars.h"
#include "doomdef.h"

#include "d_event.h"
#include "hud.h"
#include "match_screens.h"
#include "wi_stuff.h"
#include "chex.h"
#include "g_umapinfo.h"

#include "g_game.h"
#include "g_level.h"
#include "g_map.h"
#include "g_mapinfo.h"
#include "g_pawn.h"
#include "g_player.h"

#include "m_random.h"
#include "r_data.h"
#include "r_main.h" // colormap etc.

#include "i_video.h"
#include "s_sound.h"
#include "screen.h"
#include "sounds.h"
#include "v_video.h"

#include "w_wad.h"
#include "z_zone.h"

#define FB (0 | V_SCALE)

#define NUMEPISODES 4
#define NUMMAPS 9

// Data needed to add patches to full screen intermission pics.
// Patches are statistics messages, and animations.
// Loads of by-pixel layout and placement, offsets etc.

// GLOBAL LOCATIONS
#define WI_TITLEY 2
#define WI_SPACINGY 33

// SINGLE-PLAYER STUFF
#define SP_STATSX 50
#define SP_STATSY 50

#define SP_TIMEX 16
#define SP_TIMEY (BASEVIDHEIGHT - 32)

// NET GAME STUFF
#define NG_STATSY 50
#define NG_STATSX (32 + star->worldwidth / 2 + 32 * !dofrags)

#define NG_SPACINGX 64

// DEATHMATCH STUFF
#define DM_MATRIXX 16
#define DM_MATRIXY 24

#define DM_SPACINGX 32

#define DM_TOTALSX 269

#define DM_KILLERSX 0
#define DM_KILLERSY 100
#define DM_VICTIMSX 5
#define DM_VICTIMSY 50
// in sec
#define DM_WAIT 20

// the only instance of the Intermission handler class
Intermission wi;

//================================================================
//    Animations and map locations
//================================================================

enum animenum_t
{
    ANIM_ALWAYS,
    ANIM_RANDOM,
    ANIM_LEVEL
};

struct point_t ///< two ints, as match::EpisodeMap::spots
{
    int x;
    int y;
};

/// Intermission background animation.
struct anim_t
{
    animenum_t type;

    // period in tics between animations
    int period;

    // number of animation frames
    int nanims;

    // location of animation
    point_t loc;

    // ALWAYS: n/a,
    // RANDOM: period deviation (<256),
    // LEVEL: level
    int data1;

    // ALWAYS: n/a,
    // RANDOM: random base period,
    // LEVEL: n/a
    int data2;

    // actual graphics for frames of animations
    Material *p[3];

    // following must be initialized to zero before use!

    // next value of bcount (used in conjunction with period)
    int nexttic;

    // last drawn animation frame
    int lastdrawn;

    // next frame number to animate
    int ctr;

    // used by RANDOM and LEVEL when animating
    int state;
};

static point_t DoomMapSpots[3][NUMMAPS] = {
    // Episode 1 World Map
    {
        {185, 164}, // location of level 0 (CJ)
        {148, 143}, // location of level 1 (CJ)
        {69, 122},  // location of level 2 (CJ)
        {209, 102}, // location of level 3 (CJ)
        {116, 89},  // location of level 4 (CJ)
        {166, 55},  // location of level 5 (CJ)
        {71, 56},   // location of level 6 (CJ)
        {135, 29},  // location of level 7 (CJ)
        {71, 24}    // location of level 8 (CJ)
    },

    // Episode 2 World Map should go here
    {
        {254, 25},  // location of level 0 (CJ)
        {97, 50},   // location of level 1 (CJ)
        {188, 64},  // location of level 2 (CJ)
        {128, 78},  // location of level 3 (CJ)
        {214, 92},  // location of level 4 (CJ)
        {133, 130}, // location of level 5 (CJ)
        {208, 136}, // location of level 6 (CJ)
        {148, 140}, // location of level 7 (CJ)
        {235, 158}  // location of level 8 (CJ)
    },

    // Episode 3 World Map should go here
    {
        {156, 168}, // location of level 0 (CJ)
        {48, 154},  // location of level 1 (CJ)
        {174, 95},  // location of level 2 (CJ)
        {265, 75},  // location of level 3 (CJ)
        {130, 48},  // location of level 4 (CJ)
        {279, 23},  // location of level 5 (CJ)
        {198, 48},  // location of level 6 (CJ)
        {140, 25},  // location of level 7 (CJ)
        {281, 136}  // location of level 8 (CJ)
    }};

// same for Heretic
static point_t HereticMapSpots[3][NUMMAPS] = {{{172, 78},
                                               {86, 90},
                                               {73, 66},
                                               {159, 95},
                                               {148, 126},
                                               {132, 54},
                                               {131, 74},
                                               {208, 138},
                                               {52, 101}},
                                              {{218, 57},
                                               {137, 81},
                                               {155, 124},
                                               {171, 68},
                                               {250, 86},
                                               {136, 98},
                                               {203, 90},
                                               {220, 140},
                                               {279, 106}},
                                              {{86, 99},
                                               {124, 103},
                                               {154, 79},
                                               {202, 83},
                                               {178, 59},
                                               {142, 58},
                                               {219, 66},
                                               {247, 57},
                                               {107, 80}}};

//
// Animation locations for Doom episodes 1, 2 and 3.
// Using patches saves a lot of space,
//  as they replace 320x200 full screen frames.
//
static anim_t epsd0animinfo[] = {{ANIM_ALWAYS, TICRATE / 3, 3, {224, 104}},
                                 {ANIM_ALWAYS, TICRATE / 3, 3, {184, 160}},
                                 {ANIM_ALWAYS, TICRATE / 3, 3, {112, 136}},
                                 {ANIM_ALWAYS, TICRATE / 3, 3, {72, 112}},
                                 {ANIM_ALWAYS, TICRATE / 3, 3, {88, 96}},
                                 {ANIM_ALWAYS, TICRATE / 3, 3, {64, 48}},
                                 {ANIM_ALWAYS, TICRATE / 3, 3, {192, 40}},
                                 {ANIM_ALWAYS, TICRATE / 3, 3, {136, 16}},
                                 {ANIM_ALWAYS, TICRATE / 3, 3, {80, 16}},
                                 {ANIM_ALWAYS, TICRATE / 3, 3, {64, 24}}};

static anim_t epsd1animinfo[] = {{ANIM_LEVEL, TICRATE / 3, 1, {128, 136}, 1},
                                 {ANIM_LEVEL, TICRATE / 3, 1, {128, 136}, 2},
                                 {ANIM_LEVEL, TICRATE / 3, 1, {128, 136}, 3},
                                 {ANIM_LEVEL, TICRATE / 3, 1, {128, 136}, 4},
                                 {ANIM_LEVEL, TICRATE / 3, 1, {128, 136}, 5},
                                 {ANIM_LEVEL, TICRATE / 3, 1, {128, 136}, 6},
                                 {ANIM_LEVEL, TICRATE / 3, 1, {128, 136}, 7},
                                 {ANIM_LEVEL, TICRATE / 3, 3, {192, 144}, 8},
                                 {ANIM_LEVEL, TICRATE / 3, 1, {128, 136}, 8}};

static anim_t epsd2animinfo[] = {{ANIM_ALWAYS, TICRATE / 3, 3, {104, 168}},
                                 {ANIM_ALWAYS, TICRATE / 3, 3, {40, 136}},
                                 {ANIM_ALWAYS, TICRATE / 3, 3, {160, 96}},
                                 {ANIM_ALWAYS, TICRATE / 3, 3, {104, 80}},
                                 {ANIM_ALWAYS, TICRATE / 3, 3, {120, 32}},
                                 {ANIM_ALWAYS, TICRATE / 4, 3, {40, 0}}};

static int NUMANIMS[NUMEPISODES] = {sizeof(epsd0animinfo) / sizeof(anim_t),
                                    sizeof(epsd1animinfo) / sizeof(anim_t),
                                    sizeof(epsd2animinfo) / sizeof(anim_t)};

static anim_t *anims[NUMEPISODES] = {epsd0animinfo, epsd1animinfo, epsd2animinfo};

//================================================================
//       GENERAL DATA
//================================================================

// States for single-player
#define SP_KILLS 0
#define SP_ITEMS 2
#define SP_SECRET 4
#define SP_FRAGS 6
#define SP_TIME 8
#define SP_PAR ST_TIME

#define SP_PAUSE 1

// in seconds
#define SHOWNEXTLOCDELAY 4

//
//      GRAPHICS
//

// background (map of levels).
static Material *intermission_bg;

// You Are Here graphic
static Material *yah[2];

// splat
static Material *splat;

// %, : graphics
static Material *percent, *colon;

// 0-9 graphics, minus sign
static Material *num[11];

// "Finished!" graphics
static Material *finished_tex;

// "Entering" graphic
static Material *entering_tex;

// "secret"
static Material *sp_secret;

// "Kills", "Scrt", "Items", "Frags"
static Material *kills;
static Material *secret;
static Material *items;
static Material *frags;

// Time sucks.
static Material *timePatch;
static Material *par;
static Material *sucks;

// "killers", "victims"
static Material *killers;
static Material *victims;

// "Total"
static Material *ptotal;

// your face, your dead face, face background
static Material *star;
static Material *bstar;
static Material *stpb;

// Name graphics of each level (centered)
static Material *lastname_tex, *nextname_tex;

// UMAPINFO: author names under the level names, and a background for the "entering" screen
static const char *last_author, *next_author;
static Material *enterpic_tex;

/// local class for drawing numbers
class WI_Number
{
  protected:
    Material **tex; ///< graphics for numbers 0-9, tex[10] is the minus sign
    Material *pcent;

  public:
    void Set(Material **t, Material *p)
    {
        tex = t;
        pcent = p;
    };

    float Draw(float x, float y, int n, int digits = 2);
    float DrawPercent(float x, float y, int n);
};

float WI_Number::DrawPercent(float x, float y, int n)
{
    if (n < 0)
        return x;

    pcent->Draw(x, y, FB);
    return Draw(x, y, n, -1);
}

float WI_Number::Draw(float x, float y, int n, int digits)
{
    // how many digits are needed?
    if (digits < 0)
    {
        if (n == 0)
            digits = 1;
        else
        {
            digits = 0;
            int temp = n;

            while (temp)
            {
                temp /= 10;
                digits++;
            }
        }
    }

    bool neg = n < 0;

    if (neg)
        n = -n;

    // if non-number, do not draw it
    if (n == 1994)
        return 0;

    float w = tex[0]->worldwidth;

    // draw the new number
    while (digits--)
    {
        x -= w;
        tex[n % 10]->Draw(x, y, FB);
        n /= 10;
    }

    // draw a minus sign if necessary
    if (neg)
        tex[10]->Draw(x -= 8, y, FB);

    return x;
}

/// the single instance of WI_Number
WI_Number Num;

//========================================================================

// The author of a map named by UMAPINFO, in the small font below the name of the map
static void WI_drawAuthor(const char *author, float &y)
{
    if (!author || !*author || !hud_font)
        return;
    hud_font->DrawString((BASEVIDWIDTH - hud_font->StringWidth(author)) / 2, y, author, FB);
    y += 5 * hud_font->Height() / 4;
}

// The results screen's words and numbers in the menus' TrueType font.  NULL where there is none
// (Heretic, Hexen): the screen then keeps its pictures.
static font_t *WI_font()
{
    return font_t::GetTitleFont();
}

// Words are written as the menus write them, a capital and then small capitals; a string that
// starts with a digit or a colon is a number, in the face whose digits match.
static font_t *WI_fontFor(const char *str)
{
    return (*str == ':' || (*str >= '0' && *str <= '9')) ? font_t::GetNumberFont() : WI_font();
}

static float WI_textWidth(const char *str)
{
    return WI_fontFor(str)->StringWidth(str);
}

static void WI_text(float x, float y, const char *str, int flags = 0)
{
    font_t *f = WI_fontFor(str);
    if (f != WI_font())
        y += 2; // digits are shorter than the capitals: keep them on the same base line
    f->DrawString(x, y, str, FB | flags);
}

// a level name across the middle, without the "E1M1: " or "level 1: " in front of it
static float WI_levelName(const char *name, float y)
{
    const char *colon = strstr(name, ": ");
    if (colon && (!strncasecmp(name, "level ", 6) || (toupper(name[0]) == 'E' && colon == name + 4)))
        name = colon + 2;

    WI_text((BASEVIDWIDTH - WI_textWidth(name)) / 2, y, name, V_WHITEMAP);
    return y + 16;
}

static void WI_heading(const char *str, float y)
{
    WI_text((BASEVIDWIDTH - WI_textWidth(str)) / 2, y, str);
}

// Draws "<Levelname> Finished!"
static void WI_drawLF(const char *name)
{
    float y = WI_TITLEY;

    if (WI_font())
    {
        y = WI_levelName(name, y);
        WI_drawAuthor(last_author, y);
        WI_heading("Finished", y);
        return;
    }

    // draw <LevelName>
    if (lastname_tex)
    {
        // use levelname graphic if we have one
        lastname_tex->Draw((BASEVIDWIDTH - (lastname_tex->worldwidth)) / 2, y, FB);
        y += (5 * lastname_tex->worldheight) / 4;
    }
    else if (font_t *nf = big_font ? big_font : hud_font)
    {
        // Doom has pictures for the names, UMAPINFO names are text (1x uses the small font)
        nf->DrawString((BASEVIDWIDTH - nf->StringWidth(name)) / 2, y, name, FB);
        y += 5 * nf->Height() / 4;
        WI_drawAuthor(last_author, y); // 1x WI_Draw_LF
    }

    // draw "Finished!"
    if (finished_tex)
        finished_tex->Draw((BASEVIDWIDTH - (finished_tex->worldwidth)) / 2, y, FB);
    else if (big_font)
        big_font->DrawString(
            (BASEVIDWIDTH - big_font->StringWidth("Finished")) / 2, y, "Finished", FB);
}

// Draws "Entering <LevelName>"
static void WI_drawEL(const char *nextname)
{
    float y = WI_TITLEY;

    if (WI_font())
    {
        WI_heading("Entering", y);
        y = WI_levelName(nextname, y + 16);
        WI_drawAuthor(next_author, y);
        return;
    }

    // draw "Entering"
    if (entering_tex)
    {
        entering_tex->Draw((BASEVIDWIDTH - entering_tex->worldwidth) / 2, y, FB);
        y += (5 * entering_tex->worldheight) / 4;
    }
    else if (big_font)
    {
        big_font->DrawString(
            (BASEVIDWIDTH - big_font->StringWidth("Entering")) / 2, y, "Entering", FB);
        y += 5 * big_font->Height() / 4;
    }

    // draw level
    if (nextname_tex)
        nextname_tex->Draw((BASEVIDWIDTH - nextname_tex->worldwidth) / 2, y, FB);
    else if (font_t *nf = big_font ? big_font : hud_font)
    {
        nf->DrawString((BASEVIDWIDTH - nf->StringWidth(nextname)) / 2, y, nextname, FB);
        y += 5 * nf->Height() / 4;
        WI_drawAuthor(next_author, y); // 1x WI_Draw_EL
    }
}

// Display level completion time and par,
//  or "sucks" message if overflow.
static void WI_drawTime(float x, float y, int t)
{
    if (t < 0)
        return;

    if (WI_font()) // x is the right-hand end
    {
        const char *str = t > 61 * 59 ? "Sucks"
                          : t >= 3600 ? va("%d:%02d:%02d", t / 3600, t / 60 % 60, t % 60)
                                      : t >= 60 ? va("%d:%02d", t / 60, t % 60)
                                      : va(":%02d", t);
        WI_text(x - WI_textWidth(str), y, str);
        return;
    }

    if (t <= 61 * 59)
    {
        int div = 1;

        do
        {
            int n = (t / div) % 60;
            x = Num.Draw(x, y, n, 2) - colon->worldwidth;
            div *= 60;

            // draw
            if (div == 60 || t / div)
                colon->Draw(x, y, FB);

        } while (t / div);
    }
    else
    {
        // "sucks"
        sucks->Draw(x - sucks->worldwidth, y, FB);
    }
}

//=============================================================
//              Intermission class methods
//=============================================================

Intermission::Intermission()
{
    state = Inactive;
}

bool Intermission::Responder(event_t *ev)
{
    if (game.netgame)
        return false; // fire and use skip ahead, for everyone: see Ticker

    if (ev->type == ev_keydown)
    {
        acceleratestage = true;
        return true;
    }
    else
        return false;
}

// draw background
void Intermission::SlamBackground()
{
    // Heretic has a different bg during statcount
    if (game.mode == gm_heretic && state == StatCount)
        materials.Get("FLOOR16", TEX_floor)->DrawFill(0, 0, vid.width / vid.dupx, vid.height / vid.dupy);
    else if (rendermode == render_soft)
        memcpy(vid.screens[0], vid.screens[1], (size_t)vid.width * vid.height * vid.BytesPerPixel);
    else
        intermission_bg->DrawFullscreen();
}

static void InitAnimatedBack(int episode)
{
    if (episode < 1 || episode > 3)
        return;

    for (int i = 0; i < NUMANIMS[episode - 1]; i++)
    {
        anim_t *a = &anims[episode - 1][i];

        // init variables
        a->ctr = -1;

        // specify the next time to draw it
        if (a->type == ANIM_ALWAYS)
            a->nexttic = 1 + (M_Random() % a->period);
        else if (a->type == ANIM_RANDOM)
            a->nexttic = 1 + a->data2 + (M_Random() % a->data1);
        else if (a->type == ANIM_LEVEL)
            a->nexttic = 1;
    }
}

void Intermission::UpdateAnimatedBack()
{
    if (episode < 1 || episode > 3)
        return;

    for (int i = 0; i < NUMANIMS[episode - 1]; i++)
    {
        anim_t *a = &anims[episode - 1][i];

        if (bcount >= a->nexttic)
        {
            switch (a->type)
            {
                case ANIM_ALWAYS:
                    if (++a->ctr >= a->nanims)
                        a->ctr = 0;
                    a->nexttic = bcount + a->period;
                    break;

                case ANIM_RANDOM:
                    a->ctr++;
                    if (a->ctr == a->nanims)
                    {
                        a->ctr = -1;
                        a->nexttic = bcount + a->data2 + (M_Random() % a->data1);
                    }
                    else
                        a->nexttic = bcount + a->period;
                    break;

                case ANIM_LEVEL:
                    // gawd-awful hack for level anims
                    if (!(state == StatCount && i == 7) && (next % 10) == a->data1)
                    {
                        a->ctr++;
                        if (a->ctr == a->nanims)
                            a->ctr--;
                        a->nexttic = bcount + a->period;
                    }
                    break;
            }
        }
    }
}

static void DrawAnimatedBack(int ep)
{
    if (ep < 1 || ep > 3)
        return;

    for (int i = 0; i < NUMANIMS[ep - 1]; i++)
    {
        anim_t *a = &anims[ep - 1][i];
        if (a->ctr >= 0)
            a->p[a->ctr]->Draw(a->loc.x, a->loc.y, FB);
    }
}

// draws splats and "you are here" marker
void Intermission::DrawYAH()
{
    int ep = (episode - 1) % 3;

    point_t(*mapspots)[NUMMAPS] = DoomMapSpots;
    if (game.mode == gm_heretic)
        mapspots = HereticMapSpots;

    // not QUITE correct, but...
    int n = last % 10;
    for (int i = 0; i <= n; i++)
        splat->Draw(mapspots[ep][i].x, mapspots[ep][i].y, FB);

    // draw flashing ptr
    if (pointeron) // draw the destination 'X'
        yah[0]->Draw(mapspots[ep][next % 10].x, mapspots[ep][next % 10].y, FB);
}

// wait until the next level starts
void Intermission::InitWait()
{
    state = Wait;
    acceleratestage = false;
    count = 10;
    pointeron = true;
}

void Intermission::InitDMStats()
{
    // get the frag tables
    nplayers = game.GetFrags(&dm_score[0], 0);
    game.GetFrags(&dm_score[1], 1);
    game.GetFrags(&dm_score[2], 2);
    game.GetFrags(&dm_score[3], 3);

    // sort all scores
    int i, j, k, max;
    fragsort_t temp;

    for (k = 0; k < 4; k++)
        for (j = 0; j < nplayers; j++)
        {
            max = j;
            for (i = j + 1; i < nplayers; i++)
                if (dm_score[k][i].count > dm_score[k][max].count)
                    max = i;
            if (max != j)
            {
                temp = dm_score[k][j];
                dm_score[k][j] = dm_score[k][max];
                dm_score[k][max] = temp;
            }
        }

    count = TICRATE * DM_WAIT;
}

void Intermission::UpdateDMStats()
{
    if (--count <= 0)
    {
        S_StartLocalAmbSound(sfx_gib);
        InitWait();
    }
}

void Intermission::DrawDMStats()
{
#define RANKINGY 60

    char *timeleft;

    int white = -1;
    // Fab:25-04-98: when you play, you quickly see your frags because your
    //   name is displayed white, when playback demo, you quicly see who's the view.
    // Splitscreen: offset color for second view if present

    if (ViewPlayers.size())
        white = cv_teamplay.value ? ViewPlayers[0]->team : ViewPlayers[0]->number;

    // count frags for each present player
    HU_DrawRanking("Frags", 5, RANKINGY, dm_score[0], nplayers, false, white);

    // count buchholz
    HU_DrawRanking("Buchholz", 85, RANKINGY, dm_score[1], nplayers, false, white);

    // count individual
    HU_DrawRanking("Indiv.", 165, RANKINGY, dm_score[2], nplayers, false, white);

    // count deads
    HU_DrawRanking("Deaths", 245, RANKINGY, dm_score[3], nplayers, false, white);

    timeleft = va("start in %d", count / TICRATE);
    hud_font->DrawString(200, 30, timeleft, V_WHITEMAP | V_SCALE);
}

/* old code
static void WI_ddrawDeathmatchStats()
{
    lh = WI_SPACINGY;

    // draw stat titles (top line)
    total->Draw(DM_TOTALSX-total->worldwidth/2,DM_MATRIXY-WI_SPACINGY+10,FB);

     killers->Draw(DM_KILLERSX, DM_KILLERSY, FB);
     victims->Draw(DM_VICTIMSX, DM_VICTIMSY, FB);

    // draw P?
    x = DM_MATRIXX + DM_SPACINGX;
    y = DM_MATRIXY;

    for (i=0 ; i<MAXPLAYERS ; i++)
    {
        if (playeringame[i])
        {
      colormap = translationtables[players[i].skincolor];

        V_DrawMappedPatch(x-stpb->worldwidth/2,
                        DM_MATRIXY - WI_SPACINGY,
                        FB,
                        stpb,      //p[i], now uses a common STPB0 translated
                        colormap); //      to the right colors

            V_DrawMappedPatch(DM_MATRIXX-stpb->worldwidth/2,
                        y,
                        FB,
                        stpb,      //p[i]
                        colormap);

            if (i == me)
            {
             bstar->Draw(x-stpb->worldwidth/2, DM_MATRIXY - WI_SPACINGY, FB);

             star->Draw(DM_MATRIXX-stpb->worldwidth/2, y, FB);
            }
        }
        else
        {
            // V_DrawPatch(x-bp[i]->width/2,
            //   DM_MATRIXY - WI_SPACINGY, FB, bp[i]);
            // V_DrawPatch(DM_MATRIXX-bp[i]->width/2,
            //   y, FB, bp[i]);
        }
        x += DM_SPACINGX;
        y += WI_SPACINGY;
    }

    // draw stats
    y = DM_MATRIXY+10;
    w = num[0]->worldwidth;

    for (i=0 ; i<MAXPLAYERS ; i++)
    {
        x = DM_MATRIXX + DM_SPACINGX;

        if (playeringame[i])
        {
            for (j=0 ; j<MAXPLAYERS ; j++)
            {
                if (playeringame[j])
                    Num.Draw(x+w, y, dm_frags[i][j], 2);

                x += DM_SPACINGX;
            }
            Num.Draw(DM_TOTALSX+w, y, dm_totals[i], 2);
        }
        y += WI_SPACINGY;
    }
}
*/

void Intermission::InitCoopStats()
{
    int i, n = game.Players.size();

    count_stage = 1;
    count = TICRATE;
    cnt_time = cnt_par = -1;

    // resize the counters
    cnt.resize(n);
    plrs.resize(n);

    dofrags = false;
    map<int, PlayerInfo *>::iterator u;
    for (i = 0, u = game.Players.begin(); u != game.Players.end(); i++, u++)
    {
        cnt[i].kills = cnt[i].items = cnt[i].secrets = cnt[i].frags = 0;
        plrs[i] = u->second;
        dofrags = dofrags || (plrs[i]->score != 0);
    }
}

void Intermission::UpdateCoopStats()
{
    int temp;
    int i, n = plrs.size();

    if (acceleratestage && count_stage < 12)
    {
        acceleratestage = false;

        for (i = 0; i < n; i++)
        {
            cnt[i].kills = (plrs[i]->kills * 100) / total.kills;
            cnt[i].items = (plrs[i]->items * 100) / total.items;
            cnt[i].secrets = (plrs[i]->secrets * 100) / total.secrets;

            if (dofrags)
                cnt[i].frags = plrs[i]->score;
        }
        cnt_time = time;
        cnt_par = partime;

        S_StartLocalAmbSound(sfx_barexp);
        count_stage = 12;
        return;
    }

    bool finished = true;

    if (count_stage == 2)
    {
        // count kills
        if (!(bcount & 3))
            S_StartLocalAmbSound(s_count);

        for (i = 0; i < n; i++)
        {
            cnt[i].kills += 2;
            temp = (plrs[i]->kills * 100) / total.kills;

            if (cnt[i].kills >= temp)
                cnt[i].kills = temp;
            else
                finished = false;
        }
    }
    else if (count_stage == 4)
    {
        // count items
        if (!(bcount & 3))
            S_StartLocalAmbSound(s_count);

        for (i = 0; i < n; i++)
        {
            cnt[i].items += 2;
            temp = (plrs[i]->items * 100) / total.items;

            if (cnt[i].items >= temp)
                cnt[i].items = temp;
            else
                finished = false;
        }
    }
    else if (count_stage == 6)
    {
        // count secrets
        if (!(bcount & 3))
            S_StartLocalAmbSound(s_count);

        for (i = 0; i < n; i++)
        {
            cnt[i].secrets += 2;
            temp = (plrs[i]->secrets * 100) / total.secrets;

            if (cnt[i].secrets >= temp)
                cnt[i].secrets = temp;
            else
                finished = false;
        }
    }
    else if (count_stage == 8)
    {
        // count frags
        if (!(bcount & 3))
            S_StartLocalAmbSound(s_count);

        for (i = 0; i < n; i++)
        {
            // if (!playeringame[i]) continue;
            int fsum;

            cnt[i].frags += 1;

            if (cnt[i].frags >= (fsum = plrs[i]->score))
                cnt[i].frags = fsum;
            else
                finished = false;
        }
    }
    else if (count_stage == 10)
    {
        // count time and partime
        if (!(bcount & 3))
            S_StartLocalAmbSound(s_count);

        cnt_time += 3;

        if (cnt_time >= time)
            cnt_time = time;
        else
            finished = false;

        cnt_par += 3;

        if (cnt_par >= partime)
            cnt_par = partime;
        else
            finished = false;
    }
    else if (count_stage >= 12)
    {
        // wait for a keypress
        if (acceleratestage)
        {
            S_StartLocalAmbSound(sfx_sgcock);

            if (!episode)
                InitWait();
            else
            {
                state = ShowNextLoc;
                acceleratestage = false;
                count = SHOWNEXTLOCDELAY * TICRATE;
            }
        }
        return;
    }

    if (count_stage & 1)
    {
        // pause for a while between counts
        if (--count <= 0)
        {
            count_stage++;
            count = TICRATE;
        }
        return;
    }

    if (finished)
    {
        switch (count_stage)
        {
            case 6:
                S_StartLocalAmbSound(sfx_barexp);
                count_stage += 2 * !dofrags;
                break;

            case 8:
                S_StartLocalAmbSound(sfx_pldeth);
                break;

            default:
                S_StartLocalAmbSound(sfx_barexp);
        }

        count_stage++;
    }
}

void Intermission::DrawCoopStats()
{
    if (!game.multiplayer)
    {
        // single player stats are a bit different
        // line height
        float lh = (3 * (num[0]->worldheight)) / 2;

        if (WI_font())
        {
            const char *label[3] = {"Kills", "Items", "Secret"};
            int count[3] = {cnt[0].kills, cnt[0].items, cnt[0].secrets};
            for (int k = 0; k < 3; k++)
            {
                WI_text(SP_STATSX, SP_STATSY + k * lh, label[k]);
                if (count[k] >= 0)
                {
                    const char *str = va("%d%%", count[k]);
                    WI_text(BASEVIDWIDTH - SP_STATSX - WI_textWidth(str), SP_STATSY + k * lh, str);
                }
            }
        }
        else if (big_font)
        {
            // use FontB if any
            big_font->DrawString(SP_STATSX, SP_STATSY, "Kills", FB);
            big_font->DrawString(SP_STATSX, SP_STATSY + lh, "Items", FB);
            big_font->DrawString(SP_STATSX, SP_STATSY + 2 * lh, "Secrets", FB);
        }
        else
        {
            kills->Draw(SP_STATSX, SP_STATSY, FB);
            items->Draw(SP_STATSX, SP_STATSY + lh, FB);
            sp_secret->Draw(SP_STATSX, SP_STATSY + 2 * lh, FB);
        }
        if (!WI_font())
        {
            Num.DrawPercent(BASEVIDWIDTH - SP_STATSX, SP_STATSY, cnt[0].kills);
            Num.DrawPercent(BASEVIDWIDTH - SP_STATSX, SP_STATSY + lh, cnt[0].items);
            Num.DrawPercent(BASEVIDWIDTH - SP_STATSX, SP_STATSY + 2 * lh, cnt[0].secrets);
        }
    }
    else
    {
        // one compact row per player, so that eight of them fit above the time
        int n = plrs.size();
        float spacing = min(14.0f, 96.0f / max(1, n));
        float right[4] = {170, 215, 260, 305}; // right edges of the number columns
        const char *title[4] = {"Kills", "Items", "Scrt", "Frags"};
        int columns = dofrags ? 4 : 3;

        auto number = [](float x, float y, const char *str)
        { font_t::GetMenuFont()->DrawString(x - font_t::GetMenuFont()->StringWidth(str), y, str, FB); };

        for (int k = 0; k < columns; k++)
            number(right[k], 52, title[k]);

        float y = 64;
        for (int i = 0; i < n; i++, y += spacing)
        {
            // a square of the player's colour, then the name
            V_DrawFill(20, int(y), 6, 6, translationtables[plrs[i]->options.color % MAXSKINCOLORS][116]);
            font_t::GetMenuFont()->DrawString(30, y, plrs[i]->options.name.c_str(), FB);

            number(right[0], y, va("%d%%", cnt[i].kills));
            number(right[1], y, va("%d%%", cnt[i].items));
            number(right[2], y, va("%d%%", cnt[i].secrets));
            if (dofrags)
                number(right[3], y, va("%d", cnt[i].frags));
        }
    }

    // draw time and par
    if (WI_font())
    {
        WI_text(SP_TIMEX, SP_TIMEY, "Time");
        WI_text(BASEVIDWIDTH / 2 + SP_TIMEX, SP_TIMEY, "Par");
    }
    else if (big_font)
    {
        big_font->DrawString(SP_TIMEX, SP_TIMEY, "Time", FB);
        big_font->DrawString(BASEVIDWIDTH / 2 + SP_TIMEX, SP_TIMEY, "Par", FB);
    }
    else
    {
        timePatch->Draw(SP_TIMEX, SP_TIMEY, FB);
        par->Draw(BASEVIDWIDTH / 2 + SP_TIMEX, SP_TIMEY, FB);
    }

    WI_drawTime(BASEVIDWIDTH / 2 - SP_TIMEX, SP_TIMEY, cnt_time);
    WI_drawTime(BASEVIDWIDTH - SP_TIMEX, SP_TIMEY, cnt_par);
}

void Intermission::LoadData()
{
    if (game.dedicated)
        return; // nothing is drawn: a dedicated server only counts the intermission

    intermission_bg = materials.Get(interpic);
    // TODO in doom2, darken the background image with colormap[25]? Nah.

    if (rendermode == render_soft)
    {
        memset(vid.screens[0], 0, vid.width * vid.height * vid.BytesPerPixel);
        memset(vid.screens[1], 0, vid.width * vid.height * vid.BytesPerPixel);

        // background stored in backbuffer
        intermission_bg->Draw(0, 0, 1 | V_SCALE);
    }

    int i, j;
    char name[9];

    switch (game.mode)
    {
        case gm_doom1:
            // Doom 1 intermission animations
            anim_t *a;
            if (episode >= 1 && episode <= 3)
            {
                for (j = 0; j < NUMANIMS[episode - 1]; j++)
                {
                    a = &anims[episode - 1][j];
                    for (i = 0; i < a->nanims; i++)
                    {
                        // MONDO HACK! There is no special picture of the
                        // Tower of Babel for the secret level of Doom 1 ep. 2.
                        if (episode == 2 && j == 8)
                        {
                            // HACK ALERT!
                            a->p[i] = anims[1][4].p[i];
                        }
                        else
                        {
                            // animations
                            sprintf(name, "WIA%d%.2d%.2d", episode - 1, j, i);
                            a->p[i] = materials.Get(name);
                        }
                    }
                }
            }

            yah[0] = materials.Get("WIURH0");
            yah[1] = materials.Get("WIURH1");
            splat = materials.Get("WISPLAT");
            break;

        case gm_heretic:
            yah[0] = yah[1] = materials.Get("IN_YAH");
            splat = materials.Get("IN_X");
            break;

        default:
            break;
    }

    if (game.mode == gm_heretic || game.mode == gm_hexen)
    {
        // numbers 0-9
        for (i = 0; i < 10; i++)
        {
            sprintf(name, "FONTB%d", 16 + i);
            num[i] = materials.Get(name);
        }

        num[10] = materials.Get("FONTB13"); // minus sign
        percent = materials.Get("FONTB05");
        colon = materials.Get("FONTB26");

        finished_tex = entering_tex = NULL;
    }
    else
    {
        // Doom
        num[10] = materials.Get("WIMINUS");
        percent = materials.Get("WIPCNT");
        colon = materials.Get("WICOLON");

        // numbers 0-9
        for (i = 0; i < 10; i++)
        {
            sprintf(name, "WINUM%d", i);
            num[i] = materials.Get(name);
        }

        // "finished"
        finished_tex = materials.Get("WIF");

        // "entering"
        entering_tex = materials.Get("WIENTER");

        // "kills"
        kills = materials.Get("WIOSTK");

        // "scrt"
        secret = materials.Get("WIOSTS");

        // "secret"
        sp_secret = materials.Get("WISCRT2");

        // "items"
        items = materials.Get("WIOSTI");

        // "frgs"
        frags = materials.Get("WIFRGS");

        // "time"
        timePatch = materials.Get("WITIME");

        // "sucks"
        sucks = materials.Get("WISUCKS");

        // "par"
        par = materials.Get("WIPAR");

        // "killers" (vertical)
        killers = materials.Get("WIKILRS");

        // "victims" (horiz)
        victims = materials.Get("WIVCTMS");

        // "total"
        ptotal = materials.Get("WIMSTT");
    }

    // your face
    star = materials.Get("STFST01");

    // dead face
    bstar = materials.Get("STFDEAD0");

    // added:08-02-98: now uses a single STPB0 which is remapped to the
    //                 player translation table. Whatever new colors we add
    //                 since we'll have to define a translation table for
    //                 it, we'll have the right colors here automatically.
    stpb = materials.Get("STPB0");

    Num.Set(num, percent); // setup number "widget"
}

void Intermission::UnloadData()
{
    if (game.dedicated)
        return; // nothing is drawn: a dedicated server only counts the intermission

    int i, j;

    switch (game.mode)
    {
        case gm_doom1:
            // Doom 1
            if (episode >= 1 && episode <= 3)
            {
                for (j = 0; j < NUMANIMS[episode - 1]; j++)
                {
                    if (episode != 2 || j != 8)
                        for (i = 0; i < anims[episode - 1][j].nanims; i++)
                            anims[episode - 1][j].p[i]->Release();
                }
            }

            yah[1]->Release();
            // fallthru
        case gm_heretic:
            yah[0]->Release();
            splat->Release();
            break;

        default:
            break;
    }

    if (lastname_tex)
        lastname_tex->Release();
    if (nextname_tex)
        nextname_tex->Release();
    if (enterpic_tex)
        enterpic_tex->Release();
    enterpic_tex = NULL;

    // numbers
    for (i = 0; i < 11; i++)
        num[i]->Release();

    percent->Release();
    colon->Release();

    if (game.mode != gm_heretic && game.mode != gm_hexen)
    {
        finished_tex->Release();
        entering_tex->Release();
        kills->Release();
        secret->Release();
        sp_secret->Release();
        items->Release();
        frags->Release();
        timePatch->Release();
        sucks->Release();
        par->Release();

        victims->Release();
        killers->Release();
        ptotal->Release();
    }
}

// the end of a level with others, in the modern look
void Intermission::DrawMatch()
{
    match::Tally t;
    t.map = lastlevelname;
    t.next = nextlevelname;
    t.seconds = time;
    t.par = partime;
    t.kills = there.kills;
    t.items = there.items;
    t.secrets = there.secrets;
    t.left = cv_deathmatch.value ? count / TICRATE + 1 : -1;
    if (game.netgame && cv_intermissiontime.value)
    {
        const int vote = max(0, cv_intermissiontime.value * TICRATE - net_tics) / TICRATE + 1;
        t.left = t.left < 0 ? vote : min(t.left, vote);
    }
    t.going = state != StatCount;
    t.counted = t.going || cv_deathmatch.value || count_stage >= 12;
    if (!cv_deathmatch.value)
    {
        for (size_t i = 0; i < plrs.size() && i < cnt.size(); i++)
        {
            match::Tally::Counted c = {plrs[i], cnt[i].kills, cnt[i].items, cnt[i].secrets};
            t.players.push_back(c);
        }
        match::EpisodeMap &m = t.map_of;
        m.picture = intermission_bg;
        if ((game.mode == gm_doom1 || game.mode == gm_heretic) && episode >= 1 && episode <= 3 && last % 10 < NUMMAPS)
        {
            m.spots = reinterpret_cast<const int(*)[2]>((game.mode == gm_heretic ? HereticMapSpots : DoomMapSpots)[episode - 1]);
            m.scene = D_IsChexQuest(); // the warrior, not a map
            m.next_too = show_yah && next % 10 < NUMMAPS;
            m.been = splat;
            m.here = yah[0];
            if (game.mode == gm_doom1)
                for (int i = 0; i < NUMANIMS[episode - 1]; i++)
                {
                    const anim_t &a = anims[episode - 1][i];
                    if (a.ctr >= 0)
                        m.moving.push_back({a.p[a.ctr], float(a.loc.x), float(a.loc.y)});
                }
        }
    }
    match::DrawTally(t);
}

// draws intermission screen
void Intermission::Drawer()
{
    SlamBackground();

    // draw animated background (doom1 only)
    if (game.mode == gm_doom1)
        DrawAnimatedBack(episode);

    switch (state)
    {
        case StatCount:
            if (match::Active())
            {
                DrawMatch();
                break;
            }
            // draw "<level> finished"
            WI_drawLF(lastlevelname);

            if (cv_deathmatch.value)
                DrawDMStats();
            else
                DrawCoopStats();
            break;

        case ShowNextLoc:
        case Wait:
            if (match::Active() && !cv_deathmatch.value)
            {
                DrawMatch();
                return;
            }
            if (count <= 0) // all removed no draw !!!
                return;

            if (enterpic_tex)
                enterpic_tex->DrawFullscreen(); // 1x: the enterpic of the next map is the background

            if (episode >= 1 && episode <= 3 && show_yah)
                DrawYAH();

            // draws which level you are entering..
            WI_drawEL(nextlevelname);
            break;

        default:
            break;
    }

    if (state == StatCount && !match::Active())
    {
        const int left = cv_intermissiontime.value * TICRATE - net_tics;
        game.DrawSkipVotes(cv_intermissiontime.value ? (left + TICRATE - 1) / TICRATE : -1);
    }
    else if (state == ShowNextLoc)
        game.DrawSkipVotes(count / TICRATE);
}

// Updates stuff each tick
void Intermission::Ticker()
{
    // counter for general background animation
    bcount++;

    // netgames: everybody's vote, or the timer (see SkipVote)
    if (game.netgame && (state == StatCount || state == ShowNextLoc))
    {
        if (game.SkipVote())
        {
            CONS_Debug(dbg::CAT_GAME, "everyone wants to skip\n");
            InitWait();
        }
        else if (state == StatCount && cv_intermissiontime.value &&
                 ++net_tics >= cv_intermissiontime.value * TICRATE)
        {
            CONS_Debug(dbg::CAT_GAME, "intermission time is up\n");
            if (episode)
            {
                state = ShowNextLoc; // still say where we are going
                acceleratestage = false;
                count = SHOWNEXTLOCDELAY * TICRATE;
            }
            else
                InitWait();
        }
    }

    if (game.mode == gm_doom1)
        UpdateAnimatedBack();

    switch (state)
    {
        case StatCount:
            if (cv_deathmatch.value)
                UpdateDMStats();
            else
                UpdateCoopStats();
            break;

        case ShowNextLoc:
            if (!--count || acceleratestage)
                InitWait();
            else
                pointeron = (count & 31) < 20;
            break;

        case Wait:
            // TODO here we wait until the server sends a startlevel command
            // intermission is not ended before that
            if (!--count)
                End();
            break;

        default:
            break;
    }
}

// store data from the last completed map
void Intermission::Start(
    const MapInfo *f, const MapInfo *n, int maptic, int kills, int items, int secrets)
{
    if (!n)
        I_Error("Intermission: Nextmap does not exist!\n");

    if (state != Inactive)
        return; // already running

    time = maptic / 35;

    there = {kills, items, secrets, 0};
    total.kills = kills ? kills : 1;
    total.items = items ? items : 1;
    total.secrets = secrets ? secrets : 1;

    last = f->mapnumber - 1; // number of level just completed, zero-based
    partime = f->partime;
    lastlevelname = f->nicename.c_str();

    next = n->mapnumber - 1; // number of next level
    nextlevelname = n->nicename.c_str();

    // current and next clusters: show yah only if clusters belong to same episode
    episode = game.FindCluster(f->cluster)->episode;
    show_yah = (game.FindCluster(n->cluster)->episode == episode);

    interpic = f->interpic.c_str();
    intermusic = f->intermusic.c_str();

    acceleratestage = false;
    count = bcount = 0;
    state = StatCount;
    game.ResetSkipVotes();
    net_tics = 0;

    s_count = sfx_menu_choose;

    LoadData();
    lastname_tex = f->namepic.empty() ? NULL : materials.Get(f->namepic.c_str());
    nextname_tex = n->namepic.empty() ? NULL : materials.Get(n->namepic.c_str());

    // UMAPINFO: author, enterpic (1x wi_stuff.c WI_Draw_LF, WI_Draw_EL, WI_Draw_ShowNextLoc)
    const umi_map_t *umi_last = UMI_ForMap(f->lumpname);
    const umi_map_t *umi_next = UMI_ForMap(n->lumpname);
    last_author = (umi_last && umi_last->author.set) ? f->author.c_str() : NULL;
    next_author = (umi_next && umi_next->author.set) ? n->author.c_str() : NULL;
    enterpic_tex = (umi_next && umi_next->enterpic.set && !umi_next->enterpic.s.empty())
                       ? materials.Get(umi_next->enterpic.s.c_str())
                       : NULL;

    if (cv_deathmatch.value)
        InitDMStats();
    else
    {
        InitCoopStats();
        match::LevelDone(f, n, time, kills, secrets);
    }

    if (game.mode == gm_doom1)
        InitAnimatedBack(episode);

    S.StartMusic(intermusic, true);

    // UMAPINFO nointermission: single player skips the statistics (1x WI_Start)
    if (umi_last && (umi_last->flags & UMA_nointermission) && !cv_deathmatch.value &&
        !game.multiplayer)
    {
        if (episode)
        {
            state = ShowNextLoc;
            acceleratestage = false;
            count = SHOWNEXTLOCDELAY * TICRATE;
        }
        else
            InitWait();
    }
}

void Intermission::End()
{
    UnloadData();

    if (cv_deathmatch.value)
    {
        for (int i = 0; i < 4; i++)
            delete[] dm_score[i];
    }
    else
    {
        cnt.clear();
        plrs.clear();
    }

    state = Inactive;

    game.EndIntermission();
}

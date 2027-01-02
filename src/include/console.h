// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: console.h 500 2007-11-09 00:37:13Z smite-meister $
//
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
/// \brief Console interface

#ifndef console_h
#define console_h 1

#include <deque>
#include <string>
#include <vector>

#include "doomtype.h"
#include "keys.h"

// Console color palette (matching legacy_one C version)
// Standard 16-color VGA palette indices
#define COLOR_BLACK 0
#define COLOR_BLUE 1
#define COLOR_GREEN 2
#define COLOR_CYAN 3
#define COLOR_RED 4
#define COLOR_MAGENTA 5
#define COLOR_BROWN 6
#define COLOR_WHITE 7
#define COLOR_GRAY 8
#define COLOR_LIGHTBLUE 9
#define COLOR_LIGHTGREEN 10
#define COLOR_LIGHTCYAN 11
#define COLOR_LIGHTRED 12
#define COLOR_LIGHTMAGENTA 13
#define COLOR_YELLOW 14
#define COLOR_BRIGHTTHWHITE 15

using namespace std;

/// \brief Console
///
/// Console serves as an user interface to the command buffer.
/// It gathers input, keeps track of command history and of course
/// draws the messages on screen.
/// There is only one global instance in use, called "con".

class Console
{
  public:
    bool refresh; ///< explicitly refresh screen after each CONS_Printf (game is not yet in display
                  ///< loop)
    bool recalc;  ///< set true when screen size has changed. on next tick, console will conform

    char *bindtable[NUMINPUTS]; ///< console key bindings

  protected:
    bool graphic; ///< console can be drawn
    bool active;  ///< console is active (accepting input)

    int con_tick; ///< console ticker for anim of blinking prompt cursor

    // console input
#define CON_MAXINPUT 256
#define CON_HISTORY 32
    deque<string> input_history; ///< input history (current line is always input_history.front())
    int input_browse;            ///< input history line number being browsed/edited

    // console output
#define CON_MAXLINECHARS 120                          // nobody wants to read lines longer than this
#define CON_LINES 1024                                // 1024-line scrollback buffer (classic Quake standard)
    char con_buffer[CON_LINES][CON_MAXLINECHARS + 1]; ///< wrapping output buffer (ASCII or UTF-8)
    char *con_line;                                   ///< pointer to current output line

    int con_cx;       ///< cursor position in current line (column number)
    int con_cy;       ///< cursor line number in con_buffer, wraps around using modulo
    int con_scrollup; ///< how many rows of text to scroll up (pgup/pgdn)

    // hud lines, used when console is closed
#define CON_HUDLINES 5
    struct hudline_t
    {
        std::string text;
        int time; ///< remaining time of display
    };
    std::vector<hudline_t> hudlines; ///< what CONS_Message said lately, the oldest first
    bool con_message;                ///< what is being printed is for the players
    bool con_line_message;           ///< and so is some of the current line

    // graphics
    class Material *con_backpic;         ///< console background picture, loaded static
    Material *con_lborder, *con_rborder; ///< console borders in translucent mode

    int con_destheight; ///< destination height in pixels
    int con_height;     ///< current console height in pixels

    float con_width;      ///< printing area width in pixels
    float con_lineheight; ///< height of a line in pixels

  protected:
    /// called after vidmode has changed
    void RecalcSize();

    void DrawConsole();
    void DrawHudlines();

    void Print(const char *msg);
    void Linefeed();

  public:
    Console();
    ~Console();

    /// client init
    void Init();

    /// whether the key opens the console, or closes it
    bool TogglesOn(int key) const;

    /// change console state (on/off)
    void Toggle(bool forceoff = false);

    /// clear the output buffer
    void Clear();

    /// clears HUD messages
    void ClearHUD();

    /// event responder
    bool Responder(struct event_t *ev);

    /// animation, message timers
    void Ticker();

    /// draws the console
    void Drawer();

    /// returns true if the console panel is currently visible (sliding in or fully open)
    bool IsOpen() const { return con_height > 0; }

    /// returns true if what is typed goes to the console
    bool Typing() const { return active; }

    /// wrapper
    friend void CONS_PrintText(const char *txt, bool onscreen, bool message);
};

/// writes a line to stdout and the log, when \p onscreen also to the console, and when \p message
/// also to the top of the screen
void CONS_PrintText(const char *txt, bool onscreen, bool message = false);
void CONS_Error(char *msg); // print out error msg, wait for keypress

extern Console con;

extern int con_keymap;

// character input
extern char *shiftxform;               // SHIFT-keycode to ASCII mapping
char KeyTranslation(unsigned char ch); // keycode to ASCII mapping

// top clip value for view render: do not draw part of view hidden by console
extern int con_clipviewtop;
extern int con_clearlines; // lines of top of screen to refresh
extern bool con_hudupdate; // hud messages have changed, need refresh

// globally used colormaps
extern byte *whitemap;
extern byte *greenmap;
extern byte *graymap;

#endif

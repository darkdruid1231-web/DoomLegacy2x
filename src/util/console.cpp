// GNU General Public License for more details.

//
//-----------------------------------------------------------------------------

/// \file
/// \brief Console for Doom LEGACY

#include <stdarg.h>

#include "safe/cstr.h"

#include "d_event.h"
#include "doomdef.h"
#include "cvars.h"

#include "command.h"
#include "console.h"

#include "g_game.h"
#include "g_input.h"
#include "hud.h"

#include "r_data.h"
#include "screen.h"
#include "sounds.h"

#include "i_handover.h"
#include "i_system.h"
#include "i_video.h"
#include "v_video.h"
#include "hardware/oglrenderer.hpp"
#include "w_wad.h"
#include "z_zone.h"

#include <algorithm>

/// returns the number of bytes in the UTF-8 char beginning at p
static int utf8_numbytes(const char *p)
{
    // const byte *p = reinterpret_cast<const byte*>(q);

    if (!(p[0] & 0x80))
        return 1; // ASCII

    int n;
    for (n = 1; (p[n] & 0xc0) == 0x80; n++)
        ;

    return n; // multibyte encoding
}


/// Converts a single UCS-4 wide char into an UTF-8 string, returns the string length.
static int ucs4_to_utf8(int c, string &out)
{
    if (c < 0x80) // max 7 bits
    {
        out.push_back(c);
        return 1;
    }
    else if (c < 0x800) // max 11 bits
    {
        out.push_back(0xc0 | (c >> 6));
        out.push_back(0x80 | (c & 0x3f));
        return 2;
    }
    else if (c < 0x10000) // max 16 bits
    {
        out.push_back(0xe0 | (c >> 12));
        out.push_back(0x80 | ((c >> 6) & 0x3f));
        out.push_back(0x80 | (c & 0x3f));
        return 3;
    }
    else if (c < 0x200000) // max 21 bits
    {
        out.push_back(0xf0 | (c >> 18));
        out.push_back(0x80 | ((c >> 12) & 0x3f));
        out.push_back(0x80 | ((c >> 6) & 0x3f));
        out.push_back(0x80 | (c & 0x3f));
        return 4;
    }

    return 0; // fail
}

#define CON_PROMPT ">"
#define CON_margin 4 // pixels

Console con;

// communication with HUD
int con_clearlines; // top screen lines to refresh with background image when 3D view is reduced
bool con_hudupdate; // when messages scroll, we need a backgrnd refresh

int con_clipviewtop; // SW renderer:
                     // clip value for planes & sprites, so that the
                     // part of the view covered by the console is not
                     // drawn when not needed, this must be -1 when
                     // console is off

//======================================================================
//   Global colormaps
//======================================================================

// Prepare a colormap for GREEN ONLY translucency over background

byte *whitemap;
byte *greenmap;
byte *graymap;

static void CON_SetupColormaps()
{
    //  setup the green translucent background colormap
    //  setup the white and gray text colormap

    greenmap = static_cast<byte *>(Z_Malloc(256, PU_STATIC, NULL));
    whitemap = static_cast<byte *>(Z_Malloc(256, PU_STATIC, NULL));
    graymap = static_cast<byte *>(Z_Malloc(256, PU_STATIC, NULL));

    RGB_t *pal = static_cast<RGB_t *>(fc.CacheLumpName("PLAYPAL", PU_DAVE));

    switch (game.mode)
    {
        case gm_hexen:
            for (int k = 0; k < 256; k++)
            {
                float c = (pal[k].r + pal[k].g + pal[k].b) / (3 * 255.0);

                greenmap[k] = 11 * 16 + 10 + byte(c * 15); // remaps to greens(209-224)
                graymap[k] = byte(c * 31);                 // remaps to grays(0-31)
                whitemap[k] = 204 + byte(c * 6);           // remaps to golds(204-210)
            }
            break;

        case gm_heretic:
            for (int k = 0; k < 256; k++)
            {
                float c = (pal[k].r + pal[k].g + pal[k].b) / (3 * 255.0);

                greenmap[k] = 209 + byte(c * 15); // remaps to greens(209-224)
                graymap[k] = byte(c * 35);        // remaps to grays(0-35)
                // greens, as the main menu's letters are (1x has reds 145-168 here)
                whitemap[k] = 217 + byte(c * 7); // remaps to greens(217-224)
            }
            break;

        default:
            for (int k = 0; k < 256; k++)
            {
                int j = pal[k].r + pal[k].g + pal[k].b;
                greenmap[k] = 127 - (j >> 6);
                graymap[k] = k; // remap each color to itself...
                whitemap[k] = k;
            }

            for (int k = 168; k < 192; k++)
            {
                whitemap[k] = k - 88; // remaps reds(168-192) to whites(80-104)
                graymap[k] = k - 80;  // remaps reds(168-192) to gray(88-...)
            }
            whitemap[45] = 190 - 88; // the color[45]=color[190] !
            graymap[45] = 190 - 80;
            whitemap[47] = 191 - 88; // the color[47]=color[191] !
            graymap[47] = 191 - 80;
            break;
    }

    Z_Free(pal);
}

//======================================================================
//                   CONSOLE VARS AND COMMANDS
//======================================================================

CV_PossibleValue_t CV_Positive[] = {{1, "MIN"}, {999999999, "MAX"}, {0, NULL}};

// how many seconds the hud messages last on the screen when console is closed
consvar_t cons_msgtimeout = {"con_hudtime", "5", CV_SAVE, CV_Unsigned};

// console slide speed in pixels per frame
consvar_t cons_speed = {"con_speed", "8", CV_SAVE, CV_Positive};

// percentage of screen height to use for console
consvar_t cons_height = {"con_height", "50", CV_SAVE, CV_Positive};

static const CV_PossibleValue_t backpic_cons_t[] = {{0, "translucent"}, {1, "picture"}, {0, NULL}};
// whether to use console background picture, or translucent mode
consvar_t cons_backpic = {"con_backpic", "1", CV_SAVE, backpic_cons_t};

// console width in pixels (0 = full screen width)
static consvar_t cons_conwidth = {"con_width", "0", CV_SAVE, CV_Unsigned};

// console background opacity 0-100 (only in translucent mode)
static const CV_PossibleValue_t CV_Alpha[] = {{0, "MIN"}, {100, "MAX"}, {0, NULL}};
static consvar_t cons_alpha = {"con_alpha", "80", CV_SAVE, CV_Alpha};

// console log file path (empty = disabled)
consvar_t cons_logfile = {"con_logfile", "", CV_SAVE, NULL};

// whether the console key opens the console.  A Steam Deck has no keyboard: there it is Steam that
// sends the key, for a button or from its own keyboard, and hardly ever on purpose.
enum
{
    KEY_AUTOMATIC,
    KEY_ON,
    KEY_OFF
};
static const CV_PossibleValue_t conkey_cons_t[] = {
    {KEY_AUTOMATIC, "Automatic"}, {KEY_ON, "On"}, {KEY_OFF, "Off"}, {0, NULL}};
consvar_t cons_key = {"con_key", "Automatic", CV_SAVE, conkey_cons_t};

//  Clear console text buffer
void Command_Clear_f()
{
    con.Clear();
    con.ClearHUD();
}

void Command_Bind_f()
{
    int na = COM.Argc();
    int key;

    if (na != 2 && na != 3)
    {
        CONS_Printf("bind <keyname> [<command>]\n");
        CONS_Printf("\2bind table :\n");
        na = 0;
        for (key = 0; key < NUMINPUTS; key++)
            if (con.bindtable[key])
            {
                CONS_Printf("%s : \"%s\"\n", G_KeynumToString(key), con.bindtable[key]);
                na = 1;
            }
        if (!na)
            CONS_Printf("Empty\n");
        return;
    }

    key = G_KeyStringtoNum(COM.Argv(1));
    if (!key)
    {
        CONS_Printf("Invalid key name\n");
        return;
    }

    if (con.bindtable[key] != NULL)
    {
        Z_Free(con.bindtable[key]);
        con.bindtable[key] = NULL;
    }

    if (na == 3)
        con.bindtable[key] = Z_StrDup(COM.Argv(2));
}

//======================================================================
//   Console class implementation
//======================================================================

Console::Console()
{
    refresh = true;
    recalc = true;

    active = true; // start with console active, but unseen
    graphic = false;
    con_tick = 0;

    input_browse = 0;
    input_history.push_front(""); // this way history is never empty

    con_cx = con_cy = 0;
    con_line = NULL;
    con_scrollup = 0;
    con_message = con_line_message = false;

    // initialize output buffer
    for (int i = 0; i < CON_LINES; i++)
        con_buffer[i][0] = '\0';

    con_height = con_destheight = 0;
    con_width = 0; // first time resize
    con_lineheight = 0;

    for (int i = 0; i < NUMINPUTS; i++)
        bindtable[i] = NULL;
}

Console::~Console()
{
}

// Pointer to the TTF console font (if available)
static font_t *console_font = NULL;

/// Client init (not executed on dedicated server!): Setup the console text buffer
void Console::Init()
{
    if (devparm)
        CONS_Printf("Starting up the console.\n");

    // set console full screen for game startup
    con_destheight = con_height = vid.height;

    CON_SetupColormaps();

    con_clipviewtop = -1; // -1 do not clip SW 3D view

    // load console background pic & borders
    con_backpic = materials.Get("CONSBACK");
    con_lborder = materials.Get("CBLEFT");
    con_rborder = materials.Get("CBRIGHT");

    // Try to get the TTF console font, fall back to hud_font if not available
    console_font = font_t::GetConsoleFont();
    if (!console_font)
        console_font = hud_font;

    con_lineheight = console_font->Height();

    CONS_Printf("Console font: %s\n", console_font == hud_font ? "raster" : "TrueType");

    cons_msgtimeout.Reg();
    cons_speed.Reg();
    cons_height.Reg();
    cons_backpic.Reg();
    cons_conwidth.Reg();
    cons_alpha.Reg();
    cons_logfile.Reg();
    cons_key.Reg();

    graphic = true;

    // make sure it is ready for the loading screen
    RecalcSize();
}

//
//  Called after a screen size change to set the rows and line size of the
//  console text buffer and rewrap it.
//
void Console::RecalcSize()
{
    recalc = false;

    // con_width is in virtual units (same as font StringWidth return values).
    // In full-screen 2D mode (no HUD pillarboxing) the virtual width equals BASEVIDWIDTH:
    // each virtual unit spans vid.fdupx screen pixels, and BASEVIDWIDTH * fdupx == vid.width.
    float full_virt_width = (float)BASEVIDWIDTH; // = vid.width / vid.fdupx
    float cw = (cons_conwidth.value > 0 && (float)cons_conwidth.value < full_virt_width)
                   ? (float)cons_conwidth.value
                   : full_virt_width;
    if (cw < 40.0f) // minimal reasonable width in virtual units
        cw = 40.0f;

    // Always recalculate to ensure proper width at any resolution
    //if (cw == con_width)
    //    return; // didn't change

    if (con_width == 0)
    {
        // first time
        con_width = cw;
        Clear();
        return;
    }

    con_width = cw;

    int old_cy = con_cy;
    char tmp_buffer[CON_LINES][CON_MAXLINECHARS + 1];
    safe::copy(tmp_buffer, con_buffer, sizeof(con_buffer));

    // initialize output buffer
    Clear();

    // re-arrange console text buffer to keep text
    for (int i = old_cy + 1; i < old_cy + CON_LINES; i++)
        Print(tmp_buffer[i % CON_LINES]);
}

// Does this key open the console, or close it?
bool Console::TogglesOn(int key) const
{
    if (key != commoncontrols[gk_console][0] && key != commoncontrols[gk_console][1])
        return false;
    // KEY_BACKSPACE is there for keyboards that lack the backtick key. In the open console it
    // erases a letter.
    if (active && key == KEY_BACKSPACE)
        return false;
    if (active || game.dedicated)
        return true;
    if (key >= KEY_JOY0BUT0)
        return false; // it is for typing, so it takes a keyboard
    return cons_key.value == KEY_ON || (cons_key.value == KEY_AUTOMATIC && !I_OnSteamDeck());
}

// Toggle console on and off
void Console::Toggle(bool forceoff)
{
    if (game.dedicated)
    {
        // The game code closes the console when it starts a level (forceoff); a dedicated
        // server has nothing to close.  Only the console key is an error.
        if (forceoff)
            return;
        I_Error("Some idiot tried to close the console\n");
        return; // dedicated server cannot close console!
    }

    // console key was pushed
    if (active || forceoff)
    {
        // toggle console off
        ClearHUD();
        con_destheight = 0;
        active = false;

        if (forceoff)
        {
            // close it NOW!
            con_height = 0;
            con_clipviewtop = -1; // remove console clipping of view
        }

        // unpause single-player game (mirrors Menu::Close behavior)
        if (!game.netgame)
            game.paused = false;
    }
    else
    {
        // toggle console on
        // In split-screen, the console is a full-app overlay so it must span
        // all player viewports (the full screen height).
        if (cv_splitscreen.value > 0)
            con_destheight = vid.height;
        else
        {
            con_destheight = (cons_height.value * vid.height) / 100;
            if (con_destheight < 20)
                con_destheight = 20;
            else if (con_destheight > vid.height - hud.stbarheight)
                con_destheight = vid.height - hud.stbarheight;
        }

        // Round down to a whole number of text row heights (legacy_one style)
        float lh = con_lineheight * vid.fdupy;
        if (lh > 0)
            con_destheight = int(con_destheight / lh) * int(lh);
        active = true;

        // pause single-player game while console is open (mirrors Menu::Open behavior)
        if (!game.netgame && game.state != GameInfo::GS_DEMOPLAYBACK)
            game.paused = true;
    }
}

void Console::Clear()
{
    con_cx = 0;
    con_cy = 0;
    con_scrollup = 0;

    // initialize output buffer
    for (int i = 0; i < CON_LINES; i++)
        con_buffer[i][0] = '\0';

    con_line = con_buffer[con_cy];
}

//  Clear time of console heads up messages
void Console::ClearHUD()
{
    hudlines.clear();
    con_line_message = false;
}

//  Console ticker : handles console move in/out, cursor blinking
void Console::Ticker()
{
    extern int viewwindowy;

    // cursor blinking
    con_tick++;
    con_tick &= 7;

    // console movement
    if (con_destheight != con_height)
    {
        // up/down move to dest
        if (con_height < con_destheight)
        {
            con_height += cons_speed.value;
            if (con_height > con_destheight)
                con_height = con_destheight;
        }
        else if (con_height > con_destheight)
        {
            con_height -= cons_speed.value;
            if (con_height < con_destheight)
                con_height = con_destheight;
        }
    }

    // clip the view, so that the part under the console is not drawn
    con_clipviewtop = -1;
    if (cons_backpic.value) // clip only when using an opaque background
    {
        if (con_height > 0)
            con_clipviewtop = con_height - viewwindowy - 1 - 10;
        // NOTE: BIG HACK::SUBTRACT 10, SO THAT WATER DON'T COPY LINES OF THE CONSOLE
        //       WINDOW!!! (draw some more lines behind the bottom of the console)
        if (con_clipviewtop < 0)
            con_clipviewtop = -1; // maybe not necessary, provided it's <0
    }

    // make overlay messages disappear after a while
    for (hudline_t &h : hudlines)
        h.time--;
    while (!hudlines.empty() && hudlines.front().time <= 0)
        hudlines.erase(hudlines.begin());
}

//  Handles console key input
bool Console::Responder(event_t *ev)
{
    if (hud.chat_on)
        return false;

    // let go keyup events, don't eat them
    if (ev->type != ev_keydown)
        return false;

    int key = ev->data1;

    // check for console toggle key
    if (TogglesOn(key))
    {
        Toggle();
        return true;
    }

    //  check other keys only if console prompt is active
    if (!active)
    {
        if (key < NUMINPUTS && bindtable[key])
        {
            COM.AppendText(bindtable[key]);
            COM.AppendText("\n");
            return true;
        }
        return false;
    }

    // eat shift if console is active
    if (key == KEY_RSHIFT || key == KEY_LSHIFT)
        return true;

    // escape key toggles off console
    if (key == KEY_ESCAPE)
    {
        Toggle();
        return true;
    }

    // sequential completions a la 4dos
    static char completion[80];
    static int comskips, varskips;

    // command completion forward (tab) and backward (shift-tab)
    if (key == KEY_TAB)
    {
        // TOTALLY UTTERLY UGLY NIGHT CODING BY FAB!!! :-)
        //
        // sequential command completion forward and backward
        string &input_line = input_history[input_browse];

        int n = input_line.length();

        // remember typing for several completions (�-la-4dos)
        if (n > 0 && input_line[n - 1] != ' ')
        {
            if (n < 80)
                safe::copy(completion, sizeof(completion), input_line.c_str(), size_t(n) + 1, size_t(n) + 1);
            else
                completion[0] = 0;

            comskips = varskips = 0;
        }
        else
        {
            if (shiftdown)
            {
                if (comskips < 0)
                {
                    if (--varskips < 0)
                        comskips = -(comskips + 2);
                }
                else if (comskips > 0)
                    comskips--;
            }
            else
            {
                if (comskips < 0)
                    varskips++;
                else
                    comskips++;
            }
        }

        const char *cmd;
        if (comskips >= 0)
        {
            cmd = COM.CompleteCommand(completion, comskips);
            if (!cmd)
                // dirty:make sure if comskips is zero, to have a neg value
                comskips = -(comskips + 1);
        }
        if (comskips < 0)
            cmd = consvar_t::CompleteVar(completion, varskips);

        if (cmd)
        {
            input_line = cmd;
            input_line.push_back(' ');
        }
        else
        {
            if (comskips > 0)
                comskips--;
            else if (varskips > 0)
                varskips--;
        }

        return true;
    }

    // mouse wheel scrolls console output (posted as ev_keydown by SDL)
    {
        // visible lines count: con_height and con_lineheight must be in same units.
        // con_height is screen pixels; con_lineheight is virtual units → scale by fdupy.
        float lh = (vid.fdupy > 0) ? con_lineheight * vid.fdupy : con_lineheight;
        int maxscroll = CON_LINES - int(con_height / lh) + 1;

        if (key == KEY_MOUSEWHEELUP)
        {
            if (con_scrollup < maxscroll)
                con_scrollup += 3;
            return true;
        }
        if (key == KEY_MOUSEWHEELDOWN)
        {
            if (con_scrollup >= 3)
                con_scrollup -= 3;
            else
                con_scrollup = 0;
            return true;
        }

        // move up (backward) in console textbuffer
        if (key == KEY_PGUP)
        {
            if (con_scrollup < maxscroll)
                con_scrollup += 5;
            return true;
        }
        else if (key == KEY_PGDN)
        {
            if (con_scrollup >= 5)
                con_scrollup -= 5;
            else
                con_scrollup = 0;
            return true;
        }

        // oldest text in buffer
        if (key == KEY_HOME)
        {
            con_scrollup = maxscroll;
            return true;
        }
        if (key == KEY_END)
        {
            // most recent text in buffer
            con_scrollup = 0;
            return true;
        }
    }

    // enter current input line to command buffer
    if (key == KEY_ENTER)
    {
        string &input_line = input_history[input_browse];

        if (input_line.length() < 1)
            return true;

        // push the command
        COM.AppendText(input_line.c_str());
        COM.AppendText("\n");

        // print the command
        CONS_Printf(CON_PROMPT "%s\n", input_line.c_str());

        // update history
        if (input_browse != 0)
            input_history.front() = input_line; // copy only if necessary

        input_history.push_front(""); // add an empty line
        if (input_history.size() > CON_HISTORY)
            input_history.pop_back();

        input_browse = 0; // start editing the newly added empty line
        return true;
    }

    // erase last char from input line
    if (key == KEY_BACKSPACE)
    {
        string &input_line = input_history[input_browse];

        string::iterator start = input_line.begin();
        string::iterator t = input_line.end();
        while (t != start)
        {
            // go back until we get a byte beginning with either 0 or 11
            t--;
            if (!(*t & 0x80) || (*t & 0xc0) == 0xc0)
                break;
        }

        input_line.erase(t, input_line.end());
        return true;
    }

    // move back in input history
    if (key == KEY_UPARROW)
    {
        // copy one of the previous inputlines to the current
        int n = input_history.size();
        input_browse = (input_browse + 1) % n;
        return true;
    }

    // move forward in input history
    if (key == KEY_DOWNARROW)
    {
        if (input_browse > 0)
            input_browse--;

        return true;
    }

    // interpret it as input char
    int c = ev->data2;

    if (key >= KEY_KEYPAD0 && key <= KEY_PLUSPAD)
    {
        // allow people to use keypad in console (good for typing IP addresses) - Calum
        const char keypad_translation[] = {
            '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', '.', '/', '*', '-', '+'};
        c = keypad_translation[key - KEY_KEYPAD0];
    }

    // enter a char into the command prompt
    if (c < 32) // ignore control characters
        return false;

    con_scrollup = 0; // typing snaps view back to most recent output

    // add key to cmd line here
    string &input_line = input_history[input_browse];

    if (input_line.length() < CON_MAXINPUT)
        ucs4_to_utf8(c, input_line);

    return true;
}

//  Insert a new line in the console text buffer
void Console::Linefeed()
{
    con_line[con_cx] = '\0'; // end the line

    // heads up messages
    if (con_line_message && strspn(con_line, " \t\n\2") < strlen(con_line))
    {
        if (hudlines.size() >= CON_HUDLINES)
            hudlines.erase(hudlines.begin());
        hudlines.push_back({con_line, cons_msgtimeout.value * TICRATE});
    }
    con_line_message = false;

    // move to next line in buffer, clear it
    con_cy = (con_cy + 1) % CON_LINES;
    con_cx = 0;

    con_line = con_buffer[con_cy];
    con_line[0] = '\0';

    // make sure the view borders are refreshed if hud messages scroll
    con_hudupdate = true; // see HU_Erase()
}

//  Outputs text into the console text buffer
void Console::Print(const char *msg)
{
    float width = 0.0; // current line width

    while (*msg)
    {
        byte c = *msg;
        if (con_message && c != '\a')
            con_line_message = true;
        if (c <= ' ') // control chars or space
        {
            if (c == ' ')
            {
                con_line[con_cx++] = ' ';
                width += console_font->StringWidth(" ", 1);
            }
            else if (c == '\2') // set white color
            {
                con_line[con_cx++] = '\2';
            }
            else if (c == '\a') // sound
            {
                S_StartLocalAmbSound(sfx_message);
            }
            else if (c == '\r') // carriage return
            {
                con_cy--;
                Linefeed();
                width = 0;
            }
            else if (c == '\n')
            {
                con_line[con_cx++] = '\n';
                Linefeed();
                width = 0;
            }
            else if (c == '\t')
            {
                // tabs for nice layout in console
                con_line[con_cx++] = '\t';
                width = (floor(width / TABWIDTH) + 1) * TABWIDTH;
            }

            if (con_cx >= CON_MAXLINECHARS || width >= con_width)
            {
                Linefeed();
                width = 0;
            }

            msg++;
            continue;
        }

        // printable character(s)

        int k; // count word length and width, keep them below max values for a single line
        float w;
        for (k = 0, w = 0.0; (c > ' ') && (k < CON_MAXLINECHARS) && (w < con_width);)
        {
            w += console_font->StringWidth(&msg[k], 1);
            k += utf8_numbytes(&msg[k]); // pick full utf-8 chars
            c = msg[k];
        }

        if (k == 0) // con_width <= 0 (no video, headless): always take one character, or this never ends
        {
            w = console_font->StringWidth(msg, 1);
            k = utf8_numbytes(msg);
        }

        // word wrap
        if (con_cx + k >= CON_MAXLINECHARS || width + w > con_width)
        {
            Linefeed();
            width = 0;
        }

        // a word at a time
        for (; k > 0; k--)
            con_line[con_cx++] = *msg++;

        width += w;
    }

    con_line[con_cx] = '\0'; // line ends here (at least for now)
}

//======================================================================
//                          CONSOLE DRAW
//======================================================================

// draw what was said to the players to the top of the screen
void Console::DrawHudlines()
{
    // y is in screen pixels; scale virtual font height by fdupy
    float lh = console_font->Height() * vid.fdupy;
    float y = hud.chat_on ? lh : 0; // leave place for chat input in the first row of text

    V_SetupConsoleDraw(); // the lines are wrapped to the whole width of the screen

    // FIXME in split screen use the viewport of the player it is for
    for (const hudline_t &h : hudlines)
    {
        console_font->DrawString(0, y, h.text.c_str(), V_SSIZE);
        y += lh;
    }

    V_RestoreHUDDraw();

    // top screen lines that might need clearing when view is reduced
    con_clearlines = int(y) + 1; // this is handled by HU_Erase ();
}

// draw the console background, text, and prompt if enough place
void Console::DrawConsole()
{
    // FIXME: refresh borders only when console bg is translucent
    con_clearlines = con_height; // clear console draw from view borders
    con_hudupdate = true;        // always refresh while console is on

    // Switch to full-screen 2D mode so the console spans the entire viewport
    // width without the HUD 4:3 pillarboxing correction.
    V_SetupConsoleDraw();

    // draw console background
    // In OGL mode: always use CONSBACK picture (legacy_one OGL always used CONSBACK,
    // regardless of cons_backpic). In SW mode: respect cons_backpic (picture vs translucent).
    // OGL Material::Draw requires Setup2DMode() (consolemode=true); during startup refresh
    // rendermode is still render_soft, so the SW path safely handles that case.

    float x = 0; // text x indent (may be adjusted by border in translucent mode)
    float y = 0; // reused as text loop variable below

    if (con_backpic)
    {
        // full_h is the height the console is when fully open.  con_destheight is set to
        // 0 immediately when the close key is pressed (before animation), so we cache the
        // last non-zero value and use it during the closing slide.
        static float con_full_h = 0;
        if (con_destheight > 0)
            con_full_h = con_destheight;
        float full_h = (con_full_h > 0) ? con_full_h : con_height;

        // Picture mode: draw CONSBACK bottom-anchored to the console edge.  The image is
        // always full_h tall; its bottom tracks con_height so it slides in/out as a unit.
        // When partially open, the top of the image is above the screen and clips naturally.
        con_backpic->DrawStretchedBottom(0, con_height, vid.width, full_h);
    }
    else
    {
        // Translucent mode: full width translucent fill
        V_DrawFadeConsBack(0, 0, vid.width, con_height);
        x = 0; // text starts at left edge
    }

    // All text coordinates are in screen pixels.
    // con_lineheight is in virtual units → scale by fdupy to get screen pixels.
    float lh = con_lineheight * vid.fdupy;

    // Minimum console height to show any text: 2 lines (history + prompt)
    float minheight = 2 * lh;

    if (con_height < minheight)
    {
        V_RestoreHUDDraw(); // must restore before every return path
        return;
    }

    int i = con_cy - con_scrollup;

    // skip the last empty line due to the cursor being at the start of a new line
    if (!con_scrollup && !con_cx)
        i--;

    // draw text lines from just above the prompt line, going up toward the top
    for (y = con_height - 2 * lh; y >= 0; y -= lh, i--)
    {
        if (i < 0)
            i += CON_LINES; // wrap

        console_font->DrawString(x, y, con_buffer[i % CON_LINES], V_SSIZE);
    }

    // draw prompt if enough space (not while game startup)
    if (con_height == con_destheight && !refresh)
    {
        string &input_line = input_history[input_browse];
        int n = input_line.length();
        const char *p = input_line.c_str();

        // TODO scrolling based on text width, not num of chars
        // input line scrolls left if it gets too long
        if (n >= CON_MAXLINECHARS)
            p += n - CON_MAXLINECHARS + 1;

        y = con_height - lh; // prompt sits at the bottom line of the console
        x += console_font->DrawString(x, y, CON_PROMPT, V_SSIZE);
        x += console_font->DrawString(x, y, p, V_SSIZE);

        // draw the blinking cursor
        if (con_tick < 4)
            console_font->DrawCharacter(x, y, '_', V_SSIZE);
    }

    // Restore standard pillarboxed 2D mode for subsequent HUD/menu drawing.
    V_RestoreHUDDraw();
}

//  Console refresh drawer, called each frame
void Console::Drawer()
{
    if (!graphic)
        return;

    if (recalc)
        RecalcSize();

    // Fab: bighack: patch 'I' letter leftoffset so it centers
    // hud.font['I'-HU_FONTSTART]->leftoffset = -2;

    if (con_height > 0)
    {
        DrawConsole();
        hud.RefreshStatusbar(); // since the console may be drawn over the statusbar
    }
    else if (game.state == GameInfo::GS_LEVEL)
        DrawHudlines();

    // hud.font['I'-HU_FONTSTART]->leftoffset = 0;
}

//======================================================================
//   Wrappers
//======================================================================

//
//  Console print! Wahooo! Lots o fun!
//
/// Common part of CONS_Printf, CONS_Message and CONS_Debug.  \p onscreen false keeps the text out of the console
/// buffer (and so off the screen): it only goes to stdout and the log file.
void CONS_PrintText(const char *txt, bool onscreen, bool message)
{
    I_OutputMsg("%s", txt); // send copies of console messages to stdout for debugging

    // write to log file if configured
    if (cons_logfile.str[0])
    {
        FILE *f = fopen(cons_logfile.str, "a");
        if (f)
        {
            fputs(txt, f);
            fclose(f);
        }
    }

    if (!onscreen || !con.graphic)
        return;

    con.con_message = message;
    con.Print(txt); // write message in con text buffer
    con.con_message = false;

    // make sure new text is visible
    con.con_scrollup = 0;

    // if not in display loop, force screen update
    if (con.refresh)
    {
        // here we display the console background and console text
        // (no hardware accelerated support for these versions)
        if (I_HandoverLoading())
            return; // nobody wants to read this between two games
        con.Drawer();
        I_FinishUpdate(); // page flip or blit buffer
    }
}

void CONS_Printf(const char *fmt, ...)
{
#define BUF_SIZE 1024
    va_list ap;
    char txt[BUF_SIZE];

    va_start(ap, fmt);
    vsnprintf(txt, BUF_SIZE, fmt, ap);
    va_end(ap);

    CONS_PrintText(txt, true);
}

void CONS_Message(const char *fmt, ...)
{
    va_list ap;
    char txt[BUF_SIZE];

    va_start(ap, fmt);
    vsnprintf(txt, BUF_SIZE, fmt, ap);
    va_end(ap);

    CONS_PrintText(txt, true, true);
}

void CONS_Debug(dbg::Cat cat, const char *fmt, ...)
{
    va_list ap;
    char body[BUF_SIZE];
    char txt[BUF_SIZE + 16];

    va_start(ap, fmt);
    vsnprintf(body, BUF_SIZE, fmt, ap);
    va_end(ap);

    // the category tells where a line comes from, once it is on the screen
    safe::snprintf(txt, "[%s] %s", dbg::Name(cat), body);
    CONS_PrintText(txt, dbg::Enabled(cat), true); // who turns a category on wants to see it
}

/// debug [list]: which debug categories may show on the screen
void Command_Debug_f()
{
    if (COM.Argc() < 2)
    {
        CONS_Printf("debug <list>: show debug messages on the screen, per category.\n"
                    "  list: names separated by commas, 'all', 'none', or -name to switch one off.\n"
                    "  Now on: %s\nCategories:\n",
                    dbg::Status().c_str());
        for (int i = 0; i < dbg::NUM_CATS; i++)
            CONS_Printf("  %-8s %s %s\n", dbg::Name(dbg::Cat(i)), dbg::Enabled(dbg::Cat(i)) ? "[on] " : "[off]",
                        dbg::Describe(dbg::Cat(i)));
        return;
    }

    // everything after the command name is the list, so that "debug acs map" works as well
    std::string list;
    for (int i = 1; i < COM.Argc(); i++)
        list += std::string(COM.Argv(i)) + ",";
    std::string err;
    if (!dbg::Parse(list.c_str(), &err))
    {
        CONS_Printf("\2%s\n", err.c_str());
        return;
    }
    CONS_Printf("Debug messages on the screen: %s\n", dbg::Status().c_str());
}

//  Print an error message, and wait for ENTER key to continue.
//  To make sure the user has seen the message
void CONS_Error(const char *msg)
{
    CONS_Printf("\2%s", msg); // write error msg in different colour
    CONS_Printf("Press ENTER to continue\n");

    // dirty quick hack, but for the good cause
    while (I_GetKey() != KEY_ENTER)
        ;
}

// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: i_system.cpp 1109 2014-05-17 17:38:05Z smite-meister $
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
/// \brief SDL system interface. Everything that does not fit into the other i_ files.

#include "headless.h"
#include "frame_dump.h"
#include "s_sound.h"
#include <fcntl.h>
#include <signal.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <string>

#ifdef LINUX
#ifndef FREEBSD
#include <sys/stat.h>
#include <sys/vfs.h>
#else
#include <sys/mount.h>
#include <sys/param.h>
#endif
#endif

#ifdef __APPLE_CC__
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <sys/types.h>
#endif

#ifdef LMOUSE2
#include <termios.h>
#endif

#include <SDL3/SDL.h>

#ifdef _WIN32
#include <windows.h>
#endif

// SDL has no unicode field in a key event. Translate keycode + modifiers to a
// Unicode code point for printable ASCII characters (US QWERTY layout).
// Covers all console input needs without requiring SDL_EVENT_TEXT_INPUT events.
static int KeyUnicode(SDL_Keycode sym, SDL_Keymod mod)
{

    // SDL printable ASCII keycodes match their ASCII values (32-126)
    if (sym < 32 || sym > 126)
        return 0;

    bool shift = (mod & SDL_KMOD_SHIFT) != 0;
    bool caps  = (mod & SDL_KMOD_CAPS)  != 0;

    if (sym >= 'a' && sym <= 'z')
        return (shift ^ caps) ? sym - 32 : sym;

    if (!shift)
        return sym; // digits and unshifted punctuation pass through as-is

    // shifted digits and punctuation (US QWERTY)
    switch (sym)
    {
    case '1': return '!';  case '2': return '@';  case '3': return '#';
    case '4': return '$';  case '5': return '%';  case '6': return '^';
    case '7': return '&';  case '8': return '*';  case '9': return '(';
    case '0': return ')';  case '-': return '_';  case '=': return '+';
    case '[': return '{';  case ']': return '}';  case '\\': return '|';
    case ';': return ':';  case '\'': return '"'; case ',': return '<';
    case '.': return '>';  case '/': return '?';  case '`': return '~';
    default:  return sym;
    }
}

// defined in i_video.cpp
extern SDL_Window* GetSDLWindow();

#include "command.h"
#include "chat.h"
#include "modern.h"
#include "cvars.h"
#include "doomdef.h"

#include "d_event.h"
#include "d_ticcmd.h"
#include "m_misc.h"

#include "i_handover.h"
#include "i_touch.h"
#ifdef __ANDROID__
#include "i_android.h"
#endif
#include "i_pad.h"
#include "i_sound.h"
#include "i_system.h"
#include "m_argv.h"
#include "i_video.h"

#include "g_game.h"
#include "g_player.h"
#include "keys.h"
#include "m_menu.h"
#include "mouseinput.h"
#include "screen.h"

void ShowEndTxt();
vector<SDL_Joystick *> joysticks;

#ifdef LMOUSE2
static int fdmouse2 = -1;
static bool mouse2_started = false;

CV_PossibleValue_t mouse2port_cons_t[] = {{0, "/dev/gpmdata"},
                                          {1, "/dev/ttyS0"},
                                          {2, "/dev/ttyS1"},
                                          {3, "/dev/ttyS2"},
                                          {4, "/dev/ttyS3"},
                                          {0, NULL}};
consvar_t cv_mouse2port = {"mouse2port", "/dev/gpmdata", CV_SAVE, mouse2port_cons_t};
consvar_t cv_mouse2opt = {"mouse2opt", "0", CV_SAVE, NULL};
#else
CV_PossibleValue_t mouse2port_cons_t[] = {
    {1, "COM1"}, {2, "COM2"}, {3, "COM3"}, {4, "COM4"}, {0, NULL}};
consvar_t cv_mouse2port = {"mouse2port", "COM2", CV_SAVE, mouse2port_cons_t};
#endif

/// set while a game waits because another window is in front
static bool paused_for_focus = false;

static char qwerty_shiftmap[128] = {
    0,    1,   2,   3,   4,   5,   6,   7,   8,   9,   10,  11,  12,  13,  14,  15,
    16,   17,  18,  19,  20,  21,  22,  23,  24,  25,  26,  27,  28,  29,  30,  31,
    ' ',  '!', '"', '#', '$', '%', '&',
    '"', // shift-'
    '(',  ')', '*', '+',
    '<', // shift-,
    '_', // shift--
    '>', // shift-.
    '?', // shift-/
    ')', // shift-0
    '!', // shift-1
    '@', // shift-2
    '#', // shift-3
    '$', // shift-4
    '%', // shift-5
    '^', // shift-6
    '&', // shift-7
    '*', // shift-8
    '(', // shift-9
    ':',
    ':', // shift-;
    '<',
    '+', // shift-=
    '>',  '?', '@', 'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M',
    'N',  'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z',
    '[', // shift-[
    '!', // shift-backslash - OH MY GOD DOES WATCOM SUCK - Not Watcom but C :D
    ']', // shift-]
    '"',  '_',
    '\'', // shift-`
    'A',  'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O', 'P',
    'Q',  'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z', '{', '|', '}', '~', 127};

//
//  Translates the SDL key into Doom key.
//
static int xlatekey(SDL_Keycode sym)
{
    // leave ASCII codes unchanged
    if (sym >= ' ' && sym <= '~')
        return sym;

    // Handle SDL2 key codes that changed from SDL1
    // SDL2 uses different values for special keys
    switch (sym)
    {
        // Arrow keys (SDL2 values: 26-29)
        case SDLK_UP:    return KEY_UPARROW;
        case SDLK_DOWN:  return KEY_DOWNARROW;
        case SDLK_RIGHT: return KEY_RIGHTARROW;
        case SDLK_LEFT:  return KEY_LEFTARROW;

        // Navigation keys
        case SDLK_INSERT:   return KEY_INS;
        case SDLK_HOME:     return KEY_HOME;
        case SDLK_END:      return KEY_END;
        case SDLK_PAGEUP:   return KEY_PGUP;
        case SDLK_PAGEDOWN: return KEY_PGDN;

        // Function keys (SDL2: 258-269)
        case SDLK_F1:  return KEY_F1;
        case SDLK_F2:  return KEY_F2;
        case SDLK_F3:  return KEY_F3;
        case SDLK_F4:  return KEY_F4;
        case SDLK_F5:  return KEY_F5;
        case SDLK_F6:  return KEY_F6;
        case SDLK_F7:  return KEY_F7;
        case SDLK_F8:  return KEY_F8;
        case SDLK_F9:  return KEY_F9;
        case SDLK_F10: return KEY_F10;
        case SDLK_F11: return KEY_F11;
        case SDLK_F12: return KEY_F12;

        // Keypad keys (SDL2: 256-271)
        case SDLK_KP_0:       return KEY_KEYPAD0;
        case SDLK_KP_1:       return KEY_KEYPAD1;
        case SDLK_KP_2:       return KEY_KEYPAD2;
        case SDLK_KP_3:       return KEY_KEYPAD3;
        case SDLK_KP_4:       return KEY_KEYPAD4;
        case SDLK_KP_5:       return KEY_KEYPAD5;
        case SDLK_KP_6:       return KEY_KEYPAD6;
        case SDLK_KP_7:       return KEY_KEYPAD7;
        case SDLK_KP_8:       return KEY_KEYPAD8;
        case SDLK_KP_9:       return KEY_KEYPAD9;
        case SDLK_KP_PERIOD:  return KEY_KPADPERIOD;
        case SDLK_KP_DIVIDE:  return KEY_KPADSLASH;
        case SDLK_KP_MULTIPLY: return KEY_KPADMULT;
        case SDLK_KP_MINUS:   return KEY_MINUSPAD;
        case SDLK_KP_PLUS:    return KEY_PLUSPAD;
        case SDLK_KP_ENTER:   return KEY_KPADENTER;
        case SDLK_KP_EQUALS: return KEY_KPADEQUALS;

        // Other special keys
        case SDLK_BACKSPACE: return KEY_BACKSPACE;
        case SDLK_TAB:       return KEY_TAB;
        case SDLK_RETURN:
        case SDLK_RETURN2:   return KEY_ENTER;
        case SDLK_ESCAPE:    return KEY_ESCAPE;
        case SDLK_PAUSE:     return KEY_PAUSE;
        case SDLK_DELETE:    return KEY_DELETE;
        case SDLK_LSHIFT:
        case SDLK_RSHIFT:    return KEY_RSHIFT;
        case SDLK_LCTRL:
        case SDLK_RCTRL:     return KEY_RCTRL;
        case SDLK_LALT:
        case SDLK_RALT:      return KEY_RALT;
        case SDLK_LGUI:      return KEY_LWIN;
        case SDLK_RGUI:      return KEY_RWIN;
        case SDLK_CAPSLOCK:  return KEY_CAPSLOCK;
        case SDLK_SCROLLLOCK: return KEY_SCROLLLOCK;
        case SDLK_NUMLOCKCLEAR: return KEY_NUMLOCK;
        case SDLK_PRINTSCREEN: return KEY_PRINT;
        case SDLK_AC_BACK:   return KEY_ESCAPE; // the back gesture or button of Android

        default: break;
    }

    // Also handle older SDL key codes that may still work
    // (range check as fallback for unmodified SDL1 codes)
    if (sym >= SDLK_BACKSPACE && sym <= SDLK_MENU)
        return sym;

    return KEY_NULL;
}

// SDL numbers joysticks from 1 as they are connected, the key codes count from the
// first one in the list.
static int JoystickIndex(SDL_JoystickID id)
{
    for (size_t i = 0; i < joysticks.size(); i++)
        if (joysticks[i] && SDL_GetJoystickID(joysticks[i]) == id)
            return static_cast<int>(i);
    return static_cast<int>(id) - 1; // plugged in later
}

//! Translates a SDL joystick button to a doom key_input_e number.
static int TranslateJoybutton(int which, Uint8 button)
{
    if (which >= MAXJOYSTICKS)
        which = MAXJOYSTICKS - 1;

    if (button >= JOYBUTTONS)
        button = JOYBUTTONS - 1;

    return KEY_JOY0BUT0 + JOYBUTTONS * which + button;
}

static bool real_keyboard = false; ///< letters were typed since a controller or finger was used
static bool typing = false;        ///< Steam's keyboard was asked for

void I_NoKeyboard()
{
    real_keyboard = false;
}

/// Steam is there to show its keyboard.  Asking when it is not would start it.
static bool SteamRuns()
{
#ifdef __linux__
    const char *home = getenv("HOME");
    FILE *f = home ? fopen((std::string(home) + "/.steam/steam.pid").c_str(), "r") : NULL;
    if (!f)
        return false;
    int pid = 0;
    const bool read = fscanf(f, "%d", &pid) == 1;
    fclose(f);
    return read && pid > 0 && kill(pid, 0) == 0;
#else
    return false;
#endif
}

void I_StartTyping(float x, float y, float w, float h)
{
#ifdef __ANDROID__
    if (!typing && !SDL_HasKeyboard())
        typing = SDL_StartTextInput(GetSDLWindow()); // the letters come as keys too
    return;
#endif
    if (typing || real_keyboard || !I_OnSteamDeck() || !SteamRuns())
        return;
    // Steam keeps the keyboard off the text, so say where in the window that is
    int ww = 0, wh = 0;
    SDL_GetWindowSize(GetSDLWindow(), &ww, &wh);
    float left = 0, top = 0, right = 1, bottom = 1;
    I_WindowToMenu(left, top);
    I_WindowToMenu(right, bottom);
    const float sx = ww / (right - left), sy = wh / (bottom - top);
    // mode 0: one line, Enter closes the keyboard
    typing = SDL_OpenURL(va("steam://open/keyboard?XPosition=%d&YPosition=%d&Width=%d&Height=%d&Mode=0",
                            int((x - left) * sx), int((y - top) * sy), int(w * sx), int(h * sy)));
}

void I_StopTyping()
{
#ifdef __ANDROID__
    if (typing)
        SDL_StopTextInput(GetSDLWindow());
    typing = false;
    return;
#endif
    if (typing)
        SDL_OpenURL("steam://close/keyboard");
    typing = false;
}

/// The mouse in the menu, where its pointer shows.
static void MousePointer(Menu::pointer_t what, float x, float y)
{
    int w = 0, h = 0;
    SDL_GetWindowSize(GetSDLWindow(), &w, &h);
    if (w <= 0 || h <= 0)
        return;
    modern::UsedPad(false);
    Menu::Pointer(what, x / w, y / h);
}

/// The first finger on the screen works the menu, and opens it over the title and demos.
static void Finger(const SDL_TouchFingerEvent &f)
{
    static SDL_FingerID first = 0;
    static bool in_menu = false;

    I_NoKeyboard();
    if (f.type == SDL_EVENT_FINGER_DOWN && !first)
    {
        first = f.fingerID;
        in_menu = Menu::active || Menu::TakesPointer();
    }
    else if (f.fingerID != first)
        return;

    const float x = f.x, y = f.y;
    const bool up = f.type == SDL_EVENT_FINGER_UP, gone = f.type == SDL_EVENT_FINGER_CANCELED;
    if (up || gone)
        first = 0;

    if (in_menu)
        Menu::Pointer(f.type == SDL_EVENT_FINGER_DOWN ? Menu::POINTER_DOWN
                      : up                            ? Menu::POINTER_UP
                      : gone                          ? Menu::POINTER_GONE
                                                      : Menu::POINTER_DRAG, x, y);
    else if (up && !Menu::active)
    {
        event_t ev = {ev_keydown, 0, 0, 0};
        if (demoplayback || game.state == GameInfo::GS_INTRO || game.state == GameInfo::GS_NULL)
            ev.data1 = KEY_ESCAPE;
        else if (game.state == GameInfo::GS_INTERMISSION || game.state == GameInfo::GS_FINALE)
            ev.data1 = KEY_SPACE;
        else
        {
            if (chat::Open())
                chat::Press(chat::CLOSE);
            return; // nothing else to touch in the game itself
        }
        D_PostEvent(&ev);
        ev.type = ev_keyup;
        D_PostEvent(&ev);
    }
}

void I_GetEvent()
{
    SDL_Event inputEvent;
    event_t event = {};

#ifdef LMOUSE2
    I_GetMouse2Event();
#endif

    // SDL_PumpEvents(); //SDL_PollEvent calls this automatically
    while (SDL_PollEvent(&inputEvent))
    {
        if (I_PadEvent(inputEvent))
            continue;

        switch (inputEvent.type)
        {
            case SDL_EVENT_KEY_DOWN:
            {
                event.type = ev_keydown;
                event.data3 = 0;
                SDL_Keycode sym = inputEvent.key.key;
                event.data1 = xlatekey(sym); // key symbol

                int mod = inputEvent.key.mod; // modifier key states
                // TODO actually this belongs in D_PostEvent, but not until we have another
                // interface...
                shiftdown = mod & SDL_KMOD_SHIFT;
                altdown = mod & SDL_KMOD_ALT;

                // Corresponding ASCII char, if applicable (for console etc.), otherwise zero.
                event.data2 = KeyUnicode(inputEvent.key.key, inputEvent.key.mod);
                if (sym >= 'a' && sym <= 'z' && !typing)
                {
                    real_keyboard = true;
                    I_TouchPutAway();
                }

                D_PostEvent(&event);
            }
            break;

            case SDL_EVENT_KEY_UP:
                event.type = ev_keyup;
                event.data1 = xlatekey(inputEvent.key.key);

                shiftdown =
                    inputEvent.key.mod & SDL_KMOD_SHIFT;     // SHIFT may just have been released
                altdown = inputEvent.key.mod & SDL_KMOD_ALT; // same for ALT
                D_PostEvent(&event);
                break;

            case SDL_EVENT_FINGER_DOWN:
            case SDL_EVENT_FINGER_MOTION:
            case SDL_EVENT_FINGER_UP:
            case SDL_EVENT_FINGER_CANCELED:
            {
                modern::UsedTouch();
                if (!I_TouchFinger(inputEvent.type == SDL_EVENT_FINGER_DOWN     ? touch::COMES_DOWN
                                   : inputEvent.type == SDL_EVENT_FINGER_MOTION ? touch::MOVES
                                                                       : touch::LEAVES,
                                   inputEvent.tfinger.fingerID, inputEvent.tfinger.x, inputEvent.tfinger.y))
                    Finger(inputEvent.tfinger);
            }
                break;

            case SDL_EVENT_MOUSE_MOTION:
                if (Menu::TakesPointer())
                    MousePointer(Menu::POINTER_MOVE, inputEvent.motion.x, inputEvent.motion.y);
                else if (cv_usemouse[0].value)
                {
                    // how far it moved, not where the pointer is: that stops at the window's edge
                    static MouseSteps across, down;
                    const int dx = across.Take(inputEvent.motion.xrel);
                    const int dy = down.Take(inputEvent.motion.yrel);
                    if (!dx && !dy)
                        break;

                    event.type = ev_mouse;
                    event.data1 = 0;
                    event.data2 = dx * 4;
                    event.data3 = -dy * 4;
                    D_PostEvent(&event);
                }
                break;

            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
            {
                const bool down = inputEvent.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                if (inputEvent.button.button == SDL_BUTTON_LEFT && Menu::TakesPointer())
                {
                    MousePointer(down ? Menu::POINTER_DOWN : Menu::POINTER_UP, inputEvent.button.x, inputEvent.button.y);
                    if (down)
                        break; // let go, it may have been pressed in the game
                }
                const int offset = MouseButtonOffset(inputEvent.button.button);
                if (cv_usemouse[0].value && offset >= 0)
                {
                    if (inputEvent.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
                        event.type = ev_keydown;
                    else
                        event.type = ev_keyup;
                    event.data1 = KEY_MOUSE1 + offset;
                    event.data3 = 0;
                    D_PostEvent(&event);
                }
                break;
            }

            case SDL_EVENT_MOUSE_WHEEL:
                if (cv_usemouse[0].value)
                {
                    // a notch is a key pressed and let go
                    static MouseSteps wheel;
                    const int steps = wheel.Take(inputEvent.wheel.y);
                    if (!steps)
                        break;
                    event.data3 = 0;
                    event.data1 = steps > 0 ? KEY_MOUSEWHEELUP : KEY_MOUSEWHEELDOWN;
                    event.type = ev_keydown;
                    D_PostEvent(&event);
                    event.type = ev_keyup;
                    D_PostEvent(&event);
                }
                break;

            case SDL_EVENT_WINDOW_FOCUS_LOST:
                // a game one is playing alone waits while another window is in front
                if (!game.netgame && game.state == GameInfo::GS_LEVEL && !game.paused &&
                    !demoplayback && !Menu::active)
                {
                    game.Pause(true);
                    paused_for_focus = true;
                }
                break;

            case SDL_EVENT_WINDOW_FOCUS_GAINED:
                if (paused_for_focus)
                {
                    paused_for_focus = false;
                    if (game.paused && !Menu::active)
                        game.Pause(false);
                }
                break;

            case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
                event.type = ev_keydown;
                event.data1 =
                    TranslateJoybutton(JoystickIndex(inputEvent.jbutton.which), inputEvent.jbutton.button);
                D_PostEvent(&event);
                break;

            case SDL_EVENT_JOYSTICK_BUTTON_UP:
                event.type = ev_keyup;
                event.data1 =
                    TranslateJoybutton(JoystickIndex(inputEvent.jbutton.which), inputEvent.jbutton.button);
                D_PostEvent(&event);
                break;

            case SDL_EVENT_QUIT:
                I_Quit();
                break;

            case SDL_EVENT_RENDER_DEVICE_RESET:
                // Android has taken the picture's texture away while another app was in front
                vid.setmodeneeded = vid.modenum + 1;
                break;

            default:
                break;
        }
    }
}

void GrabInput_OnChange()
{
    if (cv_grabinput.value)
        I_GrabMouse();
    else
        I_UngrabMouse();
}

consvar_t cv_grabinput = {"grabinput", "1", CV_SAVE | CV_CALL, CV_OnOff, GrabInput_OnChange};

void I_GrabMouse()
{
    if (devparm)
        return; // we don't want to hog input when debugging

    // Relative mode holds the pointer and reports the mouse's own movement.
    SDL_Window* win = GetSDLWindow();
    if (cv_grabinput.value && win)
    {
        SDL_SetWindowMouseGrab(win, true);
        SDL_SetWindowRelativeMouseMode(win, true);
    }

    SDL_HideCursor();
}

void I_UngrabMouse()
{
    SDL_Window* win = GetSDLWindow();
    if (win)
    {
        SDL_SetWindowRelativeMouseMode(win, false);
        SDL_SetWindowMouseGrab(win, false);
    }

    SDL_ShowCursor();
}

void I_StartupMouse()
{
}

void I_OutputMsg(const char *fmt, ...)
{
    va_list argptr;

    va_start(argptr, fmt);
    vfprintf(stdout, fmt, argptr);
    va_end(argptr);
    fflush(stdout); // ensure crash logs show all output up to the crash
}

int I_GetKey()
{
    // Warning: I_GetKey empties the event queue till next keypress
    event_t *ev;
    int rc = 0;

    // return the first keypress from the event queue
    for (; eventtail != eventhead; eventtail = (eventtail + 1) & (MAXEVENTS - 1))
    {
        ev = &events[eventtail];
        if (ev->type == ev_keydown)
        {
            rc = ev->data1;
            continue;
        }
    }

    return rc;
}

#ifdef LMOUSE2
void I_GetMouse2Event()
{
    static unsigned char mdata[5];
    static int i = 0, om2b = 0;
    int di, j, mlp, button;
    event_t event;
    const int mswap[8] = {0, 4, 1, 5, 2, 6, 3, 7};
    if (!mouse2_started)
        return;
    for (mlp = 0; mlp < 20; mlp++)
    {
        for (; i < 5; i++)
        {
            di = read(fdmouse2, mdata + i, 1);
            if (di == -1)
                return;
        }
        if ((mdata[0] & 0xf8) != 0x80)
        {
            for (j = 1; j < 5; j++)
            {
                if ((mdata[j] & 0xf8) == 0x80)
                {
                    for (i = 0; i < 5 - j; i++)
                    { // shift
                        mdata[i] = mdata[i + j];
                    }
                }
            }
            if (i < 5)
                continue;
        }
        else
        {
            button = mswap[~mdata[0] & 0x07];
            for (j = 0; j < MOUSEBUTTONS; j++)
            {
                if (om2b & (1 << j))
                {
                    if (!(button & (1 << j)))
                    { // keyup
                        event.type = ev_keyup;
                        event.data1 = KEY_2MOUSE1 + j;
                        D_PostEvent(&event);
                        om2b ^= 1 << j;
                    }
                }
                else
                {
                    if (button & (1 << j))
                    {
                        event.type = ev_keydown;
                        event.data1 = KEY_2MOUSE1 + j;
                        D_PostEvent(&event);
                        om2b ^= 1 << j;
                    }
                }
            }
            event.data2 = ((signed char)mdata[1]) + ((signed char)mdata[3]);
            event.data3 = ((signed char)mdata[2]) + ((signed char)mdata[4]);
            if (event.data2 && event.data3)
            {
                event.type = ev_mouse2;
                event.data1 = 0;
                D_PostEvent(&event);
            }
        }
        i = 0;
    }
}

void I_ShutdownMouse2()
{
    if (fdmouse2 != -1)
        close(fdmouse2);
    mouse2_started = false;
}
#endif // LMOUSE2

void I_StartupMouse2()
{
#ifdef LMOUSE2
    struct termios m2tio;
    int i, dtr, rts;

    I_ShutdownMouse2();
    if (cv_usemouse2.value == 0)
        return;
    if ((fdmouse2 = open(cv_mouse2port.string, O_RDONLY | O_NONBLOCK | O_NOCTTY)) == -1)
    {
        CONS_Printf("Error opening %s!\n", cv_mouse2port.string);
        return;
    }
    tcflush(fdmouse2, TCIOFLUSH);
    m2tio.c_iflag = IGNBRK;
    m2tio.c_oflag = 0;
    m2tio.c_cflag = CREAD | CLOCAL | HUPCL | CS8 | CSTOPB | B1200;
    m2tio.c_lflag = 0;
    m2tio.c_cc[VTIME] = 0;
    m2tio.c_cc[VMIN] = 1;
    tcsetattr(fdmouse2, TCSANOW, &m2tio);
    strupr(cv_mouse2opt.string);
    for (i = 0, rts = dtr = -1; i < strlen(cv_mouse2opt.string); i++)
    {
        if (cv_mouse2opt.string[i] == 'D')
        {
            if (cv_mouse2opt.string[i + 1] == '-')
            {
                dtr = 0;
            }
            else
            {
                dtr = 1;
            }
        }
        if (cv_mouse2opt.string[i] == 'R')
        {
            if (cv_mouse2opt.string[i + 1] == '-')
            {
                rts = 0;
            }
            else
            {
                rts = 1;
            }
        }
    }
    if ((dtr != -1) || (rts != -1))
    {
        if (!ioctl(fdmouse2, TIOCMGET, &i))
        {
            if (!dtr)
            {
                i &= ~TIOCM_DTR;
            }
            else
            {
                if (dtr > 0)
                    i |= TIOCM_DTR;
            }
            if (!rts)
            {
                i &= ~TIOCM_RTS;
            }
            else
            {
                if (rts > 0)
                    i |= TIOCM_RTS;
            }
            ioctl(fdmouse2, TIOCMSET, &i);
        }
    }
    mouse2_started = true;
#endif
}

ticcmd_t *I_BaseTiccmd()
{
    static ticcmd_t emptycmd;
    return &emptycmd;
}

bool I_VirtualClock()
{
    // headless and -framedump: virtual clock, one tic per call, so the loop never sleeps.  A
    // headless netgame keeps real time, as its timeouts are about the other machines.
    // The framedump loop itself does not use this value to decide how many tics to run;
    // the wipe inside a frame does, and it still completes a normal wipe.
    static const bool netgame_run =
        M_CheckParm("-connect") || M_CheckParm("-server") || M_CheckParm("-dedicated") ||
        M_CheckParm("-keys"); // a netgame can be started from the menus
    return (headless::Active() && !netgame_run) || FrameDump_FastClock();
}

/// returns time in 1/TICRATE second tics
tic_t I_GetTics()
{
    if (I_VirtualClock())
    {
        static tic_t virt = 0;
        return virt++;
    }

    static Uint32 basetime = SDL_GetTicks(); // executed only on the first call

    // milliseconds since SDL initialization
    Uint32 ms = SDL_GetTicks();

    return tic_t(ms - basetime) * TICRATE / 1000;
}

/// returns time in ms
unsigned int I_GetTime()
{
    // milliseconds since SDL initialization
    return SDL_GetTicks();
}

/// sleeps for a while, giving CPU time to other processes
void I_Sleep(unsigned int ms)
{
    if (FrameDump_FastClock())
        return;
    SDL_Delay(ms);
}

touch::Pad &I_Touch()
{
    return LocalPlayers[0].touch;
}

bool I_HasTouch()
{
#ifdef __ANDROID__
    return true;
#else
    // SDL lists the mouse and the pen here too
    int n = 0;
    bool found = false;
    SDL_TouchID *const ids = SDL_GetTouchDevices(&n);
    for (const SDL_TouchID *id = ids; n > 0; n--, id++)
        found = found || (*id != SDL_MOUSE_TOUCHID && *id != SDL_PEN_TOUCHID &&
                          SDL_GetTouchDeviceType(*id) == SDL_TOUCH_DEVICE_DIRECT);
    SDL_free(ids);
    return found;
#endif
}

/// initialize SDL
void I_SysInit()
{
    CONS_Printf("Initializing SDL...\n");

    headless::Init();
    if (headless::Active())
    {
#ifdef _WIN32
        _putenv_s("SDL_VIDEO_DRIVER", "dummy");
        _putenv_s("SDL_AUDIO_DRIVER", "dummy");
#else
        setenv("SDL_VIDEO_DRIVER", "dummy", 1);
        setenv("SDL_AUDIO_DRIVER", "dummy", 1);
#endif
    }

#ifdef __ANDROID__
    // the system may end a game that is not in front without asking
    SDL_AddEventWatch(
        [](void *, SDL_Event *e) {
            if (e->type == SDL_EVENT_WILL_ENTER_BACKGROUND && SDL_IsMainThread())
                M_SaveConfig(NULL);
            return true;
        },
        NULL);
#endif

    // a finger is not a mouse: it would turn the player and shoot
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");

    // Initialize Audio as well, otherwise DirectX can not use audio
    if (!SDL_Init(SDL_INIT_AUDIO | SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD))
    {
        // the console is not up yet, so CONS_Printf would print nothing
        fprintf(stderr, "Couldn't initialize SDL: %s\n", SDL_GetError());
        I_Quit();
    }

    // Initialize the joystick subsystem.
    I_JoystickInit();
}

/// Initialize joysticks and print information.
void I_JoystickInit()
{
    // Joystick subsystem was initialized at the same time as video,
    // because otherwise it won't work. (don't know why, though ...)

    if (M_CheckParm("-nojoy")) // 1x switch
    {
        CONS_Printf(" joysticks disabled by -nojoy.\n");
        return;
    }

    int numjoysticks = 0;
    SDL_JoystickID *ids = SDL_GetJoysticks(&numjoysticks);
    CONS_Printf(" %d joystick(s) found.\n", numjoysticks);

    // Start receiving joystick events.
    SDL_SetJoystickEventsEnabled(true);

    for (int i = 0; i < numjoysticks; i++)
    {
        SDL_Joystick *joy = SDL_OpenJoystick(ids[i]);
        joysticks.push_back(joy);
        if (devparm)
        {
            CONS_Printf(" Properties of joystick %d:\n", i);
            CONS_Printf("    %s.\n", SDL_GetJoystickName(joy));
            CONS_Printf("    %d axes.\n", SDL_GetNumJoystickAxes(joy));
            CONS_Printf("    %d buttons.\n", SDL_GetNumJoystickButtons(joy));
            CONS_Printf("    %d hats.\n", SDL_GetNumJoystickHats(joy));
            CONS_Printf("    %d trackballs.\n", SDL_GetNumJoystickBalls(joy));
        }
    }
    SDL_free(ids);
}

/// Close all joysticks.
void I_ShutdownJoystick()
{
    int i;

    CONS_Printf("Shutting down joysticks.\n");
    I_PadShutdown();
    for (i = 0; i < (int)joysticks.size(); i++)
    {
        CONS_Printf("Closing joystick %s.\n", SDL_GetJoystickName(joysticks[i]));
        SDL_CloseJoystick(joysticks[i]);
    }
    joysticks.clear();
    CONS_Printf("Joystick subsystem closed cleanly.\n");
}

#define MAX_QUIT_FUNCS 16
typedef void (*quitfuncptr)();
static quitfuncptr quit_funcs[MAX_QUIT_FUNCS] = {
    NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};

//  Adds a function to the list that need to be called by I_SystemShutdown().
void I_AddExitFunc(void (*func)())
{
    for (int c = 0; c < MAX_QUIT_FUNCS; c++)
    {
        if (!quit_funcs[c])
        {
            quit_funcs[c] = func;
            break;
        }
    }
}

//  Removes a function from the list that need to be called by
//   I_SystemShutdown().
void I_RemoveExitFunc(void (*func)())
{
    for (int c = 0; c < MAX_QUIT_FUNCS; c++)
    {
        if (quit_funcs[c] == func)
        {
            while (c < MAX_QUIT_FUNCS - 1)
            {
                quit_funcs[c] = quit_funcs[c + 1];
                c++;
            }
            quit_funcs[MAX_QUIT_FUNCS - 1] = NULL;
            break;
        }
    }
}

//  Closes down everything. This includes restoring the initial
//  palette and video mode, and removing whatever mouse, keyboard, and
//  timer routines have been installed.
//
//  NOTE : Shutdown user funcs. are effectively called in reverse order.
void I_ShutdownSystem()
{
    for (int c = MAX_QUIT_FUNCS - 1; c >= 0; c--)
        if (quit_funcs[c])
            (*quit_funcs[c])();
}

/// The numbers in a word of a script, after the colons.
static std::vector<float> Thousandths(const std::string &command)
{
    std::vector<float> v;
    for (size_t at = command.find(':'); at != std::string::npos; at = command.find(':', at + 1))
        v.push_back(strtof(command.substr(at + 1).c_str(), NULL) / 1000);
    return v;
}

/// Puts an event of a finger or of the left mouse button (then `id` is not used) in the queue.
static bool PushPointer(Uint32 type, SDL_FingerID id, float x, float y)
{
    SDL_Event e;
    SDL_zero(e);
    e.type = type;
    if (type == SDL_EVENT_MOUSE_MOTION)
    {
        e.motion.x = x;
        e.motion.y = y;
    }
    else if (type == SDL_EVENT_MOUSE_BUTTON_DOWN || type == SDL_EVENT_MOUSE_BUTTON_UP)
    {
        e.button.button = SDL_BUTTON_LEFT;
        e.button.x = x;
        e.button.y = y;
    }
    else
    {
        e.tfinger.fingerID = id;
        e.tfinger.x = x;
        e.tfinger.y = y;
    }
    return SDL_PushEvent(&e);
}

bool I_PointerScript(const std::string &command)
{
    const std::string kind = command.substr(0, command.find(':'));
    const std::vector<float> v = Thousandths(command);
    const bool down = kind == "finger", drag = kind == "drag", swipe = kind == "swipe";
    if (down || drag || kind == "lift")
        return v.size() == 3 && PushPointer(down   ? SDL_EVENT_FINGER_DOWN
                                           : drag ? SDL_EVENT_FINGER_MOTION
                                                  : SDL_EVENT_FINGER_UP,
                                           SDL_FingerID(v.at(0) * 1000 + 1.5f), v.at(1), v.at(2));
    if (v.size() != (swipe ? 4 : 2))
        return false;
    if (swipe || kind == "tap")
    {
        PushPointer(SDL_EVENT_FINGER_DOWN, 1, v.at(0), v.at(1));
        for (int i = 1; swipe && i <= 10; i++)
            PushPointer(SDL_EVENT_FINGER_MOTION, 1, v.at(0) + (v.at(2) - v.at(0)) * i / 10,
                       v.at(1) + (v.at(3) - v.at(1)) * i / 10);
        return PushPointer(SDL_EVENT_FINGER_UP, 1, swipe ? v.at(2) : v.at(0), swipe ? v.at(3) : v.at(1));
    }
    if (kind != "click")
        return false;
    int w = 0, h = 0;
    SDL_GetWindowSize(GetSDLWindow(), &w, &h);
    PushPointer(SDL_EVENT_MOUSE_MOTION, 0, v.at(0) * w, v.at(1) * h);
    PushPointer(SDL_EVENT_MOUSE_BUTTON_DOWN, 0, v.at(0) * w, v.at(1) * h);
    return PushPointer(SDL_EVENT_MOUSE_BUTTON_UP, 0, v.at(0) * w, v.at(1) * h);
}

bool I_OnSteamDeck()
{
    // Steam says so, one way or the other.  (Not SDL_getenv: its first call copies the environment,
    // and SDL would not see the drivers that -headless chooses later.)
    if (const char *env = getenv("SteamDeck"))
        return !strcmp(env, "1");
#ifdef __linux__
    char name[32] = "";
    if (FILE *f = fopen("/sys/class/dmi/id/product_name", "r"))
    {
        if (!fgets(name, sizeof(name), f))
            name[0] = 0;
        fclose(f);
    }
    name[strcspn(name, "\n")] = 0;
    return !strcmp(name, "Jupiter") || !strcmp(name, "Galileo"); // LCD and OLED
#else
    return false;
#endif
}

/// quits the game.
// A copy of the stderr the game was started with, -1 when there is none.
static int console_fd = -1;

static std::vector<std::string> start_again; ///< arguments for the program that comes after this one

void I_Restart(const std::vector<std::string> &args)
{
    start_again = args;
    I_Quit();
}

std::string I_ProgramName()
{
    std::string program;
#ifdef _WIN32
    char name[1024]{};
    const DWORD n = GetModuleFileNameA(NULL, name, sizeof(name));
    program.assign(name, n < sizeof(name) ? n : 0);
#elif defined(__APPLE__)
    char name[1024]{};
    uint32_t n = sizeof(name);
    if (!_NSGetExecutablePath(name, &n))
        program = name;
#else
    program = "/proc/self/exe";
    char name[1024]{};
    const ssize_t n = readlink(program.c_str(), name, sizeof(name)); // so that ps shows its name
    if (n > 0 && n < ssize_t(sizeof(name)))
        program.assign(name, n);
#endif
    return program;
}

/// Everything is saved and closed: start the program again.  Returns if that did not work.
static void StartAgain()
{
#ifdef __ANDROID__
    fflush(NULL);
    I_AndroidRestart(start_again);
#endif
    const std::string program = I_ProgramName();
    std::vector<const char *> argv(1, program.c_str());
    for (const std::string &a : start_again)
        argv.push_back(a.c_str());
    argv.push_back(NULL);
    fflush(NULL);
#ifdef _WIN32
    if (SDL_CreateProcess(argv.data(), false))
        _exit(0);
#else
    // the same process goes on, so Steam does not think that the game has ended
    if (console_fd >= 0)
        dup2(console_fd, fileno(stderr));
    execv(program.c_str(), const_cast<char *const *>(argv.data()));
#endif
    fprintf(stderr, "Could not start %s again.\n", program.c_str());
}

void I_Quit()
{
    static bool quitting = false; // prevent recursive I_Quit()

    if (quitting)
        return;
    quitting = true;

    // A demo still in progress has overwritten the user's cvars. Put them
    // back before the config is written, or the next launch plays with the
    // demo's settings (MBF off, distfriend 0, ...).
    game.RestoreDemoSettings();

    game.SV_Reset(true);

    M_SaveConfig(NULL);

    I_ShutdownSound();
    I_ShutdownCD();
    I_ShutdownJoystick();
    I_ShutdownGraphics();
    I_ShutdownSystem();
    printf("\r");
    if (!start_again.empty())
    {
        StartAgain();
        _exit(1);
    }
#ifdef __ANDROID__
    fflush(NULL);
    I_AndroidQuit();
#endif
#ifndef __APPLE_CC__
    // on Mac OS X it's pointless
    ShowEndTxt();
#endif
    // Everything that needs saving is saved. Running the static destructors now only trips over
    // caches that were already torn down (cacheitem_t "Too many releases", exit status 255), because
    // their destruction order across translation units is undefined. Flush and leave directly.
    fflush(NULL);
    _exit(0);
}


void I_KeepConsole()
{
    // a Windows program without a console has no valid descriptor here
    const int fd = fileno(stderr);
    if (console_fd < 0 && fd >= 0)
        console_fd = dup(fd);
}

void I_ConsoleStderr(bool on)
{
    static int log_fd = -1;
    if (console_fd < 0)
        return;
    if (on)
    {
        log_fd = dup(fileno(stderr));
        dup2(console_fd, fileno(stderr));
    }
    else if (log_fd >= 0)
    {
        dup2(log_fd, fileno(stderr));
        close(log_fd);
        log_fd = -1;
    }
}

/// Whether to put up a message box for a fatal error: someone is there to close it, and has
/// no terminal to read the message in.
static bool WantErrorBox()
{
    if (M_CheckParm("-dedicated") || M_CheckParm("-headless") || FrameDump_Active())
        return false;
    if (console_fd >= 0 && isatty(console_fd))
        return false;
    const char *driver = SDL_GetHint(SDL_HINT_VIDEO_DRIVER);
    if (driver && (!strcmp(driver, "dummy") || !strcmp(driver, "offscreen")))
        return false;
    return SDL_IsMainThread();
}

void I_Error(const char *error, ...)
{
    static bool recursive = false;

    if (recursive)
    {
        fprintf(stderr, "Error: I_Error called recursively!\n");
        return;
    }

    recursive = true;

    // Message first.
    char message[2048]{};
    va_list argptr;
    va_start(argptr, error);
    vsnprintf(message, sizeof(message), error, argptr);
    va_end(argptr);
    fprintf(stderr, "Error: %s\n", message);
    fflush(stderr);
    I_BackToGameBefore();

    // stderr is a log file by now, which nobody is told about
    if (console_fd >= 0)
    {
        const std::string line = std::string("Error: ") + message + "\n";
        if (write(console_fd, line.data(), line.size()) < 0)
            fprintf(stderr, "Could not write to the console.\n");
    }

    // Shutdown. Here might be other errors.
    // game.net->QuitNetGame();

    I_ShutdownSound();
    I_ShutdownCD();
    I_ShutdownJoystick();
    I_ShutdownGraphics();
    // shutdown everything else which was registered
    I_ShutdownSystem();

    // Last, when no fullscreen window or grabbed mouse is in its way.
    if (WantErrorBox() && !SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Doom Legacy", message, NULL))
    {
        fprintf(stderr, "Could not show the error: %s\n", SDL_GetError());
        fflush(stderr);
    }

    exit(-1);
}

char *I_GetUserName()
{
    static char username[MAXPLAYERNAME];
    char *p;

#ifdef __WIN32__
    DWORD i = MAXPLAYERNAME;

    int ret = GetUserName(username, &i);
    if (!ret)
    {
#endif
        if (!(p = getenv("USER")))
            if (!(p = getenv("user")))
                if (!(p = getenv("USERNAME")))
                    if (!(p = getenv("username")))
                        return NULL;
        strncpy(username, p, MAXPLAYERNAME);
#ifdef __WIN32__
    }
#endif

    if (strcmp(username, "") == 0)
        return NULL;
    return username;
}

int I_mkdir(const char *dirname, int unixright)
{
#ifdef __WIN32__
    return mkdir(dirname);
#else
    return mkdir(dirname, unixright);
#endif
}

/// returns the path to the default wadfile location (usually the current working directory)
const char *I_GetWadPath()
{
    static char temp[256];

    // get the current directory (possible problem on NT with "." as current dir)
    if (getcwd(temp, 255))
    {
#warning FIX it Later!

        /*
  #if defined (__MACOS__) || defined(__APPLE_CC__)
        // cwd is always "/" when app is dbl-clicked
        if (!strcmp(temp, "/"))
      return I_GetWadDir();
  #endif
         */

        return temp;
    }
    else
        return ".";
}

#ifdef LINUX
#define MEMINFO_FILE "/proc/meminfo"
#define MEMTOTAL "MemTotal:"
#define MEMFREE "MemFree:"
#endif

Uint32 I_GetFreeMem(Uint32 *total)
{
#ifdef LINUX
    char buf[1024];
    char *memTag;
    Uint32 freeKBytes;
    Uint32 totalKBytes;
    int n;
    int meminfo_fd = -1;

    meminfo_fd = open(MEMINFO_FILE, O_RDONLY);
    n = read(meminfo_fd, buf, 1023);
    close(meminfo_fd);

    if (n < 0)
    {
        // Error
        *total = 0L;
        return 0;
    }

    buf[n] = '\0';
    if (NULL == (memTag = strstr(buf, MEMTOTAL)))
    {
        // Error
        *total = 0L;
        return 0;
    }

    memTag += sizeof(MEMTOTAL);
    totalKBytes = atoi(memTag);

    if (NULL == (memTag = strstr(buf, MEMFREE)))
    {
        // Error
        *total = 0L;
        return 0;
    }

    memTag += sizeof(MEMFREE);
    freeKBytes = atoi(memTag);

    *total = totalKBytes << 10;
    return freeKBytes << 10;

#else
    *total = 16 << 20;
    return 16 << 20;
#endif
}

void I_GetDiskFreeSpace(Sint64 *freespace)
{
#if defined(LINUX) || defined(__MACOS__) || defined(__APPLE_CC__)
    struct statfs stfs;
    if (statfs(".", &stfs) == -1)
    {
        *freespace = MAXINT;
        return;
    }
    *freespace = stfs.f_bavail * stfs.f_bsize;
#endif

#ifdef __WIN32__
    typedef BOOL(WINAPI * MyFunc)(
        LPCSTR RootName, PULARGE_INTEGER pulA, PULARGE_INTEGER pulB, PULARGE_INTEGER pulFreeBytes);
    static MyFunc pfnGetDiskFreeSpaceEx = NULL;
    static bool testwin95 = false;

    INT64 usedbytes;

    if (!testwin95)
    {
        HINSTANCE h = LoadLibraryA("kernel32.dll");

        if (h)
        {
            pfnGetDiskFreeSpaceEx = (MyFunc)GetProcAddress(h, "GetDiskFreeSpaceExA");
            FreeLibrary(h);
        }
        testwin95 = true;
    }

    if (pfnGetDiskFreeSpaceEx)
    {
        if (!pfnGetDiskFreeSpaceEx(
                NULL, (PULARGE_INTEGER)freespace, (PULARGE_INTEGER)&usedbytes, NULL))
            *freespace = MAXINT;
    }
    else
    {
        DWORD SectorsPerCluster, BytesPerSector, NumberOfFreeClusters, TotalNumberOfClusters;

        GetDiskFreeSpace(NULL,
                         &SectorsPerCluster,
                         &BytesPerSector,
                         &NumberOfFreeClusters,
                         &TotalNumberOfClusters);
        *freespace = BytesPerSector * SectorsPerCluster * NumberOfFreeClusters;
    }

#endif

#if !defined(LINUX) && !defined(__WIN32__)
    // Dummy for platform independent; 1GB should be enough
    *freespace = 1024 * 1024 * 1024;
#endif
}

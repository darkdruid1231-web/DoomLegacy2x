/// \file
/// \brief Split screen players with a keyboard and mouse of their own.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "doomdef.h"
#include "cl_splitscreen.h"
#include "console.h"
#include "d_event.h"
#include "g_game.h"
#include "g_input.h"
#include "g_pawn.h"
#include "g_player.h"
#include "hud.h"
#include "i_kbm.h"
#include "i_pad.h"
#include "i_video.h"
#include "kbmcontrol.h"
#include "keys.h"
#include "m_menu.h"

SDL_Window *GetSDLWindow();

namespace
{

/// Game tics Delete is held before its player leaves (1.5 s).
const int LEAVE_TICS = 52;

struct Seat
{
    bool keys[NUMINPUTS]; ///< held on the seat's own keyboard and mouse
    float dx, dy;         ///< its own mouse, not yet in a ticcmd
    int leaving;          ///< tics Delete has been down, -1 up
};

KbmSeats seats;
Seat state[KBM_SEATS];

void Forget(int seat)
{
    memset(state[seat].keys, 0, sizeof(state[seat].keys));
    state[seat].dx = state[seat].dy = 0;
    state[seat].leaving = -1;
}

void Playing(bool playing[KBM_SEATS])
{
    for (int k = 0; k < KBM_SEATS; k++)
        playing[k] = k == 0 || LocalPlayers[k].info != NULL;
}

/// Keys and buttons go to the players: no menu, console or chat line is in the way.
bool InGame()
{
    return game.state == GameInfo::GS_LEVEL && !demoplayback && !Menu::active && !con.IsOpen() &&
           !hud.chat_on;
}

/// Keys that work the game as a whole, whoever presses them.
bool ForEveryone(int key)
{
    return key == KEY_ESCAPE || key == commoncontrols[gk_console][0] ||
           key == commoncontrols[gk_console][1] || (key >= KEY_F1 && key <= KEY_F12);
}

void Join(unsigned id)
{
    bool playing[KBM_SEATS], padded[KBM_SEATS];
    Playing(playing);
    for (int k = 0; k < KBM_SEATS; k++)
        padded[k] = I_PadHasSeat(k);
    const int seat = seats.JoinKeyboard(id, playing, padded);
    if (seat < 0)
        return;
    if (!playing[seat] && !CL_AddLocalPlayer(seat))
    {
        seats.Leave(seat);
        return;
    }
    Forget(seat);
    CONS_Printf("Keyboard is player %d.  Hold Enter and click a mouse to use that too.\n", seat + 1);
}

/// The inventory and map keys act at once, as they do for player 1.
void Pressed(int seat, int key)
{
    if (key == KEY_TAB)
    {
        G_ToggleMapOfPlayer(seat);
        return;
    }
    PlayerInfo *p = LocalPlayers[seat].info;
    if (game.inventory && p)
    {
        event_t ev = {ev_keydown, key, 0, 0};
        p->InventoryResponder(gamecontrol[0], &ev);
    }
}

} // namespace

bool I_KbmKey(unsigned id, int key, bool down, bool repeat)
{
    if (key <= 0 || key >= NUMINPUTS)
        return false;
    const int seat = seats.SeatOfKeyboard(id);
    if (seat < 0)
    {
        if (!down)
            return false;
        seats.KeyboardUsed(id);
        if (key != KEY_ENTER || repeat || !InGame())
            return false;
        Join(id);
        return seats.SeatOfKeyboard(id) >= 0;
    }

    Seat &s = state[seat];
    if (!down)
    {
        if (key == KEY_DELETE)
            s.leaving = -1;
        if (!s.keys[key])
            return false; // it went down for everyone, so it comes up for everyone
        s.keys[key] = false;
        return true;
    }

    // anyone may work the menu; a chat line or the console is typed on the first keyboard
    if (ForEveryone(key) || Menu::active || game.state != GameInfo::GS_LEVEL)
        return false;
    if (!InGame())
        return true;
    if (!repeat)
    {
        s.keys[key] = true;
        if (key == KEY_DELETE)
            s.leaving = 0;
        else
            Pressed(seat, key);
    }
    return true;
}

bool I_KbmMotion(unsigned id, float dx, float dy)
{
    const int seat = seats.SeatOfMouse(id);
    if (seat < 0)
        return false;
    if (InGame())
    {
        state[seat].dx += dx;
        state[seat].dy -= dy;
    }
    return true;
}

bool I_KbmButton(unsigned id, int button, bool down)
{
    if (button < 1 || button > MOUSEBUTTONS)
        return false;
    int seat = seats.SeatOfMouse(id);
    if (down)
        for (int k = 1; k < KBM_SEATS; k++)
            if (state[k].keys[KEY_ENTER] && k != seat && seats.GiveMouse(id, k))
            {
                CONS_Printf("Mouse is player %d.\n", k + 1);
                return true; // this click only says whose it is
            }
    if (seat < 0)
        return false;
    state[seat].keys[KEY_MOUSE1 + button - 1] = down && InGame();
    return true;
}

void I_KbmKeyboardRemoved(unsigned id)
{
    const int seat = seats.SeatOfKeyboard(id);
    if (seat >= 0)
    {
        CONS_Printf("Keyboard of player %d unplugged.\n", seat + 1);
        Forget(seat);
    }
    seats.KeyboardRemoved(id);
}

void I_KbmMouseRemoved(unsigned id)
{
    seats.MouseRemoved(id);
}

void I_KbmTicker(int tics)
{
    if (game.state == GameInfo::GS_LEVEL)
    {
        bool playing[KBM_SEATS];
        Playing(playing);
        seats.Prune(playing);
    }

    for (int k = 1; k < KBM_SEATS; k++)
    {
        Seat &s = state[k];
        if (!seats.HasKeyboard(k) || !InGame())
        {
            Forget(k);
            continue;
        }
        if (s.leaving < 0)
            continue;
        s.leaving += tics;
        if (s.leaving >= LEAVE_TICS && CL_RemoveLocalPlayer(k))
        {
            seats.Leave(k);
            Forget(k);
            CONS_Printf("Keyboard left player %d.\n", k + 1);
        }
    }

    // only a captured mouse says which mouse it is (Windows), and two need capturing anyway
    SDL_Window *win = GetSDLWindow();
    if (win)
    {
        const bool wanted = seats.Anyone() && InGame();
        static bool captured = false;
        if (wanted != captured)
        {
            SDL_SetWindowRelativeMouseMode(win, wanted);
            captured = wanted;
        }
    }
}

bool *I_KbmKeys(int seat)
{
    return seat > 0 && seat < KBM_SEATS && seats.HasKeyboard(seat) ? state[seat].keys : NULL;
}

void I_KbmMouse(int seat, int &dx, int &dy)
{
    dx = static_cast<int>(state[seat].dx * 4); // the scale the shared mouse has
    dy = static_cast<int>(state[seat].dy * 4);
    state[seat].dx = state[seat].dy = 0;
}

bool I_KbmScript(const std::string &command)
{
    const size_t first = command.find(':');
    const size_t second = command.find(':', first + 1);
    if (first == std::string::npos || second == std::string::npos)
        return false;
    const bool mouse = command.compare(0, first, "mouse") == 0;
    const unsigned id = 100 + atoi(command.c_str() + first + 1);
    std::string what = command.substr(second + 1);

    SDL_Event e;
    SDL_zero(e);
    if (mouse)
    {
        float dx, dy;
        if (sscanf(what.c_str(), "move:%f:%f", &dx, &dy) == 2)
        {
            e.type = SDL_EVENT_MOUSE_MOTION;
            e.motion.which = id;
            e.motion.xrel = dx;
            e.motion.yrel = dy;
            return SDL_PushEvent(&e);
        }
        if (what != "click")
            return false;
        e.button.which = id;
        e.button.button = SDL_BUTTON_LEFT;
        e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        SDL_PushEvent(&e);
        e.type = SDL_EVENT_MOUSE_BUTTON_UP;
        return SDL_PushEvent(&e);
    }

    const char mode = what.empty() ? 0 : what[0];
    if (mode == '+' || mode == '-')
        what.erase(0, 1);
    static const struct
    {
        const char *name;
        SDL_Keycode code;
    } keys[] = {{"enter", SDLK_RETURN}, {"up", SDLK_UP},       {"down", SDLK_DOWN},
                {"left", SDLK_LEFT},    {"right", SDLK_RIGHT}, {"fire", SDLK_RCTRL},
                {"delete", SDLK_DELETE}};
    for (const auto &k : keys)
        if (what == k.name)
        {
            e.key.which = id;
            e.key.key = k.code;
            if (mode != '-')
            {
                e.type = SDL_EVENT_KEY_DOWN;
                SDL_PushEvent(&e);
            }
            if (mode != '+')
            {
                e.type = SDL_EVENT_KEY_UP;
                SDL_PushEvent(&e);
            }
            return true;
        }
    return false;
}

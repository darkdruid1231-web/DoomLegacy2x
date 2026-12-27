/// \file
/// \brief Game controllers: hot-plugging, press to join, and each one driving its own player.

#include <map>
#include <stdio.h>
#include <stdlib.h>
#include <vector>

#include "SDL.h"

#include "doomdef.h"
#include "cl_splitscreen.h"
#include "console.h"
#include "d_event.h"
#include "doomdef.h"
#include "g_game.h"
#include "g_input.h"
#include "g_pawn.h"
#include "g_player.h"
#include "i_pad.h"
#include "keys.h"
#include "m_menu.h"

extern vector<joybinding_t> joybindings;
extern vector<SDL_Joystick *> joysticks;

namespace
{

/// Game tics the back button is held before its player leaves (1.5 s).
const int LEAVE_TICS = 52;

struct Device
{
    SDL_GameController *handle;
    int weapon_step; ///< pressed and not yet in a ticcmd
    bool center;
    int back_held;   ///< tics the back button has been down, -1 up
};

PadSeats seats;
std::map<SDL_JoystickID, Device> devices;

/// A joystick the user has bound axes of by hand stays a plain joystick.
bool BoundByHand(SDL_JoystickID id)
{
    for (const joybinding_t &b : joybindings)
        if (b.joynum >= 0 && b.joynum < static_cast<int>(joysticks.size()) && joysticks[b.joynum] &&
            SDL_JoystickInstanceID(joysticks[b.joynum]) == id)
            return true;
    return false;
}

void Playing(bool playing[PAD_SEATS])
{
    for (int k = 0; k < PAD_SEATS; k++)
        playing[k] = k == 0 || LocalPlayers[k].info != NULL;
}

void PostKey(int key)
{
    event_t ev = {ev_keydown, key, 0, 0};
    D_PostEvent(&ev);
    ev.type = ev_keyup;
    D_PostEvent(&ev);
}

void Open(int index)
{
    if (!SDL_IsGameController(index))
        return; // no known layout: it remains a plain joystick
    SDL_GameController *c = SDL_GameControllerOpen(index);
    if (!c)
        return;
    SDL_Joystick *joy = SDL_GameControllerGetJoystick(c);
    SDL_JoystickID id = SDL_JoystickInstanceID(joy);
    if (devices.count(id))
    {
        SDL_GameControllerClose(c); // already open
        return;
    }
    devices[id] = Device{c, 0, false, -1};

    char guid[40];
    SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(joy), guid, sizeof(guid));
    int seat = seats.Connect(id, guid);
    if (seat >= 0)
        CONS_Printf("Controller of player %d is back.\n", seat + 1);
    else
        CONS_Printf("Controller connected: %s.  Press A to play, Start for a player of your own.\n",
                    SDL_GameControllerName(c));
}

void Close(SDL_JoystickID id)
{
    auto i = devices.find(id);
    if (i == devices.end())
        return;
    int seat = seats.SeatOf(id);
    if (seat >= 0)
        CONS_Printf("Controller of player %d unplugged.\n", seat + 1);
    seats.Disconnect(id);
    SDL_GameControllerClose(i->second.handle);
    devices.erase(i);
}

/// A controller without a player asks for one.
void Join(SDL_JoystickID id, bool as_new)
{
    bool playing[PAD_SEATS];
    Playing(playing);
    int seat = seats.Claim(id, as_new, playing);
    if (seat < 0)
    {
        CONS_Printf("No room for another player.\n");
        return;
    }
    if (!playing[seat] && !CL_AddLocalPlayer(seat))
    {
        seats.Release(id);
        return;
    }
    CONS_Printf("Controller is player %d.\n", seat + 1);
}

void Inventory(int seat, int control)
{
    PlayerInfo *p = LocalPlayers[seat].info;
    if (!game.inventory || !p)
        return;
    // the inventory takes keys: give it three that no keyboard has
    static short gc[num_gamecontrols][2];
    gc[gc_invprev][0] = gc[gc_invprev][1] = NUMINPUTS + 1;
    gc[gc_invnext][0] = gc[gc_invnext][1] = NUMINPUTS + 2;
    gc[gc_invuse][0] = gc[gc_invuse][1] = NUMINPUTS + 3;
    event_t ev = {ev_keydown, gc[control][0], 0, 0};
    p->InventoryResponder(gc, &ev);
}

void ButtonDown(SDL_JoystickID id, int button)
{
    auto i = devices.find(id);
    if (i == devices.end())
        return;

    if (Menu::active)
    {
        switch (button)
        {
            case SDL_CONTROLLER_BUTTON_DPAD_UP: PostKey(KEY_UPARROW); break;
            case SDL_CONTROLLER_BUTTON_DPAD_DOWN: PostKey(KEY_DOWNARROW); break;
            case SDL_CONTROLLER_BUTTON_DPAD_LEFT: PostKey(KEY_LEFTARROW); break;
            case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: PostKey(KEY_RIGHTARROW); break;
            case SDL_CONTROLLER_BUTTON_A: PostKey(KEY_ENTER); break;
            case SDL_CONTROLLER_BUTTON_B: PostKey(KEY_ESCAPE); break; // back one menu
            case SDL_CONTROLLER_BUTTON_START: Menu::Close(true); break;
        }
        return;
    }

    const bool start = button == SDL_CONTROLLER_BUTTON_START;
    const bool a = button == SDL_CONTROLLER_BUTTON_A;

    // no game to join: open the menu
    if (demoplayback || game.state == GameInfo::GS_INTRO || game.state == GameInfo::GS_NULL)
    {
        if (a || start)
            PostKey(KEY_ESCAPE);
        return;
    }

    // the tally and story screens of a local game move on at a key press
    if (game.state == GameInfo::GS_INTERMISSION || game.state == GameInfo::GS_FINALE)
    {
        if (a)
            PostKey(KEY_SPACE);
        else if (start)
            PostKey(KEY_ESCAPE);
        return;
    }

    int seat = seats.SeatOf(id);
    if (seat < 0)
    {
        if ((a || start) && game.state == GameInfo::GS_LEVEL)
            Join(id, start);
        return;
    }

    switch (button)
    {
        case SDL_CONTROLLER_BUTTON_START: PostKey(KEY_ESCAPE); break;
        case SDL_CONTROLLER_BUTTON_Y: G_ToggleMapOfPlayer(seat); break;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: i->second.weapon_step = -1; break;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: i->second.weapon_step = 1; break;
        case SDL_CONTROLLER_BUTTON_RIGHTSTICK: i->second.center = true; break;
        case SDL_CONTROLLER_BUTTON_BACK: i->second.back_held = 0; break;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: Inventory(seat, gc_invprev); break;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: Inventory(seat, gc_invnext); break;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: Inventory(seat, gc_invuse); break;
    }
}

} // namespace

bool I_PadEvent(const SDL_Event &e)
{
    switch (e.type)
    {
        case SDL_CONTROLLERDEVICEADDED:
            Open(e.cdevice.which);
            return true;
        case SDL_CONTROLLERDEVICEREMOVED:
            Close(e.cdevice.which);
            return true;
        case SDL_CONTROLLERBUTTONDOWN:
            if (!BoundByHand(e.cbutton.which))
                ButtonDown(e.cbutton.which, e.cbutton.button);
            return true;
        case SDL_CONTROLLERBUTTONUP:
        {
            auto i = devices.find(e.cbutton.which);
            if (i != devices.end() && e.cbutton.button == SDL_CONTROLLER_BUTTON_BACK)
                i->second.back_held = -1;
            return true;
        }
        case SDL_JOYBUTTONDOWN:
        case SDL_JOYBUTTONUP:
            // a controller's buttons are not also joystick keys
            return devices.count(e.jbutton.which) && !BoundByHand(e.jbutton.which);
        default:
            return false;
    }
}

void I_PadTicker(int tics)
{
    if (game.state == GameInfo::GS_LEVEL)
    {
        bool playing[PAD_SEATS];
        Playing(playing);
        seats.Prune(playing);
    }

    for (auto &d : devices)
    {
        if (d.second.back_held < 0)
            continue;
        d.second.back_held += tics;
        if (d.second.back_held < LEAVE_TICS)
            continue;
        d.second.back_held = -1;
        int seat = seats.SeatOf(d.first);
        // player 1 stays; the controller only lets go
        if (seat == 0 || (seat > 0 && CL_RemoveLocalPlayer(seat)))
        {
            seats.Release(d.first);
            CONS_Printf("Controller left player %d.\n", seat + 1);
        }
    }
}

bool I_PadBuild(int seat, int forward_speed, int side_speed, PadInput &out)
{
    int id = seats.PadOf(seat);
    auto i = id < 0 ? devices.end() : devices.find(id);
    if (i == devices.end() || BoundByHand(id))
        return false;
    Device &d = i->second;
    auto axis = [&d](SDL_GameControllerAxis a) { return SDL_GameControllerGetAxis(d.handle, a); };
    auto held = [&d](SDL_GameControllerButton b) { return SDL_GameControllerGetButton(d.handle, b) != 0; };

    // while the menu is open the controller works the menu, not the player
    if (Menu::active)
    {
        out = PadInput();
        d.weapon_step = 0;
        d.center = false;
        return true;
    }

    out.move = PadSticks(axis(SDL_CONTROLLER_AXIS_LEFTX), axis(SDL_CONTROLLER_AXIS_LEFTY),
                         axis(SDL_CONTROLLER_AXIS_RIGHTX), axis(SDL_CONTROLLER_AXIS_RIGHTY),
                         forward_speed, side_speed);
    out.fire = axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 8000;
    out.use = held(SDL_CONTROLLER_BUTTON_A);
    out.jump = held(SDL_CONTROLLER_BUTTON_B) || axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 8000;
    out.flydown = held(SDL_CONTROLLER_BUTTON_X);
    out.center = d.center;
    out.weapon_step = d.weapon_step;
    d.center = false;
    d.weapon_step = 0;
    return true;
}

bool I_PadScript(const std::string &command)
{
    struct Virtual
    {
        SDL_JoystickID id;
        SDL_Joystick *joy;
    };
    static std::map<int, Virtual> pads;

    size_t colon = command.find(':');
    if (colon == std::string::npos)
        return false;
    const int n = atoi(command.substr(0, colon).c_str());
    std::string what = command.substr(colon + 1);

    if (what == "on")
    {
        // a test run has no focused window
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        if (!SDL_WasInit(SDL_INIT_GAMECONTROLLER) && SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) < 0)
            return false;
        int index = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,
                                              SDL_CONTROLLER_AXIS_MAX, SDL_CONTROLLER_BUTTON_MAX, 0);
        if (index < 0)
            return false;
        SDL_Joystick *joy = SDL_JoystickOpen(index);
        if (!joy)
            return false;
        pads[n] = Virtual{SDL_JoystickInstanceID(joy), joy};
        // triggers rest at the bottom of the raw axis
        SDL_JoystickSetVirtualAxis(joy, SDL_CONTROLLER_AXIS_TRIGGERLEFT, SDL_JOYSTICK_AXIS_MIN);
        SDL_JoystickSetVirtualAxis(joy, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, SDL_JOYSTICK_AXIS_MIN);
        return true;
    }

    auto p = pads.find(n);
    if (p == pads.end())
        return false;
    SDL_Joystick *joy = p->second.joy;

    if (what == "off")
    {
        for (int i = 0; i < SDL_NumJoysticks(); i++)
            if (SDL_JoystickGetDeviceInstanceID(i) == p->second.id)
            {
                SDL_JoystickClose(joy);
                SDL_JoystickDetachVirtual(i);
                pads.erase(p);
                return true;
            }
        return false;
    }

    size_t value = what.find(':');
    if (value != std::string::npos)
    {
        SDL_GameControllerAxis a = SDL_GameControllerGetAxisFromString(
            what.substr(0, value) == "lx"   ? "leftx"
            : what.substr(0, value) == "ly" ? "lefty"
            : what.substr(0, value) == "rx" ? "rightx"
            : what.substr(0, value) == "ry" ? "righty"
            : what.substr(0, value) == "lt" ? "lefttrigger"
            : what.substr(0, value) == "rt" ? "righttrigger"
                                            : "");
        if (a == SDL_CONTROLLER_AXIS_INVALID)
            return false;
        return SDL_JoystickSetVirtualAxis(joy, a, atoi(what.substr(value + 1).c_str())) == 0;
    }

    const char mode = what[0] == '+' || what[0] == '-' ? what[0] : 0;
    if (mode)
        what.erase(0, 1);
    SDL_GameControllerButton b = SDL_GameControllerGetButtonFromString(what.c_str());
    if (b == SDL_CONTROLLER_BUTTON_INVALID)
        return false;
    if (mode != '-')
        SDL_JoystickSetVirtualButton(joy, b, 1);
    if (!mode)
    {
        SDL_JoystickUpdate(); // so the press is seen before the release
        SDL_JoystickSetVirtualButton(joy, b, 0);
    }
    else if (mode == '-')
        SDL_JoystickSetVirtualButton(joy, b, 0);
    return true;
}

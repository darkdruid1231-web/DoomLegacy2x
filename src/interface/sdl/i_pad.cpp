/// \file
/// \brief Game controllers: hot-plugging, press to join, and each one driving its own player.

#include <map>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <vector>

#include <SDL3/SDL.h>

#include "doomdef.h"
#include "cl_splitscreen.h"
#include "command.h"
#include "cvars.h"
#include "console.h"
#include "d_event.h"
#include "doomdef.h"
#include "g_decorate.h"
#include "g_game.h"
#include "g_input.h"
#include "g_pawn.h"
#include "g_player.h"
#include "i_pad.h"
#include "chat.h"
#include "i_system.h"
#include "i_touch.h"
#include "hud.h"
#include "info.h"
#include "keys.h"
#include "m_menu.h"
#include "m_misc.h"
#include "modern.h"
#include "padbind.h"
#include "padextras.h"
#include "padsetup.h"
#include "r_sprite.h"

extern vector<joybinding_t> joybindings;
extern vector<SDL_Joystick *> joysticks;

namespace
{

/// Among the news at the top right of a game, or in the console's lines.
void Tell(const char *fmt, ...)
{
    char text[256]{};
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(text, sizeof(text), fmt, ap);
    va_end(ap);
    if (game.state == GameInfo::GS_LEVEL)
        chat::Notice(text);
    else
        CONS_Message("%s\n", text);
}

/// Game tics the back button is held before its player leaves (1.5 s).
const int LEAVE_TICS = 52;

struct Device
{
    SDL_Gamepad *handle;
    int weapon_step; ///< pressed and not yet in a ticcmd
    bool center;
    int back_held;   ///< tics the back button has been down, -1 up
    bool panel_open;
    padsetup::Panel panel;

    PlayerInfo *watched;     ///< whose shots and hits it shakes for
    padextras::Shake shake;
    int light;               ///< player colour its light shows, -1 none yet
    bool sensing;            ///< the gyroscope is switched on
    bool deck;               ///< the controls of the Steam Deck the game runs on
    padextras::MenuStick menu_stick, menu_dpad;
    padextras::GyroAim gyro;
    bool woke_sensor;        ///< the Deck's motion sensor was off and is on for us
    int sensor_tics;         ///< since it was last looked after
    unsigned on_map;         ///< buttons held for the map (padbind::Input bits), until they are let go
    unsigned triggers;       ///< those that were pulled in the last tic, likewise
};

PadSeats seats;
SDL_JoystickID menu_pad = 0; ///< the controller that last worked the menu
std::map<SDL_JoystickID, Device> devices;

/// A joystick the user has bound axes of by hand stays a plain joystick.
bool BoundByHand(SDL_JoystickID id)
{
    for (const joybinding_t &b : joybindings)
        if (b.joynum >= 0 && b.joynum < static_cast<int>(joysticks.size()) && joysticks[b.joynum] &&
            SDL_GetJoystickID(joysticks[b.joynum]) == id)
            return true;
    return false;
}

void Playing(bool playing[PAD_SEATS])
{
    for (int k = 0; k < PAD_SEATS; k++)
        playing[k] = k == 0 || LocalPlayers[k].info != NULL;
}

void PostKey(int key, bool from_pad = true)
{
    I_NoKeyboard();
    event_t ev = {ev_keydown, key, 0, from_pad ? KEY_FROM_PAD : 0};
    D_PostEvent(&ev);
    ev.type = ev_keyup;
    D_PostEvent(&ev);
}

using padsetup::Panel;

padextras::Kind KindOf(SDL_Gamepad *c)
{
    if (padextras::IsSteamDeck(SDL_GetGamepadVendor(c), SDL_GetGamepadProduct(c), I_OnSteamDeck()))
        return padextras::DECK;
    switch (SDL_GetGamepadType(c))
    {
        case SDL_GAMEPAD_TYPE_PS3:
        case SDL_GAMEPAD_TYPE_PS4:
        case SDL_GAMEPAD_TYPE_PS5: return padextras::PLAYSTATION;
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO: return padextras::SWITCH;
        default: return padextras::XBOX;
    }
}

const char *Named(SDL_Gamepad *c, padextras::Button b)
{
    return padextras::ButtonName(KindOf(c), b);
}

bool HasGyro(SDL_Gamepad *c)
{
    return SDL_GamepadHasSensor(c, SDL_SENSOR_GYRO);
}

/// Steam switches the Steam Deck's motion sensor off when it does not use it itself, and SDL (3.4)
/// takes it to be always on: it then reports nothing but zeros.
void DeckSensor(Device &d, bool on)
{
    const char *path = SDL_GetGamepadPath(d.handle);
    if (!path || SDL_GetGamepadVendor(d.handle) != 0x28de || SDL_GetGamepadProduct(d.handle) != 0x1205)
        return;
    SDL_hid_device *hid = SDL_hid_open_path(path);
    if (!hid)
        return;
    // as SDL does for the older Steam Controller: ID_SET_SETTINGS_VALUES with one setting,
    // SETTING_IMU_MODE, to SEND_RAW_ACCEL | SEND_RAW_GYRO
    unsigned char report[65] = {0, 0x87, 3, 48, static_cast<unsigned char>(on ? 0x18 : 0), 0};
    const bool done = SDL_hid_send_feature_report(hid, report, sizeof(report)) == int(sizeof(report));
    SDL_hid_close(hid);
    if (on && done && !d.woke_sensor)
        CONS_Message("The Steam Deck's motion sensor is on.\n");
    d.woke_sensor = on && done;
}

/// Now and then, for Steam may switch it off again.
void MindSensor(Device &d, int tics)
{
    if (!d.sensing || !d.deck || (d.sensor_tics += tics) < TICRATE)
        return;
    d.sensor_tics = 0;
    float a[3]{};
    if (SDL_GetGamepadSensorData(d.handle, SDL_SENSOR_ACCEL, a, 3) && !a[0] && !a[1] && !a[2])
        DeckSensor(d, true); // even at rest there is gravity
}

/// Light, rumble and gyroscope follow the player whose controller it is.
void Extras(Device &d, int seat)
{
    PlayerInfo *p = seat < 0 ? NULL : LocalPlayers[seat].info;
    if (!p && (seat < 0 || !modern::Lobby()))
    {
        d.watched = NULL;
        return;
    }

    const int colour = p ? p->Color() : modern::LobbyColor(seat);
    if (colour != d.light)
    {
        const padextras::Rgb l = padextras::Light(colour);
        SDL_SetGamepadLED(d.handle, l.r, l.g, l.b); // no light, no matter
        d.light = colour;
    }
    if (!p)
        return;

    if (p != d.watched)
    {
        d.watched = p;
        d.shake.Reset(p->shots, p->damagecount);
    }
    const padextras::Rumble r = d.shake.Next(p->shots, p->damagecount);
    if (r.strength && LocalPlayers[seat].pad_rumble && !demoplayback)
        SDL_RumbleGamepad(d.handle, r.strength, r.strength, r.ms);

    const bool wanted = LocalPlayers[seat].pad_gyro && HasGyro(d.handle);
    if (wanted != d.sensing)
    {
        SDL_SetGamepadSensorEnabled(d.handle, SDL_SENSOR_GYRO, wanted);
        SDL_SetGamepadSensorEnabled(d.handle, SDL_SENSOR_ACCEL, wanted);
        d.sensing = wanted;
        d.sensor_tics = 0;
        if (!wanted && d.woke_sensor)
            DeckSensor(d, false);
    }
}

/// The species a player may be in this game.
int Species()
{
    return int(M_PawnTypes().size());
}

void OpenPanel(Device &d, int seat)
{
    const LocalPlayerInfo &lp = LocalPlayers[seat];
    padsetup::Profile p;
    p.name = lp.name;
    // the colour they are seen in, which may not be the saved one (two alike)
    p.colour = lp.info ? lp.info->options.color : lp.color;
    p.skin = lp.skin;
    if (lp.info && cv_teamplay.value == sides::TEAMPLAY)
        p.side = lp.info->team;
    p.crosshair = lp.crosshair;
    p.autoaim = lp.autoaim;
    p.rumble = lp.pad_rumble;
    p.turning = lp.pad_turning;
    p.deadzone = lp.pad_deadzone;
    p.gyro = lp.pad_gyro;
    p.gyro_turn = lp.pad_gyroturn;
    p.gyro_look = lp.pad_gyrolook;
    for (int i = 0; i < Species(); i++)
        if (M_PawnTypes()[i] == lp.ptype)
            p.pclass = i;
    d.panel = Panel(p, R_NumSkins(), Species(), HasGyro(d.handle));
    d.panel_open = true;
}

/// The player takes on what the panel says.
void ApplyPanel(const Device &d, int seat)
{
    LocalPlayerInfo &lp = LocalPlayers[seat];
    const padsetup::Profile &p = d.panel.Get();
    lp.name = p.name;
    lp.color = p.colour;
    lp.skin = p.skin;
    if (p.side)
        lp.side = p.side;
    lp.crosshair = p.crosshair;
    lp.autoaim = p.autoaim;
    lp.pad_rumble = p.rumble;
    lp.pad_turning = p.turning;
    lp.pad_deadzone = p.deadzone;
    lp.pad_gyro = p.gyro;
    lp.pad_gyroturn = p.gyro_turn;
    lp.pad_gyrolook = p.gyro_look;
    if (p.pclass >= 0 && p.pclass < Species() && Species() > 1)
        lp.ptype = M_PawnTypes()[p.pclass]; // from the next time they start
    lp.UpdatePreferences();
}

/// The panel goes away and what it says is kept.
void ClosePanel(Device &d, int seat)
{
    if (!d.panel_open)
        return;
    d.panel_open = false;
    if (seat < 0)
        return;
    ApplyPanel(d, seat);
    M_SaveConfig(NULL);
}

void PanelButton(Device &d, int seat, int button)
{
    Panel::Key k;
    switch (button)
    {
        case SDL_GAMEPAD_BUTTON_DPAD_UP: k = Panel::UP; break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: k = Panel::DOWN; break;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: k = Panel::LEFT; break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: k = Panel::RIGHT; break;
        case SDL_GAMEPAD_BUTTON_SOUTH: k = Panel::ACCEPT; break;
        case SDL_GAMEPAD_BUTTON_EAST: k = Panel::BACK; break;
        default: return;
    }
    d.panel.Press(k);
    if (d.panel.Closed())
        ClosePanel(d, seat);
    // seen at once in a local game; a network game is told when the panel closes
    else if (!game.netgame)
        ApplyPanel(d, seat);
}

void Open(SDL_JoystickID which)
{
    if (!SDL_IsGamepad(which))
        return; // no known layout: it remains a plain joystick
    SDL_Gamepad *c = SDL_OpenGamepad(which);
    if (!c)
        return;
    SDL_Joystick *joy = SDL_GetGamepadJoystick(c);
    SDL_JoystickID id = SDL_GetJoystickID(joy);
    if (devices.count(id))
    {
        SDL_CloseGamepad(c); // already open
        return;
    }
    const bool deck = padextras::IsSteamDeck(SDL_GetGamepadVendor(c), SDL_GetGamepadProduct(c),
                                             I_OnSteamDeck());
    devices[id] = Device{c, 0, false, -1, false, Panel(), NULL, padextras::Shake(), -1, false, deck, padextras::MenuStick(),
                         padextras::MenuStick(), padextras::GyroAim(), false, 0, 0, 0};

    char guid[40]{};
    SDL_GUIDToString(SDL_GetJoystickGUID(joy), guid, sizeof(guid));
    int seat = seats.Connect(id, guid);
    if (seat >= 0)
        Tell("Controller of player %d is back.", seat + 1);
    else if (deck)
        Tell("Controller connected: %s.", SDL_GetGamepadName(c));
    else
    {
        Tell("Controller connected: %s.", SDL_GetGamepadName(c));
        Tell("Press %s to play, %s for a player of your own.", Named(c, padextras::A), Named(c, padextras::START));
    }
}

void Close(SDL_JoystickID id)
{
    if (!devices.count(id))
        return;
    int seat = seats.SeatOf(id);
    if (seat >= 0)
        Tell("Controller of player %d unplugged.", seat + 1);
    seats.Disconnect(id);
    SDL_CloseGamepad(devices.at(id).handle);
    devices.erase(id);
}

/// A controller without a player asks for one.
void Join(SDL_JoystickID id, bool as_new)
{
    bool playing[PAD_SEATS]{};
    Playing(playing);
    int seat = -1;
    // nobody new gets into a network game, but who sits here without a controller takes this one
    if (game.netgame)
        for (int k = 1; k < PAD_SEATS && seat < 0; k++)
            if (playing[k] && seats.PadOf(k) < 0)
                seats.Seat(id, seat = k);
    if (seat < 0)
        seat = seats.Claim(id, as_new, playing);
    if (seat < 0)
    {
        Tell("No room for another player.");
        return;
    }
    if (!playing[seat] && !CL_AddLocalPlayer(seat))
    {
        seats.Release(id);
        return;
    }
    Tell("Controller is player %d.", seat + 1);
}

/// Whoever holds a Steam Deck is player 1 and need not ask: its controls take that player at the
/// first touch.  Not before, so that on a dock another controller can have it.
bool DeckJoins(SDL_JoystickID id)
{
    if (!devices[id].deck || seats.SeatOf(id) >= 0 || seats.PadOf(0) >= 0 || BoundByHand(id))
        return false;
    Join(id, false);
    return seats.SeatOf(id) == 0;
}

/// "Who is playing?": everybody's own controller works their own place, all at once.
void LobbyButton(SDL_JoystickID id, int button)
{
    Device &d = devices[id];
    int seat = seats.SeatOf(id);
    if (seat < 0)
    {
        if (button != SDL_GAMEPAD_BUTTON_START && button != SDL_GAMEPAD_BUTTON_SOUTH)
            return;
        // somebody whose controller went away, else a new player
        for (int k = 1; k < modern::LobbyPlayers() && seat < 0; k++)
            if (seats.PadOf(k) < 0)
                seat = k;
        if (seat < 0)
            seat = modern::LobbyAdd();
        if (seat < 0)
            return; // full
        seats.Seat(id, seat);
        SDL_RumbleGamepad(d.handle, 0x5000, 0x5000, 200); // this one
        return;
    }
    const bool view = button == SDL_GAMEPAD_BUTTON_NORTH || button == SDL_GAMEPAD_BUTTON_BACK;
    if (d.panel_open)
    {
        if (button == SDL_GAMEPAD_BUTTON_START || (view && !d.panel.Spelling()))
            ClosePanel(d, seat);
        else
            PanelButton(d, seat, button);
        return;
    }
    if (view)
    {
        OpenPanel(d, seat);
        return;
    }
    switch (button)
    {
        case SDL_GAMEPAD_BUTTON_SOUTH: modern::LobbyPress(seat, modern::LOBBY_READY); break;
        case SDL_GAMEPAD_BUTTON_EAST: modern::LobbyPress(seat, modern::LOBBY_BACK); break;
        case SDL_GAMEPAD_BUTTON_START: modern::LobbyPress(seat, modern::LOBBY_START); break;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: modern::LobbyPress(seat, modern::LOBBY_LEFT); break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: modern::LobbyPress(seat, modern::LOBBY_RIGHT); break;
    }
}

/// A stick or a trigger is pushed.
bool Pushed(SDL_Gamepad *c)
{
    float x = 0, y = 0;
    PadStick(SDL_GetGamepadAxis(c, SDL_GAMEPAD_AXIS_LEFTX), SDL_GetGamepadAxis(c, SDL_GAMEPAD_AXIS_LEFTY), x, y);
    if (x || y)
        return true;
    PadStick(SDL_GetGamepadAxis(c, SDL_GAMEPAD_AXIS_RIGHTX), SDL_GetGamepadAxis(c, SDL_GAMEPAD_AXIS_RIGHTY), x, y);
    return x || y || SDL_GetGamepadAxis(c, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 8000 ||
           SDL_GetGamepadAxis(c, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 8000;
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

/// Nintendo controllers have A and B, and X and Y, the other way round. The game goes by
/// what is written on the button, SDL by where it is.
int ByLabel(SDL_Gamepad *c, int button)
{
    switch (SDL_GetGamepadType(c))
    {
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
            break;
        default:
            return button;
    }
    switch (button)
    {
        case SDL_GAMEPAD_BUTTON_SOUTH: return SDL_GAMEPAD_BUTTON_EAST;
        case SDL_GAMEPAD_BUTTON_EAST: return SDL_GAMEPAD_BUTTON_SOUTH;
        case SDL_GAMEPAD_BUTTON_WEST: return SDL_GAMEPAD_BUTTON_NORTH;
        case SDL_GAMEPAD_BUTTON_NORTH: return SDL_GAMEPAD_BUTTON_WEST;
        default: return button;
    }
}

/// The button SDL knows an input as, by what is written on it; -1 for the triggers.
int ButtonOf(int input)
{
    static const int buttons[padbind::NUM_INPUTS] = {
        SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH,
        SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, -1, -1,
        SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK,
        SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
        SDL_GAMEPAD_BUTTON_LEFT_PADDLE1, SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1,
        SDL_GAMEPAD_BUTTON_LEFT_PADDLE2, SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2};
    return buttons[input];
}

/// The buttons that are held, a bit for each.
unsigned HeldButtons(SDL_Gamepad *c)
{
    unsigned held = 0;
    for (int i = 0; i < padbind::NUM_INPUTS; i++)
        if (i == padbind::L2   ? SDL_GetGamepadAxis(c, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 8000
            : i == padbind::R2 ? SDL_GetGamepadAxis(c, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 8000
                               : SDL_GetGamepadButton(c, static_cast<SDL_GamepadButton>(ByLabel(c, ButtonOf(i)))))
            held |= 1u << i;
    return held;
}

/// These work the map while it is open, see also I_PadBuild.
const unsigned MAP_BUTTONS = 1u << padbind::X | 1u << padbind::R3 | 1u << padbind::L2 | 1u << padbind::R2;
const unsigned TRIGGERS = 1u << padbind::L2 | 1u << padbind::R2;

/// What a button does once when it is pressed in the game.
void Pressed(Device &d, int seat, int input)
{
    const int action = LocalPlayers[seat].pad_buttons.action[input];
    if (action != padbind::MAP && G_MapOfPlayer(seat) && (MAP_BUTTONS >> input & 1))
    {
        if (input == padbind::R3)
            G_FollowOnMap(seat);
        else if (input == padbind::X)
            G_MarkMap(seat);
        return;
    }
    switch (action)
    {
        case padbind::MAP: G_ToggleMapOfPlayer(seat); break;
        case padbind::PREVWEAPON: d.weapon_step = -1; break;
        case padbind::NEXTWEAPON: d.weapon_step = 1; break;
        case padbind::CENTER: d.center = true; break;
        case padbind::ITEMPREV: Inventory(seat, gc_invprev); break;
        case padbind::ITEMNEXT: Inventory(seat, gc_invnext); break;
        case padbind::ITEMUSE: Inventory(seat, gc_invuse); break;
        case padbind::CHAT:
            modern::UsedPad(true);
            chat::Start(seat);
            break;
        default: break; // the others are asked for as long as they are held
    }
}

void ButtonDown(SDL_JoystickID id, int button)
{
    if (!devices.count(id))
        return;
    button = ByLabel(devices.at(id).handle, button);

    // a controller cannot type, so whoever holds one wants the console gone
    if (con.Typing())
    {
        con.Toggle();
        return;
    }

    if (!Menu::active && chat::Open())
    {
        switch (button)
        {
            case SDL_GAMEPAD_BUTTON_SOUTH: chat::Press(chat::SEND); break;
            case SDL_GAMEPAD_BUTTON_START:
            case SDL_GAMEPAD_BUTTON_EAST: chat::Press(chat::CLOSE); break;
            case SDL_GAMEPAD_BUTTON_WEST: chat::Press(chat::ERASE); break;
            case SDL_GAMEPAD_BUTTON_NORTH: chat::Press(chat::TEAM); break;
            case SDL_GAMEPAD_BUTTON_DPAD_UP: PostKey(KEY_PGUP); break;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN: PostKey(KEY_PGDN); break;
        }
        return;
    }

    if (Menu::active)
    {
        if (modern::Lobby())
        {
            I_NoKeyboard();
            modern::UsedPad(true);
            LobbyButton(id, button);
            return;
        }
        menu_pad = id;
        if (Menu::AsksYesNo() && button == SDL_GAMEPAD_BUTTON_SOUTH)
        {
            PostKey('y');
            return;
        }
        switch (button)
        {
            case SDL_GAMEPAD_BUTTON_DPAD_UP: PostKey(KEY_UPARROW); break;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN: PostKey(KEY_DOWNARROW); break;
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT: PostKey(KEY_LEFTARROW); break;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: PostKey(KEY_RIGHTARROW); break;
            case SDL_GAMEPAD_BUTTON_SOUTH: PostKey(KEY_ENTER); break;
            case SDL_GAMEPAD_BUTTON_EAST: PostKey(KEY_ESCAPE); break; // back one menu
            case SDL_GAMEPAD_BUTTON_START:
                if (Menu::ModernShowing())
                    PostKey(game.Playing() ? 'p' : 'x'); // back to the game, or to the title
                else
                    Menu::Close(true);
                break;
        }
        if (Menu::ModernShowing())
            switch (button)
            {
                case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: PostKey(KEY_PGUP); break;
                case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: PostKey(KEY_PGDN); break;
                case SDL_GAMEPAD_BUTTON_WEST: PostKey('x'); break;
                case SDL_GAMEPAD_BUTTON_NORTH: PostKey('y'); break;
            }
        return;
    }

    const bool start = button == SDL_GAMEPAD_BUTTON_START;
    const bool a = button == SDL_GAMEPAD_BUTTON_SOUTH;

    // no game to join: open the menu
    if (demoplayback || game.state == GameInfo::GS_INTRO || game.state == GameInfo::GS_NULL)
    {
        if (modern::Wanted())
        {
            menu_pad = id;
            PostKey(start || a || game.state == GameInfo::GS_NULL ? KEY_ESCAPE : KEY_SPACE); // any button
        }
        else if (a || start)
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

    if (game.state == GameInfo::GS_WAIT)
    {
        PostKey(a ? 's' : KEY_ESCAPE); // start it now, or the menu
        return;
    }

    if (game.state == GameInfo::GS_LEVEL)
        DeckJoins(id); // and the button does what it always does

    int seat = seats.SeatOf(id);
    if (seat < 0)
    {
        if ((a || start) && game.state == GameInfo::GS_LEVEL)
            Join(id, start);
        return;
    }

    if (devices.at(id).panel_open)
    {
        if (button == SDL_GAMEPAD_BUTTON_BACK)
            devices.at(id).back_held = 0; // a tap closes it, holding still leaves
        else if (button == SDL_GAMEPAD_BUTTON_START)
        {
            ClosePanel(devices.at(id), seat);
            PostKey(KEY_ESCAPE);
        }
        else
            PanelButton(devices.at(id), seat, button);
        return;
    }

    if (start)
        PostKey(KEY_ESCAPE);
    else if (button == SDL_GAMEPAD_BUTTON_BACK)
        devices.at(id).back_held = 0;
    else
        for (int k = 0; k < padbind::NUM_INPUTS; k++)
            if (ButtonOf(k) == button)
                Pressed(devices.at(id), seat, k);
}

} // namespace

void I_PadPressKey(int key, bool from_pad)
{
    PostKey(key, from_pad);
}

void I_PadInventory(int seat, int control)
{
    Inventory(seat, control);
}

bool I_PadEvent(const SDL_Event &e)
{
    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
        (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && abs(e.gaxis.value) > 16000))
        I_TouchPutAway();
    switch (e.type)
    {
        case SDL_EVENT_GAMEPAD_ADDED:
            Open(e.gdevice.which);
            return true;
        case SDL_EVENT_GAMEPAD_REMOVED:
            Close(e.gdevice.which);
            return true;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            if (!BoundByHand(e.gbutton.which))
                ButtonDown(e.gbutton.which, e.gbutton.button);
            return true;
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
        {
            if (devices.count(e.gbutton.which) && e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK)
            {
                // let go soon enough it was a tap: the player's own set-up panel
                const int seat = seats.SeatOf(e.gbutton.which);
                Device &d = devices.at(e.gbutton.which);
                if (d.back_held >= 0 && seat >= 0 && !Menu::active && game.state == GameInfo::GS_LEVEL)
                {
                    if (d.panel_open)
                        ClosePanel(d, seat);
                    else
                        OpenPanel(d, seat);
                }
                d.back_held = -1;
            }
            return true;
        }
        case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
        case SDL_EVENT_JOYSTICK_BUTTON_UP:
            // a controller's buttons are not also joystick keys
            return devices.count(e.jbutton.which) && !BoundByHand(e.jbutton.which);
        default:
            return false;
    }
}

int I_PadLobby(bool by_pad)
{
    if (by_pad && devices.count(menu_pad) && seats.SeatOf(menu_pad) < 0 && seats.PadOf(0) < 0)
        seats.Seat(menu_pad, 0);
    int n = 1;
    while (n < PAD_SEATS && seats.PadOf(n) >= 0)
        n++;
    for (auto &d : devices)
        if (seats.SeatOf(d.first) >= n)
            seats.Release(d.first);
    return n;
}

void I_PadLeave(int seat)
{
    const int id = seats.PadOf(seat);
    if (devices.count(id))
        devices[id].panel_open = false;
    seats.Leave(seat);
}

std::string I_PadOf(int seat)
{
    const int id = seats.PadOf(seat);
    if (!devices.count(id))
        return "";
    if (devices.at(id).deck)
        return "Steam Deck controls";
    const char *name = SDL_GetGamepadName(devices.at(id).handle);
    return name ? name : "Controller";
}

/// What is printed on a button, or where it is.
static std::string InputName(padextras::Kind kind, int input)
{
    static const padextras::Button printed[] = {padextras::A,  padextras::B,  padextras::X,  padextras::Y,
                                                padextras::L1, padextras::R1, padextras::L2, padextras::R2};
    static const char *const others[] = {"Left stick click", "Right stick click", "D-pad up", "D-pad down", "D-pad left",
                                         "D-pad right", "L4", "R4", "L5", "R5"};
    return input <= padbind::R2 ? padextras::ButtonName(kind, printed[input]) : others[input - padbind::L3];
}

/// What the controller does while its player looks at the map.
static std::vector<std::string> MapHelp(SDL_Gamepad *c, int seat)
{
    using namespace padextras;
    std::string second = std::string("R3: back to you   ") + Named(c, X) + (G_MapMarked(seat) ? ": clear mark" : ": mark");
    const int map = LocalPlayers[seat].pad_buttons.Find(padbind::MAP);
    if (map >= 0)
        second += "   " + InputName(KindOf(c), map) + ": close";
    return {std::string(Named(c, L2)) + "/" + Named(c, R2) + ": zoom   Right stick: move", second};
}

int I_PadMapHelpHeight()
{
    return seats.PadOf(0) < 0 || Menu::active ? 0 : HUD::ViewHintHeight(2);
}

void I_PadDrawPanel(PlayerInfo *p, int vp)
{
    std::vector<std::string> lines;
    int cursor = 0;
    for (int seat = 0; p && seat < NUM_LOCALHUMANS; seat++)
    {
        if (LocalPlayers[seat].info != p)
            continue;
        const int id = seats.PadOf(seat);
        if (I_PadPanel(seat, lines, cursor))
            hud.DrawViewPanel(vp, lines, cursor);
        else if (devices.count(id) && G_MapOfPlayer(seat) && !Menu::active)
            hud.DrawViewHint(vp, MapHelp(devices.at(id).handle, seat));
    }
}

bool I_PadPanel(int seat, std::vector<std::string> &lines, int &cursor)
{
    for (auto &d : devices)
    {
        if (!d.second.panel_open || seats.SeatOf(d.first) != seat)
            continue;

        static const char *crosshairs[4] = {"off", "cross", "angle", "point"};
        const Panel &panel = d.second.panel;
        const padsetup::Profile &now = panel.Get();

        lines.clear();
        cursor = 0;
        for (int row : panel.Rows())
        {
            if (row == panel.Row())
                cursor = lines.size();
            switch (row)
            {
                case Panel::NAME:
                    if (panel.Spelling())
                    {
                        std::string word = panel.Word() + " ";
                        const int at = panel.Cursor();
                        lines.push_back("Name: " + word.substr(0, at) + "[" + word.substr(at, 1) + "]" +
                                        word.substr(at + 1));
                    }
                    else
                        lines.push_back("Name: " + now.name);
                    break;
                case Panel::COLOUR:
                    lines.push_back(std::string("Color: ") + GetSkinColor(now.colour).name);
                    break;
                case Panel::SIDE: lines.push_back(std::string("Side: ") + sides::Name(now.side)); break;
                case Panel::SKIN: lines.push_back(std::string("Skin: ") + R_SkinName(now.skin)); break;
                case Panel::CLASS:
                    lines.push_back(std::string("Species: ") +
                                    pawn_aid[M_PawnTypes()[now.pclass]]->GetName());
                    break;
                case Panel::CROSSHAIR:
                    lines.push_back(std::string("Crosshair: ") + crosshairs[now.crosshair % 4]);
                    break;
                case Panel::AUTOAIM: lines.push_back(now.autoaim ? "Autoaim: on" : "Autoaim: off"); break;
                case Panel::RUMBLE: lines.push_back(now.rumble ? "Rumble: on" : "Rumble: off"); break;
                case Panel::TURNING: lines.push_back(va("Turn speed: %d%%", now.turning)); break;
                case Panel::DEADZONE: lines.push_back(va("Deadzone: %d%%", now.deadzone)); break;
                case Panel::GYRO: lines.push_back(now.gyro ? "Gyro aim: on" : "Gyro aim: off"); break;
                case Panel::GYRO_TURN: lines.push_back(va("Gyro left/right: %d%%", now.gyro_turn)); break;
                case Panel::GYRO_LOOK: lines.push_back(va("Gyro up/down: %d%%", now.gyro_look)); break;
                case Panel::DONE:
                    lines.push_back(std::string("Done (") + Named(d.second.handle, padextras::B) + ")");
                    break;
            }
        }
        return true;
    }
    return false;
}

void I_PadTicker(int tics)
{
    if (game.state == GameInfo::GS_LEVEL)
    {
        bool playing[PAD_SEATS]{};
        Playing(playing);
        seats.Prune(playing);

        if (!Menu::active && !demoplayback)
            for (auto &d : devices)
                if (d.second.deck && Pushed(d.second.handle))
                    DeckJoins(d.first);
    }

    if (game.state != GameInfo::GS_LEVEL && !modern::Lobby())
        for (auto &d : devices)
            ClosePanel(d.second, seats.SeatOf(d.first));

    for (auto &d : devices)
    {
        Extras(d.second, seats.SeatOf(d.first));
        MindSensor(d.second, tics);
    }

    // the left stick works the menu as the d-pad does
    for (auto &d : devices)
    {
        if (BoundByHand(d.first))
            continue;
        float x = 0, y = 0;
        PadStick(SDL_GetGamepadAxis(d.second.handle, SDL_GAMEPAD_AXIS_LEFTX),
                 SDL_GetGamepadAxis(d.second.handle, SDL_GAMEPAD_AXIS_LEFTY), x, y);
        static const int arrows[] = {0, KEY_UPARROW, KEY_DOWNARROW, KEY_LEFTARROW, KEY_RIGHTARROW};
        int press = d.second.menu_stick.Tic(x, y, tics, Menu::TakesArrows());
        if (!press)
        {
            // the d-pad repeats while it is held; its first press came as a button
            auto down = [&](SDL_GamepadButton b) { return SDL_GetGamepadButton(d.second.handle, b) ? 1.0f : 0.0f; };
            const int was = d.second.menu_dpad.dir;
            press = d.second.menu_dpad.Tic(down(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) - down(SDL_GAMEPAD_BUTTON_DPAD_LEFT),
                                           down(SDL_GAMEPAD_BUTTON_DPAD_DOWN) - down(SDL_GAMEPAD_BUTTON_DPAD_UP), tics,
                                           Menu::TakesArrows());
            if (press != was)
                press = 0;
        }
        if (press && modern::Lobby())
        {
            static const int buttons[] = {0, SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN,
                                          SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT};
            LobbyButton(d.first, buttons[press]);
        }
        else if (press)
        {
            menu_pad = d.first;
            PostKey(arrows[press]);
        }
    }

    for (auto &d : devices)
    {
        if (d.second.back_held < 0)
            continue;
        d.second.back_held += tics;
        if (d.second.back_held < LEAVE_TICS)
            continue;
        ClosePanel(d.second, seats.SeatOf(d.first));
        d.second.back_held = -1;
        int seat = seats.SeatOf(d.first);
        // player 1 stays; the controller only lets go
        if (seat == 0 || (seat > 0 && CL_RemoveLocalPlayer(seat)))
        {
            seats.Release(d.first);
            Tell("Controller left player %d.", seat + 1);
        }
    }
}

bool I_PadBuild(int seat, int forward_speed, int side_speed, PadInput &out)
{
    int id = seats.PadOf(seat);
    if (id < 0 || !devices.count(id) || BoundByHand(id))
        return false;
    Device &d = devices.at(id);
    auto axis = [&d](SDL_GamepadAxis a) { return SDL_GetGamepadAxis(d.handle, a); };
    const unsigned held = HeldButtons(d.handle);

    // while the menu or their set-up panel is open the controller works that, not the player
    if (Menu::active || d.panel_open)
    {
        out = PadInput();
        d.weapon_step = 0;
        d.center = false;
        d.triggers = held & TRIGGERS;
        return true;
    }

    // SDL tells of buttons when they are pressed, but not of the triggers
    for (int k : {padbind::L2, padbind::R2})
        if ((held & ~d.triggers) >> k & 1)
            Pressed(d, seat, k);
    d.triggers = held & TRIGGERS;

    // the right stick moves the map while that is open, and the player looks where they did
    const bool map = G_MapOfPlayer(seat);
    if (map)
    {
        float x = 0, y = 0;
        PadStick(axis(SDL_GAMEPAD_AXIS_RIGHTX), axis(SDL_GAMEPAD_AXIS_RIGHTY), x, y,
                 LocalPlayers[seat].pad_deadzone);
        const float width = 0.02f; // a tic: across the map in a second and a half
        const auto pull = [&axis](SDL_GamepadAxis a) { return max(0, axis(a) - 3000) / 29767.0f; };
        G_LookAtMap(seat, pull(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) - pull(SDL_GAMEPAD_AXIS_LEFT_TRIGGER),
                    x * width, -y * width);
    }
    // what is held for the map or the chat does nothing else, not even when that closes, until it is let go
    d.on_map = held & (map ? MAP_BUTTONS : chat::Open() ? ~TRIGGERS : d.on_map);
    const unsigned free = held & ~d.on_map;
    const padbind::Layout &buttons = LocalPlayers[seat].pad_buttons;

    out.move = PadSticks(axis(SDL_GAMEPAD_AXIS_LEFTX), axis(SDL_GAMEPAD_AXIS_LEFTY),
                         map ? 0 : axis(SDL_GAMEPAD_AXIS_RIGHTX), map ? 0 : axis(SDL_GAMEPAD_AXIS_RIGHTY),
                         forward_speed, side_speed, LocalPlayers[seat].pad_deadzone,
                         LocalPlayers[seat].pad_turning);
    float rates[3]{};
    if (d.sensing && SDL_GetGamepadSensorData(d.handle, SDL_SENSOR_GYRO, rates, 3))
    {
        float accel[3]{};
        const bool level = SDL_GetGamepadSensorData(d.handle, SDL_SENSOR_ACCEL, accel, 3);
        const padextras::Turn t = d.gyro.Tic(rates, level ? accel : NULL, LocalPlayers[seat].pad_gyroturn,
                                             LocalPlayers[seat].pad_gyrolook);
        out.move.yaw += t.yaw;
        out.move.pitch += t.pitch;
    }
    out.fire = buttons.Held(padbind::FIRE, free);
    out.use = buttons.Held(padbind::USE, free);
    out.jump = buttons.Held(padbind::JUMP, free);
    out.flydown = buttons.Held(padbind::FLYDOWN, free);
    out.center = d.center;
    out.weapon_step = d.weapon_step;
    d.center = false;
    d.weapon_step = 0;
    return true;
}

namespace
{
bool SDLCALL VirtualRumble(void *n, Uint16 low, Uint16)
{
    if (low)
        CONS_Printf("pad %d rumbles\n", int(reinterpret_cast<intptr_t>(n)));
    return true;
}

bool SDLCALL VirtualLight(void *n, Uint8 r, Uint8 g, Uint8 b)
{
    CONS_Printf("pad %d light %d %d %d\n", int(reinterpret_cast<intptr_t>(n)), r, g, b);
    return true;
}

/// A virtual controller for the tests; returns its joystick id, 0 if it failed.
SDL_JoystickID AttachVirtual(int n, bool deck, bool motion)
{
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    if (deck)
    {
        desc.vendor_id = 0x28de;
        desc.product_id = 0x1205;
    }
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.userdata = reinterpret_cast<void *>(static_cast<intptr_t>(n));
    desc.Rumble = VirtualRumble;
    desc.SetLED = VirtualLight;
    static const SDL_VirtualJoystickSensorDesc sensors[] = {{SDL_SENSOR_GYRO, 250}, {SDL_SENSOR_ACCEL, 250}};
    if (motion)
    {
        desc.nsensors = 2;
        desc.sensors = sensors;
    }
    return SDL_AttachVirtualJoystick(&desc);
}
} // namespace

void I_PadShutdown()
{
    for (auto &d : devices)
        if (d.second.woke_sensor)
            DeckSensor(d.second, false);
}

std::string I_PadYesNo()
{
    if (!devices.count(menu_pad))
        return "";
    SDL_Gamepad *c = devices.at(menu_pad).handle;
    return std::string(Named(c, padextras::A)) + ": yes, " + Named(c, padextras::B) + ": no";
}

std::string I_PadInputName(int input)
{
    auto i = devices.find(menu_pad);
    if (i == devices.end())
        i = devices.begin();
    return InputName(i != devices.end() ? KindOf(i->second.handle) : I_OnSteamDeck() ? padextras::DECK : padextras::XBOX,
                     input);
}

bool I_PadFeelsTurning()
{
    const int pad0 = seats.PadOf(0);
    if (devices.count(pad0))
        return HasGyro(devices.at(pad0).handle);
    bool any = devices.empty();
    for (auto &d : devices)
        any = any || HasGyro(d.second.handle);
    return any;
}

std::string I_PadButtonName(padextras::Button b)
{
    auto i = devices.find(menu_pad);
    if (i == devices.end())
        i = devices.begin();
    if (i == devices.end() ? I_OnSteamDeck() : i->second.deck)
        switch (b) // as they are on the Deck
        {
            case padextras::START: return "Menu";
            case padextras::BACK: return "View";
            case padextras::L1: return "L1";
            case padextras::R1: return "R1";
            default: break;
        }
    return padextras::ButtonName(i == devices.end() ? padextras::XBOX : KindOf(i->second.handle), b);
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

    // "deck": the controls of a Steam Deck; "motion": a controller with a gyroscope
    if (what == "on" || what == "deck" || what == "motion")
    {
        // a test run has no focused window
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        if (!SDL_WasInit(SDL_INIT_GAMEPAD) && !SDL_InitSubSystem(SDL_INIT_GAMEPAD))
            return false;
        SDL_JoystickID id = AttachVirtual(n, what == "deck", what == "motion");
        if (!id)
            return false;
        SDL_Joystick *joy = SDL_OpenJoystick(id);
        if (!joy)
            return false;
        pads[n] = Virtual{SDL_GetJoystickID(joy), joy};
        // triggers rest at the bottom of the raw axis
        SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
        SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
        return true;
    }

    if (!pads.count(n))
        return false;
    SDL_Joystick *joy = pads.at(n).joy;

    if (what == "off")
    {
        const SDL_JoystickID id = pads.at(n).id;
        SDL_CloseJoystick(joy);
        pads.erase(n);
        return SDL_DetachVirtualJoystick(id);
    }

    // turn:X:Y:Z and accel:X:Y:Z, in thousandths
    int v[3]{};
    const bool turn = sscanf(what.c_str(), "turn:%d:%d:%d", v, v + 1, v + 2) == 3;
    if (turn || sscanf(what.c_str(), "accel:%d:%d:%d", v, v + 1, v + 2) == 3)
    {
        const float f[3] = {v[0] / 1000.0f, v[1] / 1000.0f, v[2] / 1000.0f};
        return SDL_SendJoystickVirtualSensorData(joy, turn ? SDL_SENSOR_GYRO : SDL_SENSOR_ACCEL, SDL_GetTicksNS(), f, 3);
    }

    size_t value = what.find(':');
    if (value != std::string::npos)
    {
        SDL_GamepadAxis a = SDL_GetGamepadAxisFromString(
            what.substr(0, value) == "lx"   ? "leftx"
            : what.substr(0, value) == "ly" ? "lefty"
            : what.substr(0, value) == "rx" ? "rightx"
            : what.substr(0, value) == "ry" ? "righty"
            : what.substr(0, value) == "lt" ? "lefttrigger"
            : what.substr(0, value) == "rt" ? "righttrigger"
                                            : "");
        if (a == SDL_GAMEPAD_AXIS_INVALID)
            return false;
        return SDL_SetJoystickVirtualAxis(joy, a, atoi(what.substr(value + 1).c_str()));
    }

    const char mode = what[0] == '+' || what[0] == '-' ? what[0] : 0;
    if (mode)
        what.erase(0, 1);
    SDL_GamepadButton b = SDL_GetGamepadButtonFromString(what.c_str());
    if (b == SDL_GAMEPAD_BUTTON_INVALID)
        return false;
    if (mode != '-')
        SDL_SetJoystickVirtualButton(joy, b, 1);
    if (!mode)
    {
        SDL_UpdateJoysticks(); // so the press is seen before the release
        SDL_SetJoystickVirtualButton(joy, b, 0);
    }
    else if (mode == '-')
        SDL_SetJoystickVirtualButton(joy, b, 0);
    return true;
}

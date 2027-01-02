// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2027 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Playing on a touchscreen: the game's side of touchpad.h.

#include <math.h>
#include <string>

#include <SDL3/SDL.h>

#include "doomdef.h"

#include "chat.h"
#include "cl_splitscreen.h"
#include "command.h"
#include "cvars.h"
#include "d_event.h"
#include "g_game.h"
#include "g_input.h"
#include "g_player.h"
#include "i_pad.h"
#include "i_system.h"
#include "i_touch.h"
#include "i_video.h"
#include "keys.h"
#include "m_menu.h"
#include "touchpad.h"
#include "v_canvas.h"

namespace
{

/// A player is in the game, alone on this screen, and nothing lies over it.
bool InPlay()
{
    return game.state == GameInfo::GS_LEVEL && !Menu::active && !Menu::TakesPointer() && !demoplayback &&
           !chat::Open() && !cv_splitscreen.value && LocalPlayers[0].touch_show != touch::NEVER;
}

bool Showing()
{
    return InPlay() && (LocalPlayers[0].touch_show == touch::ALWAYS || LocalPlayers[0].touch.in_use);
}

void Layout()
{
    touch::Needs needs;
    needs.jump = cv_allowjump.value != 0;
    needs.items = game.inventory;
    needs.chat = chat::Available();
    LocalPlayers[0].touch.Layout(canvas::Width(), canvas::Height(), needs);
}

void Press(touch::What what)
{
    switch (what)
    {
        case touch::MAP: G_ToggleMapOfPlayer(0); break;
        case touch::CHAT: chat::Start(0); break;
        case touch::ITEMPREV: I_PadInventory(0, gc_invprev); break;
        case touch::ITEMUSE: I_PadInventory(0, gc_invuse); break;
        case touch::ITEMNEXT: I_PadInventory(0, gc_invnext); break;
        default: break;
    }
}

/// A disc of one color, row by row, with a lighter edge.
void Disc(float x, float y, float r, canvas::Rgb c, float alpha)
{
    const float row = 4, edge = 4;
    for (float dy = -r; dy < r; dy += row)
    {
        const float mid = dy + row / 2;
        const float out = sqrtf(max(0.0f, r * r - mid * mid));
        const float inner = r - edge, in = sqrtf(max(0.0f, inner * inner - mid * mid));
        canvas::Fill(x - in, y + dy, 2 * in, row, c, alpha);
        const canvas::Rgb light = {230, 220, 205};
        canvas::Fill(x - out, y + dy, out - in, row, light, 0.45f);
        canvas::Fill(x + in, y + dy, out - in, row, light, 0.45f);
    }
}

std::string Word(touch::What what)
{
    switch (what)
    {
        case touch::FIRE: return "FIRE";
        case touch::USE: return "USE";
        case touch::JUMP: return "JUMP";
        case touch::PREVWEAPON: return "PREV";
        case touch::NEXTWEAPON: return "NEXT";
        case touch::MAP: return "MAP";
        case touch::MENU: return "MENU";
        case touch::CHAT: return "CHAT";
        case touch::ITEMPREV: return "<";
        case touch::ITEMUSE: return "ITEM";
        case touch::ITEMNEXT: return ">";
        default: return "";
    }
}

} // namespace

bool I_TouchEvent(const SDL_Event &e)
{
    const unsigned long long id = e.tfinger.fingerID;
    if (e.type == SDL_EVENT_FINGER_DOWN)
    {
        if (!InPlay())
            return false;
        Layout();
    }
    else if (!LocalPlayers[0].touch.Holds(id))
        return false;

    float x = e.tfinger.x, y = e.tfinger.y;
    I_WindowToScreen(x, y);
    canvas::ToPage(x, y);
    if (e.type == SDL_EVENT_FINGER_DOWN)
    {
        // the menu opens with the finger, also while the game is paused and no tic asks for it
        if (LocalPlayers[0].touch.At(x, y) == touch::MENU)
        {
            event_t ev = {ev_keydown, KEY_ESCAPE, 0, 0};
            D_PostEvent(&ev);
            ev.type = ev_keyup;
            D_PostEvent(&ev);
        }
        LocalPlayers[0].touch.Down(id, x, y);
    }
    else if (e.type == SDL_EVENT_FINGER_MOTION)
        LocalPlayers[0].touch.Move(id, x, y);
    else
        LocalPlayers[0].touch.Up(id);
    return true;
}

bool I_HasTouch()
{
    int n = 0;
    SDL_free(SDL_GetTouchDevices(&n));
    return n > 0;
}

void I_TouchPutAway()
{
    LocalPlayers[0].touch.in_use = false;
}

bool I_TouchBuild(int forward_speed, int side_speed, PadInput &out)
{
    if (!InPlay())
    {
        LocalPlayers[0].touch.Clear();
        return false;
    }
    const touch::Asked asked = LocalPlayers[0].touch.Take();
    for (std::size_t k = 0; k < asked.pressed.size(); k++)
        Press(asked.pressed.at(k));

    out.move.forward += int(lroundf(-asked.walk_y * forward_speed));
    out.move.side += int(lroundf(asked.walk_x * side_speed));
    if (G_MapOfPlayer(0))
    {
        // the map is dragged along, and two fingers make it larger
        const float across = canvas::Width();
        G_LookAtMap(0, max(-1.0f, min(asked.pinch / 12, 1.0f)), -asked.turn_x / across, asked.turn_y / across);
        return true;
    }
    // at 100%, half a turn for half of a wide screen
    const float turning = 0.4f * LocalPlayers[0].touch_turning;
    out.move.yaw -= int(lroundf(asked.turn_x * turning));
    if (LocalPlayers[0].touch_look)
        out.move.pitch -= int(lroundf(asked.turn_y * turning / 2));
    out.fire = out.fire || asked.fire;
    out.use = out.use || asked.use;
    out.jump = out.jump || asked.jump;
    if (asked.weapon_step)
        out.weapon_step = asked.weapon_step;
    return true;
}

void I_TouchDraw()
{
    if (!Showing() || !canvas::Available())
        return;
    Layout();
    canvas::Begin();
    const canvas::Rgb dark = {24, 18, 16}, lit = {176, 40, 20}, paper = {235, 226, 210};

    float x = 0, y = 0, thumb_x = 0, thumb_y = 0;
    const bool held = LocalPlayers[0].touch.Stick(x, y, thumb_x, thumb_y);
    Disc(x, y, touch::STICK_R, dark, held ? 0.35f : 0.2f);
    Disc(thumb_x, thumb_y, 48, held ? lit : dark, 0.5f);

    const std::vector<touch::Button> buttons = LocalPlayers[0].touch.Buttons();
    for (std::size_t k = 0; k < buttons.size(); k++)
    {
        const touch::Button b = buttons.at(k);
        Disc(b.x, b.y, b.r, LocalPlayers[0].touch.Held(b.what) ? lit : dark, 0.35f);
        const std::string word = Word(b.what);
        const float size = word.size() == 1 ? 44 : b.r > 70 ? 34 : b.r > 50 ? 26 : 21;
        canvas::Text(canvas::BODY, size, b.x - canvas::TextWidth(canvas::BODY, size, word) / 2, b.y, paper, word,
                     0.85f);
    }
    canvas::End();
}

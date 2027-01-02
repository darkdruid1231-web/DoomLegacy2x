// Doom Legacy: choosing between the games that were found, before the game itself starts.
//
// Nothing is loaded yet, no fonts and no settings, so this has a window of its own and SDL's letters.

#include <SDL3/SDL.h>

#include <algorithm>
#include <map>
#include <sstream>
#include <stdlib.h>
#include <string.h>

#include "doomdef.h"
#include "i_pad.h"
#include "i_picker.h"
#include "i_system.h"
#include "m_argv.h"
#include "padcontrol.h"
#include "padextras.h"

namespace
{
/// Where things are, in letters' pixels.
struct Layout
{
    float scale, w, h, top, row;

    Layout(SDL_Renderer *r, int count)
    {
        int pw = 640, ph = 400;
        SDL_GetRenderOutputSize(r, &pw, &ph);
        scale = std::max(1, std::min(pw / 320, ph / 200));
        w = pw / scale;
        h = ph / scale;
        row = std::max(10.0f, std::min(24.0f, (h - 76) / count));
        top = std::max(46.0f, (h - row * count) / 2);
    }

    /// The game at this place of the window (0 to 1), or -1
    int At(float x, float y, int count) const
    {
        const int i = static_cast<int>(SDL_floorf((y * h - top) / row));
        return x >= 0 && x <= 1 && i >= 0 && i < count ? i : -1;
    }
};

void Text(SDL_Renderer *r, float x, float y, Uint8 red, Uint8 green, Uint8 blue, const char *s)
{
    SDL_SetRenderDrawColor(r, red, green, blue, 255);
    SDL_RenderDebugText(r, x, y, s);
}

void Centered(SDL_Renderer *r, const Layout &l, float y, Uint8 red, Uint8 green, Uint8 blue, const char *s)
{
    Text(r, SDL_floorf((l.w - strlen(s) * 8) / 2), y, red, green, blue, s);
}

void Draw(SDL_Renderer *r, const std::vector<PickerGame> &games, int current)
{
    const Layout l(r, games.size());
    SDL_SetRenderScale(r, 1, 1);
    SDL_SetRenderDrawColor(r, 12, 10, 10, 255);
    SDL_RenderClear(r);
    SDL_SetRenderScale(r, l.scale, l.scale);

    Centered(r, l, 14, 220, 30, 20, "DOOM LEGACY");
    Centered(r, l, 28, 170, 170, 170, "Choose a game");
    const float left = std::max(12.0f, l.w / 2 - 150), width = l.w - 2 * left;
    for (int i = 0; i < int(games.size()); i++)
    {
        const float y = l.top + i * l.row, ty = SDL_floorf(y + (l.row - 8) / 2);
        const bool on = i == current;
        if (on)
        {
            const SDL_FRect bar = {left, y, width, l.row - 1};
            SDL_SetRenderDrawColor(r, 120, 16, 10, 255);
            SDL_RenderFillRect(r, &bar);
        }
        const Uint8 c = on ? 255 : 200;
        Text(r, left + 8, ty, c, c, c, games[i].name.c_str());
        const std::string &file = games[i].file;
        Text(r, left + width - 8 - file.size() * 8, ty, on ? 230 : 120, on ? 190 : 110, on ? 180 : 110, file.c_str());
    }
#ifdef __ANDROID__
    const char *const hint = "Tap the game to play";
#else
    const char *const hint = "A or Enter: play    B or Esc: quit";
#endif
    Centered(r, l, l.h - 16, 130, 130, 130, hint);
}

void SaveShot(SDL_Renderer *r, const char *file)
{
    if (SDL_Surface *s = SDL_RenderReadPixels(r, NULL))
    {
        SDL_SaveBMP(s, file);
        SDL_DestroySurface(s);
    }
}

void PushKey(SDL_Keycode key)
{
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.key = key;
    SDL_PushEvent(&e);
}
} // namespace

int I_PickGame(const std::vector<PickerGame> &games, int current)
{
    enum { QUIT = -1, NONE = -2 };
    const int count = games.size();

    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
        return current;
    const bool pads_on = !M_CheckParm("-nojoy") && SDL_InitSubSystem(SDL_INIT_GAMEPAD);

    // -pickkeys "down enter": for tests, one every few frames.  Also up, esc, shot:FILE, tap:X:Y
    // and pad:N:...
    std::vector<std::string> script;
    if (M_CheckParm("-pickkeys") && M_IsNextParm())
    {
        std::istringstream in(M_GetNextParm());
        for (std::string word; in >> word;)
            script.push_back(word);
    }

    SDL_Window *window = NULL;
    SDL_Renderer *r = NULL;
    int chosen = NONE;
    if (!SDL_CreateWindowAndRenderer("Doom Legacy", 960, 600,
                                     M_CheckParm("-window") ? SDL_WINDOW_RESIZABLE : SDL_WINDOW_FULLSCREEN, &window, &r))
        chosen = current; // the game will say what is wrong
    else
        SDL_SetRenderVSync(r, 1);

    std::map<SDL_JoystickID, SDL_Gamepad *> pads;
    std::map<SDL_JoystickID, padextras::MenuStick> sticks;
    SDL_JoystickID held = 0; // the controller whose A is down: it counts when let go, or the game would get it
    int finger_on = -1, mouse_on = -1;
    size_t next = 0;
    unsigned frame = 0;
    Uint64 tics = SDL_GetTicks() * 35 / 1000;

    while (chosen == NONE)
    {
        if (next < script.size() && ++frame % 4 == 0)
        {
            const std::string &word = script[next++];
            if (word == "up" || word == "down")
                PushKey(word == "up" ? SDLK_UP : SDLK_DOWN);
            else if (word == "enter")
                PushKey(SDLK_RETURN);
            else if (word == "esc")
                PushKey(SDLK_ESCAPE);
            else if (word.compare(0, 5, "shot:") == 0)
                SaveShot(r, word.c_str() + 5);
            else if (!(word.compare(0, 4, "pad:") == 0 && I_PadScript(word.substr(4))) &&
                     !(word.compare(0, 4, "tap:") == 0 && I_PointerScript(word)))
                I_Error("-pickkeys: bad word '%s'\n", word.c_str());
        }

        int step = 0;
        const Layout l(r, count);
        SDL_Event e;
        while (chosen == NONE && SDL_PollEvent(&e))
        {
            int ww = 1, wh = 1;
            SDL_GetWindowSize(window, &ww, &wh);
            switch (e.type)
            {
                case SDL_EVENT_QUIT:
                    chosen = QUIT;
                    break;
                case SDL_EVENT_KEY_DOWN:
                    if (e.key.key == SDLK_UP)
                        step--;
                    else if (e.key.key == SDLK_DOWN)
                        step++;
                    else if (e.key.repeat)
                        break;
                    else if (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER || e.key.key == SDLK_SPACE)
                        chosen = (current + step + count * 8) % count;
                    else if (e.key.key == SDLK_ESCAPE)
                        chosen = QUIT;
                    break;
                case SDL_EVENT_GAMEPAD_ADDED:
                    if (!pads.count(e.gdevice.which))
                        if (SDL_Gamepad *p = SDL_OpenGamepad(e.gdevice.which))
                            pads[e.gdevice.which] = p;
                    break;
                case SDL_EVENT_GAMEPAD_REMOVED:
                    if (pads.count(e.gdevice.which))
                        SDL_CloseGamepad(pads[e.gdevice.which]);
                    pads.erase(e.gdevice.which);
                    sticks.erase(e.gdevice.which);
                    break;
                case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
                    if (e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_UP)
                        step--;
                    else if (e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_DOWN)
                        step++;
                    else if (e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH || e.gbutton.button == SDL_GAMEPAD_BUTTON_START)
                        held = e.gbutton.which;
                    break;
                case SDL_EVENT_GAMEPAD_BUTTON_UP:
                    if (e.gbutton.button == SDL_GAMEPAD_BUTTON_EAST)
                        chosen = QUIT;
                    else if ((e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH ||
                              e.gbutton.button == SDL_GAMEPAD_BUTTON_START) && held == e.gbutton.which)
                        chosen = (current + step + count * 8) % count;
                    break;
                case SDL_EVENT_FINGER_DOWN:
                    finger_on = l.At(e.tfinger.x, e.tfinger.y, count);
                    if (finger_on >= 0)
                        current = finger_on;
                    break;
                case SDL_EVENT_FINGER_UP:
                    if (finger_on >= 0 && l.At(e.tfinger.x, e.tfinger.y, count) == finger_on)
                        chosen = finger_on;
                    finger_on = -1;
                    break;
                case SDL_EVENT_MOUSE_MOTION:
                {
                    const int at = l.At(e.motion.x / ww, e.motion.y / wh, count);
                    if (at >= 0)
                        current = at;
                    break;
                }
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                    mouse_on = e.button.button == SDL_BUTTON_LEFT ? l.At(e.button.x / ww, e.button.y / wh, count) : -1;
                    break;
                case SDL_EVENT_MOUSE_BUTTON_UP:
                    if (mouse_on >= 0 && l.At(e.button.x / ww, e.button.y / wh, count) == mouse_on)
                        chosen = mouse_on;
                    mouse_on = -1;
                    break;
                default:
                    break;
            }
        }

        // keys of a test go by pictures: on a slow computer a stick would repeat before it is let go
        const Uint64 now = script.empty() ? SDL_GetTicks() * 35 / 1000 : tics + 1;
        for (auto &p : pads)
        {
            float x = 0, y = 0;
            PadStick(0, SDL_GetGamepadAxis(p.second, SDL_GAMEPAD_AXIS_LEFTY), x, y);
            const int push = sticks[p.first].Tic(0, y, now - tics, true);
            step += push == padextras::MenuStick::DOWN ? 1 : push == padextras::MenuStick::UP ? -1 : 0;
        }
        tics = now;
        current = (current + step + count * 8) % count;

        Draw(r, games, current);
        if (chosen == NONE)
            SDL_RenderPresent(r);
        SDL_Delay(8);
    }

    for (auto &p : pads)
        SDL_CloseGamepad(p.second);
    if (r)
        SDL_DestroyRenderer(r);
    if (window)
        SDL_DestroyWindow(window);
    if (pads_on)
        SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    return chosen;
}

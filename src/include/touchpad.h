// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2027 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Controls on a touchscreen: where they are, and what the fingers on them ask for.
///
/// No SDL and no engine here, so this can be tested on its own.  Everything is measured on the page
/// of the menus (v_canvas.h): 800 or more high, as wide as the screen has it.

#ifndef touchpad_h
#define touchpad_h 1

#include <algorithm>
#include <cstddef>
#include <cmath>
#include <vector>

namespace touch
{

enum Show
{
    NEVER,
    AUTO, ///< until a controller or the keyboard is used, and again from the next touch
    ALWAYS
};

enum Doing
{
    COMES_DOWN,
    MOVES,
    LEAVES
};

enum What
{
    NOTHING,
    WALK, ///< the stick: wherever on the left the thumb comes down
    LOOK, ///< anywhere else: drag to turn
    FIRE, ///< dragging from here turns as well
    USE,
    JUMP,
    PREVWEAPON,
    NEXTWEAPON,
    MAP,
    MENU,
    CHAT,
    ITEMPREV,
    ITEMUSE,
    ITEMNEXT
};

struct Button
{
    What what = NOTHING;
    float x = 0, y = 0, r = 0;
};

/// What the game being played has buttons for.
struct Needs
{
    bool jump = false, items = false, chat = false;
};

const float STICK_R = 110; ///< from the middle of the stick to running

/// What the fingers did since the last time.
struct Asked
{
    float walk_x = 0, walk_y = 0; ///< -1 ... 1, right and down
    float turn_x = 0, turn_y = 0; ///< dragged so far, on the page
    float pinch = 0;              ///< two looking fingers: so much further apart
    bool fire = false, use = false, jump = false;
    int weapon_step = 0;
    std::vector<What> pressed; ///< the buttons that do something once
};

class Pad
{
    struct Finger
    {
        unsigned long long id = 0;
        What what = NOTHING;
        float x = 0, y = 0;   ///< where it is
        float from_x = 0, from_y = 0; ///< where it came down, or was pulled along from
    };

    float w = 1280, h = 800;
    std::vector<Button> buttons;
    std::vector<Finger> fingers;
    Asked asked;

    std::size_t Find(unsigned long long id) const
    {
        std::size_t k = 0;
        while (k < fingers.size() && fingers.at(k).id != id)
            k++;
        return k;
    }

    static float Distance(float x, float y)
    {
        return std::sqrt(x * x + y * y);
    }

    /// How far the two first looking fingers are apart, 0 with fewer.
    float Apart() const
    {
        float x = 0, y = 0;
        int n = 0;
        for (const Finger &f : fingers)
            if (f.what == LOOK && n < 2)
            {
                x = n ? x - f.x : f.x;
                y = n ? y - f.y : f.y;
                n++;
            }
        return n == 2 ? Distance(x, y) : 0;
    }

    void Add(What what, float x, float y, float r)
    {
        Button b;
        b.what = what;
        b.x = x;
        b.y = y;
        b.r = r;
        buttons.push_back(b);
    }

    int Count(What what) const
    {
        int n = 0;
        for (const Finger &f : fingers)
            n += f.what == what;
        return n;
    }

  public:
#ifdef __ANDROID__
    int show = AUTO;
#else
    int show = NEVER;
#endif
    int turning = 100; ///< how far dragging turns, percent
    bool look = false; ///< up and down too

    bool in_use = true; ///< nothing but fingers was used to play since the last touch (Show AUTO)

    void Layout(float width, float height, const Needs &needs)
    {
        w = width;
        h = height;
        buttons.clear();
        const float low = h - 800; // on a screen that is not wide they stay near the thumbs
        Add(FIRE, w - 160, low + 520, 84);
        Add(USE, w - 345, low + 590, 60);
        if (needs.jump)
            Add(JUMP, w - 335, low + 445, 54);
        Add(NEXTWEAPON, w - 95, low + 345, 50);
        Add(PREVWEAPON, w - 215, low + 345, 50);
        Add(MENU, w - 70, 66, 42);
        Add(MAP, w - 170, 66, 42);
        if (needs.chat)
            Add(CHAT, w - 270, 66, 42);
        if (needs.items)
        {
            Add(ITEMPREV, w / 2 - 110, 66, 42);
            Add(ITEMUSE, w / 2, 66, 50);
            Add(ITEMNEXT, w / 2 + 110, 66, 42);
        }
    }

    const std::vector<Button> &Buttons() const
    {
        return buttons;
    }

    /// The stick: its middle and where the thumb holds it.  False while nobody does.
    bool Stick(float &x, float &y, float &thumb_x, float &thumb_y) const
    {
        for (const Finger &f : fingers)
            if (f.what == WALK)
            {
                x = f.from_x;
                y = f.from_y;
                thumb_x = f.x;
                thumb_y = f.y;
                return true;
            }
        x = thumb_x = 210;
        y = thumb_y = h - 290;
        return false;
    }

    /// Which control is there.
    What At(float x, float y) const
    {
        // a thumb is not exact: the nearest one counts, a little way around it too
        What best = NOTHING;
        float nearest = 1;
        for (const Button &b : buttons)
        {
            const float d = Distance(x - b.x, y - b.y) / (b.r + 14);
            if (d < nearest)
            {
                nearest = d;
                best = b.what;
            }
        }
        if (best != NOTHING)
            return best;
        return x < w * 0.42f && y > h * 0.25f ? WALK : LOOK;
    }

    bool Holds(unsigned long long id) const
    {
        return Find(id) < fingers.size();
    }

    bool Held(What what) const
    {
        return Count(what) > 0;
    }

    void Down(unsigned long long id, float x, float y)
    {
        Up(id);
        Finger f;
        f.id = id;
        f.what = At(x, y);
        if (f.what == WALK && Held(WALK))
            f.what = LOOK; // one stick is enough
        f.x = f.from_x = x;
        f.y = f.from_y = y;
        in_use = true;
        switch (f.what)
        {
            case FIRE: asked.fire = true; break; // even if it is gone before the next tic
            case USE: asked.use = true; break;
            case JUMP: asked.jump = true; break;
            case PREVWEAPON: asked.weapon_step = -1; break;
            case NEXTWEAPON: asked.weapon_step = 1; break;
            case MAP:
            case MENU:
            case CHAT:
            case ITEMPREV:
            case ITEMUSE:
            case ITEMNEXT: asked.pressed.push_back(f.what); break;
            default: break;
        }
        fingers.push_back(f);
    }

    void Move(unsigned long long id, float x, float y)
    {
        const std::size_t k = Find(id);
        if (k >= fingers.size())
            return;
        const float apart = Apart();
        Finger f = fingers.at(k);
        if ((f.what == LOOK && !apart) || f.what == FIRE)
        {
            asked.turn_x += x - f.x;
            asked.turn_y += y - f.y;
        }
        f.x = x;
        f.y = y;
        if (f.what == WALK)
        {
            // the stick follows a thumb that goes further than it reaches
            const float dx = x - f.from_x, dy = y - f.from_y, d = Distance(dx, dy);
            if (d > STICK_R * 1.25f)
            {
                f.from_x = x - dx / d * STICK_R * 1.25f;
                f.from_y = y - dy / d * STICK_R * 1.25f;
            }
        }
        fingers.at(k) = f;
        if (apart && f.what == LOOK)
            asked.pinch += Apart() - apart;
    }

    void Up(unsigned long long id)
    {
        std::vector<Finger> others;
        for (const Finger &f : fingers)
            if (f.id != id)
                others.push_back(f);
        fingers = others;
    }

    /// Everything is let go.
    void Clear()
    {
        fingers.clear();
        asked = Asked();
    }

    /// What was asked for since the last call.
    Asked Take()
    {
        Asked r = asked;
        asked = Asked();
        r.fire = r.fire || Held(FIRE);
        r.use = r.use || Held(USE);
        r.jump = r.jump || Held(JUMP);
        float x = 0, y = 0, tx = 0, ty = 0;
        if (Stick(x, y, tx, ty))
        {
            const float dead = 0.14f;
            const float dx = (tx - x) / STICK_R, dy = (ty - y) / STICK_R, d = Distance(dx, dy);
            if (d > dead)
            {
                const float much = std::min(1.0f, (d - dead) / (1 - dead)) / d;
                r.walk_x = dx * much;
                r.walk_y = dy * much;
            }
        }
        return r;
    }
};

} // namespace touch

#endif
